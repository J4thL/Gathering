// animal_anim.hpp - animation states and clips for animals that have a full animation set (boar, wolf, deer, rabbit, hares, roadrunner, duck, eagle so far).
//
// A species opts in by returning clips from animalClips(kind) and a painter in sprites_boar.hpp style (see buildRichAnimals).
// Every other species keeps the older four-frame walk cycle. The states follow what the animal's AI is doing:
//   idle (standing, grazing), walk (wandering), run (fleeing or charging), attack (the moment a bite lands),
//   hurt (a hit lands), death (one-shot, holds on its last pose as the carcass).
#pragma once
#include "core/anim.hpp"

enum AnimalState { AN_IDLE, AN_WALK, AN_RUN, AN_ATTACK, AN_HURT, AN_DEATH, AN_FLY, AN_TAKEOFF, AN_LAND, AN_EAT, AN_REST, AN_ALERT, AN_COUNT };  // FLY / TAKEOFF / LAND: birds only
constexpr int AN_MAXF = 6;  // most poses any state has

struct AnimalClips {
    int poses[AN_COUNT];
    Clip clip[AN_COUNT];
};

// The calm states every species shares: grazing / pecking (a head going down and up), resting (a slow breath, an ear or tail flick) and
// the startle (head and ears snap up before it bolts: a short one-shot, the AI holds the animal still while it plays).
#define EAT_CLIP Clip::seq({0, 1, 2, 3, 2, 1}, {0.3f, 0.25f, 0.35f, 0.25f, 0.3f, 0.25f}, true)
#define REST_CLIP Clip::seq({0, 1, 0, 2, 0, 1, 0, 3}, {0.7f, 0.6f, 0.7f, 0.25f, 0.7f, 0.6f, 0.7f, 0.25f}, true)
#define ALERT_CLIP Clip::seq({0, 1, 2}, {0.1f, 0.12f, 0.2f}, false)

inline const AnimalClips& quadClipSet() {
    static const AnimalClips C = {
        {6, 6, 5, 5, 4, 6, 0, 0, 0, 4, 4, 3},
        {
            Clip::seq({0, 1, 2, 3, 4, 5}, {0.55f, 0.3f, 0.5f, 0.3f, 0.5f, 0.35f}, true),         // idle: breathing, a head sweep, an ear flick, a tail swish
            Clip::run(0, 6, 0.1f, true),                                                        // walk (played at the pace of the animal's speed)
            Clip::run(0, 5, 0.075f, true),                                                      // run
            Clip::seq({0, 1, 2, 3, 4}, {0.07f, 0.06f, 0.06f, 0.09f, 0.1f}, false),             // attack: rear back, lunge, tusk sweep, recover
            Clip::run(0, 4, 0.085f, false),                                                     // hurt: a red flinch
            Clip::seq({0, 1, 2, 3, 4, 5}, {0.1f, 0.1f, 0.12f, 0.14f, 0.16f, 0.2f}, false),    // death: stagger, fall, lie still
            Clip(), Clip(), Clip(),                                                             // (flight states: birds only)
            EAT_CLIP, REST_CLIP, ALERT_CLIP,
        }};
    return C;
}

// Hoppers (rabbit, hares): idle is sitting up with a nose twitch and a nibble, walk is a small hop, run a long bounding leap.
inline const AnimalClips& hopClipSet() {
    static const AnimalClips C = {
        {4, 6, 6, 1, 4, 6, 0, 0, 0, 4, 4, 3},
        {
            Clip::seq({0, 1, 0, 2, 3, 2, 3, 0}, {0.7f, 0.18f, 0.5f, 0.22f, 0.18f, 0.22f, 0.18f, 0.5f}, true),  // idle: sit, twitch, nibble
            Clip::run(0, 6, 0.085f, true),                                                                       // walk: crouch, push off, rise, peak, fall, land
            Clip::run(0, 6, 0.065f, true),                                                                       // run: the same hop, longer and flatter
            Clip::run(0, 1, 0.1f, false),                                                                        // attack: unused (nothing hopping bites)
            Clip::run(0, 4, 0.085f, false),                                                                      // hurt
            Clip::seq({0, 1, 2, 3, 4, 5}, {0.1f, 0.1f, 0.12f, 0.14f, 0.16f, 0.2f}, false),                     // death
            Clip(), Clip(), Clip(),
            EAT_CLIP, REST_CLIP, ALERT_CLIP,
        }};
    return C;
}

// Birds: idle on the ground (a head bob, a wing ruffle), walk, run (roadrunner sprint), attack (a peck / strike), hurt, death,
// and the three flight states: takeoff (crouch and launch), fly (a wing-beat cycle) and land (wings brake, feet reach down).
inline const AnimalClips& birdClipSet() {
    static const AnimalClips C = {
        {4, 4, 4, 3, 3, 5, 6, 4, 4, 4, 4, 3},
        {
            Clip::seq({0, 1, 0, 2, 0, 3}, {0.5f, 0.22f, 0.6f, 0.22f, 0.5f, 0.26f}, true),       // idle
            Clip::run(0, 4, 0.12f, true),                                                         // walk
            Clip::run(0, 4, 0.07f, true),                                                         // run
            Clip::seq({0, 1, 2}, {0.08f, 0.07f, 0.12f}, false),                                  // attack: peck or strike
            Clip::run(0, 3, 0.09f, false),                                                        // hurt: ruffled, wings out
            Clip::seq({0, 1, 2, 3, 4}, {0.1f, 0.12f, 0.14f, 0.16f, 0.2f}, false),               // death: tumble, wings splay
            Clip::run(0, 6, 0.075f, true),                                                        // fly: a wing-beat cycle
            Clip::seq({0, 1, 2, 3}, {0.09f, 0.09f, 0.1f, 0.1f}, false),                          // take off
            Clip::seq({0, 1, 2, 3}, {0.1f, 0.1f, 0.1f, 0.12f}, false),                           // land
            EAT_CLIP, REST_CLIP, ALERT_CLIP,
        }};
    return C;
}

// Crawlers (rattlesnake, moccasin, lizard, seal): the quadruped's states and pose counts; what the poses are is the painter's business
// (sprites_crawler.hpp). Idle: breathing and flicks; walk: a slither or a scuttle; run: faster and lower; attack: wind up, strike, snap, recover.
inline const AnimalClips& crawlClipSet() {
    static const AnimalClips C = {
        {6, 6, 5, 5, 4, 6, 0, 0, 0, 4, 4, 3},
        {
            Clip::seq({0, 1, 2, 3, 4, 5}, {0.7f, 0.22f, 0.6f, 0.5f, 0.22f, 0.7f}, true),         // idle: breathing, a tongue flick, a slow sway
            Clip::run(0, 6, 0.11f, true),                                                       // walk (played at the pace of the animal's speed)
            Clip::run(0, 5, 0.075f, true),                                                      // run
            Clip::seq({0, 1, 2, 3, 4}, {0.1f, 0.06f, 0.05f, 0.08f, 0.12f}, false),             // attack: wind up, strike, full stretch, snap, recover
            Clip::run(0, 4, 0.085f, false),                                                     // hurt: a flinch
            Clip::seq({0, 1, 2, 3, 4, 5}, {0.1f, 0.1f, 0.12f, 0.14f, 0.16f, 0.2f}, false),    // death: a convulsion, a roll onto the back, a bounce, still
            Clip(), Clip(), Clip(),
            EAT_CLIP, REST_CLIP, ALERT_CLIP,
        }};
    return C;
}

// The alligator: the same states, a slower and heavier pace.
inline const AnimalClips& gatorClipSet() {
    static const AnimalClips C = {
        {6, 6, 5, 5, 4, 6, 0, 0, 0, 4, 4, 3},
        {
            Clip::seq({0, 1, 2, 3, 4, 5}, {0.8f, 0.5f, 0.7f, 0.4f, 0.6f, 0.5f}, true),            // idle: breathing, the jaw easing open, a blink, the tail's twitch
            Clip::run(0, 6, 0.13f, true),                                                       // walk: the high walk
            Clip::run(0, 5, 0.085f, true),                                                      // run: the lizard-gallop
            Clip::seq({0, 1, 2, 3, 4}, {0.14f, 0.07f, 0.06f, 0.1f, 0.16f}, false),             // attack: the head rears, the jaws gape, the lunge, the snap, recover
            Clip::run(0, 4, 0.09f, false),                                                      // hurt
            Clip::seq({0, 1, 2, 3, 4, 5}, {0.12f, 0.12f, 0.14f, 0.16f, 0.18f, 0.2f}, false),   // death
            Clip(), Clip(), Clip(),
            EAT_CLIP, REST_CLIP, ALERT_CLIP,
        }};
    return C;
}

// The crawlers: each has a full set of clips, but is drawn by sprites_crawler.hpp rather than by the rig (so they are not in RICH_KINDS).
constexpr int CRAWLER_KINDS[] = {A_RATTLER, A_MOCCASIN, A_GATOR, A_LIZARD, A_FROG, A_SEAL};
inline const AnimalClips* crawlerClips(int kind) {
    switch (kind) {
        case A_RATTLER: case A_MOCCASIN: case A_LIZARD: case A_SEAL: return &crawlClipSet();
        case A_GATOR: return &gatorClipSet();
        case A_FROG: return &hopClipSet();
        default: return nullptr;
    }
}

// every species that has a full animation set (all the four-legged ones, the hoppers and the birds; the crawlers have their own, see crawlerClips)
constexpr int RICH_KINDS[] = {A_BOAR, A_WOLF, A_DEER, A_RABBIT, A_HARE, A_SNOWHARE, A_ROADRUNNER, A_DUCK, A_EAGLE,
                              A_FENNEC, A_COYOTE, A_DUNELION, A_MARSHDEER, A_PANTHER, A_ARCTICFOX, A_REINDEER, A_MOOSE, A_LYNX, A_POLARBEAR, A_GOAT, A_BIGHORN, A_MARMOT, A_MTLION};

// Clips for the species that have a full animation set; nullptr for the others (they keep the four-frame walk cycle).
inline const AnimalClips* animalClips(int kind) {
    switch (kind) {
        case A_BOAR: case A_WOLF: case A_DEER: case A_FENNEC: case A_COYOTE: case A_DUNELION: case A_MARSHDEER: case A_PANTHER: case A_ARCTICFOX:
        case A_REINDEER: case A_MOOSE: case A_LYNX: case A_POLARBEAR: case A_GOAT: case A_BIGHORN: case A_MARMOT: case A_MTLION: return &quadClipSet();
        case A_RABBIT: case A_HARE: case A_SNOWHARE: return &hopClipSet();
        case A_ROADRUNNER: case A_DUCK: case A_EAGLE: return &birdClipSet();
        default: return nullptr;
    }
}

// The clips of any species that has an animated body, rig-drawn or crawler: what the AI needs to time its attacks and what the renderer needs to pick a pose.
inline const AnimalClips* animClipsFor(int kind) {
    if (const AnimalClips* c = animalClips(kind)) return c;
    return crawlerClips(kind);
}
