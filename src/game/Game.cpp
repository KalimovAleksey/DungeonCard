#include "game/Game.h"
#include "game/ui/Theme.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include "core/Util.h"

namespace dc {
using namespace ui;

// Точка сборки игры: жизненный цикл, состояние забега и диспетчер экранов.

// ------------------------------------------------------------ жизненный цикл

Game::Game() {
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
    lastReward_ = profile_.recordRun(run_->summary());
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
    message_.clear();
    messageBad_ = false;
}

void Game::newGame(uint32_t seed) {
    rng_.reseed(seed);

    currentFloor_ = 1;
    defeatedBosses_.clear();

    deck_ = Deck(rng_, bossId_);
    dungeon_ = Dungeon();
    dungeon_.placeShop(rng_);
    run_.reset();
    for (auto& s : hand_) s.has = false;
    for (auto& s : hand_) refill(s);
    placementsLeft_ = kMaxPlacements + profile_.meta.extraPlacements();   // «Мастер-строитель»
    discardsLeft_ = kMaxDiscards + profile_.meta.extraDiscards();         // «Запасная колода»
    selected_ = 0;
    screen_ = Screen::Build;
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

    // Обновляем колоду с новым боссом (bossId_ уже выбран в updateSelect)
    deck_ = Deck(rng_, bossId_);

    // Рука карт
    for (auto& s : hand_) s.has = false;
    for (auto& s : hand_) refill(s);

    // Сброс лимитов. Говорящий ворон даёт +1 размещение на этот этаж.
    placementsLeft_ = kMaxPlacements + (run_ ? run_->takePlacementBonus() : 0);
    discardsLeft_ = kMaxDiscards;
    selected_ = 0;

    screen_ = Screen::Build;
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

    run_ = std::make_unique<Run>(dungeon_, static_cast<uint32_t>(rng_.range(1, 1 << 30)), squad, currentFloor_);
    screen_ = Screen::Run;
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
    resultWin_ = false;
    resultText_ = why;
}

bool Game::hasAnyMove() const {
    for (const auto& s : hand_) {
        if (!s.has) continue;
        if (s.card.type != RoomType::Boss && discardsLeft_ > 0) return true;
        Card c = s.card;
        for (int rot = 0; rot < 4; ++rot, c.rotate())
            for (int y = 0; y < Dungeon::Height; ++y)
                for (int x = 0; x < Dungeon::Width; ++x)
                    if (dungeon_.check(c, {x, y}) == Dungeon::PlaceResult::Ok) return true;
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
            case Screen::Result: break;
        }
    }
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
