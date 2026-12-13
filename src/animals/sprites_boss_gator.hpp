// sprites_boss_gator.hpp - OLD SNAPJAW's own pictures (the swamp boss). Included by sprites_crawler.hpp.
//
// Drawn from the boss's reference painting: a short, deep, heavy body; a huge head with a thick snout and ragged teeth; broad brown back plates; and moss
// that has become part of his armour (a cloak along the back and tail with strands hanging off it, twigs caught across the spine, moss on the legs and the
// head). Pale belly with a scute pattern, cream claws, an amber eye under a heavy brow, a few old scars.
// Poses come from the ordinary alligator's CPose (gatorPose); only the picture differs. QuadSpec::bossArt != 0 selects this painter (set for A_GATOR form 1 in
// fauSpec). It does its own shading (no tubeShade): the tones are painted on.
#pragma once

namespace bg {

constexpr u32 PLATE = 0xff4d4128, PLATE_HI = 0xff86743f, PLATE_DK = 0xff30281a;
constexpr u32 MOSS_LT = 0xff9a9a3e, MOSS = 0xff6d7230, MOSS_DK = 0xff444a22;
constexpr u32 TWIG = 0xff5b4530, TWIG_HI = 0xff80643c;
constexpr u32 HEAD = 0xff6a6733, HEAD_LT = 0xff8f8d45, HEAD_DK = 0xff403e22, HEAD_SH = 0xff555229;  // the head is olive against the brown body
constexpr u32 BELLY_SH = 0xff8e735a, BELLY_DK = 0xff6e5842;
constexpr u32 MOUTH_DK = 0xff3e1018, TONGUE_C = 0xffa0505a, BONE = 0xffd8c496, BONE_SH = 0xffa8946a, CLAW_C = 0xffe0c8a0;
constexpr u32 SCAR_C = 0xffcdb88c, SCAR_SH_C = 0xff5e4a34;
constexpr u32 EYE_GLOW = 0xffffe08a, EYE_RING = 0xff6a3a10, PUPIL = 0xff120c08, BROW = 0xff231c12;

inline float hash2(int a, int b) {
    unsigned h = (unsigned)a * 374761393u + (unsigned)b * 668265263u + 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 1023u) / 1023.f;
}

// a back plate: a triangle with a lit left edge, a shaded right edge, leaning towards the tail; optionally capped with moss
inline void plateTri(Cv& cv, float x, float yBase, float w, float h, float lean, bool mossCap) {
    const int hh = std::max(2, (int)lroundf(h));
    for (int dy = 0; dy < hh; dy++) {
        const float f = 1.f - (float)dy / hh;
        const float half = std::max(0.5f, w * f);
        const float xc = x + lean * (float)dy / hh;
        for (float dx = -half; dx <= half + 0.01f; dx += 0.5f) {
            u32 c = dx < -half * 0.3f ? PLATE_HI : (dx > half * 0.45f ? PLATE_DK : PLATE);
            if (mossCap && dy >= hh - 2) c = dy == hh - 1 ? MOSS_LT : MOSS;
            cv.set(xc + dx, yBase - dy, c);
        }
    }
}
// a strand of moss hanging down from (x, y), fading to a darker tip
inline void strand(Cv& cv, float x, float y, int len, float sway) {
    for (int i = 0; i < len; i++) {
        const float xx = x + sway * (float)i / len * 1.6f;
        const u32 c = i >= len - 2 ? MOSS_DK : MOSS;
        cv.set(xx, y + i, c);
        if (i < len * 0.55f) cv.set(xx + 1.f, y + i, i == 0 ? MOSS_LT : MOSS);
    }
}
// a stick: two pixels thick, lit along the top
inline void twig(Cv& cv, float x0, float y0, float x1, float y1) {
    cv.line(x0, y0 + 1.f, x1, y1 + 1.f, TWIG);
    cv.line(x0, y0, x1, y1, TWIG);
    cv.line(x0, y0 - 1.f, x1, y1 - 1.f, TWIG_HI);
}

inline void paintBossGatorSide(Cv& cv, const QuadSpec& s, const CPose& P0) {
    constexpr float TAU = 6.2831853f;
    const float K = 2.2f;  // the poses are written for the small alligator: its pixels times K
    CPose P = P0;
    P.lift *= K; P.ext *= K; P.air *= K;
    const float ground = (float)s.H - 2.f, cx = s.cx;
    const float bl = s.bw / 2.f * P.stretch;
    const float br = s.bh / 2.f + (0.25f * P.breath - P.squash * 0.7f) * K;
    const float cy = ground - br - 9.f + P.squash * 2.6f * K - P.air;
    auto topAt = [&](float x) { const float u = (x - cx) / bl; return cy - br * sqrtf(std::max(0.f, 1.f - u * u)); };

    // ---- the tail: thick at the root, curling up at the end, plates along the top, the tip torn
    struct TP { float x, y, r; };
    std::vector<TP> tail;
    const int TN = 46;
    for (int i = 0; i < TN; i++) {
        const float t = i / (float)(TN - 1);
        const float x = cx - bl + 5.f - t * 48.f;
        float y = cy + 3.5f + br * 0.22f * (1.f - t) + sinf(t * 9.f + P.ph) * 1.8f * P.amp * (0.2f + 0.8f * t) - powf(t, 3.2f) * 22.f;
        y = std::min(y, ground - 1.5f);
        const float r = std::max(0.9f, br * (0.72f * powf(1.f - t, 2.2f) + 0.14f * (1.f - t)) + 0.6f);
        if (t > 0.93f && (i % 2 == 0)) continue;
        cv.ell(x, y, r + 0.4f, r, s.body);
        if (r > 2.f) { cv.set(x, y + r * 0.78f, s.belly); cv.set(x, y + r * 0.5f, s.belly); cv.set(x, y + r * 0.95f, BELLY_SH); }
        if (r > 2.6f) { cv.set(x, y - r * 0.55f, s.light); cv.set(x, y - r * 0.25f, s.light); }
        if (r > 3.f && i % 2 == 0) cv.set(x, y + r * 0.05f, s.dark);
        tail.push_back({x, y, r});
    }
    for (size_t i = 4; i + 3 < tail.size(); i += 6) {
        const TP& q = tail[i];
        if (q.r > 1.8f) plateTri(cv, q.x, q.y - q.r + 0.8f, std::min(2.2f, q.r * 0.3f + 0.7f), 2.5f + q.r * 0.7f, -1.4f, hash2((int)i, 3) > 0.6f);
    }

    // ---- legs: thick, elbows out, big cream claws; the far pair first
    auto leg = [&](int idx, bool near) {
        const bool front = idx < 2;
        const float hx = cx + (front ? bl * 0.55f : -bl * 0.6f), hipY = cy + br * 0.45f;
        const float phi = P.ph + ((idx == 0 || idx == 3) ? 0.f : TAU / 2.f);
        const float stride = 3.2f * P.legs;
        const float footX = hx + cosf(phi) * stride + (front ? 3.f : -2.f);
        const float lift = P.legs > 0.f ? std::max(0.f, sinf(phi)) * 3.f * std::min(1.f, P.legs) : 0.f;
        const float footY = std::min(ground - 1.5f, ground - 1.5f - lift - P.air * 0.4f);
        const float kx = hx + (front ? -3.f : 3.5f) + (footX - hx) * 0.25f, ky = (hipY + footY) * 0.5f + 1.5f;
        const u32 lc = near ? s.body : s.dark;
        cvLimb(cv, hx, hipY, kx, ky, near ? 7.2f : 6.f, 5.6f, lc);
        cvLimb(cv, kx, ky, footX, footY, 5.4f, 4.2f, lc);
        if (near) { cv.ell(hx - 1.f, hipY - 1.8f, 3.6f, 2.4f, s.light); cv.ell(kx, ky + 0.5f, 2.6f, 2.f, s.light); }
        cv.ell(footX + 1.5f, footY, 6.4f, 2.6f, s.dark);
        for (int c = 0; c < 3; c++) {
            const float x = footX + 3.6f + c * 3.0f;
            cv.set(x, footY - 1.f, CLAW_C); cv.set(x + 1.f, footY - 1.f, CLAW_C); cv.set(x, footY, CLAW_C); cv.set(x + 1.f, footY, CLAW_C); cv.set(x + 1.f, footY + 1.f, BONE_SH); cv.set(x + 2.f, footY + 1.f, BONE_SH);
        }
        if (near) {  // moss on the upper leg
            cv.ell(hx - 0.5f, hipY - 0.5f, 5.f, 2.6f, MOSS);
            cv.ell(hx - 0.5f, hipY - 1.8f, 3.6f, 1.1f, MOSS_LT);
            for (int m = 0; m < 4; m++) strand(cv, hx - 4.f + m * 2.8f, hipY + 1.5f, 3 + (int)(hash2(idx * 7 + m, 3) * 5.f), (hash2(m, idx) - 0.5f) * 2.f);
        }
    };
    leg(1, false);
    leg(2, false);

    // ---- the body: deep and heavy; dark brown on the back, a pale scaled belly
    cv.ell(cx, cy, bl, br, s.body);
    cv.ell(cx + 1.f, cy - br * 0.5f, bl - 3.f, br * 0.38f, s.light);          // the lit back
    cv.ell(cx, cy + br * 0.22f, bl - 1.5f, br * 0.2f, s.dark);                // the shadow where the flank meets the belly
    cv.ell(cx, cy + br * 0.66f, bl - 3.f, br * 0.46f, s.belly);               // the belly
    cv.ell(cx, cy + br * 0.95f, bl - 5.f, br * 0.12f, BELLY_SH);
    for (float y = cy + br * 0.38f; y < cy + br * 0.92f; y += 2.6f)            // the belly scutes: a row of little chevrons
        for (float x = cx - bl + 6.f + (((int)(y * 2)) & 1) * 2.f; x < cx + bl - 5.f; x += 4.f) {
            cv.set(x, y, BELLY_SH); cv.set(x + 1.f, y + 1.f, BELLY_SH); cv.set(x - 1.f, y + 1.f, BELLY_SH);
        }
    for (float y = cy - br * 0.85f; y < cy + br * 0.12f; y += 3.2f)            // scales on the back and flank: dark crescents
        for (float x = cx - bl + 4.f + (((int)(y * 2)) & 1) * 2.f; x < cx + bl - 4.f; x += 4.4f) {
            const float u = (x - cx) / bl, e = (y - cy) / br;
            if (u * u + e * e > 0.8f) continue;
            cv.set(x, y, s.dark); cv.set(x + 1.f, y + 1.f, s.dark); cv.set(x + 2.f, y, s.dark);
        }
    // scars: pale claw-marks across the flank
    auto scar = [&](float x0, float y0, float x1, float y1) {
        cv.line(x0 + 1.f, y0, x1 + 1.f, y1, SCAR_SH_C);
        cv.line(x0, y0, x1, y1, SCAR_C);
    };
    scar(cx - bl * 0.38f, cy - br * 0.1f, cx - bl * 0.2f, cy + br * 0.45f);
    scar(cx - bl * 0.30f, cy - br * 0.2f, cx - bl * 0.12f, cy + br * 0.38f);
    scar(cx + bl * 0.4f, cy - br * 0.05f, cx + bl * 0.52f, cy + br * 0.35f);

    // twigs caught across the back (under the moss, so the moss drapes over them)
    twig(cv, cx - 9.f, topAt(cx - 9.f) + 4.f, cx + 1.f, topAt(cx + 1.f) - 11.f);
    twig(cv, cx - 4.f, topAt(cx - 4.f) - 6.f, cx - 11.f, topAt(cx - 11.f) - 13.f);
    twig(cv, cx + 9.f, topAt(cx + 9.f) + 3.f, cx + 15.f, topAt(cx + 15.f) - 8.f);
    twig(cv, cx - 20.f, topAt(cx - 20.f) + 2.f, cx - 12.f, topAt(cx - 12.f) - 5.f);

    // the plates: broad and tallest over the middle of the back; some wear a moss cap
    int pi = 0;
    for (float x = cx - bl + 2.f; x < cx + bl - 7.f; x += 5.2f, pi++) {
        const float u = (x - (cx - bl)) / (2.f * bl);
        const float h = 4.5f + 6.5f * sinf(3.14159f * u) + hash2(pi, 11) * 2.f;
        plateTri(cv, x, topAt(x) + 1.5f, 3.4f, h, -2.2f, hash2(pi, 5) > 0.55f);
    }
    // the moss cloak along the back, scalloped at its lower edge, and the strands hanging off it
    for (float x = cx - bl * 0.92f; x < cx + bl * 0.85f; x += 1.f) {
        const float yt = topAt(x);
        const float th = 3.f + 2.6f * hash2((int)x, 21) + 2.f * sinf(3.14159f * (x - (cx - bl)) / (2.f * bl));
        for (float d = 0.f; d < th; d += 1.f) cv.set(x, yt + 1.f + d, d < 1.f ? MOSS_LT : (d > th - 1.2f ? MOSS_DK : MOSS));
        if (((int)x) % 3 == 0 && hash2((int)x, 4) > 0.3f) strand(cv, x, yt + th, 3 + (int)(hash2((int)x, 8) * 9.f), (hash2((int)x, 9) - 0.5f) * 2.f);
    }
    for (size_t i = 2; i + 2 < tail.size(); i++) {  // moss along the tail, thinning to the tip
        const TP& q = tail[i];
        const float t = i / (float)tail.size();
        const int th = std::max(1, (int)lroundf((1.f - t) * 4.f + hash2((int)i, 31) * 1.5f));
        for (int d = 0; d < th; d++) cv.set(q.x, q.y - q.r + 1.f + d, d == 0 ? MOSS_LT : (d == th - 1 ? MOSS_DK : MOSS));
        if (i % 3 == 0 && t < 0.7f && hash2((int)i, 6) > 0.25f) strand(cv, q.x, q.y - q.r + 1.f + th, 2 + (int)(hash2((int)i, 7) * 6.f), -0.8f);
    }
    leg(0, true);
    leg(3, true);

    // ---- the neck and the head: olive-green against the brown body so it stands out, a crest of scale-spikes, a slanted brow over a glaring eye, a mouth full of big curved fangs
    const float shx = cx + bl - 4.f, shy = cy - 1.f;
    float hx = cx + bl + 11.f + P.ext, hy = cy - 2.5f - P.lift * 0.9f;
    hy = std::min(hy, ground - 13.f);
    for (float u = 0.f; u <= 1.001f; u += 0.08f) {
        const float nx = shx + (hx - 5.f - shx) * u, ny = shy + (hy + 1.5f - shy) * u;
        cv.ell(nx, ny, br * 0.86f - u * 2.f, br * 0.82f - u * 2.5f, s.body);
    }
    for (float u = 0.f; u <= 1.001f; u += 0.1f) cv.ell(shx + (hx - 5.f - shx) * u, shy + (hy + 1.5f - shy) * u + br * 0.55f - u * 1.5f, br * 0.6f, br * 0.28f, s.belly);  // the pale throat
    if (P.puff > 0.05f) cv.ell(hx + 1.f, hy + 8.f + P.puff * 1.6f, 6.f + P.puff * 2.5f, 3.f + P.puff * 2.6f, s.belly);
    const float Lj = s.snoutLen;
    const float angU = P.jaw * 0.80f, angL = -P.jaw * 0.2f;  // (he opens much wider than the small alligator the poses were written for)
    const float upx = hx + 2.f, upy = hy - 2.4f, lwx = hx + 1.f, lwy = hy + 6.4f;
    auto rU = [&](float d) { return 8.6f + (4.6f - 8.6f) * d / Lj; };
    auto rL = [&](float d) { return 6.2f + (3.2f - 6.2f) * d / Lj; };
    auto upYAt = [&](float d) { return upy - sinf(angU) * d; };
    auto lwYAt = [&](float d) { return lwy - sinf(angL) * d; };
    // the lower jaw: olive on top, a pale underside made of plates
    gatorJaw(cv, lwx, lwy, angL, Lj - 3.f, 6.2f, 3.2f, HEAD, 0);
    for (float d = 0.f; d < Lj - 4.f; d += 0.7f) {
        const float x = lwx + cosf(angL) * d, y = lwYAt(d), r = rL(d);
        cv.set(x, y + r * 0.32f, s.belly); cv.set(x, y + r * 0.55f, s.belly); cv.set(x, y + r * 0.78f, s.belly); cv.set(x, y + r * 0.98f, BELLY_SH);
        if (((int)d) % 4 == 0) { cv.set(x, y + r * 0.32f, BELLY_DK); cv.set(x, y + r * 0.55f, BELLY_DK); cv.set(x, y + r * 0.78f, BELLY_DK); }  // the seams between the plates
    }
    // the skull: olive, broad and angular, with a crest of scale-spikes along the top and a hinge plate at the corner of the jaw
    cv.ell(hx, hy - 1.5f, 14.f, 11.5f, HEAD);
    cv.ell(hx + 1.f, hy - 8.f, 10.f, 3.f, HEAD_LT);
    cv.ell(hx - 6.f, hy + 3.f, 5.5f, 4.5f, HEAD_SH);                              // the hinge plate
    for (float y = hy - 9.f; y < hy + 4.f; y += 3.f)                              // scales on the skull: dark crescents
        for (float x = hx - 10.f + (((int)(y * 2)) & 1) * 2.f; x < hx + 8.f; x += 4.f) {
            const float u = (x - hx) / 14.f, e = (y - (hy - 1.5f)) / 11.5f;
            if (u * u + e * e > 0.7f) continue;
            cv.set(x, y, HEAD_DK); cv.set(x + 1.f, y + 1.f, HEAD_DK); cv.set(x + 2.f, y, HEAD_DK);
        }
    for (int b = 0; b < 6; b++) {                                                 // the crest: pointed scales, lit on the left, one or two mossy
        const float x = hx - 11.f + b * 3.9f;
        const float tall = 5.f + 4.f * sinf(3.14159f * (b + 0.5f) / 6.f);
        plateTri(cv, x, hy - 8.5f + (b == 0 || b == 5 ? 2.f : 0.f), 2.2f, tall, -1.2f, b == 2 || b == 4);
    }
    const float cU = cosf(angU), cL = cosf(angL);
    const V2 nU(sinf(angU), cosf(angU)), aU(cU, -sinf(angU));      // the upper jaw: along it, and the way into the mouth (down and forward when it is tilted up)
    const V2 nL(sinf(angL), -cosf(angL)), aL(cL, -sinf(angL));     // the lower jaw: along it, and the way into the mouth (up)
    if (P.jaw > 0.08f) {  // the open mouth: a dark purple-red throat, a pale roof, a big pink tongue with a lit top (filled between the two jaws' real edges)
        const float x1 = std::max(upx + cU * Lj, lwx + cL * (Lj - 3.f));
        for (float x = std::min(upx, lwx) + 1.f; x < x1 - 2.f; x += 0.5f) {
            const float du = (x - upx) / cU, dl = (x - lwx) / cL;
            if (du < 0.f || du > Lj - 2.f || dl < 0.f || dl > Lj - 4.f) continue;
            const float yu = upYAt(du) + rU(du) * 0.62f, yl = lwYAt(dl) - rL(dl) * 0.62f;
            if (yl <= yu) continue;
            for (float y = yu; y <= yl; y += 0.5f) {  // (the roof is a thin pale-red band, the tongue a band of fixed thickness on the lower jaw, the rest is the dark throat)
                u32 c = y - yu < 2.2f ? 0xff7a3446 : (du < Lj * 0.35f ? 0xff230812 : 0xff3e1222);
                const float up = yl - y;
                if (up < 4.6f) c = up < 1.1f ? 0xffd07884 : TONGUE_C;
                cv.set(x, y, c);
            }
        }
    } else {  // closed: the line of the mouth
        for (float d = 2.f; d < Lj - 2.f; d += 0.6f) cv.set(upx + cU * d, upYAt(d) + rU(d) * 0.66f, 0xff1c1410);
    }
    // the lower teeth, standing up out of the lower jaw (along its inner normal)
    int ti = 0;
    for (float d = 8.f; d < Lj - 5.f; d += 4.8f, ti++) {
        const float bx = lwx + aL.x * d + nL.x * rL(d) * 0.8f, by = lwYAt(d) + nL.y * rL(d) * 0.8f;
        const int h = 5 + (int)(hash2(ti, 33) * 3.f) + (P.jaw > 0.3f ? 3 : 0);
        if (ti == 3) continue;
        for (int j = 0; j < h; j++) {
            const int w = std::max(1, (int)lroundf(3.f * (1.f - (float)j / h) + 0.4f));
            for (int k = 0; k < w; k++) cv.set(bx + nL.x * j + aL.x * (k - w / 2.f), by + nL.y * j + aL.y * (k - w / 2.f), k == w - 1 && w > 1 ? BONE_SH : BONE);
        }
    }
    // the upper jaw: heavy, olive, with ridges of scales along the snout and a raised, knobbed tip
    gatorJaw(cv, upx, upy, angU, Lj, 8.6f, 4.6f, HEAD, HEAD_LT);
    const float tipX = upx + cosf(angU) * Lj, tipY = upYAt(Lj);
    cv.ell(tipX, tipY - 2.8f, 4.8f, 4.2f, HEAD);
    cv.ell(tipX - 0.5f, tipY - 4.6f, 3.4f, 1.7f, HEAD_LT);
    cv.ell(tipX - 1.f, tipY - 6.2f, 2.f, 1.5f, HEAD);                           // the nostril bump
    cv.set(tipX + 0.5f, tipY - 3.4f, HEAD_DK); cv.set(tipX + 1.5f, tipY - 3.4f, HEAD_DK); cv.set(tipX + 0.5f, tipY - 2.4f, HEAD_DK);
    for (float d = 8.f; d < Lj - 5.f; d += 3.6f) {                                // scale ridges across the top of the snout
        const float x = upx + cosf(angU) * d, y = upYAt(d) - rU(d) + 1.2f;
        cv.set(x, y, HEAD_DK); cv.set(x + 1.f, y + 1.f, HEAD_DK); cv.set(x + 2.f, y, HEAD_DK); cv.set(x, y - 1.f, HEAD_LT);
    }
    // the upper teeth: big curved fangs (along the upper jaw's inner normal), the long ones every third, small teeth between them; one gap, one broken
    ti = 0;
    for (float d = 9.f; d < Lj - 2.f; d += 4.6f, ti++) {
        for (int pass = 0; pass < 2; pass++) {  // pass 1: a small tooth in the gap after the fang
            const float dd = d + pass * 1.9f;
            if (dd > Lj - 1.5f) continue;
            const float bx = upx + aU.x * dd + nU.x * rU(dd) * 0.8f, by = upYAt(dd) + nU.y * rU(dd) * 0.8f;
            float h = pass == 0 ? 6.f + hash2(ti, 21) * 2.5f + (ti % 3 == 1 ? 3.f : 0.f) + (P.jaw > 0.3f ? 3.f : 0.f) : 3.f + hash2(ti, 22) * 1.5f + (P.jaw > 0.3f ? 1.f : 0.f);
            if (pass == 0 && ti == 4) continue;
            if (pass == 0 && ti == 6) h = 2.f;
            const int hh = (int)lroundf(h);
            for (int j = 0; j < hh; j++) {
                const int w = std::max(1, (int)lroundf((pass == 0 ? 3.6f : 2.2f) * (1.f - (float)j / hh) + 0.4f));
                for (int k = 0; k < w; k++) cv.set(bx + nU.x * j + aU.x * (k - w / 2.f), by + nU.y * j + aU.y * (k - w / 2.f), (k == w - 1 && w > 1) || j == hh - 1 ? BONE_SH : BONE);
            }
        }
    }
    // the scars over the snout, and the heavy slanted brow over a glaring amber eye
    cv.line(hx + 3.f, hy - 5.f, hx + 10.f, hy + 2.f, SCAR_SH_C);
    cv.line(hx + 2.f, hy - 5.f, hx + 9.f, hy + 2.f, SCAR_C);
    cv.line(hx + 13.f, hy - 3.f, hx + 17.f, hy + 0.f, SCAR_C);
    const float ex = hx + 5.4f, ey = hy - 5.4f;
    for (int t = 0; t < 3; t++) cv.line(ex - 6.5f, ey - 4.5f + t, ex + 7.5f, ey - 0.6f + t, BROW);  // the brow: a thick bar sloping down towards the snout
    cv.line(ex - 6.5f, ey - 5.6f, ex + 7.5f, ey - 1.7f, HEAD_LT);
    cv.ell(ex + 1.f, ey + 0.6f, 4.f, 2.7f, HEAD_DK);                              // the shadowed socket under it
    if (P.dead) {
        const u32 x = 0xff1c120c;
        for (int d = -2; d <= 2; d++) { cv.set(ex + d, ey + d, x); cv.set(ex + d, ey - d, x); }
    } else if (P.blink > 0.5f) {
        cv.line(ex - 2.5f, ey + 0.5f, ex + 2.5f, ey + 0.5f, s.dark);
    } else {
        cv.ell(ex, ey + 0.6f, 3.5f, 2.3f, EYE_RING);
        cv.ell(ex, ey + 0.6f, 2.8f, 1.8f, EYE_GLOW);
        cv.ell(ex + 0.2f, ey + 0.6f, 2.1f, 1.45f, s.eye);
        cv.rect(ex - 0.3f, ey - 0.8f, 1, 3, PUPIL);
        cv.set(ex - 1.5f, ey - 0.2f, 0xfffff4d0); cv.set(ex - 1.5f, ey + 0.8f, 0xfffff4d0);
    }
    // moss on the back of the skull and strands hanging down over the neck (kept clear of the eye)
    cv.ell(hx - 7.f, hy - 7.6f, 6.5f, 2.6f, MOSS);
    cv.ell(hx - 7.f, hy - 9.f, 4.6f, 1.2f, MOSS_LT);
    for (int m = 0; m < 5; m++) strand(cv, hx - 13.f + m * 2.8f, hy - 5.f, 3 + (int)(hash2(m, 41) * 7.f), -0.8f);
}

// ---------------------------------------------------------------- seen from the front and the back (the body a column, tail at the top for the front view)
inline Img paintBossGatorNS(const QuadSpec& s, const CPose& P0, bool back) {
    constexpr float TAU = 6.2831853f;
    const float K = 2.2f;
    CPose P = P0;
    P.lift *= K; P.ext *= K; P.air *= K;
    const int len = (int)(s.W * 0.56f);
    const int bwid = (int)(s.bh * 1.3f);
    const int padT = 18, padB = CV_NS_PADB;
    const int room = 22;  // the head is huge: room for the snout beyond the end of the body (below it in the front view, above it in the back view)
    Img im(std::max(bwid + 36, 52), len + 8 + padT + padB + room);
    const float cx = im.w / 2.f, top = 3.f + padT + (back ? room : 0), bot = (float)(im.h - 3 - padB - (back ? 0 : room));
    const float rk = (1.f - 0.22f * P.squash) * (1.f + 0.07f * P.breath);
    auto yAt = [&](float t) { return (back ? bot - t * (bot - top) : top + t * (bot - top)) - P.air; };  // t 1 = the head end
    auto sx = [&](float t) { return cx + sinf(t * 7.f + P.ph) * 1.2f * P.amp; };

    // legs first (behind the body): thick, splayed, three cream claws
    for (int pr = 0; pr < 2; pr++)
        for (int sd = -1; sd <= 1; sd += 2) {
            const float t = pr == 0 ? 0.80f : 0.40f, phi = P.ph + pr * TAU / 2.f + (sd > 0 ? TAU / 2.f : 0.f);
            const float y = yAt(t) + (P.legs > 0.f ? sinf(phi) * 2.f * std::min(1.5f, P.legs) : 0.f);
            const float x0 = sx(t) + sd * bwid * 0.3f, x1 = sx(t) + sd * (bwid * 0.5f + 5.f);
            for (float u = 0.f; u <= 1.001f; u += 0.08f) im.ellipse(x0 + (x1 - x0) * u, yAt(t) + (y - yAt(t)) * u, 4.8f - 1.2f * u, 3.6f - 0.8f * u, s.dark);
            for (int c = -1; c <= 1; c++) { im.set((int)(x1 + sd * 3.f), (int)(y + c * 2.2f), CLAW_C); im.set((int)(x1 + sd * 4.f), (int)(y + c * 2.2f), BONE_SH); }
            im.ellipse(x0, yAt(t), 3.f, 2.4f, MOSS);  // moss on the shoulder
        }
    // tail and body: a tapering chain of discs, dark on the back with a lit stripe, the flanks falling into shadow
    const int segs = std::max(14, len);
    for (int i = 0; i < segs; i++) {
        const float t = i / (float)(segs - 1);
        const float w = (t < 0.4f ? 0.2f + t * 1.5f : 1.f) * bwid * 0.5f * rk;
        const float x = sx(t), y = yAt(t);
        if (t < 0.1f && (i % 2 == 0)) continue;  // the torn tail tip
        im.ellipse(x, y, std::max(1.6f, w), 2.4f, s.body);
        if (w > 2.4f) im.ellipse(x, y, std::max(1.f, w * 0.5f), 1.7f, s.light);
        if (w > 3.5f) { im.ellipse(x - w * 0.7f, y, 1.3f, 2.2f, s.dark); im.ellipse(x + w * 0.7f, y, 1.3f, 2.2f, s.dark); }
        if (t > 0.12f && (i % 4 == 0)) {  // two rows of plates and a taller one down the spine
            const float o = w * 0.45f;
            for (int sd = -1; sd <= 1; sd += 2) { im.rect((int)(x + sd * o) - 1, (int)y - 1, 3, 3, PLATE); im.set((int)(x + sd * o) - 1, (int)y - 1, PLATE_HI); }
            im.rect((int)x - 1, (int)y - 2, 3, 3, PLATE_HI);
        }
        if (t > 0.1f && (i % 3 == 0)) {  // moss: a patch on the back and strands over the flanks
            im.ellipse(x + (hash2(i, 51) - 0.5f) * w, y, std::max(1.8f, w * 0.45f), 1.6f, MOSS);
            im.set((int)x, (int)y - 1, MOSS_LT);
            const int sd = (i % 2) ? 1 : -1;
            for (int d = 0; d < 3 + (int)(hash2(i, 52) * 3.f); d++) im.set((int)(x + sd * (w * 0.8f)), (int)y + d, d > 2 ? MOSS_DK : MOSS);
        }
    }
    // twigs across the back
    im.line((int)(sx(0.55f) - bwid * 0.3f), (int)yAt(0.52f), (int)(sx(0.55f) + bwid * 0.3f), (int)yAt(0.6f), TWIG);
    im.line((int)(sx(0.5f) - bwid * 0.3f), (int)yAt(0.5f) - 1, (int)(sx(0.5f) + bwid * 0.3f), (int)yAt(0.58f) - 1, TWIG_HI);
    // a pale scar across the flank
    im.line((int)(sx(0.62f) - bwid * 0.32f), (int)yAt(0.56f), (int)(sx(0.62f) - bwid * 0.12f), (int)yAt(0.7f), SCAR_C);

    // the head: huge, nearer when it is raised or lunging
    const float near = P.lift * 0.14f + std::max(0.f, P.ext) * 0.13f;
    const float lean = back ? -1.f : 1.f;
    const float hy = yAt(1.f) + lean * (std::max(0.f, P.ext) * 0.5f) - (back ? P.lift * 0.2f : -P.lift * 0.1f);
    const float hr = s.hr * 1.5f + near;
    const float hdir = back ? -1.f : 1.f;
    const float hxx = sx(1.f);
    im.ellipse(hxx, hy + hdir * 1.4f, hr, hr * 1.35f, HEAD);
    im.ellipse(hxx, hy + hdir * 0.4f, hr * 0.64f, hr * 0.5f, HEAD_LT);
    for (int sd = -1; sd <= 1; sd += 2) im.ellipse(hxx + sd * hr * 0.6f, hy - 0.6f * (back ? -1.f : 1.f), 3.4f, 2.6f, HEAD);  // the eye bumps
    for (int i = -2; i <= 2; i++) { const int cxs = (int)(hxx + i * hr * 0.32f); im.rect(cxs - 1, (int)(hy - hdir * hr * 1.2f) - (back ? 0 : 3), 3, 4, HEAD_DK); im.set(cxs, (int)(hy - hdir * hr * 1.2f) - (back ? 0 : 3), HEAD_LT); }  // the crest of scale-spikes across the skull
    if (!back) {
        const float ex = hr * 0.6f, ey = hy - 0.8f;
        for (int sd = -1; sd <= 1; sd += 2) {  // brow ridges and the amber eyes
            for (int t = 0; t < 3; t++) im.line((int)(hxx + sd * (ex + 5.f)), (int)(ey - 5.8f + t), (int)(hxx + sd * (ex - 3.5f)), (int)(ey - 1.6f + t), BROW);  // the brow slants down to the snout: a glare
            if (P.dead) {
                const int exx = (int)(hxx + sd * ex);
                for (int d = -1; d <= 1; d++) { im.set(exx + d, (int)ey + d, 0xff1c120c); im.set(exx + d, (int)ey - d, 0xff1c120c); }
            } else if (P.blink > 0.5f) {
                im.rect((int)(hxx + sd * ex) - 2, (int)ey, 5, 1, s.dark);
            } else {
                im.ellipse(hxx + sd * ex, ey, 2.7f, 1.9f, EYE_RING);
                im.ellipse(hxx + sd * ex, ey, 2.f, 1.4f, EYE_GLOW);
                im.ellipse(hxx + sd * ex, ey, 1.3f, 1.1f, s.eye);
                im.set((int)(hxx + sd * ex), (int)ey - 1, PUPIL); im.set((int)(hxx + sd * ex), (int)ey, PUPIL); im.set((int)(hxx + sd * ex), (int)ey + 1, PUPIL);
            }
        }
        // the snout comes towards the viewer: broad, a knob at its end with the nostrils, a scar down one side
        im.ellipse(hxx, hy + hr * 1.1f, hr * 0.7f, hr * 0.85f, HEAD);
        im.ellipse(hxx, hy + hr * 0.9f, hr * 0.4f, hr * 0.5f, HEAD_LT);
        im.ellipse(hxx, hy + hr * 1.8f, hr * 0.46f, hr * 0.34f, HEAD_LT);
        im.set((int)(hxx - hr * 0.2f), (int)(hy + hr * 1.8f), s.dark); im.set((int)(hxx + hr * 0.2f), (int)(hy + hr * 1.8f), s.dark);
        im.line((int)(hxx - ex), (int)(ey - 2.f), (int)(hxx - ex * 0.45f), (int)(hy + hr * 1.5f), SCAR_C);
        if (P.jaw > 0.1f) {  // the open mouth, head on: a dark gape with a tongue and teeth
            im.ellipse(hxx, hy + hr * 1.4f, hr * 0.74f, 1.5f + P.jaw * 6.f, MOUTH_DK);
            im.ellipse(hxx, hy + hr * 1.6f + P.jaw * 2.f, hr * 0.38f, 1.f + P.jaw * 2.5f, TONGUE_C);
        }
        for (int i = -4; i <= 4; i++) {
            if (i == 2) continue;  // the missing tooth
            const float tx = hxx + i * hr * 0.15f, ty = hy + hr * 1.45f + std::abs(i) * 0.4f - (P.jaw > 0.1f ? 1.f + P.jaw * 3.f : 0.f);
            for (int j = 0; j < 4; j++) { im.set((int)tx, (int)ty + j, j == 3 ? BONE_SH : BONE); if (j < 2) im.set((int)tx + 1, (int)ty + j, BONE_SH); }
            if (P.jaw > 0.1f) { im.set((int)tx, (int)(hy + hr * 1.45f + P.jaw * 6.f), BONE); im.set((int)tx, (int)(hy + hr * 1.45f + P.jaw * 6.f) - 1, BONE_SH); }
        }
        im.ellipse(hxx - 1.f, hy - hr * 0.95f, hr * 0.7f, 2.2f, MOSS);  // a moss cap on the skull
        for (int m = -2; m <= 2; m++) for (int d = 0; d < 3 + (m & 1) * 2; d++) im.set((int)(hxx + m * 2.6f), (int)(hy - hr * 0.7f) + d, d > 2 ? MOSS_DK : MOSS);
    } else {  // from behind: the back of the skull, plates on the neck, moss, and the eye bumps with an amber glint
        for (int sd = -1; sd <= 1; sd += 2) { im.rect((int)(hxx + sd * hr * 0.4f) - 1, (int)(hy + 2.f), 4, 3, PLATE); im.set((int)(hxx + sd * hr * 0.4f) - 1, (int)(hy + 2.f), PLATE_HI); }
        im.ellipse(hxx, hy + 1.f, hr * 0.7f, 2.4f, MOSS);
        for (int sd = -1; sd <= 1; sd += 2) im.set((int)(hxx + sd * hr * 0.6f), (int)(hy + 0.6f), P.dead ? s.dark : s.eye);
    }
    return im;
}

}  // namespace bg
