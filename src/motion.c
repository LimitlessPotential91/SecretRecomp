// SPDX-License-Identifier: GPL-3.0-or-later
// Keep one frame of decoded GX draws. For an intermediate exposure vary
// the positions of corresponding 3D meshes. The renderer
// rasterizes the original triangles, UVs, depth tests, effects and HUD.
// No guest code, collision, input or sound is run a second time.
#include "motion.h"
#include "pc.h"
#include "pc_profile.h"
#include <float.h>
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

static _Atomic int wanted;
void pc_set_samples(int fps) { wanted=fps==30?0:fps==60?1:3; }
int pc_samples(void) { return wanted; }

// A whole set is published together. At a slower refresh rate skip evenly
// through it instead of starting again after showing only the first half.
int pc_choose_sample(int count,int *shown,uint64_t *first,uint64_t arrival,uint64_t now) {
    if (!count || *shown>=count || !pc_samples() || (!pc_in_game() && !pc_ui_scene())) return 0;
    // With Unlimited the first poll may already be partway through a
    // slot. Starting its clock there repeats the first view and can lose
    // the native endpoint before the next set arrives. Capped modes
    // advance once per present and use the first poll to detect stalls.
    int unlimited=!pc_fps();
    if (!*shown) *first=unlimited?arrival:now;
    double elapsed=now>*first ? (now-*first)*3e-8 : 0;
    if (elapsed>=1) { *shown=count; return 0; }
    if (unlimited) {
        int slot=(int)(elapsed*(count+1));
        if (slot>=count) { *shown=count; return 0; }
        *shown=1;
        return slot+1;
    }
    int due=(int)(elapsed*(count+1)+.5);
    int slot=SDL_max(*shown,due);
    *shown=slot+1;
    return slot<count?slot+1:0;
}

enum { SHADER, CONSTANT, STATE, VIEWPORT, SCISSOR, BIND, DRAW, CLEAR, COPY, DEPTH };
typedef struct {
    int type, index;
    union {
        GxRenderState state;
        GxViewport viewport;
        GxRectangle area;
        GxClear clear;
        struct { GxTexture *texture; GxSampling sampling; } bind;
        struct { GxTexture *texture; GxRectangle from; int w,h,smooth; GxChannels channels; } copy;
        struct { int count,unchanged,mesh,start,skin,sprite,ui; unsigned maps; uint64_t view_rows; } draw;
        struct { int bytes,poses; } block;
    };
    unsigned char data[];
} Command;

typedef struct {
    float m[12];
} Matrix;
typedef struct {
    unsigned key;
    int link,pair;
} Match;
typedef struct { float xyz[3]; } Position;
typedef struct {
    Matrix current,projection;
    Position anchor;
    int row,next,projector,group,previous,independent;
} Pose;
enum { BUCKETS=8192, POSES=8192, LIMIT=64*1024*1024 };
enum { PLAYER, CASTER, MESHES, MESH_VERTICES=16384 };
typedef struct {
    int count;
    unsigned layout;
    Position view[MESH_VERTICES];
} Mesh;
// CPU-skinned parts of other actors arrive in view space. Keep only
// their positions, independently of the command buffer's lifetime.
enum { SKIN_VERTICES=65536, SKINS=4096 };
typedef struct {
    int start,count;
} Skin;
// Immediate effects use either local corners with a per-sprite transform
// or changing world vertices with a shared view matrix.
enum { SPRITES=4096 };
typedef struct {
    Position anchor,centre,view[4];
    Matrix matrix;
    int count;
} Sprite;
// Native menus submit already placed strips in a shared orthographic
// view. A repeated atlas region is ambiguous, so leave all copies alone.
enum { UI_SLOTS=512 };
typedef struct {
    unsigned key;
    int duplicate,previous;
    float xy[4][2],alpha[4];
} UiQuad;
typedef struct {
    int page;
    UiQuad ui[UI_SLOTS];
    // Slot zero is the optional glow. Its disappearance must not shift
    // the ring, quadrants, centre dot or four arrows by one draw.
    struct { unsigned key; float xy[4][2]; } target[11];
    int pieces,projected;
    int sprites,sprite_head[BUCKETS];
    Sprite sprite[SPRITES];
    Match billboard[SPRITES];
    int head[BUCKETS],count;
    Pose pose[POSES];
    Match rigid[POSES],animated[SKINS];
    Mesh mesh[MESHES];
    int skin_head[BUCKETS],skins,points;
    Skin skin[SKINS];
    Position point[SKIN_VERTICES];
} History;
static History frames[2],*past=frames,*scene=frames+1;
static unsigned char *commands;
static size_t used,capacity,matrix_at;
static uint64_t tracked,view_rows,sprite_rows;
static int matched_skins,matched_sprites;
static int recording,matched;
static const Vertex *vertices;
extern unsigned gx_used_maps;
const GxBackend *pc_recorder;
int pc_replaying,pc_sample;

static size_t size_of(size_t bytes) { return (sizeof(Command)+bytes+7)&~(size_t)7; }
static Command *append(int type,int index,size_t extra) {
    size_t length=size_of(extra);
    if (used+length>capacity) {
        // Reserve the existing command budget on first use. Growing it in
        // the middle of a scene can copy the entire recorded frame. Keep
        // the incremental path if a full reservation is unavailable.
        uint64_t t=pc_profile_start();
        size_t n=LIMIT;
        void *p=!capacity && length<=LIMIT?malloc(n):NULL;
        if (!p) {
            n=capacity?capacity*2:1024*1024;
            while (n<used+length) n*=2;
            if (n<=LIMIT) p=realloc(commands,n);
        }
        pc_profile_end(PC_GROW,t);
        if (!p) { pc_flush_frame(); return NULL; }
        commands=p;
        capacity=n;
    }
    Command *cmd=(Command *)(commands+used);
    cmd->type=type;
    cmd->index=index;
    used+=length;
    return cmd;
}

static unsigned mix(unsigned hash,const void *data) {
    unsigned bits;
    memcpy(&bits,data,sizeof bits);
    return (hash^bits)*16777619u;
}
// The player has rigid parts AND vertices already skinned in view space.
// Moving only the bones opens seams between them. Match the player as one
// mesh and interpolate corresponding points in the same coordinate system.
// An outfit change, a missing strip or a cut invalidates the entire pose.
static int is_player,valid[MESHES];
static GxTexture *silhouette;
static unsigned shadow_maps;
static int pose_at[64];
extern TevKey gx_last_tev;
static uint64_t material;
static unsigned piece;
void pc_menu_piece(unsigned id) { piece=id; }
static Vertex scratch[SKIN_VERTICES];
static Position local_delta[MESHES][MESH_VERTICES];

void pc_draw_material(uint64_t hash) {
    piece=0;
    material=hash;
    is_player=material==0xe142ac0ace6df3b2ull || material==0x39de246caa9afd4eull;
}

// Distinct regions may share a bucket. Probe both frames independently
// so a change in submission order cannot break one half of a cursor.
static int ui_slot(const History *frame,unsigned key) {
    int id=1+(key^(key>>16))%(UI_SLOTS-1);
    for (int n=1;n<UI_SLOTS;n++) {
        unsigned found=frame->ui[id].key;
        if (!found || found==key) return id;
        if (++id==UI_SLOTS) id=1;
    }
    return 0;
}

// Key by artwork, pass and transform, not by draw order or selection.
// Keep atlas changes discrete unless the caller identifies the emitter.
static int ui_draw(const Vertex *v) {
    if (!material && !piece) return 0;
    unsigned key=mix(2166136261u,&gx.bp[0x41]);
    key=mix(key,&piece);
    int row=v->matrix[VERTEX_MATRIX_POSITION];
    for (int i=0;i<12;i++) key=mix(key,&gx.xf[row*4+i]);
    for (int i=0;i<6;i++) key=mix(key,&gx.xf[0x1020+i]);
    if (!piece) {
        key=mix(mix(key,&material),(const char *)&material+4);
        for (int i=0;i<4;i++) for (int j=0;j<2;j++) key=mix(key,&v[i].uv[0][j]);
    }
    for (int i=1;i<4;i++) if (v[i].matrix[VERTEX_MATRIX_POSITION]!=row) return 0;
    int id=ui_slot(scene,key);
    if (!key || !id) return 0;
    UiQuad *q=scene->ui+id;
    if (q->key) { q->duplicate=1; return 0; }
    q->key=key;
    q->previous=ui_slot(past,key);
    for (int i=0;i<4;i++) {
        memcpy(q->xy[i],v[i].position,sizeof q->xy[i]);
        q->alpha[i]=v[i].color[0][3];
    }
    return id;
}

static int ui_pair(int id) {
    const UiQuad *b=&scene->ui[id],*a=&past->ui[b->previous];
    return b->key && a->key==b->key && !a->duplicate && !b->duplicate;
}

static int ui_moving(void) {
    if (scene->page!=pc_ui_scene() || scene->page!=past->page) return 0;
    for (int i=1;i<UI_SLOTS;i++) {
        if (!ui_pair(i)) continue;
        const UiQuad *q=&scene->ui[i],*old=&past->ui[q->previous];
        if (memcmp(q->xy,old->xy,sizeof q->xy) || memcmp(q->alpha,old->alpha,sizeof q->alpha))
            return 1;
    }
    return 0;
}

static void ui_sample(const Vertex *v,int id,float phase) {
    const UiQuad *b=&scene->ui[id],*a=&past->ui[b->previous];
    memcpy(scratch,v,4*sizeof *v);
    for (int i=0;i<4;i++) {
        for (int j=0;j<2;j++)
            scratch[i].position[j]=a->xy[i][j]+phase*(b->xy[i][j]-a->xy[i][j]);
        scratch[i].color[0][3]=a->alpha[i]+phase*(b->alpha[i]-a->alpha[i]);
    }
    gx_reserved=scratch;
}

static int local_motion(const Matrix *m,const float *q,const float *o,Position *delta) {
    const float *a=m->m,*b=a+4,*c=b+4;
    float det=a[0]*(b[1]*c[2]-b[2]*c[1])+a[1]*(b[2]*c[0]-b[0]*c[2])+a[2]*(b[0]*c[1]-b[1]*c[0]);
    float x=o[0]-q[0],y=o[1]-q[1],z=o[2]-q[2];
    float limit=3.f+.25f*fabsf(q[2]);
    if (!(fabsf(det)>1e-8f && x*x+y*y+z*z<limit*limit)) return 0;
    for (int j=0;j<3;j++) {
        int u=(j+1)%3,w=(j+2)%3;
        delta->xyz[j]=(x*(b[u]*c[w]-b[w]*c[u])+y*(c[u]*a[w]-c[w]*a[u])+z*(a[u]*b[w]-a[w]*b[u]))/det;
    }
    return 1;
}

// Keep the light-space silhouette separate from the visible model. Both
// contain rigid and CPU-skinned strips, with different vertex layouts.
static int mesh_draw(int mesh,const Vertex *v,int count) {
    Mesh *now=&scene->mesh[mesh];
    const Mesh *old=&past->mesh[mesh];
    int start=now->count;
    if (count>MESH_VERTICES-start) { valid[mesh]=0; now->count=MESH_VERTICES; now->layout=0; return -1; }
    now->count+=count;
    now->layout=mix(mix(now->layout,&gx_called_list.address),&count);
    for (int i=0;i<count;i++) {
        int n=start+i;
        int row=v[i].matrix[VERTEX_MATRIX_POSITION];
        Matrix m;
        memcpy(&m,gx.xf+4*row,sizeof m);
        const float *p=v[i].position;
        float *q=now->view[n].xyz;
        for (int j=0;j<3;j++) {
            const float *r=m.m+j*4;
            q[j]=p[0]*r[0]+p[1]*r[1]+p[2]*r[2]+r[3];
        }
        if (!valid[mesh] || n>=old->count) continue;
        // Apply the inverse linear part of the current transform to the
        // difference. Normals, UVs and the original shader stay intact.
        if (!local_motion(&m,q,old->view[n].xyz,&local_delta[mesh][n])) valid[mesh]=0;
    }
    return start;
}

// A local origin can be thousands of units from the visible mesh. Test
// motion at a vertex on this part, not at the origin of its coordinate
// system. A rotation about a distant pivot can move the origin very far.
static Position transform(const Matrix *m,const float *v) {
    Position result;
    for (int j=0;j<3;j++) {
        const float *r=m->m+4*j;
        result.xyz[j]=v[0]*r[0]+v[1]*r[1]+v[2]*r[2]+r[3];
    }
    return result;
}
static float displacement(const float *a,const float *b) {
    float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];
    float limit=8.f+.25f*SDL_max(fabsf(a[2]),fabsf(b[2]));
    float d=x*x+y*y+z*z;
    return d<limit*limit ? d : INFINITY;
}
static int compatible(const Matrix *a,const Matrix *b,int rows) {
    for (int i=0;i<4*rows;i+=4) {
        float aa=0,bb=0,ab=0;
        for (int j=i;j<i+3;j++) {
            aa+=a->m[j]*a->m[j];
            bb+=b->m[j]*b->m[j];
            ab+=a->m[j]*b->m[j];
        }
        if (!(aa>1e-10f && aa<bb*2 && bb<aa*2 && ab>0 && ab*ab>aa*bb*.5f)) return 0;
    }
    return 1;
}
// Each previous instance supplies at most one new instance. A greedy
// nearest match alone can exchange two neighbours moving in the same
// direction. Reconsider earlier assignments if swapping the pair reduces
// their combined displacement. No sorting or per-draw allocation.
static int assign(Match *now,Match *old,int id,int *head,int candidates,
                  unsigned key,float (*cost)(int,int)) {
    now[id]=(Match){key,*head,0};
    *head=id;
    int hit=0,claimed=0;
    float best=INFINITY;
    for (int n=candidates;n;n=old[n].link) {
        if (old[n].key!=key) continue;
        if (old[n].pair) { claimed=1; continue; }
        float d=cost(id,n);
        if (d<=best && isfinite(d)) { best=d; hit=n; }
    }
    if (!hit) return 0;
    if (claimed) {
        for (int n=candidates;n;n=old[n].link) {
            int other=old[n].pair;
            if (!other || old[n].key!=key) continue;
            float d=cost(id,n);
            if (d+cost(other,hit)<best+cost(other,n)) {
                now[other].pair=hit;
                old[hit].pair=other;
                old[n].pair=0;
                best=d;
                hit=n;
            }
        }
    }
    now[id].pair=hit;
    old[hit].pair=id;
    return 1;
}
static float distance2(const Position *a,const Position *b) {
    float d=0;
    for (int i=0;i<3;i++) {
        float x=a->xyz[i]-b->xyz[i];
        d+=x*x;
    }
    return d;
}
static float sprite_cost(int id,int other) {
    const Sprite *a=&scene->sprite[id],*b=&past->sprite[other];
    if (a->count!=b->count) return INFINITY;
    // Shared-camera orbs stay distinct during pans by matching in world
    // space. Unit quads have identical local centres, so compare in view.
    if (a->count==3) {
        float d=distance2(&a->anchor,&b->anchor);
        return d<36.f?d:INFINITY;
    }
    return displacement(a->centre.xyz,b->centre.xyz);
}
static int sprite_draw(const Vertex *v,int count,int primitive,int size) {
    if (count<=0 || count>SKIN_VERTICES || count/size>=SPRITES-scene->sprites) return 0;
    int row=v->matrix[VERTEX_MATRIX_POSITION];
    if (row>63 || (tracked & (1ull<<row))) return 0;
    for (int i=1;i<count;i++) if (v[i].matrix[VERTEX_MATRIX_POSITION]!=row) return 0;
    sprite_rows|=1ull<<row;
    unsigned key=(unsigned)(material^(material>>32));
    key=mix(mix(mix(key,&primitive),&count),&gx.bp[0x41]);
    int first=scene->sprites+1;
    for (int start=0;start<count;start+=size) {
        // A weather batch has stable slots. Include the slot to avoid
        // quadratic searches across thousands of identical drops.
        unsigned layout=mix(key,&start);
        int id=++scene->sprites;
        Sprite *p=&scene->sprite[id];
        p->count=size;
        memcpy(&p->matrix,gx.xf+4*row,sizeof p->matrix);
        p->anchor=p->centre=(Position){{0}};
        for (int i=0;i<size;i++) {
            const Vertex *point=v+start+i;
            // Animated quads advance to another atlas cell. Compare its
            // shape and orientation while leaving the actual UVs alone.
            for (int j=0;j<2;j++) {
                float uv=point->uv[0][j];
                if (size==4) uv-=v[start].uv[0][j];
                layout=mix(layout,&uv);
            }
            p->view[i]=transform(&p->matrix,point->position);
            for (int j=0;j<3;j++) {
                p->anchor.xyz[j]+=point->position[j]/size;
                p->centre.xyz[j]+=p->view[i].xyz[j]/size;
            }
        }
        int bucket=(layout^(layout>>16))&(BUCKETS-1);
        matched_sprites+=assign(scene->billboard,past->billboard,id,&scene->sprite_head[bucket],
                                past->sprite_head[bucket],layout,sprite_cost);
    }
    return first;
}
static void sprite_sample(const Vertex *v,int count,int first,float phase) {
    int size=scene->sprite[first].count,end=first+count/size;
    float limit=INFINITY;
    if (count>size) {
        // A recycled slot can jump across the whole weather volume even
        // far from the camera. Reject outliers relative to the motion of
        // this batch (twice RMS speed), independently of camera motion.
        float sum=0;
        int pairs=0;
        for (int id=first;id<end;id++) {
            int old=scene->billboard[id].pair;
            if (!old) continue;
            sum+=distance2(&scene->sprite[id].anchor,&past->sprite[old].anchor);
            pairs++;
        }
        if (!pairs) return;
        limit=4*sum/pairs;
    }
    memcpy(scratch,v,count*sizeof *v);
    for (int id=first;id<end;id++) {
        int old=scene->billboard[id].pair;
        if (!old) continue;
        const Sprite *a=&scene->sprite[id],*b=&past->sprite[old];
        if (distance2(&a->anchor,&b->anchor)>limit) continue;
        Position d[4];
        int i=0;
        for (;i<size;i++)
            if (!local_motion(&a->matrix,a->view[i].xyz,b->view[i].xyz,d+i)) break;
        if (i!=size) continue;
        Vertex *out=scratch+(id-first)*size;
        for (i=0;i<size;i++) for (int j=0;j<3;j++)
            out[i].position[j]+=(1-phase)*d[i].xyz[j];
    }
    gx_reserved=scratch;
}
static int target_draw(const Vertex *v) {
    int slot=gx.bp[0x41]==0x543d?0:++scene->pieces;
    if (slot>=(int)SDL_arraysize(scene->target)) return 0;
    unsigned key=(unsigned)material;
    for (int i=0;i<4;i++) {
        key=mix(mix(key,&v[i].uv[0][0]),&v[i].uv[0][1]);
        memcpy(scene->target[slot].xy[i],v[i].position,2*sizeof(float));
    }
    scene->target[slot].key=key;
    return -1-slot;
}
static int target_valid(void) {
    // The centre dot is independent of the animated radius and rotation.
    if (scene->pieces!=10 || past->pieces!=10) return 0;
    for (int i=1;i<=10;i++)
        if (scene->target[i].key!=past->target[i].key) return 0;
    float dx=scene->target[6].xy[0][0]-past->target[6].xy[0][0];
    float dy=scene->target[6].xy[0][1]-past->target[6].xy[0][1];
    return dx*dx+dy*dy<64.f*64.f;
}
static void target_sample(const Vertex *v,int slot,float phase) {
    if (past->target[slot].key!=scene->target[slot].key) return;
    memcpy(scratch,v,4*sizeof *v);
    for (int i=0;i<4;i++) for (int j=0;j<2;j++) {
        float old=past->target[slot].xy[i][j];
        scratch[i].position[j]=old+phase*(v[i].position[j]-old);
    }
    gx_reserved=scratch;
}

static float pose_cost(int id,int other) {
    const Pose *a=&scene->pose[id],*b=&past->pose[other];
    if (!compatible(&a->current,&b->current,3)) return INFINITY;
    return displacement(a->anchor.xyz,b->anchor.xyz);
}
static void identify(const Vertex *v,int count,int first,int row) {
    pose_at[row]=0;
    if (scene->count+1>=POSES || matrix_at==SIZE_MAX) return;
    Command *block=(Command *)(commands+matrix_at);
    if ((row+3)*16>block->block.bytes) return;
    Matrix current;
    memcpy(&current,block->data+row*16,sizeof current);
    static const Matrix identity={{1,0,0,0,0,1,0,0,0,0,1,0}};
    if (gx_called_list.address && !memcmp(&current,&identity,sizeof current)) {
        view_rows|=1ull<<row;
        return;
    }
    unsigned key=mix(2166136261u^(unsigned)count,&gx_called_list.address);
    // A neighbouring strip can use an animated view-space point as
    // the last vertex. Only use points belonging to this transform.
    int last=count-1;
    while (last>first && v[last].matrix[VERTEX_MATRIX_POSITION]!=row) last--;
    for (int j=0;j<3;j++) {
        key=mix(key,&v[first].position[j]);
        key=mix(key,&v[last].position[j]);
    }
    key=mix(key,&gx.bp[0x94]);
    key^=key>>16;
    int bucket=key&(BUCKETS-1);
    int id=++scene->count;
    Pose *p=&scene->pose[id];
    pose_at[row]=id;
    p->projector=-1;
    p->current=current;
    p->row=row;
    p->group=gx_called_list.address?id:0;
    p->next=block->block.poses;
    block->block.poses=id;
    p->anchor=transform(&current,v[first].position);
    matched+=assign(scene->rigid,past->rigid,id,&scene->head[bucket],past->head[bucket],key,pose_cost);
}

// Express the model's pivot relative to a rigid reference, removing
// camera motion without using a vertex that spins around the pivot.
static Position relative_origin(const Matrix *model,const Matrix *view) {
    Position p={{0}};
    for (int i=0;i<12;i+=4) {
        float d=model->m[i+3]-view->m[i+3];
        for (int j=0;j<3;j++) p.xyz[j]+=view->m[i+j]*d;
    }
    return p;
}

// Allow for roundoff in the single-precision dot products and
// subtractions used to recover a common coordinate system.
static const float roundoff=32*FLT_EPSILON;
static int same_reference(const Matrix *a,const Matrix *b) {
    for (int i=0;i<12;i++)
        if (!(fabsf(a->m[i]-b->m[i])<=roundoff*(1+fabsf(a->m[i])))) return 0;
    return 1;
}

static int rigid_view(const Matrix *view) {
    for (int i=0;i<12;i+=4) for (int j=0;j<=i;j+=4) {
        float dot=0;
        for (int k=0;k<3;k++) dot+=view->m[i+k]*view->m[j+k];
        if (!(fabsf(dot-(i==j))<=roundoff)) return 0;
    }
    return 1;
}

// Identical submissions share one pivot. Leave a key entirely to the
// existing matcher if it also occurs in a multi-part view or receiver.
static int instances(const History *frame,unsigned key) {
    int count=0;
    for (int i=frame->head[key&(BUCKETS-1)];i;i=frame->rigid[i].link) {
        if (frame->rigid[i].key!=key) continue;
        int group=frame->pose[i].group;
        if (!group || !frame->pose[group].independent) return 0;
        if (i==group) count++;
    }
    return count;
}

// Repeated display lists can move by more than one instance spacing
// during a pan. Prefer unique stationary pivots over nearest vertices.
// Several views (including reflections) may have strong support. Require
// them to agree if more than one identifies a previous instance.
static void fixed_instances(const int *views,int count) {
    if (!count) return;
    static int fixed[POSES],owner[POSES];
    memset(fixed,0,(scene->count+1)*sizeof *fixed);
    memset(owner,0,(past->count+1)*sizeof *owner);
    for (int i=1;i<=scene->count;i++) {
        const Pose *p=&scene->pose[i];
        if (p->group!=i || !p->independent) continue;
        unsigned key=scene->rigid[i].key;
        int bucket=key&(BUCKETS-1);
        int now=instances(scene,key),before=instances(past,key);
        if (!now || !before || (now==1 && before==1)) continue;
        for (int v=0;v<count;v++) {
            const Pose *ref=&scene->pose[views[v]];
            const Matrix *old=&past->pose[ref->previous].current;
            Position a=relative_origin(&p->current,&ref->current);
            // Scale the roundoff allowance for the two matrix products
            // by the size of the coordinates involved.
            float scale=1;
            for (int j=3;j<12;j+=4)
                scale+=fabsf(ref->current.m[j])+fabsf(old->m[j])+fabsf(p->current.m[j]);
            float tolerance=roundoff*scale;
            for (int n=past->head[bucket];n;n=past->rigid[n].link) {
                const Pose *q=&past->pose[n];
                if (past->rigid[n].key!=key || q->group!=n) continue;
                Position b=relative_origin(&q->current,old);
                if (!(distance2(&a,&b)<=tolerance*tolerance) ||
                    !compatible(&p->current,&q->current,3)) continue;
                fixed[i]=fixed[i] && fixed[i]!=n?-1:n;
                owner[n]=owner[n] && owner[n]!=i?-1:i;
            }
        }
    }
    for (int i=1;i<=scene->count;i++) {
        Pose *p=&scene->pose[i];
        int id=p->group;
        if (!id || !scene->pose[id].independent) continue;
        // A new instance may have claimed a survivor's history first.
        // Give it back without forcing the new one onto a different path.
        int n=fixed[id],old=p->previous?past->pose[p->previous].group:0;
        // Apply the jump limit after establishing identity. Otherwise
        // a fast pan can reject the right model but accept its neighbour.
        if (n>0 && owner[n]==id) p->previous=isfinite(pose_cost(i,n))?n:0;
        else if (owner[old]>0 && fixed[owner[old]]==old) p->previous=0;
    }
}

// A stage can send the same camera in many separate matrix uploads. A
// strip's first vertex may be behind the eye, or closer to a second view
// of the same list than to its own previous position. Keep the common
// transform together without sharing the strips' textures or projectors.
static void shared_transforms(void) {
    typedef struct {
        int link,candidate,balance,total,agree,distinct,reference,conflict;
        unsigned key;
    } Group;
    static Group groups[POSES];
    static int head[BUCKETS],views[POSES];
    int count=0;
    memset(head,0,sizeof head);
    for (int i=1;i<=scene->count;i++) {
        Pose *p=&scene->pose[i];
        p->previous=scene->rigid[i].pair;
        p->independent=p->group && p->projector<0;
        if (!p->group) continue;
        unsigned hash=2166136261u;
        for (int j=0;j<12;j++) hash=mix(hash,p->current.m+j);
        int *bucket=&head[(hash^(hash>>16))&(BUCKETS-1)];
        int id=*bucket;
        while (id && memcmp(&p->current,&scene->pose[id].current,sizeof(Matrix))) id=groups[id].link;
        if (!id) {
            id=i;
            groups[id]=(Group){.link=*bucket};
            *bucket=id;
        } else if (p->projector>=0 || scene->rigid[id].key!=scene->rigid[i].key)
            scene->pose[id].independent=0;
        p->group=id;
        if (!p->previous) continue;
        // Find a possible majority among the original one-to-one matches.
        Group *g=&groups[id];
        int old=past->pose[p->previous].group;
        if (!g->balance) g->candidate=old;
        g->balance+=g->candidate==old?1:-1;
        g->total++;
    }
    for (int i=1;i<=scene->count;i++) {
        Pose *p=&scene->pose[i];
        if (!p->group || !p->previous) continue;
        Group *g=&groups[p->group];
        if (past->pose[p->previous].group!=g->candidate) {
            if (g->candidate && !same_reference(&past->pose[g->candidate].current,
                                                &past->pose[p->previous].current)) g->conflict=1;
            continue;
        }
        if (!g->agree) { g->key=scene->rigid[i].key; g->reference=i; }
        g->agree++;
        if (g->key!=scene->rigid[i].key) g->distinct=1;
    }
    for (int i=1;i<=scene->count;i++) {
        Pose *p=&scene->pose[i];
        if (!p->group) continue;
        Group *g=&groups[p->group];
        if (!g->distinct) continue;
        int majority=g->agree*2>g->total;
        // Roundoff can split votes across near-identical prior views.
        // These can verify a pivot, but only an exact majority can
        // replace a shared surface's transform.
        if (i==g->reference && g->candidate && (majority || !g->conflict) && rigid_view(&p->current) &&
            rigid_view(&past->pose[g->candidate].current)) views[count++]=i;
        if (!majority) continue;
        if (p->previous && past->pose[p->previous].group==g->candidate) continue;
        p->previous=g->candidate;
        // The camera alone does not identify a shadow receiver. Reconnect
        // its projector only if this exact surface is unique in that view.
        if (p->projector<0) continue;
        unsigned key=scene->rigid[i].key;
        int found=0;
        for (int n=past->head[key&(BUCKETS-1)];n;n=past->rigid[n].link) {
            if (past->rigid[n].key!=key || past->pose[n].group!=g->candidate) continue;
            if (found) { found=0; break; }
            found=n;
        }
        scene->rigid[i].pair=found;
    }
    fixed_instances(views,count);
}

// The floor samples the colour copy of the silhouette in its ordinary
// material pass. GX generates UVs from object positions using a second
// matrix in the same block. Associate that matrix with the receiver so
// a different instance, a new surface or a different texture cannot lend
// it a projection. The map and coordinate indices need not coincide.
static void receiver(const Vertex *v) {
    int row=v->matrix[VERTEX_MATRIX_POSITION];
    if (row>=64 || !(tracked&(1ull<<row)) || !pose_at[row]) return;
    Pose *p=&scene->pose[pose_at[row]];
    if (p->projector>=0) return;
    Command *block=(Command *)(commands+matrix_at);
    for (int i=0;i<gx_last_tev.stages;i++) {
        const TevStage *stage=&gx_last_tev.stage[i];
        if (!stage->reads_texture || !stage->texture_on || stage->indirect ||
            !(shadow_maps & (1u<<stage->map))) continue;
        int coord=stage->coordinate;
        // Regular XYZ position input with projected STQ. Exclude the
        // identity selector and non-affine projections (varying Q).
        if (coord>=MAX_TEXTURE_MAPS || gx.xf[0x1040+coord]!=6) continue;
        int r=v->matrix[VERTEX_MATRIX_COORDINATE+coord];
        if (r==60 || abs(r-row)<3 || (r+3)*16>block->block.bytes) continue;
        memcpy(&p->projection,block->data+r*16,sizeof(Matrix));
        const float *q=p->projection.m+8;
        if (!q[0] && !q[1] && !q[2] && q[3]==1) { p->projector=r; scene->projected=1; }
        return;
    }
}

// Match an animated strip by its display list, topology and texture
// coordinates. Its positions change every tick, even at a fixed camera.
// The same list can be drawn by several enemies, so consume each match
// once and reject the whole strip if any point is discontinuous.
static int view_vertex(const Vertex *v,uint64_t rows) {
    unsigned row=v->matrix[VERTEX_MATRIX_POSITION];
    return row<64 && (rows&(1ull<<row));
}
static float skin_cost(int id,int other) {
    const Skin *a=&scene->skin[id],*b=&past->skin[other];
    if (a->count!=b->count) return INFINITY;
    float d=0;
    for (int i=0;i<a->count;i++)
        d+=displacement(scene->point[a->start+i].xyz,past->point[b->start+i].xyz);
    return d;
}
static int skin_draw(const Vertex *v,int count,int primitive) {
    if (!gx_called_list.address || scene->skins+1>=SKINS || count>SKIN_VERTICES-scene->points)
        return -1;
    unsigned key=mix(mix(gx_called_list.address,&primitive),&gx.bp[0x94]);
    for (int i=0;i<count;i++) {
        key=mix(mix(key,&v[i].uv[0][0]),&v[i].uv[0][1]);
        key=(key^view_vertex(v+i,view_rows))*16777619u;
    }
    int bucket=(key^(key>>16))&(BUCKETS-1);
    int id=++scene->skins,start=scene->points;
    for (int i=0;i<count;i++) {
        if (view_vertex(v+i,view_rows))
            memcpy(scene->point[scene->points++].xyz,v[i].position,sizeof(Position));
    }
    scene->skin[id]=(Skin){start,scene->points-start};
    if (!assign(scene->animated,past->animated,id,&scene->skin_head[bucket],past->skin_head[bucket],
                key,skin_cost)) return -1;
    matched_skins++;
    return id;
}

// Blend the complete affine map. Applying this matrix gives the same
// view-space point as blending the two transformed endpoints. Normalising
// rows independently changes the rotation without the matching translation,
// pulling distant geometry apart, especially on tight camera turns.
static void between(float *out,const Matrix *a,const Matrix *b,float t) {
    for (int i=0;i<12;i++) out[i]=a->m[i]+t*(b->m[i]-a->m[i]);
}

// A previously unseen scene can ask for dozens of programs in one frame.
// Collect misses alongside the decoded draws, then use GX's startup workers
// before replay. Only copied keys cross the boundary. A negative SHADER
// index names a pending program and is never sent to the backend.
enum { BATCH_LIMIT=128 };
static GxRecipe misses[BATCH_LIMIT];
static GxShader prepared[BATCH_LIMIT];
static unsigned miss_count;
static int pending_state, native_batch, drained;
static const GxBackend recorder;
int pc_defer_shader(const TevKey *tev,const VertexKey *vertex) {
    if (drained || gx_backend!=&gx_backend_vulkan) return 0;
    if (!pc_recorder) {
        // Begin native-only recording on a 3D miss. Don't create history
        // or add a sample when interpolation wasn't already active.
        if (gx.xf[0x1026]) return 0;
        native_batch=1;
        pc_recorder=&recorder;
    }
    unsigned i=0;
    while (i<miss_count && (memcmp(tev,&misses[i].tev,sizeof *tev) ||
           memcmp(vertex,&misses[i].vertex,sizeof *vertex))) i++;
    if (i==BATCH_LIMIT) { pc_flush_frame(); return 0; }
    if (!append(SHADER,-1-(int)i,0)) return 0;
    if (i==miss_count) {
        misses[i]=(GxRecipe){.tev=*tev,.vertex=*vertex};
        miss_count++;
    }
    pending_state=(int)i+1;
    return 1;
}

static void shader(GxShader s) {
    pending_state=0;
    if (!append(SHADER,s,0)) gx_backend->shader_use(s);
}
static void constant(int block,const void *data,size_t bytes) {
    size_t start=used;
    Command *c=append(CONSTANT,block,bytes);
    if (!c) { gx_backend->constants_send(block,data,bytes); return; }
    c->block.bytes=(int)bytes;
    c->block.poses=0;
    memcpy(c->data,data,bytes);
    if (block==CONSTANTS_MATRICES) { matrix_at=start; tracked=view_rows=sprite_rows=0; }
}
static void state(const GxRenderState *s) {
    if (pending_state) {
        misses[pending_state-1].state=*s;
        pending_state=0;
    }
    Command *c=append(STATE,0,0);
    if (c) c->state=*s; else gx_backend->render_state(s);
}
static void viewport(const GxViewport *v) {
    Command *c=append(VIEWPORT,0,0);
    if (c) c->viewport=*v; else gx_backend->viewport(v);
}
static void scissor(const GxRectangle *s) {
    Command *c=append(SCISSOR,0,0);
    if (c) c->area=*s; else gx_backend->scissor(s);
}
static void bind(int map,GxTexture *texture,const GxSampling *sampling) {
    Command *c=append(BIND,map,0);
    if (!c) { gx_backend->texture_bind(map,texture,sampling); return; }
    shadow_maps &= ~(1u<<map);
    if (silhouette && texture==silhouette) shadow_maps |= 1u<<map;
    c->bind.texture=texture;
    c->bind.sampling=*sampling;
}
static void send(const void *v,int count) { (void)count; vertices=v; }
static void draw(int primitive,int count) {
    pending_state=0;
    size_t bytes=(size_t)count*sizeof(Vertex);
    Command *c=append(DRAW,primitive,bytes);
    if (!c) {
        gx_backend->vertices_send(vertices,count);
        gx_backend->draw(primitive,count);
        return;
    }
    c->draw.count=count;
    c->draw.maps=gx_used_maps;
    c->draw.unchanged=gx_draw_unchanged;
    memcpy(c->data,vertices,bytes);
    c->draw.start=c->draw.skin=-1;
    c->draw.ui=c->draw.sprite=0;
    if (native_batch) return;
    if (scene->page) {
        if (gx.xf[0x1026] && count==4 && primitive==PRIM_STRIP)
            c->draw.ui=ui_draw(vertices);
        return;
    }
    if (gx.xf[0x1026]) {
        if (count==4 && primitive==PRIM_STRIP && pc_reticle_texture(material))
            c->draw.sprite=target_draw(vertices);
        else if (!silhouette && gx_called_list.address && !gx_used_maps &&
                 (gx.bp[0x40]&0x11)==0x11) {
            // Untextured, depth-tested and depth-writing orthographic
            // geometry. Only animate it if its copy is sampled in 3D.
            c->draw.mesh=CASTER;
            c->draw.start=mesh_draw(CASTER,vertices,count);
        }
        return;
    }
    // Textured, blended immediate geometry. Keep the title's current
    // atlas frame, colour and visibility. Never split a connected strip.
    if (material && !gx_called_list.address && !is_player &&
        (gx.bp[0x41]&1) && !(gx.bp[0x40]&0x10)) {
        int size=0;
        if ((primitive==PRIM_STRIP || primitive==PRIM_FAN) && (count==3 || count==4)) size=count;
        if (primitive==PRIM_TRIANGLES && count==3) size=3;
        if ((primitive==PRIM_QUADS || primitive==PRIM_QUADS2) && count%4==0) size=4;
        if (size) {
            c->draw.sprite=sprite_draw(vertices,count,primitive,size);
            if (c->draw.sprite) return;
        }
    }
    if (is_player) {
        c->draw.mesh=PLAYER;
        c->draw.start=mesh_draw(PLAYER,vertices,count);
        return;
    }
    int in_view=0;
    for (int i=0;i<count;i++) {
        int row=vertices[i].matrix[VERTEX_MATRIX_POSITION];
        if (row>63) continue;
        uint64_t bit=1ull<<row;
        // Don't transform a shared row a second time after its sprites
        // have already accounted for camera motion in their vertices.
        if (!(tracked&bit) && !(sprite_rows&bit)) {
            tracked|=bit;
            identify(vertices,count,i,row);
        }
        if (view_rows&bit) in_view=1;
    }
    if (gx_used_maps & shadow_maps) receiver(vertices);
    if (in_view) {
        c->draw.view_rows=view_rows;
        c->draw.skin=skin_draw(vertices,count,primitive);
    }
}
static void clear(const GxClear *v) {
    Command *c=append(CLEAR,0,0);
    if (c) c->clear=*v; else gx_backend->clear(v);
}
static void copy(GxTexture *to,const GxRectangle *from,int w,int h,GxChannels channels,int smooth) {
    if (!silhouette && scene->mesh[CASTER].count) silhouette=to;
    Command *c=append(COPY,0,0);
    if (!c) { gx_backend->copy_color(to,from,w,h,channels,smooth); return; }
    c->copy=(__typeof__(c->copy)){to,*from,w,h,smooth,channels};
}
static void depth(GxTexture *to,const GxRectangle *from,int w,int h) {
    Command *c=append(DEPTH,0,0);
    if (!c) { gx_backend->copy_depth(to,from,w,h); return; }
    c->copy=(__typeof__(c->copy)){to,*from,w,h,0,{0}};
}
static const GxBackend recorder={
    .shader_use=shader,.constants_send=constant,.render_state=state,.viewport=viewport,.scissor=scissor,
    .texture_bind=bind,.vertices_send=send,.draw=draw,.clear=clear,.copy_color=copy,.copy_depth=depth
};

static void render(float phase) {
    if (miss_count) {
        pc_prepare_programs(misses,miss_count,prepared);
        miss_count=pending_state=0;
    }
    Vertex *original=gx_reserved;
    unsigned maps=gx_used_maps;
    int unchanged=gx_draw_unchanged;
    int reticle=phase && target_valid();
    pc_replaying=1;
    for (size_t at=0;at<used;) {
        Command *c=(Command *)(commands+at);
        size_t bytes=0;
        switch (c->type) {
        case SHADER: gx_backend->shader_use(c->index<0?prepared[-1-c->index]:(unsigned)c->index); break;
        case CONSTANT:
            bytes=c->block.bytes;
            if (phase && c->block.poses) {
                float data[GX_CONSTANT_BYTES/sizeof(float)];
                memcpy(data,c->data,bytes);
                for (int n=c->block.poses;n;n=scene->pose[n].next) {
                    Pose *p=&scene->pose[n];
                    if (!p->previous) continue;
                    const Matrix *old=&past->pose[p->previous].current;
                    between(data+p->row*4,old,&p->current,phase);
                    if (p->projector<0 || !scene->rigid[n].pair) continue;
                    const Pose *prev=&past->pose[scene->rigid[n].pair];
                    if (prev->projector>=0) {
                        const Matrix *a=&prev->projection,*b=&p->projection;
                        // Reject a jump beyond the texture's footprint.
                        if (compatible(a,b,2) && fabsf(a->m[3]-b->m[3])<1 &&
                            fabsf(a->m[7]-b->m[7])<1)
                            between(data+p->projector*4,a,b,phase);
                    }
                }
                gx_backend->constants_send(c->index,data,bytes);
            } else gx_backend->constants_send(c->index,c->data,bytes);
            break;
        case STATE: gx_backend->render_state(&c->state); break;
        case VIEWPORT: gx_backend->viewport(&c->viewport); break;
        case SCISSOR: gx_backend->scissor(&c->area); break;
        case BIND: gx_backend->texture_bind(c->index,c->bind.texture,&c->bind.sampling); break;
        case DRAW:
            bytes=(size_t)c->draw.count*sizeof(Vertex);
            gx_reserved=(Vertex *)c->data;
            if (phase && c->draw.ui && ui_pair(c->draw.ui)) {
                ui_sample(gx_reserved,c->draw.ui,phase);
            } else if (reticle && c->draw.sprite<0) {
                target_sample(gx_reserved,-1-c->draw.sprite,phase);
            } else if (phase && c->draw.sprite>0) {
                sprite_sample(gx_reserved,c->draw.count,c->draw.sprite,phase);
            } else if (phase && c->draw.start>=0 && valid[c->draw.mesh]) {
                Vertex *v=scratch;
                memcpy(v,c->data,bytes);
                for (int i=0;i<c->draw.count;i++) {
                    const Position *d=&local_delta[c->draw.mesh][c->draw.start+i];
                    for (int j=0;j<3;j++) v[i].position[j]+=(1-phase)*d->xyz[j];
                }
                gx_reserved=v;
            } else if (phase && c->draw.skin>=0) {
                int start=past->skin[scene->animated[c->draw.skin].pair].start;
                memcpy(scratch,c->data,bytes);
                for (int i=0;i<c->draw.count;i++) {
                    if (!view_vertex(scratch+i,c->draw.view_rows)) continue;
                    const Position *old=&past->point[start++];
                    for (int j=0;j<3;j++) {
                        float *x=&scratch[i].position[j];
                        *x=old->xyz[j]+phase*(*x-old->xyz[j]);
                    }
                }
                gx_reserved=scratch;
            }
            gx_used_maps=c->draw.maps;
            gx_draw_unchanged=c->draw.unchanged;
            gx_backend->vertices_send(gx_reserved,c->draw.count);
            gx_backend->draw(c->index,c->draw.count);
            break;
        case CLEAR: gx_backend->clear(&c->clear); break;
        case COPY: gx_backend->copy_color(c->copy.texture,&c->copy.from,c->copy.w,c->copy.h,c->copy.channels,c->copy.smooth); break;
        case DEPTH: gx_backend->copy_depth(c->copy.texture,&c->copy.from,c->copy.w,c->copy.h); break;
        }
        at+=size_of(bytes);
    }
    pc_replaying=0;
    gx_reserved=original;
    gx_used_maps=maps;
    gx_draw_unchanged=unchanged;
}

static void forget_history(void) {
    past->page=past->projected=past->pieces=past->count=0;
    for (int i=0;i<MESHES;i++) past->mesh[i].count=0;
    memset(past->head,0,sizeof past->head);
    memset(past->sprite_head,0,sizeof past->sprite_head);
    memset(past->skin_head,0,sizeof past->skin_head);
}

// A memory read, CPU poke or bounding box needs the
// exact state right now. Drain once and stay immediate until next frame.
void pc_flush_frame(void) {
    if (!pc_recorder) return;
    pc_recorder=NULL;
    render(0);
    native_batch=0;
    drained=1;
    used=0;
    forget_history();
}
void pc_start_frame(void) {
    static const GxBackend *backend;
    drained=0;
    recording=pc_samples();
    int page=pc_ui_scene();
    if (!recording || (!pc_gameplay() && !page) || backend!=gx_backend) {
        backend=gx_backend;
        forget_history();
        return;
    }
    if (past->page!=page) forget_history();
    scene->page=page;
    if (page) memset(scene->ui,0,sizeof scene->ui);
    pc_shader_reset();
    for (int i=0;i<XF_PARTS;i++) ++gx_xf_written[i];
    for (int i=0;i<MESHES;i++) {
        scene->mesh[i].count=0;
        scene->mesh[i].layout=2166136261u;
        valid[i]=past->mesh[i].count>0 && past->mesh[i].count<MESH_VERTICES;
    }
    silhouette=NULL;
    shadow_maps=0;
    tracked=view_rows=sprite_rows=0;
    matrix_at=SIZE_MAX;
    scene->count=scene->skins=scene->points=matched=matched_skins=matched_sprites=0;
    scene->projected=scene->pieces=scene->sprites=0;
    scene->target[0].key=0;
    memset(scene->sprite_head,0,sizeof scene->sprite_head);
    memset(scene->skin_head,0,sizeof scene->skin_head);
    memset(scene->head,0,sizeof scene->head);
    pc_recorder=&recorder;
}
void pc_finish_frame(const GxRectangle *from) {
    if (!pc_recorder) return;
    if (native_batch) {
        pc_flush_frame();
        extern void pc_read_exposed(void);
        pc_read_exposed();
        return;
    }
    pc_recorder=NULL;
    Command *start=(Command *)commands;
    shared_transforms();
    for (int i=0;i<MESHES;i++)
        valid[i]=valid[i] && scene->mesh[i].count==past->mesh[i].count &&
                 scene->mesh[i].layout==past->mesh[i].layout;
    valid[CASTER]=valid[CASTER] && silhouette && scene->projected && past->projected;
    int requested=pc_samples();
    int n=SDL_min(recording,requested);
    int shared=pc_shared && gx_backend==&gx_backend_vulkan;
    if (shared) {
        int ready=pc_gpu_samples();
        n=SDL_min(n,ready);
    }
    // Weather can outnumber the whole stage. Only use sprite matches
    // to establish continuity when there is no model to judge a cut by.
    int models=scene->count+scene->skins;
    int continuous=(models && (matched+matched_skins)*3>=models) || (valid[PLAYER] && scene->count<16);
    if (!models && !scene->mesh[PLAYER].count)
        continuous=scene->sprites && matched_sprites*3>=scene->sprites;
    if (scene->page) continuous=ui_moving();
    else if (!pc_gameplay() || pc_ui_scene()) continuous=0;
    if (used && start->type==CLEAR && start->clear.color_write && start->clear.depth_write &&
        start->clear.area.x==0 && start->clear.area.y==0 && start->clear.area.width>=from->width &&
        start->clear.area.height>=from->height && continuous) {
        for (int i=1;i<=n;i++) {
            pc_sample=i;
            render((float)i/(n+1));
            if (shared) pc_vk_sample(from);
            else gx_backend->present(from);
        }
        pc_sample=0;
    }
    render(0);
    used=0;
    extern void pc_read_exposed(void);
    pc_read_exposed();
    for (int i=1;i<=scene->count;i++) scene->rigid[i].pair=0;
    for (int i=1;i<=scene->skins;i++) scene->animated[i].pair=0;
    for (int i=1;i<=scene->sprites;i++) scene->billboard[i].pair=0;
    History *temp=past;
    past=scene;
    scene=temp;
}
