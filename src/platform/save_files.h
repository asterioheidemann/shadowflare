#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "logic/save_game.h"

namespace sf {

// Saves on disk, kept safe from a crash or a power cut (docs: README, "Saves").
//
// A save is never written over in place: the new one goes to a temporary
// file next to it, is flushed to the disk and then takes the old one's name
// in one step, so there is always a whole save under that name. The saves
// before it stay as copies, save1.bak1.txt (the latest) to save1.bak5.txt,
// and one of them is opened when the save itself is damaged or missing.
inline constexpr int kSaveCopies = 5;

// Puts bytes in a file in one step: afterwards the file holds either all of
// them or, when this returns false, what it held before.
bool writeFileSafely(const std::filesystem::path& path, std::string_view bytes);

// The n-th copy of a save, 1 (the latest) to kSaveCopies.
std::filesystem::path saveCopy(const std::filesystem::path& save, int n);

// Where a save that cannot be read is put when the hero is saved again.
std::filesystem::path damagedSave(const std::filesystem::path& save);

// Whether there is a save under this name, or a copy to get it back from.
bool saveExists(const std::filesystem::path& save);

// Writes a save, keeping the one it replaces as a copy.
bool writeSave(const std::filesystem::path& save, std::string_view bytes);

struct OpenedSave {
    std::optional<SaveGame> save;  // none when neither the save nor a copy can be read
    int copy = 0;                  // the copy it came from; 0 for the save itself
    bool found = false;            // there was some file, readable or not
};
OpenedSave openSave(const std::filesystem::path& save, bool allowPlain);

// Deletes a save with its copies.
void removeSave(const std::filesystem::path& save);

}  // namespace sf
