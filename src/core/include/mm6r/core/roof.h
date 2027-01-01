#pragma once

#include "mm6r/core/types.h"

namespace mm6r::core {

// Solid chimney added over a walkable pitch. The foot is on the original
// slope, downhill is a horizontal unit vector. Each square ring gives
// (height above foot, half width) in the collision profile.
struct RoofChimney {
    Vec3 foot, downhill;
    Vec2 shoulder, cap;
    bool operator==(const RoofChimney&) const = default;
};

} // namespace mm6r::core
