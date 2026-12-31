"""Makes es.map: how to rebuild the Spanish text and pictures of Meda2ReCore's kit from the player's own Spanish cartridge.

usage: es_map.py KIT_TEXT_ES.c ES.map SPANISH_ROM...

The kit's generated/game_text_es.c holds the script of the Spanish cartridges. It is not in this repository nor in the
APK: the module is built with those bytes at zero (post.py), and the host (host/spanish.cpp) puts them back at the start
from the ROM the player added. es.map says where each piece is, for each of the two ROMs; what is not in the ROM as it is
(the kit's own layout: line breaks, pointers, portrait codes) is in the map.

file: "MEDAES01", u32 size of the output, u32 its CRC-32, u32 number of ROMs, then for each: u32 CRC-32 of the ROM,
u32 bytes of operations. An operation: varint length * 4 + kind, then
  0 the bytes themselves   1 varint address: a copy of the ROM   2 zeros
  3 varint address, 8 bytes: a compressed picture of the ROM, its 16 colours changed for those of the 8 bytes' nibbles
"""
import re
import struct
import sys
import zlib
from pathlib import Path

DROP = 0x08500A40  # a picture the Spanish ROMs do not have: the game's own is shown


def kit(path):
    t = Path(path).read_text()

    def arr(n):
        m = re.search(n + r"\[\d+\] = \{(.*?)\};", t, re.S)
        return bytes(map(int, m[1].replace("\n", "").strip(",").split(",")))
    items = [(int(a, 16), int(o), int(n)) for a, o, n in re.findall(r"\{0x(\w+), (\d+), (\d+)\}", t.split("gPortGameArtList_es")[1])]
    return arr("gPortGameTextBlob_es"), arr("gPortGameArt_es"), items


def malias(d, o):
    n = d[o + 2] | d[o + 3] << 8 | d[o + 4] << 16
    s, out = o + 6, bytearray()
    if d[o:o + 2] != b"Le" or not 32 <= n <= 0x20000:
        return None
    try:
        while len(out) < n:
            c = d[s]
            s += 1
            for _ in range(4):
                if len(out) >= n:
                    break
                m, c = c & 3, c >> 2
                if m == 2:
                    out.append(d[s])
                    s += 1
                elif m == 3:
                    out += d[s:s + 3]
                    s += 3
                else:
                    if m == 0:
                        v = d[s] | d[s + 1] << 8
                        s, dist, cnt = s + 2, (v & 0xFFF) + 5, (v >> 12) + 3
                    else:
                        v = d[s]
                        s, dist, cnt = s + 1, (v & 3) + 1, (v >> 2) + 2
                    if dist > len(out):
                        return None
                    for _ in range(cnt):
                        out.append(out[-dist])
    except IndexError:
        return None
    return bytes(out[:n])


def lz77(d, o):
    n = d[o + 1] | d[o + 2] << 8 | d[o + 3] << 16
    s, out = o + 4, bytearray()
    if d[o] != 0x10 or not 32 <= n <= 0x20000 or n & 3:
        return None
    try:
        while len(out) < n:
            c = d[s]
            s += 1
            for b in range(8):
                if len(out) >= n:
                    break
                if c & 0x80 >> b:
                    v = d[s] << 8 | d[s + 1]
                    s, dist = s + 2, (v & 0xFFF) + 1
                    if dist > len(out):
                        return None
                    for _ in range((v >> 12) + 3):
                        out.append(out[-dist])
                else:
                    out.append(d[s])
                    s += 1
    except IndexError:
        return None
    return bytes(out[:n])


def varint(v):
    b = bytearray()
    while v > 127:
        b.append(v & 127 | 128)
        v >>= 7
    b.append(v)
    return bytes(b)


def remap(x, w):  # the 16 colours of x that make w, or None
    m = [None] * 16
    for p, q in zip(x, w):
        for k in (0, 4):
            i, j = p >> k & 15, q >> k & 15
            if m[i] is None:
                m[i] = j
            elif m[i] != j:
                return None
    m = [i if v is None else v for i, v in enumerate(m)]
    return bytes(m[2 * k] | m[2 * k + 1] << 4 for k in range(8))


def text_ops(blob, rom):
    idx = {}
    for i in range(len(rom) - 5):
        idx.setdefault(rom[i:i + 5], []).append(i)
    ops, i, lit, end = b"", 0, bytearray(), 0
    raw = bytearray()

    def flush():
        nonlocal ops
        if lit:
            ops += varint(len(lit) * 4) + lit
            raw.extend(lit)
            lit.clear()
    while i < len(blob):
        best = at = 0
        if not any(blob[i:i + 5]):
            n = 0
            while i + n < len(blob) and not blob[i + n]:
                n += 1
            flush()
            ops += varint(n * 4 + 2)
            i += n
            continue
        for r in idx.get(blob[i:i + 5], ()):
            j = 5
            while i + j < len(blob) and r + j < len(rom) and blob[i + j] == rom[r + j]:
                j += 1
            if j > best:
                best, at = j, r
        if best:
            flush()
            ops += varint(best * 4 + 1) + varint(at)
            i += best
        else:
            lit.append(blob[i])
            i += 1
    flush()
    return ops, raw


def main():
    blob, art, items = kit(sys.argv[1])
    want = bytearray(blob + art)
    sections = []
    for path in sys.argv[3:]:
        rom = Path(path).read_bytes()
        ops, raw = text_ops(blob, rom)
        streams = {}
        for i in range(0, len(rom) - 8):
            if (rom[i:i + 2] == b"Le" and rom[i + 5] == 0) or (rom[i] == 0x10 and not i & 3 and not rom[i + 4] & 0x80):
                x = malias(rom, i) or lz77(rom, i)
                if x:
                    streams.setdefault(len(x), []).append((i, x))
        at = 0
        for addr, o, n in items:
            assert o == at
            at += n
            if addr == DROP:
                want[len(blob) + o:len(blob) + o + n] = bytes(n)
                ops += varint(n * 4 + 2)
                continue
            w = art[o:o + n]
            i, m = next((i, m) for i, x in streams[n] if (m := remap(x, w)))
            ops += varint(n * 4 + 3) + varint(i) + m
        assert at == len(art)
        print(f"{Path(path).name}: {len(ops)} bytes of operations, {len(raw)} bytes not in the ROM")
        sections.append((zlib.crc32(rom), ops))
    out = b"MEDAES01" + struct.pack("<3I", len(want), zlib.crc32(want), len(sections))
    out += b"".join(struct.pack("<2I", c, len(o)) for c, o in sections) + b"".join(o for _, o in sections)
    Path(sys.argv[2]).write_bytes(out)


if __name__ == "__main__":
    main()
