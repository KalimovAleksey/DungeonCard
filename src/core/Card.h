#pragma once
#include <cstddef>
#include <string>
#include <vector>
#include "Rng.h"
#include "Types.h"

namespace dc {

// Карта комнаты: тип, сложность (1..3, у босса 4) и набор дверей.
struct Card {
    RoomType type = RoomType::Combat;
    int difficulty = 1;
    uint8_t doors = 0;
    int bossId = -1;          // для карты босса: какой именно босс
    bool elite = false;       // бой с элитным отрядом (только для Combat)
    void rotate() { doors = rotateDoors(doors, 1); }
};

const char* roomTypeName(RoomType t);
const char* roomTypeHint(RoomType t);
const char* roomTypeKey(RoomType t);   // ключ для картинок: rooms/<ключ>.png

// Сериализация карт без изменения старого формата: у босса в поле bossId
// по-прежнему номер босса, у элитного боя - неотрицательное число (старые
// сейвы писали туда вид элиты, теперь вид не важен), у обычной карты -1.
inline int cardSaveVariant(const Card& c) {
    if (c.type == RoomType::Boss) return c.bossId;
    return c.elite ? 1 : -1;
}
inline void cardApplyVariant(Card& c, int v) {
    if (c.type == RoomType::Boss) {
        c.bossId = v;
        c.elite = false;
    } else {
        c.bossId = -1;
        c.elite = v >= 0;
    }
}

// Отдельная карта босса: она живёт вне руки, в зарезервированном слоте.
Card makeBossCard(Rng& rng, int bossId = -1);

// Колода обычных комнат. Босс в неё не входит, элитные бои помечаются
// флагом Card::elite на 2-м и следующих этажах: в них всегда элитный маг,
// элитный вор и пара телохранителей.
class Deck {
public:
    Deck() = default;
    explicit Deck(Rng& rng, int floor = 1);
    bool empty() const { return next_ >= cards_.size(); }
    int remaining() const { return static_cast<int>(cards_.size() - next_); }
    Card draw() { return cards_[next_++]; }

    // Доступ для сохранения/восстановления забега.
    const std::vector<Card>& cards() const { return cards_; }
    size_t next() const { return next_; }
    bool restore(const std::vector<Card>& cards, size_t next) {
        if (next > cards.size()) return false;
        cards_ = cards;
        next_ = next;
        return true;
    }
    // Удаление карты (нужно для переноса босса из старых сохранений).
    bool removeAt(size_t index) {
        if (index >= cards_.size()) return false;
        cards_.erase(cards_.begin() + static_cast<std::ptrdiff_t>(index));
        if (index < next_) --next_;
        return true;
    }

private:
    std::vector<Card> cards_;
    size_t next_ = 0;
};

}  // namespace dc
