#pragma once
// ui_style.hpp - the look of the interface, "the hunter's lodge": dark carved wood for frames and menus, warm parchment for anything you read,
// brass for trim and highlights, with green / red / blue kept for meaning only. One small palette, so every screen is dressed from the same list.
#include "core/gfx.hpp"

namespace ui {
// carved wood (menus, the HUD, tooltips)
const u32 WOOD_EDGE = HEX(0x140d07), WOOD_DARK = HEX(0x2b1d12), WOOD_MID = HEX(0x4a3524), WOOD_LIGHT = HEX(0x6a4a2a);
// brass (trim, studs, the highlight line, the chosen button)
const u32 BRASS_DEEP = HEX(0x6b4a2e), BRASS_DARK = HEX(0x92693a), BRASS = HEX(0xc9973a), BRASS_LIGHT = HEX(0xf2c94c);
// parchment (the pack, crafting, skills and other screens you read) and the ink written on it
const u32 PARCH_LIGHT = HEX(0xfaf3dc), PARCH_HI = HEX(0xf4ecd4), PARCH = HEX(0xe6dcbe), PARCH_SHADE = HEX(0xc2b088), PARCH_FRAME = HEX(0xbfa878),
          PARCH_EDGE = HEX(0x7a6240), INK = HEX(0x3a2616);

// a stable pseudo-random number from two integers: the wood grain and the paper fibres are made from it, so they never shimmer between frames
inline unsigned hash2(unsigned a, unsigned b) {
    unsigned h = a * 374761393u + b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// the little 9 x 9 pictures that sit on a window's title ribbon ('#' is a lit pixel)
enum Glyph { G_GEAR, G_HELP, G_SCROLL, G_COIN, G_FLOWER, G_SCISSORS, G_CHEST, G_LEAF, G_PORTAL, G_BRICK, G_HOUSE, G_SKULL, G_SUN, G_SNOW, G_PEAK, G_DROP, G_GEM, G_COUNT };
inline const char* const* glyphRows(int g) {
    static const char* const ROWS[G_COUNT][9] = {
        {"...###...", ".#.###.#.", "..#####..", "###...###", "###...###", "###...###", "..#####..", ".#.###.#.", "...###..."},  // gear
        {"..#####..", ".##...##.", ".##...##.", ".....##..", "....##...", "....##...", ".........", "....##...", "....##..."},  // question mark
        {".#######.", "#.......#", "#.#####.#", "#.......#", "#.#####.#", "#.......#", "#.####..#", "#.......#", ".#######."},  // notice / scroll
        {"..#####..", ".#.....#.", "#...#...#", "#..###..#", "#...#...#", "#..###..#", "#...#...#", ".#.....#.", "..#####.."},  // coin
        {"...#.#...", "..#####..", "...###...", "..#####..", "...#.#...", "....#....", "..#.#.#..", "...###...", "....#...."},  // flower
        {"#.......#", "##.....##", ".##...##.", "..##.##..", "...###...", "..##.##..", ".##...##.", "##.....##", "#.......#"},  // scissors
        {".#######.", "#########", "#.......#", "#########", "#...#...#", "#...#...#", "#.......#", "#########", "........."},  // chest
        {"......###", ".....####", "....#####", "...######", "..#####..", ".#####...", "#####....", "##.......", "#........"},  // leaf
        {"..#####..", ".#.....#.", "#..###..#", "#.#...#.#", "#.#...#.#", "#.#...#.#", "#..###..#", ".#.....#.", "..#####.."},  // portal ring
        {"#########", "#...#...#", "#########", "..#...#..", "#########", "#...#...#", "#########", "..#...#..", "#########"},  // bricks
        {"....#....", "...###...", "..#####..", ".#######.", "#########", ".##...##.", ".##.#.##.", ".##.#.##.", ".#######."},  // house
        {"..#####..", ".#######.", "##.###.##", "##.###.##", ".#######.", "..##.##..", "..#####..", "..#.#.#..", "........."},  // skull
        {"....#....", ".#..#..#.", "..#####..", "..#####..", "#########", "..#####..", "..#####..", ".#..#..#.", "....#...."},  // sun
        {"....#....", ".#..#..#.", "..#.#.#..", "...###...", "#########", "...###...", "..#.#.#..", ".#..#..#.", "....#...."},  // snowflake
        {"....#....", "...###...", "..#####..", "..##.###.", ".###.####", "#########", "#########", ".........", "........."},  // peak
        {"....#....", "....#....", "...###...", "..#####..", ".#######.", ".#######.", ".#######.", "..#####..", "...###..."},  // drop
        {"..#####..", ".#######.", "#########", ".#######.", "..#####..", "...###...", "....#....", ".........", "........."},  // gem
    };
    return ROWS[g < 0 || g >= G_COUNT ? 0 : g];
}

// the colours a title ribbon can wear: base, light edge, dark edge
enum Accent { ACC_RED, ACC_GREEN, ACC_BLUE, ACC_BRASS, ACC_BROWN, ACC_COUNT };
struct RibbonCol { u32 base, light, dark; };
inline RibbonCol ribbonCol(int a) {
    static const RibbonCol C[ACC_COUNT] = {{HEX(0x8a2e2a), HEX(0xb04a40), HEX(0x5a1e1c)}, {HEX(0x3f7a2a), HEX(0x5fa040), HEX(0x245018)},
                                           {HEX(0x2e4a6a), HEX(0x4a6a90), HEX(0x1c2e46)}, {HEX(0x8a6a2a), HEX(0xb8903c), HEX(0x5a4418)},
                                           {HEX(0x6a4a2a), HEX(0x8a6a3a), HEX(0x3a2814)}};
    return C[a < 0 || a >= ACC_COUNT ? 0 : a];
}
}  // namespace ui
