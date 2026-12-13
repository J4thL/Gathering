// sprites_walk.hpp - the strolling townsfolk: a proper four-frame walk cycle seen from the front, the back and the side.
//
// The old villagers had one view (front, mirrored for left and right) and a 2-frame bob: walking up or down the street looked like shuffling sideways.
// Now every person has three views x four frames:
//   view 0 front (walking down the screen), 1 back (walking up), 2 side (facing right; the game mirrors it for left)
//   (frame 4 stands still) frame 0 and 2: the contact poses (one leg forward, the opposite arm forward, body a pixel low); frame 1 and 3: the passing poses (legs together,
//   the body a pixel high, one foot lifted); the arms swing against the legs.
// Same 18 x 26 canvas and look palette (NpcLook) as mkPerson, so they sit in the street with the shopkeepers.
#pragma once
#include "buildings/sprites_interior.hpp"

constexpr int WALK_VIEWS = 3, WALK_FRAMES = 5;   // frames 0..3 walk, 4 stands

inline Img mkWalker(const NpcLook& L, bool dress, int view, int frame) {
    Img im(18, 26);
    const u32 eye = HEX(0x2a1c1c), shoe = HEX(0x2e2118), shoeL = HEX(0x4a382a);
    const int f = frame >= 4 ? 4 : (frame & 3);   // 4: standing, feet together
    const int s = f == 0 ? 1 : (f == 2 ? -1 : 0);   // +1: the right leg (the viewer's right) is forward
    const int up = f & 1;                          // the body rises a pixel on the passing frames
    const u32 topL = shadeC(L.top, 1.18f), hairL = shadeC(L.hair, 1.25f), hairD = shadeC(L.hair, 0.78f);

    if (view == 2) {  // ---------------------------------------------------------------- side, facing right
        const int nearOff = s * 2, farOff = -s * 2;                     // how far each foot is ahead of the hip
        const int nearLift = (f == 1) ? 1 : 0, farLift = (f == 3) ? 1 : 0;   // the leg swinging through is lifted
        auto leg = [&](int off, int lift, u32 col, u32 sh) {
            for (int y = 19 - up; y <= 22 - lift; y++) {
                const int x = 7 + (int)std::lround((float)off * (float)(y - 18) / 5.f);
                im.rect(x, y, 3, 1, col);
            }
            const int fx = 7 + off;
            im.rect(fx + 0, 23 - lift, 4, 1, sh);   // the shoe points forward
        };
        // the far arm and leg first (behind the body), a shade darker
        if (dress) {
            for (int y = 15 - up; y <= 22; y++) {
                const int w = 4 + (y - 15 + up) / 2;
                const int sway = y > 19 ? s : 0;
                im.rect(9 - w + sway, y, w * 2, 1, y > 21 ? L.topD : (y > 19 ? shadeC(L.top, 0.92f) : L.top));
            }
            im.rect(7 + farOff, 23 - farLift, 3, 1, shoe);
            im.rect(8 + nearOff, 23 - nearLift, 4, 1, shoeL);
        } else {
            leg(farOff, farLift, shadeC(L.bottom, 0.8f), shoe);
        }
        const int armFar = s * 2;   // far arm swings with the near leg (against the far leg)
        for (int i = 0; i < 6; i++) im.rect(8 + (int)std::lround((float)armFar * (float)i / 5.f), 12 - up + i, 2, 1, shadeC(L.top, 0.78f));
        im.set(8 + armFar, 17 - up, shadeC(L.skin, 0.85f));
        // torso
        im.rect(6, 11 - up, 7, 9, L.top);
        im.rect(6, 11 - up, 7, 1, topL);
        im.rect(6, 19 - up, 7, 1, L.topD);
        im.rect(12, 12 - up, 1, 7, shadeC(L.top, 0.86f));   // the shaded chest edge
        if (!dress) leg(nearOff, nearLift, L.bottom, shoe);
        // accessories on the body
        if (L.accessory == 1) im.rect(10, 13 - up, 3, 8, L.accent);
        else if (L.accessory == 3) { im.rect(6, 17 - up, 7, 1, HEX(0x8a5c34)); im.rect(10, 14 - up, 1, 4, HEX(0xc8ced8)); }
        else if (L.accessory == 4) { im.rect(6, 17 - up, 7, 1, HEX(0x6a4424)); for (int i = 0; i < 6; i++) im.set(7 + i, 11 - up + i, HEX(0x6a4424)); }
        // the near arm in front
        const int armNear = -s * 2;
        for (int i = 0; i < 6; i++) im.rect(8 + (int)std::lround((float)armNear * (float)i / 5.f), 12 - up + i, 2, 1, i == 0 ? topL : L.top);
        im.set(8 + armNear, 17 - up, L.skin);
        im.set(9 + armNear, 17 - up, L.skin);
        // head, in profile
        im.ellipse(9, 8 - up, 3.5f, 3.4f, L.skin);
        im.set(11, 8 - up, eye);
        im.set(13, 9 - up, shadeC(L.skin, 0.88f));   // the nose
        if (L.beard) { im.rect(9, 10 - up, 4, 2, L.hair); im.rect(10, 12 - up, 2, 1, L.hair); im.set(12, 9 - up, L.hair); }
        else im.set(12, 10 - up, shadeC(L.skin, 0.78f));
        switch (L.hairStyle) {
            case 0: im.ellipse(8, 5 - up, 4, 2.6f, L.hair); im.rect(5, 6 - up, 2, 3, L.hair); break;
            case 1: im.ellipse(8, 5 - up, 4.2f, 3.0f, L.hair); im.rect(5, 6 - up, 3, 10, L.hair); im.rect(5, 6 - up, 1, 10, hairL); break;
            case 2: im.ellipse(8, 5 - up, 4, 2.6f, L.hair); im.rect(5, 6 - up, 2, 3, L.hair); im.ellipse(5.5f, 3 - up, 2.2f, 2.2f, L.hair); break;
            case 3: im.rect(6, 5 - up, 7, 1, HEX(0x6a4424)); break;
            case 4: im.rect(5, 4 - up, 7, 2, L.accent); im.ellipse(8, 4 - up, 3.6f, 2.8f, L.top); im.rect(10, 5 - up, 6, 1, L.topD); im.rect(5, 6 - up, 2, 2, L.hair); break;
        }
        if (L.accessory == 2) { const u32 fc[3] = {HEX(0xf4f0ea), HEX(0xf2c94c), HEX(0xe8584f)}; for (int i = 0; i < 3; i++) { im.set(5 + i * 3, 3 - up, fc[i]); im.set(5 + i * 3, 4 - up, HEX(0x3f8a42)); } }
        else if (L.accessory == 4) { im.rect(6, 3 - up, 5, 2, HEX(0x6a6a78)); im.set(9, 3 - up, HEX(0xbfe0ea)); }
        im.outline(OUT);
        return im;
    }

    // ---------------------------------------------------------------- front (0) and back (1)
    const bool back = view == 1;
    const int rDrop = s, lDrop = -s;               // the forward leg is a pixel lower, the back one a pixel higher
    const int rLift = (f == 1) ? 1 : 0, lLift = (f == 3) ? 1 : 0;
    if (dress) {
        for (int y = 15 - up; y <= 23; y++) {
            const int hw = 4 + (y - 15 + up) / 2;
            const int swing = y > 20 ? s : 0;       // the hem kicks out with the forward foot
            im.rect(9 - hw + (swing > 0 ? 0 : swing), y, hw * 2 + (swing > 0 ? swing : 0), 1, y > 21 ? L.topD : (y > 19 ? shadeC(L.top, 0.94f) : L.top));
        }
        im.rect(6, 23 + lDrop - lLift, 2, 1, shoe);
        im.rect(10, 23 + rDrop - rLift, 2, 1, shoe);
    } else {
        im.rect(5, 19 - up, 3, 4 + lDrop - lLift + up, L.bottom);
        im.rect(10, 19 - up, 3, 4 + rDrop - rLift + up, L.bottom);
        im.rect(5, 23 + lDrop - lLift, 3, 1, shoe);
        im.rect(10, 23 + rDrop - rLift, 3, 1, shoe);
        im.rect(5, 19 - up, 1, 3, shadeC(L.bottom, 1.2f));
        im.rect(10, 19 - up, 1, 3, shadeC(L.bottom, 1.2f));
    }
    // torso
    im.rect(4, 11 - up, 10, 9, L.top);
    im.rect(4, 11 - up, 10, 1, topL);
    im.rect(4, 19 - up, 10, 1, L.topD);
    im.rect(13, 12 - up, 1, 7, shadeC(L.top, 0.88f));
    // arms swing against the legs: the arm on the side of the forward leg is back (a pixel high and short), the other forward (low and long)
    const int lArm = s, rArm = -s;   // + = forward = lower
    im.rect(2, 12 - up, 2, 5 + lArm, L.top);
    im.rect(14, 12 - up, 2, 5 + rArm, L.top);
    im.rect(2, 12 - up, 2, 1, topL);
    im.rect(14, 12 - up, 2, 1, topL);
    for (int x : {2, 3}) im.set(x, 17 - up + lArm, L.skin);
    for (int x : {14, 15}) im.set(x, 17 - up + rArm, L.skin);
    // accessories on the body
    if (L.accessory == 1) {
        if (!back) { im.rect(6, 13 - up, 6, 8, L.accent); im.rect(6, 13 - up, 6, 1, shadeC(L.accent, 0.85f)); }
        else { im.rect(4, 16 - up, 10, 1, shadeC(L.accent, 0.9f)); im.set(8, 17 - up, L.accent); im.set(10, 17 - up, L.accent); im.set(9, 18 - up, L.accent); im.set(9, 19 - up, shadeC(L.accent, 0.8f)); }   // the apron's bow
    } else if (L.accessory == 3) {
        im.rect(4, 17 - up, 10, 1, HEX(0x8a5c34));
        if (!back) { im.rect(12, 14 - up, 1, 4, HEX(0xc8ced8)); im.rect(13, 14 - up, 1, 3, HEX(0xc8ced8)); im.set(12, 18 - up, HEX(0xe8584f)); }
    } else if (L.accessory == 4) {
        im.rect(4, 17 - up, 10, 1, HEX(0x6a4424));
        im.rect(6, 11 - up, 1, 6, HEX(0x6a4424));
        im.rect(11, 11 - up, 1, 6, HEX(0x6a4424));
    }
    // head
    if (!back) {
        im.ellipse(9, 8 - up, 3.6f, 3.4f, L.skin);
        im.set(7, 8 - up, eye);
        im.set(11, 8 - up, eye);
        if (L.beard) { im.rect(6, 10 - up, 7, 2, L.hair); im.rect(7, 12 - up, 5, 1, L.hair); }
        else im.rect(8, 10 - up, 3, 1, shadeC(L.skin, 0.8f));
    } else {
        im.ellipse(9, 8 - up, 3.6f, 3.4f, L.skin);
        if (L.hairStyle != 3) im.ellipse(9, 7.5f - up, 3.9f, 3.5f, L.hair);   // the back of the head is all hair
        else { im.rect(8, 10 - up, 3, 1, shadeC(L.skin, 0.88f)); }              // (the bald man: the neck)
        if (L.hairStyle != 3) im.rect(7, 11 - up, 5, 1, hairD);
        if (L.hairStyle != 3) for (int x = 6; x < 12; x += 2) im.set(x, 6 - up, hairL);
    }
    switch (L.hairStyle) {
        case 0: if (!back) im.ellipse(9, 5 - up, 4, 2.6f, L.hair); break;
        case 1:
            if (!back) { im.ellipse(9, 5 - up, 4.4f, 3.2f, L.hair); im.rect(4, 6 - up, 2, 9, L.hair); im.rect(12, 6 - up, 2, 9, L.hair); im.rect(4, 6 - up, 1, 9, hairL); }
            else {   // long hair down the back, over the shoulders
                im.ellipse(9, 5 - up, 4.4f, 3.2f, L.hair);
                im.rect(5, 6 - up, 8, 10, L.hair);
                im.rect(5, 6 - up, 1, 10, hairL);
                im.rect(12, 8 - up, 1, 8, hairD);
                im.rect(7, 15 - up, 4, 1, hairD);
            }
            break;
        case 2: if (!back) im.ellipse(9, 5 - up, 4, 2.6f, L.hair); im.ellipse(9, 2 - up, 2.2f, 2.2f, L.hair); break;
        case 3: if (!back) im.rect(5, 5 - up, 8, 1, HEX(0x6a4424)); else im.rect(5, 6 - up, 8, 1, HEX(0x6a4424)); break;
        case 4:
            im.rect(4, 4 - up, 10, 2, L.accent);
            im.ellipse(9, 4 - up, 4, 2.8f, L.top);
            im.rect(4, 5 - up, 12, 1, L.topD);
            if (back) { im.rect(5, 6 - up, 8, 1, L.topD); im.rect(7, 6 - up, 4, 1, L.hair); }
            break;
    }
    if (L.accessory == 2) {
        const u32 fc[4] = {HEX(0xf4f0ea), HEX(0xf2c94c), HEX(0xe8584f), HEX(0xa070e0)};
        for (int i = 0; i < 4; i++) { im.set(5 + i * 3, 3 - up, fc[i]); im.set(5 + i * 3, 4 - up, HEX(0x3f8a42)); }
    } else if (L.accessory == 4) {
        if (!back) { im.rect(6, 3 - up, 6, 2, HEX(0x6a6a78)); im.set(7, 3 - up, HEX(0xbfe0ea)); im.set(10, 3 - up, HEX(0xbfe0ea)); }
        else im.rect(5, 4 - up, 8, 1, HEX(0x6a6a78));
    }
    im.outline(OUT);
    return im;
}
inline Img mkVillagerWalk(int v, int view, int frame) { return mkWalker(villagerLook(v), v % 5 == 3, view, frame); }
