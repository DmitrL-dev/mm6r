#pragma once

#include "mm6r/core/types.h"

#include <cstdint>

namespace mm6r::assets {

// One sample at the party's position for the sky, landscape and portraits.
// Directions use +X east, +Y north and +Z up. Angles are in radians.
struct Atmosphere {
    Vec4 weather{0}; // rain, snow, airborne dust, mist
    Vec4 events{0};  // lightning intensity, strike azimuth, aurora, rainbow
    Vec3 sun{0}, moon{0};
    float moonLit = 0, cover = 0, seconds = 0, wind = 0;
    Vec2 facing{1, 0};
    bool active = false;
    float temperature = 15, humidity = 0.5f, damp = 0, frost = 0, heat = 0, exposure = 1;
    Vec2 airflow{0}; // wind velocity relative to the maximum for precipitation
    float dewPoint = 5;
    float flashAge = -1; // seconds since the bolt appeared, -1 outside the flash
};

struct SkyConditions {
    Vec3 sun{0, 0, 1}, moon{0, 0, -1};
    float moonLit = 0, yaw = 0;
    float cover = 0, rain = 0, snow = 0, fog = 0, wind = 0;
    float cold = 0, arid = 0, wet = 0;
    double seconds = 0; // game ticks converted to seconds, including across reloads
    std::uint64_t seed = 0;
    Vec3 position{0};
    Vec2 direction{1, 0};
    float season = 0; // -1 at midwinter, +1 at midsummer
};

[[nodiscard]] Atmosphere atmosphere(const SkyConditions& sky);
// Film of water on a surface. Use separate histories for the ground and
// the party. A roof stops fresh drops but does not instantly dry clothes.
[[nodiscard]] float surfaceMoisture(float current, const Atmosphere& air, double seconds, float exposure,
                                    bool skin);
[[nodiscard]] float solarEclipse(Vec3 sun, Vec3 moon);
[[nodiscard]] float lunarEclipse(Vec3 sun, Vec3 moon);

} // namespace mm6r::assets
