#include "mm6r/assets/sprite_volume.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace mm6r::assets {
namespace {

constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
constexpr float kSpiral = 2.39996323f; // golden angle between shoots

Vec3 radial(float angle) {
    return {std::cos(angle), std::sin(angle), 0};
}

constexpr Vec3 kUp(0, 0, 1);

// A small colour ramp per material. The mesh bends it from the underside
// of a leaf to its tip; daylight and the moving shadows come on top.
enum Material { Bark, Foliage, Leaf, Petal, Pollen, Count };

core::Rgba8 rgb(Vec3 colour) {
    const auto byte = [](float c) { return static_cast<u8>(std::clamp(c, 0.0f, 255.0f)); };
    return {byte(colour.r), byte(colour.g), byte(colour.b), 255};
}

struct PlantMesh {
    ModelPart mesh;
    u32 seed;
    bool distant = false;

    float random() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    }

    // An original leaf spray cutout for the bent surfaces of the tree.
    void leafPattern(Vec3 green) {
        const int side = static_cast<int>(mesh.picture.height());
        const auto stamp = [&](Vec2 from, Vec2 to, float width, Vec3 tint) {
            const auto axis = to - from;
            const auto along = glm::normalize(axis);
            const Vec2 across(-along.y, along.x);
            const float length = glm::length(axis);
            const int reach = static_cast<int>(std::ceil(width + length));
            const int x0 = static_cast<int>(from.x), y0 = static_cast<int>(from.y);
            for (int y = std::max(0, y0 - reach); y < std::min(side, y0 + reach + 1); ++y) {
                for (int x = std::max(0, x0 - reach); x < std::min(side, x0 + reach + 1); ++x) {
                    const Vec2 delta = Vec2(x, y) - from;
                    const float t = glm::dot(delta, along) / length;
                    if (t <= 0 || t >= 1)
                        continue;
                    const float rib = glm::dot(delta, across) / width;
                    if (std::abs(rib) < 4 * t * (1 - t)) {
                        const float light =
                            0.75f + 0.34f * t + 0.18f * rib + (std::abs(rib) < 0.1f ? 0.18f : 0);
                        mesh.picture.at(static_cast<u32>(side + x), static_cast<u32>(y)) = rgb(tint * light);
                    }
                }
            }
        };
        const float scale = static_cast<float>(side);
        const Vec3 twig(77, 69, 38);
        stamp(Vec2(0.5f, 0.0f) * scale, Vec2(0.5f, 0.93f) * scale, 1.6f, twig);
        for (int i = 0; i < 14; ++i) {
            const float f = static_cast<float>(i) / 14;
            const float sign = i % 2 == 0 ? -1.0f : 1.0f;
            const Vec2 from = Vec2(0.5f, 0.038f + 0.76f * f) * scale;
            const Vec2 to = from + Vec2(sign * (0.33f - 0.19f * f * f), 0.16f) * scale;
            stamp(from, to, 1.3f, twig);
            for (int j = 0; j < 16; ++j) {
                const float u = static_cast<float>(j) / 16;
                const auto root = from + (to - from) * u;
                const auto direction = glm::normalize(Vec2(sign * (0.35f + u), j % 2 ? 1.0f : -0.51f));
                const float size = 7 + random() * 7;
                const Vec3 tint = green * (0.54f + random() * 0.86f + f * 0.38f);
                stamp(root, root + direction * size, 0.39f * size, tint);
            }
        }
    }

    void palette(Vec3 leaves, Vec3 petals) {
        constexpr u32 kSide = 128;
        mesh.picture = core::Image(kSide * Count, kSide);
        for (u32 y = 0; y < kSide; ++y) {
            const float v = static_cast<float>(y) / kSide;
            for (u32 x = 0; x < kSide; ++x) {
                const float u = static_cast<float>(x) / kSide;
                const float grain = random() - 0.5f;
                const float vein = std::abs(2 * u - 1);
                const float groove =
                    std::sin(u * 94 + std::sin(v * 9 + u * 21) * 1.32f + std::sin(13 * v) * 0.72f);
                const float flake = std::sin(x * 0.7f + y * 0.23f) * std::sin(y * 1.02f - x * 0.33f);
                mesh.picture.at(x + kSide * Bark, y) = rgb(
                    Vec3(94, 73, 52) * (0.86f + 0.25f * groove + 0.52f * grain + 0.22f * flake + v * 0.17f));
                mesh.picture.at(x + kSide * Leaf, y) =
                    rgb(leaves * (0.8f + v * 0.72f - 0.23f * vein + grain * 0.16f));
                mesh.picture.at(x + kSide * Petal, y) =
                    rgb(petals * (0.67f + v * 0.55f) + Vec3(26, 14, 8) * vein);
                mesh.picture.at(x + kSide * Pollen, y) = rgb(Vec3(255, 178, 43) * (0.8f + v * 0.4f));
            }
        }
    }

    u32 vertex(Vec3 p, Vec3 n, Material mat, float u, float v) {
        mesh.positions.push_back(p);
        mesh.normals.push_back(glm::normalize(n));
        mesh.uvs.emplace_back((static_cast<float>(mat) + 0.04f + 0.92f * u) / static_cast<float>(Count),
                              0.04f + 0.92f * v);
        return static_cast<u32>(mesh.positions.size() - 1);
    }

    void quad(u32 a, u32 b, u32 c, u32 d) { mesh.indices.insert(mesh.indices.end(), {a, b, c, a, c, d}); }

    void branch(Vec3 from, Vec3 to, float r0, float r1, Material mat = Bark, int sides = 7) {
        const auto axis = glm::normalize(to - from);
        const auto x = glm::normalize(glm::cross(axis, std::abs(axis.z) < 0.95f ? kUp : Vec3(1, 0, 0)));
        const auto y = glm::cross(axis, x);
        for (int i = 0; i <= sides; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(sides);
            const Vec3 n = x * std::cos(u * kTurn) + y * std::sin(u * kTurn);
            const auto id = vertex(from + n * r0, n, mat, u, 0);
            vertex(to + n * r1, n, mat, u, 1);
            if (i) {
                quad(id - 2, id, id + 1, id - 1);
            }
        }
    }

    // Two bent halves sharing a raised midrib.
    void blade(Vec3 at, Vec3 out, float width, Material mat) {
        const Vec3 across = glm::normalize(glm::cross(kUp, out));
        const Vec3 normal = glm::normalize(glm::cross(out, across));
        const Vec3 middle = at + out * 0.56f + normal * (width * 0.32f);
        const auto a = vertex(at, normal, mat, 0.5f, 0);
        const auto b = vertex(middle - across * width, normal - across * 0.45f, mat, 0, 0.55f);
        const auto c = vertex(at + out, normal, mat, 0.5f, 1);
        const auto d = vertex(middle + across * width, normal + across * 0.45f, mat, 1, 0.55f);
        const auto m = vertex(middle + normal * (width * 0.38f), normal, mat, 0.5f, 0.55f);
        mesh.indices.insert(mesh.indices.end(), {a, b, m, b, c, m, c, d, m, d, a, m});
    }

    // A tapered spray with a folded midrib, angled to catch light from
    // above. Small cutouts between its leaves also let the sunlight through.
    void spray(Vec3 base, Vec3 reach, float width, float twist) {
        const auto axial = glm::normalize(reach);
        const auto side = glm::normalize(glm::cross(kUp, axial));
        const auto tangent = side * std::cos(twist) + glm::cross(axial, side) * std::sin(twist);
        const auto n = glm::normalize(glm::cross(axial, tangent) + kUp * 0.72f);
        if (distant) {
            const auto a = vertex(base - tangent * width * 0.7f, n, Foliage, 0, 0);
            const auto b = vertex(base + tangent * width * 0.7f, n, Foliage, 1, 0);
            const auto c = vertex(base + reach + tangent * width, n, Foliage, 1, 1);
            const auto d = vertex(base + reach - tangent * width, n, Foliage, 0, 1);
            const auto m = vertex(base + reach * 0.5f + kUp * width * 0.41f, n, Foliage, 0.5f, 0.5f);
            mesh.indices.insert(mesh.indices.end(), {a, b, m, b, c, m, c, d, m, d, a, m});
            return;
        }
        for (int ring = 0; ring <= 2; ++ring) {
            const float t = 0.5f * ring;
            const Vec3 centre = base + reach * t + kUp * (width * 0.41f * std::sin(t * 3.14159265f));
            for (int j = -1; j <= 1; ++j) {
                const float w = static_cast<float>(j);
                const Vec3 at =
                    centre + tangent * width * w * (0.69f + 0.38f * t) - kUp * width * (0.29f * w * w);
                const auto id =
                    vertex(at, n + tangent * (0.46f * w) + axial * (t * 0.5f), Foliage, (w + 1) * 0.5f, t);
                if (ring && j > -1) {
                    quad(id - 4, id - 3, id, id - 1);
                }
            }
        }
    }

    void crown(Vec3 centre, Vec3 radius) {
        const float offset = random() * kTurn;
        for (int i = 0; i < 19; ++i) {
            const float fraction = static_cast<float>(i) / 19;
            const float rise = -0.63f + 1.62f * fraction;
            const float angle = offset + i * kSpiral;
            const auto dir = radial(angle);
            const auto shoot =
                (dir * std::sqrt(1 - rise * rise) + kUp * rise) * radius * (0.79f + 0.49f * random());
            const auto elbow = centre + shoot * 0.39f;
            const float spread = radius.x * (0.32f + random() * 0.22f);
            if (!distant && i % 3 == 0) {
                branch(centre, elbow, 0.034f * radius.x, 0.015f * radius.x, Bark, 4);
            }
            // Consume the same sequence at both distances, including
            // omitted shoots, so the larger branches keep their shape.
            const auto twist = (random() - 0.5f) * 2.55f;
            const float size = radius.x * (0.12f + 0.18f * random());
            const float tilt = random() - 0.44f;
            if (distant) {
                if (i % 3 == 0)
                    spray(centre, shoot * 1.12f, spread * 1.38f, twist);
            } else {
                spray(centre + shoot * 0.12f, shoot, spread, twist);
                blade(centre + shoot * 0.89f, (dir + kUp * tilt) * size, size * 0.48f, Leaf);
            }
        }
    }

    // Rings follow a crooked centre line. A flared base melts into curved
    // roots and the crown forks at uneven heights along the upper trunk.
    void tree(float w, float h, bool narrow) {
        const float r = w * (narrow ? 0.063f : 0.040f);
        const float lean = (random() - 0.5f) * w * 0.22f;
        const float twist = random() * kTurn;
        const auto trunk = [&](float t) {
            return Vec3(lean * t + w * 0.027f * std::sin(9 * t), 0.03f * w * std::sin(6 * t), t * h);
        };
        constexpr int kSides = 17;
        constexpr std::array<float, 9> kRings{0, 0.035f, 0.13f, 0.235f, 0.34f, 0.46f, 0.58f, 0.70f, 0.83f};
        for (const auto t : kRings) {
            for (int i = 0; i <= kSides; ++i) {
                const float u = static_cast<float>(i) / kSides;
                const float angle = u * kTurn + twist + t * 0.54f;
                const float flute = 0.52f + 0.48f * std::cos(7 * angle);
                const float swell = std::exp(-22 * t) * flute;
                const float radius = r * (1.06f - t + 0.17f * flute + 1.32f * swell);
                const auto dir = radial(angle);
                const auto id =
                    vertex(trunk(t) + dir * radius, dir + kUp * (swell * 0.51f), Bark, u, t / 0.83f);
                if (i && t > 0) {
                    quad(id - kSides - 2, id - kSides - 1, id, id - 1);
                }
            }
        }
        for (int i = 0; i < 7; ++i) {
            const auto dir = radial(i * kTurn / 7 + twist);
            const auto reach = r * (2.1f + 1.65f * random());
            const auto bend = dir * r * 1.54f + kUp * r * 0.47f;
            branch(trunk(0.10f), bend, r * 0.57f, r * 0.40f, Bark, 6);
            branch(bend, dir * reach + kUp * r * 0.025f, r * 0.40f, r * 0.032f, Bark, 6);
        }
        for (int i = 0; i < 13; ++i) {
            const float t = static_cast<float>(i) / 13;
            const float angle = twist + i * kSpiral + random() * 0.54f;
            const Vec3 dir = radial(angle);
            const auto base = trunk(0.25f + 0.49f * t);
            const float taper = narrow ? 1 - 0.76f * t : 1 - 0.51f * t * t;
            const float reach = w * (0.233f + 0.134f * random()) * taper;
            const auto elbow = base + dir * reach * 0.37f + kUp * h * (0.055f + 0.038f * random());
            const auto tip =
                elbow + dir * reach * 0.59f + kUp * h * (narrow ? 0.02f : 0.049f + 0.095f * random());
            branch(base, elbow, r * 0.50f * taper, r * 0.29f * taper);
            branch(elbow, tip, r * 0.32f * taper, r * 0.068f * taper);
            const float size = w * taper * (0.16f + random() * 0.063f);
            crown(tip, {size, size, h * (narrow ? 0.089f : 0.105f)});
            for (int j : {-1, 1}) {
                const auto fork =
                    elbow + radial(angle + j * 0.85f) * size * 0.90f + kUp * h * (0.043f + random() * 0.102f);
                branch(elbow, fork, r * 0.23f * taper, r * 0.05f * taper, Bark, 5);
                crown(fork, {size * 0.78f, size * 0.78f, h * 0.103f});
            }
        }
        crown(trunk(0.83f), {w * 0.16f, w * 0.16f, h * 0.128f});
    }

    // Fluted columns with rounded shoulders and caps. The arms rise from
    // different heights and turn in different directions about the stem.
    void cactus(float w, float h) {
        const auto column = [&](Vec3 at, float radius, float length) {
            constexpr int kSides = 24;
            const auto cap = std::min(radius, length * 0.4f);
            for (int ring = 0; ring < 6; ++ring) {
                const auto a = std::max(0, ring - 1) * kTurn / 16;
                const float z = ring == 0 ? 0 : length - cap + cap * std::sin(a);
                for (int i = 0; i <= kSides; ++i) {
                    const float u = static_cast<float>(i) / kSides;
                    const auto side = radial(kTurn * u);
                    const auto n = side * std::cos(a) + kUp * std::sin(a);
                    const float fluting = (i % 2 == 0 ? 0.85f : 1.0f) * radius;
                    const auto id =
                        vertex(at + side * std::cos(a) * fluting + kUp * z, n, Leaf, u, z / length);
                    if (i && ring) {
                        quad(id - kSides - 2, id - kSides - 1, id, id - 1);
                    }
                }
            }
        };
        const float r = std::min(w * 0.135f, h * 0.084f);
        column(Vec3(0), r, h);
        for (int i = 0; i < 4; ++i) {
            const auto dir = radial(i * kSpiral);
            const float lift = h * (0.22f + 0.095f * i);
            const Vec3 from = kUp * lift;
            const Vec3 elbow = from + dir * w * (0.27f + 0.1f * random()) + kUp * r;
            branch(from, elbow, 0.68f * r, 0.77f * r, Leaf, 12);
            column(elbow - kUp * r * 0.5f, 0.77f * r, h * (0.22f + 0.13f * random()));
        }
    }

    void flowers(float w, float h) {
        const float size = std::min(w, h);
        for (int i = 0; i < 15; ++i) {
            const float dist = std::sqrt(static_cast<float>(i) / 15);
            const auto side = radial(i * kSpiral);
            const Vec3 root = side * w * 0.28f * dist;
            const Vec3 centre = root + side * w * 0.11f * dist + kUp * h * (0.91f - 0.34f * dist * random());
            branch(root, centre, size * 0.011f, size * 0.007f, Leaf, 5);
            for (int j = 0; j < 6; ++j) {
                const Vec3 dir = radial(kSpiral * (i + j) + random());
                blade(root + (centre - root) * (j * 0.072f),
                      dir * w * 0.18f + kUp * h * (0.14f + 0.23f * random()), size * 0.045f, Leaf);
            }
            for (int j = 0; j < 9; ++j) {
                const Vec3 dir = radial(i + j * kTurn / 9);
                const float lift = 0.04f + 0.048f * random() - 0.07f * glm::dot(side, dir);
                blade(centre, dir * size * 0.124f + kUp * size * lift, size * 0.044f, Petal);
            }
            branch(centre, centre + kUp * size * 0.04f, size * 0.046f, size * 0.001f, Pollen);
        }
    }
};

} // namespace

ModelPart plantVolume(const core::Image& image, Plant kind, u32 variant, bool distant) {
    Vec3 canopy(0), blossom(0);
    int count = 0, bright = 0;
    for (const auto& p : image.pixels()) {
        if (p.a < 128) {
            continue;
        }
        canopy += Vec3(p.r, p.g, p.b);
        ++count;
        if (std::max(p.r, p.b) > 100 && (p.r > p.g || p.b > p.g)) {
            blossom += Vec3(p.r, p.g, p.b);
            ++bright;
        }
    }
    if (!count) {
        return {};
    }
    PlantMesh plant{
        .mesh = {}, .seed = 1u + image.width() * 43u + image.height() + variant * 7927u, .distant = distant};
    const auto width = static_cast<float>(image.width());
    const auto height = static_cast<float>(image.height());
    const Vec3 leaves = canopy / static_cast<float>(count);
    if (kind == Plant::Tree) {
        plant.palette(leaves * 1.22f + Vec3(5, 7, 2), Vec3(0));
        plant.leafPattern(leaves * Vec3(1.69f, 1.42f, 1.16f) + Vec3(14, 13, 2));
        plant.tree(width, height, width < height * 0.55f);
    } else if (kind == Plant::Cactus) {
        plant.palette(leaves + Vec3(7, 12, 3), Vec3(0));
        plant.cactus(width, height);
    } else {
        plant.palette({49, 111, 39}, bright ? blossom / static_cast<float>(bright) : Vec3(249, 210, 102));
        plant.flowers(width, height);
    }
    // Fit the painted height, including the tips. Put the lowest root on the ground.
    float bottom = height, top = 0;
    for (const auto p : plant.mesh.positions) {
        bottom = std::min(bottom, p.z);
        top = std::max(top, p.z);
    }
    for (auto& p : plant.mesh.positions) {
        p.z = (p.z - bottom) * height / (top - bottom);
    }
    return std::move(plant.mesh);
}

} // namespace mm6r::assets
