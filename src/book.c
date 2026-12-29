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
    for (int i=0;i<22;i++) {
        int pad=(int)fabs(i-10.5);
        SDL_FillSurfaceRect(page,&(SDL_Rect){x+pad,y+i-11,w-2*pad,1},
            SDL_MapSurfaceRGBA(page,102+pad*3,24+pad*2,6,205));
    }
}
enum { PARTY_HELP=9 };
static void paint(int state) {
    SDL_ClearSurface(page,0,0,0,0);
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
            SDL_FillSurfaceRect(page,&(SDL_Rect){78,42+i,484,1},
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
    for (int i=first;i<SDL_min(first+9,rows());i++) {
        int y=96+25*(i-first), hot=row==i;
        if (hot) highlight(92,y,459);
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
            "Progression overrides make saves temporary.",109,262,21,418,INK);
        words("Turn those off and relaunch to save normally.",109,286,20,418,INK);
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

static void draw_labels(const Vertex *v,int primitive,int state,float x,float y,float w,float h) {
    pc_flush_frame();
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
    gx_backend->texture_bind(0,texture[gl],&sample);
    gx_backend->vertices_send(q,4);
    gx_backend->draw(primitive,4);
}

static int title_drawn, book_drawn, perspective, background, pause_drawn;
static int pause_index;
static int main_index=-1, main_cursor, mission_row, menu_wide=-1;
static float main_alpha;
static _Atomic int gameplay;
int pc_gameplay(void) { return gameplay; }

// Save files can override IPL.AR. Measure the unmodified help strip before
// projecting UI into the requested viewport. Never resize EFB copy passes.
float pc_ui_ratio=1,pc_ui_offset;
int pc_projection(const Vertex *v,int count) {
    float ratio=1,offset=0;
    if (gx.xf[0x1026] && count==4) {
        int wide=menu_wide<0?startup.option[ASPECT]:menu_wide;
        if (wide!=pc_wide()) {
            float z;
            memcpy(&z,&gx.xf[0x1024],sizeof z);
            float x,y,r,t;
            if (fabsf(z)>.0001f && gx_transform_screen(v,&x,&y) &&
                gx_transform_screen(v+2,&r,&t) && fabsf(x-r)<1.96f) {
                ratio=wide?4.f/3:.75f;
                // Anchor corner counters and the pause list to their screen
                // edge. Centre scaling alone can move the ring icon offscreen.
                if (perspective>15 && mode!=8) {
                    if (x<-.35f && r<-.12f) offset=(ratio-1)*.82f;
                    if (x>.12f && r>.35f) offset=(1-ratio)*.82f;
                }
            }
        }
    }
    int changed=ratio!=pc_ui_ratio || offset!=pc_ui_offset;
    pc_ui_offset=offset;
    pc_ui_ratio=ratio;
    return changed;
}
void pc_scene_frame(void) {
    gameplay=perspective>15 && !pause_drawn;
    pc_note(pause_drawn?(mode==8?"PC Settings":"Pause"):gameplay?"Gameplay or 3D scene":
        book_drawn?(mode==5?"PC Settings":"Options"):main_cursor?"Main menu":
        title_drawn?"Title or transition":background?"Loading or menu":"Movie or 2D scene",2);
    display_row=display_focus=0;
    main_index=-1;
    main_alpha=0;
    pause_drawn=title_drawn=book_drawn=perspective=background=main_cursor=mission_row=0;
}

// Translate a GX quad in projected screen space, including rotated flames.
static void move_quad(Vertex *v,float dx,float dy) {
    float x,y,u,t,r,s;
    if (!gx_transform_screen(v,&x,&y) || !gx_transform_screen(v+1,&u,&t) ||
        !gx_transform_screen(v+2,&r,&s)) return;
    u-=x; t-=y; r-=x; s-=y;
    float det=u*s-t*r;
    if (fabsf(det)<1e-8f) return;
    gx_bounds_known=0;
    float a=(dx*s/320+dy*r/240)/det, b=(-dy*u/240-dx*t/320)/det;
    for (int j=0;j<3;j++) {
        float delta=a*(v[1].position[j]-v[0].position[j])+b*(v[2].position[j]-v[0].position[j]);
        for (int i=0;i<4;i++) v[i].position[j]+=delta;
    }
}
static void original(const Vertex *v,int primitive) {
    pc_flush_frame();
    gx_backend->vertices_send(v,4);
    gx_backend->draw(primitive,4);
}

// Submit both ink and fire through the same materials as the last
// native row. Help text and arrows fade independently of the labels.
static void quit_label(const Vertex *v,int primitive) {
    Vertex q[4];
    gx_bounds_known=0;
    for (int strip=0;strip<4;strip++) {
        memcpy(q,v,sizeof q);
        for (int i=0;i<4;i++) {
            int u=i/2,t=i%2;
            float dx=(31-316+(strip+u)*72)/352.f;
            for (int j=0;j<3;j++) q[i].position[j]=v[0].position[j]+
                dx*(v[2].position[j]-v[0].position[j])+
                (27/56.f+t)*(v[1].position[j]-v[0].position[j]);
            q[i].color[0][3]=main_alpha;
            q[i].uv[0][0]=(2+72*u)/512.f;
            q[i].uv[0][1]=(64*strip+56*t)/256.f;
        }
        original(q,primitive);
    }
}

int pc_scene_draw(uint64_t hash,Vertex *v,int count,int primitive) {
    pc_draw_material(hash);
    if (!gx.xf[0x1026]) { perspective++; return 0; }
    if (count!=4) return 0;
    // The game has already projected the target into the 640x480 view.
    // Keep that centre fixed even when the HUD switches to edge anchors.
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
        if (scale!=1 || pc_ui_ratio!=1 || pc_ui_offset!=0) {
            for (int i=0;i<4;i++) {
                float x=centre+scale*(v[i].position[0]-centre);
                v[i].position[0]=320+(x-320-320*pc_ui_offset)/pc_ui_ratio;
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
    if (hash==0xe38b287af17ded14ull && !t && alpha>.5f) title_drawn=1;
    if (hash==0xef56f4742fa1aaf6ull) book_drawn=1;
    int state=mode;
    if (hash==0xce13b066a762ec90ull && alpha>.5f) main_index=(int)(t*4);
    if (hash==0xb568d411bfd6d3e5ull || hash==0xce13b066a762ec90ull) {
        int glow=hash==0xce13b066a762ec90ull;
        // At least three ink rows remain visible as the cursor crosses
        // the page. Follow their shared fade even when no row is selected.
        if (!glow && alpha>main_alpha) main_alpha=alpha;
        if (t>.76f && main_alpha>0 && (!glow || state==2)) quit_label(v,primitive);
        if (state==2) {
            if (glow) return 1;
            for (int i=0;i<4;i++) v[i].color[0][3]=1;
        }
        // Keep both animated passes and the original cursor geometry.
        if (pc_main_blocked((unsigned)(t*4)))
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
    if (hash==0xd66eab63e9408adbull && fabsf(u-.03125f)<.001f) {
        pause_drawn=1;
        if (t>.2f && t<.65f) {
            int index=(int)roundf((y-338)/24.5f);
            int base=gx.bp[0x41]&0x80;
            if (base && alpha>.95f && (unsigned)index<4) {
                pause_index=index;
                pc_native(PAUSE_PAGE,index);
            }
            if (state<6 || (unsigned)index>=4) return 0;
            float r,h;
            if (!gx_transform_screen(v+2,&r,&h)) return 0;
            float scale=((1+r)*320-x)/240;
            if (scale<=0) return 0;
            if (state==8) {
                if (index==3 && base) draw_labels(v,primitive,state,320+(x-320)/scale,y,240,32);
                return 1;
            }
            // Keep native selection IDs for gameplay. Insert Options in
            // the old Status slot and leave Quit on the original baseline.
            if (index==3 && (base || state==7)) {
                Vertex q[4];
                memcpy(q,v,sizeof q);
                move_quad(q,320+((state==7?-1.f:10.f)-320)*scale-x,387-y);
                for (int i=0;i<4;i++) {
                    q[i].uv[0][1]+=(196-157)/256.f;
                    q[i].color[0][3]=state==7?(base?1.f:.85f):.27f;
                }
                original(q,primitive);
            }
            float dx=0;
            if (state==7 && index>=2) {
                if (!base) return 1;
                dx=320-310*scale-x;
                for (int i=0;i<4;i++) v[i].color[0][3]=.27f;
            }
            move_quad(v,dx,index==3?0:-24.5f);
        }
        return state==8;
    }
    // The flame alternates two sheets, with four frames in each.
    if (pause_drawn && (hash==0x66e1a5ddc15ab82eull || hash==0xefe3fb1a32225116ull)) {
        // Shift the entire native animation by a row. Its top edge
        // moves through other rows as the flame shrinks and rebounds.
        if (state==7) move_quad(v,0,pause_index==3?-26.f:-2.f);
        else if (state==6 && pause_index<3) move_quad(v,0,-24.5f);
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
    static const float cx[]={189,467,195,449},cy[]={123,163,243,270};
    if (main_index>=0 && hash==0x8b64126a580dbe6full && fabsf(u-.26953125f)<.001f && alpha>.5f) {
        main_cursor=1;
        pc_native(MAIN_PAGE,main_index);
        if (state==2) {
            float k=menu_wide?.75f:1;
            int j=main_index&3;
            move_quad(v,((320-170*k)-(320+(cx[j]-320)*k/.75f)),
                      297-cy[j]+(t>.2f?23:-23));
        }
    }
    if (state==2 && main_cursor && alpha>0 &&
        (hash==0x7483d3c2d96b45c6ull || hash==0x7b7b36aaee9151aeull || hash==0x0915ba55b55d3e53ull)) {
        int j=main_index&3;
        move_quad(v,((320-cx[j])/.75f-170)*(menu_wide?.75f:1),297-cy[j]);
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
