// homestead_render.cpp - drawing the Homestead: ground pieces, y-sorted buildings / crops / animals, roofs, the build ghost, lights, portal effect.
#include <algorithm>
#include <cmath>
#include "core/game.hpp"

static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
namespace {
inline bool onScreen(int tx, int ty, int w, int h, int camX, int camY) {
    return (tx + w) * TS >= camX - 8 && tx * TS <= camX + LW + 8 && (ty + h) * TS >= camY - 40 && ty * TS <= camY + LH + 70;
}
}  // namespace

void Game::ensureDomArt() {
    if (A.Dom.built || !ren) return;
    buildDomBank(ren, A.Dom);
    A.Dom.built = true;
}

void Game::drawHomesteadGround() {
    for (auto& pc : hs.pieces) {
        const HPieceDef& D = HPDEF[pc.kind];
        if (!onScreen(pc.tx, pc.ty, pc.w(), pc.h(), camX, camY)) continue;
        if (D.layer == HL_GROUND) {
            const int sx = pc.tx * TS - camX, sy = pc.ty * TS - camY;
            switch (pc.kind) {
                case HP_FLOOR_WOOD: sprS(A.H.floorWood[pc.rot & 1], sx, sy); break;
                case HP_FLOOR_STONE: sprS(A.H.floorStone, sx, sy); break;
                case HP_FOUNDATION: sprS(A.H.foundation, sx, sy); break;
                case HP_BRIDGE: sprS(A.H.bridge[pc.rot & 1], sx, sy); break;
                case HP_PLOT: {  // neighbouring plots join into one bed
                    auto plotAt = [&](int dx, int dy) { const HPiece* q = hsAt(pc.tx + dx, pc.ty + dy, HL_GROUND); return q && q->kind == HP_PLOT; };
                    sprS(A.H.plot[pc.water > 0.3f ? 1 : 0][(plotAt(0, -1) ? 1 : 0) | (plotAt(1, 0) ? 2 : 0) | (plotAt(0, 1) ? 4 : 0) | (plotAt(-1, 0) ? 8 : 0)], sx, sy);
                    break;
                }
                case HP_HOLE: {  // neighbouring holes join into one trench
                    auto hole = [&](int dx, int dy) { const HPiece* q = hsAt(pc.tx + dx, pc.ty + dy, HL_GROUND); return q && q->kind == HP_HOLE; };
                    sprS(A.H.hole[(hole(0, -1) ? 1 : 0) | (hole(1, 0) ? 2 : 0) | (hole(0, 1) ? 4 : 0) | (hole(-1, 0) ? 8 : 0)], sx, sy);
                    break;
                }
                case HP_POND: break;  // a pond is a water tile: the world draws it like any other water, so ponds merge with each other and with lakes and streams
            }
        } else if (pc.kind == HP_PEN) {  // trampled dirt inside the paddock
            for (int y = pc.ty + 1; y < pc.ty + pc.h() - 1; y++)
                for (int x = pc.tx + 1; x < pc.tx + pc.w() - 1; x++) fillRect(x * TS - camX, y * TS - camY, TS, TS, RGBA(120, 88, 50, 70));
        }
    }
}

void Game::drawHsPiece(const HPiece& pc, int sub, float alpha) {
    const HPieceDef& D = HPDEF[pc.kind];
    const float x0 = pc.tx * (float)TS, y0 = pc.ty * (float)TS, w = pc.w() * (float)TS, h = pc.h() * (float)TS;
    auto fenceLike = [&](int x, int y) {
        const HPiece* q = hsAt(x, y, HL_OBJECT);
        return q && (q->kind == HP_FENCE || q->kind == HP_GATE || q->kind == HP_PEN);
    };
    auto isWall = [&](int x, int y) {
        const HPiece* q = hsAt(x, y, HL_OBJECT);
        return q && q->kind == pc.kind;
    };
    auto vertical = [&](int x, int y) {
        const bool ew = fenceLike(x - 1, y) || fenceLike(x + 1, y), ns = fenceLike(x, y - 1) || fenceLike(x, y + 1);
        return ew ? false : (ns ? true : (pc.rot & 1) != 0);
    };
    switch (pc.kind) {
        case HP_WALL_WOOD: case HP_WALL_STONE: {
            const int m = pc.kind == HP_WALL_STONE ? 1 : 0;
            sprW(A.H.wall[m][isWall(pc.tx, pc.ty - 1) ? 1 : 0], x0 + 8, y0 + 16, false, alpha);
            break;
        }
        case HP_FENCE: sprW(A.H.fence[vertical(pc.tx, pc.ty) ? 1 : 0], x0 + 8, y0 + 16, false, alpha); break;
        case HP_GATE: sprW(A.H.gate[vertical(pc.tx, pc.ty) ? 1 : 0][pc.open ? 1 : 0], x0 + 8, y0 + 16, false, alpha); break;
        case HP_DOOR: sprW(A.H.door[pc.open ? 1 : 0], x0 + 8, y0 + 16, false, alpha); break;
        case HP_PEN: {
            auto ring = [&](int x, int y) {
                if (x == pc.tx + (pc.w() - 1) / 2 && y == pc.ty + pc.h() - 1) return;  // the gap
                const bool vert = (x == pc.tx || x == pc.tx + pc.w() - 1) && y > pc.ty && y < pc.ty + pc.h() - 1;
                sprW(A.H.fence[vert ? 1 : 0], x * (float)TS + 8, y * (float)TS + 16, false, alpha);
            };
            if (sub > 0) ring((sub - 1) % MW, (sub - 1) / MW);
            else if (sub < 0)
                for (int y = pc.ty; y < pc.ty + pc.h(); y++)
                    for (int x = pc.tx; x < pc.tx + pc.w(); x++)
                        if (x == pc.tx || y == pc.ty || x == pc.tx + pc.w() - 1 || y == pc.ty + pc.h() - 1) ring(x, y);
            break;
        }
        case HP_SHED: case HP_HOUSE: case HP_BARN: case HP_COOP: case HP_WORKSHOP: case HP_WAREHOUSE:
            sprW(A.H.building[pc.kind][pc.rot & 1], x0 + w / 2, y0 + h, false, alpha);
            if (pc.kind == HP_WORKSHOP && alpha >= 1.f) sprW(A.fire[(int)(timeAcc * 9) % 3], x0 + w - 10, y0 + h - 4);
            break;
        case HP_MILL: case HP_DAIRY: case HP_KETTLE: case HP_SMOKER: case HP_OVEN: case HP_SAWMILL: case HP_SMELTER:
            sprW(A.H.machine[pc.kind - HP_MILL][pc.rot & 1][pc.mq > 0 && alpha >= 1.f ? ((int)(timeAcc * 4.f + pc.id) & 1) : 0], x0 + w / 2, y0 + h, false, alpha);
            break;
        case HP_GREENHOUSE: sprW(A.H.greenhouse[pc.rot & 1], x0 + 1, y0 + h, false, alpha); break;
        case HP_WELL: sprW(A.H.well, x0 + 16, y0 + h, false, alpha); break;
        case HP_CAMPFIRE: sprW(A.R.campfire[(int)(timeAcc * 9 + pc.id) % 3], x0 + 8, y0 + 14, false, alpha); break;
        case HP_BENCH: sprW(A.T.bench, x0 + w / 2, y0 + 14, false, alpha); break;
        case HP_PLANTER: sprW(A.T.planter, x0 + 8, y0 + 14, false, alpha); break;
        case HP_BARREL: sprW(A.barrel, x0 + 8, y0 + 14, false, alpha); break;
        case HP_SCARECROW: sprW(A.H.scarecrow, x0 + 8, y0 + 15, false, alpha); break;
        case HP_SIGN: sprW(A.sign, x0 + 8, y0 + 14, false, alpha); break;
        case HP_LAMP: sprW(A.T.lamp, x0 + 8, y0 + 14, false, alpha); break;
        case HP_TORCH: sprW(A.D.torch[((int)(timeAcc * 8.f + pc.id)) % 3], x0 + 8, y0 + 14, false, alpha); break;
        case HP_TROPHY: {  // a board with a plaque for each trophy: the three groups in rows, three tiers across; lit when earned
            const int bx = (int)x0 - camX, by = (int)y0 - camY - 18;
            const int a = (int)(255 * alpha);
            fillRect(bx, by, (int)w, 32, RGBA(58, 36, 22, a));
            fillRect(bx + 2, by + 2, (int)w - 4, 28, RGBA(150, 100, 60, a));
            fillRect(bx + 2, by + 2, (int)w - 4, 1, RGBA(190, 140, 90, a));
            static const u32 TIER[3] = {HEX(0xb8763a), HEX(0xcfd2d8), HEX(0xf2c94c)};  // bronze, silver, gold
            for (int t = 0; t < TROPHY_COUNT; t++) {
                const int r = t / 3, c = t % 3;
                const bool got = trophyMask >> t & 1;
                const u32 col = got ? TIER[c] : HEX(0x4a3322);
                const int px = bx + 6 + c * 19, py = by + 5 + r * 6;
                fillRect(px, py, 14, 4, RGBA(col >> 16 & 255, col >> 8 & 255, col & 255, a));
                if (got) fillRect(px + 1, py, 12, 1, RGBA(255, 255, 255, a / 3));
            }
            break;
        }
        case HP_ROOF: sprW(A.H.roof, x0, y0, false, alpha); break;
        default: break;
    }
    (void)D;
}

void Game::drawHsCrop(const HPiece& pc) {
    if (pc.crop < 0 || pc.crop >= CR_COUNT) return;
    const float x = pc.tx * (float)TS + 8, y = pc.ty * (float)TS + 14;
    sprW(A.H.crop[pc.crop][std::max(0, std::min(CROP_STAGES - 1, pc.stage))], x, y, false, 1.f, sinf(timeAcc * 1.7f + pc.id) * (pc.stage >= 2 ? 1.5f : 0.f), true);
    if (pc.stage >= CROP_STAGES - 1 && fmodf(timeAcc * 0.9f + pc.id * 0.37f, 2.4f) < 0.2f)  // ripe: a glint
        fillRect((int)x - camX + 4, (int)y - camY - 12, 2, 2, RGBA(255, 240, 150, 230));
}

void Game::drawHsAnimal(const HAnimal& a) {
    ensureDomArt();
    const DomDef& D = DOMS[a.kind];
    if (a.kind == DA_MOUNT) {  // a raised wild animal: its own species art, a baby drawn smaller
        if (a.ridden || a.away) return;  // the rider (or the follower code, companion.cpp) draws it
        if (ren) ensureRichBank(ren, A, a.species, 0, a.tier);
        const RichAnimal* rb = A.rich[a.species].get();
        const AnimalClips* ac = animalClips(a.species);
        if (!rb || !ac) return;
        const int st = a.state == 1 ? AN_WALK : (a.state == 2 ? AN_EAT : AN_IDLE);
        const int fr = std::min((int)(a.animT * (st == AN_WALK ? 6.f : 2.f)) % std::max(1, ac->poses[st]), ac->poses[st] - 1);
        Spr s = rb->s[2 * a.tier][std::max(0, std::min((int)AV_VIEWS - 1, a.face8))][st][fr];
        if (!s.ok()) return;
        if (!a.adult(D)) s.sc *= 0.5f + 0.5f * std::min(1.f, a.age / a.growSec(D));
        sprW(s, a.px, a.py, false, 1.f);
        return;
    }
    ensureDomArt();
    const bool adult = a.adult(D);
    const int st = a.state == 1 ? DS_WALK : a.state == 2 ? DS_EAT : DS_IDLE;
    const int fr = (int)(a.animT * (st == DS_WALK ? 6.f : 2.f)) % DS_FRAMES[st];
    Spr s = A.Dom.get(a.kind, a.face8, st, fr);
    if (!s.ok()) return;
    if (!adult) s.sc *= 0.55f + 0.45f * std::min(1.f, a.age / a.growSec(D));
    {
        const bool shaded = shadeBegin(s, a.px, a.py, 0.75f);
        sprW(s, a.px, a.py, false, 1.f);
        if (shaded) shadeEnd(s);
    }
    if (a.stock > 0) icon(A.matIcon[D.product], (int)a.px - camX, (int)a.py - camY - (int)(26 * s.sc) - 2 + (int)(sinf(timeAcc * 4.f) * 1.5f), 10);
}

void Game::drawHsRoofs() {
    if (!inHomestead()) return;
    const int ptx = (int)floorf(p.pos.x / TS), pty = (int)floorf(p.pos.y / TS);
    const bool under = hsAt(ptx, pty, HL_ROOF) != nullptr;
    for (auto& pc : hs.pieces) {
        if (pc.kind != HP_ROOF || !onScreen(pc.tx, pc.ty, 1, 1, camX, camY)) continue;
        float al = 0.95f;
        if (under && abs(pc.tx - ptx) <= 6 && abs(pc.ty - pty) <= 5) al = 0.28f;
        drawHsPiece(pc, 0, al);
    }
}

void Game::drawHsOverlay() {
    if (!inHomestead() || !bm.on) return;
    // a faint grid
    for (int x = camX / TS; x <= (camX + LW) / TS + 1; x++) fillRect(x * TS - camX, 0, 1, LH, RGBA(255, 255, 255, 14));
    for (int y = camY / TS; y <= (camY + LH) / TS + 1; y++) fillRect(0, y * TS - camY, LW, 1, RGBA(255, 255, 255, 14));
    if (bm.demolish) {
        HPiece* pc = hsAt(bm.tx, bm.ty, HL_OBJECT);
        if (!pc) pc = hsAt(bm.tx, bm.ty, HL_ROOF);
        if (!pc) pc = hsAt(bm.tx, bm.ty, HL_GROUND);
        const int x = pc ? pc->tx : bm.tx, y = pc ? pc->ty : bm.ty, w = pc ? pc->w() : 1, h = pc ? pc->h() : 1;
        fillRect(x * TS - camX, y * TS - camY, w * TS, h * TS, RGBA(230, 60, 50, 90));
        return;
    }
    HPiece g;
    g.kind = bm.kind;
    g.tx = bm.tx;
    g.ty = bm.ty;
    g.rot = bm.rot & 1;
    const u32 col = bm.valid ? RGBA(70, 220, 90, 90) : RGBA(230, 60, 50, 100);
    const HPieceDef& D = HPDEF[g.kind];
    if (D.layer == HL_GROUND || g.kind == HP_ROOF) fillRect(g.tx * TS - camX, g.ty * TS - camY, g.w() * TS, g.h() * TS, col);
    drawHsPiece(g, g.kind == HP_PEN ? -1 : 0, 0.6f);
    if (D.layer != HL_GROUND && g.kind != HP_ROOF) fillRect(g.tx * TS - camX, g.ty * TS - camY, g.w() * TS, g.h() * TS, col);
}

void Game::drawHsLights(float night, const std::function<void(float, float, float, int)>* litGlow) {
    SDL_Texture* g = A.glowWarm.t;
    const float strength = 0.3f + 0.7f * night;
    if (world.hportal.x > -9999.f && world.hportal.x > camX - 80 && world.hportal.x < camX + LW + 80) {  // the portal always glows
        const float pul = 0.8f + 0.2f * sinf(timeAcc * 2.f);
        SDL_SetTextureAlphaMod(A.glowCool.t, (Uint8)(255 * clampf(0.5f + 0.5f * night, 0, 1) * pul));
        const int sz = (int)(120 * pul);
        SDL_Rect d{(int)world.hportal.x - camX - sz / 2, (int)world.hportal.y - 26 - camY - sz / 2, sz, sz};
        SDL_RenderCopy(ren, A.glowCool.t, nullptr, &d);
        SDL_SetTextureAlphaMod(A.glowCool.t, 255);
    }
    if (!inHomestead()) return;
    for (auto& pc : hs.pieces) {
        const HPieceDef& D = HPDEF[pc.kind];
        if (D.light <= 0 || !onScreen(pc.tx, pc.ty, pc.w(), pc.h(), camX, camY)) continue;
        const float fl = 0.85f + 0.15f * sinf(timeAcc * 10.f + pc.id) + 0.05f * sinf(timeAcc * 23.f + pc.id);
        const float k = (pc.kind == HP_HOUSE || pc.kind == HP_LAMP) ? 0.25f + 0.75f * night : strength;
        const int sz = (int)(D.light * 2.f * fl);
        const float cx = pc.tx * (float)TS + pc.w() * 8.f, cy = pc.ty * (float)TS + pc.h() * 8.f - (pc.kind == HP_LAMP ? 14.f : 2.f);
        if (litGlow && (pc.kind == HP_HOUSE || pc.kind == HP_LAMP)) {  // these cast shadows in the darkness, so their glow must stop at the walls too
            (*litGlow)(cx, cy, (float)sz, (int)(255 * clampf(k * fl, 0, 1)));
            continue;
        }
        SDL_SetTextureAlphaMod(g, (Uint8)(255 * clampf(k * fl, 0, 1)));
        SDL_Rect d{(int)cx - camX - sz / 2, (int)cy - camY - sz / 2, sz, sz};
        SDL_RenderCopy(ren, g, nullptr, &d);
    }
    SDL_SetTextureAlphaMod(g, 255);
}

void Game::drawPortalFx() {
    if (portalFx <= 0) return;
    const float a = clampf(portalFx / 1.4f, 0, 1);
    fillRect(0, 0, LW, LH, RGBA(200, 180, 255, (int)(255 * a * a * a)));
    const int cx = (int)p.pos.x - camX, cy = (int)p.pos.y - 10 - camY;
    for (int r = 0; r < 3; r++) {
        const float rad = (1.f - a) * 90.f + r * 14.f;
        const int al = (int)(220 * a * (1.f - r * 0.25f));
        for (int i = 0; i < 72; i++) {
            const float t = i * 6.2832f / 72.f + timeAcc * (r % 2 ? 1.f : -1.f);
            fillRect(cx + (int)(cosf(t) * rad), cy + (int)(sinf(t) * rad * 0.7f), 2, 2, RGBA(170 + r * 25, 150, 255, al));
        }
    }
}

void Game::drawHsHud() {
    if (!inHomestead()) return;
    if (bestTool(TT_CAN, nullptr) > 0) {  // the watering can's water
        panel(4, 46, 60, 12, HEX(0x33241a));
        icon(itemIcon(itemTool(TL_CAN)), 11, 52, 10);
        bar(18, 49, 42, 6, hs.can / CAN_CAPACITY, HEX(0x4a90d8));
    }
    if (bm.on) {
        // the build bar: what you are placing, whether it can go here (a tick or a cross), its footprint and cost, and the keys
        const int w = 344, x0 = LW / 2 - w / 2, y0 = LH - 42;
        panel(x0, y0, w, 38, HEX(0x33241a));
        if (bm.demolish) {
            text(x0 + 8, y0 + 6, "DEMOLISH", C_RED);
            text(x0 + 56, y0 + 6, "CLICK A PIECE - YOU GET 60% OF IT BACK", C_TEXT, 1, false);
        } else {
            static const char* const TICK[5] = {".....", "....#", "#..#.", ".##..", "..#.."}, *const CROSS[5] = {"#...#", ".#.#.", "..#..", ".#.#.", "#...#"};
            const HPieceDef& D = HPDEF[bm.kind];
            const int fw = std::min((bm.rot & 1) ? D.h : D.w, 6), fh = std::min((bm.rot & 1) ? D.w : D.h, 6);
            const u32 sc = bm.valid ? C_GREEN : C_RED;
            for (int r = 0; r < 5; r++)
                for (int c = 0; c < 5; c++)
                    if ((bm.valid ? TICK : CROSS)[r][c] == '#') fillRect(x0 + 8 + c, y0 + 7 + r, 1, 1, sc);
            text(x0 + 17, y0 + 7, D.name, bm.valid ? C_GOLD : C_RED);
            int gx = x0 + 17 + textW(D.name) + 8;
            for (int fy = 0; fy < fh; fy++)
                for (int fx = 0; fx < fw; fx++) {
                    fillRect(gx + fx * 4, y0 + 6 + fy * 4 - (fh > 2 ? 3 : 0), 3, 3, bm.valid ? ui::BRASS : HEX(0x8a3a2a));
                }
            gx += fw * 4 + 6;
            if (!bm.valid && !bm.why.empty())
                text(gx, y0 + 7, bm.why, C_RED, 1, false);
            else {
                int cx = gx;
                for (int i = 0; i < 3; i++)
                    if (D.mat[i] >= 0 && D.n[i] > 0) cx = chip(cx, y0 + 4, A.matIcon[D.mat[i]], p.mat(D.mat[i]), D.n[i]);
            }
        }
        keyHints(LW / 2, y0 + 28, {{"CLICK", "PLACE"}, {"R", "ROTATE"}, {"X", "DEMOLISH"}, {"B", "MENU"}, {"ESC", "EXIT"}});
    }
}
