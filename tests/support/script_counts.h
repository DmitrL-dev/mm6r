#pragma once

#include "mm6r/core/mapped_file.h"

#include <zlib.h>

#include <cstddef>
#include <filesystem>

namespace mm6r::test {

struct ScriptCounts {
    std::size_t events;
    std::size_t steps;
};

// These two corpora read the stock icons archive directly, even with a
// patch installed. Select the Steam baseline by the archive, never by
// the counters produced by the parser under test (03-data-formats.md).
inline ScriptCounts scriptCounts(const std::filesystem::path& icons) {
    const auto file = core::MappedFile::open(icons);
    if (file && file.value().bytes().size() == 32772165) {
        const auto bytes = file.value().bytes();
        if (crc32(0, reinterpret_cast<const Bytef*>(bytes.data()), static_cast<uInt>(bytes.size())) ==
            0x2a6cfa9f) {
            return {.events = 2860, .steps = 14477};
        }
    }
    return {.events = 2859, .steps = 14433};
}

} // namespace mm6r::test
