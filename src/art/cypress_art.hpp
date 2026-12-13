// cypress_art.hpp - the swamp's bald cypress: a tall trunk that flares into buttress roots, a flat-topped crown of feathery needles in layers, and
// grey Spanish moss hanging from the crown's lower edge.
//
// Two sizes (0 = the old tall one, 1 = a younger, narrower one) and four looks each (0 = upright, 1 = leaning, with a lopsided crown and more moss, 2 and 3 =
// the same two mirrored, which is what the shadow table and the renderer pick by position).
// The trunk and crown are painted once per size and look (they never move); only the moss strands change from frame to frame, so a tree sways its moss
// and stands still otherwise. Plus three cypress knees (the little woody cones that rise round the foot of the tree, in the water and on the bank).
// Painted in code with no random numbers beyond a fixed hash, so every run gives the same pictures; the colours are olive and bark grey to sit with the
// swamp's tinted grass and murk.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "core/gfx.hpp"

constexpr int CYPRESS_SIZES = 2;
constexpr int CYPRESS_LOOKS = 4;  // 0 upright, 1 leaning, 2 and 3 their mirror images
constexpr int CYPRESS_FRAMES = 8;
constexpr float CYPRESS_FPS = 3.6f;
constexpr int CYPRESS_KNEES = 3;

namespace cypress {

constexpr u32 OUTL = HEX(0x1a2117);
constexpr u32 BARK[5] = {HEX(0x2b251f), HEX(0x41392f), HEX(0x5a5043), HEX(0x756957), HEX(0x8e8068)};  // shade ... lit
constexpr u32 NEEDLE[5] = {HEX(0x19291f), HEX(0x263d29), HEX(0x365236), HEX(0x4d6b44), HEX(0x6a8654)};  // dark ... sunlit tips: olive, a little grey, like the swamp's grass
constexpr u32 RUST = HEX(0x6f6238);                                                                  // the odd dry tuft
constexpr u32 MOSS[3] = {HEX(0xb4bea6), HEX(0x93a285), HEX(0x73826a)};

inline unsigned hsh(int a, int b, unsigned s) {
    unsigned h = s ^ ((unsigned)a * 374761393u) ^ ((unsigned)b * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hf(int a, int b, unsigned s) { return (float)(hsh(a, b, s) & 0xffffu) / 65535.f; }

struct Dim { int w, h, ax, ay; };
inline Dim dim(int size) { return size == 0 ? Dim{62, 84, 31, 82} : Dim{42, 58, 21, 56}; }

struct Strand { int x, y, len; float ph; int thick; };

struct Base {
    Img img;
    std::vector<Strand> moss;
};

// one clump of needles: an ellipse lit from the upper left, ragged along its lower edge, with a dark under-rim so that the layers read apart
inline void pad(Img& im, float cx, float cy, float rx, float ry, int tier, unsigned seed) {
    const int x0 = (int)floorf(cx - rx - 1), x1 = (int)ceilf(cx + rx + 1), y0 = (int)floorf(cy - ry - 1), y1 = (int)ceilf(cy + ry + 1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const float nx = (x + 0.5f - cx) / rx, ny = (y + 0.5f - cy) / ry;
            const float d = nx * nx + ny * ny;
            if (d > 1.f) continue;
            if (ny > 0.55f && hf(x, y, seed + 3u) < 0.30f + 0.3f * ny) continue;  // ragged underside: needles hang in tufts
            float l = 0.55f - 0.42f * nx - 0.62f * ny + 0.07f * tier + (hf(x >> 1, y >> 1, seed) - 0.5f) * 0.55f;  // top-left lit, in 2 x 2 clumps
            int k = l < 0.12f ? 0 : l < 0.38f ? 1 : l < 0.62f ? 2 : l < 0.84f ? 3 : 4;
            if (ny > 0.62f) k = std::min(k, 1);  // the under-rim
            u32 c = NEEDLE[k];
            if (k >= 2 && hf(x, y, seed + 9u) < 0.010f) c = RUST;
            im.set(x, y, c);
        }
    // feathery tips: a few light flecks on the upper rim, and short dark ticks along the sides
    for (int i = 0; i < (int)(rx * 1.6f); i++) {
        const float a = 3.4f + hf(i, tier, seed + 5u) * 2.6f;  // the upper half
        const int x = (int)floorf(cx + cosf(a) * (rx + 0.2f)), y = (int)floorf(cy + sinf(a) * (ry + 0.2f));
        if (!cA(im.get(x, y)) || hf(x, y, seed + 6u) < 0.5f) im.set(x, y, NEEDLE[hf(x, y, seed + 7u) < 0.45f ? 4 : 3]);
    }
}

inline Base mkBase(int size, int look) {
    const Dim D = dim(size);
    Base B;
    B.img = Img(D.w, D.h);
    Img& im = B.img;
    const unsigned seed = 0x7c1d5u + (unsigned)size * 977u + (unsigned)look * 131u;
    const float S = size == 0 ? 0.88f : 0.62f;
    const float lean = look == 1 ? 3.6f * S : 0.f;     // the leaning look
    const int trunkTop = D.ay - (int)(68 * S);          // where the trunk disappears into the crown
    const float baseHalf = size == 0 ? 4.4f : 3.2f, topHalf = size == 0 ? 2.1f : 1.6f;
    auto trunkX = [&](int y) {  // the centre of the trunk at row y (it leans over towards the crown)
        const float t = (float)(D.ay - y) / (float)(D.ay - trunkTop);
        return (float)D.ax + lean * t * t;
    };

    // ---- the crown first, so that the trunk's top hides under it: tiers from the bottom up, each a few clumps, a flat-topped rounded outline
    struct Tier { float dy, half; int n; float rx, ry; };
    const float cb = D.ay - 40.f * S;  // the crown's lowest row
    // layers of flat sprays with the trunk and the sky showing between them: wide at the bottom, a rounded flat top
    const Tier tiers[5] = {{0.f, 22.f * S, 3, 10.f * S, 4.4f * S}, {-10.f * S, 24.f * S, 3, 10.f * S, 4.6f * S}, {-20.f * S, 21.f * S, 3, 9.f * S, 4.4f * S}, {-30.f * S, 16.f * S, 2, 8.5f * S, 4.2f * S}, {-39.f * S, 9.f * S, 2, 7.f * S, 3.8f * S}};
    const int nt = size == 0 ? 5 : 4;
    for (int t = 0; t < nt; t++) {
        const Tier& T = tiers[t];
        const int n = T.n;
        for (int i = 0; i < n; i++) {
            float u = n == 1 ? 0.f : (float)i / (float)(n - 1) * 2.f - 1.f;  // -1 .. 1 across the tier
            u += (hf(i, t, seed + 11u) - 0.5f) * 0.3f;
            if (look == 1) u = u * 0.8f + (u > 0 ? 0.1f : 0.28f) * (hf(t, i, seed + 12u) < 0.5f ? 1.f : 0.6f);  // lopsided: the crown sags and shifts to one side
            float cx = trunkX((int)(cb + T.dy)) + u * T.half + (look == 1 ? 3.f * S : 0.f);
            float cy = cb + T.dy + (std::fabs(u) > 0.6f ? 2.6f * S : 0.f) + (hf(t, i, seed + 13u) - 0.5f) * 2.f;  // the outer sprays droop
            if (std::fabs(u) > 0.15f) {  // a branch from the trunk out to the spray (under it)
                const float x0 = trunkX((int)(cb + T.dy + 2)), y0 = cb + T.dy + 3.f * S, steps = std::fabs(cx - x0) + 1.f;
                for (int k = 0; k <= (int)steps; k++) {
                    const float f = (float)k / steps;
                    im.set((int)floorf(x0 + (cx - x0) * f), (int)floorf(y0 + (cy - y0) * f - 1.2f * sinf(f * 3.14159f)), BARK[hf(k, i, seed + 15u) < 0.4f ? 0 : 1]);
                }
            }
            pad(im, cx, cy, T.rx * (1.0f + 0.2f * hf(i, t, seed + 14u)), T.ry * 1.05f, t, seed + (unsigned)t * 17u + (unsigned)i * 5u);
        }
    }
    // a pair of drooping side branches below the first tier
    for (int s = -1; s <= 1; s += 2)
        pad(im, trunkX((int)cb) + s * (look == 1 && s < 0 ? 17.f : 23.f) * S, cb + 5.5f * S, 7.5f * S, 3.8f * S, 0, seed + 400u + (unsigned)(s + 2) * 3u);

    // ---- the trunk: straight, flaring at the foot, lit on the left, furrowed
    for (int y = D.ay; y >= trunkTop; y--) {
        const float t = (float)(D.ay - y) / (float)(D.ay - trunkTop);
        const float flare = std::max(0.f, 1.f - (float)(D.ay - y) / (size == 0 ? 9.f : 7.f));  // the bottom rows spread out
        const float half = topHalf + (baseHalf - topHalf) * (1.f - t) * (1.f - t) + flare * flare * (size == 0 ? 3.4f : 2.5f);
        const float cx = trunkX(y);
        const int xa = (int)floorf(cx - half + 0.5f), xb = (int)floorf(cx + half - 0.5f);
        for (int x = xa; x <= xb; x++) {
            if (cA(im.get(x, y))) continue;  // the trunk stands behind the sprays
            const float u = (x + 0.5f - cx) / half;  // -1 left edge .. +1 right edge
            int k = u < -0.45f ? 3 : u < 0.05f ? 2 : u < 0.55f ? 1 : 0;
            if (u < -0.8f) k = 4;
            if (hf(x, y >> 1, seed + 21u) < 0.17f && std::fabs(u) < 0.9f) k = std::max(0, k - 1);  // furrows
            if (hf(x, y / 5, seed + 22u) < 0.10f && k > 0) k--;                                       // darker runs
            if (y > D.ay - 2) k = std::min(k, 1);                                                     // the foot sits in the water's shade
            im.set(x, y, BARK[k]);
        }
    }
    // buttress ridges: flat ribs running out from the trunk's foot over the ground
    for (int s = -1; s <= 1; s += 2)
        for (int r = 0; r < 2; r++) {
            const float reach = (size == 0 ? 9.5f : 7.f) + r * (size == 0 ? 3.f : 2.f) + hf(r, s + 2, seed + 31u) * 2.f;
            for (int i = 0; i <= (int)reach; i++) {
                const float f = (float)i / reach;
                const int x = (int)floorf(D.ax + s * (baseHalf + i) + 0.5f * s);
                const int y = D.ay - (int)floorf((1.f - f) * (r == 0 ? 3.f : 1.5f)) + (r == 1 ? 0 : -(int)(f * 0.6f));
                im.set(x, y, BARK[s < 0 ? 2 : 0]);
                if (f < 0.7f) im.set(x, y - 1, BARK[s < 0 ? 3 : 1]);
            }
        }

    // ---- an outline round the whole tree (not under it: the bottom stays open, the foot meets the water)
    {
        Img o = im;
        for (int y = 0; y < D.h; y++)
            for (int x = 0; x < D.w; x++) {
                if (cA(im.get(x, y))) continue;
                if (cA(im.get(x - 1, y)) || cA(im.get(x + 1, y)) || cA(im.get(x, y - 1)) || (cA(im.get(x, y + 1)) && y < D.ay - 1)) o.set(x, y, OUTL);
            }
        im = o;
    }

    // ---- the moss: strands hang from the lowest needles of the crown's lower tiers
    const int nStr = (size == 0 ? 20 : 11) + (look == 1 ? 5 : 0);
    for (int i = 0; i < nStr; i++) {
        const int x = 5 + (int)(hf(i, 1, seed + 41u) * (float)(D.w - 10));
        int y = -1;
        for (int yy = D.ay - (int)(26 * S); yy > (int)(cb - 40 * S); yy--) {  // from below the crown upwards: the first needle pixel is the lowest one
            const u32 c = im.get(x, yy);
            bool needle = false;
            for (int k = 0; k < 5; k++) needle = needle || c == NEEDLE[k] || c == RUST;
            if (needle) { y = yy; break; }
        }
        if (y < 0 || y > D.ay - (int)(30 * S)) continue;
        Strand st;
        st.x = x;
        st.y = y + 1;
        st.len = (int)((7.f + hf(i, 2, seed + 42u) * 13.f) * (0.5f + 0.5f * S));
        st.ph = hf(i, 3, seed + 43u) * 6.2832f;
        st.thick = hf(i, 4, seed + 44u) < 0.4f ? 2 : 1;
        B.moss.push_back(st);
    }
    return B;
}

inline const Base& base(int size, int look) {
    static Base cache[CYPRESS_SIZES][2];
    static bool built[CYPRESS_SIZES][2] = {};
    if (!built[size][look]) {
        cache[size][look] = mkBase(size, look);
        built[size][look] = true;
    }
    return cache[size][look];
}

}  // namespace cypress

// the picture of one size / look / frame: the still tree with its moss swung to this frame
inline Img mkCypress(int size, int look, int frame) {
    using namespace cypress;
    const Base& B = base(size, look & 1);
    Img im = B.img;
    const float a = 2.f * 3.14159265f * (float)(frame % CYPRESS_FRAMES) / (float)CYPRESS_FRAMES;
    for (const Strand& s : B.moss) {
        const float amp = 0.8f + 0.06f * (float)s.len;
        for (int i = 0; i < s.len; i++) {
            const float t = (float)i / (float)s.len;
            const int dx = (int)lroundf(amp * sinf(a + s.ph - t * 0.9f) * t * t * 1.5f);
            const u32 c = MOSS[t > 0.8f ? 2 : (hf(s.x, i, 91u) < 0.3f ? 0 : 1)];
            im.set(s.x + dx, s.y + i, c);
            if (s.thick == 2 && t < 0.65f) im.set(s.x + dx + 1, s.y + i, hf(s.x, i + 7, 92u) < 0.5f ? MOSS[1] : MOSS[2]);
        }
    }
    if (look >= 2) {  // the mirror image
        Img m = im;
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++) m.set(im.w - 1 - x, y, im.get(x, y));
        return m;
    }
    return im;
}

// a cypress knee: a woody cone that rises from the roots; three heights
inline Img mkCypressKnee(int which) {
    using namespace cypress;
    const int h = which == 0 ? 7 : which == 1 ? 10 : 8, w = which == 0 ? 6 : which == 1 ? 7 : 6;
    Img im(w + 4, h + 4);
    const int cx = (w + 4) / 2, by = h + 2;
    for (int y = 0; y < h; y++) {
        const float t = (float)y / (float)h;
        const float half = std::max(0.6f, (w * 0.5f) * (1.f - t) + 0.4f);
        const int xa = (int)floorf(cx - half + 0.5f), xb = (int)floorf(cx + half - 0.5f);
        for (int x = xa; x <= xb; x++) {
            const float u = (x + 0.5f - cx) / half;
            int k = u < -0.35f ? 3 : u < 0.2f ? 2 : 1;
            if (y == h - 1) k = 4;  // the pale tip
            if (hf(x, y, 77u + (unsigned)which) < 0.14f) k = std::max(0, k - 1);
            if (y < 2) k = std::min(k, 1);  // the foot is in shade
            im.set(x, by - y, BARK[k]);
        }
    }
    Img o = im;
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++)
            if (!cA(im.get(x, y)) && (cA(im.get(x - 1, y)) || cA(im.get(x + 1, y)) || cA(im.get(x, y - 1)))) o.set(x, y, OUTL);
    return o;
}
inline void cypressKneeAnchor(int which, int& ax, int& ay) {
    const int h = which == 0 ? 7 : which == 1 ? 10 : 8, w = which == 0 ? 6 : which == 1 ? 7 : 6;
    (void)h;
    ax = (w + 4) / 2;
    ay = (which == 0 ? 7 : which == 1 ? 10 : 8) + 2;
}

// where the foot of a cypress is in its picture (the mirrored looks have it on the other side of the centre)
inline int cypressAnchorX(int size, int look) { return look >= 2 ? cypress::dim(size).w - 1 - cypress::dim(size).ax : cypress::dim(size).ax; }
