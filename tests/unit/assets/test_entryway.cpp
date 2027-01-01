#include "mm6r/assets/entryway.h"
#include "mm6r/assets/surface.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <set>
#include <string>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

TEST_CASE("Room textures: local keys work without an art pack and keep opaque mip levels") {
    std::set<unsigned> samples;
    for (const auto* key : {"#room-floor", "#room-wall", "#room-ceiling", "#room-beam", "#room-stone",
                            "#room-door", "#room-window", "#room-service", "#room-lime", "#room-oak",
                            "#room-vault", "#room-rose", "#room-flags", "#room-court"}) {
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

TEST_CASE("Court: stone fields and centre inlay meet at the world-space strip edges") {
    ArchitectureArt art;
    for (bool painted : {false, true}) {
        if (painted) {
            art.quarry = core::Image(65, 65);
            std::ranges::fill(art.quarry.pixels(), core::Rgba8{255, 0, 255, 255});
            for (u32 y = 0; y < 32; ++y)
                for (u32 x = 33; x < 65; ++x)
                    art.quarry.at(x, y) = {157, 145, 130, 255};
        }
        auto strip = roomTexture("#room-court", art);
        auto side = roomTexture("#room-flags", art);
        REQUIRE(strip.width() == 256);
        REQUIRE(strip.height() == 256);
        REQUIRE(side.width() == 256);
        REQUIRE(side.height() == 256);
        for (u32 level = 0; level < 4; ++level) {
            const auto half = strip.width() / 2;
            for (u32 y = 0; y < strip.height(); ++y)
                for (u32 x = half - (8u >> level); x < half + (8u >> level); ++x)
                    REQUIRE(strip.at(x, y) == side.at(x, y));
            // The heart lies across the U seam at x=0. It still reads red
            // in the third mip level, with the paired blue bands outside.
            const auto v = 128u >> level;
            for (u32 x : {0u, strip.width() - 1}) {
                const auto p = strip.at(x, v);
                CHECK(p.r > p.b + 24);
            }
            const auto blue = strip.at(106u >> level, 0);
            CHECK(blue.b > blue.r + 24);
            strip = core::downsample(strip);
            side = core::downsample(side);
        }
    }
}

TEST_CASE("Room finishes: the same BLV layout carries plaster, long grain and cross-cut ends") {
    CHECK_FALSE(roomFinish("#room-door"));
    CHECK_FALSE(roomFinish("#room-window"));
    CHECK(roomFinish("#room-lime") == roomFinish("#room-wall"));
    CHECK(roomMaps(RoomFinish::Back, {}).colour.empty());
    ArchitectureArt art;
    for (auto* image : {&art.quarry, &art.street, &art.detail}) {
        *image = core::Image(65, 65);
        for (u32 y = 0; y < image->height(); ++y)
            for (u32 x = 0; x < image->width(); ++x)
                image->at(x, y) = {170, static_cast<u8>(120 + (3 * x + y) % 75), 90, 255};
    }
    const auto beam = roomTexture("#room-beam", art);
    for (auto key : {"#room-board", "#room-end"})
        CHECK(roomTexture(key, art).pixels() == beam.pixels());

    const auto tilted = [](core::Rgba8 p) { return p.r != 128 || p.g != 128; };
    const auto dull = [](core::Rgba8 p) { return p.b > 110 && p.a == 1; };
    const auto measure = [&](std::initializer_list<const char*> names) {
        std::size_t bytes = 0;
        for (const auto* name : names) {
            CAPTURE(name);
            const auto finish = roomFinish(std::string("#room-") + name);
            REQUIRE(finish);
            auto maps = roomMaps(*finish, art);
            REQUIRE(maps.colour.width() >= 256);
            REQUIRE(maps.colour.width() == maps.colour.height());
            REQUIRE(maps.material.width() == maps.colour.width());
            REQUIRE(maps.material.height() == maps.colour.height());
            CHECK(std::ranges::all_of(maps.colour.pixels(), [](auto p) { return p.a == 255; }));
            CHECK(std::ranges::any_of(maps.material.pixels(), tilted));
            CHECK(std::ranges::all_of(maps.material.pixels(), dull));
            while (maps.material.width() > 1) {
                bytes += 2 * maps.material.pixels().size() * sizeof(core::Rgba8);
                maps.material = core::downsample(maps.material);
            }
            bytes += 2 * sizeof(core::Rgba8);
            CHECK(maps.material.at(0, 0).a == 1);
        }
        return bytes;
    };
    auto joinery = measure({"service", "wall", "oak", "beam", "board", "end"});
    // The extra classic textures for the shelf sides and ends have separate GPU handles.
    for (u32 side = beam.width(); side; side /= 2)
        joinery += 2 * side * side * sizeof(core::Rgba8);
    CHECK(joinery < 19 * 1024 * 1024);
    // No house has both kinds of floor, but the maps stay for the next visit.
    const auto shell = measure({"floor", "ceiling", "stone", "vault", "flags", "court"});
    CHECK(shell < 21 * 1024 * 1024);
}

TEST_CASE("Room finishes: joints fall on the courses and the pattern closes at the repeat") {
    ArchitectureArt art;
    art.quarry = core::Image(65, 65);
    std::ranges::fill(art.quarry.pixels(), core::Rgba8{166, 159, 148, 255});
    const auto luma = [](core::Rgba8 p) { return p.r + p.g + p.b; };
    // Even stock leaves only the joints, the nails and the wear.
    const auto floor = roomMaps(RoomFinish::Floor, art).colour;
    const u32 board = floor.height() / 8;
    for (u32 course = 0; course < 8; ++course) {
        CAPTURE(course);
        int seam = 0, middle = 0, ends = 0;
        for (u32 x = 0; x < floor.width(); ++x) {
            seam += luma(floor.at(x, course * board));
            middle += luma(floor.at(x, course * board + board / 2));
            ends += luma(floor.at(x, course * board + board / 2)) < luma(floor.at(x, course * board)) + 20;
        }
        CHECK(seam * 10 < middle * 7);
        // A course has one or two ends, each a gap of a few texels.
        CHECK(ends > 0);
        CHECK(ends < 20);
    }
    const auto stone = roomMaps(RoomFinish::Stone, art).colour;
    const u32 row = stone.height() / 8, block = stone.width() / 4;
    for (u32 k = 0; k < 4; ++k) {
        // Half bond: a joint of one course stands over the middle of the next.
        const auto y = 2 * k * row + row / 2;
        CHECK(luma(stone.at(k * block, y)) + 60 < luma(stone.at(k * block + block / 2, y)));
        CHECK(luma(stone.at(k * block + block / 2, y + row)) + 60 < luma(stone.at(k * block, y + row)));
    }
    for (auto finish : {RoomFinish::Ceiling, RoomFinish::Stone, RoomFinish::Vault, RoomFinish::Floor}) {
        const auto maps = roomMaps(finish, art);
        const auto last = maps.colour.width() - 1;
        int across = 0;
        for (u32 y = 0; y <= last; ++y)
            across += std::abs(luma(maps.colour.at(0, y)) - luma(maps.colour.at(last, y)));
        CHECK(across < static_cast<int>(40 * last));
    }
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
