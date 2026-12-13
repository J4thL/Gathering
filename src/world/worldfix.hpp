// worldfix.hpp - the repair pass that runs on every freshly generated overworld map (World::generate calls it).
//
// A random seed can build a map in which something you must reach is cut off: the hub, a landmark, a gate to another map. This pass
// walks the map the way the hunter does (the same 8 px grid and 4 px body as `--worldcheck`) from the place you arrive, and for
// everything that cannot be reached it carves a short corridor to the nearest reachable spot: trees, rocks, cacti and the like on the
// way are removed, water and cliffs become ground. Resource nodes that are still cut off are dropped. Buildings and the map's edge
// wall are never touched. It changes nothing on a map that is already fine, and it is a plain function of the generated map, so a
// saved game that regenerates the same seed gets the same repaired map.
//
// repairLeft = how many of those places are still unreachable afterwards; the caller may then try another seed (Game::findSoundSeed).
#pragma once
#include <algorithm>
#include <queue>
#include <vector>

inline int World::repairReach() {
    repairLeft = 0;
    if (mapId < 0 || mapId >= B_COUNT || mapId == B_HOMESTEAD) return 0;  // the Homestead has its own generator
    const MapDef& MD = MAPS[mapId];
    constexpr int CELL = 8, MAX_PASSES = 12;
    const int gw = MW * TS / CELL, gh = MH * TS / CELL;
    std::vector<int> dist((size_t)gw * gh, -1);
    // blocked() is the costly part and a flood asks about every cell up to ten times (each neighbour, each corner), so a flood remembers its answers; the world does not
    // change during one, only between floods (the memo is cleared at the start of each)
    std::vector<int8_t> memo((size_t)gw * gh, -1);
    auto pass = [&](int cx, int cy) {
        if (cx < 0 || cy < 0 || cx >= gw || cy >= gh) return false;
        int8_t& m = memo[(size_t)cy * gw + cx];
        if (m < 0) m = blocked(cx * CELL + CELL / 2.f, cy * CELL + CELL / 2.f, 4.f) ? 0 : 1;
        return m == 1;
    };
    auto flood = [&](V2 start) {  // distance in cells from `start`, -1 = unreachable (no corner cutting, like the hunter)
        std::fill(dist.begin(), dist.end(), -1);
        std::fill(memo.begin(), memo.end(), (int8_t)-1);
        const int sx = (int)(start.x / CELL), sy = (int)(start.y / CELL);
        if (!pass(sx, sy)) return;
        std::queue<std::pair<int, int>> q;
        q.push({sx, sy});
        dist[(size_t)sy * gw + sx] = 0;
        while (!q.empty()) {
            const auto [x, y] = q.front();
            q.pop();
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    if (!dx && !dy) continue;
                    const int nx = x + dx, ny = y + dy;
                    if (!pass(nx, ny) || dist[(size_t)ny * gw + nx] >= 0) continue;
                    if (dx && dy && (!pass(x + dx, y) || !pass(x, y + dy))) continue;
                    dist[(size_t)ny * gw + nx] = dist[(size_t)y * gw + x] + 1;
                    q.push({nx, ny});
                }
        }
    };
    auto reached = [&](float px, float py, int rad) {  // some cell within `rad` cells of the point is reachable
        for (int dy = -rad; dy <= rad; dy++)
            for (int dx = -rad; dx <= rad; dx++) {
                const int cx = (int)(px / CELL) + dx, cy = (int)(py / CELL) + dy;
                if (cx >= 0 && cy >= 0 && cx < gw && cy < gh && dist[(size_t)cy * gw + cx] >= 0) return true;
            }
        return false;
    };
    const uint8_t groundOf = mapId == B_DESERT ? T_SAND : mapId == B_SWAMP ? T_MUD : mapId == B_SNOW ? T_SNOW : mapId == B_MOUNTAIN ? T_STONE : T_GRASS;

    // what the pass may remove: things that grow or lie on the ground, never buildings or landmarks
    auto clearable = [](int k) {
        return isRockKind(k) || isTreeKind(k) || k == P_LOG || k == P_SANDROCK0 || k == P_SANDROCK1 || k == P_SNOWROCK || k == P_CRYSTAL || k == P_ICESPIKE ||
               k == P_CACTUS0 || k == P_CACTUS1 || k == P_GRAVE;
    };
    bool onPlateau = false;  // set while the corridor is for the top of a plateau (see below)
    // opens one tile: removes what stands on it (only things that can be cleared) and turns water / cliff into ground
    auto carve = [&](int tx, int ty, uint8_t ground) {
        if (tx < 0 || ty < 0 || tx >= MW || ty >= MH) return;
        if (onPlateau && plat[ty][tx] != 1) return;  // a corridor across a plateau's top never cuts into its rock face or the ground around it
        if (!portalAt(mapId, tx, ty) && (tx < 3 || ty < 3 || tx >= MW - 3 || ty >= MH - 3)) return;  // the edge wall stays shut
        bool explained = false;
        for (size_t i = 0; i < props.size();) {
            const Prop& p = props[i];
            const int k = p.kind;
            bool hit = false;
            int rx0 = 0, ry0 = 0, rx1 = -1, ry1 = -1;
            if (isRockKind(k)) {  // a rock blocks its whole footprint
                rockFoot(p, rx0, ry0, rx1, ry1);
                hit = tx >= rx0 && tx <= rx1 && ty >= ry0 && ty <= ry1;
            } else if (clearable(k))
                hit = (int)(p.x / TS) == tx && (int)((p.y - 1.f) / TS) == ty;
            if (!hit) { i++; continue; }
            props.erase(props.begin() + i);
            explained = true;
            for (int y = ry0; y <= ry1; y++)
                for (int x = rx0; x <= rx1; x++)
                    if (x >= 0 && y >= 0 && x < MW && y < MH && !(x < 3 || y < 3 || x >= MW - 3 || y >= MH - 3)) solid[y][x] = false;
        }
        const size_t nBefore = nodes.size();
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const ResNode& n) { return (int)(n.x / TS) == tx && (int)(n.y / TS) == ty; }), nodes.end());
        if (nodes.size() != nBefore) explained = true;
        if (solid[ty][tx] && !explained && !tileSolid(tile[ty][tx])) return;  // a building or a wall: left alone
        if (tileSolid(tile[ty][tx])) tile[ty][tx] = ground;
        solid[ty][tx] = false;
    };
    // a corridor of 4-connected tiles between two tiles
    auto carvePath = [&](int x0, int y0, int x1, int y1, uint8_t ground) {
        int x = x0, y = y0;
        carve(x, y, ground);
        while (x != x1 || y != y1) {
            const int dx = x1 - x, dy = y1 - y;
            if (std::abs(dx) >= std::abs(dy)) x += dx > 0 ? 1 : -1;
            else y += dy > 0 ? 1 : -1;
            carve(x, y, ground);
        }
    };

    // where the hunter arrives, and what must be reachable from there
    const V2 arrive = mapId == B_HOME ? spawn : V2((MD.entryTx + 0.5f) * TS, (MD.entryTy + 0.5f) * TS);
    std::vector<V2> targets;
    targets.push_back(hub[mapId]);
    for (const Landmark& l : landmarks) targets.push_back(V2(l.x, l.y));
    for (int i = 0; i < MD.nPortals; i++) {  // the open tile of each gate nearest its middle
        const TileRect& z = MD.portals[i].zone;
        const float mx = (z.x0 + z.x1) * 0.5f, my = (z.y0 + z.y1) * 0.5f;
        V2 best((mx + 0.5f) * TS, (my + 0.5f) * TS);
        float bd = 1e9f;
        for (int y = z.y0; y <= z.y1; y++)
            for (int x = z.x0; x <= z.x1; x++)
                if (!solidTile(x, y) && hypotf(x - mx, y - my) < bd) bd = hypotf(x - mx, y - my), best = V2(x * TS + 8.f, y * TS + 8.f);
        targets.push_back(best);
    }
    // plateaus (snowfield): the foot of every ramp, and a lattice of points on the tops (every second tile), must be reachable too. Trees and rocks that split a plateau are
    // cleared along the shortest way over the top; they are never counted in repairLeft (a plateau nobody can use costs nothing, so it is no reason to change seed)
    std::vector<V2> rampFeet, topPoints;
    for (int y = 3; y < MH - 3; y++)
        for (int x = 3; x < MW - 3; x++) {
            if (plat[y][x] == 2 && plat[y + 1][x] != 2) rampFeet.push_back(V2((x + 0.5f) * TS, (y + 1.5f) * TS));
            if (plat[y][x] == 1 && x % 2 == 0 && y % 2 == 0) topPoints.push_back(V2((x + 0.5f) * TS, (y + 0.5f) * TS));
        }
    // the dry riverbeds and the floors of canyons (desert), the ice floors of the frozen gorges (snow): a lattice of points on the bed (every third tile) is reachable too, a rock that seals a stretch of it is cleared
    // (also never counted in repairLeft)
    std::vector<V2> bedPoints;
    for (int y = 3; y < MH - 3; y += 3)
        for (int x = 3; x < MW - 3; x += 3)
            if (((wadi[y][x] >= 128 && tile[y][x] == T_SAND) || (mapId == B_SNOW && tile[y][x] == T_ICE && slotFloor(x, y))) && plat[y][x] == 0) bedPoints.push_back(V2((x + 0.5f) * TS, (y + 0.5f) * TS));
    if (blocked(arrive.x, arrive.y, 4.f)) carve((int)(arrive.x / TS), (int)(arrive.y / TS), groundOf);

    for (int round = 0; round < MAX_PASSES; round++) {
        flood(arrive);
        bool any = false;
        for (const V2& t : targets) {
            if (reached(t.x, t.y, 2)) continue;
            any = true;
            long long best = -1, bestD2 = 1LL << 60;  // the nearest reachable cell
            for (int cy = 0; cy < gh; cy++)
                for (int cx = 0; cx < gw; cx++) {
                    if (dist[(size_t)cy * gw + cx] < 0) continue;
                    const long long dx = cx * CELL + CELL / 2 - (long long)t.x, dy = cy * CELL + CELL / 2 - (long long)t.y;
                    if (dx * dx + dy * dy < bestD2) bestD2 = dx * dx + dy * dy, best = (long long)cy * gw + cx;
                }
            if (best < 0) continue;  // nothing reachable at all (the arrival itself is walled in)
            const int bx = (int)((best % gw) * CELL / TS), by = (int)((best / gw) * CELL / TS);
            uint8_t ground = tile[by][bx];
            if (tileSolid(ground)) ground = groundOf;
            carvePath((int)(t.x / TS), (int)(t.y / TS), bx, by, ground);
        }
        for (const V2& t : rampFeet) {
            if (reached(t.x, t.y, 2)) continue;
            any = true;
            long long best = -1, bestD2 = 1LL << 60;
            for (int cy = 0; cy < gh; cy++)
                for (int cx = 0; cx < gw; cx++) {
                    if (dist[(size_t)cy * gw + cx] < 0) continue;
                    const long long dx = cx * CELL + CELL / 2 - (long long)t.x, dy = cy * CELL + CELL / 2 - (long long)t.y;
                    if (dx * dx + dy * dy < bestD2) bestD2 = dx * dx + dy * dy, best = (long long)cy * gw + cx;
                }
            if (best < 0) continue;
            const int bx = (int)((best % gw) * CELL / TS), by = (int)((best / gw) * CELL / TS);
            carvePath((int)(t.x / TS), (int)(t.y / TS), bx, by, tileSolid(tile[by][bx]) ? groundOf : tile[by][bx]);
        }
        for (const V2& t : bedPoints) {
            if (reached(t.x, t.y, 2)) continue;
            any = true;
            long long best = -1, bestD2 = 1LL << 60;
            for (int cy = 0; cy < gh; cy++)
                for (int cx = 0; cx < gw; cx++) {
                    if (dist[(size_t)cy * gw + cx] < 0) continue;
                    const long long dx = cx * CELL + CELL / 2 - (long long)t.x, dy = cy * CELL + CELL / 2 - (long long)t.y;
                    if (dx * dx + dy * dy < bestD2) bestD2 = dx * dx + dy * dy, best = (long long)cy * gw + cx;
                }
            if (best < 0) continue;
            const int bx = (int)((best % gw) * CELL / TS), by = (int)((best / gw) * CELL / TS);
            carvePath((int)(t.x / TS), (int)(t.y / TS), bx, by, tileSolid(tile[by][bx]) ? groundOf : tile[by][bx]);
        }
        onPlateau = true;
        for (const V2& t : topPoints) {
            if (reached(t.x, t.y, 1)) continue;
            any = true;
            long long best = -1, bestD2 = 1LL << 60;
            for (int cy = 0; cy < gh; cy++)
                for (int cx = 0; cx < gw; cx++) {
                    if (dist[(size_t)cy * gw + cx] < 0 || plat[cy * CELL / TS][cx * CELL / TS] != 1) continue;
                    const long long dx = cx * CELL + CELL / 2 - (long long)t.x, dy = cy * CELL + CELL / 2 - (long long)t.y;
                    if (dx * dx + dy * dy < bestD2) bestD2 = dx * dx + dy * dy, best = (long long)cy * gw + cx;
                }
            if (best < 0) continue;
            carvePath((int)(t.x / TS), (int)(t.y / TS), (int)((best % gw) * CELL / TS), (int)((best / gw) * CELL / TS), T_SNOW);
        }
        onPlateau = false;
        if (!any) break;
    }
    flood(arrive);
    for (const V2& t : targets)
        if (!reached(t.x, t.y, 2)) repairLeft++;
    // trees, rocks and the like standing in water or on a cliff are stuck: nobody can reach or use them, so they go
    props.erase(std::remove_if(props.begin(), props.end(),
                               [&](const Prop& p) {
                                   const int tx = (int)(p.x / TS), ty = (int)((p.y - 1.f) / TS);
                                   return clearable(p.kind) && tx >= 0 && ty >= 0 && tx < MW && ty < MH && tileSolid(tile[ty][tx]);
                               }),
                props.end());
    // resource nodes that are still cut off are not worth keeping
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const ResNode& n) { return !reached(n.x, n.y, 2); }), nodes.end());
    return repairLeft;
}

// The mountains' ledges (the plateau pass, tune.mLedges). repairReach opens ways to every ramp foot, but a corner of ground can still be walled off for good (a solid left
// by something that cannot be cleared, a pinch no corridor fits through). A ledge none of whose ramps the hunter can walk to from the hub, on the 8 px cells and with the 4 px
// body the game uses, is no ledge: its top and its ramps go back to plain ground (plat = 0, no lip strips) and its rock face stays as a band of cliff. Returns how many.
inline int World::levelStrandedLedges() {
    if (mapId != B_MOUNTAIN) return 0;
    long any = 0;
    for (int y = 0; y < MH && !any; y++)
        for (int x = 0; x < MW; x++)
            if (plat[y][x] == 1) { any = 1; break; }
    if (!any) return 0;
    constexpr int CELL = 8;
    const int gw = MW * TS / CELL, gh = MH * TS / CELL;
    std::vector<char> seen((size_t)gw * gh, 0);
    std::vector<int> q;
    auto pas = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < gw && cy < gh && !blocked(cx * CELL + CELL / 2.f, cy * CELL + CELL / 2.f, 4.f); };
    const int hcx = MAPS[mapId].hubTx * 2, hcy = MAPS[mapId].hubTy * 2;
    if (!pas(hcx, hcy)) return 0;
    seen[(size_t)hcy * gw + hcx] = 1, q.push_back(hcy * gw + hcx);
    for (size_t h = 0; h < q.size(); h++) {
        const int cx = q[h] % gw, cy = q[h] / gw;
        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (auto& o : d4) {
            const int nx = cx + o[0], ny = cy + o[1];
            if (pas(nx, ny) && !seen[(size_t)ny * gw + nx]) seen[(size_t)ny * gw + nx] = 1, q.push_back(ny * gw + nx);
        }
    }
    std::vector<char> done((size_t)MW * MH, 0);
    int levelled = 0;
    for (int y0 = 0; y0 < MH; y0++)
        for (int x0 = 0; x0 < MW; x0++) {
            if (plat[y0][x0] != 1 || done[(size_t)y0 * MW + x0]) continue;
            std::vector<int> cells{y0 * MW + x0};
            done[(size_t)y0 * MW + x0] = 1;
            for (size_t h = 0; h < cells.size(); h++) {
                const int cx = cells[h] % MW, cy = cells[h] / MW;
                const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (auto& o : d4) {
                    const int nx = cx + o[0], ny = cy + o[1];
                    if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || plat[ny][nx] != 1 || done[(size_t)ny * MW + nx]) continue;
                    done[(size_t)ny * MW + nx] = 1;
                    cells.push_back(ny * MW + nx);
                }
            }
            bool ok = false;
            for (int c : cells) {  // a ramp below a bottom edge: its two tiles and the two below them, any cell the hub's flood reached
                const int x = c % MW, y = c / MW;
                if (y + 1 >= MH || plat[y + 1][x] != 2) continue;
                for (int ty = y + 1; ty <= y + 4 && ty < MH && !ok; ty++)
                    for (int a = 0; a < 2 && !ok; a++)
                        for (int b = 0; b < 2; b++) ok = ok || (pas(x * 2 + a, ty * 2 + b) && seen[(size_t)(ty * 2 + b) * gw + x * 2 + a]);
            }
            if (ok) continue;
            levelled++;
            for (int c : cells) {
                const int x = c % MW, y = c / MW;
                if (y + 1 < MH && plat[y + 1][x] == 2)
                    for (int k = 1; k <= 2 && y + k < MH; k++) plat[y + k][x] = 0;
                plat[y][x] = 0;
                edge[y][x] = 0;
            }
        }
    return levelled;
}
