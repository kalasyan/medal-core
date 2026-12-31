// Starts a game recompiled with gbarecomp. The player's ROM stays as it is; a translated game works on a patched copy
// in the game's own data folder.
#include "game.h"
#include "pack.h"
#include "sha1.h"
#include "mobile_platform.h"
#include "runtime.h"
#include <algorithm>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <pthread.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static bool read(const fs::path &p, Bytes &out) {
    std::ifstream f(p, std::ios::binary);
    out.assign(std::istreambuf_iterator<char>(f), {});
    return !out.empty();
}

static bool apply_ips(Bytes &rom, const Bytes &p) {
    size_t i = 5;
    auto be = [&](int n) { size_t v = 0; while (n--) v = v << 8 | p[i++]; return v; };
    if (p.size() < 8 || std::string(p.begin(), p.begin() + 5) != "PATCH")
        return false;
    while (i + 3 <= p.size()) {
        size_t at = be(3);
        if (at == 0x454f46) // "EOF"
            return true;
        if (i + 2 > p.size())
            return false;
        size_t n = be(2);
        bool fill = !n;
        if (fill) {
            if (i + 3 > p.size())
                return false;
            n = be(2);
        } else if (i + n > p.size())
            return false;
        if (rom.size() < at + n)
            rom.resize(at + n);
        if (fill)
            std::fill_n(rom.begin() + at, n, p[i++]);
        else
            std::copy_n(p.begin() + i, n, rom.begin() + at), i += n;
    }
    return false;
}

std::vector<BootKey> game_boot_keys;

static bool is_ours(const Bytes &b) { return gba::sha1(b.data(), b.size()).hex() == GAME_SHA1; }

extern void (*host_rom_text)(uint8_t *, size_t); // gbarecomp.patch

// "The game has been saved", which Navi's translations leave in Japanese (so it shows as garbage in their font)
static void saved_text(uint8_t *rom, size_t n) {
    static const uint8_t jp[] = {0x0e, 0xcd, 0x7e, 0x87, 0xdb, 0xe0, 0x84, 0x61, 0x28, 0x55, 0x43, 0x47, 0xf3};
    static const uint8_t es[sizeof jp] = {0xa4, 0x4c, 0x38, 0x49, 0x3b, 0x38, 0x3b, 0x46, 0x59, 0xf3}; // Guardado.
    static const uint8_t en[sizeof jp] = {0xb0, 0x38, 0x4d, 0x3c, 0x3b, 0x59, 0xf3};                   // Saved.
    auto at = std::search(rom, rom + n, jp, jp + sizeof jp);
    if (at != rom + n)
        std::copy_n(std::string(GAME_ID).ends_with("-es") ? es : en, sizeof jp, at);
}

static int run(const PackStart &st) {
    std::error_code ec;
    fs::path data(st.data_dir), rom(st.rom);
    fs::create_directories(data, ec);
#ifdef __ANDROID__
    // what the runtime has to say, for a bug report
    // (dup2 and not freopen: that one closes 2 first, and another thread may be given the number meanwhile)
    int log = chdir(st.data_dir.c_str()) ? -1 : open("log.txt", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (log >= 0) {
        dup2(log, 1), dup2(log, 2);
        if (log > 2)
            close(log);
        setvbuf(stderr, nullptr, _IONBF, 0), setvbuf(stdout, nullptr, _IONBF, 0);
    }
#endif
    if (*GAME_IPS) {
        host_rom_text = saved_text;
        fs::path made = data / (GAME_ID ".gba");
        Bytes b, p;
        if (!read(made, b) || !is_ours(b)) {
            if (!read(rom, b) || !read(fs::path(st.app_dir) / GAME_IPS, p) || !apply_ips(b, p) || !is_ours(b)) {
                pack::log("the translation does not fit this ROM");
                return 1;
            }
            std::ofstream f(made, std::ios::binary);
            f.write((const char *)b.data(), b.size());
            if (!f.flush()) {
                pack::log("no room for the translated ROM");
                fs::remove(made, ec);
                return 1;
            }
        }
        rom = made;
    }
    std::string dir = data.string(), screen = st.arg("screen", "raw");
    // one battery save for every language of a version
    std::string save = (data / (st.arg("version", "main") + ".sav")).string();
    fs::path states = data / "states" / st.language; // where the launcher looks for them (Store.state)
    fs::create_directories(states, ec);
    if (!fs::exists(states / "suspend.pending")) {
        std::ifstream f(fs::path(st.app_dir) / ("boot-" + st.language + ".keys"));
        for (BootKey k; f >> std::dec >> k.frame >> std::hex >> k.keys;)
            game_boot_keys.push_back(k);
    }
    std::vector<std::string> args = {"game", "--rom", rom.string(), "--rom-sha1", GAME_SHA1, "--save-path", save,
                                     "--state-dir", states.string(), "--screen", screen, "--window", "--bios-hle", "--uncapped"}; // host_window_pack.cpp has its own pace
    setenv("GBARECOMP_DIAGNOSTICS", "0", 1); // no recording of the whole session
    std::vector<char *> av;
    for (auto &a : args)
        av.push_back(a.data());
    av.push_back(nullptr);
    gbarecomp::RunOptions o;
    o.config_dir = dir.c_str();
    o.bios_free_supported = true;
    o.builtin_game_name = GAME_ID;
    o.builtin_rom_sha1 = GAME_SHA1;
    o.diagnostic_replay_default = false;
    o.resume_suspend_state_on_launch = true;
    o.autosave_interval_seconds = 0;
    try {
        for (int rc;;) {
            rc = gbarecomp::run_game((int)args.size(), av.data(), o);
            if (!pack::settings.reset || pack::settings.quit)
                return rc;
            pack::settings.reset = 0;
        }
    } catch (const std::exception &e) {
        pack::log("%s: %s", GAME_ID, e.what());
        return 1;
    }
}

int pack_game_main(const PackStart &st) {
    // recompiled code calls itself deeply: a stack larger than a Java thread's
    struct Job { const PackStart *st; int rc; } job{&st, 1};
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 256 << 20); // only what it uses is ever taken
    pthread_t t;
    if (pthread_create(&t, &a, [](void *p) -> void * { 
            gbarecomp::host_stack_guard_arm_current(32 << 20);
            auto j = (Job *)p;
            j->rc = run(*j->st);
            return nullptr;
         }, &job))
        return run(st);
    pthread_join(t, nullptr);
    return job.rc;
}
