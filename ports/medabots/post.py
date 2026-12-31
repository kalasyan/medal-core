"""After wasm2c: the module's macros for this port, its data as a binary file, and the GBA address -> function table.

usage: post.py OUT_DIR ARM_SYMS KIT_TEXT_ES.c

The kit's Spanish text and pictures are those of the Spanish cartridges: here they are set to zero, and spanish.cpp puts
them back from the player's own ROM.
"""
import hashlib
import re
import struct
import sys
from collections import Counter
from pathlib import Path

import es_map

out, syms = Path(sys.argv[1]), Path(sys.argv[2])
hdr = out / "meda-impl.h"
text = hdr.read_text()
MARK = "/* medabots-pack */"
if MARK not in text:
    text += MARK + """
#undef CALL_INDIRECT
#undef DIV_S
#undef REM_S
#undef DIVREM_U
#ifdef __cplusplus
extern "C"
#endif
void (*meda_rom_call(u32 at))(void);
/* a table index, or a GBA address read from the game's data */
static inline void (*meda_target(const wasm_rt_funcref_table_t *t, u32 x))(void) {
  return LIKELY(x < t->size && t->data[x].func) ? t->data[x].func : meda_rom_call(x);
}
#define CALL_INDIRECT(table, t, ft, x, ...) (((t)meda_target(&(table), x))(__VA_ARGS__))
/* the GBA's division routines give 0 for a division by zero */
#define DIV_S(ut, min, x, y) (UNLIKELY((y) == 0) ? 0 : UNLIKELY((x) == min && (y) == -1) ? (ut)min : (ut)((x) / (y)))
#define REM_S(ut, min, x, y) (UNLIKELY((y) == 0 || (y) == -1) ? 0 : (ut)((x) % (y)))
#define DIVREM_U(op, x, y) (UNLIKELY((y) == 0) ? 0 : ((x)op(y)))
"""
    hdr.write_text(text)

first = out / "meda_0.c"
src = first.read_text()
m = re.search(r"const u8 data_segment_data_w2c_meda_0x2Erodata\[\] = \{(.*?)\};\n", src, re.S)
if m:
    data = bytearray(int(v, 16) for v in re.findall(r"0x[0-9a-f]+", m.group(1)))
    BASE = 0x10000000  # --global-base

    def only(what, step=1):
        at = [k.start() for k in re.finditer(re.escape(what), data) if not k.start() % step]
        if len(at) != 1:
            sys.exit(f"the Spanish data: {len(at)} places instead of one")
        return at[0]
    blob, art, items = es_map.kit(sys.argv[3])
    text_at, art_at = only(blob), only(art)
    entry = only(struct.pack("<I", BASE + text_at), 4)  # struct PortGameText: code, blob, len, fix, count, art, list, count
    word = lambda at: struct.unpack_from("<I", data, at)[0]
    assert word(entry + 16) == BASE + art_at
    count_at, list_at, arts_at = (word(entry + k) - BASE for k in (12, 20, 24))
    assert word(arts_at) == len(items) and word(entry + 4) - BASE + 4 <= len(data) and word(word(entry + 4) - BASE) == len(blob)
    data[text_at:text_at + len(blob)] = bytes(len(blob))
    data[art_at:art_at + len(art)] = bytes(len(art))
    for k, (a, o, n) in enumerate(items):
        assert word(list_at + 12 * k) == a
        if a == es_map.DROP:
            struct.pack_into("<I", data, list_at + 12 * k, 0)
    for left in (blob[k:k + 32] for k in range(0, len(blob) - 32, 512)):  # and nowhere else
        if any(left) and left in data:
            sys.exit("Spanish data left in the module")
    (out / "rodata.bin").write_bytes(data)
    (out / "meda_es.h").write_text(f"""#define ES_TEXT {text_at}u
#define ES_TEXT_SIZE {len(blob)}u
#define ES_ART {art_at}u
#define ES_ART_SIZE {len(art)}u
#define ES_TEXT_COUNT {count_at}u
#define ES_ART_COUNT {arts_at}u
""")
    first.write_text(src[:m.start()] + src[m.end():])
# one module, and the host functions do not look at theirs: no table lookup by a GBA address for the instance
for f in out.glob("meda_[0-9].c"):
    t = f.read_text()
    f.write_text(re.sub(r"instance->w2c_0x5F_indirect_function_table\.data\[\w+\]\.module_instance", "instance", t))
(out / "rodata.S").write_text(""".section .rodata
.balign 16
.globl data_segment_data_w2c_meda_0x2Erodata
data_segment_data_w2c_meda_0x2Erodata:
.incbin "rodata.bin"
.section .note.GNU-stack,"",%progbits
""")

# what a save state belongs to
(out / "meda_build.h").write_text(f"""#define MEDA_BUILD "{hashlib.sha256((out / 'meda.wasm').read_bytes()).hexdigest()[:32]}"
#define MEDA_RODATA {(out / "rodata.bin").stat().st_size}u
""")

decl = {}
for m in re.finditer(r"^(\w+) (w2c_meda_(\w+))\((w2c_meda\*[^)]*)\);", text, re.M):
    decl[re.sub(r"0x([0-9A-F]{2})", lambda k: chr(int(k.group(1), 16)), m.group(3))] = m.group(2)
arm, count, missing = {}, Counter(), []
for line in syms.read_text().splitlines():
    name, addr, t, data = line.split("\t")
    if t in "Tt" and data == "0" and 0x08000000 <= int(addr, 16) < 0x0A000000:
        count[name] += 1
        if name in decl:
            arm[int(addr, 16) & ~1] = decl[name]
        else:
            missing.append(name)
rows = sorted(arm.items())
c = '#include "meda-impl.h"\nstruct MedaFunc { uint32_t arm; void (*fn)(void); };\nconst struct MedaFunc meda_rom_funcs[] = {\n'
c += "".join(f"  {{0x{a:08X}u, (void (*)(void)){n}}},\n" for a, n in rows)
c += f"}};\nconst int meda_rom_func_count = {len(rows)};\n"
(out / "meda_funcs.c").write_text(c)
print(f"{len(rows)} functions reachable from the game's data; without a counterpart: {' '.join(missing)}")
