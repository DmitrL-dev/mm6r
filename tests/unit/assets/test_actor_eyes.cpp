#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/matrix.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
using namespace mm6r;
using namespace mm6r::assets;
using Pose = data::MonsterPose;

Actor resident(Body body, u32 face, Outfit style = Outfit::Resident, const ResidentArt* art = nullptr) {
    SpriteViews views;
    views[0] = core::Image(40, 120);
    std::ranges::fill(views[0].pixels(), core::Rgba8{172, 115, 69, 255});
    return bindActor(views, body, face, art, {style, 0});
}

struct HeadSample {
    float depth, roughness;
};

// Cast a ray towards the head, in its local coordinates. Test the nearest
// triangle, since the cornea and the two lids overlap in projection.
HeadSample headAt(const Actor& actor, const BonePalette& bones, float y, float z, bool skipHair = false) {
    const auto& m = actor.surface;
    const auto toHead = glm::inverse(bones[Head]);
    const auto vertex = [&](u32 i) {
        const auto b = actor.skin[i];
        const Vec4 p(m.positions[i], 1);
        if (b.first == Head && b.second == Head)
            return Vec3(p) * (1000 / actor.rig.height);
        const auto world = bones[b.first] * p * (1 - b.blend) + bones[b.second] * p * b.blend;
        return Vec3(toHead * world) * (1000 / actor.rig.height);
    };
    float nearest = 0, material = 1;
    for (std::size_t i = 0; i < m.indices.size(); i += 3) {
        const auto ia = m.indices[i], ib = m.indices[i + 1], ic = m.indices[i + 2];
        if (skipHair && m.uvs[ia].y * 512 < 160)
            continue;
        const Vec3 a = vertex(ia), b = vertex(ib) - a, c = vertex(ic) - a;
        const float det = b.y * c.z - c.y * b.z;
        if (std::abs(det) < 0.00001f)
            continue;
        const float u = ((y - a.y) * c.z - (z - a.z) * c.y) / det;
        const float v = (b.y * (z - a.z) - b.z * (y - a.y)) / det;
        if (u < 0 || v < 0 || u + v > 1)
            continue;
        const float x = a.x + u * b.x + v * c.x;
        if (x > nearest) {
            nearest = x;
            material = actor.skin[ia].roughness * (1 - u - v) + actor.skin[ib].roughness * u +
                       actor.skin[ic].roughness * v;
        }
    }
    REQUIRE(nearest > 35);
    return {nearest, material};
}

float roughnessAt(const Actor& actor, const BonePalette& bones, float y, float z) {
    return headAt(actor, bones, y, z).roughness;
}

TEST_CASE("Resident: the moving lids cover both corneas on impact and after a fall") {
    for (const auto body : {Body::Human, Body::Skirt}) {
        for (u32 face : {0u, kFaceCount - 1}) {
            CAPTURE(face);
            const auto actor = resident(body, face);
            const auto& rig = actor.rig;
            const auto rest = animate(rig, Pose::Standing, 0, 1);
            const auto hit = animate(rig, Pose::Hit, 0.21, 1);
            const auto dead = animate(rig, Pose::Dead, 0, 0);
            CHECK(dead == animate(rig, Pose::Dying, 1, 1));
            CHECK(dead == animate(rig, Pose::Dead, 100, 1));
            for (float y : {-18.0f, 18.0f}) {
                CAPTURE(y);
                // Even the narrowest resting lids expose the pupil and
                // some iris on either side of its horizontal midline.
                for (float z : {908.25f, 910.f, 911.75f})
                    CHECK(roughnessAt(actor, rest, y, z) < .4f);
                CHECK(roughnessAt(actor, hit, y, 910) > 0.45f);
                for (const float offset : {-3.0f, 0.0f, 3.0f}) {
                    for (const float z : {908.5f, 910.0f, 911.5f})
                        CHECK(roughnessAt(actor, dead, y + offset, z) > 0.45f);
                }
            }
        }
    }
}

TEST_CASE("Resident: each painted lip seam follows the split between the two jaws") {
    // Mark only the centre of each source lip seam. The eight heights
    // are measured in the original 887-pixel, two-row face atlas.
    constexpr std::array<u32, 8> seam{360, 360, 363, 356, 789, 786, 782, 777};
    ResidentArt art;
    art.faces = core::Image(16, 887);
    std::ranges::fill(art.faces.pixels(), core::Rgba8{255, 255, 255, 255});
    for (u32 tile = 0; tile < seam.size(); ++tile) {
        for (u32 y = seam[tile] - 2; y <= seam[tile] + 2; ++y)
            for (u32 x = 0; x < 4; ++x)
                art.faces.at(4 * (tile % 4) + x, y) = {0, 0, 0, 255};
    }
    for (auto body : {Body::Skirt, Body::Human}) {
        for (u32 id : {0u, 1u, 3u, 4u}) {
            CAPTURE(id);
            const auto actor = resident(body, id, Outfit::Resident, &art);
            const auto& mesh = actor.surface;
            bool found = false;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto p = mesh.positions[i] * (1000 / actor.rig.height);
                if (actor.skin[i].first != Neck || std::abs(p.y) > .05f || std::abs(p.z - 874) > .2f)
                    continue;
                const auto uv = mesh.uvs[i] * 512.f;
                if (uv.y >= 452)
                    continue; // Inside of the mouth.
                CHECK(mesh.picture.at(static_cast<u32>(uv.x), static_cast<u32>(uv.y)).r < 32);
                found = true;
            }
            CHECK(found);
        }
    }
}

TEST_CASE("Resident: small changes in gaze move both irises together and leave the head rigid") {
    const auto actor = resident(Body::Human, 73);
    const auto& rig = actor.rig;
    const auto& m = actor.surface;
    std::array<std::size_t, 2> iris{};
    std::array<float, 2> nearest{100, 100};
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const auto b = actor.skin[i];
        const auto p = m.positions[i] * (1000 / rig.height);
        if ((b.first == Tip || b.second == Tip) &&
            (p.x <= 35 || std::abs(p.z - 910) >= 10 || std::abs(p.y) >= 32))
            FAIL("Eye joint bound outside socket at vertex " << i);
        if (b.roughness >= 0.4f)
            continue;
        const int side = p.y > 0;
        // Find the centres of the two corneal patches, independent of the
        // spacing of the sockets on this skull.
        const auto uv = m.uvs[i] * 512.f;
        const auto distance = std::hypot(std::abs(uv.x - 338) - 87, uv.y - 482);
        if (distance < nearest[side]) {
            nearest[side] = distance;
            iris[side] = i;
        }
    }
    REQUIRE(*std::ranges::max_element(nearest) < 3);
    // At rest the central normals point forward, with only a little
    // convergence. A pair splayed towards the temples catches a window
    // across one pupil and leaves the other eye dark.
    for (const auto i : iris) {
        CHECK(m.normals[i].x > .97f);
        CHECK(std::abs(m.normals[i].y) < .06f);
    }
    float movement = 0;
    for (int frame = 0; frame < 240; ++frame) {
        const auto bones = animate(rig, Pose::Standing, frame / 30.0, 1);
        const auto at = glm::inverse(bones[Head]) * bones[Tip];
        const auto displacement = [&](std::size_t i) {
            const auto b = actor.skin[i];
            const Vec4 p(m.positions[i], 1);
            const float weight = b.first == Tip ? 1 - b.blend : 0;
            return (at * p - p) * (weight * 1000 / rig.height);
        };
        const auto left = displacement(iris[0]), right = displacement(iris[1]);
        REQUIRE(std::abs(left.y - right.y) < 0.03f);
        movement = std::max(movement, std::abs(left.y));
    }
    CHECK(movement > 0.15f);
    CHECK(movement < 1.0f);
}

TEST_CASE("Resident: a helmet clears the hair, including a long style and a bun") {
    for (const u32 variant : {0u, 1u}) {
        const auto actor = resident(Body::Skirt, variant, Outfit::Guard);
        const auto& m = actor.surface;
        std::size_t hair = 0;
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto uv = m.uvs[i] * 512.0f;
            if (actor.skin[i].first != Head || uv.x < 42 || uv.y < 64 || uv.y >= 160)
                continue;
            ++hair;
            const auto p = m.positions[i] / actor.rig.height;
            if (p.x < -0.057f || p.x > 0.050f || std::abs(p.y) > 0.052f || p.z >= 0.988f)
                FAIL("Hair extends beyond the inner helmet at vertex " << i);
        }
        CHECK(hair > 0);
    }
}

TEST_CASE("Resident: the front hairline starts just beneath the actual forehead") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 variant : {0u, 52u, kFaceCount - 1}) {
            CAPTURE(variant);
            const auto actor = resident(body, variant);
            const auto pose = animate(actor.rig, Pose::Standing, 0, 1);
            const auto& mesh = actor.surface;
            int roots = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto uv = mesh.uvs[i] * 512.f;
                // First ring, straight ahead and 30 degrees to either side.
                if (actor.skin[i].first != Head || std::abs(uv.y - 68) > .01f)
                    continue;
                const float across = std::abs(uv.x - 273.5f);
                if (across > .01f && std::abs(across - 37.75f) > .01f)
                    continue;
                const auto p = mesh.positions[i] * (1000 / actor.rig.height);
                const float under = headAt(actor, pose, p.y, p.z, true).depth - p.x;
                CHECK(under > .45f);
                CHECK(under < 1.8f);
                ++roots;
            }
            CHECK(roots == 3);
        }
    }
}

TEST_CASE("Resident: fringes vary in length without falling across the eyes") {
    for (auto body : {Body::Human, Body::Skirt}) {
        float low = 1, high = 0;
        for (u32 variant = 0; variant < 12; ++variant) {
            const auto actor = resident(body, variant);
            const auto& mesh = actor.surface;
            float edge = 1;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto uv = mesh.uvs[i] * 512.f;
                const auto p = mesh.positions[i] / actor.rig.height;
                if (actor.skin[i].first == Head && uv.x > 42 && uv.y >= 64 && uv.y < 160 && p.x > .031f &&
                    std::abs(p.y) < .024f)
                    edge = std::min(edge, p.z);
            }
            CHECK(edge > .924f);
            CHECK(edge < .962f);
            low = std::min(low, edge);
            high = std::max(high, edge);
        }
        CHECK(high - low > .009f);
    }
}

TEST_CASE("Resident: spontaneous blinks are brief, continuous and independent of the gait cycle") {
    const auto rig = resident(Body::Skirt, 42).rig;
    for (const auto pose : {Pose::Standing, Pose::Walking}) {
        const Vec4 p(0.051f * rig.height, 0.018f * rig.height, 0.913f * rig.height, 1);
        int closures = 0, closedFrames = 0;
        float previous = 0;
        for (int frame = 0; frame < 1200; ++frame) {
            const double t = frame / 100.0;
            const auto bones = animate(rig, pose, t, 1);
            const auto local = glm::inverse(bones[Head]) * bones[Tip] * p;
            const float drop = (p.z - local.z) / rig.height;
            REQUIRE(std::abs(drop - previous) < 0.0025f);
            if (drop > 0.005f) {
                ++closedFrames;
                if (previous <= 0.005f)
                    ++closures;
            }
            previous = drop;
        }
        CHECK(closures >= 2);
        CHECK(closures <= 7);
        CHECK(closedFrames < 100);
    }
}
} // namespace
