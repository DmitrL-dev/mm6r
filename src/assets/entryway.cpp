#include "mm6r/assets/surface.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace mm6r::assets {
namespace {

// Read within one atlas tile. The two-texel inset keeps an adjacent tile
// out of the edge, even when an artist supplies a canvas of odd dimensions.
Vec3 tile(const core::Image& image, u32 column, u32 row, float u, float v, Vec3 fallback) {
    if (std::min(image.width(), image.height()) < 32)
        return fallback;
    const auto at = [](u32 size, u32 cell, float t) {
        return static_cast<u32>(cell * (0.5f * size) + 2 + std::clamp(t, 0.0f, 1.0f) * (0.5f * size - 5));
    };
    const auto p = image.at(at(image.width(), column, u), at(image.height(), row, v));
    return {p.r, p.g, p.b};
}

// Twelve lancets around a gilded rosette, with a second course of small
// roundels in the spandrels. Distances are in units of the window radius.
Vec3 roseGlass(Vec2 point, float grain) {
    const float r = glm::length(point);
    constexpr float step = std::numbers::pi_v<float> / 6;
    const float angle = std::atan2(point.y, point.x);
    const float sector = std::round(angle / step);
    const float a = std::abs(angle - sector * step);
    const Vec2 ray = r * Vec2(std::cos(a), std::sin(a));
    const Vec2 gap = r * Vec2(std::cos(step / 2 - a), std::sin(step / 2 - a));
    const float petal = glm::length((ray - Vec2(0.51f, 0)) / Vec2(0.30f, 0.108f));
    const float bead = glm::length(gap - Vec2(0.77f, 0));
    const float heart = 0.13f + 0.025f * std::cos(6 * angle);
    const float ring = std::min({std::abs(r - 0.91f), std::abs(r - 0.965f), std::abs(r - 0.185f)});
    const float lead = std::min({ring, std::abs(r - heart), 0.12f * std::abs(petal - 1),
                                 std::abs(bead - 0.092f), std::abs(bead - 0.059f)});
    if (lead < 0.011f || (r > 0.185f && r < 0.91f && gap.y < 0.009f && bead > 0.092f))
        return Vec3(41, 41, 40) + grain;
    const float ripple = 0.96f + 0.065f * std::sin(17 * point.x + 37 * point.y + std::sin(40 * r));
    Vec3 pane(34, 78, 108);
    if (r < heart || (r > 0.91f && r < 0.965f) || bead < 0.059f)
        pane = Vec3(247, 185, 77);
    else if (r <= 0.185f || bead < 0.092f)
        pane = Vec3(210, 226, 190);
    else if (petal < 1) {
        pane = static_cast<int>(sector) % 3 == 0 ? Vec3(175, 62, 42) : Vec3(38, 160, 166);
        pane = glm::mix(pane, Vec3(245, 235, 171), 0.56f * (1 - petal));
        if (ray.y < 0.006f || std::abs(ray.x - 0.51f) < 0.007f)
            pane *= 0.35f;
    }
    return pane * ripple + grain;
}

// Local x to the observer's right, y up, z out from the wall.
struct Frame {
    Vec3 origin, right, up, normal;

    void face(MeshBatch& batch, Vec3 at, Vec3 across, Vec3 down, float u = 1, float v = 1) const {
        const auto point = [this](Vec3 p) { return origin + right * p.x + up * p.y + normal * p.z; };
        const auto n =
            glm::normalize(glm::cross(point(at + down) - point(at), point(at + across) - point(at)));
        const auto first = static_cast<u32>(batch.vertices.size());
        for (auto t : std::array<Vec2, 4>{{{0, 0}, {0, 1}, {1, 1}, {1, 0}}}) {
            const auto p = point(at + across * t.x + down * t.y);
            batch.vertices.push_back({.x = p.x,
                                      .y = p.y,
                                      .z = p.z,
                                      .u = t.x * u,
                                      .v = t.y * v,
                                      .nx = n.x,
                                      .ny = n.y,
                                      .nz = n.z,
                                      .uMin = 0,
                                      .vMin = 0,
                                      .uMax = u,
                                      .vMax = v});
        }
        for (auto k : {0u, 1u, 2u, 0u, 2u, 3u})
            batch.indices.push_back(first + k);
        for (auto k : {0u, 1u, 1u, 2u, 2u, 3u, 3u, 0u})
            batch.lines.push_back(first + k);
    }

    void timber(MeshBatch& batch, float x, float top, float width, float height, float depth) const {
        const Vec3 a(x, top, depth), across(width, 0, 0), down(0, -height, 0), back(0, 0, 0.5f - depth);
        face(batch, a, across, down, width / 132, height / 132);
        face(batch, a + back, -back, down, depth / 132, height / 132);
        face(batch, a + across, back, down, depth / 132, height / 132);
        face(batch, a + back, across, -back, width / 132, depth / 132);
        face(batch, a + down, across, back, width / 132, depth / 132);
    }
};
} // namespace

core::Image roomTexture(std::string_view key, const ArchitectureArt& art) {
    constexpr std::array<std::string_view, 12> keys{
        "#room-floor",  "#room-wall",    "#room-ceiling", "#room-beam",  "#room-stone", "#room-door",
        "#room-window", "#room-service", "#room-oak",     "#room-vault", "#room-lime",  "#room-rose"};
    const auto found = std::ranges::find(keys, key);
    if (found == keys.end())
        return {};
    const auto material = found - keys.begin();
    constexpr u32 side = 256;
    core::Image result(side, side);
    for (u32 y = 0; y < side; ++y) {
        const float v = (y + 0.5f) / side;
        for (u32 x = 0; x < side; ++x) {
            const float u = (x + 0.5f) / side;
            const auto grain = static_cast<float>((x * 97u + y * 227u + x * y * 5u) % 17u) - 8;
            const auto oak = [&](float s, float t) {
                return tile(art.quarry, 0, 1, s, t,
                            Vec3(116, 80, 55) + grain + 9 * std::sin(355 * t + std::sin(13 * s)));
            };
            Vec3 rgb;
            switch (material) {
            case 0: { // Offset end joints so that the floor reads as laid boards.
                const auto plank = y / 32;
                const float along = glm::fract(u * 0.5f + (plank % 2 ? 0.5f : 0.0f));
                rgb = oak(along, v) * (plank % 3 == 0 ? 0.89f : 1.0f);
                if (y % 32 == 0 || x == 0)
                    rgb *= 0.44f;
                else if (y % 32 == 1)
                    rgb *= 1.16f;
                break;
            }
            case 1:
                rgb = tile(art.street, 1, 1, u, v, Vec3(188, 165, 128) + grain) * Vec3(0.91f, 0.89f, 0.86f);
                break;
            case 2:
                rgb = tile(art.detail, 1, 0, u, v, oak(u, v)) * (y % 32 == 0 ? 0.39f : 0.83f);
                break;
            case 3:
                rgb = oak(v, u) * Vec3(0.82f, 0.80f, 0.75f);
                break;
            case 4:
                rgb = tile(art.quarry, 1, 0, u, v,
                           Vec3(135, 126, 116) * (y % 32 < 2 || (x + 32 * (y / 32)) % 64 < 2 ? 0.69f : 1.0f) +
                               grain);
                break;
            case 5:
                rgb = tile(art.street, 0, 0, u * 0.498f, v, oak(v, u) * (x % 48 < 3 ? 0.43f : 1.04f));
                break;
            case 6: {
                const auto glass =
                    Vec3(119, 145, 160) * ((x + y) % 42 < 3 || (x + 256 - y) % 42 < 3 ? 0.35f : 1.0f);
                rgb = tile(art.street, 1, 0, u, v, glass) * (1.35f - 0.25f * v);
                break;
            }
            case 7: // Recessed counter back, with dark rails and pale infill.
                rgb = (std::min(u, 1 - u) < 0.09f || std::min(v, 1 - v) < 0.09f)
                          ? oak(v, u) * 0.71f
                          : tile(art.street, 1, 1, u, v, Vec3(180, 148, 108) + grain) * 0.76f;
                break;
            case 8:
                rgb = tile(art.detail, 1, 0, u, v, oak(u, v) * (y % 32 < 2 ? 0.5f : 1.0f)) *
                      Vec3(1.21f, 1.16f, 1.07f);
                break;
            case 9:
                rgb = tile(art.quarry, 1, 0, u, v, Vec3(154, 148, 135) + grain) * Vec3(1.12f, 1.14f, 1.15f);
                break;
            case 11:
                rgb = roseGlass(Vec2(u, v) * 2.0f - 1.0f, grain);
                break;
            default:
                rgb = tile(art.street, 1, 1, u, v, Vec3(202, 192, 169) + grain) * Vec3(1.04f, 1.08f, 1.12f);
                break;
            }
            const auto byte = [](float value) { return static_cast<u8>(std::clamp(value, 0.0f, 255.0f)); };
            result.at(x, y) = {byte(rgb.r), byte(rgb.g), byte(rgb.b), 255};
        }
    }
    return result;
}

void addDoorPanels(WorldMesh& mesh, std::span<const DoorPanel> doors) {
    MeshBatch leaves, frames;
    leaves.texture = "#room-door";
    frames.texture = "#room-beam";
    for (const auto& door : doors) {
        if (door.width < 16 || door.height < 32 || glm::length(Vec2(door.outward)) < 0.5f)
            continue;
        const Vec3 up(0, 0, 1), n = glm::normalize(door.outward);
        const auto right = glm::normalize(glm::cross(up, n));
        const Frame frame{door.centre, right, glm::cross(n, right), n};
        const float x = door.width * 0.5f, y = door.height * 0.5f, w = std::min(11.0f, x * 0.15f);
        frame.face(leaves, {-x, y, 2}, {door.width, 0, 0}, {0, -door.height, 0});
        frame.timber(frames, -x - w, y, w, door.height, 9);
        frame.timber(frames, x, y, w, door.height, 9);
        frame.timber(frames, -x - w * 1.45f, y + w, 2 * x + w * 2.9f, w, 12);
        frame.timber(frames, -x - w * 1.55f, y + 1.35f * w, 2 * x + w * 3.1f, w * 0.35f, 15);
        frame.timber(frames, -x, -y + 4, 2 * x, 4, 13);
    }
    for (auto* batch : {&frames, &leaves}) {
        if (batch->indices.empty())
            continue;
        batch->sectors.push_back({.indexCount = static_cast<u32>(batch->indices.size()),
                                  .lineCount = static_cast<u32>(batch->lines.size())});
        mesh.batches.push_back(std::move(*batch));
    }
}
} // namespace mm6r::assets
