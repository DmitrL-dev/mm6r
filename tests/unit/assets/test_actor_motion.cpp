#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

Actor resident(bool skirt) {
    SpriteViews views;
    views[0] = core::Image(40, 120);
    views[2] = core::Image(24, 120);
    for (u32 y = 0; y < 120; ++y) {
        const u32 inset = skirt && y < 80 ? 8 : 0;
        for (u32 x = inset; x < 40 - inset; ++x) {
            if (skirt || x != 20 || y < 85)
                views[0].at(x, y) = {166, 102, 74, 255};
        }
    }
    return bindActor(views, skirt ? Body::Skirt : Body::Human);
}

Vec3 skinned(const Actor& actor, const BonePalette& bones, std::size_t i) {
    const auto b = actor.skin[i];
    const Vec4 p(actor.surface.positions[i], 1);
    return Vec3((bones[b.first] * p) * (1 - b.blend) + (bones[b.second] * p) * b.blend) / actor.rig.height;
}

TEST_CASE("Actor: a walking resident always has a sole on the floor and lifts each shoe in turn") {
    for (bool skirt : {false, true}) {
        CAPTURE(skirt);
        const auto actor = resident(skirt);
        REQUIRE(actor.rig.body == (skirt ? Body::Skirt : Body::Human));
        float highestLeft = 0, highestRight = 0, error = 0;
        for (int frame = 0; frame < 64; ++frame) {
            const auto bones = animate(actor.rig, data::MonsterPose::Walking, frame / 64.0, 1);
            float left = 1, right = 1;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                if (actor.surface.positions[i].z != 0)
                    continue;
                auto& floor = actor.surface.positions[i].y > 0 ? left : right;
                floor = std::min(floor, skinned(actor, bones, i).z);
            }
            error = std::max(error, std::abs(std::min(left, right)));
            highestLeft = std::max(highestLeft, left);
            highestRight = std::max(highestRight, right);
        }
        CHECK(error < 0.001f);
        CHECK(highestLeft > 0.02f);
        CHECK(highestRight > 0.02f);
    }
}

TEST_CASE("Actor: a planted foot holds its world position at different walking speeds and scales") {
    for (bool skirt : {false, true}) {
        const auto actor = resident(skirt);
        const auto& rig = actor.rig;
        for (const float scale : {0.55f, 1.15f}) {
            for (const float speed : {52.0f, 104.0f}) {
                CAPTURE(skirt);
                CAPTURE(scale);
                CAPTURE(speed);
                const float period = rig.strideLength() * scale / speed;
                // The left sole is flat from 35% to 68% of the gait cycle.
                const auto contact = [&](float phase) {
                    const double t = phase * period;
                    const auto bones = animate(rig, data::MonsterPose::Walking, t, period);
                    const auto p = bones[LeftFoot] * Vec4(0, rig.pivots[LeftFoot].y, 0, 1);
                    return p.x * scale + speed * t;
                };
                CHECK(std::abs(contact(0.37f) - contact(0.67f)) < 0.001);
            }
        }
    }
}

TEST_CASE("Actor: a falling resident stays on the floor from heel contact to rest") {
    using Pose = data::MonsterPose;
    for (bool skirt : {false, true}) {
        CAPTURE(skirt);
        const auto actor = resident(skirt);
        float lowest = 1, highest = -1;
        for (int tick = 0; tick <= 80; ++tick) {
            const auto bones = animate(actor.rig, Pose::Dying, tick / 128.0, 0.625f);
            float floor = 1;
            for (std::size_t i = 0; i < actor.skin.size(); ++i)
                floor = std::min(floor, skinned(actor, bones, i).z);
            lowest = std::min(lowest, floor);
            highest = std::max(highest, floor);
        }
        CHECK(lowest > -0.001f);
        CHECK(highest < 0.005f);
        const auto dead = animate(actor.rig, Pose::Dead, 0, 0);
        CHECK(animate(actor.rig, Pose::Dying, 1, 0.625f) == dead);
        const auto hip = dead[Pelvis] * Vec4(actor.rig.pivots[Pelvis], 1);
        CHECK(hip.z < 0.12f * actor.rig.height);
    }
}

// Intersect a line through a leg vertex along the facing axis with the draped
// triangles. Above the hem there must be cloth both in front of and behind it.
bool covered(Vec3 p, const std::vector<Vec3>& cloth) {
    bool front = false, back = false;
    const auto cross = [](Vec3 a, Vec3 b) { return a.y * b.z - a.z * b.y; };
    for (std::size_t i = 0; i < cloth.size(); i += 3) {
        const Vec3 a = cloth[i], ab = cloth[i + 1] - a, ac = cloth[i + 2] - a;
        const float det = cross(ab, ac);
        if (std::abs(det) < 1e-9f)
            continue;
        const float u = cross(p - a, ac) / det, v = cross(ab, p - a) / det;
        if (u < 0 || v < 0 || u + v > 1)
            continue;
        const float x = a.x + u * ab.x + v * ac.x;
        front |= x > p.x;
        back |= x < p.x;
        if (front && back)
            return true;
    }
    return false;
}

TEST_CASE("Actor: walking boots stay inside the long skirt and thighs inside the short coat") {
    for (bool skirt : {false, true}) {
        CAPTURE(skirt);
        const auto actor = resident(skirt);
        const float hem = skirt ? 0.155f : 0.43f;
        std::vector<Vec3> cloth;
        for (int frame = 0; frame < 32; ++frame) {
            CAPTURE(frame);
            const auto bones = animate(actor.rig, data::MonsterPose::Walking, frame / 32.0, 1);
            const float height = bones[Pelvis][3].z / actor.rig.height;
            cloth.clear();
            for (const auto i : actor.surface.indices) {
                if (actor.skin[i].second == LeftWing || actor.skin[i].second == RightWing)
                    cloth.push_back(skinned(actor, bones, i));
            }
            REQUIRE(cloth.size() % 3 == 0);
            int samples = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto joint = actor.skin[i].first;
                if (joint < LeftHip || joint > RightFoot)
                    continue;
                const auto p = skinned(actor, bones, i);
                if (p.z < hem + height)
                    continue;
                REQUIRE(covered(p, cloth));
                ++samples;
            }
            REQUIRE(samples > 0);
        }
    }
}
} // namespace
