#include "game/Game.h"
#include "game/ui/Theme.h"

namespace dc {
using namespace ui;

// Перетаскивание мышью: нажатие запоминает источник, отпускание выполняет
// действие. Здесь — общее состояние, проверки и «предмет в руке» у курсора.

void Game::beginDrag(DragKind kind, int index, Vector2 at, int hero, ItemKind slot) {
    drag_ = DragState{};
    drag_.kind = kind;
    drag_.index = index;
    drag_.hero = hero;
    drag_.slot = slot;
    drag_.start = at;
}

void Game::updateDragMove() {
    if (!dragActive()) return;
    const Vector2 m = mouse();
    const float dx = m.x - drag_.start.x, dy = m.y - drag_.start.y;
    if (dx * dx + dy * dy >= kDragThreshold * kDragThreshold) drag_.moved = true;
}

bool Game::bagAreaAt(Vector2 m) const {
    for (int i = 0; i < kBagCells; ++i)
        if (inR(m, bagCell(i))) return true;
    return false;
}

const Item* Game::draggingItem() const {
    if (!run_) return nullptr;
    const Party& p = run_->party();
    if (drag_.kind == DragKind::BagItem) {
        if (drag_.index < 0 || drag_.index >= static_cast<int>(p.bag.size())) return nullptr;
        return &p.bag[drag_.index];
    }
    if (drag_.kind == DragKind::EquipItem) {
        if (drag_.hero < 0 || drag_.hero >= static_cast<int>(p.heroes.size())) return nullptr;
        const auto& it = p.heroes[drag_.hero].slot(drag_.slot);
        return it ? &*it : nullptr;
    }
    return nullptr;
}

void Game::drawDragGhost() const {
    if (!dragActive() || !drag_.moved) return;
    const Vector2 m = mouse();

    if (drag_.kind == DragKind::HandCard || drag_.kind == DragKind::BossCard) {
        const Slot& s = activeSlot();
        if (!s.has) return;
        const float w = kCardW * 0.7f, h = kCardH * 0.7f;
        const float x = m.x - w * 0.5f, y = m.y - h * 0.5f;
        DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h),
                      Color{14, 15, 20, 225});
        drawRoom(static_cast<int>(x) + 4, static_cast<int>(y) + 4, 56, s.card, false, 0.9f, false);
        DrawRectangleLines(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), kAccent);
        drawText(roomTypeName(s.card.type), x + 66.f, y + 10.f, 14, kText);
        if (s.card.difficulty > 0) drawStars(x + 68.f, y + h - 22.f, s.card.difficulty, 5.f);
        return;
    }

    const Item* it = draggingItem();
    if (!it) return;
    const float size = 52.f;
    const float x = m.x - size * 0.5f, y = m.y - size * 0.5f;
    DrawRectangle(static_cast<int>(x) - 4, static_cast<int>(y) - 4, static_cast<int>(size) + 8,
                  static_cast<int>(size) + 8, Color{12, 13, 18, 215});
    drawItemIcon(*it, x, y, size);
    DrawRectangleLines(static_cast<int>(x) - 1, static_cast<int>(y) - 1, static_cast<int>(size) + 2,
                       static_cast<int>(size) + 2, tierColor(it->tier));
}

}  // namespace dc
