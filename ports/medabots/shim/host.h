// What the game module asks from the launcher's native host (host/meda_host.cpp implements it).
#ifndef PACK_HOST_H
#define PACK_HOST_H
#include <stdint.h>
#define H(name) __attribute__((import_module("host"), import_name(#name)))
H(tex_create) int host_tex_create(int w, int h);
H(tex_update) void host_tex_update(int id, int x, int y, int w, int h, const void *px, int pitch, int abgr);
H(tex_free) void host_tex_free(int id);
// n vertices (SDL_Vertex, 20 bytes) as triangles; blend 0 none, 1 alpha, 2 add, 4 modulate; clip w < 0: none
H(draw) void host_draw(int tex, int blend, int linear, const void *verts, int n, int cx, int cy, int cw, int ch);
// starts a frame: the output's size in out[0..1], and where a w x h picture goes in rect (x, y, w, h)
H(frame) void host_frame(int w, int h, int *out, float *rect);
H(picture) void host_picture(const uint32_t *argb, int pitch, int w, int h, const float *rect);
H(present) void host_present(void);
H(input) int host_input(int *speed); // the GBA keys held (KEYINPUT order, 1 = held), -1: quit
H(image) void host_image(const void *image, int size); // the game image as read, for the save states
// at the start of a frame of the main loop: bit 0 another state is in place, bit 1 back to the title; busy: not now
H(state) int host_state(int busy);
H(icons) int host_icons(void);       // 0 Switch, 1 Xbox, 2 PlayStation, 3 keyboard, 4 the GBA's own
H(audio) void host_audio(const int16_t *stereo, int frames);
H(audio_queued) int host_audio_queued(void); // frames not played yet, -1: no sound
H(time) double host_time(void);              // seconds
H(sleep_ms) void host_sleep_ms(int ms);
// Lua's protected calls (no setjmp in wasm): f(L, ud), 1 if host_throw left it
H(try_call) int host_try(int f, int L, int ud);
H(throw_call) __attribute__((noreturn)) void host_throw(void);
#endif
