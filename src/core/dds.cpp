// DDS decoding (see dds.h). Only the first (largest) level is read.
#include "dds.h"

#include <algorithm>
#include <cstring>

namespace dds {

namespace {

uint32_t u32(const std::string& b, size_t at) {
    uint32_t v = 0;
    if (at + 4 <= b.size()) std::memcpy(&v, b.data() + at, 4);
    return v;
}

void rgb565(uint16_t c, uint8_t* o) {
    int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    o[0] = (uint8_t)((r << 3) | (r >> 2));
    o[1] = (uint8_t)((g << 2) | (g >> 4));
    o[2] = (uint8_t)((b << 3) | (b >> 2));
    o[3] = 255;
}

// BC1 colours of a block; alpha is used only when 3-colour mode is allowed (BC1 itself)
void bc1Block(const uint8_t* s, uint8_t out[16][4], bool allowAlpha) {
    uint16_t c0 = (uint16_t)(s[0] | s[1] << 8), c1 = (uint16_t)(s[2] | s[3] << 8);
    uint8_t pal[4][4];
    rgb565(c0, pal[0]);
    rgb565(c1, pal[1]);
    if (c0 > c1 || !allowAlpha) {
        for (int i = 0; i < 3; ++i) {
            pal[2][i] = (uint8_t)((2 * pal[0][i] + pal[1][i] + 1) / 3);
            pal[3][i] = (uint8_t)((pal[0][i] + 2 * pal[1][i] + 1) / 3);
        }
        pal[2][3] = pal[3][3] = 255;
    } else {
        for (int i = 0; i < 3; ++i) pal[2][i] = (uint8_t)((pal[0][i] + pal[1][i]) / 2), pal[3][i] = 0;
        pal[2][3] = 255, pal[3][3] = 0;
    }
    uint32_t idx = (uint32_t)(s[4] | s[5] << 8 | s[6] << 16 | (uint32_t)s[7] << 24);
    for (int i = 0; i < 16; ++i) std::memcpy(out[i], pal[(idx >> (2 * i)) & 3], 4);
}

// BC3 / BC4 / BC5 single channel block: 8 values from 2 endpoints, 3-bit indices
void channelBlock(const uint8_t* s, uint8_t out[16]) {
    int a0 = s[0], a1 = s[1];
    uint8_t v[8] = {(uint8_t)a0, (uint8_t)a1};
    if (a0 > a1)
        for (int i = 1; i < 7; ++i) v[i + 1] = (uint8_t)(((7 - i) * a0 + i * a1 + 3) / 7);
    else {
        for (int i = 1; i < 5; ++i) v[i + 1] = (uint8_t)(((5 - i) * a0 + i * a1 + 2) / 5);
        v[6] = 0, v[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= (uint64_t)s[2 + i] << (8 * i);
    for (int i = 0; i < 16; ++i) out[i] = v[(bits >> (3 * i)) & 7];
}

// ---- BC7 (tables from the format's specification)
struct Bc7Mode {
    int ns, pb, rb, isb, cb, ab, epb, spb, ib, ib2;
};
const Bc7Mode kBc7[8] = {{3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 0, 2, 0},
                         {2, 6, 0, 0, 7, 0, 1, 0, 2, 0}, {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2},
                         {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};
const uint16_t kP2[64] = {0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80,
                          0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000, 0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310,
                          0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c, 0xaaaa,
                          0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc,
                          0x6996, 0xc33c, 0x9966, 0x0660, 0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6,
                          0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22};
const uint32_t kP3[64] = {
    0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050,
    0xaa550000, 0xaa555500, 0xaaaa5500, 0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250,
    0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040, 0xa4a45000, 0x1a1a0500,
    0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200,
    0xa9a58000, 0x5090a0a8, 0xa8a09050, 0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50,
    0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600,
    0xaa444444, 0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000,
    0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254};
const uint8_t kA2[64] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2,  8, 2, 2, 8,
                         8,  15, 2,  8,  2,  2,  8,  8,  2,  2,  15, 15, 6,  8,  2,  8,  15, 15, 2, 8, 2, 2,
                         2,  15, 15, 6,  6,  2,  6,  8,  15, 15, 2,  2,  15, 15, 15, 15, 15, 2,  2, 15};
const uint8_t kA3a[64] = {3,  3,  15, 15, 8, 3,  15, 15, 8,  8,  6, 6,  6, 5,  3, 3,  3,  3,  8,  15, 3,  3,
                          6,  10, 5,  8,  8, 6,  8,  5,  15, 15, 8, 15, 3, 5,  6, 10, 8,  15, 15, 3,  15, 5,
                          15, 15, 15, 15, 3, 15, 5,  5,  5,  8,  5, 10, 5, 10, 8, 13, 15, 12, 3,  3};
const uint8_t kA3b[64] = {15, 8, 8, 3,  15, 15, 3,  8,  15, 15, 15, 15, 15, 15, 15, 8,  15, 8,  15, 3,  15, 8,
                          15, 8, 3, 15, 6,  10, 15, 15, 10, 8,  15, 3,  15, 10, 10, 8,  9,  10, 6,  15, 8,  15,
                          3,  6, 6, 8,  15, 3,  15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3,  15, 15, 8};
const uint8_t kW2[4] = {0, 21, 43, 64}, kW3[8] = {0, 9, 18, 27, 37, 46, 55, 64},
              kW4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

struct Bits {
    const uint8_t* s;
    int at = 0;
    int get(int n) {
        int v = 0;
        for (int i = 0; i < n; ++i, ++at) v |= ((s[at >> 3] >> (at & 7)) & 1) << i;
        return v;
    }
};

const uint8_t* weights(int bits) { return bits == 2 ? kW2 : bits == 3 ? kW3 : kW4; }

void bc7Block(const uint8_t* s, uint8_t out[16][4]) {
    int mode = 0;
    while (mode < 8 && !(s[0] & (1 << mode))) ++mode;
    if (mode == 8) {  // not a valid block
        std::memset(out, 0, 64);
        return;
    }
    const Bc7Mode& m = kBc7[mode];
    Bits b{s, mode + 1};
    int part = b.get(m.pb), rot = b.get(m.rb), isb = b.get(m.isb);
    int ep[3][2][4] = {};  // subset, endpoint, channel
    for (int c = 0; c < 3; ++c)
        for (int k = 0; k < m.ns; ++k)
            for (int e = 0; e < 2; ++e) ep[k][e][c] = b.get(m.cb);
    if (m.ab)
        for (int k = 0; k < m.ns; ++k)
            for (int e = 0; e < 2; ++e) ep[k][e][3] = b.get(m.ab);
    int pbits[3][2] = {};
    if (m.epb)
        for (int k = 0; k < m.ns; ++k)
            for (int e = 0; e < 2; ++e) pbits[k][e] = b.get(1);
    if (m.spb)
        for (int k = 0; k < m.ns; ++k) pbits[k][0] = pbits[k][1] = b.get(1);
    bool pb = m.epb || m.spb;
    for (int k = 0; k < m.ns; ++k)
        for (int e = 0; e < 2; ++e)
            for (int c = 0; c < 4; ++c) {
                int bits = c < 3 ? m.cb : m.ab;
                if (!bits) {  // no alpha in this mode
                    ep[k][e][c] = 255;
                    continue;
                }
                int v = ep[k][e][c];
                if (pb) v = (v << 1) | pbits[k][e], ++bits;
                v <<= 8 - bits;
                ep[k][e][c] = v | (v >> bits);
            }
    auto subset = [&](int i) {
        return m.ns == 2 ? (kP2[part] >> i) & 1 : m.ns == 3 ? (int)((kP3[part] >> (2 * i)) & 3) : 0;
    };
    auto anchor = [&](int i) {
        if (i == 0) return true;
        if (m.ns == 2) return i == kA2[part];
        if (m.ns == 3) return i == kA3a[part] || i == kA3b[part];
        return false;
    };
    int idx[16], idx2[16] = {};
    for (int i = 0; i < 16; ++i) idx[i] = b.get(anchor(i) ? m.ib - 1 : m.ib);
    if (m.ib2)
        for (int i = 0; i < 16; ++i) idx2[i] = b.get(i == 0 ? m.ib2 - 1 : m.ib2);
    for (int i = 0; i < 16; ++i) {
        int k = subset(i);
        int ci = idx[i], ai = idx[i], cbits = m.ib, abits = m.ib;
        if (m.ib2) {  // modes 4 and 5: colour and alpha have their own indices (swapped by isb)
            if (isb) ci = idx2[i], cbits = m.ib2;
            else ai = idx2[i], abits = m.ib2;
        }
        const uint8_t *wc = weights(cbits), *wa = weights(abits);
        for (int c = 0; c < 4; ++c) {
            int w = c < 3 ? wc[ci] : wa[ai];
            out[i][c] = (uint8_t)(((64 - w) * ep[k][0][c] + w * ep[k][1][c] + 32) >> 6);
        }
        if (rot) std::swap(out[i][3], out[i][rot - 1]);
    }
}

enum class Fmt { None, RGBA, BGRA, BGRX, Masks, BC1, BC2, BC3, BC4, BC5, BC7 };

}  // namespace

bool decode(const std::string& bytes, Image& out, std::string* err) {
    auto fail = [&](const char* why) {
        if (err) *err = why;
        return false;
    };
    if (bytes.size() < 128 || bytes.compare(0, 4, "DDS ") != 0) return fail("not a DDS picture");
    int h = (int)u32(bytes, 12), w = (int)u32(bytes, 16);
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384) return fail("bad size");
    uint32_t pfFlags = u32(bytes, 80), fourcc = u32(bytes, 84), bpp = u32(bytes, 88);
    uint32_t mask[4] = {u32(bytes, 92), u32(bytes, 96), u32(bytes, 100), u32(bytes, 104)};
    size_t data = 128;
    Fmt f = Fmt::None;
    auto cc = [](const char* s) { return (uint32_t)(s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)s[3] << 24); };
    if ((pfFlags & 4) && fourcc == cc("DX10")) {
        if (bytes.size() < 148) return fail("picture data cut short");
        data = 148;
        switch (u32(bytes, 128)) {  // DXGI format
            case 27:
            case 28:
            case 29:
                f = Fmt::RGBA;
                break;
            case 87:
            case 90:
            case 91:
                f = Fmt::BGRA;
                break;
            case 88:
            case 92:
            case 93:
                f = Fmt::BGRX;
                break;
            case 70:
            case 71:
            case 72:
                f = Fmt::BC1;
                break;
            case 73:
            case 74:
            case 75:
                f = Fmt::BC2;
                break;
            case 76:
            case 77:
            case 78:
                f = Fmt::BC3;
                break;
            case 79:
            case 80:
            case 81:
                f = Fmt::BC4;
                break;
            case 82:
            case 83:
            case 84:
                f = Fmt::BC5;
                break;
            case 97:
            case 98:
            case 99:
                f = Fmt::BC7;
                break;
            default:
                return fail("picture format not handled");
        }
    } else if (pfFlags & 4) {
        if (fourcc == cc("DXT1")) f = Fmt::BC1;
        else if (fourcc == cc("DXT2") || fourcc == cc("DXT3")) f = Fmt::BC2;
        else if (fourcc == cc("DXT4") || fourcc == cc("DXT5")) f = Fmt::BC3;
        else if (fourcc == cc("ATI1") || fourcc == cc("BC4U")) f = Fmt::BC4;
        else if (fourcc == cc("ATI2") || fourcc == cc("BC5U")) f = Fmt::BC5;
        else return fail("picture format not handled");
    } else if ((pfFlags & 0x40) && (bpp == 32 || bpp == 24)) {
        f = Fmt::Masks;
    } else {
        return fail("picture format not handled");
    }

    // the size check comes before the picture is allocated: a cut-short file with a huge header must not
    // allocate gigabytes, and a failed decode leaves `out` as it was
    if (bytes.size() < data) return fail("picture data cut short");
    size_t left = bytes.size() - data;
    bool plain = f == Fmt::RGBA || f == Fmt::BGRA || f == Fmt::BGRX || f == Fmt::Masks;
    int bw = (w + 3) / 4, bh = (h + 3) / 4;
    size_t bs = (f == Fmt::BC1 || f == Fmt::BC4) ? 8 : 16;
    size_t need = plain ? (size_t)w * h * (f == Fmt::Masks ? bpp / 8 : 4) : (size_t)bw * bh * bs;
    if (left < need) return fail("picture data cut short");
    out.w = w, out.h = h;
    out.rgba.assign((size_t)w * h * 4, 255);
    const uint8_t* src = (const uint8_t*)bytes.data() + data;
    if (plain) {
        int px = f == Fmt::Masks ? (int)bpp / 8 : 4;
        // a mask: where its lowest bit is, and how many bits
        auto chan = [](uint32_t v, uint32_t m) -> int {
            if (!m) return -1;
            int sh = 0;
            while (!((m >> sh) & 1)) ++sh;
            uint32_t top = m >> sh, x = (v & m) >> sh;
            return top ? (int)(x * 255 / top) : 0;
        };
        for (size_t i = 0; i < (size_t)w * h; ++i) {
            const uint8_t* p = src + i * px;
            uint8_t* o = &out.rgba[i * 4];
            if (f == Fmt::RGBA) std::memcpy(o, p, 4);
            else if (f == Fmt::BGRA || f == Fmt::BGRX) {
                o[0] = p[2], o[1] = p[1], o[2] = p[0], o[3] = f == Fmt::BGRA ? p[3] : 255;
            } else {
                uint32_t v = p[0] | p[1] << 8 | p[2] << 16 | (px == 4 ? (uint32_t)p[3] << 24 : 0);
                for (int c = 0; c < 3; ++c) o[c] = (uint8_t)std::max(0, chan(v, mask[c]));
                int a = (pfFlags & 1) ? chan(v, mask[3]) : -1;
                o[3] = (uint8_t)(a < 0 ? 255 : a);
            }
        }
        return true;
    }
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            const uint8_t* s = src + ((size_t)by * bw + bx) * bs;
            uint8_t px[16][4];
            uint8_t ch[16], ch2[16];
            switch (f) {
                case Fmt::BC1:
                    bc1Block(s, px, true);
                    break;
                case Fmt::BC2:
                    bc1Block(s + 8, px, false);
                    for (int i = 0; i < 16; ++i) px[i][3] = (uint8_t)(((s[i / 2] >> (4 * (i & 1))) & 15) * 17);
                    break;
                case Fmt::BC3:
                    bc1Block(s + 8, px, false);
                    channelBlock(s, ch);
                    for (int i = 0; i < 16; ++i) px[i][3] = ch[i];
                    break;
                case Fmt::BC4:
                    channelBlock(s, ch);
                    for (int i = 0; i < 16; ++i) px[i][0] = px[i][1] = px[i][2] = ch[i], px[i][3] = 255;
                    break;
                case Fmt::BC5:
                    channelBlock(s, ch);
                    channelBlock(s + 8, ch2);
                    for (int i = 0; i < 16; ++i) px[i][0] = ch[i], px[i][1] = ch2[i], px[i][2] = 0, px[i][3] = 255;
                    break;
                default:
                    bc7Block(s, px);
                    break;
            }
            for (int i = 0; i < 16; ++i) {
                int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                if (x < w && y < h) std::memcpy(&out.rgba[((size_t)y * w + x) * 4], px[i], 4);
            }
        }
    return true;
}

}  // namespace dds
