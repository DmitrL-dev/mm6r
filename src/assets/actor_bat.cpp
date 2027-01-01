#include "mm6r/assets/actor.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace mm6r::assets {
namespace {
constexpr float kPi = std::numbers::pi_v<float>;
enum Hide { Coat, Membrane, Ear, Muzzle, Ivory, Eye, Black, Ridge };

// Interpolate between successive short lengths of hair. The columns of
// each lock drift together, but adjacent hairs have different pigmentation.
float fibre(float x, float y) {
    const auto strand = static_cast<u32>(x);
    const auto row = static_cast<u32>(y);
    const auto shade = [strand](u32 j) {
        u32 seed = strand * 747796405u + j * 2891336453u;
        seed = ((seed >> ((seed >> 28) + 4)) ^ seed) * 277803737u;
        return static_cast<float>(seed >> 16) / 65535.0f - 0.5f;
    };
    const float f = y - row;
    return (1 - f) * shade(row) + f * shade(row + 1);
}

// Fibres along the coat, fine branching capillaries between each pair of digits.
core::Image hide(const core::Image& front, u32 kind) {
    constexpr u32 tile = 192;
    constexpr std::array<Vec3, 3> fur{{{99, 67, 49}, {79, 86, 102}, {122, 55, 33}}};
    constexpr std::array<Vec3, 3> wing{{{117, 62, 58}, {91, 69, 94}, {139, 67, 37}}};
    Vec3 dye(0);
    float n = 0;
    for (const auto& p : front.pixels()) {
        if (p.a < 128)
            continue;
        dye += Vec3(p.r, p.g, p.b);
        ++n;
    }
    const auto hair = fur[kind] * 0.83f + dye * (0.17f / std::max(1.0f, n));
    const std::array<Vec3, 8> colours{hair,
                                      wing[kind],
                                      Vec3(134, 70, 61),
                                      hair * 1.04f + Vec3(16, 11, 8),
                                      Vec3(225, 205, 161),
                                      Vec3(104, 55, 27),
                                      Vec3(22, 12, 17),
                                      wing[kind] * 0.55f};
    core::Image image(4 * tile, 2 * tile);
    u32 seed = 6573 + kind;
    const auto byte = [](float value) { return static_cast<u8>(std::clamp(value, 0.0f, 255.0f)); };
    for (u32 i = 0; i < colours.size(); ++i) {
        for (u32 y = 0; y < tile; ++y) {
            for (u32 x = 0; x < tile; ++x) {
                seed = 1664525u * seed + 1013904223u;
                const float grain = static_cast<float>(seed >> 16) / 65535.0f - 0.5f;
                const float u = static_cast<float>(x) / tile, v = static_cast<float>(y) / tile;
                float value = 0.91f + 0.16f * grain;
                if (i == Membrane || i == Ear) {
                    const float vein =
                        std::abs(std::sin(20 * u + 2.7f * v + 0.44f * std::sin(7 * v + 14 * u)));
                    const float fork = std::abs(std::sin(45 * u - 14 * v + 2.2f * vein));
                    value += 0.33f * std::sin(kPi * u) - 0.12f * std::cos(7 * v) -
                             0.32f * std::max(0.0f, 1 - 10 * vein) - 0.16f * std::max(0.0f, 1 - 9 * fork);
                    if (i == Ear)
                        value *= 0.52f + 0.47f * v + 0.28f * std::abs(std::sin(2 * kPi * u));
                } else if (i == Coat || i == Muzzle) {
                    const float flow = x + 16 + 6 * std::sin(8 * (u - 0.5f)) * (v - 0.5f) +
                                       1.9f * std::sin(25 * u - 8 * v) + 0.6f * std::sin(48 * u + 13 * v);
                    const float tips = fibre(flow, v * 14) + 0.45f * fibre(flow * 0.48f, v * 9);
                    value += 0.48f * tips + 0.16f * fibre(flow * 0.23f, v * 6) - 0.13f * v;
                    if (i == Coat)
                        value += 0.36f * std::max(0.0f, 1 - 4 * std::abs(u - 0.5f) - 2 * std::abs(v - 0.33f));
                }
                const float bowl =
                    i == Ear ? std::clamp((0.18f - std::abs(u - 0.5f)) * 32, 0.0f, 1.0f) : 1.0f;
                auto c = (hair * (1 - bowl) + colours[i] * bowl) * value;
                if (i == Eye) {
                    const float a = (u - 0.5f) * 1.7f, b = v - 0.5f;
                    const float r = std::sqrt(a * a + b * b);
                    const float iris = std::clamp(1 - 12 * std::abs(r - 0.35f), 0.0f, 1.0f);
                    c = Vec3(11, 8, 8) + c * (iris * (0.53f - b));
                    if ((a + 0.13f) * (a + 0.13f) + (b - 0.15f) * (b - 0.15f) < 0.004f)
                        c = Vec3(220, 209, 194);
                }
                image.at((i % 4) * tile + x, (i / 4) * tile + y) = {byte(c.x), byte(c.y), byte(c.z), 255};
            }
        }
    }
    return image;
}

struct Bat {
    Actor& model;

    void vertex(Vec3 p, Vec3 normal, Hide material, float u, float v, Binding skin) {
        auto& m = model.surface;
        m.positions.push_back(p * model.rig.height);
        m.normals.push_back(glm::normalize(normal));
        const auto tile = static_cast<unsigned>(material);
        m.uvs.emplace_back((tile % 4 + 0.035f + 0.93f * u) / 4, (tile / 4 + 0.035f + 0.93f * v) / 2);
        skin.roughness = material == Eye     ? 0.15f
                         : material == Black ? 0.32f
                         : material == Coat  ? 0.91f
                                             : 0.62f;
        model.skin.push_back(skin);
    }

    void quad(u32 stride, bool first = false) {
        const auto k = static_cast<u32>(model.surface.positions.size() - 1);
        auto& triangles = model.surface.indices;
        if (!first)
            triangles.insert(triangles.end(), {k - stride - 1, k - stride, k});
        triangles.insert(triangles.end(), {k - stride - 1, k, k - 1});
    }

    void oval(Hide material, Joint joint, Vec3 centre, Vec3 radii, int sides = 12) {
        const int rows = sides / 2 + 2;
        for (int j = 0; j <= rows; ++j) {
            const float v = static_cast<float>(j) / rows;
            const float phi = (v - 0.5f) * kPi;
            const float r = std::max(0.0001f, std::cos(phi));
            for (int i = 0; i <= sides; ++i) {
                const float u = static_cast<float>(i) / sides;
                const float t = 2 * kPi * (u - 0.5f);
                const Vec3 direction(r * std::cos(t), r * std::sin(t), std::sin(phi));
                vertex(centre + direction * radii, direction / radii, material, u, v, {joint, joint});
                if (i && j)
                    quad(static_cast<u32>(sides + 1));
            }
        }
    }

    // Tapered locks follow the slope of the pelt. Their roots are buried
    // in the undercoat and the swept tips break up the outline in flight.
    void pelt(Joint joint, Vec3 centre, Vec3 radii, int locks) {
        oval(Coat, joint, centre, radii, 26);
        for (int i = 0; i < locks; ++i) {
            const float t = 2.399963f * i;
            const float c = std::cos(t), s = std::sin(t);
            const float z = 1.8f * (i + 0.5f) / locks - 0.9f;
            const float r = std::sqrt(1 - z * z);
            if (joint == Head && r * c > 0.45f)
                continue;
            const Vec3 direction(c * r, s * r, z);
            const Vec3 root = centre + radii * direction;
            const Vec3 normal = glm::normalize(direction / radii);
            const Vec3 across(s, -c, 0);
            const float length = (joint == Head ? 0.031f : 0.043f) * (1 + 0.29f * std::sin(13.1f * t));
            const Vec3 sweep =
                (Vec3(z * c - 0.46f, z * s, -r) + 0.19f * across * std::sin(3.7f * t)) * length;
            const float u = 0.5f + 0.39f * std::sin(7.3f * t);
            for (int j = 0; j < 2; ++j) {
                const Vec3 mid = j ? root + 0.47f * sweep + normal * 0.006f : root - normal * 0.004f;
                const float width = j ? 0.005f : 0.009f;
                for (float sign : {-1.0f, 1.0f}) {
                    vertex(mid + sign * width * across, normal + 0.17f * sign * across, Coat,
                           u + sign * width, 0.6f - 0.19f * j, {joint, joint});
                }
            }
            quad(2);
            vertex(root + sweep + normal * 0.008f, normal, Coat, u, 0.21f, {joint, joint});
            const auto k = static_cast<u32>(model.surface.positions.size() - 1);
            model.surface.indices.insert(model.surface.indices.end(), {k - 2, k - 1, k});
        }
    }

    // Set a single corneal surface into the skull, with the corners and
    // lids following the same curve. The iris and pupil share the dome.
    void eye(float side) {
        const Vec3 centre(0.221f, 0.056f * side, 0.639f);
        const Vec3 forward(0.74f, 0.64f * side, 0.19f);
        const Vec3 across(-0.66f * side, 0.74f, 0.17f * side);
        const Vec3 up = glm::normalize(glm::cross(forward, across));
        for (int j = 0; j <= 8; ++j) {
            const float b = 0.25f * j - 1;
            for (int i = 0; i <= 14; ++i) {
                const float a = i / 7.0f - 1;
                const float height = 1 - 0.95f * a * a;
                const float reach = 0.006f * height * (1 - b * b) - 0.0005f;
                const Vec3 p = centre + 0.016f * a * across + 0.009f * height * b * up + reach * forward;
                vertex(p, forward + 0.75f * a * across + b * up, Eye, 0.5f + 0.5f * a,
                       0.5f + 0.5f * height * b, {Head, Head});
                if (i && j)
                    quad(15);
            }
        }
        for (float lid : {-1.0f, 1.0f})
            shaft(lid > 0 ? Coat : Ridge, Head, centre - 0.016f * across, centre + 0.016f * across, 0.003f,
                  0.002f, lid * 0.009f * up + 0.001f * forward, 6);
    }

    // A bent, tapering shaft. Also used for the small hooked toes and fur tufts.
    void shaft(Hide colour, Joint joint, Vec3 a, Vec3 b, float start, float end, Vec3 bend = {},
               int sides = 7) {
        const auto chord = b - a;
        const auto ref = std::abs(glm::normalize(chord).z) > 0.91f ? Vec3(1, 0, 0) : Vec3(0, 0, 1);
        const auto horizontal = glm::normalize(glm::cross(chord, ref));
        constexpr int rows = 7;
        for (int j = 0; j <= rows; ++j) {
            const float v = static_cast<float>(j) / rows;
            const auto centre = a + chord * v + bend * (4 * v * (1 - v));
            const auto axis = chord + bend * (4 - 8 * v);
            const auto vertical = glm::normalize(glm::cross(axis, horizontal));
            const float radius = start + (end - start) * v;
            for (int i = 0; i <= sides; ++i) {
                const float u = static_cast<float>(i) / sides;
                const Vec3 n = horizontal * std::cos(2 * kPi * u) + vertical * std::sin(2 * kPi * u);
                vertex(centre + radius * n, n + axis * ((start - end) / glm::dot(axis, axis)), colour, u, v,
                       {joint, joint});
                if (i && j)
                    quad(static_cast<u32>(sides + 1));
            }
        }
    }

    // The fan starts at the wrist. Both bones pivot here, so the bordering
    // digits and their membrane coincide throughout flexion.
    void web(Vec3 root, Vec3 a, Vec3 b, Vec3 bendA, Vec3 bendB, Joint left, Joint right, bool inner,
             Vec3 edge = {}) {
        constexpr int columns = 9, rows = 14;
        const auto shape = [&](float u, float v) {
            const float gather = 4 * u * (1 - u);
            const float reach = inner ? v : v * (1 - 0.075f * gather * v);
            const auto chord = a + (b - a) * u + edge * gather - root;
            const auto arch = bendA + (bendB - bendA) * u;
            const auto p = root + chord * reach + arch * (4 * reach * (1 - reach));
            const float bulge = (0.013f + 0.002f * std::sin(5 * kPi * u)) * gather * std::sin(kPi * v);
            return p + Vec3(bulge * 0.28f, 0, bulge);
        };
        for (int j = 0; j <= rows; ++j) {
            const float v = static_cast<float>(j) / rows;
            for (int i = 0; i <= columns; ++i) {
                const float u = static_cast<float>(i) / columns;
                const float at = std::max(v, 0.01f);
                const auto du = shape(u + 0.002f, at) - shape(u - 0.002f, at);
                const auto dv = shape(u, at + 0.002f) - shape(u, at - 0.002f);
                auto normal = glm::cross(du, dv);
                if (normal.z < 0)
                    normal = -normal;
                vertex(shape(u, v), normal, Membrane, u, v, {left, right, inner ? v : u});
                if (i && j)
                    quad(columns + 1, j == 1);
            }
        }
    }

    // Flared ears with a rolled rim, recessed bowl and a pointed tragus.
    void ear(float side, float length) {
        for (int j = 0; j <= 12; ++j) {
            const float v = static_cast<float>(j) / 12;
            for (int i = 0; i <= 18; ++i) {
                const float u = static_cast<float>(i) / 18;
                const float t = (u - 0.5f) * 2 * kPi;
                const float c = std::cos(t), s = std::sin(t);
                const float width = 0.052f * (1 - 0.995f * v * v) * (0.8f + 0.2f * std::sin(kPi * v));
                const float bowl = std::max(0.0f, c);
                const auto x = 0.131f - 0.043f * v + width * (0.50f * c - 0.57f * bowl * bowl * bowl);
                const auto y = side * (0.059f + v * 0.072f + 0.009f * std::sin(2 * kPi * v)) + width * s;
                const Vec3 normal(c, s * (0.50f - 1.71f * bowl * bowl), 0.12f + 0.23f * v);
                vertex({x, y, 0.666f + length * v}, normal, Ear, u, v, {Head, Head});
                if (i && j)
                    quad(19);
            }
        }
        shaft(Muzzle, Head, {0.153f, 0.073f * side, 0.661f}, {0.145f, 0.071f * side, 0.736f}, 0.018f, 0.001f,
              {0.003f, side * 0.008f, 0});
    }

    void wing(float s, float span) {
        auto& pivots = model.rig.pivots;
        const auto arm = s > 0 ? LeftArm : RightArm, thumb = s > 0 ? LeftElbow : RightElbow;
        const auto hand = s > 0 ? LeftHand : RightHand, outer = s > 0 ? LeftWing : RightWing;
        const Vec3 shoulder(0.032f, 0.067f * s, 0.564f), elbow(-0.064f, 0.217f * s, 0.639f);
        const Vec3 wrist(0.094f, 0.376f * s, 0.721f), hip(-0.145f, 0.071f * s, 0.422f);
        pivots[arm] = shoulder * model.rig.height;
        for (auto joint : {thumb, hand, outer})
            pivots[joint] = wrist * model.rig.height;
        const std::array<Vec3, 4> tip{{{0.044f, span * s, 0.652f},
                                       {-0.227f, 0.633f * s, 0.513f},
                                       {-0.312f, 0.424f * s, 0.389f},
                                       {-0.29f, 0.241f * s, 0.323f}}};
        const std::array<Joint, 4> digits{hand, hand, outer, arm};
        const std::array<Vec3, 4> bends{{{0.028f, 0, 0.032f},
                                         {0.005f, 0.026f * s, 0.02f},
                                         {0, 0.019f * s, 0.023f},
                                         {0, 0.012f * s, 0.018f}}};
        web(hip, shoulder, elbow, {}, {}, Pelvis, arm, true);
        web(hip, elbow, wrist, {}, {}, Pelvis, arm, true);
        web(hip, wrist, tip.back(), {}, {}, Pelvis, arm, true, bends.back());
        for (std::size_t i = 0; i < tip.size(); ++i) {
            if (i)
                web(wrist, tip[i - 1], tip[i], bends[i - 1], bends[i], digits[i - 1], digits[i], false);
            shaft(Ridge, digits[i], wrist, tip[i], i == 0 ? 0.013f : 0.009f, 0.0015f, bends[i]);
        }
        shaft(Coat, arm, shoulder, elbow, 0.042f, 0.022f, {}, 11);
        shaft(Ridge, arm, elbow, wrist, 0.023f, 0.013f, {}, 10);
        oval(Muzzle, arm, elbow, Vec3(0.026f), 10);
        oval(Ridge, arm, wrist, Vec3(0.021f), 10);
        shaft(Ridge, thumb, wrist, wrist + Vec3(0.054f, 0.012f * s, 0.038f), 0.012f, 0.006f);
        shaft(Ivory, thumb, wrist + Vec3(0.054f, 0.012f * s, 0.038f),
              wrist + Vec3(0.091f, 0.006f * s, 0.012f), 0.007f, 0.0008f, {0.006f, 0, 0.011f});
    }
};
} // namespace

void buildBat(Actor& actor, const core::Image& front, u32 variant) {
    const u32 kind = variant % 3;
    actor.surface.picture = hide(front, kind);
    auto& rig = actor.rig;
    const float h = rig.height;
    // The tucked claws rest on the ground with the wing tips folded back.
    rig.lyingHeight = 0.198f * h;
    rig.pivots.fill(Vec3(0));
    rig.pivots[Pelvis] = h * Vec3(0, 0, 0.493f);
    rig.pivots[Spine] = h * Vec3(-0.035f, 0, 0.48f);
    rig.pivots[Head] = h * Vec3(0.079f, 0, 0.571f);
    rig.pivots[Neck] = h * Vec3(0.163f, 0, 0.563f);
    rig.pivots[Tail] = h * Vec3(-0.165f, 0, 0.423f);
    rig.pivots[Tip] = h * Vec3(-0.229f, 0, 0.385f);
    Bat bat{actor};
    bat.pelt(Pelvis, {-0.066f, 0, 0.473f}, {0.147f, 0.093f, 0.105f}, 132);
    bat.pelt(Spine, {0.034f, 0, 0.535f}, {0.142f, 0.112f, 0.122f}, 228);
    bat.pelt(Head, {0.144f, 0, 0.62f}, {0.101f, 0.092f, 0.096f}, 184);
    bat.oval(Coat, Head, {0.211f, 0, 0.61f}, {0.058f, 0.05f, 0.046f}, 18);
    bat.oval(Black, Neck, {0.222f, 0, 0.554f}, {0.054f, 0.047f, 0.019f});
    bat.oval(Muzzle, Neck, {0.221f, 0, 0.541f}, {0.057f, 0.045f, 0.016f});
    bat.oval(Ridge, Head, {0.264f, 0, 0.613f}, {0.029f, 0.032f, 0.021f}, 18);
    bat.shaft(Coat, Tail, {-0.164f, 0, 0.43f}, {-0.23f, 0, 0.385f}, 0.033f, 0.018f);
    bat.shaft(Ridge, Tip, {-0.23f, 0, 0.385f}, {-0.32f, 0, 0.349f}, 0.019f, 0.001f);
    for (float side : {-1.0f, 1.0f}) {
        bat.ear(side, 0.142f + 0.021f * kind);
        bat.oval(Muzzle, Head, {0.236f, 0.021f * side, 0.586f}, {0.048f, 0.033f, 0.027f}, 16);
        bat.oval(Ridge, Head, {0.28f, 0.017f * side, 0.614f}, {0.014f, 0.015f, 0.012f});
        bat.oval(Black, Head, {0.293f, 0.016f * side, 0.615f}, {0.003f, 0.008f, 0.005f}, 10);
        bat.eye(side);
        bat.shaft(Ivory, Head, {0.268f, 0.029f * side, 0.575f}, {0.256f, 0.03f * side, 0.537f}, 0.008f,
                  0.0006f, {0.005f, 0, 0});
        for (int i = 0; i < 3; ++i)
            bat.shaft(Ridge, Head, {0.261f, 0.038f * side, 0.586f + 0.004f * i},
                      {0.239f - i * 0.012f, side * (0.095f + 0.007f * i), 0.56f + 0.021f * i}, 0.0012f,
                      0.00015f, {0.012f, 0, 0.005f}, 4);
        bat.wing(side, 0.721f + 0.022f * kind);
        const auto hip = side > 0 ? LeftHip : RightHip, knee = side > 0 ? LeftKnee : RightKnee,
                   foot = side > 0 ? LeftFoot : RightFoot;
        const Vec3 a(-0.145f, 0.071f * side, 0.422f), b(-0.096f, 0.111f * side, 0.344f),
            c(-0.183f, 0.115f * side, 0.294f);
        rig.pivots[hip] = a * h;
        rig.pivots[knee] = b * h;
        rig.pivots[foot] = c * h;
        bat.shaft(Coat, hip, a, b, 0.04f, 0.021f);
        bat.shaft(Ridge, knee, b, c, 0.021f, 0.013f);
        bat.oval(Muzzle, foot, c, {0.023f, 0.02f, 0.014f}, 10);
        for (int i = -1; i <= 1; ++i) {
            const Vec3 at = c + Vec3(0, 0.012f * i, 0);
            bat.shaft(Ivory, foot, at, at + Vec3(0.03f, 0.007f * i, 0.001f), 0.006f, 0.0007f,
                      {0, 0, -0.026f});
        }
    }
}

BonePalette animateBat(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    using Pose = data::MonsterPose;
    const auto ease = [](float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3 - 2 * x);
    };
    const float phase = static_cast<float>(std::clamp(seconds / std::max(0.12f, duration), 0.0, 1.0));
    const float fall = pose == Pose::Dead ? 1.0f : pose == Pose::Dying ? ease(phase) : 0;
    const float fly = 1 - fall;
    const float gate = ease(phase * 3) * ease((1 - phase) * 2.6f) * fly;
    const float bite = pose == Pose::MeleeAttack ? gate : 0, shriek = pose == Pose::RangedAttack ? gate : 0;
    const float hit = pose == Pose::Hit ? gate : 0, turn = pose == Pose::Fidget ? gate : 0;
    const bool fast = pose == Pose::Walking;
    const auto t = static_cast<float>(std::fmod(std::max(0.0, seconds), 100.0));
    const float cycle = 2 * kPi * t * (fast ? 3.6f : 2.8f);
    const float flap = std::sin(cycle) * fly, lag = std::sin(cycle - 0.92f) * fly;
    const float h = rig.height;
    BonePalette poseAt;
    poseAt.fill(glm::mat4(1));
    const auto joint = [&](Joint id, Joint parent, float roll, float pitch, float yaw) {
        auto m = glm::translate(poseAt[parent], rig.pivots[id]);
        m = glm::rotate(m, yaw, Vec3(0, 0, 1));
        m = glm::rotate(m, pitch, Vec3(0, 1, 0));
        m = glm::rotate(m, roll, Vec3(1, 0, 0));
        poseAt[id] = glm::translate(m, -rig.pivots[id]);
    };
    const float drop = rig.lyingHeight - rig.pivots[Pelvis].z;
    poseAt[Pelvis] =
        glm::translate(glm::mat4(1), Vec3(h * (0.19f * bite - 0.09f * hit), 0,
                                          drop * fall - h * (0.04f * lag + 0.09f * bite + 0.046f * hit)));
    joint(Pelvis, Pelvis, 0.21f * hit, 0.23f * bite - 0.17f * hit, 0.08f * turn);
    joint(Spine, Pelvis, 0, 0.06f * flap, 0);
    joint(Head, Spine, 0.13f * turn, 0.09f * flap - 0.23f * shriek - 0.14f * bite, 0.52f * turn);
    joint(Neck, Head, 0, 0.67f * bite + 0.86f * shriek + 0.03f * fly, 0);
    joint(Tail, Pelvis, 0, 0.16f * lag, 0.12f * flap);
    joint(Tip, Tail, 0, 0.13f * flap, 0);
    for (const float s : {-1.0f, 1.0f}) {
        const auto arm = s > 0 ? LeftArm : RightArm, thumb = s > 0 ? LeftElbow : RightElbow;
        const auto hand = s > 0 ? LeftHand : RightHand, outer = s > 0 ? LeftWing : RightWing;
        const auto hip = s > 0 ? LeftHip : RightHip, knee = s > 0 ? LeftKnee : RightKnee,
                   foot = s > 0 ? LeftFoot : RightFoot;
        // Roll the arm first. The fingers lag the upstroke, then sweep back on landing.
        const float elevation = 0.09f * fly + (fast ? 0.54f : 0.43f) * flap + 0.2f * hit - 0.075f * fall;
        joint(arm, Pelvis, s * elevation, 0, s * (0.13f * lag + 0.35f * bite + 0.72f * fall));
        joint(thumb, arm, 0, -0.32f * bite, 0);
        joint(hand, arm, s * (0.41f * lag - 0.39f * fall), 0, s * (0.16f * flap + 1.04f * fall));
        joint(outer, arm, s * (0.23f * lag - 0.1f * fall), 0, s * (0.08f * flap + 0.29f * fall));
        joint(hip, Pelvis, s * 0.12f * fly, 0.13f * flap + 0.73f * fall - 0.55f * bite, 0);
        joint(knee, hip, 0, 0.13f * lag - 0.24f * fall, 0);
        joint(foot, knee, 0, 0.33f * bite - 0.14f * flap, 0);
    }
    return poseAt;
}
} // namespace mm6r::assets
