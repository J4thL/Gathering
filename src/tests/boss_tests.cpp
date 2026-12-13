// boss_tests.cpp - `wildwood --boss`: every boss attack played through the real game code, headless.
// Each attack must follow prepare -> warning -> execute -> recover, never hurt before the execute step, hurt a hunter who stays in the danger area
// and miss one who steps out of it. With BOSS_SHOTS=<dir> set, a screenshot of every warning shape is saved there.
#include <cstdio>
#include <cstdlib>
#include <string>
#include "core/game.hpp"

namespace {
struct Run { bool warned = false, early = false, exec = false, finished = false, moved = false; int lost = 0, warnTicks = 0; };

Animal* wake(Game& g, int biome) {
    g.loadMapWorld(biome);
    g.bossLairMap = -1;
    g.animals.clear();
    g.bossPts.clear();
    g.bshots.clear();
    g.bossCool[biome] = 0;
    g.p.pos = g.bossLairPos() + V2(BOSS_WAKE_RANGE - 40.f, 0);
    g.updateBosses(0.05f);
    Animal* b = g.liveBoss();
    if (b) { b->bossCd = 99.f; b->bossAct = BP_IDLE; b->busyT = 0; b->stunT = 0; }
    g.p.dead = false;
    g.p.hp = g.p.maxhp = 100000;
    g.pWeakT = g.pRootT = g.pSlowT = 0;
    return b;
}

float standOff(int m) {
    switch (m) {
        case BM_CHARGE: case BM_JUMP: return 100.f;
        case BM_PROJECTILE: return 120.f;
        case BM_BREATH: return 80.f;
        case BM_EXPLOSION: return 50.f;
        case BM_ROAR: return 60.f;
        case BM_AMBUSH: return 120.f;
        case BM_GRAB: return 20.f;
        case BM_HEAVY: return 35.f;
        case BM_SWEEP: return 40.f;
        default: return 30.f;
    }
}

// mode 0: the hunter stays where he is; 1: steps out of the way when the warning appears; 2: (cataclysm) stands in the safe zone; 3: stands in the red
Run play(Game& g, Animal* b, int move, int mode, const std::string& shotPath = "") {
    Run r;
    g.p.dead = false;
    g.p.hp = g.p.maxhp = 100000;
    b->bossAct = BP_IDLE;
    b->bossEnr = false;
    b->pos = g.bossLairPos();
    g.p.pos = b->pos + V2(standOff(move), 0);
    g.p.kb = V2();
    b->bossMove = move;
    g.bossEnter(*b, BP_PREP);
    bool shot = false;
    for (int i = 0; i < 900 && b->bossAct != BP_IDLE; i++) {
        const int hp0 = g.p.hp;
        g.p.invuln = 0.f;
        g.updateBosses(0.016f);
        if (b->bossAct == BP_WARN) {
            if (!r.warned) {
                r.warned = true;
                if (mode == 1 && move != BM_AMBUSH) g.p.pos = b->pos + V2(0, 200.f);
                if (mode == 2) g.p.pos = g.bossSafe;
                if (mode == 3) g.p.pos = b->pos;
            }
            r.warnTicks++;
            if (mode == 1 && move == BM_AMBUSH && !r.moved && b->bossT < BOSS_AMBUSH_LOCK - 0.1f) {  // the ambush follows the hunter: he must leave once it has locked on
                r.moved = true;
                g.p.pos = b->bossTgt + V2(0, 200.f);
            }
            if (!shotPath.empty() && !shot && b->bossT < 0.3f * BMOVE[move].warn) {
                shot = true;
                g.camX = (int)b->pos.x - LW / 2;
                g.camY = (int)b->pos.y - LH / 2;
                g.p.invuln = 5.f;
                g.render();
                g.render();
                g.saveCanvas(shotPath.c_str());
            }
        }
        if (b->bossAct == BP_EXEC) r.exec = true;
        if (g.p.hp < hp0) {
            r.lost += hp0 - g.p.hp;
            if (b->bossAct == BP_PREP || b->bossAct == BP_WARN) r.early = true;
        }
    }
    r.finished = b->bossAct == BP_IDLE;
    return r;
}

// BOSS_PORTRAIT=<dir>: a sheet of single pictures of the swamp boss (poses, views, enraged) for looking at the art, not a test.
int bossPortraits(Game& g, const std::string& dir) {
    Animal* b = wake(g, B_SWAMP);
    if (!b) return 1;
    g.p.pos = b->pos + V2(0, 400.f);
    g.p.invuln = 99.f;
    struct Shot { const char* name; int st, pose, face; bool enr; };
    const Shot shots[] = {
        {"idle_E", AN_IDLE, 2, F_E, false},      {"walk_E", AN_WALK, 1, F_E, false},     {"windup_E", AN_ATTACK, 0, F_E, false},
        {"gape_E", AN_ATTACK, 2, F_E, false},    {"hurt_E", AN_HURT, 1, F_E, false},     {"roar_E", AN_ALERT, 2, F_E, false},
        {"death_E", AN_DEATH, 5, F_E, false},    {"idle_S", AN_IDLE, 2, F_S, false},     {"idle_N", AN_IDLE, 2, F_N, false},
        {"enraged_E", AN_IDLE, 2, F_E, true},    {"attack_S", AN_ATTACK, 2, F_S, false}, {"idle_W", AN_IDLE, 2, F_W, false},
    };
    const AnimalClips* C = animClipsFor(b->kind);
    for (const Shot& sh : shots) {
        float t0 = 0.f;
        for (int i = 0; i < sh.pose && i < C->clip[sh.st].n; i++) t0 += C->clip[sh.st].dur[i];
        b->anim.play(sh.st, &C->clip[sh.st], true);
        b->anim.t = t0 + 0.001f;
        b->face8 = sh.face;
        b->face = (sh.face == F_W) ? -1 : 1;
        b->bossEnr = sh.enr;
        b->flash = 0; b->hurtT = 0; b->atkT = 0;
        g.camX = (int)b->pos.x - LW / 2;
        g.camY = (int)b->pos.y - LH / 2 - 10;
        g.render();
        g.render();
        g.saveCanvas((dir + "/" + sh.name + ".bmp").c_str());
    }
    // a real attack in the game loop: the warning (the wind-up held) and the execute (the bite), seen as the hunter would see them
    const struct { const char* name; int move; } live[] = {{"live_heavy", BM_HEAVY}, {"live_breath_roar", BM_ROAR}};
    for (const auto& L : live) {
        b = g.liveBoss();
        if (!b) break;
        b->bossAct = BP_IDLE; b->bossEnr = false; b->hp = b->maxhp; b->flash = 0; b->hurtT = 0;
        b->pos = g.bossLairPos();
        g.p.hp = g.p.maxhp = 100000; g.p.invuln = 0;
        g.p.pos = b->pos + V2(standOff(L.move), 0);
        b->bossMove = L.move;
        g.bossEnter(*b, BP_PREP);
        bool gotWarn = false, gotExec = false;
        for (int i = 0; i < 600 && b->bossAct != BP_IDLE; i++) {
            g.p.pos = b->pos + V2(standOff(L.move), 0); g.p.invuln = 0;
            g.update(0.016f);
            b = g.liveBoss();
            if (!b) break;
            if (!gotWarn && b->bossAct == BP_WARN && b->bossT < BMOVE[L.move].warn * 0.45f) {
                gotWarn = true;
                g.camX = (int)b->pos.x - LW / 2; g.camY = (int)b->pos.y - LH / 2 - 10;
                g.render(); g.render();
                g.saveCanvas((dir + "/" + L.name + "_warn.bmp").c_str());
            }
            if (!gotExec && b->bossAct == BP_EXEC && b->bossT < BMOVE[L.move].exec * 0.5f) {
                gotExec = true;
                g.camX = (int)b->pos.x - LW / 2; g.camY = (int)b->pos.y - LH / 2 - 10;
                g.render(); g.render();
                g.saveCanvas((dir + "/" + L.name + "_exec.bmp").c_str());
            }
        }
    }
    // the arena: the whole yard, in vertical slices that are stitched afterwards (arena_0..2, each centred 135 px further down)
    if (g.world.arenaR > 0.f) {
        if (Animal* ab = g.liveBoss()) { ab->pos = g.bossLairPos(); ab->bossAct = BP_IDLE; ab->sub = 0.f; ab->face8 = F_E; ab->face = 1; }
        g.p.pos = V2(g.world.arenaX - g.world.arenaR * 0.55f, g.world.arenaY + g.world.arenaR * 0.5f);
        for (int k = 0; k < 3; k++) {
            g.camX = (int)g.world.arenaX - LW / 2;
            g.camY = (int)(g.world.arenaY + (k - 1) * 135.f) - LH / 2;
            g.render(); g.render();
            g.saveCanvas((dir + "/arena_" + std::to_string(k) + ".bmp").c_str());
        }
        FILE* fi = fopen((dir + "/arena.txt").c_str(), "w");
        if (fi) { fprintf(fi, "%d %d\\n", (int)g.world.arenaX, (int)g.world.arenaY); fclose(fi); }
    }
    // the ambush frame by frame: the bellow, the sinking, the periscope, the lock, the burst, the gasp
    b = g.liveBoss();
    if (b) {
        b->bossAct = BP_IDLE; b->bossEnr = false; b->hp = b->maxhp; b->flash = 0; b->hurtT = 0; b->sub = 0.f;
        b->pos = g.bossLairPos();
        g.p.hp = g.p.maxhp = 100000; g.p.pos = b->pos + V2(130.f, 10.f);
        b->bossMove = BM_AMBUSH;
        std::vector<std::array<float, 3>> alog;  // what the dive plays, tick by tick: written out so the sounds can be mixed against the pictures
        std::vector<float> atime;
        g.audio.log = &alog;
        g.bossEnter(*b, BP_PREP);
        const BossMoveDef& M = BMOVE[BM_AMBUSH];
        struct Cap { const char* name; int ph; float el; bool done; } caps[] = {
            {"amb_1_bellow", BP_PREP, 0.20f * M.prep, false}, {"amb_2_sinking", BP_PREP, 0.80f * M.prep, false},
            {"amb_3_periscope", BP_WARN, 0.55f, false}, {"amb_4_tracking", BP_WARN, 1.05f, false}, {"amb_5_locked", BP_WARN, M.warn - 0.30f, false},
            {"amb_6_burst", BP_EXEC, 0.07f, false}, {"amb_7_peak", BP_EXEC, 0.20f, false}, {"amb_8_gasp", BP_RECOVER, 0.30f, false}};
        bool stepped = false;
        for (int i = 0; i < 1200 && b->bossAct != BP_IDLE; i++) {
            g.p.invuln = 99.f;
            if (b->bossAct == BP_WARN && !stepped && b->bossT < BOSS_AMBUSH_LOCK) { stepped = true; g.p.pos = g.p.pos + V2(0, 70.f); }
            g.update(0.016f);
            while (atime.size() < alog.size()) atime.push_back(i * 0.016f);
            b = g.liveBoss();
            if (!b) break;
            const float tot = b->bossAct == BP_PREP ? M.prep : b->bossAct == BP_WARN ? M.warn : b->bossAct == BP_EXEC ? M.exec : M.rec;
            const float el = tot - b->bossT;
            if (i % 4 == 0) {  // every fourth tick: the whole dive as a film
                const V2 mid2 = (b->pos + g.p.pos) * 0.5f;
                g.camX = (int)mid2.x - LW / 2; g.camY = (int)mid2.y - LH / 2 - 10;
                g.render();
                char fn[64]; snprintf(fn, sizeof fn, "/seq_%03d.bmp", i / 4);
                g.saveCanvas((dir + fn).c_str());
            }
            for (auto& c : caps)
                if (!c.done && b->bossAct == c.ph && el >= c.el) {
                    c.done = true;
                    const V2 mid = c.ph == BP_EXEC || c.ph == BP_RECOVER ? b->pos : (b->pos + g.p.pos) * 0.5f;
                    g.camX = (int)mid.x - LW / 2; g.camY = (int)mid.y - LH / 2 - 10;
                    g.render(); g.render();
                    g.saveCanvas((dir + "/" + c.name + ".bmp").c_str());
                }
        }
        g.audio.log = nullptr;
        if (FILE* fa = fopen((dir + "/audio_log.txt").c_str(), "w")) {
            for (size_t k = 0; k < alog.size(); k++) fprintf(fa, "%.3f %d %.3f %.3f\n", atime[k], (int)alog[k][0], alog[k][1], alog[k][2]);
            fclose(fa);
        }
    }
    return 0;
}
}  // namespace

int bossTest(Game& g) {
    int bad = 0;
    auto check = [&](bool ok, const std::string& what) {
        printf("  [%s] %s\n", ok ? "ok" : "FAIL", what.c_str());
        if (!ok) bad++;
    };
    const char* shotDir = getenv("BOSS_SHOTS");
    g.newGame();
    g.state = ST_PLAY;
    if (const char* pd = getenv("BOSS_PORTRAIT")) return bossPortraits(g, pd);

    printf("--- stage 1: the movesets\n");
    bool used[BM_COUNT] = {};
    bool valid = true;
    for (int i = 0; i < BOSS_N; i++) {
        int n = 0;
        for (int k = 0; k < 12 && BOSSES[i].moves[k] != BM_COUNT; k++, n++) {
            const int m = BOSSES[i].moves[k];
            valid = valid && m >= 0 && m < BM_COUNT;
            if (m >= 0 && m < BM_COUNT) used[m] = true;
        }
        check(n >= 6 && n < 12, std::string(BOSSES[i].name) + " has its own set of attacks");
    }
    check(valid, "every move in a moveset exists");
    bool all = true;
    for (int m = 0; m < BM_COUNT; m++) if (m != BM_SUMMON && m != BM_ENRAGE && !used[m]) all = false;
    check(all, "every attack pattern is used by some boss (the summon and the enrage come by themselves)");
    bool sane = true;
    for (int m = 0; m < BM_COUNT; m++) sane = sane && BMOVE[m].prep > 0 && BMOVE[m].warn >= BOSS_MIN_WARN && BMOVE[m].exec > 0 && BMOVE[m].rec > 0 && BMOVE[m].shape != BS_NONE;
    check(sane, "every attack has a prepare, a warning (long enough to react to), an execute and a recovery");

    printf("--- stage 2: each attack, stood in and stepped out of\n");
    Animal* b = wake(g, B_DESERT);
    check(b != nullptr, "the desert boss wakes");
    if (!b) return bad + 1;
    for (int m = 0; m < BM_COUNT; m++) {
        if (m == BM_SUMMON || m == BM_ENRAGE) continue;
        std::string shot;
        if (shotDir) shot = std::string(shotDir) + "/boss_" + BMOVE[m].name + ".bmp";
        for (auto& c : shot) if (c == ' ' || c == '!') c = '_';
        const bool safeKind = m == BM_CATACLYSM;
        const Run stay = play(g, b, m, safeKind ? 3 : 0, shot);
        const std::string nm = BMOVE[m].name;
        check(stay.warned && stay.exec && stay.finished, nm + ": prepare, warning, execute and recovery all happen");
        check(!stay.early, nm + ": nothing hurts before the execute step");
        check(stay.lost > 0, nm + ": a hunter who stays in the danger area is hurt");
        const Run away = play(g, b, m, safeKind ? 2 : 1);
        check(away.lost == 0, nm + ": " + (safeKind ? "standing in the safe zone" : "stepping out of the way") + " avoids it");
    }

    printf("--- stage 3: the telegraph, the timing and the effects\n");
    check(BMOVE[BM_CHARGE].shape == BS_LINE && BMOVE[BM_BREATH].shape == BS_CONE && BMOVE[BM_SLAM].shape == BS_CIRCLE && BMOVE[BM_METEOR].shape == BS_CIRCLES &&
              BMOVE[BM_EXPLOSION].shape == BS_EXPAND && BMOVE[BM_JUMP].shape == BS_CROSSHAIR && BMOVE[BM_CATACLYSM].shape == BS_SAFE,
          "the shapes: slam circle, breath cone, charge line, meteor circles, explosion expanding circle, leap crosshair, cataclysm safe zone");
    {   // the ambush's timing is fair: a hunter who needs 0.3 s to react to the lock-on can still roll out of the ring in time, and one who keeps running is out well before the burst
        float roll = 0.f;
        for (float t = 0.f; t < DODGE_TIME; t += 0.001f) roll += DODGE_SPEED * (0.6f + 0.4f * ((DODGE_TIME - t) / DODGE_TIME)) * 0.001f;
        const BossMoveDef& A = BMOVE[BM_AMBUSH];
        check(roll > A.size + 4.f, "a dodge roll carries the hunter clear of the ambush's ring");
        check(0.3f + DODGE_TIME + 0.05f <= BOSS_AMBUSH_LOCK, "0.3 s to react plus a roll fits inside the lock-on window");
        const float runMud = 70.f * 1.55f * tileSpeed(T_MUD);  // sprinting over mud (the worst ground the swamp's yard is mostly made of)
        check(A.size / runMud + 0.1f <= BOSS_AMBUSH_LOCK, "a hunter who keeps running is out of the ring before it comes up");
    }
    {   // the ambush: it follows the hunter, then locks on; it cannot be hurt under the water; it comes up on the locked spot
        b->bossAct = BP_IDLE; b->bossEnr = false; b->pos = g.bossLairPos(); b->hp = b->maxhp; b->sub = 0.f;
        g.p.pos = b->pos + V2(120.f, 0); g.p.kb = V2();
        b->bossMove = BM_AMBUSH;
        g.bossEnter(*b, BP_PREP);
        bool followed = false, held = false, immune = false, hurtOut = false, atSpot = false, nudged = false, locked = false, sank = false, surfaced = false;
        V2 lockPos;
        for (int i = 0; i < 900 && b->bossAct != BP_IDLE; i++) {
            g.p.invuln = 99.f;
            if (b->bossAct == BP_WARN && !nudged && b->bossT > BOSS_AMBUSH_LOCK + 0.5f) { nudged = true; g.p.pos = g.p.pos + V2(0, 70.f); }
            g.updateBosses(0.016f);
            if (b->bossAct == BP_WARN) {
                if (b->sub >= 0.99f) sank = true;
                if (nudged && !locked && b->bossT > BOSS_AMBUSH_LOCK + 0.1f && dist(b->bossTgt, g.p.pos) < 2.f) followed = true;
                if (b->sub >= BOSS_AMBUSH_SINK && !immune && b->bossT > BOSS_AMBUSH_LOCK + 0.1f) {
                    const int hp0 = b->hp;
                    g.hitAnimal(*b, 50.f, V2(1, 0), false, 0);
                    immune = b->hp == hp0;
                }
                if (b->bossT <= BOSS_AMBUSH_LOCK - 0.05f) {
                    if (!locked) { locked = true; lockPos = b->bossTgt; g.p.pos = g.p.pos + V2(0, 150.f); }
                    else if (dist(b->bossTgt, lockPos) < 0.5f) held = true;
                    else held = false;
                }
            }
            if (b->bossAct == BP_EXEC && !atSpot) { atSpot = dist(b->pos, lockPos) < 8.f; }
            if (b->bossAct == BP_EXEC && b->sub < 0.05f) surfaced = true;
            if (b->bossAct == BP_RECOVER && !hurtOut) { const int hp0 = b->hp; g.hitAnimal(*b, 50.f, V2(1, 0), false, 0); hurtOut = b->hp < hp0; b->hp = b->maxhp; }
        }
        check(sank, "the ambush: the boss goes right under the surface during its dive");
        check(followed, "the ambush: the target follows the hunter at first");
        check(held, "the ambush: once locked the target stays on its spot however the hunter moves");
        check(immune, "the ambush: nothing can hurt the boss while it is under the water");
        check(atSpot, "the ambush: it comes up on the spot it locked on");
        check(surfaced && hurtOut, "the ambush: it is out of the water and can be hurt again after it bursts up");
        check(b->sub == 0.f, "the ambush: no trace of the dive is left when it is over");
        g.p.invuln = 0.f;
    }
    {   // the roar weakens and holds; a weakened hunter takes more
        const Run r = play(g, b, BM_ROAR, 0);
        (void)r;
        check(g.pWeakT > 0 && g.pRootT >= 0, "the roar weakens a hunter who is near");
        g.p.invuln = 0; g.pWeakT = 0;
        int h0 = g.p.hp; g.hurtPlayer(40.f, b->pos, A_COYOTE); const int normal = h0 - g.p.hp;
        g.p.invuln = 0; g.pWeakT = 5.f;
        h0 = g.p.hp; g.hurtPlayer(40.f, b->pos, A_COYOTE); const int weak = h0 - g.p.hp;
        check(weak > normal, "a weakened hunter takes more damage");
        g.pWeakT = 0; g.pRootT = 0;
    }
    {   // the grab holds the hunter
        play(g, b, BM_GRAB, 0);
        // (the hold has run out by now: check it right after the execute)
        b->bossAct = BP_IDLE; b->pos = g.bossLairPos(); g.p.pos = b->pos + V2(20.f, 0); g.p.invuln = 0;
        b->bossMove = BM_GRAB; g.bossEnter(*b, BP_EXEC);
        check(g.pRootT > 0.5f, "a grab holds the hunter in place");
        const V2 held = g.p.pos;
        g.update(0.1f);
        b = g.liveBoss();
        check(dist(g.p.pos, held) < 3.f || g.pRootT <= 0, "a held hunter cannot walk away");
        g.pRootT = 0;
        if (!b) return bad + 1;
        b->bossAct = BP_IDLE;
    }
    {   // summoning calls more creatures
        const size_t n0 = g.animals.size();
        const int c0 = b->bossCalls;
        b->bossAct = BP_IDLE;
        play(g, b, BM_SUMMON, 0);
        check(g.animals.size() > n0 && b->bossCalls == c0 + 1, "the summon brings more creatures and counts as a call");
    }
    {   // enrage: it comes by itself at half health, warned about, then everything is quicker and harder
        b->bossAct = BP_IDLE;
        b->bossEnr = false;
        b->bossCalls = 2;
        b->hp = b->maxhp * 2 / 5;
        b->bossCd = 0.f;
        g.p.pos = b->pos + V2(300.f, 0);
        bool saw = false;
        for (int i = 0; i < 300 && !b->bossEnr; i++) {
            g.updateBosses(0.016f);
            if (b->bossMove == BM_ENRAGE && b->bossAct == BP_WARN) saw = true;
        }
        check(saw && b->bossEnr, "below half health the boss enrages (after a warning)");
        b->bossAct = BP_IDLE;
        b->bossEnr = false;
        const Run calm = play(g, b, BM_HEAVY, 0);
        g.p.hp = g.p.maxhp = 100000;
        b->bossEnr = true;
        b->bossAct = BP_IDLE;
        b->pos = g.bossLairPos();
        g.p.pos = b->pos + V2(standOff(BM_HEAVY), 0);
        b->bossMove = BM_HEAVY;
        g.bossEnter(*b, BP_PREP);
        int warn2 = 0, lost2 = 0;
        for (int i = 0; i < 900 && b->bossAct != BP_IDLE; i++) {
            const int h0 = g.p.hp;
            g.p.invuln = 0;
            g.updateBosses(0.016f);
            if (b->bossAct == BP_WARN) warn2++;
            lost2 += h0 - g.p.hp;
        }
        check(warn2 < calm.warnTicks && warn2 * 0.016f >= BOSS_MIN_WARN - 0.02f, "an enraged boss winds up faster, but the warning is never too short to react to");
        check(lost2 > calm.lost, "an enraged boss hits harder");
        b->bossEnr = false;
    }
    {   // a boss slain in the middle of an attack leaves nothing behind
        b->bossAct = BP_IDLE;
        b->bossMove = BM_METEOR;
        g.p.dead = false;
        g.p.hp = g.p.maxhp = 100000;
        g.p.pos = b->pos + V2(40.f, 0);
        g.bossEnter(*b, BP_PREP);
        for (int i = 0; i < 100; i++) g.updateBosses(0.016f);
        check(!g.bossPts.empty(), "(the meteor shower has its circles)");
        g.killAnimal(*b, true);
        g.updateBosses(0.016f);
        check(g.liveBoss() == nullptr && g.bossPts.empty() && g.bossCool[B_DESERT] > 0, "a boss killed mid-attack leaves no warnings and starts its respawn timer");
    }

    printf("--- stage 4: every boss fights\n");
    for (int biome : {B_DESERT, B_SWAMP, B_SNOW, B_MOUNTAIN}) {
        Animal* bo = wake(g, biome);
        if (!bo) printf("    dbg wilds=%d dead=%d map=%d cool=%.1f lair=%.0f,%.0f\n", g.inWilds(), g.p.dead, g.world.mapId, g.bossCool[biome], g.bossLairPos().x, g.bossLairPos().y);
        check(bo != nullptr, std::string("the boss of biome ") + std::to_string(biome) + " wakes");
        if (!bo) continue;
        const BossDef* bd = bossForBiome(biome);
        bool each = true;
        for (int k = 0; k < 12 && bd->moves[k] != BM_COUNT; k++) {
            const Run r = play(g, bo, bd->moves[k], bd->moves[k] == BM_CATACLYSM ? 3 : 0);
            each = each && r.warned && r.exec && r.finished && !r.early;
        }
        check(each, std::string(bd->name) + " plays out its whole moveset in order");
        // left alone it picks attacks by itself
        bo->bossAct = BP_IDLE; bo->bossCd = 0.f; bo->busyT = 0;
        g.p.pos = bo->pos + V2(50.f, 0);
        int started = 0;
        for (int i = 0; i < 3000; i++) {
            g.p.invuln = 3.f;
            g.updateBosses(0.016f);
            if (bo->bossAct == BP_PREP) started++;
            g.p.pos = bo->pos + V2(50.f, 0);
        }
        check(started >= 3, std::string(bd->name) + " keeps choosing its own attacks");
        if (biome == B_SWAMP) {  // the swamp boss's arena
            const World& W = g.world;
            check(W.arenaR > 0.f, "the swamp boss has an arena");
            const V2 ac(W.arenaX, W.arenaY);
            const V2 lair = g.bossLairPos();
            check(dist(lair, ac) < W.arenaR * 0.6f, "its lair is well inside the arena");
            int murk = 0, logs = 0;
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++)
                    if (dist(V2(x * TS + 8.f, y * TS + 8.f), ac) < W.arenaR && W.tile[y][x] == T_MURK) murk++;
            for (const auto& pr : W.props)
                if (pr.kind == P_LOG && dist(V2(pr.x, pr.y), ac) < W.arenaR) logs++;
            check(murk >= 20, "the arena has a pool in the middle");
            check(logs >= 2, "the arena has fallen logs to take cover behind");
            // the yard is one open space the hunter can cross: walk out from the lair over open ground and reach the rim of the arena
            std::vector<char> seen((size_t)MW * MH, 0);
            std::vector<std::pair<int, int>> q;
            q.push_back({(int)(lair.x / TS), (int)(lair.y / TS)});
            seen[(size_t)q[0].second * MW + q[0].first] = 1;
            int reached = 0;
            bool rim = false;
            for (size_t qi = 0; qi < q.size(); qi++) {
                const int x = q[qi].first, y = q[qi].second;
                reached++;
                if (dist(V2(x * TS + 8.f, y * TS + 8.f), ac) > W.arenaR - 24.f) rim = true;
                static const int D4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& d : D4) {
                    const int nx = x + d[0], ny = y + d[1];
                    if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || seen[(size_t)ny * MW + nx]) continue;
                    if (W.solidTile(nx, ny) || dist(V2(nx * TS + 8.f, ny * TS + 8.f), ac) > W.arenaR + 40.f) continue;
                    seen[(size_t)ny * MW + nx] = 1;
                    q.push_back({nx, ny});
                }
            }
            check(reached >= 150 && rim, "the arena is open ground the hunter can walk across, from the lair to its rim");
            // the leash: the hunter leaves, the boss goes home and recovers and does not attack; when the hunter returns it fights again
            bo->bossAct = BP_IDLE; bo->bossCd = 0.f; bo->busyT = 0.f; bo->hp = bo->maxhp / 2;
            bo->pos = lair + V2(60.f, 0.f);
            const int hp0 = bo->hp;
            bool attacked = false;
            for (int i = 0; i < 900; i++) {
                g.p.invuln = 3.f;
                g.p.pos = ac + V2(W.arenaR + BOSS_LEASH_MARGIN + 120.f, 0.f);
                g.updateBosses(0.016f);
                if (bo->bossAct != BP_IDLE) attacked = true;
            }
            check(!attacked, "a boss does not attack a hunter who has left its arena");
            check(bo->hp > hp0, "it recovers its health while the hunter is away");
            check(dist(bo->pos, lair) < 40.f, "it goes home to its lair");
            bo->busyT = 0.f; bo->bossCd = 0.f;  // (this test runs only the boss step: the animal step that counts the busy timer down does not run)
            int started2 = 0;
            for (int i = 0; i < 1500; i++) {
                g.p.invuln = 3.f;
                g.p.pos = bo->pos + V2(50.f, 0);
                g.updateBosses(0.016f);
                if (bo->bossAct == BP_PREP) started2++;
            }
            check(started2 >= 1, "and fights again when the hunter comes back");
            {   // OLD SNAPJAW's voice: a gator's, not a cat's
                Audio au; au.rate = 44100; au.synth();
                auto lowShare = [&](int snd) {  // how much of the sound is below 300 Hz, by energy over the middle of it (a crude single-bin-per-20-Hz spectrum)
                    const auto& v = au.bank[snd];
                    const size_t n = std::min<size_t>(v.size(), 22050), o = v.size() > n ? (v.size() - n) / 2 : 0;
                    double lo = 0, all = 0;
                    for (int f = 30; f <= 3000; f += 20) {
                        double re = 0, im = 0;
                        for (size_t i = 0; i < n; i++) { const double ph = 6.2831853 * f * i / 44100.0; re += v[o + i] * cos(ph); im += v[o + i] * sin(ph); }
                        const double e = re * re + im * im;
                        all += e; if (f < 300) lo += e;
                    }
                    return all > 0 ? lo / all : 0.0;
                };
                float pkB = 0.f; for (float x : au.bank[S_GBELLOW]) pkB = std::max(pkB, fabsf(x));
                check(au.bank[S_GBELLOW].size() > 40000 && pkB > 0.3f && pkB <= 1.f, "the bellow is a long, audible, unclipped sound");
                check(lowShare(S_GBELLOW) > 0.5, "the bellow is a deep note");
                check(au.bank[S_GROAR].size() > 30000 && au.bank[S_GDEATH].size() > 60000 && au.bank[S_GGRUNT].size() > 8000 && au.bank[S_HSLAP].size() > 6000, "the enraged roar, the death bellow, the grunt and the jaw-slap all exist");
                std::vector<std::array<float, 3>> log;
                g.audio.log = &log;
                auto said = [&](int snd) { for (auto& e : log) if ((int)e[0] == snd) return true; return false; };
                bo->bossAct = BP_IDLE; bo->bossEnr = false; bo->sfxCd = 0.f; bo->hp = bo->maxhp;
                bo->bossMove = BM_BASIC; g.bossEnter(*bo, BP_PREP);
                check(said(S_HISS) && !said(S_ROAR), "he hisses a warning before a bite, and does not roar like a cat");
                log.clear(); g.bossEnter(*bo, BP_EXEC);
                check(said(S_HSLAP), "the jaws slap shut on a bite");
                log.clear(); bo->bossAct = BP_IDLE; bo->bossMove = BM_AMBUSH; g.bossEnter(*bo, BP_PREP);
                check(said(S_GBELLOW) && !said(S_ROAR), "he bellows as he starts the dive");
                log.clear(); bo->bossAct = BP_IDLE; bo->bossMove = BM_ENRAGE; g.bossEnter(*bo, BP_PREP);
                check(said(S_GROAR), "he roars when he is enraged");
                log.clear(); bo->bossAct = BP_IDLE; bo->bossMove = BM_SUMMON; g.bossEnter(*bo, BP_PREP);
                check(said(S_GROAR), "and calls for help when he summons");
                log.clear(); bo->bossAct = BP_IDLE; bo->sfxCd = 0.f; g.hitAnimal(*bo, 5.f, V2(1, 0), false, 0);
                check(said(S_GGRUNT) && !said(S_ROAR), "he grunts when he is hit");
                log.clear(); bo->hp = 1; bo->bossAct = BP_IDLE; g.hitAnimal(*bo, 500.f, V2(1, 0), false, 0);
                check(said(S_GDEATH) && !said(S_ROAR), "and bellows as he dies");
                g.audio.log = nullptr;
            }
        }
    }
    printf("boss test: %d failure(s)\n", bad);
    return bad;
}
