#pragma once

#include "mm6r/audio/foley.h"

#include <array>
#include <cstddef>
#include <filesystem>

namespace mm6r::audio {

// Read the scene's WAVs once. Missing actions and strikes use the generated
// sounds. The two kinds of rain and the wind are optional loops.
class SceneSounds {
public:
    explicit SceneSounds(const std::filesystem::path& folder);
    [[nodiscard]] Wave action(Foley cue) const;
    [[nodiscard]] Wave thunder(unsigned variant, bool indoors) const;
    [[nodiscard]] Wave rain(bool indoors) const;
    [[nodiscard]] Wave wind() const;

private:
    static constexpr std::size_t kActions = static_cast<std::size_t>(Foley::Honk) + 1;
    std::array<Wave, kActions> m_actions;
    std::array<std::array<Wave, 2>, 3> m_thunder;
    std::array<Wave, 2> m_rain;
    Wave m_wind;
};

} // namespace mm6r::audio
