#include "mm6r/assets/actor.h"

#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "actor_models.h"

namespace mm6r::assets {
void buildFigure(Actor& actor, const core::Image& front, u32 variant, const ResidentArt* art,
                 ActorDetail detail);
void animateEyes(BonePalette& palette, const Rig& rig, data::MonsterPose pose, double seconds,
                 float duration);

namespace {
constexpr float kTurn = 2 * std::numbers::pi_v<float>;
constexpr std::array<Joint, JointCount> kParent{
    Pelvis, Pelvis,  Spine,    Neck,   Spine,    LeftArm,   LeftElbow, Spine, RightArm, RightElbow,
    Pelvis, LeftHip, LeftKnee, Pelvis, RightHip, RightKnee, Spine,     Spine, Pelvis,   Tail};

float ramp(float start, float end, float t) {
    const auto x = std::clamp((t - start) / (end - start), 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}

// The bow belongs to the left hand and its string to both. Position the
// nock and grip first, then close each shoulder-elbow-wrist chain without
// stretching the sleeve. The pole keeps the elbow on its own side.
void drawBow(BonePalette& palette, const Rig& rig, float aim, float pull) {
    const float h = rig.height;
    const auto& p = rig.pivots;
    auto sight = glm::translate(palette[Spine], p[Spine]);
    sight = glm::rotate(sight, 0.29f * aim, Vec3(0, 0, 1));
    sight = glm::translate(sight, -p[Spine]);
    const Vec3 grip = glm::mix(Vec3(0.244f, 0.043f, 0.630f), Vec3(0.35f, 0.019f, 0.817f), aim);
    for (const auto arm : {LeftArm, RightArm}) {
        const int elbow = arm + 1, hand = arm + 2;
        const float side = arm == LeftArm ? 1.0f : -1.0f;
        const auto nock = grip - Vec3(0.132f + 0.17f * pull, (1 - aim) * 0.072f, -0.013f);
        const auto held = (arm == LeftArm ? grip : nock) * h;
        const auto bind = Vec3(0.042f, 0.108f * side, 0.42f) * h;
        const auto wrist = glm::rotate(glm::translate(sight, held), -1.171f, Vec3(0, 1, 0));
        palette[hand] = glm::translate(wrist, -bind);
        const Vec3 a(palette[Spine] * Vec4(p[arm], 1));
        const Vec3 b(palette[hand] * Vec4(p[hand], 1));
        const float upper = glm::length(p[elbow] - p[arm]);
        const float lower = glm::length(p[hand] - p[elbow]);
        const float reach = glm::length(b - a);
        const auto axis = (b - a) / reach;
        const float along = (upper * upper - lower * lower + reach * reach) / (2 * reach);
        const float bend = std::sqrt(std::max(0.0f, upper * upper - along * along));
        const auto elbowPole = glm::mix(
            Vec3(-0.24f, side, -1), arm == RightArm ? Vec3(-1.55f, -1, -0.35f) : Vec3(-0.2f, 1, -0.5f), aim);
        const auto pole = Vec3(sight * Vec4(elbowPole, 0));
        const auto middle = a + along * axis + bend * glm::normalize(pole - glm::dot(pole, axis) * axis);
        const auto link = [&](int joint, Vec3 from, Vec3 to) {
            const auto rest = p[joint + 1] - p[joint];
            const auto towards = to - from;
            const auto normal = glm::cross(rest, towards);
            auto m = glm::translate(glm::mat4(1), from);
            const float length = glm::length(normal);
            if (length > 0)
                m = glm::rotate(m, std::atan2(length, glm::dot(rest, towards)), normal / length);
            palette[joint] = glm::translate(m, -p[joint]);
        };
        link(arm, a, middle);
        link(elbow, middle, b);
    }
}

void joints(Rig& rig, Vec3 span, Vec3 centre) {
    const float h = rig.height;
    const bool four = rig.body == Body::FourFeet;
    const bool fitted = rig.body == Body::Human || rig.body == Body::Skirt;
    auto& p = rig.pivots;
    const float arms = fitted ? 0.112f * h : std::min(span.y * 0.34f, 0.166f * h);
    const float hips = fitted ? 0.057f * h : std::min(span.y * 0.21f, 0.121f * h);
    const auto at = [&](float x, float y, float z) { return Vec3(centre.x + x, centre.y + y, z * h); };
    p[Pelvis] = at(four ? -span.x * 0.21f : 0, 0, 0.51f);
    p[Spine] = at(0, 0, 0.578f);
    p[Neck] = at(four ? span.x * 0.21f : 0, 0, four ? 0.62f : 0.792f);
    p[Head] = at(four ? span.x * 0.32f : 0.008f * h, 0, four ? 0.71f : 0.86f);
    for (int i : {0, 1}) {
        const float side = i ? -1.0f : 1.0f;
        int a = i ? RightArm : LeftArm, leg = i ? RightHip : LeftHip;
        p[a] = at(four ? span.x * 0.24f : 0, arms * side, four ? 0.54f : 0.768f);
        p[a + 1] = at(four ? span.x * 0.25f : -0.018f * h, arms * side * 1.17f, four ? 0.285f : 0.604f);
        p[a + 2] = at(four ? span.x * 0.28f : 0.03f * h, arms * side * 1.15f, four ? 0.075f : 0.468f);
        p[leg] = at(four ? -span.x * 0.24f : 0, hips * side, 0.51f);
        p[leg + 1] = at(four ? -span.x * 0.29f : 0.014f * h, hips * side, 0.286f);
        p[leg + 2] = at(four ? -span.x * 0.25f : 0, hips * side, 0.06f);
        p[i ? RightWing : LeftWing] = at(0, span.y * 0.11f * side, 0.65f);
    }
    p[Tail] = at(-span.x * 0.16f, 0, 0.39f);
    p[Tip] = at(-span.x * 0.32f, 0, 0.26f);
}

// The same rest position on both sides of a projection seam must always
// get the same weights. Join neighbouring bones over a band at each joint.
Binding weights(const Rig& rig, Vec3 rest, Vec3 span, Vec3 centre) {
    const auto at = (rest - Vec3(centre.x, centre.y, 0)) / rig.height;
    const float z = at.z, x = at.x, y = std::abs(at.y);
    const bool left = at.y >= 0;
    const auto hip = left ? LeftHip : RightHip;
    const auto arm = left ? LeftArm : RightArm;
    const auto chain = [z](Joint base, float high, float mid, float low, Joint parent) {
        const auto hinge = static_cast<Joint>(base + 1), tip = static_cast<Joint>(base + 2);
        if (z > (mid + high) * 0.5f)
            return Binding{base, parent, ramp(high - 0.085f, high + 0.055f, z)};
        if (z > (low + mid) * 0.5f)
            return Binding{hinge, base, ramp(mid - 0.062f, mid + 0.068f, z)};
        return Binding{tip, hinge, ramp(low - 0.035f, low + 0.044f, z)};
    };
    const bool four = rig.body == Body::FourFeet;
    const float along = x * rig.height / span.x;
    if (rig.body == Body::Segmented || (four && along < -0.35f)) {
        if (along < -0.21f)
            return {Tail, Tip, ramp(-0.21f, -0.46f, along)};
        if (along < 0)
            return {Pelvis, Tail, ramp(0, -0.21f, along)};
        if (along > 0.24f)
            return {Spine, Head, ramp(0.24f, 0.41f, along)};
        return {Pelvis, Spine, ramp(0, 0.24f, along)};
    }
    if (four) {
        if (z < 0.565f)
            return chain(x > 0 ? arm : hip, 0.51f, 0.29f, 0.068f, x > 0 ? Spine : Pelvis);
        if (along > 0.13f)
            return {Spine, Head, ramp(0.13f, 0.33f, along)};
        return {Pelvis, Spine, ramp(-0.33f, 0.13f, along)};
    }
    if (rig.body == Body::Wings && y > 0.106f && z > 0.26f)
        return {Spine, left ? LeftWing : RightWing, ramp(0.106f, 0.29f, y)};
    if (y > std::min(0.108f, span.y / rig.height * 0.30f) && z > 0.37f && z < 0.83f)
        return chain(arm, 0.778f, 0.604f, 0.46f, Spine);
    if (z < 0.56f)
        return chain(hip, 0.51f, 0.286f, 0.06f, Pelvis);
    if (z < 0.727f)
        return {Pelvis, Spine, ramp(0.53f, 0.69f, z)};
    if (z < 0.81f)
        return {Spine, Neck, ramp(0.727f, 0.81f, z)};
    return {Neck, Head, ramp(0.81f, 0.87f, z)};
}

} // namespace

Actor bindActor(const SpriteViews& standing, Body body, u32 variant, const ResidentArt* art, Costume costume,
                ActorDetail detail) {
    const auto& front = standing.front();
    if (front.empty() || std::ranges::none_of(front.pixels(), [](auto p) { return p.a >= 128; }))
        return {};
    Actor out;
    const float h = static_cast<float>(front.height());
    const float w = static_cast<float>(front.width());
    const float d = static_cast<float>(standing[2].width());
    auto& rig = out.rig;
    rig.height = h;
    rig.body = body;
    rig.variant = variant;
    rig.costume = costume;
    if (const auto* model = creatureModel(body)) {
        model->build(out, front, variant);
        return out;
    }
    if (body == Body::Human || body == Body::Skirt) {
        rig.height = h * (costume.style == Outfit::Dwarf ? 0.85f : 0.965f);
        rig.lyingHeight = rig.height * 0.10f;
        joints(rig, {d, w, h}, Vec3(0));
        buildFigure(out, front, variant, art, detail);
        // Free the centre fold from the belt so it can settle against the
        // ground independently. Fitted figures have no anatomical tail.
        for (auto& binding : out.skin) {
            if (binding.second == LeftWing || binding.second == RightWing)
                binding.first = Tail;
        }
        return out;
    }
    out.surface = spriteVolume(standing);
    if (out.surface.indices.empty() && d > 0) {
        SpriteViews reduced;
        reduced[0] = front;
        out.surface = spriteVolume(reduced);
    }
    if (out.surface.indices.empty())
        return {};
    Vec3 low(h * 8), high(-h * 8);
    for (auto p : out.surface.positions) {
        low = glm::min(low, p);
        high = glm::max(high, p);
    }
    const Vec3 span = glm::max(high - low, Vec3(1));
    const Vec3 centre = (high + low) * 0.5f;
    rig.height = span.z;
    rig.lyingHeight = std::max(0.08f * span.z, -low.x);
    if (span.x > span.z * 1.64f && span.y < span.x * 0.73f)
        rig.body = Body::Segmented;
    else if (span.x > span.z * 0.91f && span.y > span.z * 0.69f)
        rig.body = Body::FourFeet;
    else if (span.y > span.z * 0.79f)
        rig.body = Body::Wings;
    joints(rig, span, centre);
    out.skin.reserve(out.surface.positions.size());
    for (auto& p : out.surface.positions) {
        p.z -= low.z;
        out.skin.push_back(weights(rig, p, span, centre));
    }
    return out;
}

BonePalette animate(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    if (const auto* model = creatureModel(rig.body))
        return model->animate(rig, pose, seconds, duration);
    using Pose = data::MonsterPose;
    const float h = rig.height;
    const float time = static_cast<float>(std::fmod(std::max(seconds, 0.0), 3600.0));
    const bool walk = pose == Pose::Walking;
    const bool four = rig.body == Body::FourFeet;
    const auto phase = static_cast<float>(std::clamp(seconds / std::max(0.1f, duration), 0.0, 1.0));
    // A fitted walking period is derived from world speed and model scale.
    // Clamping it to the source clip's cadence would slide the planted foot.
    const float period =
        walk && rig.strideLength() > 0 && duration > 0 ? duration : std::clamp(duration, 0.64f, 1.4f);
    const float progress = static_cast<float>(std::fmod(std::max(seconds, 0.0), period) / period);
    const float cycle = kTurn * progress;
    const float swing = walk ? std::sin(cycle) : 0;
    const float breath = std::sin(time * 2.6f);
    const float fall = pose == Pose::Dead ? 1.0f : pose == Pose::Dying ? ramp(0.04f, 0.96f, phase) : 0.0f;
    const float life = 1 - fall;
    const float reach = ramp(0, 0.32f, phase) * (1 - ramp(0.63f, 1, phase));
    const float strike = ramp(0.26f, 0.55f, phase) * (1 - ramp(0.59f, 1, phase));
    const float flinch = pose == Pose::Hit ? reach : 0;
    const float attack = pose == Pose::MeleeAttack ? strike : 0;
    const float aim = pose == Pose::RangedAttack ? reach : 0;
    const float shift = pose == Pose::Fidget ? reach : 0;
    const bool skirt = rig.body == Body::Skirt;
    const bool fitted = skirt || rig.body == Body::Human;
    const bool stepping = fitted && walk && h > 0;
    const float bob = stepping ? 0.004f + (skirt ? 0.014f : 0.019f) * swing * swing : 0.014f * swing * swing;
    std::array<Vec3, JointCount> angles;
    angles.fill(Vec3(0));
    angles[Pelvis] = {0.036f * swing, -fall * (kTurn * 0.25f) - 0.15f * flinch, 0.085f * swing};
    angles[Spine] = {-0.083f * swing, 0.038f * breath * life + 0.24f * attack - 0.21f * flinch + fall * 0.11f,
                     -0.17f * swing + 0.47f * attack - 0.29f * aim};
    angles[Neck] = {0, -0.022f * breath * life, -0.22f * shift};
    angles[Head] = {0.07f * shift, 0.12f * flinch + 0.08f * fall,
                    0.094f * life * std::sin(time * 1.59f) + 0.4f * shift - 0.28f * attack};
    if (stepping) {
        // Turn the advancing hip forward and carry the chest over the supporting leg.
        angles[Pelvis] = {0, 0, -0.065f * swing};
        angles[Spine] = {0.052f * std::cos(cycle), 0.035f + 0.016f * breath, 0.147f * swing};
        angles[Neck].x = -0.72f * angles[Spine].x;
        angles[Neck].z = -0.066f * swing;
    }
    std::array<Vec3, 2> drape{Vec3(0), Vec3(0)};
    for (int i : {0, 1}) {
        const float side = i ? -1.0f : 1.0f;
        const auto a = i ? RightArm : LeftArm, leg = i ? RightHip : LeftHip;
        const float stride = swing * side;
        const float lift = walk ? std::max(0.0f, side * std::cos(cycle)) : 0;
        if (stepping) {
            // The planted foot travels at constant speed relative to the body.
            // Ease it forward on the return stroke, rolling off the toe and onto the heel.
            const float t = std::fmod(progress + (i ? 0.25f : 0.75f), 1.0f);
            const float travel = rig.strideLength() * (0.24f - t + ramp(0.55f, 1, t));
            const float air = std::sin(0.5f * kTurn * std::max(0.0f, t - 0.55f) / 0.45f);
            const float clearance = 0.033f * air * air;
            const float roll = 0.29f * ramp(0.435f, 0.58f, t) * (1 - ramp(0.58f, 0.83f, t)) -
                               0.13f * (1 - ramp(0, 0.10f, t) + ramp(0.80f, 0.965f, t));
            const float pivot = h * (roll > 0 ? 0.102f : -0.036f); // Sole endpoints in Figure::limb.
            const auto& hip = rig.pivots[leg];
            const auto& knee = rig.pivots[leg + 1];
            const auto& ankle = rig.pivots[leg + 2];
            const float c = std::cos(roll), s = std::sin(roll);
            const float x = travel + ankle.z * s + pivot * (1 - c) + hip.y * std::sin(angles[Pelvis].z);
            const float down = hip.z - h * (bob + clearance) - ankle.z * c - pivot * s;

            // Solve the two links in the sagittal plane. The rest knee already
            // has a slight bend, so measure both rotations from the bind pose.
            const Vec3 thigh = knee - hip, shin = ankle - knee;
            const float femur = glm::length(thigh), tibia = glm::length(shin);
            const float cosine = (x * x + down * down - femur * femur - tibia * tibia) / (2 * femur * tibia);
            const float bend = std::acos(std::clamp(cosine, -1.0f, 1.0f));
            const float forward =
                std::atan2(x, down) + std::atan2(tibia * std::sin(bend), femur + tibia * std::cos(bend));
            const float rest = std::atan2(thigh.x, -thigh.z);
            angles[leg] = {0, rest - forward, -angles[Pelvis].z};
            angles[leg + 1].y = bend - rest + std::atan2(shin.x, -shin.z);
            angles[leg + 2].y = roll - angles[leg].y - angles[leg + 1].y;
            const float kneeShift = femur * std::sin(forward) - thigh.x;
            drape[i] = skirt ? Vec3(0.48f * x + 0.15f * kneeShift, 0, h * (bob + 0.012f + 0.55f * clearance))
                             : Vec3(0.42f * kneeShift, 0, 0.08f * std::abs(kneeShift));
        } else {
            angles[leg] = {side * fall * 0.23f, -0.43f * stride - 0.36f * lift, 0};
            angles[leg + 1] = {0, 0.73f * lift + 0.18f * fall, 0};
            angles[leg + 2] = {0, 0.40f * stride - 0.37f * lift, 0};
        }
        if (four) {
            angles[a] = {0, 0.4f * stride - attack * 0.78f, 0};
            angles[a + 1] = {0, -0.36f * lift, 0};
        } else {
            const float raise = i && pose == Pose::MeleeAttack ? reach : 0;
            angles[a] = {side * ((fitted ? 0.085f : 0.054f) + 0.24f * flinch + 0.50f * fall + 0.24f * raise +
                                 aim * 0.21f),
                         (stepping ? 0.285f : 0.32f) * stride - raise * 2.42f + attack * 0.59f - 1.36f * aim -
                             0.25f * shift,
                         side * (0.12f * raise - 0.32f * aim)};
            angles[a + 1] = {0,
                             -0.08f - 0.22f * std::abs(stride) - 0.77f * raise + attack * 0.69f -
                                 (i ? 1.5f : 0.12f) * aim - 0.65f * shift,
                             0};
            angles[a + 2] = {0, 0.07f * life * breath, side * attack * 0.34f};
            if (fitted && i && armed(rig.costume.style)) {
                // Carry the weapon above the moving knee. The wrist leads
                // the cutting arc and follows through after the elbow.
                angles[a] = {-0.135f - 0.21f * raise - 0.48f * fall,
                             -0.07f + 0.16f * stride - 1.61f * raise + 0.55f * attack - 0.66f * aim,
                             0.08f + 0.49f * attack};
                angles[a + 1].y = -1.04f - 0.18f * raise + 0.76f * attack + 0.55f * aim;
                angles[a + 2].y = 0.04f + 0.24f * raise + 1.21f * attack + 0.78f * aim;
            }
        }
        if (!fitted)
            angles[i ? RightWing : LeftWing] = {
                side * (life * std::sin(time * 8.0f) * (walk ? 0.68f : 0.28f) - 0.45f * fall), 0, 0};
    }
    angles[Tail] = {0, 0.14f * attack, life * 0.32f * std::sin(time * 3.1f)};
    angles[Tip] = {0, 0, life * 0.38f * std::sin(time * 3.1f - 0.82f)};
    BonePalette palette;
    const float drop = fall * (rig.lyingHeight - rig.pivots[Pelvis].z + rig.pivots[Pelvis].x);
    const auto origin = glm::translate(glm::mat4(1), Vec3(0, 0, drop - h * bob));
    for (std::size_t i = 0; i < JointCount; ++i) {
        // The fitted meshes use the two wing slots for the sides of the hem.
        // Keep the skirt upright even as the supporting knee folds.
        if (fitted && (i == LeftWing || i == RightWing)) {
            palette[i] = glm::translate(palette[Pelvis], drape[i - LeftWing]);
            continue;
        }
        auto transform = glm::translate(i == Pelvis ? origin : palette[kParent[i]], rig.pivots[i]);
        const Vec3 r = angles[i];
        if (r.z != 0)
            transform = glm::rotate(transform, r.z, Vec3(0, 0, 1));
        if (r.y != 0)
            transform = glm::rotate(transform, r.y, Vec3(0, 1, 0));
        if (r.x != 0)
            transform = glm::rotate(transform, r.x, Vec3(1, 0, 0));
        palette[i] = glm::translate(transform, -rig.pivots[i]);
    }
    if (fitted) {
        palette[Tail] = palette[Pelvis];
        if (fall > 0) {
            // Support the fall on the heel and then the back. The legs are
            // mirrored. Project the two bottom sole rings onto the vertical.
            const auto& foot = palette[LeftFoot];
            const auto sole = [&](float x, float z, float depth, float width) {
                const auto centre = foot * Vec4(x * h, rig.pivots[LeftFoot].y, z * h, 1);
                const float dx = depth * foot[0].z, dy = width * foot[1].z;
                return centre.z - h * std::sqrt(dx * dx + dy * dy);
            };
            const float heel =
                std::min(sole(0.033f, 0, 0.069f, 0.033f), sole(0.034f, 0.004f, 0.074f, 0.036f));
            const float hip = (palette[Pelvis] * Vec4(rig.pivots[Pelvis], 1)).z;
            const float lift = std::max(-heel, rig.lyingHeight - hip);
            for (auto& bone : palette)
                bone[3].z += lift;

            // Fold the lower panels up at the waist when the back hem
            // touches down. Their trim shares these same three joints.
            const auto contact = [&](float z, float depth) {
                const float rear = (palette[Pelvis] * Vec4(-depth * h, 0, z * h, 1)).z;
                return -rear / (rig.pivots[Pelvis].z - z * h);
            };
            const float fold =
                skirt ? std::max({contact(0.088f, 0.179f), contact(0.131f, 0.174f), contact(0.195f, 0.162f)})
                      : contact(0.398f, 0.113f);
            if (fold > 0) {
                for (auto joint : {Tail, LeftWing, RightWing}) {
                    palette[joint][2].z -= fold;
                    palette[joint][3].z += fold * rig.pivots[Pelvis].z;
                }
            }
        }
        if (rig.costume.style == Outfit::Archer && h > 0) {
            const auto pull = aim * ramp(0.10f, 0.48f, phase) * (1 - ramp(0.58f, 0.68f, phase));
            drawBow(palette, rig, aim, pull);
        }
        animateEyes(palette, rig, pose, seconds, duration);
    }
    return palette;
}
} // namespace mm6r::assets
