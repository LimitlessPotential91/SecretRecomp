// SPDX-License-Identifier: GPL-3.0-or-later
// Build button marks at runtime. The atlas itself comes from the local disc.
#include "pc.h"
#include "gx.h"
#include <math.h>
#include <stdlib.h>
#include <stdatomic.h>

static _Atomic unsigned glyphs;
enum { CROSS=128, CIRCLE, SQUARE, TRIANGLE, SPACE, SHIFT, ENTER, ESC };
static unsigned symbol(int code, int family) {
    if (code>=PAD && code<PAD+4) {
        static const unsigned buttons[3][4]={
            {'A','B','X','Y'}, {CROSS,CIRCLE,SQUARE,TRIANGLE}, {'B','A','Y','X'}
        };
        return buttons[family][code-PAD];
    }
    if (code==SDL_SCANCODE_ESCAPE) return ESC;
    if (code==SDL_SCANCODE_SPACE) return SPACE;
    if (code==SDL_SCANCODE_RETURN || code==PAD+SDL_GAMEPAD_BUTTON_START) return ENTER;
    if (code==SDL_SCANCODE_LSHIFT || code==SDL_SCANCODE_RSHIFT) return SHIFT;
    if (code>=SDL_SCANCODE_A && code<=SDL_SCANCODE_Z) return 'A'+code-SDL_SCANCODE_A;
    return 0;
}

void pc_glyphs(int pad, int family) {
    unsigned packed=0;
    const int target[]={PLUS,TWO,ONE};
    const int fixed[2][3]={{SDL_SCANCODE_RETURN,SDL_SCANCODE_RETURN,SDL_SCANCODE_ESCAPE},
        {pc_menu_pad(PLUS),pc_menu_pad(TWO),pc_menu_pad(ONE)}};
    for (int i=0;i<3;i++) packed|=symbol(pc_in_game()?config.binding[pad][target[i]]:fixed[pad][i],family)<<(8*i);
    atomic_store(&glyphs,packed);
}

unsigned pc_atlas(uint64_t hash, int width, int height) {
    unsigned marks=atomic_load(&glyphs);
    if (width==256 && height==256 && hash==0x8b64126a580dbe6full) return marks;
    if (width!=512 || height!=512) return 0;
    switch (hash) {
    case 0x4a9bfa4e673584ebull: return marks | (1u<<24); // Options
    case 0x423711b01af105a6ull: return marks | (2u<<24); // file select
    case 0xe38b287af17ded14ull: return marks | (3u<<24); // title
    default: return 0;
    }
}

static int ink(unsigned c, int x, int y) {
    int dx=abs(x), dy=abs(y);
    switch (c) {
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
    if (c<'A'||c>'Z'||x< -5||x>=5||y< -5||y>=5) return 0;
    const char *row=letters[c-'A']+2*((y+5)/2);
    int bits=(row[0]-'0')*16+(row[1]>='a'?row[1]-'a'+10:row[1]-'0');
    return bits & (16>>((x+5)/2));
}

void pc_marks(uint8_t *pixels, unsigned marks) {
    const int centers[][3][2]={
        {{244,138},{244,160},{244,181}},
        {{0,0},{412,244},{434,244}},
        {{0,0},{447,499},{469,499}},
        {{0,0},{220,397},{220,434}}
    };
    int page=marks>>24, stride=page?512:256;
    for (int i=0;i<3;i++) {
        if (i==0 && page) continue;
        unsigned c=(marks>>((page==3?1:i)*8))&255;
        int cx=centers[page][i][0],cy=centers[page][i][1];
        if (!c) continue;
        for (int y=-9;y<=9;y++) for (int x=-9;x<=9;x++) {
            uint8_t *p=pixels+4*((cy+y)*stride+cx+x);
            if (x*x+y*y>81) { p[3]=0; continue; }
            int dark=ink(c,x,y);
            p[0]=dark?20:250;
            p[1]=dark?24:218;
            p[2]=dark?45:139;
            p[3]=255;
        }
    }
}

