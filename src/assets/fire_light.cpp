#include "mm6r/assets/fire_light.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace mm6r::assets {

namespace {

// A value 0..1 for each whole step of `x`, the same for the same step.
float stepValue(std::int64_t step) {
    auto h = static_cast<std::uint32_t>(step) * 0x9E3779B1U;
    h ^= h >> 15U;
    h *= 0x85EBCA77U;
    h ^= h >> 13U;
    return static_cast<float>(h & 0xFFFFU) / 65535.0f;
}

// Value noise 0..1 along `x`, eased between its steps.
float smoothNoise(double x) {
    const double floor = std::floor(x);
    const auto step = static_cast<std::int64_t>(floor);
    const auto t = static_cast<float>(x - floor);
    const float eased = t * t * (3.0f - (2.0f * t));
    return stepValue(step) + ((stepValue(step + 1) - stepValue(step)) * eased);
}

// The lit part of each kind of Pane, half as wide and half as high. The round
// one counts as a square of its area.
constexpr std::array<Vec2, 3> kPanes{{{40.0f, 50.0f}, {72.0f, 67.0f}, {69.0f, 69.0f}}};

// What the pane `light` sends to a face at `point` with the unit `normal`
// (zero: a sprite), of all it would receive pressed against the glass. The
// world shader has the same formula (windowGlow in fs_world.sc).
float paneShare(const FireLight& light, Vec3 point, Vec3 normal) {
    const Vec3 offset = point - light.position;
    if (glm::dot(offset, light.outward) <= 0.0f) {
        return 0.0f;
    }
    const Vec2 half = kPanes.at(static_cast<std::size_t>(light.pane));
    const float area = 4.0f * half.x * half.y;
    // Near the glass most of the light comes from the part beside the point,
    // far from it from all of the pane. Halfway between the two serves both.
    const Vec3 right(-light.outward.y, light.outward.x, 0.0f);
    const Vec3 beside = (right * std::clamp(glm::dot(offset, right), -half.x, half.x)) +
                        Vec3(0.0f, 0.0f, std::clamp(offset.z, -half.y, half.y));
    const Vec3 towards = (0.5f * beside) - offset;
    const float distance2 = glm::dot(towards, towards);
    const Vec3 way = towards / std::sqrt(distance2);
    const float leaving = std::max(-glm::dot(way, light.outward), 0.0f);
    const float facing = glm::dot(normal, normal) > 0.0f ? std::max(glm::dot(normal, way), 0.0f) : 0.5f;
    const float rim = 1.0f - (glm::dot(offset, offset) / (light.radius * light.radius));
    return rim * rim * facing * leaving * area / ((3.14159f * distance2) + area);
}

} // namespace

float windowLamp(const WindowOpening& window, float sunHeight, float seconds) {
    const float night = 1.0f - glm::smoothstep(-0.11f, 0.14f, sunHeight);
    const Vec3 centre = glm::floor((window.centre / 16.0f) + 0.515625f) * 16.0f;
    const float phase = glm::dot(centre, Vec3(0.017f, 0.013f, 0.016f)) + (1.4f * window.outward.x) +
                        (2.7f * window.outward.y);
    const float room = 0.5f + (0.5f * std::sin(phase + (1.7f * std::sin(phase * 0.73f))));
    const float flutter = 1.0f + (0.022f * std::sin((6.2831853f * seconds) + phase)) +
                          (0.011f * std::sin((10.995574f * seconds) - phase));
    return night * glm::smoothstep(0.09f, 0.37f, room) * flutter * (0.45f + (0.55f * room));
}

std::vector<FireLight> windowLights(std::span<const WindowOpening> windows, float sunHeight, float seconds) {
    // Lamplight through old glass. The eye has grown used to the dark, so it
    // shows stronger beside the moon than a light meter would have it.
    constexpr Vec3 kLamplight(1.0f, 0.72f, 0.43f);
    constexpr float kStrength = 2.4f;
    constexpr float kFaintest = 0.02f;
    std::vector<FireLight> lights;
    for (const auto& window : windows) {
        const float lamp = windowLamp(window, sunHeight, seconds);
        if (lamp > kFaintest) {
            // The shader squares a light's colour.
            lights.push_back({.position = window.centre,
                              .radius = kWindowReach,
                              .colour = kLamplight * (kStrength * std::sqrt(lamp)),
                              .outward = window.outward});
        }
    }
    return lights;
}

float fireFlicker(double seconds, float seed) {
    // Two layers: a slow swell and a quicker flutter, apart in their steps.
    constexpr double kSlow = 3.1; // steps a second
    constexpr double kQuick = 8.3;
    constexpr float kSlowShare = 0.65f;
    const float slow = smoothNoise((seconds * kSlow) + (seed * 17.13));
    const float quick = smoothNoise((seconds * kQuick) + (seed * 5.71) + 1000.0);
    const float n = (kSlowShare * slow) + ((1.0f - kSlowShare) * quick);
    return kFlickerLow + ((kFlickerHigh - kFlickerLow) * n);
}

Vec3 fireLightAt(Vec3 point, Vec3 normal, std::span<const FireLight> lights) {
    constexpr float kSprite = 0.5f;
    const float length = glm::length(normal);
    Vec3 sum(0.0f);
    for (const auto& light : lights) {
        const Vec3 towards = light.position - point;
        const float distance = glm::length(towards);
        if (light.radius <= 0.0f || distance >= light.radius) {
            continue;
        }
        if (glm::dot(light.outward, light.outward) > 0.0f) {
            sum += light.colour * paneShare(light, point, length > 0.0f ? normal / length : normal);
            continue;
        }
        const float fall = 1.0f - (distance / light.radius);
        float facing = kSprite;
        if (length > 0.0f) {
            facing = distance > 0.0f ? std::max(glm::dot(normal / length, towards / distance), 0.0f) : 1.0f;
        }
        sum += light.colour * (fall * fall * facing);
    }
    return sum;
}

std::vector<FireLight> nearestFireLights(std::span<const FireLight> lights, const std::vector<bool>& sectors,
                                         Vec3 eye, std::size_t count) {
    std::vector<FireLight> out;
    for (const auto& light : lights) {
        if (light.sector == 0 || sectors.empty() ||
            (light.sector < sectors.size() && sectors[light.sector])) {
            out.push_back(light);
        }
    }
    const auto away = [&](const FireLight& light) { return glm::length(light.position - eye); };
    std::ranges::stable_sort(out, {}, away);
    if (out.size() > count) {
        const float next = away(out[count]);
        out.resize(count);
        if (next > 0.0f) {
            for (auto& light : out) {
                light.colour *= std::clamp((next - away(light)) / (kFireFade * next), 0.0f, 1.0f);
            }
        }
    }
    return out;
}

float burstRadius(float radius, float grow, float age) {
    // Eased out: the swelling slows as the cube of the life left.
    const float t = std::clamp(age, 0.0f, 1.0f);
    const float rest = 1.0f - t;
    return radius * (1.0f + ((grow - 1.0f) * (1.0f - (rest * rest * rest))));
}

FireLight objectFireLight(const ObjectLight& kind, Vec3 position, std::optional<float> left, float flicker) {
    const float life = std::clamp(left.value_or(1.0f), 0.0f, 1.0f);
    const float reach = left ? 0.5f + (0.5f * life) : 1.0f;
    return {.position = position,
            .radius = kind.light * reach,
            .colour = kFireColour * (kind.strength * life * flicker)};
}

bool lightInView(const FireLight& light, Vec3 eye, Vec3 forward, Vec3 right, Vec3 up, float wide,
                 float high) {
    const Vec3 d = light.position - eye;
    const float ahead = glm::dot(d, forward);
    if (ahead < -light.radius) {
        return false;
    }
    // Each side a plane through the eye: how far the light stands out of it.
    const auto inside = [&](float across, float slope) {
        const float length = std::sqrt(1.0f + (slope * slope));
        return (std::abs(across) - (slope * ahead)) / length <= light.radius;
    };
    return inside(glm::dot(d, right), wide) && inside(glm::dot(d, up), high);
}

} // namespace mm6r::assets
