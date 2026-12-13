// game_gates.cpp - the sealed gates: walking into one opens the offering panel; bringing what it asks for opens it for good.
#include "core/game.hpp"
#include "world/gates.hpp"

bool Game::gateMet(const GateReq& g, bool* skillOk, bool* prereqOk, bool* bossOk) const {
    const bool pr = g.prereq < 0 || gateOpen[g.prereq];
    const bool bo = g.bossBiome < 0 || bossKills[g.bossBiome] > 0;  // the guardian of the last biome has to fall first
    const bool sk = p.sk.level(SK_HUNTING) >= g.huntLevel;
    bool mats = true;
    for (int i = 0; i < g.nMat; i++)
        if (p.mat(g.mats[i].mat) < g.mats[i].n) mats = false;
    if (skillOk) *skillOk = sk;
    if (prereqOk) *prereqOk = pr;
    if (bossOk) *bossOk = bo;
    return pr && bo && sk && mats;
}

// walking into a sealed gate: stop at it and show what it asks for
void Game::openGatePanel(int toMap, int side) {
    gateTarget = toMap;
    gateView = false;
    state = ST_GATE;
    const V2 back = side == 0 ? V2(-24, 0) : side == 3 ? V2(24, 0) : side == 1 ? V2(0, -24) : V2(0, 24);
    p.pos += back;
    travelCd = 0.4f;
    audio.play(S_CLICK, 0.5f);
}

bool Game::offerAtGate(int toMap) {
    const GateReq* g = gateFor(toMap);
    if (!g || gateOpen[toMap] || !gateMet(*g)) return false;
    for (int i = 0; i < g->nMat; i++) p.inv.remove(itemMat(g->mats[i].mat), g->mats[i].n);
    gateOpen[toMap] = true;
    msg(std::string("THE ") + MAPS[toMap].name + " GATE OPENS", BIOME[toMap].col);
    audio.play(S_CRAFT);
    shakeAmt = std::max(shakeAmt, 2.f);
    checkChapters();
    save();
    return true;
}

void Game::updateGatePanel(float dt) {
    updateFx(dt);
    if (in.escPressed || in.ePressed) {
        state = gateView ? ST_MAP : ST_PLAY;
        audio.play(S_CLICK);
    } else if (!gateView && in.enterPressed && offerAtGate(gateTarget)) state = ST_PLAY;
}

void Game::drawGatePanel() {
    const GateReq* g = gateFor(gateTarget);
    if (!g) {
        state = ST_PLAY;
        return;
    }
    fillRect(0, 0, LW, LH, RGBA(10, 6, 4, 140));
    const int X = 80, Y = 40, W = 240, H = 140;
    panel(X, Y, W, H, HEX(0x4a3524));
    titleStrip(X + 3, Y + 3, W - 6, 14);
    titleRibbon(X, Y, std::string(MAPS[g->map].name) + " GATE - " + (gateOpen[g->map] ? "OPEN" : "SEALED"), ui::G_PORTAL, C_TEXT, ui::ACC_BROWN);
    bool skillOk = false, prereqOk = false, bossOk = true;
    const bool ok = gateMet(*g, &skillOk, &prereqOk, &bossOk);
    int y = Y + 24;
    if (!prereqOk) {
        text(X + 10, y, std::string("OPEN THE ") + MAPS[g->prereq].name + " GATE FIRST", C_RED);
        y += 12;
    }
    text(X + 10, y, "THE GATE ASKS FOR AN OFFERING", C_TEXT);
    y += 14;
    const std::string hs = std::string("HUNTING LEVEL ") + S(g->huntLevel);
    text(X + 10, y, hs, skillOk ? C_GREEN : C_RED);
    text(X + W - 10 - textW("YOU: " + S(p.sk.level(SK_HUNTING))), y, "YOU: " + S(p.sk.level(SK_HUNTING)), C_DIM);
    y += 12;
    if (g->bossBiome >= 0) {  // the guardian of the biome before this one
        const BossDef* bd = bossForBiome(g->bossBiome);
        text(X + 10, y, std::string("SLAY ") + (bd ? bd->name : "THE GUARDIAN"), bossOk ? C_GREEN : C_RED);
        const std::string bs = bossOk ? "SLAIN" : "NOT YET";
        text(X + W - 10 - textW(bs), y, bs, C_DIM);
        y += 12;
    }
    for (int i = 0; i < g->nMat; i++) {
        const int m = g->mats[i].mat, have = p.mat(m), need = g->mats[i].n;
        icon(A.matIcon[m], X + 16, y + 4, 10);
        text(X + 26, y, MAT_NAME[m], have >= need ? C_GREEN : C_TEXT);
        const std::string hv = S(have) + "/" + S(need);
        text(X + W - 10 - textW(hv), y, hv, have >= need ? C_GREEN : C_RED);
        y += 12;
    }
    if (gateOpen[g->map]) text(X + 10, Y + H - 19, "THIS GATE IS OPEN", C_GREEN);
    else if (gateView) text(X + 10, Y + H - 19, "MAKE THE OFFERING AT THE GATE", C_DIM);
    else if (button(X + 10, Y + H - 22, 100, 14, "MAKE THE OFFERING", ok, HEX(0x5d7a2e)) && offerAtGate(gateTarget)) state = ST_PLAY;
    if (button(X + W - 70, Y + H - 22, 60, 14, "BACK", true, HEX(0x7a3a2a))) state = gateView ? ST_MAP : ST_PLAY;
}

// ------------------------------------------------------------------ story chapters and biome mastery (npcs/chapters.hpp)
void Game::checkChapters() {
    if (!chaptersOn()) return;
    while (chapter < CHAPTER_N) {  // (several at once if a save already did them)
        const Chapter& c = CHAPTERS[chapter];
        if (!(c.kind == CH_GATE ? gateOpen[c.biome] : bossKills[c.biome] > 0)) break;
        p.coins += c.coins;
        std::string reward = S(c.coins) + " COINS";
        if (c.mat >= 0 && c.matN > 0) {  // (what does not fit in the bag is paid in coins instead)
            const int give = p.inv.add(itemMat(c.mat), c.matN);
            if (give < c.matN) p.coins += (c.matN - give) * MAT_PRICE[c.mat];
            reward += " + " + S(c.matN) + " " + MAT_NAME[c.mat];
        }
        if (c.bandages > 0) {
            p.inv.add(ITEM_CONS0 + C_BANDAGE, c.bandages);
            reward += " + " + S(c.bandages) + " BANDAGE";
        }
        msg("CHAPTER " + S(chapter + 1) + " DONE: " + c.title + "  " + reward, C_GOLD);
        audio.play(S_CRAFT);
        chapter++;
    }
}

std::string Game::chapterLine() const {
    if (chapter >= CHAPTER_N) return "ALL CHAPTERS DONE";
    return "CHAPTER " + S(chapter + 1) + "/" + S(CHAPTER_N) + "  " + CHAPTERS[chapter].title;
}

std::string Game::chapterGoal() const {
    if (chapter >= CHAPTER_N) return "";
    const Chapter& c = CHAPTERS[chapter];
    if (c.kind == CH_BOSS) {
        const BossDef* bd = bossForBiome(c.biome);
        return std::string("SLAY ") + (bd ? bd->name : "THE GUARDIAN");
    }
    return std::string("OPEN THE ") + MAPS[c.biome].name + " GATE";
}

MasteryProg Game::masteryProg(int b) const {
    MasteryProg m;
    if (!hasMastery(b)) return m;
    bool native[A_COUNT] = {};
    int kills = 0;
    for (const SpawnDef& s : SPAWNS[b]) {  // the species that live there: whatever the biome's spawn table lists
        if (s.kind < 0 || s.kind >= A_COUNT || native[s.kind]) continue;
        native[s.kind] = true;
        m.speciesN++;
        if (bestKills[s.kind] > 0) m.species++;
        kills += bestKills[s.kind];
    }
    m.killsN = masteryKillGoal(b);
    m.kills = std::min(kills, m.killsN);
    if (world.mapId == b) {  // the map in front of the hunter, or the one parked while away
        m.lmN = (int)world.landmarks.size();
        for (const Landmark& l : world.landmarks) m.lm += l.found ? 1 : 0;
    } else {
        const std::string& d = mapMem[b].disc;
        m.lmN = (int)d.size();
        for (char c : d) m.lm += c == '1' ? 1 : 0;
    }
    m.boss = bossKills[b] > 0;
    return m;
}

void Game::checkMastery() {
    for (int b = 0; b < B_COUNT; b++) {
        if (!hasMastery(b) || mastered(b) || !masteryProg(b).done()) continue;
        masteryMask |= 1 << b;
        p.masteryKg = masteryKgFor(masteryMask);
        p.syncPack();
        p.coins += masteryCoins(b);
        msg(std::string(MAPS[b].name) + " MASTERED!  +" + S(masteryCoins(b)) + " COINS, +" + S(MASTERY_KG) + " KG CARRY", BIOME[b].col);
        msg("ITS CLIMATE NOW TIRES YOU HALF AS MUCH", BIOME[b].col);
        audio.play(S_CRAFT);
        save();
    }
}

void Game::progressTick(float dt) {
    masteryCd -= dt;
    if (masteryCd > 0.f) return;
    masteryCd = 2.f;  // (cheap, but there is no need to look every frame)
    checkChapters();
    checkMastery();
}
