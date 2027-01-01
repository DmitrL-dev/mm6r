#include "mm6r/assets/actor_attention.h"
#include "mm6r/assets/actor_gesture.h"
#include "mm6r/assets/actor_speech.h"
#include "mm6r/assets/atmosphere.h"

#include <doctest/doctest.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
using namespace mm6r;
using namespace mm6r::assets;
using Pose = data::MonsterPose;

Actor speaker(Body body, u32 variant, Outfit style = Outfit::Resident) {
    SpriteViews views;
    views[0] = core::Image(72, 126);
    std::ranges::fill(views[0].pixels(), core::Rgba8{97, 72, 44, 255});
    return bindActor(views, body, variant, nullptr, {style, 0});
}

// Trace through the lip seam in head space, independent of the nod or turn.
float mouthDepth(const Actor& actor, const BonePalette& pose, Vec2 yz) {
    const auto& mesh = actor.surface;
    const auto local = glm::inverse(pose[Head]) * pose[Neck];
    const auto vertex = [&](u32 i) {
        const auto b = actor.skin[i];
        const Vec4 p(mesh.positions[i], 1);
        return Vec3(b.first == Neck ? local * p * (1 - b.blend) + p * b.blend : p) *
               (1000 / actor.rig.height);
    };
    float depth = 0;
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto index = mesh.indices[i];
        const auto joint = actor.skin[index].first;
        if (joint != Head && joint != Neck)
            continue;
        const Vec3 a = vertex(index), u = vertex(mesh.indices[i + 1]) - a,
                   v = vertex(mesh.indices[i + 2]) - a;
        const glm::mat2 triangle(u.y, u.z, v.y, v.z);
        if (std::abs(glm::determinant(triangle)) < .0001f)
            continue;
        const auto w = glm::inverse(triangle) * (yz - Vec2(a.y, a.z));
        if (w.x >= 0 && w.y >= 0 && w.x + w.y <= 1)
            depth = std::max(depth, a.x + w.x * u.x + w.y * v.x);
    }
    return depth;
}

TEST_CASE("Speech: lips cover the teeth at rest and open onto a continuous row of incisors") {
    const auto actor = speaker(Body::Skirt, 0);
    const auto idle = animate(actor.rig, Pose::Standing, .64, 1);
    auto pose = idle;
    talk(pose, actor.rig, .64, 1);
    const float palate = mouthDepth(actor, pose, {.10f, 871.2f});
    CHECK(palate > 49);
    // Only the lowest edge of the incisors should show below the lip.
    CHECK(mouthDepth(actor, pose, {1.25f, 873.15f}) > mouthDepth(actor, pose, {1.25f, 872.5f}) + .62f);
    for (float y : {-2.5f, -.07f, .07f, 2.5f}) {
        CAPTURE(y);
        const float teeth = mouthDepth(actor, pose, {y, 873.15f});
        CHECK(teeth > palate + 1);
        CHECK(mouthDepth(actor, idle, {y, 873.15f}) > teeth + 1);
    }
}

TEST_CASE("Speech: neutral strength and unsupported rigs leave the pose untouched") {
    for (auto body : {Body::Human, Body::Skirt, Body::Upright}) {
        const auto rig = speaker(body, 88).rig;
        const auto rest = animate(rig, Pose::Standing, .47, 1);
        auto quiet = rest;
        talk(quiet, rig, .51, 0);
        CHECK(quiet == rest);
        talk(quiet, rig, .51, -1);
        CHECK(quiet == rest);
        auto full = rest;
        talk(full, rig, .51, 1);
        if (body == Body::Upright)
            CHECK(full == rest);
        else
            CHECK(full != rest);
        talk(quiet, rig, .51, 3);
        CHECK(quiet == full);
    }
}
TEST_CASE("Speech: only the mandible can separate from the face and the clothing keeps its own weights") {
    for (auto body : {Body::Skirt, Body::Human}) {
        for (auto style : {Outfit::Resident, Outfit::Cleric}) {
            const auto actor = speaker(body, 89, style);
            const auto& rig = actor.rig;
            const auto idle = animate(rig, Pose::Standing, .5, 1);
            CHECK(idle[Neck] == idle[Head]);
            std::size_t jaw = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                if (b.first != Neck && b.second != Neck)
                    continue;
                const auto p = actor.surface.positions[i] / rig.height;
                if (!(p.z > .842f && p.z < .89f && p.x > .014f && std::abs(p.y) < .039f && b.second == Head))
                    FAIL("Jaw bound outside lower face " << i);
                if (p.x > .050f && std::abs(p.y) < .013f && p.z > .865f && b.blend < .2f)
                    ++jaw;
            }
            CHECK(jaw >= 6);
        }
    }
}
TEST_CASE("Speech: short syllables, natural pauses and connected gestures preserve the feet and blink") {
    for (const auto variant : {0u, 137u, 0xfffffu}) {
        CAPTURE(variant);
        const auto rig = speaker(Body::Skirt, variant).rig;
        const Vec4 mouth = Vec4(Vec3(.059f, 0, .874f) * rig.height, 1);
        float prior = 0, peak = 0, maxStep = 0, eyeDrift = 0, jointGap = 0, gesture = 0;
        float wrist = 0, palm = 0;
        int closed = 0, syllables = 0;
        bool active = false;
        for (int i = 0; i < 630; ++i) {
            const double t = i * .015;
            const auto idle = animate(rig, Pose::Standing, t, 1);
            auto pose = idle;
            talk(pose, rig, t, 1);
            const auto local = glm::inverse(pose[Head]);
            const float drop = (mouth.z - (local * pose[Neck] * mouth).z) / rig.height;
            peak = std::max(drop, peak);
            maxStep = std::max(maxStep, std::abs(prior - drop));
            prior = drop;
            if (drop > .002f && !active) {
                ++syllables;
                active = true;
            }
            if (drop < .0004f) {
                ++closed;
                active = false;
            }
            const auto eye = local * pose[Tip] - glm::inverse(idle[Head]) * idle[Tip];
            for (int k = 0; k < 4; ++k)
                eyeDrift = std::max(eyeDrift, glm::length(eye[k]));
            for (auto j : {LeftArm, LeftElbow, LeftHand, RightArm, RightElbow, RightHand}) {
                const Vec4 p(rig.pivots[j], 1);
                const auto parent = j == LeftArm || j == RightArm ? Spine : static_cast<Joint>(j - 1);
                jointGap = std::max(jointGap, glm::length((pose[j] - pose[parent]) * p) / rig.height);
                if (j == LeftHand || j == RightHand) {
                    gesture = std::max(gesture, glm::length((pose[j] - idle[j]) * p) / rig.height);
                    const auto height = (pose[j] * p).z / rig.height;
                    wrist = std::max(wrist, height);
                    if (height > .61f)
                        palm = std::max(palm, (j == LeftHand ? -1 : 1) * pose[j][1].z);
                }
            }
            if (pose[LeftFoot] != idle[LeftFoot] || pose[RightFoot] != idle[RightFoot] ||
                pose[Pelvis] != idle[Pelvis])
                FAIL("Speech moved the feet");
        }
        CHECK(peak > .004f);
        CHECK(peak < .011f);
        CHECK(maxStep < .0035f);
        CHECK(syllables >= 15);
        CHECK(closed > 85);
        CHECK(eyeDrift < .001f);
        CHECK(jointGap < .0001f);
        CHECK(gesture > .064f);
        CHECK(gesture < .36f);
        CHECK(wrist > .64f);
        CHECK(wrist < .76f);
        CHECK(palm > .34f);
    }
}

TEST_CASE("Conversation: idle hands settle at different depths without crossing the counter") {
    for (const auto body : {Body::Human, Body::Skirt}) {
        const auto actor = speaker(body, body == Body::Skirt ? 0u : 73u);
        const auto& rig = actor.rig;
        std::array<Vec3, 2> previous{};
        float low = 0, high = 0, step = 0, difference = 0, reach = 0;
        for (int frame = 0; frame <= 300; ++frame) {
            const double t = frame * .05;
            const auto base = animate(rig, Pose::Standing, t, 1);
            auto pose = base;
            settle(pose, rig, Pose::Standing, t, 1);
            for (auto j : {Pelvis, LeftHip, RightHip, LeftFoot, RightFoot})
                if (pose[j] != base[j])
                    FAIL("Supporting leg moved");
            const float roll = pose[Spine][1].z;
            low = std::min(low, roll);
            high = std::max(high, roll);
            for (unsigned side : {0u, 1u}) {
                const auto hand = side ? RightHand : LeftHand;
                const auto wrist = Vec3(pose[hand] * Vec4(rig.pivots[hand], 1)) / rig.height;
                if (frame)
                    step = std::max(step, glm::length(wrist - previous[side]));
                previous[side] = wrist;
                if (frame % 10)
                    continue;
                // The host stands 62 units behind the opening. The top
                // extends 28 units into the alcove. Test both camera yaws.
                const auto span = actor.fingers[side];
                for (u32 i = span.first; i < span.first + span.count; ++i) {
                    const Vec3 p = Vec3(pose[hand] * Vec4(actor.surface.positions[i], 1)) / rig.height;
                    reach = std::max(reach, (165 * p.x + 32 * std::abs(p.y)) / std::hypot(165.f, 32.f));
                }
            }
            difference = std::max(difference, std::abs(previous[0].x - previous[1].x));
        }
        CHECK(low < -.020f);
        CHECK(high > .020f);
        CHECK(step < .004f);
        CHECK(difference > .014f);
        CHECK(reach > .06f);
        CHECK(164 * reach < 34);
    }
}

TEST_CASE("Conversation: fingers clear the stone lip on the way up and down") {
    for (auto body : {Body::Human, Body::Skirt}) {
        const auto actor = speaker(body, body == Body::Human ? 73u : 0u);
        const auto& rig = actor.rig;
        const Vec3 eye = Vec3(std::hypot(32.f, 165.f), 0, 160) * (rig.height / 164);
        float over = 0;
        for (int frame = 0; frame <= 120; ++frame) {
            const double t = frame * .025;
            auto pose = animate(rig, Pose::Standing, .75 + t, 1);
            talk(pose, rig, t, 1);
            settle(pose, rig, Pose::Standing, .75 + t, std::min(1.f, 1.88f * static_cast<float>(t)));
            attend(pose, rig, eye, Attention::Player, t, 1);
            for (unsigned side : {0u, 1u}) {
                const auto span = actor.fingers[side];
                const auto& hand = pose[side ? RightHand : LeftHand];
                for (u32 i = span.first; i < span.first + span.count; ++i) {
                    const Vec3 p = Vec3(hand * Vec4(actor.surface.positions[i], 1)) * (164 / rig.height);
                    const float reach = (165 * p.x + 32 * std::abs(p.y)) / std::hypot(165.f, 32.f);
                    if (reach >= 34 && p.z + 1 < 86)
                        FAIL("Finger behind the front lip at " << t << " s, vertex " << i);
                    over = std::max(over, reach);
                }
            }
        }
        CHECK(over > 42);
    }
}

TEST_CASE("Conversation: settling preserves the speaking face and ignores combat and equipment") {
    const auto rig = speaker(Body::Human, 0).rig;
    auto base = animate(rig, Pose::Standing, 1.14, 1);
    talk(base, rig, .64, 1);
    auto pose = base;
    settle(pose, rig, Pose::Standing, 1.14, 0);
    CHECK(pose == base);
    settle(pose, rig, Pose::Standing, 1.14, 1);
    auto repeat = base;
    settle(repeat, rig, Pose::Standing, 1.14, 1);
    CHECK(pose == repeat);
    CHECK(pose[Spine] != base[Spine]);
    for (const auto j : {Neck, Tip}) {
        const auto drift = glm::inverse(base[Head]) * base[j] - glm::inverse(pose[Head]) * pose[j];
        for (int i = 0; i < 4; ++i)
            CHECK(glm::length(drift[i]) < .0002f);
    }
    for (const auto action : {Pose::Walking, Pose::MeleeAttack, Pose::RangedAttack, Pose::Hit, Pose::Dead}) {
        auto other = base;
        settle(other, rig, action, 1.14, 1);
        CHECK(other == base);
    }
    for (auto other : {speaker(Body::Skirt, 1, Outfit::Guard).rig, speaker(Body::Upright, 1).rig}) {
        auto idle = animate(other, Pose::Standing, .4, 1);
        const auto copy = idle;
        settle(idle, other, Pose::Standing, .4, 1);
        CHECK(idle == copy);
    }
}

TEST_CASE("Gestures: both palms rise into the portrait and stay open while the speaker waits") {
    const auto rig = speaker(Body::Skirt, 137).rig;
    const auto idle = animate(rig, Pose::Standing, .5, 1);
    auto rest = idle;
    offerPalms(rest, rig, 0);
    CHECK(rest == idle);
    for (const double t : {.12, .30, .56, 1.14, 15., 45.}) {
        CAPTURE(t);
        auto pose = animate(rig, Pose::Standing, t, 1);
        if (t < 15)
            talk(pose, rig, t, 1);
        const auto speaking = pose;
        offerPalms(pose, rig, t);
        for (auto j : {Pelvis, Spine, Neck, Head, Tip, LeftFoot, RightFoot})
            CHECK(pose[j] == speaking[j]);
        for (bool left : {false, true}) {
            const auto arm = left ? LeftArm : RightArm, elbow = left ? LeftElbow : RightElbow,
                       hand = left ? LeftHand : RightHand;
            for (auto j : {arm, elbow, hand}) {
                const auto parent = j == arm ? Spine : static_cast<Joint>(j - 1);
                const Vec4 pivot(rig.pivots[j], 1);
                CHECK(glm::length((pose[j] - pose[parent]) * pivot) < .00001f * rig.height);
                CHECK(std::abs(glm::determinant(pose[j]) - 1) < .00001f);
            }
            if (t < .5)
                continue;
            const float side = left ? 1.f : -1.f;
            const auto chest = glm::inverse(pose[Spine]);
            const auto wrist = chest * pose[hand] * Vec4(rig.pivots[hand], 1) / rig.height;
            const auto bend = chest * pose[elbow] * Vec4(rig.pivots[elbow], 1) / rig.height;
            CHECK(wrist.z > .74f);
            CHECK(wrist.z < .80f);
            CHECK(wrist.x > .20f);
            CHECK(side * wrist.y > .05f);
            CHECK(side * wrist.y < .11f);
            CHECK(bend.z < wrist.z - .06f);
            const auto palm = chest * pose[hand] * Vec4(0, -side, 0, 0);
            CHECK(palm.x > .30f);
            CHECK(palm.z > .75f);
        }
    }
}

TEST_CASE("Gestures: a reply lowers both palms from the actual lift into the next speaking pose") {
    const auto rig = speaker(Body::Skirt, 242974).rig;
    auto base = animate(rig, Pose::Standing, .8, 1);
    const auto wrist = [&](const BonePalette& pose, Joint hand) {
        return Vec3(pose[hand] * Vec4(rig.pivots[hand], 1));
    };
    for (double held : {0., .13, .32, .8, 45.}) {
        CAPTURE(held);
        auto raised = base, start = base;
        offerPalms(raised, rig, held);
        offerPalms(start, rig, 0, held);
        CHECK(start == raised);
        auto next = base;
        talk(next, rig, 1.2, 1);
        settle(next, rig, Pose::Standing, 1.2, .75f);
        auto end = next;
        offerPalms(end, rig, .4, held);
        CHECK(end == next);
    }
    auto before = base, midway = base;
    offerPalms(before, rig, .8);
    offerPalms(midway, rig, .2, .8);
    for (const auto hand : {LeftHand, RightHand}) {
        CHECK(wrist(midway, hand).z < wrist(before, hand).z);
        CHECK(wrist(midway, hand).z > wrist(base, hand).z);
    }
}

TEST_CASE("Gestures: the two fists stay apart and only the left palm turns up on the next line") {
    const auto rig = speaker(Body::Human, 137).rig;
    auto speaking = animate(rig, Pose::Standing, .63, 1);
    talk(speaking, rig, .63, 1);
    const auto offer = [&](double seconds, bool reveal) {
        auto pose = speaking;
        offerFists(pose, rig, seconds, reveal);
        return pose;
    };
    CHECK(offer(0, false) == speaking);
    const auto closed = offer(1, false);
    CHECK(offer(15, false) == closed);
    CHECK(offer(0, true) == closed);
    for (double wait : {0., .04, .19, .32, .48, 3.}) {
        auto early = speaking;
        offerFists(early, rig, 0, true, wait);
        CHECK(early == offer(wait, false));
    }
    CHECK(offer(.12, true) == closed);
    CHECK(offer(15, true) == offer(.58, true));
    const auto chest = glm::inverse(speaking[Spine]);
    const auto palm = [&](const BonePalette& pose, Joint hand) {
        return chest * pose[hand] * Vec4(0, hand == LeftHand ? -1 : 1, 0, 0);
    };
    for (auto hand : {LeftHand, RightHand}) {
        const auto wrist = chest * closed[hand] * Vec4(rig.pivots[hand], 1) / rig.height;
        const float side = hand == LeftHand ? 1.f : -1.f;
        CHECK(wrist.x > .20f);
        CHECK(side * wrist.y > .06f);
        CHECK(side * wrist.y < .11f);
        CHECK(wrist.z > .73f);
        CHECK(wrist.z < .80f);
        CHECK(palm(closed, hand).z < -.80f);
        CHECK(side * palm(closed, hand).y < 0);
        const auto elbow = hand == LeftHand ? LeftElbow : RightElbow;
        const auto bend = chest * closed[elbow] * Vec4(rig.pivots[elbow], 1) / rig.height;
        const auto fist = Vec3(chest * closed[hand] * Vec4(0, 0, -1, 0));
        CHECK(fist.x > .85f);
        CHECK(glm::dot(glm::normalize(Vec3(wrist - bend)), fist) > .90f);
    }
    CHECK(std::abs(palm(offer(.35, true), LeftHand).z) < .3f);
    CHECK(palm(offer(.58, true), LeftHand).z > .80f);
    auto palms = speaking;
    offerPalms(palms, rig, .58);
    CHECK(offer(.58, true)[LeftHand] == palms[LeftHand]);
    for (bool reveal : {false, true}) {
        for (double t : {.05, .15, .26, .35, .45, .58}) {
            CAPTURE(reveal);
            CAPTURE(t);
            const auto pose = offer(t, reveal);
            for (auto j : {Pelvis, Spine, Neck, Head, Tip, LeftFoot, RightFoot})
                CHECK(pose[j] == speaking[j]);
            for (auto j : {LeftArm, LeftElbow, LeftHand, RightArm, RightElbow, RightHand}) {
                const auto parent = j == LeftArm || j == RightArm ? Spine : static_cast<Joint>(j - 1);
                const Vec4 pivot(rig.pivots[j], 1);
                CHECK(glm::length((pose[j] - pose[parent]) * pivot) < .00001f * rig.height);
                CHECK(std::abs(glm::determinant(pose[j]) - 1) < .00001f);
                if (reveal && j != LeftElbow && j != LeftHand)
                    CHECK(pose[j] == closed[j]);
            }
            if (reveal)
                CHECK(glm::length((pose[LeftHand] - closed[LeftHand]) * Vec4(rig.pivots[LeftHand], 1)) <
                      .00001f * rig.height);
        }
    }
}

TEST_CASE("Gestures: down leaves the left palm once, carried by the draught at release") {
    const auto rig = speaker(Body::Human, 137).rig;
    auto pose = animate(rig, Pose::Standing, .48, 1);
    offerFists(pose, rig, .48, true);
    const auto world = glm::scale(glm::rotate(glm::mat4(1), -1.4f, Vec3(0, 0, 1)), Vec3(165 / rig.height));
    for (auto& bone : pose)
        bone = world * bone;
    auto moved = pose;
    moved[LeftHand][3] += Vec4(8, -4, 2, 0);
    FeatherFlight flight;
    CHECK(flight.sample(pose, rig, .40).radius == 0);
    const auto emerging = flight.sample(pose, rig, .44);
    CHECK(emerging.alpha == doctest::Approx(.5f));
    const auto held = flight.sample(moved, rig, .46);
    CHECK(held.position.x - emerging.position.x == doctest::Approx(8));
    const auto release = flight.sample(pose, rig, .48, 1);
    CHECK(release.position == emerging.position);
    CHECK(release.radius > 3);
    CHECK(release.radius < 4);
    CHECK(release.alpha == 1);
    CHECK(flight.sample(moved, rig, .48, -1) == release);
    const auto high = flight.sample(moved, rig, 2.28, -1);
    CHECK(high.alpha > .75f);
    CHECK(high.angle != release.angle);
    CHECK(high.position.z - release.position.z > 43);
    CHECK(high.position.z - release.position.z < 51);
    CHECK(high.position.x - release.position.x > 7);
    CHECK(high.position.x - release.position.x < 10);
    CHECK(flight.sample(pose, rig, 2.28) == high);
    CHECK(flight.sample(pose, rig, 3).radius == 0);
    CHECK(flight.sample(moved, rig, 2.28, -1) == high);

    // A replay can release the tuft into the opposite wind. A single
    // long frame and many small steps give the same free flight.
    CHECK(flight.sample(pose, rig, .44) == emerging);
    CHECK(flight.sample(pose, rig, .48, -1) == release);
    for (int i = 1; i < 90; ++i)
        (void)flight.sample(moved, rig, .48 + i * .02, 1);
    const auto other = flight.sample(moved, rig, 2.28, 1);
    CHECK(release.position.x - other.position.x > 7);
    CHECK(release.position.x - other.position.x < 10);
    CHECK(other.position.z == high.position.z);
    FeatherFlight skipped;
    CHECK(skipped.sample(pose, rig, 2.28, -1) == other);
    FeatherFlight calm;
    const auto still = calm.sample(pose, rig, 2.28);
    CHECK(std::abs(still.position.x - release.position.x) < 2);
    // A frame straddles release. At the midpoint the air was still.
    FeatherFlight crossing;
    (void)crossing.sample(pose, rig, .46, -1);
    (void)crossing.sample(moved, rig, .50, 1);
    const auto drift = crossing.sample(moved, rig, 2.28, 1);
    CHECK(glm::distance(drift.position, still.position + Vec3(4, -2, 1)) < .0001f);
}

TEST_CASE("Gestures: water grows on the pilot's left fingertips at either world scale") {
    const auto actor = speaker(Body::Skirt, 242974);
    const auto& rig = actor.rig;
    auto pose = animate(rig, Pose::Standing, .63, 1);
    talk(pose, rig, .63, 1);
    offerPalms(pose, rig, .63);
    float radius = 0;
    for (const float scale : {1.f, 2.f}) {
        auto world = glm::translate(glm::mat4(1), Vec3(71, 400, 31));
        world = glm::scale(glm::rotate(world, -1.4f, Vec3(0, 0, 1)), Vec3(scale));
        auto placed = pose;
        for (auto& matrix : placed)
            matrix = world * matrix;
        PalmDrops drops;
        CHECK(drops.sample(placed, rig, .48)[0].radius == 0);
        const auto early = drops.sample(placed, rig, .56);
        const auto first = drops.sample(placed, rig, .63);
        CHECK(early[0].radius > 0);
        CHECK(first[0].radius > early[0].radius);
        CHECK(first[0].speed == 0);
        CHECK(first[1].radius == 0);
        CHECK(drops.sample(placed, rig, .63) == first);
        if (scale == 1)
            radius = first[0].radius;
        else
            CHECK(first[0].radius == doctest::Approx(scale * radius));

        const auto second = drops.sample(placed, rig, 1.);
        CHECK(second[0].speed > 0);
        CHECK(second[1].speed == 0);
        for (const auto& bead : {first[0], second[1]}) {
            REQUIRE(bead.radius > 0);
            float nearest = 100;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto& b = actor.skin[i];
                if (b.first == LeftHand && b.second == LeftHand) {
                    const Vec3 skin(placed[LeftHand] * Vec4(actor.surface.positions[i], 1));
                    nearest = std::min(nearest, glm::length(skin - bead.position));
                }
            }
            CHECK(nearest <= bead.radius);
        }
    }
}

TEST_CASE("Gestures: falling water leaves the hand, fades at the floor and resets on replay") {
    const auto rig = speaker(Body::Skirt, 242974).rig;
    auto pose = animate(rig, Pose::Standing, .63, 1);
    offerPalms(pose, rig, .63);
    for (auto& matrix : pose)
        matrix[3].z += 80;
    PalmDrops drops;
    const auto start = drops.sample(pose, rig, .63);
    const auto falling = drops.sample(pose, rig, .75)[0];
    REQUIRE(falling.speed > 0);
    auto moved = pose;
    moved[LeftHand][3] += Vec4(20, 10, 5, 0);
    auto lowering = drops;
    const auto next = drops.sample(moved, rig, .85);
    CHECK(drops.sample(moved, rig, .85) == next);
    CHECK(lowering.sample(moved, rig, 0, .75)[0] == falling);
    CHECK(lowering.sample(moved, rig, .1, .75)[0] == next[0]);
    for (const double age : {.25, .41, .48, 1.1, 1.3})
        CHECK(lowering.sample(moved, rig, age, .75)[1].radius == 0);
    CHECK(lowering.sample(moved, rig, 1.3, .75)[0].radius == 0);
    CHECK(Vec2(next[0].position) == Vec2(falling.position));
    CHECK(next[0].speed - falling.speed == doctest::Approx(64));
    CHECK(falling.position.z - next[0].position.z == doctest::Approx(6.4f));
    const auto impactSpeed = std::sqrt(falling.speed * falling.speed + 1280 * (falling.position.z - 80));
    const auto landing = .75 + (impactSpeed - falling.speed) / 640;
    const auto fading = drops.sample(moved, rig, landing - .01)[0];
    CHECK(fading.radius > 0);
    CHECK(fading.radius < falling.radius);
    CHECK(drops.sample(moved, rig, landing + .01)[0].radius == 0);
    const auto renewed = drops.sample(moved, rig, 1.84);
    CHECK(renewed[0].radius == doctest::Approx(start[0].radius));
    CHECK(renewed[0].position.x - start[0].position.x == doctest::Approx(20));
    CHECK(drops.sample(pose, rig, .63) == start);
}

float lidAngle(const BonePalette& pose) {
    const auto relative = glm::inverse(pose[Head]) * pose[Tip];
    return std::atan2(relative[2].x, relative[2].z);
}

TEST_CASE("Residents: sheltered figures, creatures, combat and fallen poses ignore the weather") {
    Atmosphere air;
    air.active = true;
    air.wind = 1;
    air.airflow = {-1, 0};
    air.weather = {1, 0, 0, 0};
    const auto rig = speaker(Body::Skirt, 2).rig;
    const auto unchanged = [](const Rig& rig, Pose pose, const Atmosphere& weather) {
        const auto base = animate(rig, pose, .62, 1);
        auto sample = base;
        braceForWeather(sample, rig, pose, 39., 0, weather);
        CHECK(sample == base);
    };
    for (const auto pose : {Pose::Hit, Pose::RangedAttack, Pose::MeleeAttack, Pose::Dying, Pose::Dead})
        unchanged(rig, pose, air);
    unchanged(speaker(Body::Human, 3, Outfit::Guard).rig, Pose::Walking, air);
    unchanged(speaker(Body::Undead, 0).rig, Pose::Standing, air);
    auto calm = Atmosphere{};
    calm.active = true;
    unchanged(rig, Pose::Standing, calm);
    air.active = false;
    unchanged(rig, Pose::Walking, air);
    air.active = true;
    air.exposure = 0;
    unchanged(rig, Pose::Fidget, air);
}

TEST_CASE("Residents: gusts turn the face downwind, preserve blinks and leave the gait intact") {
    const auto rig = speaker(Body::Human, 0).rig;
    Atmosphere air;
    air.active = true;
    air.wind = 1;
    air.airflow = {0, 1};
    constexpr float pi = std::numbers::pi_v<float>;
    const auto idle = animate(rig, Pose::Standing, 0, 1);
    const auto view = [&](float yaw) {
        auto pose = idle;
        braceForWeather(pose, rig, Pose::Standing, 3., yaw, air);
        return pose;
    };
    CHECK(view(0)[Head][0].y > .08f);
    CHECK(view(pi)[Head][0].y < -.08f);
    const auto forward = view(-.5f * pi);
    CHECK(lidAngle(forward) > .13f);
    CHECK(lidAngle(forward) < .41f);
    CHECK(lidAngle(view(.5f * pi)) < .05f);
    air.facing = {0, -1};
    CHECK(view(-.5f * pi) == forward);

    float maxStep = 0, maxAngle = 0, restored = 0, previous = 0;
    for (int i = 0; i < 610; ++i) {
        const auto t = i * .02;
        const auto gait = animate(rig, Pose::Walking, t, 1);
        if (gait[Neck] != gait[Head])
            FAIL("The walking pose opened the jaw before the gust at frame " << i);
        auto pose = gait;
        braceForWeather(pose, rig, Pose::Walking, t, -.5f * pi, air);
        for (auto j :
             {Pelvis, LeftHip, RightHip, LeftKnee, RightKnee, LeftFoot, RightFoot, LeftWing, RightWing, Tail})
            if (pose[j] != gait[j])
                FAIL("Weather displaced a support joint");
        const auto angle = lidAngle(pose);
        maxAngle = std::max(maxAngle, angle);
        restored = std::max(restored, lidAngle(gait) - angle);
        const float turn = (pose[Head] * glm::inverse(gait[Head]))[0].y;
        if (i)
            maxStep = std::max(maxStep, std::abs(turn - previous));
        previous = turn;
        if (pose[Neck] != pose[Head])
            FAIL("A gust separated the closed jaw from the head at frame " << i);
        const float determinant = glm::determinant(pose[Tip]);
        if (!std::isfinite(determinant) || std::abs(determinant - 1) > .0001f)
            FAIL("A gust distorted the eyelid at frame " << i << ", determinant " << determinant);
    }
    CHECK(maxAngle == doctest::Approx(lidAngle(animate(rig, Pose::Dead, 0, 0))));
    CHECK(restored < .0001f);
    CHECK(maxStep < .003f);
}

TEST_CASE("Residents: cold rain raises both shoulders without changing the lengths of the arms") {
    const auto rig = speaker(Body::Skirt, 147).rig;
    const auto idle = animate(rig, Pose::Fidget, .51, 1);
    const auto rain = [&](float temperature) {
        Atmosphere air;
        air.active = true;
        air.temperature = temperature;
        air.weather.x = .85f;
        auto pose = idle;
        braceForWeather(pose, rig, Pose::Fidget, 11., 0, air);
        return pose;
    };
    const auto cold = rain(2), warm = rain(24);
    CHECK(cold[Neck] == cold[Head]);
    CHECK(warm[Neck] == warm[Head]);
    for (auto arm : {LeftArm, RightArm}) {
        const Vec4 origin(rig.pivots[arm], 1);
        const float lift = ((cold[arm] - idle[arm]) * origin).z / rig.height;
        CHECK(lift > .005f);
        CHECK(lift < .022f);
        CHECK(((warm[arm] - idle[arm]) * origin).z / rig.height < .45f * lift);
        for (int joint = arm + 1; joint <= arm + 2; ++joint)
            CHECK(glm::length((cold[joint] - cold[joint - 1]) * Vec4(rig.pivots[joint], 1)) < .001f);
    }
}

TEST_CASE("Residents: lightning produces a delayed, directional blink with full recovery") {
    const auto rig = speaker(Body::Human, 25).rig;
    const auto base = animate(rig, Pose::Standing, 0, 1);
    const auto flash = [&](float age, float yaw = 0.f) {
        auto pose = base;
        Atmosphere sky;
        sky.active = true;
        sky.events.x = .82f;
        sky.flashAge = age;
        braceForWeather(pose, rig, Pose::Standing, 77 + age, yaw, sky);
        return pose;
    };
    CHECK(flash(.03f) == base);
    CHECK(flash(.69f) == base);
    CHECK(lidAngle(flash(.21f)) > .50f);
    CHECK(lidAngle(flash(.21f, std::numbers::pi_v<float>)) < .38f);
    CHECK(flash(.21f)[Head] != base[Head]);
    CHECK(flash(.21f)[Spine] == base[Spine]);
}

float gazeY(const BonePalette& pose, const Rig& rig) {
    return (glm::inverse(pose[Head]) * pose[Tip])[3].y / rig.height;
}

TEST_CASE("Attention: an off-centre conversation camera is a point in the actor's frame") {
    const auto rig = speaker(Body::Skirt, 3).rig;
    // Camera relative to the host is (-32,-165,160). The body already
    // faces the camera, so the off-centre framing gives no extra yaw.
    const Vec3 eye = Vec3(std::hypot(32.f, 165.f), 0, 160) * (rig.height / 164);
    const auto idle = animate(rig, Pose::Standing, .81, 1);
    auto player = idle, lips = idle;
    attend(player, rig, eye, Attention::Player, .8, 1);
    attend(lips, rig, eye, Attention::Lips, .8, 1);
    CHECK(std::abs(player[Head][0].y) < .035f);
    CHECK(player[Head][0].z > .028f);
    CHECK(lips[Head][0].z < player[Head][0].z - .035f);
    auto quiet = idle;
    attend(quiet, rig, eye, Attention::Player, 1, 0);
    attend(quiet, rig, eye, Attention::None, 1, 1);
    CHECK(quiet == idle);
    auto averted = idle;
    attend(averted, rig, eye, Attention::Away, 1, 1);
    CHECK(averted[Head][0].z < -.06f);
}

TEST_CASE("Attention: the eyes lead a turn and the speaking jaw and feet stay attached") {
    const auto rig = speaker(Body::Human, 0).rig;
    auto speech = animate(rig, Pose::Standing, .12, 1);
    talk(speech, rig, .11, 1);
    const auto jaw = glm::inverse(speech[Head]) * speech[Neck];
    for (const float side : {1.f, -1.f}) {
        const Vec3 clue = Vec3(.63f, side * .84f, .38f) * rig.height;
        auto early = speech, late = speech;
        attend(early, rig, clue, Attention::Clue, .095, 1);
        attend(late, rig, clue, Attention::Clue, .83, 1);
        CHECK(gazeY(early, rig) * side > .0009f);
        CHECK(glm::length(early[Head][0] - speech[Head][0]) < .04f);
        CHECK(late[Head][0].y * side > .32f);
        CHECK(late[Head][0].y * side < .61f);
        CHECK(late[Head][0].z < -.15f);
        CHECK(late[Head][0].z > -.42f);
        CHECK(std::abs(gazeY(late, rig)) < .002f);
        const auto drift = glm::inverse(late[Head]) * late[Neck] - jaw;
        for (int i = 0; i < 4; ++i)
            CHECK(glm::length(drift[i]) < .0002f);
        for (auto j : {Pelvis, LeftHip, RightHip, LeftFoot, RightFoot})
            CHECK(late[j] == speech[j]);
    }
}

TEST_CASE("Attention: listening angles the ear and preserves full lid closure without tracking") {
    const auto rig = speaker(Body::Skirt, 0).rig;
    for (float side : {-1.f, 1.f}) {
        auto ear = animate(rig, Pose::Standing, .2, 1);
        attend(ear, rig, Vec3(.71f, side * .68f, .64f) * rig.height, Attention::Ear, .75, 1);
        CHECK(ear[Head][0].y * side < -.20f);
    }
    for (double t : {.58, 1.15}) {
        const auto idle = animate(rig, Pose::Standing, t, 1);
        auto ear = idle;
        attend(ear, rig, Vec3(1, 0, .92f) * rig.height, Attention::Ear, .7, 1);
        CHECK(std::abs(ear[Head][0].y) > .24f);
        CHECK(std::abs(gazeY(ear, rig)) < .00001f);
        CHECK(lidAngle(ear) == doctest::Approx(lidAngle(idle)).epsilon(.0001));
    }
}

TEST_CASE("Attention: a third choice at 153 ms keeps the visible turn through a blink and a new line") {
    const auto rig = speaker(Body::Skirt, 0).rig;
    const Vec3 eye = Vec3(std::hypot(32.f, 165.f), 0, 160) * (rig.height / 164);
    AttentionTrack track;
    const auto idle = animate(rig, Pose::Standing, .2, 1);
    auto away = idle;
    track.apply(away, rig, 0, eye, Attention::Away, 1, 1);
    auto before = idle;
    track.apply(before, rig, 0, eye, Attention::Player, .153, 2);
    REQUIRE(before[Head][0].y > .10f);
    auto repeat = idle;
    track.apply(repeat, rig, 0, eye, Attention::Player, .153, 2);
    CHECK(repeat == before);

    auto speaking = animate(rig, Pose::Standing, 1.14, 1);
    talk(speaking, rig, .64, 1);
    REQUIRE(lidAngle(speaking) > .58f);
    auto after = speaking;
    // Several choices between draws returned to Player. Only the revision
    // distinguishes the new line from the unfinished turn above.
    constexpr float yaw = .32f;
    track.apply(after, rig, yaw, eye, Attention::Player, 0, 5);
    const auto world = glm::rotate(glm::mat4(1), yaw, Vec3(0, 0, 1));
    for (auto j : {Spine, Head})
        for (int i = 0; i < 3; ++i)
            CHECK(glm::length(world * after[j][i] - before[j][i]) < .00001f);
    CHECK(std::abs(lidAngle(after) - lidAngle(speaking)) < .00001f);
    CHECK(std::abs(gazeY(after, rig) - gazeY(before, rig)) < .000001f);
    const auto eyeZ = [&](const BonePalette& p) { return (glm::inverse(p[Head]) * p[Tip])[3].z; };
    CHECK(std::abs(eyeZ(after) - eyeZ(speaking) - eyeZ(before)) < .000002f * rig.height);
    const auto jaw = [](const BonePalette& p) { return glm::inverse(p[Head]) * p[Neck]; };
    for (int i = 0; i < 4; ++i)
        CHECK(glm::length((jaw(after) - jaw(speaking))[i]) < .0002f);
    for (auto j : {Pelvis, LeftFoot, RightFoot})
        CHECK(after[j] == speaking[j]);
}

TEST_CASE("Attention: interrupting a release preserves its remainder and a full release returns to idle") {
    const auto rig = speaker(Body::Human, 0).rig;
    const auto idle = animate(rig, Pose::Standing, .2, 1);
    const Vec3 clue = Vec3(.65f, 1.3f, .34f) * rig.height;
    AttentionTrack track;
    const auto draw = [&](Attention mode, double seconds, u32 revision) {
        auto pose = idle;
        track.apply(pose, rig, 0, clue, mode, seconds, revision);
        return pose;
    };
    const auto first = draw(Attention::Clue, 1, 1);
    const auto release = draw(Attention::None, .153, 2);
    REQUIRE(release[Head][0].y > .22f);
    REQUIRE(release[Head][0].y < first[Head][0].y);
    const auto again = draw(Attention::Clue, 0, 3);
    for (auto j : {Spine, Head, Tip})
        for (int i = 0; i < 4; ++i)
            CHECK(glm::length(again[j][i] - release[j][i]) < .0002f);
    // Repeated interruptions cannot add a fresh vertical iris offset
    // to the previous one or accumulate roll on the head.
    for (u32 i = 4; i < 104; ++i) {
        const auto pose = draw(i % 2 ? Attention::Clue : Attention::Away, .076, i);
        const auto eyes = (glm::inverse(pose[Head]) * pose[Tip])[3] / rig.height;
        CHECK(std::abs(eyes.z) < .000422f);
        CHECK(std::abs(eyes.y) < .001802f);
        CHECK(std::abs(pose[Head][1].z) < .1f);
    }
    CHECK(track.active());
    CHECK(draw(Attention::None, .36, 104) == idle);
    CHECK_FALSE(track.active());
}

TEST_CASE("Attention: a release expires even when no view draws the speaker") {
    const auto rig = speaker(Body::Human, 0).rig;
    const auto idle = animate(rig, Pose::Standing, .2, 1);
    const Vec3 target = Vec3(.65f, 1.3f, .34f) * rig.height;
    AttentionTrack track;
    auto before = idle;
    track.apply(before, rig, 0, target, Attention::Clue, 1, 1);
    REQUIRE(before[Head][0].y > .22f);

    // The actor is culled for the entire release. No palette is evaluated.
    track.expire(Attention::Clue, 1);
    REQUIRE(track.active());
    track.expire(Attention::None, .359);
    CHECK(track.active());
    track.expire(Attention::None, .36);
    CHECK_FALSE(track.active());
    auto after = idle;
    track.apply(after, rig, 0, target, Attention::Player, 0, 3);
    CHECK(after == idle);
}

TEST_CASE("Residents: the neck widens into the clavicles beneath clothes and armour") {
    for (const auto body : {Body::Human, Body::Skirt}) {
        for (auto style : {Outfit::Resident, Outfit::Cleric, Outfit::Knight, Outfit::Merchant}) {
            const auto actor = speaker(body, 0, style);
            float neck = 0, collar = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                if (b.first != Spine || b.second != Head || b.material != ActorMaterial::Skin)
                    continue;
                const auto p = actor.surface.positions[i] / actor.rig.height;
                if (std::abs(p.z - .847f) < .002f)
                    neck = std::max(neck, std::abs(p.y));
                if (std::abs(p.z - .817f) < .002f)
                    collar = std::max(collar, std::abs(p.y));
            }
            CHECK(neck > (body == Body::Skirt ? .029f : .032f));
            CHECK(neck < .038f);
            CHECK(collar > neck + .006f);
        }
    }
}

TEST_CASE("Residents: the neck has its own high resolution atlas panel above the hem") {
    for (auto body : {Body::Human, Body::Skirt}) {
        const auto actor = speaker(body, 2);
        const auto& mesh = actor.surface;
        REQUIRE(mesh.picture.width() == 512);
        REQUIRE(mesh.picture.height() == 512);
        Vec2 lo(512), hi(0);
        std::size_t count = 0;
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto& b = actor.skin[i];
            const auto uv = mesh.uvs[i] * 512.f;
            if (uv.x < 16 || uv.x >= 164 || uv.y < 288 || uv.y >= 384)
                continue;
            if (b.first != Spine || b.second != Head || b.material != ActorMaterial::Skin || b.metalness > 0)
                FAIL("Another material reached the neck panel");
            lo = glm::min(lo, uv);
            hi = glm::max(hi, uv);
            ++count;
        }
        REQUIRE(count > 1400);
        CHECK(hi.x - lo.x >= 136);
        CHECK(hi.y - lo.y >= 86);
        CHECK(lo.x >= 19);
        CHECK(lo.y >= 291);
        CHECK(hi.x < 161);
        CHECK(hi.y < 381);
    }
}

TEST_CASE("Residents: the throat curves into the jaw and shares its shade without touching hand UVs") {
    for (auto body : {Body::Skirt, Body::Human}) {
        for (u32 id : {1u, 3u}) {
            CAPTURE(id);
            const auto actor = speaker(body, id);
            const auto& mesh = actor.surface;
            const auto colour = [&](Vec2 uv) {
                const auto p = mesh.picture.at(static_cast<u32>(uv.x), static_cast<u32>(uv.y));
                return Vec3(p.r, p.g, p.b);
            };
            float throat = 0, chin = 0, slope = 0;
            Vec3 underJaw(0), rim(0);
            std::size_t count = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                const auto uv = mesh.uvs[i] * 512.f;
                const auto p = mesh.positions[i] / actor.rig.height;
                if (b.second == Head && p.z < .8472f && uv.x > 490 && uv.y > 164)
                    rim = colour(uv);
                if ((b.second == LeftHand || b.second == RightHand) && uv.x >= 16 && uv.x < 164 &&
                    uv.y >= 288 && uv.y < 384)
                    FAIL("Hand entered the throat swatch");
                if (b.first != Spine || b.second != Head || b.material != ActorMaterial::Skin)
                    continue;
                ++count;
                if (uv.x < 19 || uv.x >= 161 || uv.y < 291 || uv.y >= 381)
                    FAIL("Neck crossed its texture margin");
                if (std::abs(p.y) > .0001f || p.x < 0)
                    continue;
                if (std::abs(p.z - .840f) < .001f)
                    throat = p.x;
                if (std::abs(p.z - .848f) < .001f) {
                    chin = p.x;
                    slope = mesh.normals[i].z;
                    underJaw = colour(uv);
                }
            }
            CHECK(count <= 1650);
            REQUIRE(throat > .025f);
            CHECK(chin > throat + .002f);
            CHECK(chin < .041f);
            CHECK(slope < -.30f);
            REQUIRE(glm::length(rim) > 20);
            CHECK(glm::length(rim - underJaw) < 28);
        }
    }
}
} // namespace
