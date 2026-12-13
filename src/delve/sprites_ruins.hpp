// sprites_ruins.hpp - the art of the Endless Depths: the sunken ruins and tombs under the desert, drawn in code like everything else.
// The same top-down pseudo-3D shading as sprites_delve.hpp (light from the top-left, lit faces, shaded undersides, a one pixel dark contour),
// in sandstone: golden for the upper tiers (palette 0, "ruin") and a deeper red-brown for the lower ones (palette 1, "tomb").
// (included by sprites_delve.hpp inside namespace dart; it needs Img, HEX, mixc, shadeC, OUT, nz, nzf from there and from core/data.hpp)
#pragma once

struct SandPal {
    u32 L, M, D, DD;                // the stone ramp: lit, middle, shade, deep shade
    u32 floorA, floorB, floorC;     // flagstone noise, dark to light
    u32 seam, seamLit;              // joints between stones
    u32 gold, gold2, turq;          // trim: gold (lit, shaded) and turquoise
    u32 fireHi, fireMid, fireLo;    // flame
    u32 cloth, cloth2, clothDk;     // carpet and banners: cloth, its lit stitch, its shadow
    u32 sand;                       // drifted sand
};

inline SandPal sandPal(int p) {
    if (p == 0)  // the sunken ruins: sun-bleached golden sandstone
        return {HEX(0xf2dca2), HEX(0xd2b27a), HEX(0xa07c4c), HEX(0x6a4c2c), HEX(0xc2a068), HEX(0xcdab72), HEX(0xd8b87e), HEX(0x8a6a40), HEX(0xecd8a0),
                HEX(0xf0c850), HEX(0xb08a28), HEX(0x38b8a8), HEX(0xfff0b0), HEX(0xffb040), HEX(0xe05a20), HEX(0x9a2e26), HEX(0xc04a38), HEX(0x5e1a16), HEX(0xe8d49a)};
    // the tombs: dark red-brown stone, lapis cloth
    return {HEX(0xcf966c), HEX(0xa06c46), HEX(0x6e4430), HEX(0x3a2218), HEX(0x8a5c40), HEX(0x946446), HEX(0x9e6c4e), HEX(0x4a2c1e), HEX(0xc08a60),
            HEX(0xe0b440), HEX(0xa07e20), HEX(0x4ac0c8), HEX(0xffe8a0), HEX(0xff9a30), HEX(0xd04a18), HEX(0x2c3e94), HEX(0x4862c8), HEX(0x16204e), HEX(0xcaa878)};
}

// ------------------------------------------------------------------ tiles (16 x 16)
inline Img sandFloor(int v, const SandPal& P) {  // flagstones with sand drifting into the seams
    Img im(16, 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float n = nzf(x + v * 13, y, 151) * 0.65f + nzf(x / 2 + v * 5, y / 2, 157) * 0.35f;
            im.set(x, y, n < 0.3f ? P.floorA : n < 0.75f ? P.floorB : P.floorC);
        }
    im.rect(0, 0, 16, 1, P.seamLit);
    im.rect(0, 0, 1, 16, mixc(P.seamLit, P.floorB, 0.45f));
    im.rect(0, 15, 16, 1, P.seam);
    im.rect(15, 0, 1, 16, P.seam);
    if (v == 1) { im.line(3, 4, 7, 8, P.seam); im.line(7, 8, 6, 12, P.seam); }       // a crack
    if (v == 2) for (int i = 0; i < 7; i++) im.set(1 + (int)(nz(i, 2, 161) % 6), 1 + (int)(nz(i, 2, 163) % 5), P.sand);  // sand in the top-left corner
    if (v == 3) { im.line(9, 3, 13, 7, P.seam); for (int i = 0; i < 5; i++) im.set(9 + (int)(nz(i, 3, 167) % 6), 10 + (int)(nz(i, 3, 169) % 5), P.sand); }
    return im;
}
inline Img sandWallFace(int v, const SandPal& P) {  // carved sandstone blocks; some faces carry a band of glyphs
    Img im(16, 16);
    for (int row = 0; row < 2; row++) {
        const int y0 = row * 8, off = (row + v) % 2 ? 0 : 5;
        for (int x = 0; x < 16; x++)
            for (int y = 0; y < 8; y++) {
                const float t = (y0 + y) / 15.f;
                u32 c = mixc(P.L, P.D, t * 0.9f);
                if (nzf(x, y0 + y, 171 + v) > 0.86f) c = shadeC(c, 1.1f);
                else if (nzf(x, y0 + y, 173 + v) < 0.1f) c = shadeC(c, 0.92f);
                im.set(x, y0 + y, c);
            }
        im.rect(0, y0 + 7, 16, 1, P.DD);
        for (int jx = off; jx < 16; jx += 10) im.rect(jx, y0, 1, 7, P.DD);
        im.rect(0, y0, 16, 1, mixc(P.L, HEX(0xffffff), 0.35f));
    }
    if (v == 1) {  // a glyph band on the lower course: ankh, eye, wave, wave
        const int y = 10;
        im.rect(1, y + 1, 14, 1, shadeC(P.D, 0.8f));
        im.set(3, y, P.turq); im.set(3, y + 1, P.turq); im.set(3, y + 2, P.turq); im.set(2, y + 1, P.turq); im.set(4, y + 1, P.turq);
        im.rect(7, y + 1, 3, 1, P.gold); im.set(8, y, P.gold); im.set(8, y + 2, P.gold);
        im.set(12, y, P.turq); im.set(13, y + 1, P.turq); im.set(14, y, P.turq);
    }
    if (v == 2) { im.line(4, 3, 6, 6, P.DD); im.line(11, 9, 12, 13, P.DD); }
    im.rect(0, 15, 16, 1, shadeC(P.DD, 0.7f));
    return im;
}
inline Img sandWallTop(int v, const SandPal& P) {  // flat top of the rock mass: dark stone with drifted sand
    Img im(16, 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const float n = nzf(x / 2 + v * 3, y / 2, 181);
            im.set(x, y, n < 0.35f ? shadeC(P.DD, 0.9f) : n < 0.8f ? P.DD : mixc(P.DD, P.D, 0.55f));
        }
    for (int i = 0; i < 6; i++) im.set((int)(nz(i, v, 183) % 16), (int)(nz(i, v, 187) % 16), mixc(P.sand, P.D, 0.5f));
    return im;
}
inline Img tombBrick(int v, const SandPal& P) {  // the hall floors: dark baked brick
    Img im(16, 16);
    for (int row = 0; row < 2; row++) {
        const int y0 = row * 8, off = (row + v) % 2 ? 0 : 6;
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 16; x++) {
                const float n = nzf(x, y0 + y, 191 + v);
                im.set(x, y0 + y, n < 0.3f ? mixc(P.D, P.DD, 0.45f) : n < 0.8f ? mixc(P.D, P.DD, 0.25f) : P.D);
            }
        im.rect(0, y0, 16, 1, shadeC(P.DD, 0.6f));
        for (int jx = off; jx < 16; jx += 10) im.rect(jx, y0, 1, 8, shadeC(P.DD, 0.6f));
        im.rect(0, y0 + 1, 16, 1, mixc(P.D, P.M, 0.5f));
    }
    if (v == 2) { im.set(4, 5, P.gold); im.set(12, 12, P.turq); }
    return im;
}
inline Img sandCarpet(int v, const SandPal& P) {  // the warden's hall: a woven runner with a gold border and a lozenge pattern
    Img im(16, 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) im.set(x, y, nzf(x, y, 195) > 0.7f ? P.cloth2 : P.cloth);
    if (v == 0) {
        im.rect(0, 0, 3, 16, P.clothDk); im.rect(13, 0, 3, 16, P.clothDk);
        im.rect(2, 0, 1, 16, P.gold); im.rect(13, 0, 1, 16, P.gold);
        for (int y = 2; y < 16; y += 6) { im.set(7, y, P.gold); im.set(8, y + 1, P.gold); im.set(7, y + 2, P.gold); im.set(6, y + 1, P.gold); }
    } else {
        im.rect(0, 2, 16, 1, P.gold);
        im.rect(0, 0, 16, 2, P.clothDk);
    }
    return im;
}

// ------------------------------------------------------------------ things that stand in the halls
inline Img ruinPillar(const SandPal& P) {  // a fluted column with a lotus capital
    Img im(16, 44);
    im.rect(2, 38, 12, 5, P.M); im.rect(2, 38, 12, 1, P.L); im.rect(2, 42, 12, 1, P.DD);
    im.rect(4, 5, 8, 34, P.M);
    im.rect(4, 5, 3, 34, P.L);
    im.rect(10, 5, 2, 34, P.D);
    for (int y = 8; y < 36; y += 9) { im.rect(3, y, 10, 2, P.M); im.rect(3, y, 10, 1, P.L); im.rect(3, y + 1, 10, 1, P.D); }
    for (int y = 11; y < 34; y += 9) { im.set(6, y, P.turq); im.set(7, y + 1, P.turq); im.set(8, y, P.turq); }  // glyphs between the bands
    im.rect(1, 1, 14, 5, P.M); im.rect(1, 1, 14, 1, P.L); im.rect(1, 5, 14, 1, P.DD); im.rect(12, 1, 3, 5, P.D);
    im.rect(3, 2, 2, 3, P.gold); im.rect(11, 2, 2, 3, P.gold2);  // the gilded capital
    im.line(9, 18, 8, 24, P.DD);  // a crack
    im.outline(OUT);
    return im;
}
inline Img ruinStatue(int v, const SandPal& P) {  // 0 guard with spear and shield, 1 jackal-headed priest with a staff, 2 the warden: crowned, with a flail
    Img im(24, 38);
    im.rect(4, 31, 16, 6, P.M); im.rect(4, 31, 16, 1, P.L); im.rect(4, 36, 16, 1, P.DD); im.rect(18, 31, 2, 6, P.D);  // plinth
    im.rect(6, 29, 12, 3, P.D);
    if (v == 1) { im.ellipseShaded(12, 24, 6.5f, 6.f, P.L, P.M, P.D); im.rect(6, 26, 12, 4, P.M); }  // long kilt
    else { im.rect(7, 20, 4, 10, P.M); im.rect(13, 20, 4, 10, P.D); im.rect(7, 20, 1, 10, P.L); }   // legs
    im.ellipseShaded(12, 15, 6.5f, 6.f, P.L, P.M, P.D);                                              // torso
    im.rect(6, 14, 12, 2, P.gold); im.rect(6, 14, 12, 1, P.gold2);                                   // a broad collar
    im.rect(4, 11, 3, 9, P.M); im.rect(17, 11, 3, 9, P.D); im.rect(4, 11, 1, 9, P.L);                // arms
    im.ellipseShaded(12, 7, 4.2f, 4.4f, P.L, P.M, P.D);                                              // head
    if (v == 0) {  // the striped headcloth falls to the shoulders
        im.rect(7, 3, 10, 3, P.M); im.rect(6, 5, 2, 7, P.turq); im.rect(16, 5, 2, 7, P.turq); im.rect(8, 4, 8, 1, P.gold);
        im.rect(2, 4, 2, 24, P.L); im.rect(2, 4, 1, 24, HEX(0xffffff)); im.rect(1, 24, 4, 2, P.D);   // spear
        im.ellipseShaded(19, 20, 3.4f, 4.4f, P.gold, P.gold2, P.D);                                    // round shield
    }
    if (v == 1) {  // jackal head: a long snout and two tall ears
        im.rect(7, 4, 10, 3, P.D); im.rect(14, 7, 5, 3, P.M); im.rect(14, 7, 5, 1, P.L); im.set(18, 8, P.DD);
        im.rect(7, 0, 2, 5, P.M); im.rect(15, 0, 2, 5, P.D); im.rect(7, 0, 1, 5, P.L); im.set(8, 2, P.DD);
        im.rect(20, 3, 1, 26, P.D); im.rect(19, 2, 3, 2, P.gold); im.set(20, 1, P.turq);                // a staff
    }
    if (v == 2) {  // the double crown and a flail
        im.rect(8, 2, 8, 4, P.cloth); im.rect(8, 1, 8, 1, P.gold);
        im.rect(10, 0, 4, 2, HEX(0xf4ecd0)); im.rect(7, 5, 10, 1, P.gold);
        im.rect(3, 8, 2, 22, P.L); im.rect(1, 12, 6, 2, P.gold2); im.rect(2, 8, 1, 22, HEX(0xffffff)); im.set(1, 14, P.turq); im.set(6, 14, P.turq);
    }
    im.set(7, 9, P.L); im.set(17, 9, P.L); im.set(10, 11, P.L);  // light on the shoulders
    im.outline(OUT);
    return im;
}
inline Img ruinBrazier(int frame, const SandPal& P) {  // a bronze bowl on a sandstone stand, burning warm fire (14 x 24)
    Img im(14, 24);
    im.rect(6, 12, 2, 10, P.D); im.rect(6, 12, 1, 10, P.M); im.rect(3, 21, 8, 2, P.DD);
    im.ellipseShaded(7, 11, 6.f, 2.8f, HEX(0xd8a850), HEX(0x9a6c2c), HEX(0x4a3010));
    im.ellipse(7, 10, 4.8f, 1.8f, HEX(0x2a1608));
    im.set(3, 10, P.turq); im.set(11, 10, P.turq);
    const int fh = 7 + (frame % 3) * 2;
    for (int y = 0; y < fh; y++) {
        const float t = (float)y / fh;
        const int w = y < 2 ? 5 : (t < 0.7f ? 4 : 2);
        const int x0 = 7 - w / 2 + (frame == 1 && y > 3 ? 1 : (frame == 2 && y > 3 ? -1 : 0));
        im.rect(x0, 10 - y, w, 1, t < 0.3f ? P.fireHi : t < 0.7f ? P.fireMid : P.fireLo);
    }
    im.outline(OUT);
    return im;
}
inline Img ruinBanner(const SandPal& P) {  // a tattered hanging with a gold sun disc
    Img im(14, 40);
    im.rect(0, 0, 14, 3, P.D); im.rect(0, 0, 14, 1, P.gold);
    im.rect(1, 3, 12, 30, P.cloth); im.rect(1, 3, 2, 30, P.cloth2); im.rect(11, 3, 2, 30, P.clothDk);
    im.ellipseShaded(7, 14, 3.6f, 3.6f, P.fireHi, P.gold, P.gold2);
    im.set(7, 8, P.gold); im.set(7, 20, P.gold); im.set(2, 14, P.gold); im.set(12, 14, P.gold);  // rays
    im.rect(4, 24, 6, 1, P.gold); im.rect(5, 26, 4, 1, P.gold2);
    for (int i = 0; i < 4; i++) im.rect(1 + i * 3, 33, 3, 3 + (i % 2) * 3, i % 2 ? P.clothDk : P.cloth);
    im.outline(OUT);
    return im;
}
inline Img ruinThrone(const SandPal& P) {  // the warden's seat: a sandstone throne on a dais, gold and red (44 x 56)
    Img im(44, 56);
    im.rect(2, 44, 40, 11, P.M); im.rect(2, 44, 40, 1, P.L); im.rect(2, 54, 40, 1, P.DD); im.rect(30, 44, 12, 11, P.D);  // dais
    im.rect(6, 38, 32, 7, P.M); im.rect(6, 38, 32, 1, P.L); im.rect(6, 44, 32, 1, P.DD);
    im.rect(10, 12, 24, 28, P.D);
    im.rect(10, 12, 24, 2, P.L);
    for (int i = 0; i < 5; i++) { const int x = 10 + i * 5; im.rect(x, 2 + (i % 2) * 2, 4, 11 - (i % 2) * 2, i % 2 ? P.M : P.L); im.rect(x + 2, 2 + (i % 2) * 2, 2, 11 - (i % 2) * 2, P.D); im.set(x, 1 + (i % 2) * 2, P.gold); }
    im.rect(14, 16, 16, 22, P.cloth);  // cushion
    im.rect(14, 16, 16, 1, P.cloth2); im.rect(21, 22, 2, 8, P.gold);
    im.ellipseShaded(22, 22, 3.f, 3.f, P.fireHi, P.gold, P.gold2);
    im.rect(6, 26, 6, 14, P.M); im.rect(32, 26, 6, 14, P.D); im.rect(6, 26, 6, 1, P.L);  // arms
    im.rect(14, 34, 16, 6, P.clothDk);
    for (int i = 0; i < 4; i++) { im.set(12 + i * 6, 40, P.turq); }
    im.outline(OUT);
    return im;
}
inline Img ruinBossDoor(bool open, const SandPal& P) {  // the warden's double doors (52 x 50): a gilded pair under a carved lintel
    Img im(52, 50);
    im.rect(0, 10, 52, 40, P.M); im.rect(0, 10, 52, 1, P.L); im.rect(0, 10, 4, 40, P.D); im.rect(48, 10, 4, 40, P.D);
    im.ellipse(26, 10, 26, 10, P.M);
    im.rect(4, 14, 44, 36, P.DD);
    if (!open) {
        for (int s = 0; s < 2; s++) {
            const int x0 = s ? 26 : 4;
            im.rect(x0, 14, 22, 36, P.gold2); im.rect(x0, 14, 22, 2, P.gold);
            im.rect(x0 + 2, 18, 18, 28, mixc(P.gold2, P.DD, 0.45f));
            for (int y = 20; y < 44; y += 6) im.rect(x0 + 3, y, 16, 1, mixc(P.gold, P.gold2, 0.5f));
            im.rect(s ? 26 : 21, 30, 2, 8, P.L);
        }
        im.ellipseShaded(26, 22, 5.f, 5.f, P.fireHi, P.gold, P.gold2);  // a sun disc seal
        im.set(24, 21, P.cloth); im.set(28, 21, P.cloth); im.rect(25, 24, 2, 1, P.cloth);
    } else {
        for (int y = 14; y < 50; y++)
            for (int x = 4; x < 48; x++) im.set(x, y, mixc(P.DD, P.fireMid, 0.45f * (1.f - fabsf(x - 26.f) / 22.f) * (y - 14) / 36.f));
        im.rect(4, 14, 4, 36, P.gold2); im.rect(44, 14, 4, 36, P.gold2);
    }
    for (int i = 0; i < 4; i++) im.rect(2 + i * 14, 4, 4, 8, i % 2 ? P.M : P.L);
    for (int i = 0; i < 4; i++) im.set(3 + i * 14, 5, i % 2 ? P.gold : P.turq);
    im.outline(OUT);
    return im;
}
inline Img ruinStairs(bool down, const SandPal& P) {  // flat steps leading down (dark) or up (bright), 24 x 20
    Img im(24, 20);
    for (int i = 0; i < 5; i++) {
        const int y = 2 + i * 3;
        const float t = down ? 1.f - i / 4.f : i / 4.f;
        const int x0 = 2 + (down ? i : 4 - i), w = 20 - (down ? 2 * i : 2 * (4 - i));
        im.rect(x0, y, w, 3, mixc(shadeC(P.DD, 0.55f), P.M, t));
        im.rect(x0, y, w, 1, mixc(P.DD, P.L, t));
    }
    im.rect(0, 0, 24, 2, P.D); im.rect(0, 18, 24, 2, P.D);
    im.rect(0, 0, 24, 1, P.M); im.rect(0, 18, 24, 1, P.M);
    if (down) im.rect(8, 14, 8, 4, HEX(0x0c0604)); else im.rect(8, 2, 8, 3, P.fireHi);
    im.outline(OUT);
    return im;
}
inline Img ruinExitDoor(const SandPal& P) {  // the way back up: a sandstone arch onto the sunlit desert (32 x 34)
    Img im(32, 34);
    im.rect(2, 4, 28, 30, P.M); im.rect(2, 4, 28, 2, P.L);
    im.ellipse(16, 8, 11, 6, P.M);
    for (int y = 10; y < 34; y++)
        for (int x = 6; x < 26; x++) im.set(x, y, mixc(HEX(0xfff4c8), HEX(0x9ad0f0), (y - 10) / 24.f));  // daylight
    for (int i = 0; i < 4; i++) im.rect(4 + i * 7, 4, 3, 3, i % 2 ? P.gold : P.L);
    im.rect(2, 4, 4, 30, P.D); im.rect(26, 4, 4, 30, P.D);
    im.outline(OUT);
    return im;
}
inline Img ruinSarcophagus(const SandPal& P) {
    Img im(36, 24);
    im.rect(1, 8, 34, 14, P.M); im.rect(1, 8, 34, 2, P.L); im.rect(1, 20, 34, 2, P.DD); im.rect(29, 8, 6, 14, P.D);
    im.rect(3, 4, 30, 6, P.gold2); im.rect(3, 4, 30, 1, P.gold); im.rect(3, 9, 30, 1, P.D);  // a gilded lid
    im.ellipseShaded(9, 8, 4.f, 3.2f, P.fireHi, P.gold, P.gold2);                            // the funerary mask
    im.set(8, 7, P.cloth); im.set(10, 7, P.cloth); im.rect(8, 9, 3, 1, P.cloth);
    im.rect(14, 6, 16, 2, P.turq); im.rect(16, 11, 12, 1, P.gold); im.rect(18, 14, 8, 1, P.gold);
    im.rect(0, 22, 36, 2, P.DD);
    im.outline(OUT);
    return im;
}
inline Img ruinStalactites(const SandPal& P) {  // sandstone drips from the roof
    Img im(16, 16);
    for (int i = 0; i < 4; i++) {
        const int x = 2 + i * 3 + (i % 2), h = 6 + (int)(nz(i, 4, 8) % 6);
        for (int y = 0; y < h; y++) {
            const int w = y < h / 2 ? 3 : (y < h - 2 ? 2 : 1);
            im.rect(x - w / 2 + 1, 15 - y, w, 1, y % 3 == 0 ? P.L : P.M);
        }
    }
    im.outline(OUT);
    return im;
}

// ------------------------------------------------------------------ floor traps (0 safe, 1 warning, 2 sprung) and attack effects
inline Img ruinSpike(int state, const SandPal& P) {
    Img im(16, 16);
    im.rect(1, 1, 14, 14, P.D); im.rect(1, 1, 14, 1, P.L); im.rect(1, 14, 14, 1, P.DD);
    for (int a = 0; a < 3; a++)
        for (int b = 0; b < 3; b++) {
            const int x = 3 + a * 4, y = 4 + b * 4;
            im.rect(x, y, 2, 2, HEX(0x1a0e08));
            if (state == 1) im.set(x, y, HEX(0xff8a50));
            if (state == 2) { im.rect(x, y - 3, 2, 5, HEX(0xe8c070)); im.set(x, y - 3, HEX(0xffffff)); im.rect(x + 1, y - 1, 1, 3, P.gold2); }
        }
    if (state == 0) im.set(2, 2, P.seamLit);
    return im;
}
inline Img ruinVent(int state, const SandPal& P) {  // a grate that breathes out a scouring blast of sand
    Img im(16, 16);
    im.ellipseShaded(8, 8, 7.f, 6.f, P.M, P.D, P.DD);
    im.ellipse(8, 8, 3.5f, 3.f, HEX(0x1a0e08));
    for (int i = 0; i < 3; i++) im.rect(5 + i * 3, 6, 1, 5, P.DD);
    if (state >= 1) { im.ellipse(8, 8, 3.5f, 3.f, P.fireMid); im.set(7, 7, HEX(0xffffff)); }
    if (state == 2) { for (int i = 0; i < 6; i++) im.set(4 + (i * 2) % 8, 1 + i, P.sand); im.rect(6, 0, 4, 3, mixc(P.sand, HEX(0xffffff), 0.35f)); }
    return im;
}
inline Img sandSpikeFx(int frame, const SandPal& P) {  // a burst of stone spikes thrown up from the floor (boss and priest attacks), 3 growth frames (22 x 30)
    Img im(22, 30);
    const int hmax[3] = {10, 20, 26};
    const int h = hmax[frame];
    for (int i = 0; i < 5; i++) {
        const int x = 3 + i * 4 + (i % 2), hh = std::max(4, h - (i % 2) * 5 - (i == 2 ? 0 : 3));
        for (int y = 0; y < hh; y++) {
            const int w = y > hh - 4 ? 1 : (y > hh - 10 ? 2 : 3);
            im.rect(x - w / 2 + 1, 28 - y, w, 1, y % 5 == 0 ? P.fireHi : (x - w / 2 < 8 ? P.L : P.D));
        }
        im.set(x + 1, 28 - hh + 1, HEX(0xffffff));
    }
    im.ellipse(11, 28, 9.f, 2.f, P.sand);
    im.outline(OUT);
    return im;
}
inline Img sandBolt(const SandPal& P) {  // a blazing shard of sun-fire thrown by priests and the warden: drawn pointing right, rotated by its angle
    Img im(14, 8);
    for (int x = 1; x < 13; x++) {
        const int h = x < 8 ? 1 + x / 3 : std::max(0, 3 - (x - 7) / 2);
        im.rect(x, 4 - h, 1, h * 2, x > 9 ? HEX(0xffffff) : (x > 5 ? P.fireHi : P.fireMid));
    }
    im.rect(0, 3, 2, 2, P.fireLo);
    return im;
}

// the amber crystals that stand in the ruins: the ice crystal's cousin
inline Img ruinCrystal(int seed) { return crystalCluster(20, 24, HEX(0xfff2c0), HEX(0xf0a830), HEX(0x9a5a18), seed); }
