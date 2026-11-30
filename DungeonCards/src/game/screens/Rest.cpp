#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>
#include <vector>

namespace dc {
using namespace ui;

// Привал: лечение, усиление и воскрешение.

namespace {

int restAtkBonus(const Hero& h) { return h.role == Role::Monk ? Run::kMonkBuffAtk : Run::kBuffAtk; }
int restDefBonus(const Hero& h) { return h.role == Role::Monk ? Run::kMonkBuffDef : Run::kBuffDef; }

}  // namespace

void Game::updateRestChoice() {
    Vector2 m = mouse();
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const auto& hs = run_->party().heroes;

    if (restStage_ == 0) {
        const int by = kGridY + 130, bw = 224, bh = 220;
        bool anyDead = false;
        for (const auto& h : hs) anyDead |= !h.alive();
        if (IsKeyPressed(KEY_ONE) || (click && inRect(m, kGridX + 14, by, bw, bh))) {
            run_->restHeal();
            stepTimer_ = 0.f;
            restMsg_.clear();
        } else if (IsKeyPressed(KEY_TWO) || (click && inRect(m, kGridX + 250, by, bw, bh))) {
            restStage_ = 1;
            restMsg_.clear();
            std::fill(std::begin(restPick_), std::end(restPick_), false);
        } else if (IsKeyPressed(KEY_THREE) || (click && inRect(m, kGridX + 486, by, bw, bh))) {
            const bool canCoins = run_->party().coins >= run_->reviveCoinCost();
            const bool canArtifact = run_->artifacts() >= run_->reviveArtifactCost();
            if (!anyDead) restMsg_ = "Павших героев нет.";
            else if (!run_->canRestReviveFree() && !canCoins && !canArtifact)
                restMsg_ = fmt("Бесплатная попытка использована. Нужно %d монет или %d артефакта. Есть: %d монет, %d артефактов.",
                               run_->reviveCoinCost(), run_->reviveArtifactCost(), run_->party().coins, run_->artifacts());
            else {
                restStage_ = 2;
                restMsg_.clear();
            }
        }
        return;
    }

    // стадия 2: выбор павшего героя и способа воскрешения (бесплатно, монеты, артефакты)
    if (restStage_ == 2) {
        std::vector<int> dead;
        for (int i = 0; i < static_cast<int>(hs.size()) && i < kMaxRoster; ++i)
            if (!hs[i].alive()) dead.push_back(i);
        if (IsKeyPressed(KEY_B) || dead.empty()) {
            restStage_ = 0;
            return;
        }
        for (int k = 0; k < static_cast<int>(dead.size()); ++k) {
            const int heroIdx = dead[k];
            const int rx = kGridX + 40, ry = kGridY + 112 + k * 84;
            const bool onFree = click && inRect(m, rx + 302, ry + 14, 106, 44);
            const bool onCoin = click && inRect(m, rx + 416, ry + 14, 106, 44);
            const bool onArtifact = click && inRect(m, rx + 530, ry + 14, 106, 44);
            if (!onFree && !onCoin && !onArtifact) continue;

            // 0 - бесплатная попытка, 1 - монеты, 2 - артефакты
            const int way = onFree ? 0 : onCoin ? 1 : 2;
            bool ok = false;
            if (way == 0) {
                ok = run_->restReviveFree(heroIdx);
            } else if (way == 2) {
                ok = run_->restReviveArtifact(heroIdx);
                if (ok) {
                    profile_.artifacts = run_->artifacts();
                    saveProfile();
                }
            } else {
                ok = run_->restRevive(heroIdx);
            }

            if (ok) {
                const int pct = way == 0 ? Run::kFreeRevivePct : way == 2 ? Run::kReviveArtifactPct : Run::kRevivePct;
                restMsg_ = fmt("%s воскрешён: %d%% здоровья.", hs[heroIdx].name.c_str(), pct);
                restStage_ = 0;
            } else if (way == 0) {
                restMsg_ = fmt("Попытка не удалась (шанс %d%%). Можно доплатить за гарантию.", run_->reviveChancePct());
            } else {
                restMsg_ = way == 2 ? "Не хватает артефактов." : "Не хватает монет.";
            }
            return;
        }
        return;
    }

    const int req = std::min(Run::kBuffTargets, run_->party().aliveCount());
    const int keys[4] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR};
    int picked = 0;
    for (int i = 0; i < static_cast<int>(hs.size()) && i < kMaxRoster; ++i) picked += restPick_[i] ? 1 : 0;

    for (int i = 0; i < static_cast<int>(hs.size()) && i < kMaxRoster; ++i) {
        if (!hs[i].alive()) continue;
        bool toggle = (i < 4 && IsKeyPressed(keys[i])) ||
                      (click && inRect(m, kGridX + 40, kGridY + 100 + i * 84, 640, 72));
        if (!toggle) continue;
        if (restPick_[i]) {
            restPick_[i] = false;
            --picked;
        } else if (picked < req) {
            restPick_[i] = true;
            ++picked;
        }
    }
    if (IsKeyPressed(KEY_B)) {
        restStage_ = 0;
        return;
    }
    if (IsKeyPressed(KEY_ENTER) && picked == req) {
        std::vector<int> idx;
        for (int i = 0; i < static_cast<int>(hs.size()) && i < kMaxRoster; ++i)
            if (restPick_[i]) idx.push_back(i);
        run_->restBuff(idx);
        stepTimer_ = 0.f;
    }
}

void Game::drawRestOverlay() {
    const auto& hs = run_->party().heroes;
    const float cx = kGridX + kArenaW / 2.f;
    DrawRectangle(kGridX, kGridY, kArenaW, kArenaH, {22, 26, 30, 255});
    DrawRectangleLines(kGridX, kGridY, kArenaW, kArenaH, kGood);
    Vector2 m = mouse();

    if (restStage_ == 0) {
        drawTextCentered("ПРИВАЛ", cx, kGridY + 22.f, 36, kGood);
        drawTextCentered("Отряд отдыхает. Как использовать время?", cx, kGridY + 72.f, 18, kDim);
        drawCoin(kGridX + 590.f, kGridY + 36.f, 10.f);
        drawText(fmt("Монеты: %d", run_->party().coins), kGridX + 606.f, kGridY + 24.f, 20, kCoin);
        drawArtifact(kGridX + 590.f, kGridY + 66.f, 10.f);
        drawText(fmt("Артефакты: %d", run_->artifacts()), kGridX + 606.f, kGridY + 54.f, 20, Color{190, 150, 255, 255});

        bool anyDead = false;
        for (const auto& h : hs) anyDead |= !h.alive();
        const bool canRevive = anyDead && (run_->canRestReviveFree() || run_->party().coins >= run_->reviveCoinCost() ||
                                          run_->artifacts() >= run_->reviveArtifactCost());

        const int bw = 224, bh = 220, by = kGridY + 130;
        const char* titles[3] = {"[1] Лечение", "[2] Усиление", "[3] Воскрешение"};
        const std::string descs[3] = {
            fmt("Все живые герои восстанавливают %d%% максимального здоровья.", run_->restHealPct()),
            fmt("Выбери двух героев: +%d АТК и +%d ЗАЩ до конца похода. Монах тренируется усерднее: +%d/%d.",
                Run::kBuffAtk, Run::kBuffDef, Run::kMonkBuffAtk, Run::kMonkBuffDef),
            fmt("Бесплатный шанс: %d%%. Гарантия: %d монет или %d артефакта. Можно повторять.",
                run_->reviveChancePct(), run_->reviveCoinCost(), run_->reviveArtifactCost())};
        const Color titleCols[3] = {kHeal, kAccent, kCoin};
        for (int k = 0; k < 3; ++k) {
            const int bx = kGridX + 14 + k * 236;
            const bool enabled = k < 2 || canRevive;
            const bool hover = inRect(m, bx, by, bw, bh) && enabled;   // ← hover только для активных
            DrawRectangle(bx, by, bw, bh, !enabled ? Color{26, 27, 34, 255} : hover ? Color{40, 48, 56, 255} : kPanel);
            DrawRectangleLines(bx, by, bw, bh, !enabled ? kGridLine : hover ? kAccent : kGridLine);
            // описание тоже приглушить:
            float ty = static_cast<float>(by + 56);
            for (const auto& l : wrap(descs[k], bw - 28.f, 16)) {
                drawText(l, static_cast<float>(bx + 14), ty, 16, enabled ? kText : kDim);
                ty += 21;
            }
            if (k == 2) {
                if (!anyDead) drawText("Павших героев нет", static_cast<float>(bx + 14), static_cast<float>(by + bh - 28), 15, kDim);
                else if (!canRevive) drawText("Нет попытки, монет и артефактов", static_cast<float>(bx + 14), static_cast<float>(by + bh - 28), 15, kBad);
                else if (!run_->canRestReviveFree()) drawText("Только за плату", static_cast<float>(bx + 14), static_cast<float>(by + bh - 28), 15, kCoin);
                else drawText(fmt("Бесплатно: шанс %d%%", run_->reviveChancePct()), static_cast<float>(bx + 14), static_cast<float>(by + bh - 28), 15, kGood);
            }
        }
        if (!restMsg_.empty()) drawText(restMsg_, kGridX + 16.f, kGridY + 358.f, 16, kAccent);

        
        drawText("Состояние отряда", static_cast<float>(kGridX + 30), static_cast<float>(kGridY + 380), 16, kAccent);
        for (int i = 0; i < static_cast<int>(hs.size()) && i < 4; ++i) {
            const Hero& h = hs[i];
            const int hx = kGridX + 30 + i * 172;
            drawText(h.name, static_cast<float>(hx), static_cast<float>(kGridY + 406), 16, h.alive() ? kText : kDim);
            drawBar(hx, kGridY + 430, 150, 9, h.maxHp ? static_cast<float>(h.hp) / h.maxHp : 0.f, kGood);
            drawText(fmt("%d/%d", std::max(0, h.hp), h.maxHp), static_cast<float>(hx), static_cast<float>(kGridY + 444), 14, kDim);
        }
        return;
    }

    if (restStage_ == 2) {
        drawTextCentered("ВОСКРЕШЕНИЕ", cx, kGridY + 22.f, 34, kCoin);
        drawTextCentered("Выбери павшего героя", cx, kGridY + 64.f, 18, kDim);
        drawTextCentered(fmt("Бесплатно: шанс %d%%  |  Гарантия: %d мон. или %d арт.  |  ЗДР: %d / %d / %d%%",
                             run_->reviveChancePct(), run_->reviveCoinCost(), run_->reviveArtifactCost(),
                             Run::kFreeRevivePct, Run::kRevivePct, Run::kReviveArtifactPct),
                         cx, kGridY + 88.f, 14, kDim);
        drawCoin(kGridX + 560.f, kGridY + 30.f, 10.f);
        drawText(fmt("%d", run_->party().coins), kGridX + 576.f, kGridY + 18.f, 20, kCoin);
        drawArtifact(kGridX + 640.f, kGridY + 30.f, 10.f);
        drawText(fmt("%d", run_->artifacts()), kGridX + 656.f, kGridY + 18.f, 20, Color{190, 150, 255, 255});

        std::vector<int> dead;
        for (int i = 0; i < static_cast<int>(hs.size()) && i < kMaxRoster; ++i)
            if (!hs[i].alive()) dead.push_back(i);
        if (dead.empty()) {
            drawTextCentered("Павших героев нет.", cx, kGridY + 180.f, 22, kDim);
        }
        for (int k = 0; k < static_cast<int>(dead.size()); ++k) {
            const int i = dead[k];
            const Hero& h = hs[i];
            const int rx = kGridX + 40, ry = kGridY + 112 + k * 84;
            DrawRectangle(rx, ry, 640, 72, kPanel);
            DrawRectangleLines(rx, ry, 640, 72, kGridLine);
            drawIconBox(heroArt(h.role), "", Color{70, 70, 78, 255}, firstGlyph(h.name),
                        rx + 12.f, ry + 12.f, 48.f, Color{150, 150, 160, 255});
            drawText(fmt("%s  (пал)", h.name.c_str()), static_cast<float>(rx + 74), static_cast<float>(ry + 10), 22, kDim);
            drawText(fmt("ЗДР: %d%% / %d%% / %d%%", Run::kFreeRevivePct, Run::kRevivePct, Run::kReviveArtifactPct),
                     static_cast<float>(rx + 74), static_cast<float>(ry + 40), 15, kDim);

            const bool canFree = run_->canRestReviveFree();
            const bool canCoin = run_->party().coins >= run_->reviveCoinCost();
            const bool canArt = run_->artifacts() >= run_->reviveArtifactCost();
            R freeBtn{rx + 302, ry + 14, 106, 44};
            R coinBtn{rx + 416, ry + 14, 106, 44};
            R artBtn{rx + 530, ry + 14, 106, 44};
            drawButton(freeBtn.x, freeBtn.y, freeBtn.w, freeBtn.h, fmt("%d%% шанс", run_->reviveChancePct()), false, canFree);
            drawButton(coinBtn.x, coinBtn.y, coinBtn.w, coinBtn.h, fmt("%d мон.", run_->reviveCoinCost()), false, canCoin);
            drawButton(artBtn.x, artBtn.y, artBtn.w, artBtn.h, fmt("%d арт.", run_->reviveArtifactCost()), false, canArt);
        }
        if (!run_->canRestReviveFree())
            drawTextCentered("Бесплатная попытка в этом привале уже использована", cx, kGridY + kArenaH - 84.f, 14, kDim);
        if (!restMsg_.empty()) drawTextCentered(restMsg_, cx, kGridY + kArenaH - 62.f, 16, kAccent);
        drawTextCentered("Клик по кнопке    B - назад", cx, kGridY + kArenaH - 36.f, 18, kAccent);
        return;
    }

    const int req = std::min(Run::kBuffTargets, run_->party().aliveCount());
    int picked = 0;
    for (int i = 0; i < static_cast<int>(hs.size()) && i < kMaxRoster; ++i) picked += restPick_[i] ? 1 : 0;
    drawTextCentered("КОГО УСИЛИТЬ?", cx, kGridY + 20.f, 34, kAccent);
    drawTextCentered(fmt("Выбрано героев: %d из %d", picked, req), cx, kGridY + 66.f, 18, picked == req ? kGood : kDim);

    for (int i = 0; i < static_cast<int>(hs.size()) && i < kMaxRoster; ++i) {
        const Hero& h = hs[i];
        const int rx = kGridX + 40, ry = kGridY + 100 + i * 84;
        const bool hover = h.alive() && inRect(m, rx, ry, 640, 72);
        DrawRectangle(rx, ry, 640, 72, hover ? Color{40, 42, 54, 255} : kPanel);
        DrawRectangleLines(rx, ry, 640, 72, restPick_[i] ? kGood : kGridLine);
        if (restPick_[i]) DrawRectangleLines(rx + 1, ry + 1, 638, 70, kGood);
        const Color rc = h.alive() ? roleColor(h.role) : Color{70, 70, 78, 255};
        drawIconBox(heroArt(h.role), "", rc, firstGlyph(h.name), rx + 12.f, ry + 12.f, 48.f,
                    h.alive() ? Color{255, 255, 255, 255} : Color{110, 110, 120, 255});
        drawText(fmt("[%d] %s", i + 1, h.name.c_str()), static_cast<float>(rx + 74), static_cast<float>(ry + 10), 22,
                 h.alive() ? kText : kDim);
        if (!h.alive()) {
            drawText("пал - усилить нельзя", static_cast<float>(rx + 74), static_cast<float>(ry + 40), 16, kDim);
            continue;
        }
        drawText(fmt("АТК %d -> %d    ЗАЩ %d -> %d    ЗДР %d/%d", h.atk, h.atk + restAtkBonus(h), h.def,
                     h.def + restDefBonus(h), h.hp, h.maxHp),
                 static_cast<float>(rx + 74), static_cast<float>(ry + 40), 16, restPick_[i] ? kGood : kDim);
    }
    drawTextCentered("Enter - подтвердить    B - назад", cx, kGridY + kArenaH - 36.f, 18, picked == req ? kAccent : kDim);
}

}  // namespace dc
