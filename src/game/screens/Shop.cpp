#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"

namespace dc {
using namespace ui;

// Торговец: покупка лотов и обновление ассортимента.

void Game::updateShop() {
    const Vector2 m = mouse();
    if (IsKeyPressed(KEY_ENTER)) {
        run_->leaveShop();
        shopMsg_.clear();
        return;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && inR(m, shopLeaveButton())) {
        run_->leaveShop();
        shopMsg_.clear();
        return;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && inR(m, restockButton())) {
        if (run_->restockShop()) {
            shopMsg_ = fmt("Ассортимент обновлён: -%d монет.", Run::kShopRestockCost);
        } else {
            shopMsg_ = fmt("Не хватает монет: нужно %d, есть %d.", Run::kShopRestockCost, run_->party().coins);
        }
        return;
    }
    const auto* stock = run_->shopStock();
    if (!stock || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    for (int i = 0; i < static_cast<int>(stock->size()); ++i) {
        if (!inRect(m, kGridX + 20, kGridY + 88 + i * 76, 680, 68)) continue;
        const ShopOffer& o = (*stock)[i];
        if (o.sold) {
            shopMsg_ = "Этот лот уже продан.";
        } else if (run_->party().coins < run_->effectivePrice(o)) { 
            shopMsg_ = fmt("Не хватает монет: нужно %d, есть %d.", run_->effectivePrice(o), run_->party().coins); 
        } else if (run_->buy(i)) {
            shopMsg_ = "Куплено: " + o.item.name + ". Надеть - в инвентаре (I).";
        }
        return;
    }
}

void Game::drawShop() {
    const auto* stock = run_->shopStock();
    const Vector2 m = mouse();
    const Color teal = roomColor(RoomType::Shop);
    drawBackground("backgrounds/arena.png", kGridX, kGridY, kArenaW, kArenaH);
    DrawRectangle(kGridX, kGridY, kArenaW, kArenaH, tex("backgrounds/arena.png") ? Color{12, 16, 18, 170} : Color{22, 27, 30, 255});
    DrawRectangleLines(kGridX, kGridY, kArenaW, kArenaH, teal);
    drawText("ТОРГОВЕЦ", kGridX + 20.f, kGridY + 12.f, 34, teal);
    const R rb = restockButton();
    const bool canRestock = run_->party().coins >= Run::kShopRestockCost;
    DrawRectangle(rb.x, rb.y, rb.w, rb.h, kPanel);
    DrawRectangleLines(rb.x, rb.y, rb.w, rb.h, canRestock ? teal : kGridLine);
    drawTextCentered(fmt("Обновить: %d монет", Run::kShopRestockCost),
                     rb.x + rb.w / 2.f, rb.y + 10.f, 15, canRestock ? teal : kDim);
    drawCoin(kGridX + 590.f, kGridY + 30.f, 11.f);
    drawText(fmt("Монеты: %d", run_->party().coins), kGridX + 608.f, kGridY + 18.f, 20, kCoin);
    drawText("Товары: т1, т2 и редко т3. Клик по лоту - купить. В инвентаре (I) можно продать вещь за полцены.",
             kGridX + 22.f, kGridY + 58.f, 14, kDim);

    const Item* hoverItem = nullptr;
    if (stock) {
        for (int i = 0; i < static_cast<int>(stock->size()); ++i) {
            const ShopOffer& o = (*stock)[i];
            const R r{kGridX + 20, kGridY + 88 + i * 76, 680, 68};
            
            const int finalPrice = run_->effectivePrice(o);
            const bool afford = run_->party().coins >= finalPrice;   // ← по итоговой цене!     
            const bool hover = !o.sold && inR(m, r);
            if (hover) hoverItem = &o.item;
            DrawRectangle(r.x, r.y, r.w, r.h, o.sold ? Color{26, 28, 34, 255} : hover ? Color{42, 48, 58, 255} : kPanel);
            DrawRectangleLines(r.x, r.y, r.w, r.h, hover ? (afford ? kGood : kBad) : kGridLine);
            drawBagCell(r.x + 6, r.y + 3, 62, o.sold ? nullptr : &o.item, false, false);
            drawText(o.item.name, r.x + 82.f, r.y + 8.f, 21, o.sold ? kDim : kText);
            drawText(fmt("%s, ур.%d: %s", itemKindName(o.item.kind), o.item.tier, itemBonusText(o.item).c_str()),
                     r.x + 82.f, r.y + 38.f, 15, kDim);
            if (o.sold) {
                drawText("ПРОДАНО", r.x + r.w - 110.f, r.y + 22.f, 20, kDim);
            } else {
                drawCoin(r.x + r.w - 118.f, r.y + 34.f, 10.f);
                

                if (run_->hasLivingBard()) {
                    drawText(fmt("%d", o.price), r.x + r.w - 100.f, r.y + 20.f, 16, kDim);
                    DrawLineV({r.x + r.w - 100.f, r.y + 33.f}, {r.x + r.w - 60.f, r.y + 33.f}, kBad);
                    drawText(fmt("%d", finalPrice), r.x + r.w - 56.f, r.y + 20.f, 26, afford ? kGood : kBad);
                } else {
                    drawText(fmt("%d", finalPrice), r.x + r.w - 100.f, r.y + 20.f, 26, afford ? kGood : kBad);
                }
            }
        }
    }
    if (!shopMsg_.empty()) drawText(shopMsg_, kGridX + 22.f, kGridY + 478.f, 16, kAccent);
    const R lb = shopLeaveButton();
    const bool leaveHover = inR(m, lb);
    DrawRectangle(lb.x, lb.y, lb.w, lb.h, leaveHover ? Color{52, 54, 64, 255} : kPanel);
    DrawRectangleLines(lb.x, lb.y, lb.w, lb.h, leaveHover ? kAccent : kGridLine);
    drawTextCentered("Уйти", lb.x + lb.w / 2.f, lb.y + 9.f, 15, leaveHover ? kText : kDim);
    drawTextCentered("I - инвентарь (надеть покупки)", kGridX + kArenaW / 2.f - 60.f, kGridY + kArenaH - 34.f, 16, kDim);
    if (hoverItem) drawItemTooltip(*hoverItem, m);
}

}  // namespace dc
