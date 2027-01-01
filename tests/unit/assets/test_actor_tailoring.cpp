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

Actor tailored(Body body, u32 variant, Outfit style = Outfit::Resident) {
    SpriteViews views;
    views.front() = core::Image(40, 120);
    std::ranges::fill(views.front().pixels(), core::Rgba8{164, 121, 73, 255});
    return bindActor(views, body, variant, nullptr, {style, 0});
}

TEST_CASE("Actor: sleeve heads stay within adult shoulder proportions across cuts") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, 1u, 2u, 3u, 11u, 17u}) {
            CAPTURE(id);
            CAPTURE(static_cast<int>(body));
            const auto actor = tailored(body, id);
            float reach = 0;
            std::array<float, 2> inner{}, outer{};
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto bone = actor.skin[i].first;
                if (bone != LeftArm && bone != RightArm)
                    continue;
                const auto p = actor.surface.positions[i] / actor.rig.height;
                if (p.z > 0.73f)
                    reach = std::max(reach, std::abs(p.y));
                if (actor.skin[i].second != Spine)
                    continue;
                const auto side = bone == LeftArm ? 0u : 1u;
                if (std::abs(p.y) <= .079f)
                    inner[side] = std::max(inner[side], p.z);
                if (std::abs(p.y) >= .106f)
                    outer[side] = std::max(outer[side], p.z);
            }
            CHECK(reach > 0.115f);
            CHECK(reach < (body == Body::Skirt ? 0.139f : 0.15f));
            for (auto side : {0u, 1u}) {
                CHECK(outer[side] > .76f);
                CHECK(inner[side] > .802f);
                CHECK(inner[side] - outer[side] > (body == Body::Skirt ? .020f : .011f));
            }
        }
    }
}

TEST_CASE("Actor: the neck narrows above the collar and turns with the underside of the jaw") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, 1u, 2u, 3u, 11u, 17u}) {
            CAPTURE(id);
            CAPTURE(static_cast<int>(body));
            const auto actor = tailored(body, id);
            float root = 0, throat = 0, jaw = 0, follow = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                if (b.first != Spine || b.second != Head || b.material != ActorMaterial::Skin)
                    continue;
                const auto p = actor.surface.positions[i] / actor.rig.height;
                if (std::abs(p.z - .818f) < .002f)
                    root = std::max(root, std::abs(p.y));
                if (std::abs(p.z - .837f) < .002f)
                    throat = std::max(throat, std::abs(p.y));
                if (std::abs(p.z - .848f) < .002f) {
                    jaw = std::max(jaw, std::abs(p.y));
                    if (p.x > .025f && std::abs(p.y) < .001f)
                        follow = b.blend;
                }
            }
            CHECK(throat > .025f);
            CHECK(throat < (body == Body::Skirt ? .029f : .0325f));
            CHECK(root > throat + .008f);
            CHECK(jaw > throat + .0015f);
            CHECK(follow > .7f);
        }
    }
}

TEST_CASE("Actor: the rim of a collar stands clear of the neck at the sides and the back") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, 1u, 2u, 3u, 11u, 17u}) {
            CAPTURE(id);
            CAPTURE(static_cast<int>(body));
            const auto actor = tailored(body, id);
            const auto& skin = actor.skin;
            const auto at = [&](std::size_t i) { return actor.surface.positions[i] / actor.rig.height; };
            // The highest point of the cloth in each sector around the neck.
            std::array<std::size_t, 24> rim{};
            rim.fill(skin.size());
            std::vector<std::size_t> neck;
            for (std::size_t i = 0; i < skin.size(); ++i) {
                if (skin[i].first != Spine || skin[i].second != Head)
                    continue;
                if (skin[i].material == ActorMaterial::Skin)
                    neck.push_back(i);
                const auto p = at(i);
                if (skin[i].material != ActorMaterial::Default || p.z < .836f)
                    continue;
                const float turn = .5f + std::atan2(p.y, p.x) / 6.2832f;
                auto& top = rim[std::min(rim.size() - 1, static_cast<std::size_t>(turn * 24))];
                if (top == skin.size() || at(top).z < p.z)
                    top = i;
            }
            int found = 0;
            for (const auto i : rim) {
                if (i == skin.size())
                    continue;
                ++found;
                const auto p = at(i);
                const Vec2 out = glm::normalize(Vec2(p));
                float nearest = 100, clearance = 0;
                for (const auto j : neck) {
                    const auto q = at(j);
                    const float aside = glm::distance(out, glm::normalize(Vec2(q))) / .14f;
                    const float above = (q.z - p.z) / .004f;
                    if (const float off = aside * aside + above * above; off < nearest) {
                        nearest = off;
                        clearance = glm::length(Vec2(p)) - glm::length(Vec2(q));
                    }
                }
                CHECK(nearest < 1);
                CHECK(clearance > .0015f);
            }
            CHECK(found >= 8);
        }
    }
}

TEST_CASE("Actor: the gorget folds back to the throat across the top of the metal") {
    for (auto body : {Body::Human, Body::Skirt}) {
        const auto actor = tailored(body, 1, Outfit::Knight);
        float throat = 0, inside = 1, outside = 0;
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto b = actor.skin[i];
            if (b.first != Spine || b.second != Head)
                continue;
            const auto p = actor.surface.positions[i] / actor.rig.height;
            if (std::abs(p.y) > .0001f || p.x < 0 || std::abs(p.z - .822f) > .001f)
                continue;
            if (b.material == ActorMaterial::Skin)
                throat = p.x;
            else {
                inside = std::min(inside, p.x);
                outside = std::max(outside, p.x);
            }
        }
        REQUIRE(throat > .025f);
        CHECK(inside < throat);
        CHECK(inside > throat - .002f);
        CHECK(outside > throat + .004f);
    }
}

TEST_CASE("Actor: the folded linen clears both bound edges of the bodice") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {2u, 17u}) {
            const auto actor = tailored(body, id);
            const auto& mesh = actor.surface;
            // Project along the front view. Compare the actual triangles
            // since the collar and binding have different row spacings.
            for (float y : {-.046f, .046f}) {
                for (float z : {.795f, .803f}) {
                    float linen = 0, vest = 0;
                    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
                        const auto k = mesh.indices[i];
                        const auto joint = actor.skin[k].first;
                        if (joint != Spine && joint != Pelvis)
                            continue;
                        const auto a = mesh.positions[k] / actor.rig.height;
                        if (std::abs(a.z - z) > .025f || std::abs(a.y - y) > .025f)
                            continue;
                        const auto b = mesh.positions[mesh.indices[i + 1]] / actor.rig.height - a;
                        const auto c = mesh.positions[mesh.indices[i + 2]] / actor.rig.height - a;
                        const float d = b.y * c.z - c.y * b.z;
                        if (std::abs(d) < 1.e-10f)
                            continue;
                        const float u = ((y - a.y) * c.z - (z - a.z) * c.y) / d;
                        const float v = ((z - a.z) * b.y - (y - a.y) * b.z) / d;
                        if (u < 0 || v < 0 || u + v > 1)
                            continue;
                        const float depth = a.x + u * b.x + v * c.x;
                        const auto uv = mesh.uvs[k] * 512.f;
                        if (uv.x > 128 && uv.x < 320 && uv.y < 64)
                            linen = std::max(linen, depth);
                        if ((uv.x > 320 && uv.x < 448 && uv.y < 64) || uv.y > 340)
                            vest = std::max(vest, depth);
                    }
                    CHECK(vest > .01f);
                    CHECK(linen > vest + .001f);
                }
            }
        }
    }
}

TEST_CASE("Actor: the upper belt edge turns into the shirt at the front and back") {
    for (auto body : {Body::Human, Body::Skirt}) {
        const auto actor = tailored(body, 7u, Outfit::Druid);
        for (float side : {-1.f, 1.f}) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(side);
            Vec3 rim(0);
            float outside = 0;
            std::vector<Vec3> shirt;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto& bind = actor.skin[i];
                if (bind.first != Pelvis || bind.second != Spine)
                    continue;
                const auto p = actor.surface.positions[i] / actor.rig.height;
                if (std::abs(p.y) > .0001f || side * p.x <= 0 || p.z < .52f || p.z > .60f)
                    continue;
                const auto uv = actor.surface.uvs[i] * 512.f;
                if (uv.x > 320 && uv.x < 448 && uv.y < 64) {
                    outside = std::max(outside, side * p.x);
                    if (p.z > rim.z)
                        rim = p;
                } else if (uv.y > 160 && uv.y < 290)
                    shirt.push_back(p);
            }
            // The belt and the shirt do not share rows. Interpolate the
            // shirt edge crossing the top of the leather on this meridian.
            Vec3 below(0), above(1);
            for (const auto& p : shirt) {
                if (p.z <= rim.z && p.z > below.z)
                    below = p;
                if (p.z > rim.z && p.z < above.z)
                    above = p;
            }
            REQUIRE(below.z > .52f);
            REQUIRE(above.z < .60f);
            const float f = (rim.z - below.z) / (above.z - below.z);
            const float depth = side * (below.x + f * (above.x - below.x));
            CHECK(depth > side * rim.x + .0005f);
            CHECK(outside > depth + .002f);
        }
    }
}

TEST_CASE("Actor: the courier strap crosses the shoulder and the buckle has two rails and a pin") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {3u, 11u}) {
            CAPTURE(id);
            CAPTURE(static_cast<int>(body));
            const auto actor = tailored(body, id);
            const float side = id == 3 ? 1.f : -1.f;
            bool shoulder = false, inner = false, outer = false, pin = false;
            float strap = 0, sleeve = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto b = actor.skin[i];
                if (b.second != Spine && b.second != Head)
                    continue;
                const auto p = actor.surface.positions[i] / actor.rig.height;
                const auto uv = actor.surface.uvs[i] * 512.f;
                const float across = side * p.y;
                if (b.first == (side > 0 ? LeftArm : RightArm) && b.second == Spine)
                    sleeve = std::max(sleeve, p.z);
                if (uv.x > 320 && uv.x < 448 && uv.y < 64 && p.z > .774f) {
                    shoulder |= p.x < -.015f && across > .050f;
                    if (across > .05f)
                        strap = std::max(strap, p.z);
                }
                if (b.metalness > .7f && p.x > .060f && std::abs(p.z - .687f) < .009f) {
                    inner |= across < 0;
                    outer |= across > .019f;
                    pin |= across > .005f && across < .014f;
                }
            }
            CHECK(shoulder);
            CHECK(strap > sleeve - .002f);
            CHECK(strap < sleeve + .006f);
            CHECK(inner);
            CHECK(outer);
            CHECK(pin);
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
            // Compare the distal skin rings with the actual palm and thumb.
            // The spacing between samples exceeds the remaining skin clearance.
            const auto elbow = left ? LeftElbow : RightElbow;
            for (u32 i = 0; i < 4; ++i) {
                CAPTURE(i);
                float palmGap = rig.height, thumbGap = rig.height;
                const auto* digit = previous.positions.data() + i * digitCount;
                for (std::size_t j = 0; j < actor.skin.size(); ++j) {
                    const auto& b = actor.skin[j];
                    if (b.first != elbow || b.second != hand || b.blend < 1)
                        continue;
                    for (u32 p = 0; p < 4 * 13; ++p)
                        palmGap = std::min(palmGap, glm::distance(digit[p], actor.surface.positions[j]));
                }
                CHECK(palmGap < .002f * rig.height);
                if (i < 2)
                    continue;
                const auto* thumb = previous.positions.data() + 4 * digitCount;
                for (u32 t = 0; t < 8 * 13; ++t)
                    for (u32 p = 0; p < skinCount; ++p)
                        thumbGap = std::min(thumbGap, glm::distance(thumb[t], digit[p]));
                CHECK(thumbGap < .0015f * rig.height);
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
                        CHECK(xMin > 24); // palm swatch
                        CHECK(xMax < 54); // nails
                    }
                }
            }
        }
    }
}
} // namespace
