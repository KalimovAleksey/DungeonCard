#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <string>

namespace dc {
using namespace ui;

// Строительство подземелья из карт.

namespace {

std::string rewardText(const Card& c) {
    if (c.type == RoomType::Combat && c.elite) return "Элита: маг и вор со стражей";
    switch (c.type) {
        case RoomType::Boss: return "Награда: победа в забеге!";
        case RoomType::Rest: return "Награда: лечение или бафф";
        case RoomType::Shop: return "Тратишь монеты, выпавшие с врагов";
        case RoomType::Start: return "";
        default: return fmt("Награда: добыча ур. %d", c.difficulty);
    }
}

}  // namespace

bool Game::cellAtMouse(Vec2i& out) const {
    Vector2 m = mouse();
    int mx = static_cast<int>(m.x) - kGridX;
    int my = static_cast<int>(m.y) - kGridY;
    if (mx < 0 || my < 0) return false;
    out = {mx / kCell, my / kCell};
    return dungeon_.inBounds(out);
}

void Game::updateBuild() {
    if (IsKeyPressed(KEY_ONE)) { selected_ = 0; bossSelected_ = false; }
    if (IsKeyPressed(KEY_TWO)) { selected_ = 1; bossSelected_ = false; }
    if (IsKeyPressed(KEY_THREE)) { selected_ = 2; bossSelected_ = false; }
    if (IsKeyPressed(KEY_FOUR)) { selected_ = 3; bossSelected_ = false; }
    if (IsKeyPressed(KEY_FIVE) && bossSlot_.has) bossSelected_ = true;

    Vector2 m = mouse();
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const int bossX = kGridX + kHand * (kCardW + kCardGap) + kCardGap;
    if (bossSlot_.has && click && inRect(m, bossX, kCardY, kCardW, kCardH)) {
        bossSelected_ = true;
        return;
    }
    for (int i = 0; i < kHand; ++i) {
        int x = kGridX + i * (kCardW + kCardGap);
        if (click && inRect(m, x, kCardY, kCardW, kCardH)) {
            selected_ = i;
            bossSelected_ = false;
            return;
        }
    }

    Slot& s = activeSlot();

    if (s.has && (IsKeyPressed(KEY_R) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || GetMouseWheelMove() != 0.f))
        s.card.rotate();

    if (IsKeyPressed(KEY_D) && s.has) {
        if (bossSelected_) {
            setMessage("Босса сбросить нельзя: он занимает отдельный слот.", true);
        } else if (discardsLeft_ <= 0) {
            setMessage("Сбросов не осталось.", true);
        } else {
            --discardsLeft_;
            refill(s);
            setMessage("Карта сброшена.", false);
            afterBuildAction();
        }
        return;
    }

    if (IsKeyPressed(KEY_ENTER)) {
        if (dungeon_.hasBoss()) startRun();
        else setMessage("Сначала нужно разместить карту босса.", true);
        return;
    }

    Vec2i cell;
    if (click && s.has && cellAtMouse(cell)) {
        switch (dungeon_.check(s.card, cell)) {
            case Dungeon::PlaceResult::Ok: {
                const bool wasBoss = bossSelected_;
                dungeon_.place(s.card, cell);
                --placementsLeft_;
                if (wasBoss) {
                    bossSlot_.has = false;
                    bossSelected_ = false;
                } else {
                    refill(s);
                }
                setMessage(dungeon_.hasBoss() ? "Босс на месте! Enter - начать поход." : "Комната размещена.", false);
                afterBuildAction();
                break;
            }
            case Dungeon::PlaceResult::Occupied:
                setMessage("Клетка занята.", true);
                break;
            case Dungeon::PlaceResult::NoConnection:
                setMessage("Нужна стыковка: дверь к двери соседней комнаты.", true);
                break;
            case Dungeon::PlaceResult::ShopOnly:
                setMessage("Торговец ещё не подключён: комната должна стыковаться и с подземельем, и с дверью торговца.", true);
                break;
            default:
                break;
        }
    }
}

void Game::drawBuild() {
    drawGrid(true);

    for (int i = 0; i < kHand; ++i) {
        int x = kGridX + i * (kCardW + kCardGap);
        DrawRectangle(x, kCardY, kCardW, kCardH, kPanel);
        const bool sel = !bossSelected_ && i == selected_;
        DrawRectangleLines(x, kCardY, kCardW, kCardH, sel ? kAccent : kGridLine);
        const Slot& s = hand_[i];
        drawText(fmt("[%d]", i + 1), x + 6.f, kCardY + 4.f, 14, kDim);
        if (!s.has) continue;
        if (s.card.elite) DrawRectangleLines(x + 1, kCardY + 1, kCardW - 2, kCardH - 2, kBad);
        drawRoom(x + 4, kCardY + 16, 80, s.card, false, 1.f, false);
        drawText(roomTypeName(s.card.type), x + 84.f, kCardY + 22.f, 16, kText);
        if (s.card.elite) drawText("ЭЛИТА", x + 84.f, kCardY + 42.f, 15, kBad);
        else if (s.card.difficulty > 0) {
            // Размер звёзд совпадает со звёздами предметов в инвентаре.
            drawStars(static_cast<float>(x + 88), static_cast<float>(kCardY + 61), s.card.difficulty, 6.5f);
        }
    }

    // Отдельный слот босса: он не занимает карту руки, но при постановке
    // тратит одно размещение - общий лимит комнат не растёт.
    const int bossX = kGridX + kHand * (kCardW + kCardGap) + kCardGap;
    DrawRectangle(bossX, kCardY, kCardW, kCardH, kPanel);
    DrawRectangleLines(bossX, kCardY, kCardW, kCardH,
                       bossSelected_ ? kAccent : (bossSlot_.has ? roomColor(RoomType::Boss) : kGridLine));
    drawText("[5]", bossX + 6.f, kCardY + 4.f, 14, kDim);
    if (bossSlot_.has) {
        drawRoom(bossX + 4, kCardY + 16, 80, bossSlot_.card, false, 1.f, false);
        drawText(roomTypeName(bossSlot_.card.type), bossX + 84.f, kCardY + 22.f, 16, kText);
        drawText("финал", bossX + 84.f, kCardY + 46.f, 16, kAccent);
    } else {
        drawTextCentered("слот босса", bossX + kCardW / 2.f, kCardY + 40.f, 14, kDim);
        drawTextCentered("размещён", bossX + kCardW / 2.f, kCardY + 58.f, 14, kDim);
    }

    DrawRectangle(kPanelX - 10, 10, kPanelW + 20, kScreenH - 20, kPanel);
    float y = 20;
    drawText("ПОСТРОЙ ПОДЗЕМЕЛЬЕ", kPanelX, y, 26, kAccent);
    y += 42;
    drawText(fmt("Этаж: %d", currentFloor_), kPanelX, y, 18, kAccent);
    y += 24;
    drawText(fmt("Карт в колоде: %d", deck_.remaining()), kPanelX, y, 18, kText);
    y += 24;
    drawText(fmt("Комнат можно поставить: %d", placementsLeft_), kPanelX, y, 18, kText);
    y += 24;
    drawText(fmt("Сбросов осталось: %d", discardsLeft_), kPanelX, y, 18, kText);
    y += 24;
    drawText("Босс забега: " + bossInfo(bossId_).name, kPanelX, y, 18, bossColor(bossId_));
    y += 34;

    const Slot& s = activeSlot();
    if (s.has) {
        std::string stars = (s.card.difficulty > 0 && s.card.type != RoomType::Boss) ? std::string(s.card.difficulty, '*') : "";
        drawText(fmt("Выбрано: %s %s", s.card.type == RoomType::Boss ? "БОСС" : roomTypeName(s.card.type), stars.c_str()),
                 kPanelX, y, 20, kText);
        y += 26;
        drawText(roomTypeHint(s.card.type), kPanelX, y, 16, kDim);
        y += 22;
        if (s.card.elite) {
            for (const auto& line : wrap(rewardText(s.card), kPanelW, 16)) {
                drawText(line, kPanelX, y, 16, kBad);
                y += 20;
            }
        } else {
            drawText(rewardText(s.card), kPanelX, y, 16, kDim);
            y += 22;
        }
        y += 8;
    }

    for (const auto& line : wrap(message_, kPanelW, 18)) {
        drawText(line, kPanelX, y, 18, messageBad_ ? kBad : kGood);
        y += 22;
    }
    y += 14;

    drawText("УПРАВЛЕНИЕ", kPanelX, y, 18, kAccent);
    y += 24;
    const char* keys[] = {"1-5 / клик - выбрать карту (5 - босс)", "R / ПКМ / колесо - повернуть", "ЛКМ по сетке - поставить",
                          "D - сбросить карту (босса нельзя)", "Enter - начать поход (босс должен быть на месте)",
                          "N - новая игра (с подтверждением), Esc - меню"};
    for (const char* k : keys) {
        drawText(k, kPanelX, y, 16, kText);
        y += 20;
    }
    y += 14;

    drawText("КОМНАТЫ", kPanelX, y, 18, kAccent);
    y += 24;
    RoomType types[] = {RoomType::Combat, RoomType::Treasure, RoomType::Trap, RoomType::Rest, RoomType::Shop, RoomType::Forge, RoomType::Boss};
    for (RoomType t : types) {
        DrawRectangle(kPanelX, static_cast<int>(y) + 2, 14, 14, roomColor(t));
        drawText(fmt("%s - %s", roomTypeName(t), roomTypeHint(t)), kPanelX + 22.f, y, 15, kText);
        y += 20;
    }
    y += 6;
    drawText("Звёзды = сложность. Сложнее комната - ценнее добыча.", kPanelX, y, 14, kDim);
    y += 20;
    for (const auto& l : wrap("ЭЛИТА (со 2 этажа): элитный маг, вор и двое телохранителей. Каждый слабее босса, но бой тяжелее обычного. Награда выше.", kPanelW, 14)) {
        drawText(l, kPanelX, y, 14, kBad);
        y += 17;
    }
    for (const auto& l : wrap("Торговец уже стоит у края карты, но не подключён: поставь комнату, стыкующуюся и с подземельем, и с его дверью.", kPanelW, 14)) {
        drawText(l, kPanelX, y, 14, roomColor(RoomType::Shop));
        y += 17;
    }

    std::string squad = "Отряд: ";
    bool first = true;
    for (int i = 0; i < static_cast<int>(roster_.size()) && i < kMaxRoster; ++i)
        if (chosen_[i]) {
            squad += (first ? "" : ", ") + roster_[i].name;
            first = false;
        }
    float sy = static_cast<float>(kScreenH - 38);
    for (const auto& l : wrap(squad, kPanelW, 15)) {
        drawText(l, kPanelX, sy, 15, kDim);
        sy += 18;
    }
}

}  // namespace dc
