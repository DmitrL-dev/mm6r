#include "mm6r/assets/actor.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>

namespace mm6r::assets {
namespace {
constexpr float kTurn = 2 * std::numbers::pi_v<float>;
constexpr Vec3 kUp(0, 0, 1);
constexpr Joint kSkull = static_cast<Joint>(17), kJaw = static_cast<Joint>(18),
                kTongue = static_cast<Joint>(19);
static_assert(JointCount == 20);
enum Patch : u32 { Crown, Chin, Gum, Fang, Eye, Onyx, Tongue, Glint };

float ease(float a, float b, float x) {
    const auto t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// The head shields and the smaller scales of the long body have separate
// unwraps. The ventral seam follows the centre of each belly scute.
constexpr float atlasHeight = 1280;
constexpr float trunkStart = 260, trunkLength = atlasHeight - trunkStart - 5;

core::Image scales(u32 variant) {
    constexpr std::array<Vec3, 3> hides{Vec3(98, 80, 52), Vec3(47, 53, 56), Vec3(129, 66, 40)};
    constexpr std::array<Vec3, 3> flecks{Vec3(160, 130, 81), Vec3(111, 105, 88), Vec3(191, 125, 76)};
    const auto hide = hides[variant], tan = flecks[variant];
    const auto belly = Vec3(203, 181, 144) * 0.67f + tan * 0.33f;
    const Vec3 dark(18, 14, 13);
    const std::array<Vec3, 8> trim{hide,
                                   belly,
                                   Vec3(31, 12, 16),
                                   Vec3(225, 204, 164),
                                   Vec3(76, 47, 24),
                                   dark,
                                   Vec3(85, 23, 34),
                                   Vec3(225, 224, 216)};
    core::Image pic(512, static_cast<u32>(atlasHeight));
    const auto byte = [](float c) { return static_cast<u8>(std::clamp(std::round(c), 0.0f, 255.0f)); };
    u32 seed = variant + 17;
    for (u32 y = 0; y < pic.height(); ++y) {
        const float v = std::clamp((y - trunkStart) / trunkLength, 0.0f, 1.0f);
        const float hood = ease(0.783f, 0.91f, v) * (1 - ease(0.94f, 1, v));
        for (u32 x = 0; x < pic.width(); ++x) {
            seed = 1664525u * seed + 1013904223u;
            const float grain = static_cast<float>(seed >> 8) / 16777216 - 0.5f;
            const float u = std::clamp((x - 4.0f) / 503, 0.0f, 1.0f);
            Vec3 c(0);
            if (y < 64) {
                c = trim[x / 64] * (0.95f + 0.12f * grain);
                if (x / 64 == Eye) {
                    const float iris = ease(0.19f, 0.27f, y / 64.0f) * (1 - ease(0.45f, 0.54f, y / 64.0f));
                    c = Vec3(8, 7, 7) + c * iris * (0.68f + 0.19f * std::cos(1.65f * x));
                }
            } else if (y < 256) {
                const float along = (y - 68.0f) / 183;
                const float edge = std::min(u, 1 - u);
                const float row = along * 9 + 0.85f * std::sin(kTurn * edge) + 0.16f * std::sin(22 * edge);
                const float col = edge * 16 + 0.4f * std::floor(row) + 0.18f * std::sin(14 * along);
                const float sx = std::abs(col - std::floor(col) - 0.5f);
                const float sy = std::abs(row - std::floor(row) - 0.5f);
                const float seam = ease(0.44f, 0.51f, std::max(sx, sy) + 0.22f * sx * sy);
                const float lip = 1 - ease(0.035f, 0.104f, edge + 0.009f * grain);
                const float mask = ease(0.034f, 0.012f, std::abs(edge - 0.155f + 0.04f * along)) *
                                   (1 - ease(0.62f, 0.76f, along));
                c = (hide + (belly - hide) * (0.82f * lip)) *
                    (1.01f - 0.21f * seam - 0.47f * mask + 0.14f * grain + 0.05f * std::sin(28 * edge));
            } else {
                const float edge = std::min(u, 1 - u);
                const float row = 136 * v + 0.48f * std::cos(kTurn * u);
                const float col = u * 24 + 0.5f * std::floor(row);
                const float fx = col - std::floor(col) - 0.5f, fy = row - std::floor(row);
                const float lip = fy + 1.32f * fx * fx;
                const float rim = 1 - ease(0.017f, 0.155f, std::abs(lip - 0.93f));
                const float patch = std::sin(73.2f * std::floor(col) + 22.9f * std::floor(row));
                const float sheen = 0.91f + 0.15f * fy + 0.075f * std::cos(kTurn * fx) - 0.36f * rim +
                                    0.14f * patch + grain * 0.15f;
                // Fragment each saddle across individual scales, fading into
                // a charcoal margin on either side of the raised hood.
                const float mottling = std::sin(67 * edge + 43 * v) * std::cos(35 * edge - 153 * v);
                const float saddle = std::cos(kTurn * (14 * v + 0.27f * std::cos(kTurn * u) +
                                                       0.17f * std::sin(33 * v) + 0.08f * mottling));
                const float light = ease(0.68f, 1.3f, saddle + 0.32f * patch + 0.4f * mottling);
                c = hide * (0.91f + 0.13f * saddle + 0.095f * mottling);
                c += (tan - c) * light * (0.53f - 0.4f * hood);
                const float flank = ease(0.095f, 0.19f, edge) * (1 - ease(0.2f, 0.34f, edge));
                c += (dark - c) * hood * (0.17f + 0.53f * flank);
                c *= sheen;
                const float ventral =
                    1 - ease(0.102f - 0.05f * hood, 0.139f - 0.047f * hood, edge + 0.008f * patch);
                const float ribs = std::cos(kTurn * (v * 78 - 8 * edge * edge));
                const float throat = hood * ease(0.018f, 0.115f, edge) + 0.36f * ease(0.921f, 0.98f, v);
                c += (belly * (0.965f - 0.25f * ease(0.58f, 0.99f, ribs) + grain * 0.11f - 0.39f * throat +
                               0.046f * mottling) -
                      c) *
                     ventral;
            }
            pic.at(x, y) = {byte(c.r), byte(c.g), byte(c.b), 255};
        }
    }
    return pic;
}

struct CrossSection {
    Vec3 centre;
    float width, depth;
};

struct Cobra {
    Actor& actor;
    u32 variant;

    void vertex(Vec3 p, Vec3 n, Vec2 uv, Binding binding) {
        auto& mesh = actor.surface;
        mesh.positions.push_back(p * actor.rig.height);
        mesh.normals.push_back(n);
        mesh.uvs.push_back(uv);
        actor.skin.push_back(binding);
    }

    void connect(u32 sides, bool start = false, bool end = false) {
        auto& mesh = actor.surface;
        const auto row = static_cast<u32>(mesh.positions.size()) - sides - 1;
        for (u32 j = 0; j < sides; ++j) {
            const u32 b = row + j, a = b - sides - 1;
            if (!start) {
                mesh.indices.insert(mesh.indices.end(), {a, a + 1, b + 1});
            }
            if (!end) {
                mesh.indices.insert(mesh.indices.end(), {a, b + 1, b});
            }
        }
    }

    // A swept spine from the tail to the skull. Interpolate the centres
    // and profile independently, keeping the ventral scutes on the floor.
    void trunk(float spread) {
        std::array<Vec3, 18> path{{{-0.215f, 0.97f, 0.004f},
                                   {-0.577f, 0.885f, 0.025f},
                                   {-0.64f, 0.586f, 0.04f},
                                   {-0.39f, 0.4f, 0.056f},
                                   {0.02f, 0.49f, 0.067f},
                                   {0.34f, 0.345f, 0.076f},
                                   {0.443f, -0.002f, 0.085f},
                                   {0.363f, -0.467f, 0.089f},
                                   {0.046f, -0.785f, 0.095f},
                                   {-0.394f, -0.785f, 0.101f},
                                   {-0.633f, -0.492f, 0.105f},
                                   {-0.577f, -0.151f, 0.110f},
                                   {-0.366f, 0.027f, 0.134f},
                                   {-0.201f, 0.031f, 0.253f},
                                   {-0.185f, 0.01f, 0.435f},
                                   {-0.202f, 0, 0.615f},
                                   {-0.115f, 0, 0.796f},
                                   {0.067f, 0, 0.872f}}};
        for (std::size_t i = 0; i < path.size(); ++i) {
            path[i].y *= spread;
            actor.rig.pivots[i] = path[i] * actor.rig.height;
        }
        const auto centre = [&](float t) {
            t = std::clamp(t, 0.0f, 17.0f);
            const int i = std::min(16, static_cast<int>(t));
            const float f = t - static_cast<float>(i);
            const auto a = path[std::max(0, i - 1)], b = path[i], c = path[i + 1],
                       d = path[std::min(17, i + 2)];
            return b +
                   0.5f * f *
                       ((c - a) + f * ((2.0f * a - 5.0f * b + 4.0f * c - d) + f * (3.0f * (b - c) + d - a)));
        };
        auto& mesh = actor.surface;
        constexpr u32 sides = 36, steps = 7, rows = 17 * steps;
        constexpr u32 stride = sides + 1;
        for (u32 r = 0; r <= rows; ++r) {
            const float t = static_cast<float>(r) / steps;
            const auto dir = glm::normalize(centre(t + 0.02f) - centre(t - 0.02f));
            const float upright = ease(10.6f, 12.75f, t);
            const auto axis = glm::cross(kUp, dir) * (1 - upright) + Vec3(0, 1, 0) * upright;
            const auto dorsal = glm::normalize(glm::cross(dir, axis));
            const auto side = glm::cross(dorsal, dir);
            const auto middle = centre(t);
            const float hood = ease(13.08f, 15.57f, t) * (1 - ease(15.72f, 16.98f, t));
            const float deep = middle.z * (1 - upright) + upright * (0.099f - 0.018f * hood);
            const float width = deep * (1.21f - 0.12f * upright) + hood * (0.184f + 0.027f * variant);
            const auto bone = static_cast<Joint>(r / steps);
            const auto next = static_cast<Joint>(std::min<int>(bone + 1, kSkull));
            const float blend = static_cast<float>(r % steps) / steps;
            for (u32 j = 0; j <= sides; ++j) {
                const float u = static_cast<float>(j) / sides;
                const float angle = j == sides ? 0 : kTurn * u;
                const float lateral = std::sin(angle), back = -std::cos(angle);
                const float shoulders = hood * lateral * lateral;
                const float depth = deep * back * (1 - 0.62f * shoulders) + 0.044f * shoulders;
                const auto p = middle + side * (width * lateral) + dorsal * depth;
                vertex(p, {}, Vec2((4 + 503 * u) / 512, (trunkStart + trunkLength * t / 17) / atlasHeight),
                       {bone, next, blend, 0.53f, 0.0f});
            }
            if (r > 0) {
                connect(sides);
            }
        }
        // Differentiate the actual surface, including the thin margins
        // of the hood and the underside seam.
        for (u32 r = 0; r <= rows; ++r) {
            for (u32 j = 0; j <= sides; ++j) {
                const auto k = r * stride + j;
                const Vec3 around = mesh.positions[r * stride + (j + 1) % sides] -
                                    mesh.positions[r * stride + (j + sides - 1) % sides];
                const Vec3 along =
                    mesh.positions[r < rows ? k + stride : k] - mesh.positions[r ? k - stride : k];
                mesh.normals[k] = glm::normalize(glm::cross(around, along));
            }
        }
        // A fan closes the very tip of the tail. The neck terminates
        // inside the broad base of the skull.
        for (u32 j = 1; j + 1 < sides; ++j) {
            mesh.indices.insert(mesh.indices.end(), {0, j + 1, j});
        }
    }

    void loft(Patch patch, Joint bone, std::initializer_list<CrossSection> sections, u32 sides = 12) {
        const auto dir = glm::normalize((sections.end() - 1)->centre - sections.begin()->centre);
        const auto side = glm::normalize(glm::cross(std::abs(dir.z) < 0.96f ? kUp : Vec3(1, 0, 0), dir));
        const auto top = glm::cross(dir, side);
        const float rough = patch == Eye ? 0.115f : patch == Crown ? 0.52f : 0.33f;
        for (auto it = sections.begin(); it != sections.end(); ++it) {
            const auto& a = it == sections.begin() ? *it : *(it - 1);
            const auto& b = it + 1 == sections.end() ? *it : *(it + 1);
            const float v =
                static_cast<float>(it - sections.begin()) / static_cast<float>(sections.size() - 1);
            for (u32 j = 0; j <= sides; ++j) {
                const float u = static_cast<float>(j) / static_cast<float>(sides);
                const float angle = j == sides ? 0 : kTurn * u;
                const float c = std::cos(angle), s = std::sin(angle);
                const auto point = it->centre + side * (c * it->width) + top * (s * it->depth);
                Vec3 normal = it == sections.begin() ? -dir : dir;
                if (it->width > 0) {
                    const auto along = b.centre - a.centre + side * (c * (b.width - a.width)) +
                                       top * (s * (b.depth - a.depth));
                    const auto around = top * (c * it->depth) - side * (s * it->width);
                    normal = glm::normalize(glm::cross(around, along));
                }
                vertex(point, normal,
                       {(static_cast<float>(patch) + 0.11f + 0.78f * u) / 8, (7 + 50 * v) / atlasHeight},
                       {bone, bone, 0, rough, 0});
            }
            if (it != sections.begin()) {
                connect(sides, a.width == 0, it->width == 0);
            }
        }
    }

    void oval(Patch patch, Joint joint, Vec3 at, Vec3 r) {
        const auto ring = [&](float f, float d) {
            return CrossSection{at + Vec3(f * r.x, 0, 0), d * r.y, d * r.z};
        };
        loft(patch, joint,
             {ring(-1, 0), ring(-0.76f, 0.65f), ring(-0.35f, 0.94f), ring(0, 1), ring(0.35f, 0.94f),
              ring(0.76f, 0.65f), ring(1, 0)});
    }

    // Both lips follow the same profile at rest. A second, shallow arc
    // closes each half on the inside so the palate moves with the skull.
    void jaw(bool upper) {
        struct Ring {
            float x, width, lip, crown, chin;
        };
        const float w = 0.142f + 0.006f * variant;
        const std::array<Ring, 13> rings{{{-0.05f, 0, 0.856f, 0, 0},
                                          {-0.012f, 0.094f, 0.84f, 0.107f, 0.042f},
                                          {0.047f, 0.125f, 0.831f, 0.139f, 0.067f},
                                          {0.102f, w, 0.829f, 0.154f, 0.072f},
                                          {0.153f, w, 0.827f, 0.151f, 0.069f},
                                          {0.194f, 0.135f, 0.824f, 0.14f, 0.063f},
                                          {0.239f, 0.125f, 0.821f, 0.128f, 0.055f},
                                          {0.277f, 0.113f, 0.819f, 0.108f, 0.049f},
                                          {0.31f, 0.101f, 0.818f, 0.089f, 0.043f},
                                          {0.344f, 0.085f, 0.818f, 0.074f, 0.036f},
                                          {0.372f, 0.062f, 0.819f, 0.059f, 0.031f},
                                          {0.387f, 0.035f, 0.82f, 0.037f, 0.022f},
                                          {0.395f, 0, 0.82f, 0, 0}}};
        const auto joint = upper ? kSkull : kJaw;
        for (const bool inside : {false, true}) {
            const u32 sides = inside ? 12 : 28;
            const float sign = upper != inside ? 1.f : -1.f;
            const auto point = [&](const Ring& r, float angle) {
                const float a = std::cos(angle), b = std::sin(angle);
                const float depth = inside ? std::min(0.006f, r.chin) : upper ? r.crown : r.chin;
                const float brow = upper && !inside ? 0.009f * ease(0.07f, 0.018f, std::abs(r.x - 0.231f)) *
                                                          ease(0.24f, 0.065f, std::abs(b - 0.64f))
                                                    : 0;
                return Vec3(upper ? r.x : 0.98f * r.x, sign * a * (r.width + brow) * (upper ? 1 : 0.97f),
                            r.lip - (upper ? 0 : 0.003f) + sign * b * (depth + brow));
            };
            for (std::size_t i = 0; i < rings.size(); ++i) {
                const auto& ring = rings[i];
                const float v = (ring.x + 0.05f) / 0.445f;
                for (u32 j = 0; j <= sides; ++j) {
                    const float u = static_cast<float>(j) / sides, angle = 0.5f * kTurn * u;
                    Vec3 normal(i == 0 ? -1 : 1, 0, 0);
                    if (i && i + 1 < rings.size()) {
                        const auto around = point(ring, angle + 0.001f) - point(ring, angle - 0.001f);
                        const auto along = point(rings[i + 1], angle) - point(rings[i - 1], angle);
                        normal = glm::normalize(glm::cross(around, along));
                    }
                    const auto uv =
                        upper && !inside
                            ? Vec2((4 + 503 * u) / 512, (68 + 183 * v) / atlasHeight)
                            : Vec2((static_cast<float>(inside ? Gum : Chin) + 0.11f + 0.78f * u) / 8,
                                   (7 + 50 * v) / atlasHeight);
                    vertex(point(ring, angle), normal, uv, {joint, joint, 0, inside ? 0.29f : 0.51f, 0});
                }
                if (i)
                    connect(sides, i == 1, i + 1 == rings.size());
            }
        }
    }

    void head() {
        const float h = actor.rig.height;
        actor.rig.pivots[kJaw] = Vec3(0.092f, 0, 0.825f) * h;
        actor.rig.pivots[kTongue] = Vec3(0.304f, 0, 0.815f) * h;
        jaw(true);
        jaw(false);
        // A round pupil, narrow iris and corneal reflection on a shallow
        // dome set just below the supraocular shield.
        for (float s : {-1.0f, 1.0f}) {
            const Vec3 at(0.239f, s * 0.109f, 0.883f);
            const Vec3 axis = glm::normalize(Vec3(0.29f, s * 0.86f, 0.46f));
            loft(Eye, kSkull,
                 {{at + axis * 0.012f, 0, 0},
                  {at + axis * 0.011f, 0.009f, 0.009f},
                  {at + axis * 0.008f, 0.016f, 0.016f},
                  {at + axis * 0.004f, 0.02f, 0.02f},
                  {at, 0.021f, 0.021f},
                  {at - axis * 0.007f, 0.019f, 0.019f},
                  {at - axis * 0.012f, 0, 0}},
                 20);
            oval(Glint, kSkull, at + axis * 0.011f + Vec3(0.002f, -s * 0.004f, 0.006f), Vec3(0.0023f));
            oval(Onyx, kSkull, {0.345f, s * 0.057f, 0.872f}, {0.009f, 0.005f, 0.0045f});
            // Short fixed fangs fit inside the lower jaw at rest.
            loft(Fang, kSkull,
                 {{{0.314f, s * 0.052f, 0.832f}, 0, 0},
                  {{0.318f, s * 0.051f, 0.815f}, 0.0075f, 0.007f},
                  {{0.317f, s * 0.05f, 0.804f}, 0.005f, 0.0045f},
                  {{0.309f, s * 0.048f, 0.791f}, 0, 0}},
                 10);
        }
        loft(Tongue, kTongue,
             {{{0.276f, 0, 0.814f}, 0, 0},
              {{0.364f, 0, 0.815f}, 0.009f, 0.0038f},
              {{0.437f, 0, 0.81f}, 0.007f, 0.003f},
              {{0.476f, 0, 0.813f}, 0.006f, 0.0026f},
              {{0.489f, 0, 0.815f}, 0, 0}},
             10);
        for (float s : {-1.0f, 1.0f}) {
            loft(Tongue, kTongue,
                 {{{0.461f, s * 0.002f, 0.812f}, 0, 0},
                  {{0.477f, s * 0.003f, 0.813f}, 0.0036f, 0.0025f},
                  {{0.519f, s * 0.011f, 0.819f}, 0.003f, 0.002f},
                  {{0.565f, s * 0.021f, 0.817f}, 0.0019f, 0.0015f},
                  {{0.606f, s * 0.037f, 0.807f}, 0, 0}},
                 8);
        }
    }
};

glm::mat4 orient(Vec3 rest, Vec3 target) {
    const auto a = glm::normalize(rest), b = glm::normalize(target);
    return glm::mat4_cast(glm::normalize(glm::quat(1 + glm::dot(a, b), glm::cross(a, b))));
}
} // namespace

void buildCobra(Actor& actor, const core::Image& front, u32 variant) {
    variant %= 3;
    actor.rig.lyingHeight = 0.28f * actor.rig.height;
    actor.surface.picture = scales(variant);
    Cobra model{actor, variant};
    model.trunk(std::clamp(0.5f * static_cast<float>(front.width()) / actor.rig.height, 0.91f, 1.10f));
    model.head();
}

BonePalette animateCobra(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    using Pose = data::MonsterPose;
    BonePalette bones;
    bones.fill(glm::mat4(1));
    const float h = rig.height;
    if (h <= 0) {
        return bones;
    }
    const bool walking = pose == Pose::Walking;
    const float phase = static_cast<float>(std::clamp(seconds / std::max(duration, 0.1f), 0.0, 1.0));
    const double period = std::clamp(duration, 0.55f, 1.5f);
    const float time = walking
                           ? kTurn * static_cast<float>(std::fmod(std::max(0.0, seconds), period) / period)
                           : static_cast<float>(std::fmod(std::max(0.0, seconds), 3600.0));
    const float fall = pose == Pose::Dead ? 1 : pose == Pose::Dying ? ease(0.04f, 0.94f, phase) : 0;
    const float life = 1 - fall;
    const auto pulse = [&](float a, float b, float c) { return ease(a, b, phase) * (1 - ease(b, c, phase)); };
    const float wind = pose == Pose::MeleeAttack ? pulse(0, 0.26f, 0.49f) : 0;
    const float bite = pose == Pose::MeleeAttack ? pulse(0.29f, 0.54f, 0.98f) : 0;
    const float open = pose == Pose::MeleeAttack ? pulse(0.04f, 0.41f, 0.61f) : 0;
    const float spit = pose == Pose::RangedAttack ? pulse(0.08f, 0.46f, 0.96f) : 0;
    const float recoil = pose == Pose::Hit ? pulse(0, 0.235f, 0.93f) : 0;
    const float taste = pose == Pose::Fidget ? pulse(0, 0.47f, 1) : 0;
    const float sway = life * std::sin(walking ? time : time * 1.77f);
    const auto& rest = rig.pivots;
    std::array<Vec3, 18> p;
    p[12] = rest[12] + Vec3(0, walking ? 0.056f * h * sway : 0, 0);
    // Send a wave around the resting coils. Each link turns in the ground
    // plane so its belly stays in contact and the body cannot stretch.
    for (int i = 11; i >= 0; --i) {
        const float lag = 0.93f * (12 - i);
        const float angle = walking ? 0.157f * std::sin(time - lag)
                                    : life * (0.015f + 0.061f * taste) * std::sin(2.24f * time - lag) +
                                          (0.12f * fall + 0.071f * recoil) * std::sin(lag);
        const auto turn = glm::rotate(glm::mat4(1), angle, kUp);
        p[i] = p[i + 1] + Vec3(turn * Vec4(rest[i] - rest[i + 1], 0));
    }
    // Straighten successive cervical links into the strike. On death
    // lay the heavy hood across the front coil before settling the skull.
    constexpr std::array<float, 5> strike{0.64f, 0.60f, 0.25f, -0.15f, -0.285f};
    constexpr std::array<float, 5> settle{0.325f, 0.185f, 0.087f, 0.03f, 0};
    for (int i = 12; i < 17; ++i) {
        const int k = i - 12;
        const auto d = rest[i + 1] - rest[i];
        const float length = glm::length(d);
        float pitch = std::atan2(d.z, d.x) + 0.213f * wind + 0.176f * recoil - 0.11f * spit;
        pitch += life *
                 (walking ? 0.09f * std::sin(time - 0.57f * k) : 0.026f * std::sin(2.34f * time - 0.42f * k));
        pitch += (strike[k] - pitch) * bite;
        pitch += (settle[k] - pitch) * fall;
        const float y = d.y / length;
        const float planar = std::sqrt(1 - y * y);
        const float yaw = 0.041f * k * fall + (0.056f + 0.028f * k) * sway - 0.31f * recoil + 0.26f * taste;
        const auto turn = glm::rotate(glm::mat4(1), yaw, kUp);
        p[i + 1] =
            p[i] + length * Vec3(turn * Vec4(planar * std::cos(pitch), y, planar * std::sin(pitch), 0));
    }
    for (int i = 0; i < 17; ++i) {
        const int before = std::max(0, i - 1);
        const auto rotation = orient(rest[i + 1] - rest[before], p[i + 1] - p[before]);
        auto bone = glm::translate(glm::mat4(1), p[i]) * rotation;
        if (i >= 14) {
            const float fold = (0.51f * fall + 0.27f * bite + 0.107f * recoil) * (i == 14 ? 0.44f : 1.0f);
            bone = glm::scale(bone, Vec3(1, 1 - fold, 1));
        }
        bones[i] = glm::translate(bone, -rest[i]);
    }
    auto head = glm::translate(glm::mat4(1), p[kSkull]);
    head = glm::rotate(head, 0.136f * sway + 0.42f * taste + 0.24f * fall - 0.24f * recoil, kUp);
    head = glm::rotate(head, 0.082f * bite - 0.177f * wind - 0.19f * spit + 0.16f * recoil, Vec3(0, 1, 0));
    bones[kSkull] = glm::translate(head, -rest[kSkull]);
    auto jaw = glm::translate(bones[kSkull], rest[kJaw]);
    jaw = glm::rotate(jaw, 0.61f * open + 0.44f * spit + 0.12f * taste + 0.10f * recoil, Vec3(0, 1, 0));
    bones[kJaw] = glm::translate(jaw, -rest[kJaw]);
    const float flick = std::sin(time * (walking ? 3.0f : 14.0f));
    const float extension = life *
                            std::max(taste, ease(0.34f, 0.88f, std::sin(walking ? time : 3.0f * time))) *
                            (1 - std::max({spit, bite, open}));
    auto tongue = glm::translate(bones[kSkull], rest[kTongue] + Vec3(h * 0.239f * (extension - 1), 0, 0));
    tongue = glm::rotate(tongue, 0.091f * flick * extension, Vec3(0, 1, 0));
    bones[kTongue] = glm::translate(tongue, -rest[kTongue]);
    return bones;
}

} // namespace mm6r::assets
