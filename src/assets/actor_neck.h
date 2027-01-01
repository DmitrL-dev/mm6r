#pragma once

#include "mm6r/core/types.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mm6r::assets {

// The visible height between collar and jaw varies around the neck. Give
// each meridian the full strip of texels. The hidden part of the mesh can
// clamp to either end. Heights use the same units as the face sculpt.
struct ThroatBand {
    float start, contact;

    ThroatBand(float angle, bool gown) {
        const float c = std::cos(angle);
        const float back = std::min(0.f, c);
        start = 783 + 22 * (1 - std::max(0.f, c));
        contact = 847 + (gown ? 24 : 28) * (1 - c) - (gown ? 11 : 14) * back * back;
    }

    [[nodiscard]] float row(float z) const {
        return 291.5f + 89 * std::clamp((z - start) / (contact + 6 - start), 0.f, 1.f);
    }
    [[nodiscard]] float height(u32 y) const {
        return std::lerp(start, contact + 6, std::clamp((y - 291.f) / 89, 0.f, 1.f));
    }
    [[nodiscard]] static float angleAt(u32 x) {
        return std::numbers::pi_v<float> * std::clamp((x - 19.f) / 140, 0.f, 1.f);
    }
    [[nodiscard]] static float column(float angle) { return 19.5f + 140 * angle / std::numbers::pi_v<float>; }
};

} // namespace mm6r::assets
