// xp_tuning.hpp - how much Hunting XP each biome pays, so the climb to the next gate takes about the same number of kills everywhere.
//
// Without this the animals of every biome are worth about the same (6-8 XP a kill), while each gate asks for far more XP than the one
// before it (see world/gates.hpp: level 3 / 6 / 10 / 15 is 21 / 183 / 805 / 2,528 XP in total). The multiplier below scales the Hunting XP
// of every kill made in that biome (Ranged XP and the delves are not touched). The target for each climb, with the rest of it coming
// from the biome's boss (BossDef::xp in animals/bosses.hpp, 25-55% of the climb):
//     desert   level 3 -> 6    162 XP     about 12 kills + the boss
//     swamp    level 6 -> 10   622 XP     about 36 kills + the boss
//     snow     level 10 -> 15  1723 XP    about 48 kills + the boss
//     mountain level 15 -> 20  3101 XP    about 64 kills + the boss
// Home (and anywhere that is not one of the four biomes) pays the base amount. Retune a biome by changing its number here.
#pragma once
#include <algorithm>
#include <cmath>
#include "core/data.hpp"
#include "player/skills.hpp"

inline float huntXpMul(int biome) {
    switch (biome) {
        case B_DESERT: return 1.0f;
        case B_SWAMP: return 1.5f;
        case B_SNOW: return 3.0f;
        case B_MOUNTAIN: return 4.5f;
        default: return 1.0f;  // home, the homestead, interiors and delves
    }
}

// ---- the delves (Abandoned Mine, Frozen Dungeon, Endless Depths)
// Their fights are harder than the wild hunt, but they must not be a shortcut past the gates' hunting levels: the Frostbound King used to pay
// 2,500 XP x 1.6 and came back every 30 minutes, more than the whole climb to level 15. Every Hunting XP grant in a delve now goes through
// delveXp: the base amount (the monster table's `xp`, the king's tier bonus, the Depths' boss) times DELVE_XP_MUL, and shrinking by
// the same anti-farm rule as the wild hunt once the hunter is past the level at which that delve stops being a challenge.
constexpr float DELVE_XP_MUL = 0.6f;
inline int delveXp(int base, int hunterLevel, int recommendedLevel) {
    return std::max(1, (int)std::lround(base * DELVE_XP_MUL * xpFalloff(hunterLevel, recommendedLevel)));
}
