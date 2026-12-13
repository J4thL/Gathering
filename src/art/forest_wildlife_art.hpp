// forest_wildlife_art.hpp - the home forest's ambient life as small cell shaded sprites: butterflies (three kinds, a flap loop), songbirds (three kinds: perched, chirping,
// and a flight loop) and falling leaves (three colours, a tumble loop). Like the swamp's wildlife, none of it is huntable and none of it drops anything: it is scenery that
// reacts to the hunter (see core/game_forest_wildlife.cpp). The birds are drawn facing right (the game mirrors them); the butterflies are seen from above and a little in
// front, so they need no mirroring.
#pragma once
#include "art/swamp_wildlife_art.hpp"

namespace fwl {

using namespace swlm::wl;

constexpr int BFLY_VAR = 3, BFLY_FR = 8, BFLY_W = 19, BFLY_H = 16, BFLY_AX = 9, BFLY_AY = 8;
constexpr int BIRD_VAR = 3, BIRD_FR = 6, BIRD_W = 20, BIRD_H = 18, BIRD_AX = 10, BIRD_AY = 15;  // frames: 0 perched, 1 chirping, 2..5 the wing beat of a bird in flight
constexpr int BIRD_PERCH = 0, BIRD_CHIRP = 1, BIRD_FLY0 = 2, BIRD_FLYN = 4;
constexpr int LEAF_VAR = 3, LEAF_FR = 6, LEAF_W = 11, LEAF_H = 11, LEAF_AX = 5, LEAF_AY = 5;

// ---- butterflies: orange (a monarch), blue, and a pale yellow one. The wings open and close (frame 0 open, 4 closed), the upper pair larger than the lower.
inline Img mkButterflyRaw(int var, int f) {
    Img im(BFLY_W - 2, BFLY_H - 2);
    const float s = 0.5f + 0.5f * cosf(6.2831853f * f / BFLY_FR);  // 1 open .. 0 closed
    u32 md, lt, dk, spot;
    switch (var) {
        case 0: md = HEX(0xe8801c); lt = HEX(0xf8b448); dk = HEX(0x3a2214); spot = HEX(0xfff4d8); break;
        case 1: md = HEX(0x4c7ee0); lt = HEX(0x8cb8ff); dk = HEX(0x1c2a58); spot = HEX(0xe8f4ff); break;
        default: md = HEX(0xe8dc58); lt = HEX(0xfaf4a0); dk = HEX(0x6a6030); spot = HEX(0xffffff); break;
    }
    const float cx = 8.f, cy = 7.f, hw = 0.9f + 3.6f * s;  // how far the wings reach out from the body
    auto wing = [&](int sd, float oy, float rx, float ry, float lean) {
        const float wx = cx + sd * (0.8f + rx * 0.55f);
        for (int y = (int)floorf(cy + oy - ry - 1); y <= (int)ceilf(cy + oy + ry + 1); y++)
            for (int x = (int)floorf(wx - rx - 1); x <= (int)ceilf(wx + rx + 1); x++) {
                const float dx = (x + 0.5f - wx) / rx, dy = (y + 0.5f - (cy + oy) - lean * (x + 0.5f - cx) * sd * 0.18f) / ry;
                const float r2 = dx * dx + dy * dy;
                if (r2 > 1.f) continue;
                u32 c = r2 > 0.62f ? dk : (sd * (x + 0.5f - cx) < 1.6f ? lt : md);  // a dark rim, a light patch by the body
                if (var == 0 && r2 > 0.4f && r2 <= 0.62f && ((x + y) & 3) == 0) c = spot;  // the monarch's pale spots along the edge
                im.set(x, y, c);
            }
    };
    wing(-1, 2.5f, std::max(0.5f, hw * 0.62f), 1.8f, -2.f);   // the lower pair: smaller, a little lower, tilted back
    wing(1, 2.5f, std::max(0.5f, hw * 0.62f), 1.8f, -2.f);
    wing(-1, -1.7f, std::max(0.7f, hw), 2.7f, 2.f);            // the upper pair: bigger, tilted forward and out
    wing(1, -1.7f, std::max(0.7f, hw), 2.7f, 2.f);
    for (int y = 4; y <= 9; y++) im.set(8, y, dk);              // the body
    im.set(8, 5, mixc(dk, HEX(0x8a7a60), 0.3f));
    im.set(7, 2, dk); im.set(9, 2, dk); im.set(7, 3, dk); im.set(9, 3, dk);  // the feelers
    swlm::outline(im, cypress::OUTL);
    return im;
}

// ---- songbirds (a robin, a bluebird, a goldfinch), side view facing right
struct BirdLook { u32 back, backLt, breast, breastLt, wing, beak; };
inline BirdLook birdLook(int v) {
    switch (v) {
        case 0: return {HEX(0x7a5c40), HEX(0xa08060), HEX(0xdc6a38), HEX(0xf0a068), HEX(0x58402c), HEX(0xe8b040)};   // robin
        case 1: return {HEX(0x4a78cc), HEX(0x84aef0), HEX(0xcc8c5c), HEX(0xe8bc90), HEX(0x2c4a90), HEX(0x2c2c34)};   // bluebird
        default: return {HEX(0xe8c438), HEX(0xfae884), HEX(0xf2dc5c), HEX(0xfff4a8), HEX(0x2c2c34), HEX(0xe89c60)};  // goldfinch
    }
}
inline Img mkBirdRaw(int var, int f) {
    Img im(BIRD_W - 2, BIRD_H - 2);
    const BirdLook L = birdLook(var);
    const Tone back = mkTone(L.back, L.backLt, HEX(0x1c1410)), brs = mkTone(L.breast, L.breastLt, HEX(0x3a1c14)), wg = mkTone(L.wing, mixc(L.wing, L.backLt, 0.5f), HEX(0x101010));
    const bool fly = f >= BIRD_FLY0, chirp = f == BIRD_CHIRP;
    const float ph = fly ? (float)(f - BIRD_FLY0) / BIRD_FLYN : 0.f;
    const float bx = 9.f, by = fly ? 8.f : 9.f;
    if (!fly) {  // the legs, thin, under the body
        thin(im, bx - 0.5f, by + 2.f, bx - 0.5f, by + 4.5f, HEX(0x5a4a3c));
        thin(im, bx + 1.5f, by + 2.f, bx + 1.5f, by + 4.5f, HEX(0x5a4a3c));
    }
    // the tail: a short fan to the back (down a little when perched, level in the air)
    for (int k = 0; k < 3; k++) thin(im, bx - 3.f, by, bx - 7.f - (fly ? 0.f : 0.f), by + (fly ? -0.5f + k * 0.8f : 1.f + k * 0.8f), k == 1 ? back.sh : back.md);
    ball(im, bx, by, 4.3f, 3.1f, fly ? -0.12f : -0.35f, back);                      // the body
    ball(im, bx + 1.3f, by + 1.1f, 3.2f, 2.2f, -0.25f, brs, false);                  // the breast, paler
    const float hx = bx + 3.9f, hy = by - (chirp ? 3.9f : 3.1f);
    ball(im, hx, hy, 2.4f, 2.3f, 0.f, back);                                          // the head
    im.set((int)floorf(hx + 0.9f), (int)floorf(hy - 0.2f), HEX(0x14100c));            // the eye
    // the beak: a closed wedge, or open when the bird chirps
    if (chirp) {
        im.set((int)floorf(hx + 2.6f), (int)floorf(hy - 0.8f), L.beak); im.set((int)floorf(hx + 3.6f), (int)floorf(hy - 1.2f), L.beak);
        im.set((int)floorf(hx + 2.6f), (int)floorf(hy + 0.5f), L.beak); im.set((int)floorf(hx + 3.6f), (int)floorf(hy + 1.f), L.beak);
    } else {
        im.set((int)floorf(hx + 2.6f), (int)floorf(hy + 0.1f), L.beak); im.set((int)floorf(hx + 3.5f), (int)floorf(hy + 0.3f), L.beak);
    }
    if (fly) {  // wings: up on the upstroke, down on the downstroke (two wings, the far one darker)
        const float a = sinf(6.2831853f * ph);
        for (int w = 0; w < 2; w++) {
            const float ox = w == 0 ? -1.2f : 0.2f, oy = w == 0 ? -0.8f : 0.f;
            const float tx = bx + ox - 1.5f - 1.5f * fabsf(a), ty = by + oy - 6.5f * a;
            limb(im, bx + ox + 0.8f, by + oy - 1.f, tx, ty, 1.5f, 0.7f, w == 0 ? wg : back);
        }
    } else {
        ball(im, bx - 0.8f, by - 0.2f, 3.0f, 1.7f, -0.3f, wg);                       // the folded wing
    }
    swlm::outline(im, cypress::OUTL);
    return im;
}

// ---- falling leaves: green, golden, russet; a tumble that turns the leaf edge-on and back (frame 0 flat, 3 edge-on)
inline Img mkLeafRaw(int var, int f) {
    Img im(LEAF_W - 2, LEAF_H - 2);
    u32 md, lt, dk;
    switch (var) {
        case 0: md = HEX(0x5c9a34); lt = HEX(0x92cc58); dk = HEX(0x2c5a22); break;
        case 1: md = HEX(0xd8a020); lt = HEX(0xf6d050); dk = HEX(0x80501c); break;
        default: md = HEX(0xb85a22); lt = HEX(0xe08840); dk = HEX(0x5c2a1c); break;
    }
    const float ang = 0.5f * f, fl = 0.35f + 0.65f * fabsf(cosf(0.5f * 3.1416f * f / 3.f));  // how flat to the viewer it is
    const float ca = cosf(ang), sa = sinf(ang), rx = 3.2f, ry = 1.7f * fl + 0.45f;
    for (int y = 0; y < LEAF_H; y++)
        for (int x = 0; x < LEAF_W; x++) {
            const float dx = x + 0.5f - 4.5f, dy = y + 0.5f - 4.5f;
            const float lx = dx * ca + dy * sa, ly = -dx * sa + dy * ca;
            const float r2 = (lx * lx) / (rx * rx) + (ly * ly) / (ry * ry);
            if (r2 > 1.f) continue;
            im.set(x, y, fabsf(ly) < 0.45f ? lt : (ly < 0 ? md : dk));  // a lighter midrib, lit above, shaded below
        }
    swlm::outline(im, cypress::OUTL);
    return im;
}

// the pictures are drawn on a canvas one pixel smaller all round, so the dark contour never touches the edge: this is the one pixel margin
inline Img pad1(const Img& in) {
    Img o(in.w + 2, in.h + 2);
    for (int y = 0; y < in.h; y++) for (int x = 0; x < in.w; x++) o.set(x + 1, y + 1, in.get(x, y));
    return o;
}
inline Img mkButterflyFrame(int var, int f) { return pad1(mkButterflyRaw(var, f)); }
inline Img mkBirdFrame(int var, int f) { return pad1(mkBirdRaw(var, f)); }
inline Img mkLeafFrame(int var, int f) { return pad1(mkLeafRaw(var, f)); }

}  // namespace fwl
