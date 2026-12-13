// forest_atmos.hpp - the home forest's light and air, as plain functions with no renderer in them (so the self-tests and the preview tool can run them):
//
//   Fields    two low resolution maps of the land, baked once per map: how thick the CANOPY is overhead (from the oaks and pines, and the dense forest floors) and how WET
//             the air is (from the brooks, lakes and the damp mossy ground). The canopy decides where the leaf shade lies and where light falls through in shafts; the
//             wetness decides where the mist gathers.
//   Curves    what the sun, the sky and the rain do to them: how strong the dappled light is, how thick the morning mist, where a shaft leans, what colour each is.
//   Textures  the pictures the layers are made of (tileable canopy shade, light coins, mist, a beam, a vignette), baked from periodic noise so they repeat without a seam.
//   Mesh      a world anchored, scrolling tiled layer cut into a grid whose lines follow BOTH the field lattice and the texture's own repeats, so every cell lies inside one
//             repeat of the picture (no wrapping needed: SDL cannot wrap a texture), with a colour per corner. The renderer interpolates the corners: the strength of a layer
//             varies smoothly over the land, and nothing in it needs more than one geometry call.
// Everything is deterministic. The drawing is game_forest_atmos.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>
#include "world/world.hpp"
#include "core/gfx.hpp"

namespace fatmos {

constexpr int CELL = 32;  // world pixels per field cell
inline float smooth(float a, float b, float x) {  // 0 at a, 1 at b, smooth between (a may be above b: it falls)
    const float t = std::max(0.f, std::min(1.f, (x - a) / (b - a)));
    return t * t * (3.f - 2.f * t);
}
enum { REG_PINE, REG_DELL, REG_OAK, REG_MEADOW };  // pine wood (needles), mossy dell, oak wood (leaf litter), open meadow
inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// ================================================================== the land: canopy and wetness
struct Field {
    int w = 0, h = 0;
    std::vector<float> v;
    float cell(int cx, int cy) const { return v.empty() ? 0.f : v[(size_t)std::max(0, std::min(h - 1, cy)) * w + std::max(0, std::min(w - 1, cx))]; }
    float at(float wx, float wy) const {  // bilinear, between cell centres
        if (v.empty()) return 0.f;
        const float fx = wx / CELL - 0.5f, fy = wy / CELL - 0.5f;
        const int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
        const float tx = fx - ix, ty = fy - iy;
        const float a = cell(ix, iy), b = cell(ix + 1, iy), c = cell(ix, iy + 1), d = cell(ix + 1, iy + 1);
        return (a + (b - a) * tx) * (1.f - ty) + (c + (d - c) * tx) * ty;
    }
};
struct Fields {
    Field canopy, wet;
    Field region[4];  // the character of the wood, as four weights (REG_*): what the floor says it is, smoothed
    int mapId = -1;
    size_t props = 0;  // how many props the map had when this was baked (a felled tree changes it)
    bool ok() const { return !canopy.v.empty(); }
};

inline void blur1(Field& f) {  // a small box blur, so a single tree is a soft hump and not a block
    std::vector<float> o(f.v.size());
    for (int y = 0; y < f.h; y++)
        for (int x = 0; x < f.w; x++) {
            float s = 0.f, wsum = 0.f;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    const float k = (dx == 0 && dy == 0) ? 2.f : 1.f;
                    s += f.cell(x + dx, y + dy) * k;
                    wsum += k;
                }
            o[(size_t)y * f.w + x] = s / wsum;
        }
    f.v.swap(o);
}

inline void buildFields(const World& w, Fields& F) {
    const int cw = (MW * TS + CELL - 1) / CELL, ch = (MH * TS + CELL - 1) / CELL;
    F.canopy.w = F.wet.w = cw;
    F.canopy.h = F.wet.h = ch;
    F.canopy.v.assign((size_t)cw * ch, 0.f);
    F.wet.v.assign((size_t)cw * ch, 0.f);
    for (int r = 0; r < 4; r++) { F.region[r].w = cw; F.region[r].h = ch; F.region[r].v.assign((size_t)cw * ch, 0.f); }
    F.mapId = w.mapId;
    F.props = w.props.size();
    // ---- canopy: every oak and pine adds a soft round crown of its own size
    for (const Prop& p : w.props) {
        float r, s;
        if (p.kind == P_OAK0 || p.kind == P_OAK1) r = 40.f, s = 1.f;
        else if (p.kind == P_PINE) r = 28.f, s = 0.9f;
        else continue;
        const int cx0 = (int)((p.x - r) / CELL), cx1 = (int)((p.x + r) / CELL), cy0 = (int)((p.y - r * 1.5f) / CELL), cy1 = (int)((p.y + r * 0.4f) / CELL);  // (a crown stands above its foot)
        for (int cy = std::max(0, cy0); cy <= std::min(ch - 1, cy1); cy++)
            for (int cx = std::max(0, cx0); cx <= std::min(cw - 1, cx1); cx++) {
                const float dx = (cx + 0.5f) * CELL - p.x, dy = ((cy + 0.5f) * CELL - (p.y - r * 0.55f)) * 0.8f;
                const float d = std::sqrt(dx * dx + dy * dy) / r;
                if (d >= 1.f) continue;
                float& c = F.canopy.v[(size_t)cy * cw + cx];
                c = std::min(1.f, c + s * std::pow(1.f - d, 1.4f));
            }
    }
    // ---- the forest floors say how dense the wood is, and the water and damp ground how wet the air
    std::vector<float> floorK((size_t)cw * ch, 0.f), waterW((size_t)cw * ch, 0.f), damp((size_t)cw * ch, 0.f);
    for (int ty = 0; ty < MH; ty++)
        for (int tx = 0; tx < MW; tx++) {
            const int c = (ty * TS / CELL) * cw + (tx * TS / CELL);
            const uint8_t t = w.tile[ty][tx];
            const float q = 1.f / ((float)(CELL / TS) * (CELL / TS));  // a cell holds 2 x 2 tiles
            {   // the character of the ground: each floor counts for one of the four kinds of wood
                const float qq = 1.f / ((float)(CELL / TS) * (CELL / TS));
                if (t == T_NEEDLES || t == T_ROOTS) F.region[REG_PINE].v[c] += qq;
                else if (t == T_MOSS) F.region[REG_DELL].v[c] += qq;
                else if (t == T_LEAF) F.region[REG_OAK].v[c] += qq;
                else if (t == T_GRASS) F.region[REG_MEADOW].v[c] += qq;
                else if (t == T_DARK) F.region[REG_MEADOW].v[c] += 0.5f * qq, F.region[REG_OAK].v[c] += 0.25f * qq;
            }
            if (t == T_NEEDLES || t == T_ROOTS) floorK[c] += 0.20f * q;
            else if (t == T_MOSS) floorK[c] += 0.13f * q, damp[c] += 0.30f * q;
            else if (t == T_LEAF) floorK[c] += 0.08f * q;
            else if (t == T_MUD) damp[c] += 0.45f * q;
            float ww = 0.f;
            switch (t) {
                case T_SHALLOW: ww = 1.0f; break;
                case T_LAKE_SHALLOW: ww = 0.9f; break;
                case T_LAKE_MID: case T_WATER: ww = 0.8f; break;
                case T_BANK: ww = 0.7f; break;
                default: break;
            }
            waterW[c] = std::max(waterW[c], ww);
        }
    for (size_t i = 0; i < F.canopy.v.size(); i++) F.canopy.v[i] = std::min(1.f, F.canopy.v[i] + floorK[i]);
    blur1(F.canopy);
    const int R = 3;  // the damp reaches three cells (about a hundred pixels) from the water
    for (int cy = 0; cy < ch; cy++)
        for (int cx = 0; cx < cw; cx++) {
            F.wet.v[(size_t)cy * cw + cx] = std::max(F.wet.v[(size_t)cy * cw + cx], damp[(size_t)cy * cw + cx]);
            const float ww = waterW[(size_t)cy * cw + cx];
            if (ww <= 0.f) continue;
            for (int dy = -R; dy <= R; dy++)
                for (int dx = -R; dx <= R; dx++) {
                    const int x = cx + dx, y = cy + dy;
                    if (x < 0 || y < 0 || x >= cw || y >= ch) continue;
                    const float d = std::sqrt((float)(dx * dx + dy * dy)) / (R + 0.4f);
                    if (d >= 1.f) continue;
                    float& v = F.wet.v[(size_t)y * cw + x];
                    v = std::max(v, ww * std::pow(1.f - d, 1.3f));
                }
        }
    blur1(F.wet);
    for (int r = 0; r < 4; r++) blur1(F.region[r]), blur1(F.region[r]);  // (the zones of the floor are patchy: the character should change gradually over the land)
}
// the four weights of the wood's character at a world point (they sum to 1)
inline void regionAt(const Fields& F, float wx, float wy, float* w) {
    float s = 0.f;
    for (int r = 0; r < 4; r++) s += (w[r] = F.region[r].at(wx, wy));
    if (s < 0.02f) { w[0] = w[1] = w[2] = 0.f; w[3] = 1.f; return; }
    for (int r = 0; r < 4; r++) w[r] /= s;
}

// ================================================================== the sun, the sky and the rain: what they do to each layer
// tod: 0..1 through the day (the game's own clock: the sun's height is sin(tod 2 pi), it climbs while cos > 0)
inline float sunHeight(float tod) { return std::sin(tod * 6.2831853f); }
inline bool sunRising(float tod) { return std::cos(tod * 6.2831853f) > 0.f; }
inline float beamSlope(float tod) { return -0.62f * std::cos(tod * 6.2831853f); }  // sideways px per px down: leans one way in the morning, the other at dusk, upright at noon

// how strong the dappled light under the canopy is: nothing at night, full when the sun is up in a clear sky, thin under cloud, gone in rain
inline float dappleStrength(float sunH, float skyCover, float storm) {
    return smooth(0.0f, 0.22f, sunH) * (1.f - storm) * (1.f - 0.97f * smooth(0.25f, 0.92f, skyCover));
}
// the morning mist: it builds through the small hours, is thickest at dawn and burns off as the sun climbs; a little gathers at dusk; rain leaves the wood damp (damp 0..1);
// and a grey sky holds some of it all day. 0..1
inline float mistAmount(float sunH, bool rising, float damp, float skyCover, float storm) {
    float m;
    if (rising) m = (0.28f + 0.72f * smooth(-0.9f, -0.12f, sunH)) * (1.f - smooth(0.04f, 0.70f, sunH));
    else m = 0.16f * smooth(0.35f, -0.25f, sunH);
    m += damp * 0.6f * (1.f - 0.55f * smooth(0.3f, 0.95f, sunH));
    m += skyCover * 0.14f + storm * 0.22f;
    return clamp01(m);
}
// how much of the canopy's light comes down as shafts: best with a low to middle sun, and thick mist makes them show
inline float shaftStrength(float sunH, float skyCover, float storm, float mist) {
    const float elev = smooth(-0.02f, 0.10f, sunH) * (1.f - 0.45f * smooth(0.55f, 1.f, sunH));
    return elev * (1.f - storm) * (1.f - 0.95f * smooth(0.2f, 0.85f, skyCover)) * (0.7f + 0.7f * mist);
}
struct Rgb { float r, g, b; };
inline Rgb mixRgb(Rgb a, Rgb b, float t) { return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t)}; }
// the shade under the leaves: a deep green-teal, warmer and browner in the autumn, bluer in the winter, a lighter green in the spring; a low sun warms it
inline Rgb shadeColour(int season, float sunH) {
    static const Rgb S[4] = {{28, 78, 62}, {22, 62, 48}, {66, 54, 36}, {58, 72, 88}};
    return mixRgb(S[season & 3], {70, 46, 52}, 0.35f * smooth(0.45f, 0.08f, sunH));
}
// the sun's own colour: white-gold at noon, amber low down, a fresher green-white in the spring leaves
inline Rgb sunColour(int season, float sunH) {
    static const Rgb S[4] = {{244, 255, 214}, {255, 244, 206}, {255, 214, 150}, {246, 248, 252}};
    return mixRgb(S[season & 3], {255, 198, 142}, smooth(0.5f, 0.08f, sunH));
}
// mist: grey-blue and cool by night, pale at midday, rosy-gold at dawn
inline Rgb mistColour(float day, float sunH, bool rising) {
    const Rgb night{58, 72, 108}, pale{228, 238, 238}, dawn{255, 214, 186};
    Rgb c = mixRgb(night, pale, smooth(0.1f, 0.85f, day));
    return mixRgb(c, dawn, (rising ? 0.55f : 0.3f) * smooth(0.55f, 0.1f, std::fabs(sunH)) * smooth(0.1f, 0.5f, day));
}

// ================================================================== the pictures: periodic noise, so they repeat without a seam
inline float latN(int ix, int iy, int cells, uint32_t seed) {
    const int x = ((ix % cells) + cells) % cells, y = ((iy % cells) + cells) % cells;
    return (float)(hash2(x, y, seed) & 1023u) / 1023.f;
}
inline float valueN(float u, float v, int cells, uint32_t seed) {  // u, v in 0..1 (one period)
    const float fx = u * cells, fy = v * cells;
    const int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
    float tx = fx - ix, ty = fy - iy;
    tx = tx * tx * (3.f - 2.f * tx);
    ty = ty * ty * (3.f - 2.f * ty);
    const float a = latN(ix, iy, cells, seed), b = latN(ix + 1, iy, cells, seed), c = latN(ix, iy + 1, cells, seed), d = latN(ix + 1, iy + 1, cells, seed);
    return (a + (b - a) * tx) * (1.f - ty) + (c + (d - c) * tx) * ty;
}
inline float fbmN(float u, float v, int base, int oct, uint32_t seed) {
    float s = 0.f, a = 0.5f, tot = 0.f;
    for (int o = 0; o < oct; o++, a *= 0.5f, base *= 2) { s += a * valueN(u, v, base, seed + (uint32_t)o * 17u); tot += a; }
    return s / tot;
}
inline float worleyN(float u, float v, int cells, uint32_t seed) {  // distance to the nearest of a jittered point per cell, 0 at a point .. about 1
    const float fx = u * cells, fy = v * cells;
    const int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
    float best = 9.f;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const int cx = ix + dx, cy = iy + dy;
            const int wx = ((cx % cells) + cells) % cells, wy = ((cy % cells) + cells) % cells;
            const uint32_t h = hash2(wx, wy, seed);
            const float px = cx + 0.15f + 0.7f * (float)(h & 255u) / 255.f, py = cy + 0.15f + 0.7f * (float)((h >> 8) & 255u) / 255.f;
            best = std::min(best, std::sqrt((fx - px) * (fx - px) + (fy - py) * (fy - py)));
        }
    return std::min(1.f, best);
}

// the canopy: clusters of leaves (soft round blobs of every size) seen from below against the sky. 0 = sky shows through, 1 = leaf
inline float canopyField(float u, float v) {
    const float w1 = valueN(u, v, 3, 901u), w2 = valueN(u, v, 3, 902u);
    const float uu = u + 0.06f * (w1 - 0.5f), vv = v + 0.06f * (w2 - 0.5f);  // a gentle warp: the clusters are not round
    const float big = 1.f - worleyN(uu, vv, 6, 311u) * 1.15f;                 // the big clusters
    const float mid = 1.f - worleyN(uu, vv, 13, 733u) * 1.25f;                // the leaf bunches
    const float fine = valueN(uu, vv, 36, 457u);                              // single leaves and gaps between them
    const float f = 0.46f * big + 0.30f * mid + 0.24f * fine;
    return f;
}
// tile size N, with a border of one texel all round holding the wrapped neighbours (so linear filtering is seamless): the picture is (N + 2) square
inline Img bakeBordered(int N, const std::function<u32(float, float, int, int)>& fn) {
    Img im(N + 2, N + 2);
    for (int y = 0; y < N + 2; y++)
        for (int x = 0; x < N + 2; x++) {
            const int sx = ((x - 1) % N + N) % N, sy = ((y - 1) % N + N) % N;
            im.set(x, y, fn((sx + 0.5f) / N, (sy + 0.5f) / N, sx, sy));
        }
    return im;
}
inline u32 argb(int r, int g, int b, int a) { return ((u32)std::max(0, std::min(255, a)) << 24) | ((u32)std::max(0, std::min(255, r)) << 16) | ((u32)std::max(0, std::min(255, g)) << 8) | (u32)std::max(0, std::min(255, b)); }

// the pictures are posterized: a few levels of alpha with an ordered dither between them (a 4 x 4 Bayer pattern, which tiles because 4 divides the repeat), so a layer has the
// crisp stepped edges of the game's own pixel art, and is drawn with nearest filtering at a whole number of pixels per texel
inline float bayer4(int x, int y) {
    static const int B[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    return ((float)B[(y & 3) * 4 + (x & 3)] + 0.5f) / 16.f;
}
inline float quant(float v, int levels, int x, int y) {
    const float t = clamp01(v) * (float)(levels - 1);
    const float f = std::floor(t);
    return std::min((float)(levels - 1), f + (t - f > bayer4(x, y) ? 1.f : 0.f)) / (float)(levels - 1);
}
// shade under the leaves: white with the shade in its alpha (the draw colours it), clear where the sky shows through
inline Img bakeShade(int N) {
    return bakeBordered(N, [](float u, float v, int x, int y) {
        const float f = canopyField(u, v);
        const float a = smooth(0.40f, 0.60f, f);
        return argb(255, 255, 255, (int)(quant(a, 3, x, y) * 255.f));
    });
}
// the sun's light coins on the ground, exactly where the shade has its gaps: brightest at the heart of a gap, with a soft rim and a few glints
inline Img bakeSpots(int N) {
    return bakeBordered(N, [](float u, float v, int x, int y) {
        const float f = canopyField(u, v);
        const float gap = 1.f - smooth(0.26f, 0.48f, f);                                    // 1 deep in a gap, 0 under leaves
        float k = gap * gap;
        const float glint = smooth(0.78f, 0.95f, valueN(u, v, 48, 1201u)) * gap * 0.9f;      // small bright points inside the gaps
        k = std::min(1.f, k * 0.85f + glint);
        return argb(255, 255, 255, (int)(quant(k, 4, x, y) * 255.f));
    });
}
// mist: soft drifting banks, thicker in lumps. White, alpha = density
inline Img bakeMist(int N) {
    return bakeBordered(N, [](float u, float v, int x, int y) {
        const float wu = 0.10f * (valueN(u, v, 2, 5u) - 0.5f), wv = 0.10f * (valueN(u, v, 2, 6u) - 0.5f);
        const float m = fbmN(u + wu, v + wv, 3, 5, 77u);
        const float a = smooth(0.30f, 0.78f, m);
        return argb(255, 255, 255, (int)(quant(a * a * 0.95f, 5, x, y) * 255.f));
    });
}
constexpr int BEAM_W = 40, BEAM_H = 160;
// a shaft of light: a soft bell across (with faint streaks along it) that starts gently at the canopy and fades away towards the ground. White, alpha = brightness
inline Img bakeBeam() {
    Img im(BEAM_W, BEAM_H);
    for (int y = 0; y < BEAM_H; y++)
        for (int x = 0; x < BEAM_W; x++) {
            const float cx = ((x + 0.5f) / BEAM_W - 0.5f) * 2.f;               // -1..1
            const float widen = 0.78f + 0.22f * ((y + 0.5f) / BEAM_H);          // a little wider at the foot
            const float p = std::fabs(cx) / widen;
            float prof = 1.f - smooth(0.25f, 1.f, p);
            prof *= prof;
            const float streak = 0.72f + 0.28f * valueN((x + 0.5f) / BEAM_W, 0.5f, 7, 31u + (uint32_t)(y / 40) * 13u);
            const float t = (y + 0.5f) / BEAM_H;
            const float vert = smooth(0.0f, 0.12f, t) * (1.f - smooth(0.35f, 1.f, t));
            im.set(x, y, argb(255, 255, 255, (int)(prof * streak * vert * 255.f)));
        }
    return im;
}
constexpr int GLOW_W = 32, GLOW_H = 16;
// a soft pool of light on the ground where a shaft lands: an ellipse, brightest at the heart
inline Img bakeGlow() {
    Img im(GLOW_W, GLOW_H);
    for (int y = 0; y < GLOW_H; y++)
        for (int x = 0; x < GLOW_W; x++) {
            const float dx = ((x + 0.5f) / GLOW_W - 0.5f) * 2.f, dy = ((y + 0.5f) / GLOW_H - 0.5f) * 2.f;
            const float r = std::sqrt(dx * dx + dy * dy), a = std::pow(1.f - smooth(0.f, 1.f, r), 1.6f);
            im.set(x, y, argb(255, 255, 255, (int)(a * 255.f)));
        }
    return im;
}
constexpr int VIG_W = 64, VIG_H = 36;
inline Img bakeVignette() {
    Img im(VIG_W, VIG_H);
    for (int y = 0; y < VIG_H; y++)
        for (int x = 0; x < VIG_W; x++) {
            const float dx = ((x + 0.5f) / VIG_W - 0.5f) * 2.f, dy = ((y + 0.5f) / VIG_H - 0.5f) * 2.f;
            const float r = std::sqrt(dx * dx * 0.8f + dy * dy * 1.1f);
            const float a = std::pow(smooth(0.45f, 1.35f, r), 1.25f);
            im.set(x, y, argb(255, 255, 255, (int)(a * 255.f)));
        }
    return im;
}

// ================================================================== the mesh: a scrolling, world anchored layer, cut so that no cell crosses a repeat of the picture
struct Vtx { float x, y, u, v; uint8_t r, g, b, a; };
struct Mesh {
    std::vector<Vtx> v;
    std::vector<int> idx;
    void clear() { v.clear(); idx.clear(); }
};
struct TileMap {
    float tile = 192.f;           // the size, on screen, of one repeat of the picture
    float scrollX = 0.f, scrollY = 0.f;  // how far the picture has slid over the land
    int N = 128;                  // texels in one repeat (the baked picture is N + 2 with its border)
};
// colour at a world point as r, g, b, a (0..255); a cell whose four corners all have alpha 0 is left out
using ColorFn = std::function<void(float wx, float wy, uint8_t* rgba)>;

inline void addLines(std::vector<float>& L, float origin, float step, float shift, float lo, float hi) {  // the screen lines where (origin + s + shift) is a multiple of step
    const int k0 = (int)std::floor((origin + lo + shift) / step), k1 = (int)std::ceil((origin + hi + shift) / step);
    for (int k = k0; k <= k1; k++) {
        const float s = k * step - shift - origin;
        if (s > lo + 1e-3f && s < hi - 1e-3f) L.push_back(s);
    }
}
inline void buildTiled(Mesh& m, float camX, float camY, float W, float H, float lattice, const TileMap& tm, const ColorFn& col) {
    std::vector<float> xs{0.f, W}, ys{0.f, H};
    addLines(xs, camX, lattice, 0.f, 0.f, W);
    addLines(xs, camX, tm.tile, tm.scrollX, 0.f, W);
    addLines(ys, camY, lattice, 0.f, 0.f, H);
    addLines(ys, camY, tm.tile, tm.scrollY, 0.f, H);
    auto tidy = [](std::vector<float>& L) {
        std::sort(L.begin(), L.end());
        std::vector<float> o;
        for (float s : L)
            if (o.empty() || s - o.back() > 0.01f) o.push_back(s);
        L.swap(o);
    };
    tidy(xs);
    tidy(ys);
    const float texN = (float)(tm.N + 2);
    auto tc = [&](float u) { return (1.f + u * tm.N) / texN; };  // a position in one repeat (0..1) -> the texture coordinate inside the border
    for (size_t j = 0; j + 1 < ys.size(); j++)
        for (size_t i = 0; i + 1 < xs.size(); i++) {
            const float x0 = xs[i], x1 = xs[i + 1], y0 = ys[j], y1 = ys[j + 1];
            const float cx = (x0 + x1) * 0.5f + camX + tm.scrollX, cy = (y0 + y1) * 0.5f + camY + tm.scrollY;
            const float nx = std::floor(cx / tm.tile), ny = std::floor(cy / tm.tile);
            const float ul = (x0 + camX + tm.scrollX) / tm.tile - nx, ur = (x1 + camX + tm.scrollX) / tm.tile - nx;
            const float vt = (y0 + camY + tm.scrollY) / tm.tile - ny, vb = (y1 + camY + tm.scrollY) / tm.tile - ny;
            const float px[4] = {x0, x1, x0, x1}, py[4] = {y0, y0, y1, y1}, pu[4] = {ul, ur, ul, ur}, pv[4] = {vt, vt, vb, vb};
            Vtx q[4];
            bool any = false;
            for (int k = 0; k < 4; k++) {
                uint8_t c[4] = {255, 255, 255, 0};
                col(px[k] + camX, py[k] + camY, c);
                if (c[3]) any = true;
                q[k] = {px[k], py[k], tc(std::max(0.f, std::min(1.f, pu[k]))), tc(std::max(0.f, std::min(1.f, pv[k]))), c[0], c[1], c[2], c[3]};
            }
            if (!any) continue;
            const int base = (int)m.v.size();
            for (int k = 0; k < 4; k++) m.v.push_back(q[k]);
            const int I[6] = {0, 1, 2, 1, 3, 2};
            for (int k = 0; k < 6; k++) m.idx.push_back(base + I[k]);
        }
}

// a shaft of light: a skewed quad from the canopy down towards the ground, textured with the beam; (x, y) is the top centre, in screen coordinates
inline void addBeam(Mesh& m, float x, float y, float width, float length, float slope, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const int base = (int)m.v.size();
    const float dx = slope * length;
    m.v.push_back({x - width * 0.5f, y, 0.f, 0.f, r, g, b, a});
    m.v.push_back({x + width * 0.5f, y, 1.f, 0.f, r, g, b, a});
    m.v.push_back({x - width * 0.5f + dx, y + length, 0.f, 1.f, r, g, b, a});
    m.v.push_back({x + width * 0.5f + dx, y + length, 1.f, 1.f, r, g, b, a});
    const int I[6] = {0, 1, 2, 1, 3, 2};
    for (int k = 0; k < 6; k++) m.idx.push_back(base + I[k]);
}

// an axis aligned quad textured with the whole picture (a pool of light, the vignette)
inline void addQuad(Mesh& m, float cx, float cy, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const int base = (int)m.v.size();
    m.v.push_back({cx - w * 0.5f, cy - h * 0.5f, 0.f, 0.f, r, g, b, a});
    m.v.push_back({cx + w * 0.5f, cy - h * 0.5f, 1.f, 0.f, r, g, b, a});
    m.v.push_back({cx - w * 0.5f, cy + h * 0.5f, 0.f, 1.f, r, g, b, a});
    m.v.push_back({cx + w * 0.5f, cy + h * 0.5f, 1.f, 1.f, r, g, b, a});
    const int I[6] = {0, 1, 2, 1, 3, 2};
    for (int k = 0; k < 6; k++) m.idx.push_back(base + I[k]);
}


// ================================================================== putting it together: everything one frame of the forest's light and air is made of
struct Frame {
    float camX = 0, camY = 0, W = 400, H = 225;
    float tod = 0.25f;                 // the time of day (see sunHeight)
    float day = 1.f;                   // daylight 0..1
    int season = 1;
    float timeAcc = 0, windT = 0;
    float skyCover = 0, storm = 0, damp = 0;  // cloud 0..1, rain strength 0..1, how damp the wood is after rain 0..1
    float moon = 0.5f;                 // the moon's fullness 0..1
    float fk = 1.f;                    // the forest's share of the ground here (0 elsewhere), times the master setting
    float kDapple = 1.f, kMist = 1.f, kShafts = 1.f;  // the three sliders
    float hunterCanopy = 0.f;          // how thick the canopy is over the hunter (smoothed), for the vignette
    float kChar = 1.f;                 // how far the wood's regional character tints the light and air (0 = none)
    float focusX = -1e9f, focusY = -1e9f;  // the hunter, in the world: the dappled light thins out around him so he stays easy to read
};
struct Mote { float x, y; uint8_t a; };
struct Layers {
    Mesh shadeA, shadeB, spotsA, spotsB, mistA, mistB, beams, pools;  // (pools: where each shaft lands)
    uint8_t shadeRGB[3] = {0, 0, 0}, spotRGB[3] = {255, 255, 255}, mistRGB[3] = {255, 255, 255}, beamRGB[3] = {255, 230, 170}, vigRGB[3] = {6, 18, 14};
    float vigAlpha = 0.f;  // 0..255
    std::vector<Mote> motes;
    bool moonLit = false;
    void clear() { shadeA.clear(); shadeB.clear(); spotsA.clear(); spotsB.clear(); mistA.clear(); mistB.clear(); beams.clear(); pools.clear(); motes.clear(); vigAlpha = 0.f; moonLit = false; }
};
inline uint8_t u8(float v) { return (uint8_t)std::max(0.f, std::min(255.f, v + 0.5f)); }

// the tint a region gives a layer (kind 0 shade, 1 the sun's coins, 2 mist): pine wood cool, mossy dells green, oak woods warm, meadows none; k scales it
inline void regionTint(const Fields& F, float wx, float wy, int kind, float k, uint8_t* c) {
    static const float T[3][4][3] = {{{0.82f, 0.93f, 1.0f}, {0.80f, 1.0f, 0.88f}, {1.0f, 0.90f, 0.78f}, {1.f, 1.f, 1.f}},
                                     {{0.88f, 0.96f, 1.0f}, {0.90f, 1.0f, 0.80f}, {1.0f, 0.92f, 0.72f}, {1.f, 1.f, 1.f}},
                                     {{0.86f, 0.92f, 1.0f}, {0.88f, 1.0f, 0.92f}, {1.0f, 0.93f, 0.84f}, {1.f, 1.f, 1.f}}};
    float w[4];
    regionAt(F, wx, wy, w);
    for (int ch = 0; ch < 3; ch++) {
        float t = 0.f;
        for (int r = 0; r < 4; r++) t += w[r] * T[kind][r][ch];
        c[ch] = u8(255.f * (1.f + (t - 1.f) * k));
    }
}

inline void composeLayers(const Fields& F, const Frame& f, Layers& L) {
    L.clear();
    if (!F.ok() || f.fk < 0.02f) return;
    const float sunH = sunHeight(f.tod);
    const bool rising = sunRising(f.tod);
    // ---- dappled light under the canopy: a shade layer with the sky's gaps in it, the sun's coins in the gaps, and a second, finer pair sliding the other way (the shimmer)
    const float dap = dappleStrength(sunH, f.skyCover, f.storm) * f.fk * f.kDapple;
    if (dap > 0.01f) {
        const Rgb sh = shadeColour(f.season, sunH), sc = sunColour(f.season, sunH);
        L.shadeRGB[0] = u8(sh.r); L.shadeRGB[1] = u8(sh.g); L.shadeRGB[2] = u8(sh.b);
        L.spotRGB[0] = u8(sc.r); L.spotRGB[1] = u8(sc.g); L.spotRGB[2] = u8(sc.b);
        // (the pictures are posterized and drawn with nearest filtering: one texel is one pixel in the first layer and two in the second, and they slide a whole pixel at a time)
        TileMap A{128.f, std::floor(f.windT * 5.5f + 3.f * std::sin(f.timeAcc * 0.21f)), std::floor(f.windT * 1.9f + 2.f * std::cos(f.timeAcc * 0.17f)), 128};
        TileMap B{256.f, std::floor(-f.windT * 3.4f + 2.f * std::sin(f.timeAcc * 0.33f + 1.f)), std::floor(f.windT * 1.2f + 1.5f * std::cos(f.timeAcc * 0.27f)), 128};
        auto focus = [&](float wx, float wy) { const float d = std::hypot(wx - f.focusX, wy - f.focusY); return 0.3f + 0.7f * smooth(14.f, 46.f, d); };
        auto shadeFn = [&](float k) { return [&, k](float wx, float wy, uint8_t* c) {
            const float cs = smooth(0.12f, 0.70f, F.canopy.at(wx, wy)) * focus(wx, wy);
            regionTint(F, wx, wy, 0, f.kChar, c);
            c[3] = u8(178.f * dap * cs * k);
        }; };
        auto spotFn = [&](float k) { return [&, k](float wx, float wy, uint8_t* c) {
            const float cn = F.canopy.at(wx, wy);
            const float cs = smooth(0.12f, 0.42f, cn) * (1.f - 0.45f * smooth(0.72f, 1.f, cn)) * focus(wx, wy);  // coins need a canopy to come through, and thin out in the deepest wood
            regionTint(F, wx, wy, 1, f.kChar, c);
            c[3] = u8(98.f * dap * cs * k);
        }; };
        buildTiled(L.shadeA, f.camX, f.camY, f.W, f.H, 16.f, A, shadeFn(1.f));
        buildTiled(L.shadeB, f.camX, f.camY, f.W, f.H, 16.f, B, shadeFn(0.42f));
        buildTiled(L.spotsA, f.camX, f.camY, f.W, f.H, 16.f, A, spotFn(1.f));
        buildTiled(L.spotsB, f.camX, f.camY, f.W, f.H, 16.f, B, spotFn(0.45f));
        L.vigAlpha = 135.f * dap * smooth(0.30f, 0.90f, f.hunterCanopy);
    }
    // ---- mist: two banks sliding past each other, gathering where the air is wet and thinning under the thickest crowns
    const float M = mistAmount(sunH, rising, f.damp, f.skyCover, f.storm) * f.fk * f.kMist;
    if (M > 0.01f) {
        const Rgb mc = mistColour(f.day, sunH, rising);
        L.mistRGB[0] = u8(mc.r); L.mistRGB[1] = u8(mc.g); L.mistRGB[2] = u8(mc.b);
        TileMap A{256.f, std::floor(f.timeAcc * 1.7f + f.windT * 2.6f), std::floor(f.timeAcc * 0.55f), 128};
        TileMap B{256.f, std::floor(-f.timeAcc * 1.1f + f.windT * 1.4f + 100.f), std::floor(f.timeAcc * 0.38f + 150.f), 128};
        auto mistFn = [&](float k) { return [&, k](float wx, float wy, uint8_t* c) {
            const float wet = F.wet.at(wx, wy), cn = F.canopy.at(wx, wy);
            float rw[4];
            regionAt(F, wx, wy, rw);
            const float a = M * (0.07f + 0.26f * smooth(0.08f, 0.6f, cn) + 0.67f * smooth(0.04f, 0.55f, wet)) * k * (1.f + f.kChar * (0.30f * rw[REG_DELL] - 0.10f * rw[REG_MEADOW]));  // a mossy dell holds more mist
            regionTint(F, wx, wy, 2, f.kChar, c);
            c[3] = u8(225.f * a);
        }; };
        buildTiled(L.mistA, f.camX, f.camY, f.W, f.H, 24.f, A, mistFn(1.f));
        buildTiled(L.mistB, f.camX, f.camY, f.W, f.H, 24.f, B, mistFn(0.75f));
    }
    // ---- shafts of light through gaps in the crowns, by day with the sun and at night with a bright moon; dust and pollen drift in them
    float sh = shaftStrength(sunH, f.skyCover, f.storm, M / std::max(0.01f, f.fk * f.kMist)) * f.fk * f.kShafts;
    float slope = beamSlope(f.tod);
    if (sunH < 0.02f) {  // the moon, half a day behind the sun: pale, steady and much fainter
        const float lt = std::fmod(f.tod + 0.5f, 1.f), mh = sunHeight(lt);
        sh = smooth(0.03f, 0.25f, mh) * smooth(0.5f, 0.9f, 1.f - f.day) * f.moon * 0.6f * (1.f - f.storm) * (1.f - 0.6f * f.skyCover) * f.fk * f.kShafts;
        slope = beamSlope(lt);
        L.moonLit = true;
        L.beamRGB[0] = 150; L.beamRGB[1] = 178; L.beamRGB[2] = 255;
    } else {
        const Rgb sc = sunColour(f.season, sunH);
        L.beamRGB[0] = u8(sc.r); L.beamRGB[1] = u8(sc.g); L.beamRGB[2] = u8(sc.b);
    }
    if (sh > 0.02f) {
        const float SC = 96.f;
        const int cx0 = (int)std::floor((f.camX - 140.f) / SC), cx1 = (int)std::floor((f.camX + f.W + 140.f) / SC);
        const int cy0 = (int)std::floor((f.camY - 260.f) / SC), cy1 = (int)std::floor((f.camY + f.H + 40.f) / SC);
        const float len0 = 78.f + 62.f * (1.f - smooth(0.0f, 0.85f, std::fabs(sunHeight(L.moonLit ? std::fmod(f.tod + 0.5f, 1.f) : f.tod))));  // a low light reaches further (but never across the screen)
        for (int cy = cy0; cy <= cy1; cy++)
            for (int cx = cx0; cx <= cx1; cx++) {
                const uint32_t h = hash2(cx, cy, 5309u);
                if (h % 100u >= (L.moonLit ? 58u : 40u)) continue;  // (a bit more of them by moonlight: they are the one light there is)
                const float wx = cx * SC + (float)((h >> 8) & 63u), wy = cy * SC + (float)((h >> 14) & 63u);
                const float cn = F.canopy.at(wx, wy + 30.f);
                const float w = smooth(0.32f, 0.62f, cn) * (1.f - 0.3f * smooth(0.92f, 1.f, cn));
                if (w < 0.05f) continue;
                const float ph = (float)((h >> 20) & 255u) * 0.0246f;
                const float pulse = 0.66f + 0.34f * std::sin(f.timeAcc * 0.33f + ph);
                const float width = 15.f + (float)((h >> 4) & 15u) * 1.4f;
                const float len = len0 * (0.8f + 0.4f * (float)((h >> 12) & 15u) / 15.f);
                const float sl = slope + 0.035f * std::sin(f.windT * 0.9f + ph) * (0.4f + 0.6f * 1.f);
                const float a = 170.f * sh * w * pulse;
                if (a < 3.f) continue;
                const float tx = wx - f.camX, ty = wy - f.camY;
                if (tx + std::fabs(sl * len) + width < -4.f || tx - std::fabs(sl * len) - width > f.W + 4.f || ty + len < -4.f || ty > f.H + 4.f) continue;
                addBeam(L.beams, tx, ty, width * 1.9f, len, sl, L.beamRGB[0], L.beamRGB[1], L.beamRGB[2], u8(a * 0.4f));  // a wide faint halo
                addBeam(L.beams, tx, ty, width, len, sl, L.beamRGB[0], L.beamRGB[1], L.beamRGB[2], u8(a));               // and the brighter core
                addQuad(L.pools, tx + sl * len, ty + len, width * 2.5f, width * 1.0f, L.beamRGB[0], L.beamRGB[1], L.beamRGB[2], u8(a * (L.moonLit ? 0.62f : 0.5f)));  // and the pool of light where it lands
                for (int m = 0; m < 5; m++) {  // motes: each drifts slowly down the beam and sways across it
                    const uint32_t hm = hash2(cx * 7 + m, cy, 8123u);
                    const float u = std::fmod(f.timeAcc * (0.025f + 0.02f * (float)(hm & 7u) / 7.f) + (float)((hm >> 4) & 255u) / 255.f, 1.f);
                    const float lat = (((float)((hm >> 12) & 255u) / 255.f) - 0.5f) * width * 0.7f + 3.f * std::sin(f.timeAcc * 0.7f + (float)m * 1.9f + ph);
                    const float tw = 0.55f + 0.45f * std::sin(f.timeAcc * 2.1f + (float)m * 2.7f + ph);
                    const float fade = std::sin(3.1416f * u);
                    L.motes.push_back({tx + sl * len * u + lat, ty + len * u, u8(210.f * sh * w * tw * fade)});
                }
            }
    }
}

}  // namespace fatmos
