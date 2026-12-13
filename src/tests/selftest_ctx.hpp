// selftest_ctx.hpp - shared state of the `--selftest` suite, which is split by topic into selftest_*.cpp (run in order by selfTest()).
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <queue>
#include <set>
#include <string>
#include "core/game.hpp"
#include "art/export_sprites.hpp"

struct SelfTest {
    Game& g;
    int bad = 0;
    const int MEAT = itemMat(M_MEAT), HIDE = itemMat(M_HIDE), BONE = itemMat(M_BONE);
    int R_BONE = -1, R_ARROW = -1, R_BOLT = -1, R_BANDAGE = -1;  // the original recipes, looked up once
    std::string savedBytes;  // the player's own save, put back when the suite ends
    bool hadSave = false;

    explicit SelfTest(Game& game) : g(game) {
        R_BONE = findRecipe(RK_WEAPON, W_BONE, M_BONE);
        R_ARROW = findRecipe(RK_AMMO, AM_ARROW, M_BONE);
        R_BOLT = findRecipe(RK_AMMO, AM_BOLT, M_BONE);
        R_BANDAGE = findRecipe(RK_BANDAGE, 0, M_HIDE);
        std::ifstream in(g.savePath(), std::ios::binary);
        if (in) {
            hadSave = true;
            savedBytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
    }
    void check(bool ok, const char* what) {
        printf("  [%s] %s\n", ok ? "ok" : "FAIL", what);
        if (!ok) bad++;
    }
    void fillWithJunk() {
        g.p.inv.clear();
        g.p.inv.maxWeight = 1e6f;  // "full" here means all 100 slots used; weight has its own checks below
        int slotsLeft = g.p.bagCap();
        for (int m = M_TUSK; m < M_CARCASS_N && slotsLeft > 0; m++, slotsLeft--) g.p.inv.add(itemMat(m), 50);
        for (int w = 0; w < W_COUNT && slotsLeft > 0; w++, slotsLeft--) g.p.inv.add(itemWpn(w), 1);
        for (int a = 0; a < AM_COUNT && slotsLeft > 0; a++, slotsLeft--) g.p.inv.add(itemAmmo(a), 10);
        g.p.inv.add(ITEM_CONS0 + C_BANDAGE, 2);
        slotsLeft--;
        // anything left: extra bows (each its own slot) to take the last slots
        while (slotsLeft-- > 0) g.p.inv.add(itemWpn(W_BOW), 1);
    }
    int findRecipe(int kind, int out, int firstMat) const {
        for (int r = 0; r < RECIPE_N; r++)
            if (RECIPES[r].kind == kind && RECIPES[r].out == out && RECIPES[r].mat[0] == firstMat) return r;
        return -1;
    }
    void writeFile(const std::string& text) {
        std::ofstream out(g.savePath(), std::ios::binary | std::ios::trunc);
        out << text;
    }
    void removeAll() {
        std::remove(g.savePath().c_str());
        std::remove((g.savePath() + ".v1.bak").c_str());
        std::remove((g.savePath() + ".tmp").c_str());
        std::remove((g.savePath() + ".bak").c_str());
    }
};

// each topic below runs against the same Game, in this order (later topics rely on the state the earlier ones leave)
void testInventoryClass(SelfTest& t);  // the Inventory class: stacking, slots, weight
void testGameRules(SelfTest& t);  // game rules: new hunter, full pack, hotbar, weapons, recipes
void testScreensAndSaves(SelfTest& t);  // inventory screen, crafting, saving and migration
void testWorldRules(SelfTest& t);  // gathering, structures, consumables, gear, maps and travel
void testSkillsAndTrophies(SelfTest& t);  // skill bonuses, skill XP, trophies and skills
void testTownAndFeedback(SelfTest& t);  // town NPCs, HUD feedback, wildlife and audio
void testWeather(SelfTest& t);  // the weather schedule, the weather state machine and its effects
void testSwampStealth(SelfTest& t);  // swamp reeds hide the hunter from an animal's eyes; the lurking alligator is only drawn lower
void testBushes(SelfTest& t);    // bush reactions: rustle, snow shed, flushed hares, cover
void testIceSpikes(SelfTest& t);  // ice spikes: placement, break, come back small and grow
void testSnowLife(SelfTest& t);  // the seal, its breathing holes and the dive, blizzards and the snowfields' hunters
void testDesertRoutines(SelfTest& t);  // the desert's daily routines: shade beds, the fennec by night, sandstorms
void testCoyotePacks(SelfTest& t);  // coyote packs: spawning, the pack chase, a fallen leader, the dusk call
void testRoadrunnerHunt(SelfTest& t);  // the roadrunner's prey: lizards and rattlesnakes
void testAmbushOnlyRattler(SelfTest& t);  // the hit-and-run ambush is the rattlesnake's alone
void testBiteEffects(SelfTest& t);  // what a wild animal's bite does besides the damage: venom, bleeding, stun, hold, weakness
void testRoles(SelfTest& t);  // enemy roles: the lynx's hit and run, bat swarms, spider broods, the frost mage's mending
void testMoreRoles(SelfTest& t);  // enemy roles, part two: spider spit, the knight's shield, the mage's blink, dormant golems and skeletons
void testEagle(SelfTest& t);  // the golden eagle: circling, diving, climbing away
void testCrawlerAnimations(SelfTest& t);  // the crawlers' animation sets: pictures, banks, clips, what the state plays
void testAnimalFeedback(SelfTest& t);  // animal sounds, bite marks and the hit-pause
void testDesertAmbush(SelfTest& t);  // the rattlesnake's ambush: coiled, a rattled warning, one strike, then it backs off

// Puts a campfire / chest down the way a player does: the cursor over a free tile within reach, then a click (Game::placeStructureAtCursor).
inline bool placeAtCursor(Game& g, int kind) {
    const int px = (int)(g.p.pos.x / TS), py = (int)(g.p.pos.y / TS);
    for (int r = 1; r <= 4; r++)
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx++) {
                const int tx = px + dx, ty = py + dy;
                if (!g.placeCheck(tx, ty)) continue;
                g.in.mx = (int)(tx * TS + 8 - g.camX);
                g.in.my = (int)(ty * TS + 8 - g.camY);
                return g.placeStructureAtCursor(kind);
            }
    return false;
}
