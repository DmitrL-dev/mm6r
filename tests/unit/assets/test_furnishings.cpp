#include "mm6r/assets/furnishings.h"
#include "mm6r/assets/surface.h"
#include "mm6r/game/building.h"
#include "mm6r/game/picking.h"
#include "mm6r/render/camera.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <ostream>
#include <set>
#include <string_view>
#include <utility>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

void checkTriangles(const MeshBatch& batch) {
    const auto pos = [&](u32 i) {
        const auto& p = batch.vertices.at(batch.indices[i]);
        return Vec3(p.x, p.y, p.z);
    };
    for (u32 i = 0; i < batch.indices.size(); i += 3) {
        const Vec3 n = glm::cross(pos(i + 1) - pos(i), pos(i + 2) - pos(i));
        const auto& p = batch.vertices[batch.indices[i]];
        if (!(glm::dot(n, Vec3(p.nx, p.ny, p.nz)) > 1e-5f))
            FAIL("Inverted or collapsed furniture triangle at " << i / 3);
    }
}

TEST_CASE("Interiors: the approach to the service and the way out stay clear") {
    for (const Vec2 size : {Vec2(640, 736), Vec2(896, 1216), Vec2(1536, 1664)}) {
        for (const auto type :
             {"House R1", "Tavern", "Armor Shop", "Temple", "Magic Shop", "Training", "Body Guild",
              "Weapon Shop", "Bank", "Stables", "Boats", "General Store", ""}) {
            CAPTURE(size.x);
            CAPTURE(size.y);
            INFO(std::string_view(type));
            const FurnishingRoom room{size, static_cast<u32>(size.x) ^ 123u, type};
            const bool gallery = size.x >= 896 && size.y >= 1024;
            WorldMesh mesh;
            mesh.batches.emplace_back().texture = "walls";
            const auto obstacles = addFurnishings(mesh, room);
            REQUIRE_FALSE(obstacles.empty());
            CHECK(obstacles == furnishingObstacles(room));
            for (const auto& o : obstacles) {
                if (!((o.base.z == 0 || (gallery && o.base.z == 352)) && o.height > 0 && o.radius > 0 &&
                      std::abs(o.base.x) - o.radius >= 92 && std::abs(o.base.x) + o.radius <= size.x * 0.5f &&
                      o.base.y >= o.radius && o.base.y + o.radius <= size.y))
                    FAIL("Furniture collision overlaps the aisle or the room boundary");
            }
            const auto fires = furnishingFires(room);
            CHECK(std::ranges::count_if(fires, [](auto f) { return f.height > 20; }) == 1);
            CHECK(fires.size() >= 5);
            REQUIRE(mesh.batches.size() == 2);
            CHECK(mesh.batches.front().texture == "walls");
            const auto& batch = mesh.batches.back();
            CHECK(batch.texture == kFurnishingsTexture);
            REQUIRE(batch.sectors.size() == 1);
            CHECK(batch.sectors.front().sector == 1);
            CHECK(batch.sectors.front().indexCount == batch.indices.size());
            CHECK(batch.sectors.front().lineCount == batch.lines.size());
            REQUIRE_FALSE(batch.vertices.empty());
            REQUIRE(batch.indices.size() % 3 == 0);
            for (const auto& p : batch.vertices) {
                if (!(std::abs(p.x) <= size.x * 0.5f && p.y >= 0 && p.y <= size.y && p.z >= 0 &&
                      p.z <= (gallery ? 650 : 352) && (std::abs(p.x) >= 92 || p.z <= 2 || p.z >= 300) &&
                      p.sector == 1 && p.u >= 0 && p.u <= 1 && p.v >= 0 && p.v <= 1 &&
                      std::abs(glm::length(Vec3(p.nx, p.ny, p.nz)) - 1) < 0.001f))
                    FAIL("Invalid room vertex " << p.x << ", " << p.y << ", " << p.z);
            }
            for (const auto& fire : fires) {
                if (fire.base.y > size.y - 110 && fire.base.z > 160 && fire.base.z < 200)
                    CHECK(fire.base.y < size.y - 101);
                CHECK(fire.height > 0);
                CHECK(std::abs(fire.base.x) > 92);
                CHECK(((fire.base.z >= 352 && gallery) || fire.base.z + fire.height < 300));
                CHECK(std::ranges::any_of(batch.vertices, [&](auto p) {
                    return glm::distance(fire.base, Vec3(p.x, p.y, p.z)) < (fire.height > 20 ? 12.f : 1.2f);
                }));
            }
            checkTriangles(batch);
        }
    }
}

TEST_CASE("Interiors: jobs change the furniture, unlabelled houses use the seed") {
    std::set<std::vector<float>> layouts;
    for (const auto type : {"House R1", "Tavern", "Armor Shop", "Temple", "Magic Shop", "Training", "Bank",
                            "Stables", "General Store"}) {
        INFO(std::string_view(type));
        WorldMesh mesh;
        const auto obstacles = addFurnishings(mesh, {{896, 960}, 17, type});
        REQUIRE_FALSE(obstacles.empty());
        REQUIRE_FALSE(mesh.batches.empty());
        std::vector<float> layout;
        for (const auto& p : mesh.batches.front().vertices)
            layout.insert(layout.end(), {p.x, p.y, p.z});
        CHECK(layouts.insert(std::move(layout)).second);
    }
    CHECK(furnishingObstacles({{896, 960}, 9, {}}) != furnishingObstacles({{896, 960}, 42, {}}));
    WorldMesh empty;
    CHECK(addFurnishings(empty, {}).empty());
    CHECK(empty.batches.empty());
}

TEST_CASE("Interiors: curtains and shutters stand beside the windows of the shell, never before the glass") {
    for (const Vec2 size : {Vec2(640, 736), Vec2(832, 1024), Vec2(896, 1216), Vec2(1536, 1664)}) {
        for (const u32 seed : {0u, 1u, 6u}) {
            game::BuildingDoor door;
            door.size = size;
            door.seed = seed;
            const auto shell = game::buildingRoom(door, true);
            const bool storeys = size.x >= 896 && size.y >= 1024;
            for (const auto type : {"", "Tavern", "Weapon Shop", "Bank", "Boats"}) {
                CAPTURE(size.x);
                CAPTURE(seed);
                INFO(std::string_view(type));
                WorldMesh mesh;
                (void)addFurnishings(mesh, {size, seed, type});
                int windows = 0;
                for (const auto& face : shell.map.geometry.faces) {
                    const auto& b = face.bounds;
                    if (face.texture != "#room-window" || b.minZ > 352)
                        continue;
                    ++windows;
                    const float middle = .5f * static_cast<float>(b.minY + b.maxY);
                    bool left = false, right = false;
                    for (const auto& p : mesh.batches.front().vertices) {
                        if (std::abs(p.x - static_cast<float>(b.minX)) > 24 || p.z < 130 || p.z > 300)
                            continue;
                        const float aside = p.y - middle;
                        if (std::abs(aside) < 56 && p.z < 252)
                            FAIL("Something covers the glass at " << p.x << ", " << p.y << ", " << p.z);
                        left |= aside < -84 && aside > -122;
                        right |= aside > 84 && aside < 122;
                    }
                    // The stair runs along the other wall of a house of two storeys.
                    const bool dressed = !storeys || b.minX < 0;
                    CHECK(left == dressed);
                    CHECK(right == dressed);
                }
                CHECK(windows > 0);
            }
        }
    }
}

TEST_CASE("Interiors: the chimney is laid in stones, not in slabs, and joins the end wall") {
    for (const Vec2 size : {Vec2(640, 736), Vec2(960, 1216)}) {
        CAPTURE(size.x);
        WorldMesh mesh;
        (void)addFurnishings(mesh, {size, 7, "House R1"});
        const auto& batch = mesh.batches.at(0);
        int count = 0;
        float widest = 0, reach = 0, top = 0;
        for (std::size_t i = 0; i < batch.indices.size(); i += 3) {
            const auto& a = batch.vertices[batch.indices[i]];
            const auto& b = batch.vertices[batch.indices[i + 1]];
            const auto& c = batch.vertices[batch.indices[i + 2]];
            // Above the mantel only the hood and the stack are of pale stone.
            if (a.u < .75f || a.v > .25f || std::min({a.z, b.z, c.z}) < 143)
                continue;
            ++count;
            widest = std::max(widest, std::max({a.x, b.x, c.x}) - std::min({a.x, b.x, c.x}));
            reach = std::max({reach, a.y, b.y, c.y});
            top = std::max({top, a.z, b.z, c.z});
        }
        CHECK(count > 600);
        CHECK(widest < 42);
        CHECK(reach == size.y - .5f);
        CHECK(top > (size.x < 896 ? 348 : 328));
    }
}

TEST_CASE("Interiors: the shelves in the portrait show the resident's trade within the recess") {
    const auto shelves = [](std::string_view id, std::string_view type, u32 seed, bool wagon = false) {
        FurnishingRoom room{wagon ? Vec2(384, 544) : Vec2(640, 736),
                            seed,
                            {},
                            {},
                            {},
                            true,
                            wagon ? InteriorStyle::Wagon : InteriorStyle::Timber};
        room.type = type;
        room.specimen = id;
        WorldMesh mesh;
        CHECK(addFurnishings(mesh, room) == furnishingObstacles(room));
        const auto& batch = mesh.batches.at(0);
        checkTriangles(batch);
        // Only the inner half of the two tall shelves clears the dialogue panel.
        std::array<float, 64> outline{};
        std::array<bool, 3> edges{};
        std::size_t indices = 0;
        for (auto i : batch.indices) {
            const auto& p = batch.vertices[i];
            if (p.y <= room.size.y + 28)
                continue; // Ignore the worktop and the room in front of it.
            ++indices;
            if (p.y <= room.size.y + 100.5f) {
                const auto row = static_cast<int>((p.z - 100) / 51);
                const float z = p.z - 51 * row;
                const bool edge =
                    row == 0 ? z >= 106 && z <= 110 : row > 0 && row < 3 && z >= 100 && z <= 106;
                if (!(std::abs(p.x) >= 53 && std::abs(p.x) <= 126 && p.y >= room.size.y + 96 && edge))
                    FAIL("Moulding outside shelf edge");
                if (p.x > 0)
                    edges.at(row) = true;
                continue;
            }
            const int row = p.z >= 208 ? 2 : p.z >= 157 ? 1 : 0;
            const float h = p.z - (106 + 51 * row);
            if (!(std::abs(p.x) >= 53 && std::abs(p.x) <= 126 && p.y >= room.size.y + 100 &&
                  p.y < room.size.y + 136 && h >= 0 && h < (row == 2 ? 14 : 45)))
                FAIL("Stock outside the shelf at " << p.x << ", " << p.y << ", " << p.z);
            if (p.x >= 57 && p.x < 89 && row < 2) {
                auto& top = outline.at(row * 32 + static_cast<int>(p.x) - 57);
                top = std::max(top, h);
            }
        }
        CHECK(std::ranges::all_of(edges, [](bool trimmed) { return trimmed; }));
        CHECK(indices <= 4000 * 3);
        return outline;
    };
    std::set<std::array<float, 64>> shapes;
    for (auto id : {"thaw.switch", "thaw.kiln", "neighbours.luck", "neighbours.mirror", "neighbours.drum",
                    "neighbours.swarm", "neighbours.crumb", "last_post.orchard", "neighbours.paint"}) {
        INFO(id);
        CHECK(shapes.insert(shelves(id, "", 17)).second);
    }
    for (auto id : {"last_post.washer", "last_post.runner", "last_post.grain", "last_post.watch",
                    "last_post.sand", "thaw.pilot"}) {
        INFO(id);
        CHECK(shapes.insert(shelves(id, "Wagon", 17, true)).second);
    }
    CHECK(shelves("", "Tavern", 17) != shelves("", "Bank", 17));
    CHECK(shelves("thaw.switch", "", 17) == shelves("thaw.switch", "", 17));
    CHECK(shelves("thaw.switch", "", 17) != shelves("thaw.switch", "", 42));
}

TEST_CASE("Interiors: the speaker's work stays on the counter and in the dialogue cutaway") {
    FurnishingRoom room{{640, 736}, 21, {}, {}, {}, true};
    CHECK_FALSE(counterFocus(room));
    std::set<std::array<double, 3>> subjects;
    for (std::string_view id : {"neighbours.counterfeit", "neighbours.swarm", "neighbours.storm"}) {
        CAPTURE(id);
        room.type = id == "neighbours.counterfeit" ? "Bank" : "";
        room.specimen = id;
        const auto aim = counterFocus(room);
        REQUIRE(aim);
        CHECK(jarDripPoint(room).has_value() == (id == "neighbours.storm"));
        CHECK_FALSE(furnishingClue(room));
        auto ordinary = room;
        ordinary.specimen.clear();
        WorldMesh mesh;
        CHECK(addFurnishings(mesh, room) == furnishingObstacles(ordinary));
        CHECK(furnishingFires(room).size() == furnishingFires(ordinary).size());
        REQUIRE(mesh.batches.size() == 1);
        const auto& batch = mesh.batches.front();
        checkTriangles(batch);
        const auto moving = [&](float layer) {
            return std::ranges::count_if(batch.vertices, [&](auto p) { return p.vMin == -layer; });
        };
        const auto checkUnderside = [&](float layer, float z, float radius, int sides) {
            CAPTURE(layer);
            float twiceArea = 0;
            for (std::size_t i = 0; i < batch.indices.size(); i += 3) {
                const auto& a = batch.vertices[batch.indices[i]];
                if (a.vMin != -layer || a.z != z)
                    continue;
                const auto& b = batch.vertices[batch.indices[i + 1]];
                const auto& c = batch.vertices[batch.indices[i + 2]];
                if (b.z == z && c.z == z && b.vMin == -layer && c.vMin == -layer)
                    twiceArea += (b.y - a.y) * (c.x - a.x) - (b.x - a.x) * (c.y - a.y);
            }
            const float expected = sides * radius * radius * std::sin(2 * std::numbers::pi_v<float> / sides);
            CHECK(twiceArea == doctest::Approx(expected).epsilon(.0001));
        };
        if (id == "neighbours.counterfeit") {
            CHECK(moving(7) > 0);
            CHECK(moving(8) == moving(7));
            CHECK(moving(9) == 0);
            checkUnderside(7, 88, 3.55f, 24);
            checkUnderside(8, 88, 3.55f, 24);
        } else if (id == "neighbours.storm") {
            const auto bead = jarDripPoint(room);
            REQUIRE(bead);
            CHECK(glm::length(Vec2(*bead - *aim)) > 8.75f + .55f);
            CHECK(bead->y < aim->y);
            CHECK(bead->z > 110.6f);
            REQUIRE(moving(9) > 0);
            CHECK(moving(4) > 0);
            checkUnderside(9, 110.6f, 8.25f, 32);
            for (const auto& p : batch.vertices) {
                if (p.vMin != -9)
                    continue;
                // All parts of the lid, including its finial, rotate about
                // one rim. The packed coordinates must preserve that pivot.
                REQUIRE(p.uMin > p.uMax);
                CHECK(p.y - (p.uMin - 2) * 32 == doctest::Approx(aim->y + 8.75f));
                CHECK(p.z - (p.uMax + 2) * 32 == doctest::Approx(110));
                // Replay the vertex shader, including the instant just
                // before the front of the skirt clears the mouth.
                for (float angle : {0.f, .034f, .11f, .22f}) {
                    const float y = (p.uMin - 2) * 32, z = (p.uMax + 2) * 32;
                    const float height = 110 + z * std::cos(angle) - y * std::sin(angle);
                    const float offset = 8.75f + y * std::cos(angle) + z * std::sin(angle);
                    if (height < 110.6f && std::hypot(p.x - aim->x, offset) < 8.2f)
                        FAIL("Lid cuts through the jar at angle " << angle);
                }
            }
        }
        std::array<double, 3> shape{};
        std::vector<Vec3> action;
        const auto onSill = [&](const auto& p) {
            return std::abs(p.x) < 100 && p.y >= room.size.y - 16 && p.y <= room.size.y + 28 && p.z >= 76;
        };
        // Each disk starts with the centre of its underside.
        const auto coin = [&](float layer) {
            const auto v = std::ranges::find_if(batch.vertices, [layer](auto p) { return p.vMin == -layer; });
            REQUIRE(v != batch.vertices.end());
            return Vec2(v->x, v->y);
        };
        int towelCorners = 0;
        for (const auto& p : batch.vertices) {
            if (!onSill(p))
                continue;
            if (p.vMin == -1 && p.uMax != 0) {
                REQUIRE(id == "neighbours.counterfeit");
                CHECK(p.z == 88);
                CHECK(p.nz > .99f);
                CHECK(p.uMax < 0);
                const Vec2 silver = coin(7), span = coin(8) - silver;
                const auto xy = silver + span * (p.uMin - 4) + Vec2(-span.y, span.x) * (p.uMax + 4);
                CHECK(glm::distance(xy, Vec2(p.x, p.y)) < .001f);
                ++towelCorners;
            }
            if (!(p.x < -33 && p.x > -82 && p.z >= 86 && p.z <= 119 && p.sector == 1))
                FAIL("Counter work crosses the opening, timber or host's hands");
            if (!(p.u >= 0 && p.u <= 1 && p.v >= 0 && p.v <= 1))
                FAIL("Counter work samples outside the atlas");
            action.emplace_back(p.x, p.y, p.z);
            shape[0] += p.x;
            shape[1] += p.z;
            shape[2] += p.u + p.v + p.vMin;
        }
        CHECK(towelCorners == (id == "neighbours.counterfeit" ? 4 : 0));
        REQUIRE_FALSE(action.empty());
        // Even the narrowest rim should sample at most six atlas texels
        // per map unit in the 1024-square atlas.
        for (std::size_t i = 0; i < batch.indices.size(); i += 3) {
            if (!onSill(batch.vertices[batch.indices[i]]))
                continue;
            for (std::size_t j = 0; j < 3; ++j) {
                const auto& a = batch.vertices[batch.indices[i + j]];
                const auto& b = batch.vertices[batch.indices[i + (j + 1) % 3]];
                const float texels = 1024 * glm::length(Vec2(a.u - b.u, a.v - b.v));
                if (texels > 6 * glm::length(Vec3(a.x - b.x, a.y - b.y, a.z - b.z)))
                    FAIL("Compressed counter swatch at triangle " << i / 3);
            }
        }
        CHECK(subjects.insert(shape).second);
        for (float aspect : {4.f / 3, 16.f / 9, 21.f / 9}) {
            CAPTURE(aspect);
            render::Camera camera;
            camera.position = *aim + Vec3(7, -89, 67) * std::max(1.f, 1.6f / aspect);
            const Vec3 delta = *aim - camera.position;
            camera.fieldOfView = .65f;
            camera.yaw = std::atan2(delta.y, delta.x) - std::atan(.60f * aspect * std::tan(.325f));
            camera.pitch = std::atan2(delta.z, glm::length(Vec2(delta)));
            const float width = 720 * aspect;
            const float dialogue = 1 - 2 * (32 + std::clamp(width * .43f, 486.f, 572.f)) / width;
            for (auto p : action) {
                const auto at = camera.onView(p, aspect);
                if (!at || !(at->x > -.98f && at->x < dialogue && std::abs(at->y) < .95f))
                    FAIL("Dialogue covers the work at " << p.x << ", " << p.y << ", " << p.z);
            }
        }
    }
    room.host = false;
    CHECK_FALSE(counterFocus(room));
    room.host = true;
    room.state = "lost";
    CHECK_FALSE(counterFocus(room));
    room.state.clear();
    room.prop = "bell";
    CHECK_FALSE(counterFocus(room));
    room.prop.clear();
    room.size = {};
    CHECK_FALSE(counterFocus(room));
}

TEST_CASE("Interiors: the outdoor keepsakes identify the household without covering the doorway") {
    const DoorPanel door{{-212, 438, 144}, {.6f, -.8f, 0}, 112, 216};
    const Vec3 right(.8f, .6f, 0);
    const std::array addresses{"last_post.washer",
                               "last_post.stitch",
                               "last_post.bell",
                               "last_post.sand",
                               "last_post.watch",
                               "last_post.ledger",
                               "last_post.crew",
                               "last_post.barrel",
                               "last_post.oven",
                               "last_post.grain",
                               "last_post.runner",
                               "last_post.glass",
                               "last_post.sled",
                               "last_post.orchard",
                               "last_post.burnt",
                               "thaw.pilot",
                               "thaw.lock",
                               "thaw.kiln",
                               "thaw.echo",
                               "thaw.forger",
                               "thaw.switch",
                               "neighbours.crumb",
                               "neighbours.pine",
                               "neighbours.storm",
                               "neighbours.chalk",
                               "neighbours.bellows",
                               "neighbours.cradle",
                               "neighbours.rent",
                               "neighbours.counterfeit",
                               "neighbours.moth",
                               "neighbours.reed",
                               "neighbours.stair",
                               "neighbours.supper",
                               "neighbours.lasso",
                               "neighbours.paint",
                               "neighbours.spice",
                               "neighbours.chart",
                               "neighbours.swarm",
                               "neighbours.hour",
                               "neighbours.stone",
                               "neighbours.drum",
                               "neighbours.mirror",
                               "neighbours.luck"};
    std::set<std::array<double, 4>> shapes;
    std::vector<StreetMark> marks;
    for (auto address : addresses) {
        CAPTURE(address);
        const StreetMark mark{door, address};
        marks.push_back(mark);
        WorldMesh mesh;
        addStreetMarks(mesh, std::span(&mark, 1));
        REQUIRE(mesh.batches.size() == 1);
        const auto& b = mesh.batches.front();
        CHECK(b.texture == kFurnishingsTexture);
        REQUIRE_FALSE(b.indices.empty());
        const bool station = mark.specimen == "thaw.pilot" || mark.specimen == "last_post.washer";
        CHECK(b.indices.size() <= (station ? 750u : 450u) * 3);
        checkTriangles(b);
        std::array<double, 4> shape{};
        for (const auto& v : b.vertices) {
            if (v.vMin == -1 && v.uMax != 0)
                FAIL("Street marks should react only to weather");
            const Vec3 at(v.x, v.y, v.z), local = at - door.centre;
            const float x = glm::dot(local, right), relief = glm::dot(local, door.outward);
            if (!(x > door.width * .25f && x < door.width * .5f + 22 && relief >= -3 && relief < 36 &&
                  std::abs(local.z) < door.height * .5f && v.sector == 0 && v.darkness == 0 &&
                  glm::length(Vec3(v.nx, v.ny, v.nz)) > .999f && v.u >= 0 && v.v >= 0 && v.u <= 1 &&
                  v.v <= 1))
                FAIL("Bad exterior sign position " << x << ", " << relief << ", " << local.z);
            shape[0] += 1;
            shape[1] += x * x;
            shape[2] += local.z * local.z;
            shape[3] += relief * relief;
        }
        CHECK(shapes.insert(shape).second);
    }
    WorldMesh street;
    addStreetMarks(street, marks);
    REQUIRE(street.batches.size() == 1);
    REQUIRE(street.batches.front().sectors.size() == 1);
    CHECK(street.batches.front().sectors.front().indexCount == street.batches.front().indices.size());
    WorldMesh blank;
    const std::array invalid{StreetMark{door, "absent"}, StreetMark{{}, "thaw.pilot"}};
    addStreetMarks(blank, invalid);
    CHECK(blank.batches.empty());
}

TEST_CASE("Interiors: the furnishing texture works with and without optional artwork") {
    ArchitectureArt art;
    const auto plain = furnishingsAtlas(art);
    REQUIRE_FALSE(plain.empty());
    art.detail = art.street = art.quarry = core::Image(32, 32);
    std::ranges::fill(art.detail.pixels(), core::Rgba8{215, 153, 102, 255});
    std::ranges::fill(art.street.pixels(), core::Rgba8{110, 122, 138, 255});
    std::ranges::fill(art.quarry.pixels(), core::Rgba8{50, 40, 20, 255});
    const auto painted = furnishingsAtlas(art);
    CHECK(painted.width() == plain.width());
    CHECK(painted.height() == plain.height());
    CHECK(painted.pixels() != plain.pixels());
    CHECK(std::ranges::all_of(painted.pixels(), [](auto p) { return p.a == 255; }));
}

TEST_CASE("Interiors: a story clue occupies the first side bay within reach of the entrance") {
    for (const auto size : {Vec2(640, 736), Vec2(1536, 1664)}) {
        for (const auto prop : {"coat", "bell", "ledger", "barrel", "scope", "lantern", "ice"}) {
            INFO(std::string_view(prop));
            const FurnishingRoom room{size, size.x == 640 ? 0u : 1u, "Tavern", prop, "frost", true};
            const auto centre = furnishingClue(room);
            REQUIRE(centre);
            CHECK(std::abs(centre->x) > 92);
            CHECK(std::abs(centre->x) <= 134);
            CHECK(glm::distance(Vec3(0, 144, 160), *centre) < 512);
            WorldMesh mesh;
            auto obstacles = addFurnishings(mesh, room);
            CHECK(obstacles == furnishingObstacles(room));
            for (const auto& o : obstacles)
                if (std::abs(o.base.x) - o.radius < 92)
                    FAIL("Clue blocks the passage");
            REQUIRE_FALSE(mesh.batches.empty());
            checkTriangles(mesh.batches.front());
            auto& vertices = mesh.batches.front().vertices;
            if (room.prop == "coat") {
                CHECK_FALSE(std::ranges::any_of(vertices, [&](auto p) {
                    const float inward = (p.x - centre->x) * (centre->x < 0 ? -1 : 1);
                    return p.z > 7 && p.z < 50 && std::abs(p.y - centre->y) < 10 && inward < 20 &&
                           inward > -20;
                }));
            }
            CHECK(std::ranges::any_of(vertices, [&](auto p) {
                return glm::distance(Vec3(p.x, p.y, p.z), *centre) < 21 && p.z > 88;
            }));
            CHECK(std::ranges::any_of(vertices, [&](auto p) {
                return p.y > size.y + 100 && std::abs(p.x) >= 53 && std::abs(p.x) <= 126;
            }));
            for (const auto& p : vertices)
                if (p.y > size.y && !(p.y < size.y + 136 && p.z >= 106 && p.z < 222 && std::abs(p.x) >= 53 &&
                                      std::abs(p.x) <= 126))
                    FAIL("Props overlap the host at " << p.x << ", " << p.y << ", " << p.z);
        }
    }
    CHECK_FALSE(furnishingClue({{640, 736}, 0, "House R1", "unknown"}));
}

TEST_CASE("Interiors: both cuffs, the hem and the left shoulder of the fresh coat stay damp indoors") {
    const auto check = [](u32 seed, bool turned) {
        CAPTURE(seed);
        CAPTURE(turned);
        FurnishingRoom room{{384, 544},        seed, "Boats", "coat", {}, true, InteriorStyle::Wagon,
                            "last_post.washer"};
        if (turned)
            room.phase = "turned_cuffs";
        const auto centre = furnishingClue(room);
        REQUIRE(centre);
        WorldMesh mesh;
        (void)addFurnishings(mesh, room);
        REQUIRE(mesh.batches.size() == 1);
        bool hem = false, left = false, right = false, shoulder = false, fade = false;
        bool looseEnd = false, seam = false;
        for (const auto& p : mesh.batches.front().vertices) {
            const float x = (centre->y - p.y) * (seed == 0 ? 1.f : -1.f);
            // The scarlet thread runs from the exposed cuff to the left shoulder.
            if (p.u > .5f && p.u < .75f && p.v > .75f && p.v < 1 && std::hypot(p.x - centre->x, x) < 55) {
                if (!turned || x >= -20 || p.z < 106 || p.z > 164)
                    FAIL("Stray scarlet thread");
                looseEnd |= p.z < 109;
                seam |= p.z > 159;
            }
            if (p.vMin != -1 || p.uMax == 0)
                continue;
            if (!(p.uMax > 0 && p.uMax < p.uMin))
                FAIL("Invalid minimum moisture");
            if (p.z < 84) {
                hem |= p.z < 58 && p.uMax > .4f;
                fade |= p.z > 65 && p.uMax < .4f;
            } else if (turned ? p.z >= 98 && p.z < 108 && std::abs(x) > 23 && p.vMax == .8f
                              : p.z >= 87 && p.z < 110 && std::abs(x) > 24) {
                const bool wetEdge = p.z < (turned ? 99 : 95) && p.uMax > .4f;
                left |= x < 0 && wetEdge;
                right |= x > 0 && wetEdge;
            } else if (p.z > 144 && x < -5) {
                shoulder |= p.z > 157 && p.uMax > .5f;
            } else
                FAIL("Moisture spread beyond the coat's wet edges and shoulder");
        }
        CHECK(hem);
        CHECK(fade);
        CHECK(left);
        CHECK(right);
        CHECK(shoulder);
        CHECK(looseEnd == turned);
        CHECK(seam == turned);
    };
    for (u32 seed : {0u, 1u}) {
        check(seed, false);
        check(seed, true);
    }
}

TEST_CASE("Interiors: drawing up Lenn's left sleeve exposes the burn Meret saves") {
    for (u32 seed : {0u, 1u}) {
        FurnishingRoom room{{384, 544},        seed, "Boats", "coat", {}, true, InteriorStyle::Wagon,
                            "last_post.washer"};
        const auto aim = furnishingClue(room);
        REQUIRE(aim);
        const float side = aim->x > 0 ? 1.f : -1.f;
        for (const auto phase : {"", "turned_cuffs", "coat", "end_bond", "end_quiet", "end_open"}) {
            CAPTURE(seed);
            CAPTURE(phase);
            room.phase = phase;
            WorldMesh mesh;
            (void)addFurnishings(mesh, room);
            REQUIRE(mesh.batches.size() == 1);
            const bool cut = room.phase == "end_open";
            const bool exposed = cut || room.phase == "coat" || room.phase == "end_bond";
            // Sample the charcoal above the buttonholes, on the face of the fold.
            // The detached sleeve hangs closer to the centre of the stand.
            bool top = false, bottom = false;
            for (const auto& p : mesh.batches.front().vertices) {
                const float x = (aim->y - p.y) * side;
                const float depth = (aim->x - p.x) * side;
                const float height = p.z - (cut ? 122.f : 125.f);
                if (p.u >= .25f || p.v <= .75f || std::abs(height) > 4 || std::abs(x) < 20 ||
                    std::abs(x) > 40 || depth < (cut ? 7.f : 13.f) || depth > 16)
                    continue;
                if (x > 0)
                    FAIL("Burn on the wrong sleeve");
                top |= height > 2;
                bottom |= height < -2;
            }
            CHECK(top == exposed);
            CHECK(bottom == exposed);
        }
    }
}

TEST_CASE("Interiors: only the bond leaves fifteen different hands on a seven-day roster") {
    FurnishingRoom room{{384, 544}, 0, "Boats", "coat", {}, true, InteriorStyle::Wagon};
    const auto centre = furnishingClue(room);
    REQUIRE(centre);
    for (const auto phase : {"end_bond", "end_open", "end_quiet"}) {
        CAPTURE(phase);
        room.phase = phase;
        WorldMesh mesh;
        (void)addFurnishings(mesh, room);
        REQUIRE(mesh.batches.size() == 1);
        std::array<bool, 8> rules{};
        std::array<std::array<int, 4>, 21> cells{};
        std::array<bool, 4> tucked{};
        for (const auto& p : mesh.batches.front().vertices) {
            // Undo the tilt of the sheet and sample only the ink in front of it.
            const float across = centre->y - p.y - 6, up = p.z - 111.65f;
            const float x = (across - .1f * up) / 1.01f;
            const float y = (up + .1f * across) / 1.01f;
            const float ink = centre->x - p.x - 21.9f + .025f * y;
            if (room.phase == "end_bond" && p.vMin == -1 && p.vMax == .65f && p.z < 116) {
                // Both lower corners, front and back, must end inside the
                // solid part of the bevelled rim, out of sight from either side.
                const float side = centre->y - p.y, depth = p.x - centre->x;
                CHECK(side > 5);
                CHECK(side < 31);
                CHECK(std::abs(depth + 17) < 5.35f);
                CHECK(std::abs(p.z - 113) < 1.5f);
                tucked[(x > 11 ? 2 : 0) + (ink < -.1f)] = true;
            }
            if (ink < .03f || ink > .15f || x < .75f || x > 22.25f || y < 9.8f || y > 28.2f)
                continue;
            const int rule = static_cast<int>(std::round((x - 1) / 3));
            if (std::abs(x - (1 + 3 * rule)) < .25f) {
                rules[rule] = true;
                continue;
            }
            const int day = static_cast<int>((x - 1) / 3), row = static_cast<int>((y - 10) / 6);
            const float height = y - (10 + 6 * row);
            if (height > .5f && height < 5.5f) {
                const int bin = static_cast<int>((x - 1 - 3 * day) / .75f);
                auto& value = cells[7 * row + day][bin];
                value = std::max(value, static_cast<int>(std::round(10 * height)));
            }
        }
        const bool schedule = room.phase == "end_bond";
        CHECK(std::ranges::count(tucked, true) == (schedule ? 4 : 0));
        CHECK(std::ranges::count(rules, true) == (schedule ? 8 : 0));
        std::set<std::array<int, 4>> hands;
        for (std::size_t i = 0; i < cells.size(); ++i) {
            if (cells[i] == std::array<int, 4>{})
                continue;
            CHECK(i % 7 != 6);
            CHECK(hands.insert(cells[i]).second);
        }
        CHECK(hands.size() == (schedule ? 15 : 0));
    }
}

TEST_CASE("Interiors: eleven pieces of evidence change in place without moving their interaction target") {
    const auto check = [](const char* id, const char* prop, std::initializer_list<const char*> phases) {
        FurnishingRoom room{{384, 544}, 29, "Boats", prop, "warm", true, InteriorStyle::Wagon, id};
        const auto centre = furnishingClue(room);
        REQUIRE(centre);
        const auto obstacles = furnishingObstacles(room);
        const auto fires = furnishingFires(room);
        std::set<std::array<double, 5>> appearances;
        for (auto phase : phases) {
            CAPTURE(id);
            CAPTURE(phase);
            room.phase = phase;
            CHECK(furnishingClue(room) == centre);
            CHECK(std::ranges::equal(furnishingFires(room), fires, [](const auto& a, const auto& b) {
                return a.base == b.base && a.height == b.height;
            }));
            WorldMesh mesh;
            CHECK(addFurnishings(mesh, room) == obstacles);
            REQUIRE(mesh.batches.size() == 1);
            const auto& batch = mesh.batches.front();
            checkTriangles(batch);
            // A change in pose, silhouette, finish or wear should be visible.
            std::array<double, 5> shape{};
            bool marked = false;
            const bool wetCoat = room.prop == "coat" && (room.phase.empty() || room.phase == "turned_cuffs");
            float peg = 0, wire = 0;
            for (const auto& p : batch.vertices) {
                const Vec3 pos(p.x, p.y, p.z);
                if (!std::isfinite(p.x + p.y + p.z + p.u + p.v + p.nx + p.ny + p.nz) ||
                    std::abs(glm::length(Vec3(p.nx, p.ny, p.nz)) - 1) > .001f)
                    FAIL("Invalid evidence surface");
                if (glm::distance(pos, *centre) < 86) {
                    if (p.z > 2 && (std::abs(p.x) < 92 || std::abs(p.x) > 180))
                        FAIL("Evidence outside the side bay");
                    shape[0] += 1;
                    shape[1] += p.x * p.x;
                    shape[2] += p.y * p.y;
                    shape[3] += p.z * p.z;
                    shape[4] += p.u + 3 * p.v + p.vMin + p.vMax;
                    if (room.prop == "coat" && std::abs(p.y - centre->y) <= 3.5f) {
                        const float depth = std::abs(p.x) - std::abs(centre->x);
                        if (p.z >= 183 && p.z <= 189)
                            peg = std::min(peg, depth);
                        if (p.z == 190)
                            wire = std::min(wire, depth);
                    }
                }
                if (p.vMin >= 0)
                    continue;
                if (p.vMin == -1 && !wetCoat && p.uMax != 0)
                    FAIL("Only the coat before pulling the threads can retain moisture in dry weather");
                marked = true;
                if (!(p.uMin > p.uMax && p.vMin >= -6 && p.vMin <= -1 && p.vMax >= 0 && p.vMax <= 1 &&
                      std::hypot(p.x - centre->x, p.y - centre->y) < 68 && p.z <= 196))
                    FAIL("Invalid local weather mark");
            }
            if (room.prop == "coat") {
                CHECK(wire < 0);
                CHECK(peg < wire);
            }
            CHECK(marked);
            CHECK(appearances.insert(shape).second);
        }
    };
    check("last_post.washer", "coat", {"", "turned_cuffs", "coat", "end_bond", "end_quiet", "end_open"});
    check("last_post.bell", "bell", {"", "knock", "board", "daughter"});
    check("last_post.ledger", "ledger", {"", "ink"});
    check("last_post.barrel", "barrel", {"", "tapped"});
    check("last_post.glass", "scope", {"", "focused", "signal", "reserve"});
    check("thaw.pilot", "lantern", {"", "frost_hook", "border", "forger"});
    check("thaw.lock", "ice", {"", "notch", "lock", "end_south"});
    check("thaw.kiln", "lantern", {"", "splice", "kiln", "end_north"});
    check("thaw.echo", "lantern", {"", "beat", "echo"});
    check("thaw.forger", "ice", {"", "catch", "end_cross", "end_north", "end_south"});
    check("thaw.switch", "lantern", {"", "joined", "split", "end_north", "end_south", "end_cross"});
}

TEST_CASE("Interiors: only the cord and spoon swing, with the ripple centred on the water") {
    for (u32 seed : {0u, 1u}) {
        FurnishingRoom room{{640, 736},      seed, "Boats", "bell", "warm", true, InteriorStyle::Timber,
                            "last_post.bell"};
        WorldMesh mesh;
        REQUIRE_FALSE(addFurnishings(mesh, room).empty());
        const auto aim = furnishingClue(room);
        REQUIRE(aim);
        bool pinned = false, swinging = false, centre = false, edge = false;
        for (const auto& p : mesh.batches.at(0).vertices) {
            if (p.vMin == -3) {
                if (p.z >= 163) {
                    pinned = true;
                    CHECK(p.vMax == 0);
                } else if (p.z < 118) {
                    swinging = true;
                    CHECK(p.vMax == 1);
                }
            }
            if (p.vMin == -4) {
                const Vec2 radial(p.uMin - 2, p.uMax + 2);
                centre |= glm::length(radial) < .01f;
                edge |= glm::length(radial) > .99f;
                const Vec2 expected(aim->x + (aim->x > 0 ? -6 : 6), aim->y);
                CHECK(glm::distance(expected, Vec2(p.x, p.y) - radial * 18.f) < .001f);
            }
        }
        CHECK(pinned);
        CHECK(swinging);
        CHECK(centre);
        CHECK(edge);
    }
}

TEST_CASE("Interiors: the ice in the lock keeper's cup leaves the copper body visible") {
    FurnishingRoom room{{640, 736}, 18, "Stables", "ice", "warm", true, InteriorStyle::Timber, "thaw.lock"};
    for (auto phase : {"", "notch", "lock", "end_south"}) {
        room.phase = phase;
        WorldMesh mesh;
        REQUIRE_FALSE(addFurnishings(mesh, room).empty());
        const auto& vertices = mesh.batches.front().vertices;
        // The table ends at 97. Only the ice at the mouth carries frost.
        CHECK(std::ranges::any_of(vertices, [](auto p) { return p.vMin == -2 && p.z > 132; }));
        CHECK_FALSE(std::ranges::any_of(vertices, [](auto p) { return p.vMin == -2 && p.z < 105; }));
    }
}

TEST_CASE("Interiors: both inspection angles see the frost hook on the wagon post") {
    for (u32 seed : {0u, 1u}) {
        CAPTURE(seed);
        FurnishingRoom room{{384, 544}, seed, "Boats", "lantern", "warm", true, InteriorStyle::Wagon};
        const auto aim = furnishingClue(room);
        REQUIRE(aim);
        const float side = aim->x > 0 ? 1.f : -1.f;
        for (const auto phase : {"", "frost_hook", "border"}) {
            CAPTURE(phase);
            room.phase = phase;
            WorldMesh mesh;
            (void)addFurnishings(mesh, room);
            REQUIRE(mesh.batches.size() == 1);
            const auto& batch = mesh.batches.front();
            // The post spans y=260..284 with its leading face at |x|=177.
            // Its ice must stay on the wood, clear of the lamp and its ring.
            bool stem = false, trail = false;
            for (const auto& p : batch.vertices) {
                if (p.vMin != -2 || side * p.x < 174)
                    continue;
                if (side * p.x < 176.5f || side * p.x >= 177 || std::abs(p.y - 272) >= 12)
                    FAIL("Frost detached from the post");
                stem |= p.z > 147;
                trail |= p.z < 109;
            }
            const bool moved = room.phase == "frost_hook";
            CHECK(stem == moved);
            CHECK(trail == moved);
            if (!moved)
                continue;

            // The first triangle on the ray from the inspection camera to
            // the upper stroke must be ice on the post, not part of the lamp.
            const Vec3 eye{0, aim->y - 78, aim->z + 60};
            const Vec3 delta = Vec3(side * 177, 272 - 1.5f * side, 144) - eye;
            const auto ray = glm::normalize(delta);
            const auto corner = [&](std::size_t i) {
                const auto& p = batch.vertices.at(batch.indices[i]);
                return Vec3(p.x, p.y, p.z);
            };
            float closest = glm::length(delta);
            bool visible = false;
            for (std::size_t i = 0; i < batch.indices.size(); i += 3) {
                const std::array face{corner(i), corner(i + 1), corner(i + 2)};
                const auto normal = glm::cross(face[1] - face[0], face[2] - face[0]);
                if (auto hit = game::rayPolygon(face, normal, eye, ray, closest)) {
                    closest = *hit;
                    const auto& p = batch.vertices[batch.indices[i]];
                    visible = p.vMin == -2 && side * p.x > 176.5f;
                }
            }
            CHECK(visible);
        }
    }
}

TEST_CASE("Interiors: both inspection angles see the flame between the lantern stays") {
    for (u32 seed : {0u, 1u}) {
        const auto check = [&](const char* specimen, const char* phase) {
            CAPTURE(seed);
            CAPTURE(specimen);
            CAPTURE(phase);
            FurnishingRoom room{{384, 544},           seed,     "Boats", "lantern", "safe", true,
                                InteriorStyle::Wagon, specimen, phase};
            const auto aim = furnishingClue(room);
            REQUIRE(aim);
            const auto fires = furnishingFires(room);
            const auto lamp =
                std::ranges::find_if(fires, [&](auto f) { return glm::distance(f.base, *aim) < 25; });
            REQUIRE(lamp != fires.end());
            WorldMesh mesh;
            REQUIRE_FALSE(addFurnishings(mesh, room).empty());
            const auto& batch = mesh.batches.front();
            const auto corner = [&](std::size_t i) {
                const auto& p = batch.vertices.at(batch.indices[i]);
                return Vec3(p.x, p.y, p.z);
            };
            // Visits frames the object from 78 units toward the entrance.
            // Check the drawn triangles, including open shutters and the hasp.
            const Vec3 eye{0, aim->y - 78, aim->z + 60};
            for (const float height : {3.f, 8.f, 12.f}) {
                CAPTURE(height);
                const Vec3 delta = lamp->base + Vec3(0, 0, height) - eye;
                const float length = glm::length(delta);
                const auto ray = delta / length;
                for (std::size_t i = 0; i < batch.indices.size(); i += 3) {
                    const std::array face{corner(i), corner(i + 1), corner(i + 2)};
                    const auto normal = glm::cross(face[1] - face[0], face[2] - face[0]);
                    if (auto hit = game::rayPolygon(face, normal, eye, ray, length - .1f)) {
                        const auto p = eye + ray * *hit;
                        FAIL("Flame occluded at " << p.x << ", " << p.y << ", " << p.z);
                    }
                }
            }
        };
        check("thaw.pilot", "");
        check("thaw.echo", "echo");
        check("thaw.kiln", "splice");
        for (auto phase : {"", "joined", "split", "end_north", "end_south", "end_cross"})
            check("thaw.switch", phase);
    }
}

TEST_CASE("Interiors: survivors can relight their lantern without losing the clue") {
    for (const auto id : {"thaw.pilot", "thaw.echo"}) {
        FurnishingRoom room{{640, 736},
                            18,
                            "House R1",
                            "lantern",
                            "dark",
                            true,
                            InteriorStyle::Timber,
                            id,
                            std::string_view(id) == "thaw.pilot" ? "forger" : "echo"};
        const auto centre = furnishingClue(room);
        REQUIRE(centre);
        for (auto state : {"dark", "frost", "safe", "lost"}) {
            room.state = state;
            CHECK(furnishingClue(room) == centre);
            const auto lit = std::ranges::any_of(furnishingFires(room),
                                                 [&](auto f) { return glm::distance(*centre, f.base) < 25; });
            CHECK(lit == (room.state == "safe"));
            WorldMesh mesh;
            REQUIRE_FALSE(addFurnishings(mesh, room).empty());
            checkTriangles(mesh.batches.front());
        }
    }
}

TEST_CASE("Interiors: cold hearths are out, a shelter has extra baggage") {
    FurnishingRoom room{{640, 736}, 18, "House R1", "lantern"};
    const auto warm = furnishingObstacles(room);
    CHECK(furnishingFires(room).size() > 2);
    room.state = "dark";
    CHECK(furnishingFires(room).size() == 1);
    room.state = "frost";
    CHECK(furnishingFires(room).empty());
    room.state = "lost";
    CHECK(furnishingFires(room).empty());
    CHECK(furnishingObstacles(room).size() < warm.size());
    room.state = "safe";
    CHECK(furnishingObstacles(room) != warm);
    WorldMesh shelter;
    CHECK(addFurnishings(shelter, room) == furnishingObstacles(room));
    checkTriangles(shelter.batches.at(0));
    CHECK(furnishingFires(room).size() > 2);
}
TEST_CASE("Interiors: rooms fit their own architecture and every parcel wagon can hold the evidence") {
    for (auto style :
         {InteriorStyle::Wagon, InteriorStyle::Vault, InteriorStyle::Tower, InteriorStyle::Timber}) {
        CAPTURE(static_cast<int>(style));
        const bool wagon = style == InteriorStyle::Wagon;
        for (auto prop : {"coat", "bell", "ledger", "scope", "ice", "barrel", "lantern", ""}) {
            INFO(std::string_view(prop));
            const bool empty = std::string_view(prop).empty();
            const Vec2 size = wagon ? Vec2(384, 544) : (empty ? Vec2(640, 736) : Vec2(896, 1024));
            const FurnishingRoom room{size, 23, "Temple", prop, "warm", true, style};
            const auto clue = furnishingClue(room);
            REQUIRE(clue.has_value() == !empty);
            WorldMesh mesh;
            const auto obstacles = addFurnishings(mesh, room);
            REQUIRE_FALSE(obstacles.empty());
            CHECK(obstacles == furnishingObstacles(room));
            const auto& batch = mesh.batches.at(0);
            checkTriangles(batch);
            const float half = size.x * .5f;
            const auto clear = [&](float x, float y, float z, float radius) {
                const float edge = half - std::abs(x);
                if (!(edge >= radius && y >= radius && y <= size.y - radius))
                    return false;
                if (style == InteriorStyle::Tower && edge + std::min(y, size.y - y) < 171 + 1.415f * radius)
                    return false;
                if (z <= 2)
                    return true;
                if (style == InteriorStyle::Timber && size.x >= 896 && std::abs(y - 341) < 24 + radius &&
                    std::abs(x) + radius > 166 && z < 267)
                    return false;
                if (wagon && (z > 255 || edge < 12 + radius))
                    return false;
                return std::abs(x) >= 92 + radius || z >= 300;
            };
            for (const auto& p : batch.vertices) {
                if (p.y >= size.y + 96 && p.y < size.y + 136 && std::abs(p.x) >= 53 && std::abs(p.x) <= 126 &&
                    p.z >= 106 && p.z < 222)
                    continue;
                if (!clear(p.x, p.y, p.z, 0))
                    FAIL("Room architecture conflict " << p.x << ", " << p.y << ", " << p.z);
            }
            for (const auto& o : obstacles) {
                if (!clear(o.base.x, o.base.y, o.base.z + 3, o.radius))
                    FAIL("Obstruction " << o.base.x << ", " << o.base.y);
            }
            if (clue) {
                CHECK(glm::distance(*clue, Vec3(0, 144, 160)) < 512);
                CHECK(std::ranges::any_of(batch.vertices, [&](auto p) {
                    return glm::distance(Vec3(p.x, p.y, p.z), *clue) < 21 && p.z > 88;
                }));
            }
            if (style == InteriorStyle::Vault)
                CHECK(std::ranges::any_of(batch.vertices, [&](auto p) {
                    return p.z > 260 && p.z < 300 && p.y > size.y - 20 && p.x < -150;
                }));
            if (style == InteriorStyle::Tower && empty)
                CHECK(std::ranges::any_of(batch.vertices, [&](auto p) {
                    return p.z > 300 && p.y > size.y * .55f && std::abs(p.x) < 80;
                }));
            const auto fires = furnishingFires(room);
            CHECK_FALSE(fires.empty());
            if (wagon)
                CHECK_FALSE(std::ranges::any_of(fires, [](auto f) { return f.height > 20; }));
        }
    }
}
TEST_CASE("Interiors: winter reaches the entrance, a deserted wagon retains only the fixtures") {
    for (auto style :
         {InteriorStyle::Timber, InteriorStyle::Tower, InteriorStyle::Vault, InteriorStyle::Wagon}) {
        const auto size = style == InteriorStyle::Wagon ? Vec2(384, 544) : Vec2(640, 736);
        FurnishingRoom room{size, 581, "House R1", "lantern", "frost", false, style};
        WorldMesh mesh;
        const auto occupied = addFurnishings(mesh, room);
        CHECK(std::ranges::any_of(mesh.batches.at(0).vertices, [](auto p) {
            return p.y < 116 && std::abs(p.x) < 76 && p.z > 0 && p.z < 2;
        }));
        room.state = "lost";
        CHECK(furnishingObstacles(room).size() < occupied.size());
        CHECK(furnishingFires(room).empty());
    }
}
TEST_CASE("Interiors: upper rooms leave the approach, stairs and landing unobstructed") {
    for (auto style : {InteriorStyle::Timber, InteriorStyle::Vault, InteriorStyle::Tower}) {
        CAPTURE(static_cast<int>(style));
        for (auto size : {Vec2(896, 1024), Vec2(1536, 1664)}) {
            const FurnishingRoom room{size, 51, "Tavern", "ice", "warm", true, style};
            WorldMesh mesh;
            const auto obstacles = addFurnishings(mesh, room);
            REQUIRE(std::ranges::any_of(obstacles, [](auto o) { return o.base.z == 352; }));
            CHECK(obstacles == furnishingObstacles(room));
            const float half = size.x * .5f;
            const auto clear = [&](float x, float y, float z, float r) {
                if (x + r > half - 219)
                    return false;
                // The party turns right from the entrance to reach the first step.
                if (z < 352 && x > 0 && r > 0 && std::abs(y - 144) < 37 + r)
                    return false;
                if (z < 352)
                    return true;
                const auto inset = x + half;
                if (inset - r < 18)
                    return false;
                switch (style) {
                case InteriorStyle::Timber:
                    return inset + r <= 230 && y - r >= 64 && y + r <= size.y - 64 &&
                           std::abs(y - size.y * .5f) >= 112 + r;
                case InteriorStyle::Tower:
                    return inset + r <= 216 && y - r >= 158 && y + r <= size.y - 158;
                case InteriorStyle::Vault:
                    return inset + r <= 84 && y >= r && y + r <= size.y;
                case InteriorStyle::Court:
                case InteriorStyle::Wagon:
                    return false;
                }
                return false;
            };
            for (auto o : obstacles)
                if (!clear(o.base.x, o.base.y, o.base.z, o.radius))
                    FAIL("Obstacle in a stair or landing " << o.base.x << ", " << o.base.y << ", "
                                                           << o.base.z);
            const auto& batch = mesh.batches.at(0);
            for (auto p : batch.vertices)
                if (!clear(p.x, p.y, p.z, 0))
                    FAIL("Furniture in a stair or landing " << p.x << ", " << p.y << ", " << p.z);
            checkTriangles(batch);
        }
    }
}

TEST_CASE("Interiors: the audience chamber frames the keeper and leaves the whole approach open") {
    for (const auto size : {Vec2(640, 736), Vec2(896, 1024), Vec2(1536, 1664)}) {
        const float half = size.x * .5f, depth = size.y;
        for (u32 seed : {0u, 15u}) {
            CAPTURE(size.x);
            CAPTURE(seed);
            FurnishingRoom room{size, seed, "Throne", {}, "warm", true, InteriorStyle::Court};
            WorldMesh mesh;
            const auto stands = addFurnishings(mesh, room);
            CHECK(stands == furnishingObstacles(room));
            REQUIRE(stands.size() == 2);
            for (const auto& o : stands) {
                CHECK(std::abs(o.base.x) - o.radius >= 218);
                CHECK(std::abs(o.base.x) + o.radius < half);
                CHECK(o.base.z == 0);
                CHECK(o.base.y + o.radius < depth);
            }
            REQUIRE(mesh.batches.size() == 1);
            const auto& batch = mesh.batches.front();
            CHECK(batch.texture == kFurnishingsTexture);
            REQUIRE(batch.sectors.size() == 1);
            CHECK(batch.sectors[0].sector == 1);
            CHECK(batch.sectors[0].indexCount == batch.indices.size());
            REQUIRE(batch.indices.size() % 3 == 0);
            CHECK(batch.indices.size() <= 3 * 6000);
            checkTriangles(batch);
            const auto& v = batch.vertices;
            const auto threshold = [&](const WorldVertex& p) {
                const float x = std::abs(p.x), y = std::abs(p.y - (depth - 15));
                if (std::abs(x - 102) <= 7 && y <= 7 && p.z <= 74)
                    return true;
                const float t = x / 100;
                return x <= 100 && y <= 2 && std::abs(p.z - (48 + 14 * t * t)) <= 2;
            };
            for (const auto& p : v) {
                if (!(p.sector == 1 && p.u >= 0 && p.u <= 1 && p.v >= 0 && p.v <= 1 && p.vMin >= 0 &&
                      std::abs(glm::length(Vec3(p.nx, p.ny, p.nz)) - 1) < .001f && std::abs(p.x) <= half &&
                      p.y >= depth - 137 && p.y <= depth + 256 && p.z >= 0 && p.z <= 464))
                    FAIL("Invalid court vertex " << p.x << ", " << p.y << ", " << p.z);
                if (p.y > depth && (std::abs(p.x) > 192 || p.z > 384))
                    FAIL("Court furnishing crosses the recess");
                if (p.y < depth - 16 && std::abs(p.x) < 218 && !threshold(p))
                    FAIL("Court furnishing crosses the approach");
            }
            // Test triangle extents too. A counter slab could span the entire
            // keeper space without putting a single vertex inside it.
            u32 ropeTriangles = 0;
            for (u32 i = 0; i < batch.indices.size(); i += 3) {
                const auto& a = v[batch.indices[i]];
                const auto& b = v[batch.indices[i + 1]];
                const auto& c = v[batch.indices[i + 2]];
                if (threshold(a) && threshold(b) && threshold(c)) {
                    CHECK(std::max({a.x, b.x, c.x}) - std::min({a.x, b.x, c.x}) <= 20.01f);
                    ++ropeTriangles;
                    continue;
                }
                const auto low = std::min({a.z, b.z, c.z}), nearY = std::min({a.y, b.y, c.y});
                if (std::min({a.x, b.x, c.x}) < 98 && std::max({a.x, b.x, c.x}) > -98 &&
                    nearY < depth + 121 && low < 232)
                    FAIL("Court furniture obscures the keeper or marker");
                if (nearY < depth + 136 && std::max({a.y, b.y, c.y}) > depth + 96 && low < 222 &&
                    std::max({a.z, b.z, c.z}) > 100)
                    FAIL("Shop shelf or stock in the audience chamber");
            }
            CHECK(ropeTriangles <= 400);
            CHECK(std::ranges::any_of(v, [&](auto p) { return p.x == 0 && p.y == depth - 17 && p.z == 48; }));
            for (float s : {-1.f, 1.f}) {
                CHECK(std::ranges::any_of(
                    v, [&](auto p) { return p.x == s * 102 && p.y == depth - 15 && p.z == 74; }));
            }
            CHECK(std::ranges::any_of(
                v, [&](auto p) { return std::abs(p.x) < 36 && p.y < depth && p.z > 400; }));
            CHECK(std::ranges::any_of(v, [&](auto p) {
                return std::abs(p.x) < 12 && p.y > depth + 158 && p.y < depth + 224 && p.z > 275;
            }));
            CHECK(std::ranges::any_of(
                v, [&](auto p) { return std::abs(p.x) > 122 && p.y > depth + 224 && p.z > 290; }));
            const auto fires = furnishingFires(room);
            REQUIRE(fires.size() == 4);
            for (const auto& fire : fires) {
                CHECK(fire.height <= 20);
                CHECK(std::abs(fire.base.x) > 98);
                CHECK(std::ranges::any_of(
                    v, [&](auto p) { return glm::distance(fire.base, Vec3(p.x, p.y, p.z)) < 1.2f; }));
            }
            for (auto state : {"dark", "lost", "frost"}) {
                room.state = state;
                CHECK(furnishingFires(room).empty());
            }
            room.state = "warm";
            room.host = false;
            WorldMesh vacant;
            CHECK(addFurnishings(vacant, room) == stands);
            CHECK(furnishingFires(room).size() == 2);
            CHECK(std::ranges::all_of(vacant.batches.at(0).vertices, [&](auto p) { return p.y <= depth; }));
        }
    }
}

TEST_CASE("Interiors: court heraldry varies independently of shop stock and story hints") {
    FurnishingRoom room{{896, 1024}, 0, "Throne", {}, "warm", true, InteriorStyle::Court};
    const auto build = [&] {
        WorldMesh mesh;
        (void)addFurnishings(mesh, room);
        return std::move(mesh.batches.at(0));
    };
    const auto original = build();
    room.seed = 1;
    const auto dyed = build();
    CHECK(dyed.indices == original.indices);
    CHECK_FALSE(std::ranges::equal(original.vertices, dyed.vertices,
                                   [](auto a, auto b) { return a.u == b.u && a.v == b.v; }));
    room.seed = 2;
    CHECK(build().indices.size() != original.indices.size());
    // The two entries to 158 identify the same court. Test the rendered
    // tincture and rays on the shield independently of all other furniture.
    const auto heraldry = [&](u32 seed) {
        room.seed = seed;
        const auto batch = build();
        const auto& vertices = batch.vertices;
        const auto cloth = std::ranges::find_if(
            vertices, [&](auto p) { return p.x == 0 && p.y == room.size.y - 13 && p.z == 393; });
        REQUIRE(cloth != vertices.end());
        const auto rays = std::ranges::count_if(
            vertices, [&](auto p) { return p.x == 0 && p.y < room.size.y - 13 && p.z == 393; });
        CHECK((rays == 8 || rays == 12 || rays == 16));
        CHECK(static_cast<int>(cloth->v * 4) == 2);
        return std::pair{static_cast<int>(cloth->u * 4), static_cast<int>(rays)};
    };
    const auto firstEntrance = heraldry(3276774182u);
    std::set<std::pair<int, int>> devices;
    for (u32 seed : {896919350u, 1262798494u, 3276774182u, 2164608070u, 1960197366u, 2833093062u}) {
        const auto arms = heraldry(seed);
        CHECK(devices.insert(arms).second);
        if (seed == 3276774182u)
            CHECK(arms == firstEntrance);
    }
    room.seed = 0;
    room.specimen = "neighbours.storm";
    CHECK_FALSE(counterFocus(room));
    CHECK_FALSE(jarDripPoint(room));
    CHECK(build().indices == original.indices);
    room.prop = "lantern";
    CHECK_FALSE(furnishingClue(room));
    CHECK(build().indices == original.indices);
}
} // namespace
