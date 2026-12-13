#pragma once
// Hand-placed detail for the swamp landmarks that were redrawn smaller (SW_*_K in sprites.hpp). Shrinking a sprite keeps its colour bands and its silhouette but
// loses the fine marks: the rose window's tracery, the arch's stones, the tools on the trapper's rack, the lattice of the traps, bark plates and knots, the leaf
// lobes' lit rims, the runes on the standing stone, the planks and nails of the punt. These are painted back on every frame at the new size.
// Everything is positioned from the sprite's anchor, and each mark only replaces pixels of the kind it is meant for (dark glass, light stone, ...), so the moving
// parts (bell, lantern, vines, glows, ripples) are never painted over and the loop still animates.
#include "../core/gfx.hpp"
#include "sprite_style.hpp"

namespace swdet {

inline int lum(u32 c) { return (cR(c) * 30 + cG(c) * 59 + cB(c) * 11) / 100; }

struct Pen {
    Img& im;
    int ox, oy;  // design position -> pixel of this frame
    Pen(Img& i, int ax, int ay, int dax, int day) : im(i), ox(ax - dax), oy(ay - day) {}
    bool in(int x, int y) const { x += ox; y += oy; return x >= 0 && y >= 0 && x < im.w && y < im.h; }
    u32 at(int x, int y) const { return in(x, y) ? im.get(x + ox, y + oy) : 0u; }
    int lumAt(int x, int y) const { const u32 c = at(x, y); return cA(c) == 255 ? lum(c) : -1; }
    // paint only where the pixel is solid and its brightness lies in [lo, hi]
    void put(int x, int y, u32 c, int lo = 0, int hi = 255) {
        const int l = lumAt(x, y);
        if (l >= lo && l <= hi) im.set(x + ox, y + oy, c);
    }
    // a little bitmap: '.' leaves the pixel alone, other characters are looked up in `pal` (index = char)
    void stamp(int x, int y, std::initializer_list<const char*> rows, const char* keys, const u32* cols, int lo = 0, int hi = 255) {
        int ry = 0;
        for (const char* row : rows) {
            for (int rx = 0; row[rx]; rx++) {
                if (row[rx] == '.') continue;
                for (int k = 0; keys[k]; k++) if (keys[k] == row[rx]) { put(x + rx, y + ry, cols[k], lo, hi); break; }
            }
            ry++;
        }
    }
};

// ---------------------------------------------------------------- the drowned chapel (design anchor 45,58)
inline void chapel(Img& im, int ax, int ay) {
    Pen p(im, ax, ay, 45, 58);
    const u32 MULL = HEX(0x4f5b5d), GLINT = HEX(0xb9c4bb), JOINT = HEX(0x353e42), SKY = HEX(0x3a5a6a), SKYH = HEX(0x6a98a2);
    // the rose window: a four-spoke tracery in stone, a glint on the glass
    for (int y = 18; y <= 25; y++) p.put(44, y, MULL, 0, 60);
    for (int x = 41; x <= 48; x++) p.put(x, 22, MULL, 0, 60);
    p.put(42, 19, GLINT, 0, 60); p.put(46, 24, SKYH, 0, 60); p.put(47, 20, SKY, 0, 60); p.put(41, 23, SKY, 0, 60);
    // the two lancet windows: a sliver of sky on the dark glass
    for (int y = 36; y <= 41; y++) p.put(28, y, SKY, 0, 45);
    p.put(29, 37, SKYH, 0, 45); p.put(28, 38, SKYH, 0, 45);
    for (int y = 41; y <= 42; y++) p.put(57, y, SKY, 0, 45);
    p.put(58, 41, SKYH, 0, 45);
    // the door arch: the stones of the ring get their joints, the keystone is picked out
    for (int y = 36; y <= 50; y++)
        for (int x = 34; x <= 56; x++) {
            const int l = p.lumAt(x, y);
            if (l < 90) continue;
            const bool nextToDoor = p.lumAt(x - 1, y) >= 0 && (p.lumAt(x - 1, y) < 24 || p.lumAt(x + 1, y) < 24 || (y > 0 && p.lumAt(x, y - 1) >= 0 && p.lumAt(x, y - 1) < 24 && p.lumAt(x, y + 1) > 90));
            if (!nextToDoor) continue;
            if ((y + (x > 45 ? 2 : 0)) % 3 == 0) p.put(x, y, JOINT, 90, 255);
        }
    for (int x = 43; x <= 46; x++) { p.put(x, 36, GLINT, 80, 255); p.put(x, 37, GLINT, 80, 255); }
    p.put(44, 36, JOINT, 80, 255);
    // two cracks in the lit wall and a chipped block
    const int CR[][2] = {{49, 29}, {49, 30}, {50, 31}, {50, 32}, {51, 33}, {37, 31}, {37, 32}, {36, 33}, {36, 34}};
    for (auto& c : CR) p.put(c[0], c[1], JOINT, 100, 255);
    // mortar flecks along the courses of the tower
    for (int y = 29; y <= 45; y += 4)
        for (int x = 66 + ((y / 4) & 1) * 3; x <= 86; x += 6) p.put(x, y, JOINT, 100, 255);
}

// ---------------------------------------------------------------- the trapper's shed (design anchor 43,44)
inline void shed(Img& im, int ax, int ay) {
    Pen p(im, ax, ay, 43, 44);
    const u32 STEEL = HEX(0xb4bea6), STEELD = HEX(0x8d968a), WOOD = HEX(0x8a6c42), WOODD = HEX(0x6a5030), CAGE = HEX(0xa98a58), CAGED = HEX(0x644b2b);
    // the tools on the rack: a knife, a saw, a hatchet, a hook, a ladle, a cleaver
    static const int TX[6] = {30, 35, 41, 47, 53, 58};
    for (int i = 0; i < 6; i++) {
        const int x = TX[i];
        p.put(x, 20, WOODD, 0, 60);
        switch (i % 4) {
            case 0: p.put(x, 21, WOODD, 0, 60); p.put(x, 22, STEEL, 0, 60); p.put(x, 23, STEELD, 0, 60); break;
            case 1: p.put(x, 21, WOODD, 0, 60); p.put(x, 22, STEELD, 0, 60); p.put(x + 1, 22, STEEL, 0, 60); p.put(x + 1, 23, STEELD, 0, 60); break;
            case 2: p.put(x, 21, WOOD, 0, 60); p.put(x, 22, WOOD, 0, 60); p.put(x + 1, 22, STEEL, 0, 60); p.put(x + 1, 23, STEELD, 0, 60); break;
            default: p.put(x, 21, STEEL, 0, 60); p.put(x + 1, 22, STEEL, 0, 60); p.put(x, 23, STEEL, 0, 60); break;
        }
    }
    // the left trap: bars and a cross rail, lit on the top rim
    for (int y = 44; y <= 47; y++)
        for (int x = 32; x <= 39; x++) p.put(x, y, (x & 1) ? CAGED : CAGE, 40, 190);
    for (int x = 32; x <= 39; x++) { p.put(x, 45, CAGE, 40, 190); p.put(x, 43, CAGE, 40, 190); }
    // the right trap: the same bars with the dome's rim lit
    for (int y = 44; y <= 47; y++)
        for (int x = 45; x <= 54; x++) p.put(x, y, (x & 1) ? CAGED : CAGE, 40, 190);
    for (int x = 45; x <= 54; x++) p.put(x, 45, CAGE, 40, 190);
}

// ---------------------------------------------------------------- the Elder Cypress (design anchor 59,126)
inline void elder(Img& im, int ax, int ay) {
    Pen p(im, ax, ay, 59, 126);
    // the crown: the lit rim on top of every leaf lobe (a pixel of leaf with dark above it takes a lighter green), cell-shaded in two steps
    const u32 LEAF = HEX(0x6a8654);  // the crown's main leaf tone
    const u32 RIM = RGBA(std::min(255, cR(LEAF) + 14), std::min(255, cG(LEAF) + 22), std::min(255, cB(LEAF) + 14));
    const u32 RIM2 = RGBA(std::min(255, cR(LEAF) + 28), std::min(255, cG(LEAF) + 38), std::min(255, cB(LEAF) + 22));
    for (int y = 2; y <= 52; y++)
        for (int x = 8; x <= 112; x++) {
            if (p.at(x, y) != LEAF) continue;
            const int up = p.lumAt(x, y - 1);
            if (up >= 0 && up < lum(LEAF) - 14 && p.at(x - 1, y) == LEAF) {
                p.put(x, y, ((x * 7 + y * 3) % 4 == 0) ? RIM2 : RIM);
            }
        }
    // the trunk: bark plates (short dark ticks with a lit edge under them), two knots, a lit edge down the left of the trunk
    const u32 LIT = p.at(55, 75), DARK = p.at(64, 75), DEEP = p.at(66, 75);
    for (int k = 0, y = 62; y <= 112; y += 4, k++) {
        const int x = 56 + (k * 3) % 6;
        p.put(x, y, DARK, 40, 200); p.put(x + 1, y, DEEP, 20, 200);
        p.put(x, y + 1, LIT, 40, 200);
    }
    const int KN[][2] = {{58, 80}, {63, 92}};
    for (auto& k : KN) {
        p.put(k[0], k[1], DEEP, 40, 200); p.put(k[0] + 1, k[1], DEEP, 40, 200);
        p.put(k[0], k[1] + 1, DEEP, 40, 200); p.put(k[0] + 1, k[1] + 1, DARK, 40, 200); p.put(k[0] + 1, k[1] + 2, DEEP, 40, 200);
        p.put(k[0] - 1, k[1] + 1, LIT, 40, 200); p.put(k[0], k[1] - 1, LIT, 40, 200);
    }
}

// ---------------------------------------------------------------- the rune stone (design anchor 19,39)
inline void stone(Img& im, int ax, int ay) {
    Pen p(im, ax, ay, 19, 39);
    const u32 RUNE = HEX(0x2f6a62), RUNEL = HEX(0x4cc4b4), CHIP = HEX(0x353e42);
    // three runes cut into the face above the ring and two below, each a dim teal groove with one bright end
    p.put(14, 11, RUNE, 100, 255); p.put(16, 11, RUNE, 100, 255); p.put(15, 12, RUNEL, 100, 255); p.put(14, 13, RUNE, 100, 255); p.put(15, 13, RUNE, 100, 255);
    p.put(18, 12, RUNE, 100, 255); p.put(18, 13, RUNE, 100, 255); p.put(18, 14, RUNEL, 100, 255); p.put(19, 13, RUNE, 100, 255);
    p.put(14, 30, RUNE, 100, 255); p.put(14, 31, RUNEL, 100, 255); p.put(15, 31, RUNE, 100, 255); p.put(16, 32, RUNE, 100, 255); p.put(15, 32, RUNE, 100, 255);
    p.put(19, 30, RUNE, 100, 255); p.put(20, 31, RUNE, 100, 255); p.put(21, 30, RUNE, 100, 255); p.put(20, 32, RUNEL, 100, 255); p.put(20, 33, RUNE, 100, 255);
    // cracks and a chipped edge
    p.put(17, 35, CHIP, 100, 255); p.put(17, 36, CHIP, 100, 255); p.put(18, 37, CHIP, 100, 255);
    p.put(24, 33, CHIP, 100, 255); p.put(24, 34, CHIP, 100, 255);
}

// ---------------------------------------------------------------- the punt (design anchor 31,14)
inline void punt(Img& im, int ax, int ay) {
    Pen p(im, ax, ay, 31, 14);
    const u32 SEAM = HEX(0x1d150e), NAIL = HEX(0xc9b278), PLK = HEX(0x4b3720), PLKL = HEX(0x6a5030);
    // plank seams down the hull, staggered between the two strakes, with a nail at each end
    for (int x = 12; x <= 48; x += 6) {
        p.put(x, 9, SEAM, 40, 200); p.put(x, 10, SEAM, 40, 200);
        p.put(x + 3, 12, SEAM, 40, 200); p.put(x + 3, 13, SEAM, 40, 200);
        p.put(x, 8, NAIL, 40, 200); p.put(x + 3, 14, NAIL, 40, 200);
    }
    // a lit edge on the lower strake
    for (int x = 10; x <= 50; x += 2) p.put(x, 11, PLKL, 20, 150);
    for (int x = 11; x <= 49; x += 2) p.put(x, 15, PLK, 20, 150);
}

// the entry point: kind identifies the sprite, ax/ay the anchor of the (already shrunk and cropped) frame
enum Kind { CHAPEL, SHED, ELDER, STONE, PUNT };
inline void paint(Kind k, Img& im, int ax, int ay) {
    switch (k) {
        case CHAPEL: chapel(im, ax, ay); break;
        case SHED: shed(im, ax, ay); break;
        case ELDER: elder(im, ax, ay); break;
        case STONE: stone(im, ax, ay); break;
        case PUNT: punt(im, ax, ay); break;
    }
}

}  // namespace swdet
