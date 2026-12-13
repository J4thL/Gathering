// swamp_anim_core.hpp - what the swamp's animated sprites share: the frame count and clock, a way of laying a frame together from a still base and a few moving
// layers (each moving layer gets its own dark outline, laid only over empty pixels, so the base never has to be redrawn), swaying reed clumps and the other small
// helpers the animated landmarks use (a warm light tint on the wall round a lantern, a flicker table).
//
// A frame is built as: the base (everything that never moves: outlined and with its ground skirt), then
//   under - moving things BEHIND the base (reeds behind a wall): written only into empty pixels, outlined
//   over  - moving things IN FRONT of the base (ivy, a bell, a pelt, a lantern): written over it, outlined where they hang out over empty pixels
//   fx    - light things (glints, drips, steam, motes, ripples): blended over everything, never outlined
// Every frame loops: the clocks run over SW_FRAMES frames, so frame 0 follows frame SW_FRAMES - 1 without a jump.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "art/cypress_art.hpp"

constexpr int SW_FRAMES = 16;   // frames in one loop of a swamp landmark's animation
constexpr float SW_FPS = 7.f;   // frames a second at wind speed 1 (the renderer runs the wind clock faster in a gale)

// which frame of a loop a prop is on: the wind clock, and a phase per prop so a stand of them is never in step
inline int swFrame(float clock, float ph, int frames = SW_FRAMES) {
    return ((int)floorf(clock * SW_FPS + ph * (float)frames / 6.2832f) % frames + frames) % frames;
}

namespace swlm {

using cypress::hf;
using cypress::OUTL;

inline float swAng(int f, int frames = SW_FRAMES) { return 6.2831853f * (float)f / (float)frames; }

// a flicker level 0..2 for a frame (a lantern or window): mostly the middle, now and then low or high, never the same twice running for long
inline int flick(int f, unsigned seed) {
    const float v = hf(f, 11, seed);
    return v < 0.22f ? 0 : v < 0.72f ? 1 : 2;
}

inline u32 blendPx(u32 bg, u32 fg) {  // fg over bg, by fg's alpha; a bg that is empty takes fg whole
    const int a = cA(fg);
    if (a == 0) return bg;
    if (cA(bg) == 0) return fg;
    return mixc(bg, fg | 0xFF000000u, (float)a / 255.f) | 0xFF000000u;
}

// lay a frame together (see the top of the file)
inline Img composeFrame(const Img& base, const Img* under, const Img* over, const Img* fx) {
    Img r = base;
    auto layer = [&](const Img& L, bool behind) {
        std::vector<char> put((size_t)r.w * r.h, 0);
        for (int y = 0; y < r.h; y++)
            for (int x = 0; x < r.w; x++) {
                const u32 c = L.get(x, y);
                if (!cA(c)) continue;
                if (behind && cA(r.get(x, y))) continue;
                r.set(x, y, c | 0xFF000000u);
                put[(size_t)y * r.w + x] = 1;
            }
        const Img src = r;
        auto at = [&](int x, int y) { return x >= 0 && y >= 0 && x < r.w && y < r.h && put[(size_t)y * r.w + x]; };
        for (int y = 0; y < r.h; y++)
            for (int x = 0; x < r.w; x++)
                if (!cA(src.get(x, y)) && (at(x - 1, y) || at(x + 1, y) || at(x, y - 1) || at(x, y + 1))) r.set(x, y, OUTL);
    };
    if (under) layer(*under, true);
    if (over) layer(*over, false);
    if (fx)
        for (int y = 0; y < r.h; y++)
            for (int x = 0; x < r.w; x++) {
                const u32 c = fx->get(x, y);
                if (cA(c)) r.set(x, y, blendPx(r.get(x, y), c));
            }
    return r;
}

// the same picture on a taller canvas (room above for smoke, motes and spores); the anchor moves down by pad
inline Img padTop(const Img& im, int pad) {
    Img r(im.w, im.h + pad);
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) r.set(x, y + pad, im.get(x, y));
    return r;
}

// a warm light on a wall: two flat bands (the inner one stronger) over every solid pixel within r1 / r2 of (cx, cy)
inline void tintDisc(Img& im, float cx, float cy, float r1, float r2, u32 col, float k1, float k2) {
    for (int y = (int)(cy - r2 - 1); y <= (int)(cy + r2 + 1); y++)
        for (int x = (int)(cx - r2 - 1); x <= (int)(cx + r2 + 1); x++) {
            const u32 c = im.get(x, y);
            if (cA(c) < 255) continue;
            const float d = hypotf(x + 0.5f - cx, y + 0.5f - cy);
            if (d < r1) im.set(x, y, mixc(c, col, k1));
            else if (d < r2) im.set(x, y, mixc(c, col, k2));
        }
}

// ---- reeds: a clump of blades that bend in the wind. Each blade is two pixels wide for most of its length (a lit left pixel, a plain right one) and one at the
// tip; it bends more the higher it goes (a wave that runs up it from the foot, so the tips lag); some carry a cattail head. a = the wind phase (radians), amp = how
// far the tips swing in pixels. Same hash, same clump: only the bend changes from frame to frame.
struct ReedStyle {
    u32 dk, lo, md, lt, hi;     // base shade, plain blade, lit pixel, tip, highlight
    u32 h0, h1, h2;             // cattail head: shade, plain, lit
};
inline void reedClump(Img& im, float rx, float ry, int blades, float hMin, float hSpan, float spread, unsigned seed, float a, float amp, const ReedStyle& S, int headEvery) {
    for (int b = 0; b < blades; b++) {
        const float side = (float)b - (float)(blades - 1) * 0.5f;
        const float bx = rx + side * spread * (0.85f + 0.3f * hf(b, 1, seed));
        const float h = hMin + hSpan * hf(b, 2, seed);
        const float lean0 = (hf(b, 3, seed) - 0.5f) * 3.2f + side * 0.9f;
        const float ph = hf(b, 4, seed) * 6.2832f;
        const bool alt = (b & 1) != 0;
        int lastX = (int)lroundf(bx);
        for (int y = 0; y < (int)h; y++) {
            const float t = (float)y / h, t2 = t * t;
            const float dx = lean0 * t2 + amp * (sinf(a + ph - 1.3f * t) + 0.25f * sinf(2.f * a + ph * 2.f - 2.2f * t)) * t2;
            const int x = (int)lroundf(bx + dx), yy = (int)lroundf(ry) - y;
            lastX = x;
            const u32 left = t < 0.16f ? S.lo : (alt ? S.md : S.lt), right = t < 0.16f ? S.dk : (alt ? S.lo : S.md);
            if (t > 0.88f) { im.set(x, yy, S.hi); continue; }  // the tip: one pixel
            im.set(x, yy, left);
            if (t < 0.5f) im.set(x + 1, yy, right);  // two wide for the lower half, one above
        }
        if (headEvery > 0 && (b % headEvery) == 0) {  // a cattail head on a stalk's top: 2 wide, 5 high, a spike above it
            const int hy = (int)lroundf(ry) - (int)h;
            for (int k = 0; k < 5; k++) {
                const int w = (k == 0 || k == 4) ? 1 : 2;
                im.set(lastX, hy + k, S.h2);
                if (w == 2) im.set(lastX + 1, hy + k, k > 2 ? S.h0 : S.h1);
            }
            im.set(lastX, hy - 1, S.hi); im.set(lastX, hy - 2, S.lt);
        }
    }
}

}  // namespace swlm
