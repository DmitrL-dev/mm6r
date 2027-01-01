#include "mm6r/assets/surface.h"
#include "mm6r/data/odm.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

MeshBatch mixedRoof() {
    MeshBatch batch;
    const auto face = [&](float nz, float height) {
        const auto i = static_cast<u32>(batch.vertices.size());
        batch.vertices.push_back({.nz = nz});
        batch.vertices.push_back({.x = 160, .nz = nz});
        batch.vertices.push_back({.y = 96, .z = height, .nz = nz});
        batch.indices.insert(batch.indices.end(), {i, i + 1, i + 2});
        batch.lines.insert(batch.lines.end(), {i, i + 1, i + 1, i + 2, i + 2, i});
    };
    face(0.63f, 180);  // pitch
    face(0, 256);      // gable
    face(-0.41f, 256); // inclined tower base
    face(0.96f, 40);   // shallow ledge
    face(-0.41f, 16);  // soffit
    face(0.22f, 160);  // steep trim
    face(0.34f, 120);  // pitch
    face(-1.0f, 0);    // underside
    batch.sectors.push_back(
        {0, 0, static_cast<u32>(batch.indices.size()), 0, static_cast<u32>(batch.lines.size())});
    return batch;
}

TEST_CASE("Facade: only the slopes and deep corbels use the alternate outdoor materials") {
    const auto batch = mixedRoof();
    std::vector<u32> order;
    u32 footings = 0;
    REQUIRE(partitionRoof({}, batch, order, &footings) == 6);
    REQUIRE(footings == 3);
    REQUIRE(order.size() == batch.indices.size());
    CHECK(std::vector<u32>(order.end() - 6, order.end()) == std::vector<u32>{0, 1, 2, 18, 19, 20});
    CHECK(std::vector<u32>(order.end() - 9, order.end() - 6) == std::vector<u32>{6, 7, 8});
    for (std::size_t i = 0; i < order.size(); i += 3) {
        CHECK(order[i + 1] == order[i] + 1);
        CHECK(order[i + 2] == order[i] + 2);
    }
    std::ranges::sort(order);
    CHECK(order == batch.indices);
    CHECK(partitionRoof({}, batch, order) == 6);
}

TEST_CASE("Facade: a sector can consist entirely of the alternate roof material") {
    auto batch = mixedRoof();
    for (auto& v : batch.vertices)
        v.nz = 0.65f;
    std::vector<u32> indices;
    u32 footings = 0;
    CHECK(partitionRoof({}, batch, indices, &footings) == batch.indices.size());
    CHECK(footings == 0);
    CHECK(indices == batch.indices);
}

TEST_CASE(
    "Facade: roof partition rejects non-static, indoor and incomplete batches without writing indices") {
    auto batch = mixedRoof();
    WorldMesh mesh;
    SUBCASE("indoor") {
        mesh.faces.emplace_back();
    }
    SUBCASE("second sector") {
        batch.sectors.emplace_back();
    }
    SUBCASE("indoor sector") {
        batch.sectors.front().sector = 1;
    }
    SUBCASE("partial sector") {
        batch.sectors.front().indexCount -= 3;
    }
    SUBCASE("incomplete triangle") {
        batch.indices.pop_back();
        --batch.sectors.front().indexCount;
    }
    SUBCASE("invalid corner") {
        batch.indices.back() = 5000;
    }
    SUBCASE("keyed") {
        batch.colorKey = true;
    }
    SUBCASE("terrain") {
        batch.terrain = true;
    }
    SUBCASE("water") {
        batch.water = true;
    }
    SUBCASE("animation") {
        batch.animation.emplace_back();
    }
    SUBCASE("flat") {
        for (auto& v : batch.vertices)
            v.nz = 1;
    }
    std::vector<u32> order{21};
    u32 footings = 123;
    CHECK(partitionRoof(mesh, batch, order, &footings) == 0);
    CHECK(footings == 0);
    CHECK(order == std::vector<u32>{21});
}

TEST_CASE("Facade: quarry quadrants stay isolated and their material response follows the finish") {
    ArchitectureArt art;
    core::Image base(64, 64);
    std::ranges::fill(base.pixels(), core::Rgba8{108, 76, 53, 255});
    CHECK(streetMap(StreetFinish::Gravel, base, art).empty());
    art.quarry = core::Image(128, 128);
    for (u32 y = 0; y < 128; ++y) {
        for (u32 x = 0; x < 128; ++x) {
            const auto grain = static_cast<u8>(55 + x);
            art.quarry.at(x, y) =
                y < 64 ? (x < 64 ? core::Rgba8{45, 72, 142, 255} : core::Rgba8{grain, 165, 168, 255})
                       : (x < 64 ? core::Rgba8{132, 77, 48, 255} : core::Rgba8{grain, 98, 81, 255});
        }
    }
    for (auto kind :
         {StreetFinish::Eaves, StreetFinish::Slate, StreetFinish::Limestone, StreetFinish::Gravel}) {
        auto tile = streetMap(kind, base, art);
        REQUIRE(tile.width() == 256);
        REQUIRE(tile.height() == 256);
        for (const auto p : {tile.at(0, 0), tile.at(127, 110), tile.at(255, 255)}) {
            CHECK(p.a == 255);
            if (kind == StreetFinish::Slate)
                CHECK(p.b > p.r);
            else if (kind == StreetFinish::Limestone)
                CHECK(p.g > 120);
            else
                CHECK(p.r > p.b);
        }
        if (kind == StreetFinish::Gravel) {
            CHECK(tile.at(0, 32) == tile.at(255, 32));
            CHECK(tile.at(220, 0) == tile.at(220, 255));
        }
    }
    const auto slate = streetSurfaceMap(StreetFinish::Slate, base);
    const auto grit = streetSurfaceMap(StreetFinish::Gravel, base);
    REQUIRE(slate.width() == base.width());
    REQUIRE(grit.height() == base.height());
    CHECK(slate.at(0, 0).b + 35 < grit.at(0, 0).b);
    CHECK(slate.at(0, 0).a == 1);
    CHECK(grit.at(0, 0).a == 1);
    base.at(0, 0).a = 0;
    CHECK(streetMap(StreetFinish::Slate, base, art).empty());
}

TEST_CASE("Facade: gravel keeps the road exit on only the painted side of a junction") {
    ArchitectureArt art;
    art.quarry = core::Image(64, 64);
    std::ranges::fill(art.quarry.pixels(), core::Rgba8{135, 120, 98, 255});
    core::Image base(32, 32);
    std::ranges::fill(base.pixels(), core::Rgba8{95, 71, 52, 255});
    for (u32 x = 0; x < 16; ++x) {
        for (u32 y = 10; y < 22; ++y)
            base.at(x, y) = {170, 155, 130, 255};
    }
    const auto road = streetMap(StreetFinish::Gravel, base, art);
    REQUIRE_FALSE(road.empty());
    const auto onPath = road.at(0, road.height() / 2);
    const auto onVerge = road.at(road.width() - 1, road.height() / 2);
    CHECK(onPath.r > onVerge.r + 35);
    CHECK(onPath.g > onVerge.g + 35);
}

TEST_CASE("Facade: gravel takes the tone of its tile without ruling the street along the joints") {
    ArchitectureArt art;
    art.quarry = core::Image(64, 64);
    std::ranges::fill(art.quarry.pixels(), core::Rgba8{135, 120, 98, 255});
    // A tile a little lighter to the east, with a dark joint along two sides.
    core::Image base(64, 64);
    for (u32 y = 0; y < 64; ++y)
        for (u32 x = 0; x < 64; ++x)
            base.at(x, y) = x == 0 || y == 0 ? core::Rgba8{40, 30, 22, 255}
                                             : core::Rgba8{static_cast<u8>(104 + x / 8), 74, 56, 255};
    const auto tile = streetMap(StreetFinish::Gravel, base, art);
    REQUIRE(tile.width() == 256);
    const int middle = tile.at(128, 128).r;
    for (u32 i = 0; i < 256; i += 5) {
        // The two sides which meet in the street are of one tone.
        CHECK(std::abs(tile.at(0, i).r - tile.at(255, i).r) <= 3);
        CHECK(std::abs(tile.at(i, 0).g - tile.at(i, 255).g) <= 3);
        // Of a joint 64 levels deep no dark line is left.
        CHECK(tile.at(2, i).r > middle - 26);
    }
}

TEST_CASE("Facade: lime follows the depth and spacing of the timber around each panel") {
    ArchitectureArt art;
    art.street = core::Image(128, 128);
    art.detail = core::Image(128, 128);
    std::ranges::fill(art.detail.pixels(), core::Rgba8{80, 60, 40, 255});
    for (u32 y = 0; y < 128; ++y)
        for (u32 x = 0; x < 128; ++x)
            art.street.at(x, y) = y >= 64  ? core::Rgba8{200, 200, 200, 255}
                                  : x < 64 ? core::Rgba8{160, 40, 20, 255}
                                           : core::Rgba8{32, 64, 96, 255};
    const auto make = [&](StreetFinish finish, u32 width) {
        core::Image base(width, 256);
        std::ranges::fill(base.pixels(), core::Rgba8{112, 72, 56, 255});
        return streetMap(finish, base, art);
    };
    const auto plain = make(StreetFinish::Plaster, 128);
    const auto wide = make(StreetFinish::Plaster, 256);
    const auto framed = make(StreetFinish::Timber, 128);
    const auto window = make(StreetFinish::Window, 128);
    REQUIRE(plain.width() == 256);
    REQUIRE(wide.width() == 512);
    REQUIRE(framed.height() == 512);
    REQUIRE(window.height() == 512);
    // Six map units from the nearest post, independent of the bay width.
    const int edge = plain.at(25, 373).r;
    CHECK(std::abs(edge - wide.at(38, 373).r) <= 3);
    CHECK(edge + 14 < plain.at(128, 373).r);

    // Upper and lower cheeks are recessed only next to a real brace.
    for (u32 y : {154u, 199u})
        CHECK(framed.at(128, y).r + 25 < plain.at(128, y).r);
    CHECK(framed.at(128, 176).r == 71);
    CHECK(std::abs(framed.at(128, 270).r - plain.at(128, 270).r) < 5);
    // The stone sill projects farther than the timber rail. Preserve
    // the original glazing and keep the metal channel opaque on lime.
    CHECK(window.at(128, 349).r + 6 < plain.at(128, 349).r);
    CHECK(window.at(128, 349).r + 12 < window.at(128, 378).r);
    CHECK(window.at(80, 160).b == 96);
    CHECK(window.at(80, 64).b < window.at(80, 160).b);
    CHECK(window.at(80, 313).b < window.at(80, 160).b);
    CHECK(window.at(30, 160).b == window.at(225, 160).b);
    CHECK(window.at(30, 160).b < window.at(80, 160).b);
    CHECK(window.at(60, 356).r + 12 < window.at(76, 356).r);
    CHECK(window.at(60, 356).r == window.at(195, 356).r);
    const auto finish = streetSurfaceMap(StreetFinish::Window, window);
    CHECK(finish.at(80, 160).a > 210);
    CHECK(finish.at(128, 349).a == 1);
}

TEST_CASE("Facade: limewash keeps the tone of its render without the blotches or a gleam") {
    ArchitectureArt art;
    art.street = core::Image(128, 128);
    art.detail = core::Image(128, 128);
    std::ranges::fill(art.detail.pixels(), core::Rgba8{80, 60, 40, 255});
    const core::Rgba8 clean{230, 207, 161, 255}, stain{130, 117, 91, 255};
    for (u32 y = 0; y < 128; ++y)
        for (u32 x = 0; x < 128; ++x)
            art.street.at(x, y) = (x / 8 + y / 8) % 2 ? clean : stain;
    core::Image base(128, 256);
    std::ranges::fill(base.pixels(), core::Rgba8{112, 72, 56, 255});
    const auto lime = streetMap(StreetFinish::Plaster, base, art);
    REQUIRE(lime.width() == 256);
    REQUIRE(lime.height() == 512);
    // The open field between the head plate and the rail, clear of timber.
    int low = 255, high = 0;
    for (u32 y = 120; y < 230; ++y) {
        for (u32 x = 80; x < 176; ++x) {
            low = std::min<int>(low, lime.at(x, y).r);
            high = std::max<int>(high, lime.at(x, y).r);
        }
    }
    CHECK(high - low < 50);
    CHECK(low > 115);
    CHECK(high < 185);

    core::Image pale(8, 8), dark(8, 8);
    std::ranges::fill(pale.pixels(), core::Rgba8{200, 190, 165, 255});
    std::ranges::fill(dark.pixels(), core::Rgba8{70, 50, 35, 255});
    const auto chalk = streetSurfaceMap(StreetFinish::Plaster, pale);
    CHECK(chalk.at(4, 4).b > 200);
    CHECK(chalk.at(4, 4).a == 1);
    CHECK(streetSurfaceMap(StreetFinish::Timber, pale).at(4, 4).b == chalk.at(4, 4).b);
    const auto oak = streetSurfaceMap(StreetFinish::Timber, dark);
    CHECK(oak.at(4, 4).b == surfaceMap(dark, false, false).at(4, 4).b);
}

TEST_CASE("Facade: the relief of pale lime is damped and that of other finishes is kept") {
    core::Image wall(8, 8);
    for (u32 y = 0; y < 8; ++y) {
        for (u32 x = 0; x < 8; ++x) {
            const auto grey = static_cast<u8>(x % 4 < 2 ? 210 : 180);
            wall.at(x, y) = {grey, grey, grey, 255};
        }
    }
    const int plain = surfaceMap(wall, false, false).at(1, 4).r - 128;
    REQUIRE(plain > 10);
    for (auto finish : {StreetFinish::Plaster, StreetFinish::Timber, StreetFinish::Window}) {
        const int slope = streetSurfaceMap(finish, wall).at(1, 4).r - 128;
        CHECK(slope > 0);
        CHECK(2 * slope < plain);
    }
    CHECK(streetSurfaceMap(StreetFinish::Masonry, wall).at(1, 4).r - 128 == plain);
}

TEST_CASE("Facade: a narrow door hangs its leaf below a rail and a leaded overlight") {
    ArchitectureArt art;
    art.detail = core::Image(128, 128);
    art.street = core::Image(128, 128);
    std::ranges::fill(art.detail.pixels(), core::Rgba8{80, 60, 40, 255});
    // Red boards with a grey kick plate at their foot, and blue glass.
    for (u32 y = 0; y < 128; ++y)
        for (u32 x = 0; x < 128; ++x)
            art.street.at(x, y) = x >= 64  ? core::Rgba8{32, 64, 96, 255}
                                  : y > 58 ? core::Rgba8{90, 90, 90, 255}
                                           : core::Rgba8{160, 40, 20, 255};
    const auto leaf = doorBay(art, .5f, .7f), plate = doorBay(art, .5f, .995f);
    const auto rail = doorBay(art, .5f, kDoorRail), glass = doorBay(art, .5f, .17f);
    const auto mullion = doorBay(art, .363f, .17f);
    CHECK(leaf.r > 4 * leaf.b);
    CHECK(leaf.r > 120);
    // The leaf is cut shorter in the middle and still ends at its foot.
    CHECK(std::abs(plate.r - plate.b) < 1);
    CHECK(rail.r == doctest::Approx(2 * rail.b));
    CHECK(mullion.r == doctest::Approx(2 * mullion.b));
    CHECK(glass.b > 2 * glass.r);
    for (const float u : {.5f - .2734f, .5f + .2734f})
        CHECK(doorBay(art, u, .17f).b > 80);
    // A grown person is half as high as the bay and passes under the rail.
    CHECK(256 * (1 - kDoorRail) > 1.25f * 130);
    CHECK(256 * (1 - kDoorRail) < 1.5f * 130);

    core::Image bay(128, 256), gate(256, 256);
    std::ranges::fill(bay.pixels(), core::Rgba8{96, 80, 72, 255});
    std::ranges::fill(gate.pixels(), core::Rgba8{96, 80, 72, 255});
    const auto door = streetMap(StreetFinish::Door, bay, art);
    REQUIRE(door.width() == 256);
    REQUIRE(door.height() == 512);
    CHECK(door.at(128, 86).b > door.at(128, 86).r);
    CHECK(door.at(128, 360).r > door.at(128, 360).b);
    // A wide gate keeps its leaf up to the head.
    const auto wide = streetMap(StreetFinish::Door, gate, art);
    REQUIRE(wide.width() == 512);
    CHECK(wide.at(256, 86).r > wide.at(256, 86).b);

    // The glass gleams, flat and clear, for a room lies behind it. Leaf, rail
    // and frame let nothing through, and neither does any part of a gate.
    const auto finish = streetSurfaceMap(StreetFinish::Door, door);
    CHECK(finish.at(128, 86).b <= 80);
    CHECK(finish.at(128, 86).r == 128);
    CHECK(finish.at(128, 86).a == 255);
    CHECK(finish.at(128, 360).b > 150);
    for (u32 y = 0; y < finish.height(); ++y)
        for (u32 x = 0; x < finish.width(); ++x)
            if ((y < 38 || y > 130 || x < 26 || x > 230) && finish.at(x, y).a != 1)
                FAIL("Something besides the overlight is transparent");
    const auto solid = streetSurfaceMap(StreetFinish::Door, wide);
    CHECK(std::ranges::all_of(solid.pixels(), [](auto p) { return p.a == 1; }));
    // The same picture drawn square, as an added entrance has it.
    core::Image panel(256, 256);
    for (u32 y = 0; y < 256; ++y)
        for (u32 x = 0; x < 256; ++x)
            panel.at(x, y) = door.at(x, 2 * y);
    const auto added = doorSurfaceMap(panel);
    CHECK(added.at(128, 43).a == 255);
    CHECK(added.at(128, 180).a == 1);
}

TEST_CASE("Facade: the shade at the foot of a house follows the soil and turns round its corners") {
    constexpr float d = data::kOdmCellSize;
    WorldMesh mesh;
    // Level in the west. In the east the ground climbs by one unit in four.
    MeshBatch land;
    land.terrain = true;
    for (const float x : {-d, 0.f, d})
        for (const float y : {-d, 0.f, d})
            land.vertices.push_back({x, y, x > 0 ? 64 + x / 4 : 64.f});
    mesh.batches.push_back(land);
    const GroundLevel soil(mesh);
    CHECK(groundContact(mesh, soil).indices.empty());
    // A house sunk into the ground, 400 by 200 and with four equal walls.
    const auto wall = [](Vec2 left, Vec2 right) {
        MeshBatch b;
        const Vec2 along = (right - left) / std::hypot(right.x - left.x, right.y - left.y);
        for (const float z : {40.f, 320.f})
            for (const auto p : {z < 100 ? left : right, z < 100 ? right : left})
                b.vertices.push_back({p.x, p.y, z, 0, 0, 0, along.y, -along.x, 0});
        b.lines = {0, 1, 1, 2, 2, 3, 3, 0};
        b.indices = {0, 1, 2, 0, 2, 3};
        b.sectors.push_back({0, 0, 6, 0, 8});
        return b;
    };
    const std::array<Vec2, 4> plan{{{-200, -100}, {200, -100}, {200, 100}, {-200, 100}}};
    for (std::size_t i = 0; i < plan.size(); ++i)
        mesh.batches.push_back(wall(plan.at(i), plan.at((i + 1) % 4)));

    const auto band = groundContact(mesh, soil);
    REQUIRE(!band.indices.empty());
    REQUIRE(band.indices.size() % 3 == 0);
    for (const auto& p : band.vertices) {
        const float x = std::max(std::abs(p.x) - 200, 0.f), y = std::max(std::abs(p.y) - 100, 0.f);
        CHECK(std::hypot(x, y) == doctest::Approx(60 * p.away).epsilon(1e-4));
        CHECK(p.depth == doctest::Approx(1));
        REQUIRE(soil.at({p.x, p.y}).has_value());
        CHECK(p.z == doctest::Approx(*soil.at({p.x, p.y}) + .8f));
    }
    // It lies on the ground between its corners too, and covers every part
    // of it once: four strips and a quarter turn at each corner.
    float area = 0;
    for (std::size_t i = 0; i < band.indices.size(); i += 3) {
        const auto& a = band.vertices.at(band.indices[i]);
        const auto& b = band.vertices.at(band.indices[i + 1]);
        const auto& c = band.vertices.at(band.indices[i + 2]);
        const float part = .5f * ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
        CHECK(part > 0);
        area += part;
        const auto ground = soil.at({(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3});
        REQUIRE(ground.has_value());
        CHECK((a.z + b.z + c.z) / 3 == doctest::Approx(*ground + .8f));
    }
    CHECK(area == doctest::Approx(1200 * 60 + 4 * 3600 * std::sin(.7853982f)));

    SUBCASE("A single wall ends in a half turn on either side") {
        mesh.batches.resize(2);
        const auto alone = groundContact(mesh, soil);
        REQUIRE(!alone.vertices.empty());
        const auto ends = std::ranges::minmax_element(alone.vertices, {}, &GroundContact::Vertex::x);
        CHECK(ends.min->x == doctest::Approx(-260));
        CHECK(ends.max->x == doctest::Approx(260));
    }
    SUBCASE("An upper storey casts none") {
        for (auto& b : mesh.batches)
            for (auto& v : b.vertices)
                v.z += b.terrain ? 0.f : 200.f;
        CHECK(groundContact(mesh, soil).indices.empty());
    }
    SUBCASE("Nor does a wall that rises from the water") {
        MeshBatch lake;
        lake.terrain = lake.water = true;
        for (const float x : {-d, 0.f})
            for (const float y : {0.f, d}) {
                const auto first = static_cast<u32>(lake.vertices.size());
                lake.vertices.push_back({x, y, 64});
                lake.indices.insert(lake.indices.end(), 6, first);
            }
        mesh.batches.push_back(lake);
        CHECK(groundContact(mesh, soil).indices.empty());
    }
    SUBCASE("Nor anything indoors") {
        mesh.faces.emplace_back();
        CHECK(groundContact(mesh, soil).indices.empty());
    }
}

TEST_CASE("Facade: the ground is trodden before a door on the street, and nowhere else") {
    constexpr float d = data::kOdmCellSize;
    WorldMesh mesh;
    // The ground falls from north to south, and the east half is steeper.
    MeshBatch land;
    land.terrain = true;
    for (const float x : {-d, 0.f, d})
        for (const float y : {-d, 0.f, d})
            land.vertices.push_back({x, y, 256 + y * (x > 0 ? .25f : .125f)});
    mesh.batches.push_back(land);
    const GroundLevel soil(mesh);
    const auto panel = [](float left, float right, float foot, bool door) {
        MeshBatch b;
        b.vertices = {{left, 40, foot}, {right, 40, foot}, {right, 40, foot + 256}, {left, 40, foot + 256}};
        for (auto& v : b.vertices)
            v.ny = -1;
        b.lines = {0, 1, 1, 2, 2, 3, 3, 0};
        b.indices = {0, 1, 2, 0, 2, 3};
        b.sectors.push_back({0, 0, 6, 0, 8});
        if (door)
            b.clickableFaces.push_back(0);
        return b;
    };
    const auto worn = [&] {
        auto path = groundContact(mesh, soil);
        std::erase_if(path.vertices, [](const auto& p) { return p.depth >= 0; });
        return path.vertices;
    };
    const float foot = *soil.at({0, 40});
    mesh.batches.push_back(panel(-64, 64, foot, false));
    CHECK(worn().empty());
    mesh.batches.back().clickableFaces.push_back(0);
    const auto path = worn();
    REQUIRE(!path.empty());
    float least = 0, most = 0, end = 40;
    for (const auto& p : path) {
        CHECK(p.y < 40.01f);
        CHECK(p.depth >= -1);
        CHECK(p.away >= 0);
        CHECK(p.away <= 1);
        CHECK(p.z == doctest::Approx(*soil.at({p.x, p.y}) + .8f));
        least = std::min(least, p.x);
        most = std::max(most, p.x);
        end = std::min(end, p.y);
    }
    // As wide as the door and a little more, and longer than a person.
    CHECK(most > 64);
    CHECK(most < 90);
    CHECK(least == doctest::Approx(-most));
    CHECK(end < 40 - 130);
    // It lies on the slope between its corners too, across every fold.
    const auto whole = groundContact(mesh, soil);
    for (std::size_t i = 0; i < whole.indices.size(); i += 3) {
        const auto& a = whole.vertices.at(whole.indices[i]);
        const auto& b = whole.vertices.at(whole.indices[i + 1]);
        const auto& c = whole.vertices.at(whole.indices[i + 2]);
        if (std::min({a.depth, b.depth, c.depth}) >= 0)
            continue;
        const auto ground = soil.at({(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3});
        REQUIRE(ground.has_value());
        CHECK((a.z + b.z + c.z) / 3 == doctest::Approx(*ground + .8f));
        CHECK((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 0);
    }

    SUBCASE("Two leaves share one path") {
        mesh.batches.push_back(panel(64, 192, foot, true));
        const auto both = worn();
        CHECK(std::ranges::count_if(both, [](const auto& p) { return p.away == 0 && p.x == 64; }) > 0);
        CHECK(std::ranges::none_of(both, [](const auto& p) { return p.away == 0 && p.x == 0; }));
    }
    SUBCASE("A door on a landing has none") {
        for (auto& v : mesh.batches.back().vertices)
            v.z += 128;
        CHECK(worn().empty());
    }
    SUBCASE("Nor has a sign") {
        for (auto& v : mesh.batches.back().vertices)
            v.z = std::min(v.z, foot + 96);
        CHECK(worn().empty());
    }
    SUBCASE("An entrance added to a wall has one") {
        mesh.batches.back().clickableFaces.clear();
        const std::array<DoorPanel, 1> added{{{{0, 40, foot + 112}, {0, -1, 0}, 80, 224}}};
        addDoorPanels(mesh, added);
        CHECK(!worn().empty());
    }
}

TEST_CASE("Facade: walls learn their height above the soil unless the ground under them is uneven") {
    WorldMesh mesh;
    CHECK(GroundLevel(mesh).empty());
    auto& land = mesh.batches.emplace_back();
    land.terrain = true;
    constexpr float d = data::kOdmCellSize;
    // Level in the west. In the east it climbs by one unit in four.
    for (const float x : {-d, 0.f, d})
        for (const float y : {-d, 0.f, d})
            land.vertices.push_back({x, y, x > 0 ? 64 + x / 4 : 64.f});
    const GroundLevel soil(mesh);
    REQUIRE_FALSE(soil.empty());
    REQUIRE(soil.at({-100, 50}).has_value());
    CHECK(*soil.at({-100, 50}) == doctest::Approx(64));
    REQUIRE(soil.at({256, -130}).has_value());
    CHECK(*soil.at({256, -130}) == doctest::Approx(128));
    CHECK_FALSE(soil.at({2 * d, 0}).has_value());
    CHECK_FALSE(soil.at({-90 * d, 0}).has_value());

    const std::vector<u32> indices{0, 1, 2, 0, 2, 3};
    const auto wall = [](float left, float right, float foot) {
        return std::vector<WorldVertex>{
            {left, 10, foot}, {right, 10, foot}, {right, 10, foot + 256}, {left, 10, foot + 256}};
    };
    // A footing sunk sixteen units into level ground.
    auto level = wall(-300, -100, 48);
    REQUIRE(soil.mark(level, indices) == 4);
    CHECK(level[0].darkness == doctest::Approx(-(kClearanceMark - 16)));
    CHECK(level[2].darkness == doctest::Approx(-(kClearanceMark + 240)));
    // An even slope is as straight as the interpolation across the wall.
    auto slope = wall(0, 400, 64);
    REQUIRE(soil.mark(slope, indices) == 4);
    CHECK(slope[1].darkness == doctest::Approx(-(kClearanceMark - 100)));
    // The foot of the slope lies under the middle of this one.
    auto bent = wall(-400, 400, 60);
    CHECK(soil.mark(bent, indices) == 0);
    CHECK(std::ranges::all_of(bent, [](const auto& v) { return v.darkness == 0; }));
    // High above the same ground the difference cannot show.
    auto raised = wall(-400, 400, 600);
    CHECK(soil.mark(raised, indices) == 4);
    auto outside = wall(600, 700, 64);
    CHECK(soil.mark(outside, indices) == 0);
    // One bad face leaves the marks of its neighbour alone.
    auto both = wall(-300, -100, 48);
    both.insert(both.end(), bent.begin(), bent.end());
    CHECK(soil.mark(both, std::vector<u32>{0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7}) == 4);
    CHECK(soil.mark(level, std::vector<u32>{0, 1, 9}) == 0);
    mesh.faces.emplace_back();
    CHECK(GroundLevel(mesh).empty());
}

TEST_CASE("Facade: the bevels turn into each pointed light and stay opaque") {
    // A uniform cool swatch has no pre-existing normal or painted shadow.
    core::Image colour(256, 512);
    std::ranges::fill(colour.pixels(), core::Rgba8{48, 64, 76, 255});
    const auto glass = streetSurfaceMap(StreetFinish::Window, colour);
    REQUIRE(glass.width() == 256);
    REQUIRE(glass.height() == 512);
    for (const auto x : {80u, 175u}) {
        CHECK(glass.at(x, 74).g > 160);
        CHECK(glass.at(x, 74).a == 1);
        CHECK(glass.at(x, 301).g < 96);
        CHECK(glass.at(x, 301).a == 1);
        const auto pane = glass.at(x, 160);
        CHECK(pane.a == 255);
        CHECK(pane.r == 128);
        CHECK(pane.g == 128);
    }
    CHECK(glass.at(40, 160).r > 160);
    CHECK(glass.at(215, 160).r < 96);
    CHECK(glass.at(40, 160).a == 1);
    CHECK(glass.at(215, 160).a == 1);
    CHECK(glass.at(36, 160).r < 128);
    CHECK(glass.at(219, 160).r > 128);
}

TEST_CASE("Facade: only glass transmits room light and coverage survives mip generation") {
    core::Image colour(128, 256);
    // Cool paint on the exterior wall and frame must not glow. The lead
    // and timber within the glazed area must also remain opaque.
    std::ranges::fill(colour.pixels(), core::Rgba8{48, 64, 76, 255});
    colour.at(88, 94) = {90, 79, 63, 255};
    colour.at(88, 95) = {58, 59, 58, 255};
    colour.at(88, 96) = {14, 18, 22, 255};
    const auto glass = streetSurfaceMap(StreetFinish::Window, colour);
    const auto wood = streetSurfaceMap(StreetFinish::Timber, colour);
    REQUIRE(glass.width() == colour.width());
    CHECK(glass.at(38, 94).a >= 210);
    CHECK(glass.at(90, 94).a >= 210);
    CHECK(glass.at(38, 94).b < wood.at(38, 94).b);
    CHECK(glass.at(38, 94).r == wood.at(38, 94).r);
    CHECK(glass.at(38, 94).g == wood.at(38, 94).g);
    CHECK(std::ranges::all_of(wood.pixels(), [](auto p) { return p.a == 1; }));
    CHECK(glass.at(64, 94).a == 1);
    CHECK(glass.at(14, 94).a == 1);
    CHECK(glass.at(20, 45).a == 1);
    CHECK(glass.at(38, 157).a == 1);
    CHECK(glass.at(38, 190).a == 1);
    for (u32 y = 94; y <= 96; ++y)
        CHECK(glass.at(88, y).a == 1);
    auto mip = core::downsample(glass);
    while (mip.width() > 1 || mip.height() > 1)
        mip = core::downsample(mip);
    CHECK(mip.at(0, 0).a > 30);
    CHECK(mip.at(0, 0).a < 100);
}

TEST_CASE("Facade: paving wears only on exposed sides including re-entrant corners") {
    std::vector<WorldVertex> vertices;
    std::vector<u32> indices;
    constexpr float size = data::kOdmCellSize;
    const auto cell = [&](float x, float y) {
        const auto first = static_cast<u32>(vertices.size());
        vertices.insert(vertices.end(),
                        {{x, y, 0}, {x + size, y, 0}, {x + size, y - size, 0}, {x, y - size, 0}});
        indices.insert(indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    };
    cell(0, 0);
    SUBCASE("Ground queries retain all batches and respect cell boundaries") {
        PavedGround paving;
        markPavingEdges(vertices, indices, &paving);
        CHECK(paving.contains({0, 0}));
        CHECK(paving.contains({size - 1, 1 - size}));
        CHECK_FALSE(paving.contains({-1, 0}));
        CHECK_FALSE(paving.contains({0, 1}));
        CHECK_FALSE(paving.contains({size, 0}));
        CHECK_FALSE(paving.contains({0, -size}));
        cell(-size, -size);
        markPavingEdges(vertices, std::span(indices).last(6), &paving);
        CHECK(paving.contains({-1, -size}));
        CHECK(paving.contains({0, 0}));
    }
    SUBCASE("isolated") {
        vertices.push_back({.darkness = 21});
        markPavingEdges(vertices, indices);
        CHECK(vertices[0].darkness == -255);
        CHECK(vertices[3].darkness == -255);
        CHECK(vertices.back().darkness == 21);
    }
    SUBCASE("inner corner") {
        for (int i = -1; i <= 1; ++i) {
            for (int j = -1; j <= 1; ++j) {
                if ((i != 0 || j != 0) && !(i == -1 && j == 1))
                    cell(i * size, j * size);
            }
        }
        markPavingEdges(vertices, indices);
        CHECK(vertices[0].darkness == -16);
        CHECK(vertices[1].darkness == -16);
        cell(-size, size);
        markPavingEdges(vertices, indices);
        CHECK(vertices[0].darkness == 0);
    }
    SUBCASE("malformed upload") {
        indices.back() = 40;
        PavedGround paving;
        markPavingEdges(vertices, indices, &paving);
        CHECK_FALSE(paving.contains({0, 0}));
        CHECK(vertices[0].darkness == 0);
    }
}

TEST_CASE("Facade: verge coverage follows the dirt texel and preserves similarly coloured sand") {
    core::Image base(8, 8), dirt(8, 8);
    std::ranges::fill(dirt.pixels(), core::Rgba8{115, 78, 60, 255});
    std::ranges::fill(base.pixels(), core::Rgba8{118, 79, 62, 255});
    base.at(0, 0) = {182, 144, 89, 255};
    base.at(0, 1) = {75, 101, 49, 255};
    base.at(0, 2) = {127, 86, 69, 255};
    const auto mask = vergeSurfaceMap(base, dirt);
    REQUIRE(mask.width() == base.width());
    CHECK(mask.at(0, 0).a == 1);
    CHECK(mask.at(0, 1).a == 1);
    CHECK(mask.at(0, 2).a > 1);
    CHECK(mask.at(0, 2).a < 255);
    CHECK(mask.at(0, 3).a == 255);
    CHECK(vergeSurfaceMap(base, {}).empty());
    CHECK(vergeSurfaceMap(base, core::Image(8, 4)).empty());
}
} // namespace
