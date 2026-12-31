#pragma once
#include "pack.h"
#include "meda.h"
#include <string.h>
#include <string>
#include <vector>
extern const PackStart *gMedaStart;
extern w2c_meda gMeda;
static inline void *meda_mem(u32 at) { return gMeda.w2c_memory.data + at; }
[[noreturn]] void meda_exit(int code);
// spanish.cpp
void meda_spanish();      // before the module starts
const u8 *meda_rodata();  // the module's data as it is at the start
// state.cpp
int meda_tex(u32 t);
u32 meda_tex_create(int w, int h);
void meda_tex_update(u32 t, int x, int y, int w, int h, const u8 *px, int pitch, bool abgr);
void meda_tex_free(u32 t);
void meda_image(const u8 *p, u32 n);
bool meda_wants_state();
u32 meda_state_point(bool busy); // bit 0: another state is in place, bit 1: back to the title
void meda_wasi_args(const std::vector<std::string> &a);
