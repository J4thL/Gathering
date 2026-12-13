// game_forest_wildlife.cpp - the home forest's ambient life: butterflies that flutter over the meadows by day, songbirds that sit in the oaks and sing (and burst out of the
// crown when the hunter comes close), and leaves that let go of the oaks and tumble down. None of it is huntable and none of it drops anything: it is scenery that reacts.
// (The sprites are art/forest_wildlife_art.hpp; the dev slider "forest wildlife" scales how much of it there is, 0 = none, the old quiet forest.)
//
// Where things are is a function of the map and the clock only (hashed cells for the butterflies, the trees' own positions for the birds and the leaves), so nothing is
// stored or saved; the one thing that is remembered is when a creature was last frightened (g_crit), and everything after that is a timeline measured from that moment.
// A hunter who stands still is hard to notice, walking is heard, a sprint more so. The birds' songs are heard too: each chirp the sprite sings is voiced (S_TWEET), softer
// the further off the bird is.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include "core/game.hpp"
#include "core/logic_util.hpp"

namespace {
struct Crit {
    float scareT = -1e9f;      // when it was frightened
    float dx = 1.f, dy = 0.f;  // the way it went (away from the hunter)
    int lastChirp = -1;        // the last song cycle that was voiced (birds)
};
std::unordered_map<uint64_t, Crit> g_crit;
int g_critMap = -1;
float g_lastTweet = -1e9f, g_lastFlush = -1e9f;

inline uint64_t ckey(int kind, int a, int b) { return ((uint64_t)kind << 56) ^ ((uint64_t)(uint32_t)(a + 8192) << 28) ^ (uint64_t)(uint32_t)(b + 8192); }
inline float h01(uint32_t h, int sh) { return (float)((h >> sh) & 255u) / 255.f; }
}  // namespace

void Game::drawForestWildlife(int tx0, int ty0, int tx1, int ty1) {
    if ((world.mapId != B_HOME && world.mapId != B_HOMESTEAD) || interior >= 0 || delve >= 0) return;
    const float wk = clampf(world.tune.forestWildlife, 0.f, 1.f);
    if (wk < 0.02f) return;
    if (g_critMap != world.mapId) { g_crit.clear(); g_critMap = world.mapId; }
    if (g_crit.size() > 600)
        for (auto it = g_crit.begin(); it != g_crit.end();) it = (timeAcc - it->second.scareT > 120.f) ? g_crit.erase(it) : std::next(it);
    const float t = timeAcc, day = daylight();
    const float x0 = (float)(tx0 * TS), y0 = (float)(ty0 * TS), x1 = (float)((tx1 + 1) * TS), y1 = (float)((ty1 + 1) * TS);
    const float fair = (1.f - clampf(stormK * 2.5f, 0.f, 1.f)) * (1.f - clampf(galeK * 3.f, 0.f, 1.f));  // butterflies and birds sit out rain and gales
    const float dayK = clampf((day - 0.45f) / 0.25f, 0.f, 1.f) * fair;
    const float hear = !p.walking && !p.sprinting ? 0.6f : p.sprinting ? 1.5f : 1.f;  // how far the hunter is heard: standing still is quiet, a sprint loud
    auto forestAt = [&](float x, float y) { return world.mapId == B_HOMESTEAD || world.biomeAtPos(x, y) == B_HOME; };

    // ---- butterflies: a few over every other meadow cell, drifting on lazy loops at knee height, each pair with its own kind; they scatter when the hunter comes close
    if (dayK > 0.02f) {
        const int BC = 96;
        for (int ccy = std::max(0, (int)y0 / BC - 1); ccy <= (int)y1 / BC; ccy++)
            for (int ccx = std::max(0, (int)x0 / BC - 1); ccx <= (int)x1 / BC; ccx++) {
                const uint32_t h = hash2(ccx, ccy, 7311u);
                if ((h & 7u) >= 3u) continue;
                const float ax = (float)(ccx * BC + 30 + (int)((h >> 4) % 36u)), ay = (float)(ccy * BC + 30 + (int)((h >> 10) % 36u));
                const int atx = (int)(ax / TS), aty = (int)(ay / TS);
                if (atx < 0 || aty < 0 || atx >= MW || aty >= MH || !forestAt(ax, ay)) continue;
                const uint8_t tt = world.tile[aty][atx];
                if (!(tt == T_GRASS || tt == T_DARK) || world.solid[aty][atx]) continue;  // meadows and glades only: not the water, the trails or the deep forest floor
                Crit& c = g_crit[ckey(1, ccx, ccy)];
                const int n = 1 + (int)((h >> 6) % 3u);
                float dt = t - c.scareT;
                for (int i = 0; i < n; i++) {
                    const float u = t * (0.48f + 0.07f * i) + ((h >> (12 + i * 3)) & 7u) * 0.9f;
                    float x = ax + 34.f * sinf(0.6f * u + i) + 10.f * sinf(1.9f * u + 1.f), y = ay + 22.f * sinf(0.47f * u + 0.8f * i) + 7.f * sinf(2.3f * u);
                    float z = 9.f + 6.f * sinf(1.1f * u + i);
                    if (dt >= 12.f && hypotf(x - p.pos.x, y - p.pos.y) < 40.f * hear) {
                        c.scareT = t; c.dx = x - p.pos.x; c.dy = y - p.pos.y;
                        const float d = std::max(1.f, hypotf(c.dx, c.dy));
                        c.dx /= d; c.dy /= d; dt = 0.f;
                    }
                    float al = 1.f;
                    if (dt >= 0.f && dt < 13.f) {  // up and away for a moment, gone for a while, then back
                        const float k = std::min(dt, 2.5f) * 46.f;
                        x += c.dx * k; y += c.dy * k; z += std::min(dt, 2.5f) * 10.f;
                        al = dt < 1.3f ? 1.f : dt < 2.5f ? 1.f - (dt - 1.3f) / 1.2f : dt < 12.f ? 0.f : dt - 12.f;
                    }
                    al *= dayK * wk;
                    if (al <= 0.02f || x < x0 - 8.f || x > x1 + 8.f || y - z < y0 - 8.f || y - z > y1 + 8.f) continue;
                    const int var = (int)((h >> (8 + i * 2)) % 3u), fr = ((int)(t * (dt >= 0.f && dt < 2.5f ? 26.f : 15.f) + i * 3)) & 7;
                    fillRect((int)x - camX - 1, (int)y - camY, 3, 1, RGBA(0, 0, 0, (int)(34 * al)));  // its shadow on the grass
                    swWild.push_back({&A.butterfly[var][fr], x, y - z, y + 6.f, al, false});
                }
            }
    }

    // ---- the oaks: songbirds in the crowns and leaves coming down. Props are sorted by y, so the visible band is found by a search
    const bool wantBirds = dayK > 0.02f;
    const float leafAmp = 0.35f + 0.65f * (1.f - clampf(stormK * 1.5f, 0.f, 0.8f));
    for (auto it = std::lower_bound(world.props.begin(), world.props.end(), y0 - 24.f, [](const Prop& a, float y) { return a.y < y; }); it != world.props.end() && it->y <= y1 + 90.f; ++it) {
        const Prop& pr = *it;
        if ((pr.kind != P_OAK0 && pr.kind != P_OAK1) || pr.x < x0 - 40.f || pr.x > x1 + 40.f) continue;
        const int ov = oakVariantFor((int)(pr.x / TS), (int)(pr.y / TS));
        if (ov == 4 || ov == 5) continue;  // a sapling has no crown to speak of, a dead oak no leaves
        const uint32_t h = hash2((int)pr.x, (int)pr.y, 4417u);
        const float crown = (float)A.oak[ov][0].ay;  // how tall it stands: the crown is up there
        // leaves: each tree lets one go now and then, which drifts down on a sway and fades as it lands
        if ((h & 3u) != 0u) {
            const float period = 8.f + (float)((h >> 4) % 13u), off = (float)((h >> 9) % 97u), fall = 3.4f;
            const float ta = t + off, age = fmodf(ta, period);
            const int cyc = (int)floorf(ta / period);
            if (age < fall && (hash2(cyc, (int)pr.x * 31 + (int)pr.y, 99u) % 100u) < (uint32_t)(60.f * leafAmp)) {
                const uint32_t hh = hash2(cyc, (int)pr.x + (int)pr.y * 7, 123u);
                const float u = age / fall, sx = pr.x + (h01(hh, 0) - 0.5f) * 30.f, sy = pr.y - crown * (0.45f + 0.35f * h01(hh, 8)), gy = pr.y + 5.f + 7.f * h01(hh, 16);
                const float x = sx + 12.f * sinf(age * 2.1f + h01(hh, 24) * 6.28f) + (6.f + 16.f * windGust + 8.f * wind) * u * u;
                const float y = sy + (gy - sy) * u * (0.55f + 0.45f * u);
                const float al = (u < 0.08f ? u / 0.08f : u > 0.88f ? (1.f - u) / 0.12f : 1.f) * wk * (0.45f + 0.55f * std::max(day, 0.35f));
                if (al > 0.02f && x >= x0 - 8.f && x <= x1 + 8.f && y >= y0 - 8.f && y <= y1 + 8.f) {
                    const int var = (int)(hh >> 3) % 3, fr = ((int)(age * 7.f + h01(hh, 12) * 6.f)) % fwl::LEAF_FR;
                    swWild.push_back({&A.leafFx[var][fr], x, y, gy + 3.f, al, (hh & 1u) != 0u});
                }
            }
        }
        // songbirds: about one oak in six has one in its crown by day. It hops between two perches, sings now and then, and flies off when the hunter is near
        if (wantBirds && (h >> 13) % 6u == 0u && forestAt(pr.x, pr.y)) {
            Crit& c = g_crit[ckey(2, (int)pr.x, (int)pr.y)];
            const int var = (int)((h >> 17) % 3u);
            const bool mirror = (h & 0x80000u) != 0u;
            float bx = pr.x + (mirror ? -1.f : 1.f) * (4.f + 5.f * h01(h, 20)), by = pr.y - crown * (0.74f + 0.1f * h01(h, 4));
            const float dist = hypotf(bx - p.pos.x, pr.y - p.pos.y);
            float dt = t - c.scareT;
            if (dt >= 40.f && dist < 74.f * hear) {  // flushed
                c.scareT = t; c.dx = bx - p.pos.x; c.dy = pr.y - p.pos.y - 22.f;
                const float d = std::max(1.f, hypotf(c.dx, c.dy));
                c.dx /= d; c.dy /= d; dt = 0.f;
                if (dist < 140.f && t - g_lastFlush > 0.6f) { audio.play(S_RUSTLE, 0.12f * wk, 0.1f); g_lastFlush = t; }
            }
            if (dt >= 0.f && dt < 41.f) {
                float al = dt < 2.6f ? 1.f : dt < 40.f ? 0.f : dt - 40.f;  // in the air for a while, gone, then back on its branch
                if (dt < 2.6f) {  // off over the trees on a climbing line, the wings beating
                    const float k = dt * 78.f;
                    const float fx = bx + c.dx * k, fy = by + c.dy * k - dt * 22.f + 3.f * sinf(dt * 9.f);
                    const int fr = fwl::BIRD_FLY0 + ((int)(dt * 16.f)) % fwl::BIRD_FLYN;
                    if (al > 0.02f && fx >= x0 - 12.f && fx <= x1 + 12.f && fy >= y0 - 40.f && fy <= y1 + 12.f) swWild.push_back({&A.forestBird[var][fr], fx, fy, pr.y + 80.f, wk, c.dx < 0.f});
                    continue;
                }
                if (dt < 40.f) continue;  // (it is far away)
                if (bx < x0 - 12.f || bx > x1 + 12.f || by < y0 - 40.f || by > y1 + 12.f) continue;
                swWild.push_back({&A.forestBird[var][fwl::BIRD_PERCH], bx, by, pr.y + 80.f, al * wk * dayK, mirror});
                continue;
            }
            // perched: a song every so often (the sprite opens its beak for the length of a phrase and the phrase is voiced with it)
            const float per = 7.f + 9.f * h01(h, 24), po = h01(h, 28) * 40.f, ts = t + po;
            const int cn = (int)floorf(ts / per);
            const bool sing = fmodf(ts, per) < 0.9f;  // a phrase of a little under a second
            if (sing && c.lastChirp != cn) {
                c.lastChirp = cn;
                const float d = hypotf(bx - p.pos.x, pr.y - p.pos.y);
                if (d < 260.f && t - g_lastTweet > 0.5f && dayK > 0.3f) {
                    audio.playPitch(S_TWEET, 0.2f * wk * (1.f - d / 280.f), 0.8f + 0.7f * h01(h, 12) + 0.15f * var);
                    g_lastTweet = t;
                }
            }
            const bool open = sing && fmodf(ts, 0.3f) < 0.15f;
            const bool hop = fmodf(t * 0.37f + h01(h, 2) * 9.f, 5.f) < 0.12f;  // a hop between two spots now and then
            if (hop) bx += mirror ? -2.f : 2.f, by -= 1.f;
            if (bx < x0 - 12.f || bx > x1 + 12.f || by < y0 - 40.f || by > y1 + 12.f) continue;
            swWild.push_back({&A.forestBird[var][open ? fwl::BIRD_CHIRP : fwl::BIRD_PERCH], bx, by, pr.y + 80.f, wk * dayK, mirror});
        }
    }
}
