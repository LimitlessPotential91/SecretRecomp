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
GxCalledList gx_called_list;
Vertex *gx_reserved;
unsigned gx_xf_written[XF_PARTS],gx_used_maps;
int gx_draw_unchanged,pc_shared=1;
static int rate=60,playing=1;
int pc_fps(void) { return rate; }
int pc_gpu_samples(void) { return pc_samples(); }
int pc_gameplay(void) { return playing; }
int pc_in_game(void) { return playing; }
void pc_shader_reset(void) {}
void pc_read_exposed(void) {}

static const GxRectangle area={0,0,640,480};
static float matrix[24],samples[4][4],joints[4][4];
static int draws,intermediates;
static void reset(const GxClear *clear) {
    assert(clear->color_write && clear->depth_write);
    draws=0;
}
static void constants(int slot,const void *data,size_t n) {
    assert(slot==CONSTANTS_MATRICES && (n==12*sizeof(float) || n==sizeof matrix));
    memcpy(matrix,data,n);
}
static void send(const void *data,int count) {
    assert(draws<4 && count==3);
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
static void draw(int type,int count) { assert(type==PRIM_TRIANGLES && count==3); }
const GxBackend gx_backend_vulkan={.clear=reset,.constants_send=constants,.vertices_send=send,.draw=draw};
const GxBackend *gx_backend=&gx_backend_vulkan;
void pc_vk_sample(const GxRectangle *from) {
    assert(from==&area && draws==4 && pc_sample==++intermediates);
}

static void triangle(float offset,float x,int player,int hud) {
    float m[12]={1,0,0,offset,0,1,0,0,0,0,1,-30};
    memcpy(gx.xf,m,sizeof m);
    gx.xf[0x1026]=hud;
    pc_player_mesh(player?0xe142ac0ace6df3b2ull:0);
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
    pc_player_mesh(0);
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
    for (int i=0;i<4;i++) assert(pc_choose_sample(3,&shown,&first,100+i*8333333)==(i+1)%4);
    rate=0;
    shown=0;
    assert(pc_choose_sample(3,&shown,&first,10)==1);
    assert(pc_choose_sample(3,&shown,&first,1000)==1);
    assert(pc_choose_sample(3,&shown,&first,8400000)==2);
    assert(pc_choose_sample(3,&shown,&first,17000000)==3);
    assert(pc_choose_sample(3,&shown,&first,26000000)==0);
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
    puts("Verified distant pivots, instancing, rigid and skinned joints, HUD, cadence, cuts and menus");
}
