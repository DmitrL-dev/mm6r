#include "mm6r/assets/ground_cover.h"

#include <doctest/doctest.h>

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
