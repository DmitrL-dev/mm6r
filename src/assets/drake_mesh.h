#pragma once

#include "mm6r/assets/actor.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace mm6r::assets::drake {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr Vec3 kAcross{0, 1, 0}, kUp{0, 0, 1};
enum Hide { Flank, Scale, Plate, Bib, Horn, Membrane, Cornea, Mouth, Tooth, Pit, Ridge, Tongue };
constexpr std::array<float, 12> kFinish{0.58f, 0.62f, 0.43f, 0.67f, 0.41f, 0.73f,
                                        0.19f, 0.36f, 0.3f,  0.67f, 0.48f, 0.32f};

inline float ease(float from, float to, float t) {
    const float x = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}

inline Vec3 unit(Vec3 v, Vec3 fallback = kUp) {
    const float size = glm::dot(v, v);
    return size > 1e-16f ? v / std::sqrt(size) : fallback;
}

// The dorsal strip spans four cells. The shorter atlas strips belong to
// the limbs and skull. Every part gets its own gutter for texture filtering.
struct Tile {
    int x, y, height;
};
constexpr std::array<Tile, 12> kAtlas{{{0, 0, 4},
                                       {1, 0, 2},
                                       {2, 0, 1},
                                       {3, 0, 1},
                                       {1, 2, 1},
                                       {2, 1, 1},
                                       {3, 1, 1},
                                       {1, 3, 1},
                                       {2, 2, 1},
                                       {3, 2, 1},
                                       {2, 3, 1},
                                       {3, 3, 1}}};
struct Colours {
    Vec3 back, belly, crest, sail;
};
core::Image hide(const Colours& colours, bool feathers = false);

struct Ring {
    Vec3 centre;
    float width, depth;
    Binding skin;
};

struct Mesh {
    Actor& actor;

    u32 size() const { return static_cast<u32>(actor.skin.size()); }

    void vertex(Vec3 point, Hide material, float u, float v, Binding skin) {
        auto& m = actor.surface;
        m.positions.push_back(point * actor.rig.height);
        m.normals.emplace_back(0.f);
        const auto tile = kAtlas[material];
        m.uvs.emplace_back((tile.x + 0.03f + 0.94f * u) / 4,
                           (tile.y + 0.03f + (tile.height - 0.06f) * v) / 4);
        skin.roughness = kFinish[material];
        actor.skin.push_back(skin);
    }

    // A shared grid lets the scales, eye lids and wing spars use the same
    // construction. Derive the normals from the actual displaced skin.
    template <class Sample>
    void patch(int columns, int rows, Sample sample, bool closed = false, bool reverse = false) {
        const auto start = size();
        const auto stride = static_cast<u32>(columns + 1);
        auto& m = actor.surface;
        for (int y = 0; y <= rows; ++y) {
            for (int x = 0; x <= columns; ++x) {
                const auto n = size();
                sample(static_cast<float>(x) / columns, static_cast<float>(y) / rows);
                if (x && y) {
                    const auto a = n - stride - 1, b = n - stride, c = n - 1;
                    if (reverse)
                        m.indices.insert(m.indices.end(), {a, n, b, a, c, n});
                    else
                        m.indices.insert(m.indices.end(), {a, b, n, a, n, c});
                }
            }
        }
        const auto& p = m.positions;
        for (int y = 0; y <= rows; ++y) {
            for (int x = 0; x <= columns; ++x) {
                const auto n = start + y * stride + x;
                const auto left = x ? n - 1 : closed ? n + stride - 2 : n;
                const auto right = x < columns ? n + 1 : closed ? n - stride + 2 : n;
                const auto du = p[right] - p[left];
                const auto dv = p[y < rows ? n + stride : n] - p[y ? n - stride : n];
                const auto normal = unit(glm::cross(du, dv));
                m.normals[n] = reverse ? -normal : normal;
            }
        }
    }

    // Sweep a continuous section along the spine or a limb. Transport the
    // transverse axis through the bends so the ventral plates stay underneath.
    template <class Section>
    void sweep(Hide material, int sides, int rows, Section section, Vec3 across = kAcross, float facet = 0) {
        const auto begin = size();
        auto next = section(0.0f), prev = next;
        const auto first = next;
        Ring ring = next;
        Vec3 width(0), depth(0);
        patch(
            sides, rows,
            [&](float u, float v) {
                if (u == 0) {
                    ring = next;
                    next = section(std::min(1.0f, v + 1.0f / rows));
                    const auto dir = unit(next.centre - prev.centre);
                    depth = unit(glm::cross(dir, across));
                    across = unit(glm::cross(depth, dir), kAcross);
                    width = across * ring.width;
                    depth *= ring.depth;
                    prev = ring;
                }
                const float t = u == 1 ? 0 : 2 * kPi * u;
                const float a = std::sin(t), b = -std::cos(t);
                const float corner = 1 + facet * a * a * b * b;
                const Vec3 p = ring.centre + corner * (width * a + depth * b);
                vertex(p, material, u, v, ring.skin);
            },
            true);
        const auto cap = [&](const Ring& edge, u32 base, float v, Vec3 normal) {
            const auto centre = size();
            vertex(edge.centre, material, 0.5f, v, edge.skin);
            actor.surface.normals[centre] = unit(normal);
            for (int i = 0; i < sides; ++i) {
                const u32 a = base + i, b = base + i + 1;
                actor.surface.indices.insert(actor.surface.indices.end(),
                                             {centre, v == 0 ? b : a, v == 0 ? a : b});
            }
        };
        cap(first, begin, 0, first.centre - section(1.0f / rows).centre);
        cap(ring, begin + rows * (sides + 1), 1, ring.centre - section(1 - 1.0f / rows).centre);
    }

    // Cubic interpolation of the centreline, monotone interpolation of
    // radii and weights. Keep transitions between bone pairs on a shared ring.
    static Ring sample(std::span<const Ring> rings, float t) {
        const auto end = rings.size() - 1;
        const float index = t * static_cast<float>(end);
        const auto i = std::min(static_cast<std::size_t>(index), end - 1);
        const float f = index - static_cast<float>(i);
        const auto& a = rings[i];
        const auto& b = rings[i + 1];
        const auto in = 0.5f * (b.centre - rings[i ? i - 1 : i].centre);
        const auto out = 0.5f * (rings[std::min(i + 2, end)].centre - a.centre);
        const auto point = a.centre + (b.centre - a.centre) * (f * f * (3 - 2 * f)) +
                           (in * (1 - f) - out * f) * (f * (1 - f));
        Binding skin = a.skin;
        if (a.skin.first == b.skin.first && a.skin.second == b.skin.second)
            skin.blend += (b.skin.blend - a.skin.blend) * f;
        else if (a.skin.first == a.skin.second || a.skin.blend == 0 || a.skin.blend == 1) {
            const auto joint = a.skin.blend == 1 ? a.skin.second : a.skin.first;
            skin = b.skin;
            if (b.skin.first == b.skin.second || b.skin.blend == 0)
                skin = {joint, b.skin.first, f};
            else
                skin.blend = (joint == skin.second ? 1 - f : 0) + f * skin.blend;
        } else {
            skin.blend = skin.blend * (1 - f) + (skin.second == b.skin.first ? f : 0);
        }
        return {point, a.width + (b.width - a.width) * f, a.depth + (b.depth - a.depth) * f, skin};
    }

    void loft(Hide material, std::span<const Ring> rings, int sides, int divisions = 2, float facet = 0) {
        sweep(
            material, sides, divisions * (static_cast<int>(rings.size()) - 1),
            [&](float t) { return sample(rings, t); }, kAcross, facet);
    }

    // Keratin grows along a bowed axis. A flattened cross section gives a
    // cutting edge to claws and a sharp keel to dorsal plates.
    void spur(Hide material, Binding skin, Vec3 base, Vec3 end, Vec3 bow, float radius,
              float finish = 0.0004f, float flatten = 1, int sides = 7, int rows = 5) {
        const Vec3 delta = end - base;
        const auto across = std::abs(unit(delta).y) < 0.85f ? kAcross : kUp;
        sweep(
            material, sides, rows,
            [&](float t) {
                const float r = radius + (finish - radius) * t;
                return Ring{base + t * delta + bow * (4 * t * (1 - t)), flatten * r, r, skin};
            },
            across);
    }
};
} // namespace mm6r::assets::drake
