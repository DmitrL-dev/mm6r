#include "mm6r/assets/detail_map.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace mm6r::assets {
namespace {

constexpr u32 kSize = 256;

// Smooth periodic noise, with independent corners for each octave.
float sample(u32 x, u32 y, u32 span) {
    const auto corner = [span](u32 a, u32 b) {
        const u32 mask = kSize / span - 1;
        u32 n = (a & mask) * 0x7f4a7c15u ^ (b & mask) * 0x85ebca6bu ^ span * 0x9e3779b9u;
        n ^= n >> 16;
        n *= 0x7feb352du;
        n ^= n >> 15;
        return static_cast<float>(n >> 8) / 8388608.0f - 1;
    };
    const auto fraction = [span](u32 v) {
        const float f = static_cast<float>(v % span) / static_cast<float>(span);
        return f * f * (3 - 2 * f);
    };
    const auto i = x / span, j = y / span;
    const auto u = fraction(x);
    return std::lerp(std::lerp(corner(i, j), corner(i + 1, j), u),
                     std::lerp(corner(i, j + 1), corner(i + 1, j + 1), u), fraction(y));
}

u8 channel(float value) {
    return static_cast<u8>(std::clamp(std::round(128 + value * 127), 1.0f, 255.0f));
}

} // namespace

core::Image detailMap() {
    core::Image image(kSize, kSize);
    std::vector<float> heights(kSize * kSize);
    const auto height = [&](u32 x, u32 y) -> float& { return heights[(y % kSize) * kSize + x % kSize]; };
    for (u32 y = 0; y < kSize; ++y) {
        for (u32 x = 0; x < kSize; ++x) {
            const float patch =
                0.68f * sample(x, y, 64) + 0.44f * sample(x, y, 32) + 0.24f * sample(x, y, 16);
            const float grain = 0.46f * sample(x, y, 4) + 0.37f * sample(x, y, 2) + 0.31f * sample(x, y, 1);
            height(x, y) = 0.75f * sample(x, y, 8) + 0.74f * grain + 0.33f * patch;
            image.at(x, y) = {128, 128, channel(grain), channel(patch)};
        }
    }
    for (u32 y = 0; y < kSize; ++y) {
        for (u32 x = 0; x < kSize; ++x) {
            auto& p = image.at(x, y);
            p.r = channel(height(x + kSize - 1, y) - height(x + 1, y));
            p.g = channel(height(x, y + kSize - 1) - height(x, y + 1));
        }
    }
    return image;
}
} // namespace mm6r::assets
