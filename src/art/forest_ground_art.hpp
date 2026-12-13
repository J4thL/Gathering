// forest_ground_art.hpp - the home forest floor's small life as cell shaded sprites, and the rules that scatter it. Nothing here is stored in the world: where a thing lies is a
// function of the tile, the wood's character there (world/forest_atmos.hpp: pine, dell, oak, meadow) and a hash, so it is the same every time and costs nothing to save.
//   floor      fallen leaves (four colours), twigs, pine cones, needle clumps, clover, wildflowers (four colours, a two frame sway), tiny mushrooms, ferns (three sizes, a four frame
//              sway loop)
//   shore      reeds and cattails (three kinds, a four frame sway loop), sedge tufts (two kinds, a four frame loop) and wet pebbles, along the water's edge
// Every picture is drawn on a canvas one pixel smaller all round, so the dark contour never touches the edge (pad1).
#pragma once
#include "art/forest_wildlife_art.hpp"
#include "world/forest_atmos.hpp"

namespace fgr {

using namespace swlm::wl;

enum Kind { GK_LITTER, GK_TWIG, GK_CONE, GK_NEEDLES, GK_CLOVER, GK_FLOWER, GK_MUSH, GK_FERN, GK_PEBBLE, GK_REED, GK_SEDGE, GK_COUNT };
constexpr int LITTER_COL = 4, LITTER_VAR = 3, TWIG_VAR = 2, CONE_VAR = 2, NEEDLE_VAR = 2, CLOVER_VAR = 3, FLOWER_COL = 4, FLOWER_FR = 2, MUSH_VAR = 3, FERN_SIZE = 3, FERN_FR = 4, PEBBLE_VAR = 3, REED_VAR = 3, REED_FR = 4, SEDGE_VAR = 2, SEDGE_FR = 4;

inline uint32_t hk(int a, int b, int c) { return hash2(a * 31 + c, b * 17 + 3, 0x6f1u); }
inline float rnd(uint32_t h, int sh) { return (float)((h >> sh) & 255u) / 255.f; }

// ---------------------------------------------------------------- the pictures
inline Img mkLitterRaw(int col, int var) {
    Img im(12, 8);
    static const u32 MD[4] = {HEX(0x7a9a38), HEX(0xd8a22a), HEX(0xa8501e), HEX(0x7a5230)}, LT[4] = {HEX(0xa8c458), HEX(0xf4d060), HEX(0xd88040), HEX(0xa07848)};
    const Tone T = mkTone(MD[col & 3], LT[col & 3], HEX(0x2a1a10));
    const int n = 3 + (var & 1) + (var == 2 ? 1 : 0);
    for (int k = 0; k < n; k++) {
        const uint32_t h = hk(col, var, k);
        const float x = 2.5f + rnd(h, 0) * 7.f, y = 2.5f + rnd(h, 8) * 3.f, a = rnd(h, 16) * 3.14f;
        ball(im, x, y, 2.3f, 1.2f, a, T);
        im.set((int)x, (int)y, T.lt);  // a lighter midrib
    }
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkTwigRaw(int var) {
    Img im(14, 6);
    const u32 b = HEX(0x6a4a2c), l = HEX(0x94703e);
    im.line(1, 4 - var, 12, 2 + var, b);
    im.line(2, 3 - var, 11, 1 + var, l);
    im.line(5, 3, 8, 5 - var, b);
    if (var) im.line(9, 2, 11, 4, b);
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkConeRaw(int var) {
    Img im(9, 8);
    const Tone T = mkTone(HEX(0x7a5232), HEX(0xa8784a), HEX(0x2a1810));
    ball(im, 4.5f, 4.f, 3.4f, 2.4f, var ? 0.5f : -0.4f, T);
    for (int y = 1; y < 7; y++) for (int x = 1; x < 8; x++) if (im.get(x, y) >> 24 && ((x + y * 2) & 3) == 0) im.set(x, y, T.sh);  // the scales
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkNeedlesRaw(int var) {
    Img im(12, 6);
    const u32 c1 = HEX(0x8a7a3a), c2 = HEX(0x6a5a2a), c3 = HEX(0xa89850);
    for (int k = 0; k < 9; k++) {
        const uint32_t h = hk(7, var, k);
        const float x = 2.f + rnd(h, 0) * 8.f, y = 1.f + rnd(h, 8) * 3.f, a = rnd(h, 16) * 3.14f;
        im.line((int)x, (int)y, (int)(x + cosf(a) * 3.f), (int)(y + sinf(a) * 1.4f), k % 3 == 0 ? c3 : (k & 1 ? c1 : c2));
    }
    return im;
}
inline Img mkCloverRaw(int var) {
    Img im(10, 8);
    const Tone T = mkTone(HEX(0x4c9a38), HEX(0x84cc58), HEX(0x1c4a20));
    const int n = 3 + (var & 1);
    for (int k = 0; k < n; k++) {
        const uint32_t h = hk(11, var, k);
        ball(im, 2.5f + rnd(h, 0) * 5.f, 3.f + rnd(h, 8) * 3.f, 1.7f, 1.4f, 0.f, T);
    }
    if (var == 2) { im.set(5, 2, HEX(0xffffff)); im.set(4, 2, HEX(0xf0e8f0)); }  // a white clover flower
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkFlowerRaw(int col, int fr) {
    Img im(10, 12);
    static const u32 C[4] = {HEX(0xf4f2ec), HEX(0xf2d044), HEX(0x6a8cf0), HEX(0xe888b8)}, D[4] = {HEX(0xb8b4a8), HEX(0xb08a20), HEX(0x3c58b0), HEX(0xa84c80)};
    const u32 stem = HEX(0x3c7a34);
    for (int k = 0; k < 3; k++) {
        const uint32_t h = hk(col, 3, k);
        const int bx = 2 + k * 3, top = 2 + (int)(rnd(h, 0) * 3.f);
        const int sway = fr ? ((k & 1) ? 1 : -1) : 0;  // the heads nod the other way in the second frame
        im.line(bx, 11, bx + sway, top + 2, stem);
        im.set(bx + sway, top, C[col]); im.set(bx + sway - 1, top + 1, C[col]); im.set(bx + sway + 1, top + 1, C[col]);
        im.set(bx + sway, top + 1, D[col]);
        im.set(bx + sway, top + 2, C[col]);
    }
    return im;
}
inline Img mkMushRaw(int var) {
    Img im(10, 9);
    static const u32 CAP[3] = {HEX(0xb07a48), HEX(0xd8483c), HEX(0xe8e0cc)}, CAPL[3] = {HEX(0xd8a468), HEX(0xf06c5c), HEX(0xfaf4e4)};
    const Tone cap = mkTone(CAP[var % 3], CAPL[var % 3], HEX(0x301810)), stem = mkTone(HEX(0xe8dcc0), HEX(0xfaf2e0), HEX(0x7a6a50));
    const int n = 2 + (var & 1);
    for (int k = 0; k < n; k++) {
        const uint32_t h = hk(13, var, k);
        const float x = 2.5f + k * 2.6f + rnd(h, 0), s = 1.f - 0.25f * k, base = 8.f;
        limb(im, x, base, x, base - 2.2f * s, 0.7f, 0.7f, stem);
        ball(im, x, base - 3.f * s, 2.2f * s, 1.5f * s, 0.f, cap);
        if (var == 1) im.set((int)x, (int)(base - 3.4f * s), HEX(0xffffff));
    }
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkFernRaw(int size, int fr) {
    const int W = 17 + 4 * size, H = 12 + 2 * size;
    Img im(W, H);
    const Tone T = mkTone(HEX(0x4c9a3c), HEX(0x8cc858), HEX(0x1c4a28));
    const int n = 5 + size;
    const float cx = W * 0.5f, by = H - 1.f, sw = std::sin(6.2831853f * fr / FERN_FR);
    for (int k = 0; k < n; k++) {
        const float a = -1.35f + 2.7f * (float)k / (float)(n - 1);  // fan of fronds
        const float len = (H - 2.f) * (0.62f + 0.38f * std::cos(a * 0.9f)) * (k % 2 ? 0.88f : 1.f);
        const float tx = cx + std::sin(a) * len * 0.95f + sw * 1.4f * (len / H), ty = by - std::cos(a) * len * 0.92f;
        float px = cx, py = by;
        const int seg = 6;
        for (int sgi = 1; sgi <= seg; sgi++) {  // a curved frond with leaflets
            const float t = (float)sgi / seg;
            const float mx = cx + (tx - cx) * t + std::sin(a) * 1.5f * t * (1.f - t) * 2.f, my = by + (ty - by) * t - 2.f * t * (1.f - t) * len * 0.15f;
            thin(im, px, py, mx, my, T.sh);
            if (sgi >= 2) {
                const float nx = -(my - py), ny = (mx - px), nl = std::max(0.01f, std::hypot(nx, ny)), lw = 2.4f * (1.f - t * 0.7f);
                thin(im, mx, my, mx + nx / nl * lw, my + ny / nl * lw, T.md);
                thin(im, mx, my, mx - nx / nl * lw, my - ny / nl * lw, k % 2 ? T.lt : T.md);
            }
            px = mx; py = my;
        }
    }
    ball(im, cx, by - 0.5f, 1.8f, 1.1f, 0.f, T);  // the crown it grows from
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkPebbleRaw(int var) {
    Img im(10, 6);
    const Tone T = mkTone(HEX(0x6a665c), HEX(0x9a968a), HEX(0x201c18));
    const int n = 2 + (var & 1);
    for (int k = 0; k < n; k++) {
        const uint32_t h = hk(17, var, k);
        const float x = 2.5f + k * 2.8f + rnd(h, 0), y = 3.f + rnd(h, 8) * 1.5f, s = 1.f - 0.2f * k;
        ball(im, x, y, 2.2f * s, 1.5f * s, 0.f, T);
        im.set((int)(x - 0.5f), (int)(y - 1.f), HEX(0xdcdcd0));  // the wet gleam
    }
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkReedRaw(int var, int fr) {
    const int W = 12, H = 26;
    Img im(W, H);
    const float sw = std::sin(6.2831853f * fr / REED_FR);
    const u32 g1 = HEX(0x6a9a3a), g2 = HEX(0x9ac24c), g3 = HEX(0x486a2a), brown = HEX(0x6a4228), brownL = HEX(0x9a6a3c);
    const int n = 3 + (var & 1);
    for (int k = 0; k < n; k++) {
        const uint32_t h = hk(19, var, k);
        const float bx = 2.5f + k * (7.f / n) + rnd(h, 0), len = 15.f + rnd(h, 8) * 9.f + (var == 2 ? -3.f : 0.f), lean = (rnd(h, 16) - 0.5f) * 3.f;
        float px = bx, py = H - 1.f;
        for (int sgi = 1; sgi <= 9; sgi++) {
            const float t = (float)sgi / 9.f;
            const float x = bx + lean * t + sw * (1.4f + k * 0.3f) * t * t, y = H - 1.f - len * t;
            thin(im, px, py, x, y, k & 1 ? g2 : g1);
            px = x; py = y;
        }
        if (var < 2 && k < 2) {  // a cattail: a brown capsule on the stalk
            const float tx = px, ty = py;
            limb(im, tx, ty + 0.5f, tx, ty + 4.2f, 0.9f, 0.9f, mkTone(brown, brownL, HEX(0x1c1008)));
            im.set((int)tx, (int)ty - 1, g3);
        } else {  // the blade's tip
            im.set((int)px, (int)py, g3);
        }
    }
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkSedgeRaw(int var, int fr) {
    Img im(12, 10);
    const float sw = std::sin(6.2831853f * fr / SEDGE_FR);
    const u32 g1 = HEX(0x5c9a3a), g2 = HEX(0x8cc454), g3 = HEX(0x3a6a28);
    const int n = 6 + var * 2;
    for (int k = 0; k < n; k++) {
        const uint32_t h = hk(23, var, k);
        const float bx = 1.5f + 9.f * (float)k / (float)n, a = (rnd(h, 0) - 0.5f) * 1.8f, len = 5.f + rnd(h, 8) * 4.f;
        float px = bx, py = 9.f;
        for (int sgi = 1; sgi <= 5; sgi++) {
            const float t = (float)sgi / 5.f;
            const float x = bx + a * len * t * 0.8f + sw * 0.9f * t * t, y = 9.f - len * t + a * a * t * t * 1.5f;
            thin(im, px, py, x, y, k % 3 == 0 ? g2 : (k & 1 ? g1 : g3));
            px = x; py = y;
        }
    }
    swlm::outline(im, cypress::OUTL);
    return im;
}
inline Img mkLitter(int c, int v) { return fwl::pad1(mkLitterRaw(c, v)); }
inline Img mkTwig(int v) { return fwl::pad1(mkTwigRaw(v)); }
inline Img mkCone(int v) { return fwl::pad1(mkConeRaw(v)); }
inline Img mkNeedles(int v) { return fwl::pad1(mkNeedlesRaw(v)); }
inline Img mkClover(int v) { return fwl::pad1(mkCloverRaw(v)); }
inline Img mkFlower(int c, int f) { return fwl::pad1(mkFlowerRaw(c, f)); }
inline Img mkMush(int v) { return fwl::pad1(mkMushRaw(v)); }
inline Img mkFern(int s, int f) { return fwl::pad1(mkFernRaw(s, f)); }
inline Img mkPebble(int v) { return fwl::pad1(mkPebbleRaw(v)); }
inline Img mkReed(int v, int f) { return fwl::pad1(mkReedRaw(v, f)); }
inline Img mkSedge(int v, int f) { return fwl::pad1(mkSedgeRaw(v, f)); }

// ---------------------------------------------------------------- where things lie
struct Placement { int kind = -1, variant = 0, frames = 1; float ox = 0.f, oy = 0.f; bool tall = false; };  // ox, oy: where in the tile (pixels)

inline bool floorTile(uint8_t t) { return t == T_GRASS || t == T_DARK || t == T_LEAF || t == T_NEEDLES || t == T_MOSS || t == T_ROOTS; }
inline bool shoreLand(uint8_t t) { return t == T_BANK || t == T_GRASS || t == T_DARK || t == T_MUD || t == T_SAND || t == T_MOSS || t == T_LEAF || t == T_NEEDLES || t == T_DIRT || t == T_ROOTS; }

// What lies on this forest floor tile, if anything. h is the tile's hash, w the four weights of the wood's character there (REG_*), density the slider (1 = as drawn).
inline Placement pickFloor(uint32_t h, uint8_t tile, const float* w, float density) {
    Placement p;
    if (!floorTile(tile) || density <= 0.f) return p;
    const float chance = (0.26f + (tile == T_MOSS ? 0.08f : 0.f) + (tile == T_LEAF ? 0.06f : 0.f)) * density;
    if (rnd(h, 0) * 0.996f + 0.002f >= chance) return p;
    const float pine = w[fatmos::REG_PINE], dell = w[fatmos::REG_DELL], oak = w[fatmos::REG_OAK], mead = w[fatmos::REG_MEADOW];
    float k[GK_COUNT] = {};
    k[GK_LITTER] = 0.10f + 0.55f * oak + (tile == T_LEAF ? 0.45f : 0.f);
    k[GK_TWIG] = 0.07f + 0.16f * oak + 0.10f * pine;
    k[GK_CONE] = 0.50f * pine + (tile == T_NEEDLES ? 0.30f : 0.f);
    k[GK_NEEDLES] = 0.40f * pine + (tile == T_NEEDLES || tile == T_ROOTS ? 0.35f : 0.f);
    k[GK_CLOVER] = (tile == T_GRASS || tile == T_DARK ? 0.12f + 0.55f * mead : 0.f);
    k[GK_FLOWER] = (tile == T_GRASS || tile == T_DARK || tile == T_MOSS ? 0.04f + 0.50f * mead + 0.12f * dell : 0.f);
    k[GK_MUSH] = 0.03f + 0.50f * dell + (tile == T_MOSS ? 0.30f : 0.f);
    k[GK_FERN] = (tile == T_GRASS ? 0.f : 0.04f + 0.75f * dell + 0.14f * pine + 0.10f * oak);
    float tot = 0.f;
    for (int i = 0; i < GK_COUNT; i++) tot += k[i];
    if (tot <= 0.f) return p;
    float r = rnd(h, 8) * tot;
    int pick = GK_LITTER;
    for (int i = 0; i < GK_COUNT; i++) { if (r < k[i]) { pick = i; break; } r -= k[i]; }
    p.kind = pick;
    p.ox = 2.f + rnd(h, 16) * 12.f;
    p.oy = 4.f + rnd(h, 24) * 10.f;
    const uint32_t g = h >> 5;
    switch (pick) {
        case GK_LITTER: {  // colour * 3 + look; the colour follows the wood: oak woods lean to gold and russet, the others to green-brown
            const int col = oak > 0.45f ? 1 + (int)(g & 1u) : ((g & 1u) ? 0 : 3);
            p.variant = col * LITTER_VAR + (int)((g >> 1) % LITTER_VAR);
            break;
        }
        case GK_TWIG: p.variant = (int)(g % TWIG_VAR); break;
        case GK_CONE: p.variant = (int)(g % CONE_VAR); break;
        case GK_NEEDLES: p.variant = (int)(g % NEEDLE_VAR); break;
        case GK_CLOVER: p.variant = (int)(g % CLOVER_VAR); break;
        case GK_FLOWER: p.variant = (int)(g % FLOWER_COL); p.frames = FLOWER_FR; break;
        case GK_MUSH: p.variant = (int)(g % MUSH_VAR); break;
        case GK_FERN: p.variant = (int)(g % FERN_SIZE); p.frames = FERN_FR; p.tall = true; break;
    }
    return p;
}
// What lies on a shore tile (a land tile with water on some side). mask: bit 0 water to the north, 1 east, 2 south, 3 west.
inline Placement pickShore(uint32_t h, uint8_t tile, int mask, float density) {
    Placement p;
    if (!shoreLand(tile) || !mask || density <= 0.f) return p;
    const float r = rnd(h, 0) / std::max(0.01f, density);
    if (r < 0.30f) p.kind = GK_REED, p.variant = (int)((h >> 5) % REED_VAR), p.frames = REED_FR, p.tall = true;
    else if (r < 0.50f) p.kind = GK_SEDGE, p.variant = (int)((h >> 5) % SEDGE_VAR), p.frames = SEDGE_FR, p.tall = true;
    else if (r < 0.66f) p.kind = GK_PEBBLE, p.variant = (int)((h >> 5) % PEBBLE_VAR);
    else return p;
    float x = 3.f + rnd(h, 8) * 10.f, y = 5.f + rnd(h, 16) * 9.f;  // pulled to the water's side
    if (mask & 1) y = 1.f + rnd(h, 16) * 5.f + (p.tall ? 6.f : 0.f);
    if (mask & 4) y = 11.f + rnd(h, 16) * 4.f;
    if (mask & 2) x = 10.f + rnd(h, 8) * 5.f;
    if (mask & 8) x = 1.f + rnd(h, 8) * 5.f;
    p.ox = x; p.oy = y;
    return p;
}

}  // namespace fgr
