// swamp_landmark_art.hpp - the two big swamp landmarks, painted in code (no random numbers beyond a fixed hash, so every run gives the same pictures).
//
// ELDER CYPRESS: a huge, ancient bald cypress with a hollow in its trunk (a camp stands in the hollow). Six buttress roots creep out over the ground in
// perspective and taper into it, the bark is furrowed in long runs, and the foot melts into the ground through a dithered skirt of wet mud, moss and leaf
// litter, so there is no straight bottom edge anywhere: the picture ends in scattered pixels, like the swamp's own ground detail. The crown is eight
// layers of needle sprays joined to the trunk by thick limbs, with grey moss hanging from it; only the moss moves (8 frames, like the other cypresses).
//
// GATOR DEN: a mound of woven reeds and sticks packed with mud, a bowl in the top with a few pale eggs, bones round it (a rib cage and an antlered skull),
// reed clumps behind it and a trodden mud slide down to the water. The same dithered skirt of mud and litter ends the picture.
#pragma once
#include "art/swamp_anim_core.hpp"

constexpr int ELDER_W = 150, ELDER_H = 192, ELDER_AX = 75, ELDER_AY = 168;
constexpr int GATORDEN_W = 140, GATORDEN_H = 86, GATORDEN_AX = 64, GATORDEN_AY = 60;

namespace swlm {

using cypress::hf;
using cypress::hsh;
using cypress::OUTL;
using cypress::BARK;
using cypress::NEEDLE;
using cypress::MOSS;

static const int BAYER4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
inline float bay(int x, int y) { return (BAYER4[y & 3][x & 3] + 0.5f) / 16.f; }

// ---- cell-shading helpers: smooth value noise (broad soft blobs that a hard threshold turns into solid patches), and a despeckle pass that gives a lone pixel
// (no 4-neighbour of its colour) the colour most of its neighbours share
inline float vn(float x, float y, unsigned s) {
    const int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3.f - 2.f * fx);
    fy = fy * fy * (3.f - 2.f * fy);
    const float a = hf(xi, yi, s), b = hf(xi + 1, yi, s), c = hf(xi, yi + 1, s), d = hf(xi + 1, yi + 1, s);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
inline void despeckle(Img& im, int passes = 2) {
    for (int p = 0; p < passes; p++) {
        const Img src = im;
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++) {
                const u32 c = src.get(x, y);
                if (!cA(c) || cA(c) < 255) continue;
                static const int DXs[4] = {1, -1, 0, 0}, DYs[4] = {0, 0, 1, -1};
                u32 nc[4]; int n = 0, same = 0;
                for (int k = 0; k < 4; k++) {
                    const int nx = x + DXs[k], ny = y + DYs[k];
                    if (nx < 0 || ny < 0 || nx >= im.w || ny >= im.h) continue;
                    const u32 o = src.get(nx, ny);
                    if (cA(o) < 255) continue;
                    if (o == c) same++;
                    nc[n++] = o;
                }
                if (same > 0 || n < 2) continue;
                u32 best = 0; int bc = 1;
                for (int i = 0; i < n; i++) {
                    int cnt = 0;
                    for (int j = 0; j < n; j++) cnt += nc[j] == nc[i];
                    if (cnt > bc) bc = cnt, best = nc[i];
                }
                if (bc >= 2) im.set(x, y, best);
            }
    }
}

// the ground skirt: solid, ragged patches of mud, moss and litter in an ellipse, thinning out towards its edge (never a line), written only into empty pixels. Pixels
// close to the picture's solid parts are darker and denser (they are in its shade), which seats the object on the ground. Cell shaded: a few flat tones in patches,
// a lit top edge on the moss, litter as 2 x 1 flecks; no dither.
inline void skirt(Img& im, float cx, float cy, float rx, float ry, unsigned seed, float dens, bool litter) {
    static const u32 MUD[4] = {HEX(0x1f2218), HEX(0x2b2d1e), HEX(0x3a3a26), HEX(0x4b4a2f)};
    static const u32 MOSSG[3] = {HEX(0x3f5130), HEX(0x56693b), HEX(0x6f8247)};
    static const u32 LIT[3] = {HEX(0x5a4a30), HEX(0x6e5c3a), HEX(0x84703f)};
    const Img src = im;  // (what is solid before the skirt, to find the shade)
    const int x0 = (int)floorf(cx - rx) - 1, x1 = (int)ceilf(cx + rx) + 1, y0 = (int)floorf(cy - ry) - 1, y1 = (int)ceilf(cy + ry) + 1;
    std::vector<char> moss((size_t)im.w * im.h, 0);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || y < 0 || x >= im.w || y >= im.h || cA(src.get(x, y))) continue;
            const float nx = (x + 0.5f - cx) / rx, ny = (y + 0.5f - cy) / ry;
            const float d = nx * nx + ny * ny;
            if (d > 1.f) continue;
            int near = 0;  // solid pixels above and to the sides within 3 px
            for (int k = 1; k <= 3; k++) near += cA(src.get(x, y - k)) > 0 ? 1 : 0;
            for (int k = 1; k <= 2; k++) near += (cA(src.get(x - k, y)) > 0) + (cA(src.get(x + k, y)) > 0);
            const float shape = (1.f - d) * dens * 1.15f + 0.16f * near + (vn(x / 3.2f, y / 2.6f, seed) - 0.5f) * 0.8f;
            if (shape < 0.2f) continue;  // the ragged edge: patches a few pixels across
            const float pt = vn(x / 5.f + 7.f, y / 3.6f, seed + 5u);
            u32 c;
            if (near >= 2) c = MUD[0];
            else if (pt < 0.42f) c = MUD[1];
            else if (pt < 0.56f) c = MUD[2];
            else if (pt < 0.84f) { c = MOSSG[vn(x / 2.6f, y / 2.1f, seed + 6u) < 0.5f ? 0 : 1]; moss[(size_t)y * im.w + x] = 1; }
            else c = litter ? LIT[0] : MUD[3];
            if (d > 0.72f) { c = MUD[pt < 0.5f ? 1 : 2]; moss[(size_t)y * im.w + x] = 0; }  // the rim is plain wet ground
            im.set(x, y, c);
        }
    for (int y = y0; y <= y1; y++)  // the lit top edge of each moss patch, and a few litter flecks, 2 x 1
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || y < 1 || x >= im.w || y >= im.h || !moss[(size_t)y * im.w + x]) continue;
            if (!moss[(size_t)(y - 1) * im.w + x] && !cA(src.get(x, y - 1)) && cA(im.get(x, y - 1)) == 0) im.set(x, y, MOSSG[2]);
        }
    if (litter)
        for (int y = y0; y <= y1; y++)
            for (int x = x0 & ~1; x <= x1; x += 2) {
                if (x < 0 || y < 0 || x + 1 >= im.w || y >= im.h || hf(x >> 1, y, seed + 8u) > 0.035f) continue;
                if (cA(src.get(x, y)) || cA(src.get(x + 1, y)) || !cA(im.get(x, y)) || !cA(im.get(x + 1, y))) continue;
                const u32 c = LIT[1 + (hf(x >> 1, y, seed + 9u) < 0.5f ? 1 : 0)];
                im.set(x, y, c); im.set(x + 1, y, c);
            }
}

// a filled disc, for roots and limbs
inline void disc(Img& im, float cx, float cy, float r, u32 c, bool overwrite = true) {
    for (int y = (int)floorf(cy - r - 1); y <= (int)ceilf(cy + r + 1); y++)
        for (int x = (int)floorf(cx - r - 1); x <= (int)ceilf(cx + r + 1); x++) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            if (dx * dx + dy * dy > r * r) continue;
            if (!overwrite && cA(im.get(x, y))) continue;
            im.set(x, y, c);
        }
}

inline void outline(Img& im, u32 oc) {
    Img o = im;
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) {
            if (cA(im.get(x, y))) continue;
            if (cA(im.get(x - 1, y)) || cA(im.get(x + 1, y)) || cA(im.get(x, y - 1)) || cA(im.get(x, y + 1))) o.set(x, y, oc);
        }
    im = o;
}

struct ElderBase {
    Img img;
    std::vector<cypress::Strand> moss;
};

inline ElderBase mkElderBase() {
    ElderBase B;
    B.img = Img(ELDER_W, ELDER_H);
    Img& im = B.img;
    const int ax = ELDER_AX, ay = ELDER_AY;
    const unsigned seed = 0xE1D3Au;
    auto trunkX = [&](float h) { return (float)ax + 2.4f * sinf(h / 26.f) + 0.012f * h; };  // the trunk wanders a little as it climbs
    const float trunkH = 112.f;
    auto trunkHalf = [&](float h) {
        const float t = h / trunkH;
        const float body = 8.6f + 4.4f * (1.f - t) * (1.f - t) + 1.6f * sinf(h / 17.f + 1.f) * 0.5f;  // a massive, slightly lumpy bole
        const float flare = h < 28.f ? (28.f - h) * (28.f - h) / 28.f * 0.5f : 0.f;                    // the buttress swell at the foot
        return body + flare;
    };

    // ---- the crown first: eight layers of needle sprays, wide at the bottom
    const float cb = ay - 92.f;
    struct Tier { float dy, half; int n; float rx, ry; };
    const Tier tiers[8] = {{0.f, 56.f, 5, 15.f, 6.2f},  {-10.f, 58.f, 5, 15.f, 6.4f}, {-20.f, 54.f, 5, 14.f, 6.2f}, {-30.f, 48.f, 4, 14.f, 6.f},
                           {-40.f, 40.f, 4, 13.f, 5.8f}, {-50.f, 32.f, 3, 12.f, 5.6f}, {-59.f, 22.f, 3, 11.f, 5.4f}, {-66.f, 10.f, 2, 10.f, 5.f}};
    for (int t = 0; t < 8; t++) {
        const Tier& T = tiers[t];
        for (int i = 0; i < T.n; i++) {
            float u = T.n == 1 ? 0.f : (float)i / (float)(T.n - 1) * 2.f - 1.f;
            u += (hf(i, t, seed + 11u) - 0.5f) * 0.24f;
            const float cx = trunkX(ay - (cb + T.dy)) + u * T.half;
            const float cy = cb + T.dy + (std::fabs(u) > 0.55f ? 3.2f : 0.f) + (hf(t, i, seed + 13u) - 0.5f) * 2.4f;
            if (std::fabs(u) > 0.12f) {  // a limb from the trunk out to the spray, thick near the trunk
                const float x0 = trunkX(ay - (cb + T.dy + 2)), y0 = cb + T.dy + 4.f, steps = std::fabs(cx - x0) + 1.f;
                for (int k = 0; k <= (int)steps; k++) {
                    const float f = (float)k / steps;
                    const float r = (t < 5 ? 2.0f : 1.2f) * (1.f - 0.7f * f);
                    disc(im, x0 + (cx - x0) * f, y0 + (cy - y0) * f - 2.0f * sinf(f * 3.14159f), r, BARK[hf(k, i, seed + 15u) < 0.35f ? 0 : (f < 0.5f ? 2 : 1)], false);
                }
            }
            cypress::pad(im, cx, cy, T.rx * (1.0f + 0.18f * hf(i, t, seed + 14u)), T.ry * 1.05f, t, seed + (unsigned)t * 17u + (unsigned)i * 5u);
        }
    }
    for (int s = -1; s <= 1; s += 2)  // drooping side sprays below the lowest layer
        cypress::pad(im, trunkX(ay - cb) + s * 66.f, cb + 8.f, 9.f, 4.2f, 0, seed + 400u + (unsigned)(s + 2) * 3u);

    // ---- the trunk: furrowed in long vertical runs, lit from the left
    for (int y = ay; y >= (int)(ay - trunkH); y--) {
        const float h = (float)(ay - y);
        const float cx = trunkX(h), half = trunkHalf(h);
        const int xa = (int)floorf(cx - half + 0.5f), xb = (int)floorf(cx + half - 0.5f);
        for (int x = xa; x <= xb; x++) {
            if (cA(im.get(x, y))) continue;
            const float u = (x + 0.5f - cx) / half;
            int k = u < -0.62f ? 4 : u < -0.2f ? 3 : u < 0.28f ? 2 : u < 0.7f ? 1 : 0;
            const unsigned col = (unsigned)(x * 3 + (int)(2.f * sinf(h / 23.f + (float)x * 0.3f)));  // furrows follow the wander
            if (hf((int)col, (int)(h / 11.f), seed + 21u) < 0.26f) k = std::max(0, k - 1);               // dark furrow runs
            else if (hf((int)col, (int)(h / 7.f), seed + 22u) < 0.07f) k = std::min(4, k + 1);          // pale ridges
            if (hf(x, y, seed + 23u) < 0.05f) k = std::max(0, k - 1);
            im.set(x, y, BARK[k]);
        }
    }
    // a few knots and scars
    for (int i = 0; i < 6; i++) {
        const float h = 44.f + hf(i, 1, seed + 51u) * 50.f;
        const int kx = (int)(trunkX(h) + (hf(i, 2, seed + 52u) - 0.5f) * trunkHalf(h) * 1.1f), ky = ay - (int)h;
        disc(im, kx, ky, 2.2f, BARK[0]);
        im.set(kx - 1, ky - 1, BARK[2]);
    }

    // ---- the hollow: a pointed arch in the trunk, dark inside, with a pale floor and a mossy lip
    {
        const float hcx = trunkX(18.f) - 1.f;
        const int top = ay - 40, bot = ay - 4;
        for (int y = top; y <= bot; y++) {
            const float f = (float)(y - top) / (float)(bot - top);  // 0 at the point of the arch .. 1 at the floor
            const float half = f < 0.35f ? 8.f * sqrtf(f / 0.35f) : 8.f + (f - 0.35f) * 2.2f;
            for (int x = (int)floorf(hcx - half + 0.5f); x <= (int)floorf(hcx + half - 0.5f); x++) {
                const float u = (x + 0.5f - hcx) / std::max(half, 1.f);
                u32 c = f < 0.5f ? HEX(0x0b0d09) : f < 0.78f ? HEX(0x141810) : HEX(0x1f2217);
                if (f > 0.86f) c = HEX(0x362f1f);                              // the floor catches the light
                if (u < -0.55f && f < 0.8f && hf(x, y, seed + 61u) < 0.5f) c = HEX(0x1b1f14);  // the lit side of the inner wall
                im.set(x, y, c);
            }
        }
        // the rim: bark thickened and lit on the left, shaded on the right; moss and a fern fringe on the lintel
        for (int y = top - 1; y <= bot; y++) {
            const float f = (float)(y - top) / (float)(bot - top);
            const float half = f < 0.35f ? 8.f * sqrtf(std::max(f, 0.f) / 0.35f) : 8.f + (f - 0.35f) * 2.2f;
            im.set((int)floorf(hcx - half - 0.5f), y, BARK[4]);
            im.set((int)floorf(hcx - half - 1.5f), y, BARK[3]);
            im.set((int)floorf(hcx + half + 0.5f), y, BARK[0]);
        }
        for (int i = 0; i < 26; i++) {
            const float a = 3.14159f + hf(i, 3, seed + 71u) * 3.14159f;  // over the arch
            const int x = (int)(hcx + cosf(a) * (8.f + hf(i, 4, seed + 72u) * 3.f)), y = top + 10 + (int)(sinf(a) * 14.f);
            const int len = 2 + (int)(hf(i, 5, seed + 73u) * 4.f);
            for (int k = 0; k < len; k++) im.set(x + (hf(i, k, seed + 74u) < 0.3f ? 1 : 0), y + k, MOSS[k > len - 2 ? 2 : (hf(i, k + 9, seed + 75u) < 0.4f ? 0 : 1)]);
        }
        for (int x = (int)(hcx - 9); x <= (int)(hcx + 9); x++)  // ferns on the floor lip
            if (hf(x, 0, seed + 81u) < 0.55f) im.set(x, bot + 1, HEX(0x56693b)), im.set(x, bot, HEX(0x6f8247));
    }

    // ---- six buttress roots creeping out over the ground in perspective, tapering into it
    struct Root { float dx, dy, len, w; };
    const Root R[6] = {{-1.00f, 0.10f, 44.f, 6.2f}, {-0.78f, 0.52f, 34.f, 5.6f}, {-0.30f, 0.88f, 24.f, 5.0f},
                       {0.34f, 0.90f, 26.f, 5.2f},  {0.82f, 0.50f, 36.f, 5.8f},  {1.00f, 0.08f, 46.f, 6.4f}};
    for (int i = 0; i < 6; i++) {
        const Root& r = R[i];
        const float sx = trunkX(0.f) + r.dx * 14.f, sy = ay - 7.f + r.dy * 4.f;
        for (int s = 0; s <= (int)r.len * 2; s++) {
            const float t = (float)s / (r.len * 2.f);
            const float wob = 2.2f * sinf(t * 7.f + (float)i * 1.7f) * t;  // the root snakes
            const float px = sx + r.dx * r.len * t + (r.dy > 0.4f ? wob * 0.4f : 0.f);
            const float py = sy + r.dy * r.len * 0.46f * t + wob * 0.5f - (1.f - t) * 4.f * (1.f - t);  // it rises out of the trunk, then lies down on the ground
            const float rad = r.w * 0.5f * std::pow(1.f - t, 0.8f) + 0.7f;
            if (t > 0.78f && hf(s, i, seed + 91u) < (t - 0.78f) * 3.2f) continue;  // the tip goes into the ground
            const u32 base = (r.dx < 0) ? BARK[2] : BARK[1];
            disc(im, px, py, rad, base);
            disc(im, px - 0.5f, py - rad * 0.45f, rad * 0.55f, BARK[(r.dx < 0) ? 4 : 3], true);  // lit upper edge
            if (rad > 1.6f) disc(im, px + 0.4f, py + rad * 0.7f, rad * 0.35f, BARK[0], true);      // shaded underside
        }
    }

    // ---- an outline round the picture (the roots' tips fade out on their own: the skirt covers them)
    outline(im, OUTL);
    // the moss: strands hang from the lowest needles of the lower layers
    for (int i = 0; i < 46; i++) {
        const int x = 8 + (int)(hf(i, 1, seed + 41u) * (float)(ELDER_W - 16));
        int y = -1;
        for (int yy = ay - 78; yy > (int)(cb - 70.f); yy--) {
            const u32 c = im.get(x, yy);
            bool needle = false;
            for (int k = 0; k < 5; k++) needle = needle || c == NEEDLE[k] || c == cypress::RUST;
            if (needle) { y = yy; break; }
        }
        if (y < 0 || y > ay - 78) continue;
        cypress::Strand st;
        st.x = x;
        st.y = y + 1;
        st.len = 9 + (int)(hf(i, 2, seed + 42u) * 20.f);
        st.ph = hf(i, 3, seed + 43u) * 6.2832f;
        st.thick = hf(i, 4, seed + 44u) < 0.45f ? 2 : 1;
        B.moss.push_back(st);
    }
    // the ground: the skirt goes in last, into the empty pixels, so the roots and the foot sink into it
    skirt(im, (float)ax, ay + 1.f, 58.f, 14.f, seed + 200u, 0.95f, true);
    skirt(im, (float)ax, ay + 6.f, 40.f, 8.f, seed + 300u, 0.8f, true);
    return B;
}

}  // namespace swlm

inline Img mkElderCypress(int frame) {
    using namespace swlm;
    static ElderBase B;
    static bool built = false;
    if (!built) { B = mkElderBase(); built = true; }
    Img im = B.img;
    const float a = 2.f * 3.14159265f * (float)(frame % CYPRESS_FRAMES) / (float)CYPRESS_FRAMES;
    for (const cypress::Strand& s : B.moss) {
        const float amp = 0.9f + 0.05f * (float)s.len;
        for (int i = 0; i < s.len; i++) {
            const float t = (float)i / (float)s.len;
            const int dx = (int)lroundf(amp * sinf(a + s.ph - t * 0.9f) * t * t * 1.6f);
            const u32 c = MOSS[t > 0.8f ? 2 : (hf(s.x, i, 91u) < 0.3f ? 0 : 1)];
            if (!cA(im.get(s.x + dx, s.y + i)) || im.get(s.x + dx, s.y + i) == OUTL) im.set(s.x + dx, s.y + i, c);
            if (s.thick == 2 && t < 0.65f) im.set(s.x + dx + 1, s.y + i, hf(s.x, i + 7, 92u) < 0.5f ? MOSS[1] : MOSS[2]);
        }
    }
    return im;
}

// what the gator den leaves for its animation (mkGatorDenFrame in art/swamp_anim_art.hpp): the reed clumps and where the eggs and the wallow are
namespace swlm {
struct Clump { float x, y; unsigned seed; int blades; float hMin, hSpan, spread; };
struct DenDyn {
    std::vector<Clump> back, front;
    float egg[4][2] = {};
    float poolX = 0, poolY = 0, poolRx = 0, poolRy = 0;
};
}  // namespace swlm

// the gator den: a nest mound in the middle, bones to the sides, reeds behind, a slide to the wallow at the lower right (d: record the moving parts instead of painting them)
inline Img mkGatorDen(swlm::DenDyn* d = nullptr) {
    using namespace swlm;
    Img im(GATORDEN_W, GATORDEN_H);
    const unsigned seed = 0x6A70Du;
    static const u32 REED[5] = {HEX(0x2f2a18), HEX(0x4a4128), HEX(0x6a5d36), HEX(0x8a7a48), HEX(0xa89a64)};
    static const u32 BONE[4] = {HEX(0x6e6650), HEX(0x9c9378), HEX(0xcfc6a6), HEX(0xefe8cc)};
    const float cx = 62.f, cy = 44.f;  // the nest's centre

    // reed clumps behind (drawn first)
    for (int c = 0; c < 7; c++) {
        const float rx = cx - 44.f + c * 15.f + (hf(c, 1, seed) - 0.5f) * 6.f, ry = cy - 4.f - hf(c, 2, seed) * 3.f;
        if (d) { d->back.push_back({rx, ry, seed + 500u + (unsigned)c * 17u, 6, 14.f, 12.f, 1.6f}); continue; }
        for (int b = 0; b < 6; b++) {
            const float bx = rx + (b - 2.5f) * 1.5f, h = 14.f + hf(c, b + 5, seed) * 12.f;
            const float lean = (hf(c, b + 20, seed) - 0.5f) * 5.f;
            for (int y = 0; y < (int)h; y++) {
                const float f = (float)y / h;
                im.set((int)(bx + lean * f * f), (int)(ry - y), REED[f < 0.25f ? 1 : (b & 1 ? 3 : 2)]);
            }
            if (b == 1 || b == 4) {  // a cattail head
                const int hx = (int)(bx + lean), hy = (int)(ry - h);
                for (int k = 0; k < 4; k++) im.set(hx, hy + k, HEX(0x4a2f1c)), im.set(hx + 1, hy + k, HEX(0x6a4527));
            }
        }
    }

    // the mound: three stacked layers of woven reed, each ragged and lit from the upper left
    struct Layer { float dy, rx, ry; };
    const Layer L[3] = {{4.f, 31.f, 12.5f}, {-1.f, 25.f, 10.f}, {-5.f, 18.f, 7.5f}};
    for (int li = 0; li < 3; li++) {
        const Layer& l = L[li];
        for (int y = (int)(cy + l.dy - l.ry - 1); y <= (int)(cy + l.dy + l.ry + 1); y++)
            for (int x = (int)(cx - l.rx - 1); x <= (int)(cx + l.rx + 1); x++) {
                const float nx = (x + 0.5f - cx) / l.rx, ny = (y + 0.5f - (cy + l.dy)) / l.ry;
                float d = nx * nx + ny * ny;
                d += (hf(x >> 1, y >> 1, seed + 33u + (unsigned)li) - 0.5f) * 0.22f;  // a ragged rim
                if (d > 1.f) continue;
                const float lit = 0.62f - 0.38f * nx - 0.55f * ny + 0.1f * li + (hf(x / 3, y / 2, seed + 34u) - 0.5f) * 0.3f;  // chunky 3 x 2 cells of lighter and darker reed
                int k = lit < 0.15f ? 0 : lit < 0.38f ? 1 : lit < 0.62f ? 2 : lit < 0.85f ? 3 : 4;
                if (ny > 0.55f) k = std::min(k, 1);  // under the rim it is in shade
                im.set(x, y, REED[k]);
            }
        // woven strokes: short reed lengths crossing at angles over the layer
        for (int s = 0; s < 70 + li * 10; s++) {
            const float a = hf(s, li, seed + 35u) * 6.2832f, rr = std::sqrt(hf(s, li + 3, seed + 36u)) * 0.92f;
            const float sx = cx + cosf(a) * l.rx * rr, sy = cy + l.dy + sinf(a) * l.ry * rr;
            const float ang = (hf(s, li + 6, seed + 37u) - 0.5f) * 2.4f;
            const int len = 4 + (int)(hf(s, li + 9, seed + 38u) * 6.f);
            for (int k = 0; k < len; k++) {
                const int px = (int)(sx + cosf(ang) * k), py = (int)(sy + sinf(ang) * k * 0.5f);
                if (!cA(im.get(px, py))) continue;
                im.set(px, py, REED[hf(s, 0, seed + 39u) < 0.5f ? 4 : 2]);  // (one tone per stroke)
            }
        }
    }
    // the bowl in the top: a dark mud ellipse with the eggs in it, half covered with litter
    for (int y = (int)(cy - 12); y <= (int)(cy + 2); y++)
        for (int x = (int)(cx - 14); x <= (int)(cx + 14); x++) {
            const float nx = (x + 0.5f - cx) / 12.f, ny = (y + 0.5f - (cy - 5.f)) / 4.2f;
            if (nx * nx + ny * ny > 1.f) continue;
            im.set(x, y, ny < -0.2f ? HEX(0x211f14) : HEX(0x35311f));
        }
    struct Egg { float x, y; };
    const Egg E[4] = {{cx - 6.f, cy - 6.f}, {cx - 1.f, cy - 4.f}, {cx + 5.f, cy - 6.f}, {cx + 1.f, cy - 8.f}};
    if (d) for (int i = 0; i < 4; i++) d->egg[i][0] = E[i].x, d->egg[i][1] = E[i].y;
    for (int i = 0; i < 4; i++) {
        for (int y = -3; y <= 3; y++)
            for (int x = -2; x <= 2; x++) {
                if ((x * x) / 4.f + (y * y) / 9.5f > 1.f) continue;
                const float l = 0.6f - 0.22f * x - 0.12f * y;
                im.set((int)(E[i].x + x), (int)(E[i].y + y), l < 0.35f ? HEX(0xa59d7e) : l < 0.7f ? HEX(0xd9d2b4) : HEX(0xf2edd2));
            }
        for (int k = -1; k <= 1; k++) if (hf(i, k, seed + 41u) < 0.7f) im.set((int)(E[i].x + k), (int)(E[i].y + 3), REED[1 + (k + 1) % 2]);  // litter across the foot
    }

    // bones: a rib cage to the left, an antlered skull to the right, a few scattered
    for (int r = 0; r < 5; r++) {
        const float bx = 8.f + r * 5.6f, by = cy + 20.f;
        const float h = 20.f - std::fabs(r - 2.f) * 2.4f;
        for (int s = 0; s <= 24; s++) {
            const float a = (float)s / 24.f * 3.14159f;
            const int px = (int)(bx + cosf(a) * 2.6f - 2.f), py = (int)(by - sinf(a) * h * 0.55f);
            im.set(px, py, BONE[s < 8 ? 3 : 2]);
            if (s > 3 && s < 20) im.set(px + 1, py + 1, BONE[0]);
        }
    }
    for (int x = 6; x <= 34; x++) im.set(x, (int)(cy + 20.f + std::sin(x * 0.4f) * 0.8f), BONE[(x & 3) ? 2 : 1]), im.set(x, (int)(cy + 21.f + std::sin(x * 0.4f) * 0.8f), BONE[0]);  // the spine
    {
        const float sx = 104.f, sy = cy + 14.f;  // the skull
        for (int y = -5; y <= 5; y++)
            for (int x = -7; x <= 7; x++) {
                if ((x * x) / 49.f + (y * y) / 28.f > 1.f) continue;
                const float l = 0.6f - 0.06f * x - 0.05f * y;
                im.set((int)(sx + x), (int)(sy + y), l < 0.35f ? BONE[0] : l < 0.62f ? BONE[1] : l < 0.84f ? BONE[2] : BONE[3]);
            }
        for (int e = 0; e < 2; e++) {  // eye sockets
            disc(im, sx - 3.f + e * 6.f, sy - 1.f, 1.5f, HEX(0x1a1810));
        }
        for (int k = 0; k < 4; k++) im.set((int)(sx - 1.5f + k * 1.f), (int)(sy + 4.f), HEX(0x2a261c));  // the nose
        for (int side = -1; side <= 1; side += 2)  // antlers: a main beam and three tines
            for (int s = 0; s < 22; s++) {
                const float t = (float)s / 22.f;
                const int px = (int)(sx + side * (5.f + t * 12.f)), py = (int)(sy - 4.f - t * 20.f + 4.f * t * t * 3.f);
                im.set(px, py, BONE[side < 0 ? 2 : 1]);
                im.set(px + (side < 0 ? 1 : -1), py, BONE[0]);
                if (s == 6 || s == 11 || s == 16)
                    for (int k = 1; k < 5; k++) im.set(px + side * (k / 2), py - k, BONE[2]);
            }
    }
    for (int i = 0; i < 6; i++)  // scattered small bones
        for (int k = 0; k < 4; k++) im.set((int)(46.f + hf(i, 1, seed + 61u) * 50.f) + k, (int)(cy + 22.f + hf(i, 2, seed + 62u) * 8.f) + (k >> 1), BONE[1 + (i & 1)]);

    // a few reeds in front, short
    for (int c = 0; c < 4; c++) {
        const float rx = (c < 2 ? 42.f + c * 9.f : 118.f + (c - 2) * 6.f), ry = cy + 26.f;
        if (d) { d->front.push_back({rx + 2.f, ry, seed + 600u + (unsigned)c * 13u, 4, 8.f, 6.f, 1.4f}); continue; }
        for (int b = 0; b < 4; b++)
            for (int y = 0; y < 8 + (int)(hf(c, b, seed + 71u) * 6.f); y++) im.set((int)(rx + b * 1.4f + (y > 7 ? 1 : 0)), (int)(ry - y), REED[y < 3 ? 1 : (b & 1 ? 3 : 2)]);
    }

    despeckle(im);
    outline(im, OUTL);
    // the wallow at the slide's end: a pool of dark murk in a lit mud rim, a streak of sky on it (what the gator slides into)
    {
        const float pcx = 117.f, pcy = 76.f, prx = 15.f, pry = 4.8f;
        if (d) d->poolX = pcx, d->poolY = pcy, d->poolRx = prx, d->poolRy = pry;
        for (int y = (int)(pcy - pry - 2.f); y <= (int)(pcy + pry + 2.f); y++)
            for (int x = (int)(pcx - prx - 2.f); x <= (int)(pcx + prx + 2.f); x++) {
                if (cA(im.get(x, y))) continue;
                const float nx = (x + 0.5f - pcx) / prx, ny = (y + 0.5f - pcy) / pry;
                const float e = nx * nx + ny * ny + (hf(x >> 1, y, seed + 91u) - 0.5f) * 0.12f;
                if (e > 1.f) continue;
                u32 c;
                if (e > 0.74f) c = ny < 0.f ? HEX(0x5c5638) : HEX(0x2f2f1d);          // the rim: lit mud on the far bank, dark on the near
                else c = ny < -0.3f ? HEX(0x101c18) : ny < 0.3f ? HEX(0x1b302a) : HEX(0x274239);  // murk, three flat bands
                im.set(x, y, c);
            }
        for (int x = (int)(pcx - prx * 0.6f); x < (int)(pcx + prx * 0.6f); x++)  // sky on the water, broken into dashes
            if (((x >> 2) & 3) != 1 && im.get(x, (int)pcy + 1) == HEX(0x274239)) im.set(x, (int)pcy + 1, HEX(0x3c6a5c));
    }
    // the slide: a trodden lane of pale wet mud from the nest down to the lower right, with claw-drag marks, then the skirt round everything
    for (int s = 0; s < 48; s++) {
        const float t = (float)s / 48.f;
        const float px = cx + 14.f + t * 54.f, py = cy + 22.f + t * 18.f + 3.f * sinf(t * 5.f);
        const float w = 6.f - 2.f * t;
        for (int y = (int)(py - w * 0.5f); y <= (int)(py + w * 0.5f); y++)
            for (int x = (int)(px - 2.f); x <= (int)(px + 2.f); x++) {
                if (cA(im.get(x, y))) continue;
                if (vn(x * 0.4f, y * 0.45f, seed + 81u) < 0.15f + 0.6f * t) continue;  // it breaks into patches and dissolves into the ground towards the water
                const u32 c = y < py ? HEX(0x4b4a2f) : HEX(0x5c5638);
                im.set(x, y, c);
            }
        if (s % 8 == 3) { im.set((int)px, (int)(py - w * 0.5f - 1.f), HEX(0x2b2d1e)); im.set((int)px + 1, (int)(py + w * 0.5f + 1.f), HEX(0x2b2d1e)); }
    }
    skirt(im, cx + 6.f, cy + 20.f, 66.f, 19.f, seed + 200u, 0.95f, true);
    skirt(im, cx + 8.f, cy + 26.f, 52.f, 9.f, seed + 300u, 0.8f, true);
    return im;
}
