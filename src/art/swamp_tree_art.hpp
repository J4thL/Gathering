// swamp_tree_art.hpp - the swamp's trees, cell shaded: the bald cypress (both sizes, upright and leaning) and the drowned snag (the swamp's dead tree).
//
// BALD CYPRESS   the crown is a stack of tiers, each a few sprays; a spray is a cluster of lobes, every lobe lit on its upper left in flat bands (a dark rim under it,
//                a pale lit top, drooping fringe tufts along the bottom edge), so the crown reads as clumps and not as noise. The trunk is long flowing bark plates with a
//                lit left edge, flaring into buttress roots that end ragged. The tiers sway in the wind (the upper ones further and later), the moss hangs in clumps and swings.
// SNAG           a weathered silver trunk with a hollow, a bracket fungus and a broken top; gnarled limbs that sway, hanging moss, a few twigs that tremble.
//
// Same sizes and anchors as the pictures they replace (cypress_art.hpp, and the dead spruce for the snag), so the crowding rules, the shadows and the stumps stay right.
// The old pictures are still built when WW_CLASSIC_TREES is defined.
#pragma once
#include "art/swamp_anim_art.hpp"

#ifdef WW_CLASSIC_TREES
constexpr bool SWAMP_NEW_TREES = false;  // (built with -DWW_CLASSIC_TREES: the swamp keeps its old cypresses and the dead spruce)
#else
constexpr bool SWAMP_NEW_TREES = true;
#endif

namespace swlm {

// ================================================================ bald cypress
namespace cy {

using cypress::BARK;
using cypress::MOSS;
using cypress::NEEDLE;

struct Layers {
    int w = 0, h = 0, ax = 0, ay = 0, nt = 0;
    Img tier[5];       // each tier's sprays, on a full-size canvas (so that it can be shifted whole, or sheared)
    int top[5], bot[5];
    Img trunk, roots;  // the trunk (stands behind the sprays) and the buttress roots (in front of it)
    std::vector<int> mossX;
    float S = 1.f;
};

// one spray: a cluster of 3-4 lobes; each lobe is lit from its own upper left, so the spray is bumpy and flat shaded; a dark rim under it and drooping tufts
inline void spray(Img& im, float cx, float cy, float rx, float ry, int tier, unsigned seed) {
    struct Lobe { float x, y, rx, ry, bias; } L[5];
    const int n = rx > 7.5f ? 4 : 3;
    for (int i = 0; i < n; i++) {
        const float u = n == 1 ? 0.f : (float)i / (float)(n - 1) * 2.f - 1.f;
        L[i].x = cx + u * rx * 0.60f;
        L[i].y = cy - ry * 0.24f * (1.f - std::fabs(u)) + (hf(i, tier, seed) - 0.5f) * ry * 0.45f;
        L[i].rx = rx * (0.50f + 0.12f * hf(i, 1, seed));
        L[i].ry = ry * (0.80f + 0.22f * hf(i, 2, seed));
        L[i].bias = (hf(i, 3, seed) - 0.5f) * 0.26f;
    }
    const int x0 = (int)floorf(cx - rx * 1.2f), x1 = (int)ceilf(cx + rx * 1.2f), y0 = (int)floorf(cy - ry * 1.4f), y1 = (int)ceilf(cy + ry * 1.5f);
    std::vector<int> low((size_t)(x1 - x0 + 1), -1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            int best = -1;
            float bd = 2.f, bnx = 0, bny = 0;
            for (int i = 0; i < n; i++) {
                const float nx = (x + 0.5f - L[i].x) / L[i].rx, ny = (y + 0.5f - L[i].y) / L[i].ry, d = nx * nx + ny * ny;
                if (d <= 1.f && d < bd) { best = i; bd = d; bnx = nx; bny = ny; }
            }
            if (best < 0) continue;
            const float gx = (x + 0.5f - cx) / rx, gy = (y + 0.5f - cy) / ry;
            float l = 0.54f - 0.46f * bnx - 0.64f * bny + L[best].bias - 0.12f * gx - 0.16f * gy + 0.03f * (float)tier;
            int k = l < 0.20f ? 0 : l < 0.42f ? 1 : l < 0.66f ? 2 : l < 0.88f ? 3 : 4;
            // the sprig rows: short dark dashes across the lit and middle tones, in a brick pattern (they are 2 px long, so they never stand alone)
            if ((k == 2 || k == 3) && (y & 1) == 0 && ((x + 3 * (y >> 1)) % 7) < 2 && hf((x + 3 * (y >> 1)) / 7, y >> 1, seed + 5u) < 0.62f) k--;
            im.set(x, y, NEEDLE[k]);
            low[(size_t)(x - x0)] = std::max(low[(size_t)(x - x0)], y);
        }
    // the dark rim under the spray and the drooping tufts (2-3 px, joined to the rim, so they are never lone)
    const unsigned ph = hsh(tier, 7, seed) % 3u;
    for (int x = x0; x <= x1; x++) {
        const int by = low[(size_t)(x - x0)];
        if (by < 0) continue;
        im.set(x, by, NEEDLE[0]);
        if (cA(im.get(x, by - 1)) && im.get(x, by - 1) != NEEDLE[0]) im.set(x, by - 1, NEEDLE[1]);
        if ((unsigned)(x + (int)ph) % 3u == 0u && hf(x, tier, seed + 8u) < 0.78f) {
            const int len = 2 + (hf(x, 3, seed + 9u) < 0.45f ? 1 : 0);
            for (int j = 1; j <= len; j++)
                if (!cA(im.get(x, by + j))) im.set(x, by + j, j == len ? NEEDLE[0] : NEEDLE[1]);
        }
    }
}

// a stick of branch from (x0,y0) to (x1,y1), 2 px thick: lit above, dark below
inline void bough(Img& im, float x0, float y0, float x1, float y1, float arch, unsigned seed) {
    const int steps = (int)(hypotf(x1 - x0, y1 - y0) * 1.5f) + 1;
    for (int k = 0; k <= steps; k++) {
        const float f = (float)k / (float)steps;
        const int x = (int)floorf(x0 + (x1 - x0) * f), y = (int)floorf(y0 + (y1 - y0) * f - arch * sinf(f * 3.14159f));
        im.set(x, y, BARK[2]);
        im.set(x, y + 1, BARK[0]);
        (void)seed;
    }
}

inline Layers build(int size, int look) {
    using cypress::dim;
    const cypress::Dim D = dim(size);
    Layers B;
    B.w = D.w; B.h = D.h; B.ax = D.ax; B.ay = D.ay;
    const unsigned seed = 0x5c1d9u + (unsigned)size * 977u + (unsigned)look * 131u;
    const float S = size == 0 ? 0.88f : 0.62f;
    B.S = S;
    const float lean = look == 1 ? 3.0f * S : 0.f;
    const int trunkTop = D.ay - (int)(68 * S);
    const float baseHalf = size == 0 ? 4.6f : 3.3f, topHalf = size == 0 ? 2.2f : 1.7f;
    auto trunkX = [&](int y) {
        const float t = (float)(D.ay - y) / (float)(D.ay - trunkTop);
        return (float)D.ax + lean * t * t;
    };
    struct Tier { float dy, half; int n; float rx, ry; };
    const float cb = D.ay - 40.f * S;
    const float W = size == 0 ? 1.f : 0.86f;  // (the young tree is narrower: its crown must fit its picture)
    const Tier tiers[5] = {{0.f, 21.f * S, 3, 9.6f * S, 4.5f * S}, {-10.f * S, 23.f * S, 3, 9.4f * S, 4.6f * S}, {-20.f * S, 20.f * S, 3, 8.6f * S, 4.5f * S}, {-30.f * S, 15.f * S, 2, 8.2f * S, 4.4f * S}, {-39.f * S, 8.5f * S, 2, 6.9f * S, 4.0f * S}};
    B.nt = size == 0 ? 5 : 4;
    for (int t = 0; t < B.nt; t++) {
        Img& im = B.tier[t];
        im = Img(D.w, D.h);
        Img bg(D.w, D.h);  // the boughs under the sprays
        const Tier& T = tiers[t];
        for (int i = 0; i < T.n; i++) {
            float u = T.n == 1 ? 0.f : (float)i / (float)(T.n - 1) * 2.f - 1.f;
            u += (hf(i, t, seed + 11u) - 0.5f) * 0.3f;
            if (look == 1) u = u * 0.8f + (u > 0 ? 0.1f : 0.28f) * (hf(t, i, seed + 12u) < 0.5f ? 1.f : 0.6f);
            const float cx = trunkX((int)(cb + T.dy)) + u * T.half * W + (look == 1 ? 0.8f * S : 0.f);
            const float cy = cb + T.dy + (std::fabs(u) > 0.6f ? 2.6f * S : 0.f) + (hf(t, i, seed + 13u) - 0.5f) * 2.f;
            if (std::fabs(u) > 0.15f) bough(bg, trunkX((int)(cb + T.dy + 2)), cb + T.dy + 3.f * S, cx, cy, 1.4f, seed + (unsigned)i);
            spray(im, cx, cy, T.rx * W * (1.0f + 0.2f * hf(i, t, seed + 14u)), T.ry * 1.05f, t, seed + (unsigned)t * 17u + (unsigned)i * 5u);
        }
        if (t == 0)  // a pair of drooping side sprays below the first tier
            for (int s = -1; s <= 1; s += 2)
                spray(im, trunkX((int)cb) + s * (look == 1 && s < 0 ? 17.f : 23.f) * S * W, cb + 5.5f * S, 7.6f * S * W, 4.1f * S, 0, seed + 400u + (unsigned)(s + 2) * 3u);
        despeckle(im, 2);  // (the lobes' band edges leave single pixels: fold them into their neighbours)
        for (int y = 0; y < D.h; y++)
            for (int x = 0; x < D.w; x++)
                if (cA(bg.get(x, y)) && !cA(im.get(x, y))) im.set(x, y, bg.get(x, y));
        int tp = D.h, bt = 0;
        for (int y = 0; y < D.h; y++)
            for (int x = 0; x < D.w; x++)
                if (cA(im.get(x, y))) { tp = std::min(tp, y); bt = std::max(bt, y); }
        B.top[t] = tp; B.bot[t] = bt;
    }

    // ---- the trunk: long bark plates (their edges wander a little), lit left edge, dark right, a few cracks; it flares into the roots at its foot
    B.trunk = Img(D.w, D.h);
    for (int y = D.ay; y >= trunkTop; y--) {
        const float t = (float)(D.ay - y) / (float)(D.ay - trunkTop);
        const float fl = std::max(0.f, 1.f - (float)(D.ay - y) / (size == 0 ? 11.f : 8.f));
        const float half = topHalf + (baseHalf - topHalf) * (1.f - t) * (1.f - t) + fl * fl * (size == 0 ? 3.6f : 2.6f);
        const float cx = trunkX(y);
        const int xa = (int)floorf(cx - half + 0.5f), xb = (int)floorf(cx + half - 0.5f);
        for (int x = xa; x <= xb; x++) {
            const float u0 = (x + 0.5f - cx) / half;
            const float u = u0 + 0.16f * sinf((float)y * 0.23f + hf(x, 0, seed + 21u) * 0.f + seed * 0.001f);  // the plate edges wander
            int k = u < -0.5f ? 3 : u < -0.05f ? 2 : u < 0.42f ? 1 : 0;
            if (u0 < -0.45f && u0 > -0.72f) k = 4;                           // a lit band a little in from the edge
            if (u0 < -0.72f) k = 2;                                           // (the very edge turns away from the light)
            if (u0 > 0.2f && u0 < 0.34f) k = std::min(k + 1, 2);              // a rib of reflected light on the dark side
            if (hf((x - xa) / 2, y / 7, seed + 22u) < 0.12f && k > 0 && k < 4) k--;  // a plate that sits in shade: a block, not a speck
            if (y > D.ay - 2) k = std::min(k, 1);
            B.trunk.set(x, y, BARK[k]);
        }
        if (y > trunkTop + 4 && y < D.ay - 4 && hf(0, y / 3, seed + 23u) < 0.16f) {  // a crack: 3 px across the plates
            const int cxx = (int)floorf(cx + (hf(1, y, seed + 24u) - 0.5f) * half);
            for (int i = 0; i < 3; i++) if (cA(B.trunk.get(cxx + i, y))) B.trunk.set(cxx + i, y, BARK[0]);
        }
    }
    // ---- the buttress roots: rounded wedges reaching out over the ground, lit on top, ending ragged
    B.roots = Img(D.w, D.h);
    for (int s = -1; s <= 1; s += 2)
        for (int r = 0; r < 2; r++) {
            const float reach = (size == 0 ? 10.f : 7.5f) + r * (size == 0 ? 3.f : 2.2f) + hf(r, s + 2, seed + 31u) * 2.f;
            for (int i = 0; i <= (int)reach; i++) {
                const float f = (float)i / reach;
                const int x = (int)floorf(D.ax + s * (baseHalf + i) + 0.5f * s);
                const int thick = std::max(1, (int)lroundf((r == 0 ? 3.f : 2.f) * (1.f - f * 0.7f)));
                const int yb = D.ay - (r == 0 ? 0 : 0) - (int)floorf(f * (r == 0 ? 1.6f : 0.7f)) - (r == 1 && f > 0.4f ? 1 : 0) + (hf(i >> 1, s + 5, seed + 34u) < 0.25f ? 1 : 0);
                if (f > 0.5f && hf(i >> 1, r + s * 3, seed + 33u) < 0.30f) continue;  // gaps: the root dips under the mud and comes up again
                for (int j = 0; j < thick; j++) {
                    const int y = yb - j;
                    int k = j == thick - 1 ? (s < 0 ? 3 : 2) : j == 0 ? 0 : (s < 0 ? 2 : 1);
                    if (thick == 1) k = s < 0 ? 2 : 1;
                    B.roots.set(x, y, BARK[k]);
                }
                if (f > 0.55f && f < 0.85f && hf(i, r + s * 3, seed + 32u) < 0.5f) B.roots.set(x, yb + 1, BARK[0]);  // a ragged underside: a knob going down into the mud
            }
        }
    return B;
}

inline const Layers& layers(int size, int look) {
    static Layers cache[CYPRESS_SIZES][2];
    static bool built[CYPRESS_SIZES][2] = {};
    if (!built[size][look]) { cache[size][look] = build(size, look); built[size][look] = true; }
    return cache[size][look];
}

}  // namespace cy

// the picture of one size / look / frame: the crown's tiers swayed, the trunk and roots, an outline, and the moss swung to this frame
inline Img mkCypressFrame(int size, int look, int frame) {
    using namespace cy;
    const Layers& B = layers(size, look & 1);
    const float a = swAng(frame % CYPRESS_FRAMES, CYPRESS_FRAMES);
    Img im(B.w, B.h);
    for (int t = 0; t < B.nt; t++) {
        const float amp = (0.35f + 0.34f * (float)t) * (size == 0 ? 1.f : 0.75f);
        const float sw = sinf(a - 0.55f * (float)t);
        const int span = std::max(1, B.bot[t] - B.top[t]);
        for (int y = B.top[t]; y <= B.bot[t]; y++) {
            const float k = 1.f - 0.55f * (float)(y - B.top[t]) / (float)span;  // the top of a tier moves further than its underside
            const int dx = (int)lroundf(amp * sw * k);
            for (int x = 0; x < B.w; x++) {
                const u32 c = B.tier[t].get(x, y);
                if (cA(c)) im.set(x + dx, y, c);
            }
        }
    }
    for (int y = 0; y < B.h; y++)
        for (int x = 0; x < B.w; x++) {
            const u32 c = B.trunk.get(x, y);
            if (cA(c) && !cA(im.get(x, y))) im.set(x, y, c);
        }
    for (int y = 0; y < B.h; y++)
        for (int x = 0; x < B.w; x++) {
            const u32 c = B.roots.get(x, y);
            if (cA(c)) im.set(x, y, c);
        }
    {   // the outline: round the tree, not under it (the roots meet the water)
        Img o = im;
        for (int y = 0; y < B.h; y++)
            for (int x = 0; x < B.w; x++) {
                if (cA(im.get(x, y))) continue;
                if (cA(im.get(x - 1, y)) || cA(im.get(x + 1, y)) || cA(im.get(x, y - 1)) || (cA(im.get(x, y + 1)) && y < B.ay - 1)) o.set(x, y, OUTL);
            }
        im = o;
    }
    // the moss: clumps of 2-wide strands from the lowest needle of the crown, swinging in a wave that runs down them
    const float S = B.S;
    const unsigned seed = 0x9a3b1u + (unsigned)size * 71u + (unsigned)(look & 1) * 13u;
    const int nStr = (size == 0 ? 16 : 9) + ((look & 1) ? 4 : 0);
    for (int i = 0; i < nStr; i++) {
        const int x = 5 + (int)(hf(i, 1, seed + 41u) * (float)(B.w - 10));
        int y = -1;
        for (int yy = B.ay - (int)(26 * S); yy > (int)(B.ay - 80 * S); yy--) {
            const u32 c = im.get(x, yy);
            bool needle = false;
            for (int k = 0; k < 5; k++) needle = needle || c == NEEDLE[k];
            if (needle) { y = yy; break; }
        }
        if (y < 0 || y > B.ay - (int)(30 * S)) continue;
        const int len = (int)((8.f + hf(i, 2, seed + 42u) * 13.f) * (0.5f + 0.5f * S));
        const float ph = hf(i, 3, seed + 43u) * 6.2832f, amp = 0.8f + 0.06f * (float)len;
        const bool wide = hf(i, 4, seed + 44u) < 0.7f;
        for (int j = 0; j < len; j++) {
            const float t = (float)j / (float)len;
            const int dx = (int)lroundf(amp * sinf(a + ph - t * 0.9f) * t * t * 1.5f);
            const int px = x + dx, py = y + 1 + j;
            const bool two = wide && t < 0.74f;
            static const u32 MS[3] = {HEX(0xa3b093), HEX(0x7f9272), HEX(0x5e7259)};
            im.set(px, py, t > 0.78f ? MS[2] : MS[t < 0.22f ? 0 : 1]);                     // the lit left column (pale only at the top)
            if (two) im.set(px + 1, py, t < 0.4f ? MS[1] : MS[2]);                           // the shaded right column
            if (t < 0.45f && wide) im.set(px - 1, py, OUTL);                                  // a dark edge where it hangs over the crown, so it parts from it
        }
    }
    if (look >= 2) {
        Img m = im;
        for (int yy = 0; yy < im.h; yy++)
            for (int xx = 0; xx < im.w; xx++) m.set(im.w - 1 - xx, yy, im.get(xx, yy));
        return m;
    }
    return im;
}

// ================================================================ the drowned snag
constexpr int SNAG_W = 48, SNAG_H = 66, SNAG_AX = 24, SNAG_AY = 64;
constexpr int SNAG_LOOKS = 2;  // 1 is the mirror image of 0

namespace sn {
static const u32 WOOD[5] = {HEX(0x25211e), HEX(0x433d37), HEX(0x676055), HEX(0x8c8474), HEX(0xb4ac98)};  // weathered silver wood: dark ... lit
static const u32 MS[3] = {HEX(0xa3b093), HEX(0x7f9272), HEX(0x5e7259)};                                   // the moss (the cypress's, a little darker)
constexpr float GROUND = 62.f;
inline float cxAt(float y) { return (float)SNAG_AX + 1.6f * sinf((y - 18.f) * 0.085f); }

// a limb as a polyline from a root on the trunk: segment vectors and a radius that tapers; each segment swings a little more than the one before it
struct Limb { float x, y; int n; float dx[4], dy[4]; float r0, r1, amp, ph; };
inline const Limb* limbs(int& n) {
    static const Limb L[] = {
        {0, 0, 3, {-3, -4, -3, 0}, {-6, -5, -5, 0}, 2.3f, 0.8f, 0.07f, 0.0f},      // upper left, crooked up and out
        {0, 0, 3, {3, 4, 5, 0}, {-6, -4, -3, 0}, 2.1f, 0.8f, 0.08f, 1.9f},          // upper right
        {0, 0, 3, {-6, -5, -3, 0}, {-4, -1, 5, 0}, 2.1f, 0.8f, 0.09f, 3.6f},        // mid left: arches out, then droops
        {0, 0, 3, {6, 5, 3, 0}, {-3, -3, -5, 0}, 1.9f, 0.8f, 0.09f, 5.0f},          // mid right: reaches out and curls up
        {0, 0, 2, {1, -1, 0, 0}, {-5, -5, 0, 0}, 1.5f, 0.6f, 0.05f, 2.6f},         // the spike off the broken top
    };
    n = (int)(sizeof(L) / sizeof(L[0]));
    return L;
}
inline void rootOf(int i, float& x, float& y) {  // where each limb leaves the trunk
    static const float R[5][2] = {{-2.f, 30.f}, {2.f, 27.f}, {-3.f, 41.f}, {5.f, 48.f}, {-2.f, 14.f}};
    x = cxAt(R[i][1]) + R[i][0];
    y = R[i][1];
}

struct Pt { float x, y, dir; };
// the points of limb i at time a (a < 0: at rest)
inline int pts(int i, float a, Pt* out) {
    int nl;
    const Limb* L = limbs(nl);
    const Limb& l = L[i];
    float x, y;
    rootOf(i, x, y);
    out[0] = {x, y, atan2f(l.dy[0], l.dx[0])};
    for (int j = 0; j < l.n; j++) {
        const float phi = a < 0.f ? 0.f : l.amp * sinf(a + l.ph - 0.4f * (float)j) * (0.55f + 0.5f * (float)j);
        const float vx = l.dx[j], vy = l.dy[j];
        const float c = cosf(phi), s = sinf(phi);
        x += vx * c - vy * s;
        y += vx * s + vy * c;
        out[j + 1] = {x, y, atan2f(vy * c + vx * s, vx * c - vy * s)};
    }
    return l.n + 1;
}
inline void disc3(Img& im, float x, float y, float r) {
    disc(im, x, y, r, WOOD[1]);
    if (r > 1.1f) disc(im, x - 0.3f, y - 0.4f, r - 0.8f, WOOD[2]);
    if (r > 1.7f) disc(im, x - 0.7f, y - 0.8f, r - 1.5f, WOOD[3]);
}
inline void drawLimb(Img& im, int i, float a) {
    int nl;
    const Limb* L = limbs(nl);
    Pt p[6];
    const int n = pts(i, a, p);
    float total = 0;
    for (int j = 1; j < n; j++) total += hypotf(p[j].x - p[j - 1].x, p[j].y - p[j - 1].y);
    float run = 0;
    for (int j = 1; j < n; j++) {
        const float len = hypotf(p[j].x - p[j - 1].x, p[j].y - p[j - 1].y);
        const int steps = (int)(len * 1.8f) + 1;
        for (int k = 0; k <= steps; k++) {
            const float f = (float)k / (float)steps, t = (run + len * f) / total;
            disc3(im, p[j - 1].x + (p[j].x - p[j - 1].x) * f, p[j - 1].y + (p[j].y - p[j - 1].y) * f, L[i].r0 + (L[i].r1 - L[i].r0) * t);
        }
        run += len;
    }
}
inline void line1(Img& im, float x0, float y0, float x1, float y1, u32 c) {
    const int steps = (int)(hypotf(x1 - x0, y1 - y0) * 1.6f) + 1;
    for (int k = 0; k <= steps; k++) {
        const float f = (float)k / (float)steps;
        im.set((int)floorf(x0 + (x1 - x0) * f), (int)floorf(y0 + (y1 - y0) * f), c);
    }
}

inline Img mkBase() {
    Img im(SNAG_W, SNAG_H);
    const unsigned seed = 0x5a9e3u;
    const int top = 12;
    for (int y = top; y <= (int)GROUND; y++) {
        const float flare = y > 52 ? (float)(y - 52) * 0.62f : 0.f;
        const float hw = 3.5f + (float)(y - 20) * 0.05f + 0.9f * sinf((float)y * 0.3f) + flare + (y < 24 ? -0.6f : 0.f);
        const float c = cxAt((float)y);
        for (int x = (int)floorf(c - hw); x <= (int)floorf(c + hw); x++) {
            const float dx = (float)x + 0.5f - c;
            const int ty = (dx < -0.5f ? 12 : 19) + (std::fabs(dx) > 2.f ? 3 : 0) + ((x & 1) ? 0 : 1);  // the broken top: two stubs, jagged
            if (y < ty) continue;
            const float u0 = dx / hw;
            const float u = u0 + 0.17f * sinf((float)y * 0.21f + 1.3f);
            int k = u < -0.5f ? 3 : u < -0.05f ? 2 : u < 0.42f ? 1 : 0;
            if (u0 < -0.45f && u0 > -0.72f) k = 4;
            if (u0 < -0.72f) k = 2;
            if (u0 > 0.2f && u0 < 0.34f) k = std::min(k + 1, 2);
            if (hf((x - (int)floorf(c - hw)) / 2, y / 6, seed + 3u) < 0.14f && k > 0 && k < 4) k--;
            if (y > (int)GROUND - 1) k = std::min(k, 1);
            im.set(x, y, WOOD[k]);
        }
        if (y > 26 && y < 56 && hf(0, y / 3, seed + 5u) < 0.18f) {  // a crack
            const int xx = (int)floorf(c + (hf(1, y, seed + 6u) - 0.5f) * hw);
            for (int i = 0; i < 3; i++) if (cA(im.get(xx + i, y))) im.set(xx + i, y, WOOD[0]);
        }
    }
    // roots: four, creeping out over the ground
    for (int r = 0; r < 4; r++) {
        const float sd = r < 2 ? -1.f : 1.f, len = 8.f + 5.f * hf(r, 2, seed + 7u), c = cxAt(GROUND);
        const int steps = (int)(len * 1.6f);
        for (int k = 0; k <= steps; k++) {
            const float f = (float)k / (float)steps;
            disc3(im, c + sd * (4.f + len * f), GROUND - 2.f + f * (2.4f + (r & 1)) + 0.8f * sinf(f * 3.1f), 2.6f * (1.f - f) + 0.9f);
        }
    }
    // the hollow, with a lit rim on its left and the bark's dark on its right
    {
        const float hx = cxAt(42.f) - 0.5f, hy = 42.f;
        for (int y = (int)hy - 6; y <= (int)hy + 6; y++)
            for (int x = (int)hx - 5; x <= (int)hx + 5; x++) {
                const float nx = ((float)x + 0.5f - hx) / 2.7f, ny = ((float)y + 0.5f - hy) / 4.6f, d = nx * nx + ny * ny;
                if (!cA(im.get(x, y))) continue;
                if (d <= 1.f) im.set(x, y, nx > 0.3f ? HEX(0x1a1513) : HEX(0x100d0c));
                else if (d <= 1.9f) im.set(x, y, nx < 0.f ? WOOD[4] : WOOD[0]);
            }
        for (int k = 0; k < 2; k++) {  // two small knot-holes
            const float kx = cxAt(30.f + 16.f * (float)k) + (k ? 3.f : -2.5f), ky = 30.f + 17.f * (float)k + (k ? 1.f : 0.f);
            im.rect((int)kx, (int)ky, 2, 2, HEX(0x100d0c));
            im.set((int)kx - 1, (int)ky, WOOD[4]);
            im.set((int)kx - 1, (int)ky + 1, WOOD[3]);
        }
    }
    // bracket fungi: a pale shelf with a lit top and a dark underside, on the right of the trunk and a small one on the left
    auto bracket = [&](int x0, int y0, int w, int dir) {
        for (int i = 0; i < w; i++) {
            const int x = x0 + dir * i, thick = i > w - 3 ? 1 : 2;
            im.set(x, y0, i < w - 1 ? HEX(0xe6dbb4) : HEX(0xc8b98e));   // the lit top
            if (thick > 1) im.set(x, y0 + 1, HEX(0xb7a87c));
            im.set(x, y0 + thick, HEX(0x5c5038));                       // the dark underside
        }
    };
    bracket((int)floorf(cxAt(32.f) + 3.9f), 32, 7, 1);
    bracket((int)floorf(cxAt(50.f) - 4.9f), 50, 5, -1);
    despeckle(im, 1);
    outline(im, OUTL);
    skirt(im, (float)SNAG_AX, GROUND + 1.f, 10.5f, 2.4f, seed + 200u, 0.6f, false);
    return im;
}
}  // namespace sn

// one frame of the snag (look 1 is look 0 mirrored)
inline Img mkSnagFrame(int look, int f) {
    using namespace sn;
    static Img base;
    static bool built = false;
    if (!built) { base = mkBase(); built = true; }
    const float a = swAng(f);
    Img over(SNAG_W, SNAG_H), fx(SNAG_W, SNAG_H);
    int nl;
    limbs(nl);
    for (int i = 0; i < nl; i++) {
        drawLimb(over, i, a);
        Pt p[6];
        const int n = pts(i, a, p);
        // twigs: a fork off two segments, thin and dark, that tremble a little more than the limb
        const float tr = 0.14f * sinf(2.f * a + (float)i * 1.7f);
        for (int j = 2; j < n; j++) {
            const float d = p[j].dir + ((i + j) & 1 ? 0.75f : -0.75f) + tr, len = (j == n - 1 ? 5.f : 4.f) + (float)((i + j) % 2);
            line1(fx, p[j - 1].x, p[j - 1].y, p[j - 1].x + cosf(d) * len, p[j - 1].y + sinf(d) * len, WOOD[1] | 0xFF000000u);
            if (len > 4.5f) {
                const float d2 = d + 0.6f;
                line1(fx, p[j - 1].x + cosf(d) * 2.f, p[j - 1].y + sinf(d) * 2.f, p[j - 1].x + cosf(d2) * 4.5f + cosf(d) * 1.f, p[j - 1].y + sinf(d2) * 4.5f + sinf(d), WOOD[1] | 0xFF000000u);
            }
        }
        // hanging moss from the middle of each limb but the spike
        if (i < 4 && i != 1) {
            for (int s = 0; s < 1; s++) {
                const Pt& q = p[2 + s];
                const int len = 6 + (int)(hf(i, s, 0x71u) * 6.f) + (i == 2 ? 3 : 0), x0 = (int)floorf(q.x), y0 = (int)floorf(q.y) + 2;
                const float ph = hf(i, s + 3, 0x72u) * 6.f;
                for (int j = 0; j < len; j++) {
                    const float t = (float)j / (float)len;
                    const int dx = (int)lroundf(1.8f * sinf(a + ph - t * 0.9f) * t * t * 1.5f + 0.7f * sinf(a + ph) * t);
                    const bool two = t < 0.7f;
                    fx.set(x0 + dx, y0 + j, (t > 0.8f ? MS[2] : MS[t < 0.25f ? 0 : 1]) | 0xFF000000u);
                    if (two) fx.set(x0 + dx + 1, y0 + j, (t < 0.4f ? MS[1] : MS[2]) | 0xFF000000u);
                    if (t < 0.4f) fx.set(x0 + dx - 1, y0 + j, OUTL | 0xFF000000u);
                }
            }
        }
    }
    Img r = composeFrame(base, nullptr, &over, &fx);
    if (look == 1) {
        Img m = r;
        for (int y = 0; y < r.h; y++)
            for (int x = 0; x < r.w; x++) m.set(r.w - 1 - x, y, r.get(x, y));
        return m;
    }
    return r;
}

}  // namespace swlm
