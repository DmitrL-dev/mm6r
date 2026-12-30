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

SpriteViews spiderViews() {
    SpriteViews views;
    views[0] = core::Image(180, 90);
    std::ranges::fill(views[0].pixels(), core::Rgba8{88, 97, 104, 255});
    return views;
}

TEST_CASE("Actor: spiders have eight articulated legs and three original coats") {
    auto views = spiderViews();
    const auto actor = bindActor(views, Body::Spider, 1);
    REQUIRE(actor.rig.body == Body::Spider);
    const auto& mesh = actor.surface;
    REQUIRE(mesh.indices.size() > 9000);
    REQUIRE(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
    REQUIRE(actor.skin.size() == mesh.positions.size());
    REQUIRE(mesh.uvs.size() == mesh.positions.size());
    REQUIRE(mesh.normals.size() == mesh.positions.size());
    REQUIRE(!mesh.picture.empty());
    std::array<bool, JointCount> used{};
    bool blended = false;
    float extent = 0;
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const auto b = actor.skin[i];
        const auto uv = mesh.uvs[i];
        const auto p = mesh.positions[i];
        if (!(b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
              b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 && b.metalness <= 1 && uv.x >= 0 &&
              uv.x <= 1 && uv.y >= 0 && uv.y <= 1 && std::isfinite(glm::length(p)) &&
              std::abs(glm::length(mesh.normals[i]) - 1) < 0.001f)) {
            FAIL("Invalid spider vertex " << i);
        }
        used[b.first] = true;
        blended |= b.first != b.second && b.blend > 0 && b.blend < 1;
        extent = std::max(extent, std::abs(p.y));
    }
    CHECK(std::ranges::all_of(used, [](bool present) { return present; }));
    CHECK(blended);
    CHECK(extent > actor.rig.height * 0.9f);
    CHECK(extent < actor.rig.height * 1.3f);
    for (const auto variant : {0u, 2u}) {
        const auto other = bindActor(views, Body::Spider, variant);
        CHECK(other.surface.positions != mesh.positions);
        CHECK(other.surface.picture.pixels() != mesh.picture.pixels());
    }
    std::ranges::fill(views[0].pixels(), core::Rgba8{255, 0, 255, 255});
    CHECK(bindActor(views, Body::Spider, 1).surface.picture.pixels() == mesh.picture.pixels());
}

std::array<Vec3, 8> spiderFeet(const Actor& actor) {
    std::array<Vec3, 8> feet{};
    std::array<bool, 8> found{};
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const auto slot = actor.skin[i].first;
        const auto p = actor.surface.positions[i];
        if (slot >= 5 && slot % 2 == 1 && p.z == 0) {
            feet[(slot - 5) / 2] = p;
            found[(slot - 5) / 2] = true;
        }
    }
    REQUIRE(std::ranges::all_of(found, [](bool present) { return present; }));
    return feet;
}

TEST_CASE("Actor: all eight spider claws hold their ground at different speeds and scales") {
    const auto actor = bindActor(spiderViews(), Body::Spider, 1);
    const auto& rig = actor.rig;
    const auto feet = spiderFeet(actor);
    REQUIRE(rig.strideLength() > 0);
    for (float scale : {0.5f, 1.25f}) {
        for (float speed : {32.0f, 128.0f}) {
            CAPTURE(scale);
            CAPTURE(speed);
            const float period = scale * rig.strideLength() / speed;
            for (std::size_t i = 0; i < feet.size(); ++i) {
                CAPTURE(i);
                const double start = (i + i / 4) % 2 ? 0.5 : 0;
                // Both tetrapods keep their claws down for 58% of a stride.
                const auto world = [&](double phase) {
                    const double time = (start + phase) * period;
                    const auto bones = animate(rig, Pose::Walking, time, period);
                    const auto claw = bones[5 + 2 * i] * Vec4(feet[i], 1);
                    return scale * Vec3(claw) + Vec3(speed * time, 0, 0);
                };
                const auto contact = world(0.01);
                CHECK(std::abs(contact.z) < 0.001f);
                CHECK(glm::distance(contact, world(0.29)) < 0.001f);
                CHECK(glm::distance(contact, world(0.57)) < 0.001f);
            }
        }
    }
}

TEST_CASE("Actor: spiders alternate planted tetrapods and fold their legs on death") {
    const auto actor = bindActor(spiderViews(), Body::Spider, 1);
    const auto& rig = actor.rig;
    const auto feet = spiderFeet(actor);
    const auto walk = animate(rig, Pose::Walking, 0.25, 1);
    const auto next = animate(rig, Pose::Walking, 0.75, 1);
    CHECK(walk == animate(rig, Pose::Walking, 1.25, 1));
    const auto dead = animate(rig, Pose::Dead, 0, 1);
    CHECK(dead == animate(rig, Pose::Dead, 17, 0));
    CHECK(dead == animate(rig, Pose::Dying, 2, 1));
    for (std::size_t i = 0; i < feet.size(); ++i) {
        CAPTURE(i);
        const auto bone = 5 + 2 * i;
        const Vec4 tip(feet[i], 1);
        const bool planted = ((i + i / 4) % 2) == 0;
        CHECK(std::abs(((planted ? walk : next)[bone] * tip).z) < 0.001f);
        CHECK(((planted ? next : walk)[bone] * tip).z > 0.04f * rig.height);
        CHECK(glm::length(Vec2(dead[bone] * tip)) < glm::length(Vec2(tip)));
        const Vec4 pivot(rig.pivots[bone], 1);
        CHECK(glm::distance(walk[bone] * pivot, walk[bone - 1] * pivot) < 0.001f);
    }
    const auto idle = animate(rig, Pose::Standing, 0.5, 1);
    for (auto pose : {Pose::Walking, Pose::Hit, Pose::MeleeAttack, Pose::RangedAttack, Pose::Fidget,
                      Pose::Dying, Pose::Dead}) {
        CAPTURE(static_cast<int>(pose));
        const auto palette = animate(rig, pose, 0.5, 1);
        CHECK(palette != idle);
        for (const auto& matrix : palette) {
            CHECK(glm::determinant(matrix) == doctest::Approx(1.0f).epsilon(0.0001));
        }
    }
}
} // namespace
