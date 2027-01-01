#pragma once

#include "mm6r/assets/actor.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <span>

namespace mm6r::assets::sculpt {
// Sweep coordinates are thousandths of standing height, with local X forward.
constexpr float pi = std::numbers::pi_v<float>;
constexpr float turn = 2 * pi;
inline float sq(float a) {
    return a * a;
}
inline float ease(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
inline float noise(int x, int y) {
    u32 seed = 73856093u * static_cast<u32>(x) ^ 19349663u * static_cast<u32>(y);
    seed = (seed ^ (seed >> 13)) * 2246822519u;
    return static_cast<float>((seed ^ (seed >> 16)) & 65535u) / 65535.0f;
}

struct Vertex {
    Vec3 position;
    float blend = 0;
    Joint first = JointCount, second = JointCount;
};

inline Vec3 unit(Vec3 p, Vec3 fallback) {
    const float length = glm::dot(p, p);
    return length > 1e-12f ? p / std::sqrt(length) : fallback;
}

// Sixteen atlas tiles with matching roughness and metalness.
struct Sculpt {
    Actor& actor;
    std::array<Vec2, 16> finish;

    Vec3 pivot(Joint j) const { return actor.rig.pivots[j] * (1000 / actor.rig.height); }

    // Keep texture seams split and normals continuous across closed sections.
    template <class Shape>
    void surface(Joint joint, int dye, int sides, int rows, Shape shape, bool wrap = true,
                 Joint second = JointCount) {
        auto& m = actor.surface;
        const auto first = static_cast<u32>(m.positions.size());
        const auto stride = static_cast<u32>(sides + 1);
        const float scale = actor.rig.height / 1000;
        const auto material = finish[dye];
        const auto anchor = second == JointCount ? joint : second;
        const auto origin = Vec2(dye % 4, dye / 4);
        for (int j = 0; j <= rows; ++j) {
            const float v = static_cast<float>(j) / rows;
            for (int i = 0; i <= sides; ++i) {
                const float u = static_cast<float>(i) / sides;
                const auto point = shape(u, v, j);
                const auto k = static_cast<u32>(m.positions.size());
                m.positions.push_back(point.position * scale);
                m.normals.emplace_back(0.f);
                m.uvs.push_back((origin + Vec2(0.034f) + Vec2(u, v) * 0.932f) * 0.25f);
                actor.skin.push_back({point.first == JointCount ? joint : point.first,
                                      point.second == JointCount ? anchor : point.second, point.blend,
                                      material.x, material.y});
                if (i && j)
                    m.indices.insert(m.indices.end(),
                                     {k - stride - 1, k - stride, k, k - stride - 1, k, k - 1});
            }
        }
        for (int j = 0; j <= rows; ++j) {
            for (int i = 0; i <= sides; ++i) {
                const auto k = first + j * stride + i;
                const auto left = i ? k - 1 : wrap ? k + sides - 1 : k;
                const auto right = i < sides ? k + 1 : wrap ? k - sides + 1 : k;
                const auto a = m.positions[right] - m.positions[left];
                const auto b = m.positions[j < rows ? k + stride : k] - m.positions[j ? k - stride : k];
                m.normals[k] = unit(glm::cross(a, b), Vec3(0, 0, j ? 1 : -1));
            }
        }
    }

    void oval(Joint joint, int dye, Vec3 c, Vec3 r, int sides = 12) {
        surface(joint, dye, sides, sides / 2 + 1, [&](float u, float v, int) {
            const float a = u * turn, b = (v - 0.5f) * (pi - 0.008f);
            return Vertex{c + r * Vec3(std::cos(a) * std::cos(b), std::sin(a) * std::cos(b), std::sin(b))};
        });
    }

    // A swept section keeps its frame through turns. Its fourth coordinate
    // is the local radius. Thin sections make flat tendons and straps.
    void path(Joint joint, int dye, std::span<const Vec4> line, int sides = 8, float flat = 1,
              Joint anchor = JointCount) {
        Vec3 normal(0), binormal(0);
        surface(
            joint, dye, sides, static_cast<int>(line.size()) - 1,
            [&](float u, float v, int row) {
                if (u == 0) {
                    const auto k = static_cast<std::size_t>(row);
                    const auto tangent =
                        unit(Vec3(line[std::min(k + 1, line.size() - 1)] - line[k ? k - 1 : k]), {0, 0, 1});
                    const Vec3 axis = std::abs(tangent.x) < 0.90f ? Vec3(1, 0, 0) : Vec3(0, 0, 1);
                    const auto cross = unit(glm::cross(tangent, axis), {0, 1, 0});
                    binormal = unit(glm::cross(tangent, normal), cross);
                    normal = glm::cross(binormal, tangent);
                }
                const auto p = line[row];
                return Vertex{Vec3(p) +
                                  p.w * (flat * std::cos(turn * u) * normal + std::sin(turn * u) * binormal),
                              anchor == JointCount ? 0.0f : ease(.24f, .93f, v)};
            },
            true, anchor);
    }
    void tube(Joint joint, int dye, std::initializer_list<Vec4> p, int sides = 8, float flat = 1,
              Joint anchor = JointCount) {
        path(joint, dye, std::span<const Vec4>(p.begin(), p.size()), sides, flat, anchor);
    }

    // Sections contain height, depth and width radii, then forward offset.
    void loft(Joint joint, int dye, std::initializer_list<Vec4> rings, int sides = 24, Vec3 offset = {}) {
        surface(joint, dye, sides, static_cast<int>(rings.size()) - 1, [&](float u, float, int row) {
            const auto s = rings.begin()[row];
            return Vertex{offset + Vec3(s.w + s.y * std::cos(turn * u), s.z * std::sin(turn * u), s.x)};
        });
    }
};
} // namespace mm6r::assets::sculpt
