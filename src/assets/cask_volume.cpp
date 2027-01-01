#include "mm6r/assets/sprite_volume.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace mm6r::assets {
namespace {

constexpr Vec3 kUp(0, 0, 1);
constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
constexpr int kStaves = 16;
enum Surface { Oak, Iron, Lid, Count };

// The boards on the end run across the entire head. The sides use
// different strips of the same grain to avoid repeating each stave.
core::Image materials(Vec3 oak) {
    constexpr u32 kSide = 192;
    core::Image picture(Count * kSide, kSide);
    const auto colour = [](Vec3 c) {
        const auto byte = [](float n) { return static_cast<u8>(std::clamp(n, 0.0f, 255.0f)); };
        return core::Rgba8{byte(c.x), byte(c.y), byte(c.z), 255};
    };
    u32 seed = 731;
    for (u32 y = 0; y < kSide; ++y) {
        for (u32 x = 0; x < kSide; ++x) {
            seed = seed * 1664525u + 1013904223u;
            const float noise = static_cast<float>(seed >> 8) / 16777216.0f - 0.5f;
            const float u = static_cast<float>(x) / kSide, v = static_cast<float>(y) / kSide;
            const float wave = u * 47 + std::sin(10 * v + u * 12) + 1.11f * std::sin(17 * v + u * 20);
            const float fibre =
                0.12f * std::sin(wave) + 0.076f * std::sin(4 * wave) + 0.065f * std::sin(7 * wave);
            const Vec3 wood = oak * (1.0f + fibre + 0.21f * noise + 0.12f * std::sin(17 * v + u * 6));
            const float stripe = std::abs(u * 5 - std::round(u * 5));
            const float seam = std::clamp(0.31f + stripe * 17, 0.31f, 1.0f);
            picture.at(x + kSide * Lid, y) =
                colour(wood * (seam * (1.1f + 0.08f * std::sin(std::floor(u * 5) * 13))));
            const float edge = std::min(u, 1 - u);
            picture.at(x + kSide * Oak, y) = colour(wood * std::clamp(0.08f + edge * 16, 0.24f, 1.0f));
            const float shine =
                0.72f + 0.32f * noise + 0.32f * std::sin(v * 3) + 0.12f * std::cos(16 * u + v);
            picture.at(x + kSide * Iron, y) = colour(Vec3(177, 173, 166) * (shine * (v < 0.1f   ? 0.53f
                                                                                     : v > 0.9f ? 1.38f
                                                                                                : 1.0f)));
        }
    }
    return picture;
}

struct Cask {
    ModelPart mesh;
    float radius;
    float height;

    float width(float t) const {
        const float end = 2 * t - 1;
        return radius * (1 - 0.17f * end * end);
    }

    u32 vertex(Vec3 p, Vec3 normal, Surface surface, float u, float v) {
        mesh.positions.push_back(p);
        mesh.normals.push_back(glm::normalize(normal));
        mesh.uvs.emplace_back((static_cast<float>(surface) + 0.015f + 0.97f * u) / static_cast<float>(Count),
                              0.015f + 0.97f * v);
        return static_cast<u32>(mesh.positions.size() - 1);
    }

    void quad(u32 a, u32 b, u32 c, u32 d) { mesh.indices.insert(mesh.indices.end(), {a, b, c, a, c, d}); }

    // Sweep a bevelled section. The z tilt of the face follows the
    // derivative of the stave profile, including on tilted hoops.
    struct Ring {
        float t, offset, tilt, v;
    };
    void strip(Surface material, std::span<const Ring> rings) {
        const bool wood = material == Oak;
        const int parts = wood ? 3 : 4;
        for (int i = 0; i < kStaves; ++i) {
            for (int j = 0; j <= parts; ++j) {
                const float f =
                    wood ? std::array{0.0f, 0.09f, 0.91f, 1.0f}[j] : static_cast<float>(j) / parts;
                const float a = kTurn * (static_cast<float>(i) + f) / kStaves;
                const Vec3 radial(std::cos(a), std::sin(a), 0);
                const Vec3 tangent(-radial.y, radial.x, 0);
                const float bevel = wood ? (j == 0 ? -1.0f : j == parts ? 1.0f : 0.0f) : 0.0f;
                const float shift = static_cast<float>((7 * i) % 11) * 0.015f;
                const u32 n = static_cast<u32>(rings.size());
                for (u32 l = 0; l < n; ++l) {
                    const auto [t, offset, tilt, v] = rings[l];
                    const float r = width(t) + radius * (offset - 0.022f * std::abs(bevel));
                    const float dz = tilt + 0.68f * (2 * t - 1) * radius / height;
                    const auto k =
                        vertex(radial * r + kUp * (t * height), radial + kUp * dz + tangent * bevel, material,
                               f, wood ? 0.84f * v + shift : v);
                    if (j > 0 && l > 0)
                        quad(k - n - 1, k - 1, k, k - n);
                }
            }
        }
    }

    void end(bool top) {
        const float t = top ? 1.0f : 0.0f;
        const Vec3 normal = top ? kUp : -kUp;
        const Vec3 centre = kUp * (height * t) - normal * (0.032f * height);
        const auto hub = vertex(centre, normal, Lid, 0.5f, 0.5f);
        constexpr int kSides = kStaves * 3;
        for (int j = 0; j <= kSides; ++j) {
            const float phase = static_cast<float>(j / 3) + std::array{0.0f, 0.09f, 0.91f}[j % 3];
            const float a = kTurn * phase / kStaves * normal.z;
            const Vec3 radial(std::cos(a), std::sin(a), 0);
            const Vec3 lip = kUp * (height * t) + radial * (width(t) - (j % 3 == 0 ? 0.022f * radius : 0));
            const Vec3 inner = kUp * (height * t) + radial * (width(t) - 0.076f * radius);
            const Vec3 rim = centre + radial * (width(t) - 0.076f * radius);
            const auto k = vertex(rim, normal, Lid, 0.5f + 0.49f * radial.x, 0.5f + 0.49f * radial.y);
            vertex(rim, -radial, Oak, 0, 0);
            vertex(inner, -radial, Oak, 0.29f, 0.45f);
            vertex(inner, normal, Oak, 0.35f, 0.67f);
            vertex(lip, normal, Oak, 0.71f, 0.81f);
            if (j > 0) {
                mesh.indices.insert(mesh.indices.end(), {hub, k - 5, k});
                quad(k - 4, k - 3, k + 2, k + 1);
                quad(k - 2, k - 1, k + 4, k + 3);
            }
        }
    }

    void hoop(float t) {
        const std::array bands{Ring{t - 0.031f, -0.009f, -3, 0}, Ring{t - 0.024f, 0.035f, -0.3f, 0.12f},
                               Ring{t + 0.024f, 0.035f, 0.3f, 0.88f}, Ring{t + 0.031f, -0.009f, 3, 1}};
        strip(Iron, bands);
        for (int i = 0; i < kStaves; ++i) {
            const float a = kTurn * (static_cast<float>(i) + 0.5f) / kStaves;
            const Vec3 radial(std::cos(a), std::sin(a), 0);
            const Vec3 tangent(-radial.y, radial.x, 0);
            const Vec3 root = radial * (width(t) + radius * 0.031f) + kUp * (t * height);
            const u32 cap = vertex(root + radial * (0.034f * radius), radial, Iron, 0.5f, 0.96f);
            for (int j = 0; j <= 8; ++j) {
                const float angle = kTurn * static_cast<float>(j) / 8;
                const Vec3 edge = tangent * std::cos(angle) + kUp * std::sin(angle);
                const auto k = vertex(root + edge * std::min(0.043f * radius, 0.021f * height), edge + radial,
                                      Iron, 0.5f, 0.02f);
                if (j)
                    mesh.indices.insert(mesh.indices.end(), {cap, k - 1, k});
            }
        }
    }
};
} // namespace

ModelPart caskVolume(const core::Image& image) {
    Vec3 tint(0);
    std::size_t count = 0;
    for (const auto p : image.pixels()) {
        if (p.a >= 128) {
            tint += Vec3(p.r, p.g, p.b);
            ++count;
        }
    }
    if (!count)
        return {};
    Cask cask{{}, static_cast<float>(image.width()) * 0.47f, static_cast<float>(image.height())};
    cask.mesh.picture = materials(Vec3(114, 65, 28) + tint * (0.49f / static_cast<float>(count)));
    std::array<Cask::Ring, 11> rings{};
    for (std::size_t i = 0; i < rings.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rings.size() - 1);
        rings[i] = {t, 0, 0, t};
    }
    cask.strip(Oak, rings);
    cask.end(false);
    cask.end(true);
    for (float t : {0.115f, 0.5f, 0.885f})
        cask.hoop(t);
    return std::move(cask.mesh);
}
} // namespace mm6r::assets
