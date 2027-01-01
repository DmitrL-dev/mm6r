#pragma once

#include "mm6r/assets/ground_cover.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/core/image.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"
#include "mm6r/render/indoor_scene.h"
#include "mm6r/render/sprite_billboards.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <cmath>
#include <memory>
#include <string_view>
#include <vector>

namespace mm6r::test {

// Low swells round the origin. Hills close the view before the ground ends.
inline float meadowHeight(Vec2 at) {
    const float swell = 34 * std::sin(at.x * .0017f + .6f) * std::cos(at.y * .0013f) +
                        15 * std::sin(at.x * .0031f - at.y * .0026f);
    const float hills = 330 + 190 * std::sin(at.x * .00083f + 1.9f) * std::cos(at.y * .00071f - .7f);
    return 150 + swell + hills * glm::smoothstep(4200.f, 9600.f, glm::length(at));
}

// An evenly green tile of our own, without the game's picture.
inline core::Image meadowTile() {
    core::Image tile(128, 128);
    u32 seed = 7;
    for (auto& pixel : tile.pixels()) {
        seed = seed * 1664525u + 1013904223u;
        const int shade = static_cast<int>(seed >> 28) - 8;
        pixel = {static_cast<u8>(84 + shade), static_cast<u8>(105 + shade), static_cast<u8>(51 + shade), 255};
    }
    return tile;
}

// Forty by forty outdoor cells as buildOutdoorMesh lays them: the corners
// of each from the north-west round by the east.
inline assets::WorldMesh meadowMesh() {
    assets::WorldMesh mesh;
    auto& ground = mesh.batches.emplace_back();
    ground.texture = "grastyl";
    ground.terrain = true;
    constexpr float d = data::kOdmCellSize;
    constexpr float edge = 20 * d;
    const auto corner = [&](float x, float y, float u, float v) {
        constexpr float step = 64;
        const Vec2 at(x, y), east(step, 0), north(0, step);
        const auto normal =
            glm::normalize(Vec3(meadowHeight(at - east) - meadowHeight(at + east),
                                meadowHeight(at - north) - meadowHeight(at + north), 2 * step));
        ground.vertices.push_back({x, y, meadowHeight(at), u, v, 0, normal.x, normal.y, normal.z});
    };
    for (float y = edge; y > -edge; y -= d) {
        for (float x = -edge; x < edge; x += d) {
            const auto i = static_cast<u32>(ground.vertices.size());
            corner(x, y, 0, 0);
            corner(x + d, y, 1, 0);
            corner(x + d, y - d, 1, 1);
            corner(x, y - d, 0, 1);
            ground.indices.insert(ground.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
            ground.lines.insert(ground.lines.end(), {i, i + 1, i + 1, i + 2, i + 2, i + 3, i + 3, i});
        }
    }
    ground.sectors.push_back(
        {0, 0, static_cast<u32>(ground.indices.size()), 0, static_cast<u32>(ground.lines.size())});
    mesh.boundsMin = {-edge, -edge, 0};
    mesh.boundsMax = {edge, edge, 900};
    return mesh;
}

inline core::Result<std::unique_ptr<render::IndoorScene>> visualMeadow(const assets::WorldMesh& mesh) {
    const render::IndoorScene::TextureLoader load = [](std::string_view, bool) {
        std::vector<core::Image> levels;
        levels.push_back(meadowTile());
        while (levels.back().width() > 1 || levels.back().height() > 1)
            levels.push_back(core::downsample(levels.back()));
        return levels;
    };
    return render::IndoorScene::create(mesh, load);
}

// Mark every cell as plain grass, so that the ripe stems grow as well.
inline void growMeadow(render::SpriteBillboards& cover, const assets::WorldMesh& mesh) {
    data::OdmMap map;
    map.tiles.resize(data::kOdmCells * data::kOdmCells);
    map.attributes.resize(map.tiles.size());
    std::vector<data::TileDesc> tiles(1);
    tiles.front().texture = "grastyl";
    const assets::MeadowCells open(map, tiles);
    cover.addGround(mesh.batches.front(), meadowTile(), &open);
}

} // namespace mm6r::test
