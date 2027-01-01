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
            // sunlit() takes the first match. Keep the 1% border on each
            // side (0.98 in clip space), and four of the next map's texels
            // for the change in normal bias (1.5), taps (1) and filtering.
            const float guard = 0.02f * kShadowReach[i] + 4.0f * cascades[i + 1].texel;
            covered = margin > radius + guard;
        }
    }
    return out;
}

std::array<ShadowCascade, kShadowCascades> shadowCascades(Vec3 eye, Vec3 forward, Vec3 towardsLight, Vec3 low,
                                                          Vec3 high, int resolution, bool homogeneousDepth) {
    // The light's view: from the light towards the world, turned only, so
    // that a whole texel in it stays one as the squares move.
    const Vec3 light = glm::normalize(towardsLight);
    const Vec3 up = std::abs(light.z) > 0.99f ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(0.0f, 0.0f, 1.0f);
    const glm::mat4 view = glm::lookAtRH(Vec3(0.0f), -light, up);

    // The world's depth in it: every corner of its box.
    float nearest = std::numeric_limits<float>::max();
    float farthest = std::numeric_limits<float>::lowest();
    for (int corner = 0; corner < 8; ++corner) {
        const Vec3 at((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y,
                      (corner & 4) != 0 ? high.z : low.z);
        // The view looks along -z.
        const float depth = -(view * glm::vec4(at, 1.0f)).z;
        nearest = std::min(nearest, depth);
        farthest = std::max(farthest, depth);
    }
    constexpr float kMargin = 64.0f;
    nearest -= kMargin;
    farthest += kMargin;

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
        out[i].projection =
            homogeneousDepth ? glm::orthoRH_NO(x - reach, x + reach, y - reach, y + reach, nearest, farthest)
                             : glm::orthoRH_ZO(x - reach, x + reach, y - reach, y + reach, nearest, farthest);
        out[i].texel = texel;
        out[i].centre = centre;
    }
    return out;
}

} // namespace mm6r::render
