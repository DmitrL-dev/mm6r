#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {
using namespace mm6r;
using namespace mm6r::assets;
using Pose = data::MonsterPose;

Actor drake(u32 variant) {
    SpriteViews views;
    views[0] = core::Image(120, 100);
    std::ranges::fill(views[0].pixels(), core::Rgba8{88, 64, 42, 255});
    return bindActor(views, Body::Drake, variant);
}

Vec3 skinned(const Actor& actor, const BonePalette& bones, std::size_t index) {
    const auto b = actor.skin[index];
    const Vec4 p(actor.surface.positions[index], 1);
    return Vec3((1 - b.blend) * (bones[b.first] * p) + b.blend * (bones[b.second] * p)) / actor.rig.height;
}

TEST_CASE("Actor: drake morphs have distinct silhouettes, hides and articulated jaws") {
    Actor previous;
    for (u32 variant = 0; variant < 12; ++variant) {
        CAPTURE(variant);
        auto actor = drake(variant);
        const auto& rig = actor.rig;
        const auto& mesh = actor.surface;
        REQUIRE(rig.body == Body::Drake);
        CHECK(rig.variant == variant);
        REQUIRE(rig.height > 0);
        REQUIRE_FALSE(mesh.indices.empty());
        REQUIRE_FALSE(mesh.picture.empty());
        REQUIRE(mesh.indices.size() % 3 == 0);
        REQUIRE(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
        REQUIRE(mesh.positions.size() == actor.skin.size());
        REQUIRE(mesh.positions.size() == mesh.normals.size());
        REQUIRE(mesh.positions.size() == mesh.uvs.size());
        CHECK(previous.surface.positions != mesh.positions);
        CHECK(previous.surface.picture.pixels() != mesh.picture.pixels());
        std::array<bool, JointCount> used{};
        float halfSpan = 0;
        bool valid = true;
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            const auto uv = mesh.uvs[i];
            if (b.first >= JointCount || b.second >= JointCount) {
                valid = false;
                break;
            }
            used[b.first] = used[b.first] || b.blend < 1;
            used[b.second] = used[b.second] || b.blend > 0;
            valid = valid && std::isfinite(glm::length(mesh.positions[i])) &&
                    std::abs(glm::length(mesh.normals[i]) - 1) < 0.001f && uv.x >= 0 && uv.x <= 1 &&
                    uv.y >= 0 && uv.y <= 1 && b.blend >= 0 && b.blend <= 1 && b.roughness > 0 &&
                    b.roughness <= 1;
            halfSpan = std::max(halfSpan, std::abs(mesh.positions[i].y) / rig.height);
        }
        CHECK(valid);
        const bool winged = variant / 3 % 2 == 1;
        for (int j = 0; j < JointCount; ++j)
            CHECK(used[j] == (winged || (j != LeftWing && j != RightWing)));
        CHECK((halfSpan > 0.44f) == winged);
        const auto rest = animate(rig, Pose::Standing, 0, 1);
        const auto bite = animate(rig, Pose::MeleeAttack, 0.48, 1);
        const auto breath = animate(rig, Pose::RangedAttack, 0.48, 1);
        const Vec4 skull(rig.pivots[Head], 1);
        CHECK((bite[Head] * skull).x > (rest[Head] * skull).x + 0.055f * rig.height);
        CHECK(glm::dot(Vec3(breath[Head][0]), Vec3(breath[Neck][0])) < 0.91f);
        CHECK(animate(rig, Pose::Hit, 0.28, 1)[Head] != rest[Head]);
        CHECK(animate(rig, Pose::Fidget, 0.48, 1)[Head] != rest[Head]);
        previous = std::move(actor);
    }
}

TEST_CASE("Actor: grounded drakes bear weight on planted toes through a speed-scaled gait") {
    for (u32 variant : {0u, 7u, 11u}) {
        CAPTURE(variant);
        const auto actor = drake(variant);
        const auto& rig = actor.rig;
        REQUIRE(rig.strideLength() > 0);
        for (auto paw : {LeftHand, RightHand, LeftFoot, RightFoot}) {
            CAPTURE(paw);
            std::size_t pad = 0;
            while (pad < actor.skin.size() &&
                   (actor.skin[pad].first != paw || actor.surface.positions[pad].z != 0))
                ++pad;
            REQUIRE(pad < actor.skin.size());
            for (float speed : {23.0f, 164.0f}) {
                const float period = rig.strideLength() / speed;
                const double start = std::ceil(3700.0 / period) * period;
                Vec3 previous(0);
                int planted = 0;
                float peak = 0;
                for (int frame = 0; frame <= 40; ++frame) {
                    const double time = frame * (period / 40.0);
                    const auto palette = animate(rig, Pose::Walking, start + time, period);
                    const Vec3 p = skinned(actor, palette, pad) +
                                   Vec3(static_cast<float>(speed * time) / rig.height, 0, 0);
                    if (frame && p.z < 0.00001f && previous.z < 0.00001f) {
                        CHECK(glm::distance(previous, p) < 0.0001f);
                        ++planted;
                    }
                    peak = std::max(peak, p.z);
                    previous = p;
                }
                CHECK(planted > 19);
                CHECK(peak > 0.035f);
            }
        }
    }
}

TEST_CASE("Actor: a flying drake beats both wings and every drake comes to rest on the floor") {
    for (u32 variant = 0; variant < 12; ++variant) {
        CAPTURE(variant);
        const auto actor = drake(variant);
        const auto& rig = actor.rig;
        const auto dead = animate(rig, Pose::Dead, 0, 0);
        CHECK(dead == animate(rig, Pose::Dying, 1, 1));
        CHECK(dead == animate(rig, Pose::Dead, 3601, 0));
        const bool airborne = variant / 3 == 1;
        float low = 1, high = -1;
        for (int frame = 0; frame <= 16; ++frame) {
            CAPTURE(frame);
            for (auto pose : {Pose::Dying, Pose::Walking}) {
                const auto bones = animate(rig, pose, frame / 16.0, 1);
                float floor = 1, top = 0;
                for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                    const float z = skinned(actor, bones, i).z;
                    floor = std::min(floor, z);
                    top = std::max(top, z);
                }
                CHECK(floor > -0.003f);
                if (!airborne || (pose == Pose::Dying && frame == 16))
                    CHECK(floor < 0.003f);
                if (pose == Pose::Dying && frame == 16)
                    CHECK(top < 0.65f);
                if (airborne && pose == Pose::Walking) {
                    CHECK(floor > 0.02f);
                    CHECK(bones[LeftWing][1].z == doctest::Approx(-bones[RightWing][1].z).epsilon(0.001));
                    low = std::min(low, bones[LeftWing][1].z);
                    high = std::max(high, bones[LeftWing][1].z);
                }
            }
        }
        if (airborne)
            CHECK(high - low > 0.6f);
    }
}
} // namespace
