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

enum Element { Air, Earth, Fire, Water, Genie, Ooze };
enum Dye {
    Flow,
    Fringe,
    Crest,
    Light,
    Deep,
    Rock,
    Scale,
    Crystal,
    Gold,
    Cloth,
    Skin,
    Hair,
    Ivory,
    Eye,
    Rim,
    Streak
};

struct Palette {
    Vec3 body, shadow, edge;
};

// The djinn has no stone plates. Keep those atlas tiles for the complexion
// and irises so the eyelids and fingertips can still use unpainted skin.
constexpr Dye kComplexion = Rock, kIris = Scale;
constexpr Mask kDjinn{Skin, Deep, Hair, Ivory, kIris, Eye, .977f, .086f, 1.11f};

float beardLine(float y) {
    const float t = std::abs(y) / 56;
    return 799 + 24 * t * t + 3 * std::sin(6 * t) + 3 * ease(.83f, 1, t);
}

Vec3 complexion(const Palette& p, float u, float v, float grain, float curl) {
    const float angle = Mask::azimuth(u), z = Mask::elevation(v);
    const float y = kDjinn.section(z).z * std::sin(angle);
    const float w = std::abs(y);
    const float front = ease(.02f, .45f, std::cos(angle));
    const auto stain = [&](float h, float level, float wide, float tall) {
        return front * ease(1, 0, sq((w - h) / wide) + sq((z - level) / tall));
    };
    const float orbit = stain(29, 855, 28, 19);
    const float crease = stain(31, 844 + .16f * (w - 32), 23, 2.8f);
    const float cheek = stain(36, 836, 22, 15);
    const float lip = stain(6, kDjinn.seam(y) - 1, 22, 8);
    const float ridge = stain(6, 858, 7, 23);
    const float shade = .99f + .026f * curl + .115f * grain - .23f * orbit - .14f * crease + .085f * cheek -
                        .21f * ease(866, 883, z) + .08f * ridge;
    Vec3 tint = glm::mix(p.body, p.shadow, .24f * orbit + .40f * lip);
    tint += Vec3(34, -7, -9) * (lip + .29f * cheek + .34f * stain(4, 831, 19, 12));
    // Individual beard roots disappear into a stubble gradient below
    // the ear. Keep the same asymmetric lip seam as the actual mesh.
    const float line = beardLine(y) + 2 * curl + 5 * grain;
    const float sideburn = ease(52, 64, w) * ease(854, 829, z);
    const float beard = std::max(ease(line + 10, line - 5, z), sideburn);
    const float shadow = beard * (.67f + .21f * grain) * ease(-.35f, .21f, std::cos(angle));
    return glm::mix(tint * shade, Vec3(28, 24, 33), shadow);
}

Vec3 iris(const Palette& p, float u, float v, float grain) {
    const float x = u * 2 - 1, y = v * 2 - 1;
    const float radius = std::sqrt(x * x + y * y);
    const float spokes = std::cos(29 * std::atan2(y, x) + 3 * radius + 2 * grain);
    const float rim = ease(.38f, .53f, radius) * ease(1, .79f, radius);
    const auto colour = glm::mix(p.edge, Vec3(247, 148, 45), .69f - .16f * spokes + .09f * grain);
    return glm::mix(Vec3(17, 18, 25), colour * (.82f - .26f * y), rim);
}

constexpr std::array<Palette, 18> shades{{{{139, 187, 198}, {47, 72, 86}, {223, 254, 249}},
                                          {{131, 165, 210}, {50, 67, 117}, {222, 244, 255}},
                                          {{126, 113, 176}, {40, 40, 82}, {248, 224, 255}},
                                          {{144, 116, 83}, {58, 43, 26}, {252, 184, 64}},
                                          {{94, 112, 83}, {41, 52, 39}, {150, 239, 142}},
                                          {{81, 78, 79}, {41, 32, 28}, {255, 96, 26}},
                                          {{246, 114, 22}, {99, 19, 13}, {255, 246, 145}},
                                          {{238, 53, 13}, {97, 11, 21}, {255, 203, 71}},
                                          {{67, 151, 251}, {43, 25, 106}, {223, 241, 255}},
                                          {{36, 155, 149}, {15, 49, 67}, {173, 251, 224}},
                                          {{47, 119, 183}, {21, 39, 76}, {181, 243, 255}},
                                          {{51, 79, 132}, {17, 32, 61}, {134, 255, 229}},
                                          {{65, 137, 157}, {45, 47, 80}, {144, 253, 230}},
                                          {{154, 74, 62}, {76, 24, 32}, {255, 197, 78}},
                                          {{99, 73, 161}, {43, 32, 70}, {239, 182, 255}},
                                          {{104, 164, 65}, {32, 65, 24}, {215, 250, 104}},
                                          {{185, 110, 29}, {73, 33, 15}, {248, 211, 72}},
                                          {{127, 58, 120}, {52, 17, 49}, {237, 137, 204}}}};

core::Image atlas(u32 id) {
    const auto& p = shades[id];
    const auto kind = static_cast<Element>(id / 3);
    const auto byte = [](float f) { return static_cast<u8>(std::clamp(f, 0.f, 255.f)); };
    core::Image image(512, 512);
    for (u32 y = 0; y < 512; ++y) {
        for (u32 x = 0; x < 512; ++x) {
            const auto dye = static_cast<Dye>(x / 128 + 4 * (y / 128));
            const float u = std::clamp(((x % 128 + .5f) / 128 - .034f) / .932f, 0.f, 1.f);
            const float v = std::clamp(((y % 128 + .5f) / 128 - .034f) / .932f, 0.f, 1.f);
            const float grain = noise(x, y) - .5f;
            const float a = turn * u, b = turn * v;
            const float curl =
                std::sin(3 * a + 2 * b) + .52f * std::sin(a - 4 * b) + .20f * std::cos(10 * a + b);
            const float line = std::sin(9 * a + 2 * b + 2.3f * curl);
            const float vein = std::cos(5 * a + b + .61f * line + 1.5f * curl);
            const float ends = ease(.2f, 0, std::min(v, 1 - v));
            Vec3 c = p.body;
            float alpha = 241;
            switch (dye) {
            case Flow:
            case Fringe:
            case Streak:
            case Crest: {
                float bright = .48f + .17f * curl + .13f * line + .24f * vein;
                if (kind == Fire)
                    bright += .49f - .88f * v;
                if (dye == Crest || dye == Streak)
                    bright += .46f;
                if (dye == Fringe)
                    bright -= .13f;
                c = glm::mix(p.shadow, p.body, ease(-.32f, .59f, bright));
                c = glm::mix(c, p.edge, .93f * ease(.50f, 1.22f, bright));
                c += p.edge * (.18f * ease(.82f, 1, vein) + .035f * grain);
                if (dye == Streak || dye == Fringe)
                    alpha = 150 + 70 * (1 - ends) * ease(-.88f, .96f, vein);
                else
                    alpha = 234 - 23 * ends + 9 * line;
                if (kind == Genie) {
                    // Wisps share the hue of the skin. Keep the bright fringe
                    // translucent so it breaks up before touching the ground.
                    const float vapour = ease(-1, 1.2f, .62f * curl + .37f * vein + .25f * line);
                    c = glm::mix(p.body, p.edge, .17f + .54f * vapour + (dye == Streak ? .22f : 0));
                    // Density occupies the range above the shader's cutout.
                    const float density = dye == Flow ? 43 + 48 * vapour : 8 + 62 * vapour;
                    alpha = 146 + density * ease(0, .38f, v);
                }
                break;
            }
            case Rock:
            case Scale: {
                if (kind == Genie) {
                    c = dye == kComplexion ? complexion(p, u, v, grain, curl) : iris(p, u, v, grain);
                    break;
                }
                // Pressure bands break into little pits and flecks of quartz.
                const float strata = std::sin(b * 12 + 2 * std::cos(a * 3) + 1.6f * curl + 1.8f * grain);
                const float pits = ease(.50f, .89f, grain + .34f * line + .13f * curl);
                const float split = ease(.16f, .015f, std::abs(vein + .19f * curl + .24f * grain));
                c = kind == Earth ? p.body : p.shadow;
                if (dye == Scale)
                    c = glm::mix(c, p.shadow, .52f);
                c *= .99f + .16f * curl + .10f * strata + .37f * grain - .44f * pits - .38f * split -
                     .27f * ends;
                c += Vec3(39, 34, 29) * ease(.4f, .5f, grain) * ease(0, 1, line);
                if (kind == Fire)
                    c = glm::mix(c * .48f, p.body, split * .82f);
                break;
            }
            case Gold:
            case Rim: {
                const float inlay =
                    ease(.09f, .02f, std::abs(std::abs(std::sin(10 * a)) - .87f * std::abs(2 * v - 1)));
                c = glm::mix(Vec3(173, 110, 37), Vec3(237, 197, 89), .72f + .17f * curl + .24f * line);
                c *= .89f + .14f * grain - .20f * ends + .09f * std::sin(b * 13);
                if (dye == Rim)
                    c = glm::mix(c, p.shadow, inlay);
                if (kind == Genie) {
                    const float border = ease(.40f, .47f, std::abs(v - .5f));
                    const float patina = .56f + .1f * vein + .12f * curl + .15f * grain;
                    c = glm::mix(Vec3(144, 79, 35), Vec3(236, 202, 125), patina + .26f * border);
                    if (dye == Rim)
                        c = glm::mix(c, Vec3(64, 47, 36), inlay * (1 - border));
                }
                break;
            }
            case Crystal:
                c = glm::mix(p.body, p.edge, .65f + .18f * line + .17f * vein);
                if (kind == Genie) {
                    // The twelve facets meet at a single, darker table.
                    const float facet = std::floor(12 * u);
                    const float light = .26f + .27f * std::sin(3.7f * facet) + .39f * std::cos(1.41f * facet);
                    const float cut = ease(.25f, .42f, v) * ease(.72f, .62f, v);
                    c = glm::mix(.63f * p.shadow, p.edge, .26f + cut * light + .1f * curl * (1 - v));
                }
                break;
            case Light:
                c = p.edge * (1.16f - .25f * ends);
                if (kind == Genie) {
                    const float vane = std::abs(std::cos(a));
                    const float barb = std::sin(33 * b - 12 * vane);
                    c = glm::mix(p.body * .85f, p.edge, .12f + .48f * v + .09f * barb + .08f * grain);
                    c = glm::mix(c, Vec3(236, 219, 167), .91f * ease(.11f, .02f, vane));
                }
                break;
            case Eye:
                c = glm::mix(p.edge, Vec3(246, 254, 241), .6f);
                break;
            case Deep:
                c = p.shadow * (.33f + .16f * curl + .06f * grain);
                break;
            case Ivory:
                c = Vec3(222, 207, 158) * (.84f + .12f * curl + .07f * grain - .21f * ends);
                if (kind == Genie)
                    c = glm::mix(Vec3(176, 188, 186), p.shadow, .52f * ends + .18f * v);
                break;
            case Cloth:
                c = glm::mix(p.shadow, p.body, .42f + .11f * curl + .21f * grain + .08f * std::sin(b * 41));
                if (kind == Genie) {
                    const float weave = std::sin(39 * b + .7f * curl) + .44f * std::sin(49 * a + .1f * line);
                    c = glm::mix(Vec3(40, 41, 80), p.shadow, .38f) *
                        (1.37f + .16f * curl + .2f * grain + .09f * weave - .25f * ends);
                }
                break;
            case Hair:
                c = Vec3(32, 21, 25) * (.86f + .40f * std::sin(a * 37 + 2 * curl) + .12f * grain);
                break;
            case Skin:
                c = p.body * (.95f + .075f * curl + .055f * grain - .23f * ends);
                if (kind == Genie)
                    c = p.body * (.97f + .043f * curl + .035f * vein + .10f * grain - .045f * ends);
                break;
            }
            if (kind == Earth ||
                (kind == Genie && dye != Flow && dye != Fringe && dye != Streak && dye != Crest))
                alpha = 255;
            image.at(x, y) = {byte(c.x), byte(c.y), byte(c.z), byte(alpha)};
        }
    }
    return image;
}

Vec3 radial(float a, float r, float z) {
    return {std::cos(a) * r, std::sin(a) * r, z};
}

struct Mesh : Sculpt {
    Element kind;
    int rank;
    explicit Mesh(Actor& model)
        : Sculpt{model, {}}, kind(static_cast<Element>(model.rig.variant / 3)), rank(model.rig.variant % 3) {
        const bool wet = kind == Water || kind == Ooze;
        finish.fill({wet ? .22f : .52f, 0});
        finish[Gold] = finish[Rim] = {.32f, .78f};
        finish[Scale] = finish[Rock] = {.86f, 0};
        finish[Cloth] = {.78f, 0};
        finish[Crystal] = finish[Eye] = {.18f, .04f};
        if (kind == Genie) {
            finish[Skin] = finish[kComplexion] = {.61f, 0};
            finish[kIris] = {.24f, 0};
            finish[Hair] = {.66f, 0};
            finish[Flow] = finish[Fringe] = finish[Streak] = {.93f, 0};
        }
    }

    // Split the normals at cleaved faces. Share rim positions so that even
    // the clipped corners stay watertight under a turning light.
    void block(Joint joint, Dye dye, Vec3 c, Vec3 r, float tilt = 0) {
        auto& m = actor.surface;
        const int seed = static_cast<int>(m.positions.size());
        const float twist = noise(seed, 7) * .67f;
        const auto knot = [&](int side, int row) {
            const int k = side % 8;
            const float a = k * turn / 8 + twist + .21f * (noise(seed, k) - .5f);
            const bool pole = row == 0 || row == 4;
            const float radius = pole ? 0 : row == 2 ? 1.05f : .82f;
            const float z = (row - 2) * .48f + (row == 1 ? -.17f : row == 3 ? .17f : 0.f);
            Vec3 p = r * radial(a, radius * (.86f + .20f * noise(seed + k, row)),
                                z + (pole ? 0 : .11f * (noise(k, seed + row) - .5f)));
            return c + Vec3(p.x, p.y * std::cos(tilt) - p.z * std::sin(tilt),
                            p.z * std::cos(tilt) + p.y * std::sin(tilt));
        };
        for (int j = 0; j < 4; ++j) {
            for (int i = 0; i < 8; ++i) {
                const auto start = static_cast<u32>(m.positions.size());
                const std::array<Vec3, 4> face{knot(i, j), knot(i + 1, j), knot(i + 1, j + 1),
                                               knot(i, j + 1)};
                const Vec3 n = unit(glm::cross(face[2] - face[0], face[3] - face[1]), Vec3(0, 0, 1));
                for (int k = 0; k < 4; ++k) {
                    if ((j == 0 && k == 1) || (j == 3 && k == 3))
                        continue;
                    m.positions.push_back(face[k] * (actor.rig.height / 1000));
                    m.normals.push_back(unit(n + .21f * unit(face[k] - c, n), n));
                    const Vec2 uv(i + (k == 1 || k == 2), j + (k > 1));
                    m.uvs.push_back((Vec2(dye % 4, dye / 4) + Vec2(.034f) + uv * Vec2(.1165f, .233f)) * .25f);
                    actor.skin.push_back({joint, joint, 0, finish[dye].x, finish[dye].y});
                }
                m.indices.insert(m.indices.end(), {start, start + 1, start + 2});
                if (j != 0 && j != 3)
                    m.indices.insert(m.indices.end(), {start, start + 2, start + 3});
            }
        }
    }

    void ring(Joint joint, Dye dye, Vec3 c, Vec3 r, float width, float tilt = 0) {
        surface(joint, dye, 32, 8, [&](float u, float v, int) {
            const float a = u * turn, b = v * turn;
            Vec3 p = radial(a, width * std::cos(b), width * std::sin(b)) +
                     Vec3(r.x * std::cos(a), r.y * std::sin(a), r.z * std::cos(a));
            return Vertex{c + Vec3(p.x, p.y * std::cos(tilt) - p.z * std::sin(tilt),
                                   p.z * std::cos(tilt) + p.y * std::sin(tilt))};
        });
    }
};

struct Side {
    float s;
    Joint arm, elbow, palm, hip, knee, foot, flank;
};
constexpr std::array<Side, 2> sides{
    {{1, LeftArm, LeftElbow, LeftHand, LeftHip, LeftKnee, LeftFoot, LeftWing},
     {-1, RightArm, RightElbow, RightHand, RightHip, RightKnee, RightFoot, RightWing}}};

// With a smoke tail the three leg slots on each side are free. Drive the
// grasp with them, keeping the palette shared with the other elementals.
struct Grasp {
    Joint leading, outer, thumb;
};

Grasp grasp(const Side& b) {
    return {b.hip, b.knee, b.foot};
}

void joints(Rig& rig, Element kind) {
    auto& p = rig.pivots;
    const bool stone = kind == Earth;
    p[Pelvis] = {0, 0, 420};
    p[Spine] = {0, 0, 493};
    p[Neck] = {16, 0, 743};
    p[Head] = {58, 0, 812};
    p[Tail] = {0, 0, 370};
    p[Tip] = {0, 0, 155};
    for (const auto& b : sides) {
        const float s = b.s;
        p[b.arm] = {0, s * (stone ? 207 : 154), 710};
        p[b.elbow] = {stone ? 15.f : 30.f, s * (stone ? 276 : 246), stone ? 516.f : 556.f};
        p[b.palm] = {stone ? 108.f : 156.f, s * (stone ? 308 : 274), stone ? 375.f : 521.f};
        p[b.hip] = {0, s * 105, 428};
        p[b.knee] = {26, s * 112, 248};
        // The two rotating jets orbit the common funnel axis.
        p[b.foot] = {0, kind == Air || kind == Fire ? 0.f : s * 119, 76};
        p[b.flank] = {0, s * 106, 646};
        if (kind == Genie) {
            p[b.arm] = {0, 156 * s, 705};
            p[b.flank] = {113, -3, 931};
            p[b.elbow] = {2, 208 * s, 540};
            p[b.palm] = {134, 227 * s, 478};
            const auto grip = grasp(b);
            p[grip.leading] = p[b.palm] + Vec3(53, -16 * s, -12);
            p[grip.outer] = p[b.palm] + Vec3(51, 16 * s, -12);
            p[grip.thumb] = p[b.palm] + Vec3(26, -28 * s, -15);
        }
    }
    if (stone)
        rig.stride = rig.height * .44f;
    if (kind == Water) {
        p[Spine] = {-132, 0, 342};
        p[Neck] = {-132, 0, 619};
        p[Head] = {52, 0, 776};
        p[Tip] = {73, 0, 735};
    } else if (kind == Ooze) {
        p[Spine] = {-25, 0, 152};
        p[Head] = {94, 0, 268};
    }
    for (auto& v : p)
        v *= rig.height / 1000;
}

// Separate plates overlap at the shoulder and knee. The glowing seams underneath
// remain visible as the massive blocks roll past one another.
void crag(Mesh& m) {
    const float w = m.rank * 11.f;
    m.block(Pelvis, Scale, {0, 0, 440}, {106, 164, 99});
    m.block(Spine, Rock, {0, 0, 567}, {123, 168, 131});
    m.block(Spine, Scale, {-17, 0, 703}, {149, 247, 147});
    m.block(Neck, Rock, {4, 0, 792}, {116, 137, 81});
    m.block(Head, Rock, {85, 0, 849}, {99, 101, 102});
    m.block(Head, Deep, {166, 0, 841}, {21, 84, 36});
    m.block(Head, Deep, {160, 0, 784}, {17, 72, 27});
    m.block(Head, Rock, {177, 0, 827}, {24, 25, 37});
    m.block(Head, Rock, {141, 0, 765}, {47, 70, 25});
    m.block(Spine, Crystal, {127, 0, 665}, {33, 48, 82});
    for (const auto& b : sides) {
        const float s = b.s;
        m.block(Head, Rock, {149, s * 49, 878}, {57, 59, 37}, s * .28f);
        m.block(Head, Scale, {150, s * 61, 807}, {43, 48, 28}, -s * .33f);
        m.tube(Head, Light, {{189, s * 13, 837, 1}, {191, s * 36, 841, 7}, {187, s * 70, 854, 1}}, 8);
        for (int i = 0; i < 3; ++i)
            m.block(Head, Scale, {178.f - i * 7, s * (11 + i * 20), 757.f + i * 6}, {20, 11, 27.f - i * 4},
                    s * .17f);
        m.block(Spine, Rock, {92, s * 105, 706}, {88, 123 + w, 85}, s * .23f);
        m.block(Spine, Scale, {42, s * 156, 640}, {71, 70, 47}, s * .33f);
        for (int i = 0; i < 3; ++i)
            m.block(Spine, i == 1 ? Scale : Rock, {114.f - i * 7, s * 55, 607.f - i * 46}, {32, 60, 26},
                    s * .12f);
        const Vec3 shoulder = m.pivot(b.arm), elbow = m.pivot(b.elbow), palm = m.pivot(b.palm);
        // Thin mineral seams cross the moving joints between rigid slabs.
        m.tube(Spine, Crystal,
               {{103, s * 98, 721, 6},
                {143, s * 133, 741, 13},
                {142, s * 164, 716, 10},
                {116, s * 187, 727, 8},
                {78, s * 214, 713, 2}},
               7, 1, b.arm);
        m.tube(b.arm, Crystal,
               {{74, s * 231, 579, 3},
                {93, s * 259, 566, 9},
                {88, s * 273, 527, 12},
                {113, s * 258, 491, 8},
                {115, s * 293, 460, 2}},
               7, 1, b.elbow);
        m.block(b.arm, Scale, shoulder + Vec3(0, s * 37, 10), {138, 113 + w, 120 + w}, s * .42f);
        m.block(b.arm, Rock, shoulder + Vec3(15, s * 50, 65), {122, 111 + w, 75}, s * .4f);
        m.block(b.arm, Rock, (shoulder + elbow) * .5f, {86, 88, 122}, s * .42f);
        m.block(b.elbow, Scale, elbow, {75, 82, 80});
        m.block(b.elbow, Rock, (elbow + palm) * .5f, {106 + w, 94 + w, 119}, s * .21f);
        m.block(b.elbow, Scale, elbow + Vec3(44, s * 72, -45), {74, 44, 92}, s * .49f);
        m.block(b.palm, Scale, palm, {94, 80, 85});
        for (int i = 0; i < 4; ++i) {
            const float f = i - 1.5f;
            m.block(b.palm, Rock, palm + Vec3(65, 41 * f, -21 - 6 * std::abs(f)), {40, 22, 47}, s * .15f);
            m.block(b.palm, Rock, palm + Vec3(40, 40 * f, -58 - 6 * std::abs(f)), {48, 21, 23});
        }
        m.block(b.palm, Rock, palm + Vec3(33, -s * 78, 9), {31, 37, 58}, -s * .51f);
        const auto hip = m.pivot(b.hip), knee = m.pivot(b.knee), foot = m.pivot(b.foot);
        m.block(b.hip, Rock, (hip + knee) * .5f, {94, 85, 119}, s * .08f);
        m.block(b.knee, Scale, knee, {82, 80, 78});
        m.block(b.knee, Rock, knee + Vec3(69, 0, 0), {49, 61, 65});
        m.block(b.knee, Rock, (knee + foot) * .5f, {84, 81, 112}, -s * .06f);
        m.block(b.foot, Scale, foot, {89, 82, 74});
        m.loft(b.foot, Rock,
               {{0, 106, 91, 35}, {18, 115, 92, 35}, {60, 104, 89, 28}, {101, 75, 70, 4}, {108, 48, 48, 0}},
               10, {0, s * 119, 0});
        for (int i = -1; i <= 1; ++i)
            m.block(b.foot, Scale, {121.f - 11 * std::abs(i), s * 119 + i * 54, 33}, {43, 27, 31});
        for (int i = 0; i < 2 + m.rank * 2; ++i) {
            const auto p = shoulder + Vec3(-82 + i * 29, s * (38 + i * 12), 91.f - i * 6);
            const auto q =
                p + Vec3(-32 - 55 * noise(i, 3), s * (27 + 74 * noise(i, 8)), 65 + w * 2 + 83 * noise(i, 14));
            const float size = 17 + 13 * noise(i, 9);
            m.tube(b.arm, m.rank ? Crystal : Scale, {{p, 31}, {glm::mix(p, q, .61f), size}, {q, .9f}}, 6);
        }
        for (int i = 0; i < m.rank + 1; ++i) {
            const auto p = Vec3(55 - i * 32, s * (23 + i * 23), 905 - i * 21);
            m.tube(Head, Scale,
                   {{p, 31}, {p + Vec3(-43, s * 12, 18 + w), 26}, {p + Vec3(-104, s * 21, 42 + w * 2), 1}},
                   7);
        }
        for (int i = 0; i < 8; ++i) {
            const auto j = i < 3 ? b.knee : i < 6 ? b.elbow : b.arm;
            m.block(j, i % 3 ? Scale : Crystal,
                    m.pivot(j) + Vec3(52 - 99 * noise(i, 42),
                                      s * (i < 3   ? 72
                                           : i < 6 ? 88
                                                   : 148),
                                      82 * noise(i, 82) - 52),
                    {21, 13, 19});
        }
    }
}

// An arc with a changing elliptical cross-section. Its moving tip trails a
// neighbour on a different joint, while both bases stay in the same palm.
void plume(Mesh& m, Joint base, Joint tip, Dye dye, Vec3 start, Vec3 end, float width, float phase,
           float arc) {
    std::array<Vec4, 16> path;
    for (unsigned i = 0; i < path.size(); ++i) {
        const float t = float(i) / (path.size() - 1);
        const float bend = std::sin(pi * t);
        const auto p =
            glm::mix(start, end, t) + bend * Vec3(arc + width * .56f * std::sin(phase + 6 * t),
                                                  width * .74f * std::cos(phase + 7 * t), width * .31f);
        path[i] = {p, width * (.025f + (1 - t) * (.55f + .57f * std::sin(4 * t)))};
    }
    m.path(base, dye, path, 8, .58f, tip);
}

// Interleaved jets of vapour have independent angular velocities.
void vortex(Mesh& m) {
    const int count = 11 + m.rank * 2;
    for (int j = 0; j < count; ++j) {
        const float seed = turn * j / count;
        const float offset = noise(j, 11);
        const Joint joint = j % 3 == 0 ? LeftFoot : j % 3 == 1 ? RightFoot : Tail;
        const float height = 472 + 249 * offset;
        std::array<Vec4, 39> jet;
        for (unsigned k = 0; k < jet.size(); ++k) {
            const float t = float(k) / (jet.size() - 1);
            const float spin = seed + 10 * t;
            const float r = (9 + 222 * t * t) * (1 + .22f * std::sin(7 * t + seed));
            const float width =
                25 * (1 + .46f * std::sin(seed + 4 * t)) * (.11f + ease(0, .33f, t) * ease(1, .74f, t));
            Vec3 p = radial(spin, r, 41.f + height * t);
            p.z += offset * 32 * (1 - t);
            jet[k] = {p, width};
        }
        m.path(joint, j % 4 == 0 ? Fringe : j % 3 ? Flow : Streak, jet, 9, .57f);
    }
    for (int i = 0; i < 40; ++i) {
        const float t = noise(i, 12);
        const auto p = radial(i * 2.4f, 57 + 231 * t, 106 + 617 * t);
        const float size = 4 + 14 * noise(i, 5);
        m.block(i % 2 ? LeftFoot : RightFoot, i % 3 ? Scale : Crest, p,
                {size * .76f, size * .93f, size * .5f}, t * 2);
    }
}

void blaze(Mesh& m) {
    m.surface(Pelvis, Flow, 42, 24, [&](float u, float v, int) {
        const float a = u * turn;
        const float radius = (12 + 110 * std::sin(pi * v) + 68 * v) *
                             (1 + .11f * std::sin(5 * a - 8 * v) + .071f * std::cos(7 * a + 8 * v));
        return Vertex{radial(a, radius, 43 + 613 * v), ease(.3f, 1, v), Pelvis, Spine};
    });
    for (int i = 0; i < 27; ++i) {
        const float seed = turn * i / 27;
        const auto base = radial(seed, 57 + 61 * std::sin(i * 13.f), 65 + 174 * noise(i, 13));
        const auto end = radial(seed + .54f, 157 + 110 * noise(i, 9), 391 + 275 * noise(i, 7));
        plume(m, Pelvis, i % 2 ? LeftKnee : RightKnee,
              i % 4 == 0 ? Crest
              : i % 3    ? Flow
                         : Fringe,
              base, end, 26 + 54 * noise(i, 97), seed, 47 * std::cos(seed));
    }
    for (int i = 0; i < 45; ++i) {
        const float t = noise(i, 11);
        const auto p = radial(i * 2.4f, 177 + 118 * t, 120 + 817 * noise(i, 7));
        m.oval(i % 2 ? LeftFoot : RightFoot, i % 3 == 0 ? Light : Streak, p,
               {3 + 4 * t, 3 + 3 * t, 8 + 10 * t}, 6);
    }
}

void tempest(Mesh& m) {
    const bool fire = m.kind == Fire;
    if (fire)
        blaze(m);
    else
        vortex(m);
    m.loft(Spine, Flow,
           {{393, 47, 61, 0},
            {484, 89, 107, 0},
            {608, 128, 130, 12},
            {684, 145, 205, 0},
            {726, 111, 214, -12},
            {778, 76, 141, -8},
            {801, 53, 65, 16}},
           36);
    m.oval(Neck, Flow, {22, 0, 775}, {88, 85, 99}, 18);
    m.loft(Head, fire ? Rock : Deep,
           {{731, 19, 21, 105},
            {773, 68, 48, 76},
            {820, 91, 77, 48},
            {872, 78, 73, 25},
            {898, 44, 58, 0},
            {906, 2, 2, -14}},
           24);
    m.tube(Head, fire ? Scale : Flow,
           {{144, 0, 830, 1}, {141, 0, 848, 11}, {130, 0, 864, 14}, {96, 0, 893, 6}, {49, 0, 919, .5f}}, 11,
           .7f);
    for (int i = -4; i <= 4; ++i) {
        const float w = std::abs(i) * .25f;
        plume(m, Head, i < 0 ? RightWing : LeftWing, i % 2 ? Flow : Crest, {24, i * 14, 838},
              {-114 - 119 * w, i * 39, 998 - w * (135 - 21 * m.rank) + 21 * noise(i, 5)}, 48 - w * 8,
              i * 1.5f, 42);
    }
    for (const auto& b : sides) {
        const float s = b.s;
        m.tube(Head, fire ? Scale : Flow,
               {{138, -s * 5, 854, 8},
                {139, s * 16, 857, 14},
                {125, s * 56, 871, 25},
                {64, s * 92, 881, 27},
                {-91, s * 114, 945, 1}},
               12);
        m.tube(Head, Light,
               {{139, s * 9, 833, 1}, {138, s * 30, 836, 9}, {121, s * 54, 849, 6}, {96, s * 77, 861, 1}},
               10);
        m.tube(Head, fire ? Scale : Flow,
               {{132, s * 10, 760, 8},
                {118, s * 49, 790, 17},
                {95, s * 67, 815, 16},
                {17, s * 85, 835, 13},
                {-78, s * 125, 848, 1}},
               9);
        m.tube(Head, fire ? Light : Crest, {{146, 0, 804, 1}, {144, s * 17, 799, 2}, {128, s * 37, 794, .5f}},
               7);
        for (int i = 0; i < 3; ++i)
            m.tube(Spine, fire ? Rock : Crest,
                   {{133.f - i * 6, 0, 667.f - i * 53, 4},
                    {133.f - i * 6, s * 86, 697.f - i * 47, 29},
                    {66, s * (165 - i * 14), 713.f - i * 39, 25},
                    {-21, s * (209 - i * 10), 769.f - i * 37, 3}},
                   8, .51f);
        const auto shoulder = m.pivot(b.arm), elbow = m.pivot(b.elbow), palm = m.pivot(b.palm);
        m.oval(b.arm, Flow, shoulder, {91, 105, 84}, 18);
        m.tube(b.arm, Flow, {{shoulder, 87}, {glm::mix(shoulder, elbow, .56f), 64}, {elbow, 45}}, 15, 1,
               b.elbow);
        m.tube(b.elbow, Flow, {{elbow, 51}, {glm::mix(elbow, palm, .46f), 59}, {palm, 43}}, 15, 1, b.palm);
        m.oval(b.palm, fire ? Scale : Flow, palm, {71, 54, 45}, 14);
        for (int i = 0; i < 5; ++i) {
            const float a = static_cast<float>(i - 2);
            const Vec3 origin = palm + Vec3(26, s * a * 19, 14);
            const Vec3 reach = origin + Vec3(83 - a * a * 8, s * a * 15, -91 + 3 * a * a);
            m.tube(b.palm, fire ? Rock : Crest,
                   {{origin, 16},
                    {origin + Vec3(52, s * a * 9, 0), 14},
                    {reach + Vec3(14, 0, 43), 10},
                    {reach, 1}},
                   8);
        }
        for (int i = 0; i < 5 + m.rank * 2; ++i) {
            const float w = i * .14f;
            const Vec3 tip = fire ? Vec3(-91 - w * 129, s * (178 + 97 * w + m.rank * 26),
                                         989 - i * 17 - 120 * noise(i, 11))
                                  : Vec3(-222 - w * 199, s * (198 + 164 * w + m.rank * 43),
                                         822 - i * 51 + 80 * noise(i, 11));
            plume(m, b.arm, b.flank,
                  i % 3 == 1   ? Fringe
                  : i % 3 == 2 ? Flow
                               : Crest,
                  shoulder + Vec3(-i * 8, s * (21 + i * 5), 16 - i * 15), tip, 47 - 11 * w, i * 2.f, 30);
        }
        for (int i = 0; i < 5; ++i) {
            const Vec3 o = glm::mix(elbow, palm, i * .19f) + Vec3(0, 39 * s, 6);
            plume(m, b.elbow, b.arm, i % 2 ? Fringe : Crest, o,
                  o + Vec3(-111, s * (38 + 28 * noise(i, 2)), 126 + 55 * noise(i, 1)), 23, 14.f * i, 33);
        }
    }
}

// The wave folds over a deep hollow. Sample the inside and the outside of
// the curl with the same changing normal, including the foam on the crest.
Vec3 breaker(float a, float t) {
    const float theta = .08f + 2.89f * t;
    const float bubble = std::sin(a * 7 + 11 * t) + .45f * std::cos(13 * a - 4 * t);
    const float r = (89 + 103 * sq(1 - t)) * (1 + .067f * bubble);
    const float x = 51 - 274 * std::sin(theta);
    const float z = 429 - 354 * std::cos(theta);
    const float w = 103 + 145 * sq(1 - t) + 78 * ease(.55f, .83f, t);
    return {x + std::cos(a) * r * std::sin(theta), w * std::sin(a) * (1 + .046f * bubble),
            z - std::cos(a) * r * std::cos(theta) * (.20f + .80f * ease(0, .37f, t))};
}
void tide(Mesh& m) {
    m.loft(Pelvis, Flow,
           {{0, 287, 293, 27},
            {14, 311, 300, 24},
            {48, 271, 277, 13},
            {85, 204, 202, -53},
            {105, 72, 103, -123},
            {112, 2, 2, -118}},
           48);
    m.surface(Pelvis, Flow, 64, 38, [&](float u, float t, int) {
        const Vec3 p = breaker(turn * u, t);
        if (t < .43f)
            return Vertex{p, ease(.09f, .43f, t), Pelvis, Spine};
        if (t < .8f)
            return Vertex{p, ease(.43f, .80f, t), Spine, Neck};
        return Vertex{p, ease(.80f, 1, t), Neck, Head};
    });
    for (int j = 0; j < 11; ++j) {
        const float a = (j + 1) * turn / 12;
        m.surface(Pelvis, j % 3 ? Fringe : Crest, 8, 29, [&](float u, float t, int) {
            const float v = t * .87f + .11f;
            const Vec3 p = breaker(a + .08f * std::sin(6 * t + j), v);
            const auto n = unit(p - breaker(a + pi + .08f * std::sin(6 * t + j), v), {0, 0, 1});
            const auto y = unit(glm::cross(n, Vec3(1, 0, -.25f)), {0, 1, 0});
            const auto q =
                p + (1 + 13 * std::sin(pi * t)) * (n * std::cos(u * turn) + y * std::sin(u * turn));
            if (v < .43f)
                return Vertex{q, ease(.09f, .43f, v), Pelvis, Spine};
            if (v < .80f)
                return Vertex{q, ease(.43f, .8f, v), Spine, Neck};
            return Vertex{q, ease(.80f, 1, v), Neck, Head};
        });
    }
    for (int i = 0; i < 23; ++i) {
        const float a = turn * i / 23;
        const auto p = radial(a, 261, 16);
        const auto q = radial(a + .32f, 325 + 83 * noise(i, 3), 42 + 91 * noise(i, 4));
        m.tube(Pelvis, i % 3 ? Fringe : Crest,
               {{p, 15}, {glm::mix(p, q, .47f) + Vec3(0, 0, 26), 23}, {q, .7f}}, 8, .72f,
               i % 2 ? LeftFoot : RightFoot);
        m.oval(Pelvis, i % 2 ? Flow : Crest, p + Vec3(0, 0, 27), {56, 49, 23 + 19 * noise(8, i)}, 9);
    }
    m.oval(Head, Flow, {82, 0, 777}, {131, 119, 102}, 28);
    m.oval(Head, Deep, {191, 0, 723}, {89, 83, 51}, 23);
    m.oval(Head, Flow, {207, 0, 785}, {100, 90, 56}, 23);
    m.tube(Tip, Flow,
           {{63, 0, 712, 60}, {127, 0, 678, 82}, {229, 0, 676, 74}, {271, 0, 690, 46}, {281, 0, 693, 3}}, 22,
           .34f);
    for (int j = -3; j <= 3; ++j) {
        plume(m, Head, j < 0 ? RightWing : LeftWing, j % 2 ? Crest : Flow, {43, j * 21, 831},
              {-93 - 41 * noise(j, 1), j * 62, 989.f - std::abs(j) * 19 + 13 * m.rank}, 48, j * 2.f, 19);
    }
    for (const auto& b : sides) {
        const float s = b.s;
        m.oval(Head, Deep, {148, 78 * s, 814}, {46, 35, 26}, 16);
        m.oval(Head, Eye, {174, 97 * s, 816}, {21, 23, 15}, 14);
        m.oval(Head, Deep, {189, 114 * s, 815}, {6, 5, 12}, 10);
        m.tube(
            Head, Flow,
            {{219, 57 * s, 807, 21}, {174, 80 * s, 844, 29}, {96, s * 100, 864, 34}, {-24, s * 155, 904, 4}},
            12);
        m.oval(Head, Deep, {275, s * 47, 806}, {15, 15, 8}, 12);
        for (int i = 0; i < 7; ++i) {
            const float a = i * .24f;
            const float x = 185 + 94 * std::cos(a), y = s * 76 * std::sin(a);
            const float length = i % 3 ? 25.f : 52.f;
            m.tube(Head, Crest, {{x, y, 764, 10}, {x - 2, y, 743, 8}, {x - 12, y, 754 - length, 1}}, 8);
            m.tube(Tip, Crystal,
                   {{x - 18, y, 681, 10}, {x - 14, y, 697, 8}, {x - 22, y, 708 + length * .24f, .9f}}, 8);
        }
        m.tube(Head, Crest,
               {{268, s * 67, 779, 10},
                {283, s * 101, 769, 8},
                {298, s * 194, 726, 7},
                {277, s * 237, 639, 6},
                {252, s * 228, 539, 5},
                {234, s * 176, 497, 2},
                {224, s * 157, 529, 1}},
               8, 1, b.palm);
        for (int j = 0; j < 4 + m.rank; ++j) {
            Vec3 base = {104 - j * 23, s * 98, 805 - j * 21};
            const auto tip = base + Vec3(-94 - 43 * noise(j, 5), s * (111 + 32 * m.rank), 97 - j * 35);
            plume(m, Head, b.flank, j % 2 ? Crest : Flow, base, tip, 36, 1.3f * j, 24);
        }
        m.tube(Spine, Flow,
               {{-189, s * 115, 458, 88},
                {-98, s * 181, 488, 87},
                {19, s * 230, 492, 59},
                {136, s * 242, 548, 43},
                {187, s * 225, 641, 1}},
               14, .72f, b.arm);
        for (int i = 0; i < 31; ++i) {
            const float d = noise(i, 37);
            const Vec3 p = {-173 + 376 * noise(i, 1), s * (124 + 139 * d), 806 + 115 * noise(i, 2)};
            const float w = 2 + 11 * noise(i, 4);
            m.oval(i % 2 ? b.flank : b.elbow, i % 3 ? Crest : Streak, p, {w, w, 1.24f * w}, 7);
        }
    }
}

// Eight overlapping lobes keep their weight on the floor while a contraction
// travels around the mantle. Their tips reach further than the central maw.
constexpr std::array<Joint, 8> lobes{RightHand, LeftHand,  LeftElbow, LeftArm,
                                     LeftWing,  RightWing, RightArm,  RightElbow};
void sludge(Mesh& m) {
    const float w = m.rank * 21.f;
    m.surface(Pelvis, Flow, 72, 26, [&](float u, float v, int) {
        const float a = u * turn;
        const float swell = .092f * std::sin(a * 5 + v * 4) + .039f * std::cos(8 * a - 3 * v);
        const float t = v * pi * .5f;
        const float r = (1 + swell) * std::cos(t * .997f) * (.79f + .29f * std::exp(-7 * v));
        const float throat = 173 * ease(.76f, 1, std::cos(a)) * ease(.18f, .44f, v) * ease(.83f, .53f, v);
        const Vec3 p = {-59 + 172 * v + r * 699 * std::cos(a) - throat, 493 * r * std::sin(a),
                        (387 + w + swell * 241 * (1 - v)) * std::sin(t)};
        const float lane = u * 8;
        const int i = static_cast<int>(lane);
        if (v < .31f)
            return Vertex{p, lane - i, lobes[i % 8], lobes[(i + 1) % 8]};
        return Vertex{p, ease(.33f, .83f, v), Spine, Head};
    });
    for (int j = 0; j < 8; ++j) {
        const float a = turn * j / 8;
        const float d = std::cos(a);
        const Vec3 dir = radial(a, 1, 0) * Vec3(1.24f, 1, 1);
        const Vec3 p = dir * (407 + 51 * noise(j, 1));
        m.surface(Pelvis, j % 3 ? Flow : Fringe, 16, 13, [&](float u, float t, int) {
            const float width = (91 + 29 * std::sin(turn * t)) * ease(1.02f, .73f, t);
            const float height = width * (.87f - .37f * t);
            const Vec3 q = p * (.52f + .94f * t) + radial(a + pi * .5f, width * std::cos(turn * u),
                                                          2 + height * (1 + std::sin(turn * u)));
            return Vertex{q, ease(.14f, .72f, t), Pelvis, lobes[j]};
        });
        for (int k = 0; k < 9; ++k) {
            const float t = noise(j, k);
            const float h = 56 + 154 * t;
            const auto q = radial(a + .7f * noise(k, j + 6), 457 - 91 * t, h) * Vec3(1.29f, .95f, 1);
            const float r = 7 + 28 * noise(j + 6, k);
            m.oval(lobes[j], k % 3 ? Fringe : Crest, q, {r, r, r * .84f}, 9);
        }
        if (d > .44f && j != 0) {
            const Vec3 q = p * .77f + Vec3(0, 0, 189);
            m.tube(Spine, Flow,
                   {{q, 73},
                    {q + Vec3(36, 0, 50), 53},
                    {q + Vec3(14, 0, 110), 36},
                    {q + Vec3(42, 0, 166), 27},
                    {q + Vec3(94, 0, 154), 6}},
                   12, 1, lobes[j]);
        }
    }
    const auto mouth = [&](float a, float r) {
        return Vec3(405 - 83 * r * std::sin(a), 174 * r * std::cos(a), 263 + w * .58f + 81 * r * std::sin(a));
    };
    m.oval(Head, Deep, {346, 0, 262 + w * .58f}, {124, 184, 94}, 28);
    m.surface(Head, Scale, 56, 12, [&](float u, float v, int) {
        const float t = turn * v, a = turn * u;
        return Vertex{mouth(a, 1 + .29f * std::cos(t)) + Vec3(63 + 44 * std::sin(t), 0, 8 * std::sin(a * 7))};
    });
    for (int i = 0; i < 24; ++i) {
        const float a = i * turn / 24;
        m.tube(Head, Crystal,
               {{mouth(a, .94f) + Vec3(72, 0, 0), 14},
                {mouth(a, .72f) + Vec3(93, 0, 0), 10},
                {mouth(a, .31f + .27f * noise(i, 17)) + Vec3(96, 0, 0), .7f}},
               8);
    }
    for (int j = 0; j < 3 + m.rank; ++j) {
        const float f = j - (2 + m.rank) * .5f;
        const Vec3 origin = {209 - 24 * std::abs(f), f * 89, 307 + w};
        const auto end = origin + Vec3(85 - 20 * std::abs(f), f * 12, 71 + 62 * noise(j + 4, m.rank));
        const auto joint = j % 2 ? LeftHip : RightHip;
        m.tube(Head, Flow, {{origin, 79}, {glm::mix(origin, end, .5f) + Vec3(-32, 0, 0), 66}, {end, 46}}, 15,
               1, joint);
        m.oval(joint, Flow, end, {47, 56, 50}, 16);
        m.oval(joint, Deep, end + Vec3(34, 0, 0), {29, 38, 27}, 14);
        m.oval(joint, Crystal, end + Vec3(55, 0, 0), {16, 28, 13}, 14);
        m.oval(joint, Deep, end + Vec3(70, 0, 0), {4, 5, 12}, 12);
        m.oval(joint, Eye, end + Vec3(71, -6, 7), {2, 3, 3}, 8);
    }
    for (int i = 0; i < 40; ++i) {
        const float t = noise(i, 5), a = turn * noise(i, 8);
        const Vec3 p = radial(a, 416 * t, 361 + w - 174 * t * t);
        const float r = 16 + 38 * noise(i, 21);
        m.oval(Spine, i % 4 ? Flow : Fringe, p, {r, r, .83f * r}, 10);
    }
}

// The bending column fades into the underside of the sash. Bring its centre
// back inside the pelvis before the cloth widens. The curled outer wisps
// peel off at different heights, with the same skin weights as the core.
void djinnSmoke(Mesh& m) {
    const auto axis = [](float t) {
        const float bend = std::sin(turn * t);
        const float join = ease(.51f, .94f, t);
        return Vec3(glm::mix(-143 + 108 * t - 86 * bend, -17.f, join), 38 * bend * (1 - join), 65 + 370 * t);
    };
    const auto width = [](float t) {
        return (2 + 56 * ease(0, .72f, t) + 10 * std::sin(pi * t)) * (1 - .43f * ease(.76f, 1, t));
    };
    m.surface(Tip, Flow, 28, 38, [&](float u, float t, int) {
        const float a = turn * u;
        const float r = width(t) * (1 + .14f * std::sin(3 * a - 9 * t) + .09f * std::sin(5 * a + 14 * t));
        return Vertex{axis(t) + radial(a, r, 0), ease(.24f, .93f, t), Tip, Pelvis};
    });
    const int count = 7 + 2 * m.rank;
    for (int j = 0; j < count; ++j) {
        const float seed = turn * j / count;
        const float curl = noise(j, 11);
        m.surface(Tip, j % 3 == 1 ? Streak : Fringe, 9, 36, [&](float u, float v, int) {
            const float t = v + (.03f + .16f * curl) * sq(1 - v);
            const float a = seed + (4 + 5 * curl) * t;
            const float w = width(t);
            const float lift = ease(.015f, .21f, v) * ease(.99f, .63f, v);
            const float r = w * (.59f + lift * (.47f + .31f * std::sin(seed + 13 * t)));
            const float lobe = .015f + lift * (.22f + .14f * std::cos(seed + 17 * t));
            const float angle = a + lobe * 1.78f * std::sin(turn * u);
            return Vertex{axis(t) + radial(angle, r + w * lobe * std::cos(turn * u), 0), ease(.24f, .93f, t),
                          Tip, Pelvis};
        });
    }
}

// Sculpt the rib cage, abdomen and neck as one skin. Sections store depth,
// half-width and the fore/aft centre at 20-unit intervals, starting at the hip.
Vec3 djinnSection(float z) {
    constexpr std::array<Vec3, 19> sections{{
        {85, 106, 0},   {84, 109, 2},   {80, 106, 4},  {78, 103, 6},   {79, 104, 6},
        {82, 110, 6},   {86, 117, 5},   {90, 125, 3},  {93, 135, 1},   {97, 144, -1},
        {101, 153, -4}, {101, 162, -6}, {97, 168, -9}, {85, 159, -10}, {68, 123, -11},
        {53, 77, -6},   {47, 53, 3},    {47, 48, 14},  {49, 51, 24},
    }};
    const float k = std::clamp((z - 470) / 20, 0.f, float(sections.size() - 1));
    const int i = std::min(int(k), int(sections.size()) - 2);
    const auto p = sections[i], q = sections[i + 1];
    const auto in = (q - sections[std::max(0, i - 1)]) * .5f;
    const auto out = (sections[std::min(i + 2, int(sections.size()) - 1)] - p) * .5f;
    const float t = k - i;
    return glm::mix(p, q, ease(0, 1, t)) + (in * (1 - t) - out * t) * t * (1 - t);
}

float ridge(float d) {
    return sq(std::max(0.f, 1 - d * d));
}

float djinnRelief(float y, float z) {
    const float w = std::abs(y);
    // The lower edge of each pectoral fans up to the armpit. The clavicle
    // rises away from the sternal notch and turns back down at the shoulder.
    const float chest = z - 652 - .0022f * sq(w - 49);
    const float collar = z - 744 - 14 * ridge((w - 93) / 88);
    float x =
        (12 + .12f * w) * ease(-9, 12, chest) * ease(102, 40, chest) * ease(1, 35, w) * ease(157, 91, w);
    x -= 3.7f * ridge(chest / 10) * ridge((w - 62) / 78);
    x -= 4 * ridge(y / 19) * ridge((z - 711) / 65);
    x += 5 * ridge(collar / 13) * ridge((w - 70) / 79);
    x -= 3 * ridge((collar - 12) / 14) * ridge((w - 62) / 60);
    x += 4 * ridge((w - 20 - .37f * (z - 746)) / 13) * ridge((z - 780) / 52);

    // Abdominal wall broadens under the ribs. Slightly offset tendinous
    // intersections die away at the obliques, leaving the flank unbroken.
    const float gut = ease(496, 550, z) * ease(678, 631, z);
    const float line = w - 54 - .15f * (z - 574);
    x += gut * (7 * ridge((w - 29) / 53) - 3 * ridge(w / 14) - 2 * ridge(line / 13));
    const float h = z - y * .045f + .003f * sq(w - 20);
    x -= (2 * ridge((h - 562) / 10) + 3 * ridge((h - 603) / 10) + 3 * ridge((h - 642) / 12)) *
         ridge((w - 26) / 41);
    x += 6 * ridge((line - 21) / 25) * ridge((z - 568) / 84);
    x -= 4 * ridge(y / 12) * ridge((z - 548) / 9);
    return x;
}

Vec3 djinnFront(float y, float z) {
    const auto s = djinnSection(z);
    const float c = std::sqrt(std::max(0.f, 1 - sq(y / s.y)));
    return {s.z + s.x * c + djinnRelief(y, z) * ease(0, .6f, c), y, z};
}

// Each arm grows from a loop in the rib cage. Walk its four edges from
// the back (the UV seam), mirroring the direction on the right.
struct Armholes {
    static constexpr int columns = 56, width = 14, bottom = 22, offset = 8;
    static constexpr int samples = 4 * width;
    u32 first;

    u32 rim(const Side& b, int i) const {
        const int k = (samples + 5 * width / 2 + (b.s > 0 ? i : -i)) % samples;
        const int x = std::clamp(std::min(k - width, samples - k), 0, width);
        const int y = std::clamp(std::abs(k - 3 * width / 2) - width / 2, 0, width);
        const int col = columns / 2 + (b.s > 0 ? offset + x : -offset - x);
        return first + (bottom + y) * (columns + 1) + col;
    }
};

Armholes djinnTorso(Mesh& m) {
    auto& mesh = m.actor.surface;
    const Armholes holes{static_cast<u32>(mesh.positions.size())};
    const auto start = mesh.indices.size();
    m.surface(Spine, Skin, holes.columns, 45, [&](float u, float v, int) {
        const float z = 470 + 360 * v;
        const auto s = djinnSection(z);
        // More samples across the chest. The texture seam is on the spine.
        const float a = turn * (u - .5f) - .28f * std::sin(turn * (u - .5f));
        const float c = std::cos(a), y = s.y * std::sin(a), w = std::abs(y);
        float x = s.z + s.x * c;
        if (c > 0) {
            x += djinnRelief(y, z) * ease(0, .6f, c);
        } else {
            const float blade = ridge((w - 82) / 63) * ridge((z - 695) / 81);
            const float erector = ridge((w - 31) / 40) * ridge((z - 604) / 157);
            x += (5 * ridge(y / 22) - 14 * blade - 6 * erector) * ease(0, -.65f, c);
        }
        // Leave room beneath the axillary fold for the inner upper arm.
        const float tuck = 10 * ease(85, 140, w) * ridge((z - 637) / 41);
        const float shoulder = .38f * ease(84, 153, w) * ridge((z - 697) / 94);
        if (shoulder > 0 && z <= 758)
            return Vertex{{x, y - std::copysign(tuck, y), z}, shoulder, Spine, y > 0 ? LeftArm : RightArm};
        if (z < 544)
            return Vertex{{x, y, z}, ease(544, 490, z), Spine, Pelvis};
        return Vertex{{x, y, z}, ease(758, 821, z), Spine, Neck};
    });

    // Remove the covered quads in reverse order, retaining their perimeter
    // and the original chest normals across the cut.
    for (int j = holes.bottom + holes.width - 1; j >= holes.bottom; --j) {
        for (int i : {holes.columns / 2 + holes.offset, holes.columns / 2 - holes.offset - holes.width}) {
            const auto at = mesh.indices.begin() + start + 6 * (j * holes.columns + i);
            mesh.indices.erase(at, at + 6 * holes.width);
        }
    }
    return holes;
}

void djinnHand(Mesh& m, const Side& b) {
    const auto grip = grasp(b);
    const Vec3 wrist = m.pivot(b.palm);
    const float s = b.s;
    // Width grows at the knuckles while the heel of the palm stays thick.
    constexpr std::array<Vec4, 9> hand{{
        {-15, 19, 17, 5},
        {-5, 23, 19, 2},
        {5, 24, 20, -1},
        {15, 27, 20, -3},
        {26, 31, 18, -5},
        {38, 34, 15, -7},
        {46, 34, 13, -9},
        {52, 30, 11, -11},
        {55, 23, 7, -13},
    }};
    m.surface(b.palm, Skin, 24, int(hand.size()) - 1, [&](float u, float, int i) {
        const auto p = hand[i];
        const float c = std::cos(turn * u), d = std::sin(turn * u);
        const float y = p.y * c;
        const float thumb = ridge((s * y + 17) / 16) * ridge((p.x - 26) / 26);
        const float knuckles = (1 - std::cos(.39f * y)) * ridge((p.x - 45) / 12);
        const float depth = p.z + (d < 0 ? 4 * thumb : 1.3f * knuckles);
        return Vertex{wrist + Vec3(p.x - 5 * c * c, y, p.w + d * depth)};
    });
    for (int i = 0; i < 4; ++i) {
        constexpr std::array<float, 4> length{.96f, 1.04f, .98f, .78f};
        constexpr std::array<float, 4> width{8.3f, 8.6f, 8.f, 7.2f};
        const float f = i - 1.5f, r = width[i];
        const auto root = wrist + Vec3(46 - 2 * f * f, s * 16 * f, -10 - f * f);
        const auto point = [&](float x, float down, float radius) {
            return Vec4(root + Vec3(x * length[i], s * f * x * .12f, -down * (1 + .04f * i)), r * radius);
        };
        // Slight flexion at both finger joints, then a rounded, tapered pad.
        m.tube(b.palm, Skin,
               {point(-3, 0, 1.2f), point(6, 1, 1.03f), point(20, 5, .89f), point(24, 7, .94f),
                point(28, 11, .88f), point(35, 20, .79f), point(38, 24, .83f), point(42, 33, .73f),
                point(43, 37, .55f), point(43, 39, .08f)},
               10, .93f, i < 2 ? grip.leading : grip.outer);
    }
    m.tube(b.palm, Skin,
           {{wrist + Vec3(12, -9 * s, -7), 14},
            {wrist + Vec3(21, -20 * s, -11), 15},
            {wrist + Vec3(27, -29 * s, -15), 13},
            {wrist + Vec3(36, -37 * s, -23), 10},
            {wrist + Vec3(45, -40 * s, -29), 9},
            {wrist + Vec3(55, -41 * s, -34), 8},
            {wrist + Vec3(60, -40 * s, -36), 6},
            {wrist + Vec3(63, -39 * s, -36), 1}},
           12, .94f, grip.thumb);
}

void djinnArm(Mesh& m, const Side& b, const Armholes& holes) {
    const auto arm = m.pivot(b.arm), elbow = m.pivot(b.elbow), wrist = m.pivot(b.palm);
    const auto upper = glm::normalize(elbow - arm), lower = glm::normalize(wrist - elbow);
    const auto across = glm::normalize(glm::cross(upper, lower));
    // Signed distance from elbow, depth in the flexion plane, half-width.
    // The first section lies under the upper edge of the armlet.
    constexpr std::array<Vec3, 17> curve{{
        {-126, 51, 46},
        {-108, 49, 43},
        {-88, 49, 43},
        {-68, 47, 42},
        {-49, 42, 39},
        {-32, 36, 36},
        {-16, 33, 34},
        {0, 34, 34},
        {16, 36, 35},
        {32, 40, 37},
        {48, 41, 37},
        {64, 39, 36},
        {83, 35, 33},
        {103, 30, 29},
        {124, 26, 25},
        {142, 23, 23},
        {154, 20, 21},
    }};
    constexpr int shoulderRows = 8;
    auto& mesh = m.actor.surface;
    const auto first = static_cast<u32>(mesh.positions.size());
    const int rows = shoulderRows + int(curve.size()) - 1;
    m.surface(b.arm, Skin, holes.samples, rows, [&](float u, float, int row) {
        const auto r = curve[std::max(0, row - shoulderRows)];
        // Round the inside of the bend with a quadratic fillet. Its
        // derivative gives the local frame all the way around the joint.
        const float t = std::clamp((r.x + 56) / 112, 0.f, 1.f);
        const float offset = r.x > 56 ? r.x : 56 * t * t;
        const auto p = elbow + r.x * upper + offset * (lower - upper);
        const auto front = glm::normalize(glm::cross(across, glm::mix(upper, lower, t)));
        const float c = -std::cos(turn * u), d = -std::sin(turn * u);
        const float muscle =
            8 * ridge((r.x + 94) / 49) * std::max(c, 0.f) - 6 * ridge(r.x / 23) * std::max(c, 0.f);
        const float bone = 7 * ridge(r.x / 25) * std::max(-c, 0.f);
        const float inner = b.s * d;
        const float inset = (row <= shoulderRows ? 12 : row == shoulderRows + 1 ? 2 : 0) * ease(0, 1, inner);
        const auto q = p + front * ((r.y + muscle + bone) * c) + across * ((r.z - inset) * d);
        if (row < shoulderRows) {
            // Cubic sections fan from the chest into the biceps. The upper
            // fibres roll over the acromion while the lower ones turn under
            // the pectoral, leaving a shallow groove at the front.
            const auto k = holes.rim(b, int(std::round(u * holes.samples)));
            const auto start = mesh.positions[k] * (1000 / m.actor.rig.height);
            const float outer = std::max(0.f, -inner);
            const Vec3 a(57 * c - 2, b.s * (146 - 15 * inner), 699 - 41 * inner);
            const Vec3 h(69 * c, b.s * (158 - 20 * inner + 28 * outer), 698 - 35 * inner + 42 * outer);
            const float v = float(row) / shoulderRows, w = 1 - v;
            auto point = start * (w * w * w) + (a * w + h * v) * (3 * v * w) + q * (v * v * v);
            point.x -= 6 * ridge((v - .36f) / .34f) * sq(std::max(0.f, c));
            point.z += 4 * ridge((v - .58f) / .38f) * sq(outer);
            const auto skin = m.actor.skin[k];
            const float anchor = skin.second == b.arm ? skin.blend : 0.f;
            const float weight = glm::mix(anchor, 1.f, .55f * v + .45f * ease(0, 1, v));
            return Vertex{point, weight, Spine, b.arm};
        }
        if (r.x < 56)
            return Vertex{q, ease(-51, 48, r.x), b.arm, b.elbow};
        return Vertex{q, ease(112, 153, r.x), b.elbow, b.palm};
    });

    // Continue the chest pigment into the unused UV rectangle inside the
    // armhole. The change to the arm's cylindrical map sits under the cuff.
    const auto centre = (mesh.uvs[holes.rim(b, 0)] + mesh.uvs[holes.rim(b, holes.samples / 2)]) * .5f;
    for (int i = 0; i <= holes.samples; ++i) {
        const auto k = holes.rim(b, i);
        mesh.positions[first + i] = mesh.positions[k];
        m.actor.skin[first + i] = m.actor.skin[k];
        if (i != holes.samples)
            mesh.normals[k] = unit(mesh.normals[k] + mesh.normals[first + i], mesh.normals[k]);
        mesh.normals[first + i] = mesh.normals[k];
        for (int row = 0; row <= shoulderRows; ++row) {
            const auto index = first + row * (holes.samples + 1) + i;
            mesh.uvs[index] = glm::mix(mesh.uvs[k], centre, .60f * row / shoulderRows);
        }
    }

    // The turned edges close each cuff on the skin. The lower one rides
    // the forearm, so the wrist can roll inside it without tipping the rim.
    auto band = [&](Joint joint, Vec3 along, float start, float end, float a, float z, float flat) {
        const auto point = [&](float t, float radius) { return Vec4(elbow + along * t, radius); };
        m.tube(joint, Rim,
               {point(start - .2f, a - 7), point(start, a), point(start + 2, a + 1.5f),
                point(start + 5, a + 1.5f), point(start + 7, a - 1), point(end - 7, z - 1),
                point(end - 5, z + 1.5f), point(end - 2, z + 1.5f), point(end, z), point(end + .2f, z - 7)},
               28, flat);
    };
    band(b.arm, upper, -134, -111, 52, 48, 1.12f);
    band(b.elbow, lower, 81, 137, 38, 28, 1.04f);
    if (m.rank > 0) {
        // Fluted overlapping lamellae follow the shoulder rather than
        // floating as rigid spikes above the upper arm.
        for (int i = 0; i <= m.rank; ++i) {
            const float t = -222.f + 22 * i;
            const float r = i == 0 ? 41.f : i == 1 ? 59.f : 65.f;
            const float w = i == 0 ? 62.f : i == 1 ? 68.f : 66.f;
            band(b.arm, upper, t, t + 24, r, w, 1.05f);
        }
    }
    djinnHand(m, b);
}

// A turned metal setting and a smaller, cut stone. Orient the facets with
// the long axis of the mount, keeping the broad table free of an apex.
void signet(Mesh& m, Joint joint, Vec3 centre, float width, float height) {
    const auto edge = [&](float u, Vec2 profile) {
        const float a = turn * u;
        return Vertex{centre + Vec3(profile.x, width * profile.y * std::cos(a) * (1 - .18f * std::sin(a)),
                                    height * profile.y * std::sin(a))};
    };
    constexpr std::array<Vec2, 8> bezel{
        {{-9, .81f}, {-4, 1}, {-1, 1.02f}, {1, .97f}, {2, .87f}, {4, .84f}, {4.5f, .72f}, {0, .65f}}};
    m.surface(joint, Gold, 32, static_cast<int>(bezel.size()) - 1,
              [&](float u, float, int i) { return edge(u, bezel[i]); });
    constexpr std::array<Vec2, 4> stone{{{1, .735f}, {5, .739f}, {10, .48f}, {10.5f, .01f}}};
    m.surface(joint, Crystal, 12, static_cast<int>(stone.size()) - 1,
              [&](float u, float, int i) { return edge(u, stone[i]); });
}

// Cloth hugs the skull at the temples, then crosses over itself. The
// selvedge is a separate strip so it catches light on the upper fold only.
void headwrap(Mesh& m) {
    const auto fold = [](float a, float t) {
        const float front = std::cos(a), side = std::sin(a);
        const float crease = std::sin(2 * a + 2.4f * t) * .8f;
        const float dome = std::clamp((t - .51f) / .49f, 0.f, 1.f);
        const float width = (86 + 8 * std::sin(4 * t) - 4 * t + crease) * std::sqrt(1 - .9999f * sq(dome));
        const float z = 874 + 101 * t + (8 * front + 3 * side) * (1 - t);
        return Vec3(26 - 15 * t + front * width, .934f * side * width, z);
    };
    m.surface(Head, Cloth, 52, 18, [&](float u, float v, int) { return Vertex{fold(turn * u, v)}; });
    for (int layer = 0; layer < 3; ++layer) {
        const auto drape = [&](float u, float v, float lift) {
            const float a = turn * u;
            const float direction = layer == 1 ? -1.f : 1.f;
            const float incline = direction * (14 * std::sin(a) - 5 * std::sin(2 * a + .4f));
            const float k = (17.f + layer * 16 + incline) * .01f;
            const float t = std::max(0.f, k + .28f * (v - .5f));
            const float lip = 1.4f * std::sin(3 * pi * v + .33f * std::sin(a * 3));
            const float arc = (7 - layer + lip) * std::sin(pi * v);
            return Vertex{fold(a, t) + radial(a, lift + arc, std::min(0.f, k + .28f * (v - .5f)) * 100)};
        };
        m.surface(Head, Cloth, 52, 9, [&](float u, float v, int) { return drape(u, v, -.9f); });
        if (layer == 1)
            m.surface(Head, Rim, 52, 2,
                      [&](float u, float v, int) { return drape(u, .63f + .12f * v, -.2f); });
    }
    signet(m, Head, {122, -3, 917}, 19, 29);
    // Separate vanes leave a small notch at the trailing edge. The tip
    // sways with the head instead of stretching down to a shoulder.
    for (int i = -m.rank; i <= m.rank; ++i) {
        const auto tip = i < 0 ? RightWing : LeftWing;
        const auto point = [&](float v) {
            return Vec3(113 - 127 * v * v, -3 + i * (7 + 42 * v) + 64 * v * v,
                        931 + (135 + 11 * m.rank - 15 * std::abs(i)) * v - 42 * v * v);
        };
        m.surface(Head, i == 0 ? Light : Cloth, 12, 28, [&](float u, float v, int) {
            const float vane = std::sin(pi * v);
            const float a = turn * u;
            const float cut = 1 - .48f * ridge((v - .74f + .04f * std::cos(a)) / .045f) -
                              .24f * ridge((v - .58f - .04f * std::cos(a)) / .04f);
            const float width = (1 + 22 * vane * cut) * (1.05f - .51f * v);
            const float shape = -std::sin(a) * (1 + 4 * vane) - 5 * vane * sq(std::cos(a));
            const float edge = width * std::cos(a);
            return Vertex{point(v) + Vec3(shape, edge, (shape - .7f * edge) * v), ease(.24f, 1, v), Head,
                          tip};
        });
    }
}

void djinnBeard(Mesh& m, const Mask& mask) {
    // Each tapered lock follows the lower jaw to the chin. Integrate the
    // roots at the cheek instead of hanging a tuft below the mouth.
    for (int i = -17; i <= 17; ++i) {
        const float d = i / 17.f, w = std::abs(d), phase = noise(i, 12);
        const float y = 56 * d + 1.9f * (phase - .5f);
        const float z = beardLine(y) + 8 * (noise(i, 30) - .5f);
        const auto root = mask.anchor(y, z, -1);
        std::array<Vec4, 11> locks;
        for (unsigned k = 0; k < locks.size(); ++k) {
            const float t = float(k) / (locks.size() - 1);
            const float wave = std::sin(t * pi);
            const float side = y * (1 - .54f * t) + t * (5 * std::sin(7 * t + 4 * d + phase) + 4 * phase);
            const float end = 746 + 36 * w * w + 13 * phase;
            const float x = glm::mix(root.x, 98 - 46 * w * w + 8 * phase, t) + (8 - 5 * w + 5 * phase) * wave;
            const float r =
                (.5f + (2.5f + 2.1f * w) * ease(0, .22f, t) + 2.8f * wave) * (1 - .98f * ease(.46f, 1, t));
            locks[k] = {x, side, glm::mix(z, end, t), r};
        }
        m.path(Head, Hair, locks, 7, .85f, Neck);
    }
    for (float s : {-1.f, 1.f}) {
        for (int j = 0; j < 3; ++j) {
            std::array<Vec4, 15> hair;
            for (unsigned i = 0; i < hair.size(); ++i) {
                const float t = float(i) / (hair.size() - 1);
                const float y = s * (1 + (35 - 2 * j) * t);
                const float z = 823 - 2 * j + 1.6f * std::sin(2 * pi * t) - 20 * t * t;
                const auto q = mask.anchor(y, z, 1 + 3 * t);
                hair[i] = {q, .28f + (2.7f - .24f * j) * std::sin(pi * std::pow(t, .73f))};
            }
            m.path(Head, Hair, hair, 7, .7f);
        }
    }
}

void djinn(Mesh& m) {
    djinnSmoke(m);
    // Soft folds in the sash continue partway down into the vapour.
    m.surface(Pelvis, Cloth, 48, 16, [&](float u, float v, int) {
        const float a = turn * u;
        const float fold = std::sin(11 * a + 4 * v) + .57f * std::sin(17 * a - 7 * v);
        const float w = ease(0, .82f, v);
        const float x = -19 + 18 * w + std::cos(a) * (18 + 77 * w + 3 * fold);
        const float y = std::sin(a) * (31 + 85 * w + 4 * fold);
        const float z = 350 + 153 * v - (24 * std::cos(3 * a + v) + 5 * fold) * sq(1 - v);
        return Vertex{{x, y, z}};
    });
    const auto holes = djinnTorso(m);
    m.loft(Pelvis, Rim,
           {{463, 93, 119, 0},
            {466, 102, 123, 0},
            {471, 102, 124, 0},
            {474, 99, 122, 0},
            {501, 95, 121, 0},
            {504, 98, 123, 0},
            {507, 98, 123, 0},
            {510, 92, 114, 0}},
           48);
    signet(m, Pelvis, {102, 0, 486}, 31, 29);
    kDjinn.build(m, kComplexion);
    headwrap(m);
    djinnBeard(m, kDjinn);
    for (const auto& b : sides) {
        const float s = b.s;
        m.tube(Head, Skin, {{32, s * 57, 842, 20}, {22, s * 73, 851, 15}, {5, s * 91, 868, 2}}, 14, .56f);
        m.ring(Head, Gold, {31, s * 72, 819}, {13, 17, 0}, 2.4f, pi * .5f);
        // Lay the chain along the collarbone and over the breastbone.
        std::array<Vec4, 19> chain;
        for (unsigned i = 0; i < chain.size(); ++i) {
            const float t = float(i) / (chain.size() - 1);
            const float y = s * (70 * t + 29 * std::sin(pi * t));
            const auto p = djinnFront(y, 689 + 79 * t);
            chain[i] = {p + Vec3(4, 0, 0), 4};
        }
        m.path(Spine, Gold, chain, 8);
        m.tube(Spine, Gold, {chain.back(), {0, 77 * s, 773, 4}, {-37, 51 * s, 777, 4}}, 8);
        djinnArm(m, b, holes);
    }
    signet(m, Spine, djinnFront(0, 679) + Vec3(10, 0, 0), 17, 26);
}

struct Motion {
    const Rig& rig;
    const Element kind;
    BonePalette bones;
    const float scale;
    float t, fall, swing, wave, wind, strike, cast, recoil, look;

    Motion(const Rig& model, Pose pose, double seconds, float duration)
        : rig(model), kind(static_cast<Element>(rig.variant / 3)), scale(rig.height / 1000) {
        bones.fill(glm::mat4(1));
        const double time = std::max(0., seconds);
        const float phase = static_cast<float>(std::min(1., time / std::max(.1f, duration)));
        fall = pose == Pose::Dead ? 1 : pose == Pose::Dying ? ease(.04f, .97f, phase) : 0;
        t = static_cast<float>(std::fmod(time, 3600.)) * (1 - fall);
        const auto period = duration > 0 ? duration : 1.f;
        const float cycle = turn * static_cast<float>(std::fmod(time, period) / period);
        swing = pose == Pose::Walking ? std::sin(cycle) : 0;
        wave = (1 - fall) * std::sin(3.6f * t + .42f * rig.variant);
        const float action = ease(.01f, .28f, phase) * ease(.96f, .56f, phase);
        wind = pose == Pose::MeleeAttack ? ease(.01f, .22f, phase) * ease(.42f, .26f, phase) : 0;
        strike = pose == Pose::MeleeAttack ? ease(.24f, .48f, phase) * ease(.94f, .57f, phase) : 0;
        cast = pose == Pose::RangedAttack ? action : 0;
        recoil = pose == Pose::Hit ? action : 0;
        look = pose == Pose::Fidget ? action : 0;
        if (kind == Earth && pose == Pose::Walking)
            walk(cycle / turn);
    }

    void move(Joint j, Joint parent, Vec3 delta, Vec3 angles = {}) {
        auto p = glm::translate(bones[parent], rig.pivots[j] + delta * scale);
        if (angles.z)
            p = glm::rotate(p, angles.z, {0, 0, 1});
        if (angles.y)
            p = glm::rotate(p, angles.y, {0, 1, 0});
        if (angles.x)
            p = glm::rotate(p, angles.x, {1, 0, 0});
        bones[j] = glm::translate(p, -rig.pivots[j]);
    }

    void walk(float progress) {
        // Keep the broad flat soles level. The rear foot comes forward quickly
        // and the pelvis follows the planted sole for the rest of the step.
        const float sway = std::cos(turn * progress);
        move(Pelvis, Pelvis, {0, 24 * sway, 14 * sq(swing)});
        for (const auto& b : sides) {
            const float f = std::fmod(progress + (b.s > 0 ? .25f : .75f), 1.f);
            const float dx = (rig.strideLength() / scale) * (.285f - f + ease(.57f, 1, f));
            const float up = 62 * sq(std::sin(pi * std::max(0.f, f - .57f) / .43f));
            move(b.foot, b.foot, {dx, 0, up});
            move(b.knee, b.knee, {dx * .64f + up * .69f, 8 * sway, up * .81f}, {0, -dx * .0018f, 0});
            move(b.hip, Pelvis, {0, 0, 0}, {0, -dx * .0031f - up * .004f, 0});
        }
    }

    void gesture(const Side& b, float punch, float breath) {
        const float s = b.s;
        const float idle = 1 - punch - cast;
        const float raised = s > 0 ? 1.f : 0.f;
        // One hand weighs the air while the other hangs at the hip.
        // Both roll open for a spell. Only the striking hand clenches.
        move(b.arm, Spine, {},
             {s * (.05f * breath + .25f * recoil + .18f * cast),
              idle * (.31f - .26f * raised + .18f * swing * s) - 1.21f * punch - .78f * cast + .31f * wind,
              s * (.12f * look - .14f * raised + .19f * cast)});
        move(b.elbow, b.arm, {},
             {.045f * breath, -.46f * raised * idle + .61f * punch - .58f * wind - .24f * look, .06f * wave});
        move(b.palm, b.elbow, {},
             {s * (-1.02f - .42f * raised + .66f * cast + .58f * punch), .09f * breath + .42f * punch,
              s * (.11f * cast + .06f * breath)});
        const auto grip = grasp(b);
        move(grip.leading, b.palm, {}, {0, .09f * breath - .43f * cast + 1.03f * punch, -.12f * s * cast});
        move(grip.outer, b.palm, {}, {0, .18f + .11f * breath - .59f * cast + .89f * punch, .15f * s * cast});
        move(grip.thumb, b.palm, {},
             {-.19f * s * punch, -.41f * cast + .37f * punch, s * (.36f * punch - .19f * cast)});
    }

    void flow() {
        if (kind == Air || kind == Genie || kind == Fire)
            move(Pelvis, Pelvis,
                 {(75 * strike + 19 * swing - 31 * recoil), 11 * wave, 12 * wave + 6 * swing});
        move(Spine, Pelvis, {16 * strike, 0, 9 * wave},
             {.053f * swing, .035f * wave + .26f * strike - .15f * wind - .22f * recoil,
              .15f * swing - .22f * wind + .26f * strike});
        move(Neck, Spine, {0, 0, 0}, {0, -.071f * strike - .09f * cast, -.18f * look});
        move(Head, Neck, {0, 0, 0},
             {.08f * look, .04f * wave + .24f * recoil, .09f * wave + .5f * look - .24f * strike});
        for (const auto& b : sides) {
            const float s = b.s;
            const float punch = s < 0 ? strike : .16f * strike;
            const float reach = punch + .83f * cast;
            const float breath = (1 - fall) * std::sin(4.71f * t + s);
            if (kind == Genie) {
                gesture(b, punch, breath);
                move(b.flank, Head, {}, {s * .036f * breath, .07f * wave, s * .09f * cast});
                continue;
            }
            move(b.arm, Spine, {0, 0, 0},
                 {s * (.06f * breath + .31f * wind + .23f * recoil + .27f * cast),
                  .27f * swing * s - .87f * reach + .42f * wind, s * (.13f * look + .16f * cast)});
            move(b.elbow, b.arm, {0, 0, 0},
                 {.056f * breath, -.19f * cast - .69f * wind - .24f * look, .07f * wave});
            move(b.palm, b.elbow, {0, 0, 0}, {s * .18f * wind, .13f * breath + .65f * reach, .11f * cast});
            move(b.flank, Spine, {0, 0, 21 * breath}, {s * .063f * breath, .087f * wave, s * .09f * cast});
            if (kind == Fire) {
                move(b.knee, Pelvis, {31 * s * wave, 16 * breath, 52 * breath},
                     {s * .12f * wave, .14f * breath, 0});
                move(b.foot, Pelvis, {0, 0, 51 * wave}, {0, 0, s * .92f * t});
            }
            if (kind == Air)
                move(b.foot, Pelvis, {0, 0, 0}, {0, 0, (s > 0 ? 3.1f : 4.5f) * t});
        }
        if (kind == Air)
            move(Tail, Pelvis, {0, 0, 0}, {0, 0, 2.1f * t});
        if (kind == Genie)
            move(Tip, Pelvis, {24 * wave, 34 * wave, 0}, {0, .042f * wave, .29f * wave});
    }
    void surf() {
        move(Spine, Pelvis, {31 * wave + 73 * strike, 16 * swing, 9 * wave},
             {-.06f * wave, .14f * wave + .24f * strike - .28f * recoil, .23f * look});
        move(Neck, Spine, {39 * strike, 0, 18 * wave},
             {.057f * swing, .14f * strike - .12f * cast, -.07f * wave});
        move(Head, Neck, {21 * cast, 0, 0}, {.07f * wave, -.09f * wave - .18f * cast, .21f * look});
        move(Tip, Head, {0, 0, -8 * wave}, {0, .05f * wave + .51f * wind + .36f * cast + .15f * strike, 0});
        for (const auto& b : sides) {
            const float s = b.s;
            const float jet = (1 - fall) * std::sin(6 * t + s);
            move(b.arm, Spine, {16 * jet, s * 35 * wave, 19 * wave},
                 {s * .11f * jet, .12f * wave, s * .16f * cast});
            move(b.elbow, Head, {53 * wave, s * 41 * jet, 51 * jet});
            move(b.flank, Head, {16 * jet, 0, 12 * wave}, {s * .11f * jet, 0, 0});
            move(b.palm, Head, {21 * jet, s * 41 * wave, 7 * wave});
            move(b.foot, Pelvis, {0, 0, 34 * jet}, {0, 0, .19f * jet});
        }
    }
    void seep() {
        move(Spine, Pelvis, {22 * wave + 86 * strike, 15 * swing, 12 * wave},
             {0, .046f * wave - .06f * recoil, 0});
        move(Head, Spine, {126 * strike - 62 * wind + 53 * cast, 0, 19 * wave},
             {.06f * wave, .17f * strike, .21f * look});
        for (const auto& b : sides)
            move(b.hip, Head, {27 * wave, 18 * b.s * wave, 11 * wave},
                 {0, -.068f * wave + .32f * strike, .099f * wave});
        for (std::size_t i = 0; i < lobes.size(); ++i) {
            const float a = turn * static_cast<float>(i) / static_cast<float>(lobes.size());
            const float pull = std::sin(t * 4.9f - a * 2) * (1 - fall);
            const float reach = std::max(0.f, std::cos(a));
            const Vec3 d = radial(a, 47 * pull + reach * (186 * strike - 83 * wind + 89 * cast), 0);
            move(lobes[i], Pelvis, d, {0, 0, .041f * pull});
        }
    }

    void settle() {
        if (fall == 0)
            return;
        // Solid pieces scatter and lose height at different rates. Fluids
        // spread into a shallow pool while the crest subsides last.
        const bool solid = kind == Earth;
        const float z = 1 - fall * (solid ? .72f : .91f);
        const float spread = 1 + fall * (solid ? .15f : .42f);
        const auto flatten = glm::scale(glm::mat4(1), {spread, spread, z});
        const float contact = fall * rig.lyingHeight;
        for (unsigned j = 0; j < JointCount; ++j) {
            const Vec3 p = rig.pivots[j];
            const float d = (solid ? .58f : .24f) * fall;
            const auto push = Vec3(d * p.x + scale * 68 * std::sin(j * 11.f) * fall, d * p.y, -contact * z);
            bones[j] = glm::translate(glm::mat4(1), push) * flatten * bones[j];
        }
    }
};
} // namespace

void buildElemental(Actor& actor, const core::Image&, u32 variant) {
    actor.rig.variant = variant % 18;
    Mesh mesh(actor);
    joints(actor.rig, mesh.kind);
    actor.surface.picture = atlas(actor.rig.variant);
    switch (mesh.kind) {
    case Earth:
        crag(mesh);
        break;
    case Air:
    case Fire:
        tempest(mesh);
        break;
    case Water:
        tide(mesh);
        break;
    case Genie:
        djinn(mesh);
        break;
    case Ooze:
        sludge(mesh);
        break;
    }
    actor.rig.lyingHeight = std::ranges::min_element(actor.surface.positions, {}, &Vec3::z)->z;
}
BonePalette animateElemental(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    Motion motion(rig, pose, seconds, duration);
    if (motion.kind == Ooze)
        motion.seep();
    else if (motion.kind == Water)
        motion.surf();
    else
        motion.flow();
    motion.settle();
    return motion.bones;
}
} // namespace mm6r::assets
