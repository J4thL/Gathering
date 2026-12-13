// Town economy: reputation with the village, the general store's market (demand swings per material) and the daily orders board.
// Everything here is saved with the game (see economySave / economyLoadLine) and reset by newGame() through economyInit().
#include <algorithm>
#include <cmath>
#include "core/game.hpp"
#include "crafting/recipes.hpp"

static const int REP_AT[Game::REP_LEVELS] = {0, 25, 75, 160};
static const char* REP_NAME[Game::REP_LEVELS] = {"STRANGER", "KNOWN", "TRUSTED", "HONORED"};
static const float DEMAND_MIN = 0.7f, DEMAND_MAX = 1.3f;

int Game::repLevel() const {
    int l = 0;
    for (int i = 1; i < REP_LEVELS; i++)
        if (rep >= REP_AT[i]) l = i;
    return l;
}
const char* Game::repName() const { return REP_NAME[repLevel()]; }
int Game::repNext() const { return repLevel() + 1 < REP_LEVELS ? REP_AT[repLevel() + 1] : -1; }

void Game::addRep(int n) {
    if (n <= 0) return;
    const int before = repLevel();
    rep = std::min(rep + n, 100000);
    if (repLevel() > before) {
        msg(std::string("TOWN REPUTATION: ") + repName() + " - BETTER PRICES", C_GOLD);
        audio.play(S_CRAFT);
    }
}

int Game::bonusPrice(int base) const { return std::max(1, (int)(base * (100 + 4 * repLevel()) / 100.0f + 0.5f)); }
int Game::buyPrice(int base) const { return std::max(1, (int)(base * (100 - 5 * repLevel()) / 100.0f + 0.5f)); }
int Game::matSellPrice(int m) const {
    const float d = demand[m] > 0 ? demand[m] : 1.f;
    return std::max(1, (int)(MAT_PRICE[m] * d * (1 + 0.04f * repLevel()) + 0.5f));
}

// Coins earned at the store: every 150 of them earns a point of reputation, and what was sold gets a little less wanted.
void Game::noteSold(int gain, int mat, int n) {
    repAcc += std::max(0, gain);
    while (repAcc >= 150) {
        repAcc -= 150;
        addRep(1);
    }
    if (mat >= 0 && mat < M_COUNT) {
        const float d = demand[mat] > 0 ? demand[mat] : 1.f;
        demand[mat] = std::max(DEMAND_MIN, d - 0.01f * n);
    }
}

void Game::economyInit() {
    rep = repAcc = 0;
    boardMode = false;
    lastDay = 1;
    for (int m = 0; m < M_COUNT; m++) demand[m] = 1.f;
    makeOrders(1);
}

// A new day: demand drifts back toward normal with a small random push, and the board gets fresh orders.
void Game::newDay(int day) {
    Rng r((uint32_t)(31337 + day * 7919));
    for (int m = 0; m < M_COUNT; m++) {
        float d = demand[m] > 0 ? demand[m] : 1.f;
        d += (1.f - d) * 0.25f + r.range(-0.06f, 0.06f);
        demand[m] = std::max(DEMAND_MIN, std::min(DEMAND_MAX, d));
    }
    lastDay = day;
    makeOrders(day);
    msg("NEW DAY - THE STORE HAS NEW ORDERS", C_GOLD);
}

// ---- who asks for what
static const char* CLIENT_NAME[CL_COUNT] = {"BLACKSMITH", "LEATHERWORKS", "WORKSHOP", "GENERAL STORE", "FLOWER SHOP", "SALON", "PRODUCE STALL", "CLOTH STALL", "BAKERY STALL", "HERB STALL", "ELDER HOLT"};
static const char* CLIENT_TAG[CL_COUNT] = {"SMITH", "TANNER", "WORKSHOP", "STORE", "FLOWERS", "SALON", "PRODUCE", "CLOTH", "BAKERY", "HERBS", "ELDER"};
const char* orderClientName(int c) { return CLIENT_NAME[std::max(0, std::min(CL_COUNT - 1, c < 0 ? (int)CL_STORE : c))]; }
const char* orderClientTag(int c) { return CLIENT_TAG[std::max(0, std::min(CL_COUNT - 1, c < 0 ? (int)CL_STORE : c))]; }

struct Want { int mat, lo, hi; };   // a gathered good a client buys: the material and how many it asks for
static const Want WANT_SMITH[] = {{M_IRON, 4, 8}, {M_COPPER, 4, 8}, {M_COAL, 3, 6}, {M_STONE, 6, 12}};
static const Want WANT_TANNER[] = {{M_HIDE, 3, 6}, {M_FUR, 2, 4}, {M_FIBER, 6, 10}, {M_FAT, 3, 6}};
static const Want WANT_WORKSHOP[] = {{M_WOOD, 8, 14}, {M_BRANCH, 6, 12}, {M_STONE, 6, 12}, {M_ROPE, 2, 4}};
static const Want WANT_FLOWER[] = {{M_HERB, 4, 8}, {M_BERRY, 5, 9}, {M_SAGE, 3, 6}};
static const Want WANT_SALON[] = {{M_FAT, 3, 6}, {M_FEATHER, 4, 8}, {M_LAVENDER, 2, 4}, {M_EXTRACT, 1, 3}};
static const Want WANT_PRODUCE[] = {{M_CARROT, 3, 6}, {M_POTATO, 3, 6}, {M_CABBAGE, 2, 4}, {M_CORN, 3, 5}, {M_TOMATO, 3, 6}, {M_PUMPKIN, 1, 2}, {M_STRAWBERRY, 3, 6}};
static const Want WANT_CLOTH[] = {{M_WOOL, 3, 6}, {M_FIBER, 8, 14}, {M_DUCKDOWN, 2, 4}, {M_SILK, 2, 4}};
static const Want WANT_BAKERY[] = {{M_FLOUR, 3, 6}, {M_BUTTER, 2, 4}, {M_EGG, 4, 8}, {M_MILK, 2, 5}};
static const Want WANT_HERBS[] = {{M_HERB, 4, 8}, {M_SAGE, 3, 6}, {M_MUSHROOM, 3, 6}, {M_LAVENDER, 2, 4}};
static const Want* wantsOf(int client, int* n) {
    switch (client) {
        case CL_SMITH: *n = (int)(sizeof(WANT_SMITH) / sizeof(Want)); return WANT_SMITH;
        case CL_TANNER: *n = (int)(sizeof(WANT_TANNER) / sizeof(Want)); return WANT_TANNER;
        case CL_WORKSHOP: *n = (int)(sizeof(WANT_WORKSHOP) / sizeof(Want)); return WANT_WORKSHOP;
        case CL_FLOWER: *n = (int)(sizeof(WANT_FLOWER) / sizeof(Want)); return WANT_FLOWER;
        case CL_SALON: *n = (int)(sizeof(WANT_SALON) / sizeof(Want)); return WANT_SALON;
        case CL_PRODUCE: *n = (int)(sizeof(WANT_PRODUCE) / sizeof(Want)); return WANT_PRODUCE;
        case CL_CLOTH: *n = (int)(sizeof(WANT_CLOTH) / sizeof(Want)); return WANT_CLOTH;
        case CL_BAKERY: *n = (int)(sizeof(WANT_BAKERY) / sizeof(Want)); return WANT_BAKERY;
        default: *n = (int)(sizeof(WANT_HERBS) / sizeof(Want)); return WANT_HERBS;
    }
}
// which client wants a crafted item: ammunition the smith, placeables the workshop, pastries the bakery stall, potions the herb stall, the rest the store
static int clientOfCrafted(int id) {
    const ItemDef& D = item(id);
    if (D.kind == IK_AMMO) return CL_SMITH;
    if (D.kind == IK_PLACEABLE) return CL_WORKSHOP;
    const int c = id - ITEM_CONS0;
    if (c == C_BREAD || c == C_PIE || c == C_OMELET) return CL_BAKERY;
    if (c == C_BANDAGE || c == C_SALVE || c == C_TONIC || c == C_POULTICE || c == C_MEDICINE || c == C_VIGOR || c == C_NIGHTSIGHT || c == C_BREW) return CL_HERBS;
    return CL_STORE;
}

FestivalGift festivalGift(int day) {
    static const FestivalGift G[4] = {{M_GEM, 1}, {M_SILVER, 3}, {M_TRUFFLE, 2}, {M_RARECRYSTAL, 1}};
    return G[(std::max(day, 0) / 7) % 4];
}

bool Game::orderExpired(const Order& o) const { return o.kind == OK_RUSH && !o.done && tod() > RUSH_END; }

int Game::boardMark() const {
    int mark = 0;
    for (const Order& o : orders) {
        if (o.item < 0 || o.done || orderExpired(o)) continue;
        mark = std::max(mark, orderCanFill(o) ? 2 : 1);
    }
    return mark;
}

// Today's three orders, all rebuilt from the day number so the board is the same whenever the game is loaded:
//   1. crafted work (what the hunter can make: the quality asked for grows with reputation), for the client that wants such a thing; on every
//      seventh day it is the FESTIVAL order: the best quality in reach, two and a half times the pay and triple the reputation;
//   2. a shop wants gathered goods (ore, hides, timber, herbs, ...); on about one day in three it is a RUSH order: double pay, but only until dusk;
//   3. a market stall wants gathered or cooked goods (crops, wool, flour, herbs, ...), or a pastry or a potion the hunter has made.
void Game::makeOrders(int day) {
    std::vector<int> pool;
    for (int r = 0; r < RECIPE_N; r++) {
        const Recipe& R = RECIPES[r];
        if (!recipeHasQuality(R) || R.minLv > p.sk.level(R.skill) + 5) continue;
        const int id = recipeItem(R);
        const int k = item(id).kind;
        if (k != IK_CONSUMABLE && k != IK_AMMO && k != IK_PLACEABLE) continue;  // gear you carry or hold is never ordered
        if (itemSellBase(id) <= 0 || std::find(pool.begin(), pool.end(), id) != pool.end()) continue;
        pool.push_back(id);
    }
    makeTrial(day);
    for (Order& o : orders) o = Order();
    Rng r((uint32_t)(9001 + day * 104729));
    const int maxQ = std::min((int)Q_COUNT - 1, repLevel() + (p.sk.rank() >= 2 ? 1 : 0));  // Warden and up are offered better work
    const bool festival = day % 7 == 0;
    auto crafted = [&](Order& o, bool fest) {
        const int pi = r.irange(0, (int)pool.size() - 1);
        o.item = pool[pi];
        pool.erase(pool.begin() + pi);
        o.client = fest ? (int)CL_ELDER : clientOfCrafted(o.item);   // the festival order is Elder Holt's own
        o.q = fest ? maxQ : r.irange(0, maxQ);
        o.n = fest ? r.irange(2, 3) : r.irange(1, 3);
        o.pay = (int)(qualityPrice(itemSellBase(o.item), o.q) * o.n * (fest ? 3.75f : 1.5f) + 0.5f);
        o.rep = (6 + 2 * o.q) * (fest ? 3 : 1);
        o.kind = fest ? OK_FESTIVAL : OK_NORMAL;
    };
    auto gathered = [&](Order& o, int client) {
        int n = 0;
        const Want* w = wantsOf(client, &n);
        const Want& pick = w[r.irange(0, n - 1)];
        o.client = client;
        o.item = itemMat(pick.mat);
        o.q = Q_NORMAL;
        o.n = r.irange(pick.lo, pick.hi);
        o.pay = std::max(1, (int)(itemSellBase(o.item) * o.n * 1.4f + 0.5f));
        o.rep = 3 + std::min(4, o.n / 2);
    };
    if (!pool.empty()) crafted(orders[0], festival);
    else gathered(orders[0], CL_SMITH + r.irange(0, 2));
    static const int SHOPS[5] = {CL_SMITH, CL_TANNER, CL_WORKSHOP, CL_FLOWER, CL_SALON};
    static const int STALLS[4] = {CL_PRODUCE, CL_CLOTH, CL_BAKERY, CL_HERBS};
    gathered(orders[1], SHOPS[r.irange(0, 4)]);
    if (r.irange(0, 2) == 0) {  // a rush order: double pay until dusk
        orders[1].kind = OK_RUSH;
        orders[1].pay *= 2;
    }
    const int stall = STALLS[r.irange(0, 3)];
    if ((stall == CL_BAKERY || stall == CL_HERBS) && !pool.empty() && r.irange(0, 1) == 0) {  // a pastry or a potion, if one is craftable
        std::vector<int> mine;
        for (size_t i = 0; i < pool.size(); i++) if (clientOfCrafted(pool[i]) == stall) mine.push_back((int)i);
        if (!mine.empty()) {
            const int at = mine[r.irange(0, (int)mine.size() - 1)];
            Order& o = orders[2];
            o.item = pool[at];
            o.client = stall;
            o.q = r.irange(0, maxQ);
            o.n = r.irange(1, 3);
            o.pay = (int)(qualityPrice(itemSellBase(o.item), o.q) * o.n * 1.5f + 0.5f);
            o.rep = 6 + 2 * o.q;
            return;
        }
    }
    gathered(orders[2], stall);
}

bool Game::orderCanFill(const Order& o) const {
    if (o.item < 0 || o.done || orderExpired(o)) return false;
    int have = 0;
    for (int q = o.q; q < Q_COUNT; q++) have += p.inv.countQ(o.item, q);
    return have >= o.n;
}

// Hand over the cheapest items that are good enough.
void Game::fillOrder(int i) {
    if (i < 0 || i >= 3 || !orderCanFill(orders[i])) {
        audio.play(S_ERROR);
        return;
    }
    Order& o = orders[i];
    int left = o.n;
    for (int q = o.q; q < Q_COUNT && left > 0; q++) left -= p.inv.removeQ(o.item, q, left);
    const int pay = bonusPrice(o.pay);
    p.coins += pay;
    sold += pay;
    o.done = true;
    addRep(o.rep);
    audio.play(S_COIN);
    msg("ORDER FILLED: +" + S(pay) + " COINS  +" + S(o.rep) + " REPUTATION", C_GOLD);
    ftext(p.pos + V2(0, -24), "+" + S(pay) + " COINS", C_GOLD, 1.0f);
    questEvent(Q_EARN, 0, pay);
    if (o.kind == OK_FESTIVAL) {  // Elder Holt thanks the hunter with a keepsake
        const FestivalGift gf = festivalGift(lastDay);
        const int give = p.inv.add(itemMat(gf.mat), gf.n);
        if (give < gf.n) p.coins += (gf.n - give) * MAT_PRICE[gf.mat];   // a full pack is paid in coins
        msg("ELDER HOLT GIVES YOU " + S(gf.n) + " " + MAT_NAME[gf.mat] + " AS A KEEPSAKE", C_GOLD);
    }
    bool all = true;
    for (const Order& x : orders) all = all && (x.item < 0 || x.done);
    if (all) {  // the whole board done in one day: a bonus of reputation
        addRep(8);
        msg("ALL ORDERS FILLED: +8 REPUTATION", C_GOLD);
    }
    save();
}

void Game::economySave(std::ostream& f) const {
    f << "trial " << trial.kind << ' ' << trial.species << ' ' << trial.need << ' ' << trial.got << ' ' << trial.pay << ' ' << (trial.done ? 1 : 0) << "\n";
    f << "rep " << rep << ' ' << repAcc << ' ' << lastDay << "\ndemand";
    for (int m = 0; m < M_COUNT; m++) f << ' ' << (int)(((demand[m] > 0 ? demand[m] : 1.f) * 1000.f) + 0.5f);
    f << "\n";
    for (int i = 0; i < 3; i++)
        if (orders[i].item >= 0)
            f << "order " << i << ' ' << itemKey(orders[i].item) << ' ' << orders[i].q << ' ' << orders[i].n << ' ' << orders[i].pay << ' ' << orders[i].rep << ' ' << (orders[i].done ? 1 : 0) << ' ' << orders[i].client << ' ' << orders[i].kind << "\n";
}

void Game::economyLoadLine(const std::string& k, std::istringstream& ss) {
    if (k == "rep") {
        long long a = 0, b = 0, d = 1;
        if (ss >> a >> b >> d) {
            rep = (int)std::max(0LL, std::min(100000LL, a));
            repAcc = (int)std::max(0LL, std::min(149LL, b));
            lastDay = (int)std::max(1LL, std::min(1000000LL, d));
        }
    } else if (k == "demand") {
        for (int m = 0; m < M_COUNT; m++) {
            long long v = 1000;
            if (!(ss >> v)) break;
            demand[m] = std::max(DEMAND_MIN, std::min(DEMAND_MAX, (float)v / 1000.f));
        }
    } else if (k == "trial") {
        long long kd = 0, sp = 0, nd = 0, gt = 0, py = 0, dn = 0;
        if (!(ss >> kd >> sp >> nd >> gt >> py >> dn) || (kd < 0 || kd > 2) || sp < 0 || sp >= A_COUNT || nd < 1 || nd > 999) return;
        trial.kind = (int)kd;
        trial.species = (int)sp;
        trial.need = (int)nd;
        trial.got = (int)std::max(0LL, std::min(nd, gt));
        trial.pay = (int)std::max(0LL, std::min(1000000LL, py));
        trial.done = dn != 0;
    } else if (k == "order") {
        long long i = -1, q = 0, n = 0, pay = 0, rp = 0, dn = 0;
        std::string key;
        if (!(ss >> i >> key >> q >> n >> pay >> rp >> dn) || i < 0 || i > 2) return;
        const int id = itemFromKey(key);
        if (!itemValid(id)) return;
        Order& o = orders[i];
        o.item = id;
        o.q = clampQuality((int)q);
        o.n = (int)std::max(1LL, std::min(99LL, n));
        o.pay = (int)std::max(0LL, std::min(1000000LL, pay));
        o.rep = (int)std::max(0LL, std::min(100LL, rp));
        o.done = dn != 0;
        long long cl = -1, kd = 0;   // who asked and what kind (older saves have neither)
        if (ss >> cl >> kd) {
            o.client = (int)std::max(-1LL, std::min((long long)CL_COUNT - 1, cl));
            o.kind = (int)std::max(0LL, std::min(2LL, kd));
        }
    }
}
