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

// Blades which leave one by one as the eye draws back. The roots that stay the
// longest come first, so a distant cell needs only the head of its indices.
struct CoverPart : ModelPart {
    std::vector<float> reach; // for each vertex, the distance at which its blade has sunk
};

// Keep only terrain corners and small colour samples after map loading.
// Build the same clumps at the same world positions as the eye moves.
class GroundCover {
public:
    // Only supply the meadow mask for original terrain artwork.
    void add(const MeshBatch& batch, const core::Image& tile, const MeadowCells* meadow = nullptr);
    [[nodiscard]] bool empty() const { return m_cells.empty(); }
    [[nodiscard]] static IVec2 cell(Vec3 eye);
    // The side in cells of a square of the distant ring, and the one at the eye.
    static constexpr int kBlock = 4;
    [[nodiscard]] static IVec2 block(Vec3 eye);
    // Exactly one terrain cell, stable while neighbouring cells stream in.
    [[nodiscard]] ModelPart patch(IVec2 tile) const;
    // The low turf of one cell, between and under the tufts of patch().
    [[nodiscard]] CoverPart turf(IVec2 tile) const;
    // The close sward at the feet of the eye, which fills in the turf.
    [[nodiscard]] CoverPart lawn(IVec2 tile) const;
    // Coarse clumps over a whole block, for where the tufts have ended.
    // Its picture holds the colours of its cells side by side.
    [[nodiscard]] ModelPart distant(IVec2 block) const;

private:
    struct Cell {
        Vec4 heights; // NW, NE, SE, SW
        std::size_t sample;
        bool meadow;
    };
    struct Pasture;
    static constexpr u32 kSide = 16;
    [[nodiscard]] CoverPart pasture(IVec2 tile, const Pasture& kind) const;
    // How far inside the grass a point of a cell lies: 0 at its edge, 1 within.
    [[nodiscard]] float margin(IVec2 tile, std::size_t sample, float u, float v) const;
    std::vector<std::array<core::Rgba8, kSide * kSide>> m_samples;
    std::map<std::pair<int, int>, Cell> m_cells;
};

} // namespace mm6r::assets
