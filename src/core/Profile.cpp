#include "Profile.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "Util.h"

namespace dc {

const std::vector<Achievement>& achievements() {
    static const std::vector<Achievement> list = [] {
        // Награда зависит от сложности достижения: рядовой босс/герой - 2,
        // элитный босс - 3-4, открытый вариант - 5, особые победы - 6-8.
        static const int bossReward[kBossCount] = {2, 3, 3, 4, 3, 2, 3, 4};
        std::vector<Achievement> v;
        for (int b = 0; b < kBossCount; ++b)
            v.push_back({b, "Боссы", "Победа: " + bossInfo(b).name, "Победить босса: " + bossInfo(b).name + ".",
                         bossReward[b]});
        const auto roster = heroRoster();
        for (size_t i = 0; i < roster.size(); ++i) { const auto& h = roster[i];
            v.push_back({100 + static_cast<int>(h.role), "Герои", "Путь героя: " + h.name,
                         "Победить босса с героем " + h.name + " в отряде.", 2}); }
        // Варианты живут на тех же карточках, но роли и достижения у них свои.
        // Старые сохранения не ломаются: ID добавлялись только в конец Role.
        const struct Variant { Role role; const char* name; const char* desc; } variants[] = {
            {Role::Paladin,   "Паладин",   "вариант Воина"},
            {Role::Druid,     "Друид",     "вариант Жрицы"},
            {Role::Puppeteer, "Кукловод",  "вариант Мага"},
            {Role::Assassin,  "Ассасин",   "вариант Вора"},
            {Role::Warlord,   "Полководец","вариант Берсерка"},
            {Role::Seidmard,  "Сейдмард",  "вариант Барда"},
            {Role::Crossbowman, "Арбалетчик", "вариант Лучника"},
        };
        for (const auto& var : variants)
            v.push_back({100 + static_cast<int>(var.role), "Герои",
                         std::string("Путь героя: ") + var.name,
                         std::string("Победить босса с ") + var.name + " (" + var.desc + ") в отряде.", 5});
        v.push_back({200, "Особые", "Без потерь", "Победить босса, не потеряв ни одного героя (воскрешённый тоже считается потерей).", 6});
        v.push_back({201, "Особые", "Последний герой", "Победить босса, когда в живых остался лишь один герой.", 8});
        v.push_back({202, "Этажи", "Второй этаж", "Победить босса на втором этаже.", 4});
        v.push_back({203, "Этажи", "Третий этаж", "Победить босса на третьем этаже.", 6});
        return v;
    }();
    return list;
}

RunReward Profile::recordFloorClear(const RunSummary& s) {
    RunReward r;
    if (s.bossId >= 0 && s.bossId < kBossCount) ++bossWins[s.bossId];
    if (s.floor >= 0 && s.floor < static_cast<int>(floorWins.size())) ++floorWins[s.floor];
    for (Role role : s.squad) {
        const int i = static_cast<int>(role);
        if (i >= 0 && i < static_cast<int>(heroWins.size())) ++heroWins[i];
    }
    r.bossArtifacts = kBossArtifacts;
    for (const auto& a : achievements()) {
        if (isUnlocked(a.id)) continue;
        bool ok = false;
        if (a.id < kBossCount) ok = bossWins[a.id] > 0;
        else if (a.id == 202) ok = floorWins[2] > 0;
        else if (a.id == 203) ok = floorWins[3] > 0;
        else if (a.id >= 100) {
            const int idx = a.id - 100;
            if (idx >= 0 && idx < static_cast<int>(heroWins.size())) ok = heroWins[idx] > 0;
        }
        if (!ok) continue;
        unlocked.insert(a.id);
        r.newAchievements.push_back(a.id);
        r.achievementArtifacts += a.reward;
    }
    artifacts += r.total();
    artifactsEarned += r.total();
    return r;
}

RunReward Profile::recordRun(const RunSummary& s) {
    RunReward r;
    ++runs;
    if (!s.victory) return r;
    ++wins;
    if (!s.bossRewarded) {
        if (s.bossId >= 0 && s.bossId < kBossCount) ++bossWins[s.bossId];
        if (s.floor >= 0 && s.floor < static_cast<int>(floorWins.size())) ++floorWins[s.floor];
        for (Role role : s.squad) {
            const int i = static_cast<int>(role);
            if (i >= 0 && i < static_cast<int>(heroWins.size())) ++heroWins[i];
        }
        r.bossArtifacts = kBossArtifacts;
    }
    if (s.casualties == 0) ++flawlessWins;
    if (s.aliveAtEnd == 1) ++lastStandWins;

    for (const auto& a : achievements()) {
        if (isUnlocked(a.id)) continue;
        bool ok = false;
        if (a.id < kBossCount) ok = bossWins[a.id] > 0;
        else if (a.id == 200) ok = flawlessWins > 0;
        else if (a.id == 201) ok = lastStandWins > 0;
        else if (a.id == 202) ok = floorWins[2] > 0;
        else if (a.id == 203) ok = floorWins[3] > 0;
        else if (a.id >= 100) {
            const int idx = a.id - 100;
            if (idx >= 0 && idx < static_cast<int>(heroWins.size())) ok = heroWins[idx] > 0;
        }
        if (!ok) continue;
        unlocked.insert(a.id);
        r.newAchievements.push_back(a.id);
        r.achievementArtifacts += a.reward;
    }
    artifacts += r.total();
    artifactsEarned += r.total();
    return r;
}

bool Profile::buyUpgrade(int u) {
    if (u < 0 || u >= kUpgradeCount || meta.maxed(u)) return false;
    const int cost = meta.nextCost(u);
    if (cost <= 0 || artifacts < cost) return false;
    artifacts -= cost;
    ++meta.level[u];
    return true;
}

bool Profile::buyVariant(Role r) {
    if (!isLockedVariant(r) || isVariantUnlocked(r)) return false;
    if (artifacts < kVariantUnlockCost) return false;
    artifacts -= kVariantUnlockCost;
    unlockedVariants.insert(static_cast<int>(r));
    return true;
}

// ---------------------------------------------------------------- сохранение

std::string Profile::serialize() const {
    std::ostringstream o;
    o << "dc_profile " << kProfileVersion << "\n";
    o << "artifacts " << artifacts << "\n";
    o << "earned " << artifactsEarned << "\n";
    o << "runs " << runs << "\n";
    o << "wins " << wins << "\n";
    o << "flawless " << flawlessWins << "\n";
    o << "laststand " << lastStandWins << "\n";
    o << "bosswins";
    for (int v : bossWins) o << " " << v;
    o << "\nherowins";
    for (int v : heroWins) o << " " << v;
    o << "\nfloorwins";
    for (int v : floorWins) o << " " << v;
    o << "\nunlocked";
    for (int id : unlocked) o << " " << id;
    o << "\nvariants";
    for (int role : unlockedVariants) o << " " << role;
    o << "\nmeta";
    for (int v : meta.level) o << " " << v;
    o << "\n";
    return o.str();
}

Profile Profile::parse(const std::string& text) {
    Profile p;
    std::istringstream in(text);
    std::string line;
    auto nonNeg = [](int v) { return std::max(0, v); };

    // Версия 1 не знала об открытых подклассах. Чтобы старые игроки не потеряли
    // доступ к вариантам, для неё открываем все альтернативные роли.
    int version = 1;
    bool hasHeader = false;
    if (std::getline(in, line)) {
        std::istringstream hs(line);
        std::string magic;
        if (hs >> magic >> version && magic == "dc_profile") hasHeader = true;
        else in.clear(), in.seekg(0);
    }
    const bool legacy = !hasHeader || version < 2;

    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        if (!(ls >> key)) continue;
        if (key == "artifacts") { ls >> p.artifacts; p.artifacts = nonNeg(p.artifacts); }
        else if (key == "earned") { ls >> p.artifactsEarned; p.artifactsEarned = nonNeg(p.artifactsEarned); }
        else if (key == "runs") { ls >> p.runs; p.runs = nonNeg(p.runs); }
        else if (key == "wins") { ls >> p.wins; p.wins = nonNeg(p.wins); }
        else if (key == "flawless") { ls >> p.flawlessWins; p.flawlessWins = nonNeg(p.flawlessWins); }
        else if (key == "laststand") { ls >> p.lastStandWins; p.lastStandWins = nonNeg(p.lastStandWins); }
        else if (key == "bosswins") { for (int& v : p.bossWins) { if (!(ls >> v)) break; v = nonNeg(v); } }
        else if (key == "herowins") { for (int& v : p.heroWins) { if (!(ls >> v)) break; v = nonNeg(v); } }
        else if (key == "floorwins") { for (int& v : p.floorWins) { if (!(ls >> v)) break; v = nonNeg(v); } }
        else if (key == "unlocked") {
            int id;
            while (ls >> id)
                for (const auto& a : achievements())
                    if (a.id == id) p.unlocked.insert(id);
        } else if (key == "variants") {
            int role;
            while (ls >> role)
                if (role >= 0 && role <= static_cast<int>(Role::Crossbowman) && isLockedVariant(static_cast<Role>(role)))
                    p.unlockedVariants.insert(role);
        } else if (key == "meta") {
            for (int u = 0; u < kUpgradeCount; ++u) {
                int v = 0;
                if (!(ls >> v)) break;
                p.meta.level[u] = std::max(0, std::min(upgradeInfo(u).maxLevel, v));
            }
        }
    }
    if (legacy) {
        for (int role = 0; role <= static_cast<int>(Role::Crossbowman); ++role)
            if (isLockedVariant(static_cast<Role>(role))) p.unlockedVariants.insert(role);
    }
    // Старые сборки успевали записать в пустой профиль «runs 1» ещё до первого
    // настоящего забега (или он переносился из устаревшего файла рядом с exe).
    // Если никакого прогресса нет, счётчик забегов должен начинаться с нуля.
    const bool noProgress =
        p.artifacts == 0 && p.artifactsEarned == 0 && p.wins == 0 && p.flawlessWins == 0 &&
        p.lastStandWins == 0 && p.unlocked.empty() &&
        std::all_of(p.bossWins.begin(), p.bossWins.end(), [](int v) { return v == 0; }) &&
        std::all_of(p.heroWins.begin(), p.heroWins.end(), [](int v) { return v == 0; }) &&
        std::all_of(p.floorWins.begin(), p.floorWins.end(), [](int v) { return v == 0; }) &&
        std::all_of(p.meta.level.begin(), p.meta.level.end(), [](int v) { return v == 0; });
    if (noProgress && p.runs == 1) p.runs = 0;
    return p;
}

bool Profile::saveFile(const std::string& path) const {
    // Пишем через временный файл: сбой посреди записи не должен испортить профиль.
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return false;
        f << serialize();
        if (!f) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        // На некоторых ФС замена существующего файла запрещена. Удаляем старый
        // только после успешной записи нового; при неудаче возвращаем ошибку.
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        ec.clear();
        std::filesystem::rename(tmp, path, ec);
    }
    return !ec;
}

Profile Profile::loadFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) return Profile{};
    std::ostringstream ss;
    ss << f.rdbuf();
    return parse(ss.str());
}

}  // namespace dc
