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

Actor bind(Body body, u32 variant) {
    SpriteViews views;
    views[0] = core::Image(88, 128);
    std::ranges::fill(views[0].pixels(), core::Rgba8{49, 152, 24, 255});
    return bindActor(views, body, variant);
}

struct Bounds {
    float floor = 2, top = -2, front = -2;
};

Bounds measure(const Actor& actor, const BonePalette& bones) {
    Bounds bounds;
    bool finite = true;
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const auto b = actor.skin[i];
        const Vec4 p(actor.surface.positions[i], 1);
        const auto q =
            Vec3((bones[b.first] * p) * (1 - b.blend) + (bones[b.second] * p) * b.blend) / actor.rig.height;
        finite = finite && std::isfinite(glm::length(q));
        bounds.floor = std::min(bounds.floor, q.z);
        bounds.front = std::max(bounds.front, q.x);
        bounds.top = std::max(bounds.top, q.z);
    }
    CHECK(finite);
    return bounds;
}

TEST_CASE("Constructs and aberrations: independent silhouettes, joint weights and surface finishes") {
    for (auto body : {Body::Construct, Body::Aberration}) {
        Actor previous;
        for (u32 id = 0; id < (body == Body::Construct ? 4u : 6u); ++id) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(id);
            auto actor = bind(body, id);
            REQUIRE(actor.rig.body == body);
            REQUIRE(actor.rig.variant == id);
            const auto& mesh = actor.surface;
            REQUIRE_FALSE(mesh.picture.empty());
            REQUIRE_FALSE(mesh.indices.empty());
            REQUIRE(mesh.indices.size() % 3 == 0);
            REQUIRE(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
            REQUIRE(mesh.positions.size() == mesh.normals.size());
            REQUIRE(mesh.positions.size() == mesh.uvs.size());
            REQUIRE(mesh.positions.size() == actor.skin.size());
            CHECK_FALSE(std::ranges::equal(mesh.positions, previous.surface.positions));
            CHECK_FALSE(std::ranges::equal(mesh.picture.pixels(), previous.surface.picture.pixels()));
            std::array<bool, JointCount> active{};
            bool blended = false, metal = false, dielectric = false;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                const auto uv = mesh.uvs[i];
                if (!(b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
                      b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 && b.metalness <= 1 &&
                      std::abs(glm::length(mesh.normals[i]) - 1) < .001f &&
                      std::isfinite(glm::length(mesh.positions[i])) && uv.x >= 0 && uv.x <= 1 && uv.y >= 0 &&
                      uv.y <= 1))
                    FAIL("Bad binding or surface at vertex " << i);
                active[b.first] |= b.blend < 1;
                active[b.second] |= b.blend > 0;
                blended |= b.first != b.second && b.blend > 0 && b.blend < 1;
                metal |= b.metalness > .55f;
                dielectric |= b.metalness < .1f;
            }
            CHECK(std::ranges::count(active, true) >= 8);
            CHECK(blended);
            CHECK(dielectric);
            if (body == Body::Construct || id < 3)
                CHECK(metal);
            previous = std::move(actor);
        }
    }
}

TEST_CASE("Constructs and aberrations: distinct attacks and reactions, grounded final pose") {
    for (auto body : {Body::Construct, Body::Aberration}) {
        for (u32 id = 0; id < (body == Body::Construct ? 4u : 6u); ++id) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(id);
            const auto actor = bind(body, id);
            const auto& rig = actor.rig;
            REQUIRE(rig.body == body);
            const auto idle = animate(rig, Pose::Standing, .52, 1);
            const auto rest = measure(actor, idle);
            CHECK(rest.top > .78f);
            CHECK(rest.top < 1.15f);
            CHECK(idle[Head] != animate(rig, Pose::Standing, 0, 1)[Head]);
            for (auto pose :
                 {Pose::Walking, Pose::Hit, Pose::MeleeAttack, Pose::RangedAttack, Pose::Fidget}) {
                CAPTURE(static_cast<int>(pose));
                const auto bones = animate(rig, pose, .52, 1);
                CHECK(bones != idle);
                if (pose == Pose::MeleeAttack)
                    CHECK(measure(actor, bones).front > rest.front + .045f);
            }
            const auto dead = animate(rig, Pose::Dead, 0, 0);
            CHECK(dead == animate(rig, Pose::Dead, 64, 1));
            CHECK(dead == animate(rig, Pose::Dying, 1, 1));
            const auto fallen = measure(actor, dead);
            CHECK(std::abs(fallen.floor) < .004f);
            CHECK(fallen.top < rest.top * .6f);
            for (int tick = 0; tick <= 16; ++tick) {
                CAPTURE(tick);
                const auto moving = measure(actor, animate(rig, Pose::Walking, tick / 16., 1));
                if (body == Body::Construct)
                    CHECK(std::abs(moving.floor) < .003f);
                else
                    CHECK(moving.floor > .01f);
                const auto falling = measure(actor, animate(rig, Pose::Dying, tick / 16., 1));
                CHECK(falling.floor > -.004f);
            }
        }
    }
}

TEST_CASE("Constructs: grounded strides keep piston housings rigid and lock the planted sole") {
    for (u32 id = 0; id < 3; ++id) {
        CAPTURE(id);
        const auto rig = bind(Body::Construct, id).rig;
        REQUIRE(rig.strideLength() > 0);
        const auto at = [&](double time, Joint j) {
            return Vec3(animate(rig, Pose::Walking, time, 1)[j] * Vec4(rig.pivots[j], 1));
        };
        for (auto hip : {LeftHip, RightHip}) {
            const auto knee = static_cast<Joint>(hip + 1), foot = static_cast<Joint>(hip + 2);
            for (int tick = 0; tick < 24; ++tick) {
                const double t = tick / 24.;
                const auto ankle = at(t, foot);
                const auto next = at(t + 1. / 24, foot);
                CHECK(glm::distance(at(t, hip), at(t, knee)) ==
                      doctest::Approx(glm::distance(rig.pivots[hip], rig.pivots[knee])));
                CHECK(glm::distance(at(t, knee), ankle) ==
                      doctest::Approx(glm::distance(rig.pivots[knee], rig.pivots[foot])));
                if (std::abs(ankle.z - rig.pivots[foot].z) < .001f &&
                    std::abs(next.z - rig.pivots[foot].z) < .001f)
                    CHECK(ankle.x - next.x == doctest::Approx(rig.strideLength() / 24));
            }
        }
    }
}

TEST_CASE("Constructs: cannon alignment, counter-rotating pump and fixed base") {
    const Vec4 forward(1, 0, 0, 0);
    for (u32 rank = 0; rank < 3; ++rank) {
        const auto rig = bind(Body::Construct, rank).rig;
        const auto shot = animate(rig, Pose::RangedAttack, .5, 1);
        CHECK((shot[RightHand] * forward).x > .91f);
    }
    const auto heart = bind(Body::Construct, 3).rig;
    const auto pressure = animate(heart, Pose::Standing, .32, 1);
    CHECK(pressure[Pelvis] == glm::mat4(1));
    const Vec4 radial(0, 1, 0, 0);
    CHECK((pressure[Tail] * radial).z > .5f);
    CHECK((pressure[Tip] * radial).z < -.5f);
}

TEST_CASE("Aberrations: the rings settle flat while the two pairs of wings beat symmetrically") {
    for (u32 rank = 0; rank < 3; ++rank) {
        const auto eye = bind(Body::Aberration, rank).rig;
        const auto flight = animate(eye, Pose::Standing, .17, 1);
        const auto dead = animate(eye, Pose::Dead, 0, 0);
        const Vec4 axis(1, 0, 0, 0);
        CHECK(glm::distance(flight[LeftWing] * axis, flight[RightWing] * axis) > .5f);
        for (auto ring : {LeftWing, RightWing}) {
            CHECK(std::abs((dead[ring] * axis).z) > .99f);
            CHECK(glm::determinant(flight[ring]) == doctest::Approx(1));
        }
        const auto insect = bind(Body::Aberration, rank + 3);
        const auto& image = insect.surface.picture;
        CHECK(std::ranges::any_of(image.pixels(), [](core::Rgba8 p) { return p.a > 128 && p.a < 220; }));
        const auto up = animate(insect.rig, Pose::Walking, .033, 1);
        const auto down = animate(insect.rig, Pose::Walking, .1, 1);
        for (auto wing : {LeftWing, RightWing}) {
            const Vec4 out(0, wing == LeftWing ? 1.f : -1.f, 0, 0);
            CHECK((up[wing] * out).z > (down[wing] * out).z + .75f);
        }
    }
}
} // namespace
