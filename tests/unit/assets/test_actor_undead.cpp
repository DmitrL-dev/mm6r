#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
using namespace mm6r;
using namespace mm6r::assets;
using Pose = data::MonsterPose;

Actor undead(u32 id) {
    SpriteViews views;
    views[0] = core::Image(60, 140);
    std::ranges::fill(views[0].pixels(), core::Rgba8{43, 18, 25, 255});
    return bindActor(views, Body::Undead, id);
}

Vec3 skinned(const Actor& actor, const BonePalette& bones, std::size_t i) {
    const auto b = actor.skin[i];
    const Vec4 p(actor.surface.positions[i], 1);
    return Vec3((1 - b.blend) * (bones[b.first] * p) + b.blend * (bones[b.second] * p)) / actor.rig.height;
}

TEST_CASE("Undead: the nine ranks have distinct anatomy, equipment and materials") {
    Actor previous;
    for (u32 id = 0; id < 9; ++id) {
        CAPTURE(id);
        auto actor = undead(id);
        const auto& m = actor.surface;
        REQUIRE(actor.rig.body == Body::Undead);
        CHECK(actor.rig.variant == id);
        REQUIRE_FALSE(m.indices.empty());
        REQUIRE(m.indices.size() % 3 == 0);
        REQUIRE(*std::ranges::max_element(m.indices) < m.positions.size());
        REQUIRE(m.positions.size() == actor.skin.size());
        REQUIRE(m.normals.size() == actor.skin.size());
        REQUIRE(m.uvs.size() == actor.skin.size());
        REQUIRE_FALSE(m.picture.empty());
        CHECK_FALSE(std::ranges::equal(m.positions, previous.surface.positions));
        CHECK_FALSE(std::ranges::equal(m.picture.pixels(), previous.surface.picture.pixels()));
        std::array<bool, JointCount> used{};
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            const auto uv = m.uvs[i];
            if (!(b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
                  b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 && b.metalness <= 1 &&
                  std::isfinite(glm::length(m.positions[i])) &&
                  std::abs(glm::length(m.normals[i]) - 1) < 0.001f && uv.x >= 0 && uv.x <= 1 && uv.y >= 0 &&
                  uv.y <= 1))
                FAIL("Bad surface vertex " << i);
            used[b.first] = used[b.first] || b.blend < 1;
            used[b.second] = used[b.second] || b.blend > 0;
        }
        for (const auto joint : {Head, Spine, LeftHand, RightHand, Tip})
            CHECK(used[joint]);
        const auto alpha = std::ranges::minmax_element(m.picture.pixels(), {}, &core::Rgba8::a);
        if (id >= 6) {
            CHECK(alpha.min->a >= 145);
            CHECK(alpha.min->a < 170);
            CHECK(alpha.max->a > 225);
            CHECK(alpha.max->a <= 250);
        } else {
            CHECK(alpha.min->a == 255);
        }
        previous = std::move(actor);
    }
}

TEST_CASE("Undead: attacks reach forward, jaws open, the dying pose settles into a stable corpse") {
    for (u32 id = 0; id < 9; ++id) {
        CAPTURE(id);
        const auto actor = undead(id);
        const auto& rig = actor.rig;
        const auto rest = animate(rig, Pose::Standing, 0, 1);
        const auto strike = animate(rig, Pose::MeleeAttack, 0.52, 1);
        const Vec4 wrist(rig.pivots[RightHand], 1);
        CHECK((strike[RightHand] * wrist).x > (rest[RightHand] * wrist).x + 0.074f * rig.height);
        CHECK(glm::dot(Vec3(strike[Head][0]), Vec3(strike[Tip][0])) < 0.96f);
        CHECK(animate(rig, Pose::RangedAttack, 0.48, 1)[LeftHand] != rest[LeftHand]);
        CHECK(animate(rig, Pose::Hit, 0.25, 1)[Spine] != rest[Spine]);
        CHECK(animate(rig, Pose::Fidget, 0.48, 1)[Head] != rest[Head]);
        CHECK(animate(rig, Pose::Dead, 0, 0) == animate(rig, Pose::Dying, 1, 1));
        CHECK(animate(rig, Pose::Dead, 0, 0) == animate(rig, Pose::Dead, 6500, 0));
        const auto dead = animate(rig, Pose::Dead, 0, 0);
        CHECK(dead[RightHand] != dead[Pelvis]);
        if (id < 6) {
            CHECK(rig.strideLength() > 0);
            CHECK(dead[LeftKnee] != dead[LeftHip]);
        }
        for (const auto pose : {Pose::Dying, Pose::Walking}) {
            float high = -1, low = 2;
            for (int frame = 0; frame <= 24; ++frame) {
                CAPTURE(frame);
                const auto bones = animate(rig, pose, frame / 24.0, 1);
                float floor = 2, top = -1;
                for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                    const float z = skinned(actor, bones, i).z;
                    floor = std::min(floor, z);
                    top = std::max(top, z);
                }
                CHECK(floor > -0.004f);
                if (pose == Pose::Walking) {
                    if (id < 6)
                        CHECK(floor < 0.004f);
                    else
                        CHECK(floor > 0.015f);
                    high = std::max(high, floor);
                    low = std::min(low, floor);
                } else if (frame == 24) {
                    CHECK(floor < 0.004f);
                    CHECK(top < 0.56f);
                }
            }
            if (id >= 6 && pose == Pose::Walking)
                CHECK(high - low > 0.01f);
        }
    }
}
} // namespace
