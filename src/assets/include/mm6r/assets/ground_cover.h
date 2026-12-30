#pragma once

#include "mm6r/assets/model.h"

#include <array>
#include <cstddef>
#include <map>
#include <utility>
#include <vector>

namespace mm6r::assets {

// Keep only terrain corners and small colour samples after map loading.
// Build the same clumps at the same world positions as the eye moves.
class GroundCover {
public:
    void add(const MeshBatch& batch, const core::Image& tile);
    [[nodiscard]] bool empty() const { return m_cells.empty(); }
    [[nodiscard]] static IVec2 cell(Vec3 eye);
    // Exactly one terrain cell, stable while neighbouring cells stream in.
    [[nodiscard]] ModelPart patch(IVec2 tile) const;

private:
    struct Cell {
        Vec4 heights; // NW, NE, SE, SW
        std::size_t sample;
    };
    static constexpr u32 kSide = 16;
    std::vector<std::array<core::Rgba8, kSide * kSide>> m_samples;
    std::map<std::pair<int, int>, Cell> m_cells;
};

} // namespace mm6r::assets
