// game_forest_atmos.cpp - the home forest's light and air, drawn (the model, the textures and the maths are world/forest_atmos.hpp; this file only feeds it the game's clock, sky
// and weather and puts what it makes on the screen):
//   drawForestGround  before the darkness: dappled light under the canopy (leaf shade with the sky's gaps in it, the sun's coins in the gaps, a finer pair sliding the other way)
//   drawForestAir     after the lighting: morning mist and after-rain mist that gather where the air is wet, shafts of sun (or of a bright moon) through gaps in the crowns
//                     with dust drifting in them, and a soft vignette when the hunter is deep under the trees
// The world's own colour grade, the forest's night colour and the old golden hour beams (game_light.cpp) are told about this too: the sliders of the dev UI scale all of it,
// "forest atmosphere" being the master (0 brings back the old forest exactly).
#include <algorithm>
#include <cmath>
#include "core/game.hpp"
#include "core/logic_util.hpp"

namespace {
SDL_Texture* makeTex(SDL_Renderer* ren, const Img& im, SDL_BlendMode bm, bool linear) {
    const std::string old = SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY) ? SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY) : "0";  // a copy: SDL frees its own string when the hint changes
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, linear ? "1" : "0");
    SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, im.w, im.h);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, old.c_str());
    if (t) {
        SDL_UpdateTexture(t, nullptr, im.p.data(), im.w * 4);
        SDL_SetTextureBlendMode(t, bm);
    }
    return t;
}
// the mesh as SDL vertices, the layer's colour folded into each corner (so no texture colour mod is needed)
void drawMesh(SDL_Renderer* ren, SDL_Texture* tex, const fatmos::Mesh& m, const uint8_t rgb[3], float alphaScale = 1.f) {
    if (!tex || m.idx.empty()) return;
    static std::vector<SDL_Vertex> vs;
    vs.resize(m.v.size());
    for (size_t i = 0; i < m.v.size(); i++) {
        const fatmos::Vtx& v = m.v[i];
        vs[i] = SDL_Vertex{SDL_FPoint{v.x, v.y}, SDL_Color{(Uint8)(rgb[0] * v.r / 255), (Uint8)(rgb[1] * v.g / 255), (Uint8)(rgb[2] * v.b / 255), (Uint8)std::min(255.f, v.a * alphaScale)}, SDL_FPoint{v.u, v.v}};
    }
    SDL_RenderGeometry(ren, tex, vs.data(), (int)vs.size(), m.idx.data(), (int)m.idx.size());
}
}  // namespace

// The baked maps of this map (canopy, wetness, the wood's character), made when they are missing or when the trees have changed (a felled tree changes the count).
bool Game::forestFieldsReady() {
    if (world.mapId != B_HOME && world.mapId != B_HOMESTEAD) return false;
    if (!faFields.ok() || faFields.mapId != world.mapId || faFields.props != world.props.size()) fatmos::buildFields(world, faFields);
    return true;
}
float Game::forestCanopyHere() { return forestFieldsReady() ? faFields.canopy.at(p.pos.x, p.pos.y) : 0.f; }

// Builds this frame's layers (once per frame: the ground pass and the air pass share them). False where the forest's light and air do not apply.
bool Game::forestAtmosCompose() {
    if ((world.mapId != B_HOME && world.mapId != B_HOMESTEAD) || interior >= 0 || delve >= 0 || state == ST_TITLE) return faActive = false;
    const WorldTune& t = world.tune;
    const float share = clampf(bw[B_HOME] + bw[B_HOMESTEAD], 0.f, 1.f) * clampf(t.forestAtmos, 0.f, 1.f);
    if (share < 0.02f) return faActive = false;
    if (faStampT == timeAcc && faStampX == camX && faStampY == camY) return faActive;
    faStampT = timeAcc; faStampX = camX; faStampY = camY;
    if (!faShade) {  // the pictures, made once
        faShade = makeTex(ren, fatmos::bakeShade(128), SDL_BLENDMODE_BLEND, false);  // (the shade, the coins and the mist are posterized pictures: nearest filtering keeps their steps crisp)
        faSpots = makeTex(ren, fatmos::bakeSpots(128), SDL_BLENDMODE_ADD, false);
        faMist = makeTex(ren, fatmos::bakeMist(128), SDL_BLENDMODE_BLEND, false);
        faBeam = makeTex(ren, fatmos::bakeBeam(), SDL_BLENDMODE_ADD, true);
        faVig = makeTex(ren, fatmos::bakeVignette(), SDL_BLENDMODE_BLEND, true);
        faGlow = makeTex(ren, fatmos::bakeGlow(), SDL_BLENDMODE_ADD, true);
    }
    forestFieldsReady();
    const float dt = faCanT < 0.f ? 0.f : clampf(timeAcc - faCanT, 0.f, 0.5f);  // (how soaked the wood is, faDamp, is kept by updateAmbience, so the sound has it with the atmosphere off too)
    faCanT = timeAcc;
    faCanopyHunter += (faFields.canopy.at(p.pos.x, p.pos.y) - faCanopyHunter) * clampf(dt * 1.5f, 0.f, 1.f);
    fatmos::Frame f;
    f.camX = (float)camX; f.camY = (float)camY; f.W = (float)LW; f.H = (float)LH;
    f.tod = tod(); f.day = daylight(); f.season = season();
    f.timeAcc = timeAcc; f.windT = windT;
    f.skyCover = skyCover(); f.storm = stormK; f.damp = faDamp; f.moon = moonK();
    f.fk = share;
    f.kDapple = clampf(t.forestDapple, 0.f, 1.f); f.kMist = clampf(t.forestMist, 0.f, 1.f); f.kShafts = clampf(t.forestShafts, 0.f, 1.f);
    f.hunterCanopy = faCanopyHunter;
    f.kChar = clampf(t.forestCharacter, 0.f, 1.f);
    f.focusX = p.pos.x; f.focusY = p.pos.y - 8.f;
    fatmos::composeLayers(faFields, f, faLayers);
    return faActive = true;
}

// sunlit leaves: the sun's coins, faint, over the crowns and everything under them (the ground's own shade and coins were drawn under the trees)
void Game::drawForestCrowns() {
    if (!forestAtmosCompose()) return;
    drawMesh(ren, faSpots, faLayers.spotsB, faLayers.spotRGB, 0.30f);
}

void Game::drawForestGround() {
    if (!forestAtmosCompose()) return;
    const fatmos::Layers& L = faLayers;
    drawMesh(ren, faShade, L.shadeA, L.shadeRGB);
    drawMesh(ren, faShade, L.shadeB, L.shadeRGB);
    drawMesh(ren, faSpots, L.spotsA, L.spotRGB);
    drawMesh(ren, faSpots, L.spotsB, L.spotRGB);
}

void Game::drawForestAir() {
    if (!forestAtmosCompose()) return;
    const fatmos::Layers& L = faLayers;
    drawMesh(ren, faMist, L.mistA, L.mistRGB);
    drawMesh(ren, faMist, L.mistB, L.mistRGB);
    drawMesh(ren, faBeam, L.beams, L.beamRGB);
    drawMesh(ren, faGlow, L.pools, L.beamRGB);  // the pools of light where the shafts land
    if (!L.motes.empty()) {  // dust and pollen in the light: single bright points
        SDL_BlendMode oldBm = SDL_BLENDMODE_NONE;
        SDL_GetRenderDrawBlendMode(ren, &oldBm);
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_ADD);
        for (const fatmos::Mote& m : L.motes) {
            if (m.a < 6) continue;
            SDL_SetRenderDrawColor(ren, L.beamRGB[0], L.beamRGB[1], L.beamRGB[2], m.a);
            const SDL_Rect r{(int)floorf(m.x), (int)floorf(m.y), 1, 1};
            SDL_RenderFillRect(ren, &r);
        }
        SDL_SetRenderDrawBlendMode(ren, oldBm);
    }
    if (L.vigAlpha > 2.f && faVig) {  // under the thick of the crowns the edges of the picture close in a little
        fatmos::Mesh vm;
        const uint8_t a = (uint8_t)std::min(255.f, L.vigAlpha);
        const float W = (float)LW, H = (float)LH;
        vm.v = {{0, 0, 0, 0, L.vigRGB[0], L.vigRGB[1], L.vigRGB[2], a}, {W, 0, 1, 0, L.vigRGB[0], L.vigRGB[1], L.vigRGB[2], a},
                {0, H, 0, 1, L.vigRGB[0], L.vigRGB[1], L.vigRGB[2], a}, {W, H, 1, 1, L.vigRGB[0], L.vigRGB[1], L.vigRGB[2], a}};
        vm.idx = {0, 1, 2, 1, 3, 2};
        const uint8_t white[3] = {255, 255, 255};
        drawMesh(ren, faVig, vm, white);
    }
}
