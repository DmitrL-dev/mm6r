#include "mm6r/audio/scene_sounds.h"

#include "mm6r/data/binary_reader.h"

#include <cstdint>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace mm6r::audio {
namespace {
namespace fs = std::filesystem;

constexpr std::uint32_t kRate = 22050;
constexpr std::uint32_t kHeader = 44;
constexpr std::uint32_t kMaxSize = kHeader + 16 * kRate * 2;

// Only the canonical PCM layout. The first sample follows the data size
// immediately, with no extra chunks or padding before a timed action.
bool validHeader(std::span<const std::byte> bytes) {
    data::BinaryReader reader(bytes);
    const auto tag = [&](std::string_view expected) {
        const auto text = reader.readFixedString(expected.size());
        return text && text.value() == expected;
    };
    const auto number = [&]<class T>(T expected) {
        const auto value = reader.read<T>();
        return value && value.value() == expected;
    };
    const auto size = static_cast<std::uint32_t>(bytes.size());
    return tag("RIFF") && number(size - 8u) && tag("WAVEfmt ") && number(16u) && number(std::uint16_t{1}) &&
           number(std::uint16_t{1}) && number(kRate) && number(2 * kRate) && number(std::uint16_t{2}) &&
           number(std::uint16_t{16}) && tag("data") && number(size - kHeader);
}

Wave load(const fs::path& file) {
    std::error_code error;
    if (!fs::is_regular_file(fs::symlink_status(file, error)))
        return {};
    const auto size = fs::file_size(file, error);
    if (error || size <= kHeader || size > kMaxSize || size % 2 != 0)
        return {};
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return {};
    auto bytes = std::make_shared<std::vector<std::byte>>(static_cast<std::size_t>(size));
    if (!in.read(reinterpret_cast<char*>(bytes->data()), static_cast<std::streamsize>(size)) ||
        in.peek() != std::char_traits<char>::eof() || !validHeader(*bytes))
        return {};
    return bytes;
}
} // namespace

SceneSounds::SceneSounds(const std::filesystem::path& folder) {
    std::error_code error;
    const auto base = folder.has_filename() ? folder : folder.parent_path();
    const bool present = fs::is_directory(fs::symlink_status(base, error));
    const auto read = [&](const fs::path& name) { return present ? load(base / name) : Wave{}; };

    constexpr std::array names{"dip.wav",    "wet_coins.wav", "dry_coins.wav", "jar_rain.wav",
                               "breath.wav", "lid.wav",       "brass_tap.wav", "heel.wav",
                               "cord.wav",   "hinge.wav",     "thaw.wav",      "honk.wav"};
    static_assert(names.size() == kActions);
    for (std::size_t i = 0; i < names.size(); ++i) {
        m_actions[i] = read(names[i]);
        if (!m_actions[i])
            m_actions[i] = foley(static_cast<Foley>(i));
    }
    for (unsigned i = 0; i < m_thunder.size(); ++i) {
        for (bool indoors : {false, true}) {
            auto& strike = m_thunder[i][indoors];
            strike = read("thunder" + std::to_string(i) + (indoors ? "_in.wav" : "_out.wav"));
            if (!strike)
                strike = audio::thunder(i, indoors);
        }
    }
    m_rain[false] = read("rain_out.wav");
    m_rain[true] = read("rain_in.wav");
    m_wind = read("wind.wav");
}

Wave SceneSounds::action(Foley cue) const {
    const auto i = static_cast<std::size_t>(cue);
    return i < m_actions.size() ? m_actions[i] : Wave{};
}

Wave SceneSounds::thunder(unsigned variant, bool indoors) const {
    return m_thunder[variant % m_thunder.size()][indoors];
}

Wave SceneSounds::rain(bool indoors) const {
    return m_rain[indoors];
}

Wave SceneSounds::wind() const {
    return m_wind;
}

} // namespace mm6r::audio
