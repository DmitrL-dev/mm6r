#pragma once

#include "mm6r/core/types.h"

#include <algorithm>

namespace mm6r::app {

// The camera and the reply panel share the same 960 x 720 minimum page.
struct VisitLayout {
    static constexpr float height = 720;
    float unit;
    Vec2 extent;
    float cardWidth, cardLeft;

    explicit VisitLayout(IVec2 viewport)
        : unit(std::min(viewport.x / 960.f, viewport.y / height)), extent(Vec2(viewport) / unit),
          cardWidth(std::clamp(extent.x * .43f, 486.f, 572.f)), cardLeft(extent.x - cardWidth - 32) {}
};

} // namespace mm6r::app
