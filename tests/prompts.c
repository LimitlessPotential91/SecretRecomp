// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the menu binding resolver, atlas identity and rendered marks
// without loading any game data. Link with pc.c and prompts.c.
#include "pc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int pc_gameplay(void) { return 0; }
int pc_visible_page(void) { return 0; }
int pc_options_visible(void) { return 0; }
unsigned pc_atlas(uint64_t, int, int);
void pc_marks(uint8_t *, unsigned);

#define BUTTON(name) (PAD+SDL_GAMEPAD_BUTTON_##name)
static uint8_t pixels[256][256][4];
static unsigned draw(int device,int binding) {
    int pad=device>=0;
    family=pad?device:0;
    config.binding[pad][MINUS]=binding;
    pc_glyphs(pad,family);
    unsigned marks=pc_atlas(0x8b64126a580dbe6full,256,256);
    assert(marks);
    memset(pixels,0,sizeof pixels);
    pc_marks(&pixels[0][0][0],marks);
    assert(pixels[138][244][3] && pixels[160][244][3] && pixels[181][244][3]);
    return marks;
}
static int ink(int x,int y) {
    return pixels[138+y][244+x][0]==20;
}
int main(void) {
    unsigned tab=draw(-1,SDL_SCANCODE_TAB);
    assert(ink(5,4) && !ink(-5,4));
    unsigned xbox=draw(0,BUTTON(START));
    assert(ink(0,-4) && ink(0,0) && ink(0,4) && !ink(0,2));
    unsigned ps=draw(1,BUTTON(START));
    assert(!strcmp(label(BUTTON(START)),"Options"));
    assert(ink(-6,-4) && !ink(-6,0)); // O in OPT
    unsigned sw=draw(2,BUTTON(START));
    assert(ink(0,-5) && ink(-5,0) && !ink(-5,-5));
    assert(xbox!=ps && ps!=sw && sw!=xbox && sw!=tab);
    assert(draw(-1,SDL_SCANCODE_TAB)==tab);
    assert(draw(-1,SDL_SCANCODE_J)!=tab);
    assert(draw(-1,SDL_SCANCODE_SLASH)!=tab && ink(-4,4) && !ink(4,4));
    assert(draw(1,BUTTON(LEFT_SHOULDER))!=ps);
    assert(!strcmp(label(BUTTON(LEFT_SHOULDER)),"L1"));
    assert(draw(2,BUTTON(BACK))!=sw && ink(4,0) && !ink(0,-4));
    assert(draw(0,BUTTON(WEST))!=xbox && ink(-4,4) && ink(4,4));
    assert(draw(0,0)!=xbox && !pc_status_binding(1));
    // Menu accept / back stay reachable on conflicting old profiles.
    assert(draw(2,BUTTON(EAST))==sw && draw(-1,SDL_SCANCODE_RETURN)==tab);
    puts("Verified Status bindings and device-specific prompt marks");
}
