#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>
#include <cmath>

namespace dc {
using namespace ui;

// Поход: шаг по комнатам, скорость боя и панель отряда.

void Game::updateRun(float dt) {
    if (IsKeyPressed(KEY_SPACE)) paused_ = !paused_;
    if (IsKeyPressed(KEY_UP) && speedIdx_ < 4) ++speedIdx_;
    if (IsKeyPressed(KEY_DOWN) && speedIdx_ > 0) --speedIdx_;

    const float animDt = paused_ ? 0.f : dt * kSpeeds[speedIdx_];
    if (run_->fightId() != lastFightId_) {
        lastFightId_ = run_->fightId();
        clearAnims();
    }
    updateAnims(animDt);

    // маркер отряда плавно скользит в текущую комнату
    {
        const Vec2i p = run_->partyPos();
        Vector2 target{kGridX + p.x * kCell + kCell / 2.f, kGridY + p.y * kCell + kCell / 2.f + 22.f};
        float dx = target.x - markerPos_.x, dy = target.y - markerPos_.y;
        float len = std::sqrt(dx * dx + dy * dy), step = 700.f * dt;
        if (len <= step) markerPos_ = target;
        else markerPos_ = {markerPos_.x + dx / len * step, markerPos_.y + dy / len * step};
    }

    // привал: ждём решения игрока, время стоит
    if (run_->phase() == RunPhase::RestChoice) {
        if (!inRest_) {
            inRest_ = true;
            restStage_ = 0;
            restActionDone_ = false;
            std::fill(std::begin(restPick_), std::end(restPick_), false);
        }
        updateRestChoice();
        return;
    }
    inRest_ = false;

    // Инвентарь: I / Tab или кнопка на карте (кнопка только открывает,
    // закрытие - кнопкой внутри инвентаря, чтобы не ловить клики под оверлеем).
    const bool invToggleClick = run_->canManage() && !invOpen_ &&
                                IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && inR(mouse(), invToggleButton());
    if (((IsKeyPressed(KEY_I) || IsKeyPressed(KEY_TAB)) || invToggleClick) && run_->canManage()) {
        invOpen_ = !invOpen_;
        invSel_ = -1;
        invMsg_.clear();
        clearDrag();
    }
    if (!run_->canManage()) {
        invOpen_ = false;
        clearDrag();
    }

    // после боя: показ закрывается сам, а найденная добыча сразу открывает инвентарь
    if (run_->phase() == RunPhase::Exploring && run_->combat() && !run_->finished()) {
        closeTimer_ += animDt;
        if (closeTimer_ > 1.0f) {
            run_->closeCombat();
            closeTimer_ = 0.f;
        }
    } else {
        closeTimer_ = 0.f;
    }
    if (run_->phase() == RunPhase::Exploring && !run_->combat() && run_->hasNewLoot()) {
        run_->ackLoot();
        invOpen_ = true;
        invSel_ = -1;
        invMsg_ = "Найдена добыча! Раздай предметы героям.";
        clearDrag();
    }

    switch (run_->phase()) {
        case RunPhase::BossIntro:
            if (invOpen_) {
                updateInventory();
            } else if (IsKeyPressed(KEY_ENTER)) {
                run_->beginBossFight();
                stepTimer_ = 0.f;
            }
            break;
        case RunPhase::Exploring:
            if (invOpen_) updateInventory();
            else if (!run_->combat()) updateExplore(dt);
            break;
        case RunPhase::Shop:
            if (invOpen_) updateInventory();
            else updateShop();
            break;
        case RunPhase::EventChoice:
            updateEventChoice();
            break;
        case RunPhase::Fighting:
            if (!paused_) {
                stepTimer_ += animDt;
                while (run_->phase() == RunPhase::Fighting && stepTimer_ >= kCombatStep) {
                    stepTimer_ -= kCombatStep;
                    run_->step();
                    onRunStep();
                }
            }
            break;
        case RunPhase::ForgeChoice:
            if (invOpen_) updateInventory();
            else updateForge();
            break;
        case RunPhase::BossReward:
            if (invOpen_) updateInventory();
            else updateBossReward();
            break;
        default:
            break;
    }

    if (run_->finished()) {
        endTimer_ += dt;
        if (endTimer_ > 1.6f) {
            recordRunResult();
            resultWin_ = run_->phase() == RunPhase::Victory;
            screen_ = Screen::Result;
            resultText_.clear();
        }
    }
}

// Ручное управление группой: W/A/S/D - шаг в соседнюю комнату через дверь.
void Game::updateExplore(float dt) {
    if (IsKeyPressed(KEY_T) && run_->openShop()) {  // вернуться к торговле, не выходя из комнаты
        shopMsg_.clear();
        return;
    }
    if (IsKeyPressed(KEY_G) && run_->openForge()) {   // G - кузница (T занят торговцем)
        invSel_ = -1;
        forgeMsg_.clear();
        return;
    }
    moveCd_ = std::max(0.f, moveCd_ - dt);
    if (moveCd_ > 0.f) return;
    Dir d;
    if (IsKeyDown(KEY_W)) d = North;
    else if (IsKeyDown(KEY_S)) d = South;
    else if (IsKeyDown(KEY_A)) d = West;
    else if (IsKeyDown(KEY_D)) d = East;
    else return;
    if (run_->move(d)) {
        moveCd_ = kMoveCooldown;
        stepTimer_ = 0.f;
    }
}

void Game::drawRunView() {
    drawGrid(false);
    if (!run_) return;
    const Run& r = *run_;
    const bool exploring = r.phase() == RunPhase::Exploring && !r.combat() && !invOpen_;

    DrawCircle(static_cast<int>(markerPos_.x), static_cast<int>(markerPos_.y), 9, kAccent);
    if (exploring) {
        const Vec2i p = r.partyPos();
        const char* keyNames[4] = {"W", "D", "S", "A"};
        for (int i = 0; i < kDirCount; ++i) {
            Dir d = static_cast<Dir>(i);
            if (!r.dungeon().linked(p, d)) continue;
            const Vec2i dv = dirDelta(d);
            const float hx = kGridX + p.x * kCell + kCell / 2.f + dv.x * (kCell / 2.f - 10.f);
            const float hy = kGridY + p.y * kCell + kCell / 2.f + dv.y * (kCell / 2.f - 10.f);
            DrawRectangle(static_cast<int>(hx) - 9, static_cast<int>(hy) - 9, 18, 18, {20, 20, 28, 220});
            drawTextCentered(keyNames[i], hx, hy - 8.f, 15, kAccent);
        }
    }

    drawText(fmt("Рюкзак: %d предм.   Зелий: %d   Монеты: %d", static_cast<int>(r.party().bag.size()),
                 r.party().potionCount(), r.party().coins), kGridX, kCardY - 14.f, 16, r.hasNewLoot() ? kAccent : kDim);

    // Постоянная подсказка по клавишам: W/A/S/D шаг, I инвентарь, T торговать, G кузница, Esc меню.
    {
        std::string keys = "WASD - шаг; I - инвентарь; Esc - меню";
        if (exploring && r.inShopRoom()) keys += "; T - торговать";
        if (exploring && r.inForgeRoom()) keys += "; G - кузница";
        drawTextCentered(keys, kScreenW / 2.f, kCardY - 34.f, 15, kDim);
    }
    if (exploring && r.dungeon().hasShop() && !r.dungeon().shopConnected())
        drawTextCentered("Торговец стоит, но не подключён: стыкуете комнаты (клетка у края) и вход.", kScreenW / 2.f, kCardY - 46.f, 15, kBad);
    float lx = kGridX, ly = kCardY + 10.f;
    int shown = 0;
    drawText("Недавняя добыча:", lx, ly, 14, kDim);
    ly += 20;
    for (int i = static_cast<int>(r.loot().size()) - 1; i >= 0 && shown < 7; --i, ++shown) {
        const Item& it = r.loot()[i];
        std::string t = fmt("%s [%d]", it.name.c_str(), it.tier);
        float w = textWidth(t, 15) + 14;
        if (lx + w > kGridX + 720) {
            lx = kGridX;
            ly += 20;
        }
        drawText(t, lx, ly, 15, itemColor(it.kind));
        lx += w;
    }

    if (r.combat()) drawArena();
    if (r.phase() == RunPhase::RestChoice) drawRestOverlay();
    else if (r.phase() == RunPhase::EventChoice) drawEventChoice();
    else if (invOpen_) drawInventory();
    else if (r.phase() == RunPhase::BossIntro) drawBossIntro();
    else if (r.phase() == RunPhase::Shop) drawShop();
    else if (r.phase() == RunPhase::ForgeChoice) drawForge();
    else if (r.phase() == RunPhase::BossReward) drawBossReward();

    DrawRectangle(kPanelX - 10, 10, kPanelW + 20, kScreenH - 20, kPanel);
    float y = 20;
    drawText("ПОХОД ОТРЯДА", kPanelX, y, 26, kAccent);
    if (r.phase() == RunPhase::Fighting && paused_) drawText("ПАУЗА", kPanelX + 290.f, y + 6.f, 16, kDim);
    y += 40;

    for (const Hero& h : r.party().heroes) {
        drawText(h.name, kPanelX, y, 17, h.alive() ? kText : kDim);
        drawText(fmt("АТК %d  ЗАЩ %d  СКР %d  ЗДР %d/%d", h.atk, h.def, h.spd, std::max(0, h.hp), h.maxHp), kPanelX + 100.f,
                 y + 1.f, 15, kDim);
        drawBar(kPanelX, static_cast<int>(y) + 22, 300, 8, h.maxHp ? static_cast<float>(h.hp) / h.maxHp : 0.f, kGood);
        y += 40;
    }
    // Скорость боя показывается всегда: клавиши ↑/↓ меняют её вне боя.
    if (r.phase() == RunPhase::Fighting || speedIdx_ != 0)
        drawText(fmt("Бой x%.1f  (↑/↓)", kSpeeds[speedIdx_]), kPanelX + 290.f, 30.f, 16, kDim);
    y += 2;
    drawCoin(kPanelX + 8.f, y + 11.f, 8.f);
    drawText(fmt("Монеты: %d", r.party().coins), kPanelX + 22.f, y + 1.f, 18, kCoin);
    drawArtifact(kPanelX + 190.f, y + 11.f, 8.f);
    drawText(fmt("Артефакты: %d", r.artifacts()), kPanelX + 204.f, y + 1.f, 18, Color{190, 150, 255, 255});
    y += 30;

    const float logTop = y;
    const float logBottom = kScreenH - 56.f;
    std::vector<std::string> lines;
    const auto& log = r.log();
    for (int i = static_cast<int>(log.size()) - 1; i >= 0 && lines.size() < 40; --i) {
        auto w = wrap(log[i], kPanelW, 15);
        for (int k = static_cast<int>(w.size()) - 1; k >= 0; --k) lines.push_back(w[k]);
    }
    int maxLines = static_cast<int>((logBottom - logTop) / 18);
    if (static_cast<int>(lines.size()) > maxLines) lines.resize(std::max(0, maxLines));
    float ly2 = logBottom - 18;
    for (const auto& l : lines) {
        drawText(l, kPanelX, ly2, 15, kText);
        ly2 -= 18;
    }

    // Кнопка открытия инвентаря внизу карты (закрытие - кнопкой внутри окна).
    if (run_->canManage() && !invOpen_) {
        const R ib = invToggleButton();
        const bool hover = inR(mouse(), ib);
        DrawRectangle(ib.x, ib.y, ib.w, ib.h, hover ? Color{52, 54, 66, 245} : Color{34, 36, 46, 235});
        DrawRectangleLines(ib.x, ib.y, ib.w, ib.h, hover ? kAccent : kGridLine);
        drawTextCentered("Инвентарь (I)", ib.x + ib.w / 2.f, ib.y + 8.f, 14, hover ? kText : kDim);
    }

    const char* hint = r.phase() == RunPhase::Fighting ? "Пробел - пауза   Вверх/Вниз - скорость боя   Esc - меню"
                  : r.phase() == RunPhase::EventChoice ? "Выбери вариант события цифрой или кликом"
                  : r.phase() == RunPhase::ForgeChoice ? "Выбери вещь - улучшить   Enter - подтвердить   Esc - уйти   I - инвентарь"
                  : r.phase() == RunPhase::BossReward ? "Выбери награду, затем следующий этаж или конец забега   I - инвентарь"
                  : "WASD - идти   I - инвентарь   T - торговец   G - кузница   Esc - меню";
    drawText(hint, kPanelX, kScreenH - 40.f, 15, kDim);
}

}  // namespace dc
