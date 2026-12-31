// The drawing calls of shim/SDL2/SDL.h: everything becomes triangles, batched while the state stays the same.
#include <SDL2/SDL.h>
#include "windows.h"
#include "host.h"
#include "mini_sdl.h"

struct SDL_Texture {
    int id, w, h, abgr;
    SDL_BlendMode blend;
    int linear;
    SDL_Color mod;
};
struct SDL_Renderer {
    SDL_Color c;
    SDL_BlendMode blend;
    float sx, sy;
    int clip;
    SDL_Rect cr;
};
static struct SDL_Renderer sR = {{0, 0, 0, 255}, SDL_BLENDMODE_NONE, 1, 1, 0, {0, 0, 0, 0}};

SDL_Renderer *mini_renderer(void) { return &sR; }

#define MAXV 6000
static SDL_Vertex sV[MAXV];
static int sN, sTex, sBlend, sLinear, sClip;
static SDL_Rect sCr;

void mini_flush(void) {
    if (sN)
        host_draw(sTex, sBlend, sLinear, sV, sN, sCr.x, sCr.y, sClip ? sCr.w : -1, sCr.h);
    sN = 0;
}

static SDL_Vertex *room(int n, int tex, int blend, int linear) {
    if (sN + n > MAXV || tex != sTex || blend != sBlend || linear != sLinear || sClip != sR.clip ||
        (sClip && memcmp(&sCr, &sR.cr, sizeof(sCr)))) {
        mini_flush();
        sTex = tex, sBlend = blend, sLinear = linear, sClip = sR.clip, sCr = sR.cr;
    }
    sN += n;
    return sV + sN - n;
}

static void quad(SDL_Vertex *v, const SDL_FRect *d, float u0, float v0, float u1, float v1, SDL_Color c) {
    static const char kX[6] = {0, 1, 0, 0, 1, 1}, kY[6] = {0, 0, 1, 1, 0, 1};
    int i;
    for (i = 0; i < 6; i++) {
        v[i].position.x = (d->x + kX[i] * d->w) * sR.sx, v[i].position.y = (d->y + kY[i] * d->h) * sR.sy;
        v[i].tex_coord.x = kX[i] ? u1 : u0, v[i].tex_coord.y = kY[i] ? v1 : v0;
        v[i].color = c;
    }
}

const char *SDL_GetError(void) { return ""; }
Uint32 SDL_GetTicks(void) { return (Uint32)(Uint64)(host_time() * 1000); }
void SDL_SetMainReady(void) {}
char *SDL_GetBasePath(void) { return strdup("/app/"); }
char *SDL_GetPrefPath(const char *o, const char *a) { (void)o, (void)a; return strdup("/data/"); }
SDL_Scancode SDL_GetScancodeFromName(const char *n) { (void)n; return SDL_SCANCODE_UNKNOWN; }
const char *SDL_GetScancodeName(SDL_Scancode sc) { (void)sc; return ""; }

SDL_Surface *SDL_CreateRGBSurfaceWithFormatFrom(void *px, int w, int h, int depth, int pitch, Uint32 format) {
    SDL_Surface *s = calloc(1, sizeof(*s));
    (void)depth, (void)format;
    s->w = w, s->h = h, s->pitch = pitch, s->pixels = px;
    return s;
}
void SDL_FreeSurface(SDL_Surface *s) {
    if (s && s->owned)
        free(s->pixels);
    free(s);
}

int SDL_SaveBMP(SDL_Surface *s, const char *path) {
    Uint8 h[54] = {'B', 'M'};
    Uint32 size = s->w * s->h * 4, v[] = {54 + size, 0, 54, 40, s->w, s->h, 1 | 32 << 16, 0, size, 2835, 2835, 0, 0};
    FILE *f = fopen(path, "wb");
    int y;
    if (!f)
        return -1;
    memcpy(h + 2, v, 52);
    fwrite(h, 1, 54, f);
    for (y = s->h - 1; y >= 0; y--)
        fwrite((Uint8 *)s->pixels + y * s->pitch, 4, s->w, f);
    return fclose(f);
}

SDL_Surface *SDL_LoadBMP(const char *path) {
    Uint8 h[54];
    Uint32 off, bpp;
    int w, ht, x, y;
    SDL_Surface *s;
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fread(h, 1, 54, f) != 54 || h[0] != 'B')
        return fclose(f), NULL;
    memcpy(&off, h + 10, 4), memcpy(&w, h + 18, 4), memcpy(&ht, h + 22, 4);
    bpp = (h[28] | h[29] << 8) / 8;
    if (w <= 0 || ht <= 0 || w > 4096 || ht > 4096 || (bpp != 3 && bpp != 4))
        return fclose(f), NULL;
    s = SDL_CreateRGBSurfaceWithFormatFrom(malloc(w * ht * 4), w, ht, 32, w * 4, 0);
    s->owned = 1;
    fseek(f, off, SEEK_SET);
    for (y = ht - 1; y >= 0; y--) {
        Uint32 *row = (Uint32 *)s->pixels + y * w;
        for (x = 0; x < w; x++) {
            Uint8 p[4] = {0};
            fread(p, 1, bpp, f);
            row[x] = 0xFF000000u | p[2] << 16 | p[1] << 8 | p[0];
        }
        if (bpp == 3)
            fseek(f, (4 - w * 3 % 4) % 4, SEEK_CUR);
    }
    fclose(f);
    return s;
}

SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 format, int access, int w, int h) {
    SDL_Texture *t = calloc(1, sizeof(*t));
    (void)r, (void)access;
    t->id = host_tex_create(w, h);
    t->w = w, t->h = h, t->abgr = format == SDL_PIXELFORMAT_ABGR8888;
    t->mod = (SDL_Color){255, 255, 255, 255};
    return t;
}
SDL_Texture *SDL_CreateTextureFromSurface(SDL_Renderer *r, SDL_Surface *s) {
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, 0, s->w, s->h);
    SDL_UpdateTexture(t, NULL, s->pixels, s->pitch);
    return t;
}
void SDL_DestroyTexture(SDL_Texture *t) {
    if (!t)
        return;
    mini_flush();
    host_tex_free(t->id);
    free(t);
}
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *q, const void *px, int pitch) {
    mini_flush();
    host_tex_update(t->id, q ? q->x : 0, q ? q->y : 0, q ? q->w : t->w, q ? q->h : t->h, px, pitch, t->abgr);
    return 0;
}
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m) { return t->blend = m, 0; }
int SDL_SetTextureScaleMode(SDL_Texture *t, SDL_ScaleMode m) { return t->linear = m == SDL_ScaleModeLinear, 0; }
int SDL_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b) { return t->mod.r = r, t->mod.g = g, t->mod.b = b, 0; }
int SDL_SetTextureAlphaMod(SDL_Texture *t, Uint8 a) { return t->mod.a = a, 0; }
int SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) { return r->c = (SDL_Color){cr, cg, cb, ca}, 0; }
int SDL_SetRenderDrawBlendMode(SDL_Renderer *r, SDL_BlendMode m) { return r->blend = m, 0; }
int SDL_RenderSetClipRect(SDL_Renderer *r, const SDL_Rect *q) {
    r->clip = q != NULL;
    if (q)
        r->cr = (SDL_Rect){(int)(q->x * r->sx), (int)(q->y * r->sy), (int)(q->w * r->sx), (int)(q->h * r->sy)};
    return 0;
}
int SDL_RenderSetScale(SDL_Renderer *r, float x, float y) { return r->sx = x, r->sy = y, 0; }
void SDL_RenderGetScale(SDL_Renderer *r, float *x, float *y) { *x = r->sx, *y = r->sy; }

int SDL_RenderFillRectF(SDL_Renderer *r, const SDL_FRect *q) {
    quad(room(6, 0, r->blend, 0), q, 0, 0, 0, 0, r->c);
    return 0;
}
int SDL_RenderFillRect(SDL_Renderer *r, const SDL_Rect *q) {
    SDL_FRect f = {0, 0, 16384, 16384};
    if (q)
        f = (SDL_FRect){q->x, q->y, q->w, q->h};
    return SDL_RenderFillRectF(r, &f);
}
int SDL_RenderCopyF(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *s, const SDL_FRect *d) {
    SDL_Rect all = {0, 0, t->w, t->h};
    (void)r;
    if (!s)
        s = &all;
    quad(room(6, t->id, t->blend, t->linear), d, (float)s->x / t->w, (float)s->y / t->h, (float)(s->x + s->w) / t->w,
         (float)(s->y + s->h) / t->h, t->mod);
    return 0;
}
int SDL_RenderGeometry(SDL_Renderer *r, SDL_Texture *t, const SDL_Vertex *v, int nv, const int *idx, int ni) {
    int n = idx ? ni : nv, i, k;
    for (i = 0; i + 3 <= n; i += 3) {
        SDL_Vertex *o = room(3, t ? t->id : 0, t ? t->blend : r->blend, t ? t->linear : 0);
        for (k = 0; k < 3; k++) {
            o[k] = v[idx ? idx[i + k] : i + k];
            o[k].position.x *= r->sx, o[k].position.y *= r->sy;
            if (t) {
                o[k].color.r = o[k].color.r * t->mod.r / 255, o[k].color.g = o[k].color.g * t->mod.g / 255;
                o[k].color.b = o[k].color.b * t->mod.b / 255, o[k].color.a = o[k].color.a * t->mod.a / 255;
            }
        }
    }
    return 0;
}

// ---- FindFirstFile: DIR/PREFIX*SUFFIX
struct MiniFind { DIR *d; char pre[128], suf[128]; };
int FindNextFileA(HANDLE h, WIN32_FIND_DATAA *fd) {
    struct dirent *e;
    while ((e = readdir(h->d))) {
        size_t n = strlen(e->d_name), p = strlen(h->pre), s = strlen(h->suf);
        if (n >= p + s && !strncasecmp(e->d_name, h->pre, p) && !strcasecmp(e->d_name + n - s, h->suf))
            return snprintf(fd->cFileName, sizeof(fd->cFileName), "%s", e->d_name), 1;
    }
    return 0;
}
int FindClose(HANDLE h) { return closedir(h->d), free(h), 1; }
HANDLE FindFirstFileA(const char *pattern, WIN32_FIND_DATAA *fd) {
    char dir[1200], *slash, *star;
    struct MiniFind *h = calloc(1, sizeof(*h));
    snprintf(dir, sizeof(dir), "%s", pattern);
    slash = strrchr(dir, '/');
    *slash = 0;
    star = strchr(slash + 1, '*');
    snprintf(h->pre, sizeof(h->pre), "%.*s", (int)(star - slash - 1), slash + 1);
    snprintf(h->suf, sizeof(h->suf), "%s", star + 1);
    h->d = opendir(dir);
    if (!h->d)
        return free(h), INVALID_HANDLE_VALUE;
    if (FindNextFileA(h, fd))
        return h;
    FindClose(h);
    return INVALID_HANDLE_VALUE;
}
