// game_render_world.cpp - drawing the world: ground, props, animals, the hunter, weather and light.
#include <unordered_map>
#include <cstdio>
#include "core/game.hpp"
#include "core/logic_util.hpp"
#include "art/desert_tiles.hpp"
#include "art/mountain_face.hpp"


// ================================================================= ground edge blending
// which ground tiles blend into each other (tile_edges.hpp); everything else (water, ice, cliffs, interiors) keeps its hard edge
// in the v2 desert the dunes are drawn by the dune light (a smooth overlay that follows the crests), so a dune tile is plain sand underneath: the tile grid
// would show through otherwise, as rectangles of a different sand. (Set at the start of every frame.)
static bool s_dunesAreSand = false;
static bool s_desertStone = false;  // the desert's stone ground is sandstone hardpan (its own sprites and blend class), never the grey rock of the mountains
// the tile (tx, ty)'s piece of a baked 8x8-tile chunk texture. toTex() doubles an image of up to 128x128 under the hi-res setting (on by default), so the texture
// may be 2x the size of the image it was baked from: the source rect has to follow the texture's real size
static SDL_Rect chunkSrc(SDL_Texture* t, int tx, int ty) {
    int tw = 8 * TS;
    SDL_QueryTexture(t, nullptr, nullptr, &tw, nullptr);
    const int k = std::max(1, tw / (8 * TS));
    return SDL_Rect{(tx & 7) * TS * k, (ty & 7) * TS * k, TS * k, TS * k};
}
static bool s_snowEdges = false;    // the snowfield's baked ground tone (snowToneChunk) draws the loose / packed snow border itself, in world pixels, so blendEdges skips that pair
// swampTile: the tile-faithful look (the noise sampled on 2 x 2 pixel cells) against the finer, smoother one; swampDither: Bayer-dithered gradients (on) or flat bands with hard edges (off)
static inline int swAnimFrame(const World& w, float clock, float ph) { return w.tune.swampAnim > 0.5f ? swFrame(clock, ph) : 0; }  // which frame of a swamp sprite loop (0 = still, with the animation switched off)
static inline bool swTileOn(const World& w) { return w.tune.swampTile > 0.5f; }
static inline bool swDitherOn(const World& w) { return w.tune.swampDither > 0.5f; }  // Bayer-dithered gradients (the retro look) against flat bands
static inline uint32_t swKey(const World& w) { return w.genCount * 4u + (swTileOn(w) ? 1u : 0u) + (swDitherOn(w) ? 2u : 0u); }  // what the baked swamp chunks were made for
// The swamp's grass is the forest's dark grass tile, a bright lime that jumps out of the mud and the murk: here it is multiplied toward a dull, yellowish olive.
static inline bool swGrassMod(const World& w, Uint8& r, Uint8& g, Uint8& b) {
    if (w.mapId != B_SWAMP || w.tune.swampGrass < 0.02f) return false;
    const float k = clampf(w.tune.swampGrass, 0.f, 1.f);
    r = (Uint8)(255.f + k * (236.f - 255.f)), g = (Uint8)(255.f + k * (184.f - 255.f)), b = (Uint8)(255.f + k * (196.f - 255.f));
    return true;
}
static const uint8_t BAYER4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
static bool s_swMoss = false;       // the swamp's baked edges draw the moss/mud line: blendEdges leaves the moss strip off the mud
static bool s_swTrail = false;      // the swamp's baked trails draw their own edge: blendEdges leaves the dirt lip off the mud and the moss
// the desert's tile pieces (art/desert_tiles.hpp), by what is in them. Walking the whole desert makes about 26,000 of them, which is far more than a screen needs: the ones not used
// for three seconds are thrown away (see renderWorld), so what is kept follows the view
struct DtPiece { Spr spr; uint32_t used = 0; };
static std::unordered_map<uint64_t, DtPiece> s_dtCache;
static uint32_t s_dtFrame = 0;
static bool s_desertBeds = false;   // the desert drawn from tiles: a dry riverbed blends like the hardpan (clay)
static bool s_desertEdges = false;  // the desert's baked detail draws the stone creeping over the sand itself (desertDetailChunk), so the tile strip of blendEdges stays out of it
static int blendClass(uint8_t t) {
    switch (t) {
        case T_GRASS: return BL_GRASS;
        case T_DARK: return BL_DARK;
        case T_LEAF: return BL_LEAF;
        case T_NEEDLES: return BL_NEEDLES;
        case T_MOSS: return BL_MOSS;
        case T_BANK: return BL_BANK;
        case T_ROOTS: return BL_NEEDLES;  // (never generated any more; an old map would show needles)
        case T_DIRT: return BL_DIRT;
        case T_SAND: return BL_SAND;
        case T_DUNE: return s_dunesAreSand ? BL_SAND : BL_DUNE;
        case T_MUD: return BL_MUD;
        case T_SNOW: return BL_SNOW;
        case T_SNOWP: return BL_SNOWP;
        case T_STONE: return s_desertStone ? BL_DSTONE : BL_STONE;
        case T_COBBLE: return BL_COBBLE;  // the town's paving: grows over the grass and the dirt roads with a kerb line (tile_edges.hpp)
        case T_ICE: return BL_ICE;  // never grows over anything (lowest priority, no texture of its own to grow), only receives the snow round a lake
        default: return -1;
    }
}
// draws, over tile (tx, ty), the texture of every neighbouring ground type of a higher priority, grown a few pixels into it
// A town prop's animated pieces: each overlay is drawn at its offset in the prop's picture; the frame comes from the game clock or the wind clock
// (tadv::Anim), so hems, hides, flowers, flags and bunting speed up in a gale.
void Game::drawTownAnims(const std::vector<TownAnimSpr>& v, const Spr& base, float wx, float wy) {
    for (const TownAnimSpr& an : v) {
        const int n = (int)an.f.size();
        if (n == 0) continue;
        const float clk = an.clock == 1 ? windT : timeAcc;
        const int fi = (((int)floorf((clk + an.phase) * an.fps) % n) + n) % n;
        sprW(an.f[fi], wx - (float)base.ax + (float)an.ox, wy - (float)base.ay + (float)an.oy);
    }
}

void Game::blendEdges(int tx, int ty, int sx, int sy, int cls, uint32_t h) {
    static const int DX[8] = {0, 1, 0, -1, 1, 1, -1, -1}, DY[8] = {-1, 0, 1, 0, -1, 1, 1, -1};  // N E S W NE SE SW NW
    int nc[8], present = 0;
    for (int d = 0; d < 8; d++) {
        const int nx = tx + DX[d], ny = ty + DY[d];
        nc[d] = (nx >= 0 && ny >= 0 && nx < MW && ny < MH) ? blendClass(world.tile[ny][nx]) : -1;
        if (s_desertBeds && nc[d] == BL_SAND && world.wadi[ny][nx] >= 128) nc[d] = BL_DSTONE;
        if (nc[d] >= 0 && BLEND_PRIO[nc[d]] > BLEND_PRIO[cls]) present |= 1 << nc[d];
    }
    if (s_snowEdges && (cls == BL_SNOW || cls == BL_SNOWP)) present &= ~((1 << BL_SNOW) | (1 << BL_SNOWP));
    if (s_swTrail && (cls == BL_MUD || cls == BL_DARK)) present &= ~(1 << BL_DIRT);  // (the swamp's trail edge is baked in world pixels: swampTrailChunk)
    if (s_swMoss && cls == BL_MUD) present &= ~(1 << BL_DARK);  // (the moss's edge over the mud is baked in world pixels too: swampEdgeChunk)
    if (s_desertEdges && cls == BL_SAND) present &= ~(1 << BL_DSTONE);  // (the sand's edge against stone is drawn by the baked desert detail: a noise-shaped edge in world pixels)
    if (!present) return;
    for (int pass = 0; pass < BL_COUNT; pass++) {  // lowest priority first, so the highest ends up on top
        int c = -1;
        for (int k = 0; k < BL_COUNT; k++)
            if ((present >> k & 1) && (c < 0 || BLEND_PRIO[k] < BLEND_PRIO[c])) c = k;
        if (c < 0) break;
        present &= ~(1 << c);
        int cfg = 0;
        for (int d = 0; d < 8; d++)
            if (nc[d] == c) cfg |= 1 << d;
        if (const Spr* s = A.blend.get(ren, c, (int)(h % 7), cfg, (int)((h >> 5) & 3))) {
            Uint8 gr, gg, gb;
            const bool gt = (c == BL_GRASS || c == BL_DARK) && s->t && swGrassMod(world, gr, gg, gb);  // the grass creeping over the mud wears the swamp tint too
            if (gt) SDL_SetTextureColorMod(s->t, gr, gg, gb);
            sprS(*s, sx, sy);
            if (gt) SDL_SetTextureColorMod(s->t, 255, 255, 255);
        }
    }
}

// ================================================================= world
// How much of the snowfield's wind detail (the ripple crests and the streaks) a tile gets, 0..1.2: most on the drifted slopes, a little less on open tundra,
// little in the forest (the trees shelter the ground), half on a plateau's top, and next to nothing within a tile of a rock wall, so the lines never run up
// against the rock.
static float snowFxK(const World& w, int tx, int ty) {
    if (tx < 0 || ty < 0 || tx >= MW || ty >= MH) return 0.f;
    float k = 0.75f + 0.45f * (w.snowSlope[ty][tx] / 255.f) - 0.55f * (w.snowForest[ty][tx] / 255.f);
    if (w.plat[ty][tx] == 1) k *= 0.5f;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const int nx = tx + dx, ny = ty + dy;
            if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && w.tile[ny][nx] == T_CLIFF) return clampf(k, 0.f, 1.2f) * 0.12f;
        }
    return clampf(k, 0.f, 1.2f);
}

// The snowfield's wind on the ground: faint streaks of snow slide east across the open snow. They are fixed to the world (a grid of cells, some of them with a
// streak that runs along its cell and fades in and out), so they move with the wind, not with the camera. How many there are and how bright depends on the wind
// (a calm day has only a few), they taper away at both ends, they are drawn a piece at a time so they stop at a rock wall, a log or a tree and fade where
// snowFxK says the ground is sheltered, and they dim with the daylight and turn pale blue at night.
void Game::drawSnowDrift() {
    const float wd = clampf(wind + 0.8f * galeK, 0.f, 1.f);  // 0 calm .. 1 gale
    const float dens = 0.14f + 0.6f * wd;                     // the share of cells that carry a streak
    const float dl = daylight();
    const float bright = (0.35f + 0.65f * wd) * (0.45f + 0.55f * dl), cool = 1.f - dl;
    const int CW = 64, CH = 34, SEG = 6;
    const u32 wr = (u32)(255 - 55 * cool), wgc = (u32)(255 - 41 * cool), wb = (u32)(255 - 13 * cool);  // white by day, a pale blue by night
    for (int gy = camY / CH - 1; gy <= (camY + LH) / CH + 1; gy++)
        for (int gx = camX / CW - 1; gx <= (camX + LW) / CW + 1; gx++) {
            const uint32_t h = hash2(gx, gy, 9137u);
            if ((float)(h >> 2 & 255u) / 255.f >= dens) continue;
            const int len = 22 + (int)(h >> 4 & 15u) * 3;
            const float span = (float)(CW + len), pos = fmodf(rainDrift * 0.55f + (float)(h >> 8 & 1023u), span);
            const float env = sinf(pos / span * 3.1416f);
            if (env * bright < 0.03f) continue;
            const int x = gx * CW + (int)pos - len, y = gy * CH + (int)(h >> 20 & 31u) % CH;
            if (x < 0 || y < 0) continue;
            for (int i = 0; i < SEG; i++) {
                const int x0 = x + len * i / SEG, x1 = x + len * (i + 1) / SEG, sl = x1 - x0;
                const int tx = (x0 + x1) / 2 / TS, ty = y / TS;
                if (tx >= MW || ty >= MH || (!world.tileIs(tx, ty, T_SNOW) && !world.tileIs(tx, ty, T_SNOWP)) || world.solid[ty][tx]) continue;
                const int a = (int)(160.f * env * sinf((i + 0.5f) / SEG * 3.1416f) * bright * snowFxK(world, tx, ty));  // thin at both ends
                if (a < 6) continue;
                fillRect(x0 - camX, y - camY, sl, 1, RGBA(wr, wgc, wb, a));
                if (sl > 1) fillRect(x0 + 1 - camX, y + 1 - camY, sl - 1, 1, RGBA(138, 164, 202, a * 7 / 10));
            }
        }
}

// ---- snowfield ground detail
// Two FastNoiseLite layers over the snow tiles, both stretched along the wind (east): broad drifts, a pale crest of snow where the wind has piled it up
// and a bluish shade in the hollows (dithered, so it stays pixel art), and thin ripples along the drifts, each a lit pixel with its shadow just below.
// The noise is sampled at world pixels, so a drift carries on over the tile borders instead of repeating per tile like the tile art does.
void Game::freeSnowDetail() {
    for (auto& kv : snowDetTex)
        if (kv.second) SDL_DestroyTexture(kv.second);
    snowDetTex.clear();
    for (auto& kv : snowFaceCache)
        if (kv.second.t) SDL_DestroyTexture(kv.second.t);
    snowFaceCache.clear();
}

// The rock of a snow cliff: columns of frosty basalt standing side by side, each with a lit left edge, a shaded right edge and a dark joint here and there
// where one block ends and the next begins; the columns are 3-5 px wide and laid out in world pixels (so they run on over the tile borders and do not repeat
// tile by tile), and the rock darkens towards the foot. With `cap` the top of the tile carries the snow, its lower edge scalloped.
static Img snowFaceBase(FastNoiseLite& cell, int tx, int ty, bool cap) {
    (void)cell;
    Img im(TS, TS);
    // the snowfield's rock palette (ROCK_PALS[B_SNOW]: pale frosty blue), the same stone as the icy rocks standing on the plateaus
    static const u32 TONE[3] = {HEX(0x7a86a6), HEX(0x727e9e), HEX(0x838fad)};
    static const u32 LOW[3] = {HEX(0x66739a), HEX(0x606c92), HEX(0x6d7aa0)};  // the same, darker, towards the foot
    const u32 LT = HEX(0xb2bed6), SH = HEX(0x4a5575), DK = HEX(0x3c4660);
    auto edgeOf = [](int k) { return 4 * k + (int)(hash2(k, 11, 6221u) % 3u) - 1; };  // where column k begins: 4 px apart, jittered by one
    for (int y = 0; y < TS; y++)
        for (int x = 0; x < TS; x++) {
            const int X = tx * TS + x, Y = ty * TS + y;
            int k = (X >> 2) + 1;  // the column that holds X: the last one that begins at or before it
            while (edgeOf(k) > X) k--;
            const int xin = X - edgeOf(k), w = edgeOf(k + 1) - edgeOf(k);
            const uint32_t hk = hash2(k, 5, 6223u);
            const int seg = 6 + (int)(hk % 5u), off = (int)((hk >> 8) % 11u);  // blocks 6-10 px tall, offset per column
            const bool joint = (Y + off) % seg == 0;
            const bool lowRows = y >= 10 && !cap;
            u32 c = (lowRows ? LOW : TONE)[(hk >> 4) % 3u];
            if (xin == 0) c = joint ? SH : LT;                            // lit left edge
            else if (xin == w - 1) c = DK;                                 // shaded right edge, a dark gap to the next column
            else if (joint) c = SH;                                        // a joint between two blocks
            else if (xin == w - 2 && w >= 4) c = lowRows ? SH : (Y + off) % seg == 1 ? SH : c;  // the right flank a shade darker near the gap
            else if ((hash2(X, Y, 6211u) & 31u) == 0) c = LT;              // a fleck
            im.set(x, y, c);
        }
    if (cap)
        for (int x = 0; x < TS; x++) {
            const float X = (float)(tx * TS + x);
            int d = 5 + (int)lroundf(1.6f * sinf(X * 0.83f + 0.7f) + 1.0f * sinf(X * 2.1f + 2.3f));
            d = std::max(3, std::min(8, d));
            for (int y = 0; y < d; y++) im.set(x, y, y < 2 ? HEX(0xffffff) : HEX(0xeef4fa));
            im.set(x, d, HEX(0xb9cde2));
            if (d + 1 < TS) im.set(x, d + 1, HEX(0x3c4660));
        }
    return im;
}

const Spr* Game::snowFaceSpr(int tx, int ty, bool cap, int cfg) {
    const uint64_t key = (uint64_t)(ty * MW + tx) | (uint64_t)(cfg & 255) << 24 | (uint64_t)(cap ? 1 : 0) << 32;
    if (auto it = snowFaceCache.find(key); it != snowFaceCache.end()) return &it->second;
    FastNoiseLite cell((int)(world.seed * 2654435761u + 0x3a91u));
    cell.SetNoiseType(FastNoiseLite::NoiseType_Cellular);
    cell.SetCellularDistanceFunction(FastNoiseLite::CellularDistanceFunction_Euclidean);
    cell.SetCellularReturnType(FastNoiseLite::CellularReturnType_CellValue);
    cell.SetFrequency(1.f);
    const Img base = snowFaceBase(cell, tx, ty, cap);
    const int prof = (int)(hash2(tx, ty, 6203u) & 3u);
    return &snowFaceCache.emplace(key, makeSpr(ren, bakeCliff(base, cfg, prof, CLIFF_ICE, 6), 0, 0)).first->second;  // corners rounded a little more than the old 4 px
}

SDL_Texture* Game::snowDetailChunk(int cx, int cy) {
    if (snowDetSeed != world.seed) {  // another world: the old drifts are no use
        freeSnowDetail();
        snowDetSeed = world.seed;
    }
    const int key = cy * 4096 + cx;
    if (auto it = snowDetTex.find(key); it != snowDetTex.end()) return it->second;
    constexpr int P = 8 * TS;
    FastNoiseLite drift, ripple, warp, dash;
    drift.SetSeed((int)(world.seed * 2654435761u + 0x51f0u));
    drift.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    drift.SetFractalType(FastNoiseLite::FractalType_FBm);
    drift.SetFractalOctaves(2);
    drift.SetFrequency(1.f);
    ripple.SetSeed((int)(world.seed * 2246822519u + 0x77c1u));
    ripple.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    ripple.SetFrequency(1.f);
    dash.SetSeed((int)(world.seed * 668265263u + 0x1d35u));
    dash.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    dash.SetFrequency(1.f);
    warp.SetSeed((int)(world.seed * 3266489917u + 0x2bd3u));
    warp.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2);
    warp.SetDomainWarpAmp(26.f);
    warp.SetFrequency(0.012f);
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    const float coldK = world.tune.sCold;
    Img im(P, P);
    // the pale crest of a ripple at a world pixel, 0 = none .. 1 = full: the drifts decide where ripples may form, the strongest in a drift's heart; a second slow
    // field stretched along the wind leaves gaps, so a crest is a run of dashes with soft ends and not one long line
    auto crest = [&](float wx, float wy, float broad) -> float {
        if (broad < -0.10f) return 0.f;
        if (fabsf(ripple.GetNoise(wx * 0.050f, wy * 0.21f)) >= 0.045f) return 0.f;
        const float brk = clampf((dash.GetNoise(wx * 0.10f, wy * 0.45f) + 0.12f) / 0.22f, 0.f, 1.f);
        if (brk <= 0.f) return 0.f;
        return brk * (0.4f + 0.6f * clampf((broad + 0.10f) / 0.40f, 0.f, 1.f));
    };
    // the strength of the detail on each tile (the packed snow's is lower, and it fades beside a rock face or a forest), interpolated between the tile centres at every pixel:
    // the tile-sized steps of the old per-tile alpha are gone, and a drift fades out with the same softness as it fades in
    float fxv[10][10];
    for (int j = 0; j < 10; j++)
        for (int i = 0; i < 10; i++) {
            const int tx = cx * 8 + i - 1, ty = cy * 8 + j - 1;
            fxv[j][i] = (tx >= 0 && ty >= 0 && tx < MW && ty < MH && (world.tile[ty][tx] == T_SNOW || world.tile[ty][tx] == T_SNOWP))
                            ? snowFxK(world, tx, ty) * (world.tile[ty][tx] == T_SNOWP ? 0.6f : 1.f) : -1.f;
        }
    auto fxAt = [&](int x, int y) {
        const float gx = (float)x / TS - 0.5f + 1.f, gy = (float)y / TS - 0.5f + 1.f;  // (+1: the array starts a tile before the chunk)
        const int ix = (int)floorf(gx), iy = (int)floorf(gy);
        const float fx = gx - ix, fy = gy - iy;
        const float own = fxv[std::min(9, std::max(0, y / TS + 1))][std::min(9, std::max(0, x / TS + 1))];
        auto g = [&](int i, int j) { const float v = fxv[std::min(9, std::max(0, j))][std::min(9, std::max(0, i))]; return v < 0.f ? own : v; };
        const float top = g(ix, iy) + (g(ix + 1, iy) - g(ix, iy)) * fx, bot = g(ix, iy + 1) + (g(ix + 1, iy + 1) - g(ix, iy + 1)) * fx;
        return top + (bot - top) * fy;
    };
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const float X = (float)(cx * P + x), Y = (float)(cy * P + y);
            float wx = X, wy = Y;
            warp.DomainWarp(wx, wy);
            const float broad = drift.GetNoise(wx * 0.011f, wy * 0.034f);
            const float b = (bayer[y & 3][x & 3] + 0.5f) / 16.f;
            u32 c = 0;
            // contoured, not noisy: flat tones inside a drift, the dither only along its edge (a band ~0.07 wide)
            const float sh = (-broad - 0.16f) / 0.07f, lt = (broad - 0.34f) / 0.07f;
            if (sh > 0.f) c = (sh > b || sh > 1.f) ? (-broad > 0.40f ? RGBA(138, 166, 208, 62) : RGBA(142, 170, 212, 38)) : 0u;
            else if (lt > 0.f) c = (lt > b || lt > 1.f) ? RGBA(255, 255, 255, 105) : 0u;
            if (const float cr = crest(wx, wy, broad); cr > 0.03f) c = RGBA(255, 255, 255, (int)(150.f * cr + 0.5f));
            else {  // a ripple's shadow: the pixel under a crest
                float ux = X, uy = Y - 1.f;
                warp.DomainWarp(ux, uy);
                if (const float cs = crest(ux, uy, drift.GetNoise(ux * 0.011f, uy * 0.034f)); cs > 0.03f) c = RGBA(112, 142, 194, (int)(95.f * cs + 0.5f));
            }
            if (!c && coldK > 0.02f) {  // the cold: a pale-blue wash on the open snow that thickens towards the far corners of the map (smooth: no speckle)
                const float cd = world.coldAt((int)(X / TS), (int)(Y / TS));
                if (const int ca = (int)(34.f * clampf(cd * coldK, 0.f, 1.f)); ca > 1) c = RGBA(150, 194, 250, ca);
            }
            if (c) {
                const float k = clampf(fxAt(x, y), 0.f, 1.f);
                c = (c & 0x00ffffffu) | ((u32)((c >> 24) * k + 0.5f) << 24);
            }
            im.set(x, y, c);
        }
    SDL_Texture* t = toTex(ren, im);
    snowDetTex[key] = t;
    return t;
}

// The snowfield's ground tone, baked in world pixels per 8 x 8 tiles (nothing is drawn where there is nothing to say: a chunk of one kind of snow and no trail has no texture).
// Two things are done here, both so that the ground does not show the tile grid:
//  - loose and packed snow are two tile types, so their border ran along tile edges; here the border is a noise-shaped line: the share of packed snow round a pixel (the
//    tiles' kinds, blurred over 3 x 3 tiles and interpolated between the tile centres) plus a little warped noise, cut at one half, with a dithered band along the cut. Where the
//    line leaves a tile's own kind, the other kind's colour is painted over it.
//  - a trail (World::snowTrail) is trampled snow: a noise-wobbled path with a darker rim, a tone of its own with a few darker grains and bits of earth, and a pale berm of
//    snow piled up along both sides.
// The colours are the tiles' own, and the layer is drawn without a colour mod, like the tiles, so the night's grade treats both alike.
SDL_Texture* Game::snowToneChunk(int cx, int cy) {
    if (snowDetSeed != world.seed) {
        freeSnowDetail();
        snowDetSeed = world.seed;
    }
    const int key = (2 << 28) + cy * 4096 + cx;
    if (auto it = snowDetTex.find(key); it != snowDetTex.end()) return it->second;
    constexpr int P = 8 * TS;
    auto isSnow = [&](int tx, int ty) { return tx >= 0 && ty >= 0 && tx < MW && ty < MH && (world.tile[ty][tx] == T_SNOW || world.tile[ty][tx] == T_SNOWP); };
    auto isLakeIce = [&](int tx, int ty) { return tx >= 0 && ty >= 0 && tx < MW && ty < MH && world.tile[ty][tx] == T_ICE && !world.slotFloor(tx, ty); };
    bool any = false;
    for (int ty = cy * 8; ty < cy * 8 + 8 && !any; ty++)
        for (int tx = cx * 8; tx < cx * 8 + 8; tx++)
            if (isLakeIce(tx, ty)) { any = true; break; }
    for (int ty = cy * 8 - 2; ty < cy * 8 + 10 && !any; ty++)
        for (int tx = cx * 8 - 2; tx < cx * 8 + 10; tx++) {
            if (!isSnow(tx, ty)) continue;
            if (world.snowTrail[ty][tx]) { any = true; break; }
            const uint8_t k = world.tile[ty][tx];
            for (int dy = -1; dy <= 1 && !any; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (isSnow(tx + dx, ty + dy) && world.tile[ty + dy][tx + dx] != k) { any = true; break; }
            if (any) break;
        }
    if (!any) return snowDetTex[key] = nullptr;
    FastNoiseLite nz;
    nz.SetSeed((int)(world.seed * 2654435761u + 0x4c77u));
    nz.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    nz.SetFractalType(FastNoiseLite::FractalType_FBm);
    nz.SetFractalOctaves(2);
    nz.SetFrequency(1.f);
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    // the share of packed snow round a tile (3 x 3 tiles, only the snow ones count), and whether it is a trail tile; -1 for ground that is not snow at all
    auto packedAt = [&](int tx, int ty) -> float {
        if (!isSnow(tx, ty)) return -1.f;
        float sum = 0.f, n = 0.f;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
                if (isSnow(tx + dx, ty + dy)) sum += world.tile[ty + dy][tx + dx] == T_SNOWP ? 1.f : 0.f, n += 1.f;
        return sum / n;
    };
    auto trailAt = [&](int tx, int ty) -> float { return isSnow(tx, ty) ? (world.snowTrail[ty][tx] ? 1.f : 0.f) : -1.f; };
    // a value of tile-sized cells interpolated between the tile centres at pixel (X, Y); a cell that is not snow takes the value of the pixel's own tile
    auto field = [&](auto fn, int X, int Y) {
        const int otx = X / TS, oty = Y / TS;
        const float own = std::max(0.f, fn(otx, oty));
        const float gx = (float)X / TS - 0.5f, gy = (float)Y / TS - 0.5f;
        const int ix = (int)floorf(gx), iy = (int)floorf(gy);
        const float fx = gx - ix, fy = gy - iy;
        auto g = [&](int i, int j) { const float v = fn(i, j); return v < 0.f ? own : v; };
        const float top = g(ix, iy) + (g(ix + 1, iy) - g(ix, iy)) * fx, bot = g(ix, iy + 1) + (g(ix + 1, iy + 1) - g(ix, iy + 1)) * fx;
        return top + (bot - top) * fy;
    };
    FastNoiseLite ck;
    ck.SetSeed((int)(world.seed * 2246822519u + 0x6d19u));
    ck.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    ck.SetFrequency(1.f);
    auto crackAt = [&](float X, float Y) { return fabsf(ck.GetNoise(X * 0.028f, Y * 0.09f + X * 0.05f)) < 0.032f && ck.GetNoise(X * 0.016f + 9.f, Y * 0.04f) > 0.12f; };
    Img im(P, P);
    bool drew = false;
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const int X = cx * P + x, Y = cy * P + y, tx = X / TS, ty = Y / TS;
            if (tx >= MW || ty >= MH) continue;
            if (isLakeIce(tx, ty)) {  // a lake: hairline cracks in world pixels, sparse, with a darker pixel under each (no two tiles carry the same line)
                u32 c = 0;
                if (crackAt((float)X, (float)Y)) c = RGBA(236, 250, 255, 205);
                else if (crackAt((float)X, (float)(Y - 1))) c = RGBA(74, 120, 184, 120);
                if (c) {
                    im.set(x, y, c);
                    drew = true;
                }
                continue;
            }
            if (!isSnow(tx, ty) || world.plat[ty][tx] == 1) continue;  // (a plateau's top is painted flat and pale)
            const bool packedTile = world.tile[ty][tx] == T_SNOWP, trailTile = world.snowTrail[ty][tx] != 0;
            const float b = (bayer[y & 3][x & 3] + 0.5f) / 16.f;
            const uint32_t hh = hash2(X, Y, world.seed + 8113u) & 255u;
            u32 c = 0;
            const float ft = field(trailAt, X, Y) + 0.22f * nz.GetNoise((float)X * 0.11f + 100.f, (float)Y * 0.11f) + 0.07f * nz.GetNoise((float)X * 0.4f, (float)Y * 0.4f + 50.f);
            if (ft > 0.5f) {  // the trail
                if (ft < 0.60f) c = RGBA(120, 136, 168, 210);                                                       // the trodden rim
                else c = hh < 10 ? RGBA(112, 98, 90, 205) : hh < 34 ? RGBA(150, 164, 192, 235) : RGBA(176, 190, 212, 230);  // trampled snow, a few grains, the odd bit of earth
            } else if (ft > 0.38f) c = RGBA(255, 255, 255, 190);                                                    // the berm along it
            else if (!trailTile) {
                const float fp = field(packedAt, X, Y) + 0.30f * nz.GetNoise((float)X * 0.055f, (float)Y * 0.055f) + 0.08f * nz.GetNoise((float)X * 0.21f + 31.f, (float)Y * 0.21f);
                const bool wantPacked = fp > 0.5f;
                if (wantPacked != packedTile && clampf(fabsf(fp - 0.5f) / 0.05f, 0.f, 1.f) > b)
                    c = wantPacked ? (hh < 15 ? HEX(0xb6c7d9) : hh < 28 ? HEX(0xdde8f2) : HEX(0xcad7e5)) : (hh < 15 ? HEX(0xd0dcea) : hh < 24 ? HEX(0xfffdf6) : HEX(0xeef3f8));
            }
            if (c) {
                im.set(x, y, c);
                drew = true;
            }
        }
    SDL_Texture* t = drew ? toTex(ren, im) : nullptr;
    snowDetTex[key] = t;
    return t;
}

// The foot of a snow plateau's face and the floor of a frozen gorge, baked in world pixels per 8 x 8 tiles. Under the face a skirt of scree: 2 px chips of pale and dark rock
// in a noise-ragged band that thins away from the wall, over a soft shade where the face meets the snow. On a gorge floor (ice between two walls): the shade the walls throw
// across it, hairline cracks with a dark pixel under each, and now and then a glint. These sit beside the snow ground detail, not in it: that layer is dimmed beside
// every face (snowFxK), and the foot of a face is where these are wanted at full strength.
SDL_Texture* Game::snowFootChunk(int cx, int cy) {
    if (snowDetSeed != world.seed) {
        freeSnowDetail();
        snowDetSeed = world.seed;
    }
    const int key = (1 << 28) + cy * 4096 + cx;
    if (auto it = snowDetTex.find(key); it != snowDetTex.end()) return it->second;
    constexpr int P = 8 * TS;
    auto footTile = [&](int tx, int ty) {  // plain snow with a plateau's face right above it
        return tx >= 0 && ty >= 1 && tx < MW && ty < MH && world.plat[ty][tx] == 0 && (world.tile[ty][tx] == T_SNOW || world.tile[ty][tx] == T_SNOWP) && world.tile[ty - 1][tx] == T_CLIFF && world.mesaWallAt(tx, ty - 1);
    };
    // the scree runs over two tiles: the one right under the face and the one below it (plain snow too, with no plateau or rock of its own)
    auto footRow = [&](int tx, int ty) {
        if (footTile(tx, ty)) return 1;
        if (ty >= 1 && footTile(tx, ty - 1) && tx < MW && ty < MH && world.plat[ty][tx] == 0 && !world.solid[ty][tx] && (world.tile[ty][tx] == T_SNOW || world.tile[ty][tx] == T_SNOWP)) return 2;
        return 0;
    };
    bool any = false;
    for (int ty = cy * 8; ty < cy * 8 + 8 && !any; ty++)
        for (int tx = cx * 8; tx < cx * 8 + 8; tx++)
            if (tx < MW && ty < MH && (footRow(tx, ty) || (world.tile[ty][tx] == T_ICE && world.slotFloor(tx, ty)))) { any = true; break; }
    if (!any) return snowDetTex[key] = nullptr;
    FastNoiseLite band, crack, glint;
    band.SetSeed((int)(world.seed * 2654435761u + 0x3e17u));
    band.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    band.SetFrequency(1.f);
    crack.SetSeed((int)(world.seed * 2246822519u + 0x5a2bu));
    crack.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    crack.SetFrequency(1.f);
    glint.SetSeed((int)(world.seed * 668265263u + 0x6c41u));
    glint.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    glint.SetFrequency(1.f);
    auto crackAt = [&](float X, float Y) { return fabsf(crack.GetNoise(X * 0.034f, Y * 0.12f + X * 0.03f)) < 0.075f && crack.GetNoise(X * 0.02f + 9.f, Y * 0.05f) > -0.1f; };  // hairline cracks, mostly across the gorge
    Img im(P, P);
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const int X = cx * P + x, Y = cy * P + y, tx = X / TS, ty = Y / TS;
            u32 c = 0;
            if (tx >= MW || ty >= MH) continue;
            if (const int fr = footRow(tx, ty)) {
                const int depth = Y - ty * TS + (fr == 2 ? TS : 0);  // 0 at the foot of the face .. 31
                const float dmax = 14.f + 9.f * band.GetNoise(X * 0.085f, Y * 0.21f) + 3.f * band.GetNoise(X * 0.31f + 40.f, 17.f);  // a ragged band, about a tile and a half deep
                if (depth < 3 && band.GetNoise(X * 0.16f + 77.f, Y * 0.5f) > -0.35f) c = RGBA(72, 92, 134, depth == 0 ? 120 : depth == 1 ? 84 : 46);  // the shade of the wall on the snow
                if (depth < dmax) {
                    const float fall = 1.f - depth / dmax;
                    const float dens = std::min(0.94f, 1.0f * fall + 0.20f);
                    const uint32_t g = hash2(X >> 1, Y >> 1, world.seed + 7701u);
                    if ((float)(g & 255u) / 255.f < dens) {
                        const uint32_t k = (g >> 8) & 255u;
                        c = k < 50 ? RGBA(206, 220, 240, 250) : k < 140 ? RGBA(122, 142, 184, 250) : RGBA(82, 98, 138, 250);
                        if ((Y & 1) && k >= 140) c = RGBA(62, 76, 112, 250);  // (a chip is two pixels tall: its lower row is the darker one)
                    }
                    // and now and then a bigger stone, 3 x 2 px, pale on top and dark below
                    const uint32_t hb = hash2(X / 6, Y / 4, world.seed + 7733u);
                    if ((float)(hb & 255u) < 46.f * fall) {
                        const int bx = (X / 6) * 6 + (int)((hb >> 8) % 4u), by = (Y / 4) * 4 + (int)((hb >> 12) % 3u);
                        if (X >= bx && X < bx + 3 && Y >= by && Y < by + 2) c = Y == by ? RGBA(214, 226, 244, 250) : RGBA(78, 94, 132, 250);
                    }
                }
            } else if (world.tile[ty][tx] == T_ICE && world.slotFloor(tx, ty)) {
                int dl = 1, dr = 1;
                world.slotFloor(tx, ty, &dl, &dr);
                const float eL = (float)(X - (tx - dl + 1) * TS), eR = (float)((tx + dr) * TS - X);  // pixels to the wall on each side
                const float e = std::min(eL, eR);
                if (e < 8.f) c = RGBA(58, 90, 150, (int)(128.f * (1.f - e / 8.f)));
                if (crackAt((float)X, (float)Y)) c = RGBA(244, 252, 255, 230);
                else if (crackAt((float)X, (float)(Y - 1))) c = RGBA(70, 112, 176, 190);
                else if (!c && fabsf(glint.GetNoise(X * 0.09f, Y * 0.09f + X * 0.09f)) < 0.007f) c = RGBA(255, 255, 255, 120);
            }
            im.set(x, y, c);
        }
    SDL_Texture* t = toTex(ren, im);
    snowDetTex[key] = t;
    return t;
}


// ---- desert dune light
// The dunes of the v2 desert carry World::duneTone: + towards a crest (a lit slope), - behind it (the lee, in shadow). It is per tile, so here it is interpolated
// between the tile centres at every world pixel (the lit and the shaded part separately, so a crest stays bright right up to its edge), then cut into flat
// tones with a dithered band between them, like the snowfield's drifts. The sun is nowhere in particular: the light follows the crests, not the clock.
void Game::freeDesertDetail() {
    for (auto& kv : s_dtCache)
        if (kv.second.spr.t) SDL_DestroyTexture(kv.second.spr.t);
    s_dtCache.clear();
    for (auto& kv : desDetTex)
        if (kv.second) SDL_DestroyTexture(kv.second);
    desDetTex.clear();
}

SDL_Texture* Game::desertDetailChunk(int cx, int cy) {
    if (desDetGen != world.genCount) {  // another generation (a new map, seed or setting): the baked light is no use
        freeDesertDetail();
        desDetGen = world.genCount;
    }
    const int key = cy * 4096 + cx;
    if (auto it = desDetTex.find(key); it != desDetTex.end()) return it->second;
    if (desBudget <= 0) return nullptr;  // a frame bakes only so many (about 7 ms each); this one comes on a later frame, and renderWorld has it in hand a ring ahead of the view
    desBudget--;
    constexpr int P = 8 * TS;
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    auto toneAt = [&](int tx, int ty) -> int {
        tx = std::max(0, std::min(MW - 1, tx));
        ty = std::max(0, std::min(MH - 1, ty));
        return world.duneTone[ty][tx];
    };
    // ground detail (the v2 desert, world.tune.desertGround): wind ripples laid along the dune crests, hairline cracks in the hardpan of the flats, and
    // scattered pebbles, sampled in world pixels so they run on over tile borders. Under the lit slopes, the lee shade and the riverbeds, which come first.
    const float gk = clampf(world.tune.desertGround, 0.f, 1.f);
    FastNoiseLite ripple, dash, rwarp;
    ripple.SetSeed((int)(world.seed * 2246822519u + 0x4d1fu));
    ripple.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    ripple.SetFrequency(1.f);
    dash.SetSeed((int)(world.seed * 668265263u + 0x2c77u));
    dash.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    dash.SetFrequency(1.f);
    rwarp.SetSeed((int)(world.seed * 3266489917u + 0x61a9u));
    rwarp.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2);
    rwarp.SetDomainWarpAmp(26.f);  // the ripples bend round the dune's belly, they are not ruled lines
    rwarp.SetFrequency(0.013f);
    // ground colour drift (world.tune.desertTint): broad patches of colour laid under everything else, from two slow noise fields and the zone weights: bleached
    // pans on the hardpan flats, rust in the badlands, gold on the dune seas, ochre between. Dithered, so the base tile art still shows through.
    const float tk = clampf(world.tune.desertTint, 0.f, 1.f);
    FastNoiseLite tintA, tintB, twarp;
    tintA.SetSeed((int)(world.seed * 2654435761u + 0x91b3u));
    tintA.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    tintA.SetFractalType(FastNoiseLite::FractalType_FBm);
    tintA.SetFractalOctaves(2);
    tintA.SetFrequency(0.0042f);
    tintB.SetSeed((int)(world.seed * 40503u + 0x17c5u));
    tintB.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    tintB.SetFrequency(0.011f);
    twarp.SetSeed((int)(world.seed * 2246822519u + 0x3d09u));
    twarp.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2);
    twarp.SetDomainWarpAmp(40.f);
    twarp.SetFrequency(0.006f);
    const float wca = cosf(world.duneAng), wsa = sinf(world.duneAng);
    // the desert's palette, all in one place: shade runs towards a rosy brown, light towards a warm cream, never to grey or white, so the light and the ground
    // colour it falls on belong together
    struct Pal {
        u32 leeDeep = RGBA(108, 56, 30, 150), leeMid = RGBA(120, 66, 36, 114), leeSoft = RGBA(132, 80, 44, 72);
        u32 sunCrest = RGBA(255, 250, 222, 225), sunEdge = RGBA(255, 244, 200, 140), sunSlope = RGBA(255, 238, 190, 72);
        u32 ripLight(int a) const { return RGBA(255, 242, 202, a); }
        u32 ripShade(int a) const { return RGBA(140, 90, 50, a); }
        u32 seam = RGBA(134, 92, 50, 96);
        u32 pebDark = RGBA(118, 108, 98, 190), pebPale = RGBA(238, 226, 196, 170);
        u32 scree[3] = {RGBA(166, 116, 70, 215), RGBA(124, 82, 50, 210), RGBA(204, 158, 106, 205)};
        u32 stoneGrit[2] = {RGBA(156, 116, 86, 200), RGBA(222, 196, 158, 195)};
        u32 scrub[3] = {RGBA(112, 142, 72, 215), RGBA(84, 110, 52, 215), RGBA(150, 160, 92, 200)};
        u32 footShade = RGBA(96, 60, 36, 62);
        u32 driftLight = RGBA(255, 248, 220, 175), driftShade = RGBA(116, 70, 40, 135);
    } pal;
    // the stripes of the dune ground: fine lit/shaded pairs laid across the crests' direction on every dune tile, so a dune with no crest of its own to show still
    // has the lie of the sand. World-space and noise-bent, with the spacing wandering and the lines breaking into runs, so they never read as a tile pattern.
    FastNoiseLite swarp, sphase, smask;
    swarp.SetSeed((int)(world.seed * 374761393u + 0x7e15u));
    swarp.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2);
    swarp.SetDomainWarpAmp(15.f);
    swarp.SetFrequency(0.021f);
    sphase.SetSeed((int)(world.seed * 668265263u + 0x1d2bu));
    sphase.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    sphase.SetFrequency(1.f);
    smask.SetSeed((int)(world.seed * 2246822519u + 0x3a91u));
    smask.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    smask.SetFrequency(1.f);
    FastNoiseLite fring;  // the raggedness of the fringes where the sand runs into another ground
    fring.SetSeed((int)(world.seed * 3266489917u + 0x5b3du));
    fring.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    fring.SetFrequency(0.33f);
    // what lies on the downwind side of a plant or a rock: a tail of drifted sand, each (anchor, length, half-width) in world pixels. Wind blows across the crests, from
    // the windward foot to the lee: towards rising u.
    struct Drift { float x, y, L, w; };
    std::vector<Drift> drifts;
    {
        const float x0 = (float)(cx * P) - 40.f, x1 = (float)((cx + 1) * P) + 40.f, y0 = (float)(cy * P) - 40.f, y1 = (float)((cy + 1) * P) + 40.f;
        for (const Prop& pr : world.props) {
            if (pr.x < x0 || pr.x > x1 || pr.y < y0 || pr.y > y1) continue;
            switch (pr.kind) {
                case P_CACTUS0: case P_CACTUS1: drifts.push_back({pr.x, pr.y, 18.f, 3.9f}); break;
                case P_SANDROCK0: drifts.push_back({pr.x, pr.y, 16.f, 4.2f}); break;
                case P_SANDROCK1: drifts.push_back({pr.x, pr.y, 24.f, 5.8f}); break;
                case P_SANDBOULDER: drifts.push_back({pr.x, pr.y, 32.f, 7.6f}); break;
                default: break;
            }
        }
    }
    auto clsAt = [&](int tx, int ty) -> int {  // what a neighbouring tile is, for the fringes: 1 stone, 2 cliff, 3 green or earth, 0 sand and all else
        tx = std::max(0, std::min(MW - 1, tx));
        ty = std::max(0, std::min(MH - 1, ty));
        switch (world.tile[ty][tx]) {
            case T_STONE: return 1;
            case T_CLIFF: return 2;
            case T_GRASS: case T_DARK: case T_LEAF: case T_NEEDLES: case T_MOSS: case T_DIRT: case T_MUD: case T_BANK: return 3;
            default: return 0;
        }
    };
    // a ripple crest at a world pixel, 0 = none .. 1 = full: lines of constant u (the crests' own direction) from a field stretched along v, broken into dashes
    auto crest = [&](float wx, float wy) -> float {
        rwarp.DomainWarp(wx, wy);
        const float u = -wx * wsa + wy * wca, v = wx * wca + wy * wsa;
        if (fabsf(ripple.GetNoise(u * 0.085f, v * 0.016f)) >= 0.062f) return 0.f;
        return clampf((dash.GetNoise(u * 0.4f, v * 0.036f) + 0.24f) / 0.30f, 0.f, 1.f);  // long runs with tapering ends
    };
    auto flatAt = [&](int tx, int ty) -> float { return world.desFlat[std::max(0, std::min(MH - 1, ty))][std::max(0, std::min(MW - 1, tx))] / 255.f; };
    auto rockAt = [&](int tx, int ty) -> float { return world.desRock[std::max(0, std::min(MH - 1, ty))][std::max(0, std::min(MW - 1, tx))] / 255.f; };
    Img im(P, P);
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const float X = (float)(cx * P + x) + 0.5f, Y = (float)(cy * P + y) + 0.5f;
            const float gx = X / TS - 0.5f, gy = Y / TS - 0.5f;  // in tile-centre units
            const int ix = (int)floorf(gx), iy = (int)floorf(gy);
            const float fx = gx - ix, fy = gy - iy;
            float lit = 0.f, sh = 0.f, ramp = 0.f;  // ramp: how far up the dune's windward slope this pixel is, 0..1
            const float Wt[4] = {(1.f - fx) * (1.f - fy), fx * (1.f - fy), (1.f - fx) * fy, fx * fy};
            if (!world.duneHi.empty()) {  // the light at DUNE_SUB samples to a tile, interpolated between them: edges that follow the crests, not the tile grid
                constexpr int SB = World::DUNE_SUB;
                const float hx = X * SB / TS - 0.5f, hy = Y * SB / TS - 0.5f;
                const int jx = (int)floorf(hx), jy = (int)floorf(hy);
                const float ux = hx - jx, uy = hy - jy;
                const float Wh[4] = {(1.f - ux) * (1.f - uy), ux * (1.f - uy), (1.f - ux) * uy, ux * uy};
                const int HX[4] = {jx, jx + 1, jx, jx + 1}, HY[4] = {jy, jy, jy + 1, jy + 1};
                for (int k = 0; k < 4; k++) {
                    const int t = world.duneHi[(size_t)std::max(0, std::min(MH * SB - 1, HY[k])) * MW * SB + std::max(0, std::min(MW * SB - 1, HX[k]))];
                    if (t > 0) lit += Wh[k] * t / 100.f;
                    else sh += Wh[k] * -t / 100.f;
                    if (!world.duneRamp.empty()) ramp += Wh[k] * world.duneRamp[(size_t)std::max(0, std::min(MH * SB - 1, HY[k])) * MW * SB + std::max(0, std::min(MW * SB - 1, HX[k]))] / 255.f;
                }
            } else {
                const int T[4] = {toneAt(ix, iy), toneAt(ix + 1, iy), toneAt(ix, iy + 1), toneAt(ix + 1, iy + 1)};
                for (int k = 0; k < 4; k++) {
                    if (T[k] > 0) lit += Wt[k] * T[k] / 100.f;
                    else sh += Wt[k] * -T[k] / 100.f;
                }
            }
            const float b = (bayer[y & 3][x & 3] + 0.5f) / 16.f;
            u32 c = 0;
            {   // the dune light: the windward slope is a faint dither that thickens towards the crest, the crest itself a bright hard-edged line, the lee a dark band right
                // behind it that fades away down the slope
                if (sh >= lit) {
                    if (sh > 0.50f) c = pal.leeDeep;
                    else if (sh > 0.25f) c = pal.leeMid;
                    else if (sh > 0.03f && sh * 2.4f > b) c = pal.leeSoft;
                } else if (lit > 0.03f) {
                    if (lit > 0.93f) c = pal.sunCrest;
                    else if (lit > 0.84f) c = pal.sunEdge;
                    else if (lit * 0.70f > b) c = pal.sunSlope;
                }
            }
            const bool weak = lit > sh && lit <= 0.84f && c != 0u;  // only the faint dither of a windward slope: the ripples may be drawn over it
            // the dry riverbeds (World::wadi), interpolated like the light: the bed is cracked mud (a Voronoi of plates with dark seams) with a few pebbles,
            // darker along its edge; the bank beside it is a dithered stain of damp-looking sand
            float wv = 0.f;
            {
                const float W4[4] = {Wt[0], Wt[1], Wt[2], Wt[3]};
                const int XX[4] = {ix, ix + 1, ix, ix + 1}, YY[4] = {iy, iy, iy + 1, iy + 1};
                for (int k = 0; k < 4; k++)
                    wv += W4[k] * world.wadi[std::max(0, std::min(MH - 1, YY[k]))][std::max(0, std::min(MW - 1, XX[k]))] / 255.f;
            }
            auto hsh = [](int a, int b2, int k) { u32 h = (u32)a * 374761393u + (u32)b2 * 668265263u + (u32)k * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); };
            if (wv > 0.20f) {
                const int wx = cx * P + x, wy = cy * P + y;
                if (wv < 0.56f) {
                    if ((wv - 0.20f) / 0.36f > b) c = RGBA(150, 104, 52, 70);  // the bank: a faint stain, thinning out
                } else {
                    constexpr int CS = 7;  // plate size, px
                    const int gx0 = wx / CS, gy0 = wy / CS;
                    float d1 = 1e9f, d2 = 1e9f;
                    u32 cell = 0;
                    for (int j = -1; j <= 1; j++)
                        for (int i = -1; i <= 1; i++) {
                            const u32 hh = hsh(gx0 + i, gy0 + j, 3);
                            const float px = (gx0 + i) * CS + (hh & 255) / 255.f * CS, py = (gy0 + j) * CS + ((hh >> 8) & 255) / 255.f * CS;
                            const float d = hypotf((float)wx + 0.5f - px, (float)wy + 0.5f - py);
                            if (d < d1) d2 = d1, d1 = d, cell = hh; else if (d < d2) d2 = d;
                        }
                    const int tv = (int)((cell >> 16) & 15) - 7;  // each plate a little lighter or darker
                    if (d2 - d1 < 0.9f) c = RGBA(112, 72, 40, 235);  // a seam
                    else c = RGBA(168 + tv, 120 + tv, 76 + tv, 225);
                    if (wv < 0.68f && c != 0u) c = RGBA(128, 86, 48, 235);  // the lip of the bed
                    if ((hsh(wx, wy, 9) & 127) == 0) c = RGBA(186, 176, 160, 240);  // a pebble
                }
            }
            float wf = 0.f, wr = 0.f;
            {
                const float W4[4] = {Wt[0], Wt[1], Wt[2], Wt[3]};
                const int XX[4] = {ix, ix + 1, ix, ix + 1}, YY[4] = {iy, iy, iy + 1, iy + 1};
                for (int k = 0; k < 4; k++) wf += W4[k] * flatAt(XX[k], YY[k]), wr += W4[k] * rockAt(XX[k], YY[k]);
            }
            u32 tint = 0;
            if (tk > 0.01f && wv < 0.45f) {
                float tx = X, ty = Y;
                twarp.DomainWarp(tx, ty);
                const float n = tintA.GetNoise(tx, ty) * 1.5f, m = tintB.GetNoise(tx, ty);  // about -1..1
                const float wd = std::max(0.f, 1.f - wf - wr);                              // the dune-sea weight
                const float rust = clampf(wr * (0.50f + 0.80f * (-n)) + 0.18f * std::max(0.f, -n) + 0.10f * std::max(0.f, m) * wr, 0.f, 1.f);
                const float pale = clampf(wf * (0.15f + 1.10f * std::max(0.f, n)) + 0.10f * std::max(0.f, m) * wf, 0.f, 1.f);
                const float gold = clampf(wd * (0.10f + 1.00f * std::max(0.f, n)) + 0.06f * std::max(0.f, -m) * wd, 0.f, 1.f);
                const float ochre = clampf((1.f - wr) * 0.9f * std::max(0.f, -n - 0.12f) + 0.20f * std::max(0.f, m - 0.2f), 0.f, 1.f);
                float amt = rust;
                u32 col = RGBA(176, 88, 48, (int)(78.f * tk));
                if (pale > amt) amt = pale, col = RGBA(252, 238, 204, (int)(86.f * tk));
                if (gold > amt) amt = gold, col = RGBA(246, 198, 98, (int)(70.f * tk));
                if (ochre > amt) amt = ochre, col = RGBA(204, 138, 74, (int)(64.f * tk));
                if (amt * tk > b) tint = col;
            }
            if ((c == 0u || weak) && wv < 0.20f && gk > 0.01f) {  // ground detail, only where nothing above has drawn (but for the faint windward dither)
                const int wx = cx * P + x, wy = cy * P + y;
                // ripples: most on the dune seas and loose sand, fewer on the hardpan, none in the lee shade (smooth there), and bolder up the windward slope
                const float fl = (1.f - 0.7f * wf) * clampf(1.f - sh * 3.f, 0.f, 1.f);
                const float slope = clampf(lit, 0.f, 1.f);
                // how much of the ground here is dune (the tiles' own kind, interpolated like the light)
                float dw = 0.f;
                {
                    const int XX[4] = {ix, ix + 1, ix, ix + 1}, YY[4] = {iy, iy, iy + 1, iy + 1};
                    for (int k = 0; k < 4; k++)
                        if (world.tile[std::max(0, std::min(MH - 1, YY[k]))][std::max(0, std::min(MW - 1, XX[k]))] == T_DUNE) dw += Wt[k];
                }
                const float cr = fl > 0.02f ? crest(X, Y) * fl * (1.f - 0.65f * dw) : 0.f;  // (the stripes do the work on dune ground)
                if (cr > 0.05f && cr * gk * (1.f + 0.7f * slope) > b * 0.6f) c = pal.ripLight((int)clampf((130.f + 70.f * slope) * cr * gk + 0.5f, 0.f, 235.f));
                else if (fl > 0.02f && crest(X, Y - 1.f) * fl > 0.05f) c = pal.ripShade((int)(104.f * gk));  // the shade of the crest above
                if (c == 0u && dw > 0.04f && sh < 0.03f) {
                    float qx = X, qy = Y;
                    swarp.DomainWarp(qx, qy);
                    const float u = -qx * wsa + qy * wca, v = qx * wca + qy * wsa;
                    const float ph = u * 0.17f + 1.1f * sphase.GetNoise(v * 0.012f, u * 0.014f);  // the spacing wanders, 6 px or so apart
                    const float f = ph - floorf(ph);
                    const float run = smask.GetNoise(u * 0.11f + 31.f, v * 0.032f);              // long runs with gaps between them
                    const float amt = dw * clampf((run + 0.35f) / 0.5f, 0.f, 1.f) * clampf(1.f - lit * 1.6f, 0.f, 1.f) * gk;
                    if (amt > 0.04f) {
                        if (f > 0.40f && f < 0.54f) { if (amt * 1.4f > b) c = pal.ripLight((int)(112.f * amt + 40.f)); }       // the lit back of a small ridge
                        else if (f >= 0.54f && f < 0.70f) { if (amt * 1.8f > b) c = pal.ripShade((int)(96.f * amt + 28.f)); }  // and its shade, on the lee side
                    }
                }
                if (!drifts.empty()) {  // drifts of sand on the downwind side of the plants and rocks: a pale mound, its lower flank in shade, thinning out to a point
                    const float wdx = -wsa, wdy = wca;
                    const float sgn = wsa >= 0.f ? 1.f : -1.f;
                    for (const Drift& d : drifts) {
                        const float rx = X - d.x, ry = Y - d.y;
                        const float sd = rx * wdx + ry * wdy, td = rx * wca + ry * wsa;
                        if (sd < 1.f || sd > d.L) continue;
                        const float k = 1.f - sd / d.L, hw = d.w * powf(k, 0.7f) + 0.6f;
                        if (fabsf(td) > hw) continue;
                        const float core = 1.f - fabsf(td) / hw;
                        if (td * sgn > 0.12f * hw && (0.35f + 0.65f * (td * sgn) / hw) * (0.5f + k) > b) c = withA(pal.driftShade, (int)(cA(pal.driftShade) * gk));
                        else if ((core * 1.3f + 0.2f) * (0.4f + k) > b) c = withA(pal.driftLight, (int)(cA(pal.driftLight) * gk * (0.45f + 0.55f * k)));
                        break;
                    }
                }
                {   // where the sand meets stone, a cliff or green ground: grit, scree and scrub scattered a few pixels in, ragged, thinning with the distance
                    const int XX[4] = {ix, ix + 1, ix, ix + 1}, YY[4] = {iy, iy, iy + 1, iy + 1};
                    float am[4] = {0.f, 0.f, 0.f, 0.f};
                    for (int k = 0; k < 4; k++) am[clsAt(XX[k], YY[k])] += Wt[k];
                    if (am[1] + am[2] + am[3] > 0.02f) {
                        const float nz = fring.GetNoise(X, Y) * 0.22f;
                        const u32 fh = hsh(wx, wy, 31);
                        const float rnd = (float)((fh >> 4) & 255u) / 255.f;
                        for (int k = 1; k <= 3; k++) {
                            const float st = k == 1 ? clampf((am[k] + nz - 0.12f) / 0.24f, 0.f, 1.f) : clampf((am[k] + nz - 0.34f) / 0.26f, 0.f, 1.f);  // (the grit lies outside the stone's own creeping edge, below)
                            if (st <= 0.f) continue;
                            if (k == 1 && rnd < st * 0.42f) c = pal.stoneGrit[(fh >> 13) & 1u];
                            else if (k == 2) {
                                if (rnd < st * 0.50f) c = pal.scree[(fh >> 13) % 3u];
                                else if (st * 0.8f > b) c = pal.footShade;
                            } else if (k == 3 && rnd < st * 0.40f) c = pal.scrub[(fh >> 13) % 3u];
                        }
                    }
                }
                if (c == 0u && wf > 0.45f) {  // cracked hardpan: a Voronoi of plates (14 px), only its seams drawn, fading out towards the edge of the flat
                    constexpr int CS = 14;
                    const int gx0 = wx / CS, gy0 = wy / CS;
                    float d1 = 1e9f, d2 = 1e9f;
                    for (int j = -1; j <= 1; j++)
                        for (int i = -1; i <= 1; i++) {
                            const u32 hh = hsh(gx0 + i, gy0 + j, 17);
                            const float px = (gx0 + i) * CS + (hh & 255) / 255.f * CS, py = (gy0 + j) * CS + ((hh >> 8) & 255) / 255.f * CS;
                            const float d = hypotf((float)wx + 0.5f - px, (float)wy + 0.5f - py);
                            if (d < d1) d2 = d1, d1 = d; else if (d < d2) d2 = d;
                        }
                    const float fade = clampf((wf - 0.45f) / 0.30f, 0.f, 1.f);
                    if (d2 - d1 < 0.8f && fade * gk > b) c = withA(pal.seam, (int)(96.f * gk));
                }
                if (c == 0u) {  // pebbles: a few single pixels, more in the badlands and on the hardpan
                    const u32 hp = hsh(wx, wy, 23);
                    const int thr = (int)(3.f + 14.f * wr + 6.f * wf);  // of 1024
                    if ((int)(hp & 1023u) < thr * gk) c = (hp >> 12 & 1u) ? pal.pebDark : pal.pebPale;
                }
            }
            // the lie of the dune: a gentle brightness ramp up each windward slope, from a faint shade at its foot to a faint glow towards the crest, as a fine dither under
            // everything else (the stripes, ripples and crest light, which are drawn over it). Only where the light of the crest and the lee has nothing to say.
            // where the sand runs into stone: the stone's own texture creeps over the sand through an edge shaped by noise in world pixels (not the same few jagged
            // strips on every tile), a darker pixel along its rim, and sand pockets and tongues on either side of the tile line
            u32 creep = 0;
            {
                float as = 0.f, best = 0.f;
                int sv = 0;
                for (int k = 0; k < 4; k++) {
                    const int tx = std::max(0, std::min(MW - 1, ix + (k & 1))), ty = std::max(0, std::min(MH - 1, iy + (k >> 1)));
                    if (world.tile[ty][tx] != T_STONE) continue;
                    as += Wt[k];
                    if (Wt[k] > best) best = Wt[k], sv = (int)(hash2(tx - COX, ty - COY, 5) % 3u);
                }
                if (as > 0.05f) {
                    const float e = as + fring.GetNoise(X * 0.8f + 17.f, Y * 0.8f) * 0.24f + fring.GetNoise(X * 0.23f, Y * 0.23f + 41.f) * 0.12f;
                    if (e > 0.36f) creep = e < 0.405f ? HEX(0x8c6448) : A.blend.src[BL_DSTONE][sv].get((cx * P + x) & 15, (cy * P + y) & 15);
                }
            }
            // the talus at the foot of a mesa's face: fallen sandstone lying on the sand below the wall, dense against it and thinning out through an edge shaped by noise,
            // deeper in some places than others, with a rust stain on the sand beyond. Measured in world pixels from the foot line of every face tile within reach, so it
            // runs on round the corners of a mesa and eases off beside a ramp.
            u32 apron = 0;
            if (gk > 0.01f) {
                const int itx = (int)(X / TS), ity = (int)(Y / TS);
                float dmin = 1e9f;
                for (int k = 1; k <= 3; k++)  // the face tile k rows above this one (its bottom line is what the rubble falls from), and the columns beside it
                    for (int dxT = -1; dxT <= 1; dxT++) {
                        const int fx = itx + dxT, fy = ity - k;
                        if (fx < 0 || fy < 1 || fx >= MW || fy >= MH - 1) continue;
                        if (!(world.tile[fy][fx] == T_CLIFF && (world.plat[fy - 1][fx] == 1 || (fy >= 2 && world.plat[fy - 2][fx] == 1)))) continue;
                        if (world.tile[fy + 1][fx] == T_CLIFF && (world.plat[fy][fx] == 1 || world.plat[fy - 1][fx] == 1)) continue;  // not the lowest tile of the face
                        const float ddx = std::max(0.f, fabsf(X - (fx + 0.5f) * TS) - TS * 0.5f), ddy = std::max(0.f, Y - (float)((fy + 1) * TS));
                        dmin = std::min(dmin, hypotf(ddx, ddy));
                    }
                if (dmin < 40.f && world.plat[ity][itx] != 1 && world.tile[ity][itx] != T_CLIFF) {
                    const float depth = 8.f + 17.f * (0.5f + 0.5f * fring.GetNoise(X * 0.045f + 7.f, Y * 0.045f + 91.f));  // how far the rubble reaches here, px
                    const float e = 1.f - dmin / depth + 0.30f * fring.GetNoise(X * 0.7f + 3.f, Y * 0.7f) + 0.14f * fring.GetNoise(X * 0.21f, Y * 0.21f + 13.f);
                    if (e > 0.30f + (1.f - gk) * 0.7f) {
                        // chips of fallen rock, two pixels across: each cell one of four sandstone tones, lit on its top-left pixel and shaded on its bottom-right, the cells
                        // thinning out (sand showing between them) towards the edge, and a darker, closer packing against the wall
                        const int px = (int)X, py = (int)Y;
                        const u32 hc = hsh(px >> 1, py >> 1, 41);
                        const float fill = clampf((e - 0.22f) * 1.7f, 0.f, 1.f);
                        if ((hc & 255u) / 255.f < fill) {
                            static const int T4[4][3] = {{176, 112, 66}, {210, 156, 100}, {152, 98, 60}, {196, 138, 84}};
                            const int* tc = T4[(hc >> 8) & 3u];
                            int sh2 = (px & 1) == 0 && (py & 1) == 0 ? 24 : (px & 1) && (py & 1) ? -30 : 0;
                            if (e > 0.78f) sh2 -= 22;  // packed against the wall: darker
                            apron = RGBA(std::max(0, std::min(255, tc[0] + sh2)), std::max(0, std::min(255, tc[1] + sh2)), std::max(0, std::min(255, tc[2] + sh2)), 240);
                        } else if ((hc >> 12 & 15u) == 0u && ((px ^ py) & 1) == 0) apron = RGBA(232, 208, 164, 220);  // a pale chip on the sand between
                    } else if (dmin < depth * 1.7f && (1.f - dmin / (depth * 1.7f)) * 0.55f * gk > b) apron = RGBA(170, 104, 60, 64);  // the sand stained rust beyond it
                }
            }
            u32 slopeC = 0;
            if (c == 0u && wv < 0.20f && gk > 0.01f && ramp > 0.03f && lit < 0.03f && sh < 0.03f) {
                const float zk = gk * (1.f - 0.7f * wf) * (1.f - 0.4f * wr);
                const float rr = clampf(ramp / 0.52f, 0.f, 1.f);  // across the part of the slope the crest light does not cover (the dune's phase 0.2 .. 0.62)
                if (rr > 0.42f) {
                    const float a = (rr - 0.42f) / 0.58f;
                    if (a * 0.85f * zk > b) slopeC = RGBA(255, 244, 202, (int)(46.f + 40.f * a));
                } else if (rr < 0.36f) {
                    const float a = (0.36f - rr) / 0.36f;
                    if (a * 0.80f * zk > b) slopeC = RGBA(142, 94, 52, (int)(40.f + 24.f * a));
                }
            }
            im.set(x, y, creep != 0u ? creep : apron != 0u ? apron : c != 0u ? c : slopeC != 0u ? slopeC : tint);
        }
    SDL_Texture* t = toTex(ren, im);
    desDetTex[key] = t;
    return t;
}

// ---- swamp shores
// The swamp's ground is tiles: mud, dark moss and the trails (dry), murk (shallow, walkable water) and bog (deep). Where they meet, the tile border is a straight line (murk
// and bog had no blending at all). Here the border is a noise-shaped line in world pixels, baked per 8 x 8 tiles:
//  - dry against wet: the share of dry ground round a pixel (the four nearest tile centres, interpolated) less the share of water, plus warped noise, is cut at zero. The dry
//    ground's own texture creeps over the water tile where it is above it, and a pocket of murk bites into the dry tile where it is below; a dark wet line runs along the cut,
//    and the dry ground is damp (a dither) for a few pixels back from it.
//  - murk against bog: the same with the depth: the dark bog creeps into a murk tile and the murk into a bog tile, with a dithered band along the line.
// The colours are the tiles' own; the layer is drawn without a colour mod, like the tiles, so the night's grade treats both alike. Murk and bog tiles are animated, the pieces
// painted here are the flat colours of the tile (a few pixels wide only).
static int swGround(const World& w, int tx, int ty) {  // 0 mud, 1 dark moss, 2 trail, 3 murk, 4 bog, -1 anything else
    tx = std::max(0, std::min(MW - 1, tx));
    ty = std::max(0, std::min(MH - 1, ty));
    switch (w.tile[ty][tx]) {
        case T_MUD: return 0;
        case T_DARK: return 1;
        case T_DIRT: return 2;
        case T_MURK: return 3;
        case T_BOG: return 4;
        default: return -1;
    }
}
static bool swEdgeTile(const World& w, int tx, int ty) {  // does this tile touch a ground it should be blended with?
    const int g = swGround(w, tx, ty);
    if (g < 0) return false;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            const int n = swGround(w, tx + dx, ty + dy);
            if (n < 0) continue;
            if (g >= 3 ? n != g : n >= 3) return true;
            if (g <= 1 && n <= 1 && n != g) return true;  // moss against mud: a noise-shaped line, not a tile's edge
        }
    return false;
}
// ---- swamp trails
// A trail used to be dirt tiles in tone patches six tiles wide with a tile-shaped lip against the mud, the one hard-edged thing left in the swamp. Now it is baked in world
// pixels: the edge is a noise line (the trail wobbles into the mud and the mud into the trail), a sunken rim with a shaded north-west wall and a lit south-east one, a damp
// halo outside it, soft tones dithered into each other instead of tile patches, now and then a wheel-worn dark rut, and standing water in the low spots.
// SwTrailInk is the trail's own paint, shared with the shore layer so a trail that runs into the water creeps over it in the same earth.
struct SwTrailInk {
    FastNoiseLite nT, nU, nP, nR, nE;
    u32 lite = 0, mid = 0, dark = 0, deep = 0, liteX = 0, darkX = 0;
    bool tile = false, dither = true;  // tile-faithful: the noise on 2 x 2 pixel cells; dither off: the soils in flat patches
    void init(const World& w, const Assets& A) {
        tile = swTileOn(w);
        dither = swDitherOn(w);
        auto setup = [&](FastNoiseLite& n, uint32_t m, uint32_t a) {
            n.SetSeed((int)(w.seed * m + a));
            n.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
            n.SetFrequency(1.f);
        };
        setup(nT, 2654435761u, 0x4411u);
        setup(nU, 668265263u, 0x6a03u);
        setup(nP, 374761393u, 0x1d5fu);
        setup(nR, 3266489917u, 0x2e71u);
        setup(nE, 2246822519u, 0x5b19u);
        (void)A;
        lite = HEX(0xb5855a);  // the three soils of the old dirt tiles (mkDirtTone)
        mid = HEX(0x98653f);
        dark = HEX(0x7a4a2c);
        deep = HEX(0x5c3820);
        liteX = HEX(0xcd9e70);
        darkX = HEX(0x4a2c18);
    }
    float edgeNoise(float X, float Y) {
        if (tile) X = floorf(X * 0.5f) * 2.f + 1.f, Y = floorf(Y * 0.5f) * 2.f + 1.f;
        return nE.GetNoise(X * 0.5f, Y * 0.5f) * 0.26f + nT.GetNoise(X * 0.17f + 9.f, Y * 0.17f) * 0.20f;
    }
    // the trail's earth at a world pixel; inside: how far from the edge (0 at the rim, 1 well inside), for the puddles
    u32 earth(int wx, int wy, float inside) {
        static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        const float X = wx + 0.5f, Y = wy + 0.5f;
        const float bay = !dither ? 0.f : (bayer[wy & 3][wx & 3] + 0.5f) / 16.f - 0.5f;
        const float v = nT.GetNoise(X * 0.035f, Y * 0.035f) * 0.65f + nU.GetNoise(X * 0.12f + 50.f, Y * 0.12f) * 0.35f + bay * 0.5f;
        u32 c = v > 0.02f ? lite : v < -0.42f ? dark : mid;
        const uint32_t h = hash2(wx, wy, 8801u);
        if ((h & 63u) == 0u) c = liteX;
        else if ((h & 127u) == 1u) c = darkX;
        else if ((h & 255u) == 7u) c = HEX(0x7d786c);  // a pebble
        const float r = nR.GetNoise(X * 0.04f, Y * 0.04f + 7.f), runs = nU.GetNoise(X * 0.06f + 3.f, Y * 0.06f);
        if (inside > 0.3f && fabsf(r) < 0.022f && runs > 0.05f) c = deep;  // a wheel-worn rut
        if (inside > 0.7f) {  // standing water in the low spots
            auto pf = [&](float py) { return nP.GetNoise(X * 0.045f, py * 0.045f); };  // (broad and rare: a few puddles in the ruts, not specks)
            const float p = pf(Y);
            if (p > 0.72f) {
                c = HEX(0x4d6b5d);
                if (pf(Y - 1.f) <= 0.72f) c = HEX(0x2d4237);       // the far bank's shadow
                else if (pf(Y + 1.f) <= 0.72f) c = HEX(0x9ab5a0);  // the near bank, lit
                else if (((wy + (int)(nU.GetNoise(X * 0.2f, 5.f) * 3.f)) % 6) == 0) c = HEX(0x86a592);  // a streak of sky
            }
        }
        return c;
    }
};
SDL_Texture* Game::swampTrailChunk(int cx, int cy) {
    if (swEdGen != swKey(world)) {
        freeSwampEdge();
        swEdGen = swKey(world);
    }
    const int key = cy * 4096 + cx;
    if (auto it = swTrTex.find(key); it != swTrTex.end()) return it->second;
    bool any = false;
    for (int j = 0; j < 8 && !any; j++)
        for (int i = 0; i < 8 && !any; i++) any = cx * 8 + i < MW && cy * 8 + j < MH && swGround(world, cx * 8 + i, cy * 8 + j) == 2;
    if (!any) return swTrTex[key] = nullptr;
    if (swTrBudget <= 0) return nullptr;
    swTrBudget--;
    constexpr int P = 8 * TS;
    SwTrailInk ink;
    ink.init(world, A);
    const u32 halo = RGBA(30, 20, 10, 80);
    auto share = [&](int wx, int wy, float& wD, float& wL, int& domK, float& domW) {  // dirt and the other dry ground (the mud, the moss) round a world pixel; water counts for neither
        const float gx = (wx + 0.5f) / TS - 0.5f, gy = (wy + 0.5f) / TS - 0.5f;
        const int ix = (int)floorf(gx), iy = (int)floorf(gy);
        const float fx = gx - ix, fy = gy - iy;
        const float Wt[4] = {(1.f - fx) * (1.f - fy), fx * (1.f - fy), (1.f - fx) * fy, fx * fy};
        wD = wL = domW = 0.f;
        domK = -1;
        for (int k = 0; k < 4; k++) {
            const int g = swGround(world, ix + (k & 1), iy + (k >> 1));
            if (g == 2) wD += Wt[k];
            else if (g == 0 || g == 1) {
                wL += Wt[k];
                if (Wt[k] > domW) domW = Wt[k], domK = k;
            }
        }
        return ix;
    };
    auto sAt = [&](int wx, int wy) -> float {  // > 0: trail
        float wD, wL, dw;
        int dk;
        share(wx, wy, wD, wL, dk, dw);
        if (wD < 0.02f) return -1.f;
        const float tr = wD / (wD + wL);
        return (tr - 0.5f) * 1.4f + ink.edgeNoise(wx + 0.5f, wy + 0.5f);
    };
    Img im(P, P);
    bool painted = false;
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const int wx = cx * P + x, wy = cy * P + y;
            if (wx / TS >= MW || wy / TS >= MH) continue;
            const int own = swGround(world, wx / TS, wy / TS);
            if (own < 0 || own > 2) continue;
            float wD, wL, domW;
            int domK;
            const int ix = share(wx, wy, wD, wL, domK, domW);
            if (wD < 0.02f) continue;
            const float tr = wD / (wD + wL);
            const float s = (tr - 0.5f) * 1.4f + ink.edgeNoise(wx + 0.5f, wy + 0.5f);
            u32 c = 0;
            if (s > 0.f) {
                const float inside = clampf(s / 0.35f, 0.f, 1.f);
                c = ink.earth(wx, wy, inside);
                if (s < 0.14f) {  // the sunken rim: the wall facing the light is lit, the other in shade
                    const bool northWall = sAt(wx, wy - 1) <= 0.f || sAt(wx - 1, wy) <= 0.f, southWall = sAt(wx, wy + 1) <= 0.f || sAt(wx + 1, wy) <= 0.f;
                    if (northWall) c = mixc(c, ink.darkX, 0.55f);
                    else if (southWall) c = mixc(c, ink.liteX, 0.45f);
                }
            } else if (own == 2 && domK >= 0) {  // the mud (or moss) that has crept into the trail tile
                const int iy = (int)floorf((wy + 0.5f) / TS - 0.5f);
                const int tkx = std::max(0, std::min(MW - 1, ix + (domK & 1))), tky = std::max(0, std::min(MH - 1, iy + (domK >> 1)));
                const int g = swGround(world, tkx, tky);
                const uint32_t h = hash2(tkx - COX, tky - COY, 5);
                const Img& src = g == 0 ? A.blend.src[BL_MUD][h % 2u] : A.blend.src[BL_DARK][0];
                c = src.get(wx & 15, wy & 15);
                if (s > -0.1f) c = mixc(c, HEX(0x1e140a), 0.35f);  // the damp edge
            } else if (s > -0.09f && ((hash2(wx, wy, 8803u) & 3u) != 0u)) c = halo;  // a damp halo on the mud outside the rim
            if (c != 0u) {
                im.set(x, y, c);
                painted = true;
            }
        }
    SDL_Texture* t = painted ? toTex(ren, im) : nullptr;
    swTrTex[key] = t;
    return t;
}

SDL_Texture* Game::swampEdgeChunk(int cx, int cy) {
    if (swEdGen != swKey(world)) {  // another generation (a new map, seed or setting): the baked shores are no use
        freeSwampEdge();
        swEdGen = swKey(world);
    }
    const int key = cy * 4096 + cx;
    if (auto it = swEdTex.find(key); it != swEdTex.end()) return it->second;
    bool edge[8][8] = {};
    bool any = false;
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
            const int tx = cx * 8 + i, ty = cy * 8 + j;
            if (tx >= MW || ty >= MH) continue;
            edge[j][i] = swEdgeTile(world, tx, ty);
            any = any || edge[j][i];
        }
    if (!any) return swEdTex[key] = nullptr;
    if (swEdBudget <= 0) return nullptr;  // a frame bakes only so many; this one comes on a later frame, and renderWorld has it in hand a ring ahead of the view
    swEdBudget--;
    constexpr int P = 8 * TS;
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    FastNoiseLite nA, nB, nC;
    nA.SetSeed((int)(world.seed * 2654435761u + 0x7e31u));
    nA.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    nA.SetFrequency(1.f);
    nB.SetSeed((int)(world.seed * 668265263u + 0x1b59u));
    nB.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    nB.SetFrequency(1.f);
    nC.SetSeed((int)(world.seed * 40503u + 0x3a87u));
    nC.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
    nC.SetFrequency(1.f);
    const float sk = clampf(world.tune.swampEdge, 0.f, 1.f);
    const bool trOn = world.tune.swampTrail > 0.5f;  // a trail that runs into the water creeps over it in the baked trail's earth
    SwTrailInk ink;
    if (trOn) ink.init(world, A);
    const u32 murkC = HEX(0x4d6e47), bogC = HEX(0x2b4237), wetDark = HEX(0x141c17);
    const bool tm = swTileOn(world), dm = swDitherOn(world);  // tile-faithful: the noise on 2 x 2 pixel cells; dither off: hard bands where the dithering was
    Uint8 mgr = 255, mgg = 255, mgb = 255;
    const bool mossTint = swGrassMod(world, mgr, mgg, mgb);  // the moss wears the swamp's olive tint
    Img im(P, P);
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const int wx = cx * P + x, wy = cy * P + y;
            if (wx / TS >= MW || wy / TS >= MH || !edge[y / TS][x / TS]) continue;
            const int own = swGround(world, wx / TS, wy / TS);
            const float X = (float)wx + 0.5f, Y = (float)wy + 0.5f;
            const float gx = X / TS - 0.5f, gy = Y / TS - 0.5f;  // in tile-centre units
            const int ix = (int)floorf(gx), iy = (int)floorf(gy);
            const float fx = gx - ix, fy = gy - iy;
            const float Wt[4] = {(1.f - fx) * (1.f - fy), fx * (1.f - fy), (1.f - fx) * fy, fx * fy};
            float wd[3] = {}, wm = 0.f, wb = 0.f, domW = 0.f;
            int domK = -1;
            for (int k = 0; k < 4; k++) {
                const int g = swGround(world, ix + (k & 1), iy + (k >> 1));
                if (g >= 0 && g <= 2) {
                    wd[g] += Wt[k];
                    if (Wt[k] > domW) domW = Wt[k], domK = k;
                } else if (g == 3) wm += Wt[k];
                else if (g == 4) wb += Wt[k];
            }
            const float dry = wd[0] + wd[1] + wd[2], wet = wm + wb;
            if (dry + wet < 0.02f) continue;
            const float b = !dm ? 0.5f : (bayer[y & 3][x & 3] + 0.5f) / 16.f;
            const float NX = tm ? (float)(wx & ~1) + 1.f : X, NY = tm ? (float)(wy & ~1) + 1.f : Y;
            // two octaves of noise, the second slow: the line wanders both in small bites and in long swings
            const float n1 = nA.GetNoise(NX * 0.55f, NY * 0.55f) * 0.34f + nB.GetNoise(NX * 0.19f + 41.f, NY * 0.19f) * 0.22f;
            if (wet < 0.02f && wd[2] < 0.02f && wd[0] > 0.02f && wd[1] > 0.02f) {  // moss against mud: the line wanders in the world's pixels, with a shaded lip and crumbs across it
                const float sm = (wd[1] - wd[0]) * 0.9f + n1 * 1.25f;                // above 0: moss
                const int cls = sm > 0.f ? 1 : 0;
                const uint32_t th = hash2(wx / TS - COX, wy / TS - COY, 5);
                u32 mc = 0;
                if (cls == 1) {
                    mc = A.blend.src[BL_DARK][0].get(wx & 15, wy & 15);
                    if (mossTint) mc = RGBA(cR(mc) * mgr / 255, cG(mc) * mgg / 255, cB(mc) * mgb / 255);
                } else mc = A.blend.src[BL_MUD][th % 2u].get(wx & 15, wy & 15);
                const uint32_t hx = hash2(wx, wy, 7733u);
                u32 pc = 0;
                if (cls != own) pc = mc;                                              // the neighbour's ground creeps over this tile
                if (cls == 1 && sm < 0.10f) pc = own == 1 ? RGBA(16, 30, 12, 96) : mixc(mc, HEX(0x15240f), 0.42f);  // the moss's shaded lip, a few pixels wide
                else if (cls == 1 && sm < 0.24f && (dm ? (0.24f - sm) / 0.14f * 0.55f > b : sm < 0.17f)) pc = own == 1 ? RGBA(16, 30, 12, 44) : mixc(mc, HEX(0x15240f), 0.18f);  // dithered shade behind it
                else if (cls == 0 && sm > -0.14f && sm <= 0.f) {                       // the mud's side: a damp, darker line along the moss and moss flecks creeping out
                    if (sm > -0.05f) pc = own == 0 ? RGBA(40, 28, 16, 70) : mixc(mc, HEX(0x2a1e12), 0.35f);
                    else if ((hx & 7u) == 0u) pc = mossTint ? RGBA(70 * mgr / 255, 104 * mgg / 255, 52 * mgb / 255) : HEX(0x466834);
                } else if (cls == 1 && sm > 0.f && sm < 0.30f && (hx & 15u) == 0u) pc = mixc(A.blend.src[BL_MUD][th % 2u].get(wx & 15, wy & 15), HEX(0x2a1e12), 0.25f);  // a crumb of mud on the moss
                if (pc != 0u) im.set(x, y, pc);
                continue;
            }
            u32 c = 0;
            if (dry > 0.02f && wet > 0.02f) {  // dry ground against water
                const float s = (dry - wet) + n1;
                u32 tex = 0;
                if (domK >= 0) {  // the dominant dry neighbour's own texture at this world pixel
                    const int tkx = std::max(0, std::min(MW - 1, ix + (domK & 1))), tky = std::max(0, std::min(MH - 1, iy + (domK >> 1)));
                    const int g = swGround(world, tkx, tky);
                    const uint32_t h = hash2(tkx - COX, tky - COY, 5);
                    const Img& src = g == 0 ? A.blend.src[BL_MUD][h % 2u] : g == 1 ? A.blend.src[BL_DARK][0] : A.blend.src[BL_DIRT][(h >> 3) & 1u];
                    tex = (g == 2 && trOn) ? ink.earth(wx, wy, 0.f) : src.get(wx & 15, wy & 15);
                    if (s > 0.f) {
                        if (own >= 3) c = tex;  // the dry ground creeps over the water tile
                        if (s < 0.07f) c = g == 2 ? HEX(0x4a5878) : mixc(tex, wetDark, 0.55f);  // the wet line along the cut
                        else if (s < 0.30f && (!dm ? (s < 0.17f && sk > 0.5f) : (0.30f - s) / 0.23f * 0.8f * sk > b)) c = own >= 3 ? mixc(tex, wetDark, 0.30f) : RGBA(20, 30, 24, 88);  // damp, a few pixels back
                    }
                }
                if (s <= 0.f && own < 3) c = (wb > wm + n1 * 0.5f) ? bogC : murkC;  // a pocket of water in the dry tile
            }
            if (wet > 0.02f && c == 0u && (own >= 3 || (dry > 0.02f && (dry - wet) + n1 <= 0.f))) {  // water: murk against bog
                if (wm > 0.02f && wb > 0.02f) {
                    const float t = (wb - wm) + nC.GetNoise(NX * 0.5f + 7.f, NY * 0.5f + 90.f) * 0.42f + nB.GetNoise(NX * 0.15f, NY * 0.15f + 13.f) * 0.24f;
                    if (own == 3) {
                        if (!dm ? t > 0.f : (t > 0.14f || (t > -0.14f && (t + 0.14f) / 0.28f > b))) c = bogC;  // the bog creeps into the murk, with a dithered band
                    } else if (own == 4) {
                        if (!dm ? t < 0.f : (t < -0.14f || (t < 0.14f && (0.14f - t) / 0.28f > b))) c = murkC;
                    }
                }
            }
            if (c != 0u) im.set(x, y, c);
        }
    SDL_Texture* t = toTex(ren, im);
    swEdTex[key] = t;
    return t;
}

// ---- swamp ground detail
// Baked per 8 x 8 tiles in world pixels, like the shores, from FastNoiseLite fields (the tiles themselves only carry a speckle):
//  - mud: standing puddles (a dark green-grey water with a sky streak, a shadowed far bank and a lit near bank, a damp rim round it) and broad wet patches
//  - murk: duckweed in sheets that thickens against the shore (the lily pads are drawn live, drawSwampLife, so they can bob)
//  - moss and mud: roots, the ridge lines of a noise field, in runs and clustered, never across a trail
// It is only painted well inside one kind of ground (the share of that ground round the pixel, from the four nearest tile centres), so nothing is cut off at a tile border.
// swampDetail is the layer's opacity (alpha-modded when drawn), so it changes at once; the boardwalks are their own layer and stay.
void Game::freeSwampEdge() {
    for (auto& kv : swEdTex)
        if (kv.second) SDL_DestroyTexture(kv.second);
    swEdTex.clear();
    for (auto& kv : swDetTex)
        if (kv.second) SDL_DestroyTexture(kv.second);
    swDetTex.clear();
    for (auto& kv : swPlkTex)
        if (kv.second) SDL_DestroyTexture(kv.second);
    swPlkTex.clear();
    for (auto& kv : swWatTex)
        if (kv.second) SDL_DestroyTexture(kv.second);
    swWatTex.clear();
    swDist.clear();
    for (auto& kv : swTrTex)
        if (kv.second) SDL_DestroyTexture(kv.second);
    swTrTex.clear();
}
SDL_Texture* Game::swampDetailChunk(int cx, int cy) {
    if (swEdGen != swKey(world)) {
        freeSwampEdge();
        swEdGen = swKey(world);
    }
    const int key = cy * 4096 + cx;
    if (auto it = swDetTex.find(key); it != swDetTex.end()) return it->second;
    if (swDetBudget <= 0) return nullptr;
    swDetBudget--;
    if (swDetTex.size() > 220)  // a long walk: let go of the chunks far behind
        for (auto it = swDetTex.begin(); it != swDetTex.end();) {
            const int ox = it->first % 4096, oy = it->first / 4096;
            if (std::max(std::abs(ox - cx), std::abs(oy - cy)) > 4) {
                if (it->second) SDL_DestroyTexture(it->second);
                it = swDetTex.erase(it);
            } else
                ++it;
        }
    constexpr int P = 8 * TS;
    FastNoiseLite nA, nB, nC, nD;
    auto setup = [&](FastNoiseLite& n, uint32_t m, uint32_t a) {
        n.SetSeed((int)(world.seed * m + a));
        n.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        n.SetFrequency(1.f);
    };
    setup(nA, 2246822519u, 0x51c3u);
    setup(nB, 3266489917u, 0x6d11u);
    setup(nC, 374761393u, 0x2f07u);
    setup(nD, 2654435761u, 0x7b29u);
    const u32 mudWater = HEX(0x486a5b), mudWaterLo = HEX(0x3a5a4b), sky = HEX(0x8fb09c), bankLit = HEX(0xa9c2a8), bankDark = HEX(0x26382d);
    Img im(P, P);
    bool any = false;
    const bool tm = swTileOn(world), dm = swDitherOn(world);
    // how damp the ground is: the water tiles within two tiles of each tile (this chunk and a margin of two), read back smoothly per pixel; the grass wets and darkens toward the water
    float dampT[12][12];
    for (int j = 0; j < 12; j++)
        for (int i = 0; i < 12; i++) {
            const int tx = cx * 8 - 2 + i, ty = cy * 8 - 2 + j;
            int n = 0;
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++) {
                    const int gx2 = tx + dx, gy2 = ty + dy;
                    if (gx2 < 0 || gy2 < 0 || gx2 >= MW || gy2 >= MH) continue;
                    const int g = swGround(world, gx2, gy2);
                    n += (g == 3 || g == 4);
                }
            dampT[j][i] = clampf((float)n / 11.f, 0.f, 1.f);
        }
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const int wx = cx * P + x, wy = cy * P + y;
            if (wx / TS >= MW || wy / TS >= MH) continue;
            const int own = swGround(world, wx / TS, wy / TS);
            if (own < 0 || own == 2 || own == 4) continue;
            const float X = (float)wx + 0.5f, Y = (float)wy + 0.5f;
            const float gx = X / TS - 0.5f, gy = Y / TS - 0.5f;
            const int ix = (int)floorf(gx), iy = (int)floorf(gy);
            const float fx = gx - ix, fy = gy - iy;
            const float Wt[4] = {(1.f - fx) * (1.f - fy), fx * (1.f - fy), (1.f - fx) * fy, fx * fy};
            float sh[5] = {};
            for (int k = 0; k < 4; k++) {
                const int g = swGround(world, ix + (k & 1), iy + (k >> 1));
                if (g >= 0) sh[g] += Wt[k];
            }
            const uint32_t hh = hash2(wx, wy, 8101u);
            u32 c = 0;
            if (own == 0 && sh[0] > 0.86f) {
                // puddles
                auto pf = [&](float px, float py) { return nA.GetNoise(px * 0.026f, py * 0.026f) * 0.82f + nB.GetNoise(px * 0.07f + 11.f, py * 0.07f) * 0.18f; };
                const float wet = nD.GetNoise(X * 0.007f + 77.f, Y * 0.007f + 5.f);  // the puddles gather in wetter stretches of the mud and leave long dry stretches between
                const float p = pf(X, Y), thr = 0.60f + 0.30f * clampf(0.25f - wet, 0.f, 1.f);
                if (p > thr) {
                    const float d = std::min(1.f, (p - thr) / 0.12f);
                    c = d > 0.5f ? mudWaterLo : mudWater;
                    if ((int)(wy + nB.GetNoise(X * 0.2f, 5.f) * 3.f) % 9 == 0 && d > 0.3f) c = sky;  // a streak of sky in the water
                    if (c != sky)  // a rust-orange film of bog iron, in streaks across the standing water
                        if (nB.GetNoise(X * 0.05f + 400.f, Y * 0.17f) > 0.12f) c = mixc(c, HEX(0xb8683a), d > 0.5f ? 0.42f : 0.55f);
                    if (pf(X, Y - 1.f) <= thr) c = bankDark;                                           // the far bank's shadow
                    else if (pf(X, Y + 1.f) <= thr) c = mixc(c, bankLit, 0.55f);                       // the near bank, lit
                } else if (p > thr - 0.035f && hh % 3u != 0u) c = RGBA(26, 20, 12, 130);               // the damp, dark rim
                else if (nC.GetNoise(X * 0.05f + 200.f, Y * 0.05f) > 0.3f && ((hh >> 4) & 7u) < 2u) c = RGBA(20, 24, 16, 60);  // a wet patch, speckled
            }
            if (own == 1 && sh[1] > 0.86f) {
                // the grass in the swamp is damp: patches of dark moss (more of them, and darker, the nearer the water), the odd little puddle in the moss, and a dark wet fringe by the water
                const float NX = tm ? (float)(wx & ~1) + 1.f : X, NY = tm ? (float)(wy & ~1) + 1.f : Y;
                const float bay = dm ? (BAYER4[(wy & 3) * 4 + (wx & 3)] + 0.5f) / 16.f : 0.5f;
                const int di = ix - (cx * 8 - 2), dj = iy - (cy * 8 - 2);
                const float dp = (dampT[dj][di] * (1.f - fx) + dampT[dj][di + 1] * fx) * (1.f - fy) + (dampT[dj + 1][di] * (1.f - fx) + dampT[dj + 1][di + 1] * fx) * fy;
                const float m = nA.GetNoise(NX * 0.05f + 300.f, NY * 0.05f) * 0.7f + nB.GetNoise(NX * 0.14f, NY * 0.14f + 60.f) * 0.3f;
                const float md = m + 0.6f * dp - 0.26f;
                if (md > 0.2f) {
                    const float q = clampf((md - 0.2f) / 0.16f, 0.f, 1.f);
                    if (dm ? q > bay : md > 0.28f) c = md > 0.46f ? RGBA(26, 50, 36, 190) : ((hh >> 5) % 7u == 0u ? RGBA(120, 152, 74, 120) : RGBA(36, 66, 42, 150));
                } else if (dp > 0.45f && (dm ? (dp - 0.45f) / 0.45f > bay : dp > 0.75f)) c = RGBA(16, 34, 24, 96);  // wet, dark ground along the water
                if (md > 0.34f) {  // a small puddle in the moss
                    const float pp = nC.GetNoise(NX * 0.06f + 500.f, NY * 0.06f);
                    if (pp > 0.7f) {
                        c = pp > 0.78f ? mudWaterLo : mudWater;
                        const float up = nC.GetNoise(NX * 0.06f + 500.f, (NY - 1.f) * 0.06f);
                        if (up <= 0.7f) c = bankDark;
                    }
                }
            }
            if (c == 0u && own == 1 && sh[1] > 0.9f) {
                // blooms: the only colour in the moss. Four-petal flowers on a stem, in clusters of one kind (marsh marigold, pickerelweed violet, arrowhead white, bog pink),
                // thickest where the ground is wet; one flower to a 12 px cell, so none is cut at a chunk edge
                const int di = ix - (cx * 8 - 2), dj = iy - (cy * 8 - 2);
                const float dp = (dampT[dj][di] * (1.f - fx) + dampT[dj][di + 1] * fx) * (1.f - fy) + (dampT[dj + 1][di] * (1.f - fx) + dampT[dj + 1][di + 1] * fx) * fy;
                const int gx12 = wx / 12, gy12 = wy / 12;
                const uint32_t fh = hash2(gx12, gy12, 8911u);
                const float fcx = (float)(gx12 * 12 + 6), fcy = (float)(gy12 * 12 + 6);
                const float cl = nD.GetNoise(fcx * 0.017f + 90.f, fcy * 0.017f + 400.f);
                const float chance = (cl > 0.24f ? 0.72f : 0.f) + (dp > 0.35f ? 0.10f * dp : 0.f) + 0.018f;
                if ((float)(fh & 1023u) / 1023.f < chance) {
                    const int ox = 2 + (int)((fh >> 10) % 8u), oy = 2 + (int)((fh >> 14) % 6u);
                    const int dx = wx - (gx12 * 12 + ox), dy = wy - (gy12 * 12 + oy);
                    const float sp = nC.GetNoise(fcx * 0.0075f + 700.f, fcy * 0.0075f);
                    u32 petal, mid, lite;
                    const bool spike = sp > 0.62f;  // cardinal flower: a red spike instead of a four-petal bloom
                    if (spike) petal = HEX(0xd2462f), mid = HEX(0x9c2e22), lite = HEX(0xf2725a);
                    else if (sp < -0.30f) petal = HEX(0xd98aaa), mid = HEX(0xf7d9e3), lite = HEX(0xf0b2c9);  // bog pink
                    else if (sp < 0.10f) petal = HEX(0xe2b92f), mid = HEX(0xfff0a0), lite = HEX(0xf4d65e);  // marsh marigold
                    else if (sp < 0.45f) petal = HEX(0xdfe6d0), mid = HEX(0xe9bb3a), lite = HEX(0xffffff);  // arrowhead
                    else if (!spike) petal = HEX(0x7c5fc4), mid = HEX(0xd9c9ff), lite = HEX(0xa68be0);       // pickerelweed
                    if (spike) {
                        if (dx == 0 && dy == -3) c = lite;
                        else if (dx == 0 && dy >= -2 && dy <= -1) c = petal;
                        else if ((dx == -1 || dx == 1) && (dy == -1 || dy == -2) && ((fh >> 3) & 1u) == (uint32_t)(dy == -1)) c = petal;
                        else if (dx == 0 && dy == 0) c = mid;
                        else if (dx == 0 && (dy == 1 || dy == 2)) c = HEX(0x2f5a30);
                        else if (dy == 2 && dx == (int)(fh & 1u) * 2 - 1) c = HEX(0x4c8040);
                        else if (dx == 1 && dy == 3) c = RGBA(10, 20, 12, 90);
                    } else
                    if (dx == 0 && dy == 0) c = mid;
                    else if (dy == -1 && dx == 0) c = lite;
                    else if ((dx == 0 && dy == 1) || (dy == 0 && (dx == -1 || dx == 1))) c = petal;
                    else if (dx == 0 && (dy == 2 || dy == 3)) c = HEX(0x2f5a30);       // the stem
                    else if (dy == 3 && dx == (int)(fh & 1u) * 2 - 1) c = HEX(0x4c8040);  // a leaf
                    else if (dx == 1 && dy == 4) c = RGBA(10, 20, 12, 90);                // its shadow
                }
            }
            if (c == 0u && (own == 0 || own == 1) && sh[0] + sh[1] > 0.9f) {
                // roots: the ridge lines of a noise field, broken into runs, in clusters
                auto rl = [&](float px, float py, float& w) {  // is this pixel on a root? (w: the half width allowed here)
                    const float r = nD.GetNoise(px * 0.03f, py * 0.03f + 300.f);
                    const float cl = nC.GetNoise(px * 0.021f + 40.f, py * 0.021f + 9.f);
                    const float runs = nB.GetNoise(px * 0.07f + 50.f, py * 0.07f);
                    w = 0.05f + 0.02f * cl;
                    return cl > (own == 1 ? -0.25f : 0.1f) && runs > -0.45f && fabsf(r) < w;
                };
                float w0, w1;
                if (rl(X, Y, w0)) {
                    c = own == 1 ? HEX(0x3a2a1b) : HEX(0x2e2217);
                    if (!rl(X, Y - 1.f, w1)) c = mixc(c, HEX(0x8a6a44), 0.6f);  // the lit upper edge of a root
                } else if (rl(X, Y - 1.f, w1) && (hh & 3u) != 0u) c = RGBA(14, 10, 6, 110);  // its shade on the ground below
            }
            if (c == 0u && own == 3 && sh[3] > 0.78f) {
                // duckweed: sheets, thicker where the water meets the shore
                const float dw = nA.GetNoise(X * 0.043f + 90.f, Y * 0.043f) * 0.7f + nC.GetNoise(X * 0.2f, Y * 0.2f + 4.f) * 0.3f;
                const float dens = (dw - 0.22f) * 1.5f * (sh[3] < 0.93f ? 1.5f : 1.f);
                if (dens > 0.f && (float)(hh & 255u) / 255.f < dens) c = (hh >> 9) & 1u ? HEX(0x93b85a) : HEX(0x6f9a47);
            }
            if (c == 0u && own == 3 && sh[3] > 0.70f && sh[3] < 0.995f) {
                // pickerelweed standing in the shallows along the shore: a violet spike on a green blade, in stands of three or four
                const int gx10 = wx / 10, gy10 = wy / 10;
                const uint32_t fh = hash2(gx10, gy10, 8923u);
                const float fcx = (float)(gx10 * 10 + 5), fcy = (float)(gy10 * 10 + 5);
                const float cl = nD.GetNoise(fcx * 0.03f + 20.f, fcy * 0.03f + 800.f);
                if (cl > 0.05f && (fh & 3u) != 0u) {
                    const int dx = wx - (gx10 * 10 + 3 + (int)((fh >> 4) % 4u)), dy = wy - (gy10 * 10 + 3 + (int)((fh >> 8) % 3u));
                    if (dx == 0 && dy == -3) c = HEX(0xc9b6f6);                       // the tip, lit
                    else if (dx == 0 && dy == -2) c = HEX(0xa68be0);
                    else if (dx == 0 && (dy == -1 || dy == 0)) c = HEX(0x7c5fc4);     // the spike
                    else if ((dx == -1 || dx == 1) && dy == -1 && (fh & 16u)) c = HEX(0x9a80d8);  // a floret to one side
                    else if (dx == 0 && dy == 1) c = HEX(0x5a43a0);                   // its shaded base
                    else if ((dx == -1 || dx == 1) && dy == 1) c = HEX(0x4c8a3c);     // the blades
                    else if (dx == 0 && dy == 2) c = HEX(0x2f5a30);
                    else if ((dx == -1 || dx == 1) && dy == 2) c = HEX(0x356a34);
                    else if (dy == 3 && dx >= -1 && dx <= 1 && (fh & 8u)) c = RGBA(6, 20, 14, 80);  // a reflection smear
                }
            }
            if (c == 0u && (own == 0 || own == 1) && sh[0] + sh[1] > 0.9f) {
                // light and shade: the swamp ground was one mid value all over. Broad, slanted patches of sun come through the canopy (warm, dithered at the edge) and between them
                // lie pools of deep shade, so the ground has a real light and a real dark; the grass takes more of both than the bare mud
                const float NX = tm ? (float)(wx & ~1) + 1.f : X, NY = tm ? (float)(wy & ~1) + 1.f : Y;
                const float bay = dm ? (BAYER4[(wy & 3) * 4 + (wx & 3)] + 0.5f) / 16.f : 0.5f;
                const float u = NX + 0.75f * NY, v = NY - 0.30f * NX;  // the patches are slanted and stretched along the light
                const float L = nA.GetNoise(u * 0.0105f + 900.f, v * 0.024f) * 0.62f + nC.GetNoise(NX * 0.032f + 30.f, NY * 0.032f + 640.f) * 0.38f;
                const float amp = own == 1 ? 1.f : 0.65f;
                if (L > 0.22f) {
                    const float q = clampf((L - 0.22f) / 0.20f, 0.f, 1.f) * amp;
                    if (dm ? q > bay : q > 0.5f) c = own == 1 ? RGBA(222, 236, 128, q > 0.8f ? 74 : 54) : RGBA(238, 214, 150, q > 0.8f ? 62 : 44);
                } else if (L < -0.20f) {
                    const float q = clampf((-0.20f - L) / 0.22f, 0.f, 1.f) * amp;
                    if (dm ? q > bay : q > 0.5f) c = RGBA(6, 16, 10, q > 0.8f ? 112 : 78);
                }
            }
            if (c != 0u) {
                im.set(x, y, c);
                any = true;
            }
        }
    SDL_Texture* t = any ? toTex(ren, im) : nullptr;
    swDetTex[key] = t;
    return t;
}

// ---- swamp boardwalks
// A trail tile the generator marked (World::plank) is laid with planks over its own ground. The boards lie across the way (a board every 4 px, a dark gap between, butt
// joints every so often, four weathered tones, the odd knot, a streak of moss); along each side that borders water there is a beam, a shadow on the water, and a post
// every fourth board. Where the deck ends on trail ground the boards just stop with a cut edge.
SDL_Texture* Game::swampPlankChunk(int cx, int cy) {
    if (swEdGen != swKey(world)) {
        freeSwampEdge();
        swEdGen = swKey(world);
    }
    const int key = cy * 4096 + cx;
    if (auto it = swPlkTex.find(key); it != swPlkTex.end()) return it->second;
    auto pk = [&](int tx, int ty) { return tx >= 0 && ty >= 0 && tx < MW && ty < MH && world.plank[ty][tx] != 0; };
    bool any = false;
    for (int j = 0; j < 8 && !any; j++)
        for (int i = 0; i < 8 && !any; i++) any = pk(cx * 8 + i, cy * 8 + j);
    if (!any) return swPlkTex[key] = nullptr;
    constexpr int P = 8 * TS;
    static const u32 WOOD[4] = {HEX(0x8f6a43), HEX(0x9b7549), HEX(0x805e39), HEX(0xa68156)};
    const u32 gap = HEX(0x2a1d12), beam = HEX(0x4b3320), postLit = HEX(0x8a6a45), post = HEX(0x5b3d24), postLow = HEX(0x1c120a);
    Img im(P, P);
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const int wx = cx * P + x, wy = cy * P + y, tx = wx / TS, ty = wy / TS;
            if (tx >= MW || ty >= MH || !pk(tx, ty)) continue;
            // the way runs along the axis with more deck in a 5-tile reach
            int h = 0, v = 0;
            for (int d = -3; d <= 3; d++) h += pk(tx + d, ty), v += pk(tx, ty + d);
            const bool horiz = h != v ? h > v : (pk(tx - 1, ty) || pk(tx + 1, ty));  // along x: the boards stand upright, side by side along x
            const int u = horiz ? wx : wy, w = horiz ? wy : wx;   // u along the way, w across it
            const int lx = wx - tx * TS, ly = wy - ty * TS;
            const int lw = horiz ? ly : lx;                       // position across the way in this tile, 0..TS-1
            const int lu = horiz ? lx : ly;
            // the neighbours across the way (-, +) and along it (-, +)
            const bool nAcrossLo = horiz ? pk(tx, ty - 1) : pk(tx - 1, ty), nAcrossHi = horiz ? pk(tx, ty + 1) : pk(tx + 1, ty);
            const bool nAlongLo = horiz ? pk(tx - 1, ty) : pk(tx, ty - 1), nAlongHi = horiz ? pk(tx + 1, ty) : pk(tx, ty + 1);
            auto wetN = [&](int ox, int oy) {
                const int g = swGround(world, tx + ox, ty + oy);
                return g == 3 || g == 4;
            };
            const bool wetLo = !nAcrossLo && (horiz ? wetN(0, -1) : wetN(-1, 0)), wetHi = !nAcrossHi && (horiz ? wetN(0, 1) : wetN(1, 0));
            const int dLo = lw, dHi = TS - 1 - lw;  // distance to each side
            const int bi = (int)floorf((float)u / 4.f);
            const uint32_t bh = hash2(bi, 3, 8301u);
            u32 c;
            if (u % 4 == 3) c = gap;
            else {
                const int seg = (w + (int)(bh % 24u) + 40) / 24;
                c = WOOD[(hash2(bi, seg, 8303u) >> 2) & 3u];
                if (((w + (int)(bh % 24u) + 40) % 24) == 0) c = gap;                    // a butt joint
                else if ((hash2(wx, wy, 8305u) & 63u) == 0) c = mixc(c, HEX(0x4a3420), 0.6f);  // a knot
                else if ((hash2(wx >> 1, wy >> 1, 8307u) & 31u) == 0) c = HEX(0x5d7a3d);       // moss in a crack
                else if (u % 4 == 0) c = mixc(c, HEX(0xc9a674), 0.18f);                         // the lit edge of a board
            }
            // sides: a beam along the edge, a shadow outside it; a post every fourth board
            auto side = [&](int d, bool wetSide, bool noNb) {
                if (!noNb) return;
                if (wetSide) {
                    if (d == 0) c = RGBA(8, 14, 10, 150);
                    else if (d == 1) c = beam;
                    else if (d == 2) c = mixc(c, beam, 0.5f);
                    if (bi % 4 == 0 && (u % 4) < 2) {
                        if (d == 0) c = postLow;
                        else if (d == 1) c = postLit;
                        else if (d == 2) c = post;
                    }
                } else if (d == 0) c = beam;
            };
            side(dLo, wetLo, !nAcrossLo);
            side(dHi, wetHi, !nAcrossHi);
            // the ends of a deck on trail ground: a cut board edge
            if (!nAlongLo && lu == 0) c = beam;
            if (!nAlongHi && lu == TS - 1) c = beam;
            im.set(x, y, c);
            (void)w;
        }
    SDL_Texture* t = toTex(ren, im);
    swPlkTex[key] = t;
    return t;
}

// ---- swamp water
// The murk and the bog used to be one flat colour per tile with a few dashes that jumped between four frames, the same on every tile, so a lagoon read as a grid.
// Now the water is painted in world pixels (swampWaterChunk, baked): a smooth gradient from the pale, silty shallows at the shore to the black deep, patched with
// slow algae / silt / tannin blotches, with Bayer dithering between the tones. On top of it two tileable, seamless patterns scroll at different speeds and in different
// directions (light ripple lines with a few glints; dark streaks), so the surface flows without any tile seam or repeat. swampWater is the opacity of it all
// (0 = the old tiles); the pads, bubbles and rings of drawSwampLife sit on top.
SDL_Texture* Game::swampWaterChunk(int cx, int cy) {
    if (swEdGen != swKey(world)) {
        freeSwampEdge();
        swEdGen = swKey(world);
    }
    if (swDistGen != world.genCount || swDist.empty()) {  // how far each water tile is from dry ground (3-4 chamfer distance, in thirds of a tile)
        swDistGen = world.genCount;
        swDist.assign((size_t)MW * MH, 0);
        const int INF = 250;
        auto isW = [&](int x, int y) { const int g = swGround(world, x, y); return g == 3 || g == 4; };
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) swDist[(size_t)y * MW + x] = isW(x, y) ? INF : 0;
        auto at = [&](int x, int y) -> int { return x < 0 || y < 0 || x >= MW || y >= MH ? INF : swDist[(size_t)y * MW + x]; };
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                int d = at(x, y);
                if (d == 0) continue;
                d = std::min({d, at(x - 1, y) + 3, at(x, y - 1) + 3, at(x - 1, y - 1) + 4, at(x + 1, y - 1) + 4});
                swDist[(size_t)y * MW + x] = (uint8_t)std::min(d, INF);
            }
        for (int y = MH - 1; y >= 0; y--)
            for (int x = MW - 1; x >= 0; x--) {
                int d = at(x, y);
                if (d == 0) continue;
                d = std::min({d, at(x + 1, y) + 3, at(x, y + 1) + 3, at(x + 1, y + 1) + 4, at(x - 1, y + 1) + 4});
                swDist[(size_t)y * MW + x] = (uint8_t)std::min(d, INF);
            }
    }
    const int key = cy * 4096 + cx;
    if (auto it = swWatTex.find(key); it != swWatTex.end()) return it->second;
    if (swWatBudget <= 0) return nullptr;
    swWatBudget--;
    if (swWatTex.size() > 220)
        for (auto it = swWatTex.begin(); it != swWatTex.end();) {
            const int ox = it->first % 4096, oy = it->first / 4096;
            if (std::max(std::abs(ox - cx), std::abs(oy - cy)) > 4) {
                if (it->second) SDL_DestroyTexture(it->second);
                it = swWatTex.erase(it);
            } else
                ++it;
        }
    constexpr int P = 8 * TS;
    FastNoiseLite nA, nB, nC;
    auto setup = [&](FastNoiseLite& n, uint32_t m, uint32_t a) {
        n.SetSeed((int)(world.seed * m + a));
        n.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        n.SetFrequency(1.f);
    };
    setup(nA, 668265263u, 0x3d1fu);
    setup(nB, 2246822519u, 0x1a77u);
    setup(nC, 374761393u, 0x5c93u);
    static const u32 MURK[5] = {HEX(0x5f8452), HEX(0x4d6e47), HEX(0x5b6c45), HEX(0x3f6139), HEX(0x3a5a38)};  // pale shallows, water, silt, algae, dark algae
    static const u32 BOG[4] = {HEX(0x37543f), HEX(0x2b4237), HEX(0x213529), HEX(0x1a2a23)};                    // shore, water, deep, abyss
    auto dist = [&](int tx, int ty) -> float {  // in tiles; off the map: deep
        if (tx < 0 || ty < 0 || tx >= MW || ty >= MH) return 9.f;
        return swDist[(size_t)ty * MW + tx] / 3.f;
    };
    Img im(P, P);
    bool any = false;
    const bool tm = swTileOn(world), dm = swDitherOn(world);
    const bool dm0 = dm;  // (the depth cues are dithered tone steps: with "swamp dithering" off the water keeps its flat bands)  // tile-faithful: the blotches on 2 x 2 pixel cells; dither off: flat bands
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const int wx = cx * P + x, wy = cy * P + y;
            if (wx / TS >= MW || wy / TS >= MH) continue;
            const int own = swGround(world, wx / TS, wy / TS);
            if (own != 3 && own != 4) continue;
            const float X = (float)wx + 0.5f, Y = (float)wy + 0.5f;
            const float NX = tm ? (float)(wx & ~1) + 1.f : X, NY = tm ? (float)(wy & ~1) + 1.f : Y;  // where the blotch noise is read
            const float gx = X / TS - 0.5f, gy = Y / TS - 0.5f;
            const int ix = (int)floorf(gx), iy = (int)floorf(gy);
            const float fx = gx - ix, fy = gy - iy;
            const float dd = dist(ix, iy) * (1.f - fx) * (1.f - fy) + dist(ix + 1, iy) * fx * (1.f - fy) + dist(ix, iy + 1) * (1.f - fx) * fy + dist(ix + 1, iy + 1) * fx * fy;
            const float v = nA.GetNoise(NX * 0.021f, NY * 0.021f) * 0.6f + nB.GetNoise(NX * 0.07f + 30.f, NY * 0.07f) * 0.4f;
            const float bay = !dm ? 0.f : (BAYER4[(wy & 3) * 4 + (wx & 3)] + 0.5f) / 16.f - 0.5f;
            u32 c;
            if (own == 3) {
                int idx = 1;
                const float shore = 1.35f - dd;                // pale and silty where the water is thin
                if (shore + bay * 0.8f > 0.45f) idx = 0;
                else if (v + bay * 0.5f > 0.34f) idx = 2;      // silt drifting in
                else if (v + bay * 0.5f < -0.36f) idx = v < -0.62f ? 4 : 3;  // algae
                c = MURK[idx];
                if (idx <= 1 && dm0) {                          // the bed shows through the shallows: sand ripples (long contour lines of a stretched noise) and a few pebbles
                    const float rp = nB.GetNoise(NX * 0.035f + 60.f, NY * 0.19f);
                    if (fabsf(rp) < (idx == 0 ? 0.030f : 0.018f)) c = mixc(c, rp > 0.f ? HEX(0x8fae74) : HEX(0x2f4a31), idx == 0 ? 0.42f : 0.30f);
                    else if ((hash2(wx, wy, 9201u) & 127u) == 0u) c = mixc(c, HEX(0xa9bf86), 0.55f);
                    else if ((hash2(wx, wy, 9202u) & 191u) == 0u) c = mixc(c, HEX(0x24382a), 0.45f);
                }
            } else {
                const float lvl = (dd - 1.f) * 0.55f + v * 0.6f + 0.5f + bay * 0.9f;
                int bi = std::max(0, std::min(3, (int)floorf(lvl)));
                if (dm0 && dd > 1.6f) {                         // open water has depth cues: broad slow light and dark swells, sink pools, and the sky's glare
                    const float sw = nC.GetNoise(NX * 0.012f + 11.f, NY * 0.016f) + 0.5f * nB.GetNoise(NX * 0.03f, NY * 0.04f + 70.f);
                    if (bi >= 2 && sw > 0.42f + bay * 0.25f) bi--;        // a pale swell where the sky lies on the water
                    else if (bi <= 2 && sw < -0.46f + bay * 0.25f && dd > 2.4f) bi++;  // a dark one where the canopy does
                }
                c = BOG[bi];
                if (dm0 && dd > 1.9f) {
                    // a sink pool: a round of deeper water in rings (every fourth 88 px cell has one), darker towards the middle, a pale arc on the lit upper left of its lip
                    const int gx2 = (int)floorf(wx / 88.f), gy2 = (int)floorf(wy / 88.f);
                    for (int oy2 = -1; oy2 <= 0; oy2++)
                        for (int ox2 = -1; ox2 <= 0; ox2++) {
                            const int cgx = gx2 + ox2, cgy = gy2 + oy2;
                            const uint32_t hh = hash2(cgx, cgy, 9101u);
                            if ((hh & 3u) != 0u) continue;
                            const float pcx = cgx * 88.f + 20.f + (float)((hh >> 4) % 48u), pcy = cgy * 88.f + 20.f + (float)((hh >> 10) % 48u);
                            if (dist((int)(pcx / TS), (int)(pcy / TS)) < 2.6f) continue;
                            const float rx = 11.f + (float)((hh >> 16) % 11u), ry = rx * 0.55f;
                            const float ex = (X - pcx) / rx, ey = (Y - pcy) / ry;
                            const float e = ex * ex + ey * ey + 0.10f * nA.GetNoise(NX * 0.2f, NY * 0.2f);
                            if (e >= 1.f) continue;
                            if (e < 0.22f) c = HEX(0x101a15);
                            else if (e < 0.5f) c = BOG[3];
                            else if (e < 0.78f) c = BOG[2];
                            else c = (bay + 0.5f) > (e - 0.78f) / 0.22f * 0.9f ? BOG[2] : BOG[1];
                            if (e > 0.82f && ey < -0.1f && ex < 0.2f) c = BOG[0];     // the lit lip
                        }
                    // a streak of sky glare: a thin, long ellipse, half dithered away at its ends
                    const int hx2 = (int)floorf(wx / 120.f), hy2 = (int)floorf(wy / 72.f);
                    const uint32_t gh = hash2(hx2, hy2, 9102u);
                    if ((gh & 7u) == 0u && v > -0.1f) {
                        const float gcx = hx2 * 120.f + 25.f + (float)((gh >> 4) % 70u), gcy = hy2 * 72.f + 14.f + (float)((gh >> 11) % 44u);
                        const float len = 14.f + (float)((gh >> 18) % 18u);
                        const float ge = ((X - gcx) / len) * ((X - gcx) / len) + ((Y - gcy) / 1.4f) * ((Y - gcy) / 1.4f);
                        if (ge < 1.f && dist((int)(gcx / TS), (int)(gcy / TS)) > 2.f && ((ge < 0.55f) || ((wx + wy) & 1) == 0)) c = mixc(c, HEX(0x9cc2ae), ge < 0.3f ? 0.34f : 0.2f);
                    }
                }
            }
            im.set(x, y, c);
            any = true;
        }
    SDL_Texture* t = any ? toTex(ren, im) : nullptr;
    swWatTex[key] = t;
    return t;
}
float Game::swampWetness(float wx, float wy) const {
    if (world.mapId != B_SWAMP) return 0.f;
    static const int off[9][2] = {{0, 0}, {-24, 0}, {24, 0}, {0, -16}, {0, 16}, {-40, 0}, {40, 0}, {-20, 12}, {20, -12}};
    float w = 0.f;
    for (const auto& o : off) {
        const int tx = (int)floorf((wx + o[0]) / TS), ty = (int)floorf((wy + o[1]) / TS);
        const int g = tx < 0 || ty < 0 || tx >= MW || ty >= MH ? -1 : swGround(world, tx, ty);
        w += g == 4 ? 1.f : g == 3 ? 0.85f : 0.f;
    }
    return w / 9.f;
}
// two seamless 64 px patterns, kept in 128 x 128 textures (the pattern twice over, so a 16 px tile at any offset is one rectangle)
void Game::swampFlowInit() {
    const int fm = swDitherOn(world) ? 0 : 1;  // 1: the swells as flat patches
    if (swFlow[0] && swFlowMode == fm) return;
    for (SDL_Texture*& ft : swFlow)
        if (ft) SDL_DestroyTexture(ft), ft = nullptr;
    swFlowMode = fm;
    const bool newPads = !swPad[0];
    auto wave = [](float x, float y, int kx, int ky, float ph) { return sinf(6.2831853f * (kx * x + ky * y) / 64.f + ph); };
    Img a(128, 128), b(128, 128);
    // crests: the tops of the peaks of an interference pattern stretched across the way (short, wavy, mostly horizontal dashes: a light top edge, a dark lower edge)
    auto crest = [&](float px, float py) {
        const float u = px + 4.f * wave(px, py, 0, 2, 0.7f), v = py + 2.f * wave(px, py, 1, 1, 1.9f);
        return wave(u, v, 0, 3, 0.f) + 0.85f * wave(u, v, 1, 5, 1.3f) + 0.7f * wave(u, v, 2, 2, 2.1f) + 0.55f * wave(u, v, -1, 7, 0.4f);
    };
    // slow dark swells: broad soft patches, dithered
    auto swell = [&](float px, float py) {
        const float u = px + 5.f * wave(px, py, 1, 0, 0.3f), v = py + 5.f * wave(px, py, 0, 1, 2.2f);
        return wave(u, v, 1, 1, 0.f) + 0.9f * wave(u, v, 1, -2, 1.1f) + 0.7f * wave(u, v, 2, 1, 2.4f);
    };
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            const float px = (float)(x & 63), py = (float)(y & 63);
            const float thr = 1.75f;
            const bool in = crest(px, py) > thr;
            if (in && crest(px, py - 1.f) <= thr) a.set(x, y, RGBA(190, 224, 192, 105));          // the lit top edge of a crest
            else if (in && crest(px, py + 1.f) <= thr) a.set(x, y, RGBA(10, 24, 18, 70));        // its shaded lower edge
            else if ((hash2(x & 63, y & 63, 8401u) & 255u) == 0u) a.set(x, y, RGBA(235, 250, 235, 190));  // a glint
            if (swell(px, py) > 1.5f && (fm ? true : ((x + y) & 1) == 0)) b.set(x, y, fm ? RGBA(8, 20, 14, 26) : RGBA(8, 20, 14, 46));  // (dither off: a flat patch)
        }
    // drifting duckweed: small clusters of fleck-sized leaves, wrapped so the 64 px pattern is seamless
    Img dw(128, 128);
    for (int cl = 0; cl < 14; cl++) {
        const uint32_t h = hash2(cl, 3, 8901u);
        int px = (int)(h & 63u), py = (int)((h >> 6) & 63u);
        const int len = 3 + (int)((h >> 12) % 6u);
        for (int k = 0; k < len; k++) {
            const uint32_t hk = hash2(cl, k, 8902u);
            const u32 col = (hk & 3u) == 0u ? RGBA(150, 196, 104, 235) : (hk & 3u) == 1u ? RGBA(112, 164, 80, 235) : RGBA(78, 130, 60, 230);
            for (int oy = 0; oy < 2; oy++)
                for (int ox = 0; ox < 2; ox++)
                    if (ox == 0 || oy == 0 || (hk & 4u)) {
                        const int X = (px + ox) & 63, Y = (py + oy) & 63;
                        for (int rx = 0; rx < 2; rx++)
                            for (int ry = 0; ry < 2; ry++) dw.set(X + 64 * rx, Y + 64 * ry, col);
                    }
            px += (int)((hk >> 3) % 3u) - 1 + ((hk & 8u) ? 1 : 0);
            py += (int)((hk >> 6) % 3u) - 1;
        }
    }
    swFlow[0] = toTex(ren, a);
    swFlow[1] = toTex(ren, b);
    swFlow[2] = toTex(ren, dw);
    // lily pads: 9 x 7, centre (4,3); notch on the left or the right; plain or in flower
    for (int vv = 0; vv < 8 && newPads; vv++) {
        Img p(9, 8);
        const bool left = vv & 1;
        const int flower = vv >> 1;  // 0 plain, 1 pink, 2 white with a gold heart, 3 lilac
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 9; x++) {
                const float ex = (x - 4) / 4.4f, ey = (y - 3) / 3.3f;
                if (ex * ex + ey * ey <= 1.f) {
                    const bool notch = (y == 3 || (y == 2 && x != 4 && (left ? x < 4 : x > 4) && x > 1 && x < 7 && false)) && (left ? x <= 4 : x >= 4);
                    if (notch) continue;
                    const float e = ex * ex + ey * ey;
                    u32 c = e > 0.6f ? HEX(0x2f5f35) : y < 3 ? HEX(0x6aa852) : HEX(0x4a8a44);
                    if (y == 1 && x >= 3 && x <= 5 && e <= 0.6f) c = HEX(0x86c066);  // the sheen
                    p.set(x, y, c);
                } else if (y >= 4 && ex * ex + (ey - 0.7f) * (ey - 0.7f) <= 1.05f) p.set(x, y, RGBA(14, 28, 20, 110));
            }
        if (flower == 1) p.set(4, 4, HEX(0xe9a9c4)), p.set(5, 4, HEX(0xf4cfdd)), p.set(4, 5, HEX(0xd98aaa));
        else if (flower == 2) p.set(3, 4, HEX(0xf2f4e6)), p.set(5, 4, HEX(0xf2f4e6)), p.set(4, 5, HEX(0xdfe6d0)), p.set(4, 4, HEX(0xe9b83a));
        else if (flower == 3) p.set(4, 4, HEX(0xcbb6f2)), p.set(5, 4, HEX(0xe3d6fa)), p.set(4, 5, HEX(0x9a80d8)), p.set(3, 4, HEX(0xb59be8));
        swPad[vv] = toTex(ren, p);
    }
}
// the life on the water: lily pads that bob and drift and, now and then, send out a ring; bubbles rising in the deep bog; a fish rising on open murk
void Game::drawSwampLife(int tx0, int ty0, int tx1, int ty1) {
    swampFlowInit();
    const float t = timeAcc;
    const int x0 = tx0 * TS, y0 = ty0 * TS, x1 = (tx1 + 1) * TS, y1 = (ty1 + 1) * TS;
    auto ring = [&](float wx, float wy, float r, int a) {
        const int n = std::max(10, (int)(r * 4.f));
        for (int k = 0; k < n; k++) {
            const float an = 6.2831853f * k / n;
            fillRect((int)lroundf(wx + r * cosf(an)) - camX, (int)lroundf(wy + r * 0.55f * sinf(an)) - camY, 1, 1, RGBA(176, 214, 184, a));
        }
    };
    auto all4 = [&](int px, int py, int rx, int ry, int g) {
        for (int k = 0; k < 4; k++)
            if (swGround(world, (px + (k & 1 ? rx : -rx)) / TS, (py + (k & 2 ? ry : -ry)) / TS) != g) return false;
        return true;
    };
    const float lvl = clampf(world.tune.swampWater, 0.f, 1.f);
    const int a8 = (int)(255 * lvl);
    // reflections: the foot of every tree, the witch tree and the stilt hut mirrored in the water beside it. The lower part of the picture is flipped under its foot, in strips that
    // sway a pixel to either side, fading with depth, and drawn only over the water tiles (a clip rectangle per run of water in a row); the objects themselves are drawn later, over it.
    if (const float rk = lvl * clampf(world.tune.swampReflect, 0.f, 1.f); rk > 0.02f && interior < 0 && delve < 0) {
        auto isWater = [&](int tx, int ty) { const int g = swGround(world, tx, ty); return g == 3 || g == 4; };
        auto reflect = [&](const Spr& s, float wx, float wy, float ph, bool flip, int maxH) {
            if (!s.t) return;
            int tw = 0, th = 0;
            SDL_QueryTexture(s.t, nullptr, nullptr, &tw, &th);
            const float k = (float)tw / (float)s.w;  // texture pixels to a picture pixel
            const int N = std::min(maxH, s.ay + 1);
            const int ax = flip ? s.w - 1 - s.ax : s.ax;
            const int bx = (int)floorf(wx) - (int)lroundf(ax * s.sc), by = (int)floorf(wy) + 1, dw = std::max(1, (int)lroundf(s.w * s.sc));
            bool reach = false;  // any water under the picture's mirror image?
            for (int ty = by / TS; ty <= (by + (int)lroundf(N * s.sc)) / TS && !reach; ty++)
                for (int tx = bx / TS; tx <= (bx + dw) / TS && !reach; tx++) reach = isWater(tx, ty);
            if (!reach) return;
            SDL_SetTextureColorMod(s.t, 58, 86, 72);
            constexpr int STRIP = 3;
            for (int r = 0; r < N; r += STRIP) {
                const int hh = std::min(STRIP, N - r);
                const float fade = 1.f - 0.85f * (float)r / (float)N;
                SDL_SetTextureAlphaMod(s.t, (Uint8)clampf(rk * 200.f * fade, 0.f, 255.f));
                const SDL_Rect src{0, (int)lroundf((s.ay - r - hh + 1) * k), tw, std::max(1, (int)lroundf(hh * k))};
                const int dy = by + (int)lroundf(r * s.sc), dh = std::max(1, (int)lroundf(hh * s.sc));
                const int dx = bx + (int)lroundf(sinf(timeAcc * 1.6f + r * 0.9f + ph) * 1.2f);
                const SDL_Rect dst{dx - camX, dy - camY, dw, dh};
                for (int ty = dy / TS; ty <= (dy + dh - 1) / TS; ty++)
                    for (int tx = bx / TS - 1; tx <= (bx + dw) / TS + 1;) {
                        if (!isWater(tx, ty)) { tx++; continue; }
                        int te = tx;
                        while (isWater(te + 1, ty) && te + 1 <= (bx + dw) / TS + 1) te++;
                        const SDL_Rect clip{tx * TS - camX, ty * TS - camY, (te - tx + 1) * TS, TS};
                        SDL_RenderSetClipRect(ren, &clip);
                        SDL_RenderCopyEx(ren, s.t, &src, &dst, 0, nullptr, flip ? (SDL_RendererFlip)(SDL_FLIP_VERTICAL | SDL_FLIP_HORIZONTAL) : SDL_FLIP_VERTICAL);
                        tx = te + 1;
                    }
            }
            SDL_RenderSetClipRect(ren, nullptr);
            SDL_SetTextureAlphaMod(s.t, 255);
            SDL_SetTextureColorMod(s.t, 255, 255, 255);
        };
        for (auto it = std::lower_bound(world.props.begin(), world.props.end(), (float)(y0 - 40), [](const Prop& a, float y) { return a.y < y; }); it != world.props.end() && it->y <= (float)(y1 + 4); ++it) {
            const Prop& pr = *it;
            if (pr.x < x0 - 40 || pr.x > x1 + 40) continue;
            switch (pr.kind) {
                case P_DEADTREE0: case P_DEADTREE1: {
                    if (SWAMP_NEW_TREES && world.mapId == B_SWAMP) { reflect(A.snag[pr.kind - P_DEADTREE0][0], pr.x, pr.y + 1, pr.ph, false, 44); break; }  // (the swamp's snag: the first frame)
                    const int fr = ((int)(windT * DEAD_SPRUCE_FPS + pr.ph * DEAD_SPRUCE_FRAMES / 6.2832f) % DEAD_SPRUCE_FRAMES + DEAD_SPRUCE_FRAMES) % DEAD_SPRUCE_FRAMES;
                    reflect(A.deadSpruce[fr], pr.x, pr.y + 1, pr.ph, pr.kind == P_DEADTREE1, 44);
                } break;
                case P_CYPRESS0: case P_CYPRESS1: {
                    const int sz = pr.kind - P_CYPRESS0, lk = cypressLook(pr.x, pr.y);
                    reflect(A.cypress[sz][lk][0], pr.x, pr.y + 1, pr.ph, false, sz ? 30 : 40);  // (the first frame: the trunk is still, and the moss is too thin to mirror)
                } break;
                case P_WITCHTREE: reflect(A.witchA[0], pr.x, pr.y, pr.ph, false, 40); break;
                case P_ELDERCYPRESS: reflect(A.elder[0], pr.x, pr.y + 1, pr.ph, false, (int)lroundf(60 * SW_ELDER_K)); break;
                case P_DROWNEDCHAPEL: reflect(A.chapel[0], pr.x, pr.y + 1, pr.ph, false, (int)lroundf(50 * SW_CHAPEL_K)); break;
                case P_STILTHUT: reflect(A.stiltA[0], pr.x, pr.y, pr.ph, false, 26); break;
                default: break;
            }
        }
    }
    // pads (the same cells and spots the ground detail used to bake them at)
    const int CELL = 18;
    for (int ccy = std::max(0, y0 / CELL - 1); ccy <= y1 / CELL; ccy++)
        for (int ccx = std::max(0, x0 / CELL - 1); ccx <= x1 / CELL; ccx++) {
            const uint32_t ch = hash2(ccx, ccy, 8203u);
            if ((ch & 7u) >= 2u) continue;
            const int px = ccx * CELL + 5 + (int)((ch >> 4) % 8u), py = ccy * CELL + 4 + (int)((ch >> 9) % 9u);
            if (px < x0 - 12 || px > x1 + 12 || py < y0 - 12 || py > y1 + 12 || !all4(px, py, 6, 5, 3)) continue;
            const float ph = ((ch >> 16) & 255u) / 40.f;
            const int ox = (int)lroundf(1.2f * sinf(t * 0.23f + ph * 1.7f)), oy = (int)lroundf(0.6f * sinf(t * 0.8f + ph));
            const uint32_t fl = (ch & 0x3Fu) < 10u ? 1u + (ch >> 22) % 3u : 0u;  // about one pad in six is in flower: pink, white or lilac
            SDL_Texture* pt = swPad[((ch & 0x100u) ? 1 : 0) | (int)(fl << 1)];
            SDL_SetTextureAlphaMod(pt, (Uint8)a8);
            SDL_Rect dst{px + ox - 4 - camX, py + oy - 3 - camY, 9, 8};
            SDL_RenderCopy(ren, pt, nullptr, &dst);
            const float q = fmodf(t / 9.f + ((ch >> 8) & 255u) / 255.f, 1.f);  // now and then a ring spreads from it
            if (q < 0.3f && ((ch >> 20) & 3u) != 0u && all4(px, py, 10, 7, 3)) ring((float)px + ox, (float)py + oy + 1.f, 3.f + q / 0.3f * 5.f, (int)((1.f - q / 0.3f) * 110 * lvl));
        }
    // bubbles in the bog and fish rises on open murk
    const int BC = 20;
    for (int ccy = std::max(0, y0 / BC - 1); ccy <= y1 / BC; ccy++)
        for (int ccx = std::max(0, x0 / BC - 1); ccx <= x1 / BC; ccx++) {
            const uint32_t h = hash2(ccx, ccy, 8501u);
            const int px = ccx * BC + 4 + (int)((h >> 3) % 12u), py = ccy * BC + 4 + (int)((h >> 8) % 12u);
            if (px < x0 - 8 || px > x1 + 8 || py < y0 - 8 || py > y1 + 8) continue;
            if ((h & 7u) < 3u && swGround(world, px / TS, py / TS) == 4 && all4(px, py, 5, 5, 4)) {
                const float q = fmodf(t / (5.f + (float)((h >> 16) % 5u)) + ((h >> 20) & 255u) / 255.f, 1.f);
                const int sx = px - camX, sy = py - camY;
                if (q < 0.25f) fillRect(sx, sy, 1, 1, RGBA(127, 168, 142, (int)(150 * lvl)));
                else if (q < 0.45f) {
                    fillRect(sx, sy, 2, 2, RGBA(127, 168, 142, (int)(170 * lvl)));
                    fillRect(sx, sy, 1, 1, RGBA(200, 230, 210, (int)(200 * lvl)));
                } else if (q < 0.56f) {  // it pops
                    const int a = (int)(130 * lvl);
                    fillRect(sx - 1, sy - 1, 4, 1, RGBA(176, 214, 184, a));
                    fillRect(sx - 1, sy + 2, 4, 1, RGBA(176, 214, 184, a));
                    fillRect(sx - 1, sy, 1, 2, RGBA(176, 214, 184, a));
                    fillRect(sx + 2, sy, 1, 2, RGBA(176, 214, 184, a));
                }
            }
        }
    // dragonflies by day: each wanders on its own loop over a patch of water, darting now and then, wings flickering, with a small shadow on the surface
    if (const float dk = clampf((daylight() - 0.35f) / 0.35f, 0.f, 1.f) * clampf(world.tune.swampDragonflies, 0.f, 1.f) * lvl; dk > 0.02f) {
        const int DC = 72;
        for (int ccy = std::max(0, y0 / DC - 1); ccy <= y1 / DC; ccy++)
            for (int ccx = std::max(0, x0 / DC - 1); ccx <= x1 / DC; ccx++) {
                const uint32_t h = hash2(ccx, ccy, 8701u);
                if ((h & 7u) >= 4u) continue;
                const int bx = ccx * DC + 16 + (int)((h >> 4) % 40u), by = ccy * DC + 14 + (int)((h >> 9) % 40u);
                if (bx < x0 - 40 || bx > x1 + 40 || by < y0 - 30 || by > y1 + 30 || !(all4(bx, by, 6, 5, 3) || all4(bx, by, 6, 5, 4))) continue;
                const float ph = ((h >> 14) & 255u) / 40.f, sp = 0.28f + ((h >> 22) & 7u) * 0.03f;
                const float u = t * sp + ph;
                const float dart = sinf(u * 0.7f) > 0.8f ? 3.2f : 1.f;  // now and then it shoots off
                const float fx = bx + 16.f * sinf(u * 1.3f * dart) + 5.f * sinf(u * 3.1f), fy = by + 8.f * sinf(u * 0.9f + 1.f) + 2.f * sinf(u * 2.3f);
                const float vx = 16.f * 1.3f * dart * cosf(u * 1.3f * dart) + 15.f * cosf(u * 3.1f);
                const int dir = vx >= 0.f ? 1 : -1, x = (int)lroundf(fx) - camX, y = (int)lroundf(fy) - camY;
                const int pal = (int)((h >> 26) & 3u) == 0 ? 0 : (int)((h >> 26) & 3u) == 1 ? 1 : 2;
                static const int BODY[3][3] = {{214, 84, 72}, {86, 196, 156}, {92, 170, 226}};  // crimson, emerald, azure
                const int al = (int)(255 * dk);
                fillRect(x - 2, y + 8, 5, 1, RGBA(10, 22, 16, (int)(50 * dk)));  // its shadow on the water
                const int tail = dir > 0 ? x - 3 : x + 1;  // the body: four pixels long, the tail to the back, a pale head at the front
                fillRect(tail, y, 4, 1, RGBA(BODY[pal][0], BODY[pal][1], BODY[pal][2], al));
                fillRect(dir > 0 ? x + 1 : x - 1, y, 1, 1, RGBA(246, 250, 240, al));
                const bool up = ((int)(t * 24.f + ph * 9.f) & 1) != 0;  // the wings flicker between two positions, two pairs
                const int wy1 = up ? 3 : 2, wy2 = up ? 2 : 3;
                fillRect(x - dir, y - wy1, 1, 2, RGBA(214, 244, 255, (int)(170 * dk)));
                fillRect(x - dir, y + 1 + (wy1 - 2), 1, 2, RGBA(214, 244, 255, (int)(170 * dk)));
                fillRect(x - dir * 2, y - wy2, 1, 2, RGBA(214, 244, 255, (int)(120 * dk)));
                fillRect(x - dir * 2, y + 1 + (wy2 - 2), 1, 2, RGBA(214, 244, 255, (int)(120 * dk)));
            }
    }
    drawSwampWildlife(tx0, ty0, tx1, ty1);  // fish shadows and leaps, the heron, turtles on logs, the frog chorus (the ones that sort with props wait in swWild)
    const int FC = 44;
    for (int ccy = std::max(0, y0 / FC - 1); ccy <= y1 / FC; ccy++)
        for (int ccx = std::max(0, x0 / FC - 1); ccx <= x1 / FC; ccx++) {
            const uint32_t h = hash2(ccx, ccy, 8601u);
            if ((h & 15u) >= 3u) continue;
            const int px = ccx * FC + 10 + (int)((h >> 4) % 24u), py = ccy * FC + 10 + (int)((h >> 9) % 24u);
            if (px < x0 - 12 || px > x1 + 12 || py < y0 - 12 || py > y1 + 12 || !all4(px, py, 10, 7, 3)) continue;
            const float q = fmodf(t / 11.f + ((h >> 14) & 255u) / 255.f, 1.f);
            if (q < 0.28f) ring((float)px, (float)py, 2.f + q / 0.28f * 7.f, (int)((1.f - q / 0.28f) * 120 * lvl));
        }
}

// ---- sandstone mesas
// The face of a mesa: strata of warm rock (tan, ochre, rust, now and then a pale band) that run level across the tiles, wobbling a little with the x position, with
// vertical weathering streaks that fade down the face and a darker foot. With `cap` the top tile carries a rim of pale sand, its lower edge scalloped.
bool Game::mesaFace(int tx, int ty) const {
    return world.mapId == B_DESERT && world.tile[ty][tx] == T_CLIFF && ((ty >= 1 && world.plat[ty - 1][tx] == 1) || (ty >= 2 && world.plat[ty - 2][tx] == 1));
}

// smooth 1-D value noise, 0..1 (the stone's colour drifts along a mesa instead of changing at a tile edge)
static float mesaVn(float x, uint32_t s) {
    const int i = (int)floorf(x);
    const float f = x - (float)i, u = f * f * (3.f - 2.f * f);
    const float a = (float)(hash2(i, 0, s) & 1023u) / 1023.f, b = (float)(hash2(i + 1, 0, s) & 1023u) / 1023.f;
    return a + (b - a) * u;
}
// the colour a face tile's stone is pushed toward: mostly the plain ochre of the tables, but along a mesa it slides into rust red, pale buff and, rarely, a
// slate violet, so one mesa is not the colour of the next
static u32 mesaTint(u32 c, float p) {
    auto sm = [](float lo, float hi, float v) { const float t = std::max(0.f, std::min(1.f, (v - lo) / (hi - lo))); return t * t * (3.f - 2.f * t); };
    c = mixc(c, HEX(0x9c4a2e), 0.38f * (1.f - sm(0.18f, 0.34f, p)));
    c = mixc(c, HEX(0xe8cf9c), 0.34f * sm(0.62f, 0.76f, p));
    c = mixc(c, HEX(0x7c6478), 0.46f * sm(0.82f, 0.92f, p));
    return c;
}

static Img mesaFaceBase(int tx, int ty, bool cap) {
    Img im(TS, TS);
    static const u32 BAND[6] = {HEX(0xc98f56), HEX(0xb8733f), HEX(0xd8a468), HEX(0xa65f38), HEX(0xc07c48), HEX(0xe2b97c)};
    static const u32 DARK[6] = {HEX(0xa97040), HEX(0x985a30), HEX(0xb88650), HEX(0x874a2c), HEX(0xa2653a), HEX(0xc29a62)};
    const float pal = mesaVn((float)tx / 11.f + (float)(ty / 9) * 3.7f, 6411u);
    for (int y = 0; y < TS; y++)
        for (int x = 0; x < TS; x++) {
            const int X = tx * TS + x, Y = ty * TS + y;
            const int wob = (int)lroundf(1.3f * sinf(X * 0.31f + 1.1f) + 0.9f * sinf(X * 0.07f));  // a stratum is not quite level
            const uint32_t hb = hash2((Y + wob + 40) / 4, 3, 6301u);
            const int ci = (int)((hb >> 3) % 6u);
            const bool low = y >= 11;
            u32 c = (low ? DARK : BAND)[ci];
            if ((Y + wob + 40) % 4 == 0) c = DARK[ci];  // the seam between two strata
            const uint32_t sk = hash2(X >> 1, 7, 6303u);
            if ((sk & 7u) == 0u && hash2(X >> 1, Y >> 3, 6305u) % 3u != 0u) c = DARK[(ci + 3) % 6];  // a weathering streak (a column, a few px tall)
            else if ((hash2(X, Y, 6307u) & 31u) == 0) c = BAND[(ci + 2) % 6];                           // a fleck
            // a rill: rain runs down the same line every time, so a long thin groove with a lit lip on the side away from the shade
            const uint32_t rl = hash2(X >> 2, 11, 6413u);
            if (rl % 7u == 0u && hash2(tx, ty, 6414u) % 3u != 0u) {
                if ((X & 3) == 1) c = mixc(c, HEX(0x4a2418), 0.28f);
                else if ((X & 3) == 2 && (hash2(X, Y >> 2, 6415u) & 1u)) c = mixc(c, HEX(0xf0d8a4), 0.20f);
            }
            im.set(x, y, mesaTint(c, pal));
        }
    // a pocket (a niche the wind has hollowed out of a soft stratum): dark inside, deepest at the top, a pale lip along its floor
    const uint32_t ph = hash2(tx, ty, 6417u);
    if (ph % 6u == 0u) {
        const int cx = 3 + (int)((ph >> 5) % 10u), rx = 2 + (int)((ph >> 9) % 3u), ry = 2;
        const int cy = (cap ? 9 : 5) + (int)((ph >> 12) % 3u);
        for (int y = cy - ry - 1; y <= cy + ry + 1; y++)
            for (int x = cx - rx - 1; x <= cx + rx + 1; x++) {
                if (x < 0 || y < 0 || x >= TS || y >= TS) continue;
                const float e = ((float)(x - cx) * (float)(x - cx)) / (float)(rx * rx) + ((float)(y - cy) * (float)(y - cy)) / (float)(ry * ry);
                if (e <= 1.f) im.set(x, y, mixc(im.get(x, y), HEX(0x2e140e), y <= cy ? 0.72f : 0.55f));
                else if (y > cy && e <= 1.9f && y == cy + ry + 1) im.set(x, y, mixc(im.get(x, y), HEX(0xf0d8a4), 0.45f));  // the lit lip
            }
    }
    if (cap)
        for (int x = 0; x < TS; x++) {
            const float X = (float)(tx * TS + x);
            int d = 5 + (int)lroundf(1.6f * sinf(X * 0.83f + 0.7f) + 1.0f * sinf(X * 2.1f + 2.3f));
            d = std::max(3, std::min(8, d));
            for (int y = 0; y < d; y++) im.set(x, y, y < 2 ? HEX(0xf6e0a8) : HEX(0xe6c78c));
            im.set(x, d, HEX(0xbf9a5e));
            // the cap rock: a hard pale course under the sand that juts out past the softer stone below, with a notch here and there where a block has fallen,
            // then the shade it throws down the face
            const bool notch = hash2(tx * TS + x, 5, 6419u) % 6u == 0u;
            if (d + 1 < TS) im.set(x, d + 1, mixc(HEX(0xdcb27a), mesaTint(HEX(0xdcb27a), pal), 0.7f));
            if (d + 2 < TS) im.set(x, d + 2, notch ? mixc(im.get(x, d + 2), HEX(0x2e140e), 0.35f) : mesaTint(HEX(0xc9955c), pal));
            if (d + 3 < TS) im.set(x, d + 3, HEX(0x6e3b25));
            if (d + 4 < TS) im.set(x, d + 4, mixc(im.get(x, d + 4), HEX(0x2e140e), 0.34f));
            if (d + 5 < TS) im.set(x, d + 5, mixc(im.get(x, d + 5), HEX(0x2e140e), 0.16f));
        }
    return im;
}

bool Game::mesaRamp(int tx, int ty) const {
    return world.mapId == B_DESERT && world.plat[ty][tx] == 2 && world.tile[ty][tx] != T_CLIFF && ((ty >= 1 && world.plat[ty - 1][tx] == 1) || (ty >= 2 && world.plat[ty - 1][tx] == 2 && world.plat[ty - 2][tx] == 1));
}

// The surface of a mesa, in world pixels so it runs on over tile borders:
//  - the top: bare slickrock. Broad patches of rust varnish and pale bleached stone, the contour lines of the bedding (a thin dark line with a lit pixel under it,
//    broken here and there), a few joints cut across it, and sand blown into the hollows
//  - a ramp: not a gap with a floor but a washed slope. Dark under the rim it climbs to, a pale trodden strip down the middle, rills running down it, and talus
//    (chips of fallen rock, the same as the wall's apron) banked against both walls
//  - the foot of a ramp: a fan of that talus spread over the sand below it
SDL_Texture* Game::mesaSurfaceChunk(int cx, int cy) {
    if (desDetGen != world.genCount) {
        freeDesertDetail();
        desDetGen = world.genCount;
    }
    const int key = -1 - (cy * 4096 + cx);
    if (auto it = desDetTex.find(key); it != desDetTex.end()) return it->second;
    bool any = false;
    for (int dy = -4; dy <= 11 && !any; dy++)
        for (int dx = -4; dx <= 11 && !any; dx++) {
            const int tx = cx * 8 + dx, ty = cy * 8 + dy;
            if (tx < 0 || ty < 0 || tx >= MW || ty >= MH) continue;
            any = world.plat[ty][tx] == 1 || mesaRamp(tx, ty);
        }
    if (!any) return desDetTex[key] = nullptr;
    constexpr int P = 8 * TS;
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    auto mk = [&](u32 salt, float freq, int oct) {
        FastNoiseLite n;
        n.SetSeed((int)(world.seed * 2654435761u + salt));
        n.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
        if (oct > 1) { n.SetFractalType(FastNoiseLite::FractalType_FBm); n.SetFractalOctaves(oct); }
        n.SetFrequency(freq);
        return n;
    };
    FastNoiseLite nMot = mk(0x6a11u, 0.034f, 2), nBed = mk(0x6a23u, 0.016f, 2), nBedM = mk(0x6a35u, 0.05f, 1), nJoint = mk(0x6a47u, 0.012f, 2), nJointM = mk(0x6a59u, 0.04f, 1),
                  nSand = mk(0x6a6bu, 0.05f, 2), nChip = mk(0x6a7du, 0.33f, 1), nChip2 = mk(0x6a8fu, 0.21f, 1), nDepth = mk(0x6aa1u, 0.045f, 1);
    auto hsh = [](int a, int b2, int k) { u32 h = (u32)a * 374761393u + (u32)b2 * 668265263u + (u32)k * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); };
    // chips of fallen rock, 2 px cells: e = how far into the talus this pixel is (0..1+), one of four sandstone tones, lit top-left, shaded bottom-right
    auto chip = [&](int px, int py, float e, float packed) -> u32 {
        const u32 hc = hsh(px >> 1, py >> 1, 97);
        const float fill = clampf((e - 0.22f) * 1.7f, 0.f, 1.f);
        if ((float)(hc & 255u) / 255.f < fill) {
            static const int T4[4][3] = {{176, 112, 66}, {210, 156, 100}, {152, 98, 60}, {196, 138, 84}};
            const int* tc = T4[(hc >> 8) & 3u];
            int sh = (px & 1) == 0 && (py & 1) == 0 ? 24 : (px & 1) && (py & 1) ? -30 : 0;
            if (e > packed) sh -= 22;
            return RGBA(std::max(0, std::min(255, tc[0] + sh)), std::max(0, std::min(255, tc[1] + sh)), std::max(0, std::min(255, tc[2] + sh)), 240);
        }
        if ((hc >> 12 & 15u) == 0u && ((px ^ py) & 1) == 0) return RGBA(232, 208, 164, 220);
        return 0u;
    };
    Img im(P, P);
    for (int y = 0; y < P; y++)
        for (int x = 0; x < P; x++) {
            const int X = cx * P + x, Y = cy * P + y;
            const int tx = X / TS, ty = Y / TS;
            if (tx >= MW || ty >= MH) continue;
            const float fX = (float)X, fY = (float)Y;
            const int bay = bayer[Y & 3][X & 3];
            int sdl = 0, sdr = 0;
            u32 c = 0u;
            if (world.plat[ty][tx] == 1) {
                const float m = nMot.GetNoise(fX, fY);
                if (m > 0.22f) { const float a = clampf((m - 0.22f) / 0.3f, 0.f, 1.f); if (a * 16.f > (float)bay) c = RGBA(188, 104, 58, 58); }  // rust varnish
                else if (m < -0.28f) { const float a = clampf((-m - 0.28f) / 0.3f, 0.f, 1.f); if (a * 16.f > (float)bay) c = RGBA(244, 218, 168, 56); }  // bleached
                // the bedding: contour lines of a slow field
                const float bv = nBed.GetNoise(fX * 1.f, fY * 1.7f) * 6.f;
                const float bf = bv - floorf(bv);
                if (nBedM.GetNoise(fX, fY) > -0.15f) {
                    if (bf < 0.07f) c = RGBA(158, 94, 52, 92);
                    else if (bf < 0.14f && ((X + Y) & 1) == 0) c = RGBA(255, 232, 184, 54);  // the lit lip under it
                }
                // a joint cut across the rock, dark with a pale edge
                const float j = nJoint.GetNoise(fX, fY);
                if (nJointM.GetNoise(fX + 40.f, fY - 17.f) > -0.1f) {
                    if (fabsf(j) < 0.016f) c = RGBA(110, 64, 38, 168);
                    else if (fabsf(j) < 0.030f && j > 0.f && (hsh(X, Y, 5) & 3u) == 0u) c = RGBA(250, 226, 176, 110);
                }
                // sand blown into a hollow, ragged-edged
                const float sd = nSand.GetNoise(fX + 200.f, fY + 90.f);
                if (sd > 0.40f && c == 0u && (float)(hsh(X >> 1, Y >> 1, 9) & 255u) / 255.f < clampf((sd - 0.40f) * 4.f, 0.f, 0.8f)) c = RGBA(238, 208, 152, 150);
            } else if (mesaRamp(tx, ty)) {
                const int r = world.plat[ty - 1][tx] == 1 ? 0 : 1;
                const float u = ((float)(r * TS) + (float)(Y % TS)) / (2.f * TS);  // 0 at the rim .. 1 at the foot
                const int wallL = (world.tile[ty][tx - 1] == T_CLIFF ? tx : tx - 1) * TS;
                const float cxm = wallL + (float)TS, side = std::min(fX - (float)wallL, (float)(wallL + 2 * TS) - fX);  // distance to the nearer wall
                const float shade = (1.f - u) * (1.f - u) * 0.9f;                                                       // darker under the rim
                if (shade * 70.f > (float)bay * 4.f) c = RGBA(120, 70, 40, 54);
                const float dx = fabsf(fX - cxm);
                if (dx < 9.f + 3.f * nChip2.GetNoise(fX, fY * 0.5f) && (float)(hsh(X >> 1, Y >> 1, 13) & 255u) / 255.f < 0.55f + 0.3f * u) c = RGBA(244, 222, 172, 70);  // the pale trodden strip
                if ((hsh(X >> 1, 3, 17) & 7u) == 0u && (hsh(X >> 1, Y >> 3, 19) & 3u) != 0u) c = ((X & 1) ? RGBA(255, 238, 190, 70) : RGBA(130, 80, 46, 90));  // a rill
                const float depth = 6.f + 9.f * (0.5f + 0.5f * nDepth.GetNoise(fX, fY));
                const float e = 1.f - side / depth + 0.30f * nChip.GetNoise(fX * 2.1f, fY * 2.1f) + 0.14f * nChip2.GetNoise(fX, fY);
                if (e > 0.30f) if (const u32 cc = chip((int)fX, (int)fY, e, 0.78f)) c = cc;
            } else if (world.plat[ty][tx] == 0 && world.tile[ty][tx] != T_CLIFF && world.slotFloor(tx, ty, &sdl, &sdr)) {
                // a canyon floor (a slot cut through a mesa, or a narrow gap): in the shade of both walls, darkest against them, with fallen chips at their feet.
                // (The dry bed itself is the baked riverbed under this.)
                const float wallL = (float)((tx - sdl + 1) * TS), wallR = (float)((tx + sdr) * TS);
                const float dL = fX - wallL, dR = wallR - fX, dist = std::min(dL, dR);
                // the sun is in the north-west: the west wall throws its shade a long way across the floor, the east wall only a little
                const float k = std::max(clampf(1.f - dL / 24.f, 0.f, 1.f), clampf(1.f - dR / 9.f, 0.f, 1.f));
                if (bay < 9) c = RGBA(110, 64, 38, 58);
                if (k * k * 17.f > (float)bay) c = RGBA(62, 32, 22, 150);
                if (dist < 1.5f) c = RGBA(46, 24, 16, 200);  // the dark crease where wall meets floor
                const float e = 1.f - dist / 10.f + 0.30f * nChip.GetNoise(fX * 2.1f + 9.f, fY * 2.1f) + 0.14f * nChip2.GetNoise(fX, fY + 29.f);
                if (e > 0.34f) if (const u32 cc = chip((int)fX, (int)fY, e, 0.80f)) c = cc;
            } else if (world.plat[ty][tx] == 0 && world.tile[ty][tx] != T_CLIFF) {
                // the fan below a ramp: nearest bottom-row ramp tile of the (up to) two tile rows above, one tile to either side
                float dmin = 1e9f;
                for (int k = 1; k <= 2; k++)
                    for (int dx = -1; dx <= 1; dx++) {
                        const int rx = tx + dx, ry = ty - k;
                        if (rx < 0 || ry < 0 || rx >= MW || !mesaRamp(rx, ry) || mesaRamp(rx, ry + 1)) continue;
                        const float ddx = std::max(0.f, fabsf(fX - (rx + 0.5f) * TS) - TS * 0.5f), ddy = std::max(0.f, fY - (float)((ry + 1) * TS));
                        dmin = std::min(dmin, hypotf(ddx, ddy));
                    }
                if (dmin < 30.f) {
                    const float depth = 10.f + 14.f * (0.5f + 0.5f * nDepth.GetNoise(fX + 31.f, fY + 7.f));
                    const float e = 1.f - dmin / depth + 0.30f * nChip.GetNoise(fX * 2.1f + 3.f, fY * 2.1f) + 0.14f * nChip2.GetNoise(fX, fY + 13.f);
                    if (e > 0.34f) c = chip((int)fX, (int)fY, e, 0.80f);
                }
            }
            if (c) im.set(x, y, c);
        }
    SDL_Texture* t = toTex(ren, im);
    desDetTex[key] = t;
    return t;
}

const Spr* Game::mesaFaceSpr(int tx, int ty, bool cap, int cfg) {
    if (mesaFaceGen != world.genCount) {
        for (auto& kv : mesaFaceCache)
            if (kv.second.t) SDL_DestroyTexture(kv.second.t);
        mesaFaceCache.clear();
        mesaFaceGen = world.genCount;
    }
    const uint64_t key = (uint64_t)(ty * MW + tx) | (uint64_t)(cfg & 255) << 24 | (uint64_t)(cap ? 1 : 0) << 32;
    if (auto it = mesaFaceCache.find(key); it != mesaFaceCache.end()) return &it->second;
    const Img base = mesaFaceBase(tx, ty, cap);
    const int prof = (int)(hash2(tx, ty, 6203u) & 3u);
    return &mesaFaceCache.emplace(key, makeSpr(ren, bakeCliff(base, cfg, prof, CLIFF_SAND, 6), 0, 0)).first->second;
}

// ---------------------------------------------------------------- the desert from tile pieces
// (art/desert_tiles.hpp): every piece is made once for a layout and kept; the textures go with the baked detail (freeDesertDetail)
// a piece from the cache (made on first use); every use stamps it, and renderWorld throws away the ones not used for a while
template <class F> static const Spr* dtGet(Game& g, uint64_t key, F make) {
    auto it = s_dtCache.find(key);
    if (it == s_dtCache.end()) {
        DtPiece p;
        p.spr = makeSpr(g.ren, make(), 0, 0);
        it = s_dtCache.emplace(key, p).first;
    }
    it->second.used = s_dtFrame;
    return &it->second.spr;
}

// the top of a mesa, from tile pieces: patches of rust varnish and pale bleached stone (the noise read at the tile corners, interpolated, dithered), the contour lines of the bedding,
// a few joints, and sand blown into the hollows
static void drawMesaTop(Game& g, int tx, int ty, int sx, int sy) {
    using namespace deserttile;
    const World& w = g.world;
    auto nz = [&](int cx, int cy, uint32_t salt, float f) { return (dnoise((float)cx * f, (float)cy * f, (uint32_t)w.seed ^ salt) * 2.f - 1.f) * 1.25f; };  // (value noise is flatter than the old simplex: stretched)
    int rust[4], pale[4], sand[4];
    bool aR = false, aP = false, aS = false;
    for (int c = 0; c < 4; c++) {
        const int cx = tx + (c & 1), cy = ty + (c >> 1);
        const float m = nz(cx, cy, 0x6a11u, 0.55f), sd = nz(cx + 7, cy + 3, 0x6a6bu, 0.5f);
        rust[c] = m > 0.22f ? (int)(clampf((m - 0.22f) / 0.3f, 0.f, 1.f) * 16.f + 0.5f) : 0;
        pale[c] = m < -0.28f ? (int)(clampf((-m - 0.28f) / 0.3f, 0.f, 1.f) * 16.f + 0.5f) : 0;
        sand[c] = sd > 0.40f ? (int)(clampf((sd - 0.40f) * 4.f, 0.f, 0.8f) * 16.f + 0.5f) : 0;
        aR = aR || rust[c] > 0, aP = aP || pale[c] > 0, aS = aS || sand[c] > 0;
    }
    auto patch = [&](uint64_t tag, const int (&lv)[4], u32 col) {
        uint64_t key = 1469598103934665603ull;
        for (int c = 0; c < 4; c++) key = (key ^ (uint64_t)lv[c]) * 1099511628211ull;
        g.sprS(*dtGet(g, 8ull << 60 | tag << 56 | (key & 0x00FFFFFFFFFFFFFFull), [&] { return patchPiece(lv, col); }), sx, sy);
    };
    if (aR) patch(1, rust, RGBA(188, 104, 58, 58));
    if (aP) patch(2, pale, RGBA(244, 218, 168, 56));
    if ((int)(hash2(tx >> 1, ty >> 1, 0x6b7u) % 100u) < 62) {  // the bedding lies in broad stretches, not in every tile
        const int ox = tx % 7, oy = ty % 3;
        g.sprS(*dtGet(g, 6ull << 60 | (uint64_t)ox << 8 | (uint64_t)oy, [&] { return beddingPiece(ox, oy); }), sx, sy);
    }
    if ((int)(hash2(tx, ty, 0x4a9u) % 100u) < 9) {
        const int v = (int)((hash2(tx, ty, 0x4aau)) & 7u);
        g.sprS(*dtGet(g, 7ull << 60 | (uint64_t)v, [&] { return jointPiece(v); }), sx, sy);
    }
    if (aS) patch(3, sand, RGBA(238, 208, 152, 150));
}

// a mesa's ramp, the fan of talus at its foot, and the floor of a slot canyon, from tile pieces (the caller has checked that the tile is near one)
static void drawMesaSurface(Game& g, int tx, int ty, int sx, int sy) {
    using namespace deserttile;
    const World& w = g.world;
    const int v = (int)(hash2(tx, ty, 6411u) & 3u);
    if (g.mesaRamp(tx, ty)) {
        const int half = w.tile[ty][tx - 1] == T_CLIFF ? 0 : 1, row = w.plat[ty - 1][tx] == 1 ? 0 : 1;
        g.sprS(*dtGet(g, 9ull << 60 | (uint64_t)half << 8 | (uint64_t)row << 4 | (uint64_t)v, [&] { return rampPiece(half, row, v); }), sx, sy);
        return;
    }
    if (w.plat[ty][tx] != 0 || w.tile[ty][tx] == T_CLIFF) return;
    int sdl = 0, sdr = 0;
    if (w.slotFloor(tx, ty, &sdl, &sdr)) {
        {   // the floor is dried mud: the cracked plates show through the shade of the walls
            static const int FULL[4] = {8, 8, 8, 8};
            const int ox = tx % 7, oy = ty % 7;
            g.sprS(*dtGet(g, 3ull << 60 | (uint64_t)ox << 24 | (uint64_t)oy << 20 | 0x8888u, [&] { return deserttile::crackPiece(ox, oy, FULL); }), sx, sy);
        }
        g.sprS(*dtGet(g, 11ull << 60 | (uint64_t)std::min(sdl, 15) << 12 | (uint64_t)std::min(sdr, 15) << 8 | (uint64_t)v, [&] { return canyonPiece(sdl, sdr, v); }), sx, sy);
        return;
    }
    int mask = 0;
    for (int k = 1; k <= 2; k++)
        for (int dx = -1; dx <= 1; dx++) {
            const int rx = tx + dx, ry = ty - k;
            if (rx < 0 || ry < 0 || rx >= MW || !g.mesaRamp(rx, ry) || g.mesaRamp(rx, ry + 1)) continue;
            mask |= 1 << ((k - 1) * 3 + (dx + 1));
        }
    if (mask) g.sprS(*dtGet(g, 10ull << 60 | (uint64_t)mask << 8 | (uint64_t)v, [&] { return fanPiece(mask, v); }), sx, sy);
}

static void drawDesertTile(Game& g, int tx, int ty, int sx, int sy) {
    using namespace deserttile;
    const World& w = g.world;
    if (w.wadi[ty][tx] >= 128) return;  // a riverbed is a clay tile of its own
    auto piece = [&](uint64_t key, auto make) -> const Spr* { return dtGet(g, key, make); };
    const int tone = w.duneTone[ty][tx];
    {   // ground colour: bleached on the hardpan pans, rust in the badlands, gold on the dune seas, ochre between (the old drift, from the zone weights and two slow noise fields).
        // The field is read at the tile CORNERS (the four tiles that meet there share the value), and the piece interpolates the corners, so the patches fade across tile borders
        const float tk = clampf(w.tune.desertTint, 0.f, 1.f);
        auto zoneAt = [&](int cx, int cy, float& wf, float& wr) {  // the zone weights at a corner: the mean of the four tiles that meet there
            wf = wr = 0.f;
            int cnt = 0;
            for (int dy = -1; dy <= 0; dy++)
                for (int dx = -1; dx <= 0; dx++) {
                    const int X = cx + dx, Y = cy + dy;
                    if (X < 0 || Y < 0 || X >= MW || Y >= MH) continue;
                    wf += w.desFlat[Y][X], wr += w.desRock[Y][X], cnt++;
                }
            if (cnt) wf /= cnt * 255.f, wr /= cnt * 255.f;
        };
        int lv[4][4];
        int st[4];
        bool anyTint = false, anyCrack = false;
        for (int c = 0; c < 4; c++) {
            const int cx = tx + (c & 1), cy = ty + (c >> 1);
            float wf, wr;
            zoneAt(cx, cy, wf, wr);
            const float wd = std::max(0.f, 1.f - wf - wr);
            const float n = (dnoise((float)cx / 11.f, (float)cy / 11.f, (uint32_t)w.seed ^ 0x51u) * 2.f - 1.f) * 1.3f, m = dnoise((float)cx / 6.5f + 17.f, (float)cy / 6.5f + 9.f, (uint32_t)w.seed ^ 0xa7u) * 2.f - 1.f;
            const float amt[4] = {
                clampf(wr * (0.50f + 0.80f * (-n)) + 0.18f * std::max(0.f, -n) + 0.10f * std::max(0.f, m) * wr, 0.f, 1.f),            // rust
                clampf(wf * (0.15f + 1.10f * std::max(0.f, n)) + 0.10f * std::max(0.f, m) * wf, 0.f, 1.f),                               // bleached
                clampf(wd * (0.10f + 1.00f * std::max(0.f, n)) + 0.06f * std::max(0.f, -m) * wd, 0.f, 1.f),                              // gold
                clampf((1.f - wr) * 0.9f * std::max(0.f, -n - 0.12f) + 0.20f * std::max(0.f, m - 0.2f), 0.f, 1.f)};                      // ochre
            for (int k = 0; k < 4; k++) {
                lv[k][c] = std::min(8, (int)(amt[k] * tk * 8.f + 0.5f));
                anyTint = anyTint || lv[k][c] > 0;
            }
            st[c] = (int)(clampf((wf * 255.f - 110.f) / 145.f, 0.f, 1.f) * 8.f + 0.5f);  // how much of a hardpan flat the corner is: the cracks thin out towards its edge
            anyCrack = anyCrack || st[c] > 0;
        }
        if (anyTint) {
            uint64_t key = 1469598103934665603ull;
            for (int k = 0; k < 4; k++) for (int c = 0; c < 4; c++) key = (key ^ (uint64_t)lv[k][c]) * 1099511628211ull;
            g.sprS(*piece(2ull << 60 | (key & 0x0FFFFFFFFFFFFFFFull), [&] { return tintPiece(lv); }), sx, sy);
        }
        if (anyCrack) {  // the cracks of a hardpan flat, and the rare pebble that goes with them
            const int ox = tx % 7, oy = ty % 7;
            g.sprS(*piece(3ull << 60 | (uint64_t)ox << 24 | (uint64_t)oy << 20 | (uint64_t)st[0] << 12 | (uint64_t)st[1] << 8 | (uint64_t)st[2] << 4 | (uint64_t)st[3], [&] { return crackPiece(ox, oy, st); }), sx, sy);
        }
    }
    int8_t smp[6][6];  // the tile's dune samples and a ring of one round them (4 x 4 to a tile, World::duneHi)
    bool any = false;
    for (int j = 0; j < 6; j++)
        for (int i = 0; i < 6; i++) {
            const int X = tx * World::DUNE_SUB + i - 1, Y = ty * World::DUNE_SUB + j - 1;
            int8_t v = 0;
            if (!w.duneHi.empty() && X >= 0 && Y >= 0 && X < MW * World::DUNE_SUB && Y < MH * World::DUNE_SUB) v = w.duneHi[(size_t)Y * MW * World::DUNE_SUB + X];
            else if (w.duneHi.empty()) v = (int8_t)tone;
            smp[j][i] = v;
            any = any || v != 0;
        }
    if (any) {  // lee shade, lit slope and crest, kept by what is in them
        uint32_t key = 2166136261u;
        for (int j = 0; j < 6; j++)
            for (int i = 0; i < 6; i++) key = (key ^ (uint32_t)(int)(smp[j][i] / 5 + 64)) * 16777619u;
        g.sprS(*piece(1ull << 60 | key, [&] { return dunePiece(smp); }), sx, sy);
    }
    {   // a sand drift trails west of anything that stands in the wind (a rock, a cactus, a ruin): the tile beside it takes the thick end, the next one the tail
        auto stands = [&](int x, int y) { return x >= 0 && x < MW && w.solid[y][x] && w.plat[y][x] != 1 && w.tile[y][x] != T_CLIFF; };
        if (!stands(tx, ty)) {
            if (stands(tx + 1, ty) && (int)(hash2(tx + 1, ty, 0xd71fu) % 100u) < 60) {
                const int v = (int)(hash2(tx + 1, ty, 0xd720u) & 1u);
                g.sprS(*piece(5ull << 60 | (uint64_t)v, [&] { return driftPiece(0, v); }), sx, sy);
            } else if (!stands(tx + 1, ty) && stands(tx + 2, ty) && (int)(hash2(tx + 2, ty, 0xd71fu) % 100u) < 60) {
                const int v = (int)(hash2(tx + 2, ty, 0xd720u) & 1u);
                g.sprS(*piece(5ull << 60 | 1ull << 8 | (uint64_t)v, [&] { return driftPiece(1, v); }), sx, sy);
            }
        }
    }
    if (tone > -40 && tone < 80) {  // wind ripples: most on the slopes of a dune sea, fewest on the hardpan flats
        const int flat = w.desFlat[ty][tx];
        const int chance = (int)((tone > 0 ? 34 : 22) * (1.f - 0.8f * flat / 255.f));
        const uint32_t h = hash2(tx, ty, 9137u);
        if ((int)(h % 100u) < chance) {
            const int v = (int)((h >> 8) % 6u), aq = (int)(w.duneAng * 100.f);
            g.sprS(*piece(4ull << 60 | (uint64_t)v | (uint64_t)(aq & 0xFFFF) << 8, [&] { return ripples(v, w.duneAng); }), sx, sy);
        }
    }
}

const Spr* Game::mountainFaceSpr(int tx, int ty, bool cap, int cfg) {
    if (mtnFaceGen != world.genCount) {
        for (auto& kv : mtnFaceCache)
            if (kv.second.t) SDL_DestroyTexture(kv.second.t);
        mtnFaceCache.clear();
        mtnFaceGen = world.genCount;
    }
    const uint64_t key = (uint64_t)(ty * MW + tx) | (uint64_t)(cfg & 255) << 24 | (uint64_t)(cap ? 1 : 0) << 32;
    if (auto it = mtnFaceCache.find(key); it != mtnFaceCache.end()) return &it->second;
    bool snowy = false;  // snow lies within three tiles: the wall carries snow (decided here, once per tile and generation)
    for (int dy = -3; dy <= 3 && !snowy; dy++)
        for (int dx = -3; dx <= 3 && !snowy; dx++) snowy = world.tileIs(tx + dx, ty + dy, T_SNOW) || world.tileIs(tx + dx, ty + dy, T_SNOWP);
    int depth = 0;  // tiles of rock between this one and open ground, up to 3 (a look at the 7x7 around it)
    for (int rad = 1; rad <= 3 && depth == rad - 1; rad++) {
        bool open = false;
        for (int dy = -rad; dy <= rad && !open; dy++)
            for (int dx = -rad; dx <= rad && !open; dx++)
                if (std::max(abs(dx), abs(dy)) == rad && tx + dx >= 0 && ty + dy >= 0 && tx + dx < MW && ty + dy < MH && !world.tileIs(tx + dx, ty + dy, T_CLIFF)) open = true;  // (the map's edge counts as rock)
        if (!open) depth = rad;
    }
    const Img base = mountainFaceBase(tx, ty, world.seed, cap, snowy, depth);
    const int prof = (int)(hash2(tx, ty, 6203u) & 3u);
    return &mtnFaceCache.emplace(key, makeSpr(ren, bakeCliff(base, cfg, prof, snowy ? CLIFF_ROCK_SNOW : CLIFF_ROCK, 6), 0, 0)).first->second;
}

void Game::renderWorld(bool) {
    if (world.mapId == B_SNOW && snowDetSeed != world.seed) { freeSnowDetail(); snowDetSeed = world.seed; }  // another world: the baked drifts and faces are no use
    const float snowDl = daylight();
    s_dunesAreSand = world.mapId == B_DESERT && (world.genOff & GEN_V2_DESERT) != 0;
    s_desertStone = world.mapId == B_DESERT;
    const bool desTiles = world.mapId == B_DESERT && interior < 0 && delve < 0 && (world.genOff & GEN_V2_DESERT) && world.tune.desertTiles > 0.5f;  // the dunes from tile pieces
    s_desertBeds = desTiles;
    if (desTiles) {  // the pieces of the desert's tiles: the ones unused for 180 frames go, once there are many (every 120 frames)
        ++s_dtFrame;
        if (s_dtFrame % 120 == 0 && s_dtCache.size() > 3000)
            for (auto it = s_dtCache.begin(); it != s_dtCache.end();) {
                if (it->second.used + 180 < s_dtFrame) {
                    if (it->second.spr.t) SDL_DestroyTexture(it->second.spr.t);
                    it = s_dtCache.erase(it);
                } else ++it;
            }
    }
    const bool desDet = world.mapId == B_DESERT && interior < 0 && delve < 0 && (world.genOff & GEN_V2_DESERT) && world.tune.desertDetail > 0.01f && !desTiles;
    const float desDl = snowDl;
    s_desertEdges = desDet && world.tune.desertDetail > 0.9f;
    const bool snowDet = world.mapId == B_SNOW && interior < 0 && delve < 0 && (world.genOff & GEN_V2_SNOW) && world.tune.snowDetail > 0.01f;
    const bool snowTone = snowDet && world.tune.snowDetail > 0.9f;
    s_snowEdges = snowTone;
    int tx0 = std::max(0, camX / TS), ty0 = std::max(0, camY / TS);
    int tx1 = std::min(MW - 1, (camX + LW) / TS), ty1 = std::min(MH - 1, (camY + LH) / TS);
    if (desDet) {  // the desert's baked ground detail: a cold cache (a new map, seed or setting) is baked at once, as the map opens; after that, two chunks a frame, the ones in
                   // view first and then a ring round the view, so a walk finds the next chunks already done and no frame stalls on a bake
        const int cx0 = tx0 >> 3, cx1 = tx1 >> 3, cy0 = ty0 >> 3, cy1 = ty1 >> 3;
        desBudget = (desDetTex.empty() || desDetGen != world.genCount) ? 1000 : 2;
        if (desBudget < 1000) {  // a jump (fast travel, a respawn, a teleport) leaves a whole view of chunks undone, which a walk never does: bake those at once, as when a map opens,
                                 // or the new ground shows for a few frames as plain tiles with no ripples or edges before the detail arrives (a walk is two chunks a frame ahead of itself)
            int missing = 0;
            for (int cy = cy0; cy <= std::min((MH - 1) >> 3, cy1); cy++)
                for (int cx = cx0; cx <= std::min((MW - 1) >> 3, cx1); cx++)
                    if (desDetTex.find(cy * 4096 + cx) == desDetTex.end()) missing++;
            if (missing > 2) desBudget = missing + 2;
        }
        for (int ring = 0; ring <= 1 && desBudget > 0; ring++)
            for (int cy = std::max(0, cy0 - ring); cy <= std::min((MH - 1) >> 3, cy1 + ring) && desBudget > 0; cy++)
                for (int cx = std::max(0, cx0 - ring); cx <= std::min((MW - 1) >> 3, cx1 + ring) && desBudget > 0; cx++)
                    if (ring == 0 || cx < cx0 || cx > cx1 || cy < cy0 || cy > cy1) desertDetailChunk(cx, cy);
    }
    // how many baked chunks a layer may bake this frame: all of a cold cache at once; otherwise two, but never fewer than the view still lacks (up to 12), so a teleport, a
    // map-click in the dev panel or a respawn shows baked ground at once instead of a few frames of plain square tiles while two chunks a frame catch up
    auto swBudget = [&](const std::unordered_map<int, SDL_Texture*>& m) {
        if (m.empty() || swEdGen != swKey(world)) return 1000;
        int missing = 0;
        for (int cy = tx0 >= 0 ? ty0 >> 3 : 0; cy <= std::min((MH - 1) >> 3, ty1 >> 3); cy++)
            for (int cx = tx0 >> 3; cx <= std::min((MW - 1) >> 3, tx1 >> 3); cx++) missing += m.find(cy * 4096 + cx) == m.end();
        return std::max(2, std::min(12, missing));
    };
    const bool swEdge = world.mapId == B_SWAMP && interior < 0 && delve < 0 && world.tune.swampEdge > 0.01f;
    const bool swTrailOn = world.mapId == B_SWAMP && interior < 0 && delve < 0 && world.tune.swampTrail > 0.5f;
    s_swTrail = swTrailOn;
    s_swMoss = swEdge;
    if (swTrailOn) {
        swTrBudget = swBudget(swTrTex);
        const int cx0 = tx0 >> 3, cx1 = tx1 >> 3, cy0 = ty0 >> 3, cy1 = ty1 >> 3;
        for (int ring = 0; ring <= 1 && swTrBudget > 0; ring++)
            for (int cy = std::max(0, cy0 - ring); cy <= std::min((MH - 1) >> 3, cy1 + ring) && swTrBudget > 0; cy++)
                for (int cx = std::max(0, cx0 - ring); cx <= std::min((MW - 1) >> 3, cx1 + ring) && swTrBudget > 0; cx++)
                    if (ring == 0 || cx < cx0 || cx > cx1 || cy < cy0 || cy > cy1) swampTrailChunk(cx, cy);
    }
    if (swEdge) {  // the swamp's baked shores: a cold cache is baked at once, after that two chunks a frame (the view first, then a ring round it)
        swEdBudget = swBudget(swEdTex);
        const int cx0 = tx0 >> 3, cx1 = tx1 >> 3, cy0 = ty0 >> 3, cy1 = ty1 >> 3;
        for (int ring = 0; ring <= 1 && swEdBudget > 0; ring++)
            for (int cy = std::max(0, cy0 - ring); cy <= std::min((MH - 1) >> 3, cy1 + ring) && swEdBudget > 0; cy++)
                for (int cx = std::max(0, cx0 - ring); cx <= std::min((MW - 1) >> 3, cx1 + ring) && swEdBudget > 0; cx++)
                    if (ring == 0 || cx < cx0 || cx > cx1 || cy < cy0 || cy > cy1) swampEdgeChunk(cx, cy);
    }
    const bool swDet = world.mapId == B_SWAMP && interior < 0 && delve < 0;
    const bool swDetOn = swDet && world.tune.swampDetail > 0.01f;
    if (swDetOn) {
        swDetBudget = swBudget(swDetTex);
        const int cx0 = tx0 >> 3, cx1 = tx1 >> 3, cy0 = ty0 >> 3, cy1 = ty1 >> 3;
        for (int ring = 0; ring <= 1 && swDetBudget > 0; ring++)
            for (int cy = std::max(0, cy0 - ring); cy <= std::min((MH - 1) >> 3, cy1 + ring) && swDetBudget > 0; cy++)
                for (int cx = std::max(0, cx0 - ring); cx <= std::min((MW - 1) >> 3, cx1 + ring) && swDetBudget > 0; cx++)
                    if (ring == 0 || cx < cx0 || cx > cx1 || cy < cy0 || cy > cy1) swampDetailChunk(cx, cy);
    }
    const bool swWaterOn = swDet && world.tune.swampWater > 0.01f;
    if (swWaterOn) {
        swWatBudget = swBudget(swWatTex);
        const int cx0 = tx0 >> 3, cx1 = tx1 >> 3, cy0 = ty0 >> 3, cy1 = ty1 >> 3;
        for (int ring = 0; ring <= 1 && swWatBudget > 0; ring++)
            for (int cy = std::max(0, cy0 - ring); cy <= std::min((MH - 1) >> 3, cy1 + ring) && swWatBudget > 0; cy++)
                for (int cx = std::max(0, cx0 - ring); cx <= std::min((MW - 1) >> 3, cx1 + ring) && swWatBudget > 0; cx++)
                    if (ring == 0 || cx < cx0 || cx > cx1 || cy < cy0 || cy > cy1) swampWaterChunk(cx, cy);
        swampFlowInit();
    }
    int wf = (int)(timeAcc * 2.4f);
    // wet = water of any depth (a lake of any depth or a brook); off the map counts as water
    auto wetT = [&](int x, int y) { return x < 0 || y < 0 || x >= MW || y >= MH || tileLake(world.tile[y][x]) || world.tile[y][x] == T_SHALLOW; };
    // water: WaterArt (sprites_forest.hpp) bakes every tile from the depth of its neighbourhood: the author's ripples in four depths of light blue,
    // foam and a ragged waterline where it meets land. Depth follows the game's own: a brook / shallows are light, T_LAKE_MID is the author's
    // normal blue, T_WATER (deep) is the deepest; the water in between blends smoothly.
    const int waterFrame = (int)(timeAcc * 1.5f) & (WATER_FRAMES - 1);
    auto depthAt = [&](int x, int y) -> float {
        if (x < 0 || y < 0 || x >= MW || y >= MH) return 3.4f;
        switch (world.tile[y][x]) {
            case T_SHALLOW: return 0.5f;
            case T_LAKE_SHALLOW: return 0.7f;
            case T_LAKE_MID: return 1.75f;
            case T_WATER: return 3.4f;
            default: return 0.f;  // dry land
        }
    };
    static const int NDX[8] = {0, 1, 1, 1, 0, -1, -1, -1}, NDY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};  // N, NE, E, SE, S, SW, W, NW
    auto waterTile = [&](int tx, int ty, int sx, int sy) {
        float dep[3][3];
        for (int j = 0; j < 3; j++)
            for (int i = 0; i < 3; i++) dep[j][i] = depthAt(tx + i - 1, ty + j - 1);
        int land = 0;  // neighbours that are dry land
        for (int k = 0; k < 8; k++)
            if (!wetT(tx + NDX[k], ty + NDY[k])) land |= 1 << k;
        if (land) sprS(A.bankWet[hash2(tx - COX, ty - COY, 5) % 3], sx, sy);  // the wet bank is the bed the shallows show through
        sprS(*A.water.get(ren, tx, ty, waterFrame, dep, land, world.tile[ty][tx] == T_SHALLOW), sx, sy);
    };
    // the bank round the water: dry ground touching water gets wet earth fading out into it (WaterArt::bakeBank)
    auto bankOverlay = [&](int tx, int ty, int sx, int sy) {
        const uint8_t tt = world.tile[ty][tx];
        if (tt != T_GRASS && tt != T_DARK && tt != T_LEAF && tt != T_NEEDLES && tt != T_MOSS && tt != T_ROOTS && tt != T_DIRT && tt != T_SAND && tt != T_MUD) return;
        int wb = 0;
        for (int k = 0; k < 8; k++) {
            const int x = tx + NDX[k], y = ty + NDY[k];
            if (x >= 0 && y >= 0 && x < MW && y < MH && (tileLake(world.tile[y][x]) || world.tile[y][x] == T_SHALLOW)) wb |= 1 << k;
        }
        if (wb) sprS(*A.water.getBank(ren, tx, ty, wb), sx, sy);
    };
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            int sx = tx * TS - camX, sy = ty * TS - camY;
            uint32_t h = hash2(tx - COX, ty - COY, 5);  // home-relative, so the original area keeps its exact tile variants
            switch (world.tile[ty][tx]) {
                case T_GRASS: case T_DARK: {  // flat pack-style grass: light and medium meadows, dark grass; soil patches show through in some areas
                    const int shade = world.tile[ty][tx] == T_DARK ? 2 : (hash2(tx / 7, ty / 7, 31) & 1);
                    {
                        const Spr& gs = A.grassT[shade][(h >> 3) % GRASS_VARIANTS];
                        Uint8 gr, gg, gb;
                        const bool gt = gs.t && swGrassMod(world, gr, gg, gb);
                        if (gt) SDL_SetTextureColorMod(gs.t, gr, gg, gb);
                        sprS(gs, sx, sy);
                        if (gt) SDL_SetTextureColorMod(gs.t, 255, 255, 255);
                    }
                    if (soilPatchAt(world, tx, ty)) sprS(A.soilPatch[(h >> 7) % SOIL_PATCHES], sx + (int)((h >> 11) % 3) - 1, sy + (int)((h >> 13) % 3) - 1);
                    break;
                }
                case T_LEAF: sprS(A.leaf[h % 3], sx, sy); break;
                case T_NEEDLES: sprS(A.needles[h % 3], sx, sy); break;
                case T_MOSS: sprS(A.moss[h % 3], sx, sy); break;
                case T_ROOTS: sprS(A.needles[h % 3], sx, sy); break;
                case T_BANK: sprS((wetT(tx, ty - 1) || wetT(tx, ty + 1) || wetT(tx - 1, ty) || wetT(tx + 1, ty) ? A.bankWet : A.bank)[h % 3], sx, sy); break;  // wet earth right at the waterline
                case T_SHALLOW:
                    waterTile(tx, ty, sx, sy);
                    if (world.plat[ty][tx] == 1 && world.mapId == B_DESERT) fillRect(sx, sy, TS, TS, RGBA(150, 112, 70, 70));  // a rain pool: silty, rust-brown water, not a clear spring
                    break;
                case T_DIRT: {  // patches of light, medium and dark soil; a few tiles are rocky
                    const int tone = (int)((hash2(tx / 6, ty / 6, 11) + ((h % 7) == 0 ? 1u : 0u)) % 3);
                    sprS((h % 9) == 0 ? A.dirtRock[tone][(h >> 4) & 1] : A.dirtTone[tone][(h >> 3) & 3], sx, sy);
                    break;
                }
                case T_SAND: case T_DUNE: {
                    if (desTiles && world.wadi[ty][tx] >= 128) sprS(A.B.dstone[h % 3], sx, sy);  // a dry riverbed: cracked clay (and its edges blend like the hardpan's)
                    else if (world.tile[ty][tx] == T_SAND) sprS(A.B.sand[h % 4], sx, sy);
                    else sprS(s_dunesAreSand ? A.B.sand[h % 4] : A.B.dune[h % 2], sx, sy);
                    if (world.plat[ty][tx] == 1 && world.mapId == B_DESERT) {  // the top of a mesa: bare sandstone, warmer than the sand round it, with a rim of sand clumps along every open side
                        fillRect(sx, sy, TS, TS, RGBA(214, 142, 82, 92));
                        static const int LX[8] = {0, 1, 0, -1, 1, 1, -1, -1}, LY[8] = {-1, 0, 1, 0, -1, 1, 1, -1};  // N E S W NE SE SW NW
                        int lc = 0;
                        for (int d = 0; d < 8; d++) {
                            const int nx = tx + LX[d], ny = ty + LY[d];
                            if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && world.plat[ny][nx] == 0 && (world.tile[ny][nx] != T_CLIFF || d == 1 || d == 3)) lc |= 1 << d;
                        }
                        if (lc & (1 | 8)) lc &= ~128;
                        if (lc & (1 | 2)) lc &= ~16;
                        if (lc & (2 | 4)) lc &= ~32;
                        if (lc & (4 | 8)) lc &= ~64;
                        if (desTiles) drawMesaTop(*this, tx, ty, sx, sy);
                        else if (SDL_Texture* mt = mesaSurfaceChunk(tx >> 3, ty >> 3)) {
                            const SDL_Rect src = chunkSrc(mt, tx, ty), dst{sx, sy, TS, TS};
                            SDL_SetTextureColorMod(mt, (Uint8)(110 + 145 * desDl), (Uint8)(115 + 140 * desDl), (Uint8)(150 + 105 * desDl));
                            SDL_RenderCopy(ren, mt, &src, &dst);
                        }
                        if (lc) sprS(*A.blend.lip(ren, lc, (int)(hash2(tx, ty, 6207u) & 3u), true), sx, sy);
                    } else
                    if (desDet) {  // (the baked chunk is interpolated, so the light reaches a little past the tiles that carry a tone: no test on this tile's own)
                        if (SDL_Texture* dt = desertDetailChunk(tx >> 3, ty >> 3)) {
                            const SDL_Rect src = chunkSrc(dt, tx, ty), dst{sx, sy, TS, TS};
                            SDL_SetTextureAlphaMod(dt, (Uint8)(clampf(world.tune.desertDetail, 0.f, 1.f) * 255));
                            SDL_SetTextureColorMod(dt, (Uint8)(110 + 145 * desDl), (Uint8)(115 + 140 * desDl), (Uint8)(150 + 105 * desDl));  // dimmer and bluer at night
                            SDL_RenderCopy(ren, dt, &src, &dst);
                        }
                    }
                    if (desTiles && world.plat[ty][tx] != 1) drawDesertTile(*this, tx, ty, sx, sy);
                    if (world.mapId == B_DESERT && world.plat[ty][tx] != 1) {  // a mesa's ramp, the fan of talus at its foot, and the floor of a canyon between mesa walls
                        bool near = mesaRamp(tx, ty) || world.slotFloor(tx, ty);
                        for (int k = 1; k <= 2 && !near; k++)
                            for (int dx = -1; dx <= 1 && !near; dx++)
                                near = ty >= k && tx + dx >= 0 && tx + dx < MW && mesaRamp(tx + dx, ty - k);
                        if (near && desTiles) drawMesaSurface(*this, tx, ty, sx, sy);
                        else if (near)
                            if (SDL_Texture* mt = mesaSurfaceChunk(tx >> 3, ty >> 3)) {
                                const SDL_Rect src = chunkSrc(mt, tx, ty), dst{sx, sy, TS, TS};
                                SDL_SetTextureColorMod(mt, (Uint8)(110 + 145 * desDl), (Uint8)(115 + 140 * desDl), (Uint8)(150 + 105 * desDl));
                                SDL_RenderCopy(ren, mt, &src, &dst);
                            }
                    }
                    break;
                }
                case T_MUD: sprS(A.B.mud[h % 2], sx, sy); break;
                case T_MURK: sprS(A.B.murk[(wf + (hash2((tx - COX) / 2, (ty - COY) / 2, 9) & 3)) & 3], sx, sy); break;
                case T_BOG: {
                    sprS(A.B.bog[(wf + (hash2((tx - COX) / 2, (ty - COY) / 2, 9) & 3)) & 3], sx, sy);
                    u32 rim = RGBA(150, 190, 150, 70);
                    if (!world.water(tx, ty - 1)) fillRect(sx, sy, TS, 1, rim);
                    if (!world.water(tx, ty + 1)) fillRect(sx, sy + TS - 1, TS, 1, rim);
                    if (!world.water(tx - 1, ty)) fillRect(sx, sy, 1, TS, rim);
                    if (!world.water(tx + 1, ty)) fillRect(sx + TS - 1, sy, 1, TS, rim);
                    break;
                }
                case T_SNOW: case T_SNOWP: {
                    const bool packed = world.tile[ty][tx] == T_SNOWP;
                    if (packed) sprS(A.B.snowp[h % 2], sx, sy);
                    else sprS(A.B.snow[h % 3], sx, sy);
                    if (snowTone)  // the loose / packed border and the trails, in world pixels
                        if (SDL_Texture* tt = snowToneChunk(tx >> 3, ty >> 3)) {
                            const SDL_Rect src = chunkSrc(tt, tx, ty), dst{sx, sy, TS, TS};
                            SDL_SetTextureColorMod(tt, 255, 255, 255);
                            SDL_SetTextureAlphaMod(tt, 255);
                            SDL_RenderCopy(ren, tt, &src, &dst);
                        }
                    if (snowDet && ty >= 1 && (world.tile[ty - 1][tx] == T_CLIFF || (ty >= 2 && world.tile[ty - 2][tx] == T_CLIFF)) && world.plat[ty][tx] == 0)  // the scree at the foot of a plateau's face (two tiles deep)
                        if (SDL_Texture* ft = snowFootChunk(tx >> 3, ty >> 3)) {
                            const SDL_Rect src = chunkSrc(ft, tx, ty), dst{sx, sy, TS, TS};
                            SDL_SetTextureColorMod(ft, (Uint8)(150 + 105 * snowDl), (Uint8)(172 + 83 * snowDl), (Uint8)(236 + 19 * snowDl));
                            SDL_RenderCopy(ren, ft, &src, &dst);
                        }
                    if (snowDet) {
                        if (SDL_Texture* dt = snowDetailChunk(tx >> 3, ty >> 3)) {
                            const SDL_Rect src = chunkSrc(dt, tx, ty), dst{sx, sy, TS, TS};
                            SDL_SetTextureAlphaMod(dt, (Uint8)(clampf(world.tune.snowDetail, 0.f, 1.f) * 255));  // (the tile's own strength is baked into the pixels)
                            SDL_SetTextureColorMod(dt, (Uint8)(150 + 105 * snowDl), (Uint8)(172 + 83 * snowDl), (Uint8)(236 + 19 * snowDl));  // pale blue at night
                            SDL_RenderCopy(ren, dt, &src, &dst);
                        }
                    }
                    if (world.plat[ty][tx] == 1) {  // raised ground: a clean, paler top (the ground's speckle fades), and the lip along every side that looks onto plain ground
                        fillRect(sx, sy, TS, TS, RGBA(255, 255, 255, 105));
                        static const int LX[8] = {0, 1, 0, -1, 1, 1, -1, -1}, LY[8] = {-1, 0, 1, 0, -1, 1, 1, -1};  // N E S W NE SE SW NW
                        int lc = 0;
                        for (int d = 0; d < 8; d++) {
                            const int nx = tx + LX[d], ny = ty + LY[d];
                            if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && world.plat[ny][nx] == 0 && (world.tile[ny][nx] != T_CLIFF || d == 1 || d == 3)) lc |= 1 << d;  // (the side of a top that runs beside the end of a wall has its rim too)
                        }
                        if (lc & (1 | 8)) lc &= ~128;
                        if (lc & (1 | 2)) lc &= ~16;
                        if (lc & (2 | 4)) lc &= ~32;
                        if (lc & (4 | 8)) lc &= ~64;
                        if (lc) sprS(*A.blend.lip(ren, lc, (int)(hash2(tx, ty, 6207u) & 3u)), sx, sy);
                    }
                    break;
                }
                case T_ICE: {
                    sprS(A.B.ice[h % 2], sx, sy);
                    if (snowTone && !world.slotFloor(tx, ty))  // cracks in world pixels
                        if (SDL_Texture* tt = snowToneChunk(tx >> 3, ty >> 3)) {
                            const SDL_Rect src = chunkSrc(tt, tx, ty), dst{sx, sy, TS, TS};
                            SDL_SetTextureColorMod(tt, 255, 255, 255);
                            SDL_SetTextureAlphaMod(tt, 255);
                            SDL_RenderCopy(ren, tt, &src, &dst);
                        }
                    if (((int)(timeAcc * 1.2f) + (h & 7)) % 9 == 0) fillRect(sx + (h >> 4) % 12 + 2, sy + (h >> 8) % 12 + 2, 2, 1, RGBA(255, 255, 255, 200));  // glints
                    if (snowDet && world.slotFloor(tx, ty))  // the ice floor of a gorge: wall shade, cracks
                        if (SDL_Texture* ft = snowFootChunk(tx >> 3, ty >> 3)) {
                            const SDL_Rect src = chunkSrc(ft, tx, ty), dst{sx, sy, TS, TS};
                            SDL_SetTextureColorMod(ft, (Uint8)(150 + 105 * snowDl), (Uint8)(172 + 83 * snowDl), (Uint8)(236 + 19 * snowDl));
                            SDL_RenderCopy(ren, ft, &src, &dst);
                        }
                    break;
                }
                case T_STONE: sprS(world.mapId == B_DESERT ? A.B.dstone[h % 3] : A.B.stone[h % 3], sx, sy); break;
                case T_COBBLE: sprS(A.T.cobble[h % COBBLE_VARIANTS], sx, sy); break;
                case T_VOID: break;  // outside the room: the canvas is cleared to black first
                // ---- the delves (sprites_delve.hpp)
                case T_CFLOOR: sprS(A.D.cfloor[h % 4], sx, sy); break;
                case T_IFLOOR: { const RuinSet* u = ruinSet(); sprS(u ? u->floor[h % 4] : A.D.ifloor[h % 4], sx, sy); break; }
                case T_BRICK: { const RuinSet* u = ruinSet(); sprS(u ? u->brick[h % 3] : A.D.brick[h % 3], sx, sy); break; }
                case T_CARPET: { const RuinSet* u = ruinSet(); sprS(u ? u->carpet[(tx + ty) & 1] : A.D.carpet[(tx + ty) & 1], sx, sy); break; }
                case T_RAIL:
                    sprS(A.D.cfloor[h % 4], sx, sy);
                    sprS(A.D.rail[(world.tileIs(tx, ty - 1, T_RAIL) || world.tileIs(tx, ty + 1, T_RAIL)) ? 1 : 0], sx, sy);
                    break;
                case T_CWALL: case T_IWALL: {
                    const uint8_t below = ty + 1 < MH ? world.tile[ty + 1][tx] : (uint8_t)T_VOID;
                    const bool face = below != T_CWALL && below != T_IWALL && below != T_VOID;  // the wall seen from the front where floor lies below it
                    if (world.tile[ty][tx] == T_CWALL) sprS(face ? A.D.cwallFace[h % 3] : A.D.cwallTop[h % 3], sx, sy);
                    else if (const RuinSet* u = ruinSet()) sprS(face ? u->wallFace[h % 3] : u->wallTop[h % 3], sx, sy);
                    else sprS(face ? A.D.iwallFace[h % 3] : A.D.iwallTop[h % 3], sx, sy);
                    break;
                }
                case T_WALL: sprS(A.T.wallFace[std::max(0, interior)], sx, sy); break;
                case T_WALLT: sprS(A.T.wallCap[std::max(0, interior)], sx, sy); break;
                case T_FLOORW: sprS(A.T.floorW[(tx * 3 + ty) % 3], sx, sy); break;
                case T_FLOORS: sprS(A.T.floorS[(tx + ty * 2) % 3], sx, sy); break;
                case T_FLOORT: sprS(A.T.floorT[(tx + ty) & 1], sx, sy); break;
                case T_RUG: sprS(A.T.rug[std::max(0, interior)], sx, sy); break;
                case T_MAT: sprS(A.T.mat, sx, sy); break;
                case T_CLIFF: {
                    if (world.mapId == B_SNOW) {  // snow-capped brown rock: the top tile of a ridge carries the snow, the tile below it is bare face
                        // the sides facing open ground are finished off by the 8-neighbour mask (art/tile_edges.hpp, bakeCliff): foot, lit / shaded
                        // side edges, rounded and notched corners. What is cut away shows the snow drawn under the tile.
                        static const int CX[8] = {0, 1, 0, -1, 1, 1, -1, -1}, CY[8] = {-1, 0, 1, 0, -1, 1, 1, -1};  // N E S W NE SE SW NW
                        int cfg = 0;
                        for (int d = 0; d < 8; d++) {
                            const int nx = tx + CX[d], ny = ty + CY[d];
                            if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && world.tile[ny][nx] != T_CLIFF) cfg |= 1 << d;  // the map's edge counts as rock
                        }
                        // where the wall ends against the plateau's own top (the top reaches further south beside it) the face runs flush into it: no cut end,
                        // no outline; the top's rim (below) carries on beside it, so wall and top join up
                        if (tx > 0 && world.plat[ty][tx - 1] == 1) cfg &= ~(8 | 64 | 128);
                        if (tx + 1 < MW && world.plat[ty][tx + 1] == 1) cfg &= ~(2 | 16 | 32);
                        if (cfg & (1 | 8)) cfg &= ~128;   // a diagonal only matters where both its sides are rock
                        if (cfg & (1 | 2)) cfg &= ~16;
                        if (cfg & (2 | 4)) cfg &= ~32;
                        if (cfg & (4 | 8)) cfg &= ~64;
                        if (const Spr* cs = snowFaceSpr(tx, ty, (cfg & 1) != 0, cfg)) {
                            if (cfg) sprS(A.B.snow[h % 3], sx, sy);  // the ground under the rounded and notched corners
                            sprS(*cs, sx, sy);
                        }
                        break;
                    }
                    if (mesaFace(tx, ty)) {  // a sandstone mesa's face; the sides facing open ground are finished off by the 8-neighbour mask, as the snow plateaus' are
                        static const int CX[8] = {0, 1, 0, -1, 1, 1, -1, -1}, CY[8] = {-1, 0, 1, 0, -1, 1, 1, -1};
                        int cfg = 0;
                        for (int d = 0; d < 8; d++) {
                            const int nx = tx + CX[d], ny = ty + CY[d];
                            if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && world.tile[ny][nx] != T_CLIFF) cfg |= 1 << d;
                        }
                        if (tx > 0 && world.plat[ty][tx - 1] == 1) cfg &= ~(8 | 64 | 128);
                        if (tx + 1 < MW && world.plat[ty][tx + 1] == 1) cfg &= ~(2 | 16 | 32);
                        if (cfg & (1 | 8)) cfg &= ~128;
                        if (cfg & (1 | 2)) cfg &= ~16;
                        if (cfg & (2 | 4)) cfg &= ~32;
                        if (cfg & (4 | 8)) cfg &= ~64;
                        if (cfg) sprS(A.B.sand[h % 4], sx, sy);  // the ground under the rounded and notched corners
                        sprS(*mesaFaceSpr(tx, ty, (cfg & 1) != 0, cfg), sx, sy);
                        break;
                    }
                    if (world.mapId == B_MOUNTAIN && world.tune.mFaces > 0.5f) {  // the mountains' rock face: strata and slabs laid out in world pixels, a lit top where the wall meets open ground north of it, and the sides finished off by the 8-neighbour mask as the snow plateaus' and mesas' are
                        static const int CX[8] = {0, 1, 0, -1, 1, 1, -1, -1}, CY[8] = {-1, 0, 1, 0, -1, 1, 1, -1};  // N E S W NE SE SW NW
                        int cfg = 0;
                        for (int d = 0; d < 8; d++) {
                            const int nx = tx + CX[d], ny = ty + CY[d];
                            if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && world.tile[ny][nx] != T_CLIFF) cfg |= 1 << d;  // the map's edge counts as rock
                        }
                        if (cfg & (1 | 8)) cfg &= ~128;
                        if (cfg & (1 | 2)) cfg &= ~16;
                        if (cfg & (2 | 4)) cfg &= ~32;
                        if (cfg & (4 | 8)) cfg &= ~64;
                        if (tx > 0 && world.plat[ty][tx - 1] == 1) cfg &= ~(8 | 64 | 128);  // (a ledge's face meets the side of its top: that rim is the lip's)
                        if (tx + 1 < MW && world.plat[ty][tx + 1] == 1) cfg &= ~(2 | 16 | 32);
                        if (cfg) {  // the ground under what bakeCliff cuts away: that of the first open side (south first), so the foot melts into the meadow or the scree it stands on
                            static const int ORDER[8] = {2, 3, 1, 0, 6, 5, 4, 7};
                            int gt = T_STONE;
                            for (int k = 0; k < 8; k++)
                                if (cfg & (1 << ORDER[k])) { gt = world.tile[ty + CY[ORDER[k]]][tx + CX[ORDER[k]]]; break; }
                            if (gt == T_GRASS || gt == T_DARK) sprS(A.grassT[gt == T_DARK ? 2 : (int)(hash2(tx / 7, ty / 7, 31) & 1)][(h >> 3) % GRASS_VARIANTS], sx, sy);
                            else if (gt == T_SNOW) sprS(A.B.snow[h % 3], sx, sy);
                            else if (gt == T_SNOWP) sprS(A.B.snowp[h % 2], sx, sy);
                            else if (gt == T_DIRT) sprS(A.dirtTone[(hash2(tx / 6, ty / 6, 11) + (h % 7 == 0 ? 1u : 0u)) % 3][(h >> 3) & 3], sx, sy);
                            else sprS(A.B.stone[h % 3], sx, sy);
                        }
                        sprS(*mountainFaceSpr(tx, ty, (cfg & 1) != 0, cfg), sx, sy);
                        break;
                    }
                    sprS(A.B.cliff[h % 3], sx, sy);
                    if (!world.tileIs(tx, ty - 1, T_CLIFF)) fillRect(sx, sy, TS, 2, HEX(0x9b9eb2));
                    if (!world.tileIs(tx, ty + 1, T_CLIFF)) fillRect(sx, sy + TS - 3, TS, 3, HEX(0x2c2d3a));
                    break;
                }
                case T_WATER: case T_LAKE_MID: case T_LAKE_SHALLOW: waterTile(tx, ty, sx, sy); break;
            }
            if (swWaterOn && (world.tile[ty][tx] == T_MURK || world.tile[ty][tx] == T_BOG)) {  // the swamp's water: painted in world pixels, with the surface flowing over it
                const uint8_t wlv = (uint8_t)(clampf(world.tune.swampWater, 0.f, 1.f) * 255);
                if (SDL_Texture* wt = swampWaterChunk(tx >> 3, ty >> 3)) {
                    const SDL_Rect src = chunkSrc(wt, tx, ty), dst{sx, sy, TS, TS};
                    SDL_SetTextureAlphaMod(wt, wlv);
                    SDL_RenderCopy(ren, wt, &src, &dst);
                    int tw = 128;
                    SDL_QueryTexture(swFlow[0], nullptr, nullptr, &tw, nullptr);
                    const int k = std::max(1, tw / 128);
                    const bool bog = world.tile[ty][tx] == T_BOG;
                    const int fx = (int)(timeAcc * 3.5f), fy = (int)(timeAcc * 1.4f), gx = -(int)(timeAcc * 2.2f), gy = (int)(timeAcc * 2.8f);
                    SDL_Rect sa{(((tx * TS + fx) & 63)) * k, (((ty * TS + fy) & 63)) * k, TS * k, TS * k}, sb{(((tx * TS + gx) & 63)) * k, (((ty * TS + gy) & 63)) * k, TS * k, TS * k};
                    SDL_SetTextureAlphaMod(swFlow[0], (Uint8)(wlv * (bog ? 0.5f : 0.85f)));
                    SDL_RenderCopy(ren, swFlow[0], &sa, &dst);
                    SDL_SetTextureAlphaMod(swFlow[1], (Uint8)(wlv * (bog ? 1.f : 0.7f)));
                    SDL_RenderCopy(ren, swFlow[1], &sb, &dst);
                    if (!bog && world.tune.swampDetail > 0.02f) {  // the duckweed drifts, slowly, on the open murk
                        const int dx2 = (int)(timeAcc * 0.9f), dy2 = (int)(timeAcc * 0.35f);
                        const SDL_Rect sc{(((tx * TS - dx2) & 63)) * k, (((ty * TS + dy2) & 63)) * k, TS * k, TS * k};
                        SDL_SetTextureAlphaMod(swFlow[2], (Uint8)(wlv * clampf(world.tune.swampDetail, 0.f, 1.f) * 0.75f));
                        SDL_RenderCopy(ren, swFlow[2], &sc, &dst);
                    }
                }
            }
            if (int bc = blendClass(world.tile[ty][tx]); bc >= 0) {
                if (s_desertBeds && bc == BL_SAND && world.wadi[ty][tx] >= 128) bc = BL_DSTONE;
                blendEdges(tx, ty, sx, sy, bc, h);  // soft borders (tile_edges.hpp)
            }
            bankOverlay(tx, ty, sx, sy);
            if (swTrailOn) {  // the swamp's trails: the dirt, and the mud and moss it touches
                const int g0 = swGround(world, tx, ty);
                bool nearTrail = g0 == 2;
                for (int d = 0; d < 8 && !nearTrail && g0 >= 0 && g0 <= 1; d++) nearTrail = swGround(world, tx + (d == 0 || d == 4 || d == 7 ? -1 : d == 1 || d == 2 || d == 5 ? 1 : 0), ty + (d < 3 ? -1 : d < 5 ? 1 : 0)) == 2;
                if (nearTrail)
                    if (SDL_Texture* tt = swampTrailChunk(tx >> 3, ty >> 3)) {
                        const SDL_Rect src = chunkSrc(tt, tx, ty), dst{sx, sy, TS, TS};
                        SDL_SetTextureAlphaMod(tt, 255);
                        SDL_RenderCopy(ren, tt, &src, &dst);
                    }
            }
            if (swEdge && swEdgeTile(world, tx, ty))  // the swamp's noise-shaped shores, over the tile and its borders
                if (SDL_Texture* et = swampEdgeChunk(tx >> 3, ty >> 3)) {
                    const SDL_Rect src = chunkSrc(et, tx, ty), dst{sx, sy, TS, TS};
                    SDL_RenderCopy(ren, et, &src, &dst);
                }
            if (swDet) {  // the swamp's ground detail (puddles, duckweed, pads, roots) and, over it, the boardwalks
                const uint8_t tt = world.tile[ty][tx];
                if (swDetOn && (tt == T_MUD || tt == T_DARK || tt == T_MURK))
                    if (SDL_Texture* dt = swampDetailChunk(tx >> 3, ty >> 3)) {
                        const SDL_Rect src = chunkSrc(dt, tx, ty), dst{sx, sy, TS, TS};
                        SDL_SetTextureAlphaMod(dt, (Uint8)(clampf(world.tune.swampDetail, 0.f, 1.f) * 255));
                        SDL_RenderCopy(ren, dt, &src, &dst);
                    }
                if (world.plank[ty][tx])
                    if (SDL_Texture* pt = swampPlankChunk(tx >> 3, ty >> 3)) {
                        const SDL_Rect src = chunkSrc(pt, tx, ty), dst{sx, sy, TS, TS};
                        SDL_RenderCopy(ren, pt, &src, &dst);
                    }
            }

            if (world.mapId == B_MOUNTAIN && world.plat[ty][tx] == 1 && world.tile[ty][tx] != T_SNOW && world.tile[ty][tx] != T_SNOWP) {  // the top of a ledge (the snow tiles of a top are dressed in their own case): a little paler, and a rim of grey rock clumps along every side that looks onto plain ground
                fillRect(sx, sy, TS, TS, RGBA(255, 255, 255, 26));
                static const int LX[8] = {0, 1, 0, -1, 1, 1, -1, -1}, LY[8] = {-1, 0, 1, 0, -1, 1, 1, -1};  // N E S W NE SE SW NW
                int lc = 0;
                for (int d = 0; d < 8; d++) {
                    const int nx = tx + LX[d], ny = ty + LY[d];
                    if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && world.plat[ny][nx] == 0 && (world.tile[ny][nx] != T_CLIFF || d == 1 || d == 3)) lc |= 1 << d;
                }
                if (lc & (1 | 8)) lc &= ~128;
                if (lc & (1 | 2)) lc &= ~16;
                if (lc & (2 | 4)) lc &= ~32;
                if (lc & (4 | 8)) lc &= ~64;
                if (lc) sprS(*A.blend.lip(ren, lc, (int)(hash2(tx, ty, 6207u) & 3u), false, true), sx, sy);
            }
            if (ty > 0 && !world.solid[ty][tx]) {  // ground standing higher than the tile below it: its face shows along the top of that tile
                const int rk = tileRank(world.tile[ty][tx]), upRk = tileRank(world.tile[ty - 1][tx]);
                const bool desertStoneEdge = (s_desertEdges || s_desertBeds) && world.tile[ty - 1][tx] == T_STONE && (world.tile[ty][tx] == T_SAND || world.tile[ty][tx] == T_DUNE);  // (the baked detail draws that edge)
                if (rk >= 0 && upRk > rk && !desertStoneEdge) sprS(A.lip[tileLipStyle(world.tile[ty - 1][tx])][(tx * 7 + ty * 3) & 3], sx, sy);
            }
            if (wet > 0.02f && wetGroundTile(world.tile[ty][tx])) fillRect(sx, sy, TS, TS, RGBA(24, 34, 56, (int)(55 * wet)));  // rain-soaked ground is darker
        }
    swWild.clear();
    if (swWaterOn) drawSwampLife(tx0, ty0, tx1, ty1);  // lily pads, bubbles and rings on the water
    drawForestWildlife(tx0, ty0, tx1, ty1);  // the home forest's butterflies, songbirds and falling leaves (they wait in swWild, like the swamp's)
    if (world.mapId == B_SNOW && interior < 0 && delve < 0) drawSnowDrift();  // snow streaming low across the open ground
    drawFootprints();  // what walking left behind (game_prints.cpp)
    drawTracks();      // animal tracks the hunter can read (game_tracks.cpp)
    drawBossTelegraph();
    // blood stains
    if (inHomestead()) drawHomesteadGround();
    for (auto& d : decals) {
        float a = std::min(1.f, (d.life - d.t) / 8.f) * 0.9f;
        sprW(A.blood[d.size], d.p.x, d.p.y, false, a);
    }
    for (const FrostZone& z : frostZones) {  // the polar bear's frost: a pale patch that fades as it thaws
        const int sx = (int)z.pos.x - camX, sy = (int)z.pos.y - camY;
        if (sx < -60 || sx > LW + 60 || sy < -60 || sy > LH + 60) continue;
        const float fade = clampf((z.life - z.t) / 1.2f, 0.f, 1.f);
        const int ry = std::max(1, (int)(z.r * 0.7f));
        for (int dy = -ry; dy <= ry; dy++) {
            const float k = (float)dy / (float)ry;
            const int hw = (int)(z.r * sqrtf(std::max(0.f, 1.f - k * k)));
            fillRect(sx - hw, sy + dy, hw * 2 + 1, 1, RGBA(190, 225, 250, (int)(80 * fade)));
        }
        for (int k = 0; k < 6; k++) {
            const float a = k * 1.047f + z.pos.x;
            fillRect(sx + (int)(cosf(a) * z.r * 0.6f), sy + (int)(sinf(a) * z.r * 0.4f), 1, 1, RGBA(240, 250, 255, (int)(200 * fade)));
        }
    }
    for (const Animal& a : animals) {  // an eagle about to dive marks the ground where it will come down: it follows the hunter at first, then it locks
        if (!(ANIMAL[a.kind].flags & BH_DIVEBOMB) || a.dead || a.st != AS_CHASE) continue;
        V2 at;
        float k = 0.f;
        const bool lock = a.divePh == 1;
        if (lock) at = a.diveTo, k = 1.f;
        else if (a.divePh == 0 && a.diveT < 0.7f && a.atkCd <= 0.f) at = p.pos, k = 1.f - a.diveT / 0.7f;
        else continue;
        const int sx = (int)at.x - camX, sy = (int)at.y - camY;
        if (sx < -40 || sx > LW + 40 || sy < -40 || sy > LH + 40) continue;
        const float r = lock ? 9.f : 15.f - 6.f * k;
        const int ry = std::max(1, (int)(r * 0.55f));
        const int alpha = lock ? (((int)(a.diveT * 24.f)) & 1 ? 190 : 120) : (int)(50 + 110 * k);
        for (int dy = -ry; dy <= ry; dy++) {  // the filled patch
            const float f = (float)dy / (float)ry;
            const int hw = (int)(r * sqrtf(std::max(0.f, 1.f - f * f)));
            fillRect(sx - hw, sy + dy, hw * 2 + 1, 1, RGBA(255, 70, 50, alpha * 2 / 5));
        }
        for (int i = 0; i < 28; i++) {  // the ring
            const float an = i * 0.2244f;
            fillRect(sx + (int)roundf(cosf(an) * r), sy + (int)roundf(sinf(an) * r * 0.55f), 1, 1, RGBA(255, 120, 100, std::min(255, alpha + 60)));
        }
    }
    // thrown weapons lying on the ground
    for (auto& it : items) {
        const float left = (it.item >= 0 ? DROP_LIFE : THROWN_LIFE) - it.t;
        if (left < DESPAWN_WARN && despawnBlink(timeAcc + it.pos.x * 0.01f)) continue;  // about to vanish: blinks
        if (it.item >= 0) { sprW(A.shadowSoft, it.pos.x, it.pos.y, false, 0.6f); icon(itemIcon(it.item), (int)it.pos.x - camX, (int)it.pos.y - camY - 4, DROP_ICON); }  // a stack the hunter dropped: a small icon, not a whole tile
        else sprW(it.ammo >= 0 ? A.ammoWorld[it.ammo] : A.wpnWorld[it.wpn], it.pos.x, it.pos.y - 2, false, 1.f, it.angle * 57.2958, true);
        float g = fmodf(timeAcc + it.pos.x * 0.01f, 1.8f);
        if (g < 0.25f) {
            int gx = (int)it.pos.x - camX + 3, gy = (int)it.pos.y - camY - 6;
            fillRect(gx, gy - 1, 1, 3, RGBA(255, 255, 255, 220));
            fillRect(gx - 1, gy, 3, 1, RGBA(255, 255, 255, 220));
        }
    }
    if (delve >= 0) drawDelveFloor();
    // carcasses
    for (auto& a : animals) {
        if (!a.dead) continue;
        if (a.pos.x < camX - 50 || a.pos.x > camX + LW + 50 || a.pos.y < camY - 50 || a.pos.y > camY + LH + 50) continue;
        const int bi = a.variant + 2 * a.tier;
        const AnimalClips* dc = animalClips(a.kind);
        const RichAnimal* rb = A.rich[a.kind].get();
        const CrawlerBank* cb = A.crawl[a.kind].get();
        if (ren) ensureCrawlerBank(ren, A, a.kind, a.variant, a.tier);  // (safety net: normally built when it spawned)
        const AnimalClips* cc = crawlerClips(a.kind);
        const bool crawl = cb && cc && cb->built[bi];
        const bool vert = !dc && !crawl && (a.face8 == F_S || a.face8 == F_N) && A.animalNS[a.kind][bi][0][0].ok();
        // species with a full set lie in the last pose of their death clip (the crawlers' own bank too); the old crawler sprites are a dead picture (a mirror for west)
        const Spr& s = (dc && rb) ? rb->s[bi][std::max(0, std::min((int)AV_VIEWS - 1, a.face8))][AN_DEATH][dc->poses[AN_DEATH] - 1]
                       : crawl ? cb->s[bi][std::max(0, std::min(CV_VIEWS - 1, a.face8))][AN_DEATH][cc->poses[AN_DEATH] - 1]
                       : (vert ? A.animalNS[a.kind][bi][a.face8 == F_N][4] : A.animal[a.kind][bi][4]);
        const bool own = (dc && rb) || crawl;
        const bool flipC = !own && !vert && (a.face8 == F_W || (a.face8 != F_E && a.face < 0));
        const float corpseLeft = (a.tier == TR_LEGENDARY ? CORPSE_LIFE_LEGEND : CORPSE_LIFE) - a.deadT;
        const float blink = (a.dead && a.fade >= 1.f && corpseLeft < DESPAWN_WARN && despawnBlink(timeAcc)) ? 0.45f : 1.f;  // about to vanish: pulses
        sprW(s, a.pos.x, a.pos.y - (own ? 0 : 6), flipC, a.fade * blink);
        if (a.flash > 0) {
            Spr f = s;
            f.t = s.flash;
            sprW(f, a.pos.x, a.pos.y - (own ? 0 : 6), flipC, a.flash / 0.16f * 0.8f);
        }
        if (a.totalRemain > 0 && fmodf(timeAcc * 0.8f + a.pos.x, 2.f) < 0.3f) {
            int gx = (int)a.pos.x - camX + 4, gy = (int)a.pos.y - camY - 10;
            fillRect(gx, gy - 2, 1, 5, RGBA(255, 240, 160, 230));
            fillRect(gx - 2, gy, 5, 1, RGBA(255, 240, 160, 230));
        }
    }
    drawForestGroundLife(tx0, ty0, tx1, ty1);  // the home forest floor's litter, tufts, ferns, wildflowers, mushrooms and the shores' reeds (game_forest_ground.cpp)
    // decor (swaying grass and flowers)
    // decor, props and nodes are sorted by y, so only the rows near the camera are visited
    auto yLess = [](const auto& e, float y) { return e.y < y; };
    // a bush right in front of the hunter is drawn again over him (below, in the y-sorted layer), so he stands half hidden behind it
    struct FrontBush { const Spr *under, *s; float x, y, alpha, mainA, ang, sqx, sqy, sqr; bool squash; };
    std::vector<FrontBush> frontBush;
    for (auto it = std::lower_bound(world.decor.begin(), world.decor.end(), camY - 10.f, yLess); it != world.decor.end() && it->y <= camY + LH + 30; ++it) {
        const Decor& d = *it;
        if (d.x < camX - 20 || d.x > camX + LW + 20) continue;
        const Spr* s = nullptr;
        bool sway = true;
        float swayAmt = 6.f, alpha = 1.f;
        bool squash = false;  // round bushes: no idle sway, a springy squash when brushed
        bool bushy = false;   // a bush (bush_react.hpp): shaken, shed over, and drawn in front of the hunter when he stands behind it
        const Spr* under = nullptr;  // a snow shrub that has dropped its snow: its bare twigs, with the snow fading back in over them
        float mainA = 1.f;
        switch (d.kind) {
            case D_FLOWER0: case D_FLOWER1: case D_FLOWER2: s = &A.flower[d.kind]; break;
            case D_TUFT: s = &A.tuft; break;
            case D_ICEHOLE: s = &A.iceHole; sway = false; break;  // a seal's breathing hole in the ice
            case D_FISHHOLE: s = &A.B.fishHole; sway = false; break;  // the Ice Fisher's fishing hole
            case D_DEN: s = &A.den; sway = false; break;           // an arctic fox's den in a snowdrift
            case D_BLADES: s = &A.blades; swayAmt = 3.f; break;  // tall blade grass: a gentle sway, and it leans away from whoever runs through it
            case D_MUSHROOM: s = &A.mushroom; sway = false; break;
            case D_PEBBLES: s = &A.pebbleSet[rockTheme()][(std::abs((int)(d.x / 9.f)) + 3 * std::abs((int)(d.y / 9.f))) % ROCK_LOOKS]; sway = false; break;
            case D_BUSH0: case D_BUSH1: {
                s = world.mapId == B_HOMESTEAD ? (d.kind == D_BUSH1 ? &A.homeBush : &A.bush[0]) : rockTheme() == B_SWAMP ? &A.B.swampBush[d.kind - D_BUSH0] : rockTheme() == B_SNOW ? &A.B.snowBush[d.kind - D_BUSH0] : rockTheme() == B_MOUNTAIN ? &A.B.mountainBush[d.kind - D_BUSH0] : &A.bush[d.kind - D_BUSH0];
                // twig and frond bushes stir in the wind and lean away from whoever runs through them; the round ones stay put and
                // squash a little when brushed (see below)
                const int bv = d.kind - D_BUSH0, bt = world.mapId == B_HOMESTEAD ? -1 : rockTheme();
                const bool twiggy = bt == B_SWAMP ? bv == 1 : bt == B_SNOW ? true : bt == B_MOUNTAIN ? bv == 1 : false;
                sway = twiggy;
                squash = !twiggy;
                swayAmt = bt == B_SWAMP ? 3.5f : 2.5f;
                bushy = true;
                if (SWAMP_NEW_TREES && world.mapId != B_HOMESTEAD && bt == B_SWAMP && bv == 0) s = &A.mossA[swAnimFrame(world, windT, d.ph + d.x * 0.05f)];  // the swamp moss bush breathes in its frames (it still squashes when brushed)
                if (world.mapId != B_HOMESTEAD && bt == B_SWAMP && bv == 1) { s = &A.fernA[swAnimFrame(world, windT, d.ph + d.x * 0.05f)]; swayAmt = 0.f; }  // the swamp fern: its fronds sway in the frames
                if (bt == B_SNOW) {
                    const float k = bushSnowK((size_t)(it - world.decor.begin()));
                    if (k < 1.f) under = &A.B.snowBushBare[bv], mainA = k;
                }
                break;
            }
            case D_DRYBUSH: s = &A.B.drybush; swayAmt = 3.f; bushy = true; break;
            case D_SKULL: s = &A.B.skull; sway = false; break;
            case D_DROCK0: case D_DROCK1: case D_DROCK2: case D_DROCK3: s = &A.desertDecor[d.kind - D_DROCK0]; sway = false; break;
            case D_SANDTUFT: { static const int LOOK[8] = {1, 3, 1, 0, 3, 2, 1, 0}; s = &A.B.sandtuft[LOOK[((int)(d.ph * 7.f)) & 7]]; swayAmt = 1.5f; break; }  // the agave: stiff leaves, so only a hint of sway
            case D_REEDS0: case D_REEDS1: s = &A.reedA[d.kind - D_REEDS0][swAnimFrame(world, windT, d.ph + d.x * 0.05f)]; swayAmt = 0.f; break;  // (the frames bend in the wind; the lean from a wader is still put on top)
            case D_LILY: s = &A.B.lily; sway = false; break;
            case D_CYPKNEE0: case D_CYPKNEE1: case D_CYPKNEE2: s = &A.cypressKnee[d.kind - D_CYPKNEE0]; sway = false; break;
            case D_BUBBLES: s = &A.bubbleA[swAnimFrame(world, timeAcc * 0.8f, d.ph * 2.3f)]; sway = false; break;
            case D_DRIFT: s = &A.B.drift; sway = false; break;
            case D_FROSTCRACK: s = &A.B.frostCrack[((int)(d.ph * 7.f)) & 3]; sway = false; break;
            case D_YOUNGPINE: s = &A.B.youngPine; swayAmt = 2.5f; break;
            case D_TRACKS: s = &A.B.tracks[((int)(d.ph * 7.f)) & 3]; sway = false; break;
            case D_BURIEDROCK: s = &A.B.buriedRock[((int)(d.ph * 7.f)) & 3]; sway = false; break;
            case D_FROSTTUFT: s = &A.B.frosttuft; swayAmt = 3.f; break;
            case D_ALPINE: s = &A.B.alpine; break;
            case D_STUMP: s = world.mapId == B_SNOW ? &A.B.snowStump[((int)(d.ph * 7.f)) % 3] : &A.R.stump; sway = false; break;
            case D_VIOLET: case D_POPPY: s = &A.flowerX[d.kind - D_VIOLET]; break;
            default: s = &A.B.gravel; sway = false; break;
        }
        float ang = sway ? sinf(windT * 1.9f + d.ph + d.x * 0.02f) * swayAmt * (0.8f + wind) + windDir.x * swayAmt * 0.6f * clampf(wind, 0.f, 2.f) * (0.5f + windGust) + grassBend((size_t)(it - world.decor.begin())) : 0.f;  // plus the lean from whoever just walked through
        float sqx = 1.f, sqy = 1.f, sqr = 0.f;
        if (squash) {  // the bend is the lean a walker's kick would give a tuft: a bush turns it into a short squat-and-spring and a slight tilt
            const float bend = grassBend((size_t)(it - world.decor.begin())), k = std::min(1.f, fabsf(bend) / 30.f);
            sqx = 1.f + 0.10f * k, sqy = 1.f - 0.12f * k, sqr = bend * 0.12f;
        }
        auto putBush = [&](const Spr& sp, float a) {
            if (squash) sprWSquash(sp, d.x, d.y, sqx, sqy, sqr, a);
            else sprW(sp, d.x, d.y, false, a, ang, true);
        };
        Uint8 tr, tg, tb;
        const bool bushTint = bushy && s && s->t && swGrassMod(world, tr, tg, tb);  // the swamp's bright moss and fern bushes wear the same olive as its grass
        if (bushTint) SDL_SetTextureColorMod(s->t, tr, tg, tb);
        if (under) putBush(*under, alpha);
        if (mainA > 0.f) putBush(*s, alpha * mainA);
        if (bushTint) SDL_SetTextureColorMod(s->t, 255, 255, 255);
        if (bushy && interior < 0 && !p.dead && d.y > p.pos.y + 1.f && d.y < p.pos.y + 14.f && fabsf(d.x - p.pos.x) < 14.f)
            frontBush.push_back({under, s, d.x, d.y, alpha, mainA, ang, sqx, sqy, sqr, squash});
    }
    // resource nodes: a soft shadow, the plant or ore, and a slow glint so they read as "pick me"
    for (auto it = std::lower_bound(world.nodes.begin(), world.nodes.end(), camY - 10.f, yLess); it != world.nodes.end() && it->y <= camY + LH + 30; ++it) {
        const ResNode& n = *it;
        if (n.x < camX - 20 || n.x > camX + LW + 20) continue;
        const HState& hs = nodeSt[it - world.nodes.begin()];
        if (hs.gone) {  // finished: a stub of the plant, or the broken-up rock, until it grows back
            const bool plantRes = RES[nodeRes(n.kind)].cls == RCL_PLANT;
            const Spr& left = !plantRes && A.oreLeft[n.kind][0].t ? A.oreLeft[n.kind][remainsVariant(n.x, n.y)] : (A.R.stub.t && plantRes ? A.R.stub : A.R.rubble);
            sprW(left, n.x, n.y);
            continue;
        }
        const float grow = hs.fade > 0 ? 1.f - hs.fade / REGROW_FADE : 1.f;  // regrowing: fades back in
        const float shk = hs.shake > 0 ? sinf(timeAcc * 70.f) * hs.shake * 9.f : 0.f;
        bool plant = n.kind != RN_ORE && n.kind != RN_CACTUS && n.kind != RN_COPPER && n.kind != RN_GOLD && n.kind != RN_AMBER && n.kind != RN_VOIDSTONE && (n.kind < RN_COAL || n.kind >= RN_BERRY);
        // the ore nodes are rocks with the metal in their cracks, drawn in the stone of the biome they stand in (mines and delves use the mountain's dark stone)
        const int om = n.kind == RN_COPPER ? OREM_COPPER : n.kind == RN_ORE ? OREM_IRON : n.kind == RN_SILVER ? OREM_SILVER : n.kind == RN_GOLD ? OREM_GOLD : n.kind == RN_COAL ? OREM_COAL : n.kind == RN_AMBER ? OREM_AMBER : -1;
        if (SWAMP_NEW_TREES && world.mapId == B_SWAMP && (n.kind == RN_REED || n.kind == RN_BOGWORT || n.kind == RN_NIGHTSHADE)) {  // the swamp's three plants: animated, they sway in their frames
            sprW(A.swNode[n.kind == RN_REED ? 0 : n.kind == RN_BOGWORT ? 1 : 2][swAnimFrame(world, windT, n.ph + n.x * 0.013f)], n.x + shk, n.y, false, std::max(0.25f, grow), 0.f, true);
        } else if (SWAMP_NEW_TREES && world.mapId == B_SWAMP && n.kind == RN_AMBER && !world.isDelve()) {  // bog amber: its resin pulses, glints and sparks in the frames (and glows, see game_light.cpp)
            sprW(A.amberA[swAnimFrame(world, windT, n.ph + n.x * 0.013f)], n.x + shk, n.y, false, std::max(0.25f, grow), 0.f, true);
        } else
        sprW(om >= 0 ? A.oreRock[om][world.isDelve() ? (delve == DV_ENDLESS ? B_DESERT : B_MOUNTAIN) : rockTheme()] : n.kind >= RN_VOIDSTONE ? A.D.node[5 + n.kind - RN_VOIDSTONE] : n.kind >= RN_BERRY ? A.H.node[n.kind - RN_BERRY] : n.kind >= RN_COAL ? A.D.node[n.kind - RN_COAL] : A.B.node[n.kind], n.x + shk, n.y, false, std::max(0.25f, grow), plant ? sinf(timeAcc * 1.6f + n.ph) * 3.f : 0.f, true);
        float g = fmodf(timeAcc * 0.9f + n.ph, 3.2f);
        if (hs.fade <= 0 && g < 0.22f) {
            int gx = (int)n.x - camX + 4, gy = (int)n.y - camY - 12;
            fillRect(gx, gy - 1, 1, 3, RGBA(255, 255, 255, 220));
            fillRect(gx - 1, gy, 3, 1, RGBA(255, 255, 255, 220));
        }
    }

    drawForestGround();  // the dappled light on the home forest's floor: under the trees and everything standing in the y-sorted layer, so it falls on the ground and not on the crowns
    // ---- y-sorted layer
    struct DL {
        float y;
        int t, i;
        int j = 0;
    };
    std::vector<DL> dl;
    // (the Frozen Fortress is sorted at its door but hangs 96 px below it, so the range starts well above the screen)
    for (auto it = std::lower_bound(world.props.begin(), world.props.end(), camY - 110.f, yLess); it != world.props.end() && it->y <= camY + LH + 90; ++it) {
        if (it->x < camX - 80 || it->x > camX + LW + 80) continue;
        dl.push_back({it->y, 0, (int)(it - world.props.begin())});
    }
    for (size_t i = 0; i < structs.size(); i++) dl.push_back({structs[i].pos().y, 5, (int)i});
    for (size_t i = 0; i < swWild.size(); i++) dl.push_back({swWild[i].sortY, 14, (int)i});  // the swamp's ambient wildlife
    dl.push_back({world.keeper.y, 1, 0});
    dl.push_back({world.questGiver.y, 4, 0});
    for (size_t i = 0; i < world.npcs.size(); i++) dl.push_back({world.npcs[i].pos.y, 6, (int)i});
    if (world.mapId == B_HOME && interior < 0)
        for (size_t i = 0; i < villagers.size(); i++) dl.push_back({villagers[i].pos.y, 12, (int)i});
    dl.push_back({p.pos.y, 2, 0});
    for (size_t i = 0; i < frontBush.size(); i++) dl.push_back({frontBush[i].y, 13, (int)i});
    if (delve >= 0) {
        for (size_t i = 0; i < mons.size(); i++) dl.push_back({mons[i].pos.y - (mons[i].state == MN_DEAD ? 4.f : 0.f), 7, (int)i});
        for (size_t i = 0; i < dchests.size(); i++) dl.push_back({dchests[i].pos.y, 8, (int)i});
    }
    for (size_t i = 0; i < animals.size(); i++)
        if (!animals[i].dead) dl.push_back({animals[i].pos.y, 3, (int)i});
    if (inHomestead()) {
        for (size_t i = 0; i < this->hs.pieces.size(); i++) {
            const HPiece& pc = this->hs.pieces[i];
            const HPieceDef& D = HPDEF[pc.kind];
            if (!(pc.tx + pc.w() >= camX / TS - 2 && pc.tx <= (camX + LW) / TS + 2 && pc.ty + pc.h() >= camY / TS - 3 && pc.ty <= (camY + LH) / TS + 5)) continue;
            if (pc.kind == HP_PLOT) {
                if (pc.crop >= 0) dl.push_back({pc.ty * (float)TS + 12.f, 10, (int)i});
            } else if (pc.kind == HP_PEN) {
                for (int y = pc.ty; y < pc.ty + pc.h(); y++)
                    for (int x = pc.tx; x < pc.tx + pc.w(); x++)
                        if (x == pc.tx || y == pc.ty || x == pc.tx + pc.w() - 1 || y == pc.ty + pc.h() - 1) dl.push_back({(y + 1) * (float)TS, 9, (int)i, 1 + y * MW + x});
            } else if (D.layer == HL_OBJECT)
                dl.push_back({(pc.ty + pc.h()) * (float)TS - (pc.kind == HP_GREENHOUSE ? 6.f : 0.f), 9, (int)i});
        }
        for (size_t i = 0; i < this->hs.animals.size(); i++) dl.push_back({this->hs.animals[i].py, 11, (int)i});
    }
    // Sorted by foot line. Whatever stands on the same line (every tree of a row does: their y comes from the tile) keeps its place from one frame to the next: std::sort is not
    // stable, and as the camera moves the things that enter and leave the list change what it is given, so equal y alone let two overlapping trees swap their order and flicker.
    std::sort(dl.begin(), dl.end(), [](const DL& a, const DL& b) {
        if (a.y != b.y) return a.y < b.y;
        if (a.t != b.t) return a.t < b.t;
        if (a.i != b.i) return a.i < b.i;
        return a.j < b.j;
    });

    float night = interior >= 0 ? 0.f : 1.f - daylight();
    drawGroundShadows();  // tree and rock shadows lie on the ground, under everything that stands on it
    drawGroundShadows(1);  // and the shadows of the torch and the fires, at night
    // pebbles scattered round the foot of a small rock or a boulder, like the grass round a tree: which pile and which way round it lies is fixed per rock
    auto pebblesAround = [&](const Prop& pr) {
        const int tx = (int)(pr.x / TS), ty = (int)(pr.y / TS);
        sprWG(A.pebbleSet[rockTheme()][std::abs(tx * 11 + ty * 5) % ROCK_LOOKS], pr.x, pr.y + 2, ((tx + ty) & 1) != 0);
    };
    // grass round the foot of a minable rock on grassland, swaying like the grass round a tree; it stays when the rock is broken
    // trees on leaf litter, needles or bare roots have no grass skirt round their roots
    auto bareFloor = [&](const Prop& pr) {
        const uint8_t gt = world.tileAt(pr.x, pr.y - 1.f);
        return gt == T_LEAF || gt == T_NEEDLES || gt == T_ROOTS;
    };
    auto grassAround = [&](const Prop& pr) {
        const int tx = std::min(MW - 1, std::max(0, (int)(pr.x / TS))), ty = std::min(MH - 1, std::max(0, (int)((pr.y - 1.f) / TS)));
        const uint8_t gt = world.tile[ty][tx];
        const bool frosty = world.mapId == B_SNOW && (gt == T_SNOW || gt == T_SNOWP);  // the snowfield's rocks stand in frosty tufts
        if (gt != T_GRASS && gt != T_DARK && gt != T_MOSS && !frosty) return;  // not on sand, stone, bare forest floors or the interior floors
        const int kind = rockClass(pr.kind);
        const int look = rockLookOf(pr);
        const int fr = ((int)(windT * 5.f + pr.ph * ROCK_GRASS_FRAMES / 6.2832f) % ROCK_GRASS_FRAMES + ROCK_GRASS_FRAMES) % ROCK_GRASS_FRAMES;
        sprWG(frosty ? A.rockFrost[kind][look][fr] : A.rockGrass[kind][look][fr], pr.x, pr.y + 2);
    };
    // frosty tufts round the foot of a snowfield object (sign, tent, lamp, fence, cairn ...): the ring is picked by the object's width
    auto frostFoot = [&](const Prop& pr, int objW) {
        if (world.mapId != B_SNOW || interior >= 0 || delve >= 0) return;
        const int tx = (int)(pr.x / TS), ty = (int)(pr.y / TS);
        const int fr = ((int)(windT * 5.f + (tx * 7 + ty * 3) * 0.7f) % ROCK_GRASS_FRAMES + ROCK_GRASS_FRAMES) % ROCK_GRASS_FRAMES;
        sprWG(A.frostSkirt[frostSkirtFor(objW)][fr], pr.x, pr.y + 2);
    };
    // ---- foot decor (art/foot_decor_art.hpp): the ground patch under a prop (BEFORE it is drawn) and the tufts, reeds, pebbles and stones over its foot (AFTER).
    // The theme follows the ground it stands on: swamp mud / sand drift / forest earth; rocks that already have their grass skirt keep it. Draw only, one slider.
    const bool footOn = world.tune.footDecor > 0.5f && interior < 0 && delve < 0;
    auto footThemeAt = [&](const Prop& pr, bool rock) -> int {
        if (!footOn) return -1;
        const int tx = std::min(MW - 1, std::max(0, (int)(pr.x / TS))), ty = std::min(MH - 1, std::max(0, (int)((pr.y - 1.f) / TS)));
        const uint8_t t = world.tile[ty][tx];
        if (rock && (t == T_GRASS || t == T_DARK || t == T_MOSS)) return -1;  // (the rock's own grass skirt)
        switch (world.mapId) {
            case B_SWAMP: return (t == T_MUD || t == T_GRASS || t == T_DARK || t == T_MOSS || t == T_DIRT || t == T_BANK) ? (int)fd::FT_SWAMP : -1;
            case B_DESERT: return (t == T_SAND || t == T_DUNE) ? (int)fd::FT_SAND : -1;
            case B_SNOW: return -1;
            default: return (t == T_GRASS || t == T_DARK || t == T_DIRT || t == T_LEAF || t == T_MOSS || t == T_NEEDLES || t == T_ROOTS || t == T_BANK) ? (int)fd::FT_FOREST : -1;
        }
    };
    auto footBack = [&](const Prop& pr, int th, int objW) {
        if (th < 0) return;
        const int tx = (int)(pr.x / TS), ty = (int)(pr.y / TS);
        const int cls = std::min(fd::classFor(objW), fd::builtClasses(th) - 1);
        sprWG(A.footBack[th][cls][((tx * 5 + ty * 3) & 1)], pr.x, pr.y + fd::BACK_DY);
    };
    auto footFront = [&](const Prop& pr, int th, int objW) {
        if (th < 0) return;
        const int tx = (int)(pr.x / TS), ty = (int)(pr.y / TS);
        const int cls = std::min(fd::classFor(objW), fd::builtClasses(th) - 1);
        const float t = th == fd::FT_RING ? timeAcc * 11.f : th == fd::FT_CRYSTAL ? timeAcc * 4.f : windT * 5.f;
        const int fr = ((int)(t + (tx * 7 + ty * 3) * 0.7f) % fd::FD_FRAMES + fd::FD_FRAMES) % fd::FD_FRAMES;
        sprWG(A.footFront[th][cls][((tx * 5 + ty * 3) & 1)][fr], pr.x, pr.y + fd::FRONT_DY);
    };
    // the foot of anything that is not a plant or a rock, on whatever natural ground it stands on (a fire's stone ring goes on any of it, snow and sand too)
    auto footNatural = [&](const Prop& pr) {
        if (!footOn) return false;
        const int tx = std::min(MW - 1, std::max(0, (int)(pr.x / TS))), ty = std::min(MH - 1, std::max(0, (int)((pr.y - 1.f) / TS)));
        const uint8_t t = world.tile[ty][tx];
        return t == T_GRASS || t == T_DARK || t == T_DIRT || t == T_SAND || t == T_DUNE || t == T_MUD || t == T_SNOW || t == T_SNOWP || t == T_LEAF || t == T_MOSS || t == T_NEEDLES || t == T_ROOTS || t == T_BANK;
    };
    // frosty tufts round a snowfield tree's roots (the spruce set for the pines and birches, the dead set for the dead spruces)
    auto frostRoots = [&](const Prop& pr, bool dead, float lean) {
        if (world.mapId != B_SNOW || interior >= 0 || delve >= 0) return;
        const int fr = ((int)(windT * SNOW_SPRUCE_FPS + pr.ph * GRASS_FRAMES / 6.2832f) % GRASS_FRAMES + GRASS_FRAMES) % GRASS_FRAMES;
        const Spr& g = dead ? A.snowGrassDead[fr] : A.snowGrass[fr];
        sprWG(g, pr.x, pr.y + 1, false, 1.f, lean);
    };
    for (auto& e : dl) {
        if (e.t == 14) { const WildSpr& w = swWild[e.i]; sprW(*w.s, w.x, w.y, w.flip, w.alpha); continue; }
        if (e.t == 13) {  // a bush the hunter stands behind: over him
            const FrontBush& fb = frontBush[e.i];
            auto put = [&](const Spr& sp, float a) {
                if (fb.squash) sprWSquash(sp, fb.x, fb.y, fb.sqx, fb.sqy, fb.sqr, a);
                else sprW(sp, fb.x, fb.y, false, a, fb.ang, true);
            };
            if (fb.under) put(*fb.under, fb.alpha);
            Uint8 tr, tg, tb;
            const bool bushTint = fb.s && fb.s->t && swGrassMod(world, tr, tg, tb);
            if (bushTint) SDL_SetTextureColorMod(fb.s->t, tr, tg, tb);
            if (fb.mainA > 0.f) put(*fb.s, fb.alpha * fb.mainA);
            if (bushTint) SDL_SetTextureColorMod(fb.s->t, 255, 255, 255);
            continue;
        }
        if (e.t == 0) {
            const Prop& pr = world.props[e.i];
            const int camSave = camX;
            const int rs = propRsId[e.i];
            if (rs >= 0) {
                const HState& hs = propSt[e.i];
                if (hs.gone || hs.fade > 0) {  // felled tree / broken rock, then a sprout while it grows back
                    const bool tree = RES[rs].cls == RCL_TREE;
                    if (tree) {  // every kind of tree leaves its own stump; the mirror image on every other tile
                        int sk = STUMP_OAK;
                        switch (pr.kind) {
                            case P_OAK0: case P_OAK1: {
                                const int ov = oakVariantFor((int)(pr.x / TS), (int)(pr.y / TS));
                                sk = ov == 3 ? STUMP_OLDOAK : ov == 4 ? STUMP_SAPLING : ov == 5 ? STUMP_DEADOAK : STUMP_OAK;
                            } break;
                            case P_PINE: sk = STUMP_PINE; break;
                            case P_PALM: sk = STUMP_PALM; break;
                            case P_SNOWPINE: sk = STUMP_SNOWPINE; break;
                            case P_DEADTREE0: case P_DEADTREE1: sk = STUMP_DEADSPRUCE; break;
                            case P_CYPRESS0: case P_CYPRESS1: sk = STUMP_CYPRESS; break;
                            case P_BARETREE: sk = snowBirchAt(pr.x, pr.y) ? STUMP_BIRCH : STUMP_SNOWDEAD; break;
                            case P_CACTUS0: case P_CACTUS1: sk = STUMP_CACTUS; break;
                            case P_LOG: sk = STUMP_LOG; break;
                            default: break;
                        }
                        sprW(A.treeStump[sk], pr.x, pr.y, (((int)(pr.x / TS) + (int)(pr.y / TS)) & 1) != 0);
                    } else {
                        if (isRockKind(pr.kind)) footBack(pr, footThemeAt(pr, true), rockClass(pr.kind) == 0 ? A.rockTiny[rockTheme()][0].w : rockClass(pr.kind) == 1 ? A.rockSmall[rockTheme()][0].w : A.rockLarge[rockTheme()][0].w);
                        const int rv = remainsVariant(pr.x, pr.y);
                        sprW(isRockKind(pr.kind) ? A.rockLeft[rockTheme()][rockClass(pr.kind)][rv] : (pr.kind == P_CRYSTAL ? A.crystalLeft[rv] : (pr.kind == P_ICESPIKE ? A.oreLeft[RN_ETERNALICE][rv] : A.R.rubble)), pr.x, pr.y);
                    }
                    if (!tree && rockClass(pr.kind) >= 1) pebblesAround(pr);  // the pebbles stay where the rock was
                    if (!tree && isRockKind(pr.kind)) {
                        grassAround(pr);
                        footFront(pr, footThemeAt(pr, true), rockClass(pr.kind) == 0 ? A.rockTiny[rockTheme()][0].w : rockClass(pr.kind) == 1 ? A.rockSmall[rockTheme()][0].w : A.rockLarge[rockTheme()][0].w);
                    }
                    if (tree && pr.kind == P_SNOWPINE)  // the frosty grass stays around the stump too
                        sprWG(A.snowGrass[((int)(windT * SNOW_SPRUCE_FPS + pr.ph * GRASS_FRAMES / 6.2832f) % GRASS_FRAMES + GRASS_FRAMES) % GRASS_FRAMES], pr.x, pr.y + 1);
                    if (tree && pr.kind == P_BARETREE) frostRoots(pr, !snowBirchAt(pr.x, pr.y), 0.f);  // ... and round a felled birch or dead spruce
                    if (tree && (pr.kind == P_OAK0 || pr.kind == P_OAK1 || pr.kind == P_PINE)) {  // the grass stays around the stump
                        const int gset = pr.kind == P_PINE ? GRASS_SPRUCE : OAK_VAR[oakVariantFor((int)(pr.x / TS), (int)(pr.y / TS))].grass;
                        if (!bareFloor(pr)) sprWG(A.treeGrass[gset][((int)(windT * OAK_FPS + pr.ph * GRASS_FRAMES / 6.2832f) % GRASS_FRAMES + GRASS_FRAMES) % GRASS_FRAMES], pr.x, pr.y + 1);
                    }
                    if (!hs.gone && tree) sprW(A.R.sprout, pr.x, pr.y - 2, false, 0.4f + 0.6f * (1.f - hs.fade / REGROW_FADE));
                    continue;
                }
                if (hs.shake > 0) camX -= (int)(sinf(timeAcc * 70.f) * hs.shake * 9.f);  // the tree shudders / the rock rattles when struck
            }
            switch (pr.kind) {
                case P_OAK0: case P_OAK1:
                    {
                        const int ov = oakVariantFor((int)(pr.x / TS), (int)(pr.y / TS));  // which look this tree has, fixed per tree
                        const int fr = ((int)(windT * OAK_FPS + pr.ph * OAK_FRAMES / 6.2832f) % OAK_FRAMES + OAK_FRAMES) % OAK_FRAMES;
                        sprWLean(A.oak[ov][fr], pr.x, pr.y + 1, windLean(A.oak[ov][fr]));
                        if (!bareFloor(pr)) sprWG(A.treeGrass[OAK_VAR[ov].grass][fr], pr.x, pr.y + 1, false, 1.f, windLean(A.treeGrass[OAK_VAR[ov].grass][fr]));  // the grass around the roots, drawn over the trunk
                    }
                    break;
                case P_PINE:
                    {
                        const int fr = ((int)(windT * PINE_FPS + pr.ph * PINE_FRAMES / 6.2832f) % PINE_FRAMES + PINE_FRAMES) % PINE_FRAMES;
                        sprWLean(A.pine[fr], pr.x, pr.y + 1, windLean(A.pine[fr]));
                        if (!bareFloor(pr)) sprWG(A.treeGrass[GRASS_SPRUCE][fr], pr.x, pr.y + 1, false, 1.f, windLean(A.treeGrass[GRASS_SPRUCE][fr]));  // the grass around the roots, drawn over the trunk
                    }
                    break;
                case P_ROCK0: case P_ROCK1: case P_BOULDER: case P_SANDBOULDER: case P_SANDROCK0: case P_SANDROCK1: case P_SNOWROCK:
                    {  // every biome's rocks are the same pictures in the biome's colours
                        const int rc = rockClass(pr.kind), look = rockLookOf(pr), th = rockTheme();
                        const Spr& rs2 = rc == 0 ? A.rockTiny[th][look] : rc == 1 ? A.rockSmall[th][look] : A.rockLarge[th][look];
                        const int fth = footThemeAt(pr, true);
                        footBack(pr, fth, rs2.w);
                        if (rc >= 1) pebblesAround(pr);
                        sprW(rs2, pr.x, pr.y);
                        grassAround(pr);
                        footFront(pr, fth, rs2.w);
                    }
                    break;
                case P_HUT: { const int ft = footThemeAt(pr, false); footBack(pr, ft, 60); sprW(A.hut, pr.x, pr.y); footFront(pr, ft, 60); } break;
                case P_FIRE: { const int ft = footNatural(pr) ? (int)fd::FT_RING : -1; footBack(pr, ft, A.fire[0].w); sprW(A.fire[(int)(timeAcc * 9) % 3], pr.x, pr.y); footFront(pr, ft, A.fire[0].w); } break;
                case P_CRATE: { const int ft = footThemeAt(pr, false); footBack(pr, ft, A.crate.w); sprW(A.crate, pr.x, pr.y); footFront(pr, ft, A.crate.w); } break;
                case P_BARREL: { const int ft = footThemeAt(pr, false); footBack(pr, ft, A.barrel.w); sprW(A.barrel, pr.x, pr.y); footFront(pr, ft, A.barrel.w); } break;
                case P_SIGN: { const int ft = footThemeAt(pr, false); footBack(pr, ft, 16); sprW(A.sign, pr.x, pr.y); footFront(pr, ft, 16); } break;
                // ---- the town
                case P_BLD0: case P_BLD1: case P_BLD2: case P_BLD3: case P_BLD4: case P_BLD5: {
                    const int bk = pr.kind - P_BLD0;
                    sprW(A.T.bld[bk], pr.x, pr.y);
                    drawTownAnims(A.T.anim[bk], A.T.bld[bk], pr.x, pr.y);  // the building's moving parts (gear, hides, hems, flowers, butterflies, barber pole, ...)
                } break;
                case P_TPROP: case P_TPOLE: case P_TBUNT: {  // the market and yard props (npcs/town_props_def.hpp)
                    const int id = tpIndex(pr.ph);
                    sprW(A.T.tprop[id], pr.x, pr.y);
                    drawTownAnims(A.T.tpAnim[id], A.T.tprop[id], pr.x, pr.y);
                    if (id == TP_NOTICE) {  // a marker bobs over the notice board while orders are open (green when the hunter can hand one in)
                        const int mk = boardMark();
                        if (mk) sprW(A.T.boardMark[mk - 1][((int)(timeAcc * 5.f)) & 3], pr.x, pr.y - 40.f - 1.5f - 1.5f * sinf(timeAcc * 3.2f));
                    }
                } break;
                case P_FURN: sprW(A.T.furn[std::max(0, std::min(FU_COUNT - 1, (int)pr.ph))], pr.x, pr.y); break;
                case P_LAMP: sprW(A.T.lamp, pr.x, pr.y); break;
                case P_FENCE: sprW(A.T.fence, pr.x, pr.y); break;
                case P_SNOWMAN: sprW(A.B.snowman[(int)pr.ph & 3], pr.x, pr.y); frostFoot(pr, A.B.snowman[0].w); break;
                case P_SNOWSIGN: { const Spr& ss = A.B.snowSign[std::max(0, std::min(3, (int)pr.ph))]; sprW(ss, pr.x, pr.y); frostFoot(pr, ss.w); } break;
                case P_SNOWLAMP: sprW(A.B.snowLamp, pr.x, pr.y); frostFoot(pr, A.B.snowLamp.w); break;
                case P_MTSIGN: sprW(A.B.mtSign[std::max(0, std::min(31, (int)pr.ph))], pr.x, pr.y); break;
                case P_MTCAIRN: sprW(A.B.mtCairn[pr.ph > 0.5f ? 1 : 0], pr.x, pr.y); break;
                case P_MTSUMMIT: sprW(A.B.mtSummit[pr.ph > 0.5f ? 1 : 0], pr.x, pr.y); break;
                case P_SNOWFENCE: sprW(A.B.snowFence, pr.x, pr.y); frostFoot(pr, A.B.snowFence.w); break;
                case P_SNOWCAMPFIRE: sprW(A.B.snowFire[((int)(timeAcc * 9) + (int)pr.ph) % 3], pr.x, pr.y); break;
                case P_SNOWTENT: sprW(A.B.snowTentSnowy, pr.x, pr.y); frostFoot(pr, A.B.snowTentSnowy.w); break;  // the snowfield's tents are the snow-covered ones; the regular tent is for the other biomes' camps
                case P_SNOWLOG: sprW(A.B.snowLog[((int)(pr.x / TS) * 5 + (int)(pr.y / TS) * 3) % 3], pr.x, pr.y); frostFoot(pr, A.B.snowLog[0].w); break;
                case P_LOOKOUT:
                    if (pr.ph > 0.5f) sprW(A.B.lookoutBare, pr.x, pr.y);  // (the mountains' Watchtower below the snow line: no snow on it)
                    else sprW(A.B.lookout, pr.x, pr.y), frostFoot(pr, A.B.lookout.w);
                    break;
                case P_FISHRACK: sprW(A.B.fishRack, pr.x, pr.y); frostFoot(pr, A.B.fishRack.w); break;
                case P_FIREWOOD: sprW(A.B.firewood, pr.x, pr.y); frostFoot(pr, A.B.firewood.w); break;
                case P_SNOWTENTOLD: sprW(A.B.tentOld[0], pr.x, pr.y); frostFoot(pr, A.B.tentOld[0].w); break;  // the snow-covered one: tentOld[1] (bare) is for the other biomes
                case P_SNOWASH: sprW(A.B.ashRing, pr.x, pr.y); break;
                case P_CAMPFIRE: {  // an abandoned camp's fire: a ring of cold logs until the hunter walks up and lights it
                    const int ci = (int)pr.ph;
                    const bool lit = ci >= 0 && ci < (int)world.camps.size() && world.camps[ci].lit;
                    sprW(lit ? A.campFire[((int)(timeAcc * 11.8f) + ci * 5) % CAMP_FIRE_FRAMES] : (world.mapId == B_SNOW ? A.campColdSnow : A.campCold), pr.x, pr.y);
                } break;
                case P_CAMPTENT: sprW(pr.ph > 0.5f ? A.B.snowTent : A.B.tentOld[1], pr.x, pr.y); break;  // the regular tent standing (ph 1) or the bare one come down (ph 0): the other biomes' camps (A.B.snowTent is the regular tent, whatever its name)
                case P_BENCH: sprW(A.T.bench, pr.x, pr.y); break;
                case P_PLANTER: sprW(A.T.planterBox, pr.x, pr.y); drawTownAnims(A.T.planterAnim, A.T.planterBox, pr.x, pr.y); break;
                case P_WELL: sprW(A.T.well, pr.x, pr.y); drawTownAnims(A.T.wellAnim, A.T.well, pr.x, pr.y); break;
                // ---- desert
                case P_CACTUS0: case P_CACTUS1: sprW(A.B.cactus[pr.kind - P_CACTUS0], pr.x, pr.y); break;
                case P_PALM:
                    footBack(pr, footThemeAt(pr, false), 14);
                    sprW(A.B.palm, pr.x, pr.y + 1, false, 1.f, sinf(windT * 0.9f + pr.ph) * 0.9f + windDir.x * wind * (0.5f + windGust) * 1.1f, true);  // (the palm turns on its foot, leaning downwind)
                    footFront(pr, footThemeAt(pr, false), 14);
                    break;
                case P_COLUMN: { const int ft = footThemeAt(pr, false); footBack(pr, ft, A.B.column.w); sprW(A.B.column, pr.x, pr.y); footFront(pr, ft, A.B.column.w); } break;
                case P_RUINWALL: { const int ft = footThemeAt(pr, false); footBack(pr, ft, A.B.ruinwall.w - 4); sprW(A.B.ruinwall, pr.x, pr.y); footFront(pr, ft, A.B.ruinwall.w - 4); } break;
                case P_ARCH: { const int ft = footThemeAt(pr, false); footBack(pr, ft, A.B.arch.w - 6); sprW(A.B.arch, pr.x, pr.y); footFront(pr, ft, A.B.arch.w - 6); } break;
                // ---- swamp
                case P_DEADTREE0: case P_DEADTREE1:
                    if (SWAMP_NEW_TREES && world.mapId == B_SWAMP) { const int ft = footThemeAt(pr, false); footBack(pr, ft, 18); sprW(A.snag[pr.kind - P_DEADTREE0][swAnimFrame(world, windT, pr.ph + pr.x * 0.013f)], pr.x, pr.y + 1); footFront(pr, ft, 18); break; }  // the swamp's dead tree is a drowned snag: its limbs and moss sway in the frames
                    {
                        const int fr = ((int)(windT * DEAD_SPRUCE_FPS + pr.ph * DEAD_SPRUCE_FRAMES / 6.2832f) % DEAD_SPRUCE_FRAMES + DEAD_SPRUCE_FRAMES) % DEAD_SPRUCE_FRAMES;
                        sprWLean(A.deadSpruce[fr], pr.x, pr.y + 1, windLean(A.deadSpruce[fr]), pr.kind == P_DEADTREE1);  // the second look is the mirror image
                    }
                    break;
                case P_CYPRESS0: case P_CYPRESS1: case P_ELDERCYPRESS:
                    {   // a bald cypress: the trunk stands still, only the moss swings (it is in the frames); the crown fades when the hunter walks under or behind it
                        const bool elder = pr.kind == P_ELDERCYPRESS;
                        const int sz = elder ? 0 : pr.kind - P_CYPRESS0, lk = elder ? 0 : cypressLook(pr.x, pr.y);
                        const int fr = ((int)(windT * CYPRESS_FPS + pr.ph * CYPRESS_FRAMES / 6.2832f) % CYPRESS_FRAMES + CYPRESS_FRAMES) % CYPRESS_FRAMES;
                        const Spr& cs = elder ? A.elder[fr] : A.cypress[sz][lk][fr];
                        static std::unordered_map<int, float> cypFade;
                        static unsigned cypGen = ~0u;
                        if (cypGen != world.genCount) { cypFade.clear(); cypGen = world.genCount; }
                        const int ci = (int)e.i;
                        float tgt = 1.f;
                        if (interior < 0 && !p.dead) {
                            const float dx = fabsf(p.pos.x - pr.x), dy = pr.y - p.pos.y;  // dy > 0: the hunter is behind the trunk (drawn before it)
                            const float halfW = cs.w * 0.5f * cs.sc, h = cs.ay * cs.sc;
                            if (dx < halfW * 0.85f && dy > -2.f && dy < h * 0.95f) tgt = 0.35f;
                        }
                        float& f = cypFade.emplace(ci, 1.f).first->second;
                        f += (tgt - f) * 0.14f;
                        if (fabsf(tgt - f) < 0.01f) f = tgt;
                        // standing in the murk the trunk's foot wears an olive ring, a thin line that breathes
                        if (!elder && swGround(world, (int)floorf(pr.x / TS), (int)floorf(pr.y / TS)) == 3) {
                            const int cx = (int)floorf(pr.x) - camX, cy = (int)floorf(pr.y) - camY;
                            const float br = 0.5f + 0.5f * sinf(timeAcc * 1.4f + pr.ph);
                            const int rx = (sz ? 9 : 13) + (int)(br * 1.5f), ry = (sz ? 3 : 4);
                            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                            SDL_SetRenderDrawColor(ren, 118, 134, 84, (Uint8)(70 + 40 * br));
                            int px0 = cx + rx, py0 = cy;
                            for (int k = 1; k <= 18; k++) {
                                const float a = k * 6.2832f / 18.f;
                                const int nx = cx + (int)lroundf(cosf(a) * rx), ny = cy + (int)lroundf(sinf(a) * ry);
                                if (k & 1) SDL_RenderDrawLine(ren, px0, py0, nx, ny);  // dashed
                                px0 = nx; py0 = ny;
                            }
                        }
                        sprW(cs, pr.x, pr.y + 1, false, f);
                    }
                    break;
                case P_LOG: { const int ft = footThemeAt(pr, false); footBack(pr, ft, A.B.log.w); sprW(A.B.log, pr.x, pr.y); footFront(pr, ft, A.B.log.w); } break;
                case P_STILTHUT: { const int ft = footThemeAt(pr, false); footBack(pr, ft, 50); sprW(A.stiltA[swAnimFrame(world, windT, pr.ph + pr.x * 0.013f)], pr.x, pr.y); footFront(pr, ft, 50); } break;
                case P_WITCHTREE: { const int ft = footThemeAt(pr, false); footBack(pr, ft, 30); sprW(A.witchA[swAnimFrame(world, windT, pr.ph + pr.x * 0.013f)], pr.x, pr.y); footFront(pr, ft, 30); } break;
                case P_GATORDEN: sprW(A.gatorDen[swAnimFrame(world, windT, pr.ph + pr.x * 0.013f)], pr.x, pr.y); break;
                case P_DROWNEDCHAPEL: sprW(A.chapel[swAnimFrame(world, windT, pr.ph + pr.x * 0.013f)], pr.x, pr.y); break;
                case P_TRAPPERSHED: sprW(A.trapperShed[swAnimFrame(world, windT, pr.ph + pr.x * 0.013f)], pr.x, pr.y); break;
                case P_WISPSTONE: sprW(A.wispStone[swAnimFrame(world, windT, pr.ph + pr.x * 0.013f)], pr.x, pr.y); break;
                case P_GLOWCAP: sprW(A.glowCap[(int)pr.ph & (GLOWCAP_LOOKS - 1)][swAnimFrame(world, windT, pr.x * 0.37f + pr.y * 0.11f)], pr.x, pr.y); break;
                case P_PUNT: sprW(A.punt[swAnimFrame(world, windT, pr.ph)], pr.x, pr.y); break;  // (it rides the water: the frames pitch it and bob it)
                case P_GRAVE:
                    {   // a swamp's stones are mossy and damp: a green-grey cast (the same slider as the grass tint)
                        const bool moss = world.mapId == B_SWAMP && world.tune.swampGrass >= 0.02f && A.B.grave.t;
                        if (moss) {
                            const float k = clampf(world.tune.swampGrass, 0.f, 1.f);
                            SDL_SetTextureColorMod(A.B.grave.t, (Uint8)(255.f - 58.f * k), (Uint8)(255.f - 22.f * k), (Uint8)(255.f - 70.f * k));
                        }
                        const int ft = footThemeAt(pr, false);
                        footBack(pr, ft, A.B.grave.w);
                        sprW(A.B.grave, pr.x, pr.y);
                        footFront(pr, ft, A.B.grave.w);
                        if (moss) SDL_SetTextureColorMod(A.B.grave.t, 255, 255, 255);
                    }
                    break;
                // ---- snow
                case P_SNOWPINE:
                    {
                        const int fr = ((int)(windT * SNOW_SPRUCE_FPS + pr.ph * SNOW_SPRUCE_FRAMES / 6.2832f) % SNOW_SPRUCE_FRAMES + SNOW_SPRUCE_FRAMES) % SNOW_SPRUCE_FRAMES;
                        sprWLean(A.snowSpruce[fr], pr.x, pr.y + 1, windLean(A.snowSpruce[fr]));
                        sprWG(A.snowGrass[fr % GRASS_FRAMES], pr.x, pr.y + 1, false, 1.f, windLean(A.snowGrass[fr % GRASS_FRAMES]));  // frosty grass around the roots, over the trunk
                    }
                    break;
                case P_BARETREE:
                    if (snowBirchLeafy(pr.x, pr.y)) {  // a leafy birch under snow: its sway is painted into its frames (the wind drives the pace)
                        sprW(A.B.leafyBirch[((int)(windT * LEAFY_BIRCH_FPS + pr.ph * LEAFY_BIRCH_FRAMES / 6.2832f) % LEAFY_BIRCH_FRAMES + LEAFY_BIRCH_FRAMES) % LEAFY_BIRCH_FRAMES], pr.x, pr.y + 1);
                        frostRoots(pr, false, 0.f);
                        break;
                    }
                    if (snowBirchAt(pr.x, pr.y)) {  // a birch: animated like the spruces (24 sway frames), the second look is the mirror image
                        const int fr = ((int)(windT * SNOW_BIRCH_FPS + pr.ph * SNOW_BIRCH_FRAMES / 6.2832f) % SNOW_BIRCH_FRAMES + SNOW_BIRCH_FRAMES) % SNOW_BIRCH_FRAMES;
                        sprWLean(A.snowBirch[fr], pr.x, pr.y + 1, windLean(A.snowBirch[fr]), snowBirchLook(pr.x, pr.y) == 1);
                        frostRoots(pr, false, 0.f);  // frosty tufts round the roots, drawn over the trunk
                        break;
                    }
                    {
                        const int fr = ((int)(windT * DEAD_SPRUCE_FPS + pr.ph * DEAD_SPRUCE_FRAMES / 6.2832f) % DEAD_SPRUCE_FRAMES + DEAD_SPRUCE_FRAMES) % DEAD_SPRUCE_FRAMES;
                        sprWLean(A.deadSpruce[fr], pr.x, pr.y + 1, windLean(A.deadSpruce[fr]), ((int)pr.x >> 4) & 1);  // mirrored on every other tile, so they differ
                        frostRoots(pr, true, windLean(A.snowGrassDead[fr % GRASS_FRAMES]));
                    }
                    break;
                case P_CRYSTAL: {
                    const int ft = footOn ? (int)fd::FT_CRYSTAL : -1;
                    footBack(pr, ft, A.B.crystal.w);
                    sprW(A.B.crystal, pr.x, pr.y);
                    footFront(pr, ft, A.B.crystal.w);
                    float tw = fmodf(timeAcc * 1.1f + pr.ph, 2.6f);
                    if (tw < 0.2f) fillRect((int)pr.x - camX + 1, (int)pr.y - camY - 18, 1, 3, RGBA(255, 255, 255, 230));
                    break;
                }
                case P_ICESPIKE: sprW(A.iceSpike[propRsId[e.i] >= 0 ? spikeStage(e.i) : (int)pr.ph % ICE_SPIKE_STAGES][((int)pr.ph / ICE_SPIKE_STAGES) & 1], pr.x, pr.y); break;
                case P_ICEHUT: sprW(A.B.icehut, pr.x, pr.y); frostFoot(pr, A.B.icehut.w); break;
                case P_CAIRN: sprW(A.B.cairn, pr.x, pr.y); frostFoot(pr, A.B.cairn.w); break;
                // ---- mountain
                case P_CAVE: sprW(A.B.cave, pr.x, pr.y); break;
                case P_STANDING: {
                    sprW(A.B.standing, pr.x, pr.y);
                    float pulse = 0.5f + 0.5f * sinf(timeAcc * 1.8f + pr.ph);
                    fillRect((int)pr.x - camX - 1, (int)pr.y - camY - 21, 3, 1, RGBA(127, 214, 232, (int)(120 + 120 * pulse)));
                    break;
                }
                case P_BSIGN0: case P_BSIGN1: case P_BSIGN2: case P_BSIGN3: sprW(A.B.bsign[pr.kind - P_BSIGN0], pr.x, pr.y); break;
                // ---- the mine and the frozen dungeon
                case P_HPORTAL: sprW(A.H.portal[((int)(timeAcc * 6.f)) & 3], pr.x, pr.y); break;
                case P_MINEGATE: sprW(A.D.mineGate, pr.x, pr.y); break;
                case P_FROSTGATE: sprW(A.D.frostGate, pr.x, pr.y); break;
                case P_BEAM: break;  // drawn over the heads (below)
                case P_MINECART: sprW(A.D.cart, pr.x, pr.y); break;
                case P_TORCH: sprW(A.D.torch[((int)(timeAcc * 8.f + pr.ph * 3.f)) % 3], pr.x, pr.y); break;
                case P_CAVECRYSTAL: sprW(A.D.crystalViolet[(int)pr.ph % 3], pr.x, pr.y); break;
                case P_ICECRYSTAL: { const RuinSet* u = ruinSet(); sprW(u ? u->crystal[(int)pr.ph % 3] : A.D.crystalIce[(int)pr.ph % 3], pr.x, pr.y); break; }
                case P_STATUE: { const RuinSet* u = ruinSet(); sprW(u ? u->statue[(int)pr.ph % 3] : A.D.statue[(int)pr.ph % 3], pr.x, pr.y); break; }
                case P_PILLAR: { const RuinSet* u = ruinSet(); sprW(u ? u->pillar : A.D.pillar, pr.x, pr.y); break; }
                case P_STAIRS: { const RuinSet* u = ruinSet(); sprW(u ? u->stairs[(int)pr.ph & 1] : A.D.stairs[(int)pr.ph & 1], pr.x, pr.y); break; }
                case P_EXIT: { const RuinSet* u = ruinSet(); sprW(u ? u->exitDoor : A.D.exitDoor[(int)pr.ph & 1], pr.x, pr.y); break; }
                case P_BOSSDOOR: { const RuinSet* u = ruinSet(); sprW(u ? u->bossDoor[pr.ph > 0.5f ? 1 : 0] : A.D.bossDoor[pr.ph > 0.5f ? 1 : 0], pr.x, pr.y); break; }
                case P_EQUIP: sprW(A.D.equip[(int)pr.ph & 3], pr.x, pr.y); break;
                case P_DEBRIS: sprW(A.D.debris[(int)pr.ph % 3], pr.x, pr.y); break;
                case P_SARCO: { const RuinSet* u = ruinSet(); sprW(u ? u->sarco : A.D.sarco, pr.x, pr.y); break; }
                case P_THRONE: { const RuinSet* u = ruinSet(); sprW(u ? u->throne : A.D.throne, pr.x, pr.y); break; }
                case P_BRAZIER: { const RuinSet* u = ruinSet(); const int bf = ((int)(timeAcc * 8.f + pr.ph * 2.f)) % 3; sprW(u ? u->brazier[bf] : A.D.brazier[bf], pr.x, pr.y); break; }
                case P_BONES: sprW(A.D.bones[(int)pr.ph & 1], pr.x, pr.y); break;
                case P_BANNER: { const RuinSet* u = ruinSet(); sprW(u ? u->banner : A.D.banner, pr.x, pr.y); break; }
                case P_ICICLE: { const RuinSet* u = ruinSet(); sprW(u ? u->stalac : A.D.icicles, pr.x, pr.y); break; }
            }
            camX = camSave;
        } else if (e.t == 9) {
            drawHsPiece(this->hs.pieces[e.i], e.j);
        } else if (e.t == 10) {
            drawHsCrop(this->hs.pieces[e.i]);
        } else if (e.t == 11) {
            drawHsAnimal(this->hs.animals[e.i]);
        } else if (e.t == 7) {
            drawMonster(mons[e.i]);
        } else if (e.t == 8) {
            drawDChest(dchests[e.i]);
        } else if (e.t == 5) {
            const Structure& st = structs[e.i];
            const V2 c = st.pos();
            if (st.kind == PL_CAMPFIRE) sprW(A.R.campfire[(int)(timeAcc * 9 + e.i) % 3], c.x, c.y);
            else sprW(A.R.chest, c.x, c.y);
        } else if (e.t == 1) {
            sprWG(A.keeper[((int)(timeAcc * 1.6f)) & 1], world.keeper.x, world.keeper.y, p.pos.x < world.keeper.x, 0.75f);
        } else if (e.t == 6) {
            const World::Npc& n = world.npcs[e.i];
            sprWG(A.T.npc[n.kind][((int)(timeAcc * 1.5f + e.i)) & 1], n.pos.x, n.pos.y, p.pos.x < n.pos.x, 0.75f);
        } else if (e.t == 12) {
            const Villager& v = villagers[e.i];
            sprWG(A.T.villager[v.look % 5][std::max(0, std::min(WALK_VIEWS - 1, v.view))][v.moving ? ((int)(v.animT * 8.f)) & 3 : 4], v.pos.x, v.pos.y, v.faceLeft, 0.75f);  // (frame 4: standing)
        } else if (e.t == 4) {
            sprWG(A.quester[elderMoving ? ((int)(elderAnimT * 5.f)) & 1 : ((int)(timeAcc * 1.3f)) & 1], world.questGiver.x, world.questGiver.y,
                  elderMoving ? elderFaceLeft : p.pos.x < world.questGiver.x, 0.75f);
        } else if (e.t == 2) {
            const FacingView fv = facingView(p.face8);
            HAnimal* mount = p.dead ? nullptr : riddenMount();
            int st = std::max(0, std::min((int)HS_COUNT - 1, p.anim.state));
            if (mount && (st == HS_WALK || st == HS_RUN)) st = HS_IDLE;  // the mount does the walking
            const int pose = std::min(p.anim.frame(), hunterPoseCount(st) - 1);
            const Spr& s = A.hunter[fv.view][st][pose];
            const bool fl = fv.mirror;
            float rise = 0.f;
            if (mount) {  // the mount is drawn under the rider, who sits up on its back
                if (ren) ensureRichBank(ren, A, mount->species, 0, mount->tier);
                const RichAnimal* rb = A.rich[mount->species].get();
                const AnimalClips* ac = animalClips(mount->species);
                if (rb && ac) {
                    const bool mv = mountMoving;
                    const int ms = mv ? AN_WALK : AN_IDLE;
                    const int mf = mv ? (int)(mountAnimT * 7.f) % std::max(1, ac->poses[ms]) : 0;
                    const Spr& msp = rb->s[2 * mount->tier][std::max(0, std::min((int)AV_VIEWS - 1, p.face8))][ms][std::min(mf, ac->poses[ms] - 1)];
                    if (msp.ok()) {
                        sprW(msp, p.pos.x, p.pos.y, false);
                        rise = std::max(6.f, std::min(44.f, 0.6f * msp.ay * msp.sc));  // the rider sits on the back, about 60% of the way up
                    }
                }
            }
            if (p.dead) {
                // stagger, sink to the knees, then topple over
                const float fall = clampf((p.deadT - 0.32f) / 0.22f, 0.f, 1.f);
                sprW(s, p.pos.x, p.pos.y, fl, 0.9f, (fl ? -90.0 : 90.0) * fall, true);
            } else {
                sprW(s, p.pos.x, p.pos.y - rise, fl);
                if (p.invuln > 0 && (((int)(timeAcc * 18)) & 1)) {
                    Spr f = s;
                    f.t = s.flash;
                    sprW(f, p.pos.x, p.pos.y - rise, fl, 0.55f);
                }
                drawHunterStatus(s, p.pos.x, p.pos.y - rise, fl);  // poison, frost, weakness and being held (game_status_fx.cpp)
                // a farm tool swinging at the soil: the hoe and sickle arc down like the axe, the can tips over the plot
                if (p.farmT > 0 && p.farmType >= 0 && p.farmType < HAND_SEED0 && p.tool[p.farmType] >= 0) {
                    const float f = clampf(1.f - p.farmT / FARM_SWING_T, 0.f, 1.f);
                    const bool left = p.farmAt.x < p.pos.x;
                    float ang;
                    if (p.farmType == TT_CAN) ang = 70.f * sinf(f * 3.14159f);                      // tip and back
                    else if (f < 0.8f) ang = -75.f + 125.f * (f / 0.8f) * (f / 0.8f);               // lift, then fall fast
                    else ang = 50.f - 35.f * (f - 0.8f) / 0.2f;                                     // rest on the soil, lift away
                    sprW(A.R.toolSwing[p.tool[p.farmType]], p.pos.x + (left ? -3 : 3), p.pos.y - 6, left, 1.f, left ? -ang : ang, true);
                }
                drawMelee();
                // weapon in hand while winding up
                if (p.charging && p.wpn(p.sel) > 0) {
                    float back = p.charge * 3.f;
                    V2 hp = p.pos + V2(0, -7) + p.aim * (6.f - back);
                    sprW(A.wpnWorld[p.sel], hp.x, hp.y, false, 1.f, atan2f(p.aim.y, p.aim.x) * 57.2958, true);
                }
                if (p.gathering) {
                    Animal* c = nearestCarcass(30);
                    if (c) {
                        float a = -50.f + sinf(timeAcc * 22.f) * 45.f;
                        sprW(A.wpnWorld[W_FLINT], c->pos.x + (p.pos.x < c->pos.x ? -5 : 5), c->pos.y - 7, false, 1.f, a + (p.pos.x < c->pos.x ? 0 : 180), true);
                    } else {
                        // swinging the axe / pickaxe at a tree, rock or ore: the tool arcs back and down once per swing
                        HTarget ht;
                        if (findHarvest(ht) && RES[ht.res].tool >= 0) {
                            int ti = -1;
                            if (bestTool(RES[ht.res].tool, &ti) > 0) {
                                const float f = clampf(p.gatherT / RES[ht.res].swing, 0.f, 1.f);
                                const float ease = f < 0.7f ? f / 0.7f * 0.35f : 0.35f + (f - 0.7f) / 0.3f * 0.65f;  // slow wind-up, fast strike
                                const bool left = ht.pos.x < p.pos.x;
                                float ang = -75.f + 125.f * ease;
                                if (p.impactT > 0) ang = 50.f - 35.f * (1.f - p.impactT / 0.16f);  // the tool rests on the target, then lifts as the hunter recovers
                                sprW(A.R.toolSwing[ti], p.pos.x + (left ? -3 : 3), p.pos.y - 6, left, 1.f, left ? -ang : ang, true);
                            }
                        }
                    }
                }
            }
        } else {
            Animal& a = animals[e.i];
            float spd = a.vel.len();
            const AnimalDef& D = ANIMAL[a.kind];
            float hop = (D.hop && spd > 1) ? fabsf(sinf(a.animT * 3.14159f * 2)) * 3.f : 0.f;
            if (a.st == AS_FEED && !a.dead) hop = fabsf(sinf(timeAcc * 4.f + a.animT)) * 1.2f;  // head-down bob
            hop += a.air + (a.air > 0 ? sinf(timeAcc * 3.f + a.animT) * 1.5f : 0.f);
            int fr = (a.st == AS_REST || a.st == AS_FEED) ? 0 : (spd > 1 ? ((int)a.animT) & 3 : 0);
            // species with a full animation set draw from their own bank (8 facings, six states); the rest use the walk cycle
            if (ren) ensureRichBank(ren, A, a.kind, a.variant, a.tier);  // (safety net: normally built when it spawned)
            const RichAnimal* rich = A.rich[a.kind].get();
            if (ren) ensureCrawlerBank(ren, A, a.kind, a.variant, a.tier);  // (safety net: normally built when it spawned)
            const CrawlerBank* crawlB = A.crawl[a.kind].get();
            const bool crawl = crawlB && crawlB->built[a.variant + 2 * a.tier];
            bool mirror = a.face < 0;
            const Spr* sp = &A.animal[a.kind][a.variant + 2 * a.tier][a.dead ? 4 : fr];
            const bool vertical = !animalClips(a.kind) && !crawl && (a.face8 == F_S || a.face8 == F_N) && A.animalNS[a.kind][a.variant + 2 * a.tier][0][0].ok();
            if (vertical) {  // the old crawler sprites: front and back views
                sp = &A.animalNS[a.kind][a.variant + 2 * a.tier][a.face8 == F_N][a.dead ? 4 : fr];
                mirror = false;
            } else if (!animalClips(a.kind) && !crawl) mirror = a.face8 == F_W || (a.face8 != F_E && a.face < 0);
            if (crawl) {  // the crawlers' own sets: four views (none a mirror), the pose from the animation state
                const AnimalClips* cc = crawlerClips(a.kind);
                const int st = std::max(0, std::min((int)AN_COUNT - 1, a.anim.state));
                sp = &crawlB->s[a.variant + 2 * a.tier][std::max(0, std::min(CV_VIEWS - 1, a.face8))][st][std::max(0, std::min(a.anim.frame(), cc->poses[st] - 1))];
                mirror = false;
                hop = 0.f;  // (the leap of a frog and the rise of a gator's walk are in the pictures)
            }
            if (a.boss > 0 && a.bossAct == BP_EXEC && a.bossMove == BM_AMBUSH)  // the burst out of the water: a rise and a fall over the whole execute step
                hop = sinf(3.14159f * std::max(0.f, std::min(1.f, 1.f - a.bossT / BMOVE[BM_AMBUSH].exec))) * 30.f;
            if (rich) {
                const AnimalClips* ac = animalClips(a.kind);
                const int st = std::max(0, std::min((int)AN_COUNT - 1, a.anim.state));
                sp = &rich->s[a.variant + 2 * a.tier][std::max(0, std::min((int)AV_VIEWS - 1, a.face8))][st][std::min(a.anim.frame(), ac->poses[st] - 1)];
                mirror = false;  // all eight directions are drawn, none is a mirror
                hop = (D.flags & BH_FLIES) ? a.air : 0.f;  // flyers keep their height; the wing beat is in the sprite
            }
            const Spr& s = *sp;
            if (a.tier == TR_LEGENDARY && !a.dead && !a.boss) {  // golden pulse so a legendary is easy to spot
                if (((int)(timeAcc * 6) + e.i) % 5 == 0)
                    fillRect((int)a.pos.x - camX + (int)(sinf(timeAcc * 5 + e.i) * 9), (int)a.pos.y - camY - (int)(a.bodyH * 2 + 4 + 5 * sinf(timeAcc * 7)), 2, 2, TIER[3].col);
            }
            if (a.tier == TR_RARE && !a.dead) {  // a rare one: a small blue glint that comes and goes above it, so it can be told from a common one from afar
                const int ph = ((int)(timeAcc * 2.5f) + e.i * 3) % 8;
                const int gx = (int)a.pos.x - camX + (e.i % 5) - 2, gy = (int)a.pos.y - camY - (int)(a.bodyH * 2 + 5);
                if (ph == 0) fillRect(gx, gy, 1, 3, TIER[2].col), fillRect(gx - 1, gy + 1, 3, 1, TIER[2].col);  // a little cross glint
                else if (ph == 1) fillRect(gx, gy + 1, 1, 1, TIER[2].col);
            }
            // an alligator in the murk lies low: only the eyes and the ridge of the back above the water, ringed; it surfaces (and splashes) when it hunts or is hurt
            float lurk = 0.f;
            if (a.kind == A_GATOR && !a.boss && !a.dead && world.tune.swampLurk > 0.01f && world.mapId == B_SWAMP) {
                const int gt = swGround(world, (int)floorf(a.pos.x / TS), (int)floorf(a.pos.y / TS));
                const bool still = a.st != AS_CHASE && a.st != AS_FLEE && a.flash <= 0.f && a.hpShow <= 0.f;
                const float tgtSub = (gt == 3 && still) ? 1.f : 0.f;
                if (a.sub > 0.5f && tgtSub < 0.5f) {  // up it comes: a splash of olive water and three rings
                    for (int k = 0; k < 12; k++)
                        parts.push_back({a.pos.x + brng.range(-8, 8), a.pos.y + brng.range(-3, 2), brng.range(0, 3), brng.range(-34, 34), brng.range(-14, 10), brng.range(40, 90), 0.7f, 0.7f, k % 3 ? HEX(0x8a9a5c) : HEX(0xc6cf9a), k % 4 == 0 ? 2 : 1, true});
                    for (int k = 0; k < 3; k++) ripples.push_back({a.pos.x, a.pos.y, -0.2f * k, 0.9f});
                }
                a.sub += (tgtSub - a.sub) * 0.1f;
                if (fabsf(tgtSub - a.sub) < 0.01f) a.sub = tgtSub;
                lurk = a.sub * world.tune.swampLurk;
            }
            if (a.boss > 0 && !a.dead) lurk = a.sub;  // the boss is under the water only in its own dive (game_boss.cpp): a.sub is set there
            const bool shaded = shadeBegin(s, a.pos.x, a.pos.y, 0.75f);  // sampled on the ground, not up in the air
            if (lurk > 0.02f) {
                const int cx = (int)floorf(a.pos.x) - camX, cy = (int)floorf(a.pos.y) - camY;
                const float top = s.ay * s.sc;                       // from the foot up to the top of the sprite
                const float sinkPx = a.boss > 0 ? 30.f : 7.f;  // (the boss is tall: sunk, only its plates, crown and eyes stay above the water)
                const int water = cy + 2 - (int)lroundf(sinkPx * lurk);  // the waterline climbs up the body as it sinks (the gator's body is about 12 px high: sunk, only the top 6 px stay dry)
                const SDL_Rect clip{cx - (int)(s.w * s.sc), cy - (int)(top) - 4, (int)(s.w * s.sc) * 2, std::max(1, water - (cy - (int)(top) - 4))};  // (everything above the waterline)
                if (a.boss > 0) {  // the sunk body: a long dark shape under the surface, murky at its edges
                    const int hw = (int)(s.w * s.sc * 0.36f);
                    for (int yy = -9; yy <= 9; yy++) {
                        const int w = (int)(hw * sqrtf(std::max(0.f, 1.f - (yy * yy) / 90.f)));
                        fillRect(cx - w, cy - 4 + yy, w * 2, 1, RGBA(16, 30, 22, (int)(110.f * lurk)));
                    }
                }
                SDL_RenderSetClipRect(ren, &clip);
                SDL_SetTextureColorMod(s.t, (Uint8)(255 - 70 * lurk), (Uint8)(255 - 40 * lurk), (Uint8)(255 - 80 * lurk));  // algae-dark with the water on it
                sprW(s, a.pos.x, a.pos.y - hop, mirror);
                SDL_SetTextureColorMod(s.t, 255, 255, 255);
                SDL_RenderSetClipRect(ren, nullptr);
                if (a.boss > 0 && lurk > 0.5f && (a.face8 == F_E || a.face8 == F_W)) {  // the eyes burn on the surface: a halo that breathes, a bright core
                    const int sg = a.face8 == F_W ? -1 : 1;
                    const int ex = cx + sg * 39, ey = cy - 32;
                    const float pl = 0.5f + 0.5f * sinf(timeAcc * 5.f);
                    fillRect(ex - 4, ey - 3, 9, 7, RGBA(255, 160, 30, (int)((26 + 30 * pl) * lurk)));
                    fillRect(ex - 2, ey - 2, 5, 4, RGBA(255, 190, 60, (int)((70 + 50 * pl) * lurk)));
                    fillRect(ex - 1, ey - 1, 2, 2, RGBA(255, 238, 160, 235));
                }
                // the ring round the body and a thin lit line on the water at its edge
                const int rx = (int)(s.w * s.sc * 0.42f), ry = 3 + (int)(lurk * 1.5f);
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                const float br = 0.5f + 0.5f * sinf(timeAcc * 1.7f + e.i);
                SDL_SetRenderDrawColor(ren, 150, 168, 104, (Uint8)((60 + 45 * br) * lurk));
                int px0 = cx + rx, py0 = water;
                for (int k = 1; k <= 24; k++) {
                    const float ang = k * 6.2832f / 24.f;
                    const int nx = cx + (int)lroundf(cosf(ang) * rx), ny = water + (int)lroundf(sinf(ang) * ry);
                    if (k & 1) SDL_RenderDrawLine(ren, px0, py0, nx, ny);
                    px0 = nx; py0 = ny;
                }
            } else
                sprW(s, a.pos.x, a.pos.y - hop, mirror);
            if (shaded) shadeEnd(s);
            if (a.flash > 0) {
                Spr f = s;
                f.t = s.flash;
                sprW(f, a.pos.x, a.pos.y - hop, mirror, a.flash / 0.16f * 0.85f);
            }
            if (a.boss && a.bossEnr && !a.dead) {  // enraged: a slow red pulse over the whole body
                Spr f = s;
                f.t = s.flash;
                SDL_SetTextureColorMod(s.flash, 255, 70, 40);
                sprW(f, a.pos.x, a.pos.y - hop, mirror, 0.10f + 0.12f * (0.5f + 0.5f * sinf(timeAcc * 6.f)));
                SDL_SetTextureColorMod(s.flash, 255, 255, 255);
            }
            if (a.boss > 0 && a.bossAct == BP_EXEC && a.bossMove == BM_AMBUSH && !a.dead) {  // the water thrown up by the burst: a column that shoots up and falls apart
                const float el = BMOVE[BM_AMBUSH].exec - a.bossT;
                if (el < 0.4f) {
                    const int ccx = (int)a.pos.x - camX, ccy = (int)a.pos.y - camY;
                    const float up = std::min(1.f, el / 0.1f), fade = 1.f - el / 0.4f;
                    const int Hc = (int)(58.f * up), W0 = (int)(46.f * (1.f - 0.4f * el / 0.4f));
                    for (int i = 0; i < Hc; i++) {
                        const float t = (float)i / std::max(1, Hc);
                        const int w = (int)(W0 * (1.f - t * 0.75f) * (0.85f + 0.15f * sinf(timeAcc * 50.f + i * 0.7f)));
                        fillRect(ccx - w / 2, ccy - 4 - i, w, 1, RGBA(214, 228, 190, (int)(120.f * fade * (1.f - t * 0.6f))));
                        fillRect(ccx - w / 2, ccy - 4 - i, 2, 1, RGBA(244, 250, 232, (int)(200.f * fade)));
                        fillRect(ccx + w / 2 - 2, ccy - 4 - i, 2, 1, RGBA(244, 250, 232, (int)(200.f * fade)));
                    }
                }
            }
            if (a.st == AS_REST && !a.dead && ((int)(timeAcc * 1.5f) & 1))
                text((int)a.pos.x - camX + 4, (int)a.pos.y - camY - (int)(a.bodyH * 2 + 6), "Z", C_DIM, 1, true);
            drawAnimalStatus(a, s, a.pos.y - hop, mirror);  // stun: circling stars. fear: a shiver and sweat. poison: a green pulse and bubbles (game_status_fx.cpp)
            if (a.hpShow > 0 && !a.dead && !a.boss) {  // (a boss has its own bar and name at the top of the screen)
                int bx = (int)a.pos.x - camX - 9, by = (int)a.pos.y - camY - (int)(a.bodyH * 2 + D.hpBarY + a.air);
                bar(bx, by, 18, 2, (float)a.hp / a.maxhp, HEX(0xd8443f), HEX(0x3a1a18));
                if (a.tier > 0) textC((int)a.pos.x - camX, by - 7, animalName(a.kind, a.tier), TIER[a.tier].col, 1, true);
            }
        }
    }

    if (delve >= 0) {  // support beams over the corridors: the hunter walks under them
        for (auto it = std::lower_bound(world.props.begin(), world.props.end(), camY - 20.f, yLess); it != world.props.end() && it->y <= camY + LH + 90; ++it)
            if (it->kind == P_BEAM && it->x > camX - 60 && it->x < camX + LW + 60) sprW(it->ph < 0.5f ? A.D.beamArch : A.D.beamSide, it->x, it->y);
        drawDelveOverlay();
    }
    drawHsRoofs();
    drawHsOverlay();
    drawPlaceGhost();
    // projectiles
    for (auto& pr : projs) {
        float ang = (pr.angle + pr.spin * (pr.travelled / pr.speed)) * 57.2958;
        sprW(pr.ammo >= 0 ? A.ammoWorld[pr.ammo] : A.wpnWorld[pr.wpn], pr.pos.x, pr.pos.y, false, 1.f, ang, true);
        if (pr.crit) fillRect((int)pr.pos.x - camX, (int)pr.pos.y - camY, 1, 1, RGBA(255, 200, 80, 220));
    }
    // rings spreading over the water (a diving seal): a flattened circle that widens and fades
    for (const Ripple& r : ripples) {
        if (r.t <= 0.f) continue;
        const float k = r.t / r.max, rad = (6.f + 20.f * k) * r.scale;
        const int np = 32 * std::max(1, (int)(r.scale + 0.5f));  // (a wide ring needs more points to stay a ring)
        const bool murky = r.murk || world.tileAt(r.x, r.y) == T_MURK;  // the swamp's water is green-brown: its rings are pale olive, not clear blue
        const u32 c = murky ? RGBA(176, 196, 140, (int)(200.f * (1.f - k))) : RGBA(70, 140, 200, (int)(235.f * (1.f - k)));  // a blue ring on the ice, fading as it spreads
        for (int i = 0; i < np; i++) {
            const float ang = i * 6.2832f / np;
            fillRect((int)(r.x + cosf(ang) * rad - camX), (int)(r.y + sinf(ang) * rad * 0.5f - camY), 1, 1, c);
        for (int i = 0; i < np; i += 2) {  // (a lighter inner edge, so it reads as a wave)
            const float ang = i * 6.2832f / np;
            fillRect((int)(r.x + cosf(ang) * (rad - 1.f) - camX), (int)(r.y + sinf(ang) * (rad - 1.f) * 0.5f - camY), 1, 1, murky ? RGBA(222, 232, 190, (int)(130.f * (1.f - k))) : RGBA(232, 246, 255, (int)(170.f * (1.f - k))));
        }
        }
    }
    // particles
    for (auto& q : parts) {
        float a = clampf(q.life / q.max, 0, 1);
        u32 c = withA(q.col, (int)(255 * std::min(1.f, a * 2.f)));
        // at half-pixel steps with hi-res on, so a slow particle glides instead of stepping a whole logical pixel at a time
        fillRectF(floorf((q.x - camX) * LS) / LS, floorf((q.y - q.z - camY) * LS) / LS, q.size * fineK(), q.size * fineK(), c);
    }
    for (auto& q : smoke) {  // chimney and campfire smoke: a small puff that swells as it rises and fades out, with a darker underside
        const float k = 1.f - clampf(q.life / q.max, 0.f, 1.f);
        const int n = 3 + (int)(k * (q.size - 2.001f));
        const int a = (int)(215.f * std::min(1.f, k * 24.f) * (1.f - k * k * k));
        if (a < 6) continue;
        const int sx = (int)(q.x - camX) - n / 2, sy = (int)(q.y - q.z - camY) - n / 2;
        // grey, darker than the snow behind it (a white puff is lost on the white ground): a lit top edge, a shaded underside
        fillRect(sx + 1, sy, n - 2, n, RGBA(116, 126, 152, a));
        fillRect(sx, sy + 1, n, n - 2, RGBA(116, 126, 152, a));
        fillRect(sx + 1, sy + n - 1, n - 2, 1, RGBA(78, 88, 114, a));
        fillRect(sx + 1, sy, n - 2, 1, RGBA(170, 180, 202, a * 4 / 5));
    }
    for (auto& q : spin) {  // spindrift and pine puffs: a speck, and its faint shadow on the snow below so it shows against the white ground
        const float f = std::min(1.f, clampf(q.life / q.max, 0, 1) * 2.f);
        if (q.z > 2.f) fillRect((int)(q.x - camX), (int)(q.y - camY) + 1, q.size, 1, RGBA(112, 138, 180, (int)(95 * f)));
        fillRect((int)(q.x - camX), (int)(q.y - q.z - camY), q.size, q.size, withA(q.col, (int)(225 * f)));
    }

    drawSwampBats();  // (before the darkness, so the lamps and glowing things light them)
    drawForestCrowns();  // the sun's coins, faint, on the home forest's crowns (also before the darkness)
    // ---- lighting: darkness with pools of light, dusk and dawn colour, glows, lightning (game_light.cpp; the delves have their own darkness)
    if (delve >= 0) drawDelveDark();
    else drawLighting(night);
    if (interior < 0 && delve < 0) drawBiomeFx();
    drawForestAir();  // the home forest's mist, shafts of light and canopy vignette
    float night2 = delve >= 0 ? 1.f : (p.nightT > 0 ? night * 0.3f : night);
    // fireflies at night / pollen by day
    // (none in the desert or the snow: it is too dry / too cold for them)
    float flyW = bw[B_HOME] + bw[B_SWAMP] + bw[B_MOUNTAIN] * 0.4f;
    for (auto& f : flies) {
        if (interior >= 0 || delve >= 0) break;
        if (night2 > 0.25f) {
            float b = (0.5f + 0.5f * sinf(timeAcc * 3.f * f.sp + f.ph)) * flyW;
            if (b < 0.02f) continue;
            sprS(A.glowCool, (int)f.x, (int)f.y, false, b * night2);
            fillRect((int)f.x, (int)f.y, 1, 1, RGBA(255, 255, 200, (int)(255 * b)));
        } else if (night2 < 0.15f && f.ph < 2.2f && flyW > 0.5f) {
            fillRect((int)f.x, (int)f.y, 1, 1, RGBA(255, 255, 255, 120));
        }
    }
    // the Wisp Glade (swamp): its toadstools glow and a few wisps drift round the stone, shying from the hunter. Drawn after the darkness, additive, so they shine at night
    // and are only a faint shimmer by day
    if (world.gladeX >= 0.f && interior < 0 && delve < 0 && bw[B_SWAMP] > 0.5f) {
        const float gk = 0.3f + 0.7f * night2;
        if (fabsf(world.gladeX - (camX + LW * 0.5f)) < LW * 0.5f + 80.f && fabsf(world.gladeY - (camY + LH * 0.5f)) < LH * 0.5f + 80.f) {
            for (const Lantern& gc : world.glowCaps)
                sprW(A.glowWisp, gc.x, gc.y, false, gk * (0.7f + 0.3f * sinf(timeAcc * 1.7f + gc.x * 0.37f)));
            sprW(A.glowWisp, world.gladeX, world.gladeY + 6.f - 12.f * SW_STONE_K, false, gk * 0.9f * (0.75f + 0.25f * sinf(timeAcc * 1.1f)));  // the rune on the stone
            for (int w = 0; w < 7; w++) {
                auto at = [&](float t, float& wx, float& wy) {
                    const float ang = t * (0.35f + 0.07f * w) + w * 0.9f, rad = (34.f + 26.f * sinf(t * 0.37f + w * 1.7f)) * (0.55f + 0.45f * SW_STONE_K);
                    wx = world.gladeX + cosf(ang) * rad * 1.35f;
                    wy = world.gladeY + 6.f - 20.f * SW_STONE_K + sinf(ang * 0.8f) * rad * 0.7f - 10.f * (0.55f + 0.45f * SW_STONE_K) * sinf(t * 0.9f + w);
                    const float dx = wx - p.pos.x, dy = wy - (p.pos.y - 6.f), d = hypotf(dx, dy);
                    if (d < 60.f && d > 0.01f) { wx += dx / d * (60.f - d) * 0.9f; wy += dy / d * (60.f - d) * 0.9f; }  // they shy away from the hunter
                };
                float x, y;
                for (int k = 4; k >= 1; k--) {  // the trail: fading dots over the last half second
                    at(timeAcc - 0.1f * k, x, y);
                    fillRect((int)x - camX, (int)y - camY, 1, 1, RGBA(160, 245, 225, (int)(110.f * gk * (1.f - k / 5.f))));
                }
                at(timeAcc, x, y);
                const float pul = 0.7f + 0.3f * sinf(timeAcc * 2.3f + w * 2.f);
                sprW(A.glowWisp, x, y, false, gk * pul);
                fillRect((int)x - camX - 1, (int)y - camY - 1, 2, 2, RGBA(235, 255, 248, (int)(255.f * std::min(1.f, gk * 1.1f))));
            }
        }
    }
    drawCompanion();
    drawParked();
    drawFishing();
    drawSkyFx(night2);  // aurora, shimmer, wisps, rain
    sprS(A.vignette, 0, 0);
    drawStatusEdges();  // the hunter's poison, frost and weakness tint the edge of the screen
    drawPostFx(night2);  // bloom and tilt-shift (before the floating texts and the HUD, so those stay sharp)

    // floating texts
    for (auto& f : ftexts) {
        float k = f.t / f.life;
        float a = k > 0.7f ? 1.f - (k - 0.7f) / 0.3f : 1.f;
        int w = textW(f.s);
        textOutlined((int)f.p.x - camX - w / 2, (int)f.p.y - camY, f.s, f.col, a);
    }
}
