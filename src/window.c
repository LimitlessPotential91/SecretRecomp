// SPDX-License-Identifier: GPL-3.0-or-later
// GX produces complete Wii frames on its thread. Only the display thread
// interpolates them. The game's timer, scheduler and sound clock are untouched.
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc.h"
#include "motion.h"
#include "console.h"
#include "gx_vulkan.h"
#include "gx_shot.h"
#include "hardware.h"
#include "ios.h"
#include "pads.h"
#include "input.h"

SDL_Window *screen;
SDL_Renderer *canvas;
SDL_FRect view;
int quitting;
static GLFWwindow *context;
static volatile sig_atomic_t interrupted;
static _Atomic uint64_t options_until;

void pc_options_tick(void) {
    atomic_store(&options_until, SDL_GetTicks() + 180);
}
int pc_options_visible(void) { return SDL_GetTicks() < atomic_load(&options_until); }

static void fail(const char *what) {
    fprintf(stderr, "Secret Rings: %s (%s)\n", what, SDL_GetError());
    exit(10);
}

static _Atomic int wanted_scale, wanted_aa, wanted_backend, wanted_wide;
int pc_wide(void) { return wanted_wide; }
int pc_wanted_scale(void) { return wanted_scale; }
int pc_wanted_aa(void) { return wanted_aa; }
int pc_wanted_backend(void) { return wanted_backend; }

static int scale(void) {
    static const int widths[]={640,1280,1920,2560,2880};
    static const int ratios[]={100,150,170,200,300};
    int pixels=widths[config.option[RESOLUTION]];
    int n=(pixels*100/ratios[config.option[UPSCALE]]+40)/80;
    if (!config.option[UPSCALE] && config.option[AA]==SSAA && n<=16) n*=2;
    return SDL_clamp(n,4,36);
}
void pc_scale(void) {
    pc_set_samples(pc_fps());
    wanted_wide=config.option[ASPECT];
    wanted_scale=scale();
    wanted_backend=config.option[RENDERER];
    wanted_aa=config.option[UPSCALE]?0:config.option[AA];
    gx_scale_numerator=wanted_scale;
    gx_scale_denominator=8;
}

static void sync_display(void) {
    if (canvas && !SDL_SetRenderVSync(canvas,config.option[VSYNC]))
        SDL_Log("VSync unavailable on %s (%s)",SDL_GetRendererName(canvas),SDL_GetError());
}

void pc_apply(void) {
    pc_set_samples(pc_fps());
    static int old_mode=-1,old_res=-1,old_wide=-1;
    int mode=config.option[DISPLAY_MODE], res=config.option[RESOLUTION], wide=config.option[ASPECT];
    if (!context && config.option[RENDERER]) config.option[RENDERER]=0;
    if ((config.option[AA]==MSAA && !config.option[RENDERER]) ||
        (config.option[AA]==SSAA && res>=2)) config.option[AA]=AA_OFF;
    wanted_aa=config.option[UPSCALE]?0:config.option[AA];
    wanted_wide=config.option[ASPECT];
    wanted_scale=scale();
    wanted_backend=config.option[RENDERER];
    sync_display();
    if (old_mode==mode && old_res==res && old_wide==wide) return;
    static const int heights[]={480,960,1440,1920,2160};
    int h=heights[res], w=wide?(h*16/9+1)&~1:h*4/3;
    SDL_SetWindowFullscreen(screen,false);
    SDL_SetWindowFullscreenMode(screen,NULL);
    if (mode==1) {
        SDL_DisplayMode display;
        if (SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(screen),w,h,0,true,&display))
            SDL_SetWindowFullscreenMode(screen,&display);
    }
    // A fullscreen desktop can be smaller than the internal render size.
    // Size the client area before requesting the transition, including on
    // X11 servers without a window manager to resize the window for us.
    SDL_Rect bounds;
    SDL_DisplayID id=SDL_GetDisplayForWindow(screen);
    if (mode) {
        if (SDL_GetDisplayBounds(id,&bounds)) {
            SDL_SetWindowPosition(screen,bounds.x,bounds.y);
            SDL_SetWindowSize(screen,bounds.w,bounds.h);
        }
        SDL_SetWindowFullscreen(screen,true);
    } else {
        if (SDL_GetDisplayUsableBounds(id,&bounds)) {
            float fit=SDL_min(1.f,SDL_min((bounds.w-16.f)/w,(bounds.h-48.f)/h));
            if (fit>0) { w=(int)(w*fit); h=(int)(h*fit); }
        }
        SDL_SetWindowSize(screen,w,h);
    }
    old_mode=mode; old_res=res; old_wide=wide;
}
void window_create(void) {
    if (!SDL_Init(SDL_INIT_VIDEO)) fail("could not start SDL video");
    gx_backend_choose();
    int wide = startup.option[ASPECT];
    files_system_setting_set("IPL.AR", wide);
    input_attach(0, ATTACHMENT_NONE);
    int share=!startup.option[RENDERER] && strcmp(SDL_GetCurrentVideoDriver(),"dummy") && !getenv("SECRET_RECOMP_READBACK");
    screen = SDL_CreateWindow("Sonic and the Secret Rings", wide ? 854 : 640,
                              480, SDL_WINDOW_RESIZABLE | (share?SDL_WINDOW_VULKAN:0));
    if (!screen && share) {
        share=0;
        screen=SDL_CreateWindow("Sonic and the Secret Rings",640,480,SDL_WINDOW_RESIZABLE);
    }
    if (!screen) fail("could not open the game window");
    if (strcmp(SDL_GetCurrentVideoDriver(),"dummy") && glfwInit()) {
        gx_backend_opengl.window_prepare();
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        context = glfwCreateWindow(64, 64, "GX", NULL, NULL);
    }
    if (!context && startup.option[RENDERER]) fail("OpenGL 3.3 required");
    pc_apply();
    if (share) canvas=pc_vulkan_renderer();
    if (!strcmp(SDL_GetCurrentVideoDriver(),"dummy") && getenv("SECRET_RECOMP_BENCH")) {
        // Exercise the Vulkan path without requiring a window system. Saves
        // are isolated by the benchmark harness. No desktop blit is measured.
        pc_shared=2;
        SDL_SetWindowSize(screen,640,480);
    }
    vk_picture_sink = pc_shared?NULL:pc_frame;
    if (!canvas) canvas = SDL_CreateRenderer(screen, gx_backend->name);
    if (!canvas) canvas = SDL_CreateRenderer(screen, NULL);
    if (!canvas) fail("could not open a presentation renderer");
    sync_display();
    SDL_SetRenderDrawBlendMode(canvas, SDL_BLENDMODE_BLEND);
    gx_backend->window_ready(NULL);
    fprintf(stderr, "Secret Rings: GX %s, SDL %s, %d/8x, %d fps (0 = unlimited)\n",
            gx_backend->name, SDL_GetRendererName(canvas), gx_scale_numerator, pc_fps());
}
GLFWwindow *window_handle(void) { return context; }
void window_refresh_size(void) {}
void window_size(int *w, int *h) { *w = 640; *h = 480; }

// A single pending frame bounds latency even if the display stalls.
typedef struct {
    uint8_t *data[4];
    size_t capacity[4];
    int samples;
    int w, h;
    uint64_t time;
} Picture;
static Picture pending,incoming,assembling;
static int shown,uploaded=-1;
static uint64_t first;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static SDL_Texture *latest;
static int width, height;

static void queue_frame(const uint8_t *pixels,int w,int h,int flip,int capture,int index) {
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return;
    size_t size = (size_t)w*h*4;
    if (assembling.capacity[index]<size) {
        uint8_t *data=realloc(assembling.data[index],size);
        if (!data) fail("insufficient memory for a frame");
        assembling.data[index]=data;
        assembling.capacity[index]=size;
    }
    uint8_t *dst=assembling.data[index];
    if (flip) for (int y=0;y<h;y++)
        memcpy(dst+(size_t)y*w*4,pixels+(size_t)(h-1-y)*w*4,(size_t)w*4);
    else memcpy(dst,pixels,size);
    if (capture) gx_shot_write(dst,w,h);
    if (w!=assembling.w || h!=assembling.h || index==1) assembling.samples=0;
    assembling.w=w;
    assembling.h=h;
    if (index) {
        if (index==assembling.samples+1) assembling.samples=index;
        return;
    }
    assembling.time=SDL_GetTicksNS();
    pthread_mutex_lock(&lock);
    Picture swap=pending;
    pending=assembling;
    assembling=swap;
    assembling.samples=0;
    pthread_mutex_unlock(&lock);
}

void pc_frame(const uint8_t *pixels,int w,int h) { queue_frame(pixels,w,h,0,0,pc_sample); }
void pc_gl_pixels(const uint8_t *pixels,int w,int h,int capture,int index) { queue_frame(pixels,w,h,1,capture,index); }

static SDL_Texture *texture(void) {
    SDL_Texture *result = SDL_CreateTexture(canvas, SDL_PIXELFORMAT_XBGR8888,
                                           SDL_TEXTUREACCESS_STREAMING, width, height);
    if (!result) fail("could not allocate display texture");
    SDL_SetTextureScaleMode(result, SDL_SCALEMODE_LINEAR);
    return result;
}

static void consume(void) {
    pthread_mutex_lock(&lock);
    if (!pending.time) {
        pthread_mutex_unlock(&lock);
        return;
    }
    Picture swap = incoming;
    incoming = pending;
    pending = swap;
    pending.time = 0;
    pthread_mutex_unlock(&lock);
    if (width != incoming.w || height != incoming.h) {
        SDL_DestroyTexture(latest);
        latest = NULL;
        width = incoming.w;
        height = incoming.h;
        fprintf(stderr, "GX frame size %d x %d\n", width, height);
    }
    shown=0;
    uploaded=-1;
    if (!latest) latest=texture();
}

// When running on the software limiter the two clocks can line up so
// closely that normal GX jitter alternates a repeat with a skipped frame.
// Nudge the next deadline toward the middle of the arrival interval. Never
// sleep waiting for a producer while holding SDL's shared Vulkan queue.
static int64_t trim;
static int fresh;
void pc_presented(int index,uint64_t arrival,uint64_t now) {
    fresh=1;
    if (!index) return;
    pc_generated();
    int fps=pc_fps();
    if (index!=1 || !fps || config.option[VSYNC] || now<arrival) return;
    int64_t step=1000000000ll/fps;
    int64_t age=(int64_t)(now-arrival);
    if (age<=step) trim=SDL_clamp((step/2-age)/4,-step/24,step/24);
}

static SDL_Texture *cpu_view(uint64_t now) {
    if (!latest) return NULL;
    int index=pc_choose_sample(incoming.samples,&shown,&first,incoming.time,now);
    if (uploaded!=index) pc_presented(index,incoming.time,now);
    if (uploaded!=index && !SDL_UpdateTexture(latest,NULL,incoming.data[index],width*4)) fail("frame upload failed");
    uploaded=index;
    return latest;
}

static void draw(uint64_t now,uint64_t late_ns) {
    fresh=0;
    int w, h;
    SDL_GetRenderOutputSize(canvas, &w, &h);
    float aspect = config.option[ASPECT] ? 16.f/9 : 4.f/3;
    float vw = SDL_min(w, h*aspect), vh = vw/aspect;
    view = (SDL_FRect){(w-vw)/2, (h-vh)/2, vw, vh};
    SDL_SetRenderDrawColor(canvas, 0, 0, 0, 255);
    SDL_RenderClear(canvas);
    SDL_Texture *image=pc_shared && !pc_wanted_backend()?pc_gpu_view(now):cpu_view(now);
    if (image) {
        SDL_SetTextureBlendMode(image,SDL_BLENDMODE_NONE);
        SDL_RenderTexture(canvas,image,NULL,&view);
    }
    pc_stats(fresh,late_ns);
    pc_stage(0,"present");
    SDL_RenderPresent(canvas);
    pc_stage(0,"frame pacing");
}

static void stop(int sig) { interrupted = sig; }

void window_run(void) {
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    uint64_t due = 0, stats = SDL_GetTicksNS();
    int frames = 0;
    while (!interrupted && !quitting) {
        pc_stage(0,"queue wait");
        pc_lock();
        pc_stage(0,"input");
        if (context) glfwPollEvents();
        pads_poll();
        pc_controls();
        consume();
        uint64_t now = SDL_GetTicksNS();
        if (now >= due) {
            int fps = pc_fps();
            uint64_t interval = fps ? 1000000000ull / fps : 0;
            // The dummy driver simulates a blocking 60 Hz display. Let
            // it pace this stress test without the software limiter
            // drifting in phase and hiding queue contention.
            if (pc_shared==2 && config.option[VSYNC] && fps==60 &&
                getenv("SECRET_RECOMP_BENCH_BLOCKING")) interval=0;
            uint64_t late=interval && due ? now-due : 0;
            due = due + interval > now ? due + interval : now + interval;
            pc_stage(0,"render");
            trim=0;
            draw(now,late);
            due=(uint64_t)((int64_t)due+trim);
            frames++;
            if (now - stats >= 1000000000ull) {
                if (getenv("WII_RECOMP_FPS_LOG"))
                    fprintf(stderr, "display %.1f fps\n", frames * 1e9 / (now-stats));
                frames = 0;
                stats = now;
            }
            pc_unlock();
        } else {
            pc_unlock();
            SDL_DelayNS(SDL_min(due-now, 2000000ull));
        }
    }
    pc_stats_close();
    if (power_button_press()) {
        for (uint64_t end = SDL_GetTicks()+5000; SDL_GetTicks() < end;) {
            pads_poll();
            SDL_Delay(10);
        }
    }
    console_power_off("off");
}

