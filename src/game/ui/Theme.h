#pragma once
#include <string>
#include <raylib.h>
#include "core/Boss.h"
#include "core/Card.h"
#include "core/Combat.h"
#include "core/Party.h"

namespace dc::ui {

// Логический холст: весь интерфейс рисуется в координатах 1280x720.
// Окно и render target масштабируются под него, поэтому размеры ниже
// не зависят от разрешения монитора.
inline constexpr int kScreenW = 1280;
inline constexpr int kScreenH = 720;

// Сетка подземелья и правая информационная панель.
inline constexpr int kCell = 80;
inline constexpr int kGridX = 20;
inline constexpr int kGridY = 20;
inline constexpr int kArenaW = 720;
inline constexpr int kArenaH = 560;
inline constexpr int kPanelX = 780;
inline constexpr int kPanelW = 470;

// Рука карт на экране строительства: 4 карты + отдельный слот босса.
inline constexpr int kCardW = 144;
inline constexpr int kCardH = 100;
inline constexpr int kCardY = 600;
inline constexpr int kCardGap = 6;

// Перетаскивание мышью: пока курсор не ушёл дальше этого порога, нажатие
// считается обычным кликом (иначе дрожание руки мешало бы выбирать карты).
inline constexpr float kDragThreshold = 6.f;

// Темп боя и анимаций.
inline constexpr float kCombatStep = 0.70f;
inline constexpr float kSpeeds[] = {0.5f, 1.f, 2.f, 4.f, 10.f};
inline constexpr float kMoveCooldown = 0.16f;
inline constexpr float kDisplayFadeTime = 0.18f;
inline constexpr float kLungeDur = 0.45f;
inline constexpr float kProjDur = 0.40f;
inline constexpr float kFloatLife = 1.2f;
inline constexpr float kFlashDur = 0.40f;

// Карточки героев на экране выбора отряда.
inline constexpr int kSelCardW = 300;
inline constexpr int kSelCardH = 252;
inline constexpr int kSelX = 25;
inline constexpr int kSelY = 90;
inline constexpr int kSelGap = 10;

// Палитра интерфейса.
inline const Color kBg{20, 21, 28, 255};
inline const Color kPanel{30, 32, 42, 255};
inline const Color kGridLine{48, 50, 62, 255};
inline const Color kEmpty{26, 28, 36, 255};
inline const Color kText{235, 235, 240, 255};
inline const Color kDim{150, 152, 165, 255};
inline const Color kDoor{235, 225, 190, 255};
inline const Color kGood{110, 210, 130, 255};
inline const Color kBad{235, 100, 100, 255};
inline const Color kAccent{250, 210, 90, 255};
inline const Color kDamage{255, 70, 70, 255};
inline const Color kHeal{80, 235, 120, 255};
inline const Color kShield{90, 190, 255, 255};
inline const Color kCoin{255, 215, 60, 255};

Color roomColor(RoomType t);
Color roleColor(Role r);
Color bossColor(int id);
Color enemyColor(const Enemy& e);
Color itemColor(ItemKind k);
Color tierColor(int tier);
const char* itemGlyph(ItemKind k);

// Первая буква имени (UTF-8: кириллица занимает 2 байта).
std::string firstGlyph(const std::string& s);

// Простой прямоугольник в логических координатах.
struct R {
    int x, y, w, h;
};

inline bool inR(Vector2 m, R r) {
    return m.x >= r.x && m.x < r.x + r.w && m.y >= r.y && m.y < r.y + r.h;
}
inline bool inRect(Vector2 m, int x, int y, int w, int h) { return inR(m, {x, y, w, h}); }

// --- общие области экранов ---
// Главное меню: 7 пунктов; пауза использует первые 4 с другим отступом.
inline R menuBtn(int i, int y0 = 232) { return {490, y0 + i * 62, 300, 52}; }
inline const R kBackBtn{440, 660, 400, 44};

// Подтверждение новой игры (N): панель по центру и две кнопки.
inline const R kNewGamePanel{330, 220, 620, 280};
inline const R kNewGameYesBtn{380, 400, 230, 50};
inline const R kNewGameNoBtn{670, 400, 230, 50};

// Итог забега: панель растёт от числа строк наград, кнопка всегда внизу.
inline R resultMenuBtn(int rewardRows) {
    const int h = 330 + (rewardRows > 0 ? 22 + rewardRows * 26 : 0);
    const int y = (kScreenH - h) / 2 < 10 ? 10 : (kScreenH - h) / 2;
    return {kScreenW / 2 - 170, y + h - 72, 340, 46};
}
inline R resBtn(int i) { return {440, 190 + i * 58, 400, 48}; }

// Достижения: два столбца с прокруткой.
inline R achRow(int i) { return {40 + (i % 2) * 620, 130 + (i / 2) * 58, 600, 54}; }

// Наследие: карточки улучшений и кнопка покупки.
inline R legacyCard(int i) { return {40 + (i / 6) * 620, 124 + (i % 6) * 86, 600, 80}; }
inline R legacyBuyBtn(int i) {
    R c = legacyCard(i);
    return {c.x + c.w - 150, c.y + 14, 138, 52};
}

// Инвентарь: рюкзак 5 x 6 и три слота снаряжения на героя.
inline constexpr int kBagCols = 5;
inline constexpr int kBagCells = 30;
inline R bagCell(int i) {
    return {kGridX + 12 + (i % kBagCols) * 68, kGridY + 78 + (i / kBagCols) * 68, 62, 62};
}
inline R heroPanel(int i) { return {kGridX + 360, kGridY + 50 + i * 122, 350, 116}; }
inline R slotRect(int i, int k) {
    R p = heroPanel(i);
    return {p.x + 8 + k * 54, p.y + 62, 50, 50};
}

// Кнопки вариантов (стоек) внутри карточки героя на экране выбора.
inline R variantRect(int cardX, int cardY, int k, int count) {
    constexpr int bw = 86, gap = 8;
    const int total = count * bw + (count - 1) * gap;
    return {cardX + (kSelCardW - total) / 2 + k * (bw + gap), cardY + 176, bw, 28};
}

// Выбор расы: 6 карточек в 3 колонки по 2 ряда.
inline R raceCard(int k) { return {190 + (k % 3) * 310, 154 + (k / 3) * 196, 300, 180}; }
inline const R kRaceBackBtn{170, 660, 420, 44};
inline const R kRaceNextBtn{690, 660, 420, 44};

// Торговец и кузница.
inline R restockButton() { return {kGridX + 290, kGridY + 10, 260, 36}; }
inline R sellButton() { return {kGridX + 360, kGridY + 10, 220, 34}; }
inline R shopLeaveButton() { return {kGridX + kArenaW - 150, kGridY + kArenaH - 46, 138, 34}; }
inline R forgeCell(int i) {
    R r = bagCell(i);
    r.y += 20;
    return r;
}
inline R forgeButton() { return {kGridX + 388, kGridY + 432, 304, 50}; }
inline R forgeLeaveButton() { return {kGridX + 12, kGridY + kArenaH - 46, 138, 34}; }

// Кнопки инвентаря в походе.
inline R invToggleButton() { return {kPanelX + kPanelW - 148, 184, 140, 32}; }
inline R invCloseButton() { return {kGridX + kArenaW - 148, kGridY + 10, 136, 32}; }

}  // namespace dc::ui
