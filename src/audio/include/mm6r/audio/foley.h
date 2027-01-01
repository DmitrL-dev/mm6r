#pragma once

#include "mm6r/audio/mixer.h"

namespace mm6r::audio {

enum class Foley { Dip, WetCoins, DryCoins, JarRain, Breath, Lid, BrassTap, Heel, Cord, Hinge, Thaw, Honk };

// Seconds from the choice to the sound of each impact. The same instants
// drive contact with the counter, even when the sound device is off.
struct CoinImpacts {
    float silver, lead;
};
inline constexpr CoinImpacts kWetImpacts{.165f, .465f};
inline constexpr CoinImpacts kDryImpacts{.207f, .507f};
inline constexpr float kLidRelease = .116f;
inline constexpr float kHonkRelease = .48f;

// Each action makes its own short mono PCM wave on first use.
[[nodiscard]] Wave foley(Foley cue);

// Three non-looping strikes, selected modulo three. The indoor version
// has the same timing, with the high frequencies dulled by the walls.
[[nodiscard]] Wave thunder(unsigned variant, bool indoors);

} // namespace mm6r::audio
