// The part of SDL2's API the port's drawing code uses, on top of the host's triangles (wasm/mini_sdl.c). Not SDL.
#ifndef MINI_SDL_H
#define MINI_SDL_H
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef uint64_t Uint64;
typedef struct { Uint8 r, g, b, a; } SDL_Color;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { float x, y; } SDL_FPoint;
typedef struct { float x, y, w, h; } SDL_FRect;
typedef struct { SDL_FPoint position; SDL_Color color; SDL_FPoint tex_coord; } SDL_Vertex;
typedef struct { int w, h, pitch; void *pixels; int owned; } SDL_Surface;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Window SDL_Window;
typedef struct { int type; } SDL_Event;
typedef enum { SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND, SDL_BLENDMODE_ADD, SDL_BLENDMODE_MOD = 4 } SDL_BlendMode;
typedef enum { SDL_ScaleModeNearest, SDL_ScaleModeLinear } SDL_ScaleMode;
enum { SDL_PIXELFORMAT_ARGB8888, SDL_PIXELFORMAT_ABGR8888 };
enum { SDL_TEXTUREACCESS_STATIC, SDL_TEXTUREACCESS_STREAMING };
typedef enum {
    SDL_SCANCODE_UNKNOWN = 0, SDL_SCANCODE_A = 4, SDL_SCANCODE_S = 22, SDL_SCANCODE_X = 27, SDL_SCANCODE_Z = 29,
    SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_ESCAPE = 41, SDL_SCANCODE_BACKSPACE = 42, SDL_SCANCODE_RIGHT = 79,
    SDL_SCANCODE_LEFT = 80, SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82
} SDL_Scancode;

#define SDL_malloc malloc
#define SDL_realloc realloc
#define SDL_free free
#define SDL_snprintf snprintf
#define SDL_strcasecmp strcasecmp
#define SDL_strlcpy strlcpy
#define SDL_floorf floorf
#define SDL_ceil ceil
#define SDL_toupper toupper
#define SDL_min(a, b) ((a) < (b) ? (a) : (b))
#define SDL_max(a, b) ((a) > (b) ? (a) : (b))

const char *SDL_GetError(void);
Uint32 SDL_GetTicks(void);
void SDL_SetMainReady(void);
char *SDL_GetBasePath(void);
char *SDL_GetPrefPath(const char *org, const char *app);
SDL_Scancode SDL_GetScancodeFromName(const char *name);
const char *SDL_GetScancodeName(SDL_Scancode sc);
SDL_Surface *SDL_CreateRGBSurfaceWithFormatFrom(void *px, int w, int h, int depth, int pitch, Uint32 format);
void SDL_FreeSurface(SDL_Surface *s);
int SDL_SaveBMP(SDL_Surface *s, const char *path);
SDL_Surface *SDL_LoadBMP(const char *path);

SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 format, int access, int w, int h);
SDL_Texture *SDL_CreateTextureFromSurface(SDL_Renderer *r, SDL_Surface *s);
void SDL_DestroyTexture(SDL_Texture *t);
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *rect, const void *px, int pitch);
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m);
int SDL_SetTextureScaleMode(SDL_Texture *t, SDL_ScaleMode m);
int SDL_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b);
int SDL_SetTextureAlphaMod(SDL_Texture *t, Uint8 a);
int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca);
int SDL_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode m);
int SDL_RenderSetClipRect(SDL_Renderer *r, const SDL_Rect *rect);
int SDL_RenderSetScale(SDL_Renderer *r, float x, float y);
void SDL_RenderGetScale(SDL_Renderer *r, float *x, float *y);
int SDL_RenderFillRectF(SDL_Renderer *r, const SDL_FRect *rect);
int SDL_RenderFillRect(SDL_Renderer *r, const SDL_Rect *rect);
int SDL_RenderCopyF(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *src, const SDL_FRect *dst);
int SDL_RenderGeometry(SDL_Renderer *r, SDL_Texture *t, const SDL_Vertex *v, int nv, const int *idx, int ni);
#endif
