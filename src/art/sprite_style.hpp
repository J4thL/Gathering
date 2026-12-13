// sprite_style.hpp - the shared finishing pass for characters and animals (the "reference look": coloured contours instead of black,
// a top rim light and underside shading for volume, and an optional white "sticker" outline on animals so they read against the ground).
// It works on the finished Img, using the universal outline colour OUT as the marker for the contour, so every existing sprite
// painter (animals of all body plans, the hunter) gets the same look without being redrawn.
#pragma once
#include "core/gfx.hpp"

constexpr u32 ANIMAL_RIM = 0xfff4efe6;  // warm white

// Richer fur: a little more saturation and contrast on every drawn pixel (the white rim and the transparent pixels are left alone), so the animals hold their
// own against the lime grass. Snow whites stay white; shadows get a touch deeper.
inline void richenActor(Img& im, u32 outCol, float sat = 1.22f, float contrast = 1.08f) {  // outCol: the contour marker, kept as it is for styleActor
    for (auto& c : im.p) {
        if (!cA(c) || c == ANIMAL_RIM || c == outCol) continue;
        const float r = cR(c) / 255.f, g = cG(c) / 255.f, b = cB(c) / 255.f;
        const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), l = (mx + mn) * 0.5f;
        auto ch = [&](float v) { return std::max(0.f, std::min(1.f, ((l + (v - l) * sat) - 0.5f) * contrast + 0.5f)); };
        c = RGBA((int)(ch(r) * 255.f), (int)(ch(g) * 255.f), (int)(ch(b) * 255.f), cA(c));
    }
}

// mode 0: contour = darkened colour of what it surrounds (characters); mode 1: contour = white rim with a dark inner line (animals);
// mode 2: no contour (the flat reference look)
inline void styleActor(Img& im, u32 outCol, int mode) {
    if (mode == 2) {  // flat pixel-art finish: no contour at all - the shapes and the colour contrast carry the silhouette
        for (auto& c : im.p)
            if (c == outCol) c = 0u;
        return;
    }
    auto isOut = [&](int x, int y) { return im.in(x, y) && im.get(x, y) == outCol; };
    auto isFill = [&](int x, int y) { return im.in(x, y) && cA(im.get(x, y)) && im.get(x, y) != outCol; };
    Img o = im;
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) {
            if (isOut(x, y)) {
                if (mode == 1) {  // a rim only on the outside: a contour squeezed between two parts of the body (the gap between legs) stays dark
                    const bool squeezed = (isFill(x - 1, y) && isFill(x + 1, y)) || (isFill(x, y - 1) && isFill(x, y + 1));
                    if (!squeezed) o.set(x, y, ANIMAL_RIM);
                    continue;
                }
                int r = 0, g = 0, b = 0, n = 0;
                for (int d = 0; d < 4; d++) {
                    const int nx = x + (d == 0) - (d == 1), ny = y + (d == 2) - (d == 3);
                    if (isFill(nx, ny)) {
                        const u32 c = im.get(nx, ny);
                        r += cR(c), g += cG(c), b += cB(c), n++;
                    }
                }
                if (n) o.set(x, y, RGBA(r / n * 40 / 100, g / n * 38 / 100, b / n * 46 / 100));  // dark, slightly cool
                continue;
            }
            if (!isFill(x, y)) continue;
            const u32 c = im.get(x, y);
            const bool edgeUp = !isFill(x, y - 1) && !isOut(x, y - 1) ? true : isOut(x, y - 1);
            const bool edgeDown = isOut(x, y + 1) || !cA(im.get(x, y + 1));
            const bool edgeSide = isOut(x - 1, y) || isOut(x + 1, y);
            u32 v = c;
            if (mode == 1 && (edgeUp || edgeDown || edgeSide)) v = shadeC(c, 0.72f);  // the dark inner contour inside the white rim
            else if (edgeUp) v = shadeC(c, 1.14f);                                    // rim light from above
            else if (edgeDown) v = shadeC(c, 0.84f);                                  // underside
            o.set(x, y, v);
        }
    im = o;
}

// Redraws a picture smaller (k < 1) about the point (ax, ay), which stays where it is (a foot anchor): each new pixel takes the colour that fills most of
// the patch of old pixels it covers, so the flat bands of the cell shading stay flat and no new colours appear. A rarer colour that stands out from the
// dominant one (an eye, a highlight, a tooth) is favoured, so small details survive; a pixel is empty when less than half its patch is drawn. Meant to be
// applied BEFORE the contour is drawn. The canvas keeps its size.
inline void shrinkAbout(Img& im, float k, float ax, float ay) {
    if (k >= 0.999f) return;
    const Img src = im;
    const float half = 0.5f / k;
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++) {
            const float sx = ax + (x + 0.5f - ax) / k, sy = ay + (y + 0.5f - ay) / k;
            const int x0 = (int)ceilf(sx - half - 0.5f), x1 = (int)floorf(sx + half - 0.5f), y0 = (int)ceilf(sy - half - 0.5f), y1 = (int)floorf(sy + half - 0.5f);
            u32 col[16]; int cnt[16], nc = 0, total = 0, solid = 0;
            for (int yy = y0; yy <= y1; yy++)
                for (int xx = x0; xx <= x1; xx++) {
                    total++;
                    const u32 c = src.get(xx, yy);
                    if (cA(c) < 60) continue;
                    solid++;
                    int i = 0;
                    while (i < nc && col[i] != c) i++;
                    if (i == nc && nc < 16) { col[nc] = c; cnt[nc] = 0; nc++; }
                    if (i < nc) cnt[i]++;
                }
            if (total == 0 || solid * 2 < total || nc == 0) { im.set(x, y, 0); continue; }
            int dom = 0;
            for (int i = 1; i < nc; i++) if (cnt[i] > cnt[dom]) dom = i;
            int best = dom;
            float bs = (float)cnt[dom];
            for (int i = 0; i < nc; i++) {
                if (i == dom) continue;
                const float d = (abs((int)cR(col[i]) - (int)cR(col[dom])) + abs((int)cG(col[i]) - (int)cG(col[dom])) + abs((int)cB(col[i]) - (int)cB(col[dom]))) / 765.f;
                const float sc = cnt[i] * (1.f + 1.6f * d);
                if (sc > bs) { bs = sc; best = i; }
            }
            im.set(x, y, col[best]);
        }
}

// Redraws a set of frames of one object smaller (k < 1) about its anchor (see shrinkAbout), crops them all to the same box (so the anchor still lines up from one frame to
// the next and the texture holds no empty margin) and moves the anchor to match. k >= 1 leaves the frames as they are.
inline void shrinkFrames(std::vector<Img>& frames, float k, int& ax, int& ay) {
    if (k >= 0.999f || frames.empty()) return;
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
    for (Img& im : frames) {
        shrinkAbout(im, k, ax + 0.5f, ay + 1.f);
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++)
                if (cA(im.get(x, y)) > 0) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    }
    if (x1 < 0) return;
    x0 = std::max(0, x0 - 1); y0 = std::max(0, y0 - 1);
    x1 = std::min(frames[0].w - 1, x1 + 1); y1 = std::min(frames[0].h - 1, y1 + 1);
    for (Img& im : frames) {
        Img o(x1 - x0 + 1, y1 - y0 + 1);
        for (int y = 0; y < o.h; y++)
            for (int x = 0; x < o.w; x++) o.set(x, y, im.get(x + x0, y + y0));
        im = std::move(o);
    }
    ax -= x0;
    ay -= y0;
}

// A lone shaded pixel (no 4-neighbour of its own colour) whose colour is close to what surrounds it is a shading step that landed on its own, not a detail:
// it is folded into the neighbouring colour. Eyes, teeth and other contrasting details (further than maxDist from the neighbours) are kept. OUT stays as it is.
inline void foldShadeNoise(Img& im, u32 outCol, int maxDist = 150, int passes = 2) {
    for (int pass = 0; pass < passes; pass++) {
        const Img src = im;
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++) {
                const u32 c = src.get(x, y);
                if (cA(c) < 255 || c == outCol) continue;
                static const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
                u32 nb[4]; int n = 0;
                bool same = false;
                for (int k = 0; k < 4; k++) {
                    const u32 o = src.get(x + DX[k], y + DY[k]);
                    if (cA(o) < 255 || o == outCol) continue;
                    if (o == c) same = true;
                    nb[n++] = o;
                }
                if (same || n < 2) continue;
                u32 best = 0; int bc = 1;
                for (int i = 0; i < n; i++) { int cnt = 0; for (int j = 0; j < n; j++) cnt += nb[j] == nb[i]; if (cnt > bc) { bc = cnt; best = nb[i]; } }
                if (bc < 2) continue;
                const int d = abs((int)cR(c) - (int)cR(best)) + abs((int)cG(c) - (int)cG(best)) + abs((int)cB(c) - (int)cB(best));
                if (d <= maxDist) im.set(x, y, best);
            }
    }
}
