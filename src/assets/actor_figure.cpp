#include "mm6r/assets/actor.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>

#include "actor_neck.h"

namespace mm6r::assets {
void buildFace(Actor& actor, bool skirt, u32 variant, Vec3 skin, Vec3 hair, const ResidentArt* art, u32 tile,
               ActorDetail detail);
namespace {
constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
enum Cloth { Skin, Steel, Mail, Wood, Coat, Hem, Linen, Leather, Brass, Dark, Count };
constexpr u32 kSide = 64;
// Coat and Hem already have dedicated panels below the hair. Reuse
// their space for linen and leather, retaining the original ear UVs.
constexpr std::array<u32, Count + 1> swatches{0, 64, 88, 112, 128, 128, 128, 320, 448, 480, 512};

Vec2 swatch(Cloth material, float u, float v) {
    const float width = static_cast<float>(swatches[material + 1] - swatches[material]);
    return {(swatches[material] + width * (0.06f + 0.88f * u)) / 512, (0.08f + 0.84f * v) / 8};
}

float mirror(float x) {
    return std::abs(std::remainder(x, 2.0f));
}

Vec3 sample(const core::Image& front, float top, float bottom, Vec3 fallback) {
    Vec3 colour(0);
    int n = 0;
    for (u32 y = 0; y < front.height(); ++y) {
        const float t = static_cast<float>(y) / static_cast<float>(front.height());
        if (t < top || t > bottom)
            continue;
        for (u32 x = 0; x < front.width(); ++x) {
            const auto p = front.at(x, y);
            if (p.a >= 128 && std::max({p.r, p.g, p.b}) > 33) {
                colour += Vec3(p.r, p.g, p.b);
                ++n;
            }
        }
    }
    if (n == 0)
        return fallback;
    colour /= static_cast<float>(n);
    return colour * 1.36f - Vec3(colour.x + colour.y + colour.z) * 0.12f + fallback * 0.26f;
}

core::Image wardrobe(const core::Image& front, Vec3 skin, Vec3 hair, const ResidentArt* art, u32 variant,
                     Costume costume) {
    const auto cloth = sample(front, 0.245f, 0.407f, {45, 80, 99});
    const auto hem = sample(front, 0.605f, 0.83f, {39, 69, 99});

    const std::array<Vec3, Count> colours{
        skin, Vec3(107, 117, 122), Vec3(88, 92, 93), Vec3(102, 61, 36),  cloth,
        hem,  Vec3(192, 181, 160), Vec3(86, 55, 38), Vec3(157, 132, 88), Vec3(39, 29, 23)};
    core::Image result(512, 512);
    std::ranges::fill(result.pixels(), core::Rgba8{130, 83, 57, 255});
    const auto byte = [](float f) { return static_cast<u8>(std::clamp(f, 0.0f, 255.0f)); };
    const auto fabric = [art](u32 column, u32 row, float u, float v) {
        if (!art || art->fabrics.empty())
            return 1.0f;
        const auto& f = art->fabrics;
        const auto c = f.at(static_cast<u32>((column + 0.025f + u * 0.95f) * f.width() * 0.5f),
                            static_cast<u32>((row + 0.025f + v * 0.95f) * f.height() * 0.5f));
        const float light = (c.r + 2 * c.g + c.b) * 0.25f;
        return std::clamp(light / (row ? (column ? 74.0f : 173.0f) : (column ? 61.0f : 43.0f)), 0.37f, 1.82f);
    };
    // A wider strip keeps fine strands around the whole hairline.
    for (u32 y = kSide; y < kSide * 5 / 2; ++y) {
        for (u32 x = 0; x < result.width(); ++x) {
            const float u = static_cast<float>(x) / result.width(),
                        v = static_cast<float>(y - kSide) / (kSide * 1.5f);
            const auto c = hair * fabric(0, 0, u, 1 - v);
            result.at(x, y) = {byte(c.x), byte(c.y), byte(c.z), 255};
        }
    }
    u32 seed = 527;
    const auto grain = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return static_cast<float>(seed >> 16) / 65535.0f - 0.5f;
    };
    for (u32 i = 0; i < Count; ++i) {
        const u32 width = swatches[i + 1] - swatches[i];
        if (!width)
            continue;
        for (u32 y = 0; y < kSide; ++y) {
            const float v = static_cast<float>(y) / kSide;
            for (u32 x = 0; x < width; ++x) {
                const float u = static_cast<float>(x) / width;
                float dye = 0.89f + v * 0.13f;
                if (i == Steel)
                    dye = 0.91f + 0.12f * v + 0.035f * grain() + 0.025f * std::sin(12.6f * u + 1.5f * v);
                if (i == Wood)
                    dye = 0.86f + 0.1f * std::sin(31 * u + 2 * std::sin(4 * v)) + 0.13f * grain();
                if (i == Mail) {
                    const float dx = std::remainder(x / 6.f + 0.5f * std::floor(y / 4.f), 1.0f);
                    const float dy = std::remainder(y / 4.f - 0.5f, 1.0f);
                    dye = 0.46f +
                          0.7f * std::clamp(1 - std::abs(0.36f - std::sqrt(dx * dx + dy * dy)) * 5.1f, 0.f,
                                            1.f) -
                          0.31f * dy;
                }
                if (i == Linen) {
                    const float weave =
                        std::cos(2.53f * x + 0.36f * std::sin(1.0f * y)) * std::sin(2.15f * y);
                    dye = 0.81f + 0.18f * fabric(0, 1, u, v) + 0.047f * weave + 0.08f * grain();
                }
                if (i == Leather)
                    dye = 0.68f + 0.29f * fabric(1, 1, u, v) + 0.15f * grain();
                if (i == Brass)
                    dye *= 0.98f + 0.12f * grain();
                auto c = colours[i] * dye;
                if (i == Skin) {
                    if (x >= 54) {
                        const float edge = std::clamp((0.34f - v) * 4, 0.0f, 1.0f);
                        c = skin * 0.66f + Vec3(237, 172, 156) * 0.34f + Vec3(11, 22, 20) * edge;
                    } else {
                        c = skin * (0.78f + 0.27f * v + 0.034f * grain());
                    }
                }
                result.at(swatches[i] + x, y) = {byte(c.x), byte(c.y), byte(c.z), 255};
            }
        }
    }
    // The coat and hem have larger mirrored panels below the hair strip.
    constexpr std::array<Vec3, 6> dyes{Vec3(64, 85, 91), Vec3(111, 58, 46), Vec3(64, 79, 65),
                                       Vec3(83, 61, 73), Vec3(60, 74, 95),  Vec3(112, 81, 54)};
    // Saturated linings make rank legible at a distance. Keep the dye
    // independent of the resident identity and the metal stock.
    Vec3 tint = dyes[(variant / 13) % dyes.size()];
    if (costume.style != Outfit::Resident) {
        switch (costume.style) {
        case Outfit::Archer:
        case Outfit::Druid:
            tint = {54, 88, 57};
            break;
        case Outfit::Cleric:
            tint = {167, 152, 112};
            break;
        case Outfit::Monk:
        case Outfit::Worker:
            tint = {132, 95, 62};
            break;
        case Outfit::Thief:
            tint = {44, 47, 55};
            break;
        case Outfit::Sorcerer:
        case Outfit::Noble:
            tint = {85, 55, 104};
            break;
        case Outfit::Guard:
        case Outfit::Merchant:
        case Outfit::Barbarian:
            tint = {129, 51, 40};
            break;
        default:
            tint = {55, 80, 122};
            break;
        }
        tint = glm::mix(tint, Vec3(157, 106, 57), 0.15f * std::min(2u, costume.rank));
    }
    // Leave 96 rows between the cloth panels for the exposed neck. Fingers
    // keep their narrow strip down the left edge of all three panels.
    for (u32 row = 0; row < 2; ++row) {
        for (u32 j = 0; j < 128; ++j) {
            const float v = static_cast<float>(j) / 128;
            for (u32 i = 0; i < 164; ++i) {
                const float u = static_cast<float>(i) / 164;
                const float thread = fabric(1, 0, u, v);
                const auto base = row ? hem * 0.36f + tint * 0.46f : cloth * 0.24f + tint * 0.77f;
                // A close-fitting wool panel shows more of its nap than the
                // coarse pattern in the source swatch, especially in sunlight.
                const float dye = costume.style == Outfit::Resident ? .795f + .165f * thread + .05f * grain()
                                                                    : .68f + .28f * thread + .095f * grain();
                const auto c = base * dye;
                result.at(i, (row ? 384 : 160) + j) = {byte(c.x), byte(c.y), byte(c.z), 255};
            }
        }
    }
    return result;
}

struct Section {
    float z, depth, width;
    float x = 0, y = 0;
};

// A profile can follow a shifting centre line. Interpolate each section
// in height so a garment and the trim sewn to it share the same tangent.
template <std::size_t N>
Section profile(const std::array<Section, N>& shape, float z) {
    std::size_t i = 1;
    while (i + 1 < N && shape[i].z < z)
        ++i;
    const auto& a = shape[i - 1];
    const auto& b = shape[i];
    const auto& prev = i > 1 ? shape[i - 2] : a;
    const auto& next = i + 1 < N ? shape[i + 1] : b;
    const float f = std::clamp((z - a.z) / (b.z - a.z), 0.0f, 1.0f);
    const auto value = [&](float Section::* field) {
        const float start = (b.*field - prev.*field) * (b.z - a.z) / (b.z - prev.z);
        const float end = (next.*field - a.*field) * (b.z - a.z) / (next.z - a.z);
        return a.*field + (b.*field - a.*field) * f * f * (3 - 2 * f) +
               f * (1 - f) * ((1 - f) * start - f * end);
    };
    return {z, value(&Section::depth), value(&Section::width), value(&Section::x), value(&Section::y)};
}

float ramp(float from, float to, float x) {
    const auto f = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return f * f * (3 - 2 * f);
}

float ridge(float t) {
    return 1 / (1 + t * t * (2 + t * t));
}

// One side of the fold is under tension and the other side falls away.
float foldLip(float t) {
    return ridge(t) - .68f * ridge(t + 1.22f);
}

// Wrist to fingertips in thousandths of standing height. The same profile
// locates the thumb pad and the creases on the two mirrored hands.
constexpr std::array<Section, 9> kPalm{{{-17, 17, 13, 0, 0},
                                        {-5, 16.5f, 12.8f, 0, 0},
                                        {3, 16, 12, 0, 0},
                                        {13, 19, 13, 1, -0.5f},
                                        {26, 23.6f, 13, 1.5f, -1},
                                        {39, 24, 11, 0, 0},
                                        {47, 23.5f, 10, 0, -1},
                                        {52, 22.4f, 7.5f, 0, -1},
                                        {57, 19, 2.7f, 0, -2}}};

void paintHands(core::Image& atlas, Vec3 skin, u32 variant) {
    const auto byte = [](float f) { return static_cast<u8>(std::clamp(f, 0.f, 255.f)); };
    // The inside of the hand carries less pigment, especially on darker skin.
    const auto inside = glm::mix(skin, Vec3(226, 159, 132), .04f + .18f * ramp(205, 110, skin.r));
    const auto tint = [&](float front, float pad, float light) {
        const auto flush = Vec3(1) + pad * Vec3(.059f, -.065f, -.042f);
        const auto c = glm::mix(skin, inside, front) * flush * light;
        return core::Rgba8{byte(c.r), byte(c.g), byte(c.b), 255};
    };
    const float drift = static_cast<float>((variant >> 8) & 7) * .23f - .8f;
    // Columns 24..53 lie between the throat and nail beds. Reserve most
    // of the span for the palm and return over the back of the hand.
    for (u32 j = 0; j < 64; ++j) {
        const float z = 57 - 74 * std::clamp((j - 2.f) / 59, 0.f, 1.f);
        const auto row = profile(kPalm, z);
        for (u32 i = 24; i < 54; ++i) {
            const float column = std::clamp(static_cast<float>(i), 25.f, 52.f);
            const float c = i < 31 ? std::cos((column - 25) * kTurn / 12) : (column - 41.5f) / 10.5f;
            const float x = row.x + row.depth * c;
            const float front = i < 31 ? 0 : ramp(1, .67f, std::abs(c));
            const float thumb = ridge((x - 11) / 10) * ridge((z - 23) / 15);
            const float heel = ridge((x + 13) / 9) * ridge((z - 22) / 19);
            const float fingers = .72f + .28f * std::cos((x + 5.65f) * .56f);
            const float pads = thumb + .8f * heel + fingers * ridge((z - 45 - .08f * x) / 6);
            const float hollow = ridge((x + 3) / 10) * ridge((z - 24) / 12);
            // Paired transverse folds and the arc around the thenar pad.
            // Fade their ends into the skin. One lip of each crease catches light.
            const auto fold = [](float d) { return ridge(d) - .32f * ridge(d + 1.5f); };
            const float distal = fold(z - 39 - .18f * x - 1.1f * std::sin(.19f * x + drift)) * ramp(13, 3, x);
            const float proximal = fold(z - 29 - .37f * x - .009f * x * x - drift) * ramp(-19, -8, x);
            const float thenar =
                fold((x - 1 - .034f * (z - 17) * (z - 17) + drift) / 1.4f) * ramp(2, 12, z) * ramp(40, 30, z);
            const float grain = std::sin(2.7f * x + .8f * z) * std::cos(1.84f * z - .31f * x);
            const float light = .84f + .12f * ramp(-5, 17, z) - .048f * ridge((z - 48) / 8) + .022f * grain +
                                front * (.045f * pads - .068f * hollow - .20f * (distal + proximal + thenar));
            atlas.at(i, j) = tint(front, front * pads, light);
        }
    }
    // Five narrow strips in the unused margin left of the coat and hem.
    // The thumb's nail faces across the hand, so its pad turns with it.
    for (u32 digit = 0; digit < 5; ++digit) {
        const bool thumb = digit == 4;
        for (u32 y = 0; y < 64; ++y) {
            const float t = std::clamp((y - 5.f) / 54, 0.f, 1.f);
            for (u32 x = 0; x < 12; ++x) {
                const float u = std::clamp((x - 1.f) / 9, 0.f, 1.f);
                const float angle = kTurn * (u + (thumb ? .224f : 0));
                const float front = ramp(.09f, -.78f, std::sin(angle));
                const float bend = t + .016f * std::cos(angle) + .004f * (digit - 2.f);
                const float folds = thumb ? ridge((bend - .62f) / .024f)
                                          : ridge((bend - .49f) / .024f) + ridge((bend - .74f) / .021f);
                const float pad = ridge((t - .89f) / .14f) + .44f * ridge((t - .62f) / .10f);
                const float light = .91f + .064f * std::sin(.5f * kTurn * t) - (.07f + .12f * front) * folds;
                atlas.at(x, 169 + 64 * digit + y) = tint(front, front * pad, light);
            }
        }
    }
}

Vec2 fabricUV(Cloth cloth, float u, float v) {
    if (cloth == Coat || cloth == Hem)
        return {(16 + 141 * u) / 512, ((cloth == Coat ? 165.0f : 389.0f) + 118 * v) / 512};
    return swatch(cloth, u, v);
}

struct Sample {
    Vec3 at;
    Vec2 uv;
    Binding binding;
};

// Integrate the change in tangent once per finger. Each arc keeps its
// resting length, including midway through a curl. The zero displacement
// is the original analytic finger, shared with the static mesh.
constexpr int kFingerSteps = 40;
using FingerOffsets = std::array<Vec3, kFingerSteps + 1>;
void bendDigit(FingerOffsets& offset, float length, float spread, float curl, std::size_t digit,
               float amount) {
    offset[0] = Vec3(0);
    for (int i = 0; i < kFingerSteps; ++i) {
        const float t = (i + .5f) / kFingerSteps;
        const float rest = .15f + curl * std::max(0.f, t - .27f);
        Vec3 tangent(spread, -length * std::sin(rest), length * std::cos(rest));
        Vec3 bent;
        if (digit == 4) {
            // Clear the index nail before laying the thumb across the
            // curled index and middle fingers.
            const float fan = 1.8f - 1.6f * t;
            tangent.x *= fan;
            tangent.y -= 5.1f * fan;
            tangent.z *= .86f;
            const float speed = glm::length(tangent);
            const float across = .37f - .46f * ramp(.18f, .50f, t) - .90f * ramp(.54f, .86f, t);
            const float clear = .24f * ramp(.1f, .72f, amount) * ramp(1, .81f, amount);
            const float yaw = glm::mix(std::asin(tangent.x / speed), across, ramp(.22f, 1, amount));
            const float flex = glm::mix(std::atan2(-tangent.y, tangent.z),
                                        1.26f - 1.07f * ramp(.36f, .82f, t) + clear, ramp(0, .77f, amount));
            bent =
                speed * Vec3(std::sin(yaw), -std::cos(yaw) * std::sin(flex), std::cos(yaw) * std::cos(flex));
        } else {
            // Little finger through index. Fold each pad onto the curved
            // palm and draw the fingertips together beyond the webbing.
            constexpr std::array<float, 4> knuckle{1.32f, 1.30f, 1.26f, 1.33f};
            constexpr std::array<float, 4> inward{8, 2, -1, -5};
            const float closed = .15f + knuckle[digit] * ramp(.02f, .26f, t) + 1.75f * ramp(.35f, .66f, t) +
                                 1.05f * ramp(.665f, .895f, t);
            const float angle = glm::mix(rest, closed, amount);
            // Preserve the length of the tangent as its lateral component changes.
            const float across = spread + amount * inward[digit] * ramp(.20f, .76f, t);
            const float arc = std::sqrt(length * length + spread * spread - across * across);
            bent = Vec3(across, -arc * std::sin(angle), arc * std::cos(angle));
        }
        offset[i + 1] = offset[i] + (bent - tangent) / static_cast<float>(kFingerSteps);
    }
}

struct Figure {
    Actor& actor;
    bool skirt;
    enum Cut { Bodice, Mantle, Courier, Doublet, Plain };
    Outfit style = actor.rig.costume.style;
    u32 rank = std::min(2u, actor.rig.costume.rank);
    Cut cut;
    float build;
    float handed;
    bool fullSleeve;

    Figure(Actor& model, u32 id) : actor(model), skirt(actor.rig.body == Body::Skirt) {
        // Vary cut, ease, sleeves and accessories independently of the dye.
        const u32 seed = (id ^ 0x7531u) * 2246822519u;
        cut = static_cast<Cut>((seed >> 17) & 3);
        build = static_cast<float>((seed >> 6) & 7) / 7.0f;
        handed = (seed & 0x0800) ? 1.0f : -1.0f;
        fullSleeve = (seed & 0x1000) != 0;
        dress();
    }

    // Horizontal sections for shoes and small fastenings. A smooth band
    // at the ankle and at the knee lets the two ends bend independently.
    void loft(Cloth material, Joint base, std::initializer_list<Section> rings, int sides = 14,
              Joint upper = JointCount, float joint = 0, float band = 0.052f) {
        const auto spec = finish(material, base);
        const auto rows = static_cast<int>(rings.size()) - 1;
        patch(sides, rows, true, [&](float u, float v) {
            const auto& row = rings.begin()[static_cast<int>(v * rows + 0.5f)];
            const float t = kTurn * (u - 0.5f);
            const float mix = upper == JointCount ? 0 : std::clamp(0.5f + (row.z - joint) / band, 0.0f, 1.0f);
            const Vec3 p(row.x + std::cos(t) * row.depth, row.y + std::sin(t) * row.width, row.z);
            return Sample{p,
                          fabricUV(material, mirror(2 * u), v),
                          {base, upper == JointCount ? base : upper, mix, spec.roughness, spec.metalness}};
        });
    }

    void oval(Cloth material, Joint bone, Vec3 at, Vec3 r, int sides = 10) {
        const auto ring = [&](float z, float scale) {
            return Section{at.z + z * r.z, r.x * scale, r.y * scale, at.x, at.y};
        };
        const auto shape = {ring(-1, 0.001f), ring(-0.75f, 0.67f), ring(0, 1), ring(0.75f, 0.67f),
                            ring(1, 0.001f)};
        if ((bone == Pelvis || bone == Spine) && at.z > 0.51f && at.z < 0.68f) {
            loft(material, Pelvis, shape, sides, Spine, 0.59f, 0.165f);
        } else
            loft(material, bone, shape, sides);
    }

    // The nape stays deep while the sides narrow between the clavicles
    // and the angle of the jaw. Fit the clothing on this same surface.
    Vec3 neck(float t, float z) const {
        const float r = skirt ? .0295f + .0013f * build : .0325f + .0019f * build;
        const std::array<Section, 9> shape{{{.784f, .034f, .052f, -.003f},
                                            {.803f, .036f, .049f, -.004f},
                                            {.817f, r + .003f, r + .009f, -.003f},
                                            {.827f, r + .001f, r + .0004f, -.0028f},
                                            {.836f, r, r - .003f, -.0022f},
                                            {.848f, r, r + .0003f, -.0007f},
                                            {.862f, r + .001f, r + .0005f, .001f},
                                            {.884f, r + .002f, r + .001f, .001f},
                                            {.904f, .034f, .031f, .002f}}};
        const auto row = profile(shape, z);
        const float c = std::cos(t), s = std::sin(t);
        const float throat = ridge((z - 0.836f) / 0.007f) * ridge((1 - c) / 0.04f);
        // Keep the collarbones broader than the rows of the mesh, which would
        // turn a sharp one into a dark facet. The chest comes forward below
        // them, as an open shirt shows.
        const float clavicle = ridge((z - .803f - .011f * std::abs(s)) / .009f) * ramp(.04f, .81f, c);
        const float notch = ridge((z - .812f) / .011f) * ramp(.81f, 1.f, c);
        const float sternum = ramp(.25f, 1.f, c) * ramp(.812f, .784f, z);
        const float rise =
            .001f * clavicle - .001f * notch + .0045f * sternum + (skirt ? .0008f : .0018f) * throat;
        return {row.x + c * (row.depth + rise), s * (row.width + rise), z};
    }

    // The paired tendons diverge towards the ears. Sample the same relief
    // under the fitted stand and inside the rolled edge of a gorget.
    Vec3 neckSkin(float t, float z) const {
        auto p = neck(t, z);
        const float c = std::cos(t), s = std::sin(t);
        const float d = std::abs(t) - (.56f + 22 * (z - .823f));
        const float edge = ramp(.810f, .830f, z) * ramp(.881f, .864f, z);
        const float relief =
            .0025f * ridge(d / .30f) - .0011f * ridge((d + .37f) / .26f) - .001f * ridge((d - .43f) / .32f);
        // Curve the nape inward between the raised collar and the base of the skull.
        const float nape = ramp(-.35f, -.75f, c) * ramp(.852f, .865f, z) * ramp(.878f, .865f, z);
        p += Vec3(c, s, 0) * (edge * relief - .001f * nape);
        // Tuck in above the thyroid cartilage, then turn the surface under
        // the mandible. Keep the moving chin free in front of this fold.
        const float fold = ramp(.836f, .857f, z) * ramp(.875f, .858f, z);
        const float reach = (skirt ? .0105f : .0078f) - .001f * build;
        p.x += ramp(.42f, .98f, c) * (reach * fold - .0008f * edge * ridge((z - .838f) / .009f));
        return p;
    }

    void head(u32 variant, Vec3 skin, Vec3 hair, const ResidentArt* art, u32 tile, ActorDetail detail) {
        // The fitted sculpt includes the nape and underside of the jaw.
        // End the body here so a second neck cannot pierce the first.
        const bool fitted = art && art->head.fitted();
        patch(HeadSculpt::kNeck, fitted ? 16 : 32, true, [&](float u, float v) {
            const float t = kTurn * (u - 0.5f), z = 0.784f + (fitted ? .050f : .120f) * v;
            const float angle = std::abs(t);
            const Vec2 uv(ThroatBand::column(angle), ThroatBand(angle, skirt).row(z * 1000));
            // Carry the short underside of the chin with the skull through
            // head turns. The Neck slot itself belongs to the speaking jaw.
            const float under = ramp(.840f, .860f, z) * ramp(.16f, .95f, std::cos(t));
            const float follow = glm::mix(ramp(.797f, .886f, z), 1.f, under);
            return Sample{neckSkin(t, z),
                          uv / 512.f,
                          {Spine, Head, follow, .66f + .2f * under, 0, ActorMaterial::Skin}};
        });
        buildFace(actor, skirt, variant, skin, hair, art, tile, detail);
        if (skirt && cut != Courier && cut != Mantle) {
            for (float side : {-1.0f, 1.0f}) {
                // The wire passes through the lobe. Turn the hoop slightly
                // so its inner rim also catches the light in profile.
                patch(16, 6, true, [&](float u, float v) {
                    const float a = kTurn * u, b = kTurn * v;
                    const float r = 0.0049f + 0.00082f * std::cos(b);
                    const Vec3 p(0.004f + 0.00082f * std::sin(b) + 0.36f * r * std::cos(a),
                                 side * 0.047f + r * std::cos(a), 0.8824f + r * std::sin(a));
                    return Sample{p, swatch(Brass, u, v), {Head, Head, 0, 0.34f, 0.72f}};
                });
            }
        }
    }

    // Sample once, then take the two tangents on the sampled surface.
    // Wrapped patches duplicate the UV seam but share its shading.
    template <class Point>
    void patch(int columns, int rows, bool wrap, Point point, FingerPose* pose = nullptr) {
        auto& mesh = actor.surface;
        auto& p = pose ? pose->positions : mesh.positions;
        auto& normals = pose ? pose->normals : mesh.normals;
        const auto stride = static_cast<u32>(columns + 1);
        const auto start = static_cast<u32>(p.size());
        for (int j = 0; j <= rows; ++j) {
            for (int i = 0; i <= columns; ++i) {
                const auto sample = point(static_cast<float>(i) / columns, static_cast<float>(j) / rows);
                const auto k = static_cast<u32>(p.size());
                p.push_back(sample.at * actor.rig.height);
                if (pose)
                    continue;
                mesh.uvs.push_back(sample.uv);
                actor.skin.push_back(sample.binding);
                if (i && j)
                    mesh.indices.insert(mesh.indices.end(),
                                        {k - stride - 1, k - stride, k, k - stride - 1, k, k - 1});
            }
        }
        for (int j = 0; j <= rows; ++j) {
            for (int i = 0; i <= columns; ++i) {
                const auto k = start + j * stride + i;
                const auto left = i > 0 ? k - 1 : wrap ? k + columns - 1 : k;
                const auto right = i < columns ? k + 1 : wrap ? k - columns + 1 : k;
                const auto normal =
                    glm::cross(p[right] - p[left], p[j < rows ? k + stride : k] - p[j > 0 ? k - stride : k]);
                normals.push_back(glm::dot(normal, normal) > 1e-24f ? glm::normalize(normal) : Vec3(0, 0, 1));
            }
        }
    }

    // Bind an overlay to the same torso and shoulder weights as the garment.
    template <class Point>
    void panel(Cloth cloth, int columns, int rows, Point point, bool shoulders = false,
               float textureHeight = 1, int repeats = 1, bool closed = false) {
        patch(columns, rows, shoulders || closed, [&](float u, float v) {
            const Vec3 p = point(u, v);
            const auto uv =
                fabricUV(cloth, repeats == 1 ? u : mirror(u * repeats),
                         textureHeight > 1 ? mirror(v * textureHeight) : 0.5f + textureHeight * (v - 0.5f));
            auto bind = finish(cloth, Pelvis);
            bind.second = Spine;
            bind.blend = std::clamp((p.z - 0.5075f) / 0.165f, 0.f, 1.f);
            if (p.z > 0.797f) {
                bind.first = Spine;
                bind.second = Head;
                bind.blend = ramp(0.797f, 0.886f, p.z);
            }
            if (shoulders) {
                bind.first = Spine;
                bind.second = p.y > 0 ? LeftArm : RightArm;
                bind.blend = ramp(0.061f, 0.137f, std::abs(p.y)) * ramp(0.802f, 0.71f, p.z);
            }
            return Sample{p, uv, bind};
        });
    }

    // Carry the shoulder seam over the collarbone before it falls away
    // down the arm. Rigid shells keep the clearance of the padded cut.
    float shoulderDrop(float y) const {
        const float side = std::abs(y);
        const float slope = (skirt ? .009f : .007f) * ramp(.045f, .125f, side);
        if (style != Outfit::Resident)
            return slope;
        return slope - ramp(.031f, .060f, side) * (.006f - .002f * ramp(.075f, .117f, side));
    }

    float shirtFolds(float c, float s, float z) const {
        if (style != Outfit::Resident || z < .62f || z > .81f || c <= 0)
            return 0;
        const float side = std::abs(s);
        const float bias = handed * s;
        // A pair of converging creases above the armpit. The fitted
        // bodice takes most of the load off the linen underneath.
        const float dart = z - .730f + .058f * (side - .80f) - .007f * bias;
        const float pull = ramp(.22f, .71f, side) * ramp(.06f, .55f, c) *
                           (.0047f * foldLip(dart / .011f) +
                            .0032f * foldLip((dart - .023f + .028f * (.8f - side)) / .010f));
        float depth = (cut == Bodice ? .42f : fullSleeve ? 1.f : .83f) * pull;
        if (cut == Courier) {
            // The weight of the bag presses a channel into the coat.
            const float across = bias - std::sin(1.91f * (z - .539f) / .28f - .91f);
            depth += .0027f * ridge((across + .21f) / .12f) - .0034f * ridge(across / .16f);
        } else if (cut == Bodice || cut == Doublet) {
            // Gather the central linen into the shorter collar seam.
            const float spread = .076f + .9f * (.79f - z);
            const float seam = side - spread + .025f * bias;
            depth += .0032f * foldLip(seam / .091f) * ramp(.695f, .765f, z);
        }
        return depth * ramp(.62f, .69f, z) * ramp(.805f, .777f, z) * ramp(0, .25f, c);
    }

    float beltWidth() const { return cut == Bodice ? .024f : cut == Mantle ? .038f : .032f; }

    float beltLevel(float c, float s) const { return .541f + (.0045f * s * handed - .002f * c); }

    // Excess cloth hangs over the belt, with the deepest gathers at
    // the flanks. The fitted waistcoat takes up most of this fullness.
    float waistFolds(float c, float s, float z) const {
        const float rise = z - beltLevel(c, s) - .5f * beltWidth();
        if (rise <= 0 || rise >= .112f || pauldron(1))
            return 0;
        const float bias = s * handed;
        const float overhang = (.005f + .002f * s * s) * ridge((rise - .018f) / .022f);
        const float dart = rise - .022f - .031f * c * c - .008f * bias;
        const float tuck = .0045f * foldLip(dart / .014f) +
                           .0032f * foldLip((std::abs(s) - .69f + 1.9f * rise + .06f * bias) / .14f);
        const float slack = cut == Bodice ? .28f : cut == Doublet ? .52f : 1.f;
        return slack * ramp(0, .015f, rise) * ramp(.112f, .066f, rise) * (overhang + tuck);
    }

    // Sample the same chest profile for the shirt, fitted panels and straps.
    Vec3 chest(float t, float z, float ease = 0) const {
        const float waist = (skirt ? 0.071f : 0.082f) + build * 0.012f;
        const float breadth = build * 0.010f - (skirt ? 0.013f : 0.003f);
        const float depth = 0.013f * (build - 0.5f) - (skirt ? 0.005f : 0);
        const std::array<Section, 13> shape{
            {{0.522f, 0.077f, 0.099f},
             {0.561f, 0.068f, waist + 0.005f},
             {0.592f, 0.065f + depth, waist},
             {0.639f, 0.067f + depth, waist + 0.004f, 0.001f},
             {0.681f, 0.076f + depth, 0.094f + breadth, 0.003f},
             {0.708f, 0.081f + depth, 0.098f + breadth, skirt ? 0.008f : 0.004f},
             {0.739f, 0.077f + depth, 0.101f + breadth, 0.003f},
             {0.760f, 0.069f + depth, 0.104f + breadth, -0.001f},
             {0.776f, 0.062f + depth, 0.101f + breadth, -0.002f},
             {0.792f, 0.054f + depth * 0.67f, 0.087f + 0.58f * breadth, -0.003f},
             {0.804f, 0.045f, 0.069f, -0.004f},
             {0.813f, 0.039f, 0.047f, -0.004f},
             {0.820f, 0.033f, 0.036f, -0.004f}}};
        const auto row = profile(shape, z);
        const float c = std::cos(t), s = std::sin(t);
        // Tension lines fan out from the side seams and soften on the
        // breast. A few shorter compression folds collect over the belt.
        const float slack = (cut == Bodice ? 0.56f : 1.0f);
        const float tuck =
            0.0024f * std::sin(11 * t + 18 * z + 0.88f * s) + 0.0017f * std::sin(7 * t - 24 * z);
        const float dart = z + 0.046f * std::abs(s) + 0.012f * s * handed;
        const float pleat =
            0.0027f * ridge((dart - 0.627f) / 0.014f) - 0.0025f * ridge((dart - 0.612f) / 0.008f) +
            0.002f * ridge((dart - 0.651f) / 0.011f) - 0.0014f * ridge((dart - 0.666f) / 0.015f);
        const float pinch =
            0.0018f * ridge((z - 0.73f) / 0.063f) * std::sin(89 * z - 7 * std::abs(s)) * s * s;
        const float crease =
            slack * (ridge((z - 0.565f) / 0.069f) * tuck + pleat + pinch) + waistFolds(c, s, z);
        const float bust =
            skirt ? 0.006f * ridge((std::abs(s) - 0.46f) / 0.46f) * ridge((z - 0.713f) / 0.035f) : 0;
        const float notch = cut == Bodice && c > 0 ? .005f * ridge(s / .27f) : 0;
        const float opening =
            ((skirt ? 0.021f : 0.014f) + notch) * ramp(0.28f, 1.0f, c) * ramp(0.765f, 0.82f, z);
        Vec3 p{row.x + c * (row.depth + crease) + ramp(0, 1, c) * bust + shirtFolds(c, s, z),
               s * (row.width + crease), z - opening + 0.002f * handed * s * ramp(0.70f, 0.784f, z)};
        // Cloth stretched across the collarbones dips just below them.
        const float clavicle = z - .774f - .014f * ramp(.01f, .072f, std::abs(p.y));
        p.x += ramp(.1f, .65f, c) *
               (.0024f * ridge(clavicle / .011f) - .0018f * ridge((clavicle + .014f) / .013f));
        const float neckline = ramp(0.781f, 0.820f, z);
        if (neckline > 0) {
            const auto seam = neck(t, p.z) + Vec3(c, s, 0) * 0.00145f;
            p = glm::mix(p, seam, neckline * neckline);
            // The cloth may rest on the skin, but never sink into it.
            p += Vec3(c, s, 0) * std::max(0.f, glm::dot(seam - p, Vec3(c, s, 0)));
        }
        p.z -= shoulderDrop(p.y) * ramp(.721f, .783f, z);
        return p + Vec3(c, s, 0) * ease;
    }

    // Two curved fronts, bound along the opening. The bodice is laced over
    // the linen with alternating heights so the crossings have a real relief.
    void waistcoat() {
        const bool laced = cut == Bodice;
        const auto gap = [&](float v) {
            return (laced ? 0.14f : 0.039f) + 0.056f * v + 0.58f * std::pow(v, 5.0f);
        };
        const auto edge = [&](float u, float v, float ease) {
            // Turn both the binding and its piping under the linen facing
            // before they reach the top of the shirt.
            if (laced)
                return chest(u, .538f + v * .281f, glm::mix(ease, -.001f, ramp(.90f, .97f, v)));
            return chest(u, 0.538f + v * 0.281f, ease * (1 - ramp(0.958f, 1.0f, v)));
        };
        for (float side : {-1.0f, 1.0f}) {
            const auto front = [&](float u, float v) {
                const float w = side > 0 ? u : 1 - u;
                const float a = gap(v);
                return side * (a + (0.5f * kTurn - a) * w);
            };
            panel(
                laced ? Leather : Coat, 34, 32,
                [&](float u, float v) { return edge(front(u, v), v, 0.004f); }, false, laced ? 4.f : 2.f, 2);
            panel(laced ? Hem : Leather, 5, 32, [&](float u, float v) {
                return edge(side * (gap(v) + 0.055f) + 0.105f * (u - 0.5f), v,
                            0.005f + 0.002f * std::sin(kTurn * 0.5f * u));
            });
            panel(style == Outfit::Resident ? Leather : Brass, 2, 32, [&](float u, float v) {
                return edge(side * (gap(v) + 0.096f) + 0.018f * (u - 0.5f), v, 0.007f);
            });
        }
        for (int i = 0; i < 6; ++i) {
            const float start = 0.092f + 0.127f * i;
            for (float side : {-1.0f, 1.0f}) {
                const auto p = edge(side * (gap(start) + 0.042f), start, 0.008f);
                oval(style == Outfit::Resident ? Dark : Brass, Spine, p, {0.0033f, 0.0045f, 0.0045f}, 10);
                if (!laced || i == 5)
                    continue;
                panel(Linen, 9, 4, [&](float u, float v) {
                    const float f = start + 0.127f * (side > 0 ? u : 1 - u) + (v - 0.5f) * 0.015f;
                    const float t = (2 * u - 1) * (gap(f) + 0.04f);
                    return edge(t, f, 0.008f + 0.0016f * std::sin(0.5f * kTurn * v) + 0.0012f * side);
                });
            }
            if (!laced) {
                panel(Dark, 8, 4, [&](float u, float v) {
                    return edge((2 * u - 1) * (gap(start) + 0.043f), start + 0.023f * (v - 0.5f),
                                0.009f + 0.0012f * std::sin(kTurn * 0.5f * v));
                });
            }
        }
    }

    // The shoulder cape falls lower at the back. Roll its lower edge inward
    // and let the radial pleats soften towards the clasp.
    void mantle() {
        const auto cape = [&](float u, float v, float ease) {
            const float t = kTurn * (u - 0.5f), c = std::cos(t), s = std::sin(t);
            const float sweep = std::sin(0.25f * kTurn * v);
            const float drop = 0.754f - 0.054f * std::abs(s) - 0.108f * std::max(0.0f, -c) -
                               0.014f * handed * s - 0.020f * build;
            const float waves = std::cos(12 * t + 0.56f * v) + 0.48f * std::cos(7 * t - 0.8f * v);
            const float roll = std::max(0.0f, 1 - 23 * v);
            // Two diagonal folds lead away from the fastening. The mantle
            // rests on the shoulder tips and dips behind each clavicle.
            const float tension = v - .21f - .46f * std::abs(s) - .046f * handed * s;
            const float pull =
                .0048f * ridge((tension - .05f) / .09f) - .004f * ridge((tension + .057f) / .064f);
            const float padding = .0065f * ridge((std::abs(s) - .9f) / .30f) * ridge((v - .40f) / .34f);
            // The clasp draws the cloth in at the sternum. Two ridges
            // spread towards the shoulders and flatten under the collar.
            const float line = std::abs(s) - .12f - .78f * (v - .2f) + .06f * handed * s;
            const float fan = .005f * foldLip(line / .16f) * ramp(.15f, .39f, v) * ramp(.89f, .64f, v);
            const float gather = ramp(0, .57f, c) * (pull + fan) + padding;
            const float fold = (.0045f * waves - .009f * roll) * (1 - v) + gather + ease;
            const float width = (skirt ? 0.141f : 0.151f) + 0.007f * build;
            const float w = width - (width - 0.047f) * sweep * sweep * sweep * sweep;
            const float y = std::abs(s * w);
            const float shoulder =
                .003f * ridge((y - .112f) / .028f) - .005f * ridge((y - .069f) / .026f) - shoulderDrop(y);
            const float top = .821f - .014f * ramp(.17f, 1, c);
            // Keep the back inside the resting depth used by the fall animation.
            const float d = 0.101f - 0.055f * sweep * sweep - 0.015f * std::max(0.0f, -c) * (1 - v);
            const float z = drop + (top - drop) * sweep + shoulder * ramp(.10f, .54f, v) +
                            .003f * waves * (1 - v) + .001f * roll;
            const auto drape = Vec3(c * (d + fold) - .002f, s * (w + fold), z);
            // The stand of the collar rises inside this edge.
            const auto opening = neck(t, top) + Vec3(c, s, 0) * .009f;
            return glm::mix(drape, opening, ramp(.79f, 1, v));
        };
        panel(Hem, 64, 18, [&](float u, float v) { return cape(u, v, 0); }, true);
        panel(Leather, 64, 4, [&](float u, float v) { return cape(u, 0.045f + v * 0.065f, 0.0015f); }, true);
        panel(Brass, 64, 2, [&](float u, float v) { return cape(u, 0.078f + v * 0.013f, 0.0028f); }, true);
        const auto pin = cape(0.5f, 0.2f, 0.004f);
        oval(Brass, Spine, pin, {0.006f, 0.011f, 0.011f}, 16);
        oval(Coat, Spine, pin + Vec3(0.005f, 0, 0), {0.004f, 0.007f, 0.007f}, 14);
        oval(Brass, Spine, pin + Vec3(0.009f, 0, 0), {0.003f, 0.004f, 0.004f}, 12);
    }

    void baldric() {
        const auto strap = [&](float u, float v, float raise) {
            // Cross the shoulder, then tuck the end into the back seam.
            // The cross grain turns with the strap, including the buckle.
            const float across = handed * (u - .5f);
            const float t = handed * (1.91f * v - .91f + .284f * across);
            const float z = .539f + .28f * v - .012f * across;
            const auto front = chest(t, z, raise * (1 - ramp(.95f, 1, v)));
            if (style != Outfit::Resident || v <= .69f)
                return front;
            const float y = handed * ((skirt ? .068f : .078f) + .008f * build + .025f * across);
            const float arc = 2 * kTurn * std::max(0.f, v - .75f);
            const float depth = (skirt ? .043f : .047f) + .004f * build - .021f * ramp(.93f, 1, v);
            const Vec3 cap(-.002f + (depth + raise) * std::cos(arc), y,
                           .759f + (.041f + raise) * std::sin(arc) - shoulderDrop(y) - .009f * across);
            return glm::mix(front, cap, ramp(.69f, .82f, v));
        };
        // Spend a few more of the same rows on the bend over the sleeve.
        const auto along = [&](float v) { return style == Outfit::Resident ? v + .42f * v * (1 - v) : v; };
        panel(
            Leather, 10, 32,
            [&](float u, float v) {
                v = along(v);
                const float edge = ramp(.36f, .5f, std::abs(u - .5f));
                const float keeper = .0016f * ridge((v - .57f) / .05f);
                return strap(u, v, .005f + keeper - .0055f * edge);
            },
            false, 8);
        for (float line : {.13f, .87f}) {
            panel(Dark, 2, 32,
                  [&](float u, float v) { return strap(line + .037f * (u - .5f), along(v), .0054f); });
        }
        // A single forged frame. Its pin reaches from the lower bar into
        // the middle hole, with a spare setting on either side of it.
        panel(
            Steel, 24, 5,
            [&](float u, float v) {
                const float c = std::cos(kTurn * u), s = std::sin(kTurn * u);
                const float r = .002f * std::cos(kTurn * v);
                return strap(.5f + c * (.55f + .19f * s * s + 40 * r),
                             .535f + s * (.041f + .014f * c * c + 3 * r),
                             .007f + .0021f * std::sin(kTurn * v));
            },
            false, 1, 1, true);
        panel(Steel, 4, 5, [&](float u, float v) {
            return strap(.5f + .12f * (u - .5f), .493f + .044f * v,
                         .0072f + .002f * std::sin(.5f * kTurn * u) - .002f * v * v);
        });
        for (float at : {.455f, .535f, .615f})
            oval(Dark, Spine, strap(.5f, at, .0056f), {.0009f, .0018f, .0018f}, 6);
    }

    void limb(float s) {
        const auto leg = s > 0 ? LeftHip : RightHip, knee = s > 0 ? LeftKnee : RightKnee,
                   foot = s > 0 ? LeftFoot : RightFoot;
        const float side = s * 0.057f;
        // Only model the part of each leg visible below the garment, plus
        // an overlap tucked inside it. No hidden thigh can pierce the belt.
        if (!skirt) {
            loft(Hem, knee,
                 {{0.177f, 0.035f, 0.031f, 0, side},
                  {0.221f, 0.04f, 0.034f, 0.004f, side},
                  {0.263f, 0.034f, 0.032f, 0.009f, side},
                  {0.286f, 0.040f, 0.036f, 0.012f, side},
                  {0.312f, 0.041f, 0.037f, 0.011f, side},
                  {0.382f, 0.051f, 0.046f, 0.008f, side},
                  {0.416f, 0.05f, 0.044f, 0.005f, side},
                  {0.445f, 0.033f, 0.033f, 0, side}},
                 16, leg, 0.286f, 0.085f);
        }
        // The flat contact ring runs from heel -0.036 to toe +0.102.
        loft(Dark, foot,
             {{0, 0.001f, 0.001f, 0.033f, side},
              {0, 0.069f, 0.033f, 0.033f, side},
              {0.004f, 0.074f, 0.036f, 0.034f, side},
              {0.014f, 0.075f, 0.037f, 0.035f, side},
              {0.016f, 0.070f, 0.034f, 0.035f, side}},
             16);
        loft(Leather, foot,
             {{0.013f, 0.072f, 0.035f, 0.035f, side},
              {0.027f, 0.072f, 0.035f, 0.035f, side},
              {0.038f, 0.067f, 0.034f, 0.031f, side},
              {0.046f, 0.054f, 0.031f, 0.020f, side},
              {0.065f, 0.036f, 0.028f, 0.003f, side},
              {0.088f, 0.032f, 0.027f, 0, side},
              {0.098f, 0.035f, 0.029f, 0, side},
              {0.111f, 0.032f, 0.028f, 0, side},
              {0.167f, 0.043f, 0.038f, 0, side},
              {0.197f, 0.044f, 0.039f, 0.003f, side}},
             16, knee, 0.077f, 0.06f);
        if (!skirt) {
            loft(Dark, knee,
                 {{0.17f, 0.044f, 0.039f, 0, side},
                  {0.179f, 0.048f, 0.043f, 0, side},
                  {0.205f, 0.051f, 0.045f, 0.003f, side},
                  {0.211f, 0.049f, 0.043f, 0.003f, side},
                  {0.211f, 0.036f, 0.032f, 0.003f, side}},
                 16);
            loft(Leather, knee, {{0.18f, 0.049f, 0.044f, 0, side}, {0.189f, 0.051f, 0.045f, 0.001f, side}},
                 16);
            oval(Brass, knee, {0.036f, side + 0.032f * s, 0.185f}, {0.005f, 0.005f, 0.005f}, 8);
        }
        sleeve(s);
    }

    // Local axes run towards the thumb, out through the back of the hand
    // and down the fingers. Measurements here are thousandths of stature.
    void fingers(float side, float closure = 0, FingerPose* pose = nullptr) {
        const auto elbow = side > 0 ? LeftElbow : RightElbow, hand = side > 0 ? LeftHand : RightHand;
        const Vec3 wrist(0.033f + 0.006f * side * handed, side * (0.124f + 0.003f * build), 0.468f);
        const float scale = (skirt ? 0.000973f : 0.00101f) + 0.000035f * build;
        const float twist = 0.18f + 0.08f * side * handed;
        const Vec3 radial(std::cos(twist), -side * std::sin(twist), 0);
        const Vec3 dorsal(std::sin(twist), side * std::cos(twist), 0);
        const auto place = [&](Vec3 p) {
            const auto reach = 0.112f * p.z + 2.2f * std::sin(0.035f * p.z);
            const auto open = wrist + scale * (p.x * radial + p.y * dorsal + Vec3(reach, 0, -p.z));
            if (!held(hand))
                return open;
            const Vec3 axis(0.921f, 0, 0.389f), across(0.389f, 0, -0.921f);
            const auto closed =
                grip(hand) + 0.001f * (axis * p.x + Vec3(0, side * (16 + p.y), 0) + across * (p.z - 46));
            return glm::mix(open, closed, ramp(-5, 40, p.z));
        };
        const auto around = [side](float u) { return side > 0 ? u : 1 - u; };
        // Thumb pad, heel, metacarpal arch and the webbing below the knuckles.
        const auto palm = [&](float u, float v) {
            const float t = side * kTurn * u, c = std::cos(t), s = std::sin(t);
            const float distance = 57 - 74 * v;
            const auto row = profile(kPalm, distance);
            const float x = row.x + row.depth * c;
            const float tendons = std::cos((x + 5.65f) * 0.56f);
            const float back = s * s * ramp(-0.05f, 0.35f, s);
            const float pad = ridge((x - 11) / 9) * ridge((distance - 23) / 14);
            const float knuckle = ridge((distance - 47) / 8);
            const float y = row.y + row.width * s * (1 + 0.36f * c * c) - 5.3f * pad * std::max(-s, 0.f) +
                            back * ((0.56f + knuckle) * tendons * ramp(9, 39, distance) + 0.84f * knuckle);
            const float arch = (0.007f * x * x - 0.093f * x + 0.85f * tendons) * ramp(28, 57, distance);
            const Vec3 at = place({x, y, distance - arch});
            const float column = around(u) < .5f ? 25.5f + 12 * around(u) : 42 + 10.5f * c;
            const Vec2 uv(column, 2.5f + 59 * v);
            return Sample{at, uv / 512.f, {elbow, hand, ramp(-13, 16, distance), 0.61f, 0}};
        };
        if (!pose)
            patch(32, 16, true, palm);
        const auto first = static_cast<u32>(actor.skin.size());

        // Start each digit in the palm. The proximal joint and fingertip
        // bend through different arcs, with the little finger curling most.
        struct Digit {
            Vec3 base;
            float length, radius, spread, curl;
        };
        constexpr std::array<Digit, 5> digits{{{{-16.4f, -1.9f, 42}, 45, 5.0f, -1.6f, 1.60f},
                                               {{-5.6f, -0.5f, 45}, 55, 5.6f, -0.4f, 1.53f},
                                               {{5.7f, 0.0f, 46}, 58, 5.8f, 0.55f, 1.21f},
                                               {{16.7f, -1, 45}, 54, 5.55f, 1.9f, 1.08f},
                                               {{12.9f, -5.5f, 17}, 48, 7.4f, 15, 0.44f}}};
        for (std::size_t i = 0; i < digits.size(); ++i) {
            const bool thumb = i == 4;
            const auto& d = digits[i];
            const float curl = d.curl + 0.064f * handed * side;
            FingerOffsets offset;
            if (closure > 0)
                bendDigit(offset, d.length, d.spread, curl, i, closure);
            const auto centre = [&](float t) {
                if (held(hand)) {
                    if (thumb)
                        return d.base + Vec3(1.8f * std::sin(t * kTurn * 0.5f), -34.f * t, 30.f * t);
                    const float a = t * (i == 0 ? 3.01f : 3.42f);
                    return Vec3(d.base.x, -16 + 16 * std::cos(a), 46 + 16 * std::sin(a));
                }
                // Integrate the bend along the finger so that curling the
                // tips never changes the apparent length of a phalanx.
                const float pivot = 0.27f;
                const float theta = 0.15f + curl * std::max(0.0f, t - pivot);
                const float straight = std::min(pivot, t);
                const auto drop = straight * std::cos(0.15f) + (std::sin(theta) - std::sin(0.15f)) / curl;
                const auto flex = straight * std::sin(0.15f) + (std::cos(0.15f) - std::cos(theta)) / curl;
                const float fan = thumb ? t * (1.8f - 0.8f * t) : t;
                const auto p = d.base + Vec3(d.spread * fan, -flex * d.length - (thumb ? 5.1f * fan : 0),
                                             drop * d.length * (thumb ? 0.86f : 1));
                if (closure <= 0)
                    return p;
                // Extrapolate the end tangents for the surface normal.
                const float step = t * kFingerSteps;
                const int j = std::clamp(static_cast<int>(step), 0, kFingerSteps - 1);
                return p + glm::mix(offset[j], offset[j + 1], step - j);
            };
            const auto surface = [&](float angle, float t, float reliefOffset) {
                const auto axis = glm::normalize(centre(t + 0.002f) - centre(t - 0.002f));
                // A finger wrapped around a hilt can turn parallel to the
                // palm normal. The knuckle line remains transverse throughout.
                Vec3 across = glm::normalize(Vec3(1, 0, 0) - axis * axis.x);
                if (thumb && closure > 0) {
                    const Vec3 radialNail(1, -1.5f * closure * ramp(.12f, .64f, t), 0);
                    across = glm::normalize(radialNail - axis * glm::dot(axis, radialNail));
                }
                const Vec3 back = glm::cross(axis, across);
                const float knuckle = ridge((t - 0.5f) / 0.075f) + 0.68f * ridge((t - 0.76f) / 0.059f);
                const float tip = std::max(0.0f, (t - 0.895f) / 0.105f);
                const float end = std::sqrt(std::max(0.0004f, 1 - tip * tip));
                const float radius = d.radius * (1.10f - 0.28f * t + 0.066f * knuckle) * end + reliefOffset;
                const float relief = 0.34f * ramp(0.0f, 0.5f, std::sin(angle)) * knuckle;
                return place(centre(t) + across * (radius * std::cos(angle)) +
                             back * ((radius + relief) * std::sin(angle)));
            };
            const auto finger = [&](float u, float v) {
                const float t = 1 - v * (0.21f + 0.79f * v);
                const float angle = side * kTurn * u;
                const Vec2 uv(1.5f + 9 * around(u), 174.5f + 64 * i + 54 * t);
                return Sample{surface(angle, t, 0), uv / 512.f, {hand, hand, 0, 0.59f, 0}};
            };
            patch(12, 16, true, finger, pose);
            // A curved plate follows the distal phalanx. Round both corners
            // and sink the lateral edge and cuticle back under the skin.
            const auto nail = [&](float u, float v) {
                const float lateral = 2 * u - 1;
                const float angle = (thumb ? 0.026f : 0.25f) * kTurn + side * 0.73f * lateral;
                const float t = 0.935f - 0.191f * v + (0.045f * v - 0.014f) * lateral * lateral;
                const float height = 0.45f - 0.51f * lateral * lateral - 0.52f * v * v * v * v;
                return Sample{surface(angle, t, height),
                              {(56 + 5 * u) / 512, (12 + 40 * v) / 512},
                              {hand, hand, 0, 0.38f, 0}};
            };
            patch(6, 5, false, nail, pose);
        }
        if (!pose && !armed(style))
            actor.fingers[side > 0 ? 0 : 1] = {first, static_cast<u32>(actor.skin.size()) - first};
    }

    // The sleeve hangs from the acromion, then gathers where the elbow
    // bends and again where the wider forearm meets the fitted wristband.
    void sleeve(float side) {
        const auto arm = side > 0 ? LeftArm : RightArm, elbow = side > 0 ? LeftElbow : RightElbow;
        const float reach = 0.006f * side * handed;
        const float breadth = (skirt ? -0.0145f : -0.004f) + 0.008f * build;
        const float puff = fullSleeve ? 0.004f : 0;
        const float wristY = 0.124f + 0.003f * build;
        const std::array<Section, 15> sections{
            {{0.46f, 0.021f, 0.017f, 0.036f + reach, wristY},
             {0.485f, 0.022f, 0.019f, 0.027f + reach, wristY + 0.001f},
             {0.5f, 0.028f + puff, 0.024f + puff, 0.02f + reach, wristY + 0.001f},
             {0.535f, 0.030f + puff, 0.027f + puff, 0.006f + reach * 0.69f, wristY},
             {0.565f, 0.032f, 0.029f, -0.009f + reach * 0.38f, 0.123f + 0.4f * breadth},
             {0.59f, 0.028f, 0.026f, -0.019f, 0.121f + 0.5f * breadth},
             {0.607f, 0.030f, 0.027f, -0.021f, 0.119f + 0.56f * breadth},
             {0.64f, 0.030f, 0.026f, -0.015f, 0.117f + 0.68f * breadth},
             {0.678f, 0.032f, 0.028f, -0.009f, 0.115f + 0.77f * breadth},
             {0.706f, 0.035f + puff, 0.031f + puff, -0.008f, 0.112f + breadth},
             {0.74f, 0.039f + puff, 0.033f + puff, -0.005f, 0.105f + breadth},
             {0.759f, 0.040f + puff, 0.034f + puff, 0, 0.101f + breadth},
             {0.777f, 0.037f, 0.032f, 0, 0.094f + breadth},
             {0.790f, 0.027f, 0.027f, -0.002f, 0.083f + breadth},
             {0.799f, 0.014f, 0.015f, -0.003f, 0.070f + breadth}}};
        const Cloth cloth = cut == Bodice ? Linen : cut == Doublet ? Hem : Coat;
        const bool leather = cut == Courier || cut == Mantle;
        const bool covered = pauldron(side);
        const auto garment = [&](float t, float z) {
            const auto row = profile(sections, z);
            const float c = std::cos(t), s = std::sin(t);
            const float elbowFold = z - 0.60f + 0.0075f * s * side;
            const float gather = (0.0017f + puff * 0.33f) * ridge((z - 0.507f) / 0.042f);
            const float folds =
                gather * (0.68f * std::cos(8 * t + 27 * z) + 0.47f * std::sin(5 * t - 14 * z)) +
                (0.002f + 0.0015f * c) * ridge(elbowFold / 0.04f) * std::sin(235 * elbowFold + 3.3f * c) +
                0.0016f * ridge((z - 0.715f) / 0.055f) * std::sin(6 * t - 19 * z + 0.6f * s) +
                0.0017f * ridge((z - 0.523f) / 0.035f) * std::sin(182 * z + 3 * s + 0.9f * c);
            const float slope = ramp(0.583f, 0.485f, z) * c * row.depth * 0.38f;
            // Thin the padding where it slides inside the shoulder shell.
            const float padding = covered ? 1 - 0.64f * ramp(0.721f, 0.777f, z) : 1;
            const float y = side * row.y + s * (row.width + folds) * padding;
            const float cap = side * handed * .002f - shoulderDrop(y);
            Vec3 p(row.x + c * (row.depth + folds) * padding, y, z + slope + cap * ramp(.721f, .783f, z));
            if (style == Outfit::Resident && z > .65f) {
                // Ease the cap over the armhole. A short gathered seam runs
                // into two slanted compression folds below the deltoid.
                const float across = side * s;
                const float fullness = ridge((z - .767f) / .029f);
                const float seam = across + .35f - 5.f * (z - .75f);
                const float pinch = z - .736f + .026f * across + .004f * handed * side;
                const float pleats =
                    (.004f * foldLip(seam / .30f) + .0028f * foldLip((seam - .56f) / .34f)) * fullness;
                const float tuck = .0037f * foldLip(pinch / .011f) +
                                   .0027f * foldLip((pinch + .024f - .008f * across) / .013f);
                p.x += c * (pleats + tuck + .0035f * fullness);
                p.z += .0026f * ramp(.721f, .767f, z) * ramp(.045f, .073f, std::abs(y));
            }
            return p;
        };
        patch(28, 48, true, [&](float u, float v) {
            const float z = 0.479f + (covered ? 0.299f : 0.32f) * v;
            const auto p = garment(kTurn * u, z);
            const bool upper = z > 0.677f;
            const auto uv = fabricUV(cloth, mirror(2 * u), mirror((cloth == Linen ? 8 : 4) * v));
            Binding bind = upper ? Binding{arm, Spine, ramp(0.707f, 0.795f, z)}
                                 : Binding{elbow, arm, ramp(0.565f, 0.643f, z)};
            bind.roughness = cloth == Linen ? 0.83f : 0.89f;
            return Sample{p, uv, bind};
        });
        // Fold the cuff back inside on both rims. Tilt the opening with
        // the forearm, leaving the two wrist bones visible below the seam.
        const float band = leather ? 0.038f : 0.029f;
        const auto cuff = [&](float t, float v, float ease) {
            const float c = std::cos(t), s = std::sin(t);
            const float tuck = 0.0065f * std::pow(std::abs(2 * v - 1), 10.0f);
            const float z = 0.458f + v * band;
            const auto row = profile(sections, z);
            const float r = 0.021f + 0.006f * v + ease - tuck;
            return Vec3(row.x + r * c, side * row.y + (r - 0.004f) * s, z + 0.37f * r * c);
        };
        const auto banding = [&](Cloth material, float base, float width, float ease, int rows) {
            patch(24, rows, true, [&](float u, float v) {
                const auto p = cuff(kTurn * u, base + width * v, ease);
                return Sample{
                    p, fabricUV(material, mirror(2 * u), v), {elbow, elbow, 0, leather ? 0.51f : 0.81f, 0}};
            });
        };
        banding(leather ? Leather : Hem, 0, 1, 0, 10);
        banding(leather ? Dark : Linen, 0.1f, 0.084f, 0.001f, 2);
        banding(leather ? Dark : Linen, 0.82f, 0.04f, 0.0008f, 1);
        oval(Brass, elbow, cuff(0.95f * side, 0.51f, 0.0007f), {0.003f, 0.003f, 0.003f}, 8);
        fingers(side);
    }

    // A split, folded stand. Each half turns into the shirt at the bottom and
    // rolls out at the slit. At the top the cloth folds over a few millimetres
    // clear of the neck and runs down inside, so the skin meets it out of sight
    // and the head can turn without cutting through the rim.
    void collar() {
        const bool linen = cut == Bodice || cut == Mantle;
        const bool shirt = style == Outfit::Resident && cut == Bodice;
        // This collar lies over a waistcoat. At the height of the shirt
        // the two would intersect along a ragged line.
        const bool layered = style == Outfit::Resident && cut == Doublet;
        const auto cloth = linen ? Linen : cut == Doublet || style == Outfit::Resident ? Hem : Leather;
        const float rise = cut == Doublet || cut == Mantle ? .024f : .020f;
        for (float side : {-1.0f, 1.0f}) {
            const auto fold = [&](float u, float v, float lift) {
                const float span = side > 0 ? u : 1 - u;
                const float gap = (cut == Doublet ? .19f : shirt ? .64f : .43f) * v * v;
                const float t = side * (0.5f * kTurn * span + (1 - span) * gap);
                const float c = std::cos(t), s = std::sin(t);
                const float throat = ramp(0.25f, 1.0f, c);
                const float point = shirt ? .018f * ridge((span - .08f) / .105f) : 0;
                const float base = .810f - (linen ? .017f : .028f) * throat - point;
                const float top = ramp(.36f, .86f, v), inside = ramp(.84f, 1, v);
                const auto line = chest(t, base + (.82f - base) * v * (2 - v));
                const float z = line.z + rise * top * (1 - .42f * throat) - .0125f * inside;
                const auto shoulder = glm::mix(line, neckSkin(t, z), top);
                // Keep the hem even where it rests on the cloth below.
                const float gather = (0.00084f * std::cos(9 * t + v) + 0.00056f * std::sin(6 * t - 5 * v)) *
                                     ramp(0, .45f, v) * (1 - inside);
                const float roll =
                    (.0022f + .23f * point) * std::sin(kTurn * .5f * v) + .002f * ridge(span * 18);
                // The nape is fuller than the throat.
                const float rim = .002f * ramp(.45f, .84f, v) + .002f * top * ramp(-.2f, -.9f, c);
                // Lie over the waistcoat with its binding. Elsewhere tuck the
                // hem into the shirt.
                const float over = shirt     ? ramp(.29f, .65f, std::abs(s))
                                   : layered ? ramp(.08f, .30f, std::abs(s))
                                             : 0;
                const float facing = .0073f * over * ramp(.83f, .18f, v);
                const float tuck = .004f * (1 - over) * ramp(.12f, 0, v);
                const float stand = glm::mix(.003f + roll + rim, -.0012f, inside);
                const float ease = stand + facing + gather + lift - tuck;
                return Vec3(shoulder.x + c * ease, shoulder.y + s * ease, z + 0.62f * gather);
            };
            panel(cloth, 30, 14, [&](float u, float v) { return fold(u, v, 0); }, false, 0.68f, 2);
            panel(linen ? Linen : Dark, 30, 2, [&](float u, float v) {
                return fold(u, (shirt ? .14f : .70f) + .052f * v,
                            .00062f + .0006f * std::sin(kTurn * .5f * v));
            });
        }
        if (!linen)
            oval(Brass, Spine, chest(0, 0.803f, 0.0065f), {0.0025f, 0.0036f, 0.0036f}, 10);
    }

    // The belt sits low on the carrying side. Its tongue, keeper and
    // punched holes follow the same curvature as the leather underneath.
    void belt() {
        const float waist = (skirt ? 0.073f : 0.082f) + 0.012f * build;
        const float width = beltWidth();
        const auto strap = [&](float t, float v, float lift) {
            const float c = std::cos(t), s = std::sin(t);
            const float z = beltLevel(c, s) + width * (v - 0.5f);
            const float radial = lift - 0.0025f * std::pow(std::min(1.f, std::abs(2 * v - 1)), 8.0f);
            return Vec3(c * (0.084f - 0.006f * v + radial), s * (0.106f + (waist - 0.092f) * v + radial), z);
        };
        panel(
            cut == Bodice ? Hem : Leather, 52, 8,
            [&](float u, float v) {
                const float t = kTurn * (u - .5f);
                const auto p = strap(t, v, 0);
                // Turn the top edge into the shirt beyond the stitching.
                // It follows the waist even on a narrow or twisted torso.
                return v == 1 ? chest(t, p.z, -.003f) : p;
            },
            false, 0.72f, 4, true);
        for (float line : {0.126f, 0.874f}) {
            panel(
                Dark, 52, 1,
                [&](float u, float v) {
                    return strap(kTurn * (u - 0.5f), line + 0.036f * (v - 0.5f), 0.00056f);
                },
                false, 1, 4, true);
        }
        // Hammered frame, a separate pin and a leather keeper.
        panel(
            Brass, 32, 6,
            [&](float u, float v) {
                const float a = kTurn * u, b = kTurn * (v - 0.5f);
                const float y = 0.22f + 0.024f * std::cos(b);
                const float h = 0.50f + 0.0025f * std::cos(b) / width;
                return strap(y * std::cos(a), 0.5f + h * std::sin(a), 0.004f + 0.0024f * std::sin(b));
            },
            false, 1, 1, true);
        panel(Brass, 8, 4, [&](float u, float v) {
            return strap(-0.20f + 0.42f * u, 0.45f + v * 0.1f, 0.005f + 0.0016f * std::sin(0.5f * kTurn * v));
        });
        panel(Leather, 5, 6, [&](float u, float v) {
            return strap(0.38f * handed + 0.12f * (u - 0.5f), v,
                         0.0015f + 0.0025f * std::sin(0.5f * kTurn * u));
        });
        for (int i = 0; i < 4; ++i)
            oval(Dark, Pelvis, strap(-handed * (0.31f + 0.081f * i), 0.5f, 0.00057f),
                 {0.001f, 0.0017f, 0.0016f}, 6);
    }

    // The cut and its binding use a single pattern. Folds travel from
    // the belt down to the hem and widen as the cloth hangs free.
    void drape() {
        constexpr std::array<Section, 8> gown{{{0.088f, 0.168f, 0.18f},
                                               {0.127f, 0.163f, 0.175f},
                                               {0.195f, 0.154f, 0.163f},
                                               {0.282f, 0.137f, 0.148f},
                                               {0.383f, 0.113f, 0.127f},
                                               {0.465f, 0.094f, 0.115f},
                                               {0.503f, 0.084f, 0.107f},
                                               {0.535f, 0.076f, 0.097f}}};
        constexpr std::array<Section, 4> coat{{{0.398f, 0.108f, 0.128f},
                                               {0.445f, 0.098f, 0.121f},
                                               {0.483f, 0.089f, 0.112f},
                                               {0.535f, 0.078f, 0.100f}}};
        const float hem = skirt ? 0.088f : 0.398f;
        const auto skirtPoint = [&](float t, float v, float lift) {
            const float c = std::cos(t), s = std::sin(t);
            const float z = hem + v * (0.535f - hem);
            const auto row = skirt ? profile(gown, z) : profile(coat, z);
            const float fall = ramp(1, 0.31f, v);
            const float flare = skirt ? (build - 0.62f) * 0.018f : 0;
            const float bias = 0.052f * handed * std::sin(3 * t + 5 * v) + 0.092f * v;
            const float wave =
                std::cos(12 * (t + bias)) + 0.52f * std::sin(7 * t - 3 * v) + 0.26f * std::cos(19 * t - v);
            const float fold = (skirt ? 0.0076f : 0.0036f) * wave * (0.23f + 0.77f * fall);
            const float ripple =
                (skirt ? 0.004f : 0.0021f) * fall * (std::sin(4 * t + handed) + 0.42f * wave);
            // The rear panel rests against the ground in the fall pose.
            const float depth = std::min(row.depth + fold + lift,
                                         row.depth + (skirt ? 0.008f : 0.0045f) + 0.024f * ramp(-1, 0, c));
            return Vec3(c * depth, s * (row.width + fold + lift + flare * fall), z + ripple);
        };
        const auto drapeWeight = [&](Vec3 p, float t, Cloth material) {
            const float side = std::abs(std::sin(t));
            const float weight =
                ramp(0, 0.58f, side) * std::clamp((0.522f - p.z) / (skirt ? 0.405f : 0.114f), 0.f, 1.f);
            return Binding{Pelvis, p.y > 0 ? LeftWing : RightWing, weight,
                           material == Leather ? 0.53f : 0.85f, 0};
        };
        const auto strip = [&](Cloth material, float begin, float end, float lift, int rows) {
            patch(80, rows, true, [&](float u, float v) {
                const float t = kTurn * (u - 0.5f);
                const auto p = skirtPoint(t, begin + (end - begin) * v, lift);
                const auto uv = fabricUV(material, mirror(6 * u),
                                         rows > 3 ? mirror((skirt ? 3 : 1) * v) : 0.4f + v * 0.2f);
                return Sample{p, uv, drapeWeight(p, t, material)};
            });
        };
        strip(skirt || cut == Bodice ? Hem : Coat, 0, 1, 0, skirt ? 24 : 12);
        strip(skirt ? Coat : Leather, 0, skirt ? 0.045f : 0.0625f, 0.0019f, 3);
        if (skirt && fullSleeve)
            strip(Linen, 0.053f, 0.058f, 0.00185f, 1);
        if (style == Outfit::Worker) {
            // An apron continues below the belt. Use the same windings
            // and bone weights as the cloth it rests on.
            patch(20, 12, false, [&](float u, float v) {
                const float t = (2 * u - 1) * (0.91f - 0.20f * v);
                const auto p = skirtPoint(t, (skirt ? 0.26f : 0.058f) * (1 - v) + v, 0.004f);
                return Sample{p, fabricUV(Leather, u, mirror(2 * v)), drapeWeight(p, t, Leather)};
            });
        }
        if (style != Outfit::Resident) {
            for (u32 i = 0; i < rank; ++i) {
                const float line = 0.11f + i * 0.047f;
                strip(Linen, line, line + 0.019f, 0.0019f, 1);
            }
        }
    }

    // Costume-specific construction shares this figure's surface,
    // tailoring profiles and binding helpers.
#include "actor_costume.inc"

    void body() {
        const bool vest = cut == Bodice || cut == Doublet;
        const Cloth shirt = vest ? Linen : Coat;
        panel(
            shirt, 56, 38, [&](float u, float v) { return chest(kTurn * (u - 0.5f), 0.522f + v * 0.298f); },
            false, 2, 4, true);
        if (!cowled() && !plate())
            collar();
        if (vest)
            waistcoat();
        else if (cut == Mantle && style != Outfit::Monk && style != Outfit::Cleric)
            mantle();
        else if (cut == Courier)
            baldric();

        belt();
        if (cut == Courier || cut == Doublet) {
            // Tuck the loop under the belt on the low side of the strap.
            const float y = -0.065f * handed;
            loft(Leather, Pelvis,
                 {{0.46f, 0.006f, 0.012f, 0.087f, y},
                  {0.469f, 0.019f, 0.03f, 0.087f, y},
                  {0.488f, 0.023f, 0.032f, 0.084f, y},
                  {0.52f, 0.023f, 0.029f, 0.07f, y},
                  {0.533f, 0.009f, 0.018f, 0.059f, y}},
                 18);
            loft(Dark, Pelvis,
                 {{0.495f, 0.025f, 0.033f, 0.083f, y},
                  {0.509f, 0.025f, 0.033f, 0.078f, y},
                  {0.526f, 0.02f, 0.026f, 0.065f, y}},
                 18);
            oval(Brass, Pelvis, {0.106f, y, 0.499f}, {0.004f, 0.006f, 0.006f}, 10);
        }
        drape();
    }
};
} // namespace

FingerPose curlFingers(const Rig& rig, bool left, float curl) {
    if ((rig.body != Body::Human && rig.body != Body::Skirt) || armed(rig.costume.style) ||
        !std::isfinite(rig.height) || !(rig.height > 0) || !std::isfinite(curl))
        return {};
    Actor hand;
    hand.rig = rig;
    Figure figure{hand, rig.variant};
    FingerPose pose;
    constexpr auto count = 5 * (13 * 17 + 7 * 6);
    pose.positions.reserve(count);
    pose.normals.reserve(count);
    figure.fingers(left ? 1.f : -1.f, std::clamp(curl, 0.f, 1.f), &pose);
    return pose;
}

void buildFigure(Actor& actor, const core::Image& front, u32 variant, const ResidentArt* art,
                 ActorDetail detail) {
    Figure figure{actor, variant};
    const u32 pigment = variant * 2654435761u;
    // Choose the sheet independently of the column. Missing art must not
    // change the underlying facial proportions, pose or wardrobe.
    const bool extra = art && !art->extraFaces.empty() && (art->faces.empty() || (pigment & (1u << 28)));
    const u32 tile = (pigment >> 30) + (figure.skirt ? 0u : 4u) + (extra ? 8u : 0u);
    constexpr std::array<Vec3, 16> tones{
        Vec3(207, 151, 122), Vec3(184, 127, 94),  Vec3(193, 138, 109), Vec3(117, 68, 45),
        Vec3(201, 141, 109), Vec3(168, 106, 77),  Vec3(188, 130, 103), Vec3(110, 69, 47),
        Vec3(194, 162, 147), Vec3(182, 135, 107), Vec3(191, 147, 118), Vec3(157, 106, 76),
        Vec3(192, 148, 133), Vec3(181, 132, 105), Vec3(181, 132, 105), Vec3(132, 88, 67)};
    constexpr std::array<Vec3, 16> shades{
        Vec3(81, 41, 23),   Vec3(48, 29, 20), Vec3(103, 79, 60),   Vec3(43, 27, 22),
        Vec3(145, 107, 68), Vec3(53, 32, 19), Vec3(92, 84, 78),    Vec3(40, 24, 19),
        Vec3(148, 92, 57),  Vec3(53, 37, 32), Vec3(133, 124, 113), Vec3(36, 26, 22),
        Vec3(129, 68, 35),  Vec3(46, 31, 22), Vec3(123, 111, 98),  Vec3(58, 50, 48)};
    // A different slice of the same stable ID lets each complexion carry
    // the full range of hair colours. Keep the original trim under hats.
    constexpr std::array<Vec3, 8> uncovered{Vec3(33, 25, 27),   shades[0], shades[2], Vec3(126, 84, 47),
                                            Vec3(125, 114, 98), shades[3], shades[1], Vec3(108, 54, 33)};
    const auto tint = figure.skirt && !hasHeadwear(actor.rig.costume.style) && tile != 10
                          ? uncovered[(pigment >> 20) & 7]
                          : shades[tile];
    const auto hair = sample(front, 0.02f, 0.09f, {88, 53, 25}) * 0.10f + tint * 0.90f;
    const auto skin = tones[tile];
    actor.surface.picture = wardrobe(front, skin, hair, art, variant, actor.rig.costume);
    paintHands(actor.surface.picture, skin, variant);
    figure.head(variant, skin, hair, art, tile, detail);
    figure.body();
    figure.limb(1);
    figure.limb(-1);
    figure.equip();
}
} // namespace mm6r::assets
