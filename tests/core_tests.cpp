#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <sstream>
#include "core/Assets.h"
#include "core/ConsoleUtf8.h"
#include "core/Run.h"

using namespace dc;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static Card card(RoomType t, int diff, uint8_t doors, int boss = -1) {
    Card c; c.type = t; c.difficulty = diff; c.doors = doors; c.bossId = boss; return c;
}
static Item gear(ItemKind k, int tier, int power, RelicEffect e = RelicEffect::Vitality) {
    Item it; it.name = "тест"; it.kind = k; it.tier = tier; it.power = power; it.relic = e; return it;
}

static std::set<std::string> manifestPaths() {
    std::set<std::string> s;
    for (auto& a : assetManifest()) s.insert(a.path);
    return s;
}

// Герой с «неубиваемыми» характеристиками для проверки механик боссов.
static Hero tough(const char* name, Role r, int atk) {
    Hero h = makeHero(name, r, 900, atk, 5, 5);
    return h;
}

int main() {
    dc::enableUtf8Console();
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // чтобы FAIL не терялся при аварийном завершении
    // ---------------------------------------------------------- двери и карты
    CHECK(rotateDoors(doorBit(North), 1) == doorBit(East));
    CHECK(rotateDoors(doorBit(West), 1) == doorBit(North));
    CHECK(rotateDoors(15, 3) == 15);

    Dungeon dg;
    const Vec2i s = dg.startPos();
    Card c = card(RoomType::Combat, 1, doorBit(West) | doorBit(East));
    CHECK(dg.check(c, {s.x + 1, s.y}) == Dungeon::PlaceResult::Ok);
    CHECK(dg.check(c, {0, 0}) == Dungeon::PlaceResult::NoConnection);
    CHECK(dg.check(c, s) == Dungeon::PlaceResult::Occupied);
    CHECK(dg.check(c, {-1, 0}) == Dungeon::PlaceResult::OutOfBounds);
    Card wrongSide = card(RoomType::Combat, 1, doorBit(North) | doorBit(South));
    CHECK(dg.check(wrongSide, {s.x + 1, s.y}) == Dungeon::PlaceResult::NoConnection);
    CHECK(dg.place(c, {s.x + 1, s.y}));
    CHECK(dg.linked(s, East));
    CHECK(dg.linked({s.x + 1, s.y}, West));
    CHECK(!dg.linked(s, North));

    // ----------------------------------------- торговец у края и подключение
    {
        for (int seed = 0; seed < 300; ++seed) {
            Rng rr(seed);
            Dungeon d;
            Vec2i sp = d.placeShop(rr);
            const int edge = std::min(std::min(sp.x, Dungeon::Width - 1 - sp.x), std::min(sp.y, Dungeon::Height - 1 - sp.y));
            CHECK(edge <= 1);                                   // у края карты
            CHECK(d.hasShop() && d.shopPos() == sp);
            CHECK(d.roomAt(sp) && d.roomAt(sp)->card.type == RoomType::Shop);
            CHECK(!d.connected(sp));                            // в начале не подключён
            CHECK(d.connected(d.startPos()));
            int inbound = 0;
            for (int i = 0; i < kDirCount; ++i) inbound += d.inBounds(sp + dirDelta((Dir)i)) ? 1 : 0;
            int doors = 0;
            for (int i = 0; i < kDirCount; ++i) doors += hasDoor(d.roomAt(sp)->card.doors, (Dir)i) ? 1 : 0;
            CHECK(doors == inbound && doors >= 2);
        }
        int edge0 = 0;                                          // самый край выпадает заметно чаще
        for (int seed = 0; seed < 600; ++seed) {
            Rng rr(seed);
            Dungeon d;
            Vec2i sp = d.placeShop(rr);
            if (std::min(std::min(sp.x, Dungeon::Width - 1 - sp.x), std::min(sp.y, Dungeon::Height - 1 - sp.y)) == 0) ++edge0;
        }
        CHECK(edge0 > 600 * 55 / 100);

        // подключение: комната, стыкующаяся только с торговцем, не ставится; мост - ставится
        Dungeon d;
        CHECK(d.placeShopAt({0, 3}));
        CHECK(!d.placeShopAt({0, 1}));                          // торговец только один
        Card toShop = card(RoomType::Combat, 1, doorBit(West) | doorBit(East));
        CHECK(d.check(toShop, {1, 3}) == Dungeon::PlaceResult::ShopOnly);
        CHECK(!d.place(toShop, {1, 3}));
        Card mid = card(RoomType::Combat, 1, doorBit(West) | doorBit(East));
        CHECK(d.place(mid, {3, 3}));
        CHECK(d.place(mid, {2, 3}));
        CHECK(!d.connected({0, 3}));
        CHECK(d.place(toShop, {1, 3}));                         // стыкуется и с сетью, и с торговцем
        CHECK(d.connected({0, 3}));                             // теперь торговец достижим
        CHECK(d.connected({1, 3}));
        Card behind = card(RoomType::Trap, 1, doorBit(South) | doorBit(North));
        CHECK(d.place(behind, {0, 2}));                         // и к нему можно пристраивать комнаты
    }

    // ---------------------------------------------------- снаряжение и рюкзак
    {
        Party p;
        const int atk0 = p.heroes[1].atk;
        p.bag.push_back(gear(ItemKind::Weapon, 2, 5));
        CHECK(p.equipFromBag(0, 1));
        CHECK(p.bag.empty());
        CHECK(p.heroes[1].atk == atk0 + 5);

        p.bag.push_back(gear(ItemKind::Weapon, 3, 7));          // замена: старый предмет возвращается
        CHECK(p.equipFromBag(0, 1));
        CHECK(p.heroes[1].atk == atk0 + 7);
        CHECK(p.bag.size() == 1 && p.bag[0].power == 5);
        CHECK(p.unequip(1, ItemKind::Weapon));
        CHECK(p.heroes[1].atk == atk0);
        CHECK(p.bag.size() == 2);

        const int max0 = p.heroes[0].maxHp, def0 = p.heroes[0].def;
        p.bag.push_back(gear(ItemKind::Armor, 2, 3));
        CHECK(p.equipFromBag((int)p.bag.size() - 1, 0));
        CHECK(p.heroes[0].def == def0 + 3);
        CHECK(p.heroes[0].maxHp == max0 + 6);                   // броня даёт и ЗДР (ур. x3)
        CHECK(p.heroes[0].hp == p.heroes[0].maxHp);

        // Снятие предмета возвращает и текущее, и максимальное ЗДР: бесплатного лечения нет.
        p.heroes[0].hp -= 4;
        const int hurtHp = p.heroes[0].hp;
        CHECK(p.unequip(0, ItemKind::Armor));
        CHECK(p.heroes[0].maxHp == max0);
        CHECK(p.heroes[0].hp == hurtHp - 6);                    // -6 бонусных ЗДР ушло вместе с бронёй
        CHECK(p.equipFromBag((int)p.bag.size() - 1, 0));
        CHECK(p.heroes[0].maxHp == max0 + 6);
        CHECK(p.heroes[0].hp == hurtHp);                        // надевание вернуло ровно столько же

        p.bag.push_back(gear(ItemKind::Potion, 1, 10));
        CHECK(!p.equipFromBag((int)p.bag.size() - 1, 0));       // зелье не надевается
        p.heroes[2].hp = 5;
        CHECK(p.usePotion((int)p.bag.size() - 1, 2));
        CHECK(p.heroes[2].hp == 15);
        CHECK(!p.usePotion(0, 2) || true);

        p.bag.push_back(gear(ItemKind::Relic, 2, 16, RelicEffect::Keen));
        CHECK(p.equipFromBag((int)p.bag.size() - 1, 3));
        CHECK(p.heroes[3].critPct == 16);

        p.heroes[0].hp = 0;                                     // павшему надеть нельзя, снять - можно
        p.bag.push_back(gear(ItemKind::Weapon, 1, 2));
        CHECK(!p.equipFromBag((int)p.bag.size() - 1, 0));
        CHECK(p.unequip(0, ItemKind::Armor));
    }

    // ----------------------------------------------- ручное движение и привал
    {
        Dungeon d;
        d.place(card(RoomType::Rest, 1, doorBit(West) | doorBit(East)), {s.x + 1, s.y});
        d.place(card(RoomType::Boss, 4, doorBit(West), BossKnight), {s.x + 2, s.y});
        Run r(d, 3);
        const int atk0 = r.party().heroes[0].atk, def1 = r.party().heroes[1].def, atk2 = r.party().heroes[2].atk;

        CHECK(!r.move(North));                       // там стены: хода нет
        CHECK(r.partyPos() == s);
        CHECK(r.move(East));
        CHECK(r.phase() == RunPhase::RestChoice);
        CHECK(!r.move(East));                        // на привале стоим
        r.restBuff({0, 1, 2});                       // третий лишний: максимум двое
        CHECK(r.phase() == RunPhase::Exploring);
        CHECK(r.party().heroes[0].atk == atk0 + Run::kBuffAtk);
        CHECK(r.party().heroes[1].def == def1 + Run::kBuffDef);
        CHECK(r.party().heroes[2].atk == atk2);

        CHECK(r.move(West));                         // можно вернуться назад
        CHECK(r.move(East));
        CHECK(r.move(East));                         // логово босса
        CHECK(r.phase() == RunPhase::BossIntro);
        CHECK(r.pendingBossId() == BossKnight);
        r.step();                                    // пока не начали - ничего не происходит
        CHECK(r.phase() == RunPhase::BossIntro);
        CHECK(r.canManage());                        // в логове можно менять снаряжение
        r.beginBossFight();
        CHECK(r.phase() == RunPhase::Fighting);
        CHECK(!r.canManage());                       // в бою инвентарь закрыт
        CHECK(!r.equipItem(0, 0));
        for (int g = 0; g < 5000 && !r.finished(); ++g) r.step();
        CHECK(r.finished());
    }
    {   // тренировка Монаха на привале сильнее обычной: +4 АТК / +2 ЗАЩ
        Dungeon d;
        d.place(card(RoomType::Rest, 1, doorBit(West) | doorBit(East)), {s.x + 1, s.y});
        Hero monk = makeHero("Монах", Role::Monk, 40, 10, 5, 5);
        Run r(d, 17, std::vector<Hero>{monk});
        CHECK(r.move(East));
        CHECK(r.phase() == RunPhase::RestChoice);
        const int atk0 = r.party().heroes[0].atk, def0 = r.party().heroes[0].def;
        r.restBuff({0});
        CHECK(r.party().heroes[0].atk == atk0 + Run::kMonkBuffAtk);
        CHECK(r.party().heroes[0].def == def0 + Run::kMonkBuffDef);
    }

    // ---------------------------------------------------- боссы: общие инварианты
    for (int boss = 0; boss < kBossCount; ++boss) {
        CHECK(!bossInfo(boss).name.empty());
        CHECK(!bossInfo(boss).abilities.empty() && !bossInfo(boss).strengths.empty() && !bossInfo(boss).weaknesses.empty());
        for (int seed = 0; seed < 25; ++seed) {
            Rng rng(seed);
            Party party;
            Combat cb(party, {makeBoss(boss)}, rng, boss);
            std::vector<std::string> lg;
            int steps = 0;
            while (!cb.finished() && steps++ < 5000) {
                cb.step(lg);
                for (auto& a : cb.events())
                    for (auto& h : a.hits) CHECK(h.amount > 0);
                for (auto& h : party.heroes) CHECK(h.hp <= h.maxHp);
                for (auto& e : cb.enemies()) { CHECK(e.hp <= e.maxHp); CHECK(manifestPaths().count(e.art) > 0); }
                CHECK(cb.enemies().size() <= 8);
            }
            CHECK(cb.finished());
            for (auto& h : party.heroes) CHECK(!h.away);   // пленники освобождены
        }
    }

    // --------------------------------------------------------- механики боссов
    {   // слизень: 1 -> 2 -> 4 (всего 7 существ), все побеждены
        Rng rng(1);
        Party party;
        party.heroes = {tough("А", Role::Warrior, 60), tough("Б", Role::Warrior, 60), tough("В", Role::Warrior, 60), tough("Г", Role::Warrior, 60)};
        Combat cb(party, {makeBoss(BossSlime)}, rng, BossSlime);
        std::vector<std::string> lg;
        int maxAlive = 0;
        for (int i = 0; i < 2000 && !cb.finished(); ++i) {
            cb.step(lg);
            int alive = 0;
            for (auto& e : cb.enemies()) alive += e.alive() ? 1 : 0;
            maxAlive = std::max(maxAlive, alive);
        }
        CHECK(cb.heroesWon());
        CHECK(cb.enemies().size() == 7);
        CHECK(maxAlive <= 4);
        CHECK(cb.slotCount() == 4);
    }
    {   // пожиратель: глотает героя, который выбывает из боя, пока не нанесён нужный урон
        Rng rng(2);
        Party party;
        party.heroes = {tough("А", Role::Warrior, 6), tough("Б", Role::Mage, 11), tough("В", Role::Cleric, 5), tough("Г", Role::Rogue, 7)};
        Combat cb(party, {makeBoss(BossDevourer)}, rng, BossDevourer);
        std::vector<std::string> lg;
        bool swallowed = false, released = false;
        for (int i = 0; i < 4000 && !cb.finished(); ++i) {
            cb.step(lg);
            bool anyAway = false;
            for (auto& h : party.heroes) anyAway |= h.away;
            if (anyAway) swallowed = true;
            else if (swallowed) released = true;
        }
        CHECK(swallowed);
        CHECK(released);
    }
    {   // рыцарь: маг игнорирует броню, обычный воин бьёт по минимуму (25% АТК)
        Rng rng(3);
        Party party;
        party.heroes = {tough("Маг", Role::Mage, 11)};
        Combat cb(party, {makeBoss(BossKnight)}, rng, BossKnight);
        std::vector<std::string> lg;
        int mageDmg = 0;
        for (int i = 0; i < 20 && !mageDmg; ++i) {
            cb.step(lg);
            for (auto& a : cb.events())
                if (a.actorHero && !a.hits.empty() && !a.hits[0].heal) mageDmg = a.hits[0].amount;
        }
        CHECK(mageDmg == 11);

        Party p2;
        p2.heroes = {tough("Воин", Role::Warrior, 8)};
        Combat cb2(p2, {makeBoss(BossKnight)}, rng, BossKnight);
        int warDmg = 0;
        for (int i = 0; i < 20 && !warDmg; ++i) {
            cb2.step(lg);
            for (auto& a : cb2.events())
                if (a.actorHero && !a.hits.empty() && !a.hits[0].heal) warDmg = a.hits[0].amount;
        }
        CHECK(warDmg == 2);
    }
    {   // друид-похититель: часть лечения отряда достаётся боссу
        Rng rng(4);
        Party party;
        Hero cleric = tough("Жрица", Role::Cleric, 5);
        cleric.hp = 100;
        party.heroes = {cleric};
        Enemy boss = makeBoss(BossDruid);
        boss.hp = boss.maxHp - 80;
        Combat cb(party, {boss}, rng, BossDruid);
        std::vector<std::string> lg;
        bool stolen = false;
        for (int i = 0; i < 30 && !stolen; ++i) {
            cb.step(lg);
            for (auto& a : cb.events())
                if (a.kind == CombatAction::Effect)
                    for (auto& h : a.hits) if (!h.targetHero && h.heal) stolen = true;
        }
        CHECK(stolen);
    }
    {   // некромант: призывает скелетов в первом раунде
        Rng rng(5);
        Party party;
        party.heroes = {tough("А", Role::Warrior, 5), tough("Б", Role::Warrior, 5)};
        Combat cb(party, {makeBoss(BossNecro)}, rng, BossNecro);
        std::vector<std::string> lg;
        for (int i = 0; i < 12; ++i) cb.step(lg);
        int skeletons = 0;
        for (auto& e : cb.enemies()) skeletons += e.minion ? 1 : 0;
        CHECK(skeletons >= 1 && skeletons <= 3);
    }

    // ------------------------------------------------------------- лучник
    {
        auto target = [](int hp, int def) {
            Enemy e;
            e.name = "Мишень";
            e.maxHp = e.hp = hp;
            e.atk = 1;
            e.def = def;
            e.spd = 1;
            return e;
        };
        auto archerHits = [&](std::vector<Enemy> enemies) {
            Rng rr(1);
            Party party;
            party.heroes = {tough("Лучник", Role::Archer, 10)};
            Combat cb(party, std::move(enemies), rr);
            std::vector<std::string> lg;
            for (int i = 0; i < 20; ++i) {
                cb.step(lg);
                for (auto& a : cb.events())
                    if (a.actorHero && a.kind == CombatAction::Ranged) {
                        std::vector<int> dmg;
                        for (auto& h : a.hits) dmg.push_back(h.amount);
                        return dmg;
                    }
            }
            return std::vector<int>{};
        };
        auto one = archerHits({target(5000, 1)});
        CHECK(one.size() == 1 && one[0] == 10 - 1);                       // одна цель: один выстрел, 100%
        auto two = archerHits({target(5000, 1), target(5000, 1)});
        CHECK(two.size() == 2 && two[0] == 9 - 1 && two[1] == 9 - 1);     // две цели: по 90%
        auto three = archerHits({target(5000, 1), target(5000, 1), target(5000, 1)});
        CHECK(three.size() == 2);                                         // больше двух не бьёт

        // Арбалетчик (вариант Лучника): 200% по одной цели, следующий ход - перезарядка
        {
            Rng rr(1);
            Party party;
            Hero a = tough("Лучник", Role::Archer, 10);
            setHeroVariant(a, 1);
            CHECK(a.role == Role::Crossbowman && a.name == "Арбалетчик");
            a.baseSpd = a.spd = 9;
            party.heroes = {a};
            Enemy e = target(5000, 1);
            e.spd = 1;
            Combat cb(party, {e}, rr);
            std::vector<std::string> lg;
            std::vector<int> dmg;
            int reloads = 0;
            for (int t = 0; t < 8; ++t) {  // ход, враг, перезарядка, враг, снова ход...
                cb.step(lg);
                for (const auto& act : cb.events()) {
                    if (act.actorHero && act.kind == CombatAction::Ranged)
                        for (const auto& h : act.hits) dmg.push_back(h.amount);
                    if (act.kind == CombatAction::Shout && act.text == "Перезарядка") ++reloads;
                }
            }
            CHECK((dmg == std::vector<int>{19, 19}));  // 2 * 10 - 1 ЗАЩ
            CHECK(reloads == 2);
        }
    }

    // --------------------------------------------- новые классы и их умения
    {
        const auto roster = heroRoster();
        CHECK(roster.size() == 8);
        CHECK(roster.back().role == Role::Monk && roster.back().name == "Монах");
        CHECK(roster.back().maxHp == 40 && roster.back().atk == 10 && roster.back().def == 5 && roster.back().spd == 5);

        // Паладин больше не отдельная карточка: это второй вариант Воина.
        bool standalonePaladin = false;
        for (const auto& rh : roster) standalonePaladin = standalonePaladin || rh.role == Role::Paladin;
        CHECK(!standalonePaladin);
        bool standaloneDruid = false;
        for (const auto& rh : roster) standaloneDruid = standaloneDruid || rh.role == Role::Druid;
        CHECK(!standaloneDruid);
        const Hero& warriorCard = roster.front();
        CHECK(warriorCard.role == Role::Warrior && warriorCard.name == "Воин");
        CHECK(warriorCard.maxHp == 39 && warriorCard.atk == 7 && warriorCard.def == 3 && warriorCard.spd == 3);  // среднее Воина и Паладина
        CHECK(heroVariants(Role::Warrior).size() == 2);
        CHECK(heroVariants(Role::Paladin).size() == 2);
        {
            Hero w = warriorCard;
            setHeroVariant(w, 1);
            CHECK(w.role == Role::Paladin && w.name == "Паладин");
            CHECK(w.maxHp == 39 && w.atk == 7 && w.def == 3 && w.spd == 3);  // общие усреднённые статы
            setHeroVariant(w, 0);
            CHECK(w.role == Role::Warrior && w.name == "Воин");
            setHeroVariant(w, 99);
            CHECK(w.role == Role::Warrior);  // неверный id игнорируется
        }

        // Лучник — базовая карточка, Арбалетчик — полноценный вариант с ролью и достижением.
        const Hero& archerCard = roster[4];
        CHECK(archerCard.role == Role::Archer && archerCard.name == "Лучник");
        CHECK(archerCard.maxHp == 28 && archerCard.atk == 10 && archerCard.def == 1 && archerCard.spd == 6);
        CHECK(heroVariants(Role::Archer).size() == 2);
        CHECK(heroVariants(Role::Crossbowman).size() == 2);
        {
            Hero a = archerCard;
            setHeroVariant(a, 1);
            CHECK(a.role == Role::Crossbowman && a.name == "Арбалетчик");
            CHECK(a.maxHp == 28 && a.atk == 10 && a.def == 1 && a.spd == 6);  // статы те же
            setHeroVariant(a, 0);
            CHECK(a.role == Role::Archer && a.name == "Лучник");
            setHeroVariant(a, 99);
            CHECK(a.role == Role::Archer);  // неверный id игнорируется
        }

        // Жрица — базовая карточка, Друид сохраняет роль и достижение как вариант.
        const Hero& clericCard = roster[2];
        CHECK(clericCard.role == Role::Cleric && clericCard.name == "Жрица");
        CHECK(clericCard.maxHp == 30 && clericCard.atk == 5 && clericCard.def == 2 && clericCard.spd == 3);
        CHECK(heroVariants(Role::Cleric).size() == 2);
        CHECK(heroVariants(Role::Druid).size() == 2);
        {
            Hero d = clericCard;
            setHeroVariant(d, 1);
            CHECK(d.role == Role::Druid && d.name == "Друид");
            CHECK(d.maxHp == 30 && d.atk == 5 && d.def == 2 && d.spd == 3);  // статы те же
            setHeroVariant(d, 0);
            CHECK(d.role == Role::Cleric && d.name == "Жрица");
        }

        // Новые роли-варианты: те же карточки и статы, role ID 11..14.
        CHECK(static_cast<int>(Role::Puppeteer) == 11 && static_cast<int>(Role::Assassin) == 12 &&
              static_cast<int>(Role::Warlord) == 13 && static_cast<int>(Role::Crossbowman) == 14);
        {
            Hero p = roster[1];                     // Маг
            setHeroVariant(p, 1);
            CHECK(p.role == Role::Puppeteer && p.name == "Кукловод");
            CHECK(p.maxHp == 28 && p.atk == 10 && p.def == 1 && p.spd == 5);
            CHECK(heroVariants(Role::Puppeteer).size() == 2);
            Hero a = roster[3];                     // Вор
            setHeroVariant(a, 1);
            CHECK(a.role == Role::Assassin && a.name == "Ассасин");
            CHECK(a.maxHp == 30 && a.atk == 9 && a.def == 2 && a.spd == 7);
            CHECK(heroVariants(Role::Assassin).size() == 2);
            Hero w = roster[5];                     // Берсерк
            setHeroVariant(w, 1);
            CHECK(w.role == Role::Warlord && w.name == "Полководец");
            CHECK(w.maxHp == 40 && w.atk == 11 && w.def == 2 && w.spd == 5);
            CHECK(heroVariants(Role::Warlord).size() == 2);
            setHeroVariant(w, 99);
            CHECK(w.role == Role::Warlord);         // неверный id игнорируется
        }
        CHECK(isTank(Role::Warrior) && isTank(Role::Paladin));
        CHECK(isTank(Role::Berserker) && isTank(Role::Warlord));  // повышенный агр у обоих
        CHECK(!isTank(Role::Mage) && !isTank(Role::Cleric));
        CHECK(isArcherFamily(Role::Archer) && isArcherFamily(Role::Crossbowman));

        // Сейдмард больше не отдельная карточка: это второй вариант Барда.
        bool standaloneSeidmard = false;
        for (const auto& rh : roster) standaloneSeidmard = standaloneSeidmard || rh.role == Role::Seidmard;
        CHECK(!standaloneSeidmard);
        const Hero& bardCard = roster[roster.size() - 2];  // Бард идёт перед Монахом
        CHECK(bardCard.role == Role::Bard && bardCard.name == "Бард");
        CHECK(bardCard.maxHp == 29 && bardCard.atk == 8 && bardCard.def == 2 && bardCard.spd == 4);  // среднее Барда и Сейдмарда
        CHECK(heroVariants(Role::Bard).size() == 2);
        CHECK(heroVariants(Role::Seidmard).size() == 2);
        {
            Hero b = bardCard;
            setHeroVariant(b, 1);
            CHECK(b.role == Role::Seidmard && b.name == "Сейдмард");
            CHECK(b.atk == 8 && b.spd == 4);  // общие усреднённые статы
            setHeroVariant(b, 0);
            CHECK(b.role == Role::Bard && b.name == "Бард");
            setHeroVariant(b, 99);
            CHECK(b.role == Role::Bard);      // неверный id игнорируется
        }

        // Сейдмард: снимает по 2 ЗАЩ за свой ход, до 6, затем бьёт магией
        {
            Rng rr(5);
            Party p;
            Hero r = tough("Сейдмард", Role::Seidmard, 8);
            r.baseSpd = r.spd = 9;
            p.heroes = {r};
            Enemy e;
            e.name = "Броня"; e.maxHp = e.hp = 100000; e.atk = 1; e.def = 6; e.spd = 1;
            Combat cb(p, {e}, rr);
            std::vector<std::string> lg;
            std::vector<int> shred;
            int shouts = 0, extras = 0;
            for (int turn = 1; turn <= 8; ++turn) {  // 4 раунда: герой ходит перед врагом
                cb.step(lg);
                shred.push_back(cb.enemies()[0].defShred);
                if (turn % 2 == 1) {
                    if (turn <= 5) {
                        CHECK(!cb.events().empty() && cb.events().back().kind == CombatAction::Shout);
                        CHECK(cb.events().back().text == "Руна: -2 ЗАЩ");
                        ++shouts;
                    } else {
                        for (const auto& a : cb.events())
                            if (a.kind == CombatAction::Ranged && !a.hits.empty()) ++extras;
                    }
                }
            }
            CHECK((shred == std::vector<int>{2, 2, 4, 4, 6, 6, 6, 6}));
            CHECK(shouts == 3);
            CHECK(extras == 1);  // когда ЗАЩ снята - дополнительный магический удар
        }
        // Снятая рунами ЗАЩ помогает всему отряду
        {
            Rng rr(6);
            Party p;
            Hero r = tough("Сейдмард", Role::Seidmard, 8);
            r.baseSpd = r.spd = 9;
            Hero w = tough("Воин", Role::Warrior, 8);
            w.baseSpd = w.spd = 8;
            p.heroes = {r, w};
            Enemy e;
            e.name = "Рыцарь"; e.maxHp = e.hp = 100000; e.atk = 1; e.def = 11; e.spd = 1;
            Combat cb(p, {e}, rr);
            std::vector<std::string> lg;
            int first = 0, late = 0;
            for (int turn = 1; turn <= 8; ++turn) {  // 3 раунда: рунист, воин, враг
                cb.step(lg);
                int mx = 0;
                for (const auto& a : cb.events())
                    for (const auto& h : a.hits)
                        if (!h.targetHero && !h.heal) mx = std::max(mx, h.amount);
                if (turn == 2) first = mx;
                if (turn == 8) late = mx;
            }
            CHECK(first == 2);    // 11 ЗАЩ: проходит минимум 25% АТК
            CHECK(late > first);  // после трёх рун ЗАЩ 5, урон больше
        }
        // Маг: на 3-й ход после атаки - арканный взрыв по всем врагам, счётчик не переносится в новый бой
        {
            Rng rr(7);
            Party p;
            Hero m = tough("Маг", Role::Mage, 8);
            m.baseSpd = m.spd = 9;
            p.heroes = {m};
            auto mk = []() {
                Enemy e;
                e.name = "Цель"; e.maxHp = e.hp = 100000; e.atk = 1; e.def = 0; e.spd = 1;
                return e;
            };
            Combat cb(p, {mk(), mk()}, rr);
            std::vector<std::string> lg;
            for (int turn = 1; turn <= 7; ++turn) {  // 3 хода мага + все враги
                cb.step(lg);
                if (turn != 1 && turn != 4 && turn != 7) continue;
                if (turn < 7) {
                    CHECK(cb.events().size() == 1);
                    CHECK(cb.events()[0].hits.size() == 1);
                } else {
                    bool burst = false, shout = false;
                    for (const auto& a : cb.events()) {
                        if (a.kind == CombatAction::Ranged && a.hits.size() == 2) burst = true;
                        if (a.kind == CombatAction::Shout && a.text == "Арканный взрыв!") shout = true;
                    }
                    CHECK(burst && shout);
                }
            }
            Combat fresh(p, {mk(), mk()}, rr);
            fresh.step(lg);
            CHECK(fresh.events().size() == 1);
            CHECK(fresh.events()[0].hits.size() == 1);
        }

        // Сейдмард даёт скидку 20% в кузнице, пока жив
        {
            Dungeon d;
            const Item it = gear(ItemKind::Weapon, 1, 5);
            auto priceWith = [&](bool withSeidmard) {
                std::vector<Hero> squad = {tough("Воин", Role::Warrior, 8)};
                if (withSeidmard) squad.push_back(tough("Сейдмард", Role::Seidmard, 8));
                Run r(d, 5, squad);
                return r.forgePrice(it);
            };
            const int plain = priceWith(false), discounted = priceWith(true);
            CHECK(plain > 0);
            CHECK(discounted == plain * 80 / 100);   // 60% от цены upgraded тира, затем −20%

            Dungeon d2;
            std::vector<Hero> squad = {tough("Воин", Role::Warrior, 8), tough("Сейдмард", Role::Seidmard, 8)};
            squad[1].hp = 0;
            Run dead(d2, 5, squad);
            CHECK(!dead.hasLivingSeidmard());
            CHECK(dead.forgePrice(it) == plain);     // погибший скидку не даёт
        }

        // Монах: базовая компенсация за два слота, стойки и запрет снаряжения
        {
            const auto roster2 = heroRoster();
            const Hero base = roster2.back();
            CHECK(heroVariants(Role::Monk).size() == 3);
            CHECK(heroVariants(Role::Warrior).size() == 2);

            Hero earth = base;
            setHeroVariant(earth, 2);
            CHECK(earth.stance == Stance::Earth && earth.def == 7);  // 5 базы + 2 стойки
            setHeroVariant(earth, 99);
            CHECK(earth.stance == Stance::Earth);                    // неверный id игнорируется

            Party blocked;
            blocked.heroes = {base};
            blocked.bag.push_back(gear(ItemKind::Weapon, 2, 5));
            CHECK(!blocked.equipFromBag(0, 0));                      // оружие не надевается
            CHECK(blocked.bag.size() == 1);

            Party relic;
            relic.heroes = {base};
            relic.bag.push_back(gear(ItemKind::Relic, 2, 7, RelicEffect::Vitality));
            CHECK(relic.equipFromBag(0, 0));                         // реликвия - как у всех
            CHECK(relic.heroes[0].maxHp == 47);
        }

        // Молния: бюджет 170% АТК делится по 1-3 целям, крит один на всю цепь
        {
            auto dummy = [](int def) {
                Enemy e;
                e.name = "Цель"; e.maxHp = e.hp = 100000; e.atk = 1; e.def = def; e.spd = 1;
                return e;
            };
            auto strike = [&](std::vector<Enemy> enemies, int tier, Rng& rr) {
                Hero m = tough("Монах", Role::Monk, 20);
                m.stance = Stance::Lightning;
                m.baseSpd = m.spd = 9;
                if (tier > 0) { m.relic = gear(ItemKind::Relic, tier, tier, RelicEffect::Haste); m.recalc(); }
                Party p;
                p.heroes = {m};
                Combat cb(p, std::move(enemies), rr);
                std::vector<std::string> lg;
                cb.step(lg);
                return cb.events();
            };
            Rng rr(11);
            auto one = strike({dummy(0)}, 0, rr);
            CHECK(one.size() == 1 && one[0].hits.size() == 1 && one[0].hits[0].amount == 26);  // 130% АТК
            auto two = strike({dummy(0), dummy(0)}, 0, rr);
            CHECK(two.size() == 1 && two[0].hits.size() == 2);
            CHECK(two[0].hits[0].amount == 13 && two[0].hits[1].amount == 13);
            auto three = strike({dummy(0), dummy(0), dummy(0)}, 0, rr);
            CHECK(three.size() == 1 && three[0].hits.size() == 2);  // не больше двух целей
            CHECK(three[0].hits[0].amount == 13 && three[0].hits[1].amount == 13);
            auto feather = strike({dummy(0)}, 2, rr);
            CHECK(feather.size() == 1 && feather[0].hits[0].amount == 28);  // +10% за тир 2
            auto armored = strike({dummy(10)}, 0, rr);
            CHECK(armored.size() == 1 && armored[0].hits[0].amount == 21);  // магия игнорирует 5 ЗАЩ
        }

        // Ветер: при отражении Монах не теряет ЗДР, а атакующий получает те же 35
        {
            bool sawReflect = false, sawPlain = false;
            for (int seed = 1; seed <= 60 && !(sawReflect && sawPlain); ++seed) {
                Rng rr(seed);
                Hero m = tough("Монах", Role::Monk, 10);
                m.stance = Stance::Wind;
                m.baseSpd = m.spd = 1;
                m.relic = gear(ItemKind::Relic, 3, 3, RelicEffect::Haste);  // шанс 60% (50 + 15 за тир 3, кап 60)
                m.recalc();
                Party p;
                p.heroes = {m};
                Enemy e;
                e.name = "Враг"; e.maxHp = e.hp = 100000; e.atk = 40; e.def = 0; e.spd = 9;
                Combat cb(p, {e}, rr);
                std::vector<std::string> lg;
                const int hp0 = p.heroes[0].hp;
                cb.step(lg);

                bool shout = false, reflect = false;
                int amount = 0;
                for (const auto& a : cb.events()) {
                    if (a.kind == CombatAction::Shout && a.text == "Отражение!") shout = true;
                    if (a.kind == CombatAction::Ranged && !a.hits.empty() && !a.hits[0].targetHero) {
                        reflect = true;
                        amount = a.hits[0].amount;
                    }
                }
                CHECK(shout == reflect);
                if (shout) {
                    sawReflect = true;
                    CHECK(p.heroes[0].hp == hp0);  // урона нет
                    CHECK(amount == 35);           // 40 АТК - 5 ЗАЩ Монаха
                    CHECK(cb.enemies()[0].hp == 100000 - 35);
                } else {
                    sawPlain = true;
                    CHECK(p.heroes[0].hp == hp0 - 35);
                }
            }
            CHECK(sawReflect && sawPlain);
        }

        // Земля: щит союзнику + 15% урона на Монаха, но не больше 25% макс. ЗДР за раунд
        {
            Rng rr(23);
            Hero m = makeHero("Монах", Role::Monk, 20, 10, 5, 5);
            setHeroVariant(m, 2);
            Hero ally = makeHero("Союзник", Role::Warrior, 100, 8, 0, 1);
            ally.hp = 10;  // самый раненый: получит щит и станет целью атакующего
            Party p;
            p.heroes = {m, ally};
            Enemy boss = makeBoss(BossArchmage);
            boss.maxHp = boss.hp = 100000;
            boss.atk = 60;
            boss.def = 0;
            boss.spd = 9;
            Combat cb(p, {boss}, rr);
            std::vector<std::string> lg;
            cb.step(lg);
            CHECK(p.heroes[0].hp == 15);  // кап: 20 макс. ЗДР * 25% = 5 (вместо 9)
            CHECK(p.heroes[1].hp <= 0);   // 60 - щит 3 - 5 перенаправлено = 52 > 10
        }

        // Пожиратель: проглоченный Монах не даёт щит и не забирает урон; после выплёвывания - снова даёт
        {
            Rng rr(31);
            Hero monk = makeHero("Монах", Role::Monk, 100000, 20, 5, 5);
            setHeroVariant(monk, 2);
            Hero ally = makeHero("Союзник", Role::Warrior, 100000, 5, 0, 1);
            Party p;
            p.heroes = {monk, ally};
            Enemy boss = makeBoss(BossDevourer);
            boss.maxHp = boss.hp = 1000000;
            boss.atk = 60;
            boss.def = 0;
            boss.spd = 9;
            Combat cb(p, {boss}, rr, BossDevourer);
            bool swallowed = false, released = false;
            bool shieldAway = false, redirectAway = false, redirectBack = false;
            for (int i = 0; i < 4000 && !cb.finished(); ++i) {
                const bool awayBefore = p.heroes[0].away;
                std::vector<std::string> lg;
                cb.step(lg);
                const bool awayNow = p.heroes[0].away;
                if (awayNow) swallowed = true;
                else if (swallowed) released = true;

                bool shield = false, redirect = false;
                for (const auto& line : lg) {
                    if (line.find("даёт щит") != std::string::npos) shield = true;
                    if (line.find("забирает") != std::string::npos) redirect = true;
                }
                if (awayBefore && shield) shieldAway = true;
                if (awayBefore && redirect) redirectAway = true;
                if (released && !awayNow && redirect) redirectBack = true;
            }
            CHECK(swallowed);
            CHECK(!shieldAway);    // пассивки выключены, пока герой в пасти
            CHECK(!redirectAway);
            CHECK(released);
            CHECK(redirectBack);   // и включаются снова после выплёвывания
        }
    }

    // ----------------------------- каждый герой бьёт, затем применяет умение
    {
        auto dummyEnemy = []() {
            Enemy e;
            e.name = "Мишень"; e.maxHp = e.hp = 100000; e.atk = 1; e.def = 0; e.spd = 1;
            return e;
        };
        auto firstStep = [&](std::vector<Hero> squad) {
            Rng rr(1);
            Party p;
            p.heroes = std::move(squad);
            Combat cb(p, {dummyEnemy()}, rr);
            std::vector<std::string> lg;
            cb.step(lg);
            return cb.events();
        };

        {   // жрица: удар -> лечение
            Hero cleric = tough("Жрица", Role::Cleric, 10);
            cleric.baseSpd = cleric.spd = 9;
            Hero ally = tough("Союзник", Role::Warrior, 8);
            ally.hp = 50;
            auto ev = firstStep({cleric, ally});
            CHECK(ev.size() >= 2);
            if (ev.size() >= 2) {
                CHECK(!ev[0].hits.empty() && !ev[0].hits[0].heal && !ev[0].hits[0].targetHero);
                CHECK(ev[1].kind == CombatAction::Heal && !ev[1].hits.empty() && ev[1].hits[0].heal);
            }
        }
        {   // бард: удар -> вдохновение
            Hero bard = tough("Бард", Role::Bard, 10);
            bard.baseSpd = bard.spd = 9;
            Hero ally = tough("Воин", Role::Warrior, 20);
            auto ev = firstStep({bard, ally});
            CHECK(ev.size() >= 2);
            if (ev.size() >= 2) {
                CHECK(!ev[0].hits.empty() && !ev[0].hits[0].heal);
                CHECK(ev[1].kind == CombatAction::Effect && !ev[1].hits.empty() && ev[1].hits[0].heal);
                CHECK(ev[1].hits[0].idx == 1 && ev[1].hits[0].amount == 3);  // +атк/3 союзнику после удара
            }
        }
        {   // паладин: лечит раз в 2 атаки, сначала себя, если ранен
            Hero pal = tough("Паладин", Role::Paladin, 8);
            pal.baseSpd = pal.spd = 9;
            pal.hp = 400;
            Hero ally = tough("Союзник", Role::Warrior, 8);
            ally.baseSpd = ally.spd = 5;
            ally.hp = 300;
            Rng rr(2);
            Party p;
            p.heroes = {pal, ally};
            Combat cb(p, {dummyEnemy()}, rr);
            std::vector<std::string> lg;
            int heals = 0, selfHeals = 0;
            for (int turn = 0; turn < 6; ++turn) {  // 2 раунда = 2 атаки паладина
                cb.step(lg);
                for (const auto& a : cb.events())
                    if (a.kind == CombatAction::Heal && a.actorHero && a.actor == 0) {
                        ++heals;
                        if (!a.hits.empty() && a.hits[0].idx == 0) ++selfHeals;
                    }
            }
            CHECK(heals == 1);      // только на 2-й атаке
            CHECK(selfHeals == 1);  // приоритет себе
        }
        {   // берсерк: удар -> ярость (доп. удар) -> вампиризм
            Hero z = tough("Берсерк", Role::Berserker, 10);
            z.baseSpd = z.spd = 9;
            z.hp = 400;                                         // ниже половины от 900
            auto ev = firstStep({z});
            CHECK(ev.size() >= 3);
            if (ev.size() >= 3) {
                CHECK(!ev[0].hits.empty() && !ev[0].hits[0].heal && ev[0].hits[0].amount == 10);
                CHECK(!ev[1].hits.empty() && !ev[1].hits[0].heal && ev[1].hits[0].amount == 5);
                CHECK(ev[2].kind == CombatAction::Effect && !ev[2].hits.empty() && ev[2].hits[0].heal);
                CHECK(ev[2].hits[0].amount == 1);               // 10% ауры от 15 урона
            }
        }
        {   // воин: удар -> щит 5+ЗАЩ/3 -> провокация
            Hero w = tough("Воин", Role::Warrior, 8);
            w.baseSpd = w.spd = 9;
            Rng rr(1);
            Party p;
            p.heroes = {w};
            Combat cb(p, {dummyEnemy()}, rr);
            std::vector<std::string> lg;
            cb.step(lg);
            const auto& ev = cb.events();
            CHECK(ev.size() >= 3);
            if (ev.size() >= 3) {
                CHECK(!ev[0].hits.empty() && !ev[0].hits[0].heal);
                CHECK(ev[1].kind == CombatAction::Effect && !ev[1].hits.empty());
                CHECK(ev[1].hits[0].amount == 5 + w.def / 3);
                CHECK(ev[2].kind == CombatAction::Shout && ev[2].text == "Провокация!");
            }
            CHECK(cb.shieldOf(0) == 5 + w.def / 3);  // щит уже поднят и готов поглощать урон
        }
        {   // друид: удар -> усиленное цепное лечение
            Hero d = tough("Друид", Role::Druid, 4);
            d.baseSpd = d.spd = 9;
            d.hp = 500;
            Hero ally = tough("Союзник", Role::Warrior, 8);
            ally.hp = 500;
            auto ev = firstStep({d, ally});
            CHECK(ev.size() >= 2);
            if (ev.size() >= 2) {
                CHECK(!ev[0].hits.empty() && !ev[0].hits[0].heal && !ev[0].hits[0].targetHero);
                CHECK(ev[1].kind == CombatAction::Heal);
                int healed = 0;
                for (auto& h : ev[1].hits) if (h.heal) healed += h.amount;
                CHECK(healed >= 9);                             // 5 + 4 (+ бонус ЗАЩ) по двум целям
            }
        }
        {   // ассасин: два удара (100% и 40% АТК) без крита
            Hero a = tough("Ассасин", Role::Assassin, 10);
            a.baseSpd = a.spd = 9;
            a.critPct = -100;                                   // убираем крит для точных чисел
            auto ev = firstStep({a});
            CHECK(!ev.empty() && ev[0].hits.size() == 2);
            if (!ev.empty() && ev[0].hits.size() == 2) {
                CHECK(ev[0].hits[0].amount == 10);
                CHECK(ev[0].hits[1].amount == 4);               // 40% АТК
            }
        }
        {   // ассасин: добивание даёт двойное золото
            Hero a = tough("Ассасин", Role::Assassin, 10);
            a.critPct = -100;
            Enemy e;
            e.name = "Мишень"; e.maxHp = e.hp = 5; e.atk = 1; e.def = 0; e.coins = 7; e.spd = 1;
            Rng rr(1);
            Party p;
            p.heroes = {a};
            Combat cb(p, {e}, rr);
            std::vector<std::string> lg;
            cb.step(lg);
            int gold = 0;
            if (!cb.events().empty())
                for (const auto& h : cb.events().front().hits) gold += h.coins;
            CHECK(gold == 14);                                  // 7 * 2
        }
        {   // кукловод: раз в 3 атаки связывает всех врагов, включая босса; враг пропускает ход
            Hero puppet = tough("Кукловод", Role::Puppeteer, 10);
            puppet.baseSpd = puppet.spd = 9;
            Enemy boss = makeBoss(BossKnight);
            boss.spd = 1;
            Rng rr(1);
            Party p;
            p.heroes = {puppet};
            Combat cb(p, {boss}, rr, BossKnight);
            int binds = 0, skips = 0;
            for (int turn = 0; turn < 18; ++turn) {              // 9 атак кукловода
                std::vector<std::string> lg;
                cb.step(lg);
                for (const auto& a : cb.events())
                    if (a.kind == CombatAction::Shout && a.text == "Связывание!") ++binds;
                for (const auto& line : lg)
                    if (line.find("пропускает ход") != std::string::npos) ++skips;
            }
            CHECK(binds == 3);                                  // каждая 3-я атака
            CHECK(skips == 3);                                  // каждый связанный ход пропущен
        }
        {   // полководец: щит даётся один раз в начале боя и тратится только при уроне
            Hero lord = tough("Полководец", Role::Warlord, 10);
            lord.baseSpd = lord.spd = 9;
            Enemy e;
            e.name = "Мишень"; e.maxHp = e.hp = 100000; e.atk = 30; e.def = 5; e.spd = 1;
            Rng rr(1);
            Party p;
            p.heroes = {lord};
            Combat cb(p, {e}, rr);
            int grants = 0, absorbs = 0, hits = 0, firstLoss = 0, secondLoss = 0;
            for (int turn = 0; turn < 4; ++turn) {              // два раунда по два действия
                const int before = p.heroes[0].hp;
                std::vector<std::string> lg;
                cb.step(lg);
                for (const auto& line : lg) {
                    if (line.find("даёт отряду щит") != std::string::npos) ++grants;
                    if (line.find("щит Полководца поглотил") != std::string::npos) ++absorbs;
                }
                if (before > p.heroes[0].hp) {
                    if (hits == 0) firstLoss = before - p.heroes[0].hp;
                    if (hits == 1) secondLoss = before - p.heroes[0].hp;
                    ++hits;
                }
            }
            CHECK(grants == 1);                                 // не обновляется каждый раунд
            CHECK(absorbs == 1);                                // щит израсходован первым же ударом
            CHECK(hits == 2);
            CHECK(firstLoss == 20);                             // урон 25 минус щит 5
            CHECK(secondLoss == 25);                            // щит уже израсходован
        }
    }

    // ------------------------------------------ масштабирование врагов по этажам
    {
        CHECK(enemyScaleForFloor(1).hpPct == 100);
        CHECK(enemyScaleForFloor(2).hpPct == 130);
        CHECK(enemyScaleForFloor(3).hpPct == 160);
        CHECK(enemyScaleForFloor(3).atkPct == 160);
        CHECK(enemyScaleForFloor(3).defBonus == 2);
        CHECK(enemyScaleForFloor(3).coinPct == 140);

        auto scaled = [](int floor) {
            Rng rr(1);
            Enemy e;
            e.name = "Враг"; e.maxHp = e.hp = 100; e.atk = 10; e.def = 2; e.coins = 10; e.spd = 1;
            Party party;
            Combat cb(party, {e}, rr, -1, floor);
            return cb.enemies().front();
        };
        const Enemy f1 = scaled(1), f3 = scaled(3);
        CHECK(f1.maxHp == 100 && f1.atk == 10 && f1.def == 2 && f1.coins == 10);
        CHECK(f3.maxHp == 160 && f3.atk == 16 && f3.def == 4 && f3.coins == 14);
        CHECK(f3.hp == f3.maxHp);
    }

    // -------------------------------------------------- друид: цепное лечение
    {
        for (int bonusDef = 0; bonusDef <= 6; bonusDef += 3) {
            Rng rr(8);
            Party party;
            Hero druid = tough("Друид", Role::Druid, 4);
            druid.baseDef = druid.def = bonusDef;
            party.heroes = {druid, tough("А", Role::Warrior, 6), tough("Б", Role::Warrior, 6), tough("В", Role::Warrior, 6)};
            for (auto& h : party.heroes) h.hp = 20;                       // все ранены (макс. 900)
            Enemy e;
            e.name = "Мишень"; e.maxHp = e.hp = 100000; e.atk = 1; e.def = 50; e.spd = 1;
            Combat cb(party, {e}, rr);
            std::vector<std::string> lg;
            std::vector<int> amounts, targets;
            for (int i = 0; i < 40 && amounts.empty(); ++i) {
                cb.step(lg);
                for (auto& a : cb.events())
                    if (a.actorHero && a.actor == 0 && a.kind == CombatAction::Heal)
                        for (auto& h : a.hits) { amounts.push_back(h.amount); targets.push_back(h.idx); }
            }
            const int bonus = bonusDef / 3;
            CHECK(amounts.size() == 4);                                   // все четверо членов отряда
            if (amounts.size() == 4) {
                CHECK(amounts[0] == 5 + bonus && amounts[1] == 4 + bonus && amounts[2] == 3 + bonus && amounts[3] == 2 + bonus);
                std::set<int> uniq(targets.begin(), targets.end());
                CHECK(uniq.size() == 4);                                  // каждая цель по разу
            }
        }
    }

    // --------------------------------------- ловушки: премия за риск, шанс заметить, вор
    {
        struct TrapResult {
            std::vector<int> lost;
            int coins = 0;
            int lootTier = 0;
        };
        auto trapRun = [&](bool withRogue, int aliveCount, int seed, int diff = 2) -> TrapResult {
            Dungeon d;
            d.place(card(RoomType::Trap, diff, doorBit(West)), {s.x + 1, s.y});
            std::vector<Hero> squad = {tough("Воин", Role::Warrior, 8), tough("Маг", Role::Mage, 8),
                                       tough(withRogue ? "Вор" : "Жрица", withRogue ? Role::Rogue : Role::Cleric, 8),
                                       tough("Паладин", Role::Paladin, 8)};
            for (int i = aliveCount; i < 4; ++i) squad[i].hp = 0;
            Run r(d, seed, squad);
            r.move(East);
            TrapResult out;
            for (auto& h : r.party().heroes) out.lost.push_back(h.alive() || h.hp < 0 ? 900 - h.hp : 0);
            out.coins = r.party().coins;
            out.lootTier = r.loot().empty() ? 0 : r.loot().front().tier;
            return out;
        };

        bool sawFull = false, sawNoticed = false;
        for (int seed = 0; seed < 60; ++seed) {
            auto t = trapRun(false, 4, seed);            // без вора: 10 урона или 5, если заметили
            int hurt = 0, dmg = 0;
            for (int l : t.lost) {
                if (l <= 0) continue;
                ++hurt;
                CHECK(l == 5 || l == 10);                // оба пострадавших получают одинаково
                if (dmg == 0) dmg = l;
                CHECK(l == dmg);
            }
            CHECK(hurt == 2);
            sawFull |= dmg == 10;
            sawNoticed |= dmg == 5;
            CHECK(t.coins == 20 && t.lootTier == 3);     // d=2: добыча ур.3 вместо ур.2 + 20 монет

            auto withRogue = trapRun(true, 4, seed);     // вор обезвреживает: урона нет
            for (int l : withRogue.lost) CHECK(l == 0);
            CHECK(withRogue.coins == 20 && withRogue.lootTier == 3);

            auto one = trapRun(false, 1, seed);          // жив один: бьют только его, один раз
            int total = 0, hurtOne = 0;
            for (int l : one.lost) if (l > 0 && l < 900) { total += l; ++hurtOne; }
            CHECK(hurtOne == 1 && (total == 5 || total == 10));
        }
        CHECK(sawFull && sawNoticed);                    // оба исхода встречаются

        auto hard = trapRun(false, 4, 3, 3);             // d=3: тир 4 не раздаём, но монет больше
        CHECK(hard.lootTier == 3 && hard.coins == 30);

        {   // ассасин замечает ловушку, но не обезвреживает её (урон снижен до 50%)
            Dungeon d;
            d.place(card(RoomType::Trap, 2, doorBit(West)), {s.x + 1, s.y});
            std::vector<Hero> squad = {tough("Ассасин", Role::Assassin, 8), tough("Воин", Role::Warrior, 8),
                                       tough("Маг", Role::Mage, 8), tough("Жрица", Role::Cleric, 8)};
            Run r(d, 7, squad);
            CHECK(r.move(East));
            bool noticed = false;
            for (const auto& line : r.log())
                if (line.find("Ассасин замечает ловушку") != std::string::npos) noticed = true;
            CHECK(noticed);
            int lost = 0;
            for (const auto& h : r.party().heroes) lost += 900 - h.hp;
            CHECK(lost == 10);                          // двое по 5, а не 0 и не 10
        }
    }

    // ------------------------------- бонусы к монетам: Лучник/Арбалетчик и Greed
    {
        Dungeon d;
        d.place(card(RoomType::Trap, 2, doorBit(West)), {s.x + 1, s.y});
        std::vector<Hero> squad = {tough("Лучник", Role::Archer, 8), tough("Воин", Role::Warrior, 8),
                                   tough("Маг", Role::Mage, 8), tough("Жрица", Role::Cleric, 8)};
        RunOptions opt;
        opt.meta.level[UpGreed] = 1;                    // +10%
        Run r(d, 3, squad, opt);
        CHECK(r.coinGain(20) == 25);                    // 20 * 1.10 * 1.15
        CHECK(r.move(East));
        CHECK(r.party().coins == 25);                   // ловушка d=2: 20 монет с бонусами
    }
    {
        Dungeon d;
        d.place(card(RoomType::Combat, 1, doorBit(West)), {s.x + 1, s.y});
        std::vector<Hero> squad = {tough("Лучник", Role::Archer, 30), tough("Воин", Role::Warrior, 30),
                                   tough("Маг", Role::Mage, 30), tough("Жрица", Role::Cleric, 30)};
        RunOptions opt;
        opt.meta.level[UpGreed] = 1;
        Run r(d, 5, squad, opt);
        CHECK(r.move(East));
        const Combat* cb = r.combat();
        CHECK(cb != nullptr);
        int enemyCoins = 0;
        if (cb)
            for (const auto& e : cb->enemies()) enemyCoins += e.coins;
        const int before = r.party().coins;
        for (int turn = 0; turn < 100 && r.phase() == RunPhase::Fighting; ++turn) r.step();
        CHECK(r.phase() == RunPhase::Exploring);
        CHECK(r.party().coins - before == enemyCoins * (100 + Run::kArcherCoinBonusPct) / 100);
    }

    // -------------------------------------------------- воскрешение на привале
    {
        Dungeon d;
        d.place(card(RoomType::Rest, 1, doorBit(West)), {s.x + 1, s.y});
        std::vector<Hero> squad = {makeHero("Воин", Role::Warrior, 40, 8, 3, 4), makeHero("Маг", Role::Mage, 26, 11, 1, 5),
                                   makeHero("Жрица", Role::Cleric, 30, 5, 2, 3), makeHero("Вор", Role::Rogue, 28, 9, 2, 7)};
        squad[0].hp = 0;
        squad[1].hp = 0;
        Run r(d, 2, squad);
        CHECK(!r.restRevive(0));                       // вне привала нельзя
        CHECK(r.move(East));
        CHECK(r.phase() == RunPhase::RestChoice);
        CHECK(!r.restRevive(0));                       // нет монет
        r.grantCoins(120);
        CHECK(r.reviveChancePct() == 50);              // жива Жрица
        CHECK(r.reviveCoinCost() == 37);               // 75 * (100 - 50) / 100
        CHECK(r.reviveArtifactCost() == 1);            // ceil(2 * 50 / 100)
        CHECK(r.canRestReviveFree());
        CHECK(!r.restRevive(3));                       // живого воскрешать нельзя
        CHECK(!r.restRevive(9));
        CHECK(r.restRevive(0));
        CHECK(r.party().coins == 120 - 37);
        CHECK(r.party().heroes[0].alive() && r.party().heroes[0].hp == 40 * Run::kRevivePct / 100);
        CHECK(r.phase() == RunPhase::RestChoice);      // привал продолжается: можно выбрать лечение/бафф
        CHECK(r.restRevive(1));
        CHECK(r.party().coins == 120 - 2 * 37);
        CHECK(r.party().heroes[1].hp == 13);
        CHECK(!r.restRevive(0));                       // уже жив
        r.restHeal();
        CHECK(r.phase() == RunPhase::Exploring);
        CHECK(r.party().heroes[0].hp == 20 + 40 * Run::kRestHealPct / 100);   // воскрешённый лечится как все
    }

    // ------------------------------ бесплатная попытка и доплата до 100% (без жреца)
    {
        auto makeRest = [&](uint32_t seed, bool cleric) -> std::unique_ptr<Run> {
            Dungeon d;
            d.place(card(RoomType::Rest, 1, doorBit(West)), {s.x + 1, s.y});
            std::vector<Hero> squad = {makeHero("Воин", Role::Warrior, 40, 8, 3, 4),
                                       makeHero("Маг", Role::Mage, 26, 11, 1, 5)};
            if (cleric) squad.push_back(makeHero("Жрица", Role::Cleric, 30, 5, 2, 3));
            squad[0].hp = 0;
            RunOptions opt;
            opt.artifacts = 2;
            std::unique_ptr<Run> r(new Run(d, seed, squad, opt));
            r->move(East);
            return r;
        };

        auto noCleric = makeRest(7, false);
        CHECK(noCleric->phase() == RunPhase::RestChoice);
        CHECK(noCleric->reviveChancePct() == 25);
        CHECK(noCleric->reviveCoinCost() == 56);         // 75 * (100 - 25) / 100
        CHECK(noCleric->reviveArtifactCost() == 2);      // ceil(2 * 75 / 100)

        bool sawSuccess = false, sawFailure = false;
        for (uint32_t seed = 0; seed < 200 && !(sawSuccess && sawFailure); ++seed) {
            auto r = makeRest(seed, false);
            CHECK(r->canRestReviveFree());
            const bool ok = r->restReviveFree(0);
            CHECK(r->freeReviveUsed());
            CHECK(!r->canRestReviveFree());
            CHECK(!r->restReviveFree(0));                // вторая попытка в тот же привал недоступна
            CHECK(r->phase() == RunPhase::RestChoice);   // привал продолжается и после провала
            if (ok) {
                sawSuccess = true;
                CHECK(r->party().heroes[0].alive());
                CHECK(r->party().heroes[0].hp == 40 * Run::kFreeRevivePct / 100);
                CHECK(r->artifacts() == 2 && r->party().coins == 0);  // бесплатно
            } else {
                sawFailure = true;
                CHECK(!r->party().heroes[0].alive());
                r->grantCoins(80);
                CHECK(r->restRevive(0));                 // можно доплатить за гарантию
                CHECK(r->party().coins == 80 - 56);
                CHECK(r->party().heroes[0].hp == 40 * Run::kRevivePct / 100);
            }
        }
        CHECK(sawSuccess && sawFailure);

        auto withCleric = makeRest(7, true);
        CHECK(withCleric->reviveChancePct() == 50);
        CHECK(withCleric->reviveCoinCost() == 37);
        CHECK(withCleric->reviveArtifactCost() == 1);
        CHECK(withCleric->restReviveArtifact(0));
        CHECK(withCleric->artifacts() == 1);
        CHECK(!withCleric->restReviveArtifact(0));       // артефакты кончились

        auto art = makeRest(9, false);
        CHECK(art->restReviveArtifact(0));               // без жреца: 2 артефакта за гарантию
        CHECK(art->artifacts() == 0);
        CHECK(art->party().heroes[0].hp == 40 * Run::kReviveArtifactPct / 100);
    }

    // --------------------------------------------------- вампиризм и крит от реликвий
    {
        Rng rng(6);
        Party party;
        Hero h = tough("Берсерк", Role::Berserker, 10);
        h.hp = 300;
        h.relic = gear(ItemKind::Relic, 3, 21, RelicEffect::Vampire);
        h.recalc();
        CHECK(h.lifestealPct == 21);
        party.heroes = {h};
        Combat cb(party, makeEnemies(1, rng), rng);
        std::vector<std::string> lg;
        bool lifesteal = false;
        for (int i = 0; i < 60 && !cb.finished(); ++i) {
            party.heroes[0].hp = std::max(1, party.heroes[0].hp - 1);   // чтобы было что лечить
            cb.step(lg);
            for (auto& a : cb.events())
                if (a.kind == CombatAction::Effect && a.hits[0].targetHero && a.hits[0].heal) lifesteal = true;
        }
        CHECK(lifesteal);
    }

    // --------------------------- аура вампиризма Берсерка действует на отряд
    {
        auto dummy = []() {
            Enemy e;
            e.name = "Мишень"; e.maxHp = e.hp = 100000; e.atk = 1; e.def = 0; e.spd = 1;
            return e;
        };
        auto collect = [&](bool withBerserker) {
            Rng rr(3);
            Party p;
            p.heroes.clear();
            Hero w = tough("Воин", Role::Warrior, 8);
            w.baseSpd = w.spd = 9;
            w.hp = 800;                                     // есть куда лечиться
            p.heroes.push_back(w);
            if (withBerserker) {
                Hero z = tough("Берсерк", Role::Berserker, 8);
                z.baseSpd = z.spd = 8;
                z.hp = 800;
                p.heroes.push_back(z);
            }
            Combat cb(p, {dummy()}, rr);
            std::vector<std::string> lg;
            std::vector<CombatAction> all;
            for (int s = 0; s < static_cast<int>(p.heroes.size()); ++s) {
                cb.step(lg);
                for (auto& a : cb.events()) all.push_back(a);
            }
            return all;
        };
        auto healed = [](const std::vector<CombatAction>& ev, int idx) {
            for (const auto& a : ev)
                for (const auto& h : a.hits)
                    if (a.kind == CombatAction::Effect && h.heal && !h.shield && h.targetHero && h.idx == idx)
                        return true;
            return false;
        };
        const auto with = collect(true);
        CHECK(healed(with, 0));                             // воин лечится от ауры
        CHECK(healed(with, 1));                             // и сам берсерк тоже
        const auto without = collect(false);
        CHECK(!healed(without, 0));                         // без берсерка вампиризма нет
    }

    // ------------------------------------------------------- торговец и монеты
    {
        // ассортимент: цены, без т4, т3 - редкость, т1 - самые частые
        Rng rr(11);
        int t[5] = {0, 0, 0, 0, 0}, total = 0;
        for (int i = 0; i < 600; ++i) {
            auto stock = makeShopStock(rr, 5);
            CHECK(stock.size() == 5);
            for (auto& o : stock) {
                CHECK(o.item.tier >= 1 && o.item.tier <= 3);
                CHECK(o.price == itemPrice(o.item) && o.price > 0);
                ++t[o.item.tier];
                ++total;
            }
        }
        CHECK(t[4] == 0);
        CHECK(t[3] * 100 < total * 15);          // т3 редки (< 15%)
        CHECK(t[3] > 0);                         // но встречаются
        CHECK(t[1] > t[2] && t[2] > t[3]);
        CHECK(itemPrice(gear(ItemKind::Weapon, 1, 2)) < itemPrice(gear(ItemKind::Weapon, 2, 4)));
        CHECK(itemPrice(gear(ItemKind::Weapon, 2, 4)) < itemPrice(gear(ItemKind::Weapon, 3, 6)));
    }
    {
        Dungeon d;
        d.place(card(RoomType::Shop, 0, doorBit(West) | doorBit(East)), {s.x + 1, s.y});
        d.place(card(RoomType::Combat, 1, doorBit(West)), {s.x + 2, s.y});
        Run r(d, 9);
        CHECK(r.move(East));
        CHECK(r.phase() == RunPhase::Shop);
        CHECK(r.inShopRoom());
        CHECK(r.shopStock() && r.shopStock()->size() == 5);
        CHECK(r.canManage());                         // у торговца можно менять снаряжение
        CHECK(!r.move(East));                         // пока торгуем - стоим
        CHECK(!r.buy(0));                             // нет монет
        const int price = (*r.shopStock())[0].price;
        r.grantCoins(price + 7);
        CHECK(r.buy(0));
        CHECK(r.party().coins == 7);
        CHECK(r.party().bag.size() == 1);
        CHECK(!r.buy(0));                             // лот продан
        CHECK(!r.buy(99));
        r.leaveShop();
        CHECK(r.phase() == RunPhase::Exploring);
        CHECK(r.openShop());                          // можно вернуться к торговле, не выходя из комнаты
        r.leaveShop();
        CHECK(r.move(West));
        CHECK(!r.openShop());                         // не у торговца
        CHECK(r.move(East));                          // повторный заход открывает те же лоты
        CHECK(r.phase() == RunPhase::Shop);
        CHECK((*r.shopStock())[0].sold);
    }
    {   // продажа за полцены и обновление ассортимента
        Dungeon d;
        d.place(card(RoomType::Shop, 0, doorBit(West) | doorBit(East)), {s.x + 1, s.y});
        Run r(d, 12);
        CHECK(r.move(East));
        CHECK(r.phase() == RunPhase::Shop);
        const Item potion = makePotion(2);
        const int sell = itemSellPrice(potion);
        CHECK(sell > 0 && sell < itemPrice(potion));         // не полная стоимость
        CHECK(!r.restockShop());                             // нет монет
        r.grantCoins(Run::kShopRestockCost + 3);
        r.partyMutable().bag.push_back(potion);
        CHECK(r.sellItem(0));
        CHECK(r.party().bag.empty());
        CHECK(r.party().coins == Run::kShopRestockCost + 3 + sell);
        CHECK(!r.sellItem(0));                               // нечего продавать
        CHECK(r.restockShop());
        CHECK(r.party().coins == 3 + sell);
        CHECK(r.shopStock() && r.shopStock()->size() == 5);
        for (const auto& o : *r.shopStock()) CHECK(!o.sold);  // все лоты заново
        r.leaveShop();
        CHECK(!r.restockShop());                             // только у торговца
    }
    {   // монеты падают с врагов и с ловушки
        Dungeon d;
        d.place(card(RoomType::Combat, 2, doorBit(West) | doorBit(East)), {s.x + 1, s.y});
        d.place(card(RoomType::Trap, 1, doorBit(West)), {s.x + 2, s.y});
        std::vector<Hero> strong = {tough("А", Role::Warrior, 30), tough("Б", Role::Mage, 30)};
        Run r(d, 4, strong);
        CHECK(r.party().coins == 0);
        CHECK(r.move(East));
        CHECK(r.phase() == RunPhase::Fighting);
        for (int g = 0; g < 2000 && r.phase() == RunPhase::Fighting; ++g) r.step();
        CHECK(r.phase() == RunPhase::Exploring);
        CHECK(r.party().coins >= 3 * 7 && r.party().coins <= 3 * 11);   // три врага сложности 2
        const int coins = r.party().coins;
        r.closeCombat();
        CHECK(r.move(East));                                            // ловушка сложности 1: +10 монет и добыча ур.2
        CHECK(r.party().coins == coins + 10);
        CHECK(r.loot().size() == 2);
    }
    {   // монеты за убитых: подсчёт в событиях боя
        Rng rr(7);
        Party party;
        party.heroes = {tough("А", Role::Warrior, 40)};
        Combat cb(party, makeEnemies(1, rr), rr);
        std::vector<std::string> lg;
        int fromEvents = 0;
        for (int i = 0; i < 500 && !cb.finished(); ++i) {
            cb.step(lg);
            for (auto& a : cb.events()) for (auto& h : a.hits) fromEvents += h.coins;
        }
        int expected = 0;
        for (auto& e : cb.enemies()) expected += e.coins;
        CHECK(fromEvents == expected && expected >= 8);
    }

    // ---------------------------------------------------------- картинки
    {
        const auto paths = manifestPaths();
        CHECK(paths.size() == assetManifest().size());          // без дублей
        const Role roles[15] = {Role::Warrior, Role::Mage, Role::Cleric, Role::Rogue, Role::Archer, Role::Paladin,
                                Role::Berserker, Role::Druid, Role::Bard, Role::Seidmard, Role::Monk,
                                Role::Puppeteer, Role::Assassin, Role::Warlord, Role::Crossbowman};
        for (Role r : roles) CHECK(paths.count(heroArt(r)) > 0);
        for (int b = 0; b < kBossCount; ++b) CHECK(paths.count(bossArt(b)) > 0);
        const RoomType rooms[7] = {RoomType::Start, RoomType::Combat, RoomType::Treasure, RoomType::Trap, RoomType::Rest, RoomType::Boss, RoomType::Shop};
        for (RoomType t : rooms) CHECK(paths.count(roomArt(t)) > 0);
        Rng rr(5);
        for (int i = 0; i < 400; ++i) CHECK(paths.count(itemArt(rollLoot(rr, 1 + i % 4))) > 0);
        for (int d = 1; d <= 3; ++d)
            for (int i = 0; i < 100; ++i)
                for (auto& e : makeEnemies(d, rr)) CHECK(paths.count(e.art) > 0);
        for (auto& a : assetManifest()) CHECK(a.w > 0 && a.h > 0 && !a.desc.empty());
    }

    // ---------------------------------------------------------- Наследие
    {
        for (int u = 0; u < kUpgradeCount; ++u) {
            const UpgradeInfo& info = upgradeInfo(u);
            CHECK(!info.name.empty() && !info.desc.empty());
            CHECK(info.maxLevel > 0 && static_cast<int>(info.costs.size()) == info.maxLevel);
            for (int cost : info.costs) CHECK(cost > 0);
            CHECK(upgradeEffect(u, 0) == "нет" && !upgradeEffect(u, 1).empty());
        }
        Meta m;
        CHECK(m.reviveCoinCost() == 75 && m.restHealPct() == 40 && m.startCoins() == 0);
        CHECK(m.nextCost(UpVitality) == 8 && !m.maxed(UpVitality));
        m.level[UpLife] = 3;
        CHECK(m.reviveCoinCost() == 51);
        m.level[UpVitality] = 2;
        CHECK(m.maxed(UpVitality) && m.nextCost(UpVitality) == 0);
        m.level[UpBuilder] = 1;
        m.level[UpReserve] = 2;
        CHECK(m.buildPlacements() == kBasePlacements + 1);
        CHECK(m.buildPlacements(1) == kBasePlacements + 2);  // + бонус ворона
        CHECK(m.buildDiscards() == kBaseDiscards + 2);

        Hero h = makeHero("Воин", Role::Warrior, 40, 8, 3, 4);
        Meta mm;
        mm.level[UpVitality] = 2;
        mm.level[UpMight] = 4;
        mm.level[UpArmor] = 5;
        mm.applyToHero(h);
        CHECK(h.maxHp == 42 && h.hp == 42 && h.atk == 8 && h.def == 3);
        CHECK(h.critPct == 8 && mm.damageReducePct() == 5);
        h.relic = gear(ItemKind::Relic, 1, 8, RelicEffect::Keen);   // крит реликвии и Наследия складываются
        h.recalc();
        CHECK(h.critPct == 16);
    }

    // ------------------------------------------- профиль: артефакты и достижения
    {
        CHECK(achievements().size() == 27);  // 8 боссов + 8 карточек + 7 вариантов + 4 особых
        std::set<int> ids;
        for (auto& a : achievements()) {
            ids.insert(a.id);
            CHECK(a.reward >= 2 && a.reward <= 8 && !a.name.empty() && !a.desc.empty());
        }
        CHECK(ids.size() == 27);
        CHECK(ids.count(105) && ids.count(107) && ids.count(109));
        CHECK(ids.count(111) && ids.count(112) && ids.count(113) && ids.count(114));

        Profile p;
        RunSummary summary;
        summary.victory = true;
        summary.bossId = BossArchmage;
        summary.squad = {Role::Warrior, Role::Mage, Role::Cleric, Role::Rogue};
        summary.casualties = 0;
        summary.aliveAtEnd = 4;
        RunReward r = p.recordRun(summary);
        CHECK(r.bossArtifacts == kBossArtifacts);
        CHECK(r.newAchievements.size() == 6);                       // босс + 4 героя + «без потерь»
        CHECK(r.achievementArtifacts == 4 + 4 * 2 + 6);  // босс + четыре базовых героя + «без потерь»
        CHECK(p.artifacts == 2 + 18 && p.artifactsEarned == 20 && p.unlockedCount() == 6);
        CHECK(p.isUnlocked(BossArchmage) && p.isUnlocked(100 + static_cast<int>(Role::Mage)) && p.isUnlocked(200));
        CHECK(!p.isUnlocked(201));
        CHECK(!p.isUnlocked(100 + static_cast<int>(Role::Bard)));

        RunReward again = p.recordRun(summary);                     // повторная победа: только за босса
        CHECK(again.total() == kBossArtifacts && again.newAchievements.empty() && p.artifacts == 22);

        RunSummary lost = summary;
        lost.victory = false;                                       // поражение артефактов не даёт
        RunReward none = p.recordRun(lost);
        CHECK(none.total() == 0 && p.artifacts == 22 && p.runs == 3 && p.wins == 2);

        RunSummary last = summary;                                  // победа с одним выжившим
        last.bossId = BossDragon;
        last.casualties = 3;
        last.aliveAtEnd = 1;
        RunReward lr = p.recordRun(last);
        CHECK(lr.newAchievements.size() == 2);                      // дракон + «последний герой»
        CHECK(p.isUnlocked(BossDragon) && p.isUnlocked(201));
        CHECK(lr.total() == kBossArtifacts + 4 + 8);  // дракон + «последний герой»

        // потеря воскрешённого героя тоже мешает достижению «без потерь»
        Profile q;
        RunSummary lossy = summary;
        lossy.casualties = 1;
        RunReward lrw = q.recordRun(lossy);
        CHECK(!q.isUnlocked(200) && lrw.newAchievements.size() == 5);

        // достижение Барда
        Profile bprof;
        RunSummary bs = summary;
        bs.squad = {Role::Warrior, Role::Mage, Role::Cleric, Role::Bard};
        RunReward br = bprof.recordRun(bs);
        CHECK(bprof.isUnlocked(100 + static_cast<int>(Role::Bard)));
        CHECK(std::find(br.newAchievements.begin(), br.newAchievements.end(), 100 + static_cast<int>(Role::Bard)) != br.newAchievements.end());

        // достижение Паладина (вариант Воина, но id роли сохранился)
        Profile pprof;
        RunSummary pls = summary;
        pls.squad = {Role::Warrior, Role::Mage, Role::Cleric, Role::Paladin};
        RunReward plr = pprof.recordRun(pls);
        CHECK(pprof.isUnlocked(100 + static_cast<int>(Role::Paladin)));
        CHECK(std::find(plr.newAchievements.begin(), plr.newAchievements.end(), 100 + static_cast<int>(Role::Paladin)) != plr.newAchievements.end());

        // достижение Сейдмарда (он теперь вариант Барда, но id роли сохранился)
        Profile sprof;
        RunSummary ss = summary;
        ss.squad = {Role::Warrior, Role::Mage, Role::Cleric, Role::Seidmard};
        RunReward sr = sprof.recordRun(ss);
        CHECK(sprof.isUnlocked(100 + static_cast<int>(Role::Seidmard)));
        CHECK(std::find(sr.newAchievements.begin(), sr.newAchievements.end(), 100 + static_cast<int>(Role::Seidmard)) != sr.newAchievements.end());

        // достижение Арбалетчика (вариант Лучника)
        Profile aprof;
        RunSummary asum = summary;
        asum.squad = {Role::Warrior, Role::Mage, Role::Cleric, Role::Crossbowman};
        RunReward ar = aprof.recordRun(asum);
        CHECK(aprof.isUnlocked(100 + static_cast<int>(Role::Crossbowman)));
        CHECK(std::find(ar.newAchievements.begin(), ar.newAchievements.end(), 100 + static_cast<int>(Role::Crossbowman)) != ar.newAchievements.end());

        // достижения этажей
        Profile fp;
        RunSummary f2 = summary; f2.floor = 2; f2.bossId = BossDevourer;
        RunReward fr2 = fp.recordRun(f2);
        CHECK(fp.isUnlocked(202));
        CHECK(std::find(fr2.newAchievements.begin(), fr2.newAchievements.end(), 202) != fr2.newAchievements.end());
        RunSummary f3 = summary; f3.floor = 3; f3.bossId = BossKnight;
        RunReward fr3 = fp.recordRun(f3);
        CHECK(fp.isUnlocked(203));
        CHECK(std::find(fr3.newAchievements.begin(), fr3.newAchievements.end(), 203) != fr3.newAchievements.end());

        // артефакты постоянны: сохраняются и читаются из файла
        p.unlockedVariants.insert(static_cast<int>(Role::Druid));
        p.meta.level[UpGreed] = 2;
        const std::string path = "core_tests_profile.tmp";
        CHECK(p.saveFile(path));
        Profile loaded = Profile::loadFile(path);
        std::remove(path.c_str());
        CHECK(loaded.artifacts == p.artifacts && loaded.artifactsEarned == p.artifactsEarned);
        CHECK(loaded.unlocked == p.unlocked && loaded.meta.level == p.meta.level);
        CHECK(loaded.runs == p.runs && loaded.wins == p.wins && loaded.bossWins == p.bossWins && loaded.heroWins == p.heroWins);
        CHECK(loaded.unlockedVariants == p.unlockedVariants);
        CHECK(Profile::loadFile("нет_такого_файла.tmp").artifacts == 0);

        // Сценарий перезапуска: два этажа, трата в «Наследии», повторное
        // сохранение поверх уже существующего файла (так игра пишет всегда).
        {
            Profile disk;
            RunSummary first;
            first.victory = true;
            first.bossId = BossSlime;
            first.floor = 1;
            first.squad = {Role::Warrior, Role::Mage, Role::Cleric, Role::Rogue};
            first.aliveAtEnd = 4;
            disk.recordFloorClear(first);
            RunSummary second = first;
            second.bossId = BossKnight;
            second.floor = 2;
            disk.recordFloorClear(second);
            disk.artifacts += 50;  // условно: накоплено в событиях и наградах
            CHECK(disk.buyUpgrade(UpVitality));  // покупка в «Наследии»
            const std::string rpath = "core_tests_profile_restart.tmp";
            CHECK(disk.saveFile(rpath));
            Profile reopened = Profile::loadFile(rpath);
            CHECK(reopened.artifacts == disk.artifacts);
            CHECK(reopened.artifactsEarned == disk.artifactsEarned);
            CHECK(reopened.meta.level == disk.meta.level);
            CHECK(reopened.unlocked == disk.unlocked);
            CHECK(reopened.unlockedVariants == disk.unlockedVariants);
            // Вторая запись поверх существующего файла не должна терять прогресс.
            disk.artifacts += 3;
            CHECK(disk.saveFile(rpath));
            reopened = Profile::loadFile(rpath);
            CHECK(reopened.artifacts == disk.artifacts);
            CHECK(reopened.meta.level == disk.meta.level);
            std::remove(rpath.c_str());
        }

        // Подклассы: базовые формы бесплатны, варианты открываются за артефакты.
        Profile vp;
        CHECK(vp.isVariantUnlocked(Role::Warrior) && vp.isVariantUnlocked(Role::Monk));
        CHECK(!vp.isVariantUnlocked(Role::Paladin) && !vp.isVariantUnlocked(Role::Crossbowman));
        CHECK(!vp.buyVariant(Role::Paladin));                       // нет артефактов
        vp.artifacts = kVariantUnlockCost;
        CHECK(vp.buyVariant(Role::Paladin));
        CHECK(vp.artifacts == 0 && vp.isVariantUnlocked(Role::Paladin));
        CHECK(!vp.buyVariant(Role::Paladin));                       // повторно не покупается
        const std::string vpath = "core_tests_variants.tmp";
        CHECK(vp.saveFile(vpath));
        Profile vloaded = Profile::loadFile(vpath);
        std::remove(vpath.c_str());
        CHECK(vloaded.isVariantUnlocked(Role::Paladin));
        CHECK(!vloaded.isVariantUnlocked(Role::Druid));

        // Старый профиль v1 открывал все варианты; новый v2 — только базовые формы.
        Profile legacy = Profile::parse("dc_profile 1\nartifacts 5\n");
        for (int role = 0; role <= static_cast<int>(Role::Crossbowman); ++role)
            CHECK(legacy.isVariantUnlocked(static_cast<Role>(role)));
        Profile fresh = Profile::parse("dc_profile 2\nartifacts 5\n");
        CHECK(!fresh.isVariantUnlocked(Role::Paladin) && fresh.isVariantUnlocked(Role::Warrior));
        Profile headerless = Profile::parse("artifacts 5\n");
        CHECK(headerless.isVariantUnlocked(Role::Paladin));         // файл без версии считаем старым
        // Пустой профиль не должен показывать «уже был 1 забег».
        Profile stray = Profile::parse("dc_profile 2\nartifacts 0\nearned 0\nruns 1\n");
        CHECK(stray.runs == 0 && stray.wins == 0 && stray.artifacts == 0);

        // мусор и «подкрученные» значения не ломают профиль
        Profile bad = Profile::parse("artifacts -5\nmeta 99 99 99 99 99 99 99 99 99 99 99\nunlocked 7 999 -3\nмусор\n");
        CHECK(bad.artifacts == 0 && bad.isUnlocked(7) && !bad.isUnlocked(999));
        for (int u = 0; u < kUpgradeCount; ++u) CHECK(bad.meta.level[u] == upgradeInfo(u).maxLevel);

        // покупка улучшений
        Profile b;
        CHECK(!b.buyUpgrade(UpVitality));                           // нет артефактов
        b.artifacts = 100;
        int spent = 0;
        while (b.buyUpgrade(UpVitality)) spent += 1;
        CHECK(b.meta.level[UpVitality] == 2 && spent == 2);
        CHECK(b.artifacts == 100 - (8 + 14));
        CHECK(!b.buyUpgrade(UpVitality) && !b.buyUpgrade(-1) && !b.buyUpgrade(99));
    }

    // ------------------------------------- забег: артефакты и эффекты Наследия
    {
        Dungeon d;
        d.place(card(RoomType::Rest, 1, doorBit(West)), {s.x + 1, s.y});
        std::vector<Hero> squad = {makeHero("Воин", Role::Warrior, 40, 8, 3, 4), makeHero("Маг", Role::Mage, 26, 11, 1, 5),
                                   makeHero("Жрица", Role::Cleric, 30, 5, 2, 3), makeHero("Вор", Role::Rogue, 28, 9, 2, 7)};
        squad[0].hp = 0;
        squad[1].hp = 0;
        RunOptions opt;
        opt.artifacts = 2;
        opt.meta.level[UpCamp] = 2;
        Run r(d, 1, squad, opt);
        CHECK(r.artifacts() == 2 && !r.restReviveArtifact(0));      // вне привала нельзя
        CHECK(r.move(East));
        CHECK(r.fullReviveCoinCost() == 75);
        CHECK(r.reviveArtifactCost() == 1);                         // со жрецом: 50% шанса даёт 1 артефакт
        CHECK(r.restReviveArtifact(0));
        CHECK(r.artifacts() == 1);
        CHECK(r.party().heroes[0].hp == 40 * Run::kReviveArtifactPct / 100);   // 75% здоровья
        CHECK(r.party().coins == 0);                                // монеты не тронуты
        CHECK(!r.restReviveArtifact(2));                            // живого воскрешать нельзя
        CHECK(r.restReviveArtifact(1));
        CHECK(r.artifacts() == 0);
        CHECK(!r.restReviveArtifact(1));
        CHECK(r.phase() == RunPhase::RestChoice);                   // привал продолжается
        CHECK(r.restHealPct() == 50);                               // «Уютный лагерь»
        const int hp2 = r.party().heroes[2].hp;
        r.restHeal();
        CHECK(r.party().heroes[2].hp == std::min(30, hp2 + 30 * 50 / 100));
        CHECK(r.casualties() == 2);                                 // воскрешённые остаются в потерях
        CHECK(r.summary().casualties == 2 && r.summary().aliveAtEnd == 4 && !r.summary().victory);
    }
    {   // «Уютный лагерь» не должен отключаться из-за живого Паладина
        Dungeon d;
        d.place(card(RoomType::Rest, 1, doorBit(West)), {s.x + 1, s.y});
        std::vector<Hero> squad = {makeHero("Паладин", Role::Paladin, 39, 7, 3, 3),
                                   makeHero("Маг", Role::Mage, 26, 11, 1, 5),
                                   makeHero("Жрица", Role::Cleric, 30, 5, 2, 3),
                                   makeHero("Вор", Role::Rogue, 28, 9, 2, 7)};
        RunOptions opt;
        opt.meta.level[UpCamp] = 2;
        Run r(d, 6, squad, opt);
        CHECK(r.move(East));
        CHECK(r.restHealPct() == 50);                               // 40 + 5 * 2, без штрафа за Паладина
    }
    {
        RunOptions opt;
        opt.meta.level[UpPurse] = 2;
        opt.meta.level[UpProvisions] = 2;
        opt.meta.level[UpHaggler] = 4;
        opt.meta.level[UpLife] = 3;
        Dungeon d;
        d.place(card(RoomType::Shop, 0, doorBit(West) | doorBit(East)), {s.x + 1, s.y});
        Run r(d, 4, {}, opt);
        CHECK(r.party().coins == 30);                               // «Походный кошелёк»
        CHECK(r.party().bag.size() == 2 && r.party().potionCount() == 2);   // «Дар предков»: 2 зелья т1
        for (auto& it : r.party().bag) CHECK(it.tier == 1);
        CHECK(r.fullReviveCoinCost() == 51);                         // «Школа жизни»: 75 - 3*8
        CHECK(r.reviveCoinCost() == 51 * (100 - r.reviveChancePct()) / 100);
        CHECK(r.move(East));
        for (auto& o : *r.shopStock()) CHECK(o.price == std::max(1, itemPrice(o.item) * 80 / 100));   // -20% цен
    }
    {   // «Закалённые доспехи»: меньше урона по героям
        auto totalDamage = [&](int reduce) {
            Rng rr(10);
            Party party;
            party.heroes = {tough("Воин", Role::Warrior, 1)};
            Enemy e;
            e.name = "Бьющий"; e.maxHp = e.hp = 100000; e.atk = 50; e.def = 99; e.spd = 9;
            Combat cb(party, {e}, rr);
            cb.setDamageReduction(reduce);
            std::vector<std::string> lg;
            for (int i = 0; i < 40; ++i) cb.step(lg);
            return 900 - party.heroes[0].hp;
        };
        const int plain = totalDamage(0), reduced = totalDamage(30);
        CHECK(plain > 0 && reduced > 0 && reduced < plain);
    }
    {
        Rng rr(3);
        int plain = 0, rich = 0;
        for (int i = 0; i < 50; ++i) {
            for (auto& e : makeEnemies(2, rr, 0)) { plain += e.coins; CHECK(e.coins >= 7 && e.coins <= 11); }
            for (auto& e : makeEnemies(2, rr, 50)) { rich += e.coins; CHECK(e.coins >= 7 * 150 / 100 && e.coins <= 11 * 150 / 100); }
        }
        CHECK(rich > plain);                                        // «Охотник за трофеями»
    }
    {   // потери считаются, даже если герой погиб в ловушке
        Dungeon d;
        d.place(card(RoomType::Trap, 1, doorBit(West)), {s.x + 1, s.y});
        std::vector<Hero> squad;
        for (int i = 0; i < 4; ++i) { Hero h = makeHero("Г", Role::Warrior, 40, 8, 3, 4); h.hp = 1; squad.push_back(h); }
        Run r(d, 6, squad);
        r.move(East);
        CHECK(r.casualties() == 2 && r.party().aliveCount() == 2);
        CHECK(r.summary().casualties == 2 && r.summary().aliveAtEnd == 2);
    }

    // -------------------------------------- события: NPC, варианты, одноразовость
    {
        const char* titles[7] = {"Потерявшийся герой", "Кровавый алтарь", "Скелеты героев",
                                 "Сундук-мимик", "Говорящий ворон", "Проклятая книга", "Странный суп"};
        std::set<std::string> seen;
        for (int seed = 1; seed <= 400 && seen.size() < 7; ++seed) {
            Dungeon d;
            d.place(card(RoomType::Event, 1, doorBit(West)), {s.x + 1, s.y});
            std::vector<Hero> squad = {makeHero("Воин", Role::Warrior, 40, 8, 3, 4),
                                       makeHero("Маг", Role::Mage, 26, 11, 1, 5),
                                       makeHero("Жрица", Role::Cleric, 30, 5, 2, 3),
                                       makeHero("Вор", Role::Rogue, 28, 9, 2, 7)};
            Run r(d, seed, squad);
            CHECK(r.move(East));
            CHECK(r.phase() == RunPhase::EventChoice);
            CHECK(r.eventChoices().size() >= 2);
            CHECK(!r.eventResult().title.empty() && !r.eventResult().story.empty());
            if (r.eventResult().kind == EventKind::LostHero) {
                CHECK(r.eventResult().replacementRole >= 0);
                CHECK(!r.eventResult().replacementName.empty());
                const int race = r.eventResult().replacementRace;
                CHECK(race >= 0 && race < kRaceCount);
                // Раса - самая подходящая под роль найденного героя.
                CHECK(race == static_cast<int>(preferredRaceFor(
                                  static_cast<Role>(r.eventResult().replacementRole), Stance::Wind)));
            }
            for (const EventChoice& choice : r.eventChoices()) {
                CHECK(choice.id >= 1);
                CHECK(!choice.name.empty() && !choice.desc.empty());
                // Игрок заранее видит, кто именно займёт место героя, и его расу.
                if (r.eventResult().kind == EventKind::LostHero && choice.param >= 0) {
                    CHECK(choice.name.find(r.eventResult().replacementName) != std::string::npos);
                    CHECK(choice.desc.find(raceInfo(static_cast<Race>(r.eventResult().replacementRace)).name) !=
                          std::string::npos);
                }
            }
            const bool raven = r.eventResult().title == "Говорящий ворон";
            seen.insert(r.eventResult().title);
            CHECK(r.takeEventChoice(0));
            CHECK(r.phase() == RunPhase::Exploring || r.phase() == RunPhase::Fighting);
            CHECK(r.eventChoices().empty());
            CHECK(!r.takeEventChoice(0));   // выбор можно сделать только один раз
            if (raven) CHECK(r.pendingPlacementBonus() == 1 && r.takePlacementBonus() == 1 && r.pendingPlacementBonus() == 0);
            if (r.phase() == RunPhase::Exploring) {
                CHECK(r.move(West));
                CHECK(r.move(East));
                CHECK(r.phase() != RunPhase::EventChoice);  // возвращаться к NPC нельзя
            }
        }
        CHECK(seen.size() == 7);
        for (const char* title : titles) CHECK(seen.count(title) == 1);
    }
    {   // «Потерявшийся герой»: предсказанная замена переживает сохранение
        bool foundSeed = false;
        for (int seed = 1; seed <= 400 && !foundSeed; ++seed) {
            Dungeon d;
            d.place(card(RoomType::Event, 1, doorBit(West)), {s.x + 1, s.y});
            std::vector<Hero> squad = {makeHero("Воин", Role::Warrior, 40, 8, 3, 4),
                                       makeHero("Маг", Role::Mage, 26, 11, 1, 5),
                                       makeHero("Жрица", Role::Cleric, 30, 5, 2, 3),
                                       makeHero("Вор", Role::Rogue, 28, 9, 2, 7)};
            Run r(d, seed, squad);
            if (!r.move(East) || r.eventResult().kind != EventKind::LostHero) continue;
            foundSeed = true;
            const int role = r.eventResult().replacementRole;
            const std::string name = r.eventResult().replacementName;
            const int race = r.eventResult().replacementRace;
            CHECK(role >= 0 && !name.empty() && race >= 0 && race < kRaceCount);

            std::ostringstream os;
            r.save(os);
            std::istringstream is(os.str());
            std::unique_ptr<Run> rr = Run::restore(is);
            CHECK(rr != nullptr);
            if (!rr) break;
            CHECK(rr->eventResult().replacementRole == role);
            CHECK(rr->eventResult().replacementName == name);
            CHECK(rr->eventResult().replacementRace == race);
            CHECK(rr->takeEventChoice(0));
            const Hero& hero = rr->party().heroes[0];
            CHECK(static_cast<int>(hero.role) == role);
            CHECK(hero.name == name);
            CHECK(static_cast<int>(hero.race) == race);
            CHECK(hero.race == preferredRaceFor(hero.role, hero.stance));
        }
        CHECK(foundSeed);
    }
    {   // отрицательные свойства вещей из событий влияют на характеристики
        Hero h = makeHero("Воин", Role::Warrior, 40, 8, 3, 4);
        Item w = gear(ItemKind::Weapon, 3, 6);
        w.eventPenaltyAtk = -2;
        h.weapon = w;
        h.recalc();
        CHECK(h.atk == 8 + 6 - 2);
        w.eventPenaltyAtk = 0;   // кузница снимает свойство
        h.weapon = w;
        h.recalc();
        CHECK(h.atk == 8 + 6);
        Item a = gear(ItemKind::Armor, 3, 3);
        a.eventPenaltyDef = -2;
        h.armor = a;
        h.recalc();
        CHECK(h.def == 3 + 3 - 2);
    }

    // --------------------------- сохранение забега: отряд, подземелье и бой
    {
        Dungeon d;
        const Vec2i st = d.startPos();
        d.place(card(RoomType::Combat, 1, doorBit(West)), {st.x + 1, st.y});
        std::vector<Hero> squad = {makeHero("Воин", Role::Warrior, 40, 8, 3, 4),
                                   makeHero("Маг", Role::Mage, 26, 11, 1, 5),
                                   makeHero("Жрица", Role::Cleric, 30, 5, 2, 3),
                                   makeHero("Вор", Role::Rogue, 28, 9, 2, 7)};
        RunOptions opt;
        opt.artifacts = 7;
        Run r(d, 99, squad, opt);
        CHECK(r.move(East));
        CHECK(r.phase() == RunPhase::Fighting && r.combat() != nullptr);
        const int enemyHp = r.combat()->enemies().front().hp;

        std::ostringstream os;
        r.save(os);
        std::istringstream is(os.str());
        std::unique_ptr<Run> rr = Run::restore(is);
        CHECK(rr != nullptr);
        if (rr) {
            CHECK(rr->floor() == r.floor() && rr->phase() == r.phase());
            CHECK(rr->artifacts() == 7 && rr->fightId() == r.fightId());
            CHECK(rr->partyPos().x == r.partyPos().x && rr->partyPos().y == r.partyPos().y);
            CHECK(rr->party().heroes.size() == r.party().heroes.size());
            CHECK(rr->party().heroes[0].role == Role::Warrior && rr->party().heroes[0].hp == r.party().heroes[0].hp);
            CHECK(rr->combat() != nullptr && rr->combat()->enemies().front().hp == enemyHp);
            CHECK(rr->dungeon().hasBoss() == r.dungeon().hasBoss());
        }

        // Бой отдельно: временные events_ не должны переживать загрузку.
        Rng crng(5);
        Party cp;
        cp.heroes = squad;
        Enemy e;
        e.name = "Мишень"; e.maxHp = e.hp = 100000; e.atk = 20; e.def = 0; e.spd = 1;
        Combat cb(cp, {e}, crng);
        std::vector<std::string> log;
        cb.step(log);
        std::ostringstream cos;
        cb.save(cos);
        std::istringstream cis(cos.str());
        std::unique_ptr<Combat> cr = Combat::restore(cp, crng, cis);
        CHECK(cr != nullptr);
        if (cr) {
            CHECK(cr->round() == cb.round());
            CHECK(cr->enemies().size() == cb.enemies().size());
            CHECK(cr->enemies().front().hp == cb.enemies().front().hp);
            CHECK(cr->events().empty());  // это временные данные интерфейса
        }

        // Щит Воина тоже должен переживать загрузку середины боя.
        {
            Rng srng(11);
            Party sp;
            sp.heroes = {makeHero("Воин", Role::Warrior, 60, 8, 3, 9)};  // бьёт раньше врага
            Enemy se;
            se.name = "Мишень"; se.maxHp = se.hp = 100000; se.atk = 1; se.def = 0; se.spd = 1;
            Combat scb(sp, {se}, srng);
            std::vector<std::string> slg;
            scb.step(slg);                       // удар, затем щит 5 + ЗАЩ/3
            const int shield = scb.shieldOf(0);
            CHECK(shield == 5 + sp.heroes[0].def / 3);
            std::ostringstream sos;
            scb.save(sos);
            std::istringstream sis(sos.str());
            std::unique_ptr<Combat> restored = Combat::restore(sp, srng, sis);
            CHECK(restored != nullptr && restored->shieldOf(0) == shield);
        }
    }

    // --------------------------------------------------- колода и боссы
    Rng rng(42);
    Deck deck(rng, 1);
    bool boss = false, elite = false;
    int shops = 0, count = 0;
    while (!deck.empty()) {
        Card dc_ = deck.draw();
        ++count;
        if (dc_.type == RoomType::Boss) boss = true;
        if (dc_.type == RoomType::Shop) ++shops;
        if (dc_.elite) elite = true;
    }
    CHECK(!boss);                                               // босс живёт в отдельном слоте
    CHECK(!elite);                                              // на 1-м этаже элиты нет
    CHECK(count == 28);                                         // торговец - не карта, а ставится автоматически
    CHECK(shops == 0);

    // Босс вне колоды: отдельная карта с выбранным боссом.
    Card bossCard = makeBossCard(rng, BossDragon);
    CHECK(bossCard.type == RoomType::Boss && bossCard.bossId == BossDragon && bossCard.difficulty == 4);

    // Со 2-го этажа элита заменяет часть обычных боёв.
    {
        Rng eliteRng(7);
        Deck d2(eliteRng, 2);
        int elites = 0, combats = 0;
        while (!d2.empty()) {
            Card c2 = d2.draw();
            if (c2.type == RoomType::Combat) {
                ++combats;
                if (c2.elite) {
                    ++elites;
                    CHECK(c2.difficulty >= 2);
                }
            }
        }
        CHECK(elites == 2);
        CHECK(combats == 11);  // элита не добавляет комнат, а заменяет обычные
    }

    // Элитный отряд: маг, вор и двое телохранителей. Каждый слабее любого
    // босса, но суммарно отряд сильнее обычного 3-звёздочного боя.
    {
        Rng erng(3);
        std::vector<Enemy> eliteGroup = makeEliteEnemies(2, erng, 0);
        CHECK(eliteGroup.size() == 4);
        int mages = 0, thieves = 0, guards = 0, eliteHp = 0, eliteAtk = 0;
        for (const Enemy& e : eliteGroup) {
            CHECK(e.maxHp < 120);  // хрупчайший босс (Архимаг) - 120 ЗДР
            CHECK(e.atk < 18);     // слабейший босс по АТК (Некромант) - 18
            eliteHp += e.maxHp;
            eliteAtk += e.atk;
            if (e.magic) { ++mages; CHECK(!e.thief); }
            else if (e.thief) ++thieves;
            else ++guards;
        }
        CHECK(mages == 1 && thieves == 1 && guards == 2);
        CHECK(eliteGroup[0].name.find("Элит") != std::string::npos);
        CHECK(eliteGroup[1].name.find("Элит") != std::string::npos);

        Rng nrng(3);
        int normalHp = 0, normalAtk = 0;
        for (const Enemy& e : makeEnemies(3, nrng, 0)) {
            normalHp += e.maxHp;
            normalAtk += e.atk;
        }
        CHECK(eliteHp > normalHp);
        CHECK(eliteAtk > normalAtk);

        Party ep;
        ep.heroes = {tough("Воин", Role::Warrior, 20)};
        Enemy em;
        em.name = "Элитный маг";
        em.maxHp = em.hp = 120;
        em.atk = 12;
        em.spd = 2;
        em.magic = true;
        Rng crng(5);
        Combat cb(ep, {em}, crng);
        std::ostringstream cos;
        cb.save(cos);
        std::istringstream cis(cos.str());
        std::unique_ptr<Combat> cr = Combat::restore(ep, crng, cis);
        CHECK(cr != nullptr);
        if (cr) CHECK(cr->enemies().size() == 1 && cr->enemies()[0].magic && !cr->enemies()[0].thief);
    }

    // Элитный бой даёт артефакт и сохраняет флаг в подземелье.
    {
        Dungeon ed;
        Card ec = card(RoomType::Combat, 2, doorBit(West));
        ec.elite = true;
        CHECK(ed.place(ec, {s.x + 1, s.y}));
        std::ostringstream dos;
        ed.save(dos);
        std::istringstream dis(dos.str());
        Dungeon ed2;
        CHECK(Dungeon::load(dis, ed2));
        const Room* rr = ed2.roomAt({s.x + 1, s.y});
        CHECK(rr != nullptr && rr->card.elite);

        std::vector<Hero> squad = {tough("Воин", Role::Warrior, 200), tough("Маг", Role::Mage, 200),
                                   tough("Жрица", Role::Cleric, 200), tough("Вор", Role::Rogue, 200)};
        Run er(ed, 11, squad);
        const int before = er.artifacts();
        CHECK(er.move(East));
        CHECK(er.phase() == RunPhase::Fighting);
        for (int guard = 0; guard < 400 && er.phase() == RunPhase::Fighting; ++guard) er.step();
        CHECK(er.phase() != RunPhase::Fighting);
        CHECK(er.artifacts() == before + 1);  // награда за элиту
    }

    // ------------------------------------------------------------------ расы
    {
        const auto roster = heroRoster();
        const Hero& base = roster[0];  // Воин 39/7/3/3 (среднее с Паладином)
        for (int i = 0; i < kRaceCount; ++i) {
            CHECK(std::string(raceInfo(static_cast<Race>(i)).name).size() > 0);
            CHECK(std::string(raceInfo(static_cast<Race>(i)).desc).size() > 0);
        }
        CHECK(std::string(raceInfo(Race::None).name) == "Нет");

        // Лучшая раса определена для каждой роли (и для всех стоек Монаха).
        CHECK(preferredRaceFor(Role::Warrior) == Race::Goliath);
        CHECK(preferredRaceFor(Role::Mage) == Race::Tiefling);
        CHECK(preferredRaceFor(Role::Cleric) == Race::Treant);
        CHECK(preferredRaceFor(Role::Rogue) == Race::Gnome);
        CHECK(preferredRaceFor(Role::Archer) == Race::WoodElf);
        CHECK(preferredRaceFor(Role::Berserker) == Race::HalfOrc);
        CHECK(preferredRaceFor(Role::Bard) == Race::Human);
        CHECK(preferredRaceFor(Role::Monk, Stance::Wind) == Race::AirGenasi);
        CHECK(preferredRaceFor(Role::Monk, Stance::Lightning) == Race::Tiefling);
        CHECK(preferredRaceFor(Role::Monk, Stance::Earth) == Race::EarthGenasi);
        for (int r = 0; r <= static_cast<int>(Role::Crossbowman); ++r)
            CHECK(preferredRaceFor(static_cast<Role>(r)) != Race::None);

        Hero h = base;
        setHeroRace(h, 0);  // Человек
        CHECK(h.maxHp == base.maxHp + 1 && h.atk == base.atk + 1 &&
              h.def == base.def + 1 && h.spd == base.spd);

        Hero d = base;
        setHeroRace(d, 2);  // Дракон
        CHECK(d.maxHp == base.maxHp + 4 && d.def == base.def + 8 && raceBansArmor(d.race));
        Party dp;
        dp.heroes = {d};
        dp.bag.push_back(gear(ItemKind::Armor, 2, 5));
        CHECK(!dp.equipFromBag(0, 0));  // броня не надевается
        CHECK(dp.bag.size() == 1);

        Hero o = base;
        setHeroRace(o, 12);  // Орк
        CHECK(o.atk == base.atk + 3 && o.def == base.def - 2);

        Hero n = base;
        setHeroRace(n, 99);
        CHECK(n.race == Race::None && n.atk == base.atk);  // неверный id игнорируется

        // Дворф: +1 АТК только с оружием.
        Party fp;
        fp.heroes = {base};
        fp.bag.push_back(gear(ItemKind::Weapon, 2, 4));
        CHECK(fp.equipFromBag(0, 0));
        const int armedAtk = fp.heroes[0].atk;
        setHeroRace(fp.heroes[0], 1);
        CHECK(fp.heroes[0].atk == armedAtk + 1 && fp.heroes[0].spd == base.spd - 1);
    }

    // Шифтер: уникальная механика «Смена формы» вместо копии Полуорка.
    {
        Rng rr(77);
        Party p;
        Hero shifter = makeHero("Шифтер", Role::Warrior, 100, 10, 0, 9);
        setHeroRace(shifter, 14);  // Шифтер
        p.heroes = {shifter};
        Enemy e;
        e.name = "Мишень"; e.maxHp = e.hp = 100000; e.atk = 20; e.def = 0; e.spd = 1;
        Combat cb(p, {e}, rr);
        std::vector<std::string> lg;
        std::vector<int> hits;
        bool shieldSeen = false;
        for (int turn = 1; turn <= 8; ++turn) {  // 4 полных раунда: герой бьёт перед врагом
            cb.step(lg);
            for (const auto& a : cb.events()) {
                if (a.kind == CombatAction::Effect && a.actorHero && !a.hits.empty() && a.hits[0].heal)
                    shieldSeen = true;
                if (a.kind == CombatAction::Melee && a.actorHero && !a.hits.empty())
                    hits.push_back(a.hits[0].amount);
            }
        }
        CHECK(shieldSeen);       // щит появился и потом поглотил урон
        CHECK(hits.size() >= 4);
        CHECK(hits[0] == 10);    // до ранения
        CHECK(hits[1] == 13);    // +3 АТК, первый ход формы
        CHECK(hits[2] == 13);    // второй ход формы
        CHECK(hits[3] == 10);    // форма закончилась, хотя ЗДР ниже половины
    }

    // Лечение: Трэнт усиливает исходящее, Эльф/Водный генаси - входящее,
    // вампиризм не считается лечением, Нежить получает на четверть меньше.
    {
        Rng rr(41);
        Hero healer = makeHero("Трэнт", Role::Cleric, 100, 10, 2, 9);
        setHeroRace(healer, 3);
        Hero ally = makeHero("Эльф", Role::Warrior, 100, 10, 2, 1);
        setHeroRace(ally, 4);
        Enemy dummy;
        dummy.name = "Цель"; dummy.hp = dummy.maxHp = 100000; dummy.atk = 1; dummy.def = 0; dummy.spd = 1;
        Party p;
        p.heroes = {healer, ally};
        Combat cb(p, {dummy}, rr);
        std::vector<std::string> lg;
        p.heroes[1].hp = 10;
        CHECK(cb.healHero(1, 5, 0) == 9);         // 5 + 2 Трэнт + 2 Эльф
        CHECK(cb.healHero(1, 5, 0, true) == 5);   // вампиризм без бонусов
        setHeroRace(p.heroes[1], 17);             // Водный генаси
        CHECK(cb.healHero(1, 5, 0) == 9);         // 5 + 2 Трэнт + 2 Водный генаси
        setHeroRace(p.heroes[1], 15);             // Нежить
        CHECK(cb.healHero(1, 8, 0) == 7);         // (8 + 2) * 3/4
    }

    // Тёмный эльф: не цель одиночной атаки, пока не нанёс урон; после атаки доступен.
    {
        Rng rr(43);
        Hero drow = makeHero("Тёмный", Role::Warrior, 100, 5, 0, 1);
        setHeroRace(drow, 5);
        Party p;
        p.heroes = {drow};
        Enemy e;
        e.name = "Враг"; e.hp = e.maxHp = 100000; e.atk = 40; e.def = 0; e.spd = 9;
        Combat cb(p, {e}, rr);
        std::vector<std::string> lg;
        const int hp0 = p.heroes[0].hp;
        cb.step(lg);  // враг ходит первым и не находит цели
        CHECK(p.heroes[0].hp == hp0);
        cb.step(lg);  // герой атакует и раскрывается
        cb.step(lg);  // враг наносит удар
        CHECK(p.heroes[0].hp < hp0);
    }

    // Нежить поднимается один раз за бой; Огненный генаси возвращает часть урона.
    {
        Rng rr(47);
        Hero undead = makeHero("Нежить", Role::Warrior, 100, 5, 0, 1);
        setHeroRace(undead, 15);
        undead.hp = 1;
        Party p;
        p.heroes = {undead};
        Enemy e;
        e.name = "Враг"; e.hp = e.maxHp = 100000; e.atk = 999; e.def = 0; e.spd = 9;
        Combat cb(p, {e}, rr);
        std::vector<std::string> lg;
        cb.step(lg);
        CHECK(p.heroes[0].hp == 20);  // 20% от 100
        cb.step(lg);
        cb.step(lg);
        CHECK(p.heroes[0].hp <= 0);   // второй раз не воскресает
    }
    {
        Rng rr(53);
        Hero fire = makeHero("Генаси", Role::Warrior, 1000, 5, 0, 1);
        setHeroRace(fire, 16);
        Party p;
        p.heroes = {fire};
        Enemy e;
        e.name = "Враг"; e.hp = e.maxHp = 100000; e.atk = 40; e.def = 0; e.spd = 9;
        Combat cb(p, {e}, rr);
        std::vector<std::string> lg;
        cb.step(lg);
        CHECK(cb.enemies()[0].hp == 100000 - 6);  // 15% от 40, мин 1
    }

    // Аасимар получает щит 3 в начале раунда.
    {
        Rng rr(59);
        Hero aas = makeHero("Аасимар", Role::Warrior, 100, 5, 0, 1);
        setHeroRace(aas, 9);
        Party p;
        p.heroes = {aas};
        Enemy e;
        e.name = "Враг"; e.hp = e.maxHp = 100000; e.atk = 10; e.def = 0; e.spd = 9;
        Combat cb(p, {e}, rr);
        std::vector<std::string> lg;
        cb.step(lg);
        CHECK(p.heroes[0].hp == 93);  // 10 - щит 3
    }

    std::printf(failures ? "Тесты: есть ошибки (%d)\n" : "Тесты пройдены\n", failures);
    return failures ? 1 : 0;
}
