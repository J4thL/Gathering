// mountain_landmark_art.hpp - the mountains' landmark sprites, drawn in a cel-shaded style: every material is a ramp of hard-edged tones (rim light, lit, mid, shade, deep) with the
// shadows pushed towards blue-violet and the lights towards warm, the light always from the top left; a stone is a chunky faceted block (a lit top face, a mid front, a shaded right side
// split by a seam, a deep underside, a rim light along the top left edge, a crack or two); the whole sprite gets a SELECTIVE outline (each outline pixel is its neighbour's colour, much
// darker, not one flat black); and nothing stands on a flat base: it sits in a translucent contact shadow, on stones of different sizes that overlap, with grass tufts or a snow drift
// spilling round its foot.
//   mkMountainSign(text, left, snow)   36 x 36   the signpost (P_MTSIGN)
//   mkTrailCairn(snow)                 26 x 30   a small stacked-stone cairn that marks a trail (P_MTCAIRN)
//   mkSummitMarker(snow)               56 x 88   the Summit Cairn: a cone of stacked stones, a wooden pole with a flag (P_MTSUMMIT)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include "art/tile_edges.hpp"

namespace mtart {

struct Pal { u32 rim, lit, mid, shade, deep, line; };
constexpr Pal STONE = {HEX(0xe3e6f2), HEX(0xbcc0d2), HEX(0x8f93ab), HEX(0x646a88), HEX(0x444966), HEX(0x2b2e44)};
constexpr Pal WOOD = {HEX(0xecd3a0), HEX(0xcba26a), HEX(0xa07a48), HEX(0x735234), HEX(0x4e3622), HEX(0x2d1d12)};
constexpr Pal CLOTH = {HEX(0xffa070), HEX(0xf0643c), HEX(0xc83a30), HEX(0x92242f), HEX(0x5e1a2c), HEX(0x38101f)};

inline u32 chan(u32 c, int s) { return (c >> s) & 255u; }
inline u32 mixc(u32 a, u32 b, float t) {
    auto m = [&](int s) { return (u32)lroundf(chan(a, s) * (1.f - t) + chan(b, s) * t); };
    return 0xFF000000u | m(16) << 16 | m(8) << 8 | m(0);
}
inline u32 darker(u32 c, float f) {  // darker and pushed to blue-violet: the shadow of a cel-shaded colour
    const float r = chan(c, 16) * f * 0.92f, g = chan(c, 8) * f * 0.94f, b = std::min(255.f, chan(c, 0) * f * 1.06f + 6.f);
    return 0xFF000000u | (u32)r << 16 | (u32)g << 8 | (u32)b;
}
inline void px(Img& im, int x, int y, u32 c) {  // paint with alpha: a translucent colour is laid over what is there
    if (!im.in(x, y)) return;
    const u32 a = c >> 24;
    if (a == 255u) { im.set(x, y, c); return; }
    const u32 under = im.get(x, y), ua = under >> 24;
    if (ua == 0u) { im.set(x, y, c); return; }
    const float t = a / 255.f;
    im.set(x, y, (ua << 24) | (mixc(under, c, t) & 0x00FFFFFFu));
}
inline float hf(int a, int b, uint32_t s) { return (hash2(a, b, s) & 1023u) / 1023.f; }

// the contact shadow: a ragged translucent ellipse in two layers, the inner one darker
inline void contactShadow(Img& im, float cx, float cy, float rx, float ry, uint32_t seed) {
    for (int y = (int)(cy - ry - 2); y <= (int)(cy + ry + 2); y++)
        for (int x = (int)(cx - rx - 2); x <= (int)(cx + rx + 2); x++) {
            const float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
            const float edge = 1.f + 0.10f * (hf(x, y, seed) - 0.5f);
            const float d2 = dx * dx + dy * dy;
            if (d2 < 0.55f * edge) px(im, x, y, RGBA(24, 26, 46, 150));
            else if (d2 < edge) px(im, x, y, RGBA(30, 32, 52, 82));
        }
}

// one stone: a chunky faceted block of rx x ry (half sizes). Top face lit, front mid, right side shade split by a seam, a deep underside, a rim light on the top left edge,
// a crack, sometimes moss; with snow the top face is snow (white, a blue shade on its lip, a wavy lower edge)
inline void stone(Img& im, float cx, float cy, float rx, float ry, uint32_t seed, bool snow, const Pal& P = STONE) {
    const float ph = hf(1, 2, seed) * 6.28f, asym = 0.5f + hf(3, 4, seed);
    const float seamTilt = 0.18f + 0.30f * hf(5, 6, seed), seamX = -0.10f + 0.30f * hf(7, 8, seed);
    const bool moss = !snow && (hash2(9, 10, seed) & 3u) == 0;
    const bool crack = (hash2(11, 12, seed) & 1u) == 0;
    const int crackX = (int)lroundf(cx - rx * 0.3f + rx * 0.5f * hf(13, 14, seed)), crackY = (int)lroundf(cy - ry * 0.05f);
    for (int y = (int)floorf(cy - ry - 1); y <= (int)ceilf(cy + ry + 1); y++)
        for (int x = (int)floorf(cx - rx - 1); x <= (int)ceilf(cx + rx + 1); x++) {
            float nx = (x + 0.5f - cx) / rx, ny = (y + 0.5f - cy) / ry;
            const float th = atan2f(ny, nx), wob = 1.f + 0.07f * sinf(3.f * th + ph) + 0.04f * sinf(5.f * th + ph * asym);
            // a squared ellipse (exponent 2.7): a stone is a block, not an egg
            const float e = powf(fabsf(nx), 2.7f) + powf(fabsf(ny), 2.7f);
            if (e > wob) continue;
            const bool topEdge = (powf(fabsf(nx), 2.7f) + powf(fabsf(ny - 0.18f), 2.7f)) > wob * 0.78f && ny < 0.f;  // the outer ring of the upper half
            u32 c;
            const float topLine = -0.28f + 0.20f * nx;  // the top face: above this line (tilted a little)
            if (ny < topLine) c = nx > 0.45f ? P.mid : P.lit;
            else {
                const bool rightOfSeam = nx > seamX + seamTilt * (ny + 0.3f);
                c = rightOfSeam ? P.shade : P.mid;
                if (ny > 0.60f) c = P.deep;                      // the underside, where it meets the ground
                else if (!rightOfSeam && nx < -0.62f) c = P.lit;  // the lit left flank
            }
            if (topEdge && nx < 0.35f) c = P.rim;               // the rim light along the top left
            if (snow && ny < topLine + 0.02f + 0.07f * sinf(nx * 7.f + ph)) c = nx > 0.35f ? HEX(0xbfd0e8) : (ny < topLine - 0.22f ? HEX(0xfbfdff) : HEX(0xe3edf8));
            else if (snow && ny < topLine + 0.2f + 0.07f * sinf(nx * 7.f + ph) && nx > -0.2f) c = HEX(0xa9bddb);  // the blue shade under the snow's lip
            if (moss && ny < topLine + 0.34f && ny > topLine - 0.02f && nx > -0.5f && nx < 0.2f) c = (hash2(x, y, seed) & 1u) ? HEX(0x6f9a4e) : HEX(0x4f7a3c);
            im.set(x, y, c);
        }
    // each stone has its own line weight: a dark edge on the underside and the right (where it turns away from the light and meets the stones beside it), so a pile reads as stones
    // and not as one slab
    auto inside = [&](int x, int y) {
        const float nx = (x + 0.5f - cx) / rx, ny = (y + 0.5f - cy) / ry, th = atan2f(ny, nx), wob = 1.f + 0.07f * sinf(3.f * th + ph) + 0.04f * sinf(5.f * th + ph * asym);
        return powf(fabsf(nx), 2.7f) + powf(fabsf(ny), 2.7f) <= wob;
    };
    for (int y = (int)floorf(cy - ry - 1); y <= (int)ceilf(cy + ry + 1); y++)
        for (int x = (int)floorf(cx - rx - 1); x <= (int)ceilf(cx + rx + 1); x++)
            if (inside(x, y) && (!inside(x, y + 1) || !inside(x + 1, y))) im.set(x, y, (!inside(x, y + 1)) ? P.line : P.deep);
    if (crack) {
        const u32 cc = P.deep;
        im.set(crackX, crackY, cc), im.set(crackX + 1, crackY + 1, cc), im.set(crackX + 1, crackY + 2, cc);
    }
}

// grass blades (three tones, leaning) or, in snow, a small drift
inline void tuft(Img& im, int x, int y, int h, uint32_t seed) {
    const u32 g1 = HEX(0x2a4f32), g2 = HEX(0x4a8a46), g3 = HEX(0x9acb68);
    for (int b = -1; b <= 1; b++) {
        const int lean = (int)(hash2(x + b, y, seed) % 3u) - 1, bh = h - (b != 0 ? 1 : 0) - (int)(hash2(b, y, seed) % 2u);
        for (int i = 0; i < bh; i++) im.set(x + b + (lean * i) / 2, y - i, i == bh - 1 ? g3 : (b < 0 ? g2 : g1));
    }
}
inline void drift(Img& im, float cx, float cy, float rx, float ry) {
    for (int y = (int)(cy - ry - 1); y <= (int)(cy + ry + 1); y++)
        for (int x = (int)(cx - rx - 1); x <= (int)(cx + rx + 1); x++) {
            const float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
            if (dx * dx + dy * dy > 1.f) continue;
            im.set(x, y, dy < -0.25f ? HEX(0xfbfdff) : (dx + dy * 0.6f > 0.35f ? HEX(0xa9bddb) : HEX(0xdce7f4)));
        }
}
inline void pebbles(Img& im, int cx, int cy, int spread, uint32_t seed, int n) {
    for (int i = 0; i < n; i++) {
        const int x = cx + (int)(hash2(i, 1, seed) % (uint32_t)(2 * spread + 1)) - spread, y = cy + (int)(hash2(i, 2, seed) % 3u) - 1;
        im.set(x, y, STONE.mid), im.set(x - 1, y - 1 < 0 ? 0 : y - 1, STONE.lit), im.set(x + 1, y + 1, STONE.deep);
    }
}

// the selective outline: each transparent pixel beside an opaque one takes that pixel's colour, much darker (and darker still below, where the form turns away from the light)
inline void selOutline(Img& im) {
    Img src = im;
    for (int y = 0; y < src.h; y++)
        for (int x = 0; x < src.w; x++) {
            if (src.get(x, y) >> 24) continue;
            u32 best = 0u;
            float score = 1e9f;
            const int d4[4][2] = {{0, 1}, {1, 0}, {-1, 0}, {0, -1}};
            for (auto& o : d4) {
                const u32 n = src.get(x + o[0], y + o[1]);
                if ((n >> 24) != 255u) continue;
                const float lum = chan(n, 16) * 0.3f + chan(n, 8) * 0.59f + chan(n, 0) * 0.11f;
                if (lum < score) score = lum, best = n;
            }
            if (!best) continue;
            const bool below = (src.get(x, y - 1) >> 24) == 255u;
            im.set(x, y, darker(best, below ? 0.34f : 0.42f));
        }
}

}  // namespace mtart

// ------------------------------------------------------------------------------------------------ the signpost
constexpr int MTSIGN_TEXTS = 8;
inline const char* mtSignText(int i) {
    static const char* const T[MTSIGN_TEXTS] = {"PASS", "CAVE", "MINE", "PEAK", "TOWER", "RING", "TARN", "POND"};
    return T[i & 7];
}

inline Img mkMountainSign(const char* text, bool left, bool snow) {
    using namespace mtart;
    constexpr int W = 40, H = 38;
    Img im(W, H);
    const uint32_t sd = hash2((int)strlen(text), (int)text[0], 8101u);
    auto put = [&](int x, int y, u32 c) { im.set(left ? W - 1 - x : x, y, c); };
    auto bar = [&](int x, int y, int w, u32 c) { for (int i = 0; i < w; i++) put(x + i, y, c); };
    // ---- the foot first (so the post stands in it): a contact shadow, then the stones back to front, a drift or tufts
    contactShadow(im, 20.f, 34.5f, 15.f, 3.4f, sd);
    stone(im, 13.0f, 32.8f, 6.0f, 3.4f, sd + 1, snow);
    stone(im, 27.0f, 33.0f, 5.8f, 3.3f, sd + 2, snow);
    stone(im, 20.0f, 34.0f, 6.6f, 3.1f, sd + 3, snow);
    stone(im, 16.0f, 29.2f, 4.6f, 2.9f, sd + 4, snow);
    stone(im, 24.4f, 29.5f, 4.3f, 2.8f, sd + 5, snow);
    stone(im, 20.0f, 26.6f, 3.5f, 2.2f, sd + 6, snow);
    // ---- the post: a squared timber, a cylinder in hard bands (lit | lit | mid | shade), an iron band, the board's shadow across its top
    for (int y = 15; y < 28; y++) {
        put(18, y, WOOD.lit), put(19, y, WOOD.lit), put(20, y, WOOD.mid), put(21, y, WOOD.shade);
        if (y > 15 && (y * 7 + 3) % 9 == 0) put(19, y, WOOD.mid);  // a knot
    }
    put(18, 16, WOOD.deep), put(19, 16, WOOD.deep), put(20, 16, WOOD.deep), put(21, 16, WOOD.deep);
    put(18, 17, WOOD.shade), put(19, 17, WOOD.shade), put(20, 17, WOOD.shade), put(21, 17, WOOD.deep);
    bar(18, 22, 4, HEX(0x3b3d4f)), put(18, 22, HEX(0x8f93ab));  // an iron band with a lit end
    // ---- the board: a flat part x 2..31, a point out to x 37; y 2..14. Rim light along the top, two planks and a seam, a shaded underside, a deep drop shadow row
    auto reach = [](int y) { const int k = std::min(y - 2, 14 - y); return 32 + std::min(k, 5); };
    for (int y = 2; y <= 14; y++)
        for (int x = 2; x <= reach(y); x++) put(x, y, y < 8 ? WOOD.lit : WOOD.mid);
    for (int x = 2; x <= reach(2); x++) put(x, 2, WOOD.rim);
    for (int y = 3; y <= 7; y++) put(2, y, WOOD.mid);
    for (int y = 8; y <= 14; y++) put(2, y, WOOD.shade);
    for (int x = 2; x <= reach(8); x++) put(x, 8, WOOD.deep);
    for (int x = 2; x <= reach(9); x++) put(x, 9, WOOD.shade);  // the lower plank is cast in the upper one's shadow
    for (int x = 2; x <= reach(14); x++) put(x, 14, WOOD.deep);
    for (int y = 2; y <= 7; y++) put(reach(y), y, y == 2 ? WOOD.rim : WOOD.lit);
    for (int y = 9; y <= 14; y++) put(reach(y), y, WOOD.deep);
    for (int row : {4, 6, 11, 12}) {  // grain: short streaks, a tone off the plank
        const int off = (int)(hash2(row, (int)strlen(text), 6411u) % 9u);
        bar(5 + off, row, 5, row < 8 ? WOOD.mid : WOOD.shade);
        bar(19 + (off * 3) % 8, row, 4, row < 8 ? WOOD.mid : WOOD.shade);
    }
    for (int ny : {5, 12}) {  // nails: iron, a lit pixel above, a dark one below
        put(4, ny, HEX(0x3b3d4f)), put(4, ny - 1, HEX(0xaab0c6)), put(4, ny + 1, WOOD.deep);
        put(29, ny, HEX(0x3b3d4f)), put(29, ny - 1, HEX(0xaab0c6)), put(29, ny + 1, WOOD.deep);
    }
    // ---- snow on the board and on the drifts round the foot
    if (snow) {
        for (int x = 2; x <= 31; x++) {
            put(x, 1, HEX(0xfbfdff)), put(x, 2, HEX(0xfbfdff));
            const int h = (x * 7 + 3) % 5;
            if (h < 3) put(x, 3, HEX(0xdce7f4));
            if (h == 0) put(x, 4, HEX(0xa9bddb));
        }
        for (int y = 2; y <= 6; y++) put(reach(y), y, HEX(0xdce7f4));
        bar(2, 14, 4, HEX(0xdce7f4)), bar(27, 14, 4, HEX(0xa9bddb));
        drift(im, 11.5f, 34.8f, 4.2f, 1.5f), drift(im, 29.5f, 34.8f, 3.8f, 1.4f);
    } else {
        tuft(im, 9, 34, 4, sd + 20), tuft(im, 31, 34, 4, sd + 21), tuft(im, 12, 35, 3, sd + 22);
        pebbles(im, 20, 36, 11, sd + 23, 3);
    }
    // ---- the text: cut into the board (a pale edge under the dark letters), centred on the flat part
    const int tw = (int)strlen(text) * 4 - 1, cx = left ? W - 1 - 16 : 16;
    const int tx = cx - tw / 2;
    im.text(tx, 6 + 1, text, WOOD.rim);
    im.text(tx, 6, text, HEX(0x2d1d12));
    selOutline(im);
    return im;
}

// ------------------------------------------------------------------------------------------------ the trail cairn
inline Img mkTrailCairn(bool snow) {
    using namespace mtart;
    constexpr int W = 26, H = 30;
    Img im(W, H);
    const uint32_t sd = snow ? 8211u : 8201u;
    contactShadow(im, 13.f, 27.2f, 10.5f, 2.7f, sd);
    stone(im, 8.2f, 25.0f, 5.3f, 3.1f, sd + 1, snow);
    stone(im, 18.0f, 25.2f, 5.1f, 3.0f, sd + 2, snow);
    stone(im, 13.0f, 26.0f, 5.8f, 2.9f, sd + 3, snow);
    stone(im, 10.4f, 21.0f, 4.4f, 2.7f, sd + 4, snow);
    stone(im, 16.6f, 21.3f, 4.0f, 2.6f, sd + 5, snow);
    stone(im, 13.4f, 17.6f, 3.4f, 2.3f, sd + 6, snow);
    stone(im, 13.4f, 14.4f, 2.6f, 1.9f, sd + 7, snow);
    stone(im, 13.6f, 12.0f, 1.7f, 1.3f, sd + 8, snow);
    if (snow) drift(im, 5.0f, 27.4f, 3.4f, 1.3f), drift(im, 21.0f, 27.4f, 3.2f, 1.2f);
    else tuft(im, 4, 27, 4, sd + 20), tuft(im, 22, 27, 3, sd + 21), pebbles(im, 13, 28, 8, sd + 22, 2);
    selOutline(im);
    return im;
}

// ------------------------------------------------------------------------------------------------ the summit marker
// The Summit Cairn: the highest place on the map, so the biggest landmark: a cone of stacked stones about 3.5 tiles wide, a lashed timber pole above it and a flag. Laid out in
// 56 x 90 design units and scaled by k (1.35) in size and in stone radii, so that stones, pole and cloth stay in proportion; 76 px wide, 108 tall.
inline Img mkSummitMarker(bool snow) {
    using namespace mtart;
    const float k = 1.35f;
    const int W = (int)lroundf(56 * k), H = (int)lroundf(90 * k), CROP = (int)lroundf(10 * k);
    Img im(W, H);
    const uint32_t sd = snow ? 8411u : 8401u;
    auto X = [&](float v) { return v * k; };
    contactShadow(im, X(28.f), X(85.f), X(25.f), X(5.6f), sd);
    // the cone of stones, back to front, bottom course first
    stone(im, X(10.5f), X(81.0f), X(9.8f), X(5.4f), sd + 1, snow);
    stone(im, X(45.5f), X(81.2f), X(9.4f), X(5.2f), sd + 2, snow);
    stone(im, X(28.0f), X(83.0f), X(13.0f), X(5.6f), sd + 3, snow);
    stone(im, X(17.0f), X(74.4f), X(8.8f), X(5.1f), sd + 4, snow);
    stone(im, X(39.5f), X(74.6f), X(8.4f), X(4.9f), sd + 5, snow);
    stone(im, X(28.0f), X(76.4f), X(8.8f), X(4.7f), sd + 6, snow);
    stone(im, X(22.0f), X(67.8f), X(7.6f), X(4.5f), sd + 7, snow);
    stone(im, X(34.2f), X(68.0f), X(7.2f), X(4.3f), sd + 8, snow);
    // the pole: a timber 5 px wide in hard bands (lit | lit | mid | mid | shade), lashed with rope (a dark wrap and a lit one), a gold finial; it goes into the top of the cone
    const int px0 = (int)lroundf(X(28.f)) - 2, poleTop = (int)lroundf(X(22.f)), poleBot = (int)lroundf(X(64.f));
    for (int y = poleTop; y < poleBot; y++) {
        im.set(px0, y, WOOD.lit), im.set(px0 + 1, y, WOOD.lit), im.set(px0 + 2, y, WOOD.mid), im.set(px0 + 3, y, WOOD.mid), im.set(px0 + 4, y, WOOD.shade);
        if (y % 13 == 5) im.set(px0 + 1, y, WOOD.mid);  // a knot
    }
    for (float wf : {34.f, 46.f, 55.f}) {  // lashing
        const int wy = (int)lroundf(X(wf));
        for (int x = px0; x <= px0 + 4; x++) im.set(x, wy, HEX(0x4a3a2a)), im.set(x, wy + 1, x < px0 + 2 ? HEX(0xb89a6a) : HEX(0x6b5538)), im.set(x, wy + 2, HEX(0x3a2c1e));
    }
    stone(im, X(28.0f), X(62.6f), X(6.4f), X(3.9f), sd + 9, snow);
    stone(im, X(28.0f), X(58.0f), X(4.8f), X(3.1f), sd + 10, snow);
    const u32 gold[4] = {HEX(0xfff0a8), HEX(0xf5c64a), HEX(0xc58a2a), HEX(0x8a5a22)};  // the finial: a gold ball, lit top left
    const float gcx = px0 + 2.5f, gcy = poleTop - 2.5f;
    for (int y = (int)(gcy - 4); y <= (int)(gcy + 4); y++)
        for (int x = (int)(gcx - 4); x <= (int)(gcx + 4); x++) {
            const float dx = (x + 0.5f - gcx) / 3.8f, dy = (y + 0.5f - gcy) / 3.6f;
            if (dx * dx + dy * dy > 1.f) continue;
            im.set(x, y, dx + dy < -0.7f ? gold[0] : dx + dy < 0.2f ? gold[1] : dx + dy < 0.9f ? gold[2] : gold[3]);
        }
    // the flag: a cloth hanging from the pole in the wind; folds are alternating lit and shaded runs (a sine across the cloth), a pale stripe through the middle, a swallowtail at the
    // end, a torn corner; rim light on the crests of the top edge
    const int fx0 = px0 + 5, fy0 = poleTop + 1, FL = (int)lroundf(24 * k), FH = (int)lroundf(13 * k);
    for (int xi = 0; xi < FL; xi++) {
        const float t = xi / (float)FL, ph = xi * (0.50f / k) + 0.3f;
        const int off = (int)lroundf(2.6f * k * 0.8f * sinf(ph) * std::min(1.f, xi / 6.f));
        const int hgt = FH - (int)(t * FH * 0.22f);
        const float fold = sinf(ph + 1.2f);
        for (int yi = 0; yi < hgt; yi++) {
            if (xi >= FL - 4 && yi >= hgt / 2 - 2 && yi <= hgt / 2 + 2 && xi - (FL - 4) >= std::abs(yi - hgt / 2)) continue;  // the swallowtail
            if (xi == FL - 2 && yi == 3) continue;                                                                          // a tear
            u32 c = fold > 0.35f ? CLOTH.lit : fold < -0.35f ? CLOTH.shade : CLOTH.mid;
            if (yi == 0) c = fold > 0.1f ? CLOTH.rim : CLOTH.lit;
            else if (yi == hgt - 1) c = fold > 0.1f ? CLOTH.mid : CLOTH.deep;
            const int sy = hgt / 2 - 1;
            if (xi >= 5 && xi <= FL - 7 && (yi == sy || yi == sy + 1 || yi == sy + 2)) c = fold > 0.35f ? HEX(0xfaf0d4) : fold < -0.35f ? HEX(0xbfae8a) : HEX(0xe6d7b2);  // the pale stripe
            if (snow && yi == 0 && fold > 0.0f) c = HEX(0xf2f7fc);  // frost on the crests
            im.set(fx0 + xi, fy0 + yi + off, c);
        }
    }
    for (int x = px0; x <= px0 + 4; x++) im.set(x, fy0 - 1, HEX(0x4a3a2a));  // the cloth is lashed to the pole at its top
    // the foot: grass and pebbles, or drifts
    if (snow) {
        drift(im, X(5.0f), X(86.0f), X(5.5f), X(1.8f)), drift(im, X(51.0f), X(86.0f), X(5.0f), X(1.7f)), drift(im, X(28.0f), X(88.0f), X(7.0f), X(1.3f));
        for (int x = px0; x <= px0 + 4; x++) im.set(x, (int)(gcy - 4.f), HEX(0xfbfdff));  // a cap of snow on the finial's shoulder
    } else {
        tuft(im, (int)X(4.f), (int)X(86.f), 6, sd + 20), tuft(im, (int)X(52.f), (int)X(86.f), 6, sd + 21), tuft(im, (int)X(11.f), (int)X(88.f), 5, sd + 22), tuft(im, (int)X(45.f), (int)X(88.f), 5, sd + 23);
        pebbles(im, (int)X(28.f), (int)X(88.f), (int)X(17.f), sd + 24, 6);
    }
    selOutline(im);
    Img out(W, H - CROP);  // (the cone and the pole were laid out a few rows lower than they stand: crop the empty top)
    for (int y = CROP; y < H; y++)
        for (int x = 0; x < W; x++) out.set(x, y - CROP, im.get(x, y));
    return out;
}
