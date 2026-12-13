// game_inventory.cpp - pack screen actions, consumables, the shop economy and quests.
#include <cstdio>
#include <fstream>
#include <sstream>
#include "core/game.hpp"
#include "core/logic_util.hpp"

// ================================================================= inventory screen

// Eat / drink / apply one consumable (used from the pack and by the Q quick-heal key).
bool Game::useConsumable(int c) {
    const int id = itemCons(c);
    if (p.inv.count(id) <= 0) return false;
    const float qs = qualityDef(p.inv.bestQuality(id)).stat;  // the finest one is used first and works that much better
    auto heal = [&](int amount) {
        if (p.hp >= p.maxhp) {
            msg("YOU ARE AT FULL HEALTH", C_DIM);
            audio.play(S_ERROR);
            return false;
        }
        amount = (int)lroundf(amount * qs * (1.f + skillBonus(SK_SURVIVAL)));
        p.hp = std::min(p.maxhp, p.hp + amount);
        fxSparkle(p.pos, HEX(0x7fe08a), 10, 18);  // green sparkles rise
        ftext(p.pos + V2(0, -24), "+" + S(amount) + " HP", C_GREEN, 1.1f);
        return true;
    };
    switch (c) {
        case C_BANDAGE: if (!heal(BANDAGE_HEAL)) return false; break;
        case C_SALVE: if (!heal(30)) return false; break;
        case C_TONIC: if (!heal(90)) return false; break;
        case C_COOKED:
            if (!heal(35)) return false;
            p.stamina = 100.f;
            p.exhausted = false;
            break;
        case C_BREW:
            if (p.warmT > 60.f) {
                msg("YOU ARE ALREADY WARM", C_DIM);
                audio.play(S_ERROR);
                return false;
            }
            p.warmT = 180.f;
            fxEmbers(p.pos, 12);
            ftext(p.pos + V2(0, -24), "WARM!", C_ORANGE, 1.2f);
            break;
        case C_CACTUSWATER:
            p.stamina = 100.f;
            p.exhausted = false;
            p.coolT = 120.f;
            fxDrops(p.pos + V2(0, -6), HEX(0x7ec8f0), 14);
            ftext(p.pos + V2(0, -24), "REFRESHED!", C_BLUE, 1.2f);
            break;
        case C_POULTICE: if (!heal(60)) return false; break;
        case C_MEDICINE: if (!heal(120)) return false; break;
        case C_JERKY:
            if (!heal(20)) return false;
            p.stamina = 100.f;
            p.exhausted = false;
            break;
        case C_STEW:
            if (!heal(85)) return false;
            p.stamina = 100.f;
            p.exhausted = false;
            break;
        case C_VIGOR:
            if (p.hp >= p.maxhp && p.swiftT > 30.f) {
                msg("YOU ARE ALREADY INVIGORATED", C_DIM);
                audio.play(S_ERROR);
                return false;
            }
            p.hp = std::min(p.maxhp, p.hp + 55.f);
            p.stamina = 100.f;
            p.exhausted = false;
            p.swiftT = 90.f;
            fxRing(p.pos, HEX(0x8be07a), 18, 24), fxSparkle(p.pos, HEX(0xd8f08a), 12, 24);
            ftext(p.pos + V2(0, -24), "INVIGORATED!", C_GREEN, 1.2f);
            break;
        case C_NIGHTSIGHT:
            if (p.nightT > 120.f) {
                msg("YOUR EYES ARE ALREADY SHARP", C_DIM);
                audio.play(S_ERROR);
                return false;
            }
            p.nightT = 300.f;
            fxSparkle(p.pos + V2(0, -12), HEX(0x9fd4ff), 12, 18);
            ftext(p.pos + V2(0, -24), "NIGHTSIGHT!", C_BLUE, 1.2f);
            break;
        case C_OMELET:
            if (!heal(60)) return false;
            p.stamina = 100.f;
            p.exhausted = false;
            break;
        case C_BREAD:
            if (!heal(40)) return false;
            p.stamina = 100.f;
            p.exhausted = false;
            break;
        case C_CHOWDER:
            if (!heal(100)) return false;
            p.warmT = std::max(p.warmT, 120.f);
            fxEmbers(p.pos, 12);
            ftext(p.pos + V2(0, -34), "WARM!", C_ORANGE, 1.2f);
            break;
        case C_PIE:
            if (!heal(50)) return false;
            p.swiftT = 60.f;
            fxSparkle(p.pos, HEX(0xb6f07a), 8, 16);
            ftext(p.pos + V2(0, -34), "SPRY!", C_GREEN, 1.2f);
            break;
        case C_VEGSTEW:
            if (!heal(80)) return false;
            p.stamina = 100.f;
            p.exhausted = false;
            break;
        case C_RATATOUILLE:
            if (!heal(90)) return false;
            p.swiftT = 90.f;
            fxSparkle(p.pos, HEX(0xb6f07a), 8, 16);
            ftext(p.pos + V2(0, -34), "SPRY!", C_GREEN, 1.2f);
            break;
        case C_BEETSOUP:
            if (!heal(120)) return false;
            p.warmT = std::max(p.warmT, 180.f);
            fxEmbers(p.pos, 12);
            ftext(p.pos + V2(0, -34), "WARM!", C_ORANGE, 1.2f);
            break;
        default: return false;
    }
    p.inv.takeBest(id);
    p.useT = hunterClip(HS_USE).total();  // plays the use animation
    audio.play(S_PICKUP);
    grantXp(SK_SURVIVAL, 2);  // only reached when the item really took effect (refusals return earlier)
    return true;
}

// Equip a weapon or use a consumable from the pack. Returns true when something happened.
bool Game::useSlot(int slot) {
    if (slot < 0 || slot >= p.bagCap() || p.inv.slots[slot].empty()) return false;
    const int id = p.inv.slots[slot].item;
    const ItemDef& D = item(id);
    switch (D.kind) {
        case IK_THROWN:
        case IK_LAUNCHER:  // equip it on the hotbar (or, if it is already there, take it in hand)
            if (p.equippedWpn(D.ref)) {
                p.sel = D.ref;
                p.charging = false;
                msg("IN HAND: " + D.name, C_GOLD);
                audio.play(S_CLICK);
                return true;
            }
            return equipHot(id);
        case IK_BACKPACK: return equipBag(slot);
        case IK_AMMO:
            for (int w = 0; w < W_COUNT; w++)  // ammunition equips the launcher that fires it
                if (WPN[w].ammo == D.ref && p.wpn(w) > 0) {
                    if (p.equippedWpn(w)) {
                        p.sel = w;
                        msg("IN HAND: " + std::string(WPN[w].name), C_GOLD);
                        audio.play(S_CLICK);
                        return true;
                    }
                    return equipHot(itemWpn(w));
                }
            msg("YOU HAVE NOTHING THAT FIRES " + D.name + "S", C_RED);
            audio.play(S_ERROR);
            return false;
        case IK_BABY: {  // raise it at the homestead: it becomes a growing mount in the yard
            if (!inHomestead()) { msg("RAISE IT AT YOUR HOMESTEAD", C_DIM); return false; }
            if ((int)hs.animals.size() >= H_MAX_ANIMALS) { msg("THE HOMESTEAD IS FULL OF ANIMALS", C_RED); audio.play(S_ERROR); return false; }
            const int tier = p.inv.slots[slot].q;
            p.inv.removeQ(id, tier, 1);
            hsAddAnimal(DA_MOUNT, p.pos + V2(frng.range(-14, 14), 18), true, -1, D.ref, tier);
            msg(std::string("YOU SET THE BABY ") + ANIMAL[D.ref].name + " DOWN - FEED IT AND IT WILL GROW", C_GREEN);
            audio.play(S_CLICK);
            return true;
        }
        case IK_FARMBABY: {  // a bought baby farm animal: set it down at the homestead, on the tile under the cursor when that is within reach
            if (!inHomestead()) { msg("RAISE IT AT YOUR HOMESTEAD", C_DIM); return false; }
            if ((int)hs.animals.size() >= H_MAX_ANIMALS) { msg("THE HOMESTEAD IS FULL OF ANIMALS", C_RED); audio.play(S_ERROR); return false; }
            V2 at = p.pos + V2(frng.range(-14, 14), 18);
            const V2 cur(in.mx + camX, in.my + camY);
            if (state == ST_PLAY && dist(cur, p.pos) <= PLACE_REACH && !world.solidTile((int)floorf(cur.x / TS), (int)floorf(cur.y / TS))) at = cur;
            p.inv.remove(id, 1);
            hsAddAnimal(D.ref, at, true, -1);
            msg(std::string("A BABY ") + DOMS[D.ref].name + " JOINS YOUR HOMESTEAD - ASSIGN IT A HOME", C_GREEN);
            audio.play(S_CLICK);
            return true;
        }
        case IK_CONSUMABLE: return useConsumable(D.ref);
        case IK_TOOL:
            if (isFarmType(TOOLDEF[D.ref].type)) return equipFarmTool(slot);
            if (TOOLDEF[D.ref].type == TT_AXE || TOOLDEF[D.ref].type == TT_PICK) return equipGatherTool(slot);
            msg("EQUIP THE ROD ON THE HOTBAR TO FISH", C_DIM);
            return false;
        case IK_CARRIED: return equipCarried(slot);
        case IK_PLACEABLE:
            if (placeStructure(D.ref)) {
                state = ST_PLAY;  // close the pack so the new structure is visible
                return true;
            }
            return false;
        default:
            if (seedCropOf(id) >= 0) {  // seeds are equipped on the hotbar and sown with a click on tilled soil
                if (p.hotSlotOf(id) >= 0) { hotSelect(p.hotSlotOf(id)); return true; }
                return equipHot(id);
            }
            if (D.kind == IK_MATERIAL) { msg(D.name + " - SELL IT AT THE SHOP", C_DIM); return false; }
            msg(D.name + " - SELL IT AT THE SHOP", C_DIM);
            return false;
    }
}

void Game::updateInventory(float dt) {
    updateFx(dt);  // time stands still while the pack is open
    if (amtCtx != AMT_NONE) {
        amountUpdate();
        return;
    }
    if (in.escPressed || in.invToggle) {
        state = ST_PLAY;
        invDrag = -1;
        save();
        audio.play(S_CLICK);
        return;
    }
    if (in.tabPressed) { invTab = (invTab + 1) % 5; invDrag = -1; }
    // cursor: arrow keys / WASD, one step per key press
    const bool now[4] = {in.up, in.down, in.left, in.right};
    const int cap = p.bagCap();
    if (invTab == 0) {
        int dx = (now[3] && !navPrev[3]) - (now[2] && !navPrev[2]), dy = (now[1] && !navPrev[1]) - (now[0] && !navPrev[0]);
        if (dx || dy) {
            int c = invSel % INV_COLS + dx, r = invSel / INV_COLS + dy;
            int rows = (cap + INV_COLS - 1) / INV_COLS;
            c = std::max(0, std::min(INV_COLS - 1, c));
            r = std::max(0, std::min(rows - 1, r));
            invSel = std::min(cap - 1, r * INV_COLS + c);
        }
        if (in.enterPressed) useSlot(invSel);
    }
    if (invTab == 1) {  // crafting list: arrows and the wheel scroll it
        craftScroll += (now[1] && !navPrev[1]) - (now[0] && !navPrev[0]);
        craftScroll -= in.wheel;
    }
    for (int i = 0; i < 4; i++) navPrev[i] = now[i];
}

// ================================================================= economy
bool Game::canAfford(int coins, int m1, int n1, int m2, int n2) const {
    if (p.coins < coins) return false;
    if (m1 >= 0 && p.mat(m1) < n1) return false;
    if (m2 >= 0 && p.mat(m2) < n2) return false;
    return true;
}
void Game::spend(int coins, int m1, int n1, int m2, int n2) {
    p.coins -= coins;
    if (m1 >= 0) p.inv.remove(itemMat(m1), n1);
    if (m2 >= 0) p.inv.remove(itemMat(m2), n2);
}
void Game::sellMat(int m, int n) {
    n = std::min(n, p.mat(m));
    if (n <= 0) return;
    const int gain = n * matSellPrice(m);  // today's price: demand and reputation (game_economy.cpp)
    p.inv.remove(itemMat(m), n);
    p.coins += gain;
    sold += gain;
    audio.play(S_COIN);
    noteSold(gain, m, n);
    questEvent(Q_EARN, 0, gain);
}

// Crafted things sell for what they cost to make, times their quality. Materials are sold by sellMat; things with no recipe
// (boss drops) are not bought. The last, best tool is always kept.
int Game::sellable(int id, int q) const {
    if (!itemHasQuality(id) || itemSellBase(id) <= 0) return 0;
    int n = p.inv.countQ(id, q);
    if (item(id).kind == IK_TOOL && q == p.inv.bestQuality(id)) n--;
    return std::max(0, n);
}
void Game::sellItem(int id, int q, int n) {
    n = std::min(n, sellable(id, q));
    if (n <= 0) return;
    const int gain = n * bonusPrice(qualityPrice(itemSellBase(id), q));
    p.inv.removeQ(id, q, n);
    p.coins += gain;
    sold += gain;
    audio.play(S_COIN);
    fxSparkle(p.pos, C_GOLD, 8, 16);
    ftext(p.pos + V2(0, -24), "+" + S(gain) + " COINS", C_GOLD, 1.0f);
    noteSold(gain);
    questEvent(Q_EARN, 0, gain);
}

// ================================================================= quests
bool Game::nearQuestGiver() const { return dist(p.pos, world.questGiver) < 34; }

// Re-read the current quest from the data table (call whenever questIdx changes).
void Game::refreshQuest() {
    questIdx = std::max(0, questIdx);
    quest = questAt(questIdx);
    questProg = questActive ? std::min(std::max(0, questProg), quest.goal) : 0;
}

// Something happened in the world (a kill, gathered material, a craft, coins earned from selling).
// If it matches the active quest, count it.
void Game::questEvent(int type, int id, int n) {
    if (!questActive || questReady() || quest.type != type) return;
    if (quest.target >= 0 && quest.target != id) return;
    questProg = std::min(quest.goal, questProg + n);
    if (questReady()) {
        msg("QUEST DONE: " + quest.title + " - SEE THE ELDER", C_GREEN);
        fxRing(p.pos, C_GOLD, 20, 26), fxSparkle(p.pos, C_GOLD, 14, 30);
        ftext(p.pos + V2(0, -30), "QUEST DONE!", C_GREEN, 1.6f);
        audio.play(S_QUEST_GOAL, 0.7f);
    }
}

void Game::acceptQuest() {
    if (questActive) return;
    questActive = true;
    questProg = 0;
    msg("QUEST ACCEPTED: " + quest.title, C_GOLD);
    audio.play(S_QUEST_ACCEPT, 0.7f);
    save();
}

void Game::turnInQuest() {
    if (!questReady()) return;
    p.coins += quest.coins;
    std::string reward = S(quest.coins) + " COINS";
    if (quest.mat >= 0 && quest.matN > 0) {
        // materials only fit if the bag has room; anything left over is paid in coins instead
        int give = p.inv.add(itemMat(quest.mat), quest.matN);
        if (give < quest.matN) p.coins += (quest.matN - give) * MAT_PRICE[quest.mat];
        reward += " + " + S(quest.matN) + " " + MAT_NAME[quest.mat];
    }
    if (quest.bandages > 0) {
        p.inv.add(ITEM_CONS0 + C_BANDAGE, quest.bandages);
        reward += " + " + S(quest.bandages) + " BANDAGE";
    }
    msg("QUEST COMPLETE! " + reward, C_GOLD);
    ftext(p.pos + V2(0, -30), "+" + S(quest.coins) + " COINS", C_GOLD, 1.6f);
    audio.play(S_QUEST_DONE, 0.7f);
    audio.play(S_COIN, 0.35f);
    addRep(10);
    questIdx++;
    questActive = false;
    questProg = 0;
    refreshQuest();
    save();
}
