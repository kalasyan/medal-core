"""Makes one.map: how to lay out a Spanish cartridge like the American one, so that the Spanish ROM is enough to play.

usage: one_map.py KIT ONE.map ROKUSHO_USA METABEE_USA ROKUSHO_SPAIN METABEE_SPAIN

Both cartridges hold the same game: most of the Spanish one is the American one moved. The map says where each piece is.
What only the American one has is its English text and the pictures with English words. Those are left at zero: the text is
the Spanish one (es.map), and for the pictures the Spanish cartridge's own go at the end of the image, with a list that the
module's hook for translated pictures reads. What the map holds itself are addresses that changed, never text or pictures.

file: "MEDAONE1", u32 number of ROMs, then for each: u32 CRC-32 of the ROM, u32 CRC-32 of the image made, u32 bytes packed,
u32 bytes unpacked + 1 << 31 if the kit's metabee_us.bps goes between the layout and medabots.bps; then the zlib streams. In each, u32 words:
  number of operations, of pictures, of tables, of fixes, of own words, of numbers, of texts
  operations: words * 4 + kind; 0 the next own words, 1 one more word, the address to copy from, 2 zeros
  numbers: byte of the image, the word there after medabots.bps: tile, place or sprite numbers, or the address of a text
  texts: byte of the image, byte in the Spanish ROM, bytes: short names that es.map does not have
  pictures: address in the image, size (+ 1 << 24 if the game's own format, not the BIOS's; + 1 << 25: a second one for the same address, to use without HD text), number of pieces (0: es.map has
  this one); only the header is put at the address, with the size; each piece: address of the compressed picture in the Spanish ROM
  (+ 1: not compressed; 0: zeros), first byte, bytes. + 2: a screen's map: its cells get other tile numbers by a table,
  which stands in place of the first byte
  tables: number of entries; each: the cell in the Spanish map + the one here << 16
  fixes: byte in the pictures + the cell << 32, as two words: cells that the table gets wrong
  the own words
"""
import bisect
import re
import struct
import sys
import zlib
from pathlib import Path

import numpy as np

from es_map import malias



def bps(src, p):
    """a BPS patch applied; the CRC of the source is not checked"""
    def num(i):
        v, s = 0, 1
        while True:
            x = p[i]
            i, v = i + 1, v + (x & 127) * s
            if x & 128:
                return v, i
            s <<= 7
            v += s
    i, out, so, to = 4, bytearray(), 0, 0
    for _ in range(3):
        meta, i = num(i)
    i += meta
    while i < len(p) - 12:
        v, i = num(i)
        kind, n = v & 3, (v >> 2) + 1
        if kind == 0:
            out += src[len(out):len(out) + n]
        elif kind == 1:
            out += p[i:i + n]
            i += n
        else:
            d, i = num(i)
            d = -(d >> 1) if d & 1 else d >> 1
            if kind == 2:
                so += d
                out += src[so:so + n]
                so += n
            else:
                to += d
                for _ in range(n):
                    out.append(out[to])
                    to += 1
    return bytes(out)


def lz77(d, o):
    n, s, out = d[o + 1] | d[o + 2] << 8 | d[o + 3] << 16, o + 4, bytearray()
    if d[o] != 0x10 or not 32 <= n <= 0x20000:
        return None
    try:
        while len(out) < n:
            c = d[s]
            s += 1
            for _ in range(8):
                if len(out) >= n:
                    break
                if c & 0x80:
                    v = d[s] << 8 | d[s + 1]
                    s, dist = s + 2, (v & 0xFFF) + 1
                    if dist > len(out):
                        return None
                    for _ in range((v >> 12) + 3):
                        out.append(out[-dist])
                else:
                    out.append(d[s])
                    s += 1
                c = c << 1 & 255
    except IndexError:
        return None
    return bytes(out[:n])


def pictures(d):
    out = {}
    for o in range(0, len(d) - 8, 4):
        p = malias(d, o) if d[o:o + 2] == b"Le" else lz77(d, o) if d[o] == 0x10 and not d[o + 3] else None
        if p and len(set(p)) > 2:
            out[o] = p
    return out


def layout(usa, es):
    """-> source word index in es for each word of usa; -1 a changed pointer, -2 missing"""
    U, S = np.frombuffer(usa, "<u4"), np.frombuffer(es, "<u4")
    isptr = lambda a: (a >= 0x08000000) & (a < 0x08800000)
    pu, ps = isptr(U), isptr(S)
    at = {}
    for i, (a, b) in enumerate(zip(S[:-1].tolist(), S[1:].tolist())):
        at.setdefault((a, b), []).append(i)
    src = np.full(len(U), -2, np.int64)

    def run(i, j, most=1 << 30):  # words alike from there; changed pointers pass
        n, got = min(len(U) - i, len(S) - j, most), 0
        while got < n:
            k = min(4096, n - got)
            a, b = slice(i + got, i + got + k), slice(j + got, j + got + k)
            bad = np.flatnonzero((U[a] != S[b]) & ~(pu[a] & ps[b]))
            if len(bad):
                return got + int(bad[0])
            got += k
        return got
    i, d = 0, 0
    while i < len(U):
        best, bj = 0, 0
        if 0 <= i + d < len(S):
            best, bj = run(i, i + d), i + d
        if best < 64 and i + 1 < len(U):
            for j in at.get((int(U[i]), int(U[i + 1])), ())[:300]:
                n = run(i, j)
                if n > best + 2:
                    best, bj = n, j
        if best >= 3 or (best and bj == i + d):
            k = np.arange(best)
            src[i:i + best] = np.where(U[i:i + best] == S[bj:bj + best], bj + k, -1)
            i, d = i + best, bj - i
        else:
            if pu[i]:
                src[i] = -1
            i += 1
    # a few words that differ with the same neighbours on both sides: the Spanish cartridge's own version of them
    gone = np.flatnonzero(src == -2).tolist()
    k = 0
    while k < len(gone):
        a = b = gone[k]
        while k + 1 < len(gone) and gone[k + 1] == b + 1:
            k, b = k + 1, b + 1
        k += 1
        x, y = a - 1, b + 1
        while x > a - 40 and src[x] == -1:
            x -= 1
        while y < min(b + 40, len(src) - 1) and src[y] == -1:
            y += 1
        if b - a < 64 and x >= 0 and y < len(src) and src[x] >= 0 and src[y] >= 0 and src[x] - x == src[y] - y:
            src[a:b + 1] = np.arange(a, b + 1) + src[x] - x
    return src


def pair(pu, pe):
    """[(American, Spanish)] of the pictures that differ; both cartridges have them in the same order"""
    vu, ve = set(pu.values()), set(pe.values())
    a, b = [o for o in sorted(pu) if pu[o] not in ve], [o for o in sorted(pe) if pe[o] not in vu]

    def score(p, q):
        cut = lambda d: [d[i:i + 32] for i in range(0, len(d), 32)]
        if len(p) == len(q):
            return 1 + 3 * sum(x == y for x, y in zip(cut(p), cut(q))) / len(cut(p))
        if min(len(p), len(q)) > 2100 and not (len(p) | len(q)) % 32 and .6 < len(p) / len(q) < 1.7:
            x, y = set(cut(p)), set(cut(q))
            return .2 + 4 * len(x & y) / min(len(x), len(y))
        return -9
    out = []
    while True:  # again with what is left: one section of the ROM has another place
        n, m = len(a), len(b)
        best, s = [[0] * (m + 1) for _ in range(n + 1)], {}
        for i in range(n):
            for j in range(m):
                s[i, j] = score(pu[a[i]], pe[b[j]])
                best[i + 1][j + 1] = max(best[i][j + 1], best[i + 1][j], best[i][j] + s[i, j])
        got, i, j = [], n, m
        while i and j:
            if best[i][j] == best[i - 1][j]:
                i -= 1
            elif best[i][j] == best[i][j - 1]:
                j -= 1
            else:
                i, j = i - 1, j - 1
                got.append((a[i], b[j]))
        if not got:
            return out, a
        out += got
        a, b = [o for o in a if o not in {x for x, _ in got}], [o for o in b if o not in {y for _, y in got}]


def header(d):
    """a screen's map: (bytes before the cells, number of tiles) or None"""
    h = struct.unpack("<8H", d[:16]) if len(d) >= 48 else ()
    if h and not (h[1] | h[3] | h[5] | h[6] | h[7]) and h[0] * h[2] * 2 + 16 == len(d):
        return 16, h[4]


def compose(d, es, pe, tiles, raw, near={}):
    """a picture from tiles of the Spanish cartridge, wherever they are; near: {tile: (picture, byte)} for the others"""
    src = []
    for i in range(0, len(d), 32):
        t = d[i:i + 32]
        src.append(tiles.get(t) or ((raw[t] | 1, 0) if t in raw else near.get(i // 32)))
    # words: between two neighbours that are so in the Spanish picture too, or up to the end of both
    i = 0
    while i < len(src):
        if src[i] is None:
            j = i
            while j < len(src) and src[j] is None:
                j += 1
            if i and not src[i - 1][0] & 1:
                at, o = src[i - 1]
                if (j < len(src) and src[j] == (at, o + 32 * (j - i + 1))) or (j == len(src) and len(pe[at]) == o + 32 * (j - i + 1)):
                    src[i:j] = [(at, o + 32 * (k + 1)) for k in range(j - i)]
            i = j
        i += 1
    def row(b):  # four bytes alike, anywhere
        at = es.find(b)
        while at > 0 and at & 3:
            at = es.find(b, at + 1)
        return max(at, 0)
    cut = []
    for k, v in enumerate(src):
        t = d[32 * k:32 * k + 32]
        rows = [raw.get(t[i:i + 4] * 8) or row(t[i:i + 4]) for i in range(0, 32, 4)] if v is None and all(len(set(t[i:i + 4])) == 1 for i in range(0, len(t), 4)) else []
        cut += [(a | 1, 0, 4) for a in rows] if rows and all(rows) else [(*(v or (0, 0)), len(t))]
    out, lost = [], src.count(None)
    for at, o, n in cut:
        if at & 1:
            at, o = at, 0
        q = out[-1] if out else None
        if q and ((not at and not q[0]) or (at and not at & 1 and q[0] == at and q[1] + q[2] == o) or (at & 1 and q[0] & 1 and q[0] + q[1] + q[2] == at)):
            q[2] += n
        else:
            out.append([at, o, n])
    return out, lost


# The screens' words: the port puts its own, for the HD text and for the game's, over the American screen: in those places
# the American cells are kept. screen of ui_text_es.c, and the map block of each layer
SCREENS = {"gMedalsList": (0,), "gMedalAbility": (2,), "gMedalMedaforce": (3, 32), "gMedalRotation": (4,), "gMedalSkill": (5,), "gMedawatch": (6,),
           "gMedabots": (7,), "gMedabotBuild": (8,), "gMedapartsList": (9,), "gMedapartDetail": (10,), "gStatusScreen": (11,), "gSaveScreen": (14,),
           "gItemMenu": (15,), "gShopMenu": (16, 17), "gTitleMenu": (18,), "gPrebattle": (22,), "gNameEntry": (23,), "gLinkMenu": (24,), "gPartTrade": (25,),
           "gMedalTrade": (26,), "gMedalRename": (27,), "gRace": (28,), "gTownMap": (29,), "gTestMode": (30,), "gSaveLost": (31,)}
BLOCKS = {0: (5, 24, 25, 26), 6: (5, 24, 25, 26), 14: (5, 30, 29, 28), 18: (31, 30, 29, 28), 23: (5, 31, 30, 29), 27: (5, 31, 30, 29), 28: (13, 29, 30, 31),
          31: (31, 30, 29, 28)}
FIXED = ("gMedal", "gMedapart", "gMedabot", "gStatus", "gPrebattle", "gMedawatch", "gBombGame", "gPrizeGame", "gRace")  # what is loaded after the tiles has an address of its own


def painted(kit):
    """{screen: (tiles the HD words write, tiles of the others, cells of the HD words, cells of the others)}, as addresses"""
    t = (kit / "generated/ui_text_es.c").read_text()

    def addresses(n, k):
        m = re.search(rf"{n}{k}\[\] = \{{(.*?)\n\}};", t, re.S)
        return {int(x, 16) for x in re.findall(r"\{0x(0600\w+), ", m[1])} if m else set()
    return {k: [addresses(n, k) for n in ("sTiles", "sGbaTiles", "sCells", "sGbaCells")] for v in SCREENS.values() for k in v}


def pixels(d, cell):
    t = d[(cell & 0x3FF) * 32:(cell & 0x3FF) * 32 + 32]
    rows = [[t[y * 4 + (x >> 1)] >> (x & 1) * 4 & 15 for x in range(8)] for y in range(8)] if len(t) == 32 else [[0] * 8] * 8
    if cell & 0x400:
        rows = [r[::-1] for r in rows]
    if cell & 0x800:
        rows = rows[::-1]
    return (tuple(map(tuple, rows)), cell >> 12) if any(map(any, rows)) else None


def flipped(t, cell):
    rows = [t[i:i + 4] for i in range(0, 32, 4)]
    if cell & 0x400:
        rows = [bytes(x >> 4 | (x & 15) << 4 for x in r[::-1]) for r in rows]
    return b"".join(rows[::-1] if cell & 0x800 else rows)


def apart(p, q):
    """how many dots differ"""
    return sum(((x ^ y) & 15 != 0) + ((x ^ y) >> 4 != 0) for x, y in zip(p, q))


def screen(name, us, es, maps, have, paint, room=0):
    """The tiles of a screen in American order and its maps with those numbers. us, es: tiles; maps: [(name, American cells,
    Spanish cells)]; have: what the Spanish cartridge has somewhere. Gives the tiles and the cells of each map"""
    stem = next((n for n in sorted(SCREENS, key=len, reverse=True) if name.startswith(n)), None)
    ids = () if name == "gShopMenuBgTiles2" else SCREENS.get(stem, ())
    first = 0x0600C000 if stem == "gRace" else 0x06004000
    count, tile = len(us) // 32, lambda d, n: d[n * 32:n * 32 + 32]
    if name == "gShopMenuBgTiles2":
        ids, first = (17,), 0x06007F00
    hd, gba = ({(a - first) // 32 for k in ids for a in paint[k][i] if 0 <= a - first < len(us)} for i in (0, 1))
    both, exact = hd | gba, {u for u in range(count) if tile(us, u) in have}
    out, todo, used, like, plain, art, bare = [], [], set(), {}, set(), set(), set()
    for n, a, b in maps:
        m = re.search(r"Bg(\d)Tilemap|PanelTilemap(\d)", n)
        layer = int(m[1] or m[2]) if m else 0
        block = (27, 26)[layer - 1] if "Panel" in n else BLOCKS.get(ids[0] if ids else -1, BLOCKS[14] if stem and not stem.startswith(FIXED) else BLOCKS[0])[layer]
        cells = {(c - 0x06000000 - block * 0x800) // 2 for k in ids for i in (2, 3) for c in paint[k][i]}
        other = [pixels(us, u) != pixels(es, v) for u, v in zip(a, b)]
        # words: cells that differ, next to each other (one apart at most)
        seen, r = set(), list(a)
        for q, (u, v) in enumerate(zip(a, b)):
            d = flipped(tile(es, v & 0x3FF), u ^ v)
            like.setdefault(u & 0x3FF, d if d in have else tile(es, v & 0x3FF))
            if n == "gShopMenuBg1Tilemap" and q % 32 > 11 and u & 0x3FF not in exact:
                art.add(u & 0x3FF)  # the American panel has a drawing there, the Spanish one has not: the panel's colour
                if q % 32 < 18 and 2 < q // 32 < 11:
                    bare.add(u & 0x3FF)
        for i in range(len(a)):
            if not other[i] or i in seen:
                continue
            group, at = [i], 0
            seen.add(i)
            while at < len(group):
                j = group[at]
                at += 1
                for y in (-1, 0, 1):
                    for x in (-2, -1, 0, 1, 2):
                        q = j + 32 * y + x
                        if 0 <= q < len(a) and abs(q % 32 - j % 32) < 3 and other[q] and q not in seen:
                            seen.add(q)
                            group.append(q)
            if any(q in cells or a[q] & 0x3FF in both for q in group):
                # around the port's words the American background; what the Spanish cartridge lacks is as the Spanish has it
                todo += [(len(out), q, b[q]) for q in group if not (q in cells or a[q] & 0x3FF in both or a[q] & 0x3FF in exact)]
                plain.update(a[q] & 0x3FF for q in group)
            else:
                todo += [(len(out), q, b[q]) for q in group]
        for i in range(len(a)):
            if not other[i] and a[i] & 0x3FF not in exact:  # the same dots, drawn mirrored perhaps
                todo.append((len(out), i, b[i]))
        out.append(r)
    for k, q, v in todo:
        out[k][q] = None
    used = {c & 0x3FF for r in out for c in r if c is not None}
    where, uses = {}, {}
    for _, _, b in maps:
        for v in b:
            uses[tile(es, v & 0x3FF)] = uses.get(tile(es, v & 0x3FF), 0) + 1
    for u in sorted(exact - both):
        where.setdefault(tile(us, u), u)
    art_here = {d for d in where if uses.get(d, 0) > 1}
    free = [u for u in range(count) if u not in exact | both | used]
    grown, extra = bytearray(us), 0
    limit = room or (len(es) // 32 if name.startswith(FIXED) and not name.startswith(("gMedalTrade", "gMedalRename")) else count)
    lost = 0
    def near_to(d):  # the most similar tile there is
        return min(where, key=lambda w: apart(w, d))
    for k, q, v in todo:
        d = tile(es, v & 0x3FF)
        if d not in where:
            if len(grown) // 32 < limit:
                where[d] = len(grown) // 32
                grown += d
            elif free:
                where[d] = free.pop(0)
                grown[where[d] * 32:where[d] * 32 + 32] = d
            else:
                lost += 1
                where[d] = where[near_to(d)]
        out[k][q] = v & 0xFC00 | where[d]
    taken, black = set(where.values()), 0
    for u in range(count):
        if u not in exact and u not in taken:
            d = like.get(u, bytes(32))
            if u in bare:
                dots = b"".join(bytes(y for x in tile(us, w) for y in (x & 15, x >> 4)) for w in bare)
                d = bytes([max(set(dots), key=dots.count) * 17]) * 32
            if u in plain and u not in hd | art | bare and d not in art_here:
                # art is in both, and more than once; else behind the port's words: the most similar such tile, or
                # one of one colour, the one the American has most
                was = tile(us, u)
                d = bytes(x & 15 | (x & 15) << 4 for x in was) + bytes(x >> 4 | x & 240 for x in was)
                d = bytes([max(set(d), key=d.count)]) * 32
                d = min((d if d in have else bytes(32), *art_here), key=lambda w: apart(w, was))
                if all(len(set(was[i:i + 4])) == 1 and not was[i] % 17 for i in range(0, 32, 4)):
                    d = was  # only level lines: made line by line
            black += u in used and u not in like and u not in hd & gba
            grown[u * 32:u * 32 + 32] = d
    print(f"  {name}: {count} tiles, {len(grown) // 32 - count} more; cells {len(todo)}, no place {lost}; not known {black}")
    return bytes(grown), out


# word pictures whose twin the pairing does not see, or that go whole with their own map; name: address in Rokusho (Spain); the other
# cartridge has the same pictures elsewhere
WHOLE = {"gTradeChoiceWindowTiles": 0x5B5CC8, "gTradeChoiceWindowTilemap": 0x5B63C0}
CHOICE = "gChoiceMenuLabelTiles", 0x5B5310  # Yes / No: eight tiles, here nine, with an empty one after the fourth
VEHICLES = "gVehicleMenuNamesTilemap", 0x789C78  # its words go by their place in the window, 14 cells a row
LABELS = "gMedapartTypeLabelTiles", 0x5BB0FC  # four of 12 x 2 tiles, here of 10 x 2: without the first and last column, empty
TWICE = {"gMedalsListBgTiles": (0,), "gPrebattleBgTiles": (22,), "gShopMenuBgTiles2": (17,)}  # the port has no words of its own here without HD text; room for 250 tiles, but not in the shop
MENU = 0x789ED4, {0x1C8 + i: 0x65 + i for i in range(12)}  # the words among the sprites of the menus


def own_list(kit):
    from es_map import DROP
    t = (kit / "generated/game_text_es.c").read_text().split("gPortGameArtList_es")[1]
    return {int(a, 16) for a in re.findall(r"\{0x(\w+), \d+, \d+\}", t)} - {DROP}


def numbers(image, made, at):
    """[(offset, word)]: numbers the image needs as the American game has them, because the code or the pictures put in
    American order count on them: which tile and place each part of a sprite has, which sprite a step of an animation shows"""
    word = lambda a: struct.unpack_from("<I", image, a)[0]
    want = {}

    def same(a, n):
        for i in range(a & ~3, a + n, 4):
            want[i] = word(i)
    for table, k, n, used in (("gSpriteFrameSets", 4, 7, range(7)), ("gSpriteFrameSets", 10, 27, range(27)),
                              ("gMenuSpriteFrameSets", 0, 43, (5, 6, 7, 8, *range(0x1A, 43))), ("gMenuSpriteFrameSets", 2, 15, (14,))):
        frames = word(at[table] + 4 * k) - 0x08000000
        for i in range(n):  # a frame: how many parts, 8 bytes each. Not used: no parts, as in the Spanish cartridge
            f = word(frames + 4 * i) - 0x08000000
            if i in used:
                same(f, 4 + 8 * word(f))
            else:
                want[f] = 0
    same(at["gMenuMessages"] + 0x190, 0x970)  # steps of animations
    same(at["gRaceStatusBarPalettes2"] + 0x64, 8), same(at["gRaceStatusBarPalettes2"] + 0xD0, 4)  # tiles of the race's bar
    same(at["gFieldEffectModels"] + 0x1C94, 4)
    for m in "gMapScripts", "gMapScriptsKuwagata", "gMapScriptsKabuto":
        same(at[m] + 0x53DC, 4)
    same(at["gChoiceMenuLabelTilemap"], 44)  # Yes / No: the port draws its own over the American places
    same(at[VEHICLES[0]], 224)
    same(at["gSaveMagic"] + 12, 4)  # the saves say which of the two versions they are from: Rokusho, as always here
    return [(a, v) for a, v in sorted(want.items()) if struct.unpack_from("<I", made, a)[0] != v]


# texts that the kit leaves in English: where the American is, and [(byte, bytes)] of Rokusho (Spain). The first ones stand
# alone and are found by their pointers; the game copies NEW_GAME, 83 bytes at most, from a fixed place
WORDS = {0x3C30F9: 0x3C0F67, 0x3C324E: 0x3C10D6, 0x3C8B29: 0x3C6CA0, 0x4FC924: 0x4878AB}  # Laser, Confusion, Guardian, Hamster
BATTLE = "gBattleMenuTexts", 0x3C740C  # Damaged and the five after it, in the same order
NEW_GAME = 0xB435D, ((0xB03CD, 63), (0xB0417, 9), (0x43720A, 8), (0xB043A, 2))


def texts(image, made, es, spain, at):
    """-> [(byte of the image, byte of es, bytes)] and the pointers to them, [(byte, address)]"""
    end = lambda d, a: next(i for i in range(a, a + 700) if d[i] >= 0xFE) + 1
    out, want = {}, {}
    order = sorted(at.values())
    skip = [(at[n], order[bisect.bisect_right(order, at[n])]) for n in ("gTextTable", "gMedapartNames_vanilla")]
    words = np.frombuffer(image[:len(image) & ~3], "<u4")
    slots = np.flatnonzero((words >= 0x083B0000) & (words < 0x084FF000)).tolist()
    slots = [4 * i for i in slots if i >= 0x24000 and not any(a <= 4 * i < b for a, b in skip)]
    for i in slots:  # the same in both languages
        v = int(words[i // 4]) - 0x08000000
        e = next((k + 1 + (image[k] == 0xFF) for k in range(v, min(v + 200, len(image))) if image[k] >= 0xFE), 0)
        if v not in out and e > v and made[v:e] != image[v:e] and (p := es.find(image[v:e])) >= 0:
            out[v] = (p, e - v)
    # a place for the others: where the English text was
    a, b = max(((m.start(), m.end()) for m in re.finditer(rb"\0{256,}", bytes(made[at["gTextTable"] - 0x60000:at["gTextTable"]]))), key=lambda m: m[1] - m[0])
    free = at["gTextTable"] - 0x60000 + a + 64

    def put(p, slots):
        nonlocal free
        n = end(spain, p) - p
        out[free] = (es.index(spain[p:p + n]), n)
        for i in slots:
            want[i] = 0x08000000 + free
        free += n
        return p + n
    for v, p in WORDS.items():
        mine = [i for i in slots if words[i // 4] == 0x08000000 + v]
        assert mine, hex(v)
        put(p, mine)
    p = BATTLE[1]
    for k in range(6):
        p = put(p, [at[BATTLE[0]] + 4 * k])
    to = NEW_GAME[0]
    for p, n in NEW_GAME[1]:
        out[to] = (es.index(spain[p:p + n]), n)
        to += n
    assert to <= NEW_GAME[0] + 83
    return sorted((v, p, n) for v, (p, n) in out.items()), sorted(want.items())


def one(kit, usa, es, pu, main, image, base, first, rokusho, spain):
    """base: the American cartridge of the same version as es; first: the patch from it to usa, or None"""
    pe = pictures(es)
    twin = {d: a for a, d in sorted(pe.items(), reverse=True)}
    whole, menu = {n: twin[rokusho[a]] for n, a in WHOLE.items()}, twin[rokusho[MENU[0]]]
    src = layout(base, es)
    U = np.frombuffer(base, "<u4")
    # operations
    kind = np.where(src >= 0, 1, np.where(src == -1, 0, 2))
    cut = np.flatnonzero((kind[1:] != kind[:-1]) | ((kind[1:] == 1) & (src[1:] != src[:-1] + 1))) + 1
    cut = [0, *cut.tolist(), len(U)]
    ops, own = [], U[src == -1].tobytes()
    for a, b in zip(cut, cut[1:]):
        ops.append((b - a) * 4 + int(kind[a]))
        if kind[a] == 1:
            ops.append(int(src[a]) * 4)
    flat = np.where(src >= 0, np.frombuffer(es, "<u4")[np.maximum(src, 0)], np.where(src == -1, U, 0)).astype("<u4").tobytes()
    made = bytearray(bps(bps(flat, first) if first else flat, main))
    names = {int(c[1], 16): c[0] for c in (l.split("\t") for l in (kit / "arm_syms.tsv").read_text().splitlines()) if c[0][0] != "."}
    at = {n: a - 0x08000000 for a, n in names.items()}
    nums = numbers(image, made, at)
    where = at
    words, slots = texts(image, made, es, spain, at)
    nums += slots
    for a, p, n in words:
        made[a:a + n] = es[p:p + n]
    for a, v in nums:
        struct.pack_into("<I", made, a, v)
    # pictures
    pairs, lone = pair(pu, pe)
    pairs, mine = dict(pairs), own_list(kit)
    tiles, raw = {}, {}
    for y in sorted(pe):
        for i in range(0, len(pe[y]) - 31, 32):
            tiles.setdefault(pe[y][i:i + 32], (y, i))
    for i in range(0, len(es) - 31, 4):
        raw.setdefault(es[i:i + 32], i)
    at_image = {}
    for x in sorted(set(pairs) | set(lone)):
        stream, at = usa[x:x + 24], -1
        while (at := image.find(stream, at + 1)) >= 0:
            if not at & 3 and (malias(image, at) or lz77(image, at)) == pu[x]:
                if names.get(0x08000000 + at) != "gChoiceMenuLabelTilemap":  # the American one, among the numbers
                    at_image[0x08000000 + at] = x
    # a screen: tiles and the maps made of them. The game's code and the port's labels know the American tile numbers,
    # so the tiles are put in that order and the maps renumbered
    sets, maps = {}, {}
    for a, x in at_image.items():
        n = names.get(a, "")
        if n.startswith("sAreaGfx"):
            continue  # places: nothing knows their numbers, tiles and map are taken as they are
        if "ilemap" in n:
            h = header(pu[x])
            k = h[1] if h else 212 if n.startswith("gRace") else 262 if n.startswith("gBombGame") else 0
            if x in pairs and k and len(pu[x]) == len(pe[pairs[x]]) and len(pu[x]) > 300:
                maps.setdefault(k, []).append((a, x, h[0] if h else 0))
        elif "BgTiles" in n and x in pairs:
            sets.setdefault(len(pu[x]) // 32, []).append((a, x))
    pics, said, tables, fixes, done = [], [], [], [], {}
    paint, have, redone = painted(kit), set(tiles) | set(raw), {}
    cells = lambda d, o: struct.unpack_from(f"<{(len(d) - o) // 2}H", d, o)
    for k, group in maps.items():
        assert len(sets.get(k, [])) == 1, (k, [names[a] for a, _, _ in group])
        ta, tx = sets[k][0]
        both = []
        for none in ((), TWICE[names[ta]]) if names[ta] in TWICE else ((),):
            cover = {i: [set()] * 4 if i in none else v for i, v in paint.items()}
            views = [(names[a], cells(pu[x], o), list(cells(pe[pairs[x]], o))) for a, x, o in group]
            for n, _, b in views:
                if none and n == "gShopMenuPanelTilemap2":  # no room for more tiles: without its title
                    for y in range(3):
                        b[32 * y + 2:32 * y + 21] = [b[32 * y + 25]] * 19
            both.append(screen(names[ta], pu[tx], pe[pairs[tx]], views, have, cover, 0 if names[ta] == "gShopMenuBgTiles2" else none and 250))
        for second, (made_tiles, new) in enumerate(both):
            seen = {}
            for (a, x, o), r in zip(group, new):
                redone[a, second] = pu[x][:o] + struct.pack(f"<{len(r)}H", *r)
                for u, v in zip(r, cells(pe[pairs[x]], o)):
                    c = seen.setdefault(v, {})
                    c[u] = c.get(u, 0) + 1
            table = {v: max(c, key=c.get) for v, c in seen.items()}
            for a, x, o in group:
                done[a, second] = ("map", len(tables), table, o)
            redone[ta, second] = made_tiles
            tables.append(table)
    # the vehicles' names: each tile as the Spanish window has it at the same place
    a, p = where[VEHICLES[0]], es.index(spain[VEHICLES[1]:VEHICLES[1] + 32])
    a = next(q for q in at_image if names.get(q) == "gVehicleMenuNameTiles"), struct.unpack_from("<112H", image, a), struct.unpack_from("<112H", es, p)
    names_es, d = pe[twin[rokusho[VEHICLES[1] - 0x370]]], bytearray(pu[at_image[a[0]]])
    for u, v in zip(a[1], a[2]):
        if u & 0x3FF and not (u ^ v) & 0xC00:
            d[(u & 0x3FF) * 32:(u & 0x3FF) * 32 + 32] = names_es[(v & 0x3FF) * 32:(v & 0x3FF) * 32 + 32]
    redone[a[0], 0] = bytes(d)
    d, a = pe[twin[rokusho[LABELS[1]]]], next(q for q in at_image if names.get(q) == LABELS[0])
    redone[a, 0] = b"".join(d[(12 * k + 1) * 32:(12 * k + 11) * 32] for k in range(8))
    d, a = pe[twin[rokusho[CHOICE[1]]]], next(q for q in at_image if names.get(q) == CHOICE[0])
    redone[a, 0] = d[:4 * 32] + d[:32] + d[4 * 32:]
    size = 0
    for a, x, second in sorted([(a, x, 0) for a, x in at_image.items()] + [(a, at_image[a], 1) for a, second in redone if second]):
        d, how = redone.get((a, second), pu[x]), done.get((a, second))
        if a in mine:
            pics.append((a, len(d), [], x, 0))
            continue
        if how and how[0] == "map":
            y, o = pairs[x], how[3]
            parts = [[y | 2, how[1], len(d)]]
            for i in range(0, len(d), 2):
                u, v = struct.unpack_from("<H", d, i)[0], struct.unpack_from("<H", pe[y], i)[0]
                if u != how[2].get(v, v):
                    fixes.append((size + i, u))
        elif names.get(a) in whole:
            y = whole[names[a]]
            parts = [[y, 0, len(pe[y])]]
        elif (a, second) not in redone and x in pairs and (len(d) == len(pe[pairs[x]]) or names.get(a, "").startswith("sAreaGfx")):
            parts = [[pairs[x], 0, len(pe[pairs[x]])]]
        else:
            parts, lost = compose(d, es, pe, tiles, raw, {t: (menu, 32 * v) for t, v in MENU[1].items()} if names.get(a) == "gMenuObjTilesLz" else {})
            said.append(f"{names.get(a, hex(a))}: {lost}/{len(d) // 32}")
        pics.append((a, sum(p[2] for p in parts), parts, x, second))
        size += pics[-1][1] + 3 & ~3
    data = bytearray()
    for a, n, parts, x, second in pics:
        kind = usa[x] == 0x4C
        if not second:
            made[a - 0x08000000:a - 0x08000000 + 4 + 2 * kind] = b"Le" * kind + b"\x10" * (not kind) + struct.pack("<I", n)[:3 + kind]
        for at, o, k in parts:
            if at & 2:
                e = bytearray(pe[at & ~2])
                for i in range(0, k, 2):
                    v = struct.unpack_from("<H", e, i)[0]
                    struct.pack_into("<H", e, i, tables[o].get(v, v))
                data += e
            else:
                data += bytes(k) if not at else es[(at & ~1) + o:(at & ~1) + o + k] if at & 1 else pe[at][o:o + k]
        data += bytes(-len(data) & 3)
    for i, u in fixes:
        struct.pack_into("<H", data, i, u)
    print(f"{(src >= 0).sum() * 4} bytes copied, {len(own)} own, {len(nums)} numbers, {len(words)} texts, {(src == -2).sum() * 4} zeros; {len(pics)} pictures, {len(data)} bytes; {sum(map(len, tables))} tile numbers, {len(fixes)} fixes; composed, tiles lost: {'; '.join(said)}")
    body = [len(cut) - 1, len(pics), len(tables), len(fixes), len(own) // 4, len(nums), len(words), *ops, *(v for n in nums + words for v in n)]
    for a, size, parts, x, second in pics:
        body += [a, size | (usa[x] == 0x4C) << 24 | second << 25, len(parts), *(v for p in parts for v in p)]
    for t in tables:
        body += [len(t), *(v | u << 16 for v, u in sorted(t.items()))]
    body += [v for f in fixes for v in f]
    body = struct.pack(f"<{len(body)}I", *body) + own
    made += bytes(-len(made) & 3)
    full = bytes(made) + bytes(data)  # the list is put behind by the host, together with the one of es.map
    return zlib.crc32(full), body, full


def main():
    kit, out, usa = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]).read_bytes()
    main = (kit / "patches/medabots.bps").read_bytes()
    image, pu = bps(usa, main), pictures(usa)
    assert zlib.crc32(image) == struct.unpack("<I", main[-8:-4])[0], "not Rokusho (USA)"
    mbee, first = Path(sys.argv[4]).read_bytes(), (kit / "patches/metabee_us.bps").read_bytes()
    assert bps(mbee, first) == usa, "not Metabee (USA)"
    head, packed, spain = [], [], Path(sys.argv[5]).read_bytes()
    rokusho = pictures(spain)
    for f, base, patch in (sys.argv[5], usa, None), (sys.argv[6], mbee, first):
        es = Path(f).read_bytes()
        crc, body, full = one(kit, usa, es, pu, main, image, base, patch, rokusho, spain)
        z = zlib.compress(body, 9)
        head += [zlib.crc32(es), crc, len(z), len(body) | bool(patch) << 31]
        packed.append(z)
        if "/build/" in str(out.resolve()):
            out.with_suffix(f".{len(packed)}.bin").write_bytes(full)
    out.write_bytes(b"MEDAONE1" + struct.pack(f"<{len(head) + 1}I", len(packed), *head) + b"".join(packed))
    print(out, out.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
