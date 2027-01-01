#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/core/image.h"

#include <algorithm>
#include <cstddef>
#include <span>

namespace mm6r::render {

// BITMAPS.LOD supplies four authored levels. Texture builds the rest by
// averaging alpha, which preserves a fully opaque last level. Art packs
// supply one image, but a replacement model can generate four levels.
[[nodiscard]] inline bool opaqueBitmap(const assets::MeshBatch& batch, std::span<const core::Image> levels) {
    if (batch.water || batch.colorKey || !batch.animation.empty() || batch.texture.starts_with('#') ||
        batch.texture.starts_with("art:") || levels.size() != 4)
        return false;
    for (std::size_t i = 0; i < levels.size(); ++i) {
        const auto& level = levels[i];
        if (level.empty() || level.width() != (levels.front().width() >> i) ||
            level.height() != (levels.front().height() >> i) ||
            !std::ranges::all_of(level.pixels(), [](auto p) { return p.a == 255; }))
            return false;
    }
    return true;
}

} // namespace mm6r::render
