// town_props_def.hpp - which props the town has besides its buildings (market stalls, the notice board, a hay cart, crate stacks, a trough, the
// flagpole, bunting), how big their pictures are and which tiles they block. No graphics in here: the world generator (worldgen.hpp) places them
// and the art (art/town_props.hpp) paints them. In the world they are three prop kinds (P_TPROP low and wide, P_TPOLE tall and thin, P_TBUNT bunting
// with no collision and no shadow); Prop::ph holds the TownPropId.
#pragma once
#include <algorithm>

enum TownPropId {
    TP_STALL0, TP_STALL1, TP_STALL2, TP_STALL3,   // produce, cloth, bakery and herb stalls (3 x 2 tiles)
    TP_NOTICE,                         // the notice board (1 tile)
    TP_CART,                           // a hay cart (3 x 1)
    TP_STACK0, TP_STACK1, TP_STACK2,   // crates and a barrel / barrels / sacks (2 x 1)
    TP_TROUGH,                         // horse trough and hitching post (3 x 1)
    TP_FLAGPOLE,                       // the town flag (1 tile)
    TP_BUNT96, TP_BUNT144,             // bunting strung between two street lamps 6 / 9 tiles apart (no collision)
    TP_HEDGE0, TP_HEDGE1,              // a clipped hedge, plain and flowering (1 tile; they line the gardens)
    TP_BED,                            // a flower bed (2 x 1)
    TP_FOUNTAIN,                       // the fountain in the south court (2 x 2)
    TP_GATEPOST,                       // a stone gate post with a lantern (1 tile)
    TP_COUNT
};
struct TownPropDef {
    int w, h, ax, ay;      // picture size and anchor
    int footW, footH;      // the blocked tiles: footW wide (centred on the anchor), footH deep (up from the anchor); 0 = walk through
    int shadow;            // 0 none, 1 wide (low things), 2 standing (tall things)
};
inline const TownPropDef& townPropDef(int id) {
    static const TownPropDef D[TP_COUNT] = {
        {56, 56, 28, 52, 3, 2, 1}, {56, 56, 28, 52, 3, 2, 1}, {56, 56, 28, 52, 3, 2, 1}, {56, 56, 28, 52, 3, 2, 1},
        {32, 37, 16, 34, 1, 1, 2},
        {56, 40, 28, 36, 3, 1, 1},
        {34, 36, 17, 34, 2, 1, 1}, {34, 36, 17, 34, 2, 1, 1}, {34, 36, 17, 34, 2, 1, 1},
        {50, 28, 25, 25, 3, 1, 1},
        {26, 90, 13, 86, 1, 1, 2},
        {98, 22, 49, 34, 0, 0, 0}, {146, 22, 73, 34, 0, 0, 0},
        {18, 18, 9, 16, 1, 1, 1}, {18, 18, 9, 16, 1, 1, 1},
        {34, 18, 17, 16, 2, 1, 0},
        {46, 44, 23, 40, 2, 2, 1},
        {16, 44, 8, 42, 1, 1, 2},
    };
    return D[std::max(0, std::min(TP_COUNT - 1, id))];
}

