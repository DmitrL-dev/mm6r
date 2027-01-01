#pragma once

#include "mm6r/assets/surface.h"

#include <array>
#include <span>
#include <vector>

namespace mm6r::assets {

// Painted timber, cloth, hardware and the postal emblem for #waystation.
[[nodiscard]] core::Image waystationAtlas();

// The solid carriage, without the entrance ramp. A position from a game
// without the wagon may be inside when the street first appears.
[[nodiscard]] bool insideWaystation(const DoorPanel& door, Vec3 feet);

// One carriage per door panel. The caller installs the door itself with
// addDoorPanels and supplies the returned outward-facing hulls to physics.
[[nodiscard]] std::vector<std::array<Vec3, 3>> addWaystations(WorldMesh& mesh,
                                                              std::span<const DoorPanel> doors);

} // namespace mm6r::assets
