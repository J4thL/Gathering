// game_boss.cpp - boss animals: lairs, telegraphed attacks, the health bar, rewards and respawn (data in animals/bosses.hpp).
#include "core/game.hpp"
#include "core/logic_util.hpp"

// The lair: the walkable dry tile nearest the middle of the map (far from the gates, which sit at the edges).
V2 Game::bossLairPos() {
    if (bossLairMap == world.mapId) return bossLair;
    bossLairMap = world.mapId;
    const int cx = MW / 2, cy = MH / 2;
    bossLair = V2(cx * TS + TS / 2, cy * TS + TS / 2);
    if (world.lairX >= 0.f && world.lairY >= 0.f) {  // the generator gave it a den
        bossLair = V2(world.lairX, world.lairY);
        return bossLair;
    }
    for (int r = 0; r < std::max(MW, MH) / 2; r++) {
        bool found = false;
        for (int y = cy - r; y <= cy + r && !found; y++)
            for (int x = cx - r; x <= cx + r && !found; x++) {
                if (std::max(abs(x - cx), abs(y - cy)) != r) continue;
                if (world.solidTile(x, y) || world.water(x, y)) continue;
                bool open = true;  // a 3x3 patch of open ground, so the boss does not start wedged in
                for (int dy = -1; dy <= 1 && open; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if (world.solidTile(x + dx, y + dy) || world.water(x + dx, y + dy)) { open = false; break; }
                if (!open) continue;
                bossLair = V2(x * TS + TS / 2, y * TS + TS / 2);
                found = true;
            }
        if (found) break;
    }
    return bossLair;
}

Animal* Game::liveBoss() {
    for (auto& a : animals)
        if (a.boss && !a.dead && !a.gone) return &a;
    return nullptr;
}

void Game::bossKilled(Animal& a) {
    const int b = a.boss - 1;
    const BossDef* bd = bossForBiome(b);
    if (!bd || b < 0 || b >= B_COUNT) return;
    bossKills[b]++;
    bossCool[b] = BOSS_RESPAWN;
    const int pay = bd->coins + 40 * std::min(bossKills[b] - 1, 5);
    p.coins += pay;
    grantXp(SK_HUNTING, bd->xp * (25 + 6 * std::min(bossKills[b] - 1, 5)) / 25);  // (the kill itself has already paid its own XP, at the biome's rate)
    shakeAmt = 7.f;
    audio.play(S_FELL, 0.8f);
    msg(std::string(bd->name) + " IS SLAIN!  +" + S(pay) + " COINS", C_GOLD);
    checkChapters();
    checkMastery();
}

namespace {
// is q inside the cone from o (reach, half-angle) around dir?
bool inCone(V2 o, V2 dir, V2 q, float reach, float half) {
    const V2 d = q - o;
    const float L = d.len();
    if (L > reach) return false;
    if (L < 6.f) return true;
    const float c = (d.x * dir.x + d.y * dir.y) / L;
    return c >= cosf(half);
}
// distance from q to the segment o -> o + dir * len
[[maybe_unused]] float segDist(V2 o, V2 dir, float len, V2 q) {
    const V2 d = q - o;
    const float t = std::max(0.f, std::min(len, d.x * dir.x + d.y * dir.y));
    return dist(q, o + dir * t);
}
float phaseTime(const BossMoveDef& m, int ph, bool enr) {
    float t = ph == BP_PREP ? m.prep : ph == BP_WARN ? m.warn : ph == BP_EXEC ? m.exec : m.rec;
    if (enr && ph == BP_WARN) t = std::max(std::min(t, BOSS_MIN_WARN), t * BOSS_ENRAGE_SPEED);
    else if (enr && (ph == BP_PREP || ph == BP_RECOVER)) t *= BOSS_ENRAGE_SPEED;
    return t;
}

// ---------------------------------------------------------------- the ambush: OLD SNAPJAW's dive (BM_AMBUSH)
// PREP    he bellows, a pit of murk opens under him and he sinks (bubbles, rings, a splash as the back goes under)
// WARN    under the surface and untouchable: only the plates and the eyes show, a wake behind them, bubbles along his path. For the first part he follows the hunter
//         (the ring on the ground follows too); for the last BOSS_AMBUSH_LOCK seconds the spot is fixed, bubbles boil in it and rings close on it
// EXEC    he bursts up at the spot: a fountain, mud thrown out, a ring of spray, wide rings on the water; the jaws snap in the air
// RECOVER he is out of the water and open for a moment, streaming
constexpr u32 W_DARK = 0xff8a9a5c, W_MID = 0xffc6cf9a, W_LITE = 0xffeef3d8, MUD_A = 0xff4a3a24, MUD_B = 0xff6a5634, BUB = 0xffd6e6c0;

float smoothk(float x) { x = std::max(0.f, std::min(1.f, x)); return x * x * (3.f - 2.f * x); }

void bubble(Game& g, float x, float y, float rise = 1.f) {
    g.parts.push_back({x, y, g.frng.range(0.f, 3.f), g.frng.range(-5.f, 5.f), g.frng.range(-2.f, 2.f), g.frng.range(22.f, 40.f) * rise, g.frng.range(0.5f, 0.95f), 0.95f, g.frng.f() < 0.5f ? BUB : W_LITE, g.frng.f() < 0.25f ? 2 : 1, false});
}
void sprayUp(Game& g, V2 at, int n, float spread, float vzLo, float vzHi, u32 c0, u32 c1, u32 c2, int bigEvery = 5) {
    for (int k = 0; k < n; k++) {
        const float ang = g.frng.range(0.f, 6.2832f), sp = g.frng.range(spread * 0.15f, spread);
        g.parts.push_back({at.x + cosf(ang) * 4.f, at.y + sinf(ang) * 2.f, g.frng.range(0.f, 6.f), cosf(ang) * sp * 0.8f, sinf(ang) * sp * 0.5f, g.frng.range(vzLo, vzHi), g.frng.range(0.8f, 1.3f), 1.3f,
                           k % 3 == 0 ? c0 : (k % 3 == 1 ? c1 : c2), k % bigEvery == 0 ? 3 : (k % 2 ? 2 : 1), true});
    }
}
// the burst when he comes up
void ambushBurst(Game& g, const Animal& a, float R) {
    const V2 at = a.pos;
    sprayUp(g, at, 40, R * 1.1f, 120.f, 260.f, W_LITE, W_MID, W_DARK);          // the fountain
    sprayUp(g, at, 14, R * 1.5f, 80.f, 190.f, MUD_A, MUD_B, MUD_A, 2);         // mud thrown out
    for (int k = 0; k < 30; k++) {                                              // a ring of spray running out along the surface
        const float ang = k / 30.f * 6.2832f;
        g.parts.push_back({at.x + cosf(ang) * 8.f, at.y + sinf(ang) * 4.f, 1.f, cosf(ang) * R * 2.4f, sinf(ang) * R * 1.2f, 0.f, 0.42f, 0.42f, W_LITE, 1, false});
    }
    for (int k = 0; k < 4; k++) g.ripples.push_back({at.x, at.y, -0.13f * k, 1.15f, 2.4f - 0.2f * k, true});
    for (int k = 0; k < 10; k++) bubble(g, at.x + g.frng.range(-R * 0.8f, R * 0.8f), at.y + g.frng.range(-R * 0.4f, R * 0.4f));
}
void ambushRun(Game& g, Animal& a, const BossMoveDef& M, float el, float dt) {
    const float tot = std::max(0.05f, phaseTime(M, a.bossAct, a.bossEnr));
    const float f = std::max(0.f, std::min(1.f, el / tot));
    if (a.bossAct == BP_PREP) {
        a.sub = smoothk((f - 0.18f) / 0.82f);                 // the bellow first, then down
        static const float beat[3] = {0.f, 0.35f, 0.7f};
        while (a.bossStep < 3 && f >= beat[a.bossStep]) {     // rings from the body at three beats: the murk opening
            g.ripples.push_back({a.pos.x + g.frng.range(-6.f, 6.f), a.pos.y + g.frng.range(-2.f, 2.f), 0.f, 0.95f, 1.7f, true});
            a.bossStep++;
        }
        a.bossAux -= dt;
        if (a.bossAux <= 0.f) { a.bossAux = 0.04f; bubble(g, a.pos.x + g.frng.range(-45.f, 45.f) * (0.4f + a.sub), a.pos.y + g.frng.range(-4.f, 3.f)); }
        if (f >= 0.72f && !a.bossHit) {                       // the back goes under
            a.bossHit = true;
            sprayUp(g, a.pos, 16, 38.f, 60.f, 130.f, W_LITE, W_MID, W_DARK);
            g.ripples.push_back({a.pos.x, a.pos.y, 0.f, 1.0f, 2.2f, true});
            g.audio.play(S_DIVE, 0.85f);
        }
    } else if (a.bossAct == BP_WARN) {
        a.sub = 1.f;
        const bool locked = a.bossT <= BOSS_AMBUSH_LOCK;
        if (!locked) a.bossTgt = g.p.pos;                     // it follows the hunter
        else if (a.bossStep == 0) {                           // the moment it locks: a ping and rings closing on the spot
            a.bossStep = 1;
            g.audio.play(S_PING, 0.85f);
            for (int k = 0; k < 3; k++) g.ripples.push_back({a.bossTgt.x, a.bossTgt.y, -0.15f * k, 0.8f, 1.5f, true});
        }
        const V2 d = a.bossTgt - a.pos;
        const float L = d.len();
        const float swim = BOSS_AMBUSH_SPEED * (a.bossEnr ? 1.3f : 1.f);
        const float spd = locked ? L / std::max(a.bossT, 0.04f) : swim;  // in the last moments it surges to the spot so that it is there when it comes up
        if (L > 3.f) {
            const V2 dir = d.norm();
            a.bossDir = dir;
            a.face = dir.x >= 0 ? 1 : -1;
            g.stepAnimal(a, dir, std::min(spd, L / std::max(dt, 0.001f)), dt);
        }
        // the wake behind the plates and a trail of bubbles along its path
        a.bossAux -= dt;
        if (a.bossAux <= 0.f) {
            a.bossAux = locked ? 0.05f : 0.09f;
            if (((int)(el * (locked ? 20.f : 11.f))) % (locked ? 2 : 3) == 0) {  // you hear him coming: a bubble every few beats, louder the nearer he is
                const float prox = std::max(0.f, std::min(1.f, 1.f - dist(a.pos, g.p.pos) / 260.f));
                g.audio.playPitch(S_BUBBLE, 0.08f + 0.4f * prox * prox + (locked ? 0.1f : 0.f), 0.75f + 0.8f * g.frng.f());
            }
            const V2 back = a.bossDir * -1.f;
            g.ripples.push_back({a.pos.x + back.x * 16.f, a.pos.y + back.y * 8.f, 0.f, 0.75f, 0.9f + (locked ? 0.5f : 0.f), true});
            for (int k = 0; k < 2; k++) bubble(g, a.pos.x + back.x * g.frng.range(0.f, 34.f) + g.frng.range(-5.f, 5.f), a.pos.y + back.y * g.frng.range(0.f, 17.f) + g.frng.range(-3.f, 3.f));
        }
        if (locked) {                                           // the water boils on the spot
            for (int k = 0; k < 2; k++) {
                const float ang = g.frng.range(0.f, 6.2832f), r = g.frng.range(0.f, M.size * 0.85f);
                bubble(g, a.bossTgt.x + cosf(ang) * r, a.bossTgt.y + sinf(ang) * r * 0.8f, 0.8f);
            }
        }
    } else if (a.bossAct == BP_EXEC) {
        a.sub = std::max(0.f, 1.f - el / 0.16f);                // up out of the water in a moment
        if (el < 0.3f) sprayUp(g, a.pos, 3, M.size * 0.7f, 70.f, 170.f, W_LITE, W_MID, W_DARK, 2);  // the fountain keeps throwing water while he is in the air
        a.bossAux -= dt;
        if (a.bossAux <= 0.f && el < 0.4f) {                    // water streaming off the body
            a.bossAux = 0.03f;
            g.parts.push_back({a.pos.x + g.frng.range(-48.f, 48.f), a.pos.y + g.frng.range(-5.f, 2.f), g.frng.range(14.f, 50.f), g.frng.range(-8.f, 8.f), 0.f, g.frng.range(0.f, 40.f), 0.6f, 0.6f, g.frng.f() < 0.5f ? W_MID : W_DARK, 1, true});
        }
    } else if (a.bossAct == BP_RECOVER) {
        a.sub = 0.f;
        if (a.bossStep == 0) { a.bossStep = 1; g.audio.playPitch(S_HISS, 0.55f, 0.7f); }  // a long breath out
        a.bossAux -= dt;
        if (a.bossAux <= 0.f && el < 0.9f) {                    // still streaming, and the breath
            a.bossAux = 0.05f;
            g.parts.push_back({a.pos.x + g.frng.range(-48.f, 48.f), a.pos.y + g.frng.range(-5.f, 2.f), g.frng.range(8.f, 44.f), g.frng.range(-6.f, 6.f), 0.f, 0.f, 0.55f, 0.55f, g.frng.f() < 0.5f ? W_MID : W_DARK, 1, true});
        }
    }
}

// ---------------------------------------------------------------- OLD SNAPJAW's voice (the gator bosses speak with it; the other bosses are unchanged)
// An alligator does not roar like a cat. It hisses a warning, slaps its jaws shut on a bite, bellows (a very low pulsing note that shakes the water on its back
// into dancing drops), and when enraged or calling for help makes a rougher, higher roar. The bellow is mostly upper harmonics so a phone's speaker plays it.
enum BossCue { VC_WARN, VC_BITE, VC_SLAM, VC_BELLOW, VC_ENRAGE, VC_CALL };
void bossSay(Game& g, const Animal& a, int cue) {
    if (a.kind != A_GATOR) return;
    switch (cue) {
        case VC_WARN: g.audio.playPitch(S_HISS, 0.5f, 0.62f); break;
        case VC_BITE: g.audio.play(S_HSLAP, 0.95f); g.audio.playPitch(S_GGRUNT, 0.45f, 0.9f); break;
        case VC_SLAM: g.audio.play(S_HSLAP, 0.8f); g.audio.playPitch(S_FELL, 0.6f, 0.7f); break;
        case VC_BELLOW: g.audio.play(S_GBELLOW, 0.95f); break;
        case VC_ENRAGE: g.audio.play(S_GROAR, 1.f); break;
        case VC_CALL: g.audio.playPitch(S_GROAR, 0.7f, 1.3f); break;
    }
}
}  // namespace

// What the boss's body does while an attack plays: which clip, and how far through it (the clip is scrubbed by the attack's phase, not run by the clock,
// so the wind-up is held for the whole warning and the bite lands exactly when the attack executes). Returns an animation state, or -1 to leave it to
// the ordinary animation. `u` below is a position in the clip's frames: 0 is its first frame (the rear-back), the middle frames are the lunge, the last the recovery.
int Game::bossPose(const Animal& a, const AnimalClips* ac, float& frac) const {
    if (a.dead || a.bossAct == BP_IDLE || a.boss <= 0) return -1;
    const BossMoveDef& M = BMOVE[a.bossMove];
    const float tot = phaseTime(M, a.bossAct, a.bossEnr);
    const float f = tot > 0.f ? std::max(0.f, std::min(1.f, 1.f - a.bossT / tot)) : 1.f;
    const int mv = a.bossMove;
    auto lastOf = [&](int st) { return (float)(ac->clip[st].n - 1); };
    // show frame position u of clip st: the clip is scrubbed to it
    auto scrub = [&](int st, float u) -> int {
        const Clip& c = ac->clip[st];
        if (c.n <= 0) return -1;
        u = std::max(0.f, std::min(lastOf(st) + 0.98f, u));
        const int fi = std::min(c.n - 1, (int)u);
        float acc = 0.f;
        for (int i = 0; i < fi; i++) acc += c.dur[i];
        acc += (u - fi) * c.dur[fi];
        frac = c.total() > 0.f ? acc / c.total() : 0.f;
        return st;
    };
    if (mv == BM_AMBUSH) {  // the bellow as he starts to sink; under the water he swims (the ordinary animation); out of it, jaws wide, and the snap and gasp after
        if (a.bossAct == BP_WARN) return -1;
        if (a.bossAct == BP_PREP) { const int st = ac->poses[AN_ALERT] > 0 ? AN_ALERT : AN_ATTACK; return scrub(st, lastOf(st) * std::min(1.f, f * 1.5f)); }
        if (a.bossAct == BP_EXEC) return scrub(AN_ATTACK, 1.f + (lastOf(AN_ATTACK) - 2.f) * f);
        return scrub(AN_ATTACK, (lastOf(AN_ATTACK) - 1.f) + 0.98f * f);
    }
    const bool voice = mv == BM_ROAR || mv == BM_ENRAGE || mv == BM_SUMMON || mv == BM_EXPLOSION || mv == BM_CATACLYSM || mv == BM_METEOR;
    const bool run = (mv == BM_CHARGE || mv == BM_JUMP) && a.bossAct == BP_EXEC;
    if (run) return -1;
    const int st = voice && ac->poses[AN_ALERT] > 0 ? AN_ALERT : AN_ATTACK;
    if (ac->clip[st].n <= 0) return -1;
    const float last = lastOf(st);
    float u = 0.f;
    if (voice) {  // the head comes up, the throat swells, the cry holds at the peak
        u = a.bossAct == BP_PREP ? 0.f : a.bossAct == BP_WARN ? last * 0.85f * f : a.bossAct == BP_EXEC ? last : last * (1.f - 0.15f * f);
    } else {      // rear back (held through the warning), lunge and bite on execute, snap shut and settle in recovery
        u = a.bossAct == BP_PREP ? 0.f : a.bossAct == BP_WARN ? 0.9f * f : a.bossAct == BP_EXEC ? 1.f + (last - 2.f) * f : (last - 1.f) + 0.98f * f;
    }
    return scrub(st, u);
}

// One hit on the hunter from the boss (a dodge-roll's invulnerability makes it miss).
void Game::bossStrike(Animal& a, float mul, bool combo) {
    const int hp0 = p.hp;
    hurtPlayer(ANIMAL[a.kind].dmg * mul * (a.bossEnr ? BOSS_ENRAGE_DMG : 1.f), a.pos, a.kind);
    if (combo && p.hp < hp0 && !p.dead) p.invuln = std::min(p.invuln, 0.25f);  // a flurry: the next blow can follow quickly
}

// pick the next attack from the boss's moveset that fits the distance to the hunter
void Game::bossChoose(Animal& a, float dp) {
    const BossDef* bd = bossForBiome(a.boss - 1);
    if (!bd) return;
    int ok[12], n = 0;
    for (int i = 0; i < 12 && bd->moves[i] != BM_COUNT; i++) {
        const int m = bd->moves[i];
        if (m == BM_SUMMON || m == BM_ENRAGE) continue;
        if (dp < BMOVE[m].minD || dp > BMOVE[m].maxD) continue;
        if (m == a.bossLast && n > 0) continue;  // not the same thing twice
        ok[n++] = m;
    }
    if (n == 0) return;
    // up close the melee attacks are likelier, far off the ranged ones
    const int m = ok[rng.next() % n];
    a.bossMove = m;
    bossEnter(a, BP_PREP);
}

// starts a phase of the current attack
void Game::bossEnter(Animal& a, int phase) {
    const BossMoveDef& M = BMOVE[a.bossMove];
    a.bossAct = phase;
    a.bossT = phaseTime(M, phase, a.bossEnr);
    a.busyT = a.bossT + 0.05f;
    a.bossHit = false;
    a.bossStep = 0;
    a.bossAux = 0;
    const V2 toP = (p.pos - a.pos).norm();
    if (phase == BP_PREP) {
        a.bossDir = toP;
        a.face = toP.x >= 0 ? 1 : -1;
        audio.play(S_ERROR, 0.4f);
        switch (a.bossMove) {  // what he says as he starts
            case BM_ENRAGE: bossSay(*this, a, VC_ENRAGE); break;
            case BM_SUMMON: bossSay(*this, a, VC_CALL); break;
            case BM_ROAR: case BM_EXPLOSION: case BM_CATACLYSM: case BM_METEOR: case BM_AMBUSH: bossSay(*this, a, VC_BELLOW); break;
            default: bossSay(*this, a, VC_WARN); break;
        }
        if (a.bossMove == BM_AMBUSH) shakeAmt = std::max(shakeAmt, 2.f);
    } else if (phase == BP_WARN) {
        // the aim is locked now: a sideways step or a roll gets out of the way
        a.bossDir = toP;
        a.bossTgt = p.pos;
        a.face = toP.x >= 0 ? 1 : -1;
        if (a.bossMove == BM_JUMP) {
            const float d = std::min(dist(a.pos, p.pos), M.maxD);
            a.bossTgt = a.pos + toP * d;
        } else if (a.bossMove == BM_METEOR) {
            bossPts.clear();
            const int n = BOSS_METEORS + (a.bossEnr ? 1 : 0);
            for (int i = 0; i < n; i++) {
                const float ang = frng.range(0.f, 6.283f), r = i == 0 ? 0.f : frng.range(20.f, 85.f);
                bossPts.push_back(p.pos + V2(cosf(ang), sinf(ang)) * r);
            }
        } else if (a.bossMove == BM_CATACLYSM) {
            const float ang = frng.range(0.f, 6.283f), r = frng.range(60.f, M.size - 40.f);
            bossSafe = a.pos + V2(cosf(ang), sinf(ang)) * r;
            msg("STAND IN THE SAFE ZONE!", C_GOLD);
        }
        audio.play(S_ERROR, 0.5f);
    } else if (phase == BP_EXEC) {
        switch (a.bossMove) {  // the jaws slap shut, or the tail comes down
            case BM_BASIC: case BM_HEAVY: case BM_SWEEP: case BM_GRAB: case BM_MULTI: bossSay(*this, a, VC_BITE); break;
            case BM_SLAM: case BM_SPIN: bossSay(*this, a, VC_SLAM); break;
            default: break;
        }
        switch (a.bossMove) {
            case BM_BASIC: case BM_HEAVY: case BM_SWEEP:
                if (inCone(a.pos, a.bossDir, p.pos, M.size, M.size2)) {
                    bossStrike(a, M.dmg);
                    if (a.bossMove == BM_HEAVY) { pRootT = std::max(pRootT, 0.4f); }
                }
                if (a.bossMove != BM_BASIC) shakeAmt = std::max(shakeAmt, 4.f);
                audio.play(S_HIT, 0.7f);
                break;
            case BM_SLAM:
                if (dist(a.pos, p.pos) < M.size) { bossStrike(a, M.dmg); pSlowT = std::max(pSlowT, 1.5f); }
                shakeAmt = std::max(shakeAmt, 5.f);
                audio.play(S_HIT, 0.8f);
                puff(a.pos, 10, HEX(0xcdb98f));
                break;
            case BM_GRAB:
                if (dist(a.pos, p.pos) < M.size) {  // caught: held in the boss's grip
                    bossStrike(a, M.dmg);
                    pRootT = std::max(pRootT, 1.2f);
                    p.pos = a.pos + toP * 18.f;
                    p.kb = V2();
                    msg("GRABBED!", C_RED);
                }
                audio.play(S_HIT, 0.7f);
                break;
            case BM_PROJECTILE: {
                const int n = a.bossEnr ? 3 : 1;
                for (int i = 0; i < n; i++) {
                    const float off = n == 1 ? 0.f : (i - 1) * 0.3f;
                    const float c = cosf(off), s = sinf(off);
                    const V2 d(a.bossDir.x * c - a.bossDir.y * s, a.bossDir.x * s + a.bossDir.y * c);
                    bshots.push_back({a.pos + d * 12.f, d, M.size / BOSS_SHOT_SPEED + 0.2f, ANIMAL[a.kind].dmg * M.dmg * (a.bossEnr ? BOSS_ENRAGE_DMG : 1.f)});
                }
                audio.play(S_HIT, 0.5f);
                break;
            }
            case BM_EXPLOSION:
                if (dist(a.pos, p.pos) < M.size) { bossStrike(a, M.dmg); pSlowT = std::max(pSlowT, 1.f); }
                shakeAmt = std::max(shakeAmt, 6.f);
                audio.play(S_HIT, 0.9f);
                puff(a.pos, 16, HEX(0xe08a3c));
                break;
            case BM_SUMMON: {
                const BossDef* bd = bossForBiome(a.boss - 1);
                const int n = a.bossEnr ? 3 : 2;
                for (int i = 0; i < n && bd; i++) {
                    const float ang = frng.range(0.f, 6.283f);
                    Animal* m = spawnAnimal(bd->packKind, a.pos + V2(cosf(ang), sinf(ang)) * 36.f, 0, 0);
                    if (m) { m->st = AS_CHASE; m->stT = 10.f; }
                }
                a.bossCalls++;
                msg(std::string(bd ? bd->name : "THE BOSS") + " CALLS ITS PACK!", C_RED);
                audio.play(S_FELL, 0.5f);
                break;
            }
            case BM_ROAR:
                if (dist(a.pos, p.pos) < M.size) {
                    bossStrike(a, M.dmg);
                    pWeakT = std::max(pWeakT, 6.f);
                    pRootT = std::max(pRootT, 0.7f);
                    ftext(p.pos + V2(0, -34), "WEAKENED", C_RED, 1.4f);
                }
                shakeAmt = std::max(shakeAmt, 5.f);
                audio.play(S_FELL, 0.7f);
                break;
            case BM_ENRAGE:
                a.bossEnr = true;
                shakeAmt = std::max(shakeAmt, 6.f);
                audio.play(S_FELL, 0.8f);
                msg("ENRAGED!  IT STRIKES FASTER AND HARDER", C_RED);
                puff(a.pos, 12, HEX(0xd8443f));
                break;
            case BM_BREATH: case BM_SPIN:
                a.bossAux = 0;  // ticks run in bossRun
                break;
            case BM_MULTI: break;
            case BM_METEOR: break;
            case BM_AMBUSH: {  // up through the murk at the spot it locked on: it swam there unseen, or is put there if the way was blocked
                if (dist(a.pos, a.bossTgt) > 4.f && !world.solidTile((int)(a.bossTgt.x / TS), (int)(a.bossTgt.y / TS))) a.pos = a.bossTgt;
                a.bossDir = (p.pos - a.pos).norm();
                if (a.bossDir.len() < 0.01f) a.bossDir = V2(1.f, 0.f);
                a.face = a.bossDir.x >= 0 ? 1 : -1;
                if (dist(a.pos, p.pos) < M.size) { bossStrike(a, M.dmg); pSlowT = std::max(pSlowT, 1.f); }
                shakeAmt = std::max(shakeAmt, 8.f);
                audio.play(S_SPLASH, 1.f);
                bossSay(*this, a, VC_BITE);
                ambushBurst(*this, a, M.size);
                break;
            }
            case BM_CATACLYSM:
                if (dist(a.pos, p.pos) < M.size && dist(bossSafe, p.pos) > M.size2) bossStrike(a, M.dmg);
                shakeAmt = std::max(shakeAmt, 7.f);
                audio.play(S_HIT, 1.f);
                puff(a.pos, 20, HEX(0xe08a3c));
                break;
            default: break;
        }
    }
}

// the attack that is playing: the countdown of its phase and what each moment does
void Game::bossRun(Animal& a, float dt) {
    const BossMoveDef& M = BMOVE[a.bossMove];
    const AnimalDef& D = ANIMAL[a.kind];
    a.bossT -= dt;
    a.busyT = std::max(a.busyT, 0.05f);
    const float el = phaseTime(M, a.bossAct, a.bossEnr) - a.bossT;  // seconds into the phase
    if (a.bossMove == BM_AMBUSH) ambushRun(*this, a, M, el, dt);
    if (a.kind == A_GATOR && (a.bossAct == BP_PREP || (a.bossAct == BP_WARN && a.bossMove != BM_AMBUSH)) && el < 1.1f) {  // the bellow shakes the water on his back into dancing drops
        const int mv = a.bossMove;
        if ((mv == BM_ENRAGE || mv == BM_SUMMON || mv == BM_EXPLOSION || mv == BM_AMBUSH || mv == BM_ROAR) && frng.f() < dt * 26.f)
            parts.push_back({a.pos.x + frng.range(-42.f, 42.f), a.pos.y + frng.range(-6.f, 2.f), frng.range(14.f, 34.f), 0.f, 0.f, frng.range(25.f, 60.f), 0.55f, 0.55f, 0xffeef3d8, 1, true});
    }
    if (a.bossAct == BP_EXEC) {
        switch (a.bossMove) {
            case BM_CHARGE: {  // the rush along the red line
                a.face = a.bossDir.x >= 0 ? 1 : -1;
                stepAnimal(a, a.bossDir, M.size / M.exec, dt);
                if (!a.bossHit && dist(a.pos, p.pos) < D.hitR * a.scale + 12.f) {
                    a.bossHit = true;
                    bossStrike(a, M.dmg);
                    pSlowT = std::max(pSlowT, 1.f);
                }
                break;
            }
            case BM_JUMP: {  // the leap to where the hunter stood
                const V2 to = a.bossTgt;
                const float rem = std::max(a.bossT, 0.03f);
                const V2 d = (to - a.pos);
                if (d.len() > 2.f) stepAnimal(a, d.norm(), d.len() / rem, dt);
                break;
            }
            case BM_MULTI: {  // three blows in a row, each aimed anew
                const float step = M.exec / 3.f;
                if (el >= step * a.bossStep && a.bossStep < 3) {
                    a.bossStep++;
                    a.bossDir = (p.pos - a.pos).norm();
                    a.face = a.bossDir.x >= 0 ? 1 : -1;
                    if (inCone(a.pos, a.bossDir, p.pos, M.size, M.size2)) bossStrike(a, M.dmg, true);
                    audio.play(S_HIT, 0.6f);
                    puff(a.pos + a.bossDir * 24.f, 3, HEX(0xdddddd));
                }
                break;
            }
            case BM_SPIN: {  // turning on the spot, hitting whoever is near
                a.bossAux -= dt;
                const V2 d = (p.pos - a.pos).norm();
                stepAnimal(a, d, D.run * 0.5f, dt);
                a.face = ((int)(el * 12.f) & 1) ? 1 : -1;
                if (a.bossAux <= 0) {
                    a.bossAux = 0.4f;
                    if (dist(a.pos, p.pos) < M.size) bossStrike(a, M.dmg, true);
                    audio.play(S_HIT, 0.4f);
                }
                break;
            }
            case BM_BREATH: {  // a stream down the cone; the ticks keep hurting while the hunter stays in it
                a.bossAux -= dt;
                if (a.bossAux <= 0) {
                    a.bossAux = 0.3f;
                    if (inCone(a.pos, a.bossDir, p.pos, M.size, M.size2)) {
                        bossStrike(a, M.dmg, true);
                        if (a.kind == A_POLARBEAR) pSlowT = std::max(pSlowT, 1.5f);
                    }
                    puff(a.pos + a.bossDir * (30.f + frng.range(0.f, M.size - 30.f)), 2, HEX(0xdff3ff));
                }
                break;
            }
            case BM_METEOR: {  // the circles land one after the other
                const int n = (int)bossPts.size();
                while (a.bossStep < n && el >= M.exec * a.bossStep / n) {
                    const V2 pt = bossPts[a.bossStep];
                    if (dist(pt, p.pos) < M.size) bossStrike(a, M.dmg);
                    puff(pt, 8, HEX(0xe08a3c));
                    shakeAmt = std::max(shakeAmt, 3.f);
                    audio.play(S_HIT, 0.5f);
                    a.bossStep++;
                }
                break;
            }
            default: break;
        }
    }
    if (a.bossT > 0) return;
    // the phase is over
    if (a.bossAct == BP_PREP) bossEnter(a, BP_WARN);
    else if (a.bossAct == BP_WARN) bossEnter(a, BP_EXEC);
    else if (a.bossAct == BP_EXEC) {
        if (a.bossMove == BM_JUMP) {  // the landing
            if (dist(a.pos, p.pos) < M.size) { bossStrike(a, M.dmg); pRootT = std::max(pRootT, 0.3f); }
            shakeAmt = std::max(shakeAmt, 6.f);
            audio.play(S_HIT, 0.9f);
            puff(a.pos, 12, HEX(0xcdb98f));
        }
        bossEnter(a, BP_RECOVER);
    } else {
        a.bossAct = BP_IDLE;
        a.sub = 0.f;
        a.bossLast = a.bossMove;
        a.bossCd = a.bossEnr ? BOSS_COOLDOWN * 0.6f : BOSS_COOLDOWN;
        a.busyT = 0.f;
        bossPts.clear();
    }
}

void Game::updateBossShots(float dt) {
    for (size_t i = 0; i < bshots.size();) {
        BossShot& s = bshots[i];
        s.pos += s.dir * (BOSS_SHOT_SPEED * dt);
        s.life -= dt;
        bool gone = s.life <= 0 || world.solidTile((int)(s.pos.x / TS), (int)(s.pos.y / TS));
        if (!gone && dist(s.pos, p.pos) < 9.f) {
            hurtPlayer(s.dmg, s.pos - s.dir * 10.f, A_GATOR);
            gone = true;
        }
        if (gone) { puff(s.pos, 3, HEX(0xc8e060)); bshots.erase(bshots.begin() + i); }
        else i++;
    }
}

// the hunter's wounds: poison outside a delve (inside one updateDelve counts it down and ticks it) and bleeding anywhere; a tick a second that never kills on its own
void Game::updateWounds(float dt) {
    static float poisonAcc = 0, bleedAcc = 0;
    if (p.dead) {
        pBleedT = 0;
        bleedAcc = poisonAcc = 0;
        return;
    }
    if (delve < 0 && pPoisonT > 0) {
        pPoisonT = std::max(0.f, pPoisonT - dt);
        poisonAcc += dt;
        if (poisonAcc >= 1.f) {
            poisonAcc = 0;
            if (p.hp > 3) {
                p.hp -= 2;
                ftext(p.pos + V2(0, -22), "-2", HEX(0x7ad04a), 0.7f);
            }
        }
    } else if (pPoisonT <= 0)
        poisonAcc = 0;
    if (pBleedT > 0) {
        pBleedT = std::max(0.f, pBleedT - dt);
        bleedAcc += dt;
        if (bleedAcc >= 1.f) {
            bleedAcc = 0;
            if (p.hp > 3) {
                p.hp -= 1;
                ftext(p.pos + V2(0, -22), "-1", C_RED, 0.7f);
                bloodBurst(p.pos + V2(0, -8), V2(0, 1), 2);
            }
        }
    } else
        bleedAcc = 0;
}

void Game::addFrostZone(V2 pos, float r, float life) {
    if (frostZones.size() >= 6) frostZones.erase(frostZones.begin());
    FrostZone z;
    z.pos = pos;
    z.r = r;
    z.life = life;
    frostZones.push_back(z);
}

void Game::updateFrostZones(float dt) {
    for (size_t i = 0; i < frostZones.size();) {
        FrostZone& z = frostZones[i];
        z.t += dt;
        if (z.t >= z.life) {
            frostZones.erase(frostZones.begin() + i);
            continue;
        }
        if (!p.dead && dist(p.pos, z.pos) < z.r) pSlowT = std::max(pSlowT, 0.5f);  // (it wears off half a second after the hunter steps out)
        if (rng.chance(dt * 6.f)) {
            const float a = rng.range(0.f, 6.28f), rr = rng.range(0.f, z.r);
            puff(z.pos + V2(cosf(a) * rr, sinf(a) * rr * 0.7f), 1, HEX(0xdff6ff));
        }
        i++;
    }
}

void Game::updateBosses(float dt) {
    updateFrostZones(dt);
    updateWounds(dt);  // (the hunter's wounds are counted down here too: this runs every frame, in a delve or out of it)
    for (int k = 0; k < B_COUNT; k++)
        if (bossCool[k] > 0) bossCool[k] = std::max(0.f, bossCool[k] - dt);
    pWeakT = std::max(0.f, pWeakT - dt);
    pRootT = std::max(0.f, pRootT - dt);
    if (delve < 0) pSlowT = std::max(0.f, pSlowT - dt);  // (inside a delve its own update counts it down)
    if (!inWilds() || p.dead) { bshots.clear(); bossPts.clear(); return; }
    updateBossShots(dt);
    const int b = world.mapId;
    const BossDef* bd = bossForBiome(b);
    if (!bd) return;
    const V2 lair = bossLairPos();
    const float dl = dist(p.pos, lair);
    if (dl < BOSS_SEEN_RANGE) bossSeen[b] = true;
    Animal* boss = liveBoss();
    if (!boss && bossCool[b] <= 0 && dl < BOSS_WAKE_RANGE) {  // the hunter has walked into the lair
        Animal* a = spawnAnimal(bd->kind, lair, bd->variant, TR_LEGENDARY);
        if (a) {
            a->boss = b + 1;
            if (bd->sizeMul != 1.f) { a->scale *= bd->sizeMul; a->bodyH = ANIMAL[a->kind].bodyH * a->scale; }
            a->maxhp = a->hp = std::max(1, (int)lroundf(a->maxhp * bd->hpMul));
            a->bossCd = 2.f;
            a->st = AS_CHASE;
            a->stT = 10.f;
            a->hpShow = 4.f;
            msg(std::string(bd->name) + " ROUSES FROM ITS LAIR!", C_RED);
            audio.play(S_FELL, 0.6f);
            shakeAmt = 4.f;
        }
        boss = liveBoss();
    }
    if (!boss) { bossPts.clear(); return; }
    Animal& a = *boss;
    const float dp = dist(a.pos, p.pos);
    a.hpShow = std::max(a.hpShow, dp < 360.f ? 1.f : 0.f);
    // a boss never breaks off a fight (unless it is terrified)
    if (a.st == AS_FLEE && !a.fleeAnimal && a.fearT <= 0 && dp < 400.f) { a.st = AS_CHASE; a.stT = 10.f; }
    a.calmT = 0;
    if (a.kind == A_GATOR && a.bossAct == BP_IDLE && dist(a.pos, p.pos) < 260.f && a.vel.len() > 25.f) {  // the tread of something that heavy: a deep step, and the ground feels it
        const float ph = timeAcc * 2.3f;
        if ((int)ph != (int)(ph - dt * 2.3f)) { audio.playPitch(S_STEP_MUD, 0.5f, 0.5f); shakeAmt = std::max(shakeAmt, 0.7f); }
    }
    if (world.arenaR > 0.f && a.bossAct == BP_IDLE) {  // the arena: the boss does not follow the hunter out of it. It goes home to its lair and recovers until the hunter comes back.
        const V2 ac(world.arenaX, world.arenaY);
        if (dist(p.pos, ac) > world.arenaR + BOSS_LEASH_MARGIN) {
            a.busyT = 0.08f;
            a.stunT = 0.f;
            a.bossCd = std::max(a.bossCd, 1.5f);
            a.hpShow = 0.f;
            const V2 d = lair - a.pos;
            if (d.len() > 8.f) { stepAnimal(a, d.norm(), ANIMAL[a.kind].run * 0.55f, dt); a.face = d.x >= 0 ? 1 : -1; }
            a.bossHeal += dt * a.maxhp * BOSS_LEASH_HEAL;
            if (a.bossHeal >= 1.f) { const int h = (int)a.bossHeal; a.hp = std::min(a.maxhp, a.hp + h); a.bossHeal -= h; }
            return;
        }
    }
    if (a.bossAct != BP_IDLE) {  // an attack is playing
        if (a.stunT > 0 && a.bossAct != BP_EXEC) a.stunT = 0;  // a boss shrugs off being stunned in the middle of an attack
        bossRun(a, dt);
        return;
    }
    a.bossCd -= dt;
    if (a.stunT > 0 || a.busyT > 0 || a.bossCd > 0) return;
    // half its health gone: it enrages (once); at two thirds and one third it calls its pack. Both are warned about like any attack.
    if (!a.bossEnr && a.hp * 2 < a.maxhp) { a.bossMove = BM_ENRAGE; bossEnter(a, BP_PREP); return; }
    if ((a.bossCalls == 0 && a.hp * 3 < a.maxhp * 2) || (a.bossCalls == 1 && a.hp * 3 < a.maxhp)) { a.bossMove = BM_SUMMON; bossEnter(a, BP_PREP); return; }
    if (dp < BOSS_ACT_RANGE) bossChoose(a, dp);
}

// ---- the warnings on the ground. Shapes are drawn as flat ground marks (circles squashed to 0.8 like everything on the ground).
namespace {
// fills every pixel inside(dx, dy) (world offsets from the centre) with `fill`, and the edge of each row with `rim`
template <class F>
void groundShape(Game& g, int cx, int cy, int rx, int ry, F inside, u32 fill, u32 rim) {
    const int y0 = std::max(cy - ry, 0), y1 = std::min(cy + ry, LH - 1);
    for (int y = y0; y <= y1; y++) {
        int runStart = -1;
        const int xa = std::max(cx - rx, 0), xb = std::min(cx + rx, LW - 1);
        for (int x = xa; x <= xb + 1; x++) {
            const bool in = x <= xb && inside((float)(x - cx), (float)(y - cy) / 0.8f);
            if (in && runStart < 0) runStart = x;
            if (!in && runStart >= 0) {
                g.fillRect(runStart, y, x - runStart, 1, fill);
                const bool cap = y == y0 || y == y1;
                if (cap) g.fillRect(runStart, y, x - runStart, 1, rim);
                else { g.fillRect(runStart, y, 2, 1, rim); g.fillRect(x - 2, y, 2, 1, rim); }
                runStart = -1;
            }
        }
    }
}
}  // namespace

void Game::drawBossTelegraph() {
    for (auto& s : bshots) {  // shots in flight
        const int sx = (int)s.pos.x - camX, sy = (int)s.pos.y - camY;
        fillRect(sx - 3, sy - 3, 7, 7, RGBA(120, 170, 40, 200));
        fillRect(sx - 2, sy - 2, 5, 5, RGBA(214, 240, 90, 255));
    }
    for (auto& a : animals) {
        if (!a.boss || a.dead || a.gone || a.bossAct == BP_IDLE) continue;
        const BossMoveDef& M = BMOVE[a.bossMove];
        const int ax = (int)a.pos.x - camX, ay = (int)a.pos.y - camY;
        const float pulse = 0.75f + 0.25f * sinf(timeAcc * 22.f);
        if (a.bossAct == BP_PREP) {  // 1: the boss readies itself
            textC(ax, ay - 46, "!", C_RED, 2, true);
            continue;
        }
        if (a.bossAct == BP_RECOVER) continue;  // 5: nothing to avoid; the boss is open
        const bool exec = a.bossAct == BP_EXEC;
        const float prog = exec ? 1.f : 1.f - a.bossT / std::max(0.05f, phaseTime(M, BP_WARN, a.bossEnr));  // how close the warning is to going off
        const int fa = exec ? 150 : (int)((35 + 70 * prog) * pulse), ra = exec ? 255 : (int)(190 * pulse);
        const u32 fill = RGBA(226, 52, 38, fa), rim = RGBA(255, 96, 70, ra);
        const V2 dir = a.bossDir;
        auto circle = [&](int cxp, int cyp, float R, u32 f, u32 r) {
            groundShape(*this, cxp, cyp, (int)R + 1, (int)(R * 0.8f) + 1, [R](float dx, float dy) { return dx * dx + dy * dy <= R * R; }, f, r);
        };
        switch (M.shape) {
            case BS_CIRCLE:  // slam, grab, spin: the area around the boss
                circle(ax, ay, M.size, fill, rim);
                break;
            case BS_CONE: {  // a frontal attack or the breath
                const float reach = M.size, half = M.size2;
                const float cs = cosf(half);
                groundShape(*this, ax, ay, (int)reach + 1, (int)(reach * 0.8f) + 1, [&](float dx, float dy) {
                    const float L = sqrtf(dx * dx + dy * dy);
                    return L <= reach && (L < 4.f || (dx * dir.x + dy * dir.y) / L >= cs);
                }, fill, rim);
                break;
            }
            case BS_LINE: {  // a charge or a shot's path
                const int n = (a.bossMove == BM_PROJECTILE && a.bossEnr) ? 3 : 1;
                for (int k = 0; k < n; k++) {
                    const float off = n == 1 ? 0.f : (k - 1) * 0.3f;
                    const V2 d(dir.x * cosf(off) - dir.y * sinf(off), dir.x * sinf(off) + dir.y * cosf(off));
                    const float len = M.size, w = M.size2;
                    const int R = (int)(len + w) + 1;
                    groundShape(*this, ax, ay, R, (int)(R * 0.8f) + 1, [&](float dx, float dy) {
                        const float t = dx * d.x + dy * d.y;
                        if (t < 0 || t > len) return false;
                        return fabsf(dx * d.y - dy * d.x) <= w;
                    }, fill, rim);
                }
                break;
            }
            case BS_CIRCLES:  // meteors: a circle for each one still to land
                for (size_t i = (size_t)a.bossStep; i < bossPts.size(); i++)
                    circle((int)bossPts[i].x - camX, (int)bossPts[i].y - camY, M.size, fill, rim);
                break;
            case BS_EXPAND: {  // an expanding circle: it will be dangerous out to the rim
                circle(ax, ay, M.size, RGBA(226, 52, 38, 22), rim);
                const float r = exec ? M.size : std::max(4.f, M.size * prog);
                circle(ax, ay, r, fill, RGBA(255, 150, 110, ra));
                break;
            }
            case BS_CROSSHAIR: {  // the spot it will land on
                const int tx = (int)a.bossTgt.x - camX, ty = (int)a.bossTgt.y - camY;
                circle(tx, ty, M.size, fill, rim);
                const u32 c = RGBA(255, 70, 50, 230);
                fillRect(tx - 9, ty, 18, 1, c);
                fillRect(tx, ty - 7, 1, 14, c);
                fillRect(tx - 12, ty, 4, 1, c);
                fillRect(tx + 9, ty, 4, 1, c);
                break;
            }
            case BS_TRACK: {  // the ambush: a faint ring that follows the hunter; then solid red on a fixed spot, with rings closing in on it
                const int tx = (int)a.bossTgt.x - camX, ty = (int)a.bossTgt.y - camY;
                const bool locked = exec || a.bossT <= BOSS_AMBUSH_LOCK;
                if (!locked) {
                    const float pr = 0.5f + 0.5f * sinf(timeAcc * 9.f);
                    circle(tx, ty, M.size, RGBA(226, 52, 38, (int)(14 + 10 * pr)), RGBA(255, 150, 120, (int)(70 + 50 * pr)));
                } else {
                    const float lk = exec ? 1.f : 1.f - a.bossT / BOSS_AMBUSH_LOCK;
                    circle(tx, ty, M.size, fill, rim);
                    for (int k = 0; k < 2; k++) {  // rings that shrink onto the spot
                        const float ph = fmodf(lk * 1.6f + k * 0.5f, 1.f);
                        const float R = M.size * (1.9f - 0.9f * ph);
                        const u32 rc = RGBA(255, 120, 90, (int)(210.f * (1.f - ph)));
                        groundShape(*this, tx, ty, (int)R + 2, (int)(R * 0.8f) + 2, [R](float dx, float dy) { const float d2 = dx * dx + dy * dy; return d2 <= R * R && d2 >= (R - 2.2f) * (R - 2.2f); }, rc, rc);
                    }
                }
                break;
            }
            case BS_SAFE: {  // red everywhere except the green zone
                circle(ax, ay, M.size, fill, rim);
                const int sx = (int)bossSafe.x - camX, sy = (int)bossSafe.y - camY;
                circle(sx, sy, M.size2, RGBA(70, 220, 110, 120), RGBA(150, 255, 170, 255));
                textC(sx, sy - 8, "SAFE", HEX(0xcffff0), 1, true);
                break;
            }
            default: break;
        }
        if (!exec) {  // (the ambush names the spot, not the boss that is hidden under the water)
            const V2 tp = M.shape == BS_TRACK ? a.bossTgt : a.pos;
            textC((int)tp.x - camX, (int)tp.y - camY - 40, M.name, C_RED, 1, true);
        }
    }
}

// the boss's name and health across the top while it fights
void Game::drawWildBossBar() {
    Animal* b = liveBoss();
    if (!b || dist(b->pos, p.pos) > 360.f) return;
    const BossDef* bd = bossForBiome(b->biome);
    const char* nm = bd ? bd->name : "BOSS";
    const float f = (float)b->hp / b->maxhp;
    drawBossFrame(nm, f, HEX(0xd8443f), 1, f < BOSS_ENRAGE_HP, "");
}
