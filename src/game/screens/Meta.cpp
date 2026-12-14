#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>

namespace dc {
using namespace ui;

// Достижения, «Наследие», справка и экран результата забега.

void Game::updateAchievements() {
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.f) achScroll_ -= wheel * 40.f;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_PAGE_DOWN)) achScroll_ += 40.f;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_PAGE_UP)) achScroll_ -= 40.f;
    const int total = static_cast<int>(achievements().size());
    const int rows = (total + 1) / 2;
    const float contentH = 130.f + rows * 58.f + 20.f;
    const float maxScroll = std::max(0.f, contentH - (kScreenH - 70.f));
    achScroll_ = std::max(0.f, std::min(achScroll_, maxScroll));
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && inR(mouse(), kBackBtn)) screen_ = Screen::MainMenu;
}

// «Наследие»: покупка постоянных улучшений за артефакты; фон города.
void Game::updateLegacy() {
    const Vector2 m = mouse();
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    if (inR(m, kBackBtn)) {
        screen_ = Screen::MainMenu;
        return;
    }
    for (int u = 0; u < kUpgradeCount; ++u) {
        if (!inR(m, legacyBuyBtn(u))) continue;
        const UpgradeInfo& info = upgradeInfo(u);
        if (profile_.meta.maxed(u)) {
            legacyMsg_ = info.name + ": уже максимальный уровень.";
        } else if (profile_.artifacts < profile_.meta.nextCost(u)) {
            legacyMsg_ = fmt("Не хватает артефактов: нужно %d, есть %d.", profile_.meta.nextCost(u), profile_.artifacts);
        } else if (profile_.buyUpgrade(u)) {
            // Если забег продолжается, кошелёк в Run должен увидеть ту же трату,
            // иначе загрузка со старого экрана вернёт потраченные артефакты.
            if (run_) run_->setArtifacts(profile_.artifacts);
            saveProfile();
            saveRun();  // файл забега тоже должен знать о трате, иначе «Продолжить» её откатит
            legacyMsg_ = fmt("Улучшено: %s (ур. %d). Действует в следующих забегах.", info.name.c_str(), profile_.meta.level[u]);
        }
        return;
    }
}

void Game::updateGuide() {
    const float wheel = GetMouseWheelMove();
    if (wheel != 0.f) guideScroll_ -= wheel * 26.f;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_PAGE_DOWN)) guideScroll_ += 30.f;
    if (IsKeyPressed(KEY_UP)   || IsKeyPressed(KEY_PAGE_UP))   guideScroll_ -= 30.f;
    const bool back = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_BACKSPACE);
    if (back || (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && inR(mouse(), kBackBtn))) {
        screen_ = Screen::MainMenu;
        guideScroll_ = 0.f;
    }
}

void Game::drawGuide() {
    drawTextCentered("МЕХАНИКИ", kScreenW / 2.f, 16.f, 34, kAccent);
    drawTextCentered("Краткая справка: как устроен бой и что умеет каждый герой", kScreenW / 2.f, 62.f, 17, kDim);

    const int top = 92, h = 546;
    const int leftX = 32, leftW = 556;
    const int rightX = 608, rightW = kScreenW - rightX - 32;  // 640
    const int visibleTop = top + 5, visibleH = h - 10;

    DrawRectangle(leftX, top, leftW, h, Color{24, 26, 34, 240});
    DrawRectangleLines(leftX, top, leftW, h, kGridLine);
    DrawRectangle(rightX, top, rightW, h, Color{24, 26, 34, 240});
    DrawRectangleLines(rightX, top, rightW, h, kGridLine);

    // Медленная колонка «Механики»: прокручиваем только её, чтобы длинный список
// не наезжал на фон и правую колонку с героями.
    beginScissor(leftX, visibleTop, leftW, visibleH);
    float y = top + 30.f - guideScroll_;
    const auto section = [&](const char* title, const char* body) {
        drawText(title, leftX + 16.f, y, 17, kGood);
        y += 22.f;
        for (const auto& line : wrap(body, leftW - 32.f, 15.f)) {
            drawText(line, leftX + 16.f, y, 15, kText);
            y += 18.f;
        }
        y += 8.f;
    };
    drawText("КАК УСТРОЕН БОЙ", leftX + 16.f, y, 19, kAccent); y += 22.f;
    section("Ход боя и скорость", "Герой сначала атакует, затем применяет умение. СКР определяет, кто ходит чаще.");
    section("Защита и урон", "ЗАЩ вычитается из удара, но всегда проходит минимум 25% АТК. Руны снимают ЗАЩ для всей команды.");
    section("Строительство и босс", "В руке 4 карты комнат, а карта босса лежит в отдельном слоте (клавиша 5). Босса нельзя сбросить; его постановка, как и постановка любой комнаты, тратит одно размещение.");
    section("Элитные бои", "Со 2-го этажа часть обычных боёв становится элитными (красная рамка). В элитном бою элитный маг (игнорирует половину ЗАЩ), элитный вор (крадёт монеты до своей смерти) и двое телохранителей. Каждый слабее босса, но отряд опаснее 3-звёздочного боя. Награда: тир выше, артефакт и монеты.");
    section("Провокация", "Воин и Паладин получают в 3 раза больше вражеских атак. Ставь их вперёд, чтобы беречь лекарей.");
    section("Магия и руны", "Маг игнорирует половину ЗАЩ; каждые 3-й удар - арканный взрыв по всем (70% АТК). Сейдмард снимает броню.");
    section("Крит, ярость, вампиризм", "Крит даёт x2 урона (30% у Вора). Берсерк ниже 50% ЗДР бьёт ещё раз и даёт всем 10% вампиризма.");
    section("Лечение", "Жрица лечит самого раненого (до 60% ЗДР), Паладин - раз в 2 атаки (сначала себя), Друид - цепью по всем, если кто-то ранен.");
    section("Торговец и кузница", "Живой Бард даёт -15% у торговца. Живой Сейдмард даёт -20% за улучшение предмета в кузнице.");
    section("Торговец", "Появляется у края карты, но если его комната не стыкуется с подземельем — входа нет. Строй комнаты так, чтобы дверь торговца была соединена с подземельем.");
    section("Инвентарь", "Иконки снаряжения: оружие, броня, реликвия, зелья. Выбор кликом по ячейке; I/Tab - инвентарь вне боя: в походе, у торговца, в кузнице и на награде.");
    section("Кузница", "Улучшает оружие, броню и реликвии на один уровень (до 4-го). Зелья не улучшаются; цена скидывается до -20%, пока жив Сейдмард.");
    section("Расы", "После выбора отряда игроку предлагаются 6 случайных рас (новый набор на каждый забег). Каждый из четырёх героев берёт свою расу (без повторов) и сохраняет её до конца забега.");
    for (int i = 0; i < kRaceCount; ++i) {
        const RaceInfo& ri = raceInfo(static_cast<Race>(i));
        section(ri.name, ri.desc);
    }
    EndScissorMode();
    // Подстраиваем прокрутку: можно листать до конца контента, но не выше начала.
    const float maxScroll = std::max(0.f, y - (top + 30.f));
    guideScroll_ = std::clamp(guideScroll_, 0.f, maxScroll);
    if (maxScroll > 0.f) {
        const int barX = leftX + leftW - 5, barH = visibleH - 4;
        DrawRectangle(barX, visibleTop + 2, 5, barH, Color{30, 30, 34, 255});
        const int knobH = std::max(8, barH / 4);
        const float frac = guideScroll_ / maxScroll;
        const int knobY = visibleTop + 2 + static_cast<int>(frac * (barH - knobH));
        DrawRectangle(barX - 1, knobY, 7, knobH, kAccent);
    }

    // ---- правая колонка: герои
    drawText("ГЕРОИ", rightX + 16.f, top + 10.f, 19, kAccent);
    struct Entry { Role role; const char* name; const char* title; const char* feature; };
    static const Entry entries[8] = {
        {Role::Warrior,   "Воин",     "2 варианта",     "Воин: провокация. Паладин: раз в 2 атаки лечит себя на 4 или раненого союзника."},
        {Role::Mage,      "Маг",      "2 варианта",     "Маг: магия и арканный взрыв каждые 3 атаки. Кукловод: раз в 3 атаки связывает всех врагов, они пропускают ход."},
        {Role::Cleric,    "Жрица",    "2 варианта",     "Жрица лечит раненого (АТК+2). Друид лечит всю группу цепью 5/4/3/2 + треть ЗАЩ."},
        {Role::Rogue,     "Вор",      "2 варианта",     "Вор: крит 30%, обезвреживает ловушки. Ассасин: двойной удар 100%+40% АТК, крит 20%, двойное золото за добивание."},
        {Role::Archer,    "Лучник",   "2 варианта",     "Лучник: две цели по 90% или одна на 100%. Арбалетчик: 200% по одной, затем перезарядка."},
        {Role::Berserker, "Берсерк",  "2 варианта",     "Берсерк: ярость и аура вампиризма 10%; агр как у Воина. Полководец: стартовый щит всем по своей ЗАЩ, без ауры."},
        {Role::Bard,      "Бард",     "2 варианта",     "Бард вдохновляет и даёт -15% у торговца; Сейдмард рушит броню и даёт -20% в кузнице."},
        {Role::Monk,      "Монах",    "3 стойки",       "Без оружия/брони; Ветер отражает, Молния бьёт цепью, Земля защищает."},
    };
    float ry = top + 30.f;
    for (int i = 0; i < 8; ++i) {
        const Entry& e = entries[i];
        const R row{rightX + 10, static_cast<int>(ry), rightW - 20, 42};
        DrawRectangle(row.x, row.y, row.w, row.h, i % 2 == 0 ? Color{31, 33, 44, 235} : Color{27, 29, 39, 235});
        drawIconBox(heroArt(e.role), "", roleColor(e.role), firstGlyph(e.name),
                    static_cast<float>(row.x + 8), static_cast<float>(row.y + 6), 28.f);
        drawText(e.name, static_cast<float>(row.x + 44), static_cast<float>(row.y + 2), 15, roleColor(e.role));
        drawText(e.title, static_cast<float>(row.x + 44 + static_cast<int>(textWidth(e.name, 15.f)) + 8),
                 static_cast<float>(row.y + 4), 12, kDim);
        drawText(e.feature, static_cast<float>(row.x + 44), static_cast<float>(row.y + 21), 12, kText);
        ry += 45.f;
    }

    drawTextCentered("Esc - назад в меню  (стрелки / колесо - вниз)", kScreenW / 2.f, 644.f, 14, kDim);
    drawButton(kBackBtn.x, kBackBtn.y, kBackBtn.w, kBackBtn.h, "Назад", false, true);
}

void Game::drawAchievements() {
    const auto& list = achievements();
    drawTextCentered("ДОСТИЖЕНИЯ", kScreenW / 2.f, 24.f, 44, kAccent);
    drawTextCentered(fmt("Получено: %d из %d.   Награда зависит от сложности: от 2 до 8 артефактов.", profile_.unlockedCount(),
                         static_cast<int>(list.size())), kScreenW / 2.f, 84.f, 17, kDim);
    drawArtifact(kScreenW - 220.f, 36.f, 14.f);
    drawText(fmt("Артефакты: %d", profile_.artifacts), kScreenW - 198.f, 24.f, 24, Color{190, 150, 255, 255});

    const int total = static_cast<int>(list.size());
    const int rows = (total + 1) / 2;
    const float contentH = 130.f + rows * 58.f + 20.f;
    const float viewTop = 120.f;
    const float viewBottom = 650.f;
    const float maxScroll = std::max(0.f, contentH - (kScreenH - 70.f));
    const float scroll = std::max(0.f, std::min(achScroll_, maxScroll));

    beginScissor(0, static_cast<int>(viewTop), kScreenW, static_cast<int>(viewBottom - viewTop));
    for (int i = 0; i < total; ++i) {
        const Achievement& a = list[i];
        R r = achRow(i);
        r.y -= static_cast<int>(scroll);
        if (r.y + r.h < static_cast<int>(viewTop) - 10 || r.y > static_cast<int>(viewBottom) + 10) continue;
        const bool done = profile_.isUnlocked(a.id);
        DrawRectangle(r.x, r.y, r.w, r.h, done ? Color{30, 44, 36, 255} : kPanel);
        DrawRectangleLines(r.x, r.y, r.w, r.h, done ? kGood : kGridLine);
        DrawRectangle(r.x + 10, r.y + 13, 28, 28, done ? kGood : Color{40, 42, 54, 255});
        DrawRectangleLines(r.x + 10, r.y + 13, 28, 28, done ? kGood : kDim);
        if (done) drawTextCentered("+", r.x + 24.f, r.y + 14.f, 24, {20, 30, 24, 255});
        drawText(a.name, r.x + 52.f, r.y + 4.f, 18, done ? kText : kDim);
        float ty = r.y + 25.f;
        int lines = 0;
        for (const auto& l : wrap(a.desc, 460.f, 13)) {
            if (lines++ >= 2) break;
            drawText(l, r.x + 52.f, ty, 13, done ? kDim : Color{110, 112, 125, 255});
            ty += 14.f;
        }
        drawArtifact(r.x + r.w - 56.f, r.y + r.h / 2.f, 10.f);
        drawText(fmt("+%d", a.reward), r.x + r.w - 40.f, r.y + 14.f, 24, done ? Color{190, 150, 255, 255} : kDim);
    }
    EndScissorMode();

    if (maxScroll > 0.f) {
        const float barX = kScreenW - 24.f, barY = viewTop, barH = viewBottom - viewTop;
        DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), 6, static_cast<int>(barH), Color{35, 37, 48, 255});
        const float thumbH = std::max(30.f, barH * (barH / (barH + maxScroll)));
        const float thumbY = barY + (barH - thumbH) * (scroll / maxScroll);
        DrawRectangle(static_cast<int>(barX), static_cast<int>(thumbY), 6, static_cast<int>(thumbH), kAccent);
        drawTextCentered("Колесо/стрелки - листать", kScreenW / 2.f, 106.f, 14, kDim);
    }
    drawButton(kBackBtn.x, kBackBtn.y, kBackBtn.w, kBackBtn.h, "Назад", false, true);
}

// ---------------------------------------------------------------- наследие

void Game::drawLegacy() {
    drawTextCentered("НАСЛЕДИЕ", kScreenW / 2.f, 24.f, 44, kAccent);
    drawTextCentered("Постоянные улучшения за артефакты. Действуют во всех следующих забегах.", kScreenW / 2.f, 82.f, 17, kDim);
    drawArtifact(kScreenW - 220.f, 36.f, 14.f);
    drawText(fmt("Артефакты: %d", profile_.artifacts), kScreenW - 198.f, 24.f, 24, Color{190, 150, 255, 255});

    const Vector2 m = mouse();
    for (int u = 0; u < kUpgradeCount; ++u) {
        const UpgradeInfo& info = upgradeInfo(u);
        const int lv = profile_.meta.level[u];
        const bool maxed = profile_.meta.maxed(u);
        const int cost = profile_.meta.nextCost(u);
        const bool afford = !maxed && profile_.artifacts >= cost;
        const R c = legacyCard(u);
        DrawRectangle(c.x, c.y, c.w, c.h, kPanel);
        DrawRectangleLines(c.x, c.y, c.w, c.h, maxed ? kAccent : lv > 0 ? kGood : kGridLine);
        drawText(info.name, c.x + 12.f, c.y + 5.f, 20, maxed ? kAccent : kText);
        drawText(fmt("ур. %d/%d", lv, info.maxLevel), c.x + 330.f, c.y + 8.f, 16, kDim);
        drawText(info.desc, c.x + 12.f, c.y + 29.f, 13, kDim);
        std::string eff = "Сейчас: " + upgradeEffect(u, lv);
        if (!maxed) eff += "     Дальше: " + upgradeEffect(u, lv + 1);
        drawText(eff, c.x + 12.f, c.y + 47.f, 14, lv > 0 ? kGood : kDim);
        // полоска уровней
        for (int k = 0; k < info.maxLevel; ++k)
            DrawRectangle(c.x + 12 + k * 18, c.y + 68, 14, 6, k < lv ? kGood : Color{50, 52, 64, 255});

        const R b = legacyBuyBtn(u);
        const bool hover = afford && inR(m, b);
        DrawRectangle(b.x, b.y, b.w, b.h, maxed ? Color{40, 36, 22, 255} : !afford ? Color{28, 29, 36, 255} : hover ? Color{56, 60, 80, 255} : Color{38, 40, 56, 255});
        DrawRectangleLines(b.x, b.y, b.w, b.h, maxed ? kAccent : !afford ? kGridLine : hover ? kAccent : Color{190, 150, 255, 255});
        if (maxed) {
            drawTextCentered("МАКСИМУМ", b.x + b.w / 2.f, b.y + 16.f, 18, kAccent);
        } else {
            drawTextCentered("Улучшить", b.x + b.w / 2.f, b.y + 6.f, 16, afford ? kText : kDim);
            drawArtifact(b.x + b.w / 2.f - 16.f, b.y + 36.f, 9.f);
            drawText(fmt("%d", cost), b.x + b.w / 2.f - 2.f, b.y + 26.f, 20, afford ? Color{190, 150, 255, 255} : kDim);
        }
    }
    if (!legacyMsg_.empty()) drawTextCentered(legacyMsg_, kScreenW / 2.f, 636.f, 16, kAccent);
    drawButton(kBackBtn.x, kBackBtn.y + 6, kBackBtn.w, kBackBtn.h - 8, "Назад", false, true);
}

// Сколько строк наград будет в окне итога. Нужно и для отрисовки, и для
// положения кнопки «В главное меню».
int Game::resultRewardRows() const {
    int rows = 0;
    if (run_) {
        if (resultWin_) {
            rows += 2;  // босс + итоговый баланс артефактов
        } else if (!lastReward_.newAchievements.empty()) {
            rows += 1;  // итоговый баланс артефактов
        }
        rows += static_cast<int>(lastReward_.newAchievements.size());
    }
    return std::min(rows, 9);
}

void Game::updateResult() {
    const Vector2 m = mouse();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if ((click && inR(m, resultMenuBtn(resultRewardRows()))) || IsKeyPressed(KEY_ENTER)) {
        run_.reset();
        runActive_ = false;
        screen_ = Screen::MainMenu;
    }
}

void Game::drawResult() {
    DrawRectangle(0, 0, kScreenW, kScreenH, {0, 0, 0, 150});

    // строки награды: артефакты за босса и новые достижения
    std::vector<std::pair<std::string, Color>> reward;
    if (run_ && resultWin_) {
        const Color art{190, 150, 255, 255};
        reward.push_back({fmt("Артефакты за победу над боссом: +%d", lastReward_.bossArtifacts), art});
        const auto& all = achievements();
        for (int id : lastReward_.newAchievements)
            for (const auto& a : all)
                if (a.id == id) reward.push_back({fmt("Достижение: %s (+%d)", a.name.c_str(), a.reward), kAccent});
        reward.push_back({fmt("Всего артефактов: %d", profile_.artifacts), art});
    } else if (run_ && !lastReward_.newAchievements.empty()) {
        const Color art{190, 150, 255, 255};
        const auto& all = achievements();
        for (int id : lastReward_.newAchievements)
            for (const auto& a : all)
                if (a.id == id) reward.push_back({fmt("Достижение: %s (+%d)", a.name.c_str(), a.reward), kAccent});
        reward.push_back({fmt("Всего артефактов: %d", profile_.artifacts), art});
    }

    const int shown = std::min(static_cast<int>(reward.size()), resultRewardRows());
    const int w = 620, h = 330 + (shown > 0 ? 22 + shown * 26 : 0);
    const int x = (kScreenW - w) / 2, y = std::max(10, (kScreenH - h) / 2);
    DrawRectangle(x, y, w, h, kPanel);
    DrawRectangleLines(x, y, w, h, resultWin_ ? kGood : kBad);
    drawTextCentered(resultWin_ ? "ПОБЕДА!" : "ПОРАЖЕНИЕ", kScreenW / 2.f, y + 20.f, 40, resultWin_ ? kGood : kBad);
    drawTextCentered((resultWin_ ? "Побеждён: " : "Босс забега: ") + bossInfo(bossId_).name, kScreenW / 2.f, y + 70.f, 18,
                     bossColor(bossId_));

    float ty = y + 108.f;
    if (run_) {
        drawTextCentered(fmt("Комнат пройдено: %d", run_->roomsCleared()), kScreenW / 2.f, ty, 22, kText);
        ty += 30;
        drawTextCentered(fmt("Предметов добыто: %d", static_cast<int>(run_->loot().size())), kScreenW / 2.f, ty, 22, kText);
        ty += 30;
        drawTextCentered(fmt("Героев выжило: %d из %d    Потерь за забег: %d", run_->party().aliveCount(),
                             static_cast<int>(run_->party().heroes.size()), run_->casualties()), kScreenW / 2.f, ty, 22, kText);
        ty += 30;
        drawTextCentered(fmt("Монет в кармане: %d", run_->party().coins), kScreenW / 2.f, ty, 22, kCoin);
        ty += 36;
        for (int i = 0; i < shown; ++i) {
            drawTextCentered(reward[i].first, kScreenW / 2.f, ty, 19, reward[i].second);
            ty += 26;
        }
        if (!resultWin_ && lastReward_.bossArtifacts == 0 && lastReward_.newAchievements.empty())
            drawTextCentered("Артефакты дают победы над боссами и достижения.", kScreenW / 2.f, ty, 16, kDim);
    } else {
        for (const auto& l : wrap(resultText_, w - 40.f, 20)) {
            drawTextCentered(l, kScreenW / 2.f, ty, 20, kText);
            ty += 26;
        }
    }
    const R menuBtn = resultMenuBtn(shown);
    drawButton(menuBtn.x, menuBtn.y, menuBtn.w, menuBtn.h, "В главное меню", false, true);
    drawTextCentered("N - новая игра (с подтверждением)     Esc - меню", kScreenW / 2.f, y + h - 22.f, 16, kDim);
}

}  // namespace dc
