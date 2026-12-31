"""Makes the build tree of the Medabots port: Meda2ReCore's source + its source kit, with the edits wasm32 needs.

usage: prepare.py MEDA2_SOURCE KIT TREE
"""
import re
import shutil
import sys
from pathlib import Path

src, kit, tree = map(Path, sys.argv[1:])
here = Path(__file__).resolve().parent
if tree.exists():
    shutil.rmtree(tree)
shutil.copytree(src, tree)
shutil.copy2(kit / "include/constants/bots_generated.h", tree / "include/constants/")
gen = tree / "generated"
gen.mkdir()
for f in (kit / "generated").glob("*.c"):
    shutil.copy2(f, gen)

# (a kit newer than the source: its 64-bit marks mean nothing here)
p = gen / "name_grid.c"
p.write_text(p.read_text().replace('#include "ptr32.h"\n', "").replace("*PTR32 const", "*const"))

# the pack's languages are English and Spanish
for lang in ("ja", "ptBR"):
    for f in gen.glob(f"*_text_{lang}.c"):
        f.unlink()
t = (gen / "ui_text.c").read_text()
t = re.sub(r"extern const struct PortUiLang gPortUiLang_(ja|ptBR);\n", "", t).replace(", &gPortUiLang_ja, &gPortUiLang_ptBR", "")
(gen / "ui_text.c").write_text(t.replace("gPortUiLangCount = 4", "gPortUiLangCount = 2"))
t = (gen / "game_text.c").read_text()
t = "".join(l for l in t.splitlines(True) if not re.search(r"_(ja|ptBR)\b", l))
(gen / "game_text.c").write_text(t.replace("gPortGameTextCount = 4", "gPortGameTextCount = 2"))

pc = tree / "platform/pc"
for name in ("port_sdl.c", "port_mem.c", "port_watchdog.c", "port_first_run.c"):
    (pc / name).unlink()   # replaced by wasm/pack_platform.c


def edit(path, *pairs):
    p = tree / path
    text = p.read_text(encoding="utf-8")
    for old, new in pairs:
        if old not in text:
            sys.exit(f"{path}: not found: {old[:60]}")
        text = text.replace(old, new)
    p.write_text(text, encoding="utf-8")


# Windows path separators
for name in ("port_import.c", "port_packs.c"):
    p = pc / name
    p.write_text(p.read_text(encoding="utf-8").replace("\\\\", "/"), encoding="utf-8")

# GCC nested functions -> macros of the same body
edit("src/audio/sound_driver.c",
     ("""    void sound_mix_tick_channel(u32 i) {
        struct SoundMixChannel *ch = &gSoundWork->fifoA + i;

        if (ch->sample && !(ch->flags & 1))
            ch->pendingFrames++;
        sound_mix_run_request(ch);
    }
""", """#define sound_mix_tick_channel(i) do { \\
        struct SoundMixChannel *ch = &gSoundWork->fifoA + (i); \\
        if (ch->sample && !(ch->flags & 1)) \\
            ch->pendingFrames++; \\
        sound_mix_run_request(ch); \\
    } while (0)
"""),
     ("""    void sound_track_set_music_pan(struct SoundTrack * track) {
        track->panOverride = val;
        track->dirty |= 0x40;
    }
""", """#define sound_track_set_music_pan(t) do { \\
        struct SoundTrack *track = (t); \\
        track->panOverride = val; \\
        track->dirty |= 0x40; \\
    } while (0)
"""),
     ("""    void sound_track_set_se_pan(struct SoundTrack * track) {
        if (track->soundId == id && track->seqPos) {
            track->panOverride = val;
            track->dirty |= 0x40;
        }
    }
""", """#define sound_track_set_se_pan(t) do { \\
        struct SoundTrack *track = (t); \\
        if (track->soundId == id && track->seqPos) { \\
            track->panOverride = val; \\
            track->dirty |= 0x40; \\
        } \\
    } while (0)
"""),
     ("""    void sound_fade_out_track(u32 idx) {
        if (gSoundWork->tracks[idx].seqPos)
            sound_track_fade_locked(&gSoundWork->tracks[idx], 0, frames);
    }
""", """#define sound_fade_out_track(idx) do { \\
        if (gSoundWork->tracks[idx].seqPos) \\
            sound_track_fade_locked(&gSoundWork->tracks[idx], 0, frames); \\
    } while (0)
"""))

# sound: the host's queue instead of an SDL device
p = pc / "port_audio.c"
t = p.read_text(encoding="utf-8")
t = t.replace("static SDL_AudioDeviceID sDev;", '#include "host.h"\nstatic int sDev;')
a = t.index("    if (!quiet && SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {")
b = t.index("    return 1;", a)
t = t[:a] + "    sDev = !quiet;\n" + t[b:]
t = t.replace("SDL_GetQueuedAudioSize(sDev) < RATE * 4 * 12 / 100", "host_audio_queued() < RATE * 12 / 100")
t = t.replace("SDL_QueueAudio(sDev, buf, n * 4)", "host_audio(buf, n)")
t = t.replace("SDL_GetQueuedAudioSize(sDev) > RATE * 4 * 6 / 100", "host_audio_queued() > RATE * 6 / 100")
t = t.replace("SDL_Delay(1)", "host_sleep_ms(1)")
p.write_text(t, encoding="utf-8")

# save states: asked for where a frame of the main loop starts
edit("src/engine/main.c",
     ("static u32 check_soft_reset(void);\n\nvoid AgbMain", "static u32 check_soft_reset(void);\nvoid port_state_point(void);\nint port_reset_wanted(void);\n\nvoid AgbMain"),
     ("    for (;;) {\n        VBlankIntrWait();", "    for (;;) {\n        port_state_point();\n        VBlankIntrWait();"),
     ("    if ((KEYS_LO(gHeldKeys) & SOFT_RESET_KEYS)", "    if (port_reset_wanted() || (KEYS_LO(gHeldKeys) & SOFT_RESET_KEYS)"))
# (the ROM's copies are wiped when freed: a state is every page in use)
p = pc / "port_import.c"
p.write_text("""#include <stdlib.h>
#include <string.h>
#include <malloc.h>
static void wipe_free(void *p) {
    if (p)
        explicit_bzero(p, malloc_usable_size(p));
    free(p);
}
#define free wipe_free
""" + p.read_text(encoding="utf-8") + """
void port_import_done(void) { // the patch is of no more use
    free(sMain);
    sMain = NULL;
}
""", encoding="utf-8")
# ... and a save newer than the state played is kept (slotNN.sav.before) when that game saves over it
edit("platform/pc/port_save.c",
     ("    sDirty = 0;\n    write_file(sPath, sEeprom, sizeof(sEeprom));", """    sDirty = 0;
    if (sKeepOld) {
        char bak[1100];
        sKeepOld = 0;
        snprintf(bak, sizeof(bak), "%s.before", sPath);
        copy_file(sPath, bak);
    }
    write_file(sPath, sEeprom, sizeof(sEeprom));"""),
     ("static int sDirty;\n", """static int sDirty, sKeepOld;
static int copy_file(const char *from, const char *to);
int port_save_pending(void) { return sDirty; }
void port_save_restored(void) {
    static u8 now[SAVE_FILE_SIZE];
    int was_8k;
    sKeepOld = sPath[0] && read_save_file(sPath, now, &was_8k) && memcmp(now, sEeprom, sizeof(now));
}
"""))

# Lua's protected calls through the host
edit("platform/pc/third_party/lua/ldo.c",
     ("#if !defined(LUAI_THROW)", """#if 1
#include "host.h"
#define LUAI_THROW(L,c)\t\thost_throw()
#define LUAI_TRY(L,c,a)\t\thost_try((int)f, (int)L, (int)ud)
#define luai_jmpbuf\t\tint
#elif !defined(LUAI_THROW)"""),
     ("#include <setjmp.h>", ""))

# calls whose prototype and definition differ (wasm links them by signature); the argument is the one r0 holds there
edit("include/field/player_walk.h", ("void load_map_npc_sprites();", "void load_map_npc_sprites(s32 mode);"))
edit("src/field/map_script_update.c", ("load_map_npc_sprites();", "load_map_npc_sprites(1);"))
edit("src/field/field_update.c", ("field_debug_init_page(0);", "field_debug_init_page();"))
edit("src/battle/action_steps.c", ("closeup_reset_text_states();", "closeup_reset_text_states(0);"))
edit("platform/pc/port_main.c", ('#include "port_first_run.h"', '#include "port_first_run.h"\n#include "port_mod_maps.h"'))
