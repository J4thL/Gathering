// delve_render.cpp - drawing the delves: monsters, floor warnings, traps, chests, the darkness with its pools of light, the boss bar.
#include <algorithm>
#include "core/game.hpp"

namespace {
float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
}

// a filled, flattened circle (the floor is seen from above at an angle) in screen space
static void discS(Game& g, int cx, int cy, int rx, u32 col) {
    const int ry = std::max(1, (int)(rx * 0.72f));
    for (int dy = -ry; dy <= ry; dy++) {
        const float k = 1.f - (float)(dy * dy) / (float)(ry * ry);
        const int half = (int)(rx * sqrtf(std::max(0.f, k)));
        g.fillRect(cx - half, cy + dy, half * 2 + 1, 1, col);
    }
}
static void ringS(Game& g, int cx, int cy, int rx, u32 col) {
    const int ry = std::max(1, (int)(rx * 0.72f));
    for (int i = 0; i < 48; i++) {
        const float a = i * 6.2832f / 48.f;
        g.fillRect(cx + (int)(cosf(a) * rx), cy + (int)(sinf(a) * ry), 1, 1, col);
    }
}

// floor level: trap plates, the warning circles of coming attacks, scorch marks
void Game::drawDelveFloor() {
    for (const DTrap& t : dtraps) {
        if (t.pos.x < camX - 20 || t.pos.x > camX + LW + 20 || t.pos.y < camY - 20 || t.pos.y > camY + LH + 20) continue;
        int st = 0;
        if (t.kind == TR_SPIKE) st = t.t < 1.8f ? 0 : (t.t < 2.2f ? 1 : (t.t < 2.9f ? 2 : 0));
        else st = t.t < 1.6f ? 0 : (t.t < 2.2f ? 1 : (t.t < 3.0f ? 2 : 0));
        const RuinSet* u = ruinSet();
        sprW(t.kind == TR_SPIKE ? (u ? u->spike[st] : A.D.spike[st]) : (u ? u->vent[st] : A.D.vent[st]), t.pos.x, t.pos.y);
    }
    for (const Hazard& h : hazards) {
        const int sx = (int)h.pos.x - camX, sy = (int)h.pos.y - camY;
        if (sx < -120 || sx > LW + 120 || sy < -120 || sy > LH + 120) continue;
        const bool ice = h.kind != HZ_ROCK;
        const RuinSet* u = ruinSet();  // (in the Endless Depths the "ice" attacks are bursts of stone and sun-fire)
        if (!h.fired) {
            const float k = clampf(h.t / h.delay, 0.f, 1.f);
            const u32 base = ice ? (u ? HEX(0xffc060) : HEX(0x6ac8ff)) : HEX(0xe0a060);
            discS(*this, sx, sy, (int)h.r, withA(base, (int)(28 + 60 * k)));
            ringS(*this, sx, sy, (int)h.r, withA(HEX(0xff6a5a), 200));
            discS(*this, sx, sy, std::max(1, (int)(h.r * k)), withA(HEX(0xff6a5a), (int)(30 + 50 * k)));  // fills as the moment nears
            if (h.kind == HZ_ROCK && h.delay - h.t < 0.45f) {  // the stone falls
                const float fall = (h.delay - h.t) / 0.45f;
                sprW(A.D.rockChunk, h.pos.x, h.pos.y - fall * 90.f);
            }
        } else {
            const float k = clampf((h.t - h.delay) / h.after, 0.f, 1.f);
            if (h.kind == HZ_ROCK) discS(*this, sx, sy, (int)(h.r * 0.8f), withA(HEX(0x3a3128), (int)(110 * (1 - k))));
            else {
                discS(*this, sx, sy, (int)(h.r * (0.7f + 0.3f * k)), withA(u ? HEX(0xfff0c8) : HEX(0xdff6ff), (int)(120 * (1 - k))));
                if (h.r < 40.f) sprW(u ? u->sandSpike[std::min(2, (int)(k * 3.f))] : A.D.iceSpike[std::min(2, (int)(k * 3.f))], h.pos.x, h.pos.y);
                else {  // the big ones throw up a ring of spikes
                    for (int i = 0; i < 9; i++) {
                        const float a = i * 0.698f;
                        sprW(u ? u->sandSpike[std::min(2, (int)(k * 3.f))] : A.D.iceSpike[std::min(2, (int)(k * 3.f))], h.pos.x + cosf(a) * h.r * 0.8f, h.pos.y + sinf(a) * h.r * 0.58f);
                    }
                }
            }
        }
    }
}

void Game::drawDChest(const DChest& c) {
    sprW(A.D.chest[std::max(0, std::min(3, c.tier))][0], c.pos.x, c.pos.y);
    const float g = fmodf(timeAcc * 0.9f + c.pos.x * 0.03f, 2.4f);
    if (g < 0.25f) {
        const int gx = (int)c.pos.x - camX + 4, gy = (int)c.pos.y - camY - 14;
        fillRect(gx, gy - 1, 1, 3, RGBA(255, 255, 255, 220));
        fillRect(gx - 1, gy, 3, 1, RGBA(255, 255, 255, 220));
    }
    if (c.tier == 3) sprS(A.glowCool, (int)c.pos.x - camX, (int)c.pos.y - camY - 8, false, 0.5f + 0.2f * sinf(timeAcc * 3.f));
}

void Game::drawMonster(const Monster& m) {
    const MonsterDef& D = MONDEF(m.kind);
    if (m.pos.x < camX - 60 || m.pos.x > camX + LW + 60 || m.pos.y < camY - 70 || m.pos.y > camY + LH + 60) return;
    int st = MS_IDLE, fr = 0;
    const bool moving = m.vel.len() > 3.f && m.state == MN_CHASE;
    switch (m.state) {
        case MN_IDLE: st = MS_IDLE; fr = (int)(m.animT * 2.2f) & 1; break;
        case MN_CHASE: st = moving ? MS_WALK : MS_IDLE; fr = moving ? ((int)(m.animT * (m.kind == MK_BAT ? 14.f : 9.f)) & 3) : ((int)(m.animT * 2.2f) & 1); break;
        case MN_ATK: case MN_CAST: {
            float wind = D.windup;
            if (m.kind == MK_KING) wind = m.atkType == 0 ? 0.7f : m.atkType == 3 ? 0.6f : m.atkType == 1 ? 0.9f : m.atkType == 2 ? 0.8f : m.atkType == 4 ? 1.0f : m.atkType == 5 ? 0.8f : 1.1f;
            const bool cast = m.state == MN_CAST && monsterHasCast(m.kind);
            st = cast ? MS_CAST : MS_ATK;
            fr = m.stT < wind * 0.55f ? 0 : (m.stT < wind + 0.25f ? 1 : 2);
            break;
        }
        case MN_HURT: st = MS_HURT; fr = 0; break;
        case MN_DEAD: st = MS_DEATH; fr = std::min(3, (int)(m.deadT / 0.16f)); break;
    }
    if (m.dormant) {  // a low mound of rock or of ice: nothing to say what lies under it
        const bool iceM = (D.flags & MF_ICE) != 0;
        const bool sandM = iceM && ruinSet() != nullptr;  // (in the Depths the mounds are sandstone)
        const u32 hi = sandM ? HEX(0xe8d4a0) : iceM ? HEX(0xeaf6ff) : HEX(0xa09680), base = sandM ? HEX(0xc0a070) : iceM ? HEX(0xbcdcec) : HEX(0x77705f), lo = sandM ? HEX(0x80643c) : iceM ? HEX(0x7ea8c2) : HEX(0x4d483c);
        const int cx = (int)m.pos.x - camX, cy = (int)m.pos.y - camY;
        for (int r = 0; r < 9; r++) {
            const float t = (r - 4.f) / 4.5f;
            const int hw = (int)(8.f * sqrtf(std::max(0.f, 1.f - t * t)));
            fillRect(cx - hw, cy - 9 + r, hw * 2 + 1, 1, r < 3 ? hi : r < 6 ? base : lo);
        }
        fillRect(cx - 3, cy - 7, 2, 1, hi);
        fillRect(cx + 2, cy - 4, 2, 2, lo);
        return;
    }
    const MonsterBank& bank = ruinSet() && A.MD.built ? A.MD : A.M;  // (tomb dress in the Endless Depths)
    if (!bank.built) return;
    const Spr& s = bank.get(m.kind, std::max(0, std::min((int)F_COUNT - 1, m.face8)), st, fr);
    if (!s.ok()) return;
    float alpha = 1.f;
    if (m.state == MN_DEAD && m.deadT > 22.f) alpha = clampf((30.f - m.deadT) / 8.f, 0.f, 1.f);
    sprW(s, m.pos.x, m.pos.y, false, alpha);
    if (m.flash > 0 && s.flash) {
        Spr f = s;
        f.t = s.flash;
        sprW(f, m.pos.x, m.pos.y, false, m.flash / 0.16f * 0.85f * alpha);
    }
    if (m.elite && m.state != MN_DEAD) {  // a gold glint marks the elites
        const float pulse = 0.25f + 0.15f * sinf(timeAcc * 4.f + m.id);
        sprS(A.glowCool, (int)m.pos.x - camX, (int)m.pos.y - camY - (int)D.bodyH, false, pulse);
    }
    if (m.state != MN_DEAD && m.kind != MK_KING && (m.hpShow > 0 || m.elite)) {
        const int bx = (int)m.pos.x - camX - 10, by = (int)m.pos.y - camY - (int)(D.bodyH * 2 + 8);
        bar(bx, by, 20, 2, (float)m.hp / m.maxhp, m.elite ? HEX(0xe8b83a) : HEX(0xd8443f), HEX(0x3a1a18));
        if (m.hpShow > 0 || m.elite) textC((int)m.pos.x - camX, by - 7, std::string(m.elite ? "ELITE " : "") + monName(m.kind), m.elite ? C_GOLD : C_DIM, 1, true);
    }
}

// things that hang or fly above the hunter's head: the support beams and the ice bolts
void Game::drawDelveOverlay() {
    for (const MProj& b : mprojs) {
        if (b.kind == 1) {  // the spider's spit: a green glob
            const int bx = (int)b.pos.x - camX, by = (int)b.pos.y - camY;
            fillRect(bx - 1, by - 1, 3, 3, HEX(0x9be15d));
            fillRect(bx, by - 2, 1, 5, HEX(0xc4f08f));
            fillRect(bx - 2, by, 5, 1, HEX(0xc4f08f));
            continue;
        }
        sprW(ruinSet() ? ruinSet()->sandBolt : A.D.iceBolt, b.pos.x, b.pos.y, false, 1.f, atan2f(b.dir.y, b.dir.x) * 57.2958, true);
        sprS(A.glowCool, (int)b.pos.x - camX, (int)b.pos.y - camY, false, 0.7f);
    }
}

// ------------------------------------------------------------------ the dark
// ------------------------------------------------------------------ HUD pieces
void Game::drawBossBar() {
    if (delve == DV_ENDLESS && (bossIdx < 0 || bossIdx >= (int)mons.size() || mons[bossIdx].state == MN_DEAD || !mons[bossIdx].awake) && !p.dead)
        textC(LW / 2, 3, "FLOOR " + S(endlessFloor) + "   TIER " + S(endlessTier(endlessFloor) + 1) + "   BEST " + S(endlessBest), HEX(0xc59aff), 1, true);
    if (bossIdx < 0 || bossIdx >= (int)mons.size()) return;
    const Monster& m = mons[bossIdx];
    if (m.state == MN_DEAD || !m.awake) return;
    drawBossFrame("THE " + delveBossName(), (float)m.hp / m.maxhp, m.phase == 3 ? HEX(0xe05a5a) : (m.phase == 2 ? HEX(0xe0a03a) : (ruinSet() ? HEX(0xe8c050) : HEX(0x5ab8ff))), 3, m.phase == 3,
                  S(std::max(0, m.hp)) + " / " + S(m.maxhp));
}

void Game::drawDelveBanner() {
    if (delveBanT <= 0 || state != ST_PLAY || delve < 0) return;
    const float k = std::min(1.f, (3.5f - delveBanT) * 5.f), out = std::min(1.f, delveBanT * 2.f);
    if (out < 0.35f) return;
    const std::string name = DELVE_NAME[delve];
    std::string sub;
    if (delve == DV_ENDLESS) sub = "FLOOR " + S(endlessFloor) + "  -  " + (endlessBossFloor(endlessFloor) ? std::string("BOSS FLOOR") : "TIER " + S(endlessTier(endlessFloor) + 1));
    else if (delve == DV_MINE) sub = "DARK - FALLING ROCKS - BRING A PICKAXE";
    else if (delve == DV_FROST3) sub = "THE KING AWAITS BEYOND THE DOOR";
    else sub = "LEVEL " + S(delve - DV_FROST0 + 1) + " OF 4";
    const int y = 21 - (int)((1.f - k) * 50);
    const u32 col = delve == DV_ENDLESS ? HEX(0xc59aff) : delveIsFrost(delve) ? HEX(0x9fdcff) : HEX(0xe0a060);
    const int glyph = delve == DV_ENDLESS ? ui::G_PORTAL : delveIsFrost(delve) ? ui::G_SNOW : ui::G_GEM;
    drawBanner(LW / 2, y, name, sub, col, glyph, 3.5f - delveBanT);
}
