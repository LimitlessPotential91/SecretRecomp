// SPDX-License-Identifier: GPL-3.0-or-later
#include "pc.h"
#include "pc_cache.h"
#include "cpu.h"
#include "input.h"
#include "pad_map.h"
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif

Config config, startup;
int menu;
int row, capturing, last_pad, family, save_failed;

static uint64_t suppress;
static const int counts[SETTINGS] = {3,2,5,5,2,4,5,2,2,2,5,2,2,2,100,2};
const char *options[] = {
    "Display Mode", "Renderer", "Video Resolution", "Render Scale", "VSync", "Frame Rate Limiter",
    "Anti Aliasing", "FPS Overlay", "Aspect Ratio", "Gyro Controls", "Motion Sensitivity",
    "Keyboard and Mouse", "Controller", "Restore Defaults", "Debug Menu", "Save and Return"
};
const char *values[SETTINGS][6] = {
    {"Windowed","Fullscreen","Borderless"}, {"Vulkan","OpenGL"},
    {"480p (Wii)","960p","1440p","1920p","2160p"},
    {"Native","Quality","Balanced","Performance","Ultra Performance"},
    {"Off","On"}, {"30","60","120","Unlimited"}, {"Off","4x SSAA","FXAA","TAA","4x MSAA"},
    {"Off","On"}, {"4:3","16:9"}, {"Off","On"}, {"50%","75%","100%","125%","150%"},
    {"Off","On"}, {"Off","On"}, {"Off","On"}, {"Off"}, {"Off","On"}
};
const char *setting_value(int setting) {
    int index=config.option[setting];
    if (setting==LEVEL_OVERRIDE && index) {
        static char number[12];
        snprintf(number,sizeof number,"%d",index);
        return number;
    }
    return values[setting][index];
}
const char *actions[ACTIONS] = {
    "Speed Break", "Time Break", "Direction left", "Direction right", "Extra action A", "Extra action B",
    "Brake", "Jump / Quick landing", "Pause", "Status", "Home",
    "Steer left", "Steer right", "Lean forward", "Lean back", "Dash / Homing attack", "Walk backwards",
    "Quick left", "Quick right", "Swing up", "Swing down", "Shake", "Aim left", "Aim right",
    "Aim up", "Aim down", "Recenter aim"
};

#define K(x) SDL_SCANCODE_##x
#define P(x) (PAD+SDL_GAMEPAD_BUTTON_##x)
#define NEG(x) (AXIS+2*SDL_GAMEPAD_AXIS_##x)
#define POS(x) (NEG(x)+1)
static const Config defaults = {
    .option = {[SENSITIVITY]=2},
    .binding = {
        {K(UP), K(DOWN), K(LEFT), K(RIGHT), MOUSE+1, MOUSE+3, K(LSHIFT), K(SPACE),
         K(RETURN), K(TAB), K(HOME), K(A), K(D), K(W), K(S), K(E), K(Q), K(Z), K(C),
         K(R), K(F), MOUSE+2, MOVE, MOVE+1, MOVE+2, MOVE+3, K(X)},
        {P(DPAD_UP), P(DPAD_DOWN), P(DPAD_LEFT), P(DPAD_RIGHT), P(NORTH), P(WEST),
         P(EAST), P(SOUTH), P(START), P(START), P(GUIDE),
         POS(LEFTX), NEG(LEFTX), NEG(LEFTY), POS(LEFTY),
         POS(RIGHT_TRIGGER), POS(LEFT_TRIGGER), P(LEFT_SHOULDER), P(RIGHT_SHOULDER),
         0, 0, P(LEFT_STICK), NEG(RIGHTX), POS(RIGHTX), NEG(RIGHTY), POS(RIGHTY), P(RIGHT_STICK)}
    }
};
// Keep stable action IDs for legacy profiles while grouping Sonic's
// adventure abilities at the top of both rebinding lists.
const int action_order[ACTIONS]={
    STEER_L,STEER_R,TWO,THRUST,ONE,PULL,UP,DOWN,PLUS,MINUS,
    TIP_UP,TIP_DOWN,FLICK_L,FLICK_R,LIFT,DROP,SHAKE,AIM_L,AIM_R,AIM_U,AIM_D,CENTER,
    LEFT,RIGHT,A,B,HOME_BUTTON
};
static const char *settings_path = "PCSettings.ini";

static const char *keys[SETTINGS] = {
    "DisplayMode","Renderer","VideoResolution","RenderScale","VSync","FrameRateLimit","AntiAliasing",
    "FPSOverlay","AspectRatio","GyroControls","MotionSensitivity","PerformanceLogging",
    "AllMissionsUnlocked","AllSkillsUnlocked","SonicLevelOverride","CrashHangLogging"
};
static const char *bindings[ACTIONS] = {
    "SpeedBreak","TimeBreak","DirectionLeft","DirectionRight","ExtraActionA","ExtraActionB","Brake","Jump",
    "Pause","Status","Home","SteerLeft","SteerRight","LeanForward","LeanBack","DashHomingAttack",
    "WalkBackwards","QuickLeft","QuickRight","SwingUp","SwingDown","Shake","AimLeft","AimRight",
    "AimUp","AimDown","RecenterAim"
};
static const char *old_bindings[ACTIONS] = {
    "DPadUp","DPadDown","DPadLeft","DPadRight","RemoteA","RemoteB","BrakeBack","JumpAccept",
    "Pause","Minus","Home","SteerLeft","SteerRight","TiltUp","TiltDown","ThrustJumpDash",
    "PullBackReverse","FlickLeft","FlickRight","Lift","Drop","Shake","PointerLeft","PointerRight",
    "PointerUp","PointerDown","Recenter"
};
static const char *sections[]={"KeyboardMouse","Gamepad"};
static const char *moves[]={"MouseLeft","MouseRight","MouseUp","MouseDown"};
static const char *binding_name(int code, char out[80]) {
    if (!code) return "Unbound";
    if (code<MOUSE) {
        const char *name=SDL_GetScancodeName(code);
        if (name && *name && (int)SDL_GetScancodeFromName(name)==code) return name;
        snprintf(out,80,"Scancode%d",code);
    } else if (code<MOVE) snprintf(out,80,"MouseButton%d",code-MOUSE);
    else if (code<PAD) return moves[code-MOVE];
    else if (code>=AXIS) snprintf(out,80,"%s%c",SDL_GetGamepadStringForAxis((code-AXIS)/2),code%2?'+':'-');
    else {
        const char *name=SDL_GetGamepadStringForButton(code-PAD);
        if (name) return name;
        snprintf(out,80,"Button%d",code-PAD);
    }
    return out;
}

static int parse_binding(int d, const char *name) {
    if (!SDL_strcasecmp(name,"Unbound")) return 0;
    int i;
    if (!d) {
        if (sscanf(name,"Scancode%d",&i)==1 && i>0 && i<MOUSE) return i;
        if (sscanf(name,"MouseButton%d",&i)==1 && i>0 && i<MOVE-MOUSE) return MOUSE+i;
        for (i=0;i<4;i++) if (!SDL_strcasecmp(name,moves[i])) return MOVE+i;
        i=SDL_GetScancodeFromName(name);
        return i?i:-1;
    }
    char buf[80];
    for (i=AXIS;i<AXIS+12;i++) if (!SDL_strcasecmp(name,binding_name(i,buf))) return i;
    if (sscanf(name,"Button%d",&i)==1 && (unsigned)i<SDL_GAMEPAD_BUTTON_COUNT) return PAD+i;
    i=SDL_GetGamepadButtonFromString(name);
    return i<0?-1:PAD+i;
}

static void save(void) {
    if (pc_warming) return;
    FILE *f=fopen("PCSettings.tmp","wb");
    save_failed=1;
    if (!f) return;
    fputs("[PCSettings]\n",f);
    for (int i=0;i<SETTINGS;i++) {
        fputs("# ",f);
        if (i==LEVEL_OVERRIDE) fputs("Off | 1 through 99",f);
        else for (int j=0;j<counts[i];j++) fprintf(f,"%s%s",j?" | ":"",values[i][j]);
        fprintf(f,"\n%s=%s\n",keys[i],setting_value(i));
    }
    for (int d=0;d<2;d++) {
        fprintf(f,"\n[%s]\n",sections[d]);
        for (int i=0;i<ACTIONS;i++) {
            char buf[80];
            fprintf(f,"%s=%s\n",bindings[i],binding_name(config.binding[d][i],buf));
        }
    }
    int failed=ferror(f);
    if (!fclose(f) && !failed && SDL_RenamePath("PCSettings.tmp",settings_path)) save_failed=0;
}

static char *trim(char *s) {
    while (SDL_isspace(*s)) s++;
    size_t n=strlen(s);
    while (n && SDL_isspace(s[n-1])) s[--n]=0;
    return s;
}

static void load(void) {
    config=defaults;
    FILE *file=fopen(settings_path,"rb");
    if (!file) { save(); return; }
    int legacy=0,migrate=0,section=-1,seen[SETTINGS]={0};
    char line[256];
    while (fgets(line,sizeof line,file)) {
        char *name=trim(line);
        if (*name=='[') {
            section=!SDL_strcasecmp(name,"[KeyboardMouse]")?0:!SDL_strcasecmp(name,"[Gamepad]")?1:-1;
            continue;
        }
        char *eq=strchr(name,'=');
        if (!eq || *name=='#' || *name==';') continue;
        int i,v,d;
        if (sscanf(name,"option%d=%d",&i,&v)==2 && (unsigned)i<8) {
            static const int old[]={RESOLUTION,RENDERER,AA,ASPECT,-1,FPS,GYRO,SENSITIVITY};
            int k=old[i];
            if (k>=0 && (unsigned)v<(unsigned)counts[k]) config.option[k]=v;
            legacy=1;
            continue;
        }
        if (sscanf(name,"bind%d.%d=%d",&d,&i,&v)==3 && (unsigned)d<2 && (unsigned)i<ACTIONS &&
            (v==0 || (!d && v>0 && v<MOVE+4 && v!=MOUSE) ||
             (d && ((v>=PAD && v<PAD+SDL_GAMEPAD_BUTTON_COUNT) || (v>=AXIS && v<AXIS+12))))) {
            config.binding[d][i]=v;
            legacy=1;
            continue;
        }
        *eq=0;
        name=trim(name);
        char *value=trim(eq+1);
        if (section<0) {
            if (!SDL_strcasecmp(name,"UIPosition")) migrate=1;
            for (i=0;i<SETTINGS;i++) if (!SDL_strcasecmp(name,keys[i])) {
                seen[i]=1;
                if (i==LEVEL_OVERRIDE) {
                    char *end;
                    long n=strtol(value,&end,10);
                    config.option[i]=!*end && n>=1 && n<=99 ? (int)n : 0;
                } else for (int j=0;j<counts[i];j++) if (!SDL_strcasecmp(value,values[i][j])) config.option[i]=j;
            }
        } else for (i=0;i<ACTIONS;i++) if (!SDL_strcasecmp(name,bindings[i]) || !SDL_strcasecmp(name,old_bindings[i])) {
            if (SDL_strcasecmp(name,bindings[i])) migrate=1;
            v=parse_binding(section,value);
            if (v>=0) config.binding[section][i]=v;
        }
    }
    fclose(file);
    int *pad=config.binding[1];
    if (legacy && pad[STEER_L]==NEG(LEFTX) && pad[STEER_R]==POS(LEFTX)) {
        pad[STEER_L]=POS(LEFTX);
        pad[STEER_R]=NEG(LEFTX);
    }
    if (legacy || migrate || !seen[VSYNC] || !seen[ALL_MISSIONS] || !seen[ALL_SKILLS] || !seen[LEVEL_OVERRIDE] || !seen[CRASH_LOG]) save();
}
void pc_init(int *argc, char ***argv) {
    static char *args[3];
    if (*argc==2 && !strcmp((*argv)[1],"--warmup")) { pc_warming=1; *argc=1; }
    if (*argc == 1) {
        const char *base = SDL_GetBasePath();
        if (!base || chdir(base)) { fprintf(stderr,"Cannot find game directory\n"); exit(1); }
        args[0]=strrchr((*argv)[0], '/');
        args[0]=args[0] ? args[0]+1 : (*argv)[0];
#ifdef _WIN32
        char *slash=strrchr(args[0], '\\');
        if (slash) args[0]=slash+1;
#endif
        args[1]="game/sys";
        *argv=args;
        *argc=2;
    }
    load();
    if (!pc_warming) pc_diagnostics(config.option[CRASH_LOG]);
    const char *forced=getenv("WII_RECOMP_RENDERER");
    if (forced) config.option[RENDERER]=!strcmp(forced,"opengl");
    startup=config;
    setenv("WII_RECOMP_NO_SIDE","1",0);
    setenv("WII_RECOMP_NO_STRIP","1",0);
    setenv("WII_RECOMP_NO_EARLY_DEPTH","1",0);
    setenv("WII_RECOMP_RENDERER",config.option[RENDERER]?"opengl":"vulkan",0);
}

int pc_fps(void) {
    static const int rates[]={30,60,120,0};
    return rates[config.option[FPS]];
}


enum { BOOK=1, KEYBOARD, CONTROLLER, DEBUG_PAGE };
int focus_pc, focus_quit, confirm_quit;
int focus_pause;
static _Atomic int selected, native_item;
static _Atomic int main_action=-1, pause_action=-1;
static _Atomic uint64_t native_until;
static int scroll;
static int native_page(void) {
    int page=native_item>>8;
    // A stalled present does not dismiss the visible menu. Keep the
    // grace period only for frames where its artwork was absent.
    if (page!=pc_visible_page() && SDL_GetTicks()>=native_until) page=NATIVE_NONE;
    if (page>=TEXT_PAGE && page<=SOUND_PAGE) return page;
    return pc_options_visible()?OPTIONS_PAGE:page;
}
static int native_index(int page) {
    if (page==OPTIONS_PAGE) return selected;
    int action=page==MAIN_PAGE?main_action:page==PAUSE_PAGE?pause_action:-1;
    return action>=0?action:(native_item&255);
}
int native_drawn;
void pc_native(int page,int index) {
    native_drawn=page;
    native_item=(page<<8) | (index&255);
    native_until=SDL_GetTicks()+170;
}
void pc_child_row(float top) {
    switch (selected) {
        case 0: pc_native(TEXT_PAGE,SDL_clamp((int)roundf((top-94)/30),0,5)); break;
        case 1: pc_native(VOICE_PAGE,top>170); break;
        case 3: pc_native(SOUND_PAGE,SDL_clamp((int)roundf((top-136)/33),0,2)); break;
    }
}
int pc_child_visible(void) {
    int page=native_page();
    return page>=TEXT_PAGE && page<=SOUND_PAGE;
}
int pc_main_selection(void) { return native_page()==MAIN_PAGE?native_index(MAIN_PAGE):-1; }

// Shared by the title's accept predicate and the GX menu. Never serialized.
static _Atomic int experimental_party;
int party_warning;
int pc_main_blocked(unsigned index) {
    return index==MAIN_PARTY && !PARTY_MODE_ENABLED_BY_DEFAULT && !experimental_party;
}
int pc_paused(void) { return native_page()==PAUSE_PAGE; }
int pc_in_game(void) { return pc_gameplay() && native_page()==NATIVE_NONE && !menu; }
void pc_options_row(int index) {
    selected=index;
    pc_options_tick();
}

static void close_menu(void) {
    save();
    if (save_failed) return;
    menu=capturing=party_warning=0;
    suppress=SDL_GetTicks()+180;
}
int rows(void) { return menu==DEBUG_PAGE?DEBUG_RETURN_ROW+1:menu==BOOK?(int)SDL_arraysize(options):ACTIONS; }
int first_row(void) {
    scroll=SDL_clamp(scroll,SDL_max(0,row+1-PC_VISIBLE),SDL_min(row,SDL_max(0,rows()-PC_VISIBLE)));
    return scroll;
}
static void apply(void) {
    pc_diagnostics(config.option[CRASH_LOG]);
    publish_debug();
    pc_note("Settings changed",0);
    pc_apply();
}

// Queue one cue per title tick. Rapid mouse crossings collapse to the
// final selection. Only the translated menu thread can call the mixer.
#define MOVE_SOUND 0xa9000300u
#define BACK_SOUND 0xa9000200u
#define SELECT_SOUND 0xa9003c00u
static _Atomic unsigned queued_sound;
// Requests cross from SDL to the title thread. Publish the animation
// mapping only when the title consumes the move, never on a display poll.
static _Atomic int main_request, pause_request;
_Atomic int main_track=-1, pause_track=-1;

unsigned pc_main_move(unsigned *from,unsigned *to) {
    int request=atomic_exchange(&main_request,0);
    if (!request) {
        if (*from!=*to) main_track=-1;
        main_action=*to;
        return *to;
    }
    int target=request-1;
    int origin=target==MAIN_QUIT?(int)*from:MAIN_QUIT;
    MenuStep step=main_step(origin,target);
    unsigned action=target==MAIN_QUIT?*from:(unsigned)target;
    *from=step.from;
    *to=step.to;
    main_action=action;
    main_track=step.extra;
    return action;
}

unsigned pc_pause_move(unsigned *from,unsigned *to) {
    int request=atomic_exchange(&pause_request,0);
    if (!request) {
        if (*from!=*to) pause_track=-1;
        pause_action=*to;
        return *to;
    }
    int target=request-1;
    int origin=target==PAUSE_OPTIONS?pause_row(*from):PAUSE_OPTIONS;
    MenuStep step=pause_step(origin,target);
    unsigned action=target==PAUSE_OPTIONS?*from:(unsigned)step.to;
    *from=step.from;
    *to=step.to;
    pause_action=action;
    pause_track=step.extra;
    return action;
}

// The system save can override IPL.AR after boot. Set the live projection
// and layout together on the guest thread, just as the title's own aspect
// selector does. Leave the serialized preference and other options alone.
void pc_sync_aspect(int loaded,GuestFunction display,GuestFunction get_ui,GuestFunction layout) {
    static int applied=-1;
    if (loaded>=0) applied=loaded;
    int wide=pc_wide();
    if (applied==wide) return;
    Cpu saved=cpu;
    cpu.r[1]-=16;
    wr32s(cpu.r[1],saved.r[1]);
    cpu.lr=0;
    cpu.r[4]=wide;
    display();
    get_ui();
    cpu.r[4]=wide;
    layout();
    cpu=saved;
    applied=wide;
}

void pc_menu_audio(GuestFunction play,int pause) {
    unsigned id=atomic_exchange(&queued_sound,0);
    if (!id) return;
    Cpu saved=cpu;
    cpu.r[1]-=16;
    wr32s(cpu.r[1],saved.r[1]);
    cpu.r[3]=id;
    cpu.r[4]=pause?16:0;
    cpu.r[5]=pause;
    cpu.lr=0;
    play();
    cpu=saved;
}

static void navigate(int key) {
    if (party_warning) {
        if (key==K(RETURN) || key==K(ESCAPE)) {
            experimental_party=key==K(RETURN);
            party_warning=0;
            queued_sound=experimental_party?SELECT_SOUND:BACK_SOUND;
        }
        return;
    }
    int old_row=row, old_menu=menu;
    if (key==K(ESCAPE)) {
        if (menu==BOOK) close_menu();
        else { row=menu==DEBUG_PAGE?DEBUG_ROW:KEY_ROW+menu-2; menu=BOOK; }
    } else if (key==K(DOWN)) row=(row+1)%rows();
    else if (key==K(UP)) row=(row+rows()-1)%rows();
    else if (menu==KEYBOARD || menu==CONTROLLER) {
        if (key==K(RETURN)) capturing=1;
        if (key==K(DELETE)) config.binding[menu-2][action_order[row]]=0;
    } else if (key==K(LEFT) || key==K(RIGHT) || key==K(RETURN)) {
        if (menu==DEBUG_PAGE) {
            int i=LOGGING+row;
            if (row==DEBUG_RETURN_ROW) navigate(K(ESCAPE));
            else if (row==PARTY_ROW) {
                if (experimental_party) experimental_party=0;
                else if (pc_main_blocked(MAIN_PARTY)) party_warning=1;
            }
            else {
                int delta=key==K(LEFT)?-1:1;
                config.option[i]=(config.option[i]+delta+counts[i])%counts[i];
                if (i==CRASH_LOG) pc_diagnostics(config.option[CRASH_LOG]);
                else publish_debug();
            }
        } else if (row==DEBUG_ROW) {
            menu=DEBUG_PAGE; row=0;
        } else if (row<KEY_ROW) {
            if (row==AA && config.option[UPSCALE]) return;
            int n=counts[row], dir=key==K(LEFT)?-1:1;
            do {
                config.option[row]=(config.option[row]+dir+n)%n;
            } while (row==AA && ((config.option[AA]==SSAA && config.option[RESOLUTION]>=2) ||
                     (config.option[AA]==MSAA && !config.option[RENDERER])));
            if ((config.option[AA]==SSAA && config.option[RESOLUTION]>=2) ||
                (config.option[AA]==MSAA && !config.option[RENDERER])) config.option[AA]=AA_OFF;
            apply();
        } else if (key==K(RETURN)) {
            if (row<=PAD_ROW) { menu=2+row-KEY_ROW; row=0; }
            else if (row==DEFAULTS_ROW) { config=defaults; apply(); }
            else close_menu();
        }
    }
    if (key==K(ESCAPE) || menu<old_menu) queued_sound=BACK_SOUND;
    else if (menu!=old_menu || key==K(RETURN) || key==K(DELETE)) queued_sound=SELECT_SOUND;
    else if (row!=old_row || ((key==K(LEFT) || key==K(RIGHT)) && (menu==DEBUG_PAGE || row<KEY_ROW)))
        queued_sound=MOVE_SOUND;
}
static uint64_t until[4];
static float amount[4], pointer[2], stick[12], sensor[3], gyro[3], gyro_pointer[2];
static int buttons[SDL_GAMEPAD_BUTTON_COUNT], connected, has_motion;
static float mouse_delta[2];


static void bind(int code) {
    if (code==K(ESCAPE)) capturing=0;
    else if (code==K(F1) || code==K(F10) || code==K(F11)) return;
    else if (code && ((code>=PAD)==(menu==3))) {
        config.binding[menu-2][action_order[row]]=code;
        capturing=0;
    }
    if (!capturing) queued_sound=code==K(ESCAPE)?BACK_SOUND:SELECT_SOUND;
}

// Fixed front-end input. Mouse navigation uses the same edges as the
// keyboard. Wait for the game to acknowledge a move before accepting it.
static uint64_t taps[PLUS+1], step_end, step_next, target_until;
static int target=-1, target_page, click, step=-1, shortcut;
static uint64_t dash_tap;
static int carousel;
static int adjusting_level(void) { return menu==DEBUG_PAGE && LOGGING+row==LEVEL_OVERRIDE; }
static void cancel_target(void) {
    target=-1;
    click=0;
    step=-1;
}
static void point_at(float x,float y,int pressed) {
    if (!canvas || view.h<=0 || capturing || pc_in_game()) return;
    SDL_RenderCoordinatesFromWindow(canvas,x,y,&x,&y);
    x=(x-view.x)*640/view.w;
    y=(y-view.y)*480/view.h;
    if (x<0 || x>=640 || y<0 || y>=480) return;
    if (pc_wide()) x=320+(x-320)*4/3;
    int page=native_page(), item=-1;
    if (menu) {
        if (party_warning) {
            if (pressed && x>=92 && x<551 && y>=267 && y<289)
                navigate(x<320?K(ESCAPE):K(RETURN));
            return;
        }
        int slot=pc_row_hit(x,y);
        if (slot>=0) {
            item=first_row()+slot;
            if (item<rows()) {
                if (item!=row) queued_sound=MOVE_SOUND;
                row=item;
                if (pressed) navigate(adjusting_level() && x<376?K(LEFT):K(RETURN));
            }
        }
        return;
    }
    switch (page) {
    case MAIN_PAGE:
        if (x<320 && x>0) {
            if (y>=80 && y<168) item=0;
            if (y>=203 && y<279) item=2;
            if (y>=279 && y<333) item=4;
        } else if (x>=320 && x<640) {
            if (y>=118 && y<206) item=1;
            if (y>=218 && y<321) item=3;
        }
        break;
    case OPTIONS_PAGE:
        if (x>84 && x<350 && y>=80 && y<305) item=(int)((y-80)/45);
        break;
    case TEXT_PAGE:
        if (x>=380 && x<590 && y>=96 && y<276) item=(int)((y-96)/30);
        break;
    case VOICE_PAGE:
        if (x>=380 && x<590 && y>127 && y<245) item=y>=186;
        break;
    case SOUND_PAGE:
        if (x>=380 && x<590 && y>=136 && y<235) item=(int)((y-136)/33);
        break;
    case PLAYERS_PAGE:
        if (x>=128 && x<512 && y>=105 && y<260) item=(int)((x-128)/96);
        break;
    case PAUSE_PAGE:
        if (x>=-40 && x<=322) item=pc_pause_hit(y);
        break;
    case EQUIP_PAGE:
        if (y>123 && y<251 && x>194 && x<446) item=y>190;
        break;
    case CONFIRM_PAGE:
        if (y>266 && y<355 && x>96 && x<544) item=x>=320;
        break;
    case MISSION_PAGE:
        if (y>=81 && y<296 && x>60 && x<578) item=(int)((y-81)/43);
        break;
    case FILE_PAGE: case MAP_PAGE:
        if (x>42 && x<598 && y>38 && y<325) {
            item=y<140?0:y>248?2:1;
            if (!pressed && item!=1 && carousel==item+1 && page==target_page) return;
            carousel=item+1;
        }
        break;
    case RINGS_PAGE:
        if (y>45 && y<292 && x>48 && x<592) item=(x>=320)+2*(y>171);
        break;
    default:
        if (pressed) taps[TWO]=SDL_GetTicks()+85;
        return;
    }
    if (item<0) { carousel=0; cancel_target(); return; }
    if (target!=item || target_page!=page) click=0;
    target_page=page;
    target=item;
    click|=pressed;
    target_until=SDL_GetTicks()+1400;
}

static int mouse_step(int page,int idx,uint64_t now) {
    if (page!=target_page || now>target_until) cancel_target();
    if (step>=0 && now<step_end) return step;
    if (target<0 || now<step_next) return -1;
    int current=focus_quit?MAIN_QUIT:idx;
    if (page==PAUSE_PAGE) current=focus_pause?PAUSE_OPTIONS:pause_row(idx);
    if (target==current) {
        int go=click;
        cancel_target();
        if (go) taps[TWO]=now+70;
        return -1;
    }
    if (page==MAIN_PAGE || page==RINGS_PAGE) {
        if (current==4) step=target<2?DOWN:UP;
        else if (target==4) step=current<2?UP:DOWN;
        else if ((current&1)!=(target&1)) step=(target&1)?RIGHT:LEFT;
        else step=target<current?UP:DOWN;
    } else if (page==CONFIRM_PAGE || page==PLAYERS_PAGE) step=target>current?RIGHT:LEFT;
    else step=target<current?UP:DOWN;
    if (page==MAP_PAGE || page==FILE_PAGE) {
        // Carousel entries scroll to the centre.
        target=1;
        step_next=now+400;
    } else step_next=now+170;
    step_end=now+74;
    return step;
}

int pc_menu_pad(int action) {
    // Nintendo labels the east button A. Xbox A and PlayStation Cross
    // are south. Follow the printed buttons on every recognized device.
    if (action==TWO) return family==2?P(EAST):P(SOUTH);
    if (action==ONE) return family==2?P(SOUTH):P(EAST);
    static const int fixed[]={P(DPAD_UP),P(DPAD_DOWN),P(DPAD_LEFT),P(DPAD_RIGHT),
        0,0,0,0,P(START),P(BACK)};
    return (unsigned)action<SDL_arraysize(fixed)?fixed[action]:0;
}
// Status retains its original settings slot. The Adventure pages listen
// for Wii Plus, also used for Pause in gameplay. Fixed menu navigation
// takes priority over conflicting assignments.
int pc_status_binding(int pad) {
    int code=config.binding[pad][MINUS];
    if (!code) return 0;
    if (pad) {
        if (code==pc_menu_pad(TWO) || code==pc_menu_pad(ONE) ||
            (code>=P(DPAD_UP) && code<=P(DPAD_RIGHT)) ||
            (code>=NEG(LEFTX) && code<=POS(LEFTY))) return defaults.binding[1][MINUS];
    } else if (code==K(RETURN) || code==K(KP_ENTER) || code==K(ESCAPE) ||
               (code>=K(RIGHT) && code<=K(UP))) return defaults.binding[0][MINUS];
    return code;
}

// Older profiles saved Back for Status while the menu still accepted
// Start. Keep both inputs usable without rewriting the saved binding.
static int status_button(int code) {
    int binding=pc_status_binding(code>=PAD);
    return binding==code || (binding==P(BACK) && code==P(START));
}

void pc_event(const SDL_Event *e) {
    int code=0, key=0;
    switch (e->type) {
    case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: quitting=1; return;
    case SDL_EVENT_KEY_DOWN:
        code=key=e->key.scancode;
        if (e->key.repeat && (capturing || (key!=K(UP) && key!=K(DOWN) &&
            !(adjusting_level() && (key==K(LEFT) || key==K(RIGHT)))))) return;
        last_pad=0;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        last_pad=0;
        code=MOUSE+e->button.button;
        if (e->button.button==3 && menu && !capturing) { key=K(ESCAPE); break; }
        if (!capturing && !pc_in_game() && e->button.button==1 &&
            !(pc_status_prompt() && code==pc_status_binding(0))) {
            point_at(e->button.x,e->button.y,1);
            return;
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (menu && !capturing && e->wheel.y) navigate(e->wheel.y>0?K(UP):K(DOWN));
        return;
    case SDL_EVENT_MOUSE_MOTION: {
        float dx=e->motion.xrel, dy=e->motion.yrel;
        int dir=fabsf(dx)>fabsf(dy) ? (dx>0) : 2+(dy>0);
        if (capturing && menu==2 && fabsf(dx)+fabsf(dy)>6) { bind(MOVE+dir); return; }
        if ((dx || dy) && !click) point_at(e->motion.x,e->motion.y,0);
        if (!menu) {
            mouse_delta[0]+=dx;
            mouse_delta[1]+=dy;
            if (dx || dy) last_pad=0;
            if (fabsf(dx)+fabsf(dy)>1) {
                until[dir]=SDL_GetTicks()+90;
                amount[dir]=SDL_min(1.f,(fabsf(dx)+fabsf(dy))/10);
            }
        }
        return;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        code=PAD+e->gbutton.button;
        last_pad=1;
        if (code==P(DPAD_DOWN)) key=K(DOWN);
        if (code==P(DPAD_UP)) key=K(UP);
        if (code==P(DPAD_RIGHT)) key=K(RIGHT);
        if (code==P(DPAD_LEFT)) key=K(LEFT);
        if (code==pc_menu_pad(TWO)) key=K(RETURN);
        if (code==pc_menu_pad(ONE)) key=K(ESCAPE);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e->gaxis.axis<2 && !capturing) {
            static int direction[2];
            int axis=e->gaxis.axis;
            if (abs(e->gaxis.value)<13000) direction[axis]=0;
            if (abs(e->gaxis.value)<20000) return;
            int sign=e->gaxis.value>0?1:-1;
            if (direction[axis]==sign) return;
            direction[axis]=sign;
            key=axis?(sign>0?K(DOWN):K(UP)):(sign>0?K(RIGHT):K(LEFT));
        } else if (abs(e->gaxis.value)<22000) return;
        last_pad=1;
        code=AXIS+2*e->gaxis.axis+(e->gaxis.value>0);
        break;
    default: return;
    }
    if (capturing) { bind(code); return; }
    if (key==K(F10)) {
        SDL_SetWindowRelativeMouseMode(screen,!SDL_GetWindowRelativeMouseMode(screen));
        return;
    }
    if (key==K(F11)) {
        config.option[DISPLAY_MODE]=config.option[DISPLAY_MODE]?0:2;
        apply();
        save();
        return;
    }
    if (key) { cancel_target(); carousel=0; }
    if (pc_in_game() && code && code==config.binding[code>=PAD][THRUST]) dash_tap=SDL_GetTicks()+55;
    if (key==K(F1) && (pc_options_visible() || pc_paused())) {
        if (menu) close_menu();
        else shortcut=1;
    } else if (menu) navigate(key);
    else if (!pc_in_game() && SDL_GetTicks()>=suppress && code) {
        int action=pc_status_prompt() && status_button(code)?PLUS:
            key==K(UP)?UP:key==K(DOWN)?DOWN:key==K(LEFT)?LEFT:key==K(RIGHT)?RIGHT:
            key==K(RETURN)||key==K(KP_ENTER)?TWO:key==K(ESCAPE)?ONE:-1;
        if (action>=0) taps[action]=SDL_GetTicks()+70;
    }
}

void pc_pad(SDL_Gamepad *pad, const float *accel, const float *rotation, float x, float y) {
    connected=1;
    has_motion=SDL_GamepadHasSensor(pad,SDL_SENSOR_GYRO) || SDL_GamepadHasSensor(pad,SDL_SENSOR_GYRO_R);
    int type=SDL_GetGamepadType(pad);
    family=(type>=SDL_GAMEPAD_TYPE_PS3 && type<=SDL_GAMEPAD_TYPE_PS5) ? 1 :
           (type>=SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO && type<=SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR) ? 2 : 0;
    for (int i=0;i<SDL_GAMEPAD_BUTTON_COUNT;i++) buttons[i]=SDL_GetGamepadButton(pad,i);
    for (int i=0;i<6;i++) {
        float v=SDL_GetGamepadAxis(pad,i)/32768.f;
        stick[i*2]=SDL_clamp((-v-.23f)/.77f,0.f,1.f);
        stick[i*2+1]=SDL_clamp((v-.23f)/.77f,0.f,1.f);
    }
    pad_remote_axes(accel,1,sensor);
    pad_remote_axes(rotation,1,gyro);
    gyro_pointer[0]=x; gyro_pointer[1]=y;
}

static float level(int code, uint64_t now) {
    if (!code) return 0;
    if (code<MOUSE) {
        int n;
        const bool *keys=SDL_GetKeyboardState(&n);
        return code<n && keys[code];
    }
    if (code==MOUSE) return 0;
    if (code<MOVE) return !!(SDL_GetMouseState(NULL,NULL)&SDL_BUTTON_MASK(code-MOUSE));
    if (code<PAD) return until[code-MOVE]>now ? amount[code-MOVE] : 0;
    if (!connected) return 0;
    if (code>=AXIS) return stick[code-AXIS];
    return code-PAD<SDL_GAMEPAD_BUTTON_COUNT && buttons[code-PAD];
}

static _Atomic int shaking;
static _Atomic uint64_t jar_until;
int pc_shaking(void) {
    return shaking && time_base()>=jar_until;
}

// The flying jar consumes a thrust edge for each upward stroke. In that
// state, route the held binding here instead of alternating the steering
// accelerometer. Never synthesize the separate Jump / dismount button.
unsigned pc_jar_input(unsigned player,unsigned flags) {
    static uint64_t next;
    if (player) return flags;
    uint64_t now=time_base();
    const uint64_t stroke=120ull*60750;
    jar_until=now+stroke;
    if (!shaking) {
        next=0;
        return flags;
    }
    if (now<next) return flags&~4u;
    next=now+stroke;
    pc_note("Jar lift",0);
    return flags|4u;
}
// The Night Palace carpet integrates the signed input once per update.
// Keep neutral exactly zero, even when the steering calibration is nonzero.
static _Atomic int carpet_axis;
float pc_carpet_axis(void) { return carpet_axis/1024.f; }

// The translated player update may run twice per video tick. Consume each
// mapped press once, with a short buffer for presses during jump takeoff.
static _Atomic uint64_t dash_until, launch_until;
int pc_dash(unsigned player) {
    if (player || !atomic_load(&dash_until)) return 0;
    uint64_t expiry=atomic_exchange(&dash_until,0);
    return expiry && SDL_GetTicks()<=expiry;
}

// The air dash detector also polls during mounting. Keep a separate
// rising edge for launch objects. Holding Dash cannot fire it again.
static int launch_pressed(void) {
    uint64_t expiry=atomic_exchange(&launch_until,0);
    if (!expiry || SDL_GetTicks()>expiry) return 0;
    dash_until=0;
    return 1;
}
int pc_launch_ring(void) {
    if (!launch_pressed()) return 0;
    pc_note("Launch ring",0);
    return 1;
}
int pc_catapult(unsigned angle) {
    if (angle) {
        atomic_exchange(&launch_until,0);
        return 0;
    }
    if (!launch_pressed()) return 0;
    pc_note("Catapult launch",0);
    return 1;
}

void pc_controls(void) {
    static uint64_t previous, pulse[6];
    static int held[ACTIONS];
    static const uint32_t bits[] = {BUTTON_RIGHT,BUTTON_LEFT,BUTTON_UP,BUTTON_DOWN,BUTTON_A,BUTTON_B,
        BUTTON_ONE,BUTTON_TWO,BUTTON_PLUS,BUTTON_MINUS,BUTTON_HOME};
    uint64_t now=SDL_GetTicks();
    float dt=SDL_min(.04f,(now-previous)/1000.f);
    previous=now;
    int enabled=!menu && now>=suppress && ((SDL_GetWindowFlags(screen)&SDL_WINDOW_INPUT_FOCUS) ||
                  !strcmp(SDL_GetCurrentVideoDriver(),"dummy"));
    float state[ACTIONS]={0};
    uint32_t mask=0, pressed=0;
    int page=native_page(), idx=native_index(page);
    int playing=pc_in_game();
    int status=!playing && pc_status_prompt();
    if (!status) taps[PLUS]=0;
    // SDL generates the first directional press. Repeat only the long
    // numeric selector, where single-stepping can take up to 50 presses.
    static int repeat_dir;
    static uint64_t repeat_at;
    int dir=0;
    if (adjusting_level() && connected && last_pad) {
        if (level(P(DPAD_LEFT),now) || level(NEG(LEFTX),now)>.5f) dir=-1;
        if (level(P(DPAD_RIGHT),now) || level(POS(LEFTX),now)>.5f) dir=1;
    }
    if (dir!=repeat_dir) { repeat_dir=dir; repeat_at=now+420; }
    else if (dir && now>=repeat_at) {
        navigate(dir<0?K(LEFT):K(RIGHT));
        repeat_at=now+65;
    }
    static int relative;
    if (!playing && SDL_GetWindowRelativeMouseMode(screen)) {
        relative=1;
        SDL_SetWindowRelativeMouseMode(screen,false);
    } else if (playing && relative) {
        relative=0;
        SDL_SetWindowRelativeMouseMode(screen,true);
    }
    if (!playing || !enabled) {
        dash_until=launch_until=dash_tap=0;
        memset(pulse,0,sizeof pulse);
    }
    int simulated=enabled && !playing?mouse_step(page,idx,now):-1;
    static const int fixed_key[]={K(UP),K(DOWN),K(LEFT),K(RIGHT),0,0,K(ESCAPE),K(RETURN),0,K(TAB)};
    static const int axis[]={NEG(LEFTY),POS(LEFTY),NEG(LEFTX),POS(LEFTX)};

    for (int i=0;i<ACTIONS;i++) {
        if (enabled && status && (i==PLUS || i==MINUS)) {
            state[i]=i==PLUS && (now<taps[PLUS] || level(pc_status_binding(0),now) ||
                                 level(pc_status_binding(1),now) ||
                                 (status_button(P(START)) && level(P(START),now)));
        } else if (enabled && !playing && i<=MINUS) {
            state[i]=i==simulated || (i<=TWO && now<taps[i]) ||
                level(fixed_key[i],now) || level(pc_menu_pad(i),now) ||
                (i<=RIGHT && level(axis[i],now)>.4f);
        } else if (enabled && playing) {
            int key_action=i==STEER_L?STEER_R:i==STEER_R?STEER_L:i;
            float key=level(config.binding[0][key_action],now), pad=level(config.binding[1][i],now);
            // Shared defaults must not send both Plus and Minus on pause.
            if (i==MINUS) {
                if (config.binding[0][MINUS]==config.binding[0][PLUS]) key=0;
                if (config.binding[1][MINUS]==config.binding[1][PLUS]) pad=0;
            }
            if (i>=FLICK_L && i<=SHAKE) {
                for (int j=THRUST;j<=PULL;j++) {
                    if (config.binding[0][j]==config.binding[0][i]) key=0;
                    if (config.binding[1][j]==config.binding[1][i]) pad=0;
                }
            }
            state[i]=SDL_max(key,pad);
            if (i==THRUST && dash_tap>now) state[i]=1;
        }
        int on=state[i]>.25f;
        if (on && i<=HOME_BUTTON) mask|=bits[i];
        if (on && !held[i]) {
            if (i<=HOME_BUTTON) pressed|=1u<<i;
            if (i==THRUST) dash_until=launch_until=now+220;
            if (i>=FLICK_L && i<=DROP) pulse[i-THRUST]=now+165;
            if (i>=ONE && i<=SHAKE) pc_note(bindings[i],0);
            if (i==CENTER) pointer[0]=pointer[1]=0;
        }
        held[i]=on;
    }
    shaking=playing && enabled && held[SHAKE];
    static int swallow;
    if (!mask) swallow=0;
    if (page!=MAIN_PAGE && (focus_quit || main_action>=0)) {
        focus_quit=confirm_quit=main_request=0;
        main_track=main_action=-1;
    }
    if (page!=PAUSE_PAGE && (focus_pause || pause_action>=0)) {
        focus_pause=pause_request=0;
        pause_track=pause_action=-1;
    }
    focus_pc=page==OPTIONS_PAGE && idx==2;
    int up=pressed&(1<<UP), down=pressed&(1<<DOWN), accept=pressed&(1<<TWO), back=pressed&(1<<ONE);
    if (!menu && (page==OPTIONS_PAGE || page==PAUSE_PAGE) &&
        (shortcut || ((focus_pc || focus_pause) && accept))) {
        queued_sound=SELECT_SOUND;
        menu=BOOK; row=scroll=0;
        SDL_SetWindowRelativeMouseMode(screen,false);
        cancel_target();
        memset(taps,0,sizeof taps);
        swallow=1;
    } else if (!menu && page==MAIN_PAGE) {
        if (focus_quit) {
            if (back || up || down || (pressed&((1<<LEFT)|(1<<RIGHT)))) {
                if (!confirm_quit) {
                    focus_quit=0;
                    main_request=1+main_return(idx,up,down);
                } else queued_sound=BACK_SOUND;
                swallow=1;
                confirm_quit=0;
            } else if (accept) {
                if (confirm_quit) quitting=1;
                queued_sound=0xa9002a00u;
                confirm_quit=1;
            }
        } else if ((down && idx>=2) || (up && idx<2)) {
            focus_quit=swallow=1;
            main_request=1+MAIN_QUIT;
        }
    } else if (!menu && page==PAUSE_PAGE) {
        if (focus_pause && (up || down || back)) {
            focus_pause=0;
            int target=back?pause_row(idx):up?PAUSE_STATUS:PAUSE_QUIT;
            pause_request=1+target;
            swallow=1;
        } else if ((up && idx==PAUSE_OPTIONS) || (down && idx==PAUSE_STATUS)) {
            focus_pause=swallow=1;
            pause_request=1+PAUSE_OPTIONS;
        }
    }
    shortcut=0;
    if (swallow || focus_pause || focus_quit || menu) mask=0;
    // The replaced display page must never receive an accept event.
    if (focus_pc) mask&=~BUTTON_TWO;
    input_pad_buttons(0,mask);
    pc_book();
    float gain=.5f+.25f*config.option[SENSITIVITY];
    float tilt=(state[STEER_R]-state[STEER_L])*gain*1.1f;
    float pitch=(state[TIP_UP]-state[TIP_DOWN])*gain*1.3f;
    float lift=pitch;
    if (state[PULL]>.25f) pitch=-2.55f;
    float a[3]={sinf(pitch),sinf(tilt)*cosf(pitch),cosf(tilt)*cosf(pitch)};
    // SDL's gyroscope is optional. Unsensored gamepads still use the bindings.
    int motion=connected && has_motion && config.option[GYRO] && enabled && playing;
    if (motion) {
        static int calibrated;
        static float zero[3];
        if ((!calibrated || state[CENTER]) && SDL_fabsf(sensor[2])+SDL_fabsf(sensor[1])>.4f) {
            memcpy(zero,sensor,sizeof zero);
            calibrated=1;
        }
        if (calibrated) for (int j=0;j<3;j++) {
            float delta=sensor[j]-zero[j];
            if (fabsf(delta)>.065f) a[j]+=delta;
            if (!j && fabsf(delta)>.15f) lift+=delta;
        }
        input_gyro(0,gyro);
        if (last_pad && !state[CENTER]) memcpy(pointer,gyro_pointer,sizeof pointer);
    } else input_gyro(0,(float[3]){0});
    carpet_axis=playing && enabled && fabsf(lift)>.10f?
        (int)(-1024.f*SDL_clamp(lift,-1.3f,1.3f)):0;
    // Turning the remote over for reverse also flips the horizontal axis.
    // Correct steering before adding independent gestures and calibration.
    if (state[PULL]>.25f || (motion && a[2]<0)) a[1]=-a[1];
    for (int j=2;j<6;j++) {
        if (enabled && pulse[j]>now)
            a[j/2]+=(j%2?-1:1)*(pulse[j]-now>45 ? 2.6f : -1.1f)*gain;
    }
    // In the US build the centre lane corresponds to 22 report counts
    // above electrical zero. With no compensation a flat pad turns right.
    a[1]+=22.f/104.f;
    input_motion(0,a,atan2f(-a[0],a[2]));
    for (int j=0;j<4;j++) {
        int axis=j/2, sign=j%2?1:-1, code=config.binding[0][AIM_L+j];
        float step=state[AIM_L+j]*dt*2;
        if (enabled && playing && code>=MOVE && code<PAD) {
            float delta=mouse_delta[(code-MOVE)/2]*(code%2?1:-1);
            step=SDL_max(0.f,delta)*2/SDL_max(1.f,(axis?view.h:view.w));
            step+=level(config.binding[1][AIM_L+j],now)*dt*2;
        }
        pointer[axis]=SDL_clamp(pointer[axis]+sign*gain*step,-1.f,1.f);
    }
    mouse_delta[0]=mouse_delta[1]=0;
    if (enabled) input_pointer(0,pointer[0],pointer[1]);
    if (!connected) last_pad=0;
    pc_glyphs(last_pad,family);
    connected=0;
}

const char *label(int code) { return pc_binding_label(code,family); }

const char *pc_binding_label(int code,int family) {
    static const char *face[][4]={{"A","B","X","Y"},{"Cross","Circle","Square","Triangle"},{"B","A","Y","X"}};
    static const char *pad[][11]={
        {"View","Guide","Menu","LS","RS","LB","RB","Up","Down","Left","Right"},
        {"Share","PS","Options","L3","R3","L1","R1","Up","Down","Left","Right"},
        {"-","Home","+","LS","RS","L","R","Up","Down","Left","Right"}};
    static const char *axes[]={"LS left","LS right","LS up","LS down","RS left","RS right","RS up","RS down","LT","LT","RT","RT"};
    static const char *mouse[]={"Left click","Middle click","Right click","Mouse 4","Mouse 5"};
    static const char *move[]={"Mouse left","Mouse right","Mouse up","Mouse down"};
    if (code==0) return "Unbound";
    if (code<MOUSE) return SDL_GetScancodeName(code);
    if (code<MOVE) return code>MOUSE && code<=MOUSE+5 ? mouse[code-MOUSE-1] : "Mouse";
    if (code<PAD) return move[code-MOVE];
    if (code>=AXIS) {
        if (family && code>=AXIS+8) return family==1 ? (code>=AXIS+10?"R2":"L2") : (code>=AXIS+10?"ZR":"ZL");
        return axes[code-AXIS];
    }
    if (code<PAD+4) return face[family][code-PAD];
    if (code<PAD+15) return pad[family][code-PAD-4];
    const char *s=SDL_GetGamepadStringForButton(code-PAD);
    return s?s:"Extra";
}

