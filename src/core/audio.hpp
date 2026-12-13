// audio.hpp - all sound effects are synthesised at start-up (no asset files needed).
#pragma once
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

enum Sfx { S_THROW, S_HIT, S_CRIT, S_KILL, S_PICKUP, S_COIN, S_GATHER, S_HURT, S_CLICK, S_CRAFT, S_ERROR, S_BREAK, S_CHOP, S_MINE, S_RUSTLE, S_FELL, S_SMELT,
           S_STEP_GRASS, S_STEP_STONE, S_STEP_WOOD, S_STEP_SAND, S_STEP_SNOW, S_STEP_MUD, S_HOWL,
           S_BITE, S_GROWL, S_HISS, S_RATTLE, S_SCREECH, S_SQUEAL, S_ROAR, S_CROAK, S_BARK,  // the animals' voices
           S_STEP_LEAF, S_STEP_NEEDLE, S_STEP_SPLASH, S_TWEET,  // the home forest: footsteps on leaf litter, on pine needles, through shallow water; a songbird's phrase
           S_UI_HOVER, S_UI_OPEN, S_UI_CLOSE, S_UI_TAB, S_UI_CONFIRM,                          // the interface: a soft tick, a screen opening and closing, a tab, a confirm
           S_QUEST_ACCEPT, S_QUEST_GOAL, S_QUEST_DONE,                                          // the elder's quests: a drum and horn, a bell, a fanfare
           S_SPLASH, S_DIVE, S_BUBBLE, S_PING,  // water: a big burst out of it, a body sinking, a bubble, and the sonar ping of the swamp boss locking on
           S_GBELLOW, S_GROAR, S_GGRUNT, S_HSLAP, S_GDEATH,  // OLD SNAPJAW's voice: the bellow, the enraged roar, a grunt, the slap of the jaws, the death bellow
           S_COUNT };

// Ambient beds (one plays at a time, synthesised live in the audio callback, cross-faded when the scene changes)
enum Ambience { AMB_NONE, AMB_DAY, AMB_NIGHT, AMB_DESERT, AMB_SWAMP, AMB_SNOW, AMB_MOUNTAIN, AMB_CAVE, AMB_COUNT };

struct Audio {
    struct Voice {
        int snd;
        size_t pos;
        float vol;
        float fpos = 0;   // the read position (a fraction: a sound can be played higher or lower)
        float step = 1;   // samples per output sample: 1 plays it as it was made, 2 an octave higher
    };
    SDL_AudioDeviceID dev = 0;
    bool ok = false;
    bool muted = false;
    float sfxVol = 1.f;  // settings: sound effects volume 0..1
    std::vector<float> bank[S_COUNT];
    std::vector<Voice> voices;
    int rate = 44100;
    uint32_t seed = 12345;
    uint32_t uiSeed = 9137;  // for the interface sounds' pitch jitter
    // ---- ambience: the game sets the wanted bed + volume; the callback fades to it and synthesises it sample by sample
    int ambWant = AMB_NONE, ambNow = AMB_NONE;
    float ambVolWant = 0, ambGain = 0;
    float windLvl = 1.f;  // how hard the game's wind blows right now (1 = a calm breeze); the bed's wind follows it
    uint32_t aSeed = 777;
    float aLp1 = 0, aLp2 = 0, aLfo = 0, aLfo2 = 0;
    float aEvT = 1.f, aEvAge = 99.f, aEvF = 3000.f, aEvPh = 0;  // the current one-shot voice (bird chirp, frog, drip) and the time to the next
    int aEvKind = 0;
    float aCri = 0;
    float aEvDur = 0.5f;  // how long the current one-shot voice lasts (seconds; at most 1)
    float aLp3 = 0;       // the leaves' hiss in the day and night beds
    // ---- a brook: a layer on top of the bed (water over stones: a band of noise that bubbles); the game sets its volume from how near the water is
    float brookWant = 0, brookGain = 0, bLp1 = 0, bLp2 = 0, bLfo = 0, bLfo2 = 0, bPh = 9.f, bF = 600.f;
    // ---- a lake's lap: slow swells (a wave every six seconds or so, irregular) washing in with a little slap at the crest. Distinct from the brook's quick babble.
    float lapWant = 0, lapGain = 0, lLp1 = 0, lLp2 = 0, lPh = 0, lSlapT = 9.f;
    bool lSlap = false;
    float lapSample() {
        const float PI2 = 6.2831853f, dt = 1.f / rate;
        lPh += dt * 0.16f;
        const float raw = 0.5f + 0.5f * sinf(PI2 * lPh + 1.3f * sinf(PI2 * lPh * 0.37f));
        const float swell = raw * raw;
        const float n = aNoise();
        lLp1 += (n - lLp1) * 0.06f;
        lLp2 += (n - lLp2) * 0.012f;
        float v = (lLp1 - lLp2) * swell * 2.6f;
        if (swell > 0.82f && !lSlap) lSlap = true, lSlapT = 0.f;
        if (swell < 0.6f) lSlap = false;
        if (lSlapT < 0.14f) { v += (aNoise() - lLp1) * expf(-lSlapT * 34.f) * 0.2f; lSlapT += dt; }
        return v;
    }
    // ---- water dripping from leaves: rain under a canopy is mostly drops falling from leaf to leaf, and the wood goes on dripping after the rain has stopped. Two voices, each a short falling plink.
    float leafWant = 0, leafGain = 0, ldPh[2] = {9.f, 9.f}, ldF[2] = {1200.f, 1500.f};
    float dampWant = 0;  // 0..1: how soaked the wood still is (the drips go on, and the birds sing more)
    float dripSample() {
        const float PI2 = 6.2831853f, dt = 1.f / rate, rate_ = 2.f + 20.f * leafGain;  // drops per second
        float v = 0.f;
        for (int k = 0; k < 2; k++) {
            if (ldPh[k] > 0.13f && aRand() < rate_ * 0.5f * dt) ldPh[k] = 0.f, ldF[k] = 1000.f + 1500.f * aRand();
            if (ldPh[k] <= 0.13f) {
                v += sinf(PI2 * ldF[k] * ldPh[k] * (1.f + 2.5f * ldPh[k])) * expf(-ldPh[k] * 48.f) * (0.18f + 0.22f * aRand() * 0.f);
                ldPh[k] += dt;
            }
        }
        return v;
    }
    float brookSample() {
        const float PI2 = 6.2831853f, dt = 1.f / rate;
        const float n = aNoise();
        bLp1 += (n - bLp1) * 0.28f;
        bLp2 += (n - bLp2) * 0.035f;
        bLfo += dt * 5.7f;
        bLfo2 += dt * 11.9f;
        const float mod = 0.62f + 0.22f * sinf(PI2 * bLfo) + 0.16f * sinf(PI2 * bLfo2);
        if (bPh > 0.25f && aRand() < 0.0006f) bPh = 0.f, bF = 520.f + 700.f * aRand();  // a bubble: a short rising blip
        float bub = 0.f;
        if (bPh <= 0.25f) { bub = sinf(PI2 * (bF + 1500.f * bPh) * bPh) * expf(-bPh * 38.f) * 0.3f; bPh += dt; }
        return (bLp1 - bLp2) * mod * 2.2f + bub;
    }
    // ---- rain: a layer on top of whatever bed is playing (hiss + low roar + close drops); the game sets its volume, the callback fades to it
    float rainWant = 0, rainGain = 0;
    uint32_t rSeed = 4242;
    float rLp1 = 0, rLp2 = 0, rLfo = 0, rDrop = 0;
    float rNoise() {
        rSeed ^= rSeed << 13;
        rSeed ^= rSeed >> 17;
        rSeed ^= rSeed << 5;
        return ((rSeed & 0xFFFF) / 32768.0f) - 1.0f;
    }
    // one sample of the rain, at amplitude 1 (the caller scales and fades it)
    float rainSample() {
        const float PI2 = 6.2831853f, dt = 1.f / rate;
        rLfo += dt * 0.07f;
        const float swell = 0.85f + 0.15f * sinf(PI2 * rLfo);  // the downpour breathes slowly
        const float n = rNoise();
        rLp1 += (n - rLp1) * 0.35f;  // n - rLp1 is hiss: noise with the lows taken out
        rLp2 += (n - rLp2) * 0.04f;  // the low roar underneath
        if ((rNoise() + 1.f) * 0.5f < 0.0006f) rDrop = 0.5f + 0.25f * (rNoise() + 1.f);  // a close drop: a short click
        const float hiss = n - rLp1;
        const float v = (hiss * 0.28f + rLp2 * 1.6f + hiss * rDrop * 0.6f) * swell;
        rDrop = rDrop < 0.0001f ? 0.f : rDrop * 0.998f;
        return v;
    }
    float aNoise() {
        aSeed ^= aSeed << 13;
        aSeed ^= aSeed >> 17;
        aSeed ^= aSeed << 5;
        return ((aSeed & 0xFFFF) / 32768.0f) - 1.0f;
    }
    float aRand() { return (aNoise() + 1.f) * 0.5f; }
    // one sample of the current ambient bed, at amplitude 1 (the caller scales and fades it)
    float ambSample() {
        const float PI2 = 6.2831853f, dt = 1.f / rate;
        aLfo += dt * 0.11f;
        aLfo2 += dt * 0.37f;
        const float gust = 0.55f + 0.45f * sinf(PI2 * aLfo) * (0.7f + 0.3f * sinf(PI2 * aLfo2));
        float windGain = 0.f, cut = 0.02f;
        switch (ambNow) {
            case AMB_DAY: windGain = 0.35f; cut = 0.025f; break;
            case AMB_NIGHT: windGain = 0.22f; cut = 0.018f; break;
            case AMB_DESERT: windGain = 0.5f; cut = 0.04f; break;
            case AMB_SWAMP: windGain = 0.16f; cut = 0.015f; break;
            case AMB_SNOW: windGain = 0.6f; cut = 0.07f; break;
            case AMB_MOUNTAIN: windGain = 0.55f; cut = 0.05f; break;
            case AMB_CAVE: windGain = 0.12f; cut = 0.006f; break;
            default: return 0.f;
        }
        aLp1 += (aNoise() - aLp1) * cut;
        aLp2 += (aLp1 - aLp2) * cut * 2.f;
        float v = aLp2 * windGain * windLvl * gust * 6.f;
        if (ambNow == AMB_DAY || ambNow == AMB_NIGHT) {  // the leaves hiss in a gust
            const float nn = aNoise();
            aLp3 += (nn - aLp3) * 0.25f;
            v += (nn - aLp3) * gust * gust * windLvl * (ambNow == AMB_DAY ? 0.05f : 0.025f);
        }
        // one-shot voices
        aEvT -= dt;
        if (aEvT <= 0 && aEvAge > 1.f) {
            aEvAge = 0;
            aEvPh = 0;
            switch (ambNow) {
                case AMB_DAY: {  // a bird, mostly; now and then a woodpecker drumming or a cuckoo. The birds sit out the rain (a far drip now and then instead) and sing more when it has stopped and the wood is wet
                    if (rainGain > 0.25f) { aEvKind = 3; aEvF = 900.f + 700.f * aRand(); aEvT = 2.5f + 4.f * aRand(); aEvDur = 0.5f; break; }
                    const float r = aRand();
                    aEvF = 2400.f + 1800.f * aRand(); aEvT = (2.5f + 6.f * aRand()) * (1.f - 0.55f * dampWant); aEvDur = 0.5f;
                    if (r < 0.62f) aEvKind = 1;
                    else if (r < 0.80f) aEvKind = 5, aEvDur = 0.55f;
                    else aEvKind = 6, aEvF = 600.f + 80.f * aRand(), aEvDur = 0.6f;
                    break;
                }
                case AMB_MOUNTAIN: aEvKind = 1; aEvF = 2400.f + 1800.f * aRand(); aEvT = 2.5f + 6.f * aRand(); aEvDur = 0.5f; break;       // a bird
                case AMB_NIGHT:  // an owl (silent in the rain, when there is only a far drip)
                    if (rainGain > 0.25f) { aEvKind = 3; aEvF = 900.f + 700.f * aRand(); aEvT = 2.5f + 4.f * aRand(); aEvDur = 0.5f; break; }
                    aEvKind = 4; aEvF = 320.f + 70.f * aRand(); aEvT = 6.f + 11.f * aRand(); aEvDur = 0.98f; break;
                case AMB_SWAMP: aEvKind = 2; aEvF = 150.f + 70.f * aRand(); aEvT = 1.2f + 3.f * aRand(); aEvDur = 0.5f; break;           // a frog
                case AMB_CAVE: aEvKind = 3; aEvF = 900.f + 700.f * aRand(); aEvT = 1.5f + 5.f * aRand(); aEvDur = 0.5f; break;           // a drip
                default: aEvKind = 0; aEvT = 4.f; break;
            }
        }
        if (aEvAge <= 1.f) {
            aEvAge += dt;
            aEvPh += dt;
            if (aEvKind == 1) {  // two or three quick falling notes
                const float n = fmodf(aEvPh, 0.14f);
                if (aEvPh < 0.34f) v += sinf(PI2 * (aEvF - 700.f * n / 0.14f) * aEvPh) * sinf(3.1416f * n / 0.14f) * 0.22f;
            } else if (aEvKind == 2) {  // a croak: a low tone pulsing quickly
                if (aEvPh < 0.35f) v += sinf(PI2 * aEvF * aEvPh) * (0.5f + 0.5f * sinf(PI2 * 28.f * aEvPh)) * sinf(3.1416f * aEvPh / 0.35f) * 0.3f;
            } else if (aEvKind == 3) {  // a drip
                v += sinf(PI2 * aEvF * aEvPh) * expf(-aEvPh * 22.f) * 0.35f;
            } else if (aEvKind == 4) {  // an owl: three short hoots and a long one, each falling a little
                static const float HS[4] = {0.f, 0.27f, 0.5f, 0.72f}, HL[4] = {0.16f, 0.14f, 0.14f, 0.26f};
                for (int k = 0; k < 4; k++) {
                    const float n = aEvPh - HS[k];
                    if (n < 0.f || n > HL[k]) continue;
                    const float f = aEvF * (1.f - 0.09f * n / HL[k]), env = powf(sinf(3.1416f * n / HL[k]), 0.8f);
                    v += (sinf(PI2 * f * aEvPh) + 0.25f * sinf(PI2 * 2.f * f * aEvPh)) * env * 0.2f;
                }
            } else if (aEvKind == 5) {  // a woodpecker drumming: seventeen taps a second
                const float n = fmodf(aEvPh, 1.f / 17.f);
                if (aEvPh < 0.5f) v += aNoise() * expf(-n * 520.f) * 0.3f + sinf(PI2 * 1900.f * aEvPh) * expf(-n * 300.f) * 0.1f;
            } else if (aEvKind == 6) {  // a cuckoo: two notes, the second a third lower
                for (int k = 0; k < 2; k++) {
                    const float st = k == 0 ? 0.f : 0.27f, len = k == 0 ? 0.2f : 0.3f, n = aEvPh - st;
                    if (n < 0.f || n > len) continue;
                    v += sinf(PI2 * (k == 0 ? aEvF : aEvF * 0.8f) * aEvPh) * sinf(3.1416f * n / len) * 0.2f;
                }
            }
            if (aEvAge > aEvDur) aEvAge = 99.f;
        }
        if (ambNow == AMB_NIGHT || ambNow == AMB_SWAMP) {  // crickets: a high tone chopped fast, swelling slowly
            aCri += dt;
            const float pulse = fmodf(aCri * 26.f, 1.f) < 0.45f ? 1.f : 0.f;
            v += sinf(PI2 * 4300.f * aCri) * pulse * (0.5f + 0.5f * sinf(PI2 * aLfo2 * 0.6f)) * (ambNow == AMB_NIGHT ? 0.07f : 0.04f);
        }
        if (ambNow == AMB_CAVE) v += sinf(PI2 * 55.f * aCri) * 0.03f, aCri += dt;
        return v;
    }

    float noise() {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return ((seed & 0xFFFF) / 32768.0f) - 1.0f;
    }

    void gen(int id, float dur, const std::function<float(float t, float u)>& fn) {
        int n = (int)(dur * rate);
        bank[id].resize(n);
        for (int i = 0; i < n; i++) {
            float t = (float)i / rate, u = (float)i / n;
            float v = fn(t, u);
            bank[id][i] = std::max(-1.f, std::min(1.f, v));
        }
    }

    void synth() {
        const float PI = 3.14159265f;
        float lp = 0;
        gen(S_THROW, 0.20f, [&](float t, float u) {
            lp += (noise() - lp) * (0.08f + u * 0.5f);
            return lp * sinf(PI * u) * 1.6f * 0.55f;
        });
        gen(S_HIT, 0.22f, [&](float t, float u) {
            float f = 170.f * expf(-t * 9.f) + 45.f;
            return (sinf(2 * PI * f * t) * expf(-t * 16.f) * 0.9f + noise() * expf(-t * 45.f) * 0.5f) * 0.8f;
        });
        gen(S_CRIT, 0.32f, [&](float t, float u) {
            float f = 170.f * expf(-t * 9.f) + 45.f;
            float ping = sinf(2 * PI * (1100.f - 500.f * u) * t) * expf(-t * 14.f) * 0.35f;
            return (sinf(2 * PI * f * t) * expf(-t * 14.f) * 0.9f + noise() * expf(-t * 40.f) * 0.5f) * 0.7f + ping;
        });
        gen(S_KILL, 0.42f, [&](float t, float u) {
            float f = 340.f * powf(1.f - u, 1.6f) + 70.f;
            return sinf(2 * PI * f * t) * (1.f - u) * 0.5f * (0.75f + 0.25f * sinf(t * 60.f)) + noise() * expf(-t * 30.f) * 0.2f;
        });
        gen(S_PICKUP, 0.11f, [&](float t, float u) { return sinf(2 * PI * (520.f + 280.f * u) * t) * (1.f - u) * 0.4f; });
        gen(S_COIN, 0.20f, [&](float t, float u) {
            float f = t < 0.07f ? 988.f : 1319.f;
            return (sinf(2 * PI * f * t) + 0.3f * sinf(4 * PI * f * t)) * expf(-(t < 0.07f ? t : t - 0.07f) * 22.f) * 0.32f;
        });
        float lp2 = 0;
        gen(S_GATHER, 0.15f, [&](float t, float u) {
            lp2 += (noise() - lp2) * 0.18f;
            return (lp2 * 1.4f + sinf(2 * PI * (110.f - 60.f * u) * t) * 0.5f) * expf(-t * 18.f) * 0.7f;
        });
        gen(S_HURT, 0.28f, [&](float t, float u) {
            float f = 240.f - 120.f * u;
            float saw = fmodf(f * t, 1.f) * 2.f - 1.f;
            return (saw * 0.45f + noise() * 0.2f) * (1.f - u);
        });
        gen(S_CLICK, 0.035f, [&](float t, float u) { return sinf(2 * PI * 760.f * t) * (1.f - u) * 0.3f; });
        gen(S_CRAFT, 0.36f, [&](float t, float u) {
            static const float notes[4] = {440.f, 554.f, 659.f, 880.f};
            int k = std::min(3, (int)(t / 0.075f));
            float lt = t - k * 0.075f;
            return sinf(2 * PI * notes[k] * t) * expf(-lt * 9.f) * 0.38f * (1.f - u * 0.5f);
        });
        gen(S_ERROR, 0.18f, [&](float t, float u) {
            float s = sinf(2 * PI * 140.f * t) > 0 ? 1.f : -1.f;
            return s * (1.f - u) * 0.22f;
        });
        // ---- the interface
        // hover: the quietest, highest tick, so moving over buttons is felt more than heard
        gen(S_UI_HOVER, 0.022f, [&](float t, float u) { return sinf(2 * PI * 1850.f * t) * (1.f - u) * (1.f - u) * 0.12f; });
        // a screen opening: a short paper/wood slide that brightens, with a soft low knock under it
        float lpO = 0;
        gen(S_UI_OPEN, 0.13f, [&](float t, float u) {
            lpO += (noise() - lpO) * (0.10f + 0.5f * u);
            return lpO * sinf(PI * u) * 0.5f + sinf(2 * PI * (190.f + 110.f * u) * t) * expf(-t * 22.f) * 0.22f;
        });
        // a screen closing: the same slide going the other way, and a lower knock
        float lpC = 0;
        gen(S_UI_CLOSE, 0.11f, [&](float t, float u) {
            lpC += (noise() - lpC) * (0.55f - 0.45f * u);
            return lpC * sinf(PI * u) * 0.42f + sinf(2 * PI * (230.f - 90.f * u) * t) * expf(-t * 26.f) * 0.2f;
        });
        // a tab or page turning: a small dry tick
        gen(S_UI_TAB, 0.045f, [&](float t, float u) { return (sinf(2 * PI * 980.f * t) * 0.7f + noise() * 0.25f * expf(-t * 160.f)) * expf(-t * 75.f) * 0.34f; });
        // confirm: two warm notes, C5 then G5, each with a soft second harmonic
        gen(S_UI_CONFIRM, 0.22f, [&](float t, float u) {
            const float f = t < 0.08f ? 523.f : 784.f, lt = t < 0.08f ? t : t - 0.08f;
            return (sinf(2 * PI * f * t) + 0.28f * sinf(4 * PI * f * t)) * expf(-lt * 15.f) * 0.3f;
        });
        // taking a quest: a drum hit, then two low horn notes (D then A)
        gen(S_QUEST_ACCEPT, 0.5f, [&](float t, float u) {
            const float drum = sinf(2 * PI * (62.f + 90.f * expf(-t * 22.f)) * t) * expf(-t * 11.f) * 0.5f;
            float horn = 0.f;
            const float st = t < 0.24f ? 0.08f : 0.24f, f = t < 0.24f ? 293.7f : 440.f;
            if (t >= st) {
                const float lt = t - st, env = std::min(1.f, lt / 0.03f) * expf(-lt * 5.5f);
                horn = (sinf(2 * PI * f * t) + 0.5f * sinf(4 * PI * f * t) + 0.3f * sinf(6 * PI * f * t)) * env * 0.2f;
            }
            return drum + horn;
        });
        // a quest goal reached: a clear bell with two bright overtones
        gen(S_QUEST_GOAL, 0.45f, [&](float t, float u) {
            return (sinf(2 * PI * 1319.f * t) * expf(-t * 8.f) * 0.3f + sinf(2 * PI * 1976.f * t) * expf(-t * 11.f) * 0.15f + sinf(2 * PI * 4617.f * t) * expf(-t * 22.f) * 0.07f) * (1.f - u * 0.3f);
        });
        // handing a quest in: a rising C major arpeggio that lands on a held chord
        gen(S_QUEST_DONE, 0.75f, [&](float t, float u) {
            static const float notes[4] = {523.3f, 659.3f, 784.f, 1046.5f};
            float v = 0.f;
            for (int k = 0; k < 4; k++) {
                const float st = k * 0.085f;
                if (t < st) continue;
                const float lt = t - st, env = std::min(1.f, lt / 0.008f) * expf(-lt * (k < 3 ? 7.f : 3.2f));
                v += (sinf(2 * PI * notes[k] * t) + 0.25f * sinf(4 * PI * notes[k] * t)) * env * 0.25f;
            }
            return v * (1.f - u * 0.4f);
        });
        // gathering: axe thunk, pickaxe clink, rustling plant, a tree coming down, a crackling fire
        float lp3 = 0;
        gen(S_CHOP, 0.15f, [&](float t, float u) {
            lp3 += (noise() - lp3) * 0.25f;
            return (sinf(2 * PI * (210.f - 110.f * u) * t) * expf(-t * 24.f) * 0.8f + lp3 * expf(-t * 55.f) * 0.5f) * 0.8f;
        });
        gen(S_MINE, 0.13f, [&](float t, float u) {
            return (sinf(2 * PI * 1480.f * t) * expf(-t * 38.f) * 0.30f + sinf(2 * PI * 2210.f * t) * expf(-t * 55.f) * 0.18f + noise() * expf(-t * 70.f) * 0.45f) * (1.f - u * 0.3f);
        });
        float lp4 = 0;
        gen(S_RUSTLE, 0.2f, [&](float t, float u) {
            lp4 += (noise() - lp4) * 0.3f;
            return lp4 * sinf(PI * u) * 0.75f * (0.7f + 0.3f * sinf(t * 90.f));
        });
        float lp5 = 0;
        gen(S_FELL, 0.5f, [&](float t, float u) {
            lp5 += (noise() - lp5) * 0.12f;
            float crack = (u < 0.25f ? noise() * expf(-fmodf(t, 0.05f) * 60.f) * 0.5f : 0.f);
            float thud = (u > 0.6f ? sinf(2 * PI * 62.f * (t - 0.3f)) * expf(-(t - 0.3f) * 10.f) * 0.9f : 0.f);
            return crack + thud + lp5 * (1.f - u) * 0.35f;
        });
        float lp6 = 0;
        gen(S_SMELT, 0.3f, [&](float t, float u) {
            lp6 += (noise() - lp6) * 0.5f;
            return (lp6 * expf(-t * 12.f) * 0.5f + sinf(2 * PI * (420.f + 520.f * u) * t) * (1.f - u) * 0.18f);
        });
        {  // footsteps: a soft thump + a burst of filtered noise, different for each surface
            float f1 = 0, f2 = 0, f3 = 0, f4 = 0, f5 = 0, f6 = 0;
            gen(S_STEP_GRASS, 0.09f, [&](float t, float u) { f1 += (noise() - f1) * 0.25f; return f1 * expf(-t * 40.f) * 0.9f + sinf(2 * PI * 90.f * t) * expf(-t * 50.f) * 0.2f; });
            gen(S_STEP_STONE, 0.08f, [&](float t, float u) { f2 += (noise() - f2) * 0.7f; return f2 * expf(-t * 70.f) * 0.55f + sinf(2 * PI * 420.f * t) * expf(-t * 90.f) * 0.18f; });
            gen(S_STEP_WOOD, 0.1f, [&](float t, float u) { f3 += (noise() - f3) * 0.35f; return sinf(2 * PI * 150.f * t) * expf(-t * 45.f) * 0.45f + f3 * expf(-t * 60.f) * 0.3f; });
            gen(S_STEP_SAND, 0.13f, [&](float t, float u) { f4 += (noise() - f4) * 0.45f; return f4 * sinf(PI * std::min(1.f, u * 1.5f)) * expf(-t * 18.f) * 0.5f; });
            gen(S_STEP_SNOW, 0.12f, [&](float t, float u) { f5 += (noise() - f5) * 0.55f; return f5 * (0.6f + 0.4f * sinf(t * 700.f)) * expf(-t * 22.f) * 0.55f; });
            float f7 = 0, f8 = 0, f9 = 0;
            gen(S_STEP_LEAF, 0.13f, [&](float t, float u) { f7 += (noise() - f7) * 0.5f; return (noise() - f7) * expf(-t * 24.f) * 0.5f + noise() * expf(-fmodf(t, 0.034f) * 170.f) * expf(-t * 13.f) * 0.55f; });
            gen(S_STEP_NEEDLE, 0.1f, [&](float t, float u) { f8 += (noise() - f8) * 0.3f; return (noise() - f8) * expf(-t * 32.f) * 0.5f + sinf(2 * PI * 110.f * t) * expf(-t * 55.f) * 0.12f; });
            gen(S_STEP_SPLASH, 0.22f, [&](float t, float u) { f9 += (noise() - f9) * 0.3f; return f9 * expf(-t * 13.f) * 0.8f + sinf(2 * PI * (320.f + 900.f * t) * t) * expf(-t * 26.f) * 0.25f + noise() * expf(-fmodf(t, 0.045f) * 120.f) * expf(-t * 12.f) * 0.2f; });
            gen(S_TWEET, 0.3f, [&](float t, float u) {  // two quick falling chirps
                const float n = fmodf(t, 0.14f);
                if (t > 0.28f) return 0.f;
                return sinf(2 * PI * (3300.f - 1100.f * n / 0.14f) * t) * sinf(PI * n / 0.14f) * 0.6f;
            });
            gen(S_STEP_MUD, 0.14f, [&](float t, float u) { f6 += (noise() - f6) * 0.12f; return f6 * expf(-t * 16.f) * 1.1f + sinf(2 * PI * (130.f - 400.f * t) * t) * expf(-t * 30.f) * 0.25f; });
        }
        gen(S_BREAK, 0.16f, [&](float t, float u) { return noise() * expf(-t * 28.f) * (0.5f + 0.5f * sinf(t * 900.f)) * 0.7f; });
        // a wolf's howl: the pitch climbs, holds with a slow wavering, and falls away (about 2.6 s)
        float hph = 0;
        gen(S_HOWL, 2.6f, [&](float t, float u) {
            const float rise = std::min(1.f, u / 0.30f), fall = std::max(0.f, (u - 0.62f) / 0.38f);
            const float f = 300.f + 250.f * rise - 170.f * fall * fall;
            const float vib = 1.f + 0.022f * sinf(2 * PI * 5.2f * t) * std::min(1.f, u * 4.f);
            hph += 2 * PI * f * vib / rate;
            const float env = std::min(1.f, u / 0.12f) * (1.f - u * u * u);
            return ((sinf(hph) * 0.7f + sinf(2 * hph) * 0.22f + sinf(3 * hph) * 0.08f) * 0.4f + noise() * 0.02f) * env;
        });
        // ---- the animals' voices: each a base sound, played at the pitch that suits the animal (a small cat's growl is a bear's, higher)
        gen(S_BITE, 0.16f, [&](float t, float u) {  // the snap of jaws: a click, and a short low thump
            return noise() * expf(-t * 85.f) * 0.7f + sinf(2 * PI * (260.f * expf(-t * 25.f) + 90.f) * t) * expf(-t * 28.f) * 0.55f;
        });
        float gph = 0, glp = 0, gv = 0, gn = 0;
        gen(S_GROWL, 0.95f, [&](float t, float u) {  // a low growl: a rough throaty buzz (the harmonics filtered down) with a fast tremble
            const float env = std::min(1.f, u / 0.12f) * (1.f - u * u);
            const float f = 88.f - 22.f * u + 5.f * sinf(2 * PI * 6.f * t);
            gph += 2 * PI * f / rate;
            const float am = 0.55f + 0.45f * sinf(2 * PI * (26.f + 6.f * u) * t);
            const float saw = fmodf(gph / (2 * PI), 1.f) * 2.f - 1.f;
            gv += (saw - gv) * 0.07f;   // (the throat: only the lowest harmonics get through)
            glp += (noise() - glp) * 0.05f;
            gn += (glp - gn) * 0.3f;
            return (gv * 1.6f + sinf(gph) * 0.45f + gn * 1.2f) * am * env;
        });
        float hlp = 0, hbp = 0;
        gen(S_HISS, 0.8f, [&](float t, float u) {  // a hiss: noise with the lows and the very highs taken out, swelling and fading
            const float env = std::min(1.f, u / 0.08f) * (1.f - u) * (0.8f + 0.2f * sinf(2 * PI * 9.f * t));
            const float n = noise();
            hlp += (n - hlp) * 0.18f;
            const float hp = n - hlp;
            hbp += (hp - hbp) * 0.5f;
            return hbp * env;
        });
        float rlp = 0, rbp = 0;
        gen(S_RATTLE, 1.1f, [&](float t, float u) {  // a rattle: a burst of bright (not harsh) noise thirty times a second
            const float ph = fmodf(t * 30.f, 1.f);
            const float burst = expf(-ph * 9.f);
            const float env = std::min(1.f, u / 0.06f) * (1.f - u * u * 0.6f);
            const float n = noise();
            rlp += (n - rlp) * 0.3f;
            const float hp = n - rlp;
            rbp += (hp - rbp) * 0.45f;
            return (rbp + sinf(2 * PI * 3400.f * t) * 0.08f) * burst * env;
        });
        float sph = 0;
        gen(S_SCREECH, 0.75f, [&](float t, float u) {  // a raptor's scream: a high sweep that falls, with a flutter
            const float f = 2300.f - 1000.f * u + 160.f * sinf(2 * PI * 14.f * t);
            sph += 2 * PI * f / rate;
            const float env = std::min(1.f, u / 0.04f) * (1.f - u) * (1.f - u);
            return (sinf(sph) * 0.5f + sinf(2 * sph) * 0.2f + noise() * 0.1f) * env;
        });
        float qph = 0;
        gen(S_SQUEAL, 0.38f, [&](float t, float u) {  // a squeal: a high wavering note that drops
            const float f = 1500.f - 650.f * u + 90.f * sinf(2 * PI * 17.f * t);
            qph += 2 * PI * f / rate;
            const float env = std::min(1.f, u / 0.05f) * expf(-u * 3.2f);
            return (sinf(qph) * 0.6f + sinf(2 * qph) * 0.15f) * env;
        });
        float oph = 0, olp = 0, on = 0, ov = 0;
        gen(S_ROAR, 1.25f, [&](float t, float u) {  // a roar: a deep rough voice (filtered down) with a rasp that fades
            const float env = std::min(1.f, u / 0.1f) * (1.f - powf(u, 2.5f));
            const float f = 130.f - 55.f * u + 8.f * sinf(2 * PI * 5.f * t);
            oph += 2 * PI * f / rate;
            olp += (noise() - olp) * 0.08f;
            on += (olp - on) * 0.35f;
            const float am = 0.7f + 0.3f * sinf(2 * PI * 34.f * t);
            const float saw = fmodf(oph / (2 * PI), 1.f) * 2.f - 1.f;
            ov += (saw - ov) * 0.09f;
            return ((ov * 1.4f + sinf(oph) * 0.4f + sinf(2 * oph) * 0.2f) * am + on * 1.3f) * env;
        });
        gen(S_CROAK, 0.4f, [&](float t, float u) {  // a croak: a throaty note that pulses
            const float pulses = 0.5f + 0.5f * sinf(2 * PI * 62.f * t);
            const float env = std::min(1.f, u / 0.05f) * expf(-u * 3.5f);
            const float f = 190.f + 60.f * sinf(PI * u);
            return (sinf(2 * PI * f * t) * 0.7f + sinf(2 * PI * 2.f * f * t) * 0.2f) * pulses * env;
        });
        float bph = 0, bv = 0;
        gen(S_BARK, 0.32f, [&](float t, float u) {  // a bark: a short hoarse note that drops
            const float f = 420.f - 160.f * u;
            bph += 2 * PI * f / rate;
            const float env = std::min(1.f, u / 0.03f) * expf(-u * 7.f);
            const float saw = fmodf(bph / (2 * PI), 1.f) * 2.f - 1.f;
            bv += (saw - bv) * 0.3f;
            return (bv * 0.8f + sinf(bph) * 0.35f + noise() * 0.15f * expf(-u * 12.f)) * env;
        });
        {  // ---- water sounds (the swamp boss's ambush)
            float sl = 0, dl = 0, ml = 0;
            gen(S_SPLASH, 1.15f, [&](float t, float u) {  // a body bursting out of the water: a deep thump, a wide burst of spray, then the drops coming down
                const float n = noise();
                sl += (n - sl) * 0.22f;
                ml += (n - ml) * 0.07f;
                const float thump = sinf(2 * PI * (92.f * expf(-t * 7.f) + 36.f) * t) * expf(-t * 6.f) * 0.5f;
                const float spray = (n - sl) * expf(-t * 4.5f) * 0.36f;
                const float body = ml * expf(-t * 8.f) * 0.6f;
                const float drip = u > 0.3f ? sinf(2 * PI * (900.f + 1700.f * fmodf(t * 23.f, 1.f)) * t) * expf(-fmodf(t, 0.07f) * 95.f) * 0.14f * (1.f - u) : 0.f;
                return thump + spray + body + drip;
            });
            gen(S_DIVE, 1.0f, [&](float t, float u) {  // sinking: a gurgle that falls in pitch and is swallowed, bubbles rising out of it
                dl += (noise() - dl) * (0.04f + 0.38f * (1.f - u));
                const float env = std::min(1.f, u / 0.08f) * (1.f - u * u);
                const float blub = sinf(2 * PI * (170.f + 650.f * fmodf(t * 10.f, 1.f)) * t) * 0.14f * (1.f - u);
                return (dl * 0.9f * (0.7f + 0.3f * sinf(t * 38.f)) + blub) * env;
            });
            gen(S_BUBBLE, 0.13f, [&](float t, float u) { return sinf(2 * PI * (300.f + 1000.f * u * u) * t) * expf(-t * 26.f) * 0.55f; });  // a bubble: a quick rising bloop
            gen(S_PING, 0.6f, [&](float t, float u) {  // two falling pings with a low thud under them: the lock-on
                const float f = t < 0.11f ? 1320.f : 990.f, lt = t < 0.11f ? t : t - 0.11f;
                return sinf(2 * PI * f * t) * expf(-lt * 10.f) * 0.42f + sinf(4 * PI * f * t) * expf(-lt * 15.f) * 0.1f + sinf(2 * PI * 70.f * t) * expf(-t * 13.f) * 0.5f;
            });
        }
        {  // ---- OLD SNAPJAW's voice: an alligator does not roar like a cat. It bellows: a very low, pulsing note that shakes the water on its back into dancing drops; it
           // hisses, grunts, and slaps its jaws shut. (Each is brought to the common level below.)
            float bph = 0, bl = 0, bn = 0, dd = 0;
            gen(S_GBELLOW, 2.3f, [&](float t, float u) {  // the bellow: a deep note with a fast pulse in it, swelling and falling; a scatter of tiny clicks on top (the dancing water)
                const float env = std::min(1.f, u / 0.2f) * (1.f - powf(u, 3.f));
                const float f = 66.f + 16.f * sinf(PI * u) - 10.f * u;
                bph += 2 * PI * f / rate;
                const float s = 0.6f * sinf(bph) + 0.85f * sinf(2 * bph + 0.4f) + 0.75f * sinf(3 * bph + 1.1f) + 0.55f * sinf(4 * bph) + 0.38f * sinf(5 * bph + 0.7f) + 0.22f * sinf(6 * bph + 1.9f);  // (the upper harmonics carry it on a phone speaker, which has nothing below ~150 Hz)
                const float am = 0.6f + 0.4f * sinf(2 * PI * (23.f + 4.f * u) * t);
                bl += (noise() - bl) * 0.11f;
                const float sub = sinf(0.5f * bph) * 0.3f;
                if ((noise() + 1.f) * 0.5f < 0.0012f * (0.3f + sinf(PI * u))) dd = 0.4f;
                const float dance = noise() * dd;
                dd *= 0.985f;
                return ((s * 0.3f + sub * 0.5f + bl * 1.3f) * am * env) + dance * env * 0.4f;
            });
            float gph = 0, gv = 0, gn = 0, gq = 0;
            gen(S_GROAR, 1.7f, [&](float t, float u) {  // the enraged roar: a rougher, higher note that climbs and breaks up, pushed into distortion
                const float env = std::min(1.f, u / 0.07f) * (1.f - u * u);
                const float f = 80.f + 45.f * sinf(PI * std::min(1.f, u * 1.4f)) - 20.f * u + 4.f * sinf(2 * PI * 7.f * t);
                gph += 2 * PI * f / rate;
                const float saw = fmodf(gph / (2 * PI), 1.f) * 2.f - 1.f;
                gv += (saw - gv) * 0.12f;
                gq += (noise() - gq) * 0.09f;
                gn += (gq - gn) * 0.4f;
                const float x = (gv * 1.3f + sinf(gph) * 0.5f + gn * 1.4f) * (0.6f + 0.4f * sinf(2 * PI * 17.f * t));
                return tanhf(1.8f * x) * env * 0.9f;
            });
            float hv = 0, hph = 0;
            gen(S_GGRUNT, 0.38f, [&](float t, float u) {  // a short low grunt, dropping in pitch, with a puff of breath at the start
                const float f = 135.f - 62.f * u;
                hph += 2 * PI * f / rate;
                const float saw = fmodf(hph / (2 * PI), 1.f) * 2.f - 1.f;
                hv += (saw - hv) * 0.1f;
                return (hv * 1.4f + sinf(hph) * 0.5f) * std::min(1.f, u / 0.06f) * expf(-u * 3.2f) + noise() * expf(-t * 40.f) * 0.18f;
            });
            float sl2 = 0;
            gen(S_HSLAP, 0.32f, [&](float t, float u) {  // the slap of the jaws: a hard crack, a heavy thump under it and a wet tail
                const float n = noise();
                sl2 += (n - sl2) * 0.3f;
                const float crack = (n - sl2) * expf(-t * 60.f) * 1.7f + sinf(2 * PI * 1900.f * t) * expf(-t * 90.f) * 0.7f + sinf(2 * PI * 820.f * t) * expf(-t * 60.f) * 0.5f;  // (the sharp part a small speaker can reproduce)
                return crack + sinf(2 * PI * (150.f * expf(-t * 22.f) + 75.f) * t) * expf(-t * 18.f) * 0.32f + sl2 * expf(-t * 22.f) * 0.4f;
            });
            float dph = 0, dl = 0, dv = 0;
            gen(S_GDEATH, 2.9f, [&](float t, float u) {  // the death bellow: the note sags to nothing, the pulse slows, water gurgles in the throat, a last heavy thud
                const float env = std::min(1.f, u / 0.08f) * powf(std::max(0.f, 1.f - u * 1.15f), 1.4f);
                const float f = 74.f - 48.f * u;
                dph += 2 * PI * f / rate;
                const float saw = fmodf(dph / (2 * PI), 1.f) * 2.f - 1.f;
                dv += (saw - dv) * 0.09f;
                dl += (noise() - dl) * 0.07f;
                const float am = 0.55f + 0.45f * sinf(2 * PI * (20.f - 14.f * u) * t);
                const float bell = (dv * 1.1f + sinf(dph) * 0.6f + dl * 1.1f) * am * env;
                const float gurgle = sinf(2 * PI * (170.f + 520.f * fmodf(t * 8.f, 1.f)) * t) * 0.09f * sinf(PI * u) * (u > 0.15f ? 1.f : 0.f);
                const float thud = t > 2.35f ? sinf(2 * PI * 46.f * (t - 2.35f)) * expf(-(t - 2.35f) * 9.f) * 0.8f : 0.f;
                return bell + gurgle + thud;
            });
        }
        // the voices are made at different strengths: bring them to a common level (the animals' own loudness is set where they are played)
        for (int sid : {S_BITE, S_GROWL, S_HISS, S_RATTLE, S_SCREECH, S_SQUEAL, S_ROAR, S_CROAK, S_BARK, S_GBELLOW, S_GROAR, S_GGRUNT, S_HSLAP, S_GDEATH}) {
            float pk = 0.f;
            for (float x : bank[sid]) pk = std::max(pk, fabsf(x));
            if (pk > 1e-4f) for (float& x : bank[sid]) x *= 0.78f / pk;
        }
    }

    static void cb(void* ud, Uint8* stream, int len) {
        Audio* a = (Audio*)ud;
        float* out = (float*)stream;
        int n = len / (int)sizeof(float);
        for (int i = 0; i < n; i++) out[i] = 0;
        for (int i = 0; i < n; i++) {  // the ambient bed: fade out, switch, fade in
            const float want = a->muted || a->ambWant != a->ambNow ? 0.f : a->ambVolWant;
            a->ambGain += (want - a->ambGain) * 0.00008f;
            if (a->ambWant != a->ambNow && a->ambGain < 0.004f) a->ambNow = a->ambWant, a->aEvAge = 99.f, a->aEvT = 1.f;
            if (a->ambNow != AMB_NONE && a->ambGain > 0.0005f) out[i] += a->ambSample() * a->ambGain * 0.5f;
            a->rainGain += ((a->muted ? 0.f : a->rainWant) - a->rainGain) * 0.00004f;  // fades in and out over about half a second
            if (a->rainGain > 0.0005f) out[i] += a->rainSample() * a->rainGain * 0.5f;
            a->brookGain += ((a->muted ? 0.f : a->brookWant) - a->brookGain) * 0.00006f;  // the brook swells and fades as the hunter walks to and from the water
            if (a->brookGain > 0.0005f) out[i] += a->brookSample() * a->brookGain * 0.5f;
            a->lapGain += ((a->muted ? 0.f : a->lapWant) - a->lapGain) * 0.00005f;  // the lake swells and fades slowly as the hunter walks to and from the shore
            if (a->lapGain > 0.0005f) out[i] += a->lapSample() * a->lapGain * 0.5f;
            a->leafGain += ((a->muted ? 0.f : a->leafWant) - a->leafGain) * 0.00005f;
            if (a->leafGain > 0.0005f) out[i] += a->dripSample() * (0.35f + 0.65f * a->leafGain) * a->leafGain * 0.6f;
        }
        for (auto& v : a->voices) {
            const auto& b = a->bank[v.snd];
            for (int i = 0; i < n; i++) {
                const size_t i0 = (size_t)v.fpos;
                if (i0 + 1 >= b.size()) {
                    v.fpos = (float)b.size();
                    break;
                }
                const float fr = v.fpos - (float)i0;
                out[i] += (b[i0] * (1.f - fr) + b[i0 + 1] * fr) * v.vol;
                v.fpos += v.step;
            }
            v.pos = (size_t)v.fpos;
        }
        for (int i = 0; i < n; i++) out[i] = std::max(-1.f, std::min(1.f, out[i]));
        a->voices.erase(std::remove_if(a->voices.begin(), a->voices.end(), [&](const Voice& v) { return v.pos >= a->bank[v.snd].size(); }),
                        a->voices.end());
    }

    void init() {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
        synth();
        SDL_AudioSpec want{}, have{};
        want.freq = rate;
        want.format = AUDIO_F32SYS;
        want.channels = 1;
        want.samples = 1024;
        want.callback = &Audio::cb;
        want.userdata = this;
        dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (!dev) return;
        ok = true;
        SDL_PauseAudioDevice(dev, 0);
    }
    void play(Sfx s, float vol = 0.7f, float pitchJitter = 0) {
        (void)pitchJitter;
        playPitch(s, vol, 1.f);
    }
    // an interface sound with a touch of random pitch (jitter 0.05 = up to 5% either way), so a run of clicks never sounds identical
    void playUI(Sfx s, float vol = 0.7f, float jitter = 0.04f) {
        uiSeed ^= uiSeed << 13;
        uiSeed ^= uiSeed >> 17;
        uiSeed ^= uiSeed << 5;
        const float r = ((uiSeed & 0xFFFF) / 32768.0f) - 1.0f;
        playPitch(s, vol, 1.f + r * jitter);
    }
    // the same sound higher (pitch > 1) or lower (pitch < 1): a growl from a small cat or a big bear is one sound at two pitches
    std::vector<std::array<float, 3>>* log = nullptr;  // (a test can set this to record what is played: sound, volume, pitch)
    void playPitch(Sfx s, float vol, float pitch) {
        if (log) log->push_back({(float)s, vol, pitch});
        if (!ok || muted) return;
        SDL_LockAudioDevice(dev);
        if (voices.size() < 24) {
            Voice v{(int)s, 0, vol * sfxVol};
            v.step = std::max(0.4f, std::min(3.f, pitch));
            voices.push_back(v);
        }
        SDL_UnlockAudioDevice(dev);
    }
    // choose the ambient bed (AMB_*) and its volume (0..1); the callback cross-fades to it
    void setAmbience(int kind, float vol) {
        if (!ok || (kind == ambWant && vol == ambVolWant)) return;
        SDL_LockAudioDevice(dev);
        ambWant = kind;
        ambVolWant = vol;
        SDL_UnlockAudioDevice(dev);
    }
    // how hard the wind blows (1 = calm); only the wind inside the ambient bed follows it
    void setWind(float lvl) {
        if (!ok || lvl == windLvl) return;
        SDL_LockAudioDevice(dev);
        windLvl = lvl;
        SDL_UnlockAudioDevice(dev);
    }
    // how loud the rain is (0..1); the callback fades to it
    void setLap(float vol) {
        if (!ok || vol == lapWant) return;
        SDL_LockAudioDevice(dev);
        lapWant = vol;
        SDL_UnlockAudioDevice(dev);
    }
    void setLeaf(float vol, float damp) {  // vol: the drip layer; damp: how soaked the wood is (0..1)
        if (!ok || (vol == leafWant && damp == dampWant)) return;
        SDL_LockAudioDevice(dev);
        leafWant = vol;
        dampWant = damp;
        SDL_UnlockAudioDevice(dev);
    }
    void setBrook(float vol) {
        if (!ok || vol == brookWant) return;
        SDL_LockAudioDevice(dev);
        brookWant = vol;
        SDL_UnlockAudioDevice(dev);
    }
    void setRain(float vol) {
        if (!ok || vol == rainWant) return;
        SDL_LockAudioDevice(dev);
        rainWant = vol;
        SDL_UnlockAudioDevice(dev);
    }
    void shutdown() {
        if (dev) SDL_CloseAudioDevice(dev);
        dev = 0;
    }
};
