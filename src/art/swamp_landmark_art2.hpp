// swamp_landmark_art2.hpp - the swamp's two shore landmarks, painted in code (a fixed hash and no other random numbers, so every run gives the same pictures).
//
// All three are cell shaded: a few flat tones per material, hard light and shadow edges, no per-pixel noise and no dither (variation is per block, per plank or
// per patch), moss as solid caps, and a despeckle pass before the outline.
//
// DROWNED CHAPEL: a roofless stone chapel that the lagoon has taken half of. Coursed blocks lit from the upper left, a broken gable with a rose window and a
// leaning cross, a pointed door with water standing in it, two lancet windows, a bell tower with its bell still hanging in the belfry, a collapsed wall to the
// left. The foot of every wall is stained green to a wavy waterline, moss grows on the ledges, ivy hangs from the broken edges, and the ground end is a skirt of
// rubble, mud and reeds, so no wall ends in a straight line.
//
// TRAPPER'S SHED: a lean-to of bark and planks on posts, open to the front, with a work bench, pelts and fish drying on a rack, barrels and a crate, two stick
// cage traps and a lantern. The same ground skirt.
//
// PUNT: a flat-bottomed boat moored beside the pier, with a pole, a coil of rope, a net, a bailing scoop and rings of ripples round it (the ripples are
// part-transparent, so the water shows through).
#pragma once
#include "art/swamp_landmark_art.hpp"

constexpr int CHAPEL_W = 150, CHAPEL_H = 122, CHAPEL_AX = 70, CHAPEL_AY = 98;
constexpr int SHED_W = 124, SHED_H = 100, SHED_AX = 62, SHED_AY = 80;
constexpr int PUNT_W = 84, PUNT_H = 44, PUNT_AX = 42, PUNT_AY = 30;

namespace swlm {

static const u32 STONE[6] = {HEX(0x20262a), HEX(0x353e42), HEX(0x4f5b5d), HEX(0x6f7c7a), HEX(0x93a09a), HEX(0xb9c4bb)};
static const u32 IVY[4] = {HEX(0x2b4122), HEX(0x3d5a2a), HEX(0x58783a), HEX(0x7f9a4a)};
static const u32 WOODC[6] = {HEX(0x1d150e), HEX(0x2f2216), HEX(0x4b3720), HEX(0x6a5030), HEX(0x8a6c42), HEX(0xa98a58)};

// coursed stone: rows 5 px high, blocks 7-11 px wide with the joints staggered row by row, lit from the upper left. shade: 0 = as lit by the sky, <0 = darker
inline u32 stonePx(int x, int y, int x0, int y0, float lit, unsigned seed) {
    const int row = (y - y0) / 5, ry = (y - y0) % 5;
    const int off = (int)(hf(row, 3, seed) * 9.f);
    const int bw = 8 + (int)(hf(row, 4, seed) * 3.f);
    const int bx = x - x0 + off + 64;
    const int col = bx / bw, cx = bx % bw;
    const float v = (hf(col, row, seed + 5u) - 0.5f) * 0.34f;
    float l = lit + v;
    if (ry == 0 && cx > 0) l += 0.16f;  // the lit top edge of a block
    if (ry == 4) l -= 0.12f;
    if (cx == bw - 1) l -= 0.1f;
    int k = l < 0.12f ? 1 : l < 0.3f ? 2 : l < 0.52f ? 3 : l < 0.76f ? 4 : 5;
    if (ry == 4 || cx == 0) k = 1;  // the mortar joints, one flat dark tone
    return STONE[k];
}

// a small cut block lying about: lit top, plain front, shaded right side
inline void block(Img& im, int x, int y, int w, int h, unsigned seed) {
    (void)seed;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) im.set(x + i, y + j, j < 2 ? STONE[4] : (i >= w - 2 ? STONE[1] : (j == h - 1 ? STONE[2] : STONE[3])));
    if (w > 5) for (int i = 0; i < 3; i++) im.set(x + i + (w > 7 ? 1 : 0), y, IVY[1]);  // a cap of moss, three wide
}

// ivy / vine hanging from (x, y): a thin strand with leaves
inline void vine(Img& im, int x, int y, int len, unsigned seed) {
    for (int k = 0; k < len; k++) {
        const int px = x + (int)lroundf(sinf(k * 0.45f + hf(x, y, seed) * 6.f) * 1.4f);
        im.set(px, y + k, IVY[1]);
        if (k % 5 == 2) {  // a leaf: a 2 x 2 block hanging off the strand to alternate sides
            const int lx = (k / 5) & 1 ? px + 1 : px - 2;
            for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) im.set(lx + i, y + k + j, IVY[2]);
        }
    }
}

struct Vine { int x, y, len; unsigned seed; };
struct ChapelDyn { std::vector<Clump> reeds; std::vector<Vine> vines; };

}  // namespace swlm

// d: leave the moving parts (the reeds behind the ruin, the ivy, the bell) out and record them instead; mkChapelFrame paints them
inline Img mkDrownedChapel(swlm::ChapelDyn* d = nullptr) {
    using namespace swlm;
    Img im(CHAPEL_W, CHAPEL_H);
    const unsigned seed = 0xC4A9Eu;
    const int base = 98;  // the ground line (the picture's anchor)

    // reed clumps behind the left ruin and the tower (drawn first)
    static const u32 REED[4] = {HEX(0x2f2a18), HEX(0x4a4128), HEX(0x6a5d36), HEX(0x8a7a48)};
    for (int c = 0; c < 5; c++) {
        const float rx = 14.f + c * 7.f + (c > 2 ? 100.f : 0.f), ry = base - 2.f;
        if (d) { d->reeds.push_back({rx, ry, seed + 700u + (unsigned)c * 19u, 5, 12.f, 11.f, 1.5f}); continue; }
        for (int b = 0; b < 5; b++) {
            const float bx = rx + (b - 2.f) * 1.5f, h = 12.f + hf(c, b + 5, seed) * 11.f, lean = (hf(c, b + 20, seed) - 0.5f) * 5.f;
            for (int y = 0; y < (int)h; y++) {
                const float f = (float)y / h;
                im.set((int)(bx + lean * f * f), (int)(ry - y), REED[f < 0.25f ? 1 : (b & 1 ? 3 : 2)]);
            }
        }
    }

    // ---- the nave's front wall, with the gable: x 40..100, from the ground to a broken top
    auto wallTop = [&](int x) -> int {  // y of the wall's top edge at x (gable: apex at x 69, y 30; the right side has fallen)
        const float gable = 30.f + std::fabs(x - 69.f) * 0.95f;
        float t = gable;
        if (x > 79) t = std::max(gable, 50.f + hf(x >> 1, 1, seed) * 7.f + (x > 92 ? 3.f : 0.f));  // the right slope has fallen in
        if (x < 46) t = std::max(gable, 44.f + hf(x >> 1, 2, seed) * 5.f);                           // so has the left corner, a little
        return (int)t;
    };
    for (int x = 40; x < 101; x++)
        for (int y = wallTop(x); y < base; y++) im.set(x, y, stonePx(x, y, 40, 30, 0.58f - 0.22f * (x - 40) / 60.f, seed + 1u));
    // the coping along the gable's left slope: a course of lighter stones
    for (int x = 46; x <= 69; x++) {
        const int y = wallTop(x);
        for (int k = 0; k < 2; k++) im.set(x, y + k, STONE[4 + (((x >> 2) + k) & 1)]);
    }
    // the rose window: a ring of stone round a dark disc, the tracery half gone
    {
        const float wx = 69.f, wy = 47.f;
        for (int y = 38; y <= 56; y++)
            for (int x = 60; x <= 78; x++) {
                const float d = hypotf(x + 0.5f - wx, y + 0.5f - wy);
                if (d > 8.2f) continue;
                if (d > 6.4f) { im.set(x, y, STONE[d > 7.4f ? 1 : 4]); continue; }
                im.set(x, y, y < wy ? HEX(0x101a1c) : HEX(0x1b2b30));
                const float a = atan2f(y + 0.5f - wy, x + 0.5f - wx);
                if ((std::fabs(sinf(a * 3.f)) < 0.12f && d > 1.8f && hf((int)(a * 5.f), 7, seed) < 0.8f) || d < 1.9f) im.set(x, y, STONE[3 + ((x + y) & 1)]);  // spokes and hub (a spoke or two missing)
            }
    }
    // the cross on the apex, leaning a little to the right
    for (int k = 0; k < 11; k++) {
        const int px = 69 + (int)(k * 0.18f), py = 29 - k;
        im.set(px, py, STONE[4]); im.set(px + 1, py, STONE[2]);
    }
    for (int k = -3; k <= 3; k++) { im.set(70 + k + 1, 23 + (k > 0 ? 0 : 0), STONE[k < 0 ? 4 : 3]); im.set(70 + k + 1, 24, STONE[2]); }

    // the pointed door in the middle: a dark opening with flood water standing in it, the arch a ring of lighter stones
    auto inDoor = [&](int x, int y, int grow) {
        const int hw = 8 + grow;
        if (y >= 80) return x >= 70 - hw && x <= 70 + hw - 1;
        const float f = (80.f - y) / (12.f + grow);
        if (f >= 1.f) return false;
        const float w = (float)hw * (1.f - powf(f, 1.7f));
        return std::fabs(x + 0.5f - 70.f) < w;
    };
    for (int y = 64; y < base; y++)
        for (int x = 58; x < 83; x++) {
            if (inDoor(x, y, 0)) {
                u32 c = y < 78 ? HEX(0x0b1210) : y < 90 ? HEX(0x101a16) : HEX(0x13201c);
                if (y >= 92) {  // the water: flat dark teal in two bands, a lighter edge row, and short pale streaks of sky
                    c = y < 96 ? HEX(0x24403c) : HEX(0x1b302d);
                    if (y == 92) c = HEX(0x35655e);
                    if (y == 94 && ((x >> 2) % 3) == 0) c = HEX(0x6fa89a);
                }
                im.set(x, y, c);
            } else if (inDoor(x, y, 3)) {
                const bool voussoir = ((x * 3 + y) % 7) == 0 || ((x + y * 3) % 11) == 0;
                im.set(x, y, voussoir ? STONE[1] : (x < 70 ? STONE[5 - (y > 82 ? 1 : 0)] : STONE[4 - (y > 82 ? 1 : 0)]));
            }
        }
    for (int x = 59; x < 82; x++) { im.set(x, 96, STONE[3]); im.set(x, 97, STONE[1]); }  // the sill, under water

    // two lancet windows in the wall, one with a mullion left
    for (int w = 0; w < 2; w++) {
        const int wx = w == 0 ? 49 : 91;
        if (w == 1 && true) { /* the right one sits in the broken part: only its lower half survives */ }
        for (int y = 64; y < 86; y++)
            for (int x = wx - 5; x <= wx + 5; x++) {
                const float f = (70.f - y) / 6.f;
                const float hw = y >= 70 ? 3.f : (f >= 1.f ? 0.f : 3.f * (1.f - powf(f, 1.6f)));
                const float d = std::fabs(x + 0.5f - wx);
                if (w == 1 && y < 70 + (hf(x, 9, seed) > 0.5f ? 4 : 8)) continue;  // (the wall above has gone)
                if (d < hw) im.set(x, y, y < 76 ? HEX(0x15222a) : HEX(0x2b4a5a));
                else if (d < hw + 1.6f && hw > 0.f) im.set(x, y, x < wx ? STONE[5] : STONE[3]);
            }
        if (w == 0) for (int y = 70; y < 85; y++) im.set(wx, y, STONE[3]);  // the mullion
    }

    // ---- the bell tower: x 100..124, taller, broken at the top, with the belfry opening and its bell; its right side in shade
    auto towerTop = [&](int x) -> int { return 26 + (int)(hf(x >> 1, 5, seed) * 6.f) + (x > 114 ? (x - 114) : 0) + (x < 104 ? 3 : 0); };
    for (int x = 100; x < 125; x++)
        for (int y = towerTop(x); y < base; y++) {
            u32 c = stonePx(x, y, 100, 26, 0.5f - 0.2f * (x - 100) / 24.f, seed + 31u);
            if (x < 104 && ((y - 26) / 5) % 2 == 0) c = STONE[hf((x - 100) / 5, (y - 26) / 5, seed + 32u) < 0.5f ? 5 : 4];   // the quoins, long and short, at the corner
            im.set(x, y, c);
        }
    for (int x = 125; x < 133; x++)  // the side face, seen at a slant, in shade
        for (int y = towerTop(125) + 2 + (x - 125); y < base - (x - 125) / 3; y++) im.set(x, y, stonePx(x, y, 125, 28, 0.18f, seed + 33u));
    for (int x = 100; x < 125; x++) { im.set(x, towerTop(x), STONE[4]); }  // the broken top's lit edge
    // the belfry opening: a round-topped slot, dark, with the bell hanging in it
    for (int y = 36; y < 58; y++)
        for (int x = 106; x < 119; x++) {
            const float cx = 112.5f;
            if (y < 42 && hypotf(x + 0.5f - cx, y + 0.5f - 42.f) > 6.f) continue;
            if (std::fabs(x + 0.5f - cx) > 6.f) continue;
            const bool rim = std::fabs(x + 0.5f - cx) > 5.f || y < 37 + (std::fabs(x + 0.5f - cx) > 3.f ? 2 : 0);
            im.set(x, y, rim ? (x < 112 ? STONE[5] : STONE[3]) : HEX(0x0d1517));
        }
    for (int x = 107; x < 119; x++) im.set(x, 38, HEX(0x4b3720)), im.set(x, 39, HEX(0x6a5030));  // the beam it hangs from
    for (int y = 40; y < (d ? 40 : 55); y++)  // the bell: bronze gone green, lit from the left
        for (int x = 105; x < 121; x++) {
            const float f = (y - 40.f) / 14.f;
            const float hw = 2.4f + 5.2f * f * f + 1.4f * f;
            const float d = (x + 0.5f - 112.5f) / hw;
            if (std::fabs(d) > 1.f) continue;
            const float l = 0.7f - 0.55f * d - 0.1f * f;
            im.set(x, y, l < 0.25f ? HEX(0x15281f) : l < 0.5f ? HEX(0x27483a) : l < 0.8f ? HEX(0x3f735a) : HEX(0x6aa583));
        }
    if (!d) {
        for (int x = 108; x < 118; x++) im.set(x, 54, HEX(0x16241e));  // the mouth
        im.set(112, 56, HEX(0x6a5030)); im.set(112, 57, HEX(0x4b3720)); im.set(111, 57, HEX(0x6a5030));  // the clapper
    }
    // arrow slit lower in the tower
    for (int y = 68; y < 80; y++) im.set(111, y, HEX(0x0d1517)), im.set(112, y, y < 70 ? STONE[1] : HEX(0x0d1517));

    // ---- the collapsed left wall: the side wall of the nave receding to the left, its top ever lower, then a heap of fallen stone
    for (int x = 20; x < 40; x++) {
        const int top = 62 + (int)((40 - x) * 1.1f) + (int)(hf(x, 6, seed) * 5.f);
        for (int y = top; y < base - (40 - x) / 6; y++) im.set(x, y, stonePx(x, y, 20, 60, 0.3f - 0.1f * (40 - x) / 20.f, seed + 51u));
        im.set(x, top, STONE[4]);
    }
    for (int y = 70; y < 84; y++) {  // a lancet, foreshortened to three pixels
        im.set(30, y, y < 72 ? STONE[1] : HEX(0x15222a)); im.set(31, y, HEX(0x15222a)); im.set(32, y, y < 72 ? STONE[1] : HEX(0x15222a));
    }
    // buttresses against the front wall's corners: stepped slabs
    for (int i = 0; i < 3; i++)
        for (int y = 60 + i * 12; y < base; y++)
            for (int x = 34 + (2 - i) * 0; x < 40 + (i == 2 ? 0 : 0); x++) if (y >= 66 + i * 8 && (x - 34) < 6 - i) im.set(x, y, stonePx(x, y, 34, 66, 0.52f - 0.1f * i, seed + 61u));

    // ---- the waterline: every wall's foot is stained green to a wavy line, a flat mossy-green stain just above it and a darker, slimier green under it (each stone tone
    // maps to its own green tone: the same cells, recoloured, so the blocks still read)
    {
        static const u32 ABOVE[6] = {HEX(0x1b2a22), HEX(0x2a4130), HEX(0x3d5e40), HEX(0x56794a), HEX(0x7a9c5c), HEX(0x9ab870)};
        static const u32 UNDER[6] = {HEX(0x0c1813), HEX(0x15281e), HEX(0x20382a), HEX(0x2f4d38), HEX(0x40654a), HEX(0x58805c)};
        auto toneOf = [&](u32 c) { for (int i = 0; i < 6; i++) if (c == STONE[i]) return i; return -1; };
        for (int x = 20; x < 133; x++) {
            const int line = 88 + (int)lroundf(2.f * sinf(x * 0.33f));
            for (int y = 84; y < base; y++) {
                const int t = toneOf(im.get(x, y));
                if (t < 0) continue;
                if (y >= line) im.set(x, y, UNDER[std::max(0, t - (y > base - 5 ? 1 : 0))]);
                else if (y >= line - 3) im.set(x, y, ABOVE[t]);
            }
            if (cA(im.get(x, line)) && ((x >> 2) & 1) == 0) im.set(x, line, HEX(0x7f9a58));  // the scum line on the water: dashes four wide
        }
    }

    // ---- moss on the ledges: solid caps on every top edge, a lit row, the body, a shaded row; its depth wanders from 1 to 3 pixels
    for (int x = 20; x < 133; x++)
        for (int y = 24; y < 90; y++) {
            if (!cA(im.get(x, y)) || cA(im.get(x, y - 1)) != 0) continue;  // a top edge
            const int depth = (int)(vn(x * 0.3f, y * 0.05f, seed + 81u) * 3.4f);
            for (int k = 0; k < depth; k++)
                if (cA(im.get(x, y + k))) im.set(x, y + k, k == 0 ? IVY[2] : (k == depth - 1 && depth > 2 ? IVY[0] : IVY[1]));
        }
    // ivy: strands from the broken edges
    for (int i = 0; i < 16; i++) {
        const int x = 22 + (int)(hf(i, 1, seed + 91u) * 108.f);
        int y = -1;
        for (int yy = 24; yy < 80; yy++) if (cA(im.get(x, yy))) { y = yy; break; }
        if (y >= 0) {
            if (d) d->vines.push_back({x, y + 1, 7 + (int)(hf(i, 2, seed + 92u) * 15.f), seed + 93u + (unsigned)i});
            else vine(im, x, y + 1, 7 + (int)(hf(i, 2, seed + 92u) * 15.f), seed + 93u + i);
        }
    }
    // a big patch of ivy over the tower's quoins: solid blobs, a lit edge on their upper side
    for (int y = 40; y < 90; y++)
        for (int x = 100; x < 108; x++)
            if (cA(im.get(x, y)) && vn(x * 0.45f, y * 0.28f, seed + 94u) > 0.62f + 0.04f * (x - 100) + (y < 60 ? 0.12f : 0.f)) im.set(x, y, IVY[1]);
    for (int y = 41; y < 90; y++)
        for (int x = 100; x < 108; x++)
            if (im.get(x, y) == IVY[1] && im.get(x, y - 1) != IVY[1] && im.get(x, y - 1) != IVY[2]) im.set(x, y, IVY[2]);

    // ---- fallen stone at the feet: a heap at the left, blocks by the door's sill, a tilted slab
    struct B { int x, y, w, h; };
    const B Bs[] = {{14, 92, 8, 5}, {22, 94, 7, 4}, {28, 91, 6, 5}, {18, 88, 6, 4}, {36, 96, 9, 5}, {46, 99, 7, 4}, {86, 98, 8, 5}, {94, 100, 6, 4}, {126, 97, 7, 5}, {104, 101, 8, 4}, {52, 102, 5, 3}};
    for (int i = 0; i < (int)(sizeof(Bs) / sizeof(Bs[0])); i++) block(im, Bs[i].x, Bs[i].y, Bs[i].w, Bs[i].h, seed + 101u + i);
    for (int k = 0; k < 14; k++)  // the tilted slab (a fallen gravestone)
        for (int j = 0; j < 4; j++) im.set(120 + k, 100 + j - (k * 4) / 14, j == 0 ? STONE[5] : j == 3 ? STONE[1] : STONE[3]);

    despeckle(im);
    outline(im, OUTL);
    // the ground: stone chips (2 x 2: a lit row over a shaded one) laid in the empty pixels first, then the skirt of mud and moss round them, so the walls fade into
    // the ground and not into a line
    for (int y = 92; y < 116; y += 2)
        for (int x = 8; x < 144; x += 2) {
            const float nx = (x - 76.f) / 70.f, ny = (y - 103.f) / 14.f;
            if (nx * nx + ny * ny > 0.8f || hf(x >> 1, y >> 1, seed + 401u) > 0.045f) continue;
            if (cA(im.get(x, y)) || cA(im.get(x + 1, y)) || cA(im.get(x, y + 1)) || cA(im.get(x + 1, y + 1))) continue;
            im.set(x, y, STONE[3]); im.set(x + 1, y, STONE[3]); im.set(x, y + 1, STONE[2]); im.set(x + 1, y + 1, STONE[2]);
        }
    skirt(im, 76.f, 100.f, 70.f, 17.f, seed + 200u, 0.95f, true);
    skirt(im, 76.f, 107.f, 56.f, 8.f, seed + 300u, 0.8f, true);
    return im;
}

// d: leave the pelts, the fish and the lantern out (mkShedFrame hangs them, swaying)
inline Img mkTrapperShed(bool d = false) {
    using namespace swlm;
    Img im(SHED_W, SHED_H);
    const unsigned seed = 0x7A9E5u;
    const int base = 80;

    // the rack at the left (behind the shed's corner): two forked posts, a pole across, pelts and a string of fish hanging from it
    for (int p = 0; p < 2; p++) {
        const int px = 2 + p * 20;
        for (int y = 30; y < base - 2; y++) { im.set(px, y, WOODC[2 + (y & 1 ? 0 : 1)]); im.set(px + 1, y, WOODC[3]); im.set(px + 2, y, WOODC[1]); }
        im.set(px - 1, 30, WOODC[3]); im.set(px - 1, 31, WOODC[2]); im.set(px + 3, 30, WOODC[2]); im.set(px + 3, 31, WOODC[1]);  // the fork
    }
    for (int x = 0; x < 28; x++) { im.set(x, 31, WOODC[4]); im.set(x, 32, WOODC[3]); im.set(x, 33, WOODC[1]); }
    struct Pelt { int x, len, w; u32 c0, c1; };
    const Pelt P[] = {{7, 24, 7, HEX(0x5b4128), HEX(0x7a5a38)}, {14, 18, 6, HEX(0x3f3a2a), HEX(0x5a5340)}, {21, 30, 7, HEX(0x4a5a3a), HEX(0x6a7c50)}};
    for (int i = 0; i < 3 && !d; i++) {  // pelts: a stretched hide (the third, the long green-grey one, is a gator's), a ragged edge, lit on the left
        for (int y = 0; y < P[i].len; y++) {
            const float f = (float)y / P[i].len;
            const float hw = P[i].w * 0.5f * (f < 0.2f ? 0.6f + 2.f * f : f > 0.8f ? 1.f - (f - 0.8f) * 3.f : 1.f);
            for (int x = -(int)hw - 1; x <= (int)hw; x++) {
                if (std::fabs(x + 0.5f) > hw) continue;
                const float l = 0.6f - 0.18f * x;
                u32 c = l < 0.4f ? P[i].c0 : P[i].c1;
                if (i == 2 && (y % 5 == 2) && l > 0.35f) c = HEX(0x2a3322);  // scutes
                im.set(P[i].x + x, 34 + y, c);
            }
        }
        for (int k = 0; k < 4; k++) im.set(P[i].x + (k & 1 ? -1 : 1) * (k / 2), 33, HEX(0x1d150e));  // tied on
    }
    for (int f = 0; f < 3 && !d; f++) {  // a string of dried fish hung from the pole's right end: a thin line and three slim silver bodies
        const int fx = 25 + f * 0, fy = 34 + f * 7;
        im.set(fx, fy - 2, WOODC[1]); im.set(fx, fy - 1, WOODC[1]);
        for (int j = 0; j < 6; j++) for (int i = -1; i <= 1; i++) if (!(std::abs(i) == 1 && (j == 0 || j == 5))) im.set(fx + i - (f & 1), fy + j, i < 0 ? HEX(0xc2c8bb) : (j < 3 ? HEX(0x8d968a) : HEX(0x6f7a6e)));
        im.set(fx - (f & 1), fy + 6, HEX(0x6f7a6e));
    }
    // the shed: back wall of upright planks (in shade), two posts, the pitched roof of overlapping bark with moss, eaves shadow under it
    for (int x = 34; x < 92; x++)
        for (int y = 44; y < base - 2; y++) {
            const int pl = (x - 34) / 5;
            float l = 0.22f + (hf(pl, 1, seed + 21u) - 0.5f) * 0.3f;
            if ((x - 34) % 5 == 4) l = 0.05f;  // the gap between planks
            if (y > 72) l -= 0.08f;
            im.set(x, y, WOODC[l < 0.1f ? 0 : l < 0.22f ? 1 : l < 0.34f ? 2 : 3]);
        }
    for (int y = 44; y < 52; y++) for (int x = 34; x < 92; x++) im.set(x, y, mixc(im.get(x, y), HEX(0x0a0806), 0.55f - 0.05f * (y - 44)));  // the roof's shadow on the wall
    for (int p = 0; p < 2; p++) {
        const int px = p == 0 ? 30 : 90;
        for (int y = 34; y < base + 1; y++)
            for (int x = px; x < px + 5; x++) {
                const float l = (x - px) < 2 ? 0.78f : (x - px) < 4 ? 0.5f : 0.22f;
                im.set(x, y, WOODC[std::min(5, (int)(l * 6.f))]);
            }
    }
    for (int k = 0; k < 14; k++) { im.set(34 + k, 66 + k / 2 * 1, WOODC[3]); im.set(35 + k, 66 + k / 2, WOODC[2]); }  // a brace from the left post
    // the roof: three rows of shingle courses, a trapezoid wider at the eaves
    for (int y = 16; y < 42; y++) {
        const float f = (y - 16.f) / 26.f;
        const int x0 = (int)(34.f - 10.f * f), x1 = (int)(88.f + 12.f * f);
        for (int x = x0; x <= x1; x++) {
            const int row = (y - 16) / 4, ry = (y - 16) % 4;
            const int sh = (x + (row & 1) * 3) / 6, sx = (x + (row & 1) * 3) % 6;
            float l = 0.5f + (hf(sh, row, seed + 41u) - 0.5f) * 0.5f - 0.3f * f * 0.5f + (x < 56 ? 0.08f : -0.04f);
            if (ry == 0) l += 0.16f;
            if (ry == 3) l -= 0.22f;
            if (sx == 5) l -= 0.12f;
            int k = l < 0.22f ? 1 : l < 0.36f ? 2 : l < 0.56f ? 3 : l < 0.76f ? 4 : 5;
            if (y > 38) k = std::max(1, k - 1);  // the lip's under-edge
            im.set(x, y, WOODC[k]);
        }
    }
    for (int x = 20; x < 104; x++)  // the eaves' ragged lower edge, with a few shingles missing
        for (int y = 38; y < 43; y++) {
            const float f = (y - 16.f) / 26.f;
            if (x < (int)(34.f - 10.f * f) || x > (int)(88.f + 12.f * f)) continue;
            if (y > 40 && hf(x >> 1, y, seed + 42u) < 0.45f) im.set(x, y, 0);
        }
    for (int y = 16; y < 40; y++)  // moss on the roof's high side: solid blobs
        for (int x = 24; x < 100; x++)
            if (cA(im.get(x, y)) && vn(x * 0.22f, y * 0.34f, seed + 43u) > 0.66f - 0.16f * (1.f - (y - 16.f) / 26.f)) im.set(x, y, IVY[1]);
    for (int y = 17; y < 40; y++)
        for (int x = 24; x < 100; x++)
            if (im.get(x, y) == IVY[1] && im.get(x, y - 1) != IVY[1] && im.get(x, y - 1) != IVY[2]) im.set(x, y, IVY[2]);
    // the bench and what is on it
    for (int x = 42; x < 82; x++) { im.set(x, 66, WOODC[5]); im.set(x, 67, WOODC[4]); im.set(x, 68, WOODC[3]); im.set(x, 69, WOODC[1]); }
    for (int l = 0; l < 2; l++) for (int y = 70; y < base - 1; y++) { im.set(44 + l * 34, y, WOODC[3]); im.set(45 + l * 34, y, WOODC[1]); }
    for (int x = 50; x < 60; x++) im.set(x, 65, x < 56 ? HEX(0xb9b4a0) : WOODC[2]);  // a knife on the bench
    for (int j = 0; j < 4; j++) for (int i = 0; i < 6; i++) im.set(66 + i, 62 + j, (j == 0 ? HEX(0x8a6a4a) : j == 3 ? HEX(0x3f2f20) : HEX(0x6a5236)));  // a folded hide
    for (int j = 0; j < 5; j++) for (int i = 0; i < 4; i++) im.set(74 + i, 61 + j, j == 0 ? HEX(0xcfc6a6) : (i > 2 ? HEX(0x3a3a2c) : HEX(0x6a6a50)));  // a lidded pot

    // barrels (two, hooped) and a crate to the right
    for (int b = 0; b < 2; b++) {
        const int bx = 98 + b * 12, by = base - 1 - b * 3;
        for (int y = by - 17; y <= by; y++) {
            const float f = (y - (by - 17.f)) / 17.f;
            const float hw = 5.f + 1.4f * sinf(f * 3.14159f);
            for (int x = (int)(bx - hw); x <= (int)(bx + hw); x++) {
                const float d = (x + 0.5f - bx) / hw;
                const float l = 0.62f - 0.6f * d;
                im.set(x, y, WOODC[l < 0.2f ? 1 : l < 0.42f ? 2 : l < 0.7f ? 3 : 4]);
                if (y == by - 12 || y == by - 5) im.set(x, y, d < 0 ? HEX(0x70787a) : HEX(0x3a4244));  // iron hoops
            }
        }
        for (int x = bx - 4; x <= bx + 4; x++) im.set(x, by - 17, WOODC[4]), im.set(x, by - 18, WOODC[5]);  // the lid's lit rim
    }
    // two stick cage traps in front: a hooped frame of crossed rods, a dark hollow inside
    for (int t = 0; t < 2; t++) {
        const int tx = 42 + t * 22, ty = base + 6 - t * 2, w = 18 - t * 2, h = 10;
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                const float nx = (i - w / 2.f + 0.5f) / (w / 2.f);
                if (j < h * (1.f - sqrtf(std::max(0.f, 1.f - nx * nx))) - 0.5f) continue;
                const bool rod = (i % 3 == 0 && (i == 0 || i == w - 1 || j > h * (1.f - sqrtf(std::max(0.f, 1.f - nx * nx))) + 0.5f)) || (j % 4 == 0 && j > 0) || j == (int)(h * (1.f - sqrtf(std::max(0.f, 1.f - nx * nx))) + 0.5f);
                if (rod) im.set(tx + i, ty - h + j, j < 2 ? WOODC[5] : (i < w / 2 ? WOODC[4] : WOODC[3]));
                else im.set(tx + i, ty - h + j, HEX(0x120d09));
            }
        for (int i = 0; i < w; i++) im.set(tx + i, ty, WOODC[1]);
        im.set(tx + w + 1, ty - 3, WOODC[4]); im.set(tx + w + 2, ty - 2, WOODC[3]); im.set(tx + w + 3, ty - 1, WOODC[3]);  // the chain's end
    }
    // the lantern on a hook at the roof's right corner
    for (int y = 40; y < 46; y++) im.set(96, y, WOODC[1]);
    for (int j = 0; j < (d ? 0 : 8); j++) for (int i = 0; i < 6; i++) {
        const bool frame = i == 0 || i == 5 || j == 0 || j == 7;
        im.set(93 + i, 46 + j, frame ? HEX(0x2a2218) : (j < 4 ? HEX(0xffd777) : HEX(0xf0a840)));
    }

    despeckle(im);
    outline(im, OUTL);
    // ground: plank scraps, mud, moss and litter, ending the shed in scattered pixels
    skirt(im, 62.f, base + 4.f, 62.f, 14.f, seed + 200u, 0.95f, true);
    skirt(im, 62.f, base + 10.f, 50.f, 7.f, seed + 300u, 0.8f, true);
    for (int i = 0; i < 7; i++) {  // offcuts lying in the skirt: 4 x 2 planks, a lit row over a shaded one
        const int x = 14 + (int)(hf(i, 1, seed + 71u) * 92.f), y = base + 3 + (int)(hf(i, 2, seed + 72u) * 9.f);
        for (int k = 0; k < 4; k++) if (im.get(x + k, y) != OUTL && im.get(x + k, y + 1) != OUTL) { im.set(x + k, y, WOODC[4]); im.set(x + k, y + 1, WOODC[2]); }
    }
    return im;
}

// d: leave out the ripples and the mooring line (mkPuntFrame draws them)
inline Img mkPunt(bool d = false) {
    using namespace swlm;
    Img im(PUNT_W, PUNT_H), rip(PUNT_W, PUNT_H);  // (the ripples go in their own layer, laid over the water after the hull is outlined)
    const unsigned seed = 0x9B27u;
    const float cx = 42.f, cy = 24.f;
    // ripples first: rings of a pale part-transparent line, broken, round the hull and trailing off to both sides
    for (int y = 0; y < (d ? 0 : PUNT_H); y++)
        for (int x = 0; x < PUNT_W; x++) {
            const float nx = (x + 0.5f - cx) / 40.f, ny = (y + 0.5f - cy) / 14.f;
            const float d = sqrtf(nx * nx + ny * ny);
            for (int ring = 0; ring < 2; ring++) {
                const float rr = 0.86f + 0.14f * ring * 3.f;
                if (std::fabs(d - rr) < 0.035f && hf((int)((atan2f(ny, nx) + 3.2f) * 3.f), ring, seed) < 0.5f && (nx > 0.55f || nx < -0.55f)) rip.set(x, y, RGBA(190, 225, 210, ring ? 55 : 85));
            }
        }
    // the hull: a long flat-bottomed boat with a square stern on the left and a raked bow on the right
    auto hullHalf = [&](float t) -> float { return t < 0.5f ? 4.6f + 1.2f * (t / 0.5f) : 5.8f * (1.f - powf((t - 0.5f) / 0.5f, 2.2f)) + 0.4f; };  // t 0..1 along it: the stern a little narrower, the bow pointed
    const float x0 = 8.f, x1 = 76.f;
    for (int x = (int)x0; x <= (int)x1; x++) {
        const float t = (x - x0) / (x1 - x0);
        const float hw = hullHalf(t);
        const float sheer = -2.2f * sinf(t * 3.14159f) * 0.f + 1.6f * (1.f - t);  // the stern sits a little higher
        for (int y = (int)(cy - hw - 3.f); y <= (int)(cy + hw + 3.f); y++) {
            const float ry = (y + 0.5f - cy);
            if (std::fabs(ry) > hw + 3.f) continue;
            if (std::fabs(ry) > hw) {  // the near side's planked wall (below) and the far side's inner face (above) are the same strip at the edge
                if (ry > 0.f) { const float l = 0.62f - 0.35f * t - 0.12f * (ry - hw) + ((int)(ry - hw) == 1 ? -0.1f : 0.f) + (((x - 8) % 11) == 0 ? -0.15f : 0.f); im.set(x, y, WOODC[l < 0.2f ? 0 : l < 0.36f ? 1 : l < 0.55f ? 2 : 3]); }
                continue;
            }
            u32 c;
            if (std::fabs(ry) > hw - 1.2f) c = ry < 0.f ? WOODC[5] : WOODC[4];  // the gunwale's lit rim, far side lit more
            else {
                const int pl = (int)((ry + hw) / 2.2f);
                c = WOODC[1 + ((pl + (int)(hf((x - 8) / 9, pl, seed + 9u) * 3.f)) & 1)];  // the floor boards
                if (((x - 8) % 9) == 0) c = WOODC[0];
                if (ry < -hw + 3.f) c = WOODC[0];   // the far wall's inner shade
            }
            im.set(x, y + (int)sheer, c);
        }
    }
    // thwarts (seats) across, a mooring rope with its coil, the pole, a net, a scoop
    for (int th = 0; th < 3; th++) {
        const int tx = 26 + th * 15;
        for (int y = (int)(cy - 5); y <= (int)(cy + 5); y++) { im.set(tx, y, WOODC[4]); im.set(tx + 1, y, WOODC[3]); im.set(tx + 2, y, WOODC[1]); }
    }
    for (int a = 0; a < 18; a++)  // the rope's coil on the stern
        for (int ring = 0; ring < 3; ring++) {
            const float ang = a / 18.f * 6.2832f;
            im.set((int)(16.f + cosf(ang) * (1.4f + ring * 1.2f)), (int)(cy + 1.f + sinf(ang) * (0.9f + ring * 0.7f)), HEX(0xc9b278 - (ring == 1 ? 0x303018 : 0)));
        }
    for (int k = 0; k < (d ? 0 : 8); k++) im.set(8 - k, (int)(cy - 1.f - k * 1.2f), HEX(0xb59a62)), im.set(8 - k, (int)(cy - k * 1.2f), HEX(0x6a5030));  // the mooring line, leaving up-left to the pier
    for (int k = 0; k < 62; k++) {  // the punt pole, lying along the far side and standing a little over the bow
        const int px = 14 + k, py = (int)(cy - 4.2f + (k > 54 ? -(k - 54) * 0.6f : 0.f));
        im.set(px, py, WOODC[5]); im.set(px, py + 1, WOODC[2]);
    }
    for (int j = 0; j < 6; j++)  // a heap of net, grey-green with a lighter weave
        for (int i = 0; i < 11; i++) {
            const float nx = (i - 5.f) / 5.5f, ny = (j - 2.5f) / 3.f;
            if (nx * nx + ny * ny > 1.f) continue;
            im.set(46 + i, (int)(cy - 1.f) + j, (((i >> 1) + j) & 1) ? HEX(0x7d8a6a) : HEX(0x4d5a44));
        }
    for (int j = 0; j < 3; j++) for (int i = 0; i < 6; i++) im.set(60 + i, (int)(cy + 1.f) + j, j == 0 ? WOODC[4] : j == 1 ? WOODC[3] : WOODC[1]);  // the scoop
    for (int k = 0; k < 4; k++) im.set(66 + k, (int)(cy + 2.f), WOODC[3]);

    despeckle(im);
    outline(im, OUTL);
    for (int y = 0; y < PUNT_H; y++) for (int x = 0; x < PUNT_W; x++) if (!cA(im.get(x, y)) && cA(rip.get(x, y))) im.set(x, y, rip.get(x, y));
    // a flat dark water-shadow under the hull's near side: two solid bands, the nearer darker
    for (int y = (int)cy + 5; y < (int)cy + 12; y++)
        for (int x = 10; x < 74; x++) {
            const float t = (x - x0) / (x1 - x0);
            const float ry = y - cy;
            if (cA(im.get(x, y)) || ry < hullHalf(t) + 3.5f || ry > hullHalf(t) + 7.5f) continue;
            im.set(x, y, ry < hullHalf(t) + 5.5f ? RGBA(6, 14, 12, 130) : RGBA(6, 14, 12, 70));
        }
    return im;
}
