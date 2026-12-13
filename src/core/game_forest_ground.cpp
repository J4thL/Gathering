// game_forest_ground.cpp - the home forest floor's small life and the shores' (art and rules: art/forest_ground_art.hpp). Nothing is stored in the world; it is scattered by the tile, the
// wood's character (pine, dell, oak, meadow) and a hash, and drawn after the ground and before the decor:
//   the floor   fallen leaves (gold and russet in the oak woods), twigs, pine cones and needles (the pine woods), clover and wildflowers (the meadows), tiny mushrooms and ferns (the
//               mossy dells). The wildflowers nod in the wind; the ferns sway in a four frame loop and sort with the props (they stand up), like the reeds.
//   the shores  reeds and cattails and sedge tufts (a four frame sway loop), wet pebbles, along the edge of every brook and lake; and glints that blink on the water beside them.
//   the spores  mushrooms (these and the older decor ones) let go of faint motes that drift up, when the air is wet: in the mist of dawn and after the rain.
// The dev sliders "forest floor" and "shores" scale the two (0 = none), "forest character" how much the wood's character picks what lies where.
#include <algorithm>
#include <cmath>
#include "core/game.hpp"
#include "art/forest_ground_art.hpp"
#include "core/logic_util.hpp"

namespace {
struct GroundSprites {
    SDL_Renderer* ren = nullptr;
    Spr litter[fgr::LITTER_COL][fgr::LITTER_VAR], twig[fgr::TWIG_VAR], cone[fgr::CONE_VAR], needles[fgr::NEEDLE_VAR], clover[fgr::CLOVER_VAR], flower[fgr::FLOWER_COL][fgr::FLOWER_FR], mush[fgr::MUSH_VAR];
    Spr fern[fgr::FERN_SIZE][fgr::FERN_FR], pebble[fgr::PEBBLE_VAR], reed[fgr::REED_VAR][fgr::REED_FR], sedge[fgr::SEDGE_VAR][fgr::SEDGE_FR];
};
GroundSprites G;
void buildGround(SDL_Renderer* r) {
    using namespace fgr;
    G = GroundSprites();
    G.ren = r;
    auto flat = [&](const Img& im) { return makeSpr(r, im, im.w / 2, im.h / 2); };         // lies on the ground: anchored in the middle
    auto tall = [&](const Img& im) { return makeSpr(r, im, im.w / 2, im.h - 2); };        // stands up: anchored at its foot (the bottom row is the pad)
    for (int c = 0; c < LITTER_COL; c++) for (int v = 0; v < LITTER_VAR; v++) G.litter[c][v] = flat(mkLitter(c, v));
    for (int v = 0; v < TWIG_VAR; v++) G.twig[v] = flat(mkTwig(v));
    for (int v = 0; v < CONE_VAR; v++) G.cone[v] = flat(mkCone(v));
    for (int v = 0; v < NEEDLE_VAR; v++) G.needles[v] = flat(mkNeedles(v));
    for (int v = 0; v < CLOVER_VAR; v++) G.clover[v] = flat(mkClover(v));
    for (int c = 0; c < FLOWER_COL; c++) for (int f = 0; f < FLOWER_FR; f++) G.flower[c][f] = tall(mkFlower(c, f));
    for (int v = 0; v < MUSH_VAR; v++) G.mush[v] = tall(mkMush(v));
    for (int s = 0; s < FERN_SIZE; s++) for (int f = 0; f < FERN_FR; f++) G.fern[s][f] = tall(mkFern(s, f));
    for (int v = 0; v < PEBBLE_VAR; v++) G.pebble[v] = flat(mkPebble(v));
    for (int v = 0; v < REED_VAR; v++) for (int f = 0; f < REED_FR; f++) G.reed[v][f] = tall(mkReed(v, f));
    for (int v = 0; v < SEDGE_VAR; v++) for (int f = 0; f < SEDGE_FR; f++) G.sedge[v][f] = tall(mkSedge(v, f));
}
inline bool isWaterTile(uint8_t t) { return t == T_SHALLOW || t == T_LAKE_SHALLOW || t == T_LAKE_MID || t == T_WATER; }
}  // namespace

void Game::drawForestGroundLife(int tx0, int ty0, int tx1, int ty1) {
    if (world.mapId != B_HOME || interior >= 0 || delve >= 0 || state == ST_TITLE) return;
    const WorldTune& tn = world.tune;
    const float gd = clampf(tn.forestGround, 0.f, 1.5f), bk = clampf(tn.forestBanks, 0.f, 1.5f), kc = clampf(tn.forestCharacter, 0.f, 1.f);
    if (gd < 0.02f && bk < 0.02f) return;
    if (!forestFieldsReady()) return;
    if (G.ren != ren) buildGround(ren);
    using namespace fgr;
    const float wk = (1.f - clampf(stormK, 0.f, 1.f) * 0.2f);
    auto frameOf = [&](float x, float ph, int n) {  // the phase of a loop of n frames, a few seconds long, different for every plant
        const float u = windT * (0.30f + 0.12f * wind) + ph + x * 0.011f;
        return ((int)std::floor((u - std::floor(u)) * n)) % n;
    };
    for (int ty = std::max(1, ty0 - 1); ty <= std::min(MH - 2, ty1 + 2); ty++)
        for (int tx = std::max(1, tx0 - 1); tx <= std::min(MW - 2, tx1 + 1); tx++) {
            const uint8_t t = world.tile[ty][tx];
            const float cx = tx * TS + TS * 0.5f, cy = ty * TS + TS * 0.5f;
            if (isWaterTile(t)) {  // glints on the water beside the shore, by day: a bright point that blinks for a moment
                if (bk < 0.02f) continue;
                const uint32_t h = hash2(tx, ty, 33771u);
                if ((h & 7u) != 0u) continue;
                bool edge = false;
                for (int k = 0; k < 4 && !edge; k++) edge = !isWaterTile(world.tile[ty + (k == 2) - (k == 0)][tx + (k == 1) - (k == 3)]);
                if (!edge) continue;
                const float ph = (float)((h >> 4) & 255u) * 0.025f, v = std::sin(timeAcc * (1.4f + 0.5f * (float)((h >> 12) & 3u)) + ph);
                if (v < 0.9f) continue;
                const float day = daylight();
                if (day < 0.3f) continue;
                const int gx = tx * TS + 2 + (int)((h >> 14) & 11u) - camX, gy = ty * TS + 2 + (int)((h >> 18) & 11u) - camY;
                const int a = (int)(190 * bk * day * clampf((v - 0.9f) * 10.f, 0.f, 1.f));
                fillRect(gx, gy, 1, 1, RGBA(255, 255, 255, a));
                if (v > 0.97f) { fillRect(gx - 1, gy, 3, 1, RGBA(255, 255, 255, a / 2)); fillRect(gx, gy - 1, 1, 3, RGBA(255, 255, 255, a / 2)); }
                continue;
            }
            if (world.solid[ty][tx]) continue;
            if (world.biomeAtPos(cx, cy) != B_HOME) continue;
            const uint32_t h = hash2(tx - COX, ty - COY, 9173u);  // home-relative, like the tile variants
            Placement pl;
            int mask = 0;
            if (bk >= 0.02f) {
                mask = (isWaterTile(world.tile[ty - 1][tx]) ? 1 : 0) | (isWaterTile(world.tile[ty][tx + 1]) ? 2 : 0) | (isWaterTile(world.tile[ty + 1][tx]) ? 4 : 0) | (isWaterTile(world.tile[ty][tx - 1]) ? 8 : 0);
                if (mask) pl = pickShore(hash2(tx - COX, ty - COY, 4409u), t, mask, bk);
            }
            if (pl.kind < 0 && gd >= 0.02f) {
                float w[4];
                regionAt(faFields, cx, cy, w);
                for (int r = 0; r < 4; r++) w[r] = 0.25f + (w[r] - 0.25f) * kc;  // (with the character at 0 every kind of wood is equally likely)
                pl = pickFloor(h, t, w, gd);
            }
            if (pl.kind < 0) continue;
            const float wx = tx * TS + pl.ox, wy = ty * TS + pl.oy, ph = (float)((h >> 9) & 255u) / 255.f;
            const Spr* s = nullptr;
            switch (pl.kind) {
                case GK_LITTER: s = &G.litter[pl.variant / LITTER_VAR][pl.variant % LITTER_VAR]; break;
                case GK_TWIG: s = &G.twig[pl.variant]; break;
                case GK_CONE: s = &G.cone[pl.variant]; break;
                case GK_NEEDLES: s = &G.needles[pl.variant]; break;
                case GK_CLOVER: s = &G.clover[pl.variant]; break;
                case GK_FLOWER: s = &G.flower[pl.variant][std::sin(windT * 1.9f + ph * 6.28f + wx * 0.02f) > 0.f ? 1 : 0]; break;
                case GK_MUSH: s = &G.mush[pl.variant]; break;
                case GK_FERN: s = &G.fern[pl.variant][frameOf(wx, ph, FERN_FR)]; break;
                case GK_PEBBLE: s = &G.pebble[pl.variant]; break;
                case GK_REED: s = &G.reed[pl.variant][frameOf(wx, ph, REED_FR)]; break;
                case GK_SEDGE: s = &G.sedge[pl.variant][frameOf(wx, ph, SEDGE_FR)]; break;
            }
            if (!s) continue;
            if (pl.kind == GK_FERN || pl.kind == GK_REED || pl.kind == GK_SEDGE) swWild.push_back({s, wx, wy, wy, 1.f, (h & 0x100000u) != 0u});  // they stand up: sorted with the props
            else sprW(*s, wx, wy, false, 1.f);
        }
    // ---- spores: mushrooms let go of faint motes when the air is wet (dawn mist, after rain)
    {
        const float sunH = fatmos::sunHeight(tod());
        const float humid = fatmos::mistAmount(sunH, fatmos::sunRising(tod()), faDamp, skyCover(), stormK) * clampf(tn.forestAtmos, 0.f, 1.f) * wk;
        if (humid > 0.12f && gd > 0.02f) {
            const float x0 = (float)camX - 16.f, x1 = (float)(camX + LW) + 16.f, y0 = (float)camY - 8.f, y1 = (float)(camY + LH) + 40.f;
            auto spores = [&](float mx, float my, uint32_t hs) {
                for (int k = 0; k < 3; k++) {
                    const float per = 4.5f + (float)((hs >> (k * 5)) & 7u) * 0.35f, u = std::fmod(timeAcc / per + (float)((hs >> (8 + k * 4)) & 15u) / 15.f, 1.f);
                    const float x = mx + (float)((hs >> (k * 3)) & 7u) - 3.f + 3.f * std::sin(u * 6.28f + (float)k * 2.1f), y = my - 5.f - 20.f * u;
                    const int a = (int)(150.f * std::min(1.f, humid * 1.4f) * std::sin(3.1416f * u));
                    if (a > 8) fillRect((int)x - camX, (int)y - camY, 1, 1, RGBA(232, 240, 200, a));
                }
            };
            for (auto it = std::lower_bound(world.decor.begin(), world.decor.end(), y0, [](const Decor& d, float y) { return d.y < y; }); it != world.decor.end() && it->y <= y1; ++it)
                if (it->kind == D_MUSHROOM && it->x >= x0 && it->x <= x1) spores(it->x, it->y, hash2((int)it->x, (int)it->y, 7717u));
        }
    }
}
