// Replaces port_sdl.c, port_mem.c, port_watchdog.c and port_first_run.c of Meda2ReCore: the picture, the keys and the
// frame pace come from the launcher's host, the GBA's memory is the module's own linear memory at the same addresses.
#include <SDL2/SDL.h>
#include "port.h"
#include "port_voxel.h"
#include "port_options.h"
#include "port_first_run.h"
#include "host.h"
#include "mini_sdl.h"

void port_text_draw(SDL_Renderer *r, float ox, float oy, float scale);
void port_speed_draw(SDL_Renderer *r, float ox, float oy, float scale, int speed);

int gPortSpeed = 1, gPortHidden, gPortButtons = -1, gPortStartScale;
uint16_t gPortScriptKeys;
const char *gPortShotHdPath, *gPortFirstRunScript;
uint32_t gPortImageSize;
static int sSpeedFrame;
static double sNext;

int port_take_key(void) { return 0; }
void port_video_apply(void) {}
int port_video_init(int scale) { (void)scale; return 1; }
SDL_Renderer *port_video_renderer(void) { return mini_renderer(); }
void port_pad_event(const SDL_Event *e) { (void)e; }
void port_save_shot_hd(void) {}
void port_save_shot_hd_to(const char *path) { (void)path; }
int port_icon_set(void) { return gPortButtons >= 0 ? gPortButtons : host_icons(); }
int port_first_run(char *out, size_t n, const char *script) { (void)out, (void)n, (void)script; return 0; }

int port_buttons_arg(const char *name) {
    static const char *const names[] = {"switch", "xbox", "ps", "keys", "gba"};
    int i;
    for (i = 0; i < 5; i++)
        if (!strcmp(name, names[i]))
            return gPortButtons = i, 1;
    return !strcmp(name, "auto") ? (gPortButtons = -1, 1) : 0;
}

// ---- the save slots' pictures (as in port_sdl.c)
static const uint32_t *sLastFrame;
static uint32_t sThumb[GBA_W * GBA_H];
static int sThumbOk;

void port_thumb_grab(void) {
    int y;
    if (!sLastFrame)
        return;
    for (y = 0; y < GBA_H; y++)
        memcpy(sThumb + y * GBA_W, sLastFrame + y * PORT_WIDE_W + PORT_WIDE_PAD, GBA_W * 4);
    sThumbOk = 1;
}

void port_thumb_save(const char *path) {
    SDL_Surface *s;
    if (!sThumbOk)
        port_thumb_grab();
    if (!sThumbOk)
        return;
    s = SDL_CreateRGBSurfaceWithFormatFrom(sThumb, GBA_W, GBA_H, 32, GBA_W * 4, SDL_PIXELFORMAT_ARGB8888);
    SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
}

// ---- picture
void port_present(const uint32_t *frame) {
    int fw = gPortWide ? PORT_WIDE_W : GBA_W, out[2];
    float d[4], scale, x;
    SDL_Renderer *r = mini_renderer();
    sLastFrame = frame;
    if (gPortSpeed > 1 && sSpeedFrame < gPortSpeed - 1)
        return; // fast forward: only the group's last frame is shown
    host_frame(fw, GBA_H, out, d);
    scale = d[3] / GBA_H;
    if (port_voxel_frame_on())
        port_voxel_draw(r, d[0], d[1], d[2], d[3], fw);
    else
        host_picture(frame + (gPortWide ? 0 : PORT_WIDE_PAD), PORT_WIDE_W * 4, fw, GBA_H, d);
    x = d[0] + (gPortWide ? (PORT_WIDE_PAD + gPortWideUi) * scale : 0);
    port_text_draw(r, x, d[1], scale);
    if (gPortSpeed > 1)
        port_speed_draw(r, d[0], d[1], scale, gPortSpeed);
    mini_flush();
    host_present();
}

int port_poll_input(void) {
    int speed = 1, k = host_input(&speed);
    if (k < 0)
        return 0;
    gPortSpeed = speed < 1 ? 1 : speed > 5 ? 5 : speed;
    *(volatile uint16_t *)0x04000130 = (uint16_t)(~(k | gPortScriptKeys) & 0x3FF);
    return 1;
}

void port_frame_pace(void) {
    double now = host_time();
    if (gPortHidden)
        return;
    if (gPortSpeed > 1) {
        if (++sSpeedFrame < gPortSpeed)
            return;
        sSpeedFrame = 0;
    } else if (sSpeedFrame) {
        sSpeedFrame = 0, sNext = now;
    } else if (host_audio_queued() >= 0) { // the sound card sets the pace
        while (host_audio_queued() > 48000 * 6 / 100)
            host_sleep_ms(1);
        sNext = host_time();
        return;
    }
    sNext += 1 / 59.7275;
    if (now > sNext + 4 / 59.7275) {
        sNext = now;
        return;
    }
    while ((now = host_time()) < sNext)
        if (sNext - now > 0.002)
            host_sleep_ms((int)((sNext - now) * 1000) - 1);
}

// ---- save states (host/state.cpp), from AgbMain
int port_save_pending(void);  // port_save.c
void port_save_restored(void);
void port_game_text_sync(void);
static int sReset;

void port_state_point(void) {
    int r = host_state(port_save_pending());
    if (r & 1) { // everything is as it was then: the clock and the launcher's settings are today's
        sNext = host_time(), sSpeedFrame = 0;
        port_options_load();
        gPortUiOriginal = !gPortHdText;
        port_game_text_sync();
        port_save_restored();
    }
    if (r & 2)
        sReset = 1;
}
int port_reset_wanted(void) {
    int r = sReset;
    return sReset = 0, r;
}

// ---- memory
int port_mem_map(void) { return 1; } // the host maps it before the module starts (EWRAM and its mirror included)
void port_install_fault_handler(void) {}
int port_load_funcs(const char *path) { (void)path; return 1; }
const char *port_func_name(uint32_t arm) { (void)arm; return "?"; }
const char *port_native_name(uint32_t a, uint32_t *off) { (void)a; *off = 0; return "?"; }
uint32_t port_native_off(uint32_t a) { (void)a; return 0; }
void port_watchdog_start(const char *path) { (void)path; }

void port_import_done(void); // port_import.c
int port_load_rom(const char *path) {
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f)
        return 0;
    n = fread((void *)0x08000000, 1, 0x2000000, f);
    fclose(f);
    gPortImageSize = (uint32_t)n;
    host_image((void *)0x08000000, (int)n);
    port_import_done();
    return n > 0;
}
