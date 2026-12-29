// SPDX-License-Identifier: GPL-3.0-or-later
#include "pc.h"
#include "pc_profile.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#endif

static FILE *logfile;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static _Atomic int running;
static _Atomic unsigned game_frames;
static _Atomic uint64_t phase_ns[PC_PHASES];
uint64_t pc_profile_start(void) { return running ? SDL_GetTicksNS() : 0; }
void pc_profile_end(int phase, uint64_t start) {
    if (start) atomic_fetch_add(&phase_ns[phase],SDL_GetTicksNS()-start);
}

// Include each presentation interval once. The last display time alone
// undersamples high refresh rates and can hide repeated pictures.
static struct { double span; int fresh; } display[256];
static unsigned display_count;
static double max_late;

static unsigned draws, vertices, uploads, copies, shaders, pipelines, readbacks;
// The game thread records every GX submit, including partial batches.
// Report queue contention separately from the full present/replay time.
static unsigned submits;
static uint64_t queue_ns;
void pc_submit_lock(void) {
    uint64_t start=SDL_GetTicksNS();
    pc_lock();
    queue_ns+=SDL_GetTicksNS()-start;
    submits++;
}
static unsigned generated;
static double generation_fps,host_ms,max_host_ms;
static uint64_t last_draw;
void pc_generated(void) { ++generated; }
static double present_fps,logic_fps,cpu,ram;
static int gpu=-1;
static char resource[128], event[64], scene[64]="Boot",status[196];
static char effects[240];
static int failed;
static uint64_t origin;

static double process_seconds(void) {
#ifdef _WIN32
    FILETIME created,exit_time,k,u;
    GetProcessTimes(GetCurrentProcess(),&created,&exit_time,&k,&u);
    PROCESS_MEMORY_COUNTERS m={.cb=sizeof m};
    if (GetProcessMemoryInfo(GetCurrentProcess(),&m,sizeof m)) ram=m.WorkingSetSize/1048576.;
    return (k.dwLowDateTime+(double)u.dwLowDateTime+4294967296.*(k.dwHighDateTime+u.dwHighDateTime))/1e7;
#else
    struct timespec t;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t);
    FILE *file=fopen("/proc/self/statm","r");
    if (file) {
        unsigned long pages;
        if (fscanf(file,"%*s %lu",&pages)==1) ram=pages*(double)sysconf(_SC_PAGESIZE)/1048576;
        fclose(file);
    }
    return t.tv_sec+t.tv_nsec/1e9;
#endif
}

// Device-wide busy counters, never inferred from frame times.
static int gpu_load(void) {
#ifndef _WIN32
    int best=-1;
    for (int i=0;i<8;i++) {
        char path[100];
        snprintf(path,sizeof path,"/sys/class/drm/card%d/device/gpu_busy_percent",i);
        FILE *f=fopen(path,"r");
        if (f) {
            int value;
            if (fscanf(f,"%d",&value)==1 && value>best && value<=100) best=value;
            fclose(f);
        }
    }
    if (best>=0) return best;
    const char *lib="libnvidia-ml.so.1";
#else
    const char *lib="nvml.dll";
#endif
    static int init_done;
    static void *device;
    static int (*sample)(void *,unsigned *);
    if (!init_done++) {
        SDL_SharedObject *obj=SDL_LoadObject(lib);
        if (obj) {
            int (*init)(void)=(void *)SDL_LoadFunction(obj,"nvmlInit_v2");
            int (*get)(unsigned,void **)=(void *)SDL_LoadFunction(obj,"nvmlDeviceGetHandleByIndex_v2");
            if (init && get && !init() && !get(0,&device))
                sample=(void *)SDL_LoadFunction(obj,"nvmlDeviceGetUtilizationRates");
        }
    }
    unsigned usage[2];
    return sample && !sample(device,usage)?(int)usage[0]:-1;
}

void pc_stats_close(void) {
    running=0;
    pthread_mutex_lock(&lock);
    if (logfile) fclose(logfile);
    logfile=NULL;
    pthread_mutex_unlock(&lock);
}
static void start_log(void) {
    const char *home=getenv("HOME");
#ifdef _WIN32
    if (!home) home=getenv("USERPROFILE");
#endif
    char path[2048],stamp[60];
    time_t wall=time(NULL);
    strftime(stamp,sizeof stamp,"%Y%m%d-%H%M%S",localtime(&wall));
    failed=1;
    if (!home || snprintf(path,sizeof path,"%s/.config/SecretRecomp",home)>=(int)sizeof(path)-100 ||
        !SDL_CreateDirectory(path)) return;
    snprintf(path+strlen(path),100,"/performance-%s-%llu.csv",stamp,(unsigned long long)SDL_GetTicksNS());
    logfile=fopen(path,"wbx");
    if (!logfile) { perror(path); return; }
    fprintf(stderr,"Performance log %s\n",path);
    fputs("elapsed_ms,game_frame,scene,event,disc_file,game_ms,idle_ms,stream_ms,present_ms,graphics_wait_ms,disc_ms,audio_ms,draws,vertices,uploads,backend,scale,display_fps,game_fps,cpu_pct,gpu_pct,rss_mib,copies,compiled_shaders,compiled_pipelines,waited_reads,interpolated_fps,last_display_ms,worst_display_ms,sound_requests,gx_submits,queue_wait_ms,shader_ms,pipeline_ms,cache_write_ms,vk_alloc_ms,fence_ms,texture_decode_ms,texture_upload_ms,recorder_grow_ms,longest_idle_ms,limiter_late_ms,display_intervals_ms,display_samples_lost\n",logfile);
    display_count=0; max_late=0; last_draw=0;
    origin=SDL_GetTicks();
    failed=0;
    running=1;
}

void pc_note(const char *name,int kind) {
    if (!running) return;
    pthread_mutex_lock(&lock);
    if (kind==1) {
        const char *file=strrchr(name,'/');
        snprintf(resource,sizeof resource,"%s",file?file+1:name);
        for (char *p=resource;*p;p++) if (*p==',' || *p=='\r' || *p=='\n') *p='_';
    } else if (kind==2) snprintf(scene,sizeof scene,"%s",name);
    else snprintf(event,sizeof event,"%s",name);
    pthread_mutex_unlock(&lock);
}

// Keep sound cue IDs and the translated caller for comparing two runs
// without recording audio, memory contents or any user files.
void pc_sound_event(unsigned id,unsigned caller) {
    if (!running) return;
    pthread_mutex_lock(&lock);
    size_t n=strlen(effects);
    if (n+20<sizeof effects)
        snprintf(effects+n,sizeof effects-n,"%s%08x@%08x",n?" ":"",id,caller);
    pthread_mutex_unlock(&lock);
}

void pc_graphics(unsigned n,unsigned v,unsigned u,unsigned c,unsigned s,unsigned p,unsigned r) {
    static unsigned old_c,old_s,old_p,old_r;
    unsigned dc=c>=old_c?c-old_c:c,ds=s>=old_s?s-old_s:s,dp=p>=old_p?p-old_p:p,dr=r>=old_r?r-old_r:r;
    old_c=c; old_s=s; old_p=p; old_r=r;
    if (!running) return;
    pthread_mutex_lock(&lock);
    draws=n; vertices=v; uploads=u; copies=dc; shaders=ds; pipelines=dp; readbacks=dr;
    pthread_mutex_unlock(&lock);
}

void pc_timing(float gap,double idle,double stream,double present,double wait,double disc,double audio,double longest_idle) {
    pc_heartbeat(1);
    unsigned frame=++game_frames;
    unsigned batches=submits;
    double queue_ms=queue_ns/1e6;
    submits=0;
    queue_ns=0;
    if (!running) return;
    pthread_mutex_lock(&lock);
    if (logfile) {
        fprintf(logfile,"%llu,%u,%s,%s,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%u,%u,%s,%.3f,%.1f,%.1f,%.1f,",
            (unsigned long long)(SDL_GetTicks()-origin),frame,scene,event,resource,gap,idle,stream,present,
            wait,disc,audio,draws,vertices,uploads,pc_wanted_backend()?"OpenGL":"Vulkan",
            pc_wanted_scale()/8.,present_fps,logic_fps,cpu);
        if (gpu>=0) fprintf(logfile,"%d",gpu);
        fprintf(logfile,",%.1f,%u,%u,%u,%u,%.1f,%.3f,%.3f,%s,%u,%.3f",ram,copies,shaders,pipelines,readbacks,generation_fps,host_ms,max_host_ms,effects,batches,queue_ms);
        for (int i=0;i<PC_PHASES;i++) fprintf(logfile,",%.3f",atomic_exchange(&phase_ns[i],0)/1e6);
        fprintf(logfile,",%.3f,%.3f,",longest_idle,max_late);
        unsigned kept=SDL_min(display_count,SDL_arraysize(display));
        for (unsigned i=0;i<kept;i++)
            fprintf(logfile,"%s%.3f%s",i?" ":"",display[i].span,display[i].fresh?"":"r");
        fprintf(logfile,",%u\n",display_count-kept);
        display_count=0; max_late=0;
        event[0]=resource[0]=effects[0]=0;
        if (frame%30==0) fflush(logfile);
    }
    pthread_mutex_unlock(&lock);
}

void pc_stats(int fresh,uint64_t late_ns) {
    pc_heartbeat(0);
    static uint64_t then;
    static double seconds;
    static unsigned frames,previous;
    static double worst;
    if (!config.option[LOGGING]) { if (running) pc_stats_close(); failed=0; }
    else if (!running && !failed) start_log();
    if (!running && !config.option[METRICS] && !failed) { then=0; return; }
    uint64_t now=SDL_GetTicks();
    uint64_t ns=SDL_GetTicksNS();
    double span=then && last_draw?(ns-last_draw)*1e-6:0;
    last_draw=ns;
    worst=SDL_max(span,worst);
    if (running) {
        pthread_mutex_lock(&lock);
        host_ms=span;
        max_late=SDL_max(max_late,late_ns/1e6);
        if (span>0) {
            if (display_count<SDL_arraysize(display)) {
                display[display_count].span=span;
                display[display_count].fresh=fresh;
            }
            display_count++;
        }
        pthread_mutex_unlock(&lock);
    }
    if (!then) { generated=0; worst=0; then=now; seconds=process_seconds(); previous=game_frames; frames=0; }
    frames++;
    if (now-then>=1000) {
        int busy=gpu_load();
        pthread_mutex_lock(&lock);
        double t=process_seconds(), dt=(now-then)*.001;
        unsigned count=game_frames;
        cpu=100.*(t-seconds)/(dt*SDL_max(1,SDL_GetNumLogicalCPUCores()));
        gpu=busy;
        present_fps=frames/dt; logic_fps=(count-previous)/dt;
        generation_fps=generated/dt; generated=0; max_host_ms=worst; worst=0;
        char value[16]="N/A";
        if (gpu>=0) snprintf(value,sizeof value,"%d%%",gpu);
        snprintf(status,sizeof status,"%.1f FPS  Game %.1f  CPU %.1f%%  GPU %s  RAM %.0f MiB",present_fps,logic_fps,cpu,value,ram);
        pthread_mutex_unlock(&lock);
        frames=0; seconds=t; previous=count; then=now;
    }
    if (!config.option[METRICS] && !failed) return;
    const char *line=failed?"Performance log could not be opened":*status?status:"Sampling performance...";
    float factor=SDL_clamp(view.w/590,1.f,3.f);
    SDL_SetRenderScale(canvas,factor,factor);
    SDL_SetRenderDrawColor(canvas,0,0,0,180);
    SDL_RenderFillRect(canvas,&(SDL_FRect){4,4,8*strlen(line)+14,20});
    SDL_SetRenderDrawColor(canvas,255,245,208,255);
    SDL_RenderDebugText(canvas,11,10,line);
    SDL_SetRenderScale(canvas,1,1);
}
