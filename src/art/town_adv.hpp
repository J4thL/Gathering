// town_adv.hpp - the advanced (blacksmith-grade) pictures of the five code-drawn town buildings: Leatherworks, Workshop, General Store,
// Flower Shop and Salon, and the small animated pieces that are drawn over them (smoke is a particle effect, see updateTownFx).
//
// The blacksmith is a hand-drawn picture (sprites_smith.hpp). These five are painted in code, but with the same ingredients: a hue-shifted
// five-tone ramp for every material (shadows lean cool, lights lean warm), textured walls and roofs (planks with grain, staggered
// shingles, stone courses, plaster), a roof that throws a shadow on the wall, a coloured contour instead of a black one, and a crowd of props.
//
// Fixed points the rest of the game relies on (do not move them):
//  - the picture is TADV_W x TADV_H, anchored at its bottom centre (door at x = TADV_W / 2; the wall's foot is 4 rows above the bottom)
//  - the glass of the two windows is 12 x 10 px at x = door -32 and +32 (centre), y = 29 above the foot: the night lights (game_light.cpp)
//    paint the lit glass and its cross bars over exactly that spot, so the cross bars here sit on the glass's middle row and column
//  - the footprint (the solid part) is 96 px wide, i.e. x = 8 .. 103 of this picture
#pragma once
#include <string>
#include <vector>
#include <functional>
#include <cmath>
#include "core/gfx.hpp"
#include "npcs/town.hpp"

constexpr int TADV_W = 112, TADV_H = 84;
constexpr int TADV_CX = TADV_W / 2;   // the door's centre column
constexpr int TADV_FOOT = 79;         // the wall's foot (the anchor row is TADV_H - 1 = 83)
constexpr int TADV_GLASS_Y = 49;      // top row of the glass (10 rows), 12 px wide at x = CX - 38 .. CX - 27 and CX + 26 .. CX + 37

namespace tadv {

// ------------------------------------------------------------------ colour
struct Ramp {
    u32 c[5];  // 0 darkest .. 2 base .. 4 lightest
    u32 operator[](int i) const { return c[i]; }
};
inline Ramp mkRamp(u32 base) {
    const u32 cool = HEX(0x2a2347), warm = HEX(0xfff1c8);
    Ramp r;
    r.c[0] = mixc(shadeC(base, 0.48f), cool, 0.30f);
    r.c[1] = mixc(shadeC(base, 0.72f), cool, 0.15f);
    r.c[2] = base;
    r.c[3] = mixc(shadeC(base, 1.13f), warm, 0.12f);
    r.c[4] = mixc(shadeC(base, 1.28f), warm, 0.28f);
    return r;
}
inline float nz(int x, int y, uint32_t s) { return (float)(hash2(x, y, s) & 1023u) / 1023.f; }
inline u32 tone(const Ramp& r, float t) {  // t in 0..1 across the ramp (blends neighbours)
    t = std::max(0.f, std::min(0.999f, t)) * 4.f;
    const int i = (int)t;
    return mixc(r.c[i], r.c[i + 1], t - (float)i);
}

// multiply the colour of every drawn pixel in a rectangle (a cast shadow); `cool` leans the shadow towards blue-violet
inline void darken(Img& im, int x0, int y0, int w, int h, float f, float cool = 0.12f) {
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) {
            const u32 c = im.get(x, y);
            if (!cA(c)) continue;
            im.set(x, y, mixc(shadeC(c, f), HEX(0x2a2347), cool));
        }
}
inline void lighten(Img& im, int x0, int y0, int w, int h, float t, u32 toward = HEX(0xfff1c8)) {
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) {
            const u32 c = im.get(x, y);
            if (cA(c)) im.set(x, y, mixc(c, toward, t));
        }
}
// a vertical gradient shade over a rectangle: top factor ft, bottom factor fb
inline void gradV(Img& im, int x0, int y0, int w, int h, float ft, float fb) {
    for (int y = 0; y < h; y++) {
        const float f = ft + (fb - ft) * (float)y / (float)std::max(1, h - 1);
        darken(im, x0, y0 + y, w, 1, f, f < 1.f ? 0.08f : 0.f);
    }
}
// the coloured contour: every empty pixel that touches a drawn one takes that neighbour's colour, much darker and a little cool
inline void selOutline(Img& im, float k = 0.36f) {
    Img o = im;
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) {
            if (cA(im.get(x, y))) continue;
            int r = 0, g = 0, b = 0, n = 0;
            const int dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1};
            for (int d = 0; d < 4; d++) {
                const u32 c = im.get(x + dx[d], y + dy[d]);
                if (cA(c) > 200) r += cR(c), g += cG(c), b += cB(c), n++;
            }
            if (n) o.set(x, y, RGBA((int)(r / n * k), (int)(g / n * (k - 0.02f)), (int)(b / n * (k + 0.08f))));
        }
    im = o;
}

// ------------------------------------------------------------------ materials
// vertical planks with grain, knots, nails and per-board tone
inline void planks(Img& im, int x0, int y0, int w, int h, const Ramp& R, int pw, uint32_t seed) {
    for (int x = 0; x < w; x++) {
        const int i = x / pw, lx = x % pw;
        const float tb = nz(i, 1, seed);
        const int seam = (int)(nz(i, 2, seed) * 20.f) + 14;       // where this board ends and the next one starts
        const int off = (int)(nz(i, 3, seed) * seam);
        for (int y = 0; y < h; y++) {
            float t = 0.38f + tb * 0.26f;                           // between ramp 1.5 and 2.5
            if (lx == 0) t += 0.30f;                                // lit left edge
            else if (lx == pw - 1) t -= 0.26f;                      // shaded right edge
            const int sy = (y + off) % seam;
            if (sy == 0) t = 0.f;                                   // a butt joint
            else if (sy == 1) t += 0.14f;
            if (nz(x, y >> 2, seed + 7) < 0.10f && lx > 0 && lx < pw - 1) t -= 0.13f;  // grain
            if (nz(x, y, seed + 9) < 0.04f) t += 0.07f;
            im.set(x0 + x, y0 + y, tone(R, t));
        }
        // a knot and two nails per board
        const int ky = (int)(nz(i, 5, seed) * (h - 8)) + 4;
        if (pw >= 5 && nz(i, 6, seed) < 0.45f && lx == pw / 2) {
            im.set(x0 + x, y0 + ky, R[0]);
            im.set(x0 + x, y0 + ky + 1, R[1]);
            im.set(x0 + x - 1, y0 + ky, R[1]);
        }
    }
}
// staggered shingles inside a trapezoid (apex row y0, eave row y1, half widths hw0 / hw1), lit on the left, shaded on the right
inline void roofTrap(Img& im, int cx, int y0, int y1, int hw0, int hw1, const Ramp& R, uint32_t seed, int sw = 7, int rowH = 4, float moss = 0.f) {
    for (int y = y0; y <= y1; y++) {
        const float k = (float)(y - y0) / (float)std::max(1, y1 - y0);
        const int hw = (int)(hw0 + k * (hw1 - hw0) + 0.5f);
        const int r = (y - y0) / rowH, ly = (y - y0) % rowH;
        for (int x = cx - hw; x < cx + hw; x++) {
            const int xs = x + (r & 1) * (sw / 2) + 100;
            const int s = xs / sw, lx = xs % sw;
            float t = 0.40f + nz(s, r, seed) * 0.34f;
            if (ly == 0) t += 0.26f;                                // lit top lip of every shingle
            else if (ly == rowH - 1) t -= 0.30f;                    // the shadow it throws on the row below
            else if (ly == rowH - 2) t -= 0.06f;
            if (lx == 0) t -= 0.18f;                                // the gap between two shingles
            if (lx == sw - 1 && ly < rowH - 1) t -= 0.07f;
            if ((lx == 0 || lx == sw - 1) && ly == rowH - 1) t -= 0.12f;   // rounded bottom corners
            const float side = (float)(x - (cx - hw)) / (float)(2 * hw);     // 0 left .. 1 right
            t += (0.5f - side) * 0.22f;                             // light from the upper left
            if (x <= cx - hw + 1) t += 0.30f;                       // lit edge
            if (x >= cx + hw - 2) t -= 0.30f;                       // shaded edge
            u32 c = tone(R, t);
            if (moss > 0.f && ly >= rowH - 2 && nz(x, y, seed + 31) < moss * (0.4f + k)) c = mixc(c, HEX(0x5f8a3a), 0.55f);
            im.set(x, y, c);
        }
    }
    // the eave: a lit lip, a thick fascia board, then its shadow
    const int hwE = hw1 + 1;
    for (int x = cx - hwE; x < cx + hwE; x++) {
        const float side = (float)(x - (cx - hwE)) / (float)(2 * hwE);
        im.set(x, y1 + 1, tone(R, 0.80f - side * 0.2f));
        im.set(x, y1 + 2, tone(R, 0.36f - side * 0.1f));
        im.set(x, y1 + 3, R[0]);
    }
    // the ridge cap
    for (int x = cx - hw0 - 2; x < cx + hw0 + 2; x++) {
        im.set(x, y0 - 1, R[1]);
        im.set(x, y0, tone(R, 0.86f - 0.3f * (float)(x - cx + hw0) / (float)(2 * hw0 + 4)));
        im.set(x, y0 + 1, R[0]);
    }
}
// dressed stone in courses: block tone varies, each block has a lit top-left and a dark underside
inline void stoneRows(Img& im, int x0, int y0, int w, int h, const Ramp& R, uint32_t seed, int ch = 4) {
    int row = 0;
    for (int y = 0; y < h; y += ch, row++) {
        int x = -(int)(nz(row, 0, seed) * 6.f);
        int bi = 0;
        while (x < w) {
            const int bw = 5 + (int)(nz(row, bi + 1, seed) * 5.f);
            const float tb = nz(row * 31 + bi, 9, seed);
            for (int yy = 0; yy < ch && y + yy < h; yy++)
                for (int xx = 0; xx < bw; xx++) {
                    const int px = x + xx;
                    if (px < 0 || px >= w) continue;
                    float t = 0.30f + tb * 0.30f;
                    if (yy == 0) t += 0.22f;
                    if (yy == ch - 1) t -= 0.30f;
                    if (xx == 0) t -= 0.22f;
                    else if (xx == 1) t += 0.10f;
                    if (nz(px, y + yy, seed + 3) < 0.07f) t += 0.10f;
                    if (nz(px, y + yy, seed + 4) < 0.05f) t -= 0.12f;
                    im.set(x0 + px, y0 + y + yy, tone(R, t));
                }
            x += bw;
            bi++;
        }
    }
}
// plaster with a speckled, slightly stained surface (the timber frame is drawn over it)
inline void plaster(Img& im, int x0, int y0, int w, int h, const Ramp& R, uint32_t seed) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float t = 0.52f + (nz(x >> 1, y >> 1, seed) - 0.5f) * 0.10f;
            if (nz(x, y, seed + 1) < 0.05f) t -= 0.12f;
            if (nz(x, y, seed + 2) < 0.025f) t += 0.12f;
            // a faint stain running down from the top
            if (y < 14 && nz(x >> 2, 0, seed + 5) < 0.3f) t -= 0.05f * (1.f - (float)y / 14.f);
            im.set(x0 + x, y0 + y, tone(R, t));
        }
}
// a timber beam (horizontal or vertical) with a lit top/left and a shaded bottom/right
inline void beam(Img& im, int x0, int y0, int w, int h, const Ramp& R, uint32_t seed) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float t = 0.50f + (nz(x, y, seed) - 0.5f) * 0.10f;
            if (h <= w) {
                if (y == 0) t += 0.28f;
                if (y == h - 1) t -= 0.30f;
                if (nz(x >> 2, y, seed + 2) < 0.15f) t -= 0.10f;
            } else {
                if (x == 0) t += 0.28f;
                if (x == w - 1) t -= 0.30f;
                if (nz(x, y >> 2, seed + 2) < 0.15f) t -= 0.10f;
            }
            im.set(x0 + x, y0 + y, tone(R, t));
        }
}

// ------------------------------------------------------------------ fixtures
// A window whose 12 x 10 glass is at (gx, gy). Day glass reflects the sky; the night light paints over it.
inline void windowAt(Img& im, int gx, int gy, const Ramp& fr, int shutters, const Ramp* sh, int box, uint32_t seed) {
    // glass: sky at the top, dusky teal below, a diagonal glint
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 12; x++) {
            const float v = (float)y / 9.f;
            u32 c = mixc(HEX(0xa8dcec), HEX(0x3f7f9c), v);
            const int d = x + y;
            if (d == 4 || d == 5 || d == 10) c = mixc(c, HEX(0xffffff), d == 10 ? 0.30f : 0.55f);
            if (y >= 8) c = shadeC(c, 0.86f);
            im.set(gx + x, gy + y, c);
        }
    for (int x = 0; x < 12; x++) im.set(gx + x, gy + 5, fr[1]);   // the cross bars: the lit glass keeps them dark
    for (int y = 0; y < 10; y++) im.set(gx + 6, gy + y, fr[1]);
    for (int x = 0; x < 12; x++) im.set(gx + x, gy + 4, mixc(fr[3], HEX(0xffffff), 0.1f));
    // the frame
    for (int x = -1; x <= 12; x++) {
        im.set(gx + x, gy - 1, fr[3]);
        im.set(gx + x, gy - 2, fr[2]);
    }
    for (int y = 0; y < 10; y++) {
        im.set(gx - 1, gy + y, fr[3]);
        im.set(gx + 12, gy + y, fr[1]);
    }
    // sill and the shadow under it
    for (int x = -2; x <= 13; x++) {
        im.set(gx + x, gy + 10, fr[4]);
        im.set(gx + x, gy + 11, fr[2]);
        im.set(gx + x, gy + 12, fr[0]);
    }
    // the lintel's shadow on the glass
    for (int x = 0; x < 12; x++) im.set(gx + x, gy, shadeC(im.get(gx + x, gy), 0.80f));
    if (shutters && sh) {
        for (int side = 0; side < 2; side++) {
            const int sx = side == 0 ? gx - 6 : gx + 13;
            for (int y = -2; y < 11; y++)
                for (int x = 0; x < 5; x++) {
                    float t = 0.46f + nz(x + side * 9, y, seed) * 0.10f;
                    if (x == 0) t += 0.24f;
                    if (x == 4) t -= 0.26f;
                    if (y == -2) t += 0.20f;
                    if (y == 10) t -= 0.30f;
                    if (y >= 1 && y <= 8 && (y & 1) == 0 && x > 0 && x < 4) t -= 0.20f;   // louvre slats
                    if (y >= 1 && y <= 8 && (y & 1) == 1 && x > 0 && x < 4) t += 0.07f;
                    im.set(sx + x, gy + y, tone(*sh, t));
                }
            im.set(sx + (side == 0 ? 4 : 0), gy + 2, HEX(0x2d2a30));   // the hinge pins
            im.set(sx + (side == 0 ? 4 : 0), gy + 8, HEX(0x2d2a30));
        }
    }
    if (box) {   // a flower box on the sill (the flowers over it are an animated overlay)
        const Ramp W = mkRamp(HEX(0x8a5c34));
        for (int y = 0; y < 5; y++)
            for (int x = -2; x <= 13; x++) {
                float t = 0.46f + nz(x, y, seed + 70) * 0.10f;
                if (y == 0) t += 0.26f;
                if (y == 4) t -= 0.30f;
                if (x == -2) t += 0.2f;
                if (x == 13) t -= 0.26f;
                im.set(gx + x, gy + 10 + y, tone(W, t));
            }
        for (int x = -1; x <= 12; x++) im.set(gx + x, gy + 10, HEX(0x4a3322));   // dark soil line
    }
}
// a plank door with straps, a lintel and a stone step. top = first row of the door leaf
inline void doorAt(Img& im, int cx, int top, const Ramp& wood, const Ramp& frame, uint32_t seed, bool arch, u32 handle = HEX(0xf2c94c)) {
    const int foot = TADV_FOOT, lw = 14, x0 = cx - lw / 2;
    // the recess (dark) and the leaf
    for (int y = top - 3; y <= foot; y++)
        for (int x = x0 - 2; x < x0 + lw + 2; x++) im.set(x, y, frame[x < x0 ? 3 : (x >= x0 + lw ? 1 : 2)]);
    if (arch) {
        for (int i = 0; i < 4; i++) {   // the top corners are cut round
            im.set(x0 - 2 + i, top - 3, 0), im.set(x0 + lw + 1 - i, top - 3, 0);
        }
        im.set(x0 - 2, top - 2, 0), im.set(x0 + lw + 1, top - 2, 0);
        im.set(x0 - 2, top - 1, 0), im.set(x0 + lw + 1, top - 1, 0);
    }
    for (int y = top; y <= foot; y++)
        for (int x = 0; x < lw; x++) {
            float t = 0.34f + nz(x / 3, 1, seed) * 0.14f;
            if (x % 3 == 0) t -= 0.14f;
            if (x % 3 == 1) t += 0.05f;
            if (nz(x, y >> 1, seed + 4) < 0.12f) t -= 0.08f;
            if (y == top) t -= 0.10f;
            im.set(x0 + x, y, tone(wood, t));
        }
    // lintel / shadow at the top of the leaf, hinge straps and a ring handle
    for (int x = 0; x < lw; x++) {
        im.set(x0 + x, top, shadeC(im.get(x0 + x, top), 0.7f));
        im.set(x0 + x, top + 1, shadeC(im.get(x0 + x, top + 1), 0.85f));
    }
    const int ys[2] = {top + 4, foot - 5};
    for (int y : ys) {
        for (int x = 0; x < 9; x++) im.set(x0 + x, y, HEX(0x3b3944));
        im.set(x0 + 9, y, HEX(0x6a6b78));
        im.set(x0 + 1, y - 1, HEX(0x8a8b98));
        im.set(x0 + 5, y - 1, HEX(0x8a8b98));
    }
    im.set(x0 + lw - 3, top + (foot - top) / 2, handle);
    im.set(x0 + lw - 3, top + (foot - top) / 2 + 1, shadeC(handle, 0.7f));
    // stone threshold and step
    for (int x = x0 - 4; x < x0 + lw + 4; x++) {
        im.set(x, foot + 1, HEX(0xcfc8bd));
        im.set(x, foot + 2, HEX(0xa7a095));
        im.set(x, foot + 3, HEX(0x7d7770));
    }
    for (int x = x0 - 6; x < x0 + lw + 6; x++) {
        im.set(x, foot + 3, HEX(0xb7b0a4));
        im.set(x, foot + 4, HEX(0x8a8479));
    }
    for (int x = x0 - 6; x < x0 + lw + 6; x += 6) im.set(x, foot + 3, HEX(0x6f6a62));
}
// a hanging sign board with chains and the building's name painted on it
inline void signBoard(Img& im, int cx, int y, const std::string& label, const Ramp& board, u32 ink, u32 trimC, uint32_t seed) {
    const int tw = (int)label.size() * 4 - 1, bw = std::max(30, tw + 10), bx = cx - bw / 2, bh = 11;
    // iron bracket and chains
    for (int dx : {-bw / 2 + 4, bw / 2 - 5}) {
        im.set(cx + dx, y - 3, HEX(0x45424f));
        im.set(cx + dx, y - 2, HEX(0x6a6b78));
        im.set(cx + dx, y - 1, HEX(0x45424f));
    }
    for (int x = bx + 3; x < bx + bw - 3; x++) im.set(x, y - 4, HEX(0x3b3944));
    for (int yy = 0; yy < bh; yy++)
        for (int x = 0; x < bw; x++) {
            float t = 0.50f + (nz(x >> 2, yy, seed) - 0.5f) * 0.10f;
            if (yy == 0) t += 0.30f;
            if (yy == bh - 1) t -= 0.34f;
            if (x == 0) t += 0.18f;
            if (x == bw - 1) t -= 0.30f;
            if (yy == 1 || yy == bh - 2 || x == 1 || x == bw - 2) t -= 0.0f;   // (the painted border below)
            im.set(bx + x, y + yy, tone(board, t));
        }
    for (int x = 2; x < bw - 2; x++) {
        im.set(bx + x, y + 1, trimC);
        im.set(bx + x, y + bh - 2, trimC);
    }
    for (int yy = 1; yy < bh - 1; yy++) {
        im.set(bx + 2, y + yy, trimC);
        im.set(bx + bw - 3, y + yy, trimC);
    }
    im.text(cx - tw / 2, y + 4, label, mixc(board[4], HEX(0xffffff), 0.25f));   // a light edge under the letters (they look cut into the board)
    im.text(cx - tw / 2, y + 3, label, ink);
    // a drop shadow under the board on the wall
    for (int x = 1; x < bw + 1; x++) {
        const u32 c = im.get(bx + x, y + bh);
        if (cA(c)) im.set(bx + x, y + bh, shadeC(c, 0.72f));
    }
}

// ------------------------------------------------------------------ props
inline void barrel(Img& im, int cx, int base, int h, const Ramp& R, uint32_t seed) {   // cx = centre, base = bottom row
    const int w = 11;
    for (int y = 0; y < h; y++) {
        const float bulge = 1.f - std::fabs((float)y / (float)(h - 1) - 0.5f) * 0.5f;
        const int hw = (int)(w / 2 * (0.78f + 0.22f * bulge) + 0.5f);
        for (int x = -hw; x <= hw; x++) {
            float t = 0.50f + (nz(x, y >> 2, seed) - 0.5f) * 0.10f;
            if (x == -hw || x == -hw + 1) t += 0.24f;
            if (x >= hw - 1) t -= 0.30f;
            if ((x + 8) % 3 == 0) t -= 0.12f;
            im.set(cx + x, base - h + 1 + y, tone(R, t));
        }
    }
    for (int hy : {2, h - 3}) {   // iron hoops
        const float bulge = 1.f - std::fabs((float)hy / (float)(h - 1) - 0.5f) * 0.5f;
        const int hw = (int)(w / 2 * (0.78f + 0.22f * bulge) + 0.5f);
        for (int x = -hw; x <= hw; x++) im.set(cx + x, base - h + 1 + hy, x >= hw - 1 ? HEX(0x2f2e38) : (x <= -hw + 1 ? HEX(0x8a8b98) : HEX(0x5a5b68)));
    }
    for (int x = -4; x <= 4; x++) im.set(cx + x, base - h, tone(R, 0.84f));   // the lid
    for (int x = -3; x <= 3; x++) im.set(cx + x, base - h - 1, tone(R, 0.55f));
}
inline void crate(Img& im, int x0, int base, int w, int h, const Ramp& R, uint32_t seed) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float t = 0.46f + nz(x, y >> 1, seed) * 0.12f;
            if (y == 0 || x == 0) t += 0.26f;
            if (y == h - 1 || x == w - 1) t -= 0.32f;
            const bool frameB = x < 2 || x >= w - 2 || y < 2 || y >= h - 2;
            if (!frameB && std::abs(x - y * w / h) <= 0) t -= 0.18f;   // the diagonal brace
            if (!frameB && y == h / 2) t -= 0.14f;
            im.set(x0 + x, base - h + 1 + y, tone(R, t));
        }
}
inline void sack(Img& im, int cx, int base, int w, int h, u32 col, uint32_t seed) {
    const Ramp R = mkRamp(col);
    for (int y = 0; y < h; y++) {
        const float k = (float)y / (float)(h - 1);
        const int hw = (int)(w / 2 * (0.55f + 0.45f * std::sin(k * 1.5f + 0.35f)) + 0.5f);
        for (int x = -hw; x <= hw; x++) {
            float t = 0.52f + (nz(x, y, seed) - 0.5f) * 0.10f;
            if (x <= -hw + 1) t += 0.22f;
            if (x >= hw - 1) t -= 0.28f;
            if (y == h - 1) t -= 0.2f;
            im.set(cx + x, base - h + 1 + y, tone(R, t));
        }
    }
    im.set(cx - 1, base - h + 2, R[0]);   // the tie
    im.set(cx, base - h + 2, R[1]);
    im.set(cx + 1, base - h + 2, R[0]);
}
inline void post(Img& im, int x0, int y0, int w, int h, const Ramp& R, uint32_t seed) { beam(im, x0, y0, w, h, R, seed); }

inline void flowerDots(Img& im, int x0, int y0, int w, int h, uint32_t seed, const u32* cols, int nc, float dens) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (nz(x, y, seed) < dens) im.set(x0 + x, y0 + y, cols[hash2(x, y, seed + 5) % (uint32_t)nc]);
}


// ------------------------------------------------------------------ the buildings
inline void chimneyBricks(Img& im, int x0, int y0, int w, int h, const Ramp& R, uint32_t seed) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int row = y / 3, ly = y % 3;
            const int xs = x + (row & 1) * 3, lx = xs % 6;
            float t = 0.40f + nz(xs / 6, row, seed) * 0.30f;
            if (ly == 2) t = 0.10f;                       // mortar line
            else if (lx == 5) t -= 0.25f;
            else if (ly == 0) t += 0.16f;
            t += (0.5f - (float)x / (float)w) * 0.30f;    // lit on the left
            im.set(x0 + x, y0 + y, tone(R, t));
        }
}
inline void chimneyCap(Img& im, int x0, int y0, int w, const Ramp& S) {
    for (int x = -1; x <= w; x++) {
        im.set(x0 + x, y0, S[3]);
        im.set(x0 + x, y0 + 1, S[2]);
        im.set(x0 + x, y0 + 2, S[0]);
    }
    for (int x = 1; x < w - 1; x++) im.set(x0 + x, y0, HEX(0x1c1820));   // the flue's dark mouth
}

inline Img paintLeather() {
    Img im(TADV_W, TADV_H);
    const int cx = TADV_CX, foot = TADV_FOOT;
    const Ramp roof = mkRamp(HEX(0x9b5233)), wood = mkRamp(HEX(0xcda46c)), dark = mkRamp(HEX(0x6a4125)), stone = mkRamp(HEX(0x908b94)),
               brick = mkRamp(HEX(0xa65a3e)), shut = mkRamp(HEX(0x7a5230)), hide = mkRamp(HEX(0xc08a52));
    // ---- the chimney (behind the roof)
    chimneyBricks(im, 76, 4, 12, 30, brick, 11);
    chimneyCap(im, 76, 2, 12, stone);
    // ---- the roof, with a hay-loft hatch and a hoist beam under the ridge
    roofTrap(im, cx, 8, 33, 30, 54, roof, 21, 7, 4, 0.05f);
    {
        const int hx = cx - 7, hy = 14, hw = 14, hh = 12;
        for (int y = 0; y < hh; y++)
            for (int x = 0; x < hw; x++) {
                float t = 0.10f + nz(x, y, 3) * 0.06f;
                if (x == 0 || y == 0) t = 0.55f;
                if (x == hw - 1 || y == hh - 1) t = 0.30f;
                im.set(hx + x, hy + y, tone(dark, t));
            }
        for (int y = 2; y < hh - 1; y += 2) for (int x = 2; x < hw - 2; x++) im.set(hx + x, hy + y, HEX(0x15121a));   // the dark loft inside
        for (int y = 3; y < hh - 1; y++) { im.set(hx + 3, hy + y, HEX(0x4a2f1a)); im.set(hx + hw - 4, hy + y, HEX(0x4a2f1a)); }
        beam(im, hx + hw - 2, hy - 3, 14, 3, dark, 5);           // the hoist beam
        for (int y = 0; y < 8; y++) im.set(hx + hw + 10, hy - 2 + y, HEX(0xcdb68a));   // a rope with a hook
        im.set(hx + hw + 10, hy + 6, HEX(0x6a6b78)); im.set(hx + hw + 9, hy + 7, HEX(0x6a6b78));
        im.set(hx + hw + 9, hy - 3, HEX(0x6a6b78)); im.set(hx + hw + 11, hy - 3, HEX(0x6a6b78));
        beam(im, hx - 1, hy + hh, hw + 2, 2, dark, 6);           // the sill of the hatch
    }
    // ---- the walls
    planks(im, 8, 34, 96, foot - 34 + 1, wood, 6, 41);
    darken(im, 8, 34, 96, 8, 0.62f, 0.16f);       // the eave's shadow, thickest at the top
    darken(im, 8, 42, 96, 4, 0.82f, 0.10f);
    gradV(im, 8, 60, 96, 20, 1.0f, 0.82f);        // dirt and damp near the ground
    beam(im, 8, 34, 96, 3, dark, 7);              // the wall plate
    beam(im, 8, 34, 3, foot - 34 + 1, dark, 8);   // corner posts
    beam(im, 101, 34, 3, foot - 34 + 1, dark, 9);
    stoneRows(im, 8, foot - 5, 96, 6, stone, 13, 3);   // the footing
    darken(im, 8, foot - 5, 96, 1, 1.15f, 0.f);
    // ---- windows with shutters, and the door
    windowAt(im, cx - 38, TADV_GLASS_Y, wood, 1, &shut, 0, 51);
    windowAt(im, cx + 26, TADV_GLASS_Y, wood, 1, &shut, 0, 52);
    doorAt(im, cx, 52, dark, mkRamp(HEX(0x8a5c34)), 61, false);
    // ---- the sign, hung from the eave
    signBoard(im, cx, 37, "LEATHERWORKS", mkRamp(HEX(0xd2a164)), HEX(0x3a2214), HEX(0x7a4a22), 71);
    // ---- the drying frame on the left (the hides are an animated overlay), a tanning vat, a bench of folded hides, barrels
    post(im, 0, 40, 2, 40, dark, 81);
    post(im, 10, 40, 2, 40, dark, 82);
    beam(im, 0, 40, 12, 2, dark, 83);
    beam(im, 0, 66, 12, 2, dark, 84);
    post(im, 1, 79, 2, 1, dark, 85);
    // vat
    for (int y = 0; y < 14; y++)
        for (int x = 0; x < 20; x++) {
            const float hw = 10.f, dx = (float)x - 9.5f;
            if (std::fabs(dx) > hw - 0.5f) continue;
            float t = 0.48f + nz(x, y >> 2, 91) * 0.10f;
            if (x < 2) t += 0.26f;
            if (x > 16) t -= 0.30f;
            if (x % 4 == 0) t -= 0.12f;
            if (y > 0) im.set(20 + x, 66 + y, tone(dark, t));
        }
    for (int x = 0; x < 20; x++) { im.set(20 + x, 66, dark[4]); im.set(20 + x, 67, dark[3]); }
    for (int x = 2; x < 18; x++) for (int y = 0; y < 3; y++) im.set(20 + x, 66 + y, mixc(HEX(0x5a3a1e), HEX(0x8a5a2a), (float)x / 18.f));   // the brown tanning liquor
    for (int y : {70, 75}) for (int x = 0; x < 20; x++) im.set(20 + x, y, x < 2 ? HEX(0x8a8b98) : (x > 17 ? HEX(0x2f2e38) : HEX(0x55566a)));   // iron hoops
    // bench with folded hides
    beam(im, 66, 73, 17, 2, dark, 92);
    post(im, 67, 75, 2, 5, dark, 93); post(im, 80, 75, 2, 5, dark, 94);
    for (int i = 0; i < 3; i++)
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 14 - i; x++) {
                float t = 0.50f + nz(x, y + i * 5, 95) * 0.12f;
                if (y == 0) t += 0.25f;
                if (y == 2) t -= 0.28f;
                if (x < 1) t += 0.15f;
                im.set(67 + x + (i == 1 ? 1 : 0), 71 - i * 3 + y + 0, tone(hide, t + (i == 1 ? 0.1f : 0.f)));
            }
    barrel(im, 98, foot, 14, dark, 96);
    barrel(im, 108, foot - 1, 11, dark, 97);
    sack(im, 90, foot, 8, 9, HEX(0xc9b88a), 98);
    selOutline(im);
    return im;
}


// ---- more building blocks
inline void clapboard(Img& im, int x0, int y0, int w, int h, const Ramp& R, int bh, uint32_t seed) {
    for (int y = 0; y < h; y++) {
        const int row = y / bh, ly = y % bh;
        const float tr = 0.40f + nz(row, 1, seed) * 0.16f;
        const int joint = (int)(nz(row, 2, seed) * 30.f) + 12;
        for (int x = 0; x < w; x++) {
            float t = tr;
            if (ly == 0) t += 0.28f;
            else if (ly == bh - 1) t -= 0.36f;
            else if (ly == bh - 2) t -= 0.10f;
            if (nz(x >> 1, y, seed + 3) < 0.10f) t -= 0.09f;
            if (nz(x, y, seed + 4) < 0.04f) t += 0.08f;
            if ((x + joint) % 29 == 0 && ly != 0) t -= 0.22f;
            im.set(x0 + x, y0 + y, tone(R, t));
        }
    }
}
// plaster panels between a timber frame; posts at the given x's, beams at the given y's (all picture coordinates)
inline void halfTimber(Img& im, int x0, int y0, int w, int h, const Ramp& P, const Ramp& T, const int* px, int np, const int* by, int nb, uint32_t seed) {
    plaster(im, x0, y0, w, h, P, seed);
    for (int i = 0; i < nb; i++) beam(im, x0, by[i], w, 3, T, seed + 10 + (uint32_t)i);
    for (int i = 0; i < np; i++) beam(im, px[i] - 1, y0, 3, h, T, seed + 20 + (uint32_t)i);
}
inline void brace(Img& im, int xa, int ya, int xb, int yb, const Ramp& T) {   // a diagonal timber, two px thick
    const int dx = std::abs(xb - xa), dy = std::abs(yb - ya), n = std::max(dx, dy);
    for (int i = 0; i <= n; i++) {
        const int x = xa + (xb - xa) * i / std::max(1, n), y = ya + (yb - ya) * i / std::max(1, n);
        im.set(x, y, T[2]); im.set(x + 1, y, T[1]); im.set(x, y - 1, T[3]);
    }
}
inline void awningBody(Img& im, int x0, int x1, int y0, int h, u32 c1, u32 c2, int sw, uint32_t seed) {
    const Ramp A = mkRamp(c1), B = mkRamp(c2);
    for (int y = 0; y < h; y++)
        for (int x = x0; x < x1; x++) {
            const int s = (x - x0) / sw, lx = (x - x0) % sw;
            const Ramp& R = (s & 1) ? B : A;
            float t = 0.52f - 0.04f * (float)y;
            if (lx == 0) t += 0.10f;
            if (lx == sw - 1) t -= 0.12f;
            if (y == 0) t += 0.16f;
            if (nz(x, y, seed) < 0.05f) t -= 0.05f;
            im.set(x, y0 + y, tone(R, t));
        }
    for (int x = x0; x < x1; x++) im.set(x, y0 + h, HEX(0x3a2214));   // the pole it hangs from, seen end-on as a dark line
    darken(im, x0, y0 + h + 1, x1 - x0, 3, 0.72f, 0.14f);              // the awning's shadow on the wall (only where the wall is)
}
inline void potPlant(Img& im, int cx, int base, int pw, int ph, u32 potC, u32 leafC, const u32* flowers, int nf, uint32_t seed, int foliageH = 8) {
    const Ramp P = mkRamp(potC), L = mkRamp(leafC);
    for (int y = 0; y < ph; y++) {
        const int hw = pw / 2 - (y * 2 > ph ? 1 : 0);
        for (int x = -hw; x <= hw; x++) {
            float t = 0.50f;
            if (x == -hw) t += 0.24f;
            if (x >= hw - 1) t -= 0.28f;
            if (y == 0) t += 0.18f;
            if (y == ph - 1) t -= 0.3f;
            im.set(cx + x, base - ph + 1 + y, tone(P, t));
        }
    }
    for (int y = 0; y < foliageH; y++) {
        const int hw = (int)((pw / 2 + 2) * std::sin(((float)y + 1.5f) / (float)(foliageH + 1) * 3.14159f * 0.95f) + 0.5f);
        for (int x = -hw; x <= hw; x++) {
            float t = 0.45f + nz(x + cx, y, seed) * 0.35f;
            if (y == 0 || x == -hw) t += 0.1f;
            if (x >= hw - 1 || y == foliageH - 1) t -= 0.25f;
            im.set(cx + x, base - ph - foliageH + 1 + y, tone(L, t));
        }
    }
    for (int i = 0; i < nf * 3; i++) {
        const int x = (int)(nz(i, 1, seed + 9) * (pw + 2)) - pw / 2 - 1, y = (int)(nz(i, 2, seed + 9) * (foliageH - 2));
        if (cA(im.get(cx + x, base - ph - foliageH + 2 + y))) im.set(cx + x, base - ph - foliageH + 2 + y, flowers[i % nf]);
    }
}
inline void logEnd(Img& im, int cx, int cy, int r, const Ramp& bark, uint32_t seed) {   // the cut end of a log
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            const float d = std::sqrt((float)(x * x + y * y));
            if (d > (float)r + 0.3f) continue;
            u32 c;
            if (d > (float)r - 1.1f) c = bark[1];
            else {
                const int ring = (int)(d * 1.6f);
                c = (ring & 1) ? HEX(0xe3b97a) : HEX(0xcf9d5c);
                if (d < 1.0f) c = HEX(0xb57f42);
            }
            if (x + y < -r) c = mixc(c, HEX(0xffffff), 0.12f);
            im.set(cx + x, cy + y, c);
        }
}

inline Img paintWorkshop() {
    Img im(TADV_W, TADV_H);
    const int cx = TADV_CX, foot = TADV_FOOT;
    const Ramp roof = mkRamp(HEX(0x2f7f70)), wood = mkRamp(HEX(0xcaa86e)), dark = mkRamp(HEX(0x6b4626)), stone = mkRamp(HEX(0x8d8a92)),
               metal = mkRamp(HEX(0x9aa0aa)), trim = mkRamp(HEX(0xe6d3a4)), log = mkRamp(HEX(0x7a5532)), shut = mkRamp(HEX(0x3f8a78));
    // ---- the stovepipe (behind the roof) with a rain cap
    for (int y = 0; y < 26; y++)
        for (int x = 0; x < 6; x++) {
            float t = 0.45f + (x == 0 ? 0.30f : 0.f) - (x == 5 ? 0.30f : 0.f) + ((y % 9) == 0 ? -0.18f : 0.f);
            im.set(80 + x, 2 + y, tone(metal, t));
        }
    for (int x = -2; x < 8; x++) { im.set(80 + x, 1, metal[3]); im.set(80 + x, 2, metal[1]); }
    for (int x = 0; x < 6; x++) im.set(80 + x, 0, metal[4]);
    // ---- slate roof with a round window for the big gear (the gear itself is animated)
    roofTrap(im, cx, 6, 33, 34, 54, roof, 211, 8, 4, 0.03f);
    for (int y = -11; y <= 11; y++)
        for (int x = -11; x <= 11; x++) {
            const float d = std::sqrt((float)(x * x + y * y));
            if (d > 11.5f) continue;
            u32 c = d > 10.2f ? dark[3] : (d > 9.2f ? dark[1] : mixc(HEX(0x1d2630), HEX(0x2f4452), 0.5f + 0.5f * (float)y / 11.f));
            if (d <= 9.2f && x + y < -6) c = mixc(c, HEX(0x6a8aa0), 0.30f);
            im.set(cx + x, 21 + y, c);
        }
    // ---- walls: horizontal clapboard, a timber plate, corner posts, a stone footing
    clapboard(im, 8, 34, 96, foot - 34 + 1, wood, 5, 301);
    darken(im, 8, 34, 96, 8, 0.62f, 0.16f);
    darken(im, 8, 42, 96, 4, 0.84f, 0.10f);
    gradV(im, 8, 60, 96, 20, 1.0f, 0.84f);
    beam(im, 8, 34, 96, 3, dark, 307);
    beam(im, 8, 34, 3, foot - 34 + 1, dark, 308);
    beam(im, 101, 34, 3, foot - 34 + 1, dark, 309);
    stoneRows(im, 8, foot - 4, 96, 5, stone, 313, 3);
    windowAt(im, cx - 38, TADV_GLASS_Y, trim, 1, &shut, 0, 311);
    windowAt(im, cx + 26, TADV_GLASS_Y, trim, 1, &shut, 0, 312);
    doorAt(im, cx, 52, mkRamp(HEX(0x8a5a30)), dark, 321, true);
    signBoard(im, cx, 37, "WORKSHOP", mkRamp(HEX(0x3c9a86)), HEX(0xf4ecd2), HEX(0xcbb98a), 331);
    // ---- the tool wall: hammer, saw, square and spanner hung on a board between the door and the right window
    beam(im, 66, 50, 14, 13, dark, 341);
    for (int y = 51; y < 62; y++) for (int x = 67; x < 79; x++) im.set(x, y, tone(dark, 0.22f + nz(x, y, 342) * 0.10f));
    for (int y = 0; y < 8; y++) { im.set(70, 52 + y, HEX(0x7a4a22)); im.set(69, 52 + y, HEX(0xa8743f)); }  // hammer handle
    for (int x = 0; x < 5; x++) { im.set(68 + x, 52, metal[3]); im.set(68 + x, 53, metal[1]); }
    for (int i = 0; i < 9; i++) { im.set(74 + i / 3, 52 + i, metal[2]); im.set(75 + i / 3, 52 + i, metal[4]); }   // a saw blade
    for (int i = 0; i < 9; i += 2) im.set(73 + i / 3, 53 + i, metal[0]);
    for (int y = 0; y < 5; y++) im.set(76, 57 + y, HEX(0xd9a54a));   // a folding rule
    for (int x = 0; x < 4; x++) im.set(76 + x, 61, HEX(0xd9a54a));
    // ---- the lumber: a stack of logs on the left, planks on the right, a sawhorse and a ladder
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4 - r; c++) logEnd(im, 6 + c * 7 + r * 3, 74 - r * 6, 3, log, 351 + (uint32_t)(r * 7 + c));
    for (int c = 0; c < 4; c++) logEnd(im, 6 + c * 7, 78, 3, log, 361 + (uint32_t)c);
    for (int i = 0; i < 5; i++) {   // planks stacked on the right (their ends face the viewer)
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 16; x++) {
                float t = 0.50f + nz(x, y + i * 3, 371) * 0.10f;
                if (y == 0) t += 0.25f;
                if (y == 2) t -= 0.30f;
                if (x == 15) t -= 0.18f;
                im.set(94 + x, 78 - i * 3 + y - 0, tone(wood, t));
            }
    }
    beam(im, 31, 71, 20, 2, dark, 381);   // the sawhorse top
    for (int i = 0; i < 8; i++) { im.set(33 + i / 2, 73 + i, dark[2]); im.set(48 - i / 2, 73 + i, dark[2]); im.set(34 + i / 2, 73 + i, dark[1]); im.set(47 - i / 2, 73 + i, dark[1]); }
    for (int x = 0; x < 16; x++) { im.set(33 + x, 69, wood[3]); im.set(33 + x, 70, wood[1]); }   // the plank on it
    for (int x = 0; x < 10; x++) im.set(40 + x, 67 - x / 5, metal[3]);   // a handsaw resting on it
    for (int x = 0; x < 10; x += 2) im.set(40 + x, 68 - x / 5, metal[0]);
    im.set(50, 66, dark[2]); im.set(50, 67, dark[2]);
    // a barrel of nails and a stack of sawn boards leaning at the door
    barrel(im, 88, foot, 12, dark, 391);
    selOutline(im);
    return im;
}

inline Img paintStore() {
    Img im(TADV_W, TADV_H);
    const int cx = TADV_CX, foot = TADV_FOOT;
    const Ramp roof = mkRamp(HEX(0xb7392e)), plast = mkRamp(HEX(0xefe1bc)), timb = mkRamp(HEX(0x6b4627)), stone = mkRamp(HEX(0x96928f)),
               brick = mkRamp(HEX(0xa4573c)), crateW = mkRamp(HEX(0xb9854a));
    chimneyBricks(im, 18, 4, 11, 26, brick, 411);
    chimneyCap(im, 18, 2, 11, stone);
    roofTrap(im, cx, 6, 30, 22, 54, roof, 421, 7, 4, 0.02f);
    // a small dormer with a striped canopy
    for (int y = 0; y < 14; y++)
        for (int x = 0; x < 20; x++) {
            const int hw = 3 + y * 7 / 13 + (y > 6 ? 0 : 0);
            if (std::abs(x - 10) > std::min(9, hw)) continue;
            im.set(cx - 10 + x, 10 + y, tone(roof, 0.82f - (float)x * 0.01f));
        }
    for (int y = 0; y < 10; y++)
        for (int x = 0; x < 14; x++) {
            u32 c = mixc(HEX(0xa8dcec), HEX(0x3f7f9c), (float)y / 9.f);
            if (x + y == 5 || x + y == 6) c = mixc(c, HEX(0xffffff), 0.5f);
            if (x == 0 || x == 13 || y == 0 || x == 7) c = plast[1];
            if (y == 5) c = plast[1];
            im.set(cx - 7 + x, 16 + y, c);
        }
    for (int x = -9; x <= 9; x++) { im.set(cx + x, 15, plast[3]); im.set(cx + x, 26, plast[0]); }
    // walls: half-timbered plaster
    const int posts[] = {9, 36, 76, 102};
    const int beams[] = {31, 60};
    halfTimber(im, 8, 31, 96, foot - 31 + 1, plast, timb, posts, 4, beams, 2, 431);
    brace(im, 9, 46, 20, 33, timb); brace(im, 102, 46, 92, 33, timb);
    darken(im, 8, 31, 96, 7, 0.64f, 0.16f);
    darken(im, 8, 38, 96, 3, 0.86f, 0.10f);
    gradV(im, 8, 62, 96, 18, 1.0f, 0.86f);
    stoneRows(im, 8, foot - 4, 96, 5, stone, 441, 3);
    windowAt(im, cx - 38, TADV_GLASS_Y, timb, 0, nullptr, 0, 451);
    windowAt(im, cx + 26, TADV_GLASS_Y, timb, 0, nullptr, 0, 452);
    doorAt(im, cx, 52, mkRamp(HEX(0x9a2e28)), timb, 461, false, HEX(0xf2c94c));
    // striped awning over the windows (its scalloped hem is an animated overlay, so the wall shows under it here)
    awningBody(im, 10, 102, 41, 5, HEX(0xd8443f), HEX(0xf4efe4), 6, 471);
    signBoard(im, cx, 31, "GENERAL STORE", mkRamp(HEX(0xd8aa66)), HEX(0x3a2214), HEX(0x8a2e2a), 481);
    // goods: crates of fruit on the left, brooms, a barrel, sacks, a chalkboard
    crate(im, 9, foot, 15, 11, crateW, 491);
    const u32 apples[3] = {HEX(0xd8443f), HEX(0xe9593f), HEX(0xf2a233)};
    for (int x = 0; x < 13; x += 2) for (int y = 0; y < 2; y++) { im.set(10 + x, foot - 12 + y, apples[(x / 2 + y) % 3]); im.set(11 + x, foot - 12 + y, shadeC(apples[(x / 2 + y) % 3], 0.8f)); }
    crate(im, 11, foot - 11, 11, 8, crateW, 492);
    const u32 greens[3] = {HEX(0x6fae4a), HEX(0x8fc65a), HEX(0x4f9a3e)};
    for (int x = 0; x < 9; x += 2) { im.set(12 + x, foot - 19, greens[(x / 2) % 3]); im.set(13 + x, foot - 19, shadeC(greens[(x / 2) % 3], 0.8f)); im.set(12 + x, foot - 20, greens[(x / 2 + 1) % 3]); }
    for (int i = 0; i < 3; i++) {   // brooms leaning on the wall
        const int bx = 28 + i * 3;
        for (int y = 0; y < 22; y++) im.set(bx + (y > 15 ? 0 : 0), foot - 22 + y, HEX(0x9a7040));
        for (int y = 0; y < 6; y++) for (int x = -2; x <= 2; x++) im.set(bx + x, foot - 6 + y, (x + y) % 2 ? HEX(0xd9b24a) : HEX(0xb58a30));
    }
    barrel(im, 92, foot, 14, mkRamp(HEX(0x8a5a30)), 493);
    sack(im, 101, foot, 9, 10, HEX(0xd6c48f), 494);
    sack(im, 80, foot, 9, 8, HEX(0xc9b27a), 495);
    // an A-frame chalkboard by the door
    for (int i = 0; i < 12; i++) { im.set(66 + i / 4, foot - 14 + i, timb[2]); im.set(76 - i / 4, foot - 14 + i, timb[1]); }
    for (int y = 0; y < 9; y++) for (int x = 0; x < 8; x++) im.set(67 + x, foot - 13 + y, tone(mkRamp(HEX(0x2f3b36)), 0.45f + nz(x, y, 497) * 0.08f));
    im.text(68, foot - 12, "SALE", HEX(0xf4efe4));
    selOutline(im);
    return im;
}

inline Img paintFlower() {
    Img im(TADV_W, TADV_H);
    const int cx = TADV_CX, foot = TADV_FOOT;
    const Ramp roof = mkRamp(HEX(0x9a78c8)), plast = mkRamp(HEX(0xf3d2de)), timb = mkRamp(HEX(0xf4efe6)), stone = mkRamp(HEX(0xa39da3)),
               door = mkRamp(HEX(0x5f9a4a)), wood = mkRamp(HEX(0x8a5c34)), leaf = mkRamp(HEX(0x4f9a52));
    roofTrap(im, cx, 6, 33, 34, 54, roof, 511, 6, 3, 0.0f);
    // round dormer with a flowering window
    for (int y = -9; y <= 9; y++)
        for (int x = -11; x <= 11; x++) {
            const float d = std::sqrt((float)(x * x) / 1.5f + (float)(y * y));
            if (d > 9.6f) continue;
            u32 c = d > 8.6f ? timb[2] : (d > 7.6f ? timb[1] : mixc(HEX(0xbfe6f0), HEX(0x6aa8c0), (float)(y + 9) / 18.f));
            if (d <= 7.6f && (x == 0 || y == 0)) c = timb[1];
            if (d <= 7.6f && x + y == -4) c = mixc(c, HEX(0xffffff), 0.5f);
            im.set(cx + x, 21 + y, c);
        }
    const int posts[] = {9, 102};
    const int beams[] = {34, 62};
    halfTimber(im, 8, 34, 96, foot - 34 + 1, plast, timb, posts, 2, beams, 2, 521);
    darken(im, 8, 34, 96, 8, 0.66f, 0.16f);
    darken(im, 8, 42, 96, 4, 0.86f, 0.08f);
    gradV(im, 8, 62, 96, 18, 1.0f, 0.88f);
    stoneRows(im, 8, foot - 4, 96, 5, stone, 531, 3);
    windowAt(im, cx - 38, TADV_GLASS_Y, timb, 1, &door, 1, 541);
    windowAt(im, cx + 26, TADV_GLASS_Y, timb, 1, &door, 1, 542);
    // the door: green with a round top, a glass pane and a wreath
    doorAt(im, cx, 52, door, timb, 551, true, HEX(0xf2c94c));
    for (int y = 0; y < 6; y++) for (int x = 0; x < 6; x++) { u32 c = mixc(HEX(0xbfe6f0), HEX(0x6aa8c0), (float)y / 5.f); if (x + y == 4) c = HEX(0xffffff); im.set(cx - 5 + x, 55 + y, c); }
    signBoard(im, cx, 37, "FLOWER SHOP", mkRamp(HEX(0xf1d9b8)), HEX(0x6a3a5a), HEX(0xb87aa0), 561);
    // a rose trellis climbing the left wall, over the window's shutter side
    for (int y = 0; y < 38; y++) { im.set(2, 42 + y, timb[2]); im.set(3, 42 + y, timb[1]); }
    const u32 roses[4] = {HEX(0xe8584f), HEX(0xf08ab0), HEX(0xf4efe6), HEX(0xf2c94c)};
    for (int y = 0; y < 38; y++) for (int x = 0; x < 8; x++) {
        const float d = nz(x, y, 571);
        if (d < 0.55f && x + (y & 3) < 7 && (y > 10 || x < 4)) im.set(x, 42 + y, tone(leaf, 0.35f + nz(y, x, 572) * 0.5f));
        if (d > 0.93f && x < 7) im.set(x, 42 + y, roses[(x + y) & 3]);
    }
    // potted plants at the door, a bench, a watering can, flower tubs
    const u32 fl1[3] = {HEX(0xe8584f), HEX(0xf2c94c), HEX(0xf4efe6)}, fl2[3] = {HEX(0xb48ae8), HEX(0xf08ab0), HEX(0xf4efe6)}, fl3[2] = {HEX(0xf2c94c), HEX(0xf08a3a)};
    potPlant(im, cx - 16, foot, 8, 7, 0xc6743c, 0x4f9a52, fl1, 3, 581, 9);
    potPlant(im, cx + 16, foot, 8, 7, 0xc6743c, 0x4f9a52, fl2, 3, 582, 9);
    potPlant(im, 10, foot, 9, 8, 0x8a5c34, 0x5faa5a, fl3, 2, 583, 8);
    // a bench with a bucket of cut flowers on the right
    beam(im, 70, 72, 17, 2, wood, 591);
    post(im, 71, 74, 2, 6, wood, 592); post(im, 84, 74, 2, 6, wood, 593);
    for (int i = 0; i < 3; i++) { for (int y = 0; y < 8; y++) im.set(74 + i * 3, 62 + y, tone(leaf, 0.5f)); im.set(74 + i * 3, 61, roses[i]); im.set(73 + i * 3, 62, roses[i]); im.set(75 + i * 3, 62, shadeC(roses[i], 0.85f)); }
    for (int y = 0; y < 6; y++) for (int x = 0; x < 11; x++) im.set(72 + x, 66 + y, tone(mkRamp(HEX(0x8aa0b0)), 0.42f + (x < 2 ? 0.25f : (x > 8 ? -0.3f : 0.f)) + (y == 0 ? 0.2f : 0.f)));
    barrel(im, 98, foot, 12, mkRamp(HEX(0x9a6a3a)), 594);
    const u32 fl4[4] = {HEX(0xe8584f), HEX(0xf2c94c), HEX(0xf08ab0), HEX(0xb48ae8)};
    flowerDots(im, 94, foot - 14, 9, 4, 595, fl4, 4, 0.55f);
    for (int y = 0; y < 5; y++) for (int x = 0; x < 9; x++) if (nz(x, y, 596) < 0.55f) im.set(94 + x, foot - 15 + y + 1, tone(leaf, 0.4f + nz(x, y, 597) * 0.4f));
    selOutline(im);
    return im;
}

inline Img paintSalon() {
    Img im(TADV_W, TADV_H);
    const int cx = TADV_CX, foot = TADV_FOOT;
    const Ramp roof = mkRamp(HEX(0x8a4a9c)), wall = mkRamp(HEX(0xcdeaf0)), trim = mkRamp(HEX(0xffffff)), stone = mkRamp(HEX(0xa7a4ad)), door = mkRamp(HEX(0x3f6f94)),
               wood = mkRamp(HEX(0x7a5230)), brass = mkRamp(HEX(0xe0b040));
    roofTrap(im, cx, 12, 33, 28, 54, roof, 611, 8, 4, 0.0f);
    // the gable plaque for the animated scissors
    for (int y = -10; y <= 10; y++)
        for (int x = -12; x <= 12; x++) {
            const float d = std::sqrt((float)(x * x) / 1.44f + (float)(y * y));
            if (d > 10.3f) continue;
            u32 c = d > 9.3f ? brass[2] : (d > 8.3f ? brass[1] : mixc(HEX(0xfbeefa), HEX(0xe3c6ec), (float)(y + 10) / 20.f));
            if (d > 9.3f && x + y < -4) c = brass[4];
            im.set(cx + x, 24 + y, c);
        }
    // walls: pale blue plaster with white quoins and a pilaster each side
    plaster(im, 8, 34, 96, foot - 34 + 1, wall, 621);
    beam(im, 8, 34, 96, 3, trim, 622);
    for (int sx : {8, 99}) { beam(im, sx, 34, 5, foot - 34 + 1, trim, 623 + (uint32_t)sx); for (int y = 38; y < foot - 4; y += 6) for (int x = 0; x < 5; x++) im.set(sx + x, y, trim[1]); }
    darken(im, 8, 34, 96, 8, 0.70f, 0.14f);
    darken(im, 8, 42, 96, 4, 0.88f, 0.08f);
    gradV(im, 8, 62, 96, 18, 1.0f, 0.90f);
    stoneRows(im, 8, foot - 4, 96, 5, stone, 631, 3);
    windowAt(im, cx - 38, TADV_GLASS_Y, trim, 0, nullptr, 0, 641);
    windowAt(im, cx + 26, TADV_GLASS_Y, trim, 0, nullptr, 0, 642);
    doorAt(im, cx, 52, door, trim, 651, true, HEX(0xe0b040));
    for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) { const float d = std::sqrt((float)((x - 2) * (x - 2)) + (float)((y - 3) * (y - 3)) * 0.6f); if (d < 3.f) im.set(cx - 2 + x - 1, 55 + y, mixc(HEX(0xbfe6f0), HEX(0x6aa8c0), (float)y / 6.f)); }
    signBoard(im, cx, 37, "SALON", mkRamp(HEX(0xf4e6fa)), HEX(0x5a2a6a), HEX(0xb06ac0), 661);
    // little striped awnings over both windows (the hems are animated overlays)
    awningBody(im, cx - 41, cx - 24, 43, 3, HEX(0x9a4ab0), HEX(0xffffff), 4, 671);
    awningBody(im, cx + 23, cx + 40, 43, 3, HEX(0x9a4ab0), HEX(0xffffff), 4, 672);
    // topiary in tubs by the door, a bench with a mirror board, a boot-scraper
    const u32 none[1] = {HEX(0xf4efe6)};
    potPlant(im, cx - 17, foot, 9, 7, 0xb6683a, 0x3f8a4a, none, 1, 681, 12);
    potPlant(im, cx + 17, foot, 9, 7, 0xb6683a, 0x3f8a4a, none, 1, 682, 12);
    beam(im, 10, 73, 22, 2, wood, 691);
    post(im, 12, 75, 2, 5, wood, 692); post(im, 28, 75, 2, 5, wood, 693);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 6; x++) im.set(14 + x * 2, 64 + y, tone(mkRamp(HEX(0xbfd8e6)), 0.5f + (x + y == 4 ? 0.4f : 0.f)));
    for (int x = 13; x < 27; x++) { im.set(x, 63, brass[3]); im.set(x, 72, brass[1]); }
    for (int y = 63; y < 73; y++) { im.set(13, y, brass[2]); im.set(26, y, brass[1]); }
    // hand mirror and brushes on a stand on the right
    for (int y = 0; y < 12; y++) for (int x = 0; x < 3; x++) im.set(88 + x, foot - 12 + y, tone(wood, 0.5f - (x == 2 ? 0.3f : 0.f) + (x == 0 ? 0.2f : 0.f)));
    for (int y = 0; y < 5; y++) for (int x = 0; x < 9; x++) im.set(85 + x, foot - 16 + y, tone(wood, 0.55f - (y == 4 ? 0.3f : 0.f) + (y == 0 ? 0.2f : 0.f)));
    sack(im, 80, foot, 9, 7, HEX(0xe6d6ee), 695);
    selOutline(im);
    return im;
}


// ------------------------------------------------------------------ a final colour pass: a little more saturation and contrast, like the hand-drawn smith
inline void richen(Img& im, float sat = 1.16f, float contrast = 1.07f) {
    for (auto& c : im.p) {
        if (!cA(c)) continue;
        const float r = cR(c) / 255.f, g = cG(c) / 255.f, b = cB(c) / 255.f;
        const float l = (std::max(r, std::max(g, b)) + std::min(r, std::min(g, b))) * 0.5f;
        auto ch = [&](float v) { return std::max(0.f, std::min(1.f, ((l + (v - l) * sat) - 0.5f) * contrast + 0.5f)); };
        c = RGBA((int)(ch(r) * 255.f), (int)(ch(g) * 255.f), (int)(ch(b) * 255.f), cA(c));
    }
}

// ------------------------------------------------------------------ animated overlays
// Small pieces drawn over a building's picture, one frame at a time: (ox, oy) is the overlay's top-left corner in the building's picture,
// `fps` the frames per second and `clock` what runs them (0 = the game clock, 1 = the wind clock: faster in a gale), `phase` shifts it in time.
struct Anim {
    int ox = 0, oy = 0;
    float fps = 6.f, phase = 0.f;
    int clock = 0;
    std::vector<Img> f;
};
constexpr float TADV_PI = 3.14159265f;

inline Img hideFrame(int N, int f) {   // a stretched hide, tied at its corners, rippling in the wind
    Img im(12, 26);
    const Ramp H = mkRamp(HEX(0xc89458));
    const float ph = 2.f * TADV_PI * (float)f / (float)N;
    for (int y = 0; y < 23; y++) {
        const float k = (float)y / 22.f;
        const int dx = (int)std::lround(1.2f * std::sin(ph + (float)y * 0.34f) * (0.25f + 0.75f * k));
        const int w = 8 - (y > 18 ? 1 : 0) - (y > 21 ? 1 : 0);
        for (int x = 0; x < w; x++) {
            float t = 0.50f + (nz(x, y, 701) - 0.5f) * 0.14f;
            if (x == 0) t += 0.22f;
            if (x == w - 1) t -= 0.26f;
            if (y == 0) t += 0.15f;
            if (nz(x, y >> 1, 702) < 0.10f) t -= 0.16f;   // darker patches of the coat
            if (nz(x >> 1, y, 703) < 0.07f) t += 0.12f;
            im.set(2 + x + dx, 1 + y, tone(H, t));
        }
    }
    im.set(2, 0, HEX(0x3a2a1c)); im.set(9, 0, HEX(0x3a2a1c));   // the cords
    im.set(2, 1, HEX(0x3a2a1c)); im.set(9, 1, HEX(0x3a2a1c));
    selOutline(im);
    return im;
}
inline Img bubblesFrame(int N, int f) {   // the tanning vat bubbles
    Img im(16, 6);
    for (int i = 0; i < 3; i++) {
        const float t = std::fmod((float)(f + i * 3) / (float)N, 1.f);
        const int bx = 2 + i * 5 + (int)(nz(i, 1, 711) * 2.f), r = t < 0.55f ? (t < 0.25f ? 0 : 1) : 2;
        const int by = 3 - (int)(t * 2.f);
        if (t > 0.88f) continue;   // popped
        if (r == 0) im.set(bx, by, HEX(0xd2a870));
        else if (r == 1) { im.set(bx, by, HEX(0xe8c590)); im.set(bx + 1, by, HEX(0xb98a52)); im.set(bx, by + 1, HEX(0xb98a52)); }
        else { for (int a = 0; a < 8; a++) { static const int ox[8] = {0, 1, 2, 2, 1, 0, -1, -1}, oy[8] = {-1, -1, 0, 1, 2, 2, 1, 0}; im.set(bx + ox[a], by + oy[a], a < 3 ? HEX(0xf4dcae) : HEX(0xa97a46)); } }
    }
    return im;
}
inline Img gearFrame(int N, int f) {   // the big gear on the workshop's gable (12 teeth: it repeats every 30 degrees)
    Img im(20, 20);
    const Ramp M = mkRamp(HEX(0x8792a6));
    const float rot = (30.f * (float)f / (float)N) * TADV_PI / 180.f;
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 20; x++) {
            const float dx = (float)x - 9.5f, dy = (float)y - 9.5f, r = std::sqrt(dx * dx + dy * dy);
            float a = std::atan2(dy, dx) - rot;
            a = std::fmod(a * 180.f / TADV_PI + 720.f, 30.f);
            const bool tooth = std::fabs(a - 15.f) < 8.5f;
            const float outer = tooth ? 8.7f : 6.9f;
            if (r > outer) continue;
            float aa = std::fmod(std::atan2(dy, dx) * 180.f / TADV_PI + 720.f, 90.f);
            const bool window = r > 3.2f && r < 6.0f && aa > 14.f && aa < 76.f;   // the openings between the four spokes (fixed in space: the gear's own spokes turn)
            (void)window;
            float sa = std::fmod(a * 3.f, 90.f);   // (spokes turn with the gear)
            const bool open = r > 3.0f && r < 5.9f && sa > 16.f && sa < 74.f;
            if (open) continue;
            if (r < 1.5f) { im.set(x, y, HEX(0x1c2430)); continue; }
            float t = 0.55f + (-(dx + dy) / (r + 0.5f)) * 0.22f * std::min(1.f, r / 6.f);
            if (r > outer - 1.1f) t += (dx + dy < 0 ? 0.20f : -0.22f);
            if (r < 3.0f) t -= 0.05f;
            im.set(x, y, tone(M, t));
        }
    selOutline(im, 0.30f);
    return im;
}
inline Img sawdustFrame(int N, int f) {
    Img im(16, 14);
    const u32 col[3] = {HEX(0xe9cf9a), HEX(0xd8b878), HEX(0xf4e4b8)};
    for (int j = 0; j < 6; j++) {
        const int t = (f + j * 3) % N;
        const float vx = 0.7f + nz(j, 1, 721) * 0.8f, vy = 2.4f + nz(j, 2, 721) * 1.6f;
        const float x = 2.f + vx * (float)t, y = 11.f - (vy * (float)t - 0.55f * (float)t * (float)t);
        if (t > N - 2) continue;
        im.set((int)x, (int)y, col[j % 3]);
    }
    return im;
}
inline Img hemFrame(int w, int sw, int N, int f, u32 c1, u32 c2, float amp, float freq) {   // the scalloped hem of a striped awning, rippling
    Img im(w, 6);
    const Ramp A = mkRamp(c1), B = mkRamp(c2);
    const float ph = 2.f * TADV_PI * (float)f / (float)N;
    for (int x = 0; x < w; x++) {
        const int s = x / sw, lx = x % sw;
        const Ramp& R = (s & 1) ? B : A;
        const float u = ((float)lx + 0.5f) / (float)sw * 2.f - 1.f;                 // -1 .. 1 across one scallop
        const float depth = 2.3f * std::sqrt(std::max(0.f, 1.f - u * u)) + 0.6f;    // semicircle hem
        const float wob = amp * std::sin(ph + (float)x * freq);
        const int d = std::max(1, (int)std::lround(depth + wob));
        for (int y = 0; y < d + 1; y++) {
            float t = 0.50f - 0.05f * (float)y;
            if (lx == 0) t += 0.10f;
            if (lx == sw - 1) t -= 0.12f;
            if (y == d) t -= 0.30f;
            im.set(x, y, tone(R, t));
        }
    }
    return im;
}
inline Img lanternFrame(int N, int f) {   // a lantern hanging from a chain, swinging
    Img im(14, 16);
    const float a = 0.30f * std::sin(2.f * TADV_PI * (float)f / (float)N);   // radians
    const float px = 7.f, py = 0.f;
    auto P = [&](float d, float s) { return std::make_pair(px + std::sin(a) * d + std::cos(a) * s, py + std::cos(a) * d - std::sin(a) * s); };
    for (int i = 0; i < 4; i++) { const auto q = P((float)i, 0.f); im.set((int)std::lround(q.first), (int)std::lround(q.second), HEX(0x4a4856)); }
    for (int d = 4; d < 12; d++)
        for (int s = -2; s <= 2; s++) {
            const auto q = P((float)d, (float)s);
            u32 c = HEX(0x2b2a36);
            if (d > 4 && d < 11 && std::abs(s) < 2) c = mixc(HEX(0xffe08a), HEX(0xfff6c8), (float)(11 - d) / 6.f);
            if (d == 4 || d == 11) c = HEX(0x45424f);
            im.set((int)std::lround(q.first), (int)std::lround(q.second), c);
            im.set((int)std::lround(q.first) + 0, (int)std::lround(q.second) + 0, c);
        }
    return im;
}
inline Img flowersFrame(int w, int N, int f, uint32_t seed, const u32* cols, int nc) {   // a window box's flowers swaying
    Img im(w, 9);
    const Ramp L = mkRamp(HEX(0x4f9a52));
    const float ph = 2.f * TADV_PI * (float)f / (float)N;
    for (int x = 0; x < w; x++) {
        const int h = 3 + (int)(nz(x, 1, seed) * 4.f);
        const int dx = (int)std::lround(0.9f * std::sin(ph + (float)x * 0.7f));
        for (int y = 0; y < h; y++) {
            const float k = (float)y / (float)h;
            const int sx = x + (int)std::lround((float)dx * k);
            im.set(sx, 8 - y, tone(L, 0.36f + nz(x, y, seed + 2) * 0.4f));
        }
        if (nz(x, 3, seed) < 0.6f) {
            const int sx = x + dx;
            const u32 c = cols[hash2(x, 4, seed) % (uint32_t)nc];
            im.set(sx, 8 - h, c);
            if (nz(x, 5, seed) < 0.5f) { im.set(sx + 1, 8 - h, shadeC(c, 0.85f)); im.set(sx, 7 - h, mixc(c, HEX(0xffffff), 0.35f)); }
        }
    }
    return im;
}
inline Img butterflyFrame(int N, int f, float phase, u32 wing, u32 wing2) {
    Img im(44, 28);
    const float t = (float)f / (float)N * 2.f * TADV_PI + phase;
    const float x = 20.f + 15.f * std::sin(t), y = 13.f + 8.f * std::sin(2.f * t + 0.6f);
    const bool up = (f & 2) == 0;
    const int ix = (int)std::lround(x), iy = (int)std::lround(y);
    const u32 body = HEX(0x2b2230);
    im.set(ix, iy, body); im.set(ix, iy + 1, body);
    if (up) { im.set(ix - 1, iy - 1, wing); im.set(ix - 2, iy - 2, wing); im.set(ix - 2, iy - 1, wing2); im.set(ix + 1, iy - 1, wing); im.set(ix + 2, iy - 2, wing); im.set(ix + 2, iy - 1, wing2); }
    else { im.set(ix - 1, iy, wing); im.set(ix - 2, iy, wing2); im.set(ix - 1, iy + 1, wing); im.set(ix + 1, iy, wing); im.set(ix + 2, iy, wing2); im.set(ix + 1, iy + 1, wing); }
    return im;
}
inline Img polePart(int N, int f) {   // the barber pole: a spiral of red, white and blue turning
    Img im(7, 28);
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 5; x++) {
            const int b = ((y + x * 2 + (N - f)) % 8 + 8) % 8;
            u32 c = b < 3 ? HEX(0xd8443f) : (b == 3 || b == 7) ? HEX(0xf4f0ea) : HEX(0x3c7fc7);
            if (x == 0) c = mixc(c, HEX(0xffffff), 0.30f);
            if (x == 1) c = mixc(c, HEX(0xffffff), 0.12f);
            if (x == 4) c = shadeC(c, 0.66f);
            if (x == 3) c = shadeC(c, 0.88f);
            im.set(1 + x, 2 + y, c);
        }
    for (int x = 0; x < 5; x++) { im.set(1 + x, 1, HEX(0xf2d27a)); im.set(1 + x, 26, HEX(0xb78a2a)); }
    selOutline(im, 0.30f);
    return im;
}
inline Img snipFrame(int openK) {   // the scissors in the salon's gable: 0 wide open .. 2 closed
    Img im(22, 20);
    static const float ang[3] = {0.55f, 0.30f, 0.07f};
    const float a = ang[std::max(0, std::min(2, openK))];
    const float cxp = 11.f, cyp = 11.f;
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i < 9; i++) {   // blade
            const float x = cxp + (float)side * std::sin(a) * (float)i, y = cyp - std::cos(a) * (float)i;
            im.set((int)std::lround(x), (int)std::lround(y), i > 6 ? HEX(0xffffff) : HEX(0xc8ced8));
            im.set((int)std::lround(x) + side, (int)std::lround(y), HEX(0x7a8294));
        }
        for (int i = 1; i < 5; i++) {   // shank to the handle (crossing)
            const float x = cxp - (float)side * std::sin(a * 1.4f) * (float)i, y = cyp + std::cos(a) * (float)i;
            im.set((int)std::lround(x), (int)std::lround(y), HEX(0x7a8294));
        }
        const float hx = cxp - (float)side * (std::sin(a * 1.4f) * 6.f + 1.f), hy = cyp + std::cos(a) * 6.f;   // handle ring
        for (int k = 0; k < 12; k++) {
            const float t = (float)k / 12.f * 2.f * TADV_PI;
            im.set((int)std::lround(hx + std::cos(t) * 2.4f), (int)std::lround(hy + std::sin(t) * 2.4f), k < 6 ? HEX(0xff9ee0) : HEX(0xc060b0));
        }
    }
    im.set(11, 11, HEX(0xf2d27a));
    selOutline(im, 0.30f);
    return im;
}

// all the overlays of one building (BLD_*), in the order they are drawn
inline std::vector<Anim> buildingAnims(int k) {
    std::vector<Anim> out;
    auto add = [&](int ox, int oy, float fps, int clock, float phase, int n, const std::function<Img(int)>& mk) {
        Anim a;
        a.ox = ox; a.oy = oy; a.fps = fps; a.clock = clock; a.phase = phase;
        for (int i = 0; i < n; i++) a.f.push_back(mk(i));
        out.push_back(std::move(a));
    };
    const int cx = TADV_CX;
    if (k == BLD_TANNER) {
        add(0, 41, 3.0f, 1, 0.f, 8, [](int i) { return hideFrame(8, i); });
        add(21, 64, 5.f, 0, 0.f, 8, [](int i) { return bubblesFrame(8, i); });
    } else if (k == BLD_WORKSHOP) {
        add(cx - 10, 21 - 10, 7.f, 0, 0.f, 6, [](int i) { return gearFrame(6, i); });
        add(38, 56, 7.f, 0, 0.f, 8, [](int i) { return sawdustFrame(8, i); });
    } else if (k == BLD_SHOP) {
        add(10, 47, 4.f, 1, 0.f, 8, [](int i) { return hemFrame(92, 6, 8, i, 0xd8443f, 0xf4efe4, 0.55f, 0.35f); });
        add(31, 46, 2.2f, 1, 0.f, 12, [](int i) { return lanternFrame(12, i); });
        add(66, 46, 2.2f, 1, 0.5f, 12, [](int i) { return lanternFrame(12, i); });
    } else if (k == BLD_FLOWER) {
        static const u32 c1[4] = {HEX(0xe8584f), HEX(0xf2c94c), HEX(0xf08ab0), HEX(0xf4efe6)}, c2[4] = {HEX(0xb48ae8), HEX(0xf08ab0), HEX(0xf4efe6), HEX(0xf2c94c)};
        add(cx - 40, 53, 3.0f, 1, 0.f, 8, [](int i) { return flowersFrame(16, 8, i, 801, c1, 4); });
        add(cx + 24, 53, 3.0f, 1, 0.3f, 8, [](int i) { return flowersFrame(16, 8, i, 802, c2, 4); });
        add(60, 52, 9.f, 0, 0.f, 24, [](int i) { return butterflyFrame(24, i, 0.f, HEX(0xf2a233), HEX(0xffd98a)); });
        add(56, 56, 9.f, 0, 1.f, 24, [](int i) { return butterflyFrame(24, (i * 5) % 24, 2.4f, HEX(0x6aa8f0), HEX(0xc4def8)); });
    } else if (k == BLD_SALON) {
        add(98, 47, 7.f, 0, 0.f, 8, [](int i) { return polePart(8, i); });
        add(cx - 11, 24 - 13, 3.f, 0, 0.f, 4, [](int i) { static const int seq[4] = {0, 1, 2, 1}; return snipFrame(seq[i & 3]); });
        add(cx - 41, 46, 4.f, 1, 0.f, 8, [](int i) { return hemFrame(17, 4, 8, i, 0x9a4ab0, 0xffffff, 0.4f, 0.5f); });
        add(cx + 23, 46, 4.f, 1, 0.4f, 8, [](int i) { return hemFrame(17, 4, 8, i, 0x9a4ab0, 0xffffff, 0.4f, 0.5f); });
    }
    return out;
}


// the finished picture of building k (BLD_TANNER .. BLD_SALON)
inline Img paintBuilding(int k) {
    Img im = k == BLD_TANNER ? paintLeather() : k == BLD_WORKSHOP ? paintWorkshop() : k == BLD_SHOP ? paintStore() : k == BLD_FLOWER ? paintFlower() : paintSalon();
    richen(im);
    return im;
}


// where the chimneys' mouths are in each building's picture (x, y): the town's smoke rises from here (Game::updateTownFx).
// The smith's picture is 128 x 88 (anchor 60, 82); the others are TADV_W x TADV_H (anchor TADV_CX, TADV_H - 1).
struct Chimney { int x, y; };
inline std::vector<Chimney> buildingChimneys(int k) {
    switch (k) {
        case BLD_SMITH: return {{31, 1}, {105, 11}};
        case BLD_TANNER: return {{82, 2}};
        case BLD_WORKSHOP: return {{83, 0}};
        case BLD_SHOP: return {{23, 2}};
        default: return {};
    }
}

}  // namespace tadv
