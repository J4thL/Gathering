// game_swamp_wildlife.cpp - the swamp's ambient wildlife: a heron that wades and strikes at fish and takes off heavily when it hears the hunter, turtles basking on logs
// that slip into the water, fish that circle under the murk (shadows) and leap in a ring of ripples, bats at dusk and night, and a chorus of frogs that swell their
// throats and call. None of it is huntable and none of it drops anything: it is scenery that reacts. (The sprites are art/swamp_wildlife_art.hpp.)
//
// Where things are is a function of the map and the clock only (the same hashed cells as the dragonflies and the lily pads, so nothing is stored or saved); the one thing that
// is remembered is when a creature was last frightened (g_crit), and everything after that is a timeline measured from that moment. They hear the hunter by the swamp's noise
// system: a hunter who stands still is hard to notice, walking is heard, a sprint more so, and splashing through murk or creaking along the boardwalk carries further
// (Game::hunterNoiseMul, dev slider "swamp noise"). The dev slider "swamp wildlife" scales how much of it there is (0 = none, the old empty water).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include "core/game.hpp"
#include "core/logic_util.hpp"

namespace {
using namespace swlm::wl;

struct Crit {
    float scareT = -1e9f;  // when it was frightened
    float dx = 1.f, dy = 0.f;  // the way it went (away from the hunter)
    float base = 0.f;      // the clock its calm routine counts from (set when it settles again)
    int lastCycle = -1;    // the last call cycle (frogs), to voice each call once
};
std::unordered_map<uint64_t, Crit> g_crit;
int g_critMap = -1;
float g_lastCroak = -1e9f;

inline uint64_t ckey(int kind, int cx, int cy) { return ((uint64_t)kind << 56) ^ ((uint64_t)(uint32_t)(cx + 4096) << 28) ^ (uint64_t)(uint32_t)(cy + 4096); }
inline int swg(const World& w, int tx, int ty) {  // 0 mud, 1 dark moss, 2 trail, 3 murk, 4 bog, -1 anything else
    tx = std::max(0, std::min(MW - 1, tx));
    ty = std::max(0, std::min(MH - 1, ty));
    switch (w.tile[ty][tx]) {
        case T_MUD: return 0;
        case T_DARK: return 1;
        case T_DIRT: return 2;
        case T_MURK: return 3;
        case T_BOG: return 4;
        default: return -1;
    }
}
}  // namespace

// ---- everything on and over the water: the shadows and leaps of the fish, the heron, the turtles, the chorus frogs. The ones that must sort with the hunter and the props
// (heron, turtles, frogs) are put in swWild for the y-sorted layer; the rest is drawn here.
void Game::drawSwampWildlife(int tx0, int ty0, int tx1, int ty1) {
    swWild.clear();
    if (world.mapId != B_SWAMP || interior >= 0 || delve >= 0) return;
    const float wk = clampf(world.tune.swampWildlife, 0.f, 1.f);
    if (wk < 0.02f) return;
    if (g_critMap != world.mapId) { g_crit.clear(); g_critMap = world.mapId; }
    if (g_crit.size() > 400)
        for (auto it = g_crit.begin(); it != g_crit.end();) it = (timeAcc - it->second.scareT > 120.f && it->second.lastCycle < 0) ? g_crit.erase(it) : std::next(it);
    const float t = timeAcc, lvl = clampf(world.tune.swampWater, 0.f, 1.f);
    const float x0 = (float)(tx0 * TS), y0 = (float)(ty0 * TS), x1 = (float)((tx1 + 1) * TS), y1 = (float)((ty1 + 1) * TS);
    const float night = 1.f - daylight();
    const float nk = clampf((night - 0.2f) / 0.3f, 0.f, 1.f);  // frogs call from dusk on
    // how far the hunter is heard: standing still is quiet, a sprint loud, and the swamp's own noise (water, planks) carries
    const float hear = (!p.walking && !p.sprinting ? 0.6f : p.sprinting ? 1.5f : 1.f) * hunterNoiseMul();
    auto dist = [&](float x, float y) { return hypotf(x - p.pos.x, y - p.pos.y); };
    auto awayDir = [&](Crit& c, float x, float y, float lift) {
        float dx = x - p.pos.x, dy = y - p.pos.y + lift;
        const float d = hypotf(dx, dy);
        if (d < 0.5f) { dx = 1.f; dy = -0.3f; } else { dx /= d; dy /= d; }
        c.dx = dx; c.dy = dy;
    };
    auto all4 = [&](int px, int py, int rx, int ry, int g) {
        for (int k = 0; k < 4; k++)
            if (swg(world, (px + (k & 1 ? rx : -rx)) / TS, (py + (k & 2 ? ry : -ry)) / TS) != g) return false;
        return true;
    };
    auto ring = [&](float wx, float wy, float r, int a) {
        if (a <= 2) return;
        const int n = std::max(10, (int)(r * 4.f));
        for (int k = 0; k < n; k++) {
            const float an = 6.2831853f * k / n;
            fillRect((int)lroundf(wx + r * cosf(an)) - camX, (int)lroundf(wy + r * 0.55f * sinf(an)) - camY, 1, 1, RGBA(176, 214, 184, a));
        }
    };
    auto drops = [&](float wx, float wy, float q, int n, uint32_t seed, int a) {  // a splash's droplets, flung up and falling back (q seconds after it)
        if (q < 0.f || q > 0.6f) return;
        for (int i = 0; i < n; i++) {
            const uint32_t h = hash2((int)seed, i, 7771u);
            const float vx = ((int)(h & 15u) - 7.5f) * 3.4f, vz = 34.f + (float)((h >> 4) & 15u) * 2.2f;
            const float z = vz * q - 110.f * q * q;
            if (z < 0.f) continue;
            fillRect((int)lroundf(wx + vx * q) - camX, (int)lroundf(wy - z) - camY, 1, 1, RGBA(206, 234, 244, (int)(a * (1.f - q / 0.6f))));
        }
    };
    auto shadowEll = [&](float cx, float cy, float rx, float ry, int a) {  // a soft dark ellipse on the water, two bands
        for (int j = -(int)ry; j <= (int)ry; j++) {
            const float w = rx * sqrtf(std::max(0.f, 1.f - (float)(j * j) / (ry * ry)));
            fillRect((int)lroundf(cx - w) - camX, (int)lroundf(cy) + j - camY, std::max(1, (int)lroundf(2.f * w)), 1, RGBA(8, 22, 16, a));
        }
    };

    // ------------------------------------------------------------ fish: shadows circling under the murk, and a leap now and then
    {
        const int FC = 72;
        for (int ccy = std::max(0, (int)y0 / FC - 1); ccy <= (int)y1 / FC; ccy++)
            for (int ccx = std::max(0, (int)x0 / FC - 1); ccx <= (int)x1 / FC; ccx++) {
                const uint32_t h = hash2(ccx, ccy, 9201u);
                if ((h & 7u) >= 5u) continue;
                const int ax = ccx * FC + 22 + (int)((h >> 4) % 28u), ay = ccy * FC + 20 + (int)((h >> 10) % 30u);
                if (ax < x0 - 60 || ax > x1 + 60 || ay < y0 - 60 || ay > y1 + 60) continue;
                if (!(all4(ax, ay, 18, 11, 3) || all4(ax, ay, 18, 11, 4))) continue;
                Crit& c = g_crit[ckey(1, ccx, ccy)];
                float dt = t - c.scareT;
                if (dt >= 8.f && dist((float)ax, (float)ay) < 78.f * hear) { c.scareT = t; awayDir(c, (float)ax, (float)ay, 0.f); dt = 0.f; }
                float vis = 1.f, dart = 0.f;
                if (dt >= 0.f && dt < 8.f) {
                    dart = std::min(dt, 1.3f) * 96.f;                                               // they bolt
                    vis = dt < 1.3f ? 1.f - dt / 1.3f : dt < 7.f ? 0.f : (dt - 7.f);               // gone, then drifting back
                }
                const int nF = 2 + (int)((h >> 8) & 1u);
                auto fishPos = [&](int i, float tt, float& fx, float& fy, float& vx) {
                    const float w = (i & 1 ? -1.f : 1.f) * (0.32f + 0.07f * i), rx = 11.f + 4.f * i, ry = 5.f + 2.f * i, phs = ((h >> (12 + i)) & 15u) * 0.4f;
                    fx = ax + rx * cosf(w * tt + phs);
                    fy = ay + ry * sinf(w * tt + phs);
                    vx = -rx * w * sinf(w * tt + phs);
                };
                // the leap: one fish of the school, once in a while
                const float P = 11.f + (float)((h >> 9) & 7u), off = (float)((h >> 16) & 255u) / 255.f * P;
                const float lt = fmodf(t + off, P);
                const bool leaping = vis > 0.5f && lt < 1.9f;
                float lfx = 0.f, lfy = 0.f, lvx = 1.f;
                if (leaping) fishPos(0, t - lt, lfx, lfy, lvx);
                const float ds = lvx >= 0.f ? 1.f : -1.f;
                for (int i = 0; i < nF; i++) {
                    float fx, fy, vx;
                    fishPos(i, t, fx, fy, vx);
                    if (i == 0 && leaping && lt < 1.0f) continue;                                    // that one is out of the water
                    float px = fx + c.dx * dart, py = fy + c.dy * dart * 0.6f;
                    if (dt >= 0.f && dt < 8.f && vis <= 0.f) continue;
                    const bool fl = (dt >= 0.f && dt < 1.3f) ? c.dx < 0.f : vx < 0.f;
                    sprW(A.fishShade[((int)(t * 8.f) + i * 5) & 15], px, py, fl, std::min(1.f, vis) * lvl * wk * 0.85f);
                }
                if (leaping) {
                    if (lt < 0.9f) { ring(lfx, lfy, 2.f + lt * 10.f, (int)((1.f - lt / 0.9f) * 120 * lvl * wk)); drops(lfx, lfy, lt, 5, h, (int)(200 * wk)); }
                    if (lt < 1.0f) {
                        const float u = lt / 1.0f, ex = lfx + ds * u * 26.f, z = 17.f * 4.f * u * (1.f - u);
                        sprW(A.fishLeap[std::min(15, (int)(u * 15.99f))], ex, lfy - z, ds < 0.f, wk);
                    } else {
                        const float q = lt - 1.0f, ex = lfx + ds * 26.f;
                        if (q < 0.9f) { ring(ex, lfy, 2.f + q * 10.f, (int)((1.f - q / 0.9f) * 130 * lvl * wk)); drops(ex, lfy, q, 6, h + 5u, (int)(210 * wk)); }
                    }
                }
            }
    }

    // ------------------------------------------------------------ the heron
    {
        const int HC = 112;
        for (int ccy = std::max(0, (int)y0 / HC - 1); ccy <= (int)y1 / HC; ccy++)
            for (int ccx = std::max(0, (int)x0 / HC - 1); ccx <= (int)x1 / HC; ccx++) {
                const uint32_t h = hash2(ccx, ccy, 9101u);
                if ((h & 7u) >= 3u) continue;
                const float ax = (float)(ccx * HC + 22 + (int)((h >> 4) % 68u)), ay = (float)(ccy * HC + 22 + (int)((h >> 10) % 68u));
                if (ax < x0 - 130 || ax > x1 + 130 || ay < y0 - 130 || ay > y1 + 130) continue;
                if (!all4((int)ax, (int)ay, 9, 5, 3)) continue;
                Crit& c = g_crit[ckey(0, ccx, ccy)];
                float dt = t - c.scareT;
                const float RET = 53.5f;
                if (dt >= RET && dist(ax, ay) < 120.f * hear) {  // it has heard the hunter: up it goes, with a harsh call
                    c.scareT = t; awayDir(c, ax, ay, -26.f); dt = 0.f;
                    const float d = dist(ax, ay);
                    audio.play(S_SCREECH, 0.22f * clampf(1.2f - d / 500.f, 0.15f, 1.f));
                }
                const float wdir = (h >> 20) & 1u ? 1.f : -1.f, hoff = (float)((h >> 21) % 26u);
                if (dt >= 0.f && dt < RET) {
                    float x = ax, y = ay, z = 0.f, al = 1.f;
                    int fr;
                    if (dt < 0.9f) {  // the take-off: a heavy flap off the water, feet trailing
                        const float k = dt * dt * 25.f;
                        x = ax + c.dx * k; y = ay + c.dy * k * 0.5f; z = dt * 7.f; fr = ((int)(dt * 13.f)) & 15;
                        ring(ax, ay, 3.f + dt * 9.f, (int)((1.f - dt / 0.9f) * 130 * lvl * wk));
                        drops(ax, ay, dt, 8, h, (int)(220 * wk));
                    } else if (dt < 5.5f) {
                        const float k = 20.f + (dt - 0.9f) * 62.f;
                        x = ax + c.dx * k; y = ay + c.dy * k * 0.5f; z = 6.f + std::min(26.f, (dt - 0.9f) * 12.f); fr = ((int)(dt * 8.f)) & 15;
                        al = dt > 4.3f ? 1.f - (dt - 4.3f) / 1.2f : 1.f;
                    } else if (dt < 50.f) continue;
                    else {  // coming back in to land, from the side it left by
                        const float s = (RET - dt) / 3.5f;
                        x = ax + c.dx * s * s * 150.f; y = ay + c.dy * s * s * 75.f; z = 26.f * s; fr = ((int)(dt * 8.f)) & 15;
                        al = std::min(1.f, (dt - 50.f) / 0.8f);
                        c.base = c.scareT + RET;
                    }
                    if (x < x0 - 90 || x > x1 + 90 || y < y0 - 90 || y > y1 + 90 + z) continue;
                    if (al > 0.02f) {
                        shadowEll(x, y + 1.f, 11.f - z * 0.1f, 3.f, (int)(46 * lvl * wk * al));
                        const bool fl = dt < 50.f ? c.dx < 0.f : c.dx > 0.f;
                        swWild.push_back({&A.heron[HE_FLY][fr], x, y - z, y + 60.f, al * wk, fl});
                    }
                    continue;
                }
                // calm: stand, wade a few steps, stand, strike at a fish, stand (a 26 s round)
                const float tn = t - c.base + hoff, cyc = floorf(tn / 26.f), u = tn - cyc * 26.f;
                const bool even = ((int)cyc & 1) == 0;
                const float moveD = all4((int)(ax + wdir * 11.f), (int)ay, 9, 5, 3) ? 10.f : 0.f;
                const float wp = u < 6.f ? 0.f : u < 10.f ? (u - 6.f) / 4.f : 1.f;
                const float off = moveD * (even ? wp : 1.f - wp);
                const float x = ax + wdir * off, y = ay;
                const bool face = even ? wdir > 0.f : wdir < 0.f;
                int st = HE_STAND, fr = ((int)(t * 7.f + (h & 15u))) & 15;
                if (u >= 6.f && u < 10.f && moveD > 0.f) { st = HE_WADE; fr = (int)((u - 6.f) / 4.f * 26.7f) & 15; }
                else if (u >= 16.f && u < 17.15f) { st = HE_STRIKE; fr = std::min(15, (int)((u - 16.f) * 14.f)); }
                if (st == HE_WADE && fr % 8 == 0) ring(x, y + 1.f, 2.f + (u - 6.f), (int)(60 * lvl * wk));
                {
                    const float q = u - 16.43f;  // the bill meets the water: rings and droplets in front of it
                    const float fx = x + (face ? 15.f : -15.f), fy = y - 1.f;
                    if (q >= 0.f && q < 0.9f) { ring(fx, fy, 2.f + q * 9.f, (int)((1.f - q / 0.9f) * 140 * lvl * wk)); drops(fx, fy, q, 7, h + 9u, (int)(220 * wk)); }
                }
                shadowEll(x, y + 1.f, 9.f, 2.f, (int)(44 * lvl * wk));
                // a pale reflection of the long neck is too fine to draw by strips; the legs standing in the water get a ring
                swWild.push_back({&A.heron[st][fr], x, y, y, wk, !face});
            }
    }

    // ------------------------------------------------------------ turtles on logs
    {
        const int TC = 88;
        for (int ccy = std::max(0, (int)y0 / TC - 1); ccy <= (int)y1 / TC; ccy++)
            for (int ccx = std::max(0, (int)x0 / TC - 1); ccx <= (int)x1 / TC; ccx++) {
                const uint32_t h = hash2(ccx, ccy, 9301u);
                if ((h & 7u) >= 3u) continue;
                const int ax = ccx * TC + 26 + (int)((h >> 4) % 36u), ay = ccy * TC + 24 + (int)((h >> 10) % 40u);
                if (ax < x0 - 50 || ax > x1 + 50 || ay < y0 - 50 || ay > y1 + 50) continue;
                if (!all4(ax, ay, 16, 7, 3)) continue;
                bool shore = false;  // a log lies where the water meets the bank
                for (int k = 0; k < 8 && !shore; k++) {
                    const float an = k * 0.7854f;
                    const int g = swg(world, (ax + (int)(cosf(an) * 38.f)) / TS, (ay + (int)(sinf(an) * 38.f)) / TS);
                    shore = g >= 0 && g <= 2;
                }
                if (!shore) continue;
                const int var = (int)((h >> 12) & 1u);
                const bool flip = ((h >> 13) & 1u) != 0u;
                Crit& c = g_crit[ckey(2, ccx, ccy)];
                float dt = t - c.scareT;
                if (dt >= 27.4f && dist((float)ax, (float)ay) < 86.f * hear) { c.scareT = t; dt = 0.f; }
                int st = TU_BASK, fr = ((int)(t * 5.f + (h & 15u))) & 15;
                if (dt >= 0.f && dt < 27.4f) {
                    if (dt < 1.2f) { st = TU_DIVE; fr = std::min(15, (int)(dt / 1.2f * 15.99f)); }
                    else if (dt < 26.f) { st = TU_EMPTY; fr = 0; }
                    else { st = TU_DIVE; fr = 15 - std::min(15, (int)((dt - 26.f) / 1.4f * 15.99f)); }
                    const float q = dt - 0.55f, sx = (float)ax + (flip ? -16.f : 16.f);   // the splash where it went in
                    if (q >= 0.f && q < 0.9f) { ring(sx, (float)ay + 2.f, 2.f + q * 9.f, (int)((1.f - q / 0.9f) * 130 * lvl * wk)); drops(sx, (float)ay + 2.f, q, 6, h, (int)(210 * wk)); }
                    const float q2 = dt - 26.9f;  // and where it climbs out
                    if (q2 >= 0.f && q2 < 0.8f) ring(sx, (float)ay + 2.f, 2.f + q2 * 6.f, (int)((1.f - q2 / 0.8f) * 90 * lvl * wk));
                }
                swWild.push_back({&A.turtle[var][st][fr], (float)ax, (float)ay, (float)ay + 5.f, wk, flip});
            }
    }

    // ------------------------------------------------------------ frogs calling from the shore
    {
        const int CC = 48;
        for (int ccy = std::max(0, (int)y0 / CC - 1); ccy <= (int)y1 / CC; ccy++)
            for (int ccx = std::max(0, (int)x0 / CC - 1); ccx <= (int)x1 / CC; ccx++) {
                const uint32_t h = hash2(ccx, ccy, 9401u);
                if ((h & 7u) >= 3u) continue;
                const bool daySpot = ((h >> 16) & 3u) == 0u;  // a few are seen quietly by day
                if (nk < 0.05f && !daySpot) continue;
                const int ax = ccx * CC + 8 + (int)((h >> 4) % 32u), ay = ccy * CC + 8 + (int)((h >> 10) % 32u);
                if (ax < x0 - 40 || ax > x1 + 40 || ay < y0 - 40 || ay > y1 + 40) continue;
                const int own = swg(world, ax / TS, ay / TS);
                if (own < 0 || own > 1) continue;  // it sits on the mud or moss ...
                int wxd = 0, wyd = 0;
                for (int k = 0; k < 4 && !wxd && !wyd; k++) {  // ... at the water's edge
                    const int ddx = k == 0 ? 1 : k == 1 ? -1 : 0, ddy = k == 2 ? 1 : k == 3 ? -1 : 0;
                    const int g = swg(world, (ax + ddx * 14) / TS, (ay + ddy * 14) / TS);
                    if (g == 3 || g == 4) { wxd = ddx; wyd = ddy; }
                }
                if (!wxd && !wyd) continue;
                const int var = (int)((h >> 12) & 1u);
                const bool flip = wxd < 0;  // it faces the water (sideways ones face right)
                Crit& c = g_crit[ckey(3, ccx, ccy)];
                float dt = t - c.scareT;
                if (dt >= 15.f && dist((float)ax, (float)ay) < 52.f * hear) { c.scareT = t; dt = 0.f; }
                const float wx = (float)ax + wxd * 12.f, wy = (float)ay + wyd * 8.f + 3.f;  // the water beside it
                if (dt >= 0.f && dt < 15.f) {
                    if (dt < 0.7f) { ring(wx, wy, 2.f + dt * 8.f, (int)((1.f - dt / 0.7f) * 130 * lvl * wk)); drops(wx, wy, dt, 4, h, (int)(200 * wk)); }
                    if (dt < 14.f) continue;  // under the water
                }
                float al = dt >= 14.f && dt < 15.f ? dt - 14.f : 1.f;
                // the call: every 3.4 s, a rolling wave across the shore (the phase follows the position), most frogs joining in on any one beat
                const float per = 3.4f, tt = t + (float)((h >> 18) & 255u) / 255.f * per + (float)ax * 0.006f;
                const int cyc = (int)floorf(tt / per);
                const float u = tt - cyc * per;
                const bool calls = nk > 0.3f && (hash2(cyc, (int)(h & 0xffffu), 9501u) & 3u) != 0u;
                int st = CF_IDLE, fr = ((int)(t * 5.f + (h & 15u))) & 15;
                if (calls && u < 1.6f) {
                    st = CF_CALL; fr = std::min(15, (int)(u / 1.6f * 15.99f));
                    const float d = dist((float)ax, (float)ay);
                    if (c.lastCycle != cyc) {
                        c.lastCycle = cyc;
                        if (d < 300.f && t - g_lastCroak > 0.4f) { g_lastCroak = t; audio.play(S_CROAK, 0.11f * wk * clampf(1.f - d / 300.f, 0.f, 1.f) * (0.6f + 0.4f * nk)); }
                    }
                    ring(wx, wy, 2.f + u * 6.f, (int)((1.f - u / 1.6f) * 100 * lvl * wk));
                    if (u > 0.5f) ring(wx, wy, 2.f + (u - 0.5f) * 6.f, (int)((1.f - (u - 0.5f) / 1.1f) * 70 * lvl * wk));
                }
                swWild.push_back({&A.cfrog[var][st][fr], (float)ax, (float)ay + 3.f, (float)ay + 3.f, al * wk * (daySpot ? 1.f : std::min(1.f, nk * 2.f)), flip});
            }
    }
}

// ---- bats flitting over the swamp at dusk and in the night, drawn before the darkness so the lamps, the fires and the glowing amber light them
void Game::drawSwampBats() {
    if (world.mapId != B_SWAMP || interior >= 0 || delve >= 0) return;
    const float wk = clampf(world.tune.swampWildlife, 0.f, 1.f);
    const float nk = clampf(((1.f - daylight()) - 0.3f) / 0.3f, 0.f, 1.f) * wk;
    if (nk < 0.03f) return;
    const float t = timeAcc;
    const float x0 = camX - 90.f, y0 = camY - 90.f, x1 = camX + LW + 90.f, y1 = camY + LH + 90.f;
    const float hear = (!p.walking && !p.sprinting ? 0.6f : p.sprinting ? 1.5f : 1.f) * hunterNoiseMul();
    const int BC = 150;
    for (int ccy = std::max(0, (int)y0 / BC - 1); ccy <= (int)y1 / BC; ccy++)
        for (int ccx = std::max(0, (int)x0 / BC - 1); ccx <= (int)x1 / BC; ccx++) {
            const uint32_t h = hash2(ccx, ccy, 9601u);
            if ((h & 3u) >= 2u) continue;
            const float ax = (float)(ccx * BC + 30 + (int)((h >> 4) % 90u)), ay = (float)(ccy * BC + 30 + (int)((h >> 10) % 90u));
            Crit& c = g_crit[ckey(4, ccx, ccy)];
            const int n = 2 + (int)((h >> 6) & 1u);
            float dt = t - c.scareT;
            for (int i = 0; i < n; i++) {
                const float u = t * (0.55f + 0.08f * i) + ((h >> (12 + i * 3)) & 7u) * 0.9f;
                float x = ax + 58.f * sinf(0.55f * u + i) + 16.f * sinf(1.9f * u + 1.f), y = ay + 34.f * sinf(0.42f * u + 0.8f + i) + 9.f * sinf(2.3f * u);
                const float z = 30.f + 10.f * sinf(0.9f * u + i);
                if (dt >= 15.f && hypotf(x - p.pos.x, y - p.pos.y) < 66.f * hear) { c.scareT = t; c.dx = x - p.pos.x; c.dy = y - p.pos.y; const float d = std::max(1.f, hypotf(c.dx, c.dy)); c.dx /= d; c.dy /= d; dt = 0.f; }
                float al = 1.f;
                if (dt >= 0.f && dt < 15.f) {
                    const float k = std::min(dt, 3.f) * 80.f;
                    x += c.dx * k; y += c.dy * k - std::min(dt, 3.f) * 12.f;
                    al = dt < 1.4f ? 1.f : dt < 3.f ? 1.f - (dt - 1.4f) / 1.6f : dt < 14.f ? 0.f : dt - 14.f;
                }
                if (al <= 0.02f || x < x0 || x > x1 || y - z < y0 || y - z > y1) continue;
                const int fr = ((int)(t * (dt >= 0.f && dt < 3.f ? 20.f : 12.f) + i * 3)) & 15;
                sprW(A.bat[fr], x, y - z, false, al * nk);
            }
        }
}
