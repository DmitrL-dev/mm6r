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

SpriteViews cobraViews() {
    SpriteViews views;
    views.front() = core::Image(192, 96);
    std::ranges::fill(views.front().pixels(), core::Rgba8{72, 64, 103, 255});
    return views;
}

TEST_CASE("Actor: cobra coils, hood, eyes and bifurcated tongue are fully skinned") {
    auto views = cobraViews();
    const auto cobra = bindActor(views, Body::Cobra, 1);
    REQUIRE(cobra.rig.body == Body::Cobra);
    const auto& mesh = cobra.surface;
    REQUIRE(mesh.indices.size() > 6000);
    REQUIRE(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
    REQUIRE(mesh.uvs.size() == mesh.positions.size());
    REQUIRE(mesh.normals.size() == mesh.positions.size());
    REQUIRE(cobra.skin.size() == mesh.positions.size());
    REQUIRE(!mesh.picture.empty());
    std::array<bool, JointCount> used{};
    float hood = 0, base = 0;
    std::size_t blended = 0;
    bool forkLeft = false, forkRight = false;
    const float h = cobra.rig.height;
    for (std::size_t i = 0; i < cobra.skin.size(); ++i) {
        const auto b = cobra.skin[i];
        const auto uv = mesh.uvs[i];
        const auto p = mesh.positions[i] / h;
        if (!(b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
              b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 && b.metalness <= 1 && uv.x >= 0 &&
              uv.x <= 1 && uv.y >= 0 && uv.y <= 1 && std::isfinite(glm::length(p)) &&
              std::abs(glm::length(mesh.normals[i]) - 1) < 0.001f)) {
            FAIL("Invalid cobra vertex " << i);
        }
        used[b.first] = true;
        if (b.first != b.second && b.blend > 0 && b.blend < 1) {
            ++blended;
        }
        if (p.z > 0.55f) {
            hood = std::max(hood, std::abs(p.y));
        }
        if (p.z < 0.18f) {
            base = std::max(base, std::abs(p.y));
        }
        if (b.first == 19 && p.x > 0.54f) {
            forkLeft |= p.y > 0.024f;
            forkRight |= p.y < -0.024f;
        }
    }
    CHECK(std::ranges::all_of(used, [](bool f) { return f; }));
    CHECK(blended > 1000);
    CHECK(hood > 0.25f);
    CHECK(base > 0.85f);
    CHECK(forkLeft);
    CHECK(forkRight);
    for (u32 variant : {0u, 2u}) {
        const auto other = bindActor(views, Body::Cobra, variant);
        CHECK(other.surface.positions != mesh.positions);
        CHECK(other.surface.picture.pixels() != mesh.picture.pixels());
    }
    std::ranges::fill(views.front().pixels(), core::Rgba8{0, 128, 63, 255});
    CHECK(bindActor(views, Body::Cobra, 1).surface.picture.pixels() == mesh.picture.pixels());
}

TEST_CASE("Actor: cobra slithers in contact, strikes and settles with an unbroken spine") {
    const auto actor = bindActor(cobraViews(), Body::Cobra, 1);
    const auto& rig = actor.rig;
    REQUIRE(!actor.skin.empty());
    const auto at = [&](const BonePalette& bones, int i) { return Vec3(bones[i] * Vec4(rig.pivots[i], 1)); };
    const auto rest = animate(rig, Pose::Standing, 0, 1);
    const auto walk = animate(rig, Pose::Walking, 0.25, 1);
    CHECK(walk == animate(rig, Pose::Walking, 1.25, 1));
    CHECK(glm::distance(at(walk, 3), at(rest, 3)) > 0.01f * rig.height);
    for (int i = 0; i < 12; ++i) {
        CHECK(at(walk, i).z == doctest::Approx(at(rest, i).z));
    }
    const auto attack = animate(rig, Pose::MeleeAttack, 0.54, 1);
    CHECK(at(attack, 17).x > at(rest, 17).x + 0.27f * rig.height);
    const auto dead = animate(rig, Pose::Dead, 0, 0);
    CHECK(at(dead, 17).z < 0.36f * rig.height);
    CHECK(dead == animate(rig, Pose::Dying, 2, 1));
    CHECK(dead == animate(rig, Pose::Dead, 41, 1));
    for (auto pose : {Pose::Walking, Pose::MeleeAttack, Pose::RangedAttack, Pose::Fidget, Pose::Hit,
                      Pose::Dying, Pose::Dead}) {
        CAPTURE(static_cast<int>(pose));
        const auto frame = animate(rig, pose, 0.5, 1);
        CHECK(frame != rest);
        for (const auto& matrix : frame) {
            CHECK(std::isfinite(glm::determinant(matrix)));
        }
        for (int i = 0; i < 17; ++i) {
            CHECK(glm::distance(at(frame, i), at(frame, i + 1)) ==
                  doctest::Approx(glm::distance(rig.pivots[i], rig.pivots[i + 1])).epsilon(0.0001));
        }
    }
}
} // namespace
