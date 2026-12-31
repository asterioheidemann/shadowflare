#include "platform/save_files.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include "core/log.h"
#include "formats/binary_reader.h"

namespace sf {
namespace {

namespace fs = std::filesystem;

// save1.txt with "bak1" is save1.bak1.txt.
fs::path beside(const fs::path& save, const std::string& what) {
    fs::path out = save;
    out.replace_filename(save.stem().string() + "." + what + save.extension().string());
    return out;
}

std::optional<std::string> readAll(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream text;
    text << in.rdbuf();
    if (in.bad()) return std::nullopt;
    return text.str();
}

bool flushToDisk(std::FILE* f) {
    if (std::fflush(f) != 0) return false;
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}

// The new name is in the folder, so on POSIX the folder is flushed too.
// Not every file system can; the file itself is whole either way.
void flushFolder([[maybe_unused]] const fs::path& folder) {
#ifndef _WIN32
    const int fd = ::open(folder.empty() ? "." : folder.c_str(), O_RDONLY);
    if (fd < 0) return;
    (void)fsync(fd);
    ::close(fd);
#endif
}

bool readable(std::string_view bytes) {
    try {
        SaveGame::open(bytes, true);
        return true;
    } catch (const FormatError&) {
        return false;
    }
}

// A file written whole next to the one it will replace.
struct Pending {
    fs::path temporary;
    fs::path target;
};

std::optional<Pending> writePending(const fs::path& path, std::string_view bytes) {
    std::error_code ec;
    Pending p;
    p.target = path;
    // A link stays a link: the file it names is the one replaced.
    if (fs::is_symlink(path, ec)) {
        p.target = fs::weakly_canonical(path, ec);
        if (ec) return std::nullopt;
    }
    p.temporary = p.target;
    p.temporary += ".tmp";
    std::FILE* f = std::fopen(p.temporary.string().c_str(), "wb");
    if (!f) return std::nullopt;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    ok = flushToDisk(f) && ok;
    ok = std::fclose(f) == 0 && ok;
    if (!ok) {
        fs::remove(p.temporary, ec);
        return std::nullopt;
    }
    return p;
}

bool putInPlace(const Pending& p) {
    std::error_code ec;
    fs::rename(p.temporary, p.target, ec);
    if (ec) {
        fs::remove(p.temporary, ec);
        return false;
    }
    flushFolder(p.target.parent_path());
    return true;
}

// Before a save is replaced: it becomes the latest copy and the oldest one
// goes. One that cannot be read must not push out a good copy, so it is put
// aside instead: it may only be from another version of the game.
void keepCopy(const fs::path& save) {
    const auto bytes = readAll(save);
    if (!bytes) return;
    std::error_code ec;
    const auto when = fs::last_write_time(save, ec);
    fs::path kept = damagedSave(save);
    if (readable(*bytes)) {
        // Up to the first number not in use, so a gap loses nothing.
        int last = 1;
        while (last < kSaveCopies && fs::exists(saveCopy(save, last), ec)) ++last;
        for (int n = last; n > 1; --n) {
            std::error_code moved;
            fs::rename(saveCopy(save, n - 1), saveCopy(save, n), moved);
            if (moved) {
                log::warn("Could not keep the older copies of {}: {}", save.string(), moved.message());
                return;
            }
        }
        kept = saveCopy(save, 1);
    } else {
        log::warn("{} is damaged; it is kept as {}", save.string(), kept.string());
    }
    if (!writeFileSafely(kept, *bytes)) {
        log::warn("Could not keep a copy of {}", save.string());
        return;
    }
    fs::last_write_time(kept, when, ec);
}

}  // namespace

bool writeFileSafely(const fs::path& path, std::string_view bytes) {
    const auto pending = writePending(path, bytes);
    return pending && putInPlace(*pending);
}

fs::path saveCopy(const fs::path& save, int n) { return beside(save, "bak" + std::to_string(n)); }

fs::path damagedSave(const fs::path& save) { return beside(save, "damaged"); }

bool saveExists(const fs::path& save) {
    std::error_code ec;
    if (fs::exists(save, ec)) return true;
    for (int n = 1; n <= kSaveCopies; ++n) {
        if (fs::exists(saveCopy(save, n), ec)) return true;
    }
    return false;
}

bool writeSave(const fs::path& save, std::string_view bytes) {
    // The copies are touched only once the new save is on the disk, so
    // failing again and again (a full disk) does not push them out.
    const auto pending = writePending(save, bytes);
    if (!pending) return false;
    keepCopy(save);
    return putInPlace(*pending);
}

OpenedSave openSave(const fs::path& save, bool allowPlain) {
    OpenedSave out;
    for (int n = 0; n <= kSaveCopies; ++n) {
        const fs::path file = n == 0 ? save : saveCopy(save, n);
        const auto bytes = readAll(file);
        if (!bytes) continue;
        out.found = true;
        try {
            out.save = SaveGame::open(*bytes, allowPlain);
            out.copy = n;
            if (n > 0) log::warn("{} cannot be read: using its copy {}", save.string(), file.string());
            return out;
        } catch (const FormatError& e) {
            log::warn("{}: {}", file.string(), e.what());
        }
    }
    return out;
}

void removeSave(const fs::path& save) {
    std::error_code ec;
    for (int n = kSaveCopies; n >= 1; --n) fs::remove(saveCopy(save, n), ec);
    fs::remove(damagedSave(save), ec);
    fs::remove(save, ec);
}

}  // namespace sf
