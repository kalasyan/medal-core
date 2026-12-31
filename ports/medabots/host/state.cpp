// Save states of the Medabots module. All of the game lives in the module's linear memory, and AgbMain's loop asks
// here once a frame (host_state) from always the same depth of calls, so the memory, the stack pointer and the pictures
// given to the graphics card are the whole state. A file only fits the module (MEDA_BUILD) and the game image it was
// made with: any other is refused before anything is touched.
#include "meda_host.h"
#include "meda_build.h"
#include <map>
#include <memory>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

struct w2c_host;
static const u32 PAGE = 4096, IMAGE = 0x08000000, RODATA = 0x10000000;

// ---- textures: the module's numbers stay valid in another run
struct Tex { int id, w, h; bool abgr; std::vector<u32> px; };
static std::map<u32, Tex> sTex;
static u32 sNextTex = 1;

int meda_tex(u32 t) {
    auto it = sTex.find(t);
    return it == sTex.end() ? 0 : it->second.id;
}
u32 meda_tex_create(int w, int h) {
    sTex[sNextTex] = {pack::tex_create(w, h), w, h, false, std::vector<u32>(size_t(w) * h)};
    return sNextTex++;
}
void meda_tex_update(u32 t, int x, int y, int w, int h, const u8 *px, int pitch, bool abgr) {
    auto it = sTex.find(t);
    if (it == sTex.end())
        return;
    Tex &e = it->second;
    e.abgr = abgr;
    for (int k = 0; k < h; k++)
        if (y + k >= 0 && y + k < e.h && x >= 0 && x + w <= e.w)
            memcpy(&e.px[size_t(y + k) * e.w + x], px + k * pitch, w * 4);
    pack::tex_update(e.id, x, y, w, h, px, pitch, abgr);
}
void meda_tex_free(u32 t) {
    if (int id = meda_tex(t))
        pack::tex_free(id);
    sTex.erase(t);
}

// ---- the game image as read from its file: what the file of a state leaves out
static std::vector<u8> sImage;
static u64 sImageHash;
void meda_image(const u8 *p, u32 n) {
    sImage.assign(p, p + n);
    sImage.resize((n + PAGE - 1) / PAGE * PAGE);
    sImageHash = 1469598103934665603ull ^ n;
    for (size_t i = 0; i < sImage.size(); i += 8) {
        u64 v;
        memcpy(&v, &sImage[i], 8);
        sImageHash = (sImageHash ^ v) * 1099511628211ull, sImageHash ^= sImageHash >> 29;
    }
}
static const u8 *known(u32 at) { // a page's content at the start; null: zeros
    if (at >= IMAGE && at - IMAGE < sImage.size())
        return &sImage[at - IMAGE];
    if (at >= RODATA && at - RODATA + PAGE <= MEDA_RODATA)
        return meda_rodata() + (at - RODATA);
    return nullptr;
}
static bool mirror(u32 at) { return at >= 0x02040000 && at < 0x02080000; } // EWRAM again
static bool same(const u8 *p, const u8 *q) {
    static const u8 zero[PAGE] = {};
    return !memcmp(p, q ? q : zero, PAGE);
}

struct Head {
    char magic[8];
    char build[32];
    u64 image;
    u32 mem_pages, sp, textures, next_tex, pages, pad;
};
static const char MAGIC[9] = "MEDAST01";

static bool save(const std::string &path) {
    double t = pack::now();
    const u8 *mem = gMeda.w2c_memory.data;
    std::vector<u32> list;
    for (u64 at = 0; at < gMeda.w2c_memory.size; at += PAGE)
        if (!mirror((u32)at) && !same(mem + at, known((u32)at)))
            list.push_back((u32)at);
    Head h = {};
    memcpy(h.magic, MAGIC, 8), memcpy(h.build, MEDA_BUILD, 32);
    h.image = sImageHash, h.mem_pages = (u32)gMeda.w2c_memory.pages, h.sp = *w2c_meda_0x5F_stack_pointer(&gMeda);
    h.textures = (u32)sTex.size(), h.next_tex = sNextTex, h.pages = (u32)list.size();
    std::string tmp = path + ".new";
    FILE *file = fopen(tmp.c_str(), "wb");
    if (!file)
        return false;
    gzFile f = gzdopen(dup(fileno(file)), "wb1");
    gzbuffer(f, 1 << 18);
    bool ok = f && gzwrite(f, &h, sizeof h) == sizeof h;
    for (auto &e : sTex) {
        u32 v[4] = {e.first, (u32)e.second.w, (u32)e.second.h, e.second.abgr};
        u32 n = (u32)(e.second.px.size() * 4);
        ok = ok && gzwrite(f, v, sizeof v) == sizeof v && (!n || gzwrite(f, e.second.px.data(), n) == (int)n);
    }
    ok = ok && (list.empty() || gzwrite(f, list.data(), (u32)list.size() * 4) == (int)list.size() * 4);
    for (u32 at : list)
        ok = ok && gzwrite(f, mem + at, PAGE) == (int)PAGE;
    ok = f && gzclose(f) == Z_OK && ok;
    ok = !fsync(fileno(file)) && ok;
    fclose(file);
    ok = ok && !rename(tmp.c_str(), path.c_str());
    if (!ok)
        remove(tmp.c_str());
    pack::log("state %s: %s, %d pages, %d textures, %.0f ms", ok ? "saved" : "NOT saved", path.c_str(), (int)list.size(), (int)sTex.size(), (pack::now() - t) * 1000);
    return ok;
}

static const char *load(const std::string &path) { // null: done; else why not, and nothing has changed
    double t = pack::now();
    std::unique_ptr<gzFile_s, int (*)(gzFile)> f(gzopen(path.c_str(), "rb"), gzclose);
    Head h;
    if (!f)
        return "no file";
    gzbuffer(f.get(), 1 << 18);
    auto get = [&](void *p, size_t n) { return n < (1u << 30) && (!n || gzread(f.get(), p, (u32)n) == (int)n); };
    if (!get(&h, sizeof h) || memcmp(h.magic, MAGIC, 8))
        return "not a state";
    if (memcmp(h.build, MEDA_BUILD, 32))
        return "made by another version of the game module";
    if (h.image != sImageHash)
        return "made with another ROM";
    if (h.sp != *w2c_meda_0x5F_stack_pointer(&gMeda) || h.textures > 4096 || h.mem_pages > gMeda.w2c_memory.max_pages ||
        h.pages > (u64)h.mem_pages * 16)
        return "damaged";
    std::map<u32, Tex> tex;
    for (u32 i = 0; i < h.textures; i++) {
        u32 v[4];
        if (!get(v, sizeof v) || v[1] > 8192 || v[2] > 8192)
            return "damaged";
        Tex e = {0, (int)v[1], (int)v[2], v[3] != 0, std::vector<u32>(size_t(v[1]) * v[2])};
        if (!get(e.px.data(), e.px.size() * 4))
            return "damaged";
        tex[v[0]] = std::move(e);
    }
    std::vector<u32> list(h.pages);
    std::vector<u8> data(size_t(h.pages) * PAGE);
    if (!get(list.data(), list.size() * 4) || !get(data.data(), data.size()))
        return "damaged";
    for (size_t i = 0; i < list.size(); i++)
        if (list[i] % PAGE || list[i] >= (u64)h.mem_pages * 65536 || (i && list[i] <= list[i - 1]) || mirror(list[i]))
            return "damaged";
    u8 end;
    int err = 0;
    if (gzread(f.get(), &end, 1) != 0 || (gzerror(f.get(), &err), err != Z_OK)) // the file's own checksum
        return "damaged";
    wasm_rt_memory_t &m = gMeda.w2c_memory;
    if (h.mem_pages > m.pages && wasm_rt_grow_memory(&m, h.mem_pages - m.pages) == (uint64_t)-1)
        return "no memory";
    // from here on it is that game
    size_t k = 0;
    for (u64 at = 0; at < m.size; at += PAGE) {
        if (mirror((u32)at))
            continue;
        const u8 *from = known((u32)at);
        if (k < list.size() && list[k] == at)
            from = &data[k++ * PAGE];
        if (same(m.data + at, from))
            continue;
        if (from)
            memcpy(m.data + at, from, PAGE);
        else
            memset(m.data + at, 0, PAGE);
    }
    m.pages = h.mem_pages, m.size = m.pages * 65536;
    for (auto &e : sTex)
        pack::tex_free(e.second.id);
    sTex = std::move(tex), sNextTex = h.next_tex;
    for (auto &e : sTex) {
        Tex &x = e.second;
        x.id = pack::tex_create(x.w, x.h);
        pack::tex_update(x.id, 0, 0, x.w, x.h, x.px.data(), x.w * 4, x.abgr);
    }
    pack::log("state loaded: %s, %.0f ms", path.c_str(), (pack::now() - t) * 1000);
    return nullptr;
}

// ---- once a frame
static bool sSuspended; // this pause already has its state
bool meda_wants_state() { return pack::settings.paused && !sSuspended; }

u32 meda_state_point(bool busy) {
    static int calls;
    static const std::string dir = gMedaStart->data_dir + "/states/" + gMedaStart->language; // as Store.state
    static const std::string suspend = dir + "/suspend.state", marker = dir + "/suspend.pending";
    auto &s = pack::settings;
    if (!calls)
        mkdir((gMedaStart->data_dir + "/states").c_str(), 0755), mkdir(dir.c_str(), 0755);
    if (calls < 2 && calls++ < 1) // the first picture makes the graphics ready
        return 0;
    if (calls == 2) {
        calls = 3;
        if (!access(marker.c_str(), F_OK)) { // the last run was left, or ended by Android, while paused
            const char *no = load(suspend);
            remove(marker.c_str());
            if (!no)
                return 1;
            pack::log("not going on from the last run: %s", no);
            s.refused = 1;
        }
    }
    if (busy) // the save file is about to be written: with the next frame
        return 0;
    if (s.paused) {
        if (!sSuspended) {
            if (save(suspend))
                if (FILE *f = fopen(marker.c_str(), "w"))
                    fclose(f);
            sSuspended = true;
        }
        int speed;
        pack::input(&speed); // waits here
        if (s.paused || s.quit)
            return 0;
    }
    if (sSuspended)
        remove(marker.c_str()), sSuspended = false;
    u32 r = 0;
    if (int n = s.save_state)
        s.save_state = 0, save(dir + "/state" + std::to_string(n));
    if (int n = s.load_state) {
        s.load_state = 0;
        const char *no = load(dir + "/state" + std::to_string(n));
        if (no)
            pack::log("slot %d not loaded: %s", n, no), s.refused = 1;
        else
            r = 1;
    }
    if (s.reset)
        s.reset = 0, r |= 2;
    return r;
}
