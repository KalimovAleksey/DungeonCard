#include "Card.h"
#include <algorithm>
#include "Boss.h"

namespace dc {

const char* roomTypeName(RoomType t) {
    switch (t) {
        case RoomType::Start:    return "Вход";
        case RoomType::Combat:   return "Бой";
        case RoomType::Treasure: return "Клад";
        case RoomType::Trap:     return "Ловушка";
        case RoomType::Rest:     return "Отдых";
        case RoomType::Boss:     return "БОСС";
        case RoomType::Shop:     return "Торговец";
        case RoomType::Forge:    return "Кузница";
        case RoomType::Event:    return "Событие";
    }
    return "?";
}

const char* roomTypeHint(RoomType t) {
    switch (t) {
        case RoomType::Start:    return "Отсюда начинается поход";
        case RoomType::Combat:   return "Враги; добыча зависит от сложности";
        case RoomType::Treasure: return "Охрана (со 2 ур.) и добыча";
        case RoomType::Trap:     return "Добыча на тир выше + монеты; Вор обезвреживает";
        case RoomType::Rest:     return "Привал: лечение всех или бафф двух героев";
        case RoomType::Boss:     return "Финал: победа в забеге";
        case RoomType::Shop:     return "Лавка у края карты: подключи её";
        case RoomType::Forge:    return "Обменяй предмет на улучшенный (tier+1) за монеты";
        case RoomType::Event:    return "Встреча с NPC: выбор, иногда странное";
    }
    return "";
}

const char* roomTypeKey(RoomType t) {
    switch (t) {
        case RoomType::Start:    return "start";
        case RoomType::Combat:   return "combat";
        case RoomType::Treasure: return "treasure";
        case RoomType::Trap:     return "trap";
        case RoomType::Rest:     return "rest";
        case RoomType::Boss:     return "boss";
        case RoomType::Shop:     return "shop";
        case RoomType::Forge:    return "forge";
        case RoomType::Event:    return "event";
    }
    return "room";
}

static uint8_t randomDoors(Rng& rng) {
    const uint8_t N = doorBit(North), E = doorBit(East), S = doorBit(South);
    int r = rng.range(1, 100);
    uint8_t m;
    if (r <= 20)      m = N;                                   // тупик
    else if (r <= 40) m = static_cast<uint8_t>(N | S);         // коридор
    else if (r <= 65) m = static_cast<uint8_t>(N | E);         // поворот
    else if (r <= 90) m = static_cast<uint8_t>(N | E | S);     // тройник
    else              m = 15;                                  // перекрёсток
    return rotateDoors(m, rng.range(0, 3));
}

Deck::Deck(Rng& rng, int floor) {
    std::vector<Card> pool;
    auto add = [&](RoomType t, int n, int dmin, int dmax) {
        for (int i = 0; i < n; ++i) {
            Card c;
            c.type = t;
            c.difficulty = rng.range(dmin, dmax);
            c.doors = randomDoors(rng);
            pool.push_back(c);
        }
    };
    add(RoomType::Combat, 11, 1, 3);
    add(RoomType::Treasure, 4, 1, 3);
    add(RoomType::Trap, 4, 1, 3);
    add(RoomType::Event, 2, 1, 3);
    add(RoomType::Rest, 4, 1, 1);
    add(RoomType::Forge, 3, 1, 2);

    // Со 2-го этажа часть обычных боёв становится элитными: 2 на 2-м,
    // 3 на 3-м и далее. Элита не добавляет комнат, а заменяет обычные.
    const int eliteCount = floor >= 2 ? std::min(3, floor) : 0;
    if (eliteCount > 0) {
        std::vector<Card*> combats;
        for (Card& c : pool)
            if (c.type == RoomType::Combat) combats.push_back(&c);
        rng.shuffle(combats);
        for (int i = 0; i < eliteCount && i < static_cast<int>(combats.size()); ++i) {
            combats[i]->elite = true;
            combats[i]->difficulty = std::max(2, combats[i]->difficulty);
        }
    }

    rng.shuffle(pool);
    cards_ = std::move(pool);
}

Card makeBossCard(Rng& rng, int bossId) {
    Card boss;
    boss.type = RoomType::Boss;
    boss.difficulty = 4;
    boss.bossId = bossId >= 0 ? bossId : rng.range(0, kBossCount - 1);
    boss.doors = randomDoors(rng);
    return boss;
}

}  // namespace dc
