#pragma once
#include <istream>
#include <optional>
#include <ostream>
#include <string>
#include <vector>
#include "Rng.h"

namespace dc {

struct Hero;

// НОВЫЕ РОЛИ ДОБАВЛЯТЬ ТОЛЬКО В КОНЕЦ: ID достижений = 100 +_role, а heroWins
// индексируется этим же значением. Сдвиг существующих ролей сломает старые сохранения.
enum class Role {
    Warrior, Mage, Cleric, Rogue, Archer, Paladin, Berserker, Druid, Bard, Seidmard, Monk,
    Puppeteer, Assassin, Warlord, Crossbowman  // новые роли-варианты: только в конец, ID 11..14
};

inline bool isHealer(Role r) { return r == Role::Cleric || r == Role::Druid; }
// Берсерк и Полководец притягивают врагов так же, как Воин и Паладин.
inline bool isTank(Role r) {
    return r == Role::Warrior || r == Role::Paladin || r == Role::Berserker || r == Role::Warlord;
}
// Варианты - не отдельные карточки, а вторые роли на тех же героях. Роли остаются
// отдельными, чтобы достижения, скидки и руны продолжали работать как раньше.
inline bool isWarriorFamily(Role r) { return r == Role::Warrior || r == Role::Paladin; }
inline bool isMageFamily(Role r) { return r == Role::Mage || r == Role::Puppeteer; }
inline bool isClericFamily(Role r) { return r == Role::Cleric || r == Role::Druid; }
inline bool isRogueFamily(Role r) { return r == Role::Rogue || r == Role::Assassin; }
inline bool isArcherFamily(Role r) { return r == Role::Archer || r == Role::Crossbowman; }
inline bool isBerserkerFamily(Role r) { return r == Role::Berserker || r == Role::Warlord; }
inline bool isBardFamily(Role r) { return r == Role::Bard || r == Role::Seidmard; }
const char* roleTitle(Role r);    // короткое описание роли
const char* roleAbility(Role r);  // описание умения

// Стойки Монаха. Выбираются на карточке героя и сохраняются в Hero между этажами.
enum class Stance { Wind, Lightning, Earth };
const char* stanceName(Stance s);   // полное имя: Ветер / Молния / Земля
const char* stanceShort(Stance s);  // надпись на кнопке
const char* stanceDesc(Stance s);   // короткое описание под кнопками

// Расы. НОВЫЕ РАСЫ ДОБАВЛЯТЬ ТОЛЬКО В КОНЕЦ: индексы используются в экране
// выбора и в симуляторе. Всего 20 рас, на забег предлагается случайные 6.
enum class Race {
    Human, Dwarf, Dragon, Treant, Elf, Drow, Gnome, HalfOrc, Tiefling, Aasimar,
    Halfling, Goliath, Orc, WoodElf, Shifter, Undying, FireGenasi, WaterGenasi,
    EarthGenasi, AirGenasi,
    None  // раса ещё не выбрана: бонусов нет. Не предлагается игроку.
};
constexpr int kRaceCount = 20;  // только играбельные расы, индексы 0..19
struct RaceInfo {
    const char* name;
    const char* desc;  // короткая подсказка для картинки и справочника
};
const RaceInfo& raceInfo(Race r);
// Самая подходящая раса для роли (для Монаха учитывается стойка). Используется
// при подборе замены в событии «Потерявшийся герой» и в умном симуляторе.
Race preferredRaceFor(Role r, Stance stance = Stance::Wind);

// Универсальный «вариант» героя: стойки Монаха и все парные роли
// (Воин/Паладин, Маг/Кукловод, Жрица/Друид, Вор/Ассасин, Лучник/Арбалетчик,
// Берсерк/Полководец, Бард/Сейдмард). Кнопки на карточке героя не меняются.
struct HeroVariant {
    int id = 0;
    std::string label;
    std::string desc;
};
std::vector<HeroVariant> heroVariants(Role r);  // пусто, если у роли нет вариантов
int heroVariant(const Hero& h);                 // текущий id (Монах = Stance, парные роли = 0/1)
void setHeroVariant(Hero& h, int id);           // игнорирует чужие роли и неверные id
// Роль, которая получится при выборе варианта id на карточке cardRole.
Role variantRole(Role cardRole, int id);
// Альтернативные роли (Паладин, Друид, ...), которые открываются за артефакты.
bool isLockedVariant(Role r);

void setHeroRace(Hero& h, int raceId);          // применяет расу и пересчитывает статы
bool raceBansArmor(Race r);                     // Дракон не носит броню

enum class ItemKind { Weapon, Armor, Relic, Potion };
enum class RelicEffect { Vitality, Haste, Keen, Vampire };

// Аура Берсерка: уменьшенный вампиризм (10% вместо прежних 20% только себе)
// получают все герои, если Берсерк выбран в отряде.
constexpr int kBerserkerAuraVampPct = 10;

struct Item {
    std::string name;
    ItemKind kind = ItemKind::Weapon;
    int tier = 1;     // 1..4
    int power = 0;    // основная величина (АТК / ЗАЩ / лечение / сила реликвии)
    RelicEffect relic = RelicEffect::Vitality;
    // Отрицательные свойства событий: можно снять в кузнице (уникальное оружие).
    int eventPenaltyAtk = 0;
    int eventPenaltyDef = 0;
};

// Добыча по уровню 1..4 (чем выше сложность комнаты, тем сильнее предмет).
Item rollLoot(Rng& rng, int tier);
Item rollLootOfKind(Rng& rng, ItemKind kind, int tier);
Item makePotion(int tier);                   // зелье заданного уровня (без случайности)
std::string itemBonusText(const Item& it);   // короткое описание эффекта
Item upgradeItem(const Item& it);
const char* itemKindName(ItemKind k);

struct Hero {
    std::string name;
    Role role = Role::Warrior;
    Stance stance = Stance::Wind;  // стойка Монаха; у остальных вариантов роль хранится в role
    Race race = Race::None;        // раса выбирается после класса, бонусы применяются в recalc() и в бою
    // текущие значения (с учётом снаряжения и баффов)
    int hp = 1, maxHp = 1, atk = 1, def = 0, spd = 1;
    int critPct = 0;       // шанс крита (реликвии + Наследие)
    int lifestealPct = 0;  // вампиризм от реликвий
    // базовые значения
    int baseHp = 1, baseAtk = 1, baseDef = 0, baseSpd = 1;
    int metaCritPct = 0;   // шанс крита от «Наследия»
    int buffAtk = 0, buffDef = 0;  // баффы с привала
    int buffAtkCombat = 0;
    bool away = false;             // проглочен боссом: не участвует в бою
    std::optional<Item> weapon, armor, relic;

    bool alive() const { return hp > 0; }
    bool inFight() const { return hp > 0 && !away; }
    void recalc();                       // пересчёт характеристик из базовых + снаряжение
    std::optional<Item>& slot(ItemKind k);
    const std::optional<Item>& slot(ItemKind k) const;
};

Hero makeHero(const std::string& name, Role role, int hp, int atk, int def, int spd);

// Все доступные герои (для экрана выбора отряда).
std::vector<Hero> heroRoster();

// Лот у торговца.
struct ShopOffer {
    Item item;
    int price = 0;
    bool sold = false;
};
int itemPrice(const Item& it);                              // цена покупки в монетах
int itemSellPrice(const Item& it);                          // выкуп торговца: 50% от цены, но не меньше 1
std::vector<ShopOffer> makeShopStock(Rng& rng, int count, int discountPct = 0);  // т1 часто, т2 нередко, т3 редко

class Party {
public:
    Party();                                // отряд по умолчанию: первые четыре героя
    explicit Party(std::vector<Hero> heroes);

    bool anyAlive() const;
    int aliveCount() const;
    int totalHp() const;
    int totalMaxHp() const;
    void healPercent(int pct);
    void buff(int index, int atk, int def);
    void clearCombatBuffs();
    Hero* findAlive(Role r);
    const Hero* findAlive(Role r) const;

    // --- рюкзак ---
    int potionCount() const;
    bool takeBestPotion(int& power);                 // для автобоя: достаёт лучшее зелье
    bool equipFromBag(int bagIndex, int heroIndex);  // надеть (старый предмет возвращается в рюкзак)
    bool unequip(int heroIndex, ItemKind slot);      // снять в рюкзак
    bool usePotion(int bagIndex, int heroIndex);     // выпить зелье вне боя

    std::vector<Hero> heroes;
    std::vector<Item> bag;
    int coins = 0;  // монеты (падают с врагов, тратятся у торговца)
};

// --- сохранение забега ---
void saveItem(std::ostream& os, const Item& it);
bool loadItem(std::istream& is, Item& it);
void saveParty(std::ostream& os, const Party& p);
bool loadParty(std::istream& is, Party& p);

}  // namespace dc
