#include "mm6r/app/places.h"

#include "mm6r/core/vfs.h"
#include "mm6r/platform/window.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace mm6r::app {

namespace {

// The entry of `dir` named `name` in any case (the game's folders differ:
// DATA, Data, data).
std::optional<std::filesystem::path> childNamed(const std::filesystem::path& dir, std::string_view name) {
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(dir, error)) {
        const auto found = entry.path().filename().string();
        if (found.size() == name.size() &&
            std::equal(found.begin(), found.end(), name.begin(), [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) ==
                       std::tolower(static_cast<unsigned char>(b));
            })) {
            return entry.path();
        }
    }
    return std::nullopt;
}

} // namespace

std::optional<std::filesystem::path> bundleParent(const std::filesystem::path& base) {
    const auto contents = base.parent_path();
    const auto app = contents.parent_path();
    if (base.filename() == "Resources" && contents.filename() == "Contents" && app.extension() == ".app") {
        return app.parent_path();
    }
    return std::nullopt;
}

OwnFiles bundleFiles(const std::filesystem::path& resources, const std::filesystem::path& support) {
    return {.rules = resources / "rules",
            .ui = resources / "ui",
            .lang = resources / "lang",
            .written = support,
            .bundled = true};
}

bool hasGameArchives(const std::filesystem::path& dir) {
    core::Vfs vfs;
    return vfs.mountDirectory(dir) && vfs.exists("data/bitmaps.lod") && vfs.exists("data/icons.lod") &&
           vfs.exists("data/sprites.lod") && vfs.exists("data/games.lod");
}

std::optional<std::filesystem::path> rememberedGame(const std::filesystem::path& support) {
    std::ifstream input(support / "game-path", std::ios::binary);
    const std::string saved{std::istreambuf_iterator<char>(input), {}};
    const std::filesystem::path dir(saved);
    if (!dir.is_absolute() || !hasGameArchives(dir)) {
        return std::nullopt;
    }
    return dir;
}

OwnFiles ownFilesFor(const std::filesystem::path& programDir, const std::filesystem::path& sourceTree) {
    const auto shipped = programDir / "mm6r";
    std::error_code error;
    if (std::filesystem::is_regular_file(shipped / "rules" / "mm6.json", error)) {
        return {
            .rules = shipped / "rules", .ui = shipped / "ui", .lang = shipped / "lang", .written = shipped};
    }
    return {.rules = sourceTree / "rules",
            .ui = sourceTree / "ui",
            .lang = sourceTree / "lang",
            .written = programDir};
}

std::optional<std::filesystem::path> sourceTreeAbove(const std::filesystem::path& programDir) {
    std::error_code error;
    for (auto dir = programDir; !dir.empty(); dir = dir.parent_path()) {
        if (std::filesystem::is_regular_file(dir / "rules" / "mm6.json", error)) {
            return dir;
        }
        if (dir == dir.parent_path()) {
            break;
        }
    }
    return std::nullopt;
}

const OwnFiles& ownFiles() {
    static const OwnFiles files = [] {
        const auto programDir = platform::programDirectory();
#if defined(__APPLE__)
        if (bundleParent(programDir)) {
            return bundleFiles(programDir, platform::preferencesDirectory());
        }
#endif
        return ownFilesFor(programDir, sourceTreeAbove(programDir).value_or(programDir));
    }();
    return files;
}

bool holdsGame(const std::filesystem::path& dir) {
    const auto data = childNamed(dir, "data");
    return data && childNamed(*data, "icons.lod").has_value();
}

bool canWriteInto(const std::filesystem::path& dir) {
    // Create exclusively and keep cleanup tied to the open file, even during concurrent starts.
#if defined(_WIN32)
    const auto prefix = "mm6r-write-" + std::to_string(GetCurrentThreadId()) + "-";
    for (int attempt = 0; attempt < 16; ++attempt) {
        const auto probe = dir / (prefix + std::to_string(attempt) + ".tmp");
        const HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                        FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_EXISTS) {
                continue;
            }
            return false;
        }
        DWORD count = 0;
        const bool wrote = WriteFile(file, "mm6r", 4, &count, nullptr) != 0 && count == 4;
        return CloseHandle(file) != 0 && wrote;
    }
    return false;
#else
    auto probe = (dir / "mm6r-write-XXXXXX").string();
    const int file = ::mkstemp(probe.data());
    if (file < 0) {
        return false;
    }
    const bool wrote = ::unlink(probe.c_str()) == 0 && ::write(file, "mm6r", 4) == 4;
    return ::close(file) == 0 && wrote;
#endif
}

std::filesystem::path localAppData() {
#if defined(_WIN32)
    wchar_t* buffer = nullptr;
    std::size_t length = 0;
    std::filesystem::path found;
    if (_wdupenv_s(&buffer, &length, L"LOCALAPPDATA") == 0 && buffer != nullptr) {
        found = buffer;
    }
    std::free(buffer);
    return found;
#else
    return {};
#endif
}

std::filesystem::path virtualStoreFor(const std::filesystem::path& dir,
                                      const std::filesystem::path& localAppData) {
    return localAppData / "VirtualStore" / dir.relative_path();
}

std::filesystem::path SharedFolder::read(const std::filesystem::path& name) const {
    std::error_code error;
    auto own = written / name;
    if (!under || std::filesystem::exists(own, error)) {
        return own;
    }
    const auto below = *under / name;
    return std::filesystem::exists(below, error) ? below : own;
}

SharedFolder sharedFolder(const std::filesystem::path& dir, bool writable,
                          const std::filesystem::path& localAppData) {
    if (writable || localAppData.empty()) {
        return {.written = dir, .under = std::nullopt};
    }
    return {.written = virtualStoreFor(dir, localAppData), .under = dir};
}

std::filesystem::path ownWrittenFolder(const std::filesystem::path& preferred, bool writable,
                                       const std::filesystem::path& localAppData) {
    if (writable) {
        return preferred;
    }
    return localAppData.empty() ? std::filesystem::path() : localAppData / "mm6r";
}

std::filesystem::path settingsFile(const std::filesystem::path& programDir, const OwnFiles& own) {
    if (!own.bundled && holdsGame(programDir)) {
        return childNamed(programDir, "mm6.ini").value_or(programDir / "mm6.ini");
    }
    return own.written / "mm6r.ini";
}

std::optional<std::filesystem::path> gameFolder(const std::optional<std::filesystem::path>& argument,
                                                const std::optional<std::filesystem::path>& variable,
                                                const std::filesystem::path& programDir) {
    // Without a separator at the end (C:/Games/MM6/ as C:/Games/MM6).
    const auto bare = [](const std::filesystem::path& dir) {
        return dir.has_filename() || dir == dir.root_path() ? dir : dir.parent_path();
    };
    if (argument) {
        return bare(*argument);
    }
    if (variable) {
        return bare(*variable);
    }
    if (holdsGame(programDir)) {
        return programDir;
    }
    return std::nullopt;
}

} // namespace mm6r::app
