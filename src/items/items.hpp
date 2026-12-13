// items.hpp - the central item registry.
//
// Every kind of thing a hunter can own has one ItemDef here: materials, thrown weapons, launchers, ammo,
// consumables and backpacks. The older per-category tables in data.hpp (MAT_NAME, WPN, AMMO ...) stay the
// source of the numbers; the registry is built from them, so there is exactly one list of "what items exist",
// one id space, and one place that answers name / stack size / price / category. The inventory (Stage 5)
// stores (item id, count) pairs and never needs to know which legacy table an item came from.
#pragma once
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include "core/data.hpp"

enum ItemKind { IK_MATERIAL, IK_THROWN, IK_LAUNCHER, IK_AMMO, IK_CONSUMABLE, IK_BACKPACK, IK_TOOL, IK_PLACEABLE, IK_CARRIED, IK_BABY, IK_FARMBABY };
[[maybe_unused]] static const char* ITEM_KIND_NAME[] = {"MATERIAL", "THROWN WEAPON", "LAUNCHER", "AMMUNITION", "CONSUMABLE", "BACKPACK", "GATHERING TOOL", "PLACEABLE", "CARRIED GEAR", "BABY ANIMAL", "BABY FARM ANIMAL"};
static_assert(sizeof(ITEM_KIND_NAME) / sizeof(ITEM_KIND_NAME[0]) == IK_FARMBABY + 1, "every item kind needs a display name");

// ---- id space: contiguous ranges, in the order of the legacy enums
constexpr int ITEM_MAT0 = 0;
constexpr int ITEM_WPN0 = ITEM_MAT0 + M_COUNT;
constexpr int ITEM_AMMO0 = ITEM_WPN0 + W_COUNT;
enum ConsumableId { C_BANDAGE, C_SALVE, C_TONIC, C_COOKED, C_BREW, C_CACTUSWATER, C_POULTICE, C_MEDICINE, C_JERKY, C_STEW, C_VIGOR, C_NIGHTSIGHT, C_OMELET, C_BREAD, C_CHOWDER, C_PIE, C_VEGSTEW, C_RATATOUILLE, C_BEETSOUP, C_COUNT };
constexpr int ITEM_CONS0 = ITEM_AMMO0 + AM_COUNT;
enum PackId { PK_SATCHEL, PK_TRAPPER, PK_EXPLORER, PK_EXPEDITION, PK_COUNT };  // bags: crafted, worn in the bag slot, each raises the carrying-weight limit
constexpr int ITEM_PACK0 = ITEM_CONS0 + C_COUNT;
// gathering tools: axes cut trees, pickaxes break rock and ore; a higher tier is faster and gives more (see resources.hpp for what needs which tier)
enum ToolType { TT_AXE, TT_PICK, TT_HOE, TT_CAN, TT_SICKLE, TT_ROD, TT_SHOVEL, TT_COUNT };  // hoe, watering can and sickle are the farm tools (homestead.hpp)
enum ToolId { TL_AXE1, TL_AXE2, TL_AXE3, TL_AXE4, TL_PICK1, TL_PICK2, TL_PICK3, TL_PICK4, TL_HOE, TL_CAN, TL_SICKLE, TL_ROD, TL_SHOVEL, TL_COUNT };
struct ToolDef {
    const char* name;
    int type, tier;      // tier 1..4: stone, copper, iron, gilded
    float speed;         // swing speed multiplier
    float bonus;         // chance of one extra piece from a finished resource
    const char* blurb;
};
static const ToolDef TOOLDEF[TL_COUNT] = {
    {"STONE AXE", TT_AXE, 1, 1.0f, 0.00f, "CHOPS ANY TREE - SLOWLY"},
    {"COPPER AXE", TT_AXE, 2, 1.4f, 0.10f, "FASTER, A LITTLE MORE WOOD"},
    {"IRON AXE", TT_AXE, 3, 1.9f, 0.20f, "FAST AND STURDY"},
    {"GILDED AXE", TT_AXE, 4, 2.5f, 0.35f, "THE BEST AXE - GOLD-BANDED IRON"},
    {"STONE PICKAXE", TT_PICK, 1, 1.0f, 0.00f, "BREAKS STONE AND COPPER"},
    {"COPPER PICKAXE", TT_PICK, 2, 1.4f, 0.10f, "CAN CRACK IRON ORE"},
    {"IRON PICKAXE", TT_PICK, 3, 1.9f, 0.20f, "OPENS GOLD VEINS AND CRYSTAL"},
    {"GILDED PICKAXE", TT_PICK, 4, 2.5f, 0.35f, "THE BEST PICKAXE - FASTEST, MOST ORE"},
    {"FARMER'S HOE", TT_HOE, 1, 1.0f, 0.00f, "TILLS SOIL FOR FARM PLOTS - DIGS UP ROOT CROPS"},
    {"WATERING CAN", TT_CAN, 1, 1.0f, 0.00f, "WATERS CROPS - REFILL AT A WELL OR THE WATER'S EDGE"},
    {"SICKLE", TT_SICKLE, 1, 1.0f, 0.00f, "CUTS WHEAT AND CORN"},
    {"FISHING ROD", TT_ROD, 1, 1.0f, 0.00f, "CAST AT ANY WATER - CLICK AGAIN WHEN THE BOBBER DIPS"},
    {"SHOVEL", TT_SHOVEL, 1, 1.0f, 0.00f, "DIGS HOLES AT THE HOMESTEAD - POUR WATER IN FOR A POND"},
};
enum PlaceId { PL_CAMPFIRE, PL_CHEST, PL_COUNT };
constexpr int ITEM_TOOL0 = ITEM_PACK0 + PK_COUNT;
constexpr int ITEM_PLACE0 = ITEM_TOOL0 + TL_COUNT;
// Carried gear works while it is in the pack (like a tool: no equip step, it just has to be on you). Each takes a pack slot.
enum CarriedId { CG_WOLFCLOAK, CG_PARKA, CG_DESERTWRAPS, CG_VENOMWRAPS, CG_WADERS, CG_HARNESS, CG_QUIVER,
                 CG_LANTERN, CG_GEMRING, CG_FROSTWARD, CG_SILVERCHARM, CG_CROWN, CG_HEART, CG_SADDLEBAG, CG_STRAWHAT, CG_FARMBOOTS, CG_PORTERBELT,
                 CG_ARMOR1, CG_ARMOR2, CG_ARMOR3, CG_ARMOR4, CG_ARMOR5, CG_ARMOR6, CG_ARMOR7, CG_ARMOR8, CG_BOOTS1, CG_BOOTS2, CG_BOOTS3, CG_COUNT };  // CG_ARMOR*: body armor tiers 1-8, CG_BOOTS*: boots tiers 1-3 (all crafted, as many as you like)  // CG_LANTERN..CG_HEART: mine and dungeon gear
// Where carried gear is worn (the paper doll of the pack). Gear only works while it is worn; two accessory slots take any "charm".
enum EqSlot { EQ_HEAD, EQ_BODY, EQ_BELT, EQ_FEET, EQ_BACK, EQ_ACC1, EQ_ACC2, EQ_CLOAK, EQ_COUNT };
static const char* const EQ_NAME[EQ_COUNT] = {"HEAD", "BODY", "BELT", "FEET", "BACK", "CHARM", "CHARM", "CLOAK"};
// the slot each CarriedId goes to (EQ_ACC1 = either accessory slot), in CarriedId order
constexpr int CG_SLOT[CG_COUNT] = {EQ_CLOAK, EQ_CLOAK, EQ_CLOAK, EQ_CLOAK, EQ_FEET, EQ_BELT, EQ_BACK, EQ_ACC1, EQ_ACC1, EQ_CLOAK, EQ_ACC1, EQ_HEAD, EQ_ACC1, EQ_BACK, EQ_HEAD, EQ_FEET, EQ_BELT,
                                   EQ_BODY, EQ_BODY, EQ_BODY, EQ_BODY, EQ_BODY, EQ_BODY, EQ_BODY, EQ_BODY, EQ_FEET, EQ_FEET, EQ_FEET};
constexpr int armorLevelOf(int cg) { return cg >= CG_ARMOR1 && cg <= CG_ARMOR8 ? cg - CG_ARMOR1 + 1 : 0; }
constexpr int bootsLevelOf(int cg) { return cg >= CG_BOOTS1 && cg <= CG_BOOTS3 ? cg - CG_BOOTS1 + 1 : 0; }
constexpr int ITEM_CARRY0 = ITEM_PLACE0 + PL_COUNT;
// a baby wild animal to raise at the homestead (mounts.hpp): one id per species, the rarity tier lives in the slot's q
constexpr int ITEM_BABY0 = ITEM_CARRY0 + CG_COUNT;
constexpr int FARM_BABIES = 7;  // the farm animals of the Homestead (DA_COUNT in farming/homestead.hpp): bought at the General Store as babies
constexpr int ITEM_FBABY0 = ITEM_BABY0 + A_COUNT;
constexpr int ITEM_COUNT = ITEM_FBABY0 + FARM_BABIES;
constexpr int itemFarmBaby(int k) { return ITEM_FBABY0 + k; }
constexpr int itemBaby(int kind) { return ITEM_BABY0 + kind; }
constexpr int itemCarry(int c) { return ITEM_CARRY0 + c; }
constexpr int itemTool(int t) { return ITEM_TOOL0 + t; }
constexpr int itemPlace(int k) { return ITEM_PLACE0 + k; }
constexpr int itemCons(int c) { return ITEM_CONS0 + c; }

constexpr int itemMat(int m) { return ITEM_MAT0 + m; }
constexpr int itemWpn(int w) { return ITEM_WPN0 + w; }
constexpr int itemAmmo(int a) { return ITEM_AMMO0 + a; }

struct ItemDef {
    std::string name;
    int kind;
    int stack;        // largest stack in one inventory slot
    int price;        // sell value in coins per piece (0 = cannot be sold)
    int rarity;       // 0 common .. 3 legendary, for display only
    std::string blurb;
    int ref;          // index into the legacy table (Mat / Wpn / Ammo / consumable / pack)
    int carry;        // bags: the carrying-weight limit (kg) they give while worn
    float weight = 0; // kg per piece (filled in below from the weight tables, so every item has exactly one weight)
};

// The pack always has INV_SLOTS slots and every stackable item stacks to MAX_STACK; what limits a hunter is how much they can CARRY.
// Bags never add slots or change stack sizes, they only raise the weight limit.
constexpr int INV_SLOTS = 100;
constexpr int MAX_STACK = 999;
constexpr int STACK_MAT = MAX_STACK, STACK_AMMO = MAX_STACK, STACK_CONS = MAX_STACK, STACK_WPN = MAX_STACK;
constexpr int STACK_GEAR = MAX_STACK;  // carried gear and the babies stack (one tier per stack; wearing or using takes one out). Launchers, tools and bags are one to a slot (stack 1)
constexpr int BASE_CARRY_KG = 50;                              // with no bag
constexpr int PACK_CARRY_KG[PK_COUNT] = {100, 150, 200, 300};  // satchel, trapper, explorer, expedition
constexpr int itemPack(int k) { return ITEM_PACK0 + k; }

// ---- weights in kg, per piece: the one place item weights are defined
inline float matWeight(int m) {
    static const float W[M_COUNT] = {
        /*MEAT*/ 0.8f, /*HIDE*/ 1.5f, /*BONE*/ 0.5f, /*ORGAN*/ 0.4f, /*FUR*/ 1.0f, /*TUSK*/ 1.2f, /*ANTLER*/ 1.5f, /*FEATHER*/ 0.05f, /*HORN*/ 1.0f, /*SCALE*/ 0.4f, /*CLAW*/ 0.2f,
        /*WOOD*/ 1.0f, /*BRANCH*/ 0.5f, /*STONE*/ 2.0f, /*FIBER*/ 0.1f,
        /*HERB*/ 0.1f, /*MUSHROOM*/ 0.1f, /*SAGE*/ 0.1f, /*PULP*/ 0.2f, /*BOGWORT*/ 0.1f, /*NIGHTSHADE*/ 0.1f, /*FROSTBLOOM*/ 0.1f, /*ALPINE*/ 0.1f,
        /*COPPER*/ 2.5f, /*IRON*/ 3.0f, /*GOLD*/ 4.0f, /*AMBER*/ 0.3f, /*CRYSTAL*/ 0.5f,
        /*ROPE*/ 0.4f, /*COPPERBAR*/ 2.0f, /*IRONBAR*/ 2.5f, /*GOLDBAR*/ 3.5f,
        // trophies: small, exclusive pieces
        0.2f, 0.3f, 0.4f, 0.3f,  0.1f, 0.1f, 0.2f, 0.2f, 0.1f, 0.2f, 0.4f,  0.2f, 0.1f, 0.4f, 0.2f, 0.3f, 0.3f,  0.1f, 0.2f, 0.2f, 0.3f, 0.3f, 0.3f,  0.3f, 0.4f, 0.1f, 0.3f, 0.2f, 0.05f,
        /*FAT*/ 0.5f,
        /*PLANK*/ 1.5f, /*LEATHER*/ 1.0f, /*BONEFRAG*/ 0.2f, /*EXTRACT*/ 0.1f, /*GREASE*/ 0.3f,
        /*ROSE*/ 0.05f, /*TULIP*/ 0.05f, /*LAVENDER*/ 0.05f, /*SUNFLOWER*/ 0.1f, /*BOUQUET*/ 0.3f,
        /*COAL*/ 1.5f, /*SILVER*/ 2.8f, /*CAVECRYSTAL*/ 0.6f, /*GEM*/ 0.2f, /*STEELBAR*/ 2.5f, /*SILVERBAR*/ 2.0f,
        /*BATWING*/ 0.1f, /*SILK*/ 0.1f, /*SPIDERFANG*/ 0.15f, /*GOLEMCORE*/ 3.0f, /*CAVEPELT*/ 1.2f,
        /*ICEBONE*/ 0.6f, /*FROSTFANG*/ 0.2f, /*ICESHARD*/ 0.3f, /*KNIGHTPLATE*/ 2.0f, /*FROSTRUNE*/ 0.3f, /*ETERNALICE*/ 0.8f, /*CRYPTKEY*/ 0.1f,
        /*BERRY*/ 0.05f, /*WHEAT*/ 0.2f, /*CARROT*/ 0.15f, /*POTATO*/ 0.3f, /*CABBAGE*/ 0.6f, /*CORN*/ 0.25f, /*TOMATO*/ 0.2f, /*PUMPKIN*/ 3.0f, /*STRAWBERRY*/ 0.05f,
        0.01f, 0.01f, 0.02f, 0.01f, 0.01f, 0.01f, 0.02f, 0.01f,
        /*EGG*/ 0.06f, /*DUCKEGG*/ 0.08f, /*MILK*/ 1.0f, /*WOOL*/ 0.4f, /*TRUFFLE*/ 0.15f, /*HAY*/ 0.5f,
        /*TROUT*/ 0.8f, /*BASS*/ 1.0f, /*CATFISH*/ 1.8f, /*EEL*/ 0.7f, /*CHAR*/ 0.6f, /*PIKE*/ 1.6f,
        /*NEW CROPS*/ 0.3f, 0.3f, 0.1f, 0.3f, 0.3f, 0.2f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f, 0.01f,
        /*FLOUR*/ 0.5f, /*BUTTER*/ 0.4f, /*CHEESE*/ 0.8f, /*JAM*/ 0.4f, /*PICKLES*/ 0.5f,
        /*VOIDSHARD*/ 0.4f, /*GLOWCAP*/ 0.1f, /*RELIC*/ 0.5f};
    return W[m];
}
inline float wpnWeight(int w) {
    static const float W[W_COUNT] = {0.3f, 0.5f, 2.0f, 1.5f, 1.5f, 3.5f, 2.0f, 3.0f, 2.0f, 0.6f, 2.5f, 2.0f, 3.5f, 1.5f, 2.5f, 2.5f, 3.5f, 3.0f, 0.6f, 3.0f};
    return W[w];
}

inline const std::array<ItemDef, ITEM_COUNT>& itemTable() {
    static const std::array<ItemDef, ITEM_COUNT> T = [] {
        std::array<ItemDef, ITEM_COUNT> t{};
        for (int m = 0; m < M_COUNT; m++) t[itemMat(m)] = {MAT_NAME[m], IK_MATERIAL, STACK_MAT, MAT_PRICE[m], MAT_PRICE[m] >= 20 ? 2 : (MAT_PRICE[m] >= 12 ? 1 : 0), MAT_BLURB[m], m, 0};
        for (int w = 0; w < W_COUNT; w++)
            t[itemWpn(w)] = {WPN[w].name, isLauncher(w) ? IK_LAUNCHER : IK_THROWN, isLauncher(w) ? 1 : STACK_WPN, 0, 0, WPN[w].blurb, w, 0};
        for (int a = 0; a < AM_COUNT; a++) t[itemAmmo(a)] = {AMMO[a].name, IK_AMMO, STACK_AMMO, 1, 0, "USED UP WHEN IT HITS, A MISS CAN BE PICKED UP", a, 0};
        t[ITEM_CONS0 + C_BANDAGE] = {"BANDAGE", IK_CONSUMABLE, STACK_CONS, 0, 0, "HEALS 45 HP", C_BANDAGE, 0};
        t[ITEM_CONS0 + C_SALVE] = {"HERBAL SALVE", IK_CONSUMABLE, STACK_CONS, 0, 0, "HEALS 30 HP - MADE FROM WILD HERBS", C_SALVE, 0};
        t[ITEM_CONS0 + C_TONIC] = {"BOG TONIC", IK_CONSUMABLE, STACK_CONS, 0, 1, "STRONG MEDICINE - HEALS 90 HP", C_TONIC, 0};
        t[ITEM_CONS0 + C_COOKED] = {"COOKED MEAT", IK_CONSUMABLE, STACK_CONS, 0, 0, "HEALS 35 HP AND RESTORES STAMINA", C_COOKED, 0};
        t[ITEM_CONS0 + C_BREW] = {"WARM BREW", IK_CONSUMABLE, STACK_CONS, 0, 1, "NO COLD DRAIN IN THE SNOW FOR 3 MINUTES", C_BREW, 0};
        t[ITEM_CONS0 + C_CACTUSWATER] = {"CACTUS WATER", IK_CONSUMABLE, STACK_CONS, 0, 0, "RESTORES STAMINA, NO HEAT DRAIN FOR 2 MINUTES", C_CACTUSWATER, 0};
        t[ITEM_CONS0 + C_POULTICE] = {"HEALING POULTICE", IK_CONSUMABLE, STACK_CONS, 0, 0, "HEALS 60 HP", C_POULTICE, 0};
        t[ITEM_CONS0 + C_MEDICINE] = {"HERBAL MEDICINE", IK_CONSUMABLE, STACK_CONS, 0, 2, "STRONG MEDICINE - HEALS 120 HP", C_MEDICINE, 0};
        t[ITEM_CONS0 + C_JERKY] = {"DRIED MEAT", IK_CONSUMABLE, STACK_CONS, 0, 0, "HEALS 20 HP AND RESTORES STAMINA", C_JERKY, 0};
        t[ITEM_CONS0 + C_STEW] = {"HUNTER'S STEW", IK_CONSUMABLE, STACK_CONS, 0, 1, "HEALS 85 HP AND RESTORES STAMINA", C_STEW, 0};
        t[ITEM_CONS0 + C_VIGOR] = {"VELVET TONIC", IK_CONSUMABLE, STACK_CONS, 0, 2, "HEALS 55 HP, FULL STAMINA, 15% FASTER FOR 90 SECONDS", C_VIGOR, 0};
        t[ITEM_CONS0 + C_NIGHTSIGHT] = {"NIGHTSIGHT TONIC", IK_CONSUMABLE, STACK_CONS, 0, 2, "THE NIGHT LOOKS LIKE DUSK FOR 5 MINUTES", C_NIGHTSIGHT, 0};
        t[ITEM_CONS0 + C_OMELET] = {"FARM OMELET", IK_CONSUMABLE, STACK_CONS, 0, 1, "HEALS 60 HP AND RESTORES STAMINA", C_OMELET, 0};
        t[ITEM_CONS0 + C_BREAD] = {"WHEAT BREAD", IK_CONSUMABLE, STACK_CONS, 0, 0, "HEALS 40 HP AND RESTORES STAMINA", C_BREAD, 0};
        t[ITEM_CONS0 + C_CHOWDER] = {"FISH CHOWDER", IK_CONSUMABLE, STACK_CONS, 0, 1, "HEALS 100 HP AND WARMS YOU FOR 2 MINUTES", C_CHOWDER, 0};
        t[ITEM_CONS0 + C_PIE] = {"BERRY PIE", IK_CONSUMABLE, STACK_CONS, 0, 1, "HEALS 50 HP, 15% FASTER FOR 60 SECONDS", C_PIE, 0};
        t[ITEM_CONS0 + C_VEGSTEW] = {"VEGETABLE STEW", IK_CONSUMABLE, STACK_CONS, 0, 1, "HEALS 80 HP AND RESTORES STAMINA", C_VEGSTEW, 0};
        t[ITEM_CONS0 + C_RATATOUILLE] = {"RATATOUILLE", IK_CONSUMABLE, STACK_CONS, 0, 1, "HEALS 90 HP, 15% FASTER FOR 90 SECONDS", C_RATATOUILLE, 0};
        t[ITEM_CONS0 + C_BEETSOUP] = {"CREAMY BEET SOUP", IK_CONSUMABLE, STACK_CONS, 0, 1, "HEALS 120 HP AND WARMS YOU FOR 3 MINUTES", C_BEETSOUP, 0};
        static const char* pn[PK_COUNT] = {"HIDE SATCHEL", "TRAPPER PACK", "EXPLORER PACK", "EXPEDITION PACK"};
        static const float pw[PK_COUNT] = {1.0f, 1.5f, 2.0f, 2.5f};
        for (int k = 0; k < PK_COUNT; k++) {
            t[itemPack(k)] = {pn[k], IK_BACKPACK, 1, 0, k, "", k, PACK_CARRY_KG[k], pw[k]};
            t[itemPack(k)].blurb = "WEARABLE BAG - CARRY UP TO " + std::to_string(PACK_CARRY_KG[k]) + " KG";
        }
        for (int k = 0; k < TL_COUNT; k++) t[itemTool(k)] = {TOOLDEF[k].name, IK_TOOL, 1, 0, TOOLDEF[k].tier >= 3 ? 2 : 1, TOOLDEF[k].blurb, k, 0};
        t[itemPlace(PL_CAMPFIRE)] = {"CAMPFIRE", IK_PLACEABLE, STACK_CONS, 0, 0, "SMELT, COOK AND KEEP WARM - USE TO PLACE", PL_CAMPFIRE, 0};
        t[itemPlace(PL_CHEST)] = {"STORAGE CHEST", IK_PLACEABLE, STACK_CONS, 0, 0, "20 SLOTS OF STORAGE - USE TO PLACE", PL_CHEST, 0};
        struct CarriedText { const char* name; const char* blurb; int rarity; };
        static const CarriedText ct[CG_ARMOR1] = {
            {"WOLF PELT CLOAK", "CARRIED: HALVES THE COLD DRAIN IN THE SNOWFIELDS", 1},
            {"COLD-WEATHER PARKA", "CARRIED: NO COLD DRAIN IN THE SNOWFIELDS", 2},
            {"DESERT PROTECTION GEAR", "CARRIED: 70% LESS HEAT DRAIN, IMMUNE TO THORNS", 1},
            {"POISON-RESISTANT WRAPS", "CARRIED: IMMUNE TO POISON PLANTS, -35% SNAKE BITES", 2},
            {"BOG WADERS", "CARRIED: MUD AND MURK NO LONGER SLOW YOU", 1},
            {"CLIMBER'S HARNESS", "CARRIED: 60% LESS THIN-AIR DRAIN IN THE MOUNTAINS", 1},
            {"REINFORCED QUIVER", "CARRIED: HALF AS MANY MISSED ARROWS AND BOLTS BREAK", 1},
            {"MINER'S LANTERN", "CARRIED: LIGHTS THE DARK FAR WIDER IN MINES AND DUNGEONS", 1},
            {"GEMSET RING", "CARRIED: 15% FASTER MINING AND A CHANCE OF EXTRA ORE", 2},
            {"FROSTWARD CLOAK", "CARRIED: NO COLD DRAIN, -30% DAMAGE FROM ICE ATTACKS", 2},
            {"SILVER CHARM", "CARRIED: +12% DAMAGE AGAINST THE FROZEN DEAD", 2},
            {"CROWN OF THE FROSTBOUND KING", "CARRIED: +15% DAMAGE DEALT, -10% DAMAGE TAKEN", 3},
            {"THE FROZEN HEART", "CARRIED: SLOWLY MENDS YOUR WOUNDS, A LITTLE EVERY MOMENT", 3},
            {"SADDLEBAGS", "CARRIED: YOUR MOUNT CARRIES 50% MORE WEIGHT WHILE YOU RIDE", 1},
            {"STRAW HAT", "CARRIED: HOMESTEAD CROPS GROW 15% FASTER", 0},
            {"FARMER'S BOOTS", "CARRIED: 10% FASTER ON FOOT", 1},
            {"PORTER'S BELT", "CARRIED: +25 KG CARRYING LIMIT", 1},
        };
        for (int k = 0; k < CG_ARMOR1; k++) t[itemCarry(k)] = {ct[k].name, IK_CARRIED, STACK_GEAR, 0, ct[k].rarity, ct[k].blurb, k, 0};
        for (int l = 1; l <= 8; l++) {  // body armor: worn in the BODY slot, as many as you like
            const int k = CG_ARMOR1 + l - 1;
            t[itemCarry(k)] = {gearName(U_ARMOR, l), IK_CARRIED, STACK_GEAR, 0, l >= 7 ? 3 : l >= 4 ? 2 : l >= 2 ? 1 : 0, std::string("WORN ON THE BODY: ") + gearDesc(U_ARMOR, l), k, 0};
        }
        for (int l = 1; l <= 3; l++) {  // boots: worn in the FEET slot
            const int k = CG_BOOTS1 + l - 1;
            t[itemCarry(k)] = {gearName(U_BOOTS, l), IK_CARRIED, STACK_GEAR, 0, l == 3 ? 2 : 1, std::string("WORN ON THE FEET: ") + gearDesc(U_BOOTS, l), k, 0};
        }
        for (int k = 0; k < A_COUNT; k++) t[itemBaby(k)] = {std::string("BABY ") + ANIMAL[k].name, IK_BABY, STACK_GEAR, 0, 1, "RAISE IT AT YOUR HOMESTEAD - GROWN UP, IT CAN BE SADDLED AND RIDDEN", k, 0, 3.0f};
        {  // farm babies: the price is the animal's price at the General Store (set from DOMS by the shop), they cannot be sold
            static const char* const BN[FARM_BABIES] = {"CHICK", "CALF", "LAMB", "PIGLET", "KID", "DUCKLING", "KIT"};
            for (int k = 0; k < FARM_BABIES; k++)
                t[itemFarmBaby(k)] = {std::string("BABY ") + BN[k], IK_FARMBABY, STACK_GEAR, 0, 0, "RAISE IT AT YOUR HOMESTEAD - FEED IT AND IT GROWS UP", k, 0, 2.0f};
        }
        // weights: one table per category (materials / weapons above); the rest by kind
        for (int m = 0; m < M_COUNT; m++) t[itemMat(m)].weight = matWeight(m);
        for (int w = 0; w < W_COUNT; w++) t[itemWpn(w)].weight = wpnWeight(w);
        for (int a = 0; a < AM_COUNT; a++) t[itemAmmo(a)].weight = 0.05f;
        static const float cw[C_COUNT] = {0.1f, 0.2f, 0.4f, 0.5f, 0.5f, 0.4f, 0.2f, 0.3f, 0.3f, 0.6f, 0.3f, 0.3f, 0.4f, 0.3f, 0.6f, 0.5f, 0.5f, 0.5f, 0.5f};
        for (int c = 0; c < C_COUNT; c++) t[ITEM_CONS0 + c].weight = cw[c];
        for (int k = 0; k < TL_COUNT; k++) t[itemTool(k)].weight = TOOLDEF[k].type == TT_AXE ? 2.0f + 0.25f * TOOLDEF[k].tier : TOOLDEF[k].type == TT_PICK ? 2.5f + 0.25f * TOOLDEF[k].tier : 1.5f;
        t[itemPlace(PL_CAMPFIRE)].weight = 4.0f;
        t[itemPlace(PL_CHEST)].weight = 8.0f;
        for (int k = 0; k < CG_COUNT; k++) t[itemCarry(k)].weight = k == CG_QUIVER ? 1.0f : k == CG_SADDLEBAG ? 2.0f : k >= CG_ARMOR1 && k <= CG_ARMOR8 ? 2.0f + 0.5f * (k - CG_ARMOR1) : k >= CG_BOOTS1 ? 1.0f + 0.2f * (k - CG_BOOTS1) : (k >= CG_LANTERN ? 0.8f : 1.5f);
        return t;
    }();
    return T;
}
inline const ItemDef& item(int id) { return itemTable()[id]; }
// only crafted things have a quality: raw and processed materials never do (their icons get no border)
// gear: the things that are one-off results of a craft (a launcher, a tool, a bag, carried gear): never doubled by a skill bonus
inline bool itemIsGear(int id) { return id >= 0 && (item(id).kind == IK_LAUNCHER || item(id).kind == IK_TOOL || item(id).kind == IK_BACKPACK || item(id).kind == IK_CARRIED || item(id).kind == IK_BABY || item(id).kind == IK_FARMBABY); }
inline bool itemHasQuality(int id) { return id >= 0 && item(id).kind != IK_MATERIAL && item(id).kind != IK_BABY && item(id).kind != IK_FARMBABY; }  // (a baby's q is its rarity tier)
inline bool itemValid(int id) { return id >= 0 && id < ITEM_COUNT; }

// ---- recipes in terms of items
inline int recipeItem(const Recipe& R) {
    switch (R.kind) {
        case RK_WEAPON: return itemWpn(R.out);
        case RK_AMMO: return itemAmmo(R.out);
        case RK_ITEM: return R.out;
        default: return ITEM_CONS0 + C_BANDAGE;
    }
}

// "85 KG" / "12.5 KG" style number for weights (one decimal only when needed)
inline std::string kgNum(float kg) {
    char b[24];
    if (kg < 0) kg = 0;
    if (fabsf(kg - roundf(kg)) < 0.05f) snprintf(b, sizeof b, "%d", (int)roundf(kg));
    else snprintf(b, sizeof b, "%.1f", kg);
    return b;
}

// ---- the hotbar: 8 universal quick-access slots (any slot takes any equippable item). Only items the hunter has equipped show up on it.
constexpr int HOT_N = 8;
enum HotKind { HK_ANY };  // what a hotbar slot accepts: any item
constexpr int HOT_KIND[HOT_N] = {HK_ANY, HK_ANY, HK_ANY, HK_ANY, HK_ANY, HK_ANY, HK_ANY, HK_ANY};
[[maybe_unused]] static const char* HOT_KIND_NAME[] = {"ANY", "HEALING", "FOOD", "BUFF"};
// a seed is a material that can be held in hand to sow a plot: its crop index (0..CROP_N-1), or -1 for any other item
inline int seedCropOf(int itemId) {
    if (!itemValid(itemId)) return -1;
    const ItemDef& D = item(itemId);
    return D.kind == IK_MATERIAL ? seedMatCrop(D.ref) : -1;
}
constexpr int HAND_SEED0 = TT_COUNT;  // Player::hand >= HAND_SEED0 (and < HAND_ITEM): seeds are in hand, crop = hand - HAND_SEED0
constexpr int HAND_ITEM = 100;  // Player::hand: any other hotbar item is in hand (food, structure, material...): a click uses it
inline bool isFarmToolType(int type) { return type == TT_HOE || type == TT_CAN || type == TT_SICKLE || type == TT_SHOVEL; }
// can this item go on the hotbar? Every slot is universal and takes every kind of item (weapons, ammunition, food, tools, materials, seeds,
// structures, bags). What an item does in hand depends on its kind (Game::hotSelect / hotClick).
inline bool hotAccepts(int /*slotKind*/, int itemId) { return itemValid(itemId); }

#include "crafting/recipes.hpp"  // the recipe table needs the item ids above
