// swamp_wildlife_art.hpp - the swamp's ambient wildlife as cell shaded, 16 frame sprites: a heron (stands, wades, strikes at a fish, flies), turtles basking on a log
// (and slipping off it), a fish leaping (and its shadow under the murk), a bat, and a calling frog with a throat sac that swells and sinks.
// Nothing here is huntable or drops loot: the animals are scenery that reacts to the hunter (see core/game_swamp_wildlife.cpp).
//
// Every picture is lit from the top left in hard bands (rim light, light, base, shadow, core shadow): bodies are modelled with shaded ellipsoids (ball) and tapered
// limbs, then lone shading pixels are folded into their neighbours and a dark contour is laid round the whole. All drawn facing right (the game mirrors them).
#pragma once
#include "art/swamp_landmark_art.hpp"
#include "art/sprite_style.hpp"
#include <functional>
#include <vector>

namespace swlm::wl {

using cypress::OUTL;

struct Tone { u32 hi, lt, md, sh, dp; };
inline Tone mkTone(u32 md, u32 lt, u32 dk) {
    Tone t;
    t.md = md; t.lt = lt; t.hi = mixc(lt, HEX(0xfff8e0), 0.4f);
    t.sh = mixc(md, dk, 0.45f);
    t.dp = mixc(mixc(md, dk, 0.85f), HEX(0x101c26), 0.25f);
    return t;
}
inline u32 pick(const Tone& T, float d) { return d > 0.86f ? T.hi : d > 0.55f ? T.lt : d > 0.15f ? T.md : d > -0.25f ? T.sh : T.dp; }

// a shaded ellipsoid (rotated by ang), lit from the top left
inline void ball(Img& im, float cx, float cy, float rx, float ry, float ang, const Tone& T, bool overwrite = true) {
    const float ca = cosf(ang), sa = sinf(ang), R = std::max(rx, ry) + 1.f;
    for (int y = (int)floorf(cy - R); y <= (int)ceilf(cy + R); y++)
        for (int x = (int)floorf(cx - R); x <= (int)ceilf(cx + R); x++) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            const float lx = dx * ca + dy * sa, ly = -dx * sa + dy * ca;
            const float nx = lx / rx, ny = ly / ry, r2 = nx * nx + ny * ny;
            if (r2 > 1.f) continue;
            if (!overwrite && cA(im.get(x, y))) continue;
            const float nz = sqrtf(1.f - r2);
            const float sx = nx * ca - ny * sa, sy = nx * sa + ny * ca;
            im.set(x, y, pick(T, sx * -0.42f + sy * -0.62f + nz * 0.66f));
        }
}
// a tapered limb: balls stamped along a segment
inline void limb(Img& im, float x0, float y0, float x1, float y1, float r0, float r1, const Tone& T) {
    const float d = hypotf(x1 - x0, y1 - y0);
    const int n = std::max(1, (int)ceilf(d * 1.6f));
    for (int i = 0; i <= n; i++) {
        const float t = (float)i / n, r = r0 + (r1 - r0) * t;
        ball(im, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, r, r, 0.f, T);
    }
}
inline void thin(Img& im, float x0, float y0, float x1, float y1, u32 c) { im.line((int)lroundf(x0), (int)lroundf(y0), (int)lroundf(x1), (int)lroundf(y1), c); }
inline void bez(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float t, float& x, float& y) {
    const float u = 1.f - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
    x = a * x0 + b * x1 + c * x2 + d * x3;
    y = a * y0 + b * y1 + c * y2 + d * y3;
}
// How much smaller than first drawn the heron, the bat and the calling frog are shown (the heron stood 53 pixels tall, taller than the marsh deer; the bat was as
// wide as a panther; the calling frog was bigger than the marsh frog). The picture is redrawn smaller about its anchor before the contour. -DWW_CLASSIC_ANIMALS: old sizes.
#ifndef WW_CLASSIC_ANIMALS
constexpr float SW_HERON_K = 0.68f, SW_BAT_K = 0.69f, SW_CFROG_K = 0.55f;
#else
constexpr float SW_HERON_K = 1.f, SW_BAT_K = 1.f, SW_CFROG_K = 1.f;
#endif
inline void finish(Img& im, float k = 1.f, float ax = 0.f, float ay = 0.f) {
    shrinkAbout(im, k, ax, ay);
    foldShadeNoise(im, OUTL, 150, 2);
    outline(im, OUTL);
}
// paste src rotated by ang about (px, py) and moved by (dx, dy) (nearest neighbour)
inline void blitRot(Img& dst, const Img& src, float px, float py, float dx, float dy, float ang) {
    const float ca = cosf(ang), sa = sinf(ang);
    for (int y = 0; y < dst.h; y++)
        for (int x = 0; x < dst.w; x++) {
            const float rx = x + 0.5f - dx - px, ry = y + 0.5f - dy - py;
            const int sx = (int)floorf(rx * ca + ry * sa + px), sy = (int)floorf(-rx * sa + ry * ca + py);
            const u32 c = src.get(sx, sy);
            if (cA(c)) dst.set(x, y, c);
        }
}

// =============================================================== the heron
constexpr int HERON_W = 48, HERON_H = 58, HERON_AX = 22, HERON_AY = 55;     // standing, wading, striking: feet at (22, 55)
constexpr int HERON_FW = 72, HERON_FH = 60, HERON_FAX = 36, HERON_FAY = 34;  // flying: the body's centre
enum { HE_STAND, HE_WADE, HE_STRIKE, HE_FLY, HE_STATES };

struct HeronCols {
    Tone body = mkTone(HEX(0x6d8296), HEX(0x93a8bb), HEX(0x2c3a4c)), neck = mkTone(HEX(0xb8c4cc), HEX(0xe4eaee), HEX(0x6a7a8c)),
         wing = mkTone(HEX(0x56697e), HEX(0x7d93a8), HEX(0x222e3e)), thigh = mkTone(HEX(0xa8643c), HEX(0xcf8a58), HEX(0x5a2c1e)),
         bill = mkTone(HEX(0xd8a830), HEX(0xf2d060), HEX(0x7c5418)), leg = mkTone(HEX(0x8a7a44), HEX(0xb8a468), HEX(0x3c321a));
    u32 black = HEX(0x1c2230), white = HEX(0xf2f4f0), eye = HEX(0xf2d84a);
};

struct HeronPose {
    float dy = 0.f, bodyAng = -0.5f;                 // body drop, body tilt
    float nx1 = 31.f, ny1 = 21.f, nx2 = 23.5f, ny2 = 16.f, hx = 28.5f, hy = 9.f;  // the neck's control points and the head (before dy)
    float billAng = 0.f;                              // the bill's droop (radians, down positive)
    float plume = 0.f;                                // the crest's swing
    float footX[2] = {21.f, 17.f}, footY[2] = {55.f, 55.f};  // near, far
    bool fish = false, blink = false;
};

inline void heronBody(Img& im, const HeronCols& C, const HeronPose& P) {
    const float dy = P.dy, hipx = 19.f, hipy = 35.f + dy;
    auto legPair = [&](int i) {
        const bool near = i == 0;
        const float fx = P.footX[i], fy = P.footY[i];
        const float mx = hipx + (fx - hipx) * 0.55f, my = hipy + (fy - hipy) * 0.55f;
        const float ax = mx - 2.3f, ay = my;  // the "knee" bends backward
        const Tone& T = C.leg;
        const Tone far = mkTone(mixc(HEX(0x8a7a44), HEX(0x2c2814), 0.4f), HEX(0x8a7a44), HEX(0x1c180a));
        const Tone& L = near ? T : far;
        const float tx = hipx + (near ? 1.5f : -1.5f), kx = tx + (ax - tx) * 0.42f, ky = hipy + (ay - hipy) * 0.42f;
        limb(im, tx, hipy, kx, ky, 2.0f, 1.3f, near ? C.thigh : mkTone(HEX(0x7c4a30), HEX(0x9a6040), HEX(0x3a1c10)));       // the feathered thigh: short and rust-coloured
        thin(im, kx, ky, ax, ay, L.sh);                                                                                      // the shank
        thin(im, ax, ay, fx, fy - 0.5f, L.md);                                                                               // the long tarsus
        thin(im, ax - 1.f, ay, fx - 1.f, fy - 0.5f, near ? L.lt : L.md);
        for (int t = 0; t < 3; t++) thin(im, fx, fy, fx + 3.f - t * 0.4f, fy + (t - 1) * 0.7f - 0.2f * (fy < 54.f ? 1.f : 0.f), L.md);  // the toes
        im.set((int)fx - 1, (int)fy, L.sh);
    };
    legPair(1);
    // tail and folded wing under the body
    limb(im, 12.f, 35.f + dy, 6.f, 40.f + dy, 2.0f, 0.7f, C.wing);
    ball(im, 19.f, 31.f + dy, 9.5f, 5.2f, P.bodyAng, C.body);                       // the body
    ball(im, 25.f, 27.f + dy, 4.6f, 3.6f, P.bodyAng - 0.2f, C.neck);                // the pale chest
    ball(im, 17.5f, 30.5f + dy, 7.4f, 3.4f, P.bodyAng * 0.8f, C.wing);               // the folded wing
    for (int i = 0; i < 5; i++) im.set((int)(11.f + i * 1.6f), (int)(34.f + dy + i * 0.35f), C.black);  // the dark flight feathers lying over the tail
    limb(im, 10.f, 35.f + dy, 5.5f, 39.5f + dy, 1.1f, 0.5f, mkTone(HEX(0x2c3648), HEX(0x4a5a72), HEX(0x10141c)));
    for (int i = 0; i < 4; i++) thin(im, 24.f - i * 2.4f, 25.f + dy + i * 0.3f, 20.f - i * 2.4f, 33.f + dy + i * 0.2f, mixc(C.wing.lt, C.body.lt, 0.5f));  // coverts
    legPair(0);
    // the neck: an S from the shoulder to the head
    const float x0 = 25.5f, y0 = 25.f + dy;
    const float x3 = P.hx, y3 = P.hy + dy;
    for (int i = 0; i <= 16; i++) {
        float x, y;
        bez(x0, y0, P.nx1, P.ny1 + dy, P.nx2, P.ny2 + dy, x3, y3, i / 16.f, x, y);
        const float r = 2.3f - 0.9f * (i / 16.f);
        ball(im, x, y, r, r, 0.f, C.neck);
        if (i % 3 == 1 && i > 1) im.set((int)x + 1, (int)y, C.body.sh);                      // the dark streaks down the front
    }
    // the head: white face, a black crown stripe running into the plume, a yellow eye, the dagger bill
    const float hx = x3 + 1.f, hy = y3 - 0.5f;
    ball(im, hx, hy, 2.7f, 2.1f, 0.f, C.neck);
    for (int i = 0; i < 4; i++) im.set((int)(hx - 1.f - i), (int)(hy - 1.f + i * 0.2f + P.plume * 0.1f * i), C.black);
    thin(im, hx - 2.f, hy - 1.f, hx - 7.f, hy + 0.5f + P.plume, C.black);                    // the plume streams back
    thin(im, hx - 2.f, hy - 1.7f, hx - 6.f, hy - 0.5f + P.plume, mixc(C.black, C.body.sh, 0.5f));
    const float bs = sinf(P.billAng), bc = cosf(P.billAng);
    for (int i = 0; i < 10; i++) {                                                           // the bill, tapering to a point
        const float bx = hx + 2.f + i * bc, by = hy + 0.3f + i * bs;
        const float w = i < 3 ? 1.5f : i < 7 ? 1.f : 0.5f;
        im.set((int)bx, (int)(by - w * 0.6f), C.bill.lt);
        im.set((int)bx, (int)by, C.bill.md);
        if (w > 1.f) im.set((int)bx, (int)(by + 1.f), C.bill.sh);
    }
    im.set((int)(hx + 2.f + 9.f * bc), (int)(hy + 0.3f + 9.f * bs), C.bill.dp);
    if (P.fish) {                                                                            // a fish crosswise in the bill
        ball(im, hx + 6.f * bc, hy + 0.3f + 6.f * bs + 0.5f, 3.2f, 1.1f, 0.5f, mkTone(HEX(0xa8b4b0), HEX(0xe0e6e0), HEX(0x4a5a60)));
        thin(im, hx + 9.f * bc, hy + 6.f * bs + 0.5f, hx + 11.f * bc, hy + 6.f * bs + 2.f, HEX(0x8a9894));
    }
    if (P.blink) im.set((int)hx, (int)(hy - 0.4f), C.black); else { im.set((int)hx, (int)(hy - 0.6f), C.eye); im.set((int)hx + 1, (int)(hy - 0.6f), mixc(C.eye, C.black, 0.4f)); }
}

inline HeronPose heronPose(int state, int f) {
    HeronPose P;
    const float ph = (float)f / SW_FRAMES, s = sinf(6.2831853f * ph);
    if (state == HE_STAND) {                                          // still, a slow breath; now and then the head turns and dips to look at the water
        P.dy = 0.35f * s;
        P.hx += 0.5f * s; P.hy += 0.4f * sinf(6.2831853f * ph * 2.f);
        const float look = (f >= 7 && f <= 11) ? sinf((f - 7) * 0.7854f) : 0.f;
        P.billAng = 0.5f * look; P.hy += 1.2f * look; P.hx += 1.5f * look;
        P.plume = 0.6f * sinf(6.2831853f * ph + 1.f);
        P.blink = f == 3 || f == 4;
    } else if (state == HE_WADE) {                                    // a slow, deliberate step: a leg lifts, folds, reaches, plants; the head pumps
        const float a = ph < 0.5f ? ph * 2.f : 0.f, b = ph >= 0.5f ? (ph - 0.5f) * 2.f : 0.f;
        const int w = ph < 0.5f ? 0 : 1;
        const float t = w == 0 ? a : b, lift = sinf(3.14159f * t) * 5.f, reach = -2.f + 5.5f * t;
        P.footX[w] = (w == 0 ? 21.f : 17.f) + reach; P.footY[w] = 55.f - lift;
        P.footX[1 - w] = (w == 0 ? 17.f : 21.f) - 0.5f * t * 2.f; P.footY[1 - w] = 55.f;
        P.dy = 0.6f * fabsf(sinf(6.2831853f * ph * 2.f)) * -1.f + 0.6f;
        P.hx += 2.2f * sinf(6.2831853f * ph - 1.2f); P.hy += 0.8f * sinf(6.2831853f * ph * 2.f);
        P.billAng = 0.18f; P.plume = 0.8f * sinf(6.2831853f * ph * 2.f);
    } else if (state == HE_STRIKE) {                                   // coil, stab, gulp, straighten up
        const float e = f < 6 ? (float)f / 6.f : f < 9 ? 1.f : f < 12 ? 1.f - (f - 9) / 3.f : 0.f;       // 0..1: how far the strike has gone
        const float coil = f < 6 ? sinf((f / 6.f) * 3.14159f * 0.5f) : f < 12 ? 0.f : 0.f;
        const float stab = f < 6 ? 0.f : f < 9 ? 1.f : f < 12 ? 1.f - (f - 8.f) / 4.f : 0.f;
        P.dy = 2.5f * (f < 9 ? coil + stab : stab);
        P.bodyAng = -0.5f + 0.35f * stab - 0.1f * coil;
        P.nx1 = 31.f - 2.f * stab - 6.f * coil; P.ny1 = 21.f + 6.f * stab + 2.f * coil;
        P.nx2 = 23.5f + 11.5f * stab - 2.f * coil; P.ny2 = 16.f + 22.f * stab + 4.f * coil;
        P.hx = 28.5f + 7.5f * stab - 3.f * coil; P.hy = 9.f + 33.f * stab + 4.f * coil;
        P.billAng = 0.3f * coil + 0.9f * stab;
        P.fish = f >= 8 && f <= 12;
        P.plume = f >= 6 && f <= 9 ? 2.f : 0.3f;
        (void)e;
    }
    return P;
}

// the flying heron: a heavy, slow wingbeat, the neck folded in an S, the long legs trailing
inline void heronWing(Img& im, float sx, float sy, float phi, bool nearWing, const HeronCols& C) {
    const float L = 27.f;
    const float tipx = sx - 6.f * cosf(phi) + (nearWing ? 0.f : 3.f), tipy = sy - L * sinf(phi);
    const float elx = sx + (tipx - sx) * 0.5f - 1.5f, ely = sy + (tipy - sy) * 0.5f;
    const Tone cov = nearWing ? C.wing : mkTone(mixc(HEX(0x56697e), HEX(0x1c2634), 0.4f), HEX(0x56697e), HEX(0x0c1018));
    for (int i = 0; i <= 44; i++) {
        const float t = i / 44.f;
        float lx, ly;
        if (t < 0.5f) { lx = sx + (elx - sx) * (t * 2.f); ly = sy + (ely - sy) * (t * 2.f); }
        else { lx = elx + (tipx - elx) * ((t - 0.5f) * 2.f); ly = ely + (tipy - ely) * ((t - 0.5f) * 2.f); }
        const float chord = t < 0.5f ? 12.f - 3.f * t : 10.f * (1.f - (t - 0.5f) * 1.2f) + 1.5f;
        const float len = chord;
        const int n = (int)ceilf(len);
        for (int c = 0; c <= n; c++) {
            const float cr = n ? (float)c / n : 0.f;
            const float px = lx - c * 0.95f, py = ly + c * (0.3f + 0.2f * sinf(phi)) * (tipy < sy ? 1.f : 0.8f);
            u32 col;
            if (c == 0) col = nearWing ? cov.hi : cov.lt;                                  // the leading edge catches the light
            else if (cr < 0.34f) col = cov.lt;                                             // the coverts
            else if (cr < 0.62f) col = cov.md;
            else col = t > 0.82f ? C.black : (cr < 0.85f ? cov.sh : cov.dp);              // the flight feathers, black at the tip
            im.set((int)lroundf(px), (int)lroundf(py), col);
        }
    }
}

inline Img mkHeronFlight(int f) {
    Img im(HERON_FW, HERON_FH);
    const HeronCols C;
    const float ph = (float)f / SW_FRAMES, phi = 0.95f * sinf(6.2831853f * ph) + 0.1f;
    const float bob = -1.4f * sinf(6.2831853f * ph + 0.4f);
    const float cx = 36.f, cy = 34.f + bob;
    // trailing legs
    const Tone far = mkTone(mixc(HEX(0x8a7a44), HEX(0x2c2814), 0.4f), HEX(0x8a7a44), HEX(0x1c180a));
    thin(im, cx - 6.f, cy + 3.f, cx - 24.f, cy + 5.f + 0.6f * sinf(6.2831853f * ph), far.md);
    thin(im, cx - 6.f, cy + 2.f, cx - 25.f, cy + 3.5f + 0.6f * sinf(6.2831853f * ph + 0.5f), C.leg.md);
    for (int t = 0; t < 3; t++) thin(im, cx - 24.5f, cy + 4.f, cx - 27.5f, cy + 4.f + (t - 1) * 1.1f, C.leg.sh);
    heronWing(im, cx + 3.f, cy - 2.5f, phi * 0.88f - 0.1f, false, C);
    limb(im, cx - 7.f, cy + 1.5f, cx - 13.f, cy + 3.f, 2.2f, 0.8f, C.wing);                       // the tail
    ball(im, cx, cy, 8.6f, 3.9f, -0.12f, C.body);                                                // the body
    ball(im, cx + 5.f, cy + 0.4f, 4.4f, 3.f, -0.1f, C.neck);
    ball(im, cx - 1.f, cy + 1.f, 5.6f, 2.3f, -0.1f, C.thigh);                                    // rust thighs showing under the wing's edge
    // the neck: pulled into an S, the head held low in front of the chest
    for (int i = 0; i <= 12; i++) {
        float x, y;
        bez(cx + 6.f, cy - 1.f, cx + 10.f, cy - 5.f, cx + 5.f, cy - 6.f, cx + 11.f, cy - 1.f, i / 12.f, x, y);
        ball(im, x, y, 2.0f - 0.5f * i / 12.f, 2.0f - 0.5f * i / 12.f, 0.f, C.neck);
    }
    const float hx = cx + 12.5f, hy = cy - 1.f;
    ball(im, hx, hy, 2.6f, 2.f, 0.f, C.neck);
    for (int i = 0; i < 3; i++) im.set((int)(hx - 1 - i), (int)(hy - 1.f), C.black);
    for (int i = 0; i < 10; i++) { im.set((int)(hx + 2 + i), (int)(hy + 0.1f + i * 0.08f), i < 7 ? C.bill.md : C.bill.sh); if (i < 3) im.set((int)(hx + 2 + i), (int)(hy - 0.9f), C.bill.lt); }
    im.set((int)hx, (int)(hy - 0.6f), C.eye);
    heronWing(im, cx + 1.f, cy - 2.f, phi, true, C);
    finish(im, SW_HERON_K, HERON_FAX + 0.5f, HERON_FAY + 0.5f);
    return im;
}

inline Img mkHeronFrame(int state, int f) {
    if (state == HE_FLY) return mkHeronFlight(f);
    Img im(HERON_W, HERON_H);
    heronBody(im, HeronCols(), heronPose(state, f));
    finish(im, SW_HERON_K, HERON_AX + 0.5f, HERON_AY + 1.f);
    return im;
}

// =============================================================== the turtles on a log
constexpr int TURTLE_W = 50, TURTLE_H = 24, TURTLE_AX = 22, TURTLE_AY = 21, TURTLE_VAR = 2;  // anchor: the log's waterline, mid log
enum { TU_BASK, TU_DIVE, TU_EMPTY, TU_STATES };

inline void logOnWater(Img& im, float x0, float x1, float topY, float botY) {
    const Tone W = mkTone(HEX(0x6a5a4c), HEX(0xa8967c), HEX(0x261c16));
    const float cy = (topY + botY) * 0.5f, r = (botY - topY) * 0.5f;
    for (float x = x0; x <= x1; x += 0.5f) ball(im, x, cy + 0.6f * sinf(x * 0.5f) * 0.4f, r + 0.15f * sinf(x * 0.9f), r, 0.f, W);
    ball(im, x0 + 0.5f, cy, r * 0.8f, r, 0.f, mkTone(HEX(0xb59a74), HEX(0xd6bf98), HEX(0x6e5a44)));         // the sawn end
    for (int i = 0; i < 5; i++) thin(im, x0 + 3.f + i * 4.5f, topY + 1.f, x0 + 5.f + i * 4.5f, botY - 1.5f, W.dp);   // bark furrows
    const Tone M = mkTone(HEX(0x5a8a3a), HEX(0x8ab854), HEX(0x2a4a20));
    for (int i = 0; i < 2; i++) { const float mx = i ? x1 - 3.f : x0 + 4.f; ball(im, mx, topY + 0.6f, 2.6f, 1.5f, 0.f, M); }   // moss at the two ends only: the turtles sit on bare wood
    ball(im, x1 - 4.f, botY - 0.8f, 3.f, 1.3f, 0.f, M);
}

struct TurtlePose { float ext, headUp, blink, foot, throat; };

inline void turtleDraw(Img& im, float cx, float by, float sc, const TurtlePose& P) {
    const Tone shell = mkTone(HEX(0x5c5430), HEX(0x8c8444), HEX(0x201c10)), skin = mkTone(HEX(0x4c7a40), HEX(0x7aa85a), HEX(0x1c3020)),
               rim = mkTone(HEX(0xd8b838), HEX(0xf4de72), HEX(0x7a5c18));
    // hind foot, stretched out behind to the sun
    limb(im, cx - 4.f * sc, by - 1.f * sc, cx - (6.5f + P.foot) * sc, by - 0.4f * sc, 1.3f * sc, 0.8f * sc, skin);
    ball(im, cx, by - 3.4f * sc, 6.2f * sc, 4.4f * sc, 0.f, shell);                                // the shell
    for (int i = -1; i <= 1; i++) {                                                                 // the scutes: dark seams, a pale rim round the lower edge
        thin(im, cx + i * 2.6f * sc, by - 6.8f * sc, cx + i * 2.9f * sc, by - 3.2f * sc, shell.dp);
    }
    thin(im, cx - 5.f * sc, by - 4.2f * sc, cx + 5.f * sc, by - 4.2f * sc, shell.sh);
    for (int i = -5; i <= 5; i++) im.set((int)lroundf(cx + i * sc), (int)lroundf(by - 0.8f * sc), (i & 1) ? rim.md : rim.lt);
    for (int i = -4; i <= 4; i += 2) im.set((int)lroundf(cx + i * sc), (int)lroundf(by - 5.8f * sc), shell.lt);   // lit centre of each scute
    // head and neck
    const float hx = cx + (6.4f + P.ext) * sc, hy = by - (3.4f + P.headUp) * sc;
    limb(im, cx + 4.6f * sc, by - 2.8f * sc, hx - 0.5f * sc, hy + 0.5f * sc, 1.7f * sc, 1.5f * sc, skin);
    ball(im, hx + 0.5f * sc, hy, 2.1f * sc, 1.8f * sc, 0.f, skin);
    im.set((int)lroundf(hx + 0.4f * sc), (int)lroundf(hy + 0.7f * sc), rim.md); im.set((int)lroundf(hx - 0.8f * sc), (int)lroundf(hy + 0.6f * sc), rim.lt);  // yellow stripes
    im.set((int)lroundf(hx - 1.4f * sc), (int)lroundf(hy + 0.1f * sc), HEX(0xc83828));                      // the red ear patch
    if (P.blink > 0.5f) im.set((int)lroundf(hx + 1.1f * sc), (int)lroundf(hy - 0.4f * sc), skin.dp); else { im.set((int)lroundf(hx + 1.1f * sc), (int)lroundf(hy - 0.5f * sc), HEX(0x14180e)); im.set((int)lroundf(hx + 1.1f * sc), (int)lroundf(hy - 1.f * sc), HEX(0xe8f0c8)); }
    // the front leg, tucked
    ball(im, cx + 3.2f * sc, by - 0.8f * sc, 1.8f * sc, 1.2f * sc, 0.2f, skin);
    (void)P.throat;
}

inline Img mkTurtleFrame(int variant, int state, int f) {
    Img im(TURTLE_W, TURTLE_H);
    const float ph = (float)f / SW_FRAMES, s = sinf(6.2831853f * ph);
    const float x0 = 7.f, x1 = 33.f;
    logOnWater(im, x0, x1, 15.f, 21.f);
    auto bask = [&](float cx, float sc, float shift) {
        const float pp = ph + shift, ss = sinf(6.2831853f * pp);
        TurtlePose P;
        P.ext = 0.9f + 0.9f * ss; P.headUp = (f % 16 >= 9 && f % 16 <= 12) ? 1.2f : 0.2f * ss;
        P.blink = (int)(pp * 16.f) % 16 == 5 ? 1.f : 0.f;
        P.foot = 1.2f + 1.2f * sinf(6.2831853f * pp * 0.5f); P.throat = ss;
        turtleDraw(im, cx, 15.6f, sc, P);
    };
    if (state == TU_BASK) {
        if (variant == 1) { bask(13.f, 0.85f, 0.35f); bask(25.f, 1.1f, 0.f); }
        else bask(20.f, 1.25f, 0.f);
        (void)s;
    } else if (state == TU_DIVE) {
        // the turtle freezes with its head up, then slides off the end of the log and into the water; the part under the waterline is cut away
        const float p = (float)f / 15.f;
        const float slide = p < 0.22f ? 0.f : std::min(1.f, (p - 0.22f) / 0.6f);
        auto one = [&](float cx, float sc, float lag) {
            Img t(TURTLE_W, TURTLE_H);
            TurtlePose P; P.ext = 0.5f + (p < 0.22f ? 2.f * p / 0.22f : 2.f); P.headUp = p < 0.22f ? 2.f * p / 0.22f : 2.f * (1.f - slide); P.blink = 0.f; P.foot = 0.f; P.throat = 0.f;
            turtleDraw(t, cx, 15.6f, sc, P);
            const float sl = std::max(0.f, std::min(1.f, slide * (1.f + lag) - lag));
            const float dx = (cx < 20.f ? 12.f : 14.f) * sl + 2.f * sl * sl, dy = 9.f * sl * sl, ang = 0.7f * sl;
            blitRot(im, t, cx, 12.f, dx, dy, ang);
        };
        if (variant == 1) { one(13.f, 0.85f, 0.25f); one(25.f, 1.1f, 0.f); } else one(20.f, 1.25f, 0.f);
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++) {
                if (!cA(im.get(x, y))) continue;
                const bool logPix = x <= (int)x1 + 1 && y >= 14;
                if (!logPix && y >= 19 + (x > 34 ? 0 : 1) && x > 30) im.set(x, y, 0u);   // under the water
            }
        // redraw the log's near edge over the turtle (it slides behind the log's bottom)
    } else {
        // empty log
    }
    finish(im);
    return im;
}

// =============================================================== a fish: leaping, and its shadow under the surface
constexpr int FISH_W = 32, FISH_H = 32, FISH_AX = 16, FISH_AY = 13;
constexpr int SHADE_W = 22, SHADE_H = 10, SHADE_AX = 11, SHADE_AY = 5;

inline Img mkFishLeapFrame(int f) {
    Img im(FISH_W, FISH_H);
    const float p = (float)f / (SW_FRAMES - 1);
    const float pitch = -0.95f + 1.9f * p;                               // nose up at the start, level at the top, nose down at the end (screen y down: negative = up)
    const float wag = sinf(p * 6.2831853f * 2.5f);
    const Tone back = mkTone(HEX(0x5a7a4a), HEX(0x8aa862), HEX(0x1e2c20)), belly = mkTone(HEX(0xc8d0b0), HEX(0xf0f0d8), HEX(0x7a8870));
    const float cx = 16.f, cy = 13.f, ca = cosf(pitch), sa = sinf(pitch);
    auto at = [&](float u, float v, float& x, float& y) { x = cx + u * ca - v * sa; y = cy + u * sa + v * ca; };   // body axis u (+ toward the head), v (+ down)
    float x, y;
    // the tail: a forked fin that flicks
    at(-7.5f, wag * 1.2f, x, y);
    for (int k = -1; k <= 1; k += 2) { float tx, ty; at(-11.f, wag * 2.f + k * 3.2f, tx, ty); limb(im, x, y, tx, ty, 1.2f, 0.5f, back); }
    ball(im, cx, cy, 7.4f, 2.9f, pitch, back);                           // the body
    { float bx, by; at(0.8f, 1.5f, bx, by); ball(im, bx, by, 5.8f, 1.5f, pitch, belly); }      // the pale belly
    for (int i = -4; i <= 4; i++) { float lx, ly; at(i * 1.1f, 0.1f, lx, ly); im.set((int)lx, (int)ly, back.dp); }  // the dark side stripe
    { float fx, fy; at(-1.f, -3.f, fx, fy); float fx2, fy2; at(-4.f, -5.6f, fx2, fy2); limb(im, fx, fy, fx2, fy2, 1.0f, 0.4f, back); }   // the dorsal fin
    { float ex, ey; at(5.1f, -0.9f, ex, ey); im.set((int)ex, (int)ey, HEX(0x14180e)); im.set((int)ex, (int)ey - 1, HEX(0xf0e8b0)); }    // the eye
    { float gx, gy; at(3.2f, 0.f, gx, gy); im.set((int)gx, (int)gy, back.dp); }                  // the gill
    finish(im);
    // droplets falling from it (light blue specks that spread as the leap goes on)
    for (int i = 0; i < 4; i++) {
        const float dx = -8.f + i * 3.5f + 3.f * p * (i % 2 ? 1.f : -1.f), dy = 3.f + p * (4.f + i * 1.5f);
        const int px = (int)(cx + dx), py = (int)(cy + dy);
        if (!cA(im.get(px, py))) im.set(px, py, RGBA(190, 226, 232, 210));
    }
    return im;
}

inline Img mkFishShadeFrame(int f) {
    Img im(SHADE_W, SHADE_H);
    const float ph = (float)f / SW_FRAMES;
    for (int i = 0; i < 16; i++) {
        const float t = i / 15.f, x = SHADE_W - 5.f - t * 15.f;
        const float y = 5.f + 1.3f * sinf(6.2831853f * ph - t * 3.5f) * (0.3f + t);
        const float w = t < 0.12f ? 1.4f : t < 0.5f ? 2.1f - t * 1.1f : t < 0.78f ? 1.0f : 1.8f - (t - 0.78f) * 1.2f * 3.f;   // head, belly, narrow wrist, forked tail
        for (int dy = -(int)ceilf(w); dy <= (int)ceilf(w); dy++)
            if (fabsf((float)dy) <= w) im.set((int)lroundf(x), (int)lroundf(y) + dy, RGBA(6, 20, 14, 105));
    }
    return im;
}

// =============================================================== the bat
// Seen from above and a little in front, as bats are drawn in the game: the wings spread to either side of the body, their tips lagging the wrist in the flap, the
// membrane scalloped between the finger bones. Facing "down" the screen, so it needs no mirroring.
constexpr int BAT_W = 46, BAT_H = 40, BAT_AX = 23, BAT_AY = 15;

inline void fillPoly(Img& im, const std::vector<std::pair<float, float>>& P, const std::function<u32(float, float)>& col) {
    float y0 = 1e9f, y1 = -1e9f, x0 = 1e9f, x1 = -1e9f;
    for (auto& q : P) { y0 = std::min(y0, q.second); y1 = std::max(y1, q.second); x0 = std::min(x0, q.first); x1 = std::max(x1, q.first); }
    for (int y = (int)floorf(y0); y <= (int)ceilf(y1); y++)
        for (int x = (int)floorf(x0); x <= (int)ceilf(x1); x++) {
            const float px = x + 0.5f, py = y + 0.5f;
            bool in = false;
            for (size_t i = 0, j = P.size() - 1; i < P.size(); j = i++)
                if (((P[i].second > py) != (P[j].second > py)) && (px < (P[j].first - P[i].first) * (py - P[i].second) / (P[j].second - P[i].second) + P[i].first)) in = !in;
            if (in) im.set(x, y, col(px, py));
        }
}

inline Img mkBatFrame(int f) {
    Img im(BAT_W, BAT_H);
    const float ph = (float)f / SW_FRAMES;
    const Tone fur = mkTone(HEX(0x5a4862), HEX(0x8a74a0), HEX(0x16101e));
    const u32 memLt = HEX(0x8a72a8), memMd = HEX(0x5c4878), memSh = HEX(0x3c2c54), bone = HEX(0x20162e), edge = HEX(0xb49ad0);
    const float cx = 23.f, by = 15.f + 0.9f * sinf(6.2831853f * ph + 3.1416f);
    auto wing = [&](int sd) {
        const float phi = 0.95f * sinf(6.2831853f * ph);
        const float shx = cx + sd * 1.6f, shy = by - 1.f;
        const float wx = cx + sd * (5.5f + 3.5f * cosf(phi)), wy = by - 1.f - 8.f * sinf(phi);          // the wrist: up and in on the upstroke
        std::vector<std::pair<float, float>> tips;
        for (int k = 0; k < 3; k++) {
            const float lag = phi - 0.45f * (k + 1) * (cosf(6.2831853f * ph + 1.f) > 0 ? 0.6f : 1.f);
            tips.push_back({wx + sd * (7.2f - 1.4f * k) * (0.75f + 0.25f * cosf(lag)), wy + 3.6f + 3.2f * k - 5.5f * sinf(lag) * (1.f - 0.15f * k)});
        }
        const float hipx = cx + sd * 2.f, hipy = by + 3.2f;
        std::vector<std::pair<float, float>> poly;
        poly.push_back({shx, shy}); poly.push_back({wx, wy});
        for (int k = 0; k < 3; k++) {
            poly.push_back(tips[k]);
            const float nx = k < 2 ? tips[k + 1].first : hipx, ny = k < 2 ? tips[k + 1].second : hipy;
            poly.push_back({(tips[k].first + nx) * 0.5f + (shx - (tips[k].first + nx) * 0.5f) * 0.18f, (tips[k].second + ny) * 0.5f + (shy - (tips[k].second + ny) * 0.5f) * 0.18f});   // the scallop
        }
        poly.push_back({hipx, hipy});
        fillPoly(im, poly, [&](float x, float y) {
            const float d = hypotf(x - shx, y - shy), dw = hypotf(x - wx, y - wy);
            const bool lit = (y < by + (sd > 0 ? 1.f : 1.f)) && dw < 7.5f;
            return d < 5.5f ? (sd < 0 ? memMd : memLt) : lit ? memLt : dw < 10.5f ? memMd : memSh;
        });
        thin(im, shx, shy, wx, wy, edge);                                                               // the arm, lit on top
        thin(im, shx, shy + 1.f, wx, wy + 1.f, memLt);
        for (auto& t : tips) thin(im, wx, wy, t.first, t.second, bone);                                   // the finger bones
    };
    wing(-1);
    wing(1);
    ball(im, cx, by, 2.4f, 3.4f, 0.f, fur);                                                              // the body
    ball(im, cx, by - 3.6f, 2.1f, 1.9f, 0.f, fur);                                                       // the head
    im.set((int)cx - 2, (int)(by - 6.f), fur.md); im.set((int)cx - 2, (int)(by - 7.f), fur.lt);          // the ears
    im.set((int)cx + 1, (int)(by - 6.f), fur.md); im.set((int)cx + 1, (int)(by - 7.f), fur.lt);
    im.set((int)cx - 1, (int)(by - 4.f), HEX(0xff8a70)); im.set((int)cx + 0, (int)(by - 4.f), HEX(0xff8a70));   // red eyes
    im.set((int)cx, (int)(by - 2.5f), HEX(0xe8d8e0));                                                    // a fang
    thin(im, cx - 1, by + 3.5f, cx - 2, by + 6.f, bone); thin(im, cx, by + 3.5f, cx + 1, by + 6.f, bone);  // the feet
    finish(im, SW_BAT_K, BAT_AX + 0.5f, BAT_AY + 0.5f);
    return im;
}

// =============================================================== the calling frog
constexpr int CF_W = 34, CF_H = 26, CF_AX = 12, CF_AY = 16, CF_VAR = 2;
enum { CF_IDLE, CF_CALL, CF_STATES };

inline Img mkChorusFrogFrame(int variant, int state, int f) {
    Img im(CF_W, CF_H);
    const float ph = (float)f / SW_FRAMES, s = sinf(6.2831853f * ph);
    const Tone body = variant == 0 ? mkTone(HEX(0x58a03a), HEX(0x9ad65c), HEX(0x183820)) : mkTone(HEX(0x9a8438), HEX(0xd2bc58), HEX(0x30280c));
    const Tone belly = mkTone(HEX(0xe8e4b8), HEX(0xfffadc), HEX(0x8a8668)), sacT = mkTone(HEX(0xecc8bc), HEX(0xfff4ec), HEX(0xa07070));
    const u32 stripe = variant == 0 ? HEX(0xe8f2a0) : HEX(0xf0e0a0), blot = variant == 0 ? HEX(0x1c4020) : HEX(0x3a2e10);
    float sac = 0.f, squash = 0.f;
    if (state == CF_CALL) {
        sac = f < 3 ? f / 3.f * 0.75f : f < 12 ? 0.75f + 0.25f * sinf((f - 3) * 1.4f) : 0.75f * (1.f - (f - 11.f) / 5.f);
        squash = f < 3 ? 0.f : f < 12 ? 0.5f : 0.f;
    }
    const float breath = state == CF_IDLE ? 0.4f * s : 0.f;
    const float gy = 17.f;
    // the far hind leg, then the near one (thigh, shin, long toes)
    limb(im, 7.f, gy - 3.f, 4.f, gy - 6.f, 2.2f, 1.6f, mkTone(mixc(body.md, body.dp, 0.4f), body.md, body.dp));
    ball(im, 11.f, gy - 6.f - squash * 0.4f, 7.f, 4.8f + breath - squash * 0.5f, 0.f, body);             // the body
    ball(im, 11.5f, gy - 3.f, 4.6f, 1.7f, 0.f, belly);                                                   // the pale belly
    ball(im, 7.5f, gy - 4.4f, 3.9f, 3.6f, -0.3f, body);                                                  // the near thigh, a big muscle in front of the flank
    thin(im, 5.f, gy - 5.8f, 8.f, gy - 6.6f, body.hi);
    limb(im, 5.4f, gy - 3.2f, 10.f, gy - 1.2f, 1.7f, 1.2f, body);                                         // the folded shin lying forward
    for (int t = 0; t < 3; t++) thin(im, 10.f, gy - 0.8f, 14.f - t * 0.5f, gy - 0.5f + (t - 1) * 0.7f, body.sh);
    im.set(14, (int)gy - 1, body.sh);
    thin(im, 5.f, gy - 9.2f, 15.f, gy - 9.f, stripe); thin(im, 6.f, gy - 8.2f, 14.f, gy - 8.1f, mixc(stripe, body.lt, 0.5f));   // the pale dorsolateral stripe
    for (int i = 0; i < 4; i++) { im.set(6 + i * 3, (int)gy - 7, blot); im.set(7 + i * 3, (int)gy - 6, blot); }   // dark blotches
    ball(im, 17.6f, gy - 5.6f, 3.9f, 3.2f, 0.f, body);                                                   // the head
    ball(im, 19.6f, gy - 5.f, 2.6f, 2.1f, 0.f, body);                                                    // the blunt snout
    ball(im, 17.f, gy - 9.f, 2.2f, 2.1f, 0.f, body);                                                     // the eye bump
    if (f == 9 && state == CF_IDLE) { im.set(16, (int)gy - 9, body.dp); im.set(17, (int)gy - 9, body.dp); }
    else { im.set(16, (int)gy - 10, HEX(0xe8c830)); im.set(17, (int)gy - 10, HEX(0xe8c830)); im.set(17, (int)gy - 9, HEX(0x14180e)); im.set(16, (int)gy - 9, HEX(0x14180e)); im.set(16, (int)gy - 11, HEX(0xfffadc)); }
    im.set(21, (int)gy - 6, body.dp);                                                                    // the nostril
    thin(im, 22.f, gy - 3.8f, 16.f, gy - 3.5f, body.dp);                                                 // the mouth
    im.set(14, (int)gy - 6, mixc(body.sh, body.dp, 0.4f)); im.set(15, (int)gy - 6, body.sh);             // the eardrum
    if (sac > 0.02f) {                                                                                   // the throat sac: a pale balloon under the chin that swells
        const float sr = 1.6f + sac * 4.4f;
        ball(im, 19.5f + sac * 0.8f, gy - 2.2f + sac * 2.2f, sr, sr * 0.9f, 0.f, sacT);
        im.set((int)(19.f - sac * 1.2f), (int)(gy - 3.f + sac * 1.5f), sacT.hi);
        thin(im, 22.f, gy - 3.8f, 16.f, gy - 3.5f, body.dp);
    }
    ball(im, 15.5f, gy - 1.3f, 1.8f, 1.2f, 0.f, body);                                                   // the front foot
    finish(im, SW_CFROG_K, CF_AX + 0.5f, 18.f);
    return im;
}

}  // namespace swlm::wl
