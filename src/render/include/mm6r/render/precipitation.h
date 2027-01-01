#pragma once

#include "mm6r/core/types.h"

#include <memory>
#include <span>

namespace mm6r::assets {
struct WorldMesh;
}

namespace mm6r::render {
class Camera;

enum class PrecipitationKind { Rain, Snow, Splash, Ripple, Bead, Feather };

struct PrecipitationParticle {
    PrecipitationKind kind = PrecipitationKind::Rain;
    Vec3 position{};      // map units, the leading end of a streak or centre of a feather
    Vec3 velocity{};      // map units per second
    Vec3 normal{0, 0, 1}; // impact plane
    float radius = 0;     // map units, half the width of a drop or flake, half a feather's length
    float alpha = 0;      // 0..1
    float angle = 0;      // radians counterclockwise from screen up
};

// One field per outdoor view. Look direction and aspect affect visibility only.
// The returned span lives until the next update or reset.
class Precipitation {
public:
    Precipitation();
    ~Precipitation();
    Precipitation(const Precipitation&) = delete;
    Precipitation& operator=(const Precipitation&) = delete;

    // Discard the spatial index when replacing a map or editing its mesh in place.
    void reset();

    // Use the game clock, including pauses. Both intensities are in [0,1].
    // Snow takes priority when the sum exceeds 1. Wind is direction times strength.
    [[nodiscard]] std::span<const PrecipitationParticle> update(const assets::WorldMesh& mesh, bool enhanced,
                                                                const Camera& camera, float aspect,
                                                                double seconds, float rain, float snow,
                                                                Vec2 wind);

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
