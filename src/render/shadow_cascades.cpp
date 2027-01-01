#include "mm6r/render/shadow_cascades.h"

#include <glm/common.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mm6r::render {

namespace {

// Signed distance to the nearest side, in map units. Positive inside.
float inset(const ShadowCascade& square, const glm::vec4& light) {
    const auto p = square.projection * light;
    return (1.0f - std::max(std::abs(p.x), std::abs(p.y))) / square.projection[0][0];
}

// The light's view: from the light towards the world, turned only, so that a
// whole texel in it stays one as the squares move.
glm::mat4 lightView(Vec3 towardsLight) {
    const Vec3 light = glm::normalize(towardsLight);
    const Vec3 up = std::abs(light.z) > 0.99f ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(0.0f, 0.0f, 1.0f);
    return glm::lookAtRH(Vec3(0.0f), -light, up);
}

// A box of the world as `view` sees it: its least and its greatest corner,
// with the depth in z (the view looks along -z) and a margin to it.
std::array<Vec3, 2> seenBox(const glm::mat4& view, Vec3 low, Vec3 high) {
    std::array<Vec3, 2> box{Vec3(std::numeric_limits<float>::max()),
                            Vec3(std::numeric_limits<float>::lowest())};
    for (int corner = 0; corner < 8; ++corner) {
        const Vec3 at((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y,
                      (corner & 4) != 0 ? high.z : low.z);
        const Vec3 seen = Vec3(view * glm::vec4(at, 1.0f)) * Vec3(1.0f, 1.0f, -1.0f);
        box[0] = glm::min(box[0], seen);
        box[1] = glm::max(box[1], seen);
    }
    constexpr float kMargin = 64.0f;
    box[0].z -= kMargin;
    box[1].z += kMargin;
    return box;
}

// The square of half a side `reach` round the point `at` of the light's view.
glm::mat4 squareProjection(Vec2 at, float reach, float nearest, float farthest, bool homogeneousDepth) {
    const Vec2 from = at - reach, to = at + reach;
    return homogeneousDepth ? glm::orthoRH_NO(from.x, to.x, from.y, to.y, nearest, farthest)
                            : glm::orthoRH_ZO(from.x, to.x, from.y, to.y, nearest, farthest);
}

} // namespace

float shadowStrength(float directionZ, Vec3 direct, bool modern) {
    constexpr float kFaint = 0.01f;
    const float light = glm::dot(direct, Vec3(1.0f));
    if (!modern)
        return directionZ > 0.05f && light > kFaint ? 1.f : 0.f;
    // During the change of light at twilight the key can fade even while
    // its source is well above the horizon.
    return glm::smoothstep(0.015f, 0.06f, directionZ) * glm::smoothstep(kFaint, 0.04f, light);
}

bool ShadowCascade::intersects(Vec3 at, float radius) const {
    return inset(*this, view * glm::vec4(at, 1.0f)) >= -(radius + texel);
}

std::array<bool, kShadowCascades> shadowCoverage(const std::array<ShadowCascade, kShadowCascades>& cascades,
                                                 Vec3 at, float radius) {
    // Every square has the same light axes and depth range. Even a caster
    // far from the eye can cast along the light ray into the finest one.
    const auto light = cascades.front().view * glm::vec4(at, 1.0f);
    std::array<bool, kShadowCascades> out{};
    bool covered = false;
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        const auto& square = cascades[i];
        const float margin = inset(square, light);
        out[i] = !covered && margin >= -(radius + square.texel);
        if (i + 1 < kShadowCascades) {
            // sunlit() blends into the next map over the border of this one.
            // Add four of the next map's texels for the change in normal
            // bias (1.5), taps (1) and filtering.
            const float guard = kShadowBlend * kShadowReach[i] + 4.0f * cascades[i + 1].texel;
            covered = margin > radius + guard;
        }
    }
    return out;
}

std::array<ShadowCascade, kShadowCascades> shadowCascades(Vec3 eye, Vec3 forward, Vec3 towardsLight, Vec3 low,
                                                          Vec3 high, int resolution, bool homogeneousDepth) {
    const glm::mat4 view = lightView(towardsLight);
    const auto [nearest, farthest] = seenBox(view, low, high);

    Vec3 ahead(forward.x, forward.y, 0.0f);
    ahead = glm::length(ahead) > 1.0e-4f ? glm::normalize(ahead) : Vec3(0.0f);

    std::array<ShadowCascade, kShadowCascades> out{};
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        const float reach = kShadowReach[i];
        const float texel = 2.0f * reach / static_cast<float>(resolution);
        const Vec3 centre = eye + (ahead * (reach * 0.5f));
        const glm::vec4 seen = view * glm::vec4(centre, 1.0f);
        const float x = std::round(seen.x / texel) * texel;
        const float y = std::round(seen.y / texel) * texel;
        out[i].view = view;
        out[i].projection = squareProjection({x, y}, reach, nearest.z, farthest.z, homogeneousDepth);
        out[i].texel = texel;
        out[i].centre = centre;
    }
    return out;
}

ShadowCascade boxCascade(Vec3 towardsLight, Vec3 low, Vec3 high, int resolution, bool homogeneousDepth) {
    const glm::mat4 view = lightView(towardsLight);
    const auto [nearest, farthest] = seenBox(view, low, high);
    const Vec3 middle = (nearest + farthest) * 0.5f, half = (farthest - nearest) * 0.5f;
    // Two texels beyond the box for the filter of the shader.
    const float reach = std::max(half.x, half.y) * (1.0f + (4.0f / static_cast<float>(resolution)));
    return {.view = view,
            .projection =
                squareProjection({middle.x, middle.y}, reach, nearest.z, farthest.z, homogeneousDepth),
            .texel = 2.0f * reach / static_cast<float>(resolution),
            .centre = (low + high) * 0.5f};
}

} // namespace mm6r::render
