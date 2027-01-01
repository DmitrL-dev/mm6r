#pragma once

#include "mm6r/game/collision.h"

namespace mm6r::game {

// Build once per outdoor map. Visible model faces, including passable awnings,
// shelter the party. Add any generated roofs with Collider::addFace.
[[nodiscard]] Collider shelterCollider(const data::OdmMap& map);

// Fraction of open sky for precipitation at the party's eye, in [0, 1].
// Wind points in the direction the drops travel, at full strength from length 1.
[[nodiscard]] float skyExposure(const Collider& collider, Vec3 eye, Vec2 wind);

} // namespace mm6r::game
