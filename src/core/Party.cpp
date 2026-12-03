#include "Party.h"
#include <algorithm>
#include <iomanip>
#include "Util.h"

namespace dc {

const char* roleTitle(Role r) {
    switch (r) {
        case Role::Warrior:   return "Танк";
        case Role::Mage:      return "Маг-разрушитель";
        case Role::Cleric:    return "Лекарь";
        case Role::Rogue:     return "Быстрый убийца";
        case Role::Archer:    return "Стрелок";
        case Role::Paladin:   return "Защитник-целитель";
        case Role::Berserker: return "Яростный боец";
        case Role::Druid:     return "Лекарь группы";
        case Role::Bard:      return "Вдохновитель";
        case Role::Seidmard:  return "Разрушитель брони";
        case Role::Monk:      return "Стойкий отшельник";
        case Role::Puppeteer: return "Связыватель врагов";
        case Role::Assassin:  return "Быстрый убийца";
        case Role::Warlord:   return "Щит и строй";
        case Role::Crossbowman: return "Тяжёлый стрелок";
    }
    return "";
}

const char* roleAbility(Role r) {
    switch (r) {
        case Role::Warrior:   return "Провокация: враги чаще целятся в него. Вариант «Паладин»: раз в 2 атаки лечит себя на 4, иначе самого раненого союзника.";
        case Role::Cleric:    return "Исцеление: лечит самого раненого союзника (АТК+2), если он ниже 60% ЗДР. Вариант «Друид» лечит всю группу цепью.";
        case Role::Rogue:     return "Крит 30% и обезвреживание ловушек. Вариант «Ассасин»: двойной удар, крит 20% и двойное золото за добивание.";
        case Role::Archer:    return "Залп: две цели по 90% или одна цель на 100%. Вариант «Арбалетчик»: 200% по одной цели, затем перезарядка.";
        case Role::Paladin:   return "Провокация и благословение: раз в 2 атаки лечит себя на 4, если ранен, иначе самого раненого союзника.";
        case Role::Berserker: return "Ярость: доп. удар ниже половины ЗДР; аура вампиризма 10%; агр как у Воина. Вариант «Полководец» даёт стартовый щит.";
        case Role::Druid:     return "Цепное лечение: 5/4/3/2+треть ЗАЩ всем союзникам после атаки.";
        case Role::Bard:      return "Вдохновение: усиливает сильнейшего союзника в бою; даёт скидку у торговца. Вариант - Сейдмард.";
        case Role::Mage:      return "Магия: игнорирует половину ЗАЩ; каждый 3-й ход после атаки - арканный взрыв по всем врагам (70% АТК). Вариант «Кукловод» связывает врагов.";
        case Role::Seidmard:  return "Руна: -2 ЗАЩ самому защищённому врагу (до -6) за удар; затем магия 60% АТК. Кузница: -20%.";
        case Role::Monk:      return "Не носит оружие и броню, но тренировка даёт +4 АТК/+2 ЗАЩ. Стойка меняет роль в бою.";
        case Role::Puppeteer: return "Раз в 3 атаки связывает всех живых врагов, включая боссов: они пропускают следующий ход.";
        case Role::Assassin:  return "Двойной удар (100%+40% АТК), крит 20%; ловушки только замечаются. Добивание даёт двойное золото.";
        case Role::Warlord:   return "В начале боя даёт всем щит, равный его ЗАЩ; агр как у Воина. Без ярости и вампиризма.";
        case Role::Crossbowman: return "Арбалет: 200% АТК по одной цели, затем следующий ход уходит на перезарядку.";
    }
    return "";
}

const char* stanceName(Stance s) {
    switch (s) {
        case Stance::Wind:      return "Ветер";
        case Stance::Lightning: return "Молния";
        case Stance::Earth:     return "Земля";
    }
    return "";
}
const char* stanceShort(Stance s) {
    switch (s) {
        case Stance::Wind:      return "Ветер";
        case Stance::Lightning: return "Молния";
        case Stance::Earth:     return "Земля";
    }
    return "";
}
const char* stanceDesc(Stance s) {
    switch (s) {
        case Stance::Wind:      return "50% отражение: урона нет, враг получает столько же. Перо ветра усиливает шанс.";
        case Stance::Lightning: return "130% АТК по 1-2 целям, магия игнорирует половину ЗАЩ.";
        case Stance::Earth:     return "+2 ЗАЩ, щит союзнику и 15% урона себе (до 25% ЗДР за раунд). Танк.";
    }
    return "";
}

static const RaceInfo kRaceInfo[kRaceCount + 1] = {
    {"Человек",        "+1 к ЗДР/АТК/ЗАЩ, но без бонуса к скорости."},
    {"Дворф",          "Все Weapons дают +1 АТК, но -1 СКР."},
    {"Дракон",         "+8 ЗАЩ и +4 ЗДР, но не может носить броню."},
    {"Трэнт",          "+2 к исходящему лечению, но -2 ЗДР."},
    {"Эльф",           "+2 к входящему лечению (кроме вампиризма), но -1 ЗАЩ."},
    {"Тёмный эльф",    "Не цель одиночных атак, пока не атаковал и не был ранен; AoE бьёт. -2 ЗДР."},
    {"Гном",           "+7% крита, но -2 АТК."},
    {"Полуорк",        "+3 АТК ниже половины ЗДР, но -1 ЗАЩ."},
    {"Тифлинг",        "Магия игнорирует всю ЗАЩ врага, но -2 ЗДР."},
    {"Аасимар",        "Щит 3 в начале каждого раунда, но -1 СКР."},
    {"Халфлинг",       "+2 СКР и иммунитет к ловушкам, но -1 ЗДР."},
    {"Голиаф",         "+5 ЗДР, но -1 СКР."},
    {"Орк",            "+3 АТК, но -2 ЗАЩ."},
    {"Лесной эльф",    "+1 СКР и +25% урона дальними атаками, но -1 ЗДР."},
    {"Шифтер",         "При первом ранении: щит 4 и +3 АТК на 2 хода, но -1 ЗАЩ."},
    {"Нежить",         "Один раз за бой воскресает с 20% ЗДР, но -25% лечения."},
    {"Огненный генаси","15% полученного урона возвращается атакующему, но -2 ЗАЩ."},
    {"Водный генаси",  "+2 входящего лечения и +1 ЗАЩ, но -1 АТК."},
    {"Земляной генаси","+2 ЗАЩ и +3 ЗДР, но -2 СКР."},
    {"Воздушный генаси","+3 СКР и +12% крита, но -2 ЗДР."},
    {"Нет",            "Раса ещё не выбрана."},  // Race::None, индекс kRaceCount
};

const RaceInfo& raceInfo(Race r) {
    const int i = static_cast<int>(r);
    return kRaceInfo[i >= 0 && i <= kRaceCount ? i : kRaceCount];
}

bool raceBansArmor(Race r) { return r == Race::Dragon; }

void setHeroRace(Hero& h, int raceId) {
    if (raceId < 0 || raceId >= kRaceCount) return;
    h.race = static_cast<Race>(raceId);
    if (raceBansArmor(h.race)) h.armor.reset();  // дракон не может носить броню
    h.recalc();
}

// Та же логика, что у умного симулятора (tools/sim.cpp): раса подбирается под
// сильную сторону роли. Держим таблицу в одном месте, чтобы событие и баланс
// не разъезжались.
Race preferredRaceFor(Role r, Stance stance) {
    switch (r) {
        case Role::Warrior:    return Race::Goliath;     // +5 ЗДР танку
        case Role::Mage:       return Race::Tiefling;    // магия игнорирует ЗАЩ
        case Role::Cleric:     return Race::Treant;      // +2 к исходящему лечению
        case Role::Rogue:      return Race::Gnome;       // +7% крита
        case Role::Archer:     return Race::WoodElf;     // +25% дальним боем
        case Role::Paladin:    return Race::Treant;      // лечение
        case Role::Berserker:  return Race::HalfOrc;     // +3 АТК ниже половины ЗДР
        case Role::Druid:      return Race::Treant;      // лечение
        case Role::Bard:       return Race::Human;       // +1 ко всем статам
        case Role::Seidmard:   return Race::Human;       // +1 ко всем статам
        case Role::Monk:
            switch (stance) {
                case Stance::Lightning: return Race::Tiefling;    // молния игнорирует ЗАЩ
                case Stance::Earth:     return Race::EarthGenasi;  // +2 ЗАЩ и +3 ЗДР
                case Stance::Wind:
                default:                return Race::AirGenasi;    // +3 СКР и +12% крита
            }
        case Role::Puppeteer:  return Race::Tiefling;    // магия игнорирует ЗАЩ
        case Role::Assassin:   return Race::Gnome;       // +7% крита
        case Role::Warlord:    return Race::Goliath;     // +5 ЗДР танку
        case Role::Crossbowman:return Race::WoodElf;     // +25% дальним боем
    }
    return Race::Human;
}

std::vector<HeroVariant> heroVariants(Role r) {
    if (r == Role::Monk) {
        std::vector<HeroVariant> out;
        for (int i = 0; i < 3; ++i) {
            const Stance s = static_cast<Stance>(i);
            out.push_back({i, stanceShort(s), stanceDesc(s)});
        }
        return out;
    }
    if (isArcherFamily(r)) {
        return {
            {0, "Лучник", "Залп: две цели по 90% АТК; одна цель - один выстрел на 100%."},
            {1, "Арбалетчик", "Один выстрел на 200% АТК, но следующий ход - перезарядка."},
        };
    }
    if (isWarriorFamily(r)) {
        return {
            {0, "Воин", "Провокация: враги чаще целятся в него. Надёжная опора отряда."},
            {1, "Паладин", "Провокация и лечение: раз в 2 атаки лечит себя на 4 или раненого союзника."},
        };
    }
    if (isMageFamily(r)) {
        return {
            {0, "Маг", "Магия игнорирует половину ЗАЩ; каждые 3-й удар - взрыв 70% АТК по всем врагам."},
            {1, "Кукловод", "Раз в 3 атаки связывает всех врагов, включая боссов: они пропускают следующий ход."},
        };
    }
    if (isClericFamily(r)) {
        return {
            {0, "Жрица", "Лечит самого раненого союзника (АТК+2), если он ниже 60% ЗДР."},
            {1, "Друид", "Цепное лечение 5/4/3/2 + треть ЗАЩ всем союзникам после атаки."},
        };
    }
    if (isRogueFamily(r)) {
        return {
            {0, "Вор", "Крит 30%; всегда обезвреживает ловушки."},
            {1, "Ассасин", "Двойной удар 100%+40% АТК, крит 20%; ловушки только замечает; добивание даёт двойное золото."},
        };
    }
    if (isBerserkerFamily(r)) {
        return {
            {0, "Берсерк", "Ярость ниже половины ЗДР; вампиризм 10% для отряда; агр как у Воина."},
            {1, "Полководец", "В начале боя щит всем по своей ЗАЩ; агр как у Воина; без ярости и вампиризма."},
        };
    }
    if (isBardFamily(r)) {
        return {
            {0, "Бард", "Вдохновение: +АТК/3 сильнейшему союзнику; скидка 15% у торговца."},
            {1, "Сейдмард", "Руна: -2 ЗАЩ врагу (до -6), затем магия 60% АТК; скидка 20% в кузнице."},
        };
    }
    return {};
}

int heroVariant(const Hero& h) {
    switch (h.role) {
        case Role::Monk:      return static_cast<int>(h.stance);
        case Role::Archer:    return 0;
        case Role::Crossbowman: return 1;
        case Role::Warrior:   return 0;
        case Role::Paladin:   return 1;
        case Role::Mage:      return 0;
        case Role::Puppeteer: return 1;
        case Role::Cleric:    return 0;
        case Role::Druid:     return 1;
        case Role::Rogue:     return 0;
        case Role::Assassin:  return 1;
        case Role::Berserker: return 0;
        case Role::Warlord:   return 1;
        case Role::Bard:      return 0;
        case Role::Seidmard:  return 1;
        default:              return 0;
    }
}

void setHeroVariant(Hero& h, int id) {
    if (h.role == Role::Monk) {
        if (id < 0 || id >= 3) return;
        h.stance = static_cast<Stance>(id);
        h.recalc();  // Земля даёт +2 ЗАЩ сразу, без ожидания следующего пересчёта
        return;
    }
    // Парные роли живут на одной карточке: статы не меняются, меняются только
    // роль, имя и боевое умение. Неверный id просто игнорируется.
    auto switchPair = [&](Role base, Role alt, const char* baseName, const char* altName) {
        if (id < 0 || id >= 2) return;
        h.role = id == 0 ? base : alt;
        h.name = id == 0 ? baseName : altName;
        h.recalc();
    };
    if (isWarriorFamily(h.role))      { switchPair(Role::Warrior,   Role::Paladin,    "Воин",    "Паладин");    return; }
    if (isMageFamily(h.role))         { switchPair(Role::Mage,      Role::Puppeteer,  "Маг",     "Кукловод");   return; }
    if (isClericFamily(h.role))       { switchPair(Role::Cleric,    Role::Druid,      "Жрица",   "Друид");      return; }
    if (isRogueFamily(h.role))        { switchPair(Role::Rogue,     Role::Assassin,   "Вор",     "Ассасин");    return; }
    if (isArcherFamily(h.role))       { switchPair(Role::Archer,    Role::Crossbowman,"Лучник",  "Арбалетчик"); return; }
    if (isBerserkerFamily(h.role))    { switchPair(Role::Berserker, Role::Warlord,    "Берсерк", "Полководец"); return; }
    if (isBardFamily(h.role))         { switchPair(Role::Bard,      Role::Seidmard,   "Бард",    "Сейдмард");   return; }
}

Role variantRole(Role cardRole, int id) {
    if (cardRole == Role::Monk) return Role::Monk;  // стойки бесплатны
    switch (cardRole) {
        case Role::Warrior: case Role::Paladin:     return id == 1 ? Role::Paladin : Role::Warrior;
        case Role::Mage: case Role::Puppeteer:      return id == 1 ? Role::Puppeteer : Role::Mage;
        case Role::Cleric: case Role::Druid:        return id == 1 ? Role::Druid : Role::Cleric;
        case Role::Rogue: case Role::Assassin:      return id == 1 ? Role::Assassin : Role::Rogue;
        case Role::Archer: case Role::Crossbowman:  return id == 1 ? Role::Crossbowman : Role::Archer;
        case Role::Berserker: case Role::Warlord:   return id == 1 ? Role::Warlord : Role::Berserker;
        case Role::Bard: case Role::Seidmard:       return id == 1 ? Role::Seidmard : Role::Bard;
        default: return cardRole;
    }
}

bool isLockedVariant(Role r) {
    switch (r) {
        case Role::Paladin:
        case Role::Druid:
        case Role::Puppeteer:
        case Role::Assassin:
        case Role::Warlord:
        case Role::Seidmard:
        case Role::Crossbowman: return true;
        default: return false;
    }
}

const char* itemKindName(ItemKind k) {
    switch (k) {
        case ItemKind::Weapon: return "Оружие";
        case ItemKind::Armor:  return "Броня";
        case ItemKind::Relic:  return "Реликвия";
        case ItemKind::Potion: return "Зелье";
    }
    return "";
}

// ------------------------------------------------------------------- Hero

std::optional<Item>& Hero::slot(ItemKind k) {
    return k == ItemKind::Weapon ? weapon : k == ItemKind::Armor ? armor : relic;
}
const std::optional<Item>& Hero::slot(ItemKind k) const {
    return k == ItemKind::Weapon ? weapon : k == ItemKind::Armor ? armor : relic;
}

void Hero::recalc() {
    int hpB = 0, atkB = 0, defB = 0, spdB = 0, crit = 0, vamp = 0;
    if (weapon) atkB += weapon->power;
    if (armor) {
        defB += armor->power;
        hpB += armor->tier * 3;
    }
    if (relic) {
        switch (relic->relic) {
            case RelicEffect::Vitality: hpB += relic->power; break;
            case RelicEffect::Haste:    spdB += relic->power; break;
            case RelicEffect::Keen:     crit += relic->power; break;
            case RelicEffect::Vampire:  vamp += relic->power; break;
        }
    }
    // Стойка Земли компенсирует отсутствие брони постоянной +2 ЗАЩ.
    if (role == Role::Monk && stance == Stance::Earth) defB += 2;

    // Расовые бонусы к характеристикам. Динамические эффекты (-low HP, крит, лечение)
    // применяются в Combat, здесь только постоянные модификаторы.
    switch (race) {
        case Race::Human:      hpB += 1; atkB += 1; defB += 1; break;
        case Race::Dwarf:      if (weapon) atkB += 1; spdB -= 1; break;
        case Race::Dragon:     hpB += 4; defB += 8; break;
        case Race::Treant:     hpB -= 2; break;
        case Race::Elf:        defB -= 1; break;
        case Race::Drow:       hpB -= 2; break;
        case Race::Gnome:      atkB -= 2; break;
        case Race::HalfOrc:    defB -= 1; break;
        case Race::Tiefling:   hpB -= 2; break;
        case Race::Aasimar:    spdB -= 1; break;
        case Race::Halfling:   hpB -= 1; spdB += 2; break;
        case Race::Goliath:    hpB += 5; spdB -= 1; break;
        case Race::Orc:        atkB += 3; defB -= 2; break;
        case Race::WoodElf:    hpB -= 1; spdB += 1; break;
        case Race::Shifter:    defB -= 1; break;
        case Race::Undying:    break;
        case Race::FireGenasi: defB -= 2; break;
        case Race::WaterGenasi:atkB -= 1; defB += 1; break;
        case Race::EarthGenasi:hpB += 3; defB += 2; spdB -= 2; break;
        case Race::AirGenasi:  hpB -= 2; spdB += 3; break;
    }
    const int newMax = std::max(1, baseHp + hpB);
    if (alive()) {
        // Текущее здоровье следует за максимальным в обе стороны: надевание предмета
        // прибавляет и текущее, снятие - возвращает оба значения. Иначе снятие
        // бесплатно лечило бы героя (макс. упал, текущее осталось).
        hp += newMax - maxHp;
        hp = std::max(1, std::min(hp, newMax));
    }
    maxHp = newMax;
    // Отрицательные свойства уникального оружия (события): складываем с базой/баффами.
    const int penAtk = weapon ? weapon->eventPenaltyAtk : 0;
    const int penDef = armor ? armor->eventPenaltyDef : 0;
    atk = std::max(1, baseAtk + buffAtk + buffAtkCombat + atkB + penAtk);
    def = std::max(0, baseDef + buffDef + defB + penDef);
    spd = std::max(1, baseSpd + spdB);
    critPct = crit + metaCritPct;
    lifestealPct = vamp;
}

Hero makeHero(const std::string& name, Role role, int hp, int atk, int def, int spd) {
    Hero h;
    h.name = name;
    h.role = role;
    h.baseHp = h.hp = h.maxHp = hp;
    h.baseAtk = h.atk = atk;
    h.baseDef = h.def = def;
    h.baseSpd = h.spd = spd;
    return h;
}

std::vector<Hero> heroRoster() {
    return {
        makeHero("Воин",    Role::Warrior,   39, 7, 3, 3),  // среднее Воина и Паладина; Паладин - вариант
        makeHero("Маг",     Role::Mage,      28, 10, 1, 5),  // +2 ЗДР: арканный взрыв усилен до 70% АТК
        makeHero("Жрица",   Role::Cleric,    30, 5, 2, 3),
        makeHero("Вор",     Role::Rogue,     30, 9, 2, 7),  // +2 ЗДР: крит усилен до 30%
        makeHero("Лучник",  Role::Archer,    28, 10, 1, 6),
        makeHero("Берсерк", Role::Berserker, 40, 11, 2, 5),  // Полководец - вариант
        makeHero("Бард",    Role::Bard,      29, 8, 2, 4),  // среднее Барда и Сейдмарда; Сейдмард - вариант
        // База уже включает «виртуальное снаряжение» 2 тира: +3 АТК, +3 ЗАЩ, +6 ЗДР.
        // Слоты оружия/брони заблокированы, реликвия идёт сверху.
        makeHero("Монах",    Role::Monk,      40, 10, 5, 5),
    };
}

// ------------------------------------------------------------------- loot

Item rollLootOfKind(Rng& rng, ItemKind kind, int tier) {
    tier = std::max(1, std::min(4, tier));
    static const char* weapons[4] = {"Ржавый меч", "Стальной клинок", "Зачарованный клинок", "Клинок героя"};
    static const char* armors[4]  = {"Кожаная куртка", "Кольчуга", "Латы", "Драконья чешуя"};
    static const char* potions[4] = {"Малое зелье", "Зелье лечения", "Большое зелье", "Эликсир жизни"};
    static const char* relics[4]  = {"Амулет жизни", "Перо ветра", "Глаз сокола", "Клык вампира"};

    Item it;
    it.tier = tier;
    it.kind = kind;
    if (kind == ItemKind::Weapon) {
        it.name = weapons[tier - 1];
        it.power = tier * 2 + rng.range(0, 1);
    } else if (kind == ItemKind::Armor) {
        it.name = armors[tier - 1];
        it.power = tier + rng.range(0, 1);
    } else if (kind == ItemKind::Relic) {
        int e = rng.range(0, 3);
        it.relic = static_cast<RelicEffect>(e);
        it.name = relics[e];
        switch (it.relic) {
            case RelicEffect::Vitality: it.power = 7 * tier; break;
            case RelicEffect::Haste:    it.power = tier; break;
            case RelicEffect::Keen:     it.power = 8 * tier; break;
            case RelicEffect::Vampire:  it.power = 7 * tier; break;
        }
    } else {
        it.name = potions[tier - 1];
        it.power = 10 * tier;
    }
    return it;
}

Item rollLoot(Rng& rng, int tier) {
    tier = std::max(1, std::min(4, tier));
    int r = rng.range(1, 100);
    ItemKind kind = (r <= 32) ? ItemKind::Weapon
                  : (r <= 60) ? ItemKind::Armor
                  : (r <= 82) ? ItemKind::Relic
                              : ItemKind::Potion;
    return rollLootOfKind(rng, kind, tier);
}

Item makePotion(int tier) {
    static const char* potions[4] = {"Малое зелье", "Зелье лечения", "Большое зелье", "Эликсир жизни"};
    tier = std::max(1, std::min(4, tier));
    Item it;
    it.kind = ItemKind::Potion;
    it.tier = tier;
    it.name = potions[tier - 1];
    it.power = 10 * tier;
    return it;
}

std::string itemBonusText(const Item& it) {
    switch (it.kind) {
        case ItemKind::Weapon: return fmt("+%d АТК", it.power);
        case ItemKind::Armor:  return fmt("+%d ЗАЩ, +%d ЗДР", it.power, it.tier * 3);
        case ItemKind::Potion: return fmt("лечит %d", it.power);
        case ItemKind::Relic:
            switch (it.relic) {
                case RelicEffect::Vitality: return fmt("+%d макс. ЗДР", it.power);
                case RelicEffect::Haste:    return fmt("+%d СКР", it.power);
                case RelicEffect::Keen:     return fmt("+%d%% шанс крита", it.power);
                case RelicEffect::Vampire:  return fmt("вампиризм %d%%", it.power);
            }
    }
    return "";
}


Item upgradeItem(const Item& it) {
    static const char* weapons[4] = {"Ржавый меч", "Стальной клинок", "Зачарованный клинок", "Клинок героя"};
    static const char* armors[4]  = {"Кожаная куртка", "Кольчуга", "Латы", "Драконья чешуя"};
    static const char* relics[4]  = {"Амулет жизни", "Перо ветра", "Глаз сокола", "Клык вампира"};
    Item up = it; up.tier = std::min(4, it.tier + 1);
    switch (up.kind) {
      case ItemKind::Weapon: up.name = weapons[up.tier-1]; up.power = up.tier*2+1; break;
      case ItemKind::Armor: up.name = armors[up.tier-1]; up.power = up.tier+1; break;
      case ItemKind::Relic: up.name = relics[static_cast<int>(it.relic)];
        switch(it.relic) { case RelicEffect::Vitality: up.power=7*up.tier; break; case RelicEffect::Haste: up.power=up.tier; break; case RelicEffect::Keen: up.power=8*up.tier; break; case RelicEffect::Vampire: up.power=7*up.tier; break; } break;
      case ItemKind::Potion: up.power=10*up.tier; break;
    } return up;
}

// ----------------------------------------------------------------- магазин

int itemPrice(const Item& it) {
    static const int weapon[4] = {20, 48, 115, 260};
    static const int armor[4]  = {20, 48, 115, 260};
    static const int relic[4]  = {26, 58, 135, 300};
    static const int potion[4] = {12, 26, 55, 120};
    const int t = std::max(1, std::min(4, it.tier)) - 1;
    switch (it.kind) {
        case ItemKind::Weapon: return weapon[t];
        case ItemKind::Armor:  return armor[t];
        case ItemKind::Relic:  return relic[t];
        case ItemKind::Potion: return potion[t];
    }
    return 0;
}

int itemSellPrice(const Item& it) {
    // Торговец выкупает вещь за половину стоимости - продажа никогда не
    // окупает покупку полностью, но позволяет вернуть часть монет.
    return std::max(1, itemPrice(it) / 2);
}

std::vector<ShopOffer> makeShopStock(Rng& rng, int count, int discountPct) {
    std::vector<ShopOffer> out;
    for (int i = 0; i < count; ++i) {
        const int r = rng.range(1, 100);
        const int tier = r <= 52 ? 1 : r <= 92 ? 2 : 3;  // т3 - редкость (8%)
        Item it;
        for (int attempt = 0; attempt < 12; ++attempt) {
            it = rollLoot(rng, tier);
            bool dup = false;
            for (const auto& o : out)
                if (o.item.name == it.name && o.item.power == it.power) dup = true;
            if (!dup) break;
        }
        ShopOffer o;
        o.item = it;
        o.price = std::max(1, itemPrice(it) * (100 - std::max(0, std::min(90, discountPct))) / 100);
        out.push_back(o);
    }
    return out;
}

// ------------------------------------------------------------------ Party

Party::Party() {
    auto roster = heroRoster();
    heroes.assign(roster.begin(), roster.begin() + 4);
}

Party::Party(std::vector<Hero> h) : heroes(std::move(h)) {}

bool Party::anyAlive() const {
    return std::any_of(heroes.begin(), heroes.end(), [](const Hero& h) { return h.alive(); });
}
int Party::aliveCount() const {
    return static_cast<int>(std::count_if(heroes.begin(), heroes.end(), [](const Hero& h) { return h.alive(); }));
}
int Party::totalHp() const {
    int s = 0;
    for (auto& h : heroes) s += std::max(0, h.hp);
    return s;
}
int Party::totalMaxHp() const {
    int s = 0;
    for (auto& h : heroes) s += h.maxHp;
    return s;
}
void Party::healPercent(int pct) {
    for (auto& h : heroes)
        if (h.alive()) h.hp = std::min(h.maxHp, h.hp + h.maxHp * pct / 100);
}
void Party::clearCombatBuffs() { for (auto& h : heroes) { h.buffAtkCombat = 0; h.recalc(); } }
void Party::buff(int index, int atk, int def) {
    if (index < 0 || index >= static_cast<int>(heroes.size()) || !heroes[index].alive()) return;
    heroes[index].buffAtk += atk;
    heroes[index].buffDef += def;
    heroes[index].recalc();
}
Hero* Party::findAlive(Role r) {
    for (auto& h : heroes) if (h.alive() && h.role == r) return &h;
    return nullptr;
}
const Hero* Party::findAlive(Role r) const {
    for (const auto& h : heroes) if (h.alive() && h.role == r) return &h;
    return nullptr;
}

int Party::potionCount() const {
    return static_cast<int>(std::count_if(bag.begin(), bag.end(), [](const Item& i) { return i.kind == ItemKind::Potion; }));
}

bool Party::takeBestPotion(int& power) {
    int best = -1;
    for (int i = 0; i < static_cast<int>(bag.size()); ++i)
        if (bag[i].kind == ItemKind::Potion && (best < 0 || bag[i].power > bag[best].power)) best = i;
    if (best < 0) return false;
    power = bag[best].power;
    bag.erase(bag.begin() + best);
    return true;
}

bool Party::equipFromBag(int bagIndex, int heroIndex) {
    if (bagIndex < 0 || bagIndex >= static_cast<int>(bag.size())) return false;
    if (heroIndex < 0 || heroIndex >= static_cast<int>(heroes.size())) return false;
    Hero& h = heroes[heroIndex];
    Item it = bag[bagIndex];
    if (it.kind == ItemKind::Potion || !h.alive()) return false;
    // Монах сознательно отказывается от оружия и брони: его база уже их компенсирует.
    if (h.role == Role::Monk && (it.kind == ItemKind::Weapon || it.kind == ItemKind::Armor)) return false;
    // Дракон не носит броню (вместо неё у него постоянные +4 ЗАЩ).
    if (raceBansArmor(h.race) && it.kind == ItemKind::Armor) return false;
    bag.erase(bag.begin() + bagIndex);
    std::optional<Item>& s = h.slot(it.kind);
    if (s) bag.push_back(*s);  // старый предмет возвращается в рюкзак
    s = it;
    h.recalc();
    return true;
}

bool Party::unequip(int heroIndex, ItemKind kind) {
    if (heroIndex < 0 || heroIndex >= static_cast<int>(heroes.size()) || kind == ItemKind::Potion) return false;
    Hero& h = heroes[heroIndex];
    std::optional<Item>& s = h.slot(kind);
    if (!s) return false;
    bag.push_back(*s);
    s.reset();
    h.recalc();
    return true;
}

bool Party::usePotion(int bagIndex, int heroIndex) {
    if (bagIndex < 0 || bagIndex >= static_cast<int>(bag.size())) return false;
    if (heroIndex < 0 || heroIndex >= static_cast<int>(heroes.size())) return false;
    Hero& h = heroes[heroIndex];
    if (bag[bagIndex].kind != ItemKind::Potion || !h.alive() || h.hp >= h.maxHp) return false;
    h.hp = std::min(h.maxHp, h.hp + bag[bagIndex].power);
    bag.erase(bag.begin() + bagIndex);
    return true;
}

// ------------------------------------------------- сохранение отряда и вещей

void saveItem(std::ostream& os, const Item& it) {
    os << std::quoted(it.name) << ' ' << static_cast<int>(it.kind) << ' ' << it.tier << ' ' << it.power << ' '
       << static_cast<int>(it.relic) << ' ' << it.eventPenaltyAtk << ' ' << it.eventPenaltyDef;
}

bool loadItem(std::istream& is, Item& it) {
    int kind = 0, relic = 0;
    Item v;
    if (!(is >> std::quoted(v.name) >> kind >> v.tier >> v.power >> relic >> v.eventPenaltyAtk >> v.eventPenaltyDef))
        return false;
    if (kind < static_cast<int>(ItemKind::Weapon) || kind > static_cast<int>(ItemKind::Potion)) return false;
    if (relic < static_cast<int>(RelicEffect::Vitality) || relic > static_cast<int>(RelicEffect::Vampire)) return false;
    if (v.tier < 1 || v.tier > 4) return false;
    v.kind = static_cast<ItemKind>(kind);
    v.relic = static_cast<RelicEffect>(relic);
    it = std::move(v);
    return true;
}

namespace {

void saveOptItem(std::ostream& os, const std::optional<Item>& o) {
    os << ' ' << (o ? 1 : 0);
    if (o) { os << ' '; saveItem(os, *o); }
}

bool loadOptItem(std::istream& is, std::optional<Item>& o) {
    int has = 0;
    if (!(is >> has)) return false;
    if (!has) { o.reset(); return true; }
    Item it;
    if (!loadItem(is, it)) return false;
    o = std::move(it);
    return true;
}

}  // namespace

void saveParty(std::ostream& os, const Party& p) {
    os << "P " << p.heroes.size() << ' ' << p.bag.size() << ' ' << p.coins << '\n';
    for (const Hero& h : p.heroes) {
        os << std::quoted(h.name) << ' ' << static_cast<int>(h.role) << ' ' << static_cast<int>(h.stance) << ' '
           << static_cast<int>(h.race) << ' ' << h.hp << ' ' << h.maxHp << ' ' << h.atk << ' ' << h.def << ' '
           << h.spd << ' ' << h.critPct << ' ' << h.lifestealPct << ' ' << h.baseHp << ' ' << h.baseAtk << ' '
           << h.baseDef << ' ' << h.baseSpd << ' ' << h.metaCritPct << ' ' << h.buffAtk << ' ' << h.buffDef
           << ' ' << h.buffAtkCombat << ' ' << (h.away ? 1 : 0);
        saveOptItem(os, h.weapon);
        saveOptItem(os, h.armor);
        saveOptItem(os, h.relic);
        os << '\n';
    }
    for (const Item& it : p.bag) { saveItem(os, it); os << '\n'; }
}

bool loadParty(std::istream& is, Party& p) {
    std::string tag;
    size_t heroCount = 0, bagCount = 0;
    int coins = 0;
    if (!(is >> tag) || tag != "P" || !(is >> heroCount >> bagCount >> coins)) return false;
    if (heroCount > 32 || bagCount > 512) return false;

    Party v;
    v.heroes.clear();
    v.bag.clear();
    v.coins = std::max(0, coins);
    for (size_t i = 0; i < heroCount; ++i) {
        Hero h;
        int role = 0, stance = 0, race = 0, away = 0;
        if (!(is >> std::quoted(h.name) >> role >> stance >> race >> h.hp >> h.maxHp >> h.atk >> h.def >> h.spd >>
              h.critPct >> h.lifestealPct >> h.baseHp >> h.baseAtk >> h.baseDef >> h.baseSpd >> h.metaCritPct >>
              h.buffAtk >> h.buffDef >> h.buffAtkCombat >> away))
            return false;
        if (role < 0 || role > static_cast<int>(Role::Crossbowman)) return false;
        if (stance < 0 || stance > static_cast<int>(Stance::Earth)) return false;
        if (race < 0 || race > static_cast<int>(Race::None)) return false;
        h.role = static_cast<Role>(role);
        h.stance = static_cast<Stance>(stance);
        h.race = static_cast<Race>(race);
        h.away = away != 0;
        if (!loadOptItem(is, h.weapon) || !loadOptItem(is, h.armor) || !loadOptItem(is, h.relic)) return false;
        v.heroes.push_back(std::move(h));
    }
    for (size_t i = 0; i < bagCount; ++i) {
        Item it;
        if (!loadItem(is, it)) return false;
        v.bag.push_back(std::move(it));
    }
    p = std::move(v);
    return true;
}

}  // namespace dc
