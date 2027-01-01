#include "mm6r/assets/actor.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>

namespace mm6r::assets {
namespace {
constexpr float kTau = 2 * std::numbers::pi_v<float>;
constexpr Joint kJaw = LeftWing;
constexpr Joint kTailEnd = RightWing;
enum Material : u32 { Coat, Face, Ear, TailSkin, Paw, Nose, Eye, Iris, Enamel, Whisker, Mouth, Glint };

float ease(float a, float b, float value) {
    const float t = std::clamp((value - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// Axial guard hairs, lighter flanks, pale undercoat and banded tail skin.
// The seam of each pelt runs down the belly.
core::Image pelt(u32 variant) {
    constexpr std::array<Vec3, 3> backs{Vec3(77, 58, 44), Vec3(75, 76, 73), Vec3(46, 40, 40)};
    constexpr std::array<Vec3, 3> bellies{Vec3(157, 140, 112), Vec3(184, 176, 157), Vec3(116, 94, 81)};
    const auto back = backs[variant % 3], belly = bellies[variant % 3];
    core::Image image(512, 512);
    u32 noise = 653u;
    const auto channel = [](float v) { return static_cast<u8>(std::clamp(v, 0.0f, 255.0f)); };
    for (u32 y = 0; y < 512; ++y) {
        for (u32 x = 0; x < 512; ++x) {
            noise = 1664525u * noise + 1013904223u;
            const float grain = static_cast<float>(noise >> 16) / 65536 - 0.5f;
            Vec3 c;
            if (y < 256) {
                const float u = std::clamp((x % 256 - 4.0f) / 247, 0.0f, 1.0f);
                const float v = std::clamp((y - 4.0f) / 247, 0.0f, 1.0f);
                // Uneven guard hairs in staggered whorls. End individual
                // strokes before the next row instead of striping the coat.
                const auto tuft = [&](float density, float length) {
                    const float s =
                        density * u + std::sin(16 * v + 8 * u) + 0.57f * std::sin(45 * u - 26 * v);
                    const auto column = static_cast<u32>(s + 16);
                    const float row = length * v + 0.37f * column;
                    u32 id = column * 1664525u ^ static_cast<u32>(row) * 2654435761u;
                    id = (id ^ (id >> 16)) * 2246822519u;
                    float t = row - std::floor(row);
                    return (static_cast<float>(id >> 16) / 32768 - 1) * 4 * t * (1 - t);
                };
                const float hair = tuft(220, 18) * 0.54f + tuft(89, 11) * 0.31f + tuft(37, 7) * 0.15f;
                const float flank = ease(0.235f, 0.48f, std::abs(u - 0.5f) + hair * 0.047f);
                const float tip = x >= 256 ? 0.45f * ease(0.68f, 1, v) : 0;
                const float pale = flank + (1 - flank) * tip;
                c = (back * (1 - pale) + belly * pale) * (0.96f + 0.64f * hair + 0.31f * grain);
            } else {
                const float u = (x % 100) / 100.0f, v = ((y - 256) % 100) / 100.0f;
                const float vein = std::sin(kTau * (u * 6 + 0.06f * std::sin(12 * v)));
                switch (2 + x / 100 + (y - 256) / 100 * 5) {
                case Ear:
                    c = Vec3(188, 104, 98) * (0.72f + 0.44f * std::sin(4.7f * v) + 0.08f * vein);
                    break;
                case TailSkin:
                    c = Vec3(158, 102, 89) * (0.9f + 0.15f * std::sin(27 * kTau * v + 0.32f * vein));
                    break;
                case Paw:
                    c = Vec3(150, 100, 90) * (0.84f + 0.17f * v);
                    break;
                case Nose:
                    c = Vec3(135, 66, 64);
                    break;
                case Eye:
                    c = Vec3(13, 8, 8);
                    break;
                case Iris:
                    c = variant % 3 == 2 ? Vec3(82, 33, 20) : Vec3(54, 30, 17);
                    break;
                case Enamel:
                    c = Vec3(227, 190, 128);
                    break;
                case Whisker:
                    c = Vec3(172, 151, 130);
                    break;
                case Mouth:
                    c = Vec3(48, 19, 20);
                    break;
                default:
                    c = Vec3(255, 243, 210);
                    break;
                }
                c *= 1 + grain * 0.12f;
            }
            image.at(x, y) = {channel(c.x), channel(c.y), channel(c.z), 255};
        }
    }
    return image;
}

struct Ring {
    float x, y, z, width, height;
    Binding bone;
};

struct Rat {
    Actor& actor;

    // Circumferential and longitudinal tangents give smooth normals across
    // the duplicated UV seam, including the fold inside each ear.
    template <class Sample>
    void surface(Material material, int rows, int sides, Sample sample, bool legFur = false) {
        auto& mesh = actor.surface;
        const auto first = static_cast<u32>(mesh.positions.size());
        const auto step = static_cast<u32>(sides + 1);
        const bool fur = material == Coat || material == Face;
        const float tile = fur ? 256.0f : 100.0f;
        const float left = static_cast<float>(fur ? material * 256u : (material - 2) % 5 * 100u);
        const float top = static_cast<float>(fur ? 0u : 256u + (material - 2) / 5 * 100u);
        for (int j = 0; j <= rows; ++j) {
            const float v = static_cast<float>(j) / rows;
            for (int i = 0; i <= sides; ++i) {
                const float u = static_cast<float>(i) / sides;
                const float t = kTau * ((i == sides ? 0.0f : u) - 0.25f);
                auto [p, b] = sample(j, v, std::cos(t), std::sin(t));
                b.roughness = material == Eye || material == Iris ? 0.17f
                              : material == Nose                  ? 0.34f
                              : fur                               ? 0.94f
                                                                  : 0.64f;
                const auto k = static_cast<u32>(mesh.positions.size());
                mesh.positions.push_back(p * actor.rig.height);
                mesh.normals.emplace_back(0.f);
                // Only the underside of the trunk carries the pale bib.
                // Both outer sides of the legs meet the dark flank.
                const float across = legFur ? 0.22f + u * 0.56f : u;
                mesh.uvs.emplace_back((left + 4 + (tile - 9) * across) / 512,
                                      (top + 4 + (tile - 9) * v) / 512);
                actor.skin.push_back(b);
                if (i && j)
                    mesh.indices.insert(mesh.indices.end(),
                                        {k - step - 1, k - step, k, k - step - 1, k, k - 1});
            }
        }
        for (int j = 0; j <= rows; ++j) {
            for (int i = 0; i <= sides; ++i) {
                const auto k = first + j * step + i;
                const Vec3 around = mesh.positions[i == sides ? k - sides + 1 : k + 1] -
                                    mesh.positions[i ? k - 1 : k + sides - 1];
                const Vec3 along =
                    mesh.positions[j == rows ? k : k + step] - mesh.positions[j ? k - step : k];
                const Vec3 n = glm::cross(around, along);
                mesh.normals[k] = glm::dot(n, n) > 1e-24f ? glm::normalize(n) : Vec3(0, 0, 1);
            }
        }
    }

    void loft(Material mat, std::initializer_list<Ring> rings, int sides, bool vertical = false) {
        surface(
            mat, static_cast<int>(rings.size()) - 1, sides,
            [&](int j, float, float c, float s) {
                const auto& r = rings.begin()[j];
                const Vec3 section =
                    vertical ? Vec3(r.width * c, r.height * s, 0) : Vec3(0, r.width * c, r.height * s);
                return std::pair{Vec3(r.x, r.y, r.z) + section, r.bone};
            },
            vertical && mat == Coat);
    }

    void oval(Material mat, Joint bone, Vec3 centre, Vec3 size, int sides = 12) {
        surface(mat, sides / 2, sides, [&](int, float v, float c, float s) {
            const float t = (v - 0.5f) * 3.14f, r = std::cos(t);
            return std::pair{centre + size * Vec3(std::sin(t), r * c, r * s), Binding{bone, bone}};
        });
    }

    void taper(Material mat, Joint bone, Vec3 a, Vec3 control, Vec3 b, float radius, int rows) {
        const Vec3 axis = glm::normalize(b - a);
        const Vec3 x = glm::normalize(glm::cross(Vec3(0, 0, 1), axis)), y = glm::cross(axis, x);
        surface(mat, rows, 6, [&](int, float v, float c, float s) {
            const float w = 1 - v;
            const Vec3 p = a * w * w + control * (2 * v * w) + b * v * v;
            return std::pair{p + radius * (1 - 0.95f * v) * (c * x + s * y), Binding{bone, bone}};
        });
    }

    void head() {
        loft(Face,
             {{0.29f, 0, 0.56f, 0.11f, 0.12f, {Spine, Neck, 0.6f}},
              {0.41f, 0, 0.56f, 0.226f, 0.238f, {Neck, Head, 0.28f}},
              {0.53f, 0, 0.54f, 0.248f, 0.25f, {Neck, Head, 0.84f}},
              {0.64f, 0, 0.526f, 0.228f, 0.224f, {Head}},
              {0.73f, 0, 0.495f, 0.194f, 0.18f, {Head}},
              {0.81f, 0, 0.462f, 0.155f, 0.132f, {Head}},
              {0.9f, 0, 0.43f, 0.128f, 0.098f, {Head}},
              {0.98f, 0, 0.412f, 0.087f, 0.065f, {Head}},
              {1.025f, 0, 0.409f, 0.031f, 0.036f, {Head}}},
             32);
        oval(Mouth, kJaw, {0.846f, 0, 0.335f}, {0.156f, 0.111f, 0.045f}, 20);
        oval(Face, kJaw, {0.797f, 0, 0.306f}, {0.176f, 0.121f, 0.052f}, 20);
        oval(Nose, Head, {1.023f, 0, 0.411f}, {0.046f, 0.071f, 0.047f}, 22);
        for (float side : {-1.0f, 1.0f}) {
            // A recessed, forward-facing concha, rolled rim and convex outer shell.
            surface(Ear, 18, 28, [&](int, float v, float c, float s) {
                const float radius = std::max(0.002f, std::sin(v * kTau * 0.5f));
                const float y = 0.194f + 0.127f * c * radius - 0.037f * s * side * radius;
                const float z = 0.737f - 0.166f * s * side * radius;
                const float x = 0.476f - 0.42f * (z - 0.737f) + 0.43f * (y - 0.194f) +
                                0.055f * std::cos(v * kTau * 0.5f) +
                                0.058f * ease(0.24f, 0.46f, v) * (1 - ease(0.46f, 0.70f, v));
                return std::pair{Vec3(x, side * y, z), Binding{Head, Head}};
            });
            oval(Face, Head, {0.719f, side * 0.149f, 0.572f}, {0.096f, 0.062f, 0.091f}, 18);
            oval(Eye, Head, {0.74f, side * 0.184f, 0.579f}, {0.055f, 0.042f, 0.046f}, 24);
            oval(Iris, Head, {0.759f, side * 0.205f, 0.581f}, {0.034f, 0.022f, 0.034f}, 20);
            oval(Eye, Head, {0.766f, side * 0.212f, 0.581f}, {0.026f, 0.019f, 0.028f}, 20);
            oval(Glint, Head, {0.777f, side * 0.226f, 0.593f}, {0.005f, 0.004f, 0.005f}, 8);
            oval(Mouth, Head, {1.055f, side * 0.034f, 0.42f}, {0.012f, 0.018f, 0.01f});
            oval(Face, Head, {0.918f, side * 0.071f, 0.398f}, {0.092f, 0.068f, 0.068f}, 18);
            taper(Enamel, Head, {0.979f, side * 0.021f, 0.364f}, {1.01f, side * 0.021f, 0.304f},
                  {0.974f, side * 0.016f, 0.271f}, 0.025f, 6);
            for (int i = 0; i < 7; ++i) {
                const float n = static_cast<float>(i) - 3;
                const Vec3 root(0.927f + 0.009f * n, side * 0.133f, 0.394f + 0.009f * n);
                oval(Nose, Head, root, {0.007f, 0.006f, 0.006f}, 6);
                taper(Whisker, Head, root, {0.985f + 0.025f * n, 0.29f * side, 0.428f + 0.032f * n},
                      {0.866f + 0.071f * n, side * (0.353f - 0.007f * n * n), 0.388f + 0.049f * n}, 0.0039f,
                      6);
            }
        }
    }

    void leg(float side, bool fore) {
        const auto upper = fore ? (side > 0 ? LeftArm : RightArm) : (side > 0 ? LeftHip : RightHip);
        const auto lower = static_cast<Joint>(upper + 1), foot = static_cast<Joint>(upper + 2);
        const float y = side * (fore ? 0.201f : 0.231f);
        const float x = fore ? 0.40f : -0.515f;
        if (fore) {
            loft(Coat,
                 {{x, y, 0.042f, 0.045f, 0.04f, {foot}},
                  {0.38f, y, 0.113f, 0.057f, 0.054f, {foot, lower, 0.43f}},
                  {0.29f, y, 0.229f, 0.084f, 0.067f, {lower}},
                  {0.237f, y, 0.284f, 0.097f, 0.077f, {lower, upper, 0.5f}},
                  {0.255f, y, 0.356f, 0.119f, 0.09f, {upper}},
                  {0.311f, y, 0.491f, 0.155f, 0.108f, {upper, Spine, 0.61f}},
                  {0.302f, y, 0.61f, 0.115f, 0.086f, {Spine}},
                  {0.296f, y, 0.675f, 0.024f, 0.023f, {Spine}}},
                 18, true);
        } else {
            loft(Coat,
                 {{x, y, 0.047f, 0.057f, 0.05f, {foot}},
                  {-0.532f, y, 0.12f, 0.08f, 0.055f, {foot, lower, 0.36f}},
                  {-0.406f, y, 0.193f, 0.125f, 0.082f, {lower}},
                  {-0.319f, y, 0.274f, 0.151f, 0.097f, {lower, upper, 0.47f}},
                  {-0.379f, y, 0.37f, 0.211f, 0.119f, {upper}},
                  {-0.453f, y, 0.508f, 0.26f, 0.132f, {upper, Pelvis, 0.64f}},
                  {-0.456f, side * 0.209f, 0.65f, 0.217f, 0.116f, {Pelvis}},
                  {-0.471f, side * 0.18f, 0.746f, 0.114f, 0.079f, {Pelvis}},
                  {-0.478f, side * 0.161f, 0.777f, 0.02f, 0.012f, {Pelvis}}},
                 22, true);
        }
        const float length = fore ? 0.074f : 0.122f;
        oval(Paw, foot, {x + length * 0.61f, y, 0.055f}, {length * 1.23f, 0.068f, 0.054f}, 16);
        const int toes = fore ? 4 : 5;
        for (int i = 0; i < toes; ++i) {
            const float n = i - (toes - 1) * 0.5f;
            const float end = x + length * 1.74f + 0.053f - n * n * 0.012f;
            const Vec3 pad(end, y + n * 0.04f, 0.023f);
            taper(Paw, foot, {x + length, y + n * 0.022f, 0.052f}, {end - 0.034f, y + n * 0.035f, 0.027f},
                  pad, 0.022f, 5);
            oval(Paw, foot, pad, {0.029f, 0.017f, 0.023f}, 8);
            taper(Enamel, foot, pad, {end + 0.031f, pad.y, 0.03f}, {end + 0.047f, pad.y, 0.004f}, 0.012f, 4);
        }
    }

    void body() {
        loft(Coat,
             {{-0.876f, 0, 0.421f, 0.049f, 0.05f, {Pelvis}},
              {-0.84f, 0, 0.457f, 0.163f, 0.171f, {Pelvis}},
              {-0.733f, 0, 0.483f, 0.255f, 0.287f, {Pelvis}},
              {-0.584f, 0, 0.513f, 0.314f, 0.345f, {Pelvis}},
              {-0.43f, 0, 0.534f, 0.32f, 0.367f, {Pelvis, Spine, 0.09f}},
              {-0.25f, 0, 0.521f, 0.306f, 0.377f, {Pelvis, Spine, 0.25f}},
              {-0.07f, 0, 0.509f, 0.289f, 0.358f, {Pelvis, Spine, 0.54f}},
              {0.09f, 0, 0.507f, 0.28f, 0.334f, {Pelvis, Spine, 0.83f}},
              {0.25f, 0, 0.526f, 0.277f, 0.289f, {Spine}},
              {0.385f, 0, 0.543f, 0.248f, 0.231f, {Spine, Neck, 0.41f}},
              {0.497f, 0, 0.559f, 0.164f, 0.167f, {Neck}}},
             36);
        // The tail is widest at its root and trails in an S on the ground.
        surface(TailSkin, 52, 12, [&](int, float v, float c, float s) {
            const float f = 1 - v;
            const float radius = 0.004f + 0.073f * v;
            const float x = -0.787f - 1.549f * f;
            const float y = 0.205f * std::sin(f * kTau) * ease(0, 0.49f, f);
            const float z = radius + 0.013f + 0.367f * (1 - ease(0, 0.33f, f)) + 0.072f * ease(0.77f, 1, f);
            const Binding b = f < 0.35f   ? Binding{Pelvis, Tail, ease(0, 0.13f, f)}
                              : f < 0.66f ? Binding{Tail, Tip, ease(0.35f, 0.52f, f)}
                                          : Binding{Tip, kTailEnd, ease(0.66f, 0.82f, f)};
            return std::pair{Vec3(x, y + radius * c, z + radius * s), b};
        });
        for (float side : {-1.0f, 1.0f}) {
            leg(side, true);
            leg(side, false);
        }
        head();
    }
};
} // namespace

void buildRat(Actor& actor, const core::Image& front, u32 variant) {
    const float h = static_cast<float>(front.height());
    actor.rig.height = h;
    actor.rig.lyingHeight = 0.364f * h;
    auto& p = actor.rig.pivots;
    p[Pelvis] = {-0.422f, 0, 0.508f};
    p[Spine] = {-0.106f, 0, 0.507f};
    p[Neck] = {0.276f, 0, 0.545f};
    p[Head] = {0.502f, 0, 0.546f};
    p[kJaw] = {0.677f, 0, 0.378f};
    p[Tail] = {-0.804f, 0, 0.423f};
    p[Tip] = {-1.391f, 0.128f, 0.067f};
    p[kTailEnd] = {-1.907f, -0.195f, 0.052f};
    for (float s : {-1.0f, 1.0f}) {
        const auto arm = s > 0 ? LeftArm : RightArm, leg = s > 0 ? LeftHip : RightHip;
        p[arm] = {0.31f, s * 0.201f, 0.494f};
        p[arm + 1] = {0.237f, s * 0.201f, 0.284f};
        p[arm + 2] = {0.4f, s * 0.201f, 0.064f};
        p[leg] = {-0.453f, s * 0.231f, 0.508f};
        p[leg + 1] = {-0.319f, s * 0.231f, 0.274f};
        p[leg + 2] = {-0.515f, s * 0.231f, 0.083f};
    }
    for (auto& point : p)
        point *= h;
    actor.surface.picture = pelt(variant);
    Rat{actor}.body();
}

BonePalette animateRat(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    using Pose = data::MonsterPose;
    const float time = static_cast<float>(std::fmod(std::max(0.0, seconds), 3600.0));
    const float phase = std::clamp(time / std::max(duration, 0.1f), 0.0f, 1.0f);
    const float fall = pose == Pose::Dead ? 1.0f : pose == Pose::Dying ? ease(0, 0.96f, phase) : 0;
    const float alive = 1 - fall, h = rig.height;
    const bool walk = pose == Pose::Walking;
    // Reduce the original clock by the fitted period before narrowing to float.
    const double period = duration > 0 && std::isfinite(duration) ? duration : 0.36f;
    const float step = walk ? static_cast<float>(std::fmod(std::max(0.0, seconds), period) / period) : 0;
    const float gait = kTau * step;
    const float attack = pose == Pose::MeleeAttack || pose == Pose::RangedAttack
                             ? ease(0.15f, 0.5f, phase) * (1 - ease(0.58f, 1, phase))
                             : 0;
    const float hit = pose == Pose::Hit ? std::sin(kTau * 0.5f * phase) : 0;
    const float sniff = pose == Pose::Fidget ? std::sin(kTau * 0.5f * phase) : 0;
    const float roll = fall * kTau * 0.25f;
    // As the animal rolls over, contact travels from the toe pad to the
    // haunch. Project both profiles onto the floor normal.
    const float c = std::cos(roll), s = std::sin(roll);
    const float toe = 0.485f * c + 0.311f * s + std::hypot(0.023f * c, 0.017f * s);
    const float haunch = 0.138f * c + 0.35f * s;
    const float support = std::max(rig.lyingHeight, h * std::max(toe, haunch));
    const auto& p = rig.pivots;
    const auto move = [h](glm::mat4 base, Vec3 shift) { return glm::translate(base, shift * h); };
    const auto bend = [&p](glm::mat4 base, Joint j, float yaw, float pitch) {
        auto m = glm::translate(base, p[j]);
        if (yaw != 0)
            m = glm::rotate(m, yaw, Vec3(0, 0, 1));
        if (pitch != 0)
            m = glm::rotate(m, pitch, Vec3(0, 1, 0));
        return glm::translate(m, -p[j]);
    };
    const auto root =
        glm::translate(glm::rotate(glm::translate(glm::mat4(1), Vec3(0, 0, support)), roll, Vec3(1, 0, 0)),
                       Vec3(0, 0, -p[Pelvis].z));
    BonePalette m;
    const float bounce = walk ? 0.022f * std::sin(2 * gait) : 0;
    const Vec3 anchor = h * Vec3(0.069f * attack - 0.082f * hit, 0, bounce);
    m[Pelvis] = glm::translate(root, anchor);
    m[Spine] = bend(m[Pelvis], Spine, 0.047f * std::sin(gait),
                    -0.103f * attack - 0.14f * sniff + alive * 0.014f * std::sin(7 * time) + 0.068f * hit);
    m[Neck] = bend(move(m[Spine], {0.103f * attack, 0, 0.065f * sniff}), Neck,
                   sniff * 0.26f * std::sin(10 * time), 0.18f * attack - 0.25f * hit);
    m[Head] = bend(m[Neck], Head, alive * 0.042f * std::sin(3.2f * time),
                   0.024f * alive * std::sin(time * 13) + 0.09f * fall);
    m[kJaw] = bend(m[Head], kJaw, 0, 0.44f * attack + 0.11f * hit + 0.12f * fall);
    // A diagonal trot. The supporting pairs overlap briefly as the other
    // paws clear the ground. Solve each knee from its two bind lengths.
    for (const auto leg : {LeftArm, RightArm, LeftHip, RightHip}) {
        const bool fore = leg == LeftArm || leg == RightArm;
        const auto knee = static_cast<Joint>(leg + 1), foot = static_cast<Joint>(leg + 2);
        const float legPhase = std::fmod(step + ((leg == LeftArm || leg == RightHip) ? 0 : 0.5f), 1.0f);
        const float reach = walk ? rig.strideLength() * (0.28f - legPhase + ease(0.56f, 1, legPhase)) : 0;
        const float lift =
            walk ? 0.081f * std::sin(kTau * 0.5f * std::max(0.0f, legPhase - 0.56f) / 0.44f) : 0;
        const float lunge = fore ? attack : 0;
        const Vec3 shift(reach + h * (0.153f * lunge), 0, h * (lift + 0.047f * lunge));
        const auto upper = p[knee] - p[leg], lower = p[foot] - p[knee];
        const auto target = p[foot] - p[leg] + shift - anchor;
        const float a = glm::length(upper), b = glm::length(lower);
        const float cosine = (glm::dot(target, target) - a * a - b * b) / (2 * a * b);
        const float angle = (fore ? -1.0f : 1.0f) * std::acos(std::clamp(cosine, -1.0f, 1.0f));
        const float tilt =
            std::atan2(target.x, -target.z) + std::atan2(b * std::sin(angle), a + b * std::cos(angle));
        m[leg] = bend(m[Pelvis], leg, 0, std::atan2(upper.x, -upper.z) - tilt);
        m[knee] =
            bend(m[leg], knee, 0, angle - std::atan2(upper.x, -upper.z) + std::atan2(lower.x, -lower.z));
        m[foot] = glm::translate(root, shift);
    }
    const float whip = walk ? 0.21f : 0.105f;
    m[Tail] = bend(root, Tail, alive * whip * std::sin(5 * time), 0);
    m[Tip] = bend(m[Tail], Tip, alive * whip * std::sin(5 * time - 1.15f), 0);
    m[kTailEnd] = bend(m[Tip], kTailEnd, alive * whip * std::sin(5 * time - 2.3f), 0);
    return m;
}
} // namespace mm6r::assets
