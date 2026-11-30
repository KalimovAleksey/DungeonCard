#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>

namespace dc {
using namespace ui;

// Комната «Событие»: выбор одного из вариантов NPC.

static R eventChoiceBtn(int i) {
    return {kGridX + 40, kGridY + 150 + i * 62, kArenaW - 80, 56};
}

void Game::updateEventChoice() {
    if (run_->phase() != RunPhase::EventChoice || run_->eventChoices().empty()) return;
    const Vector2 m = mouse();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    const int n = std::min(static_cast<int>(run_->eventChoices().size()), 5);
    for (int i = 0; i < n; ++i) {
        if (IsKeyPressed(KEY_ONE + i) || (click && inR(m, eventChoiceBtn(i)))) {
            run_->takeEventChoice(i);
            return;
        }
    }
}

void Game::drawEventChoice() {
    const Run& r = *run_;
    const EventResult& info = r.eventResult();
    const Color tint = roomColor(RoomType::Event);
    const float cx = kGridX + kArenaW / 2.f;

    DrawRectangle(kGridX, kGridY, kArenaW, kArenaH, Color{10, 13, 20, 226});
    DrawRectangleLines(kGridX, kGridY, kArenaW, kArenaH, tint);
    drawTextCentered("СОБЫТИЕ", cx, kGridY + 16.f, 22, tint);
    drawTextCentered(info.title, cx, kGridY + 48.f, 24, kText);
    const auto story = wrap(info.story, kArenaW - 80.f, 15.f);
    float sy = kGridY + 84.f;
    for (const auto& line : story) {
        drawTextCentered(line, cx, sy, 15, kDim);
        sy += 18.f;
    }

    const auto& cs = r.eventChoices();
    const int n = std::min(static_cast<int>(cs.size()), 5);
    const Vector2 m = mouse();
    for (int i = 0; i < n; ++i) {
        const R b = eventChoiceBtn(i);
        const bool hover = inR(m, b);
        DrawRectangle(b.x, b.y, b.w, b.h, hover ? Color{52, 64, 84, 255} : Color{28, 34, 46, 255});
        DrawRectangleLines(b.x, b.y, b.w, b.h, hover ? tint : kGridLine);
        drawText(fmt("%d. %s", i + 1, cs[i].name.c_str()), b.x + 12.f, b.y + 6.f, 17, hover ? tint : kText);
        const auto dl = wrap(cs[i].desc, b.w - 24.f, 13.f);
        float dy = b.y + 28.f;
        for (size_t k = 0; k < dl.size() && k < 2; ++k, dy += 14.f)
            drawText(dl[k], b.x + 12.f, dy, 13, kDim);
    }
    drawTextCentered("Цифра 1-5 или клик - выбрать вариант", cx, kGridY + kArenaH - 26.f, 14, kDim);
}

}  // namespace dc
