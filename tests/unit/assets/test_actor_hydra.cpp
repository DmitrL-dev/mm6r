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

Actor beast(Body body, u32 variant) {
    SpriteViews views;
    views.front() = core::Image(160, 128);
    std::ranges::fill(views.front().pixels(), core::Rgba8{67, 89, 81, 255});
    return bindActor(views, body, variant);
}

Vec3 position(const Actor& actor, const BonePalette& bones, std::size_t i) {
    const auto b = actor.skin[i];
    const auto p = Vec4(actor.surface.positions[i], 1);
    return Vec3((1 - b.blend) * (bones[b.first] * p) + b.blend * (bones[b.second] * p)) / actor.rig.height;
}

TEST_CASE("Actor: reptile morphs have distinct geometry, complete skinning and grounded final poses") {
    for (auto body : {Body::Hydra, Body::Serpent, Body::Cockatrice}) {
        CAPTURE(body);
        Actor previous;
        for (u32 variant : {0u, 1u, 2u}) {
            CAPTURE(variant);
            auto actor = beast(body, variant);
            const auto& mesh = actor.surface;
            const auto& rig = actor.rig;
            REQUIRE(rig.body == body);
            REQUIRE(rig.variant == variant);
            REQUIRE_FALSE(mesh.indices.empty());
            REQUIRE_FALSE(mesh.picture.empty());
            REQUIRE(mesh.positions.size() == mesh.uvs.size());
            REQUIRE(mesh.positions.size() == mesh.normals.size());
            REQUIRE(mesh.positions.size() == actor.skin.size());
            REQUIRE(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
            CHECK(previous.surface.positions != mesh.positions);
            CHECK(previous.surface.picture.pixels() != mesh.picture.pixels());
            bool valid = true;
            float height = 0, span = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                const auto uv = mesh.uvs[i];
                valid = valid && std::isfinite(glm::length(mesh.positions[i])) && b.first < JointCount &&
                        b.second < JointCount && b.blend >= 0 && b.blend <= 1 && uv.x >= 0 && uv.y >= 0 &&
                        uv.x <= 1 && uv.y <= 1 && std::abs(glm::length(mesh.normals[i]) - 1) < 0.001f;
                height = std::max(height, mesh.positions[i].z / rig.height);
                span = std::max(span, std::abs(mesh.positions[i].y) / rig.height);
            }
            REQUIRE(valid);
            CHECK(height > 0.85f);
            if (body == Body::Serpent)
                CHECK(span < 0.31f);
            else
                CHECK(span > 0.46f);
            const auto rest = animate(rig, Pose::Standing, 0, 1);
            const auto dead = animate(rig, Pose::Dead, 0, 0);
            CHECK(dead == animate(rig, Pose::Dying, 1, 1));
            CHECK(dead == animate(rig, Pose::Dead, 100, 1));
            for (auto pose : {Pose::Walking, Pose::MeleeAttack, Pose::RangedAttack, Pose::Hit, Pose::Fidget})
                CHECK(rest != animate(rig, pose, 0.42, 1));
            for (int i = 0; i <= 16; ++i) {
                CAPTURE(i);
                const auto bones = animate(rig, Pose::Dying, i / 16., 1);
                float floor = 2, top = 0;
                for (std::size_t j = 0; j < actor.skin.size(); ++j) {
                    const auto p = position(actor, bones, j);
                    floor = std::min(floor, p.z);
                    top = std::max(top, p.z);
                }
                CHECK(std::abs(floor) < 0.004f);
                if (i == 16)
                    CHECK(top < 0.53f);
            }
            previous = std::move(actor);
        }
    }
}

TEST_CASE("Actor: five hydra necks hunt independently and the serpent propels itself in a travelling wave") {
    const auto hydra = beast(Body::Hydra, 1);
    const auto& rig = hydra.rig;
    const auto snap = animate(rig, Pose::MeleeAttack, 0.47, 1);
    const auto rest = animate(rig, Pose::Standing, 0, 1);
    std::array<float, 5> travel{};
    for (std::size_t i = 0; i < travel.size(); ++i) {
        const auto neck = 1 + i * 3;
        const Vec4 p(rig.pivots[neck + 1], 1);
        const auto delta = Vec3((snap[neck + 1] - rest[neck + 1]) * p) / rig.height;
        travel[i] = delta.x;
        CHECK(glm::distance(Vec3(snap[neck + 1][0]), Vec3(snap[neck + 2][0])) > 0.06f);
        if (i)
            CHECK(snap[neck] != snap[neck - 3]);
    }
    CHECK(*std::ranges::max_element(travel) > 0.12f);
    CHECK(*std::ranges::max_element(travel) - *std::ranges::min_element(travel) > 0.08f);
    const auto serpent = beast(Body::Serpent, 1);
    auto tail = std::ranges::min_element(serpent.surface.positions, {}, &Vec3::x);
    const auto i = static_cast<std::size_t>(tail - serpent.surface.positions.begin());
    float low = 1, high = -1;
    for (int k = 0; k < 24; ++k) {
        const auto bones = animate(serpent.rig, Pose::Walking, k / 24., 1);
        const float y = position(serpent, bones, i).y;
        low = std::min(low, y);
        high = std::max(high, y);
    }
    CHECK(high - low > 0.09f);
}

TEST_CASE("Actor: a cockatrice plants each foot and fans the primary feathers on attack") {
    const auto bird = beast(Body::Cockatrice, 2);
    const auto& rig = bird.rig;
    REQUIRE(rig.strideLength() > 0);
    for (auto paw : {LeftFoot, RightFoot}) {
        std::size_t i = 0;
        while (i < bird.skin.size() && (bird.skin[i].first != paw || bird.surface.positions[i].z != 0))
            ++i;
        REQUIRE(i < bird.skin.size());
        const float speed = 91.0f, period = rig.strideLength() / speed;
        const double base = std::ceil(3601. / period) * period;
        int supports = 0;
        Vec3 last(0);
        float peak = 0;
        for (int frame = 0; frame <= 40; ++frame) {
            const auto dt = frame * period / 40.;
            const auto bones = animate(rig, Pose::Walking, base + dt, period);
            const auto p = position(bird, bones, i) + Vec3(static_cast<float>(speed * dt) / rig.height, 0, 0);
            if (frame && last.z < 0.00001f && p.z < 0.00001f) {
                CHECK(glm::distance(last, p) < 0.0001f);
                ++supports;
            }
            peak = std::max(peak, p.z);
            last = p;
        }
        CHECK(supports >= 20);
        CHECK(peak > 0.038f);
    }
    const auto attack = animate(rig, Pose::RangedAttack, 0.5, 1);
    const auto idle = animate(rig, Pose::Standing, 0, 1);
    CHECK(glm::distance(Vec3(attack[LeftWing][1]), Vec3(idle[LeftWing][1])) > 0.22f);
}
} // namespace
