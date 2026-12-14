#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>

namespace dc {
using namespace ui;

// Кузница: улучшение предметов и очистка событийных штрафов.

void Game::updateForge() {
    if (invSel_ >= static_cast<int>(run_->party().bag.size())) invSel_ = -1;
    const Vector2 m = mouse();
    auto& bag = run_->partyMutable().bag;

    // Улучшение - отдельное подтверждение: сначала выбор, потом кнопка/Enter.
    const auto tryUpgrade = [&]() {
        if (invSel_ < 0) { forgeMsg_ = "Сначала выбери предмет в рюкзаке."; return; }
        const Item& it = bag[invSel_];
        if (it.tier >= 4) { forgeMsg_ = "Уже максимальный уровень: улучшать нечего."; return; }
        if (it.kind == ItemKind::Potion) { forgeMsg_ = "Зелья в кузнице не улучшаются."; return; }
        const int price = run_->forgePrice(it);
        if (run_->party().coins < price) {
            forgeMsg_ = fmt("Не хватает монет: нужно %d, есть %d.", price, run_->party().coins);
            return;
        }
        if (run_->forgeUpgrade(invSel_))
            forgeMsg_ = fmt("Улучшено: %s теперь ур.%d.", bag[invSel_].name.c_str(), bag[invSel_].tier);
    };

    // Снятие отрицательных свойств уникальной вещи из событий (вместо улучшения).
    const auto tryRemovePenalty = [&]() {
        Item* target = nullptr;
        Hero* owner = nullptr;
        if (invSel_ >= 0 && invSel_ < static_cast<int>(bag.size())) {
            Item& it = bag[invSel_];
            if (it.eventPenaltyAtk != 0 || it.eventPenaltyDef != 0) target = &it;
        }
        if (!target) {
            for (Hero& h : run_->partyMutable().heroes) {
                for (std::optional<Item>* slot : {&h.weapon, &h.armor}) {
                    if (*slot && ((*slot)->eventPenaltyAtk != 0 || (*slot)->eventPenaltyDef != 0)) {
                        target = &**slot;
                        owner = &h;
                        break;
                    }
                }
                if (target) break;
            }
        }
        if (!target) { forgeMsg_ = "Нет отрицательных свойств. Выбери вещь в рюкзаке."; return; }
        if (run_->party().coins < 5) { forgeMsg_ = "Не хватает монет: 5."; return; }
        run_->partyMutable().coins -= 5;
        target->eventPenaltyAtk = 0;
        target->eventPenaltyDef = 0;
        if (owner) owner->recalc();
        forgeMsg_ = "Отрицательные свойства очищены (-5 монет).";
    };

    if (IsKeyPressed(KEY_E)) tryRemovePenalty();

    if (IsKeyPressed(KEY_ESCAPE) || (IsKeyPressed(KEY_ENTER) && invSel_ < 0)) {
        run_->leaveForge();
        forgeMsg_.clear();
        return;
    }
    if (IsKeyPressed(KEY_ENTER)) { tryUpgrade(); return; }
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;

    if (inR(m, forgeLeaveButton())) {
        run_->leaveForge();
        forgeMsg_.clear();
        return;
    }
    if (inR(m, forgeButton())) { tryUpgrade(); return; }
    for (int i = 0; i < static_cast<int>(bag.size()) && i < kBagCells; ++i) {
        if (!inR(m, forgeCell(i))) continue;
        invSel_ = (invSel_ == i) ? -1 : i;
        forgeMsg_.clear();
        return;
    }
}

void Game::drawForge() {
    const Vector2 m = mouse();
    const Color bronze = roomColor(RoomType::Forge);
    auto& bag = run_->partyMutable().bag;
    drawBackground("backgrounds/arena.png", kGridX, kGridY, kArenaW, kArenaH);
    DrawRectangle(kGridX, kGridY, kArenaW, kArenaH,
                  tex("backgrounds/arena.png") ? Color{18, 12, 8, 170} : Color{28, 22, 18, 255});
    DrawRectangleLines(kGridX, kGridY, kArenaW, kArenaH, bronze);

    drawText("КУЗНИЦА", kGridX + 20.f, kGridY + 12.f, 34, bronze);
    drawText("Выбери вещь слева - результат и цена справа.", kGridX + 22.f, kGridY + 56.f, 15, kDim);
    drawCoin(kGridX + 556.f, kGridY + 30.f, 11.f);
    drawText(fmt("Монеты: %d", run_->party().coins), kGridX + 574.f, kGridY + 18.f, 22, kCoin);
    if (run_->hasLivingSeidmard())
        drawText("Сейдмард: скидка 20% на улучшение.", kGridX + 430.f, kGridY + 66.f, 14, roleColor(Role::Seidmard));

    // Уникальное оружие из событий можно очистить от отрицательных свойств (E).
    bool hasEventPenalty = false;
    for (const Item& it : bag) hasEventPenalty |= it.eventPenaltyAtk != 0 || it.eventPenaltyDef != 0;
    for (const Hero& h : run_->party().heroes)
        for (const auto* slot : {&h.weapon, &h.armor})
            if (*slot) hasEventPenalty |= (*slot)->eventPenaltyAtk != 0 || (*slot)->eventPenaltyDef != 0;
    if (hasEventPenalty)
        drawTextCentered("E - снять отрицательные свойства (-5 монет)", kScreenW / 2.f, 76.f, 15, kCoin);

    // ---- слева: рюкзак. Цена прямо на ячейке, чтобы не нужно было наводить курсор.
    drawText(fmt("РЮКЗАК (%d/%d)", static_cast<int>(bag.size()), kBagCells),
             kGridX + 12.f, kGridY + 78.f, 16, kText);
    const Item* hoverItem = nullptr;
    for (int i = 0; i < kBagCells; ++i) {
        const R r = forgeCell(i);
        const Item* it = i < static_cast<int>(bag.size()) ? &bag[i] : nullptr;
        const bool hover = it && inR(m, r);
        drawBagCell(r.x, r.y, r.w, it, it && i == invSel_, hover);
        if (hover) hoverItem = it;
        if (!it) continue;
        const bool canUp = it->tier < 4 && it->kind != ItemKind::Potion;
        DrawRectangle(r.x + r.w - 44, r.y, 43, 20, {0, 0, 0, 205});
        if (canUp) {
            const int price = run_->forgePrice(*it);
            drawCoin(r.x + r.w - 37.f, r.y + 10.f, 5.f);
            drawText(fmt("%d", price), static_cast<float>(r.x + r.w - 29), static_cast<float>(r.y + 2), 15,
                     run_->party().coins >= price ? kCoin : kBad);
        } else {
            drawTextCentered(it->tier >= 4 ? "MAX" : "-", r.x + r.w - 22.5f, r.y + 2.f, 14, kDim);
        }
    }

    // ---- справа: понятное сравнение "было -> станет" и кнопка подтверждения
    const int px = kGridX + 372, py = kGridY + 90, pw = 336, ph = 420;
    DrawRectangle(px, py, pw, ph, {30, 25, 22, 240});
    DrawRectangleLines(px, py, pw, ph, bronze);
    drawText("ЧТО ПОЛУЧИШЬ", px + 16.f, py + 12.f, 18, kAccent);

    if (invSel_ < 0 || invSel_ >= static_cast<int>(bag.size())) {
        const float cx = px + pw / 2.f;
        drawTextCentered("Выбери вещь в рюкзаке", cx, py + 84.f, 19, kText);
        drawTextCentered("здесь появится сравнение", cx, py + 112.f, 15, kDim);
        drawTextCentered("и точная цена улучшения.", cx, py + 134.f, 15, kDim);
        drawTextCentered("<<<", cx, py + 196.f, 32, bronze);
    } else {
        const Item& cur = bag[invSel_];
        const bool canUp = cur.tier < 4 && cur.kind != ItemKind::Potion;
        const int price = canUp ? run_->forgePrice(cur) : 0;
        const int fullPrice = canUp ? itemPrice(upgradeItem(cur)) * 60 / 100 : 0;
        const bool discounted = canUp && price < fullPrice;
        const bool afford = canUp && run_->party().coins >= price;

        drawText("СЕЙЧАС", px + 16.f, py + 44.f, 14, kDim);
        drawItemIcon(cur, px + 16.f, py + 66.f, 64.f);
        drawText(cur.name, px + 92.f, py + 68.f, 18, kText);
        drawStars(px + 92.f, py + 94.f, cur.tier, 5.f);
        drawText(itemBonusText(cur), px + 92.f, py + 116.f, 15, kText);

        // стрелка вниз: переводит взгляд от текущей вещи к результату
        const float ax = px + pw / 2.f;
        DrawLineV({ax - 24.f, py + 152.f}, {ax + 24.f, py + 152.f}, kAccent);
        DrawTriangle({ax + 31.f, py + 152.f}, {ax + 19.f, py + 146.f}, {ax + 19.f, py + 158.f}, kAccent);

        drawText("СТАНЕТ", px + 16.f, py + 180.f, 14, kDim);
        if (canUp) {
            const Item up = upgradeItem(cur);
            drawItemIcon(up, px + 16.f, py + 202.f, 64.f);
            drawText(up.name, px + 92.f, py + 204.f, 18, kGood);
            drawStars(px + 92.f, py + 230.f, up.tier, 5.f);
            drawText(itemBonusText(up), px + 92.f, py + 252.f, 15, kGood);
        } else {
            drawTextCentered(cur.tier >= 4 ? "Уже максимальный уровень" : "Зелье не улучшается",
                             ax, py + 216.f, 17, kBad);
        }

        if (canUp) {
            if (discounted) {
                // Старая цена - приглушённая, с тонкой линией ровно по середине цифр.
                const std::string oldPrice = fmt("%d", fullPrice);
                const float oldX = px + 16.f, oldY = py + 282.f;
                drawText("БЫЛО", oldX, oldY - 17.f, 12, kDim);
                drawText(oldPrice, oldX, oldY, 20, Color{150, 150, 158, 255});
                const float oldW = textWidth(oldPrice, 20.f);
                DrawLineV({oldX - 2.f, oldY + 11.f}, {oldX + oldW + 2.f, oldY + 11.f},
                          Color{190, 110, 110, 230});
                // Стрелку рисуем линиями: в шрифте нет символа "->" (он показывался как "?").
                const float ay = py + 300.f;
                DrawLineV({px + 58.f, ay}, {px + 86.f, ay}, bronze);
                DrawTriangle({px + 92.f, ay}, {px + 82.f, ay - 5.f}, {px + 82.f, ay + 5.f}, bronze);
                drawCoin(px + 108.f, py + 298.f, 6.f);
                drawText(fmt("%d", price), px + 118.f, py + 280.f, 30, kCoin);

                const std::string disc = "-20% Сейдмард";
                const float dw = textWidth(disc, 14.f);
                DrawRectangle(px + 196, py + 302, static_cast<int>(dw) + 16, 24, Color{45, 30, 55, 255});
                DrawRectangleLines(px + 196, py + 302, static_cast<int>(dw) + 16, 24, roleColor(Role::Seidmard));
                drawText(disc, px + 204.f, py + 307.f, 14, roleColor(Role::Seidmard));
            } else {
                drawCoin(px + 20.f, py + 298.f, 6.f);
                drawText(fmt("Цена: %d монет", price), px + 38.f, py + 282.f, 24, kCoin);
            }
            if (!afford)
                drawText(fmt("Не хватает %d мон.", price - run_->party().coins), px + 38.f, py + 316.f, 15, kBad);
        }

        const R b = forgeButton();
        const bool hoverBtn = inR(m, b);
        DrawRectangle(b.x, b.y, b.w, b.h,
                      !canUp || !afford ? Color{42, 40, 44, 255} : hoverBtn ? Color{72, 58, 34, 255} : Color{58, 46, 32, 255});
        DrawRectangleLines(b.x, b.y, b.w, b.h, canUp && afford ? (hoverBtn ? kAccent : bronze) : kGridLine);
        const char* label = !canUp ? (cur.tier >= 4 ? "МАКСИМАЛЬНЫЙ УРОВЕНЬ" : "ЗЕЛЬЯ НЕ УЛУЧШАЮТСЯ")
                           : !afford ? "НЕ ХВАТАЕТ МОНЕТ" : "УЛУЧШИТЬ";
        drawTextCentered(label, b.x + b.w / 2.f, b.y + 10.f, 19, canUp && afford ? kText : kDim);
        if (canUp && afford)
            drawTextCentered(fmt("за %d монет", price), b.x + b.w / 2.f, b.y + 30.f, 15, kCoin);
    }

    if (!forgeMsg_.empty()) {
        const Color col = forgeMsg_.rfind("Улучшено", 0) == 0 ? kGood
                        : forgeMsg_.rfind("Не хватает", 0) == 0 ? kBad : kAccent;
        drawText(forgeMsg_, px + 16.f, py + 400.f, 13, col);
    }
    drawTextCentered("Клик по вещи - выбрать   кнопка/Enter - улучшить   Esc - уйти   I - инвентарь",
                     kGridX + kArenaW / 2.f - 60.f, kGridY + kArenaH - 34.f, 14, kDim);
    const R lb = forgeLeaveButton();
    const bool leaveHover = inR(m, lb);
    DrawRectangle(lb.x, lb.y, lb.w, lb.h, leaveHover ? Color{52, 54, 64, 255} : kPanel);
    DrawRectangleLines(lb.x, lb.y, lb.w, lb.h, leaveHover ? kAccent : kGridLine);
    drawTextCentered("Уйти", lb.x + lb.w / 2.f, lb.y + 9.f, 15, leaveHover ? kText : kDim);

    // Подсказка рисуется последней - иначе ячейки ниже перекрывают её.
    if (hoverItem) drawItemTooltip(*hoverItem, m);
}

}  // namespace dc
