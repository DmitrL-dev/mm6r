#include "mm6r/render/frame_data.h"

#include <algorithm>
#include <cmath>

namespace mm6r::render {

namespace {

void put(FrameData& data, std::size_t texel, float x, float y, float z, float w) {
    data.at(4 * texel) = x;
    data.at((4 * texel) + 1) = y;
    data.at((4 * texel) + 2) = z;
    data.at((4 * texel) + 3) = w;
}

} // namespace

std::optional<FrameData> frameData(const IndoorLighting& lighting) {
    if (!lighting.enabled && lighting.firePoint.w <= 0.0f) {
        return std::nullopt;
    }
    FrameData data{};
    const std::size_t lights = std::min(lighting.lights.size(), kMaxLights);
    for (std::size_t i = 0; i < lights; ++i) {
        const auto& light = lighting.lights[i];
        put(data, kFrameLightsAt + i, light.position.x, light.position.y, light.position.z, light.radius);
        put(data, kFrameBrightnessAt + i, std::max(light.brightness, 0.0f),
            light.listed ? static_cast<float>(light.sector) + 1.0f : 0.0f, 0.0f, 0.0f);
    }
    const std::size_t fires = std::min(lighting.fires.size(), kMaxFireLights);
    for (std::size_t i = 0; i < fires; ++i) {
        const auto& fire = lighting.fires[i];
        put(data, kFrameFireLightsAt + i, fire.position.x, fire.position.y, fire.position.z, fire.radius);
        // A window's bearing, moved clear of 0, which marks a flame, and by
        // more than a turn for each other kind of glass.
        const auto& way = fire.outward;
        const float kind = 4.0f + (8.0f * static_cast<float>(fire.pane));
        const float bearing = way.x != 0.0f || way.y != 0.0f ? std::atan2(way.y, way.x) + kind : 0.0f;
        put(data, kFrameFireColoursAt + i, fire.colour.x, fire.colour.y, fire.colour.z, bearing);
    }
    for (std::size_t i = 0; i < kMaxDrops; ++i) {
        const auto& drop = lighting.drops.at(i);
        put(data, kFrameDropsAt + i, drop.x, drop.y, drop.z, drop.w);
    }
    for (std::size_t m = 0; m < kShadowCascades; ++m) {
        const auto& matrix = lighting.shadows.lookup.at(m);
        for (int column = 0; column < 4; ++column) {
            const auto& c = matrix[column];
            put(data, kFrameShadowsAt + (4 * m) + static_cast<std::size_t>(column), c.x, c.y, c.z, c.w);
        }
    }
    return data;
}

} // namespace mm6r::render
