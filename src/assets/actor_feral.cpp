#include "mm6r/assets/actor.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

#include "drake_mesh.h"

namespace mm6r::assets {
namespace {
using namespace drake;
enum Tribe : u32 { Goblin, Jackal, Archer, Bull, Ogre, Wolf };
constexpr Vec3 kFront{1, 0, 0};
// These meshes have a separate material atlas. Reuse the reptilian atlas
// layout so the same loft, patch and keratin tools work on either species.
constexpr Hide kCoat = Flank, kSkin = Scale, kLeather = Plate, kCloth = Bib, kSteel = Ridge, kGold = Tongue,
               kWood = Membrane;

struct Build {
    float mass, shoulder, hip, stoop, eyeLine, heel, arm, stride;
    Vec3 pigment, marking, cloth;
};
constexpr std::array<Build, 6> kTribes{{{0.95f,
                                         0.146f,
                                         0.065f,
                                         0.111f,
                                         0.849f,
                                         0.067f,
                                         0.394f,
                                         0.421f,
                                         {101, 116, 63},
                                         {153, 151, 95},
                                         {133, 59, 35}},
                                        {0.92f,
                                         0.147f,
                                         0.061f,
                                         0.056f,
                                         0.836f,
                                         0.105f,
                                         0.365f,
                                         0.487f,
                                         {91, 69, 52},
                                         {191, 150, 95},
                                         {53, 111, 118}},
                                        {0.94f,
                                         0.139f,
                                         0.061f,
                                         0.071f,
                                         0.83f,
                                         0.094f,
                                         0.381f,
                                         0.458f,
                                         {58, 95, 77},
                                         {163, 147, 88},
                                         {121, 54, 36}},
                                        {1.27f,
                                         0.191f,
                                         0.087f,
                                         0.093f,
                                         0.813f,
                                         0.089f,
                                         0.389f,
                                         0.446f,
                                         {74, 46, 33},
                                         {157, 103, 66},
                                         {123, 42, 29}},
                                        {1.39f,
                                         0.203f,
                                         0.091f,
                                         0.092f,
                                         0.837f,
                                         0.072f,
                                         0.425f,
                                         0.414f,
                                         {131, 109, 75},
                                         {178, 151, 103},
                                         {74, 86, 65}},
                                        {1.13f,
                                         0.181f,
                                         0.075f,
                                         0.161f,
                                         0.772f,
                                         0.123f,
                                         0.419f,
                                         0.519f,
                                         {64, 66, 71},
                                         {141, 132, 116},
                                         {92, 61, 48}}}};

float speck(int x, int y) {
    u32 bits = static_cast<u32>(x) * 5649829u + static_cast<u32>(y) * 9981327u;
    bits = (bits ^ (bits >> 15)) * 2098499u;
    return static_cast<float>((bits ^ (bits >> 11)) & 65535) / 65535.0f - 0.5f;
}

Vec3 mix(Vec3 a, Vec3 b, float f) {
    return a + (b - a) * f;
}

bool fur(Tribe tribe) {
    return tribe == Jackal || tribe == Bull || tribe == Wolf;
}

core::Image raiment(Tribe tribe, float rank) {
    constexpr int side = 160;
    core::Image canvas(side * 4, side * 4);
    const auto& build = kTribes[tribe];
    const auto base = mix(build.pigment, build.marking, rank * 0.125f);
    const auto dark = base * 0.62f;
    const auto cloth = mix(build.cloth, Vec3(129, 90, 43), 0.19f * rank);
    const auto channel = [](float f) { return static_cast<u8>(std::clamp(f, 0.0f, 255.0f)); };
    for (std::size_t i = 0; i < kAtlas.size(); ++i) {
        const auto material = static_cast<Hide>(i);
        const auto tile = kAtlas[i];
        for (int y = 0; y < tile.height * side; ++y) {
            for (int x = 0; x < side; ++x) {
                const float u = (x + 0.5f) / side, v = (y + 0.5f) / (side * tile.height);
                const float grain = speck(x, y);
                const float spot = speck(x / 3, y / 3);
                const float sweep = std::sin(17 * u + 21 * v) + 0.44f * std::sin(31 * u - 33 * v);
                Vec3 colour;
                switch (material) {
                case kCoat:
                case kSkin: {
                    colour = base;
                    if (fur(tribe)) {
                        const float flow = x + 3.7f * sweep + 1.2f * std::sin(42 * u + 37 * v) + 0.8f * grain;
                        const int lock = static_cast<int>(flow);
                        const float streak = speck(lock, y / 18) + 0.38f * speck(lock / 3, y / 37);
                        const float bleach = ease(-0.7f, 1.2f, sweep - 1.3f * v + 0.23f);
                        colour = mix(dark, build.marking, 0.23f + 0.44f * bleach + 0.37f * streak);
                    } else if (tribe == Archer) {
                        const float row = v * (material == kCoat ? 52 : 23) + 0.22f * sweep;
                        const float col = 22 * u + 0.5f * (static_cast<int>(row) & 1) + 0.15f * sweep;
                        const float a = std::abs(2 * (col - std::floor(col)) - 1);
                        const float b = std::abs(2 * (row - std::floor(row)) - 1);
                        const float edge = std::max(a, b + 0.36f * a * a);
                        colour = mix(base, build.marking, 0.18f + 0.21f * sweep + 0.11f * spot);
                        colour *= 1.09f - 0.44f * ease(0.72f, 1.09f, edge);
                    } else {
                        const float freckle = ease(0.37f, 0.5f, 0.71f * spot + 0.28f * grain);
                        colour *= 0.98f + 0.09f * sweep + 0.074f * spot - 0.31f * freckle;
                        colour += Vec3(12, -6, -5) * std::sin(13 * u + 7 * v);
                    }
                    colour *= 0.89f + 0.17f * std::sin(kPi * v);
                    break;
                }
                case kLeather: {
                    const float ridge = std::abs(2 * v - 1);
                    const float seam = ease(0.913f, 0.962f, ridge);
                    const float stitches = std::sin(u * 48 * kPi);
                    colour = Vec3(91, 54, 33) * (0.97f + 0.14f * sweep + 0.17f * spot - 0.38f * seam);
                    if (ridge > 0.81f && ridge < 0.87f && stitches > 0)
                        colour = Vec3(169, 126, 78);
                    break;
                }
                case kCloth: {
                    const float weave = ((x ^ y) & 2) ? 0.08f : -0.08f;
                    const float trim = std::abs(2 * v - 1);
                    const float tooth = std::abs(std::sin(23 * kPi * u));
                    const float braid = ease(0.805f, 0.83f, trim + 0.087f * tooth) *
                                        (1 - ease(0.875f, 0.91f, trim + 0.087f * tooth));
                    colour = mix(cloth, Vec3(187, 145, 77), braid) *
                             (0.89f + weave + 0.08f * sweep + 0.11f * spot);
                    break;
                }
                case kSteel:
                case kGold: {
                    const float edge = 0.12f * std::sin(10 * u + 7 * v) + 0.17f * spot;
                    const float cut = std::abs(std::sin(201 * v + 121 * u + 0.17f * sweep));
                    colour = (material == kSteel ? Vec3(129, 132, 134) : Vec3(184, 133, 62)) *
                             (0.83f + edge - 0.16f * (1 - ease(0, 0.1f, cut)));
                    break;
                }
                case kWood:
                case Horn:
                case Tooth: {
                    const float fibre =
                        0.084f * std::sin(119 * u + 5 * v + 0.9f * sweep) + 0.051f * std::sin(113 * v);
                    colour = material == kWood ? Vec3(103, 61, 33)
                             : material == Tooth
                                 ? mix(Vec3(147, 119, 75), Vec3(230, 208, 161), ease(0, 0.65f, v))
                                 : mix(Vec3(155, 131, 93), Vec3(48, 41, 33), ease(0.16f, 0.96f, v));
                    colour *= 0.94f + fibre;
                    break;
                }
                case Cornea: {
                    const float a = (u - 0.5f) * 1.78f, b = v - 0.5f, r = std::hypot(a, b);
                    const float pupil = tribe == Archer ? std::abs(a) + 0.6f * b * b : r;
                    const float radius = tribe == Archer ? 0.051f : 0.194f;
                    const float iris = ease(radius, radius + 0.027f, pupil) * (1 - ease(0.36f, 0.445f, r));
                    colour =
                        Vec3(12, 9, 7) +
                        Vec3(145, 87, 38) * (iris * (0.91f - b + 0.18f * std::sin(47 * std::atan2(a, b))));
                    break;
                }
                case Mouth:
                    colour = Vec3(52, 23, 22) * (0.94f + 0.12f * sweep);
                    break;
                case Pit:
                    colour = Vec3(14, 12, 11) + Vec3(31, 24, 22) * (0.5f + 0.5f * std::cos(kPi * v));
                    break;
                }
                colour *= 1 + 0.12f * grain;
                canvas.at(tile.x * side + x, tile.y * side + y) = {channel(colour.x), channel(colour.y),
                                                                   channel(colour.z), 255};
            }
        }
    }
    return canvas;
}

constexpr Vec3 kHaft{0.422f, 0, 0.907f};
constexpr Vec3 kEdge{0.907f, 0, -0.422f};

struct Warrior : Mesh {
    Tribe tribe;
    float rank;
    const Build& shape;
    float bulk;
    Vec3 face;

    Vec3& pivot(Joint j) { return actor.rig.pivots[j]; }
    bool snout() const { return tribe == Archer || fur(tribe); }
    bool cuirass() const { return tribe == Goblin || tribe == Bull || tribe == Archer; }
    void profile(Hide material, std::initializer_list<Ring> rings, int count = 16, float facet = 0.27f) {
        loft(material, rings, count, 3, facet);
    }
    void strip(Hide material, Joint joint, Vec3 a, Vec3 b, float r, float f = 0.001f, Vec3 bend = {}) {
        spur(material, {joint}, a, b, bend, r, f, 1, 10, 5);
    }

    // Overlapping, swept locks. A central ridge catches the light, while
    // two curled edges keep the projected outline irregular.
    void locks(Binding skin, Vec3 root, Vec3 tangent, Vec3 normal, int count, float wide, float length) {
        const auto facing = unit(normal);
        const auto across = unit(glm::cross(tangent, facing));
        for (int i = 0; i < count; ++i) {
            const float f = (i + 0.5f) / count - 0.5f;
            const float offset = speck(i, count);
            const auto base = root + across * (wide * f) - facing * (wide * f * f * 0.31f);
            const auto fall = tangent * (length * (1 + 0.43f * offset)) + across * (f * length * 0.36f);
            patch(4, 3, [&](float u, float v) {
                const float x = 2 * u - 1;
                const float width = (wide / count) * (1.12f - 1.09f * v * v);
                const Vec3 p =
                    base + fall * v + across * (width * x) +
                    facing * (length * (0.26f * v + 0.081f * std::sin(kPi * v)) - 0.35f * width * x * x);
                vertex(p, kCoat, 0.5f + f * 0.72f + x * 0.032f, 0.23f + 0.53f * v + 0.13f * offset, skin);
            });
        }
    }

    void torso() {
        pivot(Pelvis) = {0, 0, 0.443f};
        pivot(Spine) = {0.003f, 0, 0.522f};
        pivot(Head) = face;
        const float stoop = shape.stoop;
        const float girth = bulk * (tribe == Ogre ? 1.17f : 1);
        profile(kCoat,
                {{{0, 0, 0.357f}, 0.052f * bulk, 0.043f, {Pelvis}},
                 {{-0.008f, 0, 0.397f}, 0.102f * bulk, 0.088f * bulk, {Pelvis}},
                 {{0, 0, 0.441f}, 0.114f * bulk, 0.093f * girth, {Pelvis}},
                 {{0.008f, 0, 0.52f}, 0.084f * girth, 0.076f * girth, {Pelvis, Spine, 0.59f}},
                 {{0.013f, 0, 0.584f}, 0.108f * girth, 0.095f * girth, {Spine}},
                 {{0.013f, 0, 0.649f}, 0.141f * bulk, 0.117f * girth, {Spine}},
                 {{0.008f, 0, 0.692f}, 0.153f * bulk, 0.104f * bulk, {Spine}},
                 {{0.014f, 0, 0.736f}, 0.118f * bulk, 0.089f * bulk, {Spine}},
                 {{0.036f, 0, 0.763f}, 0.077f * bulk, 0.072f * bulk, {Spine}},
                 {{stoop * 0.76f, 0, face.z - 0.02f}, 0.063f * bulk, 0.064f * bulk, {Spine, Head, 0.57f}},
                 {face, 0.057f * bulk, 0.052f * bulk, {Head}}},
                28);
        for (float side : {-1.0f, 1.0f}) {
            const auto root = Vec3(0.017f, side * shape.shoulder, 0.691f);
            const Ring muscle[] = {
                {{0.067f * girth, side * 0.014f, 0.635f}, 0.021f, 0.043f, {Spine}},
                {{0.084f * girth, side * 0.053f * bulk, 0.652f}, 0.04f * bulk, 0.062f * bulk, {Spine}},
                {{0.055f * girth, side * 0.107f * bulk, 0.671f}, 0.047f * bulk, 0.058f * bulk, {Spine}},
                {root, 0.042f * bulk, 0.037f * bulk, {Spine}}};
            if (!cuirass())
                sweep(kSkin, 16, 12, [&](float t) { return sample(muscle, t); }, kUp, 0.31f);
            if (fur(tribe)) {
                locks({Spine}, {0.015f, side * 0.128f * bulk, 0.728f}, unit({-0.43f, 0, -1}),
                      {0.41f, side, 0.12f}, 11, 0.139f, 0.118f);
                locks({Spine}, {-0.058f * bulk, side * 0.061f, 0.752f}, unit({-0.17f, 0, -1}),
                      {-1, side * 0.31f, 0.05f}, 10, 0.143f, 0.138f);
            }
        }
        if (tribe == Wolf) {
            for (int row = 0; row < 3; ++row)
                locks({Spine}, {0.123f, 0, 0.718f - 0.026f * row}, unit({0.061f, 0, -1}), kFront, 14 - row,
                      0.242f - 0.048f * row, 0.087f + 0.011f * row);
        }
    }

    void leg(float side) {
        const auto hip = side > 0 ? LeftHip : RightHip, knee = side > 0 ? LeftKnee : RightKnee,
                   foot = side > 0 ? LeftFoot : RightFoot;
        const float y = shape.hip * side, heel = shape.heel;
        const Vec3 a(0, y, 0.422f), b(0.106f, y, 0.251f), c(-0.032f, y, heel);
        pivot(hip) = a;
        pivot(knee) = b;
        pivot(foot) = c;
        const float r = bulk;
        const Hide material = fur(tribe) || tribe == Archer ? kCoat : kLeather;
        profile(material,
                {{a + 0.042f * kUp, 0.053f * r, 0.069f * r, {Pelvis}},
                 {a, 0.066f * r, 0.076f * r, {Pelvis, hip, 0.47f}},
                 {mix(a, b, 0.31f), 0.068f * r, 0.082f * r, {hip}},
                 {mix(a, b, 0.69f), 0.051f * r, 0.061f * r, {hip}},
                 {b, 0.044f * r, 0.047f * r, {hip, knee, 0.54f}},
                 {mix(b, c, 0.24f), 0.041f * r, 0.045f * r, {knee}},
                 {mix(b, c, 0.52f), 0.041f * r, 0.046f * r, {knee}},
                 {mix(b, c, 0.83f), 0.027f * r, 0.032f * r, {knee}},
                 {c, 0.031f * r, 0.033f * r, {knee, foot, 0.61f}},
                 {{0.004f, y, 0.048f}, 0.036f * r, 0.041f, {foot}},
                 {{0.033f, y, 0.028f}, 0.041f * r, 0.025f, {foot}},
                 {{0.077f, y, 0.022f}, 0.031f * r, 0.018f, {foot}}},
                17);
        if (tribe != Wolf) {
            strip(tribe == Bull ? kSteel : kLeather, knee, mix(b, c, 0.27f), mix(b, c, 0.73f), 0.058f * r,
                  0.045f * r);
            for (float t : {0.27f, 0.7f}) {
                const auto p = mix(b, c, t);
                strip(rank > 0 ? kGold : kLeather, knee, p, p + unit(c - b) * 0.012f,
                      (0.072f - 0.031f * t) * r, (0.069f - 0.03f * t) * r);
            }
        }
        const auto first = size();
        if (tribe == Bull) {
            for (float half : {-1.0f, 1.0f}) {
                const float split = y + half * 0.024f;
                profile(Horn,
                        {{{0.038f, split, 0.007f}, 0.026f, 0.079f, {foot}},
                         {{0.038f, split, 0.026f}, 0.029f, 0.081f, {foot}},
                         {{0.016f, split, 0.062f}, 0.019f, 0.056f, {foot}},
                         {{0.002f, split, 0.086f}, 0.016f, 0.039f, {foot}}},
                        14, 0.58f);
            }
        } else if (tribe == Ogre || tribe == Goblin) {
            profile(kLeather,
                    {{{-0.049f, y, 0.025f}, 0.022f * r, 0.019f, {foot}},
                     {{-0.026f, y, 0.034f}, 0.041f * r, 0.038f, {foot}},
                     {{0.033f, y, 0.032f}, 0.044f * r, 0.037f, {foot}},
                     {{0.094f, y, 0.023f}, 0.041f * r, 0.024f, {foot}},
                     {{0.123f, y, 0.021f}, 0.016f * r, 0.014f, {foot}}},
                    16, 0.64f);
        } else {
            for (int j = -1; j <= 1; ++j) {
                const Vec3 base(0.026f, y + 0.025f * j, 0.029f);
                const Vec3 tip(0.111f - 0.016f * j * j, y + 0.036f * j, 0.016f);
                strip(kSkin, foot, base, tip, 0.021f * r, 0.018f, {0, 0, 0.003f});
                strip(Horn, foot, tip, tip + Vec3(0.04f, 0.01f * j, -0.015f), 0.012f, 0.0004f,
                      {0, 0, 0.012f});
            }
        }
        for (auto i = first; i < size(); ++i) {
            auto& z = actor.surface.positions[i].z;
            if (z < 0.009f * actor.rig.height)
                z = 0;
        }
    }

    void orbit(float side, float breadth) {
        const float ratio = tribe == Bull ? 1.071f : 1.005f;
        const auto centre = face + Vec3(0.058f * ratio, side * breadth * 0.575f, 0.026f);
        const auto out = unit(Vec3(1, 0.54f * side, 0.08f));
        const auto along = unit(Vec3(-0.54f * side, 1, side * 0.14f));
        const auto up = unit(glm::cross(out, along));
        const float radius = tribe == Goblin ? 0.018f : tribe == Ogre ? 0.0137f : 0.0151f;
        const auto socket = [&](float x, float y) {
            const float shape = 1 - 0.953f * x * x;
            return centre +
                   radius * (along * x + up * y * (shape * 0.43f) + out * (0.43f * shape * (1 - y * y)));
        };
        patch(14, 8, [&](float u, float v) {
            const float a = 2 * u - 1;
            vertex(socket(a, 2 * v - 1), Cornea, u, 0.5f + (v - 0.5f) * (1 - 0.953f * a * a), {Head});
        });
        for (float lid : {-1.0f, 1.0f}) {
            sweep(
                lid > 0 ? Pit : kSkin, 8, 10,
                [&](float t) {
                    const float x = 2 * t - 1;
                    const float r = 0.0033f * (1 - 0.52f * x * x);
                    return Ring{socket(x, lid) + up * (lid * r * 0.73f), r * 0.81f, r, {Head}};
                },
                up);
        }
        strip(kSkin, Head, face + Vec3(0.05f, side * 0.015f, 0.032f),
              face + Vec3(0.019f, side * breadth * 0.96f, 0.049f), 0.017f, 0.007f,
              {0.012f, 0.003f * side, 0.003f});
        strip(kSkin, Head, face + Vec3(0.047f, side * breadth * 0.46f, 0.008f),
              face + Vec3(0.017f, side * breadth, 0.018f), 0.012f, 0.014f, {0.005f, 0.002f * side, -0.002f});
    }

    // Rolled helix and inset ear bowl. Lateral ears on the broad heads,
    // erect pinnas on the two canids and a fin on the scaled archer.
    void ear(float side, float breadth) {
        const bool high = tribe == Jackal || tribe == Wolf;
        const Vec3 base = face + Vec3(-0.003f, side * breadth * 0.77f, 0.024f);
        const float extent = tribe == Goblin ? 0.134f : tribe == Bull ? 0.094f : 0.057f;
        const Vec3 tip = base + Vec3(-0.047f - 0.017f * rank, side * (extent + 0.012f * rank),
                                     high            ? (tribe == Jackal ? 0.153f : 0.098f) + 0.011f * rank
                                     : tribe == Ogre ? 0.028f
                                                     : 0.059f + 0.018f * rank);
        if (tribe == Archer) {
            for (int i = 0; i < 4; ++i)
                spur(kSkin, {Head}, base - 0.013f * i * kUp, tip - Vec3(0.058f, 0, 0.036f * i),
                     {0, side * 0.019f, 0}, 0.015f);
            return;
        }
        const Vec3 axis = unit(tip - base);
        const Vec3 across = unit(glm::cross(axis, kFront));
        const Vec3 out = unit(glm::cross(across, axis));
        const auto section = [&](float x, float t) {
            const float span = ((tribe == Wolf ? 0.031f : 0.041f) + 0.003f * rank) * (1 - 0.991f * t * t) *
                               (0.69f + 0.31f * std::sin(kPi * t));
            return mix(base, tip, t) + across * span * x + out * ((0.68f * x * x - 0.12f) * span);
        };
        for (bool back : {false, true}) {
            patch(
                12, 14,
                [&](float u, float v) {
                    auto p = section(2 * u - 1, v);
                    if (back)
                        p -= out * (0.013f * (1 - v));
                    vertex(p, back ? kSkin : Mouth, u, v, {Head});
                },
                false, back);
        }
        for (float edge : {-1.0f, 1.0f})
            sweep(
                kCoat, 7, 11,
                [&](float t) {
                    const float r = 0.01f * (1 - 0.94f * t);
                    return Ring{section(edge, t), r, r, {Head}};
                },
                kFront);
    }

    void head() {
        const float breadth = (tribe == Bull     ? 0.097f
                               : tribe == Ogre   ? 0.094f
                               : tribe == Goblin ? 0.086f
                                                 : 0.072f) +
                              rank * 0.002f;
        const auto p = [&](float x, float z) { return face + Vec3(x, 0, z); };
        pivot(Neck) = p(0.006f, -0.027f);
        profile(kSkin,
                {{p(0, -0.078f), breadth * 0.53f, 0.043f, {Head}},
                 {p(-0.002f, -0.043f), breadth * 0.88f, 0.061f, {Head}},
                 {p(-0.008f, -0.007f), breadth, 0.072f, {Head}},
                 {p(-0.013f, 0.027f), breadth, 0.072f, {Head}},
                 {p(-0.012f, 0.056f), breadth * 0.88f, 0.063f, {Head}},
                 {p(-0.019f, 0.081f), breadth * 0.62f, 0.049f, {Head}},
                 {p(-0.022f, 0.096f), breadth * 0.24f, 0.021f, {Head}}},
                24, 0.25f);
        const float length = tribe == Archer   ? 0.176f
                             : tribe == Jackal ? 0.162f
                             : tribe == Wolf   ? 0.147f
                             : tribe == Bull   ? 0.136f
                             : tribe == Goblin ? 0.104f
                                               : 0.117f;
        const float jaw = tribe == Bull ? 0.067f : tribe == Ogre ? 0.064f : tribe == Goblin ? 0.053f : 0.043f;
        const float crease = tribe == Archer ? -0.029f : -0.037f;
        const float lip = snout() ? 0.0f : -0.014f;
        const float bridge = snout() ? 1 : 0.73f;
        profile(kSkin,
                {{p(0.021f, -0.002f + lip), breadth * 0.81f, 0.038f * bridge, {Head}},
                 {p(0.056f, lip - 0.001f), jaw * 0.95f, 0.034f * bridge, {Head}},
                 {p(0.72f * length, lip), jaw * 0.91f, 0.032f * bridge, {Head}},
                 {p(0.918f * length, -0.006f + lip), jaw * 0.79f, 0.027f * bridge, {Head}},
                 {p(length, -0.014f + lip), jaw * 0.55f, 0.014f * bridge, {Head}}},
                20, 0.36f);
        profile(Mouth,
                {{p(0.025f, crease), jaw, 0.017f, {Head}},
                 {p(length * 0.67f, crease), jaw * 0.86f, 0.01f, {Head}},
                 {p(length * 0.93f, crease), jaw * 0.48f, 0.007f, {Head}}},
                16);
        const float chin = snout() ? length * 0.92f : length * 1.1f;
        profile(kSkin,
                {{p(-0.009f, -0.043f), breadth * 0.62f, 0.021f, {Neck}},
                 {p(0.038f, -0.056f), jaw * 1.14f, 0.037f, {Neck}},
                 {p(0.74f * chin, crease - 0.018f), jaw * 0.91f, 0.024f, {Neck}},
                 {p(0.91f * chin, crease - 0.017f), jaw * 0.81f, 0.021f, {Neck}},
                 {p(chin, crease - 0.009f), jaw * 0.39f, 0.012f, {Neck}}},
                20, 0.4f);
        strip(Mouth, Neck, p(0.024f, crease + 0.008f), p(chin * 0.89f, crease - 0.007f), 0.021f, 0.009f,
              {0, 0, -0.006f});
        if (fur(tribe)) {
            const float width = tribe == Bull ? 0.051f : 0.027f;
            profile(Pit,
                    {{p(length - 0.026f, 0.011f), width * 0.93f, 0.017f, {Head}},
                     {p(length - 0.004f, 0.006f), width, 0.022f, {Head}},
                     {p(length + 0.008f, 0.002f), width * 0.74f, 0.014f, {Head}},
                     {p(length + 0.011f, -0.002f), width * 0.47f, 0.009f, {Head}}},
                    16, 0.53f);
            locks({Neck}, p(0.044f, -0.081f), unit({-0.37f, 0, -1}), kFront, 9, jaw * 1.42f,
                  tribe == Bull ? 0.118f : 0.043f);
        } else if (tribe != Archer) {
            profile(kSkin,
                    {{p(0.049f, 0.053f), 0.012f, 0.016f, {Head}},
                     {p(0.072f, 0.029f), 0.017f, 0.017f, {Head}},
                     {p(0.099f, 0.007f), 0.026f, 0.021f, {Head}},
                     {p(tribe == Goblin ? 0.127f : 0.113f, -0.008f),
                      tribe == Goblin ? 0.016f : 0.027f,
                      0.016f,
                      {Head}},
                     {p(tribe == Goblin ? 0.13f : 0.116f, -0.02f), 0.006f, 0.006f, {Head}}},
                    18);
        }
        for (float side : {-1.0f, 1.0f}) {
            orbit(side, breadth);
            ear(side, breadth);
            const float width = tribe == Bull ? 0.029f : tribe == Archer ? 0.025f : 0.016f;
            if (fur(tribe)) {
                const auto nostril = face + Vec3(length + 0.007f, side * width, 0.009f);
                const auto out = unit(Vec3(1, 0.52f * side, 0.41f));
                const auto span = unit(glm::cross(kUp, out));
                const auto rise = glm::cross(out, span);
                const float r = tribe == Bull ? 0.012f : 0.007f;
                patch(
                    16, 6,
                    [&](float u, float v) {
                        const float a = u * 2 * kPi;
                        const auto rim = span * std::cos(a) + rise * (0.7f * std::sin(a));
                        const auto pos = nostril + r * (rim * (1.5f - 1.49f * v) +
                                                        out * (0.56f * std::sin(kPi * v) - 0.22f));
                        vertex(pos, Pit, u, v, {Head});
                    },
                    true);
            } else {
                const auto nostril =
                    face + Vec3(snout() ? length - 0.006f : 0.11f, side * width, snout() ? 0.012f : -0.011f);
                strip(Pit, Head, nostril - Vec3(0.009f, 0, 0), nostril + Vec3(0.005f, 0, -0.004f), 0.006f,
                      0.004f);
            }
            if (fur(tribe)) {
                for (int i = 0; i < 3; ++i)
                    locks(
                        {Head}, face + Vec3(0.015f - 0.008f * i, breadth * 0.89f * side, 0.023f - 0.021f * i),
                        unit({-0.79f, 0.25f * side, -0.69f}), {0, side, 0}, 9, 0.08f, 0.076f + 0.011f * rank);
            }
            if (tribe == Bull) {
                const float reach = 0.248f + 0.041f * rank;
                const auto at = [&](float x, float y, float z) { return face + Vec3(x, side * y, z); };
                const Ring horn[] = {
                    {at(-0.019f, 0.058f, 0.038f), 0.045f, 0.045f, {Head}},
                    {at(-0.029f, 0.119f, 0.061f), 0.041f, 0.042f, {Head}},
                    {at(-0.023f, reach * 0.71f, 0.055f), 0.034f, 0.031f, {Head}},
                    {at(0.018f, reach * 0.94f, 0.079f), 0.024f, 0.022f, {Head}},
                    {at(0.058f, reach, 0.136f + 0.011f * rank), 0.013f, 0.015f, {Head}},
                    {at(0.094f, reach * 0.92f, 0.19f + 0.02f * rank), 0.001f, 0.001f, {Head}}};
                sweep(Horn, 16, 23, [&](float t) { return sample(horn, t); }, kFront, 0.39f);
                if (rank > 0)
                    strip(kGold, Head, horn[1].centre, mix(horn[1].centre, horn[2].centre, 0.37f), 0.045f,
                          0.044f);
            }
            if (!snout()) {
                const auto tusk = p(chin * 0.83f, crease - 0.017f) + Vec3(0, side * jaw * 0.81f, 0);
                strip(Tooth, Neck, tusk, tusk + Vec3(0.017f, side * 0.009f, 0.052f + 0.009f * rank), 0.012f,
                      0.0007f, {0.008f, 0, 0});
            } else {
                for (int i = 0; i < 5; ++i) {
                    const auto tooth =
                        p(length * (0.48f + 0.104f * i), crease + 0.014f) + Vec3(0, jaw * 0.81f * side, 0);
                    const auto reach = i == 3 ? 0.044f : 0.022f;
                    strip(Tooth, Head, tooth, tooth + Vec3(-0.006f, 0, -reach), i == 3 ? 0.007f : 0.004f,
                          0.0004f, {0.002f, 0, 0});
                }
            }
        }
        if (tribe == Bull) {
            sweep(
                kGold, 9, 22,
                [&](float t) {
                    const float angle = (0.14f + 0.72f * t) * 2 * kPi;
                    return Ring{p(length + 0.011f, -0.015f) +
                                    0.027f * Vec3(0, std::sin(angle), std::cos(angle)),
                                0.0047f,
                                0.0047f,
                                {Head}};
                },
                kFront);
        }
        if (tribe == Archer || tribe == Goblin) {
            for (int i = 0; i < 7; ++i) {
                const auto base = p(0.023f - 0.018f * i, 0.063f - 0.0016f * i * i);
                const auto delta = Vec3(-0.051f - 0.015f * i, 0, 0.072f + 0.021f * rank);
                spur(tribe == Archer ? kCloth : kCoat, {Head}, base, base + delta, {0, 0, 0.02f}, 0.023f,
                     0.001f, 0.45f);
            }
        } else if (tribe == Jackal || (tribe == Ogre && rank == 2)) {
            profile(kCloth,
                    {{p(-0.013f, 0.049f), breadth * 0.97f, 0.066f, {Head}},
                     {p(-0.014f, 0.059f), breadth, 0.068f, {Head}},
                     {p(-0.018f, 0.081f), breadth * 0.74f, 0.057f, {Head}},
                     {p(-0.022f, 0.089f), breadth * 0.48f, 0.041f, {Head}}},
                    22);
            strip(kGold, Head, p(0.043f, 0.065f), p(0.056f, 0.066f), 0.013f, 0.009f);
        } else {
            locks({Head}, p(-0.008f, 0.08f), unit({-0.96f, 0, 0.21f}), kUp, 16, 0.099f, 0.099f);
        }
    }

    void harness() {
        const float radius = 0.104f * bulk * (tribe == Ogre ? 1.23f : 1.0f);
        profile(kLeather,
                {{{0, 0, 0.432f}, radius * 1.17f, radius, {Pelvis}},
                 {{0, 0, 0.467f}, radius * 1.13f, radius * 0.97f, {Pelvis}},
                 {{0.004f, 0, 0.488f}, radius * 1.06f, radius * 0.91f, {Pelvis}}},
                28);
        for (float z : {0.434f, 0.48f}) {
            const auto r = radius * (z < 0.45f ? 1.02f : 0.96f);
            profile(rank > 0 ? kGold : kSteel,
                    {{{0, 0, z}, r * 1.16f, r, {Pelvis}}, {{0, 0, z + 0.008f}, r * 1.16f, r, {Pelvis}}}, 26);
        }
        strip(kGold, Pelvis, {radius - 0.011f, 0, 0.461f}, {radius + 0.012f, 0, 0.461f}, 0.039f, 0.029f);
        strip(kLeather, Pelvis, {radius, 0, 0.461f}, {radius + 0.017f, 0, 0.461f}, 0.02f, 0.017f);
        if (tribe == Wolf)
            return;
        // A hanging centre panel splits into tassets toward either leg.
        // Their tips follow the thighs, leaving room to take a full stride.
        for (int i = -2; i <= 2; ++i) {
            const float angle = 0.47f * i;
            const auto thigh = i > 0 ? LeftHip : RightHip;
            patch(
                8, 10,
                [&](float u, float v) {
                    const float a = angle + (u - 0.5f) * (0.57f - 0.05f * v);
                    const float size = (radius + 0.019f + 0.057f * v + 0.006f * std::sin(11 * u));
                    const float z =
                        0.441f - v * (0.164f - 0.016f * std::abs(i) - 0.038f * std::abs(u - 0.5f));
                    vertex({std::cos(a) * size, std::sin(a) * (radius * 1.13f + 0.042f * v), z},
                           i % 2 ? kLeather : kCloth, u, 1 - v, {Pelvis, thigh, (i ? 0.71f : 0.24f) * v});
                },
                false, true);
        }
        const float girth = bulk * (tribe == Ogre ? 1.17f : 1);
        for (float side : {-1.0f, 1.0f}) {
            if (side < 0 && rank < 2 && tribe != Bull)
                continue;
            patch(
                6, 17,
                [&](float u, float v) {
                    const float y = (0.119f * bulk - 0.178f * bulk * v + 0.045f * (u - 0.5f)) * side;
                    const float arch = 0.111f + 0.025f * std::sin(kPi * v) + 0.015f * std::sin(2 * kPi * v);
                    const float crown =
                        arch * girth + 0.015f - 0.047f * std::pow(std::abs(y / bulk) * 6, 2.0f);
                    const float buckle = radius * 0.97f - 3.7f * y * y / girth;
                    const float x = std::lerp(crown, buckle, ease(0.63f, 0.98f, v)) + side * 0.004f -
                                    0.051f * (1 - ease(0, 0.18f, v));
                    vertex({x, y, 0.748f - 0.283f * v}, kLeather, v, u, {Spine, Pelvis, ease(0.65f, 1, v)});
                },
                false, side > 0);
        }
        if (cuirass()) {
            const float radius = bulk;
            const Hide material = tribe == Bull && rank > 0 ? kSteel : kLeather;
            profile(material,
                    {{{0.011f, 0, 0.499f}, 0.106f * radius, 0.091f * radius, {Pelvis, Spine, 0.32f}},
                     {{0.015f, 0, 0.535f}, 0.115f * radius, 0.099f * radius, {Pelvis, Spine, 0.73f}},
                     {{0.018f, 0, 0.613f}, 0.145f * radius, 0.122f * radius, {Spine}},
                     {{0.017f, 0, 0.658f}, 0.157f * radius, 0.129f * radius, {Spine}},
                     {{0.016f, 0, 0.7f}, 0.162f * radius, 0.116f * radius, {Spine}},
                     {{0.014f, 0, 0.726f}, 0.141f * radius, 0.102f * radius, {Spine}}},
                    24);
            for (int i = 0; i < 7; ++i) {
                const float t = (i - 3) * 0.34f;
                const Vec3 stud(0.018f + 0.128f * radius * std::cos(t), 0.147f * radius * std::sin(t),
                                0.609f);
                strip(kGold, Spine, stud, stud + 0.006f * kFront, 0.007f, 0.005f);
            }
        }
        if (tribe == Jackal || tribe == Archer)
            profile(kCloth,
                    {{{0.016f, 0, 0.675f}, 0.131f * bulk, 0.13f * bulk, {Spine}},
                     {{0.024f, 0, 0.717f}, 0.145f * bulk, 0.105f * bulk, {Spine}},
                     {{0.031f, 0, 0.763f}, 0.091f * bulk, 0.087f * bulk, {Spine}}},
                    22);
    }

    void arm(float side) {
        const auto arm = side > 0 ? LeftArm : RightArm, elbow = side > 0 ? LeftElbow : RightElbow,
                   hand = side > 0 ? LeftHand : RightHand;
        const Vec3 a(0.017f, side * shape.shoulder, 0.691f);
        const Vec3 b(-0.012f, side * (shape.shoulder + 0.078f), 0.691f - 0.48f * shape.arm);
        const Vec3 c(tribe == Wolf ? 0.214f : 0.164f, side * (shape.shoulder + 0.064f),
                     0.691f - 0.746f * shape.arm);
        pivot(arm) = a;
        pivot(elbow) = b;
        pivot(hand) = c;
        const float m = bulk;
        profile(kCoat,
                {{a + Vec3(-0.019f, -0.032f * side, 0.051f), 0.042f * m, 0.038f * m, {Spine}},
                 {a, 0.073f * m, 0.074f * m, {Spine, arm, 0.52f}},
                 {mix(a, b, 0.224f), 0.061f * m, 0.068f * m, {arm}},
                 {mix(a, b, 0.461f), 0.051f * m, 0.061f * m, {arm}},
                 {mix(a, b, 0.74f), 0.041f * m, 0.052f * m, {arm}},
                 {b, 0.038f * m, 0.039f * m, {arm, elbow, 0.45f}},
                 {mix(b, c, 0.245f), 0.041f * m, 0.048f * m, {elbow}},
                 {mix(b, c, 0.64f), 0.033f * m, 0.034f * m, {elbow}},
                 {mix(b, c, 0.839f), 0.022f * m, 0.026f * m, {elbow, hand, 0.26f}},
                 {c, 0.028f * m, 0.034f * m, {hand}}},
                18);
        if (tribe != Wolf && (side < 0 || rank > 0 || tribe == Bull)) {
            const auto base = a + Vec3(0, 0.015f * side, 0.01f);
            const auto metal = tribe == Bull || rank == 2 ? kSteel : kLeather;
            const Binding skin{Spine, arm, 0.65f};
            const float r = 0.084f * m;
            profile(metal,
                    {{base + Vec3(0, 0.017f * side, -0.049f), r, r * 1.11f, skin},
                     {base, r * 1.09f, r * 1.15f, skin},
                     {base + 0.045f * kUp, r * 0.96f, r, skin},
                     {base + 0.063f * kUp, r * 0.66f, r * 0.8f, skin},
                     {base + 0.078f * kUp, r * 0.28f, r * 0.3f, skin}},
                    18);
            for (int i = 0; i < 8; ++i) {
                const float t = 0.47f * i;
                const auto pin = base + Vec3(r * 1.12f * std::cos(t), r * side * std::sin(t), -0.018f);
                spur(kGold, skin, pin, pin + unit(pin - base) * 0.012f, {}, 0.008f, 0.005f);
            }
            for (int i = 0; i < static_cast<int>(rank) + (tribe == Bull ? 1 : 0); ++i) {
                const auto start = base + Vec3((i - 1) * 0.036f, 0.036f * side, 0.046f);
                spur(Horn, skin, start, start + Vec3(-0.034f, 0.051f * side, 0.071f), {0, 0, 0.006f}, 0.019f);
            }
        }
        if (tribe != Wolf) {
            strip(kLeather, elbow, mix(b, c, 0.27f), mix(b, c, 0.77f), 0.052f * m, 0.039f * m);
            for (float t : {0.25f, 0.68f}) {
                const auto w = mix(b, c, t);
                strip(rank > 0 ? kGold : kSteel, elbow, w, w + unit(c - b) * 0.017f,
                      (0.064f - 0.028f * t) * m, (0.063f - 0.028f * t) * m);
            }
        } else {
            locks({arm}, mix(a, b, 0.48f) + Vec3(0, 0.04f * side, 0), unit({-0.51f, 0, -1}), {0, side, 0}, 12,
                  0.114f, 0.126f);
        }
        const bool open = tribe == Wolf || (side > 0 && (tribe == Bull || tribe == Ogre));
        const auto palm = c + Vec3(-0.008f, side * 0.009f, 0);
        strip(kSkin, hand, palm - kHaft * 0.044f, palm + kHaft * 0.042f, 0.037f * m, 0.033f * m);
        for (int i = 0; i < 4; ++i) {
            const Vec3 root = palm + kHaft * (0.023f * (i - 1.5f));
            const auto knuckle = root + Vec3(0.032f * m, 0.017f * side, 0);
            const auto end = open ? knuckle + Vec3(0.047f * m, 0.013f * side, -0.057f - 0.007f * i)
                                  : root + Vec3(0.024f * m, -0.044f * side, 0.003f);
            strip(kSkin, hand, root, knuckle, 0.015f * m, 0.014f * m);
            strip(kSkin, hand, knuckle, end, 0.014f * m, 0.01f * m, {0.012f, 0, 0.009f});
            if (open)
                strip(Horn, hand, end, end + Vec3(0.017f, 0, -0.038f), 0.008f * m, 0.0006f, {0.007f, 0, 0});
        }
        strip(kSkin, hand, palm + kHaft * 0.029f, palm + Vec3(0.047f, -0.021f * side, 0.016f), 0.018f * m,
              0.01f * m, {0.009f, -0.025f * side, 0.009f});
    }

    void shield() {
        const Vec3 front = unit(Vec3(0.85f, 0.67f, 0));
        const auto base = pivot(LeftHand) + front * 0.052f + 0.021f * kUp;
        strip(kLeather, LeftHand, pivot(LeftHand) - kUp * 0.041f, pivot(LeftHand) + kUp * 0.054f, 0.014f,
              0.014f);
        for (float sign : {-1.0f, 1.0f})
            strip(kSteel, LeftHand, pivot(LeftHand) + sign * 0.044f * kUp, base + sign * 0.057f * kUp, 0.011f,
                  0.009f);
        const float r = (tribe == Goblin ? 0.148f : 0.122f) + rank * 0.016f;
        const auto disk = [&](Hide mat, float height, float radius, float taper) {
            const auto first = size();
            sweep(
                mat, 32, 5,
                [&](float v) {
                    const float width = radius * (1 - taper * v);
                    return Ring{base + front * (height + 0.017f * v), width, width, {LeftHand}};
                },
                kUp);
            // Project the shield's leather over the face, including the rim
            // cap. An angular UV leaves a spoke through the wood grain.
            for (auto i = first; i < size(); ++i) {
                const auto delta = actor.surface.positions[i] / actor.rig.height - base;
                const auto tile = kAtlas[mat];
                actor.surface.uvs[i] = {
                    (tile.x + 0.5f + 0.46f * glm::dot(glm::cross(kUp, front), delta) / radius) / 4,
                    (tile.y + 0.5f + 0.46f * delta.z / radius) / 4};
            }
        };
        disk(kSteel, 0, r, 0.023f);
        disk(kLeather, 0.011f, r * 0.91f, 0.09f);
        disk(kGold, 0.025f, r * 0.38f, 0.43f);
        disk(kSteel, 0.039f, r * 0.242f, 0.81f);
        for (int i = 0; i < 10; ++i) {
            const float t = 2 * kPi * i / 10;
            const auto rivet = base + (kUp * std::cos(t) + glm::cross(kUp, front) * std::sin(t)) * r * 0.78f;
            strip(kGold, LeftHand, rivet + 0.024f * front, rivet + 0.036f * front, 0.007f, 0.005f);
        }
    }

    void bow() {
        const auto grip = pivot(LeftHand);
        const auto nock = grip - 0.088f * kFront;
        pivot(LeftWing) = nock;
        pivot(RightWing) = pivot(RightHand);
        for (float sign : {-1.0f, 1.0f}) {
            const auto end = grip + Vec3(-0.083f, 0, sign * (0.31f + rank * 0.016f));
            profile(kWood,
                    {{grip, 0.012f, 0.013f, {LeftHand}},
                     {grip + Vec3(0.026f, 0, sign * 0.093f), 0.011f, 0.017f, {LeftHand}},
                     {grip + Vec3(0.014f, 0, sign * 0.185f), 0.01f, 0.015f, {LeftHand}},
                     {end + Vec3(0.007f, 0, -sign * 0.041f), 0.007f, 0.009f, {LeftHand}},
                     {end, 0.004f, 0.005f, {LeftHand}}},
                    10);
            sweep(Tooth, 5, 8, [&](float v) {
                return Ring{mix(end, nock, v), 0.0016f, 0.0016f, {LeftHand, LeftWing, v}};
            });
            strip(kGold, LeftHand, end - 0.021f * sign * kUp, end, 0.007f, 0.005f);
        }
        const Vec3 held = pivot(RightHand);
        strip(kWood, RightWing, held, held + 0.424f * kFront, 0.0035f, 0.0035f);
        spur(kSteel, {RightWing}, held + 0.41f * kFront, held + 0.463f * kFront, {}, 0.013f, 0.001f, 0.32f);
        const Vec3 quiver(-0.094f, -0.033f, 0.526f);
        const auto end = quiver + Vec3(-0.032f, -0.12f, 0.21f);
        strip(kLeather, Spine, quiver, end, 0.04f, 0.052f);
        for (int i = -2; i <= 2; ++i) {
            const auto start = end + Vec3(0.009f * i, 0.014f * i, 0);
            const auto tip = start + Vec3(-0.018f, -0.034f, 0.119f + 0.015f * std::sin(1.9f * i));
            strip(kWood, Spine, start, tip, 0.004f, 0.004f);
            strip(kCloth, Spine, mix(start, tip, 0.66f), tip, 0.011f, 0.008f);
        }
    }

    void weapon() {
        if (tribe == Archer) {
            bow();
            return;
        }
        if (tribe == Wolf)
            return;
        const auto grip = pivot(RightHand);
        const bool heavy = tribe == Bull || tribe == Ogre;
        const auto end = grip + kHaft * (heavy ? 0.425f + 0.027f * rank : 0.119f);
        strip(kWood, RightHand, grip - 0.117f * kHaft, end, 0.017f, 0.014f);
        strip(kLeather, RightHand, grip - 0.066f * kHaft, grip + 0.081f * kHaft, 0.021f, 0.021f);
        strip(kGold, RightHand, grip - 0.128f * kHaft, grip - 0.094f * kHaft, 0.024f, 0.021f);
        if (tribe == Bull) {
            for (float side : {-1.0f, 1.0f}) {
                if (rank == 0 && side < 0)
                    continue;
                const auto centre = end - kHaft * 0.067f;
                sweep(
                    kSteel, 10, 10,
                    [&](float v) {
                        return Ring{centre + kEdge * (side * v * 0.147f),
                                    0.031f * (1 - 0.92f * v),
                                    0.043f + 0.094f * v * v,
                                    {RightHand}};
                    },
                    kAcross, 0.63f);
                strip(kGold, RightHand, centre, kEdge * (0.062f * side) + centre, 0.038f, 0.028f);
            }
            strip(kGold, RightHand, end - 0.041f * kHaft, end + 0.019f * kHaft, 0.029f, 0.022f);
        } else if (tribe == Ogre) {
            const auto start = end - 0.237f * kHaft;
            strip(kWood, RightHand, start, end, 0.037f, 0.076f);
            for (int j = 0; j < 3; ++j) {
                const auto band = mix(start, end, 0.18f + 0.34f * j);
                const float r = 0.05f + 0.014f * j;
                strip(kSteel, RightHand, band, band + kHaft * 0.029f, r, r + 0.006f);
                for (int i = 0; i < 6; ++i) {
                    const float angle = i * kPi / 3 + 0.51f * j;
                    const auto ray = std::cos(angle) * kAcross + std::sin(angle) * kEdge;
                    strip(Horn, RightHand, band + ray * r * 0.86f, band + ray * (r + 0.041f + 0.009f * rank),
                          0.014f, 0.001f);
                }
            }
        } else {
            const auto guard = grip + kHaft * 0.086f;
            strip(kGold, RightHand, guard - 0.072f * kEdge, guard + 0.076f * kEdge, 0.013f, 0.011f,
                  -0.023f * kHaft);
            sweep(kSteel, 6, 19, [&](float v) {
                const float curve = tribe == Jackal ? 0.077f * std::sin(4.1f * v) : 0.039f * v * v;
                const float r = (0.027f + 0.013f * v) * (1 - 0.977f * ease(0.77f, 1, v));
                const auto p = guard + kHaft * ((0.316f + 0.039f * rank) * v) + kEdge * curve;
                return Ring{p, 0.25f * r, r, {RightHand}};
            });
            shield();
        }
    }

    void tail() {
        pivot(Tail) = {-0.063f, 0, 0.431f};
        pivot(Tip) = {-0.286f, 0, 0.298f};
        if (tribe == Goblin || tribe == Ogre)
            return;
        const float width = tribe == Bull ? 0.016f : tribe == Archer ? 0.055f : 0.042f;
        const float reach = tribe == Archer ? 0.731f : tribe == Wolf ? 0.61f : 0.493f;
        const Ring line[] = {{pivot(Tail), width * 1.31f, width * 1.21f, {Pelvis, Tail, 0.36f}},
                             {{-0.169f, 0, 0.387f}, width, width, {Tail}},
                             {pivot(Tip), width * 0.79f, width * 0.86f, {Tail, Tip, 0.52f}},
                             {{-0.39f, 0.029f, 0.226f}, width * 0.59f, width * 0.65f, {Tip}},
                             {{-reach, 0.116f, 0.182f}, 0.003f, 0.005f, {Tip}}};
        loft(kCoat, line, 16, 5);
        if (fur(tribe)) {
            for (int i = 0; i < 8; ++i) {
                const auto ring = sample(line, 0.43f + i * 0.067f);
                locks(ring.skin, ring.centre, unit({-1, 0.29f, -0.32f}), kUp, 8, 0.063f, 0.094f);
            }
        } else {
            for (int i = 0; i < 15; ++i) {
                const auto ring = sample(line, 0.23f + 0.047f * i);
                spur(kCloth, ring.skin, ring.centre, ring.centre + Vec3(-0.049f, 0, 0.042f), {0, 0, 0.009f},
                     0.02f, 0.001f, 0.39f);
            }
        }
    }
};

glm::mat4 rotateAt(Vec3 source, Vec3 target, float roll, float pitch, float yaw) {
    auto m = glm::translate(glm::mat4(1), target);
    m = glm::rotate(m, yaw, kUp);
    m = glm::rotate(m, roll, kFront);
    m = glm::rotate(m, pitch, kAcross);
    return glm::translate(m, -source);
}

glm::mat4 swingLink(Vec3 source, Vec3 target, Vec3 rest, Vec3 aim) {
    const auto axis = glm::cross(rest, aim);
    auto m = glm::translate(glm::mat4(1), target);
    if (glm::dot(axis, axis) > 1e-10f)
        m = glm::rotate(m, std::atan2(glm::length(axis), glm::dot(rest, aim)), unit(axis));
    return glm::translate(m, -source);
}

// Solve both arms and legs in three dimensions. Project the pole onto
// the contact plane to preserve the preferred direction of each hinge.
Vec3 chain(BonePalette& bones, const Rig& rig, Joint root, Joint parent, Vec3 end, Vec3 pole) {
    const auto hinge = static_cast<Joint>(root + 1);
    const auto a = rig.pivots[root], b = rig.pivots[hinge], c = rig.pivots[root + 2];
    const float upper = glm::length(b - a), lower = glm::length(c - b);
    const auto origin = Vec3(bones[parent] * Vec4(a, 1));
    const auto dir = unit(end - origin);
    const float d =
        std::clamp(glm::length(end - origin), std::abs(upper - lower) + 0.0002f, upper + lower - 0.0002f);
    const float along = (d * d + upper * upper - lower * lower) / (2 * d);
    const float bend = std::sqrt(std::max(0.0f, upper * upper - along * along));
    const auto mid = origin + dir * along + unit(pole - dir * glm::dot(dir, pole)) * bend;
    end = origin + dir * d;
    bones[root] = swingLink(a, origin, b - a, mid - origin);
    bones[hinge] = swingLink(b, mid, c - b, end - mid);
    return end;
}
} // namespace

void buildFeral(Actor& actor, const core::Image& front, u32 variant) {
    auto& rig = actor.rig;
    rig.variant = variant % 18;
    rig.height = static_cast<float>(front.height());
    const auto tribe = static_cast<Tribe>(rig.variant / 3);
    const auto rank = static_cast<float>(rig.variant % 3);
    const auto& build = kTribes[tribe];
    const float mass = build.mass * (0.956f + 0.041f * rank);
    rig.stride = build.stride * rig.height;
    rig.lyingHeight = rig.height * (tribe == Archer ? 0.197f : 0.115f + 0.052f * mass);
    rig.pivots.fill(Vec3(0));
    actor.surface.picture = raiment(tribe, rank);
    const Vec3 head(build.stoop + 0.006f * rank, 0, build.eyeLine + 0.009f * rank);
    Warrior model{{actor}, tribe, rank, build, mass, head};
    model.torso();
    model.head();
    model.harness();
    model.tail();
    for (float side : {-1.0f, 1.0f}) {
        model.arm(side);
        model.leg(side);
    }
    model.weapon();
    for (auto& joint : rig.pivots)
        joint *= rig.height;
    // The trim and blades share their authored colour with the rest of
    // the atlas, but use a conductor response in the world shader.
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const auto uv = actor.surface.uvs[i];
        auto& binding = actor.skin[i];
        if (uv.y > 0.75f && uv.x > 0.5f) {
            binding.metalness = uv.x > 0.75f ? 0.84f : 0.89f;
            binding.roughness = uv.x > 0.75f ? 0.39f : 0.33f;
        }
    }
}

BonePalette animateFeral(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    using Pose = data::MonsterPose;
    const auto tribe = static_cast<Tribe>(rig.variant / 3);
    const bool bow = tribe == Archer;
    const bool wolf = tribe == Wolf;
    const bool heavy = tribe == Bull || tribe == Ogre;
    const auto time = std::max(seconds, 0.0);
    const double period = duration > 0 && std::isfinite(duration) ? duration : 0.87;
    const float h = rig.height;
    const float phase = static_cast<float>(std::min(1.0, time / period));
    const float fall = pose == Pose::Dead ? 1 : pose == Pose::Dying ? ease(0.05f, 0.9f, phase) : 0;
    const float life = 1 - fall;
    const bool walk = pose == Pose::Walking;
    const float step = walk ? static_cast<float>(std::fmod(time, period) / period) : 0;
    const auto pulse = [&](Pose state, float start, float middle, float finish) {
        return pose == state ? ease(start, middle, phase) * (1 - ease(finish, 1, phase)) : 0;
    };
    const float prep = pulse(Pose::MeleeAttack, 0, 0.21f, 0.27f) * (1 - ease(0.26f, 0.46f, phase));
    const float strike = pulse(Pose::MeleeAttack, 0.21f, 0.49f, 0.59f);
    const float reach = pulse(Pose::RangedAttack, 0, 0.38f, 0.65f);
    const float draw = bow ? reach * (1 - ease(0.54f, 0.63f, phase)) : 0;
    const float hit = pulse(Pose::Hit, 0, 0.16f, 0.31f);
    const float look = pulse(Pose::Fidget, 0, 0.37f, 0.59f);
    const float breath = life * static_cast<float>(std::sin(time * (wolf ? 3.5 : 2.52)));
    const float gait = std::sin(2 * kPi * step);
    const float sway = walk ? std::cos(2 * kPi * step) : 0;
    const auto& pivots = rig.pivots;
    const auto at = [&](const glm::mat4& m, Joint joint) { return Vec3(m * Vec4(pivots[joint], 1)); };
    const auto root = pivots[Pelvis];
    const float tilt = (heavy ? 0.041f : 0.027f) * gait;
    const Vec3 shift(0.059f * strike - 0.046f * hit - 0.021f * prep + 0.068f * fall, 0.012f * sway,
                     0.005f * breath - 0.017f * gait * gait - 0.037f * strike - 0.032f * hit);
    const auto drop = (rig.lyingHeight - root.z) * fall;
    BonePalette bones;
    bones.fill(glm::mat4(1));
    bones[Pelvis] = rotateAt(root, root + h * shift + drop * kUp, tilt, -1.51f * fall, 0.047f * gait);
    const auto joint = [&](Joint j, Joint parent, float roll, float pitch, float yaw) {
        const auto p = pivots[j];
        bones[j] = bones[parent] * rotateAt(p, p, roll, pitch, yaw);
    };
    const float yaw =
        0.39f * strike - 0.23f * prep - 0.13f * gait - (bow ? 0.54f : 0.19f) * reach + 0.17f * look;
    const float bend = 0.21f * strike - 0.16f * prep - 0.21f * hit + 0.024f * breath;
    joint(Spine, Pelvis, -tilt + 0.14f * hit + 0.08f * fall, bend, yaw);
    joint(Head, Spine, 0.086f * look - 0.12f * hit,
          0.069f * strike - 0.082f * hit - 0.71f * bend + 0.12f * fall,
          -0.86f * yaw + 0.41f * look + (wolf ? 0.695f : 0.26f) * fall +
              life * 0.049f * static_cast<float>(std::sin(1.44 * time)));
    joint(Neck, Head, 0,
          (wolf ? 0.55f : 0.24f) * strike + 0.17f * hit + 0.12f * prep + 0.012f * breath + 0.054f * fall, 0);
    joint(Tail, Pelvis, 0, 2.01f * fall - 0.061f * breath, 0.24f * gait + 0.134f * breath + 0.78f * fall);
    joint(Tip, Tail, 0, 0.064f * sway, 0.32f * breath - 0.26f * sway);
    for (float side : {-1.0f, 1.0f}) {
        const auto hip = side > 0 ? LeftHip : RightHip, foot = side > 0 ? LeftFoot : RightFoot;
        const auto arm = side > 0 ? LeftArm : RightArm, hand = side > 0 ? LeftHand : RightHand;
        const float cycle = std::fmod(step + (side > 0 ? 0 : 0.5f), 1.0f);
        const float travel = walk ? rig.strideLength() * (0.306f - cycle + ease(0.612f, 1, cycle)) : 0;
        const float arc = walk ? std::sin(kPi * std::max(0.0f, cycle - 0.612f) / 0.388f) : 0;
        const float lift = arc * arc;
        const auto pad =
            pivots[foot] + Vec3(travel + h * 0.414f * fall, h * side * (0.015f * lift + 0.075f * fall),
                                h * (heavy ? 0.054f : 0.069f) * lift);
        const auto sole =
            chain(bones, rig, hip, Pelvis, pad, {1, side * (0.091f + fall * 0.47f), fall * 0.62f});
        bones[foot] = rotateAt(pivots[foot], sole, 0, 1.12f * lift * (0.84f - cycle), 0.57f * side * fall);

        const auto grip = pivots[hand];
        const float advance = side < 0 ? strike : 0.38f * strike;
        Vec3 target =
            grip + h * Vec3(0.093f * gait * side + 0.266f * advance - 0.121f * prep,
                            side * (0.042f * prep + 0.09f * hit + 0.041f * look),
                            0.1f * hit + 0.262f * advance + 0.311f * prep + 0.025f * sway + 0.012f * breath);
        if (bow) {
            const Vec3 aim =
                side > 0 ? Vec3(0.464f, 0.071f, 0.716f) : Vec3(0.307f - 0.181f * draw, 0.064f, 0.73f);
            target = mix(target, aim * h, reach);
        } else {
            target += h * reach * Vec3(side > 0 ? 0.245f : 0.098f, -0.027f * side, side > 0 ? 0.253f : 0.31f);
        }
        const float restHeight = side > 0 && (tribe == Jackal || tribe == Goblin) ? 0.186f
                                 : tribe == Ogre && side < 0                      ? 0.141f
                                                                                  : 0.113f;
        target = mix(target, h * Vec3(0.046f, side * (0.292f + 0.063f * fall), restHeight), fall);
        const Vec3 pole(-0.81f, side * (0.61f + 0.7f * fall), -0.86f + 1.32f * fall);
        const auto wrist = chain(bones, rig, arm, Spine, target, pole);
        const float angle = side < 0 ? 0.98f * strike - 0.92f * prep + 0.14f * reach : 0.073f * strike;
        bones[hand] = rotateAt(grip, wrist, side * (1.32f * fall + 0.17f * hit),
                               1.092f * fall + angle + 0.106f * side * gait, 0.123f * side * look);
    }
    if (bow) {
        // The string follows the right hand only while drawing. Return
        // the nocking point to the bow as the fingers release the arrow.
        const auto holding = at(bones[RightHand], RightHand);
        const auto relaxed = at(bones[LeftHand], LeftWing);
        const auto nock = mix(relaxed, holding, ease(0.1f, 0.95f, draw));
        bones[LeftWing] = glm::translate(glm::mat4(1), nock - pivots[LeftWing]);
        bones[RightWing] = rotateAt(pivots[RightWing], holding, 0, -0.19f * (1 - reach) * life, 0.04f * fall);
    }
    return bones;
}
} // namespace mm6r::assets
