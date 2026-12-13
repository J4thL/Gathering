// game_status_fx.cpp - what a status effect looks like.
// The hunter and the animals each have timers for poison, stun, fear, frost slow, weakness and being held (combat/effects.hpp, game_boss.cpp, delve/delve.cpp).
// Until now the animals got two tiny dots and the hunter nothing at all, so a player slowed by a frost wolf or rooted by a boss could not tell why.
// Every effect now shows in up to four ways that agree with each other: a pulsing tint on the body, a few particles, an icon with a timer on the HUD (game_hud.cpp)
// and, for the hunter, a faint glow at the edge of the screen. The shape of the icon and of the particles differs per effect as well as the colour.
#include <cmath>
#include "core/game.hpp"
#include "core/logic_util.hpp"
#include "core/status_fx.hpp"

namespace {
inline int alphaOf(float a) { return (int)(255.f * clampf(a, 0.f, 1.f)); }
}  // namespace

// ================================================================== particles
void Game::updateStatusFx(float dt) {
    if (state == ST_TITLE) return;
    for (float& a : sfxAcc) a += dt;
    auto every = [&](int i, float period) {  // true once per `period` seconds
        if (sfxAcc[i] < period) return false;
        sfxAcc[i] = 0.f;
        return true;
    };
    auto spawn = [&](float x, float y, float z, float vx, float vy, float vz, float life, u32 col, int size, bool grav) {
        if (parts.size() < 900) parts.push_back({x, y, z, vx, vy, vz, life, life, col, size, grav});
    };
    if (!p.dead) {
        // poison: green bubbles rise off the body
        if (pPoisonT > 0 && every(0, 0.16f))
            spawn(p.pos.x + sfxRng.range(-5, 5), p.pos.y + 1, sfxRng.range(4, 18), sfxRng.range(-4, 4), 0, sfxRng.range(14, 26), 0.9f, SC_POISON, sfxRng.range(0, 1) < 0.5f ? 2 : 1, false);
        // frost: pale sparkles drift down from the shoulders
        if (pSlowT > 0 && every(1, 0.10f))
            spawn(p.pos.x + sfxRng.range(-6, 6), p.pos.y + 1, sfxRng.range(14, 26), sfxRng.range(-5, 5), 0, sfxRng.range(-14, -6), 0.7f, sfxRng.range(0, 1) < 0.5f ? SC_FROST : RGBA(255, 255, 255), 1, false);
        // weakened: dark red shards fall from the head
        if (pWeakT > 0 && every(2, 0.18f))
            spawn(p.pos.x + sfxRng.range(-4, 4), p.pos.y + 1, sfxRng.range(22, 28), sfxRng.range(-6, 6), 0, 0, 0.75f, SC_WEAK, 1, true);
    }
    if (!p.dead && interior < 0 && delve < 0) {
        // feet in water or mud: ripples and drops kicked up, a little faster when sprinting
        const uint8_t gt = world.tileAt(p.pos.x, p.pos.y);
        const bool murk = gt == T_MURK;  // the swamp's knee-deep water: ripples and dark silt, not dry clods
        const bool wet = gt == T_SHALLOW || gt == T_LAKE_SHALLOW, mud = gt == T_MUD || murk;
        if (p.walking && (wet || mud) && every(3, p.sprinting ? 0.17f : 0.28f)) {
            if (murk) {
                const int dep = world.murkDepthAtPos(p.pos.x, p.pos.y);  // 1 shallows, 3 deep: the deeper, the bigger the rings and the more is stirred up
                ripples.push_back({p.pos.x, p.pos.y + 1.f, 0.f, dep == 1 ? 0.55f : dep == 3 ? 1.1f : 0.8f});
                if (dep == 3) ripples.push_back({p.pos.x + sfxRng.range(-3, 3), p.pos.y + 3.f, -0.12f, 0.9f});
                // silt and duckweed flung up (olive and tan: blue drops would look like clean water), and now and then a bubble of marsh gas
                for (int i = 0; i < 4; i++) spawn(p.pos.x + sfxRng.range(-4, 4), p.pos.y, 1, sfxRng.range(-12, 12), sfxRng.range(-4, 4), sfxRng.range(24, 50), 0.5f, i == 0 ? RGBA(176, 196, 150) : (i == 1 ? RGBA(112, 138, 84) : RGBA(70, 90, 56)), i < 2 ? 2 : 1, true);
                if (sfxRng.range(0, 1) < (dep == 3 ? 0.6f : dep == 1 ? 0.15f : 0.35f)) spawn(p.pos.x + sfxRng.range(-5, 5), p.pos.y + 1, sfxRng.range(0, 4), 0, 0, sfxRng.range(10, 18), 0.8f, RGBA(166, 188, 130), 1, false);
            } else if (mud && curBiome == B_SWAMP && swampWetness(p.pos.x, p.pos.y) > 0.22f) {
                // wet mud squelches: a small splash of thin brown water as well as the clods
                ripples.push_back({p.pos.x, p.pos.y + 1.f, 0.f, 0.5f});
                for (int i = 0; i < 5; i++) spawn(p.pos.x + sfxRng.range(-5, 5), p.pos.y, 1, sfxRng.range(-16, 16), sfxRng.range(-4, 4), sfxRng.range(30, 62), 0.55f, i % 2 ? RGBA(150, 128, 92) : RGBA(46, 36, 24), i < 2 ? 2 : 1, true);
            } else if (wet) {
                ripples.push_back({p.pos.x, p.pos.y + 1.f, 0.f, 0.7f});
                for (int i = 0; i < 3; i++) spawn(p.pos.x + sfxRng.range(-4, 4), p.pos.y, 1, sfxRng.range(-14, 14), sfxRng.range(-4, 4), sfxRng.range(30, 60), 0.5f, i == 0 ? RGBA(235, 246, 255) : RGBA(130, 190, 230), 1, true);
            } else {
                for (int i = 0; i < 5; i++) spawn(p.pos.x + sfxRng.range(-5, 5), p.pos.y, 1, sfxRng.range(-16, 16), sfxRng.range(-4, 4), sfxRng.range(30, 62), 0.55f, i % 2 ? RGBA(196, 166, 124) : RGBA(58, 42, 26), i < 2 ? 2 : 1, true);  // (light and dark: brown on brown mud would vanish)
            }
        }
        // rain: drops bounce off the ground all over the screen (a hop and gone), more as the rain gets heavier
        if (rainK() > 0.12f && curBiome != B_SNOW) {
            const int n = (int)(rainK() * dt * 55.f + sfxRng.range(0, 1));
            for (int i = 0; i < n; i++) {  // each is a tiny crown: one drop up, two flung sideways
                const float x = camX + sfxRng.range(0, (float)LW), y = camY + sfxRng.range(0, (float)LH);
                spawn(x, y, 0, 0, 0, sfxRng.range(22, 34), 0.3f, RGBA(215, 232, 250), 1, true);
                spawn(x, y, 0, -11, 0, sfxRng.range(14, 22), 0.26f, RGBA(180, 208, 238), 1, true);
                spawn(x, y, 0, 11, 0, sfxRng.range(14, 22), 0.26f, RGBA(180, 208, 238), 1, true);
            }
        }
    }
    if (!p.dead) {
        // worn out: sweat flung off the head. Overloaded: the same, but slowly. On a speed tonic: a faint golden trail
        if (p.exhausted && every(5, 0.2f)) {
            const float side = sfxRng.range(0, 1) < 0.5f ? -1.f : 1.f;
            spawn(p.pos.x + sfxRng.range(-3, 3), p.pos.y, 24, side * sfxRng.range(8, 16), 0, sfxRng.range(20, 34), 0.55f, RGBA(215, 236, 255), sfxRng.range(0, 1) < 0.6f ? 2 : 1, true);
        } else if (p.inv.slowFactor() < 0.98f && p.walking && every(6, 0.7f)) {
            spawn(p.pos.x + sfxRng.range(-3, 3), p.pos.y, 24, sfxRng.range(-6, 6), 0, sfxRng.range(10, 20), 0.55f, RGBA(215, 236, 255), 2, true);
        }
        if (p.swiftT > 0 && p.walking && every(7, 0.08f))
            spawn(p.pos.x + sfxRng.range(-3, 3), p.pos.y + sfxRng.range(0, 2), sfxRng.range(1, 5), 0, 0, sfxRng.range(2, 8), 0.4f, RGBA(255, 232, 150), 1, false);
    }
    // the animals on screen
    for (const Animal& a : animals) {
        if (a.dead || a.gone) continue;
        if (a.pos.x < camX - 24 || a.pos.x > camX + LW + 24 || a.pos.y < camY - 24 || a.pos.y > camY + LH + 40) continue;
        const float h = a.bodyH * 2.f;
        if (a.poisonT > 0 && sfxRng.range(0, 1) < dt * 5.f)
            spawn(a.pos.x + sfxRng.range(-3, 3), a.pos.y, sfxRng.range(2, std::max(3.f, h)), sfxRng.range(-3, 3), 0, sfxRng.range(12, 22), 0.8f, SC_POISON, sfxRng.range(0, 1) < 0.4f ? 2 : 1, false);
        if (a.fearT > 0 && sfxRng.range(0, 1) < dt * 7.f) {  // cold sweat flung off the head
            const float side = sfxRng.range(0, 1) < 0.5f ? -1.f : 1.f;
            spawn(a.pos.x, a.pos.y, h + 2.f, side * sfxRng.range(10, 22), 0, sfxRng.range(18, 32), 0.55f, SC_FEAR, sfxRng.range(0, 1) < 0.4f ? 2 : 1, true);
        }
    }
}

// ================================================================== tints
void Game::statusTint(const Spr& s, float x, float y, bool mirror, u32 col, float alpha) {
    if (!s.flash || alpha < 0.02f) return;
    Spr f = s;
    f.t = s.flash;  // the solid-white silhouette the hit flash uses: coloured by the texture's colour modulation
    SDL_SetTextureColorMod(f.t, (Uint8)cR(col), (Uint8)cG(col), (Uint8)cB(col));
    sprW(f, x, y, mirror, clampf(alpha, 0.f, 1.f));
    SDL_SetTextureColorMod(f.t, 255, 255, 255);
}

void Game::drawHunterStatus(const Spr& s, float x, float y, bool mirror) {
    if (p.dead) return;
    if (pPoisonT > 0) statusTint(s, x, y, mirror, SC_POISON, (0.30f + 0.14f * sinf(timeAcc * 5.f)) * std::min(1.f, pPoisonT / 0.4f));  // (a green hunter in a green shirt: the tint has to be strong to show)
    if (pSlowT > 0) statusTint(s, x, y, mirror, SC_FROST, (0.22f + 0.05f * sinf(timeAcc * 9.f)) * std::min(1.f, pSlowT / 0.3f));
    if (pWeakT > 0) statusTint(s, x, y, mirror, SC_WEAK, (0.28f + 0.10f * sinf(timeAcc * 3.2f)) * std::min(1.f, pWeakT / 0.5f));
    if (pRootT > 0) {  // held: a gold ring turns on the ground around the feet
        const int cx = (int)x - camX, cy = (int)y - camY;
        for (int i = 0; i < 16; i++) {
            const float ang = timeAcc * 2.4f + i * 6.2831853f / 16.f;
            const int px = cx + (int)lroundf(cosf(ang) * 11.f), py = cy + (int)lroundf(sinf(ang) * 4.5f);
            const int a = alphaOf(0.55f + 0.35f * sinf(timeAcc * 10.f + i));
            fillRectF((float)px, (float)py, ((i & 1) ? 2 : 1) * fineK(), fineK(), withA(SC_HELD, a));
        }
    }
}

void Game::drawAnimalStatus(const Animal& a, const Spr& s, float y, bool mirror) {
    if (a.dead) return;
    if (a.poisonT > 0) statusTint(s, a.pos.x, y, mirror, SC_POISON, (0.30f + 0.14f * sinf(timeAcc * 5.f + a.pos.x)) * std::min(1.f, a.poisonT / 0.4f));
    if (a.fearT > 0) statusTint(s, a.pos.x, y, mirror, SC_FEAR, (0.22f + 0.14f * sinf(timeAcc * 24.f + a.pos.x)) * std::min(1.f, a.fearT / 0.3f));  // a fast shiver
    if (a.stunT > 0) {  // three stars circle over the head
        const int cx = (int)a.pos.x - camX, cy = (int)a.pos.y - camY - (int)(a.bodyH * 2 + 9 + a.air);
        for (int i = 0; i < 3; i++) {
            const float ang = timeAcc * 5.5f + i * 2.0943951f;
            const int sx = cx + (int)lroundf(cosf(ang) * 7.f), sy = cy + (int)lroundf(sinf(ang) * 2.5f);
            const bool front = sinf(ang) > 0;
            const u32 c = front ? SC_HELD : withA(SC_HELD, 150);
            const float k = fineK();  // (1 px normally; one real pixel with fine specks on)
            fillRectF(sx - k, (float)sy, 3 * k, k, c);
            fillRectF((float)sx, sy - k, k, 3 * k, c);
            if (front) fillRectF((float)sx, (float)sy, k, k, RGBA(255, 255, 255));
        }
    }
}

// ================================================================== the edge of the screen
// Only the hunter's own effects: a soft band of colour along the four edges, which breathes (poison, weakness) or holds steady (frost), and fades as the effect ends.
void Game::drawStatusEdges() {
    if (state == ST_TITLE || p.dead) return;
    struct E { u32 col; float a; };
    E es[3];
    int n = 0;
    if (pPoisonT > 0) es[n++] = {SC_POISON, 38.f * (0.65f + 0.35f * sinf(timeAcc * 4.f)) * std::min(1.f, pPoisonT / 0.5f)};
    if (pSlowT > 0) es[n++] = {SC_FROST, 46.f * std::min(1.f, pSlowT / 0.4f)};
    if (pWeakT > 0) es[n++] = {SC_WEAK, 34.f * (0.65f + 0.35f * sinf(timeAcc * 2.5f)) * std::min(1.f, pWeakT / 0.6f)};
    if (!n) return;
    SDL_BlendMode oldBm = SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(ren, &oldBm);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    static const int idx[6] = {0, 1, 2, 1, 3, 2};
    constexpr float W = 30.f;  // how far in the band reaches
    for (int k = 0; k < n; k++) {
        const Uint8 r = (Uint8)cR(es[k].col), g = (Uint8)cG(es[k].col), b = (Uint8)cB(es[k].col), a = (Uint8)clampf(es[k].a, 0.f, 255.f);
        const SDL_Color o{r, g, b, a}, i{r, g, b, 0};  // outer edge: the colour; inner edge: nothing
        auto quad = [&](float x0, float y0, float x1, float y1, bool outerFirst, bool vertical) {
            // a band between (x0,y0) and (x1,y1): the first side is the outer edge when outerFirst
            SDL_Vertex v[4];
            const SDL_Color c0 = outerFirst ? o : i, c1 = outerFirst ? i : o;
            if (vertical) {  // a band along the left or right: colour changes with x
                v[0] = SDL_Vertex{SDL_FPoint{x0, y0}, c0, {0, 0}};
                v[1] = SDL_Vertex{SDL_FPoint{x1, y0}, c1, {0, 0}};
                v[2] = SDL_Vertex{SDL_FPoint{x0, y1}, c0, {0, 0}};
                v[3] = SDL_Vertex{SDL_FPoint{x1, y1}, c1, {0, 0}};
            } else {  // along the top or bottom: colour changes with y
                v[0] = SDL_Vertex{SDL_FPoint{x0, y0}, c0, {0, 0}};
                v[1] = SDL_Vertex{SDL_FPoint{x1, y0}, c0, {0, 0}};
                v[2] = SDL_Vertex{SDL_FPoint{x0, y1}, c1, {0, 0}};
                v[3] = SDL_Vertex{SDL_FPoint{x1, y1}, c1, {0, 0}};
            }
            SDL_RenderGeometry(ren, nullptr, v, 4, idx, 6);
        };
        quad(0, 0, (float)LW, W, true, false);                        // top
        quad(0, (float)LH - W, (float)LW, (float)LH, false, false);   // bottom
        quad(0, 0, W, (float)LH, true, true);                         // left
        quad((float)LW - W, 0, (float)LW, (float)LH, false, true);    // right
    }
    SDL_SetRenderDrawBlendMode(ren, oldBm);
}

// ================================================================== the HUD
void Game::statusChip(int x, int y, const char* const* icon, u32 col, const std::string& label) {
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 5; c++)
            if (icon[r][c] == 'X') {
                fillRect(x + c + 1, y + r + 1, 1, 1, RGBA(20, 12, 6, 200));  // a dark shadow, so it reads on any ground
                fillRect(x + c, y + r, 1, 1, col);
            }
    text(x + 8, y - 1, label, col, 1, true);
}
