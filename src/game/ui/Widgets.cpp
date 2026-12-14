#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace dc {
using namespace ui;

// Общие виджеты: текст, полоски, звёзды, иконки, предметы, комнаты и сетка.

// ------------------------------------------------------------------ картинки

const Texture2D* Game::tex(const std::string& rel) const {
    auto it = tex_.find(rel);
    if (it == tex_.end()) {
        Texture2D t{};
        std::string base = rel;
        if (base.size() > 4 && base.compare(base.size() - 4, 4, ".png") == 0) base.resize(base.size() - 4);
        for (const char* ext : {".png", ".jpg"}) {
            const std::string path = assetDir_ + "/" + base + ext;
            if (!FileExists(path.c_str())) continue;
            t = LoadTexture(path.c_str());
            if (t.id != 0) {
                SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
                break;
            }
        }
        it = tex_.emplace(rel, t).first;
    }
    return it->second.id != 0 ? &it->second : nullptr;
}

bool Game::drawArt(const std::string& rel, float x, float y, float w, float h, Color tint) const {
    const Texture2D* t = tex(rel);
    if (!t || t->width <= 0 || t->height <= 0) return false;
    const float sc = std::min(w / t->width, h / t->height);
    const float dw = t->width * sc, dh = t->height * sc;
    DrawTexturePro(*t, Rectangle{0.f, 0.f, static_cast<float>(t->width), static_cast<float>(t->height)},
                   Rectangle{x + (w - dw) / 2.f, y + (h - dh) / 2.f, dw, dh}, Vector2{0.f, 0.f}, 0.f, tint);
    return true;
}

void Game::drawBackground(const std::string& rel, float x, float y, float w, float h) const {
    const Texture2D* t = tex(rel);
    if (!t || t->width <= 0 || t->height <= 0) return;
    DrawTexturePro(*t, Rectangle{0.f, 0.f, static_cast<float>(t->width), static_cast<float>(t->height)},
                   Rectangle{x, y, w, h}, Vector2{0.f, 0.f}, 0.f, Color{255, 255, 255, 255});
}

void Game::drawIconBox(const std::string& art, const std::string& art2, Color fallback, const std::string& glyph,
                       float x, float y, float size, Color tint) const {
    if (drawArt(art, x, y, size, size, tint)) return;
    if (!art2.empty() && drawArt(art2, x, y, size, size, tint)) return;
    DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(size), static_cast<int>(size), fallback);
    drawTextCentered(glyph, x + size / 2.f, y + size * 0.5f - size * 0.27f, size * 0.5f, {20, 20, 28, 255});
}

void Game::drawItemIcon(const Item& it, float x, float y, float size) const {
    drawIconBox(itemArt(it), "", itemColor(it.kind), itemGlyph(it.kind), x, y, size);
}

void Game::drawCoin(float cx, float cy, float radius) const {
    if (drawArt("ui/coin.png", cx - radius, cy - radius, radius * 2, radius * 2)) return;
    DrawCircle(static_cast<int>(cx), static_cast<int>(cy), radius, kCoin);
}

// Звезда-фигура (без шрифтов: в шрифте нет символа ★).
void Game::drawStar(float cx, float cy, float r, Color col) const {
    Vector2 v[10];
    for (int i = 0; i < 10; ++i) {
        const float ang = -1.5707963f + static_cast<float>(i) * 0.62831853f;
        const float rad = (i % 2 == 0) ? r : r * 0.42f;
        v[i] = {cx + std::cos(ang) * rad, cy + std::sin(ang) * rad};
    }
    const Vector2 c{cx, cy};
    for (int i = 0; i < 10; ++i) {
        DrawTriangle(c, v[i], v[(i + 1) % 10], col);
        DrawTriangle(c, v[(i + 1) % 10], v[i], col);
    }
}

void Game::drawStars(float x, float y, int count, float r) const {
    const float step = r * 2.15f;
    for (int i = 0; i < count; ++i) {
        const float cx = x + r + static_cast<float>(i) * step;
        drawStar(cx, y, r + 1.6f, Color{12, 12, 18, 255});  // тёмный контур для читаемости
        drawStar(cx, y, r, Color{255, 222, 70, 255});
    }
}

// Ячейка рюкзака: фон, иконка предмета, рамка цвета уровня, звёзды уровня.
void Game::drawBagCell(int x, int y, int size, const Item* it, bool selected, bool hover) const {
    if (!drawArt("ui/slot.png", static_cast<float>(x), static_cast<float>(y), static_cast<float>(size), static_cast<float>(size)))
        DrawRectangle(x, y, size, size, selected ? Color{58, 60, 84, 255} : hover ? Color{44, 46, 60, 255} : Color{34, 36, 46, 255});
    if (it) {
        drawItemIcon(*it, x + 6.f, y + 6.f, size - 12.f);
        DrawRectangle(x + 1, y + size - 19, size - 2, 18, {0, 0, 0, 150});  // тёмная плашка под звёздами
        drawStars(x + 4.f, y + size - 10.f, it->tier, 6.5f);
    }
    DrawRectangleLines(x, y, size, size, selected ? kAccent : hover ? Color{200, 200, 215, 255} : (it ? tierColor(it->tier) : kGridLine));
    if (selected) DrawRectangleLines(x + 1, y + 1, size - 2, size - 2, kAccent);
}

// Ячейка снаряжения героя: надетый предмет или значок пустого слота.
void Game::drawEquipSlot(int x, int y, int size, ItemKind kind, const std::optional<Item>& item,
                         bool fits, bool hover, bool locked) const {
    const float fx = static_cast<float>(x), fy = static_cast<float>(y), fs = static_cast<float>(size);
    if (!drawArt("ui/slot.png", fx, fy, fs, fs)) DrawRectangle(x, y, size, size, hover ? Color{44, 46, 60, 255} : Color{36, 38, 50, 255});
    if (item) {
        drawItemIcon(*item, fx + 5.f, fy + 5.f, fs - 10.f);
        DrawRectangle(x + 1, y + size - 15, size - 2, 14, {0, 0, 0, 150});
        drawStars(fx + 3.f, fy + fs - 8.f, item->tier, 5.f);
    } else {
        const char* key = kind == ItemKind::Weapon ? "ui/slot_weapon.png" : kind == ItemKind::Armor ? "ui/slot_armor.png" : "ui/slot_relic.png";
        if (!drawArt(key, fx + 5.f, fy + 5.f, fs - 10.f, fs - 10.f)) {
            drawTextCentered(kind == ItemKind::Weapon ? "Оруж." : kind == ItemKind::Armor ? "Броня" : "Релик.", fx + fs / 2.f, fy + fs / 2.f - 7.f, 12, kDim);
        }
    }
    if (locked) {
        DrawRectangle(x, y, size, size, {18, 18, 22, 200});
        drawTextCentered("ЗАКР.", fx + fs / 2.f, fy + fs / 2.f - 7.f, 11, kBad);
    }
    DrawRectangleLines(x, y, size, size,
                       locked ? kBad : fits ? kGood : hover ? kAccent : (item ? tierColor(item->tier) : kGridLine));
    if (fits && !locked) DrawRectangleLines(x + 1, y + 1, size - 2, size - 2, kGood);
}

// Всплывающая подсказка у курсора.
void Game::drawItemTooltip(const Item& it, Vector2 at) const {
    const std::string l1 = it.name;
    const std::string l2 = fmt("%s, ур.%d", itemKindName(it.kind), it.tier);
    const std::string l3 = itemBonusText(it);
    const float w = std::max({textWidth(l1, 16), textWidth(l2, 13) + 8.f + it.tier * 15.f, textWidth(l3, 14)}) + 20.f;
    const float h = 66.f;
    float x = at.x + 16.f, y = at.y + 16.f;
    if (x + w > kGridX + kArenaW) x = at.x - w - 8.f;
    if (y + h > kGridY + kArenaH) y = at.y - h - 8.f;
    DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), {14, 15, 20, 245});
    DrawRectangleLines(static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h), tierColor(it.tier));
    drawText(l1, x + 10.f, y + 6.f, 16, tierColor(it.tier));
    drawText(l2, x + 10.f, y + 28.f, 13, kDim);
    drawStars(x + 10.f + textWidth(l2, 13) + 8.f, y + 35.f, it.tier, 7.f);
    drawText(l3, x + 10.f, y + 46.f, 14, kAccent);
}

// --------------------------------------------------------------------- text

float Game::textWidth(const std::string& s, float size) const {
    return MeasureTextEx(font_, s.c_str(), size, 1.f).x;
}

void Game::drawText(const std::string& s, float x, float y, float size, Color c) const {
    DrawTextEx(font_, s.c_str(), {x, y}, size, 1.f, c);
}

void Game::drawTextCentered(const std::string& s, float cx, float y, float size, Color c) const {
    drawText(s, cx - textWidth(s, size) / 2.f, y, size, c);
}

std::vector<std::string> Game::wrap(const std::string& s, float maxW, float size) const {
    std::vector<std::string> out;
    std::istringstream iss(s);
    std::string word, line;
    while (iss >> word) {
        std::string t = line.empty() ? word : line + " " + word;
        if (!line.empty() && textWidth(t, size) > maxW) {
            out.push_back(line);
            line = word;
        } else {
            line = t;
        }
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

void Game::drawBar(int x, int y, int w, int h, float ratio, Color fill) const {
    ratio = std::max(0.f, std::min(1.f, ratio));
    DrawRectangle(x, y, w, h, {50, 50, 60, 255});
    DrawRectangle(x, y, static_cast<int>(w * ratio), h, fill);
}

// ------------------------------------------------------------------- drawing

void Game::drawRoom(int px, int py, int cell, const Card& c, bool labels, float alpha, bool dim) const {
    const int pad = cell / 8;
    const int dw = cell / 5;
    const int mid = cell / 2;
    Color col = roomColor(c.type);
    Color door = kDoor;
    if (dim) {
        col = {static_cast<unsigned char>(col.r * 6 / 10), static_cast<unsigned char>(col.g * 6 / 10),
               static_cast<unsigned char>(col.b * 6 / 10), 255};
        door = {static_cast<unsigned char>(door.r * 6 / 10), static_cast<unsigned char>(door.g * 6 / 10),
                static_cast<unsigned char>(door.b * 6 / 10), 255};
    }
    if (alpha < 1.f) {
        col = Fade(col, alpha);
        door = Fade(door, alpha);
    }
    const std::string art = roomArt(c.type);
    const bool hasArt = tex(art) != nullptr;
    if (hasArt) {
        Color tint = dim ? Color{150, 150, 150, 255} : Color{255, 255, 255, 255};
        if (alpha < 1.f) tint = Fade(tint, alpha);
        drawArt(art, static_cast<float>(px + pad), static_cast<float>(py + pad), static_cast<float>(cell - 2 * pad),
                static_cast<float>(cell - 2 * pad), tint);
        if (labels) DrawRectangle(px + pad, py + cell / 2 - 18, cell - 2 * pad, 38, {0, 0, 0, 120});
    } else {
        DrawRectangle(px + pad, py + pad, cell - 2 * pad, cell - 2 * pad, col);
    }
    if (hasDoor(c.doors, North)) DrawRectangle(px + mid - dw / 2, py, dw, pad + 2, door);
    if (hasDoor(c.doors, South)) DrawRectangle(px + mid - dw / 2, py + cell - pad - 2, dw, pad + 2, door);
    if (hasDoor(c.doors, West)) DrawRectangle(px, py + mid - dw / 2, pad + 2, dw, door);
    if (hasDoor(c.doors, East)) DrawRectangle(px + cell - pad - 2, py + mid - dw / 2, pad + 2, dw, door);
    if (labels) {
        const float nameSize = textWidth(roomTypeName(c.type), 16) > cell - 16.f ? 13.f : 16.f;
        drawTextCentered(roomTypeName(c.type), px + cell / 2.f, py + cell / 2.f - 16, nameSize, kText);
        // Элитный бой помечаем красной рамкой и подписью, как в карточках руки.
        if (c.type == RoomType::Combat && c.elite) {
            DrawRectangleLines(px + 2, py + 2, cell - 4, cell - 4, kBad);
            drawTextCentered("ЭЛИТА", px + cell / 2.f, py + cell / 2.f + 2, 12, kBad);
        }
        // Сложность комнаты показываем золотыми звёздами, как уровень предмета.
        if (c.difficulty > 0 && c.type != RoomType::Boss) {
            const float starRadius = 5.5f;
            const float starStep = starRadius * 2.15f;
            const float totalWidth = starRadius * 2.f + (c.difficulty - 1) * starStep;
            drawStars(px + (cell - totalWidth) / 2.f, py + cell - 9.f, c.difficulty, starRadius);
        }
    }
}

void Game::drawGrid(bool buildMode) {
    for (int y = 0; y < Dungeon::Height; ++y)
        for (int x = 0; x < Dungeon::Width; ++x) {
            int px = kGridX + x * kCell, py = kGridY + y * kCell;
            DrawRectangle(px, py, kCell, kCell, kEmpty);
            DrawRectangleLines(px, py, kCell, kCell, kGridLine);
        }

    const Slot& sel = activeSlot();
    if (buildMode && sel.has) {
        for (int y = 0; y < Dungeon::Height; ++y)
            for (int x = 0; x < Dungeon::Width; ++x)
                if (dungeon_.check(sel.card, {x, y}) == Dungeon::PlaceResult::Ok)
                    DrawRectangle(kGridX + x * kCell + kCell / 2 - 3, kGridY + y * kCell + kCell / 2 - 3, 6, 6, kGood);
    }

    const Dungeon& dg = (!buildMode && run_) ? run_->dungeon() : dungeon_;
    for (const auto& kv : dg.rooms()) {
        const Room& r = kv.second;
        bool dim = !buildMode && r.visited && r.card.type != RoomType::Start;
        const int rx = kGridX + r.pos.x * kCell, ry = kGridY + r.pos.y * kCell;
        drawRoom(rx, ry, kCell, r.card, true, 1.f, dim);
        if (r.card.type == RoomType::Shop && !dg.connected(r.pos)) {  // торговец ждёт подключения
            DrawRectangleLines(rx + 4, ry + 4, kCell - 8, kCell - 8, kBad);
            drawTextCentered("не подключён", rx + kCell / 2.f, ry + kCell - 20.f, 11, kBad);
        }
    }

    if (buildMode && sel.has) {
        Vec2i cell;
        if (cellAtMouse(cell) && !dungeon_.roomAt(cell)) {
            int px = kGridX + cell.x * kCell, py = kGridY + cell.y * kCell;
            bool ok = dungeon_.check(sel.card, cell) == Dungeon::PlaceResult::Ok;
            drawRoom(px, py, kCell, sel.card, false, 0.55f, false);
            DrawRectangleLines(px + 1, py + 1, kCell - 2, kCell - 2, ok ? kGood : kBad);
        }
    }
}

void Game::drawButton(int x, int y, int w, int h, const std::string& label, bool selected, bool enabled) const {
    const bool hover = enabled && inRect(mouse(), x, y, w, h);
    DrawRectangle(x, y, w, h, !enabled ? Color{28, 29, 36, 255} : hover ? Color{52, 56, 74, 255} : Color{36, 38, 52, 255});
    DrawRectangleLines(x, y, w, h, selected ? kGood : hover ? kAccent : kGridLine);
    if (selected) DrawRectangleLines(x + 1, y + 1, w - 2, h - 2, kGood);
    drawTextCentered(label, x + w / 2.f, y + h / 2.f - 11.f, 22, enabled ? kText : kDim);
}

void Game::drawArtifact(float cx, float cy, float r) const {
    if (drawArt("ui/artifact.png", cx - r, cy - r, r * 2, r * 2)) return;
    const Vector2 top{cx, cy - r}, right{cx + r * 0.8f, cy}, bottom{cx, cy + r}, left{cx - r * 0.8f, cy};
    const Color body{170, 120, 245, 255}, edge{235, 215, 255, 255};
    DrawTriangle(top, left, right, body);       // обе обмотки: видно при любом отсечении граней
    DrawTriangle(top, right, left, body);
    DrawTriangle(bottom, right, left, body);
    DrawTriangle(bottom, left, right, body);
    DrawTriangle(top, Vector2{cx - r * 0.25f, cy - r * 0.15f}, Vector2{cx + r * 0.1f, cy - r * 0.35f}, edge);
    DrawTriangle(top, Vector2{cx + r * 0.1f, cy - r * 0.35f}, Vector2{cx - r * 0.25f, cy - r * 0.15f}, edge);
}

}  // namespace dc
