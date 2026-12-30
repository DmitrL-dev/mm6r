#include "mm6r/assets/surface.h"
#include "mm6r/game/exposure.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

TEST_CASE("Surface: tangent relief and material properties stay in range") {
    CHECK(surfaceMap({}, false, false).empty());
    core::Image flat(17, 9);
    std::ranges::fill(flat.pixels(), core::Rgba8{97, 104, 83, 255});
    auto terrain = surfaceMap(flat, true, false);
    REQUIRE(terrain.width() == 17);
    CHECK(terrain.height() == 9);
    CHECK(terrain.at(0, 0).r == 128);
    CHECK(terrain.at(0, 0).g == 128);
    CHECK(terrain.at(0, 0).b > 155);
    CHECK(terrain.at(0, 0).a == 1);
    flat.at(0, 0) = {255, 255, 255, 255};
    CHECK(surfaceMap(flat, false, false).at(16, 0).r != 128);
    const auto trim = surfaceMap(trimAtlas(), false, true);
    CHECK(std::ranges::any_of(trim.pixels(), [](auto c) { return c.a > 170 && c.b < 120; }));
    CHECK(std::ranges::all_of(trim.pixels(), [](auto c) { return c.a > 0 && c.b > 0; }));
}

TEST_CASE("Surface: authored street materials respect scale, atlas boundaries and transparency") {
    ArchitectureArt art;
    core::Image base(128, 256);
    std::ranges::fill(base.pixels(), core::Rgba8{96, 80, 72, 255});
    CHECK(streetMap(StreetFinish::Door, base, art).empty());
    art.detail = core::Image(128, 128);
    art.street = core::Image(128, 128);
    std::ranges::fill(art.detail.pixels(), core::Rgba8{104, 80, 56, 255});
    for (u32 y = 0; y < 128; ++y) {
        for (u32 x = 0; x < 128; ++x) {
            art.street.at(x, y) = y >= 64  ? core::Rgba8{102, 90, 82, 255}
                                  : x < 64 ? core::Rgba8{154, 53, 22, 255}
                                           : core::Rgba8{28, 66, 153, 255};
        }
    }
    for (auto kind : {StreetFinish::Door, StreetFinish::Window, StreetFinish::Timber, StreetFinish::Masonry,
                      StreetFinish::Roof, StreetFinish::Paving, StreetFinish::Plaster, StreetFinish::Beam}) {
        auto tile = streetMap(kind, base, art);
        REQUIRE(!tile.empty());
        CHECK(tile.width() * 2 == tile.height());
        CHECK(std::ranges::all_of(tile.pixels(), [](auto p) { return p.a == 255; }));
        const auto middle = tile.at(tile.width() / 2, tile.height() / 3);
        if (kind == StreetFinish::Door)
            CHECK(middle.r > middle.b);
        if (kind == StreetFinish::Window)
            CHECK(middle.b > middle.r);
    }
    base.at(0, 0).a = 0;
    CHECK(streetMap(StreetFinish::Door, base, art).empty());
    CHECK(streetMap(StreetFinish::Door, {}, art).empty());
}

TEST_CASE("Surface: projecting trim respects sector, moving walls and water") {
    WorldMesh mesh;
    auto& b = mesh.batches.emplace_back();
    b.texture = "wall";
    b.vertices = {{0, 0, 0}, {480, 0, 0}, {480, 0, 320}, {0, 0, 320}};
    for (auto& v : b.vertices) {
        v.ny = -1;
        v.sector = 4;
    }
    b.lines = {0, 1, 1, 2, 2, 3, 3, 0};
    b.indices = {0, 1, 2, 0, 2, 3};
    b.sectors.push_back({3, 0, 6, 0, 8});
    mesh.faces.push_back({0, 0, 4});
    std::array<data::DlvDoor, 1> doors;
    doors.front().faces = {0};
    CHECK(addArchitecture(mesh, doors) == 0);
    b.water = true;
    CHECK(addArchitecture(mesh) == 0);
    b.water = false;
    const auto count = addArchitecture(mesh);
    REQUIRE(count > 0);
    REQUIRE(mesh.batches.size() == 2);
    const auto& trim = mesh.batches.back();
    CHECK(trim.texture == kTrimTexture);
    REQUIRE(trim.sectors.size() == 1);
    CHECK(trim.sectors[0].sector == 3);
    CHECK(trim.indices.size() == 3 * count);
    CHECK(*std::ranges::max_element(trim.indices) < trim.vertices.size());
    // Every edge must have a partner, including the return to the wall.
    using Position = std::array<float, 3>;
    std::map<std::pair<Position, Position>, int> balance;
    for (std::size_t i = 0; i < trim.indices.size(); ++i) {
        const auto& a = trim.vertices[trim.indices[i]];
        const auto& b = trim.vertices[trim.indices[(i / 3) * 3 + (i + 1) % 3]];
        const Position p{a.x, a.y, a.z}, q{b.x, b.y, b.z};
        ++balance[{p, q}];
        --balance[{q, p}];
    }
    CHECK(std::ranges::all_of(balance, [](const auto& e) { return e.second == 0; }));
    // The jamb at the right edge must leave the adjoining doorway clear,
    // including the wider capital and foot.
    CHECK(
        std::ranges::any_of(trim.vertices, [](const auto& v) { return v.x > 450 && v.z > 30 && v.z < 290; }));
    CHECK(std::ranges::all_of(
        trim.vertices, [](const auto& v) { return v.x >= 0 && v.x <= 480 && v.z >= 0 && v.z <= 320; }));
    CHECK(std::ranges::any_of(trim.vertices, [](const auto& v) { return v.y < -1; }));
    CHECK(std::ranges::all_of(trim.vertices, [](const auto& v) {
        return v.sector == 4 && v.y <= 0.1f && std::isfinite(v.nx + v.ny + v.nz);
    }));
    CHECK(addArchitecture(mesh) == 0);
}

TEST_CASE("Surface: an irregular interactive outline is left unobstructed") {
    WorldMesh mesh;
    auto& b = mesh.batches.emplace_back();
    b.vertices = {{0, 0, 0}, {256, 0, 0}, {256, 0, 180}, {128, 0, 256}, {0, 0, 180}};
    for (auto& v : b.vertices) {
        v.ny = -1;
    }
    b.lines = {0, 1, 1, 2, 2, 3, 3, 4, 4, 0};
    b.indices = {0, 1, 2, 0, 2, 3, 0, 3, 4};
    b.sectors.push_back({0, 0, 9, 0, 10});
    b.clickableFaces.push_back(0);
    REQUIRE(addArchitecture(mesh) == 0);
    b.clickableFaces.clear();
    CHECK(addArchitecture(mesh) > 0);
}

void exteriorFace(WorldMesh& mesh, std::vector<Vec3> corners, Vec3 normal, bool clickable = false) {
    auto& b = mesh.batches.emplace_back();
    b.texture = "facade";
    if (clickable) {
        b.clickableFaces.push_back(0);
    }
    const auto n = static_cast<u32>(corners.size());
    for (u32 i = 0; i < n; ++i) {
        const auto p = corners[i];
        b.vertices.push_back({p.x, p.y, p.z, 0, 0, 0, normal.x, normal.y, normal.z});
        b.lines.insert(b.lines.end(), {i, (i + 1) % n});
        if (i >= 2) {
            b.indices.insert(b.indices.end(), {0, i - 1, i});
        }
    }
    b.sectors.push_back({0, 0, static_cast<u32>(b.indices.size()), 0, 2 * n});
}

TEST_CASE("Surface: exterior frames, gables and roof courses stay on their own faces") {
    const auto exterior = [](std::vector<Vec3> corners, Vec3 normal, bool clickable = false) {
        WorldMesh mesh;
        exteriorFace(mesh, corners, normal, clickable);
        const auto count = addArchitecture(mesh);
        REQUIRE(count > 0);
        REQUIRE(mesh.batches.size() == 2);
        CHECK(mesh.batches.front().vertices.size() == corners.size());
        return std::move(mesh.batches.back());
    };
    const auto wall = exterior({{0, 0, 0}, {520, 0, 0}, {520, 0, 280}, {0, 0, 280}}, {0, -1, 0});
    CHECK(std::ranges::all_of(wall.vertices, [](const auto& v) {
        return v.x >= 0 && v.x <= 520 && v.z >= 0 && v.z <= 280 && v.y <= 0;
    }));
    // No post or diagonal spanning the middle of the facade.
    for (std::size_t i = 0; i < wall.indices.size(); i += 3) {
        const auto& a = wall.vertices[wall.indices[i]];
        const auto& b = wall.vertices[wall.indices[i + 1]];
        const auto& c = wall.vertices[wall.indices[i + 2]];
        const bool clear = std::max({a.z, b.z, c.z}) <= 25 || std::min({a.z, b.z, c.z}) >= 244 ||
                           std::max({a.x, b.x, c.x}) <= 125 || std::min({a.x, b.x, c.x}) >= 395;
        CHECK(clear);
    }
    CHECK(std::ranges::any_of(wall.vertices, [](const auto& v) { return v.x < 30 && v.y < -17; }));
    CHECK(std::ranges::any_of(wall.vertices, [](const auto& v) { return v.x > 490 && v.y < -17; }));
    CHECK(std::ranges::any_of(wall.vertices,
                              [](const auto& v) { return v.x > 48 && v.x < 124 && v.z > 215 && v.y < -6; }));

    // Leave the threshold and arch clear on clickable entrances, even
    // when the top edge is split or the texture covers multiple bays.
    for (float width : {128.0f, 256.0f}) {
        const auto panel = exterior(
            {{0, 0, 0}, {width, 0, 0}, {width, 0, 256}, {width / 2, 0, 256}, {0, 0, 256}}, {0, -1, 0}, true);
        for (float edge : {0.0f, width}) {
            CHECK(std::ranges::any_of(panel.vertices, [edge](const auto& v) {
                return std::abs(v.x - edge) < 18 && v.y < -7 && v.z > 16 && v.z < 240 && v.v > 1;
            }));
        }
        // Entry trim uses the same wood strip on the next atlas repeat.
        CHECK(std::ranges::all_of(panel.vertices, [](const auto& p) {
            return p.v < 1 || (p.v > 1.125f && p.v < 1.25f && p.z >= 14);
        }));
        CHECK(std::ranges::all_of(panel.vertices, [width](const auto& v) {
            return v.x >= 0 && v.x <= width && v.z >= 0 && v.z <= 256;
        }));
        for (std::size_t i = 0; i < panel.indices.size(); i += 3) {
            const auto& a = panel.vertices[panel.indices[i]];
            const auto& b = panel.vertices[panel.indices[i + 1]];
            const auto& c = panel.vertices[panel.indices[i + 2]];
            CHECK((a.v > 1) == (b.v > 1));
            CHECK((a.v > 1) == (c.v > 1));
            const bool clear = std::min({a.z, b.z, c.z}) >= 240 || std::max({a.x, b.x, c.x}) <= 18 ||
                               std::min({a.x, b.x, c.x}) >= width - 18;
            REQUIRE(clear);
        }
    }
    // A non-interactive wall of the same dimensions retains its stone plinth.
    const auto masonry = exterior({{0, 0, 0}, {256, 0, 0}, {256, 0, 256}, {0, 0, 256}}, {0, -1, 0});
    CHECK(std::ranges::all_of(masonry.vertices, [](const auto& p) { return p.v < 1; }));
    const auto sign = exterior({{0, 0, 0}, {448, 0, 0}, {448, 0, 256}, {0, 0, 256}}, {0, -1, 0}, true);
    CHECK(std::ranges::all_of(sign.vertices, [](const auto& p) { return p.v < 1; }));
    CHECK(std::ranges::any_of(masonry.vertices,
                              [](const auto& v) { return v.x == 0 && v.z < 20 && v.y < -5; }));

    // A gable with a split bottom edge still gets its king post.
    const auto gable = exterior({{0, 0, 0}, {256, 0, 0}, {512, 0, 0}, {256, 0, 144}}, {0, -1, 0});
    CHECK(std::ranges::any_of(
        gable.vertices, [](const auto& v) { return std::abs(v.x - 256) < 14 && v.z > 85 && v.y < -8; }));
    const auto offset = exterior({{0, 0, 0}, {512, 0, 0}, {512, 0, 16}, {256, 0, 144}}, {0, -1, 0});
    CHECK(std::ranges::any_of(
        offset.vertices, [](const auto& v) { return std::abs(v.x - 256) < 14 && v.z > 85 && v.y < -8; }));
    const auto roof =
        exterior({{0, 0, 0}, {512, 0, 0}, {512, 384, 128}, {0, 384, 128}}, {0, -0.31622777f, 0.9486833f});
    CHECK(std::ranges::any_of(
        roof.vertices, [](const auto& v) { return v.y > 90 && v.y < 290 && v.z > v.y / 3 + 1 && v.x < 8; }));
}

TEST_CASE("Surface: a raised roof and a projecting canopy need matching slopes over a real entrance") {
    const Vec3 front(0.6f, -0.8f, 0), right(0.8f, 0.6f, 0), up(0, 0, 1), origin(500, -600, 0);
    const auto p = [&](float x, float y, float z) { return origin + x * right + y * front + z * up; };
    WorldMesh mesh;
    exteriorFace(mesh, {p(-128, 0, 0), p(128, 0, 0), p(128, 0, 256), p(-128, 0, 256)}, front, true);
    exteriorFace(mesh, {p(-256, 0, 256), p(256, 0, 256), p(256, 0, 272), p(0, 0, 384)}, front);
    for (float sign : {-1.0f, 1.0f}) {
        const float lip = sign < 0 ? 256 : 272;
        exteriorFace(
            mesh,
            {p(sign * 256, 0, lip), p(sign * 256, -800, lip), p(0, -800, 384), p(0, -300, 384), p(0, 0, 384)},
            glm::normalize(up + right * (sign * (384 - lip) / 256)));
    }
    bool building = false, sheltered = false;
    SUBCASE("A gate at the gable end") {
        building = true;
    }
    SUBCASE("An existing canopy") {
        building = sheltered = true;
        exteriorFace(mesh, {p(-200, 0, 256), p(200, 0, 256), p(200, 224, 256), p(-200, 224, 256)}, -up);
    }
    SUBCASE("One ramp") {
        mesh.batches.pop_back();
    }
    SUBCASE("Two unrelated slopes") {
        for (auto& v : mesh.batches.back().vertices)
            v.x += 640;
    }
    SUBCASE("A cross wall between two slopes does not close the ridge") {
        for (auto& v : mesh.batches.back().vertices) {
            v.x += 96 * right.x;
            v.y += 96 * right.y;
        }
        exteriorFace(mesh, {p(-96, -400, 260), p(156, -400, 260), p(156, -400, 384), p(-96, -400, 384)},
                     front);
    }
    SUBCASE("Slopes in different sectors") {
        mesh.batches.back().sectors[0].sector = 1;
    }
    SUBCASE("Terrain") {
        mesh.batches.back().terrain = true;
    }
    SUBCASE("No entrance") {
        mesh.batches[0].clickableFaces.clear();
    }
    SUBCASE("Entrance far below the roof") {
        for (auto& v : mesh.batches[0].vertices)
            v.z -= 1200;
    }
    const auto count = mesh.batches.size();
    std::vector<std::array<Vec3, 3>> solids, shelters;
    REQUIRE(addArchitecture(mesh, {}, {}, &solids, &shelters) > 0);
    REQUIRE(mesh.batches.size() == count + 1);
    CHECK(solids.empty() == !building);
    REQUIRE(shelters.size() == (building && !sheltered ? 8u : 0u));
    game::Collider rain, flight;
    for (const auto& tri : shelters) {
        const Vec3 n = glm::cross(tri[1] - tri[0], tri[2] - tri[0]);
        CHECK(n.z > 0);
        rain.addFace(tri, n);
    }
    bool landing = false;
    for (const auto& tri : solids) {
        const Vec3 n = glm::cross(tri[1] - tri[0], tri[2] - tri[0]);
        REQUIRE(glm::length(n) > 0.01f);
        CHECK(glm::normalize(n).z >= -0.001f);
        flight.addFace(tri, n);
        landing |= glm::normalize(n).z > 0.99f && tri[0].z > 464;
    }
    CHECK(landing == building);
    if (!shelters.empty()) {
        // The four overlapping courses span a run of 116. Check both
        // halves at each centre and at the three seams on a rotated door.
        for (float x : {-120.0f, 120.0f}) {
            for (int i = 1; i <= 7; ++i) {
                const auto eye = p(x, i * 14.5f, 160);
                CHECK_FALSE(rain.clear(eye, eye + up * 300.0f));
                CHECK(flight.clear(eye, eye + up * 300.0f));
            }
        }
        CHECK(game::skyExposure(rain, p(0, 58, 160), {}) < 0.5f);
        CHECK(game::skyExposure(rain, p(0, 220, 160), {}) == 1.0f);
    }
    const auto& trim = mesh.batches.back();
    bool stack = false, canopy = false, blocked = false, detached = false;
    for (const auto& v : trim.vertices) {
        const Vec3 relative = Vec3(v.x, v.y, v.z) - origin;
        const float x = std::abs(glm::dot(right, relative)), y = glm::dot(front, relative);
        stack |= v.z > 464;
        detached |= v.z > 464 && (y > 0 || y < -800 || x > 256);
        canopy |= y > 64 && v.z > 240 && x < 192;
        blocked |= y > 0.1f && x < 109 && v.z < 240;
    }
    CHECK(stack == building);
    CHECK(canopy == (building && !sheltered));
    if (!mesh.batches[0].clickableFaces.empty())
        CHECK_FALSE(blocked);
    CHECK_FALSE(detached);
    const auto triangles = solids.size(), cover = shelters.size();
    CHECK(addArchitecture(mesh, {}, {}, &solids, &shelters) == 0);
    CHECK(solids.size() == triangles);
    CHECK(shelters.size() == cover);
}

TEST_CASE("Surface: gallery braces follow existing supports and leave a high central opening") {
    WorldMesh mesh;
    const auto wall = [&](float center, float y, float width, float foot, float head, bool door = false) {
        const float l = center - width / 2, r = center + width / 2;
        exteriorFace(mesh, {{l, y, foot}, {r, y, foot}, {r, y, head}, {l, y, head}}, {0, -1, 0}, door);
    };
    wall(0, 256, 256, 0, 256, true);
    wall(0, -32, 960, 256, 352);
    wall(-464, 0, 32, 0, 256);
    wall(464, 0, 32, 0, 256);
    bool supported = false;
    SUBCASE("Only the end posts") {}
    SUBCASE("A continuous gallery") {
        supported = true;
        wall(-144, 0, 32, 0, 256);
        wall(144, 0, 32, 0, 256);
    }
    REQUIRE(addArchitecture(mesh) > 0);
    const auto& trim = mesh.batches.back();
    const bool rail = std::ranges::any_of(
        trim.vertices, [](const auto& v) { return v.y < -38 && v.z > 300 && std::abs(v.x) < 400; });
    const bool knee = std::ranges::any_of(trim.vertices, [](const auto& v) {
        return v.y < 40 && v.z < 256 && v.z > 180 && std::abs(v.x) > 200 && std::abs(v.x) < 400;
    });
    CHECK(rail == supported);
    CHECK(knee == supported);
    CHECK_FALSE(std::ranges::any_of(
        trim.vertices, [](const auto& v) { return v.z < 190 && std::abs(v.x) < 112 && v.y < 220; }));
}

TEST_CASE("Surface: a lantern on a vaulted hall needs an unoccupied crown and a recessed portal") {
    WorldMesh mesh;
    exteriorFace(mesh, {{-120, 0, 0}, {120, 0, 0}, {120, 0, 240}, {-120, 0, 240}}, {0, -1, 0}, true);
    exteriorFace(mesh, {{-240, 120, 480}, {240, 120, 480}, {240, 1080, 480}, {-240, 1080, 480}}, {0, 0, 1});
    const auto vault = [&](float y, float z, float back, float rise) {
        exteriorFace(mesh, {{-240, y, z}, {240, y, z}, {240, back, z + rise}, {-240, back, z + rise}},
                     glm::normalize(Vec3(0, -rise, back - y)));
    };
    vault(-240, 240, -180, 96);
    vault(-180, 336, -60, 84);
    vault(-60, 420, 120, 60);
    bool complete = false;
    SUBCASE("A series of slopes meeting the crown") {
        complete = true;
    }
    SUBCASE("A gap in the vault") {
        mesh.batches.erase(mesh.batches.begin() + 3);
    }
    SUBCASE("A higher building already occupies the crown") {
        exteriorFace(mesh, {{-144, 600, 480}, {144, 600, 480}, {144, 600, 750}, {-144, 600, 750}},
                     {0, -1, 0});
    }
    SUBCASE("An unrelated door") {
        for (auto& v : mesh.batches.front().vertices)
            v.x -= 510;
    }
    std::vector<std::array<Vec3, 3>> solids;
    REQUIRE(addArchitecture(mesh, {}, {}, &solids) > 0);
    CHECK(solids.empty() == !complete);
    for (const auto& tri : solids) {
        const Vec3 n = glm::cross(tri[1] - tri[0], tri[2] - tri[0]);
        REQUIRE(glm::length(n) > 0.01f);
        CHECK(glm::dot(n, tri[0] - Vec3(0, 600, 480)) > 0);
    }
    const auto& trim = mesh.batches.back();
    CHECK(std::ranges::any_of(trim.vertices, [](const auto& p) {
              return std::abs(p.x) < 205 && p.y > 390 && p.y < 810 && p.z > 800;
          }) == complete);
}

TEST_CASE("Surface: octagonal watch roofs must close over a continuous ring of tall walls") {
    WorldMesh mesh;
    const Vec3 up(0, 0, 1);
    const std::array<Vec3, 8> rim{{{336, -128, 0},
                                   {336, 128, 0},
                                   {128, 336, 0},
                                   {-128, 336, 0},
                                   {-336, 128, 0},
                                   {-336, -128, 0},
                                   {-128, -336, 0},
                                   {128, -336, 0}}};
    for (std::size_t i = 0; i < rim.size(); ++i) {
        const auto a = rim[i], b = rim[(i + 1) % rim.size()];
        const auto out = glm::normalize(glm::cross(b - a, up));
        const auto l = a - out * 32.0f, r = b - out * 32.0f;
        exteriorFace(mesh, {l, r, r + up * 512.0f, l + up * 512.0f}, out);
        exteriorFace(mesh, {a + up * 512.0f, b + up * 512.0f, up * 800.0f},
                     glm::normalize(out * 288.0f + up * glm::dot(a, out)));
    }
    bool closed = false;
    SUBCASE("A complete roof") {
        closed = true;
    }
    SUBCASE("Glazing below the eaves") {
        closed = true;
        auto& front = mesh.batches.front();
        front.texture = "glass";
        for (auto& v : front.vertices) {
            v.u = (v.y + 128) / 128;
            v.v = (512 - v.z) / 256;
        }
    }
    SUBCASE("Missing hip") {
        mesh.batches.pop_back();
    }
    SUBCASE("Only the roof survives") {
        for (std::size_t i = 0; i < mesh.batches.size(); i += 2)
            mesh.batches[i].terrain = true;
    }
    SUBCASE("A lower storey") {
        for (std::size_t i = 0; i < mesh.batches.size(); i += 2)
            for (auto& p : mesh.batches[i].vertices)
                p.z = std::max(236.0f, p.z);
    }
    std::vector<std::array<Vec3, 3>> solids;
    const auto glass = [](std::string_view name) { return name == "glass"; };
    REQUIRE(addArchitecture(mesh, {}, glass, &solids) > 0);
    CHECK(solids.empty() == !closed);
    const auto& trim = mesh.batches.back();
    CHECK(std::ranges::any_of(trim.vertices, [](const auto& p) { return p.z > 880; }) == closed);
    CHECK(std::ranges::all_of(trim.vertices, [](const auto& p) {
        return std::isfinite(p.nx + p.ny + p.nz) && (p.z <= 820 || std::hypot(p.x, p.y) < 72);
    }));
    if (glass(mesh.batches.front().texture)) {
        CHECK_FALSE(std::ranges::any_of(trim.vertices, [](const auto& p) {
            // Beyond the jamb and the mitred return of the adjacent wall.
            return p.x > 314 && p.z < 482 && p.z > 424 && std::abs(p.y) > 20 && std::abs(p.y) < 108;
        }));
    }
}

TEST_CASE("Surface: gate ornaments need a lintel with a capped pier on each side") {
    WorldMesh mesh;
    const Vec3 up(0, 0, 1);
    exteriorFace(mesh, {{-240, -16, 420}, {240, -16, 420}, {240, 16, 420}, {-240, 16, 420}}, up);
    for (float side : {-1.0f, 1.0f}) {
        const float x = side * 288;
        exteriorFace(mesh, {{x - 16, -16, 516}, {x + 16, -16, 516}, {x + 16, 16, 516}, {x - 16, 16, 516}},
                     up);
        exteriorFace(mesh, {{x - 16, -48, 0}, {x + 16, -48, 0}, {x + 16, -48, 420}, {x - 16, -48, 420}},
                     {0, -1, 0});
        exteriorFace(mesh, {{x - 16, -48, 420}, {x + 16, -48, 420}, {x + 16, -16, 516}, {x - 16, -16, 516}},
                     glm::normalize(Vec3(0, -3, 1)));
    }
    bool paired = false;
    SUBCASE("Both piers in place") {
        paired = true;
    }
    SUBCASE("A single pier") {
        mesh.batches.resize(4);
    }
    SUBCASE("Unconnected piers") {
        mesh.batches.erase(mesh.batches.begin());
    }
    SUBCASE("Three floating decks") {
        mesh.batches.erase(mesh.batches.begin() + 5, mesh.batches.end());
        mesh.batches.erase(mesh.batches.begin() + 2, mesh.batches.begin() + 4);
    }
    const auto count = addArchitecture(mesh);
    if (count == 0) {
        CHECK_FALSE(paired);
        return;
    }
    const auto& trim = mesh.batches.back();
    for (float side : {-1.0f, 1.0f})
        CHECK(std::ranges::any_of(trim.vertices,
                                  [&](const auto& p) { return p.x * side > 240 && p.z > 540; }) == paired);
    CHECK_FALSE(
        std::ranges::any_of(trim.vertices, [](const auto& p) { return std::abs(p.x) < 205 && p.z < 360; }));
}
} // namespace

TEST_CASE("Surface: facade relief keeps the source aspect and excludes animated and transparent art") {
    using namespace mm6r;
    using namespace mm6r::assets;
    core::Image base(64, 128), atlas(32, 32);
    std::ranges::fill(base.pixels(), core::Rgba8{161, 132, 111, 255});
    std::ranges::fill(atlas.pixels(), core::Rgba8{82, 89, 107, 255});
    MeshBatch wall;
    wall.vertices.resize(4);
    for (auto& v : wall.vertices)
        v.ny = -1;
    CHECK(facadeMap(wall, base, {}).empty());
    const auto finish = facadeMap(wall, base, atlas);
    CHECK(finish.width() > base.width());
    CHECK(finish.height() == 2 * finish.width());
    wall.terrain = true;
    CHECK(facadeMap(wall, base, atlas).empty());
    wall.terrain = false;
    wall.animation.emplace_back();
    CHECK(facadeMap(wall, base, atlas).empty());
    wall.animation.clear();
    base.at(1, 1).a = 0;
    CHECK(facadeMap(wall, base, atlas).empty());
}

TEST_CASE("Surface: paving moves whole flat cells between distinct nearby entrances") {
    using namespace mm6r;
    using namespace mm6r::assets;
    WorldMesh mesh;
    auto& walls = mesh.batches.emplace_back();
    const auto entrance = [&](float x, float facing, float height) {
        const auto i = static_cast<u32>(walls.vertices.size());
        walls.clickableFaces.push_back(i);
        for (auto [y, z] : {std::pair{-64.0f, 0.0f}, {64.0f, 0.0f}, {64.0f, height}, {-64.0f, height}}) {
            walls.vertices.push_back({x, y, z, 0, 0, 0, facing, 0, 0});
        }
        walls.lines.insert(walls.lines.end(), {i, i + 1, i + 1, i + 2, i + 2, i + 3, i + 3, i});
    };
    MeshBatch ground;
    ground.terrain = true;
    const auto cell = [&](float x, float y, float rise) {
        const auto i = static_cast<u32>(ground.vertices.size());
        ground.vertices.insert(
            ground.vertices.end(),
            {{x - 256, y + 256, 0}, {x + 256, y + 256, 0}, {x + 256, y - 256, rise}, {x - 256, y - 256, 0}});
        ground.indices.insert(ground.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
    };
    cell(0, 0, 0);
    cell(0, 512, 32);  // sloping
    cell(0, 4096, 0);  // far from town
    cell(-1024, 0, 0); // behind the west entrance
    ground.sectors.push_back({0, 0, static_cast<u32>(ground.indices.size()), 0, 0});
    std::vector<u32> order;
    entrance(-512, 1, 256);
    entrance(-512, 1, 256); // duplicate face
    entrance(512, -1, 64);  // sign
    CHECK(partitionPaving(mesh, ground, order) == 0);
    entrance(512, -1, 256);
    REQUIRE(partitionPaving(mesh, ground, order) == 6);
    REQUIRE(order.size() == ground.indices.size());
    CHECK(std::equal(order.end() - 6, order.end(), ground.indices.begin()));
    CHECK(std::ranges::is_permutation(order, ground.indices));
    ground.water = true;
    CHECK(partitionPaving(mesh, ground, order) == 0);
    ground.water = false;
    ground.colorKey = true;
    CHECK(partitionPaving(mesh, ground, order) == 0);
    ground.colorKey = false;
    ground.animation.emplace_back();
    CHECK(partitionPaving(mesh, ground, order) == 0);
}

WorldMesh timberWall(float columns, bool mirrored = false) {
    WorldMesh mesh;
    const float w = columns * 128;
    exteriorFace(mesh, {{0, 0, 0}, {w, 0, 0}, {w, 0, 256}, {0, 0, 256}}, {0, -1, 0});
    auto& wall = mesh.batches.front();
    wall.texture = "oak-panel";
    for (auto& p : wall.vertices) {
        p.u = mirrored ? columns - p.x / 128 : p.x / 128;
        p.v = 1 - p.z / 256;
    }
    return mesh;
}

std::size_t fitTimber(WorldMesh& mesh, std::span<const DoorPanel> entrances = {},
                      std::span<const u8> heights = {}) {
    const auto timber = [](std::string_view name) { return name == "oak-panel"; };
    return addArchitecture(mesh, {}, {}, nullptr, nullptr, {timber, entrances, heights});
}

TEST_CASE("Surface: narrow timber bays follow the painted brace and stand on a stone sill") {
    for (bool mirrored : {false, true}) {
        CAPTURE(mirrored);
        auto mesh = timberWall(1, mirrored);
        const auto count = fitTimber(mesh);
        REQUIRE(mesh.batches.size() == 2);
        const auto& trim = mesh.batches.back();
        REQUIRE(trim.texture == kTrimTexture);
        CHECK(count <= 148);
        CHECK(std::ranges::all_of(trim.vertices, [](const auto& p) {
            return p.x >= 0 && p.x <= 128 && p.z >= 0 && p.z <= 256 && p.y <= 0 && p.y >= -16;
        }));
        CHECK(std::ranges::any_of(
            trim.vertices, [](const auto& p) { return p.v < .125f && p.z > 24 && p.z < 36 && p.y < -7; }));
        bool diagonal = false;
        for (std::size_t i = 0; i < trim.indices.size(); ++i) {
            const auto& a = trim.vertices.at(trim.indices[i]);
            const auto& b = trim.vertices.at(trim.indices[i / 3 * 3 + (i + 1) % 3]);
            if (std::abs(a.x - b.x) < 80 || a.y > -5 || b.y > -5 || a.v < .125f || a.v >= .25f)
                continue;
            const float x = (a.x + b.x) * .5f;
            const float u = mirrored ? 1 - x / 128 : x / 128;
            const float height = 256 * (1 - (.61f - .53f * u));
            if (std::abs((a.z + b.z) * .5f - height) < 12 &&
                (a.x - b.x) * (a.z - b.z) * (mirrored ? -1 : 1) > 6400)
                diagonal = true;
        }
        CHECK(diagonal);
        CHECK(fitTimber(mesh) == 0);
    }
}

TEST_CASE("Surface: the coping and head cover the open joints even on the smallest timber bay") {
    for (float width : {112.f, 256.f}) {
        for (float height : {192.f, 320.f}) {
            CAPTURE(width);
            CAPTURE(height);
            auto wall = timberWall(1);
            for (auto& p : wall.batches.front().vertices) {
                p.x *= width / 128;
                p.z *= height / 256;
            }
            REQUIRE(fitTimber(wall) > 0);
            const float sill = .132f * height;
            bool drip = false, foot = false;
            int shoulders = 0;
            for (const auto& p : wall.batches.back().vertices) {
                if ((p.nz > .999f && std::abs(p.z - (sill - 4)) < .01f) ||
                    (p.nz < -.999f && std::abs(p.z - sill) < .01f))
                    FAIL("Hidden horizontal face at the coping");
                drip |= p.nz > .999f && std::abs(p.z - sill) < .01f && p.y < -8;
                foot |= p.nz < -.97f && p.ny > .1f && p.z < .82f * height;
                // Every corner of the bracket end must be inside the bevelled head plate.
                if (p.y > -11 || p.y < -15.4f || p.z < .94f * height || p.z > .945f * height)
                    continue;
                const float bevel = (-p.y / 15.5f - .64f) / .36f;
                if (p.x <= .35f || p.x >= width - .35f || p.z <= height * (.931f + .0345f * .29f * bevel))
                    FAIL("Uncovered bracket end");
                if (p.nz > .97f)
                    FAIL("Hidden bracket cap");
                shoulders |= p.x < width / 2 ? 1 : 2;
            }
            CHECK(shoulders == 3);
            CHECK(drip);
            CHECK(foot);
        }
    }
}

TEST_CASE("Surface: timber head plates fit under the original sloping stable eaves") {
    auto wall = timberWall(3, true);
    // The soffit drops eight units across sixteen. The third bay is uncovered.
    exteriorFace(wall, {{-16, -16, 248}, {0, 0, 256}, {128, 0, 256}, {256, 0, 256}, {256, -16, 248}},
                 glm::normalize(Vec3(0, .5f, -1)));
    REQUIRE(fitTimber(wall) > 0);
    unsigned plates = 0;
    bool bracket = false, seat = false;
    for (const auto& p : wall.batches.back().vertices) {
        if (p.x < 256 && p.z > 256 + .5f * p.y + .01f)
            FAIL("Timber breaks through the soffit");
        if (p.y < -15.4f && p.z > 245) {
            if (p.x > 256)
                CHECK(p.z > 253);
            plates |= p.x < 128 ? 1u : p.x < 256 ? 2u : 4u;
        }
        // The bracket ends at z = 241.9, just inside the outer bevel.
        seat |= p.x < 8 && p.y < -15.4f && p.z > 238 && p.z < 241;
        bracket |= p.x < 8 && p.y < -14 && p.y > -15.4f && p.z > 241 && p.z < 242;
    }
    CHECK(plates == 7u);
    CHECK(bracket);
    CHECK(seat);
}

TEST_CASE("Surface: repeated timber bays share posts and leave entrances clear") {
    auto wall = timberWall(1);
    const auto single = fitTimber(wall);
    REQUIRE(single > 0);
    auto pair = timberWall(2, true);
    const auto joined = fitTimber(pair);
    CHECK(joined > single);
    CHECK(joined < single * 2);
    CHECK(joined <= 274);
    // The central bracket spans the narrow split between two head plates.
    CHECK(std::ranges::any_of(pair.batches.back().vertices, [](const auto& p) {
        return std::abs(p.x - 128) < 6 && p.nz > .97f && p.ny < -.1f && p.z > 240;
    }));
    auto split = timberWall(1);
    split.batches.push_back(timberWall(1, true).batches.front());
    for (auto& p : split.batches.back().vertices)
        p.x += 128;
    CHECK(fitTimber(split) == joined);
    auto duplicate = timberWall(1);
    duplicate.batches.push_back(timberWall(1).batches.front());
    CHECK(fitTimber(duplicate) == single);

    auto panel = timberWall(2);
    const std::array doors{DoorPanel{{192, 1, 112}, {0, -1, 0}, 80, 224}};
    CHECK(fitTimber(panel, doors) == single);
    CHECK(std::ranges::all_of(panel.batches.back().vertices, [](const auto& p) { return p.x <= 128; }));
    for (std::string_view test : {"clickable", "crop", "skew", "indoor", "other finish"}) {
        CAPTURE(test);
        auto mesh = timberWall(test == "crop" ? .75f : 1.f);
        auto& batch = mesh.batches.front();
        if (test == "clickable")
            batch.clickableFaces.push_back(0);
        else if (test == "skew")
            batch.vertices[0].v -= .25f;
        else if (test == "indoor")
            mesh.faces.push_back({0, 0, 4});
        else if (test == "other finish")
            batch.texture = "lime";
        auto plain = mesh;
        CHECK(fitTimber(mesh) == addArchitecture(plain));
    }
}

TEST_CASE("Surface: hinged shutters fold only onto a full unobstructed neighbouring bay") {
    WorldMesh mesh;
    const auto bay = [&](float x, bool glazed, bool reverse) {
        auto wall = timberWall(1, reverse);
        auto& panel = wall.batches.front();
        for (auto& v : panel.vertices)
            v.x += x;
        if (glazed)
            panel.texture = "glass";
        mesh.batches.push_back(std::move(panel));
    };
    bay(0, true, true);
    bay(256, true, false);
    bay(128, false, true);
    std::vector<DoorPanel> doors;
    unsigned expected = 3;
    SUBCASE("Both sides of one post bay") {}
    SUBCASE("A playable doorway replaces the support") {
        doors.push_back({{192, 0, 112}, {0, -1, 0}, 80, 224});
        expected = 0;
    }
    SUBCASE("A room door on a window") {
        doors.push_back({{64, 0, 112}, {0, -1, 0}, 80, 224});
        expected = 2;
    }
    SUBCASE("A clickable window") {
        mesh.batches[1].clickableFaces.push_back(0);
        expected = 1;
    }
    SUBCASE("A projecting sign") {
        exteriorFace(mesh, {{143, -12, 135}, {143, -64, 135}, {143, -64, 156}, {143, -12, 156}}, {-1, 0, 0});
        expected = 2;
    }
    SUBCASE("An incomplete window") {
        for (auto& v : mesh.batches[0].vertices)
            v.v *= .91f;
        expected = 2;
    }
    SUBCASE("An offset support") {
        for (auto& v : mesh.batches[2].vertices)
            v.y += 2;
        expected = 0;
    }
    SUBCASE("Two windows without a supporting panel") {
        mesh.batches.pop_back();
        expected = 0;
    }
    std::vector<std::array<Vec3, 3>> solids, rain;
    const auto timber = [](auto name) { return name == "oak-panel"; };
    const auto glass = [](auto name) { return name == "glass"; };
    REQUIRE(addArchitecture(mesh, {}, glass, &solids, &rain, {timber, doors, {}}) > 0);
    CHECK(solids.empty());
    CHECK(rain.empty());
    unsigned boards = 0, hardware = 0;
    for (const auto& v : mesh.batches.back().vertices) {
        if (v.y >= -17 || std::abs(v.nx) > .99f || std::abs(v.x - 143) < 8)
            continue;
        if (v.x < 116 || v.x > 268 || std::abs(v.x - 192) < 12 || v.y <= -25 || v.z < 97 || v.z >= 218)
            FAIL("Leaf crosses glass, its neighbour or a roof bracket");
        (v.y < -21 ? hardware : boards) |= v.x < 192 ? 1u : 2u;
    }
    CHECK(boards == expected);
    CHECK(hardware == expected);
}

TEST_CASE("Surface: footings reach the low side of sloping ground but spare the upper storey") {
    std::vector<u8> heights(128 * 128, 3);
    for (int row = 0; row < 128; ++row)
        heights[row * 128 + 65] = 7;
    auto wall = timberWall(1);
    for (auto& p : wall.batches.front().vertices) {
        p.v *= 2;
        p.z = 128 + 2 * p.z;
    }
    REQUIRE(fitTimber(wall, {}, heights) > 0);
    const auto& trim = wall.batches.back();
    CHECK(std::ranges::any_of(trim.vertices,
                              [](const auto& p) { return p.v < .125f && p.x < 8 && p.z <= 97 && p.y < -5; }));
    CHECK(std::ranges::none_of(trim.vertices,
                               [](const auto& p) { return p.z < 95 || (p.z > 384 && p.v < .125f); }));
}

TEST_CASE("Surface: a two-storey six-bay timber wall keeps the floor over an added entrance") {
    // The long wall at the keep has a T-junction halfway up one edge.
    WorldMesh wall;
    exteriorFace(wall, {{0, 0, 512}, {0, 0, 256}, {0, 0, 0}, {768, 0, 0}, {768, 0, 512}}, {0, -1, 0});
    auto& face = wall.batches.front();
    face.texture = "oak-panel";
    for (auto& p : face.vertices) {
        p.u = p.x / 128;
        p.v = 2 - p.z / 256;
    }
    auto row = timberWall(6);
    auto pair = timberWall(2);
    const auto full = fitTimber(row), two = fitTimber(pair);
    REQUIRE(full > 2 * two);
    const std::array entrance{DoorPanel{{384, 0, 122}, {0, -1, 0}, 144, 244}};
    REQUIRE(fitTimber(wall, entrance) == full + 2 * two);
    const auto& trim = wall.batches.back();
    unsigned lower = 0, upper = 0;
    for (const auto& p : trim.vertices) {
        REQUIRE(p.x >= 0);
        REQUIRE(p.x < 768);
        if (p.z < 256)
            lower |= 1u << static_cast<unsigned>(p.x / 128);
        else
            upper |= 1u << static_cast<unsigned>(p.x / 128);
    }
    CHECK(lower == 0b110011u);
    CHECK(upper == 0b111111u);
    // An edge crossing the opening could have both endpoints outside it.
    for (std::size_t i = 0; i < trim.indices.size(); i += 3) {
        const auto& a = trim.vertices.at(trim.indices[i]);
        const auto& b = trim.vertices.at(trim.indices[i + 1]);
        const auto& c = trim.vertices.at(trim.indices[i + 2]);
        if (std::min({a.z, b.z, c.z}) < 256 && std::max({a.x, b.x, c.x}) > 256 &&
            std::min({a.x, b.x, c.x}) < 512)
            FAIL("Lower timber crosses the entrance");
    }
}

TEST_CASE("Surface: a split hip eave spans only two bearing timber bays") {
    const Vec3 front(.6f, -.8f, 0), across(.8f, .6f, 0), up(0, 0, 1);
    const auto at = [&](float x, float y, float z) { return across * (x - 256) + front * y + up * z; };
    // Split lower edge and repeated apex, as found in the outdoor outlines.
    std::vector<Vec3> slope{at(512, 0, 256), at(256, -256, 384), at(256, -256, 384),
                            at(0, 0, 256),   at(128, 0, 256),    at(384, 0, 256)};
    std::vector<DoorPanel> added;
    bool supported = false, second = true;
    SUBCASE("Door and window between the posts") {
        supported = true;
    }
    SUBCASE("Five corners including a single apex") {
        slope.erase(slope.begin() + 1);
        supported = true;
    }
    SUBCASE("Four subdivisions and a tripled apex") {
        slope.insert(slope.begin() + 1, at(256, -256, 384));
        slope.insert(slope.end() - 1, at(256, 0, 256));
        supported = true;
    }
    SUBCASE("Four subdivisions instead of three") {
        slope.insert(slope.end() - 1, at(256, 0, 256));
        supported = true;
    }
    SUBCASE("A bearing bay was replaced by an entrance") {
        added.push_back({at(64, 0, 112), front, 80, 224});
    }
    SUBCASE("Roof without its right post") {
        second = false;
    }
    SUBCASE("Broken lower edge") {
        slope.back().z += 24;
    }
    SUBCASE("A detached roof above a second storey") {
        for (auto& p : slope)
            p.z += 256;
    }
    WorldMesh mesh;
    exteriorFace(mesh, slope, glm::normalize(up + .5f * front));
    auto plain = mesh;
    const auto oldRoof = addArchitecture(plain);
    for (int i = 0; i < 4; ++i) {
        if (i == 3 && !second)
            continue;
        const float x = 128.f * i;
        exteriorFace(mesh, {at(x, 0, 0), at(x + 128, 0, 0), at(x + 128, 0, 256), at(x, 0, 256)}, front,
                     i == 1);
        auto& wall = mesh.batches.back();
        wall.texture = i == 1 ? "door" : i == 2 ? "glass" : "oak-panel";
        for (auto& p : wall.vertices) {
            p.u = (glm::dot(Vec3(p.x, p.y, p.z), across) + 256 - x) > 64 ? 1 : 0;
            p.v = 1 - p.z / 256;
        }
    }
    auto walls = mesh;
    walls.batches.erase(walls.batches.begin());
    const auto fit = [&](WorldMesh& scene) {
        std::vector<std::array<Vec3, 3>> solids, shelters;
        const auto count =
            addArchitecture(scene, {}, [](auto name) { return name == "glass"; }, &solids, &shelters,
                            {[](auto name) { return name == "oak-panel"; }, added, {}});
        CHECK(solids.empty());
        CHECK(shelters.empty());
        return count;
    };
    if (slope.size() == 5)
        std::rotate(mesh.batches.begin(), mesh.batches.begin() + 1, mesh.batches.end());
    const auto baseline = fit(walls) + oldRoof;
    const auto count = fit(mesh);
    const auto& trim = mesh.batches.back();
    bool continuous = false;
    unsigned feet = 0;
    for (std::size_t i = 0; i < trim.indices.size(); i += 3) {
        const auto local = [&](std::size_t j) {
            const auto& v = trim.vertices.at(trim.indices[i + j]);
            const Vec3 p(v.x, v.y, v.z);
            return Vec3(glm::dot(p, across) + 256, glm::dot(p, front), p.z);
        };
        const auto a = local(0), b = local(1), c = local(2);
        const float depth = std::max({a.y, b.y, c.y});
        if (depth < 25)
            continue;
        const auto [left, right] = std::minmax({a.x, b.x, c.x});
        const float low = std::min({a.z, b.z, c.z});
        continuous |= right - left > 500;
        if (low < 240 && depth > 30) {
            constexpr std::array posts{8.f, 120.f, 392.f, 504.f};
            for (std::size_t j = 0; j < posts.size(); ++j)
                if (left >= posts[j] - 7.01f && right <= posts[j] + 7.01f)
                    feet |= 1u << j;
        }
        if (depth >= 37 || (right > 128 && left < 384 && low < 245))
            FAIL("Carved eave extends into an opening or beyond the collision radius");
    }
    CHECK(continuous == supported);
    CHECK(feet == (supported ? 15u : 0u));
    if (supported)
        CHECK(count + 40 <= baseline);
    else
        CHECK(count == baseline);
}

TEST_CASE("Surface: exterior window trim follows tiled UVs and leaves both panes clear") {
    using namespace mm6r;
    using namespace mm6r::assets;
    const auto window = [](std::string_view name) { return name == "glass"; };
    const auto wall = [](float columns, bool reversed = false) {
        WorldMesh mesh;
        auto& b = mesh.batches.emplace_back();
        b.texture = "glass";
        const float width = columns * 128;
        const float l = reversed ? columns : 0.0f, r = reversed ? 0.0f : columns;
        b.vertices = {{0, 0, 0, l, 1}, {width, 0, 0, r, 1}, {width, 0, 256, r, 0}, {0, 0, 256, l, 0}};
        for (auto& p : b.vertices)
            p.ny = -1;
        b.lines = {0, 1, 1, 2, 2, 3, 3, 0};
        b.indices = {0, 1, 2, 0, 2, 3};
        b.sectors.push_back({0, 0, 6, 0, 8});
        return mesh;
    };
    auto single = wall(1);
    const auto one = addArchitecture(single, {}, window);
    REQUIRE(one > 0);
    const auto& frame = single.batches.back();
    CHECK(std::ranges::all_of(frame.vertices, [](const auto& p) { return p.v < 1; }));
    constexpr float sill = 256 * (1 - 0.62f), head = 256 * (1 - 0.115f);
    CHECK(std::ranges::any_of(frame.vertices, [](auto p) { return p.y < -15 && p.z < sill; }));
    CHECK(std::ranges::any_of(frame.vertices, [](auto p) { return p.y < -13 && p.z > head; }));
    for (const auto& p : frame.vertices) {
        const bool clear = p.z <= sill + 0.01f || p.z >= head - 0.01f || p.x <= 12.17f || p.x >= 115.83f ||
                           std::abs(p.x - 64) <= 1.71f;
        REQUIRE(clear);
    }
    auto repeated = wall(2.125f, true);
    REQUIRE(addArchitecture(repeated, {}, window) == 2 * one);
    CHECK(
        std::ranges::all_of(repeated.batches.back().vertices, [](auto p) { return p.x > 16 && p.x < 272; }));
    auto cropped = wall(0.75f);
    CHECK(addArchitecture(cropped, {}, window) == 0);
    auto skewed = wall(1);
    skewed.batches.front().vertices[0].v = 0.5f;
    CHECK(addArchitecture(skewed, {}, window) == 0);
    auto keyed = wall(1);
    keyed.batches.front().colorKey = true;
    CHECK(addArchitecture(keyed, {}, window) == 0);
}
