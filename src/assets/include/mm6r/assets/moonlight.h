#pragma once

#include "mm6r/core/types.h"

namespace mm6r::assets {

// Direct light surviving Earth's shadow, shared by the scene and portraits.
[[nodiscard]] inline Vec3 lunarTransmission(float shadow) {
    return Vec3(1) - shadow * Vec3(0.30f, 0.76f, 0.85f);
}

} // namespace mm6r::assets
