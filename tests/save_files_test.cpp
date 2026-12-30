// Saves on disk (src/platform/save_files.h): written in one step, with the
// last few kept as copies that are used when the save is damaged or gone.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>

#include "logic/save_seal.h"
#include "platform/save_files.h"

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

std::string saveAt(int level) {
    sf::SaveGame save;
    save.map = "f00_01";
    save.level = level;
    return sf::sealSave(save.write());
}

std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

void put(const fs::path& path, const std::string& bytes) {
    std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
}

// The level in the save that opens, or 0 when none does.
int levelOf(const fs::path& save) {
    const auto opened = sf::openSave(save, false);
    return opened.save ? opened.save->level : 0;
}

int copyUsed(const fs::path& save) { return sf::openSave(save, false).copy; }

int filesIn(const fs::path& folder) {
    int n = 0;
    for ([[maybe_unused]] const auto& entry : fs::directory_iterator(folder)) ++n;
    return n;
}

void testCopies(const fs::path& folder) {
    const fs::path save = folder / "save1.txt";
    check(!sf::saveExists(save) && !sf::openSave(save, false).found, "no save yet");
    for (int level = 1; level <= 8; ++level) check(sf::writeSave(save, saveAt(level)), "a save is written");
    check(levelOf(save) == 8 && copyUsed(save) == 0, "the save is the last one written");
    bool inOrder = true;
    for (int n = 1; n <= sf::kSaveCopies; ++n) inOrder = inOrder && levelOf(sf::saveCopy(save, n)) == 8 - n;
    check(inOrder, "the copies are the saves before it, latest first");
    check(filesIn(folder) == 1 + sf::kSaveCopies, "no older copies or temporary files are left");

    // Cut short, as by a crash while the old code wrote it.
    const std::string whole = read(save);
    put(save, whole.substr(0, whole.size() / 2));
    check(levelOf(save) == 7 && copyUsed(save) == 1, "a cut save opens from the latest copy");
    put(save, "");
    check(levelOf(save) == 7, "so does an empty one");
    put(sf::saveCopy(save, 1), "rubbish");
    check(levelOf(save) == 6 && copyUsed(save) == 2, "a damaged copy is passed over");
    fs::remove(save);
    check(sf::saveExists(save) && levelOf(save) == 6, "a missing save comes back from its copies");
    sf::removeSave(save);
    check(!sf::saveExists(save) && filesIn(folder) == 0, "deleting takes the copies too");
}

void testDamagedKept(const fs::path& folder) {
    const fs::path save = folder / "save2.txt";
    sf::writeSave(save, saveAt(1));
    sf::writeSave(save, saveAt(2));
    put(save, "from another version");
    check(sf::writeSave(save, saveAt(3)), "a damaged save is saved over");
    check(levelOf(save) == 3 && levelOf(sf::saveCopy(save, 1)) == 1, "it pushes no good copy out");
    check(!fs::exists(sf::saveCopy(save, 2)), "and is not one itself");
    check(read(sf::damagedSave(save)) == "from another version", "it is put aside");
    sf::removeSave(save);
    check(filesIn(folder) == 0, "deleting takes that too");
}

void testFailedWrite(const fs::path& folder) {
    const fs::path save = folder / "save3.txt";
    sf::writeSave(save, saveAt(4));
    // A folder in the temporary file's place: the write cannot even start.
    fs::path blocked = save;
    blocked += ".tmp";
    fs::create_directories(blocked / "in the way");
    check(!sf::writeSave(save, saveAt(5)), "a write that fails says so");
    check(levelOf(save) == 4 && copyUsed(save) == 0, "and leaves the save as it was");
    check(!fs::exists(sf::saveCopy(save, 1)), "and the copies too");
    fs::remove_all(blocked);
    check(sf::writeSave(save, saveAt(5)) && levelOf(save) == 5, "the next one works");
    sf::removeSave(save);
}

}  // namespace

int main() {
    const fs::path folder = fs::temp_directory_path() / ("sf_save_files_test_" + std::to_string(std::random_device{}()));
    fs::create_directories(folder);
    testCopies(folder);
    testDamagedKept(folder);
    testFailedWrite(folder);
    fs::remove_all(folder);
    if (failures) return EXIT_FAILURE;
    std::printf("save files: all passed\n");
    return EXIT_SUCCESS;
}
