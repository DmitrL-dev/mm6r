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
Actor feral(u32 variant) {
    SpriteViews views;
    views.front() = core::Image(120, 170);
    std::ranges::fill(views.front().pixels(), core::Rgba8{76, 98, 77, 255});
    return bindActor(views, Body::Feral, variant);
}

Vec3 point(const Actor& actor, const BonePalette& bones, std::size_t i) {
    const auto b = actor.skin[i];
    const auto v = Vec4(actor.surface.positions[i], 1);
    return Vec3((bones[b.first] * v) * (1 - b.blend) + (bones[b.second] * v) * b.blend) / actor.rig.height;
}

TEST_CASE("Actor: feral tribes differ in build, pigment, head and equipment") {
    Actor previous;
    for (u32 id = 0; id < 18; ++id) {
        CAPTURE(id);
        auto actor = feral(id);
        const auto& rig = actor.rig;
        const auto& mesh = actor.surface;
        REQUIRE(rig.body == Body::Feral);
        CHECK(rig.variant == id);
        REQUIRE(rig.height > 0);
        REQUIRE(rig.strideLength() > 0);
        REQUIRE_FALSE(mesh.indices.empty());
        REQUIRE_FALSE(mesh.picture.empty());
        REQUIRE(mesh.positions.size() == mesh.uvs.size());
        REQUIRE(mesh.positions.size() == mesh.normals.size());
        REQUIRE(mesh.positions.size() == actor.skin.size());
        REQUIRE(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
        CHECK(previous.surface.positions != mesh.positions);
        CHECK(previous.surface.picture.pixels() != mesh.picture.pixels());
        bool valid = true;
        float peak = 0;
        std::array<int, JointCount> count{};
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            const auto uv = mesh.uvs[i];
            valid = valid && b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
                    b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 && b.metalness <= 1 &&
                    uv.x >= 0 && uv.y >= 0 && uv.x <= 1 && uv.y <= 1 &&
                    std::isfinite(glm::length(mesh.positions[i])) &&
                    std::abs(glm::length(mesh.normals[i]) - 1) < 0.001f;
            if (b.first < JointCount)
                ++count[b.first];
            peak = std::max(peak, mesh.positions[i].z / rig.height);
        }
        REQUIRE(valid);
        CHECK(peak > 0.84f);
        for (auto joint : {Head, Neck, RightHand, LeftHand, RightFoot, LeftFoot})
            CHECK(count[joint] > 20);
        const auto rest = animate(rig, Pose::Standing, 0, 1);
        const auto strike = animate(rig, Pose::MeleeAttack, 0.5, 1);
        const auto aim = animate(rig, Pose::RangedAttack, 0.46, 1);
        const auto on = [&](const BonePalette& pose, Joint j) {
            return Vec3(pose[j] * Vec4(rig.pivots[j], 1)) / rig.height;
        };
        CHECK(on(strike, RightHand).x - on(rest, RightHand).x > 0.105f);
        if (id / 3 == 2) {
            CHECK(on(aim, LeftHand).x - on(aim, RightHand).x > 0.23f);
            CHECK(std::abs(on(aim, LeftHand).z - on(aim, RightHand).z) < 0.08f);
        }
        CHECK(animate(rig, Pose::Fidget, 0.36, 1)[Head] != rest[Head]);
        CHECK(animate(rig, Pose::Hit, 0.32, 1)[Head] != rest[Head]);
        previous = std::move(actor);
    }
}

TEST_CASE("Actor: feral gait locks both soles at world speed and the weapon falls with its owner") {
    for (u32 id = 0; id < 18; ++id) {
        CAPTURE(id);
        const auto actor = feral(id);
        const auto& rig = actor.rig;
        const float speed = 102.0f, period = rig.strideLength() / speed;
        const double base = std::ceil(3699.0 / period) * period;
        for (auto foot : {LeftFoot, RightFoot}) {
            std::size_t i = 0;
            while (i < actor.skin.size() &&
                   (actor.skin[i].first != foot || actor.surface.positions[i].z != 0))
                ++i;
            REQUIRE(i < actor.skin.size());
            Vec3 last(0);
            int planted = 0;
            float lift = 0;
            for (int j = 0; j <= 32; ++j) {
                const double dt = j * period / 32.0;
                const auto step = animate(rig, Pose::Walking, base + dt, period);
                const auto p =
                    point(actor, step, i) + Vec3(static_cast<float>(speed * dt) / rig.height, 0, 0);
                if (j && last.z < 0.00001f && p.z < 0.00001f) {
                    CHECK(glm::distance(last, p) < 0.0001f);
                    ++planted;
                }
                last = p;
                lift = std::max(lift, p.z);
            }
            CHECK(planted >= 16);
            CHECK(lift > 0.03f);
        }
        const auto dead = animate(rig, Pose::Dead, 0, 0);
        CHECK(dead == animate(rig, Pose::Dead, 676, 0));
        CHECK(dead == animate(rig, Pose::Dying, 1, 1));
        for (int j = 0; j <= 12; ++j) {
            CAPTURE(j);
            const auto bones = animate(rig, Pose::Dying, j / 12., 1);
            float lo = 1, hi = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const float z = point(actor, bones, i).z;
                lo = std::min(lo, z);
                hi = std::max(hi, z);
            }
            CHECK(std::abs(lo) < 0.003f);
            if (j == 12)
                CHECK(hi < 0.52f);
        }
    }
}
} // namespace
