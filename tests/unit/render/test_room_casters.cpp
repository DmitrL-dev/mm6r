#include "mm6r/assets/furnishings.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/game/building.h"
#include "mm6r/render/room_casters.h"
#include "mm6r/render/room_light.h"

#include <doctest/doctest.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace mm6r;
using assets::InteriorStyle;
using render::CasterCell;
using render::IndexRun;
using render::RoomCasters;

struct House {
    assets::WorldMesh mesh;
    render::RoomShell shell;
};

House house(const std::string& type, Vec2 size, InteriorStyle style = InteriorStyle::Timber) {
    game::BuildingDoor door;
    door.size = size;
    const auto plan = game::buildingRoom(door, false, static_cast<game::RoomStyle>(style));
    const auto& map = plan.map.geometry;
    const auto any = [](std::string_view) -> std::optional<IVec2> { return IVec2(256, 256); };
    House out;
    out.shell = render::roomShell(map, size);
    out.mesh = assets::buildIndoorMesh(map, &plan.map.state, any);
    assets::FurnishingRoom decor;
    decor.size = size;
    decor.type = type;
    decor.style = style;
    REQUIRE_FALSE(assets::addFurnishings(out.mesh, decor).empty());
    return out;
}

using Corners = std::array<float, 9>;

Corners cornersOf(Vec3 a, Vec3 b, Vec3 c) {
    return {a.x, a.y, a.z, b.x, b.y, b.z, c.x, c.y, c.z};
}

// Goes by the bits of the numbers, so that any two triangles have an order.
bool before(const Corners& a, const Corners& b) {
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto left = std::bit_cast<u32>(a[i]), right = std::bit_cast<u32>(b[i]);
        if (left != right)
            return left < right;
    }
    return false;
}

// The triangles of a run, in an order of their own.
std::vector<Corners> trianglesOf(const RoomCasters& room, IndexRun run) {
    std::vector<Corners> out;
    const auto at = [&](u32 i) { return room.positions.at(room.indices.at(i)); };
    for (u32 i = run.first; i + 2 < run.first + run.count; i += 3)
        out.push_back(cornersOf(at(i), at(i + 1), at(i + 2)));
    std::sort(out.begin(), out.end(), before);
    return out;
}

// How many triangles of the screen cover the point `p` of its plane (x and z).
int covering(const RoomCasters& room, Vec2 p) {
    int count = 0;
    for (const auto& t : trianglesOf(room, room.iris)) {
        const std::array<Vec2, 3> v{{{t[0], t[2]}, {t[3], t[5]}, {t[6], t[8]}}};
        int left = 0, right = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            const Vec2 edge = v[(i + 1) % 3] - v[i], to = p - v[i];
            const float turn = edge.x * to.y - edge.y * to.x;
            left += turn > 0;
            right += turn < 0;
        }
        count += left == 3 || right == 3;
    }
    return count;
}
} // namespace

TEST_CASE("roomCasters: a few triangles go to their cells and keep their order there") {
    assets::MeshBatch batch;
    batch.texture = assets::kFurnishingsTexture;
    const auto add = [&](Vec3 p, float size) {
        for (const Vec3& corner : {p, p + Vec3(size, 0, 0), p + Vec3(0, size, 0)}) {
            batch.indices.push_back(static_cast<u32>(batch.vertices.size()));
            batch.vertices.push_back({.x = corner.x, .y = corner.y, .z = corner.z});
        }
    };
    add({10, 10, 400}, 8);
    add({520, 10, 0}, 8);
    add({10, 10, 0}, 8);
    add({528, 10, 0}, 8); // beside the second, with a corner in common
    add({0, 0, 0}, 600);  // too large for a cell
    batch.sectors.push_back({.sector = 1, .indexCount = static_cast<u32>(batch.indices.size())});
    assets::WorldMesh mesh;
    mesh.batches.push_back(batch);

    const auto room = render::roomCasters(mesh);
    CHECK(room.positions.size() == 14);
    CHECK((room.indices == std::vector<u32>{11, 12, 13, 6, 7, 8, 3, 4, 5, 4, 9, 10, 0, 1, 2}));
    REQUIRE(room.cells.size() == 4);
    CHECK(room.cells[0].run == IndexRun{.first = 0, .count = 3});
    CHECK(room.cells[1].run == IndexRun{.first = 3, .count = 3});
    CHECK(room.cells[2].run == IndexRun{.first = 6, .count = 6});
    CHECK(room.cells[3].run == IndexRun{.first = 12, .count = 3});
    CHECK((room.cells[2].low == Vec3(520, 10, 0)));
    CHECK((room.cells[2].high == Vec3(536, 18, 0)));
    CHECK(room.room == IndexRun{.first = 0, .count = 15});
    CHECK(room.iris == IndexRun{});
}

TEST_CASE("roomCasters: every triangle of a room is there once, in cells that hold it") {
    // Of two storeys each. Each stage is printed before it starts, for a crash
    // leaves nothing of what CAPTURE holds.
    for (const auto kind : {InteriorStyle::Timber, InteriorStyle::Tower, InteriorStyle::Vault}) {
        const int style = static_cast<int>(kind);
        CAPTURE(style);
        MESSAGE("style ", style, ": building the house");
        const auto home = house("Tavern", {960, 1216}, kind);

        MESSAGE("style ", style, ": reading ", home.mesh.batches.size(), " batches");
        std::vector<Corners> wanted;
        for (const auto& batch : home.mesh.batches) {
            if (!render::castsInRoom(batch))
                continue;
            const auto at = [&](std::size_t i) {
                const auto& v = batch.vertices.at(batch.indices.at(i));
                if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z))
                    FAIL("A corner of ", batch.texture, " is nowhere");
                return Vec3(v.x, v.y, v.z);
            };
            for (std::size_t i = 0; i < batch.indices.size(); i += 3)
                wanted.push_back(cornersOf(at(i), at(i + 1), at(i + 2)));
        }
        MESSAGE("style ", style, ": sorting ", wanted.size(), " triangles");
        std::sort(wanted.begin(), wanted.end(), before);
        MESSAGE("style ", style, ": merging them into one mesh");
        const auto room = render::roomCasters(home.mesh);
        MESSAGE("style ", style, ": comparing ", room.cells.size(), " cells");
        REQUIRE_FALSE(room.cells.empty());
        const u32 end = room.cells.back().run.first + room.cells.back().run.count;
        CHECK((trianglesOf(room, {.first = 0, .count = end}) == wanted));
        // Each corner is kept once, so the buffer is a fraction of the ordinary one.
        CHECK(2 * room.positions.size() < room.indices.size());

        u32 next = 0, most = 0;
        for (const auto& cell : room.cells) {
            CHECK(cell.run.first == next);
            CHECK(cell.run.count > 0);
            CHECK(cell.run.count % 3 == 0);
            most = std::max(most, cell.run.count);
            next += cell.run.count;
            for (u32 i = cell.run.first; i < next; ++i) {
                const Vec3 p = room.positions.at(room.indices.at(i));
                if (glm::clamp(p, cell.low, cell.high) != p)
                    FAIL("A corner lies outside the box of its cell");
            }
        }
        // Enough of them for a lamp to leave most of the house out.
        CHECK(room.cells.size() > 20);
        CHECK(2 * most < end);
    }
}

TEST_CASE("roomCasters: the glass stays out, and a map without furniture has none") {
    auto home = house("House R1", {640, 736});
    int panes = 0;
    for (const auto& batch : home.mesh.batches) {
        const bool glass = batch.texture == "#room-window";
        panes += glass;
        CHECK(render::castsInRoom(batch) != glass);
    }
    CHECK(panes == 1);
    const auto room = render::roomCasters(home.mesh);
    CHECK(room.iris == IndexRun{});
    CHECK(room.room == IndexRun{.first = 0, .count = static_cast<u32>(room.indices.size())});

    // An ordinary cave keeps drawing each of its batches by itself.
    std::erase_if(home.mesh.batches, [](const auto& b) { return b.texture == assets::kFurnishingsTexture; });
    const auto bare = render::roomCasters(home.mesh);
    CHECK(bare.cells.empty());
    CHECK(bare.indices.empty());
}

TEST_CASE("roomCasters: the sun sees the round window of a chapel open and the wall round it closed") {
    const auto home = house("Temple", {832, 1216}, InteriorStyle::Vault);
    const auto room = render::roomCasters(home.mesh);
    const Vec4 rose = home.shell.rose; // its plane, its middle, its radius, the way it faces
    REQUIRE(rose.w == -1);
    REQUIRE(room.iris.count > 0);
    CHECK(room.room.count > 0);
    CHECK(room.iris.first + room.iris.count == room.indices.size());

    // What stands before the glass ends there. The wall behind it does not count.
    for (const auto& t : trianglesOf(room, room.room)) {
        if (std::min({t[1], t[4], t[7]}) > rose.x)
            FAIL("Something behind the round window takes its light");
    }
    const IndexRun backing{.first = room.room.count, .count = room.iris.first - room.room.count};
    CHECK_FALSE(trianglesOf(room, backing).empty());

    for (const auto& t : trianglesOf(room, room.iris))
        CHECK(t[1] == doctest::Approx(rose.x));
    for (int i = 0; i < 24; ++i) {
        const float a = (static_cast<float>(i) + .3f) * std::numbers::pi_v<float> / 12;
        const Vec2 way(std::cos(a), std::sin(a)), middle(0, rose.y);
        CAPTURE(i);
        CHECK(covering(room, middle + way * (.5f * rose.z)) == 0);
        CHECK(covering(room, middle + way * (.94f * rose.z)) == 0);
        CHECK(covering(room, middle + way * (1.05f * rose.z)) == 1);
    }
    // To the corners of the wall.
    CHECK(covering(room, {-400, 12}) == 1);
    CHECK(covering(room, {400, 290}) == 1);
}

TEST_CASE("casterRuns: a side draws the cells it sees, those close together as one") {
    const std::vector<CasterCell> cells{
        {.run = {.first = 0, .count = 300}},
        {.run = {.first = 300, .count = 300}},
        {.run = {.first = 600, .count = 3000}},
        {.run = {.first = 3600, .count = 300}},
    };
    const std::vector<u8> seen{0b0011, 0b0001, 0b0100, 0b0011};
    using Runs = std::vector<IndexRun>;
    // Next to each other, then with a long gap between.
    CHECK((render::casterRuns(cells, seen, 0) == Runs{{0, 600}, {3600, 300}}));
    CHECK((render::casterRuns(cells, seen, 1) == Runs{{0, 300}, {3600, 300}}));
    CHECK((render::casterRuns(cells, seen, 2) == Runs{{600, 3000}}));
    CHECK(render::casterRuns(cells, seen, 3).empty());
    // A few hundred triangles in between cost less than a second draw.
    const std::vector<u8> ends{1, 0, 1, 0};
    CHECK((render::casterRuns(cells, ends, 0) == Runs{{0, 3600}}));
}
