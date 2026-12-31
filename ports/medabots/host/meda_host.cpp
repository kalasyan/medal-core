// The Medabots module: its memory (the GBA's regions at the GBA's addresses), calls through ROM pointers, and the
// "host" imports of shim/host.h on top of native/pack.h.
#include "meda_host.h"
#include <algorithm>
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

const PackStart *gMedaStart;
w2c_meda gMeda;
static jmp_buf sExit;
static int sExitCode;
struct w2c_host {};
struct w2c_wasi__snapshot__preview1;

void meda_exit(int code) {
    sExitCode = code;
    longjmp(sExit, 1);
}

// ---- wasm2c's runtime
extern "C" {
void wasm_rt_init(void) {}
bool wasm_rt_is_initialized(void) { return true; }
void wasm_rt_free(void) {}
void wasm_rt_trap(wasm_rt_trap_t t) {
    pack::log("module stopped: trap %d", (int)t);
    abort();
}
static const uint64_t kReserve = 0x100010000ull; // 4 GB and a guard page: no address of the module gets out
void wasm_rt_allocate_memory(wasm_rt_memory_t *m, uint64_t pages, uint64_t max, bool is64) {
    uint64_t size = pages * 65536;
    uint8_t *p = (uint8_t *)mmap(nullptr, kReserve, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED || mprotect(p, size, PROT_READ | PROT_WRITE)) {
        pack::log("no address space for the game's memory");
        abort();
    }
    // EWRAM is seen again right after itself (the game writes its lists through the mirror)
    int fd = (int)syscall(__NR_memfd_create, "ewram", 0);
    if (fd < 0 || ftruncate(fd, 0x40000))
        pack::log("no EWRAM mirror");
    else
        for (int k = 0; k < 2; k++)
            mmap(p + 0x02000000 + k * 0x40000, 0x40000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0);
    m->data = p, m->pages = pages, m->max_pages = max, m->size = size, m->is64 = is64;
}
uint64_t wasm_rt_grow_memory(wasm_rt_memory_t *m, uint64_t n) {
    uint64_t old = m->pages;
    if (old + n > m->max_pages || mprotect(m->data, (old + n) * 65536, PROT_READ | PROT_WRITE))
        return (uint64_t)-1;
    m->pages += n, m->size = m->pages * 65536;
    return old;
}
void wasm_rt_free_memory(wasm_rt_memory_t *m) { munmap(m->data, kReserve); }
void wasm_rt_allocate_funcref_table(wasm_rt_funcref_table_t *t, uint32_t n, uint32_t max) {
    t->data = (wasm_rt_funcref_t *)calloc(n, sizeof(wasm_rt_funcref_t));
    t->size = n, t->max_size = max;
}
void wasm_rt_free_funcref_table(wasm_rt_funcref_table_t *t) { free(t->data); }

// ---- a call through a pointer of the ROM's data: the GBA address of a function -> the native one (meda_funcs.c)
struct MedaFunc { uint32_t arm; void (*fn)(void); };
extern const struct MedaFunc meda_rom_funcs[];
extern const int meda_rom_func_count;
static u64 nothing(void) { return 0; }
void (*meda_rom_call(u32 at))(void) {
    u32 a = at & ~1u;
    int lo = 0, hi = meda_rom_func_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (meda_rom_funcs[mid].arm == a)
            return meda_rom_funcs[mid].fn;
        if (meda_rom_funcs[mid].arm < a)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    if (a != 0x03005250) { // the link cable's routine in IWRAM: no link here
        static int said;
        if (said++ < 50)
            pack::log("call to %08X: no such function", at);
    }
    return (void (*)(void))nothing;
}

// ---- host imports
u32 w2c_host_tex_create(w2c_host *, u32 w, u32 h) { return meda_tex_create((int)w, (int)h); }
void w2c_host_tex_update(w2c_host *, u32 id, u32 x, u32 y, u32 w, u32 h, u32 px, u32 pitch, u32 abgr) {
    meda_tex_update(id, x, y, w, h, (const u8 *)meda_mem(px), pitch, abgr != 0);
}
void w2c_host_tex_free(w2c_host *, u32 id) { meda_tex_free(id); }
void w2c_host_draw(w2c_host *, u32 tex, u32 blend, u32 linear, u32 v, u32 n, u32 cx, u32 cy, u32 cw, u32 ch) {
    int clip[4] = {(int)cx, (int)cy, (int)cw, (int)ch};
    pack::draw(meda_tex(tex), blend, linear != 0, (const pack::Vertex *)meda_mem(v), n, clip[2] < 0 ? nullptr : clip);
}
void w2c_host_frame(w2c_host *, u32 w, u32 h, u32 out, u32 rect) {
    int o[2];
    pack::Rect r = pack::frame(w, h, &o[0], &o[1]);
    memcpy(meda_mem(out), o, 8), memcpy(meda_mem(rect), &r, 16);
}
void w2c_host_picture(w2c_host *, u32 px, u32 pitch, u32 w, u32 h, u32 rect) {
    pack::Rect r;
    memcpy(&r, meda_mem(rect), 16);
    pack::picture((const uint32_t *)meda_mem(px), pitch, w, h, r);
}
// The port keeps its pace by the sound's queue, which some devices empty in big steps: two pictures then fall in the same
// refresh and one is lost. Here the clock keeps it, and the sound's rate follows the queue (as host_window_pack.cpp).
static void pace() {
    static double next;
    if (pack::audio_queued() < 0) // no sound: the port's own clock does
        return;
    double t = pack::now();
    next += 1 / 59.7275;
    if (t > next + .07 || t < next - .07)
        next = t;
    else
        pack::sleep_ms((int)((next - t) * 1000));
}
static void sound(const int16_t *s, int n) {
    const int want = 3600; // 75 ms at 48 kHz
    int have = pack::audio_queued(), rate = 48000;
    if (have > want * 3) // e.g. after a stall
        return;
    if (have == 0) {
        static const int16_t none[2400 * 2] = {};
        pack::audio(none, 2400, 48000);
        have = 2400;
    }
    if (have > 0)
        rate = (int)(rate * (1 + .005 * fmax(-1, fmin(1, (have - want) / (double)want))));
    pack::audio(s, n, rate);
}

void w2c_host_present(w2c_host *) {
    static const std::string watch = gMedaStart->arg("watch"); // tests: byte addresses, logged when one changes
    if (!watch.empty()) {
        static std::string last;
        static int n;
        std::string now;
        char b[32];
        for (const char *p = watch.c_str(); *p; p += strcspn(p, ","), p += *p == ',') {
            snprintf(b, sizeof b, " %02X", *(u8 *)meda_mem((u32)strtoul(p, nullptr, 16)));
            now += b;
        }
        if (now != last)
            pack::log("watch %d:%s", n, now.c_str()), last = now;
        n++;
    }
    pace();
    pack::present();
}
u32 w2c_host_input(w2c_host *, u32 speed) {
    if (meda_wants_state()) { // no wait in the middle of a frame: the loop's start keeps a state first
        int one = 1;
        memcpy(meda_mem(speed), &one, 4);
        return 0;
    }
    int s = 1, k = pack::input(&s);
    memcpy(meda_mem(speed), &s, 4);
    return (u32)k;
}
void w2c_host_image(w2c_host *, u32 p, u32 n) { meda_image((const u8 *)meda_mem(p), n); }
u32 w2c_host_state(w2c_host *, u32 busy) { return meda_state_point(busy != 0); }
u32 w2c_host_icons(w2c_host *) { return pack::icons(); }
void w2c_host_audio(w2c_host *, u32 p, u32 n) { sound((const int16_t *)meda_mem(p), (int)n); }
u32 w2c_host_audio_queued(w2c_host *) { return std::min(pack::audio_queued(), 48000 * 6 / 100); } // never a wait: see pace()
f64 w2c_host_time(w2c_host *) { return pack::now(); }
void w2c_host_sleep_ms(w2c_host *, u32 ms) { pack::sleep_ms((int)ms); }

// Lua's protected calls
static std::vector<jmp_buf *> sTry;
u32 w2c_host_try_call(w2c_host *, u32 f, u32 L, u32 ud) {
    jmp_buf b;
    size_t depth = sTry.size();
    u32 sp = *w2c_meda_0x5F_stack_pointer(&gMeda);
    sTry.push_back(&b);
    int left = setjmp(b);
    if (!left)
        ((void (*)(w2c_meda *, u32, u32))gMeda.w2c_0x5F_indirect_function_table.data[f].func)(&gMeda, L, ud);
    sTry.resize(depth);
    *w2c_meda_0x5F_stack_pointer(&gMeda) = sp;
    return left != 0;
}
void w2c_host_throw_call(w2c_host *) {
    if (sTry.empty())
        meda_exit(3);
    longjmp(*sTry.back(), 1);
}
}

// options.ini: the launcher's settings over what the file already holds (the game's own menu writes it too)
static void write_options(const PackStart &st) {
    static const char *const keys[] = {"hd_text", "widescreen", "field_3d", "text_speed", "text_font", "text_size", "buttons"};
    std::string path = st.data_dir + "/options.ini", keep, line;
    if (FILE *f = fopen(path.c_str(), "r")) {
        char buf[1200];
        while (fgets(buf, sizeof buf, f)) {
            std::string l = buf, k = l.substr(0, l.find_first_of(" ="));
            bool ours = k == "language" || k == "volume" || k.compare(0, 4, "key_") == 0;
            for (const char *o : keys)
                ours |= k == o && !st.arg(o).empty();
            if (!ours)
                keep += l;
        }
        fclose(f);
    }
    if (FILE *f = fopen(path.c_str(), "w")) {
        fputs(keep.c_str(), f);
        fprintf(f, "language = %s\nvolume = 10\n", st.language == "es" ? "es" : "en-US");
        for (const char *o : keys)
            if (!st.arg(o).empty())
                fprintf(f, "%s = %s\n", o, st.arg(o).c_str());
        fclose(f);
    }
}

int pack_game_main(const PackStart &st) {
    gMedaStart = &st;
    mkdir(st.data_dir.c_str(), 0755);
    write_options(st);
    std::vector<std::string> args = {"/app/medabots", "--rom", "/rom"};
    std::string extra = st.arg("argv"), word; // tests: the port's own options, separated by spaces
    for (char c : extra + " ")
        if (c != ' ')
            word += c;
        else if (!word.empty())
            args.push_back(word), word.clear();
    meda_wasi_args(args);
    static w2c_host host;
    if (setjmp(sExit) == 0) {
        wasm2c_meda_instantiate(&gMeda, &host, (struct w2c_wasi__snapshot__preview1 *)&host);
        meda_spanish();
        w2c_meda_0x5Fstart(&gMeda);
    }
    return sExitCode;
}
