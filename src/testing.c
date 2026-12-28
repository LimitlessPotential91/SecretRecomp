// SPDX-License-Identifier: GPL-3.0-or-later
// Test runs can equip skills and finish missions that the saved profile
// does not own. Keep the title's entire data directory isolated until exit,
// even when the last override is switched off part way through a mission.
#include "pc.h"
#include "cpu.h"
#include <sys/stat.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DATA "/title/00010000/52535245/data"
static const char *names[]={"banner.bin","system.sav","mini.sav","game_0.sav","game_1.sav",
                            "game_2.sav","game_3.sav","game_4.sav","game_5.sav"};
static const char *root;
static char session[900];
static _Atomic int isolated;
int test_save_failed;
int pc_test_session(void) { return isolated; }

void pc_end_test(void) {
    if (!session[0]) return;
    for (unsigned i=0;i<SDL_arraysize(names);i++) {
        char path[1024];
        snprintf(path,sizeof path,"%s/%s",session,names[i]);
        SDL_RemovePath(path);
    }
    SDL_RemovePath(session);
    session[0]=0;
}

static int start_session(void) {
    SDL_Time now;
    char path[sizeof session];
    if (!SDL_GetCurrentTime(&now) || snprintf(path,sizeof path,"%s/.test-%lld",root,
            (long long)now)>=(int)sizeof path || !SDL_CreateDirectory(root) || mkdir(path,0700)) return 0;
    strcpy(session,path);
    atexit(pc_end_test);
    for (unsigned i=0;i<SDL_arraysize(names);i++) {
        char from[1024],to[1024];
        snprintf(from,sizeof from,"%s" DATA "/%s",root,names[i]);
        snprintf(to,sizeof to,"%s/%s",session,names[i]);
        if (SDL_GetPathInfo(from,NULL) && !SDL_CopyFile(from,to)) return 0;
    }
    isolated=1;
    return 1;
}

void pc_save_path(const char *path,char *out,unsigned long size) {
    size_t n=sizeof DATA-1;
    if (isolated && !strncmp(path,DATA,n) && (!path[n] || path[n]=='/'))
        snprintf(out,size,"%s%s",session,path+n);
    else snprintf(out,size,"%s%s",root,path);
}

static _Atomic unsigned overrides;
unsigned pc_overrides(void) { return overrides; }
void publish_debug(void) {
    unsigned flags=config.option[ALL_MISSIONS] | (config.option[ALL_SKILLS]<<1) | (config.option[LEVEL_OVERRIDE]<<8);
    if (flags && !isolated && (test_save_failed || !start_session())) {
        SDL_Log("Cannot isolate debug saves (%s)",SDL_GetError());
        test_save_failed=1;
        config.option[ALL_MISSIONS]=config.option[ALL_SKILLS]=config.option[LEVEL_OVERRIDE]=0;
        flags=0;
    }
    overrides=flags;
}

void pc_save_root(const char *folder) {
    root=folder;
    publish_debug();
}

// Called only by translated code on the guest thread. One level change in
// either direction updates XP, rings, the soul gauge and SP using the title's
// own reward tables. Keep a snapshot for Off and rebase on profile load.
void pc_sync_level(unsigned manager,GuestFunction step,int loaded) {
    static const int offsets[]={40,44,56,60,68};
    static uint32_t profile,original[SDL_arraysize(offsets)];
    static unsigned applied;
    static int changing;
    if (changing || !manager) return;
    if (loaded) { profile=manager; applied=0; }
    if (profile!=manager) return;
    unsigned level=pc_overrides()>>8;
    if (level==applied) return;
    for (unsigned i=0;i<SDL_arraysize(offsets);i++) {
        if (!applied) original[i]=rd32(manager+offsets[i]);
        else wr32(manager+offsets[i],original[i]);
    }
    applied=level;
    if (!level) return;
    changing=1;
    Cpu saved=cpu;
    cpu.r[1]-=16;
    wr32s(cpu.r[1],saved.r[1]);
    for (unsigned n=0;n<99;n++) {
        unsigned current=rd32(manager+40);
        if (current==level || current>99) break;
        cpu.r[3]=manager+36;
        cpu.r[4]=current<level?1u:UINT32_MAX;
        step();
        if (rd32(manager+40)==current) break;
    }
    cpu=saved;
    changing=0;
}
