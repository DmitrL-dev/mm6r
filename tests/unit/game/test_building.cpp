#include "mm6r/game/building.h"
#include "mm6r/game/collision.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/outdoor_grid.h"
#include "mm6r/game/party_motion.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <utility>
#include <vector>

#include "support/data_path.h"

namespace {
using namespace mm6r;
using namespace mm6r::game;

void hall(data::OdmModel& model, i32 x, bool roof = true) {
    auto wall = [&](std::array<i32, 3> normal, std::array<u16, 4> vertices) {
        auto& face = model.faces.emplace_back();
        face.normal = normal;
        for (auto v : vertices)
            face.vertices.push_back(static_cast<u16>(v + model.vertices.size() - 8));
    };
    for (auto z : {0, 352}) {
        model.vertices.push_back({x - 288, 0, z});
        model.vertices.push_back({x + 288, 0, z});
        model.vertices.push_back({x + 288, 640, z});
        model.vertices.push_back({x - 288, 640, z});
    }
    wall({0, -65536, 0}, {0, 1, 5, 4});
    wall({65536, 0, 0}, {1, 2, 6, 5});
    wall({0, 65536, 0}, {2, 3, 7, 6});
    wall({-65536, 0, 0}, {3, 0, 4, 7});
    if (roof)
        wall({0, 0, 65536}, {4, 5, 6, 7});
}

data::EvtScript script() {
    std::vector<std::byte> bytes;
    auto emit = [&](u8 id, data::EvtOp op, std::vector<u8> args) {
        bytes.push_back(std::byte(args.size() + 4));
        bytes.push_back(std::byte(id));
        bytes.push_back(std::byte{});
        bytes.push_back(std::byte{});
        bytes.push_back(std::byte(op));
        for (auto b : args)
            bytes.push_back(std::byte(b));
    };
    emit(8, data::EvtOp::SpeakInHouse, {2, 1, 0, 0});
    std::vector<u8> move(26);
    for (char c : "x.blv")
        move.push_back(static_cast<u8>(c));
    emit(9, data::EvtOp::MoveToMap, move);
    emit(9, data::EvtOp::SpeakInHouse, {3, 1, 0, 0});
    emit(10, data::EvtOp::Exit, {0});
    emit(11, data::EvtOp::Hint, {1});
    emit(11, data::EvtOp::SpeakInHouse, {2, 1, 0, 0});
    emit(12, data::EvtOp::Exit, {0});
    emit(12, data::EvtOp::SpeakInHouse, {2, 1, 0, 0});
    emit(13, data::EvtOp::SpeakInHouse, {2, 1, 0, 0});
    emit(13, data::EvtOp::SpeakInHouse, {3, 1, 0, 0});
    return data::EvtScript::parse(bytes, "generated").value();
}

TEST_CASE("Building: separate roofed shells share a model, uncovered yards do not get a door") {
    data::OdmMap map;
    auto& model = map.models.emplace_back();
    hall(model, 1000);
    hall(model, -1000);
    hall(model, 2600, false);
    const auto collider = Collider::outdoor(map, {}, {});
    const auto doors = buildingDoors(map, {}, collider);
    REQUIRE(doors.size() == 2);
    CHECK(doors[0].seed != doors[1].seed);
    for (std::size_t i = 0; i < doors.size(); ++i) {
        const auto& door = doors[i];
        CHECK(door.added);
        CHECK(door.safe);
        CHECK(door.event == 0);
        CHECK(door.centre.x < 2000);
        CHECK(door.width >= 80);
        CHECK(door.height >= 192);
        const Vec3 eye = door.approach + Vec3(0, 0, 160);
        const auto aim = glm::normalize(door.centre - eye);
        CHECK(pickBuildingDoor(doors, collider, eye, aim, 512) == i);
        CHECK_FALSE(pickBuildingDoor(doors, collider, eye, -aim, 512));
        CHECK_FALSE(pickBuildingDoor(doors, collider, eye, aim, 8));
        CHECK_FALSE(
            pickBuildingDoor(doors, collider, door.centre - door.outward * 100.0f, door.outward, 512));
        auto blocked = collider;
        auto p = door.centre + door.outward * 32.0f;
        const Vec3 u(-door.outward.y * 160, door.outward.x * 160, 0);
        const Vec3 v(0, 0, 200);
        blocked.addFace(std::array{p - u - v, p + u - v, p + u + v, p - u + v}, door.outward);
        CHECK_FALSE(pickBuildingDoor(doors, blocked, eye, aim, 512));
    }
}

TEST_CASE("Building: the portal can be on a separate model joined to the building") {
    data::OdmMap map;
    hall(map.models.emplace_back(), 0);
    auto& door = map.models.emplace_back();
    door.vertices = {{-64, -1, 0}, {64, -1, 0}, {64, -1, 256}, {-64, -1, 256}};
    auto& face = door.faces.emplace_back();
    face.vertices = {0, 1, 2, 3};
    face.normal = {0, -65536, 0};
    face.event = 9;
    face.attributes = data::OdmFace::kClickable;
    const auto collider = Collider::outdoor(map, {}, {});
    const auto doors = buildingDoors(map, script(), collider);
    REQUIRE(doors.size() == 1);
    CHECK(doors.front().map == "x.blv");
}

TEST_CASE("Building: a long bridge deck, an isolated leaf and a tiny pedestal are not buildings") {
    data::OdmMap map;
    auto& bridge = map.models.emplace_back();
    hall(bridge, 0);
    for (auto& p : bridge.vertices)
        p[1] *= 6;
    auto& panel = map.models.emplace_back();
    panel.vertices = {{960, 0, 0}, {1088, 0, 0}, {1088, 0, 256}, {960, 0, 256}};
    auto& face = panel.faces.emplace_back();
    face.vertices = {0, 1, 2, 3};
    face.normal = {0, -65536, 0};
    face.texture = "door";
    auto& stand = map.models.emplace_back();
    hall(stand, 0);
    for (auto& p : stand.vertices) {
        p[0] = 2000 + p[0] / 3;
        p[1] /= 3;
    }
    const auto collider = Collider::outdoor(map, {}, {});
    CHECK(buildingDoors(map, {}, collider).empty());
}

void rearPanel(data::OdmModel& model, i32 x, const char* material) {
    const auto first = static_cast<u16>(model.vertices.size());
    model.vertices.push_back({x + 64, 641, 0});
    model.vertices.push_back({x - 64, 641, 0});
    model.vertices.push_back({x - 64, 641, 256});
    model.vertices.push_back({x + 64, 641, 256});
    auto& face = model.faces.emplace_back();
    face.normal = {0, 65536, 0};
    face.vertices = {first, static_cast<u16>(first + 1), static_cast<u16>(first + 2),
                     static_cast<u16>(first + 3)};
    face.texture = material;
}

TEST_CASE("Building: only an unambiguous shop shares its service with a second leaf") {
    data::OdmMap map;
    auto& model = map.models.emplace_back();
    hall(model, 0);
    model.faces[0].event = 8;
    model.faces[0].attributes = data::OdmFace::kClickable;
    rearPanel(model, -120, "oakDoor");
    rearPanel(model, 120, "drywall");
    const auto collider = Collider::outdoor(map, {}, {});
    auto doors = buildingDoors(map, script(), collider);
    REQUIRE(doors.size() == 2);
    CHECK(doors[1].sharedFace == 0);
    CHECK(doors[1].house == 258);
    CHECK(doors[1].seed == doors[0].seed);
    CHECK(doors[1].approach != doors[0].approach);
    model.faces[0].event = 9;
    doors = buildingDoors(map, script(), collider);
    REQUIRE(doors.size() == 2);
    CHECK_FALSE(doors[1].sharedFace);
    CHECK(doors[1].house == 0);
    CHECK(doors[1].event == 0);
    CHECK(doors[1].map.empty());
    model.faces[0].event = 8;
    model.faces[0].attributes = 0;
    doors = buildingDoors(map, script(), collider);
    REQUIRE(doors.size() == 1);
    CHECK(doors[0].event == 0);
}

TEST_CASE("Building: an outdoor house door usable only by the trigger keeps its own event") {
    data::OdmMap map;
    auto& model = map.models.emplace_back();
    hall(model, 0);
    rearPanel(model, -120, "oakDoor");
    rearPanel(model, 120, "oakDoor");
    auto& leaf = model.faces.back();
    leaf.event = 11;
    const auto events = script();
    const auto build = [&] { return buildingDoors(map, events, Collider::outdoor(map, {}, {})); };
    const auto doors = build();
    REQUIRE(doors.size() == 2);
    CHECK(doors[1].face == model.faces.size() - 1);
    CHECK(doors[1].event == 11);
    CHECK(doors[1].house == 258);
    CHECK(doors[1].safe);
    CHECK_FALSE(doors[1].added);
    CHECK_FALSE(doors[1].sharedFace);
    CHECK_FALSE(doors[0].sharedFace);
    CHECK(doors[0].event == 0);
    CHECK(doors[0].house == 0);

    const auto onlyVacant = [&] {
        const auto other = build();
        REQUIRE(other.size() == 1);
        CHECK(other[0].face == doors[0].face);
        CHECK(other[0].seed == doors[0].seed);
        CHECK(other[0].event == 0);
    };
    for (auto attributes : {data::OdmFace::kInvisible, data::OdmFace::kUntouchable}) {
        leaf.attributes = attributes;
        onlyVacant();
    }
    leaf.attributes = 0;
    leaf.texture = "drywall";
    onlyVacant();
    leaf.texture = "oakDoor";
    for (auto event : std::array<i16, 3>{9, 12, 13}) {
        leaf.event = event;
        onlyVacant();
    }
}

TEST_CASE("Building: keep source faces, destinations, repeated events and scripted gates") {
    data::OdmMap map;
    auto& model = map.models.emplace_back();
    for (int i = 0; i < 4; ++i) {
        const auto face = model.faces.size();
        hall(model, 1200 * i);
        auto& entrance = model.faces[face];
        entrance.event = std::array<i16, 4>{8, 8, 9, 10}[i];
        entrance.attributes = data::OdmFace::kClickable;
    }
    const auto collider = Collider::outdoor(map, {}, {});
    const auto doors = buildingDoors(map, script(), collider);
    REQUIRE(doors.size() == 3);
    for (std::size_t i = 0; i < doors.size(); ++i) {
        const auto& door = doors[i];
        CHECK_FALSE(door.added);
        CHECK(door.safe);
        CHECK(door.model == 0);
        CHECK(door.face == 5 * i);
        if (i < 2) {
            CHECK(door.house == 258);
            CHECK(door.map.empty());
        } else {
            CHECK(door.map == "x.blv");
        }
    }
}

TEST_CASE("Building: service types and the mobile post office select the matching room") {
    BuildingDoor door;
    for (auto type : {"House P1", "House R3", "Tavern", "Stables", "Weapon Shop", "Boats", ""})
        CHECK(roomStyle(door, type) == RoomStyle::Timber);
    for (auto type : {"Temple", "Temple Ent", "Cathedral", "Crypt", "Chapel"})
        CHECK(roomStyle(door, type) == RoomStyle::Vault);
    for (auto type : {"Tower", "Keep", "Castle Entrance", "Lighthouse"})
        CHECK(roomStyle(door, type) == RoomStyle::Tower);
    CHECK(roomStyle(door, "Throne") == RoomStyle::Court);
    door.tower = true;
    CHECK(roomStyle(door, "Throne") == RoomStyle::Court);
    door.tower = false;
    CHECK(roomStyle(door, "Wagon") == RoomStyle::Wagon);
    door.model = std::numeric_limits<std::size_t>::max();
    CHECK(roomStyle(door, "Temple") == RoomStyle::Wagon);
    CHECK(roomStyle(door, "General Store") == RoomStyle::Wagon);
}

TEST_CASE("Building: a court has an open double-height nave and a recessed audience chamber") {
    // The smallest and largest halls, the broadest one and an odd bay length.
    for (auto size : {Vec2(640, 736), Vec2(896, 768), Vec2(1536, 1088), Vec2(1024, 1280), Vec2(1536, 1664),
                      Vec2(704, 737), Vec2(704, 832), Vec2(1024, 801)}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        BuildingDoor door;
        door.size = size;
        const auto room = buildingRoom(door, true, RoomStyle::Court);
        const auto& map = room.map.geometry;
        const auto vertices = data::startingVertexPositions(map, &room.map.state);
        const auto collider = Collider::indoor(map, vertices, {}, {});
        const auto d = size.y;
        REQUIRE(room.serviceFace > 0);
        REQUIRE(room.exitFace > 0);
        CHECK(map.sectors[1].bounds.maxY == d + 256);
        CHECK(map.sectors[1].bounds.maxZ == 656);
        CHECK(pickBuildingRoom(room, {0, d - 155, 161}, {0, 1, 0}, 182) == room.serviceFace);
        CHECK(pickBuildingRoom(room, room.spawn + Vec3(0, 0, 160), {0, -1, 0}, 180) == room.exitFace);
        CHECK_FALSE(pickBuildingRoom(room, {180, d - 155, 161}, {0, 1, 0}, 182));
        CHECK_FALSE(pickBuildingRoom(room, {0, d - 155, 320}, {0, 1, 0}, 182));
        // The visible hall ends at the roped threshold, even during a jump.
        for (float x : {-156.f, 0.f, 156.f}) {
            CHECK_FALSE(collider.clear({x, d - 100, 135}, {x, d + 60, 135}));
            CHECK_FALSE(collider.clear({x, d - 100, 295}, {x, d + 60, 295}));
        }
        for (float x : {-174.f, -128.f, -76.f, 0.f, 77.f, 128.f, 174.f})
            for (float y = 80; y < d - 82; y += 76) {
                const Vec3 feet(x, y, 1);
                REQUIRE(collider.floorUnder(feet, 33) == 0);
                REQUIRE(collider.pushOut(feet, 37, 192, 32) == feet);
                REQUIRE(collider.ceilingAbove(feet, 1).value_or(0) >= 452);
            }
        CHECK(collider.floorUnder({0, d + 62, 1}, 33) == 0);
        int lower = 0, upper = 0;
        for (const auto& f : map.faces) {
            if (f.texture == "#room-window") {
                const auto& b = f.bounds;
                CHECK(b.maxY - b.minY == 144);
                CHECK(b.maxZ - b.minZ == 134);
                // Ten more units beyond the glass on either end for the sill.
                CHECK(b.minY - 10 > 62);
                CHECK(b.maxY + 10 < d - 62);
                lower += b.minZ == 124;
                upper += b.minZ == 280;
            }
            if (!f.invisible() && f.bounds.minY >= d && f.bounds.minX <= 0 && f.bounds.maxX >= 0 &&
                f.bounds.minZ < 191 && f.bounds.maxZ > 0)
                CHECK(f.bounds.minY == d + 256);
        }
        CHECK(lower >= 4);
        CHECK(lower == upper);
        const auto empty = buildingRoom(door, false, RoomStyle::Court);
        CHECK(empty.serviceFace == 0);
        CHECK(empty.map.geometry.sectors[1].bounds.maxY == d);
    }
}

TEST_CASE("Building: the walls distinguish towers, a tapering plan and a rotated rectangular home") {
    auto single = [](std::vector<IVec2> footprint, int height, bool upperDoor = false) {
        data::OdmMap map;
        auto& model = map.models.emplace_back();
        const auto count = static_cast<u16>(footprint.size());
        for (int z : {0, height})
            for (const auto& v : footprint)
                model.vertices.push_back({v.x, v.y, z});
        for (u16 i = 0; i < count; ++i) {
            const auto j = static_cast<u16>((i + 1) % count);
            const auto edge = footprint[j] - footprint[i];
            const auto n = glm::normalize(Vec2(edge.y, -edge.x)) * 65536.f;
            auto& wall = model.faces.emplace_back();
            wall.vertices = {i, j, static_cast<u16>(j + count), static_cast<u16>(i + count)};
            wall.normal = {static_cast<i32>(n.x), static_cast<i32>(n.y), 0};
        }
        if (upperDoor) {
            const auto i = static_cast<u16>(model.vertices.size());
            for (int z : {height - 256, height}) {
                model.vertices.push_back({-64, -1, z});
                model.vertices.push_back({64, -1, z});
            }
            auto& leaf = model.faces.emplace_back();
            leaf.normal = {0, -65536, 0};
            leaf.vertices = {i, static_cast<u16>(i + 1), static_cast<u16>(i + 3), static_cast<u16>(i + 2)};
        }
        auto& entrance = upperDoor ? model.faces.back() : model.faces.front();
        entrance.event = 8;
        entrance.attributes = data::OdmFace::kClickable;
        return buildingDoors(map, script(), Collider::outdoor(map, {}, {}));
    };
    const std::vector<IVec2> rectangle{{-320, 0}, {320, 0}, {320, 640}, {-320, 640}};
    const auto home = single(rectangle, 352);
    const auto turned = single({{0, -400}, {400, 0}, {0, 400}, {-400, 0}}, 352);
    const auto tapered = single({{-400, 0}, {400, 0}, {180, 640}, {-180, 640}}, 352);
    const auto high = single(rectangle, 1600);
    const auto lookout = single(rectangle, 1600, true);
    const auto round = single(
        {{-128, 0}, {128, 0}, {320, 192}, {320, 448}, {128, 640}, {-128, 640}, {-320, 448}, {-320, 192}},
        352);
    for (const auto* house : {&home, &turned}) {
        REQUIRE(house->size() == 1);
        CHECK(roomStyle(house->front(), "House M1") == RoomStyle::Timber);
    }
    for (const auto* tower : {&round, &tapered, &high, &lookout}) {
        REQUIRE(tower->size() == 1);
        CHECK(roomStyle(tower->front(), "House M1") == RoomStyle::Tower);
        CHECK(roomStyle(tower->front(), "") == RoomStyle::Tower);
        CHECK(roomStyle(tower->front(), "Temple") == RoomStyle::Vault);
        CHECK(roomStyle(tower->front(), "Tavern") == RoomStyle::Timber);
    }
}

TEST_CASE("Building: indoor map has a walkable route, a lit ceiling and two pickable endpoints") {
    BuildingDoor door;
    door.house = 9;
    for (auto size : {Vec2(640, 736), Vec2(1536, 1664)}) {
        door.size = size;
        const auto room = buildingRoom(door);
        const auto& map = room.map.geometry;
        REQUIRE(map.sectors.size() == 2);
        REQUIRE_FALSE(map.lights.empty());
        REQUIRE(room.exitFace != room.serviceFace);
        CHECK(room.serviceFace != 0);
        const auto positions = data::startingVertexPositions(map, &room.map.state);
        const auto collider = Collider::indoor(map, positions, {}, {});
        for (const auto& face : map.faces) {
            REQUIRE(face.vertices.size() >= 3);
            REQUIRE(face.textureU.size() == face.vertices.size());
            REQUIRE(face.textureV.size() == face.vertices.size());
            REQUIRE(face.extra < map.faceExtras.size());
            CHECK(face.sector == 1);
            for (auto i : face.vertices)
                REQUIRE(i < positions.size());
            const Vec3 n(face.normal[0], face.normal[1], face.normal[2]);
            const auto a = positions[face.vertices[0]], b = positions[face.vertices[1]],
                       c = positions[face.vertices[2]];
            CHECK(glm::dot(n, glm::cross(b - a, c - a)) > 0);
        }
        for (float y = 56; y < size.y - 38; y += 36) {
            const Vec3 feet(0, y, 1);
            CHECK(collider.floorUnder(feet, 33) == 0.0f);
            CHECK(collider.ceilingAbove(feet, 1).value_or(0) >= 300);
            CHECK(collider.pushOut(feet, 37, 192, 32) == feet);
        }
        const Vec3 entry = room.spawn + Vec3(0, 0, 160);
        CHECK(pickBuildingRoom(room, entry, {0, -1, 0}, 512) == room.exitFace);
        CHECK_FALSE(pickBuildingRoom(room, entry, {0, 1, 0}, 512));
        CHECK_FALSE(pickBuildingRoom(room, entry, {1, 0, 0}, 512));
        CHECK(pickBuildingRoom(room, {0, size.y - 160, 161}, {0, 1, 0}, 512) == room.serviceFace);
    }
    door.house = 0;
    CHECK(buildingRoom(door).serviceFace == 0);
    CHECK(buildingRoom(door, true).serviceFace != 0);
}

TEST_CASE("Building: vaulted, octagonal and coach interiors have a clear central route") {
    for (auto style :
         {RoomStyle::Timber, RoomStyle::Vault, RoomStyle::Tower, RoomStyle::Wagon, RoomStyle::Court}) {
        BuildingDoor door;
        door.size = style == RoomStyle::Wagon ? Vec2(384, 544) : Vec2(1024, 1024);
        const auto room = buildingRoom(door, true, style);
        const auto& map = room.map.geometry;
        const auto vertices = data::startingVertexPositions(map, &room.map.state);
        const auto collider = Collider::indoor(map, vertices, {}, {});
        const auto half = door.size.x / 2;
        const auto size = door.size.y;
        CHECK(map.sectors[1].bounds.maxX >= half);
        CHECK(map.sectors[1].bounds.maxY == size + (style == RoomStyle::Court ? 256 : 136));
        const auto& box = map.sectors[1].bounds;
        CHECK(std::ranges::all_of(map.vertices, [&](const data::BlvVertex& v) {
            return v.x >= box.minX && v.x <= box.maxX && v.y >= box.minY && v.y <= box.maxY &&
                   v.z >= box.minZ && v.z <= box.maxZ;
        }));
        CHECK(collider.clear(room.spawn + Vec3(0, 0, 160), {0, size - 20, 161}));
        CHECK(pickBuildingRoom(room, {0, size - 175, 161}, {0, 1, 0}, 512) == room.serviceFace);
        for (float y = 56; y < size - 58; y += 31) {
            const Vec3 p(0, y, 1);
            REQUIRE(collider.floorUnder(p, 33) == 0.f);
            REQUIRE(collider.pushOut(p, 37, 192, 32) == p);
            REQUIRE(collider.ceilingAbove(p, 1).value_or(0) > 250);
        }
        for (const auto& face : map.faces) {
            REQUIRE(face.vertices.size() >= 3);
            const Vec3 n(face.normal[0], face.normal[1], face.normal[2]);
            const auto a = vertices[face.vertices[0]], b = vertices[face.vertices[1]],
                       c = vertices[face.vertices[2]];
            REQUIRE(glm::dot(glm::cross(b - a, c - a), n) > 0);
            for (auto vertex : face.vertices) {
                const Vec3 p = vertices[vertex];
                CHECK(std::abs(glm::dot(n, p - a)) / 65536 < 0.05f);
            }
        }
        if (style == RoomStyle::Timber) {
            const Vec3 eye(-410, 265, 161);
            CHECK_FALSE(collider.clear(eye, {-410, 440, 161}));
            CHECK_FALSE(pickBuildingRoom(room, eye, glm::normalize(Vec3(0, size - 17, 161) - eye), 1500));
        }
        if (style == RoomStyle::Tower) {
            CHECK_FALSE(collider.floorUnder({half - 32, 32, 1}, 32));
            CHECK(collider.ceilingAbove({0, size / 2, 353}, 353).value_or(0) >= 762);
        }
        if (style == RoomStyle::Vault) {
            CHECK(collider.ceilingAbove({0, size / 2, 1}, 1).value_or(0) >= 440);
            CHECK(map.sectors[1].bounds.maxX > half);
        }
        if (style == RoomStyle::Wagon) {
            CHECK(map.sectors[1].bounds.maxX == 192);
            CHECK(collider.ceilingAbove({0, 128, 1}, 1).value_or(0) >= 342);
            CHECK(collider.ceilingAbove({half - 10, 128, 1}, 1).value_or(0) < 318);
        }
    }
}

TEST_CASE("Building: a deep window has its bars against the glass and nothing before it") {
    for (const auto style : {RoomStyle::Vault, RoomStyle::Court}) {
        BuildingDoor door;
        door.size = {1024, 1024};
        const auto room = buildingRoom(door, true, style);
        const auto& faces = room.map.geometry.faces;
        int windows = 0;
        for (const auto& face : faces) {
            if (face.texture != "#room-window")
                continue;
            ++windows;
            const auto& pane = face.bounds;
            REQUIRE(pane.minX == pane.maxX);
            const int glass = std::abs(pane.minX), middle = (pane.minY + pane.maxY) / 2;
            CHECK(glass == 512 + 64);
            bool mullion = false, solid = false;
            for (const auto& other : faces) {
                const auto& b = other.bounds;
                // What faces the room in front of the middle of this pane.
                if (b.minX != b.maxX || (b.minX > 0) != (pane.minX > 0) || b.minY > middle ||
                    b.maxY < middle || b.minZ > pane.minZ + 40 || b.maxZ < pane.minZ + 40)
                    continue;
                const int before = glass - std::abs(b.minX);
                if (other.invisible()) {
                    // The party still stops at the wall.
                    solid |= before == 64;
                } else if (before > 0 && before < 80) {
                    CHECK(before <= 7);
                    mullion = true;
                    if (style == RoomStyle::Vault)
                        CHECK(other.texture == "#room-vault");
                }
            }
            CHECK(mullion);
            CHECK(solid);
        }
        CHECK(windows >= 6);
    }
}

TEST_CASE("Building: stairs clear the window sills and the posts reach the next storey") {
    BuildingDoor door;
    for (auto style : {RoomStyle::Timber, RoomStyle::Tower, RoomStyle::Vault}) {
        for (int length : {1024, 1280, 1664}) {
            door.size = {1024, length};
            for (u32 seed : {0U, 1U}) {
                door.seed = seed;
                const auto room = buildingRoom(door, true, style);
                const auto& faces = room.map.geometry.faces;
                int posts = 0, guestWindows = 0;
                for (const auto& face : faces) {
                    const auto& b = face.bounds;
                    if (face.texture == "#room-beam" && b.minX > 490 && b.minX == b.maxX && b.minZ == 0 &&
                        b.maxZ > 300) {
                        ++posts;
                        if (b.minY > 214 && b.maxY < 830)
                            CHECK(b.maxZ == 352);
                        else
                            CHECK(b.maxZ >= 332);
                    }
                    if (face.texture != "#room-window")
                        continue;
                    if (b.maxX < 0 && b.minZ > 352 && std::abs(b.minY + b.maxY - length) <= 400)
                        ++guestWindows;
                    if (b.minX < 0 || b.minZ > 352)
                        continue;
                    // The sill extends ten units below and beyond the glass.
                    CHECK_FALSE(std::ranges::any_of(faces, [&](const data::BlvFace& step) {
                        const auto& s = step.bounds;
                        return !step.untouchable() && step.normal[2] > 0 && s.minX > 0 && s.maxX == 512 &&
                               s.minZ == s.maxZ && s.minZ >= b.minZ - 10 && s.minZ <= 352 &&
                               s.maxY > b.minY - 10 && s.minY < b.maxY + 10 && s.maxY - s.minY == 28;
                    }));
                }
                CHECK(posts > 0);
                if (style == RoomStyle::Timber)
                    CHECK(guestWindows > 0);
            }
        }
    }
}

TEST_CASE("Building: walk up to the guest room, lookout and choir and return without jumping") {
    const rules::Movement rules{.speed = 384,
                                .runFactor = 2,
                                .backFactor = 1,
                                .strafeFactor = 1,
                                .eyeHeight = 160,
                                .gravity = 640,
                                .radius = 37,
                                .height = 192,
                                .stepHeight = 32,
                                .ceilingGive = 31,
                                .indoorLift = 1,
                                .followsSlopesDown = true};
    for (auto style : {RoomStyle::Timber, RoomStyle::Tower, RoomStyle::Vault}) {
        for (auto size : {Vec2(896, 1024), Vec2(1536, 1664)}) {
            BuildingDoor door;
            door.size = size;
            auto room = buildingRoom(door, true, style);
            const auto& g = room.map.geometry;
            REQUIRE(g.sectors[1].bounds.maxZ >= 680);
            const auto vertices = data::startingVertexPositions(g, &room.map.state);
            const auto collider = Collider::indoor(g, vertices, {}, {});
            const auto surroundings = indoorSurroundings(collider, rules);
            PartyBody party;
            party.placement.position = room.spawn;
            auto& feet = party.placement.position;
            auto walk = [&](float x, float y, float z) {
                for (int i = 0; i < 360; ++i) {
                    auto d = Vec2(x, y) - Vec2(feet);
                    if (glm::length(d) < 4)
                        break;
                    party.placement.yaw = std::atan2(d.y, d.x);
                    stepParty(party, {.forward = 1}, rules, 1.f / 60, surroundings);
                }
                for (int i = 0; i < 24; ++i)
                    stepParty(party, {}, rules, 1.f / 60, surroundings);
                CAPTURE(feet.x);
                CAPTURE(feet.y);
                CAPTURE(feet.z);
                REQUIRE(glm::distance(feet, Vec3(x, y, z)) < 6);
            };
            const auto half = size.x * 0.5f;
            walk(half - 103, 144, 1);
            walk(half - 103, 908, 353);
            walk(0, 908, 353);
            if (style == RoomStyle::Timber) {
                walk(0, size.y / 2, 353);
                walk(-half + 172, size.y / 2, 353);
                walk(0, size.y / 2, 353);
                walk(0, 908, 353);
            }
            if (style == RoomStyle::Vault) {
                CHECK_FALSE(collider.floorUnder({0, 520, 353}, 380).value_or(0) > 0);
                walk(-half + 146, 908, 353);
                walk(-half + 146, 180, 353);
                walk(-half + 146, 908, 353);
                walk(0, 908, 353);
            }
            walk(half - 103, 908, 353);
            walk(half - 103, 144, 1);
            walk(0, 144, 1);
            CHECK(pickBuildingRoom(room, feet + Vec3(0, 0, 160), {0, -1, 0}, 512) == room.exitFace);
        }
    }
}

void checkWaystation(const data::OdmMap& map, const Collider& collider, const data::TileTable* tiles,
                     const std::vector<BuildingDoor>& doors, std::size_t ordinal) {
    auto station = waystation(map, collider, doors, tiles);
    REQUIRE(station);
    CHECK(station->model == std::numeric_limits<std::size_t>::max());
    CHECK(station->face == ordinal);
    CHECK(station->safe);
    CHECK(station->added);
    CHECK(station->event == 0);
    CHECK(station->size == Vec2(384, 544));
    CHECK(station->width == 116);
    CHECK(station->height == 218);
    const auto out = station->outward;
    const Vec3 across(-out.y, out.x, 0);
    const auto base = station->centre - Vec3(0, 0, 151);
    CHECK(glm::length(out) == 1);
    CHECK(out.x * out.y == 0);
    CHECK(out.z == 0);
    for (int x = -164; x <= 164; x += 82) {
        for (int y = -516; y <= 300; y += 48) {
            const auto p = base + across * static_cast<float>(x) + out * static_cast<float>(y);
            REQUIRE(std::abs(terrainHeight(map, p) - base.z) < 1);
            if (tiles) {
                REQUIRE_FALSE(overWater(map, *tiles, p));
                CHECK(tileSetUnder(map, *tiles, p) != map.tileGroups.back()[0]);
                CHECK(tileSetUnder(map, *tiles, p) != map.tileGroups[1][0]);
            }
            REQUIRE(collider.pushOut(p, 37, 376, 0) == p);
            REQUIRE(collider.clear(p + Vec3(0, 0, 1), p + Vec3(0, 0, 376)));
        }
    }
    for (const auto& other : doors) {
        if (other.model == station->model)
            CHECK(glm::distance(other.centre, station->centre) > 1050);
        if (!other.safe)
            continue;
        const Vec3 delta = other.approach - base;
        CHECK((std::abs(glm::dot(delta, across)) > 220 || glm::dot(delta, out) > 356 ||
               glm::dot(delta, out) < -572));
    }
    const auto eye = station->approach + Vec3(0, 0, 160);
    const auto aim = glm::normalize(station->centre - eye);
    auto all = doors;
    all.push_back(*station);
    CHECK(pickBuildingDoor(all, collider, eye, aim, 512) == doors.size());
}

TEST_CASE("Building: waystations reserve a clear flat plot and avoid existing and previous entrances") {
    data::OdmMap map;
    hall(map.models.emplace_back(), 0);
    auto collider = Collider::outdoor(map, {}, {});
    auto doors = buildingDoors(map, {}, collider);
    checkWaystation(map, collider, nullptr, doors, 0);
    auto first = waystation(map, collider, doors);
    REQUIRE(first);
    doors.push_back(*first);
    checkWaystation(map, collider, nullptr, doors, 1);
    map.heights.resize(data::kOdmCells * data::kOdmCells);
    for (std::size_t i = 0; i < map.heights.size(); ++i)
        map.heights[i] = static_cast<u8>(i % data::kOdmCells);
    CHECK_FALSE(waystation(map, collider, doors));
}

TEST_CASE("data: outdoor building entrances keep every scripted house and destination" *
          doctest::skip(!test::hasData())) {
    auto source = LodMapSource::open(*test::dataPath());
    REQUIRE(source);
    std::size_t maps = 0, houses = 0, destinations = 0, extra = 0;
    std::set<RoomStyle> homes;
    for (const auto& name : source.value().mapFiles()) {
        if (!name.ends_with(".odm"))
            continue;
        INFO(name);
        ++maps;
        auto stem = name.substr(0, name.size() - 4);
        auto map = source.value().outdoor(stem);
        auto events = source.value().script(stem);
        REQUIRE(map);
        REQUIRE(events);
        const auto& odm = map.value().geometry;
        const auto& evt = events.value().events;
        const auto collider = Collider::outdoor(odm, source.value().decorations(), {});
        const auto doors = buildingDoors(odm, evt, collider, &source.value().tiles());
        auto first = waystation(odm, collider, doors, &source.value().tiles());
        REQUIRE(first);
        if (name == "outb1.odm") {
            // The second-level door on Castle Kriegspire's terrace responds to Space.
            const auto tower = std::ranges::find(doors, 545u, &BuildingDoor::house);
            REQUIRE(tower != doors.end());
            CHECK(tower->model == 22);
            CHECK(tower->face == 29);
            CHECK(tower->event == 62);
            CHECK_FALSE(tower->sharedFace);
            CHECK_FALSE(tower->added);
            const auto& face = odm.models.at(tower->model).faces.at(tower->face);
            CHECK((face.attributes & data::OdmFace::kClickable) == 0);
            auto previous = doors;
            std::erase_if(previous, [](const auto& door) { return door.house == 545; });
            const auto station = waystation(odm, collider, previous, &source.value().tiles());
            REQUIRE(station);
            CHECK(first->centre == station->centre);
            CHECK(first->outward == station->outward);
        }
        checkWaystation(odm, collider, &source.value().tiles(), doors, 0);
        auto withStation = doors;
        withStation.push_back(*first);
        checkWaystation(odm, collider, &source.value().tiles(), withStation, 1);
        std::set<std::pair<std::size_t, std::size_t>> found;
        for (std::size_t index = 0; index < doors.size(); ++index) {
            const auto& door = doors[index];
            CAPTURE(door.model);
            CAPTURE(door.face);
            REQUIRE(door.model < odm.models.size());
            REQUIRE(door.face < odm.models[door.model].faces.size());
            CHECK(found.emplace(door.model, door.face).second);
            if (!door.map.empty()) {
                ++destinations;
                CHECK_FALSE(door.added);
                // A barred gate can have ten facets behind a single
                // invisible, touchable face of the same original portal.
                if (!door.safe) {
                    CHECK(std::ranges::any_of(doors, [&](const BuildingDoor& other) {
                        return other.safe && other.model == door.model && other.event == door.event &&
                               other.map == door.map && glm::distance(door.centre, other.centre) < 160;
                    }));
                    continue;
                }
            } else if (door.house != 0) {
                ++houses;
                if (const auto* house = source.value().houses().find(door.house)) {
                    const auto style = roomStyle(door, house->type);
                    if (house->type.starts_with("House "))
                        homes.insert(style);
                    if (house->type == "Temple")
                        CHECK(style == RoomStyle::Vault);
                    if (house->type == "Tavern")
                        CHECK(style == RoomStyle::Timber);
                    if (house->type == "Wagon")
                        CHECK(style == RoomStyle::Wagon);
                }
                for (const auto& other : doors) {
                    if (other.model != door.model || other.event != door.event)
                        continue;
                    CHECK(other.size == door.size);
                    CHECK(other.seed == door.seed);
                    CHECK(other.tower == door.tower);
                }
                if (door.sharedFace) {
                    REQUIRE(*door.sharedFace < odm.models[door.model].faces.size());
                    CHECK(odm.models[door.model].faces[*door.sharedFace].event == door.event);
                    CHECK_FALSE(door.ambiguous);
                }
            } else {
                CHECK(door.event == 0);
                ++extra;
            }
            REQUIRE(door.safe);
            const Vec3 eye = door.approach + Vec3(0, 0, 160);
            const auto aim = glm::normalize(door.centre - eye);
            CHECK(pickBuildingDoor(doors, collider, eye, aim, 512) == index);
            CHECK(collider.pushOut(door.approach, 37, 192, 32) == door.approach);
        }
        for (std::size_t m = 0; m < odm.models.size(); ++m) {
            const auto& model = odm.models[m];
            for (std::size_t f = 0; f < model.faces.size(); ++f) {
                const auto& face = model.faces[f];
                if (face.event <= 0 || !(face.attributes & data::OdmFace::kClickable))
                    continue;
                for (const auto& step : evt.event(static_cast<u16>(face.event))) {
                    if (step.op == static_cast<u8>(data::EvtOp::Exit))
                        break;
                    if (step.op != static_cast<u8>(data::EvtOp::SpeakInHouse) &&
                        step.op != static_cast<u8>(data::EvtOp::MoveToMap))
                        continue;
                    CAPTURE(m);
                    CAPTURE(f);
                    CHECK(found.contains({m, f}));
                    break;
                }
            }
        }
    }
    CHECK(maps == 15);
    CHECK(houses >= 400);
    CHECK(destinations >= 50);
    CHECK(extra > 0);
    CHECK(homes.contains(RoomStyle::Timber));
    CHECK(homes.contains(RoomStyle::Tower));
}
} // namespace
