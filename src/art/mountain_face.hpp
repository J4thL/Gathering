// mountain_face.hpp - the rock face of the mountains' cliffs (T_CLIFF on B_MOUNTAIN), drawn once per tile and finished by bakeCliff (tile_edges.hpp),
// the way the snowfield's plateaus and the desert's mesas are. It replaces the old plain block (A.B.cliff: the same three strata tiles over and over).
// Everything is laid out in WORLD pixels, so a wall reads as one piece of rock instead of a row of tiles:
//   - strata: layers 6 px tall whose height wanders with x (two sine waves), each with its own tone, a lit upper edge and a dark lower edge,
//   - joints: every layer is cut into slabs 8-15 px wide, the joints shaded and not lined up from one layer to the next,
//   - flecks of light and dark rock,
//   - cap: the tile whose north side looks onto open ground carries the lit top of the wall, a ragged band 3-7 px deep ending in a shadow line (snow white
//     and pale blue where snow lies close by: snowy).
// What bakeCliff cuts away (rounded corners, ragged ends, the foot) is transparent: the ground is drawn under the tile first.
#pragma once
#include <algorithm>
#include <cmath>
#include "art/tile_edges.hpp"

// the mountain's rock colours: the cliff block's own greys (mkCliff), the lit and shaded edges the old draw code used, and a dark slate outline
constexpr CliffPal CLIFF_ROCK = {HEX(0x2c2d3a), HEX(0x9b9eb2), HEX(0x3f4150), HEX(0x9b9eb2), HEX(0x3f4150), true, HEX(0x2c2d3a)};
// the same rock with snow on top (the walls near the snow line): the lit and shaded edge of the snow cap are white and pale blue, as on the snow plateaus
constexpr CliffPal CLIFF_ROCK_SNOW = {HEX(0x2c2d3a), HEX(0x9b9eb2), HEX(0x3f4150), HEX(0xffffff), HEX(0xb9cde2), true, HEX(0x2c2d3a)};

inline Img mountainFaceBase(int tx, int ty, uint32_t seed, bool cap, bool snowy = false, int depth = 0) {  // depth: how many tiles of rock lie between this one and open ground (0 at an edge, 3 and more deep inside a massif)
    static const u32 TONE[3] = {HEX(0x5a5c6e), HEX(0x626478), HEX(0x54566a)};
    const u32 LT = HEX(0x7b7e92), SH = HEX(0x3f4150), BAND_LT = HEX(0x6e7086), BAND_DK = HEX(0x484a5a), JOINT = HEX(0x4c4e5f);
    const float ph = (float)(seed & 1023u) * 0.0061f;
    Img im(16, 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const int X = tx * 16 + x, Y = ty * 16 + y;
            const float wob = 2.6f * sinf(X * 0.09f + ph) + 1.4f * sinf(X * 0.31f + 1.7f + ph);
            const int row = (int)floorf((Y + wob) / 6.f);
            const float within = (Y + wob) - row * 6.f;
            const uint32_t bh = hash2(row, (int)(seed & 0xffffu), 6301u);
            u32 c = TONE[bh % 3u];
            if (within < 1.f) c = BAND_LT;
            else if (within >= 5.f) c = BAND_DK;
            const int slabW = 8 + (int)((bh >> 8) % 8u), off = (int)((bh >> 16) % (uint32_t)slabW);
            if (within > 0.5f && (((X + off) % slabW) + slabW) % slabW == 0) c = JOINT;
            const uint32_t fh = hash2(X, Y, 6311u);
            if ((fh & 63u) == 0) c = LT;
            else if (((fh >> 6) & 63u) == 0) c = SH;
            // a slow drift of tone over the whole wall (a few steps lighter or darker), so a big massif is not one repeating pattern
            // deep inside a massif the rock is the top of the mountain, not its face: lighter, with broad lit and shaded patches (two sine fields across the world pixels), so a big
            // massif reads as a range with a relief and not as one flat fill
            const float dp = depth >= 3 ? 1.f : depth == 2 ? 0.6f : depth == 1 ? 0.25f : 0.f;
            const int dr = (int)lroundf(6.f * sinf(X * 0.024f + ph * 3.f) * sinf(Y * 0.019f + 1.3f) + dp * (11.f + 9.f * sinf(X * 0.071f + ph) * sinf(Y * 0.083f + 0.6f) + 5.f * sinf(X * 0.19f + Y * 0.13f + ph * 2.f)));
            const auto sh = [&](u32 col) {
                const int r = std::max(0, std::min(255, (int)(col >> 16 & 255) + dr)), g = std::max(0, std::min(255, (int)(col >> 8 & 255) + dr)), b = std::max(0, std::min(255, (int)(col & 255) + dr));
                return (col & 0xff000000u) | (u32)r << 16 | (u32)g << 8 | (u32)b;
            };
            if (snowy && y < 9 && !cap && (hash2(X, Y, 6323u) & 31u) == 0) c = HEX(0xeef4fa);  // a dusting of snow on the upper part of a wall near the snow line
            if (snowy && depth >= 3 && (hash2(X, Y, 6329u) & 7u) < 3u) c = HEX(0xe6eef6);       // and the tops of the massifs up there are white in patches
            im.set(x, y, sh(c));
        }
    if (cap)
        for (int x = 0; x < 16; x++) {
            const float X = (float)(tx * 16 + x);
            int d = 5 + (int)lroundf(1.5f * sinf(X * 0.8f + 0.7f + ph) + 1.0f * sinf(X * 2.1f + 2.3f));
            d = std::max(3, std::min(7, d));
            for (int y = 0; y < d; y++) {
                const uint32_t fh = hash2(tx * 16 + x, ty * 16 + y, 6319u);
                if (snowy) im.set(x, y, y < 2 ? HEX(0xffffff) : HEX(0xeef4fa));  // snow on the top of the wall
                else im.set(x, y, y < 2 ? HEX(0xa4a7ba) : (fh & 7u) == 0 ? HEX(0x9b9eb2) : HEX(0x8d90a4));
            }
            im.set(x, d, snowy ? HEX(0xb9cde2) : SH);
            if (snowy && d + 1 < 16) im.set(x, d + 1, HEX(0x3c4660));
        }
    return im;
}
