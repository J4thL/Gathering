// chapters.hpp - the story chapters and the biome mastery goals: pure data, read by game_gates.cpp.
//
// CHAPTERS: after the first eight hunts the elder's story goes on by itself, one objective at a time, following the road the gates make:
// open the desert gate, slay its guardian, open the swamp gate, slay its guardian ... eight steps, four biomes. A chapter has no quest to
// accept and no one to turn it in to: it is checked in the background and pays coins (and a few materials toward the next gate) the moment
// it is done. They never replace the bounties, so there is always coin to earn while a chapter takes its time.
//
// MASTERY: each of the four biomes has four goals - hunt every species that lives there, hunt MASTERY_KILLS of them in all, find every landmark
// on its map and slay its guardian. All four earns, once and for good: coins, MASTERY_KG more carrying capacity everywhere, and half the
// climate in that biome (the heat, the cold, the thin air or the bog tires the hunter half as much; in the swamp poison also lasts half as long).
#pragma once
#include "core/data.hpp"

enum ChapterKind { CH_GATE, CH_BOSS };
struct Chapter {
    const char* title;
    int kind;     // CH_GATE: that biome's gate is open. CH_BOSS: that biome's guardian has been slain at least once
    int biome;
    int coins;
    int mat, matN;  // optional material reward (toward the next gate's offering)
    int bandages;
    const char* elder;  // what Elder Holt says while this chapter is the one to do
};
constexpr int CHAPTER_N = 8;
inline const Chapter CHAPTERS[CHAPTER_N] = {
    {"THE SEALED GATE", CH_GATE, B_DESERT, 100, -1, 0, 2, "THE ROAD SOUTH IS SEALED. THE DESERT GATE ASKS FOR A LEVEL AND AN OFFERING."},
    {"THE SUN KING", CH_BOSS, B_DESERT, 200, M_COPPERBAR, 3, 0, "SANDMANE RULES THE DUNES. SLAY HIM AND THE SWAMP GATE WILL LISTEN."},
    {"THE BOG ROAD", CH_GATE, B_SWAMP, 150, -1, 0, 2, "THE SWAMP GATE IS SEALED. IT ASKS MORE THAN THE FIRST DID."},
    {"OLD SNAPJAW", CH_BOSS, B_SWAMP, 300, M_IRONBAR, 3, 0, "SNAPJAW LURKS IN THE BOG. END HIM AND THE SNOWS WILL OPEN."},
    {"THE WHITE ROAD", CH_GATE, B_SNOW, 250, -1, 0, 3, "THE SNOW GATE IS SEALED. DRESS WARM AND BRING THE OFFERING."},
    {"WHITE DEATH", CH_BOSS, B_SNOW, 500, M_GOLDBAR, 1, 0, "THE WHITE DEATH STALKS THE SNOWS. FELL IT AND THE MOUNTAIN CALLS."},
    {"THE HIGH GATE", CH_GATE, B_MOUNTAIN, 400, -1, 0, 3, "THE MOUNTAIN GATE IS THE LAST. IT ASKS THE MOST."},
    {"CRAGSHADE", CH_BOSS, B_MOUNTAIN, 1000, -1, 0, 0, "CRAGSHADE IS THE LAST GUARDIAN. FELL HIM AND THE WILD IS YOURS."},
};

constexpr int MASTERY_KG = 5;          // carrying capacity per mastered biome, everywhere
constexpr float MASTERY_CLIMATE = 0.5f;  // how much of the biome's climate penalty is left once it is mastered
inline bool hasMastery(int biome) { return biome == B_DESERT || biome == B_SWAMP || biome == B_SNOW || biome == B_MOUNTAIN; }
inline int masteryKillGoal(int biome) { return biome == B_DESERT ? 40 : biome == B_SWAMP ? 50 : biome == B_SNOW ? 60 : 70; }  // hunts of the biome's own species
inline int masteryCoins(int biome) { return biome == B_DESERT ? 300 : biome == B_SWAMP ? 500 : biome == B_SNOW ? 800 : 1200; }
inline int masteryKgFor(int mask) {
    int n = 0;
    for (int b = 0; b < B_COUNT; b++)
        if (hasMastery(b) && (mask >> b & 1)) n++;
    return n * MASTERY_KG;
}

// how far along a biome's four goals are
struct MasteryProg {
    int species = 0, speciesN = 0;  // native species hunted / native species
    int kills = 0, killsN = 0;      // hunts of them (capped at the goal) / the goal
    int lm = 0, lmN = 0;            // landmarks found / landmarks on the map (0 while the map has not been visited)
    bool boss = false;              // the guardian has been slain
    int pips() const { return (speciesN > 0 && species >= speciesN) + (kills >= killsN) + (lmN > 0 && lm >= lmN) + (boss ? 1 : 0); }
    bool done() const { return pips() == 4; }
};
