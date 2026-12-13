#pragma once
// desert_tiles.hpp - the desert's dunes drawn from tile pieces, the way the rest of the game draws its ground (tile_edges.hpp): a handful of small 16 x 16 pictures, each made
// once for a neighbour layout and drawn over the sand tile. Nothing is painted in world pixels and no noise is read: what a tile gets depends only on its own dune tone and
// that of its eight neighbours, so every piece is a crisp tile on the grid.
//
// The world gives each tile a dune tone (World::duneTone): +1..100 on a lit windward slope that rises to a crest, -1..-100 in the lee shadow behind it, 0 on flat ground.
//   - the lee shade is three layers (tone <= -1, <= -40, <= -80): each a flat blob of shade whose open sides end in a short dithered fringe, so the layers read as one soft band;
//   - the lit slope is a light ordered dither whose density follows the tone;
//   - the crest (tone >= 80) is a bright line drawn through the tile towards the neighbouring crest tiles, so the crest runs on, tile to tile, as one line;
//   - the wind ripples are small variants of two or three short wavy dashes laid along the way the crests lie (World::duneAng).
//
// The pieces: the world keeps the dune tone four times finer than a tile (World::duneHi, 4 x 4 samples to a tile), and a tile's piece is made from its own samples and a ring of
// one sample round them (6 x 6), so neighbouring tiles agree about everything on their border. From that field the piece is drawn with a few flat colours and ordered dither only:
//   - the lee shade is a four-level dither gradient (none, light, medium, deep) following how deep in the lee a pixel lies;
//   - the lit slope is a light dither whose density follows the tone;
//   - the crest is a two-pixel cream line where the tone turns from lee to lit, so it follows the true crest to the pixel (a tile-wide staircase would be much coarser).
// Pieces are kept by what is in them (the 36 samples), so every tile that looks the same shares one texture. The wind ripples are separate small pieces: a few short straight strokes
// along the way the crests lie (World::duneAng), laid over the tile where the tile's hash says so.
#include <algorithm>
#include <cmath>
#include "core/gfx.hpp"

namespace deserttile {

inline int bayer(int x, int y) {
    static const int B[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    return B[(y & 3) * 4 + (x & 3)];
}

// the tone at a pixel (px, py are in pixels from the tile's top left, -1..16 is fine): the 6 x 6 samples interpolated; sample (i, j) sits at ((i - 1 + 0.5) * 4, (j - 1 + 0.5) * 4)
inline float toneAtPx(const int8_t (&s)[6][6], float px, float py) {
    const float gx = px / 4.f - 0.5f + 1.f, gy = py / 4.f - 0.5f + 1.f;
    const int i0 = std::max(0, std::min(4, (int)std::floor(gx))), j0 = std::max(0, std::min(4, (int)std::floor(gy)));
    const float fx = std::max(0.f, std::min(1.f, gx - i0)), fy = std::max(0.f, std::min(1.f, gy - j0));
    const float a = s[j0][i0] + (s[j0][i0 + 1] - s[j0][i0]) * fx, b = s[j0 + 1][i0] + (s[j0 + 1][i0 + 1] - s[j0 + 1][i0]) * fx;
    return a + (b - a) * fy;
}

// the tile's dune piece (lee shade, lit slope and crest) from its 6 x 6 samples; empty (all clear) when the tile is flat
inline Img dunePiece(const int8_t (&s)[6][6]) {
    Img im(16, 16);
    static const int LEE_A[4] = {0, 46, 86, 128};
    static const int LIT_T[5] = {0, 1, 3, 5, 7};  // cells of the 16 in the ordered dither that are light, by lit level 0..4
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float t = toneAtPx(s, x + 0.5f, y + 0.5f), tE = toneAtPx(s, x + 1.5f, y + 0.5f);
            const float bv = (bayer(x, y) + 0.5f) / 16.f;
            if (t < -1.f) {  // the lee: dither between the four depths
                const float v = std::min(3.f, -t / 100.f * 3.4f);
                int lvl = (int)v;
                if (v - lvl > bv) lvl++;
                if (lvl > 0) im.set(x, y, RGBA(112, 64, 36, LEE_A[std::min(3, lvl)]));
            } else if (t > 1.f) {  // the lit slope
                const int lvl = std::min(4, 1 + (int)(t / 26.f));
                if (bayer(x, y) < LIT_T[lvl]) im.set(x, y, RGBA(255, 238, 186, 150));
            }
            if (t <= -10.f && tE >= 10.f) {  // the crest: the first two pixels of the lit side
                im.set(x + 1, y, RGBA(250, 236, 184, 255));
                im.set(x + 2, y, RGBA(232, 206, 146, 255));
            }
        }
    return im;
}

// smooth value noise 0..1: a lattice of hashed values, interpolated with a smoothstep (for the broad patches of ground colour)
inline float dnoise(float x, float y, uint32_t seed) {
    const int ix = (int)std::floor(x), iy = (int)std::floor(y);
    const float fx = x - ix, fy = y - iy, sx = fx * fx * (3.f - 2.f * fx), sy = fy * fy * (3.f - 2.f * fy);
    auto v = [&](int a, int b) { return (hash2(a, b, seed) & 0xFFFFu) / 65535.f; };
    const float a = v(ix, iy) + (v(ix + 1, iy) - v(ix, iy)) * sx, b = v(ix, iy + 1) + (v(ix + 1, iy + 1) - v(ix, iy + 1)) * sx;
    return a + (b - a) * sy;
}

// the broad patches of ground colour: classes 0 rust (the badlands), 1 bleached (the hardpan pans), 2 gold (the dune seas), 3 ochre (between). The world field is sampled at the
// tile CORNERS (the same value for the four tiles that meet there), a level 0..8 per class, and a tile's piece interpolates the four corners over its pixels and dithers the result
// (the strongest class at each pixel, drawn where the ordered dither is under the interpolated level): the patches fade away across tile borders and no tile shows as a square.
inline Img tintPiece(const int (&lv)[4][4]) {  // lv[class][corner]: corners NW NE SW SE
    static const u32 COL[4] = {RGBA(176, 88, 48, 78), RGBA(252, 238, 204, 86), RGBA(246, 198, 98, 70), RGBA(204, 138, 74, 64)};
    Img im(16, 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float fx = (x + 0.5f) / 16.f, fy = (y + 0.5f) / 16.f;
            float best = 0.f;
            int bc = 0;
            for (int c = 0; c < 4; c++) {
                const float top = lv[c][0] + (lv[c][1] - lv[c][0]) * fx, bot = lv[c][2] + (lv[c][3] - lv[c][2]) * fx, v = top + (bot - top) * fy;
                if (v > best) best = v, bc = c;
            }
            if (best > (float)bayer(x, y)) im.set(x, y, COL[bc]);  // level 8 = half the cells of the ordered dither (as before, when a tile had one level)
        }
    return im;
}

// the cracks of a hardpan flat: a net of dark hairline seams between plates about 14 pixels across (Voronoi cells), with a rare pebble. It lies in world pixels and repeats every
// 8 plates = 112 pixels = 7 tiles, so a tile's piece depends only on (tx mod 7, ty mod 7): the seams run on across the tile borders and 49 pieces serve the whole desert.
inline Img crackPiece(int ox, int oy, const int (&st)[4]) {  // st: how strong the hardpan flat is at the four corners (NW NE SW SE), 0..8: the seams and the plates thin out by dither
    Img im(16, 16);
    constexpr int C = 14, N = 8;
    auto pt = [&](int ci, int cj, float& px, float& py) {
        const uint32_t h = hash2(((ci % N) + N) % N, ((cj % N) + N) % N, 0x7ac1u);
        px = ci * C + 2.f + (float)(h % 10u);
        py = cj * C + 2.f + (float)((h >> 8) % 10u);
    };
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float fx = (x + 0.5f) / 16.f, fy = (y + 0.5f) / 16.f;
            const float top = st[0] + (st[1] - st[0]) * fx, bot = st[2] + (st[3] - st[2]) * fx, k = top + (bot - top) * fy;  // 0..8
            if (!(k * 2.f > (float)bayer(x, y))) continue;  // 8 = every cell
            const float wx = (float)(ox * 16 + x) + 0.5f, wy = (float)(oy * 16 + y) + 0.5f;
            const int ci = (int)std::floor(wx / C), cj = (int)std::floor(wy / C);
            float d1 = 1e9f, d2 = 1e9f;
            int near = 0;  // which plate this pixel is in
            for (int dj = -1; dj <= 1; dj++)
                for (int di = -1; di <= 1; di++) {
                    float qx, qy;
                    pt(ci + di, cj + dj, qx, qy);
                    const float d = std::hypot(wx - qx, wy - qy);
                    if (d < d1) d2 = d1, d1 = d, near = (((ci + di) % N) + N) % N * N + (((cj + dj) % N) + N) % N;
                    else if (d < d2) d2 = d;
                }
            if (d2 - d1 < 0.9f) im.set(x, y, RGBA(112, 72, 40, 118));
            else if ((hash2(ox * 16 + x, oy * 16 + y, 0x9e1u) & 127u) == 0u) im.set(x, y, RGBA(186, 176, 160, 200));
            else {  // each plate a little lighter or darker than the next
                const int tv = (int)(hash2(near, 5, 0x3b7u) & 15u) - 7;
                if (tv > 2) im.set(x, y, RGBA(255, 238, 196, tv * 4));
                else if (tv < -2) im.set(x, y, RGBA(96, 64, 32, -tv * 4));
            }
        }
    return im;
}

// a sand drift trailing downwind (west) of something that stands in the wind: a pale wedge that is thickest at the east edge of its tile and tapers to the west, with a lit top
// line and a thin shade under it. It is two tiles long: the tile beside the obstacle (kind 0: hEast 4.2 down to 2.4 at its west edge) and the one beyond (kind 1: 2.4 down to
// nothing by the middle of the tile); v (0..1) is a thinner version. Both are centred on the same line, so they join.
inline Img driftPiece(int kind, int v) {
    Img im(16, 16);
    const float k = v ? 0.75f : 1.f;
    const float hE = (kind == 0 ? 3.4f : 1.8f) * k, hW = (kind == 0 ? 1.8f : 0.f) * k;
    const float cy = 9.5f;
    for (int x = 0; x < 16; x++) {
        const float t = (15.f - x) / 15.f;  // 0 at the east edge, 1 at the west
        float h = hE + (hW - hE) * t;
        if (kind == 1 && x < 9) h *= std::max(0.f, (x - 2) / 7.f);  // the very end of the tail
        if (h < 0.6f) continue;
        for (int y = 0; y < 16; y++) {
            const float dy = y + 0.5f - cy;
            if (std::fabs(dy) > h) continue;
            if (kind == 1 && x < 9 && bayer(x, y) > (x * 2)) continue;  // dithered away at the tip
            if (dy < -h + 1.f) im.set(x, y, RGBA(252, 238, 196, 150));       // lit top line
            else if (dy > h - 1.f) im.set(x, y, RGBA(150, 108, 66, 85));     // shade below
            else im.set(x, y, RGBA(240, 222, 170, 95));                      // the body
        }
    }
    return im;
}

// ---------------------------------------------------------------- the mesas (tops, ramps, the fans below them, the floors of slot canyons)

// one chip of fallen rock: a 2 px cell, one of four sandstone tones, lit top-left and shaded bottom-right; e = how far into the talus the pixel lies (0..1+); 0 = no chip here
inline u32 chipPx(int px, int py, float e, float packed, uint32_t salt) {
    const uint32_t hc = hash2(px >> 1, py >> 1, 97u + salt);
    const float fill = std::max(0.f, std::min(1.f, (e - 0.22f) * 1.7f));
    if ((float)(hc & 255u) / 255.f < fill) {
        static const int T4[4][3] = {{176, 112, 66}, {210, 156, 100}, {152, 98, 60}, {196, 138, 84}};
        const int* tc = T4[(hc >> 8) & 3u];
        int sh = (px & 1) == 0 && (py & 1) == 0 ? 24 : ((px & 1) && (py & 1)) ? -30 : 0;
        if (e > packed) sh -= 22;
        auto cl = [](int v) { return std::max(0, std::min(255, v)); };
        return RGBA(cl(tc[0] + sh), cl(tc[1] + sh), cl(tc[2] + sh), 240);
    }
    if (((hc >> 12) & 15u) == 0u && ((px ^ py) & 1) == 0) return RGBA(232, 208, 164, 220);
    return 0u;
}
inline float whiteNoise(int x, int y, uint32_t salt) { return (hash2(x, y, salt) & 255u) / 127.5f - 1.f; }  // -1..1, a different value for every pixel

// one colour of patch, dithered by the interpolated corner levels (NW NE SW SE, 0..16): the same idea as tintPiece, for the rust, the bleached stone and the blown sand of a mesa top
inline Img patchPiece(const int (&lv)[4], u32 col) {
    Img im(16, 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float fx = (x + 0.5f) / 16.f, fy = (y + 0.5f) / 16.f;
            const float top = lv[0] + (lv[1] - lv[0]) * fx, bot = lv[2] + (lv[3] - lv[2]) * fx;
            if (top + (bot - top) * fy > (float)bayer(x, y)) im.set(x, y, col);
        }
    return im;
}

// the bedding of a mesa top: contour lines of the rock, a thin dark line with a lit pixel under it, wavering and broken here and there. They lie in world pixels, six apart, and repeat
// every 7 tiles across and 3 down (6 and 16 meet at 48), so a tile's piece depends on (tx mod 7, ty mod 3) and the lines run on over the tile borders.
inline Img beddingPiece(int ox, int oy) {
    Img im(16, 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float wx = (float)(ox * 16 + x), wy = (float)(oy * 16 + y);
            const float w = wy + 1.8f * std::sin(wx * (6.2832f * 2.f / 112.f) + 0.7f);
            const float q = w / 6.f, f = q - std::floor(q);
            const int line = (int)std::floor(q);
            if ((hash2((int)std::floor(wx / 23.f), line, 0x6b1u) & 3u) == 0u) continue;  // broken here and there
            if (f < 0.17f) im.set(x, y, RGBA(158, 94, 52, 92));
            else if (f < 0.34f && ((x + y) & 1) == 0) im.set(x, y, RGBA(255, 232, 184, 54));
        }
    return im;
}

// a joint cut across the rock: a dark line through the tile at a slanted angle, with a pale chip now and then on its lit side
inline Img jointPiece(int v) {
    Img im(16, 16);
    const uint32_t h = hash2(v, 11, 0x4a3u);
    const float a = 0.25f + (float)(h & 15) * 0.17f, dx = std::cos(a), dy = std::sin(a);
    const float cx = 4.f + (float)((h >> 4) & 7), cy = 4.f + (float)((h >> 8) & 7);
    for (int t = -14; t <= 14; t++) {
        const float px = cx + dx * t, py = cy + dy * t;
        im.set((int)std::floor(px), (int)std::floor(py), RGBA(110, 64, 38, 168));
        if (((t + 14) & 3) == 0) im.set((int)std::floor(px + dy * 1.4f), (int)std::floor(py - dx * 1.4f), RGBA(250, 226, 176, 110));
    }
    return im;
}

// a ramp: not a gap with a floor but a washed slope two tiles wide. half 0 = the west tile, 1 = the east one; row 0 = the tile under the rim it climbs to, 1 = the one below.
// Dark under the rim, a pale trodden strip down the middle, rills running down it, and talus (chips of fallen rock) banked against both walls
inline Img rampPiece(int half, int row, int v) {
    Img im(16, 16);
    const uint32_t salt = (uint32_t)v * 131u;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const int X = x + 16 * half, Y = row * 16 + y;  // in the ramp's own 32 x 32 pixels
            const float u = (float)Y / 32.f, side = (float)std::min(X, 32 - X);
            const int bay = bayer(x, y);
            u32 c = 0u;
            const float shade = (1.f - u) * (1.f - u) * 0.9f;
            if (shade * 70.f > (float)bay * 4.f) c = RGBA(120, 70, 40, 54);
            const float dxm = std::fabs((float)X - 16.f);
            if (dxm < 9.f + 3.f * whiteNoise(X >> 1, Y >> 1, 0x31u + salt) && (float)(hash2(X >> 1, Y >> 1, 13u + salt) & 255u) / 255.f < 0.55f + 0.3f * u) c = RGBA(244, 222, 172, 70);
            if ((hash2(X >> 1, 3, 17u + salt) & 7u) == 0u && (hash2(X >> 1, Y >> 3, 19u + salt) & 3u) != 0u) c = (X & 1) ? RGBA(255, 238, 190, 70) : RGBA(130, 80, 46, 90);
            const float depth = 6.f + 9.f * (0.5f + 0.25f * whiteNoise(X >> 1, Y >> 1, 0x45u + salt) + 0.25f * whiteNoise(X, Y, 0x46u + salt));
            const float e = 1.f - side / depth + 0.30f * whiteNoise(X, Y, 0x47u + salt) + 0.14f * whiteNoise(X >> 1, Y >> 1, 0x48u + salt);
            if (e > 0.30f)
                if (const u32 cc = chipPx(X, Y, e, 0.78f, salt)) c = cc;
            if (c) im.set(x, y, c);
        }
    return im;
}

// the fan of talus spread over the sand below a ramp: mask bit (k - 1) * 3 + (dx + 1) says the tile k rows up and dx columns over is the bottom row of a ramp
inline Img fanPiece(int mask, int v) {
    Img im(16, 16);
    const uint32_t salt = (uint32_t)v * 151u + 7u;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            float dmin = 1e9f;
            for (int k = 1; k <= 2; k++)
                for (int dx = -1; dx <= 1; dx++) {
                    if (!(mask >> ((k - 1) * 3 + (dx + 1)) & 1)) continue;
                    const float ddx = std::max(0.f, std::fabs((float)x - (dx * 16.f + 8.f)) - 8.f), ddy = std::max(0.f, (float)y - (float)((1 - k) * 16));
                    dmin = std::min(dmin, std::hypot(ddx, ddy));
                }
            if (dmin >= 30.f) continue;
            const float depth = 10.f + 14.f * (0.5f + 0.25f * whiteNoise(x >> 2, y >> 2, 0x55u + salt) + 0.25f * whiteNoise(x >> 1, y >> 1, 0x56u + salt));
            const float e = 1.f - dmin / depth + 0.30f * whiteNoise(x, y, 0x57u + salt) + 0.14f * whiteNoise(x >> 1, y >> 1, 0x58u + salt);
            if (e > 0.34f) im.set(x, y, chipPx(x, y, e, 0.80f, salt));
        }
    return im;
}

// the floor of a slot canyon (a gap cut through a mesa): in the shade of both walls, darkest against them, with fallen chips at their feet. sdl and sdr = how many tiles away the
// west and the east wall are (1 = the wall is the next tile). The sun is in the north-west: the west wall throws its shade a long way across, the east wall only a little.
inline Img canyonPiece(int sdl, int sdr, int v) {
    Img im(16, 16);
    const uint32_t salt = (uint32_t)v * 171u + 3u;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float dL = (float)(x + (sdl - 1) * 16), dR = (float)(sdr * 16 - x), dist = std::min(dL, dR);
            const int bay = bayer(x, y);
            const float k = std::max(std::max(0.f, std::min(1.f, 1.f - dL / 24.f)), std::max(0.f, std::min(1.f, 1.f - dR / 9.f)));
            u32 c = 0u;
            if (bay < 9) c = RGBA(110, 64, 38, 58);
            if (k * k * 17.f > (float)bay) c = RGBA(62, 32, 22, 150);
            if (dist < 1.5f) c = RGBA(46, 24, 16, 200);  // the dark crease where wall meets floor
            const float e = 1.f - dist / 10.f + 0.30f * whiteNoise(x + sdl * 16, y, 0x65u + salt) + 0.14f * whiteNoise((x + sdl * 16) >> 1, y >> 1, 0x66u + salt);
            if (e > 0.34f)
                if (const u32 cc = chipPx(x + sdl * 16, y, e, 0.80f, salt)) c = cc;
            if (c) im.set(x, y, c);
        }
    return im;
}

// wind ripples: variant v (0..5), one to four short straight strokes laid along the crest direction `ang` (radians), four pixels apart across it, like hatching: a light
// line with a dark one beside it on the lee side
inline Img ripples(int v, float ang) {
    Img im(16, 16);
    const float dx = std::sin(ang), dy = std::cos(ang), nx = std::cos(ang), ny = -std::sin(ang);
    static const float OFF[4] = {-6.f, -2.f, 2.f, 6.f};
    const uint32_t h0 = hash2(v, 3, 0x7d11u);
    for (int k = 0; k < 4; k++) {
        if (!((h0 >> k) & 1) && k != v % 4) continue;
        const uint32_t h = hash2(v * 11 + k, k, 0x51u);
        const float o = OFF[k] + (float)(int)(h & 3) * 0.5f - 0.5f, s = (float)(int)((h >> 2) % 7) - 3.f;
        const int L = 4 + (int)((h >> 5) % 4);
        for (int t = -L / 2; t <= L / 2; t++) {
            const float px = 8.f + nx * o + dx * (s + t), py = 8.f + ny * o + dy * (s + t);
            im.set((int)std::floor(px), (int)std::floor(py), RGBA(250, 232, 178, 150));
            im.set((int)std::floor(px - nx * 1.3f), (int)std::floor(py - ny * 1.3f), RGBA(150, 104, 66, 130));
        }
    }
    return im;
}

}  // namespace deserttile
