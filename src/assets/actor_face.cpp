#include "mm6r/assets/actor.h"

#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "actor_lids.h"

namespace mm6r::assets {
namespace {
// All dimensions below are thousandths of standing height. Evaluate the
// sculpt and its pigments in the same coordinates so lids fit the sockets,
// even as the proportions change. X points forward, Y across the face.
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kEyeHeight = 910;
constexpr float kEyeWidth = 9.1f; // half of the palpebral fissure
using eyelid::kBlinkAngle;
using eyelid::kLidPivot;
float square(float a) {
    return a * a;
}
float ramp(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
float soft(float x, float z) {
    const float b = std::max(0.0f, 1 - x * x - z * z);
    return b * b * b;
}
float line(float x, float w) {
    return std::max(0.0f, 1 - std::abs(x) / w);
}

struct Face {
    bool gown;
    Vec3 skin, hair, iris;
    float jaw, chin, cheek, nose, tip, bridge, eye, lid, mouth, arch;
    float slant, expression, lean, fullness;
    bool beard;

    Face(bool skirt, u32 id, Vec3 base, Vec3 colour) : gown(skirt), skin(base), hair(colour) {
        const auto settings = faceSettings(id);
        const auto parameter = [&](std::size_t n) { return static_cast<float>(settings[n]) - 1.5f; };
        jaw = (skirt ? -0.9f : 1.4f) + parameter(0) * 1.37f;
        chin = parameter(1) * 1.45f;
        cheek = parameter(2) * 0.88f;
        nose = (skirt ? 891 : 889) + parameter(3) * 1.08f;
        tip = (skirt ? 6.6f : 7.8f) + parameter(4) * 0.92f;
        bridge = 8.4f + parameter(5) * 0.87f;
        eye = 17.8f + parameter(6) * 0.82f;
        lid = (skirt ? 3.04f : 2.82f) + parameter(7) * 0.20f;
        mouth = 14.9f + parameter(8) * 0.99f;
        arch = (skirt ? 3.2f : 2.25f) + parameter(9) * 0.73f;
        const auto seed = id * 2246822519u;
        slant = (skirt ? 0.09f : 0.045f) + (static_cast<float>((seed >> 11) & 7) - 3.5f) * 0.014f;
        expression = -.32f + (static_cast<float>((seed >> 17) & 7) - 3.5f) * .19f;
        lean = (static_cast<float>((seed >> 21) & 7) - 3.5f) * 0.10f;
        fullness = (skirt ? 1.03f : .96f) + (static_cast<float>((seed >> 24) & 7) - 3.5f) * .034f;
        beard = !skirt && (id % 3 != 1);
        constexpr std::array<Vec3, 6> colours{Vec3(104, 97, 67), Vec3(85, 60, 42),  Vec3(83, 93, 89),
                                              Vec3(78, 88, 104), Vec3(105, 79, 52), Vec3(69, 49, 34)};
        iris = colours[seed % colours.size()];
    }

    // The upper apex lies nasal to the pupil, the lower one towards the temple.
    Vec2 aperture(float e) const {
        const float t = e / kEyeWidth;
        const float span = std::max(0.0f, 1 - t * t);
        const float axis = kEyeHeight + slant * e - .29f - .42f * square(t);
        const float height = lid * span * (1 + .21f * t * t);
        return {axis + height * (1.f - .32f * t), axis - height * (.79f + .25f * t)};
    }
    float brow(float lateral) const {
        const float e = std::abs(lateral) - eye;
        const float inner = gown ? 1.25f * soft((e + 7) / 12, 0) : 0;
        return 919.3f + inner + arch * soft((e - 3.5f) / 17, 0) - .14f * e + lean * lateral * .08f;
    }
    float smile(float lateral) const {
        const float t = lateral / mouth;
        return 874 + expression * square(t) + .51f * fullness * soft((std::abs(t) - .23f) / .29f, 0) +
               lean * t;
    }
    float contour(float lateral, float z) const {
        const float y = std::abs(lateral);
        const float e = y - eye;
        const float lips = (z - smile(lateral)) / fullness;
        // Glabella, orbital rim, cheek pads and the transition into the jaw.
        float d = (3.7f + cheek) * soft((y - 24) / 27, (z - 897) / 23);
        d -= 4.0f * soft(e / 21, (z - kEyeHeight) / 10.4f);
        d -= .85f * soft((e + 6) / 8, (z - kEyeHeight) / 8);
        d += (gown ? 1.75f : 2.72f) * soft(e / 22, (z - brow(lateral)) / 10);
        // The cheekbone continues towards the ear, above the hollow of
        // the cheek. Broader jaws carry more of that volume downwards.
        d += (1.35f + .48f * cheek) * soft((y - 33) / 16, (z - 899) / 16);
        d -= (1.3f - .26f * jaw) * soft((y - 30) / 16, (z - 881) / 18);
        d += 1.8f * soft((y - 6) / 12, (z - 918) / 16);
        // A continuous bridge, tip, both wings of the nose and philtrum.
        d += 6.4f * soft(y / (bridge + 1.8f), (z - nose - 10) / 32);
        d += tip * soft(y / (bridge + 3.84f), (z - nose) / 14.58f);
        d += 2.78f * soft((y - 6) / 8.25f, (z - nose + 2) / 8.72f) - 1.1f * soft(y / 3.6f, (z - 881) / 7);
        d += 2.6f * soft(y / (mouth * 1.8f), (z - 875) / 16);
        // Keep the central tubercle between two peaks of the upper lip.
        // Both rolls taper to a single point at the commissure.
        const float roll = std::max(0.f, 1 - square(y / mouth));
        const float upper = 1.83f + .64f * soft(y / 5.4f, 0);
        d += fullness * square(roll) *
             (upper * soft(0, (lips - 1.44f) / 3.62f) + 2.34f * soft(0, (lips + 1.96f) / 4.36f));
        d -= 1.1f * soft((y - mouth) / 3.5f, lips / 3.3f);
        d -= 1.0f * soft(y / 12, (z - 867) / 4);
        return d + (2.2f + chin) * soft(y / 21, (z - 859) / 11.6f);
    }

    Vec3 paint(float lateral, float z, float grain) const {
        const float y = std::abs(lateral);
        Vec3 colour = skin * (0.98f + 0.04f * grain - 0.18f * ramp(31, 52, y) - 0.22f * ramp(861, 844, z));
        const auto shade = [&](Vec3 tint, float weight) {
            colour = glm::mix(colour, tint, std::clamp(weight, 0.0f, 1.0f));
        };
        const float e = y - eye;
        const float blush = soft((y - 26) / 23, (z - 896) / 16);
        shade(Vec3(191, 77, 69), blush * (gown ? 0.42f : 0.28f));
        shade(Vec3(124, 62, 48), 0.37f * soft((y - 9) / 6, (z - 898) / 19));
        shade(Vec3(240, 170, 130), 0.38f * soft(y / 5, (z - 904) / 23));
        shade(Vec3(167, 64, 47), 0.38f * soft(y / 13, (z - nose) / 9));
        shade(Vec3(74, 31, 25), 0.88f * soft((y - 4.7f) / 4.6f, (z - nose + 4.2f) / 2.6f));
        shade(Vec3(97, 42, 30), 0.48f * soft(y / 10, (z - nose + 5) / 4));
        if (z > 895 && z < 935) {
            const float archLine = z - brow(lateral);
            shade(Vec3(99, 46, 41), soft(e / 22, (z - 912) / 15) * 0.74f);
            const float ends = ramp(-13, -8, e) * ramp(15, 5, e);
            const float thickness = (gown ? 1.75f : 2.56f) * (0.4f + 0.65f * ends);
            shade(hair * 0.61f,
                  ends * ramp(thickness + 0.55f, thickness * 0.27f, std::abs(archLine + 0.49f * grain)));
        }
        if (z < 897) {
            const float lips = (z - smile(lateral)) / fullness;
            const float arc = std::max(0.0f, 1 - square(y / mouth));
            if (beard) {
                const float beardLine = 866 + 0.59f * y + 0.007f * y * y + grain;
                const float hairs = grain + 0.38f * std::sin(2.6f * lateral + z * 0.33f + 4 * grain);
                const float moustache = soft((y - 9) / 13, (lips - 5 + 0.13f * y) / 6);
                shade(hair * (0.94f + 0.17f * hairs + grain * 0.32f),
                      std::max(ramp(beardLine + 5, beardLine - 3, z) * 0.95f, moustache));
            }
            if (arc > 0) {
                const float high = arc * (2.31f + 0.78f * soft((y - 4.1f) / 4.2f, 0));
                const float low = -arc * (gown ? 3.86f : 3.19f);
                shade(gown ? Vec3(159, 60, 53) : Vec3(134, 66, 52),
                      0.85f * ramp(high + 0.7f, high - 0.7f, lips) * ramp(-0.7f, 0.32f, lips));
                shade(gown ? Vec3(195, 92, 82) : Vec3(174, 90, 72),
                      0.81f * ramp(low - 0.8f, low + 0.4f, lips) * ramp(0.7f, -0.4f, lips));
                shade(Vec3(78, 26, 22), 0.88f * line(lips, 0.86f) * ramp(0, 0.25f, arc));
                shade(Vec3(253, 172, 141), 0.46f * soft(y / 10, (lips + 2.32f) / 1.18f));
            }
            shade(Vec3(96, 46, 37), 0.72f * soft((y - mouth) / 3, lips / 2.25f));
        }
        return colour;
    }
};

// Landmarks of the eight original base-colour tiles, in tile UVs. Attach
// the albedo to each sculpt's eye corners, brow, nostrils and lip seam.
Vec3 complexion(const core::Image& atlas, u32 tile, const Face& face, float lateral, float z, float grain) {
    const float y = std::abs(lateral);
    const bool woman = tile < 4;
    const float centre = woman ? 0.229f : 0.213f;
    const float eyeSpan = (tile % 4 == 3 ? 0.272f : 0.261f);
    const float eyelid = ramp(898, 909, z) * ramp(921, 912, z);
    const float bridge = ramp(880, 892, z) * ramp(904, 895, z);
    const float brow = ramp(911, 921, z) * ramp(928, 923, z);
    const float lips = ramp(886, 877, z) * ramp(861, 870, z);
    const float inner = ramp(15, 5, y);
    const float spread = glm::mix(0.0141f, eyeSpan / face.eye, eyelid + brow);
    const float noseU = 0.0142f * (1 - 0.045f * (face.bridge - 8.4f));
    const float scale =
        glm::mix(glm::mix(spread, noseU, bridge * inner), 0.219f / face.mouth, lips * ramp(26, 17, y));
    const float u = 0.5f + lateral * scale;
    float v = centre + (910 - z) * (woman ? 0.01595f : 0.01546f);
    v += eyelid * ((910 - z) * 0.015f * ((woman ? 3.55f : 3.1f) / face.lid - 1));
    v += brow * (face.brow(lateral) - 920.5f) * 0.011f;
    if (woman)
        v += .016f * soft((y - face.eye + 7) / 11, (z - 919) / 9);
    v += bridge * (face.nose - (woman ? 891 : 889)) * 0.013f;
    // The lip seams in the eight source tiles are at different heights.
    // Pin each one to the split between the jaw and the upper lip. Scale
    // the vermilion about that line without stretching the chin or beard.
    constexpr std::array<float, 8> lipV{.813f, .811f, .819f, .804f, .780f, .773f, .764f, .753f};
    const float seam = lipV[tile] + (face.smile(lateral) - z) * .0157f / face.fullness;
    v = glm::mix(v, seam, lips * ramp(25, face.mouth, y));
    // Extend bare skin at the temples, forehead and jaw. Never sample the
    // adjacent tile, even at the atlas seam.
    const float cover = ramp(.498f, .353f + .049f * (eyelid + brow), std::abs(u - .5f)) *
                        ramp(-.015f, .075f, v) * ramp(.995f, .88f, v);
    const auto read = [&](float x, float t) {
        const auto p =
            atlas.at(static_cast<u32>((tile % 4 + std::clamp(x, 0.012f, 0.988f)) * atlas.width() / 4),
                     static_cast<u32>((tile / 4 + std::clamp(t, 0.012f, 0.988f)) * atlas.height() / 2));
        return Vec3(p.r, p.g, p.b);
    };
    const float warmth = 0.035f * soft((y - 16) / 19, (z - 936) / 18);
    const auto skin =
        face.skin * (0.96f + warmth + grain * 0.061f - 0.13f * ramp(30, 48, y) - 0.21f * ramp(862, 846, z));
    const float patchU = 0.18f + 0.13f * std::sin(0.10f * lateral + 0.07f * z);
    const auto cheek = read(patchU, 0.52f + 0.12f * std::cos(0.18f * z - 0.07f * lateral));
    // Carry pores and the very shallow horizontal folds above the brow
    // into the unpainted forehead, fading them out towards the temples.
    const float forehead = soft(lateral / 37, (z - 934) / 16);
    const float bow = z - 934 - 1.91f * square(y / 25) + .58f * std::sin(.32f * lateral + face.lean);
    const float wrinkle = (line(bow, .61f) + .63f * line(bow - 3.78f, .73f)) -
                          .55f * (line(bow + .88f, .67f) + .63f * line(bow - 2.9f, .78f));
    const float contrast = tile == 6 ? .15f : woman ? .036f : .072f;
    const auto side = glm::mix(skin, cheek, .20f) * (1 + .047f * grain - forehead * contrast * wrinkle);
    Vec3 colour = glm::mix(side, read(u, v), cover);
    // The nostrils and vermilion in the tiles already carry some shading.
    // Avoid doubling the hard edge at the turn underneath the alar wing.
    const float wing = soft((y - 5.6f) / 6.1f, (z - face.nose + 2.2f) / 5.4f);
    colour = glm::mix(colour, face.skin * Vec3(.75f, .60f, .58f), .24f * wing);
    const float lowerLip = soft(y / (face.mouth * 1.16f), (z - face.smile(lateral) + 2) / 5.3f);
    return colour * glm::mix(Vec3(1), Vec3(1.055f, .945f, .926f), lowerLip);
}

// Reserve the last 60 rows of the face panel for the two corneas.
constexpr u32 kEyeRow = 452;
constexpr float kSkinRows = 2.52f;
float skinHeight(u32 row) {
    return 844 + (row + 0.5f - 171) / kSkinRows;
}
Vec2 skinUv(float y, float z) {
    const float row = 171 + std::min(z - 844, 109.0f) * kSkinRows;
    return {(338 + y * (348.0f / 104)) / 512, row / 512};
}
Vec2 eyeUv(float side, float e, float z) {
    return {(338 + side * (87 + e * 8)) / 512, (kEyeRow + 30 + (z - kEyeHeight) * 6) / 512};
}

// Replace the eyes in the flat albedo with lid skin. Attach the crease and
// lash shadow to the moving edge, so a shut eye has no second pupil.
Vec3 lidColour(const Face& face, Vec3 base, float e, float z, float grain) {
    const auto gap = face.aperture(e);
    const float upper = z - gap.x, lower = gap.y - z;
    const float along = ramp(11.3f, 8.1f, std::abs(e));
    const float mask = along * ramp(4.35f, .96f, std::max(upper, lower));
    const float taper = ramp(9.4f, 3.5f, std::abs(e));
    const float fold = 1.38f + .94f * taper + .23f * (face.arch - 2.5f);
    const float crease = .20f * line(upper - fold, .85f) * ramp(-9, -4, e);
    const float rim = .078f * line(lower - .87f, .68f) * taper;
    const float roll = .059f * soft(e / 9, (upper - 1.12f) / 1.21f);
    Vec3 lid = face.skin * Vec3(.81f, .715f, .703f) * (1 - crease + rim + roll + .103f * grain);
    lid = glm::mix(lid, face.skin * Vec3(.54f, .34f, .34f), .78f * line(lower - .16f, .92f));
    // A fine, tapered lash line stays attached to the moving rim. Let
    // the pink inner corner show through where the lashes run out.
    const float lashes = line(upper - .27f, (face.gown ? 1.12f : .92f) + .18f * grain);
    lid = glm::mix(lid, face.skin * .16f, lashes * (.90f + grain * .18f) * ramp(-9, -3, e));
    return glm::mix(base, lid, mask);
}

Vec3 eyeColour(const Face& face, float side, float e, float z, float grain) {
    const auto gap = face.aperture(e);
    const float y = e + 0.24f + side * face.lean * 1.3f;
    const float h = z - kEyeHeight - .18f;
    const float r = std::sqrt(y * y + h * h);
    const float angle = std::atan2(h, y);
    const float threads = std::sin(33 * angle + r * .91f) + std::sin(68 * angle - r * 1.64f);
    const Vec3 pigment = glm::mix(Vec3(124, 85, 44), face.iris, ramp(1.24f, 2.36f, r + .14f * threads));
    Vec3 iris = pigment * (1.02f - .135f * h + .098f * threads + .26f * grain);
    iris = glm::mix(Vec3(11, 9, 12), iris, ramp(1.38f, 1.74f, r));
    iris = glm::mix(iris, Vec3(36, 31, 29), ramp(2.68f, 3.36f, r));
    Vec3 sclera = glm::mix(Vec3(199, 192, 184), Vec3(151, 118, 111), ramp(3.2f, 9.2f, std::abs(e)));
    sclera = glm::mix(sclera, Vec3(169, 89, 81), ramp(-6.15f, -8.1f, e));
    const float shade = .96f - .39f * ramp(3.25f, -.5f, gap.x - z) - .12f * ramp(1.4f, 0, z - gap.y);
    const auto eye = glm::mix(iris, sclera, ramp(3.1f, 3.87f, r)) * shade;
    // Keep one subdued ambient catchlight under the moving reflections.
    const float glint = soft((side * y + .98f) / .84f, (h - .78f) / .67f);
    return glm::mix(eye, Vec3(224, 230, 234), .76f * glint);
}

void paintAtlas(core::Image& image, const Face& face, const ResidentArt* art, u32 tile) {
    const auto size = image.width();
    const auto byte = [](float c) { return static_cast<u8>(std::clamp(c, 0.0f, 255.0f)); };
    u32 random = 49;
    for (u32 j = 5 * size / 16; j < size; ++j) {
        const float z = skinHeight(j);
        for (u32 i = 164; i < size; ++i) {
            const float y = (i + 0.5f - 338.0f) * (104.0f / 348.0f);
            random = random * 1664525u + 1013904223u;
            const float grain = static_cast<float>(random >> 8) / 16777216.0f - 0.5f;
            Vec3 c;
            if (j >= kEyeRow && i >= 327 && i < 349) {
                // The gap between the two corneas holds the palate, tongue
                // and enamel. These texels stay hidden when the lips meet.
                const float row = static_cast<float>(j);
                const float tongue = soft((row - 466) / 9, y / 4);
                c = glm::mix(Vec3(34, 12, 17), Vec3(124, 48, 50), tongue);
                if (j >= 501) {
                    const float light = .23f + .36f * soft(y / 2.75f, 0) + .028f * grain;
                    c = Vec3(157, 132, 115) * light * (.59f + .34f * ramp(501, 507, row));
                }
            } else if (j >= kEyeRow) {
                const float side = y < 0 ? -1.0f : 1.0f;
                const float e = (std::abs(i + 0.5f - 338) - 87) / 8;
                c = eyeColour(face, side, e, kEyeHeight + (j + 0.5f - kEyeRow - 30) / 6, grain);
            } else {
                c = art && !art->faces.empty() ? complexion(art->faces, tile, face, y, z, grain)
                                               : face.paint(y, z, grain);
                const float e = std::abs(y) - face.eye;
                if (std::abs(e) < 12 && std::abs(z - kEyeHeight) < 10)
                    c = lidColour(face, c, e, z, grain);
            }
            image.at(i, j) = {byte(c.x), byte(c.y), byte(c.z), 255};
        }
    }

    // Continue the painted underside of this jaw into the skin strip to
    // the left of the hands. The contact rises from chin to ear to nape.
    for (u32 x = 0; x < 24; ++x) {
        const float angle = kPi * std::clamp((x - 1.f) / 20, 0.f, 1.f);
        const float c = std::cos(angle);
        const float contact =
            847 + (face.gown ? 24 : 28) * (1 - c) - (face.gown ? 11 : 14) * square(std::min(0.f, c));
        const auto uv = skinUv(46, contact) * 512.f;
        const auto p = image.at(static_cast<u32>(uv.x), static_cast<u32>(uv.y));
        const Vec3 rim(p.r, p.g, p.b);
        for (u32 y = 0; y < 64; ++y) {
            const float z = 784 + (y - 2.f) * (120.f / 59);
            random = random * 1664525u + 1013904223u;
            const float grain = static_cast<float>(random >> 8) / 16777216.f - .5f;
            const float fold = soft((z - 830 - 3 * (1 - c)) / 3.2f, angle / 1.6f);
            const auto base = face.skin * (.94f - .13f * ramp(825, 799, z) - .044f * fold);
            const float shade = .14f * soft((z - contact + 4) / 16, (angle - 1.28f) / 1.38f);
            const auto skin =
                glm::mix(base, rim, .94f * ramp(contact - 21, contact, z)) * (1 + .045f * grain - shade);
            image.at(x, y) = {byte(skin.x), byte(skin.y), byte(skin.z), 255};
        }
    }
}

// Interpolate the skull along the vertical axis. Denser rings around
// eyes, mouth and nose keep the side view continuous during head turns.
Vec3 skull(float z) {
    // Height, front, back, half width.
    constexpr std::array<Vec4, 16> sections{
        Vec4(847, 37, 36, 1),   Vec4(848, 45, 22, 12),  Vec4(851, 51, 11, 19),  Vec4(856, 55, 0, 25),
        Vec4(864, 55, -11, 32), Vec4(873, 56, -22, 37), Vec4(885, 56, -33, 40), Vec4(900, 56, -46, 44),
        Vec4(911, 55, -51, 44), Vec4(921, 56, -54, 44), Vec4(938, 54, -54, 43), Vec4(947, 51, -52, 41),
        Vec4(959, 43, -47, 36), Vec4(970, 33, -39, 29), Vec4(979, 19, -28, 19), Vec4(985, -4, -5, 0.5f)};
    auto upper = std::ranges::upper_bound(sections, z, {}, &Vec4::x);
    auto i = std::clamp<std::ptrdiff_t>(upper - sections.begin(), 1, sections.size() - 1);
    const auto &a = sections[i - 1], &b = sections[i];
    const auto& before = i > 1 ? sections[i - 2] : a;
    const auto& after = i + 1 < static_cast<std::ptrdiff_t>(sections.size()) ? sections[i + 1] : b;
    const float u = (z - a.x) / (b.x - a.x);
    const Vec4 start = (b - before) * ((b.x - a.x) / (b.x - before.x)),
               end = (after - a) * ((b.x - a.x) / (after.x - a.x));
    const auto profile = glm::mix(a, b, ramp(0, 1, u)) + u * (1 - u) * ((1 - u) * start - u * end);
    return {profile.y, profile.z, profile.w};
}

struct Sample {
    Vec3 at;
    Vec2 uv;
    float roughness;
    float blink = 0;
    float jaw = 0;
};

// Normals come from the actual sculpt. Open strips have no texture seam.
template <class Shape>
void shell(Actor& actor, int rows, int sides, Shape point, bool wrap = true) {
    auto& m = actor.surface;
    const auto begin = static_cast<u32>(m.positions.size());
    const auto stride = static_cast<u32>(sides + 1);
    const float scale = actor.rig.height / 1000;
    for (int j = 0; j <= rows; ++j) {
        for (int i = 0; i <= sides; ++i) {
            const float u = static_cast<float>(i) / sides;
            const auto [p, uv, r, blink, jaw] = point(u, static_cast<float>(j) / rows);
            const auto k = static_cast<u32>(m.positions.size());
            m.positions.push_back(p * scale);
            m.uvs.push_back(uv);
            m.normals.emplace_back(0);
            actor.skin.push_back(blink > 0 ? Binding{Tip, Head, 1 - blink, r, 0}
                                 : jaw > 0 ? Binding{Neck, Head, 1 - jaw, r, 0}
                                           : Binding{Head, Head, 0, r, 0});
            if (i && j)
                m.indices.insert(m.indices.end(), {k - stride - 1, k - stride, k, k - stride - 1, k, k - 1});
        }
    }
    for (int j = 0; j <= rows; ++j) {
        for (int i = 0; i <= sides; ++i) {
            const auto k = begin + j * stride + i;
            const auto right = i < sides ? k + 1 : wrap ? k - sides + 1 : k;
            const auto left = i > 0 ? k - 1 : wrap ? k + sides - 1 : k;
            const auto across = m.positions[right] - m.positions[left];
            const auto along = m.positions[j == rows ? k : k + stride] - m.positions[j == 0 ? k : k - stride];
            const auto n = glm::cross(across, along);
            m.normals[k] = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : Vec3(0, 0, 1);
        }
    }
}

float radius(const Face& face, Vec3 row, float z) {
    return row.z + face.jaw * soft((z - 872) / 29, 0) + face.cheek * soft((z - 900) / 25, 0);
}

Vec3 sculpt(const Face& face, float u, float z) {
    // Concentrate vertices at the centre of the face.
    const float turn = (u - 0.5f) * 2 * kPi;
    const float angle = turn - 0.57f * std::sin(turn);
    const float front = std::cos(angle);
    if (front > .6f && std::abs(z - 874) < 10) {
        const float across = radius(face, skull(z), z) * std::sin(angle);
        z += ramp(10, 0, std::abs(z - 874)) * ramp(25, 18, std::abs(across)) * (face.smile(across) - 874);
    }
    const Vec3 row = skull(z);
    const float y = radius(face, row, z) * std::sin(angle);
    const float x = glm::mix(row.y, row.x, (front + 1) * 0.5f) + ramp(0, 0.6f, front) * face.contour(y, z);
    return {x, y, z - 5.7f * ramp(930, 985, z)};
}

// Invert the front half of the skull to seat the socket on its own head.
float plane(const Face& face, float y, float z) {
    const auto row = skull(z);
    const float cosine = std::sqrt(std::max(0.0f, 1 - square(y / radius(face, row, z))));
    return glm::mix(row.y, row.x, (cosine + 1) * 0.5f);
}

float mandible(const Face& face, Vec3 p) {
    const float y = std::abs(p.y);
    const float arc = std::max(0.f, 1 - square(y / face.mouth));
    const float lip = arc * (.34f + .66f * arc);
    const float chin = .86f * ramp(36, 18, y);
    const float below = std::min(874.f, face.smile(p.y)) - p.z;
    return ramp(18, 47, p.x) * glm::mix(lip, chin, ramp(2, 10, below));
}

void portrait(Actor& actor, const Face& face) {
    // Two matching rings meet along the vermilion border. Keep their
    // endpoints coincident beyond the mouth, even with the jaw open.
    constexpr int meridians = 104;
    constexpr int lowerRows = 19;
    const auto seam = actor.surface.positions.size() + lowerRows * (meridians + 1);
    for (bool lower : {false, true}) {
        shell(actor, lower ? lowerRows : 59, meridians, [&](float u, float v) {
            // Spend more of the lower rings on the turn under the chin
            // and on the lip roll while keeping both seam rows exact.
            const float z = lower ? 847 + 27 * v - 1.06f * std::sin(2 * kPi * v) : 874 + 111 * v;
            const auto p = sculpt(face, u, z);
            const float side = ramp(.28f, .36f, std::abs(u - .5f));
            const float across = glm::mix(p.y, std::copysign(46.f, u - .5f), side);
            const float wet = soft(across / (face.mouth + 2), (p.z - face.smile(across)) / 5);
            // The throat screens the underside of the jaw from grazing light.
            // Follow the rise from the chin to the angle below each ear.
            const float jawline = 850 + 22 * std::min(1.f, square(p.y / 37));
            const float underside = ramp(jawline + 10, jawline, p.z);
            const float roughness = .66f - .068f * wet + .30f * underside;
            return Sample{p, skinUv(across, p.z), roughness, 0, lower ? mandible(face, p) : 0};
        });
    }
    // Continue the skin normals across the doubled ring at the cheeks
    // and nape. Keep a sharper crease where the lips meet.
    for (int i = 0; i <= meridians; ++i) {
        const auto p = actor.surface.positions[seam + i] * (1000 / actor.rig.height);
        const float blend = p.x < 27 ? 1 : ramp(.67f, 1.f, std::abs(p.y) / face.mouth);
        auto& lower = actor.surface.normals[seam + i];
        auto& upper = actor.surface.normals[seam + meridians + 1 + i];
        const auto smooth = glm::normalize(lower + upper);
        lower = glm::normalize(glm::mix(lower, smooth, blend));
        upper = glm::normalize(glm::mix(upper, smooth, blend));
    }
    // Return the lips into a recessed oral cavity. The rows nearest the
    // tongue move with the lower jaw, the rows at the palate stay fixed.
    constexpr std::array<Vec3, 8> lining{{{0, 0, 1},
                                          {-.6f, -.28f, 1},
                                          {-2, -.71f, .96f},
                                          {-6, -.61f, .74f},
                                          {-7, .24f, .39f},
                                          {-6, .40f, .08f},
                                          {-1, .41f, 0},
                                          {0, 0, 0}}};
    shell(
        actor, 7, 36,
        [&](float u, float v) {
            const auto p = sculpt(face, (34 + 36 * u) / meridians, 874);
            const auto section = lining[static_cast<std::size_t>(v * 7 + .5f)];
            const float jaw = mandible(face, p);
            const float span = ramp(face.mouth + 1, face.mouth - 3, std::abs(p.y));
            const Vec3 point = p + Vec3(section.x, 0, section.y) * span;
            return Sample{point, {(330 + 16 * u) / 512, (455 + 42 * v) / 512}, .79f, 0, section.z * jaw};
        },
        false);
    for (int i = -4; i < 4; ++i) {
        const float step = face.mouth * .221f, centre = (i + .5f) * step;
        shell(actor, 4, 12, [&](float u, float v) {
            const float a = u * 2 * kPi;
            const float w = .99f - .085f * square(1 - v);
            const float y = centre + w * step * .58f * std::sin(a);
            const float edge = 872.92f + .90f * square(y / face.mouth) + .08f * std::sin(3 * i);
            const float z = glm::mix(edge, std::max(edge + .04f, face.smile(y) + .65f), v);
            const float x = plane(face, y, 874) + face.contour(y, 874) - 4.23f + w * std::cos(a);
            return Sample{{x, y, z}, {(338 + 9 * y / face.mouth) / 512, (509 - 7 * v) / 512}, .66f};
        });
    }
}

void eye(Actor& actor, const Face& face, float side) {
    // Both optical axes should face the speaker. The slope of the skull
    // would otherwise aim the two corneal highlights towards the temples.
    // Cancel it at the iris, fading to the old rim at both canthi.
    const float slope = plane(face, face.eye - .5f, kEyeHeight) - plane(face, face.eye + .5f, kEyeHeight);
    const auto globe = [&](float e, float z) {
        const float h = z - kEyeHeight;
        const float span = 1 - square(e / kEyeWidth);
        const float tilt = glm::mix(.25f, slope + .033f, std::max(0.f, span));
        const float dome = soft(e / 6.5f, h / 5.9f);
        return plane(face, face.eye + e, kEyeHeight) - 2.24f + span * (1.74f + e * tilt) - .037f * h * h +
               .82f * dome;
    };
    const auto travel = [](float x, float z) {
        return std::max(1.0f, (x - kLidPivot.x) * std::sin(kBlinkAngle) +
                                  (z - kLidPivot.z) * (1 - std::cos(kBlinkAngle)));
    };
    // Only the exposed segment of the globe needs triangles. Extend its
    // cut edge under both lid margins so it stays covered in profile.
    shell(
        actor, 9, 28,
        [&](float u, float v) {
            const float e = side * (2 * u - 1) * kEyeWidth;
            const auto gap = face.aperture(e);
            const float z = glm::mix(gap.y - 0.40f, gap.x + 0.40f, v);
            const float x = globe(e, z) - 0.66f * ramp(0.09f, 0, std::min(v, 1 - v));
            // Share the sideways glance with the lid. Bound the downward
            // movement during a blink by the distance to the lower margin.
            const float gaze =
                ramp(8.3f, 3.1f, std::abs(e)) * std::clamp(0.82f * (z - gap.y) / travel(x, z), 0.0f, 0.33f);
            return Sample{{x, side * (face.eye + e), z}, eyeUv(side, e, z), 0.31f, gaze};
        },
        false);

    // Roll the moist margin out from under the globe and back into the
    // socket. Only the upper tarsal plate rotates. Each meridian has a
    // different travel to the fixed lower rim, zero at the canthi.
    constexpr std::array<Vec2, 9> profile{Vec2(.02f, -.50f), Vec2(0, .27f),     Vec2(.28f, .57f),
                                          Vec2(.74f, .78f),  Vec2(1.4f, .83f),  Vec2(2.13f, .74f),
                                          Vec2(3.15f, 1.1f), Vec2(4.4f, 1.64f), Vec2(6.5f, 0)};
    for (float direction : {-1.0f, 1.0f}) {
        shell(
            actor, 8, 30,
            [&](float u, float v) {
                const float e = side * (2 * u - 1) * (kEyeWidth + 1.1f);
                const float y = side * (face.eye + e);
                const auto gap = face.aperture(e);
                const bool upper = direction > 0;
                const auto p = profile[static_cast<std::size_t>((upper ? v : 1 - v) * 8)];
                const float z = (upper ? gap.x : gap.y) + direction * p.x;
                const float join = ramp(upper ? 2.5f : 0.13f, upper ? 4.4f : 4.6f, p.x);
                const float cover = (1 - join) * ramp(10.2f, 8.7f, std::abs(e));
                const float socket = plane(face, y, z) + face.contour(y, z);
                const float x = glm::mix(socket - 0.32f, globe(e, z) + p.y * (upper ? 1 : 0.49f), cover);
                const float closure = (gap.x - gap.y + 0.27f) / travel(x, z);
                const float weight = upper ? std::clamp(closure, 0.0f, 1.0f) * cover : 0;
                // Unfold skin from the crease, never from the eyebrow above it.
                const float sample = upper ? z - .68f * cover * ramp(.66f, 2.94f, p.x) : z;
                return Sample{{x, y, z}, skinUv(y, sample), 0.57f, weight};
            },
            false);
    }
}

void ear(Actor& actor, float side) {
    // Broader at the top, with the lobe tucked forward around the earring.
    shell(actor, 17, 32, [&](float u, float v) {
        const float angle = u * 2 * kPi;
        const float a = v * std::cos(angle), b = v * std::sin(angle) * side;
        const float x = 3 + (7.5f + 1.16f * b) * a - 2.38f * b - 0.52f * b * b;
        const float z = 900 + 15.6f * b - 1.4f * a;
        // The antihelix forks above the concha. Let the rim roll back
        // into the head at the front and flatten into the lobe below.
        const float rim = soft((v - 0.81f) / 0.26f, 0) * ramp(-0.82f, -0.38f, b);
        const float fold = soft((a + 0.39f - 0.49f * b) / 0.36f, (b - 0.07f) / 0.9f) +
                           0.58f * soft((b - 0.29f + a * 0.56f) / 0.32f, a / 0.68f);
        const float tragus = soft((a - 0.52f) / 0.32f, (b + 0.18f) / 0.32f);
        const float bowl = soft((a - 0.1f) / 0.54f, (b + 0.09f) / 0.51f);
        const float lobe = soft(a / 0.8f, (b + 0.72f) / 0.49f);
        const float y = 44.8f - 0.54f * (x - 3) + 2.37f * rim + 2.2f * fold + 2.8f * tragus + 3.35f * lobe -
                        1.09f * bowl - 8.9f * ramp(0.80f, 1, v);
        const float roll = 1.10f * rim - 2.7f * ramp(0.83f, 1, v) + 1.1f * fold;
        return Sample{{x + roll, side * y, z}, {(21 + 18 * a) / 512, (112 + 39 * b) / 512}, 0.66f};
    });
}

// The cap follows the individual cranial sections. Its first row lies
// just inside the skin. Tint the last few rows of skin with fine roots
// in the same coordinates as the actual hairline.
struct Hair {
    const Face& face;
    bool loose, cropped, covered, swept, bob, raised;
    float direction, part, phase, temple, length, lift;

    Hair(const Face& f, u32 variant, bool hat)
        : face(f), cropped(hat || (!f.gown && (variant / 17) % 3 == 0)), covered(hat) {
        const auto seed = (variant ^ 0x6b5u) * 2246822519u;
        direction = (seed >> 27) & 1 ? -1.0f : 1.0f;
        const auto cut = (seed >> 10) & 3;
        // Keep the choice of silhouette independent of the low jaw bits.
        // The middle two styles can fall loose or gather into a low bun.
        const auto shape = (seed >> 16) & 3;
        bob = !hat && f.gown && shape == 0;
        raised = !hat && f.gown && shape == 3;
        loose = !hat && f.gown && (bob || (!raised && !(seed & (1u << 18))));
        swept = !hat && (f.gown ? shape == 1 : cut == 2);
        lift = hat ? 0 : cut == 3 ? 5.f : cut == 0 ? .6f : -1.f;
        part =
            direction * (f.gown ? 0.035f + 0.119f * ((seed >> 22) & 3) : 0.27f + 0.09f * ((seed >> 24) & 3));
        if (swept)
            part = direction * .49f;
        phase = (seed >> 24) * (2 * kPi / 256);
        temple = (f.gown ? 1.2f : 3.1f) + 1.15f * ((seed >> 19) & 3);
        length = loose ? 811 + 6.0f * ((seed >> 14) & 3) : (cropped ? 889 : 877);
        if (bob) {
            lift = -2.5f;
            length = 862 + 2.f * ((seed >> 14) & 3);
        } else if (raised) {
            lift = 5.5f;
            temple += 2.5f;
        }
    }

    float hairline(float a) const {
        const float t = std::abs(a);
        const float peak = (swept ? 0 : 2.1f) * soft((a + 0.12f * direction) / 0.34f, 0);
        const float sweep = swept ? (face.gown ? 9.f : 11.f) * soft((a + direction * .42f) / .89f, 0) : 0;
        const float recess = temple * soft((t - 0.71f) / 0.41f, 0);
        const float fringe = (face.gown ? 943
                              : cropped ? 948
                                        : 945) +
                             lift + recess - peak - sweep + 1.5f * std::sin(a * 5 + phase) +
                             2.0f * soft((a - part) / 0.21f, 0);
        const float templeLine = glm::mix(fringe, 917.0f, ramp(0.69f, 1.34f, t));
        const float sideburn = (face.gown ? 6.7f : 13.0f) * soft((t - 1.26f) / 0.215f, 0);
        const float tips =
            (loose ? 3.42f : 1.f) * (2.0f * std::sin(9 * a + phase) + 0.87f * std::sin(19 * a - phase)) +
            (loose ? 10.f * std::sin(4 * a + phase) + 11.f * soft((t - 2.08f) / .41f, 0) : 0);
        const float wisps = 0.60f * std::sin(26 * a + phase) + 0.36f * std::sin(41 * a);
        if (bob) {
            const float jaw = length - 10 * soft((t - 1.72f) / .65f, 0);
            return glm::mix(templeLine - .35f * sideburn + wisps, jaw + .17f * tips, ramp(1.08f, 1.62f, t));
        }
        return glm::mix(templeLine - sideburn + wisps, length + tips,
                        ramp(loose ? 1.68f : 1.65f, loose ? 2.03f : 2.22f, t));
    }

    // Use the *skin* section for the buried root and the fine tips in
    // front of it. The wider, tilted crown has its own centre and radius.
    Vec3 forehead(float a, float z, float offset) const {
        const Vec3 section = skull(z);
        const float c = std::cos(a), s = std::sin(a);
        const float y = radius(face, section, z) * s;
        const float x = glm::mix(section.y, section.x, .5f * (c + 1)) + ramp(0, .6f, c) * face.contour(y, z);
        return {x + offset * c, y + offset * s, z - 5.7f * ramp(930, 985, z)};
    }

    // Follow a comb stroke out from the part, then around the temple.
    // The crest leans to the full side, and settles at the occiput.
    Vec3 scalp(float a, float v) const {
        const float z = glm::mix(hairline(a), 985.0f, std::sin(v * kPi * 0.5f));
        const float high = ramp(930, 985, z);
        const float front = ramp(1.98f, 0.50f, std::abs(a));
        const float stroke = std::sin(v * kPi) * ramp(0, 0.25f, v);
        const float parting = a - part;
        const float wave = std::sin(11 * a + phase + 5 * v);
        const float sway = 0.045f * std::sin(8 * v + phase + a * 3);
        const float comb = (std::tanh(parting * 5.7f) - direction * 0.38f) * front;
        const float angle = a + stroke * ((cropped ? 0.23f : 0.49f) * comb + sway);
        const auto row = skull(loose ? std::max(897.0f, z) : z);
        const float taper = loose ? ramp(897, 846, z) : 0;
        const float ripple =
            wave + 0.49f * std::cos(22 * a - 7 * v + phase) + 0.19f * std::sin(41 * a + 7 * v);
        const float crest = soft((parting + direction * 0.24f) / 0.72f, (v - 0.41f) / 0.60f);
        const float groove = soft(parting / 0.145f, v / 0.93f);
        const float rise = (cropped ? 2.85f : 5.6f) + (cropped ? 0.72f : 1.45f) * ripple +
                           (cropped ? 2.1f : 5.5f) * crest - (cropped ? 1.4f : 4.7f) * groove;
        const float roots = ramp(0, loose && z < 890 ? 0.032f : 0.18f, v);
        const float volume = glm::mix(-0.72f, covered ? 1.43f : rise, roots);
        const float tilt = std::clamp((z - 937) / 48, 0.0f, 1.0f);
        const float offset = volume * std::sqrt(1 - tilt * tilt);
        const float fall = loose ? ramp(925, 842, z) : 0;
        const float drift = std::sin(3 * a + phase + z * .082f);
        const float depth = (row.x - row.y) * 0.5f + offset + 6 * taper + fall * (4 * drift + 2 * ripple);
        const float span = row.z + offset + 7 * taper + fall * (3.8f * drift + 2 * ripple);
        const float back = ramp(922, 886, z);
        const float tuck = loose ? 6 + 4 * taper + 1.8f * wave : 0;
        float x = (row.x + row.y) * 0.5f + depth * std::cos(angle) - back * tuck - 3.1f * high;
        float y = span * std::sin(angle) - 2.0f * direction * high + 3 * fall * direction;
        if (bob && z < 942) {
            // Sweep behind the lobe, then turn the last two rows back
            // under the jaw. Keep the front edge clear of the earrings.
            const float side = ramp(942, 909, z) * ramp(1.02f, 1.36f, std::abs(a));
            const float curl = ramp(894, 850, z), hem = ramp(.057f, 0, v);
            const float ear = soft((z - 882) / 44, (std::abs(a) - 1.48f) / 1.06f);
            const float width = 51 + 3.5f * soft((z - 894) / 48, 0) - 6 * curl - 10 * hem + .85f * ripple;
            x = glm::mix(x, (56 + 1.4f * ripple - 7 * hem) * std::cos(angle) - 2 + 7 * curl - 12 * ear, side);
            y = glm::mix(y, width * std::sin(angle) + direction, side);
        }
        const float crown = glm::mix(volume, cropped ? 2.1f : raised ? 7.2f : 4.5f, ramp(0.70f, 1, v));
        const float top = z + crown * tilt - 5.7f * high;
        if (covered)
            return {x - 5.6f * ramp(28, 55, x), y, top};
        const float root = ramp(.13f, 0, v) * ramp(bob ? 1.08f : 1.43f, bob ? .95f : 1.24f, std::abs(a));
        if (root > 0)
            return glm::mix(Vec3(x, y, top), forehead(a, z, -.96f), root);
        return {x, y, top};
    }

    void pigments(core::Image& atlas) const {
        const auto byte = [](float n) { return static_cast<u8>(std::clamp(n, 0.0f, 255.0f)); };
        const auto pixel = [&](Vec3 c) { return core::Rgba8{byte(c.x), byte(c.y), byte(c.z), 255}; };
        for (u32 y = 64; y < 160; ++y) {
            const float v = (y + 0.5f - 68) / 86;
            for (u32 x = 0; x < atlas.width(); ++x) {
                auto& p = atlas.at(x, y);
                if (x < 42) {
                    // Warmth of the helix, recess of the concha and lobe.
                    const float a = (x + 0.5f - 21) / 18;
                    const float b = (y + 0.5f - 112) / 39;
                    const float bowl = soft((a - 0.12f) / 0.78f, (b + 0.10f) / 0.60f);
                    const float rim = soft((std::sqrt(a * a + b * b) - 0.79f) / 0.31f, 0);
                    p = pixel(face.skin * Vec3(0.95f, 0.87f, 0.83f) * (0.93f + 0.11f * rim - 0.41f * bowl));
                    continue;
                }
                const float a = ((x + 0.5f - 47) / 453 - 0.5f) * 2 * kPi;
                // Follow the two main ridges of the sculpt. Fibres in a
                // lock catch different amounts of light along its length.
                const float wave = std::sin(11 * a + phase + 5 * v);
                const float ridge = std::cos(22 * a - 7 * v + phase);
                const float strand = x + 1.32f * wave + .63f * std::cos(31 * a - 9 * v);
                const float fine = .135f * std::sin(2.21f * strand) + .083f * std::sin(1.15f * strand + v);
                const float lock = .118f * wave + .068f * ridge + .057f * std::cos(.39f * strand + phase);
                const float root = ramp(0.04f, 0.38f, v);
                const float partLine = soft((a - part) / 0.078f, v / 0.77f);
                const float tone = .77f + .20f * root + fine + lock - .13f * partLine;
                Vec3 c = face.hair * tone + Vec3(14, 11, 8) * ramp(.045f, .26f, lock + fine);
                // Fine grey strands start at the temples in a swept updo.
                if (face.gown && swept && !loose) {
                    const float streak = soft((std::abs(a) - .98f) / .61f, (v - .21f) / .62f);
                    c = glm::mix(c, Vec3(196, 187, 172) * tone, streak * (.51f + 1.5f * fine));
                }
                const float edge = 0.064f + fine * 0.29f + lock * 0.14f;
                const float fringe = ramp(edge + 0.061f, edge - 0.073f, v) * ramp(1.6f, 0.82f, std::abs(a));
                c = glm::mix(c, face.skin, 0.71f * fringe + 0.18f * partLine);
                p = pixel(c);
            }
        }
        for (u32 j = 327; j < kEyeRow; ++j) {
            const float z = skinHeight(j);
            const auto section = skull(z);
            for (u32 i = 193; i < 483; ++i) {
                const float y = (i + 0.5f - 338) * (104.0f / 348);
                if (std::abs(y) > section.z * 0.98f)
                    continue;
                const float a = std::asin(y / section.z);
                const float h = z - hairline(a);
                const float wisp = std::sin(0.59f * i + phase + a * h) + std::cos(1.71f * i - 0.7f * h);
                const float fade = ramp(-2.62f, 3.84f, h + 1.33f * wisp) * ramp(1.47f, 1.14f, std::abs(a));
                auto& p = atlas.at(i, j);
                const float shadow = ramp(-6.91f, 1.37f, h);
                p = pixel(glm::mix(Vec3(p.r, p.g, p.b) * (1 - .12f * shadow), face.hair, .78f * fade));
            }
        }
    }
};

void hairstyle(Actor& actor, const Face& face, u32 variant) {
    const Hair hair(face, variant, hasHeadwear(actor.rig.costume.style));
    hair.pigments(actor.surface.picture);
    shell(actor, 27, 144, [&](float u, float v) {
        const float a = (u - 0.5f) * 2 * kPi;
        return Sample{hair.scalp(a, v),
                      {(47 + 453 * u) / 512, (68 + 86 * v) / 512},
                      .79f - .075f * ramp(.05f, .31f, v)};
    });
    if (hair.covered)
        return;
    // A side part has a short fringe. Taper the ends independently and
    // comb the bases into the crown. The free tips skim the forehead.
    if (hair.swept) {
        for (int k = 0; k < 9; ++k) {
            const float seed = hair.phase + k * 2.11f;
            shell(
                actor, 12, 3,
                [&](float u, float t) {
                    const float width = (.025f + .016f * std::cos(seed)) * std::sin(kPi * (.025f + .94f * t));
                    const float end = -hair.direction * (.20f + .077f * k);
                    const float a = glm::mix(end, hair.part * .72f, t) + (2 * u - 1) * width;
                    const float v = .033f + t * (.48f + .11f * std::sin(seed));
                    auto p = hair.scalp(a, v);
                    p.z -= (2.54f + 1.69f * std::cos(seed)) * ramp(.38f, 0, t);
                    const float depth = (1 - square(2 * u - 1)) * (1.33f + .51f * std::sin(seed));
                    p.x = std::max(p.x, plane(face, p.y, p.z)) +
                          (.04f + depth * ramp(.0f, .12f, t)) * ramp(1, .33f, t);
                    return Sample{p, {(268 + k * 11 + u * 6) / 512, (84 + t * 43) / 512}, .69f};
                },
                false);
        }
    }
    // Small overlapping sweeps follow the same comb stroke as the scalp.
    // Taper both edges under the cap and let a few ends escape at the nape.
    for (float side : {-1.f, 1.f}) {
        for (int k = 0; k < (hair.loose ? 17 : 10); ++k) {
            const bool longLock = k >= 10;
            const bool layer = longLock && hair.bob;
            const float root = side * (layer      ? 1.46f + .217f * (k - 10)
                                       : longLock ? 1.91f + .149f * (k - 10)
                                                  : .147f * k + .09f);
            const float seed = hair.phase + 2.41f * k + side;
            // Keep the longer layers of the bob behind the ear. At the
            // temples a few tapered ends fall free of the main sweep.
            const bool wisp =
                (!hair.swept && (k == 1 || k == 4)) || k == 6 || (!hair.bob && (k == 7 || k == 8));
            const float end = longLock ? .42f : (hair.cropped ? .42f : .66f) + .115f * std::cos(seed);
            shell(
                actor, 11, 4,
                [&](float u, float t) {
                    // The shorter layers stop on the turned edge of the bob.
                    const float v = t * end + (layer ? .047f : 0);
                    const float spread = .84f + .16f * std::sin(seed + 5 * t);
                    const float edge = wisp ? .048f : .015f;
                    const float width = (longLock ? .104f
                                         : wisp   ? .049f
                                                  : .078f) *
                                        spread * std::sin(kPi * (edge + (.975f - edge) * t));
                    const float bend = wisp ? .062f * std::sin(seed + 7 * t) : .046f * std::sin(t * 5 + seed);
                    const float a = root + (2 * u - 1) * width + bend;
                    auto p = hair.scalp(a, v);
                    const float middle = 1 - square(2 * u - 1);
                    const float volume = layer      ? 1.65f
                                         : longLock ? 2.9f
                                                    : (hair.cropped ? 1.14f : 2.08f) + .46f * std::cos(seed);
                    const float elevation = (middle * volume - .31f) * std::sin(kPi * t);
                    p += elevation * Vec3(std::cos(a), std::sin(a), (longLock ? .46f : 1.34f) * t);
                    const float drop = layer      ? 2 + 1.2f * std::sin(seed)
                                       : longLock ? 8 + 5 * std::sin(seed)
                                       : wisp     ? (k >= 6 ? 4.9f : 3.15f) + 1.37f * std::sin(seed)
                                                  : 0;
                    p.z -= drop * ramp(.26f, 0, t);
                    if (wisp && t < .27f) {
                        const float z = glm::mix(hair.hairline(a), 985.f, std::sin(v * kPi * .5f)) -
                                        drop * ramp(.26f, 0, t);
                        const auto tip = hair.forehead(a, z, .29f + middle * (.21f + 4.5f * t));
                        p = glm::mix(p, tip, ramp(.27f, .09f, t));
                    }
                    const float row = v + (wisp ? .14f : .062f);
                    const float roughness = .69f - .047f * middle * std::cos(seed + 4 * t);
                    return Sample{
                        p, {(273.5f + a * (453 / (2 * kPi))) / 512, (68 + 86 * row) / 512}, roughness};
                },
                false);
        }
    }
    if (!face.gown || hair.loose)
        return;

    // The coiled chignon sits low against the nape. Its grooves spiral
    // into a tucked centre instead of terminating in a spherical cap.
    shell(actor, 18, 48, [&](float u, float v) {
        const float a = u * 2 * kPi;
        const float turn = v * kPi;
        const float r = std::sin(turn) * (1 + 0.059f * std::sin(7 * a - 6 * turn));
        const float y = 26 * r * std::cos(a) + 2.0f * hair.direction;
        const float z = 913 + 24 * r * std::sin(a);
        const float x =
            -54 - 24 * std::cos(turn) + 6 * soft(v / 0.14f, 0) - 0.87f * std::sin(7 * a - 6 * turn) * r;
        return Sample{{x, y, z}, {0.25f + 0.43f * u + 0.16f * v, 0.16f + 0.13f * v}, 0.71f};
    });
}
} // namespace

void buildFace(Actor& actor, bool skirt, u32 variant, Vec3 skin, Vec3 hair, const ResidentArt* art,
               u32 tile) {
    const Face face(skirt, variant, skin, hair);
    paintAtlas(actor.surface.picture, face, art, tile);
    portrait(actor, face);
    for (float side : {-1.0f, 1.0f}) {
        eye(actor, face, side);
        ear(actor, side);
    }
    hairstyle(actor, face, variant);
}

void animateEyes(BonePalette& bones, const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    // The neck transform is already included in Head. Its palette slot
    // is now the closed mandible until a speaking overlay is applied.
    bones[Neck] = bones[Head];
    using Pose = data::MonsterPose;
    const double time = std::max(0.0, seconds);
    const auto phase = static_cast<float>(std::min(1.0, time / std::max(0.1f, duration)));
    float blink = 0, gaze = 0;
    if (pose == Pose::Dead || pose == Pose::Dying) {
        blink = pose == Pose::Dead ? 1.0f : ramp(0.06f, 0.37f, phase);
    } else if (pose == Pose::Hit) {
        blink = ramp(0.01f, 0.14f, phase) * ramp(0.58f, 0.26f, phase);
    } else if (pose == Pose::Standing || pose == Pose::Walking || pose == Pose::Fidget) {
        const auto seed = rig.variant * 2654435761u;
        const float rate = 0.88f + 0.24f * static_cast<float>(seed & 255) / 255;
        const float first = 0.92f + 1.78f * static_cast<float>(seed >> 24) / 255;
        const float t = static_cast<float>(std::fmod(time * rate, 11.5));
        // The closing stroke is faster than the return. Vary the intervals
        // without accumulating per-frame state or locking to the walk.
        for (float start : {first, first + 3.83f, first + 6.61f}) {
            const float age = t - start;
            blink += ramp(0, 0.078f, age) * ramp(0.234f, 0.10f, age);
        }
        const auto glance = [t](float start, float end) {
            return ramp(start, start + 0.092f, t) * ramp(end + 0.11f, end, t);
        };
        const float side = seed & 0x8000u ? 1.0f : -1.0f;
        gaze = side *
               (1.38f * glance(first - 0.57f, first - 0.06f) - 1.16f * glance(first + 1.54f, first + 2.46f) +
                1.42f * glance(first + 4.54f, first + 5.25f) - 1.06f * glance(first + 7.17f, first + 8.14f));
    }
    bones[Tip] = glm::translate(bones[Head], Vec3(0, gaze * rig.height / 1000, 0));
    if (blink > 0)
        eyelid::lower(bones[Tip], rig.height, blink * kBlinkAngle);
}
} // namespace mm6r::assets
