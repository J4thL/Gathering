#pragma once
// status_fx.hpp - the colours of the status effects, in one place: the tint on the body, the particles, the little icon on the HUD and the glow at the edge of
// the screen all use the same one, so a colour always means the same thing (green = poison, ice blue = frost slow, red = weakened, gold = held or stunned).
#include "core/gfx.hpp"

inline const u32 SC_POISON = RGBA(150, 228, 62);  // a sickly yellow-green: it shows on a green shirt and on grass
inline const u32 SC_FROST = RGBA(140, 205, 255);
inline const u32 SC_WEAK = RGBA(214, 84, 96);
inline const u32 SC_HELD = RGBA(255, 214, 90);
inline const u32 SC_FEAR = RGBA(225, 232, 255);

// Each icon is 5 x 5 pixels, one string per row; an X is a pixel. The shapes differ as well as the colours, so the effects can be told apart without the colour.
inline const char* const ICON_DROP[5] = {"..X..", ".XXX.", "XXXXX", "XXXXX", ".XXX."};     // poison, soaked, refreshed
inline const char* const ICON_SNOW[5] = {"X.X.X", ".XXX.", "XXXXX", ".XXX.", "X.X.X"};     // frost slow
inline const char* const ICON_DOWN[5] = {"..X..", "..X..", "XXXXX", ".XXX.", "..X.."};      // weakened
inline const char* const ICON_RING[5] = {"XXXXX", "X...X", "X...X", "X...X", "XXXXX"};     // held in place
inline const char* const ICON_FLAME[5] = {"..X..", ".XX..", ".XXX.", "XXXXX", ".XXX."};    // warm brew, by the fire
inline const char* const ICON_WIND[5] = {"XXXX.", ".....", ".XXXX", ".....", "XXX.."};      // a gale
