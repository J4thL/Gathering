// game_settings.cpp - the SETTINGS screen (volumes + rebindable keys), the HELP pages, and loading / saving settings.txt.
#include <algorithm>
#include <fstream>
#include <sstream>
#include "core/game.hpp"

std::string Game::settingsPath() {
    const std::string s = savePath();
    const size_t k = s.find_last_of("/\\");
    return (k == std::string::npos ? std::string() : s.substr(0, k + 1)) + "settings.txt";
}

void Game::saveSettings() {
    std::ofstream f(settingsPath(), std::ios::trunc);
    if (!f) return;
    f << "sfx " << cfg.sfx << "\namb " << cfg.amb << "\nmuted " << (audio.muted ? 1 : 0) << "\nhires2 " << (cfg.hiRes ? 1 : 0) << "\nwindow " << winW << ' ' << winH << "\nfullscreen " << (fullscreen ? 1 : 0) << "\n";
    f << "shake " << cfg.shake << "\nshowfps " << (cfg.showFps ? 1 : 0) << "\npostfx " << (cfg.postFx ? 1 : 0) << "\nfineparticles " << (cfg.fineParticles ? 1 : 0) << "\n";
    for (int i = 0; i < K_COUNT; i++) f << "key " << i << ' ' << (int)cfg.key[i] << "\n";
}

// The hi-res option decides how the sprites are built, so it is read before they are (see init).
bool Game::readHiResSetting() {
    std::ifstream f(settingsPath());
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string k;
        long long a = 0;
        if (ss >> k >> a && k == "hires2") return a != 0;
    }
    return !getenv("WILDWOOD_SAVE_DIR");  // no choice made yet: hi-res is on for a real run (tests and tools set WILDWOOD_SAVE_DIR and keep the plain canvas)
}

// The window size and fullscreen choice, read before the window is made (see init). Values out of range are ignored.
void Game::readWindowSetting(int& w, int& h, bool& fs) {
    std::ifstream f(settingsPath());
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string k;
        ss >> k;
        long long a = 0, b = 0;
        if (k == "window" && ss >> a >> b && a >= 400 && a <= 16384 && b >= 225 && b <= 16384) { w = (int)a; h = (int)b; }
        else if (k == "fullscreen" && ss >> a) fs = a != 0;
    }
}

void Game::loadSettings() {
    std::ifstream f(settingsPath());
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::string k;
        long long a = 0, b = 0;
        ss >> k;
        if (k == "sfx" && ss >> a) cfg.sfx = (int)std::max(0LL, std::min(10LL, a));
        else if (k == "amb" && ss >> a) cfg.amb = (int)std::max(0LL, std::min(10LL, a));
        else if (k == "muted" && ss >> a) audio.muted = a != 0;
        else if (k == "hires2" && ss >> a) cfg.hiRes = a != 0;
        else if (k == "shake" && ss >> a) cfg.shake = (int)std::max(0LL, std::min(10LL, a));
        else if (k == "showfps" && ss >> a) cfg.showFps = a != 0;
        else if (k == "postfx" && ss >> a) cfg.postFx = a != 0;
        else if (k == "fineparticles" && ss >> a) cfg.fineParticles = a != 0;
        else if (k == "key" && ss >> a >> b && a >= 0 && a < K_COUNT && !keyReserved((SDL_Scancode)b) && b > 0 && b < SDL_NUM_SCANCODES) cfg.key[a] = (SDL_Scancode)b;
    }
    // a hand-edited file must not bind one key to two actions
    for (int i = 0; i < K_COUNT; i++)
        for (int j = i + 1; j < K_COUNT; j++)
            if (cfg.key[i] == cfg.key[j]) cfg.key[j] = KEYINFO[j].def == cfg.key[i] ? SDL_SCANCODE_UNKNOWN : KEYINFO[j].def;
    for (int i = 0; i < K_COUNT; i++)
        if (cfg.key[i] == SDL_SCANCODE_UNKNOWN) cfg.resetKeys();
    audio.sfxVol = cfg.sfx / 10.f;
}

std::string Game::keyName(int act) const {
    std::string s = SDL_GetScancodeName(cfg.key[act]);
    for (char& c : s) c = (char)toupper((unsigned char)c);
    return s.empty() ? "?" : s;
}

// the key a player pressed while a control was waiting for one: Esc cancels, a key already in use swaps with it
void Game::rebindKey(SDL_Scancode sc) {
    const int act = rebind;
    rebind = -1;
    if (sc == SDL_SCANCODE_ESCAPE) return;
    if (keyReserved(sc)) {
        msg("THAT KEY IS RESERVED", C_RED);
        audio.play(S_ERROR, 0.4f);
        return;
    }
    for (int i = 0; i < K_COUNT; i++)
        if (i != act && cfg.key[i] == sc) cfg.key[i] = cfg.key[act];  // swap, so no key ever does two things
    cfg.key[act] = sc;
    saveSettings();
    audio.play(S_CLICK, 0.5f);
}

void Game::openSettings() {
    settingsBack = state;
    state = ST_SETTINGS;
    rebind = -1;
}

void Game::updateSettings(float dt) {
    updateFx(dt);
    if (rebind < 0) {  // left / right turn the pages
        if (in.rightPressed) settingsTab = (settingsTab + 1) % 3;
        if (in.leftPressed) settingsTab = (settingsTab + 2) % 3;
    }
    if (in.escPressed && rebind < 0) {
        state = settingsBack;
        saveSettings();
    }
}

void Game::drawSettings() {
    fillRect(0, 0, LW, LH, RGBA(10, 6, 4, 170));
    const int X = 40, Y = 8, W = 320, H = 208;
    panel(X, Y, W, H, HEX(0x4a3524));
    titleStrip(X + 3, Y + 3, W - 6, 14);
    titleRibbon(X, Y, "SETTINGS", ui::G_GEAR, C_GOLD, ui::ACC_BLUE);
    textC(X + W - 56, Y + 7, "< > SWITCH PAGE", C_DIM, 1, false);
    // ---- the pages
    static const char* TABS[3] = {"AUDIO", "VIDEO", "CONTROLS"};
    for (int t = 0; t < 3; t++)
        if (button(X + 10 + t * 76, Y + 22, 72, 14, TABS[t], true, settingsTab == t ? HEX(0x7a5a1e) : HEX(0x3f3220))) {
            settingsTab = t;
            rebind = -1;
            cfgDrag[0] = cfgDrag[1] = cfgDrag[2] = false;
        }
    fillRect(X + 8, Y + 39, W - 16, 1, HEX(0x6a5030));
    const int cy = Y + 48;
    // one setting per row: its name and what it does on the left, the control (a switch or a slider) on the right
    auto toggleRow = [&](int y, const char* label, const std::string& desc, bool on, bool enabled, u32 descCol = C_DIM) -> bool {
        const int rx = X + 8, rw = W - 16, rh = 19;
        const bool over = enabled && inRect(rx, y, rw, rh);
        fillRect(rx, y, rw, rh, over ? RGBA(255, 230, 170, 32) : RGBA(0, 0, 0, 45));
        text(rx + 4, y + 2, label, enabled ? C_TEXT : C_DIM);
        text(rx + 4, y + 11, desc, descCol, 1, false);
        const int sx = rx + rw - 32, sy = y + 4;
        fillRect(sx, sy, 26, 11, HEX(0x1c130c));
        fillRect(sx + 1, sy + 1, 24, 9, !enabled ? HEX(0x3a3026) : on ? HEX(0x4a8a2e) : HEX(0x5a3a2a));
        fillRect(on ? sx + 15 : sx + 2, sy + 2, 9, 7, enabled ? HEX(0xefe2c0) : HEX(0x8a7a62));
        const char* st = on ? "ON" : "OFF";
        text(sx - textW(st) - 4, y + 6, st, !enabled ? C_DIM : on ? C_GREEN : C_DIM, 1, false);
        if (over && in.uiClick) {
            in.uiClick = false;
            in.lPressed = false;
            audio.play(S_CLICK, 0.5f);
            return true;
        }
        return false;
    };
    auto sliderRow = [&](int y, const char* label, const std::string& desc, int val, bool& drag) -> int {
        const int rx = X + 8, rw = W - 16;
        fillRect(rx, y, rw, 19, RGBA(0, 0, 0, 45));
        text(rx + 4, y + 2, label, C_TEXT);
        text(rx + 4, y + 11, desc, C_DIM, 1, false);
        int v = val + 1;
        sliderBar(X + 170, y + 8, 100, v, 11, drag);
        text(X + 282, y + 6, S(v - 1), C_GOLD);
        return v - 1;
    };
    const int ry = Y + 44, rs = 21;
    if (settingsTab == 0) {  // ---- audio
        const int sfx = sliderRow(ry, "SOUND EFFECTS", "HITS, FOOTSTEPS, THE FIRE'S CRACKLE", cfg.sfx, cfgDrag[0]);
        if (cfg.sfx != sfx) {
            cfg.sfx = sfx;
            audio.sfxVol = cfg.sfx / 10.f;
        }
        cfg.amb = sliderRow(ry + rs, "AMBIENCE", "WIND, RAIN, WATER AND ANIMALS", cfg.amb, cfgDrag[1]);
        if (toggleRow(ry + 2 * rs, "SOUND", "THE MASTER SWITCH FOR ALL SOUND", !audio.muted, true)) audio.muted = !audio.muted;
    } else if (settingsTab == 1) {  // ---- video
        if (toggleRow(ry, "FULLSCREEN", "F11 DOES THE SAME", fullscreen, true)) {
            fullscreen = !fullscreen;
            SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            saveSettings();
        }
        // hi-res: sprites and text are drawn with EPX2 smoothing at double resolution; the sprites are built at start-up, so it applies after a restart
        const bool needRestart = cfg.hiRes != (LS > 1);
        if (toggleRow(ry + rs, "HI-RES", needRestart ? "RESTART THE GAME TO APPLY" : "SMOOTHER SPRITES AND TEXT", cfg.hiRes, true, needRestart ? C_ORANGE : C_DIM)) {
            cfg.hiRes = !cfg.hiRes;
            saveSettings();
        }
        if (toggleRow(ry + 2 * rs, "SHOW FPS", "A FRAME COUNTER IN THE CORNER", cfg.showFps, true)) {
            cfg.showFps = !cfg.showFps;
            saveSettings();
        }
        if (toggleRow(ry + 3 * rs, "GLOW + BLUR", "BRIGHT LIGHTS GLOW, EDGES SOFTEN", cfg.postFx, true)) {
            cfg.postFx = !cfg.postFx;
            saveSettings();
        }
        if (toggleRow(ry + 4 * rs, "FINE SPECKS", LS > 1 ? "TINIER SPARKS AND DUST (HI-RES)" : "NEEDS HI-RES ON", cfg.fineParticles, LS > 1)) {
            cfg.fineParticles = !cfg.fineParticles;
            saveSettings();
        }
        cfg.shake = sliderRow(ry + 5 * rs, "SCREEN SHAKE", cfg.shake == 0 ? "NO SHAKE ON HITS OR BOSS ROARS" : "SHAKE ON HITS AND BOSS BLOWS", cfg.shake, cfgDrag[2]);
        text(X + 12, ry + 6 * rs + 2, "WINDOW: " + S(winW) + " X " + S(winH) + " - THE SIZE IS REMEMBERED", C_DIM, 1, false);
    } else {  // ---- controls
        text(X + 10, cy - 2, "CLICK A KEY, THEN PRESS THE NEW ONE", C_GOLD);
        const int cw = (W - 20) / 2, per = (K_COUNT + 1) / 2;
        for (int i = 0; i < K_COUNT; i++) {
            const int x = X + 10 + (i / per) * (cw + 4), y = cy + 8 + (i % per) * 13;
            text(x, y + 3, KEYINFO[i].label, C_TEXT);
            const std::string nm = rebind == i ? "PRESS A KEY" : keyName(i);
            if (button(x + 72, y, cw - 74, 11, nm, true, rebind == i ? HEX(0x7a5a1e) : HEX(0x3f3220))) rebind = rebind == i ? -1 : i;
        }
        const int fy = cy + 8 + per * 13 + 2;
        textC(X + W / 2, fy, "FIXED: RIGHT CLICK (MELEE), 1-8 HOTBAR, ARROWS, TAB, ENTER, ESC, F11", C_DIM, 1, false);
        if (button(X + 10, Y + H - 22, 90, 14, "DEFAULT KEYS", true, HEX(0x4a3a5e))) {
            cfg.resetKeys();
            rebind = -1;
        }
    }
    if (button(X + W - 70, Y + H - 22, 60, 14, "BACK", true, HEX(0x5d7a2e))) {
        state = settingsBack;
        saveSettings();
    }
    if (!in.l) {
        if (cfgDrag[0] || cfgDrag[1] || cfgDrag[2]) saveSettings();  // (a slider was let go)
        cfgDrag[0] = cfgDrag[1] = cfgDrag[2] = false;
    }
}

// ---------------------------------------------------------------- HELP pages
void Game::openHelp() {
    helpBack = state;
    state = ST_HELP;
    helpPage = 0;
}

void Game::updateHelp(float dt) {
    updateFx(dt);
    if (in.escPressed) state = helpBack;
    helpPage = std::max(0, std::min(HELP_PAGES - 1, helpPage + (in.wheel < 0 ? 1 : in.wheel > 0 ? -1 : 0)));
}

void Game::drawHelp() {
    fillRect(0, 0, LW, LH, RGBA(10, 6, 4, 170));
    const int X = 40, Y = 8, W = 320, H = 208;
    panel(X, Y, W, H, HEX(0x4a3524));
    titleStrip(X + 3, Y + 3, W - 6, 14);
    static const char* TITLES[HELP_PAGES] = {"CONTROLS", "HUNTING", "GATHERING AND CRAFTING", "TOWN, FARM AND TRAVEL", "THE PACK"};
    titleRibbon(X, Y, std::string("HELP - ") + TITLES[helpPage] + "   " + S(helpPage + 1) + "/" + S(HELP_PAGES), ui::G_HELP, C_GOLD, ui::ACC_BLUE);
    std::vector<std::string> L;
    auto k = [&](int a) { return keyName(a); };
    switch (helpPage) {
        case 0:
            break;  // (drawn below as key caps)
        case 1:
            L = {"ANIMALS FLEE, FIGHT OR STALK DEPENDING ON THEIR KIND.",
                 "A WOUNDED ANIMAL BLEEDS: IT LEAVES A BLOOD TRAIL AND LOSES HEALTH.",
                 "FOLLOW THE TRAIL - A KILL FROM BLEEDING STILL COUNTS FOR YOU.",
                 "AGGRESSIVE ANIMALS GIVE UP A CHASE AFTER A WHILE OR A DISTANCE.",
                 "ARROWS AND BOLTS ARE USED UP WHEN THEY HIT - A MISS CAN BE PICKED UP.",
                 "HOLD " + k(K_USE) + " AT A CARCASS TO TAKE HIDE, MEAT AND MORE.",
                 "THE BESTIARY (PACK) REWARDS HUNTING EACH SPECIES. THE JOURNAL LISTS YOUR GOALS."};
            break;
        case 2:
            L = {"HOLD " + k(K_USE) + " AT TREES, ROCKS AND PLANTS: AXE FOR TREES, PICKAXE FOR ORE.",
                 "CRAFT IN THE PACK (CRAFTING TAB): MAX CRAFTS AS MANY AS YOU CAN.",
                 "CRAFTED THINGS ROLL A QUALITY: NORMAL, GOOD, OUTSTANDING, EXCELLENT OR MASTERPIECE. BETTER QUALITY: BETTER STATS AND PRICE.",
                 "YOU CAN CARRY UP TO 150% OF YOUR LIMIT, BUT YOU MOVE SLOWER.",
                 "SELL AT THE SHOP: SELL 1, ... FOR AN AMOUNT SLIDER, OR ALL."};
            break;
        case 3:
            L = {"THE FOUR GATES OUT OF THE HOME FOREST START SEALED:",
                 "DESERT, THEN SWAMP, SNOW AND MOUNTAIN, IN THAT ORDER - EACH ASKS THE LAST BOSS TO FALL.",
                 "WALK INTO A GATE TO SEE ITS OFFERING - THE MAP (" + k(K_MAP) + ") LISTS THEM TOO.",
                 "BUILD ON THE HOMESTEAD: " + k(K_BUILD) + " BUILD MENU, FARM TOOLS ON THE HOTBAR.",
                 "THE ELDER GIVES QUESTS - THE SHOP BUYS AND SELLS."};
            break;
        default:
            L = {"CLICK A STACK TO SELECT IT - THE INFO CARD SHOWS ITS ACTION BUTTON.",
                 "DRAG A STACK ONTO ANOTHER SLOT TO MOVE, MERGE OR SWAP IT, OR ONTO A HOTBAR SLOT TO EQUIP IT.",
                 "DOUBLE CLICK OR RIGHT CLICK: USE / EQUIP.   SHIFT + CLICK: THE SAME.",
                 "HOVER A STACK AND PRESS 1-8 TO PUT IT ON THAT HOTBAR SLOT.",
                 "THE SLIDER SETS HOW MANY - SPLIT MAKES A NEW STACK, DROP DROPS THEM."};
            break;
    }
    if (helpPage == 0) {  // ---- the controls as key caps: the keys on the left, what they do beside them (two columns)
        struct KeyRow { std::vector<std::string> keys; const char* what; };
        const std::vector<KeyRow> left = {{{k(K_UP), k(K_LEFT), k(K_DOWN), k(K_RIGHT)}, "MOVE"},
                                          {{k(K_SPRINT)}, "SPRINT"},
                                          {{k(K_USE)}, "INTERACT / GATHER"},
                                          {{"LMB"}, "HOLD TO THROW / DRAW"},
                                          {{k(K_MELEE)}, "MELEE (TAP / HOLD)"},
                                          {{k(K_DODGE)}, "DODGE ROLL"},
                                          {{k(K_HEAL)}, "BANDAGE"},
                                          {{k(K_MOUNT)}, "MOUNT"},
                                          {{k(K_COMMAND)}, "COMPANION ORDER"}};
        const std::vector<KeyRow> right = {{{"1-8"}, "HOTBAR (WHEEL TOO)"},
                                           {{k(K_PACK)}, "PACK"},
                                           {{k(K_MAP)}, "MAP"},
                                           {{"TAB"}, "MINIMAP"},
                                           {{k(K_HELP)}, "HELP CARD"},
                                           {{k(K_BUILD)}, "BUILD MENU"},
                                           {{k(K_ROTATE)}, "ROTATE"},
                                           {{k(K_DEMOLISH)}, "DEMOLISH"},
                                           {{"ESC"}, "PAUSE MENU"},
                                           {{"F11"}, "FULLSCREEN"}};
        auto drawCol = [&](const std::vector<KeyRow>& rows, int cx) {
            for (size_t i = 0; i < rows.size(); i++) {
                const int y = Y + 28 + (int)i * 14;
                if (i % 2 == 0) fillRect(cx - 3, y - 2, 150, 14, RGBA(0, 0, 0, 35));
                int kx = cx;
                for (const std::string& nm : rows[i].keys) {
                    const int w = textW(nm) + 6;
                    fillRect(kx, y + 10, w, 1, HEX(0x7a6a50));  // the key's thickness
                    fillRect(kx, y, w, 10, HEX(0xe8dcc0));
                    fillRect(kx, y, w, 1, HEX(0xf8f0dc));
                    text(kx + 3, y + 2, nm, HEX(0x3a2616), 1, false);
                    kx += w + 2;
                }
                text(std::max(cx + 64, kx + 4), y + 2, rows[i].what, C_TEXT, 1, false);
            }
        };
        drawCol(left, X + 12);
        drawCol(right, X + 12 + 152);
        textC(X + W / 2, Y + H - 34, "CHANGE ANY KEY IN SETTINGS.", C_DIM, 1, false);
    } else {  // ---- the other pages: bullet points on banded rows, long lines wrapped to the panel
        const int maxW = W - 36;
        int y = Y + 26;
        for (size_t i = 0; i < L.size(); i++) {
            std::vector<std::string> lines;
            std::string cur, word;
            std::istringstream ws(L[i]);
            while (ws >> word) {
                const std::string t = cur.empty() ? word : cur + " " + word;
                if (!cur.empty() && textW(t) > maxW) {
                    lines.push_back(cur);
                    cur = word;
                } else
                    cur = t;
            }
            if (!cur.empty()) lines.push_back(cur);
            const int h = (int)lines.size() * 10 + 4;
            if (i % 2 == 0) fillRect(X + 8, y - 2, W - 16, h, RGBA(0, 0, 0, 35));
            fillRect(X + 12, y + 2, 3, 3, C_GOLD);
            for (size_t j = 0; j < lines.size(); j++) text(X + 20, y + (int)j * 10, lines[j], C_TEXT, 1, false);
            y += h + 2;
        }
    }
    for (int i = 0; i < HELP_PAGES; i++) fillRect(X + W / 2 - HELP_PAGES * 4 + i * 8, Y + H - 17, 4, 4, i == helpPage ? C_GOLD : HEX(0x6a5030));  // page dots
    if (button(X + 10, Y + H - 22, 50, 14, "PREV", helpPage > 0, HEX(0x4a3a2a))) helpPage--;
    if (button(X + 66, Y + H - 22, 50, 14, "NEXT", helpPage < HELP_PAGES - 1, HEX(0x4a3a2a))) helpPage++;
    if (button(X + W - 70, Y + H - 22, 60, 14, "BACK", true, HEX(0x5d7a2e))) state = helpBack;
}
