// game_logic.cpp - the simulation core: start-up, new game, effects, biomes / weather / camera, the per-frame update.
// (the rest of the simulation: game_player.cpp, game_animals.cpp, game_save.cpp, game_inventory.cpp)
#include <cstdio>
#include <chrono>
#include <memory>
#include <fstream>
#include <random>
#include <sstream>
#include "core/game.hpp"
#include "core/logic_util.hpp"
#include "devui/dev_ui.hpp"

// ================================================================= platform bits
bool Game::init(bool headless) {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    // the window: the size it had last time (settings.txt), or 1200x675 the first time, shrunk to fit the screen's usable area
    int ww = 1600, wh = 900;  // (shrunk below to fit a smaller screen)
    bool wantFs = false;
    if (!headless) {
        readWindowSetting(ww, wh, wantFs);
        SDL_Rect ub;
        if (SDL_GetDisplayUsableBounds(0, &ub) == 0 && ub.w > 0 && ub.h > 80) {
            const float fit = std::min(1.f, std::min((float)ub.w / ww, (float)(ub.h - 40) / wh));  // (40: room for the title bar)
            ww = std::max(400, (int)(ww * fit));
            wh = std::max(225, (int)(wh * fit));
        }
    }
    winW = ww;
    winH = wh;
    win = SDL_CreateWindow("WILDWOOD HUNTER", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh, SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN);
    if (!win) {
        fprintf(stderr, "window failed: %s\n", SDL_GetError());
        return false;
    }
    LS = readHiResSetting() ? 2 : 1;
    cfg.hiRes = LS > 1;  // hi-res option (settings.txt): decides how the sprites and the canvas are built below
    if (!headless) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) {
        fprintf(stderr, "renderer failed: %s\n", SDL_GetError());
        return false;
    }
    if (LS > 1) SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");  // hi-res: the canvas is filtered when the window is not a whole multiple of it; sprites stay crisp
    canvas = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, LW * LS, LH * LS);
    if (!canvas && LS > 1) {  // this graphics driver refused the hi-res canvas: fall back to the normal one instead of crashing
        fprintf(stderr, "hi-res canvas failed (%s): using the normal resolution\n", SDL_GetError());
        LS = 1;
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
        canvas = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, LW, LH);
    }
    if (!canvas) {
        fprintf(stderr, "canvas failed: %s\n", SDL_GetError());
        return false;
    }
    if (wantFs) {
        fullscreen = true;
        SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    buildAssets(ren, A);
    world.generate(WORLD_SEED);
    initHarvest();
    miniTex = toTex(ren, world.minimap());
    audio.init();
    SDL_ShowCursor(SDL_DISABLE);
    for (int i = 0; i < FLAKES_MAX; i++) flakes.push_back({wrng.range(0, LW), wrng.range(0, LH), 0, 0, wrng.range(0, 6.28f), wrng.range(0.f, 1.f)});
    for (int i = 0; i < 30; i++) flies.push_back({rng.range(0, LW), rng.range(0, LH), rng.range(0, 6.28f), rng.range(0.6f, 1.4f)});
    recoverSave(savePath());
    std::ifstream t(savePath());
    hasSave = t.good();
    readSaveInfo();
    menuSel = hasSave ? 1 : 0;
    loadSettings();
    newGame();
    if (!headless) devui::init(*this);
    return true;
}

void Game::shutdown() {
    if (state != ST_TITLE) save();
    saveSettings();  // (window size and fullscreen are part of them)
    audio.shutdown();
    if (miniTex) SDL_DestroyTexture(miniTex);
    if (sharpTex) SDL_DestroyTexture(sharpTex);
    if (lightTex) SDL_DestroyTexture(lightTex);
    if (ppA) SDL_DestroyTexture(ppA);
    if (ppB) SDL_DestroyTexture(ppB);
    if (ppC) SDL_DestroyTexture(ppC);
    freeSnowDetail();
    freeDesertDetail();
    freeSwampEdge();
    if (canvas) SDL_DestroyTexture(canvas);
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
}

// ================================================================= helpers
// A new game builds a new world: a random seed (kept in the save, so Continue gets the same world back), checked first: a seed is only
// used when all five maps come out reachable (soundSeed). newGame() itself keeps the current seed, which is what the self-tests rely on.
// RANDOM_WORLDS = false brings back the one fixed world (WORLD_SEED).
void Game::beginNewGame() {
    newGameAsk = false;
    shapeWait = 3;  // a few frames of "SHAPING THE WORLD", then the work (buildNewWorld) runs from update()
}

// A seed is sound when each of its five overworld maps comes out of generation (which repairs what it can) with the hub, the
// landmarks and the gates all reachable on foot.
bool Game::soundSeed(uint32_t seed) const {
    static std::unique_ptr<World> w;
    if (!w) w.reset(new World());
    // How much wood and how many resource nodes a map has, counted on the original world (WORLD_SEED) once: a new world has to come
    // close to that, so no seed gives a bare map with hardly any trees or ore.
    struct Stock { int trees = 0, nodes = 0; };
    auto stock = [&](uint32_t sd, int m) {
        w->generate(sd, m);
        Stock st;
        for (const Prop& pr : w->props) st.trees += isTreeKind(pr.kind);
        st.nodes = (int)w->nodes.size();
        return st;
    };
    static Stock base[B_COUNT];
    static bool haveBase = false;
    if (!haveBase) {
        for (int m = 0; m < B_COUNT; m++)
            if (m != B_HOMESTEAD) base[m] = stock(WORLD_SEED, m);
        haveBase = true;
    }
    constexpr float MIN_SHARE = 0.7f;  // at least this share of the original world's trees and nodes
    for (int m = 0; m < B_COUNT; m++) {
        if (m == B_HOMESTEAD) continue;  // the Homestead is its own generator, the same for every seed
        const Stock st = stock(seed, m);
        if (w->repairLeft > 0) return false;                       // something the hunter needs is cut off and could not be opened
        if (st.trees < (int)(base[m].trees * MIN_SHARE)) return false;  // too bare
        if (st.nodes < (int)(base[m].nodes * MIN_SHARE)) return false;
    }
    return true;
}

void Game::buildNewWorld() {
    const bool RANDOM_WORLDS = !fixedWorlds;
    constexpr int TRIES = 6;  // seeds tried before falling back to the original world
    const bool first = !hasSave;  // the how-to card is for the very first start only
    worldSeed = WORLD_SEED;
    if (RANDOM_WORLDS) {
        std::random_device rd;
        uint32_t s = (uint32_t)rd() ^ (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count() * 2654435761u;
        if (!s) s = WORLD_SEED;
        for (int i = 0; i < TRIES; i++, s++)
            if (soundSeed(s)) {
                worldSeed = s;  // the seed that passed is the one the save keeps
                break;
            }
    }
    loadMapWorld(B_HOME);  // the new world (newGame alone would keep the map that is already loaded)
    newGame();
    if (first) helpT = 16;
    state = ST_PLAY;
    audio.play(S_CLICK);
}

// Pressing New Game with a saved game on disk asks first: the next save replaces it.
void Game::requestNewGame() {
    if (hasSave) {
        newGameAsk = true;
        newGameAskT = 0.35f;
        audio.play(S_CLICK);
    } else
        beginNewGame();
}

void Game::newGame() {
    villagers.clear();
    villagersInit = false;
    resetDelveRuntime();
    for (auto& d : delveMem) d = DelveMem();
    kingTier = 0;
    endlessFloor = 1, endlessBest = endlessCheckpoint = 0;
    for (int i = 0; i < B_COUNT; i++) bossKills[i] = 0, bossCool[i] = 0.f, bossSeen[i] = false;
    bossLairMap = -1;
    tracks.clear();
    fishing = Fishing();
    companion = Companion();
    parked = Parked();
    fishCaught = 0;
    for (auto& m : mapMem) m = MapMem();
    seen.assign((size_t)MM_W * MM_H, '0');
    travelFade = travelCd = 0;
    hsReset();
    economyInit();
    interior = -1;
    svc = -1;
    craftBld = -1;
    extAnimals.clear();
    if (world.mapId != B_HOME) {  // a new game always starts in the original map (also leaves any building)
        structs.clear();
        loadMapWorld(B_HOME);
    }
    p = Player();
    if (ren && A.look != p.look) rebuildPlayerSprites(ren, A, p.look);
    p.pos = world.spawn;
    p.mountKg = 0;
    p.syncPack();
    p.inv.add(itemWpn(W_FLINT), 8);
    p.inv.add(ITEM_CONS0 + C_BANDAGE, 1);
    p.hot[0] = itemWpn(W_FLINT);          // the starting kit is equipped: a knife in the first weapon slot, the bandage in the first healing slot
    p.hot[3] = ITEM_CONS0 + C_BANDAGE;
    for (auto& st : structs) world.solid[st.ty][st.tx] = false;
    structs.clear();
    chestOpen = -1;
    craftCat = -1;
    craftScroll = 0;
    craftOnly = false;
    resetHarvest();  // every tree and plant is back
    animals.clear();
    items.clear();
    projs.clear();
    parts.clear();
    ripples.clear();
    ftexts.clear();
    decals.clear();
    msgs.clear();
    dayT = DAY_LEN * 0.1f;  // early morning
    kills = 0;
    for (int& b : bestKills) b = 0;
    for (int& b : bestMask) b = 0;
    trophyMask = 0;
    trophyOpen = false;
    for (int b = 0; b < B_COUNT; b++) gateOpen[b] = b == B_HOME || b == B_HOMESTEAD;  // the four biomes start sealed
    gatesSeen = false;
    sold = 0;
    questIdx = 0;
    questProg = 0;
    questActive = false;
    chapter = 0;
    masteryMask = 0;
    masteryCd = 0;
    p.masteryKg = 0;
    p.syncPack();
    refreshQuest();
    helpT = 0;  // the how-to card shows only on a first-ever start (see the title screen); H brings it back
    respawnT = 5;
    for (auto& l : world.landmarks) l.found = false;
    curBiome = pendBiome = B_HOME;
    pendT = bannerT = 0;
    for (int b = 0; b < B_COUNT; b++) bw[b] = b == B_HOME ? 1.f : 0.f;
    shakeAmt = 0;
    cam = p.pos - V2(LW / 2.f, LH / 2.f);
    populate();
    setCam(0, true);
}

float Game::tod() const { return fmodf(dayT / DAY_LEN + 0.05f, 1.f); }
float Game::daylight() const { return smoothf(-0.25f, 0.35f, sinf(tod() * 6.2832f)); }

void Game::msg(const std::string& s, u32 col) {
    if (!msgs.empty() && msgs.back().s == s && msgs.back().col == col) {  // the same message again: count it instead of stacking it
        msgs.back().n++;
        msgs.back().t = 4.2f;
        return;
    }
    msgs.push_back({s, col, 4.2f});
    if (msgs.size() > 4) msgs.pop_front();
}
void Game::ftext(V2 pp, const std::string& s, u32 col, float life) { ftexts.push_back({pp, s, col, 0, life}); }
void Game::bloodBurst(V2 pp, V2 dir, int n) {
    for (int i = 0; i < n; i++) {
        float a = atan2f(dir.y, dir.x) + rng.range(-0.9f, 0.9f), sp = rng.range(30, 110);
        parts.push_back({pp.x, pp.y, rng.range(2, 8), cosf(a) * sp, sinf(a) * sp * 0.6f, rng.range(40, 110), 0.9f, 0.9f,
                         rng.chance(0.5f) ? HEX(0xb52a2e) : HEX(0x8c1d22), rng.chance(0.3f) ? 2 : 1, true});
    }
}
void Game::puff(V2 pp, int n, u32 col) {
    for (int i = 0; i < n; i++)
        parts.push_back({pp.x + rng.range(-3, 3), pp.y, rng.range(0, 3), rng.range(-14, 14), rng.range(-6, 6), rng.range(10, 36), 0.5f, 0.5f, col, 1, false});
}

Animal* Game::nearestCarcass(float maxD) {
    Animal* best = nullptr;
    float bd = maxD;
    for (auto& a : animals) {
        if (!a.dead || a.totalRemain <= 0 || a.gone) continue;
        float d = dist(p.pos, a.pos);
        if (d < bd) {
            bd = d;
            best = &a;
        }
    }
    return best;
}

// ================================================================= biomes
// Walking up to a camp's fire lights it (a cold one) or finds the camp (a warm one, whose fire already burns): either way it pays a little
// survival experience once (the flag is saved) and becomes a checkpoint (respawnPoint).
void Game::updateCamps() {
    if (p.dead || interior >= 0 || delve >= 0) return;
    for (Camp& c : world.camps) {
        if (c.lit || dist(p.pos, V2(c.x, c.y)) > 44) continue;
        c.lit = true;
        const int b = world.mapId;
        msg(std::string(c.warm ? "CAMP FOUND: " : "CAMP LIT: ") + campName(b) + " - CHECKPOINT SET", BIOME[b].col);
        ftext(V2(c.x, c.y - 34), c.warm ? "CAMP FOUND" : "CAMP LIT", C_GOLD, 2.2f);
        puff(V2(c.x, c.y - 6), c.warm ? 5 : 10, HEX(0xffb347));
        audio.play(S_PICKUP, 0.7f);
        grantXp(SK_SURVIVAL, 10);
    }
}

// Where a knocked-out hunter wakes: beside the lit camp of this map nearest to where he fell, on the first open spot round its fire, or at the map's
// entrance when none is lit (and always at the entrance indoors and in a delve, which have no camps).
V2 Game::respawnPoint() const {
    if (interior >= 0 || delve >= 0) return world.spawn;
    const Camp* best = nullptr;
    float bd = 1e9f;
    for (const Camp& c : world.camps) {
        if (!c.lit) continue;
        const float d = dist(p.pos, V2(c.x, c.y));
        if (d < bd) { bd = d; best = &c; }
    }
    if (!best) return world.spawn;
    static const float off[8][2] = {{0, 22}, {-24, 18}, {24, 18}, {0, -26}, {-26, 0}, {26, 0}, {18, 30}, {-18, 30}};
    for (const auto& o : off)  // the seats and the supplies of a camp stand round the fire: take the first spot that is free
        if (!world.blocked(best->x + o[0], best->y + o[1], 5.f)) return V2(best->x + o[0], best->y + o[1]);
    return V2(best->x, best->y + 22.f);
}

int Game::landmarksFound() const {
    int n = 0;
    for (auto& l : world.landmarks) n += l.found ? 1 : 0;
    return n;
}

// Stamina is the only survival stat, so climate works through it (and through terrain speed):
// heat saps you in daylight, cold bites unless you wear the fur coat, thin air and bog mud tire you out.
void Game::climateMods(float& drain, float& regen) const {
    drain = regen = 1.f;
    switch (curBiome) {
        case B_DESERT: {
            float heat = p.coolT > 0 ? 0.f : daylight() * (p.has(CG_DESERTWRAPS) ? 0.3f : 1.f);  // cactus water: the heat does not bother you
            drain = 1.f + 0.35f * heat;
            regen = 1.f - 0.35f * heat;
            const float sand = galeNow() * (p.has(CG_DESERTWRAPS) ? 0.5f : 1.f);  // sandstorm: choking, wraps over the face help
            drain += 0.25f * sand;
            regen -= 0.20f * sand;
            break;
        }
        case B_SNOW: {
            float exposed = p.armorLv() >= 2 ? 0.f : (p.armorLv() == 1 ? 0.5f : 1.f);
            if (p.has(CG_PARKA) || p.has(CG_FROSTWARD)) exposed = 0.f;
            else if (p.has(CG_WOLFCLOAK)) exposed *= 0.5f;
            if (p.warmT > 0 || warmthAt(p.pos) > 0.3f) exposed = 0.f;  // a warm brew or standing by a campfire
            drain = 1.f + 0.25f * exposed + 0.35f * galeNow() * exposed;  // blizzard: the cold bites harder unless dressed warm or by a fire
            regen = 1.f - 0.30f * exposed - 0.20f * galeNow() * exposed;
            break;
        }
        case B_MOUNTAIN:
            if (p.has(CG_HARNESS)) drain = 1.08f, regen = 0.94f;  // climbing harness: thin air bites less
            else drain = 1.2f, regen = 0.85f;
            break;
        case B_SWAMP: drain = 1.1f; break;
        default: break;
    }
    if (mastered(curBiome)) {  // a mastered biome is a known one: its climate bites half as hard
        drain = 1.f + (drain - 1.f) * MASTERY_CLIMATE;
        regen = 1.f - (1.f - regen) * MASTERY_CLIMATE;
    }
    // rain: soaked, you tire faster and recover slower, unless you stand by a fire
    const float rain = rainK();
    if (rain > 0.f && warmthAt(p.pos) < 0.3f) {
        drain *= 1.f + 0.15f * rain;
        regen *= 1.f - 0.25f * rain;
    }
}

void Game::updateBiome(float dt) {
    int here = world.biomeAtPos(p.pos.x, p.pos.y);
    // hysteresis: a new biome must hold for half a second before it counts (borders are noisy)
    if (here != curBiome) {
        if (here != pendBiome) {
            pendBiome = here;
            pendT = 0;
        }
        pendT += dt;
        if (pendT >= 0.5f) {
            curBiome = here;
            bannerBiome = here;
            bannerT = 3.2f;
            bannerSub = BIOME[here].climate[0] ? std::string("CLIMATE: ") + BIOME[here].climate : std::string("");
            if (here != B_HOME) audio.play(S_PICKUP, 0.35f);
        }
    } else
        pendBiome = curBiome, pendT = 0;
    if (bannerT > 0) bannerT -= dt;
    float k = std::min(1.f, dt * 1.3f);
    for (int b = 0; b < B_COUNT; b++) bw[b] += ((b == here ? 1.f : 0.f) - bw[b]) * k;
    if (interior < 0 && delve < 0) revealAround(p.pos);  // fog of war on the minimap
    updateCamps();  // light the abandoned camps by walking up to their fires
    // discover landmarks by walking up to them
    for (auto& l : world.landmarks) {
        if (l.found || dist(p.pos, V2(l.x, l.y)) > 56) continue;
        l.found = true;
        msg(std::string("DISCOVERED: ") + l.name + " (" + S(landmarksFound()) + "/" + S((int)world.landmarks.size()) + ")", BIOME[l.biome].col);
        ftext(V2(l.x, l.y - 30), l.name, BIOME[l.biome].col, 2.2f);
        audio.play(S_PICKUP, 0.6f);
        grantXp(SK_SURVIVAL, 20);  // each landmark pays once (found is saved)
        if (l.biome == B_SNOW && std::string(l.name) == "WATCH CAIRN") {  // the lookout: from the top the whole snowfield shows on the map
            revealAround(V2(l.x, l.y), 40);
            msg("FROM THE LOOKOUT THE SNOWFIELDS SPREAD OUT BELOW YOU", BIOME[l.biome].col);
        }
        if (l.biome == B_MOUNTAIN && std::string(l.name) == "WATCHTOWER") {  // the same on the mountain: from the old tower the peaks spread out below
            revealAround(V2(l.x, l.y), 40);
            msg("FROM THE WATCHTOWER THE PEAKS SPREAD OUT BELOW YOU", BIOME[l.biome].col);
        }
    }
}

// Tuning of the screen-space weather particles per climate (px/s). A particle's velocity is
//   vx = driftX + swayX * sin(swayFx * t) + windX * max(0, wind - windMin) * (bySize ? 0.4 + size : 1)
//   vy = driftY + fallSz * size + swayY * sin(swayFy * t + swayPhase)
// and the climates are blended by biome weight. (How they look is up to drawBiomeFx in game_hud.cpp.)
struct FlakeFx {
    float driftX, swayX, swayFx;
    float windX, windMin;
    bool bySize;
    float driftY, fallSz;
    float swayY, swayFy, swayPhase;
};
static FlakeFx flakeFx(int biome) {
    constexpr float COS = 1.5707963f;  // a quarter turn: sin(x + COS) = cos(x)
    switch (biome) {
        //                   driftX swayX swayFx windX windMin bySize driftY fallSz swayY swayFy swayPhase
        case B_SNOW:     return {9.f,  10.f, 1.7f, 110.f, 0.3f, false, 22.f,  30.f,  0.f,  0.f,  0.f};   // falls and drifts; a blizzard drives it sideways
        case B_DESERT:   return {30.f, 0.f,  0.f,  150.f, 0.f,  true,  4.f,   0.f,   6.f,  2.3f, 0.f};   // sand rides the wind: a sandstorm is a gale
        case B_SWAMP:    return {0.f,  8.f,  2.1f, 0.f,   0.f,  false, 0.f,   0.f,   7.f,  1.6f, COS};   // gnats loiter
        case B_MOUNTAIN: return {20.f, 0.f,  0.f,  70.f,  0.f,  false, -3.f,  0.f,   5.f,  1.1f, 0.f};   // gusty wind dust
        default:         return {};
    }
}

// screen-space weather: each biome has its own particle behaviour; velocities blend by biome weight
void Game::updateWeather(float dt) {
    {  // ---- the wind: a calm breeze per climate, surging in gusts, hard in a storm and harder in a sandstorm / blizzard
        const float base = bw[B_HOME] * 0.2f + bw[B_HOMESTEAD] * 0.2f + bw[B_SWAMP] * 0.15f + bw[B_DESERT] * 0.4f + bw[B_SNOW] * 0.4f + bw[B_MOUNTAIN] * 0.5f;
        windGust = 0.5f + 0.5f * sinf(timeAcc * 0.35f) * (0.7f + 0.3f * sinf(timeAcc * 0.9f));
        wind = clampf(base * (0.6f + 0.8f * windGust) + 0.5f * stormK + 1.0f * galeK, 0.f, 2.f);
        windT += dt * (0.85f + 0.75f * wind);       // trees and grass sway faster in a gale (the clock never jumps: it is summed up)
        windAng = 0.35f + 1.6f * sinf(timeAcc / 173.f) + 0.9f * sinf(timeAcc / 61.f + 1.f);  // the direction wanders: slow swings with a quicker unevenness
        if (windAngForce > -99.f) windAng = windAngForce;
        if (windForce >= 0.f) wind = windForce;
        windDir = V2(cosf(windAng), sinf(windAng));
        cloudOfs += windDir * ((4.f + 6.f * wind) * dt);  // the clouds' shadows drift along it
        rainDrift += dt * (20.f + 90.f * wind) * windDir.x;  // the rain is carried further sideways the harder it blows, and the way it blows
        wet = rainK() > 0.5f ? std::min(1.f, wet + dt / 20.f) : std::max(0.f, wet - dt / 90.f);
    }
    const int nActive = std::min((int)flakes.size(), activeFlakes());
    for (int fi = 0; fi < nActive; fi++) {
        Flake& f = flakes[fi];
        float vx = 0, vy = 0;
        const float t = timeAcc * 0.6f + f.ph;
        for (int b : {B_SNOW, B_DESERT, B_SWAMP, B_MOUNTAIN}) {  // each climate's weather, blended by how much of it the hunter stands in
            const float w = bw[b];
            if (w <= 0.f) continue;
            const FlakeFx F = flakeFx(b);
            const float wf = F.windX * std::max(0.f, wind - F.windMin) * (F.bySize ? 0.4f + f.sz : 1.f);  // how hard the wind pushes this particle
            vx += w * (F.driftX + F.swayX * sinf(t * F.swayFx) + wf * windDir.x);
            vy += w * (F.driftY + F.fallSz * f.sz + F.swayY * sinf(t * F.swayFy + F.swayPhase) + wf * windDir.y * 0.5f);
        }
        f.x += vx * dt;
        f.y += vy * dt;
        if (f.x > LW + 3) f.x = -3, f.y = wrng.range(0, LH);
        if (f.x < -3) f.x = LW + 3, f.y = wrng.range(0, LH);
        if (f.y > LH + 3) f.y = -3, f.x = wrng.range(0, LW);
        if (f.y < -3) f.y = LH + 3, f.x = wrng.range(0, LW);
    }
    if (world.mapId == B_SNOW && interior < 0 && delve < 0) updateSnowFx(dt);
    else if (world.mapId == B_HOME && interior < 0 && delve < 0) spin.clear(), updateTownFx(dt);
    else spin.clear(), smoke.clear();
}

// The town's chimneys smoke: the forge's two stacks (busiest), the tanner's, the workshop's stove pipe and the general store's fireplace. The
// puffs are the same `smoke` particles as the snowfield hut's; they lean downwind. Only the buildings near the screen are visited.
void Game::updateTownFx(float dt) {
    for (size_t i = 0; i < smoke.size();) {
        Part& q = smoke[i];
        q.life -= dt;
        q.x += (q.vx + sinf(q.life * 2.6f + q.y * 0.7f) * 5.f) * dt;
        q.z += q.vz * dt;
        q.vz *= 1.f - 0.45f * dt;
        if (q.life <= 0) smoke[i] = smoke.back(), smoke.pop_back();
        else i++;
    }
    for (auto it = std::lower_bound(world.props.begin(), world.props.end(), camY - 10.f, [](const Prop& e, float y) { return e.y < y; }); it != world.props.end() && it->y <= camY + LH + 100; ++it) {
        if (it->kind < P_BLD0 || it->kind > P_BLD5 || it->x < camX - 80 || it->x > camX + LW + 80) continue;
        const int k = it->kind - P_BLD0;
        const int ax = k == BLD_SMITH ? SMITH_ANCHOR_X : TADV_CX, ay = k == BLD_SMITH ? SMITH_ANCHOR_Y : TADV_H - 1;
        for (const tadv::Chimney& c : tadv::buildingChimneys(k)) {
            if (smoke.size() >= 400 || snowRng.f() >= dt * (k == BLD_SMITH ? 4.5f : 3.2f)) continue;
            smoke.push_back({it->x - (float)ax + (float)c.x + snowRng.range(-1.f, 1.f), it->y - (float)ay + (float)c.y, 0.f, 3.f + 22.f * wind + snowRng.range(-3.f, 3.f), 0.f, snowRng.range(9.f, 14.f), 0.f, 0.f, HEX(0xffffff), 6, false});
            smoke.back().life = smoke.back().max = snowRng.range(2.4f, 3.4f);
        }
    }
}

// The snowfield's wind, beyond the falling flakes: spindrift streams off the tops of the ridges, and the pines now and then shake a puff of
// snow from their branches. Both come more often as the wind rises and in a gust. These are separate from `parts` (the gameplay particles).
void Game::updateSnowFx(float dt) {
    for (size_t i = 0; i < spin.size();) {
        Part& q = spin[i];
        q.life -= dt;
        q.x += q.vx * dt;
        q.y += q.vy * dt;
        q.z += q.vz * dt;
        if (q.grav) {  // a puff falls, and the wind goes out of it
            q.vz -= 190.f * dt;
            q.vx *= 1.f - 1.6f * dt;
        } else q.vz *= 1.f - 1.2f * dt;
        if (q.z < 0) q.z = 0, q.vx = q.vy = q.vz = 0, q.life = std::min(q.life, 0.12f);
        if (q.life <= 0) spin[i] = spin.back(), spin.pop_back();
        else i++;
    }
    for (size_t i = 0; i < smoke.size();) {  // smoke: rises, thins out and spreads, and leans downwind
        Part& q = smoke[i];
        q.life -= dt;
        q.x += (q.vx + sinf(q.life * 2.6f + q.y * 0.7f) * 5.f) * dt;
        q.z += q.vz * dt;
        q.vz *= 1.f - 0.45f * dt;
        if (q.life <= 0) smoke[i] = smoke.back(), smoke.pop_back();
        else i++;
    }
    if (spin.size() > 600) return;
    const float gust = 0.4f + 0.9f * windGust, storm = 1.f + 3.f * galeK;
    const int tx0 = std::max(0, camX / TS - 1), ty0 = std::max(0, camY / TS - 1), tx1 = std::min(MW - 1, (camX + LW) / TS + 1), ty1 = std::min(MH - 1, (camY + LH) / TS + 1);
    // spindrift: off the snow cap of every ridge tile, carried downwind (east) and lifting a little
    const float pDrift = dt * (0.35f + 1.00f * wind) * gust * storm;
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            if (world.tile[ty][tx] != T_CLIFF || world.tileIs(tx, ty - 1, T_CLIFF) || snowRng.f() >= pDrift) continue;
            for (int k = snowRng.irange(2, 4); k > 0; k--) {  // a little plume of specks, strung out downwind
                spin.push_back({tx * (float)TS + snowRng.range(1, 15), ty * (float)TS + snowRng.range(1, 6), snowRng.range(0, 3), 26.f + 70.f * wind + snowRng.range(-10, 14), snowRng.range(-6, 6), snowRng.range(3, 14), 0.f, 0.f, HEX(0xffffff), snowRng.chance(0.35f) ? 2 : 1, false});
                spin.back().life = spin.back().max = snowRng.range(1.2f, 2.4f);
            }
        }
    // puffs from the pines: a few specks drop from the crown (the props are sorted by y, so only the rows near the camera are visited)
    const float pPuff = dt * (0.04f + 0.12f * wind) * gust * storm;
    for (auto it = std::lower_bound(world.props.begin(), world.props.end(), camY - 10.f, [](const Prop& e, float y) { return e.y < y; }); it != world.props.end() && it->y <= camY + LH + 44; ++it) {
        if (it->x < camX - 12 || it->x > camX + LW + 12) continue;
        if (it->kind == P_ICEHUT || it->kind == P_SNOWCAMPFIRE) {  // the hut's chimney smokes all the time, a campfire a little thinner
            const bool hut = it->kind == P_ICEHUT;
            if (smoke.size() < 400 && snowRng.f() < dt * (hut ? 6.f : 4.f)) {
                smoke.push_back({it->x + (hut ? 14.f : 0.f) + snowRng.range(-1.f, 1.f), it->y, hut ? 38.f : 15.f, (hut ? 3.f : 2.f) + 22.f * wind + snowRng.range(-3.f, 3.f), 0.f, hut ? snowRng.range(9.f, 14.f) : snowRng.range(8.f, 13.f), 0.f, 0.f, HEX(0xffffff), hut ? 6 : 5, false});
                smoke.back().life = smoke.back().max = hut ? snowRng.range(2.6f, 3.8f) : snowRng.range(1.5f, 2.3f);
            }
            continue;
        }
        if (it->kind != P_SNOWPINE || snowRng.f() >= pPuff) continue;
        const int n = snowRng.irange(8, 13);
        for (int k = 0; k < n; k++) {
            spin.push_back({it->x + snowRng.range(-7, 7), it->y + snowRng.range(-2, 2), snowRng.range(20, 40), snowRng.range(-10, 10) + 10.f + 30.f * wind, snowRng.range(-5, 5), snowRng.range(-14, 10), 0.f, 0.f, HEX(0xffffff), snowRng.chance(0.35f) ? 2 : 1, true});
            spin.back().life = spin.back().max = snowRng.range(0.9f, 1.6f);
        }
    }
}

void Game::splash(V2 pp) {
    static const u32 DROP[3] = {HEX(0x5aa0d0), HEX(0x8cc4e8), HEX(0xe8f6ff)};  // (blues that stand out against pale ice)
    for (int i = 0; i < 14; i++)
        parts.push_back({pp.x + rng.range(-4, 4), pp.y + rng.range(-2, 2), rng.range(0, 2), rng.range(-28, 28), rng.range(-12, 12), rng.range(45, 100), 0.8f, 0.8f, DROP[i % 3], i % 4 == 0 ? 2 : 1, true});
    for (int i = 0; i < 3; i++) ripples.push_back({pp.x, pp.y, -0.22f * i, 0.9f});  // three rings, one after the other
}

void Game::updateFx(float dt) {
    updateStatusFx(dt);  // bubbles, sparkles and sweat from whoever is poisoned, frozen or afraid (game_status_fx.cpp)
    for (size_t i = 0; i < ripples.size();) {
        ripples[i].t += dt;
        if (ripples[i].t >= ripples[i].max) ripples.erase(ripples.begin() + i);
        else i++;
    }
    for (size_t i = 0; i < parts.size();) {
        Part& q = parts[i];
        q.life -= dt;
        q.x += q.vx * dt;
        q.y += q.vy * dt;
        q.z += q.vz * dt;
        if (q.grav) q.vz -= 260 * dt;
        if (q.z < 0) {
            q.z = 0;
            q.vx *= 0.4f;
            q.vy *= 0.4f;
            q.vz = 0;
            q.life -= dt * 2;
        }
        if (q.life <= 0) parts.erase(parts.begin() + i);
        else i++;
    }
    for (size_t i = 0; i < ftexts.size();) {
        ftexts[i].t += dt;
        ftexts[i].p.y -= 14 * dt;
        if (ftexts[i].t >= ftexts[i].life) ftexts.erase(ftexts.begin() + i);
        else i++;
    }
    for (size_t i = 0; i < decals.size();) {
        decals[i].t += dt;
        if (decals[i].t >= decals[i].life) decals.erase(decals.begin() + i);
        else i++;
    }
    for (size_t i = 0; i < items.size();) {
        items[i].t += dt;
        if (items[i].t > (items[i].item >= 0 ? DROP_LIFE : THROWN_LIFE)) items.erase(items.begin() + i);
        else i++;
    }
    for (auto& m : msgs) m.t -= dt;
    while (!msgs.empty() && msgs.front().t <= 0) msgs.pop_front();
    for (auto& f : flies) {
        f.x += (sinf(timeAcc * 0.7f * f.sp + f.ph) * 9 + 4) * dt;
        f.y += cosf(timeAcc * 0.9f * f.sp + f.ph * 2) * 7 * dt;
        if (f.x > LW + 4) f.x = -4;
        if (f.x < -4) f.x = LW + 4;
        if (f.y > LH + 4) f.y = -4;
        if (f.y < -4) f.y = LH + 4;
    }
    shakeAmt = std::max(0.f, shakeAmt - 16.f * dt);
}

void Game::setCam(float dt, bool snap) {
    if (interior >= 0) {  // a room is about one screen: the camera stays on its middle
        cam = world.roomCenter - V2(LW / 2.f, LH / 2.f);
        camX = (int)roundf(cam.x);
        camY = (int)roundf(cam.y);
        return;
    }
    V2 target = p.pos + V2(0, -8) - V2(LW / 2.f, LH / 2.f);
    if (snap) cam = target;
    else {
        float k = std::min(1.f, dt * 7.f);
        cam.x += (target.x - cam.x) * k;
        cam.y += (target.y - cam.y) * k;
    }
    cam.x = clampf(cam.x, 0, world.pixW() - LW);
    cam.y = clampf(cam.y, 0, world.pixH() - LH);
    float sx = 0, sy = 0;
    if (shakeAmt > 0.2f) {
        sx = rng.range(-1, 1) * shakeAmt * 0.6f * (cfg.shake / 10.f);  // (the shake slider in the settings)
        sy = rng.range(-1, 1) * shakeAmt * 0.6f * (cfg.shake / 10.f);
    }
    camX = (int)roundf(cam.x + sx);
    camY = (int)roundf(cam.y + sy);
}

// Safety net against a soft-lock: if the hunter has no weapons, none lying on the ground or in
// flight, and can't afford a new flint pack even by selling everything, the merchant lends a few
// knives. Checked about once a second; it never triggers for a player who can still recover.
void Game::checkWeaponSafetyNet(float dt) {
    stuckCheckT -= dt;
    if (stuckCheckT > 0) return;
    stuckCheckT = 1.f;
    if (p.dead || p.charging) return;
    for (int w = 0; w < W_COUNT; w++)
        if (p.wpn(w) > 0 && (!isLauncher(w) || p.ammo(WPN[w].ammo) > 0)) return;  // still holding a weapon (a bow with no arrows doesn't count)
    if (!projs.empty() || !items.empty()) return;  // a thrown weapon can still be picked up
    int wealth = p.coins;
    for (int m = 0; m < M_COUNT; m++) wealth += p.mat(m) * MAT_PRICE[m];
    if (wealth >= FLINT_PACK_PRICE) return;  // could buy flint at the shop
    if (p.inv.slotRoom(itemWpn(W_FLINT)) < FLINT_LOAN) {  // all slots used: make room by dropping the cheapest material stack
        int cheapest = -1;
        for (int m = 0; m < M_COUNT; m++)
            if (p.mat(m) > 0 && (cheapest < 0 || MAT_PRICE[m] < MAT_PRICE[cheapest])) cheapest = m;
        if (cheapest >= 0) p.inv.remove(itemMat(cheapest), p.mat(cheapest));
    }
    p.inv.addIgnoringWeight(itemWpn(W_FLINT), FLINT_LOAN);  // the loan is never refused for weight
    if (p.hotSlotOf(itemWpn(W_FLINT)) < 0) {  // and it is equipped, so the hunter can use it at once
        int slot = 0;
        for (int i = HOT_N - 1; i >= 0; i--)
            if (p.hot[i] < 0 || i == 0) slot = i;
        p.hot[slot] = itemWpn(W_FLINT);
    }
    p.sel = W_FLINT;
    msg("THE MERCHANT LENDS YOU " + S(FLINT_LOAN) + " FLINT KNIVES", C_GOLD);
    ftext(p.pos + V2(0, -28), "+" + S(FLINT_LOAN) + " FLINT KNIFE", C_BLUE, 1.4f);
    audio.play(S_PICKUP);
}

void Game::updatePlay(float dt) {
    dayT += dt;
    if (1 + (int)(dayT / DAY_LEN) != lastDay) newDay(1 + (int)(dayT / DAY_LEN));
    updateLight(dt);  // storms and the lamp list (game_light.cpp)
    if (bldCd > 0) bldCd -= dt;
    if (helpT > 0) helpT -= dt;
    if (bagWarn > 0) bagWarn -= dt;
    updateHomestead(dt);
    if (bm.on && inHomestead()) updateBuildMode();
    updatePlacing();
    if ((gtSyncT -= dt) <= 0) gtSyncT = 0.25f, syncGatherTools();
    if (delve < 0) updateBiome(dt);
    updatePlayer(dt);
    updateHarvest(dt);
    updateStructures(dt);
    p.warmT = std::max(0.f, p.warmT - dt);
    p.coolT = std::max(0.f, p.coolT - dt);
    p.swiftT = std::max(0.f, p.swiftT - dt);
    p.nightT = std::max(0.f, p.nightT - dt);
    updateAnimals(dt);
    updateTracks(dt);
    updateBosses(dt);
    updateGrass(dt);
    updateVillagers(dt);
    updateElder(dt);
    progressTick(dt);
    updateShopTalk(dt);
    updateProjectiles(dt);
    tickDelveTimers(dt);
    if (delve >= 0) updateDelve(dt);
    checkWeaponSafetyNet(dt);
    updateFx(dt);
    updateFootprints(dt);
    updateWeather(dt);
    updateFishing(dt);
    updateCompanion(dt);
    updateParked(dt);
    setCam(dt);
    // keep the wilds populated
    respawnT -= dt;
    if (respawnT <= 0 && (interior >= 0 || delve >= 0 || world.biomeAtPos(p.pos.x, p.pos.y) != B_HOME)) respawnT = 4.f;  // home herds only refill while you are home
    if (respawnT <= 0) {
        respawnT = 4.f;
        int alive[A_COUNT] = {0};
        for (auto& a : animals)
            if (!a.dead && !a.leaving) alive[a.kind]++;
        for (int k = 0; k < 4; k++) {  // the original four species follow the hour: wolves up at night, rabbits and deer down
            const int target = std::max(0, (int)(homeTarget(k) * seasonHerds() + 0.5f));  // the season fills or thins the wilds
            if (alive[k] < target) {
                const int deficit = target - alive[k];
                if (k == A_WOLF && deficit >= 3) spawnPack(std::min(deficit, 5), 230, true);  // wolves return in packs
                else trySpawn(k, 230, true);
            }
            else if (alive[k] > target + 1) cullHome(k);
        }
    }
    if (interior < 0 && delve < 0) streamSpawns(dt);
    checkPortals(dt);  // last: a trip replaces the world, so nothing above may run on it afterwards
}

// ---- ambience and footsteps (sound beds are synthesised in audio.hpp)
int Game::ambienceFor(float& vol) const {
    int kind = AMB_NONE;
    vol = 1.f;
    const bool night = interior < 0 && daylight() < 0.35f;
    if (world.isDelve()) kind = AMB_CAVE;
    else if (interior >= 0) kind = AMB_NONE;  // a room is quiet
    else {
        switch (inHomestead() ? (int)B_HOME : curBiome) {
            case B_DESERT: kind = AMB_DESERT; break;
            case B_SWAMP: kind = AMB_SWAMP; break;
            case B_SNOW: kind = AMB_SNOW; break;
            case B_MOUNTAIN: kind = AMB_MOUNTAIN; break;
            default: kind = night ? AMB_NIGHT : AMB_DAY; break;
        }
        if (night && kind == AMB_DESERT) vol = 0.6f;
    }
    return kind;
}

void Game::updateAmbience() {
    float vol = 1.f;
    const int kind = ambienceFor(vol);
    vol *= cfg.amb / 10.f;  // settings: ambience volume
    audio.setWind((0.65f + 0.7f * windGust) * (1.f + 0.5f * stormK + 1.0f * galeK));  // the wind in the bed gusts with the game's wind and howls in a storm / gale
    audio.setAmbience(kind, state == ST_PAUSE ? vol * 0.4f : vol);
    audio.setBrook((kind == AMB_DAY || kind == AMB_NIGHT) && state != ST_TITLE ? brookLevel() * 0.55f * cfg.amb / 10.f * (state == ST_PAUSE ? 0.4f : 1.f) : 0.f);  // the water of the home forest, when it is close
    {   // how soaked the home forest is: rain soaks the wood in about a minute and it dries over minutes (the mist and the drips use it)
        const float dt = faDampT < 0.f ? 0.f : clampf(timeAcc - faDampT, 0.f, 0.5f);
        faDampT = timeAcc;
        faDamp = clampf(faDamp + dt * (stormK > 0.25f ? stormK / 45.f : -1.f / 260.f), 0.f, 1.f);
    }
    const bool forestBed = (kind == AMB_DAY || kind == AMB_NIGHT) && state != ST_TITLE;
    const float pauseK = state == ST_PAUSE ? 0.4f : 1.f;
    const float cano = forestBed ? forestCanopyHere() : 0.f;
    const float rain = clampf(stormK, 0.f, 1.f) * 0.6f * cfg.amb / 10.f * (1.f - 0.4f * cano);  // the rain follows the storm (it fades with it when you go indoors); under a canopy the leaves take the edge off it
    audio.setRain(rain * pauseK);
    audio.setLap(forestBed ? lakeK * 0.5f * cfg.amb / 10.f * pauseK : 0.f);  // (the lake and the brook are measured together, by brookLevel above)
    // under the leaves the rain is mostly drops falling from leaf to leaf, and the wood goes on dripping after it has stopped
    audio.setLeaf(forestBed ? clampf(std::max(clampf(stormK, 0.f, 1.f) * cano * 1.1f, faDamp * cano * 0.5f), 0.f, 1.f) * cfg.amb / 10.f * pauseK : 0.f, forestBed ? faDamp : 0.f);
}

// How near running water is: a brook (T_SHALLOW) in brookK, and a lake's water apart from it in lakeK (the brook babbles, the lake laps). Measured over a circle of ten tiles about the hunter, a few times a second.
float Game::brookLevel() {
    if (brookT >= 0.f && timeAcc - brookT < 0.25f) return brookK;
    brookT = timeAcc;
    const int R = 10, cx = (int)(p.pos.x / TS), cy = (int)(p.pos.y / TS);
    float best = 0.f, bestLake = 0.f;
    for (int ty = std::max(0, cy - R); ty <= std::min(MH - 1, cy + R); ty++)
        for (int tx = std::max(0, cx - R); tx <= std::min(MW - 1, cx + R); tx++) {
            const uint8_t t = world.tile[ty][tx];
            const bool brook = t == T_SHALLOW, lake = t == T_LAKE_SHALLOW || t == T_LAKE_MID || t == T_WATER;
            if (!brook && !lake) continue;
            const float d = hypotf((float)(tx - cx), (float)(ty - cy)) / (float)R;
            if (d >= 1.f) continue;
            const float k = (1.f - d) * (1.f - d);
            if (brook) best = std::max(best, k);
            else bestLake = std::max(bestLake, k);
        }
    lakeK = bestLake;
    return brookK = best;
}

void Game::playFootstep() {
    Sfx s = S_STEP_GRASS;
    switch (world.tileAt(p.pos.x, p.pos.y)) {
        case T_STONE: case T_COBBLE: case T_FLOORS: case T_FLOORT: case T_CFLOOR: case T_RAIL: case T_IFLOOR: case T_BRICK: case T_ICE: s = S_STEP_STONE; break;
        case T_FLOORW: s = S_STEP_WOOD; break;
        case T_SAND: case T_DUNE: s = S_STEP_SAND; break;
        case T_SNOW: case T_SNOWP: s = S_STEP_SNOW; break;
        case T_MUD: case T_MURK: case T_BANK: s = S_STEP_MUD; break;
        case T_SHALLOW: case T_LAKE_SHALLOW: case T_LAKE_MID: s = S_STEP_SPLASH; break;  // wading through the forest's brooks and lake shallows
        case T_LEAF: s = S_STEP_LEAF; break;                                              // the forest floors: dry leaf litter crunches, pine needles hush
        case T_NEEDLES: s = S_STEP_NEEDLE; break;
        default: break;
    }
    if (world.plankAt(p.pos.x, p.pos.y)) s = S_STEP_WOOD;  // a boardwalk over the water
    audio.play(s, p.charging ? 0.12f : 0.22f);
}

void Game::update(float dt) {
    timeAcc += dt;
    if (dt > 0.f) fpsAvg += (1.f / dt - fpsAvg) * 0.05f;
    if (hitStop > 0.f) {  // a strong hit or a kill: the world all but stops for a moment (the sparks, the numbers and the shake play through it slowly)
        hitStop = std::max(0.f, hitStop - dt);
        dt *= 0.06f;
    }
    if (state == ST_TITLE) audio.setAmbience(AMB_NONE, 0.f), audio.setRain(0.f);
    else updateAmbience();
    switch (state) {
        case ST_TITLE: {
            titleT += dt;
            dayT += dt * 2.2f;  // the backdrop passes through dusk and night fairly quickly, so the lights and the glow show
            updateAnimals(dt);
            updateFx(dt);
            V2 c = world.village + V2(cosf(titleT * 0.12f) * 110, sinf(titleT * 0.12f) * 55 + 10);
            cam = c - V2(LW / 2.f, LH / 2.f);
            cam.x = clampf(cam.x, 0, world.pixW() - LW);
            cam.y = clampf(cam.y, 0, world.pixH() - LH);
            camX = (int)roundf(cam.x);
            camY = (int)roundf(cam.y);
            if (shapeWait > 0) {  // the shaping screen has been drawn: build the world now
                if (--shapeWait == 0) buildNewWorld();
            } else if (newGameAsk) {
                newGameAskT -= dt;
                if (in.escPressed) newGameAsk = false;
                else if (in.enterPressed && newGameAskT <= 0) {
                    newGameAsk = false;
                    beginNewGame();
                }
            } else {
                // the title menu by keyboard: up / down move the highlight (skipping CONTINUE when there is no save), Enter chooses
                const int dir = in.downPressed ? 1 : in.upPressed ? 3 : 0;
                if (dir) {
                    do menuSel = (menuSel + dir) % 4; while (menuSel == 1 && !hasSave);
                    audio.play(S_CLICK, 0.3f);
                }
                if (in.enterPressed) {
                    switch (menuSel) {
                        case 0: requestNewGame(); break;
                        case 1: if (hasSave && load()) state = ST_PLAY; break;
                        case 2: openSettings(); break;
                        case 3: running = false; break;
                    }
                }
            }
            break;
        }
        case ST_PLAY:
            if (in.escPressed && bm.on) {
                bm.on = false;
                break;
            }
            if (in.escPressed && pl.on) {
                pl.on = false;
                break;
            }
            if (in.escPressed) {
                state = ST_PAUSE;
                break;
            }
            if (in.buildToggle && !p.dead && !bm.on) {
                if (inHomestead() && interior < 0) {
                    state = ST_BUILD;
                    audio.play(S_CLICK);
                } else msg("YOU CAN ONLY BUILD AT YOUR HOMESTEAD", C_DIM);
                break;
            }
            if (in.mapToggle) {  // M: the full map; the minimap on / off is TAB
                state = ST_MAP;
                audio.play(S_CLICK);
                break;
            }
            if (in.tabPressed) showMap = !showMap;
            if (in.helpToggle) helpT = helpT > 0 ? 0 : 14;
            if (in.invToggle && !p.dead && !p.charging) {
                state = ST_INVENTORY;
                invSel = std::max(0, std::min(invSel, p.bagCap() - 1));
                for (int i = 0; i < 4; i++) navPrev[i] = true;  // keys held while opening must not move the cursor
                audio.play(S_CLICK);
                break;
            }
            updatePlay(dt);
            break;
        case ST_INVENTORY:
            updateInventory(dt);
            break;
        case ST_MAP:
            updateWorldMap(dt);
            break;
        case ST_SHOP:
            dayT += 0;  // time stands still while trading
            updateFx(dt);
            if (amtCtx != AMT_NONE) {  // the sell slider is open: it takes the keys
                amountUpdate();
                break;
            }
            if (in.escPressed || in.ePressed) {
                state = ST_PLAY;
                boardMode = false;
                save();
                audio.play(S_CLICK);
            }
            if (boardMode) {  // the notice board has only the orders: no tabs, no trading in the street
                shopTab = 2;
                break;
            }
            if (in.tabPressed) shopTab = (shopTab + 1) % 3;
            if (shopTab == 0) sellScroll -= in.wheel;
            else if (shopTab == 1) shopScroll -= in.wheel;
            if (in.selectKey >= 0 && in.selectKey < 3) shopTab = in.selectKey;
            break;
        case ST_CHEST:
            updateChest(dt);
            break;
        case ST_SERVICE:
            updateService(dt);
            break;
        case ST_BUILD: updateBuildMenu(dt); break;
        case ST_ANIMAL: updateAnimalMenu(dt); break;
        case ST_MACHINE: updateMachineMenu(dt); break;
        case ST_PAUSE:
            if (in.escPressed) state = ST_PLAY;
            break;
        case ST_GATE: updateGatePanel(dt); break;
        case ST_SETTINGS: updateSettings(dt); break;
        case ST_HELP: updateHelp(dt); break;
        case ST_QUEST:  // time stands still while talking to the elder
            updateFx(dt);
            if (in.escPressed || in.ePressed) {
                state = ST_PLAY;
                save();
                audio.play(S_CLICK);
            }
            break;
    }
}
