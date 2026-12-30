#include "mm6r/assets/surface.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <set>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

TEST_CASE("Room textures: local keys work without an art pack and keep opaque mip levels") {
    std::set<unsigned> samples;
    for (const auto* key :
         {"#room-floor", "#room-wall", "#room-ceiling", "#room-beam", "#room-stone", "#room-door",
          "#room-window", "#room-service", "#room-lime", "#room-oak", "#room-vault", "#room-rose"}) {
        CAPTURE(key);
        const auto tile = roomTexture(key, {});
        REQUIRE(tile.width() == 256);
        REQUIRE(tile.height() == 256);
        CHECK(std::ranges::all_of(tile.pixels(), [](auto pixel) { return pixel.a == 255; }));
        const auto first = tile.at(0, 0);
        CHECK(std::ranges::any_of(tile.pixels(), [first](auto p) { return p.r != first.r; }));
        unsigned sum = 0;
        for (const auto pixel : tile.pixels())
            sum += pixel.r;
        CHECK(samples.insert(sum).second);
    }
    const auto rose = roomTexture("#room-rose", {});
    REQUIRE_FALSE(rose.empty());
    CHECK(std::ranges::count_if(rose.pixels(), [](auto p) { return p.r > p.b + 48; }) > 256);
    CHECK(std::ranges::count_if(rose.pixels(), [](auto p) { return p.b > p.r + 48; }) > 256);
    CHECK(roomTexture("ordinary", {}).empty());
    CHECK(roomTexture("#room-unknown", {}).empty());
    ArchitectureArt art;
    art.quarry = core::Image(65, 65);
    std::ranges::fill(art.quarry.pixels(), core::Rgba8{31, 40, 24, 255});
    const auto floor = roomTexture("#room-floor", art);
    REQUIRE_FALSE(floor.empty());
    CHECK(floor.at(42, 43).r < 55);
}

TEST_CASE("Street joinery sits on the exterior, with finite bounds, ranges and face normals") {
    WorldMesh mesh;
    addDoorPanels(mesh, {});
    CHECK(mesh.batches.empty());
    const std::array doors{
        DoorPanel{.centre = {100, 0, 96}, .outward = {-1, 0, 0}, .width = 120, .height = 192}, DoorPanel{}};
    addDoorPanels(mesh, doors);
    REQUIRE_FALSE(mesh.batches.empty());
    bool found = false;
    for (const auto& batch : mesh.batches) {
        found |= batch.texture == "#room-door";
        REQUIRE_FALSE(batch.vertices.empty());
        REQUIRE_FALSE(batch.indices.empty());
        REQUIRE(batch.sectors.size() == 1);
        CHECK(batch.sectors.front().indexCount == batch.indices.size());
        CHECK(batch.sectors.front().lineCount == batch.lines.size());
        for (const auto& v : batch.vertices) {
            CHECK(v.x < 100.0f);
            CHECK(v.x >= 76.0f);
            CHECK(glm::length(Vec3(v.nx, v.ny, v.nz)) == doctest::Approx(1.0f));
        }
        for (size_t i = 0; i < batch.indices.size(); i += 3) {
            const auto& a = batch.vertices.at(batch.indices.at(i));
            const auto& b = batch.vertices.at(batch.indices.at(i + 1));
            const auto& c = batch.vertices.at(batch.indices.at(i + 2));
            const auto pos = [](auto v) { return Vec3(v.x, v.y, v.z); };
            CHECK(glm::dot(glm::cross(pos(b) - pos(a), pos(c) - pos(a)), Vec3(a.nx, a.ny, a.nz)) > 0);
        }
    }
    CHECK(found);
}
} // namespace
