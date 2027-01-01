#pragma once

#include "mm6r/assets/fire_light.h"
#include "mm6r/assets/furnishings.h"
#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/fire_effects.h"
#include "mm6r/render/indoor_scene.h"
#include "mm6r/render/shadow_cascades.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::render {

// The light of a furnished room (05-rendering.md): its fires, its windows
// under the sky outside, the beam of the sun or the moon through them and
// what the walls return of it all. In the room's own coordinates.

// A glazed opening: the middle of its glass and the way it faces, into the room.
struct RoomPane {
    Vec3 centre{0};
    Vec3 inward{0};
    bool round = false;
};

// What the light needs of the walls. It does not change during a visit.
struct RoomShell {
    std::vector<RoomPane> panes;
    Vec3 bounds{0}; // the recess y, partition y and deck z (RoomWindow::bounds)
    float half = 0; // of the width between the side walls
    float tier = 0; // RoomDaylight::tier and rose
    Vec4 rose{0};
    Vec3 low{0}, high{0}; // the box of all its faces
};

// `size` as FurnishingRoom's.
[[nodiscard]] RoomShell roomShell(const data::BlvMap& map, Vec2 size);

// The hearth and the candles of the furnishings, as they are drawn.
[[nodiscard]] std::vector<Fire> roomFires(const assets::FurnishingRoom& room);

// The most lights of each kind at once, together within kMaxFireLights. A
// flame casts shadows and keeps their maps (FireShadowPlan). A window does not.
inline constexpr std::size_t kRoomFlames = 10;
inline constexpr std::size_t kRoomPanes = 8;

struct RoomLight {
    std::vector<assets::FireLight> flames; // these cast shadows
    std::vector<assets::FireLight> panes;
    // The room as the sun or the moon sees it, for the depth map, where its
    // beam enters by a side window or by the round one.
    std::optional<ShadowCascade> beam;
};

// The light of a frame. Completes `weather` after RoomWeather::admit. Without
// a sky admitted there is only the light of the fires.
[[nodiscard]] RoomLight lightRoom(const RoomShell& shell, std::span<const Fire> fires, const Camera& camera,
                                  double seconds, RoomWeather& weather, bool homogeneousDepth);

} // namespace mm6r::render
