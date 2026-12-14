#include "Combat.h"
#include <algorithm>
#include <iomanip>
#include <sstream>
#include "Assets.h"
#include "Util.h"

namespace dc {

namespace {
constexpr int kRuneStep = 2;    // сколько ЗАЩ снимает одна руна
constexpr int kRuneMax = 6;     // предел снятия ЗАЩ с одной цели за бой
constexpr int kMonkChainPct = 130;      // бюджет Молнии в процентах от АТК (ослаблен после 7 этажей без Наследия)
constexpr int kMonkChainPerTier = 5;    // Перо ветра усиливает цепь
constexpr int kMonkChainTierCap = 3;    // не больше +15%
constexpr int kMonkChainTargets = 2;    // цепь идёт максимум по двум целям
constexpr int kMonkWindBase = 50;       // базовый шанс отражения (было 45)
constexpr int kMonkWindPerTier = 5;
constexpr int kMonkWindCap = 60;        // потолок с пером ветра (было 50)
constexpr int kMonkRedirectPct = 15;    // Земля забирает урон союзников (было 20)
constexpr int kMonkRedirectCapPct = 25; // но не больше 25% макс. ЗДР за раунд (было 35)
constexpr int kMonkShieldBase = 3;      // щит в начале раунда: 3 + ЗАЩ/8
constexpr int kMonkShieldDefDiv = 8;

// «Перо ветра» - единственная реликвия Haste. Её тир усиливает обе стойки.
int windRelicTier(const Hero& h) {
    return (h.relic && h.relic->relic == RelicEffect::Haste) ? std::max(1, h.relic->tier) : 0;
}
// Земля делает Монаха танком только пока он жив и стоит в этой стойке.
bool tankLike(const Hero& h) {
    return isTank(h.role) || (h.role == Role::Monk && h.stance == Stance::Earth);
}

int minDmg(int atk) { return std::max(1, atk / 4); }
// Урон с учётом защиты; даже против брони проходит не меньше 25% АТК.
int calcDmg(int atk, int def) { return std::max(minDmg(atk), atk - def); }
}  // namespace

// ---------------------------------------------------------------- враги

std::vector<Enemy> makeEnemies(int d, Rng& rng, int coinBonusPct) {
    d = std::max(1, std::min(3, d));
    static const char* names[3][3] = {
        {"Гоблин", "Крыса", "Скелет"},
        {"Орк", "Гуль", "Бандит"},
        {"Огр", "Рыцарь смерти", "Демон"},
    };
    struct T { int count, hp, atk, def, spd, coinMin, coinMax; };
    static const T t[3] = {{2, 16, 6, 1, 3, 4, 7}, {3, 26, 9, 1, 4, 7, 11}, {3, 40, 12, 2, 4, 11, 16}};
    const T& s = t[d - 1];
    static const char* keys[3][3] = {
        {"goblin", "rat", "skeleton"},
        {"orc", "ghoul", "bandit"},
        {"ogre", "death_knight", "demon"},
    };
    const int pick = rng.range(0, 2);
    std::string base = names[d - 1][pick];
    std::vector<Enemy> out;
    for (int i = 0; i < s.count; ++i) {
        Enemy e;
        e.name = base + " " + std::to_string(i + 1);
        e.maxHp = e.hp = s.hp + rng.range(-2, 2);
        e.atk = s.atk;
        e.def = s.def;
        e.spd = s.spd;
        e.slot = i;
        e.coins = rng.range(s.coinMin, s.coinMax) * (100 + std::max(0, coinBonusPct)) / 100;
        e.art = enemyArt(keys[d - 1][pick]);
        out.push_back(e);
    }
    return out;
}

std::vector<Enemy> makeEliteEnemies(int d, Rng& rng, int coinBonusPct) {
    // Элитный отряд всегда одного состава: элитный маг, элитный вор и двое
    // телохранителей (рыцари или бандиты). Каждый враг по отдельности слабее
    // любого босса (у самого хрупкого босса 120 ЗДР и 18 АТК), но вместе они
    // опаснее обычной комнаты боя даже на 3 звезды.
    const int stars = std::max(0, d - 2);  // 3-звёздочная элита чуть крепче
    const int coinPct = 100 + std::max(0, coinBonusPct);

    auto make = [&](const std::string& name, int hp, int atk, int def, int spd, int coin, int slot) {
        Enemy e;
        e.name = name;
        e.maxHp = e.hp = std::max(1, (hp + rng.range(-4, 4)) * (100 + 10 * stars) / 100);
        e.atk = atk + stars;
        e.def = def;
        e.spd = spd;
        e.slot = slot;
        e.coins = coin * coinPct / 100;
        return e;
    };

    const bool knights = rng.range(0, 1) == 0;
    std::vector<Enemy> out;

    Enemy mage = make("Элитный маг", 90, 15, 1, 6, 28, 0);
    mage.magic = true;  // бьёт магией: игнорирует половину ЗАЩ героя
    mage.size = 84;
    mage.art = enemyArt("elite_mage");
    out.push_back(mage);

    Enemy thief = make("Элитный вор", 80, 14, 2, 7, 36, 1);
    thief.thief = true;  // крадёт монеты и отдаёт их после своей смерти
    thief.size = 84;
    thief.art = enemyArt("elite_thief");
    out.push_back(thief);

    for (int i = 0; i < 2; ++i) {
        Enemy e = knights ? make(fmt("Рыцарь %d", i + 1), 48, 11, 4, 3, 12, 2 + i)
                          : make(fmt("Бандит %d", i + 1), 40, 13, 1, 5, 14, 2 + i);
        e.art = enemyArt(knights ? "death_knight" : "bandit");
        out.push_back(e);
    }
    return out;
}

Enemy makeBoss(int id) {
    const BossInfo& info = bossInfo(id);
    Enemy e;
    e.name = info.name;
    e.maxHp = e.hp = info.hp;
    e.atk = info.atk;
    e.def = info.def;
    e.spd = info.spd;
    e.bossId = id;
    e.boss = true;
    e.art = bossArt(id);
    e.size = 120;
    e.slot = (id == BossSlime || id == BossNecro) ? 1 : 0;
    if (id == BossDevourer) e.cd = 2;  // первый глоток не раньше 2-го раунда
    return e;
}

// ---------------------------------------------------------------- боевка

EnemyScale enemyScaleForFloor(int floor) {
    const int step = std::max(0, std::max(1, floor) - 1);
    return {100 + 30 * step, 100 + 30 * step, step, 100 + 20 * step};
}

void scaleEnemy(Enemy& e, const EnemyScale& scale) {
    const int newMax = std::max(1, e.maxHp * scale.hpPct / 100);
    const int delta = newMax - e.maxHp;
    e.maxHp = newMax;
    // Текущее HP сдвигается на ту же дельту: свежие враги остаются полными,
    // а уже раненые (например, в тестах) не «залечиваются» масштабированием.
    if (delta != 0) e.hp = std::max(1, e.hp + delta);
    e.atk = std::max(1, e.atk * scale.atkPct / 100);
    e.def += scale.defBonus;
    if (e.coins > 0) e.coins = std::max(1, e.coins * scale.coinPct / 100);
}

Combat::Combat(Party& party, std::vector<Enemy> enemies, Rng& rng, int bossId, int floor)
    : party_(party), enemies_(std::move(enemies)), rng_(rng), bossId_(bossId), scale_(enemyScaleForFloor(floor)),
      spellCharge_(party.heroes.size(), 0), paladinHeal_(party.heroes.size(), 0),
      crossbowReload_(party.heroes.size(), 0),
      guardShield_(party.heroes.size(), 0), warriorShield_(party.heroes.size(), 0),
      warlordShield_(party.heroes.size(), 0),
      redirected_(party.heroes.size(), 0), enemyBound_(enemies_.size(), 0),
      hidden_(party.heroes.size(), false), undyingUsed_(party.heroes.size(), false),
      shifterUsed_(party.heroes.size(), false), shifterTurns_(party.heroes.size(), 0),
      shifterShield_(party.heroes.size(), 0) {
    // Тёмный эльф начинает бой скрытым: одиночные атаки не целятся в него.
    for (size_t i = 0; i < party.heroes.size(); ++i)
        hidden_[i] = party.heroes[i].race == Race::Drow;
    for (auto& e : enemies_) scaleEnemy(e, scale_);
    enemies_.reserve(16);  // ссылки на врагов не должны «ломаться» при призыве/делении
    slotCount_ = std::max<int>(1, static_cast<int>(enemies_.size()));
    if (bossId == BossSlime || bossId == BossNecro) slotCount_ = 4;
}

void Combat::syncEnemyBoundSize() {
    if (enemyBound_.size() < enemies_.size())
        enemyBound_.resize(enemies_.size(), 0);
}

bool Combat::finished() const {
    bool enemiesAlive = std::any_of(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.alive(); });
    return !enemiesAlive || ableCount() == 0;
}
bool Combat::heroesWon() const {
    bool enemiesAlive = std::any_of(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.alive(); });
    return !enemiesAlive && party_.anyAlive();
}

int Combat::ableCount() const {
    int n = 0;
    for (auto& h : party_.heroes) n += h.inFight() ? 1 : 0;
    return n;
}
bool Combat::anyMinionAlive() const {
    for (auto& e : enemies_)
        if (e.minion && e.alive()) return true;
    return false;
}
int Combat::findBoss(int id) const {
    for (int i = 0; i < static_cast<int>(enemies_.size()); ++i)
        if (enemies_[i].boss && enemies_[i].bossId == id && enemies_[i].alive()) return i;
    return -1;
}
int Combat::freeSlot() const {
    for (int s = 0; s < slotCount_; ++s) {
        bool used = false;
        for (auto& e : enemies_)
            if (e.alive() && e.slot == s) used = true;
        if (!used) return s;
    }
    return -1;
}

bool Combat::monkGuards(int idx) const {
    if (idx < 0 || idx >= static_cast<int>(party_.heroes.size())) return false;
    const Hero& h = party_.heroes[idx];
    return h.role == Role::Monk && h.stance == Stance::Earth && h.inFight() && swallowed_ != idx;
}

// Лечение героя. Если жив Друид-Похититель, половина лечения уходит ему.
// Бонусы рас: Трэнт усиливает исходящее лечение, Эльф/Водный генаси -
// входящее (вампиризм не считается лечением для Эльфа), Нежить получает меньше.
int Combat::healHero(int idx, int amount, int healerIdx, bool lifesteal) {
    if (idx < 0 || idx >= static_cast<int>(party_.heroes.size())) return 0;
    Hero& h = party_.heroes[idx];
    int give = amount, stolen = 0;
    if (!lifesteal) {
        if (healerIdx >= 0 && healerIdx < static_cast<int>(party_.heroes.size())) {
            if (party_.heroes[healerIdx].race == Race::Treant) give += 2;
        }
        if (h.race == Race::Elf) give += 2;
        if (h.race == Race::WaterGenasi) give += 2;
    }
    if (h.race == Race::Undying) give = give * 3 / 4;
    int di = findBoss(BossDruid);
    if (di >= 0) {
        stolen = amount / 2;
        give = amount - stolen;
    }
    int gained = std::max(0, std::min(h.maxHp - h.hp, give));
    h.hp += gained;
    if (stolen > 0) {
        Enemy& d = enemies_[di];
        int g = std::max(0, std::min(d.maxHp - d.hp, stolen));
        d.hp += g;
        stolenAccum_ += g;
        stolenTarget_ = di;
    }
    return gained;
}

void Combat::flushStolen(std::vector<std::string>& log) {
    if (stolenAccum_ > 0 && stolenTarget_ >= 0) {
        CombatAction a;
        a.kind = CombatAction::Effect;
        a.actor = -1;
        a.hits.push_back({false, stolenTarget_, stolenAccum_, true, false, false});
        events_.push_back(a);
        log.push_back(fmt("%s крадёт лечение: +%d", enemies_[stolenTarget_].name.c_str(), stolenAccum_));
    }
    stolenAccum_ = 0;
    stolenTarget_ = -1;
}

// Самый раненый (по доле здоровья) боеспособный герой или -1.
int Combat::mostWoundedHero() const {
    int best = -1;
    for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j) {
        const Hero& o = party_.heroes[j];
        if (!o.inFight()) continue;
        if (best < 0 || o.hp * party_.heroes[best].maxHp < party_.heroes[best].hp * o.maxHp) best = j;
    }
    return best;
}

int Combat::pickWeakestHero() const {
    int best = -1;
    for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j) {
        const Hero& o = party_.heroes[j];
        if (!o.inFight() || hidden_[j]) continue;  // Тёмный эльф вне цели для одиночных атак
        if (best < 0 || o.hp < party_.heroes[best].hp) best = j;
    }
    return best >= 0 ? best : [&]() {  // если все остальные скрыты/выбыли - всё же есть кого бить
        for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j)
            if (party_.heroes[j].inFight()) return j;
        return -1;
    }();
}

// Случайная цель; танки привлекают втрое больше ударов.
// Проглоченный Пожирателем Монах не считается танком: он вообще вне боя.
int Combat::pickWeightedHero() {
    int total = 0;
    for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j) {
        const Hero& h = party_.heroes[j];
        if (!h.inFight() || swallowed_ == j || hidden_[j]) continue;
        total += tankLike(h) ? 3 : 1;
    }
    if (total == 0) return -1;
    int roll = rng_.range(1, total);
    for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j) {
        const Hero& h = party_.heroes[j];
        if (!h.inFight() || swallowed_ == j || hidden_[j]) continue;
        roll -= tankLike(h) ? 3 : 1;
        if (roll <= 0) return j;
    }
    return -1;
}

void Combat::shout(int ei, const std::string& text) {
    CombatAction a;
    a.kind = CombatAction::Shout;
    a.actorHero = false;
    a.actor = ei;
    a.text = text;
    events_.push_back(a);
}

void Combat::grantWarlordShield(std::vector<std::string>& log) {
    if (warlordShieldGiven_) return;
    warlordShieldGiven_ = true;
    for (int w = 0; w < static_cast<int>(party_.heroes.size()); ++w) {
        const Hero& lord = party_.heroes[w];
        if (lord.role != Role::Warlord || !lord.inFight()) continue;
        for (int i = 0; i < static_cast<int>(party_.heroes.size()); ++i) {
            if (!party_.heroes[i].inFight()) continue;
            warlordShield_[i] = std::max(warlordShield_[i], lord.def);
            CombatAction sa;
            sa.kind = CombatAction::Effect;
            sa.actorHero = true;
            sa.actor = w;
            sa.hits.push_back({true, i, lord.def, true, false, false});
            events_.push_back(sa);
        }
        heroShout(w, "Щит строя!");
        log.push_back(fmt("%s даёт отряду щит %d по своей ЗАЩ", lord.name.c_str(), lord.def));
        break;
    }
}

void Combat::startRound(std::vector<std::string>& log) {
    ++round_;
    queue_.clear();
    qi_ = 0;
    grantWarlordShield(log);

    // Щиты и лимит перенаправления живут ровно один раунд.
    std::fill(guardShield_.begin(), guardShield_.end(), 0);
    std::fill(redirected_.begin(), redirected_.end(), 0);
    // Аасимар: небольшой щит себе в начале каждого раунда.
    for (int i = 0; i < static_cast<int>(party_.heroes.size()); ++i) {
        const Hero& h = party_.heroes[i];
        if (h.race != Race::Aasimar || !h.inFight()) continue;
        guardShield_[i] += 3;
        CombatAction sa;
        sa.kind = CombatAction::Effect;
        sa.actorHero = true;
        sa.actor = i;
        sa.hits.push_back({true, i, 3, true, false, false});
        events_.push_back(sa);
        log.push_back(fmt("%s: щит Аасимара +3", h.name.c_str()));
    }
    for (int i = 0; i < static_cast<int>(party_.heroes.size()); ++i) {
        if (!monkGuards(i)) continue;  // проглоченный Монах не раздаёт щиты
        const Hero& monk = party_.heroes[i];
        int a = mostWoundedHero();
        if (a < 0) continue;
        const int amount = kMonkShieldBase + party_.heroes[a].def / kMonkShieldDefDiv;
        guardShield_[a] += amount;
        CombatAction sa;
        sa.kind = CombatAction::Effect;
        sa.actorHero = true;
        sa.actor = i;
        sa.hits.push_back({true, a, amount, true, false, false});
        events_.push_back(sa);
        log.push_back(fmt("%s даёт щит %s: %d", monk.name.c_str(), party_.heroes[a].name.c_str(), amount));
    }

    // перезарядка Пожирателя
    int dev = findBoss(BossDevourer);
    if (dev >= 0 && enemies_[dev].cd > 0) --enemies_[dev].cd;

    // пищеварение: проглоченный герой теряет здоровье
    if (swallowed_ >= 0) {
        Hero& h = party_.heroes[swallowed_];
        h.hp -= 3;
        CombatAction a;
        a.kind = CombatAction::Effect;
        a.hits.push_back({true, swallowed_, 3, false, false, !h.alive()});
        events_.push_back(a);
        log.push_back(fmt("%s переваривается: -3", h.name.c_str()));
        if (!h.alive()) {
            log.push_back(fmt("%s погиб в пасти", h.name.c_str()));
            h.away = false;
            swallowed_ = -1;
            if (dev >= 0) enemies_[dev].cd = 3;
        }
    }

    // регенерация тролля
    for (int i = 0; i < static_cast<int>(enemies_.size()); ++i) {
        Enemy& e = enemies_[i];
        if (!e.alive() || e.bossId != BossTroll) continue;
        int gained = std::min(e.maxHp - e.hp, std::max(1, 7 * scale_.hpPct / 100));
        if (gained > 0) {
            e.hp += gained;
            CombatAction a;
            a.kind = CombatAction::Effect;
            a.hits.push_back({false, i, gained, true, false, false});
            events_.push_back(a);
            log.push_back(fmt("%s регенерирует: +%d", e.name.c_str(), gained));
        }
    }

    for (int i = 0; i < static_cast<int>(party_.heroes.size()); ++i)
        if (party_.heroes[i].inFight()) queue_.push_back({true, i, party_.heroes[i].spd});
    for (int i = 0; i < static_cast<int>(enemies_.size()); ++i)
        if (enemies_[i].alive()) queue_.push_back({false, i, enemies_[i].spd});
    std::stable_sort(queue_.begin(), queue_.end(), [](const Actor& a, const Actor& b) { return a.spd > b.spd; });
    log.push_back(fmt("-- Раунд %d --", round_));

    // Авто-использование зелий из рюкзака на тяжело раненных героях.
    for (int i = 0; i < static_cast<int>(party_.heroes.size()); ++i) {
        Hero& h = party_.heroes[i];
        if (!h.inFight() || party_.potionCount() == 0) continue;
        if (h.hp * 100 < h.maxHp * 35) {
            int power = 0;
            if (!party_.takeBestPotion(power)) break;
            int gained = healHero(i, power);
            log.push_back(fmt("%s пьёт зелье (+%d)", h.name.c_str(), gained));
            CombatAction a;
            a.kind = CombatAction::Potion;
            a.actor = -1;
            a.hits.push_back({true, i, gained, true, false, false});
            events_.push_back(a);
        }
    }
    flushStolen(log);
}

void Combat::step(std::vector<std::string>& log) {
    events_.clear();
    if (finished()) return;
    for (;;) {
        if (qi_ >= queue_.size()) startRound(log);
        if (finished()) break;  // пищеварение могло убить последнего бойца
        if (qi_ >= queue_.size()) continue;
        Actor a = queue_[qi_++];
        if (a.hero) {
            if (!party_.heroes[a.idx].inFight()) continue;
            heroAct(a.idx, log);
        } else {
            if (!enemies_[a.idx].alive()) continue;
            if (a.idx < static_cast<int>(enemyBound_.size()) && enemyBound_[a.idx]) {
                // Связь Кукловода: враг пропускает ровно следующий ход, потом эффект снимается.
                enemyBound_[a.idx] = 0;
                CombatAction sa;
                sa.kind = CombatAction::Shout;
                sa.actorHero = false;
                sa.actor = a.idx;
                sa.text = "Связь!";
                events_.push_back(sa);
                log.push_back(fmt("%s связан и пропускает ход", enemies_[a.idx].name.c_str()));
                break;
            }
            enemyAct(a.idx, log);
        }
        break;
    }
    if (finished()) {
        for (auto& h : party_.heroes) h.away = false;  // пленники освобождаются
        swallowed_ = -1;
    }
}

// ----------------------------------------------------------------- герои

int Combat::heroDamage(int heroIdx, const Hero& h, const Enemy& e, int atkValue, bool magic, bool ranged) const {
    // Руны Сейдмарда снимают часть ЗАЩ для ВСЕХ героев, обычные и магические атаки.
    const int def = std::max(0, e.def - e.defShred);
    int eff = def;
    if (magic) eff = (e.bossId == BossKnight || h.race == Race::Tiefling) ? 0 : def / 2;
    int atk = atkValue;
    if (h.hp * 2 < h.maxHp && h.race == Race::HalfOrc) atk += 3;  // полуорк: ярость при низком ЗДР
    // Шифтер: бонус живёт два его хода после «смены формы», а не зависит от ЗДР.
    if (h.race == Race::Shifter && heroIdx >= 0 && heroIdx < static_cast<int>(shifterTurns_.size()))
        atk += shifterTurns_[heroIdx] > 0 ? 3 : 0;
    int dmg = calcDmg(atk, eff);
    if (ranged && e.bossId == BossDragon) dmg = dmg * 13 / 10;  // дракон уязвим к дальнему бою
    if (ranged && h.race == Race::WoodElf) dmg = dmg * 5 / 4;  // лесной эльф: +25% дальним боем
    if (e.bossId == BossNecro && e.boss && anyMinionAlive()) dmg = std::max(1, dmg / 4);  // барьер костей
    return dmg;
}

void Combat::heroAct(int i, std::vector<std::string>& log) {
    // Тёмный эльф перестаёт быть скрытым, как только нанёс урон.
    if (i >= 0 && i < static_cast<int>(hidden_.size())) hidden_[i] = false;
    heroActInner(i, log);
    flushStolen(log);
}

void Combat::heroActInner(int i, std::vector<std::string>& log) {
    Hero& h = party_.heroes[i];

    // Аура Берсерка действует на весь отряд, если он выбран в команде.
    const bool berserkerInParty = std::any_of(party_.heroes.begin(), party_.heroes.end(),
                                              [](const Hero& hero) { return hero.role == Role::Berserker; });
    const int auraVamp = berserkerInParty ? kBerserkerAuraVampPct : 0;

    // Каждый герой сначала бьёт, а уже потом применяет своё умение.
    std::vector<int> order;
    for (int e = 0; e < static_cast<int>(enemies_.size()); ++e)
        if (enemies_[e].alive()) order.push_back(e);
    if (order.empty()) return;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return enemies_[a].hp < enemies_[b].hp; });

    int totalDmg = 0;
    int raceCrit = 0;
    if (h.race == Race::Gnome) raceCrit += 7;
    if (h.race == Race::AirGenasi) raceCrit += 12;
    const int critChance = std::min(75, (h.role == Role::Rogue ? 30 : h.role == Role::Assassin ? 20 : 0)
                                    + h.critPct + raceCrit);

    // critMode: 0 - обычный бросок, 1 - крит, -1 - гарантированно не крит.
    // Молния бросает крит один раз на всю цепь, поэтому все её цели получают
    // одинаковый critMode вместо отдельных бросков.
    auto hitInto = [&](CombatAction& out, std::vector<int>& killed, int ei, int atkValue, bool magic, bool ranged,
                       int critMode = 0) {
        Enemy& e = enemies_[ei];
        int dmg = heroDamage(i, h, e, atkValue, magic, ranged);
        bool crit = critMode > 0 || (critMode == 0 && critChance > 0 && rng_.range(1, 100) <= critChance);
        if (crit) dmg *= 2;
        e.hp -= dmg;
        totalDmg += dmg;
        const bool dead = !e.alive();
        out.hits.push_back({false, ei, dmg, false, crit, dead, dead ? e.coins : 0});
        log.push_back(fmt("%s > %s: -%d%s%s", h.name.c_str(), e.name.c_str(), dmg, crit ? " (крит!)" : "",
                          dead ? " - повержен" : ""));
        if (e.bossId == BossDevourer && e.boss && swallowed_ >= 0) {
            swallowLeft_ -= dmg;
            if (swallowLeft_ <= 0) releaseNow_ = true;
        }
        if (dead) killed.push_back(ei);
    };
    auto aliveTargets = [&]() {
        std::vector<int> out;
        for (int e = 0; e < static_cast<int>(enemies_.size()); ++e)
            if (enemies_[e].alive()) out.push_back(e);
        std::sort(out.begin(), out.end(), [&](int a, int b) { return enemies_[a].hp < enemies_[b].hp; });
        return out;
    };

    // --- атака ---
    CombatAction act;
    act.actorHero = true;
    act.actor = i;
    std::vector<int> killed;
    bool reloading = false;
    switch (h.role) {
        case Role::Mage:
            act.kind = CombatAction::Ranged;
            hitInto(act, killed, order[0], h.atk, true, true);
            break;
        case Role::Assassin: {
            act.kind = CombatAction::Melee;
            const int first = order[0];
            hitInto(act, killed, first, h.atk, false, false);
            // Второй удар идёт по той же цели, если она выжила, иначе - по следующей раненой.
            int second = enemies_[first].alive() ? first : -1;
            if (second < 0) {
                auto rest = aliveTargets();
                if (!rest.empty()) second = rest[0];
            }
            if (second >= 0) hitInto(act, killed, second, h.atk * 2 / 5, false, false);
            break;
        }
        case Role::Archer:
        case Role::Crossbowman: {
            act.kind = CombatAction::Ranged;
            if (h.role == Role::Crossbowman) {
                if (i < static_cast<int>(crossbowReload_.size()) && crossbowReload_[i] > 0) {
                    // Арбалетчик: после мощного выстрела целый ход уходит на перезарядку.
                    crossbowReload_[i] = 0;
                    reloading = true;
                    CombatAction sa;
                    sa.kind = CombatAction::Shout;
                    sa.actorHero = true;
                    sa.actor = i;
                    sa.text = "Перезарядка";
                    events_.push_back(sa);
                    log.push_back(fmt("%s перезаряжает арбалет.", h.name.c_str()));
                } else {
                    hitInto(act, killed, order[0], h.atk * 2, false, true);
                    if (i < static_cast<int>(crossbowReload_.size())) crossbowReload_[i] = 1;
                }
            } else {
                for (size_t k = 0; k < order.size() && k < 2; ++k)
                    hitInto(act, killed, order[k], order.size() == 1 ? h.atk : h.atk * 9 / 10, false, true);
            }
            break;
        }
        case Role::Monk:
            if (h.stance == Stance::Lightning) {
                // Бюджет 170% АТК (+10% за тир Пера, не больше +30%) делится
                // поровну между 1-3 целями; остаток от деления идёт первым целям.
                act.kind = CombatAction::Ranged;
                const int tier = std::min(kMonkChainTierCap, windRelicTier(h));
                const int budget = h.atk * (kMonkChainPct + kMonkChainPerTier * tier) / 100;
                const int targets = std::min<int>(kMonkChainTargets, static_cast<int>(order.size()));
                const int share = budget / targets;
                const int extra = budget % targets;
                const int critMode = (critChance > 0 && rng_.range(1, 100) <= critChance) ? 1 : -1;
                for (int k = 0; k < targets; ++k)
                    hitInto(act, killed, order[k], share + (k < extra ? 1 : 0), true, false, critMode);
            } else {
                // Ветер и Земля бьются обычным оружием - их сила в пассивной защите.
                act.kind = CombatAction::Melee;
                hitInto(act, killed, order[0], h.atk, false, false);
            }
            break;
        default:
            act.kind = CombatAction::Melee;
            hitInto(act, killed, order[0], h.atk, false, false);
            break;
    }
    if (h.role == Role::Assassin) {
        bool doubled = false;
        for (auto& hit : act.hits) {
            if (!hit.targetHero && !hit.heal && hit.coins > 0) {
                hit.coins *= 2;  // добивание Ассасина даёт двойное золото, включая второй удар
                doubled = true;
            }
        }
        if (doubled) log.push_back(fmt("%s: двойное золото за добивание!", h.name.c_str()));
    }
    if (!reloading) {
        events_.push_back(act);
        afterHeroAction(killed, log);
    }

    // --- способности после атаки ---
    std::vector<int> rageKilled;
    if (h.role == Role::Berserker && h.hp * 2 < h.maxHp) {
        // Ярость: дополнительный удар, когда здоровье ниже половины.
        auto rest = aliveTargets();
        if (!rest.empty()) {
            CombatAction ra;
            ra.kind = CombatAction::Melee;
            ra.actorHero = true;
            ra.actor = i;
            hitInto(ra, rageKilled, rest[0], h.atk / 2, false, false);
            events_.push_back(ra);
            log.push_back(fmt("%s в ярости: дополнительный удар!", h.name.c_str()));
        }
    }
    if (!rageKilled.empty()) afterHeroAction(rageKilled, log);

    // Вампиризм: реликвии героя плюс аура Берсерка для всей группы.
    const int stealPct = h.lifestealPct + auraVamp;
    if (stealPct > 0 && totalDmg > 0 && h.inFight()) {
        int want = std::max(1, totalDmg * stealPct / 100);
        int gained = healHero(i, want, -1, true);  // вампиризм: бонус Эльфа не применяется
        if (gained > 0) {
            CombatAction ha;
            ha.kind = CombatAction::Effect;
            ha.actorHero = true;
            ha.actor = i;
            ha.hits.push_back({true, i, gained, true, false, false});
            events_.push_back(ha);
            log.push_back(fmt("%s: вампиризм +%d", h.name.c_str(), gained));
        }
    }

    // Маг/Кукловод: после каждого 3-го удара срабатывает их эффект.
    // Счётчик живёт внутри боя и не переносится между схватками.
    if ((h.role == Role::Mage || h.role == Role::Puppeteer) && i < static_cast<int>(spellCharge_.size())) {
        ++spellCharge_[i];
        if (spellCharge_[i] >= 3) {
            spellCharge_[i] = 0;
            auto targets = aliveTargets();
            if (h.role == Role::Mage && !targets.empty()) {
                std::vector<int> burstKilled;
                CombatAction ea;
                ea.kind = CombatAction::Ranged;
                ea.actorHero = true;
                ea.actor = i;
                for (int ei : targets)
                    hitInto(ea, burstKilled, ei, h.atk * 7 / 10, true, true);
                events_.push_back(ea);
                CombatAction sa;
                sa.kind = CombatAction::Shout;
                sa.actorHero = true;
                sa.actor = i;
                sa.text = "Арканный взрыв!";
                events_.push_back(sa);
                log.push_back(fmt("%s: арканный взрыв по %d целям!", h.name.c_str(), static_cast<int>(targets.size())));
                afterHeroAction(burstKilled, log);
            } else if (h.role == Role::Puppeteer && !targets.empty()) {
                syncEnemyBoundSize();
                for (int ei : targets) enemyBound_[ei] = 1;  // боссы тоже связываются
                CombatAction sa;
                sa.kind = CombatAction::Shout;
                sa.actorHero = true;
                sa.actor = i;
                sa.text = "Связывание!";
                events_.push_back(sa);
                log.push_back(fmt("%s связывает %d врагов: они пропустят следующий ход!",
                                  h.name.c_str(), static_cast<int>(targets.size())));
            }
        }
    }

    // Сейдмард: снимает до 6 ЗАЩ с самой защищённой цели (по 2 за применение).
    // Когда снимать больше нечего, наносит дополнительный магический удар.
    if (h.role == Role::Seidmard) {
        int best = -1, bestDef = 0;
        for (int ei = 0; ei < static_cast<int>(enemies_.size()); ++ei) {
            const Enemy& e = enemies_[ei];
            if (!e.alive() || e.defShred >= kRuneMax) continue;  // лимит рун исчерпан - пора бить
            const int d = std::max(0, e.def - e.defShred);
            if (d > bestDef) { bestDef = d; best = ei; }
        }
        if (best >= 0) {
            Enemy& target = enemies_[best];
            target.defShred = std::min(kRuneMax, target.defShred + kRuneStep);
            CombatAction sa;
            sa.kind = CombatAction::Shout;
            sa.actorHero = false;
            sa.actor = best;
            sa.text = "Руна: -2 ЗАЩ";
            events_.push_back(sa);
            log.push_back(fmt("%s: руна ослабляет броню, ЗАЩ теперь %d", target.name.c_str(),
                              std::max(0, target.def - target.defShred)));
        } else {
            int target = -1, mostArmored = -1;
            for (int ei = 0; ei < static_cast<int>(enemies_.size()); ++ei) {
                const Enemy& e = enemies_[ei];
                if (!e.alive()) continue;
                if (target < 0 || e.def > mostArmored) { target = ei; mostArmored = e.def; }
            }
            if (target >= 0) {
                std::vector<int> runeKilled;
                CombatAction ra;
                ra.kind = CombatAction::Ranged;
                ra.actorHero = true;
                ra.actor = i;
                hitInto(ra, runeKilled, target, h.atk / 2, true, true);
                events_.push_back(ra);
                log.push_back(fmt("%s: руна исчерпана - дополнительный магический удар!", h.name.c_str()));
                afterHeroAction(runeKilled, log);
            }
        }
    }

    if (h.role == Role::Cleric) {
        int a = mostWoundedHero();
        if (a >= 0 && party_.heroes[a].hp * 100 < party_.heroes[a].maxHp * 60) {
            int gained = healHero(a, h.atk + 2, i);
            CombatAction ha;
            ha.kind = CombatAction::Heal;
            ha.actorHero = true;
            ha.actor = i;
            ha.hits.push_back({true, a, gained, true, false, false});
            events_.push_back(ha);
            log.push_back(fmt("%s лечит %s (+%d)", h.name.c_str(), party_.heroes[a].name.c_str(), gained));
        }
    }
    if (h.role == Role::Druid) {
        bool anyHurt = false;
        for (auto& o : party_.heroes)
            if (o.inFight() && o.hp * 100 < o.maxHp * 85) anyHurt = true;
        if (anyHurt) {
            // Цепное лечение: 5/4/3/2... по всем живым союзникам,
            // к каждой порции добавляется треть защиты друида.
            std::vector<int> targets;
            for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j)
                if (party_.heroes[j].inFight()) targets.push_back(j);
            rng_.shuffle(targets);
            CombatAction ha;
            ha.kind = CombatAction::Heal;
            ha.actorHero = true;
            ha.actor = i;
            const int bonus = h.def / 3;
            for (size_t k = 0; k < targets.size(); ++k) {
                const int amount = std::max(1, 5 - static_cast<int>(k)) + bonus;
                const int gained = healHero(targets[k], amount, i);
                if (gained > 0) ha.hits.push_back({true, targets[k], gained, true, false, false});
            }
            events_.push_back(ha);
            log.push_back(fmt("%s: цепное лечение (%d целей)", h.name.c_str(), static_cast<int>(ha.hits.size())));
        }
    }
    // Паладин: раз в 2 атаки лечит на 4. Сначала себя, если ранен, иначе самого раненого союзника.
    // Счётчик живёт внутри боя, как арканный заряд Мага, и не переносится между схватками.
    if (h.role == Role::Paladin && i < static_cast<int>(paladinHeal_.size())) {
        ++paladinHeal_[i];
        if (paladinHeal_[i] >= 2) {
            paladinHeal_[i] = 0;
            int a = (h.hp < h.maxHp && h.inFight()) ? i : mostWoundedHero();
            if (a >= 0 && party_.heroes[a].hp < party_.heroes[a].maxHp) {
                int gained = healHero(a, 4, i);
                if (gained > 0) {
                    CombatAction ha;
                    ha.kind = CombatAction::Heal;
                    ha.actorHero = true;
                    ha.actor = i;
                    ha.hits.push_back({true, a, gained, true, false, false});
                    events_.push_back(ha);
                    log.push_back(fmt("%s лечит %s (+%d)", h.name.c_str(), party_.heroes[a].name.c_str(), gained));
                }
            }
        }
    }
    if (h.role == Role::Bard) {
        int best = -1;
        for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j) {
            if (j == i || !party_.heroes[j].inFight()) continue;
            if (best < 0 || party_.heroes[j].atk > party_.heroes[best].atk) best = j;
        }
        if (best >= 0) {
            const int bonus = std::max(1, h.atk / 3);
            party_.heroes[best].buffAtkCombat += bonus;
            party_.heroes[best].recalc();
            CombatAction ha;
            ha.kind = CombatAction::Effect;
            ha.actorHero = true;
            ha.actor = i;
            ha.hits.push_back({true, best, bonus, true, false, false});
            events_.push_back(ha);
            log.push_back(fmt("%s вдохновляет %s: +%d АТК!", h.name.c_str(), party_.heroes[best].name.c_str(), bonus));
        }
    }
    // Воин после своего удара поднимает щит: 5 + треть его ЗАЩ.
    // Щит живёт до конца боя и тратится только на поглощение урона.
    if (h.role == Role::Warrior && i < static_cast<int>(warriorShield_.size())) {
        const int amount = 5 + h.def / 3;
        warriorShield_[i] += amount;
        CombatAction sa;
        sa.kind = CombatAction::Effect;
        sa.actorHero = true;
        sa.actor = i;
        sa.hits.push_back({true, i, amount, true, false, false, 0, true});
        events_.push_back(sa);
        log.push_back(fmt("%s поднимает щит +%d (5 + ЗАЩ/3).", h.name.c_str(), amount));
    }
    if (h.role == Role::Warrior || isBerserkerFamily(h.role)) {
        CombatAction ha;
        ha.kind = CombatAction::Shout;
        ha.actorHero = true;
        ha.actor = i;
        ha.text = "Провокация!";
        events_.push_back(ha);
        log.push_back(fmt("%s: Провокация!", h.name.c_str()));
    }

    // Шифтер тратит один ход «смены формы» после своего действия.
    if (h.race == Race::Shifter && i < static_cast<int>(shifterTurns_.size()) && shifterTurns_[i] > 0)
        --shifterTurns_[i];
}

// Реакции на удар героя: освобождение пленника Пожирателя, деление слизней.
void Combat::afterHeroAction(const std::vector<int>& killed, std::vector<std::string>& log) {
    for (int ei : killed) onEnemyDeath(ei, log);
    if (releaseNow_) {
        releaseNow_ = false;
        releaseSwallowed(log);
    }
}

void Combat::releaseSwallowed(std::vector<std::string>& log) {
    if (swallowed_ < 0) return;
    Hero& h = party_.heroes[swallowed_];
    h.away = false;
    log.push_back(fmt("%s выплёвывает %s!", "Пожиратель", h.name.c_str()));
    int dev = -1;
    for (int i = 0; i < static_cast<int>(enemies_.size()); ++i)
        if (enemies_[i].bossId == BossDevourer && enemies_[i].boss) dev = i;
    if (dev >= 0) {
        enemies_[dev].cd = 3;
        shout(dev, "Выплёвывает!");
    }
    swallowed_ = -1;
    swallowLeft_ = 0;
}

void Combat::onEnemyDeath(int ei, std::vector<std::string>& log) {
    const Enemy parent = enemies_[ei];  // копия: вектор может измениться
    if (parent.bossId == BossSlime && parent.gen < 2) {
        const int g = parent.gen + 1;
        auto make = [&](int slot) {
            Enemy c;
            c.name = g == 1 ? "Слизень" : "Слизнёнок";
            c.bossId = BossSlime;
            c.gen = g;
            c.maxHp = c.hp = g == 1 ? 157 : 79;
            c.atk = g == 1 ? 12 : 9;
            c.def = g == 1 ? 1 : 0;
            c.spd = 4 + g;
            c.size = g == 1 ? 90 : 64;
            c.slot = slot;
            c.art = g == 1 ? "bosses/slime_medium.png" : "bosses/slime_small.png";
            scaleEnemy(c, scale_);
            return c;
        };
        enemies_.push_back(make(parent.slot));
        int s2 = freeSlot();
        enemies_.push_back(make(s2 >= 0 ? s2 : parent.slot));
        syncEnemyBoundSize();  // новые слизни тоже могут быть связаны
        shout(ei, "Делится!");
        log.push_back(fmt("%s делится на два!", parent.name.c_str()));
    }
}

// ----------------------------------------------------------------- враги

int Combat::hurtHero(int ei, int target, int dmg, CombatAction& act, std::vector<std::string>& log) {
    if (target < 0 || target >= static_cast<int>(party_.heroes.size())) return 0;
    if (dmgReducePct_ > 0) {
        // снижение на pct% с вероятностным округлением: в среднем ровно pct%, без «лишнего» очка с каждого удара
        int cut = dmg * dmgReducePct_ / 100;
        if (rng_.range(0, 99) < dmg * dmgReducePct_ % 100) ++cut;
        dmg = std::max(1, dmg - cut);
    }
    return hurtHeroRaw(ei, target, dmg, act, log, true, true);
}

int Combat::shieldOf(int idx) const {
    if (idx < 0 || idx >= static_cast<int>(party_.heroes.size())) return 0;
    int total = 0;
    if (idx < static_cast<int>(guardShield_.size())) total += guardShield_[idx];
    if (idx < static_cast<int>(warriorShield_.size())) total += warriorShield_[idx];
    if (idx < static_cast<int>(warlordShield_.size())) total += warlordShield_[idx];
    if (idx < static_cast<int>(shifterShield_.size())) total += shifterShield_[idx];
    return std::max(0, total);
}

int Combat::absorbWarlordShield(int target, int dmg, std::vector<std::string>& log) {
    if (target < 0 || target >= static_cast<int>(warlordShield_.size()) || dmg <= 0) return dmg;
    if (warlordShield_[target] <= 0 || !party_.heroes[target].inFight()) return dmg;
    const int absorbed = std::min(warlordShield_[target], dmg);
    warlordShield_[target] -= absorbed;
    CombatAction sa;
    sa.kind = CombatAction::Effect;
    sa.actor = -1;
    sa.hits.push_back({true, target, absorbed, true, false, false});
    events_.push_back(sa);
    log.push_back(fmt("%s: щит Полководца поглотил %d", party_.heroes[target].name.c_str(), absorbed));
    return dmg - absorbed;
}

int Combat::absorbWarriorShield(int target, int dmg, std::vector<std::string>& log) {
    if (target < 0 || target >= static_cast<int>(warriorShield_.size()) || dmg <= 0) return dmg;
    if (warriorShield_[target] <= 0 || !party_.heroes[target].inFight()) return dmg;
    const int absorbed = std::min(warriorShield_[target], dmg);
    warriorShield_[target] -= absorbed;
    CombatAction sa;
    sa.kind = CombatAction::Effect;
    sa.actor = -1;
    sa.hits.push_back({true, target, absorbed, true, false, false, 0, true});
    events_.push_back(sa);
    log.push_back(fmt("%s: щит Воина поглотил %d", party_.heroes[target].name.c_str(), absorbed));
    return dmg - absorbed;
}

void Combat::heroShout(int i, const std::string& text) {
    CombatAction a;
    a.kind = CombatAction::Shout;
    a.actorHero = true;
    a.actor = i;
    a.text = text;
    events_.push_back(a);
}

// Магический отскок Ветра: атакующий получает ровно тот урон, который должен
// был получить Монах после защиты и «Мета». Крит и снижение ЗАЩ не участвуют.
void Combat::reflectToEnemy(int ei, int target, int dmg, std::vector<std::string>& log) {
    if (ei < 0 || ei >= static_cast<int>(enemies_.size()) || !enemies_[ei].alive() || dmg <= 0) return;
    Enemy& e = enemies_[ei];
    const int reflected = dmg;
    e.hp -= reflected;
    const bool dead = !e.alive();
    CombatAction a;
    a.kind = CombatAction::Ranged;
    a.actorHero = true;
    a.actor = target;
    a.hits.push_back({false, ei, reflected, false, false, dead, dead ? e.coins : 0});
    events_.push_back(a);

    if (e.bossId == BossDevourer && e.boss && swallowed_ >= 0) {
        swallowLeft_ -= reflected;
        if (swallowLeft_ <= 0) releaseNow_ = true;
    }
    log.push_back(fmt("Отражение: %s получает %d%s", e.name.c_str(), reflected, dead ? " - повержен" : ""));
    if (dead) afterHeroAction({ei}, log);
}

int Combat::hurtHeroRaw(int ei, int target, int dmg, CombatAction& act, std::vector<std::string>& log,
                        bool allowRedirect, bool allowShield) {
    Hero& h = party_.heroes[target];
    int remain = std::max(0, dmg);
    if (remain <= 0) return 0;
    // Тёмный эльф теряет скрытность, как только получил урон (даже если щит
    // поглотил всё: удар по нему уже был направлен).
    if (hidden_[target]) hidden_[target] = false;

    // Щит Земли гасит урон первым, до перенаправления.
    if (allowShield && h.inFight() && guardShield_[target] > 0) {
        const int absorbed = std::min(guardShield_[target], remain);
        guardShield_[target] -= absorbed;
        remain -= absorbed;
        if (absorbed > 0) {
            CombatAction sa;
            sa.kind = CombatAction::Effect;
            sa.actor = -1;
            sa.hits.push_back({true, target, absorbed, true, false, false});
            events_.push_back(sa);
            log.push_back(fmt("%s: щит поглотил %d", h.name.c_str(), absorbed));
        }
        if (remain <= 0) return 0;
    }

    // Щит Воина поглощает урон, пока не пробьют.
    if (allowShield && remain > 0 && h.inFight())
        remain = absorbWarriorShield(target, remain, log);
    if (remain <= 0) return 0;

    // Щит Полководца живет до конца боя и тратится только при получении урона.
    if (allowShield && remain > 0 && h.inFight())
        remain = absorbWarlordShield(target, remain, log);
    if (remain <= 0) return 0;

    // Щит «Смены формы» Шифтера живёт до конца боя, пока не будет пробит.
    if (allowShield && h.inFight() && shifterShield_[target] > 0) {
        const int absorbed = std::min(shifterShield_[target], remain);
        shifterShield_[target] -= absorbed;
        remain -= absorbed;
        if (absorbed > 0) {
            CombatAction sa;
            sa.kind = CombatAction::Effect;
            sa.actorHero = true;
            sa.actor = target;
            sa.hits.push_back({true, target, absorbed, true, false, false});
            events_.push_back(sa);
            log.push_back(fmt("%s: смена формы поглотила %d", h.name.c_str(), absorbed));
        }
        if (remain <= 0) return 0;
    }

    // Земля забирает часть урона союзников, пока не исчерпан лимит раунда.
    if (allowRedirect && remain > 0) {
        int monk = -1;
        for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j) {
            if (j != target && monkGuards(j)) { monk = j; break; }
        }
        if (monk >= 0) {
            const int cap = party_.heroes[monk].maxHp * kMonkRedirectCapPct / 100;
            const int room = std::max(0, cap - redirected_[monk]);
            const int send = std::min(remain * kMonkRedirectPct / 100, room);
            if (send > 0) {
                redirected_[monk] += send;
                log.push_back(fmt("%s забирает %d урона у %s", party_.heroes[monk].name.c_str(), send, h.name.c_str()));
                // Порядок важен: сначала Монах (он может пасть), затем союзник.
                hurtHeroRaw(ei, monk, send, act, log, false, true);  // щит на самом Монахе тоже работает
                return hurtHeroRaw(ei, target, remain - send, act, log, false, false);
            }
        }
    }

    // Ветер: при удаче урона нет, а атакующий получает столько же.
    if (h.role == Role::Monk && h.stance == Stance::Wind && h.inFight() && swallowed_ != target) {
        const int tier = std::min(kMonkChainTierCap, windRelicTier(h));
        const int chance = std::min(kMonkWindCap, kMonkWindBase + kMonkWindPerTier * tier);
        if (rng_.range(1, 100) <= chance) {
            heroShout(target, "Отражение!");
            reflectToEnemy(ei, target, remain, log);
            return 0;
        }
    }

    h.hp -= remain;

    // Нежить: один раз за бой поднимается с 20% макс. ЗДР вместо смерти.
    bool revived = false;
    if (!h.alive() && h.race == Race::Undying && !undyingUsed_[target] && swallowed_ != target) {
        undyingUsed_[target] = true;
        h.hp = std::max(1, h.maxHp / 5);
        revived = true;
        CombatAction ra;
        ra.kind = CombatAction::Effect;
        ra.actorHero = true;
        ra.actor = target;
        ra.hits.push_back({true, target, h.hp, true, false, false});
        events_.push_back(ra);
        log.push_back(fmt("%s: Нежить поднимается с %d ЗДР!", h.name.c_str(), h.hp));
    }

    // Шифтер: первое же ранение запускает «смену формы» - щит 4 и +3 АТК на его следующие 2 атаки.
    if (h.race == Race::Shifter && !shifterUsed_[target] && h.alive() && swallowed_ != target) {
        shifterUsed_[target] = true;
        shifterTurns_[target] = 2;
        shifterShield_[target] += 4;
        heroShout(target, "Смена формы!");
        CombatAction sa;
        sa.kind = CombatAction::Effect;
        sa.actorHero = true;
        sa.actor = target;
        sa.hits.push_back({true, target, 4, true, false, false});
        events_.push_back(sa);
        log.push_back(fmt("%s: смена формы - щит 4 и +3 АТК на 2 хода", h.name.c_str()));
    }

    act.hits.push_back({true, target, remain, false, false, !h.alive()});
    log.push_back(fmt("%s > %s: -%d%s", enemies_[ei].name.c_str(), h.name.c_str(), remain,
                      h.alive() ? (revived ? " (воскрес)" : "") : " - пал"));

    // Огненный генаси: часть полученного урона возвращается атакующему.
    // Не рекурсирует: отскок идёт через reflectToEnemy, минуя hurtHeroRaw.
    if (h.race == Race::FireGenasi && remain > 0 && h.alive() && ei >= 0 && ei < static_cast<int>(enemies_.size()))
        reflectToEnemy(ei, target, std::max(1, remain * 15 / 100), log);
    return remain;
}

void Combat::aoeHeroes(int ei, int dmg, bool magic, CombatAction& act, std::vector<std::string>& log) {
    for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j) {
        const Hero& h = party_.heroes[j];
        if (!h.inFight()) continue;
        hurtHero(ei, j, calcDmg(dmg, magic ? h.def / 2 : h.def), act, log);
    }
}

void Combat::summonSkeletons(int ei, std::vector<std::string>& log) {
    int made = 0;
    for (int k = 0; k < 2; ++k) {
        int slot = freeSlot();
        if (slot < 0) break;
        int revive = -1;
        for (int i = 0; i < static_cast<int>(enemies_.size()); ++i)
            if (enemies_[i].minion && !enemies_[i].alive()) revive = i;
        Enemy s;
        s.name = "Скелет";
        s.bossId = BossNecro;
        s.minion = true;
        s.maxHp = s.hp = 32;
        s.atk = 10;
        s.def = 1;
        s.spd = 4;
        s.size = 64;
        s.slot = slot;
        s.art = enemyArt("skeleton_minion");
        scaleEnemy(s, scale_);
        if (revive >= 0) enemies_[revive] = s;
        else enemies_.push_back(s);
        ++made;
    }
    if (made) syncEnemyBoundSize();  // призванные скелеты тоже могут быть связаны
    if (made) {
        shout(ei, "Призыв!");
        log.push_back(fmt("Некромант призывает скелетов: %d", made));
    }
}

void Combat::enemyAct(int i, std::vector<std::string>& log) {
    CombatAction act;
    act.kind = CombatAction::Melee;
    act.actorHero = false;
    act.actor = i;

    const int id = enemies_[i].boss ? enemies_[i].bossId : -1;
    const int atk = enemies_[i].atk;

    // ------------------------------------------------------ особые ходы
    switch (id) {
        case BossDevourer: {
            if (swallowed_ < 0 && enemies_[i].cd <= 0 && ableCount() >= 2) {
                int best = -1;  // глотает самого сильного бойца
                for (int j = 0; j < static_cast<int>(party_.heroes.size()); ++j)
                    if (party_.heroes[j].inFight() && !hidden_[j] &&
                        (best < 0 || party_.heroes[j].atk > party_.heroes[best].atk)) best = j;
                swallowed_ = best;
                swallowLeft_ = 55 * scale_.hpPct / 100;
                party_.heroes[best].away = true;
                shout(i, "Проглатывает!");
                log.push_back(fmt("%s проглатывает %s! Нужно нанести %d урона.", enemies_[i].name.c_str(),
                                  party_.heroes[best].name.c_str(), swallowLeft_));
                return;
            }
            break;
        }
        case BossArchmage: {
            if (round_ % 3 == 0) {
                log.push_back(enemies_[i].name + " вызывает огненный шторм!");
                shout(i, "Огненный шторм!");
                aoeHeroes(i, atk * 6 / 10, true, act, log);
                events_.push_back(act);
                return;
            }
            int t = pickWeakestHero();
            if (t < 0) return;
            hurtHero(i, t, calcDmg(atk, party_.heroes[t].def / 2), act, log);
            act.kind = CombatAction::Ranged;
            events_.push_back(act);
            return;
        }
        case BossTroll: {
            if (enemies_[i].cd == 0) {
                enemies_[i].cd = 1;
                shout(i, "Замах...");
                log.push_back(enemies_[i].name + " заносит кулак...");
                return;
            }
            enemies_[i].cd = 0;
            int t = pickWeightedHero();
            if (t < 0) return;
            shout(i, "СОКРУШАЮЩИЙ УДАР!");
            hurtHero(i, t, calcDmg(atk * 2, party_.heroes[t].def), act, log);
            events_.push_back(act);
            return;
        }
        case BossNecro: {
            int skeletons = 0;
            for (auto& e : enemies_) skeletons += (e.minion && e.alive()) ? 1 : 0;
            if (round_ % 3 == 1 && skeletons < 3) {
                summonSkeletons(i, log);
                return;
            }
            break;
        }
        case BossDragon: {
            bool rage = enemies_[i].hp * 2 < enemies_[i].maxHp;
            if (round_ % 3 == 0 || (rage && round_ % 2 == 0)) {
                log.push_back(enemies_[i].name + " дышит огнём!");
                shout(i, "Огненное дыхание!");
                aoeHeroes(i, atk * 7 / 10, true, act, log);
                events_.push_back(act);
                return;
            }
            break;
        }
        default:
            break;
    }

    // ------------------------------------------------------ обычная атака
    int t = pickWeightedHero();
    if (t < 0) return;
    const bool magic = enemies_[i].magic;
    int dmg = hurtHero(i, t, calcDmg(atk, magic ? party_.heroes[t].def / 2 : party_.heroes[t].def), act, log);
    if (magic) act.kind = CombatAction::Ranged;  // магический удар: снаряд и игнор половины ЗАЩ
    events_.push_back(act);

    // Элитный вор крадёт монеты. Они попадают в его добычу и возвращаются
    // отряду только после смерти вора - риск и награда в одном враге.
    if (enemies_[i].thief && dmg > 0 && party_.coins > 0) {
        const int steal = std::min(party_.coins, std::max(1, atk / 5));
        if (steal > 0) {
            party_.coins -= steal;
            enemies_[i].coins += steal;
            log.push_back(fmt("%s крадёт %d монет!", enemies_[i].name.c_str(), steal));
            shout(i, fmt("Крадёт %d монет!", steal));
        }
    }

    // Друид лечит себя частью нанесённого урона.
    if (id == BossDruid) {
        Enemy& d = enemies_[i];
        int g = std::max(0, std::min(d.maxHp - d.hp, dmg * 40 / 100));
        if (g > 0) {
            d.hp += g;
            CombatAction ha;
            ha.kind = CombatAction::Effect;
            ha.hits.push_back({false, i, g, true, false, false});
            events_.push_back(ha);
            log.push_back(fmt("%s лечится: +%d", d.name.c_str(), g));
        }
    }
}

// ---------------------------------------------------------------- статус

std::string Combat::status() const {
    if (bossId_ < 0) return "";
    switch (bossId_) {
        case BossSlime: {
            int n = 0;
            for (auto& e : enemies_) n += e.alive() ? 1 : 0;
            return fmt("Слизней в бою: %d", n);
        }
        case BossDevourer: {
            if (swallowed_ >= 0)
                return fmt("%s в пасти! Нанесите ещё %d урона", party_.heroes[swallowed_].name.c_str(), std::max(0, swallowLeft_));
            int dev = findBoss(BossDevourer);
            if (dev >= 0 && enemies_[dev].cd > 0) return fmt("Пожиратель проголодается через %d р.", enemies_[dev].cd);
            return "Пожиратель готов проглотить героя!";
        }
        case BossKnight: {
            int k = findBoss(BossKnight);
            if (k < 0) return "";
            const int def = std::max(0, enemies_[k].def - enemies_[k].defShred);
            return fmt("Броня ЗАЩ %d (руны: -%d): магия Мага её игнорирует", def, enemies_[k].defShred);
        }
        case BossArchmage: return "Метит в самого раненого героя";
        case BossDruid:    return "Друид крадёт 50% лечения отряда";
        case BossTroll: {
            int t = findBoss(BossTroll);
            if (t >= 0 && enemies_[t].cd == 1) return "Тролль занёс кулак: следующий удар сокрушителен!";
            return fmt("Тролль готовится к замаху (+%d ЗДР в раунд)", std::max(1, 7 * scale_.hpPct / 100));
        }
        case BossNecro:
            return anyMinionAlive() ? "Барьер костей: урон по некроманту -75%" : "Барьер пал - бей некроманта!";
        case BossDragon: {
            int d = findBoss(BossDragon);
            if (d >= 0 && enemies_[d].hp * 2 < enemies_[d].maxHp) return "Дракон в ярости: дыхание каждые 2 раунда!";
            return "Дыхание огнём каждые 3 раунда";
        }
    }
    return "";
}

// ------------------------------------------------- сохранение середины боя

namespace {

void saveEnemy(std::ostream& os, const Enemy& e) {
    os << ' ' << std::quoted(e.name) << ' ' << e.hp << ' ' << e.maxHp << ' ' << e.atk << ' ' << e.def << ' '
       << e.spd << ' ' << e.defShred << ' ' << e.bossId << ' ' << (e.boss ? 1 : 0) << ' ' << (e.minion ? 1 : 0)
       << ' ' << e.gen << ' ' << e.slot << ' ' << e.size << ' ' << e.cd << ' ' << e.coins << ' '
       << std::quoted(e.art);
}

bool loadEnemy(std::istream& is, Enemy& e) {
    int boss = 0, minion = 0;
    if (!(is >> std::quoted(e.name) >> e.hp >> e.maxHp >> e.atk >> e.def >> e.spd >> e.defShred >> e.bossId >>
          boss >> minion >> e.gen >> e.slot >> e.size >> e.cd >> e.coins >> std::quoted(e.art)))
        return false;
    e.boss = boss != 0;
    e.minion = minion != 0;
    return true;
}

template <class T>
void saveVec(std::ostream& os, const std::vector<T>& v) {
    os << ' ' << v.size();
    for (const T& x : v) os << ' ' << x;
}

template <class T>
bool loadVec(std::istream& is, std::vector<T>& v, size_t cap = 256) {
    size_t n = 0;
    if (!(is >> n) || n > cap) return false;
    v.assign(n, T{});
    for (size_t i = 0; i < n; ++i)
        if (!(is >> v[i])) return false;
    return true;
}

bool loadBoolVec(std::istream& is, std::vector<bool>& v, size_t cap = 256) {
    size_t n = 0;
    if (!(is >> n) || n > cap) return false;
    v.assign(n, false);
    for (size_t i = 0; i < n; ++i) {
        int b = 0;
        if (!(is >> b)) return false;
        v[i] = b != 0;
    }
    return true;
}

}  // namespace

void Combat::save(std::ostream& os) const {
    os << "C " << enemies_.size();
    for (const Enemy& e : enemies_) saveEnemy(os, e);
    os << ' ' << queue_.size();
    for (const Actor& a : queue_) os << ' ' << (a.hero ? 1 : 0) << ' ' << a.idx << ' ' << a.spd;
    os << ' ' << qi_ << ' ' << round_ << ' ' << bossId_ << ' ' << slotCount_ << ' ' << dmgReducePct_;
    os << ' ' << scale_.hpPct << ' ' << scale_.atkPct << ' ' << scale_.defBonus << ' ' << scale_.coinPct;
    saveVec(os, spellCharge_);
    saveVec(os, paladinHeal_);
    saveVec(os, crossbowReload_);
    saveVec(os, guardShield_);
    saveVec(os, warlordShield_);
    os << ' ' << (warlordShieldGiven_ ? 1 : 0);
    saveVec(os, redirected_);
    saveVec(os, enemyBound_);
    saveVec(os, hidden_);
    saveVec(os, undyingUsed_);
    saveVec(os, shifterUsed_);
    saveVec(os, shifterTurns_);
    saveVec(os, shifterShield_);
    os << ' ' << swallowed_ << ' ' << swallowLeft_ << ' ' << (releaseNow_ ? 1 : 0) << ' ' << stolenAccum_ << ' '
       << stolenTarget_ << '\n';
    // Отдельной строкой: старые run.sav без этого поля продолжают читаться.
    os << "warriorShield " << warriorShield_.size();
    for (int v : warriorShield_) os << ' ' << v;
    os << '\n';
    // Черты элитных врагов. Отдельная необязательная строка нужна, чтобы
    // не менять формат сохранения середины боя для старых сейвов.
    os << "enemyTraits " << enemies_.size();
    for (const Enemy& e : enemies_) os << ' ' << (e.magic ? 1 : 0) << ' ' << (e.thief ? 1 : 0);
    os << '\n';
}

std::unique_ptr<Combat> Combat::restore(Party& party, Rng& rng, std::istream& is) {
    std::string tag;
    size_t enemyCount = 0;
    if (!(is >> tag) || tag != "C" || !(is >> enemyCount) || enemyCount > 64) return nullptr;

    std::unique_ptr<Combat> c(new Combat(party, rng));
    c->enemies_.clear();
    c->enemies_.reserve(std::max<size_t>(16, enemyCount));
    for (size_t i = 0; i < enemyCount; ++i) {
        Enemy e;
        if (!loadEnemy(is, e)) return nullptr;
        c->enemies_.push_back(std::move(e));
    }
    size_t queueCount = 0;
    if (!(is >> queueCount) || queueCount > 64) return nullptr;
    c->queue_.clear();
    for (size_t i = 0; i < queueCount; ++i) {
        int hero = 0;
        Actor a{true, 0, 0};
        if (!(is >> hero >> a.idx >> a.spd)) return nullptr;
        a.hero = hero != 0;
        c->queue_.push_back(a);
    }
    int wsg = 0, releaseNow = 0;
    if (!(is >> c->qi_ >> c->round_ >> c->bossId_ >> c->slotCount_ >> c->dmgReducePct_ >> c->scale_.hpPct >>
          c->scale_.atkPct >> c->scale_.defBonus >> c->scale_.coinPct))
        return nullptr;
    if (!loadVec(is, c->spellCharge_) || !loadVec(is, c->paladinHeal_) || !loadVec(is, c->crossbowReload_) ||
        !loadVec(is, c->guardShield_) || !loadVec(is, c->warlordShield_))
        return nullptr;
    if (!(is >> wsg)) return nullptr;
    c->warlordShieldGiven_ = wsg != 0;
    if (!loadVec(is, c->redirected_) || !loadVec(is, c->enemyBound_) || !loadBoolVec(is, c->hidden_) ||
        !loadBoolVec(is, c->undyingUsed_) || !loadBoolVec(is, c->shifterUsed_) || !loadVec(is, c->shifterTurns_) ||
        !loadVec(is, c->shifterShield_))
        return nullptr;
    if (!(is >> c->swallowed_ >> c->swallowLeft_ >> releaseNow >> c->stolenAccum_ >> c->stolenTarget_)) return nullptr;
    c->releaseNow_ = releaseNow != 0;

    // Необязательная строка со щитами Воина. В старых сейвах её нет.
    std::string buffered;
    std::getline(is, buffered);  // остаток текущей строки
    if (c->warriorShield_.size() != party.heroes.size()) c->warriorShield_.assign(party.heroes.size(), 0);
    std::string line;
    if (std::getline(is, line)) {
        std::istringstream ls(line);
        std::string shieldTag;
        size_t n = 0;
        if ((ls >> shieldTag) && shieldTag == "warriorShield" && (ls >> n) && n <= 32) {
            c->warriorShield_.assign(n, 0);
            for (size_t i = 0; i < n; ++i)
                if (!(ls >> c->warriorShield_[i])) return nullptr;
        }
    }
    // Черты элитных врагов: необязательная строка, в старых сейвах её нет.
    std::string traitsLine;
    if (std::getline(is, traitsLine)) {
        std::istringstream ts(traitsLine);
        std::string traitsTag;
        size_t n = 0;
        if ((ts >> traitsTag) && traitsTag == "enemyTraits" && (ts >> n) && n <= 64) {
            for (size_t i = 0; i < n; ++i) {
                int magic = 0, thief = 0;
                if (!(ts >> magic >> thief)) return nullptr;
                if (i < c->enemies_.size()) {
                    c->enemies_[i].magic = magic != 0;
                    c->enemies_[i].thief = thief != 0;
                }
            }
        }
    }
    c->events_.clear();  // события последнего шага - временные данные интерфейса
    return c;
}

}  // namespace dc
