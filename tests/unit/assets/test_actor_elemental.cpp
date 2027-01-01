#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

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
// Cast from in front of the rib cage. Overlapping muscle shells can look
// connected in profile but add two more skin crossings at the same height.
int chestCrossings(const Actor& actor, float y, float z, const BonePalette* bones = nullptr) {
    const auto& mesh = actor.surface;
    const auto position = [&](u32 i) {
        const auto b = actor.skin[i];
        const Vec4 p(mesh.positions[i], 1);
        const auto q = bones ? glm::mix((*bones)[b.first] * p, (*bones)[b.second] * p, b.blend) : p;
        return Vec3(q) * (1000 / actor.rig.height);
    };
    int hits = 0;
    for (std::size_t k = 0; k < mesh.indices.size(); k += 3) {
        const auto i = mesh.indices[k];
        const auto b = actor.skin[i];
        if (b.first != Spine && b.first != LeftArm && b.first != RightArm)
            continue;
        if (b.metalness > 0 || b.roughness < .3f)
            continue;
        const auto p = position(i);
        const auto u = position(mesh.indices[k + 1]) - p;
        const auto v = position(mesh.indices[k + 2]) - p;
        const float area = u.y * v.z - u.z * v.y;
        if (std::abs(area) < 1e-5f)
            continue;
        const float s = ((y - p.y) * v.z - (z - p.z) * v.y) / area;
        const float t = (u.y * (z - p.z) - u.z * (y - p.y)) / area;
        if (s >= 0 && t >= 0 && s + t <= 1 && p.x + s * u.x + t * v.x > 0)
            ++hits;
    }
    return hits;
}

TEST_CASE("Genies: a single layer of skin runs from the waist to both collarbones") {
    for (u32 id = 12; id <= 14; ++id) {
        const auto actor = elemental(id);
        CAPTURE(id);
        for (float y : {-64.3f, -27.6f, 35.2f, 68.7f}) {
            CAPTURE(y);
            for (float z = 523.7f; z < 748; z += 11) {
                CAPTURE(z);
                REQUIRE(chestCrossings(actor, y, z) == 1);
            }
        }
    }
}

TEST_CASE("Genies: the deltoids stay joined to the chest through a strike and a cast") {
    const auto actor = elemental(12);
    for (const auto pose : {Pose::Standing, Pose::MeleeAttack, Pose::RangedAttack}) {
        CAPTURE(static_cast<int>(pose));
        auto bones = animate(actor.rig, pose, .5, 1);
        const auto local = glm::inverse(bones[Spine]);
        for (auto& bone : bones)
            bone = local * bone;
        for (float y : {-145.7f, -123.4f, -105.6f, 105.6f, 123.4f, 145.7f}) {
            CAPTURE(y);
            for (float z : {687.3f, 708.6f, 731.9f}) {
                CAPTURE(z);
                REQUIRE(chestCrossings(actor, y, z, &bones) == 1);
            }
        }
    }
}

TEST_CASE("Genies: the chest and deltoids sample the same skin along both front seams") {
    for (u32 id = 12; id <= 14; ++id) {
        CAPTURE(id);
        const auto actor = elemental(id);
        const auto& mesh = actor.surface;
        std::map<std::array<float, 3>, std::size_t> seen;
        std::array<int, 2> joined{};
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            const auto p = mesh.positions[i] / actor.rig.height;
            if (b.first != Spine || b.metalness > 0 || p.x <= 0 || std::abs(p.y) < .06f || p.z < .64f ||
                p.z > .76f)
                continue;
            const auto [it, inserted] = seen.emplace(std::array{p.x, p.y, p.z}, i);
            if (inserted)
                continue;
            const auto k = it->second;
            CAPTURE(i);
            REQUIRE(mesh.uvs[i] == mesh.uvs[k]);
            CHECK(mesh.normals[i] == mesh.normals[k]);
            CHECK(b.second == actor.skin[k].second);
            CHECK(b.blend == actor.skin[k].blend);
            ++joined[p.y > 0];
        }
        // Include the collarbone and the crease above the armpit on each side.
        for (int count : joined)
            CHECK(count >= 24);
    }
}

TEST_CASE("Genies: a cast opens three finger groups independently of the wrists") {
    const auto actor = elemental(12);
    const auto& rig = actor.rig;
    const auto rest = animate(rig, Pose::Standing, .5, 1);
    const auto casting = animate(rig, Pose::RangedAttack, .5, 1);
    for (const Joint wrist : {LeftHand, RightHand}) {
        CAPTURE(static_cast<int>(wrist));
        std::array<bool, JointCount> opening{};
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            if (b.first != wrist || b.second == wrist || b.blend < .99f)
                continue;
            const Vec4 tip(actor.surface.positions[i], 1);
            const auto relativeHeight = [&](const BonePalette& pose) {
                const auto point = glm::inverse(pose[wrist]) * (pose[b.second] * tip);
                return (point.z - tip.z) / rig.height;
            };
            if (relativeHeight(casting) > relativeHeight(rest) + .007f)
                opening[b.second] = true;
        }
        CHECK(std::ranges::count(opening, true) >= 3);
    }
}

TEST_CASE("Genies: the smoke stays attached beneath the sash during a turn") {
    for (u32 id = 12; id <= 14; ++id) {
        const auto actor = elemental(id);
        const auto& rig = actor.rig;
        CAPTURE(id);
        REQUIRE(actor.skin.size() < 65536);
        for (const auto pose : {Pose::Standing, Pose::Walking, Pose::MeleeAttack, Pose::Hit}) {
            const auto bones = animate(rig, pose, .48, 1);
            const auto local = glm::inverse(bones[Pelvis]);
            float top = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                if (b.first != Tip)
                    continue;
                const Vec4 p(actor.surface.positions[i], 1);
                const auto q = local * glm::mix(bones[b.first] * p, bones[b.second] * p, b.blend);
                top = std::max(top, q.z / rig.height);
            }
            CHECK(top > .405f);
            CHECK(top < .463f);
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
