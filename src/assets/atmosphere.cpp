#include "mm6r/assets/atmosphere.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mm6r::assets {
namespace {
float unit(float x) {
    return std::clamp(x, 0.0f, 1.0f);
}

// Visual noise only. Do not advance the game's random source when drawing.
float variation(std::uint64_t n) {
    n = (n ^ (n >> 30)) * 0xbf58476d1ce4e5b9ULL;
    n = (n ^ (n >> 27)) * 0x94d049bb133111ebULL;
    return static_cast<float>((n ^ (n >> 31)) >> 40) / 16777216.0f;
}

float wave(double phase, double period, std::uint64_t seed) {
    const double cycles = std::fmod(phase, period) / period + variation(seed);
    return static_cast<float>(std::sin(2.0 * std::numbers::pi * cycles));
}

// Give a bolt a fixed bearing throughout its rise and afterglow. Even
// consecutive occupied intervals leave more than 25 seconds between flashes.
Vec2 storm(double time, std::uint64_t seed, float rain, float cover, float& age) {
    const float strength = glm::smoothstep(0.44f, 0.88f, rain) * glm::smoothstep(0.71f, 0.95f, cover);
    if (strength <= 0)
        return {};
    constexpr double span = 42;
    const auto interval = static_cast<std::uint64_t>(std::floor(time / span));
    const auto draw = seed + interval * 3;
    const double within = std::fmod(time, span) - (6.0 + variation(draw + 1) * 15.0);
    if (within < 0 || within > 0.78 || variation(draw + 2) > 0.68f + 0.32f * strength)
        return {};
    const float seconds = static_cast<float>(within);
    age = seconds;
    const auto pulse = glm::smoothstep(0.0f, 0.105f, seconds) * (1 - glm::smoothstep(0.105f, 0.78f, seconds));
    const auto decay = std::exp(-3.1f * std::max(0.0f, seconds - 0.105f));
    return {strength * pulse * decay, variation(draw + 3) * 2 * std::numbers::pi_v<float>};
}
} // namespace

float solarEclipse(Vec3 sun, Vec3 moon) {
    const float radius = glm::mix(0.031f, 0.024f, glm::smoothstep(0.0f, 0.52f, moon.z));
    return (1 - glm::smoothstep(radius - 0.0135f, radius + 0.0135f, glm::length(moon - sun))) *
           glm::smoothstep(-0.056f, 0.044f, sun.z);
}

float lunarEclipse(Vec3 sun, Vec3 moon) {
    return (1 - glm::smoothstep(0.024f, 0.044f, glm::length(moon + sun))) *
           glm::smoothstep(-0.056f, 0.044f, moon.z);
}

Atmosphere atmosphere(const SkyConditions& sky) {
    Atmosphere out;
    out.active = true;
    out.sun = sky.sun;
    out.moon = sky.moon;
    out.moonLit = unit(sky.moonLit);
    out.facing = {std::cos(sky.yaw), std::sin(sky.yaw)};
    const auto t = std::max(0.0, sky.seconds);
    out.seconds = static_cast<float>(std::fmod(t, 3600.0));
    // An advected front and smaller eddies ride over the rules' long-term
    // forecast. Nothing here depends on frame count, camera angle or FPS.
    const Vec2 xy(sky.position);
    const auto seed = sky.seed;
    const auto front = wave(t - glm::dot(xy, Vec2(0.007f, 0.004f)), 268, seed + 1);
    const auto current = wave(t - glm::dot(xy, Vec2(-0.002f, 0.003f)), 56.3, seed + 2);
    const auto gust = wave(t - glm::dot(xy, Vec2(0.0013f, -0.0008f)), 11.7, seed + 3);
    const auto eddy = wave(t + glm::dot(xy, Vec2(0.0007f, 0.0003f)), 4.2, seed + 4);
    const float drift = 0.53f * front + 0.32f * current + 0.15f * gust;
    const float turn = 0.32f * current + 0.13f * gust + 0.04f * eddy;
    const auto wind = unit(sky.wind);
    const float speed = unit(wind + (wind * (1 - wind)) * (0.53f * gust + 0.37f * current + 0.17f * eddy));
    out.airflow = speed * Vec2(sky.direction.x * std::cos(turn) - sky.direction.y * std::sin(turn),
                               sky.direction.x * std::sin(turn) + sky.direction.y * std::cos(turn));
    // Opposing forecast directions cancel as the front passes. The gauge,
    // evaporation and dust must follow the same lull as the falling rain.
    out.wind = unit(glm::length(out.airflow));
    const float cover = unit(sky.cover);
    out.cover = unit(cover + (cover * (1 - cover)) * 0.43f * drift);
    const float cold = unit(sky.cold);
    const float arid = unit(sky.arid);
    const float solar = glm::smoothstep(-0.20f, 0.96f, sky.sun.z);
    const float rain = unit(sky.rain * (1 + 0.24f * drift + 0.09f * gust + 0.03f * eddy));
    // Degrees Celsius are a local art model, not a change to scripted
    // seasons, travel times or damage. A cloud layer moderates both extremes.
    const float baseline = 13.5f + 14 * arid - 22 * cold + 6.5f * sky.season;
    const float heat = (solar - 0.37f) * (13 + 6 * arid) * (1 - 0.54f * out.cover);
    const float height = std::clamp(sky.position.z * 0.00056f, -3.0f, 5.5f);
    out.temperature = baseline + heat - height - 4.5f * rain - 0.8f * out.wind + 1.4f * front +
                      0.42f * current + 0.15f * gust + 0.044f * eddy;
    if (sky.snow > 0)
        out.temperature = glm::mix(out.temperature, std::min(-2.0f, out.temperature), unit(sky.snow));
    const float freeze = 1 - glm::smoothstep(-1.5f, 2.0f, out.temperature);
    const float flurries = cold * glm::smoothstep(0.78f, 1.0f, out.cover) * (0.72f + 0.23f * drift);
    const float snow = unit(std::max(sky.snow, freeze * std::max(flurries, rain)));
    const float drops = rain * (1 - freeze) * (1 - unit(sky.snow));
    const float moisture = std::max({drops, snow, sky.fog});
    out.humidity = std::clamp(0.58f + 0.24f * out.cover + 0.22f * moisture + 0.07f * sky.wet - 0.14f * solar -
                                  0.33f * arid + 0.026f * current + 0.012f * gust,
                              0.08f, 1.0f);
    // Estimate the dew point from relative humidity. Limit saturation to
    // eliminate roundoff that would put the dew point above the air.
    const float vapor = std::log(out.humidity) + 17.62f * out.temperature / (243.12f + out.temperature);
    out.dewPoint = std::min(out.temperature, 243.12f * vapor / (17.62f - vapor));
    const float saturation = 1 - glm::smoothstep(0.05f, 2.2f, out.temperature - out.dewPoint);
    const float mist =
        unit(sky.fog * (1 + 0.15f * drift) + saturation * (1 - out.wind) * (1 - solar) * 0.18f);
    const float dust = unit(arid * glm::smoothstep(0.42f, 0.92f, out.wind) * (1 - unit(sky.wet)) *
                            (1 - moisture) * (0.86f + 0.14f * gust));
    out.weather = {drops, snow, dust, mist};
    out.damp = unit(sky.wet);
    out.frost = freeze * unit(0.23f * cold + snow + 0.65f * saturation + 0.55f * out.damp);
    out.heat = glm::smoothstep(26.0f, 40.0f, out.temperature) * (1 - 0.23f * out.wind);
    const Vec2 bolt = storm(t, seed, drops, out.cover, out.flashAge);
    const auto night = 1 - glm::smoothstep(-0.18f, -0.02f, sky.sun.z);
    const float curtains = glm::smoothstep(-0.35f, 0.88f, wave(t, 761, seed + 8));
    const auto aurora = cold * night * curtains * (1 - glm::smoothstep(0.18f, 0.85f, out.cover));
    const auto sunshine = glm::smoothstep(0.0f, 0.08f, sky.sun.z) *
                          (1 - glm::smoothstep(0.52f, 0.68f, sky.sun.z)) *
                          (1 - glm::smoothstep(0.76f, 0.97f, out.cover));
    const auto rainbow = sunshine * glm::smoothstep(0.015f, 0.22f, drops) * (1 - mist);
    out.events = {bolt.x, bolt.y, aurora, rainbow};
    return out;
}

float surfaceMoisture(float current, const Atmosphere& air, double seconds, float exposure, bool skin) {
    current = unit(current);
    if (seconds <= 0)
        return current;
    const float warmth = glm::smoothstep(-5.0f, 33.0f, air.temperature);
    const float sun = unit(air.sun.z) * (1 - air.cover) * unit(exposure);
    const float evaporation = 0.11f + 0.65f * warmth + 0.45f * air.wind + 0.5f * sun + (1 - air.humidity);
    const float dry = evaporation / (skin ? 33.0f : 119.0f);
    const float fresh =
        unit(exposure) * (air.weather.x + 0.13f * air.weather.y * warmth) / (skin ? 2.4f : 8.0f);
    const float rate = dry + fresh;
    const auto limit = fresh / rate;
    return unit(limit + (current - limit) * static_cast<float>(std::exp(-seconds * rate)));
}
} // namespace mm6r::assets
