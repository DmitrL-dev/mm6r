#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace {
using namespace mm6r;
using namespace mm6r::assets;
using Pose = data::MonsterPose;

Actor bat(u32 variant) {
    SpriteViews views;
    views.front() = core::Image(112, 80);
    std::ranges::fill(views.front().pixels(), core::Rgba8{87, 61, 45, 255});
    return bindActor(views, Body::Bat, variant);
}

TEST_CASE("Actor: bat variants have articulated, textured wings") {
    const auto first = bat(0);
    for (u32 id : {0u, 1u, 2u}) {
        CAPTURE(id);
        const auto actor = bat(id);
        const auto& mesh = actor.surface;
        REQUIRE(actor.rig.body == Body::Bat);
        REQUIRE(!mesh.indices.empty());
        REQUIRE(!mesh.picture.empty());
        CHECK(mesh.indices.size() % 3 == 0);
        REQUIRE(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
        REQUIRE(mesh.positions.size() == actor.skin.size());
        REQUIRE(mesh.positions.size() == mesh.uvs.size());
        REQUIRE(mesh.positions.size() == mesh.normals.size());
        if (id)
            CHECK(first.surface.positions != mesh.positions);
        std::size_t blended = 0;
        bool valid = true;
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            const auto uv = mesh.uvs[i];
            valid = valid && b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
                    std::isfinite(glm::length(mesh.positions[i])) &&
                    std::abs(glm::length(mesh.normals[i]) - 1) < 0.001f && uv.x >= 0 && uv.x <= 1 &&
                    uv.y >= 0 && uv.y <= 1;
            if (b.first != b.second && b.blend > 0 && b.blend < 1)
                ++blended;
        }
        CHECK(valid);
        CHECK(blended > 0);
    }
}

TEST_CASE("Actor: bat wing tips beat together, jaw opens on attack and flight stops on landing") {
    const auto actor = bat(1);
    const auto& rig = actor.rig;
    const float h = rig.height;
    REQUIRE(h > 0);
    auto top = [&](float side, const BonePalette& bones) {
        float z = -h;
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto p = actor.surface.positions[i];
            if (p.y * side < 0.66f * h)
                continue;
            const auto b = actor.skin[i];
            const auto q = Vec4(p, 1);
            z = std::max(z, ((1 - b.blend) * (bones[b.first] * q) + b.blend * (bones[b.second] * q)).z);
        }
        return z / h;
    };
    float high = -1, low = 2;
    for (int i = 0; i < 32; ++i) {
        const auto pose = animate(rig, Pose::Walking, i / 32.0, 1);
        const float left = top(1, pose), right = top(-1, pose);
        CHECK(left == doctest::Approx(right).epsilon(0.001f));
        high = std::max(high, left);
        low = std::min(low, left);
    }
    CHECK(high - low > 0.35f);
    const auto bite = animate(rig, Pose::MeleeAttack, 0.45, 1);
    CHECK(bite[Neck] != bite[Head]);
    const auto dead = animate(rig, Pose::Dead, 0, 1);
    CHECK(dead == animate(rig, Pose::Dead, 10, 1));
    CHECK(dead == animate(rig, Pose::Dying, 1, 1));
    CHECK(top(1, dead) < low);
    float bottom = h;
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const auto b = actor.skin[i];
        const Vec4 p(actor.surface.positions[i], 1);
        const auto at = (1 - b.blend) * (dead[b.first] * p) + b.blend * (dead[b.second] * p);
        bottom = std::min(bottom, at.z);
    }
    CHECK(std::abs(bottom) < 0.001f * h);
}
} // namespace
