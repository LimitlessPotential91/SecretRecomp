// SPDX-License-Identifier: GPL-3.0-or-later
// Draw menu labels with the game's own materials. Only the PC pages and
// help text need an SDL surface. The book and cursor animations stay in GX.
#include "pc.h"
#include "gx.h"
#include "gx_backend.h"
#include "motion.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static SDL_Surface *page;
static SDL_Surface *front[2];
static unsigned revision=2;
// Updated with the surface under lock. The GX thread snapshots these
// together so a rapid page switch cannot move the old page's cursor.
static int painted_menu,painted_y;
static int overlay;
static int display_row,display_focus;
static float row_alpha,row_offset;
static _Atomic int mode;
static void *font;
static SDL_Surface *(*blended)(void *,const char *,size_t,SDL_Color);
static SDL_Renderer *fallback;
static void init_font(void) {
    page=SDL_CreateSurface(640,480,SDL_PIXELFORMAT_RGBA32);
    if (!page) return;
#ifdef _WIN32
    const char *lib="SDL3_ttf.dll";
#else
    const char *lib="libSDL3_ttf.so.0";
#endif
    SDL_SharedObject *dll=SDL_LoadObject(lib);
    if (dll) {
        bool (*init)(void)=(void *)SDL_LoadFunction(dll,"TTF_Init");
        void *(*open_font)(const char *,float)=(void *)SDL_LoadFunction(dll,"TTF_OpenFont");
        blended=(void *)SDL_LoadFunction(dll,"TTF_RenderText_Blended");
        const char *paths[]={"C:/Windows/Fonts/timesbd.ttf",
            "/usr/share/fonts/liberation-serif-fonts/LiberationSerif-Bold.ttf",
            "/usr/share/fonts/truetype/liberation2/LiberationSerif-Bold.ttf",
            "/usr/share/fonts/google-noto/NotoSerif-Bold.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf",
            "/usr/share/fonts/TTF/DejaVuSerif-Bold.ttf"};
        if (open_font && blended && init && init())
            for (unsigned i=0;i<SDL_arraysize(paths) && !font;i++) font=open_font(paths[i],36);
    }
    if (!font) fallback=SDL_CreateSoftwareRenderer(page);
}
#define INK 0x321308
#define GOLD 0xffe59a
#define WHITE 0xfff6da
static void words(const char *s,int x,int y,int h,int maxw,unsigned rgb) {
    SDL_Color c={rgb>>16,rgb>>8,rgb,255};
    if (font) {
        SDL_Surface *line=blended(font,s,0,c);
        if (!line) return;
        int w=SDL_min(maxw,line->w*h/line->h);
        SDL_BlitSurfaceScaled(line,NULL,page,&(SDL_Rect){x,y-h/2,w,h},SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(line);
    } else if (fallback) {
        float scale=SDL_min(h/10.f,maxw/(8.f*strlen(s)));
        SDL_SetRenderScale(fallback,scale,scale);
        SDL_SetRenderDrawColor(fallback,c.r,c.g,c.b,255);
        SDL_RenderDebugText(fallback,x/scale,y/scale-4,s);
        SDL_FlushRenderer(fallback);
    }
}
static void help(const char *msg) {
    words(msg,104,401,24,432,INK);
    words(msg,103,400,24,432,WHITE);
}
static void highlight(int x,int y,int w) {
    for (int i=0;i<PC_BAR;i++) {
        int pad=(int)fabsf(i-(PC_BAR-1)*.5f);
        SDL_FillSurfaceRect(page,&(SDL_Rect){x+pad,y+i-PC_BAR/2,w-2*pad,1},
            SDL_MapSurfaceRGBA(page,102+pad*3,24+pad*2,6,205));
    }
}
enum { PARTY_HELP=9 };
static void paint(int state) {
    SDL_ClearSurface(page,0,0,0,0);
    painted_menu=0;
    if (state==PARTY_HELP) {
        help("Party Mode is unavailable until a future update.");
        return;
    }
    if (state==2) {
        help(confirm_quit?"Select again to quit. Back cancels.":"Close the game and return to the desktop.");
        return;
    }
    if (state==8) {
        for (int i=0;i<286;i++) {
            int shade=SDL_min(36,SDL_min(i,285-i));
            SDL_FillSurfaceRect(page,&(SDL_Rect){0,42+i,1,1},
                SDL_MapSurfaceRGBA(page,195+shade,142+shade,59+shade,246));
        }
    }
    if (!menu) return;
    if (party_warning) {
        words("PARTY MODE WARNING",109,69,25,420,INK);
        words("Party Mode is unsupported and has not been fully",109,112,21,422,INK);
        words("tested. You may encounter graphical issues,",109,138,21,422,INK);
        words("crashes, softlocks or other unexpected behaviour.",109,164,21,422,INK);
        words("Proceed at your own risk.",109,209,22,418,INK);
        highlight(92,278,225);
        highlight(323,278,228);
        words("Back to cancel",139,278,21,165,WHITE);
        words("Accept to enable",364,278,21,168,WHITE);
        help("Enable Party Mode for this session only?");
        return;
    }
    const char *title[]={"","PC SETTINGS","KEYBOARD AND MOUSE","CONTROLLER","DEBUG MENU"};
    words(title[menu],106,65,26,313,INK);
    char count[40];
    snprintf(count,sizeof count,"%d  /  %d",row+1,rows());
    words(count,465,65,20,76,INK);
    int first=first_row();
    // Pack the selector into the unused top margin. Its position is
    // geometry, independent of the text and the pause backdrop.
    painted_menu=menu;
    painted_y=pc_row_y(row-first);
    highlight(PC_LEFT,PC_BAR/2,PC_WIDTH);
    for (int i=first;i<SDL_min(first+PC_VISIBLE,rows());i++) {
        int y=pc_row_y(i-first), hot=row==i;
        const char *name,*val;
        if (menu==4) {
            static const char *names[]={"Performance Logging","All Missions Unlocked","All Skills Unlocked",
                                         "Sonic Level Override","Crash and Hang Logging",
                                         "Enable Experimental Party Mode","Return"};
            name=names[i];
            if (i==PARTY_ROW) val=pc_main_blocked(MAIN_PARTY)?"Off":"On";
            else val=i==DEBUG_RETURN_ROW?">":setting_value(LOGGING+i);
        } else if (menu==1) {
            name=options[i];
            val=i<KEY_ROW?setting_value(i):">";
            if (i==AA && config.option[UPSCALE]) val="Disabled";
        } else {
            name=actions[action_order[i]];
            val=capturing && hot?"Listening...":label(config.binding[menu-2][action_order[i]]);
        }
        words(name,109,y,21,menu==4 && i==PARTY_ROW?260:233,hot?WHITE:INK);
        words(val,menu==4?411:376,y,21,menu==4?126:161,hot?GOLD:INK);
    }
    if (menu==4) {
        words(pc_test_session()?"Test session. Progress is discarded on exit.":
            "Progression overrides make saves temporary.",109,pc_row_y(rows()),21,418,INK);
        words("Turn those off and relaunch to save normally.",109,pc_row_y(rows()+1),20,418,INK);
    }
    const char *hint="Use Left or Right to change a setting.";
    if (menu==1 && row==UPSCALE) hint="Lower the internal resolution for faster rendering.";
    if (menu==1 && row==VSYNC) hint="Synchronize frames with your display.";
    if (menu==1 && row==AA && config.option[UPSCALE]) hint="Select Native render scale to change anti-aliasing.";
    if (menu==1 && row>=KEY_ROW) hint="Select to continue. Back saves your settings.";
    if (menu==4) {
        static const char *hints[]={
            "Log frame timings and game events to CSV.",
            "Open all worlds and missions in the test save.",
            "Make all skills available in the test save.",
            "Off uses your saved level. Select 1 to 99.",
            "Record crashes and stalls in a separate log.",
            PARTY_MODE_ENABLED_BY_DEFAULT?"Party Mode is enabled by default.":
                "Allow Party Mode until you exit the game.",
            "Return to PC Settings."
        };
        hint=test_save_failed?"Unable to create the test save.":hints[row];
    }
    if (menu==2 || menu==3) hint=capturing?"Choose a new input. Escape cancels.":"Select to rebind. Delete clears the binding.";
    help(save_failed?"Could not write PCSettings.ini":hint);
}

void pc_book(void) {
    // Pre-render the two book states on the UI thread. The GX thread can
    // then select the right text during the very first animated draw.
    if (!page) {
        pthread_mutex_lock(&lock);
        init_font();
        if (page) {
            SDL_ClearSurface(page,0,0,0,0);
            words("PC SETTINGS",111,192,22,220,INK);
            front[0]=SDL_DuplicateSurface(page);
            help("Adjust graphics, controls and performance.");
            front[1]=SDL_DuplicateSurface(page);
        }
        pthread_mutex_unlock(&lock);
    }
    static Config saved;
    int selection=pc_main_selection();
    int state=pc_paused()?(menu?8:6+focus_pause):menu?5:
        (pc_options_visible() || pc_child_visible())?3+focus_pc:selection<0?0:
        focus_quit?2:pc_main_blocked(selection)?PARTY_HELP:1;
    int key[]={state,menu,row,capturing,family,save_failed,confirm_quit,last_pad,pc_test_session(),test_save_failed,
               party_warning,pc_main_blocked(MAIN_PARTY)};
    static int last[SDL_arraysize(key)];
    if (!memcmp(key,last,sizeof key) && !memcmp(&saved,&config,sizeof saved)) return;
    memcpy(last,key,sizeof key);
    saved=config;
    pthread_mutex_lock(&lock);
    mode=state;
    if (state==2 || state==5 || state==8 || state==PARTY_HELP) {
        if (page) { paint(state); revision++; }
    }
    pthread_mutex_unlock(&lock);
}

static void layer(const Vertex *v,int primitive,SDL_FRect source,SDL_FRect dest) {
    Vertex q[4];
    memcpy(q,v,sizeof q);
    for (int i=0;i<4;i++) {
        float x=i/2,y=i%2;
        for (int j=0;j<3;j++) q[i].position[j]=v[0].position[j]+
            (v[2].position[j]-v[0].position[j])*(dest.x+x*dest.w)/640+
            (v[1].position[j]-v[0].position[j])*(dest.y+y*dest.h)/480;
        q[i].uv[0][0]=(source.x+x*source.w)/640;
        q[i].uv[0][1]=(source.y+y*source.h)/480;
    }
    pc_sink()->vertices_send(q,4);
    pc_sink()->draw(primitive,4);
}

static void draw_labels(const Vertex *v,int primitive,int state,float x,float y,float w,float h) {
    static GxTexture *texture[2];
    static unsigned uploaded[2];
    int gl=gx_backend==&gx_backend_opengl;
    if (!texture[gl]) texture[gl]=gx_backend->texture_create();
    pthread_mutex_lock(&lock);
    int row_only=state==3 || state==4;
    SDL_Surface *surface=row_only?front[state-3]:page;
    unsigned version=row_only?(unsigned)(state-2):revision;
    if (!surface || (!row_only && state!=mode)) { pthread_mutex_unlock(&lock); return; }
    if (uploaded[gl]!=version) {
        gx_backend->texture_upload(texture[gl],640,480,1,surface->pixels);
        uploaded[gl]=version;
    }
    int cursor=painted_y;
    if (state==5 || state==8) overlay=painted_menu;
    pthread_mutex_unlock(&lock);
    Vertex q[4];
    memcpy(q,v,sizeof q);
    for (int i=0;i<4;i++) {
        float u=i/2, t=i%2;
        for (int j=0;j<3;j++) q[i].position[j]=v[0].position[j]+
            (v[2].position[j]-v[0].position[j])*(640*u-x)/w+
            (v[1].position[j]-v[0].position[j])*(480*t-y)/h;
        for (int k=0;k<4;k++) q[i].color[0][k]=1;
        if (row_only) q[i].color[0][3]=row_alpha;
        q[i].uv[0][0]=u; q[i].uv[0][1]=t;
    }
    GxSampling sample={.magnify_linear=1,.minify_linear=1};
    gx_draw_unchanged=0;
    gx_bounds_known=0;
    pc_draw_material(0);
    pc_sink()->texture_bind(0,texture[gl],&sample);
    if (state==8)
        layer(q,primitive,(SDL_FRect){.5f,42,0,286},(SDL_FRect){78,42,484,286});
    if (overlay) {
        pc_menu_piece(UI_PC_SELECTION);
        layer(q,primitive,(SDL_FRect){PC_LEFT,0,PC_WIDTH,PC_BAR},
              (SDL_FRect){PC_LEFT,cursor-PC_BAR/2,PC_WIDTH,PC_BAR});
        pc_draw_material(0);
    }
    if (state==8 || overlay) {
        SDL_FRect body={2,PC_BAR+1,638,480-PC_BAR-1};
        layer(q,primitive,body,body);
    } else {
        if (row_only) pc_menu_piece(UI_PC_ROW);
        pc_sink()->vertices_send(q,4);
        pc_sink()->draw(primitive,4);
    }
}

static int title_drawn, book_drawn, perspective, background, pause_drawn, pause_visible;
static int pause_slot, main_slot, flame, paired;
static int chapters,chapter_glow,tile_glow;
static Vertex upper[4],idle_label[4];
static int idle_pending;
typedef struct { float x,y; } Anchor;
static Anchor main_row[MAIN_QUIT+1],status_anchor;
static PauseLayout pause_layout;
static float quit_bearing;
int pc_pause_hit(float y) {
    pthread_mutex_lock(&lock);
    int hit=pause_hit(pause_layout,y);
    pthread_mutex_unlock(&lock);
    return hit;
}
static float extra_alpha[2];
static int main_index=-1, main_cursor, mission_row, menu_wide=-1;
static float main_alpha;
static int status_caption;
static _Atomic int gameplay,ui_scene,visible_page,status_prompt;
int pc_status_prompt(void) { return status_prompt; }
int pc_visible_page(void) { return visible_page; }
int pc_ui_scene(void) { return ui_scene; }
int pc_gameplay(void) { return gameplay; }

void pc_scene_frame(void) {
    gameplay=perspective>15 && !pause_drawn;
    if (!pause_drawn && pause_layout.pitch) {
        pthread_mutex_lock(&lock);
        pause_layout=(PauseLayout){0};
        pthread_mutex_unlock(&lock);
    }
    // Only a page identified in this frame may reuse menu history.
    // Input's grace period must not carry draw identities across a cut.
    int current=mode;
    // Status and other children keep submitting a fully transparent
    // pause sheet. It must neither hold input focus nor share history.
    int scene=pause_visible?PAUSE_PAGE:main_cursor?MAIN_PAGE:native_drawn;
    if (book_drawn && !scene) scene=OPTIONS_PAGE;
    visible_page=scene;
    status_prompt=status_caption;
    status_caption=0;
    // Visual registration alone leaves the title in charge of input.
    enum { SPECIAL_BOOK=PLAYERS_PAGE+1, PAUSE_CHILD };
    if (chapters && !scene) scene=SPECIAL_BOOK;
    if (pause_drawn && !scene) scene=PAUSE_CHILD;
    if (current==5 || current==8)
        scene=overlay?PAUSE_CHILD+overlay*2+(current==8):0;
    ui_scene=scene?scene*2+pc_wide():0;
    overlay=0;
    native_drawn=0;
    pc_note(pause_drawn?(mode==8?"PC Settings":"Pause"):gameplay?"Gameplay or 3D scene":
        book_drawn?(mode==5?"PC Settings":"Options"):main_cursor?"Main menu":
        title_drawn?"Title or transition":background?"Loading or menu":"Movie or 2D scene",2);
    display_row=display_focus=0;
    main_index=-1;
    main_alpha=0;
    chapters=chapter_glow=tile_glow=0;
    idle_pending=paired=flame=0;
    extra_alpha[0]=extra_alpha[1]=0;
    pause_visible=pause_drawn=title_drawn=book_drawn=perspective=background=main_cursor=mission_row=0;
}

// Translate a GX quad in projected screen space, including rotated flames.
static void move_quad(Vertex *v,float dx,float dy) {
    // Use the transform basis, not the current edges: a shrinking
    // arrow can collapse to a point before growing at its destination.
    Vertex axis=*v;
    float x,y,u,t,r,s;
    if (!gx_transform_screen(v,&x,&y)) return;
    axis.position[0]+=1;
    if (!gx_transform_screen(&axis,&u,&t)) return;
    axis=*v;
    axis.position[1]+=1;
    if (!gx_transform_screen(&axis,&r,&s)) return;
    u-=x; t-=y; r-=x; s-=y;
    float det=u*s-t*r;
    if (fabsf(det)<1e-8f) return;
    gx_bounds_known=0;
    float a=(dx*s/320+dy*r/240)/det, b=(-dy*u/240-dx*t/320)/det;
    for (int i=0;i<4;i++) {
        v[i].position[0]+=a;
        v[i].position[1]+=b;
    }
}
static void original(const Vertex *v,int primitive) {
    pc_sink()->vertices_send(v,4);
    pc_sink()->draw(primitive,4);
}

// Submit both ink and fire through the same materials as the last
// native row. Help text and arrows fade independently of the labels.
static void quit_label(const Vertex *v,int primitive,float alpha) {
    Vertex q[4];
    gx_bounds_known=0;
    for (int strip=0;strip<4;strip++) {
        memcpy(q,v,sizeof q);
        for (int i=0;i<4;i++) {
            int u=i/2,t=i%2;
            // Centre the four strips on the same anchor as the cursor.
            float dx=.5f+((strip+u)*72-144)/352.f;
            for (int j=0;j<3;j++) q[i].position[j]=v[0].position[j]+
                dx*(v[2].position[j]-v[0].position[j])+
                t*(v[1].position[j]-v[0].position[j]);
            q[i].color[0][3]=alpha;
            q[i].uv[0][0]=(2+72*u)/512.f;
            q[i].uv[0][1]=(64*strip+56*t)/256.f;
        }
        move_quad(q,main_row[MAIN_QUIT].x-main_row[3].x,main_row[MAIN_QUIT].y-main_row[3].y);
        original(q,primitive);
    }
}

int pc_scene_draw(uint64_t hash,Vertex *v,int count,int primitive) {
    pc_draw_material(hash);
    if (!gx.xf[0x1026]) { perspective++; return 0; }
    if (count!=4) return 0;
    // The game has already projected the target into the 640x480 view.
    // Correct the size around that centre without moving it.
    // The optional glow and the rotating ring are both centred quads.
    if (pc_reticle_texture(hash) && primitive==PRIM_STRIP) {
        static unsigned frame;
        static float centre;
        unsigned now=gx_frame_number();
        if (hash==0x7a9f160752d67967ull)
            centre=(v[0].position[0]+v[3].position[0])*.5f;
        else if (frame!=now)
            centre=v[3].position[0]; // inner corner of the first quadrant
        frame=now;
        float scale=pc_wide()?.75f:1.f;
        if (scale!=1) {
            for (int i=0;i<4;i++) {
                v[i].position[0]=centre+scale*(v[i].position[0]-centre);
            }
        }
        return 0;
    }
    if (hash==0xcf56545d8dd9fbe0ull) background=1;
    if (background) switch (hash) {
        case 0xa07fd2188d0353a3ull: case 0x783b0381ce364f81ull:
        case 0xd73ec2ba6af6d7cfull: case 0xa838e5ca8f09e4d3ull:
        case 0xd4ab2afab8ca6e9cull: case 0xca702d895e198026ull:
            return 1;
    }
    float u=v[0].uv[0][0],t=v[0].uv[0][1],alpha=v[0].color[0][3];
    // The same Status prompt is submitted on the map, mission list and
    // Ready confirmation. Its Plus button is also used elsewhere.
    if (hash==0x8b64126a580dbe6full && u==234/256.f && t==128/256.f && alpha>0)
        status_caption=1;
    if (hash==0xe38b287af17ded14ull && !t && alpha>.5f) title_drawn=1;
    if (hash==0xef56f4742fa1aaf6ull) book_drawn=1;
    int state=mode;
    if (hash==0xb568d411bfd6d3e5ull || hash==0xce13b066a762ec90ull) {
        int glow=hash==0xce13b066a762ec90ull;
        int index=(int)(t*4);
        if ((unsigned)index>=MAIN_QUIT) return 0;
        if (!index && !glow) main_slot=main_track;
        if (!glow) {
            float a,b,c,d;
            if (!gx_transform_screen(v,&a,&b) || !gx_transform_screen(v+3,&c,&d)) return 0;
            main_row[index]=(Anchor){320+(a+c)*160,240-(b+d)*120};
            if (index==MAIN_COLUMNS) {
                main_row[MAIN_QUIT]=main_row[index];
                main_row[MAIN_QUIT].y+=(b-d)*240;
            }
            main_alpha=SDL_max(alpha,main_alpha);
        } else if (alpha>.5f) main_index=index;
        if (index==main_slot) {
            extra_alpha[glow]=alpha;
            if (!glow) {
                memcpy(idle_label,v,sizeof idle_label);
                idle_pending=1;
            }
        }
        // The idle label needs the shared page fade, which may only
        // become known after the selected ink has already been drawn.
        if (!glow && index==MAIN_QUIT-1 && idle_pending) {
            idle_pending=0;
            float fade=pc_main_blocked(main_slot)?.72f:1;
            for (int i=0;i<4;i++) idle_label[i].color[0][3]=main_alpha*fade;
            gx_bounds_known=0;
            original(idle_label,primitive);
        }
        if (index==MAIN_QUIT-1 && main_alpha>0) {
            float ink=main_slot<0?(glow?0:main_alpha):extra_alpha[glow];
            quit_label(v,primitive,ink);
        }
        if (index==main_slot) return 1;
        if (pc_main_blocked(index))
            for (int i=0;i<4;i++) v[i].color[0][3]*=glow?.60f:.72f;
    }
    // The original 80x60 additive and 160x120 subtractive masks
    // saturate the track edges. Keep the scene restore and HUD passes.
    if (perspective>15 && !hash && v[0].position[0]==0 && v[0].position[1]==0 && v[2].position[0]==640) {
        unsigned image=gx.bp[0x88]&0xffffff;
        const unsigned dark=(6u<<20)|(119u<<10)|159u, glow=(5u<<20)|(59u<<10)|79u;
        if ((image==dark && gx.bp[0x41]==0x5cbd) ||
            (image==glow && gx.bp[0x41]==0x543d)) return 1;
    }
    if (!hash || (perspective>15 && hash!=0xd66eab63e9408adbull && !pause_drawn)) return 0;
    float x,y;
    if (!gx_transform_screen(v,&x,&y)) return 0;
    x=(x+1)*320; y=(1-y)*240;
    if (hash==0xc3d8b50bd304793bull) {
        // Several tabs share a texture region. The raised tab is
        // submitted last, but stays in the same horizontal column.
        chapters=1;
        pc_menu_part(UI_CHAPTER,(unsigned)(int)roundf(x));
    }
    if (chapters && hash==0x9d125a3d8d8792e5ull) {
        int left=(int)roundf(u*256),top=(int)roundf(t*256);
        if (left==207 && top==156) pc_menu_part(UI_CHAPTER_GLOW,chapter_glow++);
        if (left==112 && top==114) pc_menu_part(UI_TILE_GLOW,tile_glow++);
    }
    if (hash==0xd66eab63e9408adbull && fabsf(u-.03125f)<.001f) {
        if (!pause_drawn) pause_slot=pause_track;
        pause_drawn=1;
        static const int atlas[]={56,88,123,196,157};
        int line=(int)roundf(t*256), index=0;
        while (index<4 && line!=atlas[pause_row(index)]) index++;
        if (index==4) return state==8; // heading
        int base=gx.bp[0x41]&0x80;
        if (base && alpha>0) pause_visible=1;
        if (base && alpha>.95f) pc_native(PAUSE_PAGE,index);
        // Measure once per opening, before either lower row slides.
        // The last native label has a different resting X. Preserve its
        // bearing on Quit, even when Options borrows that track.
        float r,h;
        if (!gx_transform_screen(v+3,&r,&h)) return 0;
        float width=(1+r)*320-x,height=(1-h)*240-y;
        if (width<=0 || height<=0) return 0;
        if (base && !pause_layout.pitch) {
            if (index==PAUSE_STATUS) status_anchor=(Anchor){x,y};
            if (index==3 && y>status_anchor.y) {
                quit_bearing=(x-status_anchor.x)/width;
                pthread_mutex_lock(&lock);
                pause_layout=(PauseLayout){y,y-status_anchor.y,height};
                pthread_mutex_unlock(&lock);
            }
        }
        if (!pause_layout.pitch) return state==8;
        if (state==8) {
            if (index==3 && base)
                draw_labels(v,primitive,state,320+(x-320)*240/width,y,240,height);
            return 1;
        }
        // Use both native passes, including their staggered appearance,
        // horizontal selection slide and pulsing additive glow. The spare
        // resting row comes from the inactive end of the same sheet.
        int row=pause_slot<0?pause_row(index):index+(pause_slot==PAUSE_STATUS && index>=PAUSE_STATUS);
        if (index==(pause_slot<0?3:0)) {
            int spare=pause_slot<0?PAUSE_OPTIONS:
                      pause_slot==PAUSE_STATUS?PAUSE_STATUS:PAUSE_QUIT;
            Vertex q[4];
            memcpy(q,v,sizeof q);
            move_quad(q,((spare==PAUSE_QUIT)-(index==3))*quit_bearing*width,
                        pause_top(pause_layout,spare)-y);
            for (int i=0;i<4;i++) q[i].uv[0][1]+=(atlas[spare]-line)/256.f;
            original(q,primitive);
        }
        move_quad(v,((row==PAUSE_QUIT)-(index==3))*quit_bearing*width,
                    pause_top(pause_layout,row)-y);
        for (int i=0;i<4;i++) v[i].uv[0][1]+=(atlas[row]-line)/256.f;
        return 0;
    }
    if (pause_drawn && (hash==0x66e1a5ddc15ab82eull || hash==0xefe3fb1a32225116ull)) {
        pc_menu_piece(UI_PAUSE_FLAME); // the flame changes both atlas and texture
        move_quad(v,0,pause_slot==PAUSE_STATUS?0:-pause_layout.pitch);
        return state==8;
    }
    if (hash==0xc314078d76ba0466ull && fabsf(t-.546875f)<.001f && fabsf(y-279)<3)
        pc_native(CONFIRM_PAGE,x>320);
    if (alpha>.25f) {
        if (hash==0x4a9bfa4e673584ebull && x>350 && y<300 && fabsf(t-.92578125f)<.001f) pc_child_row(y);
        if (hash==0x8fc848791dfacc86ull && fabsf(u-.640625f)<.001f && t==0 && y>115 && y<180)
            pc_native(PLAYERS_PAGE,SDL_clamp((int)roundf((x-320)/(menu_wide?72:96)+1.75f),0,3));
        if (hash==0x423711b01af105a6ull && y>325 && y<345) pc_native(FILE_PAGE,1);
        if (hash==0x9bd627b044cc82dcull && y>147 && y<210) pc_native(MAP_PAGE,1);
        if (hash==0x8b64126a580dbe6full && fabsf(u-.55078125f)<.001f && fabsf(t-.3671875f)<.001f)
            mission_row=1+SDL_clamp((int)roundf((y-93)/43),0,4);
        if (mission_row && hash==0xc314078d76ba0466ull) pc_native(MISSION_PAGE,mission_row-1);
        if (hash==0x31e262022122b38dull && fabsf(u-.400390625f)<.001f && fabsf(t-.890625f)<.001f)
            pc_native(EQUIP_PAGE,y>180);
        if (hash==0x31e262022122b38dull && fabsf(u-.55078125f)<.001f && y<270)
            pc_native(RINGS_PAGE,(x>320)+2*(y>170));
    }
    if (hash==0x8b64126a580dbe6full && fabsf(u-.26953125f)<.001f && main_index>=0) {
        main_cursor=1;
        if (alpha>.5f) pc_native(MAIN_PAGE,main_index);
        if (main_slot>=0) {
            // The paired arrows use the same material and view. Their
            // midpoint follows the native path, independently of the
            // shrinking, expanding and bobbing of each half.
            if (t>.2f) {
                memcpy(upper,v,sizeof upper);
                paired=1;
                return 1;
            }
            if (paired) {
                paired=0;
                float a,b,c,d,e,f;
                if (gx_transform_screen(upper,&a,&b) && gx_transform_screen(upper+3,&c,&d) &&
                    gx_transform_screen(v+3,&e,&f)) {
                    float top=240-(b+d)*120, bottom=(y+(1-f)*240)*.5f;
                    float cx=(x+(3+a+c+e)*320)*.25f, cy=(top+bottom)*.5f;
                    Anchor src=main_row[main_slot], dst=main_row[MAIN_QUIT];
                    Anchor other=main_row[main_slot^MAIN_COLUMNS];
                    float pitch=src.y-other.y;
                    if (pitch!=0) {
                        float w=SDL_clamp((cy-other.y)/pitch,0.f,1.f);
                        // Use exact anchors at rest, even for off-centre
                        // lettering. Only the moving pair needs a fraction.
                        if (alpha==1) w=main_index==main_slot;
                        float gap=dst.y-main_row[MAIN_COLUMNS].y;
                        float squeeze=w*(1-gap/fabsf(pitch))*(bottom-top)*.5f;
                        float dx=w*(dst.x-cx),dy=w*(dst.y-src.y);
                        move_quad(upper,dx,dy+squeeze);
                        move_quad(v,dx,dy-squeeze);
                    }
                }
                original(upper,primitive);
            }
        }
    }
    if (hash==0x7483d3c2d96b45c6ull || hash==0x7b7b36aaee9151aeull || hash==0x0915ba55b55d3e53ull) {
        // One independent emitter group per native label in atlas order.
        // Only move the borrowed group. The outgoing fire fades in place.
        static const int emitters[]={6,5,6,4};
        // UV cells are reused by unrelated particles. Only the label
        // groups after the cursor have stable slots across atlas changes.
        pc_draw_material(0);
        if (!main_cursor) return 0;
        int n=flame++;
        for (int j=0;j<MAIN_QUIT;j++) {
            if (n<emitters[j]) {
                int row=j==main_slot?MAIN_QUIT:j;
                pc_menu_part(UI_MAIN_FLAMES,row+n*(MAIN_QUIT+1));
                if (row!=j)
                    move_quad(v,main_row[row].x-main_row[j].x,main_row[row].y-main_row[j].y);
                break;
            }
            n-=emitters[j];
        }
    }
    // The title starts drawing before its input loop, and can switch
    // highlight before the following input tick. Read this frame's cursor
    // and caption together, including the slide/fade into the book.
    if (book_drawn && hash==0x4a9bfa4e673584ebull && x<310) {
        if (fabsf(u-.005859375f)<.001f && fabsf(t-.92578125f)<.001f)
            display_focus=fabsf(y-176.5f)<4;
        if (fabsf(t-.125f)<.001f && fabsf(u-.009765625f)<.001f) {
            display_row=1;
            row_alpha=alpha;
            row_offset=y-181.5f;
            return 1;
        }
    }
    if (display_row && state!=5) state=display_focus?4:3;
    if (book_drawn && state>=3 && state<=5 && y<350) {
        if (state==5 && (hash==0x4a9bfa4e673584ebull || hash==0xcdee7c3e43e1dcd9ull ||
            hash==0x8f22a73896417aa0ull || (hash==0xef56f4742fa1aaf6ull && y>50))) return 1;
        if (state==4 && x>320 && (hash==0xcdee7c3e43e1dcd9ull || hash==0x8f22a73896417aa0ull ||
            hash==0x4a9bfa4e673584ebull || (hash==0xef56f4742fa1aaf6ull && y>50))) return 1;
    }
    if (!main_cursor && !book_drawn) return 0;
    if (x>90 && x<172 && fabsf(y-372)<.5f && (state==2 || state==PARTY_HELP || state==4 || state==5)) return 1;
    if (x<90 || x>170 || fabsf(y-370)>.5f) return 0;
    menu_wide=x>125;
    if (state==PARTY_HELP) {
        if (book_drawn || !pc_main_blocked(main_index)) return 0;
    } else if (state<2 || state>5 || (state>=3)!=book_drawn) return 0;
    if (state==3 || state==4) {
        if (!display_row) return 0;
        if (state==3) original(v,primitive);
        draw_labels(v,primitive,state,100,370-row_offset,440,60);
    } else draw_labels(v,primitive,state,100,370,440,60);
    return 1;
}
