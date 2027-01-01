#include "mm6r/assets/actor.h"

#include <glm/ext/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>

#include "actor_mask.h"

namespace mm6r::assets {
namespace {
using namespace sculpt;
using Pose = data::MonsterPose;
enum Species { Glider, Brute, Sentinel, Harpy, Gorgon, Matriarch };
enum Dye {
    Hide,
    Sinew,
    Scutes,
    Mane,
    Horn,
    Fang,
    Maw,
    Iris,
    Web,
    Feather,
    Flight,
    IrisRim,
    Throat,
    Brass,
    Gem,
    Silk
};

struct Palette {
    Vec3 skin, shade, eye;
};
constexpr std::array<Palette, 16> paints{{{{126, 76, 52}, {57, 34, 32}, {255, 193, 52}},
                                          {{115, 66, 82}, {42, 22, 38}, {247, 142, 57}},
                                          {{76, 74, 83}, {32, 28, 42}, {255, 81, 37}},
                                          {{148, 63, 42}, {68, 24, 25}, {245, 177, 43}},
                                          {{121, 37, 35}, {53, 23, 37}, {252, 133, 36}},
                                          {{58, 53, 62}, {22, 21, 31}, {255, 64, 23}},
                                          {{116, 113, 99}, {59, 58, 54}, {255, 193, 92}},
                                          {{98, 109, 106}, {40, 49, 52}, {146, 242, 230}},
                                          {{75, 84, 97}, {28, 33, 42}, {255, 117, 62}},
                                          {{177, 128, 91}, {67, 46, 39}, {236, 188, 91}},
                                          {{161, 110, 93}, {43, 47, 65}, {162, 229, 253}},
                                          {{147, 113, 96}, {59, 24, 35}, {255, 144, 36}},
                                          {{123, 149, 91}, {33, 60, 32}, {242, 191, 42}},
                                          {{72, 126, 123}, {19, 46, 52}, {234, 239, 142}},
                                          {{109, 85, 129}, {47, 29, 58}, {215, 232, 89}},
                                          {{99, 54, 64}, {32, 20, 32}, {211, 251, 127}}}};

core::Image atlas(u32 id) {
    const auto& p = paints[id];
    const bool stone = id / 3 == Sentinel;
    const auto byte = [](float f) { return static_cast<u8>(std::clamp(f, 0.f, 255.f)); };
    core::Image image(512, 512);
    for (u32 y = 0; y < 512; ++y) {
        for (u32 x = 0; x < 512; ++x) {
            const float u = std::clamp(((x % 128 + .5f) / 128 - .034f) / .932f, 0.f, 1.f);
            const float v = std::clamp(((y % 128 + .5f) / 128 - .034f) / .932f, 0.f, 1.f);
            const auto mat = static_cast<Dye>(x / 128 + 4 * (y / 128));
            const float a = turn * u, b = turn * v;
            const float grain = noise(x, y) - .5f;
            const float wave =
                std::sin(5 * a + 2 * b) + .47f * std::cos(3 * a - 6 * b) + .25f * std::cos(13 * a + 8 * b);
            const float line = std::sin(8 * a + 2 * b + 1.6f * wave);
            const float edge = ease(.25f, 0, std::min(v, 1 - v));
            const float groove = std::sin(34 * a + .81f * wave + 3 * b);
            Vec3 c = p.skin;
            float value = .96f + .085f * wave + .047f * line + .14f * grain - .18f * edge;
            switch (mat) {
            case Hide:
                break;
            case Sinew:
                value += .085f * groove + .09f;
                break;
            case Scutes: {
                // Alternating overlapping chevrons, darkest under each ridge.
                const float ridge = std::sin(9 * b + 1.64f * std::cos(a * 8 + 2 * std::sin(4 * b)));
                c = glm::mix(p.shade, p.skin, .43f + .39f * ease(-1, .7f, ridge));
                value += .12f * ease(.80f, 1, ridge);
                break;
            }
            case Mane:
                c = p.shade;
                value += .24f * groove - .3f;
                break;
            case Horn:
                c = glm::mix(p.shade, stone ? p.skin : Vec3(209, 173, 114), sq(v) * .83f);
                value += .16f * std::sin(16 * b + wave) + .14f * groove;
                break;
            case Fang:
                c = stone ? p.skin * 1.4f : Vec3(229, 212, 171);
                break;
            case Maw:
                c = stone ? p.shade * .36f : Vec3(37, 12, 19);
                break;
            case Iris:
                c = p.eye;
                value = 1.10f - .38f * edge;
                break;
            case Web: {
                const float rib = std::abs(std::sin(7 * a + 1.38f * wave + line));
                c = glm::mix(p.shade, p.skin, .37f + .56f * std::sin(pi * u));
                value += .16f * wave - .22f * ease(.22f, 0, rib) - .31f * ease(.8f, 1, v);
                break;
            }
            case Feather:
            case Flight: {
                const float stripe = std::sin(4 * b + .28f * wave + 1.8f * std::abs(u - .5f));
                const float shaft = std::abs(std::sin(a));
                const float barbs = std::sin(b * 31 - 13 * shaft);
                const Vec3 tips = id == 10   ? Vec3(161, 186, 201)
                                  : id == 11 ? Vec3(175, 47, 31)
                                             : Vec3(187, 153, 99);
                c = glm::mix(p.shade, tips,
                             mat == Flight ? .10f + .53f * ease(.71f, .99f, v) : .34f + .18f * line);
                value += .14f * barbs + .37f * ease(.095f, .02f, shaft) - .19f * ease(.57f, 1, stripe);
                break;
            }
            case IrisRim:
                c = Vec3(15, 12, 12);
                break;
            case Throat:
                c = glm::mix(p.skin, Vec3(204, 173, 132), stone ? .11f : .48f);
                value += .11f * std::sin(b * 12 + .16f * line);
                break;
            case Brass:
                c = Vec3(191, 141, 69);
                value += .07f * groove + .19f * grain;
                break;
            case Gem:
                c = p.eye * (.83f + .22f * line);
                break;
            case Silk:
                c = p.shade;
                value += .09f * groove;
                break;
            }
            if (stone && mat != Iris && mat != IrisRim) {
                const float split = std::abs(std::sin(a * 3 - b + wave + .41f * line + .20f * grain));
                value += .40f * grain - .42f * ease(.13f, 0, split) + .07f * line;
            }
            c *= value;
            image.at(x, y) = {byte(c.x), byte(c.y), byte(c.z), 255};
        }
    }
    return image;
}

struct Side {
    float s;
    Joint arm, elbow, hand, hip, knee, foot, wing;
};
constexpr std::array<Side, 2> sides{
    {{1, LeftArm, LeftElbow, LeftHand, LeftHip, LeftKnee, LeftFoot, LeftWing},
     {-1, RightArm, RightElbow, RightHand, RightHip, RightKnee, RightFoot, RightWing}}};

struct Mesh : Sculpt {
    Species species;
    int rank;
    explicit Mesh(Actor& model)
        : Sculpt{model, {}}, species(static_cast<Species>(model.rig.variant / 3)),
          rank(model.rig.variant % 3) {
        finish.fill({species == Sentinel ? .84f : .64f, 0});
        finish[Horn] = finish[Scutes] = {species == Sentinel ? .81f : .43f, 0};
        finish[Gem] = finish[Iris] = {.21f, 0};
        finish[Brass] = {.38f, .73f};
    }
    // Cubic centreline, tapered in both directions. Vary the member
    // attachment continuously at the wrist, hock and root of each spine.
    void arc(Joint joint, Dye dye, Vec4 p0, Vec4 p1, Vec4 p2, Vec4 p3, Joint tip = JointCount, int n = 9,
             float flat = 1) {
        std::array<Vec4, 12> knots;
        for (unsigned i = 0; i < knots.size(); ++i) {
            const float t = static_cast<float>(i) / (knots.size() - 1), r = 1 - t;
            knots[i] = p0 * (r * r * r) + p1 * (3 * t * r * r) + p2 * (3 * t * t * r) + p3 * (t * t * t);
        }
        path(joint, dye, knots, n, flat, tip);
    }
    void spike(Joint j, Dye dye, Vec3 p, Vec3 d, float r, float curl) {
        arc(j, dye, {p, r}, {p + d * .36f + Vec3(curl, 0, 0), r * .93f},
            {p + d * .72f + Vec3(curl, 0, 0), r * .40f}, {p + d, .45f}, JointCount, 7);
    }
};

bool flies(Species kind) {
    return kind == Glider || kind == Harpy;
}
bool hasWings(Species kind) {
    return flies(kind) || kind == Sentinel;
}

// The heaviest creature uses both pairs of wing joints for a third pair
// of legs. The snake's leg slots run along the undulation of her tail.
constexpr std::array<Joint, 7> coils{Pelvis, LeftHip, LeftKnee, LeftFoot, RightHip, RightKnee, RightFoot};
constexpr std::array<Vec4, 7> bend{{{0, 0, 465, 76},
                                    {-96, -34, 319, 92},
                                    {-84, -93, 154, 105},
                                    {69, -81, 88, 92},
                                    {111, 92, 71, 74},
                                    {-119, 162, 48, 50},
                                    {-328, 26, 28, 25}}};
struct Limb {
    Joint start, end;
    float side, fore;
};
constexpr std::array<Limb, 6> legs{{{LeftHip, LeftKnee, 1, -1},
                                    {LeftFoot, LeftWing, 1, 0},
                                    {LeftArm, LeftElbow, 1, 1},
                                    {RightHip, RightKnee, -1, -1},
                                    {RightFoot, RightWing, -1, 0},
                                    {RightArm, RightElbow, -1, 1}}};

void skeleton(Mesh& m) {
    auto& rig = m.actor.rig;
    auto& p = rig.pivots;
    const bool floating = flies(m.species);
    p[Pelvis] = {0, 0, 467};
    p[Spine] = {0, 0, 551};
    p[Neck] = {20, 0, 742};
    p[Head] = {55, 0, 811};
    p[Tail] = {-51, 0, 469};
    p[Tip] = {-217, 0, 284};
    for (const auto& b : sides) {
        const float s = b.s;
        p[b.arm] = {0, s * 155, 716};
        p[b.elbow] = {-8, s * 216, 559};
        p[b.hand] = hasWings(m.species) ? Vec3(-71, s * 343, 886) : Vec3(114, s * 218, 471);
        p[b.hip] = {-2, s * 66, 463};
        p[b.knee] = {79, s * 99, 292};
        p[b.foot] = {-31, s * 109, floating ? 179.f : 98.f};
        p[b.wing] = {-39, s * 88, 709};
    }
    if (m.species == Gorgon) {
        for (unsigned i = 0; i < coils.size(); ++i)
            p[coils[i]] = Vec3(bend[i]);
        for (auto j : {LeftWing, RightWing, Tail, Tip})
            p[j] = p[Head];
    } else if (m.species == Matriarch) {
        p[Pelvis] = {-21, 0, 352};
        p[Spine] = {85, 0, 404};
        p[Neck] = {132, 0, 615};
        p[Head] = {167, 0, 702};
        p[LeftHand] = {134, 149, 587};
        p[RightHand] = {134, -149, 587};
        p[Tail] = {-254, 0, 409};
        p[Tip] = {-437, 0, 812};
        for (auto b : legs) {
            p[b.start] = {27 + b.fore * 153, b.side * 104, 363};
            p[b.end] = {35 + b.fore * 309, b.side * (416 - 65 * std::abs(b.fore)), 491 + 36 * b.fore};
        }
        rig.stride = rig.height * .43f;
    } else if (!floating)
        rig.stride = rig.height * .51f;
    for (auto& v : p)
        v *= rig.height / 1000;
}

void horns(Mesh& m, float s, float size) {
    const float t = size;
    const Vec3 root = {39, s * 57, 893};
    if (m.species == Sentinel) {
        m.arc(Head, Horn, {root, 30}, {root + Vec3(-83, s * 93, 99), 37},
              {root + Vec3(-103, s * 144, -35), 21}, {root + Vec3(3, s * 64, -66), 1}, JointCount, 12);
        return;
    }
    if (m.species == Glider) {
        m.arc(Head, Horn, {root, 26}, {root + Vec3(-54, s * 34, 15), 29}, {root + Vec3(-155, s * 69, 39), 14},
              {root + Vec3(-211, s * 39, 33 + 48 * t), 1}, JointCount, 11);
        return;
    }
    m.arc(Head, Horn, {root, 29}, {root + Vec3(-80, s * 59, 37), 28},
          {root + Vec3(-110, s * (83 + 12 * t), 105), 11},
          {root + Vec3(16 * t, s * (39 + 11 * t), 96 + 42 * t), .45f}, JointCount, 12);
    if (m.rank || m.species == Matriarch)
        m.spike(Head, Horn, root + Vec3(22, 0, -21), {-54, s * (66 + 17 * t), 58 + 15 * t}, 17, -18);
}

// Square muzzle on the stone guardian, a longer predatory profile on the
// glider and a broken line of enamel under the lips of the horned brute.
void beast(Mesh& m) {
    const bool stone = m.species == Sentinel;
    const float length = stone ? 44.f : m.species == Glider ? 26.f : 0;
    m.loft(Head, Hide,
           {{770, 32, 39, 85},
            {786, 61, 60, 61},
            {827, 88, 85, 46},
            {862, 80, 75, 45},
            {890, 73, 72, 36},
            {913, 51, 59, 18},
            {922, 5, 7, 8}},
           29);
    m.oval(Head, Maw, {111 + length * .45f, 0, 797}, {43 + length * .47f, 48, 23}, 19);
    m.loft(Head, Hide,
           {{755, 9, 13, 101},
            {760, 45 + length * .37f, 41, 99 + length * .45f},
            {780, 61 + length * .42f, 55, 94 + length * .5f},
            {788, 52 + length * .5f, 48, 99 + length * .5f}},
           21);
    m.oval(Head, Sinew, {128 + length * .53f, 0, 823}, {39 + length * .51f, 54, 21}, 19);
    m.oval(Head, Horn, {159 + length, 0, 830}, {18, 36, 16}, 16);
    m.spike(Head, Horn, {117 + length * .49f, 0, 767}, {27, 0, -58}, 24, 8);
    m.tube(Head, Hide, {{135, 0, 838, 11}, {135, 0, 860, 14}, {110, 0, 886, 18}, {74, 0, 903, 8}}, 11);
    if (m.species == Glider)
        for (int i = 0; i < 3 + m.rank; ++i)
            m.spike(Head, Scutes, {83 - 23 * i, 0, 892 + 5 * i}, {-53 - 11 * i, 0, 78 + 12 * m.rank}, 22,
                    -14);
    for (auto b : sides) {
        const float s = b.s;
        horns(m, s, (stone ? .34f : .72f) + m.rank * .31f);
        m.arc(Head, Hide, {88, s * 49, 838, 21}, {65, s * 83, 829, 35}, {24, s * 114, 877, 19},
              {-27, s * (117 + m.rank * 21), 901, 1}, JointCount, 9, .45f);
        m.tube(Head, Maw,
               {{133, s * 8, 846, 7}, {125, s * 30, 851, 17}, {107, s * 56, 866, 12}, {77, s * 69, 882, 2}},
               11);
        m.tube(Head, Iris,
               {{137, s * 14, 847, 1}, {139, s * 31, 851, 7}, {120, s * 51, 863, 6}, {107, s * 58, 870, 1}},
               11);
        m.oval(Head, IrisRim, {145, s * 32, 854}, {2, 2, 6}, 8);
        m.oval(Head, Maw, {175 + length, s * 17, 828}, {6, 9, 6}, 10);
        m.tube(Head, Scutes,
               {{138, s * 3, 858, 8}, {127, s * 38, 873, 18}, {101, s * 68, 888, 15}, {29, s * 89, 906, 2}},
               10);
        m.tube(Head, Hide,
               {{122, s * 4, 873, 9}, {104, s * 37, 888, 13}, {75, s * 63, 901, 7}, {39, s * 65, 917, 1}}, 9);
        m.arc(Head, Hide, {111, s * 46, 778, 16}, {102, s * 73, 781, 18}, {102, s * 74, 820, 21},
              {122, s * 41, 834, 16});
        m.tube(Head, Sinew,
               {{119, s * 39, 827, 16}, {105, s * 71, 830, 19}, {65, s * 75, 844, 12}, {13, s * 81, 848, 3}},
               10);
        m.spike(Head, Horn, {70, s * 65, 800}, {-72, s * 46, -47}, 21, -16);
        if (stone) {
            for (int i = 0; i < 4; ++i)
                m.spike(Head, Scutes, {78 - 24 * i, s * 62, 832 - 5 * i},
                        {-61, s * (47 + 9 * i), -83 - 11 * i}, 20, -5);
        }
        m.tube(Head, Hide,
               {{168 + length, s * 4, 814, 2},
                {158 + length, s * 34, 818, 7},
                {143 + length * .55f, s * 51, 809, 9},
                {98, s * 57, 801, 8}},
               10);
        for (int i = 0; i < 6; ++i) {
            const float a = (i + .5f) * .24f;
            const float x = 116 + length * .55f + (48 + length * .42f) * std::cos(a);
            const float y = s * 49 * std::sin(a);
            const float fang = i == 3 ? 24.f : 4.f * noise(i, 16);
            m.tube(Head, Fang, {{x + 3, y, 815, 5}, {x + 6, y, 807, 4}, {x + 5, y, 800 - fang, .6f}}, 7);
            m.tube(Head, Fang, {{x - 1, y, 780, 5}, {x, y, 787, 4}, {x + 1, y, 794 + fang * .51f, .6f}}, 7);
        }
    }
}

void visage(Mesh& m) {
    const bool serpent = m.species == Gorgon;
    const float w = static_cast<float>(m.rank);
    const Mask mask{Hide, Maw, Mane, Iris, IrisRim, Fang, .96f, serpent ? .16f : .22f, .87f};
    mask.build(m);
    for (int i = -4; i <= 4; ++i) {
        const Vec3 p = {85 - 13 * std::abs(i), i * 11, 890 + 2 * std::abs(i)};
        const Vec3 q = {-46 - w * 11, 22 * i, 930 - 11 * std::abs(i)};
        m.arc(Head, serpent ? Scutes : Feather, {p, 14}, {p + Vec3(-12, 0, 57), 26},
              {q + Vec3(45, 0, 49), 23}, {q, 2}, Head, 8, .58f);
    }
    for (auto b : sides) {
        const float s = b.s;
        if (serpent)
            m.tube(Head, Fang, {{111, s * 15, 813, 2}, {113, s * 15, 808, 1.8f}, {111, s * 15, 803, .5f}}, 7);
        m.tube(Head, Hide, {{54, s * 54, 834, 19}, {40, s * 76, 853, 13}, {-6, s * 92, 887, .7f}}, 11, .52f);
        m.oval(Head, Brass, {51, s * 69, 819}, {5, 6, 12}, 9);
        if (serpent) {
            for (int i = 0; i < 4 + m.rank; ++i) {
                const float f = i / 5.f;
                const auto tip = i % 2 ? b.wing : s > 0 ? Tail : Tip;
                const Vec3 p = {32 - 43 * f, s * (12 + 47 * f), 889 - 45 * f};
                const Vec3 q = {56 + 64 * noise(i, 23), s * (48 + 115 * f), 970 - 195 * f + w * 14};
                m.arc(Head, Scutes, {p, 18}, {p + Vec3(-159, s * 49, 89), 21},
                      {q + Vec3(-28, s * (91 + 47 * f), 72), 12}, {q, 11}, tip, 10);
                m.oval(tip, Hide, q, {25, 16, 13}, 12);
                m.oval(tip, Throat, q + Vec3(9, 0, -9), {16, 12, 5}, 10);
                for (float d : {1.f, -1.f}) {
                    m.oval(tip, Iris, q + Vec3(12, 11 * d, 4), {4, 4, 3}, 7);
                    m.tube(tip, Maw,
                           {{q + Vec3(20, 0, -3), 2},
                            {q + Vec3(37, 0, -5), 1.5f},
                            {q + Vec3(48, d * 6, -11), .4f}},
                           6);
                }
            }
        } else {
            for (int i = 0; i < 8; ++i) {
                const Vec3 p = {71 - 6 * i, s * (16 + 7 * i), 893 - 5 * i};
                m.arc(Head, i % 2 ? Feather : Flight, {p, 19}, {p + Vec3(-15, 0, 65), 31},
                      {p + Vec3(-96, s * 35, 56), 21},
                      {p + Vec3(-174 - w * 34, s * (44 + 6 * i), 62 - 19 * i + 27 * w), .5f}, Neck, 7, .32f);
            }
        }
    }
    m.tube(Head, Brass,
           {{15, -63, 891, 7}, {84, -53, 885, 9}, {110, 0, 877, 9}, {84, 53, 885, 9}, {15, 63, 891, 7}}, 9);
    m.oval(Head, Gem, {116, 0, 881}, {7, 12, 17}, 11);
}

void chest(Mesh& m) {
    const bool lithe = m.species == Harpy || m.species == Gorgon;
    const bool stone = m.species == Sentinel;
    const float w = lithe ? .72f : stone ? 1.14f : 1.f;
    const auto skin = lithe ? Silk : Hide;
    m.oval(Pelvis, skin, {-7, 0, 488}, {81, 118 * w, 81}, 20);
    m.loft(Spine, skin,
           {{472, 62, 102 * w, 0},
            {543, 81, 111 * w, -7},
            {601, 88, 119 * w, -9},
            {668, 108, 162 * w, -15},
            {706, 107, 174 * w, -24},
            {741, 91, 159 * w, -26},
            {786, 63, 82 * w, -3},
            {796, 39, 61 * w, 7}},
           30);
    m.loft(Neck, Hide,
           {{724, 55, 67 * w, 0}, {760, 64, 71 * w, 9}, {801, 58, 65 * w, 26}, {839, 50, 52 * w, 41}}, 21);
    if (lithe) {
        m.loft(
            Spine, Scutes,
            {{542, 87, 86, 1}, {626, 103, 99, 2}, {701, 116, 132, -3}, {729, 95, 125, -8}, {750, 85, 87, -5}},
            32);
        m.loft(Spine, Brass, {{534, 82, 85, 0}, {549, 92, 91, 0}, {558, 93, 95, 0}}, 28);
        m.oval(Spine, Brass, {116, 0, 687}, {17, 39, 57}, 16);
        m.oval(Spine, Gem, {129, 0, 687}, {9, 25, 38}, 15);
        m.loft(Neck, Brass, {{761, 65, 63, 9}, {769, 67, 63, 12}, {778, 63, 57, 16}}, 21);
    }
    for (auto b : sides) {
        const float s = b.s;
        if (lithe) {
            for (int i = 0; i < 4; ++i)
                m.tube(Spine, Brass,
                       {{113.f - i * 7, s * 12, 690.f - 28 * i, 4},
                        {101.f - i * 9, s * 69, 704.f - i * 26, 6},
                        {41, s * (113 - i * 8), 722.f - i * 24, 5},
                        {-54, s * (115 - i * 8), 743.f - i * 27, 3}},
                       8);
        } else {
            m.oval(Spine, Sinew, {67, s * 82, 687}, {56, 93 * w, 67}, 18);
            for (int i = 0; i < 3; ++i) {
                m.oval(Spine, Hide, {77.f - 5 * i, 45 * s, 623.f - i * 41}, {33, 48, 32}, 13);
                m.tube(Spine, Scutes,
                       {{73, s * 60, 636.f - i * 43, 5},
                        {57, s * 101, 662.f - i * 43, 19},
                        {-57, s * 134, 689.f - i * 45, 16},
                        {-111, s * 62, 692.f - i * 46, 5}},
                       8);
            }
        }
        for (int j = 0; j < 4; ++j)
            m.spike(Spine, lithe ? Feather : Scutes, {-121, s * 32, 675.f - j * 34}, {-86, s * 23, 42}, 17,
                    4);
    }
}

void forelimb(Mesh& m, Side b) {
    const bool gorgon = m.species == Gorgon;
    const float s = b.s;
    const float w = gorgon ? .65f : m.species == Glider ? .79f : 1.f;
    const auto shoulder = m.pivot(b.arm), elbow = m.pivot(b.elbow);
    const auto wrist = gorgon || m.species == Brute ? m.pivot(b.hand) : Vec3(122, s * 227, 489);
    const auto hand = hasWings(m.species) ? b.elbow : b.hand;
    m.arc(b.arm, Hide, {shoulder, 64 * w}, {shoulder + Vec3(6, 32 * s, -67), 94 * w},
          {elbow + Vec3(13, 0, 34), 61 * w}, {elbow, 39 * w}, b.elbow, 13);
    m.oval(b.arm, Scutes, shoulder, {81 * w, 78 * w, 72 * w}, 16);
    m.arc(b.elbow, Hide, {elbow, 50 * w}, {elbow + Vec3(28, 27 * s, -52), 78 * w},
          {wrist + Vec3(-38, 0, -11), 46 * w}, {wrist, 33 * w}, hand, 13);
    for (int i = 0; i < 2 + m.rank; ++i)
        m.spike(b.arm, gorgon ? Brass : Horn, shoulder + Vec3(-i * 18, 41 * s, 31),
                {-46, s * (38 + 13 * i), 68 + m.rank * 17}, 19 * w, -12);
    m.spike(b.elbow, gorgon ? Brass : Horn, elbow + Vec3(0, s * 25, -12), {-74, 31 * s, 27}, 26 * w, -9);
    if (gorgon) {
        m.tube(hand, Brass, {{glm::mix(elbow, wrist, .61f), 34}, {glm::mix(elbow, wrist, .95f), 26}}, 15);
        m.oval(hand, Hide, wrist, {37, 29, 29}, 13);
        if (s > 0) {
            m.oval(hand, Brass, wrist + Vec3(57, 0, 31), {48, 42, 37}, 16);
            m.oval(hand, Gem, wrist + Vec3(66, 0, 48), {39, 38, 36}, 16);
        } else {
            const Vec3 tip = wrist + Vec3(47, 0, 132);
            m.tube(hand, Horn, {{wrist + Vec3(-42, 0, -99), 7}, {wrist, 11}, {tip, 11}}, 10);
            m.arc(hand, Brass, {tip, 15}, {tip + Vec3(43, 0, 141), 39}, {tip + Vec3(147, 0, 93), 27},
                  {tip + Vec3(145, 0, 0), .6f}, JointCount, 10, .77f);
        }
    } else {
        m.oval(hand, Hide, wrist, {61 * w, 52 * w, 57 * w}, 16);
    }
    for (int i = -2; i <= 2; ++i) {
        const auto p = wrist + w * Vec3(32, s * i * 19, -6);
        const auto q = p + w * Vec3(53 - i * i * 6, s * i * 11, -68 + 6 * i * i);
        m.tube(hand, Hide, {{p, 16 * w}, {p + w * Vec3(36, 2 * i * s, -9), 13 * w}, {q, 11 * w}}, 9);
        m.arc(hand, Horn, {q, 11 * w}, {q + w * Vec3(1, 0, -29), 9 * w}, {q + w * Vec3(-19, 0, -38), 4 * w},
              {q + w * Vec3(-31, 0, -34), .55f}, JointCount, 7);
    }
}

void hindlimb(Mesh& m, Side b) {
    const float s = b.s;
    const bool flight = flies(m.species);
    const auto hip = m.pivot(b.hip), knee = m.pivot(b.knee), foot = m.pivot(b.foot);
    const float w = flight ? .73f : 1.f;
    m.arc(b.hip, Hide, {hip, 66 * w}, {hip + Vec3(37, 24 * s, -48), 91 * w}, {knee + Vec3(4, 0, 60), 78 * w},
          {knee, 43 * w}, b.knee, 13);
    m.oval(b.knee, Scutes, knee, {54 * w, 47 * w, 55 * w}, 13);
    m.arc(b.knee, Hide, {knee, 47 * w}, {knee + Vec3(-53, s * 29, -35), 52 * w},
          {foot + Vec3(-29, 3 * s, 52), 36 * w}, {foot, 29 * w}, b.foot, 12);
    m.spike(b.knee, Horn, knee + Vec3(0, s * 32, 0), {-38, 32 * s, 56}, 14 * w, 0);
    const auto pivot = foot + Vec3(46, 0, flight ? -38.f : -52.f);
    m.tube(b.foot, Scutes, {{foot, 34 * w}, {pivot, 37 * w}, {pivot + Vec3(39, 0, -7), 39 * w}}, 13);
    for (int i = -1; i <= 1; ++i) {
        const Vec3 p = pivot + Vec3(20, 14 * i, -7),
                   q = pivot + Vec3(88 - 12 * std::abs(i), 45 * i, flight ? -38.f : -17.f);
        m.tube(b.foot, Hide, {{p, 20 * w}, {p + Vec3(28, 17 * i, 7), 19 * w}, {q, 17 * w}}, 9);
        m.arc(b.foot, Horn, {q, 16 * w}, {q + Vec3(31, 9 * i, -9), 13 * w},
              {q + Vec3(28, 9 * i, flight ? -37.f : -23.f), 7 * w},
              {q + Vec3(14, 8 * i, flight ? -46.f : -24.f), .46f}, JointCount, 7);
    }
    if (!flight)
        m.loft(b.foot, Scutes, {{0, 63, 45, 29}, {8, 74, 51, 27}, {38, 68, 51, 14}, {63, 37, 38, 2}}, 14,
               {0, foot.y, 0});
    else
        m.spike(b.foot, Horn, foot, {-51, s * 11, -39}, 17, -29);
}

// The wrist rotates separately from the shoulder. Each bat digit follows
// the same bowed contour as both neighbouring panels, including its weights.
void sail(Mesh& m, Side b) {
    const float s = b.s;
    const bool stone = m.species == Sentinel;
    const auto root = m.pivot(b.wing), wrist = m.pivot(b.hand);
    const float size = stone ? .86f : 1.f;
    const float stretch = size * (1 + .066f * m.rank);
    const auto elbow = Vec3(-141, s * 228, 779);
    m.tube(b.wing, Hide, {{root, 48}, {elbow, 28}, {wrist, 24}}, 12, 1, b.hand);
    m.spike(b.hand, Horn, wrist, {15, s * 25, 83 + m.rank * 12}, 22, 29);
    const std::array<Vec3, 6> tips{{{-221, s * 671 * stretch, 719},
                                    {-322, s * 576 * stretch, 546},
                                    {-358, s * 437 * stretch, 442},
                                    {-349, s * 312 * stretch, 381},
                                    {-256, s * 192 * stretch, 373},
                                    {-124, s * 84, 475}}};
    const auto digit = [&](int i, float v) {
        const Vec3 fingerBend = {33.f - i * 11, s * (62 - 12 * i), 97.f - 21 * i};
        return glm::mix(wrist, tips[i], v) + std::sin(pi * v) * fingerBend;
    };
    for (int i = 0; i < 6; ++i) {
        std::array<Vec4, 16> line;
        for (unsigned j = 0; j < line.size(); ++j) {
            const float v = float(j) / (line.size() - 1);
            line[j] = {digit(i, v), 1 + (1 - v) * (i ? 16 : 25)};
        }
        m.path(b.hand, i == 0 ? Hide : Scutes, line, 9, 1, i >= 4 ? b.wing : b.hand);
        if (i == 5)
            continue;
        m.surface(
            b.hand, Web, 11, 15,
            [&](float u, float v, int) {
                const float f = s > 0 ? u : 1 - u;
                const float bow = std::sin(pi * f);
                const Vec3 p = glm::mix(digit(i, v), digit(i + 1, v), f);
                const auto q = p + bow * Vec3(-36 * std::sin(v * pi), 0, 53 * v * v) +
                               Vec3(4 * std::sin(3 * pi * u) * v, 0, 0);
                const float blend = ease(.24f, .93f, v) * (i >= 4 ? 1 : i == 3 ? f : 0.f);
                return Vertex{q, blend};
            },
            false, b.wing);
    }
    m.surface(
        b.wing, Web, 13, 14,
        [&](float u, float v, int) {
            const float t = s > 0 ? u : 1 - u;
            const Vec3 edge = glm::mix(root, tips[5], v);
            const auto p = glm::mix(edge, digit(5, v), t);
            return Vertex{p + Vec3(-47 * std::sin(pi * t) * (1 - v), 0, 0), t * (1 - ease(.24f, .93f, v))};
        },
        false, b.hand);
    for (int i = 0; i < 3 + m.rank; ++i) {
        const float f = .23f + .16f * i;
        m.spike(b.wing, Horn, glm::mix(root, elbow, f), {-62, s * 13, 52 + 8 * i}, 13, -16);
    }
}

// A plumage vane has a curved rachis, a broad inner half and a cut tip.
void feather(Mesh& m, Joint base, Joint tip, Dye shade, Vec3 p, Vec3 q, float width, float bow) {
    const auto d = unit(q - p, {0, 0, -1});
    const auto axis = unit(glm::cross(d, Vec3(1, 0, 0)), {0, 1, 0});
    const auto n = glm::cross(d, axis);
    m.surface(
        base, shade, 8, 10,
        [&](float u, float v, int) {
            const float a = turn * u;
            const float w = width * (.03f + std::sin(pi * (.1f + .89f * v)) * (1 + v * .44f));
            const float offset = std::sin(a);
            const auto point = glm::mix(p, q, v) + Vec3(bow * std::sin(pi * v), 0, 0) +
                               w * (axis * offset + n * (.19f * std::cos(a) - .24f * std::abs(offset)));
            return Vertex{point, ease(.24f, .93f, v)};
        },
        true, tip);
}
void fan(Mesh& m, Side b) {
    const float s = b.s;
    const auto root = m.pivot(b.wing), wrist = m.pivot(b.hand);
    const auto elbow = Vec3(-79, s * 236, 766);
    m.tube(b.wing, Feather, {{root, 67}, {elbow, 56}, {wrist, 43}}, 18, 1, b.hand);
    m.spike(b.hand, Horn, wrist, {19, s * 46, 61}, 13, 27);
    for (int i = 0; i < 12; ++i) {
        const float f = i / 11.f;
        const auto p = glm::mix(elbow, wrist, f);
        const auto q = Vec3(-238 + 199 * f, s * (339 + 382 * f + m.rank * 24), 429 + 552 * f - 38 * f * f);
        feather(m, b.hand, b.hand, Flight, p, q, 33, 15);
    }
    for (int i = 0; i < 9; ++i) {
        const float f = i / 8.f;
        const auto p = glm::mix(root, elbow, f);
        const auto q = Vec3(-147 - 126 * f, s * (117 + 238 * f), 462 - 47 * f);
        feather(m, b.wing, b.wing, Flight, p, q, 36, 24);
    }
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 17; ++i) {
            const float f = i / 16.f;
            auto p = glm::mix(root, wrist, f) + Vec3(34 + j * 15, 0, -8.f);
            auto q = p + Vec3(-54, s * (37 + f * f * 157), -159 + 61 * j - 47 * std::sin(f * pi) + 71 * f);
            feather(m, f > .6f ? b.hand : b.wing, f > .6f ? b.hand : b.wing, Feather, p, q, 28, 19);
        }
    }
    for (int i = 0; i < 5; ++i) {
        const Vec3 p = {-32.f, s * (38 + 10 * i), 498};
        const Vec3 q = {-278.f - 53 * m.rank, s * (51 + i * 47), 178.f + 32 * i};
        feather(m, Tail, Tip, i % 2 ? Feather : Flight, p, q, 43, -66);
    }
}

void tail(Mesh& m) {
    const Vec3 a = m.pivot(Tail), b = m.pivot(Tip);
    const auto p = b + Vec3(-116, 113, 132);
    m.arc(Tail, Scutes, {a, 43}, {a + Vec3(-89, 0, -23), 37}, {b + Vec3(-33, -31, -54), 29}, {b, 22}, Tip,
          12);
    m.arc(Tip, Scutes, {b, 23}, {b + Vec3(-142, 72, -87), 19}, {p + Vec3(68, 93, -28), 16}, {p, 10}, Tip, 11);
    m.spike(Tip, Horn, p, {-64, 22, 91}, 22, -27);
    for (int i = 0; i < m.rank + 1; ++i)
        m.spike(Tail, Horn, a + Vec3(-55 - 21 * i, 0, -17 * i), {-52, 0, 34}, 16, -24);
}
void coil(Mesh& m) {
    // Catmull-Rom interpolation through seven ground anchors.
    m.surface(Pelvis, Scutes, 30, 66, [&](float u, float v, int) {
        const float t = v * 6;
        const int i = std::min(5, static_cast<int>(t));
        const float f = t - i;
        const auto a = bend[std::max(i - 1, 0)], b = bend[i], c = bend[i + 1], d = bend[std::min(i + 2, 6)];
        const auto eval = [&](float x) {
            return b + .5f * x *
                           ((c - a) + x * ((2.f * a - 5.f * b + 4.f * c - d) + x * (3.f * (b - c) + d - a)));
        };
        const auto w = eval(f);
        const auto tangent = unit(Vec3(eval(f + .002f) - eval(f - .002f)), {-1, 0, 0});
        const auto side = unit(glm::cross(tangent, {0, 0, 1}), {0, 1, 0});
        const auto up = glm::cross(tangent, side);
        Vec3 p = Vec3(w) + w.w * (side * std::cos(u * turn) + up * std::sin(u * turn));
        p.z = std::max(0.f, p.z);
        return Vertex{p, ease(0, 1, f), coils[i], coils[i + 1]};
    });
    m.arc(RightFoot, Scutes, {bend.back()}, {-387, -12, 24, 18}, {-478, -81, 47, 12}, {-494, -28, 101, .6f});
    m.loft(Pelvis, Brass, {{432, 86, 93, -14}, {451, 97, 103, -7}, {476, 96, 105, 0}, {498, 85, 98, 0}}, 24);
    for (int i = 0; i < 9; ++i) {
        const float a = i * turn / 9;
        m.spike(Pelvis, Brass, {84 * std::cos(a), 98 * std::sin(a), 465},
                {18 * std::cos(a), 24 * std::sin(a), -73}, 16, 10);
    }
}

Vec3 support(Limb b) {
    return {42 + b.fore * 412, b.side * (484 - 69 * std::abs(b.fore)), 0};
}

void queen(Mesh& m) {
    m.oval(Pelvis, Hide, {-74, 0, 339}, {267, 191, 154}, 28);
    for (int i = 0; i < 5; ++i) {
        const float d = static_cast<float>(std::abs(i - 2));
        m.oval(Pelvis, Scutes, {99.f - i * 86, 0, 380.f - 9 * d}, {88, 206 - 27 * d, 142 - 22 * d}, 19);
    }
    m.loft(Spine, Hide,
           {{352, 97, 125, 79},
            {433, 89, 123, 99},
            {501, 101, 148, 103},
            {567, 127, 156, 107},
            {615, 115, 126, 105},
            {676, 67, 82, 114}},
           25);
    m.oval(Neck, Throat, {139, 0, 646}, {66, 78, 85}, 19);
    m.oval(Head, Scutes, {172, 0, 736}, {108, 111, 118}, 25);
    m.oval(Head, Maw, {249, 0, 689}, {43, 63, 43}, 18);
    m.oval(Head, Hide, {253, 0, 648}, {47, 65, 28}, 18);
    m.arc(Tail, Scutes, {-182, 0, 379, 98}, {-519, 0, 382, 71}, {-572, 0, 692, 52}, {m.pivot(Tip), 45}, Tip,
          16);
    m.arc(Tip, Scutes, {m.pivot(Tip), 46}, {-332, 0, 918, 44}, {-162, 0, 963, 41}, {-102, 0, 910, 69}, Tip,
          14);
    m.oval(Tip, Gem, {-93, 0, 905}, {65, 56, 67}, 18);
    m.spike(Tip, Horn, {-54, 0, 905}, {52, 0, -163}, 43, 88);
    for (auto b : sides) {
        const float s = b.s;
        m.arc(Head, Horn, {207, 78 * s, 758, 33}, {132, 160 * s, 778, 35}, {41, 164 * s, 952, 19},
              {-64, 211 * s, 988, .7f}, Head, 12);
        for (int i = 0; i < 4; ++i) {
            const auto p = Vec3(275 - 17 * i, s * (24 + 21 * i), 754 - 5 * i + 9 * (i % 2));
            m.oval(Head, Maw, p, {14, 21, 19}, 12);
            m.oval(Head, Iris, p + Vec3(9, s * 5, 1), {12, 13, 11}, 11);
            m.oval(Head, IrisRim, p + Vec3(20, s * 6, 1), {3, 4, 9}, 8);
            m.oval(Head, Fang, p + Vec3(21, s * 3, 6), {1, 2, 2}, 7);
            m.spike(Head, Horn, {144, s * (31 + 21 * i), 815 - 8 * i}, {-49, s * (35 + 22 * i), 146 - 17 * i},
                    24, -11);
            m.tube(Spine, Scutes,
                   {{228 - i * 8, 0, 559.f - i * 42, 11},
                    {206 - i * 7, s * 95, 587.f - i * 41, 27},
                    {102, s * 147, 621.f - i * 44, 19},
                    {26, s * 106, 651.f - i * 43, 8}},
                   11);
            m.tube(Head, Fang,
                   {{284 - 4 * i, s * (8 + 15 * i), 723, 8},
                    {302 - i * 3, s * (8 + 15 * i), 701, 6},
                    {302 - i * 3, s * (8 + 15 * i), 672 + 18 * noise(i, 5), 1}},
                   7);
            m.tube(Head, Fang,
                   {{290 - 5 * i, s * (7 + 14 * i), 650, 8},
                    {295 - i * 4, s * (7 + 14 * i), 671, 6},
                    {291 - i * 4, s * (8 + 15 * i), 682 + 11 * noise(i, 8), 1}},
                   7);
            m.spike(Pelvis, Horn, {67 - i * 86, s * 142, 426}, {-64, s * 75, 86}, 19, -8);
        }
        m.arc(Head, Horn, {217, s * 77, 706, 31}, {289, s * 139, 623, 28}, {395, s * 76, 603, 14},
              {332, s * 12, 683, 1});
        m.arc(Head, Hide, {286, s * 1, 761, 13}, {267, s * 26, 791, 20}, {220, s * 81, 795, 22},
              {132, s * 122, 749, 3});
        const auto base = m.pivot(b.hand);
        m.arc(b.hand, Scutes, {base, 57}, {base + Vec3(43, s * 91, 78), 65},
              {base + Vec3(145, s * 127, 22), 52}, {base + Vec3(184, s * 117, 31), 34}, b.hand, 13);
        m.oval(b.hand, Scutes, base + Vec3(189, s * 115, 30), {78, 64, 85}, 17);
        for (float d : {1.f, -1.f}) {
            const auto p = base + Vec3(219, s * 113, 34 + 45 * d);
            m.arc(b.hand, Horn, {p, 41}, {p + Vec3(72, -s * 4, 24 * d), 38},
                  {p + Vec3(130, -s * 51, 8 * d), 22}, {p + Vec3(133, -s * 79, -35 * d), 1}, b.hand, 12);
        }
    }
    for (const auto& leg : legs) {
        const auto base = m.pivot(leg.start), knee = m.pivot(leg.end), foot = support(leg);
        const float s = leg.side;
        m.arc(leg.start, Hide, {base, 66}, {base + Vec3(17, s * 101, 7), 72},
              {knee + Vec3(12, -s * 87, 0), 46}, {knee, 44}, leg.end, 12);
        m.oval(leg.end, Scutes, knee, {51, 53, 62}, 15);
        m.spike(leg.end, Horn, knee, {leg.fore * 41, s * 59, 77}, 30, -12);
        m.arc(leg.end, Scutes, {knee, 43}, {knee + Vec3(26, s * 129, -105), 43},
              {foot + Vec3(-39, s * 72, 82), 19}, {foot + Vec3(0, 0, 18), 8}, leg.end, 11);
        m.tube(leg.end, Horn,
               {{foot + Vec3(-14, s * 14, 52), 17},
                {foot + Vec3(0, 0, 16), 11},
                {foot + Vec3(25, -s * 14, 2), 1}},
               9);
    }
}

struct Motion {
    const Rig& rig;
    Species kind;
    BonePalette bones;
    float scale, fall, breath, wind, hit, cast, look, reach, time, phase, walk;
    bool walking;
    Motion(const Rig& model, Pose pose, double seconds, float duration)
        : rig(model), kind(static_cast<Species>(rig.variant / 3)), scale(rig.height / 1000),
          walking(pose == Pose::Walking) {
        bones.fill(glm::mat4(1));
        const double t = std::max(0., seconds);
        const float f = static_cast<float>(std::min(1., t / std::max(.1f, duration)));
        const float period = duration > 0 ? duration : 1.f;
        phase = static_cast<float>(std::fmod(t, period) / period);
        walk = walking ? std::sin(turn * phase) : 0;
        fall = pose == Pose::Dead ? 1 : pose == Pose::Dying ? ease(.02f, .97f, f) : 0;
        time = static_cast<float>(std::fmod(t, 3600.));
        breath = (1 - fall) * std::sin(time * 2.71f + .59f * rig.variant);
        const float pause = ease(.01f, .27f, f) * ease(.94f, .59f, f);
        reach = pose == Pose::MeleeAttack ? ease(.23f, .49f, f) * ease(.94f, .57f, f) : 0;
        wind = pose == Pose::MeleeAttack ? ease(0, .24f, f) * ease(.44f, .25f, f) : 0;
        hit = pose == Pose::Hit ? pause : 0;
        cast = pose == Pose::RangedAttack ? pause : 0;
        look = pose == Pose::Fidget ? pause : 0;
    }

    void move(Joint j, Joint parent, Vec3 d, Vec3 a = {}) {
        auto p = glm::translate(bones[parent], rig.pivots[j] + scale * d);
        if (a.z)
            p = glm::rotate(p, a.z, {0, 0, 1});
        if (a.y)
            p = glm::rotate(p, a.y, {0, 1, 0});
        if (a.x)
            p = glm::rotate(p, a.x, {1, 0, 0});
        bones[j] = glm::translate(p, -rig.pivots[j]);
    }

    Vec3 step(float offset, float lift) const {
        if (!walking)
            return {};
        const float f = std::fmod(phase + offset, 1.f);
        const float dx = rig.strideLength() / scale * (.29f - f + ease(.58f, 1, f));
        const float dz = lift * sq(std::sin(pi * std::max(0.f, f - .58f) / .42f));
        return {dx, 0, dz};
    }

    void trunk() {
        const float sway = walking ? std::cos(turn * phase) : 0;
        if (flies(kind)) {
            const float flap = std::sin(time * (kind == Harpy ? 5.6f : 7.2f));
            move(Pelvis, Pelvis, {76 * reach - 42 * wind, 15 * walk, 23 + 16 * flap + 15 * walk});
        } else if (kind == Gorgon) {
            for (unsigned i = 0; i < coils.size(); ++i) {
                const float a = time * (walking ? 6.7f : 2.42f) - i * 1.24f;
                const float width = (walking ? 54 : 22) + i * 2.f;
                move(coils[i], coils[i], {width * .47f * std::cos(a), width * std::sin(a), 0},
                     {0, 0, .19f * std::sin(a)});
            }
        } else {
            move(Pelvis, Pelvis, {0, 21 * sway, 12 * sq(walk)});
        }
        move(Spine, Pelvis, {35 * reach - 7 * hit, 0, 5 * breath},
             {.05f * sway, .032f * breath + .27f * reach - .18f * wind - .29f * hit,
              .13f * walk + .22f * reach - .17f * wind});
        move(Neck, Spine, {0, 0, 0}, {0, -.11f * reach - .12f * cast, -.08f * walk});
        move(Head, Neck, {21 * reach, 0, 2 * breath},
             {.14f * look, .12f * hit - .047f * breath, .115f * breath + .47f * look - .17f * reach});
        if (kind == Gorgon) {
            int j = 0;
            for (auto joint : {Tail, LeftWing, Tip, RightWing}) {
                const float turnHead = std::sin(time * 3.1f + j * 1.44f);
                move(joint, Head, {13 * turnHead, 0, 10 * breath},
                     {.069f * turnHead, .13f * turnHead + .39f * reach, .24f * turnHead});
                ++j;
            }
        } else {
            move(Tail, Pelvis, {0, 0, 4 * breath},
                 {0, .08f * breath + .12f * walk, .22f * walk + .18f * breath});
            move(Tip, Tail, {0, 0, 0}, {.12f * breath, .16f * cast, .24f * breath + .21f * wind});
        }
    }

    void limbs(Side b) {
        const float s = b.s;
        if (kind != Harpy) {
            const float extend = (s < 0 ? reach : .33f * reach) + .81f * cast;
            move(b.arm, Spine, {0, 0, 0},
                 {s * (.08f * breath + .34f * wind + .24f * cast),
                  .26f * s * walk - .91f * extend + .41f * wind, s * (.11f * look + .21f * cast)});
            move(b.elbow, b.arm, {0, 0, 0},
                 {.07f * breath, -.26f * cast - .73f * wind - .31f * look, .08f * breath});
            if (!hasWings(kind))
                move(b.hand, b.elbow, {0, 0, 0},
                     {s * .15f * wind, .12f * breath + .57f * extend, .12f * cast});
        }
        if (hasWings(kind)) {
            const float t = time * (kind == Harpy ? 5.6f : 7.2f);
            const float flex = flies(kind) ? .39f : .064f;
            const float flap = flex * std::sin(t - .64f);
            const float tip = flex * .57f * std::sin(t - 1.47f);
            move(b.wing, Spine, {0, 0, 0},
                 {s * (flap - .17f * reach + .091f * cast), .083f * walk, s * (.14f * cast - .12f * wind)});
            move(b.hand, b.wing, {0, 0, 0},
                 {s * tip, .13f * breath, s * (.18f * std::sin(t - 1.11f) - .21f * reach)});
        }
        if (kind == Gorgon)
            return;
        if (flies(kind)) {
            move(b.hip, Pelvis, {0, 0, 0}, {s * .13f, .29f * s * walk - .89f * reach + .21f * wind, 0});
            move(b.knee, b.hip, {0, 0, 0}, {0, -.11f * breath + .36f * reach, .04f * walk});
            move(b.foot, b.knee, {0, 0, 0}, {s * .07f, .11f * breath - .21f * reach, 0});
        } else {
            const auto d = step(s > 0 ? .25f : .75f, 67);
            move(b.foot, b.foot, d);
            move(b.knee, b.knee, d * .66f + Vec3(.55f * d.z, 0, 0), {0, -d.x * .0014f, 0});
            move(b.hip, Pelvis, {0, 0, 0}, {0, -d.x * .0031f - d.z * .0021f, 0});
        }
    }

    void brood() {
        for (auto b : legs) {
            const auto d = step((b.fore == 0) == (b.side > 0) ? .25f : .75f, 92);
            move(b.start, Pelvis, d * .29f, {b.side * d.z * .0011f, 0, -b.side * d.x * .0013f});
            move(b.end, b.end, d);
        }
        for (auto b : sides)
            move(b.hand, Spine, {53 * reach - 21 * wind, 0, 13 * breath},
                 {b.s * (.11f * breath + .26f * cast), .23f * wind + .28f * reach,
                  b.s * (.31f * wind - .53f * reach)});
        move(Tail, Pelvis, {0, 0, 0},
             {.06f * breath, .057f * breath - .23f * wind + .23f * cast, .057f * walk});
        move(Tip, Tail, {0, 0, 0}, {0, .14f * breath + .21f * reach - .24f * cast, .17f * look});
    }

    void collapse() {
        // Solid creatures fall forward. The final support is the foremost
        // point of their bind pose. Low, coiled bodies settle in place.
        const float f = ease(.07f, 1, fall);
        const bool low = kind == Gorgon || kind == Matriarch;
        const float tilt = low ? 0 : f * pi * .5f;
        const float k = low ? .33f : .61f;
        const auto sink = glm::translate(glm::mat4(1), Vec3(0, 0, rig.lyingHeight * std::sin(tilt)));
        const auto topple = glm::rotate(sink, tilt, {0, 1, 0});
        const auto down =
            glm::scale(glm::mat4(1), {1, 1 - (hasWings(kind) ? .33f : .06f) * f, 1 - f * (1 - k)});
        for (unsigned j = 0; j < JointCount; ++j) {
            const float mix = ease(0, .22f, fall);
            const auto stop = bones[j] * (1 - mix) + glm::mat4(1) * mix;
            bones[j] = down * topple * stop;
        }
    }
};
} // namespace

void buildFiend(Actor& actor, const core::Image&, u32 variant) {
    actor.rig.variant = variant % 16;
    Mesh m(actor);
    skeleton(m);
    actor.surface.picture = atlas(actor.rig.variant);
    if (m.species == Matriarch) {
        queen(m);
    } else {
        chest(m);
        if (m.species == Harpy || m.species == Gorgon)
            visage(m);
        else
            beast(m);
        if (m.species == Gorgon)
            coil(m);
        else if (m.species != Harpy)
            tail(m);
        for (auto b : sides) {
            if (m.species != Harpy)
                forelimb(m, b);
            if (m.species != Gorgon)
                hindlimb(m, b);
            if (m.species == Harpy)
                fan(m, b);
            else if (hasWings(m.species))
                sail(m, b);
        }
    }
    actor.rig.lyingHeight = std::ranges::max_element(actor.surface.positions, {}, &Vec3::x)->x;
}

BonePalette animateFiend(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    Motion motion(rig, pose, seconds, duration);
    motion.trunk();
    if (motion.kind == Matriarch)
        motion.brood();
    else
        for (auto b : sides)
            motion.limbs(b);
    if (motion.fall > 0)
        motion.collapse();
    return motion.bones;
}
} // namespace mm6r::assets
