#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/core/types.h"
#include "mm6r/render/portal_visibility.h"

#include <cstddef>
#include <span>
#include <vector>

namespace mm6r::render {

// Triangles that lie together, and the box round them.
struct CasterCell {
    Vec3 low{0.0f};
    Vec3 high{0.0f};
    IndexRun run{};
};

// The walls and the furniture of a room in one piece, for its depth maps. They
// need no picture, for nothing in it lets light through but the glass, which is
// left out: only the places, each once, and the triangles sorted by where they
// stand, so that a lamp in a corner draws that corner and not the whole house.
struct RoomCasters {
    std::vector<Vec3> positions;
    std::vector<u32> indices;
    // One after another from index 0, without gaps.
    std::vector<CasterCell> cells;
    // For the sun. A wall backs the round window of a chapel, and would keep
    // its light from the floor: `room` is all that stands before the glass, and
    // `iris` a screen in that wall's place with a round opening. In a room
    // without such a window `room` is everything and `iris` empty. No cell
    // holds the iris.
    IndexRun room{};
    IndexRun iris{};
};

// Whether the faces of `batch` become part of it.
[[nodiscard]] bool castsInRoom(const assets::MeshBatch& batch);

// Empty for a map that is not a furnished room.
[[nodiscard]] RoomCasters roomCasters(const assets::WorldMesh& mesh);

// The triangles of those `cells` that side `side` of a fire may see, `seen` the
// sides of each (fireShadowSides), as few runs as is worth while: a handful of
// triangles nobody sees cost less than another draw.
[[nodiscard]] std::vector<IndexRun> casterRuns(std::span<const CasterCell> cells, std::span<const u8> seen,
                                               std::size_t side);

} // namespace mm6r::render
