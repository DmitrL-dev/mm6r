#include "mm6r/assets/surface.h"
#include "mm6r/game/exposure.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <ostream>
#include <ranges>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

constexpr int kStone = 0, kWood = 1, kMetal = 2, kSlate = 3, kIron = 5, kSoot = 6, kAshlar = 8, kClay = 9;
constexpr int kTrimRows = 10;
bool onStrip(float v, int row) {
    return v * kTrimRows > row && v * kTrimRows < row + 1;
}

TEST_CASE("Surface: bedrock wraps across consecutive source samples on both axes") {
    CHECK(bedrockTile({}).empty());
    CHECK(bedrockTile(core::Image(63, 128)).empty());
    core::Image source(80, 64);
    for (u32 y = 0; y < source.height(); ++y)
        for (u32 x = 0; x < source.width(); ++x) {
            const auto grey = static_cast<u8>(x + y);
            source.at(x, y) = {grey, grey, grey, 255};
        }
    auto tile = bedrockTile(source);
    REQUIRE(tile.width() == 56);
    REQUIRE(tile.height() == tile.width());
    for (u32 i = 0; i < tile.width(); ++i) {
        CHECK(tile.at(0, i).a == tile.at(55, i).a + 1);
        CHECK(tile.at(i, 0).a == tile.at(i, 55).a + 1);
        CHECK(tile.at(55, i).r == tile.at(54, i).r);
        CHECK(tile.at(i, 55).g == tile.at(i, 54).g);
    }
    source.at(44, 4).a = 0;
    CHECK(bedrockTile(source).empty());
    core::Image large(1254, 1254);
    std::ranges::fill(large.pixels(), core::Rgba8{70, 84, 101, 255});
    tile = bedrockTile(large);
    CHECK(tile.width() == 512);
    CHECK(tile.height() == 512);
    CHECK(std::ranges::all_of(tile.pixels(),
                              [](auto p) { return p.r == 128 && p.g == 128 && p.b == 184 && p.a == 82; }));
    // A zero alpha would be treated as transparency by the colour mip builder.
    std::ranges::fill(source.pixels(), core::Rgba8{0, 0, 0, 255});
    tile = bedrockTile(source);
    REQUIRE_FALSE(tile.empty());
    while (tile.width() > 1)
        tile = core::downsample(tile);
    CHECK(tile.at(0, 0).r == 128);
    CHECK(tile.at(0, 0).g == 128);
    CHECK(tile.at(0, 0).b == 207);
    CHECK(tile.at(0, 0).a == 1);
}

TEST_CASE("Surface: steep ground shares rock across tiles and tapers off at roads and replacements") {
    const auto add = [](WorldMesh& mesh, float x, const char* name, float height) {
        auto& b = mesh.batches.emplace_back();
        b.texture = name;
        b.terrain = true;
        b.vertices = {{.x = x, .y = 0},
                      {.x = x + 512, .y = 0},
                      {.x = x + 512, .y = -512, .z = height},
                      {.x = x, .y = -512, .z = height}};
        b.indices = {0, 2, 1, 0, 3, 2};
    };
    WorldMesh mesh;
    add(mesh, -512, "grass", 768);
    add(mesh, 0, "mixed", 768);
    add(mesh, 512, "road", 768);
    add(mesh, 1536, "flat", 0);
    add(mesh, 2048, "gentle", 128);
    add(mesh, 3072, "overlay", 768);
    mesh.batches.back().terrain = false;
    mesh.batches.back().vertices.front().sector = 9;
    const auto original = [](std::string_view name) { return name != "road"; };
    const auto before = mesh;
    markOutcrops(mesh, original);
    const auto& left = mesh.batches[0].vertices;
    const auto& right = mesh.batches[1].vertices;
    CHECK(left[1].sector == -1);
    CHECK(left[1].sector == right[0].sector);
    CHECK(left[2].sector == right[3].sector);
    CHECK(right[1].sector == 0);
    CHECK(right[2].sector == 0);
    for (std::size_t i = 0; i < mesh.batches.size(); ++i) {
        const auto& b = mesh.batches[i];
        CHECK(b.indices == before.batches[i].indices);
        for (std::size_t j = 0; j < b.vertices.size(); ++j) {
            const auto& p = before.batches[i].vertices[j];
            const auto& v = b.vertices[j];
            CHECK(v.z == p.z);
            CHECK(v.nz == p.nz);
            if (i >= 2)
                CHECK(v.sector == p.sector);
        }
    }
    for (int blocked = 0; blocked < 4; ++blocked) {
        auto stop = before;
        auto& b = stop.batches[1];
        if (blocked == 0)
            b.water = true;
        if (blocked == 1)
            b.colorKey = true;
        if (blocked == 2)
            b.animation.emplace_back();
        if (blocked == 3)
            b.texture = "replacement";
        markOutcrops(stop, [](std::string_view name) { return name != "replacement"; });
        CHECK(stop.batches[0].vertices[0].sector < 0);
        CHECK(stop.batches[0].vertices[1].sector == 0);
        CHECK(stop.batches[0].vertices[2].sector == 0);
        CHECK(std::ranges::all_of(b.vertices, [](const auto& v) { return v.sector == 0; }));
    }
    // A flat doorstep shares two corners with the bank. Use its zero
    // exposure on both sides and leave the far side of the cliff rocky.
    WorldMesh bank;
    add(bank, -512, "grass", 0);
    add(bank, 0, "grass", 0);
    bank.batches[0].vertices[0].z = 768;
    bank.batches[0].vertices[3].z = 768;
    markOutcrops(bank, original);
    CHECK(bank.batches.front().vertices[0].sector == -1);
    CHECK(bank.batches.front().vertices[1].sector == 0);
    CHECK(bank.batches.front().vertices[2].sector == 0);
    CHECK(std::ranges::all_of(bank.batches.back().vertices, [](const auto& v) { return v.sector == 0; }));

    // Two steep triangles meet at the bottom of a gully. Both walls
    // should carry the same rock onto its sloping lip. A single steep
    // triangle or a neighbouring flat field must still end in grass.
    for (float lip : {0.f, 32.f, 64.f}) {
        WorldMesh gully;
        add(gully, -512, "grass", 0);
        add(gully, 0, "grass", lip);
        auto& steep = gully.batches.front().vertices;
        steep[0].z = steep[3].z = 1152;
        steep[2].z = lip;
        markOutcrops(gully, original);
        CHECK(steep[1].sector == 0);
        CHECK(steep[2].sector == gully.batches.back().vertices[3].sector);
        CHECK((steep[2].sector < 0) == (lip == 64));
    }
}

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
        const auto& from = trim.vertices[trim.indices[i]];
        const auto& to = trim.vertices[trim.indices[(i / 3) * 3 + (i + 1) % 3]];
        const Position p{from.x, from.y, from.z}, q{to.x, to.y, to.z};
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
        CHECK(std::ranges::all_of(
            panel.vertices, [](const auto& p) { return p.v < 1 || (onStrip(p.v - 1, kWood) && p.z >= 14); }));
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
        const float lip = sign < 0 ? 256.f : 272.f;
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
        CHECK(std::ranges::any_of(trim.vertices, [](const auto& p) {
            return onStrip(p.v, kStone) && p.z > 24 && p.z < 36 && p.y < -7;
        }));
        bool diagonal = false;
        for (std::size_t i = 0; i < trim.indices.size(); ++i) {
            const auto& a = trim.vertices.at(trim.indices[i]);
            const auto& b = trim.vertices.at(trim.indices[i / 3 * 3 + (i + 1) % 3]);
            if (std::abs(a.x - b.x) < 80 || a.y > -5 || b.y > -5 || !onStrip(a.v, kWood))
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
    unsigned boards = 0, hardware = 0, returns = 0, barrels = 0;
    for (const auto& v : mesh.batches.back().vertices) {
        if (onStrip(v.v, kIron)) {
            // Reflect the opposite window onto the first. Low bits are
            // the lower pair of hinges, high bits the upper pair.
            const float x = std::min(v.x, 384.f - v.x);
            const bool lower = v.z < 158;
            const unsigned bit = (v.x < 192 ? 1u : 2u) << (lower ? 0 : 2);
            const float dz = std::abs(v.z - (lower ? .38f * 256 + 20 : 256.f - 39 - 19));
            constexpr float jamb = 64 + .405f * 128 + 3;
            CHECK(x > jamb - 3);
            CHECK(v.y >= -23.51f);
            if (v.y > -19) {
                // At the jamb only the narrow return may be visible.
                CHECK(dz < 1.8f);
                CHECK(std::abs(x - jamb) < 1.3f);
                if (v.y > -10)
                    returns |= bit;
            }
            if (dz > 3 && std::abs(v.nz) < .01f) {
                CHECK(std::abs(std::hypot(x - jamb, v.y + 21.4f) - 2.1f) < .01f);
                barrels |= bit;
            }
        }
        if (v.y >= -17 || std::abs(v.nx) > .99f || std::abs(v.x - 143) < 8)
            continue;
        if (v.x < 116 || v.x > 268 || std::abs(v.x - 192) < 12 || v.y <= -25 || v.z < 97 || v.z >= 218)
            FAIL("Leaf crosses glass, its neighbour or a roof bracket");
        (v.y < -21 ? hardware : boards) |= v.x < 192 ? 1u : 2u;
    }
    CHECK(boards == expected);
    CHECK(hardware == expected);
    CHECK(returns == (expected | (expected << 2)));
    CHECK(barrels == returns);
    // Two assemblies per leaf, at most 52 triangles apiece.
    const auto& trim = mesh.batches.back();
    unsigned indices = 0;
    for (const auto index : trim.indices) {
        const auto& v = trim.vertices.at(index);
        if (onStrip(v.v, kIron) || (onStrip(v.v, kMetal) && v.y < -21.9f))
            ++indices;
    }
    const unsigned leaves = (expected & 1u) + (expected >> 1);
    CHECK(indices == leaves * 2 * 52 * 3);
}

TEST_CASE("Surface: a glazed bay continues the timber plinth clear of entrances and steps") {
    auto mesh = timberWall(1);
    auto pane = timberWall(1, true);
    auto& glass = pane.batches.front();
    glass.texture = "glass";
    for (auto& p : glass.vertices)
        p.x += 128;
    mesh.batches.push_back(std::move(glass));
    std::vector<DoorPanel> doors;
    std::vector<u8> ground(128 * 128, 3);
    bool expected = false;
    SUBCASE("The stone reaches snow 48 units below the window") {
        expected = true;
    }
    SUBCASE("The window arrives before the supporting timber") {
        std::ranges::reverse(mesh.batches);
        expected = true;
    }
    SUBCASE("The glazing has no neighbouring frame") {
        mesh.batches.erase(mesh.batches.begin());
    }
    SUBCASE("A new entrance replaces the window") {
        doors.push_back({{192, 0, 256}, {0, -1, 0}, 80, 224});
    }
    SUBCASE("The window is above a gallery") {
        std::ranges::fill(ground, 0);
    }
    SUBCASE("A landing occupies the foot of the window") {
        exteriorFace(mesh, {{144, 0, 0}, {168, 0, 0}, {168, -32, 0}, {144, -32, 0}}, {0, 0, 1});
    }
    for (auto& batch : mesh.batches)
        for (auto& v : batch.vertices)
            v.z += 144;
    std::vector<std::array<Vec3, 3>> solids, shelters;
    REQUIRE(addArchitecture(mesh, {}, [](auto s) { return s == "glass"; }, &solids, &shelters,
                            {[](auto s) { return s == "oak-panel"; }, doors, ground}) > 0);
    CHECK(solids.empty());
    CHECK(shelters.empty());
    bool stone = false, drip = false, rail = false;
    for (const auto& v : mesh.batches.back().vertices) {
        if (v.x <= 128 || v.z > 204)
            continue;
        CHECK(v.x < 256);
        CHECK(v.z >= 95.99f);
        CHECK(v.z < 189);
        CHECK(v.y >= -14.01f);
        stone |= v.z < 97 && onStrip(v.v, kAshlar);
        drip |= v.y < -13 && v.z > 170;
        rail |= v.z > 181 && onStrip(v.v, kWood);
    }
    CHECK(stone == expected);
    CHECK(drip == expected);
    CHECK(rail == expected);
}

TEST_CASE("Surface: the stable limestone and rail meet only at unobstructed full-width joints") {
    // The south wall of StablesE, left edge of the last mirrored window.
    constexpr float seam = -10752, wall = -9728;
    auto mesh = timberWall(1);
    mesh.batches.push_back(timberWall(1, true).batches.front());
    mesh.batches.back().texture = "glass";
    for (auto& b : mesh.batches) {
        for (auto& v : b.vertices) {
            v.x += seam - (b.texture == "glass" ? 0.f : 128.f);
            v.y += wall;
            v.z += 160;
        }
    }
    bool joined = true;
    SUBCASE("The glazed panel faces its neighbour") {}
    SUBCASE("Opposite batch order") {
        std::ranges::reverse(mesh.batches);
    }
    SUBCASE("A second timber bay") {
        mesh.batches.back().texture = "oak-panel";
    }
    SUBCASE("The rounded post key hides a real offset") {
        for (auto& v : mesh.batches.back().vertices)
            v.x += .25f;
        joined = false;
    }
    SUBCASE("A narrow return projects through the seam") {
        exteriorFace(mesh,
                     {{seam, wall, 160}, {seam, wall - 24, 160}, {seam, wall - 24, 176}, {seam, wall, 176}},
                     {-1, 0, 0});
        joined = false;
    }
    std::vector<u8> heights(128 * 128, 5);
    std::vector<std::array<Vec3, 3>> solids, shelters;
    REQUIRE(addArchitecture(mesh, {}, [](auto s) { return s == "glass"; }, &solids, &shelters,
                            {[](auto s) { return s == "oak-panel"; }, {}, heights}) > 0);
    CHECK(solids.empty());
    CHECK(shelters.empty());
    const auto& trim = mesh.batches.back();
    unsigned fronts = 0;
    for (const auto& p : trim.vertices) {
        if (p.x == seam && p.ny < -.999f && p.z < 205) {
            if (p.y == wall - 9 && onStrip(p.v, kAshlar))
                fronts |= 1;
            if (p.y == wall - 14 && onStrip(p.v, kStone))
                fronts |= 2;
            if (p.y == wall - 11 && onStrip(p.v, kWood))
                fronts |= 4;
        }
        if (onStrip(p.v, kAshlar)) {
            CHECK(p.x > seam - 128);
            CHECK(p.x < seam + 128);
            CHECK(p.y >= wall - 9);
        }
    }
    CHECK(fronts == (joined ? 7u : 0u));
    const auto indices =
        std::ranges::count_if(trim.indices, [&](u32 i) { return onStrip(trim.vertices.at(i).v, kAshlar); });
    CHECK(indices == (joined ? 24 : 32) * 3);
}

TEST_CASE("Surface: each limestone course bridges the joints below it") {
    const auto atlas = trimAtlas();
    REQUIRE(atlas.height() == kTrimRows * atlas.width());
    // Count runs of dark mortar halfway down each course, away from its bed.
    const auto mortar = [&](u32 x, u32 y) { return atlas.at(x, kAshlar * atlas.width() + y).r < 106; };
    for (u32 y = 17; y + 18 < atlas.width(); y += 18) {
        unsigned joints = 0;
        for (u32 x = 0; x < atlas.width(); ++x) {
            if (!mortar(x, y))
                continue;
            CHECK_FALSE(mortar(x, y + 18));
            if (!mortar(x ? x - 1 : atlas.width() - 1, y))
                ++joints;
        }
        CHECK(joints == 3);
    }
}

TEST_CASE("Surface: limestone beds line up below a mirrored window on a slope") {
    auto mesh = timberWall(1);
    mesh.batches.push_back(timberWall(1, true).batches.front());
    mesh.batches.back().texture = "glass";
    // Face east at negative Y. The two bases reach 48 and 16 units below
    // the same wall. The window's UVs run in the opposite direction.
    for (auto& b : mesh.batches) {
        for (auto& p : b.vertices) {
            p.y = p.x - (b.texture == "glass" ? 384 : 512);
            p.x = 1000;
            p.z += 144;
            p.nx = 1;
            p.ny = 0;
        }
    }
    std::vector<u8> ground(128 * 128, 3);
    std::fill_n(ground.begin() + 64 * 128, 128, 7);
    REQUIRE(addArchitecture(mesh, {}, [](auto s) { return s == "glass"; }, nullptr, nullptr,
                            {[](auto s) { return s == "oak-panel"; }, {}, ground}) > 0);
    REQUIRE(mesh.batches.size() == 3);
    const auto& trim = mesh.batches.back();
    REQUIRE(trim.texture == kTrimTexture);
    const auto atlas = trimAtlas();
    REQUIRE(atlas.height() == kTrimRows * atlas.width());
    unsigned feet = 0, fronts = 0;
    for (const auto& p : trim.vertices) {
        if (!onStrip(p.v, kAshlar))
            continue;
        const bool window = p.y > -384;
        if (std::abs(p.z - (window ? 128 : 96)) < .01f)
            feet |= window ? 2 : 1;
        if (p.nx < .01f)
            continue;
        // The front and both bevels use one projection. Neither the bay
        // boundary nor a bevel restarts the pattern.
        ++fronts;
        CHECK(std::abs(p.u * 144 - p.y) < .01f);
        const float down = 144 + .132f * 256 - 4 - p.z;
        CHECK(std::abs(p.v * atlas.height() - kAshlar * atlas.width() - 8.5f - down * 18 / 21) < .01f);
    }
    CHECK(feet == 3);
    CHECK(fronts == 24);
    CHECK(std::ranges::count_if(trim.indices,
                                [&](u32 i) { return onStrip(trim.vertices.at(i).v, kAshlar); }) == 32 * 3);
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
    CHECK(std::ranges::any_of(trim.vertices, [](const auto& p) {
        return onStrip(p.v, kAshlar) && p.x < 8 && p.z <= 97 && p.y < -5;
    }));
    CHECK(std::ranges::none_of(trim.vertices, [](const auto& p) {
        return p.z < 95 || (p.z > 384 && (onStrip(p.v, kStone) || onStrip(p.v, kAshlar)));
    }));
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
    std::array<unsigned, 5> joints{};
    for (const auto& p : trim.vertices) {
        REQUIRE(p.x >= 0);
        REQUIRE(p.x < 768);
        if (p.z < 256)
            lower |= 1u << static_cast<unsigned>(p.x / 128);
        else
            upper |= 1u << static_cast<unsigned>(p.x / 128);
        // All three wooden courses continue over the doorway. Check the
        // fronts at the five seams, not just the total number of triangles.
        if (p.z > 256 && p.z < 301 && p.ny < -.999f && onStrip(p.v, kWood)) {
            const auto bay = static_cast<unsigned>(p.x / 128);
            if (bay && p.x == 128.f * static_cast<float>(bay)) {
                auto& joint = joints.at(bay - 1);
                if (std::abs(p.y + 9) < .01f)
                    joint |= 1;
                if (std::abs(p.y + 14) < .01f)
                    joint |= 2;
                if (std::abs(p.y + 11) < .01f)
                    joint |= 4;
            }
        }
    }
    CHECK(lower == 0b110011u);
    CHECK(upper == 0b111111u);
    for (const auto joint : joints)
        CHECK(joint == 7u);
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

TEST_CASE("Surface: an upper timber rail ends where a stone footing starts at the same height") {
    auto wall = timberWall(1);
    for (auto& p : wall.batches.front().vertices) {
        p.v *= 2;
        p.z *= 2;
    }
    wall.batches.push_back(timberWall(1).batches.front());
    for (auto& p : wall.batches.back().vertices) {
        p.x += 128;
        p.z += 256;
    }
    REQUIRE(fitTimber(wall) > 0);
    unsigned ends = 0;
    for (const auto& p : wall.batches.back().vertices) {
        if (std::abs(p.y + 9) > .01f || p.z <= 256 || p.z > 286 || std::abs(p.x - 128) > 1)
            continue;
        CHECK(p.x != 128);
        if (p.x < 128 && onStrip(p.v, kWood) && p.nx > .99f)
            ends |= 1;
        if (p.x > 128 && onStrip(p.v, kAshlar) && p.nx < -.99f)
            ends |= 2;
    }
    CHECK(ends == 3u);
}

TEST_CASE("Surface: an offset cottage chimney needs a complete hip and room to fly") {
    // Three neighbours from the same street. They share a plan, not a skyline.
    const Vec3 up(0, 0, 1);
    float x = -13488, offset = 110, top = 632;
    bool stack = false, entrance = true, reverse = false;
    int pitches = 4;
    Vec3 obstruction(0);
    SUBCASE("One clay pot on the east pitch") {
        stack = true;
    }
    SUBCASE("A bare roof in the middle") {
        x = -12616;
    }
    SUBCASE("West pitch, reversed material order") {
        x = -11760;
        offset = -110;
        top = 636;
        reverse = true;
        stack = true;
    }
    SUBCASE("Open roof") {
        pitches = 3;
    }
    SUBCASE("Missing entrance") {
        entrance = false;
    }
    SUBCASE("Foreign face below the apex") {
        obstruction.z = 520;
    }
    SUBCASE("Too little room beside the cap") {
        obstruction = {0, 100, 580};
    }
    SUBCASE("Too little headroom above the pot") {
        obstruction.z = top + 180;
    }
    WorldMesh mesh;
    const Vec3 base(x, -8392, 160), foot(x + offset, -8392, 489);
    Vec3 out(0, 1, 0);
    for (int i = 0; i < 4; ++i) {
        const auto right = glm::cross(up, out);
        const auto at = [&](float u, float z) { return base + out * 256.f + right * u + up * z; };
        if (i < pitches)
            exteriorFace(mesh, {at(256, 256), base + up * 384.f, at(-256, 256), at(-128, 256), at(128, 256)},
                         glm::normalize(up + .5f * out));
        for (int j = 0; j < 4; ++j) {
            const float u = j * 128.f - 256;
            exteriorFace(mesh, {at(u, 0), at(u + 128, 0), at(u + 128, 256), at(u, 256)}, out,
                         entrance && i == 0 && j == 1);
            auto& wall = mesh.batches.back();
            wall.texture = "oak-panel";
            for (auto& p : wall.vertices) {
                p.u = (glm::dot(Vec3(p.x, p.y, p.z) - base, right) - u) / 128;
                p.v = 1 - (p.z - base.z) / 256;
            }
        }
        out = right;
    }
    if (reverse)
        std::ranges::reverse(mesh.batches);
    if (obstruction.z > 0) {
        const auto a = Vec3(foot.x, foot.y, 0) + obstruction;
        exteriorFace(mesh, {a, a + Vec3(8, 0, 0), a + Vec3(8, 8, 0), a + Vec3(0, 8, 0)}, up);
    }
    std::vector<std::array<Vec3, 3>> solids, shelters;
    const auto timber = [](auto name) { return name == "oak-panel"; };
    // A small foreign face blocks the shaft without producing trim of its own.
    auto bare = mesh;
    const auto a = foot + up * 80.f;
    exteriorFace(bare, {a, a + Vec3(8, 0, 0), a + Vec3(0, 8, 0)}, up);
    const auto baseline = addArchitecture(bare, {}, {}, nullptr, nullptr, {timber, {}, {}});
    const auto count = addArchitecture(mesh, {}, {}, &solids, &shelters, {timber, {}, {}});
    CHECK(shelters.empty());
    CHECK(count == baseline + (stack ? 232u : 0u));
    REQUIRE(solids.size() == (stack ? 20u : 0u));
    REQUIRE(mesh.chimneys.size() == (stack ? 1u : 0u));
    if (!stack)
        return;
    const auto& chimney = mesh.chimneys.front();
    CHECK(chimney.foot == foot);
    CHECK(chimney.downhill == Vec3(offset > 0 ? 1 : -1, 0, 0));
    CHECK(chimney.foot.z + chimney.cap.x == top);
    game::Collider flight;
    for (const auto& tri : solids) {
        const auto n = glm::cross(tri[1] - tri[0], tri[2] - tri[0]);
        REQUIRE(glm::length(n) > .01f);
        CHECK(n.z >= -.001f);
        flight.addFace(tri, n);
    }
    CHECK(flight.floorUnder(foot + Vec3(4, 1, 0), top + 1) == doctest::Approx(top));
    CHECK_FALSE(flight.clear(foot + Vec3(-90, 0, 60), foot + Vec3(90, 0, 60)));
    const auto contact = foot + Vec3(55, 0, 20);
    CHECK(flight.pushOut(contact, 37, 192, 32).x > contact.x + 12);
    for (auto p : {foot + Vec3(0, 74, 60), Vec3(foot.x, foot.y, top + 1)}) {
        CHECK(flight.clear(p - Vec3(90, 0, 0), p + Vec3(90, 0, 0)));
        CHECK(flight.pushOut(p, 37, 192, 32) == p);
    }
}

TEST_CASE("Surface: rough stones follow the soil along the foot of a plinth") {
    // The ground climbs by one unit in sixteen and meets the foot of the
    // wall at its east end.
    std::vector<u8> heights(128 * 128, 3);
    for (int row = 0; row < 128; ++row)
        heights[row * 128 + 65] = 4;
    auto wall = timberWall(2);
    for (auto& p : wall.batches.front().vertices)
        p.z += 112;
    auto bare = wall;
    const auto without = fitTimber(bare);
    // Eight stones of eight triangles each. The two plinths now reach down
    // to different depths, so their three courses keep the caps at the joint.
    REQUIRE(fitTimber(wall, {}, heights) == without + 64 + 24);
    const auto stone = [](const WorldVertex& p) {
        return onStrip(p.v, kStone) && p.y < -10.3f && p.y > -13.7f;
    };
    CHECK(std::ranges::none_of(bare.batches.back().vertices, stone));
    std::array<int, 2> bays{};
    for (const auto& p : wall.batches.back().vertices) {
        if (!stone(p))
            continue;
        CHECK(p.x > 0);
        CHECK(p.x < 256);
        const float above = p.z - (96 + p.x / 16);
        CHECK(above > -.1f);
        CHECK(above < 12.5f);
        ++bays.at(static_cast<std::size_t>(p.x / 128));
    }
    for (const int corners : bays)
        CHECK(corners >= 16);
}

namespace {
// Four timber walls round the origin under a hip roof, 384 high at its apex.
// The pitches are of the texture "facade". Some of them can be left out.
WorldMesh hipCottage(int pitches) {
    const Vec3 up(0, 0, 1), apex(0, 0, 384);
    WorldMesh mesh;
    Vec3 out(1, 0, 0);
    for (int i = 0; i < 4; ++i) {
        const auto right = glm::cross(up, out);
        const auto at = [&](float u, float z) { return out * 256.f + right * u + up * z; };
        if (i < pitches)
            exteriorFace(mesh, {at(256, 256), apex, at(-256, 256), at(-128, 256), at(128, 256)},
                         glm::normalize(up + .5f * out));
        for (int j = 0; j < 4; ++j) {
            const float u = static_cast<float>(j) * 128.f - 256;
            exteriorFace(mesh, {at(u, 0), at(u + 128, 0), at(u + 128, 256), at(u, 256)}, out);
            auto& wall = mesh.batches.back();
            wall.texture = "oak-panel";
            for (auto& p : wall.vertices) {
                p.u = (glm::dot(Vec3(p.x, p.y, p.z), right) - u) / 128;
                p.v = 1 - p.z / 256;
            }
        }
        out = right;
    }
    return mesh;
}
} // namespace

TEST_CASE("Surface: closed eaves turn the corner under capped hips and a finial") {
    const Vec3 apex(0, 0, 384);
    const auto cottage = [&](int pitches) {
        auto mesh = hipCottage(pitches);
        std::vector<std::array<Vec3, 3>> solids, shelters;
        const auto timber = [](auto name) { return name == "oak-panel"; };
        REQUIRE(addArchitecture(mesh, {}, {}, &solids, &shelters, {timber, {}, {}}) > 0);
        // All of it is trim: nothing to bump into and no cover from the rain.
        CHECK(solids.empty());
        CHECK(shelters.empty());
        return std::move(mesh.batches.back().vertices);
    };
    for (const int pitches : {4, 3}) {
        CAPTURE(pitches);
        unsigned posts = 0, eaves = 0, hips = 0;
        bool finial = false;
        for (const auto& p : cottage(pitches)) {
            const float x = std::abs(p.x), y = std::abs(p.y);
            const auto quarter = 1u << ((p.x > 0 ? 1 : 0) + (p.y > 0 ? 2 : 0));
            // The post in the notch between two walls stands back from the
            // face of every course that turns the corner.
            if (std::min(x, y) > 264 && std::max(x, y) < 266.9f)
                posts |= quarter;
            if (x > 280 && y > 280 && p.z > 230)
                eaves |= quarter;
            // Beside an open hip lie boards, and the butts of the courses
            // rise less than four units above the roof.
            if (x > 60 && x < 200 && std::abs(x - y) < 12 && onStrip(p.v, kSlate) &&
                p.z > 389 - .5f * std::max(x, y))
                hips |= quarter;
            finial |= p.z > apex.z + 45;
        }
        const bool closed = pitches == 4;
        CHECK(posts == 15u);
        CHECK(eaves == (closed ? 15u : 0u));
        CHECK(hips == (closed ? 15u : 0u));
        CHECK(finial == closed);
    }
}

namespace {
using Triangle = std::array<Vec3, 3>;

// The distance along `d` from `p` to the nearest of the triangles, if any.
float firstHit(std::span<const Triangle> triangles, Vec3 p, Vec3 d) {
    float nearest = std::numeric_limits<float>::infinity();
    for (const auto& corner : triangles) {
        const Vec3 e = corner[1] - corner[0], f = corner[2] - corner[0], n = glm::cross(e, f);
        const float facing = glm::dot(n, d), area = glm::dot(n, n);
        if (std::abs(facing) < 1e-6f)
            continue;
        const float t = glm::dot(n, corner[0] - p) / facing;
        const Vec3 q = p + d * t - corner[0];
        const float v = glm::dot(glm::cross(q, f), n) / area, w = glm::dot(glm::cross(e, q), n) / area;
        if (t > 0 && std::min(v, w) > -1e-4f && v + w < 1.0001f)
            nearest = std::min(nearest, t);
    }
    return nearest;
}

// Look across a hip or a ridge from both sides, just above the edge where the
// two slopes meet. `fall` is how far they drop for each unit sideways. Returns
// the number of places where the sky shows between the caps and the roof.
int daylightUnder(const MeshBatch& trim, int row, Vec3 foot, Vec3 head, float fall) {
    const Vec3 up(0, 0, 1), run = head - foot, line = glm::normalize(run);
    std::vector<Triangle> caps;
    for (std::size_t i = 0; i < trim.indices.size(); i += 3) {
        Triangle corners{};
        bool cap = true;
        for (std::size_t j = 0; j < 3; ++j) {
            const auto& v = trim.vertices.at(trim.indices[i + j]);
            corners.at(j) = Vec3(v.x, v.y, v.z);
            cap &= onStrip(v.v, row) && glm::length(glm::cross(corners.at(j) - foot, line)) < 16;
        }
        if (cap)
            caps.push_back(corners);
    }
    const Vec3 along = glm::normalize(Vec3(run.x, run.y, 0)), beside = glm::cross(up, along);
    constexpr int kPlaces = 16;
    int gaps = 0;
    for (int i = 0; i < kPlaces; ++i) {
        const Vec3 p = foot + run * ((static_cast<float>(i) + .5f) / kPlaces);
        for (const float side : {-1.f, 1.f}) {
            for (const float turn : {-.5f, 0.f, .5f}) {
                for (const float tilt : {-.8f, 0.f, .8f}) {
                    for (const float height : {.3f, 1.f, 2.5f}) {
                        const Vec3 d = glm::normalize(beside * side + along * turn + up * (tilt * fall));
                        gaps += !(firstHit(caps, p + up * height - d * 60.f, d) < 60);
                    }
                }
            }
            // Up along the slope, where a cap that floats lets the eye in
            // under its lower edge.
            const Vec3 climb = glm::normalize(beside * side + up * fall);
            gaps += !(firstHit(caps, p + up * .25f - climb * 30.f, climb) < 30);
            // And nothing stands in the way above them.
            gaps += std::isfinite(firstHit(caps, p + up * 14.f - beside * (side * 60), beside * side));
        }
    }
    return gaps;
}
} // namespace

TEST_CASE("Surface: no daylight shows between a roof and the caps on its hips and ridge") {
    using enum StreetFinish;
    const Vec3 up(0, 0, 1), apex(0, 0, 384);
    for (const auto& finish : {std::optional<StreetFinish>(), std::optional(Slate), std::optional(Roof)}) {
        const int row = finish == Roof ? kClay : kSlate;
        CAPTURE(row);
        const auto drawn = [finish](std::string_view name) {
            return name == "facade" ? finish : std::optional<StreetFinish>();
        };
        const auto timber = [](std::string_view name) { return name == "oak-panel"; };
        auto cottage = hipCottage(4);
        REQUIRE(addArchitecture(cottage, {}, {}, nullptr, nullptr, {.matches = timber, .drawn = drawn}) > 0);
        // Clear of the finial and of the cap that turns down over the eave.
        for (const Vec2 corner : {Vec2(256, 256), Vec2(-256, 256), Vec2(-256, -256), Vec2(256, -256)}) {
            const Vec3 hip = apex - Vec3(corner, 256), foot = Vec3(corner, 256) + hip * .07f;
            CHECK(daylightUnder(cottage.batches.back(), row, foot, apex - hip * .07f, .35355f) == 0);
        }
        if (!finish)
            continue; // An unknown roof has boards along its ridge, and the caps lie on a beam.

        // A steeper, gabled roof with a door at its end.
        WorldMesh hall;
        exteriorFace(hall, {{-128, 0, 0}, {128, 0, 0}, {128, 0, 256}, {-128, 0, 256}}, {0, -1, 0}, true);
        hall.batches.back().texture = "door";
        for (const float side : {-1.f, 1.f}) {
            const Vec3 out(side, 0, 0), eave = out * 256.f + up * 256.f, ridge(0, 0, 400);
            const Vec3 back(0, 800, 0);
            exteriorFace(hall, {eave, eave + back, ridge + back, ridge},
                         glm::normalize(up * 256.f + out * 144.f));
        }
        REQUIRE(addArchitecture(hall, {}, {}, nullptr, nullptr, {.matches = timber, .drawn = drawn}) > 0);
        CHECK(daylightUnder(hall.batches.back(), row, {0, 4, 400}, {0, 796, 400}, .5625f) == 0);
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
            p.u = (glm::dot(Vec3(p.x, p.y, p.z), across) + 256 - x) > 64 ? 1.f : 0.f;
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
    CHECK(one <= 160);
    const auto& frame = single.batches.back();
    CHECK(frame.vertices.size() <= 288);
    CHECK(std::ranges::all_of(frame.vertices, [](const auto& p) { return p.v < 1; }));
    constexpr float sill = 256 * (1 - 0.62f), head = 256 * (1 - 0.115f);
    CHECK(std::ranges::any_of(frame.vertices, [](auto p) { return p.y < -15 && p.z < sill; }));
    CHECK(std::ranges::any_of(frame.vertices, [](auto p) { return p.y < -13 && p.z > head; }));
    for (const auto& p : frame.vertices) {
        const bool clear = p.z <= sill + 0.01f || p.z >= head - 0.01f || p.x <= 12.17f || p.x >= 115.83f ||
                           std::abs(p.x - 64) <= 1.71f;
        REQUIRE(clear);
    }
    auto mirrored = wall(1, true);
    REQUIRE(addArchitecture(mirrored, {}, window) == one);
    for (const auto* trim : {&single.batches.back(), &mirrored.batches.back()}) {
        unsigned blocks = 0, knees = 0;
        unsigned seat = 0, bedBevel = 0, dripBevel = 0;
        bool bed = false, drip = false, underside = false;
        for (const auto& p : trim->vertices) {
            CHECK(p.y <= 0);
            CHECK(p.y >= -16.01f);
            if (onStrip(p.v, kStone)) {
                bed |= p.ny < -.99f && std::abs(p.y + 10) < .01f && p.z < sill - 5;
                drip |= p.ny < -.99f && std::abs(p.y + 16) < .01f && p.z > sill - 5;
                underside |= p.nz < -.99f && std::abs(p.z - (sill - 8)) < .01f;
                // Both bevels are shallow enough to have nz above .99.
                // Only the horizontal seat should meet the glass. The
                // top of the bed is buried except for its sloping edge.
                if (p.nz > .99f) {
                    if (std::abs(p.ny) < .001f) {
                        ++seat;
                        CHECK(std::abs(p.z - sill) < .01f);
                        CHECK(p.y >= -10.25f);
                    } else {
                        CHECK(p.ny < -.1f);
                        const bool cap = p.z > sill - 2.5f;
                        const float depth = cap ? 16.f : 10.f;
                        const float top = cap ? sill : sill - 5.f;
                        // The bevel falls away from the end of the flat.
                        const float run = -p.y - .64f * depth;
                        CHECK(run >= -.01f);
                        CHECK(-p.y <= depth + .01f);
                        CHECK(std::abs((p.z - top) * p.nz - run * p.ny) < .01f);
                        if (cap)
                            ++dripBevel;
                        else
                            ++bedBevel;
                    }
                }
            } else if (p.z < sill - 1) {
                // Each knee starts inside its wall block and ends inside
                // the cap. Keep the central 68 units for a hanging box.
                CHECK(std::abs(p.x - 64) > 34);
                const auto bit = p.x < 64 ? 1u : 2u;
                if (p.y == 0 && std::abs(p.z - (sill - 28)) < .01f)
                    blocks |= bit;
                if (p.ny < -.9f && p.nz < -.3f) {
                    if (p.z < sill - 20 && p.y > -5.5f)
                        knees |= bit;
                    if (p.z > sill - 5 && p.y < -10)
                        knees |= bit << 2;
                }
            }
        }
        CHECK(blocks == 3);
        CHECK(knees == 15);
        CHECK(seat == 4);
        CHECK(bedBevel == 4);
        CHECK(dripBevel == 4);
        CHECK(bed);
        CHECK(drip);
        CHECK(underside);
    }
    auto entrance = wall(2, true);
    for (auto& p : entrance.batches.front().vertices) {
        p.z *= 2;
        p.v *= 2;
    }
    const std::array doors{DoorPanel{{64, 0, 112}, {0, -1, 0}, 80, 224}};
    REQUIRE(addArchitecture(entrance, {}, window, nullptr, nullptr, {{}, doors}) == 3 * one);
    for (const auto& p : entrance.batches.back().vertices)
        CHECK((p.x > 128 || p.z > 256));
    CHECK(entrance.batches.back().clickableFaces.empty());

    // A narrow bay at a corner can lose a little plaster on all four
    // sides. The cap and the feet must still stay inside the source wall.
    auto corner = wall(1, true);
    for (auto& p : corner.batches.front().vertices) {
        p.u = .019f + .962f * p.u;
        p.v = .049f + .722f * p.v;
        p.x *= 113 * .962f / 128;
        p.z *= 193 * .722f / 256;
    }
    REQUIRE(addArchitecture(corner, {}, window) == one);
    for (const auto& p : corner.batches.back().vertices) {
        CHECK(p.x > 0);
        CHECK(p.x < 113 * .962f);
        CHECK(p.z > 0);
        CHECK(p.z < 193 * .722f);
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

namespace {
using Finishes = std::function<std::optional<StreetFinish>(std::string_view)>;

// The trim of faces drawn with the finish that `drawn` gives their textures.
std::size_t fitDrawn(WorldMesh& mesh, const Finishes& drawn) {
    const auto timber = [](std::string_view name) { return name == "oak-panel"; };
    const auto glass = [](std::string_view name) { return name == "glass"; };
    return addArchitecture(mesh, {}, glass, nullptr, nullptr, {.matches = timber, .drawn = drawn});
}
} // namespace

TEST_CASE("Surface: a house of dressed stone has neither posts nor braces, but quoins at its corners") {
    // The first wall is of stone. The others are of stone or of render.
    const auto house = [](bool stone, bool rendered) {
        WorldMesh mesh;
        const std::array<Vec2, 4> plan{{{-192, -160}, {192, -160}, {192, 160}, {-192, 160}}};
        for (std::size_t i = 0; i < plan.size(); ++i) {
            const Vec2 a = plan.at(i), b = plan.at((i + 1) % 4);
            const Vec2 along = glm::normalize(b - a);
            const Vec3 out(along.y, -along.x, 0);
            exteriorFace(mesh, {Vec3(a, 0), Vec3(b, 0), Vec3(b, 256), Vec3(a, 256)}, out);
            mesh.batches.back().texture = (i == 0 ? stone : !rendered) ? "stone" : "render";
        }
        const auto drawn = [](std::string_view name) {
            return std::optional(name == "stone" ? StreetFinish::Masonry : StreetFinish::Plaster);
        };
        REQUIRE(fitDrawn(mesh, drawn) > 0);
        return std::move(mesh.batches.back().vertices);
    };
    // Between the plinth and the cornice nothing but the quoins is of stone.
    const auto quoin = [](const WorldVertex& p) { return onStrip(p.v, kStone) && p.z > 60 && p.z < 200; };
    const auto corners = [&](const std::vector<WorldVertex>& trim) {
        unsigned found = 0;
        for (const auto& p : trim | std::views::filter(quoin))
            found |= 1u << ((p.x > 0 ? 1 : 0) + (p.y > 0 ? 2 : 0));
        return found;
    };
    const auto keep = house(true, false);
    CHECK(std::ranges::all_of(keep, [](const auto& p) { return onStrip(p.v, kStone); }));
    CHECK(corners(keep) == 15u);
    unsigned lengths = 0;
    for (const auto& p : keep | std::views::filter(quoin)) {
        const float x = 192 - std::abs(p.x), y = 160 - std::abs(p.y);
        // Flat blocks on both faces, within an arm's length of the edge.
        CHECK(std::min(x, y) > -2.5f);
        CHECK(std::min(x, y) < .1f);
        CHECK(std::max(x, y) < 30);
        if (p.ny < -.99f && x > 3)
            lengths |= x > 22 ? 2u : 1u;
    }
    CHECK(lengths == 3u);
    // They hold the render round the corner too. A rendered house has none.
    CHECK(corners(house(true, true)) == 3u);
    CHECK(corners(house(false, true)) == 0u);

    // In an inner corner the two walls support each other.
    WorldMesh nook;
    exteriorFace(nook, {{-384, 0, 0}, {0, 0, 0}, {0, 0, 256}, {-384, 0, 256}}, {0, -1, 0});
    exteriorFace(nook, {{0, 0, 0}, {0, -384, 0}, {0, -384, 256}, {0, 0, 256}}, {-1, 0, 0});
    const auto masonry = [](std::string_view) { return std::optional(StreetFinish::Masonry); };
    REQUIRE(fitDrawn(nook, masonry) > 0);
    CHECK(std::ranges::none_of(nook.batches.back().vertices, quoin));

    // A gable of stone has a coping and a slit to air the loft.
    WorldMesh gable;
    exteriorFace(gable, {{0, 0, 0}, {400, 0, 0}, {200, 0, 200}}, {0, -1, 0});
    REQUIRE(fitDrawn(gable, masonry) > 0);
    bool slit = false;
    for (const auto& p : gable.batches.back().vertices) {
        slit |= onStrip(p.v, kSoot) && std::abs(p.x - 200) < 7;
        CHECK((onStrip(p.v, kStone) || onStrip(p.v, kSoot)));
    }
    CHECK(slit);
}

TEST_CASE("Surface: a door drawn with an overlight gets its rail and threshold, clear of the passage") {
    const auto entrance = [](float columns, float width, std::optional<StreetFinish> finish) {
        auto mesh = timberWall(columns);
        auto& door = mesh.batches.front();
        door.texture = "door";
        door.clickableFaces.push_back(0);
        for (auto& p : door.vertices)
            p.x *= width / (128 * columns);
        const auto count = fitDrawn(mesh, [finish](std::string_view) { return finish; });
        return std::pair(count, std::move(mesh.batches.back().vertices));
    };
    const auto rail = [](const WorldVertex& p) {
        return std::abs(p.z - (1 - kDoorRail) * 256) < 6.1f && p.v > 1 && onStrip(p.v - 1, kWood) && p.y < -7;
    };
    const auto step = [](const WorldVertex& p) { return p.z < 5 && p.y < -18 && onStrip(p.v, kStone); };
    const auto plain = entrance(1, 128, std::nullopt), leaded = entrance(1, 128, StreetFinish::Door);
    const auto& before = plain.second;
    const auto& after = leaded.second;
    // Two more members of twenty triangles.
    CHECK(leaded.first == plain.first + 40);
    CHECK(std::ranges::none_of(before, rail));
    CHECK(std::ranges::none_of(before, step));
    CHECK(std::ranges::any_of(after, rail));
    CHECK(std::ranges::any_of(after, step));
    // The gilt strip under the head has turned to iron.
    CHECK(std::ranges::any_of(before, [](const auto& p) { return onStrip(p.v, kMetal); }));
    CHECK(std::ranges::none_of(after, [](const auto& p) { return onStrip(p.v, kMetal); }));
    CHECK(std::ranges::any_of(after, [](const auto& p) { return onStrip(p.v, kIron); }));
    for (const auto& p : after) {
        const bool clear = p.x < 20 || p.x > 108 || p.z < 5 || p.z > 173;
        CHECK(clear);
    }
    // A wide gate has no rail painted on it. Two doors side by side have.
    CHECK(std::ranges::none_of(entrance(1, 256, StreetFinish::Door).second, rail));
    CHECK(std::ranges::any_of(entrance(2, 256, StreetFinish::Door).second, rail));
}

TEST_CASE("Surface: each glazed bay outdoors is recorded once as an opening that can shine") {
    const auto unknown = [](std::string_view) { return std::optional<StreetFinish>(); };
    for (const bool mirrored : {false, true}) {
        CAPTURE(mirrored);
        auto wall = timberWall(2, mirrored);
        wall.batches.front().texture = "glass";
        REQUIRE(fitDrawn(wall, unknown) > 0);
        REQUIRE(wall.windows.size() == 2);
        std::ranges::sort(wall.windows, {}, [](const WindowOpening& w) { return w.centre.x; });
        for (std::size_t i = 0; i < 2; ++i) {
            const auto& opening = wall.windows[i];
            CHECK(glm::length(opening.outward - Vec3(0, -1, 0)) < 1e-4f);
            CHECK(opening.centre.x == doctest::Approx(64 + 128 * static_cast<float>(i)));
            CHECK(std::abs(opening.centre.y) < 1e-3f);
            CHECK(opening.centre.z == doctest::Approx(256 * (1 - .3675f)));
        }
        CHECK(fitDrawn(wall, unknown) == 0);
        CHECK(wall.windows.size() == 2);
    }
    auto plain = timberWall(2);
    fitDrawn(plain, unknown);
    CHECK(plain.windows.empty());
    auto indoors = timberWall(2);
    indoors.batches.front().texture = "glass";
    indoors.faces.push_back({0, 0, 4});
    fitDrawn(indoors, unknown);
    CHECK(indoors.windows.empty());
}

TEST_CASE("Surface: loose slates lie on the pitch along the courses painted on it") {
    constexpr int kFree = -1;
    const Vec3 normal = glm::normalize(Vec3(0, -.5f, 1)), uphill = glm::normalize(Vec3(0, 1, .5f));
    const Vec3 eave(0, 0, 256);
    // A course of the picture is `lap` units high. Without one the picture is
    // of a single colour and the slates take their own spacing.
    const auto pitch = [&](std::optional<StreetFinish> finish, int lap, int row = kSlate) {
        WorldMesh mesh;
        exteriorFace(mesh, {{0, 0, 256}, {1024, 0, 256}, {1024, 256, 384}, {0, 256, 384}}, normal);
        if (lap != kFree) {
            for (auto& p : mesh.batches.front().vertices) {
                p.u = p.x / 128;
                p.v = .05f - glm::dot(Vec3(p.x, p.y, p.z) - eave, uphill) / static_cast<float>(8 * lap);
            }
        }
        REQUIRE(fitDrawn(mesh, [finish](std::string_view) { return finish; }) > 0);
        auto& trim = mesh.batches.back().vertices;
        std::erase_if(trim, [row](const WorldVertex& p) { return !onStrip(p.v, row); });
        return std::move(trim);
    };
    CHECK(pitch(std::nullopt, kFree).empty());
    CHECK(pitch(StreetFinish::Roof, 20).empty());
    CHECK(pitch(StreetFinish::Slate, 20, kClay).empty());
    // A clay tile covers one of its like in the picture, tail on tail.
    const auto tiles = pitch(StreetFinish::Roof, 20, kClay);
    constexpr std::size_t kCorners = 21;
    REQUIRE(tiles.size() % kCorners == 0);
    CHECK(tiles.size() > kCorners * 20);
    CHECK(tiles.size() < kCorners * 220);
    for (std::size_t i = 0; i < tiles.size(); i += kCorners) {
        Vec3 least(1e9f), most(-1e9f);
        for (std::size_t j = i; j < i + kCorners; ++j) {
            const Vec3 at = Vec3(tiles[j].x, tiles[j].y, tiles[j].z) - eave;
            const Vec3 local(at.x, glm::dot(at, uphill), glm::dot(at, normal));
            least = glm::min(least, local);
            most = glm::max(most, local);
        }
        const float column = least.x / 16, joint = (least.y - 8) / 20;
        CHECK(std::abs(column - std::round(column)) < .02f);
        CHECK(std::abs(joint - std::round(joint)) < .05f);
        CHECK(glm::length(most - least - Vec3(16, 20, 2)) < 1);
        CHECK(least.z > -.05f);
    }
    for (const int lap : {kFree, 20}) {
        CAPTURE(lap);
        const auto slates = pitch(StreetFinish::Slate, lap);
        // Fourteen corners each. Few enough to be the work of the weather.
        CHECK(slates.size() > 14 * 20);
        CHECK(slates.size() < 14 * 220);
        unsigned stray = 0, raised = 0;
        for (const auto& p : slates) {
            const Vec3 at = Vec3(p.x, p.y, p.z) - eave;
            const float off = glm::dot(at, normal), up = glm::dot(at, uphill);
            const bool inside = p.x > 0 && p.x < 1024 && up > 0 && p.z < 384 && off > -.05f && off < 3;
            stray += !inside;
            if (off < 1)
                continue;
            ++raised;
            // The lower edges stand off the roof just at the painted joints.
            const float joint = (up - 8) / 20;
            if (lap != kFree)
                stray += std::abs(joint - std::round(joint)) > .02f;
        }
        CHECK(stray == 0);
        CHECK(raised > 0);
    }
}

TEST_CASE("Surface: the strips of slate and clay have laid courses above and one unbroken face below") {
    const auto atlas = trimAtlas();
    const u32 tile = atlas.width(), top = static_cast<u32>(kSlate) * tile;
    const u32 clay = static_cast<u32>(kClay) * tile;
    REQUIRE(atlas.height() == static_cast<u32>(kTrimRows) * tile);
    for (u32 x = 0; x < tile; ++x) {
        // The shade under each row of butts runs right across.
        for (const u32 y : {5u, 6u, 26u, 27u})
            CHECK(atlas.at(x, top + y).g < 64);
        for (u32 y = tile / 2; y < tile; ++y) {
            // As light as the slates of the roofs, and hardly bluer.
            const auto p = atlas.at(x, top + y), q = atlas.at(x, clay + y);
            if (p.g < 74 || std::abs(p.b - p.r) > 12)
                FAIL("A joint or a blue cast in the cleft face");
            if (q.r < 110 || q.r < q.g + 40 || q.g < q.b)
                FAIL("A joint or a foreign colour in the face of a clay tile");
        }
    }
    // The gaps between two round tails show the shade on the course below.
    for (u32 column = 0; column < 8; ++column) {
        const u32 x = 12 * column, y = clay + 5 + 18;
        CHECK(atlas.at(x, y).r < 76);
        CHECK(atlas.at(x + 6, y).r > 88);
    }
}

namespace {
Vec3 gardenFront(WorldMesh& mesh, int index) {
    const float left = 384.f * index;
    for (int i = 0; i < 3; ++i) {
        auto wall = timberWall(1, index % 2 == 0);
        auto& panel = wall.batches.front();
        if (i == 0) {
            panel.texture = "door";
            panel.clickableFaces.push_back(0);
        } else if (i == 1)
            panel.texture = "glass";
        for (auto& v : panel.vertices)
            v.x += left + 128.f * i;
        mesh.batches.push_back(std::move(panel));
    }
    return {left + 64, 0, 128};
}

std::size_t fitGarden(WorldMesh& mesh, std::span<const Vec3> centres,
                      std::span<const DoorPanel> panels = {}) {
    const auto timber = [](auto name) { return name == "oak-panel"; };
    const auto glass = [](auto name) { return name == "glass"; };
    const auto before = mesh.batches.size();
    std::vector<std::array<Vec3, 3>> solids, shelters;
    const auto clicks = mesh.batches.front().clickableFaces;
    const auto count = addArchitecture(mesh, {}, glass, &solids, &shelters, {timber, panels, {}, centres});
    CHECK(solids.empty());
    CHECK(shelters.empty());
    CHECK(mesh.faces.empty());
    REQUIRE(mesh.batches.size() == before + 1);
    CHECK(mesh.batches.front().clickableFaces == clicks);
    CHECK(mesh.batches.back().texture == kTrimTexture);
    CHECK(mesh.batches.back().clickableFaces.empty());
    return count;
}
} // namespace

TEST_CASE("Surface: a garden box hangs between corbels without disturbing the doorway or shutter") {
    WorldMesh mesh;
    std::vector<Vec3> centres{gardenFront(mesh, 0)};
    std::vector<DoorPanel> panels;
    bool allowed = false;
    SUBCASE("A full mirrored bay beside an original home") {
        allowed = true;
    }
    SUBCASE("Subpixel rounding in the neighbouring panel") {
        for (auto& v : mesh.batches.front().vertices) {
            v.nx = .00001f;
            v.x += v.x > 0 ? .001f : 0;
        }
        centres.front().x += .001f;
        allowed = true;
    }
    SUBCASE("A permit needs a physical clickable door") {
        mesh.batches.front().clickableFaces.clear();
    }
    SUBCASE("Two permits occupy the same centre") {
        centres.push_back(centres.front());
    }
    SUBCASE("Two leaves coincide even though their normals disagree") {
        auto other = mesh.batches.front();
        for (auto& v : other.vertices)
            v.ny = 1;
        mesh.batches.push_back(std::move(other));
    }
    SUBCASE("A skewed normal is not the same wall direction") {
        for (auto& v : mesh.batches.front().vertices)
            v.nx = .001f;
    }
    SUBCASE("The opposite wall has no authority over this sill") {
        for (auto& v : mesh.batches.front().vertices)
            v.ny = 1;
    }
    SUBCASE("A narrower entrance is not the original bay") {
        for (auto& v : mesh.batches.front().vertices)
            v.x = 64 + .9375f * (v.x - 64);
    }
    SUBCASE("A projecting sign crosses the box") {
        exteriorFace(mesh, {{179, -10, 76}, {179, -60, 76}, {179, -60, 103}, {179, -10, 103}}, {-1, 0, 0},
                     true);
    }
    SUBCASE("A clickable pane") {
        mesh.batches[1].clickableFaces.push_back(0);
    }
    SUBCASE("An added door covers the window") {
        panels.push_back({{192, 0, 112}, {0, -1, 0}, 80, 224});
    }
    SUBCASE("A partial repeat") {
        for (auto& v : mesh.batches[1].vertices)
            v.v *= .91f;
    }
    SUBCASE("A different wall plane") {
        centres.front().y += 2;
    }
    SUBCASE("An upstairs window") {
        for (auto& v : mesh.batches[1].vertices)
            v.z += 256;
    }
    auto plain = mesh;
    const auto base = fitGarden(plain, {}, panels);
    const auto count = fitGarden(mesh, centres, panels);
    const auto& before = plain.batches.back();
    const auto& after = mesh.batches.back();
    REQUIRE(after.vertices.size() >= before.vertices.size());
    CHECK(std::ranges::equal(
        before.vertices, std::span(after.vertices).first(before.vertices.size()),
        [](const auto& a, const auto& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }));
    const auto box = std::span(after.vertices).subspan(before.vertices.size());
    if (!allowed) {
        CHECK(count == base);
        CHECK(box.empty());
        return;
    }
    REQUIRE(count > base);
    CHECK(count - base <= 280);
    CHECK(box.size() <= 420);
    CHECK(std::ranges::any_of(before.vertices, [](const auto& v) { return v.x > 256 && v.y < -21; }));
    unsigned brackets = 0;
    bool blooms = false;
    constexpr float sill = .38f * 256;
    for (const auto& v : box) {
        const float x = v.x - 192;
        if (std::abs(x) > 34 || v.y > 0 || v.y <= -32 || v.z < sill - 38 || v.z > sill + 20)
            FAIL("Box extends beyond the reserved sill or into the collision margin");
        if (v.z > sill - 8 && v.y >= -16.14f)
            FAIL("Plant crosses the stone sill");
        if (v.y == 0 && v.z < sill - 30)
            brackets |= x < 0 ? 1u : 2u;
        blooms |= v.z > sill + 10;
    }
    CHECK(brackets == 3);
    CHECK(blooms);
}

TEST_CASE("Surface: two residential entrances share one window without duplicating the box") {
    WorldMesh wall;
    const auto left = gardenFront(wall, 0);
    auto right = left;
    right.x += 256;
    wall.batches.back().texture = "door";
    wall.batches.back().clickableFaces.push_back(0);
    auto plain = wall, fromRight = wall;
    const auto base = fitGarden(plain, {});
    const auto once = fitGarden(fromRight, std::span(&right, 1));
    REQUIRE(once > base);
    const std::array both{left, right};
    CHECK(fitGarden(wall, both) == once);
}

TEST_CASE("Surface: a street with nine eligible fronts carries at most six window boxes") {
    WorldMesh street;
    std::vector<Vec3> homes;
    for (int i = 0; i < 9; ++i)
        homes.push_back(gardenFront(street, i));
    auto bare = street, single = street;
    const auto base = fitGarden(bare, {});
    const auto first = fitGarden(single, std::span(homes).first(1));
    REQUIRE(first > base);
    const auto total = fitGarden(street, homes);
    CHECK(total - base == 6 * (first - base));
    const auto& trim = street.batches.back();
    const auto n = bare.batches.back().vertices.size();
    REQUIRE(trim.vertices.size() > n);
    std::array<bool, 9> occupied{};
    for (const auto& v : std::span(trim.vertices).subspan(n))
        occupied.at(static_cast<std::size_t>(v.x / 384)) = true;
    CHECK(std::ranges::count(occupied, true) == 6);
}
