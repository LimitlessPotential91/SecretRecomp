// SPDX-License-Identifier: GPL-3.0-or-later
// Keep a separate live log. The runtime already writes fault addresses,
// module offsets and fatal errors to stderr. Preserve its fault handlers,
// including the page protection handler used by guest memory.
#include "pc.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#define dup _dup
#define dup2 _dup2
#define close _close
#define fileno _fileno
#else
#include <unistd.h>
#endif

static FILE *output;
static int saved=-1;
static pthread_t observer;
static _Atomic int active;
static _Atomic unsigned ticks[2];
static _Atomic(const char *) stages[2]={"startup","startup"};
static _Atomic(const char *) pending;
static _Atomic int snapshot;

// Only the title thread reports transitions. As with stages, event names
// are string literals. Don't retain pointers to guest memory.
void pc_transition(const char *event,int automatic) {
    if (!active) return;
    pending=automatic?event:NULL;
    unsigned flags=pc_overrides();
    fprintf(stderr,"[game frame %u] %s. Missions %u, skills %u, level override %u\n",
            atomic_load(&ticks[1]),event,flags&1,(flags>>1)&1,flags>>8);
}

void pc_archive_complete(int result) {
    if (active) fprintf(stderr,"[game frame %u] Archive DVD callback, result %d\n",
                        atomic_load(&ticks[1]),result);
}

// Consume this request at the next poll on the guest thread. A blocked
// thread may never poll again, so the observer also logs its own snapshot.
int pc_take_snapshot(void) {
    return atomic_load_explicit(&snapshot,memory_order_relaxed) && atomic_exchange(&snapshot,0);
}

// Callers supply string literals. No observer access to game memory or
// mutable UI state, even if a thread is blocked in a driver call.
void pc_stage(int guest,const char *stage) {
    atomic_store_explicit(&stages[guest],stage,memory_order_relaxed);
}

void pc_heartbeat(int guest) {
    if (active) ++ticks[guest];
}

// Never take a render, title, or stats lock here. Either thread can be
// stuck holding one. The observer only reports stalls and recovery.
static void *observe(void *unused) {
    (void)unused;
    unsigned last[2]={0}, seconds[2]={0};
    const char *previous=NULL;
    unsigned waiting=0;
    const char *name[]={"display","game"};
    for (unsigned n=1;active;n++) {
        for (int i=0;i<10 && active;i++) SDL_Delay(100);
        if (!active) break;
        const char *phase=atomic_load(&pending);
        if (phase!=previous) {
            if (waiting>=5) fprintf(output,"[%us] Transition progressed after %us at %s\n",n,waiting,previous);
            previous=phase;
            waiting=0;
        } else if (phase && ++waiting==5) {
            fprintf(output,"[%us] Possible transition hang after %s for %us, frames %u/%u, display %s, GX %s\n",
                    n,phase,waiting,atomic_load(&ticks[0]),atomic_load(&ticks[1]),
                    atomic_load(&stages[0]),atomic_load(&stages[1]));
            snapshot=1;
        }
        for (int i=0;i<2;i++) {
            unsigned count=ticks[i];
            if (last[i]==count) {
                ++seconds[i];
                if (seconds[i]==1 || seconds[i]==5)
                    fprintf(output,"[%us] %s unchanged for %us. Display stage %s, GX stage %s, frames %u/%u\n",
                            n,name[i],seconds[i],atomic_load(&stages[0]),atomic_load(&stages[1]),
                            atomic_load(&ticks[0]),atomic_load(&ticks[1]));
                if (seconds[i]==5) {
                    fprintf(output,"[%us] Possible hang in %s. No frames for 5 seconds, last frame %u\n",n,name[i],count);
                    if (i==1 && !phase) snapshot=1;
                }
            } else {
                if (seconds[i]>=1) fprintf(output,"[%us] %s resumed after %u seconds\n",n,name[i],seconds[i]);
                seconds[i]=0;
                last[i]=count;
            }
        }
        if (n==1 || n%5==0) fprintf(output,"[%us] Display %u, game %u\n",n,last[0],last[1]);
    }
    return NULL;
}

static void finish(void) {
    if (!output) return;
    if (atomic_exchange(&active,0)) pthread_join(observer,NULL);
    snapshot=0;
    fflush(stderr);
    if (saved>=0) {
        dup2(saved,2);
        close(saved);
        saved=-1;
    }
    fputs("Diagnostic logging stopped\n",output);
    fclose(output);
    output=NULL;
}

void pc_diagnostics(int enable) {
    static int registered;
    if (!enable) { finish(); return; }
    if (output) return;
    const char *home=getenv("HOME");
#ifdef _WIN32
    if (!home) home=getenv("USERPROFILE");
#endif
    char path[2048],stamp[40];
    time_t now=time(NULL);
    strftime(stamp,sizeof stamp,"%Y%m%d-%H%M%S",localtime(&now));
    if (!home || snprintf(path,sizeof path,"%s/.config/SecretRecomp",home)>=(int)sizeof(path)-100 ||
        !SDL_CreateDirectory(path)) goto failed;
    snprintf(path+strlen(path),100,"/diagnostic-%s-%llu.log",stamp,(unsigned long long)SDL_GetTicksNS());
    saved=dup(2);
    if (saved<0) goto failed;
    output=fopen(path,"wbx");
    if (!output) { close(saved); saved=-1; goto failed; }
    setvbuf(output,NULL,_IONBF,0);
    fprintf(stderr,"Diagnostic log %s\n",path);
    fflush(stderr);
    if (dup2(fileno(output),2)<0) goto failed;
    fprintf(output,"Secret Recomp %s, %s, %s, %s, frame limit %s\n",stamp,
            SDL_GetPlatform(),setting_value(RENDERER),setting_value(RESOLUTION),setting_value(FPS));
    fprintf(output,"VSync %s, anti-aliasing %s, render scale %s\n",
            setting_value(VSYNC),setting_value(AA),setting_value(UPSCALE));
    ticks[0]=ticks[1]=0;
    pending=NULL;
    active=1;
    if (pthread_create(&observer,NULL,observe,NULL)) { active=0; goto failed; }
    if (!registered) { atexit(finish); registered=1; }
    return;
failed:
    finish();
    config.option[CRASH_LOG]=0;
    SDL_Log("Cannot start crash and hang logging");
}
