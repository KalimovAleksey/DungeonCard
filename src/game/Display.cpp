#include "game/Game.h"
#include "game/ui/Theme.h"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace dc {
using namespace ui;

// Окно, render target и координаты мыши.

void Game::loadSettings() {
    std::ifstream f("settings.cfg");
    int w = 0, h = 0, fs = 0, custom = 0;
    if (f >> w >> h >> fs) {
        if (w >= 640 && h >= 360 && w <= 7680 && h <= 4320) {
            settings_.width = w;
            settings_.height = h;
        }
        settings_.fullscreen = fs != 0;
        f >> custom;  // четвёртое поле появилось позже; старые cfg без него
        settings_.customResolution = custom != 0;
    }
}

void Game::saveSettings() const {
    std::ofstream f("settings.cfg");
    f << settings_.width << " " << settings_.height << " " << (settings_.fullscreen ? 1 : 0) << " "
      << (settings_.customResolution ? 1 : 0) << "\n";
}

void Game::buildResolutionList() {
    const int mon = GetCurrentMonitor();
    const int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
    resolutions_.clear();
    if (mw > 0 && mh > 0) resolutions_.push_back({mw, mh});  // нативный размер монитора - первый и основной
    const Resolution presets[] = {{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}};
    for (const auto& r : presets) {
        if (mw > 0 && mh > 0 && (r.w > mw || r.h > mh)) continue;
        const bool dup = std::any_of(resolutions_.begin(), resolutions_.end(),
                                     [&](const Resolution& x) { return x.w == r.w && x.h == r.h; });
        if (!dup) resolutions_.push_back(r);
    }
    if (resolutions_.empty()) resolutions_.push_back({1280, 720});

    // Первый запуск (или старый cfg без явного выбора): сразу берём родное разрешение
    // монитора и полноэкранный режим, чтобы интерфейс не был мелким.
    if (!settings_.customResolution && mw > 0 && mh > 0 &&
        (settings_.width < mw || settings_.height < mh)) {
        settings_.width = mw;
        settings_.height = mh;
        settings_.fullscreen = true;
    }

    const bool found = std::any_of(resolutions_.begin(), resolutions_.end(),
                                   [&](const Resolution& r) { return r.w == settings_.width && r.h == settings_.height; });
    if (!found) {
        settings_.width = resolutions_[0].w;
        settings_.height = resolutions_[0].h;
    }
}

void Game::applyDisplay() {
    // Полноэкранный режим = безрамочное окно на весь монитор. Мы НЕ меняем
    // видеорежим монитора: поэтому нет щелчка/дёрганья при запуске и смене
    // разрешения. Разрешение меняет только внутренний буфер отрисовки.
    const int mon = GetCurrentMonitor();
    const int mw = GetMonitorWidth(mon), mh = GetMonitorHeight(mon);
    const Vector2 mp = GetMonitorPosition(mon);

    if (settings_.fullscreen) {
        SetWindowState(FLAG_WINDOW_UNDECORATED | FLAG_WINDOW_TOPMOST);
        SetWindowSize(mw, mh);
        SetWindowPosition(static_cast<int>(mp.x), static_cast<int>(mp.y));
    } else {
        ClearWindowState(FLAG_WINDOW_UNDECORATED | FLAG_WINDOW_TOPMOST);
        SetWindowSize(settings_.width, settings_.height);
        const int px = static_cast<int>(mp.x) + (mw - settings_.width) / 2;
        const int py = static_cast<int>(mp.y) + (mh - settings_.height) / 2;
        SetWindowPosition(std::max(static_cast<int>(mp.x), px),
                          std::max(static_cast<int>(mp.y), py));
    }
    saveSettings();
    // Следующий кадр сам выставит «поверх всех» по фактическому фокусу.
    fullscreenTopmost_ = false;
}

// Полноэкранный режим — это безрамочное окно «поверх всех», иначе из-под него
// выглядывает панель задач. Но с FLAG_WINDOW_TOPMOST Alt+Tab не даёт увидеть
// другое окно: игра остаётся висеть сверху. Поэтому, пока игра без фокуса,
// снимаем TOPMOST, а при возврате фокуса ставим обратно.
void Game::updateFullscreenTopmost() {
    if (!settings_.fullscreen || displayFadeDir_ != 0 || displayChangePending_) return;
    const bool focused = IsWindowFocused();
    if (focused == fullscreenTopmost_) return;
    fullscreenTopmost_ = focused;
    if (focused) SetWindowState(FLAG_WINDOW_TOPMOST);
    else ClearWindowState(FLAG_WINDOW_TOPMOST);
}

void Game::requestDisplayChange() {
    // Менять режим сразу нельзя: на полсекунды закрываем экран чёрным,
    // применяем изменение и только потом проявляем картинку.
    if (displayFadeDir_ != 0 || displayChangePending_) return;
    displayChangePending_ = true;
    displayFadeDir_ = +1;
}

void Game::syncRenderTarget() {
    const float rw = static_cast<float>(GetRenderWidth()), rh = static_cast<float>(GetRenderHeight());
    if (rw <= 0.f || rh <= 0.f) return;
    int tw, th;
    if (settings_.fullscreen) {
        // В fullscreen окно занимает весь монитор, а разрешение задаёт именно
        // внутренний буфер - смена идёт без видеорежима и без дёрганья окна.
        tw = std::max(1, settings_.width);
        th = std::max(1, settings_.height);
    } else {
        // В окне рисуем в физических пикселях: текст остаётся чётким.
        const float fit = std::min(rw / kScreenW, rh / kScreenH);
        tw = std::max(1, static_cast<int>(std::floor(kScreenW * fit + 0.5f)));
        th = std::max(1, static_cast<int>(std::floor(kScreenH * fit + 0.5f)));
    }
    if (tw == targetW_ && th == targetH_) return;
    if (target_.id != 0) UnloadRenderTexture(target_);
    target_ = LoadRenderTexture(tw, th);
    SetTextureFilter(target_.texture, TEXTURE_FILTER_BILINEAR);
    targetW_ = tw;
    targetH_ = th;
    targetScale_ = rw / static_cast<float>(kScreenW);
}

void Game::viewTransform(float& sx, float& sy, float& ox, float& oy) const {
    // Масштабируем буфер до framebuffer с сохранением пропорций. Размер самого
    // буфера при этом не важен - так смена разрешения не двигает картинку.
    const float rw = std::max(1.f, static_cast<float>(GetRenderWidth()));
    const float rh = std::max(1.f, static_cast<float>(GetRenderHeight()));
    const float fit = std::min(rw / static_cast<float>(kScreenW), rh / static_cast<float>(kScreenH));
    sx = fit;
    sy = fit;
    ox = (rw - kScreenW * fit) / 2.f;
    oy = (rh - kScreenH * fit) / 2.f;
}

void Game::beginScissor(int x, int y, int w, int h) const {
    const float sx = targetW_ / static_cast<float>(kScreenW);
    const float sy = targetH_ / static_cast<float>(kScreenH);
    BeginScissorMode(static_cast<int>(std::floor(x * sx + 0.5f)),
                     static_cast<int>(std::floor(y * sy + 0.5f)),
                     std::max(1, static_cast<int>(std::floor(w * sx + 0.5f))),
                     std::max(1, static_cast<int>(std::floor(h * sy + 0.5f))));
}

Vector2 Game::mouse() const {
    const Vector2 m = GetMousePosition();
    float sx, sy, ox, oy;
    viewTransform(sx, sy, ox, oy);
    return {(m.x - ox) / sx, (m.y - oy) / sy};
}

}  // namespace dc
