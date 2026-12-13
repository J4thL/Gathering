// foot_decor_art.hpp - the ground cover round the foot of things that stand in the world: the damp mud, moss and reeds round a swamp log, grave
// or hut; the wind-banked drift, pebbles and dry tufts at the foot of a desert column, wall or rock; the earth, leaf litter, moss, grass and ferns
// round a forest crate, barrel, sign or hut; the frost and ice shards round a crystal; and the soot patch and stone ring of a campfire.
//
// Every skirt is TWO pictures that share one anchor (bottom middle, drawn 2 px below the object's foot line):
//   back  - the ground patch, drawn BEFORE the object: its contact shade runs in under the foot, so the base is never a flat cut-off edge
//   front - the tufts, reeds, pebbles, ferns, stones and glints, drawn AFTER the object: they overlap its lower edge and sway in FD_FRAMES frames
// Cell shaded: three flat tones per material (dark contact shade, mid, lit top-left rim), ragged patch edges from smooth low-frequency noise (never a
// per-pixel speckle), blades and fronds in tidy tapering runs, pebbles and stones as small lit blocks. Nothing is random per frame: a seeded
// Rng per (theme, size, variant) places everything, only the sway / glint / ember phase depends on the frame.
#pragma once
#include <cmath>
#include "core/gfx.hpp"

namespace fd {

enum FootTheme { FT_SWAMP, FT_SAND, FT_FOREST, FT_CRYSTAL, FT_RING, FT_COUNT };
constexpr int FD_CLASSES = 6, FD_VAR = 2, FD_FRAMES = 12;
constexpr int CLS_W[FD_CLASSES] = {12, 20, 30, 44, 64, 92};  // the object widths the six sizes stand for (tiny sign .. big hut)
inline int classFor(int objW) {
    int c = 0;
    while (c < FD_CLASSES - 1 && objW > CLS_W[c] + 3) c++;
    return c;
}
// which sizes are built per theme (the crystal and the fire only come small, the swamp's biggest object is its stilt hut's stilts)
inline int builtClasses(int theme) { return theme == FT_CRYSTAL || theme == FT_RING ? 3 : theme == FT_SWAMP ? 5 : FD_CLASSES; }
inline int canvasW(int cls) { return CLS_W[cls] + 20; }
inline int backH(int cls) { return 13 + cls; }
constexpr int BACK_DY = 4, FRONT_DY = 4;  // each layer's bottom row lies 4 px below the object's foot line (anchored there: pr.y + 4)
inline int frontH(int cls) { return 17 + cls * 2; }

// ---- small tools
struct Tri { u32 dark, mid, light; };
inline uint32_t h2(int x, int y, uint32_t s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float n01(int x, int y, uint32_t s) { return (h2(x, y, s) & 0xFFFFu) / 65535.f; }
inline float vnoise(float x, float y, uint32_t s) {  // smooth value noise: blobs a few pixels across
    const int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3.f - 2.f * fx);
    fy = fy * fy * (3.f - 2.f * fy);
    const float a = n01(xi, yi, s), b = n01(xi + 1, yi, s), c = n01(xi, yi + 1, s), d = n01(xi + 1, yi + 1, s);
    return (a + (b - a) * fx) * (1.f - fy) + (c + (d - c) * fx) * fy;
}
inline bool solid(const Img& im, int x, int y) { return im.in(x, y) && cA(im.p[(size_t)y * im.w + x]) != 0; }
// a ragged elliptical patch in three flat bands: dark where the object stands over it, mid, and a lit rim on the lower edge
inline void patch(Img& im, float cx, float cy, float rx, float ry, uint32_t seed, const Tri& t, float rag = 0.55f) {
    for (int y = (int)floorf(cy - ry - 3); y <= (int)ceilf(cy + ry + 3); y++)
        for (int x = (int)floorf(cx - rx - 3); x <= (int)ceilf(cx + rx + 3); x++) {
            const float ex = (x + 0.5f - cx) / rx, ey = (y + 0.5f - cy) / ry;
            const float d = sqrtf(ex * ex + ey * ey) + (vnoise(x / 3.6f, y / 2.4f, seed) - 0.5f) * rag * 4.5f / sqrtf(rx * ry);  // (the wobble is a couple of pixels whatever the size)
            if (d > 1.f) continue;
            u32 c = t.mid;
            if (d < 0.52f && ey < 0.35f) c = t.dark;
            else if (d > 0.80f && ey > -0.05f) c = t.light;
            im.set(x, y, c);
        }
}
// drop pixels that hang off by one neighbour and fill pinholes: keeps edges in clean runs
inline void tidy(Img& im, int passes = 2) {
    for (int ps = 0; ps < passes; ps++) {
        const Img src = im;
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++) {
                int n = 0;
                n += solid(src, x - 1, y) + solid(src, x + 1, y) + solid(src, x, y - 1) + solid(src, x, y + 1);
                if (solid(src, x, y) && (n <= 1 || (!solid(src, x, y - 1) && !solid(src, x, y + 1) && !(solid(src, x - 1, y) && solid(src, x + 1, y) && solid(src, x - 2, y) && solid(src, x + 2, y)) && (!solid(src, x - 1, y) || !solid(src, x + 1, y))))) im.p[(size_t)y * im.w + x] = 0u;
                else if (!solid(src, x, y) && n >= 3) {  // take the colour of the left or right neighbour
                    const u32 c = solid(src, x - 1, y) ? src.get(x - 1, y) : solid(src, x + 1, y) ? src.get(x + 1, y) : src.get(x, y - 1);
                    im.p[(size_t)y * im.w + x] = c;
                }
            }
    }
}
// a blade or reed stalk: `h` tall, leaning by `lean` and swaying by `sway` (pixels at the tip; the foot stays put)
inline void blade(Img& im, int x, int by, int h, float lean, float sway, u32 body, u32 shade, u32 tip, bool two) {
    for (int k = 0; k < h; k++) {
        const float t = (k + 1.f) / h;
        const int px = x + (int)lroundf(lean * t + sway * t * t);
        const int y = by - k;
        im.set(px, y, k == h - 1 ? tip : body);
        if (two && k >= 1 && k < h - 1) im.set(px + 1, y, shade);
    }
}
// a small lit block of stone / pebble: lit top and left, dark bottom and right, corners cut
inline void pebble(Img& im, int x, int y, int w, int h, const Tri& t) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            if ((i == 0 || i == w - 1) && (j == 0 || j == h - 1) && w >= 3 && h >= 2) continue;
            u32 c = t.mid;
            if (j == 0 || (i == 0 && h > 1)) c = t.light;
            else if (j == h - 1 || i == w - 1) c = t.dark;
            im.set(x + i, y + j, c);
        }
}
inline float swayAt(int frame, float ph) { return sinf(frame * 6.2832f / FD_FRAMES + ph); }

// where the swamp skirt's puddle lies (shared by the back layer that paints it and the front layer that glints on it)
struct Puddle { float cx, cy, rx, ry; bool on; };
inline Puddle puddleOf(int cls, int var, int H) {
    Puddle p{};
    p.on = cls >= 1;
    const float side = var ? 1.f : -1.f;
    p.cx = canvasW(cls) * 0.5f + side * CLS_W[cls] * 0.30f;
    p.cy = (float)H - 3.f;  // (the front layer's H is smaller than the back's: each layer calls this with its own H and the pool lies 1-3 px below the foot line in both)
    p.rx = 2.6f + cls * 0.9f;
    p.ry = 1.3f + cls * 0.18f;
    return p;
}

// ---- palettes
namespace pal {
constexpr Tri SW_MUD{HEX(0x241d15), HEX(0x372b1e), HEX(0x4b3b28)};
constexpr Tri SW_MOSS{HEX(0x2b4222), HEX(0x40602d), HEX(0x62863f)};
constexpr Tri SW_WATER{HEX(0x182627), HEX(0x25393a), HEX(0x3d5a55)};
constexpr u32 SW_GLINT = HEX(0xa6cdbf), SW_REED_B = HEX(0x4f7230), SW_REED_S = HEX(0x33491f), SW_REED_T = HEX(0x93b552), SW_HEAD = HEX(0x6a4528), SW_HEAD_D = HEX(0x432a17);
constexpr Tri SD_DRIFT{HEX(0xa68d5a), HEX(0xdcc58e), HEX(0xf4e3b2)};
constexpr Tri SD_SHADE{HEX(0x9a8250), HEX(0xbfa36e), HEX(0xdcc58e)};
constexpr Tri SD_PEB{HEX(0x54463a), HEX(0x84735c), HEX(0xb6a587)};
constexpr u32 SD_TUFT_D = HEX(0x80753a), SD_TUFT_M = HEX(0xb3a559), SD_TUFT_L = HEX(0xe3d898), SD_STREAK = HEX(0xf8ecc6);
constexpr Tri FO_EARTH{HEX(0x33261a), HEX(0x4a3824), HEX(0x634a30)};
constexpr Tri FO_MOSS{HEX(0x2b5a27), HEX(0x42793a), HEX(0x66a04a)};
constexpr Tri FO_GRASS{HEX(0x286830), HEX(0x4a963c), HEX(0x7cc450)};
constexpr Tri FO_FERN{HEX(0x205428), HEX(0x388a3a), HEX(0x66b84a)};
constexpr Tri FO_LEAF{HEX(0x8c4a1c), HEX(0xb86a24), HEX(0xdc9a3a)};
constexpr Tri CR_FROST{HEX(0xa9bbd6), HEX(0xdbe6f2), HEX(0xf6f9fd)};
constexpr Tri CR_ICE{HEX(0x3a78a8), HEX(0x7fd6e8), HEX(0xcbf7fc)};
constexpr Tri CR_TUFT{HEX(0x2a626c), HEX(0x7fa8b8), HEX(0xdbe8f0)};
constexpr Tri RG_SOOT{HEX(0x120e0b), HEX(0x201912), HEX(0x30261b)};
constexpr Tri RG_STONE{HEX(0x45423e), HEX(0x76726b), HEX(0xaaa59a)};
}  // namespace pal

// ===================================================================================================================================== back layers
inline Img mkBack(int theme, int cls, int var) {
    const int W = canvasW(cls), H = backH(cls);
    Img im(W, H);
    const float cx = W * 0.5f, hs = CLS_W[cls] * 0.5f + 3.f, cy = H - 5.f;
    const uint32_t sd = 4100u + theme * 131u + cls * 17u + var * 5u;
    Rng g(sd);
    switch (theme) {
        case FT_SWAMP: {
            patch(im, cx, cy, hs + 1.5f, 4.4f + cls * 0.6f, sd, pal::SW_MUD, 0.7f);
            // moss laid over the mud in a couple of lobes, never a ring
            for (int i = 0; i < 2 + cls / 2; i++) {
                const float mx = cx + (g.f() * 2.f - 1.f) * hs * 0.85f;
                patch(im, mx, cy + 1.6f, 2.8f + g.f() * 2.2f + cls * 0.4f, 1.9f + cls * 0.25f, sd + 9u + i * 3u, pal::SW_MOSS, 0.5f);
            }
            const Puddle pd = puddleOf(cls, var, H);
            if (pd.on) patch(im, pd.cx, pd.cy, pd.rx, pd.ry, sd + 77u, pal::SW_WATER, 0.25f);
            tidy(im);
        } break;
        case FT_SAND: {
            // the drift: a bank on the lee side, longer than the object is wide, lit top-left with a darker contact under the foot
            const float dx = 2.f;
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++) {
                    float ex = (x + 0.5f - (cx + dx)) / (hs - 1.f + cls * 0.15f), ey = (y + 0.5f - cy) / (4.6f + cls * 0.65f);
                    float d = sqrtf(ex * ex + ey * ey) + (vnoise(x / 3.4f, y / 2.3f, sd) - 0.5f) * 0.5f * 4.5f / sqrtf((hs - 1.f) * 4.6f);
                    // the tail: the bank thins out downwind (to the right) into a narrow ridge
                    const float tx = (x + 0.5f - (cx + hs * 0.8f + 2.f)) / (3.5f + cls * 0.4f), ty = (y + 0.5f - (cy + 0.8f)) / 1.5f;
                    const float dt = sqrtf(tx * tx + ty * ty) + (vnoise(x / 2.8f, y / 2.f, sd + 5u) - 0.5f) * 0.4f;
                    if (d > 1.f && dt > 1.f) continue;
                    u32 c = pal::SD_DRIFT.mid;
                    const float lit = (-ex * 0.55f - ey * 0.85f);
                    if (lit > 0.28f) c = pal::SD_DRIFT.light;
                    else if (lit < -0.34f) c = pal::SD_SHADE.dark;
                    if (d < 0.5f && ey < 0.2f && std::fabs(ex + dx / (hs - 1.f)) < 0.75f) c = pal::SD_DRIFT.dark;  // the shade the object throws on the sand
                    im.set(x, y, c);
                }
            tidy(im);
            // pebbles lying on the bank, each a lit block
            const int np = 2 + cls / 2 + var;
            for (int i = 0; i < np; i++) {
                const float a = g.range(0.2f, 2.9f);
                const int px = (int)lroundf(cx + cosf(a) * hs * 1.05f * (a < 1.57f ? 1.f : -1.f) * g.range(0.5f, 1.f)), py = (int)lroundf(cy + 1.5f + g.f() * (2.2f + cls * 0.3f));
                pebble(im, std::min(W - 6, std::max(3, px)), py, g.irange(2, 3 + (cls > 2)), 2, pal::SD_PEB);
            }
        } break;
        case FT_FOREST: {
            patch(im, cx, cy, hs + 1.f, 4.3f + cls * 0.55f, sd, pal::FO_EARTH, 0.65f);
            for (int i = 0; i < 1 + cls / 2; i++) {  // moss on the earth
                const float mx = cx + (g.f() * 2.f - 1.f) * hs * 0.8f;
                patch(im, mx, cy + 1.4f, 2.6f + g.f() * 2.f + cls * 0.4f, 1.8f + cls * 0.25f, sd + 11u + i * 5u, pal::FO_MOSS, 0.5f);
            }
            tidy(im);
            for (int i = 0; i < 2 + cls; i++) {  // fallen leaves: a pair of lit and shaded pixels, in the usual three autumn tones
                const int lx = (int)lroundf(cx + (g.f() * 2.f - 1.f) * hs * 0.95f), ly = (int)lroundf(cy + 0.8f + g.f() * (2.6f + cls * 0.3f));
                const int ok = g.irange(0, 2);
                if (!solid(im, lx, ly)) continue;
                im.set(lx, ly, ok == 0 ? pal::FO_LEAF.light : ok == 1 ? pal::FO_LEAF.mid : pal::FO_LEAF.dark);
                im.set(lx + 1, ly, ok == 0 ? pal::FO_LEAF.mid : pal::FO_LEAF.dark);
            }
        } break;
        case FT_CRYSTAL: {
            patch(im, cx, cy, hs + 1.f, 4.2f + cls * 0.55f, sd, pal::CR_FROST, 0.65f);
            patch(im, cx - 1.f, cy + 1.6f, hs * 0.5f, 2.2f + cls * 0.35f, sd + 3u, Tri{HEX(0x6fb7d2), HEX(0x9fdcea), HEX(0xcbf0f6)}, 0.9f);  // a sheen of ice under the shards
            tidy(im);
        } break;
        case FT_RING: {
            patch(im, cx, cy, CLS_W[cls] * 0.5f + 4.f, 5.2f + cls * 0.6f, sd, pal::RG_SOOT, 0.35f);  // the burnt ground: soot, a little wider than the ring, with a few ash-grey flecks
            tidy(im);
            for (int i = 0; i < 3 + cls; i++) {
                const int ax = (int)lroundf(cx + (g.f() * 2.f - 1.f) * hs * 0.8f), ay = (int)lroundf(cy + (g.f() * 2.f - 1.f) * 2.f);
                if (solid(im, ax, ay) && solid(im, ax + 1, ay)) { im.set(ax, ay, HEX(0x4a4036)); im.set(ax + 1, ay, HEX(0x3a3128)); }
            }
            // the stones on the far side of the fire: behind it, so they are in the back layer
            const int n = 8 + cls * 2;
            Rng gs(4100u + FT_RING * 131u + cls * 17u + var * 5u + 600u);  // (the front layer seeds the same, to draw the near half)
            for (int i = 0; i < n; i++) {
                const float a = i * 6.2832f / n + gs.range(-0.08f, 0.08f);
                const int sw = 4 + gs.irange(0, 1), sh = 3;
                if (sinf(a) > 0.15f) continue;
                pebble(im, (int)lroundf(cx + cosf(a) * (CLS_W[cls] * 0.5f + 1.f)) - sw / 2, (int)lroundf(cy + sinf(a) * (3.6f + cls * 0.55f)) - sh / 2, sw, sh, pal::RG_STONE);
            }
        } break;
    }
    return im;
}

// ==================================================================================================================================== front layers
inline void frontTuft(Img& im, Rng& g, int x, int by, int hgt, const Tri& t, float sw, bool tall) {
    const int blades = 2 + (tall ? 1 : 0);
    const float ph = g.f() * 6.2832f;
    for (int b = 0; b < blades; b++) {
        const int off = b - blades / 2;
        const int bh = std::max(3, hgt - (b == blades / 2 ? 0 : 1 + g.irange(0, 1)));
        const float lean = (b - (blades - 1) * 0.5f) * 0.9f + (g.f() - 0.5f);
        const float s = sw * (0.6f + 0.4f * sinf(ph));
        blade(im, x + off, by, bh, lean, s, b == 1 ? t.mid : (b == 0 ? t.dark : t.mid), t.dark, t.light, false);
    }
}
inline Img mkFront(int theme, int cls, int var, int frame) {
    const int W = canvasW(cls), H = frontH(cls);
    Img im(W, H);
    const float cx = W * 0.5f, hs = CLS_W[cls] * 0.5f + 2.f;
    const uint32_t sd = 5200u + theme * 137u + cls * 19u + var * 7u;
    Rng g(sd);
    const int by0 = H - FRONT_DY;  // the foot line of the tufts: 1 px below the object's foot line
    auto spotX = [&](int i, int n) {  // spread across the width, a little more at the sides than in the middle
        const float u = (i + 0.5f) / n * 2.f - 1.f;
        return (int)lroundf(cx + (u < 0 ? -1.f : 1.f) * (0.30f + 0.70f * std::fabs(u)) * hs + (g.f() - 0.5f) * 2.f);
    };
    switch (theme) {
        case FT_SWAMP: {
            const int n = 2 + cls + var;
            for (int i = 0; i < n; i++) {
                const int x = spotX(i, n), by = by0 - g.irange(0, 1);
                const bool reed = g.chance(0.58f) || cls == 0;
                const float ph = g.f() * 6.2832f;
                if (reed) {
                    const int stalks = 2 + g.irange(0, 1);
                    const bool head = g.chance(0.3f);
                    const int baseH = std::min(H - 3, 6 + cls + g.irange(0, 4));
                    for (int s = 0; s < stalks; s++) {
                        const int h = baseH - s * (1 + g.irange(0, 1));
                        const float lean = (s - (stalks - 1) * 0.5f) * 1.8f + (x < cx ? -1.f : 1.f);  // arch outwards
                        const float sw = swayAt(frame, ph + s * 0.5f) * (0.9f + cls * 0.12f) + (x < cx ? -1.f : 1.f) * (s + 1) * 0.4f;
                        blade(im, x + s - 1, by, std::max(4, h), lean, sw, pal::SW_REED_B, pal::SW_REED_S, pal::SW_REED_T, h >= 8);
                        if (head && s == 0) {  // a cattail head on the first stalk: a short brown cylinder on top
                            const int tx = x + s - 1 + (int)lroundf(lean + sw), ty = by - std::max(4, h);
                            im.set(tx, ty, pal::SW_HEAD); im.set(tx, ty - 1, pal::SW_HEAD); im.set(tx, ty - 2, pal::SW_HEAD_D);
                            im.set(tx + 1, ty, pal::SW_HEAD_D); im.set(tx + 1, ty - 1, pal::SW_HEAD_D);
                        }
                    }
                } else {  // a moss mound: a squat lump, lit on its upper left, dark at its right foot
                    const int mw = 4 + g.irange(0, 2) + cls / 2, mh = 2 + (mw > 5);
                    for (int j = 0; j < mh; j++) {
                        const int rowW = mw - (j == mh - 1 ? 2 : 0), x0 = x - rowW / 2;
                        for (int i2 = 0; i2 < rowW; i2++) {
                            u32 c = pal::SW_MOSS.mid;
                            if (j == mh - 1) c = i2 < rowW / 2 ? pal::SW_MOSS.light : pal::SW_MOSS.mid;
                            else if (j == 0 && i2 >= rowW - 2) c = pal::SW_MOSS.dark;
                            im.set(x0 + i2, by - j, c);
                        }
                    }
                }
            }
            if (var == 1 && cls >= 1) {  // two toadstools at the edge
                for (int k = 0; k < 2; k++) {
                    const int x = (int)lroundf(cx + (k ? 1.f : -1.f) * (hs - 1.5f - k)), by = by0;
                    im.set(x, by, HEX(0xd9cfae)); im.set(x, by - 1, HEX(0xd9cfae));
                    im.set(x - 1, by - 2, HEX(0xa3502f)); im.set(x, by - 2, HEX(0xc8734a)); im.set(x + 1, by - 2, HEX(0xa3502f));
                }
            }
            const Puddle pd = puddleOf(cls, var, H);
            if (pd.on) {  // a pale glint sliding across the puddle's top edge, and a ring that opens and fades on it now and then
                const float span = pd.rx * 2.f - 1.f;
                const int gx = (int)lroundf(pd.cx - pd.rx + 0.5f + fmodf((float)frame * span / (FD_FRAMES * 0.75f), span + 3.f)), gy = (int)lroundf(pd.cy - 0.2f);
                for (int k = 0; k < 2; k++)
                    if (std::fabs(gx + k - pd.cx) < pd.rx - 0.8f) im.set(gx + k, gy, pal::SW_GLINT);
                if (frame >= 5 && frame <= 8) {
                    const int rr = frame - 4;
                    for (int k = -rr; k <= rr; k += 2 * rr)
                        if (std::fabs((float)k) <= pd.rx - 1.f) im.set((int)lroundf(pd.cx) + k, (int)lroundf(pd.cy + 0.6f), pal::SW_WATER.light);
                }
            }
        } break;
        case FT_SAND: {
            const int n = 2 + cls + var;
            for (int i = 0; i < n; i++) {  // dry tufts: thin pale blades in fans, swaying a pixel
                const int x = spotX(i, n), by = by0 - g.irange(0, 1);
                const int hgt = std::min(H - 3, 5 + cls / 2 + g.irange(0, 3));
                const float sw = swayAt(frame, g.f() * 6.2832f) * 1.1f;
                const int blades = 3 + (g.f() < 0.5f) + (cls >= 3);
                for (int b = 0; b < blades; b++) {
                    const float lean = (b - (blades - 1) * 0.5f) * 1.2f;
                    blade(im, x, by, std::max(3, hgt - (b % 2)), lean, sw, b == 1 ? pal::SD_TUFT_M : pal::SD_TUFT_D, pal::SD_TUFT_D, pal::SD_TUFT_L, false);
                }
            }
            // sand blowing along the bank: a lit streak with a short tail, sliding downwind and wrapping
            for (int s2 = 0; s2 < 2; s2++) {
                const int row = H - 4 + s2 * 2;
                const int x0 = (int)(cx - hs) + (int)fmodf((float)frame * 2.4f * (1.f + s2 * 0.35f) + s2 * 9.f, hs * 2.f + 4.f);
                im.set(x0, row, pal::SD_STREAK); im.set(x0 - 1, row, pal::SD_DRIFT.light); im.set(x0 - 2, row, pal::SD_DRIFT.mid);
            }
        } break;
        case FT_FOREST: {
            const int n = 3 + cls * 3 / 2 + var;
            for (int i = 0; i < n; i++) {
                const int x = spotX(i, n), by = by0 - g.irange(0, 1);
                frontTuft(im, g, x, by, std::min(H - 3, 4 + cls / 2 + g.irange(0, 2)), pal::FO_GRASS, swayAt(frame, 0.f) * 1.1f, cls >= 2);
            }
            if (cls >= 1) {  // a fern frond or two at the sides: a long arch of leaflets
                for (int k = 0; k < (cls >= 3 ? 2 : 1); k++) {
                    const int side = (k + var) % 2 ? 1 : -1;
                    const int bx = (int)lroundf(cx + side * (hs * 0.8f - k * 3.f)), L = 5 + cls + g.irange(0, 2);
                    const float sw = swayAt(frame, 1.3f + k) * 0.9f;
                    for (int s = 0; s < L; s++) {
                        const float t = (s + 1.f) / L;
                        const int fx = bx + (int)lroundf(side * (t * 3.5f + t * t * 2.f) + sw * t * t), fy = by0 - (int)lroundf(t * (L * 0.8f) - t * t * L * 0.35f);
                        im.set(fx, fy, s > L - 3 ? pal::FO_FERN.light : pal::FO_FERN.mid);
                        if (s >= 1 && s < L - 1 && (s & 1)) {  // leaflets, alternating each side of the vein
                            im.set(fx, fy + 1, pal::FO_FERN.dark);
                            im.set(fx - side, fy - 1 + ((s >> 1) & 1), pal::FO_FERN.light);
                        }
                    }
                }
            }
            if (var == 1 && cls >= 1) {  // two little flowers on thin stems
                for (int k = 0; k < 2; k++) {
                    const int x = (int)lroundf(cx + (k ? 1.f : -1.f) * (hs * 0.45f + k * 2.f)), hgt = 4 + k;
                    const float sw = swayAt(frame, 2.f + k) * 0.7f;
                    blade(im, x, by0, hgt, 0.f, sw, pal::FO_FERN.mid, pal::FO_FERN.dark, pal::FO_FERN.mid, false);
                    const int tx = x + (int)lroundf(sw), ty = by0 - hgt;
                    const u32 pet = k ? HEX(0xf7f2e4) : HEX(0xf2c94c);
                    im.set(tx - 1, ty, pet); im.set(tx + 1, ty, pet); im.set(tx, ty - 1, pet); im.set(tx, ty, k ? HEX(0xe8a02a) : HEX(0xc2791c));
                }
            }
        } break;
        case FT_CRYSTAL: {
            const int shards = 3 + cls;
            for (int i = 0; i < shards; i++) {
                const int x = spotX(i, shards);
                const int hgt = 4 + g.irange(0, 3) + (i == shards / 2 ? 2 : 0), w = 2 + (hgt > 6);
                const int by = by0 - g.irange(0, 1);
                for (int j = 0; j < hgt; j++) {
                    const float t = (float)j / hgt;
                    const int rowW = t > 0.62f ? std::max(1, w - 1 - (t > 0.85f ? 1 : 0)) : w;
                    for (int k = 0; k < rowW; k++) {
                        u32 c = k < (rowW + 1) / 2 ? pal::CR_ICE.mid : pal::CR_ICE.dark;
                        if (k == 0 && rowW > 1 && j >= hgt / 2) c = pal::CR_ICE.light;  // the lit edge
                        if (j == hgt - 1) c = pal::CR_ICE.light;
                        im.set(x + k, by - j, c);
                    }
                }
            }
            const int nt = 2 + cls;
            for (int i = 0; i < nt; i++) {  // frosty tufts between the shards
                const int x = spotX(i, nt) + 1;
                frontTuft(im, g, x, by0, std::min(H - 3, 3 + cls / 2 + g.irange(0, 1)), pal::CR_TUFT, swayAt(frame, 0.7f) * 0.8f, false);
            }
            // sparkles: two shards in turn flash a small star
            for (int s2 = 0; s2 < 2; s2++) {
                const int k = frame - (s2 * 6 + 1);
                if (k < 0 || k > 3) continue;
                const int sx = (int)lroundf(cx + (s2 ? 1.f : -1.f) * hs * 0.35f), sy = by0 - 7 - s2 * 2;
                im.set(sx, sy, HEX(0xffffff));
                if (k == 1 || k == 2) { im.set(sx - 1, sy, HEX(0xdff7fc)); im.set(sx + 1, sy, HEX(0xdff7fc)); im.set(sx, sy - 1, HEX(0xdff7fc)); im.set(sx, sy + 1, HEX(0xdff7fc)); }
            }
        } break;
        case FT_RING: {
            const int n = 8 + cls * 2;
            const float cy = H - 1.f - FRONT_DY;  // the object's foot line
            Rng gs(4100u + FT_RING * 131u + cls * 17u + var * 5u + 600u);  // the back layer's seed: the same stones, the near half drawn here
            for (int i = 0; i < n; i++) {
                const float a = i * 6.2832f / n + gs.range(-0.08f, 0.08f);
                const int sw = 4 + gs.irange(0, 1), sh = 3;
                if (sinf(a) <= 0.15f) continue;  // the far stones are in the back layer
                const int sx = (int)lroundf(cx + cosf(a) * (CLS_W[cls] * 0.5f + 1.f)) - sw / 2, sy = (int)lroundf(cy + sinf(a) * (3.6f + cls * 0.55f)) - sh / 2;
                pebble(im, sx, sy, sw, sh, pal::RG_STONE);
                // an ember glow on the lit top edge of the near stones, flickering
                if (n01(i, frame, sd) > 0.55f) im.set(sx + sw / 2, sy, (frame + i) % 3 == 0 ? HEX(0xffc24a) : HEX(0xff7a2a));
            }
        } break;
    }
    return im;
}

}  // namespace fd
