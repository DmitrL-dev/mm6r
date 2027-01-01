#include "mm6r/assets/ground_cover.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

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

TEST_CASE("Ground cover: low turf fills a cell and distant clumps a block in the colours of their cells") {
    using assets::GroundCover;
    CHECK(GroundCover::block({-1, 2047, 0}) == IVec2(-1, 0));
    CHECK(GroundCover::block({2048, -2049, 0}) == IVec2(1, -2));
    GroundCover cover;
    cover.add(ground(), solid({102, 133, 58, 255}));
    auto east = ground();
    for (auto& p : east.vertices) {
        p.x += 512;
        p.z = 0;
    }
    cover.add(east, solid({43, 76, 40, 255}));
    const auto check = [](const assets::ModelPart& part, float west, float side, float tallest) {
        REQUIRE_FALSE(part.indices.empty());
        REQUIRE(part.positions.size() == part.normals.size());
        REQUIRE(part.positions.size() == part.uvs.size());
        REQUIRE(*std::ranges::max_element(part.indices) < part.positions.size());
        for (std::size_t i = 0; i < part.positions.size(); ++i) {
            const auto p = part.positions[i];
            CHECK((p.x > west - 12 && p.x < west + side + 12 && p.y > -524 && p.y < 12));
            CHECK(glm::length(part.normals[i]) == doctest::Approx(1.f));
            // The height over the two slopes of ground(). The cell to the
            // east of it is level.
            const float d = west < 0 ? (p.x + 512 + p.y) / 512 : 0;
            const float h = p.z - (d > 0 ? 64 * d : -128 * d);
            if (part.uvs[i].y == .75f)
                CHECK(h < 0);
            CHECK(h < tallest);
        }
    };
    const auto turf = cover.turf(IVec2(-1)), lawn = cover.lawn(IVec2(-1));
    CHECK(turf.positions == cover.turf(IVec2(-1)).positions);
    CHECK(lawn.positions == cover.lawn(IVec2(-1)).positions);
    CHECK(turf.positions.size() <= 40 * 40 * 7);
    CHECK(lawn.positions.size() <= 72 * 72 * 9);
    CHECK(lawn.indices.size() > 3 * turf.indices.size());
    CHECK(cover.turf(IVec2(4, 4)).indices.empty());
    CHECK(cover.lawn(IVec2(4, 4)).indices.empty());
    for (const auto* ring : {&turf, &lawn}) {
        check(*ring, -512, 512, 15);
        CHECK(ring->positions.size() <= 65536); // drawn with 16 bit indices
        CHECK(std::ranges::all_of(ring->uvs, [](auto uv) { return uv.x >= .125f && uv.x < .5f; }));
        // The longest to stay come first. The last tenth of the way those
        // few still stand alike in every quarter of the cell.
        REQUIRE(ring->reach.size() == ring->positions.size());
        CHECK(std::ranges::is_sorted(ring->reach, std::greater{}));
        const float farthest = ring->reach.front();
        CHECK(farthest == doctest::Approx(ring == &lawn ? 500 : 1000).epsilon(.01));
        CHECK(ring->reach.back() > 100);
        std::array<int, 4> quarters{};
        for (std::size_t i = 0; i < ring->reach.size() && ring->reach[i] > .9f * farthest; ++i)
            ++quarters[(ring->positions[i].x > -256 ? 1u : 0u) + (ring->positions[i].y > -256 ? 2u : 0u)];
        CHECK(std::ranges::min(quarters) * 2 > std::ranges::max(quarters));
    }

    // The two cells lie in neighbouring blocks. Neither takes the other's.
    const auto left = cover.distant(IVec2(-1)), right = cover.distant(IVec2(0, -1));
    check(left, -512, 512, 34);
    check(right, 0, 512, 34);
    CHECK(left.positions == cover.distant(IVec2(-1)).positions);
    CHECK(left.positions.size() <= 10 * 10 * 9);
    CHECK(left.picture.width() == 64);
    // North-east corner of its block, then the north-west one.
    CHECK(std::ranges::all_of(left.uvs, [](auto uv) { return uv.x > 15 / 16.f && uv.x < 1; }));
    CHECK(std::ranges::all_of(right.uvs, [](auto uv) { return uv.x > 12 / 16.f && uv.x < 13 / 16.f; }));
    CHECK(left.picture.at(60, 0).g > right.picture.at(48, 0).g + 20);
    CHECK(left.picture.at(60, 0).g > left.picture.at(60, 1).g);

    GroundCover road;
    road.add(ground(), solid({130, 85, 54, 255}));
    CHECK(road.turf(IVec2(-1)).indices.empty());
    CHECK(road.lawn(IVec2(-1)).indices.empty());
    CHECK(road.distant(IVec2(-1)).indices.empty());
}

TEST_CASE("Ground cover: ripe stems take the place of low leaves on open meadow") {
    auto batch = ground();
    batch.texture = "GrAsTyL";
    for (auto& p : batch.vertices)
        p.z = 0;
    core::Image tile(128, 128);
    std::ranges::fill(tile.pixels(), core::Rgba8{71, 94, 52, 255});
    data::OdmMap map;
    constexpr std::size_t cellIndex = 64 * data::kOdmCells + 63;
    map.tiles.resize(data::kOdmCells * data::kOdmCells);
    map.attributes.resize(map.tiles.size());
    std::vector<data::TileDesc> tiles(1);
    bool originalArt = true;
    bool meadow = false;
    SUBCASE("Full dry grass") {
        meadow = true;
    }
    SUBCASE("Full tropical grass") {
        batch.texture = "troptyl";
        tiles[0].tileSet = 8;
        meadow = true;
    }
    SUBCASE("Road set using the tropical grass picture") {
        batch.texture = "troptyl";
        tiles[0].tileSet = 25;
        tiles[0].attributes = 512;
    }
    SUBCASE("Snow") {
        batch.texture = "snotyl";
    }
    SUBCASE("Paving") {
        batch.texture = "dirttyl";
    }
    SUBCASE("Blocked cell") {
        map.attributes[cellIndex] = 1;
    }
    SUBCASE("Blocked tile") {
        tiles[0].attributes = 1;
    }
    SUBCASE("A model spans the meadow without putting a corner in it") {
        map.models.emplace_back().vertices = {{-640, -640, 0}, {128, 128, 0}};
    }
    SUBCASE("Replacement of the same size and colour") {
        originalArt = false;
    }
    SUBCASE("A wetland with a green replacement") {
        batch.texture = "swmtyl";
    }
    SUBCASE("A road with a green replacement") {
        batch.texture = "drsrEW";
    }
    SUBCASE("Mixed verge by the stable") {
        batch.texture = "grdrtSE";
    }
    SUBCASE("A higher resolution replacement") {
        tile = core::Image(256, 256);
        std::ranges::fill(tile.pixels(), core::Rgba8{71, 94, 52, 255});
    }
    SUBCASE("A puddle between the sample centres") {
        tile.at(1, 1) = {55, 96, 113, 255};
    }
    SUBCASE("A track between the sample centres") {
        tile.at(1, 1) = {111, 91, 68, 255};
    }
    SUBCASE("A cut-out in the ground") {
        tile.at(1, 1).a = 0;
    }
    SUBCASE("A moving surface") {
        batch.animation.emplace_back();
    }
    SUBCASE("An abrupt bank") {
        batch.vertices[2].z = 160;
    }
    tiles[0].texture = batch.texture;
    const assets::MeadowCells open(map, tiles);
    assets::GroundCover cover, low;
    cover.add(batch, tile, originalArt ? &open : nullptr);
    low.add(batch, tile);
    const IVec2 cell(-1, -1);
    const auto patch = cover.patch(cell), original = low.patch(cell);
    REQUIRE_FALSE(original.positions.empty());
    CHECK(patch.indices.size() == original.indices.size());
    CHECK(patch.positions.size() <= original.positions.size());
    if (!meadow) {
        CHECK(patch.positions == original.positions);
        CHECK(patch.uvs == original.uvs);
        CHECK(patch.normals == original.normals);
        CHECK(patch.indices == original.indices);
        CHECK(patch.picture.pixels() == original.picture.pixels());
        return;
    }
    CHECK(patch.positions == cover.patch(cell).positions);
    REQUIRE(patch.positions.size() == patch.normals.size());
    REQUIRE(patch.positions.size() == patch.uvs.size());
    REQUIRE(*std::ranges::max_element(patch.indices) < patch.positions.size());
    // Every visible bend must share an edge. A point join can lose the
    // upper part of a stem to subpixel coverage when it turns edge-on.
    std::vector<int> edges(patch.positions.size());
    REQUIRE(patch.indices.size() % 3 == 0);
    for (std::size_t j = 0; j < patch.indices.size(); j += 3) {
        const auto a = patch.indices[j], b = patch.indices[j + 1], c = patch.indices[j + 2];
        const auto cross =
            glm::cross(patch.positions[b] - patch.positions[a], patch.positions[c] - patch.positions[a]);
        REQUIRE(glm::length(cross) > .001f);
        for (auto [x, y] : {std::pair{a, b}, std::pair{b, c}, std::pair{c, a}})
            if (std::min(x, y) + 1 == std::max(x, y))
                ++edges[std::min(x, y)];
    }
    std::size_t ears = 0, tufts = 0, arcs = 0;
    for (std::size_t i = 0; i < patch.positions.size();) {
        REQUIRE(i + 1 < patch.uvs.size());
        REQUIRE(patch.uvs[i].y == .75f);
        CHECK(patch.positions[i].z < 0);
        if (patch.uvs[i + 1].y == .75f) {
            ++ears;
            REQUIRE(i + 14 < patch.uvs.size());
            for (std::size_t j = 0; j < 15; ++j) {
                const auto p = patch.positions[i + j];
                CHECK((p.x < -10 && p.x > -502 && p.y < -10 && p.y > -502));
                CHECK(p.z < 34.25f);
                if (j < 3)
                    CHECK(p.z < 0);
                if (j >= 6)
                    CHECK(patch.uvs[i + j].y == .25f);
            }
            for (u32 j : {3u, 4u, 6u, 7u, 9u, 11u})
                CHECK(edges[i + j] == 2);
            // The fold has width in both horizontal directions.
            for (u32 j : {3u, 6u}) {
                const auto a = patch.positions[i + j];
                const auto b = patch.positions[i + j + 1];
                const auto c = patch.positions[i + j + 2];
                CHECK(std::abs(glm::cross(b - a, c - a).z) > .15f);
            }
            CHECK(patch.positions[i + 9].z > patch.positions[i + 6].z);
            CHECK(patch.positions[i + 13].z + 1 < patch.positions[i + 6].z);
            CHECK(glm::length(patch.positions[i + 11] - patch.positions[i + 12]) < 1.1f);
            CHECK(glm::length(patch.positions[i + 13] - patch.positions[i + 14]) < .10f);
            i += 15;
            continue;
        }
        ++tufts;
        ++i;
        while (i < patch.uvs.size() && patch.uvs[i].y < .75f) {
            std::size_t pairs = 0;
            float previous = .75f;
            do {
                REQUIRE(i + 1 < patch.uvs.size());
                REQUIRE(patch.uvs[i] == patch.uvs[i + 1]);
                CHECK(patch.uvs[i].y < previous);
                previous = patch.uvs[i].y;
                const float width = glm::length(patch.positions[i] - patch.positions[i + 1]);
                REQUIRE((edges[i] == 1 || edges[i] == 2));
                CHECK(width > .02f);
                CHECK(width < (edges[i] == 1 ? .15f : 3.1f));
                i += 2;
                ++pairs;
            } while (edges[i - 2] == 2);
            REQUIRE((pairs == 2 || pairs == 3));
            arcs += pairs == 3;
        }
    }
    for (std::size_t j = 0; j < patch.uvs.size(); ++j) {
        CHECK(patch.uvs[j].x < .5f);
        CHECK(glm::length(patch.normals[j]) == doctest::Approx(1.f));
    }
    CHECK(ears == 22);
    CHECK(tufts == 224);
    CHECK(arcs == 640);
    CHECK(patch.picture.at(2, 0).r > patch.picture.at(2, 0).g);
    CHECK(patch.picture.at(2, 0).r < 190);
}
} // namespace
