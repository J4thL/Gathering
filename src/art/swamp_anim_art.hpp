// swamp_anim_art.hpp - the swamp's animated sprites: every landmark and the common scenery, each drawn as SW_FRAMES frames that loop (see swamp_anim_core.hpp for how
// a frame is laid together). Everything is cell shaded like the still pictures: flat tones in blocks, hard light and shadow edges, no dither; the moving parts are
// drawn from the same palettes, so a frame differs from the next only where something moves.
//
//   CHAPEL       the bell swings in the belfry (a pendulum, the clapper lagging behind it) and sheds a pair of sound arcs at each end of its swing; ivy and the reeds sway;
//                glints run along the waterline and across the flooded door; drops fall from the ledges and splash.
//   RUNE STONE   a pulse of light runs round the rune ring, the stone's teal glow breathes (three levels), motes of cold light rise from it and the specks in the moss twinkle.
//   SHED         the lantern swings and flickers and warms the wall round it, pelts and the fish rack sway, moss hangs from the eaves, steam curls off the pot.
//   GATOR DEN    reeds sway, the eggs glint one after the other, a gator's eyes rise out of the wallow, blink and sink, with rings and bubbles.
//   PUNT         the hull pitches on the water and rides up and down, the mooring line goes slack and taut, rings of ripples spread.
//   REEDS, FERN, GLOW CAPS, WITCH TREE, STILT HUT and the bog's bubbles follow in this file.
#pragma once
#include "art/swamp_glade_art.hpp"

namespace swlm {

// ---------------------------------------------------------------- the chapel
// ivy hanging from (v.x, v.y): the same curl and leaves as the still picture, swung out by a wave that runs down the strand
inline void vineSway(Img& im, const Vine& v, float a, float amp) {
    const float ph = hf(v.x, v.y, v.seed) * 6.f;
    for (int k = 0; k < v.len; k++) {
        const float t = (float)k / (float)v.len;
        const int px = v.x + (int)lroundf(sinf(k * 0.45f + ph) * 1.4f + amp * sinf(a + ph - k * 0.28f) * powf(t, 1.3f));
        im.set(px, v.y + k, IVY[1]);
        if (k % 5 == 2) {
            const int lx = (k / 5) & 1 ? px + 1 : px - 2;
            for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) im.set(lx + i, v.y + k + j, IVY[2]);
        }
    }
}

// the bell: bronze gone green, hung from the beam at (112.5, 39.5) and swung through angle th; drawn only where the belfry is dark (so it stays in its opening)
inline void chapelBell(Img& over, const Img& base, float th, float clap) {
    const float px = 112.5f, py = 39.5f, c = cosf(th), s = sinf(th);
    for (int y = 38; y < 66; y++)
        for (int x = 100; x < 126; x++) {
            const float u = x + 0.5f - px, v = y + 0.5f - py;
            const float lu = u * c + v * s, lv = -u * s + v * c;  // back into the bell's own frame
            const float yy = lv + py - 0.5f;
            if (yy < 0.5f + 39.5f || yy >= 55.f) continue;
            const float f = (yy - 40.f) / 14.f;
            const float hw = 2.4f + 5.2f * f * f + 1.4f * f;
            const float d = lu / hw;
            if (std::fabs(d) > 1.f) continue;
            if (base.get(x, y) != HEX(0x0d1517)) continue;
            const float l = 0.7f - 0.55f * d - 0.1f * f + 0.1f * (th > 0 ? -d : d) * 0.f;
            u32 col = l < 0.25f ? HEX(0x15281f) : l < 0.5f ? HEX(0x27483a) : l < 0.8f ? HEX(0x3f735a) : HEX(0x6aa583);
            if (yy >= 54.f - 0.001f) col = HEX(0x16241e);       // the mouth
            else if (std::fabs(d) > 0.82f && l > 0.5f) col = HEX(0x6aa583);  // a lit rim on the side the light is on
            over.set(x, y, col);
        }
    // the clapper: a second, slower pendulum from inside the bell; its ball shows below the mouth
    const float cth = th * 0.4f + clap, cx0 = 112.5f + (px - 112.5f) * 0.f, cy0 = 46.f;
    const float len = 11.5f;
    const int bx = (int)lroundf(cx0 + len * sinf(cth) + 0.f), by = (int)lroundf(cy0 + len * cosf(cth));
    if (by > 54) {
        auto put = [&](int x, int y, u32 c) { if (base.get(x, y) == HEX(0x0d1517)) over.set(x, y, c); };
        put(bx, by, HEX(0x6a5030)); put(bx + 1, by, HEX(0x4b3720));
        put(bx, by + 1, HEX(0x4b3720)); put(bx - 1, by + 1, HEX(0x6a5030));
    }
}

inline Img mkChapelFrame(int f) {
    static ChapelDyn D;
    static Img base;
    static bool built = false;
    if (!built) { base = mkDrownedChapel(&D); built = true; }
    const unsigned seed = 0xC4A9Eu;
    const float a = swAng(f);
    Img under(base.w, base.h), over(base.w, base.h), fx(base.w, base.h);
    static const ReedStyle DRY{HEX(0x2f2a18), HEX(0x4a4128), HEX(0x6a5d36), HEX(0x8a7a48), HEX(0xa89a64), HEX(0x2e1c10), HEX(0x4a2f1c), HEX(0x6a4527)};
    for (const Clump& c : D.reeds) reedClump(under, c.x, c.y, c.blades, c.hMin, c.hSpan, c.spread, c.seed, a, 1.5f, DRY, 0);
    for (const Vine& v : D.vines) vineSway(over, v, a, 1.8f);
    // the bell: one swing a loop, 0.36 rad each way, the clapper a quarter-loop behind
    const float th = 0.36f * sinf(a);
    chapelBell(over, base, th, 0.7f * sinf(a - 1.2f));
    // sound arcs at the ends of the swing
    const int ext = (f == 4 || f == 12) ? 1 : (f == 5 || f == 13) ? 2 : 0;
    if (ext) {
        const int sd = (f < 8) ? 1 : -1;  // the side it has just struck
        const int a0 = ext == 1 ? 150 : 90;
        for (int k = 0; k < 3; k++) {
            const int ax = sd > 0 ? 123 + ext * 2 - (k == 1 ? 0 : 1) : 102 - ext * 2 + (k == 1 ? 0 : 1);
            fx.set(ax, 45 + k * 3 - ext, RGBA(200, 240, 225, a0));
            fx.set(ax + (sd > 0 ? 1 : -1), 46 + k * 3 - ext, RGBA(200, 240, 225, a0 / 2));
        }
    }
    // glints on the waterline: pale 2 x 1 flecks that blink on for three frames, each at its own time
    auto lineY = [](int x) { return 88 + (int)lroundf(2.f * sinf(x * 0.33f)); };
    for (int i = 0; i < 12; i++) {
        const int x = 24 + (int)(hf(i, 5, seed + 801u) * 104.f), y = lineY(x) + 1;
        const int t = ((f + i * 5) % SW_FRAMES);
        if (t > 2 || !cA(base.get(x, y)) || base.get(x, y) == OUTL) continue;
        fx.set(x, y, RGBA(190, 235, 215, t == 1 ? 230 : 150));
        if (t == 1 && cA(base.get(x + 1, y)) && base.get(x + 1, y) != OUTL) fx.set(x + 1, y, RGBA(190, 235, 215, 190));
    }
    // the flooded door: rows of ripple dashes drifting slowly over the standing water
    for (int x = 60; x < 81; x++) {
        const u32 c94 = base.get(x, 94), c95 = base.get(x, 95);
        if (c94 == HEX(0x24403c) || c94 == HEX(0x6fa89a)) over.set(x, 94, ((x + (f >> 1)) & 7) < 3 ? HEX(0x6fa89a) : HEX(0x24403c));
        if (c95 == HEX(0x24403c)) over.set(x, 95, ((x + 4 - (f >> 1)) & 7) < 2 ? HEX(0x35655e) : HEX(0x24403c));
    }
    // drops: from three ledges, falling down the wall face and splashing on the water (each on its own clock)
    static const int DX[3] = {43, 94, 121};
    for (int i = 0; i < 3; i++) {
        int y0 = -1;
        for (int y = 24; y < 80; y++) if (cA(base.get(DX[i], y))) { y0 = y; break; }
        if (y0 < 0) continue;
        const int t = (f + i * 6) % SW_FRAMES, wl = lineY(DX[i]);
        const int y = y0 + 3 + t * 4;
        if (t < 8 && y < wl - 1) {
            fx.set(DX[i], y, RGBA(185, 232, 214, 210));
            if (t > 1) fx.set(DX[i], y - 1, RGBA(185, 232, 214, 110));
        } else if (t >= 8 && t < 11 && y0 + 3 + 7 * 4 >= wl - 6) {  // the splash: a ring that spreads over three frames
            const int r = t - 7;
            for (int dx = -r; dx <= r; dx += r) fx.set(DX[i] + dx, wl, RGBA(200, 240, 225, 170 - 40 * r));
        }
    }
    return composeFrame(base, &under, &over, &fx);
}

// ---------------------------------------------------------------- the rune stone
constexpr int STONE_PAD = 16;  // room above the stone for the motes that rise off it

inline Img mkWispStoneFrame(int f) {
    static std::vector<std::pair<int, int>> specks;
    static Img base;
    static bool built = false;
    if (!built) { base = mkWispStone(&specks); built = true; }
    static const u32 TS[6] = {HEX(0x16302f), HEX(0x24504c), HEX(0x2f6a62), HEX(0x4a9488), HEX(0x6cc0ae), HEX(0x9ee6d2)};
    static const u32 TS2[6] = {HEX(0x142a2a), HEX(0x1f4442), HEX(0x2a5a56), HEX(0x3f7f76), HEX(0x5aa596), HEX(0x84c8b6)};
    const float a = swAng(f), rx = 33.f, ry = 33.f, R = 7.f;
    const int lvl = sinf(a) > 0.45f ? 2 : sinf(a) < -0.45f ? 0 : 1;  // how far the glow soaked into the stone reaches
    Img b = base;
    auto idx = [](const u32* arr, u32 c) { for (int i = 0; i < 6; i++) if (arr[i] == c) return i; return -1; };
    for (int y = (int)(ry - R - 5); y <= (int)(ry + R + 5); y++)
        for (int x = (int)(rx - R - 5); x <= (int)(rx + R + 5); x++) {
            const u32 c = b.get(x, y);
            if (cA(c) < 255) continue;
            const float d = hypotf(x + 0.5f - rx, y + 0.5f - ry);
            const float ang = atan2f(y + 0.5f - ry, x + 0.5f - rx);
            if (d < R + 1.1f) {  // the ring, its inner ring and the hub: a light that runs round it, twelve arcs, and the whole ring a notch brighter at the glow's peak
                const int ci = idx(CAP, c);
                if (ci < 0) continue;
                const int sector = ((int)floorf((ang + 3.14159f) / 6.28319f * 12.f) % 12 + 12) % 12;
                float p = (float)f / SW_FRAMES - (float)sector / 12.f;
                p -= floorf(p);
                const int br = p < 0.07f ? 3 : p < 0.2f ? 2 : p < 0.4f ? 1 : 0;
                const int hub = d < 2.f ? 1 : 0;  // the hub breathes with the glow, not with the run
                const int delta = hub ? (lvl - 1) : (br - 2 + (lvl == 2 ? 1 : 0));
                b.set(x, y, CAP[std::max(1, std::min(5, ci + delta))]);
                continue;
            }
            const int t1 = idx(TS, c), t2 = idx(TS2, c), t0 = idx(STONE, c);
            if (lvl == 0) { if (t1 >= 0) b.set(x, y, TS2[t1]); else if (t2 >= 0) b.set(x, y, STONE[t2]); }
            else if (lvl == 2 && t0 >= 0 && d >= R + 2.6f && d < R + 3.9f) b.set(x, y, TS2[t0]);
        }
    Img bp = padTop(b, STONE_PAD), fx(bp.w, bp.h);
    // motes of cold light rising off the head of the stone, drifting a little from side to side, fading as they climb
    static const int MX[6] = {24, 41, 32, 46, 19, 36}, MY[6] = {26, 22, 14, 36, 38, 30};
    for (int i = 0; i < 6; i++) {
        const int t = (f + i * 3) % SW_FRAMES;
        const int x = MX[i] + (int)lroundf(2.4f * sinf(t * 0.45f + i * 1.7f)), y = MY[i] + STONE_PAD - (int)lroundf(t * 1.05f);
        const int al = (int)(230.f * powf(1.f - (float)t / SW_FRAMES, 0.8f));
        fx.set(x, y, ((t < 9 ? CAP[5] : CAP[4]) & 0x00FFFFFFu) | ((unsigned)al << 24));
        if (t < 10) { fx.set(x + 1, y, (CAP[4] & 0x00FFFFFFu) | ((unsigned)(al * 3 / 4) << 24)); fx.set(x, y + 1, (CAP[3] & 0x00FFFFFFu) | ((unsigned)(al / 2) << 24)); }
    }
    // the specks in the moss at the foot: each flares and fades on its own clock
    for (size_t i = 0; i < specks.size(); i++) {
        const int t = (f + (int)i * 5) % SW_FRAMES;
        if (t >= 8) continue;
        const u32 c = t < 3 ? CAP[4] : CAP[3];
        const int al = t < 3 ? 255 : 170;
        fx.set(specks[i].first, specks[i].second + STONE_PAD, (c & 0x00FFFFFFu) | ((unsigned)al << 24));
        fx.set(specks[i].first + 1, specks[i].second + STONE_PAD, (c & 0x00FFFFFFu) | ((unsigned)al << 24));
    }
    return composeFrame(bp, nullptr, nullptr, &fx);
}

// ---------------------------------------------------------------- glow caps
constexpr int GLOWCAP_PAD = 16;  // room above the caps for their spores

inline Img mkGlowCapFrame(int look, int f) {
    std::vector<std::pair<float, float>> tops;
    const Img im = mkGlowCap(look, f, &tops);
    Img b = padTop(im, GLOWCAP_PAD), fx(b.w, b.h);
    const unsigned seed = 0x5B0u + (unsigned)look * 71u;
    for (int i = 0; i < 4 && !tops.empty(); i++) {  // spores: a pale mote lifts off a cap, sways and fades
        const auto& tp = tops[(size_t)i % tops.size()];
        const int t = (f + i * 4) % SW_FRAMES;
        const int x = (int)lroundf(tp.first + (hf(i, 1, seed) - 0.5f) * 4.f + 2.2f * sinf(t * 0.5f + i * 2.1f));
        const int y = (int)lroundf(tp.second) + GLOWCAP_PAD - 2 - (int)lroundf(t * 0.95f);
        const int al = (int)(220.f * (1.f - (float)t / SW_FRAMES));
        fx.set(x, y, (CAP[5] & 0x00FFFFFFu) | ((unsigned)al << 24));
        if (t < 9) { fx.set(x + 1, y, (CAP[4] & 0x00FFFFFFu) | ((unsigned)(al * 3 / 4) << 24)); fx.set(x, y + 1, (CAP[3] & 0x00FFFFFFu) | ((unsigned)(al / 2) << 24)); }
    }
    return composeFrame(b, nullptr, nullptr, &fx);
}

// ---------------------------------------------------------------- the trapper's shed
inline Img mkShedFrame(int f) {
    static Img base;
    static bool built = false;
    if (!built) { base = mkTrapperShed(true); built = true; }
    const unsigned seed = 0x7A9E5u;
    const float a = swAng(f);
    const int q = flick(f, seed);  // the lantern's flame, 0 low .. 2 high
    Img b = base;
    tintDisc(b, 96.f, 50.f, 5.f + q * 1.5f, 11.f + q * 2.f, RGBA(255, 200, 112), 0.30f, 0.14f);  // the wall and the barrels take its warmth
    Img over(b.w, b.h), fx(b.w, b.h);
    // pelts on the rack: a stretched hide each, hanging from the pole (a shear that grows towards the free end); the long green-grey one is a gator's and moves least
    struct Pelt { int x, len, w; u32 c0, c1; float amp, ph; };
    const Pelt P[] = {{7, 24, 7, HEX(0x5b4128), HEX(0x7a5a38), 1.f, 0.f}, {14, 18, 6, HEX(0x3f3a2a), HEX(0x5a5340), 1.2f, 1.1f}, {21, 30, 7, HEX(0x4a5a3a), HEX(0x6a7c50), 0.7f, 2.3f}};
    for (int i = 0; i < 3; i++) {
        for (int y = 0; y < P[i].len; y++) {
            const float t = (float)y / P[i].len;
            const float hw = P[i].w * 0.5f * (t < 0.2f ? 0.6f + 2.f * t : t > 0.8f ? 1.f - (t - 0.8f) * 3.f : 1.f);
            const int sh = (int)lroundf(P[i].amp * 2.4f * sinf(a + P[i].ph) * powf(t, 1.3f));
            for (int x = -(int)hw - 1; x <= (int)hw; x++) {
                if (std::fabs(x + 0.5f) > hw) continue;
                const float l = 0.6f - 0.18f * x;
                u32 c = l < 0.4f ? P[i].c0 : P[i].c1;
                if (i == 2 && (y % 5 == 2) && l > 0.35f) c = HEX(0x2a3322);
                over.set(P[i].x + x + sh, 34 + y, c);
            }
        }
        for (int k = 0; k < 4; k++) over.set(P[i].x + (k & 1 ? -1 : 1) * (k / 2), 33, HEX(0x1d150e));
    }
    for (int fi = 0; fi < 3; fi++) {  // the string of dried fish, each turning a little on its own line
        const int fy = 34 + fi * 7, sh = (int)lroundf(1.3f * sinf(a * 2.f + fi * 1.9f));
        for (int j = 0; j < 2; j++) over.set(25, fy - 2 + j, WOODC[1]);
        for (int j = 0; j < 6; j++) for (int i = -1; i <= 1; i++) if (!(std::abs(i) == 1 && (j == 0 || j == 5))) over.set(25 + i - (fi & 1) + sh, fy + j, i < 0 ? HEX(0xc2c8bb) : (j < 3 ? HEX(0x8d968a) : HEX(0x6f7a6e)));
        over.set(25 - (fi & 1) + sh, fy + 6, HEX(0x6f7a6e));
    }
    // grey moss hanging from the eaves: strands that sway on a wave running down them
    static const int MXs[8] = {27, 37, 47, 58, 69, 78, 87, 95};
    for (int i = 0; i < 8; i++) {
        int y0 = -1;
        for (int y = 34; y < 48; y++) if (cA(b.get(MXs[i], y))) y0 = y;
        if (y0 < 0) continue;
        const int len = 5 + (int)(hf(i, 2, seed + 55u) * 6.f);
        for (int k = 1; k <= len; k++) {
            const float t = (float)k / len;
            const int x = MXs[i] + (int)lroundf(1.3f * sinf(a + i * 0.9f - k * 0.35f) * t);
            over.set(x, y0 + k, cypress::MOSS[t > 0.75f ? 2 : (k & 2 ? 1 : 0)]);
            if (len > 7 && k < len - 2 && k % 3 == 1) over.set(x + 1, y0 + k, cypress::MOSS[2]);
        }
    }
    // the lantern: on its hook at the roof's corner, swinging a pixel each way, the flame low, middle or high
    {
        const int dx = (int)lroundf(1.1f * sinf(a + 0.6f));
        static const u32 TOP[3] = {HEX(0xffe3a0), HEX(0xffd777), HEX(0xfff0c4)}, BOT[3] = {HEX(0xe89a38), HEX(0xf0a840), HEX(0xffbc50)};
        for (int j = 0; j < 8; j++) for (int i = 0; i < 6; i++) {
            const bool fr = i == 0 || i == 5 || j == 0 || j == 7;
            over.set(93 + i + dx, 46 + j, fr ? HEX(0x2a2218) : (j < 4 ? TOP[q] : BOT[q]));
        }
        for (int i = 1; i < 5; i++) over.set(93 + i + dx, 45, HEX(0x2a2218));  // the cap
        over.set(96 + dx / 2, 44, WOODC[1]);
        for (int i = 0; i < 3; i++) fx.set(94 + i + dx, 51 + (q == 2 ? 1 : 0), RGBA(255, 250, 220, q == 0 ? 90 : 170));  // the flame's bright core
    }
    // steam off the pot on the bench
    for (int i = 0; i < 3; i++) {
        const int t = (f + i * 5) % SW_FRAMES;
        const int x = 75 + (int)lroundf(2.f * sinf(t * 0.5f + i * 2.f) + t * 0.12f * (i - 1)), y = 60 - (int)lroundf(t * 0.95f);
        const int al = (int)(200.f * (1.f - (float)t / SW_FRAMES));
        fx.set(x, y, RGBA(232, 238, 228, al));
        if (t < 8) { fx.set(x + 1, y, RGBA(214, 224, 216, al * 3 / 4)); fx.set(x, y + 1, RGBA(214, 224, 216, al / 2)); }
    }
    return composeFrame(b, nullptr, &over, &fx);
}

// ---------------------------------------------------------------- the gator den
inline Img mkGatorDenFrame(int f) {
    static DenDyn D;
    static Img base;
    static bool built = false;
    if (!built) { base = mkGatorDen(&D); built = true; }
    const float a = swAng(f);
    Img under(base.w, base.h), over(base.w, base.h), fx(base.w, base.h);
    static const ReedStyle DRY{HEX(0x2f2a18), HEX(0x4a4128), HEX(0x6a5d36), HEX(0x8a7a48), HEX(0xa89a64), HEX(0x2e1c10), HEX(0x4a2f1c), HEX(0x6a4527)};
    for (const Clump& c : D.back) reedClump(under, c.x, c.y, c.blades, c.hMin, c.hSpan, c.spread, c.seed, a, 1.7f, DRY, 3);
    for (const Clump& c : D.front) reedClump(over, c.x, c.y, c.blades, c.hMin, c.hSpan, c.spread, c.seed, a, 1.2f, DRY, 0);
    // a glint runs over the eggs one after another
    for (int i = 0; i < 4; i++) {
        const int t = ((f - i * 4) % SW_FRAMES + SW_FRAMES) % SW_FRAMES;
        if (t > 2) continue;
        const int ex = (int)D.egg[i][0] - 1, ey = (int)D.egg[i][1] - 2;
        fx.set(ex, ey, RGBA(255, 255, 240, t == 1 ? 255 : 170));
        fx.set(ex, ey + 1, RGBA(255, 255, 240, t == 1 ? 200 : 110));
    }
    // the gator in the wallow: its eyes come up, look, blink, and sink with rings and bubbles. The water's surface is y = 77; nothing below it shows
    const int hx = 116, sy = 77;
    int k = 0;  // how far it stands out of the water, 0 = under
    if (f >= 1 && f <= 3) k = f; else if (f >= 4 && f <= 9) k = 3; else if (f >= 10 && f <= 12) k = 13 - f;
    if (k > 0) {
        const bool blink = f == 7 || f == 8;
        auto px = [&](int x, int y, u32 c) { if (y < sy) over.set(x, y, c); };
        for (int e = 0; e < 2; e++) {  // two eye bumps, 3 x 2: a lit crown with the eye in it, a dark row under
            const int x0 = e == 0 ? hx - 6 : hx + 3, y0 = sy - 1 - (k - 1);
            px(x0, y0, HEX(0x4a5f36)); px(x0 + 1, y0, blink ? HEX(0x4a5f36) : HEX(0xe6c24a)); px(x0 + 2, y0, HEX(0x4a5f36));
            px(x0, y0 + 1, HEX(0x2c3a20)); px(x0 + 1, y0 + 1, blink ? HEX(0x2c3a20) : HEX(0x1a1810)); px(x0 + 2, y0 + 1, HEX(0x2c3a20));
        }
        if (k >= 3) {  // the snout's ridge between and below the eyes, the nostrils on it
            for (int x = hx - 3; x <= hx + 3; x++) px(x, sy - 1, x == hx - 1 || x == hx + 1 ? HEX(0x1a2214) : HEX(0x3f5230));
        }
    }
    auto ring = [&](int r, int al) {  // a ring of ripple on the surface, flattened
        for (int i = 0; i < 24; i++) {
            const float an = i / 24.f * 6.2832f;
            const int x = hx + (int)lroundf(cosf(an) * (3 + r * 2.6f)), y = sy + 1 + (int)lroundf(sinf(an) * (0.6f + r * 0.9f));
            if (i % 3 != 2 && !cA(under.get(x, y)) && base.get(x, y) != OUTL) fx.set(x, y, RGBA(170, 215, 200, al));
        }
    };
    if (f >= 1 && f <= 5) ring(f - 1, 170 - (f - 1) * 30);
    if (f >= 10 && f <= 14) ring(f - 10, 170 - (f - 10) * 30);
    for (int i = 0; i < 3; i++) {  // bubbles rise from where it went under
        const int t = f - 12 - i;
        if (t < 0 || t > 5) continue;
        const int bx = hx - 3 + i * 3 + (t & 1), by = sy - 1 - t;
        fx.set(bx, by, RGBA(200, 235, 220, 200 - t * 30));
        if (t < 2) fx.set(bx + 1, by, RGBA(200, 235, 220, 120));
    }
    return composeFrame(base, &under, &over, &fx);
}

// ---------------------------------------------------------------- the punt
inline Img mkPuntFrame(int f) {
    static Img hull;
    static bool built = false;
    if (!built) { hull = mkPunt(true); built = true; }
    const float a = swAng(f);
    const float cx = 42.f, cy = 24.f;
    // the hull pitches about its middle (the bow rises as the stern sinks) and rides up and down: each column of the picture moves whole, so the pixel art keeps its shapes
    const float pitch = 1.7f * sinf(a), bob = 0.8f * sinf(a * 2.f + 0.9f);
    Img b(hull.w, hull.h);
    auto shift = [&](int x) { return (int)lroundf(pitch * (x - cx) / 34.f + bob); };
    for (int x = 0; x < hull.w; x++) {
        const int sh = shift(x);
        for (int y = 0; y < hull.h; y++) { const u32 c = hull.get(x, y); if (cA(c)) b.set(x, y + sh, c); }
    }
    Img over(b.w, b.h), fx(b.w, b.h);
    // the mooring line, from a ring on the pier to the stern: slack when the stern is near, taut when it swings away
    {
        const float tension = 0.5f - 0.5f * sinf(a);  // 0 slack .. 1 taut
        const int ex = 8, ey = (int)cy - 1 + shift(8), sx = 0, sey = 13;
        for (int i = 0; i <= 12; i++) {
            const float t = i / 12.f;
            const int x = (int)lroundf(sx + (ex - sx) * t), y = (int)lroundf(sey + (ey - sey) * t + (1.f - tension) * 3.2f * sinf(t * 3.1416f));
            over.set(x, y, HEX(0xb59a62)); over.set(x, y + 1, HEX(0x6a5030));
        }
    }
    // rings of ripple spreading from the hull: two sets half a loop apart, each growing and fading, broken into arcs
    for (int ringK = 0; ringK < 2; ringK++) {
        float p = (float)f / SW_FRAMES + ringK * 0.5f;
        p -= floorf(p);
        const float rr = 0.80f + 0.5f * p;
        const int al = (int)(110.f * (1.f - p));
        for (int y = 0; y < b.h; y++)
            for (int x = 0; x < b.w; x++) {
                const float nx = (x + 0.5f - cx) / 40.f, ny = (y + 0.5f - cy) / 14.f;
                const float d = sqrtf(nx * nx + ny * ny);
                if (std::fabs(d - rr) > 0.035f || (nx < 0.5f && nx > -0.5f)) continue;
                if (hf((int)((atan2f(ny, nx) + 3.2f) * 3.f), ringK + (int)(p * 2.f), 0x9B27u) > 0.55f) continue;
                if (cA(b.get(x, y))) continue;
                fx.set(x, y, RGBA(190, 225, 210, al));
            }
    }
    // a little slop at the waterline: pale flecks that come and go along the near side
    for (int i = 0; i < 5; i++) {
        const int t = (f + i * 3) % SW_FRAMES;
        if (t > 2) continue;
        const int x = 14 + i * 13, y = (int)cy + 9 + shift(x) + (i & 1);
        if (!cA(b.get(x, y))) fx.set(x, y, RGBA(210, 238, 226, t == 1 ? 200 : 120)), fx.set(x + 1, y, RGBA(210, 238, 226, t == 1 ? 140 : 80));
    }
    return composeFrame(b, nullptr, &over, &fx);
}

// ---------------------------------------------------------------- reeds (the scenery: cattail clumps along the water)
constexpr int REEDS_W = 30, REEDS_H = 36, REEDS_AX = 15, REEDS_AY = 33, REEDS_LOOKS = 2;

inline Img mkReedsFrame(int look, int f) {
    static const ReedStyle GREEN{HEX(0x1f3a22), HEX(0x33582e), HEX(0x4f7a3a), HEX(0x78a24c), HEX(0xb4d878), HEX(0x2e1c10), HEX(0x5a3820), HEX(0x8a5e30)};
    const unsigned seed = 0xEED5u + (unsigned)look * 97u;
    const float a = swAng(f);
    Img foot(REEDS_W, REEDS_H), blades(REEDS_W, REEDS_H);
    // the foot: a small heap of wet mud with a cap of moss, in three flat bands
    for (int y = REEDS_AY - 3; y <= REEDS_AY + 2; y++)
        for (int x = 2; x < REEDS_W - 2; x++) {
            const float nx = (x + 0.5f - REEDS_AX) / 9.f, ny = (y + 0.5f - REEDS_AY) / 2.6f;
            const float e = nx * nx + ny * ny + (hf(x >> 1, y, seed + 7u) - 0.5f) * 0.25f;
            if (e > 1.f) continue;
            foot.set(x, y, ny > 0.35f ? HEX(0x20231a) : ny > -0.35f ? HEX(0x2f3322) : (nx < 0.2f ? HEX(0x56693b) : HEX(0x3f5130)));
        }
    if (look == 0) reedClump(blades, (float)REEDS_AX, (float)REEDS_AY, 5, 20.f, 11.f, 4.2f, seed, a, 2.0f, GREEN, 2);
    else { reedClump(blades, (float)REEDS_AX - 5.f, (float)REEDS_AY, 3, 13.f, 7.f, 3.6f, seed, a, 1.7f, GREEN, 2); reedClump(blades, (float)REEDS_AX + 5.f, (float)REEDS_AY - 1.f, 4, 17.f, 11.f, 3.6f, seed + 31u, a + 1.3f, 1.9f, GREEN, 2); }
    return composeFrame(foot, nullptr, &blades, nullptr);
}

// ---------------------------------------------------------------- the swamp fern
constexpr int FERN_W = 32, FERN_H = 30, FERN_AX = 16, FERN_AY = 20;

inline Img mkFernFrame(int f) {
    const u32 DK = HEX(0x1d4a26), MD = HEX(0x3f8a36), LT = HEX(0x6ab848), HL = HEX(0xb2e46c);
    const unsigned seed = 0xFE12u;
    Img im(FERN_W, FERN_H);
    const float a = swAng(f), cx = FERN_AX, cy = FERN_AY - 5.f;
    constexpr int N = 10;
    struct Fr { float ang, L, ph; };
    Fr fr[N];
    for (int k = 0; k < N; k++) fr[k] = {6.2832f * k / N + (hf(k, 1, seed) - 0.5f) * 0.3f, 12.5f + 3.f * hf(k, 2, seed), hf(k, 3, seed) * 6.2832f};
    std::sort(fr, fr + N, [](const Fr& p, const Fr& q) { return sinf(p.ang) < sinf(q.ang); });  // far fronds first
    for (int k = 0; k < N; k++) {
        const float ang = fr[k].ang + 0.12f * sinf(a + fr[k].ph);  // the whole frond swings
        const float ux = cosf(ang), uy = sinf(ang) * 0.6f, ul = sqrtf(ux * ux + uy * uy);
        const float tx = ux / ul, ty = uy / ul, px = -ty, py = tx;
        const float lit = -(px * -0.5f + py * -0.85f) >= 0.f ? 1.f : -1.f;  // which side of the frond faces the light
        const int n = (int)(fr[k].L * 2.f);
        for (int s = 1; s <= n; s++) {
            const float t = (float)s / n;
            const float droop = t * t * (1.8f + 1.1f * sinf(a + fr[k].ph + 1.f));  // the tip bobs
            const float x = cx + cosf(ang) * fr[k].L * t, y = cy + sinf(ang) * 0.6f * fr[k].L * t + droop - 2.6f * sinf(t * 3.1416f) * (sinf(ang) < 0 ? 0.6f : 0.2f);
            float w = 2.2f * powf(1.f - t, 0.7f) + 0.6f;
            if ((s / 2) & 1) w -= 0.9f;  // the pinnae: the blade's edge is serrated in 2-step teeth
            for (int o = -(int)ceilf(w); o <= (int)ceilf(w); o++) {
                if (std::fabs((float)o) > w) continue;
                const float side = o * lit;
                im.set((int)lroundf(x + px * o), (int)lroundf(y + py * o), side > w * 0.3f ? LT : side > -w * 0.4f ? MD : DK);
            }
        }
        const float tipx = cx + cosf(ang) * fr[k].L, tipy = cy + sinf(ang) * 0.6f * fr[k].L + 1.8f;
        if (lit > 0.f) im.set((int)lroundf(tipx), (int)lroundf(tipy), HL);
    }
    im.ellipse(cx, cy + 1.f, 2.8f, 1.8f, DK);
    despeckle(im);
    outline(im, HEX(0x12301a));
    return im;
}

// ---------------------------------------------------------------- bubbles breaking in the bog
constexpr int BUBBLE_W = 14, BUBBLE_H = 14, BUBBLE_AX = 7, BUBBLE_AY = 9;

inline Img mkBubblesFrame(int f) {
    Img im(BUBBLE_W, BUBBLE_H);
    const float cx = 7.f, cy = 9.f;
    const float t = (float)f / SW_FRAMES;
    auto ring = [&](float rx, float ry, u32 c) {
        for (int i = 0; i < 28; i++) { const float an = i / 28.f * 6.2832f; im.set((int)floorf(cx + cosf(an) * rx), (int)floorf(cy + sinf(an) * ry), c); }
    };
    if (t < 0.5f) {  // a darker patch swells on the surface: a flat murky disc, and the bubble coming up under it
        const float k = t / 0.5f;
        im.ellipse(cx, cy, 2.f + 3.2f * k, 1.f + 1.4f * k, RGBA(46, 64, 52, 255));
        if (k > 0.25f) {
            const float r = 1.2f + 2.f * (k - 0.25f) / 0.75f, by = cy - 1.f - 2.5f * k;
            im.ellipse(cx, by, r, r, RGBA(120, 160, 140, 255));
            im.ellipse(cx - 0.5f, by - 0.5f, r * 0.6f, r * 0.6f, RGBA(176, 214, 196, 255));
            im.set((int)floorf(cx - r * 0.5f), (int)floorf(by - r * 0.5f), RGBA(240, 255, 246, 255));
        }
    } else if (t < 0.68f) {  // the pop: a spray of droplets and a ring
        const float k = (t - 0.5f) / 0.18f;
        ring(2.f + 4.5f * k, 1.f + 1.7f * k, RGBA(150, 188, 168, (int)(230 - 120 * k)));
        for (int i = 0; i < 6; i++) {
            const float an = -3.14159f * (0.15f + 0.7f * i / 5.f), d = 2.f + 3.2f * k;
            im.set((int)floorf(cx + cosf(an) * d * 1.1f), (int)floorf(cy - 1.f + sinf(an) * d * 1.4f + 2.2f * k * k), RGBA(204, 232, 218, (int)(255 - 120 * k)));
        }
    } else if (t < 0.85f) {  // the ring thins out on the water
        const float k = (t - 0.68f) / 0.17f;
        ring(6.5f + 1.2f * k, 2.7f + 0.5f * k, RGBA(130, 170, 150, (int)(110 * (1.f - k))));
    }
    return im;
}

// ---------------------------------------------------------------- the witch tree
constexpr int WITCH_W = 72, WITCH_H = 80, WITCH_AX = 36, WITCH_AY = 72;

struct WitchDyn {
    struct Strand { int x, y, len; unsigned seed; };
    struct Charm { int x, y, kind; float ph; };
    std::vector<Strand> moss;
    std::vector<Charm> charms;
};

// a limb: a thick curve from (x0, y0) to (x1, y1), bowed by bend, tapering from r0 to r1; three nested discs (shade, body, a lit upper edge) so the bark has bands
inline void limb(Img& im, float x0, float y0, float x1, float y1, float r0, float r1, float bend) {
    const int n = (int)(hypotf(x1 - x0, y1 - y0) * 1.6f) + 2;
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i <= n; i++) {
            const float t = (float)i / n;
            const float x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t + bend * sinf(t * 3.1416f);
            const float r = r0 + (r1 - r0) * t;
            if (pass == 0) disc(im, x, y, r, cypress::BARK[1]);
            else if (pass == 1 && r > 1.4f) disc(im, x - 0.4f, y - 0.5f, r - 0.9f, cypress::BARK[2]);
            else if (pass == 2 && r > 2.3f) disc(im, x - 0.9f, y - 1.f, r - 1.9f, cypress::BARK[3]);
        }
}

inline Img mkWitchBase(WitchDyn* d) {
    using cypress::BARK;
    Img im(WITCH_W, WITCH_H);
    const unsigned seed = 0x817C4u;
    const float ground = 72.f;
    auto cxAt = [&](float y) { return 36.f + 2.2f * sinf(y * 0.11f); };
    // trunk: a gnarled column, flaring into roots; bark in cells (3 wide, 5 high) of a lighter or darker tone, long furrows between
    for (int y = 22; y <= (int)ground; y++) {
        const float flare = y > 60 ? (y - 60) * 0.55f : 0.f;
        const float hw = 6.5f + 2.2f * sinf(y * 0.21f) + (y - 22) * 0.07f + flare + (y < 30 ? (30 - y) * -0.25f : 0.f);
        const float c = cxAt((float)y);
        for (int x = (int)(c - hw); x <= (int)(c + hw); x++) {
            const float nx = (x + 0.5f - c) / hw;
            float l = 0.64f - 0.52f * nx + (hf(x / 3, y / 5, seed) - 0.5f) * 0.3f;
            if (((x + (y / 9) * 2) % 5) == 0) l -= 0.2f;  // furrows that shift every few rows
            if (x == (int)(c - hw)) l += 0.1f;
            im.set(x, y, BARK[l < 0.15f ? 0 : l < 0.32f ? 1 : l < 0.52f ? 2 : l < 0.74f ? 3 : 4]);
        }
    }
    // the hollow: a pointed dark arch in the trunk with a lit rim on its left
    for (int y = 42; y <= 58; y++) {
        const float w = y < 47 ? 3.8f * sqrtf((y - 41.f) / 6.f) : 3.8f;
        const float c = cxAt((float)y);
        for (int x = (int)(c - w - 1.5f); x <= (int)(c + w + 1.5f); x++) {
            const float dx = x + 0.5f - c;
            if (std::fabs(dx) <= w) im.set(x, y, dx > 1.5f ? HEX(0x1c130c) : HEX(0x120c08));
            else if (dx < 0 && std::fabs(dx) <= w + 1.5f) im.set(x, y, BARK[4]);
            else if (dx > 0 && std::fabs(dx) <= w + 1.5f) im.set(x, y, BARK[0]);
        }
    }
    // limbs: eight thick ones reaching out and up, twisted (bowed), tapering to twigs; the far ones first
    struct L { float x0, y0, x1, y1, r0, r1, bend; };
    const L Ls[] = {{36, 34, 66, 12, 3.6f, 1.2f, -4.f}, {36, 28, 52, 3, 3.2f, 1.f, -3.f}, {36, 30, 22, 4, 3.4f, 1.f, -3.f},
                    {36, 38, 5, 16, 4.2f, 1.2f, -5.f}, {36, 42, 69, 36, 3.4f, 1.1f, 4.f}, {36, 44, 3, 38, 3.4f, 1.1f, 3.f},
                    {20, 22, 6, 24, 2.2f, 0.9f, 2.f}, {52, 20, 68, 22, 2.2f, 0.9f, 2.f}};
    for (const L& l : Ls) limb(im, l.x0, l.y0, l.x1, l.y1, l.r0, l.r1, l.bend);
    for (int i = 0; i < 8; i++) {  // twigs: a fork off each limb two thirds along, a thin line with a lit pixel beside it
        const L& l = Ls[i];
        const float t = 0.62f + 0.1f * hf(i, 1, seed + 5u);
        const float bx = l.x0 + (l.x1 - l.x0) * t, by = l.y0 + (l.y1 - l.y0) * t + l.bend * sinf(t * 3.1416f);
        const float dir = std::atan2(l.y1 - l.y0, l.x1 - l.x0) + (i & 1 ? 0.8f : -0.8f);
        for (int k = 1; k < 9; k++) { const int px = (int)(bx + cosf(dir) * k), py = (int)(by + sinf(dir) * k - k * 0.2f); im.set(px, py, BARK[1]); if (k < 6) im.set(px - 1, py - 1, BARK[3]); }
    }
    // roots: four thick ones creeping out of the foot over the ground
    for (int r = 0; r < 4; r++) {
        const float sd = r < 2 ? -1.f : 1.f, len = 12.f + 8.f * hf(r, 2, seed + 7u);
        limb(im, 36.f + sd * 8.f, 64.f, 36.f + sd * (10.f + len), ground + 1.f + (r & 1) * 2.f, 3.4f, 1.1f, -1.5f);
    }
    // moss: solid caps on every top edge (a lit row, then the body), thinning out with height
    for (int x = 0; x < WITCH_W; x++)
        for (int y = 2; y < 66; y++) {
            if (!cA(im.get(x, y)) || cA(im.get(x, y - 1))) continue;
            const int depth = (int)(vn(x * 0.35f, y * 0.1f, seed + 11u) * 3.6f - (y > 44 ? 1.2f : 0.f));
            for (int k = 0; k < depth; k++) if (cA(im.get(x, y + k))) im.set(x, y + k, k == 0 ? IVY[2] : IVY[1]);
        }
    despeckle(im);
    // dripping Spanish moss under the limbs (it sways: recorded) and the charms (they swing)
    if (d) {
        for (int x = 4; x < 69; x += 2) {
            if (hf(x, 3, seed + 21u) > 0.4f) continue;
            for (int y = 6; y < 54; y++)
                if (cA(im.get(x, y)) && !cA(im.get(x, y + 1)) && im.get(x, y) != OUTL) { d->moss.push_back({x, y + 1, 6 + (int)(hf(x, 4, seed + 22u) * 9.f), seed + (unsigned)x}); break; }
        }
        d->charms = {{14, 20, 0, 0.f}, {60, 15, 1, 2.1f}, {18, 34, 2, 4.2f}, {56, 40, 0, 1.2f}};
    }
    outline(im, OUTL);
    skirt(im, 36.f, ground + 1.f, 26.f, 5.f, seed + 200u, 0.8f, false);
    return im;
}

inline Img mkWitchFrame(int f) {
    static WitchDyn D;
    static Img base;
    static bool built = false;
    if (!built) { base = mkWitchBase(&D); built = true; }
    const float a = swAng(f);
    const unsigned seed = 0x817C4u;
    Img over(base.w, base.h), fx(base.w, base.h);
    // moss strands: grey-green, a wave running down each
    for (const auto& m : D.moss)
        for (int k = 0; k < m.len; k++) {
            const float t = (float)k / m.len;
            const int x = m.x + (int)lroundf(1.5f * sinf(a + m.x * 0.5f - k * 0.3f) * t);
            over.set(x, m.y + k, cypress::MOSS[t > 0.6f ? 2 : 1]);
            if (m.len > 9 && k > 1 && k < m.len - 3 && (k % 3) == 0) over.set(x + 1, m.y + k, cypress::MOSS[2]);
        }
    // charms on cords: each a pendulum with its own phase; a bone chime, a feather, a glass jar
    for (const auto& c : D.charms) {
        const float th = 0.3f * sinf(a + c.ph);
        const float L = 9.f;
        const float ex = c.x + L * sinf(th), ey = c.y + L * cosf(th);
        over.line(c.x, c.y, (int)lroundf(ex), (int)lroundf(ey), HEX(0xcfc7b0));
        const int x = (int)lroundf(ex), y = (int)lroundf(ey);
        if (c.kind == 0) {  // three bones that clink: the outer two swing a little out of step
            const int j1 = (int)lroundf(1.f * sinf(a * 2.f + c.ph)), j2 = -j1;
            for (int k = 0; k < 5; k++) { over.set(x - 2 + j1, y + k, k < 3 ? HEX(0xe8e0c8) : HEX(0xb8ae92)); over.set(x + 2 + j2, y + k, k < 3 ? HEX(0xe8e0c8) : HEX(0xb8ae92)); }
            for (int k = 0; k < 6; k++) over.set(x, y + k, k < 3 ? HEX(0xf4eedc) : HEX(0xb8ae92));
        } else if (c.kind == 1) {  // a feather: a quill with a teal vane, lit on the left
            for (int k = 0; k < 7; k++) { over.set(x, y + k, HEX(0xe8e0c8)); if (k > 0 && k < 6) { over.set(x - 1, y + k, HEX(0x4aa58a)); over.set(x + 1, y + k, HEX(0x2c6a5a)); } }
        } else {  // a jar of green glass with a glow in it
            for (int j = 0; j < 6; j++) for (int i = 0; i < 4; i++) over.set(x - 2 + i, y + j, j == 0 ? HEX(0x2a2218) : (i == 0 ? HEX(0x8ad4a4) : i == 3 ? HEX(0x2e6a50) : HEX(0x4a9c78)));
            const int g = flick(f, seed + 9u + (unsigned)c.x);
            over.set(x - 1, y + 3, g == 0 ? HEX(0x6ab88a) : HEX(0xd4ffc8)); over.set(x, y + 3, g == 2 ? HEX(0xf0ffe0) : HEX(0xa8f0b8)); over.set(x - 1, y + 4, HEX(0x6ab88a));
        }
    }
    // the eyes in the hollow: they open and shine in turn, glance left and right, and blink
    const int lvl = f < 4 ? 1 : f < 8 ? 2 : f < 12 ? 1 : 0;
    const bool blink = f == 9 || f == 10;
    const int gl = (f >= 3 && f <= 6) ? -1 : (f >= 12 && f <= 14) ? 1 : 0;
    if (!blink) {
        static const u32 EYE[3] = {HEX(0xb08a20), HEX(0xf2c94c), HEX(0xfff2a0)};
        for (int e = 0; e < 2; e++) {
            const int x0 = (e == 0 ? 33 : 38) + gl, y0 = 50;
            over.set(x0, y0, EYE[lvl]); over.set(x0 + 1, y0, EYE[lvl]);
            if (lvl == 2) { over.set(x0, y0 + 1, EYE[1]); over.set(x0 + 1, y0 + 1, EYE[1]); }
        }
    }
    // a faint green haze in the hollow round the eyes, in two flat bands
    for (int y = 42; y < 58; y++)
        for (int x = 30; x < 43; x++) {
            const u32 c = base.get(x, y);
            if (c != HEX(0x120c08) && c != HEX(0x1c130c)) continue;
            const float dd = hypotf(x + 0.5f - 36.f, y + 0.5f - 50.5f);
            if (dd < 2.8f) fx.set(x, y, RGBA(140, 255, 120, 38 + lvl * 20));
            else if (dd < 5.2f) fx.set(x, y, RGBA(140, 255, 120, 18 + lvl * 10));
        }
    // two witch-lights lift out of the hollow, drift and fade
    for (int i = 0; i < 2; i++) {
        const int t = (f + i * 8) % SW_FRAMES;
        const int x = 36 + (int)lroundf(2.6f * sinf(t * 0.45f + i * 3.f)), y = 44 - (int)lroundf(t * 1.1f);
        const int al = (int)(220.f * (1.f - (float)t / SW_FRAMES));
        fx.set(x, y, RGBA(190, 255, 170, al));
        if (t < 10) { fx.set(x + 1, y, RGBA(150, 240, 140, al * 3 / 4)); fx.set(x, y + 1, RGBA(150, 240, 140, al / 2)); }
    }
    return composeFrame(base, nullptr, &over, &fx);
}

// ---------------------------------------------------------------- the stilt hut
constexpr int STILT_W = 72, STILT_H = 92, STILT_AX = 36, STILT_AY = 88;

inline Img mkStiltBase() {
    Img im(STILT_W, STILT_H);
    constexpr int OX = 4, OY = 32;
    static const u32 THATCH[5] = {HEX(0x4a3a1a), HEX(0x6e5a2a), HEX(0x907a3c), HEX(0xb59a52), HEX(0xd6bf74)};
    const unsigned seed = 0x57117u;
    auto R = [&](int x, int y, int w, int h, u32 c) { im.rect(x + OX, y + OY, w, h, c); };
    auto P = [&](int x, int y, u32 c) { im.set(x + OX, y + OY, c); };
    // stilts: three tones down their length, an algae stain at the waterline, dark below it
    for (int x : {8, 22, 40, 54})
        for (int y = 36; y < 59; y++) {
            const bool wet = y >= 47, under = y >= 52;
            const u32 l = under ? WOODC[2] : wet ? IVY[2] : WOODC[4], m = under ? WOODC[1] : wet ? IVY[1] : WOODC[3], dk = under ? WOODC[0] : wet ? IVY[0] : WOODC[1];
            P(x, y, l); P(x + 1, y, m); P(x + 2, y, dk);
        }
    for (int g = 0; g < 2; g++) {  // cross braces between the stilt pairs
        const int xa = g == 0 ? 10 : 42, xb = g == 0 ? 21 : 53;
        for (int k = 0; k <= 13; k++) { P(xa + k * (xb - xa) / 13, 37 + k, WOODC[2]); P(xb - k * (xb - xa) / 13, 37 + k, WOODC[2]); }
    }
    // the platform: planks seven wide, each its own tone, a lit top edge and a dark front
    for (int x = 4; x < 60; x++) {
        const int pl = (x - 4) / 7;
        P(x, 32, WOODC[5]);
        for (int y = 33; y < 36; y++) P(x, y, ((x - 4) % 7) == 6 ? WOODC[0] : WOODC[hf(pl, 1, seed) < 0.5f ? 3 : 2]);
        P(x, 36, WOODC[1]);
    }
    // the cabin: upright planks four wide, shaded under the roof
    for (int x = 10; x < 54; x++) {
        const int pl = (x - 10) / 4;
        for (int y = 16; y < 32; y++) {
            u32 c = ((x - 10) % 4) == 3 ? WOODC[0] : WOODC[2 + (int)(hf(pl, 2, seed) * 3.f)];
            if (y < 20) c = mixc(c, HEX(0x0a0806), 0.45f - 0.08f * (y - 16));
            P(x, y, c);
        }
    }
    R(26, 19, 1, 13, WOODC[4]); R(37, 19, 1, 13, WOODC[1]); R(26, 19, 12, 1, WOODC[4]);  // the door: a dark opening in a frame
    R(27, 20, 10, 12, HEX(0x1a110a)); R(27, 20, 10, 2, HEX(0x100a06));
    R(26, 32, 12, 1, WOODC[5]);
    R(13, 19, 9, 8, WOODC[1]); R(14, 20, 7, 6, HEX(0xf2c94c));  // the window (its glass is repainted every frame), a frame, a shutter hanging open
    R(17, 20, 1, 6, WOODC[1]); R(14, 23, 7, 1, WOODC[1]);
    R(22, 19, 3, 8, WOODC[3]); R(22, 19, 1, 8, WOODC[4]); R(24, 19, 1, 8, WOODC[1]);
    // the thatch: courses of straw bundles, each bundle one tone, the left of the roof lit; ragged tips hang from the lowest course
    for (int y = 2; y < 20; y++) {
        const float hw = 6.f + (y - 2) * 1.55f;
        for (int x = (int)(32.f - hw); x <= (int)(32.f + hw); x++) {
            const int row = (y - 2) / 3, ry = (y - 2) % 3;
            const int bu = (x + (row & 1) * 3 + 64) / 6;
            float l = 0.52f + (hf(bu, row, seed + 3u) - 0.5f) * 0.42f - 0.32f * (x - 32.f) / hw * 0.5f;
            if (ry == 0) l += 0.14f;
            if (ry == 2) l -= 0.18f;
            P(x, y, THATCH[l < 0.18f ? 0 : l < 0.36f ? 1 : l < 0.56f ? 2 : l < 0.76f ? 3 : 4]);
        }
    }
    for (int x = 13; x < 52; x++) {  // the eave's ragged tips
        const int len = (int)(hf(x >> 1, 1, seed + 4u) * 3.4f);
        for (int k = 0; k < len; k++) P(x, 20 + k, THATCH[k == len - 1 ? 0 : 1]);
    }
    for (int y = 2; y < 20; y++)  // moss on the thatch: solid blobs with a lit edge
        for (int x = 14; x < 52; x++)
            if (cA(im.get(x + OX, y + OY)) && vn(x * 0.3f, y * 0.4f, seed + 5u) > 0.72f - (y < 8 ? 0.1f : 0.f)) P(x, y, IVY[1]);
    for (int y = 3; y < 20; y++)
        for (int x = 14; x < 52; x++)
            if (im.get(x + OX, y + OY) == IVY[1] && im.get(x + OX, y - 1 + OY) != IVY[1] && im.get(x + OX, y - 1 + OY) != IVY[2]) P(x, y, IVY[2]);
    for (int k = 0; k < 4; k++) { P(31 - k, 1 - k / 2 - 1, WOODC[4]); P(33 + k, 1 - k / 2 - 1, WOODC[3]); }  // crossed ridge poles
    // the chimney: a stack of mud and stones on the right slope
    R(39, -1, 6, 8, HEX(0x5e5440)); R(39, -1, 2, 8, HEX(0x8a7e64)); R(43, -1, 2, 8, HEX(0x3e3628)); R(38, -2, 8, 2, HEX(0x8a7e64)); R(38, -1, 8, 1, HEX(0x5e5440));
    for (int k = 0; k < 3; k++) R(39 + (k & 1) * 2, 1 + k * 2, 2, 1, HEX(0x3e3628));
    // the lantern post at the platform's right end, with its bracket (the lantern itself hangs animated)
    R(57, 20, 2, 12, WOODC[3]); R(57, 20, 1, 12, WOODC[4]); R(57, 19, 7, 1, WOODC[4]); R(57, 20, 7, 1, WOODC[1]);
    despeckle(im);
    outline(im, OUTL);
    return im;
}

inline Img mkStiltFrame(int f) {
    static Img base;
    static bool built = false;
    if (!built) { base = mkStiltBase(); built = true; }
    constexpr int OX = 4, OY = 32;
    const unsigned seed = 0x57117u;
    const float a = swAng(f);
    const int q = flick(f, seed);
    Img b = base;
    tintDisc(b, 17.5f + OX, 23.f + OY, 5.f + q, 11.f + q * 2.f, RGBA(255, 196, 110), 0.22f, 0.09f);  // the window's light on the wall and the shutter
    tintDisc(b, 60.f + OX, 28.f + OY, 4.f + q, 9.f + q * 1.5f, RGBA(255, 196, 110), 0.28f, 0.12f);   // the lantern's on the post and the planks
    Img over(b.w, b.h), fx(b.w, b.h);
    static const u32 GL[3] = {HEX(0xd9a43a), HEX(0xf2c94c), HEX(0xffe27a)};
    for (int y = 20; y < 26; y++) for (int x = 14; x < 21; x++) {
        if (x == 17 || y == 23) continue;  // the glazing bars stay
        over.set(x + OX, y + OY, GL[q]);
    }
    // the lantern: swings a pixel each way on its bracket
    {
        const int dx = (int)lroundf(1.0f * sinf(a + 0.4f));
        static const u32 TOP[3] = {HEX(0xffe3a0), HEX(0xffd777), HEX(0xfff0c4)}, BOT[3] = {HEX(0xe89a38), HEX(0xf0a840), HEX(0xffbc50)};
        for (int i = 0; i < 2; i++) over.set(60 + OX + dx / 2, 21 + OY + i, WOODC[1]);
        for (int j = 0; j < 8; j++) for (int i = 0; i < 5; i++) {
            const bool fr = i == 0 || i == 4 || j == 0 || j == 7;
            over.set(58 + i + OX + dx, 23 + j + OY, fr ? HEX(0x2a2218) : (j < 4 ? TOP[q] : BOT[q]));
        }
    }
    // the rope ladder at the right: two rails and rungs every third row, swung by a wave running down from the platform
    for (int y = 33; y < 50; y++) {
        const float t = (float)(y - 33) / 17.f;
        const int sh = (int)lroundf(1.8f * sinf(a + 1.f) * t * t);
        over.set(46 + OX + sh, y + OY, HEX(0xb59a62)); over.set(51 + OX + sh, y + OY, HEX(0xb59a62));
        over.set(47 + OX + sh, y + OY, HEX(0x6a5030)); over.set(52 + OX + sh, y + OY, HEX(0x6a5030));
        if ((y - 33) % 3 == 1) for (int x = 47; x < 51; x++) over.set(x + OX + sh, y + OY, WOODC[4]);
    }
    // a net hung to dry from the platform's front: a mesh of two tones that swings from its top edge
    for (int y = 37; y < 47; y++) {
        const float t = (float)(y - 37) / 10.f;
        const int sh = (int)lroundf(1.5f * sinf(a * 1.f + 2.f) * t);
        const int hw = 4 - (int)(t * 1.5f);
        for (int x = 15 - hw; x <= 15 + hw; x++) over.set(x + OX + sh, y + OY, (((x >> 1) + y) & 1) ? HEX(0x7d8a6a) : HEX(0x4d5a44));
    }
    // ripples round every stilt's foot: a ring that spreads and fades, three quarters of a loop apart for the neighbours
    for (int si = 0; si < 4; si++) {
        static const int SX[4] = {8, 22, 40, 54};
        float p = (float)f / SW_FRAMES + si * 0.25f;
        p -= floorf(p);
        const float rx = 3.f + p * 6.5f, ry = 0.8f + p * 1.7f;
        const int al = (int)(150.f * (1.f - p));
        for (int i = 0; i < 26; i++) {
            if (i % 4 == 3) continue;
            const float an = i / 26.f * 6.2832f;
            const int x = (int)lroundf(SX[si] + 1.5f + cosf(an) * rx) + OX, y = (int)lroundf(52.f + sinf(an) * ry) + OY;
            if (!cA(b.get(x, y)) || b.get(x, y) == OUTL) fx.set(x, y, RGBA(190, 225, 210, al));
        }
    }
    // smoke from the chimney: grey puffs that swell, drift to the right on the wind and fade out
    for (int i = 0; i < 6; i++) {
        const int t = (f + i * 3) % SW_FRAMES;
        const int x = 41 + OX + (int)lroundf(t * 0.45f + 1.6f * sinf(t * 0.5f + i)), y = -3 + OY - (int)lroundf(t * 1.45f);
        const int sz = t < 4 ? 2 : t < 10 ? 3 : 4;
        const int al = (int)(210.f * powf(1.f - (float)t / SW_FRAMES, 1.2f));
        const u32 c = t < 8 ? RGBA(206, 210, 202, al) : RGBA(176, 182, 178, al);
        for (int j = 0; j < sz; j++) for (int k = 0; k < sz; k++) { if ((j == 0 || j == sz - 1) && (k == 0 || k == sz - 1) && sz > 2) continue; fx.set(x + k, y + j, c); }
    }
    return composeFrame(b, nullptr, &over, &fx);
}

}  // namespace swlm
