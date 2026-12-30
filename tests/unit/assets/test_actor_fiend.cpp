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

Actor fiend(u32 id) {
    SpriteViews views;
    views[0] = core::Image(80, 150);
    std::ranges::fill(views[0].pixels(), core::Rgba8{39, 15, 21, 255});
    return bindActor(views, Body::Fiend, id);
}

struct Extent {
    float floor = 2, ceiling = -1, reach = -1, span = 0;
};
Extent extent(const Actor& actor, Pose pose, double t) {
    const auto bones = animate(actor.rig, pose, t, 1);
    Extent result;
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const auto b = actor.skin[i];
        const Vec4 p(actor.surface.positions[i], 1);
        auto v =
            Vec3((bones[b.first] * p) * (1 - b.blend) + (bones[b.second] * p) * b.blend) / actor.rig.height;
        if (!std::isfinite(glm::length(v)))
            FAIL("Invalid skinned point " << i);
        result.floor = std::min(result.floor, v.z);
        result.ceiling = std::max(result.ceiling, v.z);
        result.span = std::max(result.span, std::abs(v.y));
        result.reach = std::max(result.reach, v.x);
    }
    return result;
}

TEST_CASE("Fiend ranks have independent shapes, palettes and articulated extremities") {
    Actor previous;
    for (u32 id = 0; id < 16; ++id) {
        CAPTURE(id);
        auto actor = fiend(id);
        CHECK(actor.rig.body == Body::Fiend);
        CHECK(actor.rig.variant == id);
        const auto& m = actor.surface;
        REQUIRE_FALSE(m.picture.empty());
        REQUIRE_FALSE(m.indices.empty());
        CHECK(m.indices.size() % 3 == 0);
        REQUIRE(*std::ranges::max_element(m.indices) < m.positions.size());
        REQUIRE(m.positions.size() == actor.skin.size());
        REQUIRE(m.positions.size() == m.normals.size());
        REQUIRE(m.positions.size() == m.uvs.size());
        CHECK_FALSE(std::ranges::equal(m.positions, previous.surface.positions));
        CHECK_FALSE(std::ranges::equal(m.picture.pixels(), previous.surface.picture.pixels()));
        std::array<bool, JointCount> used{};
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            const auto uv = m.uvs[i];
            if (!(b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
                  b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 && b.metalness <= 1 && uv.x > 0 &&
                  uv.x < 1 && uv.y > 0 && uv.y < 1 && std::abs(glm::length(m.normals[i]) - 1) < .001f))
                FAIL("Bad vertex " << i);
            if (b.blend < 1)
                used[b.first] = true;
            if (b.blend > 0)
                used[b.second] = true;
        }
        CHECK(std::ranges::count(used, true) >= 13);
        CHECK(std::ranges::any_of(
            actor.skin, [](const Binding& b) { return b.first != b.second && b.blend > 0 && b.blend < 1; }));
        CHECK(used[Head]);
        CHECK(used[Tail]);
        CHECK(used[Tip]);
        if (id < 3 || (id >= 6 && id < 12)) {
            CHECK(used[LeftWing]);
            CHECK(used[RightWing]);
            const auto rest = extent(actor, Pose::Standing, 0);
            CHECK(rest.span > .38f);
            CHECK(animate(actor.rig, Pose::Walking, 0, 1)[LeftWing] !=
                  animate(actor.rig, Pose::Walking, .21, 1)[LeftWing]);
        } else if (id < 6 || id == 15) {
            CHECK(actor.rig.strideLength() > 0);
        }
        previous = std::move(actor);
    }
}

TEST_CASE("Fiend attacks extend, gait stays above ground and the corpse comes to rest") {
    for (u32 id = 0; id < 16; ++id) {
        CAPTURE(id);
        const auto actor = fiend(id);
        const auto& rig = actor.rig;
        const auto rest = extent(actor, Pose::Standing, 0);
        CHECK(rest.ceiling > .75f);
        CHECK(rest.ceiling < 1.27f);
        CHECK(extent(actor, Pose::MeleeAttack, .52).reach > rest.reach + .04f);
        const auto still = animate(rig, Pose::Standing, 0, 1);
        CHECK(animate(rig, Pose::RangedAttack, .5, 1)[Head] != still[Head]);
        CHECK(animate(rig, Pose::Hit, .22, 1)[Spine] != still[Spine]);
        CHECK(animate(rig, Pose::Fidget, .4, 1)[Head] != still[Head]);
        CHECK(animate(rig, Pose::Dead, 0, 0) == animate(rig, Pose::Dying, 1, 1));
        CHECK(animate(rig, Pose::Dead, 0, 0) == animate(rig, Pose::Dead, 35, 1));
        const auto fallen = extent(actor, Pose::Dead, 0);
        CHECK(fallen.ceiling < .56f);
        CHECK(fallen.floor < .007f);
        for (auto pose : {Pose::Walking, Pose::Dying}) {
            for (int frame = 0; frame <= 16; ++frame) {
                CAPTURE(frame);
                const auto e = extent(actor, pose, frame / 16.);
                CHECK(e.floor > -.003f);
                if (pose == Pose::Walking) {
                    if (id < 3 || (id >= 9 && id < 12))
                        CHECK(e.floor > .021f);
                    else
                        CHECK(e.floor < .005f);
                }
            }
        }
    }
}
} // namespace
