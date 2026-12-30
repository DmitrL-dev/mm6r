#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

Actor tailored(Body body, u32 variant) {
    SpriteViews views;
    views.front() = core::Image(40, 120);
    std::ranges::fill(views.front().pixels(), core::Rgba8{164, 121, 73, 255});
    return bindActor(views, body, variant);
}

TEST_CASE("Actor: sleeve heads stay within adult shoulder proportions across cuts") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, 1u, 2u, 3u, 11u, 17u}) {
            CAPTURE(id);
            CAPTURE(static_cast<int>(body));
            const auto actor = tailored(body, id);
            float reach = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto bone = actor.skin[i].first;
                if (bone != LeftArm && bone != RightArm)
                    continue;
                const auto p = actor.surface.positions[i] / actor.rig.height;
                if (p.z > 0.73f)
                    reach = std::max(reach, std::abs(p.y));
            }
            CHECK(reach > 0.115f);
            CHECK(reach < (body == Body::Skirt ? 0.139f : 0.15f));
        }
    }
}

TEST_CASE("Actor: the same complexion and jaw setting allow different hair colours and silhouettes") {
    // Both even variants use the first complexion and the same jaw width.
    const auto dark = tailored(Body::Skirt, 0);
    const auto light = tailored(Body::Skirt, 52);
    const auto outline = [](const Actor& actor) {
        // Follow both sides of the cut from the jaw to the ears.
        std::array<std::array<float, 4>, 2> width{};
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto uv = actor.surface.uvs[i] * 512.f;
            if (actor.skin[i].first != Head || uv.x < 42 || uv.y < 64 || uv.y >= 160)
                continue;
            const auto p = actor.surface.positions[i] * (1000.f / actor.rig.height);
            if (p.z >= 864 && p.z < 896) {
                auto& edge = width[p.y > 0][static_cast<unsigned>(p.z - 864) / 8];
                edge = std::max(edge, std::abs(p.y));
            }
        }
        return width;
    };
    for (const auto& side : outline(dark)) {
        CHECK(std::ranges::min(side) > 44);
        CHECK(side.front() < side.back());
        for (std::size_t i = 1; i < side.size(); ++i)
            CHECK(std::abs(side[i] - side[i - 1]) < 7);
    }
    for (const auto& side : outline(light))
        CHECK(std::ranges::max(side) < 47);
    CHECK(light.surface.picture.at(122, 108).r > dark.surface.picture.at(122, 108).r + 30);
}

TEST_CASE("Actor: the hand flexes through the cuff and extends a palm and fingers below the wrist") {
    for (auto body : {Body::Human, Body::Skirt}) {
        const auto actor = tailored(body, 1);
        for (auto hand : {LeftHand, RightHand}) {
            const auto elbow = hand == LeftHand ? LeftElbow : RightElbow;
            const auto wrist = actor.rig.pivots[hand] / actor.rig.height;
            float length = 0, upper = -1, lower = 1;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                const auto p = actor.surface.positions[i] / actor.rig.height;
                if (b.first == hand)
                    length = std::max(length, wrist.z - p.z);
                if (b.first == elbow && b.second == hand && b.blend > 0 && b.blend < 1) {
                    upper = std::max(upper, p.z);
                    lower = std::min(lower, p.z);
                }
            }
            CHECK(length > 0.093f);
            CHECK(length < 0.12f);
            CHECK(upper > wrist.z);
            CHECK(lower < wrist.z);
        }
    }
}

TEST_CASE("Actor: each hand has five separate nail beds on the fingertips") {
    const auto actor = tailored(Body::Skirt, 3);
    const auto& mesh = actor.surface;
    std::vector<std::size_t> group(actor.skin.size());
    std::iota(group.begin(), group.end(), 0);
    const auto root = [&](std::size_t p) {
        while (p != group[p])
            p = group[p];
        return p;
    };
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto a = root(mesh.indices[i]);
        group[root(mesh.indices[i + 1])] = a;
        group[root(mesh.indices[i + 2])] = a;
    }
    for (auto hand : {LeftHand, RightHand}) {
        int nails = 0;
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            if (b.first != hand || b.roughness >= 0.5f || b.metalness > 0 || root(i) != i)
                continue;
            ++nails;
            CHECK(mesh.positions[i].z < actor.rig.pivots[hand].z - 0.04f * actor.rig.height);
            CHECK(glm::dot(mesh.normals[i], mesh.normals[i]) == doctest::Approx(1));
        }
        CHECK(nails == 5);
    }
}

TEST_CASE("Actor: fingers curl in place without changing the open hand or its nail order") {
    for (auto body : {Body::Human, Body::Skirt}) {
        const auto actor = tailored(body, body == Body::Human ? 0 : 1);
        const auto& rig = actor.rig;
        for (bool left : {true, false}) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(left);
            const auto hand = left ? LeftHand : RightHand;
            const auto span = actor.fingers[left ? 0 : 1];
            constexpr u32 skinCount = 13 * 17, digitCount = skinCount + 7 * 6;
            REQUIRE(span.count == 5 * digitCount);
            REQUIRE(span.first + span.count <= actor.skin.size());
            const auto open = curlFingers(rig, left, 0);
            REQUIRE(open.positions.size() == span.count);
            REQUIRE(open.normals.size() == span.count);
            CHECK(std::equal(open.positions.begin(), open.positions.end(),
                             actor.surface.positions.begin() + span.first));
            CHECK(std::equal(open.normals.begin(), open.normals.end(),
                             actor.surface.normals.begin() + span.first));
            CHECK(curlFingers(rig, left, -1).positions == open.positions);
            for (u32 i = 0; i < span.count; ++i) {
                const auto& b = actor.skin[span.first + i];
                if (b.first != hand || b.second != hand)
                    FAIL("Finger span includes a different joint");
                if ((b.roughness < .5f) != (i % digitCount >= skinCount))
                    FAIL("Nail does not follow its digit at vertex " << i);
            }

            auto previous = open;
            for (int frame = 1; frame <= 16; ++frame) {
                CAPTURE(frame);
                const auto next = curlFingers(rig, left, frame / 16.f);
                REQUIRE(next.positions.size() == span.count);
                REQUIRE(next.normals.size() == span.count);
                for (u32 i = 0; i < span.count; ++i) {
                    if (!(glm::distance(next.positions[i], previous.positions[i]) < .012f * rig.height))
                        FAIL("Finger moved discontinuously at vertex " << i);
                    if (!(std::abs(glm::length(next.normals[i]) - 1) < .001f))
                        FAIL("Invalid finger normal at vertex " << i);
                }
                previous = next;
            }
            CHECK(curlFingers(rig, left, 2).positions == previous.positions);
            const auto tip = [&](const FingerPose& pose, u32 finger) {
                return (pose.positions[finger * digitCount] - rig.pivots[hand]) / rig.height;
            };
            for (u32 i = 0; i < 4; ++i) {
                CHECK(tip(previous, i).z > tip(open, i).z + .035f);
                CHECK(tip(previous, i).z < -.024f);
            }
            // The thumb crosses towards the middle finger, outside the curled index.
            CHECK(tip(previous, 4).x < tip(open, 4).x - .013f);
            CHECK((left ? 1.f : -1.f) * (tip(previous, 4).y - tip(previous, 3).y) < -.007f);
        }
    }
}

TEST_CASE("Actor: posed fingers leave weapon grips alone") {
    SpriteViews views;
    views.front() = core::Image(40, 120);
    std::ranges::fill(views.front().pixels(), core::Rgba8{164, 121, 73, 255});
    const auto actor = bindActor(views, Body::Human, 1, nullptr, {Outfit::Archer, 0});
    for (bool left : {true, false}) {
        CHECK(actor.fingers[left ? 0 : 1].count == 0);
        CHECK(curlFingers(actor.rig, left, 1).positions.empty());
    }
}

TEST_CASE("Actor: each palm and finger samples skin across its width and along its length") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, 3u}) {
            CAPTURE(id);
            CAPTURE(static_cast<int>(body));
            const auto actor = tailored(body, id);
            const auto& mesh = actor.surface;
            for (auto hand : {LeftHand, RightHand}) {
                const auto elbow = hand == LeftHand ? LeftElbow : RightElbow;
                for (bool palm : {true, false}) {
                    CAPTURE(static_cast<int>(hand));
                    CAPTURE(palm);
                    float xMin = 512, xMax = 0, yMin = 512, yMax = 0, cool = 10, warm = 0;
                    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                        const auto& b = actor.skin[i];
                        if (b.first != (palm ? elbow : hand) || b.second != hand || b.roughness < .5f)
                            continue;
                        const auto uv = mesh.uvs[i] * 512.f;
                        xMin = std::min(xMin, uv.x);
                        xMax = std::max(xMax, uv.x);
                        yMin = std::min(yMin, uv.y);
                        yMax = std::max(yMax, uv.y);
                        const auto c = mesh.picture.at(static_cast<u32>(uv.x), static_cast<u32>(uv.y));
                        const float red = c.r / std::max(1.f, static_cast<float>(c.g));
                        cool = std::min(cool, red);
                        warm = std::max(warm, red);
                    }
                    CHECK(xMax - xMin >= (palm ? 20 : 8));
                    CHECK(yMax - yMin >= 48);
                    CHECK(warm - cool > .06f);
                    if (palm) {
                        CHECK(xMin > 24); // neck
                        CHECK(xMax < 54); // nails
                    }
                }
            }
        }
    }
}
} // namespace
