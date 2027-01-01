#include "mm6r/render/shadow_cascades.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>
#include <glm/vec4.hpp>

#include <cmath>

using mm6r::Vec3;
using mm6r::render::kShadowCascades;
using mm6r::render::kShadowReach;
using mm6r::render::ShadowCascade;
using mm6r::render::shadowCascades;
using mm6r::render::shadowCoverage;
using mm6r::render::shadowStrength;

namespace {

const Vec3 kLow(-32768.0f, -32768.0f, 0.0f);
const Vec3 kHigh(32768.0f, 32768.0f, 8000.0f);
constexpr int kResolution = 2048;

TEST_CASE("shadowStrength: the low sun and the fading moon release their shadows continuously") {
    const Vec3 daylight(1.f), faint(.01f, 0, 0), dim(.025f, 0, 0);
    CHECK(shadowStrength(-.1f, daylight, true) == 0);
    CHECK(shadowStrength(.015f, daylight, true) == 0);
    CHECK(shadowStrength(.0375f, daylight, true) == doctest::Approx(.5f));
    CHECK(shadowStrength(.06f, daylight, true) == 1);
    CHECK(shadowStrength(.9f, faint, true) == 0);
    CHECK(shadowStrength(.9f, dim, true) == doctest::Approx(.5f));
    CHECK(shadowStrength(.0375f, dim, true) == doctest::Approx(.25f));
    const float before = shadowStrength(.04999f, daylight, true);
    const float after = shadowStrength(.05001f, daylight, true);
    CHECK(before > .8f);
    CHECK(after > before);
    CHECK(after - before < .001f);
    CHECK(shadowStrength(.05f, daylight, false) == 0);
    CHECK(shadowStrength(.05001f, daylight, false) == 1);
    CHECK(shadowStrength(.9f, faint, false) == 0);
    CHECK(shadowStrength(.9f, dim, false) == 1);
}

glm::vec4 clip(const ShadowCascade& cascade, Vec3 at) {
    return cascade.projection * cascade.view * glm::vec4(at, 1.0f);
}

bool inside(const ShadowCascade& cascade, Vec3 at, bool homogeneousDepth) {
    const auto p = clip(cascade, at);
    const float lowDepth = homogeneousDepth ? -1.0f : 0.0f;
    return std::abs(p.x) <= 1.0f && std::abs(p.y) <= 1.0f && p.z >= lowDepth && p.z <= 1.0f;
}

} // namespace

TEST_CASE("shadowCascades: low light keeps remote casters along the ray and rejects those to the side") {
    const Vec3 eye(260, -348, 200);
    const Vec3 light = glm::normalize(Vec3(1.0f, 0.0f, 0.05f));
    for (const bool homogeneous : {false, true}) {
        const auto first =
            shadowCascades(eye, {0, 1, 0}, light, kLow, kHigh, kResolution, homogeneous).front();
        CHECK(first.intersects(first.centre + 12000.0f * light, 60));
        CHECK(first.intersects(first.centre + Vec3(0, 1220, 0), 25));
        CHECK_FALSE(first.intersects(first.centre + Vec3(0, 1240, 0), 25));
        CHECK_FALSE(first.intersects(first.centre + Vec3(0, 0, 1500), 100));
    }
}

TEST_CASE("shadowCascades: squares round the eye, each larger and coarser, the world within their depth") {
    const Vec3 eye(1000.0f, -2000.0f, 300.0f);
    const Vec3 light = glm::normalize(Vec3(0.3f, -0.4f, 0.8f));
    for (const bool homogeneous : {false, true}) {
        const auto cascades =
            shadowCascades(eye, Vec3(0.0f, 1.0f, 0.0f), light, kLow, kHigh, kResolution, homogeneous);
        for (std::size_t i = 0; i < kShadowCascades; ++i) {
            const auto& cascade = cascades[i];
            CHECK(cascade.texel == doctest::Approx(2.0f * kShadowReach[i] / kResolution));
            // Ahead of the eye by half its reach.
            CHECK(cascade.centre.y == doctest::Approx(eye.y + (kShadowReach[i] * 0.5f)));
            CHECK(inside(cascade, eye, homogeneous));
            // The world's top and bottom on the light's way through the square's
            // middle are within its depth.
            const auto onWay = [&](float z) {
                return cascade.centre + (light * ((z - cascade.centre.z) / light.z));
            };
            CHECK(inside(cascade, onWay(kHigh.z), homogeneous));
            CHECK(inside(cascade, onWay(kLow.z), homogeneous));
            // A point a little beyond its reach is not.
            const Vec3 beyond = cascade.centre + Vec3(kShadowReach[i] * 1.6f, 0.0f, 0.0f);
            CHECK_FALSE(inside(cascade, beyond, homogeneous));
            if (i > 0) {
                CHECK(cascade.texel > cascades[i - 1].texel);
            }
        }
        // Nearer the light, less deep: the depth grows away from the light.
        const auto& first = cascades[0];
        CHECK(clip(first, eye + (light * 100.0f)).z < clip(first, eye).z);
    }
}

TEST_CASE("shadowCascades: the squares move by whole texels, so the shadows do not shimmer") {
    const Vec3 light = glm::normalize(Vec3(-0.5f, 0.2f, 0.7f));
    const Vec3 forward(1.0f, 0.0f, 0.0f);
    const auto at = shadowCascades(Vec3(0.0f), forward, light, kLow, kHigh, kResolution, false);
    const auto moved =
        shadowCascades(Vec3(0.3f, 0.2f, 0.0f), forward, light, kLow, kHigh, kResolution, false);
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        // A fixed point of the world lands at the same place of the texture,
        // or a whole texel away.
        const Vec3 point(150.0f, -70.0f, 40.0f);
        const float a = clip(at[i], point).x;
        const float b = clip(moved[i], point).x;
        const float texels = (a - b) * kResolution / 2.0f;
        CHECK(std::abs(texels - std::round(texels)) < 1.0e-2f);
    }
}

TEST_CASE("shadowCascades: a light straight above does not break the view") {
    const auto cascades = shadowCascades(Vec3(0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f), kLow,
                                         kHigh, kResolution, false);
    const auto p = clip(cascades[0], Vec3(10.0f, 600.0f, 0.0f));
    CHECK(std::isfinite(p.x));
    CHECK(std::isfinite(p.y));
    CHECK(inside(cascades[0], Vec3(10.0f, 600.0f, 0.0f), false));
}

TEST_CASE("boxCascade: one square takes in a whole room from any side") {
    const Vec3 low(-384.0f, 0.0f, 0.0f), high(384.0f, 872.0f, 704.0f);
    for (const bool homogeneous : {false, true}) {
        for (const Vec3 light : {Vec3(0, 0, 1), Vec3(1, 0, .05f), Vec3(-.4f, .7f, .5f), Vec3(0, -1, .3f)}) {
            const auto square = mm6r::render::boxCascade(light, low, high, kResolution, homogeneous);
            for (int i = 0; i < 8; ++i) {
                const Vec3 corner(i & 1 ? high.x : low.x, i & 2 ? high.y : low.y, i & 4 ? high.z : low.z);
                CHECK(inside(square, corner, homogeneous));
            }
            const Vec3 middle = (low + high) * 0.5f;
            CHECK(clip(square, middle + light * 100.0f).z < clip(square, middle).z);
            // Fine enough for the bar of a window, 6 wide.
            CHECK(square.texel < 1.0f);
            CHECK(square.texel > 0.0f);
        }
    }
}

TEST_CASE("shadowCoverage: casters in the core of a square need only that depth map") {
    for (const bool homogeneous : {false, true}) {
        for (const auto light : {Vec3(0, 0, 1), glm::normalize(Vec3(1, 0, 0.07f))}) {
            const auto maps =
                shadowCascades({1600, -339, 97}, {0, 1, 0}, light, kLow, kHigh, kResolution, homogeneous);
            const Vec3 side(0, 1, 0);
            for (std::size_t i = 0; i < kShadowCascades; ++i) {
                // Above or beyond the camera along the light, still the same shadow.
                const Vec3 at = maps[i].centre + (side * (0.3f * kShadowReach[i])) + light * 6000.0f;
                const auto mask = shadowCoverage(maps, at, 80.0f);
                for (std::size_t j = 0; j < kShadowCascades; ++j)
                    CHECK(mask[j] == (j == i));
            }
            const auto outside = shadowCoverage(maps, maps.back().centre + side * 38000.0f, 100);
            for (const auto visible : outside)
                CHECK_FALSE(visible);
        }
    }
}

TEST_CASE("shadowCoverage: keep both maps at a join including receiver bias and the filter footprint") {
    for (const int resolution : {512, 2048}) {
        const auto maps = shadowCascades({0, 0, 100}, {0, 1, 0}, {0, 0, 1}, kLow, kHigh, resolution, false);
        for (std::size_t i = 0; i + 1 < kShadowCascades; ++i) {
            const float radius = 70.0f;
            const float reach = kShadowReach[i];
            const float filter = maps[i + 1].texel;
            for (float sign : {-1.0f, 1.0f}) {
                const auto maskAt = [&](float x) {
                    return shadowCoverage(maps, maps[i].centre + Vec3(sign * x, 0, 0), radius);
                };
                const float core = (1 - mm6r::render::kShadowBlend) * reach - radius;
                for (const float x : {reach + radius, reach - radius, core - 3 * filter}) {
                    const auto mask = maskAt(x);
                    CHECK(mask[i]);
                    CHECK(mask[i + 1]);
                }
                CHECK_FALSE(maskAt(core - 5 * filter)[i + 1]);
                CHECK_FALSE(maskAt(reach + radius + 2 * maps[i].texel)[i]);
            }
        }
        const auto wholeWorld = shadowCoverage(maps, Vec3(0), 60000);
        for (const auto visible : wholeWorld)
            CHECK(visible);
    }
}
