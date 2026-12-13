// gates.hpp - what the hunter must bring to a gate before it opens onto the next biome.
// The chain is linear: desert -> swamp -> snow -> mountain. Each gate asks for a hunting level, an offering of materials (taken from the
// pack when offered) and, after the first, that the boss of the biome before it has been slain at least once (bossBiome).
// Tune the table to rebalance; nothing else needs to change.
#pragma once
#include "core/data.hpp"
#include "player/skills.hpp"

struct GateReq {
    int map;          // the biome this gate opens onto
    int prereq;       // the biome whose gate must be open first (-1 = none)
    int bossBiome;    // the biome whose boss must have fallen at least once (-1 = none); the kill count is saved, so it never needs asking twice
    int huntLevel;    // hunting level needed
    int nMat;
    struct { int mat, n; } mats[3];
};

static const GateReq GATES[] = {
    {B_DESERT, -1, -1, 3, 3, {{M_WOOD, 12}, {M_STONE, 8}, {M_HIDE, 4}}},
    {B_SWAMP, B_DESERT, B_DESERT, 6, 3, {{M_COPPERBAR, 5}, {M_LEATHER, 6}, {M_ROPE, 3}}},
    {B_SNOW, B_SWAMP, B_SWAMP, 10, 3, {{M_IRONBAR, 5}, {M_FUR, 8}, {M_ROPE, 4}}},
    {B_MOUNTAIN, B_SNOW, B_SNOW, 15, 3, {{M_IRONBAR, 6}, {M_GOLDBAR, 2}, {M_PLANK, 8}}},
};
constexpr int GATE_N = (int)(sizeof(GATES) / sizeof(GATES[0]));

inline const GateReq* gateFor(int map) {
    for (int i = 0; i < GATE_N; i++)
        if (GATES[i].map == map) return &GATES[i];
    return nullptr;  // home and the homestead have no gate to open
}
