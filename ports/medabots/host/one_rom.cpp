// The Spanish cartridge alone: lays it out like the American one, which is the one the game was made from, and hands the
// module the finished image (one_map.py says how the map describes it). The module is the same one: it checks the image
// with the CRC of its patch file, so it gets that file with the CRC of this image.
#include "meda_host.h"
#include "meda_es.h"
#include "meda_build.h"
#include <stdio.h>
#include <sys/stat.h>
#include <zlib.h>

static const u32 IMAGE = 0x08000000, RODATA = 0x10000000;
std::string gMedaRom, gMedaPatch;
typedef std::vector<u8> Bytes;

static u32 word(const Bytes &d, size_t at) {
    u32 v = 0;
    if (at + 4 <= d.size())
        memcpy(&v, &d[at], 4);
    return v;
}
static u32 crc_of(const Bytes &d, size_t n) { return (u32)crc32(0, d.data(), (u32)n); }

static bool bps(const Bytes &src, const Bytes &p, Bytes &out) {
    size_t i = 4, so = 0, to = 0, end = p.size() - 12;
    auto num = [&] {
        u64 v = 0, s = 1;
        while (i < end) {
            u8 x = p[i++];
            v += (x & 127) * s;
            if (x & 128)
                break;
            s <<= 7, v += s;
        }
        return v;
    };
    num();
    size_t size = num();
    i += num();
    if (size > 32 << 20)
        return false;
    out.reserve(size);
    while (i < end) {
        u64 v = num(), n = (v >> 2) + 1;
        size_t at = out.size();
        if (n > size - at)
            return false;
        if ((v & 3) == 0) {
            if (at + n > src.size())
                return false;
            out.insert(out.end(), src.begin() + at, src.begin() + at + n);
        } else if ((v & 3) == 1) {
            if (i + n > end)
                return false;
            out.insert(out.end(), p.begin() + i, p.begin() + i + n), i += n;
        } else {
            u64 d = num();
            size_t &from = (v & 3) == 2 ? so : to;
            from += d & 1 ? -(size_t)(d >> 1) : (size_t)(d >> 1);
            if ((v & 3) == 2) {
                if (so > src.size() || n > src.size() - so)
                    return false;
                out.insert(out.end(), src.begin() + so, src.begin() + so + n);
            } else
                for (u64 k = 0; k < n; k++) {
                    if (to + k >= out.size())
                        return false;
                    out.push_back(out[to + k]);
                }
            from += n;
        }
    }
    return out.size() == size;
}

// null: done. `list`: address in the image, place, size of each picture; `plain`: the same for the game without HD text
static const char *lay_out(const Bytes &rom, const Bytes &map, const Bytes &patch, const Bytes &metabee, Bytes &out, std::vector<u32> &list, std::vector<u32> &plain) {
    if (map.size() < 12 || memcmp(map.data(), "MEDAONE1", 8))
        return "no map";
    u32 crc = crc_of(rom, rom.size()), roms = word(map, 8), want = 0;
    size_t at = 12 + 16ull * roms;
    Bytes m;
    bool other = false; // Metabee: first made the other version
    for (u32 k = 0; k < roms && k < 16; k++) {
        u32 packed = word(map, 12 + 16 * k + 8), full = word(map, 12 + 16 * k + 12) & 0x7FFFFFFF;
        if (word(map, 12 + 16 * k) == crc) {
            want = word(map, 12 + 16 * k + 4), other = word(map, 12 + 16 * k + 12) >> 31;
            uLongf n = full;
            if (at + packed > map.size() || full > 16 << 20)
                return "damaged map";
            m.resize(full);
            if (uncompress(m.data(), &n, &map[at], packed) != Z_OK || n != full)
                return "damaged map";
            break;
        }
        at += packed;
    }
    if (m.empty())
        return "another ROM";
    u32 ops = word(m, 0), pics = word(m, 4), tables = word(m, 8), fixes = word(m, 12), own = word(m, 16), nums = word(m, 20), texts = word(m, 24);
    size_t i = 28, mine = m.size() - 4ull * own;
    if (4ull * own > m.size())
        return "damaged map";
    Bytes flat;
    flat.reserve(rom.size());
    for (u32 k = 0; k < ops; k++) {
        u32 v = word(m, i), n = v & ~3u;
        i += 4;
        if (n > rom.size() - flat.size())
            return "damaged map";
        if ((v & 3) == 2)
            flat.resize(flat.size() + n);
        else {
            const Bytes &from = v & 3 ? rom : m;
            size_t p = v & 3 ? word(m, i) : mine;
            v & 3 ? i += 4 : mine += n;
            if (p > from.size() || n > from.size() - p)
                return "damaged map";
            flat.insert(flat.end(), from.begin() + p, from.begin() + p + n);
        }
    }
    if (other) {
        Bytes t;
        if (metabee.size() < 20 || !bps(flat, metabee, t))
            return "damaged patch";
        flat.swap(t);
    }
    if (patch.size() < 20 || !bps(flat, patch, out))
        return "damaged patch";
    out.resize((out.size() + 3) & ~3ull);
    for (u32 k = 0; k < nums; k++, i += 8) {
        size_t a = word(m, i);
        if (i + 8 > m.size() || a + 4 > out.size())
            return "damaged map";
        memcpy(&out[a], &m[i + 4], 4);
    }
    for (u32 k = 0; k < texts; k++, i += 12) {
        size_t a = word(m, i), p = word(m, i + 4), n = word(m, i + 8);
        if (i + 12 > m.size() || n > 1024 || a + n > out.size() || p + n > rom.size())
            return "damaged map";
        memcpy(&out[a], &rom[p], n);
    }
    Bytes pic;
    u32 have = 0;
    const size_t first = out.size();
    struct Map { u32 at, size, table; };
    std::vector<Map> maps;
    for (u32 k = 0; k < pics; k++) {
        u32 a = word(m, i), size = word(m, i + 4), parts = word(m, i + 8);
        const bool le = size >> 24 & 1, second = size >> 25;
        const u8 head[6] = {u8(le ? 'L' : 0x10), u8(le ? 'e' : size), u8(le ? size : size >> 8), u8(le ? size >> 8 : size >> 16), u8(size >> 16), 0};
        size &= 0xFFFFFF;
        if (a < IMAGE || a - IMAGE + 6 > first)
            return "damaged map";
        if (!second)
            memcpy(&out[a - IMAGE], head, le ? 6 : 4);
        if (second) { // of a picture that is in the list: the one without HD text
            for (size_t j = 0; j < plain.size(); j += 3)
                if (plain[j] == a)
                    plain[j + 1] = IMAGE + (u32)out.size(), plain[j + 2] = size;
        } else if (parts) {
            list.insert(list.end(), {a, IMAGE + (u32)out.size(), size});
            plain.insert(plain.end(), {a, IMAGE + (u32)out.size(), size});
        }
        for (i += 12; parts--; i += 12) {
            u32 p = word(m, i), o = word(m, i + 4), n = word(m, i + 8);
            if (n > 1 << 20 || o > 1 << 20 || out.size() > 32 << 20)
                return "damaged map";
            if (!p)
                out.resize(out.size() + n);
            else if (p & 1) {
                if ((p & ~1u) + (size_t)o + n > rom.size())
                    return "damaged map";
                out.insert(out.end(), rom.begin() + (p & ~1u) + o, rom.begin() + (p & ~1u) + o + n);
            } else {
                if (p & 2)
                    maps.push_back({(u32)out.size(), n, o}), p &= ~2u, o = 0;
                if (p != have || pic.size() < o + n) {
                    pic.clear(), have = p;
                    if (!meda_picture(rom, p, meda_picture_size(rom, p), pic))
                        return "damaged picture";
                }
                if (pic.size() < o + n)
                    return "damaged map";
                out.insert(out.end(), pic.begin() + o, pic.begin() + o + n);
            }
        }
        out.resize((out.size() + 3) & ~3ull);
    }
    for (u32 k = 0; k < tables; k++) { // a screen's map: other tile numbers
        std::vector<int> to(65536, -1);
        u32 n = word(m, i);
        for (i += 4; n-- && i < m.size(); i += 4)
            to[word(m, i) & 65535] = word(m, i) >> 16;
        for (auto &e : maps)
            if (e.table == k)
                for (u32 b = e.at; b + 2 <= e.at + e.size; b += 2)
                    if (int v = to[out[b] | out[b + 1] << 8]; v >= 0)
                        out[b] = (u8)v, out[b + 1] = (u8)(v >> 8);
    }
    for (u32 k = 0; k < fixes; k++, i += 8) {
        size_t b = first + word(m, i);
        if (b + 2 > out.size())
            return "damaged map";
        out[b] = m[i + 4], out[b + 1] = m[i + 5];
    }
    return crc_of(out, out.size()) == want ? nullptr : "wrong result";
}

static bool write_file(const std::string &path, const Bytes &d) {
    FILE *f = fopen((path + ".new").c_str(), "wb");
    bool ok = f && fwrite(d.data(), 1, d.size(), f) == d.size();
    ok = f && !fclose(f) && ok;
    return ok && !rename((path + ".new").c_str(), path.c_str());
}

// the picture list of the module's Spanish: kit's own (art: in `data`), then these
static bool point_to(Bytes &data, const std::vector<u32> &list, Bytes *image, u32 at) {
    const u32 art = RODATA + ES_ART, count = RODATA + ES_ART_COUNT;
    for (size_t k = 0; k + 12 <= data.size(); k += 4)
        if (word(data, k) == art && word(data, k + 8) == count) { // struct PortGameText: .., art, list, count
            u32 old = word(data, k + 4) - RODATA, n = word(data, ES_ART_COUNT);
            if (image) {
                std::vector<u32> all(3ull * n);
                memcpy(all.data(), &data[old], 12ull * n);
                for (size_t j = 0; j < list.size(); j += 3)
                    all.insert(all.end(), {list[j], list[j + 1] - art, list[j + 2]});
                const u8 *p = (const u8 *)all.data();
                image->insert(image->end(), p, p + all.size() * 4);
                return true;
            }
            memcpy(&data[k + 4], &at, 4), memcpy(meda_mem(RODATA + k + 4), &at, 4);
            return true;
        }
    return false;
}

// Metabee (Europe) is around in two dumps that differ only in bytes the game does not use. The module's patch list knows
// one; with the other the same patch gives the very same ROM, so the module gets that one.
static const u32 METABEE_EU = 0x50927F3E, ROKUSHO_US = 0xE144DED2;

static void other_dump(const Bytes &rom) {
    Bytes p = meda_read(gMedaStart->app_dir + "/patches/metabee_eu.bps"), out;
    std::string img = gMedaStart->data_dir + "/one_rom.img";
    bool ok = p.size() > 20 && bps(rom, p, out) && crc_of(out, out.size()) == ROKUSHO_US && (meda_read(img) == out || write_file(img, out));
    if (ok)
        gMedaRom = img;
    pack::log("Metabee (Europe), the other dump: %s", ok ? "done" : "failed");
}

void meda_one_rom(Bytes &data) {
    gMedaRom = gMedaStart->rom, gMedaPatch = gMedaStart->app_dir + "/patches/medabots.bps";
    Bytes map = meda_read(gMedaStart->app_dir + "/one.map"), rom = meda_read(gMedaStart->rom);
    u32 crc = crc_of(rom, rom.size()), roms = word(map, 8);
    if (crc == METABEE_EU)
        return other_dump(rom);
    bool mine = false;
    for (u32 k = 0; k < roms && k < 16; k++)
        mine |= word(map, 12 + 16 * k) == crc;
    if (!mine)
        return;
    double t = pack::now();
    Bytes out, patch = meda_read(gMedaPatch);
    std::vector<u32> list, plain;
    const char *no = lay_out(rom, map, patch, meda_read(gMedaStart->app_dir + "/patches/metabee_us.bps"), out, list, plain);
    u32 at = IMAGE + (u32)out.size(), n = word(data, ES_ART_COUNT) + (u32)list.size() / 3;
    if (gMedaStart->arg("hd_text") == "0")
        at += 12 * n; // both lists are in the image, so that the saved states fit with both
    if (!no && !(point_to(data, list, &out, 0) && point_to(data, plain, &out, 0)))
        no = "no picture list";
    if (!no) {
        u32 c[3] = {crc, crc_of(out, out.size()), 0};
        memcpy(&patch[patch.size() - 12], c, 8);
        c[2] = crc_of(patch, patch.size() - 4);
        memcpy(&patch[patch.size() - 4], &c[2], 4);
        std::string dir = gMedaStart->data_dir, img = dir + "/one_rom.img", bp = dir + "/one_rom.bps";
        if (meda_read(img) != out && !write_file(img, out))
            no = "cannot write";
        else if (!write_file(bp, patch))
            no = "cannot write";
        else {
            gMedaRom = img, gMedaPatch = bp;
            point_to(data, {}, nullptr, at);
            memcpy(&data[ES_ART_COUNT], &n, 4), memcpy(meda_mem(RODATA + ES_ART_COUNT), &n, 4);
        }
    }
    pack::log("one ROM: %s, %.0f ms", no ? no : "the Spanish one", (pack::now() - t) * 1000);
}
