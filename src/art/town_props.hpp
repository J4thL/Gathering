// town_props.hpp - the town's street furniture at blacksmith level: the upgraded lamp, fence, bench, planter and well, and the new props - market
// stalls (produce, cloth, bakery), the notice board, a hay cart, crate and barrel stacks, a horse trough with its hitching post, the flagpole and
// strings of bunting - together with the animated pieces drawn over them (hems and hanging goods, steam, papers, water, banners, flags, bunting).
//
// All painted in code with the helpers of town_adv.hpp (hue-shifted ramps, textured materials, coloured contours).
// The old five keep their exact picture sizes and anchors, so their collision, shadows and lights do not move.
#pragma once
#include "art/town_adv.hpp"
#include "npcs/town_props_def.hpp"

namespace tprops {
using namespace tadv;

// a small shaded sphere: crisp light on the upper left, a dark rim on the lower right (fruit, onions, loaves)
inline void ball(Img& im, int cx, int cy, int r, u32 col) {
    const Ramp R = mkRamp(col);
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            const float d = std::sqrt((float)(x * x + y * y));
            if (d > (float)r + 0.35f) continue;
            float t = 0.52f - (float)(x + y) / (float)(r * 3 + 1) * 0.55f;
            if (d > (float)r - 0.9f) t -= 0.18f;
            im.set(cx + x, cy + y, tone(R, t));
        }
    im.set(cx - r / 2, cy - r / 2, mixc(R[4], HEX(0xffffff), 0.5f));
}
inline void slab(Img& im, int x0, int y0, int w, int h, const Ramp& R, uint32_t seed) { beam(im, x0, y0, w, h, R, seed); }

// ======================================================================= the upgraded old five (same sizes and anchors)
inline Img lamp() {  // 10 x 36, anchor (5, 35): a cast-iron lamp on a stone plinth, brass collars, a glazed lantern (the glass stays bright for the night glow)
    Img im(10, 36);
    const Ramp I = mkRamp(HEX(0x3a3d4c)), B = mkRamp(HEX(0xc9a042)), S = mkRamp(HEX(0x9a968f));
    for (int y = 11; y < 33; y++) { im.set(4, y, I[3]); im.set(5, y, I[1]); }
    for (int y : {13, 24}) for (int x = 3; x <= 6; x++) im.set(x, y, x < 5 ? B[3] : B[1]);
    for (int y = 29; y < 33; y++) for (int x = 3; x <= 6; x++) im.set(x, y, x == 3 ? I[3] : (x == 6 ? I[0] : I[2]));
    for (int y = 33; y < 36; y++) for (int x = 2; x <= 7; x++) im.set(x, y, y == 33 ? S[4] : (x == 2 ? S[3] : (x >= 6 ? S[0] : S[2])));
    for (int x = 1; x <= 8; x++) im.set(x, 35, S[0]);
    // the lantern: cap, glass, brass frame, foot
    im.rect(4, 0, 2, 1, B[4]);
    im.rect(3, 1, 4, 1, I[2]);
    im.rect(2, 2, 6, 1, I[1]);
    im.rect(1, 3, 8, 1, I[3]);
    for (int y = 4; y <= 8; y++) {
        im.set(1, y, y < 7 ? B[3] : B[2]);
        im.set(8, y, B[1]);
        for (int x = 2; x <= 7; x++) im.set(x, y, mixc(HEX(0xfff6d0), HEX(0xffd978), (float)(y - 4) / 5.f + (x > 5 ? 0.18f : 0.f)));
    }
    im.set(2, 4, HEX(0xffffff)); im.set(2, 5, HEX(0xfffbe8));
    im.rect(1, 9, 8, 1, B[2]);
    im.rect(2, 10, 6, 1, I[1]);
    im.rect(3, 11, 4, 1, I[2]);
    selOutline(im);
    return im;
}
inline Img fence() {  // 18 x 18, anchor (9, 16): weathered posts with pointed caps and two grained rails; tiles every 16 px
    Img im(18, 18);
    const Ramp W = mkRamp(HEX(0xa8723f));
    for (int rail : {5, 10}) {
        for (int x = 0; x < 18; x++)
            for (int y = 0; y < 3; y++) {
                float t = 0.46f + nz(x >> 1, y + rail, 91) * 0.10f;
                if (y == 0) t += 0.26f;
                if (y == 2) t -= 0.30f;
                if (nz(x, y + rail, 92) < 0.10f) t -= 0.12f;
                im.set(x, rail + y, tone(W, t));
            }
        for (int x : {6, 7}) im.set(x, rail + 1, W[0]);   // a knot in the rail
        im.set(15, rail, W[4]);
    }
    for (int px : {2, 11}) {
        for (int y = 2; y < 16; y++)
            for (int x = 0; x < 3; x++) {
                float t = 0.50f + nz(x + px, y >> 1, 93) * 0.08f;
                if (x == 0) t += 0.24f;
                if (x == 2) t -= 0.28f;
                if (y == 3) t += 0.12f;
                if (y > 13) t -= 0.16f;
                im.set(px + x, y, tone(W, t));
            }
        im.set(px + 1, 1, W[3]);   // the pointed cap
        im.set(px, 2, W[3]); im.set(px + 2, 2, W[1]);
        im.set(px + 1, 5, HEX(0x45424f)); im.set(px + 1, 10, HEX(0x45424f));   // the nails
        if (nz(px, 3, 94) < 0.8f) { im.set(px, 15, HEX(0x5f8a3a)); im.set(px + 1, 14, HEX(0x6fa046)); }   // moss at the foot
    }
    selOutline(im, 0.40f);
    return im;
}
inline Img bench() {  // 26 x 16, anchor (13, 14): a slatted park bench on cast-iron legs
    Img im(26, 16);
    const Ramp W = mkRamp(HEX(0xa86a3a)), I = mkRamp(HEX(0x3a3d4c));
    for (int side : {2, 21}) {   // the legs: iron scrolls
        for (int y = 3; y < 15; y++) { im.set(side, y, I[3]); im.set(side + 1, y, I[2]); im.set(side + 2, y, I[0]); }
        im.set(side - 1, 14, I[2]); im.set(side + 3, 14, I[1]); im.set(side - 1, 15, I[0]); im.set(side + 3, 15, I[0]);
        im.rect(side - 1, 8, 5, 2, I[2]);   // the arm rest
        im.set(side - 1, 8, I[3]);
    }
    for (int row = 0; row < 2; row++)   // the backrest: two slats
        for (int x = 3; x < 23; x++)
            for (int y = 0; y < 3; y++) {
                float t = 0.46f + nz(x >> 1, y + row * 5, 95) * 0.10f;
                if (y == 0) t += 0.28f;
                if (y == 2) t -= 0.30f;
                if (nz(x, y + row, 96) < 0.08f) t -= 0.12f;
                im.set(x, 1 + row * 4 + y, tone(W, t));
            }
    for (int row = 0; row < 2; row++)   // the seat: two planks seen from above and the front edge
        for (int x = 1; x < 25; x++) {
            const int y0 = 9 + row * 2;
            im.set(x, y0, tone(W, row ? 0.70f : 0.80f));
            im.set(x, y0 + 1, tone(W, row ? 0.30f : 0.20f));
        }
    for (int x = 1; x < 25; x++) im.set(x, 13, I[0]);   // a rail under the seat
    for (int x : {6, 12, 18}) { im.set(x, 1, I[1]); im.set(x, 5, I[1]); }   // bolts
    selOutline(im, 0.40f);
    return im;
}
inline Img planterBox() {  // 18 x 18, anchor (9, 16): a banded oak tub with soil; the plants are an animated overlay
    Img im(18, 18);
    const Ramp W = mkRamp(HEX(0x93603a)), I = mkRamp(HEX(0x4a4856));
    for (int y = 9; y < 17; y++)
        for (int x = 1; x < 17; x++) {
            float t = 0.48f + nz(x, y >> 2, 101) * 0.10f;
            if (x == 1 || x == 2) t += 0.22f;
            if (x >= 15) t -= 0.28f;
            if ((x - 1) % 4 == 0) t -= 0.14f;   // staves
            if (y == 9) t += 0.26f;
            if (y == 16) t -= 0.30f;
            im.set(x, y, tone(W, t));
        }
    for (int y : {11, 14}) for (int x = 1; x < 17; x++) im.set(x, y, x < 3 ? I[4] : (x > 14 ? I[0] : I[2]));   // iron bands
    for (int x = 2; x < 16; x++) { im.set(x, 8, mixc(HEX(0x4a3322), HEX(0x6a4a2e), nz(x, 0, 102))); im.set(x, 9, HEX(0x3a2616)); }   // soil
    selOutline(im, 0.40f);
    return im;
}
inline Img planterPlants(int f, int N) {   // the plants of a planter, swaying (frame f of N)
    Img im(18, 12);
    const Ramp L = mkRamp(HEX(0x4f9a52));
    const u32 fc[6] = {HEX(0xe8584f), HEX(0xf2c94c), HEX(0xf4f0ea), HEX(0x8f6fe0), HEX(0xe88ab8), HEX(0xf08a3a)};
    const float ph = 2.f * TADV_PI * (float)f / (float)N;
    for (int x = 2; x < 16; x++) {
        const int h = 3 + (int)(nz(x, 1, 111) * 5.f) + (std::abs(x - 9) < 4 ? 1 : 0);
        const int dx = (int)std::lround(0.9f * std::sin(ph + (float)x * 0.8f));
        for (int y = 0; y < h; y++) {
            const float k = (float)y / (float)h;
            im.set(x + (int)std::lround((float)dx * k), 10 - y, tone(L, 0.30f + nz(x, y, 112) * 0.45f + (x < 7 ? 0.08f : 0.f)));
        }
        if (nz(x, 2, 111) < 0.62f) {
            const u32 c = fc[hash2(x, 5, 113) % 6u];
            const int sx = x + dx;
            im.set(sx, 10 - h, c);
            im.set(sx + 1, 10 - h, shadeC(c, 0.82f));
            im.set(sx, 9 - h, mixc(c, HEX(0xffffff), 0.4f));
        }
    }
    selOutline(im, 0.40f);
    return im;
}
inline Img well() {  // 30 x 34, anchor (15, 31): a stone well under a shingled roof; the bucket on its rope is an animated overlay
    Img im(30, 34);
    const Ramp S = mkRamp(HEX(0x9a968f)), W = mkRamp(HEX(0x8a5a34)), R = mkRamp(HEX(0x9b5233));
    // the round stone curb, seen from the front
    for (int y = 17; y < 32; y++) {
        const float k = (float)(y - 17) / 14.f;
        const int hw = (int)std::lround(12.f - (k > 0.7f ? (k - 0.7f) * 14.f : 0.f));
        for (int x = 15 - hw; x < 15 + hw; x++) {
            const int row = (y - 17) / 3, ly = (y - 17) % 3;
            const int xs = x + (row & 1) * 3, lx = xs % 6;
            float t = 0.42f + nz(xs / 6, row, 121) * 0.28f;
            if (ly == 2) t = 0.12f;
            else if (lx == 5) t -= 0.22f;
            else if (ly == 0) t += 0.14f;
            t += (0.5f - (float)(x - (15 - hw)) / (float)(2 * hw)) * 0.30f;
            im.set(x, y, tone(S, t));
        }
    }
    for (int x = 3; x < 27; x++) { im.set(x, 16, S[4]); im.set(x, 17, S[3]); }   // the lit rim
    for (int y = 12; y < 17; y++) for (int x = 6; x < 24; x++) im.set(x, y, tone(mkRamp(HEX(0x1d2c3a)), 0.30f + (float)(y - 12) * 0.05f));   // the dark shaft and water below the roof
    for (int x = 8; x < 22; x++) im.set(x, 15, mixc(HEX(0x2f6a8a), HEX(0x4f9ab8), nz(x, 0, 122)));
    // posts, the roof, the winch
    beam(im, 4, 8, 3, 25, W, 123);
    beam(im, 23, 8, 3, 25, W, 124);
    for (int y = 0; y < 8; y++) {   // a gabled roof of shingles
        const int hw = 8 + y * 7 / 7;
        for (int x = 15 - hw - 1; x < 15 + hw + 1; x++) {
            const int row = y / 2, xs = x + (row & 1) * 3, lx = xs % 6;
            float t = 0.40f + nz(xs / 6, row, 125) * 0.30f;
            if (y % 2 == 0) t += 0.20f;
            if (lx == 0) t -= 0.18f;
            t += (0.5f - (float)(x - (15 - hw)) / (float)(2 * hw + 2)) * 0.2f;
            im.set(x, y + 1, tone(R, t));
        }
    }
    for (int x = 0; x < 30; x++) { im.set(x, 9, R[3]); im.set(x, 10, R[0]); }
    beam(im, 4, 12, 22, 2, W, 126);   // the cross beam the winch turns on
    for (int x = 7; x < 24; x++) im.set(x, 14, mixc(HEX(0x2a2347), HEX(0x4a3322), 0.5f));   // its shadow into the shaft
    im.rect(23, 12, 6, 1, HEX(0x6a6b78)); im.rect(28, 12, 1, 4, HEX(0x6a6b78)); im.set(28, 16, HEX(0xc9a042));   // the crank
    selOutline(im, 0.40f);
    return im;
}
inline Img wellBucket(int f, int N) {   // the bucket and rope, swinging a little and dripping now and then
    Img im(14, 20);
    const float a = 0.16f * std::sin(2.f * TADV_PI * (float)f / (float)N);
    for (int i = 0; i < 9; i++) im.set(7 + (int)std::lround(std::sin(a) * (float)i), 1 + i, HEX(0xcdb68a));
    const int bx = 7 + (int)std::lround(std::sin(a) * 9.f);
    for (int y = 0; y < 6; y++)
        for (int x = -3; x <= 3; x++) {
            const int hw = 3 - (y > 3 ? 1 : 0);
            if (std::abs(x) > hw) continue;
            u32 c = HEX(0x8a5a34);
            if (x == -hw) c = HEX(0xb07a45);
            if (x == hw) c = HEX(0x5a3a1e);
            if (y == 0) c = HEX(0xc99a5a);
            if (y == 2 || y == 4) c = x == -hw ? HEX(0x8a8b98) : (x == hw ? HEX(0x2f2e38) : HEX(0x55566a));
            im.set(bx + x, 10 + y, c);
        }
    if (f % 6 == 2) im.set(bx, 17 + (f / 6) % 2, HEX(0x6aa8c8));   // a drip
    selOutline(im, 0.35f);
    return im;
}

// ======================================================================= market stalls (56 x 56, anchor (28, 52); 3 x 2 tiles blocked)
constexpr u32 STALL_C1[4] = {0xd8443f, 0x3c6fb0, 0xe08a3a, 0x4a9a58};   // canopy stripes: produce, cloth, bakery, herbs
constexpr u32 STALL_C2[4] = {0xf4efe4, 0xf4efe4, 0xf8ecd0, 0xf0ecd4};
inline void stallCanopy(Img& im, int look) {
    const Ramp A = mkRamp(STALL_C1[look] | 0xff000000u), B = mkRamp(STALL_C2[look] | 0xff000000u);
    for (int y = 4; y <= 16; y++) {
        const int hw = 22 + (y - 4) * 5 / 12;
        for (int x = 28 - hw; x < 28 + hw; x++) {
            const int s = std::max(0, x - 1) / 6, lx = std::max(0, x - 1) % 6;
            const Ramp& R = (s & 1) ? B : A;
            float t = 0.56f + (float)(y - 4) * 0.004f;   // the canopy slopes towards us
            if (lx == 0) t += 0.12f;
            if (lx == 5) t -= 0.14f;
            if (y == 4) t += 0.2f;
            if (y >= 15) t -= 0.20f;
            if (nz(x, y, 131) < 0.04f) t -= 0.06f;
            t += (0.5f - (float)(x - (28 - hw)) / (float)(2 * hw)) * 0.12f;
            im.set(x, y, tone(R, t));
        }
    }
    for (int x = 5; x < 51; x++) { im.set(x, 3, HEX(0x5a3a22)); im.set(x, 2, HEX(0x8a5a34)); }   // the ridge pole
}
inline Img stall(int look) {
    Img im(56, 56);
    const Ramp wood = mkRamp(HEX(0x9a6638)), dark = mkRamp(HEX(0x5a3a22)), back = mkRamp(look == 1 ? HEX(0x3a4a6a) : look == 2 ? HEX(0x6a3a2a) : look == 3 ? HEX(0x2f4a3a) : HEX(0x4a3a2a));
    // the cloth wall at the back, with folds
    for (int y = 14; y < 45; y++)
        for (int x = 6; x < 50; x++) {
            float t = 0.34f + nz(x >> 1, y >> 2, 141) * 0.08f + ((x % 7) < 2 ? 0.07f : 0.f);
            t -= (float)(y - 14) * 0.002f;
            im.set(x, y, tone(back, t));
        }
    // the dark space under the counter, and what is stored there
    for (int y = 44; y < 52; y++) for (int x = 6; x < 50; x++) im.set(x, y, HEX(0x241a22));
    crate(im, 8, 51, 13, 8, wood, 142);
    barrel(im, 40, 51, 8, dark, 143);
    sack(im, 30, 51, 8, 6, look == 1 ? HEX(0xc9b88a) : HEX(0xd6c48f), 144);
    // posts and the counter
    beam(im, 3, 14, 3, 38, dark, 145);
    beam(im, 50, 14, 3, 38, dark, 146);
    planks(im, 5, 36, 46, 9, wood, 6, 147);
    darken(im, 5, 44, 46, 1, 0.6f, 0.1f);
    slab(im, 3, 33, 50, 3, mkRamp(HEX(0xb7824a)), 148);   // the counter top, lit
    for (int x : {9, 17, 25, 33, 41, 47}) im.set(x, 40, HEX(0x45424f));
    // goods
    if (look == 0) {   // produce
        const u32 ap[3] = {0xd8443f, 0xe85a40, 0xf2a233};
        const int pos[6][2] = {{10, 31}, {14, 31}, {18, 31}, {12, 28}, {16, 28}, {14, 25}};
        for (int i = 0; i < 6; i++) ball(im, pos[i][0], pos[i][1], 2, 0xff000000u | ap[i % 3]);
        ball(im, 26, 30, 3, HEX(0x7fbf5a)); ball(im, 32, 30, 3, HEX(0x93d05f)); ball(im, 29, 26, 3, HEX(0x6aae4e));
        for (int y = 28; y < 33; y++) for (int x = 36; x < 47; x++) im.set(x, y, tone(mkRamp(HEX(0xb08850)), 0.40f + ((x + y) % 2 ? 0.1f : 0.f) + (y == 28 ? 0.2f : 0.f)));   // the basket
        for (int i = 0; i < 6; i++) { im.set(37 + i * 2, 27, HEX(0xf08a3a)); im.set(37 + i * 2, 26, HEX(0x6aae4e)); im.set(38 + i * 2, 27, HEX(0xd8702a)); }
        ball(im, 45, 31, 3, HEX(0xe8832a));
        im.set(45, 27, HEX(0x4f7a2a));
        slab(im, 17, 37, 22, 7, mkRamp(HEX(0x2d3a36)), 149);   // the chalk board
        im.text(19, 39, "FRESH", HEX(0xf4efe4));
    } else if (look == 1) {   // cloth
        const u32 cl[5] = {0xc8453f, 0x3c7ac0, 0xe8c24a, 0x4fa05a, 0x9a5ab0};
        for (int i = 0; i < 4; i++) { const Ramp C = mkRamp(0xff000000u | cl[i]); for (int y = 0; y < 3; y++) for (int x = 0; x < 13; x++) im.set(8 + x + (i & 1), 31 - i * 3 + y, tone(C, y == 0 ? 0.80f : (y == 2 ? 0.26f : 0.50f))); }
        for (int i = 0; i < 3; i++) { const Ramp C = mkRamp(0xff000000u | cl[(i + 2) % 5]); for (int y = 0; y < 3; y++) for (int x = 0; x < 11; x++) im.set(24 + x - (i & 1), 31 - i * 3 + y, tone(C, y == 0 ? 0.80f : (y == 2 ? 0.26f : 0.50f))); }
        for (int i = 0; i < 4; i++) {   // bolts of fabric standing in a barrel
            const Ramp C = mkRamp(0xff000000u | cl[(i * 2 + 1) % 5]);
            for (int y = 0; y < 11; y++) for (int x = 0; x < 3; x++) im.set(38 + i * 3 - (i & 1), 21 + y + (i & 1) * 2, tone(C, 0.34f + (float)x * 0.18f + (((y + i) % 4) == 0 ? 0.12f : 0.f)));
        }
        barrel(im, 43, 33, 7, dark, 150);
        im.rect(9, 31 - 12 - 1, 2, 1, HEX(0xc8ced8));   // a pair of shears on the stack
        slab(im, 17, 37, 22, 7, mkRamp(HEX(0x2d3a4a)), 151);
        im.text(19, 39, "CLOTH", HEX(0xf4efe4));
    } else if (look == 2) {   // bakery
        slab(im, 7, 31, 20, 2, mkRamp(HEX(0xb7824a)), 152);
        for (int i = 0; i < 4; i++) {   // round loaves, scored
            const int cx = 10 + i * 5;
            ball(im, cx, 28, 3, HEX(0xc88a44));
            im.set(cx - 1, 27, HEX(0xe8b870)); im.set(cx, 28, HEX(0xe8b870)); im.set(cx + 1, 29, HEX(0xe8b870));
        }
        for (int y = 27; y < 33; y++) for (int x = 29; x < 38; x++) im.set(x, y, tone(mkRamp(HEX(0xb08850)), 0.36f + ((x + y) % 2 ? 0.1f : 0.f) + (y == 27 ? 0.2f : 0.f)));   // a basket of baguettes
        for (int i = 0; i < 4; i++) for (int k = 0; k < 8; k++) { im.set(30 + i * 2 + k / 3, 26 - k, HEX(0xd69a52)); im.set(31 + i * 2 + k / 3, 26 - k, HEX(0xb87a38)); }
        for (int pie = 0; pie < 2; pie++) {   // two pies with a lattice crust
            const int px = 41 + pie * 7;
            for (int y = -3; y <= 3; y++) for (int x = -4; x <= 4; x++) {
                if (x * x / 16.f + y * y / 9.f > 1.f) continue;
                u32 c = tone(mkRamp(HEX(0xd69a52)), 0.55f - (float)(x + y) * 0.02f);
                if (((x + y) & 3) == 0) c = tone(mkRamp(HEX(0xa86a2a)), 0.4f);
                im.set(px + x, 29 + y, c);
            }
        }
        slab(im, 17, 37, 22, 7, mkRamp(HEX(0x3a2d2a)), 153);
        im.text(19, 39, "BREAD", HEX(0xf4efe4));
    } else {   // herbs and potions: two shelves of bottles, a mortar and a jar of leaves
        for (int shelf = 0; shelf < 2; shelf++) {
            const int y = 22 + shelf * 7;
            slab(im, 7, y + 5, 42, 2, mkRamp(HEX(0x8a5a34)), 154 + (uint32_t)shelf);
            static const u32 gl[6] = {0xd8443f, 0x3c7ac0, 0x4fa05a, 0xe8a23a, 0x9a5ab0, 0x5ac0c8};
            for (int i = 0; i < 8; i++) {
                const int bx = 9 + i * 5 + (shelf ? 2 : 0);
                const Ramp C = mkRamp(0xff000000u | gl[(i * 2 + shelf * 3) % 6]);
                for (int yy = 0; yy < 5; yy++) for (int xx = 0; xx < 3; xx++) { float t = 0.50f + (xx == 0 ? 0.25f : (xx == 2 ? -0.25f : 0.f)); if (yy == 0) t += 0.1f; im.set(bx + xx, y + yy, tone(C, t)); }
                im.set(bx + 1, y - 1, HEX(0xc8a070)); im.set(bx + 1, y - 2, HEX(0xe8e0d0));   // neck and cork
                im.set(bx, y + 1, HEX(0xffffff));
            }
        }
        for (int y = 0; y < 5; y++) for (int x = 0; x < 8; x++) { const int hw = 4 - (y > 3 ? 1 : 0); if (std::abs(x - 4) > hw - (y == 0 ? 0 : 0)) continue; im.set(38 + x, 28 + y, tone(mkRamp(HEX(0x9a968f)), 0.55f - (float)(x - 4) * 0.05f - (y == 4 ? 0.2f : 0.f))); }   // a mortar
        im.set(41, 27, HEX(0xe8e0d0)); im.set(42, 26, HEX(0xe8e0d0));
        slab(im, 17, 37, 22, 7, mkRamp(HEX(0x24382d)), 156);
        im.text(19, 39, "HERBS", HEX(0xf4efe4));
    }
    // the canopy last: it throws a shadow on the goods under it
    darken(im, 6, 17, 44, 8, 0.78f, 0.12f);
    stallCanopy(im, look);
    for (int x = 1; x < 55; x++) for (int y = 17; y < 19; y++) { const u32 c = im.get(x, y); if (!cA(c)) im.set(x, y, 0); }
    selOutline(im, 0.38f);
    richen(im);
    return im;
}
inline Img stallStrings(int look, int f, int N) {   // goods hanging from the canopy, swaying (garlic and onions / pretzels); cloth drapes flutter instead
    const float ph = 2.f * TADV_PI * (float)f / (float)N;
    Img im(56, 34);
    if (look == 1) {   // two lengths of printed cloth hanging from the pole
        for (int d = 0; d < 2; d++) {
            const int x0 = d ? 40 : 7, len = 26;
            for (int y = 0; y < len; y++) {
                const float k = (float)y / (float)len;
                const int dx = (int)std::lround((1.4f * std::sin(ph + (float)y * 0.28f + d * 1.7f)) * (0.2f + 0.8f * k));
                for (int x = 0; x < 9; x++) {
                    const int s = (x + y / 3) % 6;
                    u32 c = d ? (s < 3 ? HEX(0xc8453f) : HEX(0xf4efe4)) : (s < 3 ? HEX(0x3c7ac0) : HEX(0xe8c24a));
                    if (x == 0) c = shadeC(c, 1.15f);
                    if (x >= 7) c = shadeC(c, 0.78f);
                    if (y >= len - 2) c = shadeC(c, 0.8f);
                    im.set(x0 + x + dx, 4 + y, c);
                }
            }
        }
    } else {
        const int xs[3] = {look == 0 ? 12 : 14, 28, look == 0 ? 44 : 41};
        for (int i = 0; i < 3; i++) {
            const int dx = (int)std::lround(1.2f * std::sin(ph + (float)i * 2.1f));
            for (int k = 0; k < 8; k++) {   // the string
                const float sx = (float)xs[i] + (float)dx * (float)k / 8.f;
                im.set((int)std::lround(sx), 4 + k, HEX(0xcdb68a));
                if (look == 0) {   // garlic / onion bulbs along the string
                    if (k % 3 == 2) { im.set((int)std::lround(sx) - 1, 5 + k, HEX(0xf2e8d0)); im.set((int)std::lround(sx), 5 + k, HEX(0xe8dcc0)); im.set((int)std::lround(sx) + 1, 5 + k, HEX(0xc8b890)); im.set((int)std::lround(sx), 4 + k, HEX(0xf8f2e2)); }
                }
            }
            if (look == 2) {   // a pretzel
                const int px = xs[i] + dx;
                for (int a = 0; a < 10; a++) { const float t = (float)a / 10.f * 2.f * TADV_PI; im.set(px + (int)std::lround(std::cos(t) * 2.6f), 15 + (int)std::lround(std::sin(t) * 2.f), a < 5 ? HEX(0xd69a52) : HEX(0xa86a2a)); }
                im.set(px, 15, HEX(0xa86a2a));
            } else if (look == 3) {   // bunches of dried herbs, lavender and sage
                static const u32 hc[3] = {0x6aa060, 0x8a7ab8, 0x8aa070};
                for (int y = 0; y < 9; y++) for (int x = -1 - y / 4; x <= 1 + y / 4; x++) im.set(xs[i] + dx + x, 12 + y, tone(mkRamp(0xff000000u | hc[i]), 0.30f + nz(x + i, y, 162) * 0.45f));
            } else if (look == 0 && i == 1) {   // a bunch of dried herbs
                for (int y = 0; y < 6; y++) for (int x = -1; x <= 1; x++) im.set(xs[i] + dx + x, 13 + y, tone(mkRamp(HEX(0x6a8a4a)), 0.35f + nz(x, y, 161) * 0.4f));
            }
        }
    }
    selOutline(im, 0.38f);
    return im;
}
inline Img steamFrame(int f, int N) {   // warm steam rising from the pies
    Img im(24, 20);
    for (int j = 0; j < 4; j++) {
        const float t = std::fmod((float)(f + j * N / 4) / (float)N, 1.f);
        const int x = 5 + (j & 1) * 11 + (int)std::lround(std::sin(t * 6.28f + (float)j) * 1.6f), y = 17 - (int)(t * 16.f);
        const int a = (int)(150.f * (1.f - t) * (t < 0.15f ? t / 0.15f : 1.f));
        const u32 c = RGBA(244, 240, 232, a);
        im.set(x, y, c); im.set(x + 1, y, c);
        if (t < 0.75f) { im.set(x, y + 1, RGBA(244, 240, 232, a / 2)); im.set(x - 1, y, RGBA(244, 240, 232, a / 2)); }
    }
    return im;
}

// ======================================================================= the notice board (32 x 37, anchor (16, 34))
inline Img notice() {
    Img im(32, 37);
    const Ramp W = mkRamp(HEX(0x8a5a34)), D = mkRamp(HEX(0x4a3322)), R = mkRamp(HEX(0x7a4a3a));
    beam(im, 3, 8, 3, 27, W, 171);
    beam(im, 26, 8, 3, 27, W, 172);
    for (int y = 0; y < 8; y++) {   // a little shingled roof
        const int hw = 8 + y * 8 / 7;
        for (int x = 16 - hw; x < 16 + hw; x++) {
            const int row = y / 2, xs = x + (row & 1) * 2, lx = xs % 5;
            float t = 0.40f + nz(xs / 5, row, 173) * 0.30f;
            if (y % 2 == 0) t += 0.2f;
            if (lx == 0) t -= 0.16f;
            t += (0.5f - (float)(x - (16 - hw)) / (float)(2 * hw)) * 0.2f;
            im.set(x, y + 1, tone(R, t));
        }
    }
    for (int x = 0; x < 32; x++) { im.set(x, 9, R[3]); im.set(x, 10, R[0]); }
    // the board: dark planks in a frame, and the header "ORDERS"
    for (int y = 11; y < 31; y++) for (int x = 5; x < 27; x++) {
        float t = 0.30f + nz(x >> 1, y >> 3, 174) * 0.08f + (((x - 5) % 5) == 0 ? -0.1f : 0.f);
        if (y == 11) t -= 0.12f;
        im.set(x, y, tone(D, t));
    }
    for (int x = 4; x < 28; x++) { im.set(x, 11, W[4]); im.set(x, 12, W[2]); im.set(x, 30, W[0]); }
    im.text(5, 13, "ORDERS", HEX(0xf2d27a));
    // pinned notes
    struct N { int x, y, w, h; u32 c; };
    const N notes[] = {{6, 19, 6, 8, 0xe8d8b0}, {13, 18, 7, 6, 0xf2e6a0}, {21, 19, 5, 9, 0xe8d8b0}, {13, 25, 6, 4, 0xa8c8e0}, {6, 28, 0, 0, 0}};
    for (const N& n : notes) {
        if (!n.w) continue;
        const Ramp C = mkRamp(0xff000000u | n.c);
        for (int y = 0; y < n.h; y++) for (int x = 0; x < n.w; x++) im.set(n.x + x, n.y + y, tone(C, y == 0 ? 0.78f : (x == n.w - 1 ? 0.34f : 0.55f) + nz(x, y, 175) * 0.04f));
        for (int y = 2; y < n.h - 1; y += 2) for (int x = 1; x < n.w - 1; x++) if (nz(x, y, 176) < 0.75f) im.set(n.x + x, n.y + y, HEX(0x5a4a3a));   // scribble
        im.set(n.x + n.w / 2, n.y, HEX(0xe8584f));   // the pin
    }
    // a hanging lantern on the right post
    for (int y = 0; y < 3; y++) im.set(30, 13 + y, HEX(0x45424f));
    for (int y = 0; y < 5; y++) for (int x = 0; x < 3; x++) im.set(29 + x, 16 + y, x != 1 ? HEX(0x2b2a36) : mixc(HEX(0xffe08a), HEX(0xfff6c8), (float)y / 4.f));
    for (int x = 27; x < 31; x++) im.set(x, 13, HEX(0x45424f));
    stoneRows(im, 1, 33, 30, 4, mkRamp(HEX(0x9a968f)), 177, 2);
    selOutline(im, 0.38f);
    richen(im);
    return im;
}
inline Img noticePaper(int which, int f, int N) {   // a note's lower corner curling in the wind
    Img im(8, 10);
    const float ph = 2.f * TADV_PI * (float)f / (float)N + (float)which * 1.9f;
    const int curl = (int)std::lround(1.5f + 1.5f * std::sin(ph));
    for (int y = 0; y < 6; y++) for (int x = 0; x < 6; x++) {
        const int lift = (y >= 4 && x >= 3) ? curl * (y - 3) / 2 : 0;
        im.set(1 + x - lift / 2, 2 + y - lift, y >= 4 && x >= 3 ? HEX(0xf4ecd0) : HEX(0xe8d8b0));
    }
    selOutline(im, 0.45f);
    return im;
}

// ======================================================================= the hay cart (56 x 40, anchor (28, 36))
inline Img cart() {
    Img im(56, 40);
    const Ramp W = mkRamp(HEX(0x93613a)), D = mkRamp(HEX(0x5a3a22)), I = mkRamp(HEX(0x4a4856)), H = mkRamp(HEX(0xd8b64a));
    // the far wheel, mostly hidden
    // two shafts out to the left, resting on the ground
    for (int i = 0; i < 16; i++) { im.set(1 + i, 31 - i / 4, W[i % 3 == 0 ? 3 : 2]); im.set(1 + i, 32 - i / 4, W[1]); }
    im.rect(4, 32, 2, 4, D[2]);   // the prop that holds the shafts up
    // the cart bed: a planked box
    for (int y = 16; y < 30; y++) for (int x = 14; x < 52; x++) {
        float t = 0.46f + nz(x >> 1, y, 181) * 0.08f;
        if (((x - 14) % 6) == 0) t -= 0.15f;
        if (y == 16) t += 0.28f;
        if (y == 29) t -= 0.30f;
        if (x == 14) t += 0.15f;
        if (x == 51) t -= 0.25f;
        im.set(x, y, tone(W, t));
    }
    for (int y : {19, 26}) for (int x = 14; x < 52; x++) im.set(x, y, tone(D, 0.30f));   // the rails of the bed
    for (int x : {14, 51}) for (int y = 16; y < 30; y++) im.set(x, y, tone(I, 0.4f));   // iron corners
    // the load: hay bales with binding twine, sacks, a pumpkin
    for (int b = 0; b < 3; b++) {
        const int bx = 16 + b * 11, by = 4 + (b == 1 ? 0 : 3);
        for (int y = 0; y < 13 - (b == 1 ? 0 : 3); y++) for (int x = 0; x < 11; x++) {
            float t = 0.50f + nz(x, y, 182 + (uint32_t)b) * 0.22f;
            if (y == 0) t += 0.2f;
            if (x == 0) t += 0.12f;
            if (x == 10 || y == 12 - (b == 1 ? 0 : 3)) t -= 0.28f;
            if ((x + y * 2 + b) % 5 == 0 && nz(x, y, 183) < 0.5f) t += 0.18f;   // straw
            im.set(bx + x, by + y, tone(H, t));
        }
        for (int y = 0; y < 13 - (b == 1 ? 0 : 3); y++) { im.set(bx + 3, by + y, HEX(0x6a5a2a)); im.set(bx + 7, by + y, HEX(0x6a5a2a)); }
    }
    sack(im, 47, 17, 8, 7, HEX(0xd6c48f), 184);
    ball(im, 22, 3, 3, HEX(0xe8832a));
    // the near wheel: spokes, a rim shod with iron, a hub
    const int wx = 38, wy = 28, wr = 9;
    for (int y = -wr; y <= wr; y++) for (int x = -wr; x <= wr; x++) {
        const float d = std::sqrt((float)(x * x + y * y));
        if (d > (float)wr + 0.4f) continue;
        u32 c = 0;
        if (d > wr - 1.6f) c = x + y < 0 ? I[3] : I[1];
        else if (d > wr - 3.2f) c = x + y < 0 ? W[3] : W[1];
        else {
            const float a = std::atan2((float)y, (float)x);
            const float sp = std::fabs(std::sin(a * 4.f));
            if (sp < 0.30f || d < 2.4f) c = d < 1.6f ? I[4] : (x + y < 0 ? W[3] : W[2]);
        }
        if (c) im.set(wx + x, wy + y, c);
    }
    im.set(wx, wy, HEX(0xc9a042));
    for (int x = 0; x < 20; x++) darken(im, 14 + x, 37, 1, 1, 0.8f);
    selOutline(im, 0.38f);
    richen(im);
    return im;
}

// ======================================================================= crate / barrel stacks (34 x 36, anchor (17, 34))
inline Img stack(int look) {
    Img im(34, 36);
    const Ramp W = mkRamp(HEX(0xb7854a)), D = mkRamp(HEX(0x7a5230));
    if (look == 0) {   // two crates and one on top, a barrel and a sack
        crate(im, 2, 34, 14, 11, W, 191);
        crate(im, 17, 34, 14, 11, mkRamp(HEX(0xa8763f)), 192);
        crate(im, 6, 23, 13, 10, mkRamp(HEX(0xc4925a)), 193);
        const u32 ap[3] = {0xd8443f, 0xf2a233, 0x93d05f};
        for (int i = 0; i < 4; i++) ball(im, 8 + i * 3, 13 + (i & 1), 2, 0xff000000u | ap[i % 3]);   // apples on the top crate
        for (int x = 0; x < 11; x++) im.set(7 + x, 15, tone(W, 0.8f));
        barrel(im, 27, 22, 11, D, 194);
        sack(im, 27, 12, 7, 6, HEX(0xd6c48f), 195);
    } else if (look == 1) {   // three barrels, a coil of rope and a bucket
        barrel(im, 9, 34, 15, D, 196);
        barrel(im, 24, 34, 15, mkRamp(HEX(0x93613a)), 197);
        barrel(im, 16, 20, 14, mkRamp(HEX(0x8a5a34)), 198);
        for (int a = 0; a < 3; a++) for (int i = 0; i < 12; i++) { const float t = (float)i / 12.f * 6.28f; im.set(29 + (int)std::lround(std::cos(t) * (3.f + a * 0.8f)), 31 + (int)std::lround(std::sin(t) * (1.5f + a * 0.5f)), a == 1 ? HEX(0xb89a62) : HEX(0xd2b678)); }
    } else {   // a pyramid of sacks, a broom and a small crate
        const u32 col[3] = {0xd6c48f, 0xc9b27a, 0xe0d0a0};
        sack(im, 9, 34, 11, 9, 0xff000000u | col[0], 199);
        sack(im, 21, 34, 11, 9, 0xff000000u | col[1], 200);
        sack(im, 15, 25, 11, 9, 0xff000000u | col[2], 201);
        crate(im, 24, 33, 9, 8, W, 202);
        for (int y = 0; y < 22; y++) im.set(4, 12 + y, HEX(0x9a7040));   // a broom against the sacks
        for (int y = 0; y < 5; y++) for (int x = -2; x <= 2; x++) im.set(4 + x, 29 + y, (x + y) & 1 ? HEX(0xd9b24a) : HEX(0xb58a30));
    }
    selOutline(im, 0.38f);
    richen(im);
    return im;
}

// ======================================================================= the trough and hitching post (50 x 28, anchor (25, 25))
inline Img trough() {
    Img im(50, 28);
    const Ramp W = mkRamp(HEX(0x8a5a34)), D = mkRamp(HEX(0x5a3a22)), I = mkRamp(HEX(0x4a4856));
    for (int x : {5, 33}) for (int y = 16; y < 26; y++) { im.set(x, y, D[3]); im.set(x + 1, y, D[2]); im.set(x + 2, y, D[0]); }   // the trestles
    for (int y = 7; y < 17; y++) for (int x = 2; x < 40; x++) {   // the trough's front: planks with iron bands
        float t = 0.46f + nz(x >> 1, y, 211) * 0.10f;
        if (((x - 2) % 6) == 0) t -= 0.14f;
        if (y == 7) t += 0.26f;
        if (y == 16) t -= 0.30f;
        if (x == 2) t += 0.16f;
        if (x == 39) t -= 0.26f;
        im.set(x, y, tone(W, t));
    }
    for (int x : {8, 21, 34}) for (int y = 7; y < 17; y++) { im.set(x, y, I[3]); im.set(x + 1, y, I[1]); }
    for (int y = 4; y < 8; y++) for (int x = 3; x < 39; x++) {   // the water seen over the rim (the ripples are an overlay)
        const float t = (float)(y - 4) / 3.f;
        im.set(x, y, mixc(HEX(0x7fc4e0), HEX(0x2f6f96), t));
    }
    for (int x = 2; x < 40; x++) { im.set(x, 3, W[4]); im.set(x, 4, W[2]); }   // the back rim
    for (int y = 3; y < 8; y++) { im.set(2, y, W[3]); im.set(39, y, W[1]); }
    // the hitching post with a ring and a rope
    beam(im, 44, 2, 3, 24, D, 212);
    for (int x = 43; x < 48; x++) im.set(x, 2, D[4]);
    for (int a = 0; a < 10; a++) { const float t = (float)a / 10.f * 6.28f; im.set(45 + (int)std::lround(std::cos(t) * 2.3f), 9 + (int)std::lround(std::sin(t) * 2.8f), I[a < 5 ? 4 : 1]); }
    for (int i = 0; i < 9; i++) im.set(44 - i / 2, 11 + i / 2, i % 2 ? HEX(0xb89a62) : HEX(0xcdb68a));
    selOutline(im, 0.38f);
    richen(im);
    return im;
}
inline Img waterFrame(int f, int N) {   // glints and ripples sliding over the trough's water
    Img im(36, 4);
    for (int g = 0; g < 5; g++) {
        const float t = std::fmod((float)(f + g * N / 5) / (float)N, 1.f);
        const int x = (int)(t * 34.f);
        const int y = (g * 3) % 4;
        im.set(x, y, HEX(0xe8f6fc)); im.set(x + 1, y, HEX(0xc4e8f4));
        if (t > 0.3f) im.set(x + 4, (y + 1) % 4, mixc(HEX(0x7fc4e0), HEX(0xffffff), 0.5f));
    }
    return im;
}

// ======================================================================= the flagpole (26 x 90, anchor (13, 86))
inline Img flagpole() {
    Img im(26, 90);
    const Ramp S = mkRamp(HEX(0x9a968f)), B = mkRamp(HEX(0xc9a042));
    for (int y = 6; y < 82; y++) { im.set(12, y, HEX(0xe8e4dc)); im.set(13, y, HEX(0x9a968f)); }
    for (int y : {20, 44, 70}) for (int x = 11; x <= 14; x++) im.set(x, y, x < 13 ? B[3] : B[1]);   // brass collars
    ball(im, 12, 4, 3, HEX(0xe8c24a));
    for (int x = 12; x < 22; x++) im.set(x, 26, HEX(0x6a4a2a));   // the yard the banner hangs from
    stoneRows(im, 5, 80, 16, 8, S, 221, 3);
    for (int y = 80; y < 88; y++) for (int x = 3; x < 5; x++) im.set(x, y, S[3]);
    selOutline(im, 0.38f);
    richen(im);
    return im;
}
inline Img bannerFrame(int f, int N) {   // the town banner, a red swallow-tail with a gold sun, waving
    Img im(22, 34);
    const float ph = 2.f * TADV_PI * (float)f / (float)N;
    for (int x = 0; x < 17; x++) {
        const float k = (float)x / 16.f;
        const int dy = (int)std::lround(1.6f * std::sin(ph - k * 3.4f) * k);
        const int len = 24 - (int)(k * 5.f);
        for (int y = 0; y < len; y++) {
            const bool notch = x > 8 && y > len - 1 - (x - 8) * 2 / 2 + 0 && y > len - 7;
            if (notch && (x > 10)) continue;
            float t = 0.48f + (nz(x, y, 231) - 0.5f) * 0.06f;
            if (y == 0) t += 0.2f;
            if (x == 16) t -= 0.0f;
            t += 0.12f * std::sin(ph - k * 3.4f + (float)y * 0.05f) * k;
            u32 c = tone(mkRamp(HEX(0xc8383a)), t);
            const float dx = (float)x - 6.f, dyy = (float)y - 9.f;
            const float d = std::sqrt(dx * dx + dyy * dyy);
            if (d < 3.4f) c = tone(mkRamp(HEX(0xe8c24a)), 0.58f - (dx + dyy) * 0.03f);
            else if (d < 4.6f && ((int)std::lround(std::atan2(dyy, dx) * 4.f) & 1)) c = tone(mkRamp(HEX(0xe8c24a)), 0.5f);   // rays
            im.set(1 + x, 1 + y + dy, c);
        }
    }
    selOutline(im, 0.38f);
    return im;
}

// ======================================================================= bunting (98 / 146 x 22): the rope is the picture, the flags are the animated overlay
inline int buntSag(int w) { return w > 120 ? 11 : 8; }
inline Img buntingRope(int w) {
    Img im(w, 22);
    const int sag = buntSag(w);
    for (int x = 0; x < w; x++) {
        const float t = (float)x / (float)(w - 1);
        im.set(x, 1 + (int)std::lround((float)sag * 4.f * t * (1.f - t)), x % 4 < 2 ? HEX(0x6a4a2a) : HEX(0x8a6a3a));
    }
    return im;
}
inline Img buntingFlags(int w, int f, int N) {
    Img im(w, 22);
    const int sag = buntSag(w);
    const float ph = 2.f * TADV_PI * (float)f / (float)N;
    static const u32 cols[5] = {0xd8443f, 0xf2c94c, 0x3c7ac0, 0x4fa05a, 0xf4efe4};
    for (int fl = 0, x0 = 5; x0 < w - 6; x0 += 8, fl++) {
        const float t = (float)(x0 + 3) / (float)(w - 1);
        const int ry = 1 + (int)std::lround((float)sag * 4.f * t * (1.f - t));
        const Ramp C = mkRamp(0xff000000u | cols[fl % 5]);
        const float wob = std::sin(ph + (float)fl * 1.3f);
        for (int y = 0; y < 8; y++) {
            const int hw = 3 - y * 3 / 8;
            const int dx = (int)std::lround(wob * (float)y * 0.18f);
            for (int x = -hw; x <= hw; x++) {
                float tt = 0.52f + (x < 0 ? 0.12f : -0.1f) - (float)y * 0.02f;
                if (y == 0) tt += 0.16f;
                im.set(x0 + 3 + x + dx, ry + 1 + y, tone(C, tt));
            }
        }
    }
    selOutline(im, 0.38f);
    return im;
}

// ======================================================================= hedges (18 x 18, anchor (9, 16)): clipped box with a bumpy top; tiles every 16 px
inline Img hedge(int look) {
    Img im(18, 18);
    const Ramp L = mkRamp(HEX(0x3f8a42));
    auto topY = [](int x) { return 3 + (int)std::lround(1.3f * std::sin((float)x * 6.2832f / 8.f) + 0.9f * std::sin((float)x * 6.2832f / 16.f + 1.f)); };
    for (int x = 0; x < 18; x++)
        for (int y = topY(x % 16); y < 16; y++) {
            float t = 0.46f + nz(x % 16, y, 301) * 0.34f;
            if (y <= topY(x % 16) + 1) t += 0.22f;
            if (y >= 13) t -= 0.30f;
            if (y >= 15) t -= 0.12f;
            if (nz((x % 16) >> 1, y >> 1, 302) < 0.18f) t -= 0.14f;   // leaf clumps
            if (nz(x % 16, y, 303) < 0.06f) t += 0.14f;
            im.set(x, y, tone(L, t));
        }
    if (look == 1) {   // flowering: white and pink blossoms and a few berries
        static const u32 bl[4] = {0xf4efe6, 0xf08ab0, 0xf4efe6, 0xe8584f};
        for (int i = 0; i < 9; i++) {
            const int x = (int)(nz(i, 1, 304) * 16.f), y = 5 + (int)(nz(i, 2, 304) * 8.f);
            if (y < topY(x) + 1) continue;
            im.set(x, y, bl[i % 4]);
            if (i % 2 == 0) im.set(x + 1, y, shadeC(bl[i % 4], 0.85f));
        }
    }
    selOutline(im, 0.42f);
    return im;
}

// ======================================================================= the flower bed (34 x 18, anchor (17, 16)): a stone kerb round the soil; the flowers are animated
inline Img bed() {
    Img im(34, 18);
    const Ramp S = mkRamp(HEX(0x9a968f));
    for (int y = 8; y < 17; y++)
        for (int x = 1; x < 33; x++) {
            const bool border = x < 3 || x > 29 || y < 10 || y > 14;
            if (border) {
                const int row = (y - 8) / 3, xs = x + (row & 1) * 3, lx = xs % 7;
                float t = 0.46f + nz(xs / 7, row, 311) * 0.26f;
                if (y == 8) t += 0.30f;
                if (y >= 15) t -= 0.28f;
                if (lx == 6) t -= 0.2f;
                if (x == 1) t += 0.14f;
                im.set(x, y, tone(S, t));
            } else im.set(x, y, mixc(HEX(0x4a3322), HEX(0x6a4a2e), nz(x, y, 312)));
        }
    selOutline(im, 0.40f);
    return im;
}
inline Img bedFlowers(int f, int N) {
    Img im(28, 14);
    const Ramp L = mkRamp(HEX(0x4f9a52));
    static const u32 fc[6] = {0xe8584f, 0xf2c94c, 0xf4efe6, 0x8f6fe0, 0xe88ab8, 0xf08a3a};
    const float ph = 2.f * TADV_PI * (float)f / (float)N;
    for (int x = 0; x < 28; x++) {
        const int h = 4 + (int)(nz(x, 1, 321) * 6.f);
        const int dx = (int)std::lround(0.9f * std::sin(ph + (float)x * 0.6f));
        for (int y = 0; y < h; y++) im.set(x + (int)std::lround((float)dx * (float)y / (float)h), 12 - y, tone(L, 0.30f + nz(x, y, 322) * 0.45f));
        if (nz(x, 2, 321) < 0.68f) {
            const u32 c = fc[hash2(x / 3, 3, 323) % 6u];
            const int sx = x + dx;
            im.set(sx, 12 - h, c); im.set(sx + 1, 12 - h, shadeC(c, 0.82f)); im.set(sx, 11 - h, mixc(c, HEX(0xffffff), 0.4f));
        }
    }
    selOutline(im, 0.40f);
    return im;
}

// ======================================================================= the fountain (46 x 44, anchor (23, 40)): a round stone basin, a pedestal and two bowls; the water is animated
inline Img fountain() {
    Img im(46, 44);
    const Ramp S = mkRamp(HEX(0x9a968f));
    // the basin: an ellipse rim, a stone wall below it, the water inside
    for (int y = 0; y < 44; y++)
        for (int x = 0; x < 46; x++) {
            const float dx = ((float)x - 22.5f) / 21.f, dy = ((float)y - 31.f) / 8.f;
            const float e = dx * dx + dy * dy;
            if (e <= 1.f) {   // the top of the rim
                if (e > 0.62f) im.set(x, y, tone(S, 0.74f - (dx + dy) * 0.10f));
                else {
                    const float v = (float)(y - 24) / 14.f;
                    im.set(x, y, mixc(HEX(0x8fd4ee), HEX(0x2f78a8), std::max(0.f, std::min(1.f, v))));
                }
            } else if (y > 31) {   // the wall of the basin below the rim
                const float dx2 = ((float)x - 22.5f) / 21.f, dy2 = ((float)y - 31.f - 7.f) / 8.f;
                if (dx2 * dx2 + dy2 * dy2 <= 1.f) {
                    const int row = (y - 31) / 3, xs = x + (row & 1) * 3, lx = xs % 7;
                    float t = 0.38f + nz(xs / 7, row, 331) * 0.28f;
                    if (lx == 6) t -= 0.2f;
                    if ((y - 31) % 3 == 2) t -= 0.14f;
                    t += (0.5f - (float)x / 46.f) * 0.34f;
                    im.set(x, y, tone(S, t));
                }
            }
        }
    // the pedestal and two bowls
    for (int y = 14; y < 31; y++) for (int x = 19; x < 27; x++) { float t = 0.46f + (x < 21 ? 0.24f : (x > 24 ? -0.28f : 0.f)); if ((y % 4) == 0) t -= 0.12f; im.set(x, y, tone(S, t)); }
    for (int y = 0; y < 6; y++) for (int x = 0; x < 22; x++) {   // the lower bowl
        const float dx = ((float)x - 10.5f) / 11.f, dy = ((float)y - 1.5f) / 4.5f;
        if (dx * dx + dy * dy > 1.f) continue;
        im.set(12 + x, 21 + y, y < 3 ? mixc(HEX(0xa8e0f4), HEX(0x4a98c0), (float)y / 3.f) : tone(S, 0.46f - (float)(x - 10) * 0.012f - (y > 4 ? 0.2f : 0.f)));
    }
    for (int y = 0; y < 5; y++) for (int x = 0; x < 14; x++) {   // the upper bowl
        const float dx = ((float)x - 6.5f) / 7.f, dy = ((float)y - 1.2f) / 3.8f;
        if (dx * dx + dy * dy > 1.f) continue;
        im.set(16 + x, 11 + y, y < 2 ? mixc(HEX(0xa8e0f4), HEX(0x4a98c0), (float)y / 2.f) : tone(S, 0.50f - (float)(x - 6) * 0.02f - (y > 3 ? 0.2f : 0.f)));
    }
    ball(im, 22, 7, 4, HEX(0xb8b4ac));   // the finial
    im.rect(21, 1, 3, 3, HEX(0xc9a042));
    selOutline(im, 0.38f);
    richen(im);
    return im;
}
inline Img fountainWater(int f, int N) {   // streams spilling from bowl to bowl to basin, ripples spreading on the basin, spray on the top
    Img im(46, 44);
    const float t0 = (float)f / (float)N;
    for (int side = -1; side <= 1; side += 2)   // streams from the upper bowl's lip, then from the lower bowl's lip
        for (int lvl = 0; lvl < 2; lvl++) {
            const int x = 22 + side * (lvl ? 10 : 6), y0 = lvl ? 26 : 16, y1 = lvl ? 33 : 22;
            for (int y = y0; y < y1; y++) { const float ph = std::fmod((float)(y - y0) * 0.35f - t0 * 3.f + (float)side, 1.f); if (ph < 0.f ? ph + 1.f > 0.45f : ph > 0.45f) im.set(x + (side > 0 ? 0 : 0), y, HEX(0xc8eefa)); else im.set(x, y, HEX(0x6ab8dc)); }
        }
    for (int r = 0; r < 3; r++) {   // ripple rings
        const float k = std::fmod(t0 + (float)r / 3.f, 1.f), rx = 4.f + k * 14.f, ry = rx * 0.38f;
        for (int a = 0; a < 40; a++) { const float th = (float)a / 40.f * 6.2832f; const int x = (int)std::lround(22.5f + std::cos(th) * rx), y = (int)std::lround(31.f + 2.f + std::sin(th) * ry); const u32 c = im.get(x, y); (void)c; im.set(x, y, RGBA(230, 246, 252, (int)(150.f * (1.f - k)))); }
    }
    for (int j = 0; j < 5; j++) {   // spray above the finial... a few droplets thrown from the upper bowl
        const float k = std::fmod(t0 * 2.f + (float)j * 0.2f, 1.f);
        const int x = 22 + (j - 2) * 2 + (int)std::lround(std::sin((float)j) * 1.f), y = 12 - (int)std::lround(std::sin(k * 3.14159f) * 5.f) + (int)(k * 3.f);
        im.set(x, y, RGBA(225, 244, 252, 200));
    }
    return im;
}

// ======================================================================= the gate post (16 x 44, anchor (8, 42)): a stone pillar with a capstone and a glowing lantern
inline Img gatepost() {
    Img im(16, 44);
    const Ramp S = mkRamp(HEX(0xa39e96)), B = mkRamp(HEX(0xc9a042)), I = mkRamp(HEX(0x3a3d4c));
    for (int y = 14; y < 43; y++) for (int x = 3; x < 13; x++) {
        const int row = (y - 14) / 4, xs = x + (row & 1) * 3, lx = xs % 7;
        float t = 0.42f + nz(xs / 7, row, 341) * 0.26f;
        if ((y - 14) % 4 == 3) t -= 0.18f;
        if (lx == 6) t -= 0.16f;
        t += (0.5f - (float)(x - 3) / 10.f) * 0.34f;
        im.set(x, y, tone(S, t));
    }
    for (int x = 1; x < 15; x++) { im.set(x, 40, S[4]); im.set(x, 41, S[3]); im.set(x, 42, S[1]); }   // the plinth
    for (int x = 1; x < 15; x++) { im.set(x, 14, S[4]); im.set(x, 13, S[3]); im.set(x, 12, S[1]); }   // the capstone
    for (int y = 7; y < 12; y++) for (int x = 4; x < 12; x++) im.set(x, y, x == 4 || x == 11 ? I[2] : mixc(HEX(0xfff6d0), HEX(0xffd978), (float)(y - 7) / 5.f));   // the lantern
    for (int x = 3; x < 13; x++) { im.set(x, 6, I[3]); im.set(x, 12, I[1]); }
    for (int x = 5; x < 11; x++) im.set(x, 5, I[2]);
    im.set(7, 4, B[4]); im.set(8, 4, B[3]); im.set(7, 3, B[3]);
    selOutline(im, 0.38f);
    richen(im);
    return im;
}

// ======================================================================= the marker over the notice board (18 x 22, anchor (9, 20))
// state 0: orders are open (gold, an exclamation mark); state 1: the hunter can fill one now (green, a tick). f = 0..3 pulses a soft halo round it.
inline Img boardMarker(int state, int f) {
    Img im(18, 22);
    const int cx = 9, cy = 9;
    const u32 fill = state == 1 ? HEX(0x86d85e) : HEX(0xf2c94c);
    const Ramp R = mkRamp(fill);
    static const int HALO[4] = {0, 60, 100, 45};
    if (HALO[f & 3]) {
        const float rr = 7.2f + (float)(f & 3) * 0.6f;
        for (int a = 0; a < 48; a++) {
            const float t = (float)a / 48.f * 6.2832f;
            im.set(cx + (int)std::lround(std::cos(t) * rr), cy + (int)std::lround(std::sin(t) * rr), RGBA(cR(fill), cG(fill), cB(fill), HALO[f & 3]));
        }
    }
    for (int y = -6; y <= 6; y++)
        for (int x = -6; x <= 6; x++) {
            const float d = std::sqrt((float)(x * x + y * y));
            if (d > 6.2f) continue;
            float t = 0.55f - (float)(x + y) * 0.035f;
            if (d > 5.2f) t -= 0.20f;
            im.set(cx + x, cy + y, tone(R, t));
        }
    for (int i = 0; i < 4; i++)   // the pointer at the bottom
        for (int x = -(3 - i); x <= 3 - i; x++) im.set(cx + x, cy + 6 + i, tone(R, 0.40f));
    const u32 ink = state == 1 ? HEX(0x1f4a18) : HEX(0x4a2c0c);
    if (state == 1) {   // a tick
        const int pts[8][2] = {{-3, 0}, {-2, 1}, {-1, 2}, {0, 1}, {1, 0}, {2, -1}, {3, -2}, {-1, 3}};
        for (int i = 0; i < 7; i++) { im.set(cx + pts[i][0], cy + pts[i][1], ink); im.set(cx + pts[i][0], cy + pts[i][1] + 1, ink); }
    } else {            // an exclamation mark
        for (int y = -4; y <= 1; y++) { im.set(cx - 1, cy + y, ink); im.set(cx, cy + y, ink); }
        im.set(cx - 1, cy + 3, ink); im.set(cx, cy + 3, ink); im.set(cx - 1, cy + 4, ink); im.set(cx, cy + 4, ink);
    }
    im.set(cx - 3, cy - 4, mixc(fill, HEX(0xffffff), 0.7f)); im.set(cx - 2, cy - 5, mixc(fill, HEX(0xffffff), 0.7f));   // a glint
    selOutline(im, 0.34f);
    return im;
}

// ======================================================================= every town prop's picture and overlays
inline Img paintTownProp(int id) {
    switch (id) {
        case TP_STALL0: case TP_STALL1: case TP_STALL2: case TP_STALL3: return stall(id - TP_STALL0);
        case TP_NOTICE: return notice();
        case TP_CART: return cart();
        case TP_STACK0: case TP_STACK1: case TP_STACK2: return stack(id - TP_STACK0);
        case TP_TROUGH: return trough();
        case TP_FLAGPOLE: return flagpole();
        case TP_BUNT96: return buntingRope(98);
        case TP_BUNT144: return buntingRope(146);
        case TP_HEDGE0: case TP_HEDGE1: return hedge(id - TP_HEDGE0);
        case TP_BED: return bed();
        case TP_FOUNTAIN: return fountain();
        default: return gatepost();
    }
}
inline std::vector<Anim> townPropAnims(int id) {
    std::vector<Anim> out;
    auto add = [&](int ox, int oy, float fps, int clock, float phase, int n, const std::function<Img(int)>& mk) {
        Anim a;
        a.ox = ox; a.oy = oy; a.fps = fps; a.clock = clock; a.phase = phase;
        for (int i = 0; i < n; i++) a.f.push_back(mk(i));
        out.push_back(std::move(a));
    };
    if (id >= TP_STALL0 && id <= TP_STALL3) {
        const int look = id - TP_STALL0;
        add(1, 17, 4.f, 1, 0.f, 8, [look](int i) { return hemFrame(54, 6, 8, i, 0xff000000u | STALL_C1[look], 0xff000000u | STALL_C2[look], 0.55f, 0.32f); });
        add(0, 17, 2.4f, 1, 0.2f * (float)look, 12, [look](int i) { return stallStrings(look, i, 12); });
        if (look == 2) add(16, 14, 6.f, 0, 0.f, 10, [](int i) { return steamFrame(i, 10); });
    } else if (id == TP_NOTICE) {
        add(6, 17, 3.f, 1, 0.f, 8, [](int i) { return noticePaper(0, i, 8); });
        add(20, 17, 3.f, 1, 0.5f, 8, [](int i) { return noticePaper(1, i, 8); });
    } else if (id == TP_TROUGH) {
        add(3, 4, 5.f, 0, 0.f, 10, [](int i) { return waterFrame(i, 10); });
    } else if (id == TP_FLAGPOLE) {
        add(13, 25, 7.f, 1, 0.f, 10, [](int i) { return bannerFrame(i, 10); });
    } else if (id == TP_BUNT96 || id == TP_BUNT144) {
        const int w = id == TP_BUNT96 ? 98 : 146;
        add(0, 0, 5.f, 1, 0.f, 8, [w](int i) { return buntingFlags(w, i, 8); });
    } else if (id == TP_BED) {
        add(3, 3, 3.f, 1, 0.f, 8, [](int i) { return bedFlowers(i, 8); });
    } else if (id == TP_FOUNTAIN) {
        add(0, 0, 8.f, 0, 0.f, 12, [](int i) { return fountainWater(i, 12); });
    }
    return out;
}
// the animated overlays of the five older props: the planter's plants (over the box), the well's bucket
inline std::vector<Anim> oldPropAnims(int which) {   // 0 planter, 1 well
    std::vector<Anim> out;
    Anim a;
    if (which == 0) {
        a.ox = 0; a.oy = -1; a.fps = 3.f; a.clock = 1;
        for (int i = 0; i < 8; i++) a.f.push_back(planterPlants(i, 8));
    } else {
        a.ox = 8; a.oy = 7; a.fps = 3.f; a.clock = 1;
        for (int i = 0; i < 12; i++) a.f.push_back(wellBucket(i, 12));
    }
    out.push_back(std::move(a));
    return out;
}
}  // namespace tprops
