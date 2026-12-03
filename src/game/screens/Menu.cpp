#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"

namespace dc {
using namespace ui;

// Главное меню, пауза и настройки.

void Game::updateMainMenu() {
    const Vector2 m = mouse();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const bool hasSave = hasRunSave();
    int pick = IsKeyPressed(KEY_ENTER) ? 0 : -1;
    for (int i = 0; i < 7; ++i)
        if (click && inR(m, menuBtn(i))) pick = i;
    if (pick == 0) {
        if (runActive_) {
            // Забег уже в памяти (игрок вышел в меню, но не закрывал игру).
            // Возвращаемся на сохранённый экран, не перечитывая файл: так покупки
            // в «Наследии», сделанные после выхода, не откатятся старым сейвом.
            screen_ = saveScreen_;
            menuMsg_.clear();
            menuMsgBad_ = false;
        } else if (hasSave) {
            if (!loadRun()) {
                menuMsg_ = "Не удалось загрузить забег: файл повреждён или несовместим. Новую игру можно начать отдельно.";
                menuMsgBad_ = true;
            }
        } else {
            startNewGame();
        }
    } else if (pick == 1) {
        if (runActive_ || hasSave) {
            newGameFromMenu_ = true;
            newGameConfirm_ = true;
        } else {
            startNewGame();
        }
    } else if (pick == 2) {
        screen_ = Screen::Guide;
    } else if (pick == 3) {
        achScroll_ = 0.f;
        screen_ = Screen::Achievements;
    } else if (pick == 4) {
        legacyMsg_.clear();
        screen_ = Screen::Legacy;
    } else if (pick == 5) {
        settingsBack_ = Screen::MainMenu;
        screen_ = Screen::Settings;
    } else if (pick == 6) {
        quit_ = true;
    }
}

void Game::updatePause() {
    const Vector2 m = mouse();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    int pick = -1;
    for (int i = 0; i < 4; ++i)
        if (click && inR(m, menuBtn(i, 250))) pick = i;
    if (pick == 0) {
        screen_ = prevScreen_;
    } else if (pick == 1) {
        settingsBack_ = Screen::Pause;
        screen_ = Screen::Settings;
    } else if (pick == 2) {
        if (run_ && prevScreen_ == Screen::Run) syncArtifactsFromRun(true);  // остаток артефактов не должен откатиться
        saveRun();
        saveProfile();
        saveScreen_ = prevScreen_;
        menuMsg_ = "Забег сохранён. Продолжить можно в главном меню.";
        menuMsgBad_ = false;
        screen_ = Screen::MainMenu;
    } else if (pick == 3) {
        if (run_ && prevScreen_ == Screen::Run) syncArtifactsFromRun(true);
        saveRun();
        saveProfile();
        quit_ = true;
    }
}

void Game::updateNewGameConfirm() {
    const Vector2 m = mouse();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

    // «Нет» / Esc / N закрывают окно и оставляют текущий забег.
    if ((click && inR(m, kNewGameNoBtn)) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_N)) {
        newGameConfirm_ = false;
        newGameFromMenu_ = false;
        return;
    }
    // «Да» или Enter подтверждают сброс и возвращают к выбору героев.
    if ((click && inR(m, kNewGameYesBtn)) || IsKeyPressed(KEY_ENTER)) {
        newGameConfirm_ = false;
        newGameFromMenu_ = false;
        startNewGame();
    }
}

void Game::updateSettings() {
    if (displayFadeDir_ != 0 || displayChangePending_) return;  // переход уже идёт
    const Vector2 m = mouse();
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    const int n = static_cast<int>(resolutions_.size());
    for (int i = 0; i < n; ++i) {
        if (!inR(m, resBtn(i))) continue;
        settings_.width = resolutions_[i].w;
        settings_.height = resolutions_[i].h;
        // Fullscreen сохраняем: смена режима пройдёт с затемнением.
        settings_.customResolution = true;
        requestDisplayChange();
        return;
    }
    if (inRect(m, 440, 190 + n * 58 + 14, 400, 48)) {
        settings_.fullscreen = !settings_.fullscreen;
        settings_.customResolution = true;
        requestDisplayChange();
    } else if (inRect(m, 440, 190 + n * 58 + 84, 400, 48)) {
        screen_ = settingsBack_;
    }
}

void Game::drawMainMenu() {
    drawTextCentered("DUNGEON CARDS", kScreenW / 2.f, 90.f, 60, kAccent);
    drawTextCentered("Строй подземелье из карт, веди отряд, победи босса", kScreenW / 2.f, 170.f, 20, kDim);

    // постоянная валюта: артефакты (не сбрасываются между забегами)
    drawArtifact(kScreenW - 220.f, 36.f, 14.f);
    drawText(fmt("Артефакты: %d", profile_.artifacts), kScreenW - 198.f, 24.f, 24, Color{190, 150, 255, 255});

    const bool hasSave = hasRunSave();
    const bool canContinue = runActive_ || hasSave;
    const std::string labels[7] = {canContinue ? "Продолжить" : "Играть", "Новая игра", "Механики",
                                   fmt("Достижения  %d/%d", profile_.unlockedCount(), static_cast<int>(achievements().size())),
                                   "Наследие", "Настройки", "Выход"};
    for (int i = 0; i < 7; ++i) {
        const R r = menuBtn(i);
        drawButton(r.x, r.y, r.w, r.h, labels[i], false, true);
    }
    if (!menuMsg_.empty()) drawTextCentered(menuMsg_, kScreenW / 2.f, 208.f, 15, menuMsgBad_ ? kBad : kDim);
    drawTextCentered(fmt("Побед: %d из %d забегов.   Победа над боссом: +%d артефакта.", profile_.wins, profile_.runs, kBossArtifacts),
                     kScreenW / 2.f, 664.f, 15, kDim);
    drawTextCentered(fmt("Окно: %dx%d%s", GetScreenWidth(), GetScreenHeight(), settings_.fullscreen ? " (полный экран)" : ""),
                     kScreenW / 2.f, 686.f, 15, kDim);
}

void Game::drawPause() {
    DrawRectangle(0, 0, kScreenW, kScreenH, {0, 0, 0, 170});
    drawTextCentered("ПАУЗА", kScreenW / 2.f, 150.f, 44, kAccent);
    const char* labels[4] = {"Продолжить", "Настройки", "В главное меню", "Выйти из игры"};
    for (int i = 0; i < 4; ++i) {
        const R r = menuBtn(i, 250);
        drawButton(r.x, r.y, r.w, r.h, labels[i], false, true);
    }
    drawTextCentered("Esc - продолжить", kScreenW / 2.f, 570.f, 15, kDim);
}

void Game::drawNewGameConfirm() {
    DrawRectangle(0, 0, kScreenW, kScreenH, {0, 0, 0, 180});
    const R p = kNewGamePanel;
    DrawRectangle(p.x, p.y, p.w, p.h, kPanel);
    DrawRectangleLines(p.x, p.y, p.w, p.h, kAccent);
    drawTextCentered("НОВАЯ ИГРА", kScreenW / 2.f, p.y + 24.f, 32, kAccent);

    const auto lines = wrap(newGameFromMenu_ ? "Начать новый забег? Сохранённый забег будет удалён."
                                             : "Вы желаете закончить забег и начать новый?",
                            p.w - 60.f, 22);
    float ty = p.y + 82.f;
    for (const auto& line : lines) {
        drawTextCentered(line, kScreenW / 2.f, ty, 22, kText);
        ty += 30.f;
    }

    drawButton(kNewGameYesBtn.x, kNewGameYesBtn.y, kNewGameYesBtn.w, kNewGameYesBtn.h, "Да, начать новый", false, true);
    drawButton(kNewGameNoBtn.x, kNewGameNoBtn.y, kNewGameNoBtn.w, kNewGameNoBtn.h, "Нет, продолжить", false, true);
    drawTextCentered("Enter - подтвердить, Esc - отмена", kScreenW / 2.f, p.y + p.h - 26.f, 15, kDim);
}

void Game::drawSettings() {
    drawTextCentered("НАСТРОЙКИ", kScreenW / 2.f, 60.f, 44, kAccent);
    drawTextCentered("Разрешение окна", kScreenW / 2.f, 154.f, 22, kText);
    const int n = static_cast<int>(resolutions_.size());
    for (int i = 0; i < n; ++i) {
        const R r = resBtn(i);
        const bool cur = settings_.width == resolutions_[i].w && settings_.height == resolutions_[i].h;
        drawButton(r.x, r.y, r.w, r.h,
                   fmt("%d x %d%s%s", resolutions_[i].w, resolutions_[i].h,
                       i == 0 ? "  (родное)" : "", cur ? "  (текущее)" : ""), cur, true);
    }
    drawButton(440, 190 + n * 58 + 14, 400, 48, settings_.fullscreen ? "Полный экран: ВКЛ" : "Полный экран: ВЫКЛ", settings_.fullscreen, true);
    drawButton(440, 190 + n * 58 + 84, 400, 48, "Назад", false, true);
    drawTextCentered(fmt("Окно: %dx%d    Рендер: %dx%d",
                         GetScreenWidth(), GetScreenHeight(), settings_.width, settings_.height),
                     kScreenW / 2.f, 628.f, 16, kDim);
    drawTextCentered("Полный экран без смены режима монитора. Разрешение меняет буфер отрисовки. Esc - назад.",
                     kScreenW / 2.f, 654.f, 15, kDim);
}

}  // namespace dc
