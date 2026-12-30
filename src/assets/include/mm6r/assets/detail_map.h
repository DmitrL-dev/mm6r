#pragma once

#include "mm6r/core/image.h"

namespace mm6r::assets {

// Tileable surface detail. RG encode the two signed slopes about 128,
// B the fine grain and A the larger patches of material.
[[nodiscard]] core::Image detailMap();

} // namespace mm6r::assets
