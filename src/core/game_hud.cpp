// game_hud.cpp - biome atmosphere, prompts, minimap, the HUD (hotbar, bars) and the reticle.
#include <cstdio>
#include "core/game.hpp"
#include "core/status_fx.hpp"
#include "npcs/town.hpp"
#include "core/logic_util.hpp"

// ================================================================= HUD
// ================================================================= biome atmosphere
void Game::drawBiomeFx() {
    float day = daylight();
    auto tint = [&](int b, int r, int g, int bl, int a) {
        if (bw[b] > 0.01f) fillRect(0, 0, LW, LH, RGBA(r, g, bl, (int)(a * bw[b])));
    };
    tint(B_DESERT, 255, 196, 90, (int)(30 * (0.35f + 0.65f * day)));  // hot haze, strongest at midday
    tint(B_SWAMP, 52, 86, 60, 46);                                    // green murk
    tint(B_SNOW, 200, 225, 255, (int)(30 * (0.5f + 0.5f * day)));     // cold blue light
    tint(B_MOUNTAIN, 150, 160, 190, 20);                              // thin cool air

    // ground fog / mist: world-anchored puffs so they drift with the map instead of the screen
    float fogK = bw[B_SWAMP] + bw[B_MOUNTAIN] * 0.30f + bw[B_SNOW] * 0.22f;
    if (fogK > 0.02f) {
        float tw = bw[B_SWAMP] + bw[B_MOUNTAIN] + bw[B_SNOW] + 1e-4f;
        int cr = (int)((170 * bw[B_SWAMP] + 215 * bw[B_MOUNTAIN] + 228 * bw[B_SNOW]) / tw);
        int cg = (int)((205 * bw[B_SWAMP] + 218 * bw[B_MOUNTAIN] + 238 * bw[B_SNOW]) / tw);
        int cb = (int)((170 * bw[B_SWAMP] + 232 * bw[B_MOUNTAIN] + 252 * bw[B_SNOW]) / tw);
        const Spr& fogS = world.mapId == B_SWAMP && world.tune.swampDither > 0.5f && A.B.fogD.t ? A.B.fogD : A.B.fog;  // the swamp's mist is dithered when its water is
        SDL_SetTextureColorMod(fogS.t, (Uint8)cr, (Uint8)cg, (Uint8)cb);
        const int cell = 88;
        int gx0 = (camX - 60) / cell - 1, gy0 = (camY - 40) / cell - 1, gx1 = (camX + LW + 60) / cell + 1, gy1 = (camY + LH + 40) / cell + 1;
        for (int gy = gy0; gy <= gy1; gy++)
            for (int gx = gx0; gx <= gx1; gx++) {
                uint32_t h = hash2(gx, gy, 4242);
                // (int) below: added to an unsigned value a negative cell (the map's left / top edge) wrapped to ~4e9 and the puff was lost
                float px = gx * cell + (int)(h & 63) + sinf(timeAcc * 0.11f + (h >> 8 & 255) * 0.05f) * 16.f;
                float py = gy * cell + (int)((h >> 6) & 31) + cosf(timeAcc * 0.09f + (h >> 4 & 255) * 0.05f) * 6.f;
                float pulse = 0.65f + 0.35f * sinf(timeAcc * 0.25f + (h >> 12 & 255) * 0.1f);
                float a = clampf(fogK * pulse * (0.55f + 0.45f * (1.f - 0.5f * day)), 0, 1);
                if (world.mapId == B_SWAMP && world.tune.swampMist > 0.01f)  // the mist pools over the water and thins out over the dry ground
                    a = clampf(a * (1.f + world.tune.swampMist * (2.1f * swampWetness(px, py - 14.f) - 0.55f)), 0.f, 1.f);
                SDL_SetTextureAlphaMod(fogS.t, (Uint8)(a * 255));
                sprS(fogS, (int)px - camX, (int)py - camY);
            }
        SDL_SetTextureAlphaMod(fogS.t, 255);
    }

    // weather particles (more of them in a sandstorm / blizzard)
    const int nActive = std::min((int)flakes.size(), activeFlakes());
    for (int fi = 0; fi < nActive; fi++) {
        const Flake& f = flakes[fi];
        int x = (int)f.x, y = (int)f.y;
        if (bw[B_SNOW] > 0.02f) fillRect(x, y, (f.sz > 0.7f ? 2 : 1) + (int)(3 * galeK), f.sz > 0.7f ? 2 : 1, RGBA(255, 255, 255, (int)(235 * bw[B_SNOW])));
        if (bw[B_DESERT] > 0.02f && f.sz > 0.35f * (1.f - galeK)) fillRect(x, y, 2 + (int)(5 * galeK), 1, RGBA(226, 196, 130, (int)(std::min(1.f, 120.f / 255.f * (1.f + 1.5f * galeK)) * 255.f * bw[B_DESERT])));
        if (bw[B_SWAMP] > 0.02f && f.sz > 0.6f) fillRect(x, y, 1, 1, RGBA(46, 50, 30, (int)(190 * bw[B_SWAMP] * (0.4f + 0.6f * day))));
        if (bw[B_MOUNTAIN] > 0.02f && f.sz > 0.5f) fillRect(x, y, 2, 1, RGBA(225, 228, 238, (int)(100 * bw[B_MOUNTAIN])));
    }
}

void Game::drawBiomeBanner() {
    if (bannerT <= 0 || state != ST_PLAY || delve >= 0) return;  // delves have their own banner
    float k = std::min(1.f, (3.2f - bannerT) * 5.f);  // slide in
    float out = std::min(1.f, bannerT * 2.f);         // and fade out
    if (out < 0.35f) return;
    const BiomeDef& B = BIOME[bannerBiome];
    std::string name = bannerBiome == B_HOME ? "THE WILDWOOD" : B.name;
    const int y = 21 - (int)((1.f - k) * 50);
    // each area has its own picture on the banner's medallion
    const int glyph = bannerBiome == B_DESERT ? ui::G_SUN : bannerBiome == B_SWAMP ? ui::G_DROP : bannerBiome == B_SNOW ? ui::G_SNOW : bannerBiome == B_MOUNTAIN ? ui::G_PEAK : ui::G_LEAF;
    drawBanner(LW / 2, y, name, bannerSub, B.col, glyph, 3.2f - bannerT);
}

void Game::drawPrompt(float wx, float wy, const std::string& key, const std::string& label) {
    int sx = (int)wx - camX, sy = (int)wy - camY + (int)(sinf(timeAcc * 5.f) * 1.5f);
    int w = 20 + textW(label), h = 13;
    int x = sx - w / 2, y = sy - h;
    panel(x, y, w, h, HEX(0x3a2a1a));
    panel(x + 3, y + 2, 9, 9, HEX(0x92693a));
    textC(x + 7, y + 4, key, C_TEXT, 1, false);
    text(x + 16, y + 4, label, C_TEXT);
    fillRect(sx - 1, y + h, 3, 1, UI_BORDER);
    fillRect(sx, y + h + 1, 1, 1, UI_BORDER);
}

// "TO DESERT" over a gate when the hunter is close to it
void Game::drawPortalLabels() {
    for (int i = 0; i < MAPS[world.mapId].nPortals; i++) {
        const Portal& pt = MAPS[world.mapId].portals[i];
        const V2 c(((pt.zone.x0 + pt.zone.x1 + 1) * 0.5f) * TS, ((pt.zone.y0 + pt.zone.y1 + 1) * 0.5f) * TS);
        const float d = dist(p.pos, c);
        if (d > 130.f) continue;
        // sit the label inside the map, a few tiles in from the gap
        const V2 in = pt.side == 0 ? V2(-44, 0) : pt.side == 3 ? V2(44, 0) : pt.side == 1 ? V2(0, -34) : V2(0, 34);
        const int sx = (int)(c.x + in.x) - camX, sy = (int)(c.y + in.y) - camY;
        const std::string s = std::string("TO ") + MAPS[pt.toMap].shortName + (gateOpen[pt.toMap] ? "" : " (SEALED)");
        const int w = textW(s) + 8;
        panel(sx - w / 2, sy - 6, w, 12, HEX(0x2b1d12));
        textC(sx, sy - 2, s, BIOME[pt.toMap].col, 1, false);
    }
}

void Game::drawMinimap() {
    int x = LW - MM_W - 10, y = 6;
    panel(x, y, MM_W + 4, MM_H + 4, HEX(0x2b1d12));
    SDL_Rect d{x + 2, y + 2, MM_W, MM_H};
    SDL_SetTextureAlphaMod(miniTex, 235);
    SDL_RenderCopy(ren, miniTex, nullptr, &d);
    int ox = x + 2, oy = y + 2;
    // fog of war: cells the hunter has not been near yet are covered (row by row, runs of cells in one rectangle)
    if (seen.size() == (size_t)MM_W * MM_H)
        for (int cy = 0; cy < MM_H; cy++)
            for (int cx = 0; cx < MM_W;) {
                if (seen[(size_t)cy * MM_W + cx] == '1') { cx++; continue; }
                int e = cx;
                while (e < MM_W && seen[(size_t)cy * MM_W + e] == '0') e++;
                fillRect(ox + cx, oy + cy, e - cx, 1, HEX(0x1a1410));
                cx = e;
            }
    auto mx = [&](float wx) { return ox + (int)(wx / TS / MM_DIV); };
    auto my = [&](float wy) { return oy + (int)(wy / TS / MM_DIV); };
    // view rectangle
    u32 wc = RGBA(255, 255, 255, 120);
    int vx = mx((float)camX), vy = my((float)camY), vw = std::max(2, LW / TS / MM_DIV), vh = std::max(2, LH / TS / MM_DIV);
    fillRect(vx, vy, vw, 1, wc);
    fillRect(vx, vy + vh, vw, 1, wc);
    fillRect(vx, vy, 1, vh, wc);
    fillRect(vx + vw, vy, 1, vh + 1, wc);
    // shop and elder (home only), and the gates to the other maps in the colour of where they lead
    if (world.mapId == B_HOME) {
        mapIcon(MI_COIN, mx(world.hut.x), my(world.hut.y), 5, C_GOLD);
        for (int k = 0; k < BLD_COUNT; k++) mapIcon(bldMapIcon(k), mx(bldDoorX(k, COX)), my(bldBaseY(k, COY) - 8.f), 5, BUILDINGS[k].roof);
        mapIcon(!questActive ? MI_QUEST_NEW : questReady() ? MI_QUEST_READY : MI_ELDER, mx(world.questGiver.x), my(world.questGiver.y), 5, C_BLUE);
    }
    for (int i = 0; i < MAPS[world.mapId].nPortals; i++) {
        const Portal& pt = MAPS[world.mapId].portals[i];
        mapIcon(MI_PORTAL, ox + (pt.zone.x0 + pt.zone.x1) / 2, oy + (pt.zone.y0 + pt.zone.y1) / 2, 5, BIOME[pt.toMap].col);
    }
    if (inWilds() && bossForBiome(world.mapId) && bossSeen[world.mapId] && bossCool[world.mapId] <= 0) {  // a found lair whose boss is back
        const V2 lp = bossLairPos();
        mapIcon(MI_LAIR, mx(lp.x), my(lp.y), 5, C_RED);
    }
    // discovered landmarks, in their biome's colour
    for (auto& l : world.landmarks)
        if (l.found) fillRect(mx(l.x) - 1, my(l.y) - 1, 2, 2, BIOME[l.biome].col);
    for (auto& c : world.camps)  // lit camps (the checkpoints), in the colour of a fire
        if (c.lit) fillRect(mx(c.x) - 1, my(c.y) - 1, 2, 2, HEX(0xffb347));
    // animals the scouting companion sniffed out: green for game, red for fighters (blinking as the mark runs out)
    for (auto& a : animals)
        if (!a.dead && !a.gone && a.scoutT > 0 && (a.scoutT > 2.f || (((int)(timeAcc * 4)) & 1))) fillRect(mx(a.pos.x), my(a.pos.y), 2, 2, ANIMAL[a.kind].aggro ? C_RED : C_GREEN);
    // carcasses that still hold materials
    for (auto& a : animals)
        if (a.dead && a.totalRemain > 0) {
            if (a.tracked && ((int)(timeAcc * 2)) & 1) {  // a pulsing ring marks the quarry that bled out of sight
                const int rx = mx(a.pos.x) - 2, ry = my(a.pos.y) - 2;
                fillRect(rx, ry, 6, 1, C_GOLD); fillRect(rx, ry + 5, 6, 1, C_GOLD);
                fillRect(rx, ry, 1, 6, C_GOLD); fillRect(rx + 5, ry, 1, 6, C_GOLD);
            }
        }
    // player
    if (((int)(timeAcc * 3)) & 1 || state != ST_PLAY) fillRect(mx(p.pos.x) - 1, my(p.pos.y) - 1, 3, 3, HEX(0xffffff));
    fillRect(mx(p.pos.x), my(p.pos.y), 1, 1, HEX(0x2d5e35));
    // where am I
    const BiomeDef& B = BIOME[curBiome];
    text(x + 2, y + MM_H + 8, curBiome == B_HOME ? "WILDWOOD" : B.name, B.col);
    if (B.climate[0]) text(x + 2, y + MM_H + 15, B.climate, C_DIM);
    text(x + MM_W - textW(S(landmarksFound()) + "/" + S((int)world.landmarks.size())) + 2, y + MM_H + 8, S(landmarksFound()) + "/" + S((int)world.landmarks.size()), C_DIM);
}

void Game::drawHud() {
    if (state == ST_TITLE) return;
    const bool book = state == ST_INVENTORY;  // the pack's book fills the screen: vitals, clock and minimap would only peek out over its tabs
    // ---- floating marker over the elder: "!" = quest available, "?" = ready to turn in
    if (!questActive || questReady()) {
        int qx = (int)world.questGiver.x - camX, qy = (int)world.questGiver.y - camY - 38 + (int)(sinf(timeAcc * 4.f) * 1.5f);
        if (qx > -10 && qx < LW + 10 && qy > -12 && qy < LH + 12)
            text(qx - 3, qy, questActive ? "?" : "!", questActive ? C_GREEN : C_GOLD, 2);
    }
    // ---- context prompts in the world
    if (state == ST_PLAY) drawSpeechBubbles();
    if (state == ST_PLAY && !p.dead) {
        Animal* c = nearestCarcass(26);
        if (c) {
            int sx = (int)c->pos.x - camX, sy = (int)c->pos.y - camY;
            // remaining materials
            int n = 0;
            for (int m = 0; m < M_COUNT; m++)
                if (c->remain[m] > 0) n++;
            int pw = n * 20 + 6;
            int px = sx - pw / 2, py = sy - 46;
            panel(px, py, pw, 21, HEX(0x3a2a1a));
            int cx = px + 3;
            for (int m = 0; m < M_COUNT; m++) {
                if (c->remain[m] <= 0) continue;
                icon(A.matIcon[m], cx + 8, py + 8, 14);
                text(cx + 12, py + 13, S(c->remain[m]), C_TEXT);
                cx += 20;
            }
            if (p.gathering) {
                float f = p.gatherT / ANIMAL[c->kind].gatherTime;
                bar(sx - 14, sy - 22, 28, 4, f, C_GREEN);
            } else
                drawPrompt(c->pos.x, c->pos.y - 22, "E", "HOLD TO GATHER");
        } else if (structNear(24.f)) {
            drawStructPrompt();
        } else {
            HTarget ht;
            if (hsOutranksHarvest()) homesteadPrompt();
            else if (findHarvest(ht)) drawHarvestPrompt();
            else if (homesteadPrompt()) {}
            else if (townPrompt()) {}
            else if (delvePrompt()) {}
            else if (nearQuestGiver()) drawPrompt(world.questGiver.x, world.questGiver.y - 44, "E", "TALK");
        }
    }

    // ---- low health: the screen edges pulse red (and faster the lower it gets); nothing is drawn above 30%
    if (state == ST_PLAY && !p.dead && p.hp < p.maxhp * 0.3f) {
        const float low = 1.f - p.hp / (p.maxhp * 0.3f);  // 0 at the threshold .. 1 at no health
        const float beat = 0.5f + 0.5f * sinf(timeAcc * (4.f + 5.f * low));
        const int a = (int)(25 + (35 + 60 * low) * beat);
        for (int i = 0; i < 4; i++) {  // four soft layers, thicker towards the edge
            const int t = 2 + i * 2;
            const u32 c = RGBA(200, 30, 30, a / (1 + i));
            fillRect(0, 0, LW, t, c);
            fillRect(0, LH - t, LW, t, c);
            fillRect(0, 0, t, LH, c);
            fillRect(LW - t, 0, t, LH, c);
        }
    }
    // ---- top-left vitals
    if (!book) {
    // ---- the portrait: the hunter as they are right now (the same pose as in the world, front on), in a little frame whose colour follows how they feel
    {
        const int pw = 30, ph = 40, ix = 6, iy = 6, iw = 26, ih = 36;
        panel(4, 4, pw, ph, HEX(0x33241a));
        const float hf0 = p.hp / p.maxhp;
        const bool hurtNow = p.sinceHurt < 0.3f, poisoned = pPoisonT > 0, frosty = pSlowT > 0 || pColdT > 0, weak = hf0 < 0.25f;
        const float beat = 0.5f + 0.5f * sinf(timeAcc * 6.f);
        // the backdrop: warm by default, green when poisoned, blue when frozen or slowed, and a red pulse when badly hurt
        u32 top = HEX(0x4a3a2a), low = HEX(0x5c4630), accent = HEX(0x92693a);
        if (poisoned) top = HEX(0x2f4a2a), low = HEX(0x3c5e30), accent = HEX(0x6aa84a);
        else if (frosty) top = HEX(0x2c4358), low = HEX(0x3a5a74), accent = HEX(0x7ab8e0);
        else if (weak) top = HEX(0x4e2420), low = HEX(0x6a2e28), accent = HEX(0xd8443f);
        fillRect(ix, iy, iw, ih / 2, top);
        fillRect(ix, iy + ih / 2, iw, ih - ih / 2, low);
        for (int r = 0; r < 3; r++) fillRect(ix, iy + ih - 4 + r, iw, 1, shadeC(low, 0.9f - r * 0.1f));
        if (weak && !poisoned && !frosty) fillRect(ix, iy, iw, ih, RGBA(216, 68, 63, (int)(30 + 50 * beat)));
        // the hunter, 2x, cropped to the frame
        {
            int st = std::max(0, std::min((int)HS_COUNT - 1, p.anim.state));
            if (riddenMount() && !p.dead && (st == HS_WALK || st == HS_RUN)) st = HS_IDLE;
            const int pose = std::min(p.anim.frame(), hunterPoseCount(st) - 1);
            const Spr& hs = A.hunter[0][st][pose];  // the front view
            if (hs.t) {
                int tw = 0, th = 0;
                SDL_QueryTexture(hs.t, nullptr, nullptr, &tw, &th);
                const float k = tw / (float)std::max(1, hs.w);  // texture pixels per sprite pixel (more in hi-res)
                const int feetY = iy + ih - 3, cxp = ix + iw / 2;
                int sx0 = std::max(0, hs.ax - 6), sw = std::min(13, hs.w - sx0), dy = feetY + 1 - hs.ay * 2, sy0 = 0, sh = hs.h;
                if (dy < iy) {  // taller than the frame: the top of the head is trimmed
                    const int cut = (iy - dy + 1) / 2;
                    sy0 += cut, sh -= cut, dy += cut * 2;
                }
                const SDL_Rect src{(int)(sx0 * k), (int)(sy0 * k), (int)(sw * k), (int)(sh * k)};
                const SDL_Rect dst{cxp - (hs.ax - sx0) * 2, dy, sw * 2, sh * 2};
                SDL_RenderCopy(ren, hs.t, &src, &dst);
            }
        }
        if (hurtNow) fillRect(ix, iy, iw, ih, RGBA(255, 255, 255, (int)(120 * (1.f - p.sinceHurt / 0.3f))));  // a white flash on a hit
        if (p.exhausted) {  // out of breath: a few drops of sweat
            const int t = (int)(timeAcc * 5.f) % 3;
            fillRect(ix + 3, iy + 4 + t * 2, 1, 2, HEX(0xcfe4f4));
            fillRect(ix + iw - 4, iy + 6 + ((t + 1) % 3) * 2, 1, 2, HEX(0xcfe4f4));
        }
        // the hunting level on a dark strip at the foot of the frame
        fillRect(ix, iy + ih - 8, iw, 8, RGBA(10, 6, 4, 150));
        textC(ix + iw / 2, iy + ih - 7, "LV " + S(p.sk.level(SK_HUNTING)), C_TEXT, 1, false);
        // the frame's accent line
        fillRect(ix - 1, iy - 1, iw + 2, 1, accent);
        fillRect(ix - 1, iy + ih, iw + 2, 1, accent);
        fillRect(ix - 1, iy, 1, ih, accent);
        fillRect(ix + iw, iy, 1, ih, accent);
        // a golden "!" badge when a skill perk is waiting to be picked
        bool perk = false;
        for (int k2 = 0; k2 < SK_COUNT; k2++) perk = perk || p.sk.pending(k2) > 0;
        if (perk) {
            const int bx = 4 + pw - 8, by = 2;
            fillRect(bx, by, 9, 9, HEX(0x1c130c));
            fillRect(bx + 1, by + 1, 7, 7, beat > 0.5f ? C_GOLD : HEX(0xd8a830));
            text(bx + 3, by + 2, "!", HEX(0x3a2616), 1, false);
        }
    }
    // ---- vitals (beside the portrait)
    panel(36, 4, 90, 40, HEX(0x33241a));
    icon(A.heart, 44, 12, 11);
    float hf = p.hp / p.maxhp;
    bar(53, 9, 66, 7, hf, hf > 0.5f ? HEX(0x59b543) : hf > 0.25f ? HEX(0xe0a93a) : HEX(0xd8443f));
    text(55, 10, S((int)ceilf(p.hp)) + "/" + S((int)p.maxhp), C_TEXT, 1, true);
    icon(A.bolt, 44, 24, 9);
    bar(53, 21, 66, 4, p.stamina / 100.f, p.exhausted ? HEX(0xa86a2a) : HEX(0xe0c43a));
    {  // the coin counter rolls up to a new amount, and the coin gives a little hop (and the number a flash) when you earn some
        static float coinShown = -1.f, coinPop = -10.f;
        static int coinLast = -1;
        if (coinShown < 0.f || coinLast < 0) coinShown = (float)(coinLast = p.coins);
        if (p.coins != coinLast) {
            if (p.coins > coinLast) coinPop = timeAcc;
            coinLast = p.coins;
        }
        coinShown += ((float)p.coins - coinShown) * 0.18f;
        if (fabsf((float)p.coins - coinShown) < 0.6f) coinShown = (float)p.coins;
        const float pop = timeAcc - coinPop;
        const bool popping = pop >= 0.f && pop < 0.3f;
        const int hop = popping ? (int)(sinf(pop / 0.3f * 3.14159f) * 2.f) : 0;
        icon(A.coin, 44, 35 - hop, 10);
        text(53, 33, S((int)lroundf(coinShown)), popping ? mixc(C_GOLD, HEX(0xffffff), 1.f - pop / 0.3f) : C_GOLD);
    }

    // ---- clock
    {
        float t = tod();
        int mins = (int)(fmodf(6.f + t * 24.f, 24.f) * 60);
        char buf[32];
        snprintf(buf, sizeof(buf), "DAY %d %s %02d:%02d", 1 + (int)(dayT / DAY_LEN), SEASON_NAME[season()], mins / 60, mins % 60);
        int w = textW(buf) + 18;
        int x = LW / 2 - w / 2 - 8;
        panel(x, 4, w, 13, HEX(0x33241a));
        bool dayT_ = daylight() > 0.4f;
        fillRect(x + 5, 8, 5, 5, dayT_ ? C_GOLD : HEX(0xcfd8e8));
        if (!dayT_) fillRect(x + 7, 8, 3, 3, HEX(0x33241a));
        text(x + 13, 8, buf, C_TEXT);
        if (interior < 0 && delve < 0) {  // a little wind vane beside the clock: the arrow points the way the wind blows, and is longer the harder it does
            const int vx = x + w + 3;
            panel(vx, 4, 17, 13, HEX(0x33241a));
            const float L = 3.f + 4.f * clampf(wind / 1.2f, 0.f, 1.f);
            const V2 c(vx + 8.5f, 10.5f), tip = c + windDir * L, tail = c - windDir * L, perp(-windDir.y, windDir.x);
            for (int i = 0; i <= 16; i++) {
                const V2 q = tail + (tip - tail) * (i / 16.f);
                fillRect((int)q.x, (int)q.y, 1, 1, HEX(0xcfe4f4));
            }
            for (int sd = -1; sd <= 1; sd += 2)
                for (int i = 0; i <= 5; i++) {
                    const V2 q = tip - windDir * (i * 0.6f) + perp * (sd * i * 0.45f);
                    fillRect((int)q.x, (int)q.y, 1, 1, HEX(0xcfe4f4));
                }
        }
    }
    }  // !book
    // ---- messages: small cards under the clock. Each slides down as it arrives, wears its kind's colour on a left edge with a little sign
    // (a star for rewards, a tick for good news, a "!" for trouble, an "i" for the rest), and fades out in its last half second.
    // The same message again does not stack: its card gets a brass "X3" badge.
    {
        static const char* const SIGN[4][5] = {{"..#..", ".###.", "#####", ".###.", ".#.#."},   // star
                                               {".....", "....#", "#..#.", ".##..", "..#.."},   // tick
                                               {"..#..", "..#..", "..#..", ".....", "..#.."},   // !
                                               {"..#..", ".....", "..#..", "..#..", "..#.."}};  // i
        int y = timeAcc - hudTopAt < 0.25f ? hudTopY : 22;  // (the cards sit below a banner or the boss bar while one is showing)
        for (auto& m : msgs) {
            const float age = 4.2f - m.t, inA = std::min(1.f, age / 0.18f), outA = std::min(1.f, m.t / 0.5f), a = std::max(0.f, std::min(inA, outA));
            const int al = (int)(a * 255);
            if (al <= 0) continue;
            const int kind = m.col == C_GOLD ? 0 : m.col == C_GREEN ? 1 : (m.col == C_RED || m.col == C_ORANGE) ? 2 : 3;
            const std::string badge = m.n > 1 ? "X" + S(m.n) : "";
            const int tw = textW(m.s), bw = badge.empty() ? 0 : textW(badge) + 7;
            const int w = 12 + tw + 5 + bw, h = 11;
            const int x = LW / 2 - 8 - w / 2, yy = y - (int)((1.f - inA) * 5.f);
            fillRect(x + 1, yy + h, w - 1, 1, RGBA(0, 0, 0, (int)(a * 70)));      // the card's shadow
            fillRect(x, yy, w, h, RGBA(26, 18, 12, (int)(a * 220)));              // the card
            fillRect(x + 2, yy, w - 2, 1, RGBA(255, 235, 190, (int)(a * 36)));    // a faint highlight along its top
            fillRect(x, yy, 2, h, withA(m.col, al));                              // the coloured edge
            for (int r = 0; r < 5; r++)
                for (int c = 0; c < 5; c++)
                    if (SIGN[kind][r][c] == '#') fillRect(x + 5 + c, yy + 3 + r, 1, 1, withA(m.col, al));
            text(x + 12, yy + 3, m.s, m.col, 1, true, a);
            if (bw) {
                const int bx = x + 12 + tw + 4;
                fillRect(bx, yy + 2, bw, h - 4, RGBA(201, 151, 58, al));
                text(bx + 3, yy + 3, badge, ui::INK, 1, false, a);
            }
            y += h + 2;
        }
    }
    if (!book && showMap && interior < 0 && delve < 0) drawMinimap();
    drawBiomeBanner();
    drawWildBossBar();
    if (state == ST_PLAY && interior < 0 && delve < 0) drawPortalLabels();
    if (delve >= 0) { drawDelveBanner(); drawBossBar(); }

    // ---- timed effects under the vitals
    {
        int ty = 46;
        // what is hurting or holding the hunter comes first (each with its icon, its colour and the seconds left: see status_fx.hpp), then the brews and the weather
        auto secs = [](float t) { return S((int)std::ceil(t)) + "S"; };
        if (pPoisonT > 0) statusChip(6, ty, ICON_DROP, SC_POISON, "POISONED " + secs(pPoisonT)), ty += 8;
        if (pSlowT > 0) statusChip(6, ty, ICON_SNOW, SC_FROST, std::string(ruinSet() ? "SLOWED " : "CHILLED ") + secs(pSlowT)), ty += 8;
        if (pWeakT > 0) statusChip(6, ty, ICON_DOWN, SC_WEAK, "WEAKENED " + secs(pWeakT)), ty += 8;
        if (pRootT > 0) statusChip(6, ty, ICON_RING, SC_HELD, "HELD"), ty += 8;
        if (p.warmT > 0) statusChip(6, ty, ICON_FLAME, C_ORANGE, "WARM BREW " + S((int)p.warmT) + "S"), ty += 8;
        if (p.coolT > 0) statusChip(6, ty, ICON_DROP, C_BLUE, "REFRESHED " + S((int)p.coolT) + "S"), ty += 8;
        if (galeNow() > 0.3f) statusChip(6, ty, ICON_WIND, curBiome == B_DESERT ? C_ORANGE : C_BLUE, curBiome == B_DESERT ? "SANDSTORM" : "BLIZZARD"), ty += 8;
        if (warmthAt(p.pos) > 0.35f) statusChip(6, ty, ICON_FLAME, C_ORANGE, "BY THE FIRE"), ty += 8;
        else if (rainK() > 0.3f && warmthAt(p.pos) < 0.3f) statusChip(6, ty, ICON_DROP, C_BLUE, "SOAKED"), ty += 8;
    }
    // ---- weight meter (the material counters are gone from the screen: materials live in the pack, press I)
    const int stripY = LH - 4;
    // ---- the story chapter in progress (above the quest tracker)
    if (chaptersOn() && chapter < CHAPTER_N) {  // two short lines (the hotbar starts at x=102): "CH 3/8 THE BOG ROAD" and "OPEN THE SWAMP GATE"
        const std::string c1 = "CH " + S(chapter + 1) + "/" + S(CHAPTER_N) + " " + CHAPTERS[chapter].title;
        std::string c2 = chapterGoal();
        if (const size_t cm = c2.find(','); cm != std::string::npos) c2.resize(cm);  // "SLAY SANDMANE" (the whole name is in the journal)
        const int top = stripY - (questActive ? 34 : 22) - 8;
        panel(4, top, std::max(textW(c1), textW(c2)) + 8, 19, HEX(0x1f2a33));
        text(8, top + 3, c1, C_GOLD, 1, false);
        text(8, top + 11, c2, C_TEXT, 1, false);
    }
    // ---- active quest tracker (bottom-left, above the weight meter)
    if (questActive) {
        bool ready = questReady();
        std::string t = ready ? quest.title + "  DONE! SEE ELDER" : quest.title + "  " + S(questProg) + "/" + S(quest.goal);
        panel(4, stripY - 22, textW(t) + 8, 12, HEX(0x33241a));
        text(8, stripY - 19, t, ready ? C_GREEN : C_TEXT, 1, false);
    }
    {
        const float tw = p.inv.totalWeight(), mw = p.inv.maxWeight;
        const float fr = mw > 0 ? std::min(1.f, tw / mw) : 1.f;
        const bool over = tw > mw + 1e-3f;
        const u32 col = over ? C_RED : fr >= 0.85f ? C_ORANGE : C_TEXT;
        // (when over the limit the word SLOW replaces CARRY, so the label stays short and never runs into the first hotbar slot)
        text(5, stripY - 9, std::string(over ? "SLOW " : "CARRY ") + kgNum(tw) + "/" + kgNum(mw) + " KG", col);
        bar(5, stripY - 1, 72, 2, fr, over ? HEX(0xd8443f) : fr >= 0.85f ? HEX(0xe88a3a) : HEX(0x8ec2f0));
    }
    // ---- a farm tool in hand: outline the tile under the cursor (green = in reach, red = too far)
    if (p.hand >= 0 && inHomestead() && interior < 0 && !p.dead && state == ST_PLAY) {
        const int tx = (int)floorf((in.mx + camX) / (float)TS), ty = (int)floorf((in.my + camY) / (float)TS);
        const int sx = tx * TS - camX, sy = ty * TS - camY;
        const u32 c = dist(p.pos, V2((tx + .5f) * TS, (ty + .5f) * TS)) <= 46.f ? RGBA(120, 230, 120, 200) : RGBA(230, 90, 80, 200);
        fillRect(sx, sy, TS, 1, c);
        fillRect(sx, sy + TS - 1, TS, 1, c);
        fillRect(sx, sy, 1, TS, c);
        fillRect(sx + TS - 1, sy, 1, TS, c);
    }
    // ---- hotbar: only what the hunter has equipped; empty slots stay empty
    {
        constexpr int sw = 22, gap = 3;
        const int total = HOT_N * sw + (HOT_N - 1) * gap, x0 = (LW - total) / 2;
        const int y = LH - sw - 5;
        for (int i = 0; i < HOT_N; i++) {
            const int x = x0 + i * (sw + gap);
            const int id = p.hot[i];
            const bool isWpn = id >= 0 && (item(id).kind == IK_THROWN || item(id).kind == IK_LAUNCHER);
            const bool isTool = id >= 0 && item(id).kind == IK_TOOL;
            const bool sel = p.hand >= 0 ? i == p.hotSel : (isWpn && item(id).ref == p.sel);  // the slot in hand
            const int yy = y - (sel ? 3 : 0);
            panel(x, yy, sw, sw, sel ? HEX(0x6a4a2a) : HEX(0x33241a));
            if (sel) {
                fillRect(x, yy + 1, 1, sw - 2, C_GOLD);
                fillRect(x + sw - 1, yy + 1, 1, sw - 2, C_GOLD);
                fillRect(x + 1, yy, sw - 2, 1, C_GOLD);
                fillRect(x + 1, yy + sw - 1, sw - 2, 1, C_GOLD);
            }
            if (id < 0) text(x + 2, yy + 2, S(i + 1), C_DIM, 1, false);  // (an empty slot keeps its number quiet)
            else {  // a filled slot: its key number sits on a small dark tab, in the bright text colour
                fillRect(x + 1, yy + 1, 7, 7, RGBA(0, 0, 0, 150));
                text(x + 2, yy + 2, S(i + 1), C_TEXT, 1, false);
            }
            if (id < 0) continue;
            // launchers show how much ammunition is left instead of how many you own
            const int shown = isWpn && item(id).kind == IK_LAUNCHER ? p.ammo(WPN[item(id).ref].ammo) : p.inv.count(id);
            const bool have = isWpn && item(id).kind == IK_LAUNCHER ? (p.inv.count(id) > 0 && shown > 0) : shown > 0;
            if (have && itemHasQuality(id)) qualityFrame(x + 1, yy + 1, sw - 2, sw - 2, p.inv.bestQuality(id));
            icon(itemIcon(id), x + sw / 2, yy + sw / 2, 16, have ? 1.f : 0.3f);
            if (!isTool) {  // (a tool is one item: no count)
                const std::string n = S(shown);
                text(x + sw - 3 - textW(n), yy + sw - 8, n, have ? C_TEXT : C_RED);
            }
            if (sel && p.cd > 0) bar(x + 3, yy + sw - 3, sw - 6, 1, 1.f - p.cd / WPN[item(id).ref].cd, C_GOLD);
            if (state == ST_PLAY && !sel && inRect(x, yy, sw, sw)) {  // the mouse is on a slot (the one in hand already shows its name): say what is in it
                const std::string nm = item(id).name;
                const int tw = textW(nm) + 8, tx = std::max(2, std::min(LW - tw - 2, x + sw / 2 - tw / 2));
                panel(tx, yy - 24, tw, 12, HEX(0x33241a));
                text(tx + 4, yy - 21, nm, C_TEXT, 1, false);
            }
        }
        if (p.hand >= 0 && p.hotSel >= 0 && p.hot[p.hotSel] >= 0) {
            const int hid = p.hot[p.hotSel];
            const char* hint = seedCropOf(hid) >= 0 ? " - CLICK TILLED SOIL" : item(hid).kind == IK_TOOL ? (TOOLDEF[item(hid).ref].type == TT_ROD ? " - CLICK WATER TO CAST" : " - CLICK A TILE") : item(hid).kind == IK_CONSUMABLE ? " - CLICK TO USE" : item(hid).kind == IK_PLACEABLE ? " - CLICK TO PLACE" : item(hid).kind == IK_BACKPACK ? " - CLICK TO WEAR" : "";
            textC(x0 + total / 2, y - 12, item(hid).name + hint, C_TEXT);
        }
        else if (p.equippedWpn(p.sel)) textC(x0 + total / 2, y - 12, WPN[p.sel].name, C_TEXT);
    }
    // ---- help card
    if (helpT > 0 && state == ST_PLAY) {
        const std::string lines[] = {"MOVE " + keyName(K_UP) + keyName(K_LEFT) + keyName(K_DOWN) + keyName(K_RIGHT) + "   " + keyName(K_SPRINT) + " SPRINT   1-8 HOTBAR   " + keyName(K_HEAL) + " HEAL",
                                     "HOLD LEFT CLICK TO CHARGE, RELEASE TO THROW",
                                     "HOLD " + keyName(K_USE) + " AT A CARCASS, TREE, ROCK OR PLANT", "AXE FOR TREES, PICKAXE FOR ORE (CRAFT IN PACK)",
                                     keyName(K_PACK) + " PACK  " + keyName(K_MAP) + " MAP  TAB MINIMAP  " + keyName(K_HELP) + " HELP  WHEEL: HOTBAR  ESC PAUSE",
                                     "PACK: DRAG TO MOVE OR EQUIP, RIGHT CLICK TO USE, SLIDER + SPLIT / DROP"};
        int tw = 0;  // the panel is as wide as its longest line plus a margin, so no line can overflow it
        for (const std::string& l : lines) tw = std::max(tw, textW(l));
        const int w = tw + 20, h = 59;
        const int x = LW / 2 - w / 2, y = 52;
        panel(x, y, w, h, HEX(0x33241a));
        textC(LW / 2, y + 5, "HOW TO HUNT", C_GOLD);
        for (int i = 0; i < 6; i++) textC(LW / 2, y + 14 + i * 7, lines[i], C_TEXT, 1, false);
    }
    // ---- knocked out
    if (p.dead) {
        float a = clampf(p.deadT / 0.8f, 0, 1);
        fillRect(0, 0, LW, LH, RGBA(10, 4, 4, (int)(a * 170)));
        textC(LW / 2, LH / 2 - 14, "KNOCKED OUT", C_RED, 3);
        textC(LW / 2, LH / 2 + 8, "WAKING UP BY THE CAMPFIRE...", C_TEXT);
    }
}

void Game::drawReticle() {
    int mx = (int)in.mx, my = (int)in.my;
    bool over = false;
    for (auto& a : animals)
        if (!a.dead && dist(V2(in.mx + camX, in.my + camY), a.pos + V2(0, -a.bodyH - a.air)) < ANIMAL[a.kind].hitR * a.scale + 4) over = true;
    u32 col = over ? HEX(0xff6a5a) : HEX(0xffffff);
    u32 sh = HEX(0x140d07);
    // aim line while charging
    if (p.charging) {
        V2 hand = p.pos + V2(0, -10);
        V2 mw(in.mx + camX, in.my + camY);
        V2 d = mw - hand;
        float dl = d.len();
        if (dl > 6) {
            V2 dir = d * (1.f / dl);
            const WpnDef& W = WPN[p.sel];
            float range = isLauncher(p.sel) ? std::min(W.range * (0.5f + 0.5f * (W.draw > 0 ? p.charge : 1.f)), dl + 24)
                                            : std::min(W.range * (1 + 0.15f * p.charge), dl + 24);
            for (float t = 14; t < range; t += 6) {
                V2 q = hand + dir * t;
                fillRect((int)q.x - camX, (int)q.y - camY, 1, 1, RGBA(255, 255, 255, (int)(190 * (1.f - t / (range + 20)))));
            }
            V2 e = hand + dir * range;
            int ex = (int)e.x - camX, ey = (int)e.y - camY;
            fillRect(ex - 2, ey, 5, 1, RGBA(255, 220, 120, 220));
            fillRect(ex, ey - 2, 1, 5, RGBA(255, 220, 120, 220));
        }
    }
    auto tick = [&](int x, int y, int w, int h) {
        fillRect(x - 1, y - 1, w + 2, h + 2, sh);
        fillRect(x, y, w, h, col);
    };
    int g = p.charging ? 4 - (int)(p.charge * 2) : 5;
    tick(mx - g - 3, my, 3, 1);
    tick(mx + g + 1, my, 3, 1);
    tick(mx, my - g - 3, 1, 3);
    tick(mx, my + g + 1, 1, 3);
    fillRect(mx, my, 1, 1, col);
    drawCursorAction(mx, my, over);
    if (p.charging) {
        int n = (int)(p.charge * 24);
        for (int i = 0; i < n; i++) {
            float a = -1.5708f + i * 6.2832f / 24.f;
            fillRect(mx + (int)roundf(cosf(a) * 10) , my + (int)roundf(sinf(a) * 10), 1, 1, p.charge >= 1 ? C_GOLD : HEX(0xffffff));
        }
    }
}

// The small chip beside the crosshair that says what a click or E would do right here: the farm tool or seed in hand (green when the
// tile takes it, red when it does not or is out of reach), the weapon over an animal, or the tool / hand for the resource or farm
// object under the cursor. Nothing is shown when there is nothing to do.
void Game::drawCursorAction(int mx, int my, bool overAnimal) {
    if (state != ST_PLAY || p.dead || interior >= 0 || delve >= 0) return;
    const Spr* ic = nullptr;
    std::string lab;
    int verdict = 0;  // 0 none, 1 can, -1 cannot
    const V2 mw(in.mx + camX, in.my + camY);
    if (p.hand >= 0 && p.hand != HAND_ITEM && inHomestead()) {
        const int tx = (int)floorf(mw.x / TS), ty = (int)floorf(mw.y / TS);
        const bool far = dist(p.pos, V2((tx + .5f) * TS, (ty + .5f) * TS)) > 46.f;
        const HPiece* gp = tx >= 0 && ty >= 0 && tx < MW && ty < MH ? hsAt(tx, ty, HL_GROUND) : nullptr;
        const bool plot = gp && gp->kind == HP_PLOT;
        const bool ripe = plot && gp->crop >= 0 && gp->stage >= CROP_STAGES - 1;
        bool ok = true;
        if (p.hand >= HAND_SEED0) {
            const int crop = p.hand - HAND_SEED0;
            ic = &A.matIcon[cropSeed(crop)];
            ok = plot && gp->crop < 0 && p.inv.count(itemMat(cropSeed(crop))) > 0;
            lab = "SOW";
        } else if (p.tool[p.hand] >= 0) {
            ic = &A.R.toolIcon[p.tool[p.hand]];
            switch (p.hand) {
                case TT_HOE: ok = ripe || (!plot && hsCanBuild(HP_PLOT, tx, ty, 0)); lab = ripe ? "HARVEST" : plot ? "TILLED" : "TILL"; break;
                case TT_SHOVEL: lab = "DIG"; break;
                case TT_CAN: {
                    const HPiece* wl = hsAt(tx, ty, HL_OBJECT);
                    const bool source = world.water(tx, ty) || (gp && gp->kind == HP_POND) || (wl && wl->kind == HP_WELL);
                    ok = (gp && gp->kind == HP_HOLE) || (plot && !ripe) || source;
                    lab = source ? "REFILL" : "WATER";
                    break;
                }
                case TT_SICKLE: ok = ripe; lab = "CUT"; break;
                default: break;
            }
        }
        if (ic) verdict = far ? -1 : ok ? 1 : -1;
        if (far && ic) lab = "TOO FAR";
    } else if (overAnimal && p.hand < 0) {
        ic = &A.wpnIcon[p.sel];
        lab = "ATTACK";
        verdict = 1;
    } else if (p.hand < 0) {
        HTarget t;
        if (findHarvest(t) && dist(mw, t.pos) < 20.f) {  // E would gather it
            const int tool = RES[t.res].tool;
            const int ti = tool >= 0 ? p.tool[tool] : -1;
            if (ti >= 0) ic = &A.R.toolIcon[ti];
            lab = "E " + harvestVerb(t.res);
            verdict = tool >= 0 && bestTool(tool, nullptr) < RES[t.res].minTier ? -1 : 1;
        } else if (inHomestead()) {
            HTarget2 h;
            if (hsFindTarget(h) && h.type != 0 && dist(mw, h.pos) < 24.f) lab = h.key + " " + h.label, verdict = 1;
        }
    }
    if (lab.empty() && !ic) return;
    const int bx = mx + 9, by = my + 7;
    const u32 edge = verdict < 0 ? HEX(0xd8443f) : HEX(0x6cc04a);
    int w = 0;
    if (!lab.empty()) w = textW(lab) + 4;
    const int cw = (ic ? 13 : 0) + w;
    panel(bx, by, cw + 2, 13, HEX(0x1c1410));
    fillRect(bx, by, cw + 2, 1, edge);
    fillRect(bx, by + 12, cw + 2, 1, edge);
    fillRect(bx, by, 1, 13, edge);
    fillRect(bx + cw + 1, by, 1, 13, edge);
    if (ic) icon(*ic, bx + 7, by + 6, 10);
    if (!lab.empty()) text(bx + (ic ? 14 : 3), by + 3, lab, verdict < 0 ? C_RED : C_TEXT, 1, false);
}
