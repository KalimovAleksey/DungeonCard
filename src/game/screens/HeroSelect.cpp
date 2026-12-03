#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>
#include <cmath>

namespace dc {
using namespace ui;

// Выбор отряда и рас.

void Game::updateRaceSelect() {
    const Vector2 m = mouse();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

    // Какая раса уже занята другим героем (или выбрана текущему).
    auto takenByOther = [&](int slot) {
        for (int h = 0; h < kPartySize; ++h)
            if (h != raceHero_ && racePick_[h] == slot) return true;
        return false;
    };

    // Выбор расы: клавиши 1..6 или клик по карточке.
    const int raceKeys[6] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX};
    for (int k = 0; k < 6; ++k) {
        const R r = raceCard(k);
        const bool pressed = IsKeyPressed(raceKeys[k]) || (click && inRect(m, r.x, r.y, r.w, r.h));
        if (!pressed) continue;
        if (takenByOther(k)) {
            setMessage("Эту расу уже выбрал другой герой.", true);
            continue;
        }
        // Повторный клик по своей расе снимает выбор.
        racePick_[raceHero_] = (racePick_[raceHero_] == k) ? -1 : k;
        setMessage("", false);
    }

    // Назад: к предыдущему герою или к выбору отряда.
    const bool back = IsKeyPressed(KEY_BACKSPACE) || (click && inRect(m, kRaceBackBtn.x, kRaceBackBtn.y,
                                                                      kRaceBackBtn.w, kRaceBackBtn.h));
    if (back) {
        if (raceHero_ > 0) {
            --raceHero_;
            setMessage("", false);
        } else {
            screen_ = Screen::Select;
            setMessage("Выбери четырёх героев и босса для похода.", false);
        }
        return;
    }

    // Далее: подтвердить для текущего героя, после четвёртого - начать поход.
    const bool next = IsKeyPressed(KEY_ENTER) || (click && inRect(m, kRaceNextBtn.x, kRaceNextBtn.y,
                                                                   kRaceNextBtn.w, kRaceNextBtn.h));
    if (!next) return;
    if (racePick_[raceHero_] < 0) {
        setMessage("Сначала выбери расу для этого героя.", true);
        return;
    }
    if (raceHero_ + 1 < kPartySize) {
        ++raceHero_;
        setMessage("", false);
        return;
    }

    // Применяем расы к выбранным героям (в порядке карточек отряда).
    int hero = 0;
    for (int i = 0; i < kMaxRoster && hero < kPartySize; ++i) {
        if (!chosen_[i]) continue;
        setHeroRace(roster_[i], offeredRaces_[racePick_[hero]]);
        ++hero;
    }
    newGame(nextSeed_);
}

void Game::updateSelect() {
    auto isDefeated = [&](int id) {
        return std::find(defeatedBosses_.begin(), defeatedBosses_.end(), id) != defeatedBosses_.end();
    };

    // босс из трёх: Q / W / E или клик по плитке (повторный клик - подробности)
    if (IsKeyPressed(KEY_Q) && !isDefeated(offered_[0])) bossPick_ = 0;
    if (IsKeyPressed(KEY_W) && !isDefeated(offered_[1])) bossPick_ = 1;
    if (IsKeyPressed(KEY_E) && !isDefeated(offered_[2])) bossPick_ = 2;

    if (IsKeyPressed(KEY_B)) showBossCard_ = !showBossCard_;
    if (showBossCard_) {
        if (IsKeyPressed(KEY_ENTER)) showBossCard_ = false;
        return;
    }

    float wheel = GetMouseWheelMove();
    if (wheel != 0.f) {
        selScrollTarget_ -= wheel * 40.f;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_PAGE_DOWN)) selScrollTarget_ += 60.f;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_PAGE_UP)) selScrollTarget_ -= 60.f;

    // Ограничиваем прокрутку
    float maxScroll = std::max(0.f, selContentH_ - selViewH_);
    selScrollTarget_ = std::max(0.f, std::min(selScrollTarget_, maxScroll));

    // Плавная интерполяция
    selScroll_ += (selScrollTarget_ - selScroll_) * 15.f * GetFrameTime();
    if (std::abs(selScroll_ - selScrollTarget_) < 0.5f) selScroll_ = selScrollTarget_;

    const int keys[kMaxRoster] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX,
                                  KEY_SEVEN, KEY_EIGHT, KEY_NINE, KEY_ZERO, KEY_MINUS};
    Vector2 m = mouse();
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (currentFloor_ == 1) {
        for (int i = 0; i < static_cast<int>(roster_.size()) && i < kMaxRoster; ++i) {
            int x = kSelX + (i % 4) * (kSelCardW + kSelGap);
            int y = static_cast<int>(kSelY + (i / 4) * (kSelCardH + kSelGap) - selScroll_);

            // Кнопки вариантов (все парные роли и стойки Монаха)
            // обрабатываем раньше, чем клик по всей карточке,
            // иначе выбор варианта снимал бы героя.
            bool variantClicked = false;
            const auto variants = heroVariants(roster_[i].role);
            for (int v = 0; v < static_cast<int>(variants.size()); ++v) {
                const R r = variantRect(x, y, v, static_cast<int>(variants.size()));
                if (!click || !inRect(m, r.x, r.y, r.w, r.h)) continue;
                const Role variant = variantRole(roster_[i].role, variants[v].id);
                if (!profile_.isVariantUnlocked(variant)) {
                    if (profile_.buyVariant(variant)) {
                        if (run_) run_->setArtifacts(profile_.artifacts);  // трата должна попасть и в сейв забега
                        saveProfile();
                        setHeroVariant(roster_[i], variants[v].id);
                        saveRun();  // выбор варианта тоже должен пережить перезапуск
                        setMessage(fmt("Открыт подкласс: %s (-%d артефактов).", variants[v].label.c_str(),
                                       kVariantUnlockCost),
                                   false);
                    } else {
                        setMessage(fmt("Для открытия нужно %d артефактов, а есть %d.", kVariantUnlockCost,
                                       profile_.artifacts),
                                   true);
                    }
                    variantClicked = true;
                    break;
                }
                setHeroVariant(roster_[i], variants[v].id);
                setMessage("", false);
                variantClicked = true;
                break;
            }
            if (variantClicked) continue;

            bool toggle = IsKeyPressed(keys[i]) || (click && inRect(m, x, y, kSelCardW, kSelCardH));
            if (!toggle) continue;
            if (chosen_[i]) {
                chosen_[i] = false;
                setMessage("", false);
            } else if (chosenCount() < kPartySize) {
                chosen_[i] = true;
                setMessage("", false);
            } else {
                setMessage("Уже выбрано 4 героя. Сними выбор с кого-нибудь.", true);
            }
        }
    }
    for (int i = 0; i < 3; ++i) {
        if (click && inRect(m, 520 + i * 246, 630, 238, 62)) {
            if (isDefeated(offered_[i])) continue;
            if (bossPick_ == i) showBossCard_ = true;
            bossPick_ = i;
        }
    }
    bossId_ = offered_[bossPick_];
    if (IsKeyPressed(KEY_ENTER)) {
        if (chosenCount() == kPartySize) {
            if (currentFloor_ == 1) {
                std::fill(racePick_, racePick_ + kPartySize, -1);
                raceHero_ = 0;
                screen_ = Screen::RaceSelect;
                setMessage("Выбери расу для каждого героя.", false);
            } else {
                nextFloor();
            }
        } else {
            setMessage(fmt("Нужно выбрать ровно %d героя.", kPartySize), true);
        }
    }
}

void Game::drawSelect() {
    drawText("ВЫБОР ОТРЯДА", kSelX, 20, 32, kAccent);
    if (currentFloor_ == 1) {
        drawText("Выбери четырёх героев (клик или 1-8) и босса (Q/W/E). Enter - выбрать расы.",
                 kSelX, 60, 16, kDim);
    } else {
        drawText(fmt("ЭТАЖ %d. Выбери следующего босса (Q/W/E). Отряд сохраняется с прошлого этажа.", currentFloor_),
                 kSelX, 60, 16, kAccent);
    }
    drawText(fmt("Выбрано: %d/%d", chosenCount(), kPartySize), 1100, 28, 22,
             chosenCount() == kPartySize ? kGood : kText);
    drawArtifact(1050, 66, 9.f);
    drawText(fmt("Артефакты: %d", profile_.artifacts), 1066, 56, 18, Color{190, 150, 255, 255});

    Vector2 m = mouse();
    const int maxVal[4] = {45, 12, 5, 8};
    const char* labels[4] = {"ЗДР", "АТК", "ЗАЩ", "СКР"};
    const Color barCols[4] = {{110, 210, 130, 255}, {235, 110, 80, 255}, {100, 150, 235, 255}, {240, 210, 90, 255}};

    // Карточки (особенно нижний ряд с Бардом) не должны заезжать на текст
    // и панель выбора босса: обрезаем их по области прокрутки.
    beginScissor(kSelX, kSelY, 4 * (kSelCardW + kSelGap), static_cast<int>(selViewH_));
    for (int i = 0; i < static_cast<int>(roster_.size()) && i < kMaxRoster; ++i) {
        const Hero& h = roster_[i];
        const int x = kSelX + (i % 4) * (kSelCardW + kSelGap);
        const int y = static_cast<int>(kSelY + (i / 4) * (kSelCardH + kSelGap) - selScroll_);

        // ЖЕСТКАЯ ОБРЕЗКА: карточка рисуется только внутри окна
        if (y + kSelCardH < kSelY || y > kSelY + selViewH_) continue;
        const bool hover = inRect(m, x, y, kSelCardW, kSelCardH) && !showBossCard_;
        const bool ch = chosen_[i];
        const Color rc = roleColor(h.role);

        DrawRectangle(x, y, kSelCardW, kSelCardH, hover ? Color{40, 42, 54, 255} : kPanel);
        DrawRectangle(x, y, 8, kSelCardH, rc);
        DrawRectangleLines(x, y, kSelCardW, kSelCardH, ch ? kGood : kGridLine);
        if (ch) {
            DrawRectangleLines(x + 1, y + 1, kSelCardW - 2, kSelCardH - 2, kGood);
            DrawRectangleLines(x + 2, y + 2, kSelCardW - 4, kSelCardH - 4, kGood);
        }

        drawIconBox(heroArt(h.role), "", rc, firstGlyph(h.name), x + 20.f, y + 14.f, 44.f);
        drawText(h.name, x + 74.f, y + 10.f, 26, kText);
        drawText(roleTitle(h.role), x + 74.f, y + 40.f, 16, kDim);
        drawText(fmt("[%d]", i + 1), x + kSelCardW - 34.f, y + 8.f, 14, kDim);

        const int vals[4] = {h.maxHp, h.atk, h.def, h.spd};
        for (int k = 0; k < 4; ++k) {
            const int ry = y + 72 + k * 24;
            drawText(labels[k], x + 20.f, static_cast<float>(ry), 15, kDim);
            drawBar(x + 70, ry + 5, 150, 10, static_cast<float>(vals[k]) / maxVal[k], barCols[k]);
            drawText(fmt("%d", vals[k]), x + 232.f, static_cast<float>(ry), 16, kText);
        }

        const auto variants = heroVariants(h.role);
        if (!variants.empty()) {
            // Универсальные кнопки вариантов: все парные роли и стойки Монаха.
            // Список не зависит от текущей роли.
            const int current = heroVariant(h);
            for (int v = 0; v < static_cast<int>(variants.size()); ++v) {
                const R r = variantRect(x, y, v, static_cast<int>(variants.size()));
                const bool sel = v == current;
                const bool locked = !profile_.isVariantUnlocked(variantRole(h.role, variants[v].id));
                const bool hov = currentFloor_ == 1 && inRect(m, r.x, r.y, r.w, r.h);
                DrawRectangle(r.x, r.y, r.w, r.h,
                              sel ? Color{46, 58, 50, 255}
                                  : locked ? Color{38, 30, 34, 255}
                                           : hov ? Color{52, 56, 74, 255} : Color{32, 34, 44, 255});
                DrawRectangleLines(r.x, r.y, r.w, r.h, sel ? kGood : locked ? kBad : hov ? kAccent : kGridLine);
                const std::string label = locked ? fmt("Открыть %d", kVariantUnlockCost) : variants[v].label;
                drawTextCentered(label, r.x + r.w / 2.f, r.y + 6.f, 14, sel ? kGood : locked ? kDim : kText);
            }
            float dy = static_cast<float>(y + 210);
            int descLines = 0;
            for (const auto& l : wrap(variants[current].desc, kSelCardW - 36.f, 12)) {
                if (descLines++ >= 2) break;
                drawText(l, static_cast<float>(x + 20), dy, 12, kDim);
                dy += 14.f;
            }
        } else {
            float ay = static_cast<float>(y + 176);
            int lines = 0;
            for (const auto& l : wrap(roleAbility(h.role), kSelCardW - 36.f, 15)) {
                if (lines++ >= 4) break;
                drawText(l, static_cast<float>(x + 20), ay, 15, kText);
                ay += 18;
            }
        }
        if (ch) drawText("ВЫБРАН", x + kSelCardW - 92.f, y + 40.f, 16, kGood);
        if (currentFloor_ > 1) {
            DrawRectangle(x, y, kSelCardW, kSelCardH, {0, 0, 0, 150});
        }
    }
    EndScissorMode();

    if (!message_.empty()) drawText(message_, kSelX, 640, 20, messageBad_ ? kBad : kGood);
    if (chosenCount() == kPartySize) drawText("Enter - выбрать расы", kSelX, 672, 22, kAccent);
    else drawText(fmt("Нужно выбрать ещё: %d", kPartySize - chosenCount()), kSelX, 672, 20, kDim);

    // три предложенных босса: выбери одного (Q / W / E или клик)
    drawText("Финальный босс забега (Q/W/E, клик; B - подробности):", 520.f, 608.f, 14, kDim);
    const char* keyNames[3] = {"Q", "W", "E"};
    auto isDefeated = [&](int id) {
        return std::find(defeatedBosses_.begin(), defeatedBosses_.end(), id) != defeatedBosses_.end();
    };
    for (int i = 0; i < 3; ++i) {
        const int bx = 520 + i * 246, by = 630;
        const BossInfo& b = bossInfo(offered_[i]);
        const bool sel = bossPick_ == i;
        const bool hover = inRect(m, bx, by, 238, 62) && !showBossCard_;
        const Color bc = bossColor(offered_[i]);
        DrawRectangle(bx, by, 238, 62, hover ? Color{40, 42, 54, 255} : kPanel);
        DrawRectangleLines(bx, by, 238, 62, sel ? bc : kGridLine);
        if (sel) {
            DrawRectangleLines(bx + 1, by + 1, 236, 60, bc);
            DrawRectangleLines(bx + 2, by + 2, 234, 58, bc);
        }
        drawIconBox(bossArt(offered_[i]), "", bc, firstGlyph(b.name), bx + 8.f, by + 11.f, 40.f);
        drawText(b.name, bx + 56.f, by + 7.f, 17, sel ? bc : kText);
        drawText(b.title, bx + 56.f, by + 30.f, 13, kDim);
        drawText(sel ? "выбран" : "", bx + 56.f, by + 45.f, 12, kGood);
        drawText(keyNames[i], bx + 222.f, by + 4.f, 12, kDim);
        if (isDefeated(offered_[i])) {
            DrawRectangle(bx, by, 238, 62, {0, 0, 0, 150}); // затемняем
            drawText("ПРОЙДЕН", bx + 56.f, by + 20.f, 16, kBad);
        }
    }

    if (showBossCard_) {
        DrawRectangle(0, 0, kScreenW, kScreenH, {0, 0, 0, 190});
        drawBossCard(190, 50, 900, 560, bossId_);
        drawTextCentered("B / Enter - закрыть", kScreenW / 2.f, 624.f, 18, kAccent);
    }
    if (selContentH_ > selViewH_) {
        const int trackX = kSelX + 4 * (kSelCardW + kSelGap) - 30;
        const int trackY = kSelY;
        const int trackH = static_cast<int>(selViewH_);
        const int trackW = 16;

        DrawRectangle(trackX, trackY, trackW, trackH, {30, 32, 42, 200});

        float ratio = selViewH_ / selContentH_;
        int thumbH = std::max(30, static_cast<int>(trackH * ratio));

        float scrollRatio = selScroll_ / std::max(1.f, selContentH_ - selViewH_);
        int thumbY = trackY + static_cast<int>((trackH - thumbH) * scrollRatio);

        DrawRectangle(trackX, thumbY, trackW, thumbH, kAccent);
    }
}

// -------------------------------------------------------------- выбор расы

void Game::drawRaceSelect() {
    drawText("ВЫБОР РАСЫ", 190.f, 20.f, 32, kAccent);

    // Список выбранных героев: текущий подсвечивается, выбранные расы видны.
    int hero = 0;
    for (int i = 0; i < kMaxRoster && hero < kPartySize; ++i) {
        if (!chosen_[i]) continue;
        const Hero& h = roster_[i];
        const int x = 190 + hero * 260;
        const bool cur = hero == raceHero_;
        const bool picked = racePick_[hero] >= 0;
        DrawRectangle(x, 78, 248, 56, cur ? Color{46, 58, 50, 255} : kPanel);
        DrawRectangleLines(x, 78, 248, 56, cur ? kGood : picked ? kGridLine : Color{70, 70, 80, 255});
        drawText(fmt("%d. %s", hero + 1, h.name.c_str()), x + 10.f, 84.f, 16, cur ? kGood : kText);
        drawText(roleTitle(h.role), x + 10.f, 106.f, 13, kDim);
        if (picked) {
            const RaceInfo& ri = raceInfo(static_cast<Race>(offeredRaces_[racePick_[hero]]));
            // Прижимаем имя расы к правому краю карточки и при необходимости
            // уменьшаем шрифт, чтобы длинные названия не вылезали за рамку.
            float fs = 14.f;
            while (fs > 10.f && textWidth(ri.name, fs) > 120.f) fs -= 1.f;
            drawText(ri.name, x + 238.f - textWidth(ri.name, fs), 92.f, fs, kGood);
        }
        ++hero;
    }

    drawText(fmt("Герой %d из %d. Выбери расу: 1-6 или клик. Повторная раса недоступна. Backspace - назад.",
                 raceHero_ + 1, kPartySize), 190.f, 134.f, 15, kDim);

    const Vector2 m = mouse();
    for (int k = 0; k < 6; ++k) {
        const R r = raceCard(k);
        const RaceInfo& ri = raceInfo(static_cast<Race>(offeredRaces_[k]));
        bool taken = false;
        for (int h = 0; h < kPartySize; ++h)
            if (h != raceHero_ && racePick_[h] == k) taken = true;
        const bool sel = racePick_[raceHero_] == k;
        const bool hover = inRect(m, r.x, r.y, r.w, r.h);
        DrawRectangle(r.x, r.y, r.w, r.h, sel ? Color{46, 58, 50, 255} : hover ? Color{40, 42, 54, 255} : kPanel);
        DrawRectangleLines(r.x, r.y, r.w, r.h, sel ? kGood : taken ? Color{70, 50, 50, 255} : kGridLine);
        drawText(fmt("[%d] %s", k + 1, ri.name), r.x + 14.f, r.y + 12.f, 20, sel ? kGood : kText);
        float dy = static_cast<float>(r.y + 46);
        for (const auto& line : wrap(ri.desc, r.w - 28.f, 13)) {
            drawText(line, r.x + 14.f, dy, 13, kDim);
            dy += 17.f;
        }
        if (taken) drawText("уже выбрана", r.x + r.w - 120.f, r.y + 12.f, 13, kBad);
    }

    if (!message_.empty()) drawText(message_, 190.f, 626.f, 18, messageBad_ ? kBad : kGood);
    drawButton(kRaceBackBtn.x, kRaceBackBtn.y, kRaceBackBtn.w, kRaceBackBtn.h, "Назад",
               false, true);
    drawButton(kRaceNextBtn.x, kRaceNextBtn.y, kRaceNextBtn.w, kRaceNextBtn.h,
               raceHero_ + 1 == kPartySize ? "Начать поход" : "Следующий герой",
               true, racePick_[raceHero_] >= 0);
}

}  // namespace dc
