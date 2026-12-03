#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>

namespace dc {
using namespace ui;

// Награда за босса: предмет или артефакты, затем следующий этаж.

void Game::updateBossReward() {
    const Vector2 m = mouse();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const auto& opts = run_->bossRewardOptions();
    const int baseY = kGridY + 170;
    if (!run_->bossRewardClaimed()) {
        for (int i = 0; i < static_cast<int>(opts.size()) && i < 3; ++i) {
            const R r{kGridX + 22 + i * 228, baseY, 214, 240};
            if (click && inR(m, r)) { run_->claimBossRewardItem(i); return; }
        }
        const R art{kGridX + 22, baseY + 260, 680, 54};
        if (click && inR(m, art)) {
            run_->claimBossRewardArtifacts();  // остаток синхронизируется с профилем в Game::update
            return;
        }
        return;
    }
    const R cont{kGridX + 40, kGridY + 240, 300, 52};
    const R end{kGridX + 380, kGridY + 240, 300, 52};
    if (click && inR(m, cont)) {
        // Записываем победу над боссом/этажом, но не завершаем забег
        if (!run_->bossRewardRecorded()) {
            lastReward_ = profile_.recordFloorClear(run_->summary());
            run_->markBossRewardRecorded();
            saveProfile();
        }
        if (std::find(defeatedBosses_.begin(), defeatedBosses_.end(), bossId_) == defeatedBosses_.end()) defeatedBosses_.push_back(bossId_);
        run_->finishRunAfterBoss(false);
        ++currentFloor_;
        screen_ = Screen::Select;
        rollRun();
        saveRun();  // награда за этаж уже в профиле; сразу фиксируем и сейв забега
        setMessage(fmt("Этаж %d. Выбери следующего босса.", currentFloor_), false);
    } else if (click && inR(m, end)) {
        run_->finishRunAfterBoss(true);
    }
}

void Game::drawBossReward() {
    const Vector2 m = mouse();
    drawBackground("backgrounds/arena.png", kGridX, kGridY, kArenaW, kArenaH);
    DrawRectangle(kGridX, kGridY, kArenaW, kArenaH, tex("backgrounds/arena.png") ? Color{10, 12, 18, 180} : Color{20, 22, 30, 255});
    DrawRectangleLines(kGridX, kGridY, kArenaW, kArenaH, kAccent);
    drawText("НАГРАДА ЗА БОССА", kGridX + 20.f, kGridY + 12.f, 32, kAccent);
    drawText("Выбери: 1 предмет 4 тира из 3 или +3 артефакта.", kGridX + 22.f, kGridY + 56.f, 18, kDim);

    const auto& opts = run_->bossRewardOptions();
    const int baseY = kGridY + 110;
    if (!run_->bossRewardClaimed()) {
        for (int i = 0; i < static_cast<int>(opts.size()) && i < 3; ++i) {
            const Item& it = opts[i];
            const R r{kGridX + 22 + i * 228, baseY, 214, 240};
            const bool hover = inR(m, r);
            DrawRectangle(r.x, r.y, r.w, r.h, hover ? Color{46, 52, 66, 255} : kPanel);
            DrawRectangleLines(r.x, r.y, r.w, r.h, hover ? kAccent : tierColor(it.tier));
            drawBagCell(r.x + 75, r.y + 18, 64, &it, false, hover);
            drawTextCentered(it.name, r.x + r.w / 2.f, r.y + 96.f, 18, kText);
            drawTextCentered(itemKindName(it.kind), r.x + r.w / 2.f, r.y + 122.f, 15, kDim);
            for (const auto& line : wrap(itemBonusText(it), r.w - 20.f, 14)) {
                drawTextCentered(line, r.x + r.w / 2.f, r.y + 150.f, 14, kGood);
                break;
            }
            drawTextCentered("Выбрать", r.x + r.w / 2.f, r.y + 210.f, 18, hover ? kAccent : kText);
        }
        const R art{kGridX + 22, baseY + 260, 680, 54};
        const bool hoverA = inR(m, art);
        DrawRectangle(art.x, art.y, art.w, art.h, hoverA ? Color{60, 46, 78, 255} : kPanel);
        DrawRectangleLines(art.x, art.y, art.w, art.h, hoverA ? Color{190,150,255,255} : kGridLine);
        drawArtifact(art.x + 28.f, art.y + 27.f, 10.f);
        drawText("+3 артефакта", art.x + 50.f, art.y + 16.f, 24, Color{190,150,255,255});
        drawTextCentered("I - инвентарь, чтобы сразу надеть предмет", kGridX + kArenaW / 2.f, kGridY + kArenaH - 34.f, 16, kDim);
        return;
    }

    drawTextCentered("Награда получена. Что дальше?", kGridX + kArenaW / 2.f, kGridY + 150.f, 24, kGood);
    const R cont{kGridX + 40, kGridY + 240, 300, 52};
    const R end{kGridX + 380, kGridY + 240, 300, 52};
    const bool hc = inR(m, cont), he = inR(m, end);
    DrawRectangle(cont.x, cont.y, cont.w, cont.h, hc ? Color{46,52,66,255} : kPanel);
    DrawRectangle(end.x, end.y, end.w, end.h, he ? Color{60,40,40,255} : kPanel);
    DrawRectangleLines(cont.x, cont.y, cont.w, cont.h, hc ? kAccent : kGridLine);
    DrawRectangleLines(end.x, end.y, end.w, end.h, he ? kBad : kGridLine);
    drawTextCentered("Следующий этаж", cont.x + cont.w / 2.f, cont.y + 14.f, 24, kText);
    drawTextCentered("Закончить забег", end.x + end.w / 2.f, end.y + 14.f, 24, kText);
    drawTextCentered("После выбора предмет можно надеть через I", kGridX + kArenaW / 2.f, kGridY + kArenaH - 34.f, 16, kDim);
}

}  // namespace dc
