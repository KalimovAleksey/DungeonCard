#include "game/Game.h"
#include "game/ui/Theme.h"
#include "core/Util.h"
#include <algorithm>
#include <cmath>

namespace dc {
using namespace ui;

// Боевая сцена и анимации.

Vector2 Game::heroCenter(int i) const { return {kGridX + 150.f, kGridY + 110.f + i * 120.f}; }

Vector2 Game::enemyCenter(int slot, int n) const {
    const float spacing = n <= 3 ? 140.f : 120.f;
    return {kGridX + 560.f, kGridY + 295.f + (static_cast<float>(slot) - (n - 1) / 2.f) * spacing};
}

Vector2 Game::lungeOffset(bool hero, int idx) const {
    if (!lunge_.active || lunge_.hero != hero || lunge_.idx != idx) return {0, 0};
    float p = std::min(1.f, lunge_.t / kLungeDur);
    float k = 46.f * std::sin(3.14159265f * p);
    return {lunge_.dir.x * k, lunge_.dir.y * k};
}

void Game::clearAnims() {
    lunge_.active = false;
    projs_.clear();
    floaters_.clear();
    for (auto& f : heroFlash_) f = Flash{};
    for (auto& f : enemyFlash_) f = Flash{};
}

void Game::onRunStep() { spawnActions(); }

void Game::spawnActions() {
    const Combat* c = run_->combat();
    if (!c || c->events().empty()) return;
    const int slots = c->slotCount();
    const auto& heroes = run_->party().heroes;
    const auto& enemies = c->enemies();

    auto posOf = [&](bool hero, int idx) {
        return hero ? heroCenter(idx) : enemyCenter(enemies[idx].slot, slots);
    };
    auto halfSize = [&](bool hero, int idx) { return hero ? 32.f : enemies[idx].size / 2.f; };

    for (const CombatAction& a : c->events()) {
        Vector2 from = a.actor >= 0 ? posOf(a.actorHero, a.actor) : Vector2{0, 0};

        // реплика босса
        if (a.kind == CombatAction::Shout) {
            Floater f;
            f.pos = {from.x, from.y - halfSize(a.actorHero, a.actor) - 26.f};
            f.text = a.text;
            f.col = kAccent;
            f.size = 24.f;
            f.fired = true;
            f.delay = 0.f;
            floaters_.push_back(f);
            continue;
        }

        Vector2 cen{0, 0};
        for (const auto& h : a.hits) {
            Vector2 p = posOf(h.targetHero, h.idx);
            cen.x += p.x;
            cen.y += p.y;
        }
        if (!a.hits.empty()) {
            cen.x /= a.hits.size();
            cen.y /= a.hits.size();
        }

        float delay = 0.f;
        Color projCol = kHeal;
        switch (a.kind) {
            case CombatAction::Melee: {
                delay = 0.22f;
                float dx = cen.x - from.x, dy = cen.y - from.y;
                float len = std::sqrt(dx * dx + dy * dy);
                lunge_.active = true;
                lunge_.hero = a.actorHero;
                lunge_.idx = a.actor;
                lunge_.t = 0.f;
                lunge_.dir = len > 1.f ? Vector2{dx / len, dy / len} : Vector2{0, 0};
                break;
            }
            case CombatAction::Ranged:
                delay = kProjDur;
                projCol = a.actorHero ? roleColor(heroes[a.actor].role) : kDamage;
                break;
            case CombatAction::Heal:
                delay = 0.3f;
                break;
            case CombatAction::Effect:
                delay = 0.25f;
                break;
            default:  // Potion
                delay = 0.f;
                break;
        }

        for (size_t hi = 0; hi < a.hits.size(); ++hi) {
            const auto& h = a.hits[hi];
            const float stagger = (a.kind == CombatAction::Heal && a.hits.size() > 1)
                                      ? 0.16f * static_cast<float>(hi) : 0.f;
            const float hitDelay = delay + stagger;
            Vector2 to = posOf(h.targetHero, h.idx);
            if (a.kind == CombatAction::Ranged || (a.kind == CombatAction::Heal && a.actor >= 0)) {
                Proj p;
                p.from = from;
                p.to = to;
                p.col = projCol;
                p.t = -stagger;
                projs_.push_back(p);
            }
            Floater f;
            float jitter = static_cast<float>(static_cast<int>(uiRng_() % 21) - 10);
            f.pos = {to.x + jitter, to.y - halfSize(h.targetHero, h.idx) - 4.f};
            f.text = h.heal ? fmt("+%d", h.amount) : fmt("-%d%s", h.amount, h.crit ? "!" : "");
            f.col = h.heal ? kHeal : kDamage;
            f.size = h.crit ? 32.f : 22.f;
            f.delay = hitDelay;
            f.hero = h.targetHero;
            f.idx = h.idx;
            f.heal = h.heal;
            floaters_.push_back(f);

            if (!h.targetHero && !h.heal && h.coins > 0) {  // с врага выпали монеты
                Floater cf;
                cf.pos = {to.x, to.y - halfSize(false, h.idx) + 20.f};
                cf.text = fmt("+%d мон.", h.coins);
                cf.col = kCoin;
                cf.size = 18.f;
                cf.delay = 0.2f;
                cf.fired = true;
                floaters_.push_back(cf);
            }
        }
    }
}

void Game::updateAnims(float dt) {
    if (lunge_.active) {
        lunge_.t += dt;
        if (lunge_.t >= kLungeDur) lunge_.active = false;
    }
    for (auto& p : projs_) p.t += dt;
    projs_.erase(std::remove_if(projs_.begin(), projs_.end(), [](const Proj& p) { return p.t >= kProjDur; }),
                 projs_.end());

    for (auto& f : floaters_) {
        f.age += dt;
        if (!f.fired && f.age >= f.delay) {
            f.fired = true;  // момент попадания - вспышка на цели
            int fi = f.idx;
            if (fi < 0) fi = 0;
            if (fi > kMaxRoster - 1) fi = kMaxRoster - 1;
            Flash& fl = (f.hero ? heroFlash_ : enemyFlash_)[fi];
            fl.t = kFlashDur;
            fl.heal = f.heal;
        }
    }
    floaters_.erase(std::remove_if(floaters_.begin(), floaters_.end(),
                                   [](const Floater& f) { return f.age > f.delay + kFloatLife; }),
                    floaters_.end());

    for (auto& f : heroFlash_) f.t = std::max(0.f, f.t - dt);
    for (auto& f : enemyFlash_) f.t = std::max(0.f, f.t - dt);
}

void Game::drawBossCard(int x, int y, int w, int h, int bossId) const {
    const BossInfo& b = bossInfo(bossId);
    const Color bc = bossColor(bossId);
    DrawRectangle(x, y, w, h, {24, 25, 34, 255});
    DrawRectangleLines(x, y, w, h, bc);

    drawIconBox(bossArt(bossId), "", bc, firstGlyph(b.name), x + 16.f, y + 14.f, 72.f);
    drawText(b.name, x + 104.f, y + 10.f, 30, bc);
    drawText(b.title, x + 104.f, y + 46.f, 18, kDim);
    drawText(fmt("ЗДР %d    АТК %d    ЗАЩ %d    СКР %d", b.hp, b.atk, b.def, b.spd), x + 104.f, y + 70.f, 17, kText);

    float cy = static_cast<float>(y + 100);
    auto section = [&](const char* title, Color col, const std::vector<std::string>& items) {
        drawText(title, x + 16.f, cy, 17, col);
        cy += 24;
        for (const auto& item : items) {
            auto lines = wrap(item, static_cast<float>(w - 60), 15);
            for (size_t i = 0; i < lines.size(); ++i) {
                drawText((i == 0 ? "- " : "  ") + lines[i], x + 22.f, cy, 15, kText);
                cy += 18;
            }
        }
        cy += 8;
    };
    section("СПОСОБНОСТИ", kAccent, b.abilities);
    section("СИЛЬНЫЕ СТОРОНЫ", kBad, b.strengths);
    section("СЛАБЫЕ СТОРОНЫ", kGood, b.weaknesses);
}

void Game::drawBossIntro() {
    drawBossCard(kGridX, kGridY, kArenaW, kArenaH - 46, run_->pendingBossId());
    drawTextCentered("Enter - начать бой     I - инвентарь: подготовь отряд!", kGridX + kArenaW / 2.f,
                     kGridY + kArenaH - 36.f, 18, kAccent);
}

void Game::drawSprite(Vector2 c, int size, Color col, const std::string& name, int hp, int maxHp, Flash fl,
                      Vector2 offset, const std::string& tag, const std::string& art, const std::string& art2,
                      int shield) const {
    const bool alive = hp > 0;
    const bool captive = !tag.empty();
    const int x = static_cast<int>(c.x + offset.x) - size / 2;
    const int y = static_cast<int>(c.y + offset.y) - size / 2;
    Color body = alive ? col : Color{70, 70, 78, 255};
    if (captive) body = {70, 60, 55, 255};
    Color tint = alive ? Color{255, 255, 255, 255} : Color{90, 90, 100, 255};
    if (captive) tint = {120, 105, 100, 255};
    const bool hasArt = tex(art) || (!art2.empty() && tex(art2));
    if (hasArt) {
        drawIconBox(art, art2, body, "", static_cast<float>(x), static_cast<float>(y), static_cast<float>(size), tint);
    } else {
        DrawRectangle(x, y, size, size, body);
        DrawRectangleLines(x, y, size, size, {240, 240, 245, 120});
        drawTextCentered(alive ? firstGlyph(name) : "x", x + size / 2.f, y + size * 0.5f - size * 0.27f,
                         size * 0.5f, {20, 20, 28, 255});
    }
    if (fl.t > 0.f) DrawRectangle(x, y, size, size, Fade(fl.heal ? kHeal : kDamage, fl.t / kFlashDur * (hasArt ? 0.45f : 0.75f)));
    if (captive) drawTextCentered(tag, c.x, static_cast<float>(y) - 18.f, 14, kAccent);

    const int ty = static_cast<int>(c.y) + size / 2 + 3;
    drawTextCentered(name, c.x, static_cast<float>(ty), 14, alive ? kText : kDim);
    const int bw = std::max(size, 72) + 12;
    drawBar(static_cast<int>(c.x) - bw / 2, ty + 20, bw, 7, maxHp ? static_cast<float>(hp) / maxHp : 0.f,
            alive ? kGood : kDim);
    int hpTextY = ty + 29;
    if (alive && shield > 0) {
        // Отдельная полоска щита: видна только пока щит не израсходован.
        drawBar(static_cast<int>(c.x) - bw / 2, ty + 29, bw, 6, 1.f, kShield);
        drawText(fmt("+%d", shield), c.x + bw / 2.f + 4.f, static_cast<float>(ty + 27), 11, kShield);
        hpTextY = ty + 37;
    }
    drawTextCentered(fmt("%d/%d", std::max(0, hp), maxHp), c.x, static_cast<float>(hpTextY), 13, kDim);
}

// Снятая рунами Сейдмарда броня: бейдж «-N ЗАЩ» рядом с врагом,
// в том же стиле, что и «+N АТК» Барда у союзника.
void Game::drawEnemyDefShred(const Enemy& e, Vector2 c, int size) const {
    if (!e.alive() || e.defShred <= 0) return;
    const std::string text = fmt("-%d ЗАЩ", e.defShred);
    const float fs = 14.f;
    const float bw = textWidth(text, fs) + 14.f;
    const float bx = c.x + size / 2.f + 12.f;
    const float by = c.y - 30.f;
    DrawRectangle(static_cast<int>(bx), static_cast<int>(by), static_cast<int>(bw), 22, Color{42, 25, 25, 230});
    DrawRectangleLines(static_cast<int>(bx), static_cast<int>(by), static_cast<int>(bw), 22, kBad);
    drawText(text, bx + 7.f, by + 4.f, fs, kBad);
}

void Game::drawArena() {
    const Combat* c = run_->combat();
    if (!c) return;
    const auto& heroes = run_->party().heroes;
    const auto& enemies = c->enemies();
    const int slots = c->slotCount();

    DrawRectangle(kGridX, kGridY, kArenaW, kArenaH, {22, 23, 32, 255});
    drawBackground("backgrounds/arena.png", kGridX, kGridY, kArenaW, kArenaH);
    DrawRectangleLines(kGridX, kGridY, kArenaW, kArenaH, kBad);
    drawText(fmt("БОЙ - раунд %d", std::max(1, c->round())), kGridX + 16.f, kGridY + 8.f, 22, kBad);
    const std::string st = c->status();
    if (!st.empty()) drawText(st, kGridX + 16.f, kGridY + 36.f, 16, kAccent);
    drawText("ОТРЯД", kGridX + 118.f, kGridY + 62.f, 13, kDim);
    drawText("ВРАГИ", kGridX + 536.f, kGridY + 62.f, 13, kDim);

    for (int i = 0; i < static_cast<int>(heroes.size()) && i < kMaxRoster; ++i) {
        const Hero& h = heroes[i];
        drawSprite(heroCenter(i), 64, roleColor(h.role), h.name, h.hp, h.maxHp, heroFlash_[i], lungeOffset(true, i),
                   h.away ? "В ПАСТИ" : "", heroArt(h.role), "", c->shieldOf(i));
        // Вдохновение Барда: показываем прибавку к АТК рядом с усиленным героем.
        if (h.alive() && h.buffAtkCombat > 0) {
            const std::string buff = fmt("+%d АТК", h.buffAtkCombat);
            const Vector2 hp = heroCenter(i);
            const float fs = 14.f;
            const float bw = textWidth(buff, fs) + 14.f;
            const float bx = hp.x + 38.f;
            const float by = hp.y - 30.f;
            DrawRectangle(static_cast<int>(bx), static_cast<int>(by), static_cast<int>(bw), 22, Color{28, 42, 30, 230});
            DrawRectangleLines(static_cast<int>(bx), static_cast<int>(by), static_cast<int>(bw), 22, kGood);
            drawText(buff, bx + 7.f, by + 4.f, fs, kGood);
        }
    }
    for (int i = 0; i < static_cast<int>(enemies.size()) && i < kMaxRoster; ++i) {
        const Enemy& e = enemies[i];
        if (!e.alive()) {
            bool taken = false;
            for (const auto& o : enemies)
                if (o.alive() && o.slot == e.slot) taken = true;
            if (taken) continue;
        }
        drawSprite(enemyCenter(e.slot, slots), e.size, enemyColor(e), e.name, e.hp, e.maxHp, enemyFlash_[i],
                   lungeOffset(false, i), "", e.art, e.bossId >= 0 ? bossArt(e.bossId) : "");
        drawEnemyDefShred(e, enemyCenter(e.slot, slots), e.size);
    }

    for (const Proj& p : projs_) {
        if (p.t < 0.f) continue;
        float u = std::min(1.f, p.t / kProjDur);
        float x = p.from.x + (p.to.x - p.from.x) * u;
        float y = p.from.y + (p.to.y - p.from.y) * u;
        DrawCircle(static_cast<int>(x), static_cast<int>(y), 11.f, Fade(p.col, 0.35f));
        DrawCircle(static_cast<int>(x), static_cast<int>(y), 6.f, p.col);
    }

    for (const Floater& f : floaters_) {
        if (f.age < f.delay) continue;
        float u = (f.age - f.delay) / kFloatLife;
        float alpha = std::max(0.f, 1.f - u * u);
        float y = f.pos.y - u * 45.f;
        drawTextCentered(f.text, f.pos.x + 1.f, y + 1.f, f.size, Fade({0, 0, 0, 255}, alpha));
        drawTextCentered(f.text, f.pos.x, y, f.size, Fade(f.col, alpha));
    }
}

}  // namespace dc
