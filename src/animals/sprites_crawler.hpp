// sprites_crawler.hpp - the full animation sets of the crawlers (rattlesnake, water moccasin, alligator, lizard, frog, seal), drawn in code.
//
// Each crawler has what the four-legged species have (animal_anim.hpp): idle, walk, run, attack, hurt, death, eat, rest and alert, in four
// views (S E N W, nothing mirrored). Every picture is made from one description of the pose (CPose: how far the head is raised, how wide
// the jaws are, how coiled the body is, how far it has tumbled ...) which the painter of the species turns into pixels, so the poses of a
// state are one body moving, not separate drawings. The species' look (colours, size, rarity tiers) comes from fauSpec() as before.
#pragma once
#include <memory>
#include "animals/sprites_fauna.hpp"

constexpr int CV_VIEWS = 4;  // S, E, N, W (the Facing order)

struct CrawlerBank {
    Spr s[8][CV_VIEWS][AN_COUNT][AN_MAXF];  // [form + 2*tier][view][state][pose]
    bool built[8] = {false};
};

// ---------------------------------------------------------------- the description of one pose
struct CPose {
    float ph = 0;         // travel phase (radians): the slither wave, the leg cycle, the tail sway
    float amp = 1.f;      // how big the body's S-curve is (slither amplitude)
    float lift = 0;       // the head (the front of the body) raised, in pixels (negative: lowered)
    float ext = 0;        // a lunge: how far the head and neck are thrown forward
    float pull = 0;       // the head drawn back (the wind-up of a strike)
    float stretch = 1.f;  // the body's length
    float jaw = 0;        // mouth open, 0..1
    float tongue = 0;     // tongue out, 0..1
    float coil = 0;       // 0 stretched out, 1 piled up in a coil
    float shake = -1.f;   // the rattle: its shake phase (negative: not shaking)
    float rattleUp = 0;   // the rattle raised, 0..1
    float blink = 0;      // eyes shut, 0..1
    float breath = 0;     // the body swelling with a breath, 0..1
    float squash = 0;     // the body flattened, 0..1
    float air = 0;        // the body lifted off the ground (a leap, a run's flight), in pixels
    float puff = 0;       // the throat or cheeks swelled: a lizard's dewlap, a frog's vocal sac
    float legs = 1.f;     // how far the legs swing (0 standing still; a run swings them further)
    float tilt = 0;       // death: how far it has tumbled over, in degrees (180 = belly up)
    float drop = 0;       // death: a bounce, in pixels up
    bool dead = false;    // eyes crossed, tongue lolling
};

// A drawing surface with an origin: the painters draw in the species' own pixel units (the ground line is y = H - 2, the body is centred on cx)
// and the canvas has room round it for a raised head, a lunge or a tumble.
struct Cv {
    Img im;
    float ox, oy;
    Cv(int w, int h, float ox_, float oy_) : im(w, h), ox(ox_), oy(oy_) {}
    void ell(float x, float y, float rx, float ry, u32 c) { im.ellipse(x + ox, y + oy, rx, ry, c); }
    void set(float x, float y, u32 c) { im.set((int)floorf(x + ox), (int)floorf(y + oy), c); }
    void line(float x0, float y0, float x1, float y1, u32 c) { im.line((int)floorf(x0 + ox), (int)floorf(y0 + oy), (int)floorf(x1 + ox), (int)floorf(y1 + oy), c); }
    void rect(float x, float y, int w, int h, u32 c) { im.rect((int)floorf(x + ox), (int)floorf(y + oy), w, h, c); }
    u32 get(float x, float y) const { return im.get((int)floorf(x + ox), (int)floorf(y + oy)); }
};

constexpr int CV_PADX = 18, CV_PADT = 14, CV_PADB = 3;  // the room round the species' own canvas (a lunge needs the width; the contour needs a row below the ground line)
constexpr int CV_NS_PADB = 15;              // the room below the feet in the front and back views (a lunging head comes down past them)

inline Cv newCanvas(const QuadSpec& s) { return Cv(s.W + 2 * CV_PADX, s.H + CV_PADT + CV_PADB, (float)CV_PADX, (float)CV_PADT); }

// Turn a drawn picture about a pivot (nearest pixel): the tumble of a death. Done before the contour is added, so the contour is clean.
inline Img rotateImg(const Img& src, float deg, float px, float py) {
    Img o(src.w, src.h);
    const float a = deg * 3.14159265f / 180.f, c = cosf(a), sn = sinf(a);
    for (int y = 0; y < o.h; y++)
        for (int x = 0; x < o.w; x++) {
            const float dx = x + 0.5f - px, dy = y + 0.5f - py;
            const int sx = (int)floorf(px + dx * c + dy * sn), sy = (int)floorf(py - dx * sn + dy * c);
            const u32 col = src.get(sx, sy);
            if (cA(col)) o.set(x, y, col);
        }
    return o;
}

// Move a picture so that its lowest drawn pixel rests on the row `ground`.
inline Img restOnGround(const Img& src, int ground) {
    int low = -1;
    for (int y = 0; y < src.h; y++)
        for (int x = 0; x < src.w; x++)
            if (cA(src.get(x, y))) low = std::max(low, y);
    if (low < 0) return src;
    Img o(src.w, src.h);
    const int dy = ground - low;
    for (int y = 0; y < src.h; y++)
        for (int x = 0; x < src.w; x++) {
            const u32 col = src.get(x, y);
            if (cA(col)) o.set(x, y + dy, col);
        }
    return o;
}

// How much smaller than first drawn a crawler is shown (applied to the finished picture, before its contour): the marsh frog was as big as a rabbit and
// the alligator 1.6 moose lengths long. -DWW_CLASSIC_ANIMALS restores the old sizes.
constexpr float SWAMP_FROG_K = 0.63f, SWAMP_GATOR_K = 0.83f;
inline float crawlerShrink(int kind) {
#ifdef WW_CLASSIC_ANIMALS
    (void)kind;
    return 1.f;
#else
    return kind == A_FROG ? SWAMP_FROG_K : kind == A_GATOR ? SWAMP_GATOR_K : 1.f;
#endif
}

// One finished picture and where the animal's feet are in it.
struct CArt {
    Img im;
    int ax = 0, ay = 0;
};

// Turn a picture over along its length (a roll onto the back, seen from the side): the height shrinks to a thin edge and comes back upside
// down. `roll` 0 = upright, 90 = edge-on, 180 = belly up. Done before the contour, like rotateImg.
inline Img rollImg(const Img& src, float roll, int ground) {
    if (roll <= 0.f) return src;
    const float f = cosf(roll * 3.14159265f / 180.f);
    Img big(src.w, src.h * 2);  // (room below the ground line for the picture once it is upside down)
    const float k = fabsf(f) < 0.12f ? (f < 0 ? -0.12f : 0.12f) : f;
    for (int y = 0; y < big.h; y++)
        for (int x = 0; x < big.w; x++) {
            const float sy = ground + (y + 0.5f - ground) / k;
            const u32 col = src.get(x, (int)floorf(sy));
            if (cA(col)) big.set(x, y, col);
        }
    big = restOnGround(big, ground);
    Img o(src.w, src.h);
    for (int y = 0; y < o.h; y++)
        for (int x = 0; x < o.w; x++) o.set(x, y, big.get(x, y));
    return o;
}

// ================================================================= snakes (rattlesnake, water moccasin)
constexpr u32 SNAKE_PINK = 0xffe56b7a;
#ifndef WW_CLASSIC_ANIMALS
namespace swc {  // (the cell-shaded swamp crawlers: sprites_swamp_crawl.hpp)
inline void moccasinMarks(Cv& cv, const QuadSpec& s, const std::vector<float>& X, const std::vector<float>& Y, const std::vector<float>& TH, float x0);
inline void moccasinHeadMarks(Cv& cv, const QuadSpec& s, float hx, float hy, const CPose& P);
}
#endif

// The head, facing east, its centre at (hx, hy): closed, or with the jaws apart (the mouth showing, fangs hanging from the upper jaw).
inline void paintSnakeHead(Cv& cv, const QuadSpec& s, float hx, float hy, const CPose& P, bool rattler) {
    const u32 mouthIn = rattler ? HEX(0xd95a6c) : HEX(0xf4efe4);  // (the cottonmouth shows white)
    const float up = P.jaw * 1.5f, dn = P.jaw * 1.7f;
    if (P.jaw > 0.12f) {
        cv.ell(hx + 0.6f, hy + 0.5f + dn, s.hr * 0.92f, s.hr * 0.42f, s.dark);           // the lower jaw (its far edge darker)
        cv.ell(hx + 0.4f, hy + 0.2f + dn, s.hr * 0.9f, s.hr * 0.38f, s.body);
        cv.ell(hx + 0.8f, hy - up + 0.9f, s.hr * 0.78f, s.hr * 0.5f + P.jaw * 0.9f, mouthIn);  // the open mouth
    }
    cv.ell(hx, hy - up, s.hr + 1.1f, s.hr * (P.jaw > 0.12f ? 0.62f : 0.9f), s.body);   // the head (the upper jaw when open): wide behind the eye, tapering to the snout
    cv.ell(hx - 0.7f, hy - up + 0.6f, s.hr * 0.75f, s.hr * 0.55f, s.body);              // the cheek
    cv.ell(hx - 0.5f, hy - up - 1.f, s.hr * 0.62f, s.hr * 0.3f, s.light);
    cv.set(hx + s.hr + 0.4f, hy - up - 0.2f, s.dark);                                    // the nostril
    if (P.jaw > 0.12f) {  // the fangs
        const int fl = 1 + (int)(P.jaw * 1.8f);
        for (int k = 0; k < fl; k++) {
            cv.set(hx + s.hr - 0.8f, hy - up + 1.3f + k, HEX(0xf6f1de));
            if (P.jaw > 0.5f) cv.set(hx + s.hr - 2.4f, hy - up + 1.2f + k * 0.8f, HEX(0xf6f1de));
        }
    }
#ifndef WW_CLASSIC_ANIMALS
    if (!rattler) swc::moccasinHeadMarks(cv, s, hx, hy, P);
#endif
    const float ex = hx + 0.8f, ey = hy - up - 0.8f;
    if (P.dead) {  // crossed out
        const u32 x = HEX(0x2a1a14);
        cv.set(ex - 1, ey - 1, x); cv.set(ex + 1, ey - 1, x); cv.set(ex, ey, x); cv.set(ex - 1, ey + 1, x); cv.set(ex + 1, ey + 1, x);
    } else if (P.blink > 0.5f) {
        cv.set(ex, ey, s.dark); cv.set(ex + 1, ey, s.dark);
    } else {
        cv.set(ex - 0.2f, ey - 1.f, s.dark);  // the brow over the eye
        cv.set(ex, ey, s.eye);
        cv.set(ex, ey + 1, s.dark);           // (the lid: the eye is a slit)
        if (rattler) cv.set(ex + 1.4f, ey + 1.4f, s.dark);  // the heat pit
    }
    if (P.tongue > 0.05f) {  // a forked tongue
        const float tx = hx + s.hr + 0.6f, ty = hy + 0.3f - up * 0.2f + (P.jaw > 0.12f ? dn * 0.4f : 0.f);
        const int tl = 1 + (int)(P.tongue * 3.f);
        cv.line(tx, ty, tx + tl, ty, SNAKE_PINK);
        cv.set(tx + tl + 1, ty - 1, SNAKE_PINK);
        cv.set(tx + tl + 1, ty + 1, SNAKE_PINK);
    }
}

// The rattle (or, for the moccasin, a tapering tail tip) at the tail's end (tx, ty): `up` raises it, `shake` jitters it.
inline void paintSnakeTail(Cv& cv, const QuadSpec& s, float tx, float ty, const CPose& P, bool rattler) {
    if (!rattler) {
        for (int k = 1; k <= 3; k++) cv.ell(tx - k * 1.1f, ty + k * 0.15f, std::max(0.5f, 1.1f - k * 0.25f), std::max(0.5f, 1.1f - k * 0.25f), s.body);
        return;
    }
    for (int k = 1; k <= 4; k++) {
        float x = tx - 1.5f * k * (1.f - 0.55f * P.rattleUp), y = ty - k * (0.15f + 1.9f * P.rattleUp);
        if (P.shake >= 0.f) x += sinf(P.shake * 3.f + k * 1.4f) * 0.9f * (0.4f + 0.6f * P.rattleUp);
        cv.ell(x, y, 1.2f, 1.5f, k % 2 ? HEX(0xe8dcc0) : HEX(0xb8aa88));
    }
}

inline void paintSnakeCoil(Cv& cv, const QuadSpec& s, const CPose& P, bool rattler) {
    const float ground = (float)s.H - 4.4f, cx = s.cx + 1.f, sw = 1.f + 0.07f * P.breath;  // (the pile's underside is a little below its bottom ring: lifted so that it rests on the ground line)
    struct Ring { float y, rx, ry; };
    const Ring R[3] = {{ground - 2.1f, 9.2f * sw, 3.3f}, {ground - 4.9f, 7.6f * sw, 3.0f}, {ground - 7.5f, 5.6f * sw, 2.6f}};
    // the tail tip comes out of the bottom ring at the back
    paintSnakeTail(cv, s, cx - R[0].rx - 0.5f, ground - 1.6f, P, rattler);
    for (int k = 0; k < 3; k++) {
        const Ring& r = R[k];
        cv.ell(cx, r.y + 0.9f, r.rx, r.ry, s.dark);                      // the underside in shadow
        cv.ell(cx, r.y, r.rx, r.ry, s.body);
        cv.ell(cx - 0.8f, r.y - r.ry * 0.45f, r.rx * 0.72f, r.ry * 0.38f, s.light);  // the lit top
        // dark diamonds round the front of the ring
        for (int a = 0; a < 7; a++) {
            const float an = 0.35f + a * 0.4f;
            const float bx = cx + cosf(an + 3.14159f) * r.rx * 0.82f, by = r.y + sinf(an) * r.ry * 0.78f;
            cv.set(bx, by, s.dark);
            cv.set(bx + 1, by, s.dark);
            cv.set(bx, by - 1, s.dark);
        }
        cv.set(cx + r.rx * 0.2f, r.y + r.ry * 0.62f, s.belly);           // a glimpse of the belly colour at the edge
        cv.set(cx - r.rx * 0.3f, r.y + r.ry * 0.62f, s.belly);
    }
    // the neck climbs out of the top ring to the head, resting on the ring or raised over it
    const float nx0 = cx + 1.2f, ny0 = R[2].y - 1.2f;
    const float hx = cx + 3.2f + P.ext * 0.6f - P.pull * 0.5f, hy = R[2].y - 3.2f - P.lift;
    const int nn = 14;
    for (int i = 0; i <= nn; i++) {
        const float t = i / (float)nn;
        const float x = nx0 + (hx - nx0) * t - sinf(t * 3.14159f) * 1.2f * (P.lift > 1.f ? 1.f : 0.f);
        const float y = ny0 + (hy - ny0) * t - (P.lift > 1.f ? sinf(t * 3.14159f) * -1.4f : 0.f);
        const float th = 1.8f + 0.6f * t;
        cv.ell(x, y, th, th * 0.95f, s.body);
        cv.set(x, y - th * 0.55f, s.light);
        if (P.lift > 1.f) cv.set(x + 0.6f, y + th * 0.6f, s.belly);
    }
    paintSnakeHead(cv, s, hx + 0.8f, hy, P, rattler);
}

inline void paintSnakeSide(Cv& cv, const QuadSpec& s, const CPose& P, bool rattler) {
    if (P.coil > 0.5f) {
        paintSnakeCoil(cv, s, P, rattler);
        return;
    }
    const float ground = (float)s.H - 2.f, baseY = ground - 2.5f;
    const int n = std::max(14, (int)(s.bw * 1.8f));
    const float x0 = s.cx - s.bw / 2.f, len = s.bw * P.stretch;
    const float freq = 6.6f;
    std::vector<float> X(n), Y(n), TH(n);
    for (int i = 0; i < n; i++) {
        const float t = i / (float)(n - 1);  // 0 tail .. 1 head
        const float neck = expf(-powf((t - 0.9f) / 0.06f, 2.f));  // the neck is narrower than the head and the body behind it
#ifndef WW_CLASSIC_ANIMALS
        const float girth = rattler ? 1.f : 1.16f;  // (the cottonmouth is a heavy-bodied snake)
#else
        const float girth = 1.f;
#endif
        float th = girth * (0.9f + 1.9f * std::min(1.f, t * 2.4f)) * (1.f + 0.14f * P.breath * sinf(t * 3.14159f)) * (1.f - 0.25f * neck);
        X[i] = x0 + t * len + P.ext * t * t * t - P.pull * t * t * t;
        float y = baseY - 0.5f - 1.7f * P.amp * sinf(t * freq + P.ph) * (0.35f + 0.65f * t) - P.lift * powf(t, 2.2f);
        Y[i] = std::min(y, ground - th * 0.9f);  // (nothing sinks into the ground)
        TH[i] = th;
    }
    for (int i = 0; i < n; i++) cv.ell(X[i], Y[i], TH[i], TH[i], s.body);  // the body
#ifndef WW_CLASSIC_ANIMALS
    if (!rattler) {
        for (int i = 0; i < n; i++) cv.set(X[i], Y[i] - TH[i] * 0.62f, s.light);
        swc::moccasinMarks(cv, s, X, Y, TH, x0);
        paintSnakeTail(cv, s, X[0], Y[0], P, rattler);
        paintSnakeHead(cv, s, X[n - 1] + 1.5f, Y[n - 1], P, rattler);
        return;
    }
#endif
    for (int i = 0; i < n; i++) {                                           // the pale stripe along the back and the belly colour along the underside
        cv.set(X[i], Y[i] - TH[i] * 0.62f, s.light);
        cv.set(X[i], Y[i] + TH[i] * 0.72f, s.belly);
    }
    // diamonds down the back: a dark outline round a lighter middle (the moccasin's are plain crossbands)
    for (int i = 4; i < n - 5; i++) {
        const float t = i / (float)(n - 1);
        if ((int)floorf(X[i] - x0 + 1000.f) % 6 != 3 || fabsf(fmodf(X[i] - x0, 1.f)) > 0.6f / 1.8f * 1.2f) continue;
        const float w = std::max(1.6f, std::min(2.6f, TH[i] * 0.95f)), yc = Y[i] - TH[i] * 0.12f, hh = std::max(1.2f, TH[i] * 0.55f);
        if (rattler) {
            for (int dx = -(int)w; dx <= (int)w; dx++) {
                const float hgt = hh * (1.f - fabsf((float)dx) / (w + 0.5f));
                cv.set(X[i] + dx, yc - hgt, s.dark);
                cv.set(X[i] + dx, yc + hgt, s.dark);
                if (hgt > 0.6f) cv.set(X[i] + dx, yc, s.light);
            }
        } else {  // a crossband that wraps over the back and fades down the flank
            cv.set(X[i], Y[i] - TH[i] * 0.8f, s.dark);
            cv.set(X[i], Y[i] - TH[i] * 0.3f, s.dark);
            cv.set(X[i], Y[i] + TH[i] * 0.2f, s.dark);
            cv.set(X[i] + 1, Y[i] - TH[i] * 0.5f, s.dark);
        }
        (void)t;
    }
    paintSnakeTail(cv, s, X[0], Y[0], P, rattler);
    paintSnakeHead(cv, s, X[n - 1] + 1.5f, Y[n - 1], P, rattler);
}

// ---------------------------------------------------------------- the poses of a snake
inline CPose snakePose(int st, int i, bool rattler) {
    constexpr float TAU = 6.2831853f;
    CPose P;
    switch (st) {
        case AN_IDLE: {  // breathing, two tongue flicks, a slow lift of the head
            static const float br[6] = {0.f, 0.6f, 1.f, 0.6f, 0.3f, 0.f}, tg[6] = {0, 1, 0, 0, 1, 0}, lf[6] = {0.5f, 0.5f, 0.8f, 1.8f, 1.f, 0.6f}, ph[6] = {0.4f, 0.45f, 0.5f, 0.6f, 0.5f, 0.4f};
            P.amp = 0.62f; P.breath = br[i]; P.tongue = tg[i]; P.lift = lf[i]; P.ph = ph[i];
            break;
        }
        case AN_WALK: P.ph = i * TAU / 6.f; P.lift = 0.5f; P.tongue = (i == 2) ? 1.f : 0.f; break;
        case AN_RUN: P.ph = i * TAU / 5.f; P.amp = 0.85f; P.stretch = 1.07f; P.lift = 0.8f; break;
        case AN_ATTACK: {
            static const float pull[5] = {3.f, 0.f, 0.f, 0.f, 0.f}, ext[5] = {0.f, 5.f, 8.f, 6.5f, 2.f}, lift[5] = {4.8f, 1.6f, 0.5f, 0.9f, 2.6f}, amp[5] = {1.9f, 0.4f, 0.1f, 0.2f, 1.2f},
                               str[5] = {0.85f, 1.12f, 1.18f, 1.14f, 0.96f}, jaw[5] = {0.15f, 0.85f, 1.f, 0.25f, 0.f};
            P.pull = pull[i]; P.ext = ext[i]; P.lift = lift[i]; P.amp = amp[i]; P.stretch = str[i]; P.jaw = jaw[i];
            break;
        }
        case AN_HURT: {
            static const float amp[4] = {2.2f, 2.5f, 1.6f, 1.f}, lift[4] = {3.f, 2.f, 1.f, 0.3f}, jaw[4] = {0.6f, 0.4f, 0.f, 0.f};
            P.amp = amp[i]; P.lift = lift[i]; P.jaw = jaw[i]; P.blink = i < 3 ? 1.f : 0.f; P.pull = i < 2 ? 1.5f : 0.f; P.ph = 1.f + i;
            break;
        }
        case AN_DEATH: {
            static const float tilt[6] = {0.f, 55.f, 110.f, 180.f, 180.f, 180.f}, drop[6] = {0.f, 0.f, 0.f, 1.6f, 0.f, 0.f}, amp[6] = {2.f, 1.8f, 1.5f, 1.4f, 1.f, 0.7f};
            P.tilt = tilt[i]; P.drop = drop[i]; P.amp = amp[i]; P.lift = i == 0 ? 2.8f : 0.6f; P.jaw = i < 2 ? 0.5f : 0.f; P.blink = i < 3 ? 1.f : 0.f;
            P.dead = i >= 3; P.tongue = i == 5 ? 1.f : 0.f; P.ph = 1.f + i * 0.5f;
            break;
        }
        case AN_EAT: {  // the head goes down to the ground and the jaws work
            static const float lf[4] = {1.4f, -0.8f, -0.8f, -0.8f}, jw[4] = {0.f, 0.f, 0.6f, 0.2f}, tg[4] = {0, 0, 0, 1};
            P.lift = lf[i]; P.jaw = jw[i]; P.tongue = tg[i]; P.amp = 0.6f; P.ph = 0.5f + i * 0.3f;
            break;
        }
        case AN_REST: {  // coiled up, breathing, a flick of the tongue
            static const float br[4] = {0.f, 1.f, 0.4f, 0.5f}, tg[4] = {0, 0, 1, 0}, lf[4] = {0.f, 0.f, 0.8f, 0.4f}, bl[4] = {0.f, 0.f, 0.f, 1.f};
            P.coil = 1.f; P.breath = br[i]; P.tongue = tg[i]; P.lift = lf[i]; P.blink = bl[i];
            break;
        }
        case AN_ALERT: {  // the defensive pose: reared up out of the coil, the rattle raised and shaking (the moccasin gapes instead)
            static const float lf[3] = {3.f, 6.f, 6.6f};
            P.coil = 1.f; P.lift = lf[i]; P.tongue = i == 2 ? 1.f : 0.f;
            if (rattler) { P.rattleUp = i == 0 ? 0.5f : 1.f; P.shake = i * 1.6f; }
            else P.jaw = i == 0 ? 0.f : 0.75f;
            break;
        }
        default: break;
    }
    return P;
}

// ================================================================= lizards
constexpr u32 LIZARD_PINK = 0xffe56b7a, DEWLAP = 0xffe8825a;

inline void paintLizardSide(Cv& cv, const QuadSpec& s, const CPose& P) {
    constexpr float TAU = 6.2831853f;
    const float ground = (float)s.H - 2.f, cx = s.cx;
    const float cy = ground - 3.7f + P.squash * 2.1f - P.air;
    const float bl = s.bw / 2.f * P.stretch, br = s.bh / 2.f + 0.9f - P.squash * 0.9f;
    // the tail: a tapering chain that sways, banded, and lifted when it runs
    for (int i = 0; i < 16; i++) {
        const float t = i / 15.f;
        const float x = cx - bl - i * 1.15f;
        float y = cy + 0.5f + sinf(i * 0.55f + P.ph) * 1.1f * P.amp * (0.3f + 0.7f * t) - P.rattleUp * t * t * 5.f;
        y = std::min(y, ground - 0.6f);
        const float r = 1.7f * (1.f - t) + 0.45f;
        cv.ell(x, y, r, r, i % 4 == 3 ? s.dark : s.body);
        if (r > 1.f) cv.set(x, y - r * 0.6f, s.light);
    }
    // legs: a diagonal trot; the knee (or elbow) bends outwards and the foot lifts as the leg swings forward
    auto leg = [&](int k, bool near) {
        const bool front = k < 2;
        const float hx = cx + (front ? bl * 0.55f : -bl * 0.55f);
        const float hipY = cy + 0.6f - (front ? P.lift * 0.55f : 0.f);
        const float phi = P.ph + ((k == 0 || k == 3) ? 0.f : TAU / 2.f);
        const float stride = 1.9f * P.legs;
        const float footX = hx + cosf(phi) * stride + (front ? 0.6f : -0.2f);
        const float footLift = P.legs > 0.f ? std::max(0.f, sinf(phi)) * 1.6f * std::min(1.f, P.legs) : 0.f;
        const float footY = std::min(ground - footLift - P.air * 0.5f + (P.air > 0.5f ? 0.f : 0.f), ground);
        const float kx = hx + (front ? -1.3f : 1.4f) + (footX - hx) * 0.4f, ky = (hipY + footY) * 0.5f;
        const u32 c = s.dark;
        if (near) cv.ell(hx, hipY, 1.5f, 1.4f, s.body);  // the thigh
        cv.line(hx, hipY, kx, ky, c);
        cv.line(kx, ky, footX, footY, c);
        if (near) cv.line(hx + 1, hipY, kx + 1, ky, c);  // (the near legs are drawn thicker)
        cv.set(footX + 1.f, footY, c);
        cv.set(footX + 2.f, footY, c);
        if (near) cv.set(footX + 2.f, footY - 1.f, c);
    };
    leg(1, false);
    leg(2, false);  // (the far legs first: the body hides their tops)
    // the body: a chain of discs, the chest rising with `lift`
    const int N = 9;
    float chestX = cx, chestY = cy;
    for (int j = 0; j < N; j++) {
        const float u = j / (float)(N - 1);
        const float x = cx - bl + u * 2.f * bl, y = cy - P.lift * 0.85f * powf(u, 1.7f);
        const float r = br * (0.88f + 0.12f * sinf(3.14159f * u)) * (1.f + 0.09f * P.breath * sinf(3.14159f * u));
        cv.ell(x, y, bl / 3.2f + 0.9f, r, s.body);
        if (j == N - 1) chestX = x, chestY = y;
    }
    for (int j = 0; j < N * 2; j++) {
        const float u = j / (float)(N * 2 - 1);
        const float x = cx - bl + u * 2.f * bl, y = cy - P.lift * 0.85f * powf(u, 1.7f);
        cv.set(x, y - br * 0.78f, s.light);
        cv.set(x, y + br * 0.8f, s.belly);
        if (j % 4 == 2 && u > 0.1f && u < 0.9f) cv.set(x, y - br * 0.35f, s.dark);  // the back markings
    }
    leg(0, true);
    leg(3, true);
    // the head
    float hx = chestX + 2.6f + P.ext - P.pull, hy = chestY - 0.6f - std::max(0.f, P.lift) * 0.25f;
    hy = std::min(hy, ground - 1.7f);
    for (float k = 0.f; k <= 1.001f; k += 0.2f) cv.ell(chestX + (hx - 1.8f - chestX) * k, chestY + (hy + 0.4f - chestY) * k, 2.2f, 2.0f, s.body);  // the neck: it always joins the head to the chest
    if (P.puff > 0.05f) cv.ell(hx - 0.2f, hy + 1.9f + P.puff * 0.7f, 1.5f + P.puff * 0.9f, 1.1f + P.puff * 0.9f, DEWLAP);  // the throat fan
    const float up = P.jaw * 1.3f, dn = P.jaw * 1.5f;
    if (P.jaw > 0.12f) {
        cv.ell(hx + 0.6f, hy + 1.1f + dn, 2.6f, 0.9f, s.body);   // the lower jaw
        cv.ell(hx + 0.8f, hy + 0.2f + dn * 0.5f, 2.2f, 0.7f + P.jaw * 0.6f, LIZARD_PINK);  // the mouth
    }
    cv.ell(hx, hy - 0.3f - up, 3.6f, 2.1f, s.body);
    cv.ell(hx + 0.6f, hy - 1.2f - up, 2.3f, 0.9f, s.light);
    cv.set(hx + 3.2f, hy - 0.8f - up, s.dark);  // the nostril
    const float ex = hx + 0.6f, ey = hy - 1.1f - up;
    if (P.dead) {
        const u32 x = HEX(0x2a1a14);
        cv.set(ex - 1, ey - 1, x); cv.set(ex + 1, ey - 1, x); cv.set(ex, ey, x); cv.set(ex - 1, ey + 1, x); cv.set(ex + 1, ey + 1, x);
    } else if (P.blink > 0.5f) {
        cv.set(ex, ey, s.dark); cv.set(ex + 1, ey, s.dark);
    } else {
        cv.set(ex, ey, s.eye);
        cv.set(ex - 1, ey, s.dark);  // (the eye's ring)
    }
    if (P.tongue > 0.05f) {
        const float tx = hx + 3.6f, ty = hy - 0.1f - up * 0.4f + dn * 0.3f;
        const int tl = 1 + (int)(P.tongue * 3.f);
        cv.line(tx, ty, tx + tl, ty, LIZARD_PINK);
        cv.set(tx + tl + 1, ty - 1, LIZARD_PINK);
        cv.set(tx + tl + 1, ty + 1, LIZARD_PINK);
    }
}

inline CPose lizardPose(int st, int i) {
    constexpr float TAU = 6.2831853f;
    CPose P;
    P.amp = 1.f; P.legs = 0.f;
    switch (st) {
        case AN_IDLE: {  // a push-up, a tongue flick, the tail lifted and let fall, a blink
            static const float lf[6] = {0.f, 1.8f, 0.3f, 0.f, 1.6f, 0.f}, tg[6] = {0, 0, 1, 0, 0, 0}, bl[6] = {0, 0, 0, 0, 0, 1}, tu[6] = {0.f, 0.f, 0.f, 0.7f, 0.2f, 0.f},
                               br[6] = {0.f, 0.3f, 0.8f, 0.4f, 0.f, 0.6f}, ph[6] = {0.3f, 0.5f, 0.7f, 0.9f, 1.1f, 0.3f};
            P.lift = lf[i]; P.tongue = tg[i]; P.blink = bl[i]; P.rattleUp = tu[i]; P.breath = br[i]; P.ph = ph[i];
            break;
        }
        case AN_WALK: P.ph = i * TAU / 6.f; P.legs = 1.f; P.lift = 0.4f; break;
        case AN_RUN: {
            static const float air[5] = {0.f, 1.3f, 0.f, 1.3f, 0.4f};
            P.ph = i * TAU / 5.f; P.legs = 1.9f; P.stretch = 1.18f; P.squash = 0.2f; P.lift = 0.9f; P.air = air[i]; P.rattleUp = 0.6f; P.amp = 1.3f;
            break;
        }
        case AN_ATTACK: {
            static const float lf[5] = {1.5f, 0.6f, 0.f, 0.3f, 1.f}, pl[5] = {1.6f, 0.f, 0.f, 0.f, 0.f}, ex[5] = {0.f, 3.5f, 6.f, 5.f, 1.5f}, jw[5] = {0.15f, 0.8f, 1.f, 0.2f, 0.f};
            P.lift = lf[i]; P.pull = pl[i]; P.ext = ex[i]; P.jaw = jw[i]; P.legs = 0.f; P.ph = 0.4f * i;
            break;
        }
        case AN_HURT: {
            static const float sq[4] = {0.3f, 0.2f, 0.1f, 0.f}, pl[4] = {1.4f, 1.4f, 0.6f, 0.f}, lf[4] = {2.f, 1.5f, 0.5f, 0.f}, jw[4] = {0.5f, 0.4f, 0.f, 0.f};
            P.squash = sq[i]; P.pull = pl[i]; P.lift = lf[i]; P.jaw = jw[i]; P.blink = i < 3 ? 1.f : 0.f; P.ph = 1.f + i;
            break;
        }
        case AN_DEATH: {
            static const float tilt[6] = {0.f, 55.f, 110.f, 180.f, 180.f, 180.f}, drop[6] = {0.f, 0.f, 0.f, 1.6f, 0.f, 0.f}, lf[6] = {2.f, 0.8f, 0.4f, 0.f, 0.f, 0.f};
            P.tilt = tilt[i]; P.drop = drop[i]; P.lift = lf[i]; P.jaw = i < 2 ? 0.5f : 0.f; P.blink = i < 3 ? 1.f : 0.f; P.dead = i >= 3; P.tongue = i == 5 ? 1.f : 0.f;
            P.ph = 1.f + i * 0.6f; P.legs = 0.f;
            break;
        }
        case AN_EAT: {  // the head goes down and the jaws snap; a tongue shoots out
            static const float lf[4] = {0.4f, -1.2f, -1.2f, -1.2f}, jw[4] = {0.f, 0.2f, 0.7f, 0.2f}, tg[4] = {0, 0, 0, 1};
            P.lift = lf[i]; P.jaw = jw[i]; P.tongue = tg[i]; P.ph = 0.3f + i * 0.3f;
            break;
        }
        case AN_REST: {  // flat on its belly, breathing
            static const float br[4] = {0.f, 1.f, 0.5f, 0.7f}, bl[4] = {0, 0, 0, 1};
            P.squash = 0.75f; P.breath = br[i]; P.blink = bl[i]; P.ph = 0.4f + 0.1f * i;
            break;
        }
        case AN_ALERT: {  // up on the front legs, the throat fan out
            static const float lf[3] = {1.6f, 2.6f, 3.f}, pf[3] = {0.3f, 1.f, 1.f}, ru[3] = {0.3f, 0.5f, 0.6f};
            P.lift = lf[i]; P.puff = pf[i]; P.rattleUp = ru[i]; P.tongue = i == 2 ? 1.f : 0.f;
            break;
        }
        default: break;
    }
    return P;
}

// ================================================================= frogs
// A tapering limb: a chain of discs from (x0, y0) to (x1, y1).
inline void cvLimb(Cv& cv, float x0, float y0, float x1, float y1, float r0, float r1, u32 col) {
    const int n = std::max(2, (int)(std::max(fabsf(x1 - x0), fabsf(y1 - y0)) * 1.6f));
    for (int i = 0; i <= n; i++) {
        const float t = i / (float)n;
        cv.ell(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, r0 + (r1 - r0) * t, r0 + (r1 - r0) * t, col);
    }
}

inline void paintFrogSide(Cv& cv, const QuadSpec& s, const CPose& P) {
    const float ground = (float)s.H - 2.f, cx = s.cx;
    const float cy = ground - 3.2f + P.squash * 1.7f - P.air;
    const float rx = 4.3f, ry = 3.1f - P.squash * 0.8f + 0.2f * P.breath;
    const float headUp = P.lift * 0.5f;
    auto hind = [&](bool near) {
        const float hx = cx - 2.1f, hy = cy + 0.9f;
        // folded: the knee high behind, the shin forward flat on the ground; extended: straight back and down; reaching: forward under the body
        const float fk[2] = {hx - 2.7f, hy - 0.7f}, ff[2] = {hx + 1.1f, ground - 0.4f};
        const float ek[2] = {hx - 3.4f, hy + 1.1f}, ef[2] = {hx - 6.6f, std::min(ground - 0.2f, hy + 3.4f)};
        const float rk[2] = {hx + 0.6f, hy + 0.3f}, rf[2] = {hx + 3.4f, ground - 0.4f};
        const float e = fabsf(P.legs);
        const float* tk = P.legs >= 0 ? ek : rk;
        const float* tf = P.legs >= 0 ? ef : rf;
        float kx = fk[0] + (tk[0] - fk[0]) * e, ky = fk[1] + (tk[1] - fk[1]) * e, fx = ff[0] + (tf[0] - ff[0]) * e, fy = ff[1] + (tf[1] - ff[1]) * e;
        if (P.air < 0.3f && P.squash > 0.2f) fy = ground - 0.4f;
        const u32 th = near ? s.body : s.dark;
        cvLimb(cv, hx, hy, kx, ky, 1.7f, 1.2f, th);  // the thigh
        cvLimb(cv, kx, ky, fx, fy, 1.0f, 0.7f, near ? s.dark : s.dark);  // the shin
        cv.line(fx, fy, fx + 2.f, fy, s.dark);                           // the long toes
        if (near) cv.set(hx, hy - 1.f, s.light);
    };
    auto fore = [&](bool near) {
        const float hx = cx + 2.9f, hy = cy + 1.4f;
        const float tuck = P.air > 0.6f ? 1.f : 0.f;
        const float fx = hx + 0.6f + tuck * 1.2f, fy = tuck ? hy + 1.6f : ground - 0.3f;
        cvLimb(cv, hx, hy, fx, fy, 0.8f, 0.7f, near ? s.body : s.dark);
        cv.set(fx + 1.f, fy, s.dark);
    };
    hind(false);
    fore(false);
    cv.ell(cx, cy, rx, ry, s.body);                         // the body
    cv.ell(cx - 0.4f, cy + ry * 0.45f, rx * 0.7f, ry * 0.45f, s.belly);
    cv.ell(cx - 0.6f, cy - ry * 0.55f, rx * 0.7f, ry * 0.32f, s.light);  // the lit back
    for (int i = 0; i < 4; i++) cv.set(cx - 2.6f + i * 1.7f, cy - ry * 0.35f + (i & 1), s.dark);  // the spots
    const float hx = cx + 3.3f, hy = cy - 0.9f - headUp;
    cv.ell(hx, hy, 2.9f, 2.2f, s.body);                      // the head
    cv.ell(hx + 0.4f, hy - 0.9f, 1.8f, 0.9f, s.light);
    const float jaw = P.jaw;
    if (P.tongue > 0.05f) {                                   // the tongue shoots out of the mouth
        const float tl = 1.5f + P.tongue * 6.5f;
        cv.line(hx + 2.4f, hy + 0.7f, hx + 2.4f + tl, hy + 0.2f - P.tongue * 0.6f, LIZARD_PINK);
        cv.ell(hx + 2.8f + tl, hy + 0.1f - P.tongue * 0.6f, 0.9f, 0.9f, LIZARD_PINK);
    }
    cv.line(hx + 2.5f, hy + 1.0f + jaw, hx - 0.8f, hy + 1.3f, s.dark);  // the mouth line
    cv.set(hx + 2.4f, hy - 0.1f, s.dark);                    // the nostril
    // the eye, standing up on the head
    const float ex = hx - 0.2f, ey = hy - 2.1f;
    cv.ell(ex, ey, 1.4f, 1.4f, s.body);
    if (P.dead) {
        const u32 x = HEX(0x2a1a14);
        cv.set(ex - 1, ey - 1, x); cv.set(ex + 1, ey - 1, x); cv.set(ex, ey, x); cv.set(ex - 1, ey + 1, x); cv.set(ex + 1, ey + 1, x);
    } else if (P.blink > 0.5f) {
        cv.set(ex - 1, ey, s.dark); cv.set(ex, ey, s.dark); cv.set(ex + 1, ey, s.dark);
    } else {
        cv.set(ex, ey - 0.5f, s.eye); cv.set(ex + 1, ey - 0.5f, s.eye);
        cv.set(ex, ey + 0.5f, s.dark);
    }
    if (P.puff > 0.05f) cv.ell(hx + 0.8f, hy + 1.9f + P.puff * 0.6f, 1.2f + P.puff * 1.6f, 0.9f + P.puff * 1.5f, s.belly);  // the vocal sac swells under the chin
    hind(true);
    fore(true);
}

inline CPose frogPose(int st, int i) {
    CPose P;
    P.legs = 0.f;
    switch (st) {
        case AN_IDLE: {  // sits: the vocal sac swells, a blink
            static const float pf[4] = {0.2f, 0.8f, 0.2f, 1.f}, lf[4] = {0.f, 0.f, 0.5f, 0.f}, bl[4] = {0, 0, 1, 0}, br[4] = {0.f, 0.6f, 0.f, 1.f};
            P.puff = pf[i]; P.lift = lf[i]; P.blink = bl[i]; P.breath = br[i];
            break;
        }
        case AN_WALK: {  // a small hop: crouch, push off, rise, peak, fall, land
            static const float sq[6] = {0.45f, 0.1f, 0.f, 0.f, 0.f, 0.4f}, ar[6] = {0.f, 0.5f, 1.6f, 2.2f, 1.2f, 0.f}, lg[6] = {0.f, 1.f, 1.f, 0.3f, -0.6f, -0.2f};
            P.squash = sq[i]; P.air = ar[i]; P.legs = lg[i]; P.lift = (i >= 2 && i <= 4) ? 0.8f : 0.f;
            break;
        }
        case AN_RUN: {  // the long leap
            static const float sq[6] = {0.55f, 0.1f, 0.f, 0.f, 0.f, 0.5f}, ar[6] = {0.f, 1.2f, 3.2f, 4.2f, 2.4f, 0.5f}, lg[6] = {0.f, 1.f, 1.f, 0.3f, -0.7f, -0.3f};
            P.squash = sq[i]; P.air = ar[i]; P.legs = lg[i]; P.lift = (i >= 2 && i <= 4) ? 1.4f : 0.f;
            break;
        }
        case AN_ATTACK: P.tongue = 1.f; P.lift = 0.3f; break;
        case AN_HURT: {
            static const float sq[4] = {0.4f, 0.f, 0.f, 0.f}, ar[4] = {0.f, 1.5f, 0.8f, 0.f}, lg[4] = {0.f, 1.f, 0.3f, 0.f};
            P.squash = sq[i]; P.air = ar[i]; P.legs = lg[i]; P.blink = i < 3 ? 1.f : 0.f; P.puff = i == 0 ? 0.8f : 0.f;
            break;
        }
        case AN_DEATH: {
            static const float tilt[6] = {0.f, 55.f, 110.f, 180.f, 180.f, 180.f}, drop[6] = {0.f, 0.f, 0.f, 1.6f, 0.f, 0.f}, lg[6] = {0.f, 0.4f, 0.8f, 1.f, 1.f, 0.9f};
            P.tilt = tilt[i]; P.drop = drop[i]; P.legs = lg[i]; P.blink = i < 3 ? 1.f : 0.f; P.dead = i >= 3; P.squash = i == 0 ? 0.3f : 0.f; P.air = i == 3 ? 0.f : 0.f;
            break;
        }
        case AN_EAT: {  // the tongue lashes out and back; a gulp
            static const float tg[4] = {0.f, 1.f, 0.3f, 0.f}, pf[4] = {0.f, 0.f, 0.5f, 0.9f}, lf[4] = {0.f, 0.6f, 0.3f, 0.f};
            P.tongue = tg[i]; P.puff = pf[i]; P.lift = lf[i];
            break;
        }
        case AN_REST: {  // low, eyes shut, the throat pulsing
            static const float pf[4] = {0.f, 0.4f, 0.2f, 0.5f}, bl[4] = {1, 1, 1, 0};
            P.squash = 0.35f; P.puff = pf[i]; P.blink = bl[i]; P.breath = i == 1 ? 1.f : 0.f;
            break;
        }
        case AN_ALERT: {  // up on the front legs, eyes wide
            static const float lf[3] = {1.f, 1.8f, 2.2f};
            P.lift = lf[i]; P.puff = 0.3f;
            break;
        }
        default: break;
    }
    return P;
}

#ifndef WW_CLASSIC_ANIMALS
#include "animals/sprites_swamp_crawl.hpp"
#endif

// ================================================================= alligators
constexpr u32 TEETH = 0xfff2ecd2, GATOR_MOUTH = 0xffb8454f, GATOR_TONGUE = 0xffe08a8a;

// A jaw: a tapering chain of discs from the pivot along an angle (radians, up is positive).
inline void gatorJaw(Cv& cv, float px, float py, float ang, float L, float r0, float r1, u32 col, u32 hi) {
    for (float d = 0.f; d <= L; d += 0.55f) {
        const float x = px + cosf(ang) * d, y = py - sinf(ang) * d, r = r0 + (r1 - r0) * d / L;
        cv.ell(x, y, r, r * 0.95f, col);
        if (hi) cv.set(x, y - r * 0.72f, hi);
    }
}

inline void paintGatorSide(Cv& cv, const QuadSpec& s, const CPose& P) {
    constexpr float TAU = 6.2831853f;
    const float ground = (float)s.H - 2.f, cx = s.cx;
    const float bl = s.bw / 2.f * P.stretch, br = s.bh / 2.f + 0.6f + 0.25f * P.breath - P.squash * 0.7f;
    const float cy = ground - 5.0f + P.squash * 2.6f - P.air;
    // the tail: long, thick at the root, swaying; a ridge of scutes along the top
    for (int i = 0; i < 24; i++) {
        const float t = i / 23.f;
        const float x = cx - bl + 1.f - i * 1.05f;
        float y = cy + 0.6f + sinf(i * 0.42f + P.ph) * 1.7f * P.amp * (0.25f + 0.75f * t) + t * t * 0.8f;
        y = std::min(y, ground - 0.8f);
        const float r = std::max(0.55f, br * (1.f - t * 0.92f));
        cv.ell(x, y, r + 0.3f, r, s.body);
        if (r > 1.f) cv.set(x, y + r * 0.8f, s.belly);
        if (i % 2 == 0) cv.set(x, y - r - 0.5f, s.dark);
        if (r > 1.2f) cv.set(x, y - r * 0.65f, s.light);
    }
    // legs: short, splayed, the elbows out; the far pair first
    auto leg = [&](int k, bool near) {
        const bool front = k < 2;
        const float hx = cx + (front ? bl * 0.62f : -bl * 0.58f), hipY = cy + br * 0.5f;
        const float phi = P.ph + ((k == 0 || k == 3) ? 0.f : TAU / 2.f);
        const float stride = 2.6f * P.legs;
        const float footX = hx + cosf(phi) * stride + (front ? 1.f : -1.f), footLift = P.legs > 0.f ? std::max(0.f, sinf(phi)) * 2.f * std::min(1.f, P.legs) : 0.f;
        const float footY = std::min(ground, ground - footLift - P.air * 0.4f);
        const float kx = hx + (front ? -1.6f : 1.8f) + (footX - hx) * 0.3f, ky = (hipY + footY) * 0.5f + 0.3f;
        if (near) cv.ell(hx, hipY, 2.1f, 1.8f, s.body);
        cvLimb(cv, hx, hipY, kx, ky, 1.3f, 1.0f, near ? s.body : s.dark);
        cvLimb(cv, kx, ky, footX, footY, 1.0f, 0.8f, s.dark);
        cv.line(footX, footY, footX + 2.f, footY, s.dark);
        cv.set(footX + 2.f, footY - 1.f, s.dark);
    };
    leg(1, false);
    leg(2, false);
    // the body: broad, dark on the back with a row of scutes, pale underneath
    cv.ell(cx, cy, bl, br, s.body);
    cv.ell(cx, cy + br * 0.82f, bl - 1.6f, br * 0.24f, s.belly);
    cv.ell(cx + 0.5f, cy - br * 0.55f, bl - 1.5f, br * 0.36f, s.light);
    for (float x = cx - bl + 1.5f; x < cx + bl - 2.f; x += 2.2f) {
        cv.set(x, cy - br - 0.6f, s.dark);
        cv.set(x, cy - br * 0.55f, s.dark);
    }
    leg(0, true);
    leg(3, true);
    // the neck and the head: the head is level with the body unless it is raised on the neck
    const float shx = cx + bl - 2.f, shy = cy - 0.3f;
    float hx = cx + bl + 2.6f + P.ext, hy = cy - 0.9f - P.lift * 0.9f;
    hy = std::min(hy, ground - 3.2f);
    for (float k = 0.f; k <= 1.001f; k += 0.14f) cv.ell(shx + (hx - 1.5f - shx) * k, shy + (hy + 0.6f - shy) * k, br * 0.85f + 0.2f, br * 0.82f, s.body);
    if (P.puff > 0.05f) cv.ell(hx + 1.f, hy + 3.2f + P.puff * 0.8f, 2.4f + P.puff * 1.2f, 1.4f + P.puff * 1.5f, s.belly);  // the throat swells
    const float L = s.snoutLen + 2.f;
    const float angU = P.jaw * 0.52f, angL = -P.jaw * 0.13f;
    const float upx = hx + 0.6f, upy = hy - 0.2f, lwx = hx + 0.2f, lwy = hy + 1.9f;
    gatorJaw(cv, lwx, lwy, angL, L - 1.5f, 1.5f, 0.9f, s.body, 0);               // the lower jaw
    if (P.jaw > 0.1f) {                                                         // the open mouth between the jaws
        for (float d = 1.f; d < L - 2.f; d += 0.6f) {
            const float ux = upx + cosf(angU) * d, uy = upy - sinf(angU) * d + (2.3f - (2.3f - 1.4f) * d / L) * 0.9f;
            const float ly = lwy - sinf(angL) * d * (1.f) - (1.5f - 0.6f * d / L);
            for (float y = uy; y <= ly; y += 0.5f) cv.set(ux, y, y > ly - 1.1f ? GATOR_TONGUE : GATOR_MOUTH);
        }
    }
    cv.ell(hx, hy + 0.4f, 3.7f, 3.1f, s.body);                                  // the skull
    gatorJaw(cv, upx, upy, angU, L, 2.4f, 1.4f, s.body, s.light);               // the upper jaw, ending in the nostril knob
    cv.ell(upx + cosf(angU) * L, upy - sinf(angU) * L - 0.9f, 1.3f, 1.1f, s.body);
    cv.set(upx + cosf(angU) * L + 0.3f, upy - sinf(angU) * L - 1.1f, s.dark);
    // the teeth along the mouth line: the upper ones point down, the lower ones up and show when the jaws part
    for (float d = 2.f; d < L - 1.f; d += 2.4f) {
        const float ux = upx + cosf(angU) * d, uy = upy - sinf(angU) * d + (2.4f - 1.0f * d / L) * 0.95f;
        const float lx = lwx + cosf(angL) * d, ly = lwy - sinf(angL) * d - (1.5f - 0.6f * d / L) * 0.95f;
        cv.set(ux, uy, TEETH);
        if (P.jaw > 0.05f) cv.set(ux, uy + 1.f, TEETH);
        cv.set(lx + 1.1f, ly, TEETH);
        if (P.jaw > 0.3f) cv.set(lx + 1.1f, ly - 1.f, TEETH);
    }
    // the eye on its bump above the skull
    const float ex = hx + 0.5f, ey = hy - 2.6f;
    cv.ell(ex, ey, 1.4f, 1.2f, s.body);
    if (P.dead) {
        const u32 x = HEX(0x1c120c);
        cv.set(ex - 1, ey - 1, x); cv.set(ex + 1, ey - 1, x); cv.set(ex, ey, x); cv.set(ex - 1, ey + 1, x); cv.set(ex + 1, ey + 1, x);
    } else if (P.blink > 0.5f) {
        cv.set(ex - 1, ey, s.dark); cv.set(ex, ey, s.dark); cv.set(ex + 1, ey, s.dark);
    } else {
        cv.set(ex, ey - 0.3f, s.eye); cv.set(ex + 1, ey - 0.3f, s.eye);
        cv.set(ex + 0.5f, ey + 0.4f, s.dark);  // the slit pupil
    }
}

inline CPose gatorPose(int st, int i) {
    constexpr float TAU = 6.2831853f;
    CPose P;
    P.legs = 0.f; P.amp = 1.f;
    switch (st) {
        case AN_IDLE: {  // breathing, the jaw easing open a hair, a blink, the tail twitching
            static const float br[6] = {0.f, 0.5f, 1.f, 0.5f, 0.2f, 0.f}, jw[6] = {0.f, 0.12f, 0.2f, 0.1f, 0.f, 0.f}, bl[6] = {0, 0, 0, 1, 0, 0}, ph[6] = {0.3f, 0.6f, 0.9f, 1.3f, 0.9f, 0.5f},
                               lf[6] = {0.f, 0.f, 0.5f, 0.5f, 0.f, 0.f};
            P.breath = br[i]; P.jaw = jw[i]; P.blink = bl[i]; P.ph = ph[i]; P.lift = lf[i]; P.amp = 0.7f;
            break;
        }
        case AN_WALK: P.ph = i * TAU / 6.f; P.legs = 1.f; P.air = 1.2f; P.lift = 0.6f; P.amp = 0.9f; P.ext = 0.8f * sinf(P.ph); break;
        case AN_RUN: P.ph = i * TAU / 5.f; P.legs = 1.7f; P.air = 2.f; P.stretch = 1.04f; P.lift = 0.8f; P.amp = 1.3f; break;
        case AN_ATTACK: {  // the head rears back, the jaws gape, the lunge, the snap, recover
            static const float lf[5] = {3.6f, 2.2f, 0.5f, 1.f, 2.f}, ex[5] = {-2.f, 3.f, 7.f, 5.f, 1.f}, jw[5] = {0.4f, 0.95f, 1.f, 0.1f, 0.f}, ar[5] = {0.f, 0.f, 0.f, 0.f, 0.f};
            P.lift = lf[i]; P.ext = ex[i]; P.jaw = jw[i]; P.air = ar[i]; P.amp = 0.6f; P.ph = 0.5f * i;
            break;
        }
        case AN_HURT: {
            static const float lf[4] = {3.f, 2.f, 1.f, 0.f}, jw[4] = {0.6f, 0.5f, 0.2f, 0.f}, sq[4] = {0.2f, 0.15f, 0.05f, 0.f};
            P.lift = lf[i]; P.jaw = jw[i]; P.squash = sq[i]; P.blink = i < 3 ? 1.f : 0.f; P.amp = 1.8f; P.ph = 1.f + i;
            break;
        }
        case AN_DEATH: {
            static const float tilt[6] = {0.f, 55.f, 110.f, 180.f, 180.f, 180.f}, drop[6] = {0.f, 0.f, 0.f, 1.6f, 0.f, 0.f}, lf[6] = {3.f, 1.f, 0.5f, 0.f, 0.f, 0.f}, jw[6] = {0.6f, 0.4f, 0.3f, 0.2f, 0.2f, 0.3f};
            P.tilt = tilt[i]; P.drop = drop[i]; P.lift = lf[i]; P.jaw = jw[i]; P.blink = i < 3 ? 1.f : 0.f; P.dead = i >= 3; P.ph = 1.f + i * 0.5f; P.amp = 1.2f;
            break;
        }
        case AN_EAT: {  // the head goes down and the jaws work
            static const float lf[4] = {0.f, -1.5f, -1.5f, -1.5f}, jw[4] = {0.f, 0.5f, 1.f, 0.25f};
            P.lift = lf[i]; P.jaw = jw[i]; P.ph = 0.3f + i * 0.25f; P.ext = i ? 1.5f : 0.f;
            break;
        }
        case AN_REST: {  // flat on its belly, the eyes shut, a slow breath
            static const float br[4] = {0.f, 1.f, 0.4f, 0.6f}, bl[4] = {1, 1, 1, 0};
            P.squash = 0.95f; P.breath = br[i]; P.blink = bl[i]; P.amp = 0.4f; P.ph = 0.5f + 0.15f * i;
            break;
        }
        case AN_ALERT: {  // the head up, the throat swelling, a hiss
            static const float lf[3] = {2.2f, 3.2f, 3.6f}, jw[3] = {0.2f, 0.5f, 0.65f}, pf[3] = {0.4f, 0.8f, 1.f};
            P.lift = lf[i]; P.jaw = jw[i]; P.puff = pf[i]; P.amp = 0.8f;
            break;
        }
        default: break;
    }
    return P;
}

#include "animals/sprites_boss_gator.hpp"

// ================================================================= seals
inline void paintSealSide(Cv& cv, const QuadSpec& s, const CPose& P) {
    constexpr float PI = 3.14159265f;
    const float ground = (float)s.H - 2.f, cx = s.cx;
    const float bw = s.bw * P.stretch, cy = ground - s.bh / 2.f + 0.3f + P.squash * 2.4f - P.air;
    const float x0 = cx - s.bw / 2.f;
    // the rear flippers, together at the tail end, flat on the ice (raised when it runs)
    cv.ell(x0 - 0.8f, ground - 1.2f - P.air * 0.6f, 2.8f, 1.1f, s.dark);
    cv.ell(x0 - 1.2f, ground - 0.2f - P.air * 0.4f, 2.6f, 0.9f, s.dark);
    float chestX = x0 + bw, chestY = cy;
    const int N = 22;
    for (int i = 0; i < N; i++) {
        const float t = i / (float)(N - 1);
        const float x = x0 + t * bw;
        const float r = (s.bh / 2.f - P.squash * 1.6f) * (0.5f + 0.5f * sinf(PI * std::min(1.f, 0.1f + t * 0.85f))) * (1.f + 0.06f * P.breath);
        float y = cy + (P.legs > 0.f ? P.amp * 0.9f * sinf(t * PI * 2.f - P.ph) : 0.f) - (s.bh / 2.f - r) * 0.2f - P.lift * 0.35f * t * t;
        y = std::min(y, ground - r * 0.9f);
        cv.ell(x, y, r + 0.25f, r, s.body);
        if (i == N - 1) chestX = x, chestY = y;
    }
    cv.ell(cx + 0.5f, cy - s.bh * 0.26f, s.bw / 2.f - 3.5f, 1.8f, s.light);   // the paler back
    cv.ell(cx - 0.5f, cy + s.bh * 0.30f, s.bw / 2.f - 3.5f, 1.4f, s.belly);   // the belly
    static const int SP[7][2] = {{-5, -2}, {-3, -4}, {0, -3}, {3, -4}, {5, -2}, {-1, -1}, {2, 0}};
    for (const auto& q : SP) cv.set(cx + q[0], cy + q[1], s.dark);              // dark spots along the back
    // the front flipper: pushing along in the walk, waving when it is raised
    const float fsx = chestX - 4.f, fsy = ground - 1.6f;
    const float ang = P.rattleUp > 0.05f ? -0.5f - P.rattleUp * 1.5f : 0.35f + 0.5f * sinf(P.ph) * (P.legs > 0.f ? 1.f : 0.f);
    cvLimb(cv, fsx, fsy, fsx + cosf(ang) * 3.6f, fsy + sinf(ang) * 3.2f, 1.2f, 0.8f, s.dark);
    // the head, held up on the chest; a muzzle with whiskers, a dark nose, a big dark eye
    float hx = chestX + 0.9f + P.ext - P.pull, hy = chestY - s.bh * 0.3f - 1.2f - P.lift;
    hy = std::min(hy, ground - s.hr * 0.9f - 0.4f);
    for (float k = 0.f; k <= 1.001f; k += 0.25f) cv.ell(chestX + (hx - 1.4f - chestX) * k, chestY + (hy + 0.6f - chestY) * k, s.hr * 0.95f, s.hr * 0.9f, s.body);  // the neck
    const float dn = P.jaw * 1.5f;
    if (P.jaw > 0.12f) {
        cv.ell(hx + 1.4f, hy + 1.7f + dn, s.hr * 0.7f, 0.9f, s.body);             // the lower jaw dropping
        cv.ell(hx + 1.7f, hy + 1.1f + dn * 0.55f, s.hr * 0.6f, 0.5f + P.jaw * 0.7f, LIZARD_PINK);
    }
    cv.ell(hx, hy, s.hr, s.hr * 0.92f, s.body);                                  // the head
    cv.ell(hx + 1.7f, hy + 0.9f, s.hr * 0.66f, s.hr * 0.5f, s.light);            // the muzzle
    cv.set(hx + 1.7f + s.hr * 0.6f, hy + 0.4f, s.snout);                         // the nose
    cv.set(hx + 1.6f + s.hr * 0.6f, hy + 0.4f, s.snout);
    const u32 wh = s.belly;
    cv.set(hx + 2.8f, hy + 1.6f, wh); cv.set(hx + 3.8f, hy + 1.9f, wh); cv.set(hx + 2.8f, hy + 2.5f, wh);  // whiskers
    const float ex = hx + 0.6f, ey = hy - 0.6f;
    if (P.dead) {
        const u32 x = HEX(0x15171c);
        cv.set(ex - 1, ey - 1, x); cv.set(ex + 1, ey - 1, x); cv.set(ex, ey, x); cv.set(ex - 1, ey + 1, x); cv.set(ex + 1, ey + 1, x);
    } else if (P.blink > 0.5f) {
        cv.set(ex - 1, ey, s.eye); cv.set(ex, ey, s.eye); cv.set(ex + 1, ey, s.eye);
    } else {
        cv.set(ex, ey, s.eye); cv.set(ex, ey + 1, s.eye); cv.set(ex + 1, ey, s.eye); cv.set(ex + 1, ey + 1, s.eye);
        cv.set(ex, ey, HEX(0xdfe6ee));  // the glint
    }
}

inline CPose sealPose(int st, int i) {
    constexpr float TAU = 6.2831853f;
    CPose P;
    P.legs = 0.f; P.amp = 1.f;
    switch (st) {
        case AN_IDLE: {  // breathing, the head turning, a blink, a wave of the flipper
            static const float lf[6] = {1.2f, 1.2f, 1.8f, 1.2f, 0.7f, 1.2f}, ex[6] = {0.f, 0.6f, 0.f, -0.6f, 0.f, 0.f}, br[6] = {0.f, 0.5f, 1.f, 0.5f, 0.f, 0.3f}, bl[6] = {0, 0, 0, 1, 0, 0},
                               ru[6] = {0.f, 0.f, 0.f, 0.f, 1.f, 0.6f};
            P.lift = lf[i]; P.ext = ex[i]; P.breath = br[i]; P.blink = bl[i]; P.rattleUp = ru[i];
            break;
        }
        case AN_WALK: P.ph = i * TAU / 6.f; P.legs = 1.f; P.amp = 0.9f; P.lift = 1.2f; break;
        case AN_RUN: {
            static const float air[5] = {0.f, 0.9f, 0.f, 0.9f, 0.3f};
            P.ph = i * TAU / 5.f; P.legs = 1.f; P.amp = 1.5f; P.stretch = 1.1f; P.lift = 1.8f; P.air = air[i];
            break;
        }
        case AN_ATTACK: {  // rears back, lunges with the mouth open, snaps, settles
            static const float lf[5] = {3.2f, 2.2f, 0.8f, 1.2f, 1.8f}, ex[5] = {-1.f, 2.5f, 5.f, 3.5f, 1.f}, jw[5] = {0.3f, 0.9f, 1.f, 0.2f, 0.f};
            P.lift = lf[i]; P.ext = ex[i]; P.jaw = jw[i]; P.amp = 0.5f;
            break;
        }
        case AN_HURT: {
            static const float lf[4] = {3.f, 2.f, 1.4f, 1.2f}, sq[4] = {0.2f, 0.15f, 0.05f, 0.f};
            P.lift = lf[i]; P.squash = sq[i]; P.jaw = i < 2 ? 0.5f : 0.f; P.blink = i < 3 ? 1.f : 0.f; P.amp = 1.5f; P.ph = 1.f + i;
            break;
        }
        case AN_DEATH: {
            static const float tilt[6] = {0.f, 55.f, 110.f, 180.f, 180.f, 180.f}, drop[6] = {0.f, 0.f, 0.f, 1.6f, 0.f, 0.f}, lf[6] = {3.f, 1.5f, 0.8f, 0.f, 0.f, 0.f};
            P.tilt = tilt[i]; P.drop = drop[i]; P.lift = lf[i]; P.blink = i < 3 ? 1.f : 0.f; P.dead = i >= 3; P.jaw = i < 2 ? 0.4f : 0.f; P.rattleUp = i >= 3 ? 0.8f : 0.f;
            break;
        }
        case AN_EAT: {  // the head down to the ice, the jaws working
            static const float lf[4] = {0.6f, -1.4f, -1.4f, -1.4f}, jw[4] = {0.f, 0.5f, 0.9f, 0.3f};
            P.lift = lf[i]; P.jaw = jw[i];
            break;
        }
        case AN_REST: {  // flat on the ice, the head laid down, the eyes shut
            static const float br[4] = {0.f, 1.f, 0.4f, 0.7f}, bl[4] = {1, 1, 1, 0};
            P.squash = 0.55f; P.lift = -1.6f; P.breath = br[i]; P.blink = bl[i];
            break;
        }
        case AN_ALERT: {  // the head high, a flipper up
            static const float lf[3] = {2.4f, 3.4f, 4.f}, jw[3] = {0.f, 0.2f, 0.4f}, ru[3] = {0.f, 0.5f, 0.5f};
            P.lift = lf[i]; P.jaw = jw[i]; P.rattleUp = ru[i];
            break;
        }
        default: break;
    }
    return P;
}

// ================================================================= the front and the back views
// Seen from the front (head towards the viewer, at the bottom of the picture) or the back: the body is a column, tail at the top for the front
// view. The same CPose drives it: a raised or lunging head is bigger and nearer, open jaws show as a mouth in the front view, a coil is a round pile.
inline Img scaleWidth(const Img& src, float f) {
    Img o(src.w, src.h);
    const float cx = src.w / 2.f;
    for (int y = 0; y < o.h; y++)
        for (int x = 0; x < o.w; x++) {
            const int sx = (int)floorf(cx + (x + 0.5f - cx) / f);
            const u32 c = src.get(sx, y);
            if (cA(c)) o.set(x, y, c);
        }
    return o;
}

inline Img paintCrawlerNS(int art, const QuadSpec& s0, const CPose& P, bool back) {
    constexpr float TAU = 6.2831853f;
    QuadSpec s = s0;
    if (P.tilt >= 150.f) {  // belly up: the pale underside shows
        std::swap(s.body, s.belly);
        s.light = s.belly;
    }
    const bool snake = art == ART_SNAKE, frog = art == ART_FROG, gator = art == ART_GATOR, seal = art == ART_SEAL, liz = art == ART_LIZARD;
    const int len = (frog || seal) ? 12 : (int)(s.W * (snake ? 0.8f : 0.9f));
    const int bwid = std::max(4, (int)(s.bh * (snake ? 0.9f : 1.5f)));
    const int padT = 18, padB = CV_NS_PADB;
    Img im(std::max(bwid + 20, 26), len + 8 + padT + padB);
    const float cx = im.w / 2.f, top = 3.f + padT, bot = (float)(im.h - 3 - padB);
    const float up = P.air + (P.squash > 0.f ? 0.f : 0.f);
    const float rk = (1.f - 0.22f * P.squash) * (1.f + 0.07f * P.breath);
    const u32 mouthIn = snake && s.tail != 9 ? HEX(0xf4efe4) : (gator ? GATOR_MOUTH : HEX(0xd95a6c));
    auto eyes = [&](float ex1, float ex2, float ey) {
        if (back) return;
        if (P.dead) {
            const u32 x = HEX(0x2a1a14);
            for (float ex : {ex1, ex2}) { im.set((int)ex - 1, (int)ey - 1, x); im.set((int)ex + 1, (int)ey - 1, x); im.set((int)ex, (int)ey, x); im.set((int)ex - 1, (int)ey + 1, x); im.set((int)ex + 1, (int)ey + 1, x); }
        } else if (P.blink > 0.5f) {
            im.set((int)ex1, (int)ey, s.dark); im.set((int)ex2, (int)ey, s.dark);
        } else {
            im.set((int)ex1, (int)ey, s.eye); im.set((int)ex2, (int)ey, s.eye);
        }
    };
    if (seal) {  // a round plump body, flippers at its sides, the head (or the tail flippers) at the near end
        const float yy = (back ? bot - 9 : top + 5) - up;
        im.ellipse(cx, yy + 4.5f, 6.2f * rk, 6.4f - P.squash * 1.6f, s.body);
        im.ellipse(cx, yy + 3.f, 4.2f, 2.4f, s.light);
        if (!back) {
            im.ellipse(cx, yy + 7.f, 3.8f, 3.0f, s.belly);
            const float hyy = yy + 1.8f - P.lift * 0.5f + P.ext * 0.4f;
            im.ellipse(cx, hyy, 4.2f + P.lift * 0.08f, 3.4f, s.body);                          // the head
            im.ellipse(cx, hyy + 1.4f, 2.4f, 1.6f, s.light);                                    // the muzzle
            if (P.jaw > 0.1f) im.ellipse(cx, hyy + 2.6f + P.jaw, 1.6f, 0.8f + P.jaw, mouthIn);  // the mouth
            im.set((int)cx, (int)(hyy + 0.6f), s.snout);                                        // the nose
            eyes(cx - 2.4f, cx + 1.8f, hyy - 1.6f);
            im.set((int)(cx - 3.f), (int)(hyy + 2.2f), s.belly);
            im.set((int)(cx + 2.f), (int)(hyy + 2.2f), s.belly);
            const float fy = yy + 7.5f - P.rattleUp * 3.f;
            im.ellipse(cx - 6.4f, fy, 1.5f, 2.4f, s.dark);                                      // front flippers
            im.ellipse(cx + 6.4f, fy, 1.5f, 2.4f, s.dark);
        } else {
            im.ellipse(cx, yy - 0.2f, 3.4f, 2.4f, s.body);                                      // the back of the head
            im.ellipse(cx - 1.8f, yy + 10.5f, 2.4f, 1.2f, s.dark);                              // the rear flippers
            im.ellipse(cx + 1.8f, yy + 10.5f, 2.4f, 1.2f, s.dark);
            for (int i = -2; i <= 2; i += 2) im.set((int)(cx + i), (int)(yy + 4 + (i & 2)), s.dark);
        }
    } else if (frog) {
        const float yy = (back ? bot - 5 : top + 6) - up - P.squash * -1.2f;
        const float spread = 5.5f + P.legs * 1.4f;
        im.ellipse(cx - spread, yy + (back ? -1.f : 4.f), 2.6f, 3.4f, s.dark);  // hind legs folded at the sides
        im.ellipse(cx + spread, yy + (back ? -1.f : 4.f), 2.6f, 3.4f, s.dark);
        im.ellipse(cx, yy + 2, 5.5f * rk, 5.0f - P.squash * 1.2f, s.body);
        im.ellipse(cx, yy + 4.5f, 3.6f, 2.8f, back ? s.body : s.belly);
        im.ellipse(cx, yy - 2.5f - P.lift * 0.4f, 4.2f, 3.0f, s.light);
        im.ellipse(cx - 2.8f, yy - 4.5f - P.lift * 0.4f, 1.8f, 1.8f, s.body);  // eye bumps
        im.ellipse(cx + 2.8f, yy - 4.5f - P.lift * 0.4f, 1.8f, 1.8f, s.body);
        if (!back) {
            eyes(cx - 3, cx + 2, yy - 5.f - P.lift * 0.4f);
            if (P.puff > 0.05f) im.ellipse(cx, yy + 0.5f + P.puff * 0.6f, 2.4f + P.puff * 1.8f, 1.6f + P.puff * 1.4f, s.belly);  // the vocal sac
            if (P.tongue > 0.05f) im.line((int)cx, (int)(yy - 0.2f), (int)cx, (int)(yy - 0.2f + 1 + P.tongue * 5), HEX(0xe56b7a));
        }
        im.ellipse(cx - 3.5f, yy + 7.5f, 1.8f, 1.2f, s.dark);                  // front feet
        im.ellipse(cx + 3.5f, yy + 7.5f, 1.8f, 1.2f, s.dark);
    } else if (snake && P.coil > 0.5f) {  // a coil seen from the front: a round pile, the head on top (or the back of the head)
        const float yb = bot - 2.f;
        const float sw = 1.f + 0.07f * P.breath;
        const float ys[3] = {yb - 3.f, yb - 6.5f, yb - 9.5f}, rxs[3] = {8.6f * sw, 7.f * sw, 5.2f * sw}, rys[3] = {3.4f, 3.1f, 2.7f};
        for (int k = 0; k < 3; k++) {
            im.ellipse(cx, ys[k] + 0.8f, rxs[k], rys[k], s.dark);
            im.ellipse(cx, ys[k], rxs[k], rys[k], s.body);
            im.ellipse(cx - 0.5f, ys[k] - rys[k] * 0.45f, rxs[k] * 0.7f, rys[k] * 0.35f, s.light);
            for (int a = 0; a < 5; a++) { im.set((int)(cx - rxs[k] * 0.7f + a * rxs[k] * 0.35f), (int)(ys[k] + rys[k] * 0.55f), s.dark); }
        }
        const float hy = ys[2] - 3.4f - P.lift * 0.6f;
        im.ellipse(cx, hy, 3.2f, 2.6f, s.body);
        im.ellipse(cx, hy - 0.8f, 2.2f, 1.1f, s.light);
        if (!back) {
            eyes(cx - 1.8f, cx + 1.8f, hy - 0.6f);
            if (P.jaw > 0.1f) { im.ellipse(cx, hy + 1.7f, 1.8f, 0.7f + P.jaw, mouthIn); }
            if (P.tongue > 0.05f) im.line((int)cx, (int)(hy + 2.5f), (int)cx, (int)(hy + 3.5f + P.tongue * 2.f), SNAKE_PINK);
        }
        if (s.tail == 9 && P.rattleUp > 0.05f) {  // the raised rattle beside the head, shaking
            const float rx = cx + (back ? 4.f : -5.f) + (P.shake >= 0.f ? sinf(P.shake * 3.f) * 0.9f : 0.f);
            for (int k = 0; k < 4; k++) im.ellipse(rx, ys[1] - 1.f - k * 2.2f, 1.1f, 1.4f, k % 2 ? HEX(0xe8dcc0) : HEX(0xb8aa88));
        }
    } else {
        // tail and body: a tapering chain of discs, light on the back and belly colour at the edges
        const int segs = std::max(8, len);
        auto sx = [&](float t) { return cx + (snake ? sinf(t * 9.f + P.ph) * 2.4f * P.amp : sinf(t * 7.f + P.ph) * 0.9f * P.amp); };
        auto yAt = [&](float t) { return (back ? bot - t * (bot - top) : top + t * (bot - top)) - up; };  // t 1 = head end
        for (int i = 0; i < segs; i++) {
            const float t = i / (float)(segs - 1);
            const float w = (snake ? 0.55f + 0.45f * sinf(std::min(1.f, t * 1.4f) * 1.5708f) : (t < 0.45f ? 0.25f + t * 1.1f : 1.f)) * bwid * 0.5f * rk;
            const float x = sx(t), y = yAt(t);
            im.ellipse(x, y, std::max(1.2f, w), 1.7f, s.body);
            if (w > 2.2f) im.ellipse(x, y, std::max(0.8f, w * 0.5f), 1.2f, s.light);
            if (i % 3 == 0 && w > 2.f) im.set((int)x, (int)y, s.dark);
        }
        if (!snake) {  // four splayed legs, alternating with the walk
            for (int k = 0; k < 2; k++)
                for (int sd = -1; sd <= 1; sd += 2) {
                    const float t = k == 0 ? 0.78f : 0.42f, phi = P.ph + k * TAU / 2.f + (sd > 0 ? TAU / 2.f : 0.f);
                    const float y = yAt(t) + (P.legs > 0.f ? sinf(phi) * 1.3f * std::min(1.5f, P.legs) : 0.f);
                    const float x = sx(t) + sd * (bwid * 0.5f + 2.2f);
                    im.line((int)(sx(t) + sd * bwid * 0.35f), (int)yAt(t), (int)x, (int)y, s.dark);
                    im.set((int)x + sd, (int)y, s.dark);
                }
        }
        // head: bigger and nearer when raised or lunging
        const float lean = (back ? -1.f : 1.f);
        const float near = P.lift * 0.14f + std::max(0.f, P.ext) * 0.13f;
        const float hy = yAt(1.f) - P.lift * 0.45f * (back ? 1.f : 0.f) + lean * (std::max(0.f, P.ext) * 0.5f - P.pull * 0.3f) - (back ? P.lift * 0.2f : -P.lift * 0.1f);
        float hr = snake ? s.hr * 1.2f : s.hr * (gator ? 1.3f : 1.1f);
        hr += near;
        const float hdir = back ? -1.f : 1.f;
        im.ellipse(sx(1.f), hy + hdir * 0.8f, hr, hr * (gator ? 1.5f : 1.1f), s.body);
        im.ellipse(sx(1.f), hy + hdir * 0.4f, hr * 0.6f, hr * 0.5f, s.light);
        if (!back) {
            const float ex = hr * 0.55f;
            eyes(sx(1.f) - ex, sx(1.f) + ex, hy - 1.f);
            if (P.jaw > 0.1f) {  // the open mouth, seen head on: a dark pink gape with teeth or fangs along it
                im.ellipse(sx(1.f), hy + hr * 0.9f, hr * 0.75f, 0.8f + P.jaw * (gator ? 2.6f : 1.8f), mouthIn);
                if (gator || snake) { im.set((int)(sx(1.f) - hr * 0.6f), (int)(hy + hr * 0.5f), TEETH); im.set((int)(sx(1.f) + hr * 0.6f), (int)(hy + hr * 0.5f), TEETH); }
            }
            if (snake && P.tongue > 0.05f && !(frog)) im.line((int)sx(1.f), (int)(hy + hr), (int)sx(1.f), (int)(hy + hr + 1 + P.tongue * 2), SNAKE_PINK);
            if (liz && P.tongue > 0.05f) im.line((int)sx(1.f), (int)(hy + hr), (int)sx(1.f), (int)(hy + hr + 1 + P.tongue * 3), LIZARD_PINK);
            if (liz && P.puff > 0.05f) im.ellipse(sx(1.f), hy + hr + 1.2f, 1.2f + P.puff * 1.4f, 1.f + P.puff * 1.2f, DEWLAP);
            if (gator) im.rect((int)(sx(1.f) - 1), (int)(hy + hr * 1.2f), 2, 1, s.dark);  // nostrils
        }
        if (snake && !back && s.tail == 9) im.rect((int)(sx(0.f) - 1), (int)yAt(0.f) - 2, 2, 3, s.dark);  // rattle
        if (snake && back && s.tail == 9) im.rect((int)(sx(0.f) - 1), (int)yAt(0.f) + 1, 2, 3, s.dark);
    }
    if (P.tilt > 0.f && P.tilt < 150.f) im = scaleWidth(im, std::max(0.3f, cosf(P.tilt * 3.14159f / 180.f) * 0.7f + 0.3f));  // turning over: it narrows
    return im;
}

// ---------------------------------------------------------------- one picture of a crawler
// view: 0 S (towards the viewer), 1 E, 2 N (away), 3 W. The side views are drawn by the species' painter; the front and back are still the older
// pictures (drawCrawlerNS) until their painters are written.
inline CArt paintCrawlerArt(int kind, const QuadSpec& s, int view, int st, int pose) {
    const int art = ANIMAL[kind].art;
    CArt out;
    CPose P;
    switch (art) {
        case ART_SNAKE: P = snakePose(st, pose, s.tail == 9); break;
        case ART_LIZARD: P = lizardPose(st, pose); break;
        case ART_FROG: P = frogPose(st, pose); break;
        case ART_GATOR: P = gatorPose(st, pose); break;
        case ART_SEAL: P = sealPose(st, pose); break;
        default: break;
    }
    if (view == 1 || view == 3) {
        Cv cv = newCanvas(s);
        switch (art) {
            case ART_SNAKE: paintSnakeSide(cv, s, P, s.tail == 9); break;
            case ART_LIZARD: paintLizardSide(cv, s, P); break;
            case ART_FROG:
#ifndef WW_CLASSIC_ANIMALS
                swc::paintFrogSide2(cv, s, P);
#else
                paintFrogSide(cv, s, P);
#endif
                break;
            case ART_GATOR: if (s.bossArt) bg::paintBossGatorSide(cv, s, P); else paintGatorSide(cv, s, P); break;
            case ART_SEAL: paintSealSide(cv, s, P); break;
            default: {  // (no painter: the old walk picture)
                Img old = paintAnimal(kind, s, st == AN_WALK || st == AN_RUN ? pose & 3 : 0, st == AN_DEATH && pose >= 3);
                cv.im.blit(old, (int)cv.ox, (int)cv.oy);
            }
        }
        const int ground = (int)cv.oy + s.H - 2;
        Img im = cv.im;
#ifndef WW_CLASSIC_ANIMALS
        if (art == ART_FROG || (art == ART_SNAKE && s.tail != 9)) swc::tubeShade(im, s.body, s.light, s.belly, s.dark);
#endif
        if (P.tilt > 0.f) im = rollImg(im, P.tilt, ground);
        if (P.drop != 0.f) {
            Img o(im.w, im.h);
            for (int y = 0; y < im.h; y++)
                for (int x = 0; x < im.w; x++) {
                    const u32 c = im.get(x, y);
                    if (cA(c)) o.set(x, y - (int)roundf(P.drop), c);
                }
            im = o;
        }
        shrinkAbout(im, crawlerShrink(kind), s.cx + cv.ox, (float)ground + 1.f);
        im.outline(OUT);
        out.ax = (int)(s.cx + cv.ox);
        out.ay = ground;
        if (view == 3) {
            im = im.flippedH();
            out.ax = im.w - 1 - out.ax;
        }
        out.im = std::move(im);
        return out;
    }
    // front and back
    Img im = (art == ART_GATOR && s.bossArt) ? bg::paintBossGatorNS(s, P, view == 2) : paintCrawlerNS(art, s, P, view == 2);
#ifndef WW_CLASSIC_ANIMALS
    if (art == ART_FROG || (art == ART_SNAKE && s.tail != 9)) swc::tubeShade(im, s.body, s.light, s.belly, s.dark);
#endif
    int ground = im.h - 2 - CV_NS_PADB;  // (the picture's feet: the canvas keeps room below them)
    out.ax = im.w / 2;
    out.ay = ground;
    if (P.tilt >= 150.f) im = restOnGround(im, ground);
    if (P.drop != 0.f) {
        Img o(im.w, im.h);
        for (int y = 0; y < im.h; y++)
            for (int x = 0; x < im.w; x++) {
                const u32 c = im.get(x, y);
                if (cA(c)) o.set(x, y - (int)roundf(P.drop), c);
            }
        im = o;
    }
    shrinkAbout(im, crawlerShrink(kind), im.w * 0.5f, (float)ground + 1.f);
    im.outline(OUT);
    out.im = std::move(im);
    return out;
}

// ---------------------------------------------------------------- the banks
// One form / rarity tier of a crawler: every view, state and pose, drawn and uploaded as sprites.
template <class RendererT>
inline void buildCrawlerCombo(RendererT* r, CrawlerBank& B, int kind, int form, int tier) {
    const AnimalClips* C = crawlerClips(kind);
    if (!C) return;
    const QuadSpec sp = fauSpec(kind, form, tier);
    const int combo = form + 2 * tier;
    for (int v = 0; v < CV_VIEWS; v++)
        for (int st = 0; st < AN_COUNT; st++)
            for (int i = 0; i < C->poses[st] && i < AN_MAXF; i++) {
                CArt a = paintCrawlerArt(kind, sp, v, st, i);
#ifndef WW_CLASSIC_ANIMALS
                if (swampBeast(kind)) foldShadeNoise(a.im, OUT);
#endif
                richenActor(a.im, OUT);
                styleActor(a.im, OUT, sp.bossArt ? 0 : 1);  // animals get a warm-white rim; the boss a dark contour like its reference painting
                B.s[combo][v][st][i] = makeSpr(r, a.im, a.ax, a.ay, true);
            }
    B.built[combo] = true;
}

template <class AssetsT>
inline void ensureCrawlerBank(SDL_Renderer* r, AssetsT& a, int kind, int form, int tier) {
    if (a.crawl[kind] && !a.crawl[kind]->built[form + 2 * tier]) buildCrawlerCombo(r, *a.crawl[kind], kind, form, tier);
}

// Start-up: the common rarity of every form of every crawler; the rarer tiers are drawn when the first one spawns (as for the rig species).
template <class AssetsT>
inline void buildCrawlerAnimals(SDL_Renderer* r, AssetsT& a) {
    for (int kind : CRAWLER_KINDS) {
        auto bank = std::make_shared<CrawlerBank>();
        for (int form = 0; form < ANIMAL[kind].forms; form++) buildCrawlerCombo(r, *bank, kind, form, 0);
        a.crawl[kind] = bank;
    }
}

template <class AssetsT>
inline void buildCrawlerAnimalsAllTiers(SDL_Renderer* r, AssetsT& a) {
    for (int kind : CRAWLER_KINDS)
        for (int form = 0; form < ANIMAL[kind].forms; form++)
            for (int tier = 0; tier < TR_COUNT; tier++) ensureCrawlerBank(r, a, kind, form, tier);
}
