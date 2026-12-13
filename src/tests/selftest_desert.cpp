// selftest_desert.cpp - `--selftest`: the desert's wildlife: the rattlesnake's ambush (it lies coiled, rattles a warning, strikes once, backs off).
#include "tests/selftest_ctx.hpp"

// an open patch of sand: bare, unblocked, bush-free ground from 2 tiles west to 6 tiles east of the returned point
static bool findOpenSand(Game& g, V2& spot) {
    for (int ty = 8; ty < MH - 8; ty += 3)
        for (int tx = 8; tx < MW - 8; tx += 3) {
            const V2 c((tx + 0.5f) * TS, (ty + 0.5f) * TS);
            if (g.world.tile[ty][tx] != T_SAND || g.world.biomeAtPos(c.x, c.y) != B_DESERT) continue;
            bool open = true;
            for (int dx = -2; dx <= 6 && open; dx++)
                for (int dy = -2; dy <= 2 && open; dy++) open = open && g.world.tile[ty + dy][tx + dx] == T_SAND && !g.world.blocked(c.x + dx * TS, c.y + dy * TS, 9);
            // (and no bush where the snake or the hunter will stand: a bush hides the hunter from its eyes, which is not what these checks are about)
            for (int dx = 0; dx <= 6 && open; dx++) open = g.bushCoverAt(c + V2((float)dx * TS, 0.f)) < 0.01f && g.bushCoverAt(c + V2(dx * TS + 10.f, 0.f)) < 0.01f;
            if (open) {
                spot = c;
                return true;
            }
        }
    return false;
}

void testDesertAmbush(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("desert ambush\n");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float hp0 = g.p.hp;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    V2 spot;
    const bool found = findOpenSand(g, spot);
    check(found, "the desert has an open patch of sand");
    if (!found) {
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    g.p.dead = false;
    g.p.sprinting = false;
    g.p.walking = false;
    auto step = [&](int n) {
        for (int i = 0; i < n; i++) {
            g.p.sprinting = false;
            g.p.walking = false;
            g.updateAnimals(0.05f);
        }
    };
    auto fresh = [&]() -> Animal* {
        g.animals.clear();
        Animal* r = g.spawnAnimal(A_RATTLER, spot, 0, TR_COMMON);
        r->st = AS_REST;
        r->stT = 500.f;
        r->face8 = F_E;
        r->calmT = 0.f;
        r->warned = false;
        return r;
    };
    // far off: it stays coiled
    Animal* r = fresh();
    g.p.pos = spot + V2(160.f, 0.f);
    step(40);
    check(r->st == AS_REST && !r->warned, "a rattlesnake lies coiled while the hunter is far off");
    // close enough to hear it, too far to be bitten: it rattles but does not strike
    r = fresh();
    g.p.pos = spot + V2(40.f, 0.f);
    const float hpBefore = g.p.hp;
    step(40);
    check(r->warned, "inside the warning range the snake rattles");
    check(r->st != AS_CHASE && !r->backOff && g.p.hp == hpBefore, "...but it does not strike while the hunter keeps outside its reach");
    // right on top of it: one bite, then it backs off and coils up again
    r = fresh();
    g.p.hp = g.p.maxhp;
    g.p.invuln = 0.f;
    g.p.pos = spot + V2(10.f, 0.f);
    bool struck = false, backed = false;
    float biteHp = g.p.hp;
    for (int i = 0; i < 40; i++) {
        step(1);
        if (g.p.hp < biteHp) struck = true;
        if (r->backOff) backed = true;
    }
    check(struck, "stepping on a rattlesnake gets you bitten");
    check(backed, "after its strike the snake backs off");
    const float afterBite = g.p.hp;
    step(10);  // (half a second on, still standing on it: it is backing off and ignoring the hunter, so it does not bite again at once)
    check(g.p.hp == afterBite, "it does not keep biting at once (hit and run)");
    g.p.pos = spot + V2(160.f, 0.f);  // the hunter steps away: it is only a matter of the snake coiling up again
    step(80);
    check(r->st == AS_REST && !r->backOff, "it coils up again once it has backed off");
    // hit and run: a lunge never carries it far from where it lay
    check(dist(r->pos, spot) < 160.f, "it stays close to where it lay in wait");
    g.animals.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.p.hp = hp0;
    g.wxKind = wx0;
    g.interior = interior0;
    g.delve = delve0;
}

void testDesertRoutines(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("desert routines\n");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float storm0 = g.stormK, dayT0 = g.dayT;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    g.stormK = 0.f;
    g.p.dead = false;
    V2 spot;
    const bool found = findOpenSand(g, spot);
    check(found, "the desert has an open patch of sand");
    if (!found) {
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    // the share of 400 fresh choices of an act (the animal at the spot, the hunter far off)
    auto share = [&](Animal& a, int act, float dayT) {
        g.dayT = DAY_LEN * dayT;
        int n = 0;
        for (int i = 0; i < 400; i++) {
            g.chooseAct(a);
            n += a.act == act;
        }
        return n / 400.f;
    };
    const float DAYT = 0.2f, NIGHTT = 0.7f;  // midday / midnight on the clock (tod = dayT / DAY_LEN + 0.05)
    g.p.pos = spot + V2(420.f, 0.f);
    Animal* fennec = g.spawnAnimal(A_FENNEC, spot, 0, TR_COMMON);
    Animal* hare = g.spawnAnimal(A_HARE, spot + V2(10.f, 0.f), 0, TR_COMMON);
    Animal* lizard = g.spawnAnimal(A_LIZARD, spot + V2(20.f, 0.f), 0, TR_COMMON);
    Animal* runner = g.spawnAnimal(A_ROADRUNNER, spot + V2(30.f, 0.f), 0, TR_COMMON);
    Animal* coyote = g.spawnAnimal(A_COYOTE, spot + V2(40.f, 0.f), 0, TR_COMMON);
    check(fennec && hare && lizard && runner && coyote, "the desert's day-keepers spawn");
    if (!(fennec && hare && lizard && runner && coyote)) {
        g.animals.clear();
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    fennec = &g.animals[0]; hare = &g.animals[1]; lizard = &g.animals[2]; runner = &g.animals[3]; coyote = &g.animals[4];  // (the list may have grown)
    // the beds: shade on sand, dune or stone, close by
    for (Animal* a : {fennec, hare, lizard, runner, coyote}) a->hasBed = false;
    bool beds = true;
    for (Animal* a : {fennec, hare, lizard, runner, coyote}) {
        const bool got = g.assignBed(*a);
        const uint8_t bt = g.world.tile[(int)(a->bed.y / TS)][(int)(a->bed.x / TS)];
        beds = beds && got && (bt == T_SAND || bt == T_DUNE || bt == T_STONE) && dist(a->bed, a->pos) < 400.f;
    }
    check(beds, "every desert day-keeper finds a bed on sand, dune or stone near where it lives");
    // the day: the fennec sleeps through it and is about at night; the others lie up in the midday heat
    check(share(*fennec, ACT_SLEEP, DAYT) > 0.5f, "by day a fennec mostly sleeps in its burrow");
    check(share(*fennec, ACT_SLEEP, NIGHTT) < 0.1f, "...and is awake at night");
    check(share(*hare, ACT_SLEEP, DAYT) > 0.35f, "a desert hare lies up in the shade in the heat of the day");
    check(share(*hare, ACT_GRAZE, NIGHTT) > 0.2f, "...and grazes about the night");
    check(share(*lizard, ACT_SLEEP, DAYT) > 0.45f, "a lizard hides from the midday sun");
    check(share(*lizard, ACT_SLEEP, NIGHTT) > 0.99f, "...and sleeps through the night");
    check(share(*runner, ACT_SLEEP, NIGHTT) > 0.99f && share(*runner, ACT_FORAGE, DAYT) > 0.35f, "a roadrunner roosts at night and forages by day");
    check(share(*coyote, ACT_SLEEP, DAYT) > 0.6f && share(*coyote, ACT_PATROL, NIGHTT) > 0.5f, "a coyote sleeps by day and makes its rounds at night");
    // a sandstorm sends every one of them to its bed
    g.dayT = DAY_LEN * DAYT;
    g.wxKind = WX_SANDSTORM;
    g.stormK = 1.f;
    bool allSleep = true;
    for (Animal* a : {fennec, hare, lizard, runner, coyote})
        for (int i = 0; i < 30; i++) {
            g.chooseAct(*a);
            allSleep = allSleep && a->act == ACT_SLEEP;
        }
    check(allSleep, "a sandstorm sends the desert animals to their beds");
    // the sandstorm blinds them as a blizzard does
    g.wxKind = WX_CLEAR;
    g.stormK = 0.f;
    hare->face8 = F_E;
    hare->vel = V2(0, 0);
    hare->act = ACT_ROAM;
    const V2 tgt = hare->pos + V2(40.f, 0.f);
    const float clear = g.sightFactor(*hare, tgt, true);
    g.wxKind = WX_SANDSTORM;
    g.stormK = 1.f;
    check(g.sightFactor(*hare, tgt, true) < clear, "a sandstorm cuts how far the animals see");
    g.wxKind = WX_CLEAR;
    g.stormK = 0.f;
    // by day the fennec walks to its burrow and lies down in it
    g.animals.clear();
    fennec = g.spawnAnimal(A_FENNEC, spot, 0, TR_COMMON);
    if (fennec) {
        fennec->bed = spot + V2(48.f, 0.f);
        fennec->hasBed = true;
        g.dayT = DAY_LEN * DAYT;
        for (int i = 0; i < 100 && fennec->act != ACT_SLEEP; i++) g.chooseAct(*fennec);
        fennec->st = AS_WANDER;
        fennec->actArrived = false;
        for (int i = 0; i < 3000 && !(fennec->st == AS_REST && fennec->act == ACT_SLEEP); i++) {
            g.p.pos = spot + V2(420.f, 0.f);
            g.updateAnimals(0.05f);
        }
        check(fennec->st == AS_REST && fennec->act == ACT_SLEEP && dist(fennec->pos, fennec->bed) < 16.f, "the fennec walks to its bed and lies down in it");
    }
    g.animals.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.wxKind = wx0;
    g.stormK = storm0;
    g.dayT = dayT0;
    g.interior = interior0;
    g.delve = delve0;
}

void testCoyotePacks(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("coyote packs\n");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float storm0 = g.stormK, dayT0 = g.dayT;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    g.stormK = 0.f;
    g.p.dead = false;
    V2 spot;
    const bool found = findOpenSand(g, spot);
    check(found, "the desert has an open patch of sand");
    if (!found) {
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    const float DAYT = 0.2f, NIGHTT = 0.7f;
    // streaming spawns: at night the coyotes that appear come in packs of 2-3 with one leader, in the desert
    g.dayT = DAY_LEN * NIGHTT;
    g.p.pos = spot;
    int packed = 0, lone = 0, biggest = 0;
    bool oneLeaderEach = true, allDesert = true;
    for (int round = 0; round < 12; round++) {
        g.animals.clear();
        for (int i = 0; i < 300 && g.animals.empty(); i++) {
            for (int k = 0; k < A_COUNT; k++) g.spCool[k] = 0.f;
            g.spawnT = 0.f;
            g.streamSpawns(0.5f);
            for (int j = (int)g.animals.size() - 1; j >= 0 && !g.animals.empty(); j--)
                if (g.animals[j].kind != A_COYOTE) g.animals.erase(g.animals.begin() + j);  // (only the coyotes are looked at)
        }
        // keep spawning until a coyote shows up (the other species are removed), then count what came with it
        std::map<int, int> sizes, lead;
        for (const Animal& a : g.animals) {
            allDesert = allDesert && a.biome == B_DESERT;
            if (a.pack >= 0) {
                sizes[a.pack]++;
                lead[a.pack] += a.leader;
            } else
                lone++;
        }
        for (auto& kv : sizes) {
            packed++;
            biggest = std::max(biggest, kv.second);
            oneLeaderEach = oneLeaderEach && lead[kv.first] == 1 && kv.second >= 2 && kv.second <= 3;
        }
    }
    check(packed >= 6 && packed > lone, "coyotes spawn in packs");
    check(oneLeaderEach && biggest <= 3, "each pack has 2-3 coyotes and exactly one leader");
    check(allDesert, "the packs spawn in the desert");
    // a pack of three that is lying up by day follows its leader: the same act, a bed close to the leader's
    g.animals.clear();
    g.p.pos = spot + V2(420.f, 0.f);
    g.dayT = DAY_LEN * DAYT;
    g.spawnHerd(A_COYOTE, spot, 0, 3);
    check(g.animals.size() == 3, "a pack of three coyotes is made");
    if (g.animals.size() == 3) {
        Animal* L = nullptr;
        for (Animal& a : g.animals)
            if (a.leader) L = &a;
        check(L != nullptr && L->pack >= 0, "the pack has a leader");
        bool together = L != nullptr;
        if (L) {
            L->hasBed = false;
            g.assignBed(*L);
            for (int i = 0; i < 100 && L->act != ACT_SLEEP; i++) g.chooseAct(*L);
            for (Animal& a : g.animals) {
                if (&a == L) continue;
                g.chooseAct(a);
                together = together && a.act == ACT_SLEEP && dist(a.bed, L->bed) < 40.f;
            }
        }
        check(together, "by day the pack beds down together, close round its leader");
        // one coyote sees the hunter at night: the whole pack joins in the chase, and it yips
        g.dayT = DAY_LEN * NIGHTT;
        L = nullptr;
        for (Animal& a : g.animals)
            if (a.leader) L = &a;
        for (Animal& a : g.animals) {
            a.st = AS_WANDER;
            a.act = ACT_ROAM;
            a.calmT = 0.f;
            a.pos = spot + V2((float)(&a - &g.animals[0]) * 30.f, 0.f);
            a.face8 = F_E;
        }
        g.howlCool = 0.f;
        const int h0 = g.howls;
        g.p.pos = L->pos + V2(40.f, 0.f);
        for (int i = 0; i < 10; i++) g.updateAnimals(0.05f);
        bool allChase = true;
        for (const Animal& a : g.animals) allChase = allChase && a.st == AS_CHASE;
        check(allChase, "when one coyote sees the hunter at night the whole pack gives chase");
        check(g.howls > h0, "and the pack yips");
        // the leader falls: the rest scatter and a new leader is picked
        L = nullptr;
        for (Animal& a : g.animals)
            if (a.leader) L = &a;
        const int packId = L ? L->pack : -1;
        if (L) g.killAnimal(*L, true);
        int fled = 0, newLeaders = 0;
        for (const Animal& a : g.animals)
            if (!a.dead && a.pack == packId) {
                fled += a.st == AS_FLEE;
                newLeaders += a.leader;
            }
        check(fled == 2 && newLeaders == 1, "if the leader falls the pack scatters and a new leader is picked");
    }
    // the dusk call: as evening comes a coyote pack's leader calls
    g.animals.clear();
    g.spawnHerd(A_COYOTE, spot, 0, 2);
    g.p.pos = spot + V2(420.f, 0.f);
    g.dayT = DAY_LEN * 0.2f;
    g.updateAnimals(0.05f);
    const int h1 = g.howls;
    g.dayT = DAY_LEN * 0.45f;  // dusk
    g.updateAnimals(0.05f);
    check(g.howls > h1, "at dusk a coyote pack calls");
    g.animals.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.wxKind = wx0;
    g.stormK = storm0;
    g.dayT = dayT0;
    g.interior = interior0;
    g.delve = delve0;
}

void testRoadrunnerHunt(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("roadrunner hunt\n");
    check(((ANIMAL[A_ROADRUNNER].preyMask >> A_LIZARD) & 1) && ((ANIMAL[A_ROADRUNNER].preyMask >> A_RATTLER) & 1), "roadrunners hunt lizards and rattlesnakes");
    check(!((ANIMAL[A_ROADRUNNER].preyMask >> A_HARE) & 1) && !ANIMAL[A_ROADRUNNER].aggro, "...but not hares, and a roadrunner never turns on the hunter");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float storm0 = g.stormK, dayT0 = g.dayT;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    g.stormK = 0.f;
    g.p.dead = false;
    g.dayT = DAY_LEN * 0.2f;
    V2 spot;
    if (!findOpenSand(g, spot)) {
        check(false, "the desert has an open patch of sand");
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    const float hp0 = g.p.hp;
    for (int prey : {(int)A_LIZARD, (int)A_RATTLER}) {
        g.animals.clear();
        g.p.pos = spot + V2(420.f, 0.f);
        g.spawnAnimal(A_ROADRUNNER, spot, 0, TR_COMMON);
        g.spawnAnimal(prey, spot + V2(14.f, 0.f), 0, TR_COMMON);
        g.animals[0].st = AS_HUNT;
        g.animals[0].stT = 12.f;
        g.animals[0].huntCd = 0.f;
        g.animals[1].atkCd = 1e9f;  // (this is about the pecks: a snake's own strikes at the hunter are tested below)
        bool killed = false;
        for (int i = 0; i < 400 && !killed; i++) {
            g.p.pos = spot + V2(420.f, 0.f);
            g.updateAnimals(0.05f);
            killed = g.animals.size() >= 2 && g.animals[1].dead;
        }
        check(killed, prey == A_LIZARD ? "a hunting roadrunner kills a lizard" : "a hunting roadrunner kills a rattlesnake");
    }
    check(g.p.hp == hp0, "and the hunter is not touched");
    // a hunted rattlesnake does not bolt: it lies where it is and strikes at the roadrunner, which now and then gets stung
    int stung = 0, bolted = 0, driven = 0;
    const int TRIALS = 40;
    for (int k = 0; k < TRIALS; k++) {
        g.animals.clear();
        g.p.pos = spot + V2(420.f, 0.f);
        g.spawnAnimal(A_ROADRUNNER, spot, 0, TR_COMMON);
        g.spawnAnimal(A_RATTLER, spot + V2(14.f, 0.f), 0, TR_COMMON);
        g.animals[0].st = AS_HUNT;
        g.animals[0].stT = 12.f;
        g.animals[0].huntCd = 0.f;
        g.animals[1].st = AS_REST;
        g.animals[1].stT = 500.f;
        g.animals[1].atkCd = 0.f;
        g.animals[1].calmT = 0.f;
        bool snakeBolted = false;
        for (int i = 0; i < 12; i++) {  // (0.6 s: a few pecks, and the snake's first strike)
            g.p.pos = spot + V2(420.f, 0.f);
            g.updateAnimals(0.05f);
            snakeBolted = snakeBolted || g.animals[1].st == AS_FLEE;
        }
        bolted += snakeBolted;
        stung += g.animals[0].hp < g.animals[0].maxhp;
        driven += g.animals[0].st == AS_FLEE;
    }
    check(bolted == 0, "a hunted rattlesnake does not bolt");
    check(stung >= 1 && stung < TRIALS, "it strikes at the roadrunner: some strikes land, some are dodged");
    check(driven == stung, "a roadrunner that is stung breaks off the hunt");
    g.animals.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.wxKind = wx0;
    g.stormK = storm0;
    g.dayT = dayT0;
    g.interior = interior0;
    g.delve = delve0;
}

void testAmbushOnlyRattler(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("ambush scope\n");
    check((ANIMAL[A_RATTLER].flags & BH_HITRUN) && !(ANIMAL[A_MOCCASIN].flags & BH_HITRUN) && !(ANIMAL[A_GATOR].flags & BH_HITRUN), "only the rattlesnake has the hit-and-run ambush");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float hp0 = g.p.hp;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    V2 spot;
    if (!findOpenSand(g, spot)) {
        check(false, "the desert has an open patch of sand");
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    g.p.dead = false;
    // the moccasin and the alligator go for the hunter as before: no warning rattle, no backing off after the bite, the chase goes on
    const float keepGA = g.world.tune.gatorAmbush;
    g.world.tune.gatorAmbush = 0.f;  // (the swamp alligators' lying in wait is tested in testSwampStealth)
    for (int kind : {(int)A_MOCCASIN, (int)A_GATOR}) {
        g.animals.clear();
        g.p.hp = g.p.maxhp;
        g.p.invuln = 0.f;  // (the harness only runs the animals: damage immunity left over from an earlier test would never wear off)
        g.p.pos = spot + V2(10.f, 0.f);
        g.spawnAnimal(kind, spot, 0, TR_COMMON);
        g.animals[0].st = AS_REST;
        g.animals[0].stT = 500.f;
        g.animals[0].face8 = F_E;
        g.animals[0].calmT = 0.f;
        bool backed = false, warned = false, bitten = false;
        for (int i = 0; i < 60; i++) {
            g.p.sprinting = false;
            g.p.walking = false;
            g.updateAnimals(0.05f);
            backed = backed || g.animals[0].backOff;
            warned = warned || g.animals[0].warned;
            bitten = bitten || g.p.hp < g.p.maxhp;
        }
        const bool chasing = g.animals[0].st == AS_CHASE;
        check(bitten && !backed && !warned && chasing, kind == A_MOCCASIN ? "a water moccasin bites and keeps after the hunter" : "an alligator bites and keeps after the hunter");
    }
    g.world.tune.gatorAmbush = keepGA;
    g.animals.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.p.hp = hp0;
    g.wxKind = wx0;
    g.interior = interior0;
    g.delve = delve0;
}

void testBiteEffects(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("bite effects\n");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float hp0 = g.p.hp;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    V2 spot;
    if (!findOpenSand(g, spot)) {
        check(false, "the desert has an open patch of sand");
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    g.p.dead = false;
    enum Fx { FX_NONE, FX_VENOM, FX_BLEED, FX_STUN, FX_HOLD, FX_WEAK, FX_CHILL };
    struct Row { int kind; Fx fx; const char* name; };
    const Row rows[] = {
        {A_RATTLER, FX_VENOM, "a rattlesnake's bite is venomous"}, {A_MOCCASIN, FX_VENOM, "a water moccasin's bite is venomous"},
        {A_PANTHER, FX_BLEED, "a bog panther's claws make you bleed"}, {A_MTLION, FX_BLEED, "a mountain lion's claws make you bleed"},
        {A_BOAR, FX_STUN, "a boar's charge stuns you"}, {A_BIGHORN, FX_STUN, "a bighorn's ram stuns you"}, {A_MOOSE, FX_STUN, "a moose stuns you"},
        {A_GATOR, FX_HOLD, "an alligator holds you in its jaws"}, {A_DUNELION, FX_WEAK, "a dune lion's bite weakens you"},
        {A_POLARBEAR, FX_CHILL, "a polar bear's bite chills and slows you"},
        {A_WOLF, FX_NONE, "a wolf's bite is just a bite"},
    };
    auto clearFx = [&]() { g.pPoisonT = g.pBleedT = g.pRootT = g.pWeakT = g.pSlowT = 0.f; g.frostZones.clear(); };
    auto bite = [&](int kind, bool boss) {
        g.animals.clear();
        clearFx();
        g.p.hp = g.p.maxhp;
        g.p.invuln = 0.f;  // (the harness only runs the animals: damage immunity left over from an earlier test would never wear off)
        g.p.pos = spot + V2(10.f, 0.f);
        g.spawnAnimal(kind, spot, 0, TR_COMMON);
        g.animals[0].boss = boss;
        g.animals[0].face8 = F_E;
        g.animals[0].st = AS_CHASE;
        g.animals[0].stT = 12.f;
        bool bitten = false;
        for (int i = 0; i < 40 && !bitten; i++) {
            g.p.sprinting = false;
            g.p.walking = false;
            g.updateAnimals(0.05f);
            bitten = g.p.hp < g.p.maxhp;
        }
        return bitten;
    };
    for (const Row& r : rows) {
        const bool bitten = bite(r.kind, false);
        bool ok = bitten;
        switch (r.fx) {
            case FX_VENOM: ok = ok && g.pPoisonT > 0 && g.pBleedT <= 0 && g.pRootT <= 0; break;
            case FX_BLEED: ok = ok && g.pBleedT > 0 && g.pPoisonT <= 0 && g.pRootT <= 0; break;
            case FX_STUN: ok = ok && g.pRootT > 0 && g.pRootT < 0.9f && g.pPoisonT <= 0 && g.pBleedT <= 0; break;
            case FX_HOLD: ok = ok && g.pRootT >= 0.9f; break;
            case FX_WEAK: ok = ok && g.pWeakT > 0 && g.pRootT <= 0; break;
            case FX_CHILL: ok = ok && g.pSlowT > 0 && g.pRootT <= 0 && g.pPoisonT <= 0 && g.pBleedT <= 0; break;
            case FX_NONE: ok = ok && g.pPoisonT <= 0 && g.pBleedT <= 0 && g.pRootT <= 0 && g.pWeakT <= 0; break;
        }
        check(ok, r.name);
    }
    // the polar bear's bite also leaves a patch of frost beside the hunter; the patch slows whoever stands in it, thaws away, and a boss leaves none
    const bool bearBit = bite(A_POLARBEAR, false);
    check(bearBit && g.frostZones.size() == 1 && dist(g.frostZones[0].pos, g.p.pos) < 40.f, "a polar bear's bite leaves a patch of frost at the hunter's feet");
    const bool bossBear = bite(A_POLARBEAR, true);
    check(bossBear && g.frostZones.empty(), "...but a boss's does not");
    clearFx();
    for (int i = 0; i < 9; i++) g.addFrostZone(spot + V2((float)i * 80.f, 0.f), 26.f, 5.f);
    check(g.frostZones.size() == 6, "there are never more than six patches of frost: the oldest thaws first");
    clearFx();
    g.addFrostZone(spot, 26.f, 5.f);
    g.p.pos = spot + V2(10.f, 0.f);
    g.updateFrostZones(0.1f);
    check(g.pSlowT > 0.f, "standing in a patch of frost slows the hunter");
    g.pSlowT = 0.f;
    g.p.pos = spot + V2(80.f, 0.f);
    g.updateFrostZones(0.1f);
    check(g.pSlowT <= 0.f, "...but not standing beside it");
    for (int i = 0; i < 60; i++) g.updateFrostZones(0.1f);  // 6 s
    check(g.frostZones.empty(), "and the frost thaws away");
    // a boss keeps its own moves: the same bite as a boss's does no more than the damage
    const bool bossBitten = bite(A_GATOR, true);
    check(bossBitten && g.pRootT <= 0, "a boss's bite carries no extra effect (its moves have their own)");
    // the wounds: a tick a second, never the last 3 health, and gone when the time is
    g.animals.clear();
    clearFx();
    g.p.hp = 50.f;
    g.p.invuln = 0.f;
    g.pPoisonT = 3.f;
    for (int i = 0; i < 40; i++) g.updateWounds(0.1f);  // 4 s
    check(g.pPoisonT == 0.f && g.p.hp >= 43.f && g.p.hp <= 45.f, "poison costs 2 health a second while it lasts, outside a delve");
    g.p.hp = 50.f;
    g.pBleedT = 4.f;
    for (int i = 0; i < 50; i++) g.updateWounds(0.1f);  // 5 s
    check(g.pBleedT == 0.f && g.p.hp >= 45.f && g.p.hp <= 47.f, "bleeding costs 1 health a second while it lasts");
    g.p.hp = 4.f;
    g.pBleedT = 10.f;
    g.pPoisonT = 10.f;
    for (int i = 0; i < 100; i++) g.updateWounds(0.1f);
    check(g.p.hp >= 1.f && !g.p.dead, "neither poison nor bleeding can kill on its own (they stop ticking at 3 health or less)");
    g.p.dead = true;
    g.updateWounds(0.1f);
    check(g.pBleedT == 0.f, "bleeding stops when the hunter is down");
    g.p.dead = false;
    clearFx();
    g.animals.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.p.hp = hp0;
    g.wxKind = wx0;
    g.interior = interior0;
    g.delve = delve0;
}

void testRoles(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("enemy roles\n");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float hp0 = g.p.hp;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    V2 spot;
    if (!findOpenSand(g, spot)) {
        check(false, "the desert has an open patch of sand");
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    g.p.dead = false;
    // the lynx hits and runs: a bite, a break-away, and back again; a wolf in the same spot just keeps biting
    auto bites = [&](int kind, bool* backed) {
        g.animals.clear();
        g.p.pos = spot + V2(10.f, 0.f);
        g.spawnAnimal(kind, spot, 0, TR_COMMON);
        g.animals[0].face8 = F_E;
        g.animals[0].st = AS_CHASE;
        g.animals[0].stT = 30.f;
        int n = 0;
        for (int i = 0; i < 160; i++) {  // 8 s
            g.p.hp = g.p.maxhp;
            g.p.invuln = 0.f;
            g.p.pos = spot + V2(10.f, 0.f);
            g.animals[0].hp = g.animals[0].maxhp;
            g.updateAnimals(0.05f);
            if (g.p.hp < g.p.maxhp) n++;
            if (backed && g.animals[0].backOff) *backed = true;
        }
        return n;
    };
    bool lynxBacked = false;
    const int lynx = bites(A_LYNX, &lynxBacked);
    const int wolf = bites(A_WOLF, nullptr);
    check(lynxBacked && lynx >= 2 && lynx <= 5, "a lynx bites, breaks away and comes back: a few bites, not a stream");
    check(wolf >= 6, "a wolf in the same spot keeps biting");
    g.animals.clear();
    // the cave bats come in swarms; nothing else does
    g.mons.clear();
    g.spawnDelveMonster(MK_BAT, spot, 0.f, false, 7);
    const bool swarm = g.mons.size() == 3 && g.mons[0].id == 7 && g.mons[1].id == -1 && g.mons[2].id == -1 && g.mons[1].maxhp < g.mons[0].maxhp;
    check(swarm && (MONDEF(MK_BAT).flags & MF_PACK), "a cave bat comes with two frailer ones, and they wake together");
    g.mons.clear();
    g.spawnDelveMonster(MK_BAT, spot, 0.f, true, 8);
    g.spawnDelveMonster(MK_SPIDER, spot, 0.f, false, 9);
    check(g.mons.size() == 2, "an elite bat and the other creatures come alone");
    // a badly hurt spider calls two spiderlings, once; a spiderling does not call
    g.mons.clear();
    g.spawnMonster(MK_SPIDER, spot, 0.f, false, 1);
    g.mons[0].awake = true;
    g.mons[0].state = MN_CHASE;
    g.updateMonsterRoles(0.05f);
    check(g.mons.size() == 1, "a healthy spider calls nobody");
    g.mons[0].hp = g.mons[0].maxhp * 0.4f;
    g.updateMonsterRoles(0.05f);
    const bool brood = g.mons.size() == 3 && g.mons[1].called && g.mons[1].maxhp < g.mons[0].maxhp * 0.5f && g.mons[1].awake;
    check(brood, "a spider below half health calls two small spiderlings");
    g.updateMonsterRoles(0.05f);
    g.mons[1].hp = 1;
    g.updateMonsterRoles(0.05f);
    check(g.mons.size() == 3, "and only once: the spiderlings do not call more");
    // the frost mage mends the hurt creature of the ice near it, a few seconds apart, and ignores what is far off or not of the ice
    g.mons.clear();
    g.spawnMonster(MK_MAGE, spot, 0.f, false, 1);
    g.spawnMonster(MK_ICESKEL, spot + V2(60.f, 0.f), 0.f, false, 2);
    g.spawnMonster(MK_FROSTWOLF, spot + V2(300.f, 0.f), 0.f, false, 3);
    g.spawnMonster(MK_SPIDER, spot + V2(40.f, 0.f), 0.f, false, 4);
    for (Monster& m : g.mons) {
        m.awake = true;
        m.state = MN_CHASE;
    }
    const int skelMax = g.mons[1].maxhp;
    g.mons[1].hp = skelMax * 0.4f;
    g.mons[2].hp = g.mons[2].maxhp * 0.4f;
    g.mons[3].hp = g.mons[3].maxhp * 0.4f;
    const int wolfHp = g.mons[2].hp, spiderHp = g.mons[3].hp, skelHp = g.mons[1].hp;
    g.updateMonsterRoles(5.f);
    check(g.mons[1].hp >= skelHp + skelMax / 4 - 1 && g.mons[1].hp > skelHp, "the frost mage mends a hurt ice creature near it");
    check(g.mons[2].hp == wolfHp && g.mons[3].hp == spiderHp, "...but not one far off, or one that is not of the ice");
    const int healed = g.mons[1].hp;
    g.updateMonsterRoles(0.05f);
    check(g.mons[1].hp == healed, "it needs a few seconds between mendings");
    g.mons[0].state = MN_DEAD;
    g.mons[1].hp = skelHp;
    g.updateMonsterRoles(10.f);
    check(g.mons[1].hp == skelHp, "a dead mage mends nobody");
    g.mons.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.p.hp = hp0;
    g.wxKind = wx0;
    g.interior = interior0;
    g.delve = delve0;
}

void testMoreRoles(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("more enemy roles\n");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float hp0 = g.p.hp;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    V2 spot;
    if (!findOpenSand(g, spot)) {
        check(false, "the desert has an open patch of sand");
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    g.p.dead = false;
    auto reset = [&]() {
        g.mons.clear();
        g.mprojs.clear();
        g.hazards.clear();
        g.p.hp = g.p.maxhp;
        g.p.invuln = 0.f;
        g.pPoisonT = g.pSlowT = g.pBleedT = g.pRootT = g.pWeakT = 0.f;
    };
    // the cave spider spits venom at a hunter out of its reach: poison, no slow
    reset();
    g.p.pos = spot + V2(80.f, 0.f);
    g.spawnMonster(MK_SPIDER, spot, 0.f, false, 1);
    g.mons[0].awake = true;
    g.mons[0].state = MN_CHASE;
    g.mons[0].spd = 0.f;  // (it stays where it is, so that nothing but the spit can poison)
    bool sawSpit = false;
    for (int i = 0; i < 120; i++) {
        g.p.invuln = 0.f;
        g.updateMonsters(0.05f);
        g.updateMProjs(0.05f);
        for (const MProj& b : g.mprojs) sawSpit = sawSpit || b.kind == 1;
    }
    check(sawSpit, "a cave spider spits at a hunter out of its reach");
    check(g.pPoisonT > 0 && g.pSlowT <= 0 && g.p.hp < g.p.maxhp, "the spit hurts and poisons (it does not slow)");
    // the frozen knight's raised shield covers the ice creatures near it
    reset();
    g.p.pos = spot + V2(200.f, 0.f);
    g.spawnMonster(MK_ICESKEL, spot, 0.f, false, 1);
    g.mons[0].maxhp = g.mons[0].hp = 1000;
    g.mons[0].awake = true;
    g.mons[0].state = MN_CHASE;
    g.hitMonster(g.mons[0], 20.f, V2(1, 0), false, W_JAVELIN);
    const int plain = 1000 - g.mons[0].hp;
    g.spawnMonster(MK_KNIGHT, spot + V2(50.f, 0.f), 0.f, false, 2);
    g.mons[1].awake = true;
    g.mons[1].state = MN_CHASE;
    g.mons[0].hp = 1000;
    g.mons[0].state = MN_CHASE;
    g.hitMonster(g.mons[0], 20.f, V2(1, 0), false, W_JAVELIN);
    const int shielded = 1000 - g.mons[0].hp;
    check(plain == 20 && shielded == 14, "an ice creature next to a frozen knight takes 30% less damage");
    g.mons[1].pos = spot + V2(200.f, 0.f);
    g.mons[0].hp = 1000;
    g.mons[0].state = MN_CHASE;
    g.hitMonster(g.mons[0], 20.f, V2(1, 0), false, W_JAVELIN);
    check(1000 - g.mons[0].hp == 20, "...but not one that is far from it");
    g.mons[1].pos = spot + V2(50.f, 0.f);
    g.mons[1].state = MN_ATK;
    g.mons[0].hp = 1000;
    g.mons[0].state = MN_CHASE;
    g.hitMonster(g.mons[0], 20.f, V2(1, 0), false, W_JAVELIN);
    check(1000 - g.mons[0].hp == 20, "...nor while the knight is swinging, so that its shield is down");
    g.mons[1].state = MN_DEAD;
    g.mons[0].hp = 1000;
    g.mons[0].state = MN_CHASE;
    g.hitMonster(g.mons[0], 20.f, V2(1, 0), false, W_JAVELIN);
    check(1000 - g.mons[0].hp == 20, "...and a fallen knight shields nobody");
    // the frost mage blinks away from a hunter that has come too close, once in a while
    reset();
    g.p.pos = spot + V2(40.f, 0.f);
    g.spawnMonster(MK_MAGE, spot, 0.f, false, 1);
    g.mons[0].awake = true;
    g.mons[0].state = MN_CHASE;
    int blinks = 0;
    float landed = 0.f;
    for (int i = 0; i < 100; i++) {  // (5 s: a blink that finds no clear spot is tried again a second later, and a blink that works is not repeated for 7 s)
        const V2 before = g.mons[0].pos;
        g.p.invuln = 0.f;
        g.updateMonsters(0.05f);
        if (dist(g.mons[0].pos, before) > 60.f) {
            blinks++;
            landed = dist(g.mons[0].pos, g.p.pos);  // (how far from the hunter it lands: it walks back in to cast afterwards)
        }
    }
    check(blinks == 1 && landed > 95.f, "a frost mage with a hunter on top of it blinks away, and only once in a while");
    // the rock golem and the ice skeleton: some lie dormant as a boulder or a mound of ice until the hunter comes close or strikes them
    int golems = 0, skels = 0, elites = 0;
    for (int id = 0; id < 40; id++) {
        g.mons.clear();
        g.spawnDelveMonster(MK_GOLEM, spot, 0.f, false, id);
        golems += g.mons[0].dormant;
        g.mons.clear();
        g.spawnDelveMonster(MK_ICESKEL, spot, 0.f, false, id);
        skels += g.mons[0].dormant;
        g.mons.clear();
        g.spawnDelveMonster(MK_GOLEM, spot, 0.f, true, id);
        elites += g.mons[0].dormant;
    }
    check(golems > 5 && golems < 35 && skels > 4 && skels < 32, "some golems and some skeletons lie dormant, the same ones every time");
    check(elites == 0, "elites never do");
    reset();
    int dormId = -1;
    for (int id = 0; id < 40 && dormId < 0; id++) {
        g.mons.clear();
        g.spawnDelveMonster(MK_GOLEM, spot, 0.f, false, id);
        if (g.mons[0].dormant) dormId = id;
    }
    g.p.pos = spot + V2(90.f, 0.f);
    const V2 where = g.mons[0].pos;
    for (int i = 0; i < 20; i++) g.updateMonsters(0.05f);
    check(g.mons[0].dormant && !g.mons[0].awake && g.mons[0].pos.x == where.x && g.mons[0].pos.y == where.y, "a dormant golem stays put while the hunter is not close, even in plain sight");
    g.p.pos = spot + V2(30.f, 0.f);
    g.updateMonsters(0.05f);
    check(!g.mons[0].dormant && g.mons[0].awake && g.mons[0].state == MN_CHASE, "and rises when the hunter comes close");
    g.mons.clear();
    g.p.pos = spot + V2(90.f, 0.f);
    g.spawnDelveMonster(MK_GOLEM, spot, 0.f, false, dormId);
    g.hitMonster(g.mons[0], 5.f, V2(1, 0), false, W_JAVELIN);
    check(!g.mons[0].dormant && g.mons[0].awake, "or when it is struck from afar");
    reset();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.p.hp = hp0;
    g.wxKind = wx0;
    g.interior = interior0;
    g.delve = delve0;
}

void testEagle(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("golden eagle\n");
    check(ANIMAL[A_EAGLE].aggro && (ANIMAL[A_EAGLE].flags & BH_DIVEBOMB) && ANIMAL[A_EAGLE].dmg > 0, "the golden eagle is a territorial dive-bomber");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const int wx0 = g.wxKind, interior0 = g.interior, delve0 = g.delve;
    const float hp0 = g.p.hp;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    g.wxKind = WX_CLEAR;
    V2 spot;
    if (!findOpenSand(g, spot)) {
        check(false, "the desert has an open patch of sand");
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    g.p.dead = false;
    g.pBleedT = g.pPoisonT = g.pRootT = g.pSlowT = g.pWeakT = 0.f;
    g.p.pos = spot + V2(60.f, 0.f);
    g.spawnAnimal(A_EAGLE, spot, 0, TR_COMMON);
    g.animals[0].st = AS_CHASE;
    g.animals[0].stT = 40.f;
    g.animals[0].hp = g.animals[0].maxhp;
    int steps = 0, aloft = 0, dives = 0, bites = 0, lastPh = 0;
    float minAir = 99.f, maxAir = 0.f;
    bool bled = false;
    int badPose = 0, flyPose = 0;
    for (int i = 0; i < 300; i++) {  // 15 s
        g.p.hp = g.p.maxhp;
        g.p.invuln = 0.f;
        g.p.pos = spot + V2(60.f, 0.f);
        g.animals[0].hp = g.animals[0].maxhp;
        g.updateAnimals(0.05f);
        const Animal& e = g.animals[0];
        steps++;
        aloft += e.air > 6.f;
        if (e.air > 0.5f && (e.anim.state == AN_LAND || e.anim.state == AN_TAKEOFF)) badPose++;  // (a landing or a take-off crouch in mid-air)
        flyPose += e.anim.state == AN_FLY;
        minAir = std::min(minAir, e.air);
        maxAir = std::max(maxAir, e.air);
        if (e.divePh == 1 && lastPh != 1) dives++;
        lastPh = e.divePh;
        if (g.p.hp < g.p.maxhp) {
            bites++;
            bled = bled || g.pBleedT > 0;
        }
    }
    check(dives >= 2, "the eagle dives at the hunter again and again");
    check(bites >= 1 && bites <= dives, "some dives connect, none more than once");
    check(maxAir >= 10.f && aloft > steps / 3, "between dives it circles high above the hunter");
    check(minAir < 5.f, "and comes down close to the ground in a dive");
    check(bled, "its talons make the hunter bleed");
    check(badPose == 0 && flyPose > steps / 2, "through the circling, the dives and the climbs it keeps its flying pose: no landing or take-off in mid-air");
    g.animals.clear();
    g.pBleedT = 0.f;
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.p.hp = hp0;
    g.wxKind = wx0;
    g.interior = interior0;
    g.delve = delve0;
}

// The crawlers' animation sets: the drawing of every pose, the banks, the clips, and what the animal's state makes it play.
void testCrawlerAnimations(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("crawler animations\n");
    // the clips: a state has a clip exactly when it has poses, every frame of a clip is a pose that exists, the walk, run and idle loop
    bool clipsOk = true, loops = true, noFly = true;
    for (int kind : CRAWLER_KINDS) {
        const AnimalClips* kc = crawlerClips(kind);
        clipsOk = clipsOk && kc && animClipsFor(kind) == kc && !animalClips(kind);
        if (!kc) continue;
        for (int st = 0; st < AN_COUNT; st++) {
            clipsOk = clipsOk && kc->poses[st] <= AN_MAXF && (kc->poses[st] == 0) == (kc->clip[st].n == 0);
            for (int i = 0; i < kc->clip[st].n; i++) clipsOk = clipsOk && kc->clip[st].frame[i] < kc->poses[st];
        }
        for (int st : {AN_IDLE, AN_WALK, AN_RUN, AN_ATTACK, AN_HURT, AN_DEATH, AN_EAT, AN_REST, AN_ALERT}) clipsOk = clipsOk && kc->poses[st] > 0;
        loops = loops && kc->clip[AN_IDLE].loop && kc->clip[AN_WALK].loop && kc->clip[AN_RUN].loop && !kc->clip[AN_HURT].loop && !kc->clip[AN_DEATH].loop;
        noFly = noFly && kc->poses[AN_FLY] == 0 && kc->poses[AN_TAKEOFF] == 0 && kc->poses[AN_LAND] == 0;
    }
    check(clipsOk, "every crawler has a full set of clips, whose frames are all poses that exist");
    check(loops && noFly, "the idle, walk and run loop; the hurt and death do not; none of them fly");
    // the pictures, drawn without a renderer: all views, states, poses, forms and the common and the legendary tier
    bool filled = true, margin = true, anchors = true, mirrored = true, moves = true, deathLies = true;
    int checked = 0;
    for (int kind : CRAWLER_KINDS) {
        const AnimalClips* kc = crawlerClips(kind);
        for (int form = 0; form < ANIMAL[kind].forms; form++)
            for (int tier : {0, (int)TR_LEGENDARY}) {
                const QuadSpec sp = fauSpec(kind, form, tier);
                for (int st = 0; st < AN_COUNT; st++) {
                    std::vector<Img> east;
                    for (int i = 0; i < kc->poses[st]; i++) {
                        CArt va[CV_VIEWS];
                        for (int v = 0; v < CV_VIEWS; v++) {
                            va[v] = paintCrawlerArt(kind, sp, v, st, i);
                            const Img& im = va[v].im;
                            bool any = false, edge = false;
                            for (int y = 0; y < im.h; y++)
                                for (int x = 0; x < im.w; x++)
                                    if (cA(im.get(x, y))) {
                                        any = true;
                                        if (x == 0 || y == 0 || x == im.w - 1 || y == im.h - 1) edge = true;
                                    }
                            filled = filled && any;
                            margin = margin && !edge;  // nothing is cut off by the edge of its picture
                            anchors = anchors && va[v].ax >= 0 && va[v].ax < im.w && va[v].ay >= 0 && va[v].ay < im.h;
                            checked++;
                        }
                        // west is east turned about: the same picture, mirrored, with the foot point mirrored too
                        const Img mir = va[1].im.flippedH();
                        bool same = mir.w == va[3].im.w && mir.h == va[3].im.h && va[3].ax == va[1].im.w - 1 - va[1].ax;
                        for (int y = 0; same && y < mir.h; y++)
                            for (int x = 0; x < mir.w; x++)
                                if (mir.get(x, y) != va[3].im.get(x, y)) { same = false; break; }
                        mirrored = mirrored && same;
                        east.push_back(va[1].im);
                    }
                    // a state of several poses really moves: the poses are not all the same picture
                    if (east.size() >= 2) {
                        bool differ = false;
                        for (size_t i = 1; i < east.size() && !differ; i++)
                            for (int y = 0; y < east[i].h && !differ; y++)
                                for (int x = 0; x < east[i].w; x++)
                                    if (east[i].get(x, y) != east[0].get(x, y)) { differ = true; break; }
                        moves = moves && differ;
                    }
                    // the last pose of a death is not the first one: the body has turned over and lies on the ground line
                    if (st == AN_DEATH && east.size() >= 2) {
                        const CArt last = paintCrawlerArt(kind, sp, 1, AN_DEATH, (int)east.size() - 1);
                        int low = -1;
                        for (int y = 0; y < last.im.h; y++)
                            for (int x = 0; x < last.im.w; x++)
                                if (cA(last.im.get(x, y))) low = std::max(low, y);
                        deathLies = deathLies && low >= last.ay - 1 && low <= last.ay + 2;
                        bool differ = false;
                        for (int y = 0; y < last.im.h && !differ; y++)
                            for (int x = 0; x < last.im.w; x++)
                                if (last.im.get(x, y) != east[0].get(x, y)) { differ = true; break; }
                        deathLies = deathLies && differ;
                    }
                }
            }
    }
    check(checked > 2000 && filled, "every view, state and pose of every crawler form and tier is drawn");
    check(margin, "...and nothing in any of them is cut off by the edge of its picture");
    check(anchors, "...with the foot point inside the picture");
    check(mirrored, "the west view is the east view turned about");
    check(moves, "the poses of a state differ: the animals really move");
    check(deathLies, "a death ends lying on the ground line, turned over");
    // the banks: the common tier of every form at start-up, a rarer tier when the first one spawns
    bool banks = true;
    for (int kind : CRAWLER_KINDS) {
        banks = banks && g.A.crawl[kind] && g.A.crawl[kind]->built[0];
        if (!g.A.crawl[kind]) continue;
        const AnimalClips* kc = crawlerClips(kind);
        for (int v = 0; v < CV_VIEWS; v++)
            for (int st = 0; st < AN_COUNT; st++)
                for (int i = 0; i < kc->poses[st]; i++) banks = banks && g.A.crawl[kind]->s[0][v][st][i].ok();
    }
    check(banks, "the common sprites of every crawler are drawn at start-up");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    V2 spot;
    if (!findOpenSand(g, spot)) {
        check(false, "the desert has an open patch of sand");
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    g.p.pos = spot + V2(300.f, 0.f);
    const int legIdx = 2 * TR_LEGENDARY;
    Animal* lg = g.spawnAnimal(A_RATTLER, spot, 0, TR_LEGENDARY);
    check(lg && g.A.crawl[A_RATTLER]->built[legIdx] && g.A.crawl[A_RATTLER]->s[legIdx][1][AN_ATTACK][0].ok(), "a legendary spawning draws its crawler sprites on demand");
    // what the animal does decides the pose it plays
    g.animals.clear();
    struct Probe { int kind; const char* name; };
    const Probe probes[] = {{A_RATTLER, "rattlesnake"}, {A_MOCCASIN, "moccasin"}, {A_GATOR, "alligator"}, {A_LIZARD, "lizard"}, {A_FROG, "frog"}, {A_SEAL, "seal"}};
    bool mapping = true, played = true;
    for (const Probe& pr : probes) {
        g.animals.clear();
        g.spawnAnimal(pr.kind, spot, 0, TR_COMMON);
        Animal& a = g.animals[0];
        const AnimalClips* kc = crawlerClips(pr.kind);
        auto stateOf = [&](auto setup) {
            a.dead = false; a.hurtT = a.atkT = a.alertT = 0.f; a.vel = V2(); a.st = AS_WANDER; a.air = 0.f;
            setup();
            g.updateAnimalAnim(a, 0.016f);
            return (int)a.anim.state;
        };
        mapping = mapping && stateOf([&] {}) == AN_IDLE;
        mapping = mapping && stateOf([&] { a.vel = V2(ANIMAL[pr.kind].wander * 0.8f + 2.f, 0); }) == AN_WALK;
        mapping = mapping && stateOf([&] { a.st = AS_FLEE; a.vel = V2(ANIMAL[pr.kind].run, 0); }) == AN_RUN;
        mapping = mapping && stateOf([&] { a.atkT = 0.2f; }) == AN_ATTACK;
        mapping = mapping && stateOf([&] { a.hurtT = 0.2f; }) == AN_HURT;
        mapping = mapping && stateOf([&] { a.alertT = 0.2f; }) == AN_ALERT;
        mapping = mapping && stateOf([&] { a.st = AS_REST; }) == AN_REST;
        mapping = mapping && stateOf([&] { a.st = AS_FEED; }) == AN_EAT;
        mapping = mapping && stateOf([&] { a.dead = true; }) == AN_DEATH;
        // a bite: the animal times its attack by the clip, and a hit makes it flinch for the length of its hurt clip
        a.dead = false; a.hurtT = a.atkT = 0.f;
        g.hitAnimal(a, 1.f, V2(1, 0), false, 0);
        played = played && fabsf(a.hurtT - kc->clip[AN_HURT].total()) < 1e-4f && a.anim.state == AN_HURT;
    }
    check(mapping, "idle, walk, run, attack, hurt, alert, rest, eat and death are played for what the crawler is doing");
    check(played, "a hit makes a crawler flinch for the length of its hurt clip");
    g.animals.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
}

// Sounds, hit marks and the hit-pause: the animals' voices, what a bite looks like, and the world stopping for a moment on a strong hit.
void testAnimalFeedback(SelfTest& t) {
    Game& g = t.g;
    auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    printf("animal sounds and hit effects\n");
    // the new sounds: made, audible, not clipped, finite, and different from each other
    Audio au;
    au.synth();
    const int NEW[] = {S_BITE, S_GROWL, S_HISS, S_RATTLE, S_SCREECH, S_SQUEAL, S_ROAR, S_CROAK, S_BARK};
    bool made = true, loud = true, clean = true, distinct = true;
    for (int s : NEW) {
        const auto& b = au.bank[s];
        made = made && b.size() > 1000;
        float peak = 0.f, sum2 = 0.f;
        size_t clip = 0;
        for (float x : b) {
            if (!std::isfinite(x)) clean = false;
            peak = std::max(peak, fabsf(x));
            sum2 += x * x;
            clip += fabsf(x) >= 0.999f;
        }
        const float rms = b.empty() ? 0.f : sqrtf(sum2 / (float)b.size());
        loud = loud && peak > 0.25f && rms > 0.02f;
        clean = clean && peak <= 1.001f && clip < b.size() / 100;
        for (int o : NEW) {
            if (o <= s) continue;
            const auto& c = au.bank[o];
            bool same = b.size() == c.size();
            for (size_t i = 0; same && i < std::min<size_t>(b.size(), 3000); i++) same = b[i] == c[i];
            distinct = distinct && !same;
        }
    }
    check(made, "every new animal sound is made");
    check(loud, "...and is audible (a clear peak and body, not a whisper)");
    check(clean, "...with no clipped or broken samples");
    check(distinct, "...and no two are the same sound");
    // the voices: every animal has a hurt cry and a death cry; every one that attacks has a startle and a bite sound; all values are sane
    bool hurtDeath = true, attackers = true, sane = true;
    for (int k = 0; k < A_COUNT; k++) {
        const AVoice v = animalVoice(k);
        hurtDeath = hurtDeath && v.hurt >= 0 && v.death >= 0;
        if (ANIMAL[k].aggro) attackers = attackers && v.alert >= 0 && v.attack >= 0;
        for (int sfx : {v.alert, v.attack, v.hurt, v.death}) sane = sane && sfx < (int)S_COUNT;
        sane = sane && v.pitch >= 0.5f && v.pitch <= 2.5f && v.vol > 0.f && v.vol <= 1.f;
    }
    check(hurtDeath, "every animal has a hurt cry and a death cry");
    check(attackers, "every animal that attacks has a startle sound and a bite sound");
    check(sane, "all the voices are real sounds at a sensible pitch and loudness");
    const int map0 = g.world.mapId;
    const V2 pos0 = g.p.pos;
    const float hp0 = g.p.hp;
    g.loadMapWorld(B_DESERT);
    g.animals.clear();
    g.interior = -1;
    g.delve = -1;
    g.state = ST_PLAY;
    V2 spot;
    if (!findOpenSand(g, spot)) {
        check(false, "the desert has an open patch of sand");
        g.loadMapWorld(map0);
        g.p.pos = pos0;
        return;
    }
    g.p.dead = false;
    // distance and cooldown: near enough to hear it starts a sound, once; too far, or too soon, does not
    g.spawnAnimal(A_WOLF, spot, 0, TR_COMMON);
    g.p.pos = spot + V2(100.f, 0.f);
    g.animals[0].sfxCd = 0.f;
    const bool near1 = g.animalSfx(g.animals[0], S_GROWL, 0.7f, 1.f);
    const bool soon = g.animalSfx(g.animals[0], S_GROWL, 0.7f, 1.f);
    g.animals[0].sfxCd = 0.f;
    g.p.pos = spot + V2(900.f, 0.f);
    const bool far1 = g.animalSfx(g.animals[0], S_GROWL, 0.7f, 1.f);
    g.p.pos = spot + V2(100.f, 0.f);
    g.animals[0].sfxCd = 0.f;
    const bool none = g.animalSfx(g.animals[0], -1, 0.7f, 1.f);
    g.animals[0].sfxCd = 0.5f;
    for (int i = 0; i < 20; i++) g.updateAnimals(0.02f);
    check(near1 && !soon && !far1 && !none, "an animal's sound is heard near, not twice at once, not from far off, and not at all when it has none");
    check(g.animals[0].sfxCd < 0.2f, "its sound cooldown runs down");
    // what a bite looks like: claws, fangs, jaws and a ram's blow each leave their own mark; nothing for a creature without one
    struct Mark { int kind; size_t atLeast; const char* name; };
    const Mark marks[] = {{A_PANTHER, 30, "claws leave three streaks"}, {A_POLARBEAR, 30, "a bear's blow leaves claw streaks"}, {A_RATTLER, 6, "a snakebite leaves two punctures"},
                          {A_GATOR, 12, "a gator's jaws leave a chomp"}, {A_BOAR, 30, "a boar's charge leaves an impact star"}};
    bool markOk = true;
    for (const Mark& m : marks) {
        g.parts.clear();
        g.biteFx(g.p.pos, V2(1, 0), m.kind);
        markOk = markOk && g.parts.size() >= m.atLeast;
    }
    g.parts.clear();
    g.biteFx(g.p.pos, V2(1, 0), A_RABBIT);
    g.biteFx(g.p.pos, V2(1, 0), -1);
    check(markOk, "each kind of animal leaves its own mark where it bites: claws, fangs, jaws, a ram's blow");
    check(g.parts.empty(), "...and a creature with no such mark leaves none");
    // a bite that lands carries the mark; a blow with no animal behind it does not
    g.p.invuln = 0.f; g.p.hp = g.p.maxhp; g.parts.clear();
    g.hurtPlayer(3.f, spot, A_PANTHER);
    const size_t withMark = g.parts.size();
    g.p.invuln = 0.f; g.p.hp = g.p.maxhp; g.parts.clear();
    g.hurtPlayer(3.f, spot, -1);
    check(withMark > g.parts.size() + 20, "a bite that lands shows its mark on the hunter (blood alone for a blow with no animal behind it)");
    // the hit-pause: a crit stops the world a moment, a kill longer, and while it lasts time all but stands still
    g.hitStop = 0.f;
    g.animals.clear();
    g.spawnAnimal(A_WOLF, spot, 0, TR_COMMON);
    g.animals[0].hp = g.animals[0].maxhp = 1000;
    g.hitAnimal(g.animals[0], 5.f, V2(1, 0), false, 0);
    const float plainHit = g.hitStop;
    g.hitAnimal(g.animals[0], 5.f, V2(1, 0), true, 0);
    const float critHit = g.hitStop;
    g.hitStop = 0.f;
    g.animals[0].hp = 1;
    g.killAnimal(g.animals[0], true);
    const float killStop = g.hitStop;
    check(plainHit == 0.f && critHit >= 0.05f && killStop >= 0.08f, "a crit stops the world for a moment, a kill for longer, an ordinary hit not at all");
    g.animals.clear();
    g.p.pos = spot;
    g.state = ST_PLAY;
    g.hitStop = 0.f;
    const float d0 = g.dayT;
    g.update(0.05f);
    const float normalStep = g.dayT - d0;
    g.hitStop = 0.2f;
    const float d1 = g.dayT;
    g.update(0.05f);
    const float slowStep = g.dayT - d1;
    check(normalStep > 0.f && slowStep < normalStep * 0.2f && g.hitStop < 0.16f && g.hitStop > 0.1f, "while the pause lasts time all but stops, and the pause itself runs out at the real pace");
    g.hitStop = 0.f;
    g.animals.clear();
    g.parts.clear();
    g.loadMapWorld(map0);
    g.p.pos = pos0;
    g.p.hp = hp0;
}
