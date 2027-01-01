#pragma once

#include <glm/ext/matrix_transform.hpp>

#include "actor_sculpt.h"

namespace mm6r::assets::mechanism {
using namespace sculpt;
using Pose = data::MonsterPose;
constexpr Vec3 kX(1, 0, 0), kY(0, 1, 0), kZ(0, 0, 1);

struct Side {
    float sign;
    Joint arm, elbow, hand, hip, knee, ankle, fin;
};

constexpr Side kSides[]{{1, LeftArm, LeftElbow, LeftHand, LeftHip, LeftKnee, LeftFoot, LeftWing},
                        {-1, RightArm, RightElbow, RightHand, RightHip, RightKnee, RightFoot, RightWing}};

template <class Paint>
core::Image atlas(Paint paint) {
    core::Image image(512, 512);
    const auto byte = [](float x) { return static_cast<u8>(std::clamp(x, 0.f, 255.f)); };
    const auto tile = [](int i) { return std::clamp(((i % 128 + .5f) / 128 - .034f) / .932f, 0.f, 1.f); };
    for (int j = 0; j < 512; ++j)
        for (int i = 0; i < 512; ++i) {
            Vec4 c = paint(i / 128 + 4 * (j / 128), tile(i), tile(j), noise(i, j) - .5f);
            image.at(i, j) = {byte(c.r), byte(c.g), byte(c.b), byte(c.a)};
        }
    return image;
}

struct Mesh : Sculpt {
    void pin(Joint j, Vec3 point) { actor.rig.pivots[j] = point * (actor.rig.height / 1000); }

    void ring(Joint j, int dye, Vec3 center, Vec3 a, Vec3 b, float radius, float gauge, int sides = 32,
              float depth = 1) {
        const Vec3 n = glm::cross(a, b);
        surface(j, dye, sides, 8, [&](float u, float v, int) {
            const Vec3 radial = std::cos(turn * u) * a + std::sin(turn * u) * b;
            return Vertex{center + (radius + gauge * std::cos(turn * v)) * radial +
                          (gauge * depth * std::sin(turn * v)) * n};
        });
    }

    void hose(Joint j, int dye, Vec3 from, Vec3 a, Vec3 b, Vec3 to, float width, Joint end = JointCount) {
        std::array<Vec4, 13> line;
        for (int i = 0; i <= 12; ++i) {
            const float v = i / 12.f, u = 1 - v;
            line[i] = {from * (u * u * u) + 3.f * u * v * (a * u + b * v) + to * (v * v * v), width};
        }
        path(j, dye, line, 8, 1, end);
    }
};

struct Motion {
    const Rig& rig;
    BonePalette bones;
    float time, phase, progress, fall, life, swing, wave, prepare, lunge, cast, hit, inspect;
    bool walking;
    Motion(const Rig& r, Pose pose, double seconds, float duration) : rig(r) {
        bones.fill(glm::mat4(1));
        const double elapsed = std::max(0., seconds);
        const double period = duration > 0 ? duration : 1.;
        phase = static_cast<float>(std::min(1., elapsed / period));
        progress = static_cast<float>(std::fmod(elapsed, period) / period);
        walking = pose == Pose::Walking;
        fall = pose == Pose::Dead ? 1 : pose == Pose::Dying ? ease(.05f, .97f, phase) : 0;
        life = 1 - fall;
        // Stop all clocks on the held pose. Slow the rotors before impact.
        time = fall == 1 ? 0 : static_cast<float>(std::fmod(elapsed, 3600.));
        swing = walking ? std::sin(turn * progress) : 0;
        wave = life * std::sin(3.1f * time + .52f * r.variant);
        const float action = ease(.01f, .29f, phase) * ease(.98f, .58f, phase);
        prepare = pose == Pose::MeleeAttack ? ease(0, .19f, phase) * ease(.4f, .23f, phase) : 0;
        lunge = pose == Pose::MeleeAttack ? ease(.23f, .47f, phase) * ease(.97f, .57f, phase) : 0;
        cast = pose == Pose::RangedAttack ? action : 0;
        hit = pose == Pose::Hit ? ease(0, .135f, phase) * ease(.83f, .19f, phase) : 0;
        inspect = pose == Pose::Fidget ? action : 0;
    }

    void move(Joint j, Joint parent, Vec3 angles = {}, Vec3 delta = {}, Vec3 scale = Vec3(1)) {
        auto m = glm::translate(bones[parent], rig.pivots[j] + delta * (rig.height / 1000));
        if (angles.z)
            m = glm::rotate(m, angles.z, kZ);
        if (angles.y)
            m = glm::rotate(m, angles.y, kY);
        if (angles.x)
            m = glm::rotate(m, angles.x, kX);
        if (scale != Vec3(1))
            m = glm::scale(m, scale);
        bones[j] = glm::translate(m, -rig.pivots[j]);
    }
};

// Obtain the exact support plane of the final articulated pose once, at bind time.
inline float clearance(const Actor& actor, const BonePalette& bones) {
    float low = actor.rig.height;
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const Vec4 p(actor.surface.positions[i], 1);
        const auto& b = actor.skin[i];
        low = std::min(low, glm::mix((bones[b.first] * p).z, (bones[b.second] * p).z, b.blend));
    }
    return -low;
}
} // namespace mm6r::assets::mechanism
