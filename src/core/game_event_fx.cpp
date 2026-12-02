// game_event_fx.cpp - small particle effects for the moments that used to be only a floating word: healing, warming, level ups, and every farming action.
// They all come from a few helpers so they look related: sparkles that rise, a ring that spreads along the ground, droplets that fall, embers, leaf and soil chips.
// They use sfxRng, their own random stream, so they never change the game's own random sequences (saves, tests, hunting rolls).
#include <cmath>
#include "core/game.hpp"
#include "core/logic_util.hpp"
#include "animals/fauna.hpp"

namespace {
constexpr size_t MAX_PARTS = 900;  // (the particle list is shared with the weather and the fights: never let these crowd it)
}

// n sparkles rise off the spot, fading as they go; a few are white. `height` is how high they climb (about). Every other one is a small star (a plus of five
// specks that travel together), because a lone 1-pixel dot is easy to miss at this resolution.
void Game::fxSparkle(V2 at, u32 col, int n, float height) {
    for (int i = 0; i < n && parts.size() < MAX_PARTS - 6; i++) {
        const bool white = i % 4 == 3, star = i % 2 == 0;
        const float x = at.x + sfxRng.range(-8, 8), y = at.y + sfxRng.range(-2, 2), z = sfxRng.range(0, 10);
        const float vx = sfxRng.range(-6, 6), vz = sfxRng.range(18, 34) * height / 14.f, life = sfxRng.range(0.9f, 1.4f);
        const u32 c = white ? RGBA(255, 255, 255) : col;
        parts.push_back({x, y, z, vx, 0, vz, life, 1.4f, star ? RGBA(255, 255, 255) : c, 1, false});  // (a star has a white heart)
        if (!star) continue;
        parts.push_back({x - 1, y, z, vx, 0, vz, life, 1.4f, c, 1, false});
        parts.push_back({x + 1, y, z, vx, 0, vz, life, 1.4f, c, 1, false});
        parts.push_back({x, y, z + 1, vx, 0, vz, life, 1.4f, c, 1, false});
        parts.push_back({x, y, z - 1, vx, 0, vz, life, 1.4f, c, 1, false});
    }
}

// n specks fly out from the spot along the ground, as a ring that spreads about `radius` px (a level up, a spell, a pond).
void Game::fxRing(V2 at, u32 col, int n, float radius) {
    for (int i = 0; i < n && parts.size() < MAX_PARTS; i++) {
        const float ang = i * 6.2831853f / n, sp = radius / 0.45f;
        parts.push_back({at.x, at.y, 1.f, cosf(ang) * sp, sinf(ang) * sp * 0.5f, 0, 0.45f, 0.45f, col, i % 3 == 0 ? 2 : 1, false});
    }
}

// n droplets fall from a little above the spot and splash (watering, a cool drink, a pond).
void Game::fxDrops(V2 at, u32 col, int n) {
    for (int i = 0; i < n && parts.size() < MAX_PARTS; i++)
        parts.push_back({at.x + sfxRng.range(-6, 6), at.y + sfxRng.range(-3, 3), sfxRng.range(14, 24), sfxRng.range(-6, 6), sfxRng.range(-3, 3), sfxRng.range(-10, 20), 0.9f, 0.9f,
                         i % 3 == 0 ? RGBA(235, 246, 255) : col, 1, true});
}

// n embers drift up from the body and cool off (a warm drink or meal).
void Game::fxEmbers(V2 at, int n) {
    static const u32 EMBER[3] = {RGBA(255, 150, 60), RGBA(255, 200, 90), RGBA(255, 232, 150)};
    for (int i = 0; i < n && parts.size() < MAX_PARTS; i++)
        parts.push_back({at.x + sfxRng.range(-6, 6), at.y, sfxRng.range(2, 14), sfxRng.range(-8, 8), 0, sfxRng.range(14, 30), sfxRng.range(1.0f, 1.5f), 1.5f, EMBER[i % 3], sfxRng.range(0, 1) < 0.35f ? 2 : 1, false});
}

// a soft puff of dust that spreads and fades (like puff(), but from sfxRng: puff() uses the hunting sequence's random numbers, which an effect must never touch)
void Game::fxDust(V2 at, int n, u32 col) {
    for (int i = 0; i < n && parts.size() < MAX_PARTS; i++)
        parts.push_back({at.x + sfxRng.range(-4, 4), at.y + sfxRng.range(-1, 2), sfxRng.range(0, 4), sfxRng.range(-18, 18), sfxRng.range(-7, 7), sfxRng.range(8, 30), 0.75f, 0.75f,
                         i % 3 == 0 ? shadeC(col, 1.15f) : col, sfxRng.range(0, 1) < 0.55f ? 2 : 1, false});
}

// n chips fly out and fall back (the same as harvestChips(), but from sfxRng: harvestChips() uses the gathering rolls' random numbers)
void Game::fxChips(V2 at, u32 col, int n, float power) {
    for (int i = 0; i < n && parts.size() < MAX_PARTS; i++) {
        const float a = sfxRng.range(0.f, 6.2832f), sp = sfxRng.range(18.f, 70.f) * power;
        const float r = sfxRng.range(0, 1);
        const u32 c = r < 0.3f ? shadeC(col, 1.3f) : (r < 0.7f ? shadeC(col, 0.7f) : col);
        parts.push_back({at.x + sfxRng.range(-3, 3), at.y + 2, sfxRng.range(2, 9), cosf(a) * sp, sinf(a) * sp * 0.5f, sfxRng.range(30, 90) * power, 0.7f, 0.7f, c,
                         sfxRng.range(0, 1) < 0.25f ? 2 : 1, true});
    }
}

// An animal falls: a puff of dust, a few tufts of fur or feathers, and a little more for the rare and the legendary.
void Game::fxAnimalDeath(const Animal& a, bool byHunter) {
    if (a.pos.x < camX - 40 || a.pos.x > camX + LW + 40 || a.pos.y < camY - 40 || a.pos.y > camY + LH + 60) return;  // (nobody sees it)
    const V2 at(a.pos.x, a.pos.y);
    fxDust(at, 12 + (int)(a.bodyH * 0.8f), HEX(0xc0b090));
    fxRing(at, HEX(0xd8c8a8), 14, 16);                        // the thump of it landing
    fxChips(at + V2(0, -a.bodyH), HEX(0xd4c4a4), 9, 0.9f);  // tufts
    if (a.tier == TR_RARE) fxSparkle(at, HEX(0xbfe4ff), 6, 18);
    if (a.tier == TR_LEGENDARY) fxRing(at, C_GOLD, 20, 30), fxSparkle(at, C_GOLD, 14, 30);
    if (a.boss && byHunter) fxRing(at, HEX(0xff9a60), 24, 40), fxSparkle(at, C_GOLD, 14, 32);
}
