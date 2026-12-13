// game.hpp - entities and the Game class.
#pragma once
#include <deque>
#include <climits>
#include <ostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <functional>
#include <vector>
#include "core/audio.hpp"
#include "core/settings.hpp"
#include "core/ui_style.hpp"
#include "items/inventory.hpp"
#include "animals/mounts.hpp"
#include "npcs/quests.hpp"
#include "npcs/chapters.hpp"
#include "art/sprites.hpp"
#include "world/world.hpp"
#include "world/forest_atmos.hpp"
#include "world/bush_react.hpp"
#include "gathering/resources.hpp"
#include "player/skills.hpp"
#include "world/spawns.hpp"
#include "combat/monsters.hpp"
#include "farming/homestead.hpp"
#include "combat/effects.hpp"
#include "combat/melee.hpp"
#include "animals/bosses.hpp"

// ----------------------------------------------------------------- palette
const u32 C_TEXT = HEX(0xf3e9d2), C_DIM = HEX(0xa8977a), C_GOLD = HEX(0xf2c94c), C_RED = HEX(0xe8605a),
          C_GREEN = HEX(0x86d85e), C_BLUE = HEX(0x7ab8f0), C_ORANGE = HEX(0xf0953a);
const u32 UI_BG = HEX(0x2b1d12), UI_MID = HEX(0x4a3524), UI_BORDER = HEX(0x140d07), UI_BTN = HEX(0x6a4a2a),
          UI_BTN_HOV = HEX(0x92693a), UI_BTN_OFF = HEX(0x3a2d22);

inline std::string S(int v) { return std::to_string(v); }

struct Input {
    float mx = 200, my = 112;
    bool l = false, lPressed = false, lReleased = false;
    bool up = false, down = false, left = false, right = false, sprint = false, e = false;
    bool ePressed = false, escPressed = false, tabPressed = false, enterPressed = false, bandage = false;
    bool upPressed = false, downPressed = false, leftPressed = false, rightPressed = false;  // arrow-key presses, for the menus
    int selectKey = -1, wheel = 0;
    bool mapToggle = false, helpToggle = false, invToggle = false;
    bool buildToggle = false, rotPressed = false, delPressed = false, rPressed = false, mountPressed = false, commandPressed = false, dodgePressed = false, melee = false;  // melee: right mouse button or the melee key is held  // B build menu, R rotate, X demolish, right mouse button
    bool uiClick = false;  // mouse click latched for UI buttons; cleared after each rendered frame
};

enum Act { ACT_ROAM, ACT_SLEEP, ACT_GRAZE, ACT_DRINK, ACT_FORAGE, ACT_PATROL, ACT_LEAVE, ACT_COUNT };  // what a routine animal is up to
enum Hour { H_DAWN, H_DAY, H_DUSK, H_NIGHT };
enum AState { AS_WANDER, AS_FLEE, AS_CHASE, AS_FEED, AS_REST, AS_HUNT };  // AS_HUNT: a predator stalking prey (AS_CHASE is after the hunter)
// A townsperson strolling the cobbled town outside the buildings. Purely ambient: nothing is saved, nobody needs to be talked to.
struct Villager {
    V2 pos, target;
    int look = 0;        // which of the five people (sprites_interior.hpp: villagerLook)
    float idleT = 0;     // > 0: standing still
    float animT = 0;     // walk cycle clock
    float sayT = 0;      // > 0: the speech bubble is showing
    float chatCd = 0;    // time before this person may speak again
    int sayIdx = 0;      // which line
    bool moving = false;
    bool hasTarget = false;
    bool faceLeft = false;
    int view = 0;        // 0 front (walking down the screen), 1 back (up), 2 side (the picture faces right; faceLeft mirrors it)
};

// chase limits: an aggressive animal gives up after its chase timer (about 12 s) or CHASE_RANGE pixels from where the chase began, then
// ignores the hunter for CHASE_COOLDOWN seconds; a wounded animal bleeds for BLEED_TIME seconds
constexpr float CHASE_RANGE = 170.f, CHASE_COOLDOWN = 8.f, BLEED_TIME = 5.f, BLEED_FRAC = 0.04f;
// hit-and-run ambushers (BH_HITRUN, the rattlesnake): the strike goes off inside AMBUSH_STRIKE x its notice range, it warns inside AMBUSH_WARN x, a lunge
// reaches AMBUSH_LUNGE pixels at most, and after a strike it backs off for AMBUSH_BACKOFF seconds and ignores the hunter for AMBUSH_CALM more
constexpr float AMBUSH_STRIKE = 0.5f, AMBUSH_WARN = 0.9f, AMBUSH_LUNGE = 70.f, AMBUSH_BACKOFF = 1.4f, AMBUSH_CALM = 3.f;
// a rattlesnake does not run from a hunting predator (the roadrunner): it lies where it is and strikes at it, every AMBUSH_DEFEND_CD seconds at most; a roadrunner is quick,
// so only AMBUSH_DEFEND_HIT of the strikes land, and a hunter that is stung breaks off the hunt
constexpr float AMBUSH_DEFEND_HIT = 0.2f, AMBUSH_DEFEND_CD = 2.f, AMBUSH_DEFEND_REACH = 18.f;  // a bleeding animal loses BLEED_FRAC of its health each second

// A footprint (game_prints.cpp): a fixed pool, at most FOOT_PER_WALKER of them per walker (the hunter is owner 0, an animal its index + 1)
constexpr int FOOT_POOL = 96, FOOT_PER_WALKER = 10;
constexpr float FOOT_LIFE = 3.6f;  // seconds until a print is gone
struct Footprint {
    float x = 0, y = 0, age = FOOT_LIFE;  // age >= FOOT_LIFE: the slot is free
    int owner = -1;
    uint8_t kind = 0;
    int8_t dx = 1, dy = 0;
};

struct Animal {
    int kind = 0, variant = 0;
    int biome = 0;  // the biome it lives in; animals don't wander across biome borders
    V2 pos, vel, kb;
    V2 fpPrev;  float fpAcc = 0;  bool fpL = false, fpInit = false;  // footprints (game_prints.cpp)
    V2 printAt;            // where it last left a track (game_tracks.cpp)
    float scoutT = 0.f;    // seconds left that the companion's scouting marks it on the minimap
    int hp = 1, maxhp = 1;
    bool dead = false;
    bool tracked = false;  // a wounded quarry that bled out of sight: its carcass is marked on the maps until the hunter finds it
    float deadT = 0;
    int face = 1;
    AState st = AS_WANDER;
    float stT = 0, idleT = 0, animT = 0, flash = 0, atkCd = 0, hpShow = 0, bias = 1, noticeT = 0;
    V2 target;
    int remain[M_COUNT] = {0};
    int totalRemain = 0;
    float fade = 1;  // carcass fade-out
    float bodyH = 6;
    bool gone = false;
    int tier = 0;         // 0 common .. 3 legendary (see fauna.hpp)
    float scale = 1.f;    // body scale (tier)
    float air = 0.f;      // height above the ground (flyers)
    float sub = 0.f;      // 0..1: how far an alligator lies under the murk (drawn only: it surfaces when it hunts, is hurt or leaves the water)
    // ---- animation (only used by species with a full animation set, see animal_anim.hpp)
    Animator anim;
    int face8 = F_E;      // 4-way facing
    float atkT = 0;       // > 0 while the attack animation plays
    float huntCd = 0;     // predators: time before it hunts again after a hunt
    float calmT = 0;      // after giving up a chase it ignores the hunter for a while (it cannot be re-triggered at once)
    float bleedT = 0;     // > 0 while a wounded animal bleeds: it leaves a blood trail and loses health
    float bleedTick = 0;  // seconds until the next bit of bleeding damage
    bool bleedByHunter = true;  // who made the wound (the kill counts for the hunter only when the hunter did)
    V2 chaseFrom;         // where the current chase began (the chase has a range limit)
    bool chasing = false;
    bool fleeAnimal = false;  // fleeing from a predator (at threat) instead of from the hunter
    V2 threat;
    float alertT = 0;     // > 0 while a startled animal freezes and looks before it bolts (the alert animation)
    float hurtT = 0;      // > 0 while the hurt animation plays
    int boss = 0;                      // 0 = ordinary; biome + 1 for the boss of that biome (animals/bosses.hpp)
    int bossAct = 0, bossCalls = 0;    // BossPhase (combat/boss_moves.hpp): idle, prep, warn, exec, recover; how many times it has called its pack
    int bossMove = 0, bossLast = -1, bossStep = 0;  // the attack now playing (BossMove), the one before, and a counter inside it (combo hit, meteor)
    float bossT = 0, bossCd = 3.f, busyT = 0, bossAux = 0;  // seconds left in the phase; wait until the next attack; busyT freezes the ordinary AI while an attack plays
    bool bossHit = false, bossEnr = false;  // the attack has landed already; the boss is enraged
    float bossHeal = 0.f;              // health a boss that went home to its lair has recovered but not yet been given (whole points are added)
    V2 bossDir, bossTgt;               // where it aimed when the warning began (the hunter can sidestep it); a leap's landing spot
    float stunT = 0, fearT = 0, poisonT = 0, poisonTick = 0;  // status effects (combat/effects.hpp): frozen / bolting from the hunter / losing health
    // ---- daily routine (the home forest's four species, see game_animals.cpp): where it sleeps, drinks, and what it is up to
    V2 bed, drink;            // its sleeping place (a sheltered spot) and its watering place; chosen when first needed
    bool hasBed = false, hasDrink = false;
    int act = 0;              // ACT_*: what it is doing now (the debug overlay shows it)
    bool actArrived = true;   // it has reached the place of the current act (false: still on its way)
    bool leaving = false;     // surplus for this hour: it walks home to its bed and is gone once out of sight
    // ---- wolf and coyote packs (see spawnPack, streamSpawns): a pack is 3-5 wolves (2-3 coyotes) with one leader; the others keep to it, flank the hunter, and scatter if it falls
    int pack = -1;            // the pack's id (-1: a lone wolf, or not a wolf)
    bool leader = false;
    int packSlot = 0;         // its place in the pack (it keeps to this side of the leader)
    float flankSide = 1.f;    // +1 / -1: which side of the hunter it circles to
    float regenAcc = 0;       // a hurt animal asleep at its bed slowly heals
    bool backOff = false;     // an ambusher (BH_HITRUN) that has struck: it slides back from the hunter at a crawl and coils up again
    float sfxCd = 0;          // time before this animal makes another sound (so a chase is not one long cry)
    int divePh = 0;           // a dive-bomber (BH_DIVEBOMB): 0 circling above the hunter, 1 diving at it, 2 climbing away
    float diveT = 0, diveSide = 1.f;  // time left in the phase, and which way it circles
    V2 diveTo;                // where the hunter was when the dive began
    bool warned = false;      // an ambusher has already rattled its warning at the hunter this time (reset when the hunter leaves)
};

struct Player {
    V2 pos, kb, iceV;  // iceV: momentum while sliding on ice
    int dir = 0;          // 4-way facing kept for placement and the salon: 0 down, 1 up, 2 side (see flip); derived from face8
    bool flip = false;
    float animT = 0;
    int face8 = F_S;      // 4-way facing (anim.hpp)
    Animator anim;        // the hunter's current animation (state HState), driven by Game::updateHunterAnim
    float farmT = 0;      // > 0 while a farm tool / seeds are being worked on the soil (FARM_SWING_T long)
    int farmType = -1;    // what is being worked: a ToolType (hoe, can, sickle) or HAND_SEED0 + crop for seeds
    bool farmNew = false; // a swing just began (restarts the pose clip)
    V2 farmAt;            // the tile being worked, in world pixels (which side the tool swings to)
    float useT = 0;       // > 0 while using an item (bandage, food): plays the use animation
    float animSince = 99; // sinceHurt as last seen by the animator, to notice a new hit
    float hp = 100, maxhp = 100, stamina = 100;
    bool exhausted = false;
    float rollT = 0, rollCd = 0;  // dodge-roll: seconds left rolling / until the next roll is allowed
    V2 rollDir;
    bool sprinting = false, walking = false;  // this frame: animals hear a sprint from further off and notice a walker sooner than a still hunter
    float staDelay = 0;
    float charge = 0;
    bool charging = false;
    int bagQ = 0;  // quality of the worn bag (items/quality.hpp)
    int hotSel = -1;      // the hotbar slot selected by the wheel / key (-1 = none)
    int hand = -1;        // the farm tool type (TT_HOE / TT_CAN / TT_SICKLE) held in hand via its hotbar key, -1 = a weapon is in hand
    float cd = 0, invuln = 0, sinceHurt = 99;
    float meleeT = 0, meleeDur = 0.4f, meleeHold = 0, meleeComboT = 0;  // melee swing (combat/melee.hpp)
    int meleeStep = 0;
    bool meleeHeavy = false, meleeStruck = false, meleePrev = false;
    V2 meleeAim;
    int coins = 0;
    HunterLook look;      // appearance (salon.cpp): hairstyle, hair colour, skin, tunic
    Inventory inv;  // everything the hunter carries: always 100 slots, limited by weight (the worn bag sets the limit)
    int worn[EQ_COUNT] = {-1, -1, -1, -1, -1, -1, -1, -1};  // worn carried gear (item ids) by EqSlot: like the bag it is out of the pack while worn
    int wornQ[EQ_COUNT] = {0, 0, 0, 0, 0, 0, 0, 0};
    bool toolManual[TT_COUNT] = {false, false, false, false, false, false, false};  // axe / pickaxe: true = the hunter chose (or took off) the tool, false = the best one in the pack is used
    int bag = -1;   // the worn bag (a PackId), -1 = none; it is not in the inventory while worn and its weight does not count
    int tool[TT_COUNT] = {-1, -1, -1, -1, -1, -1, -1};  // equipped farming tools (a ToolId) by ToolType: only TT_HOE / TT_CAN / TT_SICKLE are used; like the bag they are not in the inventory while equipped
    int hot[HOT_N] = {-1, -1, -1, -1, -1, -1, -1, -1};  // hotbar: the item equipped in each quick slot (item id), -1 = empty
    int sel = 0;
    int up[U_COUNT] = {0};  // legacy: only read from old saves, which are turned into worn armor / boots / a worn bag on load
    SkillSet sk;  // skill XP (skills.hpp); saved as "skill <key> <xp>" lines
    float gatherT = 0;
    float impactT = 0;    // > 0 for a moment after a harvest swing lands: the hunter shows the recovery pose
    bool gathering = false;
    float swiftT = 0, nightT = 0;  // velvet tonic (faster) / nightsight tonic (see in the dark); not saved
    float warmT = 0, coolT = 0;  // seconds left of a warm brew (no cold drain) / cactus water (no heat drain); not saved
    float pickT = 0;              // hold-E progress for picking up a placed campfire
    float gatherSfx = 0;
    bool dead = false;
    float deadT = 0;
    float throwAnim = 0;
    V2 aim = V2(1, 0);
    // read-only views of what is in the inventory
    int mat(int m) const { return inv.count(itemMat(m)); }
    int wpn(int w) const { return inv.count(itemWpn(w)); }
    int ammo(int a) const { return inv.count(itemAmmo(a)); }
    int bandages() const { return inv.count(ITEM_CONS0 + C_BANDAGE); }
    bool has(int carried) const {  // carried gear is active only while it is worn
        for (int i = 0; i < EQ_COUNT; i++)
            if (worn[i] == itemCarry(carried)) return true;
        return false;
    }
    // the armor and boots are whatever is worn in the BODY / FEET slots (0 = none): tier 1-8 / 1-3 and their quality
    int armorLv() const { return worn[EQ_BODY] >= 0 && item(worn[EQ_BODY]).kind == IK_CARRIED ? armorLevelOf(item(worn[EQ_BODY]).ref) : 0; }
    int bootsLv() const { return worn[EQ_FEET] >= 0 && item(worn[EQ_FEET]).kind == IK_CARRIED ? bootsLevelOf(item(worn[EQ_FEET]).ref) : 0; }
    int armorQ() const { return armorLv() > 0 ? wornQ[EQ_BODY] : 0; }
    int bootsQ() const { return bootsLv() > 0 ? wornQ[EQ_FEET] : 0; }
    void setArmor(int lv, int q = 0) { worn[EQ_BODY] = lv > 0 ? itemCarry(CG_ARMOR1 + std::min(8, lv) - 1) : -1; wornQ[EQ_BODY] = lv > 0 ? q : 0; }  // wear armor tier lv (0 = none)
    void setBoots(int lv, int q = 0) { worn[EQ_FEET] = lv > 0 ? itemCarry(CG_BOOTS1 + std::min(3, lv) - 1) : -1; wornQ[EQ_FEET] = lv > 0 ? q : 0; }
    int bagUsed() const { return inv.usedSlots(); }  // slots in use
    int bagCap() const { return inv.capacity(); }   // always 100
    int mountKg = 0;  // extra carrying capacity while riding a mount
    int masteryKg = 0;  // extra carrying capacity from mastered biomes (npcs/chapters.hpp; set from Game::masteryMask)
    int carryLimit() const { return (bag >= 0 ? (int)lroundf(PACK_CARRY_KG[bag] * qualityDef(bagQ).stat) : BASE_CARRY_KG) + mountKg + RANK_CARRY_KG * sk.rank() + (has(CG_PORTERBELT) ? 25 : 0) + masteryKg; }  // kg (+ the hunter rank)
    void syncPack() { inv.maxWeight = (float)carryLimit(); }  // call after the worn bag changes
    int hotSlotOf(int itemId) const {
        for (int i = 0; i < HOT_N; i++)
            if (hot[i] == itemId) return i;
        return -1;
    }
    bool equippedWpn(int w) const { return hotSlotOf(itemWpn(w)) >= 0; }
};

struct Proj {
    V2 pos, dir, last;
    float speed, travelled, range, angle, spin, dmg;
    int wpn;
    bool crit;
    int ammo = -1;  // >= 0: an arrow / bolt fired from a launcher
    int q = 0;      // quality of the thrown weapon / launcher
    int aq = 0;     // quality of the arrow / bolt
};
// one full day-night cycle in real seconds (dayT / DAY_LEN is the day count; tod() is the fraction through it)
constexpr float DAY_LEN = 600.f;
// who asks for an order: the six town buildings (BLD_*), the four market stalls and Elder Holt (the festival order)
enum OrderClient { CL_SMITH = 0, CL_TANNER, CL_WORKSHOP, CL_STORE, CL_FLOWER, CL_SALON, CL_PRODUCE, CL_CLOTH, CL_BAKERY, CL_HERBS, CL_ELDER, CL_COUNT };
enum OrderKind { OK_NORMAL = 0, OK_RUSH, OK_FESTIVAL };
struct FestivalGift { int mat, n; };   // the keepsake Elder Holt gives for the festival order: a rarer thing each week
FestivalGift festivalGift(int day);
const char* orderClientName(int c);   // "BLACKSMITH" ... (game_economy.cpp)
const char* orderClientTag(int c);    // the short form for the order rows ("SMITH", "BAKERY")
constexpr float RUSH_END = 0.5f;      // a rush order can be filled until the day is this far through (dusk: tod() is 0 at dawn)
// how long things lie around before they are gone (seconds); the last DESPAWN_WARN seconds they blink
constexpr float THROWN_LIFE = 300.f;         // a thrown weapon or an arrow
constexpr float DROP_LIFE = 600.f;           // a stack the hunter dropped (or a baby a kill left)
constexpr float CORPSE_LIFE = 180.f;         // a carcass; a legendary one lasts CORPSE_LIFE_LEGEND
constexpr float CORPSE_LIFE_LEGEND = 300.f;
constexpr float DESPAWN_WARN = 20.f;
inline bool despawnBlink(float timeAcc) { return (int)(timeAcc * 5.f) & 1; }  // true on the "off" beat

struct GroundItem {
    V2 pos;
    int wpn;
    float angle, t;
    int ammo = -1;  // >= 0: a recovered arrow / bolt lying on the ground (wpn is then unused)
    int item = -1;  // >= 0: a stack the hunter dropped (any item id, `n` pieces); wpn / ammo are then unused
    int n = 0;
    float lock = 0; // seconds before a dropped stack can be picked up again (so it is not grabbed back at once)
    int q = 0;      // quality of the item(s)
};
// What an animal sounds like (game_animals.cpp): the base sounds for being startled, for biting, for being hurt and for dying (-1: none), and the pitch and loudness that suit it.
struct AVoice {
    int alert, attack, hurt, death;
    float pitch, vol;
};
AVoice animalVoice(int kind);
struct Part {
    float x, y, z, vx, vy, vz, life, max;
    u32 col;
    int size;
    bool grav;
};
struct Ripple {  // a ring spreading over water; t < 0 is a delay before it begins
    float x, y, t, max;
    float scale = 1.f;  // 1: a seal's ring; the swamp boss's dive and eruption throw much wider ones
    bool murk = false;  // drawn in the swamp's olive whatever the ground under it is (the boss's dive opens a pit of murk wherever it is)
};
struct FText {
    V2 p;
    std::string s;
    u32 col;
    float t, life;
};
struct Decal {
    V2 p;
    int size;
    float t, life;
};
struct Msg {
    std::string s;
    u32 col;
    float t;
    int n = 1;  // how many times in a row this same message was posted (shown as "x3")
};
struct Fly {
    float x, y, ph, sp;
};
struct Flake {  // screen-space weather particle (snow / blown sand / gnats / wind dust)
    float x, y, vx, vy, ph, sz;
};
constexpr int DROP_ICON = 10;  // pixels a dropped stack's icon is drawn at in the world (the item icons are 16 px)
// dodge-roll: a short burst in the movement direction (or back from the aim when standing still) with i-frames; it costs stamina
constexpr float DODGE_TIME = 0.30f, DODGE_SPEED = 190.f, DODGE_COOLDOWN = 0.9f, DODGE_COST = 22.f, DODGE_GRACE = 0.08f;
// an animal's track: fresh ones are easy to see; the Tracking skill lets the hunter see them from farther and keeps them longer
struct Track {
    V2 p;
    int kind;
    float t, life;
    bool read;  // the hunter has already studied this one (pays Tracking XP once)
};
constexpr float TRACK_STEP = 13.f, TRACK_LIFE = 40.f, TRACK_SIGHT = 70.f, TRACK_SPAWN_RANGE = 340.f;
constexpr size_t TRACK_MAX = 400;
constexpr int FLAKES_CALM = 110;  // particles in the air on a calm day
constexpr int FLAKES_MAX = 260;   // ... and in a sandstorm / blizzard (the pool; Game::activeFlakes says how many are in use)

struct VisEntry;  // world/light_vis.hpp

// a source of light for game_light.cpp: pool of light with radius r, strength k (0..1), tint tone (0 = flame, 1 = cold, 2 = player)
struct LightSrc {
    float x, y, r, k;
    int tone;
    bool occl;  // tall things (buildings, rocks) cast shadows from it
    bool night;  // only lit at night (windows, lamps), otherwise always (fires)
    bool south = false;  // lights only the ground south of it (a window on a house front: nothing leaks through to the back)
    float edge = 0.f;    // 0 = a soft pool; towards 1 = a pool with a clear rim you can read the radius from (fires), drawn by day too
    float r0 = 0.f;      // the radius before the flicker (set when the frame's lights are gathered; the visibility tables are cut at this and kept between frames)
    float cr = -1.f, cg = 0.f, cb = 0.f;  // the colour of the light (0..1 each); cr < 0 = chosen from tone (see lightRGB in game_light.cpp)
    float glow = 0.f;     // > 0: a warm glow sprite is drawn on this light, this strong (0..1); its size follows the light's radius
    float glowDay = 0.f;  // how much of that glow is still there by day (0 = night only)
};

// harvest state of one resource (see gathering.cpp): hits already landed, regrow timers, a little shake when struck
struct HState {
    uint8_t done = 0;   // swings landed so far
    bool gone = false;  // finished: shown as a stump / rubble / stub until it regrows
    float t = 0;        // gone: seconds until it starts to regrow; damaged: seconds since the last hit
    float fade = 0;     // regrowing: seconds of sprout left
    float shake = 0;
    uint8_t stage = 255;  // an ice spike that has come back: the size it has grown to so far (255 = full size)
    float gt = 0;         // ... and the seconds towards the next size
};
struct HTarget {
    bool valid = false;
    bool node = false;  // world.nodes (true) or world.props (false)
    int idx = -1, res = -1;
    V2 pos;             // where the resource is (aim point)
    float dist = 0;
    int key() const { return valid ? (node ? (1 << 28) : 0) | idx : -1; }
};
constexpr int CHEST_SLOTS = 100, MAX_STRUCTS = 16;
constexpr float CHEST_KG = 400.f;       // what a chest holds in weight (100 slots always; the weight is the limit)
constexpr float PLACE_REACH = 72.f;     // how far from the hunter the cursor can put a campfire / chest down
constexpr int INV_COLS = 10;  // the pack screen draws its 100 slots as 10 columns x 10 rows
// things the hunter builds: campfires (smelting, cooking, warmth, light) and storage chests
struct Structure {
    int kind = PL_CAMPFIRE;
    int tx = 0, ty = 0;
    Inventory inv{CHEST_SLOTS, CHEST_KG / OVERLOAD_MAX};  // chests only: 100 slots and a hard weight limit of CHEST_KG
    V2 pos() const { return V2(tx * TS + 8.f, ty * TS + 12.f); }
};

enum State { ST_TITLE, ST_PLAY, ST_SHOP, ST_PAUSE, ST_QUEST, ST_INVENTORY, ST_CHEST, ST_SERVICE,
               ST_BUILD, ST_ANIMAL, ST_MAP, ST_GATE, ST_SETTINGS, ST_HELP, ST_MACHINE };  // the Homestead's menus (homestead_ui.cpp)

// seasons: a week of days each (a day is DAY_LEN seconds), spring first. They change how many animals roam, which pelts and fat a kill gives,
// how often storms come and the colour of the light (game_light.cpp, game_animals.cpp, game_logic.cpp).
enum Season { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER, SEASON_COUNT };
static const char* const SEASON_NAME[SEASON_COUNT] = {"SPRING", "SUMMER", "AUTUMN", "WINTER"};
constexpr int SEASON_DAYS = 7;
constexpr int COMPANION_LEVELS = 5;
constexpr int COMPANION_BOND_AT[COMPANION_LEVELS] = {0, 25, 80, 200, 450};  // kills made with it close by, per level
constexpr float COMPANION_DAMAGE_PER_LEVEL = 0.02f;                           // weapon damage it adds per level (level 1 = +2% ... level 5 = +10%)
constexpr int KING_TIER_COINS = 300;  // bonus coins per tier for slaying a stronger king (a repeatable payout, so kept modest)
constexpr int KING_TIERS = 4;     // the Frostbound King's strongest return (tier 4)
constexpr int TROPHY_COUNT = 12;  // see bestiary.cpp

// ---- weather kinds and their tuning (Game::updateLight picks one per area; a kind only blows where its biomes are)
enum WeatherKind { WX_CLEAR, WX_STORM, WX_SANDSTORM, WX_BLIZZARD, WX_COUNT };
// The weather follows a fixed schedule: the clock is cut into WX_CELL-second cells and, per kind, the world seed and the cell number
// decide whether an event happens in that cell, when it starts and how long it lasts (Game::weatherAt). So the same save always
// has the same weather at the same time: reloading cannot dodge a storm, and nothing needs to be stored.
constexpr float WX_CELL = 360.f;
// bare ground that the rain darkens (Game::wet) and makes a little slippery; mud, sand, snow, water and floors indoors do not
inline bool wetGroundTile(int t) {
    return t == T_GRASS || t == T_DARK || t == T_DIRT || t == T_STONE || t == T_COBBLE || t == T_LEAF || t == T_MOSS || t == T_NEEDLES || t == T_ROOTS;
}
struct WeatherDef {
    float durLo, durHi;  // how long it lasts (s)
    float chance;        // chance that a cell holds one
    float lead;          // seconds of drizzle / build-up before it reaches full strength
};
inline constexpr WeatherDef WEATHER[WX_COUNT] = {
    {0, 0, 0, 0},             // clear
    {40, 90, 0.85f, 15},      // rain storm (home forest, homestead, swamp, mountains): starts as drizzle
    {35, 75, 0.85f, 0},       // sandstorm (desert)
    {35, 75, 0.85f, 0},       // blizzard (snowfields)
};

struct Game {
    // platform
    SDL_Window* win = nullptr;
    SDL_Renderer* ren = nullptr;
    SDL_Texture* canvas = nullptr;
    SDL_Texture* miniTex = nullptr;
    float presScale = 3, offX = 0, offY = 0;
    bool running = true;
    bool fullscreen = false;
    int winW = 1200, winH = 675;  // the windowed size, remembered in settings.txt (with fullscreen) and restored at start-up
    float winSaveT = -1.f;        // > 0: the window was just resized; settings are written when this runs out
    bool packSkin = false;  // while the pack is drawn: tan and copper panels with dark text (the inventory look), applied by panel/button/text
    struct SkinScope {  // switches the pack skin on for a scope
        bool& f;
        explicit SkinScope(bool& flag) : f(flag) { f = true; }
        ~SkinScope() { f = false; }
    };
    u32 skinFill(u32 c) const;  // a panel fill in the pack skin (unchanged when the skin is off)
    // content
    Assets A;
    Audio audio;
    World world;
    Input in;
    State state = ST_TITLE;
    Player p;
    std::vector<Animal> animals;
    std::vector<Track> tracks;
    float trackReadCd = 0.f;
    void updateTracks(float dt);   // animals leave tracks; the hunter reads them (game_tracks.cpp)
    void drawTracks();
    std::vector<GroundItem> items;
    std::vector<Proj> projs;
    std::vector<Part> parts;
    std::vector<Part> spin;  // snowfield wind effects: spindrift off the ridges, puffs shaken from the pines (updateSnowFx)
    std::vector<Part> smoke;  // snowfield warmth: smoke from the hut's chimney and the campfires (updateSnowFx); Part::size = the widest the puff grows
    std::vector<Ripple> ripples;
    std::vector<FText> ftexts;
    std::vector<Decal> decals;
    std::deque<Msg> msgs;
    std::vector<Fly> flies;
    std::vector<Flake> flakes;
    int activeFlakes() const { return FLAKES_CALM + (int)((FLAKES_MAX - FLAKES_CALM) * std::min(1.f, std::max(0.f, galeK))); }  // a gale fills the air
    // the wind: ONE value that everything reads (updateWeather). It always blows towards +x (east). wind 0..2 is its strength, windGust 0..1 the
    // current surge, windT is the clock the trees and grass sway by (it runs faster in a gale), rainDrift how far the rain has been carried sideways.
    float wind = 0.2f, windGust = 0.5f, windT = 0, rainDrift = 0;
    // the wind blows towards windDir (a unit vector; windAng is its angle). It turns slowly and unevenly over time: the rain, the snow, the dust and the
    // clouds drift with it, a hunter's scent is carried along it (sightFactor) and the clock panel shows it. cloudOfs is how far the clouds have been carried.
    float windAng = 0.38f;
    float windForce = -1.f, windAngForce = -100.f;  // (tests and screenshots: a fixed wind strength / direction instead of the weather's; negative / -100: not used)
    V2 windDir = V2(0.93f, 0.37f), cloudOfs = V2(0.f, 0.f);
    float wet = 0;  // 0..1 how soaked the ground is: builds up in a storm (20 s), dries over about 90 s afterwards (darker ground, a little slippery)
    Rng rng{20261024};
    Rng frng{424243};  // wildlife extras (tiers, forms of new species, rest/feed) - the original rng sequence is untouched
    float legCool = 120.f, spawnT = 0.f, noAmmoT = 0.f;
    float legPity = 0.f;  // bad-luck protection for legendary spawns (fauna.hpp: LEGEND_PITY_STEP)
    int shopScroll = 0;  // first visible row of the General Store BUY list
    int invAmt = 1, invAmtSlot = -1, invDrag = -1, invDragX = 0, invDragY = 0;  // pack slider amount; slot being dragged (and where the press began)
    bool invAmtDrag = false, invDragMoved = false;
    int invTab = 0, invSel = 0;   // inventory screen: 0 = backpack, 1 = crafting, 2 = skills, 3 = bestiary, 4 = journal; selected slot
    // gathering (gathering.cpp)
    std::vector<HState> propSt, nodeSt;  // one per world.props / world.nodes entry
    std::vector<int8_t> propRsId;        // ResId of each prop, -1 = scenery
    std::vector<int> hActive;            // encoded ids (node flag | index) of resources that are damaged, gone or regrowing
    int hvKey = -1;                      // the resource the current swing belongs to
    float hvMsgT = 0;                    // rate limit for "need a better tool" messages
    Rng grng{909091};                    // gathering rolls and particles: its own stream, so the hunting sequence is untouched
    // crafting screen (crafting.cpp)
    int sellScroll = 0, invFilter = 0;  // shop SELL list scroll; pack filter chip (0 all, 1 materials, 2 weapons, 3 tools, 4 supplies)
    int craftCat = -1;                   // category filter, -1 = all
    int craftScroll = 0;
    int craftSel = -1;                   // the recipe picked in a station's crafting panel
    void drawStationCraft(int X, int Y, int W, int H);  // the smith / leather / workshop panel: recipe grid, ingredients and CREATE, description
    bool craftOnly = false;              // show only what can be made right now
    // structures (structures.cpp)
    std::vector<Structure> structs;
    int chestOpen = -1;
    int chestSel = 0;
    bool navPrev[4] = {false, false, false, false};
    struct LoadReport {
        int version = 0;       // save format that was read (0 = nothing recognisable)
        bool migrated = false;  // true when a version 1 save was converted
        int unknown = 0;       // items in the file this game does not know (skipped)
        int dropped = 0;       // items that did not fit in the inventory (should stay 0)
    } loadReport;
    float spCool[A_COUNT] = {0};
    int spawnStat[A_COUNT][4] = {{0}};  // spawns per species and tier (for the --wildlife test)
    Rng brng{616161};     // what bushes shed and how long a flushed hare runs: its own stream, so brushing a bush never moves the hunting or wildlife sequences
    Rng snowRng{515151};  // the snowfield's wind effects only, like wrng
    Rng wrng{777001};  // weather only, so biome effects never disturb the gameplay random sequence
    int lastStep = 0;  // the walk-cycle half-step the last footstep sound was played for
    float timeAcc = 0, dayT = 0, respawnT = 0, helpT = 0, bagWarn = 0;
    float stuckCheckT = 0;  // timer for the out-of-weapons safety net
    V2 cam;
    float shakeAmt = 0;
    float hitStop = 0;  // a strong hit or a kill stops the world for a moment: seconds of that pause left
    int camX = 0, camY = 0;
    int shopTab = 0;
    bool showMap = true;
    bool hasSave = false;
    // what the title screen shows about the saved game (read from the first lines of save.txt; see readSaveInfo in game_save.cpp)
    struct SaveInfo { bool ok = false; int day = 1, season = 0, biome = 0, coins = 0, kills = 0, maps = 0, gates = 0; unsigned seed = 0; } saveInfo;
    void readSaveInfo();
    int menuSel = 0;      // the highlighted title-screen button (0 new game, 1 continue, 2 settings, 3 quit)
    float fpsAvg = 60.f;  // smoothed frames per second, for the FPS counter

    bool fixedWorlds = false;  // the self-tests and the other tools: a new game builds the fixed world, never a random one (else every test after the one that starts a game runs on a different world each time)
    uint32_t worldSeed = WORLD_SEED;  // the seed every map of this game is generated from: random per new game, kept in the save
    bool newGameAsk = false;          // the title screen is asking "replace your saved game?"
    int shapeWait = 0;                // frames left before the new world is built: the title shows "SHAPING THE WORLD" meanwhile
    float newGameAskT = 0;            // Enter is ignored for a moment after the question opens, so a double press cannot confirm it
    int kills = 0, sold = 0;
    // ---- town economy (game_economy.cpp): reputation, shop demand and the daily orders board
    // an order: who asks for it (a CL_* client: a shop or a market stall) and what kind it is (OK_NORMAL, OK_RUSH: pays double but only until dusk,
    // OK_FESTIVAL: the big order of every seventh day). `client` -1 (an old save) reads as the general store.
    struct Order { int item = -1, q = 0, n = 0, pay = 0, rep = 0; bool done = false; int client = -1, kind = 0; };
    int rep = 0, repAcc = 0, lastDay = 1;  // reputation points, coins sold toward the next point, the day the market last moved
    float demand[M_COUNT] = {};               // what the store pays for each material, as a multiplier (0.7 .. 1.3)
    // today's hunt trial (bestiary.cpp): a daily kill goal - a number of one species, or (Warden and up, some days) a legendary animal
    struct Trial { int kind = 0 /*0 species, 1 legendary*/, species = 0, need = 0, got = 0, pay = 0; bool done = false; } trial;
    Order orders[3];                       // today's orders (rebuilt from the day number; only `done` is saved)
    bool boardMode = false;                // the store panel is showing as the notice board in the street (orders only; npcs/town.cpp)
    int bestMask[A_COUNT] = {};            // bestiary: which tiers (bit per tier 0..3) of each species the hunter has killed
    int trophyMask = 0;           // trophies already paid out (bit per trophy, saved as "trophy <mask>")
    bool trophyOpen = false;      // the TROPHIES list is showing over the bestiary tab
    int bestKills[A_COUNT] = {};  // bestiary: hunter kills per species (saved as "bestiary <kind> <n>" lines)
    float titleT = 0;
    // quests: questIdx is how many are done (= the current quest's number); only these 3 numbers are saved
    int questIdx = 0, questProg = 0;
    bool questActive = false;
    Quest quest;  // cached questAt(questIdx), refreshed whenever questIdx changes
    // story chapters and biome mastery (game_gates.cpp, npcs/chapters.hpp): checked in the background, saved as "progress <chapter> <mask>"
    int chapter = 0;       // chapters finished (CHAPTER_N = all of them)
    int masteryMask = 0;   // biomes mastered (a bit per biome)
    float masteryCd = 0;   // seconds until the next check
    // biomes
    int curBiome = B_HOME, pendBiome = B_HOME;
    float pendT = 0, bannerT = 0;
    int bannerBiome = B_HOME;
    std::string bannerSub;
    float bw[B_COUNT] = {1, 0, 0, 0, 0};  // smoothed weight of each biome around the player (drives weather and tint)
    // maps (maps.cpp): the world holds the active map; everything that belongs to the other maps is parked in mapMem
    struct MapMem {
        bool visited = false;
        std::vector<std::string> hv, st;  // harvested resources and placed structures, as save lines
        std::string disc;                 // which landmarks were discovered ('1' / '0')
        std::string camps;                // which abandoned camps are lit ('1' / '0')
        std::string seen;                 // fog of war: one '0' / '1' per minimap cell (MM_W x MM_H); empty = nothing explored yet
        std::vector<GroundItem> items;    // thrown weapons / arrows lying on the ground
    } mapMem[B_COUNT];
    float travelFade = 0.f, travelCd = 0.f;  // fade-in after a trip (seconds left); no new trip before this runs out
    // town buildings (town.cpp): while inside, `world` holds the interior and everything of the outside is parked here
    int interior = -1;                 // BuildingKind the hunter is inside, -1 = outdoors
    int extMap = B_HOME;               // the map to return to
    V2 extPos;                         // the exact spot the hunter stood on when entering: leaving puts them back there
    std::vector<Animal> extAnimals;    // the outside wildlife, parked while indoors
    float bldCd = 0;                   // no new door use for a moment after one (the E that opened a door must not also close it)
    int svc = -1;                      // ST_SERVICE: the building whose service screen is open
    int craftBld = -1;                 // crafting list filter (-1 = the whole book, as in the pack's CRAFTING tab)
    int svcTab = 0;
    HunterLook salonLook;                    // the salon's preview (not applied until CONFIRM)
    Spr salonPrev[3];                  // preview sprites [dir], drawn for salonPrevLook
    HunterLook salonPrevLook;

    // delves (delve.cpp, monsters.cpp): the Abandoned Mine and the four levels of the Frozen Dungeon are maps of their own (world.mapId >= B_COUNT)
    int delve = -1;                    // DelveId the hunter is in, -1 = not in a delve (the way out reuses extMap / extPos above)
    struct DelveMem {                  // what is remembered of each level between visits
        bool visited = false;
        std::vector<std::string> hv;   // harvested ore and the like, as save lines
        uint32_t chests = 0;           // bit per chest id: already opened
        bool bossDead = false;         // the Frostbound King (level 4 only)
        float bossTimer = 0;           // seconds until he returns
        float chestT = 0;              // seconds until the opened chests are refilled
    } delveMem[DV_COUNT];
    int season() const { return ((int)(dayT / DAY_LEN) / SEASON_DAYS) % SEASON_COUNT; }
    float seasonHerds() const { return season() == SEASON_SPRING ? 1.25f : season() == SEASON_WINTER ? 0.75f : 1.f; }  // how full the wilds are
    float seasonStorm() const { return season() == SEASON_SPRING ? 0.7f : season() == SEASON_SUMMER ? 1.5f : 1.f; }    // multiplier on the wait between storms (spring: wet, summer: dry)
    // fishing (gathering/fishing.cpp): the line in the water. phase 0 none, 1 waiting for a bite, 2 the bobber dips (click now)
    struct Fishing { int phase = 0; float t = 0, biteAt = 0, window = 0; V2 at; } fishing;
    int fishCaught = 0;                // fish landed in total (saved as "fish <n>", drives the fishing trophies)
    bool fishClick();
    void updateFishing(float dt);
    void drawFishing();
    void fishStop(const char* why);
    int fishPick(int biome);
    void trialFish(int n);
    void trialAdvance(int n);          // adds to the trial's count and pays it once when it is full
    std::string trialLabel() const;    // "HUNT 5 WOLF", "HUNT A LEGENDARY" or "CATCH 6 FISH"
    // the companion (animals/companion.cpp)
    // orders (K_COMMAND cycles them): follow (default), fetch the weapons and arrows you threw, scout (marks the animals around on the minimap)
    enum CompanionMode { CM_FOLLOW, CM_FETCH, CM_SCOUT, CM_COUNT };
    struct Companion { bool active = false, moving = false; V2 pos; int face8 = 0; float animT = 0, forageT = 0; int mode = CM_FOLLOW; bool fetching = false; V2 fetchPos; float orderT = 0; } companion;
    void companionOrder();
    int bossKills[B_COUNT] = {};       // per biome map: times its boss has fallen
    float bossCool[B_COUNT] = {};      // seconds until the boss is back (0 = it waits at its lair)
    bool bossSeen[B_COUNT] = {};       // the lair has been found (it shows on the maps)
    V2 bossLair; int bossLairMap = -1;
    struct BossShot { V2 pos, dir; float life, dmg; };
    std::vector<BossShot> bshots;      // a boss's ranged shots in flight
    std::vector<V2> bossPts;           // meteor targets of the attack now playing
    V2 bossSafe;                       // the safe zone's centre while a "stand in the safe zone" attack plays
    void bossChoose(Animal& a, float dp);
    void bossEnter(Animal& a, int phase);
    void bossRun(Animal& a, float dt);
    int bossPose(const Animal& a, const AnimalClips* ac, float& frac) const;  // the attack animation the boss body should be in (-1: the ordinary one)
    void bossStrike(Animal& a, float mul, bool combo = false);
    void updateBossShots(float dt);
    V2 bossLairPos();
    Animal* liveBoss();
    int meleeWeapon() const;
    bool startMelee(bool heavy);
    void meleeStrike();
    void updateMelee(float dt);
    void drawMelee();
    void updateBosses(float dt);
    void bossKilled(Animal& a);
    void drawBossTelegraph();
    void drawWildBossBar();
    int endlessFloor = 1, endlessBest = 0, endlessCheckpoint = 0;  // Endless Depths: the floor now, the deepest reached, the last boss floor beaten (delve/endless.hpp)
    bool endlessDescend();                                          // take the stairs down to the next floor
    void endlessBossKilled(const Monster& m);
    std::string delveBossName() const;
    // the Endless Depths are a sunken desert ruin: which sandstone palette the floor wears (0 the ruins, 1 the tombs below), or -1 elsewhere
    int ruinPal() const { return delve == DV_ENDLESS ? (endlessTier(endlessFloor) >= 2 ? 1 : 0) : -1; }
    // the Depths' "ice" effects (sparks, puffs, bursts) are sand and sun-fire: the cold colours of the shared code map to sandstone ones there
    u32 coldFx(u32 c) const {
        if (ruinPal() < 0) return c;
        if (c == HEX(0xdff6ff)) return HEX(0xf0dca4);
        if (c == HEX(0xcdf1ff)) return HEX(0xe8d4a0);
        if (c == HEX(0x8ecff0)) return HEX(0xc8a468);
        return c;
    }
    const RuinSet* ruinSet() const { const int p = ruinPal(); return p >= 0 ? &A.D.ruin[p] : nullptr; }
    HAnimal* companionAnimal();
    int mountKgNow(const HAnimal& m) const;
    static int bondLevel(int bond);
    float companionDamage() const;
    void companionHome();
    void companionKill();
    void updateCompanion(float dt, bool forceWilds = false);
    void drawCompanion();
    int kingTier = 0;                  // how many times the Frostbound King has fallen (0..KING_TIERS): each return is stronger and pays more
    std::vector<Monster> mons;
    std::vector<Hazard> hazards;
    std::vector<FrostZone> frostZones;  // frost left on the ground by a polar bear's bite
    std::vector<MProj> mprojs;
    std::vector<DTrap> dtraps;
    std::vector<DChest> dchests;
    std::vector<int16_t> flow;         // flow field: steps to the hunter, around the walls (monsters.cpp)
    int flowTx = -1, flowTy = -1;
    float flowT = 0, rockT = 6, ambT = 0, delveBanT = 0, bossBanT = 0;
    float pWeakT = 0, pRootT = 0;      // the hunter is weakened (takes more damage) / held in place, seconds left (boss roar and grab)
    float pSlowT = 0, pPoisonT = 0, pColdT = 0;  // the hunter's slow (frost) and poison, seconds left
    float pBleedT = 0;                 // the hunter is bleeding (a big cat's claws), seconds left: it costs a little health every second and never kills on its own
    // ---- light and weather (game_light.cpp)
    // weather: ONE state machine (updateLight) picks what blows; the K values are its smoothed strengths, which everything else reads
    int wxKind = WX_CLEAR;           // WeatherKind now blowing
    float wxT = 0, wxAge = 0;        // seconds left of it / since it began (from the schedule, see weatherAt)
    float stormK = 0, flashT = 0, flashNext = 4.f, thunderT = -1.f;  // rain strength 0..1 (+ lightning)
    float galeK = 0;                 // sandstorm (desert) / blizzard (snow) strength 0..1
    std::vector<LightSrc> lampList;  // every fixed light of this map, rebuilt each frame
    std::vector<LightSrc> winList;   // the town's lit windows (x, y = centre of the glass, k = how lit, tone = which shop), rebuilt each frame
    SDL_Texture* shadowTex = nullptr;  // all of the sun shadows are drawn into this layer first, so overlapping ones do not add up
    // where the shadows lie this frame, read back from the finished shadow layer (a small picture), so ground cover drawn on top of the
    // shadows (the grass round a tree or a rock) and everything that walks through one can be darkened where a shadow falls on it
    std::vector<uint32_t> shadowMask;
    int shadowMaskW = 0, shadowMaskH = 0, shadowMaskShift = 0;  // size, and how many bits a screen coordinate is shifted to index it
    int shadowMaskCamX = 0, shadowMaskCamY = 0;                // where the camera was when the mask was read (it is read every other frame)
    float shadowMaskAlpha = 0;                                 // how dark the layer is laid over the ground this frame
    bool shadowMaskOn = false;
    int shadowFrame = 0;
    float shadowTint[3] = {0.15f, 0.15f, 0.4f};  // what a full shadow multiplies the ground by, per channel (cool in the green lands, violet on sand...)
    float shadowBoost = 1.f;  // test shots only (--smith): multiplies how dark the shadows are, so their shape is easy to judge
    SDL_Texture* shadowSoftTex = nullptr;  // the same layer at half size: scaling it down and up again softens the shadows' edges
    SDL_Texture* shadowModTex = nullptr;   // half size: the shadow as a colour (white = no shadow) that is multiplied over the picture
    // the forest's light and air (game_forest_atmos.cpp): the pictures, the baked canopy and wetness of the map, the dampness the rain leaves, and this frame's layers
    SDL_Texture *faShade = nullptr, *faSpots = nullptr, *faMist = nullptr, *faBeam = nullptr, *faVig = nullptr;
    fatmos::Fields faFields;
    fatmos::Layers faLayers;
    float faDamp = 0.f, faDampT = -1.f, faCanopyHunter = 0.f, faStampT = -1.f;
    int faStampX = -99999, faStampY = -99999;
    bool faActive = false;
    bool forestAtmosCompose();
    SDL_Texture* faGlow = nullptr;     // the pool of light where a shaft lands
    bool forestFieldsReady();          // bakes the canopy, wetness and character maps of this map when they are not (the atmosphere, the ground life and the sound all use them)
    float forestCanopyHere();          // 0..1: how thick the canopy is over the hunter
    void drawForestGroundLife(int tx0, int ty0, int tx1, int ty1);  // game_forest_ground.cpp: the floor's litter and tufts, ferns, wildflowers, mushrooms and their spores, the shores' reeds, pebbles and glints
    void drawForestCrowns();           // sunlit leaves on the crowns: a faint shimmer of the sun's coins over the trees
    void drawForestGround();  // before the darkness: dappled light under the canopy
    void drawForestAir();     // after the lighting: mist, shafts of light with dust in them, the canopy vignette
    SDL_Texture* cloudTex = nullptr;       // tiling soft noise: the shadows of clouds drifting over the land
    SDL_Texture* darkTex = nullptr;    // the delve darkness (a small alpha grid scaled up)
    int bossIdx = -1;                  // index in mons of the awake boss, -1 = none
    bool monsArtReady = false;
    int delveKills = 0;
    // test hooks
    int craftQuality = -1;       // tests: force the quality tier of every craft (-1 = roll as in play)
    bool craftAnywhere = false;  // the crafting tests run away from the town buildings; real play never sets this

    // ---- platform (main.cpp / game_logic.cpp)
    bool init(bool headless);
    void shutdown();
    void present();
    void saveCanvas(const char* path);
    std::string savePath();
    void save();
    bool load();
    void requestNewGame();  // title screen: starts a new game, or asks first when a saved game exists
    void beginNewGame();    // a new game in a fresh random world (shows the shaping screen, then buildNewWorld)
    void buildNewWorld();   // picks a seed whose five maps are all sound (World::repairReach), builds the world and starts
    bool soundSeed(uint32_t seed) const;  // every map of that seed generates with nothing the hunter cannot reach

    // ---- logic (game_logic.cpp)
    void newGame();
    void update(float dt);
    void updatePlay(float dt);
    void updatePlayer(float dt);
    void updateAnimalAnim(Animal& a, float dt);
    void updateHunterAnim(float dt, bool moving, bool sprinting, bool wantGather, bool wantHarvest, int swingTool, float swingFrac, int resCls = -1);
    void updateAnimals(float dt);
    void updateProjectiles(float dt);
    void checkWeaponSafetyNet(float dt);
    void updateFx(float dt);
    void updateBiome(float dt);
    void updateWeather(float dt);
    void updateSnowFx(float dt);
    void updateTownFx(float dt);  // the town's chimney smoke (game_logic.cpp)
    void drawSnowDrift();
    // snowfield ground detail: wind-carved drifts and ripples from FastNoiseLite, sampled in world pixels so they run on across tile borders. Baked in
    // 8 x 8-tile chunks the first time they are seen; only the picture is cached, so tiles that stop being snow simply stop drawing it.
    SDL_Texture* snowDetailChunk(int cx, int cy);
    void freeSnowDetail();
    SDL_Texture* snowToneChunk(int cx, int cy);  // the snowfield's loose / packed snow border and its trails, baked per 8 x 8 tiles (nullptr where there is nothing)
    SDL_Texture* snowFootChunk(int cx, int cy);  // the scree at the foot of a plateau's face and the ice of a gorge floor, baked per 8 x 8 tiles (nullptr where the chunk has none)
    // a snow cliff / plateau-face tile: cobble boulders from a Voronoi field sampled in world pixels (continuous across tiles), snow-capped where nothing
    // is above it, then finished by the 8-neighbour mask (art/tile_edges.hpp). Baked per tile the first time it is seen.
    const Spr* snowFaceSpr(int tx, int ty, bool cap, int cfg);
    std::unordered_map<uint64_t, Spr> snowFaceCache;
    std::unordered_map<int, SDL_Texture*> snowDetTex;
    uint32_t snowDetSeed = 0;
    // desert dune light (GEN_V2_DESERT): lit slopes towards each crest and the shadow in its lee, read from World::duneTone and baked per 8 x 8-tile chunk.
    SDL_Texture* desertDetailChunk(int cx, int cy);  // nullptr when this frame's baking budget (desBudget) is spent: the chunk is baked on a later frame
    int desBudget = 1000;                            // chunks of desert detail still to be baked this frame (renderWorld sets it)
    void freeDesertDetail();
    // a sandstone mesa's rock face (the v2 desert): strata of warm rock laid out in world pixels, a sandy cap on the top tile, finished by the same 8-neighbour mask
    const Spr* mesaFaceSpr(int tx, int ty, bool cap, int cfg);
    bool mesaFace(int tx, int ty) const;
    bool mesaRamp(int tx, int ty) const;                       // one of the two-by-two tiles of a way up onto a mesa
    SDL_Texture* mesaSurfaceChunk(int cx, int cy);             // a mesa top's bare rock, the washed slope of a ramp and the fan of rubble at its foot, baked per 8 x 8 tiles
    std::unordered_map<uint64_t, Spr> mesaFaceCache;
    uint32_t mesaFaceGen = 0;
    const Spr* mountainFaceSpr(int tx, int ty, bool cap, int cfg);  // a mountain cliff tile's face, baked by bakeCliff (art/mountain_face.hpp) the first time it is seen
    std::unordered_map<uint64_t, Spr> mtnFaceCache;
    uint32_t mtnFaceGen = 0;
    std::unordered_map<int, SDL_Texture*> desDetTex;
    uint32_t desDetGen = 0;
    // the swamp's shores: where dry ground meets murk, and murk meets bog, a noise-shaped edge in world pixels instead of the straight tile border, baked per 8 x 8 tiles
    SDL_Texture* swampEdgeChunk(int cx, int cy);  // nullptr where the chunk has no shore, or when this frame's baking budget (swEdBudget) is spent
    int swEdBudget = 1000;
    void freeSwampEdge();
    std::unordered_map<int, SDL_Texture*> swEdTex;
    uint32_t swEdGen = 0;
    SDL_Texture* swampDetailChunk(int cx, int cy);  // the swamp's ground detail (puddles, duckweed, pads, roots); nullptr where there is none or the budget (swDetBudget) is spent
    SDL_Texture* swampPlankChunk(int cx, int cy);   // the boardwalks (World::plank); nullptr where the chunk has none
    SDL_Texture* swampTrailChunk(int cx, int cy);  // the swamp's trails painted in world pixels (noise edge, sunken rim, soft tones, ruts, puddles); nullptr where there are none or the budget is spent
    std::unordered_map<int, SDL_Texture*> swTrTex;
    int swTrBudget = 1000;
    int swDetBudget = 1000, swWatBudget = 1000;
    SDL_Texture* swampWaterChunk(int cx, int cy);  // the swamp's water painted in world pixels (depth gradient, algae / silt blotches); nullptr where there is none or the budget is spent
    void swampFlowInit();                          // the two scrolling surface patterns and the lily pad sprites
    float swampWetness(float wx, float wy) const;  // 0..1: how much of the ground round a world point is swamp water (the mist pools over it)
    void drawSwampLife(int tx0, int ty0, int tx1, int ty1);  // pads that bob, bubbles in the bog, a fish rising
    void drawForestWildlife(int tx0, int ty0, int tx1, int ty1);  // butterflies, songbirds in the oaks and falling leaves (game_forest_wildlife.cpp); they sort with the props through swWild
    void drawSwampWildlife(int tx0, int ty0, int tx1, int ty1);  // heron, turtles, fish, chorus frogs (game_swamp_wildlife.cpp); the ones that sort with the props are left in swWild
    void drawSwampBats();                                    // bats at dusk and night, before the darkness
    struct WildSpr { const Spr* s; float x, y, sortY, alpha; bool flip; };
    std::vector<WildSpr> swWild;
    std::unordered_map<int, SDL_Texture*> swWatTex;
    std::vector<uint8_t> swDist;
    uint32_t swDistGen = 0;
    SDL_Texture* swFlow[3] = {nullptr, nullptr, nullptr};  // crests, swells, drifting duckweed
    int swFlowMode = -1;  // which look (swampTile) the two flow patterns were made in
    SDL_Texture* swPad[8] = {};
    std::unordered_map<int, SDL_Texture*> swDetTex, swPlkTex;
    void climateMods(float& drain, float& regen) const;
    int landmarksFound() const;
    void updateCamps();        // walking up to an abandoned camp's cold fire lights it: the camp is found and becomes a checkpoint
    V2 respawnPoint() const;   // where a knocked-out hunter wakes: beside the nearest lit camp of this map, else at the map's entrance
    void throwWeapon();
    bool canUse(int w) const;
    bool useSlot(int slot);  // inventory screen: equip a weapon / use a consumable / wear a bag
    // ---- equipment: the worn bag and the hotbar (items equipped for quick use)
    bool equipBag(int slot);            // wear the bag in this pack slot (the old one goes back into the pack)
    bool unequipBag();
    bool equipCarried(int slot, int into = -1);        // wear the carried gear in this pack slot (what it replaces goes back into the pack)
    bool unequipCarried(int eq);        // take the gear worn in this EqSlot off
    bool equipGatherTool(int slot);     // axe / pickaxe: use this one
    bool unequipGatherTool(int type);
    void syncGatherTools();             // axe / pickaxe follow the best one in the pack until the hunter chooses
    void migrateWornGear();             // old saves: gear that lay in the pack is worn
    struct DollHover { int what = -1, idx = 0, id = -1, q = 0; const char* lab = ""; } dh;  // the worn slot under the cursor (pack screen)
    void drawPaperDoll(int x, int y, int w, bool dropNow, int dragSlot);  // the equipment page of the pack (game_panels.cpp)
    void dollTakeOff();
    bool equipFarmTool(int slot);       // equip the farming tool in this pack slot: it goes on the hotbar like a weapon and stays in the pack
    bool unequipFarmTool(int type);     // take the equipped hoe / can / sickle off the hotbar (it stays in the pack)
    void giveFarmTool(int toolId);      // add a tool to the pack and equip it (starter / bought tools)
    void syncFarmTools();               // an equipped tool must be in the pack and only one per type may sit on the hotbar
    bool ownsTool(int toolId) const;    // equipped or in the pack
    static bool isFarmType(int type) { return isFarmToolType(type); }
    bool equipHot(int itemId, int hotSlot = -1);  // put an item on the hotbar (first free compatible slot unless one is given)
    void unequipHot(int hotSlot);
    bool equipHotQuiet(int itemId);  // equipHot without messages or sounds (loading old saves)
    void hotSelect(int hotSlot, bool say = true);        // take a hotbar item in hand (weapon, farm tool, seeds or any other item) without using it
    bool hotClick();                    // left click with a non-weapon item in hand: use / place / wear it
    void hotUse(int hotSlot);           // the hotbar key: select a weapon / use a consumable / place a structure
    void fixSel();                      // keeps the selected weapon one that is on the hotbar
    bool dropSlot(int slot, int n);     // put a stack on the ground
    void notifyBlocked(int itemId, int n, const Inventory* ref = nullptr);  // "PACK FULL" / "TOO HEAVY" feedback after a failed pickup
    bool useConsumable(int c);
    void updateInventory(float dt);
    void hitAnimal(Animal& a, float dmg, V2 dir, bool crit, int wpn = -1);
    void applyHitEffects(Animal& a, int wpn, bool crit);
    void killAnimal(Animal& a, bool byHunter = true);  // byHunter=false: a predator made the kill (no XP, quest, bounty or kill count)
    float skillBonus(int skill) const { return skillBonusAt(skill, p.sk.level(skill)) + p.sk.perkMastery(skill); }  // see skills.hpp (+ the MASTERY perks)
    void hurtPlayer(float dmg, V2 from, int srcKind = -1);
    void gatherStep(Animal& c);
    bool stepAnimal(Animal& a, V2 dir, float speed, float dt);
    bool trySpawn(int kind, float minDist, bool offscreen);
    Footprint prints[FOOT_POOL];  // game_prints.cpp
    V2 fpPrevP;  float fpAccP = 0;  bool fpLP = false, fpInitP = false;  // the hunter's own stride (a print every few pixels walked)
    void addFootprint(float x, float y, int owner, float dx, float dy, bool left);
    void updateFootprints(float dt);
    void drawFootprints();
    int footprintsActive(int owner = -1) const;  // how many prints of that walker (or of everyone) are showing
    float hunterNoiseMul() const;  // 1 = the usual footfalls; above 1 where the hunter's steps carry (splashing through murk, creaking boardwalk planks; louder at a sprint)
    float sightFactor(const Animal& a, V2 tgt, bool hunterTarget) const;  // how much of its notice range an animal keeps against a target (cone, cover, noise)
    int hourOfDay() const;           // H_DAWN / H_DAY / H_DUSK / H_NIGHT
    void chooseAct(Animal& a);       // a routine animal decides what to do next (by species and hour) and where
    void performAct(Animal& a);      // ... and does it once it has got there (sleep, drink, graze...)
    bool assignBed(Animal& a);
    bool assignDrink(Animal& a);
    int nextPack = 1, lastHour = -1, howls = 0;  // wolf pack ids; the hour last seen (the dusk howl); howls so far (tests)
    float howlCool = 0;
    void spawnPack(int size, float minDist, bool offscreen);  // a pack of wolves (leader and followers) in the home forest
    Animal* packLeader(int id);
    void promotePack(int id);        // a pack that has lost its leader picks a new one
    void packAlert(Animal& a);       // one wolf has seen the hunter: the pack joins the chase
    void packLoses(Animal& dead);    // a pack member has died; if it was the leader, the pack scatters
    void howl(V2 at, float vol, int kind = A_WOLF);  // a wolf's howl (a coyote's yips): the call of a pack that has seen the hunter, or at dusk
    bool debugAI = false;            // F3: draws every animal's state, route, bed, vision cone and line of sight
    void drawAIDebug();
    int homeTarget(int kind) const;  // how many of a home species are out at this hour (day / night / dawn / dusk)
    void cullHome(int kind);         // sends one surplus specimen of a home species away, out of sight

    void populate();
    Animal* spawnAnimal(int kind, V2 pos, int form, int tier);
    bool spawnHerd(int kind, V2 pos, int form, int size);  // a herd: a leader and size - 1 others close by (the pack fields): they keep to the leader and bolt together
    void splash(V2 p);                                      // a splash of droplets and widening rings on the water (a seal diving down its hole)
    void streamSpawns(float dt);
    int liveLegendaries() const;
    int rollTier(int kind = -1);                // a rarity tier for a new animal of this kind (-1: no kind: the plain odds)
    float lookLuck(int look) const;             // how much the weather and the hour favour a look (1 = not at all): ghost at night, frost in a blizzard...
    void applyTier(Animal& a, int tier);
    Animal* nearestCarcass(float maxD);
    float tod() const;
    float daylight() const;
    int ambienceFor(float& vol) const;  // the ambient bed (AMB_*) and volume for the current scene
    void updateAmbience();   // picks the ambient sound bed for where the hunter is (audio.hpp: Ambience)
    void playFootstep();     // a footstep sound for the surface under the hunter
    float brookLevel();      // 0..1: how near the hunter is to the forest's running water (brooks) and lake shores, re-measured a few times a second (the brook layer of the ambient bed)
    float brookT = -1.f, brookK = 0.f, lakeK = 0.f, faCanT = -1.f;
    void msg(const std::string& s, u32 col = C_TEXT);
    void ftext(V2 p, const std::string& s, u32 col, float life = 1.1f);
    void bloodBurst(V2 p, V2 dir, int n);
    void biteFx(V2 at, V2 dir, int kind);  // the mark of a bite or a blow on the hunter: claw streaks, fang punctures, a jaw's chomp, a ram's impact star
    bool animalSfx(Animal& a, int sfx, float vol, float pitch);  // a sound from an animal: softer with distance, and not more than every 0.3 s from one animal (false: it was too far or too soon, so nothing was started)
    void puff(V2 p, int n, u32 col);
    // ---- the Homestead (homestead.cpp: state and rules, homestead_ui.cpp: menus, homestead_render.cpp: drawing)
    Homestead hs;
    struct BuildMode {
        bool on = false, demolish = false, valid = false;
        int kind = HP_FENCE, rot = 0, tx = 0, ty = 0, cat = 0, scroll = 0;
        std::string why;
    } bm;
    struct PlaceMode {  // placing a campfire / chest with the cursor (structures.cpp)
        bool on = false, valid = false;
        int kind = PL_CAMPFIRE, tx = 0, ty = 0;
        std::string why;
    } pl;
    float gtSyncT = 0;
    int machPieceId = -1;  // the production machine whose menu is open
    int farmPieceId = -1, animSelId = -1, animScroll = 0, hsTileHit = -1;
    float portalFx = 0, hsSaveT = 0, hsBreedT = 0, hsMsgT = 0;
    std::vector<int> hsGrid[3];  // [layer][ty * MW + tx] = piece id (0 = none), rebuilt by hsReindex()
    bool inHomestead() const { return world.mapId == B_HOMESTEAD; }
    // mounts (mount_ride.cpp): a saddled, grown mount from the homestead is ridden with V - faster, more carry weight, no buildings or caves
    float mountAnimT = 0;
    bool mountMoving = false;
    // the grass bends away from whoever walks through it (grass_react.cpp)
    static constexpr float GRASS_REST = 1.3f;  // seconds a kicked tuft takes to settle
    int grassMap = -1;
    std::vector<float> grassT, grassAmp;
    std::vector<signed char> grassDir;
    V2 grassPrev;
    float grassPuffCd = 0.f;
    void updateGrass(float dt);
    float grassBend(size_t decorIndex) const;
    // bushes (bush_react.hpp): what a walker brushing one sets off, and the cover one gives
    static constexpr float BUSH_REFILL = 150.f;  // seconds before a snow shrub has banked up snow again (a blizzard does it in a quarter of that)
    std::vector<float> bushShedT, bushCd;        // per decor piece: when it dropped its snow (-1 = still snowy); when it may rustle again
    BushDef bushDef(const Decor& d) const;
    float bushSnowK(size_t decorIndex) const;    // 1 = banked with snow, 0 = bare twigs; between: the snow coming back
    float bushCoverAt(V2 pos) const;             // 0..1: how well the bushes round this spot hide someone standing in it
    void bushBrushed(size_t decorIndex, V2 who, float speed, bool hunter);
    HAnimal* riddenMount();
    HAnimal* saddledMount();
    bool toggleMount();
    // a dismounted mount waits where the hunter got off (idle, not simulated) until the hunter wanders PARK_RANGE away; then it
    // returns to its pen and the mount key summons it again (mount_ride.cpp)
    static constexpr float PARK_RANGE = 520.f;
    struct Parked { bool active = false; V2 pos; int face8 = 0; float animT = 0; int map = -1; } parked;
    void parkedHome(bool say);
    void updateParked(float dt);
    void drawParked();
    bool inWilds() const { return !inHomestead() && interior < 0 && delve < 0 && world.mapId < B_COUNT; }
    void dismount(bool quiet = false);
    void updateMount(float dt, bool moving);
    void hsReset();                                                   // new game: an empty homestead
    void hsReindex();                                                 // rebuild hsGrid after the piece list changed
    void hsApplyWorld();                                              // the pieces' solid tiles and bridges on the freshly generated map
    HPiece* hsPiece(int id);
    void hsTickMachines(float dt);
    int hsMachineLoad(HPiece& pc, int rec, int batches);  // batches actually loaded (0 = refused, the reason is shown)
    bool hsMachineCollect(HPiece& pc);
    void updateMachineMenu(float dt);
    void drawMachineMenu();
    HPiece* hsAt(int tx, int ty, int layer);
    bool hsCanBuild(int kind, int tx, int ty, int rot, std::string* why = nullptr);
    bool hsPlace(int kind, int tx, int ty, int rot);
    bool hsDemolish(int tx, int ty);
    void hsSetSolid(const HPiece& pc, bool on);
    bool hsCost(int kind, std::string* lack = nullptr) const;       // does the hunter carry the materials?
    bool hsEnter();
    bool hsLeave();
    void hsGiveStarter();
    bool homesteadInteract();
    bool hsWaterTile(int tx, int ty) const;      // water you can draw from / that waters soil: a lake, a brook, a pond
    bool hsNearWater(int tx, int ty, int reach) const;
    bool hsDig(int tx, int ty);                  // the shovel on a tile: dig a hole, or fill a hole / pond back in
    bool hsFillHole(HPiece& pc);                 // the watering can on a hole: a pond
    void hsMakePond(HPiece& pc);
    bool hsToolUse();  // left click with a farm tool in hand: till / plant / water / harvest the tile under the cursor
    bool homesteadPrompt();
    struct HTarget2 { int type = 0; int id = 0; V2 pos; std::string label, key; };  // what E would use here
    bool hsFindTarget(HTarget2& t);
    bool hsOutranksHarvest();  // in the Homestead a plot, animal, door, storage... within reach takes E before a tree / rock / plant does
    void updateHomestead(float dt);                                   // crops, animals, build-mode input
    void hsTickCrops(float dt);
    void hsTickAnimals(float dt);
    void hsFarmPlot(HPiece& pc);                                      // E on a plot: harvest, water or open the seed menu
    bool hsPlant(HPiece& pc, int crop);
    bool hsHarvest(HPiece& pc);
    bool hsWater(HPiece& pc);
    void hsAddAnimal(int kind, V2 at, bool baby, int home = -1, int species = -1, int tier = 0);
    bool hsAssign(HAnimal& a, int pieceId);
    int hsHousingCount(int pieceId) const;
    bool hsFeed(HAnimal& a);
    int hsCollect(HAnimal& a);
    int hsFeedItem(const HAnimal& a) const;
    bool hsYard(const HAnimal& a, float& x0, float& y0, float& x1, float& y1) const;
    void ensureDomArt();
    std::string hsSaveLines();
    void hsLoadLine(const std::string& key, std::istringstream& ss);
    Inventory* openInv();                                             // the inventory of the chest / storage building the chest screen shows
    int hsChestPiece = -1;
    void updateBuildMode();
    void updateBuildMenu(float dt);
    void updateAnimalMenu(float dt);
    void drawBuildMenu();
    void drawAnimalMenu();
    void drawHomesteadGround();                                       // floors, foundations, plots, pen yards
    void drawHsPiece(const HPiece& pc, int sub, float alpha = 1.f);   // one object-layer piece (sub: ring tile of a pen)
    void drawHsCrop(const HPiece& pc);
    void drawHsAnimal(const HAnimal& a);
    void drawHsRoofs();
    void drawHsOverlay();                                             // build ghost, grid, demolish highlight
    void drawHsLights(float night, const std::function<void(float, float, float, int)>* litGlow = nullptr);  // litGlow(x, y, size, alpha): a glow that stops at walls and trunks
    void drawHsHud();
    void drawPortalFx();
    void hsRefillCan();

    // ---- delves (delve.cpp)
    bool delveReq(int id, std::string* why = nullptr) const;  // armour / frost-ward needed for a level
    bool enterDelve(int id);        // from the entrance on the overworld
    bool leaveDelve();              // back to the overworld, at the entrance the hunter came in by
    bool delveGo(int id, bool down);  // stairs between the dungeon's levels
    int delveNear(V2* at = nullptr) const;  // what E would use: 1 entrance, 2 exit, 3 stairs down, 4 stairs up, 5 boss door, 6 chest (index in dchests via delveNearIdx)
    int delveNearIdx = -1;
    bool delveInteract();
    bool delvePrompt();
    void spawnDelve();              // fills mons / dchests / dtraps from world.dsp
    void updateDelve(float dt);     // everything that happens inside a delve (monsters, hazards, traps, rockfall, boss respawn)
    void tickDelveTimers(float dt); // boss and chest timers run everywhere
    void resetDelveRuntime();
    void openDelveChest(int i);
    void buildFlow();
    std::string delveSaveLines();
    // ---- monsters (monsters.cpp)
    Monster* spawnMonster(int kind, V2 pos, float depth, bool elite, int id);
    void spawnDelveMonster(int kind, V2 pos, float depth, bool elite, int id);  // a delve's creature: a cave bat comes with two more (a swarm)
    void updateMonsterRoles(float dt);  // the support and summoner roles: the frost mage mends hurt allies, a badly hurt spider calls its brood
    void updateMonsters(float dt);
    void updateHazards(float dt);
    void updateMProjs(float dt);
    void updateTraps(float dt);
    bool hitMonster(Monster& m, float dmg, V2 dir, bool crit, int wpn);  // false = the hit was blocked
    void killMonster(Monster& m);
    void monsterAttack(Monster& m, float dt);
    void bossThink(Monster& m, float dt);
    void addHazard(int kind, V2 pos, float r, float delay, float dmg, bool slow = false);
    void shootBolt(V2 from, V2 dir, float dmg, float speed = 110.f, int kind = 0);
    bool monsterStep(Monster& m, V2 dir, float speed, float dt);
    void dropLoot(const Monster& m);
    void playerPoison(float secs);
    void animalBiteEffect(const Animal& a);  // what a wild animal's bite does besides the damage: venom, bleeding, a stun, a hold, weakness (never a boss's: its moves have their own)
    void addFrostZone(V2 pos, float r, float life);  // a patch of frost on the ground (at most 6 at a time: the oldest thaws first)
    void updateFrostZones(float dt);                 // it slows a hunter standing in it, and thaws away
    void updateWounds(float dt);             // the poison (outside a delve: inside one updateDelve ticks it) and the bleeding of the hunter, a tick a second
    void drawDelveFloor();                       // delve_render.cpp: trap plates and the warning circles
    void drawDChest(const DChest& c);
    void drawMonster(const Monster& m);
    void drawDelveOverlay();                     // ice bolts
    void updateLight(float dt);                  // storms, thunder, and the list of lamps (game_light.cpp)
    // the darkness as a coloured lightmap on the GPU (game_light.cpp). a = how dark (0..1), night[3] = the colour of the dark (0..255), squash = how much the ground is
    // flattened on screen (1.2 outdoors), colourAmount = how much of each light's colour shows (1 = all of it, less where the dark is nearly black)
    void drawLightmap(const std::vector<LightSrc>& ls, const std::vector<const VisEntry*>& lv, float a, const float night[3], float squash, float colourAmount);
    // a warm glow sprite as a fan over a light's visibility table (so it stops at walls and trunks); v = null: a plain square
    void drawGlowFan(SDL_Texture* tex, const VisEntry* v, float cx, float cy, float size, int alpha, int r = 255, int g = 255, int b = 255);
    void drawLighting(float night);              // darkness with pools of light, dusk and dawn colour, glows
    int rockTheme() const { return world.mapId >= 0 && world.mapId <= B_MOUNTAIN ? world.mapId : 0; }  // rock colours of the map you are in (the homestead and interiors use the forest's)
    bool visLights = true;                       // (screenshots and tests: false = the old coarse light blocking and plain glows, to compare)
    bool lightShadows = true;                    // (screenshots and tests: switch the torch and fire shadows off to compare)
    bool gpuLightmap = true;                     // the darkness and coloured light as a GPU lightmap (false = the old CPU grid, to compare)
    SDL_Texture* lightTex = nullptr;             // half size: the lightmap, multiplied over the world
    SDL_Texture *ppA = nullptr, *ppB = nullptr, *ppC = nullptr;  // post effects: the frame shrunk once, twice, and its bright parts
    int ppLS = 0;                                // the hi-res setting the post textures were made for
    void drawPostFx(float night);                // bloom and tilt-shift (game_post.cpp)
    void drawGroundShadows(int pass = 0);        // tree and rock shadows that swing with the sun (pass 0) / that fall away from the hunter's torch and fires (pass 1)
    void drawSkyFx(float night2);                // aurora, shimmer, wisps, rain, lightning
    // status effects, made visible (game_status_fx.cpp): a tint on the body, particles, icons on the HUD, a glow at the screen's edge
    Rng sfxRng{7771};                            // its own random stream: the particles never change the simulation's sequences
    float sfxAcc[8] = {};                        // time since each kind of particle was last spawned
    void updateStatusFx(float dt);               // spawns the particles (bubbles, sparkles, sweat drops) from whoever is affected
    void statusTint(const Spr& s, float x, float y, bool mirror, u32 col, float alpha);  // the sprite's silhouette over the sprite, in a colour
    void drawHunterStatus(const Spr& s, float x, float y, bool mirror);                  // the hunter: tints, and the ring when held
    void drawAnimalStatus(const Animal& a, const Spr& s, float y, bool mirror);          // an animal: tints, and the stars of a stun
    void blitCanvas();                           // the canvas on to the window (present() does this, then the dev panel and the flip)
    SDL_Texture* sharpTex = nullptr;             // the canvas enlarged by a whole number with the nearest filter: a sharp base for a smooth final scale (blitCanvas)
    int sharpK = 0;                              // that whole number
    void drawStatusEdges();                      // the hunter's own poison, frost and weakness colour the edge of the screen
    // small effects for the moments that used to be only a floating word (game_event_fx.cpp)
    void fxSparkle(V2 at, u32 col, int n, float height = 14.f);  // sparkles rise off the spot
    void fxRing(V2 at, u32 col, int n = 18, float radius = 22.f);  // specks spread out along the ground
    void fxDrops(V2 at, u32 col, int n);                          // droplets fall and splash
    void fxEmbers(V2 at, int n);                                  // warm embers drift up
    void fxDust(V2 at, int n, u32 col);                           // a soft puff of dust
    void fxChips(V2 at, u32 col, int n, float power);             // chips fly up and fall back (soil, leaves, fur)
    void fxAnimalDeath(const Animal& a, bool byHunter);           // the moment an animal falls
    void statusChip(int x, int y, const char* const* icon, u32 col, const std::string& label);  // an icon and a line of text on the HUD
    float moonK() const;                         // 0 = new moon .. 1 = full moon (eight days make a cycle)
    float skyCover() const;                      // 0 = clear sky .. 1 = overcast: it changes slowly from day to day
    void drawLightShafts();                      // soft beams of low sun through the trees (golden hour)
    float lampLight(V2 pos) const;               // 0..1: how much a fire, lamp or window lights this spot at night (monsters shy away)
    void drawDelveDark();                        // darkness and light pools
    void drawBossBar();
    void drawDelveBanner();
    void ensureMonsterArt();
    void ensureRuinMonsterArt();
    const char* monName(int kind) const;  // what a creature is called here (the Depths' have tomb names)
    // ---- maps (maps.cpp)
    bool travelTo(int map, int atx, int aty, bool autosave = true);  // switch the active map; the hunter keeps everything
    void loadMapWorld(int map);        // regenerate the active world as `map` (no game state changes)
    std::string seen;                  // fog of war of the active map (see MapMem::seen)
    void revealAround(V2 pos, int R = 9);         // mark the minimap cells around the hunter as explored
    void snapshotMap();                // park the active map's state in mapMem
    void stashOutside();               // before entering a building or a delve: park the outside (map, spot, animals) and clear everything live
    void restoreMap();                 // put mapMem's state for the active map back
    V2 freeSpot(int tx, int ty) const;  // the nearest standable position to a tile
    void checkPortals(float dt);
    void drawPortalLabels();
    // ---- gathering (gathering.cpp)
    void initHarvest();   // size the state tables for the current world (call after world.generate)
    void resetHarvest();  // everything grown back (new game)
    bool findHarvest(HTarget& out) const;
    int bestTool(int type, int* toolIdx = nullptr) const;  // highest tool tier of a type in the pack (0 = none)
    bool harvestUp(bool node, int idx) const;
    // the size an ice spike shows now: the size it was made with, or less while it is growing back (Prop::ph % 5 is its full size)
    int spikeStage(int i) const { const int full = (int)world.props[i].ph % ICE_SPIKE_STAGES; return propSt[i].stage == 255 ? full : std::min(full, (int)propSt[i].stage); }
    HState& hstate(bool node, int idx) { return node ? nodeSt[idx] : propSt[idx]; }
    const HState& hstate(bool node, int idx) const { return node ? nodeSt[idx] : propSt[idx]; }
    bool lineClear(V2 a, V2 b, int ignoreTx, int ignoreTy, int ignoreTx1 = INT_MIN, int ignoreTy1 = INT_MIN) const;  // ignores the tiles from (ignoreTx, ignoreTy) to (ignoreTx1, ignoreTy1)
    void harvestStep(const HTarget& t, float dt);  // hold-E gathering: advances the swing, lands hits, finishes the resource
    void harvestFinish(const HTarget& t);
    void updateHarvest(float dt);
    void harvestChips(V2 at, u32 col, int n, float power);
    void harvestSave(std::ostream& f) const;
    void harvestLoad(const std::vector<std::string>& lines);
    void drawHarvestPrompt();
    std::string harvestVerb(int res) const;
    // ---- structures (structures.cpp)
    bool placeStructure(int kind);                        // pack / hotbar use: starts the placing mode
    bool placeStructureAt(int kind, int tx, int ty);      // puts one down on that tile (range and room are checked)
    bool placeStructureAtCursor(int kind);
    bool placeCheck(int tx, int ty, std::string* why = nullptr);
    void updatePlacing();
    void drawPlaceGhost();
    bool structInteract(float dt);
    void drawStructPrompt();
    bool canPlaceAt(int tx, int ty) const;
    Structure* structNear(float r, int kind = -1);
    bool nearFire() const;
    float warmthAt(V2 pos) const;  // 0..1, how warm the spot is from nearby campfires (rain dampens placed campfires)
    bool weatherAt(int kind, double t, float* age = nullptr, float* left = nullptr) const;  // the schedule: is `kind` blowing at world time t (dayT)?
    float galeNow() const { return (interior < 0 && delve < 0) ? galeK : 0.f; }  // 0..1 sandstorm / blizzard on the hunter right now
    float rainK() const { return (interior < 0 && delve < 0) ? stormK : 0.f; }  // 0..1 rain on the hunter right now (0 indoors / in a delve)
    void updateStructures(float dt);
    void structSave(std::ostream& f) const;
    void structLoad(const std::vector<std::string>& lines);
    void updateChest(float dt);
    void drawChest();
    bool chestMove(int fromPack, int slot, int n = -1);  // move n of the stack (-1: all of it)
    // ---- the amount slider: a popup to take PART of a stack (drop it, or move it to / from a storage chest)
    enum AmtCtx { AMT_NONE, AMT_DROP, AMT_CHEST, AMT_SELL };
    int amtCtx = AMT_NONE, amtSlot = -1, amtFromPack = 1, amtMax = 0, amtVal = 1;
    int invClickSlot = -1;  // double click detection in the pack
    float invClickT = -10.f;
    int amtId = 0, amtQ = 0;  // AMT_SELL: what is being sold (a shop row: id < 0 is material -id-1, otherwise a crafted item of quality q)
    bool amtDrag = false;
    void amountOpen(int ctx, int slot, int fromPack = 1);  // needs a stack of 2 or more
    void amountOpenSell(int id, int q, int n);  // the shop: sell part of a row (needs 2 or more)
    void amountClose() { amtCtx = AMT_NONE; amtDrag = false; }
    void amountUpdate();  // keys while it is open: Esc / Enter / arrows / wheel
    void amountDraw();    // draws it above the screen and handles its buttons
    // ---- crafting (crafting.cpp)
    bool craft(int r);
    int craftMany(int r, int n);  // up to n crafts in a row; returns how many were made
    const Spr& itemIcon(int id) const;
    std::string craftBlock(int r) const;  // "" when the recipe can be made now, otherwise why not (short, upper case)
    bool hasIngredients(const Recipe& R) const;
    void drawCraftTab(int X, int Y, int W, int H);
    // skills (skills.cpp)
    int grantXp(int skill, int amount);          // adds XP, shows the toast, announces level-ups; returns levels gained
    void skillSave(std::ostream& f) const;
    void perkLoadLine(std::istringstream& ss);   // the rest of a "perk <key> <step> <choice>" line
    void skillLoadLine(std::istringstream& ss);  // the rest of a "skill <key> <xp>" line (the word "skill" is already read)
    void drawSkillsTab(int X, int Y, int W, int H);
    int skillSel = -1;  // the skill whose perk choices are open in the SKILLS tab
    // bestiary (bestiary.cpp): per-species kill counts with coin rewards at BEST_STEP kills
    void bestiaryKill(int kind, int tier = 0);
    int trophyProgress(int t) const;   // the count a trophy measures (species found, legends hunted, total kills)
    void checkTrophies();
    void makeTrial(int day);           // today's hunt trial (rebuilt from the day number)
    void trialKill(int kind, int tier);  // counts a kill toward it and pays it once              // pays each newly reached trophy once
    // economy
    static constexpr int REP_LEVELS = 4;
    int repLevel() const;
    const char* repName() const;
    int repNext() const;  // points for the next level (-1 at the top)
    void addRep(int n);
    int matSellPrice(int m) const;       // the store's price for one material today
    int bonusPrice(int base) const;      // a crafted item's price with the reputation bonus
    int buyPrice(int base) const;        // a store good's price with the reputation discount
    void noteSold(int gain, int mat = -1, int n = 0);  // coins earned from selling: reputation and demand react
    void newDay(int day);
    void makeOrders(int day);
    bool orderExpired(const Order& o) const;  // a rush order after dusk
    int boardMark() const;                    // the marker over the notice board: 0 none (every order done), 1 orders are open, 2 the hunter can hand something in
    void drawOrders(int x0, int y0, int cw);  // the three order rows (the store's ORDERS tab and the notice board)
    void drawBoard();                         // the notice board panel (game_panels.cpp)
    bool boardNear(V2* at = nullptr) const;   // the hunter stands by the notice board (npcs/town.cpp)
    void openBoard();
    bool orderCanFill(const Order& o) const;
    void fillOrder(int i);
    void economyInit();
    void economySave(std::ostream& f) const;
    void economyLoadLine(const std::string& key, std::istringstream& ss);
    void sliderBar(int tx, int ty, int tw, int& val, int maxv, bool& drag);  // game_amount.cpp: shared by the amount popup and the pack slider
    void drawBestiaryTab(int X, int Y, int W, int H);
    void drawJournalTab(int X, int Y, int W, int H);
    bool nearShop() const;   // true while inside any town building (the shelter heals quickly)
    // ---- town buildings (town.cpp, services.cpp)
    int doorNear() const;               // BuildingKind whose door is within reach (outdoors), or -1
    bool nearExit() const;              // standing on the doormat inside
    std::vector<Villager> villagers;
    bool villagersInit = false;
    void initVillagers();                // stand a few townspeople on the cobbles (once per game / per load)
    void updateVillagers(float dt);      // stroll, pause, greet the hunter
    void updateShopTalk(float dt);       // the shopkeeper speaks while the hunter is in their shop
    void drawSpeech(float wx, float wy, const std::string& text, float life) const;  // a speech bubble over a head
    void drawSpeechBubbles();
    // Elder Holt: he paces a few steps around his spot in the plaza, faces the hunter who comes near and has something to say.
    V2 elderTarget;
    bool elderHasTarget = false, elderMoving = false, elderFaceLeft = false;
    float elderIdle = 2.f, elderSayT = 0, elderChatCd = 0, elderAnimT = 0;
    int elderLine = 0;
    void updateElder(float dt);
    const char* elderSpeech() const;
    float npcSayT = 0, npcChatCd = 0;    // the shopkeeper's bubble: time left / time until the next remark
    int npcSayLine = 0;
    int npcNear() const;                // index in world.npcs of the person within talking reach, or -1
    bool stationNear() const;           // next to the anvil / rack / workbench of the building
    bool enterBuilding(int k);
    bool exitBuilding();
    bool townInteract();                // the E key in town: enter, leave or open the service; true when it acted
    void openService(int k);
    void closeService();
    void updateService(float dt);
    bool townPrompt();                  // draws the door / person / exit prompt in reach; true when one was drawn
    void drawService();
    void drawFlowerShop();
    void drawSalon();
    void openSalon();
    bool confirmSalon();
    bool buyFlower(int m, int n);
    bool applyLook(const HunterLook& l);      // redraw the hunter's real sprites with this look
    void drawCraftService();            // blacksmith / leatherworks / workshop
    // quest giver
    bool nearQuestGiver() const;
    bool questReady() const { return questActive && questProg >= quest.goal; }
    void refreshQuest();
    void questEvent(int type, int id, int n);
    void acceptQuest();
    void turnInQuest();
    // shop actions
    bool canAfford(int coins, int m1, int n1, int m2, int n2) const;
    void spend(int coins, int m1, int n1, int m2, int n2);
    void sellMat(int m, int n);
    int sellable(int item, int q) const;           // how many pieces of that quality the shop will take (a tool: never the best one)
    void sellItem(int item, int q, int n);         // sell crafted things at their quality price

    // ---- rendering (game_render.cpp)
    void render();
    void renderWorld(bool showPlayerPrompts);
    void blendEdges(int tx, int ty, int sx, int sy, int cls, uint32_t h);  // soft borders between ground tiles
    void drawHud();
    void drawShop();
    void drawQuestPanel();
    // settings and help (game_settings.cpp)
    Settings cfg;
    int rebind = -1;                 // the control waiting for a key press (-1: none)
    State settingsBack = ST_PLAY, helpBack = ST_PLAY;
    int helpPage = 0;
    static constexpr int HELP_PAGES = 5;
    bool cfgDrag[3] = {false, false, false};
    int settingsTab = 0;  // 0 audio, 1 video, 2 controls
    std::string settingsPath();
    void saveSettings();
    void loadSettings();
    bool readHiResSetting();
    void readWindowSetting(int& w, int& h, bool& fs);
    std::string keyName(int act) const;
    void rebindKey(SDL_Scancode sc);
    void openSettings();
    void updateSettings(float dt);
    void drawSettings();
    void targetCanvas();  // draw into the canvas in logical coordinates (see LS in gfx.hpp)
    void openHelp();
    void updateHelp(float dt);
    void drawHelp();
    // sealed gates (game_gates.cpp): the next biome opens when the hunter makes the gate's offering (world/gates.hpp)
    bool gateOpen[B_COUNT] = {true};  // per biome id; home and the homestead are always open, the four biomes start sealed
    bool gatesSeen = false;           // a save had a "gates" line (older saves keep every gate open)
    int gateTarget = 0;
    bool gateView = false;  // opened from the map: just shows what the gate asks (the offering is made at the gate)
    void openGateView(int toMap) {
        gateTarget = toMap;
        gateView = true;
        state = ST_GATE;
    }
    bool gateMet(const struct GateReq& g, bool* skillOk = nullptr, bool* prereqOk = nullptr, bool* bossOk = nullptr) const;
    bool chaptersOn() const { return questIdx >= QUEST_CHAIN_N; }  // the story chapters begin once the first hunts are done
    void checkChapters();
    std::string chapterLine() const;  // "CHAPTER 2/8  THE SUN KING"
    std::string chapterGoal() const;  // "SLAY SANDMANE, THE SUN KING" / "OPEN THE DESERT GATE"
    MasteryProg masteryProg(int biome) const;
    bool mastered(int biome) const { return biome >= 0 && biome < B_COUNT && (masteryMask >> biome & 1); }
    void checkMastery();
    void progressTick(float dt);
    void openGatePanel(int toMap, int side);
    bool offerAtGate(int toMap);
    void updateGatePanel(float dt);
    void drawGatePanel();
    void drawInventory();
    void drawTitle();
    void drawPause();
    void drawReticle();
    void drawCursorAction(int mx, int my, bool overAnimal);  // the action chip beside the crosshair
    void drawMinimap();
    enum MapIcon { MI_HOUSE, MI_PORTAL, MI_QUEST_NEW, MI_QUEST_READY, MI_ELDER, MI_LAIR, MI_ANVIL, MI_LEATHER, MI_TOOLS, MI_COIN, MI_FLOWER, MI_SCISSORS };
    static int bldMapIcon(int bldKind);  // the icon that says what a town building does
    void mapIcon(int kind, int cx, int cy, int sz, u32 col);  // a small pixel icon (sz 5 or 7) centred on a map position
    void drawWorldMap();             // the full-map screen (M), game_map.cpp
    void updateWorldMap(float dt);
    void drawBiomeFx();
    void drawBiomeBanner();
    void drawPrompt(float wx, float wy, const std::string& key, const std::string& label);
    // 2d primitives on canvas
    void fillRect(int x, int y, int w, int h, u32 c);
    void fillRectF(float x, float y, float w, float h, u32 c);
    float fineK() const { return cfg.fineParticles && LS > 1 ? 1.f / (float)LS : 1.f; }  // 1, or one real pixel in logical units when the fine specks option is on  // the same at fractional logical coordinates (with hi-res on, half a pixel is a real pixel)
    void sprS(const Spr& s, int sx, int sy, bool flip = false, float alpha = 1.f, double angle = 0, bool pivot = false);
    // a sprite scaled about its foot (sx wider, sy shorter) and tilted a little: the squash of a bush that was just brushed
    void sprWSquash(const Spr& s, float wx, float wy, float sx, float sy, double angle, float alpha = 1.f);
    void drawTownAnims(const std::vector<TownAnimSpr>& v, const Spr& base, float wx, float wy);  // a town prop's moving parts over its picture (game_render_world.cpp)
    void sprW(const Spr& s, float wx, float wy, bool flip = false, float alpha = 1.f, double angle = 0, bool pivot = false) {
        sprS(s, (int)floorf(wx) - camX, (int)floorf(wy) - camY, flip, alpha, angle, pivot);
    }
    // 0..1: how much shadow lies on this world position right now (0 = none, or no shadows this frame)
    float shadowCover(float wx, float wy) const {
        if (!shadowMaskOn) return 0.f;
        const int mx = ((int)floorf(wx) - shadowMaskCamX) >> shadowMaskShift, my = ((int)floorf(wy) - shadowMaskCamY) >> shadowMaskShift;
        if (mx < 0 || my < 0 || mx >= shadowMaskW || my >= shadowMaskH) return 0.f;
        return (float)(shadowMask[(size_t)my * shadowMaskW + mx] & 0xFFu) / 255.f * shadowMaskAlpha;
    }
    // Multiplies a sprite by the shadow it stands in, the way the ground under it is multiplied (same colour, same strength): three samples
    // across it, just above its foot. k < 1 keeps people and animals readable in deep shade. Returns true when it changed the sprite's
    // colour: the caller draws it and then calls shadeEnd(s).
    bool shadeBegin(const Spr& s, float wx, float wy, float k = 1.f) const {
        if (!shadowMaskOn || !s.ok()) return false;
        const float hw = s.w * s.sc * 0.3f;
        float c = (shadowCover(wx - hw, wy - 2.f) + shadowCover(wx, wy - 2.f) + shadowCover(wx + hw, wy - 2.f)) / 3.f * k;
        c = std::max(0.f, std::min(c, 0.95f));
        if (c < 0.01f) return false;
        auto ch = [&](int i) { return (Uint8)(255.f * (1.f - c * (1.f - shadowTint[i]))); };
        SDL_SetTextureColorMod(s.t, ch(0), ch(1), ch(2));
        return true;
    }
    void shadeEnd(const Spr& s) const { SDL_SetTextureColorMod(s.t, 255, 255, 255); }
    // sprW for ground cover (grass, pebbles) and for things that stand on the ground: a shadow that falls on it darkens it
    // a sprite leaning downwind: strips of it are shifted sideways, none at its foot and leanPx at its top (whole pixels: no resampling, so it stays crisp)
    void sprWLean(const Spr& s, float wx, float wy, float leanPx, bool flip = false);
    float windLean(const Spr& s) const;  // how many pixels the top of a tree or tall plant leans downwind just now (0 in a calm, a lot in a gale)
    void sprWG(const Spr& s, float wx, float wy, bool flip = false, float k = 1.f, float leanPx = 0.f) {
        const bool sh = shadeBegin(s, wx, wy, k);
        sprWLean(s, wx, wy, leanPx, flip);
        if (sh) shadeEnd(s);
    }
    void icon(const Spr& s, int cx, int cy, int size = 16, float alpha = 1.f);
    void text(int x, int y, const std::string& s, u32 col = C_TEXT, int sc = 1, bool shadow = true, float alpha = 1.f);
    void textC(int cx, int y, const std::string& s, u32 col = C_TEXT, int sc = 1, bool shadow = true);
    void textOutlined(int x, int y, const std::string& s, u32 col, float alpha = 1.f);
    int textW(const std::string& s, int sc = 1) const { return (int)s.size() * 4 * sc - sc; }
    void panel(int x, int y, int w, int h, u32 fill = UI_MID);
    void drawBanner(int cx, int y, const std::string& title, const std::string& sub, u32 col, int glyph, float elapsed);  // the hanging banner of an area or a delve
    void drawBossFrame(const std::string& name, float f, u32 barCol, int phases, bool enraged, const std::string& hpText);  // a boss's name and health across the top
    float hudTopAt = -10.f;   // when a banner or the boss bar was last drawn at the top, and the y below it (the message cards move down for it)
    int hudTopY = 22;
    void drawGlyph(int x, int y, int glyph, u32 col);  // one of the small 9 x 9 pictures (ui_style.hpp), with a shadow
    int keyCap(int x, int y, const std::string& k);    // a key cap with the key's name on it; returns its width
    void keyHints(int cx, int y, const std::vector<std::pair<std::string, std::string>>& hints);  // a centred row of "[KEY] what it does"
    void titleRibbon(int X, int Y, const std::string& label, int glyph, u32 textCol = C_GOLD, int accent = 0);  // a window's title on a ribbon, with a small picture
    void titleStrip(int x, int y, int w, int h);  // a window's title strip: dark, with a faint sheen and a brass rule under it
    void qualityFrame(int x, int y, int w, int h, int q);  // 1px coloured border of an item of quality q
    bool inRect(int x, int y, int w, int h) const { return in.mx >= x && in.my >= y && in.mx < x + w && in.my < y + h; }
    bool button(int x, int y, int w, int h, const std::string& label, bool enabled = true, u32 base = UI_BTN);
    int chip(int x, int y, const Spr& ic, int have, int need);
    void bar(int x, int y, int w, int h, float f, u32 fill, u32 back = HEX(0x1a120b));
    void setCam(float dt, bool snap = false);
};
