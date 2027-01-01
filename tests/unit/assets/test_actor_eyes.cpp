#include "mm6r/assets/actor.h"
#include "mm6r/assets/actor_speech.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>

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
    ActorMaterial finish;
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
    auto finish = ActorMaterial::Default;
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
            finish = actor.skin[ia].material;
            material = actor.skin[ia].roughness * (1 - u - v) + actor.skin[ib].roughness * u +
                       actor.skin[ic].roughness * v;
        }
    }
    REQUIRE(nearest > 35);
    return {nearest, material, finish};
}

float roughnessAt(const Actor& actor, const BonePalette& bones, float y, float z) {
    return headAt(actor, bones, y, z).roughness;
}

TEST_CASE("Resident: cheeks widen towards the arch without erasing different jaw widths") {
    for (auto body : {Body::Human, Body::Skirt}) {
        float narrow = 0;
        for (u32 id : {0u, 3u}) {
            CAPTURE(id);
            const auto actor = resident(body, id);
            const auto extent = [&](float height, bool ear = false) {
                float width = 0;
                for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                    const auto uv = actor.surface.uvs[i] * 512.f;
                    const bool helix = uv.x < 42 && uv.y >= 64 && uv.y < 160;
                    const bool face = uv.x >= 164 && uv.y >= 160 && uv.y < 452;
                    if (actor.skin[i].first != Head || !(ear ? helix : face))
                        continue;
                    const auto p = actor.surface.positions[i] * (1000 / actor.rig.height);
                    if (std::abs(p.z - height) < (ear ? 1.4f : .8f))
                        width = std::max(width, std::abs(p.y));
                }
                return width;
            };
            // The widest jaw paired with the least prominent cheekbones
            // used to produce an inward step just above the mouth.
            CHECK(extent(887) > extent(882) + .55f);
            CHECK(extent(900) > extent(874) + 4);
            CHECK(extent(907, true) > extent(897, true) + 1);
            if (id == 0)
                narrow = extent(874);
            else
                CHECK(extent(874) > narrow + 2);
        }
    }
}

TEST_CASE("Resident: the jaw narrows ahead of its angle on every width") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, 3u}) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(id);
            const auto actor = resident(body, id);
            float angle = 0, front = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto& b = actor.skin[i];
                if (b.material != ActorMaterial::Skin || b.first == Spine)
                    continue;
                const auto uv = actor.surface.uvs[i] * 512.f;
                const auto p = actor.surface.positions[i] * (1000 / actor.rig.height);
                if (uv.x < 164 || std::abs(p.z - 874) > .8f)
                    continue;
                angle = std::max(angle, std::abs(p.y));
                if (p.x > 32)
                    front = std::max(front, std::abs(p.y));
            }
            // The original elliptical section hardly narrowed this far
            // forward, which left the cheeks as full as the jaw angle.
            REQUIRE(front > 20);
            CHECK(front < angle - 2.8f);
            CHECK(front > angle * .75f);
        }
    }
}

TEST_CASE("Resident: the cheek widens from the jaw to the arch without a ridge or a shelf") {
    for (auto body : {Body::Human, Body::Skirt}) {
        // Both extremes of the jaw, each with flat and prominent cheekbones.
        for (u32 id : {0u, 3u, 48u, 51u}) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(id);
            const auto actor = resident(body, id);
            const auto start = std::ranges::find_if(actor.skin, [](const Binding& b) {
                return b.material == ActorMaterial::Skin && b.first != Spine;
            });
            REQUIRE(start != actor.skin.end());
            // The upper half of the face begins at the lips. Follow each of
            // its meridians over the side of the cheek, in equal steps of Z.
            constexpr std::size_t stride = 105;
            const auto first = static_cast<std::size_t>(start - actor.skin.begin());
            REQUIRE(first + 18 * stride <= actor.skin.size());
            const auto at = [&](std::size_t row, std::size_t col) {
                return actor.surface.positions[first + row * stride + col] * (1000 / actor.rig.height);
            };
            int meridians = 0;
            float bend = 0, rise = 1;
            for (std::size_t col = 0; col < stride; ++col) {
                if (at(0, col).x < 12 || std::abs(at(0, col).y) < 27)
                    continue;
                ++meridians;
                for (std::size_t row = 1; row <= 16; ++row) {
                    const float below = std::abs(at(row - 1, col).y), width = std::abs(at(row, col).y);
                    const float above = std::abs(at(row + 1, col).y);
                    bend = std::max(bend, std::abs(above - 2 * width + below));
                    if (at(row, col).z < 898)
                        rise = std::min(rise, width - below);
                }
            }
            CHECK(meridians >= 6);
            CHECK(rise > 0);
            CHECK(bend < .32f);
        }
    }
}

TEST_CASE("Resident: the resting lower lid uncovers the iris almost to its edge") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, kFaceCount - 1}) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(id);
            const auto actor = resident(body, id);
            const auto rest = animate(actor.rig, Pose::Standing, 0, 1);
            for (float y : {-18.f, 18.f}) {
                CHECK(roughnessAt(actor, rest, y, 907.75f) < .4f);
                // No white shows beneath it with the gaze straight ahead.
                CHECK(roughnessAt(actor, rest, y, 905.9f) > .45f);
            }
        }
    }
}

TEST_CASE("Resident: full cheeks stay behind the lower iris at every eye spacing and lid height") {
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 n = 0; n < 16; ++n) {
            // The third setting is the cheek, the seventh and eighth are
            // the distance between the eyes and the height of the lids.
            const u32 id = 48 + 4096 * n;
            CAPTURE(static_cast<int>(body));
            CAPTURE(id);
            const auto actor = resident(body, id);
            const auto rest = animate(actor.rig, Pose::Standing, 0, 1);
            for (float y : {-18.f, 18.f})
                CHECK(roughnessAt(actor, rest, y, 907.75f) < .4f);
        }
    }
}

TEST_CASE("Resident: hair ends in separate strands over an opaque crown") {
    struct Style {
        Body body;
        u32 id;
    };
    for (const auto [body, id] : {Style{Body::Human, 433200}, Style{Body::Human, 46347},
                                  Style{Body::Skirt, 849430}, Style{Body::Skirt, 541752}}) {
        CAPTURE(id);
        const auto bare = resident(body, id);
        const auto& atlas = bare.surface.picture;
        int ends = 0;
        for (u32 x = 229; x < 319; ++x)
            ends += (atlas.at(x, 75).a < 128) != (atlas.at(x + 1, 75).a < 128);
        CHECK(ends >= 6);
        bool solid = true;
        for (u32 x = 0; x < 512; ++x) {
            for (u32 y = 92; y < 160; ++y)
                solid = solid && atlas.at(x, y).a == 255;
            // The skin and the eyes share this atlas and are never cut.
            for (u32 y = 160; y < 512; ++y)
                solid = solid && atlas.at(x, y).a == 255;
        }
        CHECK(solid);
        const auto helmet = resident(body, id, Outfit::Guard);
        CHECK(std::ranges::all_of(helmet.surface.picture.pixels(),
                                  [](const core::Rgba8& p) { return p.a == 255; }));
    }
}

TEST_CASE("Resident: the ear bowl clears the cheekbone on narrow and broad faces") {
    for (auto body : {Body::Human, Body::Skirt}) {
        // The third setting controls cheek width.
        for (u32 id : {0u, 48u}) {
            CAPTURE(id);
            const auto actor = resident(body, id);
            const auto& m = actor.surface;
            for (float side : {-1.f, 1.f}) {
                CAPTURE(side);
                float cheek = 0, bowl = 0;
                for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                    if (actor.skin[i].first != Head)
                        continue;
                    const auto p = m.positions[i] * (1000 / actor.rig.height);
                    if (p.y * side <= 0 || p.x < -1 || p.x > 8 || std::abs(p.z - 900) > 2)
                        continue;
                    const auto uv = m.uvs[i] * 512.f;
                    if (uv.x >= 164 && uv.y >= 160 && uv.y < 452)
                        cheek = std::max(cheek, side * p.y);
                    if (std::abs(uv.x - 21) < .01f && std::abs(uv.y - 112) < .01f) {
                        bowl = side * p.y;
                        CHECK(side * m.normals[i].y > .8f);
                    }
                }
                REQUIRE(cheek > 40);
                CHECK(bowl > cheek + .3f);
                CHECK(bowl < cheek + 1.2f);
            }
        }
    }
}

TEST_CASE("Resident head: a blink replaces visible cornea with skin across both pupils") {
    std::ifstream input(std::filesystem::path(MM6R_UI_DIR) / "models" / "resident_head.json");
    ResidentArt art;
    art.head = HeadSculpt::read(input);
    REQUIRE_FALSE(art.head.points.empty());
    for (const auto body : {Body::Human, Body::Skirt}) {
        CAPTURE(static_cast<int>(body));
        const auto actor = resident(body, 0, Outfit::Resident, &art);
        const auto open = animate(actor.rig, Pose::Standing, .16, 1);
        const auto closed = animate(actor.rig, Pose::Standing, 1.15, 1);
        for (float side : {-1.f, 1.f}) {
            for (float off : {-2.f, 0.f, 2.f}) {
                const float y = side * (16.57f + off);
                CAPTURE(y);
                CHECK(headAt(actor, open, y, 910).finish == ActorMaterial::Cornea);
                for (float z : {908.5f, 910.f, 911.5f}) {
                    CAPTURE(z);
                    CHECK(headAt(actor, closed, y, z).finish == ActorMaterial::Skin);
                }
            }
        }
    }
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

TEST_CASE("Resident: both upper lids overlap the iris during a sideways glance") {
    for (const auto body : {Body::Human, Body::Skirt}) {
        for (u32 face : {0u, kFaceCount - 1}) {
            CAPTURE(face);
            const auto actor = resident(body, face);
            const auto& rig = actor.rig;
            for (float side : {-1.f, 1.f}) {
                CAPTURE(side);
                auto pose = animate(rig, Pose::Standing, 0, 1);
                attend(pose, rig, Vec3(.70f, side * .83f, .91f) * rig.height, Attention::Clue, .095, 1);
                for (float y : {-18.f, 18.f}) {
                    CAPTURE(y);
                    CHECK(roughnessAt(actor, pose, y, 910.f) < .4f);
                    CHECK(roughnessAt(actor, pose, y, 912.9f) > .45f);
                }
            }
        }
    }
}

TEST_CASE("Resident: skin normals join at the jaw seam and follow the cheek below the eyes") {
    // Four columns of each portrait sheet for both bodies and all four mouth widths.
    ResidentArt art;
    art.faces = core::Image(16, 887);
    art.extraFaces = art.faces;
    for (auto body : {Body::Skirt, Body::Human}) {
        for (u32 id : {0u, 65565u, 131078u, 196615u, 2u, 65539u, 131104u, 196617u}) {
            CAPTURE(id);
            const auto actor = resident(body, id, Outfit::Resident, &art);
            const auto& m = actor.surface;
            const auto face = [](const Binding& b) {
                return b.material == ActorMaterial::Skin && b.first != Spine;
            };
            const auto start = std::ranges::find_if(actor.skin, face);
            const auto end = std::find_if_not(start, actor.skin.end(), face);
            constexpr std::size_t stride = 105;
            const auto upper = static_cast<std::size_t>(start - actor.skin.begin());
            REQUIRE(static_cast<std::size_t>(end - start) >= 3 * stride);
            const auto lower = static_cast<std::size_t>(end - actor.skin.begin()) - stride;
            const auto at = [&](std::size_t i) { return m.positions[i] * (1000 / actor.rig.height); };
            // Both lips share positions at rest. Beyond the widest mouth the
            // normals must also agree, whereas the lip roll retains its crease.
            float gap = 0, jump = 0;
            for (std::size_t col = 0; col < stride; ++col) {
                const auto p = at(upper + col);
                gap = std::max(gap, glm::distance(p, at(lower + col)));
                if (p.x < 27 || std::abs(p.y) >= 17)
                    jump = std::max(jump, glm::distance(m.normals[upper + col], m.normals[lower + col]));
            }
            CHECK(gap < .002f);
            CHECK(jump < .001f);
            const auto centre = stride / 2;
            CHECK(std::abs(at(upper + centre).z - 874) < .2f);
            CHECK(actor.skin[upper + centre].first == Head);
            CHECK(actor.skin[lower + centre].first == Neck);
            CHECK(glm::distance(m.normals[upper + centre], m.normals[lower + centre]) > .1f);

            // The socket is not a seam. Compare to tangents of the actual rest mesh.
            float error = 0;
            int cheek = 0;
            for (auto i = upper + stride; i + stride < lower; ++i) {
                const auto p = at(i);
                if (p.x < 20 || std::abs(p.y) < 20 || std::abs(p.z - 910) > 3)
                    continue;
                const auto across = m.positions[i + 1] - m.positions[i - 1];
                const auto along = m.positions[i + stride] - m.positions[i - stride];
                const auto normal = glm::normalize(glm::cross(across, along));
                error = std::max(error, glm::distance(m.normals[i], normal));
                ++cheek;
            }
            CHECK(cheek > 0);
            CHECK(error < .001f);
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

TEST_CASE("Resident: a second portrait sheet follows the same jaw and never replaces the first") {
    // Each slot has its own lip height in the 887-pixel sheet. Mark the
    // seam on the extra sheet only. The fallback has no such mark.
    constexpr std::array<u32, 8> seam{376, 371, 391, 369, 806, 809, 804, 813};
    ResidentArt art;
    art.faces = core::Image(16, 887);
    std::ranges::fill(art.faces.pixels(), core::Rgba8{255, 255, 255, 255});
    art.extraFaces = art.faces;
    for (u32 slot = 0; slot < seam.size(); ++slot)
        for (u32 y = seam[slot] - 2; y <= seam[slot] + 2; ++y)
            for (u32 x = 0; x < 4; ++x)
                art.extraFaces.at(4 * (slot % 4) + x, y) = {0, 0, 0, 255};
    for (auto type : {Body::Skirt, Body::Human}) {
        const auto red = [&](u32 id) {
            const auto actor = resident(type, id, Outfit::Resident, &art);
            return actor.surface.picture.at(338, 246).r;
        };
        for (u32 id : {2u, 4u, 1u, 3u}) {
            CAPTURE(id);
            CHECK(red(id) < 32);
        }
        for (u32 id : {0u, 12u, 9u, 11u}) {
            CAPTURE(id);
            CHECK(red(id) > 220);
        }
    }
    const auto both = resident(Body::Skirt, 2, Outfit::Resident, &art);
    // Exercise both fallbacks with an identity which normally uses the missing sheet.
    auto primary = art;
    primary.extraFaces = {};
    CHECK(resident(Body::Skirt, 2, Outfit::Resident, &primary).surface.picture.at(338, 246).r > 220);
    art.faces = {};
    CHECK(resident(Body::Skirt, 0, Outfit::Resident, &art).surface.picture.at(338, 246).r < 32);
    const auto extra = resident(Body::Skirt, 2, Outfit::Resident, &art);
    CHECK(extra.surface.picture.pixels() == both.surface.picture.pixels());
    art.extraFaces = {};
    const auto neither = resident(Body::Skirt, 2, Outfit::Resident, &art);
    CHECK(neither.surface.positions == both.surface.positions);
    CHECK(neither.surface.indices == both.surface.indices);
}

TEST_CASE("Resident: only the two globe patches reflect as corneas and both irises face forward") {
    for (const auto body : {Body::Human, Body::Skirt}) {
        const auto actor = resident(body, body == Body::Human ? 0u : kFaceCount - 1);
        const auto& m = actor.surface;
        std::array<float, 2> apex{}, nasal{}, temporal{};
        std::array<float, 2> leastTravel{1, 1}, mostTravel{};
        for (std::size_t i = 0; i < actor.skin.size(); ++i) {
            const auto uv = m.uvs[i] * 512.f;
            // The palate and teeth share the bottom rows between the eyes.
            const bool globe = uv.y >= 452 && uv.x >= 164 && (uv.x < 327 || uv.x >= 349);
            if ((actor.skin[i].material == ActorMaterial::Cornea) != globe)
                FAIL("Cornea material mismatch at vertex " << i << ", texel " << uv.x << ", " << uv.y);
            if (!globe)
                continue;
            const auto p = m.positions[i] * (1000 / actor.rig.height);
            REQUIRE((p.y > 0) == (uv.x > 338));
            const std::size_t side = p.y > 0 ? 1 : 0;
            // Compare the front of each meridian, ignoring the cut edges
            // under the lids. The limbus is about 30 texels from the axis.
            const float offset = std::abs(uv.x - 338) - 87;
            if (std::abs(offset) < 2) {
                apex[side] = std::max(apex[side], p.x);
                // A sideways glance must not pull the top of the pupil
                // farther than its centre. Both follow the same Tip joint.
                if (uv.y >= 482 && uv.y < 494) {
                    REQUIRE(actor.skin[i].first == Tip);
                    const float travel = 1 - actor.skin[i].blend;
                    leastTravel[side] = std::min(leastTravel[side], travel);
                    mostTravel[side] = std::max(mostTravel[side], travel);
                }
            }
            if (std::abs(offset + 30) < 3)
                nasal[side] = std::max(nasal[side], p.x);
            if (std::abs(offset - 30) < 3)
                temporal[side] = std::max(temporal[side], p.x);
        }
        for (std::size_t side = 0; side < 2; ++side) {
            REQUIRE(nasal[side] > 35);
            REQUIRE(temporal[side] > 35);
            CHECK(apex[side] > std::max(nasal[side], temporal[side]) + .5f);
            CHECK(std::abs(nasal[side] - temporal[side]) < .3f);
            CHECK(leastTravel[side] > .15f);
            CHECK(mostTravel[side] >= leastTravel[side]);
            CHECK(mostTravel[side] - leastTravel[side] < .025f);
        }
    }
}

TEST_CASE("Resident: either side light can reflect above each unpainted pupil") {
    const auto actor = resident(Body::Human, 73);
    const auto& m = actor.surface;
    for (u32 centre : {251u, 425u}) {
        CAPTURE(centre);
        // The pupil stays dark in the albedo even where a glint used to be.
        for (u32 y = 479; y < 487; ++y)
            for (u32 x = centre - 6; x < centre + 5; ++x)
                CHECK(m.picture.at(x, y).g < 20);
        for (float side : {-1.f, 1.f}) {
            const auto light = glm::normalize(Vec3(1, side * .7f, .75f));
            const auto half = glm::normalize(Vec3(1, 0, 0) + light);
            float peak = 0;
            for (std::size_t i = 0; i < m.normals.size(); ++i) {
                const auto uv = m.uvs[i] * 512.f;
                if (std::abs(uv.x - centre) < 17 && uv.y > 486 && uv.y < 493)
                    peak = std::max(peak, glm::dot(m.normals[i], half));
            }
            CHECK(peak > .99f);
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

TEST_CASE("Resident: the nape joins the same dyed lock on either side of the atlas seam") {
    for (auto body : {Body::Human, Body::Skirt}) {
        const auto actor = resident(body, 73);
        const auto& atlas = actor.surface.picture;
        // U runs from 47 to 500. The outward texels on either side are
        // sampled by the linear filter and must wrap into the same lock.
        for (u32 y = 68; y < 154; ++y) {
            if (atlas.at(46, y) != atlas.at(499, y) || atlas.at(47, y) != atlas.at(500, y))
                FAIL("Mismatched hair colour at the nape, row " << y);
        }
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

TEST_CASE("Resident: swept, parted and brushed crowns keep their shape when the speaker turns") {
    struct Cut {
        Body body;
        u32 face;
        std::size_t budget;
    };
    constexpr std::array<Cut, 5> cuts{{{Body::Human, 46347, 5728},
                                       {Body::Skirt, 541752, 6568},
                                       {Body::Skirt, 849430, 6659},
                                       {Body::Skirt, 939812, 6191},
                                       {Body::Human, 433200, 5260}}};
    std::array<float, cuts.size()> slope{};
    for (std::size_t n = 0; n < cuts.size(); ++n) {
        const auto [body, face, budget] = cuts[n];
        CAPTURE(face);
        const auto actor = resident(body, face);
        const auto& mesh = actor.surface;
        const auto& rig = actor.rig;
        const auto hair = std::ranges::find(actor.skin, ActorMaterial::Hair, &Binding::material);
        REQUIRE(hair != actor.skin.end());
        const auto base = static_cast<std::size_t>(hair - actor.skin.begin());
        REQUIRE(base + 28 * 145 <= mesh.positions.size());
        const auto point = [&](std::size_t row, std::size_t col) {
            return mesh.positions[base + 145 * row + col] * (1000.f / rig.height);
        };
        // Sample the buried row thirty degrees either side of the brow.
        slope[n] = point(0, 84).z - point(0, 60).z;
        for (std::size_t j = 0; j < 9; ++j)
            for (std::size_t i = 52; i < 92; ++i) {
                const auto p = point(j, i);
                const auto radial = p - Vec3(0, 0, 935);
                const auto d = point(j + 1, i + 1) - p;
                if (glm::dot(glm::cross(point(j, i + 1) - p, d), radial) <= 0 ||
                    glm::dot(glm::cross(d, point(j + 1, i) - p), radial) <= 0)
                    FAIL("Folded hairline at " << i << ", " << j);
            }
        std::size_t count = 0;
        for (std::size_t i = base; i < actor.skin.size(); ++i) {
            const auto& b = actor.skin[i];
            if (b.material != ActorMaterial::Hair)
                continue;
            ++count;
            const auto p = mesh.positions[i] * (1000.f / rig.height);
            if (b.first != Head || b.second != Head || !std::isfinite(glm::length(p)))
                FAIL("Invalid hair binding");
            if (p.x > 31 && std::abs(p.y) < 30 && p.z <= 924)
                FAIL("Fringe over eye");
            if (std::abs(p.x - 3) < 4 && std::abs(p.z - 900) < 7 && std::abs(p.y) > 40)
                FAIL("Lock across the concha");
        }
        CHECK(count <= budget);
        for (float side : {-1.f, 1.f}) {
            for (double t : {.17, .43, .71}) {
                auto pose = animate(rig, Pose::Standing, t, 1);
                talk(pose, rig, t, 1);
                settle(pose, rig, Pose::Standing, t, 1);
                attend(pose, rig, Vec3(.63f, .84f * side, .38f) * rig.height, Attention::Clue, t, 1);
                float crown = 2, shoulder = 0;
                for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                    const auto& b = actor.skin[i];
                    const Vec4 p(mesh.positions[i] / rig.height, 1.f / rig.height);
                    if (b.material == ActorMaterial::Hair && p.z > .920f)
                        crown = std::min(crown, (pose[Head] * p).z);
                    if ((b.first == LeftArm || b.first == RightArm) && p.z > .69f) {
                        const auto q = (pose[b.first] * p) * (1 - b.blend) + (pose[b.second] * p) * b.blend;
                        shoulder = std::max(shoulder, q.z);
                    }
                }
                CHECK(shoulder > .65f);
                CHECK(crown > shoulder + .035f);
            }
        }
    }
    CHECK(slope[0] > slope[2] + 2);
    CHECK(slope[2] > slope[1] + 2);
}

TEST_CASE("Resident: the short crop covers the skull and the swept tips follow the roots") {
    const auto crop = resident(Body::Human, 433200);
    const auto& mesh = crop.surface;
    // The two patches exposed on the left of the crown at a 45 degree turn.
    // Compare the actual triangles along vertical rays in head space.
    for (const auto target : {Vec2(6.85f, -23.63f), Vec2(15.42f, -25.58f)}) {
        float skull = 0, cover = 0;
        const auto at = [&](std::size_t i) {
            return mesh.positions[mesh.indices[i]] * (1000.f / crop.rig.height);
        };
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const auto& b = crop.skin[mesh.indices[i]];
            if (b.first != Head || (b.material != ActorMaterial::Hair && b.material != ActorMaterial::Skin))
                continue;
            const auto a = at(i), u = at(i + 1) - a, v = at(i + 2) - a;
            const auto d = target - Vec2(a);
            const float det = u.x * v.y - u.y * v.x;
            if (std::abs(det) < .00001f)
                continue;
            const float p = (d.x * v.y - d.y * v.x) / det, q = (u.x * d.y - u.y * d.x) / det;
            if (p < 0 || q < 0 || p + q > 1)
                continue;
            auto& top = b.material == ActorMaterial::Hair ? cover : skull;
            top = std::max(top, a.z + p * u.z + q * v.z);
        }
        REQUIRE(skull > 960);
        CHECK(cover > skull + .25f);
    }

    const auto swept = resident(Body::Human, 46347);
    const auto base = std::ranges::find(swept.skin, ActorMaterial::Hair, &Binding::material);
    REQUIRE(base != swept.skin.end());
    const auto first = static_cast<std::size_t>(base - swept.skin.begin()) + 28 * 145;
    REQUIRE(first + 9 * 13 * 4 <= swept.skin.size());
    for (std::size_t i = first; i < first + 9 * 13 * 4; i += 13 * 4) {
        CHECK(swept.surface.uvs[i].y * 512 < 72);
        const auto end = swept.surface.positions[i] * (1000.f / swept.rig.height);
        CHECK(end.z > 934);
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
