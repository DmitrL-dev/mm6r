#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace {
using namespace mm6r;
using namespace mm6r::assets;
using Pose = data::MonsterPose;

Actor rat(u32 variant) {
    SpriteViews views;
    views[0] = core::Image(180, 100);
    std::ranges::fill(views[0].pixels(), core::Rgba8{118, 109, 97, 255});
    return bindActor(views, Body::Rat, variant);
}

TEST_CASE("Actor: rat coats share one fully skinned mesh with a tapered tail and whiskers") {
    const auto animal = rat(1);
    REQUIRE(animal.rig.body == Body::Rat);
    const auto& mesh = animal.surface;
    REQUIRE_FALSE(mesh.picture.empty());
    REQUIRE_FALSE(mesh.indices.empty());
    REQUIRE(mesh.positions.size() == animal.skin.size());
    REQUIRE(mesh.positions.size() == mesh.normals.size());
    REQUIRE(mesh.positions.size() == mesh.uvs.size());
    CHECK(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
    bool valid = true;
    float front = 0, rear = 0;
    for (std::size_t i = 0; i < animal.skin.size(); ++i) {
        const auto b = animal.skin[i];
        const auto uv = mesh.uvs[i];
        valid &= b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 && uv.x >= 0 &&
                 uv.x <= 1 && uv.y >= 0 && uv.y <= 1 && std::abs(glm::length(mesh.normals[i]) - 1) < 0.001f;
        front = std::max(front, mesh.positions[i].x);
        rear = std::min(rear, mesh.positions[i].x);
    }
    CHECK(valid);
    CHECK(front > animal.rig.height * 0.8f);
    CHECK(rear < -animal.rig.height * 1.5f);
    const auto first = rat(0), last = rat(2);
    CHECK(first.surface.positions == mesh.positions);
    CHECK(first.surface.picture.pixels() != mesh.picture.pixels());
    CHECK(last.surface.picture.pixels() != mesh.picture.pixels());
    CHECK(first.surface.picture.pixels() != last.surface.picture.pixels());
}

TEST_CASE("Actor: rat toe pads hold their ground at different speeds and scales after an hour") {
    const auto animal = rat(1);
    const auto& rig = animal.rig;
    REQUIRE(rig.strideLength() > 0);
    for (auto paw : {LeftHand, RightHand, LeftFoot, RightFoot}) {
        CAPTURE(paw);
        std::size_t i = 0;
        while (i < animal.skin.size() && (animal.skin[i].first != paw || animal.surface.positions[i].z != 0))
            ++i;
        REQUIRE(i < animal.skin.size());
        const Vec4 pad(animal.surface.positions[i], 1);
        const double start = paw == LeftHand || paw == RightFoot ? 0 : 0.5;
        for (float scale : {0.5f, 1.25f}) {
            for (float speed : {32.0f, 128.0f}) {
                CAPTURE(scale);
                CAPTURE(speed);
                const float period = scale * rig.strideLength() / speed;
                // Start at the next complete stride after the idle clock wraps.
                const double base = std::ceil(3600.0 / period) * period;
                const auto world = [&](double phase) {
                    const double dt = (start + phase) * period;
                    const auto bones = animate(rig, Pose::Walking, base + dt, period);
                    return scale * Vec3(bones[paw] * pad) + Vec3(speed * dt, 0, 0);
                };
                const auto contact = world(0.01);
                CHECK(std::abs(contact.z) < 0.001f);
                CHECK(glm::distance(contact, world(0.28)) < 0.001f);
                CHECK(glm::distance(contact, world(0.55)) < 0.001f);
            }
        }
    }
}

TEST_CASE("Actor: a rat alternates its four paws, lunges to bite, and settles on its side") {
    const auto animal = rat(1);
    const auto& rig = animal.rig;
    const auto at = [&](const BonePalette& bones, Joint j) {
        return Vec3(bones[j] * Vec4(rig.pivots[j], 1)) / rig.height;
    };
    constexpr std::array<Joint, 4> paws{LeftHand, RightHand, LeftFoot, RightFoot};
    std::array<float, 4> lifts{};
    float floorError = 0;
    for (int i = 0; i < 32; ++i) {
        const auto frame = animate(rig, Pose::Walking, i / 32.0, 1);
        float floor = 1;
        for (std::size_t j = 0; j < paws.size(); ++j) {
            const auto paw = paws[j];
            const float dz = at(frame, paw).z - rig.pivots[paw].z / rig.height;
            floor = std::min(floor, dz);
            lifts[j] = std::max(lifts[j], dz);
        }
        floorError = std::max(floorError, std::abs(floor));
    }
    CHECK(floorError < 0.001f);
    for (float lift : lifts)
        CHECK(lift > 0.025f);
    const auto rest = animate(rig, Pose::Standing, 0, 1);
    const auto attack = animate(rig, Pose::MeleeAttack, 0.54, 1);
    CHECK(at(attack, Head).x > at(rest, Head).x + 0.07f);
    CHECK(glm::distance(at(rest, Tip), at(animate(rig, Pose::Walking, 0.25, 1), Tip)) > 0.01f);
    const auto dead = animate(rig, Pose::Dead, 0, 0);
    CHECK(animate(rig, Pose::Dying, 1, 1) == dead);
    CHECK(animate(rig, Pose::Dead, 5, 1) == dead);
    CHECK(at(dead, Pelvis).z < at(rest, Pelvis).z);
    float gap = 0;
    for (int i = 0; i <= 32; ++i) {
        const auto frame = animate(rig, Pose::Dying, i / 32.0, 1);
        float floor = 1;
        for (std::size_t j = 0; j < animal.skin.size(); ++j) {
            const auto b = animal.skin[j];
            const Vec4 p(animal.surface.positions[j], 1);
            const auto z = (1 - b.blend) * (frame[b.first] * p).z + b.blend * (frame[b.second] * p).z;
            floor = std::min(floor, z / rig.height);
        }
        gap = std::max(gap, std::abs(floor));
    }
    CHECK(gap < 0.003f);
}
} // namespace
