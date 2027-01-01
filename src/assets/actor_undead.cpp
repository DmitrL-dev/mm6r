#include "mm6r/assets/actor.h"

#include <glm/ext/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

#include "undead_mesh.h"

namespace mm6r::assets {
namespace {
using namespace undead;
using Pose = data::MonsterPose;

// The cranium narrows behind the cheekbones. Evaluate the eye sockets and
// piriform aperture once in the same coordinates for shape and pigment.
struct Cranium {
    Vec3 point;
    float orbit, nose, temple;
};

Cranium skull(float u, float v) {
    constexpr std::array<Vec4, 14> rows{
        Vec4(857, 57, 28, 14),  Vec4(859, 64, 9, 23),   Vec4(868, 66, -16, 28), Vec4(879, 62, -31, 35),
        Vec4(887, 61, -42, 44), Vec4(895, 60, -48, 47), Vec4(907, 58, -52, 47), Vec4(918, 62, -55, 47),
        Vec4(927, 61, -56, 49), Vec4(940, 57, -54, 48), Vec4(952, 48, -48, 43), Vec4(962, 36, -37, 34),
        Vec4(970, 20, -21, 21), Vec4(973, 1, -1, 1)};
    const float z = 857 + 116 * v;
    const auto end = std::ranges::lower_bound(rows, z, {}, &Vec4::x);
    const auto i = std::clamp<std::ptrdiff_t>(end - rows.begin(), 1, rows.size() - 1);
    const auto a = rows[i - 1], b = rows[i];
    const auto size = glm::mix(a, b, (z - a.x) / (b.x - a.x));
    const float t = (u - 0.5f) * turn;
    const float angle = t - 0.48f * std::sin(t);
    const float front = std::cos(angle), mask = ease(0.08f, 0.65f, front);
    const float y = size.w * std::sin(angle), d = std::abs(y);
    const float h = z - 903 - 0.21f * (d - 21) + 0.041f * y;
    const float r = std::sqrt(sq((d - 21.7f) / 15.1f) + sq(h / (h > 0 ? 9.5f : 13.1f)));
    const float orbit = mask * ease(1.10f, 0.59f, r);
    const float nose =
        mask *
        ease(1.1f, 0.55f, sq((d - 2.9f) / std::max(1.5f, 5.9f - 0.20f * (z - 883))) + sq((z - 884) / 12));
    const float temple = ease(29, 43, d) * ease(934, 902, z) * ease(887, 903, z);
    const float arch = ease(1.61f, 1.06f, r) * ease(0.67f, 1.07f, r);
    const float malar = ease(1, 0, sq((d - 32) / 15) + sq((z - 888) / 10));
    const float bridge = ease(1, 0, sq(d / 9) + sq((z - 901) / 23));
    const float x = glm::mix(size.z, size.y, 0.5f + 0.5f * front) +
                    mask * (4.9f * arch + 8.4f * malar + 8 * bridge) - 21 * orbit - 11 * nose - 5.9f * temple;
    return {{x, y, z}, orbit, nose, temple};
}

struct Dyes {
    Vec3 wool, trim, light;
};
constexpr std::array<Dyes, 9> colours{{{{105, 49, 30}, {144, 101, 60}, {253, 148, 54}},
                                       {{69, 76, 65}, {157, 120, 75}, {254, 103, 30}},
                                       {{94, 29, 22}, {188, 146, 76}, {255, 66, 20}},
                                       {{68, 52, 74}, {144, 108, 59}, {108, 234, 185}},
                                       {{35, 57, 73}, {156, 143, 98}, {78, 210, 252}},
                                       {{68, 22, 35}, {197, 151, 64}, {248, 85, 42}},
                                       {{86, 133, 142}, {157, 203, 199}, {207, 254, 247}},
                                       {{103, 114, 157}, {157, 178, 217}, {207, 223, 255}},
                                       {{59, 112, 105}, {180, 203, 168}, {183, 247, 211}}}};

core::Image pigments(u32 id) {
    const auto& d = colours[id % 9];
    const bool ghost = id >= 6;
    const auto byte = [](float f) { return static_cast<u8>(std::clamp(f, 0.0f, 255.0f)); };
    core::Image image(512, 512);
    for (u32 j = 0; j < 512; ++j) {
        for (u32 i = 0; i < 512; ++i) {
            const auto mat = static_cast<Surface>(i / 128 + 4 * (j / 128));
            const float u = std::clamp(((i % 128 + 0.5f) / 128 - 0.034f) / 0.932f, 0.0f, 1.0f);
            const float v = std::clamp(((j % 128 + 0.5f) / 128 - 0.034f) / 0.932f, 0.0f, 1.0f);
            const float grain = noise(i, j) - 0.5f;
            const float stain = std::sin(u * 27 + v * 11) +
                                0.7f * std::sin(u * 65 - v * 38 + std::cos(v * 31)) +
                                0.42f * std::cos(98 * v + u * 37);
            const float ridge = std::sin(13 * u + 7 * v + stain);
            const float edge = ease(0.17f, 0, std::min(v, 1 - v));
            const float grainLine = std::sin(203 * u + 3 * std::sin(19 * u + 4 * v));
            float value = 0.95f + 0.14f * grain + 0.052f * stain;
            Vec3 c;
            float alpha = 234;
            if (mat == Skull || mat == Bone || mat == Enamel) {
                c = mat == Enamel ? Vec3(215, 202, 167) : Vec3(193, 174, 137);
                value += 0.04f * grainLine - 0.28f * edge - 0.17f * ease(0.60f, 1, ridge);
                if (mat == Skull) {
                    const auto s = skull(u, v);
                    const float pits = std::max(s.orbit, s.nose);
                    const float seam = std::abs(s.point.y + 2.8f * stain + grain * 1.5f);
                    value *= (1 - 0.925f * std::sqrt(pits)) * (1 - 0.40f * s.temple);
                    value *= 1 - 0.49f * ease(1.5f, 0, seam) * ease(932, 954, s.point.z);
                }
            } else if (mat == Hollow) {
                c = {22, 15, 13};
            } else if (mat == Iron || mat == Rust || mat == Gilt) {
                c = mat == Gilt ? d.trim : mat == Iron ? Vec3(99, 108, 112) : Vec3(110, 82, 60);
                const float patina = ease(0.92f, 1.64f, stain + 0.62f * grain);
                c = glm::mix(c, mat == Gilt ? Vec3(61, 82, 64) : Vec3(109, 48, 21), patina * 0.73f);
                value += 0.17f * grain + 0.087f * grainLine + 0.22f * edge;
            } else if (mat == Strap || mat == Oak) {
                c = mat == Strap ? Vec3(71, 42, 28) : Vec3(78, 54, 36);
                value += 0.12f * grainLine + 0.21f * grain - 0.26f * edge;
            } else if (mat == Jewel || mat == Spark) {
                c = d.light;
                // Gold settings and the orb on the staff face the viewer at the UV seam.
                const float facet = std::sin(turn * (4 * u + v) + 0.57f * std::sin(29 * v)) +
                                    0.57f * std::cos(turn * (9 * u - 3 * v));
                value = mat == Spark ? 1.13f : 0.84f + 0.17f * facet - 0.38f * edge;
                alpha = 249;
            } else {
                const float thread = 0.09f * std::sin(249 * v) + 0.07f * grainLine;
                const float braid =
                    ease(0.22f, 0.05f, std::abs(std::sin(u * 11 * pi + 2.0f * std::cos(v * 8 * pi))));
                c = mat == Braid ? glm::mix(d.trim * 0.61f, d.trim * 1.22f, braid) : d.wool;
                if (mat == Mantle)
                    c *= 1.24f;
                if (mat == Lining)
                    c *= 0.36f;
                value += thread - 0.16f * edge - 0.15f * ease(0.20f, 0, v) + 0.10f * ridge;
                if (mat == Mist) {
                    value += 0.14f * std::sin(6 * u + 9 * v + stain);
                    alpha = 145 + 79 * ease(0, 0.73f, v);
                } else if (mat == Robe || mat == Mantle) {
                    alpha = 155 + 75 * ease(0, 0.31f, v);
                }
            }
            if (ghost && mat != Hollow)
                c = glm::mix(c, d.light, mat == Bone || mat == Skull ? 0.74f : 0.19f);
            c *= value;
            image.at(i, j) = {byte(c.x), byte(c.y), byte(c.z), byte(ghost ? alpha : 255)};
        }
    }
    return image;
}

void head(Mesh& m) {
    m.surface(Head, Skull, 76, 51, [](float u, float v, int) { return Vertex{skull(u, v).point}; });
    // The palate recedes behind the incisors. An independent horseshoe
    // mandible turns about the condyles just below the cheek arches.
    m.oval(Head, Hollow, {36, 0, 857}, {20, 24, 14}, 18);
    m.oval(Head, Bone, {-13, 0, 875}, {31, 31, 27}, 20);
    m.tube(jaw, Bone,
           {{5, -39, 884, 3},
            {9, -37, 880, 6},
            {12, -35, 863, 7},
            {17, -32, 851, 8},
            {30, -28, 845, 7},
            {43, -24, 839, 7},
            {54, -17, 836, 8},
            {57, -8, 835, 9},
            {58, 0, 835, 9.5f},
            {57, 8, 835, 9},
            {54, 17, 836, 8},
            {43, 24, 839, 7},
            {30, 28, 845, 7},
            {17, 32, 851, 8},
            {12, 35, 863, 7},
            {9, 37, 880, 6},
            {5, 39, 884, 3}},
           12, 0.83f);
    for (float s : {-1.0f, 1.0f}) {
        m.oval(Head, Hollow, {35, s * 21.5f, 902}, {4.9f, 10.7f, 7.5f}, 14);
        m.oval(Head, Jewel, {40, s * 21.5f, 902}, {3.3f, 3.7f, 2.6f}, 12);
        m.oval(Head, Spark, {43.2f, s * 21.3f, 902}, {1.3f, 1.8f, 1.3f}, 8);
        m.tube(Head, Bone,
               {{1, s * 45, 891, 3}, {21, s * 43, 892, 4.3f}, {39, s * 36, 889, 5}, {52, s * 28, 885, 6.5f}},
               9);
        for (int i = 0; i < 7; ++i) {
            const float a = (i + 0.5f) * 0.221f;
            const float x = 36 + 25 * std::cos(a), y = s * 24 * std::sin(a);
            const float fang = i == 2 ? 1.65f : 0;
            if (!(i == 2 && m.rank == 0 && s < 0))
                m.oval(Head, Enamel, {x, y, 857}, {3.5f, 2.85f, 5.5f + fang}, 8);
            m.oval(jaw, Enamel, {x - 1.9f, y * 0.95f, 845}, {3.6f, 2.82f, 5.65f}, 8);
        }
    }
    if (m.skeleton && m.rank) {
        const auto metal = m.rank == 1 ? Rust : Iron;
        m.loft(Head, metal,
               {{920, 63, 50, 2},
                {925, 67, 55, 1},
                {946, 59, 51, 0},
                {965, 47, 42, 0},
                {978, 25, 24, -4},
                {982, 1, 1, -6}},
               36);
        m.loft(Head, Gilt, {{921, 66, 54, 2}, {924, 69, 56, 2}, {930, 67, 54, 2}}, 36);
        m.tube(Head, metal,
               {{74, 0, 888, 3},
                {72, 0, 893, 5},
                {69, 0, 926, 7},
                {59, 0, 951, 6},
                {25, 0, 977, 5},
                {-14, 0, 982, 5}},
               8, 0.59f);
        for (float s : {-1.0f, 1.0f}) {
            m.loft(Head, metal, {{864, 5, 2, 12}, {885, 19, 6, 6}, {923, 20, 9, 0}}, 12, {0, s * 47, 0});
            if (m.rank == 2)
                m.tube(Head, Gilt,
                       {{0, s * 47, 941, 12},
                        {-4, s * 67, 953, 10},
                        {-14, s * 82, 975, 7},
                        {-27, s * 88, 1008, 0.55f}},
                       12);
        }
    }
}

void backbone(Mesh& m) {
    m.tube(Neck, Bone,
           {{-30, 0, 760, 8}, {-27, 0, 780, 8}, {-20, 0, 806, 8}, {-10, 0, 839, 8}, {-4, 0, 863, 9}});
    if (m.skeleton)
        m.tube(Spine, Bone,
               {{-15, 0, 528, 8}, {-24, 0, 578, 8}, {-40, 0, 660, 8}, {-42, 0, 729, 8}, {-29, 0, 782, 8}});
    for (int k = 0; k < 19; ++k) {
        const float z = 532 + k * 17.7f;
        if (!m.skeleton && z < 776)
            continue;
        const float x = -24 - 20 * std::sin((z - 580) * 0.012f) + 0.17f * std::max(0.0f, z - 739);
        const auto joint = z < 580 ? Pelvis : z < 777 ? Spine : Neck;
        const float w = z > 780 ? 11.0f : 16.0f;
        m.loft(joint, Bone,
               {{-9, 8, w * .7f, 0}, {-6, 13, w, 0}, {3, 12, w * .91f, 0}, {7, 14, w, 0}, {9, 8, w * .7f, 0}},
               10, {x, 0, z});
        m.tube(joint, Bone, {{x, 0, z, 6}, {x - 16, 0, z - 1, 6}, {x - 29, 0, z - 8, 1}}, 6);
    }
    if (!m.skeleton)
        return;
    m.loft(Spine, Bone,
           {{620, 3, 3, 51}, {648, 5, 8, 68}, {705, 7, 9, 67}, {741, 6, 14, 56}, {756, 3, 17, 43}}, 14);
    for (float s : {-1.0f, 1.0f}) {
        // Separate ribs descend from the thoracic vertebrae, then turn up
        // at the cartilaginous arch. The last two pairs float free.
        for (int rib = 0; rib < 12; ++rib) {
            const float f = rib / 11.0f, z = 761 - 13.5f * rib;
            const float span = 68 + 32 * std::sin(3.1f * f) - 10 * f;
            const float depth = 50 + 16 * std::sin(3.8f * f);
            std::array<Vec4, 15> loop;
            for (int i = 0; i < 15; ++i) {
                const float t = i / 14.0f;
                const float a = glm::mix(0.17f, 3.03f - 0.91f * ease(8, 11, static_cast<float>(rib)), t);
                const float x = -42 + depth * (1 - std::cos(a)) - 13 * std::sin(a);
                const float y = s * (span * std::sin(a) + 3);
                const float h =
                    z - 24 * std::sin(a) - 13 * t + 38 * ease(7, 11, static_cast<float>(rib)) * t * t;
                const float r = (5.5f - 1.15f * f) * (1 - .48f * ease(.82f, 1, t));
                loop[i] = {x, y, h, r};
            }
            m.path(Spine, Bone, loop, 7, .70f);
        }
        m.tube(Spine, Bone,
               {{43, s * 9, 748, 7}, {37, s * 42, 762, 6}, {19, s * 76, 768, 6}, {1, s * 108, 763, 9}}, 10);
        m.tube(Spine, Bone,
               {{-54, s * 62, 683, 2}, {-52, s * 62, 723, 23}, {-37, s * 67, 751, 30}, {0, s * 102, 764, 11}},
               10, .36f);
        m.tube(Pelvis, Bone,
               {{-18, s * 16, 536, 12},
                {-25, s * 49, 540, 28},
                {-17, s * 64, 528, 31},
                {0, s * 57, 500, 18},
                {9, s * 43, 472, 13},
                {28, s * 27, 470, 8},
                {36, 0, 490, 10}},
               12, .64f);
        m.tube(Pelvis, Bone, {{36, 0, 490, 8}, {34, s * 28, 498, 7}, {0, s * 55, 501, 13}}, 9);
    }
}

// Narrow shafts flare out into separate condyles at the joints.
void bone(Mesh& m, Joint j, Vec3 a, Vec3 b, float width, Vec3 bow = {}) {
    m.tube(j, Bone,
           {{a, width * 0.44f},
            {glm::mix(a, b, .055f), width * 1.48f},
            {glm::mix(a, b, .17f), width},
            {glm::mix(a, b, .53f) + bow, width * .73f},
            {glm::mix(a, b, .84f), width * .94f},
            {glm::mix(a, b, .96f), width * 1.41f},
            {b, width * .52f}},
           9);
}

void foot(Mesh& m, float s) {
    const auto hip = s > 0 ? LeftHip : RightHip, knee = s > 0 ? LeftKnee : RightKnee,
               ankle = s > 0 ? LeftFoot : RightFoot;
    const auto a = m.pivot(hip), b = m.pivot(knee), c = m.pivot(ankle);
    const Vec3 side(0, s, 0);
    if (m.skeleton) {
        bone(m, hip, a, b, 13.5f, {5, s * 6, 0});
        m.oval(knee, Bone, b + Vec3(17, 0, 0), {7, 12, 14});
        bone(m, knee, b - side * 5.f, c - side * 6.f, 11.5f);
        bone(m, knee, b + side * 14.f, c + side * 12.f, 6.1f, side * 3.f);
        if (m.rank) {
            m.loft(knee, Iron, {{-176, 17, 21, 1}, {-160, 18, 24, 0}, {-82, 22, 26, -1}, {-51, 20, 25, 0}},
                   16, b);
            for (float z : {-172.f, -68.f})
                m.loft(knee, m.rank == 1 ? Strap : Gilt, {{z, 23, 27, 0}, {z + 9, 23, 27, 0}}, 16, b);
        }
    }
    const auto boot = m.rank == 2 || !m.skeleton;
    if (boot) {
        m.loft(ankle, Strap,
               {{0, 69, 31, 33},
                {6, 69, 32, 33},
                {18, 68, 32, 33},
                {30, 58, 29, 23},
                {53, 33, 26, 3},
                {79, 25, 23, 0},
                {87, 23, 21, 0}},
               18, {0, c.y, 0});
        m.loft(ankle, Iron, {{5, 37, 32, 69}, {15, 37, 33, 68}, {27, 27, 28, 65}, {33, 11, 16, 56}}, 16,
               {0, c.y, 0});
    } else {
        m.loft(ankle, Bone,
               {{0, 18, 17, -18},
                {9, 20, 22, -16},
                {21, 21, 22, -13},
                {36, 32, 19, 1},
                {55, 20, 16, 0},
                {71, 15, 16, 0}},
               14, {0, c.y, 0});
        for (int i = 0; i < 5; ++i) {
            const float y = c.y + s * (i - 2) * 10.6f;
            const float tip = 95 - 1.14f * i * i;
            m.tube(ankle, Bone,
                   {{15, glm::mix(c.y, y, .48f), 30, 6},
                    {49, y, 21, 4.3f},
                    {tip - 16, y, 10, 6},
                    {tip - 12, y, 8, 4.2f},
                    {tip, y, 6, 5.2f},
                    {tip + 5, y, 6, 2}},
                   7);
        }
    }
}

void arm(Mesh& m, float s) {
    const auto arm = s > 0 ? LeftArm : RightArm, elbow = s > 0 ? LeftElbow : RightElbow,
               hand = s > 0 ? LeftHand : RightHand;
    const auto a = m.pivot(arm), b = m.pivot(elbow), c = m.pivot(hand);
    const Vec3 side(0, s, 0);
    const bool grip = !m.ghost && (s < 0 || (m.skeleton && m.rank));
    if (m.skeleton) {
        bone(m, arm, a, b, 10.3f, {-4, s * 3, 0});
        m.oval(arm, Bone, a, {17, 18, 17});
        m.oval(elbow, Bone, b, {12, 16, 12});
    } else {
        const auto fabric = m.ghost ? Mist : Mantle;
        m.tube(arm, fabric,
               {{a + Vec3(0, 0, 31), 15},
                {a, 46},
                {glm::mix(a, b, .29f), 41},
                {glm::mix(a, b, .63f), 36},
                {b, 36}},
               16);
        m.tube(elbow, fabric,
               {{b, 36}, {glm::mix(b, c, .25f), 38}, {glm::mix(b, c, .43f), 45}, {glm::mix(b, c, .5f), 49}},
               16);
        m.tube(elbow, Braid, {{glm::mix(b, c, .45f), 49}, {glm::mix(b, c, .52f), 49}}, 16);
        // A split hanging sleeve, longest on the outside of the forearm.
        m.surface(elbow, fabric, 20, 8, [&](float u, float v, int) {
            const float t = u * turn;
            const float sway = std::sin(5 * t + s);
            const float rag = std::max(0.0f, std::cos(3 * t + 1)) * 44 + 12 * sway;
            const auto base = glm::mix(b, c, .44f);
            return Vertex{base + Vec3((23 + 12 * v) * std::cos(t) - 22 * (1 - v),
                                      s * 11 + (28 + 6 * v + sway * 4) * std::sin(t),
                                      -(1 - v) * (101 + rag + (m.ghost ? 49 : 0)))};
        });
    }
    if (m.rank && (m.skeleton || !m.ghost)) {
        m.tube(elbow, Iron,
               {{glm::mix(b, c, .59f), 22},
                {glm::mix(b, c, .68f), 24},
                {glm::mix(b, c, .86f), 19},
                {glm::mix(b, c, .92f), 17}},
               14);
        m.tube(elbow, Gilt, {{glm::mix(b, c, .84f), 20}, {glm::mix(b, c, .90f), 20}}, 14);
    }
    bone(m, elbow, b + side * 7.f, c - side * 4.f, 6.9f, {4, 4 * s, 0});
    bone(m, elbow, b - side * 7.f, c + side * 5.f, 7.1f, {-5, -5 * s, 0});
    m.oval(hand, Bone, c, {13, 15, 11});
    for (int i = 0; i < 4; ++i) {
        const float h = (i - 1.5f) * 10.35f;
        const Vec3 knuckle = c + Vec3(25, s * 7, h);
        const Vec3 finger =
            knuckle + Vec3(grip ? 11 : 21, grip ? -8 * s : s * (i - 1.3f) * 4, grip ? 0 : h * 0.35f);
        const Vec3 hook = finger + Vec3(grip ? -6 : 14, grip ? -12 * s : -5 * s, -6);
        const Vec3 tip = hook + Vec3(grip ? -10 : 4, -6 * s, -8);
        m.tube(hand, Bone,
               {{c + Vec3(0, 0, h * .52f), 4.5f},
                {knuckle, 5.4f},
                {glm::mix(knuckle, finger, .47f), 3.1f},
                {finger, 4.6f},
                {glm::mix(finger, hook, .5f), 2.7f},
                {hook, 3.7f},
                {tip, 1.5f}},
               7);
    }
    m.tube(hand, Bone,
           {{c + Vec3(0, -6 * s, 4), 6},
            {c + Vec3(12, -14 * s, 15), 5},
            {c + Vec3(24, -17 * s, 11), 4},
            {c + Vec3(30, -16 * s, 3), 2}},
           7);
}

void shoulder(Mesh& m, float s) {
    const auto j = s > 0 ? LeftArm : RightArm;
    const auto c = m.pivot(j);
    const int layers = 1 + static_cast<int>(m.rank);
    for (int i = 0; i < layers; ++i) {
        const auto centre = c + Vec3(0, s * (12 + 6 * i), -25 + i * 17);
        const float r = 46.f + i * 4;
        m.loft(j, m.rank == 1 ? Rust : Iron,
               {{-12, r, r - 4, 0},
                {-7, r + 3, r, 0},
                {11, r, r - 2, 0},
                {25, r * .77f, r * .72f, 0},
                {37, r * .31f, r * .26f, 0},
                {39, 1, 1, 0}},
               18, centre);
        m.loft(j, Gilt, {{-12, r + 1, r - 3, 0}, {-9, r + 4, r + 1, 0}, {-5, r + 4, r + 1, 0}}, 18, centre);
    }
    if (m.rank == 2) {
        for (float x : {-24.f, 6.f, 33.f}) {
            const auto root = c + Vec3(x, s * 36, 27);
            m.tube(j, Gilt,
                   {{root, 11}, {root + Vec3(0, s * 15, 13), 7}, {root + Vec3(-9, s * 37, 48), 0.4f}}, 9);
        }
    }
}

void sword(Mesh& m) {
    const auto hand = m.pivot(RightHand) + Vec3(25, 5, 0);
    const float length = m.rank == 0 ? 239.f : 314.f;
    const Vec3 axis = glm::normalize(Vec3(.54f, -.32f, 1));
    const Vec3 cross = glm::normalize(Vec3(.24f, 1, .1904f));
    const Vec3 flat = glm::cross(axis, cross);
    m.tube(RightHand, Strap, {{hand - axis * 58.f, 7}, {hand + axis * 54.f, 7}}, 12);
    m.oval(RightHand, Gilt, hand - axis * 58.f, {12, 12, 14});
    const auto guard = hand + axis * 46.f;
    if (m.rank != 2) {
        m.tube(RightHand, Gilt,
               {{guard - cross * 55.f - axis * 6.f, 4},
                {guard - cross * 38.f, 6},
                {guard, 10},
                {guard + cross * 38.f, 6},
                {guard + cross * 55.f - axis * 6.f, 4}},
               9);
        m.surface(RightHand, m.rank == 0 ? Rust : Iron, 8, 8, [&](float u, float v, int row) {
            const float x = std::cos(turn * u);
            const float w = (m.rank == 0 ? 18 : 14) * (1 - 0.27f * v) * (1 - .98f * ease(.83f, 1, v));
            const float chip = row == 5 && x > 0 ? 0.72f : 1.0f;
            return Vertex{guard + axis * (length * v) + cross * (w * x * chip) +
                          flat * (std::sin(turn * u) * 3.7f)};
        });
    } else {
        m.tube(RightHand, Oak, {{guard, 8}, {guard + axis * 244.f, 10}});
        const auto hub = guard + axis * 187.f;
        m.tube(RightHand, Gilt, {{hub - axis * 34.f, 15}, {hub + axis * 38.f, 16}});
        // The crescent cutting edge widens from the socket to either horn.
        m.surface(RightHand, Iron, 10, 13, [&](float u, float v, int) {
            const float t = 2 * v - 1;
            const float edge = std::cos(turn * u);
            return Vertex{hub + axis * (t * (64 + 17 * edge)) + cross * (44 + 51 * edge - 32 * t * t) +
                          flat * (std::sin(turn * u) * (10 - 8 * edge))};
        });
    }
}

void shield(Mesh& m) {
    const auto c = m.pivot(LeftHand) + Vec3(54, 7, 0);
    const auto radius = m.rank == 1 ? 90.0f : 121.0f;
    const auto rim = [&](float a, float t) {
        const float point = m.rank == 2 ? std::max(0.0f, -std::sin(a)) : 0;
        return c + Vec3(22 * (1 - t * t), radius * t * std::cos(a) * (1 - .35f * point),
                        radius * t * (std::sin(a) - 0.43f * sq(point)));
    };
    m.surface(LeftHand, m.rank == 1 ? Oak : Iron, 44, 8,
              [&](float u, float v, int) { return Vertex{rim(turn * u, 1 - .997f * v)}; });
    m.surface(LeftHand, Gilt, 44, 8, [&](float u, float v, int) {
        return Vertex{rim(turn * u, 1 + .037f * std::cos(turn * v)) + Vec3(5 * std::sin(turn * v), 0, 0)};
    });
    m.oval(LeftHand, Gilt, c + Vec3(21, 0, 0), {20, 31, 31}, 18);
    m.oval(LeftHand, Iron, c + Vec3(27, 0, 0), {22, 22, 22}, 16);
    m.tube(LeftHand, Strap, {{c + Vec3(-24, 0, -39), 6}, {c + Vec3(-24, 0, 40), 6}});
    for (int i = 0; i < 12; ++i) {
        const float a = i * turn / 12;
        m.oval(LeftHand, Gilt, rim(a, .88f), {4, 4, 4}, 8);
        if (m.rank == 2 && !(i % 3))
            m.tube(LeftHand, Gilt, {{rim(a, .20f), 9}, {rim(a, .48f), 4}, {rim(a, .76f), 2}}, 7);
    }
}

void harness(Mesh& m) {
    m.loft(Pelvis, Strap, {{506, 57, 78, 0}, {511, 61, 82, 0}, {538, 61, 82, 0}, {543, 57, 77, 0}}, 28);
    for (float z : {510.f, 537.f})
        m.loft(Pelvis, Gilt, {{z, 61, 83, 0}, {z + 3, 62, 84, 0}}, 28);
    m.oval(Pelvis, Gilt, {64, 0, 524}, {8, 24, 21});
    m.oval(Pelvis, Iron, {70, 0, 524}, {5, 15, 12});
    // Two torn aprons hang from the belt, clearing the swinging knees.
    for (float s : {-1.0f, 1.0f}) {
        m.surface(
            Pelvis, Robe, 23, 9,
            [&](float u, float v, int) {
                const float a = (u - .5f) * 1.52f;
                const float t = 1 - v;
                const float split = 35 * std::pow(std::abs(std::sin(14 * a)), 6.0f);
                const float length = 124 + 32 * m.rank + 13 * std::sin(11 * a) + 51 * std::cos(a * 3) - split;
                return Vertex{{s * ((55 + 39 * t) * std::cos(a) + 6 * std::sin(21 * a)),
                               s * (72 + 17 * t) * std::sin(a), 519 - t * length}};
            },
            false);
    }
    m.tube(Spine, Strap,
           {{-27, -89, 758, 12},
            {3, -97, 765, 14},
            {34, -83, 751, 15},
            {63, -58, 728, 16},
            {78, -20, 699, 16},
            {79, 14, 664, 16},
            {54, 48, 627, 15},
            {35, 64, 600, 13},
            {14, 71, 574, 11},
            {-4, 78, 549, 12},
            {-12, 76, 523, 11}},
           10, 0.31f, Pelvis);
    m.oval(Spine, Gilt, {81, -32, 710}, {5, 14, 13});
}

void robe(Mesh& m) {
    const float flare = m.ghost ? 1.16f : .96f + .08f * m.rank;
    m.loft(Spine, Robe,
           {{471, 58, 83, 2},
            {523, 61, 81, 2},
            {565, 59, 72, 2},
            {615, 72, 80, 0},
            {683, 85, 112, -4},
            {735, 78, 125, -6},
            {772, 64, 99, -7},
            {788, 42, 57, 0}},
           36);
    // The hems of the outer panels can lag behind the centre. Share
    // their top weights so the waistband always remains sewn together.
    for (float s : {-1.0f, 1.0f}) {
        const auto joint = s > 0 ? LeftWing : RightWing;
        m.surface(
            Pelvis, Robe, 49, 21,
            [&](float u, float v, int) {
                const float t = 1 - v, a = (s > 0 ? u : u + 1) * pi;
                const float fold = std::sin(11 * a + t) + .48f * std::cos(21 * a - 3 * t);
                const float torn = std::max(0.0f, std::sin(17 * a + 1.2f * std::cos(6 * a)));
                const float bottom =
                    m.ghost ? 115 + 122 * sq(torn) + 71 * std::sin(5 * a) : 54 + 16 * sq(torn);
                const float z = glm::mix(bottom, 529.0f, v);
                const float ripple = t * fold * (6 + 4 * t);
                const float depth = 61 + 68 * t * flare + ripple, width = 81 + 69 * t * flare + ripple;
                const float drift = m.ghost ? 93 * t * t : 13 * t;
                return Vertex{{depth * std::cos(a) - drift, width * std::sin(a), z},
                              ease(.03f, .88f, t) * ease(0, .58f, std::abs(std::sin(a)))};
            },
            false, joint);
    }
    for (float z : {514.f, 527.f, 540.f})
        m.loft(Pelvis, z == 527 ? Strap : Braid, {{z - 7, 64, 86, 0}, {z + 7, 64, 86, 0}}, 28);
    m.oval(Pelvis, Gilt, {63, 0, 529}, {11, 25, 19});
    m.oval(Pelvis, Jewel, {74, 0, 529}, {7, 11, 11});
    // Long embroidered stole over the shoulders. The lining shows
    // between each fold where the mantle turns around the throat.
    for (float s : {-1.f, 1.f}) {
        m.tube(Spine, Braid,
               {{-53, s * 49, 772, 17},
                {0, s * 71, 787, 22},
                {47, s * 69, 763, 20},
                {69, s * 56, 724, 20},
                {82, s * 39, 677, 19},
                {72, s * 29, 614, 18},
                {61, s * 27, 560, 16},
                {56, s * 25, 516, 13}},
               12, .23f);
        m.surface(
            Pelvis, Mantle, 13, 18,
            [&](float u, float v, int) {
                const float t = 1 - v;
                const float y = s * (24 + 19 * t) + (u - .5f) * (33 + 31 * t);
                const float x =
                    64 + 65 * t * flare + 4 * std::cos(8 * u + v * 5) - (m.ghost ? 83 : 0) * t * t;
                return Vertex{{x, y, 512 - t * (382 - 54 * std::abs(u - .5f))}, ease(.03f, .91f, t)};
            },
            false, Tail);
    }
    m.surface(Spine, Mantle, 48, 12, [&](float u, float v, int) {
        const float a = u * turn;
        const float shape = std::pow(std::abs(std::sin(a)), 3.0f);
        const float width = 153 - 85 * v, depth = 104 - 46 * v;
        const float z = 695 + 63 * shape + v * (109 - 56 * shape) + 4 * std::sin(12 * a + v * 4);
        return Vertex{{-9 + depth * std::cos(a), width * std::sin(a), z}};
    });
    m.oval(Spine, Gilt, {90, 0, 732}, {8, 23, 28});
    m.oval(Spine, Jewel, {98, 0, 732}, {9, 14, 20});
    if (m.ghost) {
        // Twisted streamers keep real volume along the visible silhouette.
        for (int n = 0; n < 11; ++n) {
            const float a = n * turn / 11;
            const float c = std::cos(a), s = std::sin(a);
            const float end = 83 + 64 * noise(n, m.rank);
            const float bend = 56 * std::sin(13 * a + 2 * m.rank);
            const Vec3 side(-s, c, 0);
            const Vec3 root(51 * c, 71 * s, 456);
            const Vec3 ankle(144 * c - 122, 182 * s, end);
            m.tube(s > 0 ? LeftWing : RightWing, Mist,
                   {{ankle + side * bend, 1},
                    {glm::mix(ankle, root, .16f) + side * (.4f * bend), 9},
                    {glm::mix(ankle, root, .31f) - side * (.42f * bend), 16},
                    {glm::mix(ankle, root, .54f) - side * (.63f * bend), 22},
                    {glm::mix(ankle, root, .72f), 13},
                    {root, 4}},
                   8, .46f, Pelvis);
        }
    }
}

void regalia(Mesh& m) {
    const bool hood = m.rank == 0 || (m.ghost && m.rank == 1);
    if (hood) {
        const float peak = m.ghost && m.rank == 1 ? 42.f : 15.f;
        const auto hoodPoint = [&](float u, float v) {
            const float gap = .70f * ease(.99f, .66f, v) + .29f * ease(.39f, 0, v);
            const float a = glm::mix(gap, turn - gap, u);
            const float veil = m.ghost && m.rank == 0 ? 49 * (1 - v) : 0;
            const float width = 80 - 19 * v + 3 * std::sin(7 * a + v * 3) + veil;
            const float top = ease(.77f, 1, v);
            const float sag = std::sin(a * .5f);
            return Vec3{((86 + 7 * v) * std::cos(a) - 12 * sag) * (1 - top) - 35 * top,
                        width * std::sin(a) * (1 - .993f * top),
                        783 + v * (201 + peak) + 22 * std::cos(a) * ease(.5f, .94f, v) - veil * 1.37f};
        };
        m.surface(
            Head, Mantle, 36, 22, [&](float u, float v, int) { return Vertex{hoodPoint(u, v)}; }, false);
        for (float s : {0.f, 1.f}) {
            std::array<Vec4, 23> trim;
            for (int i = 0; i < 23; ++i)
                trim[i] = Vec4(hoodPoint(s, i / 22.0f), 4);
            m.path(Head, m.rank == 0 ? Braid : Gilt, trim);
        }
        m.loft(Head, Lining, {{793, 40, 47, -16}, {855, 53, 56, -13}, {930, 53, 55, -12}, {960, 33, 29, -8}},
               26);
        if (m.ghost && m.rank == 1) {
            for (float s : {-1.0f, 1.0f}) {
                for (int i = 0; i < 4; ++i) {
                    const float y = s * (68 + i * 17);
                    m.tube(Spine, Mist,
                           {{-41, y, 764, 19},
                            {-62, y * 1.29f, 824 - i * 8.f, 16},
                            {-68, y * 1.47f, 884 - i * 12.f, 9},
                            {-83, y * 1.55f, 953 - i * 19.f, 0.2f}},
                           10, .45f);
                }
            }
        }
    } else {
        // A high backed collar frames the skull. The front stays open.
        m.surface(
            Spine, Mantle, 36, 14,
            [&](float u, float v, int) {
                const float a = glm::mix(.69f, turn - .69f, u);
                const float wings = std::pow(std::abs(std::sin(a)), 4.0f);
                const float flare = 86 + v * (36 + 28 * m.rank);
                return Vertex{{-39 + 89 * std::cos(a), flare * std::sin(a), 748 + v * (128 + 58 * wings)}};
            },
            false);
        m.loft(Head, Gilt, {{923, 63, 53, 0}, {932, 65, 55, 0}, {941, 65, 54, 0}, {949, 61, 51, 0}}, 32);
        const int points = m.rank == 1 ? 7 : 11;
        for (int i = 0; i < points; ++i) {
            const float a = i * turn / points;
            const float top = 993 + 22 * std::cos(3 * a) + 19 * m.rank;
            const Vec3 radial(std::cos(a), std::sin(a), 0);
            const Vec3 p = radial * 58.f + Vec3(0, 0, 939);
            m.tube(Head, Gilt,
                   {{p, 13},
                    {p + radial * 4.0f + Vec3(0, 0, 18), 10},
                    {radial * (65.f + 11 * m.rank) + Vec3(0, 0, top), .7f}},
                   10, .49f);
            m.oval(Head, Jewel, p + radial * 6.f, {6, 6, 8}, 8);
        }
    }
    if (m.ghost)
        return;
    const auto hand = m.pivot(RightHand) + Vec3(25, 4, 0);
    const auto orb = hand + Vec3(0, 0, 364);
    m.tube(RightHand, Oak, {{hand - Vec3(0, 0, 402), 7}, {hand, 8}, {orb, 12}}, 12);
    for (float h : {-399.f, -55.f, 44.f, 295.f, 332.f})
        m.tube(RightHand, Gilt, {{hand + Vec3(0, 0, h), 12}, {hand + Vec3(0, 0, h + 13), 12}}, 12);
    m.oval(RightHand, Jewel, orb + Vec3(0, 0, 37), {23, 24, 29}, 17);
    for (float s : {-1.f, 1.f}) {
        m.tube(RightHand, Gilt,
               {{orb - Vec3(0, 0, 30), 11},
                {orb + Vec3(0, 31 * s, 5), 9},
                {orb + Vec3(0, 41 * s, 39), 7},
                {orb + Vec3(0, 32 * s, 77), 5},
                {orb + Vec3(0, s * (18 + 26 * m.rank), 97), 1}},
               9);
    }
}

void rigUndead(Rig& rig) {
    const bool ghost = rig.variant >= 6;
    const bool skeleton = rig.variant < 3;
    auto& p = rig.pivots;
    p[Pelvis] = {0, 0, 510};
    p[Spine] = {0, 0, 578};
    p[Neck] = {0, 0, 792};
    p[Head] = {8, 0, 860};
    p[jaw] = {7, 0, 881};
    p[Tail] = {0, 0, 516};
    for (float s : {-1.f, 1.f}) {
        p[s > 0 ? LeftArm : RightArm] = {0, s * 111, 759};
        p[s > 0 ? LeftElbow : RightElbow] = {ghost ? 54 : skeleton ? -18 : 17, s * (ghost ? 207 : 157), 610};
        p[s > 0 ? LeftHand : RightHand] = {ghost      ? 187
                                           : skeleton ? 78
                                                      : 129,
                                           s * (ghost ? 224 : 171),
                                           ghost      ? 653
                                           : skeleton ? 519
                                                      : 573};
        p[s > 0 ? LeftHip : RightHip] = {0, s * 56, 504};
        p[s > 0 ? LeftKnee : RightKnee] = {18, s * 55, 282};
        p[s > 0 ? LeftFoot : RightFoot] = {0, s * 56, 67};
        p[s > 0 ? LeftWing : RightWing] = {0, s * 78, 517};
    }
    for (auto& v : p)
        v *= rig.height / 1000;
    rig.stride = ghost ? 0.0f : rig.height * (skeleton ? .54f : .41f);
}

} // namespace

void buildUndead(Actor& actor, const core::Image&, u32 variant) {
    actor.rig.variant = variant % 9;
    rigUndead(actor.rig);
    auto& surface = actor.surface;
    surface.picture = pigments(actor.rig.variant);
    Mesh mesh(actor);
    head(mesh);
    backbone(mesh);
    for (float s : {-1.f, 1.f}) {
        arm(mesh, s);
        if (!mesh.ghost)
            foot(mesh, s);
        if ((mesh.rank == 2 && !mesh.ghost) || (mesh.skeleton && mesh.rank && s > 0))
            shoulder(mesh, s);
    }
    if (mesh.skeleton) {
        harness(mesh);
        sword(mesh);
        if (mesh.rank)
            shield(mesh);
    } else {
        robe(mesh);
        regalia(mesh);
    }
    actor.rig.lyingHeight = -std::ranges::min_element(surface.positions, {}, &Vec3::x)->x;
}

BonePalette animateUndead(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    const bool skeleton = rig.variant < 3, ghost = rig.variant >= 6, walking = pose == Pose::Walking;
    const float scale = rig.height / 1000;
    const auto time = std::max(0.0, seconds);
    const auto phase = static_cast<float>(std::min(1.0, time / std::max(.1f, duration)));
    const float fall = pose == Pose::Dead ? 1.f : pose == Pose::Dying ? ease(.05f, .96f, phase) : 0.f;
    const float life = 1 - fall;
    const float t = static_cast<float>(std::fmod(time, 3600.0));
    const float period = duration > 0 ? duration : 1.0f;
    const float cycle = turn * static_cast<float>(std::fmod(time, period) / period);
    const float swing = walking ? std::sin(cycle) : 0;
    const float breathing = life * std::sin(2.08f * t + .61f * rig.variant);
    const float lift = ease(0, .24f, phase) * ease(.97f, .59f, phase);
    const float wind = pose == Pose::MeleeAttack ? ease(.02f, .21f, phase) * ease(.43f, .23f, phase) : 0;
    const float strike = pose == Pose::MeleeAttack ? ease(.23f, .48f, phase) * ease(.93f, .61f, phase) : 0;
    const float cast = pose == Pose::RangedAttack ? lift : 0;
    const float recoil = pose == Pose::Hit ? lift : 0;
    const float look = pose == Pose::Fidget ? lift : 0;
    BonePalette bones;
    bones.fill(glm::mat4(1));
    if (walking && !ghost) {
        // The planted foot and its leg have the same two-link solution
        // and sole endpoints as the fitted standing rig.
        auto biped = rig;
        biped.body = Body::Human;
        bones = animate(biped, pose, seconds, duration);
    }
    const auto around = [&](Joint j, Joint parent, Vec3 angles) {
        auto p = glm::translate(bones[parent], rig.pivots[j]);
        if (angles.z != 0)
            p = glm::rotate(p, angles.z, Vec3(0, 0, 1));
        if (angles.y != 0)
            p = glm::rotate(p, angles.y, Vec3(0, 1, 0));
        if (angles.x != 0)
            p = glm::rotate(p, angles.x, Vec3(1, 0, 0));
        bones[j] = glm::translate(p, -rig.pivots[j]);
    };
    if (ghost) {
        const float hover = life * (23 + 15 * std::sin(3.41f * t) + 6 * swing);
        bones[Pelvis] = glm::translate(bones[Pelvis], Vec3(76 * strike, 11 * breathing, hover) * scale);
    }
    around(Spine, Pelvis,
           {.052f * swing, .042f * breathing + .28f * strike - .18f * wind - .29f * recoil,
            .10f * swing - .24f * wind + .26f * strike - .17f * cast});
    around(Neck, Spine, {0, .035f * breathing - .09f * strike, -.16f * look});
    around(Head, Neck,
           {.13f * look, .21f * recoil - .13f * cast,
            .108f * life * std::sin(1.61f * t) - .16f * strike + .54f * look});
    around(jaw, Head,
           {0,
            .048f * life + .048f * breathing + .48f * strike + .41f * cast + .21f * recoil + .14f * look +
                .18f * fall,
            0});
    for (float s : {-1.f, 1.f}) {
        const auto arm = s > 0 ? LeftArm : RightArm, elbow = s > 0 ? LeftElbow : RightElbow,
                   hand = s > 0 ? LeftHand : RightHand;
        const auto hem = s > 0 ? LeftWing : RightWing;
        const float stride = s * swing;
        const float reach = s < 0 ? strike : .25f * strike + .74f * cast;
        const float sweep = s < 0 ? wind : 0;
        const float pendulum = ghost ? .09f * breathing : stride * (skeleton ? .29f : .14f);
        // The weapon arm drops first. Uncurl the hands as the upper
        // back hits the ground, keeping the long staff beside the body.
        const float release = ease(.12f, s < 0 ? .76f : .93f, fall);
        const float wrist = skeleton && s < 0 ? -.98f : -.36f;
        around(arm, Spine,
               {s * (.035f * life + .23f * recoil + .14f * cast + .23f * sweep + .43f * release),
                pendulum - .74f * reach - .33f * sweep + .21f * release, s * (.09f * look + .10f * cast)});
        around(elbow, arm,
               {0, -.13f * look - .18f * reach - .72f * sweep + .12f * recoil + .12f * release,
                -s * .06f * breathing});
        around(hand, elbow,
               {.042f * breathing - s * .38f * release,
                (skeleton ? 1.87f : 1.1f) * reach - pendulum + .17f * sweep + wrist * release,
                s * .08f * cast});
        if (fall > 0 && !ghost) {
            const auto hip = s > 0 ? LeftHip : RightHip, knee = s > 0 ? LeftKnee : RightKnee,
                       ankle = s > 0 ? LeftFoot : RightFoot;
            const float settle = ease(.71f, .99f, fall);
            const float bend = (s > 0 ? .22f : .11f) * settle;
            around(hip, Pelvis, {s * .17f * settle, -bend, 0});
            around(knee, hip, {0, 2 * bend + .13f * settle, 0});
            around(ankle, knee, {s * .21f * settle, -bend, 0});
        }
        if (!walking || ghost)
            bones[hem] = bones[Pelvis];
        const float drift = life * std::sin(3.52f * t + s + .38f * rig.variant);
        bones[hem] =
            glm::translate(bones[hem], scale * Vec3((ghost ? 23 : 5) * drift, 8 * drift, 4 * breathing));
    }
    bones[Tail] =
        glm::translate(bones[Pelvis], scale * Vec3(41 * std::abs(swing) + 8 * breathing, 9 * breathing, 0));
    if (fall > 0) {
        // The heel supports the beginning of the fall. From there the
        // load passes to the back or the lower folds of the shroud.
        const float angle = fall * pi * .5f;
        const float sine = std::sin(angle), cosine = std::cos(angle);
        const auto heel = [&](Joint j) {
            // Project the sole ellipse onto the ground normal after the
            // knee and ankle bend. Its lowest point moves during the fall.
            const auto& foot = bones[j];
            const bool bare = rig.variant < 2;
            const auto up = [=](Vec4 p) { return sine * p.x + cosine * p.z; };
            const Vec4 centre((bare ? -18 : 33) * scale, rig.pivots[j].y, 0, 1);
            const float reach = std::hypot((bare ? 18 : 69) * up(foot[0]), (bare ? 17 : 31) * up(foot[1]));
            return scale * reach - up(foot * centre);
        };
        const float rearHem = ghost ? 39.0f : skeleton ? 351.0f - 32 * rig.variant : 52.0f;
        const float support = rig.lyingHeight * sine - rearHem * scale * cosine;
        const float height =
            ghost ? std::max(0.0f, support) : std::max({heel(LeftFoot), heel(RightFoot), support});
        const auto tip = glm::rotate(glm::translate(glm::mat4(1), Vec3(0, 0, height)), -angle, Vec3(0, 1, 0));
        for (auto& bone : bones)
            bone = tip * bone;
    }
    return bones;
}
} // namespace mm6r::assets
