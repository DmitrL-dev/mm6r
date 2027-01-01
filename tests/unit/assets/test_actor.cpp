#include "mm6r/assets/actor.h"
#include "mm6r/assets/actor_speech.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/rules/street.h"

#include <doctest/doctest.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "support/data_path.h"

namespace {
using namespace mm6r;
using namespace mm6r::assets;
using Pose = data::MonsterPose;
core::Image block(u32 w, u32 h) {
    core::Image p(w, h);
    std::ranges::fill(p.pixels(), core::Rgba8{172, 115, 69, 255});
    return p;
}
bool valid(const Actor& actor) {
    const auto& m = actor.surface;
    if (m.positions.empty() || actor.skin.size() != m.positions.size() ||
        m.uvs.size() != m.positions.size() || m.normals.size() != m.positions.size() || m.indices.empty() ||
        m.picture.empty() || *std::ranges::max_element(m.indices) >= m.positions.size())
        return false;
    bool blended = false;
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        auto b = actor.skin[i];
        auto uv = m.uvs[i];
        if (!(b.first < JointCount && b.second < JointCount && b.blend >= 0 && b.blend <= 1 &&
              b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 && b.metalness <= 1 && uv.x >= 0 &&
              uv.x <= 1 && uv.y >= 0 && uv.y <= 1 && std::isfinite(glm::length(m.positions[i])) &&
              std::abs(glm::length(m.normals[i]) - 1) < 0.005f))
            return false;
        if (b.first != b.second && b.blend > 0 && b.blend < 1)
            blended = true;
    }
    return blended;
}

TEST_CASE("Resident head: incomplete geometry never becomes a partial sculpt") {
    for (const char* source : {
             "",
             R"({"schema":1,"points":[],"quads":[]})",
             R"({"schema":1,"points":[[0,0,900],[0,1,900],[0,1,901],[0,0,901]],"quads":[[0,1,2,3]]})",
         }) {
        std::istringstream input(source);
        const auto result = HeadSculpt::read(input);
        CHECK(result.points.empty());
        CHECK(result.quads.empty());
    }

    // Corrupt just the final quad of the full asset. Every preceding
    // position and face must be discarded on the first invalid index.
    std::ifstream file(std::filesystem::path(MM6R_UI_DIR) / "models" / "resident_head.json");
    REQUIRE(file.is_open());
    std::ostringstream data;
    data << file.rdbuf();
    const auto json = data.str();
    const auto last = json.rfind('[');
    REQUIRE(last != std::string::npos);
    // A final 3 would repeat the first complete quad, tearing the neck.
    for (const char* bad : {"4225", "0", "1", "-1", "3.5", "4294967296", "3"}) {
        CAPTURE(bad);
        std::istringstream input(json.substr(0, last) + "[0,1,2," + bad + "]]}");
        const auto result = HeadSculpt::read(input);
        CHECK(result.points.empty());
        CHECK(result.quads.empty());
        CHECK_FALSE(result.fitted());
    }
}

// The two charts have independent UVs and duplicated vertices. Compare
// their positions again with the jaw moving and the head turned.
void checkNeckJoin(const Actor& actor) {
    const auto& mesh = actor.surface;
    std::vector<std::size_t> body, head;
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        if (actor.skin[i].material != ActorMaterial::Skin ||
            std::abs(mesh.positions[i].z / actor.rig.height - .834f) > .00001f)
            continue;
        (mesh.uvs[i].x * 512 < 164 ? body : head).push_back(i);
    }
    REQUIRE(body.size() == HeadSculpt::kNeck + 1);
    REQUIRE(head.size() >= HeadSculpt::kNeck);
    auto pose = animate(actor.rig, Pose::Walking, .26, 1);
    talk(pose, actor.rig, .14, 1);
    const auto posed = [&](std::size_t i) {
        const auto& b = actor.skin[i];
        const Vec4 point(mesh.positions[i], 1);
        return glm::mix(pose[b.first] * point, pose[b.second] * point, b.blend);
    };
    for (auto i : body) {
        const auto j =
            std::ranges::find_if(head, [&](auto k) { return mesh.positions[i] == mesh.positions[k]; });
        REQUIRE(j != head.end());
        CHECK(mesh.normals[i] == mesh.normals[*j]);
        CHECK(posed(i) == posed(*j));
    }
}

TEST_CASE("Resident head: the fitted and fallback meshes keep the same rig") {
    ResidentArt art;
    std::ifstream input(std::filesystem::path(MM6R_UI_DIR) / "models" / "resident_head.json");
    REQUIRE(input.is_open());
    art.head = HeadSculpt::read(input);
    REQUIRE(art.head.points.size() == 4225);
    REQUIRE(art.head.quads.size() == 4200);
    REQUIRE(art.head.fitted());
    // The first sheet is absent, the second is too small to filter.
    art.extraFaces = block(4, 2);
    SpriteViews views;
    views[0] = block(40, 120);
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, kFaceCount - 1}) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(id);
            const auto fallback = bindActor(views, body, id);
            auto fitted = bindActor(views, body, id, &art);
            REQUIRE(valid(fitted));
            checkNeckJoin(fitted);
            CHECK(fitted.surface.picture.width() == 1024);
            CHECK(fitted.surface.picture.height() == 1024);
            CHECK(fitted.rig.pivots == fallback.rig.pivots);
            CHECK(fitted.surface.positions != fallback.surface.positions);
            CHECK(std::ranges::any_of(fitted.skin,
                                      [](const Binding& b) { return b.material == ActorMaterial::Cornea; }));
            for (Joint joint : {Neck, Tip}) {
                CHECK(std::ranges::any_of(fitted.skin, [joint](const Binding& b) {
                    return (b.first == joint && b.blend < 1) || (b.second == joint && b.blend > 0);
                }));
            }
            const auto count = fitted.surface.indices.size();
            for (auto detail : {ActorDetail::Far, ActorDetail::Middle}) {
                auto reduced = fitted;
                reduceActor(reduced, detail);
                CHECK(valid(reduced));
                CHECK(reduced.surface.indices.size() < count);
                const u32 side = detail == ActorDetail::Far ? 128 : 256;
                CHECK(reduced.surface.picture.width() == side);
                CHECK(reduced.surface.picture.height() == side);
            }
        }
    }
}

ResidentArt fittedArt() {
    ResidentArt art;
    std::ifstream input(std::filesystem::path(MM6R_UI_DIR) / "models" / "resident_head.json");
    art.head = HeadSculpt::read(input);
    REQUIRE(art.head.fitted());
    return art;
}

TEST_CASE("Resident head: every haircut has its own silhouette and leaves the face clear") {
    const auto art = fittedArt();
    SpriteViews views;
    views[0] = block(40, 120);
    // Where the lowest hair of each cut may end. A shaved head has none.
    const std::vector<Vec2> women{{860, 900}, {850, 880}, {800, 842}, {860, 900}, {790, 820}};
    const std::vector<Vec2> men{{850, 900}, {850, 900}, {850, 900}, {850, 900}, {999, 1001}, {820, 850}};
    for (const bool gown : {true, false}) {
        CAPTURE(gown);
        const auto body = gown ? Body::Skirt : Body::Human;
        const auto& ends = gown ? women : men;
        // The reach forwards, backwards, sideways and up, from the shoulders to the crown.
        std::vector<std::array<Vec4, 8>> shapes;
        for (std::size_t cut = 0; cut < ends.size(); ++cut) {
            CAPTURE(cut);
            const u32 id = static_cast<u32>(cut) * (gown ? 11u : 13u);
            const auto actor = bindActor(views, body, id, &art, {}, ActorDetail::Middle);
            REQUIRE(valid(actor));
            std::array<Vec4, 8> reach{};
            std::size_t count = 0;
            float lowest = 1000;
            bool clear = true;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                if (actor.skin[i].material != ActorMaterial::Hair)
                    continue;
                const auto p = actor.surface.positions[i] * (1000 / actor.rig.height);
                ++count;
                lowest = std::min(lowest, p.z);
                // No lock may hang over the eyes, the nose or the cheeks beside it.
                clear = clear && !(p.x > 31 && std::abs(p.y) < 30 && p.z > 880 && p.z < 922);
                if (p.z < 820)
                    continue;
                auto& tier = reach[std::min(reach.size() - 1, static_cast<std::size_t>((p.z - 820) / 20))];
                tier = glm::max(tier, Vec4(p.x, -p.x, std::abs(p.y), p.z));
            }
            CHECK(clear);
            CHECK(count < 10000);
            CHECK(lowest > ends[cut].x);
            CHECK(lowest < ends[cut].y);
            for (const auto& other : shapes) {
                float most = 0;
                for (std::size_t k = 0; k < reach.size(); ++k) {
                    const auto d = glm::abs(reach[k] - other[k]);
                    most = std::max({most, d.x, d.y, d.z, d.w});
                }
                CHECK(most > 1.5f);
            }
            shapes.push_back(reach);
        }
    }
}

TEST_CASE("Resident head: a full beard stands out from the skin and follows the jaw") {
    const auto art = fittedArt();
    SpriteViews views;
    views[0] = block(40, 120);
    const auto beard = [](const Actor& actor) {
        return std::ranges::count_if(actor.skin, [](const Binding& b) {
            return b.material == ActorMaterial::Hair && b.first == Neck && b.blend < 1;
        });
    };
    // The first portrait of a man has stubble, the third one a full beard.
    const auto stubbled = bindActor(views, Body::Human, 0, &art, {}, ActorDetail::Middle);
    const auto bearded = bindActor(views, Body::Human, 1, &art, {}, ActorDetail::Middle);
    REQUIRE(valid(stubbled));
    REQUIRE(valid(bearded));
    CHECK(beard(stubbled) == 0);
    CHECK(beard(bearded) > 500);
    // The tufts end just below the jaw, whatever the skin does behind it.
    float lowest = 1000, side = 1000;
    for (std::size_t i = 0; i < bearded.skin.size(); ++i) {
        const auto& b = bearded.skin[i];
        if (b.material != ActorMaterial::Hair || b.first != Neck)
            continue;
        const auto p = bearded.surface.positions[i] * (1000 / bearded.rig.height);
        lowest = std::min(lowest, p.z);
        if (std::abs(p.y) > 38)
            side = std::min(side, p.z);
    }
    CHECK(lowest > 842);
    CHECK(side > 851);
}

TEST_CASE("Resident head: locks are closed in the middle and a beard is no lighter than the hair") {
    const auto art = fittedArt();
    SpriteViews views;
    views[0] = block(40, 120);
    // The same full beard as above, painted at the smaller size.
    const auto actor = bindActor(views, Body::Human, 1, &art, {}, ActorDetail::Middle);
    const auto& sheet = actor.surface.picture;
    REQUIRE(sheet.width() == 512);
    const auto light = [&](u32 x, u32 y) {
        const auto p = sheet.at(x, y);
        return .30f * p.r + .59f * p.g + .11f * p.b;
    };
    // Twelve cells of 18.5 texels, the last three with tufts of beard. The
    // free ends are above these rows and the roots below them.
    float tufts = 0, brightest = 0, count = 0;
    for (u32 cell = 0; cell < 12; ++cell) {
        CAPTURE(cell);
        const auto middle = static_cast<u32>(290 + 18.5f * (static_cast<float>(cell) + .5f));
        int solid = 0;
        for (u32 y = 110; y < 135; ++y) {
            for (u32 x = middle - 5; x < middle + 5; ++x) {
                if (sheet.at(x, y).a < 128)
                    continue;
                ++solid;
                if (cell < 9)
                    continue;
                tufts += light(x, y);
                brightest = std::max(brightest, light(x, y));
                ++count;
            }
        }
        // Gaps any wider would break up into dashes against the skin.
        CHECK(solid > 165);
    }
    REQUIRE(count > 0);
    tufts /= count;
    float combed = 0;
    for (u32 x = 44; x < 168; ++x)
        combed += light(x, 110) / 124;
    CHECK(tufts < .95f * combed);
    CHECK(brightest < 1.3f * tufts);
}

TEST_CASE("Resident head: the teeth stand apart and the white of the eye is in shade") {
    const auto art = fittedArt();
    SpriteViews views;
    views[0] = block(40, 120);
    const auto actor = bindActor(views, Body::Human, 0, &art);
    const auto& sheet = actor.surface.picture;
    REQUIRE(sheet.width() == 1024);
    const auto light = [&](u32 x, u32 y) {
        const auto p = sheet.at(2 * x, 2 * y);
        return (static_cast<int>(p.r) + p.g + p.b) / 3;
    };
    // The gap between the incisors, then the middle of one of them.
    const int gap = light(168, 482), tooth = light(168, 487);
    CHECK(tooth > 70);
    CHECK(tooth < 170);
    CHECK(10 * gap < 7 * tooth);
    // Beside the iris, level with the pupil, and then under the upper lid.
    const int white = light(464, 482);
    CHECK(white > 55);
    CHECK(white < 175);
    CHECK(light(464, 496) < white);
    // Every vertex of the teeth lies in their own strip.
    const auto enamel = std::ranges::count_if(actor.surface.uvs, [](Vec2 uv) {
        const auto at = uv * 512.f;
        return at.x > 164.5f && at.x < 181 && at.y > 454 && at.y < 510;
    });
    CHECK(enamel == 2 * 3 * 73);
}

TEST_CASE("Resident head: a smaller painting leaves the geometry alone") {
    const auto art = fittedArt();
    SpriteViews views;
    views[0] = block(40, 120);
    for (auto body : {Body::Human, Body::Skirt}) {
        CAPTURE(static_cast<int>(body));
        const auto full = bindActor(views, body, 3, &art);
        auto half = bindActor(views, body, 3, &art, {}, ActorDetail::Middle);
        CHECK(full.surface.positions == half.surface.positions);
        CHECK(full.surface.normals == half.surface.normals);
        CHECK(full.surface.uvs == half.surface.uvs);
        CHECK(full.surface.indices == half.surface.indices);
        CHECK(full.surface.picture.width() == 1024);
        REQUIRE(half.surface.picture.width() == 512);
        for (const auto* part : {&std::as_const(full).surface, &std::as_const(half).surface}) {
            const auto& sheet = part->picture;
            const u32 unit = sheet.width() / 512;
            // Only the strands of hair have gaps between them. Above its
            // ragged ends the combed mass beneath them is closed.
            bool solid = true, closed = true, gaps = false;
            for (u32 y = 0; y < sheet.height(); ++y) {
                for (u32 x = 0; x < sheet.width(); ++x) {
                    const bool strands = y >= 64 * unit && y < 160 * unit && x >= 42 * unit;
                    const auto alpha = sheet.at(x, y).a;
                    solid = solid && (strands || alpha == 255);
                    closed = closed && (x >= 290 * unit || y < 88 * unit || alpha == 255);
                    gaps = gaps || alpha == 0;
                }
            }
            CHECK(solid);
            CHECK(closed);
            CHECK(gaps);
        }
        reduceActor(half, ActorDetail::Middle);
        CHECK(valid(half));
        CHECK(half.surface.picture.width() == 256);
    }
}

TEST_CASE("Resident head: the skull and the hair stay inside a helmet") {
    const auto art = fittedArt();
    SpriteViews views;
    views[0] = block(40, 120);
    for (auto body : {Body::Human, Body::Skirt}) {
        for (u32 id : {0u, 1u, 13u, 65u, 4099u, kFaceCount - 1}) {
            CAPTURE(static_cast<int>(body));
            CAPTURE(id);
            const auto actor = bindActor(views, body, id, &art, {Outfit::Guard, 0}, ActorDetail::Middle);
            REQUIRE(valid(actor));
            // The dome of the helmet is an ellipsoid above its rim.
            float most = 0;
            for (std::size_t i = 0; i < actor.skin.size(); ++i) {
                const auto material = actor.skin[i].material;
                const auto p = actor.surface.positions[i] * (1000 / actor.rig.height);
                if (p.z < 938 || (material != ActorMaterial::Hair && material != ActorMaterial::Skin))
                    continue;
                most = std::max(most, glm::length(Vec3((p.x + 2) / 69, p.y / 55, (p.z - 934) / 74)));
            }
            CHECK(most > .5f);
            CHECK(most < .97f);
        }
    }
}

TEST_CASE("Resident head: a missing file leaves the generated head in use") {
    ResidentArt art;
    std::ifstream missing(std::filesystem::path(MM6R_UI_DIR) / "models" / "no_such_head.json");
    art.head = HeadSculpt::read(missing);
    CHECK_FALSE(art.head.fitted());
    SpriteViews views;
    views[0] = block(40, 120);
    for (auto body : {Body::Human, Body::Skirt}) {
        const auto plain = bindActor(views, body, 7), safe = bindActor(views, body, 7, &art);
        REQUIRE(valid(safe));
        CHECK(safe.surface.positions == plain.surface.positions);
        CHECK(safe.surface.indices == plain.surface.indices);
    }
}

TEST_CASE("Actor: shared bind pose, opposing strides and continuous death") {
    SpriteViews views;
    CHECK(bindActor(views).skin.empty());
    views[0] = block(40, 120);
    views[2] = block(24, 120);
    const auto actor = bindActor(views, Body::Human);
    REQUIRE(valid(actor));
    const auto& rig = actor.rig;
    const auto at = [&](const BonePalette& bones, Joint joint) {
        return Vec3(bones[joint] * Vec4(rig.pivots[joint], 1));
    };
    auto walk = animate(rig, Pose::Walking, 0.25, 1);
    CHECK(at(walk, LeftFoot).x > at(walk, RightFoot).x + 10);
    CHECK(glm::distance(at(walk, LeftFoot), at(animate(rig, Pose::Walking, 1.25, 1), LeftFoot)) < 0.001f);
    CHECK(glm::distance(at(walk, LeftElbow), at(walk, LeftHand)) ==
          doctest::Approx(glm::distance(rig.pivots[LeftElbow], rig.pivots[LeftHand])));
    auto rest = animate(rig, Pose::Standing, 0, 1);
    for (auto pose : {Pose::Standing, Pose::Walking, Pose::MeleeAttack, Pose::RangedAttack, Pose::Hit,
                      Pose::Fidget, Pose::Dying, Pose::Dead}) {
        auto frame = animate(rig, pose, 0.52, 1);
        CHECK(frame != rest);
        for (const auto& m : frame)
            CHECK(std::isfinite(glm::determinant(m)));
    }
    const auto dead = animate(rig, Pose::Dead, 0, 0);
    CHECK(animate(rig, Pose::Dying, 2, 1) == dead);
    CHECK(at(dead, Head).z < rig.height * 0.36f);
    CHECK(animate(rig, Pose::Dead, 42, 0) == dead);
}
TEST_CASE("Actor: low and broad creatures use different joints from a human") {
    SpriteViews views;
    views[0] = block(132, 64);
    views[2] = block(143, 64);
    auto actor = bindActor(views);
    REQUIRE(valid(actor));
    CHECK(actor.rig.body == Body::FourFeet);
    CHECK(actor.rig.pivots[LeftArm].x > actor.rig.pivots[LeftHip].x);
}
TEST_CASE("Actor: a million distinct face proportions, independent of colours") {
    REQUIRE(kFaceCount >= 1000000);
    std::vector<bool> seen(kFaceCount);
    for (u32 id = 0; id < kFaceCount; ++id) {
        const auto settings = faceSettings(id);
        u32 code = 0;
        for (auto setting : settings) {
            if (setting >= 4)
                FAIL("Invalid face setting");
            code = 4 * code + setting;
        }
        if (code >= kFaceCount || seen[code])
            FAIL("Repeated proportion set at " << id);
        seen[code] = true;
    }
    CHECK(std::ranges::all_of(seen, [](bool on) { return on; }));
    SpriteViews views;
    views[0] = block(40, 120);
    views[2] = block(24, 120);
    const auto first = bindActor(views, Body::Human);
    REQUIRE(valid(first));
    for (u32 digit = 1; digit < kFaceCount; digit *= 4) {
        CAPTURE(digit);
        auto last = first.surface.positions;
        for (u32 step = 1; step < 4; ++step) {
            auto next = bindActor(views, Body::Human, digit * step);
            REQUIRE(valid(next));
            REQUIRE_FALSE(next.surface.positions.empty());
            // Compare coordinates on the continuous head, ignoring hair, accessories and colours.
            bool changed = false;
            const auto n = std::min({last.size(), next.surface.positions.size(), first.skin.size()});
            for (std::size_t i = 0; i < n; ++i)
                if (first.skin[i].first == Head && first.surface.uvs[i].y > 0.32f &&
                    last[i] != next.surface.positions[i])
                    changed = true;
            CHECK(changed);
            last = std::move(next.surface.positions);
        }
    }
}
TEST_CASE("Actor: a resident's face has a continuous profile and a stable identity") {
    SpriteViews views;
    views[0] = block(40, 120);
    views[2] = block(24, 120);
    const auto resident = bindActor(views, Body::Human, 1);
    const auto neighbour = bindActor(views, Body::Human, 2);
    REQUIRE(valid(resident));
    REQUIRE(valid(neighbour));
    CHECK(resident.surface.positions == bindActor(views, Body::Human, 1).surface.positions);
    CHECK(resident.surface.positions != neighbour.surface.positions);
    CHECK(resident.surface.picture.height() >= 256);
    CHECK(resident.rig.pivots == neighbour.rig.pivots);
    std::size_t face = 0;
    for (std::size_t i = 0; i < resident.skin.size(); ++i) {
        if (resident.skin[i].first == Head &&
            resident.surface.positions[i].x > 0.035f * resident.rig.height) {
            ++face;
            CHECK(resident.skin[i].second == Head);
        }
    }
    CHECK(face > 500);
}
TEST_CASE("Actor: the carrying hand stays ahead of the elbow and a drawn bow points along the sight") {
    SpriteViews views;
    views[0] = block(70, 180);
    for (auto style : {Outfit::Archer, Outfit::Barbarian, Outfit::Knight, Outfit::Dwarf, Outfit::Guard}) {
        CAPTURE(static_cast<int>(style));
        const auto rig = bindActor(views, Body::Human, 0, nullptr, {style, 0}).rig;
        const auto rest = animate(rig, Pose::Standing, 0, 1);
        const auto grip = [&](const BonePalette& bones, Joint hand) {
            const Vec3 p(0.042f, hand == RightHand ? -0.108f : 0.108f, 0.420f);
            return Vec3(bones[hand] * Vec4(p * rig.height, 1)) / rig.height;
        };
        if (style != Outfit::Archer) {
            const auto r = grip(rest, RightHand);
            const auto elbow = Vec3(rest[RightElbow] * Vec4(rig.pivots[RightElbow], 1)) / rig.height;
            CHECK(r.x - elbow.x > 0.14f);
            CHECK(std::abs(r.z - elbow.z) < 0.095f);
            continue;
        }
        const auto free = grip(rest, LeftHand) - grip(rest, RightHand);
        CHECK(free.x > 0.107f);
        CHECK(free.x < 0.17f);
        CHECK(std::abs(free.y) < 0.10f);
        const auto draw = animate(rig, Pose::RangedAttack, 0.51, 1);
        const auto shaft = grip(draw, LeftHand) - grip(draw, RightHand);
        CHECK(shaft.x > 0.265f);
        CHECK(std::abs(shaft.y) < 0.045f);
        CHECK(std::abs(shaft.z) < 0.045f);
        const auto limb = Vec3(draw[LeftHand] * Vec4(0.921f, 0, 0.389f, 0));
        CHECK(limb.z > 0.98f);
    }
}
TEST_CASE("Actor: bind every installed standing group" *
          doctest::skip(!test::hasData() || test::environment("MM6R_TEST_WORLD_3D") != "1")) {
    REQUIRE(test::dataPath());
    auto catalog = AssetCatalog::open(*test::dataPath());
    REQUIRE(catalog.ok());
    auto rules = mm6r::rules::loadStreetRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images", rules.value().sexOfKind);
    const auto& c = catalog.value();
    std::size_t inspected = 0, rigged = 0, dressed = 0;
    std::array<int, static_cast<std::size_t>(Body::Count)> bodies{};
    for (const auto& kind : c.monsters().entries()) {
        ++inspected;
        CAPTURE(inspected);
        const auto group = c.frames().findGroup(kind.sprite(Pose::Standing));
        REQUIRE(group);
        const auto& frame = c.frames().group(*group).front();
        SpriteViews views;
        for (int i = 0; i < (frame.singleImage() ? 1 : 5); ++i) {
            const auto dir = frame.view(i);
            auto picture = c.sprite(dir.sprite, frame.paletteId);
            if (picture)
                views[i] = std::move(picture).value();
        }
        const auto body = c.residents().body(*group);
        const auto costume = c.residents().costume(*group);
        auto actor = bindActor(views, body, c.residents().variant(*group), &c.residents(), costume);
        const bool fitted = actor.rig.body == Body::Human || actor.rig.body == Body::Skirt;
        const bool resident = fitted && costume.style == Outfit::Resident;
        if (fitted && !resident) {
            ++dressed;
            CHECK(costume.rank < 3);
        }
        CHECK(resident == mm6r::rules::isStreetKind(rules.value(), static_cast<int>(inspected)));
        const auto bound = valid(actor);
        CHECK(bound);
        if (bound) {
            ++rigged;
            ++bodies[static_cast<std::size_t>(actor.rig.body)];
        }
    }
    std::cout << "Actor catalog " << rigged << "/" << inspected << " forms";
    for (int n : bodies)
        std::cout << " " << n;
    std::cout << std::endl;
    CHECK(rigged > 0);
    for (auto body :
         {Body::Human, Body::Skirt, Body::Spider, Body::Bat, Body::Rat, Body::Cobra, Body::Drake}) {
        CAPTURE(static_cast<int>(body));
        CHECK(bodies[static_cast<std::size_t>(body)] > 0);
    }
    CHECK(bodies[static_cast<std::size_t>(Body::Drake)] == 12);
    CHECK(bodies[static_cast<std::size_t>(Body::Serpent)] == 3);
    CHECK(bodies[static_cast<std::size_t>(Body::Hydra)] == 3);
    CHECK(bodies[static_cast<std::size_t>(Body::Cockatrice)] == 3);
    CHECK(bodies[static_cast<std::size_t>(Body::Undead)] == 9);
    CHECK(bodies[static_cast<std::size_t>(Body::Feral)] == 18);
    CHECK(bodies[static_cast<std::size_t>(Body::Elemental)] == 18);
    CHECK(bodies[static_cast<std::size_t>(Body::Fiend)] == 16);
    CHECK(bodies[static_cast<std::size_t>(Body::Construct)] == 4);
    CHECK(bodies[static_cast<std::size_t>(Body::Aberration)] == 6);
    for (auto body : {Body::Upright, Body::FourFeet, Body::Wings, Body::Segmented})
        CHECK(bodies[static_cast<std::size_t>(body)] == 0);
    CHECK(dressed == 60);
}
} // namespace
