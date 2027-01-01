#pragma once

#include "mm6r/assets/model.h"

#include <array>

namespace mm6r::assets {

// Sprite views 0..4, front to back. Empty views give no constraint.
// Positions in pixels of the front view, feet at z=0, facing +x.
// Empty if there is no usable surface.
using SpriteViews = std::array<core::Image, 5>;
[[nodiscard]] ModelPart spriteVolume(const SpriteViews& views);

// Coopered decorations have real end faces even with a single frontal picture.
[[nodiscard]] ModelPart caskVolume(const core::Image& image);

// Local to the pool at z=0. The opaque part casts a shadow. The streams
// share a second draw using the fountain's existing falling-water program.
struct FountainVolume {
    ModelPart sculpture;
    ModelPart streams;
};
[[nodiscard]] FountainVolume fountainVolume(float height, float fallRadius);
// At the pool surface, in map units: xy impact, z jet radius, w ripple phase.
[[nodiscard]] std::array<Vec4, 4> fountainImpacts(Vec2 centre, float yaw, float fallRadius);

// A plant grown to fit the source picture.
enum class Plant { Tree, Flowers, Cactus };
[[nodiscard]] ModelPart plantVolume(const core::Image& image, Plant kind, u32 variant = 0,
                                    bool distant = false);

} // namespace mm6r::assets
