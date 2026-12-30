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

Actor elemental(u32 id) {
    SpriteViews views;
    views[0] = core::Image(90, 128);
    std::ranges::fill(views[0].pixels(), core::Rgba8{50, 41, 11, 255});
    return bindActor(views, Body::Elemental, id);
}

struct Bounds {
    float bottom = 2, top = -1, nose = -1;
};

Bounds measure(const Actor& actor, const BonePalette& pose) {
    Bounds bounds;
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const auto b = actor.skin[i];
        const Vec4 p(actor.surface.positions[i], 1);
        const auto q =
            Vec3((pose[b.first] * p) * (1 - b.blend) + (pose[b.second] * p) * b.blend) / actor.rig.height;
        if (!std::isfinite(glm::length(q)))
            FAIL("Nonfinite position " << i);
        bounds.bottom = std::min(bounds.bottom, q.z);
        bounds.top = std::max(bounds.top, q.z);
        bounds.nose = std::max(bounds.nose, q.x);
    }
    return bounds;
}

TEST_CASE("Elementals: each rank has its own silhouette and material, including translucent edges") {
    Actor previous;
    for (u32 id = 0; id < 18; ++id) {
        CAPTURE(id);
        auto actor = elemental(id);
        const auto& m = actor.surface;
        REQUIRE(actor.rig.body == Body::Elemental);
        REQUIRE(actor.rig.variant == id);
        REQUIRE_FALSE(m.picture.empty());
        REQUIRE_FALSE(m.indices.empty());
        REQUIRE(m.indices.size() % 3 == 0);
        REQUIRE(*std::ranges::max_element(m.indices) < m.positions.size());
        REQUIRE(m.positions.size() == actor.skin.size());
        REQUIRE(m.normals.size() == m.positions.size());
        REQUIRE(m.uvs.size() == m.positions.size());
        CHECK_FALSE(std::ranges::equal(m.positions, previous.surface.positions));
        CHECK_FALSE(std::ranges::equal(m.picture.pixels(), previous.surface.picture.pixels()));
        std::array<bool, JointCount> used{};
        int lo = 255, hi = 0;
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            const auto uv = m.uvs[i];
            if (!(b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
                  b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 && b.metalness <= 1 &&
                  std::abs(glm::length(m.normals[i]) - 1) < 0.001f && uv.x > 0 && uv.x < 1 && uv.y > 0 &&
                  uv.y < 1))
                FAIL("Invalid vertex " << i);
            const int alpha = m.picture
                                  .at(static_cast<u32>(uv.x * m.picture.width()),
                                      static_cast<u32>(uv.y * m.picture.height()))
                                  .a;
            lo = std::min(lo, alpha);
            hi = std::max(hi, alpha);
            used[b.first] = used[b.first] || b.blend < 1;
            used[b.second] = used[b.second] || b.blend > 0;
        }
        CHECK(std::ranges::count(used, true) >= 7);
        CHECK(std::ranges::any_of(
            actor.skin, [](const Binding& b) { return b.first != b.second && b.blend > 0 && b.blend < 1; }));
        if (id / 3 == 1) {
            CHECK(lo == 255);
            CHECK(actor.rig.strideLength() > 0);
        } else {
            CHECK(lo >= 145);
            CHECK(lo < 210);
            CHECK(hi > 220);
        }
        previous = std::move(actor);
    }
}

TEST_CASE("Elementals: moving waves, reaching attacks and a continuous return to the ground") {
    for (u32 id = 0; id < 18; ++id) {
        CAPTURE(id);
        const auto actor = elemental(id);
        const auto& rig = actor.rig;
        const auto rest = animate(rig, Pose::Standing, 0, 1);
        const auto bounds = measure(actor, rest);
        CHECK(bounds.top > (id >= 15 ? 0.32f : 0.81f));
        CHECK(bounds.top < 1.15f);
        CHECK(animate(rig, Pose::Standing, .32, 1)[Head] != rest[Head]);
        CHECK(animate(rig, Pose::Fidget, .55, 1)[Head] != rest[Head]);
        CHECK(animate(rig, Pose::Hit, .23, 1)[Spine] != rest[Spine]);
        CHECK(animate(rig, Pose::RangedAttack, .56, 1)[Head] != rest[Head]);
        const auto attack = measure(actor, animate(rig, Pose::MeleeAttack, .52, 1));
        CHECK(attack.nose > bounds.nose + .045f);
        const auto dead = animate(rig, Pose::Dead, 0, 0);
        CHECK(dead == animate(rig, Pose::Dead, 5000, .76f));
        CHECK(dead == animate(rig, Pose::Dying, 1, 1));
        const auto fallen = measure(actor, dead);
        CHECK(fallen.bottom < .005f);
        CHECK(fallen.top < bounds.top * .5f);
        for (auto pose : {Pose::Walking, Pose::Dying}) {
            for (int tick = 0; tick <= 16; ++tick) {
                CAPTURE(tick);
                const auto current = measure(actor, animate(rig, pose, tick / 16., 1));
                CHECK(current.bottom > -.003f);
                if (pose == Pose::Walking) {
                    if (id / 3 == 1 || id >= 15)
                        CHECK(current.bottom < .004f);
                    if (id < 3 || id / 3 == 4)
                        CHECK(current.bottom > .015f);
                }
            }
        }
    }
}
TEST_CASE("Air: the base of a revolving funnel remains centred as its strands turn") {
    for (u32 id = 0; id < 3; ++id) {
        CAPTURE(id);
        const auto actor = elemental(id);
        const auto& rig = actor.rig;
        for (int tick = 0; tick <= 12; ++tick) {
            const auto pose = animate(rig, Pose::Walking, tick / 12., 1);
            const Vec3 centre = Vec3(pose[Pelvis][3]);
            float radius = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const Vec4 p(actor.surface.positions[i], 1);
                if (p.z > .08f * rig.height)
                    continue;
                const auto b = actor.skin[i];
                const auto point = Vec3((1 - b.blend) * (pose[b.first] * p) + b.blend * (pose[b.second] * p));
                radius = std::max(radius, glm::length(Vec2(point - centre)) / rig.height);
            }
            CHECK(radius > .005f);
            CHECK(radius < .06f);
        }
    }
}
} // namespace
