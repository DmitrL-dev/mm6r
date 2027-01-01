#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <vector>

namespace {
using namespace mm6r;
using namespace mm6r::assets;
Actor dressed(Outfit style, u32 rank) {
    SpriteViews views;
    views.front() = core::Image(40, 120);
    std::ranges::fill(views.front().pixels(), core::Rgba8{102, 85, 68, 255});
    return bindActor(views, style == Outfit::Druid ? Body::Skirt : Body::Human, 13, nullptr, {style, rank});
}

// Sample the front and side contours of a single standing mesh. Distinct
// uniforms should still read with a shared face, dye and animation.
std::array<int, 48> silhouette(const Actor& actor) {
    std::array<int, 48> widths{};
    for (auto vertex : actor.surface.positions) {
        const auto p = vertex / actor.rig.height;
        const auto n = std::clamp(static_cast<int>(p.z * 24), 0, 23);
        widths[2 * n] = std::max(widths[2 * n], static_cast<int>(std::abs(p.y) * 1000));
        widths[2 * n + 1] = std::max(widths[2 * n + 1], static_cast<int>(p.x * 1000));
    }
    return widths;
}

TEST_CASE("Costume: occupations have distinct silhouettes and ranks change the outfit") {
    std::set<std::array<int, 48>> shapes;
    for (auto style :
         {Outfit::Resident, Outfit::Archer, Outfit::Barbarian, Outfit::Cleric, Outfit::Druid, Outfit::Dwarf,
          Outfit::Chain, Outfit::Leather, Outfit::Guard, Outfit::Knight, Outfit::Merchant, Outfit::Monk,
          Outfit::Noble, Outfit::Sorcerer, Outfit::Thief, Outfit::Titan, Outfit::Worker}) {
        CAPTURE(static_cast<int>(style));
        const auto actor = dressed(style, 0);
        REQUIRE(actor.rig.height > 0);
        CHECK(shapes.insert(silhouette(actor)).second);
        if (style != Outfit::Resident) {
            const auto senior = dressed(style, 2);
            CHECK_FALSE(std::ranges::equal(actor.surface.positions, senior.surface.positions));
            CHECK_FALSE(std::ranges::equal(actor.surface.picture.pixels(), senior.surface.picture.pixels()));
        }
        const auto& mesh = actor.surface;
        REQUIRE(mesh.positions.size() == actor.skin.size());
        REQUIRE(mesh.positions.size() == mesh.normals.size());
        REQUIRE(mesh.positions.size() == mesh.uvs.size());
        REQUIRE(mesh.positions.size() < 65536);
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            const auto uv = mesh.uvs[i];
            if (!(glm::length(mesh.normals[i]) > 0.998f && glm::length(mesh.normals[i]) < 1.002f &&
                  uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1 && b.first < JointCount &&
                  b.second < JointCount && b.blend >= 0 && b.blend <= 1))
                FAIL("Invalid costume vertex " << i);
        }
    }
}

TEST_CASE("Costume: court doublets keep the speaker's face and both hands free") {
    SpriteViews views;
    views.front() = core::Image(40, 120);
    std::ranges::fill(views.front().pixels(), core::Rgba8{102, 85, 68, 255});
    const auto head = [](const Actor& actor) {
        std::vector<Vec3> vertices;
        for (std::size_t i = 0; i < actor.skin.size(); ++i)
            if (actor.skin[i].first == Head && actor.skin[i].metalness == 0)
                vertices.push_back(actor.surface.positions[i]);
        return vertices;
    };
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 face : {68475u, 788935u, 57566u}) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(face);
            const auto plain = bindActor(views, body, face);
            auto host = bindActor(views, body, face, nullptr, {Outfit::Noble, face % 3});
            REQUIRE(host.skin.size() < 65536);
            REQUIRE_FALSE(head(plain).empty());
            CHECK(head(plain) == head(host));
            CHECK(plain.rig.pivots == host.rig.pivots);
            for (bool left : {true, false}) {
                const auto closed = curlFingers(host.rig, left, 1);
                REQUIRE_FALSE(closed.positions.empty());
                CHECK(closed.positions.size() == host.fingers[left ? 0 : 1].count);
            }
            // The chain should still span both lapels at reception distance.
            reduceActor(host, ActorDetail::Middle);
            for (float side : {-1.f, 1.f}) {
                bool clasp = false;
                for (std::size_t i = 0; i < host.skin.size(); ++i) {
                    const auto p = host.surface.positions[i] / host.rig.height;
                    if (host.skin[i].metalness > .7f && p.x > 0 && side * p.y > .03f && p.z > .69f &&
                        p.z < .80f)
                        clasp = true;
                }
                CHECK(clasp);
            }
        }
    }
}

TEST_CASE("Costume: weapons move with the gripping hand throughout the attack") {
    for (auto style :
         {Outfit::Archer, Outfit::Barbarian, Outfit::Cleric, Outfit::Druid, Outfit::Dwarf, Outfit::Chain,
          Outfit::Leather, Outfit::Guard, Outfit::Knight, Outfit::Sorcerer, Outfit::Titan}) {
        CAPTURE(static_cast<int>(style));
        const auto actor = dressed(style, 1);
        const auto hand = style == Outfit::Archer ? LeftHand : RightHand;
        for (double phase : {0.0, 0.27, 0.51, 0.83, 1.0}) {
            CAPTURE(phase);
            const auto bones = animate(actor.rig,
                                       style == Outfit::Archer ? data::MonsterPose::RangedAttack
                                                               : data::MonsterPose::MeleeAttack,
                                       phase, 1);
            const auto wrist = actor.rig.pivots[hand];
            const auto moved = bones[hand] * Vec4(wrist, 1);
            float extent = 0, error = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                if (b.first != hand || b.second != hand)
                    continue;
                const auto p = actor.surface.positions[i];
                const float distance = glm::distance(p, wrist);
                extent = std::max(extent, distance);
                error = std::max(error, std::abs(distance - glm::distance(moved, bones[hand] * Vec4(p, 1))));
            }
            CHECK(extent > actor.rig.height * 0.22f);
            CHECK(error < actor.rig.height * 0.00001f);
        }
    }
}
} // namespace
