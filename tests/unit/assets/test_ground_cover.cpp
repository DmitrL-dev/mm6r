#include "mm6r/assets/ground_cover.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace {
using namespace mm6r;

assets::MeshBatch ground() {
    assets::MeshBatch batch;
    batch.terrain = true;
    batch.vertices = {{-512, 0, 0}, {0, 0, 64}, {0, -512, 0}, {-512, -512, 128}};
    return batch;
}

core::Image solid(core::Rgba8 colour) {
    core::Image tile(2, 3);
    std::ranges::fill(tile.pixels(), colour);
    return tile;
}

TEST_CASE("Ground cover: both terrain triangles, negative coordinates and repeatable placement") {
    assets::GroundCover cover;
    cover.add(ground(), solid({70, 130, 53, 255}));
    const auto centre = assets::GroundCover::cell({-0.1f, -512, 100});
    CHECK(centre == IVec2(-1, -1));
    const auto patch = cover.patch(centre);
    REQUIRE_FALSE(patch.indices.empty());
    CHECK(std::ranges::any_of(patch.uvs, [](auto p) { return p.y > 0.30f && p.y < 0.70f; }));
    CHECK(cover.patch(IVec2(0, 0)).indices.empty());
    auto adjacent = ground();
    for (auto& p : adjacent.vertices)
        p.x += 512;
    cover.add(adjacent, solid({70, 130, 53, 255}));
    const auto east = cover.patch(IVec2(0, -1));
    REQUIRE_FALSE(east.positions.empty());
    CHECK(std::ranges::all_of(east.positions, [](auto p) { return p.x >= -8 && p.x <= 520; }));
    CHECK(patch.positions == cover.patch(centre).positions);
    CHECK(patch.positions.size() == patch.normals.size());
    CHECK(patch.positions.size() == patch.uvs.size());
    CHECK(*std::ranges::max_element(patch.indices) < patch.positions.size());
    int north = 0, south = 0;
    for (const auto p : patch.positions) {
        const float d = (p.x + 512 + p.y) / 512;
        const float h = p.z - (d > 0 ? 64 * d : -128 * d);
        REQUIRE(h >= -5);
        REQUIRE(h < 38);
        if (h < 0) {
            ++(d > 0 ? north : south);
        }
    }
    CHECK(north > 0);
    CHECK(south > 0);
}

TEST_CASE("Ground cover: small rounded stones meet the road on the flat and both slopes") {
    for (bool flat : {true, false}) {
        auto batch = ground();
        if (flat)
            for (auto& p : batch.vertices)
                p.z = 0;
        assets::GroundCover cover;
        cover.add(batch, solid({130, 85, 54, 255}));
        const auto patch = cover.patch(IVec2(-1));
        REQUIRE_FALSE(patch.indices.empty());
        CHECK(patch.indices.size() < 115 * 3); // previous 23 five-sided cones in this cell
        REQUIRE(*std::ranges::max_element(patch.indices) < patch.positions.size());
        CHECK(patch.positions == cover.patch(IVec2(-1)).positions);
        const auto aboveRoad = [flat](Vec3 p) {
            const float d = (p.x + 512 + p.y) / 512;
            return p.z - (flat ? 0.0f : d > 0 ? 64 * d : -128 * d);
        };
        constexpr std::size_t vertices = 1 + 2 * 7;
        REQUIRE(patch.positions.size() % vertices == 0);
        int north = 0, south = 0;
        for (std::size_t i = 0; i < patch.positions.size(); i += vertices) {
            const auto centre = patch.positions[i];
            ++(centre.x + 512 + centre.y > 0 ? north : south);
            const float height = aboveRoad(centre);
            REQUIRE(height > 0);
            CHECK(height < 1.1f);
            for (std::size_t j = i + 1; j < i + vertices; j += 2) {
                const auto rim = patch.positions[j + 1];
                CHECK(aboveRoad(rim) < 0);
                CHECK(aboveRoad(patch.positions[j]) > 0.6f * height);
                CHECK(std::hypot(rim.x - centre.x, rim.y - centre.y) < 3.6f);
            }
        }
        CHECK(north > 0);
        CHECK(south > 0);
        const auto dust = patch.picture.at(2, 1);
        CHECK(std::abs(dust.r - 130) < 10);
        CHECK(std::abs(dust.g - 85) < 10);
        CHECK(std::abs(dust.b - 54) < 10);
        CHECK(patch.picture.at(2, 0).r < patch.picture.at(3, 0).r);
    }
}

TEST_CASE("Ground cover: grass follows the meadow colour and roots stay put across a change of slope") {
    assets::GroundCover meadow, marsh;
    meadow.add(ground(), solid({102, 133, 58, 255}));
    marsh.add(ground(), solid({43, 76, 40, 255}));
    const auto a = meadow.patch(IVec2(-1)), b = marsh.patch(IVec2(-1));
    REQUIRE_FALSE(a.positions.empty());
    CHECK(a.positions == b.positions);
    CHECK(a.positions.size() <= 224 * 7 * 5);
    CHECK(a.indices.size() <= 224 * 7 * 9);
    CHECK(a.picture.at(0, 0).g > b.picture.at(0, 0).g + 20);
    CHECK(a.picture.at(1, 1).r > b.picture.at(1, 1).r);
    CHECK(a.picture.at(0, 0).g > a.picture.at(0, 1).g);
    int roots = 0, blades = 0, broad = 0;
    for (std::size_t i = 0; i < a.positions.size(); ++i) {
        const auto p = a.positions[i];
        const auto uv = a.uvs[i];
        const float d = (p.x + 512 + p.y) / 512;
        const float h = p.z - (d > 0 ? 64 * d : -128 * d);
        CHECK(uv.x >= .125f);
        CHECK(uv.x <= .375f);
        CHECK(glm::length(a.normals[i]) == doctest::Approx(1.f));
        if (uv.y == .75f) {
            ++roots;
            CHECK(h < 0);
            CHECK(h > -2.1f);
        }
        blades += uv.y == .25f && h > 15;
        broad += uv.y == .39f && h < 12;
    }
    CHECK(roots > 0);
    CHECK(blades > 0);
    CHECK(broad > 0);
}

TEST_CASE("Ground cover: the verge thins towards paving without growing on a green fleck in stone") {
    auto flat = ground();
    for (auto& p : flat.vertices)
        p.z = 0;
    core::Image tile(16, 16);
    std::ranges::fill(tile.pixels(), core::Rgba8{91, 92, 80, 255});
    tile.at(13, 7) = {75, 103, 62, 255};
    assets::GroundCover rock;
    rock.add(flat, tile);
    CHECK(rock.patch(IVec2(-1)).positions.empty());
    for (u32 y = 0; y < 16; ++y)
        for (u32 x = 0; x < 8; ++x)
            tile.at(x, y) = {75, 103, 62, 255};
    assets::GroundCover verge;
    verge.add(flat, tile);
    const auto patch = verge.patch(IVec2(-1));
    float tallest = 0, edge = 0;
    for (const auto p : patch.positions) {
        CHECK(p.x <= -256.f);
        tallest = std::max(tallest, p.z);
        if (p.x > -274.f)
            edge = std::max(edge, p.z);
    }
    CHECK(edge > 0);
    CHECK(edge < .80f * tallest);

    // Each sample centre looks green, yet the rest of its footprint is road.
    core::Image road(32, 32);
    std::ranges::fill(road.pixels(), core::Rgba8{130, 85, 54, 255});
    for (u32 y = 1; y < 32; y += 2)
        for (u32 x = 1; x < 32; x += 2)
            road.at(x, y) = {75, 103, 62, 255};
    assets::GroundCover crossing;
    crossing.add(flat, road);
    CHECK(crossing.patch(IVec2(-1)).positions.empty());
}

TEST_CASE("Ground cover: stones on dirt and no detail on water, shores, walls or steep faces") {
    const auto count = [](const assets::MeshBatch& batch, const core::Image& tile) {
        assets::GroundCover cover;
        cover.add(batch, tile);
        return cover.patch(IVec2(-1)).indices.size();
    };
    const auto dirt = solid({130, 85, 54, 255});
    auto batch = ground();
    CHECK(count(batch, dirt) > 0);
    CHECK(count(batch, {}) == 0);
    CHECK(count(batch, solid({130, 85, 54, 0})) == 0);
    batch.water = true;
    CHECK(count(batch, dirt) == 0);
    batch.water = false;
    batch.colorKey = true;
    CHECK(count(batch, dirt) == 0);
    batch.colorKey = false;
    batch.terrain = false;
    CHECK(count(batch, dirt) == 0);
    batch.terrain = true;
    batch.vertices[1].z = 512;
    CHECK(count(batch, dirt) == 0);
}
} // namespace
