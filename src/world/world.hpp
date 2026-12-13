// world.hpp - one procedural map at a time: terrain, lakes, forests, the village or a biome, plus collision queries.
// The game has five maps (maps.hpp), every one exactly MW x MH = 240x168 tiles: the home map (the original 88x60 Wildwood
// from generateCore in its centre, with the same kind of forest growing on all sides, no wall between them) and one map each for the desert, swamp, snow and
// mountain biomes (worldgen.hpp). `World` holds the map
// that is currently active; Game::travelTo (maps.cpp) swaps it by regenerating the destination from the world seed.
#pragma once
#include "art/sprites.hpp"
#include "FastNoiseLite.h"  // Jordan Peck's FastNoiseLite (MIT), used by the home forest's opt-in v2 terrain (GEN_V2, worldgen.hpp)

constexpr int TS = 16;
constexpr int CW = 88, CH = 60;                          // the original Wildwood area (the core of the home map)
constexpr int MW = 240, MH = 168;                        // size of EVERY map
constexpr int COX = (MW - CW) / 2, COY = (MH - CH) / 2;  // where the original area starts inside the home map (in tiles)
constexpr int LW = 400, LH = 225;                        // logical (pixel-art) resolution
constexpr int MM_DIV = 3;                                // minimap: one pixel per MM_DIV x MM_DIV tiles
constexpr int MM_W = MW / MM_DIV, MM_H = MH / MM_DIV;

struct V2 {
    float x = 0, y = 0;
    V2() = default;
    V2(float x_, float y_) : x(x_), y(y_) {}
    V2 operator+(V2 o) const { return {x + o.x, y + o.y}; }
    V2 operator-(V2 o) const { return {x - o.x, y - o.y}; }
    V2 operator*(float k) const { return {x * k, y * k}; }
    V2& operator+=(V2 o) {
        x += o.x;
        y += o.y;
        return *this;
    }
    float len() const { return sqrtf(x * x + y * y); }
    V2 norm() const {
        float l = len();
        return l > 1e-5f ? V2(x / l, y / l) : V2(0, 0);
    }
};
inline float dist(V2 a, V2 b) { return (a - b).len(); }

enum Tile : uint8_t {
    T_GRASS, T_DARK, T_DIRT, T_WATER,                           // original tiles (keep order: saves/tools may rely on it)
    T_SAND, T_DUNE, T_MUD, T_MURK, T_BOG, T_SNOW, T_SNOWP, T_ICE, T_STONE, T_CLIFF,
    T_COBBLE,                                                   // town paving (walkable)
    T_VOID, T_WALL, T_WALLT,                                    // building interiors: outside the room, wall face, wall cap (all solid)
    T_FLOORW, T_FLOORS, T_FLOORT, T_RUG, T_MAT,                 // interior floors: wood, flagstone, tile; rug; doormat (walkable)
    T_CFLOOR, T_CWALL, T_RAIL,                                  // the Abandoned Mine: cave floor, rock wall (solid), mine track (walkable)
    T_IFLOOR, T_IWALL, T_BRICK, T_CARPET,                       // the Frozen Dungeon: ice-flag floor, ice wall (solid), frozen brick, royal carpet
    T_LEAF, T_MOSS, T_NEEDLES, T_ROOTS,                         // forest floors of the home forest (all walkable): leaf litter, moss, pine needles, root-tangled earth
    T_SHALLOW,                                                  // a stream: clear shallow water you can wade through (slower), the home forest's brooks
    T_BANK,                                                     // the trodden earth round a lake of the home forest (walkable, a little slower, muddy underfoot)
    T_LAKE_SHALLOW,                                             // the home forest's lakes, by depth: shallows round the shore (wade, a little slower),
    T_LAKE_MID                                                  // mid water further out (wade, slow), and deep water (T_WATER) in the middle, which is solid
};
// the four forest floors made by the home forest's moisture / density fields (worldgen.hpp)
inline bool tileForestFloor(uint8_t t) { return t == T_LEAF || t == T_MOSS || t == T_NEEDLES || t == T_ROOTS; }
// ground a plant can grow in or a hunter can dig: the grasses and every forest floor
inline bool tileGrassy(uint8_t t) { return t == T_GRASS || t == T_DARK || tileForestFloor(t); }
// terrain properties, one place for all of them
inline bool tileSolid(uint8_t t) { return t == T_WATER || t == T_BOG || t == T_CLIFF || t == T_VOID || t == T_WALL || t == T_WALLT || t == T_CWALL || t == T_IWALL; }
inline bool tileLake(uint8_t t) { return t == T_WATER || t == T_LAKE_SHALLOW || t == T_LAKE_MID; }  // any depth of lake (a brook, T_SHALLOW, is not a lake)
inline bool tileDeep(uint8_t t) { return t == T_WATER || t == T_BOG; }  // projectiles splash, foam is drawn
// How loud a footstep is on this ground, as a multiple of an ordinary one (1.0): the radius the hunter is heard in, when the animals listen. Loose rock and splashing are loud,
// snow and sand are muffled, grass in between. Nothing reads it yet but the dev checks (there is no hearing in the animal code); it is here so that it is one table, not a guess per
// biome, when there is.
inline float tileNoise(uint8_t t) {
    switch (t) {
        case T_STONE: return 1.25f;
        case T_SNOW: return 0.50f;
        case T_SNOWP: return 0.65f;
        case T_SAND: return 0.70f;
        case T_DUNE: return 0.60f;
        case T_GRASS: return 0.80f;
        case T_DARK: return 0.75f;
        case T_MUD: return 0.85f;
        case T_DIRT: return 0.95f;
        case T_ICE: return 1.20f;
        case T_SHALLOW: case T_LAKE_SHALLOW: return 1.50f;
        case T_LAKE_MID: return 1.70f;
        default: return 1.f;
    }
}
inline float tileSpeed(uint8_t t) {
    switch (t) {
        case T_SAND: return 0.92f;
        case T_DUNE: return 0.84f;
        case T_MUD: return 0.76f;
        case T_MURK: return 0.58f;
        case T_SNOW: return 0.86f;
        case T_SNOWP: return 0.93f;
        case T_SHALLOW: return 0.72f;
        case T_BANK: return 0.88f;
        case T_LAKE_SHALLOW: return 0.68f;
        case T_LAKE_MID: return 0.44f;
        default: return 1.f;
    }
}

enum PropKind {
    P_OAK0, P_OAK1, P_PINE, P_ROCK0, P_ROCK1, P_HUT, P_FIRE, P_CRATE, P_BARREL, P_SIGN,  // original
    P_CACTUS0, P_CACTUS1, P_PALM, P_SANDROCK0, P_SANDROCK1, P_COLUMN, P_RUINWALL, P_ARCH,   // desert
    P_DEADTREE0, P_DEADTREE1, P_LOG, P_STILTHUT, P_WITCHTREE, P_GRAVE,                      // swamp
    P_SNOWPINE, P_BARETREE, P_SNOWROCK, P_CRYSTAL, P_ICEHUT, P_CAIRN,                       // snow
    P_CAVE, P_BOULDER, P_STANDING,                                                          // mountain
    P_BSIGN0, P_BSIGN1, P_BSIGN2, P_BSIGN3,                                                 // biome gate signs
    P_BLD0, P_BLD1, P_BLD2, P_BLD3, P_BLD4, P_BLD5,                                         // town buildings (BuildingKind order)
    P_LAMP, P_FENCE, P_BENCH, P_PLANTER, P_WELL,                                            // town street furniture
    P_FURN,                                                                                 // interior furniture (Prop::ph = furniture id, interiors.hpp)
    // the Abandoned Mine and the Frozen Dungeon (delve.hpp; art in sprites_delve.hpp)
    P_MINEGATE, P_FROSTGATE,                                                                // the two entrances on the overworld maps
    P_BEAM, P_MINECART, P_TORCH, P_CAVECRYSTAL, P_ICECRYSTAL, P_STATUE, P_PILLAR, P_CHEST, P_STAIRS, P_EXIT,
    P_BOSSDOOR, P_EQUIP, P_DEBRIS, P_SARCO, P_THRONE, P_BRAZIER, P_BONES, P_BANNER, P_ICICLE,
    P_HPORTAL, P_HMARKET_RETIRED,                                                                 // the Homestead Portal (town and homestead) and the homestead's market stall
    P_SANDBOULDER,                                                                          // the desert's large rock (appended last so older saves keep their numbers)
    P_SNOWMAN, P_SNOWSIGN, P_SNOWLAMP, P_SNOWFENCE,                                         // snowfield props (Prop::ph of a sign = which: hut, lake, cairn, fortress)
    P_SNOWCAMPFIRE, P_SNOWTENT, P_SNOWLOG,                                                  // a snowfield campsite (Prop::ph of the fire = its flicker phase)
    P_LOOKOUT, P_FISHRACK, P_FIREWOOD, P_SNOWTENTOLD, P_SNOWASH,                            // the Watch Cairn's lookout tower, the fisher's rack and firewood, a broken tent and a cold fire ring
    P_CAMPFIRE, P_CAMPTENT,                                                                 // the abandoned camps of the other biomes: the fire (Prop::ph = its camp), a fallen tent
    P_ICESPIKE,                                                                             // a cluster of ice spikes (Prop::ph = size 0-4, plus 5 for the sprawling look; art/ice_spike_sprites.hpp)
    P_MTSIGN,                                                                               // the mountains' signpost (Prop::ph = which text | direction << 3 | snow << 4; art/mountain_landmark_art.hpp)
    P_MTCAIRN,                                                                              // a small stacked-stone cairn marking a mountain trail (Prop::ph = 1: snow on it)
    P_MTSUMMIT,                                                                             // the v2 mountains' Summit Cairn: a cone of stones with a pole and a flag (Prop::ph = 1: snow on it)
    P_CYPRESS0, P_CYPRESS1, P_ELDERCYPRESS, P_GATORDEN, P_DROWNEDCHAPEL, P_TRAPPERSHED, P_PUNT, P_WISPSTONE, P_GLOWCAP,  // the swamp's bald cypress (art/cypress_art.hpp): 0 = the tall old tree, 1 = the younger one; the look (upright / leaning) and the mirror come from where it stands
    P_TPROP, P_TPOLE, P_TBUNT  // the town's market and yard props (npcs/town_props_def.hpp; Prop::ph = the TownPropId): low and wide, tall and thin, bunting
};
struct Prop {
    int kind;
    float x, y;  // ground anchor
    float ph;    // swaying trees: sway phase. Rocks: which of the 5 looks (0-4); 100 and up = the same look, but blocking only its own tile
};
// ---- rocks: the collision follows the size of the sprite (rock_sprites.hpp): tiny rocks, small rocks and boulders each have 5 looks
// every kind of standing tree (oak, pine, palm, spruce, dead and bare trees)
inline bool isTreeKind(int k) {
    return k == P_OAK0 || k == P_OAK1 || k == P_PINE || k == P_PALM || k == P_SNOWPINE || k == P_DEADTREE0 || k == P_DEADTREE1 || k == P_BARETREE || k == P_CYPRESS0 || k == P_CYPRESS1;
}
// Half of the snowfields' bare trees are birches (pale trunks) instead of dead spruces; which, and which of two looks, comes from where they stand.
inline bool snowBirchAt(float x, float y) { return (hash2((int)x >> 4, (int)y >> 4, 0xB1C4u) & 3) < 2; }
inline int cypressLook(float x, float y) { return (int)(hash2((int)x, (int)y, 0xC1F5u) & 3u); }  // which of the four looks (upright, leaning, and their mirrors) a cypress at this spot has
inline int snowBirchLook(float x, float y) { return (int)(hash2((int)x >> 4, (int)y >> 4, 0xB1C5u) & 1u); }
// about one birch in four is a leafy one: a birch in leaf under a heavy cover of snow (art/leafy_birch_art.hpp), the others stand bare
inline bool snowBirchLeafy(float x, float y) { return snowBirchAt(x, y) && (hash2((int)x >> 4, (int)y >> 4, 0xB1C6u) & 3) == 0; }
// The scenery rocks of every biome share the forest rock pictures in three sizes: 0 = tiny, 1 = small, 2 = boulder (-1 = not a rock).
// Only the colours differ from biome to biome (ROCK_PALS in rock_sprites.hpp).
inline int rockClass(int k) {
    switch (k) {
        case P_ROCK0: case P_SANDROCK0: case P_SNOWROCK: return 0;
        case P_ROCK1: case P_SANDROCK1: return 1;
        case P_BOULDER: case P_SANDBOULDER: return 2;
        default: return -1;
    }
}
inline bool isRockKind(int k) { return rockClass(k) >= 0; }
inline const RockArt* rockSet(int kind) {
    const int c = rockClass(kind);
    const bool desert = kind == P_SANDROCK0 || kind == P_SANDROCK1 || kind == P_SANDBOULDER;  // the desert has its own rock pictures
    return c == 0 ? (desert ? DROCK_TINY : ROCK_TINY) : c == 1 ? (desert ? DROCK_SMALL : ROCK_SMALL) : (desert ? DROCK_LARGE : ROCK_LARGE);
}
inline int rockLookOf(const Prop& p) { return std::abs((int)p.ph) % 100 % ROCK_LOOKS; }
inline bool rockOwnTileOnly(const Prop& p) { return p.ph >= 100.f; }
// the tiles a rock blocks: as wide as its sprite (a little less, for the outline) and one row deep at its foot
inline void rockFoot(const Prop& p, int look, bool ownTileOnly, int& x0, int& y0, int& x1, int& y1) {
    const int tx = (int)(p.x / TS), ty = (int)(p.y / TS);
    if (ownTileOnly) { x0 = x1 = tx; y0 = y1 = ty; return; }
    const RockArt& a = rockSet(p.kind)[look];
    const float hw = a.w * 0.4f, depth = std::min(a.h * 0.25f, 12.f);
    x0 = (int)floorf((p.x - hw) / TS); x1 = (int)floorf((p.x + hw) / TS);
    y0 = (int)floorf((p.y - depth) / TS); y1 = ty;
}
inline void rockFoot(const Prop& p, int& x0, int& y0, int& x1, int& y1) { rockFoot(p, rockLookOf(p), rockOwnTileOnly(p), x0, y0, x1, y1); }
enum DecorKind {
    D_FLOWER0, D_FLOWER1, D_FLOWER2, D_TUFT, D_MUSHROOM, D_PEBBLES, D_BUSH0, D_BUSH1,  // original (0-7)
    D_DRYBUSH, D_SKULL, D_SANDTUFT, D_REEDS0, D_REEDS1, D_LILY, D_BUBBLES, D_DRIFT, D_FROSTTUFT, D_ALPINE, D_GRAVEL, D_STUMP, D_VIOLET, D_POPPY,
    D_DROCK0, D_DROCK1, D_DROCK2, D_DROCK3,  // desert decor rocks (single rock, slab, stack, spire): scenery only, not minable
    D_BLADES, D_ICEHOLE, D_DEN, D_FROSTCRACK, D_TRACKS, D_BURIEDROCK, D_YOUNGPINE, D_FISHHOLE, D_CYPKNEE0, D_CYPKNEE1, D_CYPKNEE2, D_COUNT
};
struct Decor {
    int kind;
    float x, y, ph;
};
struct ResNode {
    int kind;  // NodeKind
    float x, y, ph;
};
struct Landmark {
    const char* name;
    int biome;
    float x, y;       // where the player "discovers" it
    bool found = false;
};
struct Lantern {
    float x, y;  // warm night glow
    float r;
};
// A camp that is a checkpoint: the abandoned camps of the desert, swamp and mountain (a cold fire and a fallen tent) and every campsite of the
// snowfield (the abandoned ones have a cold fire, the inhabited ones a fire that already burns: "warm"). Walking up to the fire lights it or finds
// it, which makes the camp a checkpoint: a hunter who is knocked out wakes beside the nearest lit camp of the map instead of at its entrance.
// (Prop::ph of a P_CAMPFIRE is the index in World::camps; the home forest has no camps.)
struct Camp {
    float x, y;  // the fire's ground anchor
    bool lit = false;   // found: the fire is lit (or, for a warm camp, the camp has been walked up to) and the camp is a checkpoint
    bool warm = false;  // an inhabited snowfield campsite whose fire burns from the start: nothing to light, walking up finds it
};
inline const char* campName(int biome) {
    switch (biome) {
        case B_DESERT: return "NOMAD CAMP";
        case B_SWAMP: return "TRAPPER'S CAMP";
        case B_MOUNTAIN: return "CLIMBER'S CAMP";
        case B_SNOW: return "MUSHER'S CAMP";
        default: return "CAMP";
    }
}
// what the generator of a delve (mine / dungeon level) asks the game to spawn: monsters, chests, traps (delve.hpp)
enum DSpawnType { DS_MONSTER, DS_CHEST, DS_TRAP, DS_BOSS };
struct DSpawn {
    int type, kind;  // kind: MonsterKind / chest tier / trap kind
    float x, y;
    int id;          // chests: its index (the opened-chests bit mask), monsters: room number
    float depth;     // 0 (the entrance) .. 1 (the deepest part): scales monsters
    bool elite;
};
// a light in the dark of a delve (warm torch, cold ice glow, violet crystal); drawn by Game::drawDelveDark
struct DLight {
    float x, y, rad;
    int tone;  // 0 warm, 1 ice, 2 violet
};

inline float vnoise(float x, float y, uint32_t seed) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    auto h = [&](int a, int b) { return (hash2(a, b, seed) & 0xFFFF) / 65535.f; };
    float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    float a = h(xi, yi) + (h(xi + 1, yi) - h(xi, yi)) * u;
    float b = h(xi, yi + 1) + (h(xi + 1, yi + 1) - h(xi, yi + 1)) * u;
    return a + (b - a) * v;
}
inline float fbm(float x, float y, uint32_t seed) {
    return (vnoise(x, y, seed) * 0.5f + vnoise(x * 2, y * 2, seed + 11) * 0.25f + vnoise(x * 4, y * 4, seed + 23) * 0.125f) / 0.875f;
}

// An open clearing in the home forest (worldgen.hpp): the trees stop, the ground is meadow, and each one has a feature of its own.
enum GladeKind { GL_FLOWERS, GL_OAK, GL_STONE, GL_FUNGI, GL_HERBS, GL_CAMP, GL_COUNT };
struct Glade {
    float cx, cy, rx, ry;  // centre and radii, in tiles (the real edge is ragged: a fine noise bends it)
    int kind;
};
// switches that leave a layer out of the home forest (tests and tuning: every layer must leave the others where they are)
enum GenOff : uint32_t { GEN_NO_STREAMS = 1, GEN_NO_GLADES = 2, GEN_NO_SMOOTH = 4, GEN_NO_FIELDS = 8,
                         GEN_V2 = 16, GEN_V2_SNOW = 32, GEN_V2_PLATEAU = 64,
                         GEN_FIXED_LANDMARKS = 128, GEN_V2_DESERT = 256, GEN_V2_SWAMP = 512, GEN_V2_MOUNTAIN = 1024 };  // GEN_FIXED_LANDMARKS is an off-switch: the snowfield's Watch Cairn and Frozen Fortress, the desert's oasis, arch and bone field and the (v2) mountains' Echo Cave, Abandoned Mine and Summit Cairn stand where they always stood, for every seed (and the desert gets no outposts)  // GEN_V2 / GEN_V2_SNOW / GEN_V2_DESERT are the odd ones out: opt-ins (the last on by default), not off-switches (the FastNoiseLite terrain of the home forest, the snowfields and the desert)
// New worlds get the FastNoiseLite terrain (GEN_V2: the home forest). Build with -DFOREST_V2_DEFAULT=0 to generate every seed's forest exactly as it was before.
#ifndef FOREST_V2_DEFAULT
#define FOREST_V2_DEFAULT 1
#endif
// Likewise -DSNOW_V2_DEFAULT=0 for the snowfields (GEN_V2_SNOW). (A saved game keeps only its seed, so with these on an old save's forest and snowfields are drawn the new way too.)
#ifndef SNOW_V2_DEFAULT
#define SNOW_V2_DEFAULT 1
#endif
// Snow plateaus (raised ground with a rock face along its south edge, in place of the thin ridges) are part of the v2 snowfield: -DPLATEAU_DEFAULT=0 keeps the ridges.
#ifndef PLATEAU_DEFAULT
#define PLATEAU_DEFAULT 1
#endif
// And -DDESERT_V2_DEFAULT=0 for the desert (GEN_V2_DESERT): zoned dune seas with crest lines, badland rock, zone-driven plants.
#ifndef DESERT_V2_DEFAULT
#define DESERT_V2_DEFAULT 1
#endif
// And -DSWAMP_V2_DEFAULT=0 / -DMOUNTAIN_V2_DEFAULT=0 for the swamp (GEN_V2_SWAMP: lagoons and winding channels, hummock forest, zone-driven plants) and the mountains
// (GEN_V2_MOUNTAIN: warped meadow / scree / crag zones, noise-shaped massifs and ridge lines, pine, boulder and scree stands; a tidy-up that clears stray
// cliff bits and sealed pockets, landmarks that come from the seed, trails that wind round the massifs and fork off one another, altitude (more crag to the west, snow patches
// on the high ground, a treeline) cliffs laid as ranges (long spines and broad massifs that run one way, with passes), scree at their foot, water: tarns, a pond by the gate and a meltwater stream between them, and more to find: a Watchtower, a Stone Circle, the pools
// as places, reeds and lily pads on the shores, cairns along the trails above the treeline).
#ifndef SWAMP_V2_DEFAULT
#define SWAMP_V2_DEFAULT 1
#endif
#ifndef MOUNTAIN_V2_DEFAULT
#define MOUNTAIN_V2_DEFAULT 1
#endif
constexpr uint32_t GEN_DEFAULT = (FOREST_V2_DEFAULT ? (uint32_t)GEN_V2 : 0u) | (SNOW_V2_DEFAULT ? (uint32_t)GEN_V2_SNOW : 0u) |
                                 (SNOW_V2_DEFAULT && PLATEAU_DEFAULT ? (uint32_t)GEN_V2_PLATEAU : 0u) | (DESERT_V2_DEFAULT ? (uint32_t)GEN_V2_DESERT : 0u) |
                                 (SWAMP_V2_DEFAULT ? (uint32_t)GEN_V2_SWAMP : 0u) | (MOUNTAIN_V2_DEFAULT ? (uint32_t)GEN_V2_MOUNTAIN : 0u);
constexpr float EDGE_W = 3.f;  // the lip of a plateau stops walking in a strip this many pixels wide along its outer edge (World::edge)
// A wide open meadow carpeted with flowers in drifting colours (worldgen.hpp): bigger than a glade, and in open country, not in the forest.
struct FlowerField {
    float cx, cy, rx, ry;  // centre and radii in tiles (the real edge is ragged)
};
#define SNOW_RIDGE_K_DEFAULT 0.22f
// The few terrain numbers the dev panel (devui/dev_ui.cpp, F1) can change live. The defaults ARE the constants worldgen always used, so a build
// that never touches them generates exactly the worlds it always did.
struct WorldTune {
    // snow map
    float snowRidgeW = 0.026f;  // half-width of the snow-capped rock ridges (in noise units)
    float snowRidgeGap = 0.70f;  // ridges are broken wherever the gap noise is below this: higher = longer, fewer breaks
    float snowPack = 0.62f;      // packed-snow threshold: lower = more packed snow
    // home forest, v2 terrain (GEN_V2)
    float fDensFreq = 0.05f, fDensWarp = 16.f;     // thicket / clearing noise: frequency, domain-warp amount (tiles)
    float fStandFreq = 0.05f, fStandWarp = 9.f;    // floor stands (Voronoi): frequency, warp amount
    float fEdgeFreq = 0.07f;                       // the wander of glade, field and lake outlines
    float fGladeAmp = 0.28f, fFieldAmp = 0.22f;    // outline wander as a fraction of the shape's smaller radius
    float fLakeAmp = 2.4f, fBrookAmp = 1.7f;       // lake outline wander (tiles), brook meander
    // snowfields, v2 terrain (GEN_V2_SNOW)
    float sZoneWarp = 8.f, sDriftWarp = 16.f;     // how far the zone fields / the wind-drift field are bent (tiles)
    float sRidgeWarp = 7.f, sRidgeK = SNOW_RIDGE_K_DEFAULT;  // ridge-line wander (tiles); the ridge field's contrast (higher = thinner, shorter ridges for the same width)
    float sLakeAmp = 2.2f;                         // frozen-lake outline wander (tiles)
    float sRidgeMinGrad = 0.018f;                  // ridge: no rock where the ridge field is nearly flat (saddles and peaks), so lines end instead of crossing in blobs
    float sPlatFreq = 0.03f, sPlatCut = 0.64f, sPlatWarp = 10.f;  // snow plateaus (GEN_V2_PLATEAU): size of the shapes (lower = bigger), the cut on the shape field (higher = fewer), how far their outlines wander (tiles)
    float sPlatZone = 0.30f;                       // how strongly the zones steer the plateaus: 0 = an even scatter, higher = massifs in the rocky outcrops, open ground elsewhere
    float sPlatBig = 0.20f;                        // the shape field's frequency in the rocky outcrops, as a fraction of the normal (lower = bigger massifs there)
    int sPlatMin = 36;                             // the smallest plateau worth making, in tiles
    float sPlatVar = 1.f;                          // snow plateau shape variety: 0 = only the broad tables (the first shapes), 1 = tables, narrow spires in the open and long ridge bands in the rocky country
    float sGorge = 1.f;                            // frozen gorges cut through the broad plateaus (0 = none, 1 = most of the broad ones get one or two); the floor is ice
    float sBigLake = 1.f;                          // one big frozen lake per seed in the open country (0 = none; the factor scales its size)
    float sCold = 1.f;                             // the cold gradient away from the fisher's hut: 0 = none; up = fewer trees, more ponds and a bluer ground the further out
    // desert, v2 terrain (GEN_V2_DESERT)
    float dZoneFreq = 0.022f, dZoneWarp = 12.f;     // the zone fields (dune sea / hardpan flats / badlands): frequency (lower = bigger zones), how far they are bent (tiles)
    float dDuneZ = 0.52f;                          // the cut on the dune-sea field: lower = more of the map is dunes
    float dDuneWarp = 10.f, dDuneSpace = 13.f;     // how far the crest lines meander (tiles), the distance from one crest to the next (tiles)
    float dDuneCover = 0.f;                        // -0.2 .. 0.2: more (+) or less (-) of each dune belt is dune
    float dStandFreq = 0.085f, dStandAmt = 1.f;    // the desert's stands (cactus groves, brush thickets, rock gardens, tuft clumps): frequency of their cells (lower = bigger stands), how strongly the plants gather in them (0 = an even scatter)
    float desertTint = 1.f;                        // the desert's ground colour drift (drawn only): bleached pans on the flats, rust in the badlands, gold on the dune seas; 0 = off
    float desertGround = 1.f;                      // ground detail of the desert (game_render_world.cpp, drawn only): wind ripples, cracked hardpan on the flats, pebbles; 0 = off
    float dSlot = 1.f;                             // slot canyons cut through the broad mesas and ridges (0 = none, 1 = most of the broad ones get one or two)
    float dMesaVar = 1.f;                          // mesa shape variety: 0 = only the broad table mesas (the first shapes), 1 = tables, narrow buttes and long cap-rock ridges by region
    float dMesaAmt = 1.f, dMesaCut = 0.63f;        // sandstone mesas (the plateau pass on sand): how many (0 = none), the cut on their shape field (higher = fewer); their size and outlines follow sPlatFreq / sPlatWarp / sPlatMin
    float dWashN = 5.f;                            // how many dry riverbeds (washes) run down from the badlands to the water (0 = none)
    float dRockCut = 0.76f;                        // the rock field's cut outside the badlands (inside them it is lower): higher = fewer outcrops
    // swamp, v2 terrain (GEN_V2_SWAMP)
    float wZoneFreq = 0.03f, wZoneWarp = 10.f;     // the zone fields (open mire / hummock forest / lagoons): frequency (lower = bigger zones), how far they are bent (tiles)
    float wRegions = 1.f;                          // swamp regions: each seed gets a character (drowned / balanced / dry) and the map wet and dry parts (~100 tiles across) that move the lagoon, pool and forest cuts; 0 = the same mix everywhere
    float wDepth = 1.f;                            // swamp water depth: murk close to the shore is shallow (faster), murk three or more tiles out is deep (slower); 0 = all murk the same speed
    float gatorAmbush = 1.f;                       // swamp alligators (not the boss) lie in wait like the rattlesnake: a warning hiss, a strike only when you are right on top of them, one lunge and a bite, then they slide back under; 0 = they charge and keep after the hunter (above 0.5 = on; live)
    float swampNoise = 1.f;                        // how far the swamp's noise carries: splashing through murk and creaking planks make the hunter heard further (live); 0 = the same as on dry ground
#ifndef SWAMP_WATER_DEFAULT
#define SWAMP_WATER_DEFAULT 0.55f  // the usual swamp is wetter than the first generator made it: deep water about 47% more of the map, herb islands on most seeds (-DSWAMP_WATER_DEFAULT=0 = as before)
#endif
    float wWater = SWAMP_WATER_DEFAULT;            // the swamp's water level, -1 (drained: mud, few pools, small lagoons) .. 1 (flooded: big lagoons, many pools, less hummock forest); 0 = as generated before (regenerate)
    float swampAnim = 1.f;                         // the swamp's animated sprites (chapel bell and ivy, rune pulse, shed lantern, gator den, punt, reeds, fern, glow caps, witch tree, stilt hut, bubbles); 0 = each stays on its first frame (drawn only)
    float swampLurk = 1.f;                         // alligators lie low in the murk, only the eyes and the ridge of the back above the water, and surface with a splash when they hunt (drawn only); 0 = always fully visible
    float wReedCover = 1.f;                        // swamp reeds hide whoever stands in them from an animal's eyes, as a bush does (not from its ears); 0 = reeds hide nobody
    float wCypress = 1.f;                          // the swamp's bald cypresses (a share of the dead trees in the hummock forest and the murk become cypresses, and a few more stand in the forest zone, with knees round their feet); 0 = dead trees only
    float wBogCut = 0.64f;                         // the cut on the lagoon field: higher = fewer, smaller deep bogs
    float wLagScale = 0.55f;                       // the lagoon field's frequency against the other zone fields: lower = fewer, bigger lagoons
    float wSmooth = 2.f;                           // clean-up passes over the raw ground (single-tile specks and one-tile slivers fill in); 0 = the raw noise
    float wBogMin = 16.f;                          // a deep bog smaller than this many tiles fills in as murk
    float wStreamN = 14.f;                         // streams: how many of the biggest lagoons they join (0 = no streams; n lagoons give n - 1 streams)
    float wStreamW = 1.35f;                         // how wide the streams are, half width in tiles
    float wStandFreq = 0.09f, wStandAmt = 1.f;     // the swamp's stands (dead-wood, reed beds, fungus patches, bubbling mud): frequency of their cells, how strongly the plants gather in them (0 = an even scatter)
    // mountains, v2 terrain (GEN_V2_MOUNTAIN)
    float mZoneFreq = 0.03f, mZoneWarp = 10.f;     // the zone fields (alpine meadow / scree / high crags): frequency (lower = bigger zones), how far they are bent (tiles)
    float mMassifCut = 0.66f;                      // the cut on the massif field: higher = fewer cliff masses
    float mRidgeW = 0.035f, mRidgeWarp = 8.f;      // ridge lines: half-width (in noise units), how far they wander (tiles)
    float mRanges = 1.f, mRangeDir = 72.f;          // the mountains' cliffs as ranges (1, the default) or as the first v2's blobs and thin wandering lines (0); the direction the ranges run in (degrees, 0 = east-west, 90 = north-south: they cross the road, and the passes are where it goes over); mRidgeW then scales how wide the spines are
    float mTreeLo = 0.50f, mTreeHi = 0.74f;        // the mountains' treeline, as an altitude (0 = the valley by the gate, 1 = the summit): the pines start to thin at the first and are gone at the second; wind-bare trees stand round where they give out and the trail cairns start above the first
    float mSnowLine = 0.76f, mSnowPack = 0.08f, mSnowWobble = 0.34f;  // snow lies where altitude + wobble * (noise - 0.5) passes the snow line; packed snow in the margin below it; the wobble is how far the line wanders
    float mAltLean = 0.50f, mAltNoise = 0.30f, mDomeAmp = 0.45f, mDomeSize = 30.f;  // the altitude: the lean towards the west, the broad swells, the dome round the summit and how many tiles wide it is
    float mAltFreq = 0.02f, mAltOct = 3.f, mAltGain = 0.5f;  // the noise of the swells: frequency, octaves, gain
    float mStandFreq = 0.085f, mStandAmt = 1.f;    // the mountain's stands (pine groves, boulder fields, scree, flower meadows): frequency of their cells, how strongly the plants gather in them (0 = an even scatter)
    float swampTrail = 1.f;                        // the swamp's trails painted in world pixels (noise edge, sunken rim, ruts, puddles); 0 = the old dirt tiles (changing it needs a regenerate)
    float swampWater = 1.f;                        // the swamp's water (game_render_world.cpp, drawn only): depth gradient, scrolling surface, bobbing lily pads, bubbles, rings; 0 = the old flat tiles
    float swampDetail = 1.f;                       // the swamp's ground detail (game_render_world.cpp, drawn only): puddles on the mud, duckweed and lily pads on the murk, roots under the moss, wet patches; 0 = off
    float swampTile = 1.f;                         // the swamp's drawn layers (shores, trails, water) in the tile art's own look: the noise on 2 x 2 pixel cells (chunkier edges, blotches); below 0.5 = the finer per-pixel wobble
    float swampDither = 1.f;                       // the swamp's drawn gradients (shores, trails, water): Bayer-dithered like old pixel art (above 0.5) or flat colour bands with hard edges (below)
    float swampReflect = 1.f;                      // the swamp's trees, witch tree and stilt hut mirrored in the water beside them (game_render_world.cpp, drawn only); 0 = off
    float swampMist = 1.f;                         // the swamp's mist pools: thicker over the water, thinner over dry ground (game_hud.cpp, drawn only); 0 = the same everywhere
    float footDecor = 1.f;                         // the ground cover round the foot of crates, barrels, signs, huts, logs, graves, columns, crystals, fires and rocks that stand on mud, sand or bare ground (art/foot_decor_art.hpp, draw only); 0 = off
    float swampWildlife = 1.f;                     // the swamp's ambient wildlife (game_swamp_wildlife.cpp, live sprites, no loot): a heron, turtles on logs, leaping fish, bats at night, a chorus of frogs; 0 = none
    float swampDragonflies = 1.f;                  // dragonflies darting over the swamp's water by day (game_render_world.cpp, live sprites); 0 = none
    float swampGrass = 1.f;                        // the swamp's grass (the forest's dark grass tile) tinted toward a dull, yellowish olive so it sits with the mud and murk (drawn only, edge tiles and the swamp bushes included); 0 = the forest's own green
    float swampEdge = 1.f;                         // the swamp's shores (game_render_world.cpp, drawn only): strength of the noise-shaped edge where dry ground meets murk, murk meets bog; 0 = the old hard tile edges
    float forestAtmos = 1.f, forestDapple = 1.f, forestMist = 1.f, forestShafts = 1.f;  // the home forest's light and air (game_forest_atmos.cpp): the master, then dappled light under the canopy, mist, shafts of light; 0 = the old forest
    float forestGround = 1.f, forestBanks = 1.f, forestCharacter = 1.f;  // the forest floor's life (game_forest_ground.cpp): litter, tufts, ferns, wildflowers and mushrooms; the shores' reeds, pebbles and glints; and how far the wood's regional character (pine, dell, oak, meadow) tints the light and air
    float forestWildlife = 1.f;                    // the home forest's ambient life (game_forest_wildlife.cpp, live sprites, no loot): butterflies over the meadows, songbirds in the oaks, falling leaves; 0 = none
    float desertTiles = 1.f;                       // the desert's dunes drawn from tile pieces (art/desert_tiles.hpp: lee shade, lit slope, crest line, ripples; riverbeds as clay tiles) instead of the baked layer below; 0 = the baked layer
    float desertDetail = 1.f;                      // dune light and shade (game_render_world.cpp, drawn only): strength of the lit crests and the lee shadows, 0 = off
    float snowDetail = 1.f;                        // snowfield ground detail (game_render_world.cpp, drawn only, never part of the terrain): strength of the world-space drifts and ripples, 0 = off
    float mFaces = 1.f;                            // the mountains' rock faces (art/mountain_face.hpp, game_render_world.cpp, drawn only): 1 = baked faces with rounded, ragged ends and a lit top, 0 = the old plain block
    float mLedges = 0.f, mLedgeCut = 0.48f;        // the mountains' ledges (the plateau pass, worldgen.hpp 5c, on stone and meadow): 0 = none (the default: the ledges need an in-game look before they are switched on), 1 = on; the cut on their shape field (higher = fewer); their size and outlines follow sPlatFreq / sPlatWarp / sPlatMin
};
struct World {
    WorldTune tune;  // see WorldTune
    uint8_t tile[MH][MW];
    uint8_t biome[MH][MW];
    bool solid[MH][MW];
    uint8_t snowTrail[MH][MW];  // the snowfield's trails (1 = a trail tile), kept for the renderer: trampled snow and a berm along its sides
    uint8_t snowForest[MH][MW], snowSlope[MH][MW];  // the snowfield's forest and drifted-slope zone weights (0..255), kept for the renderer: the ground detail and the wind streaks fade in the forest and are strongest on the slopes
    uint8_t plank[MH][MW];    // the v2 swamp's boardwalks: 1 on a trail tile that crosses water (a stream, a pool, a bog); the tile stays plain trail ground, the renderer lays planks over it
    uint8_t wadi[MH][MW];     // the desert's dry riverbeds (GEN_V2_DESERT): 255 on a bed's centre line, falling to 0 four tiles out; >= 128 is the bed itself (sand, drawn as cracked mud), the rest its banks, which plants favour
    uint8_t desFlat[MH][MW], desRock[MH][MW];  // the v2 desert's hardpan-flat and badlands weights per tile (0..255), for the renderer's ground detail
    float duneAng = 0.f;                       // the direction the dune crests are laid in (radians): the renderer's wind ripples run the same way
    // the dune light again, DUNE_SUB x DUNE_SUB samples to a tile (row-major, (MW*DUNE_SUB) wide), so that the renderer's lit slopes and lee shadows follow the crests
    // instead of the tile grid; duneTone[][] is the same field at each tile's centre. Empty outside the v2 desert.
    static constexpr int DUNE_SUB = 4;
    std::vector<int8_t> duneHi;
    std::vector<uint8_t> duneRamp;  // and, at the same resolution, how far up its windward slope each dune sample lies: 0 = not dune (or the lee), 1..255 = foot .. crest
    int8_t duneTone[MH][MW];
    void clearTone(int x, int y) {  // no dune light on this tile (a riverbed, a mesa): both resolutions
        duneTone[y][x] = 0;
        if (duneHi.empty()) return;
        for (int j = 0; j < DUNE_SUB; j++)
            for (int i = 0; i < DUNE_SUB; i++) {
                const size_t k = (size_t)(y * DUNE_SUB + j) * MW * DUNE_SUB + x * DUNE_SUB + i;
                duneHi[k] = 0;
                if (!duneRamp.empty()) duneRamp[k] = 0;
            }
    }  // the desert's dune light (GEN_V2_DESERT): +1..100 = a lit slope towards a crest, -1..-100 = the lee shadow behind it, 0 = flat; read only by the renderer
    uint8_t mtAlt[MH][MW];  // the v2 mountains' altitude at every tile, 0..255 for 0..1 (the dev UI draws its tree-line / snow-line overlay from it); zero elsewhere
    uint8_t plat[MH][MW];  // snow plateaus (worldgen.hpp, 5c): 1 = raised ground, 2 = a ramp up to it, 0 = everything else
    uint8_t edge[MH][MW];  // the lip of a plateau: bit 0..3 = a strip EDGE_W pixels wide along the north / east / south / west side of the tile that stops walking (blocked)
    bool occ[MH][MW];  // tall things that stop light: buildings, huts, caves, boulders, cliffs (buildOccluders, worldgen.hpp)
    std::vector<Prop> props;  // sorted by y once generation is done
    std::vector<Glade> glades;  // the home forest's clearings (empty on every other map)
    std::vector<FlowerField> fields;  // the home forest's flower fields (empty on every other map)
    uint32_t genOff = GEN_DEFAULT;  // GenOff bits for the next generate()
    std::vector<std::pair<int, int>> outpostTiles;  // the desert's off-trail waterholes and ruined colonnades (GEN_V2_DESERT), as tiles: nothing reads them but the checks
    uint32_t genCount = 0;          // how many times generate() has run: the renderer's baked ground detail is only good for the generation it was baked from
    std::vector<float> homeDens;  // the home map's forest density field, MW x MH (filled by generate; the tests read it)
    std::vector<Decor> decor;  // sorted by y
    std::vector<ResNode> nodes;  // sorted by y
    std::vector<Landmark> landmarks;
    std::vector<Lantern> lanterns;
    std::vector<Camp> camps;  // the abandoned camps of this map, lit or not
    float gladeX = -1.f, gladeY = -1.f;  // the Wisp Glade's stone (the swamp), -1 = none: the wisps drift round it, a cold light stands on it at night
    std::vector<Lantern> glowCaps;       // the glade's luminous toadstools (x, y of the glow, strength): their night glow is drawn live
    std::vector<int> pierTiles;  // the Trapper's dock: the tiles (y * MW + x) of its pier, laid as a boardwalk over the lagoon once the swamp's own boardwalks are settled
    float lairX = -1.f, lairY = -1.f;  // where the biome's boss waits when the generator chose a place for it (the swamp's gator den); -1 = the middle of the map
    float arenaX = -1.f, arenaY = -1.f, arenaR = 0.f;  // the boss's arena (world pixels): a ring of reeds round the den with a pool in the middle; the boss does not follow the hunter out of it (arenaR 0 = none)
    V2 village, hut, door, keeper, fire, spawn, questGiver;
    V2 hub[B_COUNT];  // the trail-head / main landmark of each biome
    uint32_t seed = 7;
    int greatLake = 0;                      // the snowfield's great frozen lake: made (1) or not (0), and where (tile centre, radii in tiles)
    float greatLakeBox[4] = {0, 0, 0, 0};
    int mapId = B_HOME;  // which map is active (a Biome id: B_HOME is the original map; MAP_INT0 + building = a building interior)
    // ---- building interiors (interiors.hpp): a small room generated into the same arrays
    struct Npc {
        int kind;  // BuildingKind of the building the NPC works in
        V2 pos;
    };
    std::vector<Npc> npcs;
    std::vector<V2> stations;  // spots that open the building's service (besides the NPC): anvil, tanning rack, workbench...
    V2 exitPos;                // the doormat: standing here offers LEAVE
    V2 roomCenter;             // the camera is fixed on this while inside
    bool isInterior() const { return mapId >= B_COUNT; }  // a building interior or a delve: no outside state of its own
    int interiorKind() const { return mapId - B_COUNT; }
    // ---- delves (delve.hpp): the Abandoned Mine and the four levels of the Frozen Dungeon, instance maps in the same arrays
    bool isDelve() const { return mapId >= B_COUNT + 8; }
    int delveId() const { return mapId - (B_COUNT + 8); }
    std::vector<DSpawn> dsp;
    std::vector<DLight> lights;
    V2 stairsDn, stairsUp;     // the stairs of a dungeon level
    int endlessFloor = 1;      // the floor the Endless Depths generator builds next (delve/endless.hpp)
    V2 gate;                   // on the mountain / snow maps: where E enters the mine / the dungeon (x < 0: none)
    V2 hportal = V2(-99999.f, -99999.f);  // the Homestead Portal (town: the way in, homestead: the way back) and the market stall
    V2 bossPos;                // the Frostbound King's spot in the throne room
    V2 bossDoor;               // the door of the throne room (opens once the antechamber is crossed)

    float pixW() const { return MW * TS; }
    float pixH() const { return MH * TS; }
    // the original map's pixel rectangle
    float coreX0() const { return COX * TS; }
    float coreY0() const { return COY * TS; }
    float coreX1() const { return (COX + CW) * TS; }
    float coreY1() const { return (COY + CH) * TS; }

    // deep water (lakes, bog): blocks movement, splashes projectiles
    bool water(int tx, int ty) const { return tx >= 0 && ty >= 0 && tx < MW && ty < MH && tileDeep(tile[ty][tx]); }
    bool tileIs(int tx, int ty, uint8_t t) const { return tx >= 0 && ty >= 0 && tx < MW && ty < MH && tile[ty][tx] == t; }
    bool plankAt(float x, float y) const {  // a boardwalk under this point (the swamp)
        const int tx = (int)floorf(x / TS), ty = (int)floorf(y / TS);
        return tx >= 0 && ty >= 0 && tx < MW && ty < MH && plank[ty][tx] != 0;
    }
    // the swamp's murk in three depths, by the distance to dry ground (what the renderer's water gradient shows): 1 shallows, 2 water, 3 deep; 0 elsewhere
    mutable std::vector<uint8_t> murkD;
    mutable uint32_t murkGen = 0;
    int murkDepthAt(int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= MW || ty >= MH || tile[ty][tx] != T_MURK) return 0;
        if (murkD.empty() || murkGen != genCount) {
            murkGen = genCount;
            murkD.assign((size_t)MW * MH, 0);
            std::vector<uint8_t> d((size_t)MW * MH, 0);
            const int INF = 250;
            auto wet = [&](int x, int y) { return tile[y][x] == T_MURK || tile[y][x] == T_BOG; };
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) d[(size_t)y * MW + x] = wet(x, y) ? INF : 0;
            auto at = [&](int x, int y) -> int { return x < 0 || y < 0 || x >= MW || y >= MH ? INF : d[(size_t)y * MW + x]; };
            for (int y = 0; y < MH; y++)  // 3-4 chamfer distance in thirds of a tile, as the renderer's water gradient uses
                for (int x = 0; x < MW; x++) {
                    int v = at(x, y);
                    if (v == 0) continue;
                    d[(size_t)y * MW + x] = (uint8_t)std::min({v, at(x - 1, y) + 3, at(x, y - 1) + 3, at(x - 1, y - 1) + 4, at(x + 1, y - 1) + 4, INF});
                }
            for (int y = MH - 1; y >= 0; y--)
                for (int x = MW - 1; x >= 0; x--) {
                    int v = at(x, y);
                    if (v == 0) continue;
                    d[(size_t)y * MW + x] = (uint8_t)std::min({v, at(x + 1, y) + 3, at(x, y + 1) + 3, at(x + 1, y + 1) + 4, at(x - 1, y + 1) + 4, INF});
                }
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++)
                    if (tile[y][x] == T_MURK) murkD[(size_t)y * MW + x] = d[(size_t)y * MW + x] <= 4 ? 1 : d[(size_t)y * MW + x] >= 10 ? 3 : 2;
        }
        return murkD[(size_t)ty * MW + tx];
    }
    int murkDepthAtPos(float x, float y) const { return murkDepthAt((int)floorf(x / TS), (int)floorf(y / TS)); }
    // how much faster (shallows) or slower (deep murk) than the plain murk speed you wade here
    float murkSpeedMul(float x, float y) const {
        const int d = murkDepthAtPos(x, y);
        if (d == 0 || tune.wDepth < 0.001f) return 1.f;
        return 1.f + tune.wDepth * ((d == 1 ? 1.207f : d == 3 ? 0.76f : 1.f) - 1.f);
    }
    uint8_t tileAt(float x, float y) const {
        int tx = (int)floorf(x / TS), ty = (int)floorf(y / TS);
        tx = tx < 0 ? 0 : (tx >= MW ? MW - 1 : tx);
        ty = ty < 0 ? 0 : (ty >= MH ? MH - 1 : ty);
        return tile[ty][tx];
    }
    int biomeAtPos(float x, float y) const {
        int tx = (int)floorf(x / TS), ty = (int)floorf(y / TS);
        tx = tx < 0 ? 0 : (tx >= MW ? MW - 1 : tx);
        ty = ty < 0 ? 0 : (ty >= MH ? MH - 1 : ty);
        return biome[ty][tx];
    }
    // desert mesas: a wall of rock beside the ground, a mesa's top or the rock face under one
    bool mesaWallAt(int x, int y) const {
        if (x < 0 || y < 0 || x >= MW || y >= MH) return false;
        if (plat[y][x] == 1) return true;
        return tile[y][x] == T_CLIFF && ((y >= 1 && plat[y - 1][x] == 1) || (y >= 2 && plat[y - 2][x] == 1));
    }
    // a floor between two mesa walls: plain ground with a wall within three tiles on both sides along its row (a corridor at most four wide); dl / dr = the tiles to them
    bool slotRaw(int x, int y, int* dl = nullptr, int* dr = nullptr) const {
        if (x < 0 || y < 0 || x >= MW || y >= MH || plat[y][x] != 0 || tile[y][x] == T_CLIFF) return false;
        int l = 0, r = 0;
        for (int k = 1; k <= 3 && !l; k++) {
            if (mesaWallAt(x - k, y)) l = k;
            else if (x - k < 0 || plat[y][x - k] != 0 || tile[y][x - k] == T_CLIFF) return false;
        }
        for (int k = 1; k <= 3 && !r; k++) {
            if (mesaWallAt(x + k, y)) r = k;
            else if (x + k >= MW || plat[y][x + k] != 0 || tile[y][x + k] == T_CLIFF) return false;
        }
        if (!l || !r || l + r - 1 > 4) return false;
        if (dl) *dl = l;
        if (dr) *dr = r;
        return true;
    }
    bool slotFloor(int x, int y, int* dl = nullptr, int* dr = nullptr) const { return slotRaw(x, y, dl, dr) && (slotRaw(x, y - 1) || slotRaw(x, y + 1)); }
    float coldAt(int x, int y) const;  // 0 .. 1, the snowfield's cold: 0 at the fisher's hut, rising with the distance from it (worldgen.hpp)
    bool solidTile(int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= MW || ty >= MH) return true;
        return solid[ty][tx] || tileSolid(tile[ty][tx]);
    }
    bool blocked(float x, float y, float r) const {
        int x0 = (int)floorf((x - r) / TS), x1 = (int)floorf((x + r) / TS);
        int y0 = (int)floorf((y - r) / TS), y1 = (int)floorf((y + r) / TS);
        for (int ty = y0; ty <= y1; ty++)
            for (int tx = x0; tx <= x1; tx++)
                if (solidTile(tx, ty)) return true;
                else if (edge[ty][tx] && edgeHit(tx, ty, x - r, y - r, x + r, y + r)) return true;
        return false;
    }
    // does the box overlap the lip strips of tile (tx,ty)? (the tile itself is walkable: only the strip along each lipped side stops)
    bool edgeHit(int tx, int ty, float bx0, float by0, float bx1, float by1) const {
        const uint8_t e = edge[ty][tx];
        const float l = (float)(tx * TS), t = (float)(ty * TS), rr = l + TS, bb = t + TS;
        auto ov = [&](float ax0, float ay0, float ax1, float ay1) { return bx1 > ax0 && bx0 < ax1 && by1 > ay0 && by0 < ay1; };
        return ((e & 1) && ov(l, t, rr, t + EDGE_W)) || ((e & 2) && ov(rr - EDGE_W, t, rr, bb)) || ((e & 4) && ov(l, bb - EDGE_W, rr, bb)) || ((e & 8) && ov(l, t, l + EDGE_W, bb));
    }
    // Does a tile stop sight? Trees, rocks, buildings and walls do (a felled tree stops blocking at once, with the collision grid); open
    // water and open ground do not.
    bool sightBlock(int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= MW || ty >= MH) return true;
        if (tileDeep(tile[ty][tx])) return false;
        return solid[ty][tx] || tileSolid(tile[ty][tx]);
    }
    // How many sight-blocking tiles lie between two points (the tiles the two points stand on are not counted).
    int coverBetween(V2 a, V2 b) const {
        const int ax = (int)(a.x / TS), ay = (int)(a.y / TS), bx = (int)(b.x / TS), by = (int)(b.y / TS);
        const float len = hypotf(b.x - a.x, b.y - a.y);
        const int steps = std::max(1, (int)(len / 6.f));
        int n = 0, lx = ax, ly = ay;
        for (int i = 1; i < steps; i++) {
            const int tx = (int)((a.x + (b.x - a.x) * i / steps) / TS), ty = (int)((a.y + (b.y - a.y) * i / steps) / TS);
            if ((tx == lx && ty == ly) || (tx == ax && ty == ay) || (tx == bx && ty == by)) { lx = tx; ly = ty; continue; }
            lx = tx; ly = ty;
            if (sightBlock(tx, ty)) n++;
        }
        return n;
    }
    void markSolidAt(float x, float y) {
        int tx = (int)(x / TS), ty = (int)(y / TS);
        if (tx >= 0 && ty >= 0 && tx < MW && ty < MH) solid[ty][tx] = true;
    }

    void generate(uint32_t sd, int map = B_HOME) {
        genCount++;
        outpostTiles.clear();
        seed = sd;
        mapId = map;
        props.clear();
        glades.clear();
        fields.clear();
        decor.clear();
        nodes.clear();
        landmarks.clear();
        lanterns.clear();
        camps.clear();
        lairX = lairY = -1.f;
        arenaX = arenaY = -1.f; arenaR = 0.f;
        pierTiles.clear();
        gladeX = gladeY = -1.f;
        glowCaps.clear();
        npcs.clear();
        stations.clear();
        dsp.clear();
        lights.clear();
        gate = stairsDn = stairsUp = bossPos = bossDoor = V2(-1, -1);
        hportal = V2(-99999.f, -99999.f);
        memset(solid, 0, sizeof(solid));
        memset(occ, 0, sizeof(occ));
        memset(plat, 0, sizeof(plat));
        memset(mtAlt, 0, sizeof(mtAlt));
        memset(edge, 0, sizeof(edge));
        memset(snowTrail, 0, sizeof(snowTrail));
        memset(snowForest, 0, sizeof(snowForest));
        memset(snowSlope, 0, sizeof(snowSlope));
        memset(duneTone, 0, sizeof(duneTone));
        memset(wadi, 0, sizeof(wadi));
        memset(plank, 0, sizeof(plank));
        duneHi.clear();
        duneRamp.clear();
        memset(desFlat, 0, sizeof(desFlat));
        memset(desRock, 0, sizeof(desRock));
        duneAng = 0.f;
        memset(biome, 0, sizeof(biome));
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) tile[y][x] = T_GRASS;
        if (map == B_HOME) generateCore();
        generateMap(map);  // worldgen.hpp: the home map's gates and forest, or a whole biome map
        thinTrees();       // worldgen.hpp: no oaks or pines standing on top of each other
        // a branch whose tree was thinned out would lie alone: drop it
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const ResNode& n) { return n.kind == RN_BRANCH && !nearTree(n.x, n.y, 48.f); }), nodes.end());
        fitRocks();        // worldgen.hpp: every rock blocks as wide as its sprite is, where there is room
        repairReach();     // worldfix.hpp: the hub, landmarks and gates can all be walked to (a random seed may cut one off)
        levelStrandedLedges();  // worldfix.hpp: (the mountains' ledges, when switched on) one the hunter cannot climb is not worth keeping
        buildOccluders();  // worldgen.hpp: what stops light (game_light.cpp)
        std::sort(props.begin(), props.end(), [](const Prop& a, const Prop& b) { return a.y < b.y; });
        spreadFlowers();   // the flowers the generators dropped become small clusters
        spreadBlades();    // tall blade grass in the open meadow
        spreadIceHoles();  // the seals' breathing holes in the frozen lakes
        spreadDens();      // the arctic foxes' dens in the snowfields
        spreadCypressKnees();  // the cones round a swamp cypress's foot
        std::sort(decor.begin(), decor.end(), [](const Decor& a, const Decor& b) { return a.y < b.y; });
        std::sort(nodes.begin(), nodes.end(), [](const ResNode& a, const ResNode& b) { return a.y < b.y; });
    }

    // Arctic fox dens (D_DEN): a drift of snow with a dark opening, tucked in beside trees and rocks in the snowfields (the foxes sleep in them by day).
    // A tile gets one by a hash of its own position (the shared random stream is untouched), only on plain snow with some cover close by.
    void spreadDens() {
        if (mapId != B_SNOW) return;
        const uint32_t S = seed + (uint32_t)mapId * 31u + 6401u;
        for (int ty = 6; ty < MH - 6; ty++)
            for (int tx = 6; tx < MW - 6; tx++) {
                const uint8_t t = tile[ty][tx];
                if ((t != T_SNOW && t != T_SNOWP) || solid[ty][tx] || inTown(tx * (float)TS, ty * (float)TS, 48.f)) continue;
                if ((hash2(tx, ty, S) & 0xFFFF) >= (uint32_t)(0.007f * 65536.f)) continue;
                int cover = 0;
                bool plain = true;
                for (int dy = -2; dy <= 2; dy++)
                    for (int dx = -2; dx <= 2; dx++) {
                        cover += sightBlock(tx + dx, ty + dy) && (dx || dy);
                        const uint8_t o = tile[ty + dy][tx + dx];
                        plain = plain && (o == T_SNOW || o == T_SNOWP || solid[ty + dy][tx + dx]);
                    }
                if (cover < 2 || !plain || solid[ty][tx]) continue;
                const uint32_t h = hash2(tx, ty, S + 1u);
                decor.push_back({D_DEN, tx * (float)TS + 4.f + (h & 0xFF) / 255.f * 8.f, ty * (float)TS + 12.f + ((h >> 8) & 0xFF) / 255.f * 3.f, 0.f});
            }
    }

    // Breathing holes (D_ICEHOLE) in the frozen lakes of the snow biome: the seals bask beside them and slip down them when startled. A tile gets
    // one by a hash of its own position (the shared random stream is untouched), only where it and its 8 neighbours are all ice.
    void spreadIceHoles() {
        if (mapId != B_SNOW) return;
        const uint32_t S = seed + (uint32_t)mapId * 31u + 6301u;
        for (int ty = 1; ty < MH - 1; ty++)
            for (int tx = 1; tx < MW - 1; tx++) {
                if (tile[ty][tx] != T_ICE || slotFloor(tx, ty) || (hash2(tx, ty, S) & 0xFFFF) >= (uint32_t)(0.022f * 65536.f)) continue;  // (a gorge's ice floor has none)
                bool inner = true;
                for (int dy = -1; dy <= 1 && inner; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if (tile[ty + dy][tx + dx] != T_ICE) { inner = false; break; }
                if (inner) decor.push_back({D_ICEHOLE, tx * (float)TS + TS * 0.5f, ty * (float)TS + TS * 0.5f, 0.f});
            }
    }

    // Tall blade grass (D_BLADES): a clump that stands about waist high on the player, in open grass only. A tile gets one by a hash of its own
    // position (no shared random stream, so every other thing on an existing seed's map is unchanged), and only if the tile and all 8 of its
    // neighbours are plain grass: none by water, banks, paths, cobbles, rocks or buildings. Dark grass (the forest floor) gets fewer.
    void spreadBlades() {
        const uint32_t S = seed + (uint32_t)mapId * 31u + 6101u;
        for (int ty = 1; ty < MH - 1; ty++)
            for (int tx = 1; tx < MW - 1; tx++) {
                const uint8_t t = tile[ty][tx];
                if (t != T_GRASS && t != T_DARK) continue;
                if (solid[ty][tx] || occ[ty][tx]) continue;
                const float chance = t == T_GRASS ? 0.040f : 0.022f;
                if ((hash2(tx, ty, S) & 0xFFFF) >= (uint32_t)(chance * 65536.f)) continue;
                bool open = true;
                for (int dy = -1; dy <= 1 && open; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        const uint8_t n = tile[ty + dy][tx + dx];
                        if ((n != T_GRASS && n != T_DARK) || solid[ty + dy][tx + dx]) { open = false; break; }
                    }
                if (!open) continue;
                const uint32_t h = hash2(tx, ty, S + 1u);
                decor.push_back({D_BLADES, tx * (float)TS + 3.f + (h & 0xFF) / 255.f * 10.f, ty * (float)TS + 12.f + ((h >> 8) & 0xFF) / 255.f * 3.f, ((h >> 16) & 0xFFFF) / 65535.f * 6.28f});
            }
    }

    // Meadow flowers grow in small clusters, each inside ONE tile. Every flower the generators dropped (decor kind 0-2) is kept or dropped
    // with a coin flip and, if kept, becomes a cluster of 3-5 blossoms (kind 0 = orange, 1 = cream, mostly one colour per cluster) that
    // all stay inside the tile the first one stands on, a few pixels apart. This runs after generation and uses its own generator seeded
    // from the flower's position, so the world's random stream (trees, rocks, animals) is untouched.
    void spreadFlowers() {
        std::vector<Decor> out;
        out.reserve(decor.size());
        for (const Decor& d : decor) {
            if (d.kind > D_FLOWER2) { out.push_back(d); continue; }
            Rng q(((uint32_t)(d.x * 31.f) * 2654435761u) ^ ((uint32_t)(d.y * 17.f) * 40503u) ^ (seed * 977u + 5u));
            if (q.chance(0.5f)) continue;  // thin them out: clusters, not carpets
            const int tx = std::min(MW - 1, std::max(0, (int)(d.x / TS))), ty = std::min(MH - 1, std::max(0, (int)(d.y / TS)));
            if (solid[ty][tx]) { out.push_back(d); continue; }
            const float x0 = tx * (float)TS + 2.5f, x1 = tx * (float)TS + 13.5f, y0 = ty * (float)TS + 6.f, y1 = ty * (float)TS + 15.f;  // where a blossom may stand
            const int n = q.irange(3, 5), main = q.irange(0, 1);
            const float cx = std::min(x1, std::max(x0, d.x)), cy = std::min(y1, std::max(y0, d.y));
            const size_t first = out.size();
            out.push_back({main, cx, cy, d.ph});
            for (int i = 1; i < n; i++)
                for (int tries = 0; tries < 8; tries++) {  // a free spot at least 3.5 px from the others, so the blossoms do not sit on each other
                    const float fx = std::min(x1, std::max(x0, cx + q.range(-5.f, 5.f))), fy = std::min(y1, std::max(y0, cy + q.range(-4.f, 4.f)));
                    bool free = true;
                    for (size_t k = first; k < out.size(); k++)
                        if (fabsf(out[k].x - fx) < 3.5f && fabsf(out[k].y - fy) < 3.5f) free = false;
                    if (!free) continue;
                    out.push_back({q.chance(0.75f) ? main : 1 - main, fx, fy, q.f() * 6.28f});
                    break;
                }
        }
        decor.swap(out);
    }

    // The original map. This is the pre-expansion generator, unchanged except that every position is
    // shifted by the core offset so the random sequence (and therefore the start area) is identical.
    void generateCore() {
        Rng r(seed * 7919u + 13);
        const float vx = 44, vy = 30;
        const float OX = COX * TS, OY = COY * TS;
        auto T = [&](int x, int y) -> uint8_t& { return tile[COY + y][COX + x]; };
        auto Sd = [&](int x, int y) -> bool& { return solid[COY + y][COX + x]; };
        village = V2(vx * TS + 8 + OX, vy * TS + 8 + OY);

        struct Lake {
            float cx, cy, rx, ry;
        } lakes[] = {{16, 13, 9, 5.5f}, {70, 46, 11, 6.5f}, {72, 12, 7, 4.5f}, {13, 47, 8, 5.5f}, {34, 53, 5, 3.5f}, {58, 8, 3.5f, 2.5f}};
        for (int ty = 0; ty < CH; ty++)
            for (int tx = 0; tx < CW; tx++) {
                uint8_t t = T_GRASS;
                if (fbm(tx * 0.08f, ty * 0.08f, seed + 1) > 0.6f) t = T_DARK;
                for (auto& l : lakes) {
                    float dx = (tx - l.cx) / l.rx, dy = (ty - l.cy) / l.ry;
                    float d = dx * dx + dy * dy + (fbm(tx * 0.22f, ty * 0.22f, seed + 7) - 0.5f) * 0.8f;
                    if (d < 1.f) t = T_WATER;
                }
                T(tx, ty) = t;
            }
        // village plaza + dirt paths
        for (int ty = 0; ty < CH; ty++)
            for (int tx = 0; tx < CW; tx++) {
                float d = hypotf(tx - vx, (ty - vy) * 1.15f);
                float th = 6.3f + (vnoise(tx * 0.5f, ty * 0.5f, seed + 3) - 0.5f) * 2.2f;
                if (d < th) T(tx, ty) = T_DIRT;
            }
        int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (int k = 0; k < 4; k++)
            for (int i = 5; i < 30; i++) {
                float wig = sinf(i * 0.37f + k * 2.1f) * 1.6f;
                int px = (int)(vx + dirs[k][0] * i + (dirs[k][0] ? 0 : wig));
                int py = (int)(vy + dirs[k][1] * i + (dirs[k][1] ? 0 : wig));
                for (int a = 0; a < 2; a++)
                    for (int b = 0; b < 2; b++) {
                        int x = px + a, y = py + b;
                        if (x > 1 && y > 1 && x < CW - 2 && y < CH - 2 && T(x, y) != T_WATER) T(x, y) = T_DIRT;
                    }
            }

        // village props
        int htx = 42, hty = 25;
        hut = V2((htx + 1.5f) * TS + OX, (hty + 2) * TS + OY);
        for (int y = hty; y < hty + 2; y++)
            for (int x = htx; x < htx + 3; x++) Sd(x, y) = true;
        props.push_back({P_HUT, hut.x, hut.y, 0});
        door = V2(hut.x, hut.y + 12);
        keeper = V2(hut.x + 40, hut.y + 8);
        fire = V2(hut.x + 76, hut.y + 40);
        spawn = V2(hut.x, hut.y + 48);
        questGiver = V2(fire.x - 40, fire.y + 34);  // the elder sits south-west of the campfire, clear of the merchant
        props.push_back({P_FIRE, fire.x, fire.y, 0});
        markSolidAt(fire.x, fire.y - 3);
        props.push_back({P_CRATE, hut.x - 40, hut.y + 4, 0});
        markSolidAt(hut.x - 40, hut.y + 2);
        props.push_back({P_BARREL, hut.x - 56, hut.y + 6, 0});
        markSolidAt(hut.x - 56, hut.y + 4);
        props.push_back({P_SIGN, hut.x - 26, hut.y + 20, 0});
        markSolidAt(hut.x - 26, hut.y + 18);
        props.push_back({P_CRATE, hut.x - 38, hut.y - 10, 0});

        // trees, rocks, decor
        for (int ty = 0; ty < CH; ty++)
            for (int tx = 0; tx < CW; tx++) {
                uint8_t t = T(tx, ty);
                const float bx = OX + tx * TS, by = OY + ty * TS;
                if (t == T_WATER || Sd(tx, ty)) continue;
                float dv = hypotf(tx - vx, ty - vy);
                if (t == T_DIRT || dv < 9) {
                    if (t != T_DIRT && r.chance(0.04f))
                        decor.push_back({r.chance(0.5f) ? 3 : r.irange(0, 2), bx + r.range(2, 14), by + r.range(6, 15), r.f() * 6.28f});
                    continue;
                }
                float ff = fbm(tx * 0.08f, ty * 0.08f, seed + 1);
                float pTree = 0.014f + 0.36f * std::min(1.f, std::max(0.f, (ff - 0.5f) / 0.2f));
                if (r.chance(pTree)) {
                    int kind = (t == T_DARK) ? (r.chance(0.55f) ? P_PINE : P_OAK0) : (r.chance(0.12f) ? P_PINE : (r.chance(0.5f) ? P_OAK0 : P_OAK1));
                    props.push_back({kind, bx + 8.f + r.range(-2, 2), by + 15.f, r.f() * 6.28f});
                    Sd(tx, ty) = true;
                    continue;
                }
                if (r.chance(0.007f)) {
                    props.push_back({r.chance(0.6f) ? P_ROCK0 : P_ROCK1, bx + 8.f, by + 14.f, 0});
                    Sd(tx, ty) = true;
                    continue;
                }
                if (r.chance(0.011f)) {
                    decor.push_back({6 + r.irange(0, 1), bx + 8.f, by + 15.f, r.f() * 6.28f});
                    continue;
                }
                if (r.chance(0.085f)) {
                    float roll = r.f();
                    int kind = roll < 0.3f ? r.irange(0, 2) : roll < 0.82f ? 3 : roll < 0.9f ? (t == T_DARK ? 4 : 3) : 5;
                    decor.push_back({kind, bx + r.range(2, 14), by + r.range(6, 15), r.f() * 6.28f});
                }
            }
        for (int ty = 0; ty < CH; ty++)
            for (int tx = 0; tx < CW; tx++) biome[COY + ty][COX + tx] = B_HOME;
    }

    void generateMap(int map);  // worldgen.hpp
    void thinTrees();           // worldgen.hpp
    void spreadCypressKnees();  // worldgen.hpp: the swamp's cypress knees, after the trees are thinned
    void fitRocks();            // worldgen.hpp
    int repairReach();          // worldfix.hpp: opens a way to anything the hunter cannot reach; returns what is still cut off
    int levelStrandedLedges();  // worldfix.hpp: a mountain ledge no ramp of which the hunter can walk to from the hub becomes plain rock again; returns how many
    int repairLeft = 0;         // ...and the same number, kept for the caller (Game::findSoundSeed)
    void buildOccluders();      // worldgen.hpp
    // true when a standing tree (oak, pine, spruce, dead or bare tree) is within maxDist px of the point: where fallen branches may lie
    bool nearTree(float x, float y, float maxDist) const {
        for (const Prop& p : props) {
            if (p.kind != P_OAK0 && p.kind != P_OAK1 && p.kind != P_PINE && p.kind != P_SNOWPINE && p.kind != P_DEADTREE0 &&
                p.kind != P_DEADTREE1 && p.kind != P_BARETREE && p.kind != P_CYPRESS0 && p.kind != P_CYPRESS1)
                continue;
            const float dx = p.x - x, dy = p.y - y;
            if (dx * dx + dy * dy <= maxDist * maxDist) return true;
        }
        return false;
    }
    // true when something tall stands between the two points (the first 20 px from the start are ignored: a lamp on a wall lights outwards)
    bool lightBlocked(float x0, float y0, float x1, float y1) const {
        const float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
        const int steps = (int)(len / 5.f);
        for (int i = 4; i < steps; i++) {
            const float f = (float)i / steps;
            const int tx = (int)((x0 + dx * f) / TS), ty = (int)((y0 + dy * f) / TS);
            if (tx >= 0 && ty >= 0 && tx < MW && ty < MH && occ[ty][tx]) return true;
        }
        return false;
    }
    void setPropSolid(const Prop& p, bool v);  // a tree's tile, or all of a rock's tiles (felled and broken things stop blocking)
    void generateTown();        // worldgen.hpp: the central town on the home map
    // inside the town's rectangle (home map only), `margin` pixels more generous: no animal spawns or walks in, nothing grows there
    bool inTown(float x, float y, float margin = 0.f) const;
    void generateHomestead();   // homestead_gen.hpp: the player's sandbox map
    void generateInterior(int kind);  // interiors.hpp: the inside of one town building
    void generateDelve(int id);       // delve.hpp: the mine / one dungeon level

    // colour of a tile / prop on the minimap
    static u32 miniTileColor(uint8_t t) {
        switch (t) {
            case T_DARK: return HEX(0x3e8a30);
            case T_SHALLOW: return HEX(0x00a8ec);
            case T_BANK: return HEX(0x6a4a2a);
            case T_LAKE_SHALLOW: return HEX(0x38a8f4);
            case T_LAKE_MID: return HEX(0x3077f3);
            case T_LEAF: return HEX(0x84602e);
            case T_MOSS: return HEX(0x2f6b46);
            case T_NEEDLES: return HEX(0x65503d);
            case T_ROOTS: return HEX(0x3a2c22);
            case T_DIRT: return HEX(0xb08556);
            case T_WATER: return HEX(0x1a6cc8);
            case T_SAND: return HEX(0xdcc07a);
            case T_DUNE: return HEX(0xc9a45c);
            case T_MUD: return HEX(0x6b5438);
            case T_MURK: return HEX(0x4a6b44);
            case T_BOG: return HEX(0x2e4535);
            case T_SNOW: return HEX(0xeaf1f7);
            case T_SNOWP: return HEX(0xd3e0ec);
            case T_ICE: return HEX(0x9fd0ea);
            case T_STONE: return HEX(0x858893);
            case T_CLIFF: return HEX(0x55586a);
            case T_COBBLE: return HEX(0xa49a88);
            case T_VOID: return HEX(0x000000);
            case T_WALL: case T_WALLT: return HEX(0x6a4a30);
            case T_FLOORW: case T_FLOORS: case T_FLOORT: case T_RUG: case T_MAT: return HEX(0xb08556);
            default: return HEX(0x5aa63f);
        }
    }

    // the whole map as one pixel per tile (props on top when withProps): what the minimap below averages, and what the dev panel previews
    Img tileMap(bool withProps = true) const {
        Img full(MW, MH);
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++) full.set(x, y, miniTileColor(tile[y][x]));
        if (withProps)
        for (auto& p : props) {
            int x = (int)(p.x / TS), y = (int)(p.y / TS);
            u32 c = 0;
            switch (p.kind) {
                case P_OAK0: case P_OAK1: case P_PINE: c = HEX(0x24602a); break;
                case P_ROCK0: case P_ROCK1: c = HEX(0x8d929e); break;
                case P_SNOWPINE: c = HEX(0x4d7d6c); break;
                case P_BLD0: case P_BLD1: case P_BLD2: case P_BLD3: case P_BLD4: case P_BLD5: c = HEX(0x8a4a24); break;
                case P_DEADTREE0: case P_DEADTREE1: case P_WITCHTREE: c = HEX(0x3a2f24); break;
                case P_CYPRESS0: case P_CYPRESS1: c = HEX(0x2b4a30); break;
                case P_ELDERCYPRESS: c = HEX(0x1f4a2a); break;
                case P_GATORDEN: c = HEX(0x8a7a48); break;
                case P_DROWNEDCHAPEL: c = HEX(0x8c9692); break;
                case P_TRAPPERSHED: c = HEX(0x7a5a36); break;
                case P_PUNT: c = HEX(0x5a4228); break;
                case P_WISPSTONE: c = HEX(0x4cc4b4); break;
                case P_GLOWCAP: continue;
                case P_CACTUS0: case P_CACTUS1: case P_PALM: c = HEX(0x4f9a52); break;
                default: break;
            }
            if (c) full.set(x, y, c);
        }
        return full;
    }

    // minimap image: MM_W x MM_H, each pixel is the average of MM_DIV x MM_DIV tiles (props included)
    Img minimap() const {
        const Img full = tileMap();
        Img im(MM_W, MM_H);
        for (int y = 0; y < MM_H; y++)
            for (int x = 0; x < MM_W; x++) {
                int r = 0, g = 0, b = 0;
                for (int j = 0; j < MM_DIV; j++)
                    for (int i = 0; i < MM_DIV; i++) {
                        u32 c = full.get(x * MM_DIV + i, y * MM_DIV + j);
                        r += cR(c);
                        g += cG(c);
                        b += cB(c);
                    }
                int n = MM_DIV * MM_DIV;
                im.set(x, y, RGBA(r / n, g / n, b / n));
            }
        return im;
    }
};

#include "world/maps.hpp"
#include "world/worldgen.hpp"
#include "world/worldfix.hpp"
#include "world/interiors.hpp"
#include "delve/delve.hpp"
