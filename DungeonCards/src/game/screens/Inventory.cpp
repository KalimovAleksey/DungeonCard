#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>

namespace dc {
using namespace ui;

// Инвентарь: надеть, снять, выпить зелье или продать предмет.

namespace {

const ItemKind kSlotKinds[3] = {ItemKind::Weapon, ItemKind::Armor, ItemKind::Relic};

// Монах носит только реликвию; некоторые расы (например, Дракон) — без брони.
bool slotLocked(const Hero& h, ItemKind k) {
    return (h.role == Role::Monk && (k == ItemKind::Weapon || k == ItemKind::Armor)) ||
           (raceBansArmor(h.race) && k == ItemKind::Armor);
}

}  // namespace

void Game::updateInventory() {
    const Party& p = run_->party();
    Vector2 m = mouse();
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) invSel_ = -1;
    if (invSel_ >= static_cast<int>(p.bag.size())) invSel_ = -1;

    // У торговца можно продать выбранную вещь за половину стоимости.
    const bool canSell = run_->inShopRoom() && invSel_ >= 0;
    auto sellSelected = [&]() {
        if (!canSell) return;
        const int price = itemSellPrice(p.bag[invSel_]);
        if (run_->sellItem(invSel_)) {
            invMsg_ = fmt("Продано: +%d монет.", price);
            invSel_ = -1;
        }
    };
    if (canSell && IsKeyPressed(KEY_S)) sellSelected();
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    if (canSell && inR(m, sellButton())) {
        sellSelected();
        return;
    }

    for (int i = 0; i < static_cast<int>(p.bag.size()) && i < kBagCells; ++i) {
        if (inR(m, bagCell(i))) {
            invSel_ = (invSel_ == i) ? -1 : i;
            invMsg_.clear();
            return;
        }
    }
    for (int h = 0; h < static_cast<int>(p.heroes.size()) && h < kMaxRoster; ++h) {
        for (int k = 0; k < 3; ++k) {
            if (!inR(m, slotRect(h, k))) continue;
            if (invSel_ >= 0) {
                const Item it = p.bag[invSel_];
                if (it.kind != kSlotKinds[k]) {
                    invMsg_ = fmt("Это %s - ему нужен другой слот.", itemKindName(it.kind));
                } else if (slotLocked(p.heroes[h], kSlotKinds[k])) {
                    invMsg_ = p.heroes[h].role == Role::Monk
                                  ? "Монах не носит оружие и броню - только реликвию."
                                  : "Эта раса не носит броню.";
                } else if (run_->equipItem(invSel_, h)) {
                    invSel_ = -1;
                    invMsg_ = "Надето.";
                } else {
                    invMsg_ = "Павший герой не может носить снаряжение.";
                }
            } else if (p.heroes[h].slot(kSlotKinds[k])) {
                run_->unequipItem(h, kSlotKinds[k]);
                invMsg_ = "Снято в рюкзак.";
            }
            return;
        }
        if (invSel_ >= 0 && inR(m, heroPanel(h)) && p.bag[invSel_].kind == ItemKind::Potion) {
            if (run_->usePotion(invSel_, h)) {
                invSel_ = -1;
                invMsg_ = "Зелье выпито.";
            } else {
                invMsg_ = "Зелье не нужно: герой здоров или пал.";
            }
            return;
        }
    }
}

void Game::drawInventory() {
    const Party& p = run_->party();
    const Vector2 m = mouse();
    drawBackground("backgrounds/arena.png", kGridX, kGridY, kArenaW, kArenaH);
    DrawRectangle(kGridX, kGridY, kArenaW, kArenaH, tex("backgrounds/arena.png") ? Color{12, 13, 18, 170} : Color{22, 24, 30, 255});
    DrawRectangleLines(kGridX, kGridY, kArenaW, kArenaH, kAccent);
    drawText("ИНВЕНТАРЬ", kGridX + 16.f, kGridY + 10.f, 26, kAccent);
    drawText("[I] закрыть", kGridX + 210.f, kGridY + 16.f, 15, kDim);
    drawText(fmt("Рюкзак (%d/%d)", static_cast<int>(p.bag.size()), kBagCells), kGridX + 12.f, kGridY + 54.f, 17, kText);

    const Item* selItem = (invSel_ >= 0 && invSel_ < static_cast<int>(p.bag.size())) ? &p.bag[invSel_] : nullptr;
    const Item* hoverItem = nullptr;

    for (int i = 0; i < kBagCells; ++i) {
        const R r = bagCell(i);
        const Item* it = i < static_cast<int>(p.bag.size()) ? &p.bag[i] : nullptr;
        const bool hover = inR(m, r);
        if (hover && it) hoverItem = it;
        drawBagCell(r.x, r.y, r.w, it, it && i == invSel_, hover && it);
    }

    for (int h = 0; h < static_cast<int>(p.heroes.size()) && h < kMaxRoster; ++h) {
        const Hero& hero = p.heroes[h];
        const R pr = heroPanel(h);
        const bool potionTarget = selItem && selItem->kind == ItemKind::Potion && hero.alive() && hero.hp < hero.maxHp;
        DrawRectangle(pr.x, pr.y, pr.w, pr.h, kPanel);
        DrawRectangleLines(pr.x, pr.y, pr.w, pr.h, potionTarget ? kGood : kGridLine);
        drawIconBox(heroArt(hero.role), "", hero.alive() ? roleColor(hero.role) : Color{70, 70, 78, 255}, firstGlyph(hero.name),
                    pr.x + 8.f, pr.y + 5.f, 52.f, hero.alive() ? Color{255, 255, 255, 255} : Color{110, 110, 120, 255});
        drawText(hero.name + (hero.alive() ? "" : "  (пал)"), pr.x + 70.f, pr.y + 5.f, 18, hero.alive() ? kText : kDim);
        std::string extra;
        if (hero.critPct > 0) extra += fmt("  КРИТ +%d%%", hero.critPct);
        if (hero.lifestealPct > 0) extra += fmt("  ВАМП %d%%", hero.lifestealPct);
        drawText(fmt("АТК %d  ЗАЩ %d  СКР %d%s", hero.atk, hero.def, hero.spd, extra.c_str()), pr.x + 70.f, pr.y + 28.f, 13, kDim);
        drawBar(pr.x + 70, pr.y + 47, 190, 8, hero.maxHp ? static_cast<float>(hero.hp) / hero.maxHp : 0.f, kGood);
        drawText(fmt("%d/%d", std::max(0, hero.hp), hero.maxHp), pr.x + 268.f, pr.y + 42.f, 13, kDim);

        float by = pr.y + 66.f;
        for (int k = 0; k < 3; ++k) {
            const R sr = slotRect(h, k);
            const auto& item = hero.slot(kSlotKinds[k]);
            const bool locked = slotLocked(hero, kSlotKinds[k]);
            const bool fits = selItem && selItem->kind == kSlotKinds[k] && hero.alive() && !locked;
            const bool hover = inR(m, sr);
            if (hover && item) hoverItem = &*item;
            drawEquipSlot(sr.x, sr.y, sr.w, kSlotKinds[k], item, fits, hover, locked);
            if (item) drawText(itemBonusText(*item), pr.x + 184.f, by, 12, tierColor(item->tier));
            else drawText("-", pr.x + 184.f, by, 12, kDim);
            by += 15.f;
        }
    }

    float ty = kGridY + 492.f;
    if (selItem) {
        for (const auto& l : wrap(fmt("%s - %s ур.%d: %s", selItem->name.c_str(), itemKindName(selItem->kind), selItem->tier,
                                      itemBonusText(*selItem).c_str()), 335.f, 14)) {
            drawText(l, kGridX + 12.f, ty, 14, kAccent);
            ty += 17;
        }
    }
    if (run_->inShopRoom()) {
        const R sb = sellButton();
        const bool canSell = selItem != nullptr;
        DrawRectangle(sb.x, sb.y, sb.w, sb.h, kPanel);
        DrawRectangleLines(sb.x, sb.y, sb.w, sb.h, canSell ? kCoin : kGridLine);
        drawTextCentered(selItem ? fmt("Продать: +%d мон. (S)", itemSellPrice(*selItem))
                                 : "Продать (выбери вещь)",
                         sb.x + sb.w / 2.f, sb.y + 9.f, 15, canSell ? kCoin : kDim);
    }
    if (!invMsg_.empty()) drawText(invMsg_, kGridX + 12.f, kGridY + 526.f, 14, kGood);
    drawText(run_->inShopRoom()
                 ? "Ячейка -> слот героя: надеть. Надетое: клик - снять. S - продать. ПКМ - отмена."
                 : "Ячейка -> слот героя: надеть. Надетое: клик - снять. ПКМ - отмена.",
             kGridX + 12.f, kGridY + 542.f, 11, kDim);

    if (hoverItem) drawItemTooltip(*hoverItem, m);
}

}  // namespace dc
