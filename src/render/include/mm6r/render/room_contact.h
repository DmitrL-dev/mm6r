#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/assets/surface.h"
#include "mm6r/core/types.h"

namespace mm6r::render {

// What marks the shade of a room (GroundContact::Vertex::away) from the bands
// along the walls of a street, which end at 1. fs_contact.sc has the same number.
inline constexpr float kRoomContact = 2.0f;

// How much of the room the furniture hides from each place of the floors, so
// that chests, benches and beds stand on them. `depth` is the share hidden,
// 0 to 1, on a grid fine enough for the foot of a bench. Made once with the
// scene and drawn in one piece over the floors. Empty for a map that is not a
// furnished room.
[[nodiscard]] assets::GroundContact roomContact(const assets::WorldMesh& mesh);

// The share of the sky over a level point that a triangle covers, its corners
// taken from that point and none below it. 0 where the point lies behind the
// triangle (its front has the corners counterclockwise).
[[nodiscard]] float hiddenShare(Vec3 a, Vec3 b, Vec3 c);

} // namespace mm6r::render
