#pragma once
#include <stdint.h>
#include "menu.h"
#include <SDL3/SDL.h>

enum { DISPLAY_MODE, RENDERER, RESOLUTION, UPSCALE, VSYNC, FPS, AA, METRICS, ASPECT, GYRO, SENSITIVITY,
       LOGGING, ALL_MISSIONS, ALL_SKILLS, LEVEL_OVERRIDE, CRASH_LOG, SETTINGS };
enum { UP, DOWN, LEFT, RIGHT, A, B, ONE, TWO, PLUS, MINUS, HOME_BUTTON,
       STEER_L, STEER_R, TIP_UP, TIP_DOWN, THRUST, PULL, FLICK_L, FLICK_R,
       LIFT, DROP, SHAKE, AIM_L, AIM_R, AIM_U, AIM_D, CENTER, ACTIONS };
typedef struct {
    int option[SETTINGS];
    int binding[2][ACTIONS];
} Config;

enum { MOUSE = 512, MOVE = 530, PAD = 600, AXIS = 650 };
void pc_glyphs(int pad, int family);
extern Config config, startup;
extern const int action_order[ACTIONS];
extern SDL_Window *screen;
extern SDL_Renderer *canvas;
extern int menu, quitting;
extern SDL_FRect view;
void pc_init(int *argc, char ***argv);
void pc_scale(void);
void pc_frame(const uint8_t *pixels, int width, int height);
void pc_event(const SDL_Event *event);
void pc_controls(void);
void pc_options_tick(void);
enum { KEY_ROW=LOGGING, PAD_ROW, DEFAULTS_ROW, DEBUG_ROW, RETURN_ROW };
enum { NATIVE_NONE, MAIN_PAGE, OPTIONS_PAGE, PAUSE_PAGE, FILE_PAGE, MAP_PAGE, MISSION_PAGE, CONFIRM_PAGE, RINGS_PAGE, EQUIP_PAGE, TEXT_PAGE, VOICE_PAGE, SOUND_PAGE, PLAYERS_PAGE };
void pc_native(int page,int index);
int pc_paused(void);
int pc_child_visible(void);
void pc_child_row(float top);
int pc_menu_pad(int action);
int pc_status_binding(int pad);
int pc_status_prompt(void);
const char *pc_binding_label(int code,int device);
int pc_in_game(void);
int pc_wide(void);
int pc_options_visible(void);
int pc_fps(void);
void pc_set_samples(int fps);
int pc_samples(void);
int pc_choose_sample(int count,int *shown,uint64_t *first,uint64_t arrival,uint64_t now);
void pc_pad(SDL_Gamepad *pad, const float *accel, const float *gyro, float x, float y);

enum { AA_OFF, SSAA, FXAA, TAA, MSAA };
void pc_apply(void);
int pc_wanted_scale(void);
int pc_wanted_backend(void);
int pc_wanted_aa(void);
void pc_diagnostics(int enable);
void pc_heartbeat(int guest);
void pc_stage(int guest,const char *stage);
void pc_stats(int fresh, uint64_t late_ns);
void pc_stats_close(void);
void pc_book(void);
void pc_scene_frame(void);
extern int focus_pause;
extern _Atomic int main_track, pause_track;
extern int focus_pc, focus_quit, confirm_quit;
extern int row, capturing, family, save_failed, last_pad;
extern const char *options[], *actions[], *values[SETTINGS][6];
const char *setting_value(int setting);
unsigned pc_overrides(void);
int pc_test_session(void);
void publish_debug(void);
extern int test_save_failed;
const char *label(int code);
int first_row(void);
int rows(void);
void pc_note(const char *name,int kind);
void pc_lock(void);
void pc_unlock(void);
extern int pc_shared;
SDL_Renderer *pc_vulkan_renderer(void);
SDL_Texture *pc_gpu_view(uint64_t now);
enum { MAIN_PARTY=1, PARTY_MODE_ENABLED_BY_DEFAULT=0 };
enum { PARTY_ROW=SETTINGS-LOGGING, DEBUG_RETURN_ROW };
int pc_main_blocked(unsigned index);
int pc_main_selection(void);
extern int party_warning;
int pc_gameplay(void);
int pc_ui_scene(void);
int pc_pause_hit(float y);
int pc_visible_page(void);
extern int native_drawn;
void pc_generated(void);
void pc_presented(int index,uint64_t arrival,uint64_t now);
