#include "game/Game.h"
#include "game/ui/Theme.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "core/Util.h"

namespace dc {
using namespace ui;

namespace {

// Папка постоянных сохранений. Держим её вне папки сборки: пересборка,
// очистка out/ или запуск другой сборки не должны выглядеть как потеря
// прогресса. Если %APPDATA% недоступна, остаёмся рядом с exe.
std::string saveDirectory() {
    std::string appData;
#if defined(_MSC_VER)
    char* raw = nullptr;
    size_t len = 0;
    if (_dupenv_s(&raw, &len, "APPDATA") == 0 && raw) {
        appData = raw;
        std::free(raw);
    }
#else
    if (const char* raw = std::getenv("APPDATA"); raw) appData = raw;
#endif
    if (!appData.empty()) {
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::path(appData) / "DungeonCards";
        std::filesystem::create_directories(dir, ec);
        if (!ec) return dir.string();
    }
    return GetApplicationDirectory();
}

// Один раз переносим старый сейв, который лежал рядом с exe.
void migrateSaveFile(const std::string& from, const std::string& to) {
    if (from.empty() || from == to) return;
    std::error_code ec;
    if (std::filesystem::exists(from, ec) && !std::filesystem::exists(to, ec))
        std::filesystem::copy_file(from, to, std::filesystem::copy_options::none, ec);
}

bool writeAtomic(const std::string& path, const std::string& data) {
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return false;
        f << data;
        if (!f) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        ec.clear();
        std::filesystem::rename(tmp, path, ec);
    }
    return !ec;
}

void saveCard(std::ostream& os, const Card& c) {
    os << ' ' << static_cast<int>(c.type) << ' ' << c.difficulty << ' ' << static_cast<int>(c.doors) << ' '
       << cardSaveVariant(c);
}

bool loadCard(std::istream& is, Card& c) {
    int type = 0, doors = 0, variant = -1;
    if (!(is >> type >> c.difficulty >> doors >> variant)) return false;
    if (type < static_cast<int>(RoomType::Start) || type > static_cast<int>(RoomType::Event)) return false;
    if (doors < 0 || doors > 15 || variant < -1 || variant >= kBossCount) return false;
    c.type = static_cast<RoomType>(type);
    c.doors = static_cast<uint8_t>(doors);
    // Старые сейвы хранили в этом поле только номер босса (-1 у прочих карт),
    // новые - ещё и черту элитного боя; cardApplyVariant понимает оба случая.
    cardApplyVariant(c, variant);
    return true;
}

void saveDeck(std::ostream& os, const Deck& d) {
    os << d.cards().size();
    for (const Card& c : d.cards()) saveCard(os, c);
    os << ' ' << d.next();
}

bool loadDeck(std::istream& is, Deck& d) {
    size_t n = 0;
    if (!(is >> n) || n > 256) return false;
    std::vector<Card> cards(n);
    for (Card& c : cards)
        if (!loadCard(is, c)) return false;
    size_t next = 0;
    if (!(is >> next) || next > n) return false;
    return d.restore(cards, next);
}

}  // namespace

// Точка сборки игры: жизненный цикл, состояние забега и диспетчер экранов.

// ------------------------------------------------------------ жизненный цикл

Game::Game() {
    // Постоянные сейвы живут в %APPDATA%\DungeonCards и не зависят от того,
    // из какой папки и какой сборкой запущена игра. Старые файлы рядом с exe
    // переносим один раз, чтобы прогресс не потерялся при обновлении.
    const std::string appDir = GetApplicationDirectory();
    const std::string saveDir = saveDirectory();
    profilePath_ = (std::filesystem::path(saveDir) / "profile.sav").string();
    runPath_ = (std::filesystem::path(saveDir) / "run.sav").string();
    if (!appDir.empty()) {
        migrateSaveFile((std::filesystem::path(appDir) / "profile.sav").string(), profilePath_);
        migrateSaveFile((std::filesystem::path(appDir) / "run.sav").string(), runPath_);
    }
    loadSettings();
    // Папка с картинками: рядом с игрой или на уровень-два выше.
    for (const char* dir : {"assets", "../assets", "../../assets"}) {
        if (DirectoryExists(dir)) {
            assetDir_ = dir;
            break;
        }
    }
    // Без FLAG_WINDOW_HIGHDPI: raylib держит screen == framebuffer без
    // дополнительного DPI-преобразования.
    // Полноэкранный режим — безрамочное окно на весь монитор: видеорежим не
    // меняется, поэтому окно не дёргается и реле монитора не щёлкает.
    unsigned int flags = FLAG_WINDOW_RESIZABLE;
    if (settings_.fullscreen) flags |= FLAG_WINDOW_UNDECORATED | FLAG_WINDOW_TOPMOST;
    SetConfigFlags(flags);
    InitWindow(settings_.width, settings_.height, "Dungeon Cards - prototype");
    SetExitKey(KEY_NULL);  // Esc открывает меню, а не закрывает игру
    SetTargetFPS(60);

    // Интерфейс рисуется в логических координатах 1280x720, но буфер создаётся
    // в реальном размере окна - так текст остаётся чётким на любом экране.
    buildResolutionList();
    applyDisplay();
    syncRenderTarget();

    // Шрифт с кириллицей: assets/font.ttf или системный шрифт Windows.
    // Атлас грузим с запасом, иначе крупный текст (заголовки) будет мыльным.
    const int mon0 = GetCurrentMonitor();
    const float monitorScale = std::min(GetMonitorWidth(mon0) / static_cast<float>(kScreenW),
                                        GetMonitorHeight(mon0) / static_cast<float>(kScreenH));
    const int fontBase = std::min(256, std::max(48, static_cast<int>(std::ceil(64.f * std::max(1.f, monitorScale)))));
    std::vector<int> cps;
    for (int c = 32; c < 127; ++c) cps.push_back(c);
    for (int c = 0x410; c <= 0x44F; ++c) cps.push_back(c);
    cps.push_back(0x401);
    cps.push_back(0x451);
    const std::string bundled = assetDir_ + "/font.ttf";
    const char* candidates[] = {bundled.c_str(), "C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf"};
    for (const char* path : candidates) {
        if (FileExists(path)) {
            font_ = LoadFontEx(path, fontBase, cps.data(), static_cast<int>(cps.size()));
            ownFont_ = font_.texture.id != 0;
            if (ownFont_) break;
        }
    }
    if (!ownFont_) font_ = GetFontDefault();
    SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);

    loadProfile();
    roster_ = heroRoster();
    resetForNewRun();
    rollRun();

    // Вычисляем высоты сразу при старте, чтобы скроллбар работал с первого кадра
    const int totalRows = (static_cast<int>(roster_.size()) + 3) / 4;
    selContentH_ = static_cast<float>(totalRows * (kSelCardH + kSelGap));
    selViewH_ = 590.f - kSelY;

    screen_ = Screen::MainMenu;
}

Game::~Game() {
    // Закрытие окна не должно терять ни забег, ни постоянный прогресс.
    // Если игрок закрыл игру прямо в походе/на паузе, сначала переносим
    // остаток артефактов из Run в профиль, иначе он пропадёт.
    if (run_ && (screen_ == Screen::Run || (screen_ == Screen::Pause && prevScreen_ == Screen::Run)))
        syncArtifactsFromRun(true);
    saveProfile();
    saveRun();
    if (ownFont_) UnloadFont(font_);
    for (auto& kv : tex_)
        if (kv.second.id != 0) UnloadTexture(kv.second);
    UnloadRenderTexture(target_);
    CloseWindow();
}

void Game::run() {
    while (!WindowShouldClose() && !quit_) {
        syncRenderTarget();              // окно могли растянуть или переключить в fullscreen
        update(GetFrameTime());

        BeginTextureMode(target_);
        ClearBackground(kBg);
        rlPushMatrix();
        rlLoadIdentity();
        rlScalef(targetW_ / static_cast<float>(kScreenW), targetH_ / static_cast<float>(kScreenH), 1.f);
        draw();
        rlPopMatrix();
        EndTextureMode();

        BeginDrawing();
        ClearBackground(Color{0, 0, 0, 255});
        float sx, sy, ox, oy;
        viewTransform(sx, sy, ox, oy);
        DrawTexturePro(target_.texture, Rectangle{0.f, 0.f, static_cast<float>(targetW_), -static_cast<float>(targetH_)},
                       Rectangle{ox, oy, kScreenW * sx, kScreenH * sy},
                       Vector2{0.f, 0.f}, 0.f, Color{255, 255, 255, 255});
        if (displayFade_ > 0.f) {
            const int a = static_cast<int>(std::clamp(displayFade_, 0.f, 1.f) * 255.f);
            DrawRectangle(0, 0, GetRenderWidth(), GetRenderHeight(),
                          Color{0, 0, 0, static_cast<unsigned char>(a)});
        }
        EndDrawing();
    }
}

// ------------------------------------------------------------------ профиль

void Game::loadProfile() { profile_ = Profile::loadFile(profilePath_); }
void Game::saveProfile() const { profile_.saveFile(profilePath_); }

// ---------------------------------------------------------- сохранение забега

bool Game::hasRunSave() const { return FileExists(runPath_.c_str()); }

void Game::deleteRunSave() {
    std::error_code ec;
    std::filesystem::remove(runPath_, ec);
    std::filesystem::remove(runPath_ + ".tmp", ec);
    autoSaveTimer_ = 0.f;
}

void Game::syncArtifactsFromRun(bool countEarned) {
    if (!run_) return;
    const int current = run_->artifacts();
    if (current == profile_.artifacts) return;
    if (countEarned && current > profile_.artifacts)
        profile_.artifactsEarned += current - profile_.artifacts;
    profile_.artifacts = current;
    saveProfile();  // артефакты не должны откатываться при аварийном закрытии
}

bool Game::canSaveRun() const {
    if (!runActive_ || screen_ == Screen::Result) return false;
    Screen s = screen_ == Screen::Pause ? prevScreen_ : screen_;
    // Меню и его подэкраны не теряют активный забег: сейв пишем для экрана,
    // с которого игрок в них ушёл (важно после покупок в «Наследии»).
    if (s == Screen::MainMenu || s == Screen::Settings || s == Screen::Achievements ||
        s == Screen::Legacy || s == Screen::Guide)
        s = saveScreen_;
    if (s != Screen::Select && s != Screen::RaceSelect && s != Screen::Build && s != Screen::Run) return false;
    if (run_ && run_->finished()) return false;
    return true;
}

bool Game::saveRun() {
    if (!canSaveRun()) return false;
    Screen s = screen_ == Screen::Pause ? prevScreen_ : screen_;
    if (s == Screen::MainMenu || s == Screen::Settings || s == Screen::Achievements ||
        s == Screen::Legacy || s == Screen::Guide)
        s = saveScreen_;
    char mode = 'S';
    if (s == Screen::Build) mode = 'B';
    else if (s == Screen::Run) mode = 'R';
    else if (s == Screen::RaceSelect) mode = 'C';

    std::ostringstream os;
    os << "dc_run 1\n";
    os << "screen " << static_cast<int>(s) << '\n';
    os << "floor " << currentFloor_ << '\n';
    os << "boss " << bossId_ << ' ' << bossPick_ << ' ' << offered_[0] << ' ' << offered_[1] << ' ' << offered_[2] << '\n';
    os << "nextseed " << nextSeed_ << '\n';

    os << "defeated " << defeatedBosses_.size();
    for (int b : defeatedBosses_) os << ' ' << b;
    os << '\n';

    os << "chosen " << roster_.size();
    for (size_t i = 0; i < roster_.size() && i < kMaxRoster; ++i) os << ' ' << (chosen_[i] ? 1 : 0);
    os << '\n';

    os << "rng ";
    rng_.saveState(os);
    os << '\n';

    Party rosterParty;
    rosterParty.heroes = roster_;
    os << "roster\n";
    saveParty(os, rosterParty);

    os << "selection " << selScroll_ << ' ' << raceHero_;
    for (int v : racePick_) os << ' ' << v;
    for (int v : offeredRaces_) os << ' ' << v;
    os << '\n';

    os << "wallet " << profile_.artifacts << ' ' << profile_.artifactsEarned << '\n';
    os << "mode " << mode << '\n';

    // Отряд между этажами хранится отдельно от строительства: без него
    // загрузка на экране выбора потеряла бы снаряжение и монеты.
    os << "hasrun " << (run_ ? 1 : 0) << '\n';
    if (run_) {
        run_->save(os);
        os << '\n';
    }

    if (mode == 'B') {
        os << "build " << selected_ << ' ' << placementsLeft_ << ' ' << discardsLeft_ << '\n';
        os << "hand";
        for (const Slot& slot : hand_) {
            os << ' ' << (slot.has ? 1 : 0);
            if (slot.has) saveCard(os, slot.card);
        }
        os << "\nbossslot " << (bossSlot_.has ? 1 : 0);
        if (bossSlot_.has) saveCard(os, bossSlot_.card);
        os << "\ndeck ";
        saveDeck(os, deck_);
        os << "\ndungeon\n";
        dungeon_.save(os);
        os << '\n';
    }

    if (!writeAtomic(runPath_, os.str())) return false;
    autoSaveTimer_ = 0.f;
    return true;
}

bool Game::loadRun() {
    std::ifstream f(runPath_);
    if (!f) return false;
    std::ostringstream buf;
    buf << f.rdbuf();
    std::istringstream is(buf.str());

    std::string magic, tag;
    int version = 0;
    if (!(is >> magic >> version) || magic != "dc_run" || version != 1) return false;

    int screenInt = 0, floor = 0, bossId = 0, bossPick = 0, offered[3] = {0, 0, 0};
    if (!(is >> tag) || tag != "screen" || !(is >> screenInt)) return false;
    if (!(is >> tag) || tag != "floor" || !(is >> floor) || floor < 1 || floor > 99) return false;
    if (!(is >> tag) || tag != "boss" ||
        !(is >> bossId >> bossPick >> offered[0] >> offered[1] >> offered[2]))
        return false;
    if (bossId < 0 || bossId >= kBossCount || bossPick < 0 || bossPick > 2) return false;
    for (int b : offered)
        if (b < 0 || b >= kBossCount) return false;

    uint32_t nextSeed = 1;
    if (!(is >> tag) || tag != "nextseed" || !(is >> nextSeed)) return false;

    size_t defeatedCount = 0;
    if (!(is >> tag) || tag != "defeated" || !(is >> defeatedCount) || defeatedCount > kBossCount) return false;
    std::vector<int> defeated(defeatedCount);
    for (int& b : defeated) {
        if (!(is >> b) || b < 0 || b >= kBossCount) return false;
    }

    size_t chosenCount = 0;
    if (!(is >> tag) || tag != "chosen" || !(is >> chosenCount) || chosenCount > kMaxRoster) return false;
    std::vector<bool> chosen(chosenCount, false);
    for (size_t i = 0; i < chosenCount; ++i) {
        int v = 0;
        if (!(is >> v)) return false;
        chosen[i] = v != 0;
    }

    if (!(is >> tag) || tag != "rng") return false;
    Rng rng;
    if (!rng.loadState(is)) return false;

    if (!(is >> tag) || tag != "roster") return false;
    Party rosterParty;
    if (!loadParty(is, rosterParty) || rosterParty.heroes.empty() || rosterParty.heroes.size() > kMaxRoster)
        return false;

    float selScroll = 0.f;
    int raceHero = 0, racePick[kPartySize] = {-1, -1, -1, -1}, offeredRaces[6] = {0, 1, 2, 3, 4, 5};
    if (!(is >> tag) || tag != "selection" || !(is >> selScroll >> raceHero)) return false;
    if (raceHero < 0 || raceHero >= kPartySize) return false;
    for (int& v : racePick)
        if (!(is >> v) || v < -1 || v >= 6) return false;
    for (int& v : offeredRaces)
        if (!(is >> v) || v < 0 || v >= kRaceCount) return false;

    int savedArtifacts = 0, savedEarned = 0;
    if (!(is >> tag) || tag != "wallet" || !(is >> savedArtifacts >> savedEarned)) return false;
    savedArtifacts = std::max(0, savedArtifacts);
    savedEarned = std::max(0, savedEarned);

    char mode = 0;
    if (!(is >> tag) || tag != "mode" || !(is >> mode)) return false;
    if (mode != 'B' && mode != 'R' && mode != 'S' && mode != 'C') return false;
    if (screenInt < static_cast<int>(Screen::MainMenu) || screenInt > static_cast<int>(Screen::Guide)) return false;
    const Screen savedScreen = static_cast<Screen>(screenInt);
    if (mode == 'B' && savedScreen != Screen::Build) return false;
    if (mode == 'R' && savedScreen != Screen::Run) return false;
    if (mode == 'S' && savedScreen != Screen::Select) return false;
    if (mode == 'C' && savedScreen != Screen::RaceSelect) return false;
    if (mode == 'C' && floor != 1) return false;  // расы выбираются только в начале забега

    // Сначала читаем всё во временные объекты: повреждённый файл не должен
    // наполовину менять текущее состояние игры.
    Deck deck;
    Dungeon dungeon;
    Slot hand[kHand];
    Slot bossSlot;
    int selected = 0, placements = 0, discards = 0;
    std::unique_ptr<Run> run;

    int hasRun = 0;
    if (!(is >> tag) || tag != "hasrun" || !(is >> hasRun)) return false;
    if (hasRun) {
        run = Run::restore(is);
        if (!run || run->finished()) return false;
        // На экране выбора/строительстве отряд ещё принадлежит прошлому этажу:
        // currentFloor_ уже увеличен, а Run::floor() показывает пройденный.
        const bool sameFloor = run->floor() == floor;
        const bool betweenFloors = (mode == 'B' || mode == 'S') && run->floor() + 1 == floor;
        if (!sameFloor && !betweenFloors) return false;
    }
    if (mode == 'R' && !run) return false;
    if (mode == 'B' && floor > 1 && !run) return false;  // на верхних этажах отряд обязан быть
    if ((mode == 'S' || mode == 'C') && floor > 1 && !run) return false;

    if (mode == 'B') {
        if (!(is >> tag) || tag != "build" || !(is >> selected >> placements >> discards)) return false;
        if (!(is >> tag) || tag != "hand") return false;
        for (Slot& slot : hand) {
            int has = 0;
            if (!(is >> has)) return false;
            slot.has = has != 0;
            if (slot.has && !loadCard(is, slot.card)) return false;
        }
        // Старые сейвы писали сразу "deck": карта босса тогда лежала в руке
        // или в колоде. Отдельный тег "bossslot" появился позже.
        if (!(is >> tag)) return false;
        bool bossSlotTagged = false;
        if (tag == "bossslot") {
            int has = 0;
            if (!(is >> has)) return false;
            bossSlot.has = has != 0;
            if (bossSlot.has && !loadCard(is, bossSlot.card)) return false;
            bossSlotTagged = true;
            if (!(is >> tag) || tag != "deck") return false;
        } else if (tag != "deck") {
            return false;
        }
        if (!loadDeck(is, deck)) return false;
        if (!bossSlotTagged || !bossSlot.has) {
            // Перенос босса из старого сейва: сначала ищем его в руке, потом
            // в неразобранной колоде. В сейве будет ровно один босс.
            if (!bossSlot.has) {
                for (Slot& slot : hand) {
                    if (slot.has && slot.card.type == RoomType::Boss) {
                        bossSlot.card = slot.card;
                        bossSlot.has = true;
                        slot.has = false;
                        break;
                    }
                }
            }
            if (!bossSlot.has) {
                const auto& cards = deck.cards();
                for (size_t i = 0; i < cards.size(); ++i) {
                    if (cards[i].type == RoomType::Boss) {
                        bossSlot.card = cards[i];
                        bossSlot.has = true;
                        deck.removeAt(i);
                        break;
                    }
                }
            }
        }
        if (!(is >> tag) || tag != "dungeon" || !Dungeon::load(is, dungeon)) return false;
        selected = std::max(0, std::min(selected, kHand - 1));
        placements = std::max(0, placements);
        discards = std::max(0, discards);
    }

    // --- применяем только после успешного разбора ---
    currentFloor_ = floor;
    defeatedBosses_ = std::move(defeated);
    bossId_ = bossId;
    bossPick_ = bossPick;
    for (int i = 0; i < 3; ++i) offered_[i] = offered[i];
    nextSeed_ = nextSeed;
    rng_ = rng;
    roster_ = std::move(rosterParty.heroes);
    for (int i = 0; i < kMaxRoster; ++i) chosen_[i] = i < static_cast<int>(chosen.size()) ? chosen[i] : false;
    selScroll_ = selScroll;
    selScrollTarget_ = selScroll;
    raceHero_ = raceHero;
    for (int i = 0; i < kPartySize; ++i) racePick_[i] = racePick[i];
    for (int i = 0; i < 6; ++i) offeredRaces_[i] = offeredRaces[i];

    if (mode == 'B') {
        run_ = std::move(run);
        deck_ = std::move(deck);
        dungeon_ = std::move(dungeon);
        for (int i = 0; i < kHand; ++i) hand_[i] = hand[i];
        // В старом сейве босс мог занимать карту руки: освободившийся слот
        // добираем из колоды, чтобы рука снова была полной.
        for (Slot& slot : hand_)
            if (!slot.has) refill(slot);
        bossSlot_ = bossSlot;
        bossSelected_ = false;
        selected_ = selected;
        placementsLeft_ = placements;
        discardsLeft_ = discards;
    } else {
        run_ = std::move(run);
        // Подземелье текущего этажа нужно интерфейсу и следующему строительству.
        if (run_) dungeon_ = run_->dungeon();
        else dungeon_ = Dungeon();
        for (auto& slot : hand_) slot.has = false;
        bossSlot_.has = false;
        bossSelected_ = false;
    }

    // Кошелёк профиля — источник истины, но run.sav может быть новее.
    // artifactsEarned растёт монотонно, поэтому это надёжная «ревизия»:
    // если в сейве забега заработано больше, значит он записан позже профиля.
    const int profileEarned = profile_.artifactsEarned;
    if (savedEarned > profileEarned) profile_.artifacts = savedArtifacts;
    profile_.artifactsEarned = std::max(profileEarned, savedEarned);
    // Это же защищает от возврата артефактов, потраченных в «Наследии»
    // уже после сохранения забега: трата не меняет earned, поэтому
    // остаётся профильный (уже уменьшенный) остаток.
    if (run_) run_->setArtifacts(profile_.artifacts);
    saveProfile();

    screen_ = savedScreen;
    runActive_ = true;
    saveScreen_ = savedScreen;
    menuMsg_.clear();
    menuMsgBad_ = false;
    resultText_.clear();
    resultWin_ = false;
    lastReward_ = RunReward{};
    runRecorded_ = false;
    newGameConfirm_ = false;
    newGameFromMenu_ = false;
    paused_ = false;
    inRest_ = false;
    showBossCard_ = false;
    invOpen_ = false;
    invSel_ = -1;
    invMsg_.clear();
    restStage_ = 0;
    restActionDone_ = false;
    std::fill(std::begin(restPick_), std::end(restPick_), false);
    shopMsg_.clear();
    forgeMsg_.clear();
    stepTimer_ = endTimer_ = closeTimer_ = moveCd_ = 0.f;
    speedIdx_ = 1;
    clearAnims();

    if (run_) {
        lastFightId_ = run_->fightId();
        const Vec2i p = run_->partyPos();
        markerPos_ = {kGridX + p.x * kCell + kCell / 2.f, kGridY + p.y * kCell + kCell / 2.f + 22.f};
        setMessage("Забег восстановлен.", false);
    } else {
        selected_ = std::max(0, std::min(selected_, kHand - 1));
        setMessage("Строительство восстановлено.", false);
    }
    autoSaveTimer_ = 0.f;
    return true;
}

void Game::autosave(float dt) {
    if (!canSaveRun()) {
        autoSaveTimer_ = 0.f;
        return;
    }
    autoSaveTimer_ += dt;
    if (autoSaveTimer_ >= 1.5f) {
        saveProfile();  // страховка: профиль не должен отставать от забега
        saveRun();
    }
}

// Герои на экране выбора и в забеге уже с улучшениями Наследия (применяются ровно один раз).
void Game::refreshRoster() {
    roster_ = heroRoster();
    for (auto& h : roster_) profile_.meta.applyToHero(h);
    // Между этажами отряд берётся из Run, а карточки пересоздаются заново:
    // переносим выбранную стойку и расу, чтобы они не сбрасывались.
    if (run_) {
        const auto& keptHeroes = run_->party().heroes;
        for (auto& h : roster_) {
            for (const auto& kept : keptHeroes) {
                // Варианты живут на одной карточке: роль и имя у них другие,
                // поэтому сравниваем семейство ролей, а не точный Role.
                const bool sameSlot = (kept.role == h.role && kept.name == h.name) ||
                                      (isWarriorFamily(kept.role) && isWarriorFamily(h.role)) ||
                                      (isMageFamily(kept.role) && isMageFamily(h.role)) ||
                                      (isClericFamily(kept.role) && isClericFamily(h.role)) ||
                                      (isRogueFamily(kept.role) && isRogueFamily(h.role)) ||
                                      (isArcherFamily(kept.role) && isArcherFamily(h.role)) ||
                                      (isBerserkerFamily(kept.role) && isBerserkerFamily(h.role)) ||
                                      (isBardFamily(kept.role) && isBardFamily(h.role));
                if (sameSlot) {
                    setHeroVariant(h, heroVariant(kept));
                    setHeroRace(h, static_cast<int>(kept.race));
                    break;
                }
            }
        }
    }
}

// Итог забега: за победу над боссом - артефакты, плюс награды за новые достижения.
void Game::recordRunResult() {
    if (runRecorded_ || !run_) return;
    runRecorded_ = true;
    syncArtifactsFromRun(true);  // остаток забега переносим в постоянный профиль
    lastReward_ = profile_.recordRun(run_->summary());
    runActive_ = false;
    deleteRunSave();
    saveProfile();
}

int Game::chosenCount() const {
    int n = 0;
    for (int i = 0; i < static_cast<int>(roster_.size()) && i < kMaxRoster; ++i) n += chosen_[i] ? 1 : 0;
    return n;
}

void Game::rollRun() {
    refreshRoster();  // вдруг в «Наследии» что-то купили
    // Один набор из шести рас на весь забег; на следующем этаже он не меняется.
    // Перед каждым новым забегом берём свежее случайное зерно, иначе uiRng_
    // с фиксированным стартовым значением выдавал бы одинаковый набор рас.
    if (currentFloor_ == 1) {
        std::vector<int> all(kRaceCount);
        for (int i = 0; i < kRaceCount; ++i) all[i] = i;
        std::random_device rd;
        std::mt19937 raceRng(rd());
        std::shuffle(all.begin(), all.end(), raceRng);
        for (int i = 0; i < 6; ++i) offeredRaces_[i] = all[i];
        std::fill(racePick_, racePick_ + kPartySize, -1);
        raceHero_ = 0;
    }
    std::random_device rd;
    nextSeed_ = rd();
    Rng tmp(nextSeed_);
    auto isDefeated = [&](int id) {
        return std::find(defeatedBosses_.begin(), defeatedBosses_.end(), id) != defeatedBosses_.end();
    };
    std::vector<int> ids;
    for (int i = 0; i < kBossCount; ++i)
        if (!isDefeated(i)) ids.push_back(i);
    if (ids.size() < 3) {
        // Все боссы пройдены - начинаем новый круг, чтобы выбор всегда был из трёх.
        defeatedBosses_.clear();
        ids.clear();
        for (int i = 0; i < kBossCount; ++i) ids.push_back(i);
    }
    tmp.shuffle(ids);
    for (int i = 0; i < 3; ++i) offered_[i] = ids[i];
    bossPick_ = 0;
    bossId_ = offered_[0];
    showBossCard_ = false;
}

void Game::resetForNewRun(uint32_t seed) {
    if (seed == 0) {
        seed = nextSeed_++;  // 0 — взять следующий seed, сгенерированный для забега
    }
    currentFloor_ = 1;
    defeatedBosses_.clear();
    for (int i = 0; i < kMaxRoster; ++i) chosen_[i] = (i < kPartySize);
    run_.reset();
    lastReward_ = RunReward{};
    runRecorded_ = false;
    clearAnims();

    // сброс состояния UI/боя
    stepTimer_ = endTimer_ = closeTimer_ = moveCd_ = 0.f;
    speedIdx_ = 1;
    paused_ = false;
    inRest_ = false;
    restStage_ = 0;
    restActionDone_ = false;
    std::fill(std::begin(restPick_), std::end(restPick_), false);
    invOpen_ = false;
    invSel_ = -1;
    invMsg_.clear();
    shopMsg_.clear();
    forgeMsg_.clear();
    showBossCard_ = false;
    bossSlot_.has = false;
    bossSelected_ = false;
    message_.clear();
    messageBad_ = false;
    runActive_ = false;
}

void Game::startNewGame() {
    deleteRunSave();
    resetForNewRun();
    rollRun();
    runActive_ = true;
    saveScreen_ = Screen::Select;
    screen_ = Screen::Select;
    menuMsg_.clear();
    menuMsgBad_ = false;
    setMessage("Выбери четырёх героев и босса для похода.", false);
}

void Game::newGame(uint32_t seed) {
    rng_.reseed(seed);

    currentFloor_ = 1;
    defeatedBosses_.clear();

    deck_ = Deck(rng_, currentFloor_);
    bossSlot_.card = makeBossCard(rng_, bossId_);
    bossSlot_.has = true;
    bossSelected_ = false;
    dungeon_ = Dungeon();
    dungeon_.placeShop(rng_);
    run_.reset();
    for (auto& s : hand_) s.has = false;
    for (auto& s : hand_) refill(s);
    placementsLeft_ = profile_.meta.buildPlacements();   // база + «Мастер-строитель»
    discardsLeft_ = profile_.meta.buildDiscards();       // база + «Запасная колода»
    selected_ = 0;
    screen_ = Screen::Build;
    runActive_ = true;
    saveScreen_ = Screen::Build;
    resultText_.clear();
    resultWin_ = false;
    stepTimer_ = endTimer_ = closeTimer_ = moveCd_ = 0.f;
    speedIdx_ = 1;
    paused_ = false;
    inRest_ = false;
    invOpen_ = false;
    invSel_ = -1;
    clearAnims();
    setMessage("Выбери карту, поверни (R) и поставь рядом с дверью.", false);
}

void Game::nextFloor() {
    // Пересобираем подземелье
    dungeon_ = Dungeon();
    dungeon_.placeShop(rng_);

    // Обновляем колоду с новым боссом (bossId_ уже выбран в updateSelect).
    // Босс в колоду не входит: он лежит в отдельном слоте.
    deck_ = Deck(rng_, currentFloor_);
    bossSlot_.card = makeBossCard(rng_, bossId_);
    bossSlot_.has = true;
    bossSelected_ = false;

    // Рука карт
    for (auto& s : hand_) s.has = false;
    for (auto& s : hand_) refill(s);

    // Сброс лимитов. Говорящий ворон даёт +1 размещение на этот этаж;
    // бонусы Наследия («Мастер-строитель», «Запасная колода») действуют на всех этажах.
    placementsLeft_ = profile_.meta.buildPlacements(run_ ? run_->takePlacementBonus() : 0);
    discardsLeft_ = profile_.meta.buildDiscards();
    selected_ = 0;

    screen_ = Screen::Build;
    runActive_ = true;
    saveScreen_ = Screen::Build;
    setMessage(fmt("Этаж %d! Построй новые комнаты.", currentFloor_), false);
    clearAnims();
}

void Game::refill(Slot& s) {
    if (deck_.empty()) {
        s.has = false;
        return;
    }
    s.card = deck_.draw();
    s.has = true;
}

void Game::setMessage(const std::string& m, bool bad) {
    message_ = m;
    messageBad_ = bad;
}

void Game::startRun() {
    Party squad;
    if (currentFloor_ == 1) {
        std::vector<Hero> heroes;
        for (int i = 0; i < static_cast<int>(roster_.size()) && i < kMaxRoster; ++i)
            if (chosen_[i]) heroes.push_back(roster_[i]);
        squad = Party(heroes);
    } else {
        if (run_) squad = run_->party(); // берём отряд с лутом и монетами
        else squad = Party();            // защита от вылета
    }

    RunOptions options;
    options.meta = profile_.meta;
    options.artifacts = profile_.artifacts;  // единственный источник истины для кошелька
    run_ = std::make_unique<Run>(dungeon_, static_cast<uint32_t>(rng_.range(1, 1 << 30)), squad, currentFloor_,
                                 options);
    screen_ = Screen::Run;
    runActive_ = true;
    saveScreen_ = Screen::Run;
    stepTimer_ = endTimer_ = closeTimer_ = moveCd_ = 0.f;
    inRest_ = false;
    invOpen_ = false;
    invSel_ = -1;
    lastFightId_ = 0;
    const Vec2i p = run_->partyPos();
    markerPos_ = {kGridX + p.x * kCell + kCell / 2.f, kGridY + p.y * kCell + kCell / 2.f + 22.f};
    clearAnims();
}

void Game::failBuild(const std::string& why) {
    screen_ = Screen::Result;
    runActive_ = false;
    deleteRunSave();
    resultWin_ = false;
    resultText_ = why;
}

bool Game::hasAnyMove() const {
    auto canPlace = [&](const Card& card) {
        Card c = card;
        for (int rot = 0; rot < 4; ++rot, c.rotate())
            for (int y = 0; y < Dungeon::Height; ++y)
                for (int x = 0; x < Dungeon::Width; ++x)
                    if (dungeon_.check(c, {x, y}) == Dungeon::PlaceResult::Ok) return true;
        return false;
    };
    // Босс не сбрасывается, поэтому для него важен только сам факт постановки.
    if (bossSlot_.has && canPlace(bossSlot_.card)) return true;
    for (const auto& s : hand_) {
        if (!s.has) continue;
        if (discardsLeft_ > 0) return true;
        if (canPlace(s.card)) return true;
    }
    return false;
}

void Game::afterBuildAction() {
    if (placementsLeft_ <= 0) {
        if (dungeon_.hasBoss()) startRun();
        else failBuild("Лимит комнат исчерпан, а босс так и не размещён.");
        return;
    }
    if (!hasAnyMove()) {
        if (dungeon_.hasBoss()) startRun();
        else failBuild("Больше некуда ставить карты, а босс не размещён.");
    }
}

void Game::update(float dt) {
    // Плавный переход между разрешениями: затемнение -> смена режима -> проявление.
    if (displayFadeDir_ > 0) {
        displayFade_ = std::min(1.f, displayFade_ + dt / kDisplayFadeTime);
        if (displayFade_ >= 1.f) {
            displayFadeDir_ = 0;
            if (displayChangePending_) {
                displayChangePending_ = false;
                applyDisplay();
                displayFadeDir_ = -1;
            }
        }
    } else if (displayFadeDir_ < 0) {
        displayFade_ = std::max(0.f, displayFade_ - dt / kDisplayFadeTime);
        if (displayFade_ <= 0.f) {
            displayFade_ = 0.f;
            displayFadeDir_ = 0;
        }
    }

    // Alt+Tab в полноэкранном режиме: без фокуса окно перестаёт быть «поверх всех».
    updateFullscreenTopmost();

    // Окно подтверждения новой игры — модальное: остальной ввод заблокирован.
    if (newGameConfirm_) {
        updateNewGameConfirm();
        return;
    }

    if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_L)) {
        devOpen_ = !devOpen_;
        devMsg_ = devOpen_ ? "Режим разработчика включён." : "";
    }
    // Esc: пауза во время игры, назад из меню/настроек
    if (IsKeyPressed(KEY_ESCAPE)) {
        switch (screen_) {
            case Screen::Settings: screen_ = settingsBack_; break;
            case Screen::Achievements:
            case Screen::Legacy:
            case Screen::Guide:    screen_ = Screen::MainMenu; break;
            case Screen::Pause:    screen_ = prevScreen_; break;
            case Screen::RaceSelect: screen_ = Screen::Select; break;  // назад к выбору отряда
            case Screen::Result:    // итог забега -> сразу в главное меню
                run_.reset();
                runActive_ = false;
                screen_ = Screen::MainMenu;
                break;
            case Screen::MainMenu: break;
            default:
                prevScreen_ = screen_;
                screen_ = Screen::Pause;
                break;
        }
        return;
    }

    // N - спросить подтверждение, прежде чем закончить текущий забег.
    if (IsKeyPressed(KEY_N) && (screen_ == Screen::Build || screen_ == Screen::Run || screen_ == Screen::Result)) {
        newGameFromMenu_ = false;
        newGameConfirm_ = true;
        return;
    }
    const bool devConsumed = updateDevPanel();
    if (!devConsumed) {
        switch (screen_) {
            case Screen::MainMenu: updateMainMenu(); break;
            case Screen::Select: updateSelect(); break;
            case Screen::RaceSelect: updateRaceSelect(); break;
            case Screen::Build: updateBuild(); break;
            case Screen::Run: updateRun(dt); break;
            case Screen::Pause: updatePause(); break;
            case Screen::Settings: updateSettings(); break;
            case Screen::Achievements: updateAchievements(); break;
            case Screen::Legacy: updateLegacy(); break;
            case Screen::Guide: updateGuide(); break;
            case Screen::Result: updateResult(); break;
        }
    }

    // Активный экран запоминаем для сохранения из главного меню.
    if (screen_ == Screen::Select || screen_ == Screen::RaceSelect || screen_ == Screen::Build ||
        screen_ == Screen::Run) {
        saveScreen_ = screen_;
    }

    // Перетаскивание не переживает смену экрана: если отпускание осталось
    // необработанным, просто сбрасываем «взятую» карту или предмет.
    if (dragActive() && !IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
        clearDrag();

    // Артефакты в забеге тратятся и добываются внутри Run; профиль должен
    // следовать за ними, иначе покупка подкласса «увидит» устаревший остаток.
    if (run_ && screen_ == Screen::Run) syncArtifactsFromRun(true);
    autosave(dt);
}

void Game::draw() {
    const bool menuBg = screen_ == Screen::MainMenu || screen_ == Screen::Settings || screen_ == Screen::Achievements ||
                        screen_ == Screen::Legacy || screen_ == Screen::Guide || screen_ == Screen::RaceSelect;
    drawBackground(menuBg ? "backgrounds/menu.png" : "backgrounds/game.png", 0.f, 0.f, kScreenW, kScreenH);
    switch (screen_) {
        case Screen::MainMenu: drawMainMenu(); break;
        case Screen::RaceSelect: drawRaceSelect(); break;
        case Screen::Settings: drawSettings(); break;
        case Screen::Achievements: drawAchievements(); break;
        case Screen::Legacy: drawLegacy(); break;
        case Screen::Guide: drawGuide(); break;
        case Screen::Pause:
            drawScreen(prevScreen_);
            drawPause();
            break;
        default: drawScreen(screen_); break;
    }
    if (devOpen_) drawDevPanel();
    if (newGameConfirm_) drawNewGameConfirm();
}

void Game::drawScreen(Screen sc) {
    switch (sc) {
        case Screen::Select: drawSelect(); break;
        case Screen::RaceSelect: drawRaceSelect(); break;
        case Screen::Build: drawBuild(); break;
        case Screen::Run: drawRunView(); break;
        case Screen::Result:
            if (run_) drawRunView();
            else drawBuild();
            drawResult();
            break;
        default: break;
    }
}

}  // namespace dc
