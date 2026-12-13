// swamp_node_art.hpp - the swamp's three harvest plants as animated, cell shaded sprites: reeds (a cut bundle of cattails), bogwort (a rosette of broad leaves with
// purple flower spikes) and nightshade (glossy berries and star flowers on drooping stems). Each stands on a ragged heap of mud and moss (no flat base), and has a 16 frame
// loop: the stems and heads sway (the tips lag), flowers and berries catch a glint one after another.
// (Amber is not here: it is an ore, drawn from the rock pipeline with the other ores.)
//
// Same pictures in the world as before when WW_CLASSIC_TREES is defined (see swamp_tree_art.hpp).
#pragma once
#include "art/swamp_tree_art.hpp"

namespace swlm {

constexpr int NODE_W = 28, NODE_H = 30, NODE_AX = 14, NODE_AY = 26, NODE_KINDS = 3;  // 0 reeds, 1 bogwort, 2 nightshade

namespace nd {
static const u32 LEAF[4] = {HEX(0x1d3a24), HEX(0x2f5a34), HEX(0x4a8040), HEX(0x76ac56)};   // a leaf, shade ... lit
static const u32 DLEAF[4] = {HEX(0x14281c), HEX(0x22442b), HEX(0x356a3a), HEX(0x58925a)};  // nightshade's darker, glossier leaf
static const u32 PUR[4] = {HEX(0x38205e), HEX(0x5a3490), HEX(0x8454c0), HEX(0xc9a2f2)};   // bogwort's flowers
static const u32 BER[3] = {HEX(0x1a0f2c), HEX(0x3a2260), HEX(0x5e3c96)};                  // a nightshade berry: shade, body, lit
static const u32 STEM[3] = {HEX(0x1f3a22), HEX(0x3a6234), HEX(0x6a9a4a)};

// one broad leaf: an ellipse from (cx, cy) out along `ang`, lit on its upper left in four flat bands, a lighter vein down the middle
inline void leaf(Img& im, float cx, float cy, float ang, float len, float wid, const u32* P, bool vein) {
    const float R = len * 0.5f, ox = cx + cosf(ang) * R, oy = cy + sinf(ang) * R, ca = cosf(ang), sa = sinf(ang);
    Img t(im.w, im.h);
    for (int y = (int)floorf(oy - R - 1); y <= (int)ceilf(oy + R + 1); y++)
        for (int x = (int)floorf(ox - R - 1); x <= (int)ceilf(ox + R + 1); x++) {
            const float dx = x + 0.5f - ox, dy = y + 0.5f - oy;
            const float u = (dx * ca + dy * sa) / R, v = (-dx * sa + dy * ca) / (wid * 0.5f);
            if (u * u + v * v > 1.f) continue;
            const float l = 0.50f - 0.48f * (dx / R) - 0.66f * (dy / R) + (v > 0.f ? -0.04f : 0.04f);
            int k = l < 0.20f ? 0 : l < 0.44f ? 1 : l < 0.70f ? 2 : 3;
            if (vein && std::fabs(v) < 0.2f && u > -0.2f && u < 0.8f) k = std::min(3, k + 1);
            t.set(x, y, P[k]);
        }
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) {
            const u32 c = t.get(x, y);
            if (!cA(c)) continue;
            const bool edge = !cA(t.get(x - 1, y)) || !cA(t.get(x + 1, y)) || !cA(t.get(x, y - 1)) || !cA(t.get(x, y + 1));
            im.set(x, y, edge && cA(im.get(x, y)) ? P[0] : c);  // where it lies over another leaf, a dark edge parts the two
        }
}

// a ragged heap of mud and moss for the plants to stand in
inline Img foot(unsigned seed, float rx, float ry) {
    Img im(NODE_W, NODE_H);
    skirt(im, (float)NODE_AX, (float)NODE_AY + 1.f, rx, ry, seed, 0.85f, false);
    return im;
}

// a stem from (x, y) up by h, bent by a wave (the tip lags): returns the tip
inline void stem(Img& im, float x, float y, float h, float lean, float a, float ph, float amp, int& tx, int& ty, u32 lo, u32 hi) {
    int lx = (int)lroundf(x);
    for (int i = 0; i <= (int)h; i++) {
        const float t = (float)i / h, t2 = t * t;
        const float dx = lean * t2 + amp * sinf(a + ph - 1.2f * t) * t2;
        lx = (int)lroundf(x + dx);
        im.set(lx, (int)lroundf(y) - i, (i % 3 == 2) ? hi : lo);
    }
    tx = lx; ty = (int)lroundf(y - h);
}

inline Img reeds(int f) {
    static const ReedStyle GOLD{HEX(0x1f3a22), HEX(0x33582e), HEX(0x4f7a3a), HEX(0x7aa84c), HEX(0xc6e08a), HEX(0x3a2312), HEX(0x6a4222), HEX(0xa8743a)};
    const float a = swAng(f);
    Img over(NODE_W, NODE_H);
    reedClump(over, (float)NODE_AX - 0.f, (float)NODE_AY, 6, 14.f, 8.f, 2.5f, 0xB0E1u, a, 1.6f, GOLD, 2);
    static const Img ft = foot(0xB0E2u, 11.f, 2.6f);
    return composeFrame(ft, nullptr, &over, nullptr);
}

inline Img bogwort(int f) {
    const float a = swAng(f);
    Img base = foot(0xB06Au, 11.f, 2.6f);
    Img lv(NODE_W, NODE_H);
    // the rosette: seven broad leaves out of one point, the lower ones laid flat and the upper ones cupped
    struct L { float ang, len, wid; } Ls[] = {{3.30f, 10.f, 4.6f}, {-0.16f, 10.f, 4.6f}, {3.75f, 9.f, 4.2f}, {-0.60f, 9.f, 4.2f}, {4.15f, 8.f, 3.8f}, {-0.95f, 8.f, 3.8f}, {4.71f, 8.f, 3.6f}};
    for (const L& l : Ls) nd::leaf(lv, (float)NODE_AX, (float)NODE_AY - 1.f, l.ang, l.len, l.wid, LEAF, true);
    despeckle(lv, 1);
    for (int y = 0; y < NODE_H; y++) for (int x = 0; x < NODE_W; x++) if (cA(lv.get(x, y))) base.set(x, y, lv.get(x, y));
    outline(base, OUTL);
    Img over(NODE_W, NODE_H), fx(NODE_W, NODE_H);
    // three flower spikes: a thin stem and a spike of bells, 2 wide, shaded from the lit left to the dark right, that sways with it
    struct S { float x, h, lean, ph, amp; int n; } Ss[] = {{-1.5f, 17.f, -2.f, 0.f, 1.5f, 6}, {1.f, 20.f, 1.5f, 2.1f, 1.7f, 7}, {3.5f, 14.f, 3.f, 4.2f, 1.4f, 5}};
    for (const S& s : Ss) {
        int tx, ty;
        stem(over, (float)NODE_AX + s.x, (float)NODE_AY - 2.f, s.h, s.lean, a, s.ph, s.amp, tx, ty, STEM[1], STEM[2]);
        for (int k = 0; k < s.n; k++) {  // bells, from the top down; each pair a little off the stem's line
            const int by = ty + k, off = (k & 1) ? 1 : 0;
            const u32 L0 = k < 2 ? PUR[3] : PUR[2], R0 = k < 2 ? PUR[2] : PUR[1];
            over.set(tx - 1 + off, by, L0);
            over.set(tx + off, by, R0);
            if (k > 0 && k < s.n - 1) over.set(tx + 1 + off, by, PUR[0]);
        }
        const int g = (f + (int)(s.ph * 2.f)) % SW_FRAMES;  // a glint runs down the spike, bell by bell
        if (g < s.n) fx.set(tx - 1 + (g & 1 ? 1 : 0), ty + g, RGBA(255, 244, 255, 230));
    }
    return composeFrame(base, nullptr, &over, &fx);
}

inline Img nightshade(int f) {
    const float a = swAng(f);
    Img base = foot(0xB17Eu, 11.f, 2.6f);
    Img lv(NODE_W, NODE_H);
    struct L { float ang, len, wid; } Ls[] = {{3.40f, 9.f, 4.f}, {-0.26f, 9.f, 4.f}, {3.95f, 8.f, 3.6f}, {-0.80f, 8.f, 3.6f}, {4.45f, 7.f, 3.2f}};
    for (const L& l : Ls) nd::leaf(lv, (float)NODE_AX, (float)NODE_AY - 1.f, l.ang, l.len, l.wid, DLEAF, true);
    despeckle(lv, 1);
    for (int y = 0; y < NODE_H; y++) for (int x = 0; x < NODE_W; x++) if (cA(lv.get(x, y))) base.set(x, y, lv.get(x, y));
    outline(base, OUTL);
    Img over(NODE_W, NODE_H), fx(NODE_W, NODE_H);
    // three arching stems: each ends in a berry (3 x 3, lit upper left, a white glint) or a star flower
    struct S { float x, h, lean, ph; int kind; } Ss[] = {{-3.f, 13.f, -5.f, 0.f, 0}, {0.f, 18.f, 1.f, 1.7f, 1}, {3.f, 12.f, 6.f, 3.5f, 0}, {-1.f, 9.f, -2.f, 5.1f, 0}};
    int idx = 0;
    for (const S& s : Ss) {
        int tx, ty;
        stem(over, (float)NODE_AX + s.x, (float)NODE_AY - 2.f, s.h, s.lean, a, s.ph, 1.2f, tx, ty, STEM[0], STEM[1]);
        if (s.kind == 0) {  // a berry on a short drop, with two more on the same stalk
            for (int b = 0; b < 2; b++) {
                const int bx = tx + (b ? 2 : -1), by = ty + 1 + b * 3;
                over.set(bx, by, BER[2]); over.set(bx + 1, by, BER[1]); over.set(bx, by + 1, BER[1]); over.set(bx + 1, by + 1, BER[0]);
                if (b == 0) { over.set(bx + 2, by, BER[0]); over.set(bx + 1, by - 1, BER[1]); }
                const int g = (f + idx * 4 + b * 7) % SW_FRAMES;  // the glint takes each berry in turn
                over.set(bx, by, g < 3 ? RGBA(255, 255, 255, 255) : BER[2]);
                if (g == 1) fx.set(bx - 1, by - 1, RGBA(255, 255, 255, 170));
            }
        } else {  // a star flower: five petals round a yellow eye
            const u32 P0 = HEX(0xb892ee), P1 = HEX(0x8454c0), P2 = HEX(0x5a3490);
            over.set(tx, ty - 1, P0); over.set(tx - 1, ty, P0); over.set(tx + 1, ty, P1); over.set(tx - 1, ty + 1, P1); over.set(tx + 1, ty + 1, P2);
            over.set(tx, ty, HEX(0xf2c94c)); over.set(tx, ty + 1, HEX(0xd89a24));
            if ((f & 7) == 3) fx.set(tx, ty, RGBA(255, 250, 200, 200));
        }
        idx++;
    }
    return composeFrame(base, nullptr, &over, &fx);
}
}  // namespace nd

inline Img mkSwNodeFrame(int which, int f) { return which == 0 ? nd::reeds(f) : which == 1 ? nd::bogwort(f) : nd::nightshade(f); }

// ---------------------------------------------------------------- the swamp's moss bush: a mound of eight lumps (24 x 19, foot at 12,16), each lit on its upper left in flat
// bands, pale lichen dashes on the lit sides, dark pits, a dark rim under it; no outline blob. In motion (16 frames) it breathes: the top lumps rise and settle a pixel
// one after another (so the light bands shift across the mound), the lichen glints as the light catches it, and now and then a pale spore lifts off the top and drifts up.
constexpr int MOSSBUSH_W = 24, MOSSBUSH_H = 26, MOSSBUSH_AX = 12, MOSSBUSH_AY = 23, MOSSBUSH_PAD = 7;

inline Img mkMossBushFrame(int f) {
    static const u32 P[5] = {HEX(0x1e2a12), HEX(0x3f4f1c), HEX(0x5e7228), HEX(0x86993a), HEX(0xb4c460)};
    const unsigned seed = 0x305507u;
    const float a = swAng(f);
    Img im(24, 19);
    struct Lobe { float x, y, rx, ry, bias; } L[8] = {{4.6f, 11.f, 4.2f, 3.6f, 0.02f}, {8.6f, 8.8f, 4.6f, 4.2f, 0.08f}, {12.8f, 8.f, 4.8f, 4.4f, 0.12f}, {16.8f, 9.2f, 4.6f, 4.0f, -0.02f}, {19.8f, 11.4f, 4.0f, 3.5f, -0.06f}, {7.f, 12.6f, 4.6f, 3.2f, 0.0f}, {12.f, 12.8f, 5.2f, 3.2f, 0.03f}, {17.f, 12.8f, 4.8f, 3.2f, -0.03f}};
    // breathing: the top row of lumps rises 0 or 1 px on a wave that runs along the mound; the lower ones barely move
    for (int i = 0; i < 8; i++) {
        const float amp = i < 5 ? 0.85f : 0.35f;
        L[i].y -= std::max(0.f, amp * sinf(a - 0.75f * (float)i)) ;
    }
    int low[24];
    for (int x = 0; x < 24; x++) low[x] = -1;
    for (int y = 0; y < 19; y++)
        for (int x = 0; x < 24; x++) {
            int best = -1;
            float bd = 2.f, bnx = 0, bny = 0;
            for (int i = 0; i < 8; i++) {
                const float nx = (x + 0.5f - L[i].x) / L[i].rx, ny = (y + 0.5f - L[i].y) / L[i].ry, d = nx * nx + ny * ny;
                if (d <= 1.f && d < bd) { best = i; bd = d; bnx = nx; bny = ny; }
            }
            if (best < 0) continue;
            const float l = 0.52f - 0.64f * bnx - 0.80f * bny + L[best].bias - 0.08f * ((x - 12.f) / 12.f) - 0.14f * ((y - 10.f) / 8.f);
            int k = l < 0.20f ? 0 : l < 0.42f ? 1 : l < 0.66f ? 2 : l < 0.88f ? 3 : 4;
            if (k == 2 && (y & 1) == 0 && ((x + 3 * (y >> 1)) % 7) < 2 && hf((x + 3 * (y >> 1)) / 7, y >> 1, seed) < 0.6f) k = 1;  // dark pits, 2 px long
            if ((k == 3 || k == 4) && (y & 1) == 1 && ((x + 2 * (y >> 1)) % 6) < 2 && hf((x + 2 * (y >> 1)) / 6, y >> 1, seed + 3u) < 0.5f) im.set(x, y, HEX(0xdcdc98));  // lichen
            else im.set(x, y, P[k]);
            low[x] = std::max(low[x], y);
        }
    despeckle(im, 2);
    for (int x = 0; x < 24; x++)
        if (low[x] >= 0) im.set(x, low[x], P[0]);  // the dark rim under the mound
    softRim(im, HEX(0x151d0d), P[0]);
    // the lichen catches the light, three patches in turn: a brighter 2 px dash where it already is
    for (int g = 0; g < 3; g++) {
        if ((f + g * 5) % SW_FRAMES > 1) continue;
        int found = 0;
        for (int y = 0; y < 19 && !found; y++)
            for (int x = 3 + g * 6; x < 9 + g * 6 && x < 23; x++)
                if (im.get(x, y) == HEX(0xdcdc98) && im.get(x + 1, y) == HEX(0xdcdc98)) { im.set(x, y, HEX(0xfffbd0)); im.set(x + 1, y, HEX(0xfffbd0)); found = 1; break; }
    }
    Img base = padTop(im, MOSSBUSH_PAD), fx(MOSSBUSH_W, MOSSBUSH_H);
    // spores: three pale motes that lift off the top, waver as they rise and fade out, each on its own part of the loop
    for (int j = 0; j < 3; j++) {
        const float t = (float)((f + j * 5) % SW_FRAMES) / (float)SW_FRAMES;
        const int x = 7 + j * 5 + (int)lroundf(1.6f * sinf(6.2832f * t * 1.5f + (float)j * 2.1f)), y = MOSSBUSH_PAD + 4 - (int)lroundf(t * 13.f);
        const int al = (int)(230.f * sinf(3.1416f * t));
        if (al > 30) { fx.set(x, y, RGBA(228, 236, 150, al)); if (t < 0.7f) fx.set(x, y + 1, RGBA(200, 214, 120, al / 2)); }
    }
    return composeFrame(base, nullptr, nullptr, &fx);
}

// ---------------------------------------------------------------- bog amber: the ore rock (made by mkOreRock for the swamp's stone) with its amber alive: the resin takes a slow warm pulse
// (three flat steps), a pale glint sweeps across it from the upper left every loop, a couple of sparkle crosses wink on the facets, and tiny warm sparks drift up. (30 x 30 rock, foot at 15,27)
constexpr int AMBER_PAD = 11, AMBER_W = 30, AMBER_H = 41, AMBER_AX = 15, AMBER_AY = 27 + AMBER_PAD;

inline Img mkAmberFrame(const Img& rock, int f) {
    static const u32 AM[5] = {HEX(0x9c5d16), HEX(0xc9791c), HEX(0xf6b92e), HEX(0xffe27a), HEX(0xfffbe0)};
    const float a = swAng(f);
    const float pulse = 0.5f + 0.5f * sinf(a - 0.9f);
    const int step = (int)(pulse * 3.99f);  // 0..3
    static const float MIXK[4] = {0.f, 0.10f, 0.20f, 0.30f};
    Img im = rock;
    const float sweep = f <= 10 ? -5.f + (float)f * 5.2f : -999.f;  // the glint's position along x + 0.8 y; rests for the last five frames
    std::vector<std::pair<int, int>> amberPx;
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) {
            const u32 c = im.get(x, y);
            int tone = -1;
            for (int k = 0; k < 5; k++) if (c == AM[k]) tone = k;
            if (tone < 0) continue;
            amberPx.push_back({x, y});
            u32 o = c;
            if (tone >= 1 && tone <= 3) o = mixc(c, HEX(0xfff2b0), MIXK[step] * (tone == 3 ? 0.6f : 1.f));
            else if (tone == 0) o = mixc(c, HEX(0xe08a24), MIXK[step] * 0.6f);
            const float d = std::fabs((float)x + 0.8f * (float)y - sweep);
            if (tone >= 1 && d < 1.5f) o = AM[4];
            else if (tone >= 1 && d < 3.0f) o = tone >= 3 ? AM[4] : AM[3];
            im.set(x, y, o);
        }
    Img base = padTop(im, AMBER_PAD), fx(AMBER_W, AMBER_H);
    // sparkle crosses on two facets, winking in turn (3 frames each)
    static const int SP[2][2] = {{9, 9}, {19, 12}};
    for (int s = 0; s < 2; s++) {
        const int ph = (f + s * 8) % SW_FRAMES;
        if (ph > 2) continue;
        const int x = SP[s][0], y = SP[s][1] + AMBER_PAD, al = ph == 1 ? 255 : 150;
        fx.set(x, y, RGBA(255, 252, 224, al));
        if (ph == 1) { fx.set(x - 1, y, RGBA(255, 244, 190, 170)); fx.set(x + 1, y, RGBA(255, 244, 190, 170)); fx.set(x, y - 1, RGBA(255, 244, 190, 170)); fx.set(x, y + 1, RGBA(255, 244, 190, 170)); }
    }
    // warm sparks lifting off the top of the amber, two at a time
    for (int j = 0; j < 3; j++) {
        const float t = (float)((f + j * 5 + 2) % SW_FRAMES) / (float)SW_FRAMES;
        const int x = 10 + j * 4 + (int)lroundf(1.4f * sinf(6.2832f * t + (float)j * 1.9f)), y = AMBER_PAD + 6 - (int)lroundf(t * 15.f);
        const int al = (int)(210.f * sinf(3.1416f * t));
        if (al > 30) fx.set(x, y, RGBA(255, 206, 110, al));
    }
    return composeFrame(base, nullptr, nullptr, &fx);
}

}  // namespace swlm
