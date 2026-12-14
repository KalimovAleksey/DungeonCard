#pragma once
#include <algorithm>
#include <istream>
#include <memory>
#include <ostream>
#include <string>
#include <vector>
#include "Boss.h"
#include "Card.h"
#include "Party.h"
#include "Rng.h"

namespace dc {

struct Enemy {
    std::string name;
    int hp = 1, maxHp = 1, atk = 1, def = 0, spd = 1;
    int defShred = 0;    // руны Сейдмарда: временное снижение ЗАЩ на время боя
    int bossId = -1;     // >= 0: босс или его порождение
    bool boss = false;   // главный босс
    bool minion = false; // призванный скелет
    bool magic = false;  // элитный маг: атаки игнорируют половину ЗАЩ героя
    bool thief = false;  // элитный вор: крадёт монеты и отдаёт их после смерти
    int gen = 0;         // поколение слизня (0 - исходный)
    int slot = 0;        // место на арене (для отрисовки)
    int size = 72;       // размер спрайта
    int cd = 0;          // служебный счётчик способности
    int coins = 0;       // монеты, которые выпадают при смерти
    std::string art;     // ключ картинки (assets/<art>)
    bool alive() const { return hp > 0; }
};

std::vector<Enemy> makeEnemies(int difficulty, Rng& rng, int coinBonusPct = 0);  // группа врагов по сложности 1..3
// Элитный отряд: элитный маг, элитный вор и двое телохранителей (рыцари или
// бандиты). Каждый по отдельности слабее босса, но бой тяжелее 3-звёздочного.
std::vector<Enemy> makeEliteEnemies(int difficulty, Rng& rng, int coinBonusPct = 0);
Enemy makeBoss(int bossId);

// Масштабирование врагов по этажам. Один и тот же множитель применяется ко всем
// врагам боя, включая призывов и порождения, чтобы этаж нельзя было «обойти».
struct EnemyScale {
    int hpPct = 100, atkPct = 100, defBonus = 0, coinPct = 100;
};
EnemyScale enemyScaleForFloor(int floor);
void scaleEnemy(Enemy& e, const EnemyScale& scale);

// Описание попадания/лечения: по нему интерфейс рисует числа и вспышки.
struct CombatHit {
    bool targetHero = false;
    int idx = 0;
    int amount = 0;
    bool heal = false;
    bool crit = false;
    bool killed = false;
    int coins = 0;       // монеты, выпавшие с убитого врага
    bool shield = false; // это щит, а не лечение (для тестов и подсказок интерфейса)
};

// Одно действие в бою: кто, какого рода и по кому.
struct CombatAction {
    enum Kind { Melee, Ranged, Heal, Potion, Effect, Shout };
    Kind kind = Melee;
    bool actorHero = true;
    int actor = -1;  // -1: нет актёра (зелье, регенерация)
    std::vector<CombatHit> hits;
    std::string text;  // для Shout: надпись над актёром
};

// Автобой: один вызов step() = одно действие одного участника.
class Combat {
public:
    Combat(Party& party, std::vector<Enemy> enemies, Rng& rng, int bossId = -1, int floor = 1);

    void step(std::vector<std::string>& log);
    bool finished() const;
    bool heroesWon() const;
    const std::vector<Enemy>& enemies() const { return enemies_; }
    int round() const { return round_; }
    int slotCount() const { return slotCount_; }
    void setDamageReduction(int pct) { dmgReducePct_ = std::max(0, std::min(60, pct)); }  // «Закалённые доспехи»
    int bossId() const { return bossId_; }
    // События последнего вызова step() (зелья, регенерация, само действие, реакции).
    const std::vector<CombatAction>& events() const { return events_; }
    // Короткая подсказка о текущем состоянии боя с боссом (пустая для обычных боёв).
    std::string status() const;
    // Лечение с учётом расовых бонусов (источник нужен для Трэнта).
    int healHero(int idx, int amount, int healerIdx = -1, bool lifesteal = false);
    // Суммарный щит героя (Земля/Аасимар, Воин, Полководец, Шифтер) для интерфейса.
    int shieldOf(int idx) const;

    // --- сохранение середины боя ---
    void save(std::ostream& os) const;
    static std::unique_ptr<Combat> restore(Party& party, Rng& rng, std::istream& is);

private:
    Combat(Party& party, Rng& rng) : party_(party), rng_(rng) {}  // только для restore

    struct Actor { bool hero; int idx; int spd; };

    void startRound(std::vector<std::string>& log);
    void grantWarlordShield(std::vector<std::string>& log);
    void syncEnemyBoundSize();  // новые враги (призывы, деления) тоже могут быть связаны
    void heroAct(int i, std::vector<std::string>& log);
    void heroActInner(int i, std::vector<std::string>& log);
    void enemyAct(int i, std::vector<std::string>& log);

    void flushStolen(std::vector<std::string>& log);
    int mostWoundedHero() const;
    int pickWeightedHero();
    int pickWeakestHero() const;
    int ableCount() const;
    bool anyMinionAlive() const;
    int findBoss(int bossId) const;
    int freeSlot() const;
    // Пассивки Земли работают, только пока Монах реально в бою: проглоченный
    // Пожирателем герой не даёт щит и не перераспределяет урон.
    bool monkGuards(int idx) const;

    int heroDamage(int heroIdx, const Hero& h, const Enemy& e, int atkValue, bool magic, bool ranged) const;
    int hurtHero(int ei, int target, int dmg, CombatAction& act, std::vector<std::string>& log);
    // Внутренний удар: щит, перенаправление Земли и отражение Ветра.
    // allowRedirect=false используется для уже перенаправленной части урона.
    int hurtHeroRaw(int ei, int target, int dmg, CombatAction& act, std::vector<std::string>& log,
                    bool allowRedirect, bool allowShield);
    // Щит Полководца живёт до конца боя и гасит урон до обнуления.
    int absorbWarlordShield(int target, int dmg, std::vector<std::string>& log);
    // Воин поднимает щит после удара; щит живёт до конца боя, пока не пробьют.
    int absorbWarriorShield(int target, int dmg, std::vector<std::string>& log);
    void reflectToEnemy(int ei, int target, int dmg, std::vector<std::string>& log);
    void heroShout(int i, const std::string& text);
    void aoeHeroes(int ei, int dmg, bool magic, CombatAction& act, std::vector<std::string>& log);
    void shout(int ei, const std::string& text);
    void afterHeroAction(const std::vector<int>& killed, std::vector<std::string>& log);
    void onEnemyDeath(int ei, std::vector<std::string>& log);
    void releaseSwallowed(std::vector<std::string>& log);
    void summonSkeletons(int ei, std::vector<std::string>& log);

    Party& party_;
    std::vector<Enemy> enemies_;
    Rng& rng_;
    std::vector<Actor> queue_;
    std::vector<CombatAction> events_;
    size_t qi_ = 0;
    int round_ = 0;
    int bossId_ = -1;
    int slotCount_ = 1;
    int dmgReducePct_ = 0;
    EnemyScale scale_;
    std::vector<int> spellCharge_;   // счётчик Мага до взрыва и Кукловода до связи (раз в 3 атаки)
    std::vector<int> paladinHeal_;   // счётчик атак Паладина до лечения (раз в 2 хода)
    std::vector<int> crossbowReload_;  // Арбалет Лучника: 1 = следующий ход уходит на перезарядку
    std::vector<int> guardShield_;   // щит Земли: поглощает урон союзника до конца раунда
    std::vector<int> warriorShield_; // щит Воина: 5 + ЗАЩ/3 после каждого удара, до конца боя
    std::vector<int> warlordShield_; // щит Полководца: до конца боя, тратится только при уроне
    bool warlordShieldGiven_ = false;
    std::vector<int> redirected_;    // сколько урона Монах-Земля уже перевёл на себя за раунд
    std::vector<int> enemyBound_;    // Кукловод: 1 = враг пропустит следующий ход
    // Расовые эффекты, живущие только внутри одного боя.
    std::vector<bool> hidden_;       // Тёмный эльф: не цель одиночных атак, пока не проявился
    std::vector<bool> undyingUsed_;  // Нежить: воскрешение один раз за бой
    std::vector<bool> shifterUsed_;  // Шифтер: «смена формы» один раз за бой
    std::vector<int> shifterTurns_;  // Шифтер: сколько его атак ещё осталось с бонусом
    std::vector<int> shifterShield_; // Шифтер: щит, поглощающий урон, пока не израсходован

    // механики боссов
    int swallowed_ = -1;       // индекс проглоченного героя
    int swallowLeft_ = 0;      // сколько урона по Пожирателю ещё нужно
    bool releaseNow_ = false;
    int stolenAccum_ = 0;      // украденное друидом лечение (за текущее действие)
    int stolenTarget_ = -1;
};

}  // namespace dc
