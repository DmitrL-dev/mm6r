#include "mm6r/assets/actor.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>

#include "drake_mesh.h"

namespace mm6r::assets {
namespace {
using namespace drake;
using Pose = data::MonsterPose;
constexpr Vec3 kForward{1, 0, 0};
constexpr std::array<Colours, 3> kMarsh{{{{68, 96, 61}, {178, 158, 97}, {121, 75, 45}, {101, 119, 62}},
                                         {{52, 78, 78}, {168, 154, 111}, {142, 87, 59}, {95, 105, 94}},
                                         {{93, 58, 54}, {180, 139, 87}, {156, 100, 54}, {150, 76, 51}}}};
constexpr std::array<Colours, 3> kWater{{{{47, 88, 105}, {177, 173, 145}, {80, 133, 123}, {100, 141, 121}},
                                         {{40, 64, 90}, {165, 171, 164}, {146, 107, 69}, {133, 91, 62}},
                                         {{66, 91, 80}, {209, 184, 139}, {169, 119, 70}, {141, 133, 76}}}};
constexpr std::array<Colours, 3> kPlumes{{{{78, 65, 48}, {196, 157, 91}, {167, 62, 38}, {121, 99, 68}},
                                          {{42, 65, 68}, {196, 167, 123}, {169, 72, 42}, {75, 131, 126}},
                                          {{73, 47, 43}, {208, 177, 117}, {172, 55, 33}, {178, 104, 53}}}};

constexpr Joint slot(int i) {
    return static_cast<Joint>(i);
}

struct Animal : Mesh {
    float rank;

    Vec3& pivot(Joint joint) { return actor.rig.pivots[joint]; }
    void finish() {
        for (auto& p : actor.rig.pivots)
            p *= actor.rig.height;
    }

    void pad(u32 start) {
        for (auto i = start; i < size(); ++i) {
            auto& p = actor.surface.positions[i];
            if (p.z < actor.rig.height * 0.0025f)
                p.z = 0;
        }
    }

    // Set the cornea in a dark orbit, then bring the top lid out over
    // the eye. The bottom lid sits farther back and catches less light.
    void eye(Joint joint, Vec3 centre, float side, float width, float tilt) {
        const auto front = unit(Vec3(0.55f, side, 0.12f));
        const auto tangent = unit(Vec3(-side, 0.55f, tilt * side));
        const auto up = unit(glm::cross(front, tangent));
        const auto surface = [&](float x, float y) {
            const float h = 1 - 0.94f * x * x;
            return centre + width * (x * tangent + 0.52f * y * h * up + 0.43f * h * (1 - y * y) * front);
        };
        patch(12, 6, [&](float u, float v) {
            const float x = 2 * u - 1;
            vertex(surface(x, 2 * v - 1), Cornea, u, 0.5f + (v - 0.5f) * (1 - 0.94f * x * x), {joint});
        });
        for (float lid : {-1.0f, 1.0f}) {
            sweep(
                lid > 0 ? Plate : Pit, 6, 8,
                [&](float t) {
                    const float x = 2 * t - 1;
                    const float r = (lid > 0 ? 0.24f : 0.12f) * width * (1 - 0.5f * x * x);
                    return Ring{surface(x, lid) + up * (lid * r * 0.64f), r, r * 0.91f, {joint}};
                },
                up);
        }
    }

    // The five marsh heads have short triangular jaws. The pelagic form
    // has a longer rostrum and a backward sloping operculum.
    void jaws(Joint skull, Joint jaw, float scale, bool sea) {
        const Vec3 base = pivot(skull);
        const float length = sea ? 1.18f : 1;
        const auto at = [&](float x, float y, float z) { return base + scale * Vec3(x * length, y, z); };
        pivot(jaw) = at(0.022f, 0, -0.032f);
        const auto profile = [&](Hide material, Joint bone, auto points) {
            for (auto& r : points) {
                r.centre = at(r.centre.x, 0, r.centre.z);
                r.width *= scale;
                r.depth *= scale;
                r.skin = {bone};
            }
            loft(material, points, 16, 2, 0.42f);
        };
        profile(Scale, skull,
                std::array<Ring, 9>{{{{-0.046f, 0, 0}, 0.038f, 0.03f, {}},
                                     {{-0.02f, 0, 0.005f}, 0.076f, 0.06f, {}},
                                     {{0.022f, 0, 0.003f}, 0.096f, 0.069f, {}},
                                     {{0.064f, 0, 0.001f}, 0.086f, 0.057f, {}},
                                     {{0.114f, 0, -0.002f}, 0.062f, 0.041f, {}},
                                     {{0.149f, 0, -0.01f}, 0.048f, 0.031f, {}},
                                     {{0.186f, 0, -0.008f}, 0.039f, 0.033f, {}},
                                     {{0.207f, 0, -0.015f}, 0.028f, 0.028f, {}},
                                     {{0.219f, 0, -0.031f}, 0.003f, 0.009f, {}}}});
        profile(Plate, jaw,
                std::array<Ring, 6>{{{{0, 0, -0.035f}, 0.041f, 0.024f, {}},
                                     {{0.04f, 0, -0.048f}, 0.074f, 0.036f, {}},
                                     {{0.105f, 0, -0.061f}, 0.052f, 0.023f, {}},
                                     {{0.159f, 0, -0.063f}, 0.039f, 0.015f, {}},
                                     {{0.187f, 0, -0.057f}, 0.037f, 0.018f, {}},
                                     {{0.211f, 0, -0.048f}, 0.007f, 0.009f, {}}}});
        for (const auto bone : {jaw, skull}) {
            const float z = bone == jaw ? -0.046f : -0.035f;
            profile(Mouth, bone,
                    std::array<Ring, 4>{{{{0.029f, 0, z}, 0.055f, 0.023f, {}},
                                         {{0.081f, 0, z}, 0.063f, 0.014f, {}},
                                         {{0.158f, 0, z}, 0.037f, 0.008f, {}},
                                         {{0.202f, 0, z}, 0.023f, 0.006f, {}}}});
        }
        spur(Tongue, {jaw}, at(0.047f, 0, -0.044f), at(0.2f, 0, -0.043f), {0, 0, 0.005f}, 0.014f * scale,
             0.003f, 1.86f, 8, 8);
        for (float side : {-1.0f, 1.0f}) {
            eye(skull, at(0.076f, 0.077f * side, 0.02f), side, scale * 0.022f, 0.28f);
            spur(Plate, {skull}, at(0.111f, side * 0.049f, 0.023f), at(-0.035f, side * 0.093f, 0.069f),
                 {0, 0.012f * side, 0.013f}, scale * 0.016f, 0.001f, 1.17f, 9, 8);
            const auto pit = at(0.19f, 0.031f * side, 0.012f);
            spur(Pit, {skull}, pit, at(0.201f, 0.026f * side, 0.007f), {0, 0, 0.001f}, 0.006f * scale,
                 0.004f);
            const Ring lip[] = {{at(0.054f, 0.073f * side, -0.019f), 0.02f, 0.019f, {skull}},
                                {at(0.105f, 0.056f * side, -0.029f), 0.012f, 0.017f, {skull}},
                                {at(0.152f, 0.04f * side, -0.032f), 0.011f, 0.012f, {skull}},
                                {at(0.19f, 0.031f * side, -0.027f), 0.011f, 0.014f, {skull}},
                                {at(0.216f, 0, -0.035f), 0.008f, 0.01f, {skull}}};
            loft(Scale, lip, 8, 3);
            for (int i = 0; i < 6; ++i) {
                const float x = 0.09f + 0.02f * i;
                const float y = side * (0.055f - 0.005f * i);
                const float fang = i == 4 ? 0.043f : 0.023f;
                spur(Tooth, {skull}, at(x, y, -0.032f), at(x - 0.007f, y, -0.032f - fang), {0.003f, 0, 0},
                     0.007f * scale, 0.0003f, 0.86f, 5, 4);
                spur(Tooth, {jaw}, at(x - 0.006f, y * 0.87f, -0.055f), at(x - 0.009f, y * 0.9f, -0.038f),
                     {0.002f, 0, 0}, 0.004f * scale, 0.0003f, 0.9f, 5, 3);
            }
            const auto plate = at(0.039f, side * 0.082f, 0.008f);
            for (int i = 0; i < 4; ++i) {
                const auto reach = (sea ? 0.148f : 0.079f) + 0.018f * rank;
                const auto end = at(-reach, side * (0.113f + 0.011f * i), 0.078f - 0.044f * i);
                spur(i == 0 ? Horn : Ridge, {skull}, plate + Vec3(0, 0, 0.03f - 0.014f * i), end,
                     {0, side * 0.011f, 0.017f}, scale * 0.019f, 0.0005f, 0.71f);
                if (i && sea)
                    patch(
                        6, 8,
                        [&](float u, float v) {
                            const float r = v * (1 - 0.035f * std::sin(kPi * u));
                            const auto tip = end + scale * Vec3(0, -0.011f * side * u, 0.044f * u);
                            const auto from = plate + Vec3(0, 0, 0.03f - 0.014f * (i - u));
                            vertex(from + (tip - from) * r +
                                       Vec3(0, side * 0.011f, 0.017f) * (4 * r * (1 - r)),
                                   Membrane, u, v, {skull});
                        },
                        false, side < 0);
            }
        }
        const auto brow = at(0.002f, 0, 0.043f);
        spur(Horn, {skull}, brow, at(-0.087f, 0, 0.127f + 0.022f * rank), {0.006f, 0, 0.013f}, 0.025f * scale,
             0.0005f, 0.61f, 9, 8);
    }

    void crest(std::span<const Ring> line, int count, float length) {
        for (int i = 0; i < count; ++i) {
            const float t = (i + 0.55f) / count;
            const auto ring = sample(line, t);
            const auto axis = unit(sample(line, t + 0.004f).centre - sample(line, t - 0.004f).centre);
            const auto back = unit(glm::cross(axis, kAcross));
            const auto point = ring.centre + 0.89f * ring.depth * back;
            const float size = length * (0.8f + 0.24f * std::sin(i * 2.74f));
            spur(Ridge, ring.skin, point, point + (back - axis * 0.88f) * size, back * size * 0.22f,
                 std::min(ring.depth * 0.28f, 0.019f), 0.0004f, 0.52f, 6, 4);
        }
    }

    void hydra() {
        pivot(Pelvis) = {0, 0, 0.156f};
        pivot(Tail) = {-0.346f, 0.06f, 0.134f};
        pivot(Tip) = {-0.714f, 0.013f, 0.079f};
        const Ring torso[] = {{{-1.12f, 0.225f, 0.095f}, 0.003f, 0.006f, {Tip}},
                              {{-0.904f, 0.169f, 0.067f}, 0.027f, 0.031f, {Tip}},
                              {pivot(Tip), 0.053f, 0.052f, {Tail, Tip, 0.59f}},
                              {{-0.524f, -0.025f, 0.102f}, 0.09f, 0.088f, {Tail}},
                              {pivot(Tail), 0.137f, 0.134f, {Pelvis, Tail, 0.55f}},
                              {{-0.19f, 0.059f, 0.144f}, 0.183f, 0.151f, {Pelvis}},
                              {{-0.068f, 0.018f, 0.151f}, 0.23f, 0.162f, {Pelvis}},
                              {{0.078f, 0, 0.166f}, 0.265f, 0.17f, {Pelvis}},
                              {{0.181f, 0, 0.176f}, 0.242f, 0.146f, {Pelvis}},
                              {{0.265f, 0, 0.152f}, 0.147f, 0.091f, {Pelvis}},
                              {{0.289f, 0, 0.156f}, 0.035f, 0.034f, {Pelvis}}};
        const auto first = size();
        loft(Flank, torso, 28, 4);
        pad(first);
        crest(std::span(torso).first(7), 16, 0.054f);
        // Transverse shields over the sternum bridge the five neck roots.
        for (int i = 0; i < 8; ++i) {
            patch(22, 5, [&](float u, float v) {
                const float angle = 2.28f * (u - 0.5f);
                const float z = 0.023f + (i + v) * 0.032f;
                const float height = (z - 0.154f) / 0.151f;
                const float radius = std::sqrt(1 - height * height);
                const float lift = angle * angle;
                const float x = 0.119f + 0.188f * radius * std::cos(angle) + 0.009f * std::sin(kPi * v) -
                                0.033f * lift * lift;
                vertex({x, 0.221f * radius * std::sin(angle), z + 0.015f * lift}, Bib, u, v, {Pelvis});
            });
        }
        for (float side : {-1.0f, 1.0f}) {
            const auto paw = side > 0 ? LeftWing : RightWing;
            pivot(paw) = {0.087f, 0.193f * side, 0.173f};
            const Ring arm[] = {{pivot(paw), 0.081f, 0.086f, {Pelvis}},
                                {{0.02f, side * 0.273f, 0.162f}, 0.074f, 0.088f, {Pelvis, paw, 0.23f}},
                                {{-0.036f, side * 0.331f, 0.111f}, 0.055f, 0.063f, {Pelvis, paw, 0.52f}},
                                {{0.073f, side * 0.358f, 0.073f}, 0.05f, 0.049f, {Pelvis, paw, 0.84f}},
                                {{0.177f, side * 0.375f, 0.04f}, 0.043f, 0.037f, {paw}},
                                {{0.233f, side * 0.391f, 0.026f}, 0.069f, 0.027f, {paw}},
                                {{0.276f, side * 0.397f, 0.02f}, 0.038f, 0.017f, {paw}}};
            const auto start = size();
            loft(Scale, arm, 14, 3, 0.27f);
            for (int j = -1; j <= 1; ++j) {
                const auto from = arm[5].centre + Vec3(0, 0.036f * j, 0);
                const auto tip = from + Vec3(0.081f - 0.014f * j * j, 0.027f * j, -0.01f);
                spur(Plate, {paw}, from, tip, {0, 0, 0.006f}, 0.023f, 0.016f);
                spur(Horn, {paw}, tip, tip + Vec3(0.038f, 0.014f * j, -0.014f), {0, 0, 0.014f}, 0.014f);
            }
            pad(start);
        }

        for (int i = 0; i < 5; ++i) {
            const auto neck = slot(1 + 3 * i), skull = slot(2 + 3 * i), jaw = slot(3 + 3 * i);
            const float side = i - 2.0f, outer = std::abs(side);
            const float height = 0.826f - 0.109f * outer + 0.019f * rank + 0.022f * side;
            const Vec3 origin(0.083f + 0.013f * outer, 0.092f * side, 0.203f);
            pivot(neck) = origin;
            pivot(skull) = {0.311f + 0.026f * outer, 0.241f * side, height};
            const float muscle = 1 + 0.053f * rank - 0.08f * outer;
            const Ring column[] = {
                {origin, 0.113f * muscle, 0.114f, {Pelvis}},
                {{0.121f, side * 0.109f, 0.296f}, 0.101f * muscle, 0.101f, {Pelvis, neck, 0.34f}},
                {{0.131f, side * 0.134f, 0.337f}, 0.083f * muscle, 0.084f, {Pelvis, neck, 0.82f}},
                {{0.084f, side * 0.193f, 0.309f + (height - 0.309f) * 0.48f},
                 0.069f * muscle,
                 0.071f,
                 {neck}},
                {{0.113f, side * 0.236f, height - 0.101f}, 0.064f * muscle, 0.067f, {neck}},
                {{0.193f, side * 0.247f, height - 0.024f}, 0.058f * muscle, 0.064f, {neck, skull, 0.14f}},
                {pivot(skull), 0.051f * muscle, 0.054f, {neck, skull, 0.67f}},
                {pivot(skull) + 0.036f * kForward, 0.046f, 0.045f, {skull}}};
            loft(Flank, column, 20, 4, 0.19f);
            crest(column, 15, 0.042f + 0.006f * rank);
            jaws(skull, jaw, 1.02f - 0.074f * outer, false);
        }
    }

    void serpent() {
        pivot(Pelvis) = {0, 0, 0.121f};
        // The tail grades from a round waist into a laterally compressed
        // paddle. Each segment has a separate phase of the swimming wave.
        std::array<Ring, 11> body;
        for (int i = 0; i <= 10; ++i) {
            const float t = i / 10.0f;
            const auto bone = slot(4 + i);
            const float width = 0.006f + t * t * 0.116f;
            const float depth = 0.012f + 0.107f * t;
            pivot(bone) = {-1.366f * (1 - t), 0.081f * std::sin(8 * t) * (1 - t), depth + 0.025f * (1 - t)};
            const auto skin = Binding{i == 10 ? Pelvis : bone};
            body[i] = {pivot(bone), width, depth, skin};
        }
        const auto start = size();
        loft(Flank, body, 20, 4);
        pad(start);
        crest(body, 24, 0.037f);
        // The upper lobe is swept back. Let the leading ray follow the bend
        // of the peduncle while the fork moves with the last vertebra.
        for (int i = 0; i < 7; ++i) {
            const auto fin = [&](float u, float v) {
                const float t = (i + u) / 7.0f;
                const auto root = pivot(slot(4)) + (pivot(slot(5)) - pivot(slot(4))) * (0.73f * t);
                const float fork = std::sin(kPi * t);
                const Vec3 edge{-1.523f + 0.038f * t + 0.057f * fork, -0.071f + 0.018f * t,
                                0.013f + (0.149f + 0.018f * rank) * t * t};
                return root + (edge - root) * v + Vec3(0.013f, -0.009f, 0.026f * t) * std::sin(kPi * v);
            };
            const auto skin = [&](float u, float v) {
                return Binding{slot(4), slot(5), (i + u) * (0.73f / 7) * (1 - v)};
            };
            patch(5, 8, [&](float u, float v) {
                vertex(fin(u, v * (1 - 0.05f * std::sin(kPi * u))), Membrane, u, v, skin(u, v));
            });
            sweep(Ridge, 6, 8, [&](float v) {
                const float r = 0.006f - 0.0057f * v;
                return Ring{fin(1, v), r, r, skin(1, v)};
            });
        }
        pivot(Spine) = {0, 0, 0.142f};
        pivot(Tip) = {-0.096f, 0, 0.572f};
        pivot(Head) = {0.177f, 0, 0.821f + 0.024f * rank};
        const Ring neck[] = {{{-0.084f, 0, 0.121f}, 0.103f, 0.11f, {Pelvis}},
                             {{-0.012f, 0, 0.127f}, 0.12f, 0.119f, {Pelvis}},
                             {{0.024f, 0, 0.219f}, 0.107f, 0.108f, {Pelvis, Spine, 0.45f}},
                             {{0.01f, 0, 0.321f}, 0.098f, 0.102f, {Pelvis, Spine, 0.91f}},
                             {{-0.053f, 0, 0.439f}, 0.088f, 0.096f, {Spine}},
                             {pivot(Tip), 0.078f, 0.091f, {Spine, Tip, 0.54f}},
                             {{-0.074f, 0, 0.704f}, 0.071f, 0.081f, {Tip}},
                             {{0.012f, 0, pivot(Head).z - 0.025f}, 0.073f, 0.078f, {Tip}},
                             {{0.101f, 0, pivot(Head).z}, 0.073f, 0.081f, {Tip, Head, 0.28f}},
                             {pivot(Head), 0.072f, 0.074f, {Tip, Head, 0.69f}},
                             {pivot(Head) + 0.056f * kForward, 0.059f, 0.063f, {Head}}};
        loft(Flank, neck, 26, 5, 0.27f);
        crest(neck, 20, 0.088f + 0.015f * rank);
        jaws(Head, Neck, 1.16f, true);

        for (float side : {-1.0f, 1.0f}) {
            const auto fin = side > 0 ? LeftWing : RightWing;
            const auto root = Vec3(-0.021f, side * 0.067f, 0.382f);
            pivot(fin) = root;
            const float reach = 0.14f + 0.018f * rank;
            for (int i = 0; i < 7; ++i) {
                const auto ray = [&](float u, float v) {
                    const float f = (i + u) / 7.0f;
                    const auto origin = root + Vec3(0.049f * f, 0, -0.118f * f);
                    const auto edge = Vec3(-0.301f + 0.129f * f,
                                           side * (reach * (1 - 0.84f * f) + 0.021f * std::sin(kPi * f)),
                                           0.091f - 0.221f * f);
                    return origin + v * edge + Vec3(-0.027f, 0, 0.013f) * std::sin(kPi * v);
                };
                const auto weight = [&](float v) { return Binding{Spine, fin, ease(0, 0.69f, v)}; };
                patch(
                    5, 9,
                    [&](float u, float v) {
                        vertex(ray(u, v * (1 - 0.086f * std::sin(kPi * u))), Membrane, u, v, weight(v));
                    },
                    false, side < 0);
                sweep(
                    Ridge, 6, 9,
                    [&](float v) {
                        const float r = 0.009f - 0.008f * v;
                        return Ring{ray(0, v), r, r, weight(v)};
                    },
                    kUp);
            }
        }
    }

    void feather(Binding skin, Vec3 root, Vec3 end, Vec3 across, float breadth, float bow) {
        const auto axis = unit(end - root);
        const auto transverse = unit(across - axis * glm::dot(axis, across));
        auto normal = unit(glm::cross(transverse, axis));
        const bool flip = std::abs(normal.z) > 0.01f ? normal.z < 0 : normal.y * root.y < 0;
        if (flip)
            normal = -normal;
        patch(
            6, 9,
            [&](float u, float v) {
                const float f = 2 * u - 1;
                const float curve = std::sin(kPi * v);
                const float width =
                    breadth * (0.04f + std::sqrt(std::max(0.0f, curve)) * (0.77f + 0.23f * v));
                const auto quill = root + v * (end - root) + normal * (bow * curve);
                const auto p = quill + transverse * (f * width) + axis * (0.51f * std::abs(f) * width) -
                               normal * (width * 0.24f * std::abs(f));
                vertex(p, Membrane, u, v, skin);
            },
            false, flip);
    }

    void birdLeg(float side) {
        const auto hip = side > 0 ? LeftHip : RightHip, ankle = side > 0 ? LeftKnee : RightKnee,
                   toe = side > 0 ? LeftFoot : RightFoot;
        const float y = 0.084f * side;
        const Vec3 a(0.018f, y, 0.42f), b(-0.111f, y, 0.222f), c(0.026f, y, 0.051f);
        pivot(hip) = a;
        pivot(ankle) = b;
        pivot(toe) = c;
        const Ring thigh[] = {{a + 0.073f * kUp, 0.052f, 0.064f, {Pelvis}},
                              {a + 0.009f * kForward, 0.083f, 0.106f, {Pelvis, hip, 0.55f}},
                              {a - 0.048f * kUp, 0.079f, 0.087f, {hip}},
                              {{-0.046f, y, 0.303f}, 0.049f, 0.058f, {hip}},
                              {{-0.084f, y, 0.267f}, 0.027f, 0.036f, {hip}},
                              {b, 0.02f, 0.024f, {hip, ankle, 0.51f}},
                              {b + Vec3(0.021f, 0, -0.032f), 0.018f, 0.019f, {ankle}},
                              {c + Vec3(-0.019f, 0, 0.024f), 0.014f, 0.017f, {ankle}},
                              {c, 0.022f, 0.016f, {ankle, toe, 0.69f}},
                              {c + Vec3(0.023f, 0, -0.026f), 0.039f, 0.019f, {toe}},
                              {c + Vec3(0.047f, 0, -0.029f), 0.025f, 0.015f, {toe}}};
        loft(Scale, thigh, 14, 3);
        const auto start = size();
        for (int j = -1; j <= 2; ++j) {
            const bool back = j == 2;
            const auto base = c + Vec3(0.017f, 0, -0.026f);
            const auto tip = c + Vec3(back ? -0.078f : 0.153f - 0.031f * j * j,
                                      back ? 0.009f * side : 0.068f * j, -0.036f);
            const auto nail = tip + Vec3(back ? -0.028f : 0.039f, back ? 0 : 0.011f * j, -0.014f);
            spur(Plate, {toe}, base, tip, {0, 0, -0.004f}, 0.021f, 0.014f, 0.86f, 8, 7);
            spur(Horn, {toe}, tip, nail, {0, 0, 0.013f}, 0.013f, 0.0006f, 0.73f);
        }
        pad(start);
        for (int j = 0; j < 7; ++j) {
            const auto p = b + (c - b) * (0.16f + j * 0.109f);
            spur(Ridge, {ankle}, p + Vec3(0.006f, 0, 0.015f), p + Vec3(0.017f, 0, 0.005f), {}, 0.014f,
                 0.011f);
        }
        spur(Horn, {ankle}, b + Vec3(0.039f, 0, -0.055f), b + Vec3(-0.054f, 0.019f * side, -0.023f),
             {0, 0, -0.019f}, 0.013f);
        for (int i = 0; i < 9; ++i) {
            const float f = i / 8.0f;
            feather({hip}, a + Vec3(0.045f - 0.09f * f, 0.067f * side, -0.016f),
                    a + Vec3(-0.014f - 0.123f * f, 0.057f * side, -0.111f - 0.036f * f), kForward, 0.031f,
                    0.014f);
        }
    }

    void birdWing(float side) {
        const auto shoulder = side > 0 ? LeftArm : RightArm, elbow = side > 0 ? LeftElbow : RightElbow,
                   wrist = side > 0 ? LeftHand : RightHand, wing = side > 0 ? LeftWing : RightWing;
        const auto at = [&](float x, float y, float z) { return Vec3(x, y * side, z); };
        const Vec3 a = at(0.066f, 0.103f, 0.525f), b = at(-0.075f, 0.255f, 0.59f),
                   c = at(0.041f, 0.426f, 0.684f);
        pivot(shoulder) = a;
        pivot(elbow) = b;
        pivot(wrist) = c;
        pivot(wing) = c;
        const Ring arm[] = {{a, 0.066f, 0.076f, {Pelvis, shoulder, 0.42f}},
                            {(a + b) * 0.5f, 0.061f, 0.066f, {shoulder}},
                            {b, 0.045f, 0.056f, {shoulder, elbow, 0.52f}},
                            {(b + c) * 0.5f, 0.043f, 0.046f, {elbow}},
                            {c, 0.03f, 0.042f, {elbow, wrist, 0.56f}},
                            {at(-0.017f, 0.529f, 0.688f), 0.021f, 0.025f, {wrist}},
                            {at(-0.11f, 0.63f, 0.643f), 0.003f, 0.006f, {wrist}}};
        loft(Plate, arm, 14, 3);
        spur(Horn, {wrist}, c, c + Vec3(0.075f, 0.04f * side, 0.057f), {0, 0, 0.026f}, 0.016f);
        // Hand primaries fan around the wrist. Secondaries nest underneath
        // and shift with the ulna, while the coverts conceal the joint.
        for (int i = 0; i < 12; ++i) {
            const float t = i / 11.0f;
            const auto end = at(-0.134f - 0.344f * t, 0.828f + 0.036f * rank - 0.356f * t,
                                0.696f - 0.241f * t + 0.038f * std::sin(6 * t));
            const Vec3 start = c + at(-0.078f, 0.135f, -0.016f) * (1 - t);
            feather({wrist, wing, 0.1f + 0.9f * t}, start, end, at(1, 0.61f, 0), 0.062f, 0.043f);
        }
        for (int i = 0; i < 14; ++i) {
            const float t = i / 13.0f;
            const auto base = b + (c - b) * t;
            const auto end =
                at(-0.411f - 0.081f * std::sin(t * kPi), 0.139f + 0.366f * t, 0.363f + 0.114f * t);
            feather({shoulder, elbow, t}, base, end, at(0, 1, 0), 0.069f, 0.05f);
        }
        for (int i = 0; i < 10; ++i) {
            const float t = i / 9.0f;
            const auto from = c + at(-0.023f * t, 0.012f, 0.019f);
            const auto to = at(-0.301f - 0.142f * t, 0.611f - 0.229f * t, 0.516f - 0.079f * t);
            feather({elbow, wrist, 1 - t}, from, to, at(0, 1, 0), 0.065f, 0.021f);
        }
        for (int row = 0; row < 3; ++row) {
            for (int i = 0; i < 14; ++i) {
                const float u = i / 13.0f;
                const Vec3 from = a + (c - a) * u + at(-0.06f * std::sin(u * kPi), 0, 0.045f - 0.012f * u);
                const Vec3 to =
                    from + at(-0.133f - 0.078f * row, 0.051f + 0.144f * u, -0.023f - 0.046f * row);
                feather({shoulder, wrist, ease(0.19f, 0.94f, u)}, from, to, at(0, 1, 0), 0.05f, 0.024f);
            }
        }
    }

    void cockatrice() {
        pivot(Pelvis) = {0, 0, 0.455f};
        pivot(Spine) = {0.124f, 0, 0.51f};
        pivot(Head) = {0.233f, 0, 0.803f};
        pivot(Neck) = {0.249f, 0, 0.773f};
        pivot(Tail) = {-0.241f, 0, 0.506f};
        pivot(Tip) = {-0.582f, 0.09f, 0.427f};
        const Ring spine[] = {{{-0.98f, 0.117f, 0.63f}, 0.003f, 0.004f, {Tip}},
                              {{-0.88f, -0.023f, 0.462f}, 0.019f, 0.027f, {Tip}},
                              {{-0.697f, 0.027f, 0.384f}, 0.034f, 0.036f, {Tip}},
                              {pivot(Tip), 0.038f, 0.047f, {Tail, Tip, 0.51f}},
                              {{-0.41f, 0.057f, 0.51f}, 0.05f, 0.056f, {Tail}},
                              {pivot(Tail), 0.068f, 0.069f, {Pelvis, Tail, 0.48f}},
                              {{-0.133f, 0, 0.473f}, 0.115f, 0.127f, {Pelvis}},
                              {{-0.041f, 0, 0.452f}, 0.136f, 0.147f, {Pelvis}},
                              {{0.089f, 0, 0.434f}, 0.142f, 0.163f, {Pelvis}},
                              {{0.178f, 0, 0.476f}, 0.115f, 0.13f, {Pelvis, Spine, 0.18f}},
                              {{0.179f, 0, 0.573f}, 0.09f, 0.087f, {Pelvis, Spine, 0.69f}},
                              {{0.156f, 0, 0.692f}, 0.067f, 0.072f, {Spine}},
                              {{0.184f, 0, 0.774f}, 0.066f, 0.075f, {Spine, Head, 0.42f}},
                              {pivot(Head), 0.075f, 0.082f, {Head}},
                              {{0.284f, 0, 0.812f}, 0.057f, 0.063f, {Head}},
                              {{0.312f, 0, 0.797f}, 0.009f, 0.023f, {Head}}};
        loft(Flank, spine, 24, 4);
        crest(std::span(spine).first(6), 12, 0.048f);
        const Ring bill[] = {{{0.272f, 0, 0.811f}, 0.057f, 0.043f, {Head}},
                             {{0.314f, 0, 0.809f}, 0.055f, 0.039f, {Head}},
                             {{0.353f, 0, 0.802f}, 0.035f, 0.026f, {Head}},
                             {{0.381f, 0, 0.781f}, 0.016f, 0.017f, {Head}},
                             {{0.384f, 0, 0.748f}, 0.002f, 0.003f, {Head}}};
        loft(Horn, bill, 18, 4, 0.52f);
        const Ring lower[] = {{{0.231f, 0, 0.777f}, 0.05f, 0.026f, {Neck}},
                              {{0.292f, 0, 0.753f}, 0.045f, 0.022f, {Neck}},
                              {{0.333f, 0, 0.752f}, 0.032f, 0.015f, {Neck}},
                              {{0.371f, 0, 0.766f}, 0.004f, 0.005f, {Neck}}};
        loft(Horn, lower, 16, 3);
        spur(Tongue, {Neck}, lower[0].centre, lower[2].centre + 0.013f * kUp, {0, 0, -0.002f}, 0.021f, 0.009f,
             1.69f);
        for (int i = 0; i < 6; ++i) {
            const auto p = pivot(Head) + Vec3(0.041f - 0.024f * i, 0, 0.046f);
            const float rise = 0.083f + 0.055f * std::sin(0.61f * i) + 0.024f * rank;
            spur(Ridge, {Head}, p, p + Vec3(-0.043f - 0.029f * i, 0, rise), {0.033f, 0, 0.028f}, 0.033f,
                 0.001f, 0.41f, 10, 9);
        }
        for (float side : {-1.0f, 1.0f}) {
            birdLeg(side);
            birdWing(side);
            for (int row = 0; row < 2; ++row) {
                for (int i = 0; i < 9; ++i) {
                    const float t = (i + 0.45f * row) / 9.0f;
                    const float flare = std::sin(i * 2.17f + row);
                    const float y = (0.017f + 0.103f * t) * side;
                    const Vec3 from(0.201f - 0.087f * t * t, y * 0.84f, 0.629f - 0.077f * row - 0.027f * t);
                    const Vec3 to(0.31f - 0.148f * t * t - 0.018f * row, y * (1.14f + 0.15f * row),
                                  0.503f - 0.084f * row - 0.049f * t + 0.013f * flare);
                    feather({Pelvis, Spine, 0.56f - 0.37f * row}, from, to, kAcross, 0.031f + 0.004f * flare,
                            0.041f - 0.009f * row);
                }
            }
            eye(Head, {0.263f, 0.067f * side, 0.822f}, side, 0.021f, 0.176f);
            spur(Pit, {Head}, {0.318f, side * 0.051f, 0.824f}, {0.334f, side * 0.043f, 0.821f}, {}, 0.006f,
                 0.003f);
            spur(Ridge, {Head}, {0.291f, 0.045f * side, 0.834f}, {0.144f, side * 0.119f, 0.865f},
                 {0, 0.016f * side, 0.019f}, 0.018f);
            spur(Ridge, {Neck}, {0.252f, 0.029f * side, 0.759f}, {0.211f, 0.044f * side, 0.641f},
                 {0.039f, 0, -0.016f}, 0.025f, 0.004f, 0.73f, 10, 9);
            for (int i = 0; i < 15; ++i) {
                const float f = i / 14.0f;
                feather({Spine, Head, 0.47f}, {0.216f - 0.071f * f, side * 0.053f, 0.783f - 0.091f * f},
                        {0.048f - 0.093f * f, side * (0.108f + 0.043f * f), 0.754f - 0.227f * f}, kUp, 0.039f,
                        0.021f);
                feather({Pelvis, Tail, 0.81f}, {-0.164f, 0.031f * side, 0.503f},
                        {-0.638f + 0.166f * f, side * (0.052f + 0.175f * f), 0.548f + 0.221f * f}, kUp,
                        0.043f, 0.081f);
            }
        }
    }
};

struct Performance {
    const Rig& rig;
    BonePalette bones;
    float phase, step, time, fall, alive, wind, bite, cast, hit, look;
    bool moving;
    Performance(const Rig& model, Pose state, double seconds, float duration) : rig(model) {
        bones.fill(glm::mat4(1));
        const auto clock = std::max(0.0, seconds);
        const double period = duration > 0 && std::isfinite(duration) ? duration : 0.93;
        time = static_cast<float>(std::fmod(clock, 600.0));
        phase = static_cast<float>(std::min(1.0, clock / period));
        moving = state == Pose::Walking;
        step = moving ? static_cast<float>(std::fmod(clock, period) / period) : 0;
        fall = state == Pose::Dead ? 1 : state == Pose::Dying ? ease(0.04f, 0.91f, phase) : 0;
        alive = 1 - fall;
        const auto pulse = [&](Pose pose, float a, float b, float c) {
            return state == pose ? ease(a, b, phase) * (1 - ease(c, 1, phase)) : 0;
        };
        wind = pulse(Pose::MeleeAttack, 0, 0.17f, 0.22f) * (1 - ease(0.22f, 0.41f, phase));
        bite = pulse(Pose::MeleeAttack, 0.18f, 0.45f, 0.54f);
        cast = pulse(Pose::RangedAttack, 0, 0.43f, 0.65f);
        hit = pulse(Pose::Hit, 0, 0.16f, 0.26f);
        look = pulse(Pose::Fidget, 0, 0.46f, 0.57f);
    }

    void turn(Joint j, Joint parent, float roll, float pitch, float yaw) {
        const auto p = rig.pivots[j];
        auto m = glm::translate(bones[parent], p);
        m = glm::rotate(m, yaw, kUp);
        m = glm::rotate(m, pitch, kAcross);
        m = glm::rotate(m, roll, kForward);
        bones[j] = glm::translate(m, -p);
    }

    // Sweep the head into the strike and counter-rotate the skull to keep
    // the bite directed forward. The outer heads have shorter necks and
    // take a separate path to the floor.
    void reach(Joint neck, Joint skull, Joint jaw, float side, bool sea) {
        const auto delta = rig.pivots[sea ? Tip : skull] - rig.pivots[neck];
        const float radius = std::hypot(delta.x, delta.z);
        const float clearance = rig.height * (sea ? 0.218f : 0.112f);
        const float collapse =
            std::atan2(delta.z, delta.x) + std::asin((rig.pivots[neck].z - clearance) / radius);
        const float wave = alive * std::sin(time * (moving ? 4.7f : 2.03f) + side * 1.31f);
        const float drift = alive * std::cos(time * 1.33f + side * 1.94f);
        const float forward = sea ? bite : bite * (1 - 0.41f * std::abs(side));
        const float pitch = collapse * fall + (sea ? 0.87f : 0.67f) * forward - 0.24f * wind - 0.21f * hit -
                            0.16f * cast + 0.071f * wave;
        const float pan =
            0.13f * drift + look * (0.47f - 0.18f * side) + side * (0.095f * fall + 0.064f * cast);
        turn(neck, Pelvis, 0.046f * wave + side * 0.053f * look, pitch, pan);
        // The long sea neck curves in two directions. Settle its middle
        // bend first, then lay the upper section and skull along the surface.
        float bend = 0;
        if (sea) {
            const auto upper = rig.pivots[skull] - rig.pivots[Tip];
            const auto target = std::atan2(upper.z, upper.x) +
                                std::asin((clearance - 0.132f * rig.height) / std::hypot(upper.x, upper.z));
            bend = (target - collapse) * fall + 0.114f * drift - 0.26f * forward;
            turn(Tip, neck, 0, bend, -0.08f * wave);
        }
        turn(skull, sea ? Tip : neck, 0.134f * look + 0.094f * fall,
             -pitch - bend + 0.23f * forward - 0.19f * cast + 0.035f * drift,
             0.11f * wave + 0.18f * look + 0.087f * side);
        turn(jaw, skull, 0,
             0.068f * alive + 0.038f * wave + 0.29f * wind +
                 bite * (0.68f - 0.102f * std::abs(side)) * (1 - ease(0.49f, 0.65f, phase)) + 0.79f * cast +
                 0.22f * hit,
             0);
    }

    BonePalette hydra() {
        const float wave = moving ? 2 * kPi * step : 1.71f * time;
        const float sway = alive * std::sin(wave);
        bones[Pelvis] =
            glm::translate(glm::mat4(1), rig.height * Vec3(0.076f * bite - 0.062f * hit, 0.019f * sway, 0));
        turn(Pelvis, Pelvis, 0, 0, 0.041f * sway + 0.036f * look);
        turn(Tail, Pelvis, 0, 0, 0.13f * sway + 0.21f * fall);
        turn(Tip, Tail, 0, 0, 0.37f * alive * std::sin(wave - 1.17f) - 0.41f * fall);
        for (int i = 0; i < 5; ++i)
            reach(slot(1 + 3 * i), slot(2 + 3 * i), slot(3 + 3 * i), i - 2.0f, false);
        for (float side : {-1.0f, 1.0f}) {
            const float cycle = std::fmod(step + (side > 0 ? 0 : 0.5f), 1.0f);
            const float travel = moving ? rig.stride * (0.32f - cycle + ease(0.64f, 1, cycle)) : 0;
            const auto arc = moving ? std::sin(kPi * std::max(0.0f, cycle - 0.64f) / 0.36f) : 0;
            const auto offset = Vec3(travel, side * rig.height * (0.054f * fall + 0.02f * arc),
                                     rig.height * 0.048f * arc * arc);
            const auto paw = side > 0 ? LeftWing : RightWing;
            bones[paw] = glm::translate(glm::mat4(1), offset);
            turn(paw, paw, 0, 0, side * 0.41f * fall);
        }
        return bones;
    }

    BonePalette serpent() {
        const float wave = time * (moving ? 5.23f : 1.77f);
        const float sway = alive * std::sin(wave);
        turn(Pelvis, Pelvis, 0, 0, 0.051f * sway + 0.038f * look);
        reach(Spine, Head, Neck, 0, true);
        auto parent = Pelvis;
        for (int i = 9; i >= 0; --i) {
            const float curl = alive * std::sin(wave - 0.76f * (9 - i));
            turn(slot(4 + i), parent, 0, 0, (moving ? 0.126f : 0.069f) * curl + 0.055f * fall);
            parent = slot(4 + i);
        }
        for (float s : {-1.0f, 1.0f})
            turn(s > 0 ? LeftWing : RightWing, Spine, s * (0.25f * sway + 0.38f * cast), 0.13f * sway,
                 s * (0.12f * sway - 0.82f * fall));
        return bones;
    }

    // Two-link digitigrade leg in the sagittal plane. The ankle folds
    // backward as the supporting toes drive the body past the contact.
    void birdStep(float side) {
        const auto hip = side > 0 ? LeftHip : RightHip, heel = side > 0 ? LeftKnee : RightKnee,
                   toe = side > 0 ? LeftFoot : RightFoot;
        const auto a = rig.pivots[hip], b = rig.pivots[heel], c = rig.pivots[toe];
        const float h = rig.height;
        const float t = std::fmod(step + (side > 0 ? 0 : 0.5f), 1.0f);
        const float travel = moving ? rig.strideLength() * (0.31f - t + ease(0.62f, 1, t)) : 0;
        const float arc = moving ? std::sin(kPi * std::max(0.0f, t - 0.62f) / 0.38f) : 0;
        const Vec3 support = c + Vec3(travel - 0.13f * h * fall, 0, 0.067f * h * arc * arc);
        const Vec3 root = Vec3(bones[Pelvis] * Vec4(a, 1));
        const float x = support.x - root.x, down = root.z - support.z;
        const float thigh = glm::length(b - a), shin = glm::length(c - b);
        const float cosine = (x * x + down * down - thigh * thigh - shin * shin) / (2 * thigh * shin);
        const float angle = std::acos(std::clamp(cosine, -1.0f, 1.0f));
        const float aim =
            std::atan2(x, down) - std::atan2(shin * std::sin(angle), thigh + shin * std::cos(angle));
        const float upper = std::atan2(b.x - a.x, a.z - b.z) - aim;
        const float lower = std::atan2(c.x - b.x, b.z - c.z) - aim - angle;
        const auto joint = root + Vec3(std::sin(aim), 0, -std::cos(aim)) * thigh;
        const auto link = [](Vec3 from, Vec3 to, float pitch) {
            auto m = glm::translate(glm::mat4(1), to);
            m = glm::rotate(m, pitch, kAcross);
            return glm::translate(m, -from);
        };
        bones[hip] = link(a, root, upper);
        bones[heel] = link(b, joint, lower);
        bones[toe] = link(c, support, arc * arc * (0.87f - t) * 1.18f);
    }

    BonePalette cockatrice() {
        const float gait = 2 * kPi * step;
        const float breath = alive * std::sin(2.8f * time);
        const float beat = alive * std::sin((moving ? 7.2f : 4.4f) * time);
        const float bob = moving ? 0.019f * std::sin(2 * gait) : 0;
        const auto offset = Vec3(0.067f * bite - 0.038f * hit - 0.052f * fall, 0,
                                 0.008f * breath + bob - 0.058f * bite - 0.031f * hit - 0.232f * fall);
        bones[Pelvis] = glm::translate(glm::mat4(1), offset * rig.height);
        const float pitch = 0.16f * bite - 0.069f * cast + 0.021f * breath;
        turn(Pelvis, Pelvis, 0, pitch, 0);
        const float nod = 0.76f * bite - 0.19f * cast - 0.27f * hit + 0.045f * beat + 1.51f * fall;
        turn(Spine, Pelvis, 0.15f * look, nod, 0.42f * look + 0.22f * fall);
        turn(Head, Spine, 0.11f * fall, -nod + 0.36f * bite - 0.12f * cast + 0.048f * breath,
             0.24f * look + 0.074f * alive * std::sin(1.83f * time) + 0.19f * fall);
        turn(Neck, Head, 0, 0.031f * alive + 0.61f * cast + 0.47f * bite + 0.14f * hit, 0);
        turn(Tail, Pelvis, 0, 0.035f * beat - 0.139f * fall, 0.099f * breath);
        turn(Tip, Tail, 0, 0.068f * beat - 0.27f * fall, 0.29f * beat + 0.22f * fall);
        for (float side : {-1.0f, 1.0f}) {
            birdStep(side);
            const auto arm = side > 0 ? LeftArm : RightArm, elbow = side > 0 ? LeftElbow : RightElbow,
                       wrist = side > 0 ? LeftHand : RightHand, wing = side > 0 ? LeftWing : RightWing;
            const float spread = 0.66f * cast + 0.22f * bite + 0.14f * hit;
            turn(arm, Pelvis, side * (spread + 0.13f * beat - 0.43f * fall), 0,
                 side * (0.23f * alive + 0.16f * fall));
            turn(elbow, arm, side * 0.09f * breath, 0, side * (0.19f * alive - 0.15f * cast));
            turn(wrist, elbow, side * (-0.18f * beat - 0.095f * fall), 0,
                 side * (0.17f * alive + 0.36f * fall));
            turn(wing, wrist, side * 0.091f * breath, 0, side * (0.21f * alive - 0.27f * cast));
        }
        return bones;
    }
};

Animal prepare(Actor& actor, const core::Image& front, u32 variant, const std::array<Colours, 3>& dyes,
               float stride, bool feathers = false) {
    auto& rig = actor.rig;
    rig.variant = variant % 3;
    rig.height = static_cast<float>(front.height());
    rig.stride = rig.height * stride;
    rig.pivots.fill(Vec3(0));
    actor.surface.picture = hide(dyes[rig.variant], feathers);
    return {{actor}, static_cast<float>(rig.variant)};
}
} // namespace

void buildHydra(Actor& actor, const core::Image& front, u32 variant) {
    auto animal = prepare(actor, front, variant, kMarsh, 0.346f);
    animal.hydra();
    animal.finish();
}

void buildSerpent(Actor& actor, const core::Image& front, u32 variant) {
    auto animal = prepare(actor, front, variant, kWater, 0);
    animal.serpent();
    animal.finish();
}

void buildCockatrice(Actor& actor, const core::Image& front, u32 variant) {
    auto animal = prepare(actor, front, variant, kPlumes, 0.401f, true);
    animal.cockatrice();
    animal.finish();
}

BonePalette animateHydra(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    return Performance(rig, pose, seconds, duration).hydra();
}
BonePalette animateSerpent(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    return Performance(rig, pose, seconds, duration).serpent();
}
BonePalette animateCockatrice(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    return Performance(rig, pose, seconds, duration).cockatrice();
}
} // namespace mm6r::assets
