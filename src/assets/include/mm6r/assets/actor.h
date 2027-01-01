#pragma once

#include "mm6r/assets/sprite_volume.h"
#include "mm6r/data/object_lists.h"

#include <glm/mat4x4.hpp>

#include <array>
#include <iosfwd>
#include <map>
#include <vector>

namespace mm6r::assets {

enum class Body {
    Human,
    Skirt,
    Upright,
    FourFeet,
    Wings,
    Segmented,
    Spider,
    Bat,
    Rat,
    Cobra,
    Drake,
    Hydra,
    Serpent,
    Cockatrice,
    Undead,
    Feral,
    Elemental,
    Fiend,
    Construct,
    Aberration,
    Count
};
enum class Outfit {
    Resident,
    Archer,
    Barbarian,
    Cleric,
    Druid,
    Dwarf,
    Chain,
    Leather,
    Guard,
    Knight,
    Merchant,
    Monk,
    Noble,
    Sorcerer,
    Thief,
    Titan,
    Worker
};
struct Costume {
    Outfit style = Outfit::Resident;
    u32 rank = 0;
};
[[nodiscard]] constexpr bool hasHeadwear(Outfit style) {
    return style != Outfit::Resident && style != Outfit::Barbarian && style != Outfit::Noble &&
           style != Outfit::Worker && style != Outfit::Leather;
}
[[nodiscard]] constexpr bool armed(Outfit style) {
    return style == Outfit::Archer || style == Outfit::Barbarian || style == Outfit::Cleric ||
           style == Outfit::Druid || style == Outfit::Dwarf || style == Outfit::Chain ||
           style == Outfit::Leather || style == Outfit::Guard || style == Outfit::Knight ||
           style == Outfit::Sorcerer || style == Outfit::Titan;
}
enum Joint : u8 {
    Pelvis,
    Spine,
    Neck,
    Head,
    LeftArm,
    LeftElbow,
    LeftHand,
    RightArm,
    RightElbow,
    RightHand,
    LeftHip,
    LeftKnee,
    LeftFoot,
    RightHip,
    RightKnee,
    RightFoot,
    LeftWing,
    RightWing,
    Tail,
    Tip,
    JointCount
};

// Passed in v_range.y by vs_skin. A wet eye reflects the environment
// differently from equipment, even when both have the same roughness.
enum class ActorMaterial : i8 { Hair = -1, Default = 0, Skin = 1, Cornea = 2 };

struct Binding {
    Joint first, second;
    ActorMaterial material;
    float blend;
    float roughness, metalness;

    constexpr Binding(Joint a = Pelvis, Joint b = Pelvis, float weight = 0, float rough = .75f,
                      float metal = 0, ActorMaterial finish = ActorMaterial::Default)
        : first(a), second(b), material(finish), blend(weight), roughness(rough), metalness(metal) {}
};
struct Rig {
    Body body = Body::Upright;
    std::array<Vec3, JointCount> pivots{};
    float height = 0;
    float lyingHeight = 0;
    u32 variant = 0;
    float stride = 0;
    Costume costume;
    // Distance between two successive contacts of the same foot, in model units.
    [[nodiscard]] float strideLength() const noexcept {
        if (stride > 0)
            return stride;
        switch (body) {
        case Body::Skirt:
            return height * 0.52f;
        case Body::Human:
            return height * 0.60f;
        case Body::Spider:
            return height * 0.51f;
        case Body::Rat:
            return height * 0.44f;
        default:
            return 0;
        }
    }
};
struct FingerSpan {
    u32 first = 0, count = 0;
};
struct FingerPose {
    std::vector<Vec3> positions, normals;
};
// Rest-space finger and nail vertices for one unarmed hand, from open to closed.
[[nodiscard]] FingerPose curlFingers(const Rig& rig, bool left, float curl);
struct Actor {
    ModelPart surface;
    Rig rig;
    std::vector<Binding> skin;
    // Full mesh only. Left, then right. Vertex order matches curlFingers.
    std::array<FingerSpan, 2> fingers{};
};
// The neutral head in the same local axes as the facial rig, in
// thousandths of standing height. The one open boundary runs from
// the nape around the throat in the same order as the figure's collar.
struct HeadSculpt {
    static constexpr int kNeck = 48;
    std::vector<Vec3> points;
    std::vector<std::array<u16, 4>> quads;
    std::vector<u16> neck;

    // A missing or malformed sculpt leaves the generated head in use.
    [[nodiscard]] static HeadSculpt read(std::istream& input);
    [[nodiscard]] bool fitted() const { return neck.size() == kNeck; }
};

struct ResidentArt {
    core::Image faces;                  // 4 x 2 tiles
    core::Image extraFaces;             // 4 x 2 tiles with their own landmarks
    core::Image fabrics;                // 2 x 2 tiles
    std::map<std::size_t, Body> groups; // standing frame -> outfit
    std::map<std::size_t, u32> variants;
    std::map<std::size_t, Costume> costumes;
    HeadSculpt head{};
    [[nodiscard]] Costume costume(std::size_t first) const {
        const auto entry = costumes.find(first);
        return entry == costumes.end() ? Costume{} : entry->second;
    }
    [[nodiscard]] u32 variant(std::size_t first) const {
        const auto entry = variants.find(first);
        return entry == variants.end() ? 0 : entry->second;
    }
    [[nodiscard]] Body body(std::size_t first) const {
        const auto entry = groups.find(first);
        return entry == groups.end() ? Body::Upright : entry->second;
    }
};
inline constexpr u32 kFaceCount = 1u << 20;
[[nodiscard]] constexpr std::array<u8, 10> faceSettings(u32 id) {
    std::array<u8, 10> settings{};
    for (auto& setting : settings) {
        setting = static_cast<u8>(id & 3);
        id >>= 2;
    }
    return settings;
}
// Joint matrices act on rest positions.
using BonePalette = std::array<glm::mat4, JointCount>;
enum class ActorDetail { Close, Middle, Far };
// Residents sharing an outfit can use different heads. Their bind skeleton stays identical.
// The mesh is always complete. Below Close a fitted head only saves on its painting, which
// reduceActor would shrink anyway.
[[nodiscard]] Actor bindActor(const SpriteViews& standing, Body body = Body::Upright, u32 variant = 0,
                              const ResidentArt* art = nullptr, Costume costume = {},
                              ActorDetail detail = ActorDetail::Close);
// Use the same level and the same rig across the camera, reflections and shadows.
[[nodiscard]] ActorDetail actorDetail(float projectedHeight);
void reduceActor(Actor& actor, ActorDetail detail);
[[nodiscard]] BonePalette animate(const Rig& rig, data::MonsterPose pose, double seconds, float duration);

} // namespace mm6r::assets
