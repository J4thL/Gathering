// sprite_overlap_check.cpp - `wildwood --spritecheck [--limit N]`: how often do the world's tall things draw on top of each other?
// For every map it takes each prop that has a picture in the shadow table (trees, rocks, cacti, columns, huts, buildings...) and works out the
// box that picture covers on the ground map (the same anchor the renderer uses; for a tree only the trunk and roots, the lowest 30% and middle 60%). A pair counts as a clash when one box covers more than a share of the
// smaller one. Two trees only clash when their feet are close: crowns overlapping in a forest is how a forest looks.
// It prints a table per map and the pairs of kinds that clash most. It only reports: the exit code is 2 only when --limit N is given and some map has more
// than N heavy clashes (so it can be put in a script once the numbers are down).
// Measured with them: resource nodes and the decor that stands like an object (bushes, stumps, desert rocks, young pines, skulls, buried rocks). Not measured: the ground
// cover (flowers, tufts, pebbles, blades, tracks...), which is meant to overlap.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "core/game.hpp"
#include "core/shadow_casters.hpp"

namespace {

struct Obj {
    float x0, y0, x1, y1;  // the picture's box in world pixels
    float ax, ay;          // the foot (the prop's own anchor)
    int kind;
    bool tree;
    int cls;  // 0 prop, 1 resource node, 2 standing decor (a bush, a stump...)
    std::string nm;  // the name used in the report
    float fx0 = 0, fy0 = 0, fx1 = 0, fy1 = 0;  // the whole picture's box (for a tree x0..x1 is only the trunk)
};

const char* kindName(int k) {
    switch (k) {
        case P_OAK0: case P_OAK1: return "oak";
        case P_PINE: return "pine";
        case P_SNOWPINE: return "snowpine";
        case P_BARETREE: return "baretree";
        case P_DEADTREE0: case P_DEADTREE1: return "deadtree";
        case P_PALM: return "palm";
        case P_WITCHTREE: return "witchtree";
        case P_ROCK0: case P_SANDROCK0: case P_SNOWROCK: return "rock-tiny";
        case P_ROCK1: case P_SANDROCK1: return "rock-small";
        case P_BOULDER: case P_SANDBOULDER: return "boulder";
        case P_CACTUS0: case P_CACTUS1: return "cactus";
        case P_COLUMN: return "column";
        case P_RUINWALL: return "ruinwall";
        case P_ARCH: return "arch";
        case P_LOG: case P_SNOWLOG: return "log";
        case P_HUT: case P_STILTHUT: case P_ICEHUT: return "hut";
        case P_GRAVE: return "grave";
        case P_ICESPIKE: return "icespike";
        case P_CAIRN: return "cairn";
        case P_STANDING: return "standing-stone";
        case P_CRATE: case P_BARREL: return "crate/barrel";
        case P_SIGN: case P_SNOWSIGN: return "sign";
        case P_LAMP: case P_SNOWLAMP: return "lamp";
        case P_BLD0: case P_BLD1: case P_BLD2: case P_BLD3: case P_BLD4: case P_BLD5: return "building";
        case P_SNOWTENT: case P_SNOWTENTOLD: case P_CAMPTENT: return "tent";
        case P_FISHRACK: case P_FIREWOOD: case P_LOOKOUT: return "snow-camp";
        case P_BENCH: case P_WELL: return "town-furniture";
        default: return nullptr;
    }
}

bool isTree(int k) { return isTreeKind(k) || k == P_WITCHTREE; }

// the picture of a prop, if the shadow table knows one (the oaks have their own table, so they are looked up here)
const Spr* sprOf(Game& g, const Prop& p) {
    if (p.kind == P_OAK0 || p.kind == P_OAK1) {
        const int ov = oakVariantFor((int)(p.x / TS), (int)(p.y / TS));
        return &g.A.oak[ov][0];
    }
    const shadowdef::PropShadow* d = shadowdef::propShadow(p.kind);
    if (!d || !d->spr) return nullptr;
    const shadowdef::PropCtx c{g.A, p, 0.f};
    return &d->spr(c);
}


// the picture of a resource node, as the renderer picks it (the ore rocks are drawn in the stone of the biome)
const Spr* nodeSpr(Game& g, const ResNode& n) {
    const int k = n.kind;
    const int om = k == RN_COPPER ? OREM_COPPER : k == RN_ORE ? OREM_IRON : k == RN_SILVER ? OREM_SILVER : k == RN_GOLD ? OREM_GOLD : k == RN_COAL ? OREM_COAL : k == RN_AMBER ? OREM_AMBER : -1;
    if (om >= 0) return &g.A.oreRock[om][g.rockTheme()];
    return k >= RN_VOIDSTONE ? &g.A.D.node[5 + k - RN_VOIDSTONE] : k >= RN_BERRY ? &g.A.H.node[k - RN_BERRY] : k >= RN_COAL ? &g.A.D.node[k - RN_COAL] : &g.A.B.node[k];
}

// the decor that stands like an object (the flowers, tufts, pebbles, blades, tracks, cracks and the like are ground cover and are meant to overlap, so they are left out)
const Spr* decorSpr(Game& g, const Decor& d, const char** name) {
    const int th = g.rockTheme();
    switch (d.kind) {
        case D_BUSH0: case D_BUSH1: {
            *name = "bush";
            const int v = d.kind - D_BUSH0;
            return g.world.mapId == B_HOMESTEAD ? (d.kind == D_BUSH1 ? &g.A.homeBush : &g.A.bush[0]) : th == B_SWAMP ? &g.A.B.swampBush[v] : th == B_SNOW ? &g.A.B.snowBush[v] : th == B_MOUNTAIN ? &g.A.B.mountainBush[v] : &g.A.bush[v];
        }
        case D_DRYBUSH: *name = "drybush"; return &g.A.B.drybush;
        case D_SKULL: *name = "skull"; return &g.A.B.skull;
        case D_DROCK0: case D_DROCK1: case D_DROCK2: case D_DROCK3: *name = "desert-rock"; return &g.A.desertDecor[d.kind - D_DROCK0];
        case D_YOUNGPINE: *name = "youngpine"; return &g.A.B.youngPine;
        case D_BURIEDROCK: *name = "buried-rock"; return &g.A.B.buriedRock[((int)(d.ph * 7.f)) & 3];
        case D_STUMP: *name = "stump"; return g.world.mapId == B_SNOW ? &g.A.B.snowStump[((int)(d.ph * 7.f)) % 3] : &g.A.R.stump;
        default: return nullptr;
    }
}

}  // namespace

int spriteCheck(Game& g, int limit) {
    static const char* const MAPN[B_COUNT] = {"home", "desert", "swamp", "snow", "mountain", "homestead"};
    const float LIGHT = 0.3f, HEAVY = 0.6f;  // the share of the smaller picture that the other covers (ROCK_OVERLAP, which the rock placer uses, is 0.3)
    const float TREE_FEET = 12.f;            // two trees whose feet are closer than this clash
    const int RING = 10;                     // heavy clashes this close to the map edge are counted apart: the border wall is thick on some maps
    const int EDGE = 3;                      // tiles of the map border that are left out (the wall of boulders and trees)
    bool over = false, tableBad = false;
    int cliffTotal = 0;
    {  // the footprint tables of worldgen.hpp (fitRocks) against the real pictures
        bool same = true;
        for (int k = 0; k < 2; k++) { const Spr& s = g.A.B.cactus[k]; same = same && s.w == CACTUS_BOX[k].w && s.h == CACTUS_BOX[k].h && s.ax == CACTUS_BOX[k].ax && s.ay == CACTUS_BOX[k].ay; }
        for (int k = 0; k < ICE_SPIKE_STAGES; k++)
            for (int l = 0; l < 2; l++) { const Spr& s = g.A.iceSpike[k][l]; same = same && s.w == ICESPIKE_BOX[k].w && s.h == ICESPIKE_BOX[k].h && s.ax == ICESPIKE_BOX[k].ax && s.ay == ICESPIKE_BOX[k].ay; }
        if (!same) { printf("SPRITECHECK: the CACTUS_BOX / ICESPIKE_BOX tables in worldgen.hpp no longer match the sprites\n"); over = true; }
    }
    for (int m = 0; m < B_COUNT; m++) {
        g.loadMapWorld(m);
        std::vector<Obj> objs;
        for (const Prop& p : g.world.props) {
            const Spr* s = sprOf(g, p);
            if (!s || !s->ok()) continue;
            if (p.x < EDGE * TS || p.y < EDGE * TS || p.x > g.world.pixW() - EDGE * TS || p.y > g.world.pixH() - EDGE * TS) continue;  // the border wall is meant to be solid
            const float w = s->w * s->sc, h = s->h * s->sc;
            float x0 = p.x - s->ax * s->sc, y0 = p.y - s->ay * s->sc, x1 = x0 + w, y1 = y0 + h;
            const float full0 = x0, full1 = x1, fullY0 = y0, fullY1 = y1;
            if (isTree(p.kind)) {  // a tree is its trunk and roots: the crown is drawn over whatever stands under it, which is how trees look
                x0 = p.x - w * 0.3f, x1 = p.x + w * 0.3f, y0 = y1 - h * 0.3f;
            }
            { FootBox pf; if (propFoot(p.kind, pf) && (s->w != pf.w || s->h != pf.h || s->ax != pf.ax || s->ay != pf.ay)) tableBad = true; }
            const char* kn = kindName(p.kind);
            objs.push_back({x0, y0, x1, y1, p.x, p.y, p.kind, isTree(p.kind), 0, kn ? kn : "kind" + std::to_string(p.kind)});
            objs.back().fx0 = full0, objs.back().fy0 = fullY0, objs.back().fx1 = full1, objs.back().fy1 = fullY1;
        }
        auto addPlain = [&](const Spr* s, float px, float py, int kind, int cls, const std::string& nm) {
            if (!s || !s->ok()) return;
            if (px < EDGE * TS || py < EDGE * TS || px > g.world.pixW() - EDGE * TS || py > g.world.pixH() - EDGE * TS) return;
            const float x0 = px - s->ax * s->sc, y0 = py - s->ay * s->sc;
            objs.push_back({x0, y0, x0 + s->w * s->sc, y0 + s->h * s->sc, px, py, kind, false, cls, nm});
            objs.back().fx0 = x0, objs.back().fy0 = y0, objs.back().fx1 = x0 + s->w * s->sc, objs.back().fy1 = y0 + s->h * s->sc;
        };
        if (!g.world.isDelve()) {
            for (const ResNode& n : g.world.nodes) {
                const Spr* q = nodeSpr(g, n);
                const FootBox f = nodeFoot(n.kind);
                if (q && (q->w != f.w || q->h != f.h || q->ax != f.ax || q->ay != f.ay)) tableBad = true;
                addPlain(q, n.x, n.y, n.kind, 1, std::string("node-") + RES[nodeRes(n.kind)].name);
            }
            for (const Decor& d : g.world.decor) {
                const char* dn = nullptr;
                const Spr* ds = decorSpr(g, d, &dn);
                FootBox f;
                if (ds && (!decorFoot(d.kind, g.world.mapId, f) || ds->w != f.w || ds->h != f.h || ds->ax != f.ax || ds->ay != f.ay)) tableBad = true;
                if (ds) addPlain(ds, d.x, d.y, d.kind, 2, dn);
            }
        }
        std::sort(objs.begin(), objs.end(), [](const Obj& a, const Obj& b) { return a.x0 < b.x0; });
        // the cliffs and plateaus: where does an object's base (its lowest 8 px and its width, a tree's trunk) stand on a cliff face, across the edge of a plateau top, or on a ramp?
        {
            struct Hit { std::string what; int tx, ty; float share; };
            std::map<std::string, int> byKind;
            int onCliff = 0, straddle = 0, onRamp = 0;
            std::vector<Hit> hits;
            for (const Obj& o : objs) {
                const float bx0 = o.x0, bx1 = o.x1, by0 = o.ay - 6.f, by1 = o.ay + 2.f;
                const float area = std::max(1.f, (bx1 - bx0) * (by1 - by0));
                float cliffA = 0.f;
                bool top = false, low = false;
                for (int ty = std::max(0, (int)floorf(by0 / TS)); ty <= std::min(MH - 1, (int)floorf((by1 - 0.01f) / TS)); ty++)
                    for (int tx = std::max(0, (int)floorf(bx0 / TS)); tx <= std::min(MW - 1, (int)floorf((bx1 - 0.01f) / TS)); tx++) {
                        const float iw = std::min(bx1, (tx + 1) * (float)TS) - std::max(bx0, tx * (float)TS), ih = std::min(by1, (ty + 1) * (float)TS) - std::max(by0, ty * (float)TS);
                        if (iw <= 0.f || ih <= 0.f) continue;
                        if (g.world.tile[ty][tx] == T_CLIFF) cliffA += iw * ih;
                        else if (g.world.plat[ty][tx] == 1) top = true;
                        else low = true;
                    }
                const int ftx = std::max(0, std::min(MW - 1, (int)(o.ax / TS))), fty = std::max(0, std::min(MH - 1, (int)(o.ay / TS)));
                const char* why = nullptr;
                if (cliffA / area > 0.25f) why = "on a cliff", onCliff++;
                else if (top && low) why = "across a plateau edge", straddle++;
                else if (g.world.plat[fty][ftx] == 2) why = "on a ramp", onRamp++;
                if (why) { byKind[o.nm + " " + why]++; hits.push_back({o.nm + " " + why, ftx, fty, cliffA / area}); }
            }
            printf("%-9s %-14s %5zu pictures   cliff clashes: %3d on a cliff face, %3d across a plateau edge, %3d on a ramp\n", MAPN[m], "cliffs", objs.size(), onCliff, straddle, onRamp);
            std::vector<std::pair<int, std::string>> top;
            for (auto& kv : byKind) top.push_back({kv.second, kv.first});
            std::sort(top.begin(), top.end(), [](auto& a, auto& b) { return a.first > b.first; });
            for (size_t k = 0; k < top.size() && k < 6; k++) printf("            %4d  %s\n", top[k].first, top[k].second.c_str());
            if (getenv("SPRITECHECK_LIST")) for (const Hit& h : hits) printf("    [%s] %s at tile (%d,%d)\n", MAPN[m], h.what.c_str(), h.tx, h.ty);
            cliffTotal += onCliff + straddle + onRamp;
        }
        // the whole picture over a cliff face: how much of the picture (a crown, a rock's body, a bush) is drawn over cliff tiles
        {
            std::map<std::string, int> byKind;
            int c30 = 0, c50 = 0;  // (c50 is counted into cliffTotal below)
            struct Hit2 { std::string what; int tx, ty; float share; };
            std::vector<Hit2> hits;
            for (const Obj& o : objs) {
                const float area = std::max(1.f, (o.fx1 - o.fx0) * (o.fy1 - o.fy0));
                float ca = 0.f;
                for (int ty = std::max(0, (int)floorf(o.fy0 / TS)); ty <= std::min(MH - 1, (int)floorf((o.fy1 - 0.01f) / TS)); ty++)
                    for (int tx = std::max(0, (int)floorf(o.fx0 / TS)); tx <= std::min(MW - 1, (int)floorf((o.fx1 - 0.01f) / TS)); tx++) {
                        if (g.world.tile[ty][tx] != T_CLIFF) continue;
                        const float iw = std::min(o.fx1, (tx + 1) * (float)TS) - std::max(o.fx0, tx * (float)TS), ih = std::min(o.fy1, (ty + 1) * (float)TS) - std::max(o.fy0, ty * (float)TS);
                        if (iw > 0.f && ih > 0.f) ca += iw * ih;
                    }
                const float sh = ca / area;
                if (sh > 0.3f) c30++;
                if (sh > 0.5f) { c50++; byKind[o.nm]++; hits.push_back({o.nm, (int)(o.ax / TS), (int)(o.ay / TS), sh}); }
            }
            printf("%-9s %-14s %5zu pictures   picture over cliff tiles: %3d over 50%%, %3d over 30%%\n", MAPN[m], "cliff-faces", objs.size(), c50, c30);
            std::vector<std::pair<int, std::string>> top;
            for (auto& kv : byKind) top.push_back({kv.second, kv.first});
            std::sort(top.begin(), top.end(), [](auto& a, auto& b) { return a.first > b.first; });
            for (size_t k = 0; k < top.size() && k < 6; k++) printf("            %4d  %s\n", top[k].first, top[k].second.c_str());
            cliffTotal += c50;
            if (getenv("SPRITECHECK_LIST")) for (const Hit2& h : hits) printf("    [%s] %s covers %.2f cliff at tile (%d,%d)\n", MAPN[m], h.what.c_str(), h.share, h.tx, h.ty);
        }
        // two groups: the tall props among themselves (as before), and everything that involves a resource node or a standing decor
        struct Group { int light = 0, heavy = 0, ring = 0; size_t n = 0; std::map<std::string, int> combos; float wshare = 0.f, wx = 0.f, wy = 0.f; std::string wwhat; } grp[2];
        for (const Obj& o : objs) grp[0].n += o.cls == 0, grp[1].n += o.cls != 0;
        for (size_t i = 0; i < objs.size(); i++)
            for (size_t j = i + 1; j < objs.size() && objs[j].x0 < objs[i].x1; j++) {
                const Obj &a = objs[i], &b = objs[j];
                const float iw = std::min(a.x1, b.x1) - std::max(a.x0, b.x0), ih = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
                if (iw <= 0.f || ih <= 0.f) continue;
                const float aa = (a.x1 - a.x0) * (a.y1 - a.y0), ba = (b.x1 - b.x0) * (b.y1 - b.y0);
                const float share = iw * ih / std::max(1.f, std::min(aa, ba));
                const bool trees = a.tree && b.tree;
                if (trees && std::hypot(a.ax - b.ax, a.ay - b.ay) >= TREE_FEET) continue;
                if ((a.kind >= P_BLD0 && a.kind <= P_BLD5 && b.kind == P_LAMP && a.cls == 0 && b.cls == 0) || (b.kind >= P_BLD0 && b.kind <= P_BLD5 && a.kind == P_LAMP && a.cls == 0 && b.cls == 0)) continue;  // a lamp stands by every door, in front of the wall: on purpose
                if (!trees && share <= LIGHT) continue;
                Group& G = grp[(a.cls != 0 || b.cls != 0) ? 1 : 0];
                const bool isHeavy = share > HEAVY || trees;
                (isHeavy ? G.heavy : G.light)++;
                if (isHeavy && std::min({a.ax, a.ay, g.world.pixW() - a.ax, g.world.pixH() - a.ay}) < RING * TS) G.ring++;
                std::string ka = a.nm, kb = b.nm;
                if (ka > kb) std::swap(ka, kb);
                if (isHeavy) G.combos[ka + " x " + kb]++;
                if (isHeavy && getenv("SPRITECHECK_LIST")) printf("    [%s] %s (%d,%d) x %s (%d,%d) share %.2f\n", MAPN[m], a.nm.c_str(), (int)(a.ax / TS), (int)(a.ay / TS), b.nm.c_str(), (int)(b.ax / TS), (int)(b.ay / TS), share);
                const float score = trees ? 1.f : share;
                if (score > G.wshare) G.wshare = score, G.wx = (a.ax + b.ax) * 0.5f, G.wy = (a.ay + b.ay) * 0.5f, G.wwhat = ka + " x " + kb;
            }
        for (int gi = 0; gi < 2; gi++) {
            Group& G = grp[gi];
            printf("%-9s %-14s %5zu pictures   clashes: %4d heavy (over %.0f%% or tree feet < %.0f px; %d of them within %d tiles of the edge), %4d light (over %.0f%%)\n", MAPN[m], gi ? "nodes+decor" : "props", G.n, G.heavy,
                   HEAVY * 100, TREE_FEET, G.ring, RING, G.light, LIGHT * 100);
            std::vector<std::pair<int, std::string>> top;
            for (auto& kv : G.combos) top.push_back({kv.second, kv.first});
            std::sort(top.begin(), top.end(), [](auto& a, auto& b) { return a.first > b.first; });
            for (size_t k = 0; k < top.size() && k < 6; k++) printf("            %4d  %s\n", top[k].first, top[k].second.c_str());
            if (G.wshare > 0.f) printf("            worst: %s at tile (%d, %d)\n", G.wwhat.c_str(), (int)(G.wx / TS), (int)(G.wy / TS));
            if (limit >= 0 && G.heavy > limit) over = true;
        }
    }
    if (limit >= 0 && cliffTotal > limit) {
        printf("SPRITECHECK: %d objects stand on cliffs or plateau edges, or are drawn mostly over a cliff face (limit %d)\n", cliffTotal, limit);
        over = true;
    }
    if (tableBad) { printf("SPRITECHECK: the nodeFoot / decorFoot / propFoot tables in worldgen.hpp no longer match the sprites\n"); over = true; }
    g.loadMapWorld(B_HOME);
    if (limit >= 0) printf("SPRITECHECK: %s (limit %d heavy clashes per map)\n", over ? "FAILED" : "ok", limit);
    return over ? 1 : 0;
}
