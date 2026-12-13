// worldgen.hpp - builds one map: the home map's gates and forest, or a complete biome map. Included at the end of world.hpp.
//
// Every map is MW x MH (240x168) tiles, ringed by a 2-tile wall. The home map is the original 88x60 Wildwood (World::generateCore,
// unchanged) in the centre, surrounded by home forest; its four dirt paths run out to gaps in the edge wall (the gaps are portals, see maps.hpp).
// Each biome map is generated whole from its own rules below: ground, a trail from its gate to a hub landmark with spur trails
// to the other landmarks, scattered props and decorations, the edge wall and resource nodes. The biome tables (what grows
// where, which resources) are the ones the original ring-around-home world used; only the layout was fitted to one map.
// Everything is deterministic for a given world seed and map.
#pragma once
// The swamp's big landmarks are drawn smaller (see SW_*_K in art/sprites.hpp); their footprints and the places things stand in them follow. -DWW_CLASSIC_SWAMP_SIZES: the first sizes.
#ifndef WW_CLASSIC_SWAMP_SIZES
constexpr bool CH_SMALL = true;
#else
constexpr bool CH_SMALL = false;
#endif
#include <deque>
#include <functional>
#include <queue>
#include <vector>
#include "world/maps.hpp"
#include "npcs/town_props_def.hpp"
#include "art/tree_lime.hpp"
#include "art/tree_pine.hpp"

// The snowfield's cold: 0 around the fisher's hut, rising with the distance from it (the hut is warm and lit, the far corners are not), bent by a slow wobble so its
// contours are not circles. Read by the zones (fewer trees, more ponds in the cold) and the ground detail (a bluer ground); no random numbers, only the seed's phase.
inline float World::coldAt(int x, int y) const {
    if (mapId != B_SNOW || tune.sCold < 0.01f) return 0.f;
    const MapDef& MD = MAPS[mapId];
    const float ph1 = (float)(hash2((int)seed, 17, 9101u) & 255u) * 0.0245f, ph2 = (float)(hash2((int)seed, 23, 9103u) & 255u) * 0.0245f;
    const float d = hypotf((x - MD.hubTx) * 0.85f, (float)(y - MD.hubTy)) / 150.f + 0.10f * sinf(x * 0.043f + ph1) * sinf(y * 0.061f + ph2);
    const float t = d < 0.30f ? 0.f : d > 1.f ? 1.f : (d - 0.30f) / 0.70f;
    return std::min(1.f, t * t * (3.f - 2.f * t) * tune.sCold);
}

inline void World::generateMap(int map) {
    if (map == B_HOMESTEAD) {  // the player's sandbox has its own generator (homestead_gen.hpp)
        generateHomestead();
        return;
    }
    Rng r(seed * 104729u + 977u + (uint32_t)map * 7919u);
    const uint32_t S = seed + (uint32_t)map * 31u;  // per-map salt for the noise fields
    const bool home = map == B_HOME;
    const MapDef& MD = MAPS[map];
    auto inCore = [](int x, int y) { return x >= COX && x < COX + CW && y >= COY && y < COY + CH; };
    auto inMap = [](int x, int y) { return x >= 0 && y >= 0 && x < MW && y < MH; };
    auto inRing = [](int x, int y) { return x < 2 || y < 2 || x >= MW - 2 || y >= MH - 2; };  // the map's edge wall
    auto cl = [](float v, float a, float b) { return v < a ? a : (v > b ? b : v); };

    if (!home) {  // no village here: park the village-only things far outside the map so nothing draws or triggers
        const V2 away(-99999.f, -99999.f);
        village = hut = door = keeper = fire = questGiver = away;
    }
    for (int b = 0; b < B_COUNT; b++) hub[b] = V2(-99999.f, -99999.f);
    hub[map] = V2(MD.hubTx * TS + 8.f, MD.hubTy * TS + 8.f);
    if (!home) spawn = V2(MD.entryTx * TS + 8.f, MD.entryTy * TS + 8.f);

    // keep mask: 1 = trail tile, 2 = cleared zone (no scattered props / solid terrain), 3 = landmark feature
    std::vector<uint8_t> keep((size_t)MW * MH, 0);
    auto K = [&](int x, int y) -> uint8_t& { return keep[(size_t)y * MW + x]; };

    auto baseGround = [](int b) -> uint8_t {
        switch (b) {
            case B_DESERT: return T_SAND;
            case B_SWAMP: return T_MUD;
            case B_SNOW: return T_SNOW;
            case B_MOUNTAIN: return T_STONE;
            default: return T_GRASS;
        }
    };

    // ---- the snowfield, v2 (GEN_V2_SNOW, opt-in): the zone fields, the wind-drift field, the rock ridges, the frozen lakes and the tree thickets read
    // FastNoiseLite instead of the value noise. Off, every function below is exactly the old expression (existing seeds keep their snowfield).
    //   zones   : two OpenSimplex2 fields under a domain warp, so forest / outcrop / slope zones meander instead of blobbing
    //   drifts  : the packed-snow field is warped, then stretched along the wind (x), so the streaks bend and taper like real drifts
    //   ridges  : a level set of a warped OpenSimplex2 field, so ridge lines curve; gaps from a second field
    //   lakes   : ellipses in a warped space, so the ice has lobes and inlets
    //   thickets: the tree-density field flows through the same warp as the zones
    const bool sv2 = map == B_SNOW && (genOff & GEN_V2_SNOW) != 0;
    const bool plateaus = sv2 && (genOff & GEN_V2_PLATEAU) != 0;  // raised snow with a rock face along its south edge instead of thin ridges (5c)
    FastNoiseLite sZA(S + 7201), sZB(S + 7202), sZWarp(S + 7203), sDrift(S + 7204), sDWarp(S + 7205), sRidge(S + 7206), sRWarp(S + 7207), sGap(S + 7208),
        sLake(S + 7209), sTree(S + 7210), sLakeJit(S + 7211);
    auto fbm3 = [](FastNoiseLite& n, float freq) { n.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); n.SetFractalType(FastNoiseLite::FractalType_FBm); n.SetFractalOctaves(3); n.SetFrequency(freq); };
    auto warper = [](FastNoiseLite& n, float amp, float freq) { n.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2); n.SetDomainWarpAmp(amp); n.SetFrequency(freq); };
    if (sv2) {
        fbm3(sZA, 0.0364f); fbm3(sZB, 0.0448f); warper(sZWarp, tune.sZoneWarp, 0.02f);
        fbm3(sDrift, 1.f); warper(sDWarp, tune.sDriftWarp, 0.05f);  // sDrift is sampled in coordinates already scaled for the wind-stretch
        fbm3(sRidge, 0.05f); sRidge.SetFractalType(FastNoiseLite::FractalType_None); warper(sRWarp, tune.sRidgeWarp, 0.04f);  // one octave: long smooth ridge lines, no frayed ends
        fbm3(sGap, 0.08f);  // (this line used to sit inside the comment above, so the ridge gaps never got their frequency: they matter only with plateaus off)
        sLake.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); sLake.SetFrequency(0.07f);
        sLakeJit.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); sLakeJit.SetFrequency(0.22f);
        fbm3(sTree, 0.07f);
    }
    auto fn01 = [](FastNoiseLite& n, float x, float y) { return 0.485f + 0.412f * n.GetNoise(x, y); };  // the fBm calibrated to the value noise's 0..1 spread

    // ---- the desert, v2 (GEN_V2_DESERT, opt-in): zones, dunes with a crest line, badland rock. Off, every expression below is exactly the old one.
    //   zones   : two OpenSimplex2 fields under a domain warp split the map into dune seas, hardpan flats and rocky badlands (soft 0..1 weights, like the
    //             snowfield's); the dry riverbeds (3b, meandering channels from the badlands to the water) give the wash weight
    //   dunes   : the coordinates are bent (so crests meander), turned to a wind angle of the seed's own, and cut into bands one dune apart. Inside a band the
    //             profile is a sawtooth: a gentle windward slope that rises to the crest and then drops at once (the lee). Where a zone is only partly dune
    //             the band is cut narrower, and a slow noise along the crest breaks it into separate dunes with tapered ends
    //   rock    : a warped field, cut low inside the badlands and high outside them, so rock comes as big masses in the badlands and a few outcrops elsewhere
    const bool dv2 = map == B_DESERT && (genOff & GEN_V2_DESERT) != 0;
    FastNoiseLite dZA(S + 7401), dZB(S + 7402), dZWarp(S + 7403), dDWarp(S + 7404), dPhase(S + 7405), dBreak(S + 7406), dRock(S + 7407), dRWarp(S + 7408);
    FastNoiseLite dStand(S + 7451), dStandD(S + 7451);  // the stands: Voronoi cells (one value each, and the distance to the cell's heart: a stand is thickest at its core)
    const float dAng = ((hash2(7, 11, S + 7411u) & 1u) ? 1.f : -1.f) * (0.35f + 0.85f * ((hash2(3, 5, S + 7412u) & 1023u) / 1023.f));  // the crests' direction: never lined up with the grid
    if (dv2) {
        fbm3(dZA, tune.dZoneFreq); fbm3(dZB, tune.dZoneFreq * 1.2f); dZA.SetFractalOctaves(2); dZB.SetFractalOctaves(2); warper(dZWarp, tune.dZoneWarp, 0.02f);
        warper(dDWarp, tune.dDuneWarp, 0.035f);
        dPhase.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); dPhase.SetFrequency(1.f);  // (dPhase, dBreak and dWash are sampled in coordinates already scaled)
        dBreak.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); dBreak.SetFrequency(1.f);
        fbm3(dRock, 0.045f); dRock.SetFractalOctaves(2); warper(dRWarp, 12.f, 0.03f);
        dStand.SetNoiseType(FastNoiseLite::NoiseType_Cellular); dStand.SetCellularReturnType(FastNoiseLite::CellularReturnType_CellValue);
        dStand.SetFrequency(tune.dStandFreq); dStand.SetCellularJitter(1.f);
        dStandD.SetNoiseType(FastNoiseLite::NoiseType_Cellular); dStandD.SetCellularReturnType(FastNoiseLite::CellularReturnType_Distance);
        dStandD.SetFrequency(tune.dStandFreq); dStandD.SetCellularJitter(1.f);
    }
    struct DesZ { float dune, rock, flat, wash; };
    auto desertZone = [&](int x, int y) {
        auto ss = [](float e0, float e1, float v) { const float t = v < e0 ? 0.f : v > e1 ? 1.f : (v - e0) / (e1 - e0); return t * t * (3.f - 2.f * t); };
        float wx = (float)x, wy = (float)y;
        dZWarp.DomainWarp(wx, wy);
        const float a = fn01(dZA, wx, wy), b = fn01(dZB, wx, wy);
        DesZ z;
        z.dune = ss(tune.dDuneZ - 0.04f, tune.dDuneZ + 0.04f, a);
        const float open = 1.f - z.dune;
        z.rock = open * ss(0.52f, 0.60f, b);
        z.flat = open * (1.f - z.rock);
        z.wash = open * (wadi[y][x] / 255.f);  // the dry riverbeds (3b), laid after the landmarks: nothing before them asks for it
        return z;
    };
    // is (x, y) dune ground? zd is the dune-sea weight there. tone (optional): the light on it, + towards a crest, - in the lee behind one
    float duneRampOut = 0.f;  // (set by every duneAt: how far up the windward slope this point is, 0 = none)
    auto duneAt = [&](float x, float y, float zd, int* tone) -> bool {
        if (tone) *tone = 0;
        duneRampOut = 0.f;
        if (zd < 0.05f) return false;
        float qx = x, qy = y;
        dDWarp.DomainWarp(qx, qy);
        const float cs = cosf(dAng), sn = sinf(dAng);
        const float u = -qx * sn + qy * cs, v = qx * cs + qy * sn;  // across the crests, along them
        const float phase = u / tune.dDuneSpace + 0.8f * dPhase.GetNoise(v * 0.018f, u * 0.018f);
        const float s = phase - floorf(phase);  // 0 at the foot on the windward side .. 1 at the crest, then the lee
        const float cut = 1.f - 0.72f * zd - tune.dDuneCover + 0.16f * dBreak.GetNoise(v * 0.022f, u * 0.12f);
        const bool dune = s > cut;
        if (dune && s > 0.20f) duneRampOut = (s - 0.20f) / 0.80f;
        if (tone) {
            if (dune && s > 0.62f) *tone = 1 + (int)(99.f * (s - 0.62f) / 0.38f);                        // the lit slope, brightest at the crest
            else if (s < 0.20f && cut < 0.97f && zd > 0.15f) *tone = -1 - (int)(99.f * (0.20f - s) / 0.20f);  // the lee: a shadow just behind the crest
        }
        return dune;
    };
    // The stands (v2 desert plants): the map is cut into Voronoi cells about a dozen tiles across, and each cell is one kind of ground cover: a cactus grove, a
    // brush thicket, a rock garden, a clump of sand tufts, or bare. The zones weight the kinds (groves and thickets on the flats and along the washes, rock
    // gardens in the badlands, tufts on the dune seas), and a stand is thickest at the cell's core and thins to its edge, so plants come in patches with an
    // open ground between them instead of a salt-and-pepper scatter. dStandAmt blends back to the even scatter.
    struct DesStand { int type; float core; };  // type 0 cactus grove, 1 brush thicket, 2 rock garden, 3 tuft clump, 4 bare
    auto desertStand = [&](int x, int y, const DesZ& z) {
        const float u = dStand.GetNoise((float)x, (float)y) * 0.5f + 0.5f;  // 0..1, the same for the whole cell
        const float w[5] = {0.25f * (0.25f + z.flat + 1.5f * z.wash), 0.25f * (0.3f + 0.8f * z.flat + 2.5f * z.wash + 0.5f * z.rock), 0.25f * (0.1f + 3.f * z.rock), 0.2f * (0.1f + 2.f * z.dune), 0.3f};
        const float tot = w[0] + w[1] + w[2] + w[3] + w[4];
        float acc = 0.f;
        DesStand st{4, 0.f};
        for (int k = 0; k < 5; k++) {
            acc += w[k] / tot;
            if (u <= acc) { st.type = k; break; }
        }
        const float dd = (dStandD.GetNoise((float)x, (float)y) + 1.f) / 0.85f;  // 0 at the cell's heart .. 1 and over at its edge
        st.core = 1.f - (dd < 0.f ? 0.f : dd > 1.f ? 1.f : dd);
        return st;
    };
    // how much more (or less) of a plant kind grows here than the even scatter would give: thick in a stand of that kind, thin elsewhere
    auto standFac = [&](const DesStand& st, int kind) {
        const float f = st.type == kind ? 0.55f + 3.7f * st.core : 0.2f;
        return 1.f + tune.dStandAmt * (f - 1.f);
    };


    // ---- the swamp, v2 (GEN_V2_SWAMP, opt-in). Off, every expression below is exactly the old one.
    //   zones    : two OpenSimplex2 fields under a domain warp split the map into lagoons (deep bog ringed by murk), hummock forest (dark ground, dead trees,
    //              fungus) and open mire (mud, pools, reeds), as soft 0..1 weights
    //   lagoons  : the bog is a cut on a warped fBm (a low frequency, so a few big lagoons with lobes and inlets), tidied afterwards: single-tile specks and
    //              one-tile slivers fill in, and bogs under a few tiles become murk (swampTidy)
    //   streams  : carved after the landmarks (3c): the biggest lagoons are joined by a spanning tree of meandering murk streams, a few tiles wide
    //   forest   : its own field (not the pool field), so the hummock forest comes as zones of its own that the pools do not riddle
    //   stands   : Voronoi cells, each one kind of cover (dead-wood, reed bed, fungus patch, bubbling mud, bare), thickest at the cell's core
    const bool wv2 = map == B_SWAMP && (genOff & GEN_V2_SWAMP) != 0;
    FastNoiseLite wLag(S + 7501), wMire(S + 7502), wFor(S + 7503), wZWarp(S + 7504), wForZ(S + 7507), wMeander(S + 7509), wStand(S + 7508), wStandD(S + 7508), wRegA(S + 7510), wRegB(S + 7511);
    if (wv2) {
        fbm3(wRegA, 0.007f); fbm3(wRegB, 0.0065f);  // swamp regions: a very slow pair of fields (features ~ 100 tiles), so that one part of a map is drowned country and another is dry woods
        fbm3(wLag, tune.wZoneFreq * 0.9f * tune.wLagScale); fbm3(wMire, tune.wZoneFreq * 1.0f); fbm3(wFor, tune.wZoneFreq * 1.3f); fbm3(wForZ, tune.wZoneFreq * 0.8f);  // (OpenSimplex2 at the old value noise's frequency gives features about half the size, hence the lower numbers)
        warper(wZWarp, tune.wZoneWarp, 0.02f);
        wMeander.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); wMeander.SetFrequency(0.10f);
        wStand.SetNoiseType(FastNoiseLite::NoiseType_Cellular); wStand.SetCellularReturnType(FastNoiseLite::CellularReturnType_CellValue);
        wStand.SetFrequency(tune.wStandFreq); wStand.SetCellularJitter(1.f);
        wStandD.SetNoiseType(FastNoiseLite::NoiseType_Cellular); wStandD.SetCellularReturnType(FastNoiseLite::CellularReturnType_Distance);
        wStandD.SetFrequency(tune.wStandFreq); wStandD.SetCellularJitter(1.f);
    }
    // regions (wRegions; 0 = off, the zones below are then the same everywhere): each seed has a character of its own (drowned, balanced or dry: three hashed biases)
    // and the map has wet and dry regions on top of it, which move the lagoon cut, the pool cut and the forest cut together
    auto swHash = [&](uint32_t k) {
        uint32_t v = (uint32_t)S * 2654435761u + k * 40503u;
        v ^= v >> 15; v *= 2246822519u; v ^= v >> 13; v *= 3266489917u; v ^= v >> 16;
        return (float)(v & 0xffffu) / 65535.f * 2.f - 1.f;
    };
    struct SwReg { float cut, pool, forest; };  // the lagoon cut, a shift of the pool cut (negative = more pools), a shift of the forest cut (negative = more hummock forest)
    auto swReg = [&](float wx, float wy) {
        SwReg r{tune.wBogCut, 0.f, 0.f};
        if (wv2) { r.cut -= 0.07f * tune.wWater; r.pool -= 0.05f * tune.wWater; r.forest += 0.03f * tune.wWater; }  // the water level: up floods lagoons and pools and thins the hummock forest, down drains them
        const float R = tune.wRegions;
        if (!wv2 || R < 0.001f) return r;
        const float a = std::max(-1.f, std::min(1.f, (fn01(wRegA, wx, wy) - 0.5f) * 4.f)), b = std::max(-1.f, std::min(1.f, (fn01(wRegB, wx, wy) - 0.5f) * 4.f));  // -1 dry .. 1 wet, and -1 open .. 1 wooded (a slow fBm only swings about +-0.25, hence the stretch)
        r.cut -= R * (0.085f * a + 0.045f * swHash(1));
        r.pool = -R * (0.06f * a + 0.03f * swHash(2));
        r.forest = -R * (0.09f * b + 0.04f * swHash(3));
        return r;
    };
    struct SwZ { float lagoon, forest, mire; };
    auto swampZone = [&](int x, int y) {
        auto ss = [](float e0, float e1, float v) { const float t = v < e0 ? 0.f : v > e1 ? 1.f : (v - e0) / (e1 - e0); return t * t * (3.f - 2.f * t); };
        float wx = (float)x, wy = (float)y;
        wZWarp.DomainWarp(wx, wy);
        const float a = fn01(wLag, wx, wy), b = fn01(wForZ, wx, wy);
        const SwReg rg = swReg(wx, wy);
        SwZ z;
        z.lagoon = ss(rg.cut - 0.16f, rg.cut - 0.04f, a);
        const float open = 1.f - z.lagoon;
        z.forest = open * ss(0.50f + rg.forest, 0.58f + rg.forest, b);
        z.mire = open * (1.f - z.forest);
        return z;
    };
    struct SwStand { int type; float core; };  // type 0 dead-wood, 1 reed bed, 2 fungus patch, 3 bubbling mud, 4 bare
    auto swampStand = [&](int x, int y, const SwZ& z) {
        const float u = wStand.GetNoise((float)x, (float)y) * 0.5f + 0.5f;
        const float w[5] = {0.25f * (0.2f + 2.f * z.forest + 0.3f * z.mire), 0.25f * (0.3f + 1.5f * z.lagoon + 1.f * z.mire), 0.2f * (0.1f + 2.5f * z.forest), 0.2f * (0.1f + 1.5f * z.mire), 0.3f};
        const float tot = w[0] + w[1] + w[2] + w[3] + w[4];
        float acc = 0.f;
        SwStand st{4, 0.f};
        for (int k = 0; k < 5; k++) {
            acc += w[k] / tot;
            if (u <= acc) { st.type = k; break; }
        }
        const float dd = (wStandD.GetNoise((float)x, (float)y) + 1.f) / 0.85f;
        st.core = 1.f - (dd < 0.f ? 0.f : dd > 1.f ? 1.f : dd);
        return st;
    };
    auto swFac = [&](const SwStand& st, int kind) {
        const float f = st.type == kind ? 0.55f + 3.7f * st.core : 0.2f;
        return 1.f + tune.wStandAmt * (f - 1.f);
    };

    // ---- the mountains, v2 (GEN_V2_MOUNTAIN, opt-in). Off, every expression below is exactly the old one.
    //   zones   : two warped OpenSimplex2 fields (plus the old slope from the gate to the far west edge, now only a lean) split the map into alpine meadow,
    //             scree slopes and high crags, as soft 0..1 weights
    //   massifs : a cut on a warped fBm, lower in the crags, so rock comes as big masses where the crags are
    //   ridges  : a level set of a warped single-octave field (curving lines) broken by a gap field, with no band where the field is flat (so lines end, not blob)
    //   meadow  : the alpine grass is a cut on a warped field leaning to the east, so its outline lobes
    //   stands  : Voronoi cells, each one kind of cover (pine grove, boulder field, scree, flower meadow, bare), thickest at the cell's core
    const bool mv2 = map == B_MOUNTAIN && (genOff & GEN_V2_MOUNTAIN) != 0;
    // The Summit Cairn stands where the mountain is highest, so its place is chosen from the seed BEFORE the ground is laid (the altitude below is a dome round it).
    // The caves are dealt later (2d), clear of it. GEN_FIXED_LANDMARKS: the old place (30, 84).
    int summitTx = 30, summitTy = 84;
    if (mv2 && !(genOff & GEN_FIXED_LANDMARKS)) {
        Rng sr(seed * 2246822519u + 0x5A17u);
        summitTx = sr.irange(14, 46), summitTy = sr.irange(40, 128);
    }
    FastNoiseLite mA(S + 7601), mB(S + 7602), mZWarp(S + 7603), mMass(S + 7604), mMWarp(S + 7605), mRidge(S + 7606), mRWarp(S + 7607), mGap(S + 7608), mMeadow(S + 7609), mTree(S + 7610),
        mStand(S + 7611), mStandD(S + 7611), mAlt(S + 7612), mSnow(S + 7613), mRange(S + 7615), mEnv(S + 7616), mDir(S + 7617), mHF(S + 7618);
    if (mv2) {
        fbm3(mA, tune.mZoneFreq * 0.75f); fbm3(mB, tune.mZoneFreq * 0.8f); warper(mZWarp, tune.mZoneWarp, 0.02f);
        fbm3(mMass, 0.032f); warper(mMWarp, 6.f, 0.035f);
        fbm3(mRidge, 0.03f); mRidge.SetFractalType(FastNoiseLite::FractalType_None); warper(mRWarp, tune.mRidgeWarp, 0.04f);
        fbm3(mGap, 0.05f);
        fbm3(mRange, 0.030f); mRange.SetFractalType(FastNoiseLite::FractalType_None);  // the spines: the zero contour of this field, in a frame turned to the range direction and stretched along it
        fbm3(mEnv, 0.022f);                                                          // how bold a range is here
        fbm3(mDir, 0.012f);                                                          // how far the range direction swings
        fbm3(mHF, 0.22f);                                                            // crag detail on the edges
        fbm3(mMeadow, 0.03f);
        fbm3(mTree, 0.035f);
        fbm3(mAlt, tune.mAltFreq); mAlt.SetFractalOctaves(std::max(1, (int)lroundf(tune.mAltOct))); mAlt.SetFractalGain(tune.mAltGain);
        fbm3(mSnow, 0.07f);
        mStand.SetNoiseType(FastNoiseLite::NoiseType_Cellular); mStand.SetCellularReturnType(FastNoiseLite::CellularReturnType_CellValue);
        mStand.SetFrequency(tune.mStandFreq); mStand.SetCellularJitter(1.f);
        mStandD.SetNoiseType(FastNoiseLite::NoiseType_Cellular); mStandD.SetCellularReturnType(FastNoiseLite::CellularReturnType_Distance);
        mStandD.SetFrequency(tune.mStandFreq); mStandD.SetCellularJitter(1.f);
    }
    struct MtZ { float crag, meadow, scree, mw, alt; };  // mw: the raw meadow score (the ground reads it for grass and dark grass); alt: how high the ground stands, 0 (the valley by the gate) .. 1 (the summit)
    auto mountainZone = [&](int x, int y) {
        auto ss = [](float e0, float e1, float v) { const float t = v < e0 ? 0.f : v > e1 ? 1.f : (v - e0) / (e1 - e0); return t * t * (3.f - 2.f * t); };
        float wx = (float)x, wy = (float)y;
        mZWarp.DomainWarp(wx, wy);
        // altitude: the lean of the whole range towards the west, broad swells of its own, and a dome round the summit (about 30 tiles across, a little squashed north-south)
        const float dd = hypotf((float)(x - summitTx), 1.2f * (float)(y - summitTy)) / std::max(4.f, tune.mDomeSize);
        const float alt = std::min(1.f, tune.mAltLean * (1.f - x / (float)(MW - 1)) + tune.mAltNoise * fn01(mAlt, wx, wy) + tune.mDomeAmp * expf(-dd * dd));
        const float a = fn01(mA, wx, wy), b = fn01(mB, wx, wy);
        MtZ z;
        z.alt = alt;
        z.crag = ss(0.54f, 0.62f, a + 0.35f * (alt - 0.5f));
        z.mw = fn01(mMeadow, wx, wy) + 0.30f * (0.35f - alt) - 0.10f * z.crag;
        z.meadow = ss(0.50f, 0.60f, z.mw) * (1.f - z.crag);
        z.scree = (1.f - z.crag) * (1.f - z.meadow) * ss(0.48f, 0.56f, b);
        return z;
    };
    struct MtStand { int type; float core; };  // type 0 pine grove, 1 boulder field, 2 scree, 3 flower meadow, 4 bare
    auto mountainStand = [&](int x, int y, const MtZ& z) {
        const float u = mStand.GetNoise((float)x, (float)y) * 0.5f + 0.5f;
        const float w[5] = {0.25f * (0.2f + 2.f * z.meadow + 0.4f * z.scree), 0.2f * (0.1f + 2.5f * z.crag + 0.3f * z.scree), 0.25f * (0.1f + 1.5f * z.scree + 0.6f * z.crag), 0.2f * (0.1f + 2.f * z.meadow), 0.3f};
        const float tot = w[0] + w[1] + w[2] + w[3] + w[4];
        float acc = 0.f;
        MtStand st{4, 0.f};
        for (int k = 0; k < 5; k++) {
            acc += w[k] / tot;
            if (u <= acc) { st.type = k; break; }
        }
        const float dd = (mStandD.GetNoise((float)x, (float)y) + 1.f) / 0.85f;
        st.core = 1.f - (dd < 0.f ? 0.f : dd > 1.f ? 1.f : dd);
        return st;
    };
    // What the ground is at a tile when it is not rock: snow in patches on the highest ground (the snow line wanders with the noise), packed snow round their edges, then meadow
    // or plain stone. The ground function ends here, and so does every place that clears rock away (a landmark's clearing, a trail's margin, the tidy-up): what lies under a cleared
    // cliff is what the ground round it is, so the summit's clearing is snow in the snow and not a bare slab.
    auto mtOpen = [&](int x, int y) -> uint8_t {
        const MtZ z = mountainZone(x, y);
        const float snowLine = z.alt + tune.mSnowWobble * (fn01(mSnow, (float)x, (float)y) - 0.5f);
        if (snowLine > tune.mSnowLine) return T_SNOW;
        if (snowLine > tune.mSnowLine - tune.mSnowPack) return T_SNOWP;
        if (z.mw > 0.55f) return z.mw > 0.70f ? T_DARK : T_GRASS;
        return T_STONE;
    };
    auto mtFac = [&](const MtStand& st, int kind) {
        const float f = st.type == kind ? 0.55f + 3.7f * st.core : 0.2f;
        return 1.f + tune.mStandAmt * (f - 1.f);
    };

    // ------------------------------------------------------------ 0. snowfield zoning
    // Two slow noise fields split the snowfield into zones a few dozen tiles across: dense forest, open tundra, drifted slopes and rocky
    // outcrops. Each zone is a 0..1 weight with soft edges, so they blend into one another; tundra is whatever the other three leave.
    // The ground, the trees, the rocks and the ground detail below all read these weights.
    struct SnowZ { float forest, rock, slope, tundra; };
    auto snowZone = [&](int x, int y) {
        auto ss = [](float e0, float e1, float v) { const float t = v < e0 ? 0.f : v > e1 ? 1.f : (v - e0) / (e1 - e0); return t * t * (3.f - 2.f * t); };
        float a, b;
        if (sv2) {
            float wx = (float)x, wy = (float)y;
            sZWarp.DomainWarp(wx, wy);
            a = fn01(sZA, wx, wy);
            b = fn01(sZB, wx, wy);
        } else {
            a = fbm(x * 0.0364f + 5.f, y * 0.0364f + 17.f, S + 331);
            b = fbm(x * 0.0448f + 31.f, y * 0.0448f + 3.f, S + 332);
        }
        SnowZ z;
        z.forest = ss(0.55f, 0.63f, a);
        if (sv2) z.forest *= 1.f - 0.55f * coldAt(x, y);  // the cold thins the forest: the far corners are open tundra
        const float open = 1.f - z.forest;
        z.rock = open * ss(0.52f, 0.60f, b);
        z.slope = open * ss(0.52f, 0.60f, 1.f - b);
        z.tundra = open * (1.f - z.rock) * (1.f - z.slope);
        return z;
    };

    // ------------------------------------------------------------ 1. ground of a biome map
    auto groundFor = [&](int b, int x, int y) -> uint8_t {
        switch (b) {
            case B_DESERT: {
                if (dv2) {
                    const DesZ z = desertZone(x, y);
                    float wx = (float)x, wy = (float)y;
                    dRWarp.DomainWarp(wx, wy);
                    if (fn01(dRock, wx, wy) > tune.dRockCut - 0.16f * z.rock) return T_STONE;
                    return duneAt(x, y, z.dune, nullptr) ? T_DUNE : T_SAND;
                }
                float d = fbm(x * 0.06f, y * 0.12f, S + 101);
                float rk = fbm(x * 0.08f + 40.f, y * 0.08f + 40.f, S + 103);
                if (rk > 0.68f) return T_STONE;
                if (d > 0.56f) return T_DUNE;
                return T_SAND;
            }
            case B_SWAMP: {
                if (wv2) {
                    const SwZ z = swampZone(x, y);
                    float wx = (float)x, wy = (float)y;
                    wZWarp.DomainWarp(wx, wy);
                    const SwReg rg = swReg(wx, wy);
                    if (fn01(wLag, wx, wy) > rg.cut) return T_BOG;  // a lagoon: deep, impassable
                    if (fn01(wMire, wx, wy) > 0.565f + rg.pool + 0.11f * z.forest - 0.07f * z.lagoon) return T_MURK;  // pools: more in the open mire, ringing the lagoons, few in the forest
                    if (fn01(wFor, wx, wy) > 0.60f + rg.forest - 0.16f * z.forest + 0.05f * z.mire) return T_DARK;  // hummocks of dark ground, thickest in the forest zone
                    return T_MUD;
                }
                float bg = fbm(x * 0.055f, y * 0.055f, S + 202);
                float mr = fbm(x * 0.07f, y * 0.07f, S + 201);
                float dk = fbm(x * 0.09f, y * 0.09f, S + 203);
                if (bg > 0.64f) return T_BOG;
                if (mr > 0.53f) return T_MURK;
                if (dk > 0.55f) return T_DARK;
                return T_MUD;
            }
            case B_SNOW: {
                // packed snow lies in long wind-streaked drifts: the coordinates are bent by a slow noise, then stretched along the wind (x), so the
                // patches come out as tapered streaks with ragged ends instead of round blobs
                float p;
                if (sv2) {
                    float qx = (float)x, qy = (float)y;
                    sDWarp.DomainWarp(qx, qy);
                    p = fn01(sDrift, qx * 0.035f, qy * 0.085f);
                } else {
                    const float wx = fbm(x * 0.05f + 3.f, y * 0.05f + 7.f, S + 321) - 0.5f, wy = fbm(x * 0.05f + 11.f, y * 0.05f + 2.f, S + 322) - 0.5f;
                    p = fbm((x + wx * 16.f) * 0.035f, (y + wy * 16.f) * 0.085f, S + 301);
                }
                // thin ridges of snow-capped rock with gaps in them (the same recipe as the mountains' ridge lines); trails and plazas cut through
                float ridge, gap;
                if (sv2) {
                    float qx = (float)x, qy = (float)y;
                    sRWarp.DomainWarp(qx, qy);
                    const float r0 = sRidge.GetNoise(qx, qy);
                    ridge = 0.5f + tune.sRidgeK * r0;
                    gap = fn01(sGap, (float)x, (float)y);
                    // where the field is nearly flat (a saddle, where two lines would cross, or a peak) the band swells into a blob: leave a gap there, so a ridge ends instead
                    const float gx = sRidge.GetNoise(qx + 1.f, qy) - r0, gy = sRidge.GetNoise(qx, qy + 1.f) - r0;
                    if (tune.sRidgeK * sqrtf(gx * gx + gy * gy) < tune.sRidgeMinGrad) gap = 1.f;
                } else {
                    ridge = fbm(x * 0.065f, y * 0.065f, S + 311);
                    gap = fbm(x * 0.08f + 9.f, y * 0.08f + 9.f, S + 312);
                }
                if (!plateaus && fabsf(ridge - 0.5f) < tune.snowRidgeW && gap < tune.snowRidgeGap) return T_CLIFF;  // a band a few tiles wide: the tidy-up in 5b thins it to a line
                const SnowZ z = snowZone(x, y);  // drifted slopes pack more, the wind-scoured tundra less
                const float PTH = tune.snowPack;
                return p > PTH - (0.13f * z.slope - 0.05f * z.tundra) ? T_SNOWP : T_SNOW;
            }
            default: {  // mountains: cliff massifs, thin ridge lines with gaps, alpine meadows near the gate (the east side)
                if (mv2) {
                    const MtZ z = mountainZone(x, y);
                    const float alt = z.alt;
                    mtAlt[y][x] = (uint8_t)lroundf(std::min(1.f, std::max(0.f, alt)) * 255.f);
                    float wx = (float)x, wy = (float)y;
                    mMWarp.DomainWarp(wx, wy);
                    if (tune.mRanges > 0.5f) {
                        // Ranges. The spine field is sampled in a frame turned to the range direction (which drifts with the mDir noise) and stretched 2.6 times along it, so the contours
                        // run long and mostly one way, with the odd bend; the spine is where the field's zero contour is, and its half-width (in tiles, from the field and its slope, so a
                        // saddle does not swell into a blob) grows with the altitude and with how bold the range is there: a thin crest on the low ground, a broad massif up high.
                        // Passes: the noise that gaps a thin ridge gaps a broad one far less. The edge is roughened by +-0.4 tile of crag noise.
                        auto spine = [&](float px, float py) {
                            float qx = px, qy = py;
                            mRWarp.DomainWarp(qx, qy);
                            const float th = (tune.mRangeDir + 38.f * (fn01(mDir, px, py) - 0.5f) * 2.f) * 0.0174533f, cs = cosf(th), sn = sinf(th);
                            const float u = (cs * qx + sn * qy) / 2.4f, v = -sn * qx + cs * qy;
                            return mRange.GetNoise(u, v);
                        };
                        const float n0 = spine((float)x, (float)y), nx = spine(x + 1.f, (float)y) - n0, ny = spine((float)x, y + 1.f) - n0;
                        const float slope = std::max(0.004f, sqrtf(nx * nx + ny * ny));
                        const float env = fn01(mEnv, (float)x, (float)y);
                        const float bold = std::min(1.f, std::max(0.f, (env + 0.55f * (alt - 0.4f) + 0.35f * z.crag - 0.40f) / 0.38f));
                        const float hw = (0.3f + 4.2f * bold * bold) * (tune.mRidgeW / 0.035f) * (bold > 0.02f ? 1.f : 0.f) + 0.8f * (fn01(mHF, (float)x, (float)y) - 0.5f);
                        const float gap = fn01(mGap, (float)x, (float)y) - 0.08f * z.crag;
                        if (fabsf(n0) / slope < hw && gap < 0.58f + 0.34f * bold) return T_CLIFF;
                    } else {
                    if (fn01(mMass, wx, wy) > tune.mMassifCut + 0.09f - 0.20f * alt - 0.07f * z.crag) return T_CLIFF;  // massifs: bigger and commoner in the crags and the higher the ground
                    float qx = (float)x, qy = (float)y;
                    mRWarp.DomainWarp(qx, qy);
                    const float r0 = mRidge.GetNoise(qx, qy);
                    float gap = fn01(mGap, (float)x, (float)y) - 0.08f * z.crag;
                    const float gx = mRidge.GetNoise(qx + 1.f, qy) - r0, gy = mRidge.GetNoise(qx, qy + 1.f) - r0;
                    if (0.22f * sqrtf(gx * gx + gy * gy) < 0.016f) gap = 1.f;  // nearly flat: a saddle or a peak, where a band would swell into a blob
                    if (fabsf(0.22f * r0) < tune.mRidgeW && gap < 0.58f) return T_CLIFF;
                    }
                    return mtOpen(x, y);
                }
                float alt = 1.f - x / (float)(MW - 1);  // 0 next to the gate, 1 at the far west edge
                float m = fbm(x * 0.055f, y * 0.055f, S + 403);
                float ridge = fbm(x * 0.07f, y * 0.07f, S + 402);
                float gap = fbm(x * 0.12f + 9.f, y * 0.12f + 9.f, S + 404);
                float meadow = fbm(x * 0.07f + 50.f, y * 0.07f + 50.f, S + 401);
                if (m > 0.66f - 0.05f * alt) return T_CLIFF;
                if (fabsf(ridge - 0.5f) < 0.03f && gap < 0.56f) return T_CLIFF;
                if (alt < 0.5f && meadow > 0.52f - alt * 0.25f) return meadow > 0.64f ? T_DARK : T_GRASS;
                return T_STONE;
            }
        }
    };
    // ---- the home forest, v2 (GEN_V2, opt-in): the same layers (density, moisture, glades, flower fields, lakes, brooks) read FastNoiseLite instead of
    // the value noise. Off, every function below is exactly the old expression, so existing seeds keep their forest tile for tile.
    //   density  : domain-warped OpenSimplex2 fBm (gain calibrated to the old field's spread), so thickets and clearings flow instead of blobbing;
    //              blended back into the old field over 22 tiles next to the village, so the ground meets the original area without a seam
    //   moisture : Voronoi "stands" (cell value, warped) plus the old field's gentle slope: moss, needle and leaf-litter floors come in distinct stands
    //   edges    : glades, flower fields and lakes are ellipses in a warped space, so their outlines lobe and wander instead of being rounded blobs
    //   brooks   : the meander follows a smooth noise at the brook's position instead of a sine of the step count
    const bool v2 = (genOff & GEN_V2) != 0;
    FastNoiseLite fnDens(S + 7101), fnDensWarp(S + 7102), fnStand(S + 7103), fnStandWarp(S + 7105), fnEdge(S + 7104), fnBrook(S + 7106);
    fnDens.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); fnDens.SetFractalType(FastNoiseLite::FractalType_FBm);
    fnDens.SetFractalOctaves(3); fnDens.SetFrequency(tune.fDensFreq);
    fnDensWarp.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2); fnDensWarp.SetDomainWarpAmp(tune.fDensWarp); fnDensWarp.SetFrequency(0.025f);
    fnDensWarp.SetFractalType(FastNoiseLite::FractalType_DomainWarpProgressive); fnDensWarp.SetFractalOctaves(2);
    fnStand.SetNoiseType(FastNoiseLite::NoiseType_Cellular); fnStand.SetCellularReturnType(FastNoiseLite::CellularReturnType_CellValue);
    fnStand.SetFrequency(tune.fStandFreq); fnStand.SetCellularJitter(1.f);
    fnStandWarp.SetDomainWarpType(FastNoiseLite::DomainWarpType_OpenSimplex2); fnStandWarp.SetDomainWarpAmp(tune.fStandWarp); fnStandWarp.SetFrequency(0.045f);
    fnEdge.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); fnEdge.SetFrequency(tune.fEdgeFreq);
    fnBrook.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); fnBrook.SetFrequency(0.12f);
    FastNoiseLite fnJit(S + 7111), fnReach(S + 7112), fnBank(S + 7113);  // the fine edge work: floor jitter, how wide the damp shore is, the brook's frayed bank
    fnJit.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); fnJit.SetFrequency(0.3f);
    fnReach.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); fnReach.SetFrequency(0.35f);
    fnBank.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); fnBank.SetFrequency(0.4f);
    // the ground detail (v2): flower drifts in glades, one colour per stand in flower fields, grove clumping, pine / oak stands
    FastNoiseLite fnPatch(S + 7107), fnFlowerCol(S + 7108), fnGrove(S + 7109), fnStandPine(S + 7110);
    fnPatch.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); fnPatch.SetFractalType(FastNoiseLite::FractalType_FBm); fnPatch.SetFractalOctaves(3); fnPatch.SetFrequency(0.22f);
    fnFlowerCol.SetNoiseType(FastNoiseLite::NoiseType_Cellular); fnFlowerCol.SetCellularReturnType(FastNoiseLite::CellularReturnType_CellValue); fnFlowerCol.SetFrequency(0.14f);
    fnGrove.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); fnGrove.SetFractalType(FastNoiseLite::FractalType_FBm); fnGrove.SetFractalOctaves(3); fnGrove.SetFrequency(0.13f);
    fnStandPine.SetNoiseType(FastNoiseLite::NoiseType_Cellular); fnStandPine.SetCellularReturnType(FastNoiseLite::CellularReturnType_CellValue); fnStandPine.SetFrequency(0.09f);
    auto coreGap = [&](float x, float y) {  // tiles from the original area's rectangle (0 inside it)
        const float dx = std::max(std::max(COX - x, x - (COX + CW - 1)), 0.f), dy = std::max(std::max(COY - y, y - (COY + CH - 1)), 0.f);
        return hypotf(dx, dy);
    };
    auto farFromCore = [&](float x, float y) { const float t = std::min(1.f, coreGap(x, y) / 22.f); return t * t * (3.f - 2.f * t); };
    auto dens = [&](float x, float y) {  // the forest's density: the old field, or its FastNoiseLite replacement
        const float old = fbm((x - COX) * 0.08f, (y - COY) * 0.08f, S + 1);
        if (!v2) return old;
        float wx = x, wy = y;
        fnDensWarp.DomainWarp(wx, wy);
        const float nv = 0.485f + 0.412f * fnDens.GetNoise(wx, wy);
        return old + (nv - old) * farFromCore(x, y);
    };
    auto moist = [&](float x, float y) {  // the wet / dry field: the old one, or Voronoi stands over its slope
        const float old = fbm((x - COX) * 0.045f, (y - COY) * 0.045f, S + 31);
        if (!v2) return old;
        float wx = x, wy = y;
        fnStandWarp.DomainWarp(wx, wy);
        const float nv = 0.5f + 0.26f * fnStand.GetNoise(wx, wy) + (old - 0.5f) * 0.5f;
        return old + (nv - old) * farFromCore(x, y);
    };
    // an ellipse test in a warped space: < 1 is inside. amp is how far (in tiles) the outline may wander.
    auto warpedQ = [&](float x, float y, float cx, float cy, float rx, float ry, float amp) {
        const float ox = x + fnEdge.GetNoise(x, y) * amp, oy = y + fnEdge.GetNoise(x + 211.f, y - 97.f) * amp;
        const float dx = (ox - cx) / rx, dy = (oy - cy) / ry;
        return dx * dx + dy * dy;
    };
    if (home) {  // (kept for the tests, which classify open country and forest by the same field the trees were placed with)
        homeDens.assign((size_t)MW * MH, 0.f);
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) homeDens[(size_t)y * MW + x] = dens((float)x, (float)y);
    } else homeDens.clear();
    // The home forest's floor from two fields. DENSITY is the field that has always set the trees' density (S + 1; its high end is the dark
    // thickets); MOISTURE (S + 31) is new. A fine jitter frays the borders so patches do not come out as smooth blobs.
    //   dense + wet -> moss            dense + dry -> pine needles          dense, mid -> dark grass
    //   woodland edge + dry -> leaf litter (oak woods)    woodland edge + wet -> moss      the rest -> meadow grass
    // how deep inside a glade a tile is: < 1 is the open clearing, up to ~1.5 its thinned rim (the fine noise frays the edge). Returns the
    // lowest value over all glades; `which` is that glade (or -1). The glades themselves are chosen in the home block below.
    auto gladeQ = [&](int x, int y, int* which = nullptr) {
        float best = 99.f;
        int bi = -1;
        for (size_t i = 0; i < glades.size(); i++) {
            const Glade& g = glades[i];
            const float dx = (x - g.cx) / g.rx, dy = (y - g.cy) / g.ry;
            const float q0 = dx * dx + dy * dy;
            if (q0 > 3.2f) continue;
            const float q = v2 ? warpedQ((float)x, (float)y, g.cx, g.cy, g.rx, g.ry, tune.fGladeAmp * std::min(g.rx, g.ry)) + (fbm(x * 0.28f, y * 0.28f, S + 57) - 0.5f) * 0.25f
                               : q0 + (fbm(x * 0.28f, y * 0.28f, S + 57) - 0.5f) * 0.55f;
            if (q < best) { best = q; bi = (int)i; }
        }
        if (which) *which = bi;
        return best;
    };
    // the same idea for the flower fields: < 1 is the field itself (its edge is ragged, on a bigger scale than a glade's)
    auto fieldQ = [&](int x, int y) {
        float best = 99.f;
        for (const FlowerField& f : fields) {
            const float dx = (x - f.cx) / f.rx, dy = (y - f.cy) / f.ry;
            const float q0 = dx * dx + dy * dy;
            if (q0 > 2.6f) continue;
            best = std::min(best, v2 ? warpedQ((float)x, (float)y, f.cx, f.cy, f.rx, f.ry, tune.fFieldAmp * std::min(f.rx, f.ry)) + (fbm(x * 0.18f, y * 0.18f, S + 91) - 0.5f) * 0.25f
                                     : q0 + (fbm(x * 0.18f, y * 0.18f, S + 91) - 0.5f) * 0.5f);
        }
        return best;
    };
    auto homeFloor = [&](int x, int y) -> uint8_t {
        if (gladeQ(x, y) < 1.f || fieldQ(x, y) < 1.f) return T_GRASS;  // a clearing or a flower field is meadow
        const float jit = v2 ? fnJit.GetNoise((float)x, (float)y) * 0.035f : (fbm(x * 0.3f, y * 0.3f, S + 37) - 0.5f) * 0.07f;
        const float d = dens((float)x, (float)y) + jit;
        const float w = moist((float)x, (float)y) + jit;
        if (d > 0.60f) {
            if (w > 0.60f) return T_MOSS;
            if (w < 0.42f) return T_NEEDLES;
            return T_DARK;
        }
        if (d > 0.50f) {
            if (w < 0.44f) return T_LEAF;
            if (w > 0.64f) return T_MOSS;
        }
        return T_GRASS;
    };
    if (home) {  // the home forest around the original area: the same grass / dark-grass noise (continued from the area's own
                 // coordinates, so the meadows and thickets flow across its old edge without a seam), a few lakes
        struct Lake {
            float cx, cy, rx, ry;
        } lakes[] = {{30, 30, 12, 6}, {205, 28, 14, 7}, {30, 140, 12, 6}, {205, 142, 13, 6.5f}, {62, 84, 6, 9}, {180, 84, 6, 9}, {120, 20, 9, 4.5f}, {120, 150, 9, 4.5f}};
        if (!(genOff & GEN_NO_GLADES)) {   // ---- glades: ~14 clearings in the dense forest, away from the village, the lakes, the map edge and each other
            Rng gr(seed * 69061u + 555u);
            for (int att = 0; att < 4000 && glades.size() < 14; att++) {
                const float cx = gr.range(20.f, MW - 20.f), cy = gr.range(16.f, MH - 16.f);
                const float rx = gr.range(4.5f, 7.5f), ry = rx * gr.range(0.7f, 1.0f);
                const float wk = gr.f();  // (drawn every attempt, so the kinds do not depend on how many attempts failed)
                if (cx > COX - 8 && cx < COX + CW + 8 && cy > COY - 8 && cy < COY + CH + 8) continue;  // not by the village
                if (dens(cx, cy) < 0.5f) continue;                                                         // forest clearings only: dense forest around
                bool ok = true;
                for (auto& l : lakes)
                    if (hypotf((cx - l.cx) / (l.rx + rx + 3.f), (cy - l.cy) / (l.ry + ry + 3.f)) < 1.f) ok = false;
                for (auto& o : glades)
                    if (hypotf(cx - o.cx, cy - o.cy) < 24.f) ok = false;
                if (!ok) continue;
                // flowers 3, old oak 2, rune stone 1.5, mushroom ring 2, herb patch 2, hunter's rest 1.5 (out of 12)
                const int kind = wk < 0.25f ? GL_FLOWERS : wk < 0.417f ? GL_OAK : wk < 0.542f ? GL_STONE : wk < 0.708f ? GL_FUNGI : wk < 0.875f ? GL_HERBS : GL_CAMP;
                glades.push_back({cx, cy, rx, ry, kind});
            }
        }
        if (!(genOff & GEN_NO_FIELDS)) {   // ---- flower fields: 3 wide meadows in open country, away from the village, lakes, glades, the edge and each other
            Rng fr(seed * 31337u + 4242u);
            for (int att = 0; att < 3000 && fields.size() < 3; att++) {
                const float cx = fr.range(26.f, MW - 26.f), cy = fr.range(22.f, MH - 22.f);
                const float rx = fr.range(9.f, 13.f), ry = rx * fr.range(0.65f, 0.9f);
                if (cx > COX - 12 && cx < COX + CW + 12 && cy > COY - 12 && cy < COY + CH + 12) continue;  // not by the village
                if (dens(cx, cy) > 0.47f) continue;                                                        // open country only (not in the forest)
                bool ok = true;
                for (auto& l : lakes)
                    if (hypotf((cx - l.cx) / (l.rx + rx + 4.f), (cy - l.cy) / (l.ry + ry + 4.f)) < 1.f) ok = false;
                for (auto& g : glades)
                    if (hypotf(cx - g.cx, cy - g.cy) < g.rx + rx + 4.f) ok = false;
                for (auto& o : fields)
                    if (hypotf(cx - o.cx, cy - o.cy) < 40.f) ok = false;
                if (ok) fields.push_back({cx, cy, rx, ry});
            }
        }
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                if (inCore(x, y)) continue;
                uint8_t t = homeFloor(x, y);
                for (auto& l : lakes) {
                    float dx = (x - l.cx) / l.rx, dy = (y - l.cy) / l.ry;
                    if (v2 ? warpedQ((float)x, (float)y, l.cx, l.cy, l.rx, l.ry, tune.fLakeAmp) + (fbm(x * 0.22f, y * 0.22f, S + 7) - 0.5f) * 0.2f < 1.f
                           : dx * dx + dy * dy + (fbm(x * 0.22f, y * 0.22f, S + 7) - 0.5f) * 0.8f < 1.f) t = T_WATER;
                }
                tile[y][x] = t;
                biome[y][x] = B_HOME;
            }
        if (!(genOff & GEN_NO_STREAMS)) {   // ---- streams: ~9 brooks, each wandering from a spring in the wet forest to the nearest lake (they are shallow and walkable: a
            // path that meets one simply fords it). A path is only kept if it reaches a lake, so no brook ends in the middle of nowhere.
            Rng sr(seed * 40503u + 909u);
            auto nearVillage = [&](float x, float y, float m) { return x > COX - m && x < COX + CW + m && y > COY - m && y < COY + CH + m; };
            int made = 0;
            for (int att = 0; att < 900 && made < 9; att++) {
                const float sx = sr.range(14.f, MW - 14.f), sy = sr.range(12.f, MH - 12.f);
                const float amp = sr.range(0.8f, 1.5f), phase = sr.f() * 6.28f, freq = sr.range(0.16f, 0.30f);
                if (nearVillage(sx, sy, 6.f) || moist(sx, sy) < 0.5f) continue;  // springs are in the wet forest
                const Lake* tgt = nullptr;
                float bestD = 1e9f;
                for (auto& l : lakes) {
                    const float d = hypotf(l.cx - sx, l.cy - sy);
                    if (d >= 22.f && d < bestD) { bestD = d; tgt = &l; }
                }
                if (!tgt || bestD > 95.f) continue;
                bool crosses = false;  // the straight line to the lake must keep clear of the village
                for (int i = 0; i <= 40; i++)
                    if (nearVillage(sx + (tgt->cx - sx) * i / 40.f, sy + (tgt->cy - sy) * i / 40.f, 6.f)) crosses = true;
                if (crosses) continue;
                std::vector<std::pair<int, int>> path;
                float px = sx, py = sy, dirx = tgt->cx - sx, diry = tgt->cy - sy;
                { const float l0 = hypotf(dirx, diry); dirx /= l0; diry /= l0; }
                bool reached = false;
                for (int step = 0; step < 520 && !reached; step++) {
                    float tx = tgt->cx - px, ty = tgt->cy - py;
                    const float dist = hypotf(tx, ty);
                    tx /= dist; ty /= dist;
                    const float m = (v2 ? fnBrook.GetNoise(px, py) * tune.fBrookAmp * amp : sinf(step * freq + phase) * amp) * cl(dist / 16.f, 0.f, 1.f);  // the wander dies away near the lake
                    float vx = tx - ty * m * 0.8f, vy = ty + tx * m * 0.8f;
                    dirx = dirx * 0.65f + vx * 0.35f;
                    diry = diry * 0.65f + vy * 0.35f;
                    const float dl = hypotf(dirx, diry);
                    dirx /= dl; diry /= dl;
                    px += dirx * 0.8f;
                    py += diry * 0.8f;
                    const int ix = (int)px, iy = (int)py;
                    if (ix < 4 || iy < 4 || ix >= MW - 4 || iy >= MH - 4 || nearVillage(px, py, 3.f)) break;
                    if (tile[iy][ix] == T_WATER) { reached = true; break; }
                    if (!path.empty() && path.back().first != ix && path.back().second != iy) path.push_back({ix, path.back().second});  // keep the run 4-connected: no diagonal gaps
                    path.push_back({ix, iy});
                    const bool wide = (v2 ? 0.5f + 0.5f * fnBrook.GetNoise(step * 0.92f, (float)made * 59.f) : fbm(step * 0.11f, (float)made * 7.f, S + 73)) > 0.44f;  // about half the way the brook is two tiles wide
                    const bool horiz = fabsf(dirx) > fabsf(diry);
                    if (wide) path.push_back({horiz ? ix : ix + 1, horiz ? iy + 1 : iy});
                }
                if (!reached || path.size() < 24) continue;
                for (auto& pt : path)
                    if (tile[pt.second][pt.first] != T_WATER && !inCore(pt.first, pt.second)) tile[pt.second][pt.first] = T_SHALLOW;
                made++;
            }
        }
        // lake shores: the ground a tile or two from the water is mossy and damp (the shore is ragged: its width follows a fine noise)
        for (int y = 2; y < MH - 2; y++)
            for (int x = 2; x < MW - 2; x++) {
                if (inCore(x, y) || (tile[y][x] != T_GRASS && tile[y][x] != T_DARK)) continue;
                const int reach = (v2 ? fnReach.GetNoise((float)x, (float)y) > 0.f : fbm(x * 0.35f, y * 0.35f, S + 41) > 0.5f) ? 2 : 1;
                bool near = false;
                for (int dy = -reach; dy <= reach && !near; dy++)
                    for (int dx = -reach; dx <= reach; dx++)
                        if (tile[y + dy][x + dx] == T_WATER) { near = true; break; }
                if (!near && (v2 ? fnBank.GetNoise((float)x, (float)y) > -0.3f : fbm(x * 0.4f, y * 0.4f, S + 43) > 0.38f))  // a brook has a narrower, frayed damp bank
                    for (int dy = -1; dy <= 1 && !near; dy++)
                        for (int dx = -1; dx <= 1; dx++)
                            if (tile[y + dy][x + dx] == T_SHALLOW) { near = true; break; }
                if (near) tile[y][x] = T_MOSS;
            }
        // smoothing: noise leaves single-tile specks and one-tile spurs of a floor in the middle of another. A tile that is mostly surrounded
        // by one other floor (4 or more of its 8 neighbours, and at most 2 of its own kind) takes that floor. Three passes. Water banks, glades,
        // the village and everything that is not a floor are left alone.
        if (!(genOff & GEN_NO_SMOOTH)) {
            auto isFloor = [](uint8_t t) { return t == T_GRASS || t == T_DARK || t == T_LEAF || t == T_MOSS || t == T_NEEDLES || t == T_ROOTS; };
            for (int pass = 0; pass < 3; pass++) {
                std::vector<std::pair<int, uint8_t>> change;
                for (int y = 3; y < MH - 3; y++)
                    for (int x = 3; x < MW - 3; x++) {
                        const uint8_t t = tile[y][x];
                        if (!isFloor(t) || inCore(x, y) || gladeQ(x, y) < 1.5f) continue;
                        int n[T_SHALLOW + 1] = {};
                        bool wet = false;
                        for (int dy = -2; dy <= 2; dy++)
                            for (int dx = -2; dx <= 2; dx++) {
                                const uint8_t o = tile[y + dy][x + dx];
                                if (o == T_WATER || o == T_SHALLOW) wet = true;
                                if (abs(dx) <= 1 && abs(dy) <= 1 && (dx || dy) && isFloor(o)) n[o]++;
                            }
                        if (wet) continue;
                        int best = -1;
                        for (int k = 0; k <= T_SHALLOW; k++)
                            if (k != t && isFloor((uint8_t)k) && n[k] >= 4 && (best < 0 || n[k] > n[best])) best = k;
                        if (best >= 0 && n[t] <= 2) change.push_back({y * MW + x, (uint8_t)best});
                    }
                for (auto& c : change) tile[c.first / MW][c.first % MW] = c.second;
            }
        }
    } else {
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                biome[y][x] = (uint8_t)map;
                tile[y][x] = groundFor(map, x, y);
            }
        if (dv2) {  // the dune light, for the renderer: per tile, and DUNE_SUB x finer (the dune-sea weight between tile centres is interpolated)
            std::vector<float> zdg((size_t)MW * MH);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    int tn = 0;
                    const DesZ dz = desertZone(x, y);
                    zdg[(size_t)y * MW + x] = dz.dune;
                    duneAt((float)x, (float)y, dz.dune, &tn);
                    duneTone[y][x] = (int8_t)tn;
                    desFlat[y][x] = (uint8_t)(cl(dz.flat, 0.f, 1.f) * 255.f + 0.5f);
                    desRock[y][x] = (uint8_t)(cl(dz.rock, 0.f, 1.f) * 255.f + 0.5f);
                }
            // the zone weights are only read by the renderer's colour drift and ground detail: soften them (two box blurs, 4 tiles), or the sharp zone borders
            // would print as tile-grid steps in the colours
            for (uint8_t (*arr)[MW] : {desFlat, desRock}) {
                std::vector<float> A((size_t)MW * MH), B((size_t)MW * MH);
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) A[(size_t)y * MW + x] = arr[y][x];
                for (int pass = 0; pass < 2; pass++) {
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) {
                            float acc = 0.f;
                            for (int k = -4; k <= 4; k++) acc += A[(size_t)y * MW + std::max(0, std::min(MW - 1, x + k))];
                            B[(size_t)y * MW + x] = acc / 9.f;
                        }
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) {
                            float acc = 0.f;
                            for (int k = -4; k <= 4; k++) acc += B[(size_t)std::max(0, std::min(MH - 1, y + k)) * MW + x];
                            A[(size_t)y * MW + x] = acc / 9.f;
                        }
                }
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) arr[y][x] = (uint8_t)(A[(size_t)y * MW + x] + 0.5f);
            }
            constexpr int SB = DUNE_SUB;
            duneHi.assign((size_t)MW * SB * MH * SB, 0);
            duneRamp.assign((size_t)MW * SB * MH * SB, 0);
            for (int sy = 0; sy < MH * SB; sy++)
                for (int sx = 0; sx < MW * SB; sx++) {
                    const float px = (sx + 0.5f) / SB - 0.5f, py = (sy + 0.5f) / SB - 0.5f;  // in tile-centre units, like the tile samples above
                    const int x0 = (int)floorf(px), y0 = (int)floorf(py);
                    const float fx = px - x0, fy = py - y0;
                    auto Z = [&](int x, int y) { return zdg[(size_t)std::max(0, std::min(MH - 1, y)) * MW + std::max(0, std::min(MW - 1, x))]; };
                    const float zd = (Z(x0, y0) * (1.f - fx) + Z(x0 + 1, y0) * fx) * (1.f - fy) + (Z(x0, y0 + 1) * (1.f - fx) + Z(x0 + 1, y0 + 1) * fx) * fy;
                    int tn = 0;
                    duneAt(px, py, zd, &tn);
                    duneHi[(size_t)sy * MW * SB + sx] = (int8_t)tn;
                    duneRamp[(size_t)sy * MW * SB + sx] = (uint8_t)(duneRampOut > 0.f ? std::max(1.f, std::min(255.f, duneRampOut * 255.f)) : 0.f);
                }
        }
        if (dv2) duneAng = dAng;
        if (wv2) {  // swampTidy: the raw noise leaves single-tile specks and one-tile slivers (three separate cuts overlapping); fill them in, then drop the tiny bogs
            const int passes = (int)(tune.wSmooth + 0.5f);
            for (int ps = 0; ps < passes; ps++) {
                std::vector<std::pair<int, uint8_t>> chg;
                for (int y = 2; y < MH - 2; y++)
                    for (int x = 2; x < MW - 2; x++) {
                        const uint8_t c = tile[y][x];
                        if (c == T_BOG) continue;
                        const uint8_t nb[4] = {tile[y][x + 1], tile[y][x - 1], tile[y + 1][x], tile[y - 1][x]};
                        int diff = 0;
                        for (uint8_t q : nb) diff += q != c;
                        const bool cross = nb[0] != c && nb[1] != c && nb[2] != c && nb[3] != c;
                        if (diff < 3 && !cross) continue;
                        int cnt[(T_LAKE_MID + 1)] = {};
                        for (uint8_t q : nb) if (q != c && q != T_BOG) cnt[q]++;
                        int best = -1;
                        for (int k = 0; k < (T_LAKE_MID + 1); k++) if (cnt[k] > 0 && (best < 0 || cnt[k] > cnt[best])) best = k;
                        if (best >= 0) chg.push_back({y * MW + x, (uint8_t)best});
                    }
                for (auto& c : chg) tile[c.first / MW][c.first % MW] = c.second;
            }
            std::vector<uint8_t> seenB((size_t)MW * MH, 0);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (tile[y][x] != T_BOG || seenB[(size_t)y * MW + x]) continue;
                    std::vector<int> comp{y * MW + x};
                    seenB[(size_t)y * MW + x] = 1;
                    for (size_t qi = 0; qi < comp.size(); qi++) {
                        const int cx = comp[qi] % MW, cy = comp[qi] / MW;
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& d : d4) {
                            const int nx = cx + d[0], ny = cy + d[1];
                            if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || tile[ny][nx] != T_BOG || seenB[(size_t)ny * MW + nx]) continue;
                            seenB[(size_t)ny * MW + nx] = 1;
                            comp.push_back(ny * MW + nx);
                        }
                    }
                    if ((float)comp.size() < tune.wBogMin)
                        for (int c : comp) tile[c / MW][c % MW] = T_MURK;
                }
            // an island the lagoons close in on is no use to anyone (nobody can walk there): wade a ford (murk, two or three tiles wide) through the thinnest part of
            // the bog to the mainland, the way with the least bog to cross
            {
                std::vector<int> cid((size_t)MW * MH, -1);
                std::vector<int> csz;
                auto live = [&](int x, int y) { return x >= 3 && y >= 3 && x < MW - 3 && y < MH - 3; };
                for (int y = 3; y < MH - 3; y++)
                    for (int x = 3; x < MW - 3; x++) {
                        if (tile[y][x] == T_BOG || cid[(size_t)y * MW + x] >= 0) continue;
                        const int id = (int)csz.size();
                        std::vector<int> comp{y * MW + x};
                        cid[(size_t)y * MW + x] = id;
                        for (size_t qi = 0; qi < comp.size(); qi++) {
                            const int cx = comp[qi] % MW, cy = comp[qi] / MW;
                            const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                            for (auto& d : d4) {
                                const int nx = cx + d[0], ny = cy + d[1];
                                if (!live(nx, ny) || tile[ny][nx] == T_BOG || cid[(size_t)ny * MW + nx] >= 0) continue;
                                cid[(size_t)ny * MW + nx] = id;
                                comp.push_back(ny * MW + nx);
                            }
                        }
                        csz.push_back((int)comp.size());
                    }
                int main = 0;
                for (size_t i = 0; i < csz.size(); i++) if (csz[i] > csz[main]) main = (int)i;
                for (int id = 0; id < (int)csz.size(); id++) {
                    if (id == main || csz[id] < 10) continue;
                    std::vector<int> dist((size_t)MW * MH, 1 << 28), from((size_t)MW * MH, -1);
                    std::deque<int> dq;
                    for (int i = 0; i < MW * MH; i++)
                        if (cid[i] == id) dist[i] = 0, dq.push_back(i);
                    int hit = -1;
                    while (!dq.empty() && hit < 0) {
                        const int c = dq.front();
                        dq.pop_front();
                        const int cx = c % MW, cy = c / MW;
                        if (cid[c] == main) { hit = c; break; }
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& d : d4) {
                            const int nx = cx + d[0], ny = cy + d[1];
                            if (!live(nx, ny)) continue;
                            const int n = ny * MW + nx, w = tile[ny][nx] == T_BOG ? 1 : 0;
                            if (dist[c] + w >= dist[n]) continue;
                            dist[n] = dist[c] + w;
                            from[n] = c;
                            if (w) dq.push_back(n); else dq.push_front(n);
                        }
                    }
                    for (int c = hit; c >= 0 && cid[c] != id; c = from[c]) {
                        const int cx = c % MW, cy = c / MW;
                        for (int dy = -1; dy <= 0; dy++)
                            for (int dx = -1; dx <= 0; dx++)
                                if (live(cx + dx, cy + dy) && tile[cy + dy][cx + dx] == T_BOG) tile[cy + dy][cx + dx] = T_MURK;
                    }
                }
            }
        }
        if (map == B_SWAMP) {  // bog shores are shallow murk, not a hard edge
            for (int y = 1; y < MH - 1; y++)
                for (int x = 1; x < MW - 1; x++)
                    if (tile[y][x] == T_BOG) {
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& d : d4) {
                            uint8_t& n = tile[y + d[1]][x + d[0]];
                            if (n == T_MUD || n == T_DARK) n = T_MURK;
                        }
                    }
        }
        if (map == B_SNOW) {  // frozen lakes
            struct Lk {
                float cx, cy, rx, ry;
            } lk[] = {{60, 40, 11, 6}, {190, 50, 9, 5}, {30, 110, 8, 4.5f}, {160, 20, 7, 4}, {200, 140, 10, 5.5f}};
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++)
                    for (auto& l : lk) {
                        float dx = (x - l.cx) / l.rx, dy = (y - l.cy) / l.ry;
                        float d = dx * dx + dy * dy + (fbm(x * 0.22f, y * 0.22f, S + 307) - 0.5f) * 0.7f;
                        if (sv2) {  // an ellipse in a warped space: lobes and inlets
                            const float ox = x + sLake.GetNoise((float)x, (float)y) * tune.sLakeAmp, oy = y + sLake.GetNoise(x + 211.f, y - 97.f) * tune.sLakeAmp;
                            const float wdx = (ox - l.cx) / l.rx, wdy = (oy - l.cy) / l.ry;
                            d = wdx * wdx + wdy * wdy + sLakeJit.GetNoise((float)x, (float)y) * 0.1f;
                        }
                        if (d < 1.f) tile[y][x] = T_ICE;
                    }
        }
    }

    // ------------------------------------------------------------ 2. trails, hub plaza, gates
    // In every map the ring is the map's edge wall; the trails are cut through it by an explicit gap.
    auto trailTile = [&](int x, int y) {
        if (!inMap(x, y)) return;
        if (inRing(x, y)) return;
        if (mv2 && K(x, y) >= 3 && tile[y][x] == T_CLIFF) return;  // a cave's rock face is never cut by a trail
        if (wv2 && (tile[y][x] == T_BOG || tile[y][x] == T_MURK)) plank[y][x] = 1;  // a trail laid over water: a boardwalk (settled after the streams, below)
        tile[y][x] = biome[y][x] == B_SNOW ? T_SNOWP : T_DIRT;
        solid[y][x] = false;
        K(x, y) = 1;
        if (biome[y][x] == B_SNOW) snowTrail[y][x] = 1;
    };
    auto clearZone = [&](int cx, int cy, int rad) {
        for (int dy = -rad; dy <= rad; dy++)
            for (int dx = -rad; dx <= rad; dx++) {
                int x = cx + dx, y = cy + dy;
                if (!inMap(x, y) || inRing(x, y) || K(x, y) == 1) continue;
                if (mv2 && K(x, y) >= 3) continue;  // the mountain's trails leave a cave's rock face alone
                if (K(x, y) == 0) K(x, y) = 2;
                if (!(home && inCore(x, y)) && tileSolid(tile[y][x])) tile[y][x] = (mv2 && tile[y][x] == T_CLIFF) ? mtOpen(x, y) : baseGround(biome[y][x]);
            }
    };
    auto stampBlock = [&](int px, int py) {
        for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) trailTile(px + a, py + b);
        clearZone(px, py, 2);
        clearZone(px + 1, py + 1, 2);
    };
    auto carveLine = [&](float x0, float y0, float x1, float y1, float amp, int sk) {
        float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
        if (len < 1.f) return;
        float nx = -dy / len, ny = dx / len;
        int n = (int)len;
        for (int i = 0; i <= n; i++) {
            float t = i / len, w = sinf(i * 0.33f + sk) * amp * std::min(1.f, std::min((float)i, (float)(n - i)) / 6.f);
            stampBlock((int)(x0 + dx * t + nx * w), (int)(y0 + dy * t + ny * w));
        }
    };

    if (home) {
        // The four original paths, continued to the edge of the map with the same wiggle formula; where they meet the map's edge wall
        // the wall is opened (the gaps are the portals to the biome maps).
        const float vx = COX + 44, vy = COY + 30;
        const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int k = 0; k < 4; k++)
            for (int i = 30; i <= 125; i++) {
                float wig = sinf(i * 0.37f + k * 2.1f) * 1.6f;
                int px = (int)(vx + dirs[k][0] * i + (dirs[k][0] ? 0 : wig));
                int py = (int)(vy + dirs[k][1] * i + (dirs[k][1] ? 0 : wig));
                stampBlock(px, py);
            }
        for (size_t i = 0; i < props.size();) {
            const Prop& p = props[i];
            int tx = (int)(p.x / TS), ty = (int)(p.y / TS);
            bool tree = p.kind == P_OAK0 || p.kind == P_OAK1 || p.kind == P_PINE || p.kind == P_ROCK0 || p.kind == P_ROCK1;
            if (inMap(tx, ty) && K(tx, ty) != 0 && tree) {  // the trail clears the trees and rocks standing on it
                solid[ty][tx] = false;  // (rocks get their wider footprint later, in fitRocks)
                props.erase(props.begin() + i);
            } else
                i++;
        }
        for (size_t i = 0; i < decor.size();) {
            int tx = (int)(decor[i].x / TS), ty = (int)(decor[i].y / TS);
            if (inMap(tx, ty) && K(tx, ty) == 1) decor.erase(decor.begin() + i);
            else i++;
        }
    } else {
        // the gate: the trail starts just inside the edge wall at the gap and runs to the hub
        for (int i = 0; i < MD.nPortals; i++) {
            const TileRect& z = MD.portals[i].zone;
            const int side = MD.portals[i].side;  // the edge the gap is in
            const int gx = (z.x0 + z.x1) / 2, gy = (z.y0 + z.y1) / 2;
            const int ix = side == 0 ? MW - 3 : side == 3 ? 2 : gx, iy = side == 1 ? MH - 3 : side == 2 ? 2 : gy;
            carveLine((float)ix, (float)iy, (float)MD.hubTx, (float)MD.hubTy, 1.2f, 4 + map);
        }
        // hub plaza
        for (int dy = -4; dy <= 4; dy++)
            for (int dx = -4; dx <= 4; dx++)
                if (dx * dx + dy * dy <= 12) trailTile(MD.hubTx + dx, MD.hubTy + dy);
        clearZone(MD.hubTx, MD.hubTy, 6);
    }

    // cut every map's edge wall open at its gates (the gap tiles are the portal zones)
    for (int i = 0; i < MD.nPortals; i++) {
        const TileRect& z = MD.portals[i].zone;
        for (int y = z.y0; y <= z.y1; y++)
            for (int x = z.x0; x <= z.x1; x++) {
                tile[y][x] = biome[y][x] == B_SNOW ? T_SNOWP : T_DIRT;
                solid[y][x] = false;
                K(x, y) = 1;
            }
    }

    // ------------------------------------------------------------ helpers for landmarks
    auto clearDisc = [&](float cx, float cy, float rad, uint8_t kv) {
        for (int y = (int)(cy - rad) - 1; y <= (int)(cy + rad) + 1; y++)
            for (int x = (int)(cx - rad) - 1; x <= (int)(cx + rad) + 1; x++) {
                if (!inMap(x, y) || inRing(x, y) || K(x, y) == 1) continue;
                if (hypotf(x - cx, y - cy) > rad) continue;
                if (K(x, y) < kv) K(x, y) = kv;
                if (tileSolid(tile[y][x])) tile[y][x] = (mv2 && tile[y][x] == T_CLIFF) ? mtOpen(x, y) : baseGround(biome[y][x]);
                solid[y][x] = false;
            }
    };
    // The tiles a landmark's objects block. Trails are cut from the hub to the landmarks after the objects are placed, and a trail clears every
    // tile it runs over, which used to leave an object with no collision: you could walk through the Ice Fisher's Hut, some oasis palms and
    // standing stones. So every blocking tile is recorded here and blocked again once all the trails are cut (end of the landmark stage).
    std::vector<std::pair<int, int>> lmBlock;
    auto holdSolid = [&](int x, int y) {
        if (!inMap(x, y)) return;
        solid[y][x] = true;
        if (K(x, y) < 3) K(x, y) = 3;
        lmBlock.push_back({x, y});
    };
    // solid prop on a tile (w tiles wide, centred on tx)
    auto addP = [&](int kind, int tx, int ty, int w = 1, float ox = 8.f, float oy = 15.f) {
        props.push_back({kind, tx * TS + ox, ty * TS + oy, r.f() * 6.28f});
        for (int i = -(w / 2); i <= w / 2; i++) holdSolid(tx + i, ty);
    };
    auto addDecor = [&](int kind, float x, float y) { decor.push_back({kind, x, y, r.f() * 6.28f}); };
    auto addLandmark = [&](const char* name, int b, float tx, float ty) { landmarks.push_back({name, b, tx * TS + 8.f, ty * TS + 8.f, false}); };
    // trail between two points, each end stopping `ar` / `br` tiles short of its centre (the desert's trails are a spanning tree over the landmarks, so two
    // landmarks that lie in the same direction from the hub are not joined to it by two trails side by side)
    auto link = [&](float ax, float ay, float ar, float bx, float by, float br, int sk) {
        const float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
        if (len <= ar + br + 1) return;
        carveLine(ax + dx / len * ar, ay + dy / len * ar, bx - dx / len * br, by - dy / len * br, 1.4f, sk);
    };
    // trail from the hub towards a landmark, stopping `reach` tiles short of its centre
    auto spur = [&](float tx, float ty, float reach, int sk) {
        float hx = (float)MD.hubTx, hy = (float)MD.hubTy, dx = tx - hx, dy = ty - hy, len = sqrtf(dx * dx + dy * dy);
        if (len <= reach + 1) return;
        carveLine(hx, hy, tx - dx / len * reach, ty - dy / len * reach, 1.4f, sk);
    };
    // The mountain's trails (v2): not a ruler-straight line with a ripple on it but a path that bends over the whole way. Twenty candidate curves are tried (two
    // sine waves of different lengths and random phases, laid across the straight line and faded to nothing at both ends), and the one that crosses the least
    // cliff and stays inside the map is cut; so the trail goes round the massifs where it can and through a ridge (a pass) only where it must. The random
    // numbers come from a stream of their own, so nothing else on the map moves with it.
    auto windTrail = [&](float x0, float y0, float x1, float y1, float amp, int sk) {
        const float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
        if (len < 1.f) return;
        const float nx = -dy / len, ny = dx / len;
        const int n = std::max(1, (int)len);
        Rng wr(seed * 2654435761u + 0x3B7u + (uint32_t)sk * 977u);
        auto isCliff = [&](float x, float y) { return inMap((int)x, (int)y) && tile[(int)y][(int)x] == T_CLIFF; };
        auto nearTrail = [&](int x, int y) {
            for (int dy = -4; dy <= 4; dy++)
                for (int dx = -4; dx <= 4; dx++)
                    if (inMap(x + dx, y + dy) && K(x + dx, y + dy) == 1) return true;
            return false;
        };
        auto nearHard = [&](int x, int y) {  // within three tiles of something a landmark holds (K >= 3: a cave's outcrop, standing stones, the cairn)
            for (int dy = -3; dy <= 3; dy++)
                for (int dx = -3; dx <= 3; dx++)
                    if (inMap(x + dx, y + dy) && K(x + dx, y + dy) >= 3) return true;
            return false;
        };
        std::vector<V2> best, pts;
        float bestCost = 1e30f;
        for (int cand = 0; cand < 20; cand++) {
            const float a1 = amp * (0.6f + 0.4f * wr.f()), a2 = amp * (0.2f + 0.35f * wr.f());
            const float l1 = 40.f + 40.f * wr.f(), l2 = 15.f + 17.f * wr.f();
            const float p1 = wr.f() * 6.2832f, p2 = wr.f() * 6.2832f;
            pts.clear();
            float cost = 0.f;
            for (int i = 0; i <= n; i++) {
                const float t = i / len, taper = std::min(1.f, std::min((float)i, (float)(n - i)) / 10.f);
                const float w = (a1 * sinf(i * 6.2832f / l1 + p1) + a2 * sinf(i * 6.2832f / l2 + p2)) * taper;
                const float px = x0 + dx * t + nx * w, py = y0 + dy * t + ny * w;
                pts.push_back(V2(px, py));
                if (px < 6.f || py < 6.f || px > MW - 7.f || py > MH - 7.f) cost += 40.f;  // never along the edge wall
                else {
                    cost += (isCliff(px, py) ? 1.f : 0.f) + 0.2f * (isCliff(px + 2, py) + isCliff(px - 2, py) + isCliff(px, py + 2) + isCliff(px, py - 2));
                    const float hubD = hypotf(px - (float)MD.hubTx, py - (float)MD.hubTy);
                    if (hubD > 16.f && nearTrail((int)px, (int)py)) cost += 0.8f;  // not side by side with another trail (they fork near the hub and part)
                    if (hubD > 12.f && nearHard((int)px, (int)py)) cost += 25.f;     // never through a cave's rock face or another landmark's objects
                }
            }
            if (cost < bestCost) bestCost = cost, best = pts;
        }
        for (size_t i = 0; i < best.size(); i++) {  // the points are a tile apart along the line but can be several tiles apart across it: fill in between so the trail has no gaps
            stampBlock((int)best[i].x, (int)best[i].y);
            if (i + 1 == best.size()) break;
            const V2 d = best[i + 1] - best[i];
            const int sub = (int)ceilf(sqrtf(d.x * d.x + d.y * d.y) * 1.5f);
            for (int k = 1; k < sub; k++) stampBlock((int)(best[i].x + d.x * k / sub), (int)(best[i].y + d.y * k / sub));
        }
    };
    // Where a new trail leaves from: the tile of the trails cut so far (K == 1: the road from the gate, the hub, the trails already made) nearest to where it is going,
    // not always the hub, so the trails fork off one another and share a trunk where they head the same way instead of running side by side. A tile within six
    // tiles of a cave's rock face is not used (the trail would hug it).
    auto trailFrom = [&](int tx, int ty) {
        int bx = MD.hubTx, by = MD.hubTy;
        float bd = 1e30f;
        for (int y = 4; y < MH - 4; y++)
            for (int x = 4; x < MW - 4; x++) {
                if (K(x, y) != 1 || tile[y][x] != T_DIRT) continue;
                const float d = hypotf((float)(x - tx), (float)(y - ty));
                if (d >= bd) continue;
                bool hard = false;
                for (int dy = -6; dy <= 6 && !hard; dy++)
                    for (int dx = -6; dx <= 6 && !hard; dx++) hard = inMap(x + dx, y + dy) && K(x + dx, y + dy) >= 3 && tile[y + dy][x + dx] == T_CLIFF;
                if (!hard) bd = d, bx = x, by = y;
            }
        return std::make_pair(bx, by);
    };

    // ------------------------------------------------------------ 2b. where the snowfield's two big landmarks stand
    // The Watch Cairn (in the north-east) and the Frozen Fortress (anywhere on the map) stand at a place that comes from the seed (a separate random stream, so
    // nothing else on the map moves with it): clear of the frozen lakes, far enough from the hub and from each other. When no place passes (it cannot
    // happen on a map this size, but it is cheap to be safe) they stand where they always stood. GEN_FIXED_LANDMARKS keeps the old places for every seed.
    int cairnTx = 190, cairnTy = 60, fortTx = 186, fortTy = 114;
    if (map == B_SNOW && !(genOff & GEN_FIXED_LANDMARKS)) {
        Rng lr(seed * 2246822519u + 0x1A4Du);
        auto iceIn = [&](int x0, int y0, int x1, int y1) {
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++)
                    if (inMap(x, y) && tile[y][x] == T_ICE) return true;
            return false;
        };
        auto apart = [](int ax, int ay, int bx, int by, float d) { return hypotf((float)(ax - bx), (float)(ay - by)) >= d; };
        for (int i = 0; i < 400; i++) {  // the cairn: a lookout tower, on the north-east side
            const int x = lr.irange(168, 212), y = lr.irange(36, 80);
            if (iceIn(x - 7, y - 7, x + 7, y + 7) || !apart(x, y, MD.hubTx, MD.hubTy, 42.f)) continue;
            cairnTx = x, cairnTy = y;
            break;
        }
        for (int i = 0; i < 400; i++) {  // the fortress: a 17 x 18 tile castle with a cleared yard, gate to the south; anywhere on the map that is clear of ice, far enough from the hub and the cairn
            const int x = lr.irange(24, MW - 25), y = lr.irange(26, MH - 22);
            if (iceIn(x - 14, y - 12, x + 14, y + 14) || !apart(x, y, MD.hubTx, MD.hubTy, 42.f) || !apart(x, y, cairnTx, cairnTy, 34.f)) continue;
            fortTx = x, fortTy = y;
            break;
        }
    }

    // ------------------------------------------------------------ 2d. where the mountain's landmarks stand (v2)
    // The Echo Cave (north half) and the Abandoned Mine (south half) stand where the seed puts them, from a separate random stream (the Summit Cairn: see above).
    // The caves are each dealt the best of 80 candidate spots: far enough from the hub, from the summit, from each other and from the edge, on the least cliff (the clearing around a landmark
    // eats into the massifs, so open ground is spared) plus a roll that spreads them out. Where nothing passes they stand where they always stood.
    // GEN_FIXED_LANDMARKS keeps the old places for every seed.
    int echoTx = 130, echoTy = 40, mineTx = 130, mineTy = 128;  // (the summit's place is chosen above, before the ground)
    int towerTx = 84, towerTy = 60, circleTx = 84, circleTy = 112;  // the Watchtower and the Stone Circle (fixed places for GEN_FIXED_LANDMARKS)
    bool towerOk = mv2, circleOk = mv2;
    if (mv2 && !(genOff & GEN_FIXED_LANDMARKS)) {
        Rng lr(seed * 2246822519u + 0x4C1Du);
        auto cliffIn = [&](int x0, int y0, int x1, int y1) {
            int c = 0;
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) c += inMap(x, y) && tile[y][x] == T_CLIFF;
            return c;
        };
        auto apart = [](int ax, int ay, int bx, int by, float d) { return hypotf((float)(ax - bx), (float)(ay - by)) >= d; };
        std::vector<std::pair<int, int>> placed{{summitTx, summitTy}};  // the landmarks dealt so far
        auto deal = [&](int xa, int xb, int ya, int yb, int rad, int& ox, int& oy) {
            float bestScore = -1e30f;
            for (int i = 0; i < 80; i++) {
                const int x = lr.irange(xa, xb), y = lr.irange(ya, yb);
                const float roll = lr.f() * 18.f;
                bool ok = apart(x, y, MD.hubTx, MD.hubTy, 40.f);
                for (const auto& q : placed) ok = ok && apart(x, y, q.first, q.second, 56.f);
                if (!ok) continue;
                const float score = roll - 0.12f * cliffIn(x - rad, y - rad, x + rad, y + rad);
                if (score > bestScore) bestScore = score, ox = x, oy = y;
            }
            placed.push_back({ox, oy});
        };
        deal(96, 160, 22, 62, 9, echoTx, echoTy);
        deal(96, 160, 106, 146, 9, mineTx, mineTy);
        // the Watchtower stands up in the crags (a lot of cliff close by is a plus: it is a lookout) and the Stone Circle on the high shoulders, both well clear of the
        // other landmarks and of the hub; where no spot passes the landmark is left out
        auto dealHigh = [&](int xa, int xb, int ya, int yb, float altLo, float altHi, float cliffW, int& ox, int& oy, bool& ok) {
            float bestScore = -1e30f;
            ok = false;
            for (int i = 0; i < 600 && (i < 300 || !ok); i++) {  // (the second 300 draws only when the first found nothing: with the altitude sliders pushed far the window may be empty, and then any altitude will do)
                const int x = lr.irange(xa, xb), y = lr.irange(ya, yb);
                const float roll = lr.f() * 6.f, alt = mountainZone(x, y).alt;
                const bool relaxed = i >= 300;
                if ((!relaxed && (alt < altLo || alt > altHi)) || !apart(x, y, MD.hubTx, MD.hubTy, 40.f)) continue;
                bool far = true;
                for (const auto& q : placed) far = far && apart(x, y, q.first, q.second, 44.f);
                if (!far) continue;
                const float score = roll + cliffW * (float)std::min(24, cliffIn(x - 9, y - 9, x + 9, y + 9));
                if (score > bestScore) bestScore = score, ox = x, oy = y, ok = true;
            }
            if (ok) placed.push_back({ox, oy});
        };
        dealHigh(56, 150, 28, 140, 0.50f, 0.85f, 0.25f, towerTx, towerTy, towerOk);
        dealHigh(50, 150, 28, 140, 0.40f, 0.75f, -0.15f, circleTx, circleTy, circleOk);
    }

    // ------------------------------------------------------------ 2c. where the desert's landmarks stand
    // Like the snowfield's (2b): the oasis, the arch and the bone field stand where the seed puts them, from a separate random stream. Each is dealt the best of
    // 80 candidate spots: clear of the map's edge, far enough from the hub and from every landmark already placed, and in the right kind of country (the oasis on
    // the flats, the arch in the badlands, the bone field anywhere but the dune sea); the score is the distance to the nearest landmark (capped, so that the
    // far corners do not always win) plus a roll, which spreads them over the whole map instead of down one diagonal. With the v2 terrain on there are also two
    // waterholes and one or two ruined colonnades, off the trails, in the biggest gaps that are left. GEN_FIXED_LANDMARKS keeps the old fixed places (and no
    // outposts); where no place passes the old place is used.
    int oasTx = 120, oasTy = 40, boneTx = 190, boneTy = 130, archTx = 150, archTy = 28;
    struct Outpost { int kind, x, y; };  // 0 a waterhole, 1 a ruined colonnade
    std::vector<Outpost> outposts;
    if (map == B_DESERT && !(genOff & GEN_FIXED_LANDMARKS)) {
        Rng lr(seed * 3266489917u + 0xD35Eu);
        std::vector<std::pair<int, int>> pts{{MD.hubTx, MD.hubTy}};
        auto nearest = [&](int x, int y) {
            float m = 1e9f;
            for (const auto& q : pts) m = std::min(m, hypotf((float)(x - q.first), (float)(y - q.second)));
            return m;
        };
        auto zflat = [&](int x, int y) { if (!dv2) return true; const DesZ z = desertZone(x, y); return z.dune < 0.3f && z.rock < 0.45f; };
        auto zrock = [&](int x, int y) { return !dv2 || desertZone(x, y).rock > 0.25f; };
        auto zopen = [&](int x, int y) { return !dv2 || desertZone(x, y).dune < 0.5f; };
        // returns true and fills (ox, oy) when a spot passes; `where` is the country it wants (tested at the spot and four points round it)
        auto place = [&](int margin, float minHub, float minAll, auto&& where, int& ox, int& oy) {
            for (int pass = 0; pass < 2; pass++) {  // second pass: any country
                float best = -1.f;
                for (int i = 0; i < 80; i++) {
                    const int x = lr.irange(margin, MW - 1 - margin), y = lr.irange(margin, MH - 1 - margin);
                    const float d = nearest(x, y), dh = hypotf((float)(x - MD.hubTx), (float)(y - MD.hubTy));
                    if (d < minAll || dh < minHub) continue;
                    if (pass == 0 && !(where(x, y) && where(x - 7, y) && where(x + 7, y) && where(x, y - 7) && where(x, y + 7))) continue;
                    const float sc = std::min(d, 50.f) + lr.range(0.f, 14.f);
                    if (sc > best) best = sc, ox = x, oy = y;
                }
                if (best >= 0.f) { pts.push_back({ox, oy}); return true; }
            }
            return false;
        };
        int x = 0, y = 0;
        if (place(24, 36.f, 34.f, zflat, x, y)) oasTx = x, oasTy = y; else pts.push_back({oasTx, oasTy});
        if (place(24, 40.f, 34.f, zrock, x, y)) archTx = x, archTy = y; else pts.push_back({archTx, archTy});
        if (place(24, 50.f, 34.f, zopen, x, y)) boneTx = x, boneTy = y; else pts.push_back({boneTx, boneTy});
        if (dv2) {
            const int nRuin = 1 + (int)(hash2(2, 3, S + 7431u) & 1u);
            for (int i = 0; i < 2; i++)
                if (place(14, 34.f, 30.f, zflat, x, y)) outposts.push_back({0, x, y});
            for (int i = 0; i < nRuin; i++)
                if (place(14, 34.f, 30.f, zrock, x, y)) outposts.push_back({1, x, y});
        }
    }

    // ------------------------------------------------------------ 3. landmarks
    if (map == B_DESERT) {
        const int hx = MD.hubTx, hy = MD.hubTy;
        addLandmark("SUNKEN RUINS", B_DESERT, hx, hy);
        clearDisc(hx, hy, 8, 2);
        const int col[8][2] = {{-5, -4}, {-2, -5}, {3, -5}, {6, -3}, {-6, 1}, {6, 3}, {-4, 5}, {4, 6}};
        for (auto& c : col) addP(P_COLUMN, hx + c[0], hy + c[1]);
        addP(P_RUINWALL, hx - 4, hy - 2, 3);
        addP(P_RUINWALL, hx + 2, hy + 4, 3);
        addP(P_RUINWALL, hx - 1, hy - 7, 3);
        addP(P_RUINWALL, hx + 7, hy - 1, 3);
        lanterns.push_back({hx * TS + 8.f, hy * TS - 6.f, 0.7f});  // a brazier in the middle of the plaza
        // the Endless Depths: a worn stair sinking into the plaza floor (delve/endless.hpp)
        props.push_back({P_STAIRS, hx * TS + 8.f, (hy + 2) * TS + 14.f, 1.f});
        gate = V2(hx * TS + 8.f, (hy + 2) * TS + 10.f);
        // oasis: v2 is bigger (about 90 tiles of water, 50 before) and lobed, an outline that swells and pinches round the pool, different for every seed
        const float cx = (float)oasTx, cy = (float)oasTy, rx = dv2 ? 6.8f : 5.5f, ry = dv2 ? 4.6f : 3.8f;
        const float lobeA = (hash2(5, 9, S + 7421u) & 1023u) / 1023.f * 6.28f, lobeB = (hash2(6, 8, S + 7422u) & 1023u) / 1023.f * 6.28f;
        auto lobe = [&](float nx, float ny) { return dv2 ? 1.f + 0.26f * sinf(2.f * atan2f(ny, nx) + lobeA) + 0.16f * sinf(3.f * atan2f(ny, nx) + lobeB) : 1.f; };
        addLandmark("OASIS", B_DESERT, cx, cy + (dv2 ? 7.f : 6.f));
        clearDisc(cx, cy, dv2 ? 14.f : 11.f, 2);
        const int ox = dv2 ? 17 : 14, oy = dv2 ? 13 : 12;
        for (int y = (int)cy - oy; y <= (int)cy + oy; y++)
            for (int x = (int)cx - ox; x <= (int)cx + ox; x++) {
                if (!inMap(x, y) || inRing(x, y) || K(x, y) == 1) continue;
                float dx = (x - cx) / rx, dy = (y - cy) / ry;
                const float m = lobe(dx, dy);
                float d = (dx * dx + dy * dy) / (m * m) + (fbm(x * 0.25f, y * 0.25f, S + 601) - 0.5f) * 0.5f;
                if (d < 1.f) {
                    tile[y][x] = T_WATER;
                    K(x, y) = 3;
                } else if (d < (dv2 ? 2.4f : 2.6f)) {
                    tile[y][x] = T_GRASS;
                    K(x, y) = 3;
                    if (r.chance(0.30f)) addDecor(r.chance(0.5f) ? D_TUFT : r.irange(0, 2), x * TS + r.range(2, 14), y * TS + r.range(6, 15));
                }
            }
        if (dv2) {  // palms on the grass ring, all the way round
            for (int i = 0; i < 12; i++) {
                const float a = i * 0.52f + r.range(-0.2f, 0.2f), dd = r.range(1.3f, 1.5f), nx = cosf(a), ny = sinf(a), m = lobe(nx, ny);
                const int px = (int)(cx + nx * rx * dd * m), py = (int)(cy + ny * ry * dd * m);
                if (inMap(px, py) && tile[py][px] == T_GRASS && K(px, py) != 1 && !solid[py][px]) addP(P_PALM, px, py);
            }
        } else {
            for (int i = 0; i < 9; i++) {
                float a = i * 0.7f + r.range(-0.2f, 0.2f);
                int px = (int)(cx + cosf(a) * rx * 1.7f), py = (int)(cy + sinf(a) * ry * 1.7f);
                if (inMap(px, py) && tile[py][px] == T_GRASS && K(px, py) != 1 && !solid[py][px]) addP(P_PALM, px, py);
            }
        }
        // bone field
        const float bx = (float)boneTx, by = (float)boneTy;
        addLandmark("BONE FIELD", B_DESERT, bx, by);
        clearDisc(bx, by, 6, 2);
        for (int i = 0; i < 16; i++) {
            float a = r.range(0, 6.28f), d = r.range(0.5f, 5.2f);
            addDecor(r.chance(0.55f) ? D_SKULL : D_PEBBLES, (bx + cosf(a) * d) * TS + 8, (by + sinf(a) * d) * TS + 8);
        }
        addP(P_SANDROCK1, (int)bx - 4, (int)by - 2, 1, 8, 14);
        addP(P_SANDROCK0, (int)bx + 4, (int)by + 3, 1, 8, 14);
        // sandstone arch
        const int ax = archTx, ay = archTy;
        addLandmark("SANDSTONE ARCH", B_DESERT, ax, ay + 2);
        clearDisc(ax, ay, 5, 2);
        props.push_back({P_ARCH, ax * TS + 8.f, ay * TS + 15.f, 0});
        holdSolid(ax - 1, ay);
        holdSolid(ax + 1, ay);
        // outposts (v2): off the trails, found by walking. A waterhole is a small pool (drinkable, like the oasis) in a fringe of grass and palms
        for (const Outpost& o : outposts) {
            outpostTiles.push_back({o.x, o.y});
            if (o.kind == 0) {
                clearDisc(o.x, o.y, 7, 2);
                const float ph = (hash2(o.x, o.y, S + 7441u) & 1023u) / 1023.f * 6.28f;
                for (int y = o.y - 6; y <= o.y + 6; y++)
                    for (int x = o.x - 8; x <= o.x + 8; x++) {
                        if (!inMap(x, y) || inRing(x, y) || K(x, y) == 1) continue;
                        const float dx = (x - o.x) / 2.8f, dy = (y - o.y) / 1.9f, m = 1.f + 0.2f * sinf(2.f * atan2f(dy, dx) + ph);
                        const float d = (dx * dx + dy * dy) / (m * m) + (fbm(x * 0.3f, y * 0.3f, S + 602) - 0.5f) * 0.4f;
                        if (d < 1.f) { tile[y][x] = T_WATER; K(x, y) = 3; }
                        else if (d < 2.2f) {
                            tile[y][x] = T_GRASS;
                            K(x, y) = 3;
                            if (r.chance(0.30f)) addDecor(r.chance(0.5f) ? D_TUFT : r.irange(0, 2), x * TS + r.range(2, 14), y * TS + r.range(6, 15));
                        }
                    }
                for (int i = 0; i < 3; i++) {
                    const float a = ph + i * 2.1f, nx = cosf(a), ny = sinf(a);
                    const int px = (int)(o.x + nx * 2.8f * 1.35f), py = (int)(o.y + ny * 1.9f * 1.35f);
                    if (inMap(px, py) && tile[py][px] == T_GRASS && K(px, py) != 1 && !solid[py][px]) addP(P_PALM, px, py);
                }
            } else {  // a colonnade: two rows of columns (some fallen), a broken wall at one end, rubble and bones
                clearDisc(o.x, o.y, 7, 2);
                const bool horiz = (hash2(o.x, o.y, S + 7442u) & 1u) != 0;
                for (int i = -3; i <= 3; i += 2) {
                    if (!r.chance(0.8f)) continue;
                    addP(P_COLUMN, horiz ? o.x + i : o.x - 2, horiz ? o.y - 2 : o.y + i);
                    if (r.chance(0.8f)) addP(P_COLUMN, horiz ? o.x + i : o.x + 2, horiz ? o.y + 2 : o.y + i);
                }
                addP(P_RUINWALL, horiz ? o.x - 5 : o.x, horiz ? o.y : o.y - 5, 3);
                addP(P_SANDROCK0, o.x + r.irange(-1, 1), o.y + r.irange(-1, 1), 1, 8, 14);
                addP(P_SANDROCK1, o.x + r.irange(3, 4) * (r.chance(0.5f) ? 1 : -1), o.y + r.irange(-3, 3), 1, 8, 14);
                for (int i = 0; i < 8; i++) addDecor(r.chance(0.3f) ? D_SKULL : D_PEBBLES, (o.x + r.range(-4.5f, 4.5f)) * TS + 8, (o.y + r.range(-4.5f, 4.5f)) * TS + 8);
            }
        }
        // the trails: a spanning tree over the hub and the three landmarks (each joined to the nearest one already on the tree), the oasis and the arch
        // stopping short of their centres as before
        {
            struct Node { float x, y, reach; };
            const Node N[4] = {{(float)hx, (float)hy, 0.f}, {cx, cy, 9.f}, {bx, by, 3.f}, {(float)ax, (float)ay, 3.f}};
            bool in[4] = {true, false, false, false};
            for (int step = 0; step < 3; step++) {
                float best = 1e9f; int ba = 0, bb = 0;
                for (int a = 0; a < 4; a++)
                    for (int b = 0; b < 4; b++)
                        if (in[a] && !in[b]) {
                            const float d = hypotf(N[a].x - N[b].x, N[a].y - N[b].y);
                            if (d < best) best = d, ba = a, bb = b;
                        }
                in[bb] = true;
                link(N[ba].x, N[ba].y, N[ba].reach, N[bb].x, N[bb].y, N[bb].reach, 1 + bb);
            }
        }
    } else if (map == B_SWAMP) {
        const int hx = MD.hubTx, hy = MD.hubTy;
        addLandmark("STILT HUT", B_SWAMP, hx, hy + 2);
        clearDisc(hx, hy, 8, 2);
        props.push_back({P_STILTHUT, hx * TS + 8.f, (hy - 2) * TS + 15.f, 0});
        for (int i = -1; i <= 1; i++)
            for (int j = 2; j <= 3; j++) holdSolid(hx + i, hy - j);
        lanterns.push_back({hx * TS + 8.f + 14, (hy - 2) * TS - 18.f, 0.8f});
        addP(P_LOG, hx - 6, hy + 1);
        addP(P_DEADTREE0, hx + 7, hy - 3);
        // where the witch tree and the sunken graves stand. v2 (and not GEN_FIXED_LANDMARKS): the seed deals them out (a separate random stream, so nothing else
        // moves with it). The witch tree wants the hummock forest, the graves a lagoon shore; both clear of the map's edge, the hub and each other, and each is
        // the best of 300 candidates (the score is the country plus a roll, which spreads them over the map). Where no place passes: the old spots.
        const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
        int wx = 50, wy = 110, gx = 190, gy = 120, ex = 0, ey = 0, dx0 = 0, dy0 = 0, cpx = 0, cpy = 0, pkx = 0, pky = 0, pkd = 1, lgx = 0, lgy = 0, isx = 0, isy = 0, isd = 0, isL = 0;
        bool gotE = false, gotD = false, gotC = false, gotP = false, gotL = false, gotI = false;
        if (wv2 && !(genOff & GEN_FIXED_LANDMARKS)) {
            Rng lr(seed * 2654435761u + 0x5A3Bu);
            auto count = [&](int cx, int cy, int rad, uint8_t t) {
                int n = 0;
                for (int y = cy - rad; y <= cy + rad; y++)
                    for (int x = cx - rad; x <= cx + rad; x++) n += inMap(x, y) && tile[y][x] == t;
                return n;
            };
            auto farOk = [&](int x, int y, int px, int py, float d) { return hypotf((float)(x - px), (float)(y - py)) >= d; };
            bool gotW = false, gotG = false;
            float bestW = -1e9f;
            for (int i = 0; i < 300; i++) {
                const int x = lr.irange(22, MW - 23), y = lr.irange(24, MH - 20);
                if (!farOk(x, y, MD.hubTx, MD.hubTy, 40.f) || tile[y][x] == T_BOG || count(x, y, 3, T_BOG) > 0) continue;
                const float sc = 3.f * swampZone(x, y).forest + (count(x, y, 9, T_BOG) >= 10 ? 1.f : 0.f) + lr.range(0.f, 0.9f);
                if (sc > bestW) bestW = sc, wx = x, wy = y, gotW = true;
            }
            if (!gotW) wx = 50, wy = 110;
            float bestG = -1e9f;
            for (int i = 0; i < 300; i++) {
                const int x = lr.irange(22, MW - 23), y = lr.irange(24, MH - 20);
                if (!farOk(x, y, MD.hubTx, MD.hubTy, 40.f) || !farOk(x, y, wx, wy, 50.f) || tile[y][x] == T_BOG) continue;
                const int bog = count(x, y, 10, T_BOG);
                if (bog < 12) continue;  // a lagoon shore: some deep water close by
                const float sc = std::min(bog, 90) / 90.f + lr.range(0.f, 0.9f);
                if (sc > bestG) bestG = sc, gx = x, gy = y, gotG = true;
            }
            if (!gotG) {
                gx = 190, gy = 120;
                if (!farOk(gx, gy, wx, wy, 30.f)) gx = 60, gy = 120;
            }
            // the Elder Cypress: the deepest hummock forest, on dry ground, clear of the other landmarks; the gator den: a lagoon shore with room for a wallow.
            // (Each is the best of 300 candidates; where none passes there is no such landmark on this seed.)
            float bestE = -1e9f;
            for (int i = 0; i < 300; i++) {
                const int x = lr.irange(26, MW - 27), y = lr.irange(28, MH - 24);
                if (!farOk(x, y, MD.hubTx, MD.hubTy, 45.f) || !farOk(x, y, wx, wy, 40.f) || !farOk(x, y, gx, gy, 40.f)) continue;
                if (tile[y][x] == T_BOG || tile[y][x] == T_MURK || count(x, y, 5, T_BOG) > 0 || count(x, y, 4, T_MURK) > 6) continue;
                const float sc = 3.f * swampZone(x, y).forest + lr.range(0.f, 0.9f);
                if (sc > bestE) bestE = sc, ex = x, ey = y, gotE = true;
            }
            float bestD = -1e9f;
            for (int i = 0; i < 300; i++) {
                const int x = lr.irange(26, MW - 27), y = lr.irange(28, MH - 24);
                if (!farOk(x, y, MD.hubTx, MD.hubTy, 50.f) || !farOk(x, y, wx, wy, 40.f) || !farOk(x, y, gx, gy, 45.f) || (gotE && !farOk(x, y, ex, ey, 45.f))) continue;
                if (tile[y][x] == T_BOG || tile[y][x] == T_MURK) continue;
                const int bog = count(x, y, 9, T_BOG), dry = count(x, y, 3, T_MUD) + count(x, y, 3, T_DARK) + count(x, y, 3, T_DIRT);
                if (bog < 14 || dry < 20) continue;  // water near, and ground to stand a nest and a lair on
                const float sc = std::min(bog, 70) / 70.f + lr.range(0.f, 0.9f);
                if (sc > bestD) bestD = sc, dx0 = x, dy0 = y, gotD = true;
            }
            // the drowned chapel: dry ground on a lagoon shore, room round it for a flooded nave and a yard; the Trapper's dock: a dry shore tile with open water for eight tiles
            // east or west of it (three rows wide) and dry ground behind it for the shed. (Each is the best candidate; where none passes the seed has no such landmark.)
            auto clearOf = [&](int x, int y, float d) {
                return farOk(x, y, MD.hubTx, MD.hubTy, 45.f) && farOk(x, y, wx, wy, d) && farOk(x, y, gx, gy, d) && (!gotE || farOk(x, y, ex, ey, d)) && (!gotD || farOk(x, y, dx0, dy0, d));
            };
            auto dryT = [&](int x, int y) { return inMap(x, y) && (tile[y][x] == T_MUD || tile[y][x] == T_DARK || tile[y][x] == T_DIRT); };
            float bestC = -1e9f;
            for (int i = 0; i < 300; i++) {
                const int x = lr.irange(26, MW - 27), y = lr.irange(28, MH - 24);
                if (!clearOf(x, y, 40.f) || !dryT(x, y)) continue;
                const int bog = count(x, y, 9, T_BOG), dry = count(x, y, 4, T_MUD) + count(x, y, 4, T_DARK) + count(x, y, 4, T_DIRT);
                if (bog < 10 || dry < 45 || count(x, y, 2, T_BOG) > 0) continue;
                const float sc = std::min(bog, 60) / 60.f + lr.range(0.f, 0.9f);
                if (sc > bestC) bestC = sc, cpx = x, cpy = y, gotC = true;
            }
            // a seed whose 300 random tries found no shore does not lose its chapel: a plain scan of the whole map, with the rules relaxed a step at a time (a smaller
            // margin round it, less water in sight, less room), takes the best shore left (no random numbers are drawn, so no other landmark of any seed moves)
            if (!gotC) {
                static const struct { int bog, dry; float apart; } STEP[3] = {{10, 45, 40.f}, {6, 36, 34.f}, {3, 30, 30.f}};
                for (int st = 0; st < 3 && !gotC; st++) {
                    float best = -1e9f;
                    for (int y = 28; y < MH - 24; y++)
                        for (int x = 26; x < MW - 27; x++) {
                            if (!dryT(x, y) || !clearOf(x, y, STEP[st].apart) || count(x, y, 2, T_BOG) > 0) continue;
                            const int bog = count(x, y, 9, T_BOG), dry = count(x, y, 4, T_MUD) + count(x, y, 4, T_DARK) + count(x, y, 4, T_DIRT);
                            if (bog < STEP[st].bog || dry < STEP[st].dry) continue;
                            const float sc = std::min(bog, 60) / 60.f;
                            if (sc > best) best = sc, cpx = x, cpy = y, gotC = true;
                        }
                }
            }
            float bestP = -1e9f;
            for (int y = 30; y < MH - 26; y++)
                for (int x = 30; x < MW - 31; x++) {
                    if (!dryT(x, y) || !clearOf(x, y, 38.f) || (gotC && !farOk(x, y, cpx, cpy, 38.f))) continue;
                    for (int d = -1; d <= 1; d += 2) {
                        bool ok = true;
                        for (int i = 1; i <= 8 && ok; i++)
                            for (int j = -1; j <= 1 && ok; j++) {
                                const int tx = x + d * i, ty = y + j;
                                ok = inMap(tx, ty) && (tile[ty][tx] == T_MURK || tile[ty][tx] == T_BOG) && K(tx, ty) == 0;
                            }
                        if (!ok) continue;
                        int dryBack = 0;
                        for (int i = 1; i <= 7; i++) dryBack += dryT(x - d * i, y) && dryT(x - d * i, y - 1);
                        if (dryBack < 6) continue;
                        const float sc = std::min(count(x + d * 5, y, 8, T_BOG), 80) / 80.f + lr.range(0.f, 0.9f);
                        if (sc > bestP) bestP = sc, pkx = x, pky = y, pkd = d, gotP = true;
                    }
                }
            // the wisp glade: a clearing of dry forest floor away from any water, the best of 300 by how deep in the wooded country it lies; the herb island: a spot in the
            // open lagoon with a straight line of at most twelve wet tiles to the nearest dry ground (the causeway of planks goes along it)
            auto farAll = [&](int x, int y, float d) {
                return clearOf(x, y, d) && (!gotC || farOk(x, y, cpx, cpy, d)) && (!gotP || farOk(x, y, pkx, pky, d));
            };
            float bestL = -1e9f;
            for (int i = 0; i < 300; i++) {
                const int x = lr.irange(26, MW - 27), y = lr.irange(28, MH - 24);
                if (!dryT(x, y) || !farAll(x, y, 36.f) || count(x, y, 6, T_BOG) > 0 || count(x, y, 6, T_MURK) > 6) continue;
                const float sc = std::min(count(x, y, 8, T_DARK), 100) / 100.f + lr.range(0.f, 0.9f);
                if (sc > bestL) bestL = sc, lgx = x, lgy = y, gotL = true;
            }
            // (only in a big lagoon, so that the island and its causeway never take the map's biggest lagoon under 600 tiles)
            std::vector<int> bogLab((size_t)MW * MH, -1), bogSize;
            for (int y0 = 0; y0 < MH; y0++)
                for (int x0 = 0; x0 < MW; x0++) {
                    if (tile[y0][x0] != T_BOG || bogLab[(size_t)y0 * MW + x0] >= 0) continue;
                    const int id = (int)bogSize.size();
                    int n = 0;
                    std::vector<int> st{y0 * MW + x0};
                    bogLab[(size_t)y0 * MW + x0] = id;
                    while (!st.empty()) {
                        const int c = st.back();
                        st.pop_back();
                        n++;
                        const int cx = c % MW, cy = c / MW;
                        for (int d = 0; d < 4; d++) {
                            const int nx = cx + DX[d], ny = cy + DY[d];
                            if (!inMap(nx, ny) || tile[ny][nx] != T_BOG || bogLab[(size_t)ny * MW + nx] >= 0) continue;
                            bogLab[(size_t)ny * MW + nx] = id;
                            st.push_back(ny * MW + nx);
                        }
                    }
                    bogSize.push_back(n);
                }
            float bestI = -1e9f;
            for (int i = 0; i < 900; i++) {
                const int x = lr.irange(26, MW - 27), y = lr.irange(28, MH - 24);
                if (tile[y][x] != T_BOG || !farAll(x, y, 32.f) || (gotL && !farOk(x, y, lgx, lgy, 32.f)) || count(x, y, 5, T_BOG) < 80 || bogSize[bogLab[(size_t)y * MW + x]] < 1100) continue;
                for (int d = 0; d < 4; d++) {
                    int L = 0;
                    for (int k = 4; k <= 13; k++) {
                        const int tx = x + DX[d] * k, ty = y + DY[d] * k;
                        if (!inMap(tx, ty)) break;
                        if (dryT(tx, ty) && K(tx, ty) == 0) { L = k; break; }
                        if (tile[ty][tx] != T_BOG && tile[ty][tx] != T_MURK) break;
                    }
                    if (L < 6) continue;
                    const float sc = -0.1f * L + lr.range(0.f, 0.9f);
                    if (sc > bestI) bestI = sc, isx = x, isy = y, isd = d, isL = L, gotI = true;
                }
            }
        }
        // witch tree
        addLandmark("WITCH TREE", B_SWAMP, wx, wy + 3);
        clearDisc(wx, wy, 6, 2);
        props.push_back({P_WITCHTREE, wx * TS + 8.f, wy * TS + 15.f, 0});
        for (int i = -1; i <= 1; i++)
            for (int j = 0; j <= 1; j++) holdSolid(wx + i, wy - j);
        for (int i = 0; i < 4; i++) addDecor(D_SKULL, (wx + r.range(-4, 4)) * TS + 8, (wy + r.range(1, 4)) * TS + 8);
        // sunken graves
        addLandmark("SUNKEN GRAVES", B_SWAMP, gx, gy);
        clearDisc(gx, gy, 7, 2);
        for (int row = 0; row < 2; row++)
            for (int c = 0; c < 4; c++) addP(P_GRAVE, gx - 4 + c * 2 + (row ? 1 : 0), gy - 1 + row * 3);
        // the Elder Cypress: a huge hollow tree with a camp in its hollow (a checkpoint, like the other biomes' camps)
        if (gotE) {
            addLandmark("ELDER CYPRESS", B_SWAMP, ex, ey + 2);
            clearDisc(ex, ey, 7, 2);
            props.push_back({P_ELDERCYPRESS, ex * TS + 8.f, ey * TS + 15.f, 0});
            for (int i = -1; i <= 1; i++) holdSolid(ex + i, ey);  // the trunk (its roots are walked over)
            holdSolid(ex - 2, ey); holdSolid(ex + 2, ey);
            props.push_back({P_CAMPFIRE, ex * TS + 8.f, (ey + 2) * TS + 13.f, (float)this->camps.size()});  // the fire in front of the hollow
            this->camps.push_back({ex * TS + 8.f, (ey + 2) * TS + 13.f, false, false});
            holdSolid(ex, ey + 2);
            props.push_back({P_CAMPTENT, (float)((ex - 2) * TS), (ey + 1) * TS + 15.f, (float)((int)this->camps.size() & 1)});  // the camp's tent, a little to the north-west of the fire like the other camps'
            holdSolid(ex - 3, ey + 1); holdSolid(ex - 2, ey + 1);
            if (tune.wCypress > 0.f)  // (the knees are cypress knees: the cypress setting at 0 takes them away with the rest)
                for (int i = 0; i < 5; i++) addDecor(D_CYPKNEE0 + i % 3, (ex + r.range(-5, 5)) * TS + 8, (ey + r.range(1, 4)) * TS + 12);
        }
        // the gator den: a nest mound on a lagoon shore, a wallow dug beside it (a small pool the mud slide runs into) and the boss's lair in front of it
        if (gotD) {
            addLandmark("GATOR DEN", B_SWAMP, dx0, dy0 + 2);
            for (int y = dy0 - 7; y <= dy0 + 13; y++)  // the boss's arena: nothing else is set down in it and old solids go (cleared first: the nest mound below blocks again). The lagoon's water stays as it is.
                for (int x = dx0 - 7; x <= dx0 + 13; x++) {
                    if (!inMap(x, y) || inRing(x, y) || K(x, y) == 1 || hypotf(x - (dx0 + 3.f), y - (dy0 + 3.f)) > 9.5f) continue;
                    if (K(x, y) < 2) K(x, y) = 2;
                    if (tile[y][x] == T_CLIFF) tile[y][x] = baseGround(biome[y][x]);
                    if (!tileSolid(tile[y][x])) solid[y][x] = false;
                }
            clearDisc(dx0, dy0 + 1, 6, 2);
            props.push_back({P_GATORDEN, dx0 * TS + 8.f, dy0 * TS + 15.f + 8.f, 0});
            for (int i = -2; i <= 2; i++)
                for (int j = -1; j <= 0; j++) holdSolid(dx0 + i, dy0 + j);  // the nest mound
            for (int y = dy0 - 1; y <= dy0 + 7; y++)  // the wallow: a pool of murk with a ragged edge, to the lower right (wide enough for the boss to dive in)
                for (int x = dx0 + 2; x <= dx0 + 12; x++) {
                    const float nx = (x - (dx0 + 7.f)) / 5.0f, ny = (y - (dy0 + 3.5f)) / 3.1f;
                    if (!inMap(x, y) || K(x, y) == 1 || K(x, y) == 3 || nx * nx + ny * ny + 0.3f * wMeander.GetNoise(x * 2.1f, y * 2.1f) > 1.f) continue;
                    const float ox = (x - (dx0 + 7.f)) / 4.2f, oy = (y - (dy0 + 3.5f)) / 2.6f;  // the wallow's old outline: the wider pool takes no more of the lagoon than that
                    if (tileSolid(tile[y][x]) && ox * ox + oy * oy + 0.3f * wMeander.GetNoise(x * 2.1f, y * 2.1f) > 1.f) continue;
                    tile[y][x] = T_MURK;
                    solid[y][x] = false;
                }
            lairX = dx0 * TS + 8.f;
            lairY = (dy0 + 3) * TS + 8.f;
            for (int i = -1; i <= 1; i++)
                for (int j = -1; j <= 1; j++) {  // the lair stands on open dry ground (the boss would be wedged in otherwise)
                    const int x = dx0 + i, y = dy0 + 3 + j;
                    if (!inMap(x, y)) continue;
                    if (tile[y][x] == T_MURK || tile[y][x] == T_BOG) tile[y][x] = T_MUD;
                    solid[y][x] = false;
                }
            for (int i = 0; i < 6; i++) addDecor(D_SKULL, (dx0 + r.range(-5, 5)) * TS + 8, (dy0 + r.range(2, 5)) * TS + 8);
            {   // the arena: a ring of reeds, cypress knees, stumps and skulls round the yard with one way in (towards the hub), three dry hummocks in the pool,
                // and fallen logs to take cover behind (they block the boss's shots). The ring blocks nothing: the boss's leash is the edge of the arena.
                const float acx = dx0 + 3.f, acy = dy0 + 3.f, AR = 9.5f;
                arenaX = acx * TS + 8.f; arenaY = acy * TS + 8.f; arenaR = AR * TS;
                static const int HUM[3][2] = {{5, 3}, {8, 1}, {9, 5}};  // 2x2 islands of dry mud in the pool
                for (const auto& h : HUM)
                    for (int j = 0; j < 2; j++)
                        for (int i = 0; i < 2; i++) {
                            const int x = dx0 + h[0] + i, y = dy0 + h[1] + j;
                            if (inMap(x, y) && tile[y][x] == T_MURK) tile[y][x] = T_MUD;
                        }
                auto freeTile = [&](int x, int y) { return inMap(x, y) && !solid[y][x] && K(x, y) != 3 && tile[y][x] != T_MURK && !tileSolid(tile[y][x]); };
                static const int LG[5][2] = {{-6, 1}, {-3, 6}, {1, -5}, {8, 6}, {-5, -4}};  // relative to the middle of the arena
                int logs = 0;
                for (const auto& l : LG) {
                    const int x = (int)acx + l[0], y = (int)acy + l[1];
                    if (logs < 4 && freeTile(x, y) && hypotf((float)(x - dx0), (float)(y - (dy0 + 3))) > 2.6f && !(y <= dy0 + 1 && abs(x - dx0) <= 3)) { addP(P_LOG, x, y); logs++; }
                }
                const float ent = atan2f((float)MD.hubTy - acy, (float)MD.hubTx - acx);  // the way in faces the hub
                for (int i = 0; i < 96; i++) {
                    const float ang = i * 6.2832f / 96.f;
                    if (fabsf(remainderf(ang - ent, 6.2832f)) < 0.2f) continue;
                    const float rr = AR + r.range(-0.5f, 0.6f);
                    const float fx = acx + cosf(ang) * rr, fy = acy + sinf(ang) * rr;
                    const int x = (int)roundf(fx), y = (int)roundf(fy);
                    if (!inMap(x, y) || tileSolid(tile[y][x])) continue;
                    const float pick = r.f();
                    addDecor(pick < 0.62f ? (i & 1 ? D_REEDS1 : D_REEDS0) : pick < 0.87f ? D_STUMP : D_SKULL, fx * TS + 8.f, fy * TS + 14.f);
                }
                for (int i = 0; i < 13; i++) {  // dead trees round the ring (solid, with gaps between them: a ring you can see, not a wall)
                    const float ang = ent + 0.45f + i * (6.2832f - 0.9f) / 12.f + r.range(-0.1f, 0.1f);
                    const int x = (int)roundf(acx + cosf(ang) * (AR + 0.4f)), y = (int)roundf(acy + sinf(ang) * (AR + 0.4f));
                    if (freeTile(x, y)) addP(i & 1 ? P_DEADTREE1 : P_DEADTREE0, x, y);
                }
                for (int sd = -1; sd <= 1; sd += 2) {  // two dead trees stand either side of the way in
                    const float ang = ent + sd * 0.27f;
                    const int x = (int)roundf(acx + cosf(ang) * AR), y = (int)roundf(acy + sinf(ang) * AR);
                    if (freeTile(x, y)) addP(sd < 0 ? P_DEADTREE0 : P_DEADTREE1, x, y);
                }
            }
        }
        // the drowned chapel: a roofless stone chapel on the shore, its nave flooded (a pool of murk in front of the door, a yard of old graves behind it to the south)
        if (gotC) {
            addLandmark("DROWNED CHAPEL", B_SWAMP, cpx, cpy + 6);
            clearDisc(cpx, cpy + 2, CH_SMALL ? 7.5f : 9.f, 2);
            props.push_back({P_DROWNEDCHAPEL, cpx * TS + 8.f, cpy * TS + 15.f, 0});
            for (int j = -1; j <= 0; j++)
                for (int i = CH_SMALL ? -2 : -3; i <= (CH_SMALL ? 3 : 4); i++) holdSolid(cpx + i, cpy + j);  // the walls and the tower (the door is a flooded dark)
            for (int y = cpy + 2; y <= cpy + 5; y++)  // the flooded front (below the wall's skirt): a pool of murk with a ragged edge
                for (int x = cpx - (CH_SMALL ? 6 : 7); x <= cpx + (CH_SMALL ? 6 : 7); x++) {
                    // a lens, not a box: pointed at the ends, one row shorter at the top and the bottom, and its line wanders by more than a tile (two octaves of noise)
                    const float nx = (x - cpx) / (CH_SMALL ? 5.9f : 7.0f), ny = (y - (cpy + (CH_SMALL ? 3.5f : 3.7f))) / (CH_SMALL ? 2.0f : 2.3f);
                    const float wob = 0.30f * wMeander.GetNoise(x * 2.3f, y * 2.3f) + 0.22f * wMeander.GetNoise(x * 0.9f + 40.f, y * 1.1f - 15.f);
                    if (!inMap(x, y) || K(x, y) == 1 || K(x, y) == 3 || nx * nx + ny * ny + wob > 1.f) continue;
                    tile[y][x] = T_MURK;
                    solid[y][x] = false;
                }
            if (CH_SMALL) { addP(P_GRAVE, cpx - 5, cpy + 5); addP(P_GRAVE, cpx + 5, cpy + 5); addP(P_GRAVE, cpx - 3, cpy + 6); addP(P_GRAVE, cpx + 3, cpy + 6); }
            else { addP(P_GRAVE, cpx - 6, cpy + 5); addP(P_GRAVE, cpx + 6, cpy + 5); addP(P_GRAVE, cpx - 3, cpy + 7); addP(P_GRAVE, cpx + 3, cpy + 7); }
            for (int i = 0; i < 3; i++) addDecor(D_SKULL, (cpx + r.range(-5, 5)) * TS + 8, (cpy + r.range(5, 8)) * TS + 8);
        }
        // the Trapper's dock: a pier eight tiles out over the lagoon (laid as a boardwalk once the swamp's boardwalks are settled) with a three-tile platform at its end and a lantern,
        // a punt moored beside it, and on the shore the trapper's shed
        int shedX = 0;
        if (gotP) {
            shedX = pkx - pkd * 4;
            addLandmark("TRAPPER'S DOCK", B_SWAMP, pkx - pkd * 2, pky + 3);
            clearDisc(shedX, pky, CH_SMALL ? 4.f : 5.f, 2);
            clearDisc(pkx, pky, 1.5f, 2);
            props.push_back({P_TRAPPERSHED, shedX * TS + 8.f, pky * TS + 15.f, 0});
            for (int j = -1; j <= 0; j++)
                for (int i = -2; i <= 2; i++) holdSolid(shedX + i, pky + j);
            if (!CH_SMALL) holdSolid(shedX + 3, pky);  // the barrels (inside the smaller shed's width)
            lanterns.push_back({shedX * TS + 8.f + (CH_SMALL ? 23.f : 34.f), pky * TS + (CH_SMALL ? -5.f : -15.f), 0.8f});  // (the lantern hangs at the shed's right front)
            props.push_back({P_PUNT, (pkx + pkd * 3) * TS + 8.f, (pky + 1) * TS + 12.f, (float)(hash2(pkx, pky, 4417u) & 255u) * 0.0245f});
            for (int i = 2; i <= 4; i++) holdSolid(pkx + pkd * i, pky + 1);
            lanterns.push_back({(pkx + pkd * 8) * TS + 8.f, pky * TS - 3.f, 0.9f});
            for (int i = 1; i <= 8; i++) {
                for (int j = (i >= 6 ? -1 : 0); j <= (i >= 6 ? 1 : 0); j++) {
                    pierTiles.push_back((pky + j) * MW + pkx + pkd * i);
                    if (K(pkx + pkd * i, pky + j) < 2) K(pkx + pkd * i, pky + j) = 2;  // (nothing else grows or is set down on it)
                }
            }
            for (int i = 0; i <= 6; i++)  // and keep the water round the punt open: no cypress grows over the boat (their crowns are wide)
                for (int j = -2; j <= 4; j++)
                    if (inMap(pkx + pkd * i, pky + j) && K(pkx + pkd * i, pky + j) < 2) K(pkx + pkd * i, pky + j) = 2;
        }
        // the wisp glade: a clearing round a rune stone, a ring of luminous toadstools; wisps drift over it (drawn live, see Game::render) and a cold light stands on the stone at night
        Rng ir((uint32_t)(S * 2246822519u + 0x15A9u));  // (its own stream: nothing else on the map shifts because of the glade or the island)
        auto dryT2 = [&](int x, int y) { return inMap(x, y) && (tile[y][x] == T_MUD || tile[y][x] == T_DARK || tile[y][x] == T_DIRT); };
        if (gotL) {
            addLandmark("WISP GLADE", B_SWAMP, lgx, lgy + 2);
            clearDisc(lgx, lgy, 6.5f, 2);
            props.push_back({P_WISPSTONE, lgx * TS + 8.f, lgy * TS + 14.f, 0});
            holdSolid(lgx, lgy);
            gladeX = lgx * TS + 8.f;
            gladeY = lgy * TS + 8.f;
            const int caps = 7;
            for (int i = 0; i < caps; i++) {
                const float a = (i + ir.range(-0.25f, 0.25f)) * 6.2832f / caps, rad = CH_SMALL ? ir.range(2.6f, 3.6f) : ir.range(3.1f, 4.4f);
                const int tx = (int)lroundf(lgx + cosf(a) * rad), ty = (int)lroundf(lgy + sinf(a) * rad * 0.85f);
                if (!dryT2(tx, ty) || (tx == lgx && ty == lgy)) continue;
                const float px = tx * TS + 8.f + ir.range(-3.f, 3.f), py = ty * TS + 13.f;
                props.push_back({P_GLOWCAP, px, py, (float)(ir.next() & 3u)});
                glowCaps.push_back({px, py - (CH_SMALL ? 8.f : 12.f), 1.f});
            }
            for (int i = 0; i < 8; i++) {
                const float a = ir.range(0.f, 6.2832f), rad = ir.range(1.5f, 5.5f);
                const int tx = (int)lroundf(lgx + cosf(a) * rad), ty = (int)lroundf(lgy + sinf(a) * rad);
                if (dryT2(tx, ty)) decor.push_back({i < 5 ? D_MUSHROOM : D_VIOLET, tx * TS + 8.f + ir.range(-4.f, 4.f), ty * TS + 9.f + ir.range(-3.f, 3.f), ir.f() * 6.28f});
            }
        }
        // the herb island: a ragged island of dry mud in the middle of a lagoon, thick with the swamp's herbs, reached along a causeway of planks (laid with the dock's pier)
        if (gotI) {
            addLandmark("HERB ISLAND", B_SWAMP, isx, isy);
            for (int dy = -5; dy <= 5; dy++)
                for (int dx = -5; dx <= 5; dx++) {
                    const int x = isx + dx, y = isy + dy;
                    if (!inMap(x, y)) continue;
                    const float rr = hypotf((float)dx, (float)dy), edge = 4.f + 0.7f * wMeander.GetNoise(x * 2.7f, y * 2.7f);
                    if (rr > edge) continue;
                    tile[y][x] = rr < 1.8f ? T_DARK : T_MUD;
                    solid[y][x] = false;
                    if (K(x, y) < 2) K(x, y) = 2;
                }
            for (int k = 3; k < isL; k++) {  // the causeway: every wet tile between the island and the dry ground (the island's own edge is already ground)
                const int x = isx + DX[isd] * k, y = isy + DY[isd] * k;
                if (tile[y][x] == T_MUD || tile[y][x] == T_DARK) continue;
                pierTiles.push_back(y * MW + x);
                if (K(x, y) < 2) K(x, y) = 2;
            }
            std::vector<std::pair<int, int>> inner;
            for (int dy = -3; dy <= 3; dy++)
                for (int dx = -3; dx <= 3; dx++)
                    if (hypotf((float)dx, (float)dy) <= 2.7f && (tile[isy + dy][isx + dx] == T_MUD || tile[isy + dy][isx + dx] == T_DARK)) inner.push_back({isx + dx, isy + dy});
            for (size_t i = inner.size(); i > 1; i--) std::swap(inner[i - 1], inner[ir.next() % i]);
            const int kinds[11] = {RN_BOGWORT, RN_BOGWORT, RN_BOGWORT, RN_BOGWORT, RN_BOGWORT, RN_NIGHTSHADE, RN_NIGHTSHADE, RN_NIGHTSHADE, RN_AMBER, RN_BOGWORT, RN_NIGHTSHADE};
            for (int i = 0; i < 11 && i < (int)inner.size(); i++)
                nodes.push_back({kinds[i], inner[i].first * TS + 8.f + ir.range(-3.f, 3.f), inner[i].second * TS + 12.f + ir.range(-1.f, 2.f), ir.f() * 6.28f});
            for (int i = 0; i < 10; i++) {  // violets and poppies through the herbs, reeds round the water's edge
                const float a = ir.range(0.f, 6.2832f), rad = ir.range(0.5f, 3.6f);
                const int tx = (int)lroundf(isx + cosf(a) * rad), ty = (int)lroundf(isy + sinf(a) * rad);
                if (inMap(tx, ty)) decor.push_back({i < 6 ? D_VIOLET : i < 8 ? D_POPPY : D_MUSHROOM, tx * TS + 8.f + ir.range(-4.f, 4.f), ty * TS + 9.f + ir.range(-3.f, 3.f), ir.f() * 6.28f});
            }
            for (int i = 0; i < 6; i++) {
                const float a = i * 1.047f + ir.range(-0.3f, 0.3f), rad = ir.range(3.3f, 4.4f);
                const int tx = (int)lroundf(isx + cosf(a) * rad), ty = (int)lroundf(isy + sinf(a) * rad);
                if (inMap(tx, ty)) decor.push_back({i & 1 ? D_REEDS1 : D_REEDS0, tx * TS + 8.f, ty * TS + 12.f, ir.f() * 6.28f});
            }
        }
        if (!wv2) {
            spur((float)wx, (float)(wy + 3), 3, 1);
            spur((float)gx, (float)gy, 4, 2);
        } else {
            // v2 trails: a spanning tree over the hub, the witch tree and the graves (each one joined to the nearest on the tree), and every trail is the cheapest way
            // over the ground: it goes round the lagoons and wades the least murk, and where it has to cross a bog it makes a causeway. It is smoothed, so it winds
            // instead of stair-stepping, and it likes to run along a trail that is already there.
            struct Node { float x, y, reach; };
            std::vector<Node> N = {{(float)hx, (float)hy, 0.f}, {(float)wx, (float)(wy + 3), 3.f}, {(float)gx, (float)gy, 4.f}};
            if (gotE) N.push_back({(float)ex, (float)(ey + 2), 3.f});
            if (gotD) N.push_back({(float)dx0, (float)(dy0 + 3), 4.f});
            if (gotC) N.push_back({(float)cpx, (float)(cpy + 6), 2.f});
            if (gotP) N.push_back({(float)(pkx - pkd * 2), (float)(pky + 3), 2.f});
            if (gotL) N.push_back({(float)lgx, (float)(lgy + 3), 3.f});
            if (gotI) N.push_back({(float)(isx + DX[isd] * isL), (float)(isy + DY[isd] * isL), 1.f});
            const int nN = (int)N.size();
            auto route = [&](const Node& A, const Node& B) {
                const int sx = (int)A.x, sy = (int)A.y, tx = (int)B.x, ty = (int)B.y;
                std::vector<float> dist((size_t)MW * MH, 1e30f);
                std::vector<int> from((size_t)MW * MH, -1);
                typedef std::pair<float, int> QE;
                std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
                dist[(size_t)sy * MW + sx] = 0.f;
                pq.push({0.f, sy * MW + sx});
                while (!pq.empty()) {
                    const QE top = pq.top();
                    pq.pop();
                    const int c = top.second, cx = c % MW, cy = c / MW;
                    if (top.first > dist[c]) continue;
                    if (cx == tx && cy == ty) break;
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) {
                            if (!dx && !dy) continue;
                            const int nx = cx + dx, ny = cy + dy;
                            if (nx < 4 || ny < 4 || nx >= MW - 4 || ny >= MH - 4) continue;
                            const uint8_t t = tile[ny][nx];
                            float w = t == T_BOG ? 24.f : t == T_MURK ? 3.5f : t == T_DARK ? 1.3f : t == T_DIRT || K(nx, ny) == 1 ? 0.35f : 1.f;
                            if (K(nx, ny) == 3) w = 40.f;
                            w *= 1.f + 0.25f * wMeander.GetNoise(nx * 1.3f, ny * 1.3f);
                            if (dx && dy) w *= 1.414f;
                            const int n = ny * MW + nx;
                            if (dist[c] + w >= dist[n]) continue;
                            dist[n] = dist[c] + w;
                            from[n] = c;
                            pq.push({dist[n], n});
                        }
                }
                std::vector<std::pair<float, float>> pts;
                for (int c = ty * MW + tx; c >= 0; c = from[c]) pts.push_back({(float)(c % MW), (float)(c / MW)});
                if (pts.size() < 4) return;
                std::reverse(pts.begin(), pts.end());
                std::vector<std::pair<float, float>> sm(pts.size());
                for (size_t i = 0; i < pts.size(); i++) {  // a moving average over seven points: the corners round off
                    float ax = 0.f, ay = 0.f; int n = 0;
                    for (int k = -3; k <= 3; k++) {
                        const int j = (int)i + k;
                        if (j < 0 || j >= (int)pts.size()) continue;
                        ax += pts[j].first, ay += pts[j].second, n++;
                    }
                    sm[i] = {ax / n, ay / n};
                }
                for (const auto& q : sm) {
                    if (hypotf(q.first - A.x, q.second - A.y) < A.reach || hypotf(q.first - B.x, q.second - B.y) < B.reach) continue;
                    stampBlock((int)q.first, (int)q.second);
                }
            };
            std::vector<char> in((size_t)nN, 0);
            in[0] = 1;
            for (int step = 0; step < nN - 1; step++) {
                float best = 1e9f; int ba = 0, bb = 0;
                for (int a = 0; a < nN; a++)
                    for (int b = 0; b < nN; b++)
                        if (in[a] && !in[b]) {
                            const float d = hypotf(N[a].x - N[b].x, N[a].y - N[b].y);
                            if (d < best) best = d, ba = a, bb = b;
                        }
                in[bb] = true;
                route(N[ba], N[bb]);
            }
            // the trails may have made dry ground right up to a bog: give it its shallow rim back (never on a trail or a landmark's own ground)
            for (int y = 1; y < MH - 1; y++)
                for (int x = 1; x < MW - 1; x++)
                    if (tile[y][x] == T_BOG) {
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& d : d4) {
                            uint8_t& n = tile[y + d[1]][x + d[0]];
                            if ((n == T_MUD || n == T_DARK) && K(x + d[0], y + d[1]) != 1 && K(x + d[0], y + d[1]) != 3) n = T_MURK;
                        }
                    }
        }
    } else if (map == B_SNOW) {
        const int hx = MD.hubTx, hy = MD.hubTy;
        addLandmark("ICE FISHER'S HUT", B_SNOW, hx, hy + 2);
        clearDisc(hx, hy, 8, 2);
        props.push_back({P_ICEHUT, hx * TS + 8.f, (hy - 1) * TS + 15.f, 0});
            lanterns.push_back({hx * TS + 8.f, hy * TS + 3.f, 0.8f});  // the door is lit: a pool of warm light on the snow in front of it
        for (int i = -1; i <= 1; i++)
            for (int j = 1; j <= 2; j++) holdSolid(hx + i, hy - j);
        lanterns.push_back({hx * TS + 8.f - 8, (hy - 1) * TS - 6.f, 0.75f});
        // a small fishing pond next to the hut
        for (int y = hy + 1; y <= hy + 8; y++)
            for (int x = hx - 14; x <= hx - 5; x++) {
                if (!inMap(x, y) || inRing(x, y) || K(x, y) == 1) continue;
                float dx = (x - (hx - 9.5f)) / 4.6f, dy = (y - (hy + 4.5f)) / 3.0f;
                if (dx * dx + dy * dy < 1.f) {
                    tile[y][x] = T_ICE;
                    K(x, y) = 3;
                }
            }
        // frozen lake landmark (the ice itself is generated above); crystals along its shore
        addLandmark("FROZEN LAKE", B_SNOW, 60, 47);
        int placed = 0;
        for (int i = 0; i < 40 && placed < 7; i++) {
            float a = r.range(0, 6.28f);
            int px = (int)(60 + cosf(a) * 12.5f), py = (int)(40 + sinf(a) * 7.2f);
            if (inMap(px, py) && !inRing(px, py) && K(px, py) == 0 && (tile[py][px] == T_SNOW || tile[py][px] == T_SNOWP) && !solid[py][px]) {
                addP(P_CRYSTAL, px, py);
                placed++;
            }
        }
        // watch cairn
        const int cx = cairnTx, cy = cairnTy;
        addLandmark("WATCH CAIRN", B_SNOW, cx, cy + 2);
        clearDisc(cx, cy, 5, 2);
        // the Watch Cairn is a lookout: a stone tower with a beacon on top, the old cairn piled at its foot (reaching it shows the map; see game_logic.cpp)
        props.push_back({P_LOOKOUT, cx * TS + 8.f, (cy + 1) * TS + 12.f, 0.f});
        for (int j = 0; j <= 1; j++) holdSolid(cx, cy + j);
        lanterns.push_back({cx * TS + 8.f, (cy + 1) * TS - 38.f, 1.9f});  // the beacon: seen from a long way off at night
        addP(P_CAIRN, cx + 2, cy + 1);
        addP(P_SNOWROCK, cx - 3, cy + 1, 1, 8, 14);
        addP(P_SNOWROCK, cx + 3, cy - 1, 1, 8, 14);
        spur(60, 47, 4, 1);
        spur((float)cx, (float)cy, 3, 2);
        // the Frozen Dungeon: an ancient fortress of ice, reached by a trail from the hut (delve.hpp)
        const int fx = fortTx, fy = fortTy;
        addLandmark("FROZEN FORTRESS", B_SNOW, fx, fy + 10);
        clearDisc(fx, fy, 14, 2);
        // the fortress sprite is 256 x 288 (16 x 18 tiles): this grid is its footprint (17 columns, j = -8..8 around fx; 18 rows from fy - 9).
        // '#' is solid castle and mound; the three tiles down the middle of the lower rows are the stairs up to the door at (fx, fy + 3)
        static const char* const FORT[18] = {
            ".................",
            "........#........",
            "......#####......",
            "......#####......",
            "....#########....",
            "...###########...",
            "..#############..",
            "..#############..",
            "..#############..",
            ".###############.",
            ".###############.",
            ".###############.",
            ".######...######.",
            ".######...######.",
            "..#####...#####..",
            "..#####...#####..",
            "....###...###....",
            "......#...#......"};
        for (int k = 0; k < 18; k++)
            for (int j = -8; j <= 8; j++) {
                const int x = fx + j, y = fy - 9 + k;
                if (!inMap(x, y)) continue;
                if (FORT[k][j + 8] == '#') {
                    tile[y][x] = T_SNOWP;
                    solid[y][x] = true;
                }
                K(x, y) = 3;
            }
        props.push_back({P_FROSTGATE, fx * TS + 8.f, (fy + 3) * TS + 0.f, 0});  // sorted at the door, so a player on the stairs is drawn in front of the castle
        gate = V2(fx * TS + 8.f, (fy + 3) * TS + 4.f);
        lanterns.push_back({fx * TS + 8.f - 64, (fy + 8) * TS + 4.f, 0.7f});
        lanterns.push_back({fx * TS + 8.f + 64, (fy + 8) * TS + 4.f, 0.7f});
        spur((float)fx, (float)(fy + 10), 2, 3);
    } else if (map == B_MOUNTAIN) {
        const int hx = MD.hubTx, hy = MD.hubTy;
        addLandmark("MOUNTAIN PASS", B_MOUNTAIN, hx, hy);
        clearDisc(hx, hy, 9, 2);
        const int st[6][2] = {{-6, -3}, {-6, 3}, {6, -3}, {6, 3}, {0, -6}, {0, 6}};
        for (auto& s : st) addP(P_STANDING, hx + s[0], hy + s[1]);
        // caves: a cliff outcrop with a mouth in its south face and a trail to the foot of it
        auto makeCave = [&](int tx, int ty, const char* name, int sk, bool mine = false) {
            int y1 = ty;
            clearDisc(tx, ty + 1, 8, 2);
            for (int y = ty - 3; y <= y1; y++)
                for (int x = tx - 4; x <= tx + 4; x++) {
                    if (!inMap(x, y) || inRing(x, y) || K(x, y) == 1) continue;
                    if (y == ty - 3 && (x == tx - 4 || x == tx + 4)) continue;  // rounded corners
                    tile[y][x] = T_CLIFF;
                    solid[y][x] = true;
                    K(x, y) = 3;
                }
            props.push_back({mine ? P_MINEGATE : P_CAVE, tx * TS + 8.f, (y1 + 1) * TS + 0.f, 0});
            if (mine) gate = V2(tx * TS + 8.f, (y1 + 2) * TS + 6.f);  // E here goes down into the Abandoned Mine (delve.hpp)
            addLandmark(name, B_MOUNTAIN, tx, y1 + 2);
            // trail: hub -> a waypoint south of the outcrop -> the cave mouth
            if (mv2) {
                const auto from = trailFrom(tx, y1 + 5);
                const float len = hypotf((float)(tx - from.first), (float)(y1 + 5 - from.second));
                windTrail((float)from.first, (float)from.second, (float)tx, (float)(y1 + 5), std::min(8.f, 0.1f * len), sk);
            } else
                carveLine((float)hx, (float)hy, (float)tx, (float)(y1 + 5), 1.4f, sk);
            carveLine((float)tx, (float)(y1 + 5), (float)tx, (float)(y1 + 1), 0.f, sk);
        };
        makeCave(echoTx, echoTy, "ECHO CAVE", 1);
        makeCave(mineTx, mineTy, "ABANDONED MINE", 2, true);
        // summit cairn
        const int sx = summitTx, sy = summitTy;
        addLandmark("SUMMIT CAIRN", B_MOUNTAIN, sx, sy + 2);
        clearDisc(sx, sy, 5, 2);
        if (mv2) {  // the v2 mountains' summit: a cone of stones with a pole and a flag (art/mountain_landmark_art.hpp), three tiles wide at its foot; snow on it where the snow lies
            bool snowy = mountainZone(sx, sy).alt > tune.mSnowLine - tune.mSnowPack + 0.02f;
            for (int dy = -3; dy <= 3 && !snowy; dy++)
                for (int dx = -3; dx <= 3; dx++) snowy = snowy || tileIs(sx + dx, sy + dy, T_SNOW) || tileIs(sx + dx, sy + dy, T_SNOWP);
            props.push_back({P_MTSUMMIT, sx * TS + 8.f, sy * TS + 14.f, snowy ? 1.f : 0.f});
            for (int dx = -1; dx <= 1; dx++) holdSolid(sx + dx, sy);
            // a windbreak: four boulders in an arc on the west side, the trail side left open
            for (const auto& o : {std::make_pair(-4, -2), std::make_pair(-5, 1), std::make_pair(4, 2), std::make_pair(3, -3)}) {
                const int bx = sx + o.first, by = sy + o.second;  // (only on open ground: never on a cliff tile)
                if (inMap(bx, by) && !inRing(bx, by) && !solid[by][bx] && K(bx, by) <= 2 && !tileSolid(tile[by][bx])) addP(P_BOULDER, bx, by, 1, 8, 14);
            }
        } else
            addP(P_CAIRN, sx, sy);
        if (!mv2) {
            addP(P_BOULDER, sx + 3, sy + 1, 1, 8, 14);
            addP(P_BOULDER, sx - 3, sy - 1, 1, 8, 14);
        }
        if (mv2) {  // the summit trail: the longest on the map, and it bends the whole way
            const auto from = trailFrom(sx, sy);
            const float dx = sx - (float)from.first, dy = sy - (float)from.second, len = std::max(1.f, sqrtf(dx * dx + dy * dy)), reach = 3.f;
            windTrail((float)from.first, (float)from.second, sx - dx / len * reach, sy - dy / len * reach, std::min(11.f, std::max(5.f, 0.08f * len)), 3);
        } else
            spur((float)sx, (float)sy, 3, 3);
        // a trail to a new landmark: from the nearest trail, ending `reach` tiles short of the landmark's centre (v2)
        auto trailTo = [&](int tx, int ty, float reach, int sk) {
            const auto from = trailFrom(tx, ty);
            const float dx = tx - (float)from.first, dy = ty - (float)from.second, len = std::max(1.f, sqrtf(dx * dx + dy * dy));
            windTrail((float)from.first, (float)from.second, tx - dx / len * reach, ty - dy / len * reach, std::min(9.f, std::max(3.f, 0.08f * len)), sk);
        };
        if (mv2 && towerOk) {  // the Watchtower: an old lookout on a crag; from the top the peaks spread out on the map (game_logic.cpp), and its beacon burns at night
            const int wx = towerTx, wy = towerTy;
            addLandmark("WATCHTOWER", B_MOUNTAIN, wx, wy + 2);
            clearDisc(wx, wy, 5, 2);
            bool snowNear = mountainZone(wx, wy).alt > tune.mSnowLine - tune.mSnowPack + 0.02f;  // snow on the tower only where there is snow about
            for (int dy = -4; dy <= 4 && !snowNear; dy++)
                for (int dx = -4; dx <= 4; dx++) snowNear = snowNear || tileIs(wx + dx, wy + dy, T_SNOW) || tileIs(wx + dx, wy + dy, T_SNOWP);
            props.push_back({P_LOOKOUT, wx * TS + 8.f, (wy + 1) * TS + 12.f, snowNear ? 0.f : 1.f});
            for (int j = 0; j <= 1; j++) holdSolid(wx, wy + j);
            lanterns.push_back({wx * TS + 8.f, (wy + 1) * TS - 38.f, 1.9f});
            addP(P_BOULDER, wx + 3, wy + 1, 1, 8, 14);
            addP(P_BOULDER, wx - 3, wy - 1, 1, 8, 14);
            trailTo(wx, wy, 3.f, 4);
        }
        if (mv2 && circleOk) {  // the Stone Circle: eight standing stones round a flat boulder, on a high shoulder
            const int cx = circleTx, cy = circleTy;
            addLandmark("STONE CIRCLE", B_MOUNTAIN, cx, cy + 1);
            clearDisc(cx, cy, 7, 2);
            for (int i = 0; i < 8; i++) {
                const float a = 0.4f + i * 0.7854f;
                addP(P_STANDING, cx + (int)lroundf(cosf(a) * 4.6f), cy + (int)lroundf(sinf(a) * 3.6f));
            }
            addP(P_BOULDER, cx, cy, 1, 8, 14);
            trailTo(cx, cy, 7.f, 5);
        }
    }

    for (const auto& b : lmBlock) solid[b.second][b.first] = true;  // the trails cut above may have cleared a landmark object: block it again

    // ------------------------------------------------------------ 3a. the mountain's tidy-up (v2)
    // The ground stage lays the massifs and ridges as noise cuts, which leaves two kinds of litter that the snowfield's tidy-up (5b) already clears:
    //   stray bits  : a piece of cliff (tiles touching, diagonals included) smaller than 16 tiles is levelled, so no lone rock tile sits in the meadow
    //   pockets     : a patch of ground walled off by cliff. If the wall is thin (at most 5 tiles on the cheapest way out) a gap is cut through it; a small pocket that
    //                 cannot be opened cheaply is filled with rock; a big one is opened wherever the wall is thinnest. Nothing but ground the hub can walk to is left.
    // The cave outcrops (K >= 3), the trails and the edge wall are never touched. Ridges are NOT thinned to a line (the snowfield's are): massifs are meant to be thick.
    auto tidyMountain = [&]() {
        const int nb8[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
        const int nb4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        auto groundNear = [&](int x, int y) { return mtOpen(x, y); };  // what the ground is here when it is not rock (see mtOpen)
        auto strayBits = [&]() {
            std::vector<char> seen((size_t)MW * MH, 0);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (tile[y][x] != T_CLIFF || seen[(size_t)y * MW + x]) continue;
                    std::vector<int> cells{y * MW + x};
                    seen[(size_t)y * MW + x] = 1;
                    bool keepIt = false;
                    for (size_t h = 0; h < cells.size(); h++) {
                        const int cx = cells[h] % MW, cy = cells[h] / MW;
                        keepIt = keepIt || K(cx, cy) >= 3 || K(cx, cy) == 1 || inRing(cx, cy);
                        for (auto& o : nb8) {
                            const int nx = cx + o[0], ny = cy + o[1];
                            if (!inMap(nx, ny) || tile[ny][nx] != T_CLIFF || seen[(size_t)ny * MW + nx]) continue;
                            seen[(size_t)ny * MW + nx] = 1;
                            cells.push_back(ny * MW + nx);
                        }
                    }
                    if (cells.size() >= 16 || keepIt) continue;
                    for (int c : cells) tile[c / MW][c % MW] = groundNear(c % MW, c / MW);
                }
        };
        strayBits();
        for (int pass = 0; pass < 6; pass++) {
            auto blocked = [&](int x, int y) { return inRing(x, y) || tileSolid(tile[y][x]); };
            std::vector<int> reg((size_t)MW * MH, -1), rsz;
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (blocked(x, y) || reg[(size_t)y * MW + x] >= 0) continue;
                    const int id = (int)rsz.size();
                    rsz.push_back(0);
                    std::vector<int> st{y * MW + x};
                    reg[(size_t)y * MW + x] = id;
                    while (!st.empty()) {
                        const int c = st.back();
                        st.pop_back();
                        rsz[id]++;
                        for (auto& o : nb4) {
                            const int nx = c % MW + o[0], ny = c / MW + o[1];
                            if (!inMap(nx, ny) || blocked(nx, ny) || reg[(size_t)ny * MW + nx] >= 0) continue;
                            reg[(size_t)ny * MW + nx] = id;
                            st.push_back(ny * MW + nx);
                        }
                    }
                }
            if (!inMap(MD.hubTx, MD.hubTy) || reg[(size_t)MD.hubTy * MW + MD.hubTx] < 0) break;
            const int mainId = reg[(size_t)MD.hubTy * MW + MD.hubTx];
            // the pockets, smallest first
            std::vector<int> pockets;
            for (int id = 0; id < (int)rsz.size(); id++)
                if (id != mainId) pockets.push_back(id);
            if (pockets.empty()) break;
            std::sort(pockets.begin(), pockets.end(), [&](int a, int b) { return rsz[a] < rsz[b]; });
            std::vector<std::vector<int>> members(rsz.size());
            for (int c = 0; c < MW * MH; c++)
                if (reg[c] >= 0 && reg[c] != mainId) members[reg[c]].push_back(c);
            bool any = false;
            for (int id : pockets) {
                // the cheapest way out: a 0-1 search over the tiles (a cliff tile costs 1, ground 0) from the pocket to the hub's ground
                const int INF = 1 << 28;
                std::vector<int> dist((size_t)MW * MH, INF), par((size_t)MW * MH, -1);
                std::deque<int> dq;
                for (int c : members[id]) dist[c] = 0, dq.push_back(c);
                int found = -1;
                while (!dq.empty()) {
                    const int c = dq.front();
                    dq.pop_front();
                    if (reg[c] == mainId) { found = c; break; }
                    for (auto& o : nb4) {
                        const int nx = c % MW + o[0], ny = c / MW + o[1];
                        if (!inMap(nx, ny) || nx < 4 || ny < 4 || nx >= MW - 4 || ny >= MH - 4) continue;
                        const int nc = ny * MW + nx;
                        const bool wall = tile[ny][nx] == T_CLIFF;
                        if (wall && (K(nx, ny) >= 3 || K(nx, ny) == 1)) continue;  // an outcrop or a trail stays
                        if (!wall && tileSolid(tile[ny][nx])) continue;
                        const int cost = dist[c] + (wall ? 1 : 0);
                        if (cost >= dist[nc]) continue;
                        dist[nc] = cost, par[nc] = c;
                        if (wall) dq.push_back(nc); else dq.push_front(nc);
                    }
                }
                const int size = rsz[id], cut = found >= 0 ? dist[found] : INF;
                const bool open = found >= 0 && (size < 12 ? false : cut <= 5 ? true : size <= 200 ? false : cut <= 14);
                if (open) {
                    for (int c = found; c >= 0; c = par[c]) {
                        const int x = c % MW, y = c / MW;
                        if (tile[y][x] == T_CLIFF) tile[y][x] = groundNear(x, y);
                    }
                    any = true;
                } else if (size <= 200) {  // a hole in the rock: fill it
                    bool holdsSomething = false;
                    for (int c : members[id]) holdsSomething = holdsSomething || K(c % MW, c / MW) != 0;
                    if (holdsSomething) continue;
                    for (int c : members[id]) tile[c / MW][c % MW] = T_CLIFF;
                    any = true;
                }
            }
            if (!any) break;
        }
        strayBits();
    };
    if (mv2 && tune.mRanges > 0.5f) {
        // the edges of the ranges: the noise leaves single tiles hanging off a spine and notches one tile deep; two rounds take the first away (a cliff tile with at most one cliff
        // neighbour) and fill the second (open ground with three cliff neighbours), so an outline is made of runs and not of dust. Trails, clearings and objects (K != 0) are left alone.
        for (int round = 0; round < 2; round++) {
            std::vector<std::pair<int, uint8_t>> change;
            for (int y = 4; y < MH - 4; y++)
                for (int x = 4; x < MW - 4; x++) {
                    if (K(x, y) != 0 || solid[y][x]) continue;
                    const uint8_t t = tile[y][x];
                    const int c4 = (tile[y][x + 1] == T_CLIFF) + (tile[y][x - 1] == T_CLIFF) + (tile[y + 1][x] == T_CLIFF) + (tile[y - 1][x] == T_CLIFF);
                    if (t == T_CLIFF && c4 <= 1) change.push_back({y * MW + x, mtOpen(x, y)});
                    else if ((t == T_STONE || t == T_GRASS || t == T_DARK || t == T_SNOW || t == T_SNOWP) && c4 >= 3) change.push_back({y * MW + x, (uint8_t)T_CLIFF});
                }
            for (auto& c : change) tile[c.first / MW][c.first % MW] = c.second;
        }
    }
    if (mv2) tidyMountain();

    // ------------------------------------------------------------ 3b. the mountain's water (v2): two tarns in the high ground, a pond in the valley by the gate, and a meltwater stream
    // The pools are rough ellipses laid on open ground (no trail, no clearing, little cliff close by) and deepen the way the home forest's lakes do: shallows round the
    // shore (wade), one ring of mid water (wade, slow), and deep water in the middle (solid; the rod works on it, and the mountains' bite table of trout, pike and char
    // has been waiting for it). The tidy-up runs again afterwards, since a pool can wall off a corner. The stream is the cheapest wade from the highest tarn to the pond:
    // never through cliff, hugging nothing, wandering with a noise field, 1 tile wide and now and then 2, and where it meets a trail the trail stays (a ford).
    // Every water tile is marked K = 4, so no prop, plant, camp or resource node is put on it.
    if (mv2) {
        Rng wr(seed * 2246822519u + 0x71A9u);
        FastNoiseLite mStreamN(S + 7614);
        fbm3(mStreamN, 0.06f);
        struct Pool { int x, y; float rx, ry; };
        std::vector<Pool> pools;
        auto clearOf = [&](int cx, int cy, int rad, int& cliffs) {  // every tile within rad: ground that is free of trails, clearings and objects
            cliffs = 0;
            for (int y = cy - rad; y <= cy + rad; y++)
                for (int x = cx - rad; x <= cx + rad; x++) {
                    if (!inMap(x, y) || inRing(x, y) || x < 8 || y < 8 || x >= MW - 8 || y >= MH - 8) return false;
                    if (hypotf((float)(x - cx), (float)(y - cy)) > (float)rad) continue;
                    if (tile[y][x] == T_CLIFF) { cliffs++; continue; }
                    if (K(x, y) != 0 || solid[y][x] || tileSolid(tile[y][x])) return false;
                }
            return true;
        };
        auto makePool = [&](int xa, int xb, int ya, int yb, float rmin, float rmax, float altLo, float altHi) {
            int bx = -1, by = -1;
            float bestScore = -1e30f, brx = 0.f, bry = 0.f;
            for (int i = 0; i < 800 && (i < 400 || bx < 0); i++) {  // (the second 400 draws only when the first found nothing: any altitude will do then)
                const int x = wr.irange(xa, xb), y = wr.irange(ya, yb);
                const float rx = wr.range(rmin, rmax), ry = rx * wr.range(0.7f, 1.0f), roll = wr.f() * 4.f;
                const float alt = mountainZone(x, y).alt;
                if (i < 400 && (alt < altLo || alt > altHi)) continue;
                int cliffs = 0;
                if (!clearOf(x, y, (int)ceilf(rx) + 2, cliffs) || cliffs > 18) continue;
                bool ok = hypotf((float)(x - MD.hubTx), (float)(y - MD.hubTy)) > rx + 16.f;
                for (const Pool& q : pools) ok = ok && hypotf((float)(x - q.x), (float)(y - q.y)) > 32.f;
                if (!ok) continue;
                const float score = roll - 0.25f * cliffs;
                if (score > bestScore) bestScore = score, bx = x, by = y, brx = rx, bry = ry;
            }
            if (bx < 0) return;
            pools.push_back({bx, by, brx, bry});
            const float ph1 = wr.f() * 6.2832f, ph2 = wr.f() * 6.2832f;
            const int R = (int)ceilf(std::max(brx, bry) * 1.35f) + 1;
            std::vector<std::pair<int, int>> cells;
            for (int y = by - R; y <= by + R; y++)
                for (int x = bx - R; x <= bx + R; x++) {
                    if (!inMap(x, y) || K(x, y) != 0 || (K(x, y) == 0 && inRing(x, y))) continue;
                    const float dx = (x - bx) / brx, dy = (y - by) / bry, th = atan2f(dy, dx);
                    const float rad = 1.f + 0.17f * sinf(3.f * th + ph1) + 0.11f * sinf(5.f * th + ph2);
                    if (dx * dx + dy * dy < rad * rad) cells.push_back({x, y});
                }
            for (auto& c : cells) tile[c.second][c.first] = T_WATER, solid[c.second][c.first] = false, K(c.first, c.second) = 4;
            std::vector<std::pair<int, int>> shallow, mid;
            for (auto& c : cells) {
                int d = 3;
                for (int dy = -2; dy <= 2; dy++)
                    for (int dx = -2; dx <= 2; dx++)
                        if (inMap(c.first + dx, c.second + dy) && tile[c.second + dy][c.first + dx] != T_WATER) d = std::min(d, std::max(std::abs(dx), std::abs(dy)));
                if (d == 1) shallow.push_back(c);
                else if (d == 2) mid.push_back(c);
            }
            // a tarn high enough to be near the snow line (within 0.16 of its altitude: the high western ones) is frozen round its rim: ice over the shallows and the mid water, the deep middle still open (it can be fished from the ice,
            // which is slippery); the stream runs under it as it does through any pool
            const bool frozen = mountainZone(bx, by).alt > tune.mSnowLine - tune.mSnowPack - 0.16f;
            for (auto& c : shallow) tile[c.second][c.first] = frozen ? (uint8_t)T_ICE : (uint8_t)T_LAKE_SHALLOW;
            for (auto& c : mid) tile[c.second][c.first] = frozen ? (uint8_t)T_ICE : (uint8_t)T_LAKE_MID;
        };
        makePool(160, 218, 24, MH - 24, 7.5f, 11.f, 0.f, 0.33f);   // the pond in the valley by the gate (first: it is the one within easy reach of the start)
        if (pools.empty()) makePool(140, 222, 20, MH - 20, 5.5f, 8.f, 0.f, 0.46f);  // (a smaller pond, further afield, where the first search found no room)
        makePool(40, 150, 24, MH - 24, 5.5f, 8.f, 0.42f, 0.85f);   // a tarn in the high ground ...
        makePool(40, 150, 24, MH - 24, 5.0f, 7.5f, 0.30f, 0.85f);  // ... and a second
        if (!pools.empty()) tidyMountain();  // (a pool may have walled off a corner)
        if (pools.size() >= 2) {
            // the stream runs from the westernmost pool (the highest) to the easternmost (the pond, when there is one)
            Pool src = pools[0], dst = pools[0];
            for (const Pool& q : pools) {
                if (q.x < src.x) src = q;
                if (q.x > dst.x) dst = q;
            }
            const int N = MW * MH;
            const auto inPool = [&](int x, int y, const Pool& q) { const float dx = (x - q.x) / q.rx, dy = (y - q.y) / q.ry; return dx * dx + dy * dy < 1.f; };
            // the cheapest wade from a tile to a goal: the stream's cost per tile is 1 plus a dislike of the cliff foot, a wander from the noise, and +3 for a trail tile (so it crosses
            // a trail and does not run along one); water (the pools, frozen or not) is nearly free. `avoid` (when set) makes the tiles round that point dear: the leg after a ford
            // leaves on the far side. Returns the tiles goal-first, empty when there is no way.
            // landmark objects (K == 3: a tower, standing stones, a cave's rock face, boulders) are kept three tiles clear of the stream: it does not run through a landmark's clearing
            const auto hardNear = [&](int x, int y) {
                for (int dy = -3; dy <= 3; dy++)
                    for (int dx = -3; dx <= 3; dx++)
                        if (inMap(x + dx, y + dy) && K(x + dx, y + dy) == 3) return true;
                return false;
            };
            auto route = [&](int start, const std::function<bool(int, int)>& isGoal, int avoidX, int avoidY) {
                std::vector<float> dist((size_t)N, 1e30f);
                std::vector<int> par((size_t)N, -1);
                using QE = std::pair<float, int>;
                std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
                dist[start] = 0.f;
                pq.push({0.f, start});
                int goal = -1;
                while (!pq.empty()) {
                    const auto [d0, c] = pq.top();
                    pq.pop();
                    if (d0 > dist[c]) continue;
                    const int cx = c % MW, cy = c / MW;
                    if (isGoal(cx, cy)) { goal = c; break; }
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) {
                            if (!dx && !dy) continue;
                            const int nx = cx + dx, ny = cy + dy;
                            if (!inMap(nx, ny) || nx < 5 || ny < 5 || nx >= MW - 5 || ny >= MH - 5) continue;
                            const uint8_t t = tile[ny][nx];
                            const bool wet = tileLake(t) || t == T_ICE;
                            if (t == T_CLIFF || (!wet && (K(nx, ny) >= 3 || solid[ny][nx] || tileSolid(t) || hardNear(nx, ny)))) continue;
                            int cl4 = 0;  // keep off the cliff foot a little
                            for (int k = 0; k < 4; k++) cl4 += inMap(nx + (k == 0) - (k == 1), ny + (k == 2) - (k == 3)) && tile[ny + (k == 2) - (k == 3)][nx + (k == 0) - (k == 1)] == T_CLIFF;
                            const float step = (dx && dy) ? 1.414f : 1.f;
                            float cost = step * (wet ? 0.3f : 1.f + 0.6f * cl4 + 2.4f * fn01(mStreamN, (float)nx, (float)ny) + (K(nx, ny) == 1 ? 3.f : 0.f));
                            if (avoidX >= 0 && hypotf((float)(nx - avoidX), (float)(ny - avoidY)) < 5.f) cost += 6.f;
                            const int nc = ny * MW + nx;
                            if (d0 + cost < dist[nc]) dist[nc] = d0 + cost, par[nc] = c, pq.push({d0 + cost, nc});
                        }
                }
                std::vector<int> path;
                for (int c = goal; goal >= 0 && c >= 0; c = par[c]) path.push_back(c);
                return path;
            };
            const auto toPond = [&](int x, int y) { return inPool(x, y, dst); };
            const int s0 = src.y * MW + src.x;
            // a ford: the trail tile nearest the straight line from the source to the pond (between a fifth and four fifths of the way, within 70 tiles of the line); the stream
            // runs to it and out the far side, and the trail stays dirt across it (the water is not laid on a trail)
            std::vector<int> path;
            int fordX = -1, fordY = -1;  // where the stream crosses a trail, if it does
            {
                const float lx0 = (float)src.x, ly0 = (float)src.y, lx1 = (float)dst.x, ly1 = (float)dst.y, ll = std::max(1.f, hypotf(lx1 - lx0, ly1 - ly0));
                int fx = -1, fy = -1;
                float bestD = 70.f;
                for (int y = 6; y < MH - 6; y++)
                    for (int x = 6; x < MW - 6; x++) {
                        if (K(x, y) != 1 || tile[y][x] != T_DIRT) continue;
                        const float u = ((x - lx0) * (lx1 - lx0) + (y - ly0) * (ly1 - ly0)) / (ll * ll);
                        if (u < 0.2f || u > 0.8f) continue;
                        const float d = fabsf((x - lx0) * (ly1 - ly0) - (y - ly0) * (lx1 - lx0)) / ll;
                        if (d < bestD || (d == bestD && hash2(x, y, S + 9111u) & 1u)) bestD = d, fx = x, fy = y;
                    }
                if (fx >= 0) {
                    std::vector<int> leg1 = route(s0, [&](int x, int y) { return x == fx && y == fy; }, -1, -1);
                    if (!leg1.empty()) {
                        const int prevTile = leg1.size() > 1 ? leg1[1] : leg1[0];  // the tile the first leg came to the ford from
                        std::vector<int> leg2 = route(fy * MW + fx, toPond, prevTile % MW, prevTile / MW);
                        if (!leg2.empty()) {
                            path = leg2;
                            path.insert(path.end(), leg1.begin(), leg1.end());
                            fordX = fx, fordY = fy;
                        }
                    }
                }
                if (path.empty()) path = route(s0, toPond, -1, -1);
            }
            if (!path.empty()) {
                auto wade = [&](int x, int y) {  // a stream tile: on plain ground and on the cleared margin of a trail; on the trail itself only at the ford (the water runs across it: a wade)
                    if (!inMap(x, y) || inRing(x, y)) return;
                    const bool atFord = fordX >= 0 && hypotf((float)(x - fordX), (float)(y - fordY)) <= 3.f;
                    const int k = K(x, y);
                    if ((k != 0 && k != 2 && !(atFord && k == 1)) || solid[y][x] || tile[y][x] == T_CLIFF || tileSolid(tile[y][x]) || tileLake(tile[y][x]) || tile[y][x] == T_ICE || hardNear(x, y)) return;
                    if (tile[y][x] == T_DIRT && !atFord) return;
                    tile[y][x] = T_SHALLOW, K(x, y) = 4;
                };
                for (size_t i = 0; i < path.size(); i++) {
                    const int c = path[i], prev = i ? path[i - 1] : -1;
                    const int x = c % MW, y = c / MW;
                    wade(x, y);
                    if (prev >= 0 && prev % MW != x && prev / MW != y) wade(prev % MW, y);  // a diagonal step: join the two tiles
                    if ((hash2(x, y, S + 9101u) & 3u) == 0) wade(x + (hash2(x, y, S + 9102u) & 1u), y + (hash2(x, y, S + 9103u) & 1u ? 1 : 0));  // now and then two wide
                }
            }
        }
        // the pools are places: walk up to one and it is discovered (the landmark stands on the shore, on the side that faces the hub)
        {
            std::vector<Pool> byX = pools;
            std::sort(byX.begin(), byX.end(), [](const Pool& a, const Pool& b) { return a.x < b.x; });
            for (size_t i = 0; i < byX.size(); i++) {
                const Pool& q = byX[i];
                float dx = (float)(MD.hubTx - q.x), dy = (float)(MD.hubTy - q.y);
                const float len = std::max(1.f, hypotf(dx, dy));
                dx /= len, dy /= len;
                int lx = q.x, ly = q.y;
                bool out = false;
                for (float t = 0.f; t < 40.f; t += 0.5f) {
                    const int x = (int)(q.x + dx * t), y = (int)(q.y + dy * t);
                    if (!inMap(x, y)) break;
                    const bool wet = tileLake(tile[y][x]) || tile[y][x] == T_SHALLOW || tile[y][x] == T_ICE;
                    if (!wet && !tileSolid(tile[y][x])) { if (out) { lx = x, ly = y; break; } out = true; }
                }
                const char* nm = i + 1 == byX.size() ? "MELTWATER POND" : i == 0 ? "HIGH TARN" : "STILL TARN";
                addLandmark(nm, B_MOUNTAIN, lx, ly);
            }
        }
        // the shores: reeds and pebbles on the bank, reeds and (low down) lily pads in the shallows, pebbles along the stream. Hash-placed, nothing from the random stream.
        for (int y = 4; y < MH - 4; y++)
            for (int x = 4; x < MW - 4; x++) {
                const uint8_t t = tile[y][x];
                const uint32_t h = hash2(x, y, S + 9401u), h2 = hash2(x, y, S + 9402u);
                const float fx = x * (float)TS + 3.f + (float)(h2 % 11u), fy = y * (float)TS + 8.f + (float)((h2 >> 8) % 8u), ph = (float)(h2 >> 16 & 255u) * 0.0245f;
                const int roll = (int)(h % 100u);
                if (t == T_LAKE_SHALLOW) {
                    if (roll < 9) decor.push_back({(h2 & 1024u) ? D_REEDS1 : D_REEDS0, fx, fy, ph});
                    else if (roll < 15 && mountainZone(x, y).alt < 0.6f) decor.push_back({D_LILY, fx, fy, ph});
                } else if (t == T_SHALLOW) {
                    if (roll < 4) decor.push_back({D_PEBBLES, fx, fy, ph});
                } else if ((t == T_STONE || t == T_GRASS || t == T_DARK || t == T_SNOW || t == T_SNOWP) && K(x, y) <= 2 && !solid[y][x]) {
                    bool bank = false;
                    for (int dy = -1; dy <= 1 && !bank; dy++)
                        for (int dx = -1; dx <= 1 && !bank; dx++) bank = inMap(x + dx, y + dy) && (tileLake(tile[y + dy][x + dx]) || tile[y + dy][x + dx] == T_SHALLOW);
                    if (!bank) continue;
                    if (roll < 22) decor.push_back({(h2 & 1024u) ? D_REEDS1 : D_REEDS0, fx, fy, ph});
                    else if (roll < 34) decor.push_back({D_PEBBLES, fx, fy, ph});
                }
            }
    }

    // ------------------------------------------------------------ 3c. trail cairns (v2)
    // Above the treeline a trail is marked the way real ones are, with small stacked-stone cairns: up to eight, at least 20 tiles apart, a couple of tiles off the trail.
    if (mv2) {
        std::vector<std::pair<int, int>> cand, chosen;
        for (int y = 6; y < MH - 6; y++)
            for (int x = 6; x < MW - 6; x++)
                if (tile[y][x] == T_DIRT && K(x, y) == 1 && hypotf((float)(x - MD.hubTx), (float)(y - MD.hubTy)) > 30.f && mountainZone(x, y).alt > tune.mTreeLo) cand.push_back({x, y});
        std::sort(cand.begin(), cand.end(), [&](const std::pair<int, int>& a, const std::pair<int, int>& b) { return hash2(a.first, a.second, S + 9301u) < hash2(b.first, b.second, S + 9301u); });
        static const int OFF[8][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}, {2, 2}, {-2, -2}, {2, -2}, {-2, 2}};
        for (const auto& c : cand) {
            if (chosen.size() >= 8) break;
            bool far = true;
            for (const auto& q : chosen) far = far && hypotf((float)(c.first - q.first), (float)(c.second - q.second)) >= 20.f;
            if (!far) continue;
            for (auto& o : OFF) {
                const int ox = c.first + o[0], oy = c.second + o[1];
                if (!inMap(ox, oy) || inRing(ox, oy) || solid[oy][ox] || K(ox, oy) > 2) continue;
                const uint8_t t = tile[oy][ox];
                if (t != T_STONE && t != T_GRASS && t != T_DARK && t != T_SNOW && t != T_SNOWP) continue;
                bool clear = true;
                for (int dy = -2; dy <= 2 && clear; dy++)
                    for (int dx = -2; dx <= 2 && clear; dx++) clear = !inMap(ox + dx, oy + dy) || K(ox + dx, oy + dy) < 3;
                if (!clear) continue;
                props.push_back({P_MTCAIRN, ox * TS + 8.f, oy * TS + 15.f, (t == T_SNOW || t == T_SNOWP || mountainZone(ox, oy).alt > tune.mSnowLine - tune.mSnowPack + 0.02f) ? 1.f : 0.f});
                holdSolid(ox, oy);
                chosen.push_back(c);
                break;
            }
        }
    }

    // ------------------------------------------------------------ 3d. scree at the foot of the cliffs (v2)
    // Rock that falls off a wall lies at its foot: gravel (and a few pebbles) on the stone within two tiles of a cliff, thickest on the south side where the face looks at you.
    // Decor only, hash-placed and not solid: nothing is blocked and nothing from the random stream is used.
    if (mv2) {
        for (int y = 4; y < MH - 4; y++)
            for (int x = 4; x < MW - 4; x++) {
                if (tile[y][x] != T_STONE || K(x, y) > 2 || solid[y][x]) continue;
                int d = 3;
                for (int dy = -2; dy <= 2; dy++)
                    for (int dx = -2; dx <= 2; dx++)
                        if (tile[y + dy][x + dx] == T_CLIFF) d = std::min(d, std::max(abs(dx), abs(dy)));
                if (d > 2) continue;
                const bool south = tile[y - 1][x] == T_CLIFF || tile[y - 2][x] == T_CLIFF;  // the wall is north of this tile: its face is what stands over it
                const uint32_t h = hash2(x, y, S + 9501u), h2 = hash2(x, y, S + 9502u);
                const int roll = (int)(h % 100u), pGravel = south ? (d == 1 ? 46 : 26) : (d == 1 ? 24 : 10);
                const float fx = x * (float)TS + 2.f + (float)(h2 % 12u), fy = y * (float)TS + 7.f + (float)((h2 >> 8) % 9u), ph = (float)(h2 >> 16 & 255u) * 0.0245f;
                if (roll < pGravel) decor.push_back({D_GRAVEL, fx, fy, ph});
                else if (roll < pGravel + (south ? 7 : 3)) decor.push_back({D_PEBBLES, fx, fy, ph});
            }
    }

    // ------------------------------------------------------------ 3e. signposts (v2)
    // Every landmark has a signpost standing a few tiles out along the way in to it, on the side the nearest trail comes from, its point turned to the place (art/mountain_sign.hpp:
    // PASS, CAVE, MINE, PEAK, TOWER, RING, TARN, POND). One sign each, kept clear of other objects, of the trails themselves, of the water and of each other. Snow on the board
    // above the snow line. Tile hash only; no random numbers.
    if (mv2) {
        auto textOf = [](const char* n) {
            const std::string s(n);
            return s == "MOUNTAIN PASS" ? 0 : s == "ECHO CAVE" ? 1 : s == "ABANDONED MINE" ? 2 : s == "SUMMIT CAIRN" ? 3 : s == "WATCHTOWER" ? 4 : s == "STONE CIRCLE" ? 5 : (s == "HIGH TARN" || s == "STILL TARN") ? 6 : s == "MELTWATER POND" ? 7 : -1;
        };
        std::vector<std::pair<int, int>> placedSigns;
        for (const Landmark& l : landmarks) {
            const int which = textOf(l.name);
            if (which < 0) continue;
            const int lx = (int)(l.x / TS), ly = (int)(l.y / TS);
            // The sign stands to one SIDE of the landmark (its horizontal offset at least 1.3 times the vertical, and 3+ tiles), so that the board's point, left or right, tells the
            // truth; 3.5..9.5 tiles out, on free ground, as near five tiles out as it can be and as near a trail as it can be (a sign beside the way in).
            int sx = -1, sy = -1;
            for (int pass = 0; pass < 2 && sx < 0; pass++) {
                float bestScore = 1e30f;
                for (int y = ly - 10; y <= ly + 10; y++)
                    for (int x = lx - 11; x <= lx + 11; x++) {
                        const int dx = x - lx, dy = y - ly;
                        const float dist = hypotf((float)dx, (float)dy);
                        if (dist < 3.5f || dist > 9.5f) continue;
                        if (pass == 0 && (abs(dx) < 3 || abs(dx) < 1.3f * abs(dy))) continue;
                        if (!inMap(x, y) || inRing(x, y) || x < 5 || y < 5 || x >= MW - 5 || y >= MH - 5 || solid[y][x] || K(x, y) == 1 || K(x, y) > 2) continue;
                        const uint8_t t = tile[y][x];
                        if (t != T_STONE && t != T_GRASS && t != T_DARK && t != T_SNOW && t != T_SNOWP) continue;
                        bool clear = true;
                        for (int ey = -1; ey <= 1 && clear; ey++)
                            for (int ex = -1; ex <= 1; ex++) clear = clear && (K(x + ex, y + ey) < 3) && tile[y + ey][x + ex] != T_CLIFF && !tileLake(tile[y + ey][x + ex]) && tile[y + ey][x + ex] != T_SHALLOW && tile[y + ey][x + ex] != T_ICE;
                        for (const auto& q : placedSigns) clear = clear && hypotf((float)(x - q.first), (float)(y - q.second)) >= 10.f;
                        if (!clear) continue;
                        float td = 8.f;  // the distance to the nearest trail tile within 6 tiles
                        for (int ty = y - 6; ty <= y + 6; ty++)
                            for (int tx = x - 6; tx <= x + 6; tx++)
                                if (inMap(tx, ty) && K(tx, ty) == 1 && tile[ty][tx] == T_DIRT) td = std::min(td, hypotf((float)(tx - x), (float)(ty - y)));
                        const float score = fabsf(dist - 5.5f) + 0.9f * td + 0.4f * abs(dy);
                        if (score < bestScore) bestScore = score, sx = x, sy = y;
                    }
            }
            if (sx < 0) continue;
            const bool left = lx < sx, snowy = mountainZone(sx, sy).alt > tune.mSnowLine - tune.mSnowPack + 0.02f || tile[sy][sx] == T_SNOW || tile[sy][sx] == T_SNOWP;
            const int code = which | (left ? 8 : 0) | (snowy ? 16 : 0);
            props.push_back({P_MTSIGN, sx * TS + 8.f, sy * TS + 15.f, (float)code});
            holdSolid(sx, sy);
            placedSigns.push_back({sx, sy});
        }
    }

    // ------------------------------------------------------------ 3c. streams (v2 swamp)
    // The biggest lagoons are joined by a spanning tree (each one to the nearest already on it) of meandering murk streams, two to four tiles wide: the same
    // wander as the desert's washes (a direction that bends with a smooth noise and is pulled on to its target). A stream starts inside one lagoon and ends in
    // another, is bent away from the hub and the landmarks, and cuts only plain ground: a trail it crosses stays a ford, a landmark's cleared yard stays dry.
    if (wv2 && tune.wStreamN > 1.5f) {
        struct Pt { float x, y; };
        struct Lag { int size; float cx, cy; int ax, ay; };
        std::vector<int> lagId((size_t)MW * MH, -1);
        std::vector<Lag> lags;
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                if (tile[y][x] != T_BOG || lagId[(size_t)y * MW + x] >= 0) continue;
                const int id = (int)lags.size();
                std::vector<int> comp{y * MW + x};
                lagId[(size_t)y * MW + x] = id;
                double sx = 0, sy = 0;
                for (size_t qi = 0; qi < comp.size(); qi++) {
                    const int cx = comp[qi] % MW, cy = comp[qi] / MW;
                    sx += cx, sy += cy;
                    const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (auto& d : d4) {
                        const int nx = cx + d[0], ny = cy + d[1];
                        if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || tile[ny][nx] != T_BOG || lagId[(size_t)ny * MW + nx] >= 0) continue;
                        lagId[(size_t)ny * MW + nx] = id;
                        comp.push_back(ny * MW + nx);
                    }
                }
                Lag L{(int)comp.size(), (float)(sx / comp.size()), (float)(sy / comp.size()), comp[0] % MW, comp[0] / MW};
                float bd = 1e9f;  // the tile of the lagoon nearest its middle: where a stream starts or ends
                for (int c : comp) {
                    const float d = hypotf(c % MW - L.cx, c / MW - L.cy);
                    if (d < bd) bd = d, L.ax = c % MW, L.ay = c / MW;
                }
                lags.push_back(L);
            }
        std::vector<int> order(lags.size());
        for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return lags[a].size != lags[b].size ? lags[a].size > lags[b].size : a < b; });
        const int nLag = std::min((int)order.size(), (int)(tune.wStreamN + 0.5f));
        std::vector<Pt> avoid{{(float)MD.hubTx, (float)MD.hubTy}};
        for (const Landmark& l : landmarks) avoid.push_back({l.x / TS, l.y / TS});
        const float avoidR = 11.f;
        auto walk = [&](const Lag& A, const Lag& B, int bId, std::vector<Pt>& out) {
            float px = (float)A.ax, py = (float)A.ay, dirx = (float)(B.ax - A.ax), diry = (float)(B.ay - A.ay);
            { const float l0 = hypotf(dirx, diry); if (l0 < 1.f) return false; dirx /= l0; diry /= l0; }
            for (int step = 0; step < 520; step++) {
                float ux = (float)B.ax - px, uy = (float)B.ay - py;
                const float dist = hypotf(ux, uy);
                if (dist < 1.5f) return out.size() > 6;
                ux /= dist; uy /= dist;
                const float m = wMeander.GetNoise(px, py) * 2.4f * cl(dist / 12.f, 0.f, 1.f);  // the wander dies away near the end
                float vx = ux - uy * m * 0.8f, vy = uy + ux * m * 0.8f;
                for (const Pt& a : avoid) {  // bend away from the hub and the landmarks
                    const float ad = hypotf(px - a.x, py - a.y);
                    if (ad < avoidR + 4.f) vx += (px - a.x) / std::max(ad, 0.5f) * 1.4f * (1.f - ad / (avoidR + 4.f)), vy += (py - a.y) / std::max(ad, 0.5f) * 1.4f * (1.f - ad / (avoidR + 4.f));
                }
                dirx = dirx * 0.65f + vx * 0.35f;
                diry = diry * 0.65f + vy * 0.35f;
                const float dl = hypotf(dirx, diry);
                dirx /= dl; diry /= dl;
                px += dirx * 0.8f;
                py += diry * 0.8f;
                const int ix = (int)px, iy = (int)py;
                if (ix < 6 || iy < 6 || ix >= MW - 6 || iy >= MH - 6) return false;
                for (const Pt& a : avoid) if (hypotf(px - a.x, py - a.y) < avoidR - 2.f) return false;
                if (lagId[(size_t)iy * MW + ix] == bId) return out.size() > 6;
                out.push_back({px, py});
            }
            return false;
        };
        std::vector<char> joined(order.size(), 0);
        if (!order.empty()) joined[0] = 1;
        for (int step = 1; step < nLag; step++) {
            float best = 1e9f; int ba = -1, bb = -1;
            for (int a = 0; a < nLag; a++)
                for (int b = 0; b < nLag; b++)
                    if (joined[a] && !joined[b]) {
                        const float d = hypotf(lags[order[a]].cx - lags[order[b]].cx, lags[order[a]].cy - lags[order[b]].cy);
                        if (d < best) best = d, ba = a, bb = b;
                    }
            if (bb < 0) break;
            joined[bb] = 1;
            if (best > 120.f) continue;
            const Lag& A = lags[order[ba]];
            const Lag& B = lags[order[bb]];
            std::vector<Pt> path;
            if (!walk(A, B, order[bb], path)) continue;
            for (const Pt& q : path) {
                const float c = tune.wStreamW * (0.9f + 0.4f * wMeander.GetNoise(q.x * 0.5f + 31.f, q.y * 0.5f));  // the half width wanders a little
                const int R = (int)ceilf(c) + 1;
                for (int y = (int)q.y - R; y <= (int)q.y + R; y++)
                    for (int x = (int)q.x - R; x <= (int)q.x + R; x++) {
                        if (!inMap(x, y) || inRing(x, y)) continue;
                        if (K(x, y) == 1 && tile[y][x] == T_DIRT) {  // the stream runs on under a trail: the trail crosses it on planks
                            if (hypotf(x + 0.5f - q.x, y + 0.5f - q.y) <= c + 0.5f) plank[y][x] = 1;
                            continue;
                        }
                        if (K(x, y) != 0 || tile[y][x] == T_BOG || solid[y][x]) continue;
                        if (hypotf(x + 0.5f - q.x, y + 0.5f - q.y) <= c) tile[y][x] = T_MURK;
                    }
            }
        }
        // the streams, the trails and the shore rims leave a few specks of their own: one more tidy pass (never on a trail or a landmark's ground)
        for (int ps = 0, passes = (int)(tune.wSmooth + 0.5f) > 0 ? 2 : 0; ps < passes; ps++) {
            std::vector<std::pair<int, uint8_t>> chg;
            for (int y = 4; y < MH - 4; y++)
                for (int x = 4; x < MW - 4; x++) {
                    const uint8_t c = tile[y][x];
                    if (c == T_BOG || c == T_DIRT || K(x, y) != 0) continue;
                    const uint8_t nb[4] = {tile[y][x + 1], tile[y][x - 1], tile[y + 1][x], tile[y - 1][x]};
                    int diff = 0;
                    for (uint8_t q : nb) diff += q != c;
                    if (diff < 3) continue;
                    int cnt[(T_LAKE_MID + 1)] = {};
                    for (uint8_t q : nb) if (q != c && q != T_BOG && q != T_DIRT) cnt[q]++;
                    int best = -1;
                    for (int k = 0; k < (T_LAKE_MID + 1); k++) if (cnt[k] > 0 && (best < 0 || cnt[k] > cnt[best])) best = k;
                    if (best >= 0) chg.push_back({y * MW + x, (uint8_t)best});
                }
            for (auto& c : chg) tile[c.first / MW][c.first % MW] = c.second;
        }
        // boardwalks: the trail tiles that were laid over water or that a stream runs under (plank == 1 so far), plus trail tiles with water on most sides. The tile stays
        // trail ground (same walking, same collision); the renderer lays planks over it. Gaps of one tile are closed and runs of fewer than six tiles (or with little water beside them) dropped,
        // so a boardwalk is a deck and not a scatter of boards.
        {
            auto wet = [&](int x, int y) { return inMap(x, y) && (tile[y][x] == T_MURK || tile[y][x] == T_BOG); };
            auto trail = [&](int x, int y) { return inMap(x, y) && K(x, y) == 1 && tile[y][x] == T_DIRT; };
            for (int y = 1; y < MH - 1; y++)
                for (int x = 1; x < MW - 1; x++) {
                    if (!trail(x, y)) { plank[y][x] = 0; continue; }
                    int wn = 0;
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) wn += (dx || dy) && wet(x + dx, y + dy);
                    if (wn >= 5) plank[y][x] = 1;
                }
            for (int pass = 0; pass < 2; pass++) {
                std::vector<int> add;
                for (int y = 1; y < MH - 1; y++)
                    for (int x = 1; x < MW - 1; x++)
                        if (trail(x, y) && !plank[y][x] && ((plank[y][x - 1] && plank[y][x + 1]) || (plank[y - 1][x] && plank[y + 1][x]) || plank[y][x - 1] + plank[y][x + 1] + plank[y - 1][x] + plank[y + 1][x] >= 3)) add.push_back(y * MW + x);
                for (int c : add) plank[c / MW][c % MW] = 1;
            }
            for (int y = 2; y < MH - 2; y++)  // a deck is for crossing water: not where the ground round it is dry
                for (int x = 2; x < MW - 2; x++) {
                    if (!plank[y][x]) continue;
                    int wn = 0;
                    for (int dy = -2; dy <= 2; dy++)
                        for (int dx = -2; dx <= 2; dx++) wn += wet(x + dx, y + dy);
                    if (wn < 4 || solid[y][x]) plank[y][x] = 0;  // (nor under the stilt hut, which stands on the hub's ground)
                }
            std::vector<char> seen((size_t)MW * MH, 0);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (!plank[y][x] || seen[(size_t)y * MW + x]) continue;
                    std::vector<int> comp{y * MW + x};
                    seen[(size_t)y * MW + x] = 1;
                    for (size_t i = 0; i < comp.size(); i++) {
                        const int cx = comp[i] % MW, cy = comp[i] / MW;
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& d : d4) {
                            const int nx = cx + d[0], ny = cy + d[1];
                            if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || !plank[ny][nx] || seen[(size_t)ny * MW + nx]) continue;
                            seen[(size_t)ny * MW + nx] = 1;
                            comp.push_back(ny * MW + nx);
                        }
                    }
                    int near = 0;  // tiles of the deck with water right beside them
                    for (int c : comp)
                        for (int dy = -1; dy <= 1; dy++)
                            for (int dx = -1; dx <= 1; dx++)
                                if ((dx || dy) && wet(c % MW + dx, c / MW + dy)) { near++; dy = dx = 2; }
                    if (comp.size() < 6 || near * 2 < (int)comp.size())
                        for (int c : comp) plank[c / MW][c % MW] = 0;
                }
            for (int c : pierTiles) {  // the Trapper's dock: its pier is laid over the water (trail ground, walkable, with planks over it)
                const int px = c % MW, py = c / MW;
                tile[py][px] = T_DIRT;
                solid[py][px] = false;
                K(px, py) = 1;
                plank[py][px] = 1;
            }
        }
    }

    // ------------------------------------------------------------ 3b. dry riverbeds (v2 desert)
    // Washes: a handful of channels that each start in the badlands and meander down to the oasis or a waterhole (the same wander as the forest's brooks:
    // a direction that bends with a smooth noise and is pulled back towards the water), narrow at the head and wider downstream, with now and then a
    // tributary that joins from the side. wadi[][] holds how near a tile is to a channel's line (255 on it, 0 four tiles out): >= 128 is the bed itself, which
    // is cut through the dunes and the rock as plain sand (the renderer draws it as cracked mud and pebbles); the rest is the bank, where plants gather.
    if (dv2 && tune.dWashN > 0.4f) {
        Rng wr(seed * 2891336453u + 0x77AD1u);
        FastNoiseLite dMeander(S + 7461);
        dMeander.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); dMeander.SetFrequency(0.10f);
        struct Pt { float x, y; };
        std::vector<Pt> sinks{{(float)oasTx, (float)oasTy}};
        for (const Outpost& o : outposts)
            if (o.kind == 0) sinks.push_back({(float)o.x, (float)o.y});
        // walks from (sx, sy) towards (tx, ty); true when it got there (a main channel: when it reached the grass or the water)
        auto walk = [&](float sx, float sy, float tx, float ty, bool toWater, std::vector<Pt>& out) {
            float px = sx, py = sy, dirx = tx - sx, diry = ty - sy;
            { const float l0 = hypotf(dirx, diry); if (l0 < 1.f) return false; dirx /= l0; diry /= l0; }
            for (int step = 0; step < 700; step++) {
                float ux = tx - px, uy = ty - py;
                const float dist = hypotf(ux, uy);
                if (dist < (toWater ? 1.5f : 2.5f)) return out.size() > 8;
                ux /= dist; uy /= dist;
                const float m = dMeander.GetNoise(px, py) * 2.6f * cl(dist / 14.f, 0.f, 1.f);  // the wander dies away near the end
                const float vx = ux - uy * m * 0.8f, vy = uy + ux * m * 0.8f;
                dirx = dirx * 0.65f + vx * 0.35f;
                diry = diry * 0.65f + vy * 0.35f;
                const float dl = hypotf(dirx, diry);
                dirx /= dl; diry /= dl;
                px += dirx * 0.8f;
                py += diry * 0.8f;
                const int ix = (int)px, iy = (int)py;
                if (ix < 6 || iy < 6 || ix >= MW - 6 || iy >= MH - 6 || hypotf((float)(ix - MD.hubTx), (float)(iy - MD.hubTy)) < 10.f) return false;
                if (toWater && (tile[iy][ix] == T_GRASS || tile[iy][ix] == T_WATER)) return out.size() > 12;
                out.push_back({px, py});
            }
            return false;
        };
        auto stamp = [&](const std::vector<Pt>& path, float w0, float w1) {
            const int n = (int)path.size();
            for (int i = 0; i < n; i++) {
                const float c = w0 + (w1 - w0) * (i / (float)n);  // the bed's half width here: it widens downstream
                const int R = (int)ceilf(c + 4.f) + 1;
                for (int y = (int)path[i].y - R; y <= (int)path[i].y + R; y++)
                    for (int x = (int)path[i].x - R; x <= (int)path[i].x + R; x++) {
                        if (!inMap(x, y) || inRing(x, y)) continue;
                        const float d = hypotf(x + 0.5f - path[i].x, y + 0.5f - path[i].y);
                        const float v = d <= c ? 255.f : 127.f * (1.f - (d - c) / 4.f);  // the bank stays under 128
                        if (v > wadi[y][x]) wadi[y][x] = (uint8_t)v;
                    }
            }
        };
        std::vector<std::pair<int, int>> srcs;
        const int want = (int)(tune.dWashN + 0.5f);
        for (int i = 0; i < 600 && (int)srcs.size() < want; i++) {  // heads: in the badlands, spaced out, not at the hub
            const int x = wr.irange(10, MW - 11), y = wr.irange(10, MH - 11);
            if (desertZone(x, y).rock <= 0.45f || hypotf((float)(x - MD.hubTx), (float)(y - MD.hubTy)) < 18.f) continue;
            bool ok = true;
            for (const auto& q : srcs) ok = ok && hypotf((float)(x - q.first), (float)(y - q.second)) >= 26.f;
            if (ok) srcs.push_back({x, y});
        }
        std::vector<std::vector<Pt>> mains;
        for (size_t si = 0; si < srcs.size(); si++) {
            const auto& sc = srcs[si];
            const Pt* tg = nullptr;
            float bd = 1e9f;
            for (const Pt& k : sinks) {
                const float d = hypotf(k.x - sc.first, k.y - sc.second);
                if (d >= 25.f && d < bd) bd = d, tg = &k;
            }
            { const float d0 = hypotf(sinks[0].x - sc.first, sinks[0].y - sc.second);  // every other head drains to the oasis, if it is within reach
              if (si % 2 == 0 && d0 >= 25.f && d0 <= 150.f) tg = &sinks[0], bd = d0; }
            if (!tg || bd > 150.f) continue;
            std::vector<Pt> path;
            if (!walk((float)sc.first, (float)sc.second, tg->x, tg->y, true, path) || path.size() < 24) continue;
            stamp(path, 0.5f, 2.0f);
            mains.push_back(path);
        }
        for (const auto& mp : mains) {  // a tributary: from a side, to a point 45-70% of the way down the main channel
            if (mp.size() < 50 || !wr.chance(0.7f)) continue;
            const Pt& J = mp[(size_t)(mp.size() * wr.range(0.45f, 0.70f))];
            const float a = wr.range(0.f, 6.28f), off = wr.range(16.f, 26.f);
            std::vector<Pt> path;
            if (walk(J.x + cosf(a) * off, J.y + sinf(a) * off, J.x, J.y, false, path) && path.size() >= 12) stamp(path, 0.3f, 0.9f);
        }
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                if (wadi[y][x] >= 128 && (tile[y][x] == T_DUNE || tile[y][x] == T_STONE)) tile[y][x] = T_SAND;  // the bed is cut through the dunes and the rock
                if (wadi[y][x] >= 70) clearTone(x, y);
            }
    }

    // ------------------------------------------------------------ 4. gate signs (home): one beside each gap, inside the wall
    if (home) {
        struct G {
            int kind, tx, ty;
        } gates[4] = {{P_BSIGN0, COX + CW + 2, COY + 26}, {P_BSIGN1, COX + 48, COY + CH + 2}, {P_BSIGN2, COX + 48, COY - 2}, {P_BSIGN3, COX - 3, COY + 26}};
        for (auto& g : gates) {
            clearDisc(g.tx, g.ty, 1.5f, 3);
            addP(g.kind, g.tx, g.ty);
        }
    }

    if (map == B_SNOW && sv2)  // the zone weights, for the renderer (snowForest / snowSlope in world.hpp)
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                const SnowZ z = snowZone(x, y);
                snowForest[y][x] = (uint8_t)(z.forest * 255.f + 0.5f);
                snowSlope[y][x] = (uint8_t)(z.slope * 255.f + 0.5f);
            }
    // ------------------------------------------------------------ 5c. snow plateaus (GEN_V2_PLATEAU)
    // Raised ground in the snowfield: a noise-shaped mesa, flat on top, with a tall rock face (two tiles of T_CLIFF) along its south edge and only a thin
    // lip on the other three sides. The way up is a ramp: a gap two tiles wide in the face. Collision stays on tiles, except the lip: the plateau's own edge
    // tiles carry a strip (edge, see World::blocked) so nothing walks off the side, and the ramp is the one place without one.
    //   shape   : warped OpenSimplex2 fBm, stretched along x, cut at a level; smoothed, small gaps closed, kept clear of trails, landmarks, props, ice
    //   face    : below every bottom edge; a column whose two face tiles are not free is cut off the plateau, until nothing is left to cut
    //   ramps   : one to three per plateau, on a straight stretch of face with free ground below; a plateau no ramp reaches is levelled
    const bool ledges = mv2 && tune.mLedges > 0.5f;  // the mountains' ledges: the same pass again, on stone and meadow, with stone ramps
    const bool mesas = dv2 && tune.dMesaAmt > 0.01f;  // the v2 desert's sandstone mesas: the same pass as the snow plateaus, on sand and in the badlands
    // (the tiles of every mesa top, and how deep inside the top each lies, for what the mesas carry)
    std::vector<uint8_t> mesaDep;
    std::vector<std::vector<int>> mesaComps;
    // shape variety: the desert's mesas and the snow plateaus come in kinds (broad tables, narrow pillars, long ridge bands)
    const float platVar = mesas ? tune.dMesaVar : plateaus ? tune.sPlatVar : ledges ? 0.5f : 0.f;  // (the snow keeps more of its broad tables: they are its massifs)
    if (plateaus || mesas || ledges) {
        const int N = MW * MH;
        auto id = [&](int x, int y) { return y * MW + x; };
        std::vector<char> P(N, 0), bad(N, 0), tmp(N, 0), pt(N, 0);
        auto Pg = [&](int x, int y) -> bool { return inMap(x, y) && P[id(x, y)]; };
        for (const Prop& p : props) {
            const int tx = (int)(p.x / TS), ty = (int)((p.y - 1.f) / TS);
            if (inMap(tx, ty)) pt[id(tx, ty)] = 1;
        }
        // what a plateau may stand on and its face be cut into: snow; for a mesa sand, dune or bare rock (a dry riverbed's bed is left alone)
        auto groundOk = [&](int x, int y) {
            const uint8_t t = tile[y][x];
            if (mesas) return (t == T_SAND || t == T_DUNE || t == T_STONE) && wadi[y][x] < 128;
            if (ledges) return t == T_STONE || t == T_GRASS || t == T_DARK || t == T_SNOW || t == T_SNOWP;  // (not the trails, the water or the rock)
            return t == T_SNOW || t == T_SNOWP;
        };
        FastNoiseLite pN(S + 7231), pW(S + 7232), pTy(S + 7233);
        std::vector<uint8_t> mty(N, 0);  // the kind of shape each tile was cut from: 0 table mesa, 1 butte, 2 cap-rock ridge
        pTy.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); pTy.SetFractalType(FastNoiseLite::FractalType_FBm); pTy.SetFractalOctaves(2); pTy.SetFrequency(0.011f);
        pN.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); pN.SetFractalType(FastNoiseLite::FractalType_FBm); pN.SetFractalOctaves(2); pN.SetFrequency(1.f);
        warper(pW, tune.sPlatWarp, 0.03f);
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) {
                float wx = (float)x, wy = (float)y;
                pW.DomainWarp(wx, wy);
                // the cut follows the zones: rocky outcrops lower it (the shapes swell and merge into massifs), forest and open tundra raise it (few, small mesas,
                // wide open ground between the ranges)
                float cut, rockW;
                if (mesas) {  // the badlands carry the mesas (their cut is lower there: broad massifs), the flats and the dune seas only a few small ones
                    const DesZ dz = desertZone(x, y);
                    rockW = dz.rock;
                    cut = tune.dMesaCut + 0.40f * (0.45f - dz.rock) + 0.10f * dz.dune - 0.10f * (tune.dMesaAmt - 1.f);
                } else if (ledges) {  // the crags carry the big ledges (a lower cut: broad massifs), the meadows only a few small ones
                    const MtZ lz = mountainZone(x, y);
                    rockW = lz.crag;
                    cut = tune.mLedgeCut + 0.35f * (0.45f - lz.crag) + 0.15f * std::max(0.f, lz.mw - 0.45f);
                } else {
                    const SnowZ pz = snowZone(x, y);
                    rockW = pz.rock;
                    cut = tune.sPlatCut + tune.sPlatZone * (0.40f - pz.rock + 0.30f * pz.forest + 0.10f * pz.tundra);
                }
                // and so does their scale: in the outcrops the field is sampled at about half the frequency (one big massif where the open ground has several small mesas)
                const float f1 = pN.GetNoise(wx * tune.sPlatFreq * 0.85f, wy * tune.sPlatFreq * 2.2f);
                const float f2 = pN.GetNoise(wx * tune.sPlatFreq * 0.85f * tune.sPlatBig + 91.f, wy * tune.sPlatFreq * 2.2f * tune.sPlatBig + 37.f);
                float val = 0.5f + 0.5f * (f1 + (f2 - f1) * rockW), cutT = cut;
                if (platVar > 0.01f) {
                    // v2 mesas come in three kinds, by region (a slow noise, leaning on the zones): broad table mesas as before; narrow buttes, small isolated pillars of rock,
                    // commoner on the open flats; and cap-rock ridges, long thin bands in the same direction side by side with a canyon floor between, commoner in the badlands
                    const float u = 0.5f + 0.5f * pTy.GetNoise(wx, wy);
                    const bool core = !mesas && rockW > 0.85f;  // the heart of a snowfield's rocky outcrop: no pillars there, and the ridge bands only part of the way, so the broad tables (the massifs) stay
                    const float bThr = core ? 0.f : (0.38f + 0.08f * (1.f - rockW)) * platVar, rThr = core ? 1.f - 0.26f * platVar : 1.f - (0.42f + 0.08f * rockW) * platVar;
                    if (u < bThr) {
                        mty[id(x, y)] = 1;
                        val = 0.5f + 0.5f * pN.GetNoise(wx * 0.07f + 53.f, wy * 0.07f + 17.f);
                        cutT = cut - 0.02f;
                    } else if (u > rThr) {
                        mty[id(x, y)] = 2;
                        val = 0.5f + 0.5f * pN.GetNoise(wx * 0.010f + 211.f, wy * 0.11f + 5.f);
                        cutT = cut - 0.08f;
                    }
                }
                P[id(x, y)] = val > cutT;
                if (!groundOk(x, y) || K(x, y) != 0 || solid[y][x] || x < 5 || y < 5 || x >= MW - 5 || y >= MH - 6 || (mesas && wadi[y][x] >= 128)) bad[id(x, y)] = 1;
            }
        auto smooth = [&]() {
            tmp = P;
            for (int y = 1; y < MH - 1; y++)
                for (int x = 1; x < MW - 1; x++) {
                    int c = 0;
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) c += P[id(x + dx, y + dy)];
                    tmp[id(x, y)] = c >= 5;
                }
            P = tmp;
        };
        smooth();
        smooth();
        for (int pass = 0; pass < 2; pass++) {  // a wide majority along x: a step in an edge is at least four tiles long, so faces run level, not as a staircase
            tmp = P;
            for (int y = 1; y < MH - 1; y++)
                for (int x = 3; x < MW - 3; x++) {
                    int c = 0;
                    for (int dx = -3; dx <= 3; dx++) c += P[id(x + dx, y)];
                    tmp[id(x, y)] = c >= 4;
                }
            P = tmp;
        }
        for (int x = 0; x < MW; x++) {  // a gap of one or two tiles between two plateaus (down a column, along a row) is closed: there is no room for a face or a path in it
            int last = -100;
            for (int y = 0; y < MH; y++)
                if (P[id(x, y)]) {
                    if (y - last - 1 > 0 && y - last - 1 < 3) for (int k = last + 1; k < y; k++) P[id(x, k)] = 1;
                    last = y;
                }
        }
        for (int y = 0; y < MH; y++) {
            int last = -100;
            for (int x = 0; x < MW; x++)
                if (P[id(x, y)]) {
                    if (x - last - 1 > 0 && x - last - 1 < 3) for (int k = last + 1; k < x; k++) P[id(k, y)] = 1;
                    last = x;
                }
        }
        {  // a closing with a 3 x 3 square first: an inside corner where two arms meet is filled in, so two parts never join through a one-tile pinch
            std::vector<char> dil(N, 0);
            for (int y = 1; y < MH - 1; y++)
                for (int x = 1; x < MW - 1; x++)
                    for (int dy = -1; dy <= 1 && !dil[id(x, y)]; dy++)
                        for (int dx = -1; dx <= 1; dx++)
                            if (P[id(x + dx, y + dy)]) { dil[id(x, y)] = 1; break; }
            for (int y = 1; y < MH - 1; y++)
                for (int x = 1; x < MW - 1; x++) {
                    bool all = true;
                    for (int dy = -1; dy <= 1 && all; dy++)
                        for (int dx = -1; dx <= 1; dx++)
                            if (!dil[id(x + dx, y + dy)]) { all = false; break; }
                    if (all) P[id(x, y)] = 1;
                }
        }
        {  // no tongue or spur narrower than four tiles: an opening with a 4 x 4 square (what no such square fits in goes, what one fits in stays whole)
            std::vector<char> keep(N, 0);
            for (int y = 0; y + 3 < MH; y++)
                for (int x = 0; x + 3 < MW; x++) {
                    bool all = true;
                    for (int dy = 0; dy < 4 && all; dy++)
                        for (int dx = 0; dx < 4 && all; dx++) all = P[id(x + dx, y + dy)] != 0;
                    if (all)
                        for (int dy = 0; dy < 4; dy++)
                            for (int dx = 0; dx < 4; dx++) keep[id(x + dx, y + dy)] = 1;
                }
            P = keep;
        }
        {  // nothing on or within two tiles of what is built, laid, frozen or growing there
            std::vector<char> bd(N, 0);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++)
                    if (bad[id(x, y)])
                        for (int dy = -2; dy <= 2; dy++)
                            for (int dx = -2; dx <= 2; dx++)
                                if (inMap(x + dx, y + dy)) bd[id(x + dx, y + dy)] = 1;
            for (int i = 0; i < N; i++)
                if (bd[i]) P[i] = 0;
        }
        auto components = [&](std::vector<std::vector<int>>& out) {
            out.clear();
            std::vector<char> seenP(N, 0);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (!P[id(x, y)] || seenP[id(x, y)]) continue;
                    std::vector<int> cells{id(x, y)};
                    seenP[id(x, y)] = 1;
                    for (size_t h = 0; h < cells.size(); h++) {
                        const int cx = cells[h] % MW, cy = cells[h] / MW;
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& o : d4) {
                            const int nx = cx + o[0], ny = cy + o[1];
                            if (!Pg(nx, ny) || seenP[id(nx, ny)]) continue;
                            seenP[id(nx, ny)] = 1;
                            cells.push_back(id(nx, ny));
                        }
                    }
                    out.push_back(cells);
                }
        };
        // a plateau tile with fewer than two plateau neighbours is a spur; a piece smaller than the minimum, or thinner than 4 x 3 tiles, is not worth a face
        auto tidy = [&]() {
            bool ch = false;
            {  // nothing thinner than two tiles either way: the lip strips (3 px each side) would leave a one-tile lane too narrow for the hunter's 8 px grid
                std::vector<char> keep(N, 0);
                for (int y = 0; y + 1 < MH; y++)
                    for (int x = 0; x + 1 < MW; x++)
                        if (P[id(x, y)] && P[id(x + 1, y)] && P[id(x, y + 1)] && P[id(x + 1, y + 1)]) keep[id(x, y)] = keep[id(x + 1, y)] = keep[id(x, y + 1)] = keep[id(x + 1, y + 1)] = 1;
                for (int i = 0; i < N; i++)
                    if (P[i] && !keep[i]) P[i] = 0, ch = true;
            }
            for (int pass = 0; pass < 3; pass++)
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++)
                        if (P[id(x, y)] && (int)Pg(x + 1, y) + (int)Pg(x - 1, y) + (int)Pg(x, y + 1) + (int)Pg(x, y - 1) < 2) P[id(x, y)] = 0, ch = true;
            std::vector<std::vector<int>> cs;
            components(cs);
            for (auto& cells : cs) {
                int x0 = MW, x1 = 0, y0 = MH, y1 = 0;
                for (int c : cells) { x0 = std::min(x0, c % MW); x1 = std::max(x1, c % MW); y0 = std::min(y0, c / MW); y1 = std::max(y1, c / MW); }
                int butte = 0;  // a piece cut from the butte field may be small: a pillar of rock a few tiles across is the point of it
                if (platVar > 0.01f)
                    for (int c : cells) butte += mty[c] == 1;
                const int minA = (mesas || platVar > 0.01f) ? (butte * 2 > (int)cells.size() ? 40 : std::max(tune.sPlatMin, mesas ? 80 : 64)) : tune.sPlatMin;
                if ((int)cells.size() < minA || x1 - x0 < 3 || y1 - y0 < 2) {
                    for (int c : cells) P[c] = 0;
                    ch = true;
                }
            }
            return ch;
        };
        // the two tiles below a bottom edge must be free snow; where they are not, that column of the plateau is cut off
        auto faceCut = [&]() {
            bool ch = false;
            for (int y = 3; y < MH - 3; y++)
                for (int x = 0; x < MW; x++) {
                    if (!P[id(x, y)] || Pg(x, y + 1)) continue;
                    bool ok = true;
                    for (int k = 1; k <= 2 && ok; k++) {
                        const int yy = y + k;
                        ok = inMap(x, yy) && !inRing(x, yy) && !P[id(x, yy)] && groundOk(x, yy) && !solid[yy][x] && K(x, yy) == 0 && !pt[id(x, yy)];
                    }
                    if (ok && inMap(x, y + 3) && P[id(x, y + 3)]) ok = false;  // another plateau does not start right at the foot of a face: a tile of plain ground between them
                    if (!ok) P[id(x, y)] = 0, ch = true;
                }
            return ch;
        };
        auto stabilise = [&]() {
            for (int it = 0; it < 16; it++) {
                bool ch = tidy();
                ch = faceCut() || ch;
                if (!ch) break;
            }
        };
        // a stretch of bottom edge shorter than three tiles would be a one- or two-tile stub of face: cut it off (a few rounds, so a diagonal flank is
        // trimmed back to a vertical side rather than eaten away)
        auto runCut = [&]() {
            bool ch = false;
            for (int y = 0; y < MH - 1; y++)
                for (int x = 0; x < MW;) {
                    if (!(P[id(x, y)] && !Pg(x, y + 1))) { x++; continue; }
                    const int x0 = x;
                    while (x < MW && P[id(x, y)] && !Pg(x, y + 1)) x++;
                    if (x - x0 < 3) {
                        for (int k = x0; k < x; k++) P[id(k, y)] = 0;
                        ch = true;
                    }
                }
            return ch;
        };
        for (int rp = 0; rp < 5; rp++) {
            stabilise();
            if (!runCut()) break;
        }
        stabilise();
        // Laying is done in up to four attempts. After each one the plateaus are walked with the game's own collision test (8 px cells, a 4 px body) from the foot of
        // every ramp; a piece of top that cannot be reached that way (a one-tile pinch between two arms, say, where the lip strips and a rock face leave no room) is
        // taken off the shape and the laying starts again from the snapshot below. The tile-level reach check inside an attempt cannot see pinches like that.
        const float slotK = mesas ? tune.dSlot : plateaus ? tune.sGorge : 0.f;
        if (slotK > 0.01f) {
            // slot canyons (on the snow: frozen gorges with an ice floor): a narrow corridor (two or three tiles wide, straight, north to south) cut clean through a broad mesa or a ridge, so it falls into two
            // pieces with a canyon between them. It never leaves a half under 90 tiles or nine columns wide, or a corridor under six tiles long, the odds follow tune.dSlot, and every
            // choice is the tile hash (no random numbers). The two walls are the lips of the halves; the floor is ground, so the hunter can walk through.
            std::vector<std::vector<int>> cs;
            components(cs);
            for (const auto& cells : cs) {
                int x0 = MW, x1 = 0, y0 = MH, y1 = 0;
                for (int c : cells) { x0 = std::min(x0, c % MW); x1 = std::max(x1, c % MW); y0 = std::min(y0, c / MW); y1 = std::max(y1, c / MW); }
                const int area = (int)cells.size();
                if (area < 240 || x1 - x0 < 23 || y1 - y0 < 6) continue;  // (wide enough that both halves stay broad: a slot through a narrow mesa leaves two fence posts)
                if ((float)(hash2(x0, y0, S + 8399u) & 255u) / 255.f > 0.80f * slotK) continue;
                std::vector<int> colN(MW, 0);
                for (int c : cells) colN[c % MW]++;
                const int nslot = area >= 520 && x1 - x0 >= 30 ? 2 : 1;
                std::vector<int> taken;
                for (int tries = 0; tries < 24 && (int)taken.size() < nslot; tries++) {
                    const uint32_t h = hash2(x0 + tries, y0, S + 8401u + (uint32_t)taken.size() * 17u);
                    const int w = 2 + (int)((h >> 4) & 1u);
                    const int xs = x0 + 9 + (int)(h % (uint32_t)std::max(1, x1 - x0 - 18 - w));
                    bool ok = xs + w < MW;
                    for (int t : taken) ok = ok && abs(t - xs) >= 10;
                    for (int dx = 0; dx < w && ok; dx++) ok = colN[xs + dx] >= 6;
                    int left = 0, right = 0;
                    for (int c : cells) { left += c % MW < xs; right += c % MW >= xs + w; }
                    if (!ok || left < 90 || right < 90) continue;
                    for (int c : cells)
                        if (c % MW >= xs && c % MW < xs + w) P[c] = 0;
                    taken.push_back(xs);
                }
            }
            for (int rp = 0; rp < 5; rp++) {
                stabilise();
                if (!runCut()) break;
            }
            stabilise();
        }
        const std::vector<uint8_t> tileSnap(&tile[0][0], &tile[0][0] + (size_t)MW * MH), keepSnap = keep;
        for (int attempt = 0; attempt < 4; attempt++) {
            if (attempt > 0) {  // back to the ground as it was before the first laying, with the shape as it now stands
                memcpy(&tile[0][0], tileSnap.data(), tileSnap.size());
                keep = keepSnap;
                memset(plat, 0, sizeof(plat));
                memset(edge, 0, sizeof(edge));
                for (int rp = 0; rp < 5; rp++) {
                    stabilise();
                    if (!runCut()) break;
                }
                stabilise();
            }
            // lay it: the plateau's tiles, then the face under every bottom edge
            std::vector<uint8_t> orig(N, 0), openedK(N, 0), origTop(N, 255);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++)
                    if (P[id(x, y)]) {
                        plat[y][x] = 1;
                        if (mesas && tile[y][x] != T_SAND) origTop[id(x, y)] = tile[y][x], tile[y][x] = T_SAND;  // a mesa's top is flat bare sandstone (drawn as such)
                        if (K(x, y) == 0) K(x, y) = 2, openedK[id(x, y)] = 1;  // the top of a plateau stays open: no trees or rocks to split it (the hunter walks it end to end)
                    }
            for (int y = 0; y < MH - 3; y++)
                for (int x = 0; x < MW; x++)
                    if (P[id(x, y)] && !Pg(x, y + 1))
                        for (int k = 1; k <= 2; k++) {
                            orig[id(x, y + k)] = tile[y + k][x];
                            tile[y + k][x] = T_CLIFF;
                            K(x, y + k) = 3;
                        }
            auto levelOff = [&](const std::vector<int>& cells) {  // take a plateau away again
                for (int c : cells) {
                    const int x = c % MW, y = c / MW;
                    if (!Pg(x, y + 1) || plat[y + 1][x] == 2)  // the face (or the ramp) below a bottom edge goes back to the snow it was
                        for (int k = 1; k <= 2; k++)
                            if (orig[id(x, y + k)]) {
                                tile[y + k][x] = orig[id(x, y + k)];
                                plat[y + k][x] = 0;
                                K(x, y + k) = 0;
                            }
                }
                for (int c : cells) {
                    P[c] = 0;
                    plat[c / MW][c % MW] = 0;
                    if (origTop[c] != 255) tile[c / MW][c % MW] = origTop[c];
                    if (openedK[c]) K(c % MW, c / MW) = 0;
                }
            };
            auto walkable = [&](int x, int y) { return inMap(x, y) && !inRing(x, y) && !solid[y][x] && !tileSolid(tile[y][x]); };
            // the ramps
            std::vector<std::vector<int>> cs;
            components(cs);
            for (auto& cells : cs) {
                struct Cand { int x, y; uint32_t h; };
                std::vector<Cand> cand;
                for (int c : cells) {
                    const int x = c % MW, y = c / MW;
                    bool run = true;
                    for (int k = -1; k <= 2; k++) run = run && Pg(x + k, y) && !Pg(x + k, y + 1);  // four columns of straight face: two ramp tiles, a wall on each side
                    if (run && walkable(x, y + 3) && walkable(x + 1, y + 3) && walkable(x, y + 4) && walkable(x + 1, y + 4)) cand.push_back({x, y, hash2(x, y, S + 7240u)});
                }
                std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.h < b.h; });
                const int want = 1 + (cells.size() > 160) + (cells.size() > 400) + (cells.size() > 800);
                std::vector<Cand> got;
                for (const Cand& c : cand) {
                    bool far = true;
                    for (const Cand& g : got) far = far && abs(g.x - c.x) + abs(g.y - c.y) >= 10;
                    if (!far) continue;
                    got.push_back(c);
                    if ((int)got.size() >= want) break;
                }
                if (got.empty()) { levelOff(cells); continue; }
                for (const Cand& c : got) {
                    for (int k = 1; k <= 2; k++)
                        for (int dx = 0; dx < 2; dx++) {
                            tile[c.y + k][c.x + dx] = mesas ? (uint8_t)T_SAND : ledges ? (uint8_t)T_STONE : (uint8_t)T_SNOWP;
                            plat[c.y + k][c.x + dx] = 2;
                            K(c.x + dx, c.y + k) = 2;
                        }
                    for (int k = 3; k <= 5; k++)  // and no trees or rocks on the way down from it
                        for (int dx = -1; dx <= 2; dx++)
                            if (inMap(c.x + dx, c.y + k) && K(c.x + dx, c.y + k) == 0) K(c.x + dx, c.y + k) = 2;
                }
            }
            // every plateau must be reachable from the hub the way the hunter walks (a step between a plateau and plain ground is only possible on a ramp)
            {
                std::vector<char> reach(N, 0);
                std::vector<int> q;
                const int sx = MD.hubTx, sy = MD.hubTy;
                if (walkable(sx, sy)) { q.push_back(id(sx, sy)); reach[id(sx, sy)] = 1; }
                for (size_t h = 0; h < q.size(); h++) {
                    const int cx = q[h] % MW, cy = q[h] / MW;
                    const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (auto& o : d4) {
                        const int nx = cx + o[0], ny = cy + o[1];
                        if (!walkable(nx, ny) || reach[id(nx, ny)]) continue;
                        const int a = plat[cy][cx], b = plat[ny][nx];
                        if ((a == 1) != (b == 1) && a != 2 && b != 2) continue;
                        reach[id(nx, ny)] = 1;
                        q.push_back(id(nx, ny));
                    }
                }
                components(cs);
                for (auto& cells : cs) {
                    bool any = false;
                    for (int c : cells) any = any || reach[c];
                    if (!any) levelOff(cells);
                }
            }
            // the lip strips: every side of a plateau tile that looks onto plain ground (not onto a face, a ramp or more plateau)
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (plat[y][x] != 1) continue;
                    const int d4[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};  // N E S W = bits 0..3
                    for (int k = 0; k < 4; k++) {
                        const int nx = x + d4[k][0], ny = y + d4[k][1];
                        if (!inMap(nx, ny) || (plat[ny][nx] == 0 && tile[ny][nx] != T_CLIFF)) edge[y][x] |= (uint8_t)(1 << k);
                    }
                }
            {  // can the hunter walk every piece of top? flood from the ramps on 8 px cells (the test the self-tests and --worldcheck use)
                const int CELLW = 8, gw = MW * TS / CELLW, gh = MH * TS / CELLW;
                std::vector<char> sn((size_t)gw * gh, 0);
                std::vector<int> qq;
                auto pas = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < gw && cy < gh && !blocked(cx * CELLW + CELLW / 2.f, cy * CELLW + CELLW / 2.f, 4.f); };
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++)
                        if (plat[y][x] == 2)
                            for (int a2 = 0; a2 < 2; a2++)
                                for (int b2 = 0; b2 < 2; b2++) {
                                    const int cx = x * 2 + a2, cy = y * 2 + b2;
                                    if (pas(cx, cy) && !sn[(size_t)cy * gw + cx]) sn[(size_t)cy * gw + cx] = 1, qq.push_back(cy * gw + cx);
                                }
                for (size_t h = 0; h < qq.size(); h++) {
                    const int cx = qq[h] % gw, cy = qq[h] / gw;
                    const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (auto& o : d4) {
                        const int nx = cx + o[0], ny = cy + o[1];
                        if (pas(nx, ny) && !sn[(size_t)ny * gw + nx]) sn[(size_t)ny * gw + nx] = 1, qq.push_back(ny * gw + nx);
                    }
                }
                bool cut = false;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        if (plat[y][x] != 1) continue;
                        bool open = false, got = false;
                        for (int a2 = 0; a2 < 2; a2++)
                            for (int b2 = 0; b2 < 2; b2++) {
                                const int cx = x * 2 + a2, cy = y * 2 + b2;
                                if (!pas(cx, cy)) continue;
                                open = true;
                                got = got || sn[(size_t)cy * gw + cx];
                            }
                        if (open && !got) P[id(x, y)] = 0, cut = true;
                    }
                if (ledges) {
                    // the mountains' ledges: a ramp the hunter cannot walk to from the hub is no way up (the faces of a ledge can wall off the ground at its foot): the 8 px
                    // flood runs from the hub too, and a plateau none of whose ramps it reaches is taken away again, with its lip strips
                    for (int round = 0; round < 4; round++) {
                        std::vector<char> hs((size_t)gw * gh, 0);
                        std::vector<int> hq;
                        const int hcx = MD.hubTx * 2, hcy = MD.hubTy * 2;
                        if (!pas(hcx, hcy)) break;
                        hs[(size_t)hcy * gw + hcx] = 1, hq.push_back(hcy * gw + hcx);
                        for (size_t h = 0; h < hq.size(); h++) {
                            const int cx = hq[h] % gw, cy = hq[h] / gw;
                            const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                            for (auto& o : d4) {
                                const int nx = cx + o[0], ny = cy + o[1];
                                if (pas(nx, ny) && !hs[(size_t)ny * gw + nx]) hs[(size_t)ny * gw + nx] = 1, hq.push_back(ny * gw + nx);
                            }
                        }
                        components(cs);
                        bool any = false;
                        for (auto& cells : cs) {
                            bool ok = false;
                            for (int c : cells) {
                                const int x = c % MW, y = c / MW;
                                if (plat[y + 1][x] != 2) continue;  // (the ramp below this bottom edge: its tiles and the two below)
                                for (int ty2 = y + 1; ty2 <= y + 4 && !ok; ty2++)
                                    for (int a2 = 0; a2 < 2 && !ok; a2++)
                                        for (int b2 = 0; b2 < 2; b2++) ok = ok || (pas(x * 2 + a2, ty2 * 2 + b2) && hs[(size_t)(ty2 * 2 + b2) * gw + x * 2 + a2]);
                            }
                            if (ok) continue;
                            for (int c : cells) edge[c / MW][c % MW] = 0;
                            levelOff(cells);
                            any = true;
                        }
                        if (!any) break;
                    }
                }
                if (!cut || attempt == 3) break;
            }
        }
        if (mesas) {  // the tops, how deep each tile lies inside its top, and the dune light dropped from what is now rock
            components(mesaComps);
            mesaDep.assign(N, 0);
            for (const auto& cells : mesaComps)
                for (int c : cells) {
                    const int x = c % MW, y = c / MW;
                    int d = 7;
                    for (int rr = 1; rr <= 6 && d == 7; rr++)
                        for (int dy = -rr; dy <= rr && d == 7; dy++)
                            for (int dx = -rr; dx <= rr; dx++)
                                if (!inMap(x + dx, y + dy) || plat[y + dy][x + dx] != 1) { d = rr; break; }
                    mesaDep[c] = (uint8_t)d;
                }
            for (int y = 1; y < MH - 1; y++)
                for (int x = 1; x < MW - 1; x++)
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++)
                            if (plat[y + dy][x + dx] != 0 || tile[y + dy][x + dx] == T_CLIFF) clearTone(x, y);
            // the floor of a canyon (a slot cut through a mesa, or a narrow gap between two): a dry bed of cracked mud runs down it, as the runoff off the tops does,
            // and nothing grows or stands in it
            if (tune.dSlot > 0.01f && tune.dWashN > 0.01f) {  // (with the riverbeds off, no bed in the canyons either)
                std::vector<int> fl;
                for (int y = 3; y < MH - 3; y++)
                    for (int x = 3; x < MW - 3; x++)
                        if (slotFloor(x, y) && K(x, y) != 3) fl.push_back(id(x, y));
                for (int c : fl) {
                    // a rock or stand that a slot cut has caught: it goes (the floor must stay open for the hunter, and the repair pass keeps everything reachable)
                    if (solid[c / MW][c % MW]) {
                        const int fx = c % MW, fy = c / MW;
                        props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) { const int px = (int)(p.x / TS), py = (int)(p.y / TS); return std::abs(px - fx) <= 1 && std::abs(py - fy) <= 1 && K(px, py) != 3; }), props.end());
                        solid[fy][fx] = false;
                    }
                }
                for (int c : fl) {
                    const int x = c % MW, y = c / MW;
                    wadi[y][x] = 255;
                    tile[y][x] = T_SAND;
                    K(x, y) = 2;
                    clearTone(x, y);
                }
            }
        }
        if (!mesas && plateaus && tune.sGorge > 0.01f) {  // a frozen gorge: the floor between two walls (a slot cut through a plateau, or a narrow gap between two) is a sheet of ice, clear of everything that grows
            std::vector<int> fl;
            for (int y = 3; y < MH - 3; y++)
                for (int x = 3; x < MW - 3; x++)
                    if (slotFloor(x, y) && K(x, y) != 3 && (tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP)) fl.push_back(id(x, y));
            for (int c : fl) {
                const int fx = c % MW, fy = c / MW;
                if (solid[fy][fx]) {
                    props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) { const int px = (int)(p.x / TS), py = (int)(p.y / TS); return std::abs(px - fx) <= 1 && std::abs(py - fy) <= 1 && K(px, py) != 3; }), props.end());
                    solid[fy][fx] = false;
                }
            }
            for (int c : fl) {
                tile[c / MW][c % MW] = T_ICE;
                K(c % MW, c / MW) = 2;
            }
        }
        for (size_t i = 0; i < decor.size();) {  // nothing lies on a face or a ramp
            const int tx = (int)(decor[i].x / TS), ty = (int)(decor[i].y / TS);
            if (inMap(tx, ty) && (tile[ty][tx] == T_CLIFF || plat[ty][tx] == 2)) decor.erase(decor.begin() + i);
            else i++;
        }
    }

    // ------------------------------------------------------------ 5. scatter trees, rocks, plants (biome maps)
    auto tileProp = [&](int kind, int tx, int ty) {
        props.push_back({kind, tx * TS + 8.f + r.range(-2, 2), ty * TS + 15.f, r.f() * 6.28f});
        solid[ty][tx] = true;
    };
    auto rockProp = [&](int kind, int tx, int ty) {
        props.push_back({kind, tx * TS + 8.f, ty * TS + 14.f, 0});
        solid[ty][tx] = true;
    };
    for (int ty = 2; ty < MH - 2; ty++)
            for (int tx = 2; tx < MW - 2; tx++) {
                if (K(tx, ty) != 0 || solid[ty][tx] || (home && inCore(tx, ty))) continue;
                // every home-forest tile draws from a random stream of its own (seeded from the tile's position), so what is placed on a tile
                // never depends on what happened on the tiles before it: adding or removing a layer (a stream, a glade) leaves every tree it
                // does not touch exactly where it was
                if (home) r = Rng(hash2(tx, ty, S + 4001u) * 2654435761u + 977u);
                uint8_t t = tile[ty][tx];
                if (tileSolid(t)) continue;
                const float fx = tx * TS, fy = ty * TS;
                auto dx = [&]() { return fx + r.range(2, 14); };
                auto dy = [&]() { return fy + r.range(6, 15); };
                if (home && t == T_SHALLOW) {  // a brook: lilies and reeds, nothing solid
                    if (r.chance(0.04f)) addDecor(D_LILY, dx(), dy());
                    continue;
                }
                if (home) {  // the home forest outside the original area: same recipe as inside it
                    float ff = dens((float)tx, (float)ty);  // the same field the original area used, so the forest density flows on
                    float pTree = 0.014f + 0.36f * cl((ff - 0.5f) / 0.2f, 0, 1);
                    int gi = -1;
                    const float gq = gladeQ(tx, ty, &gi);
                    if (gq < 1.f) {  // inside a clearing: no trees or rocks, flowers in drifting clusters (the flower glades are carpeted)
                        const bool flowery = glades[gi].kind == GL_FLOWERS;
                        const bool patch = (v2 ? fn01(fnPatch, (float)tx, (float)ty) : fbm(tx * 0.45f, ty * 0.45f, S + 61)) > (flowery ? 0.42f : 0.56f);
                        if (r.chance(patch ? (flowery ? 0.70f : 0.50f) : 0.07f)) addDecor(r.irange(D_FLOWER0, D_FLOWER2), dx(), dy());
                        else if (r.chance(0.09f)) addDecor(D_TUFT, dx(), dy());
                        continue;
                    }
                    const float fq = fieldQ(tx, ty);
                    if (fq < 1.f) {  // inside a flower field: no trees or rocks, flowers thickest in the middle, in drifts of one colour
                        const float depth = 1.f - fq;  // 0 at the edge .. 1 in the middle
                        if (r.chance(std::min(0.95f, 0.35f + 0.9f * depth))) {
                            // patches a few tiles across: several colours in one view (v2: Voronoi stands, one colour each, with ragged borders)
                            const float cn = v2 ? 0.5f + 0.5f * fnFlowerCol.GetNoise(tx + fnEdge.GetNoise(tx + 53.f, (float)ty) * 2.f, ty + fnEdge.GetNoise((float)tx, ty - 71.f) * 2.f)
                                                : fbm(tx * 0.17f, ty * 0.17f, S + 93);
                            const float c1 = v2 ? 0.25f : 0.41f, c2 = v2 ? 0.50f : 0.50f, c3 = v2 ? 0.75f : 0.59f;
                            static const int FK[4] = {D_FLOWER0, D_FLOWER1, D_VIOLET, D_POPPY};  // orange, cream, violet, red
                            int fk = cn < c1 ? D_POPPY : cn < c2 ? D_FLOWER0 : cn < c3 ? D_FLOWER1 : D_VIOLET;
                            if (r.chance(0.12f)) fk = FK[r.irange(0, 3)];  // a little mixing
                            addDecor(fk, dx(), dy());
                            if (depth > 0.25f && r.chance(0.75f)) addDecor(fk, dx(), dy());  // thicker towards the middle: two and three to a tile
                            if (depth > 0.55f && r.chance(0.55f)) addDecor(fk, dx(), dy());
                        } else if (r.chance(0.12f)) addDecor(D_TUFT, dx(), dy());
                        continue;
                    }
                    if (fq < 1.4f) pTree *= 0.3f;  // the rim of a field: only a few trees
                    if (gq < 1.5f) pTree *= 0.35f;  // the rim of a clearing: the forest thins out
                    // groves: a clumping field makes the trees gather in stands with open ground between them (it averages out, so the
                    // forest keeps its overall density); a second field makes a stand mostly pines or mostly oaks
                    const float groveK = cl(((v2 ? fn01(fnGrove, (float)tx, (float)ty) : fbm(tx * 0.13f, ty * 0.13f, S + 81)) - 0.42f) / 0.2f, 0.f, 1.f);
                    pTree = std::min(0.5f, pTree * (0.3f + 1.7f * groveK));
                    const float standPine = v2 ? 0.12f * fnStandPine.GetNoise((float)tx, (float)ty) : (fbm(tx * 0.10f, ty * 0.10f, S + 83) - 0.5f) * 0.6f;  // v2: Voronoi stands
                    // in open country (not thicket) a tree keeps its distance from the next one: lone trees, not a dotted carpet
                    bool crowded = false;
                    if (ff < 0.55f)
                        for (int yy = ty - 2; yy <= ty + 2 && !crowded; yy++)
                            for (int xx = tx - 2; xx <= tx + 2; xx++)
                                if (inMap(xx, yy) && solid[yy][xx]) { crowded = true; break; }
                    if (crowded) pTree = 0.f;
                    const bool thicket = ff >= 0.55f || t == T_ROOTS || t == T_MOSS || t == T_NEEDLES;
                    if (r.chance(pTree)) {  // pines like needles, roots and dark thickets; oaks like leaf litter, moss and meadows
                        const float pPine = cl((t == T_NEEDLES ? 0.88f : t == T_ROOTS ? 0.62f : t == T_DARK ? 0.55f : t == T_MOSS ? 0.30f : t == T_LEAF ? 0.04f : 0.12f) + standPine, 0.02f, 0.97f);
                        const bool oakOnly = t == T_DARK || t == T_NEEDLES || t == T_ROOTS;  // (their oaks are always the dark-leaved look)
                        tileProp(r.chance(pPine) ? P_PINE : (oakOnly || r.chance(0.5f) ? P_OAK0 : P_OAK1), tx, ty);
                    }
                    else if (r.chance(t == T_ROOTS ? 0.030f : t == T_MOSS ? 0.008f : thicket ? 0.004f : 0.0012f)) tileProp(r.chance(0.5f) ? P_DEADTREE0 : P_DEADTREE1, tx, ty);  // dead trees stand in the gloomy ground
                    else if (thicket && r.chance(0.0035f)) {  // a fallen log
                        props.push_back({P_LOG, tx * TS + 8.f, ty * TS + 14.f, 0});
                        solid[ty][tx] = true;
                    }
                    else if (r.chance(thicket ? 0.0075f : 0.0020f)) addDecor(D_STUMP, tx * TS + 8.f, ty * TS + 14.f);  // an old stump
                    else if (r.chance(0.007f)) rockProp(r.chance(0.6f) ? P_ROCK0 : P_ROCK1, tx, ty);
                    else if (r.chance(0.011f)) addDecor(6 + r.irange(0, 1), tx * TS + 8.f, ty * TS + 15.f);
                    else if (r.chance(0.085f)) {
                        const float roll = r.f();
                        int dk = -1;  // -1: nothing here (the forest floors keep clean: only an odd mushroom or stone)
                        if (t == T_LEAF || t == T_NEEDLES) dk = roll < 0.10f ? D_MUSHROOM : roll < 0.16f ? D_PEBBLES : -1;
                        else if (t == T_ROOTS) dk = roll < 0.22f ? D_MUSHROOM : roll < 0.40f ? D_PEBBLES : -1;
                        else if (t == T_MOSS) dk = roll < 0.30f ? D_MUSHROOM : roll < 0.85f ? D_TUFT : D_PEBBLES;
                        else dk = roll < 0.3f ? r.irange(0, 2) : roll < 0.82f ? 3 : roll < 0.9f ? (t == T_DARK ? 4 : 3) : 5;
                        if (dk >= 0) addDecor(dk, dx(), dy());
                    }
                    continue;
                }
                switch (map) {
                    case B_DESERT: {
                        // v2: what grows and lies where follows the zones. Dune seas are nearly bare (a few tufts that hold the sand); cacti and dry bush
                        // gather on the hardpan flats and along the dry washes; the badlands are strewn with rock and scree. The same draws are made in the
                        // same order either way, so only the odds change.
                        DesZ dz{0.f, 0.f, 0.f, 0.f};
                        DesStand st{4, 0.f};
                        if (dv2) dz = desertZone(tx, ty), st = desertStand(tx, ty, dz);
                        float pc = t == T_SAND ? 0.011f : (t == T_DUNE ? 0.004f : 0.f);
                        if (dv2) pc = t == T_STONE ? 0.f : cl((0.002f + 0.012f * dz.flat + 0.004f * dz.rock + 0.028f * dz.wash) * (t == T_DUNE ? 0.35f : 1.f) * standFac(st, 0), 0.f, 0.12f);
                        const bool bed = dv2 && wadi[ty][tx] >= 128;  // the floor of a dry riverbed: its banks grow the plants, the bed itself stays clear
                        if (bed) pc *= 0.1f;
                        if (r.chance(pc)) {
                            tileProp(r.chance(0.55f) ? P_CACTUS0 : P_CACTUS1, tx, ty);
                            break;
                        }
                        float pr = t == T_STONE ? 0.035f : 0.008f;
                        if (dv2 && t != T_STONE) pr = (0.0025f + 0.018f * dz.rock) * standFac(st, 2);
                        if (bed) pr = 0.f;
                        if (r.chance(pr)) {
                            const float rr = r.f();  // tiny (hand-mined), small, and now the odd large desert rock
                            rockProp(rr < 0.45f ? P_SANDROCK0 : rr < 0.85f ? P_SANDROCK1 : P_SANDBOULDER, tx, ty);
                            break;
                        }
                        if (r.chance(dv2 ? (0.003f + 0.010f * dz.rock) * standFac(st, 2) : 0.006f)) {  // decor rocks: scenery only, cannot be mined
                            addDecor(D_DROCK0 + r.irange(0, 3), dx(), dy());
                            break;
                        }
                        if (r.chance(dv2 ? cl(0.010f + 0.040f * dz.flat + 0.10f * dz.wash, 0.f, 0.2f) * (1.f - 0.8f * dz.dune) * standFac(st, 1) : 0.035f)) addDecor(D_DRYBUSH, dx(), dy());
                        else if (r.chance(dv2 ? cl((0.016f + 0.026f * dz.dune) * standFac(st, 3), 0.f, 0.2f) : 0.05f)) addDecor(D_SANDTUFT, dx(), dy());  // (about half what it was: dozens of the same plant on one screen hid the shape of the dunes)
                        else if (r.chance(0.0035f)) addDecor(D_SKULL, dx(), dy());
                        else if (r.chance(dv2 ? (0.006f + 0.014f * dz.rock + 0.008f * dz.flat) * (0.5f + 0.5f * standFac(st, 2)) : 0.012f)) addDecor(D_PEBBLES, dx(), dy());
                        break;
                    }
                    case B_SWAMP: {
                        // v2: dead-wood stands in the hummock forest, reed beds round the lagoons and in the mire, fungus patches under the dead trees, bubbling mud in
                        // the open mire. The same draws are made in the same order either way, so only the odds change.
                        SwZ sz{0.f, 0.f, 1.f};
                        SwStand sst{4, 0.f};
                        if (wv2) sz = swampZone(tx, ty), sst = swampStand(tx, ty, sz);
                        bool nearWater = tile[ty][tx - 1] == T_MURK || tile[ty][tx + 1] == T_MURK || tile[ty - 1][tx] == T_MURK || tile[ty + 1][tx] == T_MURK ||
                                         tile[ty][tx - 1] == T_BOG || tile[ty][tx + 1] == T_BOG || tile[ty - 1][tx] == T_BOG || tile[ty + 1][tx] == T_BOG;
                        // bald cypresses (wCypress): they take over many of the dead trees, and a few more stand in the forest zone and the shallows. Every choice here is
                        // a hash of the tile, never the tile's random stream, so the stream (and with it everything else on the tile) is the same with or without them.
                        const float wc = wv2 && mapId == B_SWAMP ? tune.wCypress : 0.f;
                        auto hf01 = [&](unsigned salt) { return (float)(hash2(tx, ty, salt) & 0xffffu) / 65535.f; };
                        auto cypressHere = [&](float chance) {  // turn the prop just placed into a cypress (a tall one more often than a young one)
                            if (wc > 0.001f && hf01(0xC1A1u) < chance * wc) props.back().kind = hf01(0xC1A2u) < 0.6f ? P_CYPRESS0 : P_CYPRESS1;
                        };
                        if (wc > 0.001f && !solid[ty][tx] && hf01(0xC1A3u) < wc * (t == T_MURK ? 0.008f + 0.010f * sz.forest : t == T_DARK ? 0.028f * sz.forest : 0.f) &&
                            tile[ty][tx - 1] != T_DIRT && tile[ty][tx + 1] != T_DIRT && tile[ty - 1][tx] != T_DIRT && tile[ty + 1][tx] != T_DIRT) {
                            const unsigned h = hash2(tx, ty, 0xC1A4u);
                            props.push_back({hf01(0xC1A2u) < 0.6f ? P_CYPRESS0 : P_CYPRESS1, tx * TS + 8.f + (float)(h % 5u) - 2.f, ty * TS + 15.f, (float)((h >> 8) & 255u) / 255.f * 6.28f});
                            solid[ty][tx] = true;
                            break;  // (this tile is taken: the rest of the tile's draws are skipped, which only matters where a cypress stands)
                        }
                        if (t == T_MURK) {
                            if (r.chance(wv2 ? 0.006f + 0.02f * sz.forest : 0.012f)) { tileProp(P_DEADTREE1, tx, ty); cypressHere(0.85f); }
                            else if (r.chance(wv2 ? cl((0.04f + 0.10f * sz.lagoon + 0.06f * sz.mire) * swFac(sst, 1), 0.f, 0.45f) : 0.16f)) addDecor(r.chance(0.35f) ? D_REEDS1 : D_REEDS0, fx + r.range(3, 13), fy + r.range(8, 15));
                            else if (r.chance(wv2 ? 0.02f + 0.07f * sz.lagoon + 0.03f * sz.mire : 0.07f)) addDecor(D_LILY, dx(), dy());
                            break;
                        }
                        if (r.chance(wv2 ? cl((0.012f + 0.075f * sz.forest + 0.008f * sz.mire + (t == T_DARK ? 0.015f : 0.f)) * swFac(sst, 0), 0.f, 0.3f) : (t == T_DARK ? 0.07f : 0.04f))) {
                            tileProp(r.chance(0.5f) ? P_DEADTREE0 : P_DEADTREE1, tx, ty);
                            cypressHere(cl(0.10f + 0.42f * sz.forest + (nearWater ? 0.25f : 0.f), 0.f, 0.95f));
                            break;
                        }
                        if (r.chance(0.004f)) {
                            props.push_back({P_LOG, fx + 8.f, fy + 14.f, 0});
                            solid[ty][tx] = true;
                            break;
                        }
                        if (t == T_DARK && r.chance(wv2 ? 0.02f + 0.07f * sz.forest : 0.06f)) addDecor(D_BUSH0 + r.irange(0, 1), fx + 8.f, fy + 15.f);
                        else if (nearWater && r.chance(wv2 ? cl(0.22f * swFac(sst, 1), 0.f, 0.5f) : 0.22f)) addDecor(r.chance(0.3f) ? D_REEDS1 : D_REEDS0, fx + r.range(3, 13), fy + r.range(8, 15));
                        else if (r.chance(wv2 ? cl((0.008f + 0.03f * sz.mire) * swFac(sst, 1), 0.f, 0.3f) : 0.035f)) addDecor(D_REEDS0, fx + r.range(3, 13), fy + r.range(8, 15));
                        else if (t == T_MUD && r.chance(wv2 ? cl((0.008f + 0.045f * sz.mire) * swFac(sst, 3), 0.f, 0.3f) : 0.025f)) addDecor(D_BUBBLES, dx(), dy());
                        else if (t == T_DARK && r.chance(wv2 ? cl((0.012f + 0.06f * sz.forest) * swFac(sst, 2), 0.f, 0.4f) : 0.035f)) addDecor(D_MUSHROOM, dx(), dy());
                        else if (t == T_DARK && r.chance(0.09f)) addDecor(D_TUFT, dx(), dy());
                        break;
                    }
                    case B_SNOW: {
                        if (t == T_ICE) break;
                        float ff = fbm(tx * 0.07f, ty * 0.07f, S + 303);
                        if (sv2) {
                            float qx = (float)tx, qy = (float)ty;
                            sZWarp.DomainWarp(qx, qy);
                            ff = fn01(sTree, qx, qy);
                        }
                        const SnowZ z = snowZone(tx, ty);
                        // dense forest: thick stands; open ground: a few lone trees; rocky outcrops: almost none
                        float pTree = (0.012f + 0.30f * cl((ff - 0.5f) / 0.2f, 0, 1)) * cl(1.f + (-0.8f + 1.3f * z.forest - 0.45f * z.rock), 0.1f, 3.f) + 0.12f * z.forest;
                        pTree = cl(pTree, 0.f, 0.40f);
                        if (sv2) pTree *= 1.f - 0.45f * coldAt(tx, ty);  // thinner in the cold: the trees give out towards the far corners
                        if (r.chance(pTree)) {
                            tileProp(r.chance(0.82f) ? P_SNOWPINE : P_BARETREE, tx, ty);
                            break;
                        }
                        if (r.chance(0.007f + (0.045f * z.rock - 0.004f * z.forest))) {
                            // the rocky outcrops grow bigger rocks: which size is decided by a hash of the tile (not the shared random stream), so every
                            // other thing in the snowfield stays where it was for an existing seed. Small and large rocks come with a few pebble piles.
                            const float u = (hash2(tx, ty, S + 6101u) & 0xFFFF) / 65535.f;
                            const float pLarge = 0.32f * z.rock * z.rock, pSmall = 0.55f * z.rock;
                            const int kind = u < pLarge ? P_BOULDER : u < pLarge + pSmall ? P_ROCK1 : P_SNOWROCK;
                            rockProp(kind, tx, ty);
                            if (kind != P_SNOWROCK) {
                                const int piles = kind == P_BOULDER ? 3 : 2;
                                for (int k = 0; k < piles; k++) {
                                    const uint32_t h2 = hash2(tx, ty, S + 6110u + (uint32_t)k);
                                    const float a = (h2 & 0xFFFF) / 65535.f * 6.28f, d = 14.f + ((h2 >> 16) & 0xFF) / 255.f * 14.f;
                                    const int px = tx + (int)floorf((tx * (float)TS + 8.f + cosf(a) * d) / TS) - tx, py = ty + (int)floorf((ty * (float)TS + 12.f + sinf(a) * d * 0.6f) / TS) - ty;
                                    if (inMap(px, py) && !solid[py][px] && tile[py][px] != T_ICE && tile[py][px] != T_CLIFF)
                                        decor.push_back({D_PEBBLES, tx * (float)TS + 8.f + cosf(a) * d, ty * (float)TS + 12.f + sinf(a) * d * 0.6f, 0.f});
                                }
                            }
                            break;
                        }
                        if (r.chance(0.0025f + 0.004f * z.rock)) {
                            tileProp(P_CRYSTAL, tx, ty);
                            break;
                        }
                        if (r.chance(0.06f + (0.09f * z.slope - 0.03f * z.forest))) addDecor(D_DRIFT, dx(), dy());
                        else if (r.chance(0.05f + 0.06f * z.tundra)) addDecor(D_FROSTTUFT, dx(), dy());
                        else if (r.chance(0.008f)) addDecor(D_PEBBLES, dx(), dy());
                        // snow bushes: decided by their own per-tile hash and pushed directly, so they take nothing from the shared random
                        // stream and every other thing in the snowfield stays exactly where it was for an existing seed
                        else if ((hash2(tx, ty, S + 5101u) & 0xFFFF) < (uint32_t)((0.009f + 0.012f * z.tundra) * 65536.f))
                            decor.push_back({D_BUSH0 + (int)(hash2(tx, ty, S + 5102u) & 1u), fx + 8.f, fy + 15.f, (hash2(tx, ty, S + 5103u) & 0xFFFF) / 65535.f * 6.28f});
                        break;
                    }
                    default: {  // mountains
                        float ff = fbm(tx * 0.06f, ty * 0.06f, S + 405);
                        const bool snowT = t == T_SNOW || t == T_SNOWP;
                        bool meadow = t != T_STONE && !snowT;
                        // v2: pine groves on the meadows and scree edges, boulder fields under the crags, loose scree on the slopes, flower meadows in the grass
                        MtZ mz{0.f, 0.f, 0.f, 0.f, 0.f};
                        MtStand mst{4, 0.f};
                        if (mv2) {
                            mz = mountainZone(tx, ty), mst = mountainStand(tx, ty, mz);
                            float qx = (float)tx, qy = (float)ty;
                            mZWarp.DomainWarp(qx, qy);
                            ff = fn01(mTree, qx, qy);
                        }
                        float pPine = meadow ? 0.07f + 0.15f * cl((ff - 0.5f) / 0.2f, 0, 1) : (ff > 0.55f ? 0.03f : 0.004f);
                        // v2 treeline: the pines thin out between 0.50 and 0.74 of the altitude and are gone above it; wind-bare trees stand in the band where they give out
                        const auto mtss = [](float e0, float e1, float v) { const float u = v < e0 ? 0.f : v > e1 ? 1.f : (v - e0) / (e1 - e0); return u * u * (3.f - 2.f * u); };
                        if (mv2) pPine = cl(pPine * (0.25f + 0.75f * mtFac(mst, 0)) * (1.f - 0.6f * mz.crag) * (1.f - mtss(tune.mTreeLo, tune.mTreeHi, mz.alt)), 0.f, 0.4f);
                        if (snowT) pPine = 0.f;
                        if (r.chance(pPine)) {
                            tileProp(P_PINE, tx, ty);
                            break;
                        }
                        if (mv2 && !snowT && r.chance(0.022f * mtss(tune.mTreeLo - 0.04f, tune.mTreeLo + 0.10f, mz.alt) * (1.f - mtss(tune.mTreeHi + 0.04f, tune.mTreeHi + 0.18f, mz.alt)) * (1.f - 0.5f * mz.crag))) {
                            tileProp(P_BARETREE, tx, ty);
                            break;
                        }
                        if (snowT) {  // snow on the high ground: a few frosted rocks and tufts, nothing else
                            if (r.chance(0.014f)) rockProp(P_SNOWROCK, tx, ty);
                            else if (r.chance(0.04f)) addDecor(D_FROSTTUFT, dx(), dy());
                            break;
                        }
                        if (!meadow && r.chance(mv2 ? cl((0.003f + 0.03f * mz.crag) * mtFac(mst, 1), 0.f, 0.12f) : 0.011f)) {
                            rockProp(P_BOULDER, tx, ty);
                            break;
                        }
                        if (!meadow && r.chance(mv2 ? cl((0.02f + 0.10f * mz.scree + 0.04f * mz.crag) * mtFac(mst, 2), 0.f, 0.4f) : 0.06f)) addDecor(D_GRAVEL, dx(), dy());
                        else if (r.chance(mv2 ? cl((0.015f + 0.05f * mz.meadow) * mtFac(mst, 3), 0.f, 0.3f) : 0.045f)) addDecor(D_ALPINE, dx(), dy());
                        else if (meadow && r.chance(0.08f)) addDecor(D_TUFT, dx(), dy());
                        else if (meadow && r.chance(0.04f)) addDecor(r.irange(0, 2), dx(), dy());
                        // alpine cushions on the meadow, dead twig clumps on the scree: their own per-tile hash, pushed directly, so the shared
                        // random stream (and with it every other thing on the map) is unchanged for an existing seed
                        else if ((hash2(tx, ty, S + 5201u) & 0xFFFF) < (uint32_t)((meadow ? 0.012f : 0.007f) * 65536.f))
                            decor.push_back({D_BUSH0 + (meadow ? 0 : 1), fx + 8.f, fy + 15.f, (hash2(tx, ty, S + 5203u) & 0xFFFF) / 65535.f * 6.28f});
                        break;
                    }
                }
            }

    std::vector<std::vector<int>> platComps;  // the snow plateaus (plat == 1), one list of tile ids each, and how deep inside its top each tile lies (5d; 7 uses them too)
    std::vector<uint8_t> platDep;
    // ------------------------------------------------------------ 5b. snowfield props: signposts, lamps, a yard fence and snowmen at the landmarks, and old stumps in the drifts.
    // All of it uses the tile hash and no random numbers, so everything else on the map is placed exactly as before.
    if (map == B_SNOW) {
        auto propNear = [&](float x, float y, float d) {
            for (const Prop& p : props)
                if (fabsf(p.x - x) < d && fabsf(p.y - y) < d) return true;
            return false;
        };
        auto freeAt = [&](int x, int y) {
            return inMap(x, y) && !inRing(x, y) && K(x, y) != 1 && !solid[y][x] && (tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP) && !propNear(x * TS + 8.f, y * TS + 15.f, 14.f);
        };
        auto put = [&](int kind, int tx, int ty, float ph, int search) -> bool {  // the free tile nearest (tx,ty), within `search` tiles
            for (int rad = 0; rad <= search; rad++)
                for (int dy = -rad; dy <= rad; dy++)
                    for (int dx = -rad; dx <= rad; dx++) {
                        if (std::max(abs(dx), abs(dy)) != rad || !freeAt(tx + dx, ty + dy)) continue;
                        const int x = tx + dx, y = ty + dy;
                        props.push_back({kind, x * TS + 8.f, y * TS + 15.f, ph});
                        solid[y][x] = true;
                        if (K(x, y) < 3) K(x, y) = 3;
                        if (kind == P_SNOWLAMP) lanterns.push_back({x * TS + 8.f, y * TS + 15.f - 24.f, 0.75f});
                        return true;
                    }
            return false;
        };
        const int hx = MD.hubTx, hy = MD.hubTy, cx = cairnTx, cy = cairnTy, fx = fortTx, fy = fortTy;
        put(P_SNOWSIGN, hx + 4, hy + 3, 0.f, 2);
        put(P_SNOWSIGN, 62, 48, 1.f, 3);
        put(P_SNOWSIGN, cx + 3, cy + 3, 2.f, 2);
        put(P_SNOWSIGN, fx + 11, fy + 10, 3.f, 2);
        put(P_SNOWLAMP, hx - 5, hy + 3, 0.f, 2);
        put(P_SNOWLAMP, hx + 7, hy + 2, 0.f, 2);
        put(P_SNOWLAMP, fx - 11, fy + 10, 0.f, 2);
        put(P_SNOWLAMP, fx + 12, fy + 9, 0.f, 2);
        for (int x = hx + 2; x <= hx + 8; x++)  // a yard fence east of the hut, with a gap in the middle
            if (x != hx + 5) put(P_SNOWFENCE, x, hy + 6, 0.f, 0);
        put(P_FISHRACK, hx - 4, hy, 0.f, 2);   // the fisher's drying rack and a stack of firewood by the hut
        put(P_FIREWOOD, hx + 3, hy - 1, 0.f, 2);
        {   // ice-fishing holes cut in the hut's pond
            const int hole[4][2] = {{-11, 4}, {-8, 3}, {-9, 6}, {-12, 6}};
            for (const auto& h : hole) {
                const int x = hx + h[0], y = hy + h[1];
                if (inMap(x, y) && tile[y][x] == T_ICE) decor.push_back({D_FISHHOLE, x * TS + 8.f, y * TS + 8.f, 0.f});
            }
        }
        put(P_SNOWMAN, hx + 6, hy + 4, 0.f, 2);
        put(P_SNOWMAN, 57, 49, 1.f, 3);
        put(P_SNOWMAN, cx - 5, cy + 3, 2.f, 2);
        put(P_SNOWMAN, fx - 13, fy + 11, 3.f, 2);
        for (int ty = 0; ty < MH; ty++)
            for (int tx = 0; tx < MW; tx++)
                if ((hash2(tx, ty, S + 6101u) & 0xFFFF) < (uint32_t)(0.0010f * 65536.f) && K(tx, ty) == 0 && freeAt(tx, ty))
                    decor.push_back({D_STUMP, tx * TS + 8.f, ty * TS + 14.f, (hash2(tx, ty, S + 6103u) & 0xFFFF) / 65535.f * 6.28f});
        // ridge tidy-up. The ground stage lays the ridges as a band a few tiles wide, which holds together; here it is thinned to a line one tile
        // wide (Zhang-Suen thinning, which keeps every piece connected), so the ridges come out long and continuous instead of a dotted contour.
        // A piece (cliff tiles touching, diagonals included) shorter than 16 tiles is then levelled, and a long ridge gets a pass cut across it
        // every ~32 tiles (3 tiles wide, always clear of the ends). (Not with plateaus: their faces are made before this stage and must stay two tiles tall.)
        if (!plateaus) {
            std::vector<char> seen((size_t)MW * MH, 0);
            const int nb[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
            auto flood = [&](int sx, int sy, std::vector<int>& dist, std::vector<int>& cells) {  // breadth-first along the piece: cells in order, dist = steps from the start
                size_t head = cells.size();
                cells.push_back(sy * MW + sx);
                dist.push_back(0);
                while (head < cells.size()) {
                    const int cx0 = cells[head] % MW, cy0 = cells[head] / MW, d0 = dist[head];
                    head++;
                    for (auto& o : nb) {
                        const int nx = cx0 + o[0], ny = cy0 + o[1];
                        if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || tile[ny][nx] != T_CLIFF || seen[ny * MW + nx]) continue;
                        seen[ny * MW + nx] = 1;
                        cells.push_back(ny * MW + nx);
                        dist.push_back(d0 + 1);
                    }
                }
            };
            auto level = [&](int x, int y) {  // back to the snow around it
                uint8_t g = T_SNOW;
                for (auto& o : nb) {
                    const int nx = x + o[0], ny = y + o[1];
                    if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && (tile[ny][nx] == T_SNOWP || tile[ny][nx] == T_SNOW)) { g = tile[ny][nx]; break; }
                }
                tile[y][x] = g;
            };
            {
                std::vector<char> m((size_t)MW * MH, 0);
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) m[y * MW + x] = tile[y][x] == T_CLIFF;
                auto at = [&](int x, int y) { return (int)m[y * MW + x]; };
                for (bool changed = true; changed;) {
                    changed = false;
                    for (int step = 0; step < 2; step++) {
                        std::vector<int> del;
                        for (int y = 1; y < MH - 1; y++)
                            for (int x = 1; x < MW - 1; x++) {
                                if (!at(x, y)) continue;
                                const int p[8] = {at(x, y - 1), at(x + 1, y - 1), at(x + 1, y), at(x + 1, y + 1), at(x, y + 1), at(x - 1, y + 1), at(x - 1, y), at(x - 1, y - 1)};
                                int b = 0, a = 0;
                                for (int i = 0; i < 8; i++) { b += p[i]; a += !p[i] && p[(i + 1) % 8]; }
                                if (b < 2 || b > 6 || a != 1) continue;
                                if (step == 0 ? (p[0] && p[2] && p[4]) || (p[2] && p[4] && p[6]) : (p[0] && p[2] && p[6]) || (p[0] && p[4] && p[6])) continue;
                                del.push_back(y * MW + x);
                            }
                        for (int d : del) m[d] = 0;
                        if (!del.empty()) changed = true;
                    }
                }
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++)
                        if (tile[y][x] == T_CLIFF && !m[y * MW + x]) level(x, y);
            }
            // pockets: a ridge that closes on itself shuts a patch of ground off. Wherever such a pocket is cut off by a ridge one tile thick, that
            // tile is levelled, so the ground inside joins the rest (the big halves of the map are never merged this way, only pockets).
            {
                auto blocked = [&](int x, int y) { return inRing(x, y) || solid[y][x] || tileSolid(tile[y][x]); };  // the edge wall is not built yet: its ring counts as wall
                std::vector<int> reg((size_t)MW * MH, -1), par, sz;
                auto find = [&](int a) { while (par[a] != a) a = par[a] = par[par[a]]; return a; };
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        if (blocked(x, y) || reg[y * MW + x] >= 0) continue;
                        const int id = (int)par.size();
                        par.push_back(id);
                        sz.push_back(0);
                        std::vector<int> st{y * MW + x};
                        reg[y * MW + x] = id;
                        while (!st.empty()) {
                            const int c = st.back();
                            st.pop_back();
                            sz[id]++;
                            const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                            for (auto& o : d4) {
                                const int nx = c % MW + o[0], ny = c / MW + o[1];
                                if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || blocked(nx, ny) || reg[ny * MW + nx] >= 0) continue;
                                reg[ny * MW + nx] = id;
                                st.push_back(ny * MW + nx);
                            }
                        }
                    }
                for (int y = 1; y < MH - 1; y++)
                    for (int x = 1; x < MW - 1; x++) {
                        if (tile[y][x] != T_CLIFF) continue;
                        // the ground around it (any two of its four neighbours, so a staircase of ridge can be cut as well as a straight one)
                        const int nbr[4] = {reg[y * MW + x - 1], reg[y * MW + x + 1], reg[(y - 1) * MW + x], reg[(y + 1) * MW + x]};
                        bool cut = false;
                        for (int u = 0; u < 4 && !cut; u++)
                            for (int v = u + 1; v < 4 && !cut; v++) {
                                if (nbr[u] < 0 || nbr[v] < 0) continue;
                                const int a = find(nbr[u]), b = find(nbr[v]);
                                if (a == b || (sz[a] >= 30000 && sz[b] >= 30000)) continue;
                                par[b] = a;
                                sz[a] += sz[b] + 1;
                                cut = true;
                            }
                        if (!cut) continue;
                        tile[y][x] = (tile[y][x - 1] == T_SNOWP || tile[y][x + 1] == T_SNOWP) ? T_SNOWP : T_SNOW;
                    }
            }
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (tile[y][x] != T_CLIFF || seen[y * MW + x]) continue;
                    std::vector<int> cells, dist;
                    seen[y * MW + x] = 1;
                    flood(x, y, dist, cells);
                    if (cells.size() < 16) { for (int c : cells) level(c % MW, c / MW); continue; }
                    // the far end of the piece, then the distance along it from there
                    const int far = cells.back();
                    std::vector<int> cells2, dist2;
                    for (int c : cells) seen[c] = 0;
                    seen[far] = 1;
                    flood(far % MW, far / MW, dist2, cells2);
                    const int maxd = dist2.back(), nPass = (maxd - 14) / 32;
                    for (int k = 0; k < nPass; k++) {
                        const int at = 14 + (int)((k + 0.5f) * (maxd - 28) / nPass) + (int)(hash2(cells[0] % MW, cells[0] / MW + k, S + 6451u) % 7u) - 3;
                        for (size_t i = 0; i < cells2.size(); i++)
                            if (dist2[i] >= at && dist2[i] < at + 3) level(cells2[i] % MW, cells2[i] / MW);
                    }
                }
        }
        // frozen features: little ponds and winding streams of ice, with clusters of ice crystals on their banks and in the rocky country. Ice is
        // walkable (and slippery); a trail or plaza that a stream runs into simply breaks it there, and a pond that would be cut by one is not made.
        // Everything comes from the tile hash and no random numbers.
        {
            auto icable = [&](int x, int y) { return inMap(x, y) && !inRing(x, y) && plat[y][x] == 0 && x > 4 && y > 4 && x < MW - 5 && y < MH - 5 && K(x, y) == 0 && (tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP); };
            auto freeze = [&](int x, int y) {
                tile[y][x] = T_ICE;
                solid[y][x] = false;
                K(x, y) = 3;
                props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) { return (int)(p.x / TS) == x && (int)(p.y / TS) == y; }), props.end());
                decor.erase(std::remove_if(decor.begin(), decor.end(), [&](const Decor& d) { return (int)(d.x / TS) == x && (int)(d.y / TS) == y; }), decor.end());
            };
            // a cluster of 3-4 crystals around a tile (bank snow only, nothing on a trail or in a plaza)
            auto crystals = [&](int bx, int by, uint32_t h) {
                const int n = 3 + (int)(h & 1u);
                for (int m = 0; m < n; m++) {
                    const uint32_t g = hash2(bx * 7 + m, by, h + 11u);
                    const int tx = bx + (int)(g & 3u) - 1 + (m ? (int)(g >> 6 & 1u) : 0), ty = by + (int)(g >> 3 & 3u) - 1;
                    if (!inMap(tx, ty) || inRing(tx, ty) || tx < 4 || ty < 4 || tx >= MW - 5 || ty >= MH - 5 || K(tx, ty) != 0 || solid[ty][tx] || (tile[ty][tx] != T_SNOW && tile[ty][tx] != T_SNOWP)) continue;
                    props.push_back({P_CRYSTAL, tx * TS + 8.f + (float)(g >> 8 & 3u) - 1.f, ty * TS + 15.f, (g & 0xFFFF) / 65535.f * 6.28f});
                    solid[ty][tx] = true;
                }
            };
            // the big lakes (see the ground stage) and the landmarks: ponds keep well clear of them
            const float lkc[5][4] = {{60, 40, 11, 6}, {190, 50, 9, 5}, {30, 110, 8, 4.5f}, {160, 20, 7, 4}, {200, 140, 10, 5.5f}};
            const float keep[4][3] = {{(float)hx, (float)hy, 17.f}, {(float)fx, (float)fy, 30.f}, {(float)cx, (float)cy, 12.f}, {60.f, 47.f, 8.f}};
            // the great lake: one big sheet of ice per seed, in the open country away from the hut, the landmarks and the trails. Forty-eight candidate sites (tile hash) are scored by
            // how much of the lake's outline is free snow (a trail, a ridge or a plateau in the way spoils it) and the best one is frozen; nothing is made if none is clear enough
            if (sv2 && tune.sBigLake > 0.01f && !(genOff & GEN_FIXED_LANDMARKS)) {
                greatLake = 0;
                float bestScore = -1.f, bcx = 0, bcy = 0, brx = 0, bry = 0;
                for (int attempt = 0; attempt < 2 && bestScore < 0.86f; attempt++)  // (nothing clear enough at full size: a smaller lake)
                for (int tries = 0; tries < 48; tries++) {
                    const uint32_t h = hash2(tries, 91, S + 6601u);
                    const float rx = (23.f + (float)(h >> 20 & 7u)) * tune.sBigLake * (attempt ? 0.78f : 1.f), ry = rx * (0.40f + (float)(h >> 24 & 7u) * 0.015f);
                    const float x0 = rx + 16.f, y0 = ry + 16.f, xr = MW - 2.f * x0, yr = MH - 2.f * y0;
                    if (xr < 8.f || yr < 8.f) continue;
                    const float pcx = x0 + (float)(h % 1000u) / 1000.f * xr, pcy = y0 + (float)(hash2(tries, 92, S + 6602u) % 1000u) / 1000.f * yr;
                    bool clear = true;
                    for (auto& l : keep) clear = clear && hypotf(pcx - l[0], pcy - l[1]) > l[2] + rx * 0.8f + 3.f;
                    for (auto& l : lkc) clear = clear && (pcx - l[0]) * (pcx - l[0]) / ((l[2] + rx + 3.f) * (l[2] + rx + 3.f)) + (pcy - l[1]) * (pcy - l[1]) / ((l[3] + ry + 3.f) * (l[3] + ry + 3.f)) > 1.f;
                    if (!clear) continue;
                    const SnowZ z = snowZone((int)pcx, (int)pcy);
                    if (z.forest > 0.4f) continue;
                    int inside = 0, free = 0;
                    for (int y = (int)(pcy - ry - 4); y <= (int)(pcy + ry + 4); y++)
                        for (int x = (int)(pcx - rx - 4); x <= (int)(pcx + rx + 4); x++) {
                            if (!inMap(x, y)) continue;
                            const float ox = x + sLake.GetNoise((float)x, (float)y) * tune.sLakeAmp * 1.8f, oy = y + sLake.GetNoise(x + 211.f, y - 97.f) * tune.sLakeAmp * 1.8f;
                            const float wdx = (ox - pcx) / rx, wdy = (oy - pcy) / ry;
                            if (wdx * wdx + wdy * wdy + sLakeJit.GetNoise((float)x, (float)y) * 0.12f >= 1.f) continue;
                            inside++;
                            free += icable(x, y);
                        }
                    if (inside < 400) continue;
                    const float score = (float)free / (float)inside - 0.12f * z.forest - 0.10f * z.rock;
                    if (score > bestScore) bestScore = score, bcx = pcx, bcy = pcy, brx = rx, bry = ry;
                }
                if (bestScore >= 0.86f) {
                    int made = 0;
                    for (int y = (int)(bcy - bry - 4); y <= (int)(bcy + bry + 4); y++)
                        for (int x = (int)(bcx - brx - 4); x <= (int)(bcx + brx + 4); x++) {
                            if (!inMap(x, y)) continue;
                            const float ox = x + sLake.GetNoise((float)x, (float)y) * tune.sLakeAmp * 1.8f, oy = y + sLake.GetNoise(x + 211.f, y - 97.f) * tune.sLakeAmp * 1.8f;
                            const float wdx = (ox - bcx) / brx, wdy = (oy - bcy) / bry;
                            if (wdx * wdx + wdy * wdy + sLakeJit.GetNoise((float)x, (float)y) * 0.12f >= 1.f || !icable(x, y)) continue;
                            freeze(x, y);
                            made++;
                        }
                    greatLake = made > 0 ? 1 : 0;
                    greatLakeBox[0] = bcx, greatLakeBox[1] = bcy, greatLakeBox[2] = brx, greatLakeBox[3] = bry;
                    // the FROZEN LAKE landmark is this lake (the old fixed lake stays as a plain lake): its marker stands on the bank on the hub's side, where the
                    // lake is first met on the way in. When no bank tile is free the landmark keeps the old lake.
                    if (made > 0) {
                        // a trail from the bank to the nearest trail: the cheapest way over open snow (a little noise in the cost bends it), round trees, rocks, cliffs, ice and
                        // the plateaus; two tiles wide like the other trails. Nothing is carved when no way is found.
                        auto open = [&](int x, int y) {
                            return inMap(x, y) && !inRing(x, y) && !solid[y][x] && K(x, y) != 3 && plat[y][x] == 0 && (tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP) && !slotFloor(x, y);
                        };
                        auto lakeTrail = [&](int lx, int ly) {
                            std::vector<float> dist((size_t)MW * MH, 1e30f);
                            std::vector<int> from((size_t)MW * MH, -1);
                            typedef std::pair<float, int> QI;
                            std::priority_queue<QI, std::vector<QI>, std::greater<QI>> pq;
                            dist[(size_t)ly * MW + lx] = 0.f;
                            pq.push({0.f, ly * MW + lx});
                            int end = -1;
                            while (!pq.empty()) {
                                const QI cur = pq.top();
                                pq.pop();
                                const int cx0 = cur.second % MW, cy0 = cur.second / MW;
                                if (cur.first > dist[cur.second] || cur.first > 260.f) continue;
                                if (K(cx0, cy0) == 1) { end = cur.second; break; }
                                for (int dy = -1; dy <= 1; dy++)
                                    for (int dx = -1; dx <= 1; dx++) {
                                        if (!dx && !dy) continue;
                                        const int nx = cx0 + dx, ny = cy0 + dy;
                                        if (!(open(nx, ny) || (inMap(nx, ny) && K(nx, ny) == 1 && !solid[ny][nx]))) continue;
                                        const float nc = cur.first + ((dx && dy) ? 1.41f : 1.f) * (1.f + 0.7f * (float)(hash2(nx, ny, S + 6611u) & 255u) / 255.f);
                                        if (nc < dist[(size_t)ny * MW + nx]) dist[(size_t)ny * MW + nx] = nc, from[(size_t)ny * MW + nx] = cur.second, pq.push({nc, ny * MW + nx});
                                    }
                            }
                            if (end < 0) return false;
                            for (int at = end; at >= 0; at = from[at]) {
                                const int px = at % MW, py = at / MW;
                                for (int a2 = 0; a2 < 2; a2++)
                                    for (int b2 = 0; b2 < 2; b2++)
                                        if (open(px + a2, py + b2)) {
                                            tile[py + b2][px + a2] = T_SNOWP;
                                            snowTrail[py + b2][px + a2] = 1;
                                            K(px + a2, py + b2) = 1;
                                        }
                            }
                            return true;
                        };
                        const float hdx = (float)MD.hubTx - bcx, hdy = (float)MD.hubTy - bcy;
                        const float base = atan2f(hdy, hdx);
                        bool placedLm = false;
                        for (int k = 0; k < 17 && !placedLm; k++) {  // (the ray towards the hub first, then to either side of it)
                            const float a = base + (float)((k + 1) / 2) * (k & 1 ? 0.2f : -0.2f);
                            const float ux = cosf(a), uy = sinf(a);
                            int ex = -1, ey = -1;
                            for (float t = 0.f; t < brx + 8.f; t += 0.5f) {  // outwards from the centre to the last ice tile on this ray, then two tiles on
                                const int x = (int)lroundf(bcx + ux * t), y = (int)lroundf(bcy + uy * t);
                                if (inMap(x, y) && tile[y][x] == T_ICE) ex = x, ey = y;
                                else if (ex >= 0 && t > 2.f && hypotf((float)(x - ex), (float)(y - ey)) >= 2.f) {
                                    int dry = 0;  // a real bank, not a bare strip inside the lake's outline: most of the 7 x 7 tiles round it are not ice
                                    for (int yy = y - 3; yy <= y + 3; yy++)
                                        for (int xx = x - 3; xx <= x + 3; xx++) dry += inMap(xx, yy) && tile[yy][xx] != T_ICE;
                                    if (dry >= 30 && open(x, y) && lakeTrail(x, y)) {
                                        for (auto& l : landmarks)
                                            if (!strcmp(l.name, "FROZEN LAKE")) l.x = x * TS + 8.f, l.y = y * TS + 8.f;
                                        placedLm = true;
                                    }
                                    break;
                                }
                            }
                        }
                    }
                    for (int k = 0; k < 9 && made > 0; k++) {  // crystals on the bank, here and there
                        const float a = (float)k / 9.f * 6.2832f + (float)(hash2(k, 93, S + 6603u) & 63u) * 0.02f;
                        crystals((int)lroundf(bcx + cosf(a) * (brx + 2.4f)), (int)lroundf(bcy + sinf(a) * (bry + 2.4f)), hash2(k, 94, S + 6604u));
                    }
                }
            }
            // ponds: one candidate per 34 x 28 tile cell, about a third of them made, the open country preferred
            for (int gy = 0; gy < 6; gy++)
                for (int gx = 0; gx < 7; gx++) {
                    const uint32_t h = hash2(gx, gy, S + 6501u);
                    const float pcx = gx * 34.f + 17.f + (float)(h >> 4 & 15u) - 8.f, pcy = gy * 28.f + 14.f + (float)(h >> 8 & 15u) - 8.f;
                    if (h % 10u >= (uint32_t)(5.f + 4.f * coldAt((int)pcx, (int)pcy))) continue;  // (about half of the cells near the hut, nine in ten in the far cold)
                    const float prx = 2.7f + (float)(h >> 12 & 7u) * 0.3f, pry = prx * (0.62f + (float)(h >> 16 & 3u) * 0.06f);
                    bool clear = true;
                    for (auto& l : lkc) clear = clear && (pcx - l[0]) * (pcx - l[0]) / ((l[2] + prx + 4.f) * (l[2] + prx + 4.f)) + (pcy - l[1]) * (pcy - l[1]) / ((l[3] + pry + 4.f) * (l[3] + pry + 4.f)) > 1.f;
                    for (auto& l : keep) clear = clear && hypotf(pcx - l[0], pcy - l[1]) > l[2] + prx;
                    if (!clear || pcx < 12 || pcy < 12 || pcx > MW - 12 || pcy > MH - 12) continue;
                    const SnowZ z = snowZone((int)pcx, (int)pcy);
                    if (z.forest > 0.5f) continue;
                    std::vector<int> cells;
                    int bad = 0;
                    for (int y = (int)(pcy - pry - 2); y <= (int)(pcy + pry + 2); y++)
                        for (int x = (int)(pcx - prx - 2); x <= (int)(pcx + prx + 2); x++) {
                            const float dx = (x - pcx) / prx, dy = (y - pcy) / pry;
                            if (dx * dx + dy * dy + (fbm(x * 0.3f, y * 0.3f, S + 6502u) - 0.5f) * 0.6f >= 1.f) continue;
                            if (icable(x, y)) cells.push_back(y * MW + x); else bad++;
                        }
                    if (cells.size() < 8 || bad * 7 > (int)cells.size()) continue;  // not enough room, or a trail or ridge would cut it
                    for (int c : cells) freeze(c % MW, c / MW);
                    for (int k = 0; k < 2; k++)  // crystals on the bank of some ponds
                        if ((h >> (20 + k) & 1u) && h % 3u) {
                            const float a = (float)(hash2(gx, gy, S + 6503u + k) & 0xFFFF) / 65535.f * 6.2832f;
                            crystals((int)lroundf(pcx + cosf(a) * (prx + 1.6f)), (int)lroundf(pcy + sinf(a) * (pry + 1.6f)), h + (uint32_t)k * 31u);
                        }
                }
            // streams: a winding band of ice two tiles wide, leaving each lake and a few starting in the open
            const int nStream = 5 + 3;
            for (int i = 0; i < nStream; i++) {
                const uint32_t h = hash2(i, 77, S + 6511u);
                float sx, sy, ang;
                if (i < 5) {  // an outflow from lake i, heading away from it
                    const float a = (float)(h & 0xFFFF) / 65535.f * 6.2832f;
                    sx = lkc[i][0] + cosf(a) * lkc[i][2] * 0.9f;
                    sy = lkc[i][1] + sinf(a) * lkc[i][3] * 0.9f;
                    ang = a + ((float)(h >> 16 & 0xFF) / 255.f - 0.5f) * 0.6f;
                } else {
                    sx = 25.f + (float)(h % 190u);
                    sy = 25.f + (float)(h >> 8 & 0x7Fu) * 0.9f;
                    ang = (float)(h >> 16 & 0xFFFF) / 65535.f * 6.2832f;
                }
                const float len = 36.f + (float)(h >> 4 & 31u), amp = 2.5f + (float)(h >> 9 & 7u) * 0.5f, fr = 0.10f + (float)(h >> 12 & 7u) * 0.01f, ph = (float)(h >> 15 & 63u) * 0.1f;
                const float dxn = cosf(ang), dyn = sinf(ang), nx = -dyn, ny = dxn;
                int made = 0;
                for (float t = -4.f; t < len; t += 0.5f) {
                    const float taper = cl(std::min((t + 4.f) / 6.f, (len - t) / 6.f), 0.f, 1.f);
                    const float rad = (0.75f + 0.35f * sinf(t * 0.13f + ph)) * (0.4f + 0.6f * taper);
                    const float px = sx + dxn * t + nx * amp * sinf(t * fr + ph), py = sy + dyn * t + ny * amp * sinf(t * fr + ph);
                    for (int y = (int)floorf(py - rad - 0.5f); y <= (int)ceilf(py + rad + 0.5f); y++)
                        for (int x = (int)floorf(px - rad - 0.5f); x <= (int)ceilf(px + rad + 0.5f); x++) {
                            if ((x + 0.5f - px) * (x + 0.5f - px) + (y + 0.5f - py) * (y + 0.5f - py) > (rad + 0.45f) * (rad + 0.45f) || !icable(x, y)) continue;
                            freeze(x, y);
                            made++;
                        }
                    // a crystal cluster on the bank, now and then
                    if (made > 0 && (hash2(i * 131 + (int)(t * 2.f), 5, S + 6521u) % 130u) == 0)
                        crystals((int)lroundf(px + nx * (rad + 2.4f)), (int)lroundf(py + ny * (rad + 2.4f)), h + (uint32_t)(t * 2.f));
                }
            }
            // crystal clusters in the rocky country: one candidate per 24 x 24 cell
            for (int gy = 0; gy < 7; gy++)
                for (int gx = 0; gx < 10; gx++) {
                    const uint32_t h = hash2(gx, gy, S + 6531u);
                    const int bx = gx * 24 + 4 + (int)(h % 16u), by = gy * 24 + 4 + (int)(h >> 5 & 15u);
                    if (!inMap(bx, by) || snowZone(bx, by).rock < 0.45f || (h >> 10 & 3u) != 0) continue;
                    crystals(bx, by, h);
                }
        }
        // landmark framing: each landmark sits in a loose ring of rock ridge, tree line and rock clusters, open on the side its trail comes from.
        // Nothing is put on a trail or in a cleared plaza (keep mask), so the approach stays clear and the ring is simply cut where a trail
        // crosses it. Everything comes from the tile hash and no random numbers.
        {
            struct Frame { float cx, cy, rx, ry, ax, ay, open; int id; float gate; };  // centre, ridge radii (tiles), approach direction, half-angle of the open front, distance of the gateway outcrops
            const Frame frames[] = {
                {(float)hx, (float)hy, 13.f, 10.f, 0.f, 1.f, 55.f, 1, 11.f},     // the hut: its trail comes up from the south gate
                {60.f, 40.f, 17.f, 11.f, 0.59f, 0.81f, 65.f, 2, 0.f},      // the frozen lake: the spur arrives from the south-east
                {(float)cx, (float)cy, 9.f, 7.5f, -0.72f, 0.70f, 60.f, 3, 7.f},  // the watch cairn: from the south-west
                {(float)fx, (float)fy, 25.f, 22.f, 0.f, 1.f, 62.f, 4, 0.f},      // the fortress, whose gate faces south
            };
            const float TAU = 6.2832f;
            auto snowAt = [&](int x, int y) { return inMap(x, y) && !inRing(x, y) && K(x, y) == 0 && !solid[y][x] && (tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP); };
            auto frontOff = [&](const Frame& f, float th) { return acosf(cl(cosf(th) * f.ax + sinf(th) * f.ay, -1.f, 1.f)) * 57.2958f; };  // degrees from the approach
            for (const Frame& f : frames) {
                const float circ = TAU * 0.5f * (f.rx + f.ry);
                const uint32_t sd = S + 6401u + (uint32_t)f.id * 17u;
                // the ridge: segments of rock with gaps between them, the radius wandering with a slow noise
                const int steps = (int)(circ * 2.f), nSeg = std::max(4, (int)(circ / 7.f));
                for (int i = 0; i < steps; i++) {
                    const float th = i * TAU / steps, c = cosf(th), sn = sinf(th);
                    if (frontOff(f, th) < f.open) continue;
                    if ((hash2(i * nSeg / steps, f.id, sd) & 3u) == 0) continue;
                    const float wob = 1.f + (fbm(c * 2.f + f.id * 9.f, sn * 2.f + 4.f, sd + 1u) - 0.5f) * 0.34f;
                    const int tx = (int)lroundf(f.cx + c * f.rx * wob), ty = (int)lroundf(f.cy + sn * f.ry * wob);
                    if (!snowAt(tx, ty)) continue;
                    tile[ty][tx] = T_CLIFF;
                    solid[ty][tx] = true;
                    K(tx, ty) = 3;
                    props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) { return (int)(p.x / TS) == tx && (int)(p.y / TS) == ty; }), props.end());
                    decor.erase(std::remove_if(decor.begin(), decor.end(), [&](const Decor& d) { return (int)(d.x / TS) == tx && (int)(d.y / TS) == ty; }), decor.end());
                }
                // the tree line: two staggered rows inside the ridge, thinning towards the open front
                for (int row = 0; row < 2; row++) {
                    const float k = row ? 0.70f : 0.82f;
                    const int nT = (int)(circ * k / 2.3f);
                    for (int j = 0; j < nT; j++) {
                        const uint32_t h = hash2(j, f.id * 4 + row, sd + 2u);
                        const float th = (j + (row ? 0.5f : 0.f) + (h & 0xFF) / 255.f * 0.6f) * TAU / nT;
                        if (frontOff(f, th) < f.open + 8.f || (h >> 8 & 7u) == 0) continue;
                        const float jr = 1.f + ((h >> 12 & 0xFF) / 255.f - 0.5f) * 0.16f;
                        const int tx = (int)lroundf(f.cx + cosf(th) * f.rx * k * jr), ty = (int)lroundf(f.cy + sinf(th) * f.ry * k * jr);
                        if (!snowAt(tx, ty) || propNear(tx * TS + 8.f, ty * TS + 15.f, 14.f)) continue;
                        props.push_back({(h >> 20 & 0xFF) < 205 ? P_SNOWPINE : P_BARETREE, tx * TS + 8.f, ty * TS + 15.f, (h & 0xFFFF) / 65535.f * 6.28f});
                        solid[ty][tx] = true;
                        K(tx, ty) = 3;
                    }
                }
                // a gateway: a pair of outcrops (a short ridge, a rock and two pines each) flanking the trail some way out, so the way in reads as a pass
                if (f.gate > 0.f) {
                    const float gx = f.cx + f.ax * f.gate, gy = f.cy + f.ay * f.gate;
                    for (int side = -1; side <= 1; side += 2) {
                        const float ox = gx - f.ay * side * 6.f, oy = gy + f.ax * side * 6.f;  // 6 tiles to either side of the trail's line
                        for (int t = -2; t <= 2; t++) {  // the ridge runs along the approach
                            const uint32_t h = hash2(t + 9, f.id * 2 + (side > 0), sd + 5u);
                            const int tx = (int)lroundf(ox + f.ax * t + (float)(h & 1u) * 0.f), ty = (int)lroundf(oy + f.ay * t);
                            if (!snowAt(tx, ty) || (h >> 4 & 7u) == 0) continue;
                            tile[ty][tx] = T_CLIFF;
                            solid[ty][tx] = true;
                            K(tx, ty) = 3;
                            props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) { return (int)(p.x / TS) == tx && (int)(p.y / TS) == ty; }), props.end());
                            decor.erase(std::remove_if(decor.begin(), decor.end(), [&](const Decor& d) { return (int)(d.x / TS) == tx && (int)(d.y / TS) == ty; }), decor.end());
                        }
                        for (int m = 0; m < 4; m++) {  // two pines and two rocks on the outer side of the ridge
                            const uint32_t h = hash2(m, f.id * 2 + (side > 0), sd + 6u);
                            const float off = (m < 2 ? 2.2f : 1.2f) * side, al = (float)(h & 3u) - 1.5f;
                            const int tx = (int)lroundf(ox - f.ay * off + f.ax * al), ty = (int)lroundf(oy + f.ax * off + f.ay * al);
                            if (!snowAt(tx, ty) || propNear(tx * TS + 8.f, ty * TS + 15.f, 12.f)) continue;
                            props.push_back({m < 2 ? P_SNOWPINE : P_SNOWROCK, tx * TS + 8.f, ty * TS + (m < 2 ? 15.f : 14.f), (h >> 8 & 0xFF) / 255.f * 6.28f});
                            solid[ty][tx] = true;
                            K(tx, ty) = 3;
                        }
                    }
                }
                // a few rock clusters on the ridge's inner side
                for (int q = 0; q < 4; q++) {
                    const float th = (hash2(q, f.id, sd + 3u) & 0xFFFF) / 65535.f * TAU;
                    if (frontOff(f, th) < f.open) continue;
                    const int bx = (int)lroundf(f.cx + cosf(th) * f.rx * 0.9f), by = (int)lroundf(f.cy + sinf(th) * f.ry * 0.9f);
                    for (int m = 0; m < 3; m++) {
                        const uint32_t h = hash2(q * 3 + m, f.id, sd + 4u);
                        const int tx = bx + (int)(h & 3u) - 1 + (m ? (int)(h >> 4 & 3u) - 1 : 0), ty = by + (int)(h >> 8 & 3u) - 1;
                        if (!snowAt(tx, ty) || propNear(tx * TS + 8.f, ty * TS + 14.f, 11.f)) continue;
                        props.push_back({P_SNOWROCK, tx * TS + 8.f, ty * TS + 14.f, 0.f});
                        solid[ty][tx] = true;
                        K(tx, ty) = 3;
                    }
                }
            }
        }
        // ground detail, from the tile hash alone: frost cracks on the packed snow, paw tracks along the trails, and rocks poking out of the drifts
        {
            auto groundOk = [&](int x, int y) {
                return inMap(x, y) && !inRing(x, y) && !solid[y][x] && (tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP) && !propNear(x * TS + 8.f, y * TS + 8.f, 10.f);
            };
            auto roll = [&](int x, int y, uint32_t salt) { return (hash2(x, y, S + salt) & 0xFFFF) / 65535.f; };
            for (int ty = 0; ty < MH; ty++)
                for (int tx = 0; tx < MW; tx++) {
                    if (!groundOk(tx, ty)) continue;
                    const float jx = 3.f + roll(tx, ty, 6212u) * 10.f, jy = 4.f + roll(tx, ty, 6213u) * 8.f, ph = roll(tx, ty, 6214u) * 6.28f;
                    if (K(tx, ty) == 1) {  // on a trail
                        if (roll(tx, ty, 6220u) < 0.16f) decor.push_back({D_TRACKS, tx * TS + jx, ty * TS + jy, ph});
                        continue;
                    }
                    if (K(tx, ty) != 0) continue;
                    const bool packed = tile[ty][tx] == T_SNOWP;
                    const float r0 = roll(tx, ty, 6221u);
                    const SnowZ z = snowZone(tx, ty);
                    const float cr = (packed ? 0.20f : 0.045f) + 0.05f * z.tundra;  // cracks like the open tundra, buried rocks the outcrops
                    if (r0 < cr) decor.push_back({D_FROSTCRACK, tx * TS + jx, ty * TS + jy, ph});
                    else if (r0 < cr + 0.022f + 0.07f * z.rock) decor.push_back({D_BURIEDROCK, tx * TS + jx, ty * TS + jy, ph});
                    else if (r0 < 0.9f && r0 > 0.872f) decor.push_back({D_TRACKS, tx * TS + jx, ty * TS + jy, ph});
                }
        }
        // campsites: a handful, out in the woods - a fire in a ring of stones, a tent beside it and log seats round it. One at most in each of six
        // regions of the map, on the clearest open ground (preferring forest, and a trail within a few tiles), picked from the tile hash alone.
        {
            std::vector<char> tree((size_t)MW * MH, 0);  // tiles held only by a tree trunk: a campsite may clear those away, it makes a clearing in the woods
            for (const Prop& p : props)
                if (p.kind == P_SNOWPINE || p.kind == P_BARETREE) tree[(size_t)((int)(p.y / TS)) * MW + (int)(p.x / TS)] = 1;
            auto openAt = [&](int x, int y) {
                if (!inMap(x, y) || inRing(x, y) || (tile[y][x] != T_SNOW && tile[y][x] != T_SNOWP)) return false;
                return solid[y][x] ? (tree[(size_t)y * MW + x] && K(x, y) != 1 && K(x, y) != 2) : K(x, y) == 0;
            };
            const int lm[4][2] = {{hx, hy}, {62, 48}, {cx, cy}, {fx, fy}};
            std::vector<std::pair<int, int>> camps;
            for (int ry = 0; ry < 2; ry++)
                for (int rx = 0; rx < 3; rx++) {
                    float best = -1.f; int bx = -1, by = -1;
                    for (int t = 0; t < 160; t++) {
                        const int x = rx * 80 + 14 + (int)(hash2(rx * 97 + t, ry, S + 7001u) % 52u), y = ry * 84 + 14 + (int)(hash2(rx * 97 + t, ry, S + 7002u) % 56u);
                        bool ok = true;
                        int trees = 0;
                        for (int dy = -3; dy <= 2 && ok; dy++)
                            for (int dx = -4; dx <= 3 && ok; dx++) { ok = openAt(x + dx, y + dy); trees += ok && solid[y + dy][x + dx]; }
                        for (const auto& l : lm)
                            if (abs(l[0] - x) < 26 && abs(l[1] - y) < 22) ok = false;
                        if (!ok || trees > 9) continue;
                        float sc = snowZone(x, y).forest + (hash2(x, y, S + 7003u) & 255u) / 1024.f;
                        for (int dy = -8; dy <= 8; dy += 2)
                            for (int dx = -8; dx <= 8; dx += 2)
                                if (inMap(x + dx, y + dy) && K(x + dx, y + dy) == 1) { sc += 0.35f; dy = 9; break; }
                        if (sc > best) best = sc, bx = x, by = y;
                    }
                    if (bx >= 0) camps.push_back({bx, by});
                }
            int idx = 0;
            for (const auto& c : camps) {
                const int x = c.first, y = c.second;
                // the clearing: every tree trunk standing in the camp's box goes, and the crowns just south of it (they would hang over the seats)
                props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) {
                    if (p.kind != P_SNOWPINE && p.kind != P_BARETREE) return false;
                    const int ptx = (int)(p.x / TS), pty = (int)(p.y / TS);
                    if (ptx < x - 4 || ptx > x + 3 || pty < y - 3 || pty > y + 4) return false;
                    if (solid[pty][ptx]) { solid[pty][ptx] = false; if (K(ptx, pty) == 3) K(ptx, pty) = 0; }
                    return true;
                }), props.end());
                auto block = [&](int tx, int ty) { solid[ty][tx] = true; K(tx, ty) = 3; };
                // four kinds of camp, dealt out so neighbours differ: 0 the plain camp (fire, tent, three seats), 1 a hunter's camp (a drying rack and
                // firewood instead of the tent), 2 an abandoned camp (a fallen tent and a cold fire ring: no light, no smoke), 3 a supply camp (the
                // plain camp with a crate and a barrel)
                const int variant = (idx + (int)(S & 3u)) & 3;
                if (variant == 2) {
                    props.push_back({P_CAMPFIRE, x * TS + 8.f, y * TS + 13.f, (float)this->camps.size()});  // a cold fire, lit by walking up to it
                    this->camps.push_back({x * TS + 8.f, y * TS + 13.f, false, false});
                    block(x, y);
                    props.push_back({P_SNOWTENTOLD, (float)((x - 2) * TS), (y - 1) * TS + 15.f, 0.f});
                    block(x - 3, y - 1); block(x - 2, y - 1);
                } else {
                    props.push_back({P_SNOWCAMPFIRE, x * TS + 8.f, y * TS + 13.f, (float)(idx * 5)});
                    this->camps.push_back({x * TS + 8.f, y * TS + 13.f, false, true});  // already burning: walking up finds the camp
                    block(x, y);
                    lanterns.push_back({x * TS + 8.f, y * TS + 5.f, 1.3f});
                    if (variant == 1) {
                        props.push_back({P_FISHRACK, (float)((x - 2) * TS + 8), (y - 1) * TS + 15.f, 0.f});  // meat and fish drying
                        block(x - 2, y - 1);
                        props.push_back({P_FIREWOOD, (float)((x - 3) * TS + 8), (y + 1) * TS + 15.f, 0.f});
                        block(x - 3, y + 1);
                    } else {
                        props.push_back({P_SNOWTENT, (float)((x - 2) * TS), (y - 1) * TS + 15.f, 0.f});  // astride two tiles, a little way off to the north-west
                        block(x - 3, y - 1); block(x - 2, y - 1);
                    }
                }
                if (variant == 3) {
                    props.push_back({P_CRATE, (x + 3) * TS + 8.f, (y - 1) * TS + 15.f, 0.f});
                    block(x + 3, y - 1);
                    props.push_back({P_BARREL, (x + 3) * TS + 8.f, (y + 1) * TS + 15.f, 0.f});
                    block(x + 3, y + 1);
                }
                const int seat[3][2] = {{2, 0}, {0, 2}, {1, -2}};
                const int seats = variant == 2 ? 1 : (variant == 1 ? 2 : 3);  // an abandoned camp keeps one log, a hunter's camp two
                for (int si = 0; si < seats; si++) {
                    const int* s = seat[si];
                    props.push_back({P_SNOWLOG, (x + s[0]) * TS + 8.f, (y + s[1]) * TS + 14.f, 0.f});
                    block(x + s[0], y + s[1]);
                }
                decor.erase(std::remove_if(decor.begin(), decor.end(), [&](const Decor& d) { return fabsf(d.x - (x * TS + 8.f)) < 6.f * TS && fabsf(d.y - (y * TS + 8.f)) < 4.f * TS; }), decor.end());
                idx++;
            }
        }
        // ---- 5d. plateau tops. The tops are kept clear of everything while the plateaus are laid (they are walked end to end), so they would be empty rooms; this
        // gives them something, away from the edges where the hunter walks: stones in the bigger ones, a lone tree in the broad ones and, on the biggest, a
        // lookout (a cairn, and a camp: a lit fire with seats or a cold ring). Every choice is the tile hash, so nothing else on the map moves.
        if (plateaus) {
            platDep.assign((size_t)MW * MH, 0);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (plat[y][x] != 1) continue;
                    int d = 6;
                    for (int rr = 1; rr <= 5 && d == 6; rr++)
                        for (int dy = -rr; dy <= rr && d == 6; dy++)
                            for (int dx = -rr; dx <= rr; dx++) {
                                if (std::max(abs(dx), abs(dy)) != rr) continue;
                                if (!inMap(x + dx, y + dy) || plat[y + dy][x + dx] != 1) { d = rr; break; }
                            }
                    platDep[(size_t)y * MW + x] = (uint8_t)d;  // 1 = on the edge ... 6 = five tiles or more from it
                }
            std::vector<char> seenC((size_t)MW * MH, 0);
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (plat[y][x] != 1 || seenC[(size_t)y * MW + x]) continue;
                    std::vector<int> cells{y * MW + x};
                    seenC[(size_t)y * MW + x] = 1;
                    for (size_t h = 0; h < cells.size(); h++) {
                        const int px = cells[h] % MW, py = cells[h] / MW;
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& o : d4) {
                            const int nx = px + o[0], ny = py + o[1];
                            if (!inMap(nx, ny) || plat[ny][nx] != 1 || seenC[(size_t)ny * MW + nx]) continue;
                            seenC[(size_t)ny * MW + nx] = 1;
                            cells.push_back(ny * MW + nx);
                        }
                    }
                    platComps.push_back(cells);
                }
            auto setP = [&](int kind, int tx, int ty, float yoff, float ph) {
                props.push_back({kind, tx * TS + 8.f, ty * TS + yoff, ph});
                solid[ty][tx] = true;
                K(tx, ty) = 3;
            };
            for (const auto& cells : platComps) {
                const int A = (int)cells.size();
                const uint32_t cs = hash2(cells[0] % MW, cells[0] / MW, S + 8100u);  // per plateau, from its first tile
                struct C { int x, y; uint32_t h; };
                auto pick = [&](int dmin, int dmax, int want, int spacing, uint32_t salt) {
                    std::vector<C> cand, got;
                    for (int c : cells) {
                        const int d = platDep[c];
                        if (d >= dmin && d <= dmax && freeAt(c % MW, c / MW) && K(c % MW, c / MW) == 2) cand.push_back({c % MW, c / MW, hash2(c % MW, c / MW, S + salt)});
                    }
                    std::sort(cand.begin(), cand.end(), [](const C& a, const C& b) { return a.h < b.h; });
                    for (const C& c : cand) {
                        bool far = true;
                        for (const C& g : got) far = far && std::max(abs(g.x - c.x), abs(g.y - c.y)) >= spacing;
                        if (far) got.push_back(c);
                        if ((int)got.size() >= want) break;
                    }
                    return got;
                };
                std::vector<std::pair<int, int>> cairnsHere;  // so a tree never stands in front of a cairn
                // the lookout comes first, on the deepest ground of the biggest plateaus: a cairn at the centre-back, and a camp in front of it
                if (A >= 240) {
                    C best{-1, -1, 0};
                    int bd = 0;
                    for (int c : cells) {
                        const int x = c % MW, y = c / MW, d = platDep[c];
                        if (d < 4) continue;
                        const uint32_t h = hash2(x, y, S + 8110u);
                        if (d > bd || (d == bd && h > best.h)) bd = d, best = {x, y, h};
                    }
                    if (best.x >= 0) {
                        const int x = best.x, y = best.y;
                        bool roomy = true;  // a 7 x 5 patch of free top
                        for (int dy = -2; dy <= 2 && roomy; dy++)
                            for (int dx = -3; dx <= 3; dx++)
                                if (!freeAt(x + dx, y + dy) || plat[y + dy][x + dx] != 1) { roomy = false; break; }
                        if (roomy) {
                            setP(P_CAIRN, x, y - 2, 15.f, 0.f);
                            cairnsHere.push_back({x, y - 2});
                            const bool lit = (cs >> 3 & 3u) != 0;  // three in four are lit
                            if (lit) {
                                props.push_back({P_SNOWCAMPFIRE, x * TS + 8.f, y * TS + 13.f, (float)(cs & 7u)});
                                solid[y][x] = true; K(x, y) = 3;
                                lanterns.push_back({x * TS + 8.f, y * TS + 5.f, 1.3f});
                                setP(P_SNOWLOG, x + 2, y, 14.f, 0.f);
                                setP(P_SNOWLOG, x - 1, y + 2, 14.f, 0.f);
                            } else {
                                props.push_back({P_SNOWASH, x * TS + 8.f, y * TS + 13.f, 0.f});
                                solid[y][x] = true; K(x, y) = 3;
                                setP(P_SNOWLOG, x + 2, y + 1, 14.f, 0.f);
                            }
                        }
                    }
                } else if (A >= 130) {  // a smaller plateau gets a cairn alone, if there is deep enough ground
                    auto c = pick(3, 6, 1, 4, 8120u);
                    if (!c.empty() && (cs & 3u) != 0) setP(P_CAIRN, c[0].x, c[0].y, 15.f, 0.f), cairnsHere.push_back({c[0].x, c[0].y});
                }
                if (A >= 90) {  // stones on the middle ground, in twos and threes
                    const int groups = std::min(4, A / 90);
                    for (const C& c : pick(2, 4, groups, 7, 8130u)) {
                        setP(P_SNOWROCK, c.x, c.y, 14.f, 0.f);
                        if (platDep[(size_t)c.y * MW + c.x] >= 3) {
                            const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                            const uint32_t h = hash2(c.x, c.y, S + 8131u);
                            for (int k = 0; k < 2; k++) {
                                const int* o = nb[(h >> (k * 3) & 3u)];
                                if ((h >> (8 + k) & 1u) == 0) continue;
                                const int nx = c.x + o[0], ny = c.y + o[1];
                                if (freeAt(nx, ny) && plat[ny][nx] == 1 && platDep[(size_t)ny * MW + nx] >= 3) setP(P_SNOWROCK, nx, ny, 14.f, 0.f);
                            }
                        }
                    }
                }
                if (A >= 140) {  // a lone tree on broad ground, never more than three, a few tiles from anything
                    const int trees = std::min(3, A / 140);
                    for (const C& c : pick(3, 6, trees, 8, 8140u)) {
                        bool nearCairn = false;
                        for (auto& cr : cairnsHere) nearCairn = nearCairn || std::max(abs(cr.first - c.x), abs(cr.second - c.y)) < 4;
                        if (nearCairn) continue;
                        setP((hash2(c.x, c.y, S + 8141u) & 255u) < 180u ? P_SNOWPINE : P_BARETREE, c.x, c.y, 15.f, (hash2(c.x, c.y, S + 8142u) & 0xFFFFu) / 65535.f * 6.28f);
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------ 5d. ice spikes (snowfield)
    // Clusters of ice spikes grow where the ground is coldest: along the shores of the frozen lakes and ponds, in the rocky outcrops and, thickest and
    // tallest, in a wide ring round the Frozen Fortress. The map is cut into 12 x 12 tile cells; a cell may hold one cluster of three to five spikes
    // round a centre (the biggest spike at the middle, the others a size or two smaller). Every choice is the tile hash, so no random number is drawn
    // and nothing else on the map moves. A spike blocks its own tile; trails, plazas, landmark yards, plateaus and anything already standing are left alone,
    // and the reachability pass (worldfix) may still remove one that closes a way.
    if (map == B_SNOW && sv2) {
        auto free1 = [&](int x, int y) {
            return inMap(x, y) && !inRing(x, y) && x > 5 && y > 5 && x < MW - 6 && y < MH - 6 && plat[y][x] == 0 && K(x, y) == 0 && !solid[y][x] && (tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP);
        };
        auto nearTrail = [&](int x, int y) {
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (inMap(x + dx, y + dy) && K(x + dx, y + dy) == 1) return true;
            return false;
        };
        for (int cyc = 0; cyc < MH / 12; cyc++)
            for (int cxc = 0; cxc < MW / 12; cxc++) {
                const uint32_t h = hash2(cxc, cyc, S + 9101u);
                const int cx = cxc * 12 + 2 + (int)(h % 8u), cy = cyc * 12 + 2 + (int)(h / 8u % 8u);
                if (!inMap(cx, cy)) continue;
                bool shore = false;  // frozen water within four tiles
                for (int dy = -4; dy <= 4 && !shore; dy++)
                    for (int dx = -4; dx <= 4 && !shore; dx++) shore = inMap(cx + dx, cy + dy) && tile[cy + dy][cx + dx] == T_ICE;
                const float fd = hypotf((float)(cx - fortTx), (float)(cy - fortTy));
                const bool fort = fd > 15.f && fd < 36.f;
                const float rock = snowZone(cx, cy).rock;
                float chance = 0.05f;  // a lone cluster in the open
                int base = 0;          // the size of the biggest spike (0-4) is base + a roll
                if (fort) chance = 0.55f, base = 2;
                else if (shore) chance = 0.5f, base = 1;
                else if (rock > 0.55f) chance = 0.28f, base = 1;
                if ((h >> 8 & 1023u) / 1023.f >= chance) continue;
                const int big = std::min(4, base + (int)(h >> 18 & 3u) % (fort ? 3 : 3));
                const int n = 3 + (int)(h >> 22 & 3u) % 3;
                for (int k = 0; k < n; k++) {
                    const uint32_t g = hash2(cx * 7 + k, cy * 5 - k, S + 9102u);
                    const int x = cx + (k == 0 ? 0 : (int)(g % 7u) - 3), y = cy + (k == 0 ? 0 : (int)(g / 7u % 5u) - 2);
                    if (!free1(x, y) || nearTrail(x, y)) continue;
                    const int stage = k == 0 ? big : std::max(0, big - 1 - (int)(g >> 12 & 1u) - (k > 2 ? 1 : 0));
                    const int look = (int)(g >> 16 & 1u);
                    props.push_back({P_ICESPIKE, x * TS + 8.f, y * TS + 14.f, (float)(stage + ICE_SPIKE_STAGES * look)});
                    solid[y][x] = true;
                }
            }
    }

    // ------------------------------------------------------------ 5d. abandoned camps (desert, swamp, mountain): a cold fire and a fallen tent on
    // open ground, four to a map (the snowfield has its own campsites above). One at most in each of six regions, two of the six left out (dealt out
    // by the seed), on the clearest ground that is far from the hub and the landmarks, preferring a spot with a trail within a few tiles. The fire is
    // lit by walking up to it (game_logic.cpp); until then it is only a ring of cold logs.
    if (map == B_DESERT || map == B_SWAMP || map == B_MOUNTAIN) {
        std::vector<char> held((size_t)MW * MH, 0);  // tiles held only by a tree trunk: a camp may clear those away, it makes a clearing
        for (const Prop& p : props)
            if (isTreeKind(p.kind)) held[(size_t)((int)(p.y / TS)) * MW + (int)(p.x / TS)] = 1;
        auto groundOk = [&](int t) {
            switch (map) {
                case B_DESERT: return t == T_SAND;
                case B_SWAMP: return t == T_MUD || t == T_MURK || t == T_DIRT;
                default: return t == T_GRASS || t == T_DARK || t == T_DIRT || t == T_STONE;
            }
        };
        auto openAt = [&](int x, int y) {
            if (!inMap(x, y) || inRing(x, y) || !groundOk(tile[y][x])) return false;
            return solid[y][x] ? (held[(size_t)y * MW + x] && K(x, y) != 1 && K(x, y) != 2) : K(x, y) == 0;
        };
        auto nearLandmark = [&](int x, int y) {
            if (abs(MD.hubTx - x) < 26 && abs(MD.hubTy - y) < 22) return true;
            for (const Landmark& l : landmarks)
                if (abs((int)(l.x / TS) - x) < 26 && abs((int)(l.y / TS) - y) < 22) return true;
            return false;
        };
        std::vector<std::pair<int, int>> sites;
        for (int ry = 0; ry < 2; ry++)
            for (int rx = 0; rx < 3; rx++) {
                if ((rx + 3 * ry + (int)(S % 3u)) % 3 == 0) continue;
                float best = -1.f; int bx = -1, by = -1;
                for (int t = 0; t < 200; t++) {
                    const int x = rx * 80 + 14 + (int)(hash2(rx * 97 + t, ry, S + 7101u) % 52u), y = ry * 84 + 14 + (int)(hash2(rx * 97 + t, ry, S + 7102u) % 56u);
                    bool ok = !nearLandmark(x, y);
                    int trees = 0;
                    for (int dy = -3; dy <= 2 && ok; dy++)
                        for (int dx = -4; dx <= 3 && ok; dx++) { ok = openAt(x + dx, y + dy); trees += ok && solid[y + dy][x + dx]; }
                    if (!ok || trees > 6) continue;
                    float sc = (hash2(x, y, S + 7103u) & 255u) / 1024.f;
                    for (int dy = -8; dy <= 8; dy += 2)
                        for (int dx = -8; dx <= 8; dx += 2)
                            if (inMap(x + dx, y + dy) && K(x + dx, y + dy) == 1) { sc += 0.35f; dy = 9; break; }
                    if (sc > best) best = sc, bx = x, by = y;
                }
                if (bx >= 0) sites.push_back({bx, by});
            }
        for (const auto& c : sites) {
            const int x = c.first, y = c.second;
            // the clearing: every tree trunk standing in the camp's box goes
            props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) {
                if (!isTreeKind(p.kind)) return false;
                const int ptx = (int)(p.x / TS), pty = (int)(p.y / TS);
                if (ptx < x - 4 || ptx > x + 3 || pty < y - 3 || pty > y + 4) return false;
                if (solid[pty][ptx]) { solid[pty][ptx] = false; if (K(ptx, pty) == 3) K(ptx, pty) = 0; }
                return true;
            }), props.end());
            auto block = [&](int tx, int ty) { solid[ty][tx] = true; K(tx, ty) = 3; };
            props.push_back({P_CAMPFIRE, x * TS + 8.f, y * TS + 13.f, (float)camps.size()});
            camps.push_back({x * TS + 8.f, y * TS + 13.f, false});
            block(x, y);
            // astride two tiles, a little way off to the north-west: the tent still standing (ph 1) or come down (ph 0), dealt out so neighbours differ
            props.push_back({P_CAMPTENT, (float)((x - 2) * TS), (y - 1) * TS + 15.f, (float)(((int)camps.size() - 1 + (int)(S & 1u)) & 1)});
            block(x - 3, y - 1); block(x - 2, y - 1);
            decor.erase(std::remove_if(decor.begin(), decor.end(), [&](const Decor& d) { return fabsf(d.x - (x * TS + 8.f)) < 5.f * TS && fabsf(d.y - (y * TS + 8.f)) < 3.5f * TS; }), decor.end());
        }
    }

    // ------------------------------------------------------------ 6. the map's edge wall 
    for (int ty = 0; ty < MH; ty++)
            for (int tx = 0; tx < MW; tx++) {
                if (!inRing(tx, ty) || K(tx, ty) == 1) continue;  // the gate gap stays open
                solid[ty][tx] = true;
                if (!r.chance(0.8f)) continue;
                float px = tx * TS + 8.f + r.range(-2, 2), py = ty * TS + 15.f, ph = r.f() * 6.28f;
                switch (map) {
                    case B_DESERT: props.push_back({r.chance(0.5f) ? P_SANDROCK0 : P_SANDROCK1, px, py, ph}); break;
                    case B_SWAMP: props.push_back({r.chance(0.5f) ? P_DEADTREE0 : P_DEADTREE1, px, py, ph}); break;
                    case B_SNOW: props.push_back({P_SNOWPINE, px, py, ph}); break;
                    case B_HOME: props.push_back({r.chance(0.6f) ? P_PINE : P_OAK0, px, py, ph}); break;
                    default: props.push_back({r.chance(0.6f) ? P_BOULDER : P_PINE, px, py, ph}); break;
                }
            }

    // ------------------------------------------------------------ 7. resource nodes
    auto nearCliff = [&](int tx, int ty, int rad) {
        for (int y = ty - rad; y <= ty + rad; y++)
            for (int x = tx - rad; x <= tx + rad; x++)
                if (inMap(x, y) && tile[y][x] == T_CLIFF) return true;
        return false;
    };
    auto passable = [&](int tx, int ty) { return inMap(tx, ty) && !solid[ty][tx] && !tileSolid(tile[ty][tx]); };
    auto nodeFree = [&](int tx, int ty) {
        if (inRing(tx, ty) || K(tx, ty) != 0 || tile[ty][tx] == T_SHALLOW) return false;
        return passable(tx, ty) && passable(tx + 1, ty) && passable(tx - 1, ty) && passable(tx, ty + 1) && passable(tx, ty - 1);
    };
    auto farFromNodes = [&](float x, float y, float minD) {
        for (auto& n : nodes)
            if (hypotf(n.x - x, n.y - y) < minD) return false;
        return true;
    };
    // a solid vein needs open ground on every side, or a pocket of cliff can wall a player out of it
    auto openAround = [&](int tx, int ty) {
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                int x = tx + dx, y = ty + dy;
                if (x < 0 || y < 0 || x >= MW || y >= MH || tile[y][x] == T_CLIFF || solid[y][x]) return false;
            }
        return true;
    };
    auto scatter = [&](int kind, int patches, const std::function<bool(int, int)>& ok, float spacing = 6.f) {
        for (int p = 0; p < patches; p++)
            for (int att = 0; att < 4000; att++) {
                int tx = r.irange(3, MW - 4), ty = r.irange(3, MH - 4);
                if (!nodeFree(tx, ty) || !ok(tx, ty)) continue;
                float px = tx * TS + 8.f, py = ty * TS + 12.f;
                if (!farFromNodes(px, py, spacing * TS)) continue;
                int n = r.irange(1, 3);
                for (int i = 0; i < n; i++) {
                    int ntx = tx + (i == 0 ? 0 : r.irange(-1, 1)), nty = ty + (i == 0 ? 0 : r.irange(-1, 1));
                    if (!nodeFree(ntx, nty) || !ok(ntx, nty)) continue;
                    float nx = ntx * TS + 8.f + r.range(-3, 3), ny = nty * TS + 12.f + r.range(-1, 2);
                    if (!farFromNodes(nx, ny, 10.f)) continue;
                    nodes.push_back({kind, nx, ny, r.f() * 6.28f});
                    if (kind == RN_CACTUS || kind == RN_ORE || kind == RN_COPPER || kind == RN_GOLD) solid[nty][ntx] = true;  // rocks and cacti block the way
                }
                break;
            }
    };
    // patch counts are the original biome's, scaled to the size of one map; rarer things are sparser and need better tools
    if (map == B_DESERT && dv2) {
        // the zones decide where each resource is found: cactus on the flats and washes, herbs in the washes and on the flats, drywood in the washes and
        // on the dune seas' edge (what the wind has left), copper in the badlands (on the bare rock or on the scree beside it)
        scatter(RN_CACTUS, 32, [&](int x, int y) {
            const DesZ z = desertZone(x, y);
            if ((tile[y][x] != T_SAND && tile[y][x] != T_DUNE) || z.flat + z.wash <= 0.55f) return false;
            const DesStand st = desertStand(x, y, z);
            return (st.type == 0 && st.core > 0.25f) || z.wash > 0.6f;  // the harvestable cacti grow in the groves and along the washes
        });
        scatter(RN_DESERT_HERB, 28, [&](int x, int y) { const DesZ z = desertZone(x, y); return (tile[y][x] == T_SAND || tile[y][x] == T_STONE) && z.wash + 0.5f * z.flat > 0.35f; });
        scatter(RN_DRYWOOD, 28, [&](int x, int y) { const DesZ z = desertZone(x, y); return (tile[y][x] == T_SAND || tile[y][x] == T_DUNE) && z.wash + 0.6f * z.dune > 0.4f; }, 5.f);
        scatter(RN_COPPER, 22, [&](int x, int y) {
            if (tile[y][x] != T_SAND && tile[y][x] != T_STONE) return false;
            if (desertZone(x, y).rock <= 0.35f) return false;
            for (int dy = -4; dy <= 4; dy++)  // beside bare rock: it is an outcrop's ore, not a nugget in the open sand
                for (int dx = -4; dx <= 4; dx++)
                    if (inMap(x + dx, y + dy) && tile[y + dy][x + dx] == T_STONE) return true;
            return false;
        });
        // copper up on the mesas: the broader the top, the more (one from 80 tiles, two from 200, three from 400), on the middle ground (the tile hash only decides which)
        for (const auto& cells : mesaComps) {
            const int want = (int)cells.size() >= 400 ? 3 : (int)cells.size() >= 200 ? 2 : (int)cells.size() >= 80 ? 1 : 0;
            struct C { int x, y; uint32_t h; };
            std::vector<C> cand;
            for (int c : cells) {
                const int x = c % MW, y = c / MW;
                if (mesaDep[c] >= 2 && mesaDep[c] <= 4 && !solid[y][x] && K(x, y) == 2 && !tileSolid(tile[y][x])) cand.push_back({x, y, hash2(x, y, S + 8160u)});
            }
            std::sort(cand.begin(), cand.end(), [](const C& a, const C& b) { return a.h < b.h; });
            int made = 0;
            for (const C& c : cand) {
                if (made >= want) break;
                const float nx = c.x * TS + 8.f, ny = c.y * TS + 12.f;
                if (!farFromNodes(nx, ny, 6.f * TS)) continue;
                nodes.push_back({RN_COPPER, nx, ny, (c.h & 0xFFFFu) / 65535.f * 6.28f});
                solid[c.y][c.x] = true;
                made++;
            }
        }
        // what grows and lies on the mesa tops (kept bare while they were laid): scrub rooted in the cracks, tufts, loose pebbles and now and then a bleached skull,
        // and on the broad ones a lookout ruin, four column stumps and a broken back wall round a patch of floor, left by whoever once watched the road from up
        // there. The scatter is the tile hash (no random numbers), so nothing else on the map moves; the ruin keeps one clear tile all round, inside the top.
        for (const auto& cells : mesaComps) {
            for (int c : cells) {
                const int x = c % MW, y = c / MW;
                if (mesaDep[c] < 2 || solid[y][x]) continue;
                const float u = (float)(hash2(x, y, S + 8301u) & 0xFFFFu) / 65535.f;
                if (u >= 0.034f) continue;
                const uint32_t h2 = hash2(x, y, S + 8303u);
                const int kind = u < 0.013f ? D_SANDTUFT : u < 0.022f ? D_DRYBUSH : u < 0.030f ? D_PEBBLES : (mesaDep[c] >= 3 ? D_SKULL : D_PEBBLES);
                decor.push_back({kind, x * TS + 4.f + (float)(h2 & 7u), y * TS + 5.f + (float)((h2 >> 8) & 7u), (float)(h2 >> 16) / 65535.f * 6.28f});
            }
            if ((int)cells.size() >= 200 && (hash2(cells[0] % MW, cells[0] / MW, S + 8331u) & 255u) < 180u) {
                // a rain pool: a hollow in the slickrock where the last storm still stands, two or three tiles of clear shallow water (wade, a little slower) with a
                // wet bank and a few green tufts round it. Well inside the top (every tile within three of the pool is top, free and bare).
                struct Pool { int x, y; uint32_t h; };
                std::vector<Pool> pools;
                for (int c : cells) {
                    const int x = c % MW, y = c / MW;
                    if (mesaDep[c] < 3) continue;
                    bool ok = true;
                    for (int dy = -3; dy <= 4 && ok; dy++)
                        for (int dx = -3; dx <= 4 && ok; dx++) ok = inMap(x + dx, y + dy) && plat[y + dy][x + dx] == 1 && !solid[y + dy][x + dx] && K(x + dx, y + dy) == 2 && tile[y + dy][x + dx] == T_SAND;
                    if (ok) pools.push_back({x, y, hash2(x, y, S + 8333u)});
                }
                if (!pools.empty()) {
                    const Pool pl = *std::min_element(pools.begin(), pools.end(), [](const Pool& a, const Pool& b) { return a.h < b.h; });
                    std::vector<std::pair<int, int>> pt2 = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
                    {  // three to five tiles: drop one corner of the 2x2, or add one tile on a side (never a block)
                        static const int EX[4][2] = {{-1, 0}, {2, 1}, {0, 2}, {1, -1}};
                        const uint32_t m = (pl.h >> 4) % 6u;
                        if (m == 0u) pt2.pop_back();
                        else if (m <= 4u) pt2.push_back({EX[m - 1][0], EX[m - 1][1]});
                    }
                    for (const auto& o : pt2) tile[pl.y + o.second][pl.x + o.first] = T_SHALLOW;
                    decor.erase(std::remove_if(decor.begin(), decor.end(), [&](const Decor& d) { return fabsf(d.x - (pl.x * TS + TS)) < 3.5f * TS && fabsf(d.y - (pl.y * TS + TS)) < 3.5f * TS; }), decor.end());
                    for (int i = 0; i < 4; i++) {
                        const uint32_t h3 = hash2(pl.x, pl.y, S + 8340u + (uint32_t)i);
                        const float a = (float)(h3 & 255u) / 255.f * 6.2832f;
                        const float rx = pl.x * TS + TS + cosf(a) * (2.0f * TS + (float)((h3 >> 8) & 7u)), ry = pl.y * TS + TS + sinf(a) * (1.6f * TS + (float)((h3 >> 12) & 7u));
                        const int tx = (int)(rx / TS), ty = (int)(ry / TS);
                        if (inMap(tx, ty) && tile[ty][tx] == T_SAND && plat[ty][tx] == 1) decor.push_back({i < 3 ? D_SANDTUFT : D_PEBBLES, rx, ry, (float)(h3 >> 16) / 65535.f * 6.28f});
                    }
                }
            }
            if ((int)cells.size() < 150) continue;
            struct Site { int x, y, dep; uint32_t h; };
            std::vector<Site> sites;
            for (int c : cells) {
                const int x = c % MW, y = c / MW;
                if (mesaDep[c] < 4) continue;
                bool ok = true;
                for (int dy = -3; dy <= 2 && ok; dy++)
                    for (int dx = -3; dx <= 3 && ok; dx++) ok = inMap(x + dx, y + dy) && plat[y + dy][x + dx] == 1 && !solid[y + dy][x + dx] && K(x + dx, y + dy) == 2 && tile[y + dy][x + dx] == T_SAND;
                if (ok) sites.push_back({x, y, mesaDep[c], hash2(x, y, S + 8311u)});
            }
            if (sites.empty()) continue;
            const Site st = *std::min_element(sites.begin(), sites.end(), [](const Site& a, const Site& b) { return a.dep != b.dep ? a.dep > b.dep : a.h < b.h; });
            auto stand = [&](int kind, int tx, int ty) {
                props.push_back({kind, tx * TS + 8.f, ty * TS + 15.f, (float)(hash2(tx, ty, S + 8313u) & 0xFFFFu) / 65535.f * 6.28f});
                solid[ty][tx] = true;
                K(tx, ty) = 3;
            };
            stand(P_COLUMN, st.x - 2, st.y - 2);
            stand(P_COLUMN, st.x + 2, st.y - 2);
            if (st.h & 1u) stand(P_COLUMN, st.x - 2, st.y + 1);
            if (st.h & 2u) stand(P_COLUMN, st.x + 2, st.y + 1);
            stand(P_RUINWALL, st.x, st.y - 2);  // (the wall sprite is three tiles wide: one prop, three blocked tiles)
            for (int i = -1; i <= 1; i += 2) { solid[st.y - 2][st.x + i] = true; K(st.x + i, st.y - 2) = 3; }
            for (int i = 0; i < 3; i++) {
                const uint32_t h3 = hash2(st.x, st.y, S + 8320u + (uint32_t)i);
                decor.push_back({i == 0 ? D_SKULL : D_PEBBLES, (st.x - 1) * TS + 4.f + (float)(h3 & 31u), st.y * TS + 4.f + (float)((h3 >> 8) % 12u), (float)(h3 >> 16) / 65535.f * 6.28f});
            }
        }
    } else if (map == B_DESERT) {
        scatter(RN_CACTUS, 32, [&](int x, int y) { return tile[y][x] == T_SAND || tile[y][x] == T_DUNE; });
        scatter(RN_DESERT_HERB, 28, [&](int x, int y) { return tile[y][x] == T_SAND || tile[y][x] == T_STONE; });
        scatter(RN_DRYWOOD, 28, [&](int x, int y) { return tile[y][x] == T_SAND || tile[y][x] == T_DUNE; }, 5.f);
        scatter(RN_COPPER, 22, [&](int x, int y) { return tile[y][x] == T_SAND || tile[y][x] == T_STONE; });
    } else if (map == B_SWAMP) {
        scatter(RN_REED, 32, [&](int x, int y) { return tile[y][x] == T_MURK || tile[y][x] == T_MUD; });
        scatter(RN_BOGWORT, 28, [&](int x, int y) { return tile[y][x] == T_MUD || tile[y][x] == T_DARK; });
        scatter(RN_NIGHTSHADE, 22, [&](int x, int y) { return tile[y][x] == T_MUD || tile[y][x] == T_DARK; }, 5.f);
        scatter(RN_AMBER, 12, [&](int x, int y) { return tile[y][x] == T_MUD; }, 12.f);
    } else if (map == B_SNOW) {
        scatter(RN_FROSTBLOOM, 44, [&](int x, int y) { return tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP; });
        scatter(RN_ORE, 14, [&](int x, int y) { return tile[y][x] == T_SNOW || tile[y][x] == T_SNOWP; }, 10.f);
        // frostbloom up on the plateaus: the broader the top, the more (one from 90 tiles, two from 240), on the middle ground; the tile hash only
        for (const auto& cells : platComps) {
            const int want = (int)cells.size() >= 240 ? 2 : (int)cells.size() >= 90 ? 1 : 0;
            struct C { int x, y; uint32_t h; };
            std::vector<C> cand;
            for (int c : cells) {
                const int x = c % MW, y = c / MW;
                if (platDep[c] >= 2 && platDep[c] <= 4 && !solid[y][x] && K(x, y) == 2 && !tileSolid(tile[y][x])) cand.push_back({x, y, hash2(x, y, S + 8150u)});
            }
            std::sort(cand.begin(), cand.end(), [](const C& a, const C& b) { return a.h < b.h; });
            int made = 0;
            for (const C& c : cand) {
                if (made >= want) break;
                const float nx = c.x * TS + 8.f, ny = c.y * TS + 12.f;
                if (!farFromNodes(nx, ny, 6.f * TS)) continue;
                nodes.push_back({RN_FROSTBLOOM, nx, ny, (c.h & 0xFFFFu) / 65535.f * 6.28f});
                made++;
            }
        }
    } else if (map == B_MOUNTAIN) {
        scatter(RN_ALPINE_HERB, 28, [&](int x, int y) { return tile[y][x] != T_CLIFF; });
        scatter(RN_ORE, 36, [&](int x, int y) { return tile[y][x] == T_STONE && nearCliff(x, y, 2); });
        scatter(RN_COPPER, 24, [&](int x, int y) { return tile[y][x] == T_STONE; }, 5.f);
        scatter(RN_GOLD, 12, [&](int x, int y) { return tile[y][x] == T_STONE && nearCliff(x, y, 4) && openAround(x, y); }, 7.f);
    }

    // ---- the home forest: herbs, mushrooms, fallen branches and flax. Placed with their own random stream after everything else,
    // so the original home map (terrain, trees, rocks, decor) is exactly what it always was.
    if (home) {
        Rng hr(seed * 104729u + 31u);
        // ---- the glades' features (the clearings themselves are carved in the terrain and tree passes above)
        {
            Rng gf(seed * 7919u + 88u);
            auto gFree = [&](int x, int y) {
                return inMap(x, y) && !inRing(x, y) && (K(x, y) == 0 || K(x, y) == 2) && !solid[y][x] && !tileSolid(tile[y][x]) && tile[y][x] != T_DIRT && tile[y][x] != T_SHALLOW && gladeQ(x, y) < 0.85f;
            };
            // the free tile nearest a glade's middle (a trail may cross it)
            auto gSpot = [&](const Glade& g, int& ox, int& oy) {
                const int cx = (int)lroundf(g.cx), cy = (int)lroundf(g.cy);
                for (int rad = 0; rad <= 3; rad++)
                    for (int dy = -rad; dy <= rad; dy++)
                        for (int dx = -rad; dx <= rad; dx++)
                            if ((abs(dx) == rad || abs(dy) == rad) && gFree(cx + dx, cy + dy)) { ox = cx + dx; oy = cy + dy; return true; }
                return false;
            };
            // a node near (cx, cy) tiles, within `rad` tiles, on a free tile
            auto gNode = [&](int kind, float cx, float cy, float rad) {
                for (int att = 0; att < 80; att++) {  // (the search widens a little each try: a brook may cover the middle of the clearing)
                    const float reach = rad + att * 0.06f;
                    const int tx = (int)lroundf(cx + gf.range(-reach, reach)), ty = (int)lroundf(cy + gf.range(-reach, reach));
                    if (!gFree(tx, ty) || !passable(tx, ty) || !passable(tx + 1, ty) || !passable(tx - 1, ty) || !passable(tx, ty + 1) || !passable(tx, ty - 1)) continue;  // (a trail's cleared margin is fine)
                    const float nx = tx * TS + 8.f + gf.range(-3, 3), ny = ty * TS + 12.f + gf.range(-1, 2);
                    if (!farFromNodes(nx, ny, 14.f)) continue;
                    nodes.push_back({kind, nx, ny, gf.f() * 6.28f});
                    return true;
                }
                return false;
            };
            // decor on a ring `rad` tiles round the middle, skipping tiles that are not open meadow
            auto gRing = [&](const Glade& g, int kind, int n, float rad) {
                for (int i = 0; i < n; i++) {
                    const float a = i * 6.2832f / n + gf.range(-0.2f, 0.2f);
                    const float px = (g.cx + cosf(a) * rad) * TS + 8.f, py = (g.cy + sinf(a) * rad * 0.8f) * TS + 10.f;
                    const int tx = (int)(px / TS), ty = (int)(py / TS);
                    if (inMap(tx, ty) && K(tx, ty) == 0 && !solid[ty][tx] && tile[ty][tx] != T_DIRT && tile[ty][tx] != T_SHALLOW && !tileSolid(tile[ty][tx])) addDecor(kind, px, py);
                }
            };
            for (const Glade& g : glades) {
                int ox, oy;
                switch (g.kind) {
                    case GL_OAK:  // one great old oak in the middle of the clearing
                        if (gSpot(g, ox, oy)) tileProp(P_OAK1, ox, oy);
                        break;
                    case GL_STONE:  // a rune stone (it glows at night) with a scatter of pebbles
                        if (gSpot(g, ox, oy)) addP(P_STANDING, ox, oy);
                        gRing(g, D_PEBBLES, 7, 1.7f);
                        break;
                    case GL_FUNGI:  // a fairy ring of mushrooms, with mushrooms to gather inside it
                        gRing(g, D_MUSHROOM, 11, 2.6f);
                        for (int i = 0; i < 3; i++) gNode(RN_MUSHROOM, g.cx, g.cy, 1.4f);
                        break;
                    case GL_HERBS:  // a herb patch
                        for (int i = 0; i < 4; i++) gNode(RN_HERB, g.cx, g.cy, 2.6f);
                        for (int i = 0; i < 2; i++) gNode(RN_FLAX, g.cx, g.cy, 3.f);
                        break;
                    case GL_CAMP: {  // a hunter's rest: a ring of stones where a fire once burned, a log on each side
                        gRing(g, D_PEBBLES, 9, 1.2f);
                        for (int side = -1; side <= 1; side += 2) {
                            const int tx = (int)lroundf(g.cx) + side * 3, ty = (int)lroundf(g.cy) + 1;
                            if (gFree(tx, ty)) {
                                props.push_back({P_LOG, tx * TS + 8.f, ty * TS + 14.f, 0});
                                solid[ty][tx] = true;
                            }
                        }
                        break;
                    }
                    default: break;  // GL_FLOWERS: the flowers themselves (the tree pass) are the feature
                }
            }
            // a flower field has herbs to gather among the flowers
            for (const FlowerField& f : fields)
                for (int i = 0, placed = 0; i < 90 && placed < 7; i++) {
                    const int tx = (int)lroundf(f.cx + gf.range(-f.rx, f.rx) * 0.8f), ty = (int)lroundf(f.cy + gf.range(-f.ry, f.ry) * 0.8f);
                    if (!inMap(tx, ty) || fieldQ(tx, ty) > 0.7f || inRing(tx, ty) || K(tx, ty) != 0 || solid[ty][tx] || tile[ty][tx] != T_GRASS) continue;
                    if (!passable(tx, ty) || !passable(tx + 1, ty) || !passable(tx - 1, ty) || !passable(tx, ty + 1) || !passable(tx, ty - 1)) continue;
                    const float nx = tx * TS + 8.f + gf.range(-3, 3), ny = ty * TS + 12.f + gf.range(-1, 2);
                    if (!farFromNodes(nx, ny, 16.f)) continue;
                    nodes.push_back({RN_HERB, nx, ny, gf.f() * 6.28f});
                    placed++;
                }
        }
        auto homeOk = [&](int tx, int ty) {
            const int cx = tx - COX, cy = ty - COY;
            if (cx < 4 || cy < 4 || cx >= CW - 4 || cy >= CH - 4 || K(tx, ty) != 0) return false;
            if (hypotf(cx - 44.f, (cy - 30.f) * 1.15f) < 11.f) return false;  // the village plaza stays clear
            return passable(tx, ty) && passable(tx + 1, ty) && passable(tx - 1, ty) && passable(tx, ty + 1) && passable(tx, ty - 1) && tile[ty][tx] != T_DIRT && tile[ty][tx] != T_SHALLOW;
        };
        auto homeScatter = [&](int kind, int count, const std::function<bool(int, int)>& ok) {
            int placed = 0;
            for (int att = 0; att < count * 60 && placed < count; att++) {
                int tx = hr.irange(COX + 4, COX + CW - 5), ty = hr.irange(COY + 4, COY + CH - 5);
                if (!homeOk(tx, ty) || !ok(tx, ty)) continue;
                float nx = tx * TS + 8.f + hr.range(-3, 3), ny = ty * TS + 12.f + hr.range(-1, 2);
                if (!farFromNodes(nx, ny, 3.f * TS)) continue;
                nodes.push_back({kind, nx, ny, hr.f() * 6.28f});
                placed++;
            }
        };
        homeScatter(RN_HERB, 34, [&](int x, int y) { return tile[y][x] == T_GRASS || tile[y][x] == T_DARK; });
        homeScatter(RN_MUSHROOM, 26, [&](int x, int y) { return tile[y][x] == T_DARK; });
        homeScatter(RN_BRANCH, 36, [&](int x, int y) { return (tile[y][x] == T_GRASS || tile[y][x] == T_DARK) && nearTree(x * TS + 8.f, y * TS + 12.f, 40.f); });  // branches fall from trees
        homeScatter(RN_FLAX, 28, [&](int x, int y) { return tile[y][x] == T_GRASS; });
        // and the same plants through the home forest around the original area
        auto outer = [&](int x, int y) { return !inCore(x, y); };
        scatter(RN_HERB, 70, [&](int x, int y) { return outer(x, y) && (tile[y][x] == T_GRASS || tile[y][x] == T_DARK || tile[y][x] == T_MOSS || tile[y][x] == T_LEAF); }, 4.f);
        scatter(RN_MUSHROOM, 40, [&](int x, int y) { return outer(x, y) && (tile[y][x] == T_DARK || tile[y][x] == T_MOSS || tile[y][x] == T_ROOTS); }, 4.f);
        scatter(RN_BRANCH, 70, [&](int x, int y) { return outer(x, y) && tileGrassy(tile[y][x]) && nearTree(x * TS + 8.f, y * TS + 12.f, 40.f); }, 4.f);
        scatter(RN_FLAX, 50, [&](int x, int y) { return outer(x, y) && tile[y][x] == T_GRASS; }, 4.f);
        // ---- lake banks: a ring of trodden earth round every lake, one tile wide and ragged (a second tile here and there). Made after every tree,
        // plant and random choice above, so none of them depends on it; only forest floors turn into bank (paths, brooks and glades' meadows stay)
        // ---- lake depth as real tiles: round the shore the water is shallow (wade), one tile further in it is mid (wade, slow), and the rest stays
        // deep (T_WATER, solid). A brook or any dry tile counts as shore. The village area is left alone (the town is laid over it afterwards).
        {
            std::vector<std::pair<int, int>> shallow, mid;
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (tile[y][x] != T_WATER || inCore(x, y) || inRing(x, y)) continue;
                    int d = 3;
                    for (int dy = -2; dy <= 2; dy++)
                        for (int dx = -2; dx <= 2; dx++)
                            if (inMap(x + dx, y + dy) && tile[y + dy][x + dx] != T_WATER) d = std::min(d, std::max(std::abs(dx), std::abs(dy)));
                    if (d == 1) shallow.push_back({x, y});
                    else if (d == 2) mid.push_back({x, y});
                }
            for (auto& pt : shallow) tile[pt.second][pt.first] = T_LAKE_SHALLOW;
            for (auto& pt : mid) tile[pt.second][pt.first] = T_LAKE_MID;
        }
        {
            auto bankable = [](uint8_t t) { return t == T_GRASS || t == T_DARK || t == T_LEAF || t == T_NEEDLES || t == T_MOSS; };
            std::vector<std::pair<int, int>> todo;
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    if (!bankable(tile[y][x]) || inCore(x, y)) continue;
                    int dmin = 3;
                    for (int dy = -2; dy <= 2; dy++)
                        for (int dx = -2; dx <= 2; dx++)
                            if (inMap(x + dx, y + dy) && tileLake(tile[y + dy][x + dx])) dmin = std::min(dmin, std::max(std::abs(dx), std::abs(dy)));
                    if (dmin == 1 || (dmin == 2 && fbm(x * 0.4f, y * 0.4f, S + 9) < 0.47f)) todo.push_back({x, y});
                }
            for (auto& pt : todo) tile[pt.second][pt.first] = T_BANK;
        }
        generateTown();  // last: the town is laid over the middle of the original area
    }
}

// ------------------------------------------------------------------------------------------------------------------------------
// The central town (town.hpp). Laid over the middle of the original Wildwood area after everything else is generated, so the surrounding
// terrain, forest and resources are exactly as before: only the town's own rectangle is cleared (trees, rocks, plants and the old hut go),
// paved with streets and filled with the six buildings and their street furniture. Streets run to the plaza and join the old dirt paths.
inline bool World::inTown(float x, float y, float margin) const {
    return mapId == B_HOME && x >= (COX + TOWN_X0) * TS - margin && x < (COX + TOWN_X1) * TS + margin && y >= (COY + TOWN_Y0) * TS - margin &&
           y < (COY + TOWN_Y1) * TS + margin;
}

inline void World::generateTown() {
    const int X0 = COX + TOWN_X0, Y0 = COY + TOWN_Y0, X1 = COX + TOWN_X1, Y1 = COY + TOWN_Y1;  // map tiles, X1 / Y1 exclusive
    auto inRect = [&](float px, float py) { return px >= X0 * TS && px < X1 * TS && py > Y0 * TS && py <= Y1 * TS; };
    // 0. nothing gatherable in the town, beside it or on its four roads: no tree, rock, plant or ore to chop, mine or pick (the thick
    // forest around the town is ordinary forest)
    {
        const int M = 2;  // tiles of clearing around the rectangle
        auto zone = [&](float px, float py) {
            const int tx = (int)(px / TS) - COX, ty = (int)((py - 1.f) / TS) - COY;
            if (tx >= TOWN_X0 - M && tx < TOWN_X1 + M && ty >= TOWN_Y0 - M && ty < TOWN_Y1 + M) return true;  // the town and its margin
            if (ty >= 23 && ty <= 27 && ((tx >= 12 && tx < TOWN_X0) || (tx >= TOWN_X1 && tx < 76))) return true;        // west / east road
            if (tx >= 42 && tx <= 45 && ((ty >= 8 && ty < TOWN_Y0) || (ty >= TOWN_Y1 && ty < 52))) return true;         // north / south road
            return false;
        };
        auto gatherable = [](int kind) { return kind == P_OAK0 || kind == P_OAK1 || kind == P_PINE || kind == P_ROCK0 || kind == P_ROCK1 || kind == P_LOG; };
        for (size_t i = 0; i < props.size();) {
            if (gatherable(props[i].kind) && zone(props[i].x, props[i].y)) {
                solid[(int)((props[i].y - 1.f) / TS)][(int)(props[i].x / TS)] = false;
                props.erase(props.begin() + i);
            } else
                i++;
        }
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const ResNode& n) { return zone(n.x, n.y); }), nodes.end());
    }
    // 1. clear the rectangle: props (the campfire stays), decor, resource nodes, solid marks, water
    props.erase(std::remove_if(props.begin(), props.end(), [&](const Prop& p) { return p.kind != P_FIRE && inRect(p.x, p.y); }), props.end());
    decor.erase(std::remove_if(decor.begin(), decor.end(), [&](const Decor& d) { return inRect(d.x, d.y); }), decor.end());
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const ResNode& n) { return inRect(n.x, n.y); }), nodes.end());
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            solid[y][x] = false;
            if (tile[y][x] == T_WATER || tile[y][x] == T_DIRT) tile[y][x] = T_GRASS;
        }
    markSolidAt(fire.x, fire.y - 3);
    // The town is laid out on the axis x = 44 (the road through the middle) and mirrors about it. From north to south: the north fence (row 18),
    // the north row of buildings (rows 21-23), street A (24-26), the plaza with the market stalls (27-33), the south row (rows 35-37) with the
    // fountain court between its two buildings, street B (38-40), the south fence (42). West of the plaza is the portal garden, east of it the
    // yard (cart, trough, stacks); both are walled by hedges and fences and open towards the plaza.
    // 2. streets: two east-west streets of the same width in front of the building rows, a north-south road through the middle, the plaza, the court
    auto paved = [&](int cx0, int cy0, int cx1, int cy1) {  // core tile rectangle, inclusive
        for (int y = COY + cy0; y <= COY + cy1; y++)
            for (int x = COX + cx0; x <= COX + cx1; x++)
                if (x >= 2 && y >= 2 && x < MW - 2 && y < MH - 2 && tile[y][x] != T_WATER) tile[y][x] = T_COBBLE;
    };
    paved(TOWN_X0, 24, TOWN_X1 - 1, 26);   // street A, in front of the north row
    paved(TOWN_X0, 38, TOWN_X1 - 1, 40);   // street B, in front of the south row
    paved(43, TOWN_Y0, 44, TOWN_Y1 - 1);   // the road through the middle
    paved(40, 34, 47, 37);                 // the court between the flower shop and the salon (the fountain)
    paved(35, 27, 52, 31);                 // the plaza: five rows across, with a tongue of paving to the court (the roofs of the south row cover the rest)
    paved(39, 32, 48, 33);
    for (int c : {35, 52}) tile[COY + 27][COX + c] = T_GRASS;   // its top corners are cut off
    paved(33, 30, 34, 31);                 // the paths from the plaza into the portal garden (west) and the yard (east)
    paved(53, 30, 55, 31);
    paved(29, 30, 32, 31);                 // ... and on inside the garden, to the portal
    // the four old dirt paths run out of the town: pave their first stretch so they meet the streets
    for (int y = COY + 8; y < COY + TOWN_Y0; y++)
        for (int x = COX + 43; x <= COX + 44; x++) tile[y][x] = T_COBBLE;
    for (int y = COY + TOWN_Y1; y < COY + 52; y++)
        for (int x = COX + 43; x <= COX + 44; x++) tile[y][x] = T_COBBLE;
    for (int x = COX + 12; x < COX + TOWN_X0; x++)
        for (int y = COY + 24; y <= COY + 26; y++) tile[y][x] = T_COBBLE;
    for (int x = COX + TOWN_X1; x < COX + 76; x++)
        for (int y = COY + 24; y <= COY + 26; y++) tile[y][x] = T_COBBLE;
    // 3. the buildings
    for (int k = 0; k < BLD_COUNT; k++) {
        props.push_back({P_BLD0 + k, bldCenterX(k, COX), bldBaseY(k, COY), 0});
        for (int y = 0; y < BLD_H; y++)
            for (int x = 0; x < BLD_W; x++) solid[COY + BUILDINGS[k].cy + y][COX + BUILDINGS[k].cx + x] = true;
        // a lamp by every door, lit at night
        const float lx = bldCenterX(k, COX) + 34.f, ly = bldBaseY(k, COY) + 12.f;
        props.push_back({P_LAMP, lx, ly, 0});
        lanterns.push_back({lx, ly - 24.f, 0.8f});
    }
    // 4. street furniture and props
    auto at = [&](int cx, float cyf) { return V2((COX + cx) * (float)TS + 8.f, (COY + cyf) * (float)TS); };
    auto tp = [&](int id, int cx, int cyBottom) {  // a town prop (npcs/town_props_def.hpp): cx = the footprint's left tile, cyBottom = its bottom row (core tiles)
        const TownPropDef& d = townPropDef(id);
        const V2 a((COX + cx) * (float)TS + d.footW * TS * 0.5f, (COY + cyBottom + 0.95f) * (float)TS);
        props.push_back({d.shadow == 1 ? P_TPROP : d.shadow == 2 ? P_TPOLE : P_TBUNT, a.x, a.y, (float)id});
        for (int y = 0; y < d.footH; y++)
            for (int x = 0; x < d.footW; x++) solid[COY + cyBottom - y][COX + cx + x] = true;
        return a;
    };
    // lamps along both streets, every six tiles (nine across the road), each pair joined by bunting along street A
    static const int lampCx[6] = {27, 33, 39, 48, 54, 60};
    for (int cx : lampCx)
        for (float row : {27.f, 41.f}) {
            const V2 a = at(cx, row);
            props.push_back({P_LAMP, a.x, a.y - 2.f, 0});
            lanterns.push_back({a.x, a.y - 26.f, 0.75f});
        }
    for (int i = 0; i < 5; i++) {
        const int span = (lampCx[i + 1] - lampCx[i]) * TS;
        const float x0 = (COX + lampCx[i]) * (float)TS + 8.f, x1 = (COX + lampCx[i + 1]) * (float)TS + 8.f;
        props.push_back({P_TBUNT, (x0 + x1) * 0.5f, (COY + 27.f) * (float)TS - 2.f, (float)(span > 100 ? TP_BUNT144 : TP_BUNT96)});
    }
    // the fences behind the north row and along the south edge, with a gap and a pair of gate posts at each end of the road
    for (int cx = TOWN_X0; cx < TOWN_X1; cx++) {
        if (cx >= 42 && cx <= 45) continue;
        for (int cy : {18, 42}) {
            const V2 a = at(cx, cy + 0.9f);
            props.push_back({P_FENCE, a.x, a.y, 0});
            solid[COY + cy][COX + cx] = true;
        }
    }
    for (int cy : {18, 42})
        for (int cx : {42, 45}) {
            const V2 g = tp(TP_GATEPOST, cx, cy);
            lanterns.push_back({g.x, g.y - 30.f, 0.8f});
        }
    // the market: four stalls along the north side of the plaza (the road between them), the notice board at the yard's gate, the well at the plaza's south-west
    tp(TP_STALL2, 36, 29); tp(TP_STALL0, 40, 29); tp(TP_STALL1, 45, 29); tp(TP_STALL3, 49, 29);
    for (int cx : {36, 40, 45, 49}) {   // each stall hangs a lantern
        const V2 s = at(cx + 1, 29.95f);
        lanterns.push_back({s.x + 8.f, s.y - 30.f, 0.75f});
    }
    {
        const V2 nb = tp(TP_NOTICE, 53, 29);   // by the yard's gate
        lanterns.push_back({nb.x + 14.f, nb.y - 18.f, 0.7f});
        const V2 a = at(36, 32.9f);
        props.push_back({P_WELL, a.x + 8.f, a.y, 0});
        solid[COY + 32][COX + 36] = solid[COY + 32][COX + 37] = true;
    }
    // the campfire moves to the middle of the plaza, on the axis; two benches face it; two banners flank the road at the plaza's south end
    {
        const V2 nf((COX + 44) * (float)TS, (COY + 32.4f) * (float)TS);
        for (Prop& p : props) if (p.kind == P_FIRE) p.x = nf.x, p.y = nf.y;
        fire = nf;
        markSolidAt(fire.x, fire.y - 3);
        for (int cx : {41, 46}) {
            const V2 a = at(cx, 31.9f);
            props.push_back({P_BENCH, a.x + 4.f, a.y, 0});
            solid[COY + 31][COX + cx] = true;
        }
        tp(TP_FLAGPOLE, 39, 33); tp(TP_FLAGPOLE, 48, 33);   // in the gaps between the stalls, so the poles cross no stall front
    }
    // the fountain in the south court, a bench on each side of it
    tp(TP_FOUNTAIN, 43, 36);
    for (int cx : {41, 46}) {
        const V2 a = at(cx, 36.9f);
        props.push_back({P_BENCH, a.x + 4.f, a.y, 0});
        solid[COY + 36][COX + cx] = true;
    }
    // the portal garden: a hedge round it, the Homestead Portal, beds and a bench; the way in is on the plaza side
    {
        auto hedge = [&](int cx, int cy) { tp((cx + cy) % 3 == 0 ? TP_HEDGE1 : TP_HEDGE0, cx, cy); };
        for (int cx = 24; cx <= 33; cx++) { hedge(cx, 28); hedge(cx, 34); }
        for (int cy : {29, 30, 31, 32, 33}) hedge(24, cy);
        for (int cy : {29, 32, 33}) hedge(33, cy);
        const V2 a = at(27, 31.9f);
        props.push_back({P_HPORTAL, a.x, a.y, 0});
        for (int i = 0; i < 3; i++) solid[COY + 31][COX + 26 + i] = true;
        hportal = a;
        lanterns.push_back({a.x, a.y - 22.f, 0.9f});
        tp(TP_BED, 26, 29); tp(TP_BED, 30, 29); tp(TP_BED, 26, 33); tp(TP_BED, 30, 33);
        const V2 b = at(31, 32.9f);
        props.push_back({P_BENCH, b.x + 4.f, b.y, 0});
        solid[COY + 32][COX + 31] = true;
    }
    // the yard: fences north and south, a hedge on the east, the cart, the trough and the crate stacks
    {
        for (int cx = 54; cx <= 63; cx++)
            for (int cy : {28, 34}) {
                const V2 a = at(cx, cy + 0.9f);
                props.push_back({P_FENCE, a.x, a.y, 0});
                solid[COY + cy][COX + cx] = true;
            }
        for (int cy = 29; cy <= 33; cy++) tp((63 + cy) % 3 == 0 ? TP_HEDGE1 : TP_HEDGE0, 63, cy);
        tp(TP_CART, 56, 31); tp(TP_TROUGH, 60, 31);
        tp(TP_STACK0, 56, 33); tp(TP_STACK1, 60, 33);
    }
    // planters along the south edge of street B
    const int planters[][2] = {{30, 41}, {36, 41}, {51, 41}, {57, 41}};
    for (auto& b : planters) {
        const V2 a = at(b[0], b[1] + 0.95f);
        props.push_back({P_PLANTER, a.x, a.y, 0});
        solid[COY + b[1]][COX + b[0]] = true;
    }
    {   // town signs where the streets leave the town
        const V2 w = at(TOWN_X0 - 1, 28.6f), e = at(TOWN_X1, 28.6f);
        props.push_back({P_SIGN, w.x, w.y, 0});
        props.push_back({P_SIGN, e.x, e.y, 0});
        markSolidAt(w.x, w.y - 2.f);
        markSolidAt(e.x, e.y - 2.f);
    }
    Rng tr(seed * 31337u + 4);
    const int trees[][2] = {{26, 36}, {30, 36}, {57, 36}, {61, 36}, {25, 41}, {62, 41}, {35, 19}, {52, 19}, {27, 19}, {60, 19}};
    for (auto& t : trees) {
        const V2 a = at(t[0], t[1] + 0.9f);
        props.push_back({tr.chance(0.5f) ? P_OAK0 : P_PINE, a.x, a.y, tr.f() * 6.28f});
        solid[COY + t[1]][COX + t[0]] = true;
    }
    // wild flowers on the open grass, and more in the portal garden (decor)
    for (int i = 0; i < 28; i++) {
        const int cx = 25 + (int)(tr.f() * 8), cy = 29 + (int)(tr.f() * 5);
        if (tile[COY + cy][COX + cx] == T_COBBLE || solid[COY + cy][COX + cx]) continue;
        decor.push_back({tr.irange(0, 2), (COX + cx) * (float)TS + tr.range(2, 14), (COY + cy) * (float)TS + tr.range(6, 15), tr.f() * 6.28f});
    }
    for (int i = 0; i < 40; i++) {
        const int cx = 24 + (int)(tr.f() * 40), cy = 27 + (int)(tr.f() * 14);
        if (tile[COY + cy][COX + cx] == T_COBBLE || solid[COY + cy][COX + cx]) continue;
        decor.push_back({tr.irange(0, 2), (COX + cx) * (float)TS + tr.range(2, 14), (COY + cy) * (float)TS + tr.range(6, 15), tr.f() * 6.28f});
    }
    // 5. where things are now: the hunter starts on the plaza, between the fire and the stalls; the old shop hut is gone (the General Store is a building)
    spawn = V2((COX + 43.5f) * TS, (COY + 30.6f) * TS);
    questGiver = V2((COX + ELDER_HOME_X) * TS, (COY + ELDER_HOME_Y) * TS);
    hut = keeper = V2(-99999.f, -99999.f);
    door = V2(bldDoorX(BLD_SHOP, COX), bldDoorY(BLD_SHOP, COY));
}

#include "farming/homestead_gen.hpp"

// Cypress knees (D_CYPKNEE0-2): the little woody cones that rise round a cypress's foot, in the water and on the bank. Runs after the trees have been thinned, so
// that no tree that is gone leaves its knees behind; every position is a hash of the tree's own spot (nothing random is used).
inline void World::spreadCypressKnees() {
    if (mapId != B_SWAMP) return;
    for (const Prop& p : props) {
        if (p.kind != P_CYPRESS0 && p.kind != P_CYPRESS1) continue;
        const unsigned h0 = hash2((int)p.x, (int)p.y, 0xC1B0u);
        const int n = (p.kind == P_CYPRESS0 ? 3 : 2) + (int)(h0 % 3u);  // 3-5 at a tall tree, 2-4 at a young one
        for (int i = 0; i < n; i++) {
            const unsigned h = hash2((int)p.x + i * 31, (int)p.y - i * 17, 0xC1B1u);
            const float side = (h & 1u) ? 1.f : -1.f;
            const float reach = (p.kind == P_CYPRESS0 ? 7.f : 5.f) + (float)((h >> 4) % 100u) * (p.kind == P_CYPRESS0 ? 0.12f : 0.09f);  // out from the trunk's foot
            const float kx = p.x + side * reach, ky = p.y + (float)((h >> 12) % 7u) - 2.f;  // mostly beside and a little in front of the trunk
            const int tx = (int)floorf(kx / TS), ty = (int)floorf(ky / TS);
            if (tx < 2 || ty < 2 || tx >= MW - 2 || ty >= MH - 2) continue;
            const uint8_t t = tile[ty][tx];
            if (t == T_DIRT || t == T_BOG || plank[ty][tx]) continue;  // not on the trails or the decks, nor out in the deep
            decor.push_back({D_CYPKNEE0 + (int)((h >> 20) % 3u), kx, ky, (float)((h >> 8) & 255u) / 255.f * 6.28f});
        }
    }
}

// Keeps trees (oaks, pines, snow spruces, dead and bare trees) from piling on top of each other. Runs once after a map is generated: walking the trees in order, a tree is
// dropped when its canopy would cover more than TREE_OVERLAP (a share, 0 to 1) of an already kept tree's canopy (tree_lime.hpp). Rocks, bushes and everything else are left alone. Nothing random is used, so the map stays the same every run.
inline void World::thinTrees() {
    struct T { float x, y, w, c; };  // c = height of the leafy part
    const float CELL = 64.f;
    const int gw = (int)((MW * TS) / CELL) + 2, gh = (int)((MH * TS) / CELL) + 2;
    std::vector<std::vector<T>> grid((size_t)gw * gh);
    std::vector<Prop> out;
    out.reserve(props.size());
    for (const Prop& p : props) {
        const bool tree = p.kind == P_OAK0 || p.kind == P_OAK1 || p.kind == P_PINE || p.kind == P_SNOWPINE || p.kind == P_DEADTREE0 ||
                          p.kind == P_DEADTREE1 || p.kind == P_BARETREE || p.kind == P_CYPRESS0 || p.kind == P_CYPRESS1;
        if (!tree) { out.push_back(p); continue; }
        const int tx = (int)(p.x / TS), ty = (int)(p.y / TS);
        float w = PINE_W, h = PINE_H;  // the size of the tree's sprite: how far its top reaches sideways and up
        if (p.kind == P_OAK0 || p.kind == P_OAK1) { const OakVar& v = OAK_VAR[oakVariantFor(tx, ty)]; w = (float)v.w; h = (float)v.h; }
        else if (p.kind == P_SNOWPINE) { w = SNOW_SPRUCE_W; h = SNOW_SPRUCE_H; }
        else if (p.kind == P_CYPRESS0 || p.kind == P_CYPRESS1) { w = cypress::dim(p.kind == P_CYPRESS0 ? 0 : 1).w * 0.88f; h = cypress::dim(p.kind == P_CYPRESS0 ? 0 : 1).h * 0.95f; }  // (the crown's core: the moss and the outer sprays may overlap)
        else if (p.kind != P_PINE) { w = DEAD_SPRUCE_W; h = DEAD_SPRUCE_H; }
        const T t{p.x, p.y, w, h * 0.7f};
        const int cx = (int)(p.x / CELL), cy = (int)(p.y / CELL);
        // the trees of the map's edge wall stay: they are walls, not forest
        const bool wall = tx < 2 || ty < 2 || tx >= MW - 2 || ty >= MH - 2;
        bool crowded = false;
        for (int gy = std::max(0, cy - 1); gy <= std::min(gh - 1, cy + 1) && !crowded; gy++)
            for (int gx = std::max(0, cx - 1); gx <= std::min(gw - 1, cx + 1) && !crowded; gx++)
                for (const T& o : grid[(size_t)gy * gw + gx]) {
                    // how far the two tops cover each other sideways and up/down (0 = not at all, 1 = fully)
                    const float ow = std::max(0.f, std::min(1.f, ((t.w + o.w) * 0.5f - std::fabs(t.x - o.x)) / std::min(t.w, o.w)));
                    const float oh = std::max(0.f, std::min(1.f, ((t.c + o.c) * 0.5f - std::fabs(t.y - o.y)) / std::min(t.c, o.c)));
                    // ow * oh is the share of the smaller top that is covered. A tree straight behind another (same sideways spot)
                    // covers a lot, so it must stand far back. A tree shifted to the side covers less, so it may stand closer:
                    // neighbours end up staggered in rows, like layers.
                    if (!wall && ow * oh > TREE_OVERLAP) { crowded = true; break; }
                }
        if (crowded) {
            // the tree is gone, so is its blocking tile
            if (tx >= 0 && ty >= 0 && tx < MW && ty < MH) solid[ty][tx] = false;
            continue;
        }
        grid[(size_t)cy * gw + cx].push_back(t);
        out.push_back(p);
    }
    props.swap(out);
}

// The pictures of the cacti and the ice spikes (width, height, and where the foot is): fitRocks needs them to keep these apart from the rocks and from each other.
// `wildwood --spritecheck` compares them with the real sprites and fails when they differ, so they cannot go stale unnoticed.
struct FootBox { int w, h, ax, ay; };
constexpr FootBox CACTUS_BOX[2] = {{24, 26, 12, 24}, {16, 16, 8, 14}};
constexpr FootBox ICESPIKE_BOX[ICE_SPIKE_STAGES] = {{19, 16, 9, 13}, {25, 21, 12, 18}, {29, 27, 14, 24}, {35, 34, 17, 31}, {39, 42, 19, 39}};
// ...and the resource nodes (the ores are rocks, 30 x 30; every plant is 18 x 18) and the decor that stands like an object (a bush, a stump, a desert rock, a skull, a buried rock)
inline FootBox nodeFoot(int kind) {
    const bool ore = kind == RN_ORE || kind == RN_COPPER || kind == RN_SILVER || kind == RN_GOLD || kind == RN_COAL || kind == RN_AMBER;
    return ore ? FootBox{30, 30, 15, 27} : FootBox{18, 18, 9, 16};
}
constexpr FootBox DESERT_ROCK_BOX[4] = {{21, 13, 10, 11}, {26, 17, 13, 15}, {21, 18, 10, 16}, {27, 22, 13, 20}};
// the ruins and markers that decor must keep clear of (their pictures: the ruin walls, columns, arches, standing stones, graves, cairns and logs)
inline bool propFoot(int kind, FootBox& f) {
    switch (kind) {
        case P_COLUMN: case P_STANDING: f = {16, 36, 8, 34}; return true;
        case P_RUINWALL: f = {52, 22, 26, 20}; return true;
        case P_ARCH: f = {56, 44, 28, 42}; return true;
        case P_GRAVE: f = {16, 20, 8, 18}; return true;
        case P_CAIRN: f = {18, 24, 9, 22}; return true;
        case P_LOG: f = {28, 12, 14, 10}; return true;
        case P_SNOWLOG: f = {20, 10, 10, 8}; return true;
        default: return false;
    }
}
// false for the decor that is ground cover (flowers, tufts, pebbles, tracks...): it is meant to overlap
inline bool decorFoot(int kind, int mapId, FootBox& f) {
    switch (kind) {
        case D_BUSH0: case D_BUSH1:
            if (kind == D_BUSH1 && (mapId == B_SNOW || mapId == B_MOUNTAIN)) f = {18, 14, 9, 12};
            else if (kind == D_BUSH1 && mapId == B_SWAMP) f = {24, 20, 12, 15};
            else f = {24, 19, 12, 16};
            return true;
        case D_DRYBUSH: f = {18, 14, 9, 12}; return true;
        case D_SKULL: f = {10, 8, 5, 6}; return true;
        case D_DROCK0: case D_DROCK1: case D_DROCK2: case D_DROCK3: f = DESERT_ROCK_BOX[kind - D_DROCK0]; return true;
        case D_BURIEDROCK: f = {14, 10, 7, 8}; return true;
        case D_STUMP: f = {14, 11, 7, 8}; return true;
        default: return false;
    }
}


// Gives every rock one of its 5 looks and makes it block as wide as that sprite is. A look is used only when all the extra tiles it
// needs are free, plain ground (not a trail, water, a cliff or something already blocking); otherwise the next look is tried, and a
// rock with no room blocks only its own tile. The map's edge wall keeps one tile per boulder, it is a wall already.
inline void World::fitRocks() {
    auto plain = [&](int tx, int ty) {
        if (tx < 2 || ty < 2 || tx >= MW - 2 || ty >= MH - 2) return false;
        if (solid[ty][tx] || tileSolid(tile[ty][tx])) return false;
        if (mapId == B_DESERT && slotFloor(tx, ty)) return false;  // a rock never spreads into a canyon floor
        const uint8_t t = tile[ty][tx];
        return t != T_DIRT && t != T_COBBLE && t != T_WATER && t != T_CLIFF && t != T_RAIL && t != T_ICE;
    };
    // The sprite boxes of the rocks kept so far. A rock whose picture would cover more than ROCK_OVERLAP of a kept rock's picture
    // (the share of the smaller one) tries its other looks, and is dropped when none fits: boulders first, then small, then tiny rocks.
    struct Box { float x0, y0, x1, y1; };
    std::vector<Box> kept;
    auto boxOf = [&](const Prop& p, int look) {
        const RockArt& a = rockSet(p.kind)[look];
        return Box{p.x - a.w * 0.5f, p.y - a.h + 2.f, p.x + a.w * 0.5f, p.y + 2.f};
    };
    auto crowds = [&](const Box& b) {
        const float ba = (b.x1 - b.x0) * (b.y1 - b.y0);
        for (const Box& o : kept) {
            const float iw = std::min(b.x1, o.x1) - std::max(b.x0, o.x0), ih = std::min(b.y1, o.y1) - std::max(b.y0, o.y0);
            if (iw <= 0 || ih <= 0) continue;
            const float oa = (o.x1 - o.x0) * (o.y1 - o.y0);
            if (iw * ih > ROCK_OVERLAP * std::min(ba, oa)) return true;
        }
        return false;
    };
    // Cliffs and plateaus: an object's base (its width and lowest 8 px: the foot, 6 above and 2 below) may not stand on a cliff face (more than a quarter of it), across the edge
    // of a plateau top (half on the top, half on the lower ground) or on a ramp. `wildwood --spritecheck` (sprite_overlap_check.cpp) measures the same thing from the real pictures.
    auto cliffBase = [&](float bx0, float bx1, float fy) {
        const float by0 = fy - 6.f, by1 = fy + 2.f, area = std::max(1.f, (bx1 - bx0) * (by1 - by0));
        float ca = 0.f;
        bool top = false, low = false;
        for (int ty = std::max(0, (int)floorf(by0 / TS)); ty <= std::min(MH - 1, (int)floorf((by1 - 0.01f) / TS)); ty++)
            for (int tx = std::max(0, (int)floorf(bx0 / TS)); tx <= std::min(MW - 1, (int)floorf((bx1 - 0.01f) / TS)); tx++) {
                const float iw = std::min(bx1, (tx + 1) * (float)TS) - std::max(bx0, tx * (float)TS), ih = std::min(by1, (ty + 1) * (float)TS) - std::max(by0, ty * (float)TS);
                if (iw <= 0.f || ih <= 0.f) continue;
                if (tile[ty][tx] == T_CLIFF) ca += iw * ih;
                else if (plat[ty][tx] == 1) top = true;
                else low = true;
            }
        if (ca / area > 0.25f || (top && low)) return true;
        const int ftx = std::max(0, std::min(MW - 1, (int)(((bx0 + bx1) * 0.5f) / TS))), fty = std::max(0, std::min(MH - 1, (int)(fy / TS)));
        return plat[fty][ftx] == 2;
    };
    // ...and the whole picture (a crown, a rock's body, a bush) may not be drawn mostly over a cliff face: more than half of it on cliff tiles
    auto cliffPic = [&](const Box& b) {
        const float area = std::max(1.f, (b.x1 - b.x0) * (b.y1 - b.y0));
        float ca = 0.f;
        for (int ty = std::max(0, (int)floorf(b.y0 / TS)); ty <= std::min(MH - 1, (int)floorf((b.y1 - 0.01f) / TS)); ty++)
            for (int tx = std::max(0, (int)floorf(b.x0 / TS)); tx <= std::min(MW - 1, (int)floorf((b.x1 - 0.01f) / TS)); tx++) {
                if (tile[ty][tx] != T_CLIFF) continue;
                const float iw = std::min(b.x1, (tx + 1) * (float)TS) - std::max(b.x0, tx * (float)TS), ih = std::min(b.y1, (ty + 1) * (float)TS) - std::max(b.y0, ty * (float)TS);
                if (iw > 0.f && ih > 0.f) ca += iw * ih;
            }
        return ca / area > 0.45f;  // (a little under the 0.5 that `wildwood --spritecheck` allows: a few of the sizes used here are the sprite's size, rounded)
    };
    auto inEdge = [&](float x, float y) { return x < 3 * TS || y < 3 * TS || x > MW * TS - 3 * TS || y > MH * TS - 3 * TS; };  // (the border wall is left as it is)
    std::vector<bool> drop(props.size(), false);
    // A rock does not stand on a tree's trunk either: the trees (already thinned, and never moved or dropped here) enter the list as a box over their trunk and roots.
    for (size_t ti = 0; ti < props.size(); ti++) {
        const Prop& t = props[ti];
        if (!isTreeKind(t.kind) && t.kind != P_WITCHTREE) continue;
        float w = PINE_W, h = PINE_H;  // the size of the tree's picture (as thinTrees reads it)
        float fax = -1.f, fay = -1.f;  // where its foot is in the picture (-1: the middle of the bottom edge)
        if (t.kind == P_OAK0 || t.kind == P_OAK1) { const OakVar& v = OAK_VAR[oakVariantFor((int)(t.x / TS), (int)(t.y / TS))]; w = (float)v.w; h = (float)v.h; fax = (float)v.ax; fay = (float)v.ay; }
        else if (t.kind == P_SNOWPINE) { w = SNOW_SPRUCE_W; h = SNOW_SPRUCE_H; }
        else if (t.kind == P_PALM) { w = 40.f; h = 52.f; }
        else if (t.kind == P_WITCHTREE) { w = 72.f; h = 76.f; }
        else if (t.kind != P_PINE) { w = DEAD_SPRUCE_W; h = DEAD_SPRUCE_H; }
        if (!inEdge(t.x, t.y) && (cliffBase(t.x - w * 0.3f, t.x + w * 0.3f, t.y) || cliffPic(Box{t.x - (fax >= 0.f ? fax : w * 0.5f), t.y - (fay >= 0.f ? fay : h), t.x - (fax >= 0.f ? fax : w * 0.5f) + w, t.y - (fay >= 0.f ? fay : h) + h}))) {  // a tree on a cliff face or across a plateau's edge goes, and its tile is free again
            drop[ti] = true;
            const int tx = (int)(t.x / TS), ty = (int)(t.y / TS);
            if (tx >= 0 && ty >= 0 && tx < MW && ty < MH) solid[ty][tx] = false;
            continue;
        }
        kept.push_back(Box{t.x - w * 0.3f, t.y + 1.f - h * 0.3f, t.x + w * 0.3f, t.y + 1.f});  // the trunk and roots: the lowest 30% and the middle 60%
    }
    // The resource nodes are never moved or dropped here: a rock that would sit on one yields to it.
    // A node that stands on a cliff or across a plateau's edge is moved a few pixels onto the ground beside it (it is a resource: it is not dropped).
    for (ResNode& n : nodes) {
        const FootBox f = nodeFoot(n.kind);
        auto clash = [&](float x, float y) { return cliffBase(x - f.ax, x - f.ax + f.w, y) || cliffPic(Box{x - f.ax, y - f.ay, x - f.ax + f.w, y - f.ay + f.h}); };
        if (!inEdge(n.x, n.y) && clash(n.x, n.y)) {
            static const int DX[8] = {1, -1, 0, 0, 1, -1, 1, -1}, DY[8] = {0, 0, 1, -1, 1, 1, -1, -1};
            bool moved = false;
            for (int r = 3; r <= 15 && !moved; r += 3)
                for (int d = 0; d < 8 && !moved; d++) {
                    const float nx = n.x + DX[d] * r, ny = n.y + DY[d] * r;
                    const int tx = (int)(nx / TS), ty = (int)(ny / TS);
                    if (tx < 3 || ty < 3 || tx >= MW - 3 || ty >= MH - 3 || solid[ty][tx] || tileSolid(tile[ty][tx]) || clash(nx, ny)) continue;
                    n.x = nx, n.y = ny, moved = true;
                }
        }
        kept.push_back(Box{n.x - f.ax, n.y - f.ay, n.x - f.ax + f.w, n.y - f.ay + f.h});
    }
    // The summit cairn's boulders and the like stand beside a landmark on purpose: those keep their place. Every other boulder is judged like any other rock.
    auto atLandmark = [&](const Prop& p) {
        for (const Landmark& lm : landmarks)
            if (fabsf(lm.x - p.x) < 6.f * TS && fabsf(lm.y - p.y) < 6.f * TS) return true;
        return false;
    };
    std::vector<size_t> order;
    for (int pass = 0; pass < 3; pass++)
        for (size_t i = 0; i < props.size(); i++) {
            const int k = props[i].kind;
            const int rc = rockClass(k);
            if (rc >= 0 && rc == 2 - pass) order.push_back(i);
        }
    for (size_t i : order) {
        Prop& p = props[i];
        const int tx = (int)(p.x / TS), ty = (int)(p.y / TS);
        const int start = std::abs((tx * 7 + ty * 13)) % ROCK_LOOKS;
        if (tx < 2 || ty < 2 || tx >= MW - 2 || ty >= MH - 2) { p.ph = 100.f + start; kept.push_back(boxOf(p, start)); continue; }  // the edge wall stays
        bool done = false;
        for (int k = 0; k < ROCK_LOOKS && !done; k++) {
            const int look = (start + k) % ROCK_LOOKS;
            if (crowds(boxOf(p, look))) continue;
            if (const Box lb = boxOf(p, look); cliffBase(lb.x0, lb.x1, p.y) || cliffPic(lb)) continue;  // another look may be narrow enough to stand clear of the cliff
            int x0, y0, x1, y1;
            rockFoot(p, look, false, x0, y0, x1, y1);
            bool ok = true;
            for (int y = y0; y <= y1 && ok; y++)
                for (int x = x0; x <= x1 && ok; x++)
                    if (!(x == tx && y == ty) && !plain(x, y)) ok = false;
            if (!ok) continue;
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) solid[y][x] = true;
            p.ph = (float)look;
            kept.push_back(boxOf(p, look));
            done = true;
        }
        if (done) continue;
        // no look fits without a crowded picture or a blocked footprint: a rock with a free picture stays as it is (blocking its own tile), a boulder beside a landmark too,
        // the rest go (a boulder that was kept whatever stood there used to pile up with its neighbours; repairReach, which runs after this, reopens any way a drop cut)
        bool free = true;
        for (int k = 0; k < ROCK_LOOKS && free; k++) free = !crowds(boxOf(p, (start + k) % ROCK_LOOKS));
        const Box sb = boxOf(p, start);
        if ((free && !cliffBase(sb.x0, sb.x1, p.y) && !cliffPic(sb)) || ((p.kind == P_BOULDER || p.kind == P_SANDBOULDER) && atLandmark(p))) {
            p.ph = 100.f + start;
            solid[ty][tx] = true;
            kept.push_back(boxOf(p, start));
        } else {
            drop[i] = true;
            solid[ty][tx] = false;  // it blocked its own tile (placed that way): the tile is free again
        }
    }
    // The cacti and the ice spikes come after the rocks and yield to them (and to each other, the bigger first): one that would cover more than ROCK_OVERLAP of a
    // picture already kept is dropped, and its tile is free again.
    for (size_t i = 0; i < props.size(); i++) {
        const Prop& p = props[i];
        const bool cactus = p.kind == P_CACTUS0 || p.kind == P_CACTUS1, spike = p.kind == P_ICESPIKE;
        if (!cactus && !spike) continue;
        const int tx = (int)(p.x / TS), ty = (int)(p.y / TS);
        if (tx < 2 || ty < 2 || tx >= MW - 2 || ty >= MH - 2) continue;
        const FootBox& f = cactus ? CACTUS_BOX[p.kind - P_CACTUS0] : ICESPIKE_BOX[std::max(0, std::min(ICE_SPIKE_STAGES - 1, (int)p.ph % ICE_SPIKE_STAGES))];
        const Box b{p.x - f.ax, p.y - f.ay, p.x - f.ax + f.w, p.y - f.ay + f.h};
        if (crowds(b) || cliffBase(b.x0, b.x1, p.y) || cliffPic(b)) {
            drop[i] = true;
            solid[ty][tx] = false;
        } else kept.push_back(b);
    }
    // Last the decor that stands like an object: a bush, a stump, a desert rock, a skull or a buried rock that would cover more than ROCK_OVERLAP of anything already kept
    // (the rocks, trees, nodes, cacti and ice spikes, and the decor before it) is dropped. It never blocks, so there is no tile to free.
    for (const Prop& pr : props) {
        FootBox f;
        if (propFoot(pr.kind, f)) kept.push_back(Box{pr.x - f.ax, pr.y - f.ay, pr.x - f.ax + f.w, pr.y - f.ay + f.h});
    }
    {
        std::vector<Decor> keptDecor;
        keptDecor.reserve(decor.size());
        for (const Decor& d : decor) {
            FootBox f;
            if (!decorFoot(d.kind, mapId, f)) { keptDecor.push_back(d); continue; }
            const int tx = (int)(d.x / TS), ty = (int)(d.y / TS);
            const Box b{d.x - f.ax, d.y - f.ay, d.x - f.ax + f.w, d.y - f.ay + f.h};
            if (tx < 2 || ty < 2 || tx >= MW - 2 || ty >= MH - 2 || (!crowds(b) && !cliffBase(b.x0, b.x1, d.y) && !cliffPic(b))) {
                keptDecor.push_back(d);
                kept.push_back(b);
            }
        }
        decor.swap(keptDecor);
    }
    std::vector<Prop> out;
    out.reserve(props.size());
    for (size_t i = 0; i < props.size(); i++)
        if (!drop[i]) out.push_back(props[i]);
    props.swap(out);
}

inline void World::setPropSolid(const Prop& p, bool v) {
    int x0, y0, x1, y1;
    if (isRockKind(p.kind)) rockFoot(p, x0, y0, x1, y1);
    else x0 = x1 = (int)(p.x / TS), y0 = y1 = (int)(p.y / TS);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (x >= 0 && y >= 0 && x < MW && y < MH) solid[y][x] = v;
}

// Marks the tiles that stop light. Buildings, huts, cave mouths and wide rocks stand on solid tiles: around each one the solid tiles
// become occluders (trees do not, a forest would be pitch black). Cliffs and walls count too.
inline void World::buildOccluders() {
    memset(occ, 0, sizeof(occ));
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (tile[y][x] == T_CLIFF) occ[y][x] = true;
    auto mark = [&](const Prop& p, int rx, int up) {
        const int tx = (int)(p.x / TS), ty = (int)(p.y / TS);
        for (int y = ty - up; y <= ty; y++)
            for (int x = tx - rx; x <= tx + rx; x++)
                if (x >= 0 && y >= 0 && x < MW && y < MH && solid[y][x]) occ[y][x] = true;
    };
    for (const Prop& p : props) {
        if (p.kind >= P_BLD0 && p.kind <= P_BLD5) mark(p, 5, 5);
        else if (p.kind == P_HUT || p.kind == P_ICEHUT) mark(p, 2, 2);
        else if (p.kind == P_CAVE) mark(p, 3, 3);
        else if (isRockKind(p.kind)) {
            int x0, y0, x1, y1;
            rockFoot(p, x0, y0, x1, y1);
            if (x1 > x0 || p.kind == P_BOULDER || p.kind == P_SANDBOULDER)
                for (int y = y0; y <= y1; y++)
                    for (int x = x0; x <= x1; x++)
                        if (x >= 0 && y >= 0 && x < MW && y < MH) occ[y][x] = true;
        }
    }
}
