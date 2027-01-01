#include "mm6r/assets/actor.h"

#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "actor_lids.h"
#include "actor_neck.h"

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
    float flush, stubble;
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
        flush = (skirt ? .62f : .48f) + static_cast<float>((seed >> 14) & 7) * .055f;
        stubble = skirt ? 0.f : .34f + static_cast<float>((seed >> 8) & 7) * .085f;
        beard = !skirt && (id % 3 != 1);
        constexpr std::array<Vec3, 6> colours{Vec3(104, 97, 67), Vec3(85, 60, 42),  Vec3(83, 93, 89),
                                              Vec3(78, 88, 104), Vec3(105, 79, 52), Vec3(69, 49, 34)};
        iris = colours[seed % colours.size()];
    }

    // The upper apex lies nasal to the pupil, the lower one towards the temple.
    // At rest the upper lid covers the top of the iris, whereas the lower one
    // only touches its edge. Raising both margins gives a permanent squint.
    Vec2 aperture(float e) const {
        const float t = e / kEyeWidth;
        const float span = std::max(0.0f, 1 - t * t);
        const float axis = kEyeHeight + slant * e - .29f - .42f * square(t);
        const float height = lid * span * (1 + .21f * t * t);
        return {axis + height * (1.f - .32f * t), axis - height * (.96f + .25f * t)};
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
        // The pad falls away slowly towards the jaw. A short lower slope
        // would leave a shelf under the eye and a hollow beneath it.
        float d = (3.4f + .9f * cheek) * soft((y - 24) / 27, (z - 897) / (z < 897 ? 33 : 23));
        d -= 4.0f * soft(e / 21, (z - kEyeHeight) / 10.4f);
        d -= .85f * soft((e + 6) / 8, (z - kEyeHeight) / 8);
        d += (gown ? 1.75f : 2.72f) * soft(e / 22, (z - brow(lateral)) / 10);
        // The lower orbital rim rises under the outer lid. The shallow
        // trough beside the nose slopes down and out into the cheek.
        d += .30f * soft((e - 3) / 14, (z - 904.5f - .12f * e) / 7.5f);
        d -= .36f * soft((e + 4) / 11, (z - 901.8f + .32f * e) / 6.6f);
        // The cheekbone continues towards the ear and blends into the
        // cheek below. Broader jaws carry more of that volume downwards.
        d += (.72f + .26f * cheek) * soft((y - 33) / 20, (z - 899) / 25);
        d -= (.42f - .08f * jaw) * soft((y - 30) / 20, (z - 880) / 26);
        d += 1.8f * soft((y - 6) / 12, (z - 918) / 16);
        // A continuous bridge, tip, both wings of the nose and philtrum.
        d += 6.4f * soft(y / (bridge + 1.8f), (z - nose - 10) / 32);
        d += tip * soft(y / (bridge + 3.84f), (z - nose) / 14.58f);
        d += 2.78f * soft((y - 6) / 8.25f, (z - nose + 2) / 8.72f) - 1.1f * soft(y / 3.6f, (z - 881) / 7);
        d += 2.6f * soft(y / (mouth * 1.8f), (z - 875) / 16);
        // The cheek rests against the muzzle along a shallow fold, from
        // the wing of the nose down past the corner of the mouth.
        const float fold = y - mouth - 3.2f + .5f * (z - 874);
        d -= (gown ? .36f : .54f) * soft(fold / 4.2f, (z - 879) / 12);
        d += (gown ? .42f : .50f) * soft((fold - 6.2f) / 7, (z - 881) / 12);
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
        const float blush = soft((y - 25) / 25, (z - 894) / 23);
        shade(Vec3(191, 77, 69), blush * (gown ? 0.36f : 0.24f));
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

// Coordinates within one portrait, before addressing the 4 by 2 sheet.
// The centre lines of the eyes, nose and mouth need not coincide.
struct Landmark {
    float u, v, halfWidth;
};
struct Portrait {
    Landmark eyes, nose, lips;
};

Vec2 extraPortrait(u32 slot, const Face& face, float lateral, float z) {
    constexpr std::array<Portrait, 8> marks{{
        {{.5005f, .2165f, .2992f}, {.5109f, .5952f, .0850f}, {.5130f, .8489f, .2356f}},
        {{.5002f, .2063f, .2944f}, {.5110f, .5899f, .0872f}, {.5096f, .8377f, .2401f}},
        {{.5077f, .2153f, .2731f}, {.5122f, .6019f, .0880f}, {.5130f, .8828f, .2108f}},
        {{.5079f, .2153f, .2933f}, {.5175f, .5607f, .0951f}, {.5231f, .8331f, .2458f}},
        {{.4999f, .1939f, .2896f}, {.5094f, .5641f, .0919f}, {.5107f, .8185f, .2266f}},
        {{.5026f, .1939f, .2832f}, {.5142f, .5706f, .0981f}, {.5164f, .8253f, .2322f}},
        {{.5065f, .1984f, .2793f}, {.5179f, .5621f, .1019f}, {.5152f, .8140f, .2334f}},
        {{.5138f, .2029f, .2945f}, {.5164f, .5390f, .1137f}, {.5186f, .8343f, .2458f}},
    }};
    const auto& [eyes, nose, lips] = marks[slot];
    const float y = std::abs(lateral);
    const float scale = face.gown ? .01595f : .01546f;
    const float zn = face.nose - 4.2f;
    const float smile = face.smile(lateral);
    const float eye = ramp(898, 909, z) * ramp(930, 923, z);
    const float bridge = ramp(902, zn, z) * ramp(17, 6, y);
    // Extend along the jaw. Returning to the eye scale below the lower lip
    // would fold the colour back on itself on the longer faces.
    const float mouth = ramp(zn, smile + 2, z) * ramp(28, face.mouth, y);
    float u = glm::mix(.5f + lateral * .0141f, eyes.u + lateral * eyes.halfWidth / face.eye, eye);
    u = glm::mix(u, nose.u + lateral * (nose.halfWidth / 6) * (1 - .045f * (face.bridge - 8.4f)), bridge);
    u = glm::mix(u, lips.u + lateral * lips.halfWidth / face.mouth, mouth);
    float v = eyes.v + (kEyeHeight - z) * scale;
    v += bridge * (nose.v - (eyes.v + (kEyeHeight - zn) * scale));
    v += ramp(911, 921, z) * ramp(928, 923, z) * (face.brow(lateral) - 920.5f) * .011f;
    v = glm::mix(v, lips.v + (smile - z) * .0157f / face.fullness, mouth);
    return {u, v};
}

Vec2 basePortrait(u32 tile, const Face& face, float lateral, float z, float eyelid, float brow) {
    const float y = std::abs(lateral);
    const bool woman = tile < 4;
    const float centre = woman ? 0.229f : 0.213f;
    const float eyeSpan = (tile % 4 == 3 ? 0.272f : 0.261f);
    const float bridge = ramp(880, 892, z) * ramp(904, 895, z);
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
    return {u, v};
}

Vec3 portraitTexel(const core::Image& atlas, u32 tile, float x, float t) {
    const auto p =
        atlas.at(static_cast<u32>((tile % 4 + std::clamp(x, 0.012f, 0.988f)) * atlas.width() / 4),
                 static_cast<u32>((tile % 8 / 4 + std::clamp(t, 0.012f, 0.988f)) * atlas.height() / 2));
    return Vec3(p.r, p.g, p.b);
}

// The source tiles stop on the cheek and halfway down the chin. Average
// the skin just inside that margin, on the right, centre and left, so its
// tone and any stubble can continue to the ear and around the jaw.
using MarginTones = std::array<Vec3, 3>;
MarginTones marginTones(const core::Image& atlas, u32 tile, const Face& face, float z) {
    MarginTones tones{};
    for (std::size_t k = 0; k < tones.size(); ++k) {
        const float across = 23.5f * (static_cast<float>(k) - 1);
        // The centre stays below the lower lip on every mouth shape. The
        // sides stay below the lids, whose lashes would otherwise draw a
        // dark band to the ear. Average enough rows to lose single pores.
        const float height = k == 1 ? 865.8f : std::clamp(z, 870.f, 894.f);
        const float step = k == 1 ? .73f : 1.7f;
        Vec3 sum(0);
        for (int j = -3; j <= 3; ++j) {
            for (int i = -1; i <= 1; ++i) {
                const float y = across + 1.7f * i, h = height + step * j;
                const float eyelid = ramp(898, 909, h) * ramp(921, 912, h);
                const float brow = ramp(911, 921, h) * ramp(928, 923, h);
                const auto uv = tile < 8 ? basePortrait(tile, face, y, h, eyelid, brow)
                                         : extraPortrait(tile - 8, face, y, h);
                sum += portraitTexel(atlas, tile, uv.x, uv.y);
            }
        }
        tones[k] = sum / 21.f;
    }
    return tones;
}

Vec3 complexion(const core::Image& atlas, u32 tile, const Face& face, const MarginTones& margin,
                float lateral, float z, float grain) {
    const float y = std::abs(lateral);
    const float eyelid = ramp(898, 909, z) * ramp(921, 912, z);
    const float brow = ramp(911, 921, z) * ramp(928, 923, z);
    const auto uv = tile < 8 ? basePortrait(tile, face, lateral, z, eyelid, brow)
                             : extraPortrait(tile - 8, face, lateral, z);
    const float u = uv.x, v = uv.y;
    // Extend bare skin at the temples, forehead and jaw. Never sample the
    // adjacent tile, even at the atlas seam.
    const float cover = ramp(.498f, .353f + .049f * (eyelid + brow), std::abs(u - .5f)) *
                        ramp(-.015f, .075f, v) * ramp(.995f, .88f, v);
    const auto read = [&](float x, float t) { return portraitTexel(atlas, tile, x, t); };
    const float warmth = 0.035f * soft((y - 16) / 19, (z - 936) / 18);
    const float under = 0.21f * ramp(862, 846, z);
    const auto skin = face.skin * (0.96f + warmth + grain * 0.061f - 0.13f * ramp(30, 48, y) - under);
    const float patchU = 0.18f + 0.13f * std::sin(0.10f * lateral + 0.07f * z);
    const auto cheek = read(patchU, 0.52f + 0.12f * std::cos(0.18f * z - 0.07f * lateral));
    // Carry pores and the very shallow horizontal folds above the brow
    // into the unpainted forehead, fading them out towards the temples.
    const float forehead = soft(lateral / 37, (z - 934) / 16);
    const float bow = z - 934 - 1.91f * square(y / 25) + .58f * std::sin(.32f * lateral + face.lean);
    const float wrinkle = (line(bow, .61f) + .63f * line(bow - 3.78f, .73f)) -
                          .55f * (line(bow + .88f, .67f) + .63f * line(bow - 2.9f, .78f));
    const float contrast = tile == 6 || tile == 10 || tile == 14 ? .15f : face.gown ? .036f : .072f;
    Vec3 side = glm::mix(skin, cheek, .20f) * (1 + .047f * grain - forehead * contrast * wrinkle);
    const auto local = glm::mix(margin[1], margin[lateral < 0 ? 0 : 2], ramp(0, 23.5f, y));
    side = glm::mix(side, local * (1 + .068f * grain - under), .68f * ramp(928, 890, z) * ramp(54, 32, y));
    Vec3 colour = glm::mix(side, read(u, v), cover);
    // The nostrils and vermilion in the tiles already carry some shading.
    // Avoid doubling the hard edge at the turn underneath the alar wing.
    const float wing = soft((y - 5.6f) / 6.1f, (z - face.nose + 2.2f) / 5.4f);
    colour = glm::mix(colour, face.skin * Vec3(.75f, .60f, .58f), .24f * wing);
    // Blood shows through the thin skin of the cheeks and nose. Shaved
    // follicles cool the jaw and upper lip, leaving the vermilion alone.
    const float flush = .85f * soft((y - 24) / 22, (z - 893) / 23) + .8f * soft(y / 12, (z - face.nose) / 12);
    colour *= glm::mix(Vec3(1), Vec3(1.035f, .935f, .922f), face.flush * std::min(1.f, flush));
    if (face.stubble > 0) {
        const float beardLine = 868 + .5f * y;
        const float shaved =
            std::max(ramp(beardLine + 7, beardLine - 5, z) * ramp(58, 40, y), soft(y / 17, (z - 881) / 7));
        const float mouth = soft(y / (face.mouth * 1.15f), (z - face.smile(lateral)) / 6.4f);
        colour *= glm::mix(Vec3(1), Vec3(.89f, .935f, .985f), face.stubble * shaved * (1 - mouth));
    }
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
    // The fold unfolds towards the brow during a blink. Keep the dark
    // edge in the source portrait out of that moving strip.
    const float mask = along * ramp(5.1f, 2.25f, std::max(upper, lower));
    const float taper = ramp(9.4f, 3.5f, std::abs(e));
    const float fold = 1.38f + .94f * taper + .23f * (face.arch - 2.5f);
    const float crease = .15f * line(upper - fold, .93f) * ramp(-9, -4, e);
    const float rim = .092f * line(lower - .58f, .62f) * taper;
    const float roll = .067f * soft(e / 9, (upper - 1.12f) / 1.21f);
    Vec3 lid = face.skin * Vec3(.85f, .762f, .748f) * (1 - crease + rim + roll + .103f * grain);
    const float duct = ramp(-4, -8, e);
    lid = glm::mix(lid, face.skin * Vec3(.81f, .51f, .48f),
                   (.43f + .38f * duct) * line(lower - .12f, .55f + .34f * duct));
    // A fine, tapered lash line stays attached to the moving rim. Let
    // the pink inner corner show through where the lashes run out.
    const float lashes = line(upper - .22f, (face.gown ? .96f : .78f) + .16f * grain);
    lid = glm::mix(lid, face.skin * .17f, lashes * (.88f + grain * .18f) * ramp(-8, -2, e));
    return glm::mix(base, lid, mask);
}

Vec2 irisOffset(const Face& face, float side, float e, float z) {
    return {e + .20f + side * face.lean * .58f, z - kEyeHeight - .15f};
}

Vec3 eyeColour(const Face& face, float side, float e, float z, float grain) {
    const auto gap = face.aperture(e);
    const auto offset = irisOffset(face, side, e, z);
    const float h = offset.y;
    const float r = glm::length(offset);
    const float angle = std::atan2(h, offset.x);
    // Let fibres bend away from the pupil. Vary the transition into the
    // limbus without distorting the round pupil or outlining the whole iris.
    const float wave = std::sin(7 * angle + .7f * r) + .42f * std::sin(13 * angle - r);
    const float fibres = std::sin(23 * angle + wave - .91f * r) + .54f * std::sin(37 * angle + 2.1f * r);
    const float edge = r + .09f * wave + .08f * grain;
    const auto pigment = glm::mix(face.iris * Vec3(1.37f, 1.06f, .75f), face.iris, ramp(1.52f, 2.52f, edge));
    Vec3 iris = pigment * (1.13f - .095f * h + .098f * fibres + .17f * grain);
    iris *= 1 - .44f * ramp(2.92f, 3.68f, edge);
    iris = glm::mix(Vec3(12, 10, 13), iris, ramp(1.32f, 1.62f, r));

    // The upper lid shades the globe. Keep the tear duct warm, but leave
    // the white beside the iris light enough to show where the eye looks.
    const float corner = ramp(4.1f, 9.f, std::abs(e));
    Vec3 sclera = glm::mix(Vec3(203, 199, 192), Vec3(167, 139, 130), corner);
    sclera = glm::mix(sclera, Vec3(162, 91, 83), ramp(-6.15f, -8.1f, e));
    const float shade = .94f - .38f * ramp(3.84f, -.35f, gap.x - z) - .12f * ramp(1.52f, 0, z - gap.y);
    return glm::mix(iris, sclera, ramp(3.32f, 4.03f, edge)) * shade;
}

void paintAtlas(core::Image& image, const Face& face, const ResidentArt* art, u32 tile) {
    const auto size = image.width();
    const auto* portrait = art ? (tile < 8 ? &art->faces : &art->extraFaces) : nullptr;
    const auto byte = [](float c) { return static_cast<u8>(std::clamp(c, 0.0f, 255.0f)); };
    u32 random = 49;
    for (u32 j = 5 * size / 16; j < size; ++j) {
        const float z = skinHeight(j);
        MarginTones margin{};
        if (portrait && !portrait->empty() && j < kEyeRow)
            margin = marginTones(*portrait, tile, face, z);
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
                c = portrait && !portrait->empty() ? complexion(*portrait, tile, face, margin, y, z, grain)
                                                   : face.paint(y, z, grain);
                const float e = std::abs(y) - face.eye;
                if (std::abs(e) < 12 && std::abs(z - kEyeHeight) < 10)
                    c = lidColour(face, c, e, z, grain);
            }
            image.at(i, j) = {byte(c.x), byte(c.y), byte(c.z), 255};
        }
    }

    // The throat mirrors left to right. Average the two jaw margins so
    // a pore or stray whisker on one side cannot extend down the neck.
    for (u32 x = 16; x < 164; ++x) {
        const float angle = ThroatBand::angleAt(x);
        const float c = std::cos(angle);
        const ThroatBand band(angle, face.gown);
        Vec3 rim(0);
        for (const float side : {-46.f, 46.f}) {
            const auto uv = skinUv(side, band.contact) * 512.f;
            for (u32 j = 0; j < 3; ++j) {
                for (u32 i = 0; i < 3; ++i) {
                    const auto pixel =
                        image.at(static_cast<u32>(uv.x) + i - 1, static_cast<u32>(uv.y) + j - 1);
                    rim += Vec3(pixel.r, pixel.g, pixel.b);
                }
            }
        }
        rim /= 18.f;
        for (u32 y = 288; y < 384; ++y) {
            const float z = band.height(y);
            random = random * 1664525u + 1013904223u;
            const float grain = static_cast<float>(random >> 8) / 16777216.f - .5f;
            const float bend = z - 4 * (1 - c);
            const float fold =
                soft((bend - 826) / 2.7f, angle / 1.6f) + .76f * soft((bend - 837) / 2.1f, angle / 1.3f);
            const float tendon = soft((angle - .56f - .022f * (z - 823)) / .38f, (z - 837) / 26);
            const auto base = face.skin * (.945f - .1f * ramp(825, 799, z) - .032f * fold + .022f * tendon);
            const float shade = .084f * soft((z - band.contact + 4) / 20, (angle - 1.28f) / 1.38f);
            const auto skin = glm::mix(base, rim, .94f * ramp(band.contact - 21, band.contact, z)) *
                              (1 + .078f * grain - shade);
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
    ActorMaterial material = ActorMaterial::Default;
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
            const auto [p, uv, r, blink, jaw, material] = point(u, static_cast<float>(j) / rows);
            const auto k = static_cast<u32>(m.positions.size());
            m.positions.push_back(p * scale);
            m.uvs.push_back(uv);
            m.normals.emplace_back(0.f);
            actor.skin.push_back(blink > 0 ? Binding{Tip, Head, 1 - blink, r, 0}
                                 : jaw > 0 ? Binding{Neck, Head, 1 - jaw, r, 0}
                                           : Binding{Head, Head, 0, r, 0});
            actor.skin.back().material = material;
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

// Spread the width of the jaw up into the cheek. Confined to the mandible,
// it turns into a step above the mouth on broad jaws with flat cheekbones.
float radius(const Face& face, Vec3 row, float z) {
    return row.z + .62f * face.jaw * soft((z - 872) / 42, 0) + face.cheek * soft((z - 900) / 28, 0);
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

// The globe faces forward even on a broad skull. A shallow eyeball
// with a steeper corneal cap keeps the iris round in three-quarter
// views. Let only the white of the eye wrap back into the socket.
float globe(const Face& face, float e, float z) {
    const float apex = plane(face, face.eye, kEyeHeight) - .32f;
    const float slope = plane(face, face.eye - .5f, kEyeHeight) - plane(face, face.eye + .5f, kEyeHeight);
    const float h = z - kEyeHeight;
    const float cap = soft(e / 5.9f, h / 5.9f);
    const float cornea = apex + .033f * e - .036f * (e * e + h * h) - .37f * (1 - cap);
    const float span = 1 - square(e / kEyeWidth);
    const float tilt = glm::mix(.25f, slope + .033f, std::max(0.f, span));
    const float rim = plane(face, face.eye + e, kEyeHeight) - 2.24f + span * (1.52f + e * tilt);
    return glm::mix(cornea, rim - .033f * h * h, ramp(2.4f, 6.9f, std::abs(e)));
}

// Full cheeks and wide-set eyes carry the sculpted skin through the globe
// above the lower lid. Measure that overlap within the opening and sink the
// skin behind it. The clearance allows for the coarser triangles of the face.
// Fade out over the lower lid before its fixed root, and sooner above the
// upper margin so the fold keeps its shape.
float socketRecess(const Face& face, Vec3 p) {
    const float e = std::abs(p.y) - face.eye;
    const float across = ramp(9.3f, 6.8f, std::abs(e));
    // The back of the skull spans the same lateral coordinates.
    if (p.x <= 0 || across <= 0)
        return 0;
    const auto gap = face.aperture(e);
    const float open = std::clamp(p.z, gap.y, gap.x);
    const float fade = p.z < open ? ramp(4.8f, .5f, open - p.z) : ramp(1.4f, 0, p.z - open);
    if (fade <= 0)
        return 0;
    const float skin = plane(face, p.y, open) + face.contour(p.y, open);
    return across * fade * std::max(0.f, skin - globe(face, e, open) + .6f);
}

float mandible(const Face& face, Vec3 p) {
    const float y = std::abs(p.y);
    const float arc = std::max(0.f, 1 - square(y / face.mouth));
    const float lip = arc * (.34f + .66f * arc);
    const float chin = .86f * ramp(36, 18, y);
    const float below = std::min(874.f, face.smile(p.y)) - p.z;
    return ramp(18, 47, p.x) * glm::mix(lip, chin, ramp(2, 10, below));
}

// Keep UVs and jaw weights on the original sections. Carry the same
// relief into the temples under the short locks and sideburns.
Vec3 facialRelief(const Face& face, Vec3 p) {
    const float y = std::abs(p.y);
    if (y > 14 && p.z < 912) {
        // An elliptical section is as full beside the chin as below the
        // ear. Draw the body of the mandible in ahead of its angle and
        // leave the throat contact behind it alone. Spend the whole height
        // of the cheek on this taper so no edge forms along either end.
        p.y *= 1 - .055f * ramp(0, 34, p.x) * ramp(14, 36, y) * ramp(912, 866, p.z);
    }
    if (p.z < 869) {
        // Round the turn under the chin without moving the throat contact.
        const float turn = ramp(847, 848.5f, p.z) * ramp(856, 849, p.z);
        const float tip = (.42f + .17f * face.chin) * soft(y / 17, (p.z - 860) / 9);
        p.x += ramp(37, 46, p.x) * (1.64f * turn - tip);
    }
    return p;
}

void portrait(Actor& actor, const Face& face) {
    // Two matching rings meet along the vermilion border. Keep their
    // endpoints coincident beyond the mouth, even with the jaw open.
    constexpr int meridians = 104;
    constexpr int lowerRows = 19;
    // The upper shell starts at the mouth. The lower shell ends there.
    const auto upperSeam = actor.surface.positions.size();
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
            // The brow and nose carry more oil than the cheeks.
            const float oil = std::min(1.f, soft(across / 17, (p.z - 938) / 19) +
                                                soft(across / 10, (p.z - face.nose - 7) / 21));
            const float roughness = .66f - .068f * wet - .05f * oil * (1 - wet) + .30f * underside;
            auto at = facialRelief(face, p);
            at.x -= socketRecess(face, p);
            return Sample{at, skinUv(across, p.z),           roughness,
                          0,  lower ? mandible(face, p) : 0, ActorMaterial::Skin};
        });
    }
    const auto lowerSeam = actor.surface.positions.size() - (meridians + 1);
    // Continue the skin normals across the doubled ring at the cheeks
    // and nape. Keep a sharper crease where the lips meet.
    for (int i = 0; i <= meridians; ++i) {
        const auto p = actor.surface.positions[lowerSeam + i] * (1000 / actor.rig.height);
        const float blend = p.x < 27 ? 1 : ramp(.67f, 1.f, std::abs(p.y) / face.mouth);
        auto& lower = actor.surface.normals[lowerSeam + i];
        auto& upper = actor.surface.normals[upperSeam + i];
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
            // Beyond the corners the lining must stay behind the tapered cheek.
            const Vec3 point = facialRelief(face, p) + Vec3(section.x, 0, section.y) * span;
            return Sample{point, {(330 + 16 * u) / 512, (455 + 42 * v) / 512}, .79f, 0, section.z * jaw};
        },
        false);
    for (int i = -4; i < 4; ++i) {
        const float step = face.mouth * .221f, centre = (i + .5f) * step;
        shell(actor, 4, 12, [&](float u, float v) {
            const float a = u * 2 * kPi;
            const float w = .99f - .085f * square(1 - v);
            const float y = centre + w * step * .58f * std::sin(a);
            const float edge = 872.92f + .90f * square(y / face.mouth) + .08f * std::sin(3.f * i);
            const float z = glm::mix(edge, std::max(edge + .04f, face.smile(y) + .65f), v);
            const float x = plane(face, y, 874) + face.contour(y, 874) - 4.23f + w * std::cos(a);
            return Sample{{x, y, z}, {(338 + 9 * y / face.mouth) / 512, (509 - 7 * v) / 512}, .66f};
        });
    }
}

void eye(Actor& actor, const Face& face, float side) {
    const auto travel = [](float x, float z) {
        return std::max(1.0f, (x - kLidPivot.x) * std::sin(kBlinkAngle) +
                                  (z - kLidPivot.z) * (1 - std::cos(kBlinkAngle)));
    };
    // Only the exposed segment of the globe needs triangles. Extend its
    // cut edge under both lid margins so it stays covered in profile.
    const auto first = actor.surface.normals.size();
    shell(
        actor, 9, 28,
        [&](float u, float v) {
            const float e = side * (2 * u - 1) * kEyeWidth;
            const auto gap = face.aperture(e);
            const float z = glm::mix(gap.y - 0.40f, gap.x + 0.40f, v);
            const float x = globe(face, e, z) - 0.66f * ramp(0.09f, 0, std::min(v, 1 - v));
            // Tip also closes the eye. Limit travel at the lower margin,
            // but stop increasing it above the centre so the top of the
            // pupil cannot shear sideways ahead of the optical axis.
            const float clearance = std::min(z, kEyeHeight) - gap.y;
            const float gaze =
                ramp(8.3f, 3.1f, std::abs(e)) * std::clamp(.92f * clearance / travel(x, z), 0.f, .38f);
            return Sample{{x, side * (face.eye + e), z}, eyeUv(side, e, z), .27f, gaze, 0,
                          ActorMaterial::Cornea};
        },
        false);

    // Centre a steeper optical dome on the moving iris. Turn each axis
    // slightly inward and spread the reflection over the flatter sclera.
    // Keep the actual globe flush against the sliding lids.
    for (auto i = first; i < actor.surface.normals.size(); ++i) {
        const auto p = actor.surface.positions[i] * (1000 / actor.rig.height);
        const auto offset = irisOffset(face, side, side * p.y - face.eye, p.z);
        const float r = glm::length(offset);
        const auto optical = glm::normalize(Vec3(3.8f, side * (offset.x - .18f), offset.y));
        auto& n = actor.surface.normals[i];
        n = glm::normalize(glm::mix(n, optical, ramp(6.f, 3.f, r)));
        actor.skin[i].roughness += .19f * ramp(2.4f, 4.f, r);
    }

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
                // Rest the upper margin over the iris, retaining the two
                // corners and the full opening of narrower eyes.
                const float arch = std::max(0.f, 1 - square(e / kEyeWidth));
                const float hood = upper ? .5f * (face.lid - 2.28f) * arch : 0;
                const float z = (upper ? gap.x : gap.y) - hood + direction * p.x;
                const float join = ramp(upper ? 2.5f : 0.13f, upper ? 4.4f : 4.6f, p.x);
                const float cover = (1 - join) * ramp(10.2f, 8.7f, std::abs(e));
                const float socket = plane(face, y, z) + face.contour(y, z);
                // Recess the fixed root so the closing plate does not
                // inherit a steep downward normal from the brow ridge.
                const float tuck =
                    upper ? (face.gown ? .85f : 1.25f) * soft((p.x - 4.4f) / 1.6f, e / 9.5f) : 0;
                // The upper plate folds back beneath its hood. The softer
                // lower lid rounds out below the narrow wet margin.
                const float fold = upper ? -.24f * soft(e / 9, (p.x - 2.13f) / 1.12f)
                                         : .34f * soft((e - 1.1f) / 10, (p.x - 1.4f) / 1.7f);
                const float edge = globe(face, e, z) + p.y * (upper ? 1 : .49f) + fold;
                const float x = glm::mix(socket - .32f - tuck, edge, cover);
                const float closure = (gap.x - hood - gap.y + .27f) / travel(x, z);
                const float weight = upper ? std::clamp(closure, 0.0f, 1.0f) * cover : 0;
                // Unfold skin from the crease, never from the eyebrow above it.
                const float sample = upper ? z + hood - .68f * cover * ramp(.66f, 2.94f, p.x) : z;
                const float wet = cover * ramp(.74f, 0, p.x) * (upper ? .05f : .08f);
                return Sample{{x, y, z}, skinUv(y, sample), .57f - wet, weight};
            },
            false);
    }
}

void ear(Actor& actor, const Face& face, float side) {
    const auto centre = actor.surface.normals.size();
    constexpr std::size_t sides = 32;
    // Broader at the top, with the lobe tucked forward around the earring.
    shell(actor, 17, sides, [&](float u, float v) {
        const float angle = u * 2 * kPi;
        const float a = v * std::cos(angle), b = v * std::sin(angle) * side;
        const float x = 3 + (7.5f + 1.16f * b) * a - 2.38f * b - 0.52f * b * b;
        const float z =
            900 + 15.6f * b - 1.4f * a + 1.65f * ramp(-.44f, .86f, b) - .42f * ramp(-.42f, -.81f, b);
        // The antihelix forks above the concha. Let the rim roll back
        // into the head at the front and flatten into the lobe below.
        const float rim = soft((v - 0.81f) / 0.26f, 0) * ramp(-0.82f, -0.38f, b);
        const float stem = soft((a + .39f - .24f * b - .88f * b * b) / .36f, (b + .05f) / .69f);
        const float upper = soft((a + .42f - .41f * b) / .31f, (b - .38f) / .53f);
        const float lower = soft((b - .26f + .34f * a) / .24f, (a - .04f) / .55f);
        const float fold = stem + (.85f * upper + .64f * lower) * ramp(.09f, .29f, b);
        const float tragus = soft((a - 0.52f) / 0.32f, (b + 0.18f) / 0.32f);
        const float bowl = soft((a - 0.1f) / 0.54f, (b + 0.09f) / 0.51f);
        // Carry the lower end of the fold around the bowl, leaving a
        // notch in front. Merge it into the lobe above the piercing.
        const float antitragus = soft((a + .13f) / .37f, (b + .41f + .13f * a) / .24f);
        const float lobe = soft(a / .84f, (b + .77f) / .67f);
        // The back edge flares above the bowl and turns in before the lobe.
        const float helix = ramp(.04f, -.62f, a) * ramp(-.80f, -.48f, b);
        // Seat the bowl and tragus on this cheekbone. Leave the back
        // rim and the pierced lobe on their original silhouette.
        const float wall = facialRelief(face, {x, radius(face, skull(z), z), z}).y;
        const float root = ramp(-.72f, -.39f, b) * ramp(-.80f, -.10f, a);
        const float base = glm::mix(44.8f - .54f * (x - 3), wall + 1.58f - .25f * (x - 3), root);
        const float y = base + 2.37f * rim * (1 - .65f * ramp(.30f, .85f, a)) + 2.2f * fold + 1.7f * tragus +
                        1.32f * antitragus + 3.5f * lobe - 1.09f * bowl - 10.55f * ramp(.80f, 1, v) +
                        helix * (1.72f * b - 1.78f * b * b - .72f);
        const float roll = .92f * rim - 2.7f * ramp(0.83f, 1, v) + .68f * fold - .28f * tragus;
        return Sample{{x + roll, side * y, z}, {(21 + 18 * a) / 512, (112 + 39 * b) / 512}, .66f, 0, 0,
                      ActorMaterial::Skin};
    });
    // The central fan has no circumferential tangent at its pole.
    auto* normals = actor.surface.normals.data() + centre;
    Vec3 normal(0);
    for (std::size_t i = 0; i < sides; ++i)
        normal += normals[sides + 1 + i];
    std::fill_n(normals, sides + 1, glm::normalize(normal));
}

// The cap follows the individual cranial sections. Its first row lies
// just inside the skin. Tint the last few rows of skin with fine roots
// in the same coordinates as the actual hairline.
struct Hair {
    const Face& face;
    bool loose, cropped, covered, swept, bob, raised, split, brushed;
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
        split = swept && loose;
        brushed = !hat && (raised || cropped);
        lift = hat ? 0 : cut == 3 ? 5.f : cut == 0 ? .6f : -1.f;
        part =
            direction * (f.gown ? 0.035f + 0.119f * ((seed >> 22) & 3) : 0.27f + 0.09f * ((seed >> 24) & 3));
        if (swept)
            part = direction * (split ? .085f : f.gown ? .58f : .40f);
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
        // A centre part has two falls. A side part has one longer arc.
        float sweep = 0;
        if (swept) {
            const float fall = split       ? 6.3f * soft((std::abs(a - part) - .46f) / .57f, 0)
                               : face.gown ? 5.5f * soft((a + direction * .22f) / .77f, 0)
                                           : 10.5f * soft((a + direction * .42f) / .86f, 0);
            const float side = (face.gown ? 9.f : 11.f) * soft((a + direction * .42f) / .89f, 0);
            sweep = glm::mix(side, fall, ramp(1.04f, .79f, t));
        }
        const float recess = temple * soft((t - 0.71f) / 0.41f, 0);
        const float fringe = (face.gown ? 943
                              : cropped ? 948
                                        : 945) +
                             lift + recess - peak - sweep + 1.5f * std::sin(a * 5 + phase) +
                             2.0f * soft((a - part) / 0.21f, 0);
        // Round the corner above the sideburn, then hollow out the
        // outline over the ear. Leave the lining of a helmet alone.
        const float corner =
            covered || bob ? 0 : 2.6f * soft((t - 1.04f) / .16f, 0) + 3.4f * soft((t - 1.50f) / .27f, 0);
        const float templeLine = glm::mix(fringe, 917.0f, ramp(0.69f, 1.34f, t)) + corner;
        const float sideburn = (face.gown ? 6.7f : covered ? 13.f : 10.5f) * soft((t - 1.26f) / .215f, 0);
        const float tips =
            (loose ? 3.42f : 1.f) * (2.0f * std::sin(9 * a + phase) + 0.87f * std::sin(19 * a - phase)) +
            (loose ? 10.f * std::sin(4 * a + phase) + 11.f * soft((t - 2.08f) / .41f, 0) : 0);
        const float wisps = .60f * std::sin(26 * a + phase) + .36f * std::sin(41 * a) +
                            (covered ? 0 : .87f * std::sin(15 * a + phase) * ramp(1.02f, .72f, t));
        if (bob) {
            const float jaw = length - 10 * soft((t - 1.72f) / .65f, 0);
            return glm::mix(templeLine - .35f * sideburn + wisps, jaw + .17f * tips, ramp(1.08f, 1.62f, t));
        }
        return glm::mix(templeLine - sideburn + wisps, length + tips,
                        ramp(loose ? 1.68f : 1.65f, loose ? 2.03f : 2.22f, t));
    }

    float strokeDirection(float a) const {
        const float pivot = swept ? glm::mix(direction * .49f, part, ramp(1.1f, .74f, std::abs(a))) : part;
        const float flow = std::tanh((a - pivot) * 5.7f) - direction * .38f;
        if (brushed)
            return glm::mix(flow, -.16f * direction, ramp(1.12f, .62f, std::abs(a)));
        return split ? flow + .38f * direction * ramp(1.12f, .54f, std::abs(a)) : flow;
    }

    // Use the *skin* section for the buried root and the fine tips in
    // front of it. The wider, tilted crown has its own centre and radius.
    Vec3 forehead(float a, float z, float offset) const {
        const Vec3 section = skull(z);
        const float c = std::cos(a), s = std::sin(a);
        const float y = radius(face, section, z) * s;
        const float x = glm::mix(section.y, section.x, .5f * (c + 1)) + ramp(0, .6f, c) * face.contour(y, z);
        const auto p = facialRelief(face, {x, y, z - 5.7f * ramp(930, 985, z)});
        return p + Vec3(offset * c, offset * s, 0);
    }

    // A broad lock has a rounded back and a narrow crease. Displace
    // both the sculpt and its fibres along the same winding boundary.
    struct Lock {
        float drift, wave, ridge;
    };
    Lock lockAt(float a, float v) const {
        const float drift = .043f * std::sin(3 * a + phase + 4 * v) + .025f * std::cos(7 * a - phase - 5 * v);
        const float turn = 11 * (a + drift) + phase;
        return {drift, std::sin(turn), std::sin(2 * turn + 1.1f) + .37f * std::sin(3 * turn - phase)};
    }

    // Follow a comb stroke out from the part, then around the temple.
    // The crest leans to the full side, and settles at the occiput.
    Vec3 scalp(float a, float v) const {
        // Let the short irregularities at the edge die out before the
        // locks turn sideways. Otherwise neighbouring rows can cross.
        const float frontBand = covered ? 0 : ramp(1.13f, .86f, std::abs(a));
        const float riseAtTemple = std::max(0.f, lift) + (face.gown ? 0.f : 6.f);
        const float level = 951.f + riseAtTemple * ramp(.75f, .42f, v);
        const float start = glm::mix(hairline(a), level, frontBand * ramp(.015f, .25f, v));
        const float z = glm::mix(start, 985.0f, std::sin(v * kPi * 0.5f));
        const float high = ramp(930, 985, z);
        const float front = ramp(1.98f, 0.50f, std::abs(a));
        const float stroke = std::sin(v * kPi) * ramp(0, .25f + .11f * frontBand, v);
        const float parting = a - part;
        const auto lock = lockAt(a, v);
        const float sway = 0.045f * std::sin(8 * v + phase + a * 3);
        const float comb = strokeDirection(a) * front;
        // Gather the sides behind the ear. Turn the top rows together
        // into a whorl so the fibres don't meet in a radial fan.
        const float gather = (raised  ? .48f
                              : loose ? .20f
                                      : .31f) *
                             std::sin(a) * ramp(1.06f, 1.91f, std::abs(a));
        const float whorl = .62f * direction * ramp(.43f, .98f, v);
        const float angle = a + stroke * ((cropped ? .23f : .49f) * comb + sway) +
                            (covered ? 0 : stroke * gather * ramp(908, 937, z) + whorl);
        const auto row = skull(loose ? std::max(897.0f, z) : z);
        const float taper = loose ? ramp(897, 846, z) : 0;
        const float ripple = lock.wave + .48f * lock.ridge;
        // Lift both banks of a centre part. A tied crown rises further
        // back, with the smaller ridges drawn smooth under tension.
        const float bank = split ? std::abs(parting) - .41f : parting + direction * .24f;
        const float crest = soft(bank / (split ? .48f : .72f), (v - .41f) / .60f);
        const float groove = soft(parting / .145f, v / .93f);
        const float peak = cropped ? 2.1f : !swept ? 5.5f : split ? 6.6f : face.gown ? 3.f : 8.2f;
        // Keep the folds shallow over the brow, where deep ones read as
        // moulded clumps. Long hair hangs in its full locks below the ear.
        const float fold = (cropped ? .72f : 1.45f) * (1 - .30f * ramp(902, 926, z));
        float rise =
            (cropped ? 2.85f : 5.6f) + fold * ripple + peak * crest - (cropped ? 1.4f : 4.7f) * groove;
        if (brushed) {
            const float dome = raised ? 6.f + 5.7f * soft((v - .55f) / .56f, 0) : 2.35f;
            rise = glm::mix(rise, dome + .64f * ripple, ramp(921, 943, z) * .88f);
        }
        // Keep a continuous bed under the part and over the high side
        // of the tilted skull, even between two short locks.
        const float bed = ramp(.32f, .54f, v) * (cropped ? 3.65f : 5.2f);
        rise = std::max(rise, std::max(bed, 2.35f * frontBand));
        const float sideLift = ramp(.91f, 1.63f, std::abs(a)) * ramp(912, 941, z);
        rise += sideLift * (cropped ? 1.05f : 2.3f) * (.86f + .56f * lock.wave);
        const float roots = ramp(0, loose && z < 890 ? 0.032f : 0.18f, v);
        const float volume = glm::mix(-0.72f, covered ? 1.43f : rise, roots);
        const float tilt = std::clamp((z - 937) / 48, 0.0f, 1.0f);
        const float offset = volume * std::sqrt(1 - tilt * tilt);
        const float fall = loose ? ramp(925, 842, z) : 0;
        const float drift = std::sin(3 * a + phase + z * .082f);
        const float depth = (row.x - row.y) * 0.5f + offset + 6 * taper + fall * (4 * drift + 2 * ripple);
        const float span = row.z + offset + 7 * taper + fall * (3.8f * drift + 2 * ripple);
        const float back = ramp(922, 886, z);
        const float tuck = loose ? 6 + 4 * taper + 1.8f * lock.wave : 0;
        // A short crop has less depth to spare over the parietal ridge.
        const float lean =
            high * (1 - .52f * frontBand * ramp(.38f, .06f, v)) * (cropped && !covered ? .60f : 1.f);
        float x = (row.x + row.y) * 0.5f + depth * std::cos(angle) - back * tuck - 3.1f * lean;
        float y = span * std::sin(angle) - 2.0f * direction * lean + 3 * fall * direction;
        if (bob && z < 942) {
            // Sweep behind the lobe, then turn the last two rows back
            // under the jaw. Keep the front edge clear of the earrings.
            const float side = ramp(942, 909, z) * ramp(1.02f, 1.36f, std::abs(a));
            const float curl = ramp(894, 850, z), hem = ramp(.057f, 0, v);
            const float ear = soft((z - 882) / 44, (std::abs(a) - 1.48f) / 1.06f);
            const float width = 51 + 3.5f * soft((z - 894) / 48, 0) - 6 * curl - 10 * hem + .85f * ripple;
            x = glm::mix(x, (56 + 1.4f * ripple - 7 * hem) * std::cos(angle) - 2 + 7 * curl - 12 * ear, side);
            y = glm::mix(y, width * std::sin(angle) + direction, side);
            const float behindEar = ramp(921, 907, z) * ramp(876, 893, z) * soft((x - 3) / 22, 0);
            y = glm::mix(y, std::copysign(37.5f, y), behindEar);
        }
        const float crown = glm::mix(volume, cropped ? 2.1f : raised ? 10.6f : 4.5f, ramp(0.70f, 1, v));
        const float top = z + crown * tilt - 5.7f * high;
        if (covered)
            return {x - 5.6f * ramp(28, 55, x), y, top};
        const float root = ramp(.13f, 0, v) * ramp(bob ? 1.08f : 1.43f, bob ? .95f : 1.24f, std::abs(a));
        if (root > 0)
            return glm::mix(Vec3(x, y, top), forehead(a, z, -.96f), root);
        return {x, y, top};
    }

    void pigments(core::Image& atlas, u32 variant) const {
        const auto byte = [](float n) { return static_cast<u8>(std::clamp(n, 0.0f, 255.0f)); };
        const auto pixel = [&](Vec3 c) { return core::Rgba8{byte(c.x), byte(c.y), byte(c.z), 255}; };
        // V follows a comb stroke. Keep a fibre's dye along that stroke,
        // with slower variations between neighbouring groups of three.
        std::array<float, 453> dyes;
        for (auto& dye : dyes) {
            variant = variant * 1664525u + 1013904223u;
            dye = static_cast<float>(variant >> 8) / 8388608.f - 1;
        }
        const auto strandAt = [&](float u, u32 period = 453) {
            const auto i = static_cast<u32>(u);
            return std::lerp(dyes[i % period], dyes[(i + 1) % period], u - i);
        };
        // Height gained per unit of V at the edge of the cap. It turns the
        // length of a loose end into texels, whatever the cut.
        std::array<float, 453> rise;
        for (std::size_t i = 0; i < rise.size(); ++i) {
            const float a = ((static_cast<float>(i) + .5f) / 453 - .5f) * 2 * kPi;
            rise[i] = .5f * kPi * std::max(18.f, 985 - hairline(a));
        }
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
                // Wrap the gutters as well as the vertices at the nape.
                const float column = static_cast<float>((x + 453 - 47) % 453);
                const float a = ((column + .5f) / 453 - .5f) * 2 * kPi;
                // Both scales of fibre repeat over one turn. Break the
                // highlights up along the lock and lose fine contrast
                // as the fibres converge at the whorl.
                const auto lock = lockAt(a, v);
                const float strand = column + 453 + (453 / (2 * kPi)) * lock.drift + .42f * lock.ridge;
                const float fibre = strandAt(strand);
                const float group = strandAt(strand / 3 + 37, 151);
                const float detail = 1 - .68f * ramp(.72f, 1, v);
                const float fine = (.19f * fibre + .125f * group) * detail;
                const float crease = ramp(-.52f, -.98f, lock.wave);
                const float relief = (.084f * lock.wave + .047f * lock.ridge - .12f * crease) * detail;
                const float root = ramp(.035f, .32f, v);
                const float partLine = brushed ? 0 : soft((a - part) / .064f, v / .81f);
                const float tone = .76f + .20f * root + fine + relief - .17f * partLine;
                const float glint = soft((v - .43f - .29f * group - .12f * lock.wave) / .49f, 0);
                const float tips = ramp(.20f, .95f, fibre + .23f * group) * detail * (1 - .74f * crease);
                Vec3 c = face.hair * tone + Vec3(27, 23, 18) * tips * (.21f + .79f * glint);
                // Fine grey strands start at the temples in a swept updo.
                if (face.gown && swept && !loose) {
                    const float streak = soft((std::abs(a) - .98f) / .61f, (v - .21f) / .62f);
                    c = glm::mix(c, Vec3(196, 187, 172) * tone, streak * (.51f + 1.5f * fine));
                }
                const float edge = (covered ? .064f : .078f) + .044f * fibre + .024f * group;
                const float fringe = ramp(edge + .048f, edge - .055f, v) * ramp(1.65f, .94f, std::abs(a));
                c = glm::mix(c, face.skin, (covered ? .71f : .20f) * fringe + .13f * partLine);
                p = pixel(c);
                // End the cap in separate tapered strands instead of one
                // moulded rim. Roots lie buried in the skin up to a V of
                // .05, whereas the hem of long hair hangs free. Keep the
                // outer gutter opaque beside the cloth panel above it.
                if (covered || y < 66)
                    continue;
                const float around = std::abs(a);
                const float hem = bob ? ramp(1.02f, 1.45f, around) : loose ? ramp(1.50f, 1.90f, around) : 0;
                const float crop = glm::mix(6.5f, 4.2f, ramp(.86f, 1.38f, around));
                const float reach = glm::mix(crop, bob ? 4.5f : 11.f, hem);
                const float uneven = .31f * group + .29f * fibre + .07f * lock.wave;
                const float comb = std::clamp(.5f + uneven, 0.f, 1.f);
                const float end =
                    .05f * (1 - hem) + reach * square(comb) / rise[static_cast<std::size_t>(column)];
                p.a = byte(255 * (.5f + 78 * (v - end)));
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
                const float root = hairline(a);
                const float h = z - root + 5.7f * ramp(930, 985, root);
                if (h < -7)
                    continue;
                // Follow the part with small groups of hairs. Only a few
                // fine strands continue below the denser band of roots.
                const float strand = i - h * (.71f * strokeDirection(a) - .21f * std::sin(a));
                const float tuft = strandAt(strand * .22f + 168);
                const float fibre = strandAt(strand + .58f * tuft);
                const float band = ramp(-1.55f, 4.55f, h + 1.36f * tuft + 1.48f * fibre);
                const float tips = ramp(-3.6f - 1.7f * ramp(.47f, 1.18f, std::abs(a)), .7f, h + tuft);
                const float fade = glm::mix(band, 1.f, .53f * tips * ramp(.23f, .87f, fibre)) *
                                   ramp(1.37f, 1.13f, std::abs(a));
                auto& p = atlas.at(i, j);
                const float shadow = ramp(-5.85f, 1.37f, h);
                const auto roots = face.hair * (.82f + .13f * fibre + .08f * tuft);
                p = pixel(glm::mix(Vec3(p.r, p.g, p.b) * (1 - .13f * shadow), roots, .87f * fade));
            }
        }
    }
};

void hairstyle(Actor& actor, const Face& face, u32 variant) {
    const Hair hair(face, variant, hasHeadwear(actor.rig.costume.style));
    hair.pigments(actor.surface.picture, variant);
    shell(actor, 27, 144, [&](float u, float v) {
        const float a = (u - 0.5f) * 2 * kPi;
        return Sample{hair.scalp(a, v),
                      {(47 + 453 * u) / 512, (68 + 86 * v) / 512},
                      .79f - .075f * ramp(.05f, .31f, v),
                      0,
                      0,
                      ActorMaterial::Hair};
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
                    // Keep the secondary locks on the comb stroke instead of
                    // pulling all nine across the part to the same point.
                    const float width = .052f + .013f * std::cos(seed);
                    const float side = hair.split ? (k % 2 ? 1.f : -1.f) : -hair.direction;
                    const float end = side * (hair.split ? .24f + .128f * (k / 2) : .20f + .077f * k);
                    const float drift = (.068f * std::sin(seed + 3 * t) - side * .09f) * t;
                    const float fibre = (2 * u - 1) * width;
                    const float across = fibre * (.36f + .64f * std::sin(kPi * t));
                    float a = end + drift + across;
                    // Taper the free edge and carry the comb stroke to the
                    // forehead instead of dropping straight from the cap.
                    if (t == 0)
                        a -= .25f * across + hair.strokeDirection(end) * (.022f + .004f * std::sin(seed));
                    const float v = .033f + t * (.48f + .11f * std::sin(seed));
                    auto p = hair.scalp(a, v);
                    const float middle = 1 - square(2 * u - 1);
                    const float lift = middle * (1.13f + .29f * std::sin(seed)) * square(std::sin(kPi * t));
                    p += glm::normalize(p - Vec3(0, 0, 935)) * (lift - .19f - .55f * ramp(.55f, .98f, t));
                    if (t < .22f) {
                        // Tuck the narrow ends up into the irregular band of roots.
                        const float z = glm::mix(hair.hairline(a), 985.f, std::sin(v * kPi * .5f)) + 2.35f -
                                        (1.72f + 1.12f * std::cos(seed)) * ramp(.20f, 0, t);
                        const auto tip = hair.forehead(a, z, -.38f + .64f * middle);
                        p = glm::mix(p, tip, ramp(.22f, 0, t));
                    }
                    // One U stays on the same fibre as the lock bends.
                    const Vec2 uv(273.5f + (end + fibre) * (453 / (2 * kPi)), 68 + 86 * v);
                    return Sample{p, uv / 512.f, .69f, 0, 0, ActorMaterial::Hair};
                },
                false);
        }
    }
    // Give short cuts a second layer behind the ears as well. Longer
    // styles already spend seven locks per side on the hem and nape.
    constexpr std::array<float, 10> shortCut{.09f, .28f, .50f, .72f, .91f, 1.08f, 1.22f, 1.96f, 2.33f, 2.76f};
    for (float side : {-1.f, 1.f}) {
        for (int k = 0; k < (hair.loose ? 17 : 10); ++k) {
            const bool longLock = k >= 10;
            const bool layer = longLock && hair.bob;
            const bool nape = !hair.loose && k >= 7;
            const float root = side * (!hair.loose ? shortCut[static_cast<std::size_t>(k)]
                                       : layer     ? 1.46f + .217f * (k - 10)
                                       : longLock  ? 1.91f + .149f * (k - 10)
                                                   : .147f * k + .09f);
            const float seed = hair.phase + 2.41f * k + side;
            // Keep the longer layers of the bob behind the ear. At the
            // temples a few tapered ends fall free of the main sweep.
            const bool wisp = (!hair.swept && (k == 1 || k == 4)) || k == 6 ||
                              (hair.loose && !hair.bob && (k == 7 || k == 8));
            const float end = longLock ? .42f : (hair.cropped ? .49f : .68f) + .115f * std::cos(seed);
            shell(
                actor, 11, 4,
                [&](float u, float t) {
                    // The shorter layers stop on the turned edge of the bob.
                    const float v = t * end + (layer ? .047f : 0);
                    const float spread = .84f + .16f * std::sin(seed + 5 * t);
                    const float breadth = nape ? .165f : longLock ? .104f : wisp ? .054f : .079f;
                    // The fringe runs out to a narrow tip on the forehead.
                    const float point = k < 6 ? .18f : .32f;
                    const float width = breadth * spread * glm::mix(point, 1.f, std::sin(kPi * t));
                    const float bend = (nape ? .10f : .052f) * std::sin(seed + 5 * t) -
                                       (wisp ? .048f * hair.strokeDirection(root) * square(1 - t) : 0);
                    const float strand = root + (2 * u - 1) * width + bend;
                    // The scalp spreads rapidly either side of the part.
                    // Narrow the lock there without moving its pigment sample.
                    const float fan =
                        k < 6 ? soft((root + bend - hair.part) / .44f, 0) * ramp(0, .30f, v) : 0;
                    const float a = strand - .50f * fan * (2 * u - 1) * width;
                    auto p = hair.scalp(a, v);
                    const float middle = 1 - square(2 * u - 1);
                    const float volume = layer      ? 1.65f
                                         : longLock ? 2.9f
                                         : nape     ? 2.54f
                                         : k < 6    ? (hair.cropped ? 1.25f : 1.7f) + .34f * std::cos(seed)
                                                    : (hair.cropped ? 1.47f : 2.3f) + .46f * std::cos(seed);
                    if (k < 6) {
                        const float taper = (.75f + .14f * std::sin(seed + 4 * t)) * (1 - .25f * fan);
                        const float tuck = .84f * ramp(.62f + .08f * std::sin(seed), .97f, t);
                        const float lift = (middle * volume * taper - .36f) * std::sin(kPi * t);
                        p += glm::normalize(p - Vec3(0, 0, 935)) * (lift - tuck);
                    } else {
                        const float elevation = (middle * volume - .31f) * std::sin(kPi * t);
                        p += elevation * Vec3(std::cos(a), std::sin(a), (longLock ? .46f : 1.34f) * t);
                    }
                    const float drop = layer      ? 2 + 1.2f * std::sin(seed)
                                       : longLock ? 8 + 5 * std::sin(seed)
                                       : nape     ? 3.5f + 2.5f * std::sin(seed)
                                       : wisp     ? (k >= 6 ? 2.85f : 1.64f) + .91f * std::sin(seed)
                                                  : 0;
                    p.z -= drop * ramp(.26f, 0, t) * (.68f + .32f * middle);
                    if (wisp && t < .27f) {
                        const float z = glm::mix(hair.hairline(a), 985.f, std::sin(v * kPi * .5f)) -
                                        drop * ramp(.26f, 0, t);
                        // Bury the margins in the skin, leaving a curved
                        // sliver visible instead of a triangular cut end.
                        const auto tip = hair.forehead(a, z, -.49f + middle * (.63f + 3.1f * t));
                        p = glm::mix(p, tip, ramp(.27f, .09f, t));
                    }
                    const float row = v + (k < 6 ? (wisp ? .085f : .018f) : wisp ? .14f : .062f);
                    const float roughness = .71f - .047f * middle * std::cos(seed + 4 * t);
                    const float fibre = root + (2 * u - 1) * breadth;
                    return Sample{
                        p,         {(273.5f + fibre * (453 / (2 * kPi))) / 512, (68 + 86 * row) / 512},
                        roughness, 0,
                        0,         ActorMaterial::Hair};
                },
                false);
        }
    }
    if (!face.gown || hair.loose)
        return;

    // The coiled chignon sits low against the nape. Its grooves spiral
    // into a tucked centre instead of terminating in a spherical cap.
    shell(actor, 18, 48, [&](float u, float v) {
        const float turn = v * kPi;
        const float a = u * 2 * kPi + (6.f / 7) * turn;
        const float r = std::sin(turn) * (1 + 0.059f * std::sin(7 * a - 6 * turn));
        const float y = 26 * r * std::cos(a) + 2.0f * hair.direction;
        const float z = 913 + 24 * r * std::sin(a);
        const float x =
            -54 - 24 * std::cos(turn) + 6 * soft(v / 0.14f, 0) - 0.87f * std::sin(7 * a - 6 * turn) * r;
        return Sample{{x, y, z},          {(47 + 453 * u) / 512, (84 + 64 * v) / 512}, .71f, 0, 0,
                      ActorMaterial::Hair};
    });
}

#include "actor_haircut.inc"
#include "actor_head.inc"
} // namespace

void buildFace(Actor& actor, bool skirt, u32 variant, Vec3 skin, Vec3 hair, const ResidentArt* art, u32 tile,
               ActorDetail detail) {
    const Face face(skirt, variant, skin, hair);
    if (art && art->head.fitted()) {
        const auto& portraits = tile < 8 ? art->faces : art->extraFaces;
        // The bilinear portrait sampler leaves a texel on each side of
        // a tile. An undersized sheet cannot provide those margins.
        const bool hasTiles = portraits.width() >= 12 && portraits.height() >= 6;
        AnatomicalHead head{actor,
                            art->head,
                            face,
                            hasTiles ? &portraits : nullptr,
                            tile,
                            variant,
                            hasHeadwear(actor.rig.costume.style),
                            detail == ActorDetail::Close ? 2u : 1u};
        head.build();
        return;
    }
    paintAtlas(actor.surface.picture, face, art, tile);
    portrait(actor, face);
    for (float side : {-1.0f, 1.0f}) {
        eye(actor, face, side);
        ear(actor, face, side);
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
