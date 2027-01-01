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

// The palette contains a prosoma, an abdomen, two chelicerae and two
// independently aimed links for each leg, front to rear on each side.
constexpr Joint kBody = static_cast<Joint>(0);
constexpr Joint kAbdomen = static_cast<Joint>(1);
constexpr float kTurn = 2 * std::numbers::pi_v<float>;
constexpr float kKneeFraction = 0.61f;
constexpr Vec3 kUp(0, 0, 1);
static_assert(JointCount == 4 + 8 * 2);

enum Material : u32 { Shell, Mantle, Limb, Socket, Stripe, Horn, Eye, Hair };

float ease(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Pigmented chitin, dorsal chevrons and fine transverse striations. Each
// patch has a gutter so filtering cannot pull a bright eye onto a limb.
core::Image cuticle(u32 variant) {
    constexpr std::array<Vec3, 3> shell{Vec3(79, 59, 44), Vec3(71, 72, 61), Vec3(48, 43, 41)};
    constexpr std::array<Vec3, 3> mark{Vec3(153, 119, 81), Vec3(152, 143, 114), Vec3(145, 83, 48)};
    constexpr u32 tile = 128;
    core::Image image(4 * tile, 2 * tile);
    u32 seed = variant + 113;
    const auto byte = [](float c) { return static_cast<u8>(std::clamp(std::round(c), 0.0f, 255.0f)); };
    for (u32 y = 0; y < tile; ++y) {
        const float v = std::clamp((y - 6.0f) / 115, 0.0f, 1.0f);
        for (u32 x = 0; x < tile; ++x) {
            const float u = std::clamp((x - 6.0f) / 115, 0.0f, 1.0f);
            seed = 1664525u * seed + 1013904223u;
            const float grain = static_cast<float>(seed >> 8) / 16777216 - 0.5f;
            const float d = std::abs(u - 0.5f);
            const float ripple = std::sin(9 * kTurn * u + 3 * std::sin(12 * v));
            const float fibre = std::cos(37 * kTurn * u + 2 * ripple + 9 * v);
            const auto put = [&](Material patch, Vec3 c) {
                image.at(x + tile * (patch % 4), y + tile * (patch / 4)) = {byte(c.r), byte(c.g), byte(c.b),
                                                                            255};
            };
            const Vec3 body = shell[variant] * (1.05f + 0.08f * ripple + 0.50f * grain + 0.09f * fibre);
            const Vec3 band = mark[variant] * (0.91f + 0.18f * grain + 0.04f * ripple);
            const float back = 1 - ease(0.15f, 0.24f, d);
            const float chevron =
                ease(0.22f, 0.8f, std::cos(kTurn * ((4 + variant) * v - 2.2f * d) + 0.27f * ripple));
            const float spots = ease(0.72f, 0.95f, std::sin(7 * kTurn * v + 18 * d)) *
                                (1 - ease(0.01f, 0.038f, std::abs(d - 0.24f)));
            const float stripe =
                std::max(back * chevron, spots) * ease(0.07f, 0.2f, v) * (1 - ease(0.83f, 0.97f, v));
            put(Mantle, body * (0.71f + 0.4f * back) * (1 - stripe) + band * stripe);
            put(Shell, body * (0.84f + 0.45f * back) + band * 0.14f * ease(0.84f, 1.0f, ripple));
            const float cuff = 1 - ease(0.02f, 0.16f, std::abs(v - 0.73f + 0.035f * ripple + 0.05f * grain));
            put(Limb, body * (0.86f + 0.09f * fibre + 0.11f * std::cos(16 * v)) + band * cuff * 0.31f);
            put(Socket, body * (0.47f + 0.05f * fibre));
            put(Stripe, band);
            put(Horn, Vec3(32, 23, 18) + Vec3(78, 56, 33) * (v * v + grain * 0.12f));
            const float sky = ease(0.2f, 0.84f, std::cos(kTurn * (u - 0.5f))) * std::sin(kTurn * v * 0.5f);
            const float glint = 1 - ease(0, 1, std::hypot(16 * (u - 0.566f), 22 * (v - 0.81f)));
            put(Eye, Vec3(5, 7, 10) + Vec3(26, 42, 61) * sky + Vec3(166, 182, 191) * glint);
            put(Hair, (body * (1 - u) + band * u) * (0.38f + 0.81f * v));
        }
    }
    return image;
}

struct Ring {
    Vec3 centre;
    float width;
    float height = 0;
    float depth() const { return height > 0 ? height : width; }
};

struct Spider {
    Actor& actor;
    u32 variant;
    u32 seed = 7949;
    int hairsLeft = 7200; // four vertices per shaft, including the shared tip

    float random() {
        seed = 1664525u * seed + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216;
    }

    // Scatter tapered, triangular shafts by surface area. Each root inherits
    // both weights of the underlying patch, including the moving knee caps.
    void hairs(std::size_t first, Material mat, Binding binding, Vec3 flow) {
        auto& mesh = actor.surface;
        const float h = actor.rig.height;
        const float density = mat == Mantle ? 1040.f : mat == Limb ? 920.f : 665.f;
        binding.roughness = 0.97f;
        const auto end = mesh.indices.size();
        for (auto i = first; i < end && hairsLeft > 0; i += 3) {
            const auto a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
            const Vec3 p = mesh.positions[a], ab = mesh.positions[b] - p, ac = mesh.positions[c] - p;
            const float area = 0.5f * glm::length(glm::cross(ab, ac)) / (h * h);
            const int count = static_cast<int>(area * density + random());
            for (int j = 0; j < count && hairsLeft > 0; ++j) {
                const float t = std::sqrt(random()), u = t * random(), v = t - u;
                const Vec3 surface = p + ab * u + ac * v;
                if (surface.z < 0.11f * h)
                    continue;
                const Vec3 n =
                    glm::normalize(mesh.normals[a] * (1 - t) + mesh.normals[b] * u + mesh.normals[c] * v);
                const bool face = binding.first == kBody && surface.x > 0.40f * h;
                if (face && surface.z > h * 0.49f && std::abs(surface.y) < 0.18f * h)
                    continue;
                const Vec3 tangent = flow - glm::dot(flow, n) * n;
                const float lift = 0.34f + 0.58f * random();
                const Vec3 axis =
                    glm::normalize(n * lift + tangent + glm::cross(n, tangent) * (random() - 0.5f));
                const Vec3 side =
                    glm::normalize(glm::cross(axis, std::abs(axis.z) < 0.9f ? kUp : Vec3(1, 0, 0)));
                const Vec3 across = glm::cross(axis, side);
                const float size = random();
                const float length = h * (0.018f + 0.057f * size * size * size) * (face ? 0.55f : 1.0f);
                const float radius = h * (0.0012f + 0.0016f * size);
                const float colour = random();
                const float uv = (3.05f + 0.90f * colour * colour) / 4;
                const auto k = static_cast<u32>(mesh.positions.size());
                for (int corner = 0; corner < 3; ++corner) {
                    const float angle = kTurn * corner / 3;
                    const auto radial = side * std::cos(angle) + across * std::sin(angle);
                    mesh.positions.push_back(surface + radius * (radial - n));
                    mesh.normals.push_back(glm::normalize(n + radial * 0.55f));
                    mesh.uvs.emplace_back(uv, 0.53f);
                    actor.skin.push_back(binding);
                }
                mesh.positions.push_back(surface + length * axis);
                mesh.normals.push_back(n);
                mesh.uvs.emplace_back(uv, 0.97f);
                actor.skin.push_back(binding);
                mesh.indices.insert(mesh.indices.end(),
                                    {k, k + 1, k + 3, k + 1, k + 2, k + 3, k + 2, k, k + 3});
                --hairsLeft;
            }
        }
    }

    // Sweep elliptical sections along the shell or a curved limb. Duplicate
    // the underside seam for UVs and use a single fan at each pointed end.
    void sweep(Material mat, Joint joint, std::initializer_list<Ring> rings, u32 sides = 10,
               Joint other = JointCount, float blend = 0) {
        auto& mesh = actor.surface;
        const float rough = mat == Eye ? 0.23f : mat == Horn ? 0.49f : mat == Shell ? 0.77f : 0.88f;
        const Binding binding{joint, other == JointCount ? joint : other, blend, rough, 0};
        const auto first = mesh.indices.size();
        const Vec3 forward = glm::normalize((rings.end() - 1)->centre - rings.begin()->centre);
        const auto ref =
            glm::normalize(glm::cross(std::abs(forward.z) < 0.95f ? kUp : Vec3(1, 0, 0), forward));
        u32 previous = 0;
        for (auto it = rings.begin(); it != rings.end(); ++it) {
            const auto& a = it == rings.begin() ? *it : *(it - 1);
            const auto& b = it + 1 == rings.end() ? *it : *(it + 1);
            const Vec3 delta = b.centre - a.centre;
            const Vec3 tangent = glm::normalize(delta);
            const Vec3 top = glm::normalize(glm::cross(tangent, ref));
            const Vec3 side = glm::cross(top, tangent);
            const float v = static_cast<float>(it - rings.begin()) / static_cast<float>(rings.size() - 1);
            const auto start = static_cast<u32>(mesh.positions.size());
            for (u32 j = 0; j <= (it->width > 0 ? sides : 0u); ++j) {
                const float u = static_cast<float>(j) / static_cast<float>(sides);
                const float phi = kTurn * ((j == sides ? 0.0f : u) - 0.25f);
                const float c = std::cos(phi), s = std::sin(phi);
                const auto point = it->centre + side * (c * it->width) + top * (s * it->depth());
                Vec3 normal = it == rings.begin() ? -tangent : tangent;
                if (it->width > 0) {
                    const auto along =
                        delta + side * (c * (b.width - a.width)) + top * (s * (b.depth() - a.depth()));
                    const auto across = side * (-s * it->width) + top * (c * it->depth());
                    normal = glm::normalize(glm::cross(across, along));
                }
                mesh.positions.push_back(point * actor.rig.height);
                mesh.normals.push_back(normal);
                mesh.uvs.emplace_back(((mat % 4) + 0.05f + 0.90f * (it->width > 0 ? u : 0.5f)) / 4,
                                      ((mat / 4) + 0.05f + 0.90f * v) / 2);
                actor.skin.push_back(binding);
            }
            if (it != rings.begin()) {
                for (u32 j = 0; j < sides; ++j) {
                    const u32 p = previous + j, q = start + j;
                    if (a.width == 0) {
                        mesh.indices.insert(mesh.indices.end(), {previous, q + 1, q});
                    } else if (it->width == 0) {
                        mesh.indices.insert(mesh.indices.end(), {p, p + 1, start});
                    } else {
                        mesh.indices.insert(mesh.indices.end(), {p, p + 1, q + 1, p, q + 1, q});
                    }
                }
            }
            previous = start;
        }
        if (mat == Shell || mat == Mantle || mat == Limb)
            hairs(first, mat, binding, joint == kBody || mat == Mantle ? Vec3(-1, 0, 0) : forward);
    }

    void bead(Material mat, Joint bone, Vec3 at, Vec3 r, Joint other = JointCount, float weight = 0) {
        const auto ring = [&](float x, float scale) {
            return Ring{at + Vec3(x * r.x, 0, 0), scale * r.y, scale * r.z};
        };
        sweep(mat, bone,
              {ring(-1, 0), ring(-0.82f, 0.57f), ring(-0.46f, 0.89f), ring(0, 1), ring(0.46f, 0.89f),
               ring(0.82f, 0.57f), ring(1, 0)},
              mat == Eye ? 20 : 10, other, weight);
    }

    void body() {
        const float width = 0.34f + 0.022f * variant;
        const float dome = 0.314f + 0.023f * variant;
        sweep(Mantle, kAbdomen,
              {{{-0.855f, 0, 0.51f}, 0},
               {{-0.816f, 0, 0.55f}, width * 0.46f, dome * 0.48f},
               {{-0.73f, 0, 0.578f}, width * 0.78f, dome * 0.77f},
               {{-0.60f, 0, 0.593f}, width * 0.96f, dome * 0.96f},
               {{-0.463f, 0, 0.582f}, width, dome},
               {{-0.33f, 0, 0.554f}, width * 0.91f, dome * 0.92f},
               {{-0.217f, 0, 0.51f}, width * 0.69f, dome * 0.73f},
               {{-0.12f, 0, 0.463f}, 0.14f, 0.139f},
               {{-0.041f, 0, 0.44f}, 0}},
              36);
        bead(Socket, kBody, {-0.123f, 0, 0.44f}, {0.17f, 0.15f, 0.128f}, kAbdomen, 0.54f);
        sweep(Shell, kBody,
              {{{-0.177f, 0, 0.427f}, 0},
               {{-0.117f, 0, 0.433f}, 0.18f, 0.127f},
               {{-0.033f, 0, 0.457f}, 0.252f, 0.179f},
               {{0.108f, 0, 0.457f}, 0.295f, 0.228f},
               {{0.25f, 0, 0.453f}, 0.287f, 0.236f},
               {{0.39f, 0, 0.46f}, 0.237f, 0.206f},
               {{0.49f, 0, 0.46f}, 0.18f, 0.148f},
               {{0.553f, 0, 0.45f}, 0}},
              30);
        // A raised shield with a central carina and overlapping cheek plates.
        sweep(Shell, kBody,
              {{{-0.09f, 0, 0.56f}, 0},
               {{0.035f, 0, 0.625f}, 0.154f, 0.06f},
               {{0.21f, 0, 0.65f}, 0.197f, 0.062f},
               {{0.365f, 0, 0.63f}, 0.15f, 0.062f},
               {{0.483f, 0, 0.582f}, 0}},
              22);
        sweep(Stripe, kBody,
              {{{0.005f, 0, 0.663f}, 0},
               {{0.152f, 0, 0.699f}, 0.018f},
               {{0.293f, 0, 0.694f}, 0.012f},
               {{0.423f, 0, 0.63f}, 0}},
              8);
        for (const float s : {-1.0f, 1.0f}) {
            for (int i = 0; i < 3; ++i) {
                const float x = 0.014f + 0.126f * i;
                sweep(Shell, kBody,
                      {{{x + 0.11f, s * 0.096f, 0.644f}, 0},
                       {{x + 0.064f, s * 0.194f, 0.594f}, 0.067f, 0.043f},
                       {{x, s * 0.25f, 0.545f}, 0.053f, 0.037f},
                       {{x - 0.029f, s * 0.266f, 0.477f}, 0}});
            }
            // Tapered spinnerets below the back of the abdomen.
            sweep(Limb, kAbdomen,
                  {{{-0.739f, s * 0.08f, 0.416f}, 0},
                   {{-0.79f, s * 0.08f, 0.412f}, 0.044f},
                   {{-0.857f, s * 0.071f, 0.382f}, 0.023f},
                   {{-0.899f, s * 0.082f, 0.363f}, 0}},
                  8);
        }
    }

    void face(int side) {
        const float s = side ? -1.0f : 1.0f;
        const auto jaw = static_cast<Joint>(2 + side);
        actor.rig.pivots[jaw] = Vec3(0.435f, s * 0.093f, 0.395f) * actor.rig.height;
        // Two close rows of low corneal domes follow the curve of the head.
        const auto lens = [&](Vec3 p, float r) {
            bead(Socket, kBody, p, Vec3(r * 0.83f, r * 1.19f, r * 1.15f));
            bead(Eye, kBody, p + r * Vec3(0.24f, s * 0.12f, 0.13f), Vec3(r * 0.82f, r, r * 0.96f));
        };
        lens({0.513f, s * 0.037f, 0.547f}, 0.029f);
        lens({0.504f, s * 0.102f, 0.525f}, 0.018f);
        lens({0.485f, s * 0.076f, 0.591f}, 0.019f);
        lens({0.457f, s * 0.154f, 0.555f}, 0.014f);
        sweep(Shell, jaw,
              {{{0.404f, s * 0.082f, 0.424f}, 0},
               {{0.477f, s * 0.093f, 0.41f}, 0.073f},
               {{0.553f, s * 0.105f, 0.372f}, 0.077f},
               {{0.589f, s * 0.104f, 0.331f}, 0.05f},
               {{0.601f, s * 0.10f, 0.294f}, 0}},
              14);
        sweep(Horn, jaw,
              {{{0.545f, s * 0.104f, 0.362f}, 0},
               {{0.595f, s * 0.101f, 0.322f}, 0.041f},
               {{0.614f, s * 0.089f, 0.276f}, 0.03f},
               {{0.60f, s * 0.062f, 0.229f}, 0.018f},
               {{0.548f, s * 0.028f, 0.195f}, 0}},
              12);
        sweep(Limb, jaw,
              {{{0.33f, s * 0.19f, 0.422f}, 0},
               {{0.432f, s * 0.222f, 0.406f}, 0.044f},
               {{0.49f, s * 0.249f, 0.366f}, 0.031f},
               {{0.537f, s * 0.238f, 0.304f}, 0.034f},
               {{0.584f, s * 0.205f, 0.283f}, 0}});
    }

    void leg(int i, float span) {
        constexpr std::array<Vec3, 4> sockets{Vec3(0.347f, 0.167f, 0.423f), Vec3(0.221f, 0.222f, 0.383f),
                                              Vec3(0.072f, 0.216f, 0.378f), Vec3(-0.045f, 0.164f, 0.409f)};
        constexpr std::array<Vec3, 4> tips{Vec3(1.09f, 0.675f, 0), Vec3(0.536f, 1.023f, 0),
                                           Vec3(-0.351f, 1.051f, 0), Vec3(-0.979f, 0.73f, 0)};
        constexpr std::array<float, 4> heights{0.719f, 0.801f, 0.767f, 0.83f};
        const int row = i % 4;
        const float s = i < 4 ? 1.0f : -1.0f;
        Vec3 hip = sockets[row], foot = tips[row];
        hip.y *= s;
        foot.y *= s * span;
        Vec3 knee = hip + (foot - hip) * kKneeFraction;
        knee.z = heights[row] + 0.021f * variant;
        const auto upper = static_cast<Joint>(4 + 2 * i), lower = static_cast<Joint>(5 + 2 * i);
        actor.rig.pivots[upper] = hip * actor.rig.height;
        actor.rig.pivots[lower] = knee * actor.rig.height;
        const auto upperAt = [&](float t) { return hip + (knee - hip) * t; };
        const Vec3 out = glm::normalize(Vec3(foot.x - hip.x, foot.y - hip.y, 0));
        const auto lowerAt = [&](float t) {
            return knee + (foot - knee) * t + out * (0.074f * std::sin(3.14159f * t));
        };
        const float r = 0.049f + variant * 0.003f;
        bead(Socket, upper, hip, Vec3(r * 1.46f), kBody, 0.42f);
        sweep(Shell, upper,
              {{hip, 0}, {upperAt(0.12f), r * 1.32f}, {upperAt(0.23f), r}, {upperAt(0.29f), 0}});
        sweep(Limb, upper,
              {{upperAt(0.16f), 0},
               {upperAt(0.23f), r * 0.86f},
               {upperAt(0.42f), r * 1.07f},
               {upperAt(0.78f), r * 0.86f},
               {upperAt(0.96f), r * 0.68f},
               {knee, 0}},
              12);
        bead(Socket, upper, knee, Vec3(r * 1.05f), lower, 0.48f);
        bead(Shell, lower, knee + kUp * (r * 0.48f), Vec3(r * 1.11f, r * 1.11f, r * 0.87f), upper, 0.44f);
        sweep(Limb, lower,
              {{knee, 0},
               {lowerAt(0.052f), r},
               {lowerAt(0.146f), r * 1.01f},
               {lowerAt(0.33f), r * 0.79f},
               {lowerAt(0.54f), r * 0.65f},
               {lowerAt(0.609f), 0}},
              12);
        bead(Socket, lower, lowerAt(0.578f), Vec3(r * 0.69f));
        sweep(Limb, lower,
              {{lowerAt(0.55f), 0},
               {lowerAt(0.61f), r * 0.73f},
               {lowerAt(0.665f), r * 0.61f},
               {lowerAt(0.83f), r * 0.45f},
               {lowerAt(0.91f), r * 0.36f},
               {lowerAt(0.95f), 0}},
              9);
        sweep(Horn, lower,
              {{lowerAt(0.874f), 0},
               {lowerAt(0.92f), 0.024f},
               {foot + out * 0.021f + kUp * 0.029f, 0.016f},
               {foot, 0}},
              8);
    }
};

// Rotate a rigid link between two solved pivots. A pure rotation keeps the
// facets and the joint normals intact when the foot leaves the ground.
glm::mat4 link(Vec3 start, Vec3 end, Vec3 newStart, Vec3 newEnd) {
    const Vec3 a = glm::normalize(end - start), b = glm::normalize(newEnd - newStart);
    const glm::quat q = glm::normalize(glm::quat(1.0f + glm::dot(a, b), glm::cross(a, b)));
    return glm::translate(glm::mat4(1), newStart) * glm::mat4_cast(q) * glm::translate(glm::mat4(1), -start);
}
} // namespace

void buildSpider(Actor& actor, const core::Image& front, u32 variant) {
    variant %= 3;
    auto& rig = actor.rig;
    rig.lyingHeight = 0.24f * rig.height;
    rig.pivots[kBody] = Vec3(0.132f, 0, 0.43f) * rig.height;
    rig.pivots[kAbdomen] = Vec3(-0.124f, 0, 0.44f) * rig.height;
    actor.surface.picture = cuticle(variant);
    Spider model{actor, variant};
    model.body();
    model.face(0);
    model.face(1);
    const float span = std::clamp(0.5f * static_cast<float>(front.width()) / rig.height, 0.91f, 1.10f);
    for (int i = 0; i < 8; ++i) {
        model.leg(i, span);
    }
}

BonePalette animateSpider(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    using Pose = data::MonsterPose;
    BonePalette bones;
    bones.fill(glm::mat4(1));
    const float h = rig.height;
    if (h <= 0) {
        return bones;
    }
    const bool walking = pose == Pose::Walking;
    const float phase = static_cast<float>(std::clamp(seconds / std::max(duration, 0.1f), 0.0, 1.0));
    // The renderer fits a full stride to world speed and model scale.
    const double period = duration > 0 && std::isfinite(duration) ? duration : 0.52f;
    const float step = walking ? static_cast<float>(std::fmod(std::max(0.0, seconds), period) / period) : 0;
    const float time = static_cast<float>(std::fmod(std::max(0.0, seconds), 3600.0));
    const float fall = pose == Pose::Dead ? 1 : pose == Pose::Dying ? ease(0.03f, 0.96f, phase) : 0;
    const float breath = walking ? 0 : (1 - fall) * std::sin(time * 3.1f);
    const auto pulse = [&](float up, float apex, float down) {
        return ease(up, apex, phase) * (1 - ease(apex, down, phase));
    };
    const float prepare = pose == Pose::MeleeAttack ? pulse(0, 0.26f, 0.47f) : 0;
    const float bite = pose == Pose::MeleeAttack ? pulse(0.29f, 0.52f, 1) : 0;
    const float spit = pose == Pose::RangedAttack ? pulse(0.05f, 0.47f, 1) : 0;
    const float recoil = pose == Pose::Hit ? pulse(0, 0.21f, 0.94f) : 0;
    const float search = pose == Pose::Fidget ? pulse(0, 0.46f, 1) : 0;
    const float sway = std::sin(kTurn * step);
    const Vec3 offset =
        h * Vec3(0.208f * bite - 0.067f * prepare - 0.095f * recoil, 0.019f * sway + 0.044f * search,
                 0.009f * breath + 0.021f * sway * sway + 0.055f * spit + 0.031f * prepare - 0.052f * bite -
                     0.046f * recoil - 0.171f * fall);
    const auto& rest = rig.pivots;
    auto body = glm::translate(glm::mat4(1), rest[kBody] + offset);
    body = glm::rotate(body, 0.032f * sway + 0.163f * search - 0.095f * recoil, kUp);
    body =
        glm::rotate(body, 0.162f * bite - 0.171f * prepare - 0.19f * spit - 0.106f * recoil, Vec3(0, 1, 0));
    body = glm::rotate(body, 0.043f * sway + 0.163f * recoil, Vec3(1, 0, 0));
    bones[kBody] = glm::translate(body, -rest[kBody]);
    auto abdomen = glm::translate(bones[kBody], rest[kAbdomen]);
    abdomen =
        glm::rotate(abdomen, 0.065f * breath + 0.031f * sway - 0.115f * bite + 0.15f * spit, Vec3(0, 1, 0));
    abdomen = glm::rotate(abdomen, -0.083f * sway - 0.25f * search, kUp);
    bones[kAbdomen] = glm::translate(abdomen, -rest[kAbdomen]);
    for (int j = 2; j < 4; ++j) {
        const float s = j == 2 ? 1.0f : -1.0f;
        auto jaw = glm::translate(bones[kBody], rest[j]);
        jaw = glm::rotate(
            jaw, s * (0.049f * breath + 0.61f * prepare + 0.31f * spit - 0.102f * bite + 0.17f * search),
            kUp);
        jaw = glm::rotate(jaw, 0.13f * bite - 0.19f * fall - 0.14f * spit, Vec3(0, 1, 0));
        bones[j] = glm::translate(jaw, -rest[j]);
    }
    for (int i = 0; i < 8; ++i) {
        const int u = 4 + 2 * i, l = u + 1;
        const Vec3 hip = rest[u], knee = rest[l];
        Vec3 tip = hip + (knee - hip) / kKneeFraction;
        tip.z = 0;
        Vec3 goal = tip;
        const float s = i < 4 ? 1.0f : -1.0f;
        // Opposite feet and neighbouring feet alternate. During stance,
        // backwards motion is linear. During recovery the toes clear the
        // floor before returning, with both groups planted in between.
        if (walking) {
            const float t = std::fmod(step + ((i + i / 4) % 2 ? 0.5f : 0.0f), 1.0f);
            const float swing = ease(0.58f, 1, t);
            const float lift = std::sin(kTurn * 0.5f * std::clamp((t - 0.58f) / 0.42f, 0.0f, 1.0f));
            goal.x += rig.strideLength() * (0.29f - t + swing);
            goal += h * lift * lift * Vec3(0, s * 0.037f, 0.157f);
        }
        if (i % 4 == 0) {
            goal += h * Vec3(0.235f * bite - 0.148f * prepare, s * (0.21f * prepare - 0.134f * bite),
                             0.29f * prepare + 0.067f * bite + 0.16f * spit + (i == 0 ? 0.13f * search : 0));
        }
        goal = goal * (1 - 0.53f * fall) + h * Vec3(0.045f, 0, 0.144f) * fall;

        // Solve the triangle of hip, patella and claw. The pole starts
        // above the chord and rotates sideways as the legs fold in death.
        const Vec3 root(bones[kBody] * Vec4(hip, 1));
        const float femur = glm::distance(hip, knee), tibia = glm::distance(knee, tip);
        const float distance = glm::distance(goal, root);
        const Vec3 axis = (goal - root) / distance;
        const Vec3 lateral = glm::normalize(glm::cross(kUp, axis));
        const float curl = s * 1.26f * fall;
        const Vec3 pole = glm::cross(axis, lateral) * std::cos(curl) + lateral * std::sin(curl);
        const float along = (distance * distance + femur * femur - tibia * tibia) / (2 * distance);
        const float rise = std::sqrt(std::max(0.0f, femur * femur - along * along));
        const Vec3 bend = root + axis * along + pole * rise;
        bones[u] = link(hip, knee, root, bend);
        bones[l] = link(knee, tip, bend, goal);
    }
    return bones;
}

} // namespace mm6r::assets
