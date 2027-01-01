// The Spanish text and pictures, from the player's own Spanish cartridge (es_map.py says how they are described).
// The module holds zeros in their place; without the cartridge its Spanish has no text, so the game stays in English.
#include "meda_host.h"
#include "meda_build.h"
#include "meda_es.h"
#include <stdio.h>
#include <zlib.h>

extern "C" const u8 data_segment_data_w2c_meda_0x2Erodata[];
static const u32 RODATA = 0x10000000, OUT = ES_TEXT_SIZE + ES_ART_SIZE;
static std::vector<u8> sData;

const u8 *meda_rodata() { return sData.data(); }

std::vector<u8> meda_read(const std::string &path) {
    std::vector<u8> d;
    if (FILE *f = path.empty() ? nullptr : fopen(path.c_str(), "rb")) {
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        rewind(f);
        if (n > 0 && n <= 32 << 20)
            d.resize(n), d.resize(fread(d.data(), 1, n, f));
        fclose(f);
    }
    return d;
}

// a compressed picture of the ROM: exactly `n` bytes, or false
bool meda_picture(const std::vector<u8> &d, size_t s, size_t n, std::vector<u8> &out) {
    size_t start = out.size(), end = start + n;
    auto have = [&](size_t k) { return s + k <= d.size(); };
    auto back = [&](size_t dist, size_t count) {
        if (dist > out.size() - start)
            return false;
        while (count--)
            out.push_back(out[out.size() - dist]);
        return true;
    };
    if (!have(6))
        return false;
    if (d[s] == 'L' && d[s + 1] == 'e') {
        for (s += 6; out.size() < end;) {
            if (!have(1))
                return false;
            u8 c = d[s++];
            for (int k = 0; k < 4 && out.size() < end; k++, c >>= 2) {
                int m = c & 3, len = m == 0 ? 2 : m == 3 ? 3 : 1;
                if (!have(len))
                    return false;
                if (m >= 2)
                    out.insert(out.end(), d.begin() + s, d.begin() + s + len);
                else if (int v = m ? d[s] : d[s] | d[s + 1] << 8; !(m ? back((v & 3) + 1, (v >> 2) + 2) : back((v & 0xFFF) + 5, (v >> 12) + 3)))
                    return false;
                s += len;
            }
        }
    } else if (d[s] == 0x10) {
        for (s += 4; out.size() < end;) {
            if (!have(1))
                return false;
            u8 c = d[s++];
            for (int k = 0; k < 8 && out.size() < end; k++, c <<= 1) {
                int len = c & 0x80 ? 2 : 1;
                if (!have(len))
                    return false;
                if (len == 1)
                    out.push_back(d[s]);
                else if (int v = d[s] << 8 | d[s + 1]; !back((v & 0xFFF) + 1, (v >> 12) + 3))
                    return false;
                s += len;
            }
        }
    } else
        return false;
    out.resize(end);
    return true;
}

size_t meda_picture_size(const std::vector<u8> &d, size_t s) {
    if (s + 6 > d.size())
        return 0;
    size_t o = d[s] == 'L' ? 2 : 1;
    return d[s + o] | d[s + o + 1] << 8 | (size_t)d[s + o + 2] << 16;
}

static const char *rebuild(const std::vector<u8> &map, const std::vector<u8> &rom, std::vector<u8> &out) { // null: done
    auto word = [&](size_t at) {
        u32 v = 0;
        if (at + 4 <= map.size())
            memcpy(&v, &map[at], 4);
        return v;
    };
    if (map.size() < 20 || memcmp(map.data(), "MEDAES01", 8) || word(8) != OUT)
        return "no map";
    u32 crc = (u32)crc32(0, rom.data(), (u32)rom.size()), roms = word(16);
    size_t at = 20 + 8ull * roms, end = 0;
    for (u32 k = 0; k < roms && k < 16; k++) {
        if (word(20 + 8 * k) == crc) {
            end = at + word(24 + 8 * k);
            break;
        }
        at += word(24 + 8 * k);
    }
    if (!end || end > map.size())
        return "not one of the Spanish ROMs";
    auto varint = [&] {
        u32 v = 0;
        for (int s = 0; at < end && s < 35; s += 7) {
            u8 b = map[at++];
            v |= (u32)(b & 127) << s;
            if (b < 128)
                break;
        }
        return v;
    };
    out.reserve(OUT + 64);
    while (at < end) {
        u32 v = varint(), n = v >> 2, kind = v & 3;
        if (n > OUT - out.size())
            return "damaged map";
        if (kind == 2) {
            out.resize(out.size() + n);
            continue;
        }
        const std::vector<u8> &from = kind ? rom : map;
        size_t p = kind ? varint() : at;
        if (kind == 3) {
            size_t k = out.size();
            if (at + 8 > end || !meda_picture(rom, p, n, out))
                return "damaged picture";
            u8 to[16];
            for (int i = 0; i < 16; i++)
                to[i] = map[at + i / 2] >> (i & 1) * 4 & 15;
            for (at += 8; k < out.size(); k++)
                out[k] = to[out[k] & 15] | to[out[k] >> 4] << 4;
            continue;
        }
        if (p + n > from.size())
            return "damaged map";
        out.insert(out.end(), from.begin() + p, from.begin() + p + n);
        if (!kind)
            at += n;
    }
    return out.size() == OUT && crc32(0, out.data(), OUT) == word(12) ? nullptr : "wrong result";
}

void meda_spanish() {
    const u8 *own = data_segment_data_w2c_meda_0x2Erodata;
    sData.assign(own, own + MEDA_RODATA);
    std::vector<u8> out;
    const char *no = "no Spanish ROM";
    std::vector<u8> rom = meda_read(gMedaStart->arg("text_rom"));
    if (!rom.empty())
        no = rebuild(meda_read(gMedaStart->app_dir + "/es.map"), rom, out);
    if (!no) {
        memcpy(&sData[ES_TEXT], out.data(), ES_TEXT_SIZE);
        memcpy(&sData[ES_ART], &out[ES_TEXT_SIZE], ES_ART_SIZE);
    } else // the menus' language can still be Spanish; the game's own text is then the ROM's
        memset(&sData[ES_TEXT_COUNT], 0, 4), memset(&sData[ES_ART_COUNT], 0, 4);
    for (u32 at : {ES_TEXT, ES_ART, ES_TEXT_COUNT, ES_ART_COUNT})
        memcpy(meda_mem(RODATA + at), &sData[at], at == ES_TEXT ? ES_TEXT_SIZE : at == ES_ART ? ES_ART_SIZE : 4);
    pack::log("Spanish text: %s", no ? no : "from the ROM");
    meda_one_rom(sData);
}
