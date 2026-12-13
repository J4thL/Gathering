// swamp_glade_art.hpp - the Wisp Glade's two props, painted in code (a fixed hash and no other random numbers).
//
// Both are cell shaded: a few flat tones per material with hard light and shadow edges, variation per cell (never per pixel), moss as solid patches, the
// rune's glow as a flat teal-tinted band of stone; no dither.
//
// WISP STONE: a leaning standing stone furred with moss and wound in roots, a ring of rune carved in its face that glows pale teal, a few fallen stones at its
// foot and specks of cold light in the moss. The foot ends in the same dithered skirt of mud, moss and litter as the other swamp landmarks: no straight edge.
//
// GLOW CAPS: clusters of luminous toadstools (four looks), caps of pale cyan-white shading to teal at the rim, dark gills underneath, pale stems, each cluster
// seated in a skirt of moss. (The night glow round them is drawn live, additively, by the renderer.)
#pragma once
#include "art/swamp_landmark_art2.hpp"

constexpr int GLOWCAP_W = 44, GLOWCAP_H = 36, GLOWCAP_AX = 22, GLOWCAP_AY = 30, GLOWCAP_LOOKS = 4;
constexpr int WISPSTONE_W = 64, WISPSTONE_H = 70, WISPSTONE_AX = 32, WISPSTONE_AY = 58;

namespace swlm {

static const u32 CAP[6] = {HEX(0x174a4e), HEX(0x2a8a86), HEX(0x4cc4b4), HEX(0x86e8d2), HEX(0xc4faea), HEX(0xf0fffa)};
static const u32 STEM[4] = {HEX(0x244240), HEX(0x3f6e68), HEX(0x6aa496), HEX(0x9ccdbc)};

// one toadstool: a dome cap (lit from the upper left but glowing towards its middle, darker at the rim), dark gills under the rim, pale spots, a stem to the ground
inline void toadstool(Img& im, float cx, float groundY, float capR, float stemH, float lean, unsigned seed, float gl = 0.f) {
    const float topY = groundY - stemH;
    for (int y = (int)groundY; y >= (int)topY; y--) {  // the stem, a little wider at the foot
        const float f = (groundY - y) / std::max(1.f, stemH);
        const float x = cx + lean * f * f;
        const float hw = 1.1f + 0.9f * (1.f - f) + (f > 0.9f ? 0.4f : 0.f);
        for (int px = (int)floorf(x - hw); px <= (int)floorf(x + hw); px++) {
            const float d = (px + 0.5f - x) / hw;
            im.set(px, y, STEM[d < -0.3f ? 3 : d < 0.4f ? 2 : 1]);
        }
    }
    const float ccx = cx + lean, ccy = topY;
    const float ry = capR * 0.62f;
    for (int y = (int)(ccy - ry - 1.f); y <= (int)(ccy + 2.5f); y++)
        for (int x = (int)(ccx - capR - 1.f); x <= (int)(ccx + capR + 1.f); x++) {
            const float nx = (x + 0.5f - ccx) / capR, ny = (y + 0.5f - ccy) / ry;
            if (ny > 0.f) {  // the gills: a thin dark band under the rim, only as wide as the cap
                if (ny < 0.28f && std::fabs(nx) < 0.96f - ny * 0.8f) im.set(x, y, ((x + y) & 1) ? CAP[0] : HEX(0x0d2a2e));
                continue;
            }
            if (nx * nx + ny * ny > 1.f) continue;
            const float r2 = nx * nx + ny * ny;
            const float l = 0.78f - 0.5f * r2 - 0.16f * nx - 0.12f * ny + gl;  // bright in the middle, darker to the rim: flat bands
            im.set(x, y, CAP[l < 0.14f ? 0 : l < 0.28f ? 1 : l < 0.46f ? 2 : l < 0.64f ? 3 : l < 0.8f ? 4 : 5]);
        }
    const int spots = 2 + (int)(capR / 4.f);
    for (int i = 0; i < spots; i++) {  // pale spots on the cap
        const float a = hf(i, 3, seed + 7u) * 6.2832f, rr = 0.2f + 0.55f * hf(i, 4, seed + 7u);
        const int sx = (int)(ccx + cosf(a) * capR * rr), sy = (int)(ccy - std::fabs(sinf(a)) * ry * rr * 0.9f - 1.f);
        if (cA(im.get(sx, sy)) && cA(im.get(sx + 1, sy))) im.set(sx, sy, CAP[5]), im.set(sx + 1, sy, CAP[5]);
    }
}

}  // namespace swlm

// frame < 0: the still picture. Otherwise the caps breathe: each one's glow rises and falls by a little (its bands of light grow and shrink), each on its own phase;
// tops (if given) gets the x, y of every cap's crown, for the spores that rise from them
inline Img mkGlowCap(int look, int frame = -1, std::vector<std::pair<float, float>>* tops = nullptr) {
    using namespace swlm;
    Img im(GLOWCAP_W, GLOWCAP_H);
    const unsigned seed = 0x61C0u + (unsigned)look * 131u;
    const float gy = 27.f;
    struct T { float x, r, h, lean; };
    static const T L[GLOWCAP_LOOKS][5] = {
        {{22.f, 8.f, 14.f, 1.5f}, {11.f, 4.5f, 8.f, -1.f}, {32.f, 5.f, 9.f, 1.f}, {0, 0, 0, 0}, {0, 0, 0, 0}},
        {{15.f, 6.5f, 12.f, -1.5f}, {29.f, 7.f, 10.f, 1.5f}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}},
        {{12.f, 4.f, 7.f, -1.f}, {20.f, 5.f, 10.f, 0.5f}, {28.f, 4.5f, 8.f, 1.f}, {34.f, 3.5f, 6.f, 1.5f}, {23.f, 3.f, 5.f, -1.f}},
        {{19.f, 5.5f, 19.f, -3.f}, {30.f, 6.5f, 8.f, 1.f}, {9.f, 3.5f, 6.f, -1.f}, {0, 0, 0, 0}, {0, 0, 0, 0}},
    };
    int order[5] = {0, 1, 2, 3, 4};
    std::sort(order, order + 5, [&](int a, int b) { return L[look][a].h > L[look][b].h; });
    for (int k = 0; k < 5; k++) {
        const T& t = L[look][order[k]];
        if (t.r <= 0.f) continue;
        const float gl = frame < 0 ? 0.f : 0.17f * sinf(swAng(frame) + hf(k, look, seed + 3u) * 6.2832f);
        toadstool(im, t.x, gy - (k & 1 ? 0.f : 1.f), t.r, t.h, t.lean, seed + 17u * k, gl);
        if (tops) tops->push_back({t.x + t.lean, gy - (k & 1 ? 0.f : 1.f) - t.h - t.r * 0.62f});
    }
    despeckle(im);
    outline(im, HEX(0x0d2226));
    skirt(im, 22.f, gy + 1.f, 20.f, 5.5f, seed + 200u, 0.95f, true);
    for (int i = 0; i < 4; i++) {  // a few 2 x 1 specks of cold light on the moss
        const int x = 5 + (int)(hf(i, 1, seed + 91u) * 32.f), y = (int)gy - 1 + (int)(hf(i, 2, seed + 92u) * 4.f);
        if (cA(im.get(x, y)) && cA(im.get(x + 1, y)) && im.get(x, y) != HEX(0x0d2226) && im.get(x + 1, y) != HEX(0x0d2226)) im.set(x, y, CAP[3]), im.set(x + 1, y, CAP[3]);
    }
    return im;
}

// d: leave the twinkling specks out of the picture and list them
inline Img mkWispStone(std::vector<std::pair<int, int>>* d = nullptr) {
    using namespace swlm;
    Img im(WISPSTONE_W, WISPSTONE_H);
    const unsigned seed = 0x5719u;
    const float gy = 56.f;

    // fallen stones behind (drawn first), then the standing stone: a tall slab, wider at the foot, leaning a little to the right, rough-edged
    auto edgeL = [&](float y) { return 32.f - (6.f + 7.f * (y - 10.f) / 46.f) + (y < 40.f ? 0.f : 0.f) + (hf(0, (int)y >> 1, seed) - 0.5f) * 1.6f - 0.04f * (56.f - y); };
    auto edgeR = [&](float y) { return 32.f + (6.5f + 7.f * (y - 10.f) / 46.f) + (hf(1, (int)y >> 1, seed) - 0.5f) * 1.6f + 0.06f * (56.f - y); };
    for (int y = 8; y <= (int)gy; y++) {
        const float top = (y < 14) ? (14.f - y) * 0.9f : 0.f;  // the head rounded off
        const int x0 = (int)(edgeL(y) + top), x1 = (int)(edgeR(y) - top);
        for (int x = x0; x <= x1; x++) {
            const float nx = (x - (x0 + x1) * 0.5f) / std::max(1.f, (x1 - x0) * 0.5f);
            float l = 0.4f - 0.4f * nx + (hf(x / 3, y / 4, seed + 4u) - 0.5f) * 0.34f;  // chunky 3 x 4 cells of lighter and darker stone
            if (x == x0) l += 0.12f;   // the lit left edge
            if (x >= x1 - 1) l -= 0.18f;
            im.set(x, y, STONE[l < 0.14f ? 1 : l < 0.32f ? 2 : l < 0.56f ? 3 : l < 0.78f ? 4 : 5]);
        }
    }
    // moss over the head and down the shaded side: solid patches (a lit top edge on each), thinning out downwards
    for (int y = 8; y <= (int)gy; y++)
        for (int x = 10; x < 56; x++) {
            if (!cA(im.get(x, y))) continue;
            const float top = std::max(0.f, 1.f - (y - 8.f) / 14.f);
            const float side = (x > 34 ? 0.35f : 0.1f) * (1.f - (y - 8.f) / 48.f);
            if (top * 0.9f + side + (vn(x * 0.22f, y * 0.26f, seed + 11u) - 0.5f) * 0.6f > 0.5f) im.set(x, y, IVY[1]);
        }
    for (int y = 9; y <= (int)gy; y++)
        for (int x = 10; x < 56; x++)
            if (im.get(x, y) == IVY[1] && im.get(x, y - 1) != IVY[1] && im.get(x, y - 1) != IVY[2]) im.set(x, y, IVY[2]);
    for (int c = 0; c < 2; c++)  // two hairline cracks
        for (int k = 0; k < 11; k++) { const int cx = c ? 40 + k / 5 : 25 - k / 4, cy = (c ? 30 : 22) + k; if (im.get(cx, cy) != IVY[1] && im.get(cx, cy) != IVY[2] && cA(im.get(cx, cy))) im.set(cx, cy, STONE[1]); }
    // roots: three thick roots winding down the face and out over the ground
    for (int r = 0; r < 3; r++) {
        float x = 22.f + r * 9.f + (hf(r, 1, seed + 21u) - 0.5f) * 3.f, y = 12.f + r * 6.f;
        const float dir = (r == 0 ? -1.f : r == 1 ? 0.3f : 1.f);
        for (int s = 0; s < 52; s++) {
            const float t = s / 52.f;
            x += (hf(s, r, seed + 22u) - 0.5f) * 0.9f + (t > 0.6f ? dir * 0.45f : dir * 0.04f);
            y += t > 0.55f ? 0.35f : 0.95f;
            if (y > gy + 3.f) break;
            const int w = t < 0.5f ? 2 : 1;
            for (int k = 0; k < w + 1; k++) im.set((int)x + k, (int)y, k == 0 ? HEX(0x6a5030) : (k == 1 ? HEX(0x4b3720) : HEX(0x2f2216)));
            im.set((int)x, (int)y - 1, HEX(0x8a6c42));
        }
    }
    // the rune ring: a circle of carved line with three gaps and a dot, glowing, with a soft bloom round it painted into the stone
    {
        const float rx = 33.f, ry = 33.f, R = 7.f;
        for (int y = (int)(ry - R - 4); y <= (int)(ry + R + 4); y++)
            for (int x = (int)(rx - R - 4); x <= (int)(rx + R + 4); x++) {
                if (!cA(im.get(x, y))) continue;
                const float d = hypotf(x + 0.5f - rx, y + 0.5f - ry);
                const float a = atan2f(y + 0.5f - ry, x + 0.5f - rx);
                const bool gap = std::fabs(sinf(a * 1.5f + 0.4f)) < 0.2f;
                if (d > R - 1.f && d < R + 0.9f && !gap) { im.set(x, y, d < R - 0.1f ? CAP[5] : CAP[3]); continue; }
                if (d < 2.f) { im.set(x, y, CAP[5]); continue; }
                if (std::fabs(d - 3.9f) < 0.7f && hf((int)(a * 4.f), 2, seed + 31u) < 0.55f) { im.set(x, y, CAP[4]); continue; }  // a broken inner ring
                if (d < R + 2.6f) {  // the glow soaked into the stone: a flat teal-tinted band (each stone tone has its own teal), a darker one further out
                    static const u32 TS[6] = {HEX(0x16302f), HEX(0x24504c), HEX(0x2f6a62), HEX(0x4a9488), HEX(0x6cc0ae), HEX(0x9ee6d2)};
                    static const u32 TS2[6] = {HEX(0x142a2a), HEX(0x1f4442), HEX(0x2a5a56), HEX(0x3f7f76), HEX(0x5aa596), HEX(0x84c8b6)};
                    const u32 cur = im.get(x, y);
                    for (int t = 0; t < 6; t++) if (cur == STONE[t]) { im.set(x, y, d < R + 1.3f ? TS[t] : TS2[t]); break; }
                }
            }
    }
    // small fallen stones round the foot
    struct B { int x, y, w, h; };
    const B Bs[] = {{8, 52, 8, 5}, {16, 57, 6, 4}, {44, 54, 7, 5}, {50, 58, 6, 4}, {38, 60, 5, 3}};
    for (int i = 0; i < (int)(sizeof(Bs) / sizeof(Bs[0])); i++) block(im, Bs[i].x, Bs[i].y, Bs[i].w, Bs[i].h, seed + 41u + i);
    despeckle(im);
    outline(im, OUTL);
    skirt(im, 32.f, gy + 2.f, 28.f, 8.f, seed + 200u, 0.95f, true);
    skirt(im, 32.f, gy + 6.f, 22.f, 4.f, seed + 300u, 0.8f, true);
    for (int i = 0; i < 7; i++) {  // 2 x 1 specks of cold light in the moss at the foot
        const int x = 8 + (int)(hf(i, 1, seed + 51u) * 46.f), y = (int)gy - 1 + (int)(hf(i, 2, seed + 52u) * 8.f);
        const u32 c = im.get(x, y), c2 = im.get(x + 1, y);
        if (cA(c) && cA(c2) && c != OUTL && c2 != OUTL && c == c2) { if (d) d->push_back({x, y}); else im.set(x, y, CAP[3]), im.set(x + 1, y, CAP[3]); }
    }
    return im;
}
