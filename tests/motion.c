// SPDX-License-Identifier: GPL-3.0-or-later
// Asset-free regression for src/motion.c. A fake backend measures the actual
// positions the vertex shader would draw, including a joint between a rigid
// strip and vertices the game has already placed in camera space.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "motion.h"
#include "pc.h"

GxState gx;
TevKey gx_last_tev;
GxCalledList gx_called_list;
Vertex *gx_reserved;
unsigned gx_xf_written[XF_PARTS],gx_used_maps;
int gx_draw_unchanged,pc_shared=1;
static int rate=60,playing=1;
int pc_fps(void) { return rate; }
int pc_gpu_samples(void) { return pc_samples(); }
int pc_gameplay(void) { return playing; }
static int ui;
int pc_ui_scene(void) { return ui; }
int pc_in_game(void) { return playing; }
uint64_t pc_profile_start(void) { return 0; }
void pc_profile_end(int phase,uint64_t t) { (void)phase; (void)t; }
void pc_shader_reset(void) {}
static unsigned batches,selected[4],selection_count;
void pc_prepare_programs(const GxRecipe *keys,unsigned count,GxShader *out) {
    assert(count==2 && !pc_recorder);
    assert(keys[0].tev.stages==2 && keys[0].vertex.has_normal);
    assert(keys[1].tev.stages==3 && keys[1].state.depth_write);
    out[0]=20;
    out[1]=30;
    batches++;
}
static void use_shader(GxShader shader) {
    assert(selection_count<4);
    selected[selection_count++]=shader;
}
static void use_state(const GxRenderState *state) { assert(state->depth_write); }
void pc_read_exposed(void) {}

static const GxRectangle area={0,0,640,480};
static float matrix[24],samples[4][7],joints[4][7];
static int draws,intermediates,expected_draws=4;
static float marks[4][11],opacity[4];
static void reset(const GxClear *clear) {
    assert(clear->color_write && clear->depth_write);
    draws=0;
}
static void constants(int slot,const void *data,size_t n) {
    assert(slot==CONSTANTS_MATRICES && (n==12*sizeof(float) || n==sizeof matrix));
    memcpy(matrix,data,n);
}
// A light-space mesh, colour copy, receiver and two unrelated draws.
// The projection uses a different index from the texture map.
static char texture[2];
static float project[4],receiver[4][7],atlas[4],rain[4][6];
static void bind(int map,GxTexture *t,const GxSampling *sampling) {
    assert(map==2 && t && sampling->magnify_linear);
}
static void copy(GxTexture *t,const GxRectangle *from,int w,int h,GxChannels channels,int smooth) {
    (void)channels;
    assert(draws==1 && t==(GxTexture *)texture && from->width==area.width && w==320 && h==240 && smooth);
}
static void send(const void *data,int count) {
    const Vertex *points=data;
    if (count==24) {
        for (int i=0;i<6;i++) rain[pc_sample][i]=matrix[3]+points[4*i].position[0];
        draws++;
        return;
    }
    if (count==4) {
        assert(draws>=1 && draws<expected_draws);
        marks[pc_sample][draws-1]=matrix[3]+points->position[0];
        atlas[pc_sample]=points->uv[0][0];
        opacity[pc_sample]=points->color[0][3];
        draws++;
        return;
    }
    assert(draws<7 && count==3);
    receiver[pc_sample][draws]=matrix[15];
    if (draws==1) project[pc_sample]=matrix[15];
    const Vertex *v=data;
    for (int i=0;i<2;i++) {
        const float *m=matrix+4*v[i].matrix[VERTEX_MATRIX_POSITION];
        const float *p=v[i].position;
        float x=m[0]*p[0]+m[1]*p[1]+m[2]*p[2]+m[3];
        if (i==0) samples[pc_sample][draws]=x;
        else joints[pc_sample][draws]=x;
    }
    draws++;
}
static void draw(int type,int count) { assert((type==PRIM_QUADS && count==24) || (type==PRIM_TRIANGLES && count==3) || (type==PRIM_STRIP && (count==3 || count==4))); }
const GxBackend gx_backend_vulkan={.shader_use=use_shader,.render_state=use_state,.texture_bind=bind,.copy_color=copy,.clear=reset,.constants_send=constants,.vertices_send=send,.draw=draw};
const GxBackend *gx_backend=&gx_backend_vulkan;
void pc_vk_sample(const GxRectangle *from) {
    assert(from==&area && draws==expected_draws && pc_sample==++intermediates);
}

static void triangle(float offset,float x,int player,int hud) {
    float m[12]={1,0,0,offset,0,1,0,0,0,0,1,-30};
    memcpy(gx.xf,m,sizeof m);
    gx.xf[0x1026]=hud;
    pc_draw_material(player?0xe142ac0ace6df3b2ull:0);
    Vertex v[3]={0};
    v[0].position[0]=x;
    pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
    pc_sink()->vertices_send(v,3);
    pc_sink()->draw(PRIM_TRIANGLES,3);
}
static void frame(float x,int expected) {
    intermediates=0;
    pc_set_samples(rate);
    pc_start_frame();
    GxClear clear={.area=area,.color_write=1,.depth_write=1};
    pc_sink()->clear(&clear);
    triangle(x,0,0,0);
    triangle(x,1,1,0);
    triangle(0,x+1,1,0);
    triangle(0,7,0,1);
    pc_finish_frame(&area);
    assert(intermediates==expected && pc_sample==0 && draws==4);
    assert(samples[0][0]==x && samples[0][1]==x+1 && samples[0][2]==x+1);
    for (int i=0;i<=expected;i++) assert(samples[i][3]==7);
}
// Camera rotation around an offset pivot. The first point is rigid,
// the second is already in camera space. They meet at the same joint.
static int animated_end;
static void actor(float angle,float x,int changed) {
    float c=cosf(angle),s=sinf(angle);
    float m[24]={c,-s,0,x-12000*c,s,c,0,-12000*s,0,0,1,-30,
                 1,0,0,0,0,1,0,0,0,0,1,0};
    Vertex v[3]={0};
    v[0].position[0]=12000;
    v[1].matrix[VERTEX_MATRIX_POSITION]=3;
    v[1].position[0]=x;
    v[1].position[2]=-30;
    v[1].uv[0][0]=changed;
    v[2].position[0]=12001;
    if (animated_end) {
        v[2]=v[1];
        v[2].position[0]+=1;
    }
    gx_called_list.address=42;
    pc_draw_material(0);
    gx.xf[0x1026]=0;
    pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
    pc_sink()->vertices_send(v,3);
    pc_sink()->draw(PRIM_TRIANGLES,3);
}

static void actors(float angle,float x,float y,int changed,int expected) {
    intermediates=0;
    pc_set_samples(rate);
    pc_start_frame();
    GxClear clear={.area=area,.color_write=1,.depth_write=1};
    pc_sink()->clear(&clear);
    actor(angle,x,changed);
    actor(angle,y,0);
    gx_called_list.address=0;
    triangle(x,0,0,0);
    triangle(0,7,0,1);
    pc_finish_frame(&area);
    assert(intermediates==expected && draws==4 && !pc_sample);
    assert(fabsf(samples[0][0]-x)<.002f && joints[0][0]==x);
    assert(fabsf(samples[0][1]-y)<.002f && joints[0][1]==y);
    for (int i=0;i<=expected;i++) assert(samples[i][3]==7);
}
static void check_actor(int sample,int index,float x) {
    assert(fabsf(samples[sample][index]-x)<.002f);
    assert(fabsf(joints[sample][index]-x)<.002f);
}

static void orbs(float camera,float a,float b,int expected) {
    intermediates=0;
    pc_set_samples(rate);
    pc_start_frame();
    GxClear clear={.area=area,.color_write=1,.depth_write=1};
    pc_sink()->clear(&clear);
    triangle(camera,0,0,0);
    triangle(0,7,0,1);
    gx.xf[0x1026]=0;
    gx.bp[0x41]=0x543d;
    pc_draw_material(0x5e9d24b942b9dba5ull);
    float m[12]={1,0,0,camera,0,1,0,0,0,0,1,-60};
    memcpy(gx.xf,m,sizeof m);
    pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
    for (int i=0;i<2;i++) {
        Vertex v[3]={0};
        v[0].position[0]=v[1].position[0]=i?b:a;
        v[2].position[0]=v[0].position[0]+2;
        pc_sink()->vertices_send(v,3);
        pc_sink()->draw(PRIM_STRIP,3);
    }
    pc_finish_frame(&area);
    assert(intermediates==expected && samples[0][2]==camera+a && samples[0][3]==camera+b);
}

static void lock_on(int x,int glow,int pieces) {
    expected_draws=1+glow+pieces;
    intermediates=0;
    pc_start_frame();
    GxClear clear={.area=area,.color_write=1,.depth_write=1};
    pc_sink()->clear(&clear);
    triangle(0,0,0,0);
    gx.xf[0x1026]=1;
    for (int i=1-glow;i<=pieces;i++) {
        gx.bp[0x41]=i?0x54bd:0x543d;
        pc_draw_material(i==0 || i==2?0x7a9f160752d67967ull:0x67aecfda3a9aa3a1ull);
        Vertex v[4]={0};
        v[0].position[0]=x+i;
        pc_sink()->vertices_send(v,4);
        pc_sink()->draw(PRIM_STRIP,4);
    }
    pc_finish_frame(&area);
    assert(intermediates==3);
}

static void begin_effects(void) {
    intermediates=0;
    expected_draws=4;
    pc_set_samples(rate);
    pc_start_frame();
    GxClear clear={.area=area,.color_write=1,.depth_write=1};
    pc_sink()->clear(&clear);
}

// Three distinct display lists use the same world-to-view transform.
// The last one's first point is near the eye, but its second point
// joins the distant neighbours. The fourth draw uses an unrelated view.
static void scenery(float x,int split,int expected) {
    begin_effects();
    for (int i=0;i<4;i++) {
        float tx=i==3?x+100:split && i==1?-x:x;
        float m[12]={1,0,0,tx,0,1,0,0,0,0,1,-100};
        Vertex v[3]={0};
        if (i>=2) v[0].position[2]=100;
        gx.xf[0x1026]=0;
        gx_called_list.address=100+i;
        pc_draw_material(0);
        pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
        pc_sink()->vertices_send(v,3);
        pc_sink()->draw(PRIM_TRIANGLES,3);
    }
    gx_called_list.address=0;
    pc_finish_frame(&area);
    assert(intermediates==expected && draws==4);
    assert(joints[0][2]==x && joints[0][3]==x+100);
}

// The same rotating model is submitted once per visible pickup. Its
// first vertex moves even when the centre is stationary in the world.
static void pickups(float pan,float angle,const float *centres,int count,int expected) {
    begin_effects();
    expected_draws=count+2;
    gx.xf[0x1026]=0;
    pc_draw_material(0);
    for (int i=0;i<expected_draws;i++) {
        float m[12]={1,0,0,pan,0,1,0,0,0,0,1,-160};
        Vertex v[3]={0};
        gx_called_list.address=i<2?300+i:302;
        if (i>=2) {
            m[0]=m[10]=cosf(angle);
            m[2]=sinf(angle);
            m[8]=-m[2];
            m[3]+=centres[i-2];
            m[7]=5;
            m[11]=-100;
            v[0].position[0]=2;
        }
        pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
        pc_sink()->vertices_send(v,3);
        pc_sink()->draw(PRIM_STRIP,3);
    }
    gx_called_list.address=0;
    pc_finish_frame(&area);
    assert(intermediates==expected && draws==expected_draws);
    for (int i=0;i<count;i++) assert(joints[0][i+2]==pan+centres[i]);
}

static void repeated_models(void) {
    rate=60;
    pickups(0,0,(float[]){0,10,20},3,0);
    // A newly visible object is nearest the old first one. The last
    // one has been collected. The two survivors change draw order.
    pickups(9,.2f,(float[]){-10,10,0},3,1);
    assert(joints[1][2]==-1);
    assert(joints[1][3]==14.5f && joints[1][4]==4.5f);
    assert(fabsf(samples[1][3]-(14.5f+1+cosf(.2f)))<1e-5f);
    rate=120;
    pickups(-3,.4f,(float[]){0,10},2,3);
    for (int i=1;i<=3;i++) {
        assert(joints[i][2]==9-3*i);
        assert(joints[i][3]==19-3*i);
    }
    // An independently moving pair keeps its normal interpolation.
    pickups(-3,.5f,(float[]){1,11},2,3);
    assert(joints[2][2]==-2.5f && joints[2][3]==7.5f);
    // Both copies of the survivor must use the same prior transform,
    // even when the previous frame only drew it once.
    pickups(6,.6f,(float[]){-9,1,1},3,3);
    assert(joints[2][2]==-3);
    assert(joints[2][3]==2.5f && joints[2][4]==2.5f);
    pickups(-3,.7f,(float[]){1},1,3);
    assert(joints[2][2]==2.5f); // last visible instance
    pickups(900,.8f,(float[]){1,11},2,0); // cut
    // Too much motion to interpolate the survivor. An unrelated
    // neighbour happens to be inside the displacement limit.
    pickups(936,.9f,(float[]){1},1,3);
    assert(joints[2][2]==937);
}

// Four scenery keys share a view now, but previously split their vote
// evenly. Distinguish upload rounding from genuinely different views.
static void split_reference(float separation) {
    rate=60;
    for (int step=0;step<2;step++) {
        begin_effects();
        expected_draws=step?5:6;
        for (int i=0;i<expected_draws;i++) {
            gx_called_list.address=i<4?400+i:404;
            float x=step?9:i<2?0:i<4?separation:10*(i-4);
            float m[12]={1,0,0,x,0,1,0,i>=4?5:0,0,0,1,-100};
            Vertex v[3]={0};
            pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
            pc_sink()->vertices_send(v,3);
            pc_sink()->draw(PRIM_STRIP,3);
        }
        gx_called_list.address=0;
        pc_finish_frame(&area);
    }
    assert(intermediates==1 && joints[0][4]==9);
    assert(joints[1][0]==4.5f && joints[1][2]==(9+separation)*.5f);
}

// One view rotates and pans. Another independently supported view can
// either miss every pivot or point to a different previous instance.
static void competing_views(int conflict) {
    for (int step=0;step<2;step++) {
        begin_effects();
        expected_draws=step?5:7;
        float c=step?cosf(.2f):1,s=step?sinf(.2f):0;
        float pan=step?9:0;
        float second=step?(conflict?40:32):30;
        for (int i=0;i<expected_draws;i++) {
            gx_called_list.address=i<4?500+i:504;
            float m[12]={c,0,s,pan,0,1,0,0,-s,0,c,-100};
            if (i>=2) {
                float x=i<4?second:(step?10:10*(i-4));
                m[3]+=x*c;
                if (i>=4) m[7]=5;
                m[11]-=x*s;
            }
            Vertex v[3]={0};
            pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
            pc_sink()->vertices_send(v,3);
            pc_sink()->draw(PRIM_STRIP,3);
        }
        gx_called_list.address=0;
        pc_finish_frame(&area);
    }
    // With conflicting evidence retain the nearest match, at x=20.
    assert(intermediates==1);
    assert(joints[1][4]==(joints[0][4]+(conflict?20:10))*.5f);
}

static void shadow_pass(float x,int other) {
    begin_effects();
    gx.bp[0x40]=0x17;
    gx_called_list.address=77;
    gx_used_maps=0;
    triangle(x,1,0,1);
    pc_sink()->copy_color((GxTexture *)texture,&area,320,240,(GxChannels){0},1);
    pc_sink()->texture_bind(2,(GxTexture *)(texture+other),&(GxSampling){.magnify_linear=1});
    gx_used_maps=4;
    gx_last_tev.stages=1;
    gx_last_tev.stage[0]=(TevStage){.reads_texture=1,.texture_on=1,.map=2,.coordinate=1};
    gx.xf[0x1041]=6;
    gx.xf[0x1026]=0;
}

// Two views of three surfaces. Only the third strip's anchor crosses
// its counterpart in the other view. All second vertices meet, and
// each surface has its own position-generated shadow coordinates.
static void crossing_views(int step) {
    shadow_pass(0,0);
    expected_draws=7;
    for (int side=1;side>=-1;side-=2) {
        for (int i=0;i<3;i++) {
            gx_called_list.address=200+i;
            float m[24]={1,0,side*.25f,side*(4-6*step),0,1,0,0,0,0,1,-100,
                         1,0,0,side*.25f+(step+i)*.125f,0,1,0,0,0,0,0,1};
            Vertex v[3]={0};
            v[0].position[2]=i==2?0:40;
            v[1].position[2]=40;
            for (int k=0;k<3;k++) v[k].matrix[VERTEX_MATRIX_COORDINATE+1]=3;
            pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
            pc_sink()->vertices_send(v,3);
            pc_sink()->draw(PRIM_TRIANGLES,3);
        }
    }
    gx_used_maps=gx_called_list.address=gx.bp[0x40]=0;
    pc_finish_frame(&area);
    assert(intermediates==step*3 && draws==7);
    for (int i=0;i<=intermediates;i++) {
        float t=i?i*.25f:step;
        for (int j=1;j<=6;j++) {
            int side=j<=3?1:-1;
            assert(joints[i][j]==side*(14-6*t));
            assert(receiver[i][j]==side*.25f+(t+(j-1)%3)*.125f);
        }
    }
}
static void shadows(float x,int other,int expected) {
    shadow_pass(x,other);
    gx_called_list.address=79;
    float m[24]={1,0,0,-x,0,1,0,0,0,0,1,-30,
                 1,0,0,x/16,0,1,0,0,0,0,0,1};
    Vertex v[3]={0};
    for (int i=0;i<3;i++) v[i].matrix[VERTEX_MATRIX_COORDINATE+1]=3;
    pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
    pc_sink()->vertices_send(v,3);
    pc_sink()->draw(PRIM_TRIANGLES,3);
    gx_used_maps=gx_called_list.address=gx.bp[0x40]=0;
    triangle(x,1,1,0);
    triangle(0,7,0,1);
    pc_finish_frame(&area);
    assert(intermediates==expected && project[0]==x/16 && samples[0][0]==x+1);
    for (int i=1;i<=expected;i++) {
        float t=x-4+4.f*i/(expected+1);
        assert(samples[i][1]==-t && samples[i][2]==t+1 && samples[i][3]==7);
        assert(samples[i][0]==(other?x:t)+1 && project[i]==(other?x:t)/16);
    }
}

static void particles(int step,int expected) {
    begin_effects();
    triangle(0,0,0,1); // no rigid draws to seed this scene
    gx.xf[0x1026]=0;
    gx.bp[0x41]=0x54bd;
    pc_draw_material(123);
    Vertex v[24]={0};
    for (int i=0;i<3;i++) {
        float m[12]={1,0,0,step*4,0,1,0,0,0,0,1,-600};
        if (i<2) m[3]+=((i+step)%2)*20;
        int count=i==2?24:4;
        for (int j=0;j<count;j++) {
            v[j].uv[0][0]=step+(j%4)/4.f;
            v[j].position[0]=i<2?0:(j/4)*(step && j>=20?24:2)+step;
        }
        memcpy(gx.xf,m,sizeof m);
        pc_sink()->constants_send(CONSTANTS_MATRICES,m,sizeof m);
        pc_sink()->vertices_send(v,count);
        pc_sink()->draw(i==2?PRIM_QUADS:PRIM_STRIP,count);
    }
    pc_finish_frame(&area);
    assert(intermediates==expected && marks[0][0]==step*24 && rain[0][0]==step*5);
    for (int i=1;i<=expected;i++) {
        float t=(float)i/(expected+1);
        assert(marks[i][0]==20+4*t && marks[i][1]==4*t && atlas[i]==1);
        for (int j=0;j<5;j++) assert(rain[i][j]==j*2+5*t);
        assert(rain[i][5]==125); // recycled drop, even far from camera
    }
}

static void selection(float x,float uv,int copies,int expected) {
    intermediates=0;
    expected_draws=1+copies;
    pc_set_samples(rate);
    pc_start_frame();
    GxClear clear={.area=area,.color_write=1,.depth_write=1};
    pc_sink()->clear(&clear);
    triangle(0,0,0,1);
    Vertex v[4]={0};
    v->position[0]=x;
    v->color[0][3]=x/16;
    v->uv[0][0]=uv;
    pc_draw_material(123);
    if (uv<0) pc_menu_piece(UI_PAUSE_FLAME);
    for (int i=0;i<copies;i++) {
        pc_sink()->vertices_send(v,4);
        pc_sink()->draw(PRIM_STRIP,4);
    }
    pc_finish_frame(&area);
    assert(intermediates==expected && draws==expected_draws);
    assert(marks[0][0]==x && opacity[0]==x/16);
    for (int i=1;i<=expected;i++) {
        float sample=x-4+4.f*i/(expected+1);
        assert(marks[i][0]==sample && opacity[i]==sample/16 && atlas[i]==uv);
    }
}

// With this orthographic transform, materials 21 and 35 both start in
// slot 291. Reversing submission order must still animate both halves.
static void cursor_pair(int reverse,int tabs) {
    memset(&gx,0,sizeof gx);
    intermediates=0;
    expected_draws=3;
    pc_set_samples(60);
    pc_start_frame();
    pc_sink()->clear(&(GxClear){.area=area,.color_write=1,.depth_write=1});
    triangle(0,0,0,1);
    for (int i=0;i<2;i++) {
        int upper=i^reverse;
        Vertex v[4]={0};
        v->position[0]=10*upper+4*reverse;
        pc_draw_material(tabs?21:upper?21:35);
        if (tabs) pc_menu_part(UI_CHAPTER,upper);
        pc_sink()->vertices_send(v,4);
        pc_sink()->draw(PRIM_STRIP,4);
    }
    pc_finish_frame(&area);
    assert(intermediates==reverse);
    if (reverse) assert(marks[1][0]==12 && marks[1][1]==2);
}

static void menus(void) {
    for (int i=0;i<PC_VISIBLE;i++) {
        assert(pc_row_hit(PC_LEFT,pc_row_y(i))==i);
        assert(pc_row_hit(PC_LEFT+PC_WIDTH-1,pc_row_y(i)+PC_BAR/2)==i);
    }
    assert(pc_row_hit(PC_LEFT-1,PC_FIRST_Y)==-1);
    assert(pc_row_hit(PC_LEFT,pc_row_y(PC_VISIBLE))==-1);
    for (int i=0;i<MAIN_QUIT;i++) {
        MenuStep enter=main_step(i,MAIN_QUIT);
        assert(enter.from==i && enter.to==enter.extra && enter.extra<MAIN_QUIT);
        for (int dir=-1;dir<=1;dir++) {
            int target=main_return(i,dir<0,dir>0);
            assert(target==(dir<0?2+i%2:dir>0?i%2:i));
            MenuStep leave=main_step(MAIN_QUIT,target);
            assert(leave.from==leave.extra && leave.to==target && leave.from!=leave.to);
        }
    }
    PauseLayout layout={411,24,32},shifted={400,20,30};
    assert(pause_hit((PauseLayout){0},0)==-1);
    assert(pause_hit(layout,318)==-1 && pause_hit(layout,439)==-1);
    for (int i=0;i<=PAUSE_QUIT;i++) {
        assert(pause_hit(layout,pause_top(layout,i)+layout.height*.5f)==i);
        assert(pause_hit(shifted,335+i*20)==i);
        if (!i) continue;
        MenuStep down=pause_step(i-1,i),up=pause_step(i,i-1);
        assert(down.to==down.from+1 && down.to<=3);
        assert(up.to==down.from && up.from==down.to && up.extra==down.extra);
    }
    playing=0;
    ui=MAIN_PAGE*2;
    cursor_pair(0,0);
    cursor_pair(1,0);
    ui++; // identical chapter artwork, selected tab submitted last
    cursor_pair(0,1);
    cursor_pair(1,1);
    rate=60;
    selection(0,0,1,0);
    selection(4,0,1,1);
    rate=120;
    selection(8,0,1,3);
    gx.xf[0x1020]++; // same page, incompatible projection
    selection(12,0,1,0);
    ui--; // live aspect change
    selection(16,0,1,0);
    ui=PAUSE_PAGE*2;
    selection(0,0,1,0);
    selection(4,1,1,0); // changed artwork
    selection(8,1,2,0); // ambiguous
    selection(12,1,1,0);
    selection(0,-1,1,0);
    rate=0;
    selection(4,-2,1,3); // animated emitter, current UVs
    rate=30;
    selection(8,-2,1,0);
    ui=0;
}

int main(void) {
    frame(0,0);  // backend change
    frame(0,0);  // acquire history
    frame(4,1);
    assert(samples[1][0]==2 && samples[1][1]==3 && samples[1][2]==3);
    rate=120;
    frame(8,3);
    for (int i=1;i<=3;i++) {
        assert(samples[i][0]==4+i);
        assert(samples[i][1]==5+i && samples[i][2]==5+i);
    }
    int shown=0;
    uint64_t first=0;
    for (int i=0;i<4;i++) assert(pc_choose_sample(3,&shown,&first,1,100+i*8333333)==(i+1)%4);
    rate=0;
    shown=0;
    assert(pc_choose_sample(3,&shown,&first,1,10)==1);
    assert(pc_choose_sample(3,&shown,&first,1,1000)==1);
    assert(pc_choose_sample(3,&shown,&first,1,8400000)==2);
    assert(pc_choose_sample(3,&shown,&first,1,17000000)==3);
    assert(pc_choose_sample(3,&shown,&first,1,26000000)==0);
    frame(900,0); // camera cut
    rate=30;
    frame(901,0);
    rate=60;
    frame(902,0);
    playing=0;
    frame(903,0);
    playing=1;
    actors(0,0,10,0,0);
    actors(.15f,3,4,0,1);
    check_actor(1,0,1.5f);
    check_actor(1,1,7); // both current instances were closest to the first
    rate=120;
    actors(.3f,5,8,0,3);
    for (int i=1;i<=3;i++) {
        check_actor(i,0,3+.5f*i);
        check_actor(i,1,4+i);
    }
    actors(.31f,6,9,1,3);
    assert(joints[1][0]==6); // incompatible UV layout keeps the new strip
    actors(.31f,800,900,1,0);

    // An animated last point must not invalidate the rigid row's key.
    animated_end=1;
    rate=60;
    actors(.1f,0,10,0,0);
    actors(.2f,2,12,0,1);
    check_actor(1,0,1);
    check_actor(1,1,11);

    // A mid-frame GPU read drains the recorder. Neither half of a
    // previously matched joint can be carried across the missing frame.
    pc_start_frame();
    actor(.21f,3,0);
    draws=0;
    pc_flush_frame();
    assert(!pc_recorder && draws==1);
    pc_finish_frame(&area);
    actors(.22f,4,14,0,0);
    actors(.23f,6,16,0,1);
    check_actor(1,0,5);
    check_actor(1,1,15);
    orbs(1,0,10,1);
    orbs(5,11,1,1); // reordered, shared camera and changing vertices
    assert(samples[1][2]==13.5f && samples[1][3]==3.5f);
    rate=120;
    orbs(8,12,40,3); // second orb was collected and a new one appeared
    for (int i=1;i<=3;i++) assert(samples[i][2]==16+i && samples[i][3]==48);
    lock_on(50,0,10);
    lock_on(58,1,10);
    assert(marks[1][0]==58); // new glow, existing ring
    for (int i=1;i<=10;i++) {
        assert(marks[0][i]==58+i);
        assert(marks[1][i]==52+i && marks[3][i]==56+i);
    }
    lock_on(250,0,10);
    assert(marks[1][0]==251); // target switch
    lock_on(254,0,0);
    lock_on(258,0,10);
    assert(marks[1][0]==259); // re-acquisition
    // Uneven presentation, missed slots and 144 Hz Unlimited polling.
    shown=0;
    assert(pc_choose_sample(3,&shown,&first,1,1)==1);
    assert(pc_choose_sample(3,&shown,&first,1,16800001)==3);
    assert(pc_choose_sample(3,&shown,&first,1,35000001)==0);
    rate=0;
    shown=0;
    int sequence[]={1,1,2,3,0};
    for (int i=0;i<5;i++) assert(pc_choose_sample(3,&shown,&first,1,1+i*6944444)==sequence[i]);
    // At 144 Hz the first poll can be almost a refresh late. The last
    // of four polls still needs to reach the native endpoint.
    shown=0;
    for (int i=0;i<4;i++)
        assert(pc_choose_sample(3,&shown,&first,1,6000001+i*6944444)==(i+1)%4);
    shown=0;
    assert(pc_choose_sample(3,&shown,&first,1,17000001)==3);
    assert(pc_choose_sample(3,&shown,&first,1,26000001)==0);
    rate=30;
    shadows(0,0,0);
    rate=60;
    shadows(0,0,0);
    shadows(4,0,1);
    rate=120;
    shadows(8,0,3);
    shadows(12,1,3); // another colour texture bound to the same map
    playing=0;
    shadows(12,0,0);
    playing=1;
    shadows(12,0,0);
    shadows(16,0,3);
    shadows(900,0,0); // cut
    particles(0,0);
    particles(1,3);
    scenery(0,0,0);
    scenery(20,0,3);
    for (int i=1;i<=3;i++) {
        assert(joints[i][0]==5*i && joints[i][1]==5*i && joints[i][2]==5*i);
        assert(joints[i][3]==120); // no support for this camera
    }
    scenery(900,0,0); // cut, even though all three matrices agree
    scenery(10,1,0);
    scenery(0,0,3);
    assert(joints[1][2]==0); // two prior cameras disagree
    crossing_views(0);
    crossing_views(1);
    repeated_models();
    split_reference(0x1p-20f);
    assert(joints[1][4]==4.5f); // pivot verified despite a split vote
    split_reference(10);
    assert(joints[1][4]==9.5f); // conflicting views keep the original match
    competing_views(0);
    competing_views(1);
    // First-use preparation must preserve draw order, including when an
    // immediate read drains the frame before a regular present.
    pc_set_samples(30);
    for (int flush=0;flush<=1;flush++) {
        selection_count=0;
        pc_start_frame();
        TevKey tev={.stages=2};
        VertexKey vertex={.has_normal=1};
        gx.xf[0x1026]=1;
        assert(!pc_defer_shader(&tev,&vertex));
        gx.xf[0x1026]=0;
        assert(pc_defer_shader(&tev,&vertex));
        pc_sink()->shader_use(10);
        tev.stages=3;
        assert(pc_defer_shader(&tev,&vertex));
        pc_sink()->render_state(&(GxRenderState){.depth_write=1});
        tev.stages=2;
        assert(pc_defer_shader(&tev,&vertex));
        assert(!selection_count);
        if (flush) pc_flush_frame();
        pc_finish_frame(&area);
        assert(!pc_recorder && batches==(unsigned)flush+1 && selection_count==4);
        assert(selected[0]==20 && selected[1]==10 && selected[2]==30 && selected[3]==20);
        assert(!pc_defer_shader(&tev,&vertex));
    }
    menus();
    puts("Verified shared views, distant pivots, instancing, rigid and skinned joints, projected shadows, sprites, weather, HUD, cadence, cuts and menus");
}
