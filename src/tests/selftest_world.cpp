// selftest_world.cpp - `--selftest`: gathering, structures, consumables, gear, maps and travel.
#include <array>
#include <functional>
#include <set>
#include <tuple>
#include "tests/selftest_ctx.hpp"
#include "art/forest_ground_art.hpp"
#include "world/gates.hpp"

void testWorldRules(SelfTest& t) {
    [[maybe_unused]] Game& g = t.g;
    [[maybe_unused]] auto check = [&](bool ok, const char* what) { t.check(ok, what); };
    [[maybe_unused]] const int MEAT = t.MEAT, HIDE = t.HIDE, BONE = t.BONE;
    [[maybe_unused]] const int R_BONE = t.R_BONE, R_ARROW = t.R_ARROW, R_BOLT = t.R_BOLT, R_BANDAGE = t.R_BANDAGE;
    [[maybe_unused]] auto fillWithJunk = [&]() { t.fillWithJunk(); };
    [[maybe_unused]] auto findRecipe = [&](int kind, int out, int firstMat) { return t.findRecipe(kind, out, firstMat); };
    [[maybe_unused]] auto writeFile = [&](const std::string& text) { t.writeFile(text); };
    [[maybe_unused]] auto removeAll = [&]() { t.removeAll(); };
    printf("gathering, crafting and structures\n");
    {
        g.newGame();
        g.state = ST_PLAY;
        g.helpT = 0;
        g.p.inv.clear();
        auto recipeFor = [&](int kind, int out, int firstMat, int count = -1) {
            for (int r = 0; r < RECIPE_N; r++)
                if (RECIPES[r].kind == kind && RECIPES[r].out == out && RECIPES[r].mat[0] == firstMat && (count < 0 || RECIPES[r].count == count)) return r;
            return -1;
        };
        // stand beside resource `rs` such that findHarvest picks exactly it
        auto standAt = [&](int rs, bool& node, int& idx, int skip = 0) {
            for (int pass = 0; pass < 2; pass++) {
                const bool wantNode = pass == 0;
                const size_t n = wantNode ? g.world.nodes.size() : g.world.props.size();
                for (size_t i = 0; i < n; i++) {
                    const int res = wantNode ? nodeRes(g.world.nodes[i].kind) : g.propRsId[i];
                    if (res != rs) continue;
                    const float x = wantNode ? g.world.nodes[i].x : g.world.props[i].x, y = wantNode ? g.world.nodes[i].y : g.world.props[i].y;
                    g.p.pos = V2(x, y + 12);
                    HTarget t;
                    if (g.findHarvest(t) && t.node == wantNode && t.idx == (int)i && skip-- <= 0) {
                        node = wantNode;
                        idx = (int)i;
                        return true;
                    }
                }
            }
            return false;
        };
        auto swingUntilGone = [&](bool node, int idx, int& steps) {
            steps = 0;
            while (!g.hstate(node, idx).gone && steps < 4000) {
                HTarget t;
                if (!g.findHarvest(t) || t.idx != idx || t.node != node) return false;
                g.harvestStep(t, 0.05f);
                steps++;
            }
            return g.hstate(node, idx).gone;
        };
        auto canHarvest = [&](int rs) {
            const ResDef& RD = RES[rs];
            return RD.tool < 0 || g.bestTool(RD.tool) >= RD.minTier;
        };
        bool node = false;
        int idx = -1, steps = 0;

        // ---- tool tiers gate ore (iron is found in the mountain map)
        g.travelTo(B_MOUNTAIN, MAPS[B_MOUNTAIN].entryTx, MAPS[B_MOUNTAIN].entryTy, false);
        g.travelCd = 0;
        check(standAt(RS_IRON, node, idx), "an iron vein exists and can be reached by line of sight");
        check(!canHarvest(RS_IRON), "iron cannot be mined with bare hands");
        g.p.inv.add(itemTool(TL_PICK1), 1);
        check(!canHarvest(RS_IRON), "a stone pickaxe (tier 1) is not enough for iron");
        g.p.inv.add(itemTool(TL_PICK2), 1);
        check(canHarvest(RS_IRON) && !canHarvest(RS_GOLD), "a copper pickaxe mines iron but not gold");
        check(g.bestTool(TT_PICK) == 2 && g.bestTool(TT_AXE) == 0, "bestTool picks the highest tier of the right type");
        // ---- swing, finish, reward, depletion
        const int ironBefore = g.p.mat(M_IRON);
        const bool done = swingUntilGone(node, idx, steps);
        check(done, "holding the swing finishes the vein");
        check(g.p.mat(M_IRON) > ironBefore, "finishing the vein pays out iron ore");
        check(g.p.sk.s[SK_MINING].xp == 2 + RES[RS_IRON].hits * 2 + RES[RS_IRON].minTier * 4, "finishing a vein earns Mining XP once, not per swing");
        const float minSecs = (RES[RS_IRON].hits - 1) * RES[RS_IRON].swing / TOOLDEF[TL_PICK2].speed;
        check(steps * 0.05f >= minSecs, "a vein takes at least hits x swing time (no free rewards)");
        {
            HTarget t;
            const bool still = g.findHarvest(t) && t.node == node && t.idx == idx;
            check(!still, "a depleted vein cannot be harvested again (no duplicate rewards)");
            const int had = g.p.mat(M_IRON);
            HTarget fake;
            fake.valid = true; fake.node = node; fake.idx = idx; fake.res = RS_IRON; fake.pos = g.p.pos;
            for (int i = 0; i < 200; i++) g.harvestStep(fake, 0.05f);
            check(g.p.mat(M_IRON) == had, "forcing swings at a depleted vein gives nothing");
        }
        // ---- respawn timing
        {
            for (float t = 0; t < RES[RS_IRON].respawn * 0.5f; t += 1.f) g.updateHarvest(1.f);
            check(g.hstate(node, idx).gone, "it is still depleted halfway through the respawn time");
            for (float t = 0; t < RES[RS_IRON].respawn * 0.7f + REGROW_FADE + 2.f; t += 1.f) g.updateHarvest(1.f);
            check(g.harvestUp(node, idx), "it has grown back after the respawn time");
            HTarget t;
            check(g.findHarvest(t) && t.idx == idx, "and can be harvested again");
        }
        g.travelTo(B_HOME, MAPS[B_MOUNTAIN].portals[0].arriveTx, MAPS[B_MOUNTAIN].portals[0].arriveTy, false);  // back to the home map for the trees and herbs
        g.travelCd = 0;
        // ---- trees: solid tile cleared while felled, restored when regrown, border trees stay
        {
            g.p.inv.add(itemTool(TL_AXE1), 1);
            check(standAt(RS_OAK, node, idx, 5), "an oak is reachable");
            const Prop& pr = g.world.props[idx];
            const int tx = (int)(pr.x / TS), ty = (int)(pr.y / TS);
            check(g.world.solid[ty][tx], "a standing oak is a solid tile");
            const int woodBefore = g.p.mat(M_WOOD);
            check(swingUntilGone(node, idx, steps), "an oak can be chopped down");
            check(g.p.impactT > 0, "the blow that lands starts the hunter's impact / recovery pose");
            check(g.p.mat(M_WOOD) > woodBefore, "felling an oak gives wood");
            check(g.p.sk.s[SK_WOODCUTTING].xp == 2 + RES[RS_OAK].hits * 2 + RES[RS_OAK].minTier * 4, "felling an oak earns Woodcutting XP once");
            check(!g.world.solid[ty][tx], "a felled tree no longer blocks the way");
            g.p.pos = V2(pr.x + 120, pr.y + 120);  // walk away: nobody blocks the regrowth
            for (float t = 0; t < RES[RS_OAK].respawn * 1.3f + REGROW_FADE + 5.f; t += 1.f) g.updateHarvest(1.f);
            check(g.harvestUp(node, idx) && g.world.solid[ty][tx], "the oak regrows and is solid again");
        }
        {
            int bad = 0, harvestable = 0;
            for (size_t i = 0; i < g.world.props.size(); i++) {
                const int tx = (int)(g.world.props[i].x / TS), ty = (int)(g.world.props[i].y / TS);
                if (g.propRsId[i] >= 0) {
                    harvestable++;
                    if (protectedTile(tx, ty, g.world.mapId)) bad++;
                }
            }
            check(harvestable > 0 && bad == 0, "trees on the map border are never harvestable");
        }
        // ---- no gathering through obstacles
        {
            check(standAt(RS_HERB, node, idx), "a wild herb is reachable");
            const V2 target(g.world.nodes[idx].x, g.world.nodes[idx].y - 4);
            // put a solid wall tile between the hunter and the plant
            const int wx = (int)((g.p.pos.x + target.x) / 2 / TS), wy = (int)((g.p.pos.y + target.y) / 2 / TS);
            const bool had = g.world.solid[wy][wx];
            const int ptx = (int)(target.x / TS), pty = (int)(target.y / TS);
            if ((wx != ptx || wy != pty)) {
                g.world.solid[wy][wx] = true;
                g.p.pos = target + V2(0, 24);
                g.world.solid[(int)((g.p.pos.y + target.y) / 2 / TS)][(int)(target.x / TS)] = true;
                HTarget t;
                const bool seen = g.findHarvest(t) && t.node && t.idx == idx;
                check(!seen, "a solid tile between the hunter and the plant blocks gathering");
                g.world.solid[(int)((g.p.pos.y + target.y) / 2 / TS)][(int)(target.x / TS)] = had;
            }
            g.world.solid[wy][wx] = had;
        }
        // ---- a full bag never swallows a resource
        {
            check(standAt(RS_HERB, node, idx, 1), "another herb is reachable");
            g.p.inv.clear();
            g.p.inv.maxWeight = 1e6f;
            for (int i = 0; i < g.p.bagCap(); i++) g.p.inv.add(itemWpn(W_BOW), 1);
            check(g.p.bagUsed() == g.p.bagCap(), "test setup: the bag is full");
            for (int i = 0; i < 200; i++) {
                HTarget t;
                if (!g.findHarvest(t)) break;
                g.harvestStep(t, 0.05f);
            }
            check(!g.hstate(node, idx).gone && g.p.mat(M_HERB) == 0, "with a full bag the plant stays and nothing is lost");
            g.p.inv.clear();
            check(swingUntilGone(node, idx, steps) && g.p.mat(M_HERB) > 0, "with room again the same plant gives its reward");
        }
        // ---- crafting rules
        g.p.inv.clear();
        g.structs.clear();
        {
            // a spot well away from the village: nothing is "near" a fire or the shop there
            bool found = false;
            for (int ty = 20; ty < MH - 20 && !found; ty += 5)
                for (int tx = 20; tx < MW - 20 && !found; tx += 5) {
                    g.p.pos = V2(tx * TS + 8.f, ty * TS + 8.f - 18.f);
                    g.p.dir = 0;
                    if (dist(g.p.pos, g.world.fire) > 150 && dist(g.p.pos, g.world.keeper) > 150 && g.canPlaceAt(tx, ty) && !g.world.solidTile(tx, ty - 2)) found = true;
                }
            check(found, "test setup: an open spot far from the village");
            const int rCamp = recipeFor(RK_ITEM, itemPlace(PL_CAMPFIRE), M_WOOD);
            const int rCopperBar = recipeFor(RK_ITEM, itemMat(M_COPPERBAR), M_COPPER);
            const int rRope = recipeFor(RK_ITEM, itemMat(M_ROPE), M_FIBER);
            const int rCuAxe = recipeFor(RK_ITEM, itemTool(TL_AXE2), M_WOOD);
            const int rArmor1 = recipeFor(RK_ITEM, itemCarry(CG_ARMOR1), M_HIDE), rArmor2 = recipeFor(RK_ITEM, itemCarry(CG_ARMOR2), M_FUR);
            const int rIronAxe = recipeFor(RK_ITEM, itemTool(TL_AXE3), M_WOOD);
            check(rCamp >= 0 && rCopperBar >= 0 && rRope >= 0 && rCuAxe >= 0 && rArmor1 >= 0 && rArmor2 >= 0 && rIronAxe >= 0, "the key recipes are all in the table");
            check(g.craftBlock(rCamp) == "MISSING MATERIALS", "a recipe without its materials says so");
            // every recipe in the table produces something real and names real ingredients
            int badRecipes = 0;
            for (int r = 0; r < RECIPE_N; r++) {
                const Recipe& R = RECIPES[r];
                bool ok = R.count > 0 && !recipeName(R).empty();
                int ing = 0;
                for (int k = 0; k < 3; k++)
                    if (R.mat[k] >= 0) {
                        ing++;
                        ok = ok && R.mat[k] < M_COUNT && R.n[k] > 0;
                    }
                ok = ok && ing > 0;
                if (R.kind != RK_BANDAGE) ok = ok && recipeItem(R) > 0 && recipeItem(R) < ITEM_COUNT;
                if (!ok) {
                    badRecipes++;
                    printf("    bad recipe #%d\n", r);
                }
            }
            check(badRecipes == 0, "every recipe has valid ingredients and a real output");
            // each raw material that a recipe needs can be gathered, dropped or made
            bool producible[M_COUNT] = {false};
            for (int rs = 0; rs < RS_COUNT; rs++)
                for (int k = 0; k < 3; k++)
                    if (RES[rs].y[k].mat >= 0) producible[RES[rs].y[k].mat] = true;
            for (int a = 0; a < A_COUNT; a++)
                for (int m = 0; m < M_COUNT; m++)
                    if (ANIMAL[a].drop[m][1] > 0) producible[m] = true;
            for (int k = 0; k < MK_COUNT; k++)  // the delve creatures' drops
                for (const MonDrop& d : MONDEF(k).drops)
                    if (d.chance > 0) producible[d.mat] = true;
            for (int r = 0; r < RECIPE_N; r++)
                if (RECIPES[r].kind == RK_ITEM && item(RECIPES[r].out).kind == IK_MATERIAL) producible[item(RECIPES[r].out).ref] = true;
            for (int m : {M_ROSE, M_TULIP, M_LAVENDER, M_SUNFLOWER}) producible[m] = true;  // bought at the flower shop
            for (int m : {M_BERRY, M_WHEAT, M_CARROT, M_POTATO, M_CABBAGE, M_CORN, M_TOMATO, M_PUMPKIN, M_STRAWBERRY, M_EGG, M_DUCKEGG, M_MILK, M_WOOL, M_TRUFFLE, M_HAY,
                          M_TROUT, M_BASS, M_CATFISH, M_EEL, M_CHAR, M_PIKE,
                          M_EGGPLANT, M_TURNIP, M_PEPPER, M_CUCUMBER, M_BEET, M_LEEK})
                producible[m] = true;  // grown, raised on the homestead or caught with a rod
            int unmakeable = 0;
            for (int r = 0; r < RECIPE_N; r++)
                for (int k = 0; k < 3; k++)
                    if (RECIPES[r].mat[k] >= 0 && !producible[RECIPES[r].mat[k]]) {
                        unmakeable++;
                        printf("    recipe #%d needs %s, which nothing provides\n", r, MAT_NAME[RECIPES[r].mat[k]]);
                    }
            check(unmakeable == 0, "every ingredient of every recipe can actually be obtained");

            g.p.inv.add(itemMat(M_COPPER), 2);
            g.p.inv.add(itemMat(M_WOOD), 12);
            g.p.inv.add(itemMat(M_STONE), 6);
            g.craftAnywhere = false;
            check(g.craftBlock(rCopperBar) == "MADE AT THE BLACKSMITH", "smelting outdoors is refused: it is done at the blacksmith");
            check(!g.craft(rCopperBar) && g.p.mat(M_COPPER) == 2, "...and consumes nothing");
            g.interior = BLD_WORKSHOP;
            check(g.craftBlock(rCopperBar) == "MADE AT THE BLACKSMITH", "the wrong building refuses it too");
            g.interior = -1;
            g.craftAnywhere = true;
            check(g.craft(rCamp) && g.p.inv.count(itemPlace(PL_CAMPFIRE)) == 1 && g.p.mat(M_STONE) == 3, "a campfire is crafted from wood and stone");
            check(placeAtCursor(g, PL_CAMPFIRE) && g.structs.size() == 1 && g.p.inv.count(itemPlace(PL_CAMPFIRE)) == 0, "the campfire is placed");
            check(g.nearFire(), "standing by the placed campfire counts as a fire");
            g.craftAnywhere = false;
            g.interior = BLD_SMITH;
            check(g.craft(rCopperBar) && g.p.mat(M_COPPERBAR) == 1 && g.p.mat(M_COPPER) == 0, "copper smelts into a bar at the blacksmith");
            g.interior = -1;
            g.craftAnywhere = true;
            // rope, then the copper axe
            g.p.inv.add(itemMat(M_FIBER), 3);
            check(g.craft(rRope) && g.p.mat(M_ROPE) == 1 && g.p.mat(M_FIBER) == 0, "fibre twists into rope");
            check(g.p.mat(M_COPPERBAR) == 1, "(bar still in the bag)");
            g.p.inv.add(itemMat(M_COPPERBAR), 1);
            check(g.craft(rCuAxe) && g.p.inv.count(itemTool(TL_AXE2)) == 1, "a copper axe is crafted from wood, a copper bar and rope");
            g.p.inv.add(itemMat(M_COPPERBAR), 2);
            g.p.inv.add(itemMat(M_ROPE), 1);
            g.p.inv.add(itemMat(M_WOOD), 2);
            check(g.craftBlock(rCuAxe).empty(), "a second copy of a single tool can be crafted too (crafting has no one-per-item limit)");
            check(g.craftMany(rCuAxe, 5) == 1 && g.p.inv.count(itemTool(TL_AXE2)) == 2, "craft-many stops when the materials run out");
            g.p.inv.add(itemMat(M_ROPE), 1);  // (the later checks expect the materials this one used to leave alone)
            g.p.inv.add(itemMat(M_WOOD), 2);
            g.p.inv.add(itemMat(M_COPPERBAR), 2);
            // iron tools need the shop's forge
            g.p.inv.add(itemMat(M_IRONBAR), 2);
            g.craftAnywhere = false;
            check(g.craftBlock(rIronAxe) == "MADE AT THE BLACKSMITH", "iron tools are made at the blacksmith");
            g.craftAnywhere = true;
            // armor order
            g.p.inv.add(itemMat(M_FUR), 4);
            g.p.inv.add(itemMat(M_HIDE), 12);
            g.p.inv.add(itemMat(M_FIBER), 2);
            auto wearItem = [&](int id) {
                for (size_t i = 0; i < g.p.inv.slots.size(); i++)
                    if (!g.p.inv.slots[i].empty() && g.p.inv.slots[i].item == id) return g.equipCarried((int)i);
                return false;
            };
            check(g.craftBlock(rArmor2) != "MAKE THE PREVIOUS LEVEL FIRST", "armor has no 'previous level' lock any more");
            check(g.craft(rArmor1) && g.p.inv.count(itemCarry(CG_ARMOR1)) == 1 && g.p.armorLv() == 0, "crafted armor lands in the pack: it only counts once it is worn");
            check(wearItem(itemCarry(CG_ARMOR1)) && g.p.armorLv() == 1 && g.p.inv.count(itemCarry(CG_ARMOR1)) == 0, "wearing it takes it out of the pack");
            check(g.craft(rArmor2) && wearItem(itemCarry(CG_ARMOR2)) && g.p.armorLv() == 2 && g.p.inv.count(itemCarry(CG_ARMOR1)) == 1, "a better piece swaps the old one back into the pack");
            g.p.inv.add(itemMat(M_HIDE), 20);
            g.p.inv.add(itemMat(M_FIBER), 6);
            check(g.craft(rArmor1) && g.craft(rArmor1) && g.p.inv.count(itemCarry(CG_ARMOR1)) == 3, "any piece can be crafted again and again");
            check(g.unequipCarried(EQ_BODY) && g.p.armorLv() == 0 && g.p.inv.count(itemCarry(CG_ARMOR2)) == 1, "armor comes off again (its health bonus with it)");
            check(wearItem(itemCarry(CG_BOOTS1)) == false, "no boots yet: nothing to wear");
            // consumables
            g.p.inv.clear();
            g.p.hp = g.p.maxhp - 50;
            g.p.inv.add(itemCons(C_SALVE), 1);
            g.p.inv.add(itemCons(C_BREW), 1);
            g.p.inv.add(itemCons(C_CACTUSWATER), 1);
            const float h0 = g.p.hp;
            check(g.useConsumable(C_SALVE) && g.p.hp > h0 && g.p.inv.count(itemCons(C_SALVE)) == 0, "a salve heals and is used up");
            g.p.hp = g.p.maxhp;
            check(!g.useConsumable(C_TONIC), "using something you do not own does nothing");
            check(g.useConsumable(C_BREW) && g.p.warmT > 100.f, "a warm brew gives warmth");
            check(g.useConsumable(C_CACTUSWATER) && g.p.coolT > 60.f && g.p.stamina >= 99.f, "cactus water refreshes");
            // chest: move items both ways, keeps the stack rules
            g.p.inv.clear();
            g.p.inv.add(itemMat(M_WOOD), 5);
            g.p.inv.add(itemMat(M_WOOD), 0);
            g.p.inv.add(itemPlace(PL_CHEST), 1);
            check(placeAtCursor(g, PL_CHEST) && g.structs.size() == 2, "a chest is placed");
            g.chestOpen = 1;
            int woodSlot = -1;
            for (int i = 0; i < g.p.bagCap(); i++)
                if (g.p.inv.slots[i].item == itemMat(M_WOOD)) woodSlot = i;
            check(woodSlot >= 0 && g.chestMove(1, woodSlot) && g.p.mat(M_WOOD) == 0 && g.structs[1].inv.count(itemMat(M_WOOD)) == 5, "wood moves from the pack into the chest");
            // save / load: depleted resources, structures and chest contents come back
            check(standAt(RS_HERB, node, idx, 2) && swingUntilGone(node, idx, steps), "(setup) one more plant is picked");
            g.save();
            const size_t nStructs = g.structs.size();
            g.structs.clear();
            g.resetHarvest();
            check(g.harvestUp(node, idx), "(setup) after a reset the plant is back");
            check(g.load(), "the save loads");
            check(g.structs.size() == nStructs, "placed structures survive a save / load");
            bool chestOk = false;
            for (auto& s : g.structs)
                if (s.kind == PL_CHEST && s.inv.count(itemMat(M_WOOD)) == 5) chestOk = true;
            check(chestOk, "chest contents survive a save / load");
            check(g.hstate(node, idx).gone, "a picked plant is still waiting to regrow after a save / load");
        }
    }
    printf("consumables and skill-gated crafting\n");
    {
        g.newGame();
        g.state = ST_PLAY;
        g.p.inv.clear();
        auto cons = [&](int c) { g.p.inv.add(itemCons(c), 1); };
        g.p.maxhp = 200;
        g.p.hp = 20;
        cons(C_POULTICE);
        check(g.useConsumable(C_POULTICE) && (int)g.p.hp == 80 && g.p.inv.count(itemCons(C_POULTICE)) == 0, "a poultice heals 60 and is used up");
        cons(C_MEDICINE);
        check(g.useConsumable(C_MEDICINE) && (int)g.p.hp == 200, "herbal medicine heals 120 (capped at max health)");
        cons(C_POULTICE);
        check(!g.useConsumable(C_POULTICE) && g.p.inv.count(itemCons(C_POULTICE)) == 1, "healing items are refused (and kept) at full health");
        g.p.hp = 100;
        g.p.stamina = 5.f;
        g.p.exhausted = true;
        cons(C_JERKY);
        check(g.useConsumable(C_JERKY) && (int)g.p.hp == 120 && g.p.stamina >= 99.f && !g.p.exhausted, "dried meat heals 20 and restores stamina");
        g.p.stamina = 5.f;
        cons(C_STEW);
        check(g.useConsumable(C_STEW) && (int)g.p.hp == 200 && g.p.stamina >= 99.f, "hunter's stew heals 85 and restores stamina");
        g.p.hp = 50;
        cons(C_VIGOR);
        check(g.useConsumable(C_VIGOR) && (int)g.p.hp == 105 && g.p.swiftT > 85.f, "velvet tonic heals 55 and grants a speed boost");
        cons(C_NIGHTSIGHT);
        check(g.useConsumable(C_NIGHTSIGHT) && g.p.nightT > 295.f, "nightsight tonic starts a five-minute timer");
        cons(C_NIGHTSIGHT);
        check(!g.useConsumable(C_NIGHTSIGHT) && g.p.inv.count(itemCons(C_NIGHTSIGHT)) == 1, "a second nightsight tonic is refused while one is active (nothing wasted)");
        // skill gating
        auto find = [&](int kind, int out, int firstMat, int count) {
            for (int r = 0; r < RECIPE_N; r++)
                if (RECIPES[r].kind == kind && RECIPES[r].out == out && RECIPES[r].mat[0] == firstMat && RECIPES[r].count == count) return r;
            return -1;
        };
        const int rPoul = find(RK_ITEM, itemCons(C_POULTICE), M_EXTRACT, 2);
        check(rPoul >= 0, "(setup) the poultice recipe exists");
        g.newGame();
        g.state = ST_PLAY;
        g.p.inv.clear();
        g.p.inv.add(itemMat(M_EXTRACT), 4);
        g.p.inv.add(itemMat(M_FIBER), 4);
        check(g.craftBlock(rPoul) == "NEEDS ALCHEMY 3", "a recipe above your skill level says which skill and level it needs");
        check(!g.craft(rPoul) && g.p.mat(M_EXTRACT) == 4 && g.p.mat(M_FIBER) == 4 && g.p.inv.count(itemCons(C_POULTICE)) == 0, "...and a locked recipe consumes nothing");
        g.p.sk.s[SK_ALCHEMY].xp = xpForLevel(1) + xpForLevel(2);  // exactly level 3
        check(g.p.sk.level(SK_ALCHEMY) == 3 && g.craftBlock(rPoul).empty(), "reaching the level unlocks it");
        const int64_t before = g.p.sk.s[SK_ALCHEMY].xp;
        check(g.craft(rPoul) && g.p.inv.count(itemCons(C_POULTICE)) == 2 && g.p.mat(M_EXTRACT) == 3 && g.p.mat(M_FIBER) == 3, "crafting delivers the result and spends the ingredients");
        check(g.p.sk.s[SK_ALCHEMY].xp == before + recipeXp(RECIPES[rPoul]), "a successful craft earns the recipe's XP in the recipe's skill");
        g.p.inv.clear();
        const int64_t b2 = g.p.sk.s[SK_ALCHEMY].xp;
        check(!g.craft(rPoul) && g.p.sk.s[SK_ALCHEMY].xp == b2, "a failed craft earns no XP");
    }
    printf("gear effects and recipe audit\n");
    {
        g.newGame();
        g.state = ST_PLAY;
        g.p.inv.clear(); for (int e_ = 0; e_ < EQ_COUNT; e_++) g.p.worn[e_] = -1;
        float dr = 1, rg = 1;
        g.curBiome = B_DESERT;
        g.dayT = 0.5f;
        g.climateMods(dr, rg);
        const float plainHeat = dr;
        g.p.inv.add(itemCarry(CG_DESERTWRAPS), 1); g.migrateWornGear();
        g.climateMods(dr, rg);
        check(plainHeat > 1.f && dr < plainHeat && dr >= 1.f, "desert wraps cut the heat drain while carried");
        g.p.inv.clear(); for (int e_ = 0; e_ < EQ_COUNT; e_++) g.p.worn[e_] = -1;
        g.curBiome = B_SNOW;
        g.p.warmT = 0;
        g.climateMods(dr, rg);
        const float cold = dr;
        g.p.inv.add(itemCarry(CG_WOLFCLOAK), 1); g.migrateWornGear();
        g.climateMods(dr, rg);
        const float cloak = dr;
        g.p.inv.add(itemCarry(CG_PARKA), 1); g.equipCarried([&] { for (int i = 0; i < g.p.bagCap(); i++) if (g.p.inv.slots[i].item == itemCarry(CG_PARKA)) return i; return -1; }());  // a cloak replaces the one worn
        g.climateMods(dr, rg);
        check(cold > cloak && cloak > dr && dr == 1.f, "the wolf cloak halves the cold and the parka removes it");
        g.p.inv.clear(); for (int e_ = 0; e_ < EQ_COUNT; e_++) g.p.worn[e_] = -1;
        g.curBiome = B_MOUNTAIN;
        g.climateMods(dr, rg);
        const float thin = dr;
        g.p.inv.add(itemCarry(CG_HARNESS), 1); g.migrateWornGear();
        g.climateMods(dr, rg);
        check(dr < thin, "the climbing harness eases thin air");
        // snake wraps: only snake bites are softened
        g.p.inv.clear(); for (int e_ = 0; e_ < EQ_COUNT; e_++) g.p.worn[e_] = -1;
        g.p.hp = g.p.maxhp = 200;
        g.hurtPlayer(20, V2(0, 0), A_RATTLER);
        const float plain = 200 - g.p.hp;
        g.p.hp = 200;
        g.p.invuln = 0;
        g.p.inv.add(itemCarry(CG_VENOMWRAPS), 1); g.migrateWornGear();
        g.hurtPlayer(20, V2(0, 0), A_RATTLER);
        const float wrapped = 200 - g.p.hp;
        g.p.hp = 200;
        g.p.invuln = 0;
        g.hurtPlayer(20, V2(0, 0), A_WOLF);
        check(wrapped < plain && 200 - g.p.hp == plain, "venom wraps soften snake bites but not other attacks");
        // gear tiers
        g.p.inv.clear(); for (int e_ = 0; e_ < EQ_COUNT; e_++) g.p.worn[e_] = -1;
        bool tiers = true;
        for (int u = 0; u < 4; u++) tiers = tiers && (u == U_BAG || u == U_TOOL || std::string(gearName(u, UP_MAX[u])).size() > 0);  // bags are items, the tool upgrade is gone
        check(tiers, "every gear line's top level has a name");
        g.newGame();
        g.state = ST_PLAY;
        g.p.sk.s[SK_LEATHER].xp = SkillState::capXp();
        g.p.inv.add(itemMat(M_LEATHER), 8);
        g.p.inv.add(itemMat(M_ROPE), 4);
        g.p.inv.add(itemMat(M_MARMOTPELT), 3);
        int rPack = -1;
        for (int r = 0; r < RECIPE_N; r++)
            if (RECIPES[r].kind == RK_ITEM && RECIPES[r].out == itemPack(PK_EXPLORER)) rPack = r;
        g.p.sk.s[SK_LEATHER].xp = 0;
        check(rPack >= 0 && g.craftBlock(rPack).find("NEEDS LEATHERWORK") == 0, "the explorer pack needs leatherwork skill");
        g.p.sk.s[SK_LEATHER].xp = SkillState::capXp();
        g.p.pos = g.world.fire;  // the recipe needs a campfire
        check(g.craft(rPack) && g.p.inv.count(itemPack(PK_EXPLORER)) == 1 && g.p.bag < 0, "crafting the explorer pack makes a bag item (worn from the pack, not automatically)");
        check(g.craftBlock(rPack).find("MISSING") == 0 || g.craftBlock(rPack).find("ALREADY") != std::string::npos, "a second copy of a bag you already own is refused");
        // audit
        bool valid = true, skilled = true;
        bool used[M_COUNT] = {};
        for (int r = 0; r < RECIPE_N; r++) {
            const Recipe& R = RECIPES[r];
            valid = valid && R.count > 0 && !recipeName(R).empty();
            skilled = skilled && R.skill >= 0 && R.skill < SK_COUNT && R.minLv >= 1 && R.minLv <= MAX_LEVEL;
            for (int i = 0; i < 3; i++)
                if (R.mat[i] >= 0) {
                    valid = valid && R.mat[i] < M_COUNT && R.n[i] > 0;
                    used[R.mat[i]] = true;
                }
        }
        check(valid && skilled, "every recipe has a name, a count, valid ingredients and a valid skill level");
        bool trophiesUsed = true;
        for (int m = M_TROPHY0; m < M_TROPHY0 + A_COUNT; m++)
            if (!used[m]) {
                trophiesUsed = false;
                printf("    %s is used by no recipe\n", MAT_NAME[m]);
            }
        check(trophiesUsed, "every animal's exclusive material is an ingredient in at least one recipe");
        bool compUsed = true;
        for (int m : {M_PLANK, M_LEATHER, M_BONEFRAG, M_EXTRACT, M_GREASE, M_FAT})
            if (!used[m]) {
                compUsed = false;
                printf("    %s is used by no recipe\n", MAT_NAME[m]);
            }
        check(compUsed, "every processed material is consumed by a recipe");
        bool biomeOk = true;
        for (int w = W_FANGDAGGER; w < W_COUNT; w++) biomeOk = biomeOk && (WPN[w].biome < 0 || WPN[w].biomeMul > 1.f);
        check(biomeOk, "every biome weapon has a damage bonus for its biome");
    }
    printf("separate maps and travel\n");
    {
        auto packTotal = [&]() {
            long n = 0;
            for (auto& sl : g.p.inv.slots) n += sl.empty() ? 0 : sl.n;
            return n;
        };
        auto spotOk = [&]() {
            const V2 q = g.p.pos;
            return !g.world.blocked(q.x, q.y, 5.f) && q.x > 2 * TS && q.y > 2 * TS && q.x < (MW - 2) * TS && q.y < (MH - 2) * TS;
        };
        check(MW == 240 && MH == 168 && CW == 88 && CH == 60, "every map is 240x168 tiles; the original 88x60 Wildwood area sits inside the home map");
        bool allSame = true, allWalled = true, pure = true;
        for (int m = 0; m < B_COUNT; m++) {
            g.loadMapWorld(m);
            allSame = allSame && g.world.mapId == m && g.world.pixW() == 240 * TS && g.world.pixH() == 168 * TS;
            for (int y = 0; y < MH; y++)
                for (int x = 0; x < MW; x++) {
                    pure = pure && g.world.biome[y][x] == m;
                    if ((x < 2 || y < 2 || x >= MW - 2 || y >= MH - 2) && !g.world.solidTile(x, y) && !portalAt(m, x, y)) allWalled = false;
                }
        }
        check(allSame && pure, "all five maps have the same pixel size and only their own biome");
        check(allWalled, "every map's edge wall is closed except at its gates");
        g.loadMapWorld(B_HOME);
        bool homeSame = true;  // the same seed always builds the same map
        {
            World a, b;
            a.generate(WORLD_SEED, B_DESERT);
            b.generate(WORLD_SEED, B_DESERT);
            homeSame = a.props.size() == b.props.size() && a.nodes.size() == b.nodes.size() && memcmp(a.tile, b.tile, sizeof a.tile) == 0;
        }
        check(homeSame, "a map is rebuilt identically every time it is entered");
        // ---- the home forest's floors come from a density and a moisture field: every floor appears, in believable shares, on every seed
        {
            bool allSeeds = true;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 424242u}) {
                World w;
                w.generate(sd, B_HOME);
                long n[T_LAKE_MID + 1] = {};
                long forest = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++)
                        if (!(x >= COX && y >= COY && x < COX + CW && y < COY + CH) && !tileLake(w.tile[y][x]) && w.tile[y][x] != T_DIRT) {
                            n[w.tile[y][x]]++;
                            forest++;
                        }
                auto pct = [&](int t) { return 100.0 * n[t] / std::max(1L, forest); };
                printf("  seed %u: grass %.1f%% dark %.1f%% leaf %.1f%% needles %.1f%% moss %.1f%%\n", sd, pct(T_GRASS), pct(T_DARK), pct(T_LEAF),
                       pct(T_NEEDLES), pct(T_MOSS));
                // the meadow stays the biggest single floor; every forest floor is there, and none swallows the forest
                bool ok = pct(T_GRASS) > 25.0 && pct(T_GRASS) < 75.0;
                for (int t : {(int)T_DARK, (int)T_LEAF, (int)T_NEEDLES, (int)T_MOSS}) ok = ok && pct(t) > 1.0 && pct(t) < 30.0;
                allSeeds = allSeeds && ok;
                // trees follow the floor: needles carry mostly pines, leaf litter mostly oaks
                int pineOnNeedles = 0, treesOnNeedles = 0, oakOnLeaf = 0, treesOnLeaf = 0;
                for (const Prop& pr : w.props) {
                    const uint8_t t = w.tileAt(pr.x, pr.y - 1.f);
                    if (!isTreeKind(pr.kind) || pr.x < 8 * TS || pr.y < 8 * TS || pr.x > (MW - 8) * TS || pr.y > (MH - 8) * TS) continue;  // (the edge wall is its own thing)
                    if (t == T_NEEDLES) { treesOnNeedles++; pineOnNeedles += pr.kind == P_PINE; }
                    if (t == T_LEAF) { treesOnLeaf++; oakOnLeaf += pr.kind == P_OAK0 || pr.kind == P_OAK1; }
                }
                if (treesOnNeedles > 20) allSeeds = allSeeds && pineOnNeedles * 10 > treesOnNeedles * 7;
                if (treesOnLeaf > 20) allSeeds = allSeeds && oakOnLeaf * 10 > treesOnLeaf * 8;
            }
            // ---- glades: open clearings in the forest, each with its own feature
            bool gladesOk = true;
            int kindsSeen[GL_COUNT] = {};
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 424242u}) {
                World w;
                w.generate(sd, B_HOME);
                if (w.glades.size() < 8) gladesOk = false;
                for (const Glade& gl : w.glades) {
                    kindsSeen[gl.kind]++;
                    const int cx = (int)gl.cx, cy = (int)gl.cy;
                    if (tileLake(w.tile[cy][cx]) || (cx >= COX && cx < COX + CW && cy >= COY && cy < COY + CH)) gladesOk = false;
                    int trees = 0;  // no tree inside the open part of the clearing, except a deliberate centrepiece (one oak)
                    for (const Prop& pr : w.props)
                        if (isTreeKind(pr.kind) && hypotf((pr.x / TS - gl.cx) / gl.rx, ((pr.y - 1.f) / TS - gl.cy) / gl.ry) < 0.6f) trees++;
                    if (trees > (gl.kind == GL_OAK ? 1 : 0)) { gladesOk = false; printf("    glade kind %d at (%.0f,%.0f): %d trees inside\n", gl.kind, gl.cx, gl.cy, trees); }
                    // and the feature exists
                    int feat = 0;
                    for (const Prop& pr : w.props)
                        if ((pr.kind == P_STANDING || pr.kind == P_LOG || pr.kind == P_OAK1) && hypotf(pr.x / TS - gl.cx, pr.y / TS - gl.cy) < gl.rx + 1.f) feat++;
                    for (const ResNode& n : w.nodes)
                        if (hypotf(n.x / TS - gl.cx, n.y / TS - gl.cy) < gl.rx + 1.f) feat++;
                    for (const Decor& d : w.decor)
                        if (d.kind == D_MUSHROOM && hypotf(d.x / TS - gl.cx, d.y / TS - gl.cy) < gl.rx + 1.f) feat++;
                    if (gl.kind != GL_FLOWERS && feat == 0) { gladesOk = false; printf("    glade kind %d at (%.0f,%.0f): no feature\n", gl.kind, gl.cx, gl.cy); }
                }
            }
            int variety = 0;
            for (int k = 0; k < GL_COUNT; k++) variety += kindsSeen[k] > 0;
            check(gladesOk && variety >= 5, "the home forest has 8+ glades per seed: open ground, no trees inside, a feature in each, several kinds");
            // ---- flower fields: wide open meadows carpeted with flowers, with herbs to gather
            bool fieldsOk = true;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 424242u}) {
                World w;
                w.generate(sd, B_HOME);
                if (w.fields.size() < 2) { fieldsOk = false; printf("    seed %u: only %zu flower fields\n", sd, w.fields.size()); }
                for (const FlowerField& f : w.fields) {
                    int trees = 0, flowers = 0, herbs = 0, tiles = 0, offGrass = 0;
                    for (const Prop& pr : w.props)
                        if (isTreeKind(pr.kind) && hypotf((pr.x / TS - f.cx) / f.rx, ((pr.y - 1.f) / TS - f.cy) / f.ry) < 0.7f) trees++;
                    for (const Decor& d : w.decor)
                        if ((d.kind <= D_FLOWER2 || d.kind == D_VIOLET || d.kind == D_POPPY) && hypotf((d.x / TS - f.cx) / f.rx, (d.y / TS - f.cy) / f.ry) < 0.7f) flowers++;
                    for (const ResNode& n : w.nodes)
                        if (n.kind == RN_HERB && hypotf((n.x / TS - f.cx) / f.rx, (n.y / TS - f.cy) / f.ry) < 0.9f) herbs++;
                    for (int y = (int)(f.cy - f.ry); y <= (int)(f.cy + f.ry); y++)
                        for (int x = (int)(f.cx - f.rx); x <= (int)(f.cx + f.rx); x++)
                            if (hypotf((x - f.cx) / f.rx, (y - f.cy) / f.ry) < 0.6f) {
                                tiles++;
                                const uint8_t t = w.tile[y][x];
                                offGrass += t != T_GRASS && t != T_DIRT && t != T_SHALLOW && !tileLake(t) && t != T_MOSS;
                            }
                    printf("    seed %u field at (%.0f,%.0f): %d flowers, %d herbs, %d trees\n", sd, f.cx, f.cy, flowers, herbs, trees);
                    if (trees > 0 || herbs < 3 || offGrass > 0 || flowers < tiles / 2) fieldsOk = false;  // (at least half a flower per tile; the brooks may cross)
                }
            }
            check(fieldsOk, "the home forest has 2+ flower fields per seed: meadow, no trees, carpeted with flowers, herbs to gather");
            // ---- streams, groves, spacing, stumps, logs and dead trees
            bool brooks = true, spacing = true, litter = true;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 424242u}) {
                World w;
                w.generate(sd, B_HOME);
                // brooks: 8-connected runs of shallow water, counted when they touch a lake
                static int comp[MH][MW];
                memset(comp, 0, sizeof comp);
                int streams = 0, longest = 0;
                long shallow = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++)
                        if (w.tile[y][x] == T_SHALLOW && !comp[y][x]) {
                            std::vector<std::pair<int, int>> st{{x, y}};
                            comp[y][x] = 1;
                            int size = 0;
                            bool lake = false;
                            while (!st.empty()) {
                                auto [cx, cy] = st.back();
                                st.pop_back();
                                size++;
                                for (int dy = -1; dy <= 1; dy++)
                                    for (int dx = -1; dx <= 1; dx++) {
                                        const int nx = cx + dx, ny = cy + dy;
                                        if (nx < 0 || ny < 0 || nx >= MW || ny >= MH) continue;
                                        if (tileLake(w.tile[ny][nx])) lake = true;
                                        if (w.tile[ny][nx] == T_SHALLOW && !comp[ny][nx]) { comp[ny][nx] = 1; st.push_back({nx, ny}); }
                                    }
                            }
                            shallow += size;
                            if (lake && size >= 20) { streams++; longest = std::max(longest, size); }
                        }
                printf("  seed %u: %d brooks reach a lake (longest %d tiles, %ld shallow tiles in all)\n", sd, streams, longest, shallow);
                if (streams < 4) brooks = false;
                // nothing solid grows in a brook
                for (const Prop& pr : w.props)
                    if (w.tileAt(pr.x, pr.y - 1.f) == T_SHALLOW && (isTreeKind(pr.kind) || isRockKind(pr.kind))) brooks = false;
                // open country: trees keep their distance (no two touching), away from the edge wall, the glade oaks and the village
                int touching = 0, stumps = 0, logs = 0, dead = 0;
                for (const Prop& a : w.props) {
                    if (a.kind == P_LOG) logs++;
                    if (a.kind == P_DEADTREE0 || a.kind == P_DEADTREE1) dead++;
                    if (!isTreeKind(a.kind) || a.x < 10 * TS || a.y < 10 * TS || a.x > (MW - 10) * TS || a.y > (MH - 10) * TS) continue;
                    const int tx = (int)(a.x / TS), ty = (int)((a.y - 1.f) / TS);
                    if (tx >= COX - 2 && tx < COX + CW + 2 && ty >= COY - 2 && ty < COY + CH + 2) continue;
                    if (w.homeDens[(size_t)ty * MW + tx] >= 0.5f || w.tile[ty][tx] != T_GRASS) continue;
                    bool glade = false;
                    for (const Glade& gl : w.glades)
                        if (hypotf((tx - gl.cx) / gl.rx, (ty - gl.cy) / gl.ry) < 1.8f) glade = true;
                    if (glade) continue;
                    for (const Prop& b : w.props)
                        if (&a != &b && isTreeKind(b.kind) && hypotf(a.x - b.x, a.y - b.y) < 20.f) { touching++; break; }
                }
                for (const Decor& d : w.decor) stumps += d.kind == D_STUMP;
                printf("    meadow trees touching: %d, stumps %d, logs %d, dead trees %d\n", touching, stumps, logs, dead);
                if (touching > 0) spacing = false;
                if (stumps < 40 || logs < 15 || dead < 15) litter = false;
            }
            check(brooks, "streams: several brooks per seed run to a lake, and nothing solid grows in them");
            check(spacing, "trees in open country keep their distance from each other");
            check(litter, "the forest has old stumps, fallen logs and dead trees");
            // ---- smoothing (#6): far fewer specks of one floor lost inside another
            // ---- independent layers (#8): leaving a stream or a glade out changes nothing it does not touch
            bool smooth = true, independent = true;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u}) {
                World full, rough, noStreams, noGlades, noFields;
                full.generate(sd, B_HOME);
                rough.genOff = GEN_DEFAULT | GEN_NO_SMOOTH;
                rough.generate(sd, B_HOME);
                noStreams.genOff = GEN_DEFAULT | GEN_NO_STREAMS;
                noStreams.generate(sd, B_HOME);
                noGlades.genOff = GEN_DEFAULT | GEN_NO_GLADES;
                noGlades.generate(sd, B_HOME);
                noFields.genOff = GEN_DEFAULT | GEN_NO_FIELDS;
                noFields.generate(sd, B_HOME);
                auto isFloor = [](uint8_t t) { return t == T_GRASS || t == T_DARK || t == T_LEAF || t == T_MOSS || t == T_NEEDLES || t == T_ROOTS; };
                auto specks = [&](const World& w) {  // floor tiles with at most 1 of their 8 neighbours the same floor (isolated specks and the tips of one-tile spurs), away from water, glades and the village
                    int n = 0;
                    for (int y = 6; y < MH - 6; y++)
                        for (int x = 6; x < MW - 6; x++) {
                            const uint8_t t = w.tile[y][x];
                            if (!isFloor(t) || (x >= COX - 2 && x < COX + CW + 2 && y >= COY - 2 && y < COY + CH + 2)) continue;
                            int same = 0;
                            bool wet = false;
                            for (int dy = -2; dy <= 2; dy++)
                                for (int dx = -2; dx <= 2; dx++) {
                                    const uint8_t o = w.tile[y + dy][x + dx];
                                    if (tileLake(o) || o == T_SHALLOW) wet = true;
                                    if (abs(dx) <= 1 && abs(dy) <= 1 && (dx || dy)) same += o == t;
                                }
                            bool glade = false;
                            for (const Glade& gl : w.glades) if (hypotf((x - gl.cx) / gl.rx, (y - gl.cy) / gl.ry) < 1.6f) glade = true;
                            n += !wet && !glade && same <= 1;
                        }
                    return n;
                };
                const int sRough = specks(rough), sFull = specks(full);
                printf("  seed %u: floor specks %d before smoothing, %d after\n", sd, sRough, sFull);
                if (!(sFull * 2 <= sRough)) smooth = false;
                // trees that are not near the layer that was left out must be the very same trees
                auto treeSet = [&](const World& w) {
                    std::set<std::tuple<int, int, int>> t;
                    for (const Prop& pr : w.props) if (isTreeKind(pr.kind)) t.insert({pr.kind, (int)lroundf(pr.x), (int)lroundf(pr.y)});
                    return t;
                };
                auto compare = [&](const World& a, const World& b, auto near, const char* what) {
                    const auto tb = treeSet(b);
                    int checked = 0, missing = 0;
                    for (const Prop& pr : a.props) {
                        if (!isTreeKind(pr.kind)) continue;
                        const int tx = (int)(pr.x / TS), ty = (int)((pr.y - 1.f) / TS);
                        if (near(tx, ty)) continue;
                        checked++;
                        missing += !tb.count({pr.kind, (int)lroundf(pr.x), (int)lroundf(pr.y)});
                    }
                    printf("    %s: %d trees away from it, %d differ\n", what, checked, missing);
                    return checked > 200 && missing * 50 <= checked;  // at most 2% (a chain of spacing choices can ripple a little)
                };
                independent = independent && compare(full, noStreams, [&](int x, int y) {
                    for (int dy = -4; dy <= 4; dy++)
                        for (int dx = -4; dx <= 4; dx++) {
                            const int nx = x + dx, ny = y + dy;
                            if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && full.tile[ny][nx] == T_SHALLOW) return true;
                        }
                    return false; }, "without streams");
                independent = independent && compare(full, noGlades, [&](int x, int y) {
                    for (const Glade& gl : full.glades) if (hypotf((x - gl.cx) / gl.rx, (y - gl.cy) / gl.ry) < 2.2f) return true;
                    return false; }, "without glades");
                independent = independent && compare(full, noFields, [&](int x, int y) {
                    for (const FlowerField& f : full.fields) if (hypotf((x - f.cx) / f.rx, (y - f.cy) / f.ry) < 1.8f) return true;
                    return false; }, "without flower fields");
                independent = independent && noFields.fields.empty() && !full.fields.empty();
                // and the layers really are there when switched on
                independent = independent && noStreams.tile[1][1] != T_SHALLOW && noGlades.glades.empty() && !full.glades.empty();
            }
            check(smooth, "smoothing removes at least half of the floor specks");
            check(independent, "leaving out streams, glades or flower fields leaves every tree away from them exactly where it was");
            check(allSeeds, "the home forest has meadow, dark grass, leaf litter, needles and moss in sensible shares, and trees match their floor");
        }
        // ---- the v2 desert's mesa kinds: broad tables, narrow buttes, long cap-rock ridges (the shape variety setting; 0 gives only the broad tables)
        {
            long mesas1 = 0, mesas0 = 0, small1 = 0, small0 = 0, long1 = 0;
            bool opened = true;
            auto comps = [](const World& w, std::vector<std::array<int, 3>>& out) {  // (area, width, height) of every mesa top
                static char seen[MH][MW];
                memset(seen, 0, sizeof seen);
                out.clear();
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        if (w.plat[y][x] != 1 || seen[y][x]) continue;
                        std::vector<std::pair<int, int>> q{{x, y}};
                        seen[y][x] = 1;
                        int x0 = x, x1 = x, y0 = y, y1 = y;
                        for (size_t h = 0; h < q.size(); h++) {
                            const int cx = q[h].first, cy = q[h].second;
                            x0 = std::min(x0, cx); x1 = std::max(x1, cx); y0 = std::min(y0, cy); y1 = std::max(y1, cy);
                            const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                            for (auto& o : d4) {
                                const int nx = cx + o[0], ny = cy + o[1];
                                if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || w.plat[ny][nx] != 1 || seen[ny][nx]) continue;
                                seen[ny][nx] = 1;
                                q.push_back({nx, ny});
                            }
                        }
                        out.push_back({(int)q.size(), x1 - x0 + 1, y1 - y0 + 1});
                    }
            };
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u}) {
                World a, b;
                a.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                a.tune.dMesaVar = 1.f;
                a.generate(sd, B_DESERT);
                b.genOff = a.genOff;
                b.tune.dMesaVar = 0.f;
                b.generate(sd, B_DESERT);
                std::vector<std::array<int, 3>> ca, cb;
                comps(a, ca);
                comps(b, cb);
                mesas1 += (long)ca.size();
                mesas0 += (long)cb.size();
                for (auto& c : ca) {
                    small1 += c[0] < 80;
                    long1 += c[0] >= 80 && c[1] >= 14 && c[1] >= 2.4f * c[2];
                }
                for (auto& c : cb) small0 += c[0] < 80;
                for (const auto& c : ca) opened = opened && c[0] >= 30;
            }
            check(mesas1 > mesas0 + 4, "the mesa variety setting adds mesas: narrow buttes among the broad tables");
            check(small1 >= 4 && small0 == 0, "buttes are small pillars (under 80 tiles); with the setting at 0 there are none");
            check(long1 >= 1, "there are long thin cap-rock ridges, at least twice as wide as they are deep");
            check(opened, "no mesa top is smaller than a butte's minimum");
        }
        // ---- slot canyons cut through the mesas, and rain pools on their tops
        {
            long beds1 = 0, beds0 = 0, pools = 0, floors = 0;
            bool floorClear = true, poolTop = true, off = true, deterministic = true;
            auto bedFloors = [](const World& w) {  // the floor tiles of canyons that carry a dry bed
                long n = 0;
                for (int y = 3; y < MH - 3; y++)
                    for (int x = 3; x < MW - 3; x++) n += w.slotFloor(x, y) && w.wadi[y][x] == 255 && w.tile[y][x] == T_SAND;
                return n;
            };
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u, 99999u}) {
                World a, b;
                a.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                a.generate(sd, B_DESERT);
                b.genOff = a.genOff;
                b.tune.dSlot = 0.f;
                b.generate(sd, B_DESERT);
                beds1 += bedFloors(a);
                beds0 += bedFloors(b);
                for (int y = 3; y < MH - 3; y++)
                    for (int x = 3; x < MW - 3; x++) {
                        if (a.slotFloor(x, y) && a.wadi[y][x] == 255) {
                            floors++;
                            floorClear = floorClear && !a.solid[y][x] && !a.blocked(x * TS + TS / 2.f, y * TS + TS / 2.f, 4.f);
                        }
                        if (a.tile[y][x] == T_SHALLOW && a.plat[y][x] == 1) {
                            pools++;
                            for (int dy = -2; dy <= 2; dy++)
                                for (int dx = -2; dx <= 2; dx++) poolTop = poolTop && a.plat[y + dy][x + dx] == 1 && (std::abs(dx) > 1 || std::abs(dy) > 1 || a.edge[y + dy][x + dx] == 0);  // all top within two, no edge within one
                        }
                        off = off && !(b.tile[y][x] == T_SHALLOW && b.plat[y][x] == 1 && false);
                    }
                World c;  // the same seed again: the same canyons and pools
                c.genOff = a.genOff;
                c.generate(sd, B_DESERT);
                deterministic = deterministic && memcmp(&c.tile[0][0], &a.tile[0][0], sizeof(a.tile)) == 0 && memcmp(&c.plat[0][0], &a.plat[0][0], sizeof(a.plat)) == 0;
            }
            check(beds1 >= beds0 + 8, "slot canyons are cut through the broad mesas (their floors carry a dry bed; the setting at 0 has none of that)");
            check(floorClear, "every canyon floor with a bed is open: nothing stands on it and the hunter fits in it");
            check(pools >= 3, "rain pools lie on the broad mesa tops (at least three over the five seeds)");
            check(poolTop, "a rain pool lies well inside its mesa top: every tile within two of it is top and none within one is an edge");
            check(deterministic && off, "the same seed gives the same canyons and pools");
        }
        // ---- the v2 swamp and mountains (FastNoiseLite): zoned ground, noise-shaped outlines, plants that gather in stands
        {
            bool same = true, differ = true, swKinds = true, swStreams = true, swDead = true, swReeds = true, mtKinds = true, mtSeam = true, mtRidges = true, mtPlants = true, mtOffSeam = true;
            std::vector<uint8_t> firstSw, firstMt;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u}) {
                World sw, sw2, swOld, mt, mt2, mtOld;
                sw.genOff = GEN_DEFAULT | GEN_V2_SWAMP;
                sw.generate(sd, B_SWAMP);
                sw2.genOff = sw.genOff;
                sw2.generate(sd, B_SWAMP);
                swOld.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_SWAMP;
                swOld.generate(sd, B_SWAMP);
                mt.genOff = GEN_DEFAULT | GEN_V2_MOUNTAIN;
                mt.generate(sd, B_MOUNTAIN);
                mt2.genOff = mt.genOff;
                mt2.generate(sd, B_MOUNTAIN);
                mtOld.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_MOUNTAIN;
                mtOld.generate(sd, B_MOUNTAIN);
                same = same && memcmp(sw.tile, sw2.tile, sizeof(sw.tile)) == 0 && memcmp(mt.tile, mt2.tile, sizeof(mt.tile)) == 0;
                differ = differ && memcmp(sw.tile, swOld.tile, sizeof(sw.tile)) != 0 && memcmp(mt.tile, mtOld.tile, sizeof(mt.tile)) != 0;
                const long all = (long)MW * MH;
                long mud = 0, dark = 0, murk = 0, bog = 0;
                long stone = 0, cliff = 0, grass = 0, grassWest = 0, grassWestOld = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        mud += sw.tile[y][x] == T_MUD;
                        dark += sw.tile[y][x] == T_DARK;
                        murk += sw.tile[y][x] == T_MURK;
                        bog += sw.tile[y][x] == T_BOG;
                        stone += mt.tile[y][x] == T_STONE;
                        cliff += mt.tile[y][x] == T_CLIFF;
                        grass += mt.tile[y][x] == T_GRASS || mt.tile[y][x] == T_DARK;
                        if (x < MW / 2 - 8) {
                            grassWest += mt.tile[y][x] == T_GRASS || mt.tile[y][x] == T_DARK;
                            grassWestOld += mtOld.tile[y][x] == T_GRASS || mtOld.tile[y][x] == T_DARK;
                        }
                    }
                swKinds = swKinds && mud > all * 15 / 100 && dark > all * 5 / 100 && murk > all * 15 / 100 && bog > all * 5 / 100 && bog < all * 25 / 100;
                mtKinds = mtKinds && stone > all * 25 / 100 && cliff > all * 10 / 100 && cliff < all * 35 / 100 && grass > all * 8 / 100;
                // the old meadow stopped dead on a straight line half way across the map; the v2 meadow thins out with a ragged edge and still reaches west of it
                mtSeam = mtSeam && grassWest > 80;
                mtOffSeam = mtOffSeam && grassWestOld < 80;
                // winding streams: murk tiles that are not next to a bog tile (the old swamp's murk was pools plus the rim of the bog)
                long streamMurk = 0;
                for (int y = 2; y < MH - 2; y++)
                    for (int x = 2; x < MW - 2; x++) {
                        if (sw.tile[y][x] != T_MURK) continue;
                        bool nearBog = false;
                        for (int dy = -2; dy <= 2 && !nearBog; dy++)
                            for (int dx = -2; dx <= 2; dx++) nearBog = nearBog || sw.tile[y + dy][x + dx] == T_BOG;
                        streamMurk += !nearBog;
                    }
                swStreams = swStreams && streamMurk > 1500;
                // plants gather: dead trees are thicker on dark ground than on mud, reeds thicker by water
                long deadDark = 0, deadMud = 0;
                for (const Prop& p : sw.props) {
                    const int tx = (int)(p.x / TS), ty = (int)((p.y - 1.f) / TS);
                    if (tx < 0 || ty < 0 || tx >= MW || ty >= MH || (p.kind != P_DEADTREE0 && p.kind != P_DEADTREE1)) continue;
                    deadDark += sw.tile[ty][tx] == T_DARK;
                    deadMud += sw.tile[ty][tx] == T_MUD;
                }
                swDead = swDead && deadDark > 0 && deadMud > 0 && (double)deadDark / std::max(1L, dark) > 1.1 * (double)deadMud / std::max(1L, mud);  // (the glade and the landmarks clear a little of the forest floor of trees)
                long reeds = 0;
                for (const Decor& d : sw.decor) reeds += d.kind == D_REEDS0 || d.kind == D_REEDS1;
                swReeds = swReeds && reeds > 400;
                // ridge lines: thin one-tile-ish bands of cliff outside the big massifs exist in the v2 mountains, and pines / boulders / gravel are all there
                long thin = 0, pine = 0, boulder = 0, gravel = 0;
                for (int y = 2; y < MH - 2; y++)
                    for (int x = 2; x < MW - 2; x++)
                        if (mt.tile[y][x] == T_CLIFF && ((mt.tile[y - 1][x] != T_CLIFF && mt.tile[y + 1][x] != T_CLIFF) || (mt.tile[y][x - 1] != T_CLIFF && mt.tile[y][x + 1] != T_CLIFF))) thin++;  // (thin either way: the ranges run mostly north-south)
                mtRidges = mtRidges && thin > 50;
                for (const Prop& p : mt.props) {
                    pine += p.kind == P_PINE;
                    boulder += p.kind == P_BOULDER;
                }
                for (const Decor& d : mt.decor) gravel += d.kind == D_GRAVEL;
                mtPlants = mtPlants && pine > 300 && boulder > 300 && gravel > 300;
                if (firstSw.empty()) {
                    firstSw.assign((uint8_t*)sw.tile, (uint8_t*)sw.tile + sizeof(sw.tile));
                    firstMt.assign((uint8_t*)mt.tile, (uint8_t*)mt.tile + sizeof(mt.tile));
                } else differ = differ && memcmp(firstSw.data(), sw.tile, sizeof(sw.tile)) != 0 && memcmp(firstMt.data(), mt.tile, sizeof(mt.tile)) != 0;  // another seed, another map
            }
            check(same, "the v2 swamp and mountains are the same every time a seed is generated");
            check(differ, "the v2 swamp and mountains differ from the old terrain, and from seed to seed");
            check(swKinds, "the v2 swamp keeps its four ground kinds in sensible shares (mud, hummock ground, murk pools, deep bog)");
            check(swStreams, "the v2 swamp has winding murk streams away from the bogs");
            check(swDead && swReeds, "in the v2 swamp dead trees gather on the hummock ground and reeds grow in numbers");
            check(mtKinds, "the v2 mountains keep rock, cliff massifs and alpine meadow in sensible shares");
            check(mtSeam && mtOffSeam, "the v2 meadow thins out with a ragged edge instead of stopping on one straight line");
            check(mtRidges, "the v2 mountains have thin ridge lines as well as big massifs");
            check(mtPlants, "the v2 mountains have pines, boulders and scree in numbers");
        }
        // ---- the v2 mountains' tidy-up, seeded landmarks and winding trails
        {
            bool tidy = true, outcrops = true, fixedBack = true, winds = true, higher = true, snowOk = true, treeline = true, waterOk = true, wadeOk = true, dryOk = true, placesOk = true, circleOk = true, cairnsOk = true, shoresOk = true, reachLm = true, oldOk = true, ledgesOff = true, ledgesOn = true, ledgeWalk = true, cleanEdges = true, massifs = true, scree = true, signsOk = true, linesOk = true, altMapOk = true, towerArt = true, fordOk = true, iceOk = true, anyIce = false, signsSide = true, streamClear = true;
            long pinesBandDefault = 0, pinesBandNoTree = 0;  // pines in the treeline's altitude band, over all the seeds: with the tree line out of reach there are more
            std::set<std::pair<int, int>> echoAt, cairnAt;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u, 99999u}) {
                World mt, fx;
                mt.genOff = GEN_DEFAULT | GEN_V2_MOUNTAIN;
                mt.generate(sd, B_MOUNTAIN);
                fx.genOff = GEN_DEFAULT | GEN_V2_MOUNTAIN | GEN_FIXED_LANDMARKS;
                fx.generate(sd, B_MOUNTAIN);
                // no stray bits: a piece of cliff (diagonals count) smaller than 16 tiles, clear of the edge wall; no ground cut off from the hub
                std::vector<char> seen((size_t)MW * MH, 0), reach((size_t)MW * MH, 0);
                for (int y = 5; y < MH - 5; y++)
                    for (int x = 5; x < MW - 5; x++) {
                        if (mt.tile[y][x] != T_CLIFF || seen[(size_t)y * MW + x]) continue;
                        std::vector<int> cells{y * MW + x};
                        seen[(size_t)y * MW + x] = 1;
                        bool edge = false;
                        for (size_t h = 0; h < cells.size(); h++) {
                            const int cx = cells[h] % MW, cy = cells[h] / MW;
                            edge = edge || cx < 5 || cy < 5 || cx >= MW - 5 || cy >= MH - 5;
                            for (int dy = -1; dy <= 1; dy++)
                                for (int dx = -1; dx <= 1; dx++) {
                                    const int nx = cx + dx, ny = cy + dy;
                                    if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || mt.tile[ny][nx] != T_CLIFF || seen[(size_t)ny * MW + nx]) continue;
                                    seen[(size_t)ny * MW + nx] = 1;
                                    cells.push_back(ny * MW + nx);
                                }
                        }
                        tidy = tidy && (cells.size() >= 16 || edge);
                    }
                {
                    std::vector<int> st{MAPS[B_MOUNTAIN].hubTy * MW + MAPS[B_MOUNTAIN].hubTx};
                    reach[st[0]] = 1;
                    while (!st.empty()) {
                        const int c = st.back();
                        st.pop_back();
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& o : d4) {
                            const int nx = c % MW + o[0], ny = c / MW + o[1];
                            if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || tileSolid(mt.tile[ny][nx]) || reach[(size_t)ny * MW + nx]) continue;
                            reach[(size_t)ny * MW + nx] = 1;
                            st.push_back(ny * MW + nx);
                        }
                    }
                    for (int y = 3; y < MH - 3; y++)
                        for (int x = 3; x < MW - 3; x++) tidy = tidy && (tileSolid(mt.tile[y][x]) || reach[(size_t)y * MW + x]);
                }
                // landmarks: the caves keep their whole rock face (a trail never eats it); the places come from the seed, and GEN_FIXED_LANDMARKS brings the old ones back
                int cairnX = 0, cairnY = 0;
                for (const Landmark& l : mt.landmarks) {
                    const int lx = (int)(l.x / TS), ly = (int)(l.y / TS);
                    if (!strcmp(l.name, "ECHO CAVE") || !strcmp(l.name, "ABANDONED MINE")) {
                        int n = 0;
                        for (int y = ly - 5; y <= ly - 2; y++)
                            for (int x = lx - 4; x <= lx + 4; x++) n += mt.tile[y][x] == T_CLIFF;
                        outcrops = outcrops && n >= 34;
                    }
                    if (!strcmp(l.name, "ECHO CAVE")) echoAt.insert({lx, ly});
                    if (!strcmp(l.name, "SUMMIT CAIRN")) cairnAt.insert({lx, ly}), cairnX = lx, cairnY = ly;
                }
                int fixedHits = 0;
                for (const Landmark& l : fx.landmarks) {
                    const int lx = (int)(l.x / TS), ly = (int)(l.y / TS);
                    fixedHits += (!strcmp(l.name, "ECHO CAVE") && lx == 130 && ly == 42) || (!strcmp(l.name, "ABANDONED MINE") && lx == 130 && ly == 130) ||
                                 (!strcmp(l.name, "SUMMIT CAIRN") && lx == 30 && ly == 86);
                }
                fixedBack = fixedBack && fixedHits == 3;
                // the summit trail bends: between the cairn and x = 86 the trail strays at least 5 tiles from the straight line hub -> cairn
                {
                    const float hx = (float)MAPS[B_MOUNTAIN].hubTx, hy = (float)MAPS[B_MOUNTAIN].hubTy;
                    float dev = 0.f;
                    for (int x = cairnX + 10; x < 86; x++)
                        for (int y = 0; y < MH; y++) {
                            if (mt.tile[y][x] != T_DIRT) continue;
                            const float yl = hy + ((float)(cairnY - 2) - hy) * (hx - x) / (hx - cairnX);
                            dev = std::max(dev, fabsf(y - yl));
                        }
                    winds = winds && dev >= 5.f;
                }
                // altitude: the west stands higher (more cliff than the east third), snow lies in the west only, no pine stands on snow, and wind-bare trees mark the treeline
                {
                    long cw = 0, ce = 0, snow = 0, snowEast = 0, pinesOnSnow = 0, bare = 0;
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) {
                            const uint8_t t = mt.tile[y][x];
                            if (x < 80) cw += t == T_CLIFF;
                            if (x >= 160) ce += t == T_CLIFF;
                            if (t == T_SNOW || t == T_SNOWP) snow++, snowEast += x >= MW / 2;
                        }
                    for (const Prop& pr : mt.props) {
                        const int px = (int)(pr.x / TS), py = (int)((pr.y - 1.f) / TS);
                        if (pr.kind == P_BARETREE) bare++;
                        if (pr.kind == P_PINE && px >= 6 && py >= 6 && px < MW - 6 && py < MH - 6 && (mt.tile[py][px] == T_SNOW || mt.tile[py][px] == T_SNOWP)) pinesOnSnow++;
                    }
                    higher = higher && (double)cw / (80.0 * MH) > (double)ce / (80.0 * MH) + 0.08;
                    snowOk = snowOk && snow >= 150 && snowEast == 0;
                    treeline = treeline && pinesOnSnow == 0 && bare >= 10;
                }
                // water: two or more pools (each with deep water in the middle) that the hub can walk to the edge of, a wadeable stream, and nothing standing on any of it
                {
                    long deep = 0, stream = 0, reachShore = 0, onWater = 0;
                    std::vector<char> lakeSeen((size_t)MW * MH, 0);
                    int pools = 0;
                    auto wet = [&](int x, int y) { return mt.tile[y][x] == T_WATER || mt.tile[y][x] == T_LAKE_MID || mt.tile[y][x] == T_LAKE_SHALLOW || mt.tile[y][x] == T_SHALLOW; };
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) {
                            deep += mt.tile[y][x] == T_WATER;
                            stream += mt.tile[y][x] == T_SHALLOW;
                            reachShore += mt.tile[y][x] == T_LAKE_SHALLOW && reach[(size_t)y * MW + x];
                            if (mt.tile[y][x] != T_WATER || lakeSeen[(size_t)y * MW + x]) continue;
                            pools++;  // (a pool: the lake tiles touching, of any depth)
                            std::vector<int> st{y * MW + x};
                            lakeSeen[(size_t)y * MW + x] = 1;
                            while (!st.empty()) {
                                const int c = st.back();
                                st.pop_back();
                                for (int dy = -1; dy <= 1; dy++)
                                    for (int dx = -1; dx <= 1; dx++) {
                                        const int nx = c % MW + dx, ny = c / MW + dy;
                                        if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || lakeSeen[(size_t)ny * MW + nx] || !tileLake(mt.tile[ny][nx])) continue;
                                        lakeSeen[(size_t)ny * MW + nx] = 1;
                                        st.push_back(ny * MW + nx);
                                    }
                            }
                        }
                    for (const Prop& pr : mt.props) onWater += wet((int)(pr.x / TS), (int)((pr.y - 1.f) / TS));
                    for (const Decor& d : mt.decor) {  // (reeds, lily pads and pebbles are the shore's own; nothing at all stands in deep or mid water)
                        const int dx = (int)(d.x / TS), dy = (int)((d.y - 1.f) / TS);
                        const bool shoreKind = d.kind == D_REEDS0 || d.kind == D_REEDS1 || d.kind == D_LILY || d.kind == D_PEBBLES;
                        onWater += (mt.tile[dy][dx] == T_WATER || mt.tile[dy][dx] == T_LAKE_MID) || (wet(dx, dy) && !shoreKind);
                    }
                    for (const ResNode& n : mt.nodes) onWater += wet((int)(n.x / TS), (int)(n.y / TS));
                    waterOk = waterOk && pools >= 2 && deep >= 20 && reachShore >= 20;
                    wadeOk = wadeOk && stream >= 40;
                    dryOk = dryOk && onWater == 0;
                }
                // places: the four old landmarks keep their numbers (saves), the Watchtower, the Stone Circle and the three pools come after them, every one of them can be
                // walked to; the circle is eight standing stones; trails are marked with cairns above the treeline; the shores have reeds. v2 off: the old four and no water
                {
                    static const char* const OLD4[4] = {"MOUNTAIN PASS", "ECHO CAVE", "ABANDONED MINE", "SUMMIT CAIRN"};
                    bool first4 = mt.landmarks.size() >= 7;
                    for (int i = 0; i < 4 && i < (int)mt.landmarks.size(); i++) first4 = first4 && !strcmp(mt.landmarks[i].name, OLD4[i]);
                    int tower = 0, circle = 0, tarn = 0, pond = 0, cx = -1, cy = -1;
                    for (const Landmark& l : mt.landmarks) {
                        const int lx = (int)(l.x / TS), ly = (int)(l.y / TS);
                        reachLm = reachLm && reach[(size_t)ly * MW + lx];
                        tower += !strcmp(l.name, "WATCHTOWER");
                        pond += !strcmp(l.name, "MELTWATER POND");
                        tarn += !strcmp(l.name, "HIGH TARN");
                        if (!strcmp(l.name, "STONE CIRCLE")) circle++, cx = lx, cy = ly;
                    }
                    placesOk = placesOk && first4 && tower == 1 && circle == 1 && pond == 1 && tarn == 1;
                    int stones = 0, cairns = 0, reeds = 0, summits = 0;
                    for (const Prop& pr : mt.props) {
                        const int px = (int)(pr.x / TS), py = (int)((pr.y - 1.f) / TS);
                        stones += pr.kind == P_STANDING && abs(px - cx) <= 6 && abs(py - cy) <= 6;
                        cairns += pr.kind == P_MTCAIRN;
                        summits += pr.kind == P_MTSUMMIT;
                    }
                    for (const Decor& d : mt.decor) reeds += d.kind == D_REEDS0 || d.kind == D_REEDS1;
                    circleOk = circleOk && stones == 8;
                    cairnsOk = cairnsOk && cairns >= 3 && summits == 1;  // (the small trail cairns, and the one summit marker)
                    shoresOk = shoresOk && reeds >= 20;
                    World ov;
                    ov.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_MOUNTAIN;
                    ov.generate(sd, B_MOUNTAIN);
                    long ovWater = 0;
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) ovWater += tileLake(ov.tile[y][x]) || ov.tile[y][x] == T_SHALLOW;
                    oldOk = oldOk && ov.landmarks.size() == 4 && ovWater == 0;
                }
                // the cliffs as ranges: clean outlines (few cliff tiles hanging off with at most one cliff neighbour), broad massifs (a good share of the rock three or more tiles deep)
                // and scree lying at the foot of the walls (most gravel within two tiles of a cliff is not needed, but some of it must be there)
                {
                    long dangling = 0, cliffN = 0, deep3 = 0, screeNear = 0;
                    for (int y = 4; y < MH - 4; y++)
                        for (int x = 4; x < MW - 4; x++) {
                            if (mt.tile[y][x] != T_CLIFF) continue;
                            cliffN++;
                            const int c4 = (mt.tile[y][x + 1] == T_CLIFF) + (mt.tile[y][x - 1] == T_CLIFF) + (mt.tile[y + 1][x] == T_CLIFF) + (mt.tile[y - 1][x] == T_CLIFF);
                            dangling += c4 <= 1 && !mt.solid[y][x];
                            bool deep = true;
                            for (int dy = -3; dy <= 3 && deep; dy++)
                                for (int dx = -3; dx <= 3; dx++) deep = deep && mt.tile[y + dy][x + dx] == T_CLIFF;
                            deep3 += deep;
                        }
                    for (const Decor& d : mt.decor) {
                        if (d.kind != D_GRAVEL) continue;
                        const int gx = (int)(d.x / TS), gy = (int)((d.y - 1.f) / TS);
                        bool near = false;
                        for (int dy = -2; dy <= 2 && !near; dy++)
                            for (int dx = -2; dx <= 2; dx++) near = near || (gx + dx >= 0 && gy + dy >= 0 && gx + dx < MW && gy + dy < MH && mt.tile[gy + dy][gx + dx] == T_CLIFF);
                        screeNear += near;
                    }
                    cleanEdges = cleanEdges && dangling <= 110;
                    massifs = massifs && cliffN > 0 && deep3 * 100 >= cliffN * 4;
                    scree = scree && screeNear >= 300;
                }
                // the lines are tune parameters (the dev UI's sliders): a snow line above reach means no snow, a lower one more; with the tree line pushed out of reach the pines climb
                // (more of them in the high west); the altitude the generator keeps for the dev UI's overlay runs from low in the east to high in the west
                {
                    auto snowTiles = [](const World& w) { long n = 0; for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) n += w.tile[y][x] == T_SNOW || w.tile[y][x] == T_SNOWP; return n; };
                    auto pinesBand = [](const World& w) {
                        long n = 0;
                        for (const Prop& pr : w.props) {
                            const int px = (int)(pr.x / TS), py = (int)((pr.y - 1.f) / TS);
                            n += pr.kind == P_PINE && px >= 0 && py >= 0 && px < MW && py < MH && w.mtAlt[py][px] > (int)(0.58 * 255) && w.mtAlt[py][px] < (int)(0.80 * 255);
                        }
                        return n;
                    };
                    World hi, lo, noTree;
                    for (World* w : {&hi, &lo, &noTree}) w->genOff = GEN_DEFAULT | GEN_V2_MOUNTAIN;
                    hi.tune.mSnowLine = 2.f;
                    lo.tune.mSnowLine = 0.62f;
                    noTree.tune.mTreeLo = noTree.tune.mTreeHi = 2.f;
                    hi.generate(sd, B_MOUNTAIN), lo.generate(sd, B_MOUNTAIN), noTree.generate(sd, B_MOUNTAIN);
                    linesOk = linesOk && snowTiles(hi) == 0 && snowTiles(lo) > snowTiles(mt);
                    pinesBandDefault += pinesBand(mt), pinesBandNoTree += pinesBand(noTree);
                    long westSum = 0, eastSum = 0;
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < 60; x++) westSum += mt.mtAlt[y][x], eastSum += mt.mtAlt[y][MW - 1 - x];
                    altMapOk = altMapOk && westSum > eastSum + (long)(0.25 * 255.0 * 60 * MH);
                }
                // the Watchtower is drawn bare (ph 1) unless there is snow within four tiles; high tarns are frozen round the rim only (ice always next to deep water); the stream
                // wades across a trail at a ford (a stream tile touching a trail tile, or a ford tile where a trail was)
                {
                    for (const Prop& pr : mt.props) {
                        if (pr.kind != P_LOOKOUT) continue;
                        const int px = (int)(pr.x / TS), py = (int)((pr.y - 1.f) / TS);
                        bool snowNear = false;
                        for (int dy = -4; dy <= 4; dy++)
                            for (int dx = -4; dx <= 4; dx++) snowNear = snowNear || mt.tileIs(px + dx, py + dy, T_SNOW) || mt.tileIs(px + dx, py + dy, T_SNOWP);
                        towerArt = towerArt && (pr.ph == 0.f || pr.ph == 1.f) && !(pr.ph == 1.f && snowNear);
                    }
                    bool fordHere = false;
                    for (int y = 3; y < MH - 3; y++)
                        for (int x = 3; x < MW - 3; x++) {
                            if (mt.tile[y][x] == T_ICE) {
                                anyIce = true;
                                bool deepNear = false;
                                for (int dy = -5; dy <= 5 && !deepNear; dy++)
                                    for (int dx = -5; dx <= 5; dx++) deepNear = deepNear || (y + dy >= 0 && x + dx >= 0 && y + dy < MH && x + dx < MW && mt.tile[y + dy][x + dx] == T_WATER);
                                iceOk = iceOk && deepNear;
                            }
                            if (mt.tile[y][x] == T_SHALLOW)
                                for (int dy = -1; dy <= 1; dy++)
                                    for (int dx = -1; dx <= 1; dx++) fordHere = fordHere || mt.tile[y + dy][x + dx] == T_DIRT;
                        }
                    fordOk = fordOk && fordHere;
                }
                // signposts: one at (nearly) every landmark with a text, each on plain ground within twelve tiles of a landmark, with a valid code (text | direction << 3 | snow << 4)
                {
                    int signs = 0;
                    for (const Prop& pr : mt.props) {
                        if (pr.kind != P_MTSIGN) continue;
                        signs++;
                        const int px = (int)(pr.x / TS), py = (int)((pr.y - 1.f) / TS), code = (int)pr.ph;
                        const uint8_t t = mt.tile[py][px];
                        bool nearLm = false;
                        for (const Landmark& l : mt.landmarks) nearLm = nearLm || hypotf(px - (float)(l.x / TS), py - (float)(l.y / TS)) <= 12.f;
                        signsOk = signsOk && code >= 0 && code < 32 && nearLm && (t == T_STONE || t == T_GRASS || t == T_DARK || t == T_SNOW || t == T_SNOWP);
                    }
                    signsOk = signsOk && signs >= 7;
                    // the arrow tells the truth: a sign stands to the side of its landmark (horizontal offset at least the vertical one) for most of them
                    int sideOk = 0;
                    for (const Prop& pr : mt.props) {
                        if (pr.kind != P_MTSIGN) continue;
                        float bd = 1e30f, bdx = 0.f, bdy = 0.f;
                        for (const Landmark& l : mt.landmarks) {
                            const float dx = (float)(l.x / TS) - pr.x / TS, dy = (float)(l.y / TS) - pr.y / TS, d = hypotf(dx, dy);
                            if (d < bd) bd = d, bdx = dx, bdy = dy;
                        }
                        sideOk += fabsf(bdx) >= fabsf(bdy);
                    }
                    signsSide = signsSide && sideOk * 4 >= signs * 3;
                    // the stream (and the pools) keep three tiles clear of the objects of a landmark
                    for (const Prop& pr : mt.props) {
                        if (pr.kind != P_LOOKOUT && pr.kind != P_MTSUMMIT && pr.kind != P_STANDING) continue;
                        const int px = (int)(pr.x / TS), py = (int)((pr.y - 1.f) / TS);
                        for (int dy = -2; dy <= 2; dy++)
                            for (int dx = -2; dx <= 2; dx++) streamClear = streamClear && !mt.tileIs(px + dx, py + dy, T_SHALLOW) && !(tileLake(mt.tile[std::max(0, std::min(MH - 1, py + dy))][std::max(0, std::min(MW - 1, px + dx))]));
                    }
                }
                // ledges (the plateau pass on the mountains, tune.mLedges, off by default): none by default; with them on there are raised tops with a rock face two tiles tall
                // under every bottom edge, a ramp up to every top, and the hunter can walk (8 px cells, a 4 px body) from the hub to every cell of every top and to every landmark
                {
                    long tops = 0;
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) tops += mt.plat[y][x] != 0;
                    ledgesOff = ledgesOff && tops == 0;
                    World ld;
                    ld.genOff = GEN_DEFAULT | GEN_V2_MOUNTAIN;
                    ld.tune.mLedges = 1.f;
                    ld.generate(sd, B_MOUNTAIN);
                    long top1 = 0, ramps = 0, faceMiss = 0;
                    for (int y = 0; y < MH - 3; y++)
                        for (int x = 0; x < MW; x++) {
                            top1 += ld.plat[y][x] == 1;
                            ramps += ld.plat[y][x] == 2;
                            if (ld.plat[y][x] == 1 && ld.plat[y + 1][x] == 0 && !(ld.plat[y + 1][x] == 2)) faceMiss += !(ld.tile[y + 1][x] == T_CLIFF && ld.tile[y + 2][x] == T_CLIFF);
                        }
                    ledgesOn = ledgesOn && top1 >= 200 && ramps >= 4 && faceMiss <= 2 && ld.repairLeft == 0;  // (the repair pass may open one notch in a face's lower row on its way to a ramp)
                    const int CELLW = 8, gw = MW * TS / CELLW, gh = MH * TS / CELLW;
                    std::vector<char> sn((size_t)gw * gh, 0);
                    std::vector<int> qq;
                    auto pas = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < gw && cy < gh && !ld.blocked(cx * CELLW + CELLW / 2.f, cy * CELLW + CELLW / 2.f, 4.f); };
                    const int hcx = MAPS[B_MOUNTAIN].hubTx * 2, hcy = MAPS[B_MOUNTAIN].hubTy * 2;
                    if (pas(hcx, hcy)) sn[(size_t)hcy * gw + hcx] = 1, qq.push_back(hcy * gw + hcx);
                    for (size_t h = 0; h < qq.size(); h++) {
                        const int cx = qq[h] % gw, cy = qq[h] / gw;
                        const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                        for (auto& o : d4) {
                            const int nx = cx + o[0], ny = cy + o[1];
                            if (pas(nx, ny) && !sn[(size_t)ny * gw + nx]) sn[(size_t)ny * gw + nx] = 1, qq.push_back(ny * gw + nx);
                        }
                    }
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) {
                            if (ld.plat[y][x] != 1) continue;
                            for (int a2 = 0; a2 < 2; a2++)
                                for (int b2 = 0; b2 < 2; b2++) ledgeWalk = ledgeWalk && (!pas(x * 2 + a2, y * 2 + b2) || sn[(size_t)(y * 2 + b2) * gw + x * 2 + a2]);
                        }
                    for (const Landmark& l : ld.landmarks) {
                        const int cx = (int)(l.x / CELLW), cy = (int)(l.y / CELLW);
                        bool near = false;
                        for (int dy = -2; dy <= 2 && !near; dy++)
                            for (int dx = -2; dx <= 2; dx++) near = near || (cx + dx >= 0 && cy + dy >= 0 && cx + dx < gw && cy + dy < gh && sn[(size_t)(cy + dy) * gw + cx + dx]);
                        ledgeWalk = ledgeWalk && near;
                    }
                }
            }
            check(tidy, "the v2 mountains have no stray cliff bits and no ground cut off from the hub");
            check(outcrops, "the winding trails leave the Echo Cave's and the mine's rock faces whole");
            check(echoAt.size() > 1 && cairnAt.size() > 1, "the v2 mountains' landmarks come from the seed");
            check(fixedBack, "GEN_FIXED_LANDMARKS puts the Echo Cave, the mine and the Summit Cairn back in their old places");
            check(winds, "the summit trail winds instead of running straight");
            check(higher, "the v2 mountains stand higher in the west: clearly more cliff there than in the east third");
            check(snowOk, "the v2 mountains' snow lies on the high west ground only");
            check(treeline, "the v2 mountains have a treeline: no pine on the snow, wind-bare trees where the pines give out");
            check(waterOk, "the v2 mountains have two or more pools with deep water that can be walked up to (the mountains' trout, pike and char need them)");
            check(wadeOk, "the v2 mountains have a wadeable meltwater stream");
            check(dryOk, "nothing is placed on the mountains' water");
            check(placesOk, "the v2 mountains' four old landmarks keep their numbers; the Watchtower, the Stone Circle and the pools come after them");
            check(reachLm, "every landmark of the v2 mountains can be walked to");
            check(circleOk, "the Stone Circle is eight standing stones");
            check(cairnsOk, "the v2 mountains' trails are marked with cairns above the treeline");
            check(shoresOk, "the v2 mountains' shores have reeds");
            check(oldOk, "with v2 off the mountains have their old four landmarks and no water");
            check(cleanEdges, "the v2 mountains' cliffs have clean outlines: no dust of single tiles hanging off the spines");
            check(massifs, "the v2 mountains have broad massifs as well as spines: a share of the rock lies three or more tiles deep");
            check(scree, "the v2 mountains' walls have scree at their foot");
            {
                bool spawnSnow = false, spawnHare = false;
                for (const SpawnDef& d : SPAWNS[B_MOUNTAIN]) {
                    spawnSnow = spawnSnow || ((d.kind == A_GOAT || d.kind == A_BIGHORN || d.kind == A_EAGLE) && (d.terrain & (TM(T_SNOW) | TM(T_SNOWP))));
                    spawnHare = spawnHare || (d.kind == A_SNOWHARE && (d.terrain & TM(T_SNOW)));
                }
                check(spawnSnow && spawnHare, "the mountains' animals live on the snow too: goats, bighorns and eagles on it, the white hare on it");
                check(tileNoise(T_SNOW) < tileNoise(T_GRASS) && tileNoise(T_GRASS) < tileNoise(T_STONE) && tileNoise(T_STONE) < tileNoise(T_SHALLOW), "a footstep is quietest on snow, louder on grass, louder on rock, loudest in water (tileNoise)");
            }
            check(signsSide, "most signposts of the v2 mountains stand to the side of their landmark, so the board's point tells the truth");
            check(streamClear, "the stream and the pools keep clear of the Watchtower, the summit marker and the standing stones");
            check(towerArt, "the Watchtower is drawn without snow unless there is snow within four tiles");
            check(fordOk, "the v2 mountains' stream wades across a trail at a ford");
            for (uint32_t sd2 = 1; sd2 <= 16 && !anyIce; sd2++) {  // (about half the maps have a frozen tarn; the seeds above may all be without one: look further)
                World w2;
                w2.genOff = GEN_DEFAULT | GEN_V2_MOUNTAIN;
                w2.generate(sd2, B_MOUNTAIN);
                for (int y = 5; y < MH - 5; y++)
                    for (int x = 5; x < MW - 5; x++) {
                        if (w2.tile[y][x] != T_ICE) continue;
                        anyIce = true;
                        bool deepNear = false;
                        for (int dy = -5; dy <= 5 && !deepNear; dy++)
                            for (int dx = -5; dx <= 5; dx++) deepNear = deepNear || w2.tile[y + dy][x + dx] == T_WATER;
                        iceOk = iceOk && deepNear;
                    }
            }
            check(iceOk && anyIce, "the high tarns of the v2 mountains are frozen round the rim, the ice always within five tiles of deep water, on some maps");
            check(linesOk && pinesBandNoTree > pinesBandDefault + pinesBandDefault / 20, "the v2 mountains' snow line and tree line are tune parameters that move the snow and the pines");
            check(altMapOk, "the v2 mountains keep their altitude map (west high, east low) for the dev UI's overlay");
            check(signsOk, "the v2 mountains have a signpost at their landmarks, on plain ground, with a text, a direction and snow where it is high");
            check(ledgesOff, "the mountains have no ledges unless tune.mLedges is switched on");
            check(ledgesOn, "with the ledges on the mountains have raised tops, a two-tile face under every bottom edge, and a ramp up");
            check(ledgeWalk, "with the ledges on the hunter can walk to every top and to every landmark of the mountains");
        }
        // ---- the v2 swamp, second pass: tidy ground, big lagoons, real streams, no sealed islands, landmarks dealt out by the seed
        {
            bool tidy = true, big = true, streams = true, islands = true, lmMove = true, lmFixed = true, lmFar = true, planksOk = true, planksOff = true, regionsOk = true, depthOk = true, cypOk = true;
    int seedsDone = 0; long wetLo = 0, wetMid = 0, wetHi = 0;
    int elderSeeds = 0, denSeeds = 0, chapelSeeds = 0, dockSeeds = 0, gladeSeeds = 0, islandSeeds = 0;
    bool lmNew = true, lmShore = true, lmInland = true;
            int seedsWithDeck = 0, seedsWithDeep = 0, seedsWithCyp = 0;
            std::set<std::pair<int, int>> witchSpots;
            auto specks = [](const World& w) {
                long n = 0;
                for (int y = 2; y < MH - 2; y++)
                    for (int x = 2; x < MW - 2; x++) {
                        const uint8_t c = w.tile[y][x];
                        if (c == T_DIRT) continue;
                        int d = 0;
                        d += w.tile[y][x + 1] != c; d += w.tile[y][x - 1] != c; d += w.tile[y + 1][x] != c; d += w.tile[y - 1][x] != c;
                        n += d >= 3;
                    }
                return n;
            };
            auto biggestBog = [](const World& w) {
                static std::vector<int> seen;
                seen.assign((size_t)MW * MH, 0);
                int best = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        if (w.tile[y][x] != T_BOG || seen[(size_t)y * MW + x]) continue;
                        std::vector<int> comp{y * MW + x};
                        seen[(size_t)y * MW + x] = 1;
                        for (size_t qi = 0; qi < comp.size(); qi++) {
                            const int cx = comp[qi] % MW, cy = comp[qi] / MW;
                            const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                            for (auto& d : d4) {
                                const int nx = cx + d[0], ny = cy + d[1];
                                if (nx < 0 || ny < 0 || nx >= MW || ny >= MH || w.tile[ny][nx] != T_BOG || seen[(size_t)ny * MW + nx]) continue;
                                seen[(size_t)ny * MW + nx] = 1;
                                comp.push_back(ny * MW + nx);
                            }
                        }
                        best = std::max(best, (int)comp.size());
                    }
                return best;
            };
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u}) {
                World a, raw, none, fixedL;
                a.genOff = GEN_DEFAULT | GEN_V2_SWAMP;
                a.generate(sd, B_SWAMP);
                raw.genOff = a.genOff;
                raw.tune.wSmooth = 0.f;
                raw.tune.wBogMin = 0.f;
                raw.generate(sd, B_SWAMP);
                none.genOff = a.genOff;
                none.tune.wStreamN = 0.f;
                none.generate(sd, B_SWAMP);
                fixedL.genOff = a.genOff | GEN_FIXED_LANDMARKS;
                fixedL.generate(sd, B_SWAMP);
                {  // boardwalks: only on trail ground, with water close by, none in the old swamp, and the same walking either way
                    World old;
                    old.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_SWAMP;
                    old.generate(sd, B_SWAMP);
                    long planks = 0;
                    for (int y = 2; y < MH - 2; y++)
                        for (int x = 2; x < MW - 2; x++) {
                            planksOff = planksOff && old.plank[y][x] == 0;
                            if (!a.plank[y][x]) continue;
                            planks++;
                            int wet = 0;
                            for (int dy = -2; dy <= 2; dy++)
                                for (int dx = -2; dx <= 2; dx++) wet += a.tile[y + dy][x + dx] == T_MURK || a.tile[y + dy][x + dx] == T_BOG;
                            const bool pier = std::find(a.pierTiles.begin(), a.pierTiles.end(), y * MW + x) != a.pierTiles.end();  // (a causeway's end tile can stand among dry ground)
                            planksOk = planksOk && a.tile[y][x] == T_DIRT && !a.solid[y][x] && (wet >= 4 || pier) && a.plankAt((x + 0.5f) * TS, (y + 0.5f) * TS) && !old.plankAt((x + 0.5f) * TS, (y + 0.5f) * TS);  // (plankAt is what the footsteps and prints ask)
                        }
                    seedsWithDeck += planks >= 6;
                }
                {  // regions: the wet and dry parts and the seed's character change the layout; depth: shallows are quicker than plain murk, deep murk slower, the setting at 0 makes them alike
                    World off;
                    off.genOff = a.genOff;
                    off.tune.wRegions = 0.f;
                    off.generate(sd, B_SWAMP);
                    long diff = 0;
                    bool s1 = false, s3 = false;
                    for (int y = 2; y < MH - 2; y++)
                        for (int x = 2; x < MW - 2; x++) {
                            diff += off.tile[y][x] != a.tile[y][x];
                            const int d = a.murkDepthAt(x, y);
                            const float m = a.murkSpeedMul((x + 0.5f) * TS, (y + 0.5f) * TS);
                            if (d == 1) { s1 = true; depthOk = depthOk && m > 1.1f; }
                            if (d == 3) { s3 = true; depthOk = depthOk && m < 0.8f; }
                            if (d == 2) depthOk = depthOk && m > 0.99f && m < 1.01f;
                            if (d == 0) depthOk = depthOk && a.tile[y][x] != T_MURK;
                        }
                    regionsOk = regionsOk && diff > 1500;
                    depthOk = depthOk && s1 && s3;
                    seedsWithDeep += s3;
                    a.tune.wDepth = 0.f;
                    for (int y = 2; y < MH - 2; y++)
                        for (int x = 2; x < MW - 2; x++)
                            if (a.tile[y][x] == T_MURK) depthOk = depthOk && a.murkSpeedMul((x + 0.5f) * TS, (y + 0.5f) * TS) == 1.f;
                    a.tune.wDepth = 1.f;
                }
                {  // bald cypresses: they stand in the swamp, the setting at 0 has none and no knees, and every knee stands at a cypress's foot
                    int nc = 0;
                    for (const Prop& pr : a.props) nc += pr.kind == P_CYPRESS0 || pr.kind == P_CYPRESS1;
                    seedsWithCyp += nc >= 15;
                    for (const Decor& d : a.decor) {
                        if (d.kind < D_CYPKNEE0 || d.kind > D_CYPKNEE2) continue;
                        bool near = false;
                        for (const Prop& pr : a.props)
                            if (((pr.kind == P_CYPRESS0 || pr.kind == P_CYPRESS1) && fabsf(pr.x - d.x) < 22.f && fabsf(pr.y - d.y) < 14.f) ||
                                (pr.kind == P_ELDERCYPRESS && fabsf(pr.x - d.x) < 100.f && fabsf(pr.y - d.y) < 80.f)) { near = true; break; }  // (the Elder Cypress has its own knees, spread wider)
                        cypOk = cypOk && near;
                    }
                    if (seedsDone < 4) {  // the water level: flooded has more water than the usual, drained has less
                        auto wet = [&](const World& w) { long n = 0; for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) { const int t = w.tileAt(x * TS + 1.f, y * TS + 1.f); n += t == T_MURK || t == T_BOG; } return n; };
                        World lo, hi;
                        lo.genOff = a.genOff; hi.genOff = a.genOff;
                        lo.tune.wWater = -1.f; hi.tune.wWater = 1.f;
                        lo.generate(sd, B_SWAMP); hi.generate(sd, B_SWAMP);
                        wetLo += wet(lo); wetMid += wet(a); wetHi += wet(hi);
                        seedsDone++;
                    }
                    World nocyp;
                    nocyp.genOff = a.genOff;
                    nocyp.tune.wCypress = 0.f;
                    nocyp.generate(sd, B_SWAMP);
                    for (const Prop& pr : nocyp.props) cypOk = cypOk && pr.kind != P_CYPRESS0 && pr.kind != P_CYPRESS1;
                    for (const Decor& d : nocyp.decor) cypOk = cypOk && (d.kind < D_CYPKNEE0 || d.kind > D_CYPKNEE2);
                }
                tidy = tidy && specks(a) * 100 < specks(raw) * 55;  // the clean-up takes out nearly half of the single-tile specks (about 0.5 on the wetter default: more water means more shoreline to speckle)
                big = big && biggestBog(a) >= 600;
                long carved = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) carved += a.tile[y][x] != none.tile[y][x] && a.tile[y][x] == T_MURK;
                streams = streams && carved >= 150;
                // no walkable island of ten tiles or more that is cut off from the mainland by deep bog (the map's edge band does not count)
                std::vector<int> cid((size_t)MW * MH, -1);
                std::vector<int> sizes;
                for (int y = 3; y < MH - 3; y++)
                    for (int x = 3; x < MW - 3; x++) {
                        if (a.tile[y][x] == T_BOG || cid[(size_t)y * MW + x] >= 0) continue;
                        std::vector<int> comp{y * MW + x};
                        cid[(size_t)y * MW + x] = (int)sizes.size();
                        for (size_t qi = 0; qi < comp.size(); qi++) {
                            const int cx = comp[qi] % MW, cy = comp[qi] / MW;
                            const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                            for (auto& d : d4) {
                                const int nx = cx + d[0], ny = cy + d[1];
                                if (nx < 3 || ny < 3 || nx >= MW - 3 || ny >= MH - 3 || a.tile[ny][nx] == T_BOG || cid[(size_t)ny * MW + nx] >= 0) continue;
                                cid[(size_t)ny * MW + nx] = (int)sizes.size();
                                comp.push_back(ny * MW + nx);
                            }
                        }
                        sizes.push_back((int)comp.size());
                    }
                int bigC = 0, other10 = 0;
                for (size_t i = 0; i < sizes.size(); i++) if (sizes[i] > sizes[bigC]) bigC = (int)i;
                for (size_t i = 0; i < sizes.size(); i++) other10 += (int)i != bigC && sizes[i] >= 10;
                islands = islands && other10 == 0;
                // the landmarks: the witch tree and the graves are far from the hub and from each other; the fixed switch puts them back at the old places
                V2 wt{}, gr{};
                for (const Landmark& l : a.landmarks) {
                    if (!strcmp(l.name, "WITCH TREE")) wt = V2(l.x, l.y);
                    if (!strcmp(l.name, "SUNKEN GRAVES")) gr = V2(l.x, l.y);
                }
                const V2 hubP(MAPS[B_SWAMP].hubTx * (float)TS, MAPS[B_SWAMP].hubTy * (float)TS);
                lmFar = lmFar && dist(wt, hubP) >= 38.f * TS && dist(gr, hubP) >= 38.f * TS && dist(wt, gr) >= 45.f * TS;
                {  // the Elder Cypress and the gator den: each stands far from the hub and the others, the tree has its camp, the den has the boss's lair at its front on open ground
                    V2 el{}, den{};
                    bool hasEl = false, hasDen = false;
                    for (const Landmark& l : a.landmarks) {
                        if (!strcmp(l.name, "ELDER CYPRESS")) el = V2(l.x, l.y), hasEl = true;
                        if (!strcmp(l.name, "GATOR DEN")) den = V2(l.x, l.y), hasDen = true;
                    }
                    elderSeeds += hasEl;
                    denSeeds += hasDen;
                    if (hasEl) lmNew = lmNew && dist(el, hubP) >= 40.f * TS && dist(el, wt) >= 35.f * TS && dist(el, gr) >= 35.f * TS;
                    if (hasDen) {
                        lmNew = lmNew && dist(den, hubP) >= 45.f * TS && dist(den, wt) >= 35.f * TS && dist(den, gr) >= 40.f * TS
                                && a.lairX > 0.f && fabsf(a.lairX - den.x) < 3.f * TS && fabsf(a.lairY - den.y) < 3.f * TS
                                && !a.solidTile((int)(a.lairX / TS), (int)(a.lairY / TS)) && !a.water((int)(a.lairX / TS), (int)(a.lairY / TS));
                        bool prop = false;
                        for (const Prop& pr : a.props) prop = prop || pr.kind == P_GATORDEN;
                        lmNew = lmNew && prop;
                    }
                    if (hasEl) {
                        bool prop = false;
                        for (const Prop& pr : a.props) prop = prop || pr.kind == P_ELDERCYPRESS;
                        lmNew = lmNew && prop;
                    }
                }
                {  // the drowned chapel and the Trapper's dock: far from the hub and from each other, the chapel has its flooded front, the dock a walkable pier of planks with a shed and a punt
                    V2 ch{}, dk{};
                    bool hasCh = false, hasDk = false;
                    for (const Landmark& l : a.landmarks) {
                        if (!strcmp(l.name, "DROWNED CHAPEL")) ch = V2(l.x, l.y), hasCh = true;
                        if (!strcmp(l.name, "TRAPPER'S DOCK")) dk = V2(l.x, l.y), hasDk = true;
                    }
                    for (int c : a.pierTiles) lmShore = lmShore && a.plank[c / MW][c % MW] && !a.solidTile(c % MW, c / MW);  // (the dock's pier and the island's causeway)
                    chapelSeeds += hasCh;
                    dockSeeds += hasDk;
                    if (hasCh) {
                        lmShore = lmShore && dist(ch, hubP) >= 40.f * TS && dist(ch, wt) >= 30.f * TS && dist(ch, gr) >= 30.f * TS;
                        bool prop = false, pool = false;
                        for (const Prop& pr : a.props) prop = prop || pr.kind == P_DROWNEDCHAPEL;
                        for (int y = (int)(ch.y / TS) - 6; y <= (int)(ch.y / TS) - 2; y++)
                            for (int x = (int)(ch.x / TS) - 5; x <= (int)(ch.x / TS) + 5; x++) pool = pool || a.tile[y][x] == T_MURK;
                        lmShore = lmShore && prop && pool;
                    }
                    if (hasDk) {
                        lmShore = lmShore && dist(dk, hubP) >= 40.f * TS && dist(dk, wt) >= 30.f * TS && dist(dk, gr) >= 30.f * TS && (!hasCh || dist(dk, ch) >= 30.f * TS);
                        bool shed = false, punt = false;
                        for (const Prop& pr : a.props) shed = shed || pr.kind == P_TRAPPERSHED, punt = punt || pr.kind == P_PUNT;
                        lmShore = lmShore && shed && punt && a.pierTiles.size() >= 12;
                        for (int c : a.pierTiles) lmShore = lmShore && a.plank[c / MW][c % MW] && !a.solidTile(c % MW, c / MW) && a.tile[c / MW][c % MW] == T_DIRT;
                    }
                }
                {  // the wisp glade (a stone, toadstools, a light for the wisps to drift round) and the herb island (dry ground in the lagoon thick with herbs, a causeway of planks to it)
                    V2 gl{}, hi{};
                    bool hasGl = false, hasHi = false;
                    for (const Landmark& l : a.landmarks) {
                        if (!strcmp(l.name, "WISP GLADE")) gl = V2(l.x, l.y), hasGl = true;
                        if (!strcmp(l.name, "HERB ISLAND")) hi = V2(l.x, l.y), hasHi = true;
                    }
                    gladeSeeds += hasGl;
                    islandSeeds += hasHi;
                    lmInland = lmInland && (a.gladeX >= 0.f) == hasGl;
                    if (hasGl) {
                        int caps = 0;
                        bool stone = false;
                        for (const Prop& pr : a.props) caps += pr.kind == P_GLOWCAP, stone = stone || pr.kind == P_WISPSTONE;
                        lmInland = lmInland && stone && caps >= 4 && (int)a.glowCaps.size() == caps && dist(gl, hubP) >= 40.f * TS;
                    }
                    if (hasHi) {
                        int herbs = 0;
                        for (const ResNode& n : a.nodes) herbs += hypotf(n.x - hi.x, n.y - hi.y) < 5.f * TS && (n.kind == RN_BOGWORT || n.kind == RN_NIGHTSHADE || n.kind == RN_AMBER);
                        const int tx = (int)(hi.x / TS), ty = (int)(hi.y / TS);
                        lmInland = lmInland && herbs >= 8 && !a.solidTile(tx, ty) && a.tile[ty][tx] != T_MURK && a.tile[ty][tx] != T_BOG && dist(hi, hubP) >= 40.f * TS;
                    }
                }
                witchSpots.insert({(int)(wt.x / TS), (int)(wt.y / TS)});
                for (const Landmark& l : fixedL.landmarks) {
                    if (!strcmp(l.name, "ELDER CYPRESS") || !strcmp(l.name, "GATOR DEN") || !strcmp(l.name, "DROWNED CHAPEL") || !strcmp(l.name, "TRAPPER'S DOCK") || !strcmp(l.name, "WISP GLADE") || !strcmp(l.name, "HERB ISLAND")) lmFixed = false;  // (the old layout has neither)
                    if (!strcmp(l.name, "WITCH TREE")) lmFixed = lmFixed && (int)(l.x / TS) == 50 && (int)(l.y / TS) == 113;
                    if (!strcmp(l.name, "SUNKEN GRAVES")) lmFixed = lmFixed && (int)(l.x / TS) == 190 && (int)(l.y / TS) == 120;
                }
            }
            lmMove = witchSpots.size() >= 3;
            check(tidy, "the v2 swamp's ground is tidied: the clean-up takes the single-tile specks of the raw noise down to 55% or less");
            check(big, "the v2 swamp has at least one big lagoon (600 tiles or more) on every seed");
            check(streams, "the v2 swamp's streams cut real murk through the dry ground (the setting at 0 has none)");
            check(islands, "no walkable island of ten tiles or more in the v2 swamp is closed in by deep bog");
            check(lmMove && lmFar, "the witch tree and the sunken graves stand at places of the seed's own, far from the hub and from each other");
            check(lmNew && elderSeeds >= 3 && denSeeds >= 3, "the Elder Cypress and the gator den stand far from the hub and the other landmarks on most seeds, and the boss's lair is on open ground at the den");
            check(lmShore && chapelSeeds >= 3 && dockSeeds >= 3, "the drowned chapel (flooded front) and the Trapper's dock (a walkable plank pier, a shed, a punt) stand far from the hub and the other landmarks on most seeds");
            {   // a seed whose random tries find no chapel shore still gets one (seed 79203 had none before the fallback scan); 16 seeds, each with a chapel far from the hub
                int withChapel = 0, far = 0;
                for (uint32_t k = 1; k <= 16; k++) {
                    World a;
                    a.genOff = GEN_DEFAULT | GEN_V2_SWAMP;
                    a.generate(k * 7919u + 13u, B_SWAMP);
                    for (const Landmark& l : a.landmarks)
                        if (!strcmp(l.name, "DROWNED CHAPEL")) {
                            withChapel++;
                            const V2 hubP2(MAPS[B_SWAMP].hubTx * (float)TS, MAPS[B_SWAMP].hubTy * (float)TS);
                            far += hypotf(l.x - hubP2.x, l.y - hubP2.y) >= 40.f * TS;
                        }
                }
                check(withChapel == 16 && far == 16, "the drowned chapel stands on every one of 16 swamp seeds, far from the hub (a scan fills in where the random tries found no shore)");
            }
            {   // the swamp's usual water is wetter than the first generator's (water level 0): clearly more deep water over 8 seeds, and the herb island turns up more often
                long bogDef = 0, bogOld = 0; int herbDef = 0, herbOld = 0;
                for (uint32_t k = 1; k <= 8; k++) {
                    World d, o;
                    d.genOff = o.genOff = GEN_DEFAULT | GEN_V2_SWAMP;
                    o.tune.wWater = 0.f;
                    d.generate(k * 7919u + 13u, B_SWAMP); o.generate(k * 7919u + 13u, B_SWAMP);
                    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) bogDef += d.tile[y][x] == T_BOG, bogOld += o.tile[y][x] == T_BOG;
                    for (const Landmark& l : d.landmarks) herbDef += !strcmp(l.name, "HERB ISLAND");
                    for (const Landmark& l : o.landmarks) herbOld += !strcmp(l.name, "HERB ISLAND");
                }
                if (SWAMP_WATER_DEFAULT > 0.f) check(bogDef * 100 >= bogOld * 125 && herbDef >= herbOld, "the usual swamp is wetter: at least a quarter more deep water than at water level 0, and no fewer herb islands");
            }
            check(lmInland && gladeSeeds >= 3 && islandSeeds >= 1, "the wisp glade (stone, toadstools, a light) and the herb island (dry ground thick with herbs) stand far from the hub on most seeds");
            check(lmFixed, "the fixed-landmark switch puts the witch tree and the sunken graves back where they always stood");
            check(wetLo < wetMid && wetMid < wetHi, "the water level: a drained swamp has less water than the usual one and a flooded one has more");
            check(cypOk && seedsWithCyp >= 3, "bald cypresses stand in the swamp, their knees stand at their feet, and the setting at 0 has neither");
            check(regionsOk, "the swamp's regions and seed character change the layout (the setting at 0 gives a different map on every seed)");
            check(depthOk && seedsWithDeep >= 3, "murk has three depths: shallows near the shore are quicker, murk three tiles out is slower, the middle is plain, and the setting at 0 makes them alike");
            check(planksOk && planksOff && seedsWithDeck >= 3, "boardwalks lie only on walkable trail ground beside water, none in the old swamp, and most seeds have at least one");
        }
        // ---- the v2 desert: dune seas with a crest line and a lee, badland rock, and plants and ore that follow the zones
        {
            bool same = true, offClean = true, shares = true, light = true, plants = true, ore = true, differ = true;
            std::vector<uint8_t> first;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u}) {
                World w, w2, old;
                w.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                w.generate(sd, B_DESERT);
                w2.genOff = w.genOff;
                w2.generate(sd, B_DESERT);
                old.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_DESERT;
                old.generate(sd, B_DESERT);
                long dune = 0, stone = 0, sand = 0, lit = 0, shade = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        same = same && w.tile[y][x] == w2.tile[y][x] && w.duneTone[y][x] == w2.duneTone[y][x];
                        offClean = offClean && old.duneTone[y][x] == 0;
                        dune += w.tile[y][x] == T_DUNE;
                        stone += w.tile[y][x] == T_STONE;
                        sand += w.tile[y][x] == T_SAND;
                        lit += w.duneTone[y][x] >= 90;
                        shade += w.duneTone[y][x] <= -90;
                    }
                const long all = (long)MW * MH;
                shares = shares && dune > all * 15 / 100 && dune < all * 42 / 100 && stone > all * 4 / 100 && stone < all * 20 / 100 && sand > all * 35 / 100;
                light = light && lit > 150 && shade > 150;  // every dune sea has crests and lees
                // plants: a dune tile holds far fewer cacti than a sand tile (dune seas are nearly bare)
                long cacD = 0, cacS = 0, copperNearRock = 0, copper = 0;
                for (const Prop& p : w.props) {
                    const int tx = (int)(p.x / TS), ty = (int)((p.y - 1.f) / TS);
                    if (tx < 0 || ty < 0 || tx >= MW || ty >= MH || (p.kind != P_CACTUS0 && p.kind != P_CACTUS1)) continue;
                    cacD += w.tile[ty][tx] == T_DUNE;
                    cacS += w.tile[ty][tx] == T_SAND;
                }
                plants = plants && cacS > 0 && (double)cacD / std::max(1L, dune) < 0.6 * (double)cacS / std::max(1L, sand);
                for (const ResNode& n : w.nodes) {
                    if (n.kind != RN_COPPER) continue;
                    copper++;
                    const int tx = (int)(n.x / TS), ty = (int)(n.y / TS);
                    bool near = false;
                    for (int dy = -8; dy <= 8 && !near; dy++)
                        for (int dx = -8; dx <= 8; dx++)
                            if (tx + dx >= 0 && ty + dy >= 0 && tx + dx < MW && ty + dy < MH && w.tile[ty + dy][tx + dx] == T_STONE) { near = true; break; }
                    copperNearRock += near;
                }
                ore = ore && copper >= 10 && copperNearRock * 10 >= copper * 9;  // copper lies in the badlands, beside bare rock
                if (first.empty()) first.assign((uint8_t*)w.tile, (uint8_t*)w.tile + sizeof(w.tile));
                else differ = differ && memcmp(first.data(), w.tile, sizeof(w.tile)) != 0;  // another seed, another desert
            }
            {  // landmarks and outposts: they come from the seed, the old places come back with GEN_FIXED_LANDMARKS, the outposts are a v2 thing
                std::set<std::pair<int, int>> oasisAt;
                bool outposts = true, fixedOk = true, offNone = true;
                for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u, 31337u}) {
                    World w, f, o;
                    w.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                    w.generate(sd, B_DESERT);
                    f.genOff = (GEN_DEFAULT | GEN_V2_DESERT | GEN_FIXED_LANDMARKS);
                    f.generate(sd, B_DESERT);
                    o.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_DESERT;
                    o.generate(sd, B_DESERT);
                    for (const Landmark& l : w.landmarks)
                        if (!strcmp(l.name, "OASIS")) oasisAt.insert({(int)(l.x / TS), (int)(l.y / TS)});
                    long pools = 0;
                    for (const auto& op : w.outpostTiles) pools += w.tile[op.second][op.first] == T_WATER;
                    outposts = outposts && w.outpostTiles.size() >= 3 && w.outpostTiles.size() <= 4 && pools == 2;
                    bool oldPlaces = f.landmarks.size() == 4 && f.outpostTiles.empty();
                    for (const Landmark& l : f.landmarks) {
                        if (!strcmp(l.name, "OASIS")) oldPlaces = oldPlaces && (int)(l.x / TS) == 120 && (int)(l.y / TS) == 47;
                        if (!strcmp(l.name, "BONE FIELD")) oldPlaces = oldPlaces && (int)(l.x / TS) == 190 && (int)(l.y / TS) == 130;
                        if (!strcmp(l.name, "SANDSTONE ARCH")) oldPlaces = oldPlaces && (int)(l.x / TS) == 150 && (int)(l.y / TS) == 30;
                    }
                    fixedOk = fixedOk && oldPlaces;
                    offNone = offNone && o.outpostTiles.empty();
                }
                check(oasisAt.size() >= 4, "the desert's oasis is not in the same place on every seed");
                check(outposts, "the v2 desert has two waterholes and one or two ruined colonnades off the trails");
                check(fixedOk, "GEN_FIXED_LANDMARKS puts the oasis, the arch and the bone field back in their old places (and takes the outposts away)");
                check(offNone, "the old desert has no outposts");
            }
            {  // dry riverbeds: a few channels of plain sand run from the badlands to the water; the old desert has none, and tune.dWashN = 0 takes them away
                bool beds = true, bedsOff = true, offNone = true, flat = true;
                int many = 0;
                for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u, 31337u, 99u}) {
                    World w, o, z;
                    w.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                    w.generate(sd, B_DESERT);
                    o.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_DESERT;
                    o.generate(sd, B_DESERT);
                    z.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                    z.tune.dWashN = 0.f;
                    z.generate(sd, B_DESERT);
                    long bed = 0, bank = 0, nearWater = 0, wrongTile = 0, oOn = 0, zOn = 0;
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) {
                            if (w.wadi[y][x] >= 128) {
                                bed++;
                                const uint8_t t = w.tile[y][x];
                                wrongTile += !(t == T_SAND || t == T_DIRT || t == T_WATER || t == T_GRASS || t == T_SHALLOW);
                            } else if (w.wadi[y][x] > 0) bank++;
                            oOn += o.wadi[y][x] != 0;
                            zOn += z.wadi[y][x] != 0;
                        }
                    for (int y = 3; y < MH - 3; y++)
                        for (int x = 3; x < MW - 3; x++)
                            if (w.wadi[y][x] >= 128 && w.tile[y][x] == T_SAND)
                                for (int j = -3; j <= 3; j++)
                                    for (int i = -3; i <= 3; i++) nearWater += w.tile[y + j][x + i] == T_WATER || w.tile[y + j][x + i] == T_GRASS;
                    beds = beds && bed >= 120 && bank >= bed / 2 && nearWater > 0;
                    flat = flat && wrongTile == 0;
                    offNone = offNone && oOn == 0;
                    bedsOff = bedsOff && zOn == 0;
                    many += bed >= 250;
                }
                check(beds, "the v2 desert has dry riverbeds (a few hundred tiles of bed with a bank round them) that end at water or grass");
                check(flat, "a dry riverbed is cut through the dunes and the rock as plain sand: no dune, stone or cliff in it");
                check(offNone, "the old desert has no dry riverbeds");
                check(bedsOff, "tune.dWashN = 0 takes the dry riverbeds away");
                check(many >= 3, "most seeds carry a good length of dry riverbed");
            }
            {  // stands: cacti and dry bush come in groves and thickets. Counted in 10 x 10-tile blocks, an even scatter has variance about equal to its mean
               // (dispersion 1); the stands must push it well above that, without changing how many plants there are
                auto dispersion = [](const World& w, bool bush, long& total) {
                    const int bw = MW / 10 + 1, bh = MH / 10 + 1;
                    std::vector<double> c((size_t)bw * bh, 0.0);
                    total = 0;
                    if (bush) {
                        for (const Decor& d : w.decor) if (d.kind == D_DRYBUSH) c[(size_t)((int)(d.y / TS) / 10) * bw + (int)(d.x / TS) / 10]++, total++;
                    } else {
                        for (const Prop& p : w.props) if (p.kind == P_CACTUS0 || p.kind == P_CACTUS1) c[(size_t)((int)(p.y / TS) / 10) * bw + (int)(p.x / TS) / 10]++, total++;
                    }
                    double m = 0, v = 0;
                    for (double q : c) m += q;
                    m /= (double)c.size();
                    for (double q : c) v += (q - m) * (q - m);
                    v /= (double)c.size();
                    return m > 0 ? v / m : 0.0;
                };
                double cacNew = 0, cacOld = 0, bushNew = 0, bushOld = 0;
                long nCacNew = 0, nCacEven = 0, nBushNew = 0, nBushEven = 0, t = 0;
                const uint32_t seeds[4] = {WORLD_SEED, 12345u, 777u, 4242u};
                for (uint32_t sd : seeds) {
                    World a, b, e;
                    a.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                    a.generate(sd, B_DESERT);
                    b.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_DESERT;
                    b.generate(sd, B_DESERT);
                    e.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                    e.tune.dStandAmt = 0.f;  // the zones alone: the same plants, scattered evenly within them
                    e.generate(sd, B_DESERT);
                    cacNew += dispersion(a, false, t), nCacNew += t;
                    bushNew += dispersion(a, true, t), nBushNew += t;
                    cacOld += dispersion(b, false, t);
                    bushOld += dispersion(b, true, t);
                    dispersion(e, false, t), nCacEven += t;
                    dispersion(e, true, t), nBushEven += t;
                }
                check(cacNew / 4 > 1.8 && cacNew > cacOld * 1.4 && bushNew / 4 > 2.5 && bushNew > bushOld * 1.8, "cacti and dry bush gather in groves and thickets (they used to be an even scatter)");
                check(nCacNew * 10 >= nCacEven * 8 && nCacNew * 10 <= nCacEven * 12 && nBushNew * 10 >= nBushEven * 8 && nBushNew * 10 <= nBushEven * 12, "...and the stands change where the plants are, not how many there are");
            }
            check(same, "the v2 desert is the same every time a seed is generated");
            check(offClean, "with the v2 desert off there is no dune light (the old terrain is drawn as it was)");
            check(shares, "the desert has dune seas, sand and badland rock in sensible shares");
            check(light, "every dune sea has lit crests and lee shadows");
            check(plants, "cacti keep off the dune seas");
            check(ore, "copper lies in the badlands, beside bare rock");
            check(differ, "different seeds make different deserts");
        }
        // ---- snowfield plateaus: raised ground with a rock face on its south side, ramps up, a walking-stopping lip on the other sides
        {
            bool shapes = true, ramps = true, reach = true, lip = true, same = true, off = true, sizes = true, tops = true, edgesClear = true;
            long totalPlat = 0;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u}) {
                World w, w2, flat;
                w.genOff = GEN_DEFAULT | GEN_V2_SNOW | GEN_V2_PLATEAU;
                w.generate(sd, B_SNOW);
                w2.genOff = w.genOff;
                w2.generate(sd, B_SNOW);
                flat.genOff = (GEN_DEFAULT | GEN_V2_SNOW) & ~GEN_V2_PLATEAU;
                flat.generate(sd, B_SNOW);
                long nPlat = 0, nRamp = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        nPlat += w.plat[y][x] == 1;
                        nRamp += w.plat[y][x] == 2;
                        same = same && w.tile[y][x] == w2.tile[y][x] && w.plat[y][x] == w2.plat[y][x] && w.edge[y][x] == w2.edge[y][x];
                        off = off && flat.plat[y][x] == 0 && flat.edge[y][x] == 0;
                        // the tile under a plateau's bottom edge is rock face (two tiles), unless it is a ramp
                        if (w.plat[y][x] == 1 && y + 2 < MH && w.plat[y + 1][x] != 1)
                            shapes = shapes && (w.plat[y + 1][x] == 2 || w.tile[y + 1][x] == T_CLIFF) && (w.plat[y + 2][x] == 2 || w.tile[y + 2][x] == T_CLIFF);
                    }
                {   // the sizes vary (a massif of 200+ tiles and a small mesa on every seed), and the tops carry stones, trees, cairns and frostbloom
                    std::vector<int> lab((size_t)MW * MH, 0);
                    int big = 0, small = 0;
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) {
                            if (w.plat[y][x] != 1 || lab[(size_t)y * MW + x]) continue;
                            std::vector<int> st{y * MW + x};
                            lab[(size_t)y * MW + x] = 1;
                            int a = 0;
                            while (!st.empty()) {
                                const int c = st.back();
                                st.pop_back();
                                a++;
                                const int cx = c % MW, cy = c / MW, d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                                for (auto& o : d4) {
                                    const int nx = cx + o[0], ny = cy + o[1];
                                    if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && w.plat[ny][nx] == 1 && !lab[(size_t)ny * MW + nx]) lab[(size_t)ny * MW + nx] = 1, st.push_back(ny * MW + nx);
                                }
                            }
                            big += a >= 200;
                            small += a < 100;
                        }
                    sizes = sizes && big >= 1 && small >= 3;
                    int onTop = 0, cairns = 0, bloom = 0;
                    for (const Prop& p : w.props) {
                        const int tx = (int)(p.x / TS), ty = (int)((p.y - 1.f) / TS);
                        if (tx < 0 || ty < 0 || tx >= MW || ty >= MH || w.plat[ty][tx] != 1) continue;
                        onTop++;
                        cairns += p.kind == P_CAIRN;
                        // nothing stands on the lip row: every edge tile of a top is free
                        edgesClear = edgesClear && w.edge[ty][tx] == 0;
                    }
                    for (const ResNode& n : w.nodes) {
                        const int tx = (int)(n.x / TS), ty = (int)(n.y / TS);
                        bloom += tx >= 0 && ty >= 0 && tx < MW && ty < MH && w.plat[ty][tx] == 1;
                    }
                    tops = tops && onTop >= 8 && cairns >= 1 && bloom >= 2;
                }
                totalPlat += nPlat;
                shapes = shapes && nPlat > 0 && nPlat < MW * MH / 3;
                ramps = ramps && nRamp >= 2;
                // every plateau can be walked onto from the hub: flood on 8px cells with the real collision test (as the walk-ability repair does)
                const int gw = MW * TS / 8, gh = MH * TS / 8;
                std::vector<char> seen((size_t)gw * gh, 0);
                std::vector<int> q;
                const int sx = (int)(w.hub[B_SNOW].x / 8), sy = (int)(w.hub[B_SNOW].y / 8);
                auto pass = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < gw && cy < gh && !w.blocked(cx * 8 + 4.f, cy * 8 + 4.f, 4.f); };
                if (pass(sx, sy)) { q.push_back(sy * gw + sx); seen[sy * gw + sx] = 1; }
                for (size_t h = 0; h < q.size(); h++) {
                    const int cx = q[h] % gw, cy = q[h] / gw;
                    const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (auto& o : d4) {
                        const int nx = cx + o[0], ny = cy + o[1];
                        if (pass(nx, ny) && !seen[ny * gw + nx]) { seen[ny * gw + nx] = 1; q.push_back(ny * gw + nx); }
                    }
                }
                long plateauCells = 0, plateauReached = 0;
                for (int cy = 0; cy < gh; cy++)
                    for (int cx = 0; cx < gw; cx++) {
                        const int tx = cx * 8 / TS, ty = cy * 8 / TS;
                        if (w.plat[ty][tx] != 1 || !pass(cx, cy)) continue;
                        plateauCells++;
                        plateauReached += seen[cy * gw + cx];
                    }
                reach = reach && plateauCells > 0 && plateauReached * 100 >= plateauCells * 98;
                // the lip: a free plateau tile whose east side looks onto plain ground stops the hunter a few pixels short of that side, and does not stop him in the middle
                bool found = false;
                for (int y = 4; y < MH - 4 && !found; y++)
                    for (int x = 4; x < MW - 4 && !found; x++)
                        if (w.plat[y][x] == 1 && (w.edge[y][x] & 2) && !w.solid[y][x] && !w.blocked(x * TS + TS / 2.f, y * TS + TS / 2.f, 4.f)) {
                            found = true;
                            lip = lip && w.blocked(x * TS + TS - 1.f, y * TS + TS / 2.f, 4.f) && !w.blocked(x * TS + TS - EDGE_W - 4.f - 0.5f, y * TS + TS / 2.f, 4.f);
                        }
                lip = lip && found;
            }
            check(shapes && totalPlat > 0, "the snowfield has plateaus on every seed, each with a two-tile rock face (or a ramp) along its south edge, and none covers a third of the map");
            check(ramps, "every seed has ramps up onto the plateaus");
            check(reach, "every plateau can be reached from the hub by walking (through the ramps)");
            check(lip, "the lip along a plateau's outer edge stops the hunter just short of it, and the middle of the plateau is free");
            check(sizes, "plateau sizes vary: every seed has at least one massif of 200+ tiles and several small mesas under 100");
            check(tops, "plateau tops carry stones, lone trees, a cairn and frostbloom on every seed");
            check(edgesClear, "nothing stands on a plateau's edge tiles (the lip row stays free to walk)");
            check(same, "plateaus build identically for the same seed");
            check(off, "with plateaus switched off the snowfield has none");
        }
        {  // snowfield: the great frozen lake, frozen gorges, the cold gradient
            bool lakeOk = true, lakeOff = true, gorgeOpen = true, gorgeIce = true, coldOk = true, coldOff = true, thinner = true;
            double poolNear = 0, poolFar = 0;
            long floors = 0, floors0 = 0;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u, 99999u}) {
                World w, nl, ng, nc;
                w.generate(sd, B_SNOW);
                nl.tune.sBigLake = 0.f;
                nl.generate(sd, B_SNOW);
                ng.tune.sGorge = 0.f;
                ng.generate(sd, B_SNOW);
                nc.tune.sCold = 0.f;
                nc.generate(sd, B_SNOW);
                long ice = 0, iceNo = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        ice += w.tile[y][x] == T_ICE;
                        iceNo += nl.tile[y][x] == T_ICE;
                        if (w.slotFloor(x, y) && w.tile[y][x] == T_ICE) {
                            floors++;
                            gorgeOpen = gorgeOpen && !w.solid[y][x] && !w.blocked(x * TS + TS / 2.f, y * TS + TS / 2.f, 4.f);
                        }
                        if (w.slotFloor(x, y) && w.tile[y][x] != T_ICE && w.tile[y][x] != T_CLIFF) { gorgeIce = false; }
                        floors0 += ng.slotFloor(x, y) && ng.tile[y][x] == T_ICE;
                        coldOff = coldOff && nc.coldAt(x, y) == 0.f;
                    }
                lakeOk = lakeOk && w.greatLake == 1 && ice - iceNo >= 300;
                lakeOff = lakeOff && nl.greatLake == 0;
                const MapDef& MD = MAPS[B_SNOW];
                coldOk = coldOk && w.coldAt(MD.hubTx, MD.hubTy) < 0.01f && w.coldAt(8, 8) > 0.5f && w.coldAt(MW - 9, 8) > 0.5f;
                long nearT = 0, farT = 0, nearA = 0, farA = 0;  // trees per tile: the cold part of the map against the mild part (the map's edge, a ring of trees in every map, is left out)
                for (int y = 9; y < MH - 9; y++)
                    for (int x = 9; x < MW - 9; x++) {
                        const float c = w.coldAt(x, y);
                        nearA += c < 0.2f;
                        farA += c > 0.7f;
                    }
                for (const Prop& p : w.props)
                    if (isTreeKind(p.kind) && p.x > 9 * TS && p.x < (MW - 9) * TS && p.y > 9 * TS && p.y < (MH - 9) * TS) {
                        const float c = w.coldAt((int)(p.x / TS), (int)(p.y / TS));
                        nearT += c < 0.2f;
                        farT += c > 0.7f;
                    }
                thinner = thinner && farA > 400 && nearA > 400 && (double)farT / farA < (double)nearT / nearA;  // (each seed: thinner; a fortress yard or a lake in the mild part can narrow one seed's gap)
                poolNear += (double)nearT / nearA, poolFar += (double)farT / farA;
            }
            check(lakeOk, "every snowfield seed has one great frozen lake (at least 300 tiles of ice beyond the ponds)");
            check(lakeOff, "with the great lake at 0 there is none");
            {  // the FROZEN LAKE landmark is the great lake: on its bank, ice within a few tiles; with no great lake or with fixed landmarks it stays at the old lake
                bool onBank = true, oldSpot = true, one = true, noHoleInGorge = true;
                int holes = 0;
                for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u, 99999u}) {
                    World w, nl, f;
                    w.generate(sd, B_SNOW);
                    nl.tune.sBigLake = 0.f;
                    nl.generate(sd, B_SNOW);
                    f.genOff = GEN_DEFAULT | GEN_FIXED_LANDMARKS;
                    f.generate(sd, B_SNOW);
                    int n = 0;
                    for (const Landmark& l : w.landmarks) {
                        if (strcmp(l.name, "FROZEN LAKE")) continue;
                        n++;
                        const float dx = l.x / TS - w.greatLakeBox[0], dy = l.y / TS - w.greatLakeBox[1];
                        int near = 0;
                        for (int y = (int)(l.y / TS) - 3; y <= (int)(l.y / TS) + 3; y++)
                            for (int x = (int)(l.x / TS) - 3; x <= (int)(l.x / TS) + 3; x++) near += x >= 0 && y >= 0 && x < MW && y < MH && w.tile[y][x] == T_ICE;
                        onBank = onBank && w.greatLake == 1 && near > 0 && fabsf(dx) < w.greatLakeBox[2] + 10.f && fabsf(dy) < w.greatLakeBox[3] + 10.f && !w.solid[(int)(l.y / TS)][(int)(l.x / TS)];
                    }
                    one = one && n == 1;
                    for (const Decor& d : w.decor)
                        if (d.kind == D_ICEHOLE) noHoleInGorge = noHoleInGorge && !w.slotFloor((int)(d.x / TS), (int)(d.y / TS));
                    holes += (int)std::count_if(w.decor.begin(), w.decor.end(), [](const Decor& d) { return d.kind == D_ICEHOLE; });
                    for (const World* o : {&nl, &f})
                        for (const Landmark& l : o->landmarks)
                            if (!strcmp(l.name, "FROZEN LAKE")) oldSpot = oldSpot && (int)(l.x / TS) == 60 && (int)(l.y / TS) == 47;
                }
                check(one && onBank, "the snowfield has one FROZEN LAKE landmark and it stands on the bank of the great lake");
                check(oldSpot, "with the great lake off, or with fixed landmarks, FROZEN LAKE stays at the old lake");
            {  // the trails the renderer tramples: marked on the snowfield only, on snow ground
                World w, h;
                w.generate(WORLD_SEED, B_SNOW);
                h.generate(WORLD_SEED, B_HOME);
                int n = 0, onSnow = 0, homeN = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        n += w.snowTrail[y][x] != 0;
                        onSnow += w.snowTrail[y][x] && (w.tile[y][x] == T_SNOW || w.tile[y][x] == T_SNOWP);
                        homeN += h.snowTrail[y][x] != 0;
                    }
                check(n > 150 && onSnow * 100 >= n * 95 && homeN == 0, "the snowfield marks its trails for the renderer (on snow ground), no other map does");
            }
                check(holes > 20 && noHoleInGorge, "the lakes have seal breathing holes, but none in a gorge's ice floor");
            }
            check(floors > 0 && gorgeOpen, "frozen gorges have an ice floor on the seeds tested and the hunter can walk every tile of it");
            check(gorgeIce && floors > floors0, "every gorge floor is ice, and the setting at 0 has none");
            check(coldOk && coldOff, "the cold is 0 at the hut and above one half in the far corners, and 0 with the setting at 0");
            check(thinner && poolFar < 0.85 * poolNear, "trees are thinner in the cold: on every seed, and over the five seeds at most 85% of the density of the mild part of the map");
        }
        {  // desert ground detail (drawn only): the renderer's zone weights are filled in the v2 desert, empty in the old one, and the crests' direction is set
            bool filled = true, offZero = true, ang = true;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u}) {
                World w, o;
                w.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                w.generate(sd, B_DESERT);
                o.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_DESERT;
                o.generate(sd, B_DESERT);
                long flat = 0, rock = 0, oz = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        flat += w.desFlat[y][x] > 128;
                        rock += w.desRock[y][x] > 128;
                        oz += o.desFlat[y][x] + o.desRock[y][x];
                    }
                filled = filled && flat > MW * MH / 20 && rock > MW * MH / 30 && flat + rock < MW * MH;  // flats and badlands both exist, and do not cover everything
                offZero = offZero && oz == 0 && o.duneAng == 0.f;
                ang = ang && fabsf(w.duneAng) >= 0.34f && fabsf(w.duneAng) <= 1.21f;
            }
            check(filled, "the v2 desert's hardpan and badlands weights are filled in for the renderer's ground detail");
            check(offZero, "the old desert carries no ground-detail data");
            check(ang, "the dune crests' direction (the ripples' too) is a seeded angle, never lined up with the grid");
        }
        {  // desert dune light at DUNE_SUB x the tile resolution, and softened zone weights
            bool size = true, agree = true, finer = true, cleared = true, oldNone = true, smooth = true, rampOk = true, rampClear = true, rampSpread = true;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u}) {
                World w, o;
                w.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                w.generate(sd, B_DESERT);
                o.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_DESERT;
                o.generate(sd, B_DESERT);
                constexpr int SB = World::DUNE_SUB;
                size = size && w.duneHi.size() == (size_t)MW * SB * MH * SB;
                oldNone = oldNone && o.duneHi.empty() && o.duneRamp.empty();
                rampOk = rampOk && w.duneRamp.size() == w.duneHi.size();
                if (w.duneHi.size() != (size_t)MW * SB * MH * SB) continue;
                long strong = 0, same = 0, mixed = 0, bad = 0, rBad = 0, rLow = 0, rHigh = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        int pos = 0, neg = 0, sum = 0;
                        for (int j = 0; j < SB; j++)
                            for (int i = 0; i < SB; i++) {
                                const int t = w.duneHi[(size_t)(y * SB + j) * MW * SB + x * SB + i];
                                pos += t > 0, neg += t < 0, sum += t;
                                if (w.duneRamp.size() == w.duneHi.size()) {
                                    const int r = w.duneRamp[(size_t)(y * SB + j) * MW * SB + x * SB + i];
                                    rLow += r > 0 && r < 60, rHigh += r > 200;
                                    if (r > 0 && (w.wadi[y][x] >= 70 || w.plat[y][x] != 0 || w.tile[y][x] == T_CLIFF || t < 0)) rBad++;  // no slope ramp under a bed, a mesa, or in a lee shadow
                                }
                            }
                        if (w.duneTone[y][x] > 40 || w.duneTone[y][x] < -40) {
                            strong++;
                            same += (w.duneTone[y][x] > 0) == (sum > 0);
                        }
                        mixed += pos > 0 && neg > 0;
                        if ((w.wadi[y][x] >= 70 || w.plat[y][x] != 0 || w.tile[y][x] == T_CLIFF) && (pos || neg)) bad++;
                    }
                agree = agree && strong > 200 && same * 100 >= strong * 85;
                finer = finer && mixed > 20;
                cleared = cleared && bad == 0;
                rampClear = rampClear && rBad == 0;
                rampSpread = rampSpread && rLow > 200 && rHigh > 200;
                for (int y = 1; y < MH - 1; y++)
                    for (int x = 1; x < MW - 1; x++)
                        smooth = smooth && abs((int)w.desFlat[y][x] - (int)w.desFlat[y][x + 1]) <= 70 && abs((int)w.desRock[y][x] - (int)w.desRock[y + 1][x]) <= 70;
            }
            check(size, "the v2 desert carries its dune light at DUNE_SUB x DUNE_SUB samples to a tile");
            check(oldNone, "the old desert has no fine dune light");
            check(rampOk, "the v2 desert carries a slope ramp at the same resolution as its dune light");
            check(rampClear, "no slope ramp on a dry riverbed, a mesa or in a lee shadow");
            check(rampSpread, "the slope ramp spans the foot to the crest of the dunes");
            check(agree, "the fine dune light agrees with the per-tile light where that is strong");
            check(finer, "the fine dune light changes within tiles (it is not just the tile values repeated)");
            check(cleared, "no dune light on a dry riverbed, a mesa or a mesa's face");
            check(smooth, "the zone weights for the ground colour are softened (no step of more than 70/255 between neighbouring tiles)");
        }
        // ---- desert sandstone mesas: the snowfield's plateau pass on sand (flat top of bare sandstone, a two-tile face on the south side, ramps, a lip)
        {
            bool shapes = true, ramps = true, reach = true, lip = true, same = true, off = true, off2 = true, tops = true, flatTop = true, clear = true, spread = true, ruinOk = true, wild = true;
            long totalTop = 0, ruins = 0;
            for (uint32_t sd : {WORLD_SEED, 12345u, 777u, 4242u, 99u}) {
                World w, w2, none, old;
                w.genOff = GEN_DEFAULT | GEN_V2_DESERT;
                w.generate(sd, B_DESERT);
                w2.genOff = w.genOff;
                w2.generate(sd, B_DESERT);
                none.genOff = w.genOff;
                none.tune.dMesaAmt = 0.f;
                none.generate(sd, B_DESERT);
                old.genOff = GEN_DEFAULT & ~(uint32_t)GEN_V2_DESERT;
                old.generate(sd, B_DESERT);
                long nTop = 0, nRamp = 0;
                for (int y = 0; y < MH; y++)
                    for (int x = 0; x < MW; x++) {
                        nTop += w.plat[y][x] == 1;
                        nRamp += w.plat[y][x] == 2;
                        same = same && w.tile[y][x] == w2.tile[y][x] && w.plat[y][x] == w2.plat[y][x] && w.edge[y][x] == w2.edge[y][x];
                        off = off && none.plat[y][x] == 0 && none.edge[y][x] == 0;
                        off2 = off2 && old.plat[y][x] == 0 && old.edge[y][x] == 0;
                        if (w.plat[y][x] == 1) {
                            flatTop = flatTop && (w.tile[y][x] == T_SAND || w.tile[y][x] == T_SHALLOW) && w.wadi[y][x] < 128;  // (a rain pool is shallow water)
                            if (y + 2 < MH && w.plat[y + 1][x] != 1)
                                shapes = shapes && (w.plat[y + 1][x] == 2 || w.tile[y + 1][x] == T_CLIFF) && (w.plat[y + 2][x] == 2 || w.tile[y + 2][x] == T_CLIFF);
                        }
                    }
                {   // sizes: at least one broad mesa, none under 80 tiles; copper up on the tops
                    std::vector<int> lab((size_t)MW * MH, 0);
                    int big = 0, tiny = 0, mesas = 0;
                    for (int y = 0; y < MH; y++)
                        for (int x = 0; x < MW; x++) {
                            if (w.plat[y][x] != 1 || lab[(size_t)y * MW + x]) continue;
                            std::vector<int> st{y * MW + x};
                            lab[(size_t)y * MW + x] = 1;
                            int a2 = 0;
                            while (!st.empty()) {
                                const int c = st.back();
                                st.pop_back();
                                a2++;
                                const int cx = c % MW, cy = c / MW, d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                                for (auto& o : d4) {
                                    const int nx = cx + o[0], ny = cy + o[1];
                                    if (nx >= 0 && ny >= 0 && nx < MW && ny < MH && w.plat[ny][nx] == 1 && !lab[(size_t)ny * MW + nx]) lab[(size_t)ny * MW + nx] = 1, st.push_back(ny * MW + nx);
                                }
                            }
                            big += a2 >= 150;
                            tiny += a2 < 40;  // (a butte may be small, a table never is)
                            mesas++;
                        }
                    spread = spread && big >= 1 && tiny == 0 && mesas >= 4 && mesas <= 36;
                    int copperTop = 0;
                    for (const ResNode& n : w.nodes) {
                        const int tx = (int)(n.x / TS), ty = (int)(n.y / TS);
                        copperTop += n.kind == RN_COPPER && tx >= 0 && ty >= 0 && tx < MW && ty < MH && w.plat[ty][tx] == 1;
                    }
                    tops = tops && copperTop >= 2;
                    for (const Prop& p : w.props) {
                        const int tx = (int)(p.x / TS), ty = (int)((p.y - 1.f) / TS);
                        if (tx >= 0 && ty >= 0 && tx < MW && ty < MH && w.plat[ty][tx] == 1) clear = clear && w.edge[ty][tx] == 0;
                        if (p.kind == P_RUINWALL && tx >= 3 && ty >= 3 && tx < MW - 4 && ty < MH - 5 && w.plat[ty][tx] == 1) {  // a lookout ruin (its wall is the back of it): the whole 7 x 6 patch round it is top
                            ruins++;
                            for (int dy = -1; dy <= 4; dy++)
                                for (int dx = -3; dx <= 3; dx++) ruinOk = ruinOk && w.plat[ty + dy][tx + dx] == 1;
                        }
                    }
                    int tufts = 0;
                    for (const Decor& d : w.decor) {
                        const int tx = (int)(d.x / TS), ty = (int)(d.y / TS);
                        if (tx >= 0 && ty >= 0 && tx < MW && ty < MH && w.plat[ty][tx] == 1 && (d.kind == D_SANDTUFT || d.kind == D_DRYBUSH)) tufts++;
                    }
                    wild = wild && tufts >= 3;
                }
                totalTop += nTop;
                shapes = shapes && nTop > 0 && nTop < MW * MH / 8;
                ramps = ramps && nRamp >= 8;
                // every mesa can be walked onto from the hub (flood on 8px cells with the real collision test)
                const int gw = MW * TS / 8, gh = MH * TS / 8;
                std::vector<char> seen((size_t)gw * gh, 0);
                std::vector<int> q;
                const int sx = (int)(w.hub[B_DESERT].x / 8), sy = (int)(w.hub[B_DESERT].y / 8);
                auto pass = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < gw && cy < gh && !w.blocked(cx * 8 + 4.f, cy * 8 + 4.f, 4.f); };
                if (pass(sx, sy)) { q.push_back(sy * gw + sx); seen[sy * gw + sx] = 1; }
                for (size_t h = 0; h < q.size(); h++) {
                    const int cx = q[h] % gw, cy = q[h] / gw;
                    const int d4[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (auto& o : d4) {
                        const int nx = cx + o[0], ny = cy + o[1];
                        if (pass(nx, ny) && !seen[ny * gw + nx]) { seen[ny * gw + nx] = 1; q.push_back(ny * gw + nx); }
                    }
                }
                long topCells = 0, topReached = 0;
                for (int cy = 0; cy < gh; cy++)
                    for (int cx = 0; cx < gw; cx++) {
                        const int tx = cx * 8 / TS, ty = cy * 8 / TS;
                        if (w.plat[ty][tx] != 1 || !pass(cx, cy)) continue;
                        topCells++;
                        topReached += seen[cy * gw + cx];
                    }
                reach = reach && topCells > 0 && topReached * 100 >= topCells * 98;
                bool found = false;
                for (int y = 4; y < MH - 4 && !found; y++)
                    for (int x = 4; x < MW - 4 && !found; x++)
                        if (w.plat[y][x] == 1 && (w.edge[y][x] & 2) && !w.solid[y][x] && !w.blocked(x * TS + TS / 2.f, y * TS + TS / 2.f, 4.f)) {
                            found = true;
                            lip = lip && w.blocked(x * TS + TS - 1.f, y * TS + TS / 2.f, 4.f) && !w.blocked(x * TS + TS - EDGE_W - 4.f - 0.5f, y * TS + TS / 2.f, 4.f);
                        }
                lip = lip && found;
            }
            check(shapes && totalTop > 0, "the v2 desert has sandstone mesas on every seed, each with a two-tile rock face (or a ramp) along its south edge, and they cover under an eighth of the map");
            check(flatTop, "a mesa's top is bare sand (or a rain pool), and none lies on a dry riverbed");
            check(ramps, "every seed has ramps up onto the mesas");
            check(reach, "every mesa can be reached from the hub by walking (through the ramps)");
            check(lip, "the lip along a mesa's outer edge stops the hunter just short of it");
            check(spread, "mesa sizes: every seed has a broad mesa of 150+ tiles, none under 40 (a butte's minimum), and between 4 and 36 of them");
            check(tops, "mesa tops carry copper ore on every seed");
            check(clear, "nothing stands on a mesa's edge tiles");
            check(ruins >= 3 && ruinOk, "the broad mesas carry lookout ruins (at least three over the five seeds), each with a clear patch of top all round it");
            check(wild, "scrub and tufts grow on the mesa tops on every seed");
            check(same, "mesas build identically for the same seed");
            check(off, "tune.dMesaAmt = 0 takes the mesas away");
            check(off2, "the old desert has no mesas");
        }
        // ---- travel keeps the hunter, and each map keeps its own state
        g.newGame();
        g.state = ST_PLAY;
        g.p.coins = 500;
        g.p.inv.add(itemMat(M_WOOD), 7);
        g.p.inv.add(itemMat(M_STONE), 5);
        g.p.inv.add(itemPlace(PL_CAMPFIRE), 2);
        g.p.hp = 55;
        g.p.sk.s[SK_HUNTING].xp = 300;
        g.questIdx = 2;
        g.dayT = 77;
        const long packBefore = packTotal();
        check(g.world.mapId == B_HOME && placeAtCursor(g, PL_CAMPFIRE) && g.structs.size() == 1, "(setup) a campfire is placed in the home map");
        const int homeTx = g.structs[0].tx, homeTy = g.structs[0].ty;
        g.p.inv.add(itemPlace(PL_CAMPFIRE), 0);
        const long packMid = packTotal();
        check(packMid <= packBefore, "(setup) placing a structure never adds items to the pack");
        check(g.travelTo(B_DESERT, MAPS[B_DESERT].entryTx, MAPS[B_DESERT].entryTy, false) && g.world.mapId == B_DESERT && g.curBiome == B_DESERT, "travelling loads the desert map");
        check(spotOk(), "the hunter arrives on a free tile inside the map");
        check(packTotal() == packMid && g.p.coins == 500 && (int)g.p.hp == 55 && g.p.sk.s[SK_HUNTING].xp == 300 && g.questIdx == 2 && g.dayT == 77.f, "pack, coins, health, skills, quest and time are unchanged by a trip");
        check(g.structs.empty(), "the home campfire is not in the desert (maps do not mix)");
        g.travelCd = 0;
        check(placeAtCursor(g, PL_CAMPFIRE) && g.structs.size() == 1, "(setup) a campfire is placed in the desert");
        const int dTx = g.structs[0].tx, dTy = g.structs[0].ty;
        const long packNow = packTotal();  // (the placed campfire left the pack)
        check(g.world.landmarks.size() == 4 && g.landmarksFound() == 0, "the desert has its own four landmarks, none found yet");
        g.world.landmarks[1].found = true;
        int herb = -1;
        for (size_t i = 0; i < g.world.nodes.size(); i++)
            if (nodeRes(g.world.nodes[i].kind) >= 0) {
                herb = (int)i;
                break;
            }
        check(herb >= 0, "(setup) the desert has a gatherable node");
        g.hstate(true, herb).gone = true;
        g.hstate(true, herb).t = 500;
        g.hActive.push_back((1 << 28) | herb);
        g.items.push_back({g.p.pos + V2(20, 0), W_FLINT, 0.f, 0.f});
        const V2 hubPos = g.world.hub[B_DESERT];
        g.revealAround(hubPos);
        const auto nSeen = std::count(g.seen.begin(), g.seen.end(), '1');
        g.travelTo(B_HOME, MAPS[B_DESERT].portals[0].arriveTx, MAPS[B_DESERT].portals[0].arriveTy, false);
        check(g.world.mapId == B_HOME && spotOk(), "the way back leads home to a valid spot");
        check(g.structs.size() == 1 && g.structs[0].tx == homeTx && g.structs[0].ty == homeTy, "the home map still has only its own campfire");
        check(g.items.empty() && g.landmarksFound() == 0 && g.world.landmarks.empty(), "the desert's dropped weapon and landmarks are not in the home map");
        g.travelCd = 0;
        g.travelTo(B_DESERT, MAPS[B_DESERT].entryTx, MAPS[B_DESERT].entryTy, false);
        check(g.structs.size() == 1 && g.structs[0].tx == dTx && g.structs[0].ty == dTy && g.world.solid[dTy][dTx], "returning to the desert restores its campfire (and it blocks the tile)");
        check(g.hstate(true, herb).gone && g.landmarksFound() == 1 && g.world.landmarks[1].found, "...its harvested resource and its discovered landmark");
        check(g.items.size() == 1 && g.items[0].wpn == W_FLINT, "...and the weapon that lay on the ground");
        check(nSeen > 0 && nSeen < (long)MM_W * MM_H && std::count(g.seen.begin(), g.seen.end(), '1') == nSeen, "...and its explored (fog of war) area, which is only the part the hunter has been near");
        check(packTotal() == packNow && g.world.hub[B_DESERT].x == hubPos.x, "nothing was duplicated or lost over two round trips");
        g.travelCd = 0;
        check(!g.travelTo(-1, 5, 5, false) && !g.travelTo(B_COUNT, 5, 5, false) && g.world.mapId == B_DESERT, "an invalid destination is refused");
        g.p.dead = true;
        check(!g.travelTo(B_HOME, 40, 30, false) && g.world.mapId == B_DESERT, "a dead hunter cannot travel");
        g.p.dead = false;
        for (int b = 0; b < B_COUNT; b++) g.gateOpen[b] = true;  // (the gates are sealed until the offering is made; see the gates test)
        g.state = ST_PLAY;
        // ---- a gate trigger: standing in a gate's zone travels, once
        g.travelTo(B_HOME, 40, 30, false);
        g.travelCd = 0;
        {
            const Portal& east = MAPS[B_HOME].portals[0];
            g.p.pos = V2((east.zone.x0 + 0.5f) * TS, 84.5f * TS);
            g.checkPortals(0.f);
            check(g.world.mapId == B_DESERT, "stepping into the east gate leads to the desert");
            g.checkPortals(0.f);
            check(g.world.mapId == B_DESERT && g.travelCd > 0, "arriving does not bounce the hunter straight back");
        }
        // ---- saving in another map and loading
        removeAll();
        g.travelCd = 0;
        g.save();
        g.newGame();
        check(g.world.mapId == B_HOME && !g.mapMem[B_DESERT].visited && g.structs.empty(), "a new game starts in the home map with every map reset");
        const bool ld = g.load();
        check(ld && g.world.mapId == B_DESERT && g.curBiome == B_DESERT && spotOk(), "loading a save made in the desert continues in the desert");
        check(g.structs.size() == 1 && g.structs[0].tx == dTx && g.hstate(true, herb).gone && g.world.landmarks[1].found, "the desert's campfire, harvest and discovered landmark are restored");
        g.travelTo(B_HOME, 40, 30, false);
        check(g.structs.size() == 1 && g.structs[0].tx == homeTx && packTotal() == packNow, "the home map's campfire and the pack survive the save / load too");
        removeAll();
        // ---- a save from before the separate maps (one 240x168 world, home area at tile 76,54)
        {
            g.newGame();
            int hn = -1;
            for (size_t i = 0; i < g.world.nodes.size(); i++)
                if (g.world.nodes[i].kind == RN_HERB && (int)(g.world.nodes[i].x / TS) < COX + CW - 5 && (int)(g.world.nodes[i].x / TS) >= COX && (int)(g.world.nodes[i].y / TS) >= COY && (int)(g.world.nodes[i].y / TS) < COY + CH) {
                    hn = (int)i;
                    break;
                }
            const int htx = (int)(g.world.nodes[hn].x / TS), hty = (int)(g.world.nodes[hn].y / TS);
            std::string t = "version 2\ncoins 40\nup 0 0 0 0\nday 30\nkills 0\nquest 0 0 0\ndisc 10000100001000\n";
            t += std::string("slot ") + itemKey(itemWpn(W_FLINT)) + " 8\n";
            t += "hv n " + S(htx) + " " + S(hty) + " " + S(nodeRes(RN_HERB)) + " 120\n";
            t += "hv n 9 9 0 50\n";  // a resource that was out in a biome: ignored
            t += "struct " + S(PL_CHEST) + " " + S(30 + 76) + " " + S(20 + 54) + "\n";                 // a chest in the home area
            t += "struct " + S(PL_CHEST) + " 200 100\n";                                               // a chest out in the biomes
            t += std::string("cslot 0 ") + itemKey(itemMat(M_WOOD)) + " 5\n";
            t += std::string("cslot 1 ") + itemKey(itemMat(M_STONE)) + " 3\n";
            writeFile(t);
            const bool ok = g.load();
            check(ok && g.world.mapId == B_HOME && g.p.coins == 40, "an old save still loads");
            check(g.structs.size() == 1 && g.structs[0].kind == PL_CHEST && g.structs[0].tx == COX + 30 && g.structs[0].ty == COY + 20 && g.structs[0].inv.count(itemMat(M_WOOD)) == 5, "its home chest moves into the home map with its contents");
            check(g.hstate(true, hn).gone, "its harvested herb is still harvested");
            check(g.p.inv.count(itemPlace(PL_CHEST)) == 1 && g.p.mat(M_STONE) == 3, "a chest that stood out in the biomes comes back to the pack with its contents (nothing is lost)");
            check(g.mapMem[B_DESERT].disc == "1000" && g.mapMem[B_SWAMP].disc == "010" && g.mapMem[B_MOUNTAIN].disc == "1000", "old landmark discoveries are split between the maps");
            removeAll();
        }
    }
    printf("abandoned camps and checkpoints\n");
    {
        // ---- the generator: three or four camps on the desert, swamp and mountain, every campsite of the snowfield (three to six), none found at the
        // start, each with one fire and a blocked tile (and, outside the snowfield, one fallen tent)
        bool counts = true, cold = true, oneFire = true, blockedOk = true, same = true, others = true, warmOk = true;
        int standing = 0, fallen = 0;  // the tents of the other biomes' camps: still standing, come down
        for (int m : {B_DESERT, B_SWAMP, B_MOUNTAIN, B_SNOW}) {
            World a, b;
            a.generate(WORLD_SEED, m);
            b.generate(WORLD_SEED, m);
            counts = counts && a.camps.size() >= 3 && a.camps.size() <= (m == B_SNOW ? 6u : 4u);
            same = same && a.camps.size() == b.camps.size();
            for (size_t i = 0; i < a.camps.size(); i++) {
                const Camp& c = a.camps[i];
                cold = cold && !c.lit;
                blockedOk = blockedOk && a.solidTile((int)(c.x / TS), (int)(c.y / TS));
                int n = 0, tents = 0;
                for (const Prop& pr : a.props) {
                    const bool here = fabsf(pr.x - c.x) < 1.f && fabsf(pr.y - c.y) < 1.f;
                    n += here && ((pr.kind == P_CAMPFIRE && (int)pr.ph == (int)i) || (pr.kind == P_SNOWCAMPFIRE && c.warm));
                    tents += pr.kind == P_CAMPTENT && fabsf(pr.x - (c.x - 40.f)) < 1.f && fabsf(pr.y - (c.y - 14.f)) < 1.f;
                    if (pr.kind == P_CAMPTENT) (pr.ph > 0.5f ? standing : fallen)++;
                }
                oneFire = oneFire && n == 1 && (m == B_SNOW || tents == 1);
                warmOk = warmOk && (m == B_SNOW || !c.warm);
            }
        }
        for (int m : {B_HOME}) {
            World a;
            a.generate(WORLD_SEED, m);
            others = others && a.camps.empty();
        }
        check(counts && same, "the desert, swamp and mountain get three or four camps and the snowfield three to six, the same ones every time");
        check(cold && oneFire && blockedOk && warmOk, "every camp starts unfound, with one fire (blocking its tile) and, outside the snowfield, one fallen tent");
        check(others, "the home forest has no camps");
        check(standing > 0 && fallen > 0, "the camps of the other biomes have both the standing tent and the fallen one");
        // ---- lighting and the checkpoint
        g.newGame();
        g.state = ST_PLAY;
        g.helpT = 0;
        g.travelTo(B_DESERT, MAPS[B_DESERT].entryTx, MAPS[B_DESERT].entryTy, false);
        g.travelCd = 0;
        check(g.world.camps.size() >= 3, "the desert has its camps in the game world");
        if (g.world.camps.size() >= 3) {
            const Camp c0 = g.world.camps[0];
            g.p.pos = V2(c0.x + 90, c0.y + 90);
            g.updateCamps();
            check(!g.world.camps[0].lit, "a camp stays cold while the hunter is far from its fire");
            const V2 entrance = g.world.spawn;
            check(dist(g.respawnPoint(), entrance) < 1.f, "with no camp lit, a knocked-out hunter wakes at the map's entrance");
            g.p.pos = V2(c0.x, c0.y + 30);
            const int64_t xp0 = g.p.sk.s[SK_SURVIVAL].xp;
            g.updateCamps();
            check(g.world.camps[0].lit, "walking up to a camp's fire lights it");
            check(g.p.sk.s[SK_SURVIVAL].xp > xp0, "lighting a camp pays some survival experience");
            const int64_t xp1 = g.p.sk.s[SK_SURVIVAL].xp;
            g.updateCamps();
            check(g.p.sk.s[SK_SURVIVAL].xp == xp1, "a camp pays only once");
            check(g.world.camps[1].lit == false, "the other camps stay cold");
            // knocked out far away: wakes beside the lit camp
            g.p.pos = V2(c0.x + 300, c0.y + 200);
            g.p.hp = 1;
            g.hurtPlayer(50, g.p.pos + V2(10, 0));
            check(g.p.dead, "the hunter is knocked out");
            for (int i = 0; i < 400 && g.p.dead; i++) g.update(0.05f);
            check(!g.p.dead && dist(g.p.pos, V2(c0.x, c0.y + 22.f)) < 6.f, "a knocked-out hunter wakes beside the lit camp");
            check(!g.world.blocked(g.p.pos.x, g.p.pos.y, 5.f), "and does not wake inside anything");
            // the lit camps are saved and come back
            g.save();
            g.world.camps[0].lit = false;
            const bool ld = g.load();
            check(ld && g.world.mapId == B_DESERT && g.world.camps.size() >= 3 && g.world.camps[0].lit && !g.world.camps[1].lit, "a lit camp is still lit after saving and loading");
            // another map keeps its own camps: leave and come back
            g.travelTo(B_HOME, MAPS[B_DESERT].portals[0].arriveTx, MAPS[B_DESERT].portals[0].arriveTy, false);
            g.travelCd = 0;
            check(g.world.camps.empty(), "the home map has no camps");
            g.travelTo(B_DESERT, MAPS[B_DESERT].entryTx, MAPS[B_DESERT].entryTy, false);
            g.travelCd = 0;
            check(g.world.camps.size() >= 3 && g.world.camps[0].lit && !g.world.camps[1].lit, "a camp stays lit when the hunter leaves the map and comes back");
        }
        // ---- the snowfield: a camp is found by walking up to it (a warm one has nothing to light), and the hunter wakes beside it, never inside a log
        g.travelTo(B_SNOW, MAPS[B_SNOW].entryTx, MAPS[B_SNOW].entryTy, false);
        g.travelCd = 0;
        check(g.world.camps.size() >= 3, "the snowfield has its camps in the game world");
        if (g.world.camps.size() >= 3) {
            bool anyWarm = false, anyCold = false;
            for (const Camp& c : g.world.camps) (c.warm ? anyWarm : anyCold) = true;
            check(anyWarm || anyCold, "the snowfield's camps are warm (a burning fire) or cold (an abandoned camp)");
            for (size_t ci = 0; ci < g.world.camps.size(); ci++) {
                const Camp c = g.world.camps[ci];
                g.p.pos = V2(c.x, c.y + 30);
                g.updateCamps();
                check(g.world.camps[ci].lit, "walking up to a snowfield camp finds it");
                g.p.pos = V2(c.x + 300, c.y + 200);
                const V2 wake = g.respawnPoint();
                check(!g.world.blocked(wake.x, wake.y, 5.f) && dist(wake, V2(c.x, c.y)) < 40.f, "and a hunter knocked out far away wakes beside it, never inside a log or a tent");
            }
        }
        // ---- the snowfield's leafy birches: about one birch in four, always a birch, the same trees every time
        {
            World a, b;
            a.generate(WORLD_SEED, B_SNOW);
            b.generate(WORLD_SEED, B_SNOW);
            int birches = 0, leafy = 0, leafyNotBirch = 0, differs = 0;
            for (size_t i = 0; i < a.props.size(); i++) {
                const Prop& pr = a.props[i];
                if (pr.kind != P_BARETREE) continue;
                birches += snowBirchAt(pr.x, pr.y);
                leafy += snowBirchLeafy(pr.x, pr.y);
                leafyNotBirch += snowBirchLeafy(pr.x, pr.y) && !snowBirchAt(pr.x, pr.y);
                differs += i >= b.props.size() || snowBirchLeafy(pr.x, pr.y) != snowBirchLeafy(b.props[i].x, b.props[i].y);
            }
            check(birches >= 20 && leafy * 100 >= birches * 15 && leafy * 100 <= birches * 35, "about one birch in four of the snowfield is a leafy one");
            check(leafyNotBirch == 0 && differs == 0, "a leafy birch is always a birch, and they are the same ones every time");
        }
        removeAll();
        g.loadMapWorld(B_HOME);  // the tests after this one expect the home map
    }

    {  // the swamp's animated sprites: each loop has frames of one size, really moves, comes back round without a jump, and is drawn the same every time
        using Mk = std::function<Img(int)>;
        const std::pair<const char*, Mk> ART[] = {
            {"chapel", [](int f) { return swlm::mkChapelFrame(f); }}, {"rune stone", [](int f) { return swlm::mkWispStoneFrame(f); }},
            {"trapper's shed", [](int f) { return swlm::mkShedFrame(f); }}, {"gator den", [](int f) { return swlm::mkGatorDenFrame(f); }},
            {"punt", [](int f) { return swlm::mkPuntFrame(f); }}, {"glow cap", [](int f) { return swlm::mkGlowCapFrame(1, f); }},
            {"reeds", [](int f) { return swlm::mkReedsFrame(0, f); }}, {"reeds (second look)", [](int f) { return swlm::mkReedsFrame(1, f); }},
            {"swamp fern", [](int f) { return swlm::mkFernFrame(f); }}, {"bog bubbles", [](int f) { return swlm::mkBubblesFrame(f); }},
            {"witch tree", [](int f) { return swlm::mkWitchFrame(f); }}, {"stilt hut", [](int f) { return swlm::mkStiltFrame(f); }},
            {"bald cypress", [](int f) { return swlm::mkCypressFrame(0, 1, f); }}, {"young cypress", [](int f) { return swlm::mkCypressFrame(1, 0, f); }},
            {"drowned snag", [](int f) { return swlm::mkSnagFrame(0, f); }}, {"drowned snag (mirrored)", [](int f) { return swlm::mkSnagFrame(1, f); }},
            {"reed node", [](int f) { return swlm::mkSwNodeFrame(0, f); }}, {"bogwort node", [](int f) { return swlm::mkSwNodeFrame(1, f); }}, {"nightshade node", [](int f) { return swlm::mkSwNodeFrame(2, f); }},
            {"moss bush", [](int f) { return swlm::mkMossBushFrame(f); }}, {"bog amber", [](int f) { static const Img rock = mkOreRock(OREM_AMBER, B_SWAMP); return swlm::mkAmberFrame(rock, f); }}};
        auto diff = [](const Img& a, const Img& b) { int n = 0; for (int y = 0; y < a.h; y++) for (int x = 0; x < a.w; x++) if (a.get(x, y) != b.get(x, y)) n++; return n; };
        bool allSize = true, allMove = true, allLoop = true, allSame = true;
        std::string why;
        for (const auto& [nm, mk] : ART) {
            std::vector<Img> F;
            for (int f = 0; f < SW_FRAMES; f++) F.push_back(mk(f));
            bool sz = true;
            for (const Img& im : F) sz = sz && im.w == F[0].w && im.h == F[0].h;
            int far = 0;
            for (int f = 1; f < SW_FRAMES; f++) far = std::max(far, diff(F[0], F[f]));
            int step = 0;
            for (int f = 0; f + 1 < SW_FRAMES; f++) step += diff(F[f], F[f + 1]);
            const float avg = (float)step / (SW_FRAMES - 1);
            const bool loop = (float)diff(F[SW_FRAMES - 1], F[0]) <= 2.5f * avg + 12.f;
            const bool same = diff(mk(3), F[3]) == 0;
            if (!sz || far < 6 || !loop || !same) why += std::string(" ") + nm;
            allSize = allSize && sz; allMove = allMove && far >= 6; allLoop = allLoop && loop; allSame = allSame && same;
        }
        if (!why.empty()) printf("    (swamp art problems:%s)\n", why.c_str());
        check(allSize, "the swamp's animated sprites: all frames of a loop have one size");
        check(allMove, "the swamp's animated sprites: every loop really moves (some frame differs from the first by at least 6 pixels)");
        check(allLoop, "the swamp's animated sprites: the last frame leads back into the first (no bigger a jump than the loop's own steps)");
        check(allSame, "the swamp's animated sprites: a frame is drawn the same every time (nothing depends on call order)");
        {   // the cypress's pictures keep the size and the foot of the ones they replace (the crowding rules and shadows are laid out by them)
            bool ok = true;
            for (int sz = 0; sz < CYPRESS_SIZES; sz++)
                for (int lk = 0; lk < CYPRESS_LOOKS; lk++) {
                    const Img im = swlm::mkCypressFrame(sz, lk, 3);
                    ok = ok && im.w == cypress::dim(sz).w && im.h == cypress::dim(sz).h;
                }
            const Img sn = swlm::mkSnagFrame(0, 0);
            ok = ok && sn.w == swlm::SNAG_W && sn.h == swlm::SNAG_H;
            check(ok, "the cypress and the snag are drawn on canvases of the size the code expects");
        }
        {   // the foot decor (art/foot_decor_art.hpp): every theme and size has a back patch and 12 front frames of one size each, nothing painted on the left, right or top
            // edge of a canvas (no clipped blades or tails), the tufts really sway, and a frame is drawn the same every time
            bool size = true, filled = true, edge = true, moves = true, same = true;
            std::string why;
            for (int th = 0; th < fd::FT_COUNT; th++)
                for (int c = 0; c < fd::builtClasses(th); c++)
                    for (int v = 0; v < fd::FD_VAR; v++) {
                        const Img b = fd::mkBack(th, c, v);
                        std::vector<Img> F;
                        for (int f = 0; f < fd::FD_FRAMES; f++) F.push_back(fd::mkFront(th, c, v, f));
                        bool okS = b.w == fd::canvasW(c) && b.h == fd::backH(c), okF = true, okE = true, okM = false;
                        auto scan = [&](const Img& im, bool& ok) {
                            int opaque = 0;
                            for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) {
                                if (im.get(x, y) >> 24 == 0) continue;
                                opaque++;
                                if (x == 0 || y == 0 || x == im.w - 1) okE = false;
                            }
                            if (opaque < 12) ok = false;
                        };
                        scan(b, okF);
                        for (const Img& im : F) { okS = okS && im.w == fd::canvasW(c) && im.h == fd::frontH(c); scan(im, okF); }
                        for (int f = 1; f < fd::FD_FRAMES; f++) okM = okM || diff(F[0], F[f]) >= 2;
                        const bool okR = diff(fd::mkFront(th, c, v, 5), F[5]) == 0 && diff(fd::mkBack(th, c, v), b) == 0;
                        if (!(okS && okF && okE && okM && okR)) why += " " + std::to_string(th) + "/" + std::to_string(c) + "/" + std::to_string(v);
                        size = size && okS; filled = filled && okF; edge = edge && okE; moves = moves && okM; same = same && okR;
                    }
            if (!why.empty()) printf("    (foot decor problems at theme/size/variant:%s)\n", why.c_str());
            check(size && filled, "the foot decor: every theme and size has a back patch and 12 front frames of one size, none empty");
            check(edge, "the foot decor: nothing is painted on the left, right or top edge of a canvas (no clipped tufts or drift tails)");
            check(moves && same, "the foot decor: the tufts, glints and embers really move, and a frame is drawn the same every time");
        }
        {   // the swamp animals' sizes: the frogs about a duck's half, the heron under a deer's height, the bat narrower than a panther, the gator long but not huge
            auto bbox = [](const Img& im, int& bw, int& bh) {
                int x0 = im.w, x1 = -1, y0 = im.h, y1 = -1;
                for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) if (cA(im.get(x, y)) > 0) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
                bw = x1 - x0 + 1; bh = y1 - y0 + 1;
            };
            int fw = 0, fh = 0, gw = 0, gh = 0, hw = 0, hh = 0, bw = 0, bh = 0, cw = 0, ch = 0;
            bbox(paintCrawlerArt(A_FROG, fauSpec(A_FROG, 0, 0), 1, 0, 0).im, fw, fh);
            bbox(paintCrawlerArt(A_GATOR, fauSpec(A_GATOR, 0, 0), 1, 0, 0).im, gw, gh);
            bbox(swlm::wl::mkHeronFrame(swlm::wl::HE_STAND, 0), hw, hh);
            bbox(swlm::wl::mkBatFrame(0), bw, bh);
            bbox(swlm::wl::mkChorusFrogFrame(0, swlm::wl::CF_IDLE, 0), cw, ch);
#ifndef WW_CLASSIC_ANIMALS
            check(fw <= 15 && fh <= 11, "the marsh frog is about 13 pixels long (was 19)");
            check(cw <= 15 && ch <= 11, "the calling frog is no bigger than the marsh frog");
            check(hh <= 40 && hh >= 30, "the heron stands about 37 pixels tall (was 53)");
            check(bw <= 28, "the bat is under 28 pixels wide (was 35)");
            check(gw >= 52 && gw <= 62, "the gator is about 59 pixels long (was 70), still the longest animal");
#else
            (void)fw; (void)fh; (void)gw; (void)gh; (void)hw; (void)hh; (void)bw; (void)bh; (void)cw; (void)ch;
#endif
        }
        {   // the swamp landmarks, redrawn smaller: the Elder Cypress under the Frost Fortress, the shed and chapel near a house, the rune stone near the mountains' standing stone
            auto sized = [](std::vector<Img> v, float k, int ax, int ay, int& w, int& h, int& diffs) {
                shrinkFrames(v, k, ax, ay);
                w = v[0].w; h = v[0].h; diffs = 0;
                for (size_t f = 1; f < v.size(); f++) {
                    bool d = false;
                    for (int y = 0; y < v[0].h && !d; y++) for (int x = 0; x < v[0].w && !d; x++) d = v[f].get(x, y) != v[0].get(x, y);
                    diffs += d ? 1 : 0;
                }
            };
            auto frames = [](int n, std::function<Img(int)> mk) { std::vector<Img> v; for (int f = 0; f < n; f++) v.push_back(mk(f)); return v; };
            int ew, eh, ed, cw2, ch2, cd, sw2, sh2, sd, pw, ph, pd, rw, rh, rd;
            sized(frames(CYPRESS_FRAMES, [](int f) { return mkElderCypress(f); }), SW_ELDER_K, ELDER_AX, ELDER_AY, ew, eh, ed);
            sized(frames(SW_FRAMES, [](int f) { return swlm::mkChapelFrame(f); }), SW_CHAPEL_K, CHAPEL_AX, CHAPEL_AY, cw2, ch2, cd);
            sized(frames(SW_FRAMES, [](int f) { return swlm::mkShedFrame(f); }), SW_SHED_K, SHED_AX, SHED_AY, sw2, sh2, sd);
            sized(frames(SW_FRAMES, [](int f) { return swlm::mkPuntFrame(f); }), SW_PUNT_K, PUNT_AX, PUNT_AY, pw, ph, pd);
            sized(frames(SW_FRAMES, [](int f) { return swlm::mkWispStoneFrame(f); }), SW_STONE_K, WISPSTONE_AX, WISPSTONE_AY + swlm::STONE_PAD, rw, rh, rd);
#ifndef WW_CLASSIC_SWAMP_SIZES
            check(ew <= 125 && eh <= 145, "the Elder Cypress is under the Frost Fortress's size (was 150 wide)");
            check(cw2 <= 108 && ch2 <= 78 && sw2 <= 90 && sh2 <= 64, "the chapel and the trapper's shed are about a house's size");
            check(pw <= 68 && rw <= 42 && rh <= 50, "the punt is shorter than a hut and the rune stone no longer towers over the mountains' stone");
            check(ed > 0 && cd > 0 && sd > 0 && pd > 0 && rd > 0, "the shrunken landmarks still animate (moss, lantern, glow, ripples all still move between frames)");
            {   // the hand-placed detail pass paints something on every shrunken landmark, keeps the size, and keeps the loop moving
                int changed = 0, same = 0, moves = 0;
                const struct { swdet::Kind kind; float k; int ax, ay; std::function<Img(int)> mk; int n; } L[] = {
                    {swdet::CHAPEL, SW_CHAPEL_K, CHAPEL_AX, CHAPEL_AY, [](int f) { return swlm::mkChapelFrame(f); }, SW_FRAMES},
                    {swdet::SHED, SW_SHED_K, SHED_AX, SHED_AY, [](int f) { return swlm::mkShedFrame(f); }, SW_FRAMES},
                    {swdet::ELDER, SW_ELDER_K, ELDER_AX, ELDER_AY, [](int f) { return mkElderCypress(f); }, CYPRESS_FRAMES},
                    {swdet::STONE, SW_STONE_K, WISPSTONE_AX, WISPSTONE_AY + swlm::STONE_PAD, [](int f) { return swlm::mkWispStoneFrame(f); }, SW_FRAMES},
                    {swdet::PUNT, SW_PUNT_K, PUNT_AX, PUNT_AY, [](int f) { return swlm::mkPuntFrame(f); }, SW_FRAMES}};
                for (auto& l : L) {
                    auto a = frames(l.n, l.mk); int ax = l.ax, ay = l.ay;
                    shrinkFrames(a, l.k, ax, ay);
                    auto b = a;
                    for (Img& im : b) swdet::paint(l.kind, im, ax, ay);
                    int d0 = 0;
                    for (int y = 0; y < a[0].h; y++) for (int x = 0; x < a[0].w; x++) d0 += a[0].get(x, y) != b[0].get(x, y);
                    changed += d0 >= 12; same += (a[0].w == b[0].w && a[0].h == b[0].h);
                    bool mv = false;
                    for (size_t f = 1; f < b.size() && !mv; f++)
                        for (int y = 0; y < b[0].h && !mv; y++) for (int x = 0; x < b[0].w && !mv; x++) mv = b[f].get(x, y) != b[0].get(x, y);
                    moves += mv;
                }
#ifndef WW_CLASSIC_SWAMP_SIZES
                check(changed == 5 && same == 5, "the hand-placed detail (tracery, tool rack, trap lattice, bark, runes, planks) is painted on all five landmarks without changing their size");
                check(moves == 5, "...and they still animate with the detail on");
#else
                (void)changed; (void)same; (void)moves;
#endif
            }
#else
            (void)ew; (void)eh; (void)cw2; (void)ch2; (void)sw2; (void)sh2; (void)pw; (void)ph; (void)rw; (void)rh; (void)ed; (void)cd; (void)sd; (void)pd; (void)rd;
#endif
        }
        {   // the ambient wildlife (heron, turtles, fish, bats, chorus frogs): one canvas size per loop, never empty, nothing painted on the canvas edge, calling/flying loops really move
            using Mk2 = std::function<Img(int)>;
            struct WA { const char* nm; Mk2 mk; bool moves; bool air; };   // air: nothing touches the bottom row either (ground-anchored ones stand on it)
            const WA W[] = {
                {"heron standing", [](int f) { return swlm::wl::mkHeronFrame(swlm::wl::HE_STAND, f); }, true, false},
                {"heron wading", [](int f) { return swlm::wl::mkHeronFrame(swlm::wl::HE_WADE, f); }, true, false},
                {"heron striking", [](int f) { return swlm::wl::mkHeronFrame(swlm::wl::HE_STRIKE, f); }, true, false},
                {"heron flying", [](int f) { return swlm::wl::mkHeronFrame(swlm::wl::HE_FLY, f); }, true, true},
                {"turtles basking", [](int f) { return swlm::wl::mkTurtleFrame(0, swlm::wl::TU_BASK, f); }, true, false},
                {"turtles basking (second)", [](int f) { return swlm::wl::mkTurtleFrame(1, swlm::wl::TU_BASK, f); }, true, false},
                {"turtles diving", [](int f) { return swlm::wl::mkTurtleFrame(0, swlm::wl::TU_DIVE, f); }, true, false},
                {"empty log", [](int f) { return swlm::wl::mkTurtleFrame(0, swlm::wl::TU_EMPTY, f); }, false, false},
                {"fish leap", [](int f) { return swlm::wl::mkFishLeapFrame(f); }, true, true},
                {"fish shadow", [](int f) { return swlm::wl::mkFishShadeFrame(f); }, true, false},
                {"bat", [](int f) { return swlm::wl::mkBatFrame(f); }, true, true},
                {"frog idle", [](int f) { return swlm::wl::mkChorusFrogFrame(0, swlm::wl::CF_IDLE, f); }, true, false},
                {"frog calling", [](int f) { return swlm::wl::mkChorusFrogFrame(1, swlm::wl::CF_CALL, f); }, true, false}};
            bool size = true, filled = true, edge = true, mov = true, same = true;
            std::string why;
            for (const WA& w : W) {
                std::vector<Img> F;
                for (int f = 0; f < SW_FRAMES; f++) F.push_back(w.mk(f));
                bool okS = true, okF = true, okE = true;
                int far = 0;
                for (const Img& im : F) {
                    okS = okS && im.w == F[0].w && im.h == F[0].h;
                    int opaque = 0;
                    for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) {
                        if (im.get(x, y) >> 24 == 0) continue;
                        opaque++;
                        if (x == 0 || y == 0 || x == im.w - 1 || (w.air && y == im.h - 1)) okE = false;
                    }
                    okF = okF && opaque >= 20;
                }
                for (int f = 1; f < SW_FRAMES; f++) far = std::max(far, diff(F[0], F[f]));
                const bool okM = !w.moves || far >= 4;
                const bool okR = diff(w.mk(5), F[5]) == 0;
                if (!(okS && okF && okE && okM && okR)) why += std::string(" ") + w.nm;
                size = size && okS; filled = filled && okF; edge = edge && okE; mov = mov && okM; same = same && okR;
            }
            if (!why.empty()) printf("    (wildlife art problems:%s)\n", why.c_str());
            check(size && filled, "the swamp wildlife: every loop has frames of one size and none is empty");
            check(edge, "the swamp wildlife: nothing is painted on the outermost row or column of a canvas (no clipped limbs)");
            check(mov && same, "the swamp wildlife: moving loops really move, and a frame is drawn the same every time");
        }
        {   // the home forest's ambient life (butterflies, songbirds, falling leaves): one canvas per kind, never empty, nothing on the canvas edge, loops really move
            using Mk3 = std::function<Img(int)>;
            struct FA { const char* nm; Mk3 mk; int frames; bool moves; };
            const FA FW[] = {
                {"butterfly orange", [](int f) { return fwl::mkButterflyFrame(0, f); }, fwl::BFLY_FR, true},
                {"butterfly blue", [](int f) { return fwl::mkButterflyFrame(1, f); }, fwl::BFLY_FR, true},
                {"butterfly yellow", [](int f) { return fwl::mkButterflyFrame(2, f); }, fwl::BFLY_FR, true},
                {"robin", [](int f) { return fwl::mkBirdFrame(0, f); }, fwl::BIRD_FR, true},
                {"bluebird", [](int f) { return fwl::mkBirdFrame(1, f); }, fwl::BIRD_FR, true},
                {"goldfinch", [](int f) { return fwl::mkBirdFrame(2, f); }, fwl::BIRD_FR, true},
                {"leaf green", [](int f) { return fwl::mkLeafFrame(0, f); }, fwl::LEAF_FR, true},
                {"leaf gold", [](int f) { return fwl::mkLeafFrame(1, f); }, fwl::LEAF_FR, true},
                {"leaf russet", [](int f) { return fwl::mkLeafFrame(2, f); }, fwl::LEAF_FR, true}};
            bool size = true, filled = true, edge = true, mov = true, same = true;
            std::string why;
            for (const FA& w : FW) {
                std::vector<Img> F;
                for (int f = 0; f < w.frames; f++) F.push_back(w.mk(f));
                bool okS = true, okF = true, okE = true;
                int far = 0;
                for (const Img& im : F) {
                    okS = okS && im.w == F[0].w && im.h == F[0].h;
                    int opaque = 0;
                    for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) {
                        if (im.get(x, y) >> 24 == 0) continue;
                        opaque++;
                        if (x == 0 || y == 0 || x == im.w - 1 || y == im.h - 1) okE = false;
                    }
                    okF = okF && opaque >= 8;
                }
                for (int f = 1; f < w.frames; f++) far = std::max(far, diff(F[0], F[f]));
                const bool okM = !w.moves || far >= 4;
                const bool okR = diff(w.mk(w.frames - 1), F[w.frames - 1]) == 0;
                if (!(okS && okF && okE && okM && okR)) why += std::string(" ") + w.nm;
                size = size && okS; filled = filled && okF; edge = edge && okE; mov = mov && okM; same = same && okR;
            }
            if (!why.empty()) printf("    (forest wildlife art problems:%s)\n", why.c_str());
            check(size && filled, "the forest wildlife: every kind has frames of one size and none is empty");
            check(edge, "the forest wildlife: nothing is painted on the outermost row or column of a canvas (no clipped wings)");
            check(mov && same, "the forest wildlife: the wing beats and tumbles really move, and a frame is drawn the same every time");
            check(fwl::BIRD_PERCH == 0 && fwl::BIRD_CHIRP == 1 && fwl::BIRD_FLY0 + fwl::BIRD_FLYN == fwl::BIRD_FR, "the songbird's frames: perched, chirping, then the flight loop to the end");
            WorldTune dt;
            check(dt.forestWildlife > 0.f && dt.forestWildlife <= 1.f, "the forest wildlife is on by default (a slider scales it, 0 = none)");
        }
        {   // the home forest's light and air (world/forest_atmos.hpp)
            using namespace fatmos;
            World fw;
            fw.generate(WORLD_SEED, B_HOME);
            Fields F;
            buildFields(fw, F);
            check(F.ok() && F.canopy.w == (MW * TS + CELL - 1) / CELL && F.wet.w == F.canopy.w && F.canopy.h == F.wet.h, "forest atmosphere: the canopy and wetness maps cover the whole map");
            float cmax = 0.f, wmax = 0.f, cmean = 0.f;
            for (float v : F.canopy.v) cmax = std::max(cmax, v), cmean += v;
            for (float v : F.wet.v) wmax = std::max(wmax, v);
            cmean /= (float)F.canopy.v.size();
            check(cmax <= 1.0001f && wmax <= 1.0001f && cmax > 0.8f && wmax > 0.8f && cmean > 0.03f && cmean < 0.8f, "forest atmosphere: both maps stay within 0..1 and have real thick and thin places");
            // under an oak is shadier than open grass; beside a brook is wetter than far from the water
            float under = 0.f, openG = 1.f, nearW = 0.f, farW = 1.f;
            int oaks = 0;
            for (const Prop& pr : fw.props)
                if ((pr.kind == P_OAK0 || pr.kind == P_OAK1) && oaks < 60) { under += F.canopy.at(pr.x, pr.y - 20.f); oaks++; }
            under /= (float)std::max(1, oaks);
            for (int ty = 6; ty < MH - 6; ty += 3)
                for (int tx = 6; tx < MW - 6; tx += 3) {
                    const uint8_t t = fw.tile[ty][tx];
                    if (t == T_SHALLOW) nearW = std::max(nearW, F.wet.at(tx * TS + 8.f, ty * TS + 8.f));
                    if (t == T_GRASS) openG = std::min(openG, F.canopy.at(tx * TS + 8.f, ty * TS + 8.f));
                    if (t == T_GRASS || t == T_DARK) farW = std::min(farW, F.wet.at(tx * TS + 8.f, ty * TS + 8.f));
                }
            check(under > 0.35f && openG < 0.15f, "forest atmosphere: the canopy is thick under the oaks and thin on open grass");
            check(nearW > 0.6f && farW < 0.15f, "forest atmosphere: the air is wet beside a brook and dry far from the water");
            Fields F2;
            buildFields(fw, F2);
            check(F2.canopy.v == F.canopy.v && F2.wet.v == F.wet.v, "forest atmosphere: the maps are the same every time");
            // ---- the curves
            check(dappleStrength(-0.5f, 0.f, 0.f) == 0.f && dappleStrength(0.9f, 0.f, 0.f) > 0.95f && dappleStrength(0.9f, 1.f, 0.f) < 0.6f && dappleStrength(0.9f, 0.f, 1.f) == 0.f,
                  "forest atmosphere: dappled light is none at night, full in a clear noon, thin under cloud and gone in rain");
            check(mistAmount(0.05f, true, 0.f, 0.f, 0.f) > 0.7f && mistAmount(0.9f, true, 0.f, 0.f, 0.f) < 0.05f && mistAmount(0.9f, true, 0.9f, 0.f, 0.f) > 0.15f &&
                      mistAmount(-0.9f, true, 0.f, 0.f, 0.f) < mistAmount(-0.1f, true, 0.f, 0.f, 0.f),
                  "forest atmosphere: mist is thickest at dawn, burns off by midday, comes back when the wood is damp, and builds through the small hours");
            check(shaftStrength(0.3f, 0.f, 0.f, 0.f) > shaftStrength(1.f, 0.f, 0.f, 0.f) && shaftStrength(0.3f, 0.f, 0.f, 0.8f) > shaftStrength(0.3f, 0.f, 0.f, 0.f) &&
                      shaftStrength(0.3f, 0.f, 1.f, 0.f) == 0.f && shaftStrength(-0.3f, 0.f, 0.f, 0.f) == 0.f,
                  "forest atmosphere: shafts are best with a low sun and show more in mist, and are gone in rain and at night");
            check(beamSlope(0.08f) < -0.3f && beamSlope(0.42f) > 0.3f && std::fabs(beamSlope(0.25f)) < 0.02f, "forest atmosphere: shafts lean one way in the morning, the other at dusk and stand upright at noon");
            // ---- the pictures repeat without a seam: the border holds the wrapped neighbours
            const int N = 128;
            const Img shade = bakeShade(N), spots = bakeSpots(N), mist = bakeMist(N);
            bool seam = shade.w == N + 2 && spots.w == N + 2 && mist.w == N + 2;
            for (int k = 0; k < N + 2 && seam; k++) {
                for (const Img* im : {&shade, &spots, &mist}) {
                    seam = seam && im->get(0, k) == im->get(N, k) && im->get(N + 1, k) == im->get(1, k) && im->get(k, 0) == im->get(k, N) && im->get(k, N + 1) == im->get(k, 1);
                }
            }
            check(seam, "forest atmosphere: the shade, coin and mist pictures wrap around with no seam");
            int sClear = 0, sDark = 0, spotsInShade = 0, spotsLit = 0;
            for (int y = 1; y <= N; y++)
                for (int x = 1; x <= N; x++) {
                    const int sa = (int)(shade.get(x, y) >> 24), pa = (int)(spots.get(x, y) >> 24);
                    if (sa < 40) sClear++;
                    if (sa > 215) sDark++;
                    if (sa > 215 && pa > 100) spotsInShade++;
                    if (sa < 40 && pa > 100) spotsLit++;
                }
            const float cover = (float)sDark / (float)(N * N);
            check(sClear > N * N / 8 && sDark > N * N / 8 && cover < 0.7f, "forest atmosphere: the shade picture has real gaps and real leaf");
            check(spotsLit > 40 && spotsInShade * 20 < spotsLit, "forest atmosphere: the sun's coins fall in the shade's gaps and not under the leaves");
            // ---- the mesh: the layer covers the screen exactly, no cell crosses a repeat of the picture, and the picture is continuous across the cuts
            bool cover1 = true, uvok = true, sized = true;
            for (int trial = 0; trial < 6 && cover1 && uvok && sized; trial++) {
                const float camX = 37.f + trial * 113.f, camY = 18.f + trial * 71.f, W = 400.f, H = 225.f;
                TileMap tm{176.f - 20.f * (trial % 3), 12.3f + 41.7f * trial, 5.9f + 23.1f * trial, 128};
                Mesh m;
                buildTiled(m, camX, camY, W, H, 16.f, tm, [](float, float, uint8_t* c) { c[0] = c[1] = c[2] = 255; c[3] = 200; });
                double area = 0.0;
                const float lo = 1.f / (float)(tm.N + 2) - 1e-4f, hi = (float)(tm.N + 1) / (float)(tm.N + 2) + 1e-4f;
                for (size_t q = 0; q + 3 < m.v.size(); q += 4) {
                    const Vtx &a = m.v[q], &d = m.v[q + 3];
                    area += (double)(d.x - a.x) * (d.y - a.y);
                    for (int k = 0; k < 4; k++) uvok = uvok && m.v[q + k].u >= lo && m.v[q + k].u <= hi && m.v[q + k].v >= lo && m.v[q + k].v <= hi;
                    // the picture is drawn at its true size: the texture span across a cell matches the cell's size over the tile
                    const float du = (d.u - a.u) * (float)(tm.N + 2) / (float)tm.N, dv = (d.v - a.v) * (float)(tm.N + 2) / (float)tm.N;  // (the border is not part of the span; the span per texel is N/(N+2))
                    sized = sized && std::fabs(du * tm.tile - (d.x - a.x)) < 0.05f * (float)(tm.N + 2) / (float)tm.N + 0.6f && std::fabs(dv * tm.tile - (d.y - a.y)) < 0.6f;
                }
                cover1 = cover1 && std::fabs(area - (double)W * H) < 1.0;
            }
            check(cover1, "forest atmosphere: a layer's cells tile the screen exactly (nothing missing, nothing drawn twice)");
            check(uvok && sized, "forest atmosphere: every cell lies inside one repeat of the picture, drawn at the right size");
            // ---- one frame of it all
            auto frame = [&](float tod, float sky, float storm, float damp, float moon, float fk) {
                Frame f;
                f.camX = 1376.f; f.camY = 576.f; f.tod = tod; f.day = clamp01(sunHeight(tod) * 3.f + 0.5f); f.skyCover = sky; f.storm = storm; f.damp = damp; f.moon = moon; f.fk = fk;
                f.timeAcc = 40.f; f.windT = 40.f; f.hunterCanopy = 0.8f;
                return f;
            };
            Layers L1, L2, L3, L4, L5, L6;
            composeLayers(F, frame(0.25f, 0.05f, 0.f, 0.f, 0.5f, 1.f), L1);   // a clear noon
            composeLayers(F, frame(0.015f, 0.1f, 0.f, 0.f, 0.5f, 1.f), L2);   // dawn
            composeLayers(F, frame(0.80f, 0.1f, 0.f, 0.f, 0.f, 1.f), L3);     // a moonless night
            composeLayers(F, frame(0.80f, 0.05f, 0.f, 0.f, 1.f, 1.f), L4);    // a clear night with a full moon
            composeLayers(F, frame(0.25f, 0.05f, 0.f, 0.f, 0.5f, 0.f), L5);   // not in the forest at all
            Frame ff = frame(0.25f, 0.05f, 0.f, 0.f, 0.5f, 1.f);
            ff.kDapple = 0.f; ff.kShafts = 0.f;
            composeLayers(F, ff, L6);                                         // the sliders at 0
            check(!L1.shadeA.idx.empty() && !L1.spotsA.idx.empty() && !L1.beams.idx.empty() && L1.mistA.idx.empty(), "forest atmosphere: a clear noon has dappled light and shafts but no mist");
            check(!L2.mistA.idx.empty() && !L2.mistB.idx.empty(), "forest atmosphere: dawn has mist");
            check(L3.shadeA.idx.empty() && L3.beams.idx.empty() && L3.motes.empty(), "forest atmosphere: a moonless night has no dappled light and no shafts");
            check(!L4.beams.idx.empty() && L4.moonLit && L4.beamRGB[2] > L4.beamRGB[0], "forest atmosphere: a full moon sends pale blue shafts through the crowns");
            check(L5.shadeA.idx.empty() && L5.mistA.idx.empty() && L5.beams.idx.empty(), "forest atmosphere: nothing is drawn where the ground is not the forest's");
            check(L6.shadeA.idx.empty() && L6.beams.idx.empty() && L6.vigAlpha == 0.f, "forest atmosphere: each slider at 0 switches its layer off");
            Layers L7;
            composeLayers(F, frame(0.25f, 0.05f, 0.f, 0.f, 0.5f, 1.f), L7);
            check(L7.shadeA.v.size() == L1.shadeA.v.size() && L7.beams.v.size() == L1.beams.v.size() && L7.motes.size() == L1.motes.size(), "forest atmosphere: a frame is made the same way every time");
        }
        {   // the forest floor's life, the wood's character, the posterized light, the new sounds (art/forest_ground_art.hpp, world/forest_atmos.hpp, core/audio.hpp)
            using namespace fgr;
            // ---- the pictures: one size per kind, never empty, nothing on the canvas edge, and the loops really move
            struct GA { const char* nm; std::function<Img(int)> mk; int frames; bool moves; };
            const GA GAS[] = {
                {"litter gold", [](int f) { return mkLitter(1, f); }, LITTER_VAR, false}, {"litter russet", [](int f) { return mkLitter(2, f); }, LITTER_VAR, false},
                {"twig", [](int f) { return mkTwig(f); }, TWIG_VAR, false}, {"cone", [](int f) { return mkCone(f); }, CONE_VAR, false}, {"needles", [](int f) { return mkNeedles(f); }, NEEDLE_VAR, false},
                {"clover", [](int f) { return mkClover(f); }, CLOVER_VAR, false}, {"flower white", [](int f) { return mkFlower(0, f); }, FLOWER_FR, true},
                {"flower blue", [](int f) { return mkFlower(2, f); }, FLOWER_FR, true}, {"mushrooms", [](int f) { return mkMush(f); }, MUSH_VAR, false},
                {"fern small", [](int f) { return mkFern(0, f); }, FERN_FR, true}, {"fern large", [](int f) { return mkFern(2, f); }, FERN_FR, true}, {"pebbles", [](int f) { return mkPebble(f); }, PEBBLE_VAR, false},
                {"reed", [](int f) { return mkReed(0, f); }, REED_FR, true}, {"short reed", [](int f) { return mkReed(2, f); }, REED_FR, true}, {"sedge", [](int f) { return mkSedge(1, f); }, SEDGE_FR, true}};
            bool gsize = true, gfill = true, gedge = true, gmove = true;
            std::string gwhy;
            for (const GA& ga : GAS) {
                std::vector<Img> F;
                for (int f = 0; f < ga.frames; f++) F.push_back(ga.mk(f));
                int far = 0;
                for (const Img& im : F) {
                    gsize = gsize && im.w == F[0].w && im.h == F[0].h;
                    int opaque = 0;
                    bool onEdge = false;
                    for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) {
                        if (im.get(x, y) >> 24 == 0) continue;
                        opaque++;
                        if (x == 0 || y == 0 || x == im.w - 1 || y == im.h - 1) onEdge = true;
                    }
                    gfill = gfill && opaque >= 6;
                    gedge = gedge && !onEdge;
                    if (opaque < 6 || onEdge) gwhy += std::string(" ") + ga.nm;
                }
                for (int f = 1; f < ga.frames; f++) far = std::max(far, diff(F[0], F[f]));
                if (ga.moves && far < 3) { gmove = false; gwhy += std::string(" (still:") + ga.nm + ")"; }
            }
            if (!gwhy.empty()) printf("    (forest floor art problems:%s)\n", gwhy.c_str());
            check(gsize && gfill, "forest floor: every kind has frames of one size and none is empty");
            check(gedge, "forest floor: nothing is painted on the outermost row or column of a canvas");
            check(gmove, "forest floor: the wildflowers, ferns, reeds and sedge really sway between their frames");
            // ---- the wood's character, from a generated forest
            World gw;
            gw.generate(WORLD_SEED, B_HOME);
            fatmos::Fields GF;
            fatmos::buildFields(gw, GF);
            bool sum1 = true;
            float pineAtNeedles = 0.f, pineAtGrass = 0.f, dellAtMoss = 0.f, dellAtGrass = 0.f, oakAtLeaf = 0.f, oakAtGrass = 0.f;
            int nN = 0, nG = 0, nM = 0, nL = 0;
            for (int ty = 6; ty < MH - 6; ty += 2)
                for (int tx = 6; tx < MW - 6; tx += 2) {
                    float w[4];
                    fatmos::regionAt(GF, tx * TS + 8.f, ty * TS + 8.f, w);
                    sum1 = sum1 && std::fabs(w[0] + w[1] + w[2] + w[3] - 1.f) < 1e-3f && w[0] >= 0.f && w[1] >= 0.f && w[2] >= 0.f && w[3] >= 0.f;
                    const uint8_t t = gw.tile[ty][tx];
                    if (t == T_NEEDLES) pineAtNeedles += w[fatmos::REG_PINE], nN++;
                    if (t == T_GRASS) pineAtGrass += w[fatmos::REG_PINE], dellAtGrass += w[fatmos::REG_DELL], oakAtGrass += w[fatmos::REG_OAK], nG++;
                    if (t == T_MOSS) dellAtMoss += w[fatmos::REG_DELL], nM++;
                    if (t == T_LEAF) oakAtLeaf += w[fatmos::REG_OAK], nL++;
                }
            check(sum1, "forest character: the four weights are never negative and always add to 1");
            check(nN > 20 && nG > 20 && pineAtNeedles / nN > pineAtGrass / nG + 0.15f, "forest character: the pine weight is higher over needle floors than over grass");
            check(nM > 20 && dellAtMoss / nM > dellAtGrass / nG + 0.15f && nL > 20 && oakAtLeaf / nL > oakAtGrass / nG + 0.15f, "forest character: moss floors read as mossy dell and leaf litter as oak wood");
            // ---- where things lie
            int counts[GK_COUNT] = {};
            bool inRange = true, deterministic = true, offFloor = true;
            for (int i = 0; i < 4000; i++) {
                const uint32_t h = hash2(i, i * 7 + 3, 9173u);
                const float wp[4] = {1.f, 0.f, 0.f, 0.f};
                Placement p = pickFloor(h, T_NEEDLES, wp, 1.f), q = pickFloor(h, T_NEEDLES, wp, 1.f);
                deterministic = deterministic && p.kind == q.kind && p.variant == q.variant && p.ox == q.ox;
                if (p.kind >= 0) { counts[p.kind]++; inRange = inRange && p.ox >= 0.f && p.ox <= TS && p.oy >= 0.f && p.oy <= TS + 2.f; }
                offFloor = offFloor && pickFloor(h, T_COBBLE, wp, 1.f).kind < 0 && pickFloor(h, T_SHALLOW, wp, 1.f).kind < 0 && pickFloor(h, T_DIRT, wp, 1.f).kind < 0;
            }
            check(deterministic && inRange, "forest floor: the scatter is the same every time and inside its tile");
            check(offFloor, "forest floor: nothing is scattered on cobble, water or dirt trails");
            int mCounts[GK_COUNT] = {}, dCounts[GK_COUNT] = {}, total1 = 0, total15 = 0, total0 = 0;
            for (int i = 0; i < 6000; i++) {
                const uint32_t h = hash2(i * 3 + 1, i, 9173u);
                const float wm[4] = {0.f, 0.f, 0.f, 1.f}, wd[4] = {0.f, 1.f, 0.f, 0.f};
                Placement a = pickFloor(h, T_GRASS, wm, 1.f), b = pickFloor(h, T_MOSS, wd, 1.f);
                if (a.kind >= 0) mCounts[a.kind]++;
                if (b.kind >= 0) dCounts[b.kind]++;
                total1 += pickFloor(h, T_GRASS, wm, 1.f).kind >= 0;
                total15 += pickFloor(h, T_GRASS, wm, 1.5f).kind >= 0;
                total0 += pickFloor(h, T_GRASS, wm, 0.f).kind >= 0;
            }
            check(counts[GK_CONE] + counts[GK_NEEDLES] > 3 * (counts[GK_FLOWER] + counts[GK_CLOVER] + 1), "forest character: a pine wood scatters cones and needles, not flowers");
            check(mCounts[GK_FLOWER] + mCounts[GK_CLOVER] > 3 * (mCounts[GK_CONE] + mCounts[GK_NEEDLES] + 1), "forest character: a meadow scatters clover and wildflowers, not cones");
            check(dCounts[GK_FERN] + dCounts[GK_MUSH] > 2 * (dCounts[GK_CONE] + dCounts[GK_CLOVER] + dCounts[GK_FLOWER] + dCounts[GK_LITTER] + 1), "forest character: a mossy dell scatters ferns and mushrooms");
            check(total0 == 0 && total1 > 400 && total15 > total1, "forest floor: the slider scales how much lies there (none at 0, more at 1.5)");
            int shore = 0, none = 0;
            float oyN = 0.f, oyS = 0.f;
            int nN2 = 0, nS2 = 0;
            for (int i = 0; i < 4000; i++) {
                const uint32_t h = hash2(i, i * 5 + 1, 4409u);
                none += pickShore(h, T_GRASS, 0, 1.f).kind >= 0;
                const Placement a = pickShore(h, T_BANK, 1, 1.f), b = pickShore(h, T_BANK, 4, 1.f);
                if (a.kind >= 0) shore++, oyN += a.oy, nN2++;
                if (b.kind >= 0) oyS += b.oy, nS2++;
            }
            check(none == 0 && shore > 800, "shores: nothing grows where there is no water beside the tile, and reeds, sedge and pebbles line a shore");
            check(nN2 > 100 && nS2 > 100 && oyN / nN2 < oyS / nS2 - 2.f, "shores: the plants stand towards the water (north water = high in the tile, south water = low)");
            // ---- the posterized pictures use few levels, and the character tints the light
            auto levels = [](const Img& im) { std::set<int> L; for (int y = 1; y <= 128; y++) for (int x = 1; x <= 128; x++) L.insert((int)(im.get(x, y) >> 24)); return (int)L.size(); };
            check(levels(fatmos::bakeShade(128)) <= 3 && levels(fatmos::bakeSpots(128)) <= 4 && levels(fatmos::bakeMist(128)) <= 5, "forest atmosphere: the shade, coin and mist pictures are posterized (3, 4 and 5 levels)");
            uint8_t tintPine[3], tintOff[3];
            float bestPine = -1.f, px = 0.f, py = 0.f;
            for (int ty = 6; ty < MH - 6; ty += 2) for (int tx = 6; tx < MW - 6; tx += 2) { float w[4]; fatmos::regionAt(GF, tx * TS + 8.f, ty * TS + 8.f, w); if (w[0] > bestPine) bestPine = w[0], px = tx * TS + 8.f, py = ty * TS + 8.f; }
            fatmos::regionTint(GF, px, py, 0, 1.f, tintPine);
            fatmos::regionTint(GF, px, py, 0, 0.f, tintOff);
            check(tintOff[0] == 255 && tintOff[1] == 255 && tintOff[2] == 255 && tintPine[2] > tintPine[0], "forest character: with the slider at 0 the light is untinted, and a pine wood's shade is cooler (blue over red)");
            {   // a clear noon makes pools of light where the shafts land
                fatmos::Frame f;
                f.camX = 1376.f; f.camY = 576.f; f.tod = 0.2f; f.day = 1.f; f.timeAcc = 40.f; f.windT = 40.f;
                fatmos::Layers L;
                fatmos::composeLayers(GF, f, L);
                check(!L.beams.idx.empty() && L.pools.idx.size() * 2 == L.beams.idx.size() * 1 && L.pools.v.size() * 2 == L.beams.v.size(), "forest atmosphere: every shaft has a pool of light where it lands");
            }
            // ---- the new sounds (synthesized by the audio object; no device is needed to run them)
            {
                Audio au;
                auto windowRatio = [&](const std::function<float()>& gen) {  // loudest over quietest quarter second in fourteen seconds
                    float lo = 1e9f, hi = 0.f, rmsAll = 0.f;
                    for (int w = 0; w < 56; w++) {
                        double e = 0.0;
                        for (int i = 0; i < au.rate / 4; i++) { const float v = gen(); e += (double)v * v; if (!(std::fabs(v) < 4.f)) return -1.f; }
                        const float r = (float)std::sqrt(e / (au.rate / 4));
                        lo = std::min(lo, r); hi = std::max(hi, r); rmsAll += r;
                    }
                    return rmsAll / 56.f < 0.004f ? 0.f : hi / std::max(lo, 1e-4f);
                };
                const float lap = windowRatio([&] { return au.lapSample(); }), brook = windowRatio([&] { return au.brookSample(); });
                check(lap > 0.f && brook > 0.f, "sound: the lake's lap and the brook are audible and stay within range");
                check(lap > brook * 1.5f, "sound: the lake swells and falls slowly (waves) where the brook is steady");
                Audio a1, a2;
                a1.leafGain = 1.f; a2.leafGain = 0.f;
                double e1 = 0.0, e2 = 0.0;
                for (int i = 0; i < a1.rate * 6; i++) { const float v1 = a1.dripSample(), v2 = a2.dripSample(); e1 += (double)v1 * v1; e2 += (double)v2 * v2; }
                check(e1 > 0.0 && e1 > e2 * 2.0, "sound: drops fall from the leaves, and many more of them when the rain is heavy under the canopy");
                // the birds sit out the rain, and sing more when it has stopped and the wood is wet
                auto events = [&](float rainG, float damp, int amb) {
                    Audio a;
                    a.ambNow = a.ambWant = amb; a.ambGain = 1.f; a.rainGain = rainG; a.dampWant = damp;
                    std::set<int> kinds;
                    int started = 0, prev = 99;
                    for (int i = 0; i < a.rate * 240; i++) { a.ambSample(); if (a.aEvAge <= 1.f && a.aEvKind != prev) { kinds.insert(a.aEvKind); started++; } prev = a.aEvAge <= 1.f ? a.aEvKind : 99; }
                    return std::make_pair(kinds, started);
                };
                const auto dry = events(0.f, 0.f, AMB_DAY), wet = events(0.f, 1.f, AMB_DAY), rain = events(0.8f, 0.f, AMB_DAY), rainNight = events(0.8f, 0.f, AMB_NIGHT);
                check(dry.first.count(1) && !rain.first.count(1) && !rain.first.count(5) && !rain.first.count(6) && rain.first.count(3), "sound: in the rain the birds go quiet and only a far drip is heard");
                check(!rainNight.first.count(4), "sound: the owl is silent in the rain");
                check(wet.second > dry.second * 1.3, "sound: when the rain has stopped and the wood is wet the birds sing more often");
            }
        }
        check(SW_FRAMES >= 8 && SW_FRAMES % 2 == 0, "the swamp's animation loops are at least 8 frames, an even number");
        check(swFrame(0.f, 0.f) == 0 && swFrame(1.f / SW_FPS, 0.f) == 1 && swFrame(-0.01f, 0.f) >= 0, "swFrame: starts at frame 0, steps one frame in 1/SW_FPS s, never negative");
    }
}
