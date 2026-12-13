// sprites_swamp_crawl.hpp - the swamp's two small crawlers drawn in the cell-shaded style of the swamp landmarks: the marsh frog and the water moccasin.
//
// The older painters (sprites_crawler.hpp) lay a few flat ellipses on top of each other; these keep the same poses (CPose) but paint more of the animal
// (a frog's eye bumps, throat sac, ridges, webbed toes; a moccasin's crossbands, pale lip, brow, heat pit and belly scutes) and then run one finishing
// pass, tubeShade(): every pixel of the body colour is re-coloured by where it sits between the top and the bottom of its column, in hard bands
// (rim light, light, base, shadow, core shadow), so each body reads as a round, lit form instead of a flat shape. Lone pixels left by the band edges are
// folded into their neighbours (only the shaded tones: eyes and spots stay). Define WW_CLASSIC_ANIMALS to get the old pictures back.
#pragma once

namespace swc {

// ---------------------------------------------------------------- the finishing pass
struct Ramp {
    u32 hi, lt, bs, sh, dp;  // rim light, light, base, shadow, core shadow
};

inline Ramp rampOf(u32 body, u32 light, u32 dark) {
    Ramp r;
    r.lt = light;
    r.hi = mixc(light, HEX(0xfff6d8), 0.38f);
    r.bs = body;
    r.sh = mixc(body, dark, 0.42f);
    r.dp = mixc(mixc(body, dark, 0.8f), HEX(0x14202a), 0.22f);  // the core shadow leans cool
    return r;
}

inline u32 bandCol(const Ramp& r, int b) {
    b = std::max(0, std::min(4, b));
    switch (b) { case 0: return r.hi; case 1: return r.lt; case 2: return r.bs; case 3: return r.sh; default: return r.dp; }
}

// Re-colour the pixels of `body` and `light` by their place in their column's run of drawn pixels. `belly` pixels on the lowest row of a run are darkened one step
// so the underside turns away from the light too.
inline void tubeShade(Img& im, u32 body, u32 light, u32 belly, u32 dark) {
    const Ramp R = rampOf(body, light, dark);
    const u32 bellyD = mixc(belly, dark, 0.35f);
    const Img src = im;
    for (int x = 0; x < im.w; x++) {
        int y = 0;
        while (y < im.h) {
            if (!cA(src.get(x, y))) { y++; continue; }
            int y1 = y;
            while (y1 + 1 < im.h && cA(src.get(x, y1 + 1))) y1++;
            const int h = y1 - y + 1;
            if (h >= 3)
                for (int yy = y; yy <= y1; yy++) {
                    const u32 c = src.get(x, yy);
                    const float u = (yy - y + 0.5f) / (float)h;
                    int band = u < 0.17f ? 0 : u < 0.40f ? 1 : u < 0.66f ? 2 : u < 0.86f ? 3 : 4;
                    if (h < 5) band = u < 0.34f ? 1 : u < 0.67f ? 2 : 3;
                    if (c == body) im.set(x, yy, bandCol(R, band));
                    else if (c == light) im.set(x, yy, bandCol(R, band - 1));
                    else if (c == belly && yy == y1) im.set(x, yy, bellyD);
                }
            y = y1 + 1;
        }
    }
    // fold the lone shaded pixels (a band edge that crossed a one-pixel notch) into the neighbours; details of other colours are never touched
    const u32 tones[5] = {R.hi, R.lt, R.bs, R.sh, R.dp};
    auto isTone = [&](u32 c) { for (u32 t : tones) if (c == t) return true; return false; };
    for (int pass = 0; pass < 2; pass++) {
        const Img s2 = im;
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++) {
                const u32 c = s2.get(x, y);
                if (!isTone(c)) continue;
                static const int DX[4] = {1, -1, 0, 0}, DY[4] = {0, 0, 1, -1};
                u32 nb[4]; int n = 0, same = 0;
                for (int k = 0; k < 4; k++) {
                    const u32 o = s2.get(x + DX[k], y + DY[k]);
                    if (!cA(o)) continue;
                    if (o == c) same++;
                    if (isTone(o)) nb[n++] = o;
                }
                if (same || n < 2) continue;
                u32 best = 0; int bc = 1;
                for (int i = 0; i < n; i++) { int cnt = 0; for (int j = 0; j < n; j++) cnt += nb[j] == nb[i]; if (cnt > bc) { bc = cnt; best = nb[i]; } }
                if (bc >= 2) im.set(x, y, best);
            }
    }
}

// ---------------------------------------------------------------- the marsh frog, from the side (facing east)
// The canvas is the species' own (QuadSpec W x H, ground at H - 2). Shapes use the body colour so that tubeShade() can model them; the pale dorsolateral ridge,
// the spots, the eye and the toes are separate colours and stay as drawn.
inline void paintFrogSide2(Cv& cv, const QuadSpec& s, const CPose& P) {
    const float ground = (float)s.H - 2.f, cx = s.cx;
    const float cy = ground - 4.5f + P.squash * 2.2f - P.air;
    const float rx = 5.9f, ry = 4.0f - P.squash * 1.1f + 0.25f * P.breath;
    const float headUp = P.lift * 0.5f;
    const u32 ridge = HEX(0xd2e48c), spot = mixc(s.dark, HEX(0x16241a), 0.35f), toe = mixc(s.dark, s.light, 0.18f), web = mixc(s.body, s.dark, 0.2f);
    auto hind = [&](bool near) {
        const float hx = cx - 2.6f, hy = cy + 1.3f;
        const float fk[2] = {hx - 3.4f, hy - 1.1f}, ff[2] = {hx + 1.3f, ground - 0.5f};     // folded: the knee up and back, the shin lying forward on the ground
        const float ek[2] = {hx - 4.4f, hy + 1.4f}, ef[2] = {hx - 8.6f, std::min(ground - 0.3f, hy + 4.6f)};  // extended: straight back and down
        const float rk[2] = {hx + 1.0f, hy + 0.5f}, rf[2] = {hx + 4.4f, ground - 0.5f};     // reaching: forward under the body
        const float e = fabsf(P.legs);
        const float* tk = P.legs >= 0 ? ek : rk;
        const float* tf = P.legs >= 0 ? ef : rf;
        const float kx = fk[0] + (tk[0] - fk[0]) * e, ky = fk[1] + (tk[1] - fk[1]) * e;
        float fx = ff[0] + (tf[0] - ff[0]) * e, fy = ff[1] + (tf[1] - ff[1]) * e;
        if (P.air < 0.3f && P.squash > 0.2f) fy = ground - 0.5f;
        const u32 th = near ? s.body : s.dark;
        cvLimb(cv, hx, hy, kx, ky, 2.5f, 1.7f, th);                              // the thigh: a big muscle
        cvLimb(cv, kx, ky, fx, fy, 1.4f, 1.0f, near ? s.body : s.dark);          // the shin
        if (near) {                                                              // the long toes, webbed
            for (int t = 0; t < 3; t++) cv.line(fx, fy - 0.2f + t * 0.1f, fx + 3.4f - t * 0.5f, fy + (t - 1) * 0.55f, toe);
            cv.set(fx + 1.f, fy - 0.9f, web); cv.set(fx + 2.f, fy - 0.7f, web);
            cv.set(hx - 0.5f, hy - 1.6f, ridge);                                 // a lit edge on the thigh
        } else {
            cv.line(fx, fy, fx + 3.f, fy, toe);
        }
    };
    auto fore = [&](bool near) {
        const float hx = cx + 3.6f, hy = cy + 1.8f;
        const float tuck = P.air > 0.6f ? 1.f : 0.f;
        const float fx = hx + 0.8f + tuck * 1.5f, fy = tuck ? hy + 2.f : ground - 0.4f;
        cvLimb(cv, hx, hy, fx, fy, 1.2f, 0.9f, near ? s.body : s.dark);
        if (near) { cv.set(fx + 1.f, fy, toe); cv.set(fx + 2.f, fy, toe); cv.set(fx + 1.f, fy - 1.f, toe); }
        else cv.set(fx + 1.f, fy, toe);
    };
    hind(false);
    fore(false);
    cv.ell(cx, cy, rx, ry, s.body);                                              // the body
    cv.ell(cx - 0.3f, cy + ry * 0.5f, rx * 0.72f, ry * 0.45f, s.belly);          // the pale belly
    cv.ell(cx - 0.8f, cy - ry * 0.52f, rx * 0.74f, ry * 0.34f, s.light);         // the lit back
    // the pale dorsolateral ridge from the eye to the rump, and the dark blotches between it and the flank
    for (int i = 0; i < 11; i++) cv.set(cx - 5.2f + i * 1.0f, cy - ry * 0.62f + 0.9f * (1.f - i / 10.f) * 0.5f + (i > 8 ? 0.6f : 0.f), ridge);
    const float spots[5][2] = {{-4.0f, -0.4f}, {-1.8f, -1.2f}, {0.3f, -0.6f}, {-3.0f, 1.0f}, {-0.2f, 0.9f}};
    for (int i = 0; i < 5; i++) { cv.set(cx + spots[i][0], cy + spots[i][1], spot); cv.set(cx + spots[i][0] + 1.f, cy + spots[i][1], spot); }
    const float hx = cx + 4.5f, hy = cy - 0.9f - headUp;
    cv.ell(hx, hy, 3.5f, 2.6f, s.body);                                          // the head
    cv.ell(hx + 1.6f, hy + 0.3f, 2.6f, 1.7f, s.body);                            // the blunt snout
    cv.ell(hx + 0.4f, hy - 1.1f, 2.3f, 0.9f, s.light);
    if (P.puff > 0.05f) {                                                        // the vocal sac swells under the chin
        const float sy = hy + 2.1f + P.puff * 0.7f, sr = 1.6f + P.puff * 2.1f;
        cv.ell(hx + 0.9f, sy, sr, 1.1f + P.puff * 1.7f, mixc(s.belly, HEX(0xe9b4a0), 0.4f));
        cv.ell(hx + 0.9f, sy - 0.3f, sr * 0.6f, (1.1f + P.puff * 1.7f) * 0.5f, s.belly);
    }
    if (P.tongue > 0.05f) {                                                      // the tongue lashes out of the mouth
        const float tl = 1.8f + P.tongue * 7.5f;
        cv.line(hx + 3.6f, hy + 1.0f, hx + 3.6f + tl, hy + 0.3f - P.tongue * 0.7f, LIZARD_PINK);
        cv.ell(hx + 4.1f + tl, hy + 0.2f - P.tongue * 0.7f, 1.0f, 1.0f, LIZARD_PINK);
    }
    cv.line(hx + 4.0f, hy + 1.3f + P.jaw, hx - 1.2f, hy + 1.8f, s.dark);        // the mouth line
    cv.set(hx + 3.9f, hy - 0.4f, s.dark);                                        // the nostril
    cv.ell(hx - 1.6f, hy + 0.5f, 1.15f, 1.15f, mixc(s.body, s.dark, 0.35f));    // the eardrum
    cv.set(hx - 1.6f, hy + 0.2f, mixc(s.light, s.body, 0.5f));
    // the eye, standing up on the head: a bump with a gold iris and a horizontal pupil
    const float ex = hx - 0.1f, ey = hy - 2.5f;
    cv.ell(ex, ey, 1.9f, 1.8f, s.body);
    if (P.dead) {
        const u32 x = HEX(0x2a1a14);
        cv.set(ex - 1, ey - 1, x); cv.set(ex + 1, ey - 1, x); cv.set(ex, ey, x); cv.set(ex - 1, ey + 1, x); cv.set(ex + 1, ey + 1, x);
    } else if (P.blink > 0.5f) {
        cv.set(ex - 1, ey, s.dark); cv.set(ex, ey, s.dark); cv.set(ex + 1, ey, s.dark);
    } else {
        cv.set(ex - 1, ey - 0.4f, s.eye); cv.set(ex, ey - 0.4f, s.eye); cv.set(ex + 1, ey - 0.4f, s.eye);
        cv.set(ex - 1, ey + 0.6f, mixc(s.eye, s.dark, 0.45f)); cv.set(ex + 1, ey + 0.6f, mixc(s.eye, s.dark, 0.45f));
        cv.set(ex, ey + 0.6f, HEX(0x161a14));                                    // the pupil
        cv.set(ex - 1.f, ey - 1.4f, HEX(0xfff6d8));                              // the glint
    }
    hind(true);
    fore(true);
}

// ---------------------------------------------------------------- the water moccasin
// Drawn over the older snake painter's body (a chain of discs along its spine): the crossbands, the pale belly with its scutes, the heavy head.
inline void moccasinMarks(Cv& cv, const QuadSpec& s, const std::vector<float>& X, const std::vector<float>& Y, const std::vector<float>& TH, float x0) {
    const int n = (int)X.size();
    const u32 bandD = mixc(s.dark, s.body, 0.42f), bandM = mixc(s.dark, s.body, 0.68f);
    for (int i = 3; i < n - 5; i++) {
        const float ph = (X[i] - x0) / 6.2f;                                       // a band every 6 px along the spine: the pattern slides with the slither
        const float w = ph - floorf(ph);
        if (w > 0.34f) continue;
        const float t = TH[i];
        if (t < 1.5f) continue;
        cv.set(X[i], Y[i] - t * 0.8f, bandD);                                       // the band wraps over the back...
        cv.set(X[i], Y[i] - t * 0.35f, bandD);
        cv.set(X[i], Y[i] + t * 0.15f, bandM);                                      // ...and fades down the flank
    }
    for (int i = 2; i < n - 3; i++) cv.set(X[i], Y[i] + TH[i] * 0.78f, s.belly);   // the pale belly edge
}

inline void moccasinHeadMarks(Cv& cv, const QuadSpec& s, float hx, float hy, const CPose& P) {
    const float up = P.jaw * 1.5f;
    const u32 lip = HEX(0xece4cc), stripe = mixc(s.dark, s.body, 0.3f);
    if (P.jaw <= 0.12f) for (int i = 0; i < 5; i++) cv.set(hx - 1.6f + i * 1.1f, hy - up + s.hr * 0.55f + 0.5f, lip);  // the pale lip
    cv.line(hx + 0.6f, hy - up + 0.2f, hx - 2.4f, hy - up + 1.6f, stripe);                                           // the dark stripe back from the eye
    cv.set(hx + 2.1f, hy - up + 0.7f, mixc(s.dark, HEX(0x1a160c), 0.5f));                                          // the heat pit
}

}  // namespace swc
