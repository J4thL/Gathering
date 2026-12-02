// game_post.cpp - screen effects for an HD-2D feel: bloom (bright things bleed light) and tilt-shift (soft top and bottom edges).
// Plain SDL2 render targets and blend modes only, no shaders. Put this file in src/core/ and add it to WILDWOOD_CORE in CMakeLists.txt.
//
// Three small textures hold the work:
//   ppA  half the canvas      the finished frame, shrunk once (linear filter)
//   ppB  quarter size         shrunk again: a soft copy of the whole picture (used for the tilt-shift blur)
//   ppC  eighth size          the bright parts of ppB only (used for the bloom)
#include <algorithm>
#include <cmath>
#include "core/game.hpp"

namespace {
SDL_Texture* makePP(SDL_Renderer* ren, int w, int h) {
    SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, std::max(1, w), std::max(1, h));
    if (t) {
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);  // smooth when it is shrunk or stretched: that IS the blur
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    }
    return t;
}
}  // namespace

// Call this from renderWorld() right after the vignette (sprS(A.vignette, 0, 0)) and before the floating texts and the HUD,
// so the HUD stays sharp. `night` is the same night2 value drawSkyFx gets (0 = day, 1 = night).
void Game::drawPostFx(float night) {
    if (!cfg.postFx || !ren || !canvas || state == ST_TITLE) return;

    // ---- the small textures (made once; made again if the hi-res setting LS changes)
    if (ppA && ppLS != LS) {
        SDL_DestroyTexture(ppA), SDL_DestroyTexture(ppB), SDL_DestroyTexture(ppC);
        ppA = ppB = ppC = nullptr;
    }
    if (!ppA) {
        ppA = makePP(ren, LW * LS / 2, LH * LS / 2);
        ppB = makePP(ren, LW / 4, LH / 4);
        ppC = makePP(ren, LW / 8, LH / 8);
        ppLS = LS;
    }
    if (!ppA || !ppB || !ppC) return;

    // ---- can this renderer subtract? (the software renderer cannot: then there is no bloom, only the tilt-shift)
    static int subOk = -1;
    static SDL_BlendMode subBm = SDL_BLENDMODE_NONE;
    SDL_BlendMode oldDraw = SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(ren, &oldDraw);
    if (subOk < 0) {
        // result = what is already there minus the colour drawn (alpha is left alone)
        const SDL_BlendMode m = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_REV_SUBTRACT,
                                                         SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
        subOk = SDL_SetRenderDrawBlendMode(ren, m) == 0 ? 1 : 0;
        if (subOk) subBm = m;
        SDL_SetRenderDrawBlendMode(ren, oldDraw);
    }

    // ---- 1 and 2: shrink the finished frame twice
    SDL_ScaleMode oldMode = SDL_ScaleModeNearest;
    SDL_GetTextureScaleMode(canvas, &oldMode);
    SDL_SetTextureScaleMode(canvas, SDL_ScaleModeLinear);  // (the canvas is normally sharp pixels; shrinking it needs the smooth filter)
    SDL_SetRenderTarget(ren, ppA);
    SDL_RenderCopy(ren, canvas, nullptr, nullptr);
    SDL_SetTextureScaleMode(canvas, oldMode);
    SDL_SetRenderTarget(ren, ppB);
    SDL_RenderCopy(ren, ppA, nullptr, nullptr);

    // ---- 3: keep only the bright parts (subtract a threshold). Lower at night, so only lights and glows are above it in the dark.
    if (subOk) {
        SDL_SetRenderTarget(ren, ppC);
        SDL_RenderCopy(ren, ppB, nullptr, nullptr);
        const float thr = 0.88f - 0.08f * night;  // 0..1: only what is really bright blooms (the lit ground is about 0.9 at night, so it just edges over)
        const Uint8 th = (Uint8)(255.f * thr);
        SDL_SetRenderDrawBlendMode(ren, subBm);
        SDL_SetRenderDrawColor(ren, th, th, th, 255);
        SDL_RenderFillRect(ren, nullptr);
        SDL_SetRenderDrawBlendMode(ren, oldDraw);
    }

    // ---- back onto the canvas (in logical coordinates, with hi-res scaling)
    targetCanvas();

    // tilt-shift: the soft copy fades in over the top and bottom of the picture, so the middle (where you play) stays sharp.
    // (the half-size copy, ppA: soft but still readable; the quarter-size one is too blocky for this much pixel art)
    {
        constexpr float BAND = 0.18f;   // how much of the screen height each soft band covers
        constexpr float TOP_A = 0.55f;  // how blurred the very edge is (1 = fully the soft copy). Keep it modest so monsters at the edge stay readable
        const float bh = LH * BAND;
        SDL_SetTextureBlendMode(ppA, SDL_BLENDMODE_BLEND);
        static const int idx[6] = {0, 1, 2, 1, 3, 2};
        for (int side = 0; side < 2; side++) {
            const float y0 = side == 0 ? 0.f : LH - bh, y1 = side == 0 ? bh : (float)LH;
            const Uint8 aOuter = (Uint8)(255.f * TOP_A), aInner = 0;  // strongest at the screen edge, none towards the middle
            const Uint8 aTop = side == 0 ? aOuter : aInner, aBot = side == 0 ? aInner : aOuter;
            SDL_Vertex v[4];
            v[0] = SDL_Vertex{SDL_FPoint{0.f, y0}, SDL_Color{255, 255, 255, aTop}, SDL_FPoint{0.f, y0 / LH}};
            v[1] = SDL_Vertex{SDL_FPoint{(float)LW, y0}, SDL_Color{255, 255, 255, aTop}, SDL_FPoint{1.f, y0 / LH}};
            v[2] = SDL_Vertex{SDL_FPoint{0.f, y1}, SDL_Color{255, 255, 255, aBot}, SDL_FPoint{0.f, y1 / LH}};
            v[3] = SDL_Vertex{SDL_FPoint{(float)LW, y1}, SDL_Color{255, 255, 255, aBot}, SDL_FPoint{1.f, y1 / LH}};
            SDL_RenderGeometry(ren, ppA, v, 4, idx, 6);
        }
        SDL_SetTextureBlendMode(ppA, SDL_BLENDMODE_NONE);
    }

    // bloom: the bright parts, stretched back over the whole screen (so they are soft), added on top. Warm tint, stronger at night.
    if (subOk) {
        const float k = 0.30f + 0.45f * night;  // how strong: soft by day, a clear halo at night
        SDL_SetTextureBlendMode(ppC, SDL_BLENDMODE_ADD);
        SDL_SetTextureColorMod(ppC, 255, (Uint8)(245 - 13 * night), (Uint8)(225 - 25 * night));  // warm, a little more so at night
        SDL_SetTextureAlphaMod(ppC, (Uint8)(255.f * std::min(1.f, k)));
        const SDL_Rect whole{0, 0, LW, LH};
        SDL_RenderCopy(ren, ppC, nullptr, &whole);
        SDL_SetTextureColorMod(ppC, 255, 255, 255);
        SDL_SetTextureAlphaMod(ppC, 255);
        SDL_SetTextureBlendMode(ppC, SDL_BLENDMODE_NONE);
    }
    SDL_SetRenderDrawBlendMode(ren, oldDraw);
}
