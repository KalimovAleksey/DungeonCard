#include "Run.h"
#include <iomanip>
#include <sstream>
#include "Util.h"

namespace dc {

Run::Run(const Dungeon& dungeon, uint32_t seed, std::vector<Hero> heroes, RunOptions options)
    : dungeon_(dungeon),
      party_(heroes.empty() ? Party() : Party(std::move(heroes))),
      rng_(seed),
      pos_(dungeon.startPos()),
      meta_(options.meta),
      artifacts_(std::max(0, options.artifacts)) {
    say("Отряд входит в подземелье. WASD - идти, I - инвентарь.");
    for (const auto& h : party_.heroes) squad_.push_back(h.role);
    died_.assign(party_.heroes.size(), false);

    // Наследие: стартовые монеты и зелья («Дар предков»: 1 или 2 зелья).
    party_.coins = meta_.startCoins();
    const int gifts = meta_.provisions();
    for (int i = 0; i < std::min(2, gifts); ++i) party_.bag.push_back(makePotion(1));
    if (gifts > 0) say(fmt("Дар предков: в рюкзаке %d зелья.", std::min(2, gifts)));
    updateLosses();
}

Run::Run(const Dungeon& dungeon, uint32_t seed, Party party, int floor, RunOptions options)
    : dungeon_(dungeon), party_(std::move(party)), rng_(seed), pos_(dungeon.startPos()),
      meta_(options.meta), artifacts_(std::max(0, options.artifacts)), floor_(std::max(1, floor)) {
    for (const auto& h : party_.heroes) squad_.push_back(h.role);
    died_.assign(party_.heroes.size(), false);
    if (floor_ == 1) {
        party_.coins += meta_.startCoins();
        const int gifts = meta_.provisions();
        for (int i = 0; i < std::min(2, gifts); ++i) party_.bag.push_back(makePotion(1));
    }
    say(fmt("Этаж %d. Отряд входит в подземелье.", floor_));
    updateLosses();
}

// Фиксируем каждого, кто хоть раз пал (воскрешённый остаётся в списке потерь).
void Run::updateLosses() {
    for (size_t i = 0; i < party_.heroes.size() && i < died_.size(); ++i)
        if (!party_.heroes[i].alive()) died_[i] = true;
}

int Run::casualties() const {
    int n = 0;
    for (bool d : died_) n += d ? 1 : 0;
    return n;
}

RunSummary Run::summary() const {
    RunSummary s;
    s.victory = phase_ == RunPhase::Victory;
    s.bossId = fightBoss_;
    s.floor = floor_;
    s.squad = squad_;
    s.casualties = casualties();
    s.aliveAtEnd = party_.aliveCount();
    s.bossRewarded = bossRewardedRecorded_;
    return s;
}

void Run::say(const std::string& s) {
    log_.push_back(s);
    if (log_.size() > 400) log_.erase(log_.begin(), log_.begin() + 100);
}

// ------------------------------------------------------------- движение

bool Run::move(Dir d) {
    if (phase_ != RunPhase::Exploring || combat_) return false;
    if (!dungeon_.linked(pos_, d)) return false;
    pos_ = pos_ + dirDelta(d);
    enterRoom(pos_);
    return true;
}

void Run::enterRoom(Vec2i p) {
    Room* r = dungeon_.roomAt(p);
    if (!r) return;
    if (r->card.type == RoomType::Event) {  // Событие: встреча с NPC (одноразовое)
        if (r->eventUsed) {
            return;  // NPC одноразовый: повторный вход без нового знакомства.
        }
        r->eventUsed = true;
        r->visited = true;
        makeEventChoices();
        say(fmt("Событие: %s.", eventResult_.title.c_str()));
        phase_ = RunPhase::EventChoice;
        return;
    }
    if (r->card.type == RoomType::Shop) {  // к торговцу можно возвращаться
        if (!r->visited) {
            r->visited = true;
            stocks_[p] = makeShopStock(rng_, 5, meta_.shopDiscountPct());
            say("Торговец! Покупай вещи за монеты.");
        } else {
            say("Снова у торговца.");
        }
        phase_ = RunPhase::Shop;
        return;
    }
    if (r->card.type == RoomType::Forge) {  // в кузницу можно возвращаться
        if (!r->visited) {
            r->visited = true;
            say("Кузница! Выбери предмет в рюкзаке для улучшения.");
        } else {
            say("Снова у кузницы.");
        }
        phase_ = RunPhase::ForgeChoice;
        return;
    }
    if (r->visited) return;
    r->visited = true;
    const int d = r->card.difficulty;
    say(fmt("Вход: %s (сложность %d)", roomTypeName(r->card.type), d));

    switch (r->card.type) {
        case RoomType::Combat:
            if (r->card.elite) {
                const int tier = std::min(3, d + 1);  // элита ценнее обычного боя, но тир 4 остаётся за боссом
                say("ЭЛИТА: элитный маг, вор и стража!");
                startFight(makeEliteEnemies(d, rng_, meta_.coinBonusPct()), tier, -1, true);
            } else {
                startFight(makeEnemies(d, rng_, meta_.coinBonusPct()), d, -1);
            }
            break;
        case RoomType::Treasure:
            if (d >= 2) {
                say("Сокровище охраняют!");
                startFight(makeEnemies(d - 1, rng_, meta_.coinBonusPct()), d, -1);
            } else {
                ++cleared_;
                giveLoot(d);
            }
            break;
        case RoomType::Trap:
            resolveTrap(d);
            break;
        case RoomType::Rest:
            phase_ = RunPhase::RestChoice;
            freeReviveUsed_ = false;
            say("Привал! Лечение группы или усиление двух героев?");
            break;
        case RoomType::Boss:
            pendingBoss_ = r->card.bossId >= 0 ? r->card.bossId : 0;
            phase_ = RunPhase::BossIntro;
            say(fmt("Логово босса: %s. Подготовь отряд!", bossInfo(pendingBoss_).name.c_str()));
            break;
        
        default:
            break;
    }
}
namespace {

std::vector<int> livingIndexes(const Party& p) {
    std::vector<int> out;
    for (size_t i = 0; i < p.heroes.size(); ++i)
        if (p.heroes[i].alive()) out.push_back(static_cast<int>(i));
    return out;
}

Item cursedRelic(Rng& rng, ItemKind kind, Role role, int penalty) {
    Item it = rollLootOfKind(rng, kind, 3);   // всегда 3 звезды
    it.name = std::string("Кость ") + roleTitle(role) + " (проклятая)";
    if (kind == ItemKind::Weapon) it.eventPenaltyAtk = penalty;
    else if (kind == ItemKind::Armor) it.eventPenaltyDef = penalty;
    return it;
}

}  // namespace

const std::vector<EventChoice>& Run::eventChoices() const { return eventChoices_; }

int Run::takePlacementBonus() {
    const int v = pendingPlacementBonus_;
    pendingPlacementBonus_ = 0;
    return v;
}

void Run::makeEventChoices() {
    eventChoices_.clear();
    eventResult_ = EventResult{};

    static const EventKind kinds[7] = {
        EventKind::LostHero, EventKind::BloodyAltar, EventKind::SkeletonRemains, EventKind::MimicChest,
        EventKind::TalkingRaven, EventKind::CursedBook, EventKind::MonsterChef,
    };
    const EventKind kind = kinds[rng_.range(0, 6)];
    eventResult_.kind = kind;

    auto add = [&](int param, const std::string& name, const std::string& desc) {
        EventChoice c;
        c.id = static_cast<int>(eventChoices_.size()) + 1;
        c.param = param;
        c.name = name;
        c.desc = desc;
        eventChoices_.push_back(c);
    };
    const std::vector<int> alive = livingIndexes(party_);

    switch (kind) {
        case EventKind::LostHero: {
            eventResult_.title = "Потерявшийся герой";
            // Замену выбираем сразу: игрок должен видеть, кто именно придёт,
            // а не узнавать это только после нажатия кнопки.
            const std::vector<Hero> roster = heroRoster();
            Hero found = roster[rng_.range(0, static_cast<int>(roster.size()) - 1)];
            found.name = "Найденный " + found.name;
            found.baseHp += (floor_ - 1) * 4;
            found.baseAtk += (floor_ - 1);
            found.baseDef += (floor_ - 1) / 2;
            found.hp = found.maxHp = found.baseHp;
            found.recalc();
            // Найденный герой всегда получает самую подходящую под роль расу.
            setHeroRace(found, static_cast<int>(preferredRaceFor(found.role, found.stance)));
            eventResult_.replacementRole = static_cast<int>(found.role);
            eventResult_.replacementName = found.name;
            eventResult_.replacementRace = static_cast<int>(found.race);
            const std::string forecast =
                fmt("%s (%s): %d ЗДР, %d АТК, %d ЗАЩ", found.name.c_str(), raceInfo(found.race).name,
                    found.maxHp, found.atk, found.def);
            eventResult_.story =
                "У тропы сидит воин, отставший от своей группы. Он готов занять место любого из ваших.";
            for (int idx : alive)
                add(idx, "Заменить " + party_.heroes[idx].name + " на " + found.name,
                    "Новый герой: " + forecast + ". Вещи и баффы перейдут к нему.");
            if (alive.size() < 2) add(-1, "Оставить отряд", "Никого не менять.");
            add(-1, "Отказаться", "Пройти мимо, не меняя состав.");
            break;
        }

        case EventKind::BloodyAltar:
            eventResult_.title = "Кровавый алтарь";
            eventResult_.story = "Камень требует крови. Живые герои заплатят частью здоровья.";
            add(0, "Пожертвовать кровью", "Каждый живой теряет до 15% ЗДР, но получает +2 АТК и +1 ЗАЩ.");
            add(1, "Забрать монеты с алтаря", fmt("+%d монет без усиления.", coinGain(15)));
            break;

        case EventKind::SkeletonRemains:
            eventResult_.title = "Скелеты героев";
            eventResult_.story = "В нише лежат останки воинов. Их вещи сильны, но прокляты.";
            add(0, "Взять оружие", "Оружие 3 тира под героя, но -2 АТК. Снимается в кузнице за 5 монет.");
            add(1, "Взять доспех", "Броня 3 тира, но -2 ЗАЩ. Снимается в кузнице за 5 монет.");
            add(2, "Не трогать", "Оставить кости в покое.");
            break;

        case EventKind::MimicChest:
            eventResult_.title = "Сундук-мимик";
            eventResult_.story = "Ящик вдруг вздохнул и открыл зубастую пасть. Вор может усыпить его.";
            if (party_.findAlive(Role::Rogue))
                add(0, "Вор обезвреживает", fmt("Без боя: добыча 3 тира и +%d монет.", coinGain(20)));
            add(1, "Открыть силой", "Бой с мимиком 3 звезды, добыча 3 тира.");
            add(2, "Обойти стороной", "Ни боя, ни добычи.");
            break;

        case EventKind::TalkingRaven:
            eventResult_.title = "Говорящий ворон";
            eventResult_.story = "Ворон каркает: «Покорми меня — подскажу, где поставить ещё одну комнату».";
            add(0, "Покормить ворона", "+1 размещение комнаты на следующем этаже.");
            add(1, "Уйти", fmt("+%d монет мелочи с ветки.", coinGain(10)));
            break;

        case EventKind::CursedBook:
            eventResult_.title = "Проклятая книга";
            eventResult_.story = "Книга перелистывается сама. Знания даются легко, но память стирается.";
            add(0, "Прочесть вслух", "Всем живым +3 АТК и -2 ЗАЩ до конца забега.");
            add(1, "Забрать с собой", "+1 артефакт, но -10 монет.");
            add(2, "Закрыть и уйти", "Ничего не менять.");
            break;

        case EventKind::MonsterChef:
            eventResult_.title = "Странный суп";
            eventResult_.story =
                "У костра сидит дворф. Рядом эльфийка, человек и полурослик варят странный суп "
                "в большом щите. Дворф протягивает вам ложку.";
            add(0, "Попробовать странный суп",
                "40% - лечение 20% макс. ЗДР, 20% - +3 к макс. ЗДР, "
                "25% - лёгкое отравление, 15% - тяжёлое. Отравление не смертельно.");
            add(1, "Пройти мимо", "Не рисковать и не пробовать варево.");
            break;
    }
}

bool Run::takeEventChoice(int choiceIdx) {
    if (phase_ != RunPhase::EventChoice || choiceIdx < 0 || choiceIdx >= static_cast<int>(eventChoices_.size()))
        return false;
    const EventChoice c = eventChoices_[choiceIdx];
    const std::vector<int> alive = livingIndexes(party_);

    auto healAll = [&](int pct) {
        for (Hero& h : party_.heroes)
            if (h.alive()) h.hp = std::min(h.maxHp, h.hp + h.maxHp * pct / 100);
    };
    auto hurtAll = [&](int pct) {
        for (Hero& h : party_.heroes)
            if (h.alive()) h.hp = std::max(1, h.hp - std::max(1, h.maxHp * pct / 100));
    };
    auto buffAll = [&](int atk, int def) {
        for (size_t i = 0; i < party_.heroes.size(); ++i)
            if (party_.heroes[i].alive()) party_.buff(static_cast<int>(i), atk, def);
    };

    switch (eventResult_.kind) {
        case EventKind::LostHero: {
            if (c.param < 0 || c.param >= static_cast<int>(party_.heroes.size()) || !party_.heroes[c.param].alive()) {
                say("Событие: отряд остался как есть.");
                break;
            }
            const std::string oldName = party_.heroes[c.param].name;
            const std::vector<Hero> roster = heroRoster();
            Hero found;
            bool haveFound = false;
            // Замена уже показана игроку при появлении события - берём ровно её.
            if (eventResult_.replacementRole >= 0) {
                for (const Hero& candidate : roster) {
                    if (static_cast<int>(candidate.role) == eventResult_.replacementRole) {
                        found = candidate;
                        haveFound = true;
                        break;
                    }
                }
            }
            if (!haveFound) found = roster[rng_.range(0, static_cast<int>(roster.size()) - 1)];
            found.name = eventResult_.replacementName.empty() ? "Найденный " + found.name
                                                              : eventResult_.replacementName;
            found.baseHp += (floor_ - 1) * 4;
            found.baseAtk += (floor_ - 1);
            found.baseDef += (floor_ - 1) / 2;
            found.weapon = party_.heroes[c.param].weapon;
            found.armor = party_.heroes[c.param].armor;
            found.relic = party_.heroes[c.param].relic;
            found.buffAtk = party_.heroes[c.param].buffAtk;
            found.buffDef = party_.heroes[c.param].buffDef;
            found.hp = found.maxHp = found.baseHp;
            found.recalc();
            // Раса зафиксирована при появлении события; для старых сейвов без
            // неё подбираем ту же самую подходящую расу.
            int raceId = eventResult_.replacementRace;
            if (raceId < 0 || raceId >= kRaceCount)
                raceId = static_cast<int>(preferredRaceFor(found.role, found.stance));
            setHeroRace(found, raceId);
            found.hp = found.maxHp;  // найденный герой приходит полным
            party_.heroes[c.param] = found;
            if (c.param < static_cast<int>(squad_.size())) squad_[c.param] = found.role;
            if (c.param < static_cast<int>(died_.size())) died_[c.param] = false;
            say(fmt("Событие: %s (%s) занял место %s.", found.name.c_str(), raceInfo(found.race).name,
                    oldName.c_str()));
            break;
        }

        case EventKind::BloodyAltar:
            if (c.param == 0) {
                for (Hero& h : party_.heroes)
                    if (h.alive()) h.hp = std::max(1, h.hp - h.maxHp * 15 / 100);
                buffAll(2, 1);
                say("Событие: алтарь забрал кровь, отряд стал сильнее (+2 АТК, +1 ЗАЩ).");
            } else {
                const int coins = coinGain(15);
                party_.coins += coins;
                say(fmt("Событие: монеты с алтаря: +%d.", coins));
            }
            break;

        case EventKind::SkeletonRemains:
            if (c.param == 0 || c.param == 1) {
                if (alive.empty()) {
                    say("Событие: некому взять вещь.");
                    break;
                }
                const Role role = party_.heroes[alive[rng_.range(0, static_cast<int>(alive.size()) - 1)]].role;
                const Item it = cursedRelic(rng_, c.param == 0 ? ItemKind::Weapon : ItemKind::Armor, role, -2);
                party_.bag.push_back(it);
                newLoot_ = true;
                say(fmt("Событие: найдена вещь: %s.", it.name.c_str()));
            } else {
                say("Событие: кости оставлены в покое.");
            }
            break;

        case EventKind::MimicChest:
            if (c.param == 0) {
                giveLoot(3);
                const int coins = coinGain(20);
                party_.coins += coins;
                say(fmt("Событие: Вор усыпил мимика. Добыча 3 тира и +%d монет.", coins));
            } else if (c.param == 1) {
                Enemy chest;
                chest.name = "Сундук-мимик";
                chest.maxHp = chest.hp = 58;
                chest.atk = 14;
                chest.def = 4;
                chest.spd = 3;
                chest.coins = greedCoinGain(22);  // Greed учитываем сразу; Лучник — при награде
                chest.size = 100;
                chest.slot = 1;
                say("Событие: мимик нападает!");
                startFight({chest}, 3, -1);
            } else {
                say("Событие: сундук остался стоять.");
            }
            break;

        case EventKind::TalkingRaven:
            if (c.param == 0) {
                pendingPlacementBonus_ += 1;
                say("Событие: ворон обещает +1 комнату на следующем этаже.");
            } else {
                const int coins = coinGain(10);
                party_.coins += coins;
                say(fmt("Событие: мелочь с ветки: +%d монет.", coins));
            }
            break;

        case EventKind::CursedBook:
            if (c.param == 0) {
                buffAll(3, -2);
                say("Событие: знания дались ценой памяти: +3 АТК, -2 ЗАЩ.");
            } else if (c.param == 1) {
                grantArtifacts(1);
                party_.coins = std::max(0, party_.coins - 10);
                say("Событие: книга забрана: +1 артефакт, -10 монет.");
            } else {
                say("Событие: книга закрыта.");
            }
            break;

        case EventKind::MonsterChef:
            if (c.param != 0) {
                say("Событие: отряд прошёл мимо странного супа.");
                break;
            }
            {
                const int roll = rng_.range(1, 100);
                if (roll <= 40) {
                    // 40%: сытный суп лечит на 20% максимального здоровья.
                    healAll(20);
                    say("Событие: суп оказался сытным - отряд лечится на 20% макс. ЗДР.");
                } else if (roll <= 60) {
                    // 20%: в супе что-то полезное - +3 к максимальному здоровью.
                    for (Hero& h : party_.heroes)
                        if (h.alive()) {
                            h.baseHp += 3;
                            h.recalc();
                        }
                    say("Событие: странный суп укрепил отряд: +3 к макс. ЗДР.");
                } else if (roll <= 85) {
                    // 25%: лёгкое отравление, не смертельное.
                    hurtAll(20);
                    say("Событие: суп слегка отравлен - отряд теряет 20% ЗДР (не смертельно).");
                } else {
                    // 15%: тяжёлое отравление, но до смерти не доводит.
                    hurtAll(40);
                    say("Событие: суп сильно отравлен - отряд теряет 40% ЗДР (не смертельно).");
                }
            }
            break;
    }

    eventChoices_.clear();
    eventResult_ = EventResult{};
    if (phase_ == RunPhase::EventChoice) phase_ = RunPhase::Exploring;
    return true;
}

bool Run::inForgeRoom() const {
    const Room* r = dungeon_.roomAt(pos_);
    return r && r->card.type == RoomType::Forge;
}

bool Run::openForge() {
    if (phase_ != RunPhase::Exploring || combat_ || !inForgeRoom()) return false;
    phase_ = RunPhase::ForgeChoice;
    return true;
}

// ------------------------------------------------------------------ бой

void Run::startFight(std::vector<Enemy> enemies, int lootTier, int bossId, bool elite) {
    pendingTier_ = lootTier;
    fightBoss_ = bossId;
    pendingElite_ = elite;
    ++fightId_;
    combat_ = std::make_unique<Combat>(party_, std::move(enemies), rng_, bossId, floor_);
    combat_->setDamageReduction(meta_.damageReducePct());
    phase_ = RunPhase::Fighting;
}

void Run::beginBossFight() {
    if (phase_ != RunPhase::BossIntro) return;
    say("Бой с боссом начался!");
    startFight({makeBoss(pendingBoss_)}, 4, pendingBoss_);
}

void Run::step() {
    if (phase_ != RunPhase::Fighting || !combat_) return;
    combat_->step(log_);
    updateLosses();
    int gained = 0;  // монеты с убитых врагов
    for (const auto& a : combat_->events())
        for (const auto& h : a.hits)
            if (!h.targetHero && !h.heal) gained += h.coins;
    if (gained > 0) {
        // «Охотник за трофеями» уже учтён в e.coins при создании врага,
        // поэтому здесь добавляем только бонус живого Лучника/Арбалетчика.
        gained = archerCoinGain(gained);
        party_.coins += gained;
        say(fmt("Монеты: +%d (всего %d)", gained, party_.coins));
    }
    if (combat_->finished()) {
        party_.clearCombatBuffs();
        if (combat_->heroesWon()) {
            onFightWon();
        } else {
            phase_ = RunPhase::Defeat;
            say("Отряд повержен. Поход окончен.");
        }
    }
}

void Run::closeCombat() {
    if (combat_ && phase_ == RunPhase::Exploring) combat_.reset();
}

void Run::onFightWon() {
    ++cleared_;
    // combat_ остаётся живым, чтобы интерфейс показал последний удар; закроется через closeCombat().
    if (fightBoss_ >= 0) {
        say(fmt("%s повержен! Выбери награду.", bossInfo(fightBoss_).name.c_str()));
        bossReward_.clear();
        bossRewardClaimed_ = false;
        for (int i = 0; i < 3; ++i) {
            Item it;
            for (int attempt = 0; attempt < 20; ++attempt) {
                it = rollLoot(rng_, 4);
                bool dup = false;
                for (const auto& o : bossReward_)
                    if (o.name == it.name && o.kind == it.kind && o.power == it.power && o.relic == it.relic) dup = true;
                if (!dup) break;
            }
            bossReward_.push_back(it);
        }
        phase_ = RunPhase::BossReward;
        return;
    }
    say("Враги разбиты.");
    giveLoot(pendingTier_);
    if (pendingElite_) {
        pendingElite_ = false;
        ++artifacts_;
        const int bonus = coinGain(12);
        party_.coins += bonus;
        say(fmt("Элита повержена: +1 артефакт и +%d монет.", bonus));
    }
    phase_ = RunPhase::Exploring;
}

bool Run::claimBossRewardItem(int index) {
    if (phase_ != RunPhase::BossReward || bossRewardClaimed_) return false;
    if (index < 0 || index >= static_cast<int>(bossReward_.size())) return false;
    party_.bag.push_back(bossReward_[index]);
    bossRewardClaimed_ = true;
    say(fmt("Награда за босса: %s.", bossReward_[index].name.c_str()));
    return true;
}

bool Run::claimBossRewardArtifacts() {
    if (phase_ != RunPhase::BossReward || bossRewardClaimed_) return false;
    artifacts_ += 3;
    bossRewardClaimed_ = true;
    say("Награда за босса: +3 артефакта.");
    return true;
}

void Run::finishRunAfterBoss(bool victory) {
    if (phase_ != RunPhase::BossReward || !bossRewardClaimed_) return;
    phase_ = victory ? RunPhase::Victory : RunPhase::Exploring;
    if (victory) say("Забег завершён победой.");
}

// ------------------------------------------------------------- события

void Run::giveLoot(int tier) {
    Item it = rollLoot(rng_, tier);
    party_.bag.push_back(it);
    loot_.push_back(it);
    newLoot_ = true;
    say(fmt("Добыча ур.%d: %s (%s)", tier, it.name.c_str(), itemBonusText(it).c_str()));
}

void Run::resolveTrap(int d) {
    // Ловушка - это риск с наградой: добыча на тир выше (тир 4 остаётся за боссом)
    // плюс монеты. Любой отряд может заметить её и снизить урон; живой Вор замечает
    // всегда и обезвреживает полностью.
    const bool rogue = party_.findAlive(Role::Rogue) != nullptr;
    const bool assassin = party_.findAlive(Role::Assassin) != nullptr;
    const bool noticed = rogue || assassin || rng_.range(1, 100) <= kTrapNoticePct;
    int pct = noticed ? 50 : 100;
    if (rogue) {
        pct = 0;
        say("Вор обезвредил ловушку: урона нет.");
    } else if (assassin) {
        say("Ассасин замечает ловушку: урон снижен до 50%.");
    } else if (noticed) {
        say(fmt("Ловушка замечена: урон снижен до %d%%.", pct));
    } else {
        say("Ловушка сработала!");
    }

    // Урон получают два РАЗНЫХ героя (один герой дважды - никогда).
    if (pct > 0) {
        std::vector<int> alive;
        for (int i = 0; i < static_cast<int>(party_.heroes.size()); ++i)
            if (party_.heroes[i].alive()) alive.push_back(i);
        rng_.shuffle(alive);
        const int dmg = std::max(1, d * 5 * pct / 100);
        for (size_t k = 0; k < alive.size() && k < 2; ++k) {
            Hero& h = party_.heroes[alive[k]];
            if (h.race == Race::Halfling) {  // ловушки не наносят ему урона
                say(fmt("%s увертывается от ловушки.", h.name.c_str()));
                continue;
            }
            h.hp -= dmg;
            say(fmt("%s: -%d%s", h.name.c_str(), dmg, h.alive() ? "" : " - пал"));
        }
    }
    updateLosses();
    if (!party_.anyAlive()) {
        phase_ = RunPhase::Defeat;
        say("Отряд погиб в ловушке.");
        return;
    }
    const int tier = std::min(3, d + 1);         // тир 4 по-прежнему только с босса
    const int coins = coinGain(d * kTrapCoinPerDifficulty);
    party_.coins += coins;
    ++cleared_;
    giveLoot(tier);
    say(fmt("Ловушка: добыча ур.%d, +%d монет.", tier, coins));
}

void Run::restHeal() {
    if (phase_ != RunPhase::RestChoice) return;
    party_.healPercent(restHealPct());
    ++cleared_;
    say(fmt("Привал: отряд восстановил %d%% здоровья.", restHealPct()));
    phase_ = RunPhase::Exploring;
}

// Гарантированное воскрешение: платим только за недостающий до 100% шанс.
// Привал при этом не заканчивается - можно выбрать лечение или усиление.
bool Run::restRevive(int heroIndex) {
    if (phase_ != RunPhase::RestChoice) return false;
    if (heroIndex < 0 || heroIndex >= static_cast<int>(party_.heroes.size())) return false;
    Hero& h = party_.heroes[heroIndex];
    const int cost = reviveCoinCost();
    if (h.alive() || party_.coins < cost) return false;
    party_.coins -= cost;
    if (heroIndex < static_cast<int>(died_.size())) died_[heroIndex] = true;
    h.hp = std::max(1, h.maxHp * kRevivePct / 100);
    h.away = false;
    say(fmt("Привал: %s воскрешён за %d монет (%d%% здоровья).", h.name.c_str(), cost, kRevivePct));
    return true;
}

// Доплата артефактами до 100%: дороже по редкости валюты, зато здоровья больше.
bool Run::restReviveArtifact(int heroIndex) {
    if (phase_ != RunPhase::RestChoice) return false;
    if (heroIndex < 0 || heroIndex >= static_cast<int>(party_.heroes.size())) return false;
    Hero& h = party_.heroes[heroIndex];
    const int cost = reviveArtifactCost();
    if (h.alive() || artifacts_ < cost) return false;
    artifacts_ -= cost;
    if (heroIndex < static_cast<int>(died_.size())) died_[heroIndex] = true;
    h.hp = std::max(1, h.maxHp * kReviveArtifactPct / 100);
    h.away = false;
    say(fmt("Привал: %s воскрешён за %d артефакта (%d%% здоровья).", h.name.c_str(), cost, kReviveArtifactPct));
    return true;
}

void Run::restBuff(const std::vector<int>& idx) {
    if (phase_ != RunPhase::RestChoice) return;
    std::vector<bool> done(party_.heroes.size(), false);
    std::string names;
    int applied = 0;
    for (int i : idx) {
        if (applied >= kBuffTargets) break;
        if (i < 0 || i >= static_cast<int>(party_.heroes.size()) || done[i] || !party_.heroes[i].alive()) continue;
        const Hero& h = party_.heroes[i];
        const bool monk = h.role == Role::Monk;
        const int atk = monk ? kMonkBuffAtk : kBuffAtk;
        const int def = monk ? kMonkBuffDef : kBuffDef;
        party_.buff(i, atk, def);
        done[i] = true;
        names += (applied ? ", " : "") + fmt("%s (+%d/%d)", h.name.c_str(), atk, def);
        ++applied;
    }
    if (!applied) return;  // ничего не выбрано - остаёмся на привале
    ++cleared_;
    say(fmt("Привал: усилены %s.", names.c_str()));
    phase_ = RunPhase::Exploring;
}

// ------------------------------------------------------------ инвентарь

bool Run::canManage() const {
    return (phase_ == RunPhase::Exploring && !combat_) || phase_ == RunPhase::BossIntro || phase_ == RunPhase::Shop || phase_ == RunPhase::ForgeChoice || phase_ == RunPhase::BossReward;
}

// ------------------------------------------------------------- торговец

bool Run::inShopRoom() const { return stocks_.count(pos_) > 0; }

const std::vector<ShopOffer>* Run::shopStock() const {
    auto it = stocks_.find(pos_);
    return it == stocks_.end() ? nullptr : &it->second;
}

bool Run::openShop() {
    if (phase_ != RunPhase::Exploring || combat_ || !inShopRoom()) return false;
    phase_ = RunPhase::Shop;
    return true;
}
int Run::effectivePrice(const ShopOffer& offer) const {
    return hasLivingBard() ? offer.price * 85 / 100 : offer.price;
}

bool Run::buy(int idx) {
    if (phase_ != RunPhase::Shop) return false;
    auto it = stocks_.find(pos_);
    if (it == stocks_.end() || idx < 0 || idx >= static_cast<int>(it->second.size())) return false;
    ShopOffer& o = it->second[idx];
    const int price = effectivePrice(o);
    if (o.sold || party_.coins < price) return false;
    party_.coins -= price;
    o.sold = true;
    party_.bag.push_back(o.item);
    say(fmt("Куплено: %s за %d", o.item.name.c_str(), price));
    return true;
}

bool Run::sellItem(int bagIndex) {
    if (!canManage() || !inShopRoom()) return false;
    if (bagIndex < 0 || bagIndex >= static_cast<int>(party_.bag.size())) return false;
    const Item item = party_.bag[bagIndex];
    const int price = itemSellPrice(item);
    party_.bag.erase(party_.bag.begin() + bagIndex);
    party_.coins += price;
    say(fmt("Продано: %s за %d", item.name.c_str(), price));
    return true;
}

bool Run::restockShop() {
    if (phase_ != RunPhase::Shop || !inShopRoom() || party_.coins < kShopRestockCost) return false;
    party_.coins -= kShopRestockCost;
    stocks_[pos_] = makeShopStock(rng_, 5, meta_.shopDiscountPct());
    say(fmt("Торговец обновил ассортимент за %d монет.", kShopRestockCost));
    return true;
}

void Run::leaveShop() {
    if (phase_ == RunPhase::Shop) phase_ = RunPhase::Exploring;
}

bool Run::equipItem(int bagIndex, int heroIndex) { return canManage() && party_.equipFromBag(bagIndex, heroIndex); }
bool Run::unequipItem(int heroIndex, ItemKind slot) { return canManage() && party_.unequip(heroIndex, slot); }
bool Run::usePotion(int bagIndex, int heroIndex) { return canManage() && party_.usePotion(bagIndex, heroIndex); }

int Run::restHealPct() const {
    return meta_.restHealPct();
}
bool Run::hasLivingArcher() const {
    for (const auto& h : party_.heroes)
        if (h.alive() && isArcherFamily(h.role)) return true;
    return false;
}
int Run::greedCoinGain(int base) const {
    return base * (100 + meta_.coinBonusPct()) / 100;
}
int Run::archerCoinGain(int base) const {
    return hasLivingArcher() ? base * (100 + kArcherCoinBonusPct) / 100 : base;
}
int Run::coinGain(int base) const {
    return archerCoinGain(greedCoinGain(base));
}
bool Run::hasLivingBard() const { return party_.findAlive(Role::Bard) != nullptr; }
bool Run::hasLivingSeidmard() const { return party_.findAlive(Role::Seidmard) != nullptr; }
bool Run::canRestRevive() const {
    for (const auto& h : party_.heroes)
        if (!h.alive()) return true;
    return false;
}

int Run::reviveChancePct() const { return party_.findAlive(Role::Cleric) ? 50 : 25; }

bool Run::canRestReviveFree() const {
    return phase_ == RunPhase::RestChoice && !freeReviveUsed_ && canRestRevive();
}

// Бесплатная попытка воскресить выбранного героя. Шанс известен заранее,
// но попытка одна за привал: после неё привал продолжается и можно доплатить.
bool Run::restReviveFree(int heroIndex) {
    if (!canRestReviveFree()) return false;
    if (heroIndex < 0 || heroIndex >= static_cast<int>(party_.heroes.size())) return false;
    Hero& h = party_.heroes[heroIndex];
    if (h.alive()) return false;

    freeReviveUsed_ = true;
    const int chance = reviveChancePct();
    if (rng_.range(1, 100) <= chance) {
        if (heroIndex < static_cast<int>(died_.size())) died_[heroIndex] = true;
        h.hp = std::max(1, h.maxHp * kFreeRevivePct / 100);
        h.away = false;
        say(fmt("Привал: %s возвращается в строй (%d%% здоровья, шанс %d%%).",
                h.name.c_str(), kFreeRevivePct, chance));
        return true;
    }
    say(fmt("Привал: попытка воскресить %s не удалась (шанс %d%%).", h.name.c_str(), chance));
    return false;
}

// Доплата = полная цена * недостающий шанс / 100. Артефакты округляем вверх:
// 2 артефакта за 100% -> 2 за 75% (без жреца) и 1 за 50% (со жрецом).
int Run::reviveCoinCost() const {
    return fullReviveCoinCost() * (100 - reviveChancePct()) / 100;
}
int Run::reviveArtifactCost() const {
    const int missing = 100 - reviveChancePct();
    return (kReviveArtifactCost * missing + 99) / 100;
}
int Run::forgePrice(const Item& it) const {
    if (it.tier >= 4 || it.kind == ItemKind::Potion) return 0;
    Item n = it;
    ++n.tier;
    const int base = itemPrice(n) * 60 / 100;
    return hasLivingSeidmard() ? base * 80 / 100 : base;  // руны Сейдмарда: скидка кузницы 20%
}
bool Run::forgeUpgrade(int i) {
    if (phase_!=RunPhase::ForgeChoice || i<0 || i>=(int)party_.bag.size()) return false;
    const Item old=party_.bag[i]; if(old.tier>=4 || old.kind==ItemKind::Potion) return false;
    const int cost=forgePrice(old); if(party_.coins<cost) return false;
    party_.coins-=cost; party_.bag[i]=upgradeItem(old); say(fmt("Кузница: %s улучшен за %d монет.",old.name.c_str(),cost)); return true;
}
void Run::leaveForge() { if(phase_==RunPhase::ForgeChoice) phase_=RunPhase::Exploring; }

// ------------------------------------------------------ сохранение забега

void Run::save(std::ostream& os) const {
    os << "R 2\n";
    os << floor_ << ' ' << static_cast<int>(phase_) << ' ' << pos_.x << ' ' << pos_.y << '\n';
    rng_.saveState(os);
    os << '\n' << artifacts_ << ' ' << pendingTier_ << ' ' << pendingBoss_ << ' ' << fightBoss_ << ' ' << fightId_
       << ' ' << (newLoot_ ? 1 : 0) << ' ' << (bossRewardClaimed_ ? 1 : 0) << ' ' << (bossRewardedRecorded_ ? 1 : 0)
       << ' ' << pendingPlacementBonus_ << ' ' << (freeReviveUsed_ ? 1 : 0) << ' ' << cleared_ << ' '
       << (pendingElite_ ? 1 : 0) << '\n';
    os << "squad " << squad_.size();
    for (Role r : squad_) os << ' ' << static_cast<int>(r);
    os << "\ndied " << died_.size();
    for (bool d : died_) os << ' ' << (d ? 1 : 0);
    os << "\nmeta";
    for (int v : meta_.level) os << ' ' << v;
    os << '\n';
    saveParty(os, party_);

    os << "dungeon\n";
    dungeon_.save(os);
    os << "\nstocks " << stocks_.size();
    for (const auto& kv : stocks_) {
        os << ' ' << kv.first.x << ' ' << kv.first.y << ' ' << kv.second.size();
        for (const ShopOffer& o : kv.second) {
            os << ' ';
            saveItem(os, o.item);
            os << ' ' << o.price << ' ' << (o.sold ? 1 : 0);
        }
    }
    os << "\nlog " << log_.size();
    for (const std::string& s : log_) os << ' ' << std::quoted(s);
    os << "\nloot " << loot_.size();
    for (const Item& it : loot_) { os << ' '; saveItem(os, it); }
    os << "\nbossReward " << bossReward_.size();
    for (const Item& it : bossReward_) { os << ' '; saveItem(os, it); }
    os << "\nevents " << eventChoices_.size();
    for (const EventChoice& c : eventChoices_)
        os << ' ' << c.id << ' ' << c.param << ' ' << std::quoted(c.name) << ' ' << std::quoted(c.desc);
    os << "\neventResult " << static_cast<int>(eventResult_.kind) << ' ' << std::quoted(eventResult_.title) << ' '
       << std::quoted(eventResult_.story) << ' ' << eventResult_.replacementRole << ' '
       << std::quoted(eventResult_.replacementName) << ' ' << eventResult_.replacementRace << '\n';
    os << "combat " << (combat_ ? 1 : 0) << '\n';
    if (combat_) combat_->save(os);
}

std::unique_ptr<Run> Run::restore(std::istream& is) {
    std::string magic, tag;
    int version = 0;
    if (!(is >> magic >> version) || magic != "R" || version != 2) return nullptr;

    std::unique_ptr<Run> r(new Run());
    int phaseInt = 0;
    if (!(is >> r->floor_ >> phaseInt >> r->pos_.x >> r->pos_.y)) return nullptr;
    if (phaseInt < static_cast<int>(RunPhase::Exploring) || phaseInt > static_cast<int>(RunPhase::EventChoice))
        return nullptr;
    if (phaseInt == static_cast<int>(RunPhase::Victory) || phaseInt == static_cast<int>(RunPhase::Defeat))
        return nullptr;  // завершённый забег не восстанавливаем: результат уже записан
    r->phase_ = static_cast<RunPhase>(phaseInt);
    if (r->floor_ < 1 || r->floor_ > 99) return nullptr;
    if (!r->rng_.loadState(is)) return nullptr;

    int newLoot = 0, claimed = 0, recorded = 0, freeRevive = 0;
    // Строку со сводкой читаем целиком: так в конец можно добавлять новые
    // поля, и старые сейвы без них продолжают загружаться.
    std::string statsLine;
    std::getline(is, statsLine);  // остаток строки с состоянием RNG
    if (!std::getline(is, statsLine)) return nullptr;
    std::istringstream stats(statsLine);
    if (!(stats >> r->artifacts_ >> r->pendingTier_ >> r->pendingBoss_ >> r->fightBoss_ >> r->fightId_ >> newLoot >>
          claimed >> recorded >> r->pendingPlacementBonus_ >> freeRevive >> r->cleared_))
        return nullptr;
    int elite = 0;
    if (!(stats >> elite)) elite = 0;  // старые сейвы не знали об элите
    r->newLoot_ = newLoot != 0;
    r->bossRewardClaimed_ = claimed != 0;
    r->bossRewardedRecorded_ = recorded != 0;
    r->freeReviveUsed_ = freeRevive != 0;
    r->pendingElite_ = elite != 0;

    size_t squadCount = 0;
    if (!(is >> tag) || tag != "squad" || !(is >> squadCount) || squadCount > 32) return nullptr;
    r->squad_.clear();
    for (size_t i = 0; i < squadCount; ++i) {
        int role = 0;
        if (!(is >> role) || role < 0 || role > static_cast<int>(Role::Crossbowman)) return nullptr;
        r->squad_.push_back(static_cast<Role>(role));
    }
    size_t diedCount = 0;
    if (!(is >> tag) || tag != "died" || !(is >> diedCount) || diedCount > 32) return nullptr;
    r->died_.assign(diedCount, false);
    for (size_t i = 0; i < diedCount; ++i) {
        int d = 0;
        if (!(is >> d)) return nullptr;
        r->died_[i] = d != 0;
    }
    if (!(is >> tag) || tag != "meta") return nullptr;
    for (int u = 0; u < kUpgradeCount; ++u) if (!(is >> r->meta_.level[u])) return nullptr;

    if (!loadParty(is, r->party_)) return nullptr;

    if (!(is >> tag) || tag != "dungeon" || !Dungeon::load(is, r->dungeon_)) return nullptr;

    size_t stockCount = 0;
    if (!(is >> tag) || tag != "stocks" || !(is >> stockCount) || stockCount > 9 * 7) return nullptr;
    r->stocks_.clear();
    for (size_t i = 0; i < stockCount; ++i) {
        Vec2i p;
        size_t n = 0;
        if (!(is >> p.x >> p.y >> n) || n > 64) return nullptr;
        std::vector<ShopOffer> offers;
        for (size_t k = 0; k < n; ++k) {
            ShopOffer o;
            int sold = 0;
            if (!loadItem(is, o.item) || !(is >> o.price >> sold)) return nullptr;
            o.sold = sold != 0;
            offers.push_back(std::move(o));
        }
        r->stocks_[p] = std::move(offers);
    }

    size_t logCount = 0;
    if (!(is >> tag) || tag != "log" || !(is >> logCount) || logCount > 1000) return nullptr;
    r->log_.clear();
    for (size_t i = 0; i < logCount; ++i) {
        std::string line;
        if (!(is >> std::quoted(line))) return nullptr;
        r->log_.push_back(std::move(line));
    }
    size_t lootCount = 0;
    if (!(is >> tag) || tag != "loot" || !(is >> lootCount) || lootCount > 512) return nullptr;
    r->loot_.clear();
    for (size_t i = 0; i < lootCount; ++i) {
        Item it;
        if (!loadItem(is, it)) return nullptr;
        r->loot_.push_back(std::move(it));
    }
    size_t rewardCount = 0;
    if (!(is >> tag) || tag != "bossReward" || !(is >> rewardCount) || rewardCount > 16) return nullptr;
    r->bossReward_.clear();
    for (size_t i = 0; i < rewardCount; ++i) {
        Item it;
        if (!loadItem(is, it)) return nullptr;
        r->bossReward_.push_back(std::move(it));
    }
    size_t eventCount = 0;
    if (!(is >> tag) || tag != "events" || !(is >> eventCount) || eventCount > 16) return nullptr;
    r->eventChoices_.clear();
    for (size_t i = 0; i < eventCount; ++i) {
        EventChoice c;
        if (!(is >> c.id >> c.param >> std::quoted(c.name) >> std::quoted(c.desc))) return nullptr;
        r->eventChoices_.push_back(std::move(c));
    }
    int kind = 0;
    if (!(is >> tag) || tag != "eventResult" || !(is >> kind >> std::quoted(r->eventResult_.title) >>
                                                   std::quoted(r->eventResult_.story)))
        return nullptr;
    if (kind < 0 || kind > static_cast<int>(EventKind::MonsterChef)) return nullptr;
    r->eventResult_.kind = static_cast<EventKind>(kind);
    // Необязательный хвост строки: предсказанная замена «Потерявшегося героя».
    // В старых run.sav его нет - тогда замена будет выбрана при ходе.
    std::string eventTail;
    std::getline(is, eventTail);
    {
        std::istringstream es(eventTail);
        int rr = -1;
        std::string rn;
        if (es >> rr >> std::quoted(rn)) {
            if (rr >= 0 && rr <= static_cast<int>(Role::Crossbowman)) {
                r->eventResult_.replacementRole = rr;
                r->eventResult_.replacementName = rn;
            }
            int race = -1;
            if ((es >> race) && race >= 0 && race < kRaceCount)
                r->eventResult_.replacementRace = race;
        }
    }

    int hasCombat = 0;
    if (!(is >> tag) || tag != "combat" || !(is >> hasCombat)) return nullptr;
    if (hasCombat) {
        r->combat_ = Combat::restore(r->party_, r->rng_, is);
        if (!r->combat_) return nullptr;
    }
    // Страховки от старых/чуть рассинхронизированных данных.
    if (r->died_.size() != r->party_.heroes.size()) r->died_.resize(r->party_.heroes.size(), false);
    if (r->squad_.size() != r->party_.heroes.size()) {
        r->squad_.clear();
        for (const Hero& h : r->party_.heroes) r->squad_.push_back(h.role);
    }
    if (r->phase_ == RunPhase::Fighting && !r->combat_) return nullptr;
    return r;
}

}  // namespace dc
