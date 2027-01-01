#pragma once

#include "mm6r/assets/model.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace mm6r::assets {

// Temporary map-load mask. Terrain batches can share a picture between
// plain grass and a road. Keep their source cells distinct.
class MeadowCells {
public:
    MeadowCells(const data::OdmMap& map, std::span<const data::TileDesc> tiles);
    [[nodiscard]] bool contains(IVec2 cell) const;

private:
    std::bitset<data::kOdmCells * data::kOdmCells> m_open;
};

// Keep only terrain corners and small colour samples after map loading.
// Build the same clumps at the same world positions as the eye moves.
class GroundCover {
public:
    // Only supply the meadow mask for original terrain artwork.
    void add(const MeshBatch& batch, const core::Image& tile, const MeadowCells* meadow = nullptr);
    [[nodiscard]] bool empty() const { return m_cells.empty(); }
    [[nodiscard]] static IVec2 cell(Vec3 eye);
    // Exactly one terrain cell, stable while neighbouring cells stream in.
    [[nodiscard]] ModelPart patch(IVec2 tile) const;

private:
    struct Cell {
        Vec4 heights; // NW, NE, SE, SW
        std::size_t sample;
        bool meadow;
    };
    static constexpr u32 kSide = 16;
    std::vector<std::array<core::Rgba8, kSide * kSide>> m_samples;
    std::map<std::pair<int, int>, Cell> m_cells;
};

} // namespace mm6r::assets
