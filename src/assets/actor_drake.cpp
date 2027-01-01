#include "mm6r/assets/actor.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <vector>

#include "drake_mesh.h"

namespace mm6r::assets {
namespace {
using namespace drake;

// The cervical column and the mandible share the two central slots left
// between the torso and cranium in the twenty-matrix palette.
constexpr Joint kCervical = Spine, kJaw = Neck;

constexpr std::array<Colours, 12> kDyes{{{{91, 79, 83}, {178, 153, 123}, {142, 98, 72}, {122, 82, 66}},
                                         {{68, 90, 91}, {166, 158, 135}, {124, 144, 127}, {107, 79, 65}},
                                         {{130, 105, 91}, {201, 175, 131}, {94, 68, 62}, {138, 83, 66}},
                                         {{59, 101, 108}, {190, 170, 126}, {176, 105, 65}, {153, 93, 67}},
                                         {{118, 53, 39}, {204, 152, 100}, {167, 105, 51}, {147, 64, 43}},
                                         {{51, 62, 83}, {155, 154, 144}, {121, 146, 160}, {84, 91, 117}},
                                         {{90, 101, 62}, {192, 164, 103}, {135, 86, 50}, {121, 74, 43}},
                                         {{135, 91, 48}, {202, 171, 113}, {95, 68, 47}, {159, 81, 47}},
                                         {{74, 83, 78}, {166, 144, 98}, {140, 114, 72}, {136, 77, 39}},
                                         {{116, 67, 49}, {180, 145, 110}, {159, 96, 61}, {139, 76, 60}},
                                         {{58, 84, 79}, {150, 146, 109}, {150, 132, 81}, {103, 122, 99}},
                                         {{68, 52, 58}, {163, 127, 99}, {155, 77, 51}, {130, 62, 53}}}};

float noise(int x, int y) {
    u32 n = static_cast<u32>(x) * 1664525u + static_cast<u32>(y) * 1013904223u;
    n = (n ^ (n >> 15)) * 2246822519u;
    return static_cast<float>((n ^ (n >> 13)) & 65535) / 65535.0f;
}

Vec3 tint(Vec3 a, Vec3 b, float t) {
    return a + (b - a) * t;
}

// Stagger the courses of scales and curl the lip of each scale down over
// the next. Pigment varies across a whole shield as well as between scales.
Vec3 scales(const Colours& d, Hide mat, float u, float v) {
    const float across = std::abs(2 * u - 1);
    const float drift = std::sin(16 * v + 5 * across) + 0.43f * std::sin(35 * v - 11 * across);
    const float rows = mat == Flank ? 72.0f : mat == Plate ? 5.0f : 20.0f;
    const float px = u * (mat == Flank ? 28 : mat == Plate ? 9 : 20) + 0.22f * drift;
    const float py = v * rows + 0.4f * std::sin(10 * u + 7 * v) + 0.09f * std::sin(29 * u - 14 * v);
    const int row = static_cast<int>(std::floor(py));
    const float s = px + 0.5f * (row & 1);
    const int col = static_cast<int>(std::floor(s));
    const float skew = noise(col, row) - 0.5f;
    const float a = std::abs(2 * (s - col) - 1);
    const float b = py - row;
    const float edge = std::max(a, 1.8f * std::abs(b - 0.49f) + 0.37f * a * a);
    const float mid = 1 - a * a;
    const float rim = 0.24f * ease(0.59f, 0.87f, edge) - 0.56f * ease(0.88f, 1.07f, edge);
    float light = 0.94f + 0.23f * skew + 0.12f * drift + rim + 0.18f * mid * (b - 0.32f);
    auto colour = d.back;
    if (mat == Flank) {
        const float flank = across + 0.055f * drift + 0.06f * skew;
        const float bars = std::cos(44 * v + 5 * std::sin(7 * across + 2 * v) + 0.8f * drift);
        light *= 0.78f + 0.26f * ease(0.12f, 0.42f, flank) + 0.18f * bars;
        colour = tint(d.back, d.crest, 0.43f * ease(0.45f, 0.99f, bars));
        colour = tint(colour, d.belly, ease(0.64f, 0.83f, flank));
    } else if (mat == Plate) {
        colour = tint(d.back, d.crest, 0.32f + 0.27f * v);
        light *= 0.69f + 0.41f * v;
    } else if (mat == Ridge) {
        colour = tint(d.back, d.crest, 0.7f);
    }
    return colour * light;
}

} // namespace

core::Image drake::hide(const Colours& d, bool feathers) {
    constexpr int tile = 192;
    core::Image image(4 * tile, 4 * tile);
    const auto byte = [](float v) { return static_cast<u8>(std::clamp(v, 0.0f, 255.0f)); };
    for (int i = 0; i < 12; ++i) {
        const auto mat = static_cast<Hide>(i);
        const auto texture = kAtlas[mat];
        const int height = texture.height * tile;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < tile; ++x) {
                const float u = (x + 0.5f) / tile, v = (y + 0.5f) / height;
                const float grain = noise(x + tile * i, y) - 0.5f;
                Vec3 colour;
                switch (mat) {
                case Cornea: {
                    const float a = (u - 0.5f) * 1.65f, b = v - 0.5f;
                    const float r = std::sqrt(a * a + b * b);
                    const float rays = std::sin(39 * std::atan2(a, b) + 10 * r + 0.3f * grain);
                    const float iris =
                        (1 - ease(0.32f, 0.43f, r)) * ease(0.045f, 0.069f, std::abs(a) + b * b * 0.49f);
                    colour = Vec3(12, 10, 7) + tint(d.belly, Vec3(177, 102, 39), 0.68f) *
                                                   (iris * (0.92f + 0.15f * rays - 0.86f * b));
                    break;
                }
                case Tooth:
                case Horn: {
                    const float stria =
                        std::sin(145 * u + 6 * v + 0.8f * std::sin(17 * u)) + std::sin(252 * u + 0.8f * v);
                    const float band = std::sin(42 * v + 2 * std::sin(6 * u));
                    colour = mat == Tooth ? tint(Vec3(131, 91, 62), Vec3(225, 207, 166), ease(0, 0.55f, v))
                                          : tint(tint(d.belly, d.crest, 0.46f), Vec3(48, 37, 34),
                                                 ease(0.2f, 0.92f, v));
                    colour *= 0.65f + 0.4f * ease(0, 0.25f, v) + 0.055f * stria + 0.07f * band;
                    break;
                }
                case Membrane: {
                    const float arch = std::sin(kPi * u);
                    if (feathers) {
                        const float edge = std::abs(2 * u - 1);
                        const float shaft = 1 - ease(0.015f, 0.093f, edge);
                        const float barb = std::sin(280 * v - 13 * edge + 2 * std::sin(18 * v) + grain);
                        const float bar = std::sin(15 * v - 1.5f * edge);
                        colour = tint(d.back, d.sail, 0.27f + 0.28f * bar + 0.42f * arch) *
                                 (0.48f + 0.58f * v + 0.13f * barb - 0.17f * edge);
                        colour = tint(colour, d.belly, 0.64f * shaft + 0.29f * ease(0.82f, 1, v));
                        break;
                    }
                    const float cord = std::sin(17 * u + 1.6f * std::sin(5 * v + 17 * u));
                    const float fork = std::sin(48 * u + 13 * v + 3 * cord + 0.6f * std::sin(12 * v));
                    const float rib = std::sin(89 * u + 5 * std::sin(v * 5) + 0.4f * fork);
                    const float vein = 0.25f * (1 - ease(0, 0.14f, std::abs(cord))) +
                                       0.17f * (1 - ease(0, 0.25f, std::abs(fork)));
                    colour = tint(d.back, d.sail, ease(0.04f, 0.8f, arch)) *
                             (0.63f + 0.45f * arch + 0.08f * cord + 0.034f * rib - vein -
                              0.35f * ease(0.86f, 0.98f, v));
                    break;
                }
                case Pit:
                    colour = Vec3(19, 13, 11);
                    break;
                case Tongue:
                case Mouth:
                    colour = (mat == Mouth ? Vec3(64, 24, 29) : Vec3(128, 62, 62)) *
                             (0.68f + 0.36f * v + 0.06f * std::sin(39 * u));
                    break;
                case Bib: {
                    const float flute = std::cos(8 * kPi * u);
                    colour =
                        tint(d.back, d.belly, 0.76f) * (0.7f + 0.36f * ease(0, 0.38f, v) + 0.07f * flute);
                    break;
                }
                default:
                    colour = scales(d, mat, u, v);
                    break;
                }
                colour *= 1 + 0.12f * grain;
                image.at(texture.x * tile + x, texture.y * tile + y) = {byte(colour.x), byte(colour.y),
                                                                        byte(colour.z), 255};
            }
        }
    }
    return image;
}

namespace {
struct Drake : Mesh {
    u32 family, rank;
    float bulk, crown;
    Vec3 skull;
    bool flying() const { return family == 1; }
    bool winged() const { return family % 2 == 1; }
    Vec3& pivot(Joint joint) { return actor.rig.pivots[joint]; }

    void body() {
        const float width = 0.14f * bulk;
        const float length = family == 2 ? 1.48f : family == 0 ? 1.06f : 1.32f;
        const float lift = family == 0 ? 0.055f : flying() ? 0.015f : 0.0f;
        pivot(Pelvis) = {-0.12f, 0, 0.405f};
        pivot(kCervical) = {0.20f, 0, 0.432f};
        pivot(Head) = skull;
        pivot(Tail) = {-0.35f, 0, 0.41f};
        pivot(Tip) = {-0.70f * length, -0.06f, 0.215f};
        // A single loft from tail to occiput avoids hard joins at the
        // haunch, shoulder and throat. The tail bends in both planes.
        const Ring spine[] = {
            {{-length, 0.18f, 0.26f + lift}, 0.001f, 0.001f, {Tip}},
            {{-length * 0.96f, 0.146f, 0.223f + lift}, 0.013f, 0.017f, {Tip}},
            {{-length * 0.89f, 0.064f, 0.199f + lift}, 0.019f, 0.024f, {Tip}},
            {{-length * 0.81f, -0.021f, 0.192f + lift}, 0.026f, 0.031f, {Tip}},
            {pivot(Tip), 0.039f, 0.043f, {Tail, Tip, 0.57f}},
            {{-length * 0.59f, -0.055f, 0.26f}, 0.052f, 0.058f, {Tail}},
            {{-0.52f, -0.015f, 0.37f}, 0.08f * bulk, 0.085f, {Tail}},
            {{-0.404f, 0, 0.408f}, width * 0.72f, 0.105f, {Pelvis, Tail, 0.77f}},
            {{-0.325f, 0, 0.416f}, width * 0.87f, 0.131f, {Pelvis, Tail, 0.32f}},
            {{-0.245f, 0, 0.405f}, width, 0.155f, {Pelvis}},
            {{-0.154f, 0, 0.397f}, width * 0.93f, 0.156f, {Pelvis}},
            {{-0.082f, 0, 0.393f}, width * 0.9f, 0.159f, {Pelvis}},
            {{0.028f, 0, 0.391f}, width * 1.06f, 0.183f, {Pelvis}},
            {{0.117f, 0, 0.399f}, width * 1.08f, 0.197f, {Pelvis}},
            {{0.192f, 0, 0.424f}, width, 0.174f, {Pelvis, kCervical, 0.08f}},
            {{0.241f, 0, 0.471f}, width * 0.85f, 0.139f, {Pelvis, kCervical, 0.36f}},
            {{0.263f, 0, 0.528f}, width * 0.75f, 0.111f, {Pelvis, kCervical, 0.81f}},
            {{0.268f + 0.28f * (skull.x - 0.27f), 0, 0.53f + (skull.z - 0.53f) * 0.49f},
             width * 0.6f,
             0.091f,
             {kCervical}},
            {{skull.x - 0.06f, 0, skull.z - 0.025f}, width * 0.53f, 0.082f, {kCervical, Head, 0.21f}},
            {skull, width * 0.56f, 0.08f, {kCervical, Head, 0.59f}},
            {skull + Vec3(0.039f, 0, 0), width * 0.5f, 0.069f, {Head}}};
        loft(Flank, spine, 32, 4, 0.18f);

        // Place shields directly on the moving section, including its
        // normal and both skin weights, so the crest stays seated in flexion.
        for (int i = 0; i < 37; ++i) {
            const float t = 0.055f + 0.024f * i;
            const Ring ring = sample(spine, t);
            const Vec3 along = unit(sample(spine, t + 0.006f).centre - sample(spine, t - 0.006f).centre);
            const auto top = unit(glm::cross(along, kAcross));
            const float ridge = (0.022f + 0.05f * t + 0.023f * std::sin(i * 2.1f)) * crown;
            const float extent = ridge * (family == 2 ? 0.69f : 1.0f);
            const float root = std::min(0.031f, ring.depth * 0.23f);
            const auto p = ring.centre + top * ring.depth;
            spur(i % 3 == 0 ? Horn : Ridge, ring.skin, p - top * root * 0.64f,
                 p + top * extent - along * (extent * 0.88f), top * extent * 0.13f, root, 0.0008f, 0.48f, 8,
                 5);
            if (i < 6 || (i % 2 && family != 2))
                continue;
            for (float side : {-1.0f, 1.0f}) {
                const auto outer = top * 0.63f + side * kAcross * 0.78f;
                const auto base =
                    ring.centre + top * (0.62f * ring.depth) + side * kAcross * (0.76f * ring.width);
                spur(Plate, ring.skin, base - along * 0.006f, base - along * 0.048f + outer * extent * 0.53f,
                     outer * 0.007f, root * 0.81f, 0.0007f, 0.91f, 6, 4);
            }
        }
        if (family == 2) {
            // A flattened caudal shield with lateral spines on heavy land forms.
            const auto tip = spine[1].centre;
            for (float side : {-1.0f, 1.0f}) {
                spur(Plate, {Tip}, tip, tip + Vec3(-0.105f, 0.085f * side, 0.072f),
                     {0, side * 0.013f, 0.014f}, 0.029f, 0.0007f, 0.72f, 9, 7);
                spur(Horn, {Tip}, spine[2].centre, tip + Vec3(-0.041f, 0.092f * side, 0.039f), {0, 0, 0.019f},
                     0.035f, 0.0007f, 0.78f, 8, 6);
            }
        }
        for (int i = 0; i < 15; ++i) {
            const float t = 0.673f + 0.016f * i;
            const auto r = sample(spine, t);
            const auto along = unit(sample(spine, t + 0.006f).centre - sample(spine, t - 0.006f).centre);
            const auto down = unit(glm::cross(kAcross, along));
            patch(12, 3, [&](float u, float v) {
                const float a = 1.53f * (u - 0.5f);
                const float bulge = 0.92f + 0.16f * std::sin(kPi * v);
                const Vec3 p = r.centre + along * ((v - 0.5f) * 0.054f + 0.009f * std::cos(a * 3)) +
                               kAcross * (std::sin(a) * r.width) + down * (r.depth * std::cos(a) * bulge);
                vertex(p, Bib, u, v, r.skin);
            });
        }
    }

    void leg(float side, bool fore) {
        const auto root = fore ? (side > 0 ? LeftArm : RightArm) : (side > 0 ? LeftHip : RightHip);
        const auto hinge = static_cast<Joint>(root + 1);
        const auto paw = static_cast<Joint>(root + 2);
        const float y = side * 0.143f * bulk;
        const float spread = 0.023f * side;
        const Vec3 a = fore ? Vec3(0.17f, y, 0.424f) : Vec3(-0.226f, y, 0.402f);
        const Vec3 b = fore ? Vec3(0.067f, y + spread, 0.241f) : Vec3(-0.078f, y + spread, 0.264f);
        const Vec3 c = fore ? Vec3(0.218f, y + spread, 0.082f) : Vec3(-0.268f, y + spread, 0.109f);
        pivot(root) = a;
        pivot(hinge) = b;
        pivot(paw) = c;
        // The shoulder blade and thigh disappear into the torso. Broad
        // extensor masses narrow to corded wrists and projecting heels.
        const float m = bulk * (fore ? 0.85f : 1);
        const Vec3 distal = c + Vec3(fore ? 0.025f : 0.067f, 0, 0.04f - c.z);
        const auto at = [&](float t) { return tint(a, b, t); };
        const auto lower = [&](float t) { return tint(b, c, t); };
        const Ring profile[] = {
            {a + Vec3(-0.025f, -side * 0.046f, 0.13f), 0.009f, 0.019f, {Pelvis}},
            {a + Vec3(-0.016f, -side * 0.03f, 0.086f), m * 0.067f, m * 0.093f, {Pelvis, root, 0.22f}},
            {a + Vec3(0, -side * 0.017f, 0.018f), m * 0.087f, m * 0.119f, {Pelvis, root, 0.57f}},
            {at(0.27f), m * 0.091f, m * 0.119f, {Pelvis, root, 0.88f}},
            {at(0.55f), m * 0.075f, m * 0.095f, {root}},
            {at(0.83f), m * 0.057f, m * 0.072f, {root, hinge, 0.18f}},
            {b, m * 0.054f, m * 0.059f, {root, hinge, 0.51f}},
            {lower(0.19f), m * 0.052f, m * 0.057f, {root, hinge, 0.84f}},
            {lower(0.35f), m * 0.054f, m * 0.056f, {hinge}},
            {lower(0.69f), m * 0.038f, m * 0.041f, {hinge}},
            {lower(0.91f), m * 0.032f, m * 0.035f, {hinge, paw, 0.28f}},
            {c, m * 0.035f, m * 0.037f, {hinge, paw, 0.55f}},
            {tint(c, distal, 0.53f), 0.035f, 0.031f, {paw}},
            {distal, 0.042f, 0.029f, {paw}},
            {distal + Vec3(0.028f, 0, -0.012f), 0.056f, 0.028f, {paw}},
            {distal + Vec3(0.059f, 0, -0.014f), 0.047f, 0.021f, {paw}},
            {distal + Vec3(0.072f, 0, -0.018f), 0.019f, 0.009f, {paw}}};
        loft(Scale, profile, 16, 2, 0.31f);
        for (int i = 0; i < 5; ++i) {
            const auto ring = sample(profile, 0.074f + i * 0.041f);
            const auto cap = ring.centre + kAcross * (ring.width * side);
            const float point = (family == 2 ? 0.049f : 0.02f) * (1 - 0.12f * i);
            spur(Plate, ring.skin, cap + Vec3(0.024f, -0.013f * side, 0.019f),
                 cap + Vec3(-0.064f, point * side, 0.024f - i * 0.009f), {0, 0.007f * side, 0}, 0.032f,
                 0.001f, 0.63f, 9, 5);
        }
        spur(Horn, {root, hinge, 0.5f}, b + Vec3(0, 0.025f * side, 0),
             b + Vec3(-0.088f, side * 0.061f, 0.041f), {0, side * 0.008f, 0}, 0.023f);
        for (int j = 0; j < 4; ++j) {
            const float finger = j - 1.5f;
            const float reach = 0.116f - 0.011f * finger * finger;
            const Vec3 digit = distal + Vec3(reach, 0.039f * finger, -0.019f);
            const Ring toe[] = {{distal + Vec3(0.019f, 0.022f * finger, -0.014f), 0.018f, 0.021f, {paw}},
                                {distal + Vec3(0.057f, 0.031f * finger, -0.017f), 0.019f, 0.023f, {paw}},
                                {digit + Vec3(-0.021f, -0.003f * finger, 0.004f), 0.016f, 0.021f, {paw}},
                                {digit, 0.017f, 0.021f, {paw}},
                                {digit + Vec3(0.014f, 0.001f * finger, 0), 0.009f, 0.012f, {paw}}};
            // The pad is flattened against the contact plane, independent
            // of the angle at which the toe emerges from the palm.
            const auto first = size();
            sweep(Plate, 10, 8, [&](float t) { return sample(toe, t); });
            auto& positions = actor.surface.positions;
            for (auto i = first; i < positions.size(); ++i)
                if (positions[i].z < actor.rig.height * 0.003f)
                    positions[i].z = 0;
            spur(Horn, {paw}, digit + Vec3(0.004f, 0, 0.005f), digit + Vec3(0.054f, finger * 0.006f, -0.017f),
                 {0.004f, 0, 0.011f}, 0.013f, 0.0005f, 0.74f, 8, 6);
        }
        const auto outer = c + Vec3(-0.009f, side * 0.018f, 0.008f);
        spur(Horn, {paw}, outer, outer + Vec3(-0.028f, side * 0.04f, -0.042f), {-0.011f, 0.008f * side, 0},
             0.014f);
    }

    void face(float side) {
        const auto at = [&](float x, float y, float z) { return skull + Vec3(x, side * y, z); };
        const auto n = unit(Vec3(0.58f, 0.8f * side, 0.19f));
        const auto across = unit(Vec3(-0.81f * side, 0.54f, 0.18f * side));
        const auto up = unit(glm::cross(n, across));
        const auto eye = at(0.112f, 0.085f, 0.04f);
        // The brow overhangs a recessed canthus. The corneal dome is
        // flattened into the corners, leaving the slit pupil on its apex.
        const auto orbit = [&](float a, float b) {
            const float aperture = 1 - 0.94f * a * a;
            return eye + across * (a * 0.026f) + up * (b * 0.0115f * aperture) +
                   n * (0.008f * aperture * (1 - b * b) - 0.003f * a * a);
        };
        patch(16, 8, [&](float u, float v) {
            const float a = 2 * u - 1, b = 2 * v - 1;
            vertex(orbit(a, b), Cornea, u, 0.5f + 0.5f * b * (1 - 0.94f * a * a), {Head});
        });
        for (float lid : {-1.0f, 1.0f}) {
            sweep(
                lid > 0 ? Plate : Scale, 8, 12,
                [&](float t) {
                    const float a = 2 * t - 1;
                    const float r = (lid > 0 ? 0.006f : 0.004f) * (1 - 0.66f * a * a);
                    return Ring{orbit(a, lid) + up * (r * lid * 0.68f), r, r * 0.82f, {Head}};
                },
                up);
        }
        const Ring brow[] = {{at(0.15f, 0.057f, 0.039f), 0.008f, 0.01f, {Head}},
                             {at(0.124f, 0.074f, 0.059f), 0.021f, 0.014f, {Head}},
                             {at(0.091f, 0.089f, 0.066f), 0.022f, 0.021f, {Head}},
                             {at(0.059f, 0.095f, 0.071f), 0.024f, 0.02f, {Head}},
                             {at(0.018f, 0.101f, 0.084f), 0.016f, 0.012f, {Head}},
                             {at(-0.022f, 0.108f, 0.098f), 0.001f, 0.002f, {Head}}};
        loft(Plate, brow, 12, 3, 0.44f);
        // Nasal rim rises above the end of the maxilla, with a dark
        // cavity on the forward facing surface and a folded rear valve.
        const auto nostril = at(0.264f, 0.04f, 0.028f);
        const auto axis = unit(Vec3(0.61f, side * 0.43f, 0.72f));
        const auto tangent = unit(Vec3(-0.47f * side, 0.84f, -0.092f * side));
        const auto radial = unit(glm::cross(axis, tangent));
        const auto aperture = [&](float u) {
            const float t = 2 * kPi * u;
            return tangent * (0.008f * std::cos(t)) + radial * (0.014f * std::sin(t));
        };
        patch(
            16, 5,
            [&](float u, float v) {
                vertex(nostril + aperture(u) * (1.68f - 0.91f * v) +
                           axis * (0.014f * std::sin(kPi * v) - 0.007f),
                       Scale, u, v, {Head});
            },
            true);
        patch(
            16, 3,
            [&](float u, float v) {
                vertex(nostril + axis * (0.002f + 0.003f * v) + aperture(u) * (0.006f + v), Pit, u, v,
                       {Head});
            },
            true, true);
        // Descending malar shields and the upper lip protect the gumline.
        for (int i = 0; i < 4; ++i) {
            const auto cheek = at(0.099f - 0.02f * i, 0.091f + 0.004f * i, 0.001f + 0.011f * i);
            const float reach = (0.048f + 0.019f * i) * (family == 0 ? 1.4f : 1.0f);
            spur(i == 3 ? Horn : Plate, {Head}, cheek,
                 cheek + Vec3(-reach, side * reach * 0.61f, -0.041f + 0.02f * i), {0, side * 0.009f, 0.006f},
                 0.024f, 0.0007f, 0.79f, 9, 7);
        }
        const Ring lip[] = {{at(0.077f, 0.077f, -0.021f), 0.023f, 0.021f, {Head}},
                            {at(0.129f, 0.059f, -0.031f), 0.018f, 0.018f, {Head}},
                            {at(0.179f, 0.051f, -0.033f), 0.014f, 0.016f, {Head}},
                            {at(0.217f, 0.049f, -0.034f), 0.014f, 0.017f, {Head}},
                            {at(0.257f, 0.041f, -0.039f), 0.013f, 0.015f, {Head}},
                            {at(0.281f, 0.019f, -0.04f), 0.012f, 0.017f, {Head}},
                            {at(0.285f, 0, -0.039f), 0.01f, 0.016f, {Head}}};
        loft(Scale, lip, 10, 3);
        const Ring chin[] = {{at(0.047f, 0.054f, -0.059f), 0.021f, 0.029f, {kJaw}},
                             {at(0.124f, 0.052f, -0.07f), 0.015f, 0.019f, {kJaw}},
                             {at(0.204f, 0.045f, -0.072f), 0.012f, 0.013f, {kJaw}},
                             {at(0.255f, 0.036f, -0.07f), 0.012f, 0.013f, {kJaw}},
                             {at(0.274f, 0.016f, -0.069f), 0.01f, 0.014f, {kJaw}},
                             {at(0.276f, 0, -0.068f), 0.007f, 0.011f, {kJaw}}};
        loft(Scale, chin, 10, 3);
        for (int i = 0; i < 9; ++i) {
            const float t = i / 8.0f;
            const float x = 0.119f + t * 0.147f;
            const float y = 0.047f + 0.026f * std::exp(-6 * t) + 0.008f * std::sin(kPi * t) - 0.013f * t * t;
            const float z = -0.033f - 0.008f * std::sin(kPi * t) - 0.01f * t * t;
            spur(Scale, {Head}, at(x - 0.007f, y + 0.003f, z + 0.031f),
                 at(x + 0.006f, y + 0.008f, z + 0.006f), {0, 0.003f * side, -0.002f}, 0.013f, 0.008f, 0.66f,
                 7, 4);
            const bool fang = i == 6 || i == 2;
            const auto tooth = at(x, y - 0.002f, z + 0.006f);
            spur(Tooth, {Head}, tooth, tooth + Vec3(-0.009f, side * 0.004f, fang ? -0.044f : -0.024f),
                 {0.005f, side * 0.001f, 0}, fang ? 0.009f : 0.006f, 0.00035f, 0.8f, 6, 5);
            const auto lower = at(x - 0.006f, y - 0.012f, -0.067f);
            spur(Tooth, {kJaw}, lower, lower + Vec3(0.003f, 0, 0.02f), {0.002f, 0, 0}, 0.005f);
        }

        // Different growth directions for hooked, swept and branching horns.
        const float flare = family == 0 ? 0.092f : family == 2 ? 0.046f : 0.075f;
        const float length = (family == 2 ? 0.134f : 0.185f) * crown;
        const float rise = (flying() ? 0.079f : 0.132f) * crown;
        const Ring horn[] = {
            {at(0.056f, 0.061f, 0.059f), 0.036f, 0.042f, {Head}},
            {at(0.019f, 0.07f, 0.086f), 0.033f, 0.035f, {Head}},
            {at(-length * 0.19f, 0.074f + flare * 0.3f, 0.074f + rise * 0.36f), 0.027f, 0.028f, {Head}},
            {at(-length * 0.49f, 0.075f + flare * 0.63f, 0.074f + rise * 0.54f), 0.019f, 0.022f, {Head}},
            {at(-length * 0.78f, 0.074f + flare, 0.074f + rise * 0.67f), 0.01f, 0.012f, {Head}},
            {at(-length, 0.068f + flare * (rank == 1 ? 0.74f : 1.28f), 0.074f + rise),
             0.0006f,
             0.0008f,
             {Head}}};
        loft(Horn, horn, 12, 4, 0.38f);
        if (rank == 2 || family == 3)
            spur(Horn, {Head}, horn[2].centre, horn[2].centre + Vec3(-0.063f, side * 0.059f, 0.076f),
                 {0, side * 0.011f, -0.01f}, 0.017f);
        if (family == 0 || family == 3) {
            for (int i = 0; i < 3; ++i) {
                const auto spurRoot = at(0.047f + i * 0.024f, 0.063f - 0.009f * i, -0.07f);
                spur(Ridge, {kJaw}, spurRoot,
                     spurRoot + Vec3(-0.083f + 0.022f * i, 0.036f * side, -0.058f + 0.01f * i),
                     {0.019f, 0, -0.005f}, 0.012f, 0.0004f, 0.7f);
            }
        }
    }

    void head() {
        pivot(kJaw) = skull + Vec3(0.033f, 0, -0.041f);
        const auto profile = [&](Hide hide, Joint joint,
                                 std::initializer_list<std::array<float, 4>> sections) {
            std::vector<Ring> rings;
            for (const auto& s : sections)
                rings.push_back({skull + Vec3(s[0], 0, s[1]), s[2], s[3], {joint}});
            loft(hide, rings, 24, 3, 0.61f);
        };
        profile(Scale, Head,
                {{-0.061f, 0, 0.034f, 0.037f},
                 {-0.018f, 0.003f, 0.089f, 0.082f},
                 {0.033f, 0.009f, 0.11f, 0.092f},
                 {0.075f, 0.012f, 0.104f, 0.081f},
                 {0.115f, 0.009f, 0.083f, 0.064f},
                 {0.152f, 0.002f, 0.067f, 0.048f},
                 {0.203f, 0.001f, 0.059f, 0.043f},
                 {0.233f, -0.002f, 0.062f, 0.046f},
                 {0.262f, -0.011f, 0.053f, 0.041f},
                 {0.284f, -0.022f, 0.037f, 0.029f},
                 {0.302f, -0.043f, 0.002f, 0.004f}});
        profile(Mouth, Head,
                {{0.04f, -0.048f, 0.049f, 0.021f},
                 {0.11f, -0.045f, 0.068f, 0.016f},
                 {0.17f, -0.039f, 0.049f, 0.011f},
                 {0.233f, -0.043f, 0.047f, 0.009f},
                 {0.27f, -0.042f, 0.022f, 0.006f}});
        profile(Bib, kJaw,
                {{0.002f, -0.05f, 0.028f, 0.032f},
                 {0.033f, -0.046f, 0.077f, 0.049f},
                 {0.087f, -0.063f, 0.07f, 0.04f},
                 {0.149f, -0.078f, 0.055f, 0.026f},
                 {0.227f, -0.076f, 0.051f, 0.018f},
                 {0.259f, -0.073f, 0.044f, 0.023f},
                 {0.275f, -0.068f, 0.002f, 0.001f}});
        profile(Mouth, kJaw,
                {{0.032f, -0.044f, 0.062f, 0.033f},
                 {0.085f, -0.056f, 0.062f, 0.024f},
                 {0.157f, -0.06f, 0.052f, 0.01f},
                 {0.223f, -0.063f, 0.049f, 0.011f},
                 {0.267f, -0.062f, 0.021f, 0.005f}});
        profile(Tongue, kJaw,
                {{0.036f, -0.035f, 0.043f, 0.041f},
                 {0.104f, -0.049f, 0.043f, 0.021f},
                 {0.174f, -0.052f, 0.028f, 0.012f},
                 {0.242f, -0.061f, 0.012f, 0.005f}});
        for (float side : {-1.0f, 1.0f})
            face(side);
        const auto tip = skull + Vec3(0.221f, 0, 0.032f);
        const float horn = family == 2 ? 0.098f : 0.035f + 0.014f * rank;
        spur(Horn, {Head}, tip, tip + Vec3(horn * 0.54f, 0, horn), {-0.008f, 0, 0.003f}, 0.027f, 0.0008f,
             0.71f, 11, 9);
        for (int i = 0; i < 5; ++i) {
            const auto p = skull + Vec3(0.17f - i * 0.036f, 0, 0.041f + 0.011f * i);
            spur(Plate, {Head}, p, p + Vec3(-0.033f, 0, 0.035f + i * 0.006f), {0.003f, 0, 0.005f}, 0.019f,
                 0.001f, 0.6f);
        }
    }

    void wing(float side) {
        const auto wing = side > 0 ? LeftWing : RightWing;
        const auto at = [&](float x, float y, float z) {
            return Vec3(x, side * (0.11f + (y - 0.11f) * (0.95f + 0.05f * rank)), z);
        };
        const Vec3 shoulder = at(0.116f, 0.103f, 0.492f);
        const Vec3 elbow = flying() ? at(-0.054f, 0.324f, 0.602f) : at(-0.073f, 0.216f, 0.625f);
        const Vec3 wrist = flying() ? at(0.152f, 0.596f, 0.761f) : at(0.045f, 0.36f, 0.905f);
        const Vec3 haunch = at(-0.281f, 0.088f, 0.435f);
        pivot(wing) = shoulder;
        const std::array<Vec3, 5> tips =
            flying() ? std::array{at(-0.131f, 1.214f, 0.604f), at(-0.427f, 0.993f, 0.486f),
                                  at(-0.626f, 0.723f, 0.428f), at(-0.611f, 0.466f, 0.407f),
                                  at(-0.456f, 0.26f, 0.404f)}
                     : std::array{at(-0.353f, 0.628f, 0.812f), at(-0.678f, 0.578f, 0.674f),
                                  at(-0.748f, 0.439f, 0.556f), at(-0.631f, 0.325f, 0.436f),
                                  at(-0.461f, 0.235f, 0.391f)};
        const auto weight = [&](Vec3 p) {
            // The wrist leads each stroke. The elastic trailing fingers
            // are carried along progressively farther from the flank.
            const float reach = std::abs(p.y) + std::max(0.0f, p.z - 0.49f) * 0.53f;
            return Binding{Pelvis, wing, ease(0.093f, flying() ? 0.41f : 0.35f, reach)};
        };
        const auto digit = [&](std::size_t i, float t) {
            const float curl = 4 * t * (1 - t);
            const auto bow = Vec3(0.027f - 0.012f * i, side * (0.036f + 0.009f * i), i == 0 ? 0.09f : 0.04f);
            return tint(wrist, tips[i], t) + bow * curl;
        };
        // Every membrane meets the same bowed finger curves as its
        // neighbours. The free edges are scalloped between the long digits.
        for (std::size_t i = 0; i < tips.size(); ++i) {
            sweep(
                Ridge, i == 0 ? 12 : 8, 18,
                [&](float v) {
                    const auto p = digit(i, v);
                    const float knuckle = 0.003f * ease(0.11f, 0, std::abs(v - 0.53f));
                    const float r = (i == 0 ? 0.021f : 0.014f) * (1 - 0.88f * v) + knuckle;
                    return Ring{p, r, r * 0.84f, weight(p)};
                },
                kUp);
            const auto end = tips[i] + unit(tips[i] - digit(i, 0.87f)) * 0.042f;
            spur(Horn, weight(tips[i]), digit(i, 0.971f), end, {0, 0, -0.003f}, 0.006f);
            if (i == 0)
                continue;
            patch(
                12, 18,
                [&](float u, float v) {
                    const float chord = 4 * u * (1 - u);
                    const float r = 0.003f + 0.997f * v * (1 - 0.112f * v * chord);
                    const float camber = (0.022f + 0.003f * std::sin(17 * u)) * chord * std::sin(kPi * r);
                    const auto p = tint(digit(i - 1, r), digit(i, r), u) +
                                   Vec3(0, side * (flying() ? 0.19f : 1.0f), 1) * camber;
                    vertex(p, Membrane, u, v, weight(p));
                },
                false, side > 0);
        }
        // The inner membrane spans the humerus, radius and innermost ray.
        for (int panel = 0; panel < 3; ++panel)
            patch(
                12, 16,
                [&](float u, float v) {
                    const auto edge = panel == 0   ? tint(shoulder, elbow, u)
                                      : panel == 1 ? tint(elbow, wrist, u)
                                                   : digit(4, u);
                    const float pleat = 0.01f * std::sin(kPi * v) * std::sin(11 * kPi * u);
                    const auto p = tint(haunch, edge, 0.003f + 0.997f * v) + Vec3(0, side * pleat, pleat);
                    vertex(p, Membrane, u, v, weight(p));
                },
                false, side > 0);
        const Ring arm[] = {
            {shoulder, 0.064f, 0.076f, weight(shoulder)},
            {tint(shoulder, elbow, 0.43f), 0.058f, 0.062f, weight(tint(shoulder, elbow, 0.43f))},
            {tint(shoulder, elbow, 0.89f), 0.039f, 0.04f, weight(tint(shoulder, elbow, 0.89f))},
            {elbow, 0.041f, 0.047f, weight(elbow)},
            {tint(elbow, wrist, 0.25f), 0.041f, 0.043f, weight(tint(elbow, wrist, 0.25f))},
            {tint(elbow, wrist, 0.83f), 0.022f, 0.028f, weight(tint(elbow, wrist, 0.83f))},
            {wrist, 0.032f, 0.032f, {wing}},
            {digit(0, 0.045f), 0.019f, 0.018f, {wing}}};
        loft(Scale, arm, 14, 3);
        const auto claw = wrist + Vec3(0.042f, side * 0.021f, 0.052f);
        spur(Plate, {wing}, wrist, claw, {0.008f, 0, 0}, 0.023f, 0.012f);
        spur(Horn, {wing}, claw, claw + Vec3(0.069f, side * 0.012f, 0.015f), {0.004f, 0, 0.018f}, 0.014f);
        spur(Horn, weight(elbow), elbow, elbow + Vec3(-0.105f, side * 0.01f, 0.058f), {0, 0, -0.009f},
             0.023f);
    }
};
} // namespace

void buildDrake(Actor& actor, const core::Image& front, u32 variant) {
    variant %= 12;
    const auto family = variant / 3, rank = variant % 3;
    auto& rig = actor.rig;
    rig.variant = variant;
    rig.height = static_cast<float>(front.height());
    rig.stride = family == 1 ? 0 : (family == 2 ? 0.395f : 0.433f) * rig.height;
    rig.lyingHeight = 0.218f * rig.height;
    rig.pivots.fill(Vec3(0));
    actor.surface.picture = hide(kDyes[variant]);
    constexpr std::array<float, 4> mass{0.94f, 0.88f, 1.16f, 1.02f};
    constexpr std::array<Vec3, 4> head{
        {{0.335f, 0, 0.79f}, {0.458f, 0, 0.67f}, {0.475f, 0, 0.64f}, {0.368f, 0, 0.741f}}};
    const auto skull = head[family] + Vec3(0.016f * rank, 0, 0.014f * rank);
    Drake drake{{actor}, family, rank, mass[family] + 0.044f * rank, 0.81f + 0.15f * rank, skull};
    drake.body();
    drake.head();
    for (float side : {-1.0f, 1.0f}) {
        drake.leg(side, true);
        drake.leg(side, false);
        if (drake.winged())
            drake.wing(side);
    }
    for (auto& pivot : rig.pivots)
        pivot *= rig.height;
}

namespace {
// Rotate one link from its rest vector onto the solved joint positions.
// A pure rotation preserves the section around the limb's long axis.
glm::mat4 alignLink(Vec3 rest, Vec3 end, Vec3 a, Vec3 b) {
    const Vec3 x = unit(end - rest), y = unit(b - a);
    const auto axis = glm::cross(x, y);
    glm::mat4 m = glm::translate(glm::mat4(1), a);
    if (glm::dot(axis, axis) > 1e-12f)
        m = glm::rotate(m, std::atan2(glm::length(axis), glm::dot(x, y)), unit(axis));
    return glm::translate(m, -rest);
}

void plantLeg(BonePalette& bones, const Rig& rig, Joint root, float step, bool walk, float fall, float fly,
              float beat) {
    const bool fore = root == LeftArm || root == RightArm;
    const float side = root == LeftArm || root == LeftHip ? 1.0f : -1.0f;
    const float h = rig.height;
    const auto bend = static_cast<Joint>(root + 1), paw = static_cast<Joint>(root + 2);
    const auto& pivots = rig.pivots;
    // Stagger the hind pair a little ahead of the diagonal forefeet.
    // The support phase is linear in world travel. At toe-off the first
    // derivative matches the previous frame and the next heel strike.
    const float t = std::fmod(step + (side > 0 ? 0 : 0.5f) + (fore ? 0 : 0.61f), 1.0f);
    const float travel = walk ? rig.strideLength() * (0.313f - t + ease(0.626f, 1, t)) : 0;
    const float arc = walk ? std::sin(kPi * std::max(0.0f, t - 0.626f) / 0.374f) : 0;
    const float lift = arc * arc;
    const float tuck = fly * (0.123f + 0.012f * beat);
    const Vec3 drift(travel + h * (fall * (fore ? 0.106f : -0.09f) - tuck),
                     side * h * (0.018f * lift + 0.125f * fall - 0.026f * fly),
                     h * (0.071f * lift + tuck + 0.067f * fly));
    const Vec3 a = Vec3(bones[Pelvis] * Vec4(pivots[root], 1));
    const Vec3 c = pivots[paw] + drift;
    const Vec3 direction = unit(c - a);
    const float reach = glm::length(c - a);
    const float upper = glm::distance(pivots[root], pivots[bend]);
    const float lower = glm::distance(pivots[bend], pivots[paw]);
    const float along = (upper * upper - lower * lower + reach * reach) / (2 * reach);
    const float offset = std::sqrt(std::max(0.0f, upper * upper - along * along));
    // As the belly touches down, the elbows and knees slide out to the
    // sides instead of bending through the ground or the rib cage.
    const Vec3 pole((fore ? -1.0f : 1.0f) * (1 - 0.75f * fall), side * (0.14f + 1.1f * fall), 0.95f * fall);
    const auto b = a + direction * along + unit(pole - direction * glm::dot(direction, pole)) * offset;
    bones[root] = alignLink(pivots[root], pivots[bend], a, b);
    bones[bend] = alignLink(pivots[bend], pivots[paw], b, c);
    auto foot = glm::translate(glm::mat4(1), c);
    foot = glm::rotate(foot, side * (0.43f * fall + 0.09f * lift), kUp);
    foot = glm::rotate(foot, fly * (0.61f + beat * 0.061f) + lift * (0.85f - t) * 1.55f, kAcross);
    bones[paw] = glm::translate(foot, -pivots[paw]);
}
} // namespace

BonePalette animateDrake(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    using Pose = data::MonsterPose;
    const float h = rig.height;
    const bool airborne = rig.variant / 3 == 1;
    const bool walk = !airborne && pose == Pose::Walking;
    const double period = duration > 0 && std::isfinite(duration) ? duration : 0.94;
    const double time = std::max(0.0, seconds);
    const float phase = static_cast<float>(std::min(1.0, time / period));
    const float step = walk ? static_cast<float>(std::fmod(time, period) / period) : 0;
    const float cycle = 2 * kPi * step;
    const float fall = pose == Pose::Dead ? 1 : pose == Pose::Dying ? ease(0.07f, 0.88f, phase) : 0;
    const float alive = 1 - fall;
    const float fly = airborne ? alive : 0;
    const auto pulse = [&](Pose state, float start, float peak, float hold) {
        return pose == state ? ease(start, peak, phase) * (1 - ease(hold, 1, phase)) : 0;
    };
    const float lunge = pulse(Pose::MeleeAttack, 0.18f, 0.47f, 0.55f);
    const float bite = pulse(Pose::MeleeAttack, 0.04f, 0.32f, 0.44f) * (1 - ease(0.44f, 0.59f, phase));
    const float roar = pulse(Pose::RangedAttack, 0.06f, 0.38f, 0.71f);
    const float flinch = pulse(Pose::Hit, 0, 0.18f, 0.24f);
    const float glance = pulse(Pose::Fidget, 0.03f, 0.42f, 0.62f);
    const float t = static_cast<float>(std::fmod(time, 300.0));
    const float breath = alive * std::sin(t * 2.36f);
    const float gait = walk ? std::sin(cycle) : 0;
    const float transfer = walk ? std::sin(cycle + 0.91f) : 0;
    const float flight = t * (pose == Pose::Walking ? 7.13f : 6.07f);
    const float flap = std::sin(flight) * fly;
    const float surge = std::sin(flight - 1.14f) * fly;
    const float settle = pose == Pose::Dying ? std::sin(kPi * phase) * alive : 0;
    const float drop = fall * (rig.lyingHeight - rig.pivots[Pelvis].z);
    const Vec3 offset(0.058f * lunge - 0.049f * flinch + 0.019f * roar - 0.03f * fall,
                      0.016f * transfer + 0.027f * fall,
                      0.006f * breath - 0.012f * transfer * transfer - 0.028f * lunge - 0.023f * flinch +
                          0.084f * fly - 0.035f * surge - 0.037f * settle);
    BonePalette bones;
    bones.fill(glm::mat4(1));
    const auto joint = [&](Joint id, Joint parent, float roll, float pitch, float yaw) {
        const auto p = rig.pivots[id];
        auto m = glm::translate(bones[parent], p);
        m = glm::rotate(m, yaw, kUp);
        m = glm::rotate(m, pitch, kAcross);
        m = glm::rotate(m, roll, Vec3(1, 0, 0));
        bones[id] = glm::translate(m, -p);
    };
    bones[Pelvis] = glm::translate(glm::mat4(1), offset * h + drop * kUp);
    joint(Pelvis, Pelvis, 0.033f * gait + 0.13f * flinch + 0.092f * settle,
          0.042f * lunge - 0.045f * roar + 0.018f * breath + 0.049f * flap,
          0.049f * gait - 0.078f * flinch + 0.046f * glance);

    const Vec3 neck = rig.pivots[Head] - rig.pivots[kCervical];
    const float sink = std::atan2(neck.z, neck.x) + std::asin(0.084f * h / glm::length(neck));
    const float pitch = 0.51f * lunge - 0.24f * roar - 0.28f * flinch + 0.041f * breath - 0.042f * transfer +
                        0.061f * surge + fall * sink;
    joint(kCervical, Pelvis, 0.15f * glance - 0.075f * settle, pitch,
          0.071f * gait + 0.27f * glance + 0.37f * fall + 0.14f * flinch);
    joint(Head, kCervical, -0.086f * glance + 0.17f * fall,
          -pitch * 0.83f + 0.14f * lunge - 0.19f * roar - 0.14f * flap + 0.022f * breath +
              fall * (0.014f - 0.17f * sink),
          -0.092f * gait + 0.38f * glance + 0.21f * fall + 0.065f * alive * std::sin(t * 1.43f));
    joint(kJaw, Head, 0,
          0.019f * alive + 0.017f * breath + 0.72f * bite + 0.69f * roar + 0.21f * flinch + 0.08f * glance,
          0);
    const float wave = walk ? cycle : t * 1.9f;
    joint(Tail, Pelvis, 0, 0.112f * fall + 0.062f * surge - 0.01f * breath,
          alive * 0.155f * std::sin(wave - 0.67f) - 0.21f * glance - 0.135f * fall);
    joint(Tip, Tail, 0, 0.044f * flap - 0.035f * fall, alive * 0.32f * std::sin(wave - 1.5f) + 0.35f * fall);
    for (float side : {-1.0f, 1.0f}) {
        plantLeg(bones, rig, side > 0 ? LeftArm : RightArm, step, walk, fall, fly, flap);
        plantLeg(bones, rig, side > 0 ? LeftHip : RightHip, step, walk, fall, fly, surge);
        if (rig.variant / 3 % 2 == 1) {
            const float bank = airborne ? 0.442f * flap + 0.081f * fly - 0.175f * fall
                                        : 0.042f * breath + 0.049f * transfer + 0.24f * roar - 0.97f * fall;
            joint(side > 0 ? LeftWing : RightWing, Pelvis, side * (bank + 0.17f * flinch + 0.11f * lunge),
                  0.063f * fall + 0.072f * surge, side * (0.126f * surge - 0.06f * breath + 0.188f * fall));
        }
    }
    return bones;
}
} // namespace mm6r::assets
