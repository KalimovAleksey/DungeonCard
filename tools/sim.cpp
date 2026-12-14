// Консольная симуляция для балансировки сложности.
// Сравнивает «наивную» игру (случайный отряд и случайная раздача предметов) с «умной»
// (отряд под босса и разумное распределение снаряжения), перебирая всех 8 боссов.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include "core/ConsoleUtf8.h"
#include "core/Run.h"

using namespace dc;

// Классы симулятора: 0 Воин, 1 Маг, 2 Жрица, 3 Вор, 4 Лучник, 5 Паладин, 6 Берсерк, 7 Друид,
// 8 Бард, 9 Сейдмард, 10-12 стойки Монаха, 13 Кукловод, 14 Ассасин, 15 Полководец,
// 16 Арбалетчик. ID не совпадают с Role: варианты собраны из тех же карточек, что и базовые роли.
static constexpr int kBaseClassCount = static_cast<int>(Role::Monk);  // 0..9, как и старые ID ролей
static constexpr int kClassCount = 17;                                // 10 баз + 3 стойки + 4 варианта
static constexpr int kCrossbowmanClass = 16;

// Карточка-основа по роли. После объединения Воина/Паладина и Барда/Сейдмарда
// индексы ростера больше не совпадают с id ролей, поэтому ищем по роли.
static Hero baseHero(Role role, const std::vector<Hero>& roster) {
    for (const Hero& h : roster)
        if (h.role == role) return h;
    return roster.front();
}

static Hero classHero(int cls, const std::vector<Hero>& roster) {
    // Варианты собираются из базовой карточки: статы общие, меняется только роль.
    switch (cls) {
        case 5:  { Hero h = baseHero(Role::Warrior,   roster); setHeroVariant(h, 1); return h; }  // Паладин
        case 7:  { Hero h = baseHero(Role::Cleric,    roster); setHeroVariant(h, 1); return h; }  // Друид
        case 9:  { Hero h = baseHero(Role::Bard,      roster); setHeroVariant(h, 1); return h; }  // Сейдмард
        case 10: case 11: case 12: {
            Hero h = baseHero(Role::Monk, roster);
            setHeroVariant(h, cls - 10);
            return h;
        }
        case 13: { Hero h = baseHero(Role::Mage,      roster); setHeroVariant(h, 1); return h; }  // Кукловод
        case 14: { Hero h = baseHero(Role::Rogue,     roster); setHeroVariant(h, 1); return h; }  // Ассасин
        case 15: { Hero h = baseHero(Role::Berserker, roster); setHeroVariant(h, 1); return h; }  // Полководец
        case kCrossbowmanClass: { Hero h = baseHero(Role::Archer, roster); setHeroVariant(h, 1); return h; }  // Арбалетчик
        default:
            if (cls < 0 || cls >= kBaseClassCount) return baseHero(Role::Warrior, roster);
            return baseHero(static_cast<Role>(cls), roster);
    }
}

static std::string className(int cls, const std::vector<Hero>& roster) {
    switch (cls) {
        case 5:  return "Паладин";
        case 7:  return "Друид";
        case 9:  return "Сейдмард";
        case 10: return "Монах(ветер)";
        case 11: return "Монах(молния)";
        case 12: return "Монах(земля)";
        case 13: return "Кукловод";
        case 14: return "Ассасин";
        case 15: return "Полководец";
        case kCrossbowmanClass: return "Арбалетчик";
        default:
            if (cls < 0 || cls >= kBaseClassCount) return "?";
            return baseHero(static_cast<Role>(cls), roster).name;
    }
}

static std::vector<int> smartTeam(int boss) {
    // Составы под каждого босса; базовые ID 0..9 не изменились, поэтому старые
    // рекомендации (Паладин=5, Друид=7, Сейдмард=9, Монах(земля)=12) работают.
    // Для Слизня и Некроманта сохранён бонус Лучника против призывов.
    switch (boss) {
        case BossSlime:    return {0, 2, 4, 12};  // Воин Жрица Лучник Монах(земля)
        case BossDevourer: return {0, 1, 2, 12};  // Воин Маг Жрица Монах(земля)
        case BossKnight:   return {0, 2, 7, 12};  // Воин Жрица Друид Монах(земля)
        case BossArchmage: return {0, 5, 7, 12};  // Воин Паладин Друид Монах(земля)
        case BossDruid:    return {0, 1, 7, 12};  // Воин Маг Друид Монах(земля)
        case BossTroll:    return {1, 7, 9, 12};  // Маг Друид Сейдмард Монах(земля)
        case BossNecro:    return {0, 2, 4, 7};   // Воин Жрица Лучник Друид
        default:           return {0, 2, 7, 12};  // дракон: Воин Жрица Друид Монах(земля)
    }
}

// Насколько герою полезен предмет (веса по ролям).
static double weight(const Hero& h, const Item& it) {
    const Role r = h.role;
    switch (it.kind) {
        case ItemKind::Weapon:
            if (r == Role::Monk) return 0;  // не носит оружие
            if (isMageFamily(r) || isRogueFamily(r) || isBerserkerFamily(r)) return 3;
            if (isArcherFamily(r)) return 2.8;
            if (r == Role::Seidmard) return 2.5;
            if (r == Role::Warrior) return 2;
            if (r == Role::Paladin) return 1.5;
            if (isHealer(r)) return 0.6;
            return 0.4;
        case ItemKind::Armor:
            if (r == Role::Monk) return 0;  // не носит броню
            if (r == Role::Warrior || r == Role::Paladin || r == Role::Warlord) return 3;
            return r == Role::Berserker ? 1.5 : 1;
        case ItemKind::Relic:
            switch (it.relic) {
                case RelicEffect::Vitality:
                    return isMageFamily(r) ? 3 : isHealer(r) ? 2.5 : (isArcherFamily(r) || r == Role::Warlord) ? 2 : 1.5;
                case RelicEffect::Haste:
                    return (isHealer(r) || r == Role::Monk || isRogueFamily(r)) ? 2 : 1;
                case RelicEffect::Keen:
                    return isRogueFamily(r) ? 3
                         : (isMageFamily(r) || isArcherFamily(r) || isBerserkerFamily(r)) ? 2.5
                         : r == Role::Warrior ? 1.5 : r == Role::Seidmard ? 2 : 0.8;
                case RelicEffect::Vampire:
                    return (r == Role::Berserker || r == Role::Warrior) ? 3
                         : (r == Role::Warlord || r == Role::Paladin) ? 2.5
                         : isRogueFamily(r) ? 2 : 1;
            }
            return 1;
        default: return 0;
    }
}

// Умное назначение расы под класс. Стойки Монаха получают свою стихию,
// лекари - Трэнта, стрелок - Лесного эльфа и т.д.
static int preferredRace(int cls) {
    switch (cls) {
        case 0:  return static_cast<int>(Race::Goliath);      // Воин: +5 ЗДР
        case 1:  return static_cast<int>(Race::Tiefling);     // Маг: магия игнорирует всю ЗАЩ
        case 2:  return static_cast<int>(Race::Treant);       // Жрица: +2 исходящего лечения
        case 3:  return static_cast<int>(Race::Gnome);        // Вор: +7% крита
        case 4:  return static_cast<int>(Race::WoodElf);      // Лучник: +25% дальним боем
        case 5:  return static_cast<int>(Race::Treant);       // Паладин: лечение
        case 6:  return static_cast<int>(Race::HalfOrc);      // Берсерк: +3 АТК ниже 50% ЗДР
        case 7:  return static_cast<int>(Race::Treant);       // Друид: лечение
        case 8:  return static_cast<int>(Race::Human);        // Бард: +1 ко всем
        case 9:  return static_cast<int>(Race::Human);        // Сейдмард: +1 ко всем
        case 10: return static_cast<int>(Race::AirGenasi);    // Монах(ветер): +3 СКР, +12% крита
        case 11: return static_cast<int>(Race::Tiefling);     // Монах(молния): магия без ЗАЩ
        case 12: return static_cast<int>(Race::EarthGenasi);  // Монах(земля): +2 ЗАЩ, +3 ЗДР
        case 13: return static_cast<int>(Race::Tiefling);     // Кукловод: магия без ЗАЩ
        case 14: return static_cast<int>(Race::Gnome);        // Ассасин: +7% крита
        case 15: return static_cast<int>(Race::Goliath);      // Полководец: +5 ЗДР
        case kCrossbowmanClass: return static_cast<int>(Race::WoodElf);  // Арбалетчик: +25% дальним боем
        default: return static_cast<int>(Race::None);
    }
}

// mode: 0 - без рас (базовый баланс), 1 - раса под класс, 2 - случайные уникальные,
// 3 - расы из fixed (в том числе -1 = без расы).
static void assignRaces(std::vector<Hero>& squad, const std::vector<int>& squadClass,
                        int mode, Rng& rng, const std::vector<int>* fixed) {
    if (mode == 0) return;
    if (mode == 3) {
        for (size_t i = 0; i < squad.size(); ++i)
            if (fixed && i < fixed->size() && (*fixed)[i] >= 0)
                setHeroRace(squad[i], (*fixed)[i]);
        return;
    }
    if (mode == 1) {
        for (size_t i = 0; i < squad.size() && i < squadClass.size(); ++i)
            setHeroRace(squad[i], preferredRace(squadClass[i]));
        return;
    }
    std::vector<int> ids(kRaceCount);
    for (int i = 0; i < kRaceCount; ++i) ids[i] = i;
    rng.shuffle(ids);
    for (size_t i = 0; i < squad.size(); ++i) setHeroRace(squad[i], ids[i % ids.size()]);
}

static int itemValue(const Item& it) { return it.kind == ItemKind::Relic ? it.tier * 2 : it.power; }

static void distribute(Run& run, bool smart, Rng& rng) {
    // Run отдаёт party() только для чтения - используем публичный API снаряжения.
    const Party& p = run.party();
    if (smart) {
        for (size_t i = 0; i < p.heroes.size(); ++i) {  // снимаем вещи с павших
            if (p.heroes[i].alive()) continue;
            run.unequipItem(static_cast<int>(i), ItemKind::Weapon);
            run.unequipItem(static_cast<int>(i), ItemKind::Armor);
            run.unequipItem(static_cast<int>(i), ItemKind::Relic);
        }
        for (int iter = 0; iter < 40; ++iter) {
            int bestBag = -1, bestHero = -1;
            double best = 0;
            for (int b = 0; b < static_cast<int>(p.bag.size()); ++b) {
                const Item& it = p.bag[b];
                if (it.kind == ItemKind::Potion) continue;
                for (int h = 0; h < static_cast<int>(p.heroes.size()); ++h) {
                    const Hero& hero = p.heroes[h];
                    if (!hero.alive()) continue;
                    const auto& cur = hero.slot(it.kind);
                    double gain = (itemValue(it) - (cur ? itemValue(*cur) : 0)) * weight(hero, it);
                    if (gain > best) { best = gain; bestBag = b; bestHero = h; }
                }
            }
            if (bestBag < 0) break;
            run.equipItem(bestBag, bestHero);
        }
    } else {
        // наивно: каждый предмет - случайному живому герою (в занятый слот тоже, со сменой)
        int n = static_cast<int>(p.bag.size());
        for (int k = 0; k < n; ++k) {
            for (int b = 0; b < static_cast<int>(p.bag.size()); ++b) {
                if (p.bag[b].kind == ItemKind::Potion) continue;
                std::vector<int> alive;
                for (int h = 0; h < static_cast<int>(p.heroes.size()); ++h) if (p.heroes[h].alive()) alive.push_back(h);
                if (alive.empty()) return;
                const Hero& target = p.heroes[alive[rng.range(0, (int)alive.size() - 1)]];
                int hi = static_cast<int>(&target - &p.heroes[0]);
                // не меняем занятый слот на предмет, если слот уже занят (иначе вечный обмен)
                if (target.slot(p.bag[b].kind)) continue;
                run.equipItem(b, hi);
                break;
            }
        }
    }
}

// Покупки у торговца. Умный игрок берёт то, что даёт больше пользы на монету; наивный - случайное доступное.
static void shopping(Run& run, bool smart, Rng& rng) {
    for (int iter = 0; iter < 20; ++iter) {
        const auto* stock = run.shopStock();
        if (!stock) return;
        const Party& p = run.party();
        int best = -1;
        double bestScore = 0;
        for (int i = 0; i < static_cast<int>(stock->size()); ++i) {
            const ShopOffer& o = (*stock)[i];
            if (o.sold || o.price > p.coins) continue;
            double score;
            if (smart) {
                double gain = 0;
                if (o.item.kind == ItemKind::Potion) {
                    gain = o.item.tier * 2.0;
                } else {
                    for (const auto& h : p.heroes) {
                        if (!h.alive()) continue;
                        const auto& cur = h.slot(o.item.kind);
                        gain = std::max(gain, (itemValue(o.item) - (cur ? itemValue(*cur) : 0)) * weight(h, o.item));
                    }
                }
                score = gain / o.price;
            } else {
                score = 0.01 + rng.range(1, 100) / 100.0;
            }
            if (score > bestScore) { bestScore = score; best = i; }
        }
        if (best < 0) break;
        run.buy(best);
    }
}

static Dir dirTo(Vec2i a, Vec2i b) {
    if (b.x > a.x) return East;
    if (b.x < a.x) return West;
    return b.y > a.y ? South : North;
}

// printf считает ширину %Ns в байтах, а не в символах - кириллица разъезжает таблицу.
static std::string padUtf8(const std::string& s, int width) {
    int chars = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++chars;   // не продолжающий байт
    std::string out = s;
    for (int i = chars; i < width; ++i) out += ' ';
    return out;
}

struct Result {
    bool win = false;
    int cleared = 0;
    bool reachedBoss = false;
    bool shopConnected = false;
    std::vector<int> roles;      // индексы классов симулятора (включая стойки Монаха) в порядке отряда
    std::vector<int> races;      // индексы рас в порядке отряда
    std::vector<bool> survived;  // выжил ли каждый из них к концу забега
};

static Result playOne(int seed, int bossId, bool smartTeamPick, bool smartItems, int buildPolicy,
                      const std::vector<int>* fixedTeam = nullptr, const Meta* meta = nullptr,
                      int raceMode = 0, const std::vector<int>* fixedRaces = nullptr) {
    Rng rng(1000 + seed);
    Deck deck(rng, 1);  // босс живёт в отдельном слоте, а не в колоде
    Dungeon dg;
    dg.placeShop(rng);  // торговец у края, как в игре
    std::array<Card, 5> hand{};
    std::array<bool, 5> has{};
    hand[4] = makeBossCard(rng, bossId);
    has[4] = true;
    auto refill = [&](int i) {
        if (i >= 4) { has[i] = false; return; }
        has[i] = !deck.empty();
        if (has[i]) hand[i] = deck.draw();
    };
    for (int i = 0; i < 4; ++i) refill(i);

    auto score = [&](const Card& c, int left) {
        if (c.type == RoomType::Boss) return left <= 3 ? 1000 : -1000;
        switch (buildPolicy) {
            case 1: return c.difficulty * 10 + (c.type == RoomType::Rest ? -50 : 0);
            case 2: return (c.type == RoomType::Rest ? 50 : 0) - c.difficulty * 10;
            default: return 0;
        }
    };
    for (int left = meta ? meta->buildPlacements() : kBasePlacements; left > 0; --left) {
        std::vector<int> order;
        for (int i = 0; i < 5; ++i) if (has[i]) order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return score(hand[a], left) > score(hand[b], left); });
        bool placed = false;
        for (int i : order) {
            struct Opt { Card c; Vec2i p; };
            std::vector<Opt> opts;
            Card c = hand[i];
            for (int rot = 0; rot < 4; ++rot, c.rotate())
                for (int y = 0; y < Dungeon::Height; ++y)
                    for (int x = 0; x < Dungeon::Width; ++x)
                        if (dg.check(c, {x, y}) == Dungeon::PlaceResult::Ok) opts.push_back({c, {x, y}});
            if (opts.empty()) continue;
            auto& o = opts[rng.range(0, (int)opts.size() - 1)];
            dg.place(o.c, o.p);
            refill(i);
            placed = true;
            break;
        }
        if (!placed) break;
    }
    if (!dg.hasBoss()) return {false, -1};
    const bool shopConn = dg.connected(dg.shopPos());

    auto roster = heroRoster();
    std::vector<Hero> squad;
    std::vector<int> squadClass;
    if (fixedTeam) {
        for (int i : *fixedTeam) { squad.push_back(classHero(i, roster)); squadClass.push_back(i); }
    } else if (smartTeamPick) {
        for (int i : smartTeam(bossId)) { squad.push_back(classHero(i, roster)); squadClass.push_back(i); }
    } else {
        std::vector<int> ids;
        for (int i = 0; i < kClassCount; ++i) ids.push_back(i);
        rng.shuffle(ids);
        for (int i = 0; i < 4 && i < static_cast<int>(ids.size()); ++i) {
            squad.push_back(classHero(ids[i], roster));
            squadClass.push_back(ids[i]);
        }
    }

    assignRaces(squad, squadClass, raceMode, rng, fixedRaces);

    RunOptions options;
    if (meta) {
        options.meta = *meta;
        for (auto& h : squad) meta->applyToHero(h);
    }
    Run run(dg, 5000 + seed, squad, options);
    bool reached = false;
    std::set<Vec2i> lateShops;
    for (int guard = 0; !run.finished() && guard < 40000; ++guard) {
        if (run.phase() == RunPhase::BossIntro) reached = true;
        switch (run.phase()) {
            case RunPhase::RestChoice: {
                const Party& p = run.party();
                if (smartItems) {  // умный игрок тратит накопленные монеты на воскрешение сильнейших павших героев
                    for (int tries = 0; tries < 4; ++tries) {
                        int dead = -1;
                        for (int i = 0; i < (int)p.heroes.size(); ++i)
                            if (!p.heroes[i].alive() &&
                                (dead < 0 || weight(p.heroes[i], Item{"", ItemKind::Weapon, 1, 1}) > weight(p.heroes[dead], Item{"", ItemKind::Weapon, 1, 1})))
                                dead = i;
                        if (dead < 0 || p.coins < run.reviveCoinCost()) break;
                        run.restRevive(dead);
                    }
                }
                if (p.totalHp() * 100 < p.totalMaxHp() * 70) {
                    run.restHeal();
                } else {
                    std::vector<int> idx;
                    for (size_t i = 0; i < p.heroes.size(); ++i) if (p.heroes[i].alive()) idx.push_back((int)i);
                    std::sort(idx.begin(), idx.end(), [&](int a, int b) { return weight(p.heroes[a], Item{"", ItemKind::Weapon, 1, 1}) > weight(p.heroes[b], Item{"", ItemKind::Weapon, 1, 1}); });
                    run.restBuff(idx);
                }
                break;
            }
            case RunPhase::BossIntro: {
                if (smartItems) {
                    distribute(run, true, rng);
                    // перед боссом тратим зелья на раненых
                    const Party& p = run.party();
                    for (int tries = 0; tries < 10; ++tries) {
                        int pb = -1, wh = -1;
                        for (int b = 0; b < (int)p.bag.size(); ++b) if (p.bag[b].kind == ItemKind::Potion) pb = b;
                        for (int h = 0; h < (int)p.heroes.size(); ++h)
                            if (p.heroes[h].alive() && p.heroes[h].hp * 100 < p.heroes[h].maxHp * 60 &&
                                (wh < 0 || p.heroes[h].hp < p.heroes[wh].hp)) wh = h;
                        if (pb < 0 || wh < 0) break;
                        run.usePotion(pb, wh);
                    }
                }
                run.beginBossFight();
                break;
            }
            case RunPhase::Fighting:
                run.step();
                break;
            case RunPhase::BossReward:
                run.claimBossRewardArtifacts();
                run.finishRunAfterBoss(true);
                break;
            case RunPhase::Shop:
                shopping(run, smartItems, rng);
                if (smartItems) distribute(run, true, rng);
                run.leaveShop();
                break;
            case RunPhase::ForgeChoice:
                if (smartItems) {
                    const Party& p = run.party();
                    for (int b = 0; b < (int)p.bag.size(); ++b) {
                        if (p.bag[b].kind == ItemKind::Potion || p.bag[b].tier >= 4) continue;
                        if (p.coins >= run.forgePrice(p.bag[b])) { run.forgeUpgrade(b); break; }
                    }
                    distribute(run, true, rng);
                }
                run.leaveForge();
                break;
            case RunPhase::EventChoice:
                // NPC всегда даёт минимум 2 варианта; первый — основной/common.
                if (!run.takeEventChoice(0)) run.takeEventChoice(1);
                if (smartItems) distribute(run, true, rng);
                break;
            case RunPhase::Exploring: {
                run.closeCombat();
                distribute(run, smartItems, rng);
                const Dungeon& d = run.dungeon();
                auto passable = [](const Room& r) { return !(r.card.type == RoomType::Boss && !r.visited); };
                std::vector<Vec2i> path;
                if (smartItems) {
                    // умный игрок откладывает торговца на конец, когда накоплены монеты
                    path = d.pathToNearest(run.partyPos(), [](const Room& r) { return !r.visited && r.card.type != RoomType::Boss && r.card.type != RoomType::Shop; }, passable);
                    if (path.empty() && run.party().coins >= 12) {
                        if (run.inShopRoom() && !lateShops.count(run.partyPos())) {
                            lateShops.insert(run.partyPos());
                            run.openShop();
                            break;
                        }
                        path = d.pathToNearest(run.partyPos(), [&](const Room& r) { return r.card.type == RoomType::Shop && !lateShops.count(r.pos); }, passable);
                        if (!path.empty() && path.size() == 1) lateShops.insert(path.back());
                    }
                } else {
                    path = d.pathToNearest(run.partyPos(), [](const Room& r) { return !r.visited && r.card.type != RoomType::Boss; }, passable);
                }
                if (path.empty())
                    path = d.pathToNearest(run.partyPos(), [](const Room& r) { return !r.visited && r.card.type == RoomType::Boss; });
                if (path.empty()) { guard = 40000; break; }
                run.move(dirTo(run.partyPos(), path.front()));
                break;
            }
            default:
                break;
        }
    }
    Result out;
    out.win = run.phase() == RunPhase::Victory;
    out.cleared = run.roomsCleared();
    out.reachedBoss = reached;
    out.shopConnected = shopConn;
    for (size_t i = 0; i < squad.size() && i < squadClass.size(); ++i) {
        out.roles.push_back(squadClass[i]);
        out.races.push_back(static_cast<int>(squad[i].race));
        out.survived.push_back(i < run.party().heroes.size() && run.party().heroes[i].alive());
    }
    return out;
}

// У боссов с призывами (скелеты Некроманта, деления Слизня) залп Лучника бьёт
// сразу двух врагов. В проценте побед это не всегда видно на малой выборке,
// поэтому при выборе состава для таких боссов добавляем Лучнику бонус.
static bool bossHasAdds(int boss) { return boss == BossNecro || boss == BossSlime; }
static constexpr double kArcherAddsBonus = 10.0;

// Перебор всех C(17,4) = 2380 составов отряда для каждого босса (умная раздача предметов).
static void searchTeams(int games, int policy, int requireRole = -1) {
    auto roster = heroRoster();
    for (int boss = 0; boss < kBossCount; ++boss) {
        double best = -1, bestRaw = 0, worst = 101, sum = 0;
        std::vector<int> bestT, worstT;
        int n = 0;
        for (int a = 0; a < kClassCount; ++a)
            for (int b = a + 1; b < kClassCount; ++b)
                for (int c = b + 1; c < kClassCount; ++c)
                    for (int d = c + 1; d < kClassCount; ++d) {
                        std::vector<int> team = {a, b, c, d};
                        if (requireRole >= 0 && std::find(team.begin(), team.end(), requireRole) == team.end()) continue;
                        int w = 0, p = 0;
                        for (int g = 0; g < games; ++g) {
                            Result r = playOne(g * 8 + boss, boss, false, true, policy, &team, nullptr, 1);
                            if (r.cleared < 0) continue;
                            ++p;
                            if (r.win) ++w;
                        }
                        double pct = 100.0 * w / std::max(1, p);
                        bool archer = false;
                        for (int id : team) if (id == static_cast<int>(Role::Archer) || id == kCrossbowmanClass) archer = true;
                        const double score = pct + (archer && bossHasAdds(boss) ? kArcherAddsBonus : 0.0);
                        sum += pct; ++n;
                        if (score > best) { best = score; bestRaw = pct; bestT = team; }
                        if (pct < worst) { worst = pct; worstT = team; }
                    }
        auto name = [&](const std::vector<int>& t) { std::string s; for (int i : t) s += className(i, roster) + " "; return s; };
        std::printf("%-18s лучший %5.1f%% (оценка %5.1f) [%s] худший %5.1f%% [%s] средний %5.1f%%\n", bossInfo(boss).name.c_str(),
                    bestRaw, best, name(bestT).c_str(), worst, name(worstT).c_str(), sum / n);
        std::string ids;
        for (size_t i = 0; i < bestT.size(); ++i) ids += (i ? ", " : "") + std::to_string(bestT[i]);
        std::printf("        case %d: return {%s};  // %s\n", boss, ids.c_str(), name(bestT).c_str());
    }
}

// Вклад каждого улучшения «Наследия» на максимальном уровне (наивная и умная игра).
static void metaImpact(int games, int policy) {
    auto rate = [&](bool smart, const Meta* meta) {
        int w = 0, p = 0;
        for (int g = 0; g < games; ++g) {
            Result r = playOne(g, g % kBossCount, smart, smart, policy, nullptr, meta, 1);
            if (r.cleared < 0) continue;
            ++p;
            if (r.win) ++w;
        }
        return 100.0 * w / std::max(1, p);
    };
    const double base0 = rate(false, nullptr), base1 = rate(true, nullptr);
    std::printf("Без Наследия: наивно %.1f%%, умно %.1f%%\n\n", base0, base1);
    for (int u = 0; u < kUpgradeCount; ++u) {
        Meta m;
        m.level[u] = upgradeInfo(u).maxLevel;
        std::printf("  %-22s (макс. ур.%d)  наивно %+5.1f  умно %+5.1f\n", upgradeInfo(u).name.c_str(), upgradeInfo(u).maxLevel,
                    rate(false, &m) - base0, rate(true, &m) - base1);
    }
}

// Вклад каждой расы на примере умного отряда: Воин получает проверяемую расу,
// остальные герои - свои обычные расы. Показывает, какие расы сильнее/слабее.
static void raceImpact(int games, int policy) {
    const int g = std::max(200, games / 10);
    const std::vector<int> team = {0, 1, 2, 7};  // Воин Маг Жрица Друид
    std::vector<int> races(4);
    for (size_t i = 0; i < team.size(); ++i) races[i] = preferredRace(team[i]);

    struct RaceRate { double win = 0, survived = 0; };
    auto rate = [&](const std::vector<int>& fixed) {
        int w = 0, s = 0, p = 0;
        for (int seed = 0; seed < g; ++seed) {
            Result r = playOne(seed, seed % kBossCount, true, true, policy, &team, nullptr, 3, &fixed);
            if (r.cleared < 0) continue;
            ++p;
            if (r.win) ++w;
            if (!r.survived.empty() && r.survived[0]) ++s;  // проверяем выживаемость Воина с тестируемой расой
        }
        RaceRate out;
        out.win = 100.0 * w / std::max(1, p);
        out.survived = 100.0 * s / std::max(1, p);
        return out;
    };

    const RaceRate base = rate(races);
    std::printf("Расы: отряд Воин/Маг/Жрица/Друид, партий на расу: %d, база %5.1f%% / %5.1f%%\n",
                g, base.win, base.survived);
    std::printf("  %s  %s  %s  %s\n", padUtf8("раса", 22).c_str(), "победы", "выжил Воин", "к базе");
    for (int race = 0; race < kRaceCount; ++race) {
        std::vector<int> cur = races;
        cur[0] = race;
        const RaceRate st = rate(cur);
        std::printf("  %s  %5.1f%%  %9.1f%%  %+6.1f\n",
                    padUtf8(std::string(raceInfo(static_cast<Race>(race)).name), 22).c_str(),
                    st.win, st.survived, st.win - base.win);
    }
}

int main(int argc, char** argv) {
    dc::enableUtf8Console();
    int games = argc > 1 ? std::atoi(argv[1]) : 3000;  // партий на ячейку
    int policy = argc > 2 ? std::atoi(argv[2]) : 0;
    if (argc > 3 && std::string(argv[3]) == "search")
    { searchTeams(games, policy, argc > 4 ? std::atoi(argv[4]) : -1); return 0; }
    if (argc > 3 && std::string(argv[3]) == "impact") { metaImpact(games, policy); return 0; }
    if (argc > 3 && std::string(argv[3]) == "races") { raceImpact(games, policy); return 0; }
    // «smart» — только умный отряд + умная раздача (без наивных режимов), быстрый прогон баланса
    const bool smartOnly = argc > 3 && std::string(argv[3]) == "smart";
    // argv[4]: прокачка «Наследия»: 0 - нет, 1 - половина уровней, 2 - максимум
    const int metaMode = argc > 4 ? std::atoi(argv[4]) : (argc > 3 && !smartOnly ? std::atoi(argv[3]) : 0);
    Meta metaCfg;
    for (int u = 0; u < kUpgradeCount; ++u)
        metaCfg.level[u] = metaMode == 0 ? 0 : metaMode == 1 ? (upgradeInfo(u).maxLevel + 1) / 2 : upgradeInfo(u).maxLevel;
    const Meta* metaPtr = metaMode == 0 ? nullptr : &metaCfg;
    const char* policyNames[3] = {"случайная расстановка комнат", "жадная (только сложные)", "осторожная (лёгкие + отдых)"};
    std::printf("Расстановка: %s, партий на ячейку: %d, прокачка Наследия: %s\n\n", policyNames[policy], games,
                metaMode == 0 ? "нет" : metaMode == 1 ? "половина" : "максимум");

    struct Cfg { const char* name; bool team, items; };
    const Cfg cfgs[4] = {
        {"наивно: случайный отряд, случайные предметы ", false, false},
        {"отряд под босса, предметы случайно          ", true, false},
        {"случайный отряд, умная раздача предметов    ", false, true},
        {"отряд под босса + умная раздача             ", true, true},
    };
    int wins[4][kBossCount] = {};
    int reach[4] = {};
    int shopSeen[4] = {};
    int shopPlayed[4] = {};
    int played[4][kBossCount] = {};
    int classPlayed[4][kClassCount] = {};
    int classWins[4][kClassCount] = {};
    int classSurvived[4][kClassCount] = {};
    int racePlayed[4][kRaceCount] = {};
    int raceWins[4][kRaceCount] = {};
    int raceSurvived[4][kRaceCount] = {};
    for (int c = smartOnly ? 3 : 0; c < 4; ++c)
        for (int g = 0; g < games; ++g) {
            int boss = g % kBossCount;
            Result r = playOne(g, boss, cfgs[c].team, cfgs[c].items, policy, nullptr, metaPtr,
                               cfgs[c].items ? 1 : 2);
            if (r.cleared < 0) continue;  // босс не удалось разместить
            ++played[c][boss];
            if (r.win) ++wins[c][boss];
            if (r.reachedBoss) ++reach[c];
            ++shopPlayed[c];
            if (r.shopConnected) ++shopSeen[c];
            for (size_t i = 0; i < r.roles.size() && i < r.survived.size(); ++i) {
                const int cls = r.roles[i];
                if (cls < 0 || cls >= kClassCount) continue;
                ++classPlayed[c][cls];
                if (r.win) ++classWins[c][cls];
                if (r.survived[i]) ++classSurvived[c][cls];
            }
            for (size_t i = 0; i < r.races.size() && i < r.survived.size(); ++i) {
                const int race = r.races[i];
                if (race < 0 || race >= kRaceCount) continue;
                ++racePlayed[c][race];
                if (r.win) ++raceWins[c][race];
                if (r.survived[i]) ++raceSurvived[c][race];
            }
        }
    for (int c = smartOnly ? 3 : 0; c < 4; ++c) {
        int w = 0, p = 0;
        for (int b = 0; b < kBossCount; ++b) { w += wins[c][b]; p += played[c][b]; }
        std::printf("%s  победы: %5.1f%%  дошли до босса: %5.1f%%  торговец подключён: %4.1f%%\n", cfgs[c].name, 100.0 * w / std::max(1, p), 100.0 * reach[c] / std::max(1, p), 100.0 * shopSeen[c] / std::max(1, shopPlayed[c]));
    }
    if (smartOnly) {
        std::printf("\nПо боссам (умный отряд + умные предметы):\n");
        for (int b = 0; b < kBossCount; ++b)
            std::printf("  %-18s %5.1f%%\n", bossInfo(b).name.c_str(),
                        100.0 * wins[3][b] / std::max(1, played[3][b]));
    } else {
        std::printf("\nПо боссам (наивно / умно):\n");
        for (int b = 0; b < kBossCount; ++b)
            std::printf("  %-18s %5.1f%% / %5.1f%%\n", bossInfo(b).name.c_str(),
                        100.0 * wins[0][b] / std::max(1, played[0][b]), 100.0 * wins[3][b] / std::max(1, played[3][b]));
    }

    const auto roster = heroRoster();
    std::printf("\nПо классам (победы / выжил, %% от забегов с этим классом в отряде):\n");
    struct Row { int cls; double rate[4]; };
    std::vector<Row> rows;
    for (int cls = 0; cls < kClassCount; ++cls) {
        Row row{cls, {-1, -1, -1, -1}};
        for (int c = 0; c < 4; ++c)
            if (classPlayed[c][cls] > 0) row.rate[c] = 100.0 * classWins[c][cls] / classPlayed[c][cls];
        rows.push_back(row);
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.rate[3] > b.rate[3]; });
    auto cell = [&](int c, int cls) {
        if (classPlayed[c][cls] == 0) return std::string("-");
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%4.1f%% / %4.1f%%",
                      100.0 * classWins[c][cls] / classPlayed[c][cls],
                      100.0 * classSurvived[c][cls] / classPlayed[c][cls]);
        return std::string(buf);
    };
    if (smartOnly) {
        std::printf("  %s\n", padUtf8("класс", 16).c_str());
        for (const auto& row : rows)
            std::printf("  %s  %s\n", padUtf8(className(row.cls, roster), 16).c_str(), cell(3, row.cls).c_str());
    } else {
        const char* heads[5] = {"класс", "наивная", "отряд под босса", "умные предметы", "всё умное"};
        for (int i = 0; i < 5; ++i) std::printf("  %s", padUtf8(heads[i], 16).c_str());
        std::printf("\n");
        for (const auto& row : rows) {
            std::printf("  %s", padUtf8(className(row.cls, roster), 16).c_str());
            for (int c = 0; c < 4; ++c) std::printf("  %s", padUtf8(cell(c, row.cls), 16).c_str());
            std::printf("\n");
        }
    }

    std::printf("\nПо расам (победы / выжил, %% от забегов с этой расой в отряде):\n");
    if (smartOnly)
        std::printf("  умный режим подбирает расу под класс, поэтому часть рас не встречается\n");
    struct RaceRow { int race; double rate[4]; };
    std::vector<RaceRow> raceRows;
    for (int race = 0; race < kRaceCount; ++race) {
        RaceRow row{race, {-1, -1, -1, -1}};
        for (int c = 0; c < 4; ++c)
            if (racePlayed[c][race] > 0)
                row.rate[c] = 100.0 * raceWins[c][race] / racePlayed[c][race];
        raceRows.push_back(row);
    }
    std::stable_sort(raceRows.begin(), raceRows.end(), [](const RaceRow& a, const RaceRow& b) { return a.rate[3] > b.rate[3]; });
    auto raceCell = [&](int c, int race) {
        if (racePlayed[c][race] == 0) return std::string("-");
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%4.1f%% / %4.1f%%",
                      100.0 * raceWins[c][race] / racePlayed[c][race],
                      100.0 * raceSurvived[c][race] / racePlayed[c][race]);
        return std::string(buf);
    };
    auto raceName = [](int race) { return std::string(raceInfo(static_cast<Race>(race)).name); };
    if (smartOnly) {
        std::printf("  %s  %s\n", padUtf8("раса", 18).c_str(), "победы / выжил");
        for (const auto& row : raceRows)
            std::printf("  %s  %s\n", padUtf8(raceName(row.race), 18).c_str(), raceCell(3, row.race).c_str());
    } else {
        const char* heads[5] = {"раса", "наивная", "отряд под босса", "умные предметы", "всё умное"};
        for (int i = 0; i < 5; ++i) std::printf("  %s", padUtf8(heads[i], 18).c_str());
        std::printf("\n");
        for (const auto& row : raceRows) {
            std::printf("  %s", padUtf8(raceName(row.race), 18).c_str());
            for (int c = 0; c < 4; ++c) std::printf("  %s", padUtf8(raceCell(c, row.race), 18).c_str());
            std::printf("\n");
        }
    }
}
