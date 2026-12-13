// delve.hpp - the generators of the Abandoned Mine (mountain biome) and the four levels of the Frozen Dungeon (snow biome).
//
// A "delve" is an instance map in the same tile / solid / props / nodes arrays as every other map (like a town interior), entered from a
// gate on the overworld and left again by the same way. `World::mapId` is DELVE_MAP0 + the DelveId while inside. A generator carves rooms and
// corridors into the rock (deterministic: the same seed always gives the same mine), then dresses them: timbers, rails, carts, torches,
// crystals, statues, pillars, ore deposits, chests, traps, and the spawn list for monsters (DSpawn). The game (delve.cpp) turns the
// spawn list into live monsters; difficulty grows with `depth` (0 at the entrance .. 1 at the deepest part).
//
// The Frozen Dungeon is built from rectangular halls (layout()). The Abandoned Mine, and the mine-like floors of the Endless Depths, use the
// cave layout (caveLayout()): organic caverns, dug galleries near the entrance that turn into natural passages deeper, ore veins, themed
// caverns (miners' camp, crystal grotto, spider lair, hidden nook) and creatures along the passages. Every solid thing placed in a cavern is
// checked so that it can never wall anything in.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <queue>
#include <vector>
#include "delve/endless.hpp"

enum DelveId { DV_MINE, DV_FROST0, DV_FROST1, DV_FROST2, DV_FROST3, DV_ENDLESS, DV_COUNT };
constexpr int DELVE_MAP0 = B_COUNT + 8;  // keep clear of the town interiors (B_COUNT + BuildingKind)
inline bool delveIsFrost(int id) { return id >= DV_FROST0 && id <= DV_FROST3; }
inline const char* const DELVE_NAME[DV_COUNT] = {"ABANDONED MINE", "FROZEN ENTRANCE", "FROZEN HALLS", "ANCIENT CRYPT", "FROZEN THRONE", "ENDLESS DEPTHS"};

enum TrapKind { TR_SPIKE, TR_VENT };
constexpr int DELVE_BOSS_CHEST = 31;  // chest id of the king's treasure (appears once he has fallen)

inline void World::generateDelve(int id) {
    if (id < 0 || id >= DV_COUNT) id = 0;
    mapId = DELVE_MAP0 + id;
    // the Endless Depths borrow the mine's look and the dungeon's levels: even tiers are mine-like, odd tiers icy, every tenth floor is the throne hall
    const bool endless = id == DV_ENDLESS;
    const int eFloor = endlessFloor, eTier = endlessTier(eFloor), eDep = 0;
    const bool eBoss = endless && endlessBossFloor(eFloor);
    const float edep = endless ? endlessDepth(eFloor) : 0.f;
    (void)eDep;
    // The Endless Depths are one sunken desert ruin on every floor: built from halls and corridors like the dungeon (so `frost` is true here, which
    // only says "architecture"; the art is sandstone, see sprites_ruins.hpp). Traps join from the second tier on; floor 10, 20 ... is the warden's hall.
    const bool frost = endless ? true : delveIsFrost(id);
    const int lvl = endless ? (eBoss ? 3 : (eTier >= 1 ? 1 : 0)) : id - DV_FROST0;  // 0..3 for the dungeon
    props.clear();
    decor.clear();
    nodes.clear();
    landmarks.clear();
    lanterns.clear();
    npcs.clear();
    stations.clear();
    dsp.clear();
    lights.clear();
    memset(solid, 0, sizeof(solid));
    memset(biome, (frost && !endless) ? B_SNOW : B_MOUNTAIN, sizeof(biome));
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++) tile[y][x] = T_VOID;
    const V2 away(-99999, -99999);
    village = hut = door = keeper = fire = questGiver = away;
    gate = stairsDn = stairsUp = bossPos = bossDoor = V2(-1, -1);
    Rng r(WORLD_SEED * 131u + 977u + (uint32_t)id * 7919u + (endless ? (uint32_t)eFloor * 104729u : 0u));

    static bool open[MH][MW], corr[MH][MW], railc[MH][MW], busy[MH][MW];  // static: too big for the stack
    memset(open, 0, sizeof(open));
    memset(corr, 0, sizeof(corr));
    memset(railc, 0, sizeof(railc));
    memset(busy, 0, sizeof(busy));
    static uint8_t rid[MH][MW], dmap[MH][MW];  // the mine's caverns: the room a tile belongs to (index + 1, 0 = none) and how deep it lies (0..255)
    memset(rid, 0, sizeof(rid));
    memset(dmap, 0, sizeof(dmap));

    struct Room {
        int x, y, w, h;
        float depth = 0;
        int kind = 0;  // 0 normal, 1 start, 2 end, 3 treasure, 4 locked treasure
        int cx() const { return x + w / 2; }
        int cy() const { return y + h / 2; }
    };
    std::vector<Room> rooms;
    struct Leg {  // a straight corridor piece, remembered for beams and rails
        int x0, y0, x1, y1;
        bool vertical;
    };
    std::vector<Leg> legs;
    auto carve = [&](int x0, int y0, int x1, int y1, bool isCorr) {
        for (int y = std::max(4, y0); y <= std::min(MH - 5, y1); y++)
            for (int x = std::max(4, x0); x <= std::min(MW - 5, x1); x++) {
                open[y][x] = true;
                if (isCorr) corr[y][x] = true;
            }
    };
    auto roomAt = [&](const Room& R) { carve(R.x, R.y, R.x + R.w - 1, R.y + R.h - 1, false); };
    // a corridor `cw` tiles wide between two room centres: horizontal first, then vertical
    auto connect = [&](const Room& A, const Room& B, int cw) {
        const int h0 = cw / 2, h1 = cw - 1 - cw / 2;
        const int ax = A.cx(), ay = A.cy(), bx = B.cx(), by = B.cy();
        carve(std::min(ax, bx), ay - h0, std::max(ax, bx), ay + h1, true);
        carve(bx - h0, std::min(ay, by), bx + h1, std::max(ay, by), true);
        legs.push_back({std::min(ax, bx), ay, std::max(ax, bx), ay, false});
        legs.push_back({bx, std::min(ay, by), bx, std::max(ay, by), true});
    };
    // random room-and-corridor layout; room 0 is the entrance at the left, the last room the deepest
    auto layout = [&](int want, int wMin, int wMax, int hMin, int hMax, int cw, int extra) {
        rooms.push_back({8, 76 - hMax / 2, wMax - 2, hMax - 1, 0, 1});
        for (int tries = 0; tries < 900 && (int)rooms.size() < want; tries++) {
            Room R;
            R.w = r.irange(wMin, wMax);
            R.h = r.irange(hMin, hMax);
            R.x = r.irange(8, MW - 8 - R.w);
            R.y = r.irange(8, MH - 8 - R.h);
            bool ok = true;
            for (auto& o : rooms)
                if (R.x < o.x + o.w + 4 && R.x + R.w + 4 > o.x && R.y < o.y + o.h + 4 && R.y + R.h + 4 > o.y) { ok = false; break; }
            if (ok) rooms.push_back(R);
        }
        // Prim: each room joins its nearest room that is already in the tree
        std::vector<int> inTree{0};
        std::vector<std::pair<int, int>> edges;
        std::vector<bool> done(rooms.size(), false);
        done[0] = true;
        while (inTree.size() < rooms.size()) {
            int bi = -1, bj = -1, bd = 1 << 30;
            for (int i : inTree)
                for (size_t j = 0; j < rooms.size(); j++) {
                    if (done[j]) continue;
                    const int d = abs(rooms[i].cx() - rooms[j].cx()) + abs(rooms[i].cy() - rooms[j].cy());
                    if (d < bd) bd = d, bi = i, bj = (int)j;
                }
            done[bj] = true;
            inTree.push_back(bj);
            edges.push_back({bi, bj});
        }
        for (int k = 0; k < extra && rooms.size() > 3; k++) {  // a few loops, so the place is not one long tube
            const int a = r.irange(0, (int)rooms.size() - 1), b = r.irange(0, (int)rooms.size() - 1);
            if (a != b && abs(rooms[a].cx() - rooms[b].cx()) + abs(rooms[a].cy() - rooms[b].cy()) < 90) edges.push_back({a, b});
        }
        for (auto& R : rooms) roomAt(R);
        for (auto& e : edges) connect(rooms[e.first], rooms[e.second], cw);
        // depth = walking distance from the entrance (over the room graph), 0..1; the deepest room is the end
        std::vector<float> dist(rooms.size(), 1e9f);
        dist[0] = 0;
        for (int pass = 0; pass < (int)rooms.size(); pass++)
            for (auto& e : edges) {
                const float d = (float)(abs(rooms[e.first].cx() - rooms[e.second].cx()) + abs(rooms[e.first].cy() - rooms[e.second].cy()));
                if (dist[e.first] + d < dist[e.second]) dist[e.second] = dist[e.first] + d;
                if (dist[e.second] + d < dist[e.first]) dist[e.first] = dist[e.second] + d;
            }
        float mx = 1;
        int deep = 0;
        for (size_t i = 0; i < rooms.size(); i++)
            if (dist[i] > mx) mx = dist[i], deep = (int)i;
        for (size_t i = 0; i < rooms.size(); i++) rooms[i].depth = std::min(1.f, dist[i] / mx);
        if (deep > 0) rooms[deep].kind = 2;
    };

    // ---------------------------------------------------------------- the cave layout (the Abandoned Mine, and the mine-like Endless floors)
    // Not a grid of boxes: the rooms are caverns (ovals with lobes, bitten by noise) and the ways between them are of two kinds. Near the
    // entrance they are galleries the miners dug (straight three-wide legs with a few bends: timber frames and the mine track); deeper they
    // are natural passages (a wandering tube of changing width). Roughening only ever ADDS rock-free tiles, so a gallery stays three wide
    // and every cavern keeps a solid core; a final opening pass removes anything thinner than three tiles from the caverns themselves.
    std::vector<int> theme;     // per room: 0 plain, 1 miners' camp, 2 crystal grotto, 3 spider lair, 4 hidden nook (a chest and an ore vein)
    std::vector<int> roomArea;  // per room: the open tiles that belong to it (a cavern is not its box)
    struct Tun {
        int a = 0, b = 0;                       // the two rooms it joins
        bool timbered = false, rail = false;    // a dug gallery (timber frames) / carries the mine track
        int leg0 = 0, leg1 = 0;                 // its legs in `legs` (dug galleries only)
        std::vector<std::pair<int, int>> path;  // its centre line from room a to room b
    };
    std::vector<Tun> tuns;
    int railEnd = -1;  // the cavern where the mine track stops
    auto caveLayout = [&]() {
        auto inb = [&](int x, int y) { return x >= 6 && y >= 6 && x < MW - 6 && y < MH - 6; };
        auto setOpen = [&](int x, int y, bool isCorr) {
            if (!inb(x, y)) return;
            open[y][x] = true;
            if (isCorr) corr[y][x] = true;
        };
        auto disk = [&](int cx, int cy, float rad) {
            const int ir = (int)ceilf(rad);
            for (int dy = -ir; dy <= ir; dy++)
                for (int dx = -ir; dx <= ir; dx++)
                    if ((float)(dx * dx + dy * dy) <= rad * rad) setOpen(cx + dx, cy + dy, true);
        };
        // ---- 1. where the caverns are: boxes at least five tiles apart. Room 0 is the entrance chamber on the west edge (its doorway row is 76: 70 + 13 / 2).
        rooms.push_back({8, 70, 16, 13, 0, 1});
        auto tryRoom = [&](int wMin, int wMax, int hMin, int hMax) {
            Room R;
            R.w = r.irange(wMin, wMax);
            R.h = r.irange(hMin, hMax);
            R.x = r.irange(8, MW - 8 - R.w);
            R.y = r.irange(8, MH - 8 - R.h);
            for (auto& o : rooms)
                if (R.x < o.x + o.w + 5 && R.x + R.w + 5 > o.x && R.y < o.y + o.h + 5 && R.y + R.h + 5 > o.y) return;
            rooms.push_back(R);
        };
        for (int tries = 0; tries < 5000 && (int)rooms.size() < 22; tries++) {
            const float k = r.f();
            if (k < 0.22f) tryRoom(7, 9, 6, 8);            // a nook
            else if (k < 0.80f) tryRoom(10, 17, 8, 13);    // a cavern
            else tryRoom(18, 26, 12, 17);                  // a great cavern
        }
        for (int tries = 0; tries < 4000 && (int)rooms.size() < 10; tries++) tryRoom(7, 12, 6, 9);  // (a crowded draw: settle for small ones)
        const int NR = (int)rooms.size();  // at most 22: the chest bit mask has room for 31 ids
        theme.assign(NR, 0);
        roomArea.assign(NR, 0);
        std::vector<int> preArea(NR, 0);

        // ---- 2. shape every cavern inside its box
        for (int ri = 0; ri < NR; ri++) {
            const Room& R = rooms[ri];
            const int RW = R.w, RH = R.h;
            std::vector<char> m((size_t)RW * RH, 0), t((size_t)RW * RH, 0), o2((size_t)RW * RH, 0), keep((size_t)RW * RH, 0);
            auto g = [&](const std::vector<char>& v, int x, int y) { return x >= 0 && y >= 0 && x < RW && y < RH && v[(size_t)y * RW + x] != 0; };
            struct Oval { float cx, cy, rx, ry; };
            std::vector<Oval> ov;
            ov.push_back({RW * r.range(0.46f, 0.54f), RH * r.range(0.46f, 0.54f), RW * r.range(0.34f, 0.44f), RH * r.range(0.34f, 0.44f)});
            const Oval body = ov[0];
            const int nl = RW * RH > 100 ? r.irange(2, 4) : r.irange(0, 1);
            for (int i = 0; i < nl; i++)
                ov.push_back({body.cx + r.range(-0.24f, 0.24f) * RW, body.cy + r.range(-0.24f, 0.24f) * RH, RW * r.range(0.18f, 0.30f), RH * r.range(0.18f, 0.30f)});
            const uint32_t ns = r.next();
            const float nox = (float)(ns & 255), noy = (float)((ns >> 8) & 255);
            for (int y = 1; y < RH - 1; y++)
                for (int x = 1; x < RW - 1; x++) {
                    float d = 1e9f;
                    for (const Oval& o : ov) {
                        const float ddx = (x + 0.5f - o.cx) / o.rx, ddy = (y + 0.5f - o.cy) / o.ry;
                        d = std::min(d, ddx * ddx + ddy * ddy);
                    }
                    const float n = fbm((R.x + x) * 0.21f + nox, (R.y + y) * 0.21f + noy, ns);
                    if (d + (0.5f - n) * 0.9f < 1.0f) m[(size_t)y * RW + x] = 1;
                }
            // a solid core around the middle: the stairs, the camp and every tunnel mouth lie on open ground
            const int ex = std::max(1, (int)(RW * 0.2f)), ey = std::max(1, (int)(RH * 0.2f));
            auto inCore = [&](int x, int y) { return abs(x - RW / 2) <= ex && abs(y - RH / 2) <= ey; };
            for (int y = 1; y < RH - 1; y++) for (int x = 1; x < RW - 1; x++) if (inCore(x, y)) m[(size_t)y * RW + x] = 1;
            // opening (erode, then dilate, by one tile): no cavern keeps a neck thinner than three tiles that a deposit or a prop could plug
            for (int y = 0; y < RH; y++)
                for (int x = 0; x < RW; x++) {
                    bool all = true;
                    for (int dy = -1; dy <= 1 && all; dy++) for (int dx = -1; dx <= 1; dx++) if (!g(m, x + dx, y + dy)) { all = false; break; }
                    t[(size_t)y * RW + x] = all;
                }
            for (int y = 0; y < RH; y++)
                for (int x = 0; x < RW; x++) {
                    bool any = false;
                    for (int dy = -1; dy <= 1 && !any; dy++) for (int dx = -1; dx <= 1; dx++) if (g(t, x + dx, y + dy)) { any = true; break; }
                    o2[(size_t)y * RW + x] = any || inCore(x, y);
                }
            // only the part joined to the middle is the cavern
            std::vector<int> st{(RH / 2) * RW + RW / 2};
            keep[st[0]] = 1;
            while (!st.empty()) {
                const int c = st.back();
                st.pop_back();
                const int x = c % RW, y = c / RW;
                static const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; k++) {
                    const int nx = x + DX[k], ny = y + DY[k];
                    if (g(o2, nx, ny) && !keep[(size_t)ny * RW + nx]) { keep[(size_t)ny * RW + nx] = 1; st.push_back(ny * RW + nx); }
                }
            }
            for (int y = 0; y < RH; y++)
                for (int x = 0; x < RW; x++)
                    if (keep[(size_t)y * RW + x]) { open[R.y + y][R.x + x] = true; rid[R.y + y][R.x + x] = (uint8_t)(ri + 1); preArea[ri]++; }
            if (ri == 0)  // the entrance chamber: a clean rectangle round the doorway and the arrival, whatever the noise did
                for (int yy = R.cy() - 3; yy <= R.cy() + 3; yy++)
                    for (int xx = R.x; xx <= R.x + 5; xx++) { open[yy][xx] = true; rid[yy][xx] = 1; }
        }

        // ---- 3. who is joined to whom: each cavern to the nearest one already in the tree, then a few extra loops
        auto manh = [&](int i, int j) { return abs(rooms[i].cx() - rooms[j].cx()) + abs(rooms[i].cy() - rooms[j].cy()); };
        std::vector<std::pair<int, int>> edges;
        std::vector<int> parent(NR, -1);
        {
            std::vector<char> done(NR, 0);
            std::vector<int> inTree{0};
            done[0] = 1;
            while ((int)inTree.size() < NR) {
                int bi = -1, bj = -1, bd = 1 << 30;
                for (int i : inTree)
                    for (int j = 0; j < NR; j++) {
                        if (done[j]) continue;
                        const int d = manh(i, j);
                        if (d < bd) { bd = d; bi = i; bj = j; }
                    }
                done[bj] = 1;
                inTree.push_back(bj);
                edges.push_back({bi, bj});
                parent[bj] = bi;
            }
        }
        const int nTree = (int)edges.size();
        {
            const int wantLoops = 3 + NR / 6;
            int added = 0;
            for (int tries = 0; tries < 400 && added < wantLoops; tries++) {
                const int a = r.irange(0, NR - 1), b = r.irange(0, NR - 1);
                if (a == b || manh(a, b) >= 100) continue;
                bool dup = false;
                for (auto& e : edges) if ((e.first == a && e.second == b) || (e.first == b && e.second == a)) dup = true;
                if (dup) continue;
                edges.push_back({a, b});
                added++;
            }
        }
        // walking distance from the entrance -> depth
        std::vector<float> dist(NR, 1e9f);
        dist[0] = 0;
        for (int pass = 0; pass < NR; pass++)
            for (auto& e : edges) {
                const float d = (float)manh(e.first, e.second);
                if (dist[e.first] + d < dist[e.second]) dist[e.second] = dist[e.first] + d;
                if (dist[e.second] + d < dist[e.first]) dist[e.first] = dist[e.second] + d;
            }
        float mx = 1;
        for (int i = 0; i < NR; i++) mx = std::max(mx, dist[i]);
        for (int i = 0; i < NR; i++) rooms[i].depth = std::min(1.f, dist[i] / mx);
        std::vector<int> deg(NR, 0);
        for (auto& e : edges) { deg[e.first]++; deg[e.second]++; }

        // ---- 4. the passages
        // a dug gallery: three wide, straight legs with two to four bends (the legs are remembered for timber frames and the track)
        auto dig = [&](Tun& T) {
            const Room &A = rooms[T.a], &B = rooms[T.b];
            int x = A.cx(), y = A.cy();
            const int bx = B.cx(), by = B.cy();
            const int n = 2 + (r.chance(0.5f) ? 1 : 0) + (r.chance(0.3f) ? 1 : 0);
            bool horiz = r.chance(0.5f);
            T.leg0 = (int)legs.size();
            T.path.push_back({x, y});
            for (int i = 0; i < n; i++) {
                const bool lastOfKind = i + 2 > n - 1;  // no later leg runs the same way: this one must arrive
                int nx = x, ny = y;
                if (horiz) {
                    nx = lastOfKind ? bx : (int)(x + (bx - x) * r.range(0.25f, 0.75f)) + r.irange(-6, 6);
                    nx = std::max(10, std::min(MW - 11, nx));
                } else {
                    ny = lastOfKind ? by : (int)(y + (by - y) * r.range(0.25f, 0.75f)) + r.irange(-6, 6);
                    ny = std::max(10, std::min(MH - 11, ny));
                }
                if (nx != x || ny != y) {
                    if (horiz) {
                        carve(std::min(x, nx) - 1, y - 1, std::max(x, nx) + 1, y + 1, true);
                        legs.push_back({std::min(x, nx), y, std::max(x, nx), y, false});
                        for (int s = x; s != nx; s += nx > x ? 1 : -1) T.path.push_back({s + (nx > x ? 1 : -1), y});
                    } else {
                        carve(x - 1, std::min(y, ny) - 1, x + 1, std::max(y, ny) + 1, true);
                        legs.push_back({x, std::min(y, ny), x, std::max(y, ny), true});
                        for (int s = y; s != ny; s += ny > y ? 1 : -1) T.path.push_back({x, s + (ny > y ? 1 : -1)});
                    }
                }
                x = nx;
                y = ny;
                horiz = !horiz;
            }
            T.leg1 = (int)legs.size();
        };
        // a natural passage: a wanderer heads for the far cavern in runs, now and then veering aside; its bore swells and shrinks (3 to 5 wide)
        auto wander = [&](Tun& T) {
            int x = rooms[T.a].cx(), y = rooms[T.a].cy();
            const int bx = rooms[T.b].cx(), by = rooms[T.b].cy();
            const uint32_t ns = r.next();
            int dirx = 0, diry = 0, run = 0;
            const int maxSteps = 6 * (abs(bx - x) + abs(by - y)) + 400;
            for (int step = 0; step < maxSteps; step++) {
                disk(x, y, 1.5f + 0.75f * vnoise(step * 0.07f, 3.3f, ns));
                T.path.push_back({x, y});
                if (x == bx && y == by) break;
                if (run <= 0) {
                    const int rx = bx - x, ry = by - y;
                    if (step > 3 && r.chance(0.26f)) {  // veer aside for a few steps
                        const bool alongX = r.chance(0.5f);
                        dirx = alongX ? (r.chance(0.5f) ? 1 : -1) : 0;
                        diry = alongX ? 0 : (r.chance(0.5f) ? 1 : -1);
                        run = r.irange(2, 7);
                    } else {  // head for the target, mostly along the longer way
                        bool useX = abs(rx) >= abs(ry);
                        if (rx != 0 && ry != 0 && r.chance(0.3f)) useX = !useX;
                        if (rx == 0) useX = false;
                        if (ry == 0) useX = true;
                        dirx = useX ? (rx > 0 ? 1 : -1) : 0;
                        diry = useX ? 0 : (ry > 0 ? 1 : -1);
                        run = r.irange(2, 9);
                    }
                }
                run--;
                const int nx = x + dirx, ny = y + diry;
                if (nx < 10 || nx > MW - 11 || ny < 10 || ny > MH - 11) { run = 0; continue; }  // would leave the map: choose again
                x = nx;
                y = ny;
                if ((dirx && x == bx) || (diry && y == by)) run = 0;  // never run past the target's row or column
            }
            while (x != bx) { x += bx > x ? 1 : -1; disk(x, y, 1.6f); T.path.push_back({x, y}); }  // (if the walk gave up: straight in)
            while (y != by) { y += by > y ? 1 : -1; disk(x, y, 1.6f); T.path.push_back({x, y}); }
        };
        for (size_t k = 0; k < edges.size(); k++) {
            Tun T;
            T.a = edges[k].first;
            T.b = edges[k].second;
            const bool isLoop = (int)k >= nTree;
            const bool nookEnd = preArea[T.a] < 48 || preArea[T.b] < 48;
            const bool atEntrance = T.a == 0 || T.b == 0;
            T.timbered = atEntrance || (!isLoop && !nookEnd && (rooms[T.a].depth + rooms[T.b].depth) * 0.5f < 0.42f);
            if (T.timbered) dig(T);
            else wander(T);
            tuns.push_back(T);
        }

        // ---- 5. roughen the walls: noise opens coherent bites along every edge, then thin walls and notches are filled (nothing is ever closed)
        {
            const uint32_t ns = r.next();
            const int xMin = std::max(8, rooms[0].x + 3);  // the entrance's west wall stays straight
            std::vector<std::pair<int, int>> add;
            for (int y = 8; y < MH - 8; y++)
                for (int x = xMin; x < MW - 8; x++) {
                    if (open[y][x] || !(open[y - 1][x] || open[y + 1][x] || open[y][x - 1] || open[y][x + 1])) continue;
                    if (fbm(x * 0.33f, y * 0.33f, ns) > 0.62f) add.push_back({x, y});
                }
            for (auto& a : add) open[a.second][a.first] = true;
            for (int pass = 0; pass < 2; pass++) {
                add.clear();
                for (int y = 8; y < MH - 8; y++)
                    for (int x = xMin; x < MW - 8; x++) {
                        if (open[y][x]) continue;
                        int n8 = 0;
                        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) n8 += open[y + dy][x + dx];
                        const bool thin = (open[y][x - 1] && open[y][x + 1]) || (open[y - 1][x] && open[y + 1][x]);
                        if (n8 >= 5 || thin) add.push_back({x, y});
                    }
                for (auto& a : add) open[a.second][a.first] = true;
            }
        }
        // a cavern keeps what the roughening added around it
        for (int ri = 0; ri < NR; ri++) {
            const Room& R = rooms[ri];
            for (int y = std::max(0, R.y - 2); y < std::min(MH, R.y + R.h + 2); y++)
                for (int x = std::max(0, R.x - 2); x < std::min(MW, R.x + R.w + 2); x++)
                    if (open[y][x] && !rid[y][x] && !corr[y][x]) rid[y][x] = (uint8_t)(ri + 1);
        }
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (rid[y][x] && open[y][x]) roomArea[rid[y][x] - 1]++;
        // "corridor" means the passages OUTSIDE the caverns: their mouths keep things away from a cavern's edge (a wanderer paints half a cavern
        // while it looks for the way out; that must not count)
        for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (rid[y][x]) corr[y][x] = false;

        // ---- 6. how deep every open tile lies (torches thin out and the dark deepens as the passages turn natural)
        {
            std::vector<char> seen((size_t)MW * MH, 0);
            std::vector<int> q;
            auto label = [&](int x, int y, float depth) {
                if (!inb(x, y) || !open[y][x] || seen[(size_t)y * MW + x]) return;
                seen[(size_t)y * MW + x] = 1;
                dmap[y][x] = (uint8_t)std::max(0, std::min(255, (int)(depth * 255.f)));
                q.push_back(y * MW + x);
            };
            for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (rid[y][x]) label(x, y, rooms[rid[y][x] - 1].depth);
            for (const Tun& T : tuns) {
                const int n = (int)T.path.size();
                for (int i = 0; i < n; i++)
                    label(T.path[i].first, T.path[i].second, rooms[T.a].depth + (rooms[T.b].depth - rooms[T.a].depth) * (n > 1 ? i / (float)(n - 1) : 0.f));
            }
            for (size_t h = 0; h < q.size(); h++) {
                const int x = q[h] % MW, y = q[h] / MW;
                static const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; k++) {
                    const int nx = x + DX[k], ny = y + DY[k];
                    if (!inb(nx, ny) || !open[ny][nx] || seen[(size_t)ny * MW + nx]) continue;
                    seen[(size_t)ny * MW + nx] = 1;
                    dmap[ny][nx] = dmap[y][x];
                    q.push_back(ny * MW + nx);
                }
            }
        }

        // ---- 7. the far end, and the character of some caverns
        int deep = 0;
        float bestD = -1.f;
        for (int i = 1; i < NR; i++) if (roomArea[i] >= 70 && dist[i] > bestD) { bestD = dist[i]; deep = i; }  // the farthest real cavern
        if (deep == 0) for (int i = 1; i < NR; i++) if (dist[i] > bestD) { bestD = dist[i]; deep = i; }
        rooms[deep].kind = 2;
        std::vector<int> order;  // every other room, shallow to deep
        for (int i = 1; i < NR; i++) if (i != deep) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return dist[a] < dist[b]; });
        for (int i : order) if (preArea[i] < 48 && deg[i] == 1 && rooms[i].depth > 0.12f) theme[i] = 4;           // a dead-end nook: hidden treasure
        for (int i : order) if (theme[i] == 0 && roomArea[i] >= 70) { theme[i] = 1; break; }                      // the first real cavern: the miners' camp
        {
            std::vector<int> big;
            for (int i : order) if (theme[i] == 0 && rooms[i].depth > 0.5f && roomArea[i] >= 90) big.push_back(i);
            std::sort(big.begin(), big.end(), [&](int a, int b) { return roomArea[a] > roomArea[b]; });
            for (size_t k = 0; k < big.size() && k < 2; k++) theme[big[k]] = 2;                                     // the biggest deep caverns: crystal grottoes
            int lairs = 0;
            for (int i : order) if (theme[i] == 0 && rooms[i].depth > 0.2f && rooms[i].depth < 0.85f && lairs < 2 && r.chance(0.5f)) { theme[i] = 3; lairs++; }  // spider lairs
        }

        // ---- 8. the mine track: from the doorway through the dug galleries to the farthest cavern they reach
        {
            std::vector<char> dug(NR, 0);
            dug[0] = 1;
            for (bool grew = true; grew;) {
                grew = false;
                for (int k = 0; k < nTree; k++) if (tuns[k].timbered && dug[tuns[k].a] && !dug[tuns[k].b]) { dug[tuns[k].b] = 1; grew = true; }
            }
            railEnd = 0;
            float far = -1.f;
            for (int i = 1; i < NR; i++) if (dug[i] && dist[i] > far) { far = dist[i]; railEnd = i; }
            for (int i = railEnd; i != 0; i = parent[i])
                for (int k = 0; k < nTree; k++) if (edges[k].second == i) tuns[k].rail = true;
        }
    };

    // the Endless Depths' floors: a sunken complex of halls on a loose grid of cells (five columns by four rows, a hall in most of them), each joined to
    // its neighbours: short passages, loops and several ways to the far end (the random scatter of layout() made one very long tube)
    auto ruinLayout = [&]() {
        const int COLS = 5, ROWS = 4, CW = (MW - 16) / COLS, CH = (MH - 16) / ROWS;  // cells of 44 x 38 tiles
        rooms.push_back({8, 70, 15, 11, 0, 1});  // the entrance chamber, as in layout(): west edge, doorway row 75, in the cell (0, 1)
        std::vector<int> cell(COLS * ROWS, -1);
        cell[1 * COLS + 0] = 0;
        auto makeRoom = [&](int c, int rr) {
            const bool great = r.chance(0.16f);  // now and then a great hall
            Room R;
            R.w = great ? r.irange(24, 34) : r.irange(10, 22);
            R.h = great ? r.irange(14, 22) : r.irange(8, 15);
            R.x = 8 + c * CW + 4 + r.irange(0, CW - 8 - R.w);
            R.y = 8 + rr * CH + 4 + r.irange(0, CH - 8 - R.h);
            cell[rr * COLS + c] = (int)rooms.size();
            rooms.push_back(R);
        };
        for (int rr = 0; rr < ROWS; rr++)
            for (int c = 0; c < COLS; c++)
                if (cell[rr * COLS + c] < 0 && r.chance(0.78f)) makeRoom(c, rr);
        for (int rr = 0; rr < ROWS && rooms.size() < 9; rr++)  // (a thin draw: fill in cells until there is something to explore)
            for (int c = 0; c < COLS && rooms.size() < 9; c++)
                if (cell[rr * COLS + c] < 0) makeRoom(c, rr);
        const int NR = (int)rooms.size();  // at most 20 rooms: chest ids are room numbers and the bit mask holds 31
        // neighbouring halls may be joined: a random spanning tree first, then about a third of the other pairs as loops
        std::vector<std::pair<int, int>> cand, edges;
        for (int rr = 0; rr < ROWS; rr++)
            for (int c = 0; c < COLS; c++) {
                const int a = cell[rr * COLS + c];
                if (a < 0) continue;
                if (c + 1 < COLS && cell[rr * COLS + c + 1] >= 0) cand.push_back({a, cell[rr * COLS + c + 1]});
                if (rr + 1 < ROWS && cell[(rr + 1) * COLS + c] >= 0) cand.push_back({a, cell[(rr + 1) * COLS + c]});
            }
        for (int i = (int)cand.size() - 1; i > 0; i--) std::swap(cand[i], cand[r.irange(0, i)]);
        std::vector<int> comp(NR);
        for (int i = 0; i < NR; i++) comp[i] = i;
        auto findc = [&](int x) { while (comp[x] != x) x = comp[x] = comp[comp[x]]; return x; };
        for (auto& e : cand) {
            const int a = findc(e.first), b = findc(e.second);
            if (a != b) { comp[a] = b; edges.push_back(e); }
            else if (r.chance(0.35f)) edges.push_back(e);
        }
        for (;;) {  // halls with no neighbour in a cell next to them: join the closest pair of separate groups
            int bi = -1, bj = -1, bd = 1 << 30;
            for (int i = 0; i < NR; i++)
                for (int j = i + 1; j < NR; j++) {
                    if (findc(i) == findc(j)) continue;
                    const int d = abs(rooms[i].cx() - rooms[j].cx()) + abs(rooms[i].cy() - rooms[j].cy());
                    if (d < bd) { bd = d; bi = i; bj = j; }
                }
            if (bi < 0) break;
            comp[findc(bi)] = findc(bj);
            edges.push_back({bi, bj});
        }
        for (auto& R : rooms) roomAt(R);
        for (auto& e : edges) connect(rooms[e.first], rooms[e.second], 3);
        // depth = walking distance from the entrance over the graph; the farthest hall is the end
        std::vector<float> dist(NR, 1e9f);
        dist[0] = 0;
        for (int pass = 0; pass < NR; pass++)
            for (auto& e : edges) {
                const float d = (float)(abs(rooms[e.first].cx() - rooms[e.second].cx()) + abs(rooms[e.first].cy() - rooms[e.second].cy()));
                if (dist[e.first] + d < dist[e.second]) dist[e.second] = dist[e.first] + d;
                if (dist[e.second] + d < dist[e.first]) dist[e.first] = dist[e.second] + d;
            }
        float mx = 1;
        int deep = 0;
        for (int i = 0; i < NR; i++) if (dist[i] > mx) { mx = dist[i]; deep = i; }
        for (int i = 0; i < NR; i++) rooms[i].depth = std::min(1.f, dist[i] / mx);
        if (deep > 0) rooms[deep].kind = 2;
    };

    // ---------------------------------------------------------------- 1. the rooms
    if (endless && !eBoss) ruinLayout();
    else if (!frost) caveLayout();
    else if (lvl == 0) layout(9, 11, 17, 8, 12, 3, 2);
    else if (lvl == 1) layout(10, 12, 19, 9, 13, 3, 3);
    else if (lvl == 2) layout(14, 6, 10, 5, 8, 2, 3);
    else {  // the throne level is hand-made: the stairs hall, the antechamber, the door and the throne hall
        rooms.push_back({14, 100, 18, 12, 0.0f, 1});
        rooms.push_back({52, 100, 26, 20, 0.35f, 0});
        rooms.push_back({44, 58, 42, 30, 1.0f, 2});
        for (auto& R : rooms) roomAt(R);
        carve(32, 105, 51, 107, true);
        legs.push_back({32, 106, 51, 106, false});
        carve(64, 88, 66, 99, true);
        legs.push_back({65, 88, 65, 99, true});
    }

    // ---------------------------------------------------------------- 2. floor, walls, solid rock
    const uint8_t floorT = !frost ? T_CFLOOR : (lvl == 2 ? T_BRICK : T_IFLOOR);
    const uint8_t wallT = frost ? T_IWALL : T_CWALL;
    for (int y = 0; y < MH; y++)
        for (int x = 0; x < MW; x++)
            if (open[y][x]) tile[y][x] = floorT;
    for (int y = 2; y < MH - 2; y++)
        for (int x = 2; x < MW - 2; x++) {
            if (open[y][x]) continue;
            bool near = false;
            for (int dy = -2; dy <= 2 && !near; dy++)
                for (int dx = -2; dx <= 2; dx++)
                    if (open[y + dy][x + dx]) { near = true; break; }
            if (near) tile[y][x] = wallT;
        }
    auto isFloor = [&](int x, int y) { return x >= 0 && y >= 0 && x < MW && y < MH && open[y][x]; };
    auto freeTile = [&](int x, int y) { return isFloor(x, y) && !busy[y][x] && !solid[y][x]; };
    auto cx16 = [&](int x) { return x * TS + 8.f; };
    auto prop = [&](int kind, int tx, int ty, float ph, bool sol, float ox = 8.f, float oy = 15.f) {
        props.push_back({kind, tx * TS + ox, ty * TS + oy, ph});
        busy[ty][tx] = true;
        if (sol) solid[ty][tx] = true;
    };
    auto light = [&](float x, float y, float rad, int tone) { lights.push_back({x, y, rad, tone}); };
    auto nearCorr = [&](int x, int y, int d) {
        for (int dy = -d; dy <= d; dy++)
            for (int dx = -d; dx <= d; dx++)
                if (x + dx >= 0 && y + dy >= 0 && x + dx < MW && y + dy < MH && corr[y + dy][x + dx] && !(x + dx >= 0 && false)) return true;
        return false;
    };
    // ---- the mine's placement helpers. Its rooms are caverns, so "along the border" means "against the rock", and nothing solid may wall
    // anything in: the hunter has to stand beside every deposit, and every cavern has to stay joined to the rest.
    auto walk = [&](int x, int y) { return x >= 0 && y >= 0 && x < MW && y < MH && isFloor(x, y) && !solid[y][x]; };
    auto touchesRock = [&](int x, int y) { return !open[y - 1][x] || !open[y + 1][x] || !open[y][x - 1] || !open[y][x + 1]; };
    // would a solid thing on (x,y) cut the walkable ground around it in two? (its ring of eight neighbours must be a single run)
    auto ringOk = [&](int x, int y) {
        static const int RX[8] = {0, 1, 1, 1, 0, -1, -1, -1}, RY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
        bool w[8];
        for (int i = 0; i < 8; i++) w[i] = walk(x + RX[i], y + RY[i]);
        int runs = 0;
        for (int i = 0; i < 8; i++) if (w[i] && !w[(i + 7) % 8]) runs++;
        return runs <= 1;
    };
    // some side of (x,y) must lead onto open ground wide enough to stand on and swing a pick
    auto roomyFront = [&](int x, int y) {
        static const int FX[4] = {0, 1, 0, -1}, FY[4] = {-1, 0, 1, 0};
        for (int k = 0; k < 4; k++) {
            const int nx = x + FX[k], ny = y + FY[k];
            if (!walk(nx, ny)) continue;
            int n = 0;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) n += walk(nx + dx, ny + dy);
            if (n >= 8) return true;
        }
        return false;
    };
    std::vector<std::vector<int>> rimTiles(rooms.size());  // per room: its tiles that touch the rock (built on first use)
    std::vector<char> rimBuilt(rooms.size(), 0);
    // can a hunter stand beside (x,y) and still reach it with a swing? (the same test as the game's mining: a free spot of the hunter's size
    // within reach of the deposit's middle; a deposit in a south-facing wall is reached from the north, at the very end of the reach, so it fails)
    auto swingOk = [&](int x, int y) {
        const bool was = solid[y][x];
        solid[y][x] = true;
        const float nx = x * (float)TS + 8.f, ny = y * (float)TS + 14.f;
        bool ok = false;
        for (int oy = -18; oy <= 18 && !ok; oy += 2)
            for (int ox = -18; ox <= 18; ox += 2) {
                if (ox * ox + (oy + 4) * (oy + 4) >= 17.f * 17.f) continue;  // (a margin inside the reach of 20)
                if (!blocked(nx + ox, ny + oy, 9.f)) { ok = true; break; }
            }
        solid[y][x] = was;
        return ok;
    };
    // placing something solid on (x,y) must not take away the hunter's place to swing at a deposit close by
    auto leavesNodesReachable = [&](int x, int y) {
        const bool was = solid[y][x];
        solid[y][x] = true;
        bool ok = true;
        for (const ResNode& n : nodes) {
            const int nx = (int)(n.x / TS), ny = (int)(n.y / TS);
            if (abs(nx - x) <= 3 && abs(ny - y) <= 3 && !swingOk(nx, ny)) { ok = false; break; }
        }
        solid[y][x] = was;
        return ok;
    };
    auto rimSpot = [&](const Room& R, int clear, bool forNode) -> std::pair<int, int> {  // (scenery needs no room to swing a pick)
        const int ri = (int)(&R - &rooms[0]);
        if (!rimBuilt[ri]) {
            rimBuilt[ri] = 1;
            for (int y = std::max(2, R.y - 2); y < std::min(MH - 2, R.y + R.h + 2); y++)
                for (int x = std::max(2, R.x - 2); x < std::min(MW - 2, R.x + R.w + 2); x++)
                    if (rid[y][x] == ri + 1 && open[y][x] && touchesRock(x, y)) rimTiles[ri].push_back(y * MW + x);
        }
        const std::vector<int>& L = rimTiles[ri];
        if (L.empty()) return {-1, -1};
        const int n = (int)L.size(), start = r.irange(0, n - 1);
        for (int k = 0; k < n; k++) {
            const int x = L[(start + k) % n] % MW, y = L[(start + k) % n] / MW;
            if (!freeTile(x, y) || nearCorr(x, y, std::min(clear, 1))) continue;  // (the ring and swing tests keep the passages open)
            bool lone = true;  // nothing else within a tile: every object keeps its own free sides
            for (int dy = -1; dy <= 1 && lone; dy++) for (int dx = -1; dx <= 1; dx++) if ((dx || dy) && busy[y + dy][x + dx]) { lone = false; break; }
            if (!lone || !ringOk(x, y) || (forNode && (!roomyFront(x, y) || !swingOk(x, y))) || !leavesNodesReachable(x, y)) continue;
            return {x, y};
        }
        return {-1, -1};
    };
    auto propSpot = [&](const Room& R, int clear) { return rimSpot(R, clear, false); };  // a spot against the rock for scenery
    auto caveInner = [&](const Room& R, int margin) -> std::pair<int, int> {
        const int ri = (int)(&R - &rooms[0]);
        for (int t = 0; t < 60; t++) {
            const int x = R.x + margin + r.irange(0, std::max(0, R.w - 1 - 2 * margin)), y = R.y + margin + r.irange(0, std::max(0, R.h - 1 - 2 * margin));
            if (rid[y][x] == ri + 1 && freeTile(x, y)) return {x, y};
        }
        return {-1, -1};
    };

    // tiles along the inside of a room's border (where things stand against the wall, away from the corridor mouths)
    auto edgeSpot = [&](const Room& R, int tries, int clear) -> std::pair<int, int> {
        if (!frost) return rimSpot(R, clear, true);  // the mine's rooms are caverns
        for (int t = 0; t < tries; t++) {
            int x, y;
            switch (r.irange(0, 3)) {
                case 0: x = R.x + r.irange(0, R.w - 1); y = R.y; break;
                case 1: x = R.x + r.irange(0, R.w - 1); y = R.y + R.h - 1; break;
                case 2: x = R.x; y = R.y + r.irange(0, R.h - 1); break;
                default: x = R.x + R.w - 1; y = R.y + r.irange(0, R.h - 1); break;
            }
            if (!freeTile(x, y) || nearCorr(x, y, clear)) continue;
            return {x, y};
        }
        return {-1, -1};
    };
    auto inner = [&](const Room& R, int margin) -> std::pair<int, int> {
        if (!frost) return caveInner(R, margin);
        for (int t = 0; t < 30; t++) {
            const int x = R.x + margin + r.irange(0, std::max(0, R.w - 1 - 2 * margin)), y = R.y + margin + r.irange(0, std::max(0, R.h - 1 - 2 * margin));
            if (freeTile(x, y)) return {x, y};
        }
        return {-1, -1};
    };
    auto node = [&](int kind, int tx, int ty) {
        nodes.push_back({kind, tx * TS + 8.f, ty * TS + 14.f, r.f() * 6.28f});
        solid[ty][tx] = true;
        busy[ty][tx] = true;
    };
    auto monster = [&](int kind, const Room& R, float depth, bool elite = false) {
        auto s = inner(R, 1);
        if (s.first < 0) return;
        dsp.push_back({DS_MONSTER, kind, cx16(s.first), s.second * TS + 10.f, (int)(&R - &rooms[0]), depth, elite});
        if (!frost || (endless && !eBoss)) busy[s.second][s.first] = true;  // (the cave rooms share their floor with the wall spots, and a ruin's pillar or statue never lands on a creature: nothing solid may land on a creature)
    };
    const float lvBase = frost ? lvl * 0.25f : 0.f, lvSpan = frost ? 0.25f : 1.f;
    auto gdepth = [&](const Room& R) { return std::min(1.f, lvBase + R.depth * lvSpan); };

    // a vein: more of the same ore in a row along the rock beside a first deposit (the mine only)
    auto growVein = [&](int kind, int x0, int y0, int extra) {
        static const int VX[4] = {1, -1, 0, 0}, VY[4] = {0, 0, 1, -1};
        std::vector<std::pair<int, int>> vt{{x0, y0}};
        for (int step = 0; step < 8 && extra > 0; step++) {
            const std::pair<int, int> from = vt[r.irange(0, (int)vt.size() - 1)];
            const int k0 = r.irange(0, 3);
            for (int kk = 0; kk < 4; kk++) {
                const int nx = from.first + VX[(k0 + kk) % 4], ny = from.second + VY[(k0 + kk) % 4];
                if (!freeTile(nx, ny) || rid[ny][nx] != rid[y0][x0] || nearCorr(nx, ny, 2) || !touchesRock(nx, ny) || !ringOk(nx, ny) || !roomyFront(nx, ny) || !swingOk(nx, ny) || !leavesNodesReachable(nx, ny)) continue;
                bool alone = true;  // only its own vein may stand beside it
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        if (!(dx || dy) || !busy[ny + dy][nx + dx]) continue;
                        bool ours = false;
                        for (auto& v : vt) if (v.first == nx + dx && v.second == ny + dy) ours = true;
                        if (!ours) alone = false;
                    }
                if (!alone) continue;
                node(kind, nx, ny);
                vt.push_back({nx, ny});
                extra--;
                break;
            }
        }
    };
    // one creature for a mine cavern (the Endless Depths put their tier's own kinds there)
    auto mineMon = [&](int kind, const Room& R, float dep, bool elite = false) {
        if (endless) monster(endlessMonster(eTier, eFloor, r.f()), R, edep + 0.08f * dep, r.chance(endlessEliteChance(eTier)));
        else monster(kind, R, dep, elite);
    };

    // ---------------------------------------------------------------- 3. the entrance and the stairs
    Room& R0 = rooms[0];
    const int ex = R0.x, ey = R0.cy();
    if (lvl == 3 && frost) {}  // (the throne level has its own entrance: the stairs up)
    if (endless || !frost || lvl == 0) {
        // the way out: a doorway on the west wall of the first room
        prop(P_EXIT, ex, ey, frost ? 1.f : 0.f, false, 8.f, 14.f);
        exitPos = V2(cx16(ex) + 14.f, ey * TS + 10.f);
        spawn = V2(cx16(ex + 2), ey * TS + 10.f);
        light(cx16(ex), ey * TS, 90, 0);
    } else {
        stairsUp = V2(cx16(R0.x + 1), R0.cy() * TS + 10.f);
        prop(P_STAIRS, R0.x + 1, R0.cy(), 1.f, false, 8.f, 14.f);
        spawn = V2(cx16(R0.x + 3), R0.cy() * TS + 10.f);
        exitPos = stairsUp;
        light(stairsUp.x, stairsUp.y, 80, 1);
    }
    roomCenter = V2(R0.cx() * (float)TS, R0.cy() * (float)TS);
    busy[ey][ex] = true;
    for (int dy = -1; dy <= 1; dy++) for (int dx = 0; dx <= 3; dx++) busy[ey + dy][ex + dx] = true;  // keep the arrival clear
    if ((frost && lvl < 3) || (endless && !eBoss)) {  // stairs down in the deepest room
        for (auto& R : rooms)
            if (R.kind == 2) {
                stairsDn = V2(cx16(R.cx()), R.cy() * TS + 10.f);
                prop(P_STAIRS, R.cx(), R.cy(), 0.f, false, 8.f, 14.f);
                for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) busy[R.cy() + dy][R.cx() + dx] = true;
                light(stairsDn.x, stairsDn.y, 90, 1);
            }
    }

    // ---------------------------------------------------------------- 4. corridors: timbers, rails, torches
    if (!frost) {
        // the galleries the miners dug: a timber frame every few tiles, but only where the passage really is three wide
        for (auto& L : legs) {
            const int len = L.vertical ? L.y1 - L.y0 : L.x1 - L.x0;
            for (int i = 5; i < len - 4; i += 7) {
                const int x = L.vertical ? L.x0 : L.x0 + i, y = L.vertical ? L.y0 + i : L.y0;
                // (the frame spans three tiles: all three open, outside the caverns, and the gallery no wider than five)
                const bool tight = L.vertical ? (open[y][x - 1] && open[y][x + 1] && !(open[y][x - 3] && open[y][x + 3]) && !(open[y][x - 2] && open[y][x - 3] && open[y][x + 2]))
                                              : (open[y - 1][x] && open[y + 1][x] && !(open[y - 3][x] && open[y + 3][x]) && !(open[y - 2][x] && open[y - 3][x] && open[y + 2][x]));
                if (!tight || rid[y][x] || busy[y][x]) continue;
                if (L.vertical) prop(P_BEAM, x, y, 0.f, false, 8.f, 15.f);
                else prop(P_BEAM, x, y, 1.f, false, 8.f, 30.f);
            }
        }
        // the mine track: from the doorway along the galleries that lead to the track's last cavern, and a cart parked at its end
        for (const Tun& T : tuns)
            if (T.rail)
                for (int k = T.leg0; k < T.leg1; k++) {
                    const Leg& L = legs[k];
                    for (int y = L.y0; y <= L.y1; y++)
                        for (int x = L.x0; x <= L.x1; x++)
                            if (open[y][x]) railc[y][x] = true;
                }
        for (int x = R0.x + 2; x <= R0.cx(); x++) railc[R0.cy()][x] = true;
        for (int y = 0; y < MH; y++)
            for (int x = 0; x < MW; x++)
                if (railc[y][x] && open[y][x] && tile[y][x] == T_CFLOOR) tile[y][x] = T_RAIL;
        // a cart stands on a rail tile with open ground all round it, and nothing else beside it
        auto cartSpot = [&](int x, int y) {
            if (tile[y][x] != T_RAIL || !freeTile(x, y) || !ringOk(x, y) || !leavesNodesReachable(x, y)) return false;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) if (!isFloor(x + dx, y + dy) || ((dx || dy) && (busy[y + dy][x + dx] || solid[y + dy][x + dx]))) return false;
            return true;
        };
        std::vector<std::pair<int, int>> cartAt;
        if (railEnd > 0 && cartSpot(rooms[railEnd].cx(), rooms[railEnd].cy())) {
            prop(P_MINECART, rooms[railEnd].cx(), rooms[railEnd].cy(), 0.f, true);
            cartAt.push_back({rooms[railEnd].cx(), rooms[railEnd].cy()});
        }
        for (int tries = 0; tries < 800 && cartAt.size() < 4; tries++) {
            const int x = r.irange(6, MW - 6), y = r.irange(6, MH - 6);
            if (x <= R0.x + R0.w + 2 || !cartSpot(x, y)) continue;
            bool apart = true;
            for (auto& c : cartAt) if (abs(c.first - x) + abs(c.second - y) < 14) apart = false;
            if (!apart) continue;
            prop(P_MINECART, x, y, 0.f, true);
            cartAt.push_back({x, y});
        }
    }
    // torches on the north walls (a wall face above a floor tile), spaced out
    {
        int since = 0;
        std::vector<std::pair<int, int>> torchAt;  // (cave layout) torches already hung
        for (int y = 5; y < MH - 5; y++)
            for (int x = 5; x < MW - 5; x++) {
                if (!open[y][x] || open[y - 1][x] || busy[y][x]) continue;
                if (!frost) {  // cave layout: spaced in space rather than in scan order, wider apart the deeper (and more natural) the passage
                    const int gap = 11 + (int)(hash2(x, y, 5) % 6) + dmap[y][x] / 26;
                    bool crowded = false;
                    for (const auto& tq : torchAt) if ((tq.first - x) * (tq.first - x) + (tq.second - y) * (tq.second - y) < gap * gap) { crowded = true; break; }
                    if (crowded) continue;
                    torchAt.push_back({x, y});
                } else {
                    if (++since < (endless ? 15 + (int)(hash2(x, y, 5) % 8) : 11 + (int)(hash2(x, y, 5) % 6))) continue;
                    since = 0;
                }
                if (!frost) {
                    prop(P_TORCH, x, y, 0.f, false, 8.f, 6.f);
                    light(cx16(x), y * TS - 6.f, 74, 0);
                } else if (lvl != 2 || hash2(x, y, 9) % 3 == 0) {
                    prop(P_BRAZIER, x, y, (float)(hash2(x, y, 3) % 3), true, 8.f, 14.f);
                    light(cx16(x), y * TS, 84, 1);
                } else {
                    prop(P_TORCH, x, y, 0.f, false, 8.f, 6.f);
                    light(cx16(x), y * TS - 6.f, 60, 1);
                }
            }
    }

    // ---------------------------------------------------------------- 5. the rooms
    struct W { int kind; float w; float minDepth; };
    for (size_t ri = 1; ri < rooms.size(); ri++) {
        Room& R = rooms[ri];
        if (frost && lvl == 3) break;
        const float d = R.depth;
        const int area = frost ? R.w * R.h : roomArea[ri];  // (a cave room is not its box)
        if (!frost) {
            if (endless) {  // finds that grow nowhere else (cave floors place them FIRST: ore and scenery would take every wall spot)
                int nv = r.chance(0.2f * std::min(0.6f, 0.18f + 0.05f * eTier + 0.25f * d)) ? 1 : 0;  // (rarer per room: the cave floors have more rooms)
                if (R.kind == 2) nv += 1 + std::min(eTier, 2);
                for (int i = 0; i < nv; i++) { auto s = edgeSpot(R, 20, 2); if (s.first >= 0) node(RN_VOIDSTONE, s.first, s.second); }
                const int ng = (r.chance(0.35f) ? 1 : 0) + (area > 160 && r.chance(0.5f) ? 1 : 0);
                for (int i = 0; i < ng; i++) {
                    auto s = edgeSpot(R, 20, 2);
                    if (s.first < 0) continue;
                    node(RN_GLOWCAP, s.first, s.second);
                    light(cx16(s.first), s.second * TS, 46, 2);
                }
            }
            // monsters: shallow = bats and spiders, deeper = wolves, the deepest = rock golems
            const int n = std::max(1, area / 100 + (d > 0.5f ? 1 : 0));  // (the cave rooms have more floor than the old boxes)
            for (int i = 0; i < n; i++) {
                const float roll = r.f();
                int k;
                if (d < 0.3f) k = roll < 0.55f ? MK_BAT : MK_SPIDER;
                else if (d < 0.6f) k = roll < 0.3f ? MK_BAT : roll < 0.65f ? MK_SPIDER : roll < 0.9f ? MK_CAVEWOLF : MK_GOLEM;
                else k = roll < 0.15f ? MK_BAT : roll < 0.4f ? MK_SPIDER : roll < 0.7f ? MK_CAVEWOLF : MK_GOLEM;
                if (endless) monster(endlessMonster(eTier, eFloor, r.f()), R, edep + 0.08f * d, r.chance(endlessEliteChance(eTier)));
                else monster(k, R, d);
            }
            if (R.kind == 2 && endless) { monster(endlessMonster(eTier, eFloor, r.f()), R, edep + 0.08f, true); }
            else if (R.kind == 2) { monster(MK_GOLEM, R, 1.f, true); monster(MK_GOLEM, R, 1.f); }
            if (R.kind == 2) {  // the deepest chamber always holds a little of everything rare
                for (int kind : {RN_GEM, RN_GEM, RN_CAVECRYSTAL, RN_GOLD, RN_SILVER}) {
                    auto s = edgeSpot(R, 30, 2);
                    for (size_t j = rooms.size(); j-- > 1 && s.first < 0;) if (rooms[j].depth >= 0.5f) s = edgeSpot(rooms[j], 30, 2);  // (no room at the far end? the next deepest)
                    if (s.first >= 0) node(kind, s.first, s.second);
                }
            }
            if (R.kind != 2 && theme[ri] != 4 && r.chance(0.35f)) {  // an old miner's chest here and there
                auto s = edgeSpot(R, 30, 2);
                if (s.first >= 0) { dsp.push_back({DS_CHEST, endless ? std::min(2, eTier + (d > 0.5f ? 1 : 0)) : (d > 0.5f ? 1 : 0), cx16(s.first), s.second * TS + 14.f, (int)ri, d, false}); busy[s.second][s.first] = true; }
            }
            // ore: rarer metals lie deeper and are less common; every deposit sits against a wall, away from the corridors
            const W table[7] = {{RN_COAL, 30, 0.f}, {RN_COPPER, 26, 0.f}, {RN_ORE, 20, 0.15f}, {RN_SILVER, 11, 0.35f}, {RN_GOLD, 8, 0.5f}, {RN_CAVECRYSTAL, 6, 0.55f}, {RN_GEM, 3, 0.75f}};
            const int nOre = 2 + area / (frost ? 24 : 19) + (R.kind == 2 ? 3 : 0);
            for (int i = 0; i < nOre; i++) {
                float tot = 0;
                for (auto& w : table) if (d >= w.minDepth) tot += w.w;
                float pick = r.f() * tot;
                int kind = RN_COAL;
                for (auto& w : table) {
                    if (d < w.minDepth) continue;
                    if (pick < w.w) { kind = w.kind; break; }
                    pick -= w.w;
                }
                auto s = edgeSpot(R, 20, 2);
                if (s.first >= 0) {
                    node(kind, s.first, s.second);
                    if ((kind == RN_COAL || kind == RN_COPPER || kind == RN_ORE || kind == RN_SILVER) && r.chance(0.3f)) growVein(kind, s.first, s.second, r.irange(1, 2));
                }
            }
            // glowing cave crystals (scenery), equipment and debris
            for (int i = 0; i < 1 + (d > 0.4f ? 2 : 0); i++) {
                auto s = propSpot(R, 2);
                if (s.first < 0) continue;
                prop(P_CAVECRYSTAL, s.first, s.second, (float)(r.irange(0, 2)), true);
                light(cx16(s.first), s.second * TS, 52, 2);
            }
            for (int i = 0; i < 2 + area / 40; i++) {
                auto s = propSpot(R, 2);
                if (s.first < 0) continue;
                const int pk = r.irange(0, 5);
                if (pk == 0) prop(P_BARREL, s.first, s.second, 0.f, true);
                else if (pk == 1) prop(P_CRATE, s.first, s.second, 0.f, true);
                else if (pk == 2) prop(P_EQUIP, s.first, s.second, (float)r.irange(0, 3), true);
                else { auto q = inner(R, 1); if (q.first >= 0) { props.push_back({P_DEBRIS, cx16(q.first), q.second * TS + 12.f, (float)r.irange(0, 2)}); busy[q.second][q.first] = true; } }
            }
            // ---- what makes this cavern its own (the cave layout)
            switch (theme[ri]) {
                case 1: {  // the miners' camp: kit stacked against the walls and a lamp left burning
                    for (int i = 0; i < 4 + area / 40; i++) {
                        auto s = propSpot(R, 2);
                        if (s.first < 0) continue;
                        const int pk = r.irange(0, 3);
                        prop(pk == 0 ? P_BARREL : pk == 1 ? P_CRATE : P_EQUIP, s.first, s.second, (float)r.irange(0, 3), true);
                    }
                    auto c = inner(R, 2);
                    if (c.first >= 0 && ringOk(c.first, c.second) && leavesNodesReachable(c.first, c.second)) {
                        prop(P_EQUIP, c.first, c.second, (float)r.irange(0, 3), true);
                        light(cx16(c.first), c.second * TS, 96, 0);
                    }
                    break;
                }
                case 2: {  // a crystal grotto: violet light and a few more crystals to mine
                    for (int i = 0; i < 3 + area / 50; i++) {
                        auto s = propSpot(R, 2);
                        if (s.first < 0) continue;
                        prop(P_CAVECRYSTAL, s.first, s.second, (float)r.irange(0, 2), true);
                        light(cx16(s.first), s.second * TS, 56, 2);
                    }
                    for (int i = 0; i < 2; i++) { auto s = edgeSpot(R, 20, 2); if (s.first >= 0) node(RN_CAVECRYSTAL, s.first, s.second); }
                    break;
                }
                case 3: {  // a lair: old bones on the floor and two more creatures than the room would hold
                    for (int i = 0; i < 3 + area / 40; i++) {
                        auto q = inner(R, 1);
                        if (q.first >= 0) { props.push_back({P_BONES, cx16(q.first), q.second * TS + 10.f, (float)r.irange(0, 1)}); busy[q.second][q.first] = true; }
                    }
                    for (int i = 0; i < 2; i++) mineMon(MK_SPIDER, R, d);
                    break;
                }
                case 4: {  // a hidden nook at the end of a passage: a chest and a short vein of ore
                    auto s = inner(R, 1);
                    if (s.first >= 0) {
                        dsp.push_back({DS_CHEST, endless ? std::min(2, eTier + (d > 0.5f ? 1 : 0)) : (d > 0.5f ? 1 : 0), cx16(s.first), s.second * TS + 14.f, (int)ri, d, false});
                        busy[s.second][s.first] = true;
                    }
                    auto v = edgeSpot(R, 20, 1);
                    if (v.first >= 0) {
                        const int kind = d < 0.35f ? RN_COPPER : d < 0.6f ? RN_ORE : RN_SILVER;
                        node(kind, v.first, v.second);
                        growVein(kind, v.first, v.second, 2);
                    }
                    break;
                }
                default: break;
            }
        } else {
            // ---- the Frozen Dungeon: what lives and lies in a room depends on the level
            const int nm = std::max(1, area / (lvl == 2 ? 28 : endless ? 90 : 50));  // (the Depths' floors have more, bigger halls)
            for (int i = 0; i < nm; i++) {
                const float roll = r.f();
                int k;
                bool elite = false;
                if (lvl == 0) k = roll < 0.6f ? MK_ICESKEL : MK_FROSTWOLF;
                else if (lvl == 1) k = roll < 0.3f ? MK_ICESKEL : roll < 0.5f ? MK_FROSTWOLF : roll < 0.75f ? MK_ICEGOLEM : MK_MAGE;
                else { k = roll < 0.3f ? MK_KNIGHT : roll < 0.55f ? MK_MAGE : roll < 0.8f ? MK_ICESKEL : MK_ICEGOLEM; elite = r.chance(0.3f); }
                if (endless) monster(endlessMonster(eTier, eFloor, r.f()), R, edep + 0.08f * R.depth, r.chance(endlessEliteChance(eTier)));
                else monster(k, R, gdepth(R), elite);
            }
            if (lvl == 2 && R.kind == 2 && !endless) { monster(MK_KNIGHT, R, gdepth(R), true); monster(MK_KNIGHT, R, gdepth(R), true); }
            // pillars in pairs, statues, crystals, icicles, bones
            if (R.w >= 10 && R.h >= 8 && lvl < 2) {
                for (int x = R.x + 2; x < R.x + R.w - 2; x += 4) {
                    if (freeTile(x, R.y + 2) && !nearCorr(x, R.y + 2, 1)) prop(P_PILLAR, x, R.y + 2, 0.f, true, 8.f, 15.f);
                    if (freeTile(x, R.y + R.h - 3) && !nearCorr(x, R.y + R.h - 3, 1)) prop(P_PILLAR, x, R.y + R.h - 3, 0.f, true, 8.f, 15.f);
                }
            }
            for (int i = 0; i < 1 + area / 60; i++) {
                auto s = edgeSpot(R, 20, 2);
                if (s.first < 0) continue;
                const int pk = r.irange(0, 5);
                if (pk <= 1) { prop(P_STATUE, s.first, s.second, (float)r.irange(0, 2), true, 8.f, 15.f); }
                else if (pk == 2) { prop(P_ICECRYSTAL, s.first, s.second, (float)r.irange(0, 2), true); light(cx16(s.first), s.second * TS, 58, 1); }
                else if (pk == 3) { prop(P_BANNER, s.first, s.second, 0.f, false, 8.f, 6.f); }
                else if (pk == 4 && (lvl == 2 || endless)) { prop(P_SARCO, s.first, s.second, 0.f, true); }
                else { auto q = inner(R, 1); if (q.first >= 0) { props.push_back({P_BONES, cx16(q.first), q.second * TS + 10.f, (float)r.irange(0, 1)}); busy[q.second][q.first] = true; } }
            }
            // traps: spike plates and frost vents on the floor of halls and crypt corridors (levels 2 and 3 of the dungeon)
            if (lvl >= 1) {
                for (int i = 0; i < (endless ? 1 + area / 80 : 2 + area / 30); i++) {
                    auto s = inner(R, 1);
                    if (s.first < 0 || nearCorr(s.first, s.second, 0)) continue;
                    dsp.push_back({DS_TRAP, r.chance(0.55f) ? TR_SPIKE : TR_VENT, cx16(s.first), s.second * TS + 8.f, 0, gdepth(R), false});
                    busy[s.second][s.first] = true;
                }
            }
            // buried deposits in the sandstone: the ruins pay in ore too, less than a mine, the rarer kinds in the deeper halls and tiers
            if (endless && !eBoss) {
                struct OreW { int kind; float w, minDepth; };
                const OreW table[7] = {{RN_COAL, 30, 0.f}, {RN_COPPER, 26, 0.f}, {RN_ORE, 20, 0.15f}, {RN_SILVER, 11, 0.35f}, {RN_GOLD, 8, 0.5f}, {RN_CAVECRYSTAL, 6, 0.55f}, {RN_GEM, 3, 0.75f}};
                const float dd = std::min(1.f, R.depth * 0.7f + 0.1f * (float)std::min(eTier, 3));
                const int nOre = (r.chance(0.55f) ? 1 : 0) + (area > 110 ? 1 : 0) + (R.kind == 2 ? 2 : 0);
                for (int i = 0; i < nOre; i++) {
                    float tot = 0;
                    for (auto& w : table) if (dd >= w.minDepth) tot += w.w;
                    float pick = r.f() * tot;
                    int kind = RN_COAL;
                    for (auto& w : table) {
                        if (dd < w.minDepth) continue;
                        if (pick < w.w) { kind = w.kind; break; }
                        pick -= w.w;
                    }
                    auto s = edgeSpot(R, 20, 2);
                    if (s.first >= 0) node(kind, s.first, s.second);
                }
            }
            // eternal ice in the crypt
            if (lvl == 2) {
                const int nI = R.kind == 2 ? 3 : (r.chance(0.35f) ? 1 : 0);
                for (int i = 0; i < nI; i++) { auto s = edgeSpot(R, 20, 2); if (s.first >= 0) node(RN_ETERNALICE, s.first, s.second); }
            }
            // chests: basic ones on the first level, better below, locked treasure rooms in the crypt
            const int tier = endless ? std::min(2, eTier) : (lvl == 0 ? 0 : (lvl == 1 ? 1 : 2));
            const bool wantChest = lvl == 2 ? R.kind == 3 || R.kind == 2 : r.chance(0.42f) || R.kind == 2;
            if (wantChest) {
                auto s = edgeSpot(R, 30, 2);
                if (s.first >= 0) { dsp.push_back({DS_CHEST, tier, cx16(s.first), s.second * TS + 14.f, (int)ri, gdepth(R), false}); busy[s.second][s.first] = true; }
            }
        }
        if (endless && frost) {  // finds that grow nowhere else: void stone (a pick of tier 4 and Mining 30) and glowing caps
            // (a node never touches anything already standing there, so chests and doorways cannot be walled in)
            auto lone = [&](const std::pair<int, int>& s) {
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if ((dx || dy) && busy[s.second + dy][s.first + dx]) return false;
                return true;
            };
            auto spot = [&]() -> std::pair<int, int> {
                for (int t = 0; t < 8; t++) {
                    auto s = edgeSpot(R, 20, 2);
                    if (s.first >= 0 && lone(s)) return s;
                }
                return {-1, -1};
            };
            int nv = r.chance(std::min(0.6f, 0.18f + 0.05f * eTier + 0.25f * d)) ? 1 : 0;
            if (R.kind == 2) nv += 1 + std::min(eTier, 2);
            for (int i = 0; i < nv; i++) { auto s = spot(); if (s.first >= 0) node(RN_VOIDSTONE, s.first, s.second); }
            const int ng = r.irange(0, 1) + (area > 150 ? 1 : 0);
            for (int i = 0; i < ng; i++) {
                auto s = spot();
                if (s.first < 0) continue;
                node(RN_GLOWCAP, s.first, s.second);
                light(cx16(s.first), s.second * TS, 46, 2);
            }
        }
        if (R.kind == 2 && !frost) {  // the deepest part of the mine: a richer vein and a chest of old pay
            auto s = inner(R, 2);
            if (s.first >= 0) { dsp.push_back({DS_CHEST, 1, cx16(s.first), s.second * TS + 14.f, (int)ri, 1.f, false}); busy[s.second][s.first] = true; }
        }
    }
    // The mine's ore, kept honest whatever the dice said (the wall space of a cave is limited, so deposits are re-labelled rather than added):
    // a coal seam near the way in, every kind present, and the rarer the ore the fewer the deposits.
    if (!frost && !endless) {
        auto count = [&](int k) { int c = 0; for (const ResNode& n : nodes) c += n.kind == k; return c; };
        auto depthAt = [&](const ResNode& n) { return (int)dmap[(int)(n.y / TS)][(int)(n.x / TS)]; };
        // give the deepest (or shallowest) deposit of one of the kinds in `from` the kind `to`, as long as that does not remove the last of its kind
        auto convert = [&](std::initializer_list<int> from, int to, bool deepest) {
            int best = -1, bd = deepest ? -1 : 1 << 30;
            for (size_t i = 0; i < nodes.size(); i++) {
                bool ok = false;
                for (int f : from) if (nodes[i].kind == f && count(f) > 1) ok = true;
                if (!ok) continue;
                const int dv = depthAt(nodes[i]);
                if (deepest ? dv > bd : dv < bd) { bd = dv; best = (int)i; }
            }
            if (best >= 0) nodes[best].kind = to;
        };
        {
            float bd = 1e9f;
            for (const ResNode& n : nodes) if (n.kind == RN_COAL) bd = std::min(bd, hypotf(n.x - spawn.x, n.y - spawn.y));
            int best = -1;
            float b2 = 640.f;
            if (bd > 260.f)
                for (size_t i = 0; i < nodes.size(); i++) {
                    const float dd = hypotf(nodes[i].x - spawn.x, nodes[i].y - spawn.y);
                    if (nodes[i].kind != RN_COAL && count(nodes[i].kind) > 1 && dd < b2) { b2 = dd; best = (int)i; }
                }
            if (best >= 0) nodes[best].kind = RN_COAL;
        }
        for (int kind : {RN_GEM, RN_GOLD, RN_CAVECRYSTAL, RN_SILVER}) if (!count(kind)) convert({RN_COAL, RN_COPPER, RN_ORE}, kind, true);
        for (int kind : {RN_COAL, RN_COPPER, RN_ORE}) if (!count(kind)) convert({RN_COAL, RN_COPPER, RN_ORE}, kind, false);
        for (int guard = 0; guard < 60; guard++) {
            if (count(RN_COAL) <= count(RN_SILVER)) convert({RN_SILVER}, RN_COAL, false);
            else if (count(RN_COAL) <= count(RN_GEM)) convert({RN_GEM}, RN_COAL, false);
            else if (count(RN_SILVER) + count(RN_GOLD) <= count(RN_GEM)) convert({RN_GEM}, RN_SILVER, false);
            else break;
        }
    }
    // the passages are not empty: a creature or two along every long one (the cave layout)
    if (!frost) {
        for (const Tun& T : tuns) {
            const int n = (int)T.path.size();
            if (n < 30) continue;
            const int cnt = std::min(2, n / 36);
            for (int i = 0; i < cnt; i++) {
                const int idx = r.irange(n / 5, n - 1 - n / 5);
                const int x = T.path[idx].first, y = T.path[idx].second;
                if (rid[y][x] || !freeTile(x, y) || abs(x - R0.cx()) + abs(y - R0.cy()) < 24) continue;
                const float dep = rooms[T.a].depth + (rooms[T.b].depth - rooms[T.a].depth) * idx / (float)(n - 1);
                const float roll = r.f();
                int k;
                if (dep < 0.3f) k = roll < 0.55f ? MK_BAT : MK_SPIDER;
                else if (dep < 0.6f) k = roll < 0.3f ? MK_BAT : roll < 0.65f ? MK_SPIDER : roll < 0.9f ? MK_CAVEWOLF : MK_GOLEM;
                else k = roll < 0.15f ? MK_BAT : roll < 0.4f ? MK_SPIDER : roll < 0.7f ? MK_CAVEWOLF : MK_GOLEM;
                if (endless) k = endlessMonster(eTier, eFloor, r.f());
                dsp.push_back({DS_MONSTER, k, cx16(x), y * TS + 10.f, T.a, endless ? edep + 0.08f * dep : dep, endless && r.chance(endlessEliteChance(eTier))});
                busy[y][x] = true;
            }
        }
    }
    // the mine's first room: a little equipment lying around, so the way in feels used
    if (!frost) {
        // resources close to the entrance so a new miner starts earning at once (placed first: the wall space of the chamber is limited)
        for (int i = 0; i < 3; i++) { auto s = edgeSpot(R0, 30, 2); if (s.first >= 0) node(i == 2 ? RN_ORE : (i ? RN_COPPER : RN_COAL), s.first, s.second); }
        for (int i = 0; i < 5; i++) {
            auto s = propSpot(R0, 2);
            if (s.first < 0) continue;
            const int pk = r.irange(0, 3);
            prop(pk == 0 ? P_BARREL : pk == 1 ? P_CRATE : P_EQUIP, s.first, s.second, (float)r.irange(0, 3), true);
        }
        for (int i = 0; i < 3; i++) { auto q = inner(R0, 1); if (q.first >= 0) { props.push_back({P_DEBRIS, cx16(q.first), q.second * TS + 12.f, (float)r.irange(0, 2)}); busy[q.second][q.first] = true; } }
    }

    // ---------------------------------------------------------------- 6. dungeon level specials
    if (frost && lvl == 2) {  // two locked treasure rooms: dead ends off the crypt, each with a chest that needs a crypt key
        int made = 0;
        for (size_t ri = rooms.size(); ri-- > 1 && made < 2;)
            if (rooms[ri].kind == 0) { rooms[ri].kind = 3; made++; }
        for (auto& R : rooms) {
            if (R.kind != 3) continue;
            auto s = inner(R, 1);
            if (s.first >= 0) {
                dsp.push_back({DS_CHEST, 2, cx16(R.cx()), R.cy() * TS + 14.f, (int)(&R - &rooms[0]), gdepth(R), true});
                busy[R.cy()][R.cx()] = true;
            }
        }
    }
    if (frost && lvl == 3) {
        const Room& B = rooms[1];  // the antechamber: a carpet strip between two rows of pillars and braziers
        for (int y = B.y + 1; y < B.y + B.h - 1; y++) for (int x = B.cx() - 2; x <= B.cx() + 2; x++) tile[y][x] = T_CARPET;
        for (int y = B.y + 3; y < B.y + B.h - 2; y += 5) {
            prop(P_PILLAR, B.cx() - 4, y, 0.f, true, 8.f, 15.f);
            prop(P_PILLAR, B.cx() + 4, y, 0.f, true, 8.f, 15.f);
            prop(P_BRAZIER, B.cx() - 6, y, (float)(y % 3), true, 8.f, 14.f); light(cx16(B.cx() - 6), y * TS, 90, 1);
            prop(P_BRAZIER, B.cx() + 6, y, (float)((y + 1) % 3), true, 8.f, 14.f); light(cx16(B.cx() + 6), y * TS, 90, 1);
        }
        for (int i = 0; i < 4; i++) monster(i % 2 ? MK_KNIGHT : MK_MAGE, B, endless ? edep : 0.8f, i == 0);
        monster(MK_ICEGOLEM, B, endless ? edep + 0.05f : 0.85f);
        // the door: three tiles wide in the vertical corridor; solid until the hunter opens it (delve.cpp)
        bossDoor = V2(cx16(65), 92 * TS + 15.f);
        prop(P_BOSSDOOR, 65, 92, 0.f, false, 8.f, 15.f);
        for (int x = 64; x <= 66; x++) solid[92][x] = true;
        // the throne hall: carpet runs from the door to the throne; pillars and braziers frame it
        const Room& C = rooms[2];
        for (int y = C.y + 1; y < C.y + C.h; y++) for (int x = 63; x <= 67; x++) tile[y][x] = T_CARPET;
        for (int y = C.y + 8; y < C.y + C.h - 1; y += 6) { prop(P_PILLAR, 56, y, 0.f, true, 8.f, 15.f); prop(P_PILLAR, 74, y, 0.f, true, 8.f, 15.f); }
        for (int i = 0; i < 4; i++) {
            const int bx = i % 2 ? 72 : 58, by = C.y + 6 + (i / 2) * 12;
            prop(P_BRAZIER, bx, by, (float)i, true, 8.f, 14.f);
            light(cx16(bx), by * TS, 100, 1);
        }
        prop(P_THRONE, 65, C.y + 3, 0.f, false, 8.f, 15.f);
        for (int x = 64; x <= 66; x++) for (int y = C.y + 1; y <= C.y + 3; y++) solid[y][x] = true;
        for (int x : {52, 78}) { prop(P_STATUE, x, C.y + 2, (float)(x > 65 ? 2 : 0), true, 8.f, 15.f); prop(P_BANNER, x + (x > 65 ? -2 : 2), C.y, 0.f, false, 8.f, 6.f); }
        light(cx16(65), (C.y + 3) * TS, 140, 1);
        bossPos = V2(cx16(65), (C.y + 12) * TS);
        dsp.push_back({DS_BOSS, MK_KING, bossPos.x, bossPos.y, 0, 1.f, true});
        dsp.push_back({DS_CHEST, 3, cx16(65), (C.y + 6) * TS + 14.f, DELVE_BOSS_CHEST, 1.f, false});
        // ice crystals along the throne hall's walls
        for (int i = 0; i < 6; i++) { auto s = edgeSpot(C, 30, 1); if (s.first >= 0) { prop(P_ICECRYSTAL, s.first, s.second, (float)r.irange(0, 2), true); light(cx16(s.first), s.second * TS, 60, 1); } }
    }

    // the Endless Depths are random (and the cave layout is organic), so make sure nothing is walled in: drop chests, monsters and nodes the hunter
    // could never reach. The placement code above is built so that this never has to drop anything (the stress test checks it).
    if ((endless && !eBoss) || (!endless && !frost)) {
        std::vector<char> seen((size_t)MW * MH, 0);
        std::vector<int> q;
        const int sx0 = (int)(spawn.x / TS), sy0 = (int)(spawn.y / TS);
        q.push_back(sy0 * MW + sx0);
        seen[sy0 * MW + sx0] = 1;
        for (size_t h = 0; h < q.size(); h++) {
            const int c = q[h], x = c % MW, y = c / MW;
            const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                const int nx = x + DX[k], ny = y + DY[k];
                if (nx < 1 || ny < 1 || nx >= MW - 1 || ny >= MH - 1 || seen[ny * MW + nx] || solidTile(nx, ny)) continue;
                seen[ny * MW + nx] = 1;
                q.push_back(ny * MW + nx);
            }
        }
        dsp.erase(std::remove_if(dsp.begin(), dsp.end(), [&](const DSpawn& s) { return !seen[(int)(s.y / TS) * MW + (int)(s.x / TS)]; }), dsp.end());
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const ResNode& n) {
            const int nx = (int)(n.x / TS), ny = (int)(n.y / TS);
            static const int FX[4] = {0, 1, 0, -1}, FY[4] = {-1, 0, 1, 0};
            for (int k = 0; k < 4; k++)  // a deposit needs a side the hunter can stand on (the corners do not count)
                if (seen[(ny + FY[k]) * MW + nx + FX[k]]) return false;
            return true;
        }), nodes.end());
    }

    // ---------------------------------------------------------------- 7. camera anchor and a clean-up of the props list
    std::sort(props.begin(), props.end(), [](const Prop& a, const Prop& b) { return a.y < b.y; });
    std::sort(decor.begin(), decor.end(), [](const Decor& a, const Decor& b) { return a.y < b.y; });
    std::sort(nodes.begin(), nodes.end(), [](const ResNode& a, const ResNode& b) { return a.y < b.y; });
}
