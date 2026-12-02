// game_render_world.cpp - drawing the world: ground, props, animals, the hunter, weather and light.
#include <cstdio>
#include "core/game.hpp"
#include "core/logic_util.hpp"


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
        case T_ICE: return BL_ICE;  // never grows over anything (lowest priority, no texture of its own to grow), only receives the snow round a lake
        default: return -1;
    }
}
// draws, over tile (tx, ty), the texture of every neighbouring ground type of a higher priority, grown a few pixels into it
void Game::blendEdges(int tx, int ty, int sx, int sy, int cls, uint32_t h) {
    static const int DX[8] = {0, 1, 0, -1, 1, 1, -1, -1}, DY[8] = {-1, 0, 1, 0, -1, 1, 1, -1};  // N E S W NE SE SW NW
    int nc[8], present = 0;
    for (int d = 0; d < 8; d++) {
        const int nx = tx + DX[d], ny = ty + DY[d];
        nc[d] = (nx >= 0 && ny >= 0 && nx < MW && ny < MH) ? blendClass(world.tile[ny][nx]) : -1;
        if (nc[d] >= 0 && BLEND_PRIO[nc[d]] > BLEND_PRIO[cls]) present |= 1 << nc[d];
    }
    if (s_snowEdges && (cls == BL_SNOW || cls == BL_SNOWP)) present &= ~((1 << BL_SNOW) | (1 << BL_SNOWP));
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
        if (const Spr* s = A.blend.get(ren, c, (int)(h % 7), cfg, (int)((h >> 5) & 3))) sprS(*s, sx, sy);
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

void Game::renderWorld(bool) {
    if (world.mapId == B_SNOW && snowDetSeed != world.seed) { freeSnowDetail(); snowDetSeed = world.seed; }  // another world: the baked drifts and faces are no use
    const float snowDl = daylight();
    s_dunesAreSand = world.mapId == B_DESERT && (world.genOff & GEN_V2_DESERT) != 0;
    s_desertStone = world.mapId == B_DESERT;
    const bool desDet = world.mapId == B_DESERT && interior < 0 && delve < 0 && (world.genOff & GEN_V2_DESERT) && world.tune.desertDetail > 0.01f;
    const float desDl = snowDl;
    s_desertEdges = desDet && world.tune.desertDetail > 0.9f;
    const bool snowDet = world.mapId == B_SNOW && interior < 0 && delve < 0 && (world.genOff & GEN_V2_SNOW) && world.tune.snowDetail > 0.01f;
    const bool snowTone = snowDet && world.tune.snowDetail > 0.9f;
    s_snowEdges = snowTone;
    int tx0 = std::max(0, camX / TS), ty0 = std::max(0, camY / TS);
    int tx1 = std::min(MW - 1, (camX + LW) / TS), ty1 = std::min(MH - 1, (camY + LH) / TS);
    if (desDet) {  // the desert's baked ground detail: a cold cache (a new map, seed or setting) is baked at once, as the map opens; after that, two chunks a frame, the ones in
                   // view first and then a ring round the view, so a walk finds the next chunks already done and no frame stalls on a bake
        desBudget = (desDetTex.empty() || desDetGen != world.genCount) ? 1000 : 2;
        const int cx0 = tx0 >> 3, cx1 = tx1 >> 3, cy0 = ty0 >> 3, cy1 = ty1 >> 3;
        for (int ring = 0; ring <= 1 && desBudget > 0; ring++)
            for (int cy = std::max(0, cy0 - ring); cy <= std::min((MH - 1) >> 3, cy1 + ring) && desBudget > 0; cy++)
                for (int cx = std::max(0, cx0 - ring); cx <= std::min((MW - 1) >> 3, cx1 + ring) && desBudget > 0; cx++)
                    if (ring == 0 || cx < cx0 || cx > cx1 || cy < cy0 || cy > cy1) desertDetailChunk(cx, cy);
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
                    sprS(A.grassT[shade][(h >> 3) % GRASS_VARIANTS], sx, sy);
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
                    if (world.tile[ty][tx] == T_SAND) sprS(A.B.sand[h % 4], sx, sy);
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
                        if (SDL_Texture* mt = mesaSurfaceChunk(tx >> 3, ty >> 3)) {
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
                    if (world.mapId == B_DESERT && world.plat[ty][tx] != 1) {  // a mesa's ramp, the fan of talus at its foot, and the floor of a canyon between mesa walls
                        bool near = mesaRamp(tx, ty) || world.slotFloor(tx, ty);
                        for (int k = 1; k <= 2 && !near; k++)
                            for (int dx = -1; dx <= 1 && !near; dx++)
                                near = ty >= k && tx + dx >= 0 && tx + dx < MW && mesaRamp(tx + dx, ty - k);
                        if (near)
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
                case T_COBBLE: sprS(A.T.cobble[h % 3], sx, sy); break;
                case T_VOID: break;  // outside the room: the canvas is cleared to black first
                // ---- the delves (sprites_delve.hpp)
                case T_CFLOOR: sprS(A.D.cfloor[h % 4], sx, sy); break;
                case T_IFLOOR: sprS(A.D.ifloor[h % 4], sx, sy); break;
                case T_BRICK: sprS(A.D.brick[h % 3], sx, sy); break;
                case T_CARPET: sprS(A.D.carpet[(tx + ty) & 1], sx, sy); break;
                case T_RAIL:
                    sprS(A.D.cfloor[h % 4], sx, sy);
                    sprS(A.D.rail[(world.tileIs(tx, ty - 1, T_RAIL) || world.tileIs(tx, ty + 1, T_RAIL)) ? 1 : 0], sx, sy);
                    break;
                case T_CWALL: case T_IWALL: {
                    const uint8_t below = ty + 1 < MH ? world.tile[ty + 1][tx] : (uint8_t)T_VOID;
                    const bool face = below != T_CWALL && below != T_IWALL && below != T_VOID;  // the wall seen from the front where floor lies below it
                    if (world.tile[ty][tx] == T_CWALL) sprS(face ? A.D.cwallFace[h % 3] : A.D.cwallTop[h % 3], sx, sy);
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
                    sprS(A.B.cliff[h % 3], sx, sy);
                    if (!world.tileIs(tx, ty - 1, T_CLIFF)) fillRect(sx, sy, TS, 2, HEX(0x9b9eb2));
                    if (!world.tileIs(tx, ty + 1, T_CLIFF)) fillRect(sx, sy + TS - 3, TS, 3, HEX(0x2c2d3a));
                    break;
                }
                case T_WATER: case T_LAKE_MID: case T_LAKE_SHALLOW: waterTile(tx, ty, sx, sy); break;
            }
            if (const int bc = blendClass(world.tile[ty][tx]); bc >= 0) blendEdges(tx, ty, sx, sy, bc, h);  // soft borders (tile_edges.hpp)
            bankOverlay(tx, ty, sx, sy);
            if (ty > 0 && !world.solid[ty][tx]) {  // ground standing higher than the tile below it: its face shows along the top of that tile
                const int rk = tileRank(world.tile[ty][tx]), upRk = tileRank(world.tile[ty - 1][tx]);
                const bool desertStoneEdge = s_desertEdges && world.tile[ty - 1][tx] == T_STONE && (world.tile[ty][tx] == T_SAND || world.tile[ty][tx] == T_DUNE);  // (the baked detail draws that edge)
                if (rk >= 0 && upRk > rk && !desertStoneEdge) sprS(A.lip[tileLipStyle(world.tile[ty - 1][tx])][(tx * 7 + ty * 3) & 3], sx, sy);
            }
            if (wet > 0.02f && wetGroundTile(world.tile[ty][tx])) fillRect(sx, sy, TS, TS, RGBA(24, 34, 56, (int)(55 * wet)));  // rain-soaked ground is darker
        }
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
                if (bt == B_SNOW) {
                    const float k = bushSnowK((size_t)(it - world.decor.begin()));
                    if (k < 1.f) under = &A.B.snowBushBare[bv], mainA = k;
                }
                break;
            }
            case D_DRYBUSH: s = &A.B.drybush; swayAmt = 3.f; bushy = true; break;
            case D_SKULL: s = &A.B.skull; sway = false; break;
            case D_DROCK0: case D_DROCK1: case D_DROCK2: case D_DROCK3: s = &A.desertDecor[d.kind - D_DROCK0]; sway = false; break;
            case D_SANDTUFT: s = &A.B.sandtuft; swayAmt = 1.5f; break;  // the agave: stiff leaves, so only a hint of sway
            case D_REEDS0: case D_REEDS1: s = &A.B.reeds[d.kind - D_REEDS0]; swayAmt = 4.f; break;
            case D_LILY: s = &A.B.lily; sway = false; break;
            case D_BUBBLES: s = &A.B.bubbles; sway = false; alpha = fmaxf(0.f, sinf(timeAcc * 1.3f + d.ph * 3.f)) * 0.9f + 0.1f; break;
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
        if (under) putBush(*under, alpha);
        if (mainA > 0.f) putBush(*s, alpha * mainA);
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
        sprW(om >= 0 ? A.oreRock[om][world.isDelve() ? B_MOUNTAIN : rockTheme()] : n.kind >= RN_VOIDSTONE ? A.D.node[5 + n.kind - RN_VOIDSTONE] : n.kind >= RN_BERRY ? A.H.node[n.kind - RN_BERRY] : n.kind >= RN_COAL ? A.D.node[n.kind - RN_COAL] : A.B.node[n.kind], n.x + shk, n.y, false, std::max(0.25f, grow), plant ? sinf(timeAcc * 1.6f + n.ph) * 3.f : 0.f, true);
        float g = fmodf(timeAcc * 0.9f + n.ph, 3.2f);
        if (hs.fade <= 0 && g < 0.22f) {
            int gx = (int)n.x - camX + 4, gy = (int)n.y - camY - 12;
            fillRect(gx, gy - 1, 1, 3, RGBA(255, 255, 255, 220));
            fillRect(gx - 1, gy, 3, 1, RGBA(255, 255, 255, 220));
        }
    }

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
    std::sort(dl.begin(), dl.end(), [](const DL& a, const DL& b) { return a.y < b.y; });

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
    // frosty tufts round a snowfield tree's roots (the spruce set for the pines and birches, the dead set for the dead spruces)
    auto frostRoots = [&](const Prop& pr, bool dead, float lean) {
        if (world.mapId != B_SNOW || interior >= 0 || delve >= 0) return;
        const int fr = ((int)(windT * SNOW_SPRUCE_FPS + pr.ph * GRASS_FRAMES / 6.2832f) % GRASS_FRAMES + GRASS_FRAMES) % GRASS_FRAMES;
        const Spr& g = dead ? A.snowGrassDead[fr] : A.snowGrass[fr];
        sprWG(g, pr.x, pr.y + 1, false, 1.f, lean);
    };
    for (auto& e : dl) {
        if (e.t == 13) {  // a bush the hunter stands behind: over him
            const FrontBush& fb = frontBush[e.i];
            auto put = [&](const Spr& sp, float a) {
                if (fb.squash) sprWSquash(sp, fb.x, fb.y, fb.sqx, fb.sqy, fb.sqr, a);
                else sprW(sp, fb.x, fb.y, false, a, fb.ang, true);
            };
            if (fb.under) put(*fb.under, fb.alpha);
            if (fb.mainA > 0.f) put(*fb.s, fb.alpha * fb.mainA);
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
                            case P_BARETREE: sk = snowBirchAt(pr.x, pr.y) ? STUMP_BIRCH : STUMP_SNOWDEAD; break;
                            case P_CACTUS0: case P_CACTUS1: sk = STUMP_CACTUS; break;
                            case P_LOG: sk = STUMP_LOG; break;
                            default: break;
                        }
                        sprW(A.treeStump[sk], pr.x, pr.y, (((int)(pr.x / TS) + (int)(pr.y / TS)) & 1) != 0);
                    } else {
                        const int rv = remainsVariant(pr.x, pr.y);
                        sprW(isRockKind(pr.kind) ? A.rockLeft[rockTheme()][rockClass(pr.kind)][rv] : (pr.kind == P_CRYSTAL ? A.crystalLeft[rv] : (pr.kind == P_ICESPIKE ? A.oreLeft[RN_ETERNALICE][rv] : A.R.rubble)), pr.x, pr.y);
                    }
                    if (!tree && rockClass(pr.kind) >= 1) pebblesAround(pr);  // the pebbles stay where the rock was
                    if (!tree && isRockKind(pr.kind)) grassAround(pr);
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
                        if (rc >= 1) pebblesAround(pr);
                        sprW(rc == 0 ? A.rockTiny[th][look] : rc == 1 ? A.rockSmall[th][look] : A.rockLarge[th][look], pr.x, pr.y);
                        grassAround(pr);
                    }
                    break;
                case P_HUT: sprW(A.hut, pr.x, pr.y); break;
                case P_FIRE: sprW(A.fire[(int)(timeAcc * 9) % 3], pr.x, pr.y); break;
                case P_CRATE: sprW(A.crate, pr.x, pr.y); break;
                case P_BARREL: sprW(A.barrel, pr.x, pr.y); break;
                case P_SIGN: sprW(A.sign, pr.x, pr.y); break;
                // ---- the town
                case P_BLD0: case P_BLD1: case P_BLD2: case P_BLD3: case P_BLD4: case P_BLD5:
                    sprW(A.T.bld[pr.kind - P_BLD0], pr.x, pr.y);
                    break;
                case P_FURN: sprW(A.T.furn[std::max(0, std::min(FU_COUNT - 1, (int)pr.ph))], pr.x, pr.y); break;
                case P_LAMP: sprW(A.T.lamp, pr.x, pr.y); break;
                case P_FENCE: sprW(A.T.fence, pr.x, pr.y); break;
                case P_SNOWMAN: sprW(A.B.snowman[(int)pr.ph & 3], pr.x, pr.y); frostFoot(pr, A.B.snowman[0].w); break;
                case P_SNOWSIGN: { const Spr& ss = A.B.snowSign[std::max(0, std::min(3, (int)pr.ph))]; sprW(ss, pr.x, pr.y); frostFoot(pr, ss.w); } break;
                case P_SNOWLAMP: sprW(A.B.snowLamp, pr.x, pr.y); frostFoot(pr, A.B.snowLamp.w); break;
                case P_SNOWFENCE: sprW(A.B.snowFence, pr.x, pr.y); frostFoot(pr, A.B.snowFence.w); break;
                case P_SNOWCAMPFIRE: sprW(A.B.snowFire[((int)(timeAcc * 9) + (int)pr.ph) % 3], pr.x, pr.y); break;
                case P_SNOWTENT: sprW(A.B.snowTentSnowy, pr.x, pr.y); frostFoot(pr, A.B.snowTentSnowy.w); break;  // the snowfield's tents are the snow-covered ones; the regular tent is for the other biomes' camps
                case P_SNOWLOG: sprW(A.B.snowLog[((int)(pr.x / TS) * 5 + (int)(pr.y / TS) * 3) % 3], pr.x, pr.y); frostFoot(pr, A.B.snowLog[0].w); break;
                case P_LOOKOUT: sprW(A.B.lookout, pr.x, pr.y); frostFoot(pr, A.B.lookout.w); break;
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
                case P_PLANTER: sprW(A.T.planter, pr.x, pr.y); break;
                case P_WELL: sprW(A.T.well, pr.x, pr.y); break;
                // ---- desert
                case P_CACTUS0: case P_CACTUS1: sprW(A.B.cactus[pr.kind - P_CACTUS0], pr.x, pr.y); break;
                case P_PALM:
                    sprW(A.B.palm, pr.x, pr.y + 1, false, 1.f, sinf(windT * 0.9f + pr.ph) * 0.9f + windDir.x * wind * (0.5f + windGust) * 1.1f, true);  // (the palm turns on its foot, leaning downwind)
                    break;
                case P_COLUMN: sprW(A.B.column, pr.x, pr.y); break;
                case P_RUINWALL: sprW(A.B.ruinwall, pr.x, pr.y); break;
                case P_ARCH: sprW(A.B.arch, pr.x, pr.y); break;
                // ---- swamp
                case P_DEADTREE0: case P_DEADTREE1:
                    {
                        const int fr = ((int)(windT * DEAD_SPRUCE_FPS + pr.ph * DEAD_SPRUCE_FRAMES / 6.2832f) % DEAD_SPRUCE_FRAMES + DEAD_SPRUCE_FRAMES) % DEAD_SPRUCE_FRAMES;
                        sprWLean(A.deadSpruce[fr], pr.x, pr.y + 1, windLean(A.deadSpruce[fr]), pr.kind == P_DEADTREE1);  // the second look is the mirror image
                    }
                    break;
                case P_LOG: sprW(A.B.log, pr.x, pr.y); break;
                case P_STILTHUT: sprW(A.B.stilthut, pr.x, pr.y); break;
                case P_WITCHTREE: sprW(A.B.witchtree, pr.x, pr.y); break;
                case P_GRAVE: sprW(A.B.grave, pr.x, pr.y); break;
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
                    sprW(A.B.crystal, pr.x, pr.y);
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
                case P_ICECRYSTAL: sprW(A.D.crystalIce[(int)pr.ph % 3], pr.x, pr.y); break;
                case P_STATUE: sprW(A.D.statue[(int)pr.ph % 3], pr.x, pr.y); break;
                case P_PILLAR: sprW(A.D.pillar, pr.x, pr.y); break;
                case P_STAIRS: sprW(A.D.stairs[(int)pr.ph & 1], pr.x, pr.y); break;
                case P_EXIT: sprW(A.D.exitDoor[(int)pr.ph & 1], pr.x, pr.y); break;
                case P_BOSSDOOR: sprW(A.D.bossDoor[pr.ph > 0.5f ? 1 : 0], pr.x, pr.y); break;
                case P_EQUIP: sprW(A.D.equip[(int)pr.ph & 3], pr.x, pr.y); break;
                case P_DEBRIS: sprW(A.D.debris[(int)pr.ph % 3], pr.x, pr.y); break;
                case P_SARCO: sprW(A.D.sarco, pr.x, pr.y); break;
                case P_THRONE: sprW(A.D.throne, pr.x, pr.y); break;
                case P_BRAZIER: sprW(A.D.brazier[((int)(timeAcc * 8.f + pr.ph * 2.f)) % 3], pr.x, pr.y); break;
                case P_BONES: sprW(A.D.bones[(int)pr.ph & 1], pr.x, pr.y); break;
                case P_BANNER: sprW(A.D.banner, pr.x, pr.y); break;
                case P_ICICLE: sprW(A.D.icicles, pr.x, pr.y); break;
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
            sprWG(A.T.villager[v.look % 5][v.moving ? ((int)(v.animT * 8.f)) & 3 : 0], v.pos.x, v.pos.y, v.faceLeft, 0.75f);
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
            if (rich) {
                const AnimalClips* ac = animalClips(a.kind);
                const int st = std::max(0, std::min((int)AN_COUNT - 1, a.anim.state));
                sp = &rich->s[a.variant + 2 * a.tier][std::max(0, std::min((int)AV_VIEWS - 1, a.face8))][st][std::min(a.anim.frame(), ac->poses[st] - 1)];
                mirror = false;  // all eight directions are drawn, none is a mirror
                hop = (D.flags & BH_FLIES) ? a.air : 0.f;  // flyers keep their height; the wing beat is in the sprite
            }
            const Spr& s = *sp;
            if (a.tier == TR_LEGENDARY && !a.dead) {  // golden pulse so a legendary is easy to spot
                float pulse = 0.35f + 0.2f * sinf(timeAcc * 3.f);
                if (((int)(timeAcc * 6) + e.i) % 5 == 0)
                    fillRect((int)a.pos.x - camX + (int)(sinf(timeAcc * 5 + e.i) * 9), (int)a.pos.y - camY - (int)(a.bodyH * 2 + 4 + 5 * sinf(timeAcc * 7)), 2, 2, TIER[3].col);
            }
            if (a.tier == TR_RARE && !a.dead) {  // a rare one: a small blue glint that comes and goes above it, so it can be told from a common one from afar
                const int ph = ((int)(timeAcc * 2.5f) + e.i * 3) % 8;
                const int gx = (int)a.pos.x - camX + (e.i % 5) - 2, gy = (int)a.pos.y - camY - (int)(a.bodyH * 2 + 5);
                if (ph == 0) fillRect(gx, gy, 1, 3, TIER[2].col), fillRect(gx - 1, gy + 1, 3, 1, TIER[2].col);  // a little cross glint
                else if (ph == 1) fillRect(gx, gy + 1, 1, 1, TIER[2].col);
            }
            const bool shaded = shadeBegin(s, a.pos.x, a.pos.y, 0.75f);  // sampled on the ground, not up in the air
            sprW(s, a.pos.x, a.pos.y - hop, mirror);
            if (shaded) shadeEnd(s);
            if (a.flash > 0) {
                Spr f = s;
                f.t = s.flash;
                sprW(f, a.pos.x, a.pos.y - hop, mirror, a.flash / 0.16f * 0.85f);
            }
            if (a.st == AS_REST && !a.dead && ((int)(timeAcc * 1.5f) & 1))
                text((int)a.pos.x - camX + 4, (int)a.pos.y - camY - (int)(a.bodyH * 2 + 6), "Z", C_DIM, 1, true);
            drawAnimalStatus(a, s, a.pos.y - hop, mirror);  // stun: circling stars. fear: a shiver and sweat. poison: a green pulse and bubbles (game_status_fx.cpp)
            if (a.hpShow > 0 && !a.dead) {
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
        const float k = r.t / r.max, rad = 6.f + 20.f * k;
        const u32 c = RGBA(70, 140, 200, (int)(235.f * (1.f - k)));  // a blue ring on the ice, fading as it spreads
        for (int i = 0; i < 32; i++) {
            const float ang = i * 6.2832f / 32.f;
            fillRect((int)(r.x + cosf(ang) * rad - camX), (int)(r.y + sinf(ang) * rad * 0.5f - camY), 1, 1, c);
        for (int i = 0; i < 32; i += 2) {  // (a lighter inner edge, so it reads as a wave)
            const float ang = i * 6.2832f / 32.f;
            fillRect((int)(r.x + cosf(ang) * (rad - 1.f) - camX), (int)(r.y + sinf(ang) * (rad - 1.f) * 0.5f - camY), 1, 1, RGBA(232, 246, 255, (int)(170.f * (1.f - k))));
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

    // ---- lighting: darkness with pools of light, dusk and dawn colour, glows, lightning (game_light.cpp; the delves have their own darkness)
    if (delve >= 0) drawDelveDark();
    else drawLighting(night);
    if (interior < 0 && delve < 0) drawBiomeFx();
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
