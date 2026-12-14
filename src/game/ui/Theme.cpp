#include "game/ui/Theme.h"

namespace dc::ui {

Color roomColor(RoomType t) {
    switch (t) {
        case RoomType::Start:    return {90, 110, 150, 255};
        case RoomType::Combat:   return {170, 70, 70, 255};
        case RoomType::Treasure: return {200, 165, 60, 255};
        case RoomType::Trap:     return {10, 250, 85, 255};
        case RoomType::Rest:     return {70, 150, 90, 255};
        case RoomType::Boss:     return {135, 55, 165, 255};
        case RoomType::Shop:     return {55, 160, 175, 255};
        case RoomType::Forge:    return {200, 120, 60, 255};
        case RoomType::Event:    return {120, 180, 220, 255};
    }
    return kDim;
}

Color roleColor(Role r) {
    switch (r) {
        case Role::Warrior:   return {205, 140, 90, 255};
        case Role::Mage:      return {100, 140, 235, 255};
        case Role::Cleric:    return {235, 235, 235, 255};
        case Role::Rogue:     return {110, 200, 170, 255};
        case Role::Archer:    return {170, 210, 90, 255};
        case Role::Paladin:   return {225, 185, 70, 255};
        case Role::Berserker: return {215, 85, 65, 255};
        case Role::Druid:     return {80, 185, 115, 255};
        case Role::Bard:      return {225, 130, 210, 255};
        case Role::Seidmard:  return {150, 115, 235, 255};
        case Role::Monk:      return {215, 200, 150, 255};
        case Role::Puppeteer: return {120, 110, 235, 255};
        case Role::Assassin:  return {90, 205, 190, 255};
        case Role::Warlord:   return {230, 160, 70, 255};
        case Role::Crossbowman: return {145, 175, 205, 255};
    }
    return kDim;
}

Color bossColor(int id) {
    switch (id) {
        case BossSlime:    return {90, 200, 110, 255};
        case BossDevourer: return {170, 100, 70, 255};
        case BossKnight:   return {170, 175, 195, 255};
        case BossArchmage: return {160, 115, 235, 255};
        case BossDruid:    return {100, 160, 70, 255};
        case BossTroll:    return {120, 140, 95, 255};
        case BossNecro:    return {125, 125, 160, 255};
        case BossDragon:   return {225, 95, 45, 255};
    }
    return {135, 55, 165, 255};
}

Color enemyColor(const Enemy& e) {
    if (e.minion) return {200, 200, 210, 255};
    if (e.bossId >= 0) return bossColor(e.bossId);
    if (e.magic) return {150, 95, 205, 255};  // элитный маг
    if (e.thief) return {205, 165, 70, 255};  // элитный вор
    return {170, 70, 70, 255};
}

Color itemColor(ItemKind k) {
    switch (k) {
        case ItemKind::Weapon: return {225, 115, 95, 255};
        case ItemKind::Armor:  return {100, 155, 235, 255};
        case ItemKind::Relic:  return {185, 125, 235, 255};
        case ItemKind::Potion: return {110, 210, 130, 255};
    }
    return kDim;
}

// Цвет рамки по уровню предмета.
Color tierColor(int tier) {
    switch (tier) {
        case 1: return {150, 152, 165, 255};
        case 2: return {110, 210, 130, 255};
        case 3: return {100, 155, 235, 255};
        default: return {200, 130, 245, 255};
    }
}

const char* itemGlyph(ItemKind k) {
    switch (k) {
        case ItemKind::Weapon: return "О";
        case ItemKind::Armor:  return "Б";
        case ItemKind::Relic:  return "Р";
        case ItemKind::Potion: return "З";
    }
    return "?";
}

std::string firstGlyph(const std::string& s) {
    if (s.empty()) return "";
    unsigned char c = static_cast<unsigned char>(s[0]);
    size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    return s.substr(0, n);
}

}  // namespace dc::ui
