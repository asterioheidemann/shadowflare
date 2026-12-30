#include "logic/item_info.h"

#include <cctype>
#include <cstdlib>
#include <format>
#include <utility>

#include "logic/magic.h"

namespace sf {

namespace {

// In the order of ItemDef::Stat.
constexpr const char* kStatNames[ItemDef::kStatCount] = {"ATK", "HIT", "DEF", "EVA", "MATK", "MHIT", "MDEF", "MEVA", "SPD", "WALK"};

// In the order of ItemDef::Modifier; what has no name here is not shown.
constexpr const char* kModNames[ItemDef::kModifierCount] = {
    "ATK", "DEF", "HIT", "EVA", "MATK", "MDEF", "MHIT", "MEVA", "SPD", "WALK", "HP", "MP", "STR",
    "MLV", "STUN%", "STUN", nullptr, "REGEN", "MREGEN", "MCOST", "REFL%", "REFL", "TABLET", "CAPSULE",
    "ABS%", "ABS", "GOLD", "MINE", "MINES", "CHANT", "DOG HP", "DOG ATK", "DOG HIT", "DOG DEF",
    "DOG EVA", "DOG MATK", "DOG MHIT", "DOG MDEF", "DOG MEVA"};

// The modifiers from here on are not part of the stats (Inventory::stats).
constexpr int kFirstOtherModifier = ItemDef::kModMaxHp;

std::string modifierText(int modifier, int v) {
    // Recovery in tenths of a percent a second, as the original's tooltip
    // shows it (0x40aed0).
    if (modifier == ItemDef::kModLifeRecovery || modifier == ItemDef::kModMentalRecovery) {
        return std::format("{}{}{}.{}%/s", kModNames[modifier], v < 0 ? "-" : "+", std::abs(v) / 10, std::abs(v) % 10);
    }
    return std::format("{}{:+d}", kModNames[modifier], v);
}

std::string elementText(int element, int v) {
    std::string name(elementName(element));
    for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return std::format("{}{:+d}", name, v);
}

}  // namespace

std::vector<ItemNote> itemStats(const Item& item) {
    const ItemDef& def = *item.def;
    std::vector<ItemNote> notes;
    for (std::size_t i = 0; i < def.stats.size() && !item.unidentified; ++i) {
        if (def.stats[i]) notes.push_back({std::format("{} {}", kStatNames[i], def.stats[i])});
    }
    if (def.durability > 0) notes.push_back({std::format("DUR {}/{}", item.durability(), def.durability)});
    if (def.weight > 0) notes.push_back({std::format("WT {}", def.weight)});
    if (def.requiredLevel > 1) notes.push_back({std::format("LV {}", def.requiredLevel)});
    if (def.effect[1] > 0) notes.push_back({std::format("+{} HP", def.effect[1])});
    return notes;
}

std::vector<ItemNote> itemBonuses(const Item& item) {
    std::vector<ItemNote> notes;
    if (item.unidentified) return notes;
    for (int i = 0; i < ItemDef::kModifierCount; ++i) {
        const int v = item.modifiers[static_cast<std::size_t>(i)];
        if (v != 0 && kModNames[i]) notes.push_back({modifierText(i, v)});
    }
    for (int e = 0; e < kElementCount; ++e) {
        const auto i = static_cast<std::size_t>(e);
        if (const int v = item.def->elements[i] + item.elementModifiers[i]) notes.push_back({elementText(e, v)});
    }
    return notes;
}

std::vector<std::vector<std::size_t>> wrapNotes(const std::vector<ItemNote>& notes, std::size_t max) {
    std::vector<std::vector<std::size_t>> lines;
    std::size_t used = 0;
    for (std::size_t i = 0; i < notes.size(); ++i) {
        const std::size_t length = notes[i].text.size();
        if (lines.empty() || used + 2 + length > max) {
            lines.emplace_back();
            used = length;
        } else {
            used += 2 + length;
        }
        lines.back().push_back(i);
    }
    return lines;
}

std::optional<ItemComparison> compareWithWorn(const Inventory& inventory, const Item& item) {
    if (!item.def) return std::nullopt;
    const auto slot = inventory.slotFor(*item.def);
    if (!slot || !inventory.equipped(*slot)) return std::nullopt;
    ItemComparison result;
    result.worn = &*inventory.equipped(*slot);

    Inventory after = inventory;
    after.equip(*slot, item);
    // A weapon can bring a shield back into use, or hide it.
    const auto& weapon = inventory.equipped(EquipSlot::Weapon);
    const auto& shield = inventory.equipped(EquipSlot::Shield);
    const bool hidden = weapon && weapon->def->twoHanded();
    const bool willHide = *slot == EquipSlot::Weapon ? item.def->twoHanded() : hidden;
    const bool shieldMoves = *slot == EquipSlot::Weapon && shield && hidden != willHide;
    if (item.unidentified || result.worn->unidentified || (shieldMoves && shield->unidentified)) {
        result.known = false;
        return result;
    }

    auto add = [&](std::string text, int change, bool lessIsBetter = false) {
        result.changes.push_back({std::move(text), (change > 0) != lessIsBetter ? 1 : -1});
    };
    const auto statsNow = inventory.stats(), statsThen = after.stats();
    for (std::size_t i = 0; i < statsNow.size(); ++i) {
        if (const int d = statsThen[i] - statsNow[i]) add(std::format("{}{:+d}", kStatNames[i], d), d);
    }
    for (int i = kFirstOtherModifier; i < ItemDef::kModifierCount; ++i) {
        const auto which = static_cast<ItemDef::Modifier>(i);
        const int d = after.modifier(which) - inventory.modifier(which);
        if (d != 0 && kModNames[i]) add(modifierText(i, d), d);
    }
    const auto elementsNow = inventory.elements(), elementsThen = after.elements();
    for (int e = 0; e < kElementCount; ++e) {
        const auto i = static_cast<std::size_t>(e);
        if (const int d = elementsThen[i] - elementsNow[i]) add(elementText(e, d), d);
    }
    if (const int d = after.wornWeight() - inventory.wornWeight()) add(std::format("WT{:+d}", d), d, true);
    if (shieldMoves && willHide) add("SHIELD UNUSED", -1);
    return result;
}

}  // namespace sf
