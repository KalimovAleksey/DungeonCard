#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>

namespace dc {
using namespace ui;

// Интерфейс разработчика: Ctrl+L, выдача предметов и управление забегом.

static R devRect() { return {kPanelX - 6, 10, kPanelW + 12, kScreenH - 20}; }

static const RoomType kDevRooms[9] = {
    RoomType::Start, RoomType::Combat, RoomType::Treasure, RoomType::Trap, RoomType::Rest,
    RoomType::Boss, RoomType::Shop, RoomType::Forge, RoomType::Event,
};

bool Game::updateDevPanel() {
    if (!devOpen_) return false;
    const R panel = devRect();
    const Vector2 m = mouse();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (!click) return false;
    if (!inR(m, panel)) return false;

    // tier buttons
    for (int t = 1; t <= 4; ++t) {
        R r{panel.x + 12 + (t - 1) * 84, panel.y + 82, 76, 28};
        if (inR(m, r)) { devItemTier_ = t; devMsg_ = fmt("Тир предметов: %d", t); return true; }
    }

    // item buttons
    struct Btn { ItemKind kind; bool potion; };
    const Btn btns[] = {
        {ItemKind::Weapon, false},
        {ItemKind::Armor, false},
        {ItemKind::Relic, false},
        {ItemKind::Potion, true},
    };
    for (int i = 0; i < 4; ++i) {
        R r{panel.x + 12 + (i % 2) * 168, panel.y + 118 + (i / 2) * 34, 160, 30};
        if (!inR(m, r)) continue;
        if (!run_) { devMsg_ = "Нет активного забега."; return true; }
        Rng rr(static_cast<uint32_t>(GetTime() * 1000.0) + static_cast<uint32_t>(i * 101 + devItemTier_));
        Item it = btns[i].potion ? makePotion(devItemTier_) : rollLootOfKind(rr, btns[i].kind, devItemTier_);
        run_->partyMutable().bag.push_back(it);
        devMsg_ = "Добавлено: " + it.name;
        return true;
    }

    // Room buttons: только в режиме постройки заменяют тип выбранной карты
    // (рука или слот босса). Во время забега новые карты не выбираются.
    for (int t = 0; t < 9; ++t) {
        R r{panel.x + 12 + (t % 3) * 156, panel.y + 258 + (t / 3) * 32, 144, 28};
        if (!inR(m, r)) continue;
        if (screen_ != Screen::Build) {
            devMsg_ = "Выбор карт доступен только при размещении подземелья.";
            return true;
        }
        // Босс живёт только в отдельном слоте: иначе в руке появился бы
        // второй босс и сломал правило «один босс на подземелье».
        if (kDevRooms[t] == RoomType::Boss && !bossSelected_) {
            if (bossSlot_.has) {
                devMsg_ = "Карта босса уже в слоте [5]: выбери его.";
            } else if (dungeon_.hasBoss()) {
                devMsg_ = "Босс уже стоит на поле.";
            } else {
                // Слот опустел после теста с другой картой: вернём босса,
                // иначе забег нельзя будет начать.
                bossSlot_.card = makeBossCard(rng_, bossId_);
                bossSlot_.has = true;
                bossSelected_ = true;
                devMsg_ = "Босс возвращён в слот [5].";
            }
            return true;
        }
        if (!activeSlot().has) { devMsg_ = "Выберите карту в руке или слот босса."; return true; }
        Card& c = activeSlot().card;
        c.type = kDevRooms[t];
        c.elite = false;  // флаг элиты относится только к бою
        if (c.type == RoomType::Boss) c.difficulty = 4;
        else if (c.type == RoomType::Start) c.difficulty = 0;
        else if (c.difficulty < 1 || c.difficulty > 3) c.difficulty = 1;
        devMsg_ = fmt("Карта: %s. Поставь её кликом на поле.", roomTypeName(c.type));
        return true;
    }

    // Элита - флаг комнаты боя, поэтому в списке типов её нет: отдельные кнопки.
    for (int t = 0; t < 2; ++t) {
        R r{panel.x + 12 + t * 168, panel.y + 510, 160, 30};
        if (!inR(m, r)) continue;
        if (screen_ != Screen::Build) {
            devMsg_ = "Выбор карт доступен только при размещении подземелья.";
            return true;
        }
        if (!activeSlot().has) { devMsg_ = "Выберите карту в руке или слот босса."; return true; }
        Card& c = activeSlot().card;
        if (t == 1) {  // снять элиту
            if (!c.elite) { devMsg_ = "У выбранной карты нет элиты."; return true; }
            c.elite = false;
            devMsg_ = fmt("Элита снята: %s.", roomTypeName(c.type));
        } else if (c.type != RoomType::Combat) {
            devMsg_ = "Элита бывает только у комнаты боя.";
        } else {
            c.elite = true;
            c.difficulty = std::max(2, c.difficulty);
            devMsg_ = "Карта стала элитным боем: маг, вор и стража.";
        }
        return true;
    }

    // gold
    if (inR(m, {panel.x + 12, panel.y + 190, 160, 30})) {
        if (!run_) { devMsg_ = "Нет активного забега."; return true; }
        run_->grantCoins(50);
        devMsg_ = fmt("Золото: %d (+50)", run_->party().coins);
        return true;
    }
    if (inR(m, {panel.x + 180, panel.y + 190, 160, 30})) {
        if (!run_) { devMsg_ = "Нет активного забега."; return true; }
        run_->partyMutable().coins = std::max(0, run_->party().coins - 50);
        devMsg_ = fmt("Золото: %d (-50)", run_->party().coins);
        return true;
    }

    // heroes heal/kill
    if (!run_) { devMsg_ = "Нет активного забега."; return true; }
    auto& heroes = run_->partyMutable().heroes;
    for (int i = 0; i < static_cast<int>(heroes.size()) && i < kMaxRoster; ++i) {
        R heal{panel.x + 280, panel.y + 400 + i * 20, 64, 18};
        R kill{panel.x + 352, panel.y + 400 + i * 20, 64, 18};
        if (inR(m, heal)) {
            heroes[i].hp = heroes[i].maxHp;
            heroes[i].away = false;
            devMsg_ = heroes[i].name + ": вылечен.";
            return true;
        }
        if (inR(m, kill)) {
            heroes[i].hp = 0;
            devMsg_ = heroes[i].name + ": убит.";
            return true;
        }
    }
    return true;
}

void Game::drawDevPanel() {
    const R panel = devRect();
    DrawRectangle(panel.x, panel.y, panel.w, panel.h, Color{16, 18, 26, 248});
    DrawRectangleLines(panel.x, panel.y, panel.w, panel.h, Color{255, 120, 120, 255});
    drawText("КОНСОЛЬ РАЗРАБОТЧИКА", panel.x + 12.f, panel.y + 10.f, 20, Color{255, 140, 140, 255});
    drawText(fmt("Тир: %d", devItemTier_), panel.x + panel.w - 96.f, panel.y + 14.f, 15, kDim);
    DrawLine(panel.x + 12, panel.y + 54, panel.x + panel.w - 12, panel.y + 54, Color{90, 60, 70, 255});

    // компактные кнопки: обычный drawButton рисует 22-й шрифт и не помещается в 28 px
    const Vector2 m = mouse();
    auto smallBtn = [&](R r, const std::string& label, bool selected, bool enabled, int fs = 14) {
        const bool hover = enabled && inR(m, r);
        DrawRectangle(r.x, r.y, r.w, r.h, !enabled ? Color{28, 29, 36, 255}
                                                   : hover ? Color{56, 62, 84, 255} : Color{36, 38, 52, 255});
        DrawRectangleLines(r.x, r.y, r.w, r.h, selected ? kGood : hover ? kAccent : kGridLine);
        drawTextCentered(label, r.x + r.w / 2.f, r.y + (r.h - fs) / 2.f - 1.f, static_cast<float>(fs),
                         enabled ? kText : kDim);
    };

    drawText("ПРЕДМЕТЫ", panel.x + 12.f, panel.y + 60.f, 14, kDim);
    for (int t = 1; t <= 4; ++t) {
        R r{panel.x + 12 + (t - 1) * 84, panel.y + 82, 76, 28};
        smallBtn(r, fmt("T%d", t), devItemTier_ == t, true, 15);
    }
    const char* labels[4] = {"Оружие", "Броня", "Реликвия", "Зелье"};
    for (int i = 0; i < 4; ++i) {
        R r{panel.x + 12 + (i % 2) * 168, panel.y + 118 + (i / 2) * 34, 160, 30};
        smallBtn(r, labels[i], false, run_ != nullptr, 15);
    }
    smallBtn({panel.x + 12, panel.y + 190, 160, 30}, "+50 золота", false, run_ != nullptr, 15);
    smallBtn({panel.x + 180, panel.y + 190, 160, 30}, "-50 золота", false, run_ != nullptr, 15);
    DrawLine(panel.x + 12, panel.y + 232, panel.x + panel.w - 12, panel.y + 232, Color{90, 60, 70, 255});

    drawText("КОМНАТЫ: заменить карту (рука или слот 5)", panel.x + 12.f, panel.y + 238.f, 14, kDim);
    const bool roomEnabled = screen_ == Screen::Build && activeSlot().has;
    const bool bossRestore = screen_ == Screen::Build && !bossSlot_.has && !dungeon_.hasBoss();
    for (int t = 0; t < 9; ++t) {
        R r{panel.x + 12 + (t % 3) * 156, panel.y + 258 + (t / 3) * 32, 144, 28};
        const bool bossBtn = kDevRooms[t] == RoomType::Boss;
        smallBtn(r, roomTypeName(kDevRooms[t]), false, bossBtn ? (roomEnabled || bossRestore) : roomEnabled, 14);
    }
    if (!roomEnabled && screen_ == Screen::Build)
        drawText(bossRestore ? "Выберите карту или верните босса кнопкой «БОСС»."
                             : "Выберите карту руки или слот [5].",
                 panel.x + 12.f, panel.y + 358.f, 12, kDim);
    else if (!roomEnabled)
        drawText("Доступно только при размещении подземелья.", panel.x + 12.f, panel.y + 358.f, 12, kDim);
    DrawLine(panel.x + 12, panel.y + 376, panel.x + panel.w - 12, panel.y + 376, Color{90, 60, 70, 255});

    drawText("ГЕРОИ: лечить / убить", panel.x + 12.f, panel.y + 382.f, 14, kDim);
    if (run_) {
        const auto& heroes = run_->party().heroes;
        for (int i = 0; i < static_cast<int>(heroes.size()) && i < kMaxRoster; ++i) {
            const auto& h = heroes[i];
            drawText(fmt("%-10s %3d/%3d", h.name.c_str(), std::max(0, h.hp), h.maxHp),
                     panel.x + 12.f, panel.y + 402.f + i * 20.f, 14, h.alive() ? kText : kBad);
            smallBtn({panel.x + 280, panel.y + 400 + i * 20, 64, 18}, "леч", false, true, 12);
            smallBtn({panel.x + 352, panel.y + 400 + i * 20, 64, 18}, "убить", false, true, 12);
        }
    } else {
        drawText("Открой забег для действий с героями.", panel.x + 12.f, panel.y + 402.f, 14, kDim);
    }

    // Элита - не тип комнаты, а флаг боя: отдельный ряд кнопок.
    drawText("ЭЛИТА: флаг комнаты боя", panel.x + 12.f, panel.y + 490.f, 14, kDim);
    const bool hasSel = screen_ == Screen::Build && activeSlot().has;
    const bool combatSel = hasSel && activeSlot().card.type == RoomType::Combat;
    const bool eliteSel = hasSel && activeSlot().card.elite;
    const char* eliteLabels[2] = {"Сделать элитой", "Снять элиту"};
    for (int t = 0; t < 2; ++t) {
        R r{panel.x + 12 + t * 168, panel.y + 510, 160, 30};
        smallBtn(r, eliteLabels[t], false, t == 1 ? eliteSel : combatSel, 14);
    }
    if (screen_ != Screen::Build)
        drawText("Доступно только при размещении подземелья.", panel.x + 12.f, panel.y + 544.f, 12, kDim);
    else if (!hasSel)
        drawText("Выберите карту руки или слот [5].", panel.x + 12.f, panel.y + 544.f, 12, kDim);
    else if (eliteSel)
        drawText("Текущая карта: элитный бой (маг, вор и стража).",
                 panel.x + 12.f, panel.y + 544.f, 12, kBad);
    else if (!combatSel)
        drawText("Сначала сделай карту комнатой боя.", panel.x + 12.f, panel.y + 544.f, 12, kDim);
    drawText("Ctrl+L - закрыть панель", panel.x + 12.f, panel.y + panel.h - 48.f, 13, kDim);
    if (!devMsg_.empty()) drawText(devMsg_, panel.x + 12.f, panel.y + panel.h - 26.f, 14, Color{255, 200, 160, 255});
}

}  // namespace dc
