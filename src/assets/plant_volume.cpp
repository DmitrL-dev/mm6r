#include "mm6r/assets/sprite_volume.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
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

// Measure the envelope separately from its fill. A winter tree can be wide
// through the middle even when only a few branches cross each scan line.
struct TreeProfile {
    std::array<float, 5> width{}; // from the leader down to the roots
    float fill = 0;
    float snow = 0;

    bool bare() const { return fill < 0.70f; }

    float span(float z) const {
        const float row = std::clamp(4.5f - 5 * z, 0.0f, 4.0f);
        const auto i = std::min<std::size_t>(static_cast<std::size_t>(row), 3);
        return std::lerp(width[i], width[i + 1], row - static_cast<float>(i));
    }
};

struct PlantMesh {
    ModelPart mesh;
    u32 seed;
    bool distant = false;

    float random() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    }

    // An original leaf spray cutout for the bent surfaces of the tree.
    void leafPattern(Vec3 green, float snow) {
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
            const float reach = 0.25f + 0.09f * std::sin(i * 2.21f) + 0.06f * std::sin(f * kTurn);
            const Vec2 to = from + Vec2(sign * reach, 0.16f) * scale;
            stamp(from, to, 1.3f, twig);
            for (int j = 0; j < 16; ++j) {
                const float u = static_cast<float>(j) / 16;
                const auto root = from + (to - from) * u;
                const auto direction = glm::normalize(Vec2(sign * (0.35f + u), j % 2 ? 1.0f : -0.51f));
                const float size = 7 + random() * 7;
                const float fleck = random();
                const Vec3 tint = green * (0.53f + fleck * 0.61f + f * 0.51f);
                // Only outer clusters catch snow. The interior stays dark.
                const float frost = snow * std::clamp(3 * f + fleck - 1.55f, 0.0f, 1.0f);
                stamp(root, root + direction * size, 0.37f * size, tint + frost * Vec3(98, 116, 134));
            }
        }
    }

    void palette(Vec3 leaves, Vec3 petals, Vec3 bark = Vec3(94, 73, 52)) {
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
                mesh.picture.at(x + kSide * Bark, y) =
                    rgb(bark * (0.86f + 0.25f * groove + 0.52f * grain + 0.22f * flake + v * 0.17f));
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
        // Blend toward the outside of the clump. Even the four-triangle
        // spray keeps the change in light across the folded midrib.
        const auto n = glm::normalize(glm::cross(axial, tangent) * 0.54f + kUp * 0.86f + axial * 0.49f);
        const auto normal = [&](float w, float t) { return n + tangent * (0.54f * w) + axial * (t * 0.43f); };
        if (distant) {
            // A wider pair of edges fills in for the missing neighbours.
            // Keep the exact midrib position of the full spray.
            const auto edge = base - kUp * width * 0.20f;
            const auto a = vertex(edge - tangent * width * 0.86f, normal(-1, 0), Foliage, 0, 0);
            const auto b = vertex(edge + tangent * width * 0.86f, normal(1, 0), Foliage, 1, 0);
            const auto c = vertex(edge + reach + tangent * width * 1.12f, normal(1, 1), Foliage, 1, 1);
            const auto d = vertex(edge + reach - tangent * width * 1.12f, normal(-1, 1), Foliage, 0, 1);
            const auto m =
                vertex(base + reach * 0.5f + kUp * width * 0.41f, normal(0, 0.5f), Foliage, 0.5f, 0.5f);
            mesh.indices.insert(mesh.indices.end(), {a, b, m, b, c, m, c, d, m, d, a, m});
            return;
        }
        // Spend the four triangles of the old solid tip on a second bend
        // beyond the rib. The cutout and its light now continue to the end.
        for (const float t : {0.0f, 0.5f, 0.75f, 1.0f}) {
            const Vec3 centre = base + reach * t + kUp * (width * 1.64f * t * (1 - t));
            const float span = width * (0.69f + t * (0.55f - 0.32f * t));
            for (int j = -1; j <= 1; ++j) {
                const float w = static_cast<float>(j);
                const Vec3 at = centre + tangent * span * w - kUp * width * (0.29f * w * w);
                const auto id = vertex(at, normal(w, t), Foliage, (w + 1) * 0.5f, t);
                if (t > 0 && j > -1) {
                    quad(id - 4, id - 3, id, id - 1);
                }
            }
        }
    }

    void crown(Vec3 centre, Vec3 radius, Vec3 outward, const TreeProfile& profile) {
        const float offset = random() * kTurn;
        if (profile.bare()) {
            // Open forks have a continuous wooden tip, even at a distance.
            for (int i = 0; i < 3; ++i) {
                const auto dir = radial(offset + i * kTurn / 3);
                const auto bend = centre + (dir * 0.34f + outward * 0.34f + kUp * 0.38f) * radius;
                const auto tip = bend + (dir * 0.37f + kUp * (0.22f + random() * 0.52f)) * radius;
                const float r = radius.x * 0.023f;
                branch(centre, bend, r, r * 0.62f, Bark, 3);
                branch(bend, tip, r * 0.68f, r * 0.10f, Bark, 3);
                if (!distant)
                    branch(bend, bend + (glm::cross(kUp, dir) + kUp) * radius * 0.42f, r * 0.44f, r * 0.06f,
                           Bark, 3);
            }
            return;
        }
        struct Shoot {
            Vec3 reach;
            float width, twist;
        };
        Shoot leader{};
        for (int i = 0; i < 19; ++i) {
            const float fraction = static_cast<float>(i) / 19;
            const float rise = -0.63f + 1.62f * fraction;
            const float angle = offset + i * kSpiral;
            const auto dir = radial(angle);
            const auto shoot = (dir * std::sqrt(1 - rise * rise) + kUp * rise + outward * 0.31f) * radius *
                               (0.74f + 0.55f * random());
            const float spread = radius.x * (0.3f + random() * 0.23f) * profile.fill;
            // Consume the same sequence at both distances, including
            // omitted shoots, so the larger branches keep their shape.
            const auto twist = (random() - 0.5f) * 2.55f;
            const float size = radius.x * (0.12f + 0.18f * random());
            const float tilt = random() - 0.44f;
            const auto reach = shoot + (dir + kUp * tilt) * (size * 0.42f);
            if (distant) {
                // Keep the outermost shoot of the low quartet and of each of seven pairs.
                // The top shoot keeps its own slot, so the two highest can both survive.
                if (i == 0 || (i >= 4 && i % 2 == 0) || glm::dot(reach - leader.reach, outward + kUp) > 0)
                    leader = {reach, spread, twist};
                if (i >= 3 && (i % 2 == 1 || i == 18))
                    spray(centre, leader.reach, leader.width, leader.twist);
                continue;
            }
            spray(centre, reach, spread, twist);
            if (i % 3 == 0)
                branch(centre, centre + reach * 0.5f + kUp * spread * 0.41f, 0.023f * radius.x,
                       0.012f * radius.x, Bark, 4);
        }
    }

    void rootedTrunk(float r, float twist, const auto& trunk) {
        // The ridges of the trunk run right down to the toes of the roots.
        // Both meshes keep each ridge and its two flanks. Only the close
        // mesh adds a sample in the hollow between neighbouring roots.
        std::array<float, 5> roots{};
        for (auto& reach : roots)
            reach = 0.93f + 1.33f * random();
        const float sweep = (random() - 0.5f) * 0.32f;
        const float phase = random() * kTurn;
        const int step = distant ? 3 : 4;
        const int sides = static_cast<int>(roots.size()) * step;
        constexpr std::array<float, 11> kRings{0,     0.012f, 0.035f, 0.075f, 0.13f, 0.235f,
                                               0.34f, 0.46f,  0.58f,  0.70f,  0.83f};
        const auto start = mesh.positions.size();
        for (std::size_t j = 0; j < kRings.size(); j += distant ? 2 : 1) {
            const float t = kRings[j];
            const float flare = std::exp(-32 * t);
            const float collar = std::exp(-12 * t);
            for (int i = 0; i <= sides; ++i) {
                const float u = static_cast<float>(i) / static_cast<float>(sides);
                const int slot = i % sides;
                const int rib = slot % step;
                const float toe = rib == 0 ? roots[static_cast<std::size_t>(slot / step)] : 0.0f;
                const float flank = rib == 1 ? 1.0f : (rib == step - 1 ? -1.0f : 0.0f);
                const float azimuth = i == sides ? 0.0f : kTurn * u;
                const float pulled = azimuth - flank * (distant ? 0.25f : 0.15f) * flare;
                const float angle =
                    twist + pulled + 0.11f * std::sin(2 * pulled + phase) + t * 0.54f + sweep * flare;
                const float radius =
                    r * (1.14f - t + 0.08f * std::cos(5 * azimuth) + 0.24f * collar + toe * flare);
                const auto dir = radial(angle);
                const auto id = vertex(trunk(t) + dir * radius, dir, Bark, u, t / 0.83f);
                if (i && t > 0) {
                    quad(id - sides - 2, id - sides - 1, id, id - 1);
                }
            }
        }
        // Let light wrap around each buttress, including across the UV seam.
        const auto ring = static_cast<std::size_t>(sides);
        const auto stride = ring + 1;
        const auto end = mesh.positions.size();
        for (auto row = start; row < end; row += stride) {
            const auto lower = row == start ? row : row - stride;
            const auto upper = row + stride == end ? row : row + stride;
            for (std::size_t i = 0; i < ring; ++i) {
                const auto previous = row + (i + ring - 1) % ring;
                const auto around = mesh.positions[row + i + 1] - mesh.positions[previous];
                const auto along = mesh.positions[upper + i] - mesh.positions[lower + i];
                mesh.normals[row + i] = glm::normalize(glm::cross(around, along));
            }
            mesh.normals[row + ring] = mesh.normals[row];
        }
    }

    void tree(float w, float h, const TreeProfile& profile) {
        const bool spire = profile.width[0] < profile.width[3] * 0.49f;
        const float r = w * (w < h * 0.55f ? 0.063f : 0.040f);
        const float lean = (random() - 0.5f) * w * 0.22f;
        const float twist = random() * kTurn;
        const auto trunk = [&](float t) {
            return Vec3(lean * t + w * 0.027f * std::sin(9 * t), 0.03f * w * std::sin(6 * t), t * h);
        };
        rootedTrunk(r, twist, trunk);

        // A slim base leaves a clear bole. Lower tiers of a conifer reach
        // out and down, while the forks of a high canopy ascend together.
        const float skirt =
            std::clamp((profile.width[3] - 0.17f) * 1.37f + profile.width[4] * 0.60f, 0.0f, 1.0f);
        const float first = 0.39f - 0.255f * skirt;
        for (int i = 0; i < 13; ++i) {
            const float t = static_cast<float>(i) / 13;
            const float angle = twist + i * kSpiral + random() * 0.54f;
            const Vec3 dir = radial(angle);
            const float z = std::lerp(first, 0.75f, t);
            const auto base = trunk(z);
            const float taper =
                (0.17f + 0.89f * profile.span(z + (spire ? 0.05f : 0.16f))) * (1 - 0.25f * t * t);
            const float reach = w * (0.247f + 0.134f * random()) * taper;
            const float bend = std::sin(2 * angle + twist);
            const auto bow = glm::cross(kUp, dir) * (reach * 0.11f * bend);
            const auto elbow = base + dir * reach * 0.41f + bow + kUp * h * (0.044f + 0.046f * random());
            const float lift = spire ? -0.060f + 0.076f * t : 0.047f + 0.087f * random();
            const auto tip = elbow + dir * reach * 0.59f - bow + kUp * h * lift;
            branch(base, elbow, r * 0.50f * taper, r * 0.29f * taper, Bark, distant ? 5 : 7);
            branch(elbow, tip, r * 0.32f * taper, r * 0.068f * taper, Bark, distant ? 5 : 7);
            const float size = w * taper * (0.14f + random() * 0.058f);
            const float depth = h * (spire ? 0.064f : 0.104f);
            crown(tip, {size, size, depth}, dir, profile);
            // A spreading lower limb leaves before the bend. A narrower
            // fork grows from the other side, further along the leader.
            for (int j : {-1, 1}) {
                const float bud = random() - 0.5f;
                const bool lower = (j > 0) == (bend > 0);
                const auto joint = elbow + ((lower ? base : tip) - elbow) * (0.25f + 0.18f * bud);
                const auto side = radial(angle + j * ((lower ? 1.17f : 0.79f) + 0.34f * bud));
                const auto fork = Vec3(joint.x, joint.y, elbow.z) + side * size * (1.06f + 0.26f * bud) +
                                  kUp * h * (lift + bud * 0.09f);
                branch(joint, fork, r * (lower ? 0.29f : 0.20f) * taper, r * 0.05f * taper, Bark,
                       distant ? 4 : 5);
                crown(fork, {size * 0.74f, size * 0.74f, depth * 0.86f}, side, profile);
            }
        }
        const float top = w * (0.052f + profile.width[0] * 0.18f);
        crown(trunk(0.83f), {top, top, h * 0.128f}, kUp, profile);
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

    // No plant of a bed repeats the next: their stems differ in number, lean
    // and height, and the blossoms in size, from tight buds to wide open ones.
    void flowers(float w, float h) {
        const float size = std::min(w, h);
        const int stems = 10 + static_cast<int>(random() * 6.99f);
        const auto slant = radial(random() * kTurn) * (w * 0.09f);
        const float tuft = 0.25f + 0.08f * random();
        for (int i = 0; i < stems; ++i) {
            const float dist = std::sqrt(static_cast<float>(i) / static_cast<float>(stems));
            const auto side = radial(i * kSpiral + 0.9f * random());
            const Vec3 root = side * w * tuft * dist;
            const float tall = 0.95f - 0.20f * dist - 0.36f * random();
            const Vec3 centre = root + side * w * (0.16f * dist * random()) + slant * tall + kUp * h * tall;
            branch(root, centre, size * 0.011f, size * 0.007f, Leaf, 5);
            const int leaves = 5 + i % 3;
            for (int j = 0; j < leaves; ++j) {
                const Vec3 dir = radial(kSpiral * (i + j) + random());
                // One draw a line: the order within one call is the compiler's.
                const float length = w * (0.13f + 0.08f * random());
                const float rise = h * (0.10f + 0.25f * random());
                const float width = size * (0.034f + 0.018f * random());
                blade(root + (centre - root) * (j * 0.072f), dir * length + kUp * rise, width, Leaf);
            }
            const float age = random();
            const float open = glm::smoothstep(0.12f, 0.42f, age);
            const float bloom = size * (0.70f + 0.42f * random()) * (0.62f + 0.38f * open);
            for (int j = 0; j < 9; ++j) {
                const Vec3 dir = radial(i + j * kTurn / 9);
                const float lift = 0.04f + 0.048f * random() - 0.07f * glm::dot(side, dir);
                blade(centre,
                      dir * bloom * (0.045f + 0.088f * open) + kUp * bloom * (lift + 0.10f * (1 - open)),
                      bloom * (0.030f + 0.016f * open), Petal);
            }
            branch(centre, centre + kUp * bloom * 0.04f, bloom * 0.046f, bloom * 0.001f, Pollen);
        }
    }
};

} // namespace

ModelPart plantVolume(const core::Image& image, Plant kind, u32 variant, bool distant) {
    Vec3 canopy(0), blossom(0);
    int count = 0, bright = 0;
    TreeProfile profile;
    for (u32 y = 0; y < image.height(); ++y) {
        u32 first = image.width(), end = 0;
        for (u32 x = 0; x < image.width(); ++x) {
            const auto p = image.at(x, y);
            if (p.a < 128)
                continue;
            canopy += Vec3(p.r, p.g, p.b);
            ++count;
            if (kind == Plant::Tree) {
                first = std::min(first, x);
                end = x + 1;
                if (std::min({p.r, p.g, p.b}) > 160)
                    profile.snow += 1;
            } else if (std::max(p.r, p.b) > 100 && (p.r > p.g || p.b > p.g)) {
                blossom += Vec3(p.r, p.g, p.b);
                ++bright;
            }
        }
        if (end > first) {
            const auto span = static_cast<float>(end - first);
            profile.width[5 * y / image.height()] += span;
            profile.fill += span;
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
        for (float& span : profile.width)
            span = std::min(1.0f, span * 5 / (width * height));
        profile.fill = static_cast<float>(count) / profile.fill;
        profile.snow = std::clamp((profile.snow / static_cast<float>(count) - 0.02f) * 9, 0.0f, 1.0f);
        if (profile.bare()) {
            plant.palette(Vec3(0), Vec3(0), leaves + Vec3(20, 12, 8) + profile.snow * Vec3(19, 26, 35));
        } else {
            plant.palette(leaves * 1.22f + Vec3(5, 7, 2) + profile.snow * Vec3(50, 56, 64), Vec3(0));
            plant.leafPattern(leaves * Vec3(1.25f, 1.17f, 1.09f) + Vec3(10, 9, 6), profile.snow);
        }
        plant.tree(width, height, profile);
    } else if (kind == Plant::Cactus) {
        plant.palette(leaves + Vec3(7, 12, 3), Vec3(0));
        plant.cactus(width, height);
    } else {
        // The painted colour, then a pale, a deep and a warmer strain of it.
        constexpr std::array<Vec3, 4> kStrains{{
            {1.00f, 1.00f, 1.00f},
            {1.10f, 1.24f, 1.17f},
            {0.89f, 0.71f, 0.93f},
            {1.05f, 0.92f, 0.74f},
        }};
        const auto petals = bright ? blossom / static_cast<float>(bright) : Vec3(249, 210, 102);
        plant.palette({49, 111, 39}, petals * kStrains[variant % kStrains.size()]);
        plant.flowers(width, height);
    }
    // Fit the painted height, including the tips. Put the lowest root on the ground.
    float bottom = height, top = 0;
    for (const auto p : plant.mesh.positions) {
        bottom = std::min(bottom, p.z);
        top = std::max(top, p.z);
    }
    const float scale = height / (top - bottom);
    for (std::size_t i = 0; i < plant.mesh.positions.size(); ++i) {
        auto& p = plant.mesh.positions[i];
        p.z = (p.z - bottom) * scale;
        if (kind == Plant::Tree) {
            auto& n = plant.mesh.normals[i];
            n = glm::normalize(Vec3(n.x, n.y, n.z / scale));
        }
    }
    return std::move(plant.mesh);
}

} // namespace mm6r::assets
