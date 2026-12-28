// SPDX-License-Identifier: GPL-3.0-or-later
// Assemble the new labels from the player's decoded English menu sheets.
// Only the in-memory upload is changed. The coordinates below refer to RSRE8P.
#include <stdint.h>
#include <string.h>

typedef struct { int x,y,w,h,dx,dy,dw,dh; } Letter;
static void copy_letter(uint8_t *dst,int pitch,const uint8_t *src,int stride,Letter g) {
    for (int j=0;j<g.dh;j++) for (int i=0;i<g.dw;i++) {
        int x=g.x+(2*i+1)*g.w/(2*g.dw), y=g.y+(2*j+1)*g.h/(2*g.dh);
        memcpy(dst+4*((g.dy+j)*pitch+g.dx+i),src+4*(y*stride+x),4);
    }
}

static void pause_options(uint8_t *sheet) {
    // The main heading supplies P. The rest come from Continue and Status.
    static const Letter letters[]={
        {33,58,15,23,20,201,15,23}, {74,11,21,35,35,201,13,23},
        {63,58,13,23,48,201,13,23}, {76,58,7,23,61,201,7,23},
        {33,58,15,23,68,201,15,23}, {48,58,15,23,83,201,15,23},
        {19,125,11,23,98,201,11,23}
    };
    for (unsigned i=0;i<sizeof letters/sizeof *letters;i++)
        copy_letter(sheet,256,sheet,256,letters[i]);
}

static void quit_desktop(uint8_t *sheet) {
    // The four original label UVs start at x=80. Pack the extra line
    // into four strips down the unused left margin, in both colour passes.
    static const Letter letters[]={
        {186,208,26,27,  2, 8,32,33}, {309,26,25,27, 36,18,25,27},
        {258,210,9,23, 63,12,9,23}, {281,15,28,33, 73,17,23,27},
        {255,83,28,33, 105,10,28,33}, {314,150,21,24, 134,21,21,24},
        {181,22,35,36, 163,8,35,36}, {237,21,21,26, 198,19,21,26},
        {309,218,18,24, 219,12,18,24}, {352,151,24,29, 237,16,24,29},
        {228,207,28,33, 261,11,25,29}, {334,153,19,20, 286,21,19,20},
        {155,148,22,28, 305,14,22,28}
    };
    // Source units are slightly wider than the displayed row. Resample
    // into the four strips with a one-texel guard on either side.
    uint8_t line[56][330][4]={0};
    for (unsigned i=0;i<sizeof letters/sizeof *letters;i++)
        copy_letter(&line[0][0][0],330,sheet,512,letters[i]);
    // Turn the O into a Q with a diagonal taken from the leg of K.
    for (int j=0;j<11;j++) for (int i=0;i<4;i++)
        memcpy(line[32+j][19+j+i],sheet+4*((165+j)*512+362+j+i),4);
    for (int k=0;k<4;k++) for (int y=0;y<56;y++) for (int x=-1;x<=72;x++) {
        int col=(k*72+x)*330/288;
        if (col>=0 && col<330)
            memcpy(sheet+4*((64*k+y)*512+2+x),line[y][col],4);
    }
}

void pc_lettering(uint64_t hash,unsigned w,unsigned h,uint8_t *sheet) {
    if (h!=256) return;
    if (w==256 && hash==0xd66eab63e9408adbull) pause_options(sheet);
    if (w==512 && (hash==0xb568d411bfd6d3e5ull || hash==0xce13b066a762ec90ull))
        quit_desktop(sheet);
}
