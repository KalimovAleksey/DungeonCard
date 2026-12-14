#include "Dungeon.h"
#include <algorithm>
#include <queue>
#include "Boss.h"

namespace dc {

Dungeon::Dungeon() {
    Room r;
    r.card.type = RoomType::Start;
    r.card.difficulty = 0;
    r.card.doors = 15;
    r.pos = startPos();
    r.visited = true;
    rooms_[r.pos] = r;
    recomputeReach();
}

void Dungeon::save(std::ostream& os) const {
    os << "D " << rooms_.size();
    for (const auto& kv : rooms_) {
        const Room& r = kv.second;
        os << ' ' << r.pos.x << ' ' << r.pos.y << ' ' << static_cast<int>(r.card.type) << ' '
           << r.card.difficulty << ' ' << static_cast<int>(r.card.doors) << ' ' << cardSaveVariant(r.card) << ' '
           << (r.visited ? 1 : 0) << ' ' << (r.eventUsed ? 1 : 0);
    }
    os << ' ' << (hasBoss_ ? 1 : 0) << ' ' << bossPos_.x << ' ' << bossPos_.y;
    os << ' ' << (hasShop_ ? 1 : 0) << ' ' << shopPos_.x << ' ' << shopPos_.y;
}

bool Dungeon::load(std::istream& is, Dungeon& out) {
    std::string tag;
    size_t count = 0;
    if (!(is >> tag) || tag != "D" || !(is >> count)) return false;
    if (count > static_cast<size_t>(Width * Height) + 8) return false;

    Dungeon d;
    d.rooms_.clear();
    for (size_t i = 0; i < count; ++i) {
        Room r;
        int type = 0, doors = 0, variant = -1, visited = 0, eventUsed = 0;
        if (!(is >> r.pos.x >> r.pos.y >> type >> r.card.difficulty >> doors >> variant >> visited >> eventUsed))
            return false;
        if (!d.inBounds(r.pos)) return false;
        if (type < static_cast<int>(RoomType::Start) || type > static_cast<int>(RoomType::Event)) return false;
        r.card.type = static_cast<RoomType>(type);
        if (r.card.type == RoomType::Boss) {
            if (variant < 0 || variant >= kBossCount) return false;
        } else if (variant < -1 || variant > 2) {
            // 0..2 - элитный бой (старые сейвы различали вид элиты, новый - нет).
            return false;
        }
        r.card.doors = static_cast<uint8_t>(doors & 15);
        cardApplyVariant(r.card, variant);
        r.visited = visited != 0;
        r.eventUsed = eventUsed != 0;
        d.rooms_[r.pos] = r;
    }
    int hasBoss = 0, hasShop = 0;
    if (!(is >> hasBoss >> d.bossPos_.x >> d.bossPos_.y)) return false;
    if (!(is >> hasShop >> d.shopPos_.x >> d.shopPos_.y)) return false;
    if (d.rooms_.empty()) return false;
    d.hasBoss_ = hasBoss != 0;
    d.hasShop_ = hasShop != 0;
    if (d.hasShop_ && !d.rooms_.count(d.shopPos_)) return false;
    d.recomputeReach();
    out = std::move(d);
    return true;
}

void Dungeon::recomputeReach() {
    reach_.clear();
    std::queue<Vec2i> q;
    q.push(startPos());
    reach_.insert(startPos());
    while (!q.empty()) {
        Vec2i cur = q.front();
        q.pop();
        for (int i = 0; i < kDirCount; ++i) {
            Dir d = static_cast<Dir>(i);
            if (!linked(cur, d)) continue;
            Vec2i n = cur + dirDelta(d);
            if (reach_.insert(n).second) q.push(n);
        }
    }
}

bool Dungeon::placeShopAt(Vec2i p) {
    if (!inBounds(p) || rooms_.count(p) || hasShop_) return false;
    Room r;
    r.card.type = RoomType::Shop;
    r.card.difficulty = 0;
    r.card.doors = 0;
    for (int i = 0; i < kDirCount; ++i) {  // двери ко всем соседним клеткам внутри карты
        Dir d = static_cast<Dir>(i);
        if (inBounds(p + dirDelta(d))) r.card.doors |= doorBit(d);
    }
    r.pos = p;
    rooms_[p] = r;
    hasShop_ = true;
    shopPos_ = p;
    recomputeReach();
    return true;
}

Vec2i Dungeon::placeShop(Rng& rng) {
    std::vector<Vec2i> cells;
    for (int y = 0; y < Height; ++y)
        for (int x = 0; x < Width; ++x) {
            const int edge = std::min(std::min(x, Width - 1 - x), std::min(y, Height - 1 - y));
            if (edge > 1 || rooms_.count({x, y})) continue;
            for (int k = 0; k < (edge == 0 ? 3 : 1); ++k) cells.push_back({x, y});  // самый край втрое вероятнее
        }
    Vec2i p = cells[rng.range(0, static_cast<int>(cells.size()) - 1)];
    placeShopAt(p);
    return p;
}

const Room* Dungeon::roomAt(Vec2i p) const {
    auto it = rooms_.find(p);
    return it == rooms_.end() ? nullptr : &it->second;
}
Room* Dungeon::roomAt(Vec2i p) {
    auto it = rooms_.find(p);
    return it == rooms_.end() ? nullptr : &it->second;
}

Dungeon::PlaceResult Dungeon::check(const Card& c, Vec2i p) const {
    if (!inBounds(p)) return PlaceResult::OutOfBounds;
    if (rooms_.count(p)) return PlaceResult::Occupied;
    bool onlyUnconnected = false;
    for (int i = 0; i < kDirCount; ++i) {
        Dir d = static_cast<Dir>(i);
        if (!hasDoor(c.doors, d)) continue;
        const Room* n = roomAt(p + dirDelta(d));
        if (!n || !hasDoor(n->card.doors, opposite(d))) continue;
        if (connected(n->pos)) return PlaceResult::Ok;
        onlyUnconnected = true;  // дверь стыкуется, но комната ещё не подключена к входу (торговец)
    }
    return onlyUnconnected ? PlaceResult::ShopOnly : PlaceResult::NoConnection;
}

bool Dungeon::place(const Card& c, Vec2i p) {
    if (check(c, p) != PlaceResult::Ok) return false;
    Room r;
    r.card = c;
    r.pos = p;
    rooms_[p] = r;
    if (c.type == RoomType::Boss) {
        hasBoss_ = true;
        bossPos_ = p;
    }
    recomputeReach();
    return true;
}

bool Dungeon::linked(Vec2i p, Dir d) const {
    const Room* a = roomAt(p);
    const Room* b = roomAt(p + dirDelta(d));
    return a && b && hasDoor(a->card.doors, d) && hasDoor(b->card.doors, opposite(d));
}

std::vector<Vec2i> Dungeon::pathToNearest(Vec2i from, const Pred& target, const Pred& passable) const {
    std::map<Vec2i, Vec2i> parent;
    std::queue<Vec2i> q;
    q.push(from);
    parent[from] = from;
    while (!q.empty()) {
        Vec2i cur = q.front();
        q.pop();
        if (cur != from && target(rooms_.at(cur))) {
            std::vector<Vec2i> path;
            for (Vec2i p = cur; p != from; p = parent[p]) path.push_back(p);
            std::reverse(path.begin(), path.end());
            return path;
        }
        // Через непроходимую комнату (например, ещё живого босса) дальше не идём.
        if (cur != from && passable && !passable(rooms_.at(cur))) continue;
        for (int i = 0; i < kDirCount; ++i) {
            Dir d = static_cast<Dir>(i);
            if (!linked(cur, d)) continue;
            Vec2i n = cur + dirDelta(d);
            if (!parent.count(n)) {
                parent[n] = cur;
                q.push(n);
            }
        }
    }
    return {};
}

}  // namespace dc
