// SPDX-License-Identifier: GPL-3.0-or-later
// Build button marks at runtime. The atlas itself comes from the local disc.
#include "pc.h"
#include "gx.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>

static _Atomic unsigned glyphs;
enum { CROSS=128, CIRCLE, SQUARE, TRIANGLE, SPACE, SHIFT, ENTER, ESC,
       TAB, MENU, VIEW, PLUS_SIGN, MINUS_SIGN, UNBOUND };
static unsigned symbol(int code, int family) {
    if (code>=PAD && code<PAD+4) {
        static const unsigned buttons[3][4]={
            {'A','B','X','Y'}, {CROSS,CIRCLE,SQUARE,TRIANGLE}, {'B','A','Y','X'}
        };
        return buttons[family][code-PAD];
    }
    if (code==PAD+SDL_GAMEPAD_BUTTON_START)
        return family==2?PLUS_SIGN:family==1?0:MENU;
    if (code==PAD+SDL_GAMEPAD_BUTTON_BACK)
        return family==2?MINUS_SIGN:family==1?0:VIEW;
    if (code==SDL_SCANCODE_TAB) return TAB;
    if (code==SDL_SCANCODE_ESCAPE) return ESC;
    if (code==SDL_SCANCODE_SPACE) return SPACE;
    if (code==SDL_SCANCODE_RETURN) return ENTER;
    if (code==SDL_SCANCODE_LSHIFT || code==SDL_SCANCODE_RSHIFT) return SHIFT;
    if (code>=SDL_SCANCODE_A && code<=SDL_SCANCODE_Z) return 'A'+code-SDL_SCANCODE_A;
    return 0;
}

// The upload cache must distinguish a remap as well as a device switch.
// Preserve the full binding for the shortcut, including non-face buttons.
// Only the common atlas has that slot. Other sheets use Accept and Back.
enum { CODE_BITS=10, ACCEPT_SHIFT=12, BACK_SHIFT=20, PAGE_SHIFT=28 };
void pc_glyphs(int pad, int family) {
    int playing=pc_in_game();
    int shortcut=playing?config.binding[pad][PLUS]:pc_status_binding(pad);
    int accept=playing?config.binding[pad][TWO]:pad?pc_menu_pad(TWO):SDL_SCANCODE_RETURN;
    int back=playing?config.binding[pad][ONE]:pad?pc_menu_pad(ONE):SDL_SCANCODE_ESCAPE;
    unsigned packed=shortcut | ((unsigned)(pad?family:0)<<CODE_BITS) |
        (symbol(accept,family)<<ACCEPT_SHIFT) | (symbol(back,family)<<BACK_SHIFT);
    atomic_store(&glyphs,packed);
}

unsigned pc_atlas(uint64_t hash, int width, int height) {
    unsigned marks=atomic_load(&glyphs);
    if (width==256 && height==256 && hash==0x8b64126a580dbe6full) return marks;
    if (width!=512 || height!=512) return 0;
    marks&=~((1u<<ACCEPT_SHIFT)-1);
    switch (hash) {
    case 0x4a9bfa4e673584ebull: return marks | (1u<<PAGE_SHIFT); // Options
    case 0x423711b01af105a6ull: return marks | (2u<<PAGE_SHIFT); // file select
    case 0xe38b287af17ded14ull: return marks | (3u<<PAGE_SHIFT); // title
    default: return 0;
    }
}

static int ink(unsigned c, int x, int y) {
    int dx=abs(x), dy=abs(y);
    switch (c) {
    case TAB: return (x>=5 && x<=6 && dy<=5) || (dy<=1 && x>=-6 && x<=3) ||
                     (x>=-1 && x<=3 && abs(dy+x-3)<=1);
    case MENU: return dx<=5 && (y==-5 || y==-4 || y==-1 || !y || y==3 || y==4);
    case VIEW: return (x>=-6 && x<=2 && y>=-5 && y<=2 && (x<=-5 || y<=-4)) ||
                      (x>=-3 && x<=6 && y>=-2 && y<=5 && (x<=-2 || x>=5 || y<=-1 || y>=4));
    case PLUS_SIGN: return (dx<=1 && dy<=6) || (dy<=1 && dx<=6);
    case MINUS_SIGN: return dy<=1 && dx<=6;
    case UNBOUND: return x*x+y*y>=24 && x*x+y*y<=38 ? 1 : dx<=4 && abs(y+x)<=1;
    case ESC: return (dy<=1 && dx<=5) || (x<0 && abs(dy-x-5)<=1);
    case CROSS: return abs(dx-dy)<=1 && dx<=5 && dy<=5;
    case CIRCLE: return x*x+y*y>=20 && x*x+y*y<=38;
    case SQUARE: return dx<=5 && dy<=5 && (dx>=4 || dy>=4);
    case TRIANGLE: return (y>=-6 && y<=4 && abs(2*dx-y-6)<=2) || (y>=3 && y<=4 && dx<=5);
    case SPACE: return dx<=6 && y>=-1 && y<=2 && (y>=1 || dx>=5);
    case SHIFT: return (dy<=5 && dx<=1) || (y<=0 && abs(dx-y-5)<=1);
    case ENTER: return (x>=3 && x<=5 && y>=-5 && y<=1) || (dy<=1 && dx<=5) || (x<0 && abs(dy-x-5)<=1);
    }
    // Five rows of five pixels, most significant row first.
    static const char *letters[]={
        "0e111f1111","1e111e111e","0f1010100f","1e1111111e","1f101e101f",
        "1f101e1010","0f1013110e","11111f1111","0e0404040e","010101110e",
        "11121c1211","101010101f","111b151111","1119151311","0e1111110e",
        "1e111e1010","0e1111150f","1e111e1211","0f100e011e","1f04040404",
        "111111110e","1111110a04","1111151b11","110a040a11","110a040404","1f0204081f"};
    static const char *digits[]={
        "0e1111110e","040c04040e","1e010e101f","1e010e011e","12121f0202",
        "1f101e011e","0e101e110e","1f01020408","0e110e110e","0e110f010e"};
    if (x< -5||x>=5||y< -5||y>=5) return 0;
    const char *letter=c>='A' && c<='Z'?letters[c-'A']:c>='0' && c<='9'?digits[c-'0']:NULL;
    // Printable shortcut keys can have no alphanumeric characters at all.
    if (!letter) {
        switch (c) {
        case '-': letter="00001f0000"; break;
        case '=': letter="001f001f00"; break;
        case '[': letter="0e0808080e"; break;
        case ']': letter="0e0202020e"; break;
        case '\\': letter="1008040201"; break;
        case ';': letter="0400040408"; break;
        case '\'': letter="0404000000"; break;
        case '`': letter="0804000000"; break;
        case ',': letter="0000040408"; break;
        case '.': letter="0000000606"; break;
        case '/': letter="0102040810"; break;
        default: return 0;
        }
    }
    const char *row=letter+2*((y+5)/2);
    int bits=(row[0]-'0')*16+(row[1]>='a'?row[1]-'a'+10:row[1]-'0');
    return bits & (16>>((x+5)/2));
}

// A small printed label fits in the original 19-texel button. Use the
// binding list's family names for shoulders, triggers and stick clicks.
static void shortcut_label(char text[4],int code,int family) {
    if (code==PAD+SDL_GAMEPAD_BUTTON_BACK && family==1) {
        SDL_strlcpy(text,"SHR",4);
    } else if (code>=SDL_SCANCODE_KP_1 && code<=SDL_SCANCODE_KP_0) {
        snprintf(text,4,"KP%d",(code-SDL_SCANCODE_KP_1+1)%10);
    } else if (code>=MOUSE && code<MOVE) {
        snprintf(text,4,"M%d",code-MOUSE);
    } else if (code>=MOVE && code<PAD) {
        snprintf(text,4,"M%c","LRUD"[code-MOVE]);
    } else if (code>=AXIS && code<AXIS+8) {
        snprintf(text,4,"%cS%c",code<AXIS+4?'L':'R',"LRUD"[(code-AXIS)%4]);
    } else {
        const char *name=pc_binding_label(code,family);
        if (!name || !*name) return;
        if (!name[1]) text[0]=(char)SDL_toupper(*name);
        else if (code>=SDL_SCANCODE_LCTRL && code<=SDL_SCANCODE_RGUI) {
            static const char *keys[]={"LCT","LSH","LAL","LGO","RCT","RSH","RAL","RGO"};
            SDL_strlcpy(text,keys[code-SDL_SCANCODE_LCTRL],4);
        } else {
            for (int i=0;*name && i<3;name++)
                if (SDL_isalnum(*name)) text[i++]=(char)SDL_toupper(*name);
        }
    }
}

static int label_ink(const char *text,int x,int y) {
    // Half-width letters for multi-key names, e.g. OPT, LB and F12.
    int n=(int)SDL_strlen(text);
    if (n==1) return ink(text[0],x,y);
    int start=1-n*3;
    for (int i=0;i<n;i++,start+=6)
        if (ink(text[i],(x-start)*2-5,y)) return 1;
    return 0;
}

void pc_marks(uint8_t *pixels, unsigned marks) {
    const int centers[][3][2]={
        {{244,138},{244,160},{244,181}},
        {{0,0},{412,244},{434,244}},
        {{0,0},{447,499},{469,499}},
        {{0,0},{220,397},{220,434}}
    };
    int page=marks>>PAGE_SHIFT, stride=page?512:256;
    for (int i=0;i<3;i++) {
        if (i==0 && page) continue;
        unsigned c=(marks>>(page==3||i==1?ACCEPT_SHIFT:BACK_SHIFT))&255;
        char text[4]={0};
        if (!i) {
            int code=marks&((1<<CODE_BITS)-1),family=(marks>>CODE_BITS)&3;
            c=code?symbol(code,family):UNBOUND;
            if (!c) shortcut_label(text,code,family);
            if (!c && !text[0]) c=UNBOUND;
        }
        int cx=centers[page][i][0],cy=centers[page][i][1];
        if (!c && !text[0]) continue;
        for (int y=-9;y<=9;y++) for (int x=-9;x<=9;x++) {
            uint8_t *p=pixels+4*((cy+y)*stride+cx+x);
            if (text[1] ? abs(x)>8 || abs(y)>7 : x*x+y*y>81) { p[3]=0; continue; }
            int dark=c?ink(c,x,y):label_ink(text,x,y);
            p[0]=dark?20:250;
            p[1]=dark?24:218;
            p[2]=dark?45:139;
            p[3]=255;
        }
    }
}

