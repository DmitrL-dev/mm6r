#include "mm6r/assets/actor_speech.h"

#include "mm6r/assets/actor_attention.h"
#include "mm6r/assets/actor_gesture.h"
#include "mm6r/assets/atmosphere.h"

#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

#include "actor_lids.h"

namespace mm6r::assets {
namespace {
constexpr double kAttentionRelease = .36;

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

float eyeResponse(float t) {
    return smooth(.014f, .105f, t);
}

float accent(float t, float start, float high, float hold, float end) {
    return smooth(start, high, t) * smooth(end, hold, t);
}

// Each line has short stresses, softer intervening vowels and a pause.
// Timings are relative to the start of the line, never to the previous frame.
struct Delivery {
    float opening = 0, rounding = 0, nod = 0, tilt = 0, turn = 0, lean = 0;
    float gesture = 0, palm = 0, sweep = 0;
    bool left = false;
    Delivery(double seconds, u32 identity) {
        const auto seed = identity * 2246822519u;
        const double speed = .91 + .17 * static_cast<double>(seed & 255) / 255;
        constexpr std::array<float, 5> starts{0, 2.37f, 4.29f, 7.08f, 9.25f};
        const float t = static_cast<float>(std::fmod(std::max(seconds, 0.) * speed, starts.back()));
        unsigned line = 0;
        while (line + 2 < starts.size() && t >= starts[line + 1])
            ++line;
        const float age = t - starts[line];
        const float progress = age / (starts[line + 1] - starts[line]);
        const u32 phrase = (seed + line * 2654435761u) ^ 0x337aa37du;
        const auto random = [&](u32 i) {
            u32 v = phrase + i * 267985391u;
            v = (v ^ (v >> 16)) * 2246822519u;
            return static_cast<float>(v >> 24) / 255;
        };
        const float sign = random(8) > .5f ? 1.f : -1.f;
        left = random(4) > .5f;
        const float stress = .28f + .22f * random(7);
        float cursor = .018f;
        for (unsigned i = 0; cursor < starts[line + 1] - starts[line] - .42f; ++i) {
            const float length = .154f + .13f * random(4 * i + 17);
            const float strength = .52f + .48f * random(4 * i + 18);
            const float vowel = accent(age - cursor, 0, length * .36f, length * .53f, length + .035f);
            opening += strength * vowel;
            rounding += (random(4 * i + 19) - .43f) * vowel;
            cursor += length + .054f * random(4 * i + 20);
        }
        nod = .064f * accent(progress, stress - .16f, stress, stress + .036f, stress + .22f) -
              .033f * accent(progress, .04f, .18f, .22f, .36f) +
              .022f * accent(progress, .58f, .69f, .75f, .93f);
        tilt = sign * (.03f + .045f * random(5)) * accent(progress, .12f, .42f, .56f, .91f);
        turn = sign * (.066f + .11f * random(6)) * accent(progress, .02f, .27f, .36f, .61f) -
               .054f * sign * accent(progress, .52f, .69f, .76f, .99f);
        lean = (.022f + .039f * random(0)) * accent(progress, 0, .29f, .53f, .99f);
        gesture = (.66f + .30f * random(1)) * accent(progress, .05f, stress, stress + .14f, .91f);
        // Raise the forearm first. Turn the palm out on the stress, then
        // either draw it inward or trace a second beat before settling.
        palm = (.51f + .42f * random(2)) * accent(progress, .13f, stress + .07f, stress + .21f, .85f);
        sweep = (.18f + .42f * random(9)) * accent(progress, .09f, stress, stress + .08f, .78f) -
                .17f * accent(progress, stress, stress + .19f, stress + .23f, .94f);
    }
};

constexpr std::initializer_list<Joint> kAboveSpine{Head,     Neck,     Tip,        LeftArm,  LeftElbow,
                                                   LeftHand, RightArm, RightElbow, RightHand};

// The animation hierarchy has already been evaluated. Apply the same
// rigid displacement to every descendant of the gesturing joint.
void rotateAtPivot(BonePalette& pose, const Rig& rig, Joint j, glm::mat4 rotation,
                   std::initializer_list<Joint> children) {
    const auto pivot = pose[j] * Vec4(rig.pivots[j], 1);
    rotation[3] = pivot;
    const auto delta = glm::translate(rotation, -Vec3(pivot));
    pose[j] = delta * pose[j];
    for (auto child : children)
        pose[child] = delta * pose[child];
}

auto rotateJoint(BonePalette& pose, const Rig& rig, float k) {
    return [&pose, &rig, k](Joint j, Vec3 angles, std::initializer_list<Joint> children) {
        auto delta = glm::rotate(glm::mat4(1), k * angles.z, {0, 0, 1});
        delta = glm::rotate(delta, k * angles.y, {0, 1, 0});
        delta = glm::rotate(delta, k * angles.x, {1, 0, 0});
        rotateAtPivot(pose, rig, j, delta, children);
    };
}
} // namespace

void talk(BonePalette& pose, const Rig& rig, double seconds, float strength) {
    if ((rig.body != Body::Human && rig.body != Body::Skirt) || !(strength > 0) || !std::isfinite(seconds))
        return;
    const Delivery cue(seconds, rig.variant);
    const float k = std::min(1.f, strength);
    const auto rotate = rotateJoint(pose, rig, k);
    rotate(Spine, {cue.tilt * .34f, cue.lean, -cue.turn * .36f},
           {Head, Tip, LeftArm, LeftElbow, LeftHand, RightArm, RightElbow, RightHand});
    rotate(Head, {cue.tilt, cue.nod - cue.lean * .55f, cue.turn}, {Tip});
    for (bool left : {false, true}) {
        const float side = left ? 1.f : -1.f;
        const float gesture = cue.gesture * (left == cue.left ? 1 : .18f);
        const auto arm = left ? LeftArm : RightArm, elbow = left ? LeftElbow : RightElbow,
                   hand = left ? LeftHand : RightHand;
        const float open = cue.palm * (left == cue.left ? 1 : .16f);
        const float available = armed(rig.costume.style) ? .24f : 1.f;
        rotate(arm, available * Vec3(side * .11f * gesture, -.31f * gesture, -side * .14f * gesture),
               {elbow, hand});
        const float sweep = cue.sweep * (left == cue.left ? 1 : .18f);
        rotate(elbow, available * Vec3(-side * .14f * open, -1.54f * gesture, -side * sweep), {hand});
        rotate(hand, available * Vec3(-side * 1.17f * open, .14f * gesture, side * .16f * open), {});
    }

    // Neck is a virtual parent in the fitted rig. After evaluation its
    // palette slot rotates the lower lip and mandible around the condyles.
    const auto hinge = Vec3(.007f, 0, .886f) * rig.height;
    auto jaw = glm::translate(pose[Head], hinge);
    jaw = glm::rotate(jaw, k * cue.opening * .11f, {0, 1, 0});
    jaw = glm::scale(jaw, {1, 1 - .11f * k * cue.rounding, 1});
    pose[Neck] = glm::translate(jaw, -hinge);
}

void settle(BonePalette& pose, const Rig& rig, data::MonsterPose action, double seconds, float strength) {
    if (action != data::MonsterPose::Standing || (rig.body != Body::Human && rig.body != Body::Skirt) ||
        armed(rig.costume.style) || !(strength > 0) || !(rig.height > 0) || !std::isfinite(seconds))
        return;
    // Settle over one foot, spend a shorter time over the other. The
    // hands trail the shoulder line. Both holds straddle the same clock
    // across replies, pauses and repeated shadow passes.
    const auto seed = rig.variant * 2654435761u;
    const float side = seed & 1 ? -1.f : 1.f;
    const float period = 11.f + 3.f * ((seed >> 8) & 255) / 255.f;
    const float phase =
        static_cast<float>(std::fmod(std::max(0., seconds) / period + (seed >> 24) / 256., 1.));
    const auto load = [&](float lag) {
        return side * (1 - 1.78f * accent(phase - lag / period, .19f, .32f, .56f, .70f));
    };
    const auto rotate = rotateJoint(pose, rig, smooth(0, 1, strength));
    const float lean = -(.030f + .011f * ((seed >> 16) & 255) / 255.f) * load(0);
    rotate(Spine, {lean, 0, 0}, kAboveSpine);
    rotate(Head, {-.84f * lean, 0, 0}, {Neck, Tip});

    for (bool left : {false, true}) {
        const float sign = left ? 1.f : -1.f;
        const auto arm = left ? LeftArm : RightArm, elbow = left ? LeftElbow : RightElbow,
                   hand = left ? LeftHand : RightHand;
        // Give the existing speaking gesture precedence as the forearm
        // lifts. The other arm stays relaxed throughout the phrase.
        const float lift =
            std::atan2(-glm::dot(pose[Spine][0], pose[elbow][2]), glm::dot(pose[Spine][2], pose[elbow][2]));
        const float available = 1 - smooth(.12f, .35f, std::abs(lift));
        // Draw the elbow back as the hand passes the stone lip. Bend
        // by the same angle at the elbow to preserve the direction of
        // the palm, then reach forward once the fingers are clear.
        const float tuck = .41f * accent(lift, .17f, .67f, 1.12f, 1.67f);
        if (available == 0 && tuck == 0)
            continue;
        const float shoulder = sign * load(.065f), bend = sign * load(.15f), wrist = sign * load(.24f);
        rotate(arm,
               {-sign * available * (.035f + .014f * shoulder), tuck - available * .012f * (1 + shoulder), 0},
               {elbow, hand});
        rotate(elbow,
               {0, -tuck - available * (.146f + .074f * bend), -sign * available * (.067f + .035f * bend)},
               {hand});
        if (available == 0)
            continue;
        rotate(hand, available * Vec3(sign * .032f, .052f + .026f * wrist, -sign * (.094f + .052f * wrist)),
               {});
    }
}

namespace {
enum class Offer { Palms, Fists, RevealLeft };

void offerHands(BonePalette& pose, const Rig& rig, double seconds, Offer offer, double offeredFor = 0) {
    if ((rig.body != Body::Human && rig.body != Body::Skirt) || armed(rig.costume.style) ||
        !(rig.height > 0) || seconds < 0 || !std::isfinite(seconds) || !std::isfinite(offeredFor) ||
        (seconds == 0 && offeredFor <= 0))
        return;
    const float age = static_cast<float>(std::min(seconds, 1.));
    // A new line resets its own clock, not the lift of the arms.
    const float t = age + static_cast<float>(std::clamp(offeredFor, 0., 1.));
    const float reveal = offer == Offer::RevealLeft ? smooth(.12f, .58f, age) : 0.f;
    const auto chest = glm::normalize(glm::quat_cast(pose[Spine]));
    // Replace the ordinary speech gesture in chest space. Each new link
    // starts at the pivot already moved by its parent, including breathing.
    const auto place = [&](Joint j, Joint parent, glm::quat target, float weight) {
        const auto start = glm::normalize(glm::quat_cast(pose[j]));
        auto link = glm::mat4_cast(glm::slerp(start, chest * target, weight));
        link[3] = pose[parent] * Vec4(rig.pivots[j], 1);
        pose[j] = glm::translate(link, -rig.pivots[j]);
    };
    const auto yaw = [](float angle) { return glm::angleAxis(angle, Vec3(0, 0, 1)); };
    const auto pitch = [](float angle) { return glm::angleAxis(angle, Vec3(0, 1, 0)); };
    for (bool left : {false, true}) {
        const float side = left ? 1.f : -1.f;
        const auto arm = left ? LeftArm : RightArm, elbow = left ? LeftElbow : RightElbow,
                   hand = left ? LeftHand : RightHand;
        place(arm, Spine, yaw(-side * .06f) * pitch(-1.12f), smooth(0, .42f, t));
        // Share the turn of the palm with the forearm. Twisting around
        // the long axis of the sleeve keeps the wrist in place.
        const auto axis = glm::normalize(rig.pivots[elbow] - rig.pivots[hand]);
        const float turn = offer == Offer::Palms ? 1.f : (left ? reveal : 0.f);
        const auto twist = glm::angleAxis(side * glm::mix(-.72f, .86f, turn), axis);
        place(elbow, arm, yaw(-side * .37f) * pitch(-1.90f) * twist, smooth(.02f, .44f, t));
        // Keep the knuckles in line with the raised forearm, leading
        // slightly with the left fist. Ease back into the open palm
        // trajectory before the feather appears.
        const float lift = offer == Offer::Palms ? 0.f : (left ? .58f : .50f);
        const float relax = left && offer == Offer::RevealLeft ? smooth(.12f, .40f, age) : 0.f;
        const float bend = glm::mix(-1.38f, -1.10f, turn) - lift * (1 - relax);
        const auto wrist = yaw(-side * .17f) * pitch(bend);
        place(hand, elbow, wrist * yaw(side * glm::mix(-1.15f, 1.66f, turn)), smooth(.04f, .48f, t));
    }
}
} // namespace

void offerPalms(BonePalette& pose, const Rig& rig, double seconds, double lowerAfter) {
    // Retrace just the part of the lift the player has seen. Each joint
    // eases back into the current speaking pose around its own pivot.
    if (lowerAfter >= 0)
        seconds = std::min(lowerAfter, .48) * (1 - seconds / .40);
    offerHands(pose, rig, seconds, Offer::Palms);
}

void offerFists(BonePalette& pose, const Rig& rig, double seconds, bool revealLeft, double offeredFor) {
    offerHands(pose, rig, seconds, revealLeft ? Offer::RevealLeft : Offer::Fists,
               revealLeft ? offeredFor : 0);
}

FeatherFlight::Sample FeatherFlight::sample(const BonePalette& worldPose, const Rig& rig, double seconds,
                                            float draught) {
    constexpr double start = .40, release = .48;
    if ((rig.body != Body::Human && rig.body != Body::Skirt) || armed(rig.costume.style) ||
        !std::isfinite(seconds) || seconds <= start) {
        *this = {};
        return {};
    }
    if (seconds < release || m_seconds < release) {
        const auto& hand = worldPose[LeftHand];
        m_height = rig.height * glm::length(Vec3(hand[0]));
        if (!(m_height > 0) || !std::isfinite(m_height)) {
            *this = {};
            return {};
        }
        // Rest across the palm, just above its skin. Interpolate both
        // position and airflow if a frame straddles the release.
        const auto centre = rig.pivots[LeftHand] + rig.height * Vec3(.01f, -.026f, -.037f);
        const Vec3 palm(hand * Vec4(centre, 1));
        const float flow = std::isfinite(draught) ? std::clamp(draught, -1.f, 1.f) : 0.f;
        if (seconds > release && m_seconds > start) {
            const auto at = static_cast<float>((release - m_seconds) / (seconds - m_seconds));
            m_origin = glm::mix(m_origin, palm, at);
            m_draught = glm::mix(m_draught, flow, at);
        } else {
            m_origin = palm;
            m_draught = flow;
        }
        m_seconds = seconds;
    }
    if (seconds >= release + 2.1)
        return {};
    // The hand and the weather can both change beneath the rising down.
    // Start at rest, drift with the air and rock as the tuft changes tack.
    const float t = static_cast<float>(std::max(0., seconds - release));
    const float wind = m_draught * smooth(.15f, 1.8f, t);
    const float sway = .006f * (1 - std::cos(4.1f * t));
    const float rise = .17f * t * t / (t + .13f);
    const float angle =
        glm::mix(1.08f, .21f * wind, smooth(0, .8f, t)) + .65f * std::sin(4.1f * t) * smooth(0, .25f, t);
    const float open = smooth(0, 1, static_cast<float>((seconds - start) / (release - start)));
    return {m_origin + m_height * Vec3(sway + .052f * wind, 0, rise), .021f * m_height,
            open * (1 - smooth(1.68f, 2.1f, t)), angle};
}

std::array<PalmDrops::Bead, 2> PalmDrops::sample(const BonePalette& worldPose, const Rig& rig, double seconds,
                                                 double lowerAfter) {
    if (lowerAfter >= 0)
        seconds += lowerAfter;
    std::array<Bead, 2> result{};
    const auto& hand = worldPose[LeftHand];
    const float height = rig.height * glm::length(Vec3(hand[0]));
    if ((rig.body != Body::Human && rig.body != Body::Skirt) || armed(rig.costume.style) || !(height > 0) ||
        !std::isfinite(height) || !std::isfinite(seconds) || seconds < .48) {
        *this = {};
        return result;
    }
    if (seconds < m_seconds)
        *this = {};

    // Offsets from the wrist to two skin vertices beneath the pilot's
    // middle and little fingers, in fractions of standing height.
    struct Drip {
        Vec3 offset;
        float radius;
        double start, growth, period;
    };
    static constexpr std::array<Drip, 2> drips{{
        {{.02235619f, -.01374095f, -.09103662f}, .0020f, .48, .22, 1.21},
        {{-.00109056f, -.00682651f, -.07459982f}, .0016f, .84, .29, 1.57},
    }};
    constexpr float gravity = 640; // world units per second squared, as for falling objects
    for (std::size_t i = 0; i < drips.size(); ++i) {
        const auto& drip = drips[i];
        if (seconds < drip.start)
            continue;
        const double cycle = std::floor((seconds - drip.start) / drip.period);
        const double start = drip.start + cycle * drip.period;
        const double release = start + drip.growth;
        if (lowerAfter >= 0 && release > m_seconds)
            continue;
        const float radius = drip.radius * height;
        const Vec3 skin(hand * Vec4(rig.pivots[LeftHand] + rig.height * drip.offset, 1));
        auto& finger = m_fingers[i];
        auto& bead = result[i];
        if (seconds < release) {
            finger.previous = skin;
            bead.radius = radius * smooth(0, 1, static_cast<float>((seconds - start) / drip.growth));
            bead.position = skin - Vec3(0, 0, .8f * bead.radius);
            continue;
        }
        if (m_seconds < release) {
            // Interpolate the crossing once. A skipped growth phase has
            // no earlier contact, so use the first available fingertip.
            const float at =
                m_seconds < start ? 1.f : static_cast<float>((release - m_seconds) / (seconds - m_seconds));
            const auto touch = glm::mix(finger.previous, skin, at);
            finger.release = {touch - Vec3(0, 0, .8f * radius), radius, 0};
            finger.floor = worldPose[Pelvis][3].z;
        }
        // Evaluate the flight from its original world position. A second
        // pass at the same instant cannot advance the drop or move it sideways.
        const float elapsed = static_cast<float>(seconds - release);
        bead = finger.release;
        bead.speed = gravity * elapsed;
        bead.position.z -= .5f * bead.speed * elapsed;
        const float clearance = bead.position.z - finger.floor;
        bead.radius *= smooth(0, 40 * bead.radius, clearance);
    }
    // Freeze the last sample of the raised hand. A later pass must
    // never infer a new release from the descending fingertips.
    if (lowerAfter < 0)
        m_seconds = seconds;
    return result;
}

void braceForWeather(BonePalette& pose, const Rig& rig, data::MonsterPose action, double seconds, float yaw,
                     const Atmosphere& air) {
    using Pose = data::MonsterPose;
    if (!air.active || !(air.exposure > 0) || !std::isfinite(seconds) || !std::isfinite(yaw) ||
        (rig.body != Body::Human && rig.body != Body::Skirt) || rig.costume.style != Outfit::Resident ||
        (action != Pose::Standing && action != Pose::Walking && action != Pose::Fidget))
        return;

    const auto seed = rig.variant * 2654435761u;
    const float response = static_cast<float>((seed >> 11) & 255) / 255;
    const float exposed = std::min(1.f, air.exposure);
    const float wet = std::clamp(air.weather.x + .84f * air.weather.y, 0.f, 1.f);
    const float speed = glm::length(air.airflow);
    const float wind = smooth(.12f, .94f, std::max(speed, air.wind));
    if (wet == 0 && wind == 0 && air.weather.z <= 0 && air.events.x <= 0)
        return;

    // Airflow points downwind. A person facing the gust turns away from
    // it. In a headwind only, a small individual bias chooses the side.
    const Vec2 forward(std::cos(yaw), std::sin(yaw));
    const Vec2 flow = air.airflow / std::max(.001f, speed);
    const float front = std::max(0.f, -glm::dot(flow, forward));
    const float cross = glm::dot(flow, Vec2(-forward.y, forward.x));
    const float bias = seed & 0x8000u ? -1.f : 1.f;
    // Hold the brace, then briefly ease it. Gust strength itself comes
    // from the shared weather sample, never the walk or render cadence.
    const float t = static_cast<float>(std::fmod(std::max(0., seconds) + 9 * response, 9.));
    const float hold =
        1 - .19f * accent(t, .6f, 1.46f, 2.13f, 3.34f) - .13f * accent(t, 5.5f, 6.31f, 6.58f, 7.7f);
    const float gust = wind * hold;
    const float pressure = gust * (front + .52f * std::abs(cross));
    const float turn = gust * (.19f * cross + .13f * bias * front * front);
    const float cold = smooth(16, -1, air.temperature);
    const float shrug = wet * (.12f + .88f * cold) * hold;

    // The bolt age survives frame skips. Close a little after the light
    // arrives and let the slower head movement follow the blink.
    const float delay = .062f + .042f * response;
    const float facing = .42f + .58f * smooth(-1, .76f, std::cos(air.events.y - yaw));
    const float light = facing * smooth(.025f, .23f, air.events.x);
    const float blink = light * accent(air.flashAge - delay, 0, .082f, .17f, .41f);
    const float flinch = light * accent(air.flashAge - delay, .04f, .17f, .21f, .52f);
    const float squint = std::min(.65f, .45f * pressure + .12f * wet + .31f * air.weather.z);
    const float close = exposed * (squint + (1 - squint) * blink);
    const float bow = .11f * pressure + .069f * shrug + .065f * flinch;
    if (bow == 0 && turn == 0 && close == 0)
        return;

    const auto rotate = rotateJoint(pose, rig, exposed);
    if (shrug > 0) {
        rotate(Spine, {0, .045f * shrug, 0},
               {Head, Tip, LeftArm, LeftElbow, LeftHand, RightArm, RightElbow, RightHand});
        const auto raise =
            glm::translate(glm::mat4(1), Vec3(.003f, 0, .013f) * (exposed * shrug * rig.height));
        for (auto j : {LeftArm, LeftElbow, LeftHand, RightArm, RightElbow, RightHand})
            pose[j] = raise * pose[j];
    }
    rotate(Head, {-.23f * turn, bow, turn}, {Tip});
    // As in animateEyes, Neck is the closed jaw of a non-speaking resident.
    // Share the final transform so the two sides of the lip seam stay aligned.
    pose[Neck] = pose[Head];
    if (close > 0) {
        // Only use the remaining lid travel. Preserve a natural blink and
        // the sideways glance, both already present in the eye transform.
        const float angle =
            std::atan2(glm::dot(pose[Head][0], pose[Tip][2]), glm::dot(pose[Head][2], pose[Tip][2]));
        eyelid::lower(pose[Tip], rig.height, close * std::max(0.f, eyelid::kBlinkAngle - angle));
    }
}

void attend(BonePalette& pose, const Rig& rig, Vec3 localTarget, Attention mode, double seconds,
            float strength) {
    if (mode == Attention::None || (rig.body != Body::Human && rig.body != Body::Skirt) || !(strength > 0) ||
        !(rig.height > 0) || !(seconds > 0) || !std::isfinite(seconds))
        return;
    const float t = static_cast<float>(std::min(seconds, 1.));
    const float k = std::min(strength, 1.f);
    const float eyes = eyeResponse(t);
    const float head = smooth(.064f, .39f, t);
    const float shoulders = smooth(.12f, .55f, t);
    const float side = (rig.variant * 2654435761u) & 0x8000u ? -1.f : 1.f;
    const bool listening = mode == Attention::Ear;
    if (mode == Attention::Lips)
        localTarget.z -= .064f * rig.height;

    // Measure from between the eyes on the posed head. The host's body
    // may already face the player, regardless of the camera's framing.
    const auto bearing = [&](Vec3 d) {
        return Vec2(std::atan2(d.y, std::max(.025f, d.x)), std::atan2(d.z, std::hypot(d.x, d.y)));
    };
    const auto target = [&] {
        if (mode == Attention::Away)
            return Vec2(.39f * side, -.19f);
        const Vec4 eyesAt(Vec3(.05f, 0, .91f) * rig.height, 1);
        const Vec3 ray = (localTarget - Vec3(pose[Head] * eyesAt)) / rig.height;
        auto desired = bearing(ray);
        if (listening) {
            // Prefer one ear for a voice directly ahead. For an off-axis
            // sound, gently present the nearer ear to the source.
            const float turn = desired.x - std::copysign(1.41f, desired.x);
            const float weight = smooth(.08f, .56f, std::abs(desired.x));
            desired.x = glm::mix(.48f * side, std::clamp(turn, -.62f, .62f), weight);
            desired.y = .33f * desired.y - .079f;
        }
        return desired;
    };
    const auto desired = target();
    const Vec2 error = desired - bearing(Vec3(pose[Head][0]));
    const auto rotate = rotateJoint(pose, rig, k);
    if (shoulders > 0) {
        const float turn = std::clamp(.11f * error.x, -.10f, .10f);
        const float lean = std::clamp(-.09f * error.y, -.015f, .032f);
        rotate(Spine, shoulders * Vec3(0, lean, turn), kAboveSpine);
    }
    if (head > 0) {
        const float turn = std::clamp(.75f * error.x, -.45f, .45f);
        const float nod = std::clamp(-.79f * error.y, -.24f, .32f);
        const float roll = listening ? .17f * desired.x : -.06f * turn;
        rotate(Head, head * Vec3(roll, nod, turn), {Neck, Tip});
    }

    // Acquire the target with the eyes first. As the head catches up,
    // only a small residual displacement remains. Keep the existing blink
    // intact and let the irises settle when attending by sound.
    const auto& skull = pose[Head];
    const float gaze = glm::dot(skull[1], pose[Tip][3] - skull[3]) / rig.height;
    const float blink = glm::dot(skull[0], pose[Tip][2]);
    const float open = 1 - smooth(.08f, .53f, blink);
    const Vec2 residual = target() - bearing(Vec3(skull[0]));
    const float horizontal =
        listening ? 0 : open * std::clamp(.021f * residual.x + .16f * gaze, -.0018f, .0018f);
    const float vertical = listening ? 0 : open * std::clamp(.016f * residual.y, -.00042f, .00042f);
    pose[Tip][3] += (k * eyes * rig.height) * ((horizontal - gaze) * skull[1] + vertical * skull[2]);
}

void AttentionTrack::expire(Attention mode, double seconds) {
    if (mode == Attention::None && active() && seconds >= kAttentionRelease)
        *this = {};
}

void AttentionTrack::apply(BonePalette& pose, const Rig& rig, float yaw, Vec3 localTarget, Attention mode,
                           double seconds, u32 revision) {
    expire(mode, seconds);
    const float t = static_cast<float>(std::min(seconds, 1.));
    if ((rig.body != Body::Human && rig.body != Body::Skirt) || !(rig.height > 0) || !std::isfinite(yaw) ||
        !std::isfinite(seconds) || t < 0 || (mode == Attention::None && !m_last)) {
        *this = {};
        return;
    }
    if (revision != m_revision) {
        m_anchor = m_last;
        m_revision = revision;
    }

    const auto facing = glm::angleAxis(yaw, Vec3(0, 0, 1));
    const auto orientation = [&](Joint j) { return glm::normalize(glm::quat_cast(pose[j])); };
    // Blinking leaves the hinge fixed. Its displacement in head space
    // measures the glance without retaining any of the old lid rotation.
    const auto eyes = [&] {
        const Vec4 hinge(eyelid::kLidPivot * (rig.height / 1000), 1);
        const auto shift = (pose[Tip] - pose[Head]) * hinge;
        return Vec2(glm::dot(shift, pose[Head][1]), glm::dot(shift, pose[Head][2])) / rig.height;
    };

    Vec2 carry(0);
    if (m_anchor && seconds < kAttentionRelease) {
        const float hold = 1 - smooth(0, static_cast<float>(kAttentionRelease), t);
        // Interpolate both world orientations before moving the shoulders.
        // Then compensate for the rotation already inherited by the skull.
        const auto blend = [&](Joint j, glm::quat saved) {
            return glm::slerp(orientation(j), glm::conjugate(facing) * saved, hold);
        };
        const auto head = blend(Head, m_anchor->head);
        const auto turn = [&](Joint j, glm::quat desired, std::initializer_list<Joint> children) {
            const auto delta = glm::normalize(desired * glm::conjugate(orientation(j)));
            rotateAtPivot(pose, rig, j, glm::mat4_cast(delta), children);
        };
        turn(Spine, blend(Spine, m_anchor->spine), kAboveSpine);
        turn(Head, head, {Neck, Tip});
        const float weight = mode == Attention::None ? hold : 1 - eyeResponse(t);
        carry = weight * (m_anchor->eyes - eyes());
    }
    // Aim from the fresh eye pose. Replace only its unclaimed fraction
    // so repeated switches cannot accumulate vertical iris displacement.
    attend(pose, rig, localTarget, mode, seconds, 1);
    pose[Tip][3] += rig.height * (carry.x * pose[Head][1] + carry.y * pose[Head][2]);
    if (m_anchor && t == 0)
        m_last = m_anchor;
    else
        m_last = Look{facing * orientation(Spine), facing * orientation(Head), eyes()};
}
} // namespace mm6r::assets
