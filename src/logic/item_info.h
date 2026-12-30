#pragma once

#include <optional>
#include <string>
#include <vector>

#include "logic/inventory.h"

namespace sf {

// One short piece of an item's description, as "ATK 20" or "REGEN+0.8%/s".
struct ItemNote {
    std::string text;
    int better = 0;  // in a comparison: 1 an improvement, -1 a loss
};

// What an item has whoever wears it: its base stats, durability, weight and
// level. An unidentified one keeps its base stats to itself.
std::vector<ItemNote> itemStats(const Item& item);
// Its rolled modifiers and what it adds to the hero's elements; none while
// it is unidentified.
std::vector<ItemNote> itemBonuses(const Item& item);

// Notes joined two spaces apart into lines of at most `max` characters,
// never breaking one in the middle: the indices each line holds.
std::vector<std::vector<std::size_t>> wrapNotes(const std::vector<ItemNote>& notes, std::size_t max);

// Ours: an item that could be worn against the one it would replace.
struct ItemComparison {
    const Item* worn = nullptr;  // in the inventory given to compareWithWorn
    // False when something unidentified has a part in it: the changes would
    // give its secrets away, so there are none.
    bool known = true;
    std::vector<ItemNote> changes;
};
// Everything that would change for the hero with `item` worn in the slot a
// right click puts it in (Inventory::slotFor), counted as the game counts
// what is worn: a broken item gives nothing, and a two-handed weapon hides
// the shield. None when the item is not worn or its slot is empty.
std::optional<ItemComparison> compareWithWorn(const Inventory& inventory, const Item& item);

}  // namespace sf
