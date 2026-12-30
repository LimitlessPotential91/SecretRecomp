// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Logical rows never index the title's four-entry animation tables.
// Borrow an adjacent pair for the duration of a transition. Only the
// animation lookup sees these indices, never the action dispatcher.
enum { MAIN_COLUMNS=2, MAIN_QUIT=4, PAUSE_STATUS=2, PAUSE_OPTIONS, PAUSE_QUIT };
typedef struct {
    int from,to,extra;
} MenuStep;

static inline MenuStep main_step(int from,int to) {
    if (to==MAIN_QUIT) return (MenuStep){from,from^MAIN_COLUMNS,from^MAIN_COLUMNS};
    if (from==MAIN_QUIT) return (MenuStep){to^MAIN_COLUMNS,to,to^MAIN_COLUMNS};
    return (MenuStep){from,to,-1};
}

static inline MenuStep pause_step(int from,int to) {
    // Status -> Options and Options -> Quit both use tracks 2 -> 3.
    // The inverse moves use the title's reverse clip, including rebound.
    int shift=from==PAUSE_QUIT || to==PAUSE_QUIT;
    return (MenuStep){from-shift,to-shift,PAUSE_OPTIONS-shift};
}

static inline int pause_row(int action) { return action+(action>=PAUSE_OPTIONS); }

static inline int main_return(int origin,int up,int down) {
    if (up) return origin%MAIN_COLUMNS+MAIN_COLUMNS;
    if (down) return origin%MAIN_COLUMNS;
    return origin;
}

// The title submits Status and Quit at rest before the pause fade-in.
// Extend their spacing upwards, keeping the last row on its baseline.
typedef struct { float bottom,pitch,height; } PauseLayout;
static inline float pause_top(PauseLayout layout,int row) {
    return layout.bottom-(PAUSE_QUIT-row)*layout.pitch;
}
static inline int pause_hit(PauseLayout layout,float y) {
    float top=pause_top(layout,0)+(layout.height-layout.pitch)*.5f;
    if (layout.pitch<=0 || y<top || y>=top+(PAUSE_QUIT+1)*layout.pitch) return -1;
    return (int)((y-top)/layout.pitch);
}

// Settings, both binding lists and Debug share one scroll window.
enum { PC_FIRST_Y=96, PC_PITCH=25, PC_VISIBLE=9, PC_LEFT=92, PC_WIDTH=459, PC_BAR=22 };
static inline int pc_row_y(int slot) { return PC_FIRST_Y+slot*PC_PITCH; }
static inline int pc_row_hit(float x,float y) {
    float top=PC_FIRST_Y-PC_PITCH*.5f;
    if (x<PC_LEFT || x>=PC_LEFT+PC_WIDTH || y<top || y>=top+PC_VISIBLE*PC_PITCH) return -1;
    return (int)((y-top)/PC_PITCH);
}
