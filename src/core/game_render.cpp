// game_render.cpp - 2D drawing primitives, title / pause menus and the frame render / present.
#include <cstdio>
#include <functional>
#include "core/game.hpp"
#include "core/logic_util.hpp"
#include "core/ui_style.hpp"
#include "devui/dev_ui.hpp"

// ================================================================= 2D primitives
void Game::fillRect(int x, int y, int w, int h, u32 c) {
    SDL_SetRenderDrawBlendMode(ren, cA(c) == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, cR(c), cG(c), cB(c), cA(c));
    SDL_Rect r{x, y, w, h};
    SDL_RenderFillRect(ren, &r);
}

void Game::fillRectF(float x, float y, float w, float h, u32 c) {
    SDL_SetRenderDrawBlendMode(ren, cA(c) == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, cR(c), cG(c), cB(c), cA(c));
    SDL_FRect r{x, y, w, h};
    SDL_RenderFillRectF(ren, &r);
}

void Game::sprS(const Spr& s, int sx, int sy, bool flip, float alpha, double angle, bool pivot) {
    if (!s.t) return;
    int ax = flip ? s.w - 1 - s.ax : s.ax;
    const int dax = (int)lroundf(ax * s.sc), day = (int)lroundf(s.ay * s.sc);
    SDL_Rect d{sx - dax, sy - day, (int)lroundf(s.w * s.sc), (int)lroundf(s.h * s.sc)};
    SDL_Point c{dax, day};
    SDL_SetTextureAlphaMod(s.t, (Uint8)(clampf(alpha, 0, 1) * 255));
    SDL_RenderCopyEx(ren, s.t, nullptr, &d, angle, pivot ? &c : nullptr, flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    SDL_SetTextureAlphaMod(s.t, 255);
}

float Game::windLean(const Spr& s) const {
    // downwind (windDir.x: the lean shows sideways only), harder as the wind blows, and more in a gust; proportional to the height of the sprite
    return windDir.x * clampf(wind, 0.f, 2.f) * (0.5f + windGust) * s.ay * s.sc * 0.045f;
}

void Game::sprWLean(const Spr& s, float wx, float wy, float leanPx, bool flip) {
    if (!s.t) return;
    if (fabsf(leanPx) < 0.5f) {
        sprW(s, wx, wy, flip);
        return;
    }
    const int dax = flip ? (int)lroundf((s.w - 1 - s.ax) * s.sc) : (int)lroundf(s.ax * s.sc), day = (int)lroundf(s.ay * s.sc);
    const int X = (int)floorf(wx) - camX - dax, Y = (int)floorf(wy) - camY - day;
    const int dw = std::max(1, (int)lroundf(s.w * s.sc));
    constexpr int STRIP = 3;
    for (int y0 = 0; y0 < s.h; y0 += STRIP) {
        const int sh = std::min(STRIP, s.h - y0);
        const float above = std::max(0.f, s.ay - (y0 + sh * 0.5f)) / std::max(1.f, (float)s.ay);  // 1 at the top of the sprite, 0 at its foot
        SDL_Rect src{0, y0, s.w, sh};
        const int ya = (int)lroundf(y0 * s.sc), yb = (int)lroundf((y0 + sh) * s.sc);
        SDL_Rect dst{X + (int)lroundf(leanPx * above), Y + ya, dw, std::max(1, yb - ya)};
        SDL_RenderCopyEx(ren, s.t, &src, &dst, 0, nullptr, flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    }
}

void Game::sprWSquash(const Spr& s, float wx, float wy, float sx, float sy, double angle, float alpha) {
    if (!s.t) return;
    const int dax = (int)lroundf(s.ax * s.sc), day = (int)lroundf(s.ay * s.sc);
    const int dw = std::max(1, (int)lroundf(s.w * s.sc * sx)), dh = std::max(1, (int)lroundf(s.h * s.sc * sy));
    const int fx = (int)lroundf(dax * sx), fy = (int)lroundf(day * sy);  // the foot stays where it was
    SDL_Rect d{(int)floorf(wx) - camX - fx, (int)floorf(wy) - camY - fy, dw, dh};
    SDL_Point c{fx, fy};
    SDL_SetTextureAlphaMod(s.t, (Uint8)(clampf(alpha, 0, 1) * 255));
    SDL_RenderCopyEx(ren, s.t, nullptr, &d, angle, &c, SDL_FLIP_NONE);
    SDL_SetTextureAlphaMod(s.t, 255);
}

void Game::icon(const Spr& s, int cx, int cy, int size, float alpha) {
    if (!s.t) return;
    SDL_Rect d{cx - size / 2, cy - size / 2, size, size};
    SDL_SetTextureAlphaMod(s.t, (Uint8)(clampf(alpha, 0, 1) * 255));
    SDL_RenderCopy(ren, s.t, nullptr, &d);
    SDL_SetTextureAlphaMod(s.t, 255);
}

// ---- the pack skin: dark panel fills become tan insets or copper frames, light text turns dark brown
static int lumaOf(u32 c) { return (cR(c) * 3 + cG(c) * 6 + cB(c)) / 10; }
u32 Game::skinFill(u32 c) const {
    if (!packSkin) return c;
    const int l = lumaOf(c);
    return l < 48 ? ui::PARCH : l < 70 ? ui::PARCH_FRAME : l < 100 ? ui::PARCH_HI : c;  // parchment inset / tan frame / highlight; brighter colours are already skin colours
}
static u32 skinText(u32 c) {
    const int l = lumaOf(c), f = 50;
    if (l > 180) return ui::INK;  // pale text becomes warm ink, the colour of writing on parchment
    // coloured text keeps its hue, a little darker
    return HEX((u32)(((cR(c) * f / 100) << 16) | ((cG(c) * f / 100) << 8) | (cB(c) * f / 100)));
}

void Game::text(int x, int y, const std::string& s, u32 col, int sc, bool shadow, float alpha) {
    if (packSkin) { col = skinText(col); shadow = false; }
    int cx = x;
    int so = std::max(1, sc / 2);
    for (char ch : s) {
        int idx = glyphIndex(ch);
        SDL_Rect src{idx * 4 * LS, 0, 3 * LS, 5 * LS};  // the font atlas is stored at LS x resolution
        if (shadow) {
            SDL_Rect dd{cx + so, y + so, 3 * sc, 5 * sc};
            SDL_SetTextureColorMod(A.font, 20, 12, 6);
            SDL_SetTextureAlphaMod(A.font, (Uint8)(alpha * 230));
            SDL_RenderCopy(ren, A.font, &src, &dd);
        }
        SDL_Rect d{cx, y, 3 * sc, 5 * sc};
        SDL_SetTextureColorMod(A.font, cR(col), cG(col), cB(col));
        SDL_SetTextureAlphaMod(A.font, (Uint8)(alpha * 255));
        SDL_RenderCopy(ren, A.font, &src, &d);
        cx += 4 * sc;
    }
    SDL_SetTextureColorMod(A.font, 255, 255, 255);
    SDL_SetTextureAlphaMod(A.font, 255);
}
void Game::textC(int cx, int y, const std::string& s, u32 col, int sc, bool shadow) { text(cx - textW(s, sc) / 2, y, s, col, sc, shadow); }
void Game::textOutlined(int x, int y, const std::string& s, u32 col, float alpha) {
    int cx = x;
    for (char ch : s) {
        int idx = glyphIndex(ch);
        SDL_Rect src{idx * 4 * LS, 0, 3 * LS, 5 * LS};  // the font atlas is stored at LS x resolution
        SDL_SetTextureColorMod(A.font, 20, 12, 6);
        SDL_SetTextureAlphaMod(A.font, (Uint8)(alpha * 255));
        const int off[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        for (auto& o : off) {
            SDL_Rect d{cx + o[0], y + o[1], 3, 5};
            SDL_RenderCopy(ren, A.font, &src, &d);
        }
        SDL_Rect d{cx, y, 3, 5};
        SDL_SetTextureColorMod(A.font, cR(col), cG(col), cB(col));
        SDL_RenderCopy(ren, A.font, &src, &d);
        cx += 4;
    }
    SDL_SetTextureColorMod(A.font, 255, 255, 255);
    SDL_SetTextureAlphaMod(A.font, 255);
}

void Game::qualityFrame(int x, int y, int w, int h, int q) {
    const u32 c = qualityCol(q);
    fillRect(x, y, w, 1, c);
    fillRect(x, y + h - 1, w, 1, c);
    fillRect(x, y + 1, 1, h - 2, c);
    fillRect(x + w - 1, y + 1, 1, h - 2, c);
}

void Game::panel(int x, int y, int w, int h, u32 fill) {
    const u32 UI_BORDER = packSkin ? ui::PARCH_EDGE : ::UI_BORDER;
    fill = skinFill(fill);
    // a soft shadow under and to the right of anything panel-sized, so it lifts off what is behind it
    if (w >= 40 && h >= 18) {
        fillRect(x + 2, y + h, w - 2, 1, RGBA(0, 0, 0, 70));
        fillRect(x + 3, y + h + 1, w - 3, 1, RGBA(0, 0, 0, 34));
        fillRect(x + w, y + 2, 1, h - 2, RGBA(0, 0, 0, 56));
        fillRect(x + w + 1, y + 3, 1, h - 3, RGBA(0, 0, 0, 26));
    }
    fillRect(x + 1, y, w - 2, h, UI_BORDER);
    fillRect(x, y + 1, w, h - 2, UI_BORDER);
    fillRect(x + 1, y + 1, w - 2, h - 2, fill);
    fillRect(x + 1, y + 1, w - 2, 1, shadeC(fill, 1.35f));
    fillRect(x + 1, y + 1, 1, h - 2, shadeC(fill, 1.2f));
    fillRect(x + 1, y + h - 2, w - 2, 1, shadeC(fill, 0.7f));
    fillRect(x + w - 2, y + 1, 1, h - 2, shadeC(fill, 0.8f));
    if (packSkin) {
        // parchment: a few fibres in the paper, and a thin ink rule inside the edge of a big sheet
        if (w >= 100 && h >= 60) {
            const int n = w * h / 420;
            for (int i = 0; i < n; i++) {
                const unsigned hs = ui::hash2(i, w * 977u + h);
                fillRect(x + 3 + (int)(hs % (unsigned)(w - 6)), y + 3 + (int)((hs >> 12) % (unsigned)(h - 6)), 1 + (int)((hs >> 24) & 1), 1, RGBA(122, 98, 64, 16));
            }
            const u32 rule = RGBA(122, 98, 64, 70);
            fillRect(x + 4, y + 3, w - 8, 1, rule);
            fillRect(x + 4, y + h - 4, w - 8, 1, rule);
            fillRect(x + 3, y + 4, 1, h - 8, rule);
            fillRect(x + w - 4, y + 4, 1, h - 8, rule);
        }
        return;
    }
    // carved wood: faint grain along the panel (stable, made from the panel's size), then on big windows a brass inlay and studs at the foot
    if (w >= 50 && h >= 24) {
        for (int ry = y + 4; ry < y + h - 3; ry += 3) {
            const unsigned hs = ui::hash2(ry - y, w * 31u + h);
            const int len = 10 + (int)(hs % 34u), span = std::max(1, w - len - 8), off = (int)((hs >> 8) % (unsigned)span);
            fillRect(x + 3 + off, ry, std::min(len, w - 6), 1, RGBA(0, 0, 0, 14 + (int)((hs >> 20) % 10u)));
            if ((hs >> 5) % 3u == 0) fillRect(x + 3 + (off + 19) % std::max(1, w - 14), ry + 1, 6, 1, RGBA(255, 230, 180, 9));
        }
    }
    if (w >= 100 && h >= 60) {
        const u32 inlay = RGBA(201, 151, 58, 62);
        fillRect(x + 5, y + 3, w - 10, 1, inlay);
        fillRect(x + 5, y + h - 4, w - 10, 1, inlay);
        fillRect(x + 3, y + 5, 1, h - 10, inlay);
        fillRect(x + w - 4, y + 5, 1, h - 10, inlay);
        for (int sx : {x + 4, x + w - 6}) {  // a brass stud in each lower corner (the upper corners are where the title strips go)
            const int sy = y + h - 7;
            fillRect(sx, sy, 3, 3, ui::BRASS);
            fillRect(sx, sy, 2, 1, ui::BRASS_LIGHT);
            fillRect(sx, sy, 1, 2, ui::BRASS_LIGHT);
            fillRect(sx + 2, sy + 2, 1, 1, ui::BRASS_DEEP);
        }
    }
}

void Game::titleStrip(int x, int y, int w, int h) {
    fillRect(x, y, w, h, UI_BG);
    fillRect(x, y, w, h / 2, RGBA(255, 235, 190, 10));  // a faint sheen across the top half
    fillRect(x, y + h, w, 1, ui::BRASS_DARK);           // a brass rule under the strip, with its shadow
    fillRect(x, y + h + 1, w, 1, RGBA(0, 0, 0, 70));
}

void Game::titleRibbon(int X, int Y, const std::string& label, int glyph, u32 textCol, int accent) {
    // a ribbon laid across the title strip: it hangs 2 pixels past the window's left edge (with a little fold behind it) and ends in a swallowtail
    const ui::RibbonCol rc = ui::ribbonCol(accent);
    const int rx = X - 2, ry = Y + 4, rh = 12, rw = 6 + 9 + 4 + textW(label) + 10;
    fillRect(rx, ry + rh, 3, 2, rc.dark);  // the fold
    fillRect(rx + 1, ry + rh + 2, 2, 1, rc.dark);
    for (int c = 0; c < rw; c++) {
        const int tail = c >= rw - 3 ? (c - (rw - 3) + 1) * 2 : 0;  // 2, 4, 6 rows cut out of the middle of the last three columns
        const int top = (rh - tail) / 2;
        fillRect(rx + c, ry, 1, top, rc.base);
        fillRect(rx + c, ry + rh - top, 1, top, rc.base);
    }
    fillRect(rx, ry, rw - 3, 1, rc.light);
    fillRect(rx, ry + rh - 1, rw - 3, 1, rc.dark);
    drawGlyph(rx + 6, ry + 2, glyph, ui::BRASS_LIGHT);  // the picture
    text(rx + 6 + 9 + 4, Y + 7, label, textCol);
}

void Game::drawGlyph(int x, int y, int glyph, u32 col) {
    const char* const* rows = ui::glyphRows(glyph);
    for (int r = 0; r < 9; r++)
        for (int c = 0; c < 9; c++)
            if (rows[r][c] == '#') fillRect(x + c + 1, y + r + 1, 1, 1, RGBA(0, 0, 0, 120));
    for (int r = 0; r < 9; r++)
        for (int c = 0; c < 9; c++)
            if (rows[r][c] == '#') fillRect(x + c, y + r, 1, 1, col);
}

void Game::drawBanner(int cx, int y, const std::string& title, const std::string& sub, u32 col, int glyph, float elapsed) {
    // a hanging banner: a dark plaque with a coloured top edge, a medallion carrying the area's picture, notched cloth tails at both ends,
    // and a bright glint that sweeps across it once as it arrives
    const int w = std::max(textW(title, 2), textW(sub)) + 24 + 22, h = sub.empty() ? 24 : 35;
    const int x = cx - w / 2;
    hudTopAt = timeAcc;
    hudTopY = 21 + h + 3;  // (callers put the banner at y = 21 once it has slid in)
    const u32 tail = shadeC(col, 0.45f), tailHi = shadeC(col, 0.7f);
    const int th = h - 10;
    for (int side = 0; side < 2; side++)
        for (int c = 0; c < 7; c++) {
            const int tx = side == 0 ? x - 7 + c : x + w + c;
            const int o = side == 0 ? c : 6 - c;  // 0 = the outer end, 6 = next to the plaque
            const int cut = o == 0 ? 6 : o == 1 ? 4 : o == 2 ? 2 : 0;
            const int top = (th - cut) / 2;
            fillRect(tx, y + 5, 1, top, tail);
            fillRect(tx, y + 5 + th - top, 1, top, tail);
            fillRect(tx, y + 5, 1, 1, tailHi);
        }
    panel(x, y, w, h, HEX(0x2b1d12));
    fillRect(x + 2, y + 2, w - 4, 2, col);
    fillRect(x + 2, y + 4, w - 4, 1, shadeC(col, 0.5f));
    for (int sx : {x + 3, x + w - 5}) {  // a brass stud at each lower corner
        fillRect(sx, y + h - 6, 2, 2, ui::BRASS);
        fillRect(sx, y + h - 6, 1, 1, ui::BRASS_LIGHT);
    }
    // the medallion
    const int mx = x + 18, my = y + h / 2 + 1;
    for (int dy = -9; dy <= 9; dy++) {
        const int ho = (int)sqrtf((float)(81 - dy * dy));
        fillRect(mx - ho, my + dy, 2 * ho, 1, ui::BRASS_DARK);
    }
    for (int dy = -8; dy <= 8; dy++) {
        const int hi = (int)sqrtf((float)(64 - dy * dy));
        fillRect(mx - hi, my + dy, 2 * hi, 1, HEX(0x1c130c));
    }
    drawGlyph(mx - 4, my - 4, glyph, col);
    const int tcx = x + 34 + (w - 34 - 10) / 2;
    textC(tcx, y + 8, title, col, 2);
    if (!sub.empty()) textC(tcx, y + 23, sub, C_DIM);
    // the glint
    if (elapsed >= 0.3f && elapsed < 1.2f) {
        const float s = (elapsed - 0.3f) / 0.9f;
        const int px = x + (int)(s * (w + 30)) - 15;
        for (int r = 4; r < h - 1; r++) {
            const int sx0 = std::max(x + 1, px + (h - r) / 3), sx1 = std::min(x + w - 1, px + (h - r) / 3 + 7);
            if (sx1 > sx0) fillRect(sx0, y + r, sx1 - sx0, 1, RGBA(255, 255, 255, 30));
        }
    }
}

void Game::drawBossFrame(const std::string& name, float f, u32 barCol, int phases, bool enraged, const std::string& hpText) {
    // the fight's bar: a framed plate with a skull at each end, the boss's name on a red ribbon, a bar with a pale trail that drains slowly
    // behind the real health (so a big hit is seen), notches where the phases change, and a pulsing red edge once it is enraged
    static float trail = 1.f, lastT = -10.f, shownAt = -10.f;
    const float now = timeAcc;
    f = clampf(f, 0.f, 1.f);
    if (now - lastT > 0.5f) {  // a new fight: slide in, and the trail starts at the bar
        shownAt = now;
        trail = f;
    }
    const float dt = clampf(now - lastT, 0.f, 0.1f);
    lastT = now;
    hudTopAt = now;
    hudTopY = 38;
    if (f > trail)
        trail = f;
    else
        trail = std::max(f, trail - dt * 0.35f);
    const float k = std::min(1.f, (now - shownAt) / 0.45f), ease = 1.f - (1.f - k) * (1.f - k);
    const int pw = 236, px = (LW - pw) / 2, py = 4 - (int)((1.f - ease) * 34.f), bx = px + 18, bw = pw - 36, by = py + 15;
    panel(px, py, pw, 30, HEX(0x241812));
    if (enraged) {
        const int a = (int)(90 + 100 * (0.5f + 0.5f * sinf(now * 7.f)));
        const u32 rc = RGBA(216, 68, 63, a);
        fillRect(px, py, pw, 1, rc);
        fillRect(px, py + 29, pw, 1, rc);
        fillRect(px, py, 1, 30, rc);
        fillRect(px + pw - 1, py, 1, 30, rc);
    }
    drawGlyph(px + 5, py + 12, ui::G_SKULL, enraged ? C_RED : ui::BRASS);
    drawGlyph(px + pw - 14, py + 12, ui::G_SKULL, enraged ? C_RED : ui::BRASS);
    // the name on its ribbon
    {
        const int rw = textW(name) + 26, rh = 11, rx = LW / 2 - rw / 2, ry = py + 2;
        const u32 base = enraged ? HEX(0xa8342c) : HEX(0x8a2e2a), light = enraged ? HEX(0xd05a4a) : HEX(0xb04a40), dark = HEX(0x5a1e1c);
        for (int c = 0; c < rw; c++) {
            const int cut = c < 3 ? (3 - c) * 2 : c >= rw - 3 ? (c - (rw - 3) + 1) * 2 : 0;
            const int top = (rh - cut) / 2;
            fillRect(rx + c, ry, 1, top, base);
            fillRect(rx + c, ry + rh - top, 1, top, base);
        }
        fillRect(rx + 3, ry, rw - 6, 1, light);
        fillRect(rx + 3, ry + rh - 1, rw - 6, 1, dark);
        textC(LW / 2, ry + 3, name, C_GOLD, 1, true);
    }
    bar(bx, by, bw, 7, f, barCol, HEX(0x14202e));
    if (trail > f + 0.002f) fillRect(bx + (int)(bw * f), by, (int)ceilf(bw * (trail - f)), 7, RGBA(255, 255, 255, 150));
    for (int ph = 1; ph < phases; ph++) fillRect(bx + bw * ph / phases, by, 1, 7, HEX(0x0c141e));
    if (!hpText.empty()) textC(LW / 2, by + 1, hpText, C_TEXT, 1, true);
}

int Game::keyCap(int x, int y, const std::string& k) {
    const int w = textW(k) + 6;
    fillRect(x, y + 10, w, 1, HEX(0x7a6a50));  // the key's thickness
    fillRect(x, y, w, 10, HEX(0xe8dcc0));
    fillRect(x, y, w, 1, HEX(0xf8f0dc));
    text(x + 3, y + 2, k, ui::INK, 1, false);
    return w;
}

void Game::keyHints(int cx, int y, const std::vector<std::pair<std::string, std::string>>& hints) {
    int total = -9;
    for (const auto& h : hints) total += textW(h.first) + 6 + 3 + textW(h.second) + 9;
    int x = cx - total / 2;
    for (const auto& h : hints) {
        x += keyCap(x, y - 2, h.first) + 3;
        text(x, y, h.second, C_DIM, 1, false);
        x += textW(h.second) + 9;
    }
}

void Game::bar(int x, int y, int w, int h, float f, u32 fill, u32 back) {
    fillRect(x - 1, y - 1, w + 2, h + 2, UI_BORDER);
    fillRect(x, y, w, h, back);
    if (h >= 4) fillRect(x, y, w, 1, RGBA(0, 0, 0, 70));  // the inside of the groove is shaded along its top
    int fw = (int)(w * clampf(f, 0, 1));
    if (fw > 0) {
        fillRect(x, y, fw, h, fill);
        fillRect(x, y, fw, 1, shadeC(fill, 1.35f));
        if (h > 2) fillRect(x, y + h - 1, fw, 1, shadeC(fill, 0.7f));
        if (h >= 4) fillRect(x, y + 1, fw, 1, RGBA(255, 255, 255, 26));  // a soft gloss under the top highlight
        if (fw > 2 && fw < w) fillRect(x + fw - 1, y, 1, h, shadeC(fill, 1.5f));  // a bright edge where the bar ends
    }
    if (w >= 40)  // notches at the quarters, so a bar can be read at a glance
        for (int q = 1; q < 4; q++) fillRect(x + w * q / 4, y, 1, h, RGBA(0, 0, 0, 52));
}

bool Game::button(int x, int y, int w, int h, const std::string& label, bool enabled, u32 base) {
    bool hov = enabled && inRect(x, y, w, h);
    bool down = hov && in.l;
    if (packSkin) {  // tan buttons, tinted by the colour they would have had, lighter under the mouse
        const u32 tint = base == HEX(0x8a6a3a) ? ui::PARCH_LIGHT : base == UI_BTN ? ui::PARCH : HEX(((cR(base) + 0xe0) / 2 << 16) | ((cG(base) + 0xa8) / 2 << 8) | ((cB(base) + 0x78) / 2));
        const u32 fill = !enabled ? HEX(0xb08a68) : hov ? HEX(0xf8dcae) : tint;
        panel(x, y + (down ? 1 : 0), w, h, fill);
        if (enabled) fillRect(x + 2, y + 2 + (down ? 1 : 0), w - 4, std::max(1, (h - 4) / 3), RGBA(255, 255, 255, 38));  // a gloss on the top third
        textC(x + w / 2, y + (h - 5) / 2 + (down ? 1 : 0), label, enabled ? C_TEXT : HEX(0x9a7a5a));
    } else {
        const int dy = down ? 1 : 0;
        panel(x, y + dy, w, h, !enabled ? UI_BTN_OFF : hov ? UI_BTN_HOV : base);
        if (enabled) {
            fillRect(x + 2, y + 2 + dy, w - 4, std::max(1, (h - 4) / 3), RGBA(255, 235, 190, 24));  // a gloss on the top third
            if (hov) {  // under the mouse: a thin brass line just inside the edge
                const u32 br = RGBA(242, 201, 76, down ? 70 : 120);
                fillRect(x + 2, y + 1 + dy, w - 4, 1, br);
                fillRect(x + 2, y + h - 2 + dy, w - 4, 1, br);
                fillRect(x + 1, y + 2 + dy, 1, h - 4, br);
                fillRect(x + w - 2, y + 2 + dy, 1, h - 4, br);
            }
            if (down) fillRect(x + 1, y + 1 + dy, w - 2, h - 2, RGBA(0, 0, 0, 34));  // pressed in
        }
        textC(x + w / 2, y + (h - 5) / 2 + dy, label, enabled ? C_TEXT : HEX(0x6e5f4a));
    }
    // a very soft tick when the mouse moves onto a button (once per button, not every frame)
    static unsigned hoverId = 0;
    const unsigned hid = 1u + (unsigned)x + 512u * (unsigned)y + 262144u * (unsigned)w;
    if (hov) {
        if (hoverId != hid) {
            hoverId = hid;
            audio.playUI(S_UI_HOVER, 0.5f, 0.06f);
        }
    } else if (hoverId == hid)
        hoverId = 0;
    if (hov && in.uiClick) {
        in.uiClick = false;   // only one button may react to a click
        in.lPressed = false;  // don't also start a weapon throw
        if (base == HEX(0x5d7a2e))
            audio.playUI(S_UI_CONFIRM, 0.55f, 0.02f);  // the green buttons say yes: a warm two-note confirm
        else
            audio.playUI(S_CLICK, 0.7f, 0.05f);
        return true;
    }
    return false;
}

int Game::chip(int x, int y, const Spr& ic, int have, int need) {
    icon(ic, x + 6, y + 5, 12);
    std::string t = S(have) + "/" + S(need);
    text(x + 14, y + 3, t, have >= need ? C_GREEN : C_RED);
    return x + 14 + textW(t) + 6;
}

// ================================================================= menus
void Game::drawTitle() {
    fillRect(0, 0, LW, LH, RGBA(10, 8, 20, 70));
    fillRect(0, 0, LW, 70, RGBA(10, 8, 20, 60));
    // a vignette: the top and bottom edges darken a little, so the logo and the hints stand out from the moving world behind
    for (int i = 0; i < 10; i++) {
        const int a = (10 - i) * 8;
        fillRect(0, i * 3, LW, 3, RGBA(8, 6, 16, a));
        fillRect(0, LH - (i + 1) * 3, LW, 3, RGBA(8, 6, 16, a));
    }
    // drifting motes of light rising through the scene
    for (int i = 0; i < 26; i++) {
        const float sp = 5.f + (i % 5) * 2.5f, rise = 9.f + (i % 7) * 2.2f;
        const float x = fmodf(i * 47.f + titleT * sp, LW + 20.f) - 10.f + sinf(titleT * 0.9f + i) * 6.f;
        const float y = LH + 6.f - fmodf(i * 31.f + titleT * rise, LH + 12.f);
        const float tw = 0.5f + 0.5f * sinf(titleT * 2.1f + i * 1.7f);
        fillRect((int)x, (int)y, i % 6 == 0 ? 2 : 1, i % 6 == 0 ? 2 : 1, RGBA(255, 226, 140, (int)(40 + 110 * tw)));
    }
    int bob = (int)(sinf(titleT * 1.6f) * 2);
    textC(LW / 2, 22 + bob, "WILDWOOD", mixc(HEX(0xf6d96a), HEX(0xfff6c0), 0.5f + 0.5f * sinf(titleT * 1.3f)), 6);  // (the gold slowly breathes)
    textC(LW / 2, 56 + bob, "HUNTER", HEX(0xf3e9d2), 6);
    {  // a dim band behind the tagline, so it reads over the busy ground
        const int tw = textW("A TOP-DOWN HUNTING ADVENTURE");
        fillRect(LW / 2 - tw / 2 - 8, 90, tw + 16, 11, RGBA(8, 6, 16, 120));
    }
    textC(LW / 2, 92, "A TOP-DOWN HUNTING ADVENTURE", C_TEXT);
    if (shapeWait > 0) {  // the world is being built (a moment: every new world is checked and repaired first)
        panel(LW / 2 - 90, 90, 180, 46, HEX(0x4a3524));
        textC(LW / 2, 98, "SHAPING THE WORLD...", C_GOLD, 2);
        textC(LW / 2, 120, "CHECKING THE PATHS AND TERRAIN", C_DIM, 1, false);
        return;
    }
    if (newGameAsk) {  // a saved game exists: say what a new game does before doing it
        panel(LW / 2 - 110, 74, 220, 86, HEX(0x4a3524));
        textC(LW / 2, 82, "START A NEW GAME?", C_GOLD, 2);
        textC(LW / 2, 104, "YOU HAVE A SAVED GAME. A NEW GAME BUILDS A NEW", C_TEXT, 1, false);
        textC(LW / 2, 114, "WORLD AND REPLACES THE SAVE WHEN YOU SAVE OR QUIT.", C_TEXT, 1, false);
        if (button(LW / 2 - 100, 128, 96, 18, "YES, NEW GAME", true, HEX(0x7a3a2a))) {
            newGameAsk = false;
            beginNewGame();
        }
        if (button(LW / 2 + 4, 128, 96, 18, "CANCEL", true, HEX(0x5d7a2e))) newGameAsk = false;
        textC(LW / 2, 150, "ENTER: YES    ESC: CANCEL", C_DIM, 1, false);
        return;
    }
    int bx = LW / 2 - 55, by = 110;
    for (int i = 0; i < 5; i++) {  // a soft dark glow behind the four buttons, so they stand out from the moving world
        const int g = (4 - i) * 2;
        fillRect(bx - 16 - g, by - 8 - g, 142 + 2 * g, 94 + 2 * g, RGBA(14, 10, 6, 46));
    }
    // the menu works with the keyboard (up / down / Enter) and the mouse; the mouse only takes the highlight when it moves
    static float lastMx = -1.f, lastMy = -1.f;
    const bool mouseMoved = in.mx != lastMx || in.my != lastMy;
    lastMx = in.mx;
    lastMy = in.my;
    auto item = [&](int idx, int y, const char* label, bool enabled, u32 col) {
        if (enabled && mouseMoved && inRect(bx, y, 110, 20)) menuSel = idx;
        const bool hit = button(bx, y, 110, 20, label, enabled, col);
        if (menuSel == idx && enabled) {
            const u32 hi = RGBA(242, 201, 76, 210);  // a gold outline on the chosen button
            fillRect(bx - 1, y - 1, 112, 1, hi);
            fillRect(bx - 1, y + 20, 112, 1, hi);
            fillRect(bx - 1, y, 1, 20, hi);
            fillRect(bx + 110, y, 1, 20, hi);
            const int nudge = (int)(sinf(titleT * 5.f) * 1.5f);
            text(bx - 9 - nudge, y + 7, ">", C_GOLD);
            text(bx + 113 + nudge, y + 7, "<", C_GOLD);
        }
        return hit;
    };
    if (item(0, by, "NEW GAME", true, HEX(0x5d7a2e))) requestNewGame();
    by += 22;
    if (item(1, by, "CONTINUE", hasSave, UI_BTN)) {
        if (load()) state = ST_PLAY;
    }
    by += 22;
    if (item(2, by, "SETTINGS", true, UI_BTN)) openSettings();
    by += 22;
    if (item(3, by, "QUIT", true, HEX(0x7a3a2a))) running = false;
    if (hasSave && saveInfo.ok) {  // what is on the save: so a player can tell their games apart before loading one
        const int cx = bx + 134, cy = 104, cw = 116, ch = 66;  // (right of the menu's glow, and inside the screen)
        panel(cx, cy, cw, ch, HEX(0x4a3524));
        fillRect(cx + 3, cy + 3, cw - 6, 11, UI_BG);
        text(cx + 7, cy + 6, "SAVED GAME", C_GOLD);
        const BiomeDef& bd = BIOME[saveInfo.biome];
        fillRect(cx + 6, cy + 18, 3, 9, bd.col);
        text(cx + 12, cy + 17, "DAY " + S(saveInfo.day) + "  " + SEASON_NAME[saveInfo.season], C_TEXT);
        text(cx + 12, cy + 27, bd.name, bd.col);
        text(cx + 7, cy + 40, "KILLS " + S(saveInfo.kills), C_TEXT);
        text(cx + 7, cy + 51, "COINS " + S(saveInfo.coins), C_GOLD);
        text(cx + 68, cy + 40, "MAPS " + S(saveInfo.maps), C_DIM);
        text(cx + 68, cy + 51, "GATES " + S(saveInfo.gates), C_DIM);
    }
    fillRect(0, LH - 28, LW, 28, RGBA(8, 6, 16, 110));  // a dim strip under the footer text
    fillRect(0, LH - 28, LW, 1, RGBA(146, 105, 58, 120));
    textC(LW / 2, LH - 22, "HUNT  GATHER  CRAFT  TRADE", C_GOLD, 1);
    text(LW - 78, LH - 12, "F11 FULLSCREEN", C_DIM, 1, false);
    textC(LW / 2, LH - 12, "MOVE " + keyName(K_UP) + keyName(K_LEFT) + keyName(K_DOWN) + keyName(K_RIGHT) + "   MOUSE AIM   LMB THROW   " + keyName(K_USE) + " INTERACT", C_DIM, 1);
}

void Game::drawPause() {
    fillRect(0, 0, LW, LH, RGBA(10, 6, 4, 200));
    panel(LW / 2 - 90, 22, 180, 180, HEX(0x4a3524));
    textC(LW / 2, 32, "PAUSED", C_GOLD, 3);
    int bx = LW / 2 - 60, by = 58;
    if (button(bx, by, 120, 17, "RESUME", true, HEX(0x5d7a2e))) state = ST_PLAY;
    by += 21;
    if (button(bx, by, 120, 17, audio.muted ? "SOUND: OFF" : "SOUND: ON")) {
        audio.muted = !audio.muted;
        saveSettings();
    }
    by += 21;
    if (button(bx, by, 120, 17, "SETTINGS")) openSettings();
    by += 21;
    if (button(bx, by, 120, 17, "HELP")) openHelp();
    by += 21;
    if (button(bx, by, 120, 17, "SAVE AND MAIN MENU", true, HEX(0x7a3a2a))) {
        save();
        state = ST_TITLE;
    }
    fillRect(LW / 2 - 70, by + 23, 140, 1, HEX(0x6b4a2e));
    textC(LW / 2, by + 29, "KILLS " + S(kills) + "    COINS EARNED " + S(sold), C_DIM, 1, false);
    textC(LW / 2, by + 39, "WORLD " + std::to_string(worldSeed), C_DIM, 1, false);
    textC(LW / 2, by + 49, "F11 FULLSCREEN", C_DIM, 1, false);
}

// draw into the canvas in logical coordinates: with hi-res on, the canvas holds LS x LS real pixels for each logical one
void Game::targetCanvas() {
    SDL_SetRenderTarget(ren, canvas);  // (switching to a texture target resets SDL's scale to 1)
    SDL_RenderSetScale(ren, (float)LS, (float)LS);
}

void Game::render() {
    targetCanvas();  // the canvas, with the hi-res scale: every frame starts here (SDL resets the scale to 1 whenever the target changes)
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    renderWorld(true);
    if (debugAI) drawAIDebug();
    // screens ease in: when one opens it slides up about ten pixels over a tenth of a second. (Not in test and tool runs, which capture exact frames.)
    static int slidePrev = -1;
    static Uint32 slideT0 = 0;
    static const bool slideOn = !(getenv("WILDWOOD_SAVE_DIR") && *getenv("WILDWOOD_SAVE_DIR"));
    if (state != slidePrev) {
        // a screen opening or closing has its own soft sound (not the title, and not build mode, which is not a window)
        auto overlay = [](int s) { return s != ST_PLAY && s != ST_TITLE && s != ST_BUILD; };
        if (slidePrev >= 0 && !overlay(slidePrev) && slidePrev != ST_TITLE && overlay(state))
            audio.playUI(S_UI_OPEN, 0.55f, 0.05f);
        else if (slidePrev >= 0 && overlay(slidePrev) && state == ST_PLAY)
            audio.playUI(S_UI_CLOSE, 0.5f, 0.05f);
        slidePrev = state;
        slideT0 = SDL_GetTicks();
    }
    {  // a tab or page changing inside the same screen gets a small tick
        static int tabKey = -1, tabState = -1;
        const int tk = state == ST_INVENTORY ? invTab : state == ST_SHOP ? 10 + shopTab : state == ST_SETTINGS ? 20 + settingsTab : state == ST_HELP ? 30 + helpPage : state == ST_SERVICE ? 40 + svcTab : -1;
        if (tk >= 0 && state == tabState && tabKey >= 0 && tk != tabKey) audio.playUI(S_UI_TAB, 0.6f, 0.06f);
        tabKey = tk;
        tabState = state;
    }
    int slideY = 0;
    if (slideOn && state != ST_PLAY && state != ST_TITLE && state != ST_MAP) {
        float k = std::min(1.f, (SDL_GetTicks() - slideT0) / 110.f);
        k = 1.f - (1.f - k) * (1.f - k);
        slideY = (int)((1.f - k) * 10.f);
    }
    auto slide = [&](const std::function<void()>& draw) {
        if (slideY <= 0) {
            draw();
            return;
        }
        const SDL_Rect vp = {0, slideY * LS, LW * LS, (LH - slideY) * LS};
        SDL_RenderSetViewport(ren, &vp);
        draw();
        SDL_RenderSetViewport(ren, nullptr);
    };
    if (slideY > 0) fillRect(0, 0, LW, slideY, RGBA(10, 6, 4, 170));  // (the strip the sliding screen has left behind, dimmed like the rest)
    switch (state) {
        case ST_TITLE: drawTitle(); break;
        case ST_PLAY: drawHud(); drawHsHud(); drawPortalFx(); break;
        case ST_BUILD: drawHud(); drawBuildMenu(); break;
        case ST_ANIMAL: drawHud(); drawAnimalMenu(); break;
        case ST_MACHINE: drawHud(); drawMachineMenu(); break;
        case ST_SHOP: {
            drawHud();
            const bool modal = amtCtx != AMT_NONE, clk = in.uiClick;  // the sell slider takes every click while open
            if (modal) in.uiClick = false;
            if (boardMode) drawBoard();
            else drawShop();
            if (modal) in.uiClick = clk;
            amountDraw();
            break;
        }
        case ST_SERVICE: drawHud(); drawService(); break;
        case ST_PAUSE: drawHud(); slide([&] { drawPause(); }); break;
        case ST_SETTINGS: drawHud(); slide([&] { drawSettings(); }); break;
        case ST_HELP: drawHud(); slide([&] { drawHelp(); }); break;
        case ST_QUEST: drawHud(); slide([&] { drawQuestPanel(); }); break;
        case ST_GATE: drawHud(); slide([&] { drawGatePanel(); }); break;
        case ST_INVENTORY: case ST_CHEST: {
            drawHud();
            if (state == ST_INVENTORY) fillRect(0, 0, LW, LH, RGBA(10, 6, 4, 170));  // the world behind the book, so nothing shows through the strip above the tabs
            // while the amount slider is open it takes every click: the screen under it is drawn but does not react
            const bool modal = amtCtx != AMT_NONE, clk = in.uiClick;
            if (modal) in.uiClick = false;
            slide([&] {
                if (state == ST_INVENTORY) drawInventory();
                else drawChest();
            });
            if (modal) in.uiClick = clk;
            amountDraw();
            break;
        }
        case ST_MAP: drawWorldMap(); break;  // (over the dimmed world, without the HUD)
    }
    if (state == ST_PLAY && !p.dead) drawReticle();
    else sprS(A.cursor, (int)in.mx, (int)in.my);
    if (cfg.showFps) {  // the frame counter (Settings > Video)
        const std::string fs = "FPS " + S((int)(fpsAvg + 0.5f));
        fillRect(LW - textW(fs) - 8, 2, textW(fs) + 6, 10, RGBA(10, 6, 4, 160));
        text(LW - textW(fs) - 5, 4, fs, fpsAvg < 30.f ? C_RED : C_GOLD, 1, false);
    }
    if (travelFade > 0) fillRect(0, 0, LW, LH, RGBA(0, 0, 0, (int)(255.f * std::min(1.f, travelFade / 0.6f))));  // fade in after a trip
}

// The canvas on to the window. With hi-res on, a window that is not a whole multiple of the canvas used to be filtered straight from the canvas, which softens every
// edge. Now the canvas is first enlarged by the next whole number with the nearest filter (every pixel stays a crisp block), and that is scaled down smoothly: the
// "sharp bilinear" way. Edges stay sharp, and only the thin seams between blocks are blended.
void Game::blitCanvas() {
    SDL_SetRenderTarget(ren, nullptr);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    int ww, wh;
    SDL_GetRendererOutputSize(ren, &ww, &wh);
    float sc;
    if (LS > 1) {  // the canvas has LS x the logical pixels: whole multiples of it stay perfectly sharp, anything between is filtered (linear)
        sc = std::min((float)ww / (LW * LS), (float)wh / (LH * LS));
        if (sc >= 1.f && fabsf(sc - roundf(sc)) < 0.02f) sc = roundf(sc);
        sc *= LS;  // real pixels per logical pixel
    } else {
        sc = std::min((float)ww / LW, (float)wh / LH);
        if (sc >= 1.f) sc = floorf(sc);
    }
    int dw = (int)(LW * sc), dh = (int)(LH * sc);
    offX = (float)((ww - dw) / 2);
    offY = (float)((wh - dh) / 2);
    presScale = sc;
    SDL_Rect dst{(int)offX, (int)offY, dw, dh};
    const float perCanvasPx = (float)dw / (float)(LW * LS);  // window pixels for each canvas pixel
    if (perCanvasPx > 1.05f && fabsf(perCanvasPx - roundf(perCanvasPx)) > 0.02f) {
        const int k = std::min(6, (int)ceilf(perCanvasPx));
        if (!sharpTex || sharpK != k) {  // (made once, and again only if the window moves to another whole number)
            if (sharpTex) SDL_DestroyTexture(sharpTex);
            sharpTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, LW * LS * k, LH * LS * k);
            sharpK = k;
            if (sharpTex) SDL_SetTextureScaleMode(sharpTex, SDL_ScaleModeLinear);
        }
        if (sharpTex) {
            SDL_ScaleMode oldMode = SDL_ScaleModeNearest;
            SDL_GetTextureScaleMode(canvas, &oldMode);
            SDL_SetTextureScaleMode(canvas, SDL_ScaleModeNearest);
            SDL_SetRenderTarget(ren, sharpTex);
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            SDL_RenderCopy(ren, canvas, nullptr, nullptr);
            SDL_SetTextureScaleMode(canvas, oldMode);
            SDL_SetRenderTarget(ren, nullptr);
            SDL_RenderCopy(ren, sharpTex, nullptr, &dst);
            return;
        }
    }
    SDL_RenderCopy(ren, canvas, nullptr, &dst);
}

void Game::present() {
    blitCanvas();
    devui::draw(*this);  // the F1 developer panel, over the window (nothing unless built with GATHERING_DEV_UI)
    SDL_RenderPresent(ren);
}

void Game::saveCanvas(const char* path) {
    SDL_SetRenderTarget(ren, canvas);
    int cw = LW, ch = LH;
    SDL_QueryTexture(canvas, nullptr, nullptr, &cw, &ch);  // (the canvas is drawn LS times as big as the logical size: the surface must be as big as what is read into it)
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, cw, ch, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
    SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
}
