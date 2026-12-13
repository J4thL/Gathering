// sprites_town.hpp - pixel art for the central town: the six building exteriors, street furniture, paving, and (further down) the
// interior floors, walls, furniture and the townsfolk. Everything is painted in code like the rest of the game.
#pragma once
#include "npcs/town.hpp"
#include "art/sprites_smith.hpp"
#include "art/town_adv.hpp"
#include "art/town_props.hpp"
#include "buildings/sprites_interior.hpp"
#include "npcs/sprites_walk.hpp"

// ----------------------------------------------------------------- building exteriors (TADV_W x TADV_H = 112 x 84, anchored at the bottom centre; the smith is 128 x 88)
constexpr int BSPR_W = TADV_W, BSPR_H = TADV_H;

// The blacksmith is hand-drawn (sprites_smith.hpp); the other buildings are built from code below.
inline Img smithImg() {
    Img im(SMITH_W, SMITH_H);
    for (int y = 0; y < SMITH_H; y++)
        for (int x = 0; x < SMITH_W; x++) {
            const char* c = SMITH_ROWS[y] + x * 2;
            const int v = (int)strtol(std::string(c, 2).c_str(), nullptr, 16);
            if (v > 0) im.set(x, y, SMITH_PAL[v - 1]);
        }
    return im;
}

// The five other buildings are painted by art/town_adv.hpp at blacksmith level (hue-shifted ramps, textured walls and roofs, props), with small
// animated overlays on top of them (TownAssets::anim). The blacksmith keeps its hand-drawn picture.
inline Img mkBuilding(int k) { return k == BLD_SMITH ? smithImg() : tadv::paintBuilding(k); }

// ----------------------------------------------------------------- street furniture and paving
// The lamp, fence, bench, planter and well are painted in art/town_props.hpp (same sizes and anchors as before).

// Road paving: irregular rounded stones in dark mortar, lit from the upper left. Every variant shares one stone layout (so neighbouring tiles
// join up whatever mix of variants the town draws) and differs in the tone of each stone, cracks, wear and moss.
constexpr int COBBLE_VARIANTS = 6;
inline Img mkCobble(int variant, Rng& r) {
    (void)r;
    Img im(16, 16);
    struct Pt { float x, y; };
    static const Pt P[8] = {{2.5f, 2.f}, {8.6f, 1.4f}, {13.6f, 5.2f}, {5.2f, 7.6f}, {10.8f, 9.8f}, {1.4f, 12.2f}, {7.2f, 14.2f}, {14.2f, 13.8f}};
    static const u32 tones[6] = {HEX(0xb2a892), HEX(0xa9a08c), HEX(0xb7ae99), HEX(0xa59c89), HEX(0xafa691), HEX(0xa8a496)};
    auto wrap = [](float d) { return d > 8.f ? d - 16.f : (d < -8.f ? d + 16.f : d); };
    const uint32_t seed = 0xC0B1u + (uint32_t)variant * 977u;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            float d1 = 99.f, d2 = 99.f;
            int i1 = 0;
            for (int i = 0; i < 8; i++) {
                const float dx = wrap((float)x + 0.5f - P[i].x), dy = wrap((float)y + 0.5f - P[i].y);
                const float d = std::sqrt(dx * dx + dy * dy * 1.15f);
                if (d < d1) d2 = d1, d1 = d, i1 = i;
                else if (d < d2) d2 = d;
            }
            const float e = d2 - d1;
            const float dx = wrap((float)x + 0.5f - P[i1].x), dy = wrap((float)y + 0.5f - P[i1].y);
            u32 c;
            if (e < 1.05f) {   // mortar: dark, with sandy flecks
                c = HEX(0x5d5546);
                const float n = tadv::nz(x, y, seed + 1);
                if (n < 0.22f) c = HEX(0x75695a);
                else if (n > 0.9f) c = HEX(0x4a4237);
            } else {
                const float tn = tadv::nz(i1, 7, seed);              // this stone's tone in this variant
                u32 base = mixc(tones[(i1 + variant) % 6], tones[(i1 * 3 + variant * 5 + 1) % 6], tn * 0.5f);
                if (variant == 3 && (i1 == 2 || i1 == 6)) base = shadeC(base, 1.07f);          // a few worn, paler stones
                float light = 1.f;
                const float rim = std::min(1.f, (e - 1.05f) / 3.0f);   // 0 at the edge .. 1 in the stone's middle
                light += (1.f - rim) * (dx + dy < 0 ? 0.17f : -0.19f);   // lit upper-left rim, shaded lower-right rim
                light += (0.5f - rim) * 0.0f + (dx + dy < 0 ? 0.06f : -0.04f) * rim;
                light += (tadv::nz(x, y, seed + 2) - 0.5f) * 0.05f;
                if (tadv::nz(x, y, seed + 3) < 0.035f) light += 0.10f;   // a glint
                c = shadeC(base, light);
                if (rim > 0.45f && tadv::nz(x, y, seed + 5) < 0.02f) c = shadeC(base, 0.78f);   // a pit
            }
            im.set(x, y, c);
        }
    // a hairline crack or two
    if (variant % 2 == 1) {
        const int sx = 2 + (variant * 5) % 11, sy = 3 + (variant * 3) % 9;
        for (int k = 0; k < 4; k++) { const u32 c = im.get(sx + k, sy + (k >> 1)); if (c != HEX(0x5d5546)) im.set(sx + k, sy + (k >> 1), shadeC(c, 0.72f)); }
    }
    // moss in the mortar
    if (variant == 2 || variant == 3 || variant == 5) {
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                if (im.get(x, y) == HEX(0x5d5546) || im.get(x, y) == HEX(0x75695a) || im.get(x, y) == HEX(0x4a4237))
                    if (tadv::nz(x, y, seed + 9) < (variant == 3 ? 0.55f : 0.32f)) im.set(x, y, tadv::nz(x, y, seed + 11) < 0.4f ? HEX(0x6f8f4a) : HEX(0x587a3c));
    }
    return im;
}

// one animated piece drawn over a building: its frames, where it sits in the building's picture and what clock runs it (see tadv::Anim)
struct TownAnimSpr {
    int ox = 0, oy = 0;
    float fps = 6.f, phase = 0.f;
    int clock = 0;  // 0 = the game clock, 1 = the wind clock
    std::vector<Spr> f;
};

struct TownAssets {
    Spr bld[BLD_COUNT];
    Spr boardMark[2][4];                           // the marker over the notice board: [0 open orders, 1 something to hand in][4 pulse frames]
    Spr planterBox;                                // the town planter's tub; its plants are the animated overlay planterAnim (T.planter is the finished picture, used by the homestead)
    Spr tprop[TP_COUNT];                           // the market and yard props (art/town_props.hpp)
    std::vector<TownAnimSpr> tpAnim[TP_COUNT];     // their animated overlays
    std::vector<TownAnimSpr> planterAnim, wellAnim;
    std::vector<TownAnimSpr> anim[BLD_COUNT];  // the animated overlays of each building
    Spr lamp, fence, bench, planter, well, cobble[COBBLE_VARIANTS];
    // interiors
    Spr floorW[3], floorS[3], floorT[2], wallFace[BLD_COUNT], wallCap[BLD_COUNT], rug[BLD_COUNT], mat;
    Spr furn[FU_COUNT];
    Spr npc[BLD_COUNT][2];
    Spr villager[5][WALK_VIEWS][WALK_FRAMES];  // the strolling townsfolk: [look][front, back, side][4 walk frames + 1 standing] (sprites_walk.hpp)
};

inline void buildTownAssets(SDL_Renderer* r, TownAssets& T) {
    Rng rg(424242);
    for (int k = 0; k < BLD_COUNT; k++) {
        const Img b = mkBuilding(k);
        T.bld[k] = makeSpr(r, b, BSPR_W / 2, BSPR_H - 1, false, true);  // true: its column bottoms, for the shadow
    }
    {  // the blacksmith is hand-drawn (sprites_smith.hpp): its own picture
        const Img sm = smithImg();
        T.bld[BLD_SMITH] = makeSpr(r, sm, SMITH_ANCHOR_X, SMITH_ANCHOR_Y, false, true);
    }
    for (int k = 0; k < BLD_COUNT; k++)
        for (const tadv::Anim& a : tadv::buildingAnims(k)) {
            TownAnimSpr t;
            t.ox = a.ox, t.oy = a.oy, t.fps = a.fps, t.phase = a.phase, t.clock = a.clock;
            for (const Img& im : a.f) t.f.push_back(makeSpr(r, im, 0, 0));
            T.anim[k].push_back(std::move(t));
        }
    auto overlays = [&](const std::vector<tadv::Anim>& as, std::vector<TownAnimSpr>& out) {
        for (const tadv::Anim& a : as) {
            TownAnimSpr t;
            t.ox = a.ox, t.oy = a.oy, t.fps = a.fps, t.phase = a.phase, t.clock = a.clock;
            for (const Img& im : a.f) t.f.push_back(makeSpr(r, im, 0, 0));
            out.push_back(std::move(t));
        }
    };
    T.lamp = makeSpr(r, tprops::lamp(), 5, 35);
    T.fence = makeSpr(r, tprops::fence(), 9, 16);
    T.bench = makeSpr(r, tprops::bench(), 13, 14);
    {
        Img box = tprops::planterBox(), full = box;
        full.blit(tprops::planterPlants(0, 8), 0, -1);
        T.planterBox = makeSpr(r, box, 9, 16);
        T.planter = makeSpr(r, full, 9, 16);
        overlays(tprops::oldPropAnims(0), T.planterAnim);
    }
    T.well = makeSpr(r, tprops::well(), 15, 31);
    overlays(tprops::oldPropAnims(1), T.wellAnim);
    for (int st = 0; st < 2; st++)
        for (int f = 0; f < 4; f++) T.boardMark[st][f] = makeSpr(r, tprops::boardMarker(st, f), 9, 20);
    for (int id = 0; id < TP_COUNT; id++) {
        const TownPropDef& d = townPropDef(id);
        T.tprop[id] = makeSpr(r, tprops::paintTownProp(id), d.ax, d.ay);
        overlays(tprops::townPropAnims(id), T.tpAnim[id]);
    }
    for (int i = 0; i < COBBLE_VARIANTS; i++) T.cobble[i] = makeSpr(r, mkCobble(i, rg), 0, 0);
    for (int i = 0; i < 3; i++) T.floorW[i] = makeSpr(r, mkFloor(0, i), 0, 0);
    for (int i = 0; i < 3; i++) T.floorS[i] = makeSpr(r, mkFloor(1, i), 0, 0);
    for (int i = 0; i < 2; i++) T.floorT[i] = makeSpr(r, mkFloor(2, i), 0, 0);
    for (int k = 0; k < BLD_COUNT; k++) {
        T.wallFace[k] = makeSpr(r, mkWallFace(shadeC(BUILDINGS[k].wallD, 0.95f)), 0, 0);
        T.wallCap[k] = makeSpr(r, mkWallCap(BUILDINGS[k].wallD), 0, 0);
        T.rug[k] = makeSpr(r, mkRug(shadeC(BUILDINGS[k].roof, 1.0f), BUILDINGS[k].roofL), 0, 0);
        for (int f = 0; f < 2; f++) T.npc[k][f] = makeSpr(r, mkNpc(k, f), 9, 24);
    }
    for (int v = 0; v < 5; v++)
        for (int w = 0; w < WALK_VIEWS; w++)
            for (int f = 0; f < WALK_FRAMES; f++) T.villager[v][w][f] = makeSpr(r, mkVillagerWalk(v, w, f), 9, 24);
    T.mat = makeSpr(r, mkDoorMat(), 0, 0);
    for (int i = 0; i < FU_COUNT; i++) T.furn[i] = makeSpr(r, mkFurn(i), 9, 24);
}

inline int tpIndex(float ph) { return std::max(0, std::min(TP_COUNT - 1, (int)ph)); }   // Prop::ph of a town prop -> its TownPropId
