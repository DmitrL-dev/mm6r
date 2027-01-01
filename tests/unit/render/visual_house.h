#pragma once

#include "mm6r/assets/made_images.h"
#include "mm6r/assets/surface.h"
#include "mm6r/core/image.h"
#include "mm6r/data/odm.h"
#include "mm6r/render/indoor_scene.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "visual_street.h"

namespace mm6r::test {

// A corner of a small town of our own: a timber cottage under a hip roof of
// slate and a hall with a gabled one of clay tiles, in the proportions of the
// outdoor models. Both
// stand at the height kHouseGround. West of the cottage's middle the ground
// slopes down by 32 units.
inline constexpr float kHouseGround = 160;

inline assets::WorldMesh houseMesh(std::span<const u8> heights) {
    assets::WorldMesh mesh;
    const Vec3 up(0, 0, 1);
    // One batch for each texture, as the mesh builder makes them. The
    // texture starts at `origin`. `across` and `down` give its two axes.
    const auto face = [&](std::string_view texture, std::span<const Vec3> corners, Vec3 normal, Vec3 origin,
                          Vec3 across, Vec3 down, bool clickable = false) {
        const auto same = [&](const assets::MeshBatch& b) { return b.texture == texture; };
        auto batch = std::ranges::find_if(mesh.batches, same);
        if (batch == mesh.batches.end()) {
            mesh.batches.emplace_back().texture = texture;
            batch = mesh.batches.end() - 1;
        }
        const auto first = static_cast<u32>(batch->vertices.size());
        const auto count = static_cast<u32>(corners.size());
        if (clickable)
            batch->clickableFaces.push_back(first);
        std::vector<assets::WorldVertex> points;
        for (const Vec3 p : corners) {
            const float u = glm::dot(p - origin, across), v = glm::dot(p - origin, down);
            points.push_back({p.x, p.y, p.z, u, v, 0, normal.x, normal.y, normal.z});
        }
        for (u32 i = 0; i < count; ++i) {
            auto point = points[i];
            assets::keepTextureRange(point, points);
            batch->vertices.push_back(point);
            batch->lines.insert(batch->lines.end(), {first + i, first + (i + 1) % count});
            if (i >= 2)
                batch->indices.insert(batch->indices.end(), {first, first + i - 1, first + i});
        }
    };
    // A bay of a wall, 256 high. `foot` is its lower corner on the left.
    const auto bay = [&](std::string_view texture, Vec3 foot, Vec3 out, float width = 128) {
        const Vec3 right = glm::cross(up, out), top = foot + up * 256.f;
        const std::array corners{foot, foot + right * width, top + right * width, top};
        // The stone comes in square tiles, two to the height of the wall.
        const float tile = texture == "stone" ? 128.f : 256.f;
        face(texture, corners, out, top, right / 128.f, up / -tile, texture == "door");
    };

    // The cottage: four walls of four bays round the origin.
    constexpr std::array<std::array<std::string_view, 4>, 4> walls{{
        {"oak", "door", "glass", "oak"},
        {"oak", "glass", "oak", "oak"},
        {"oak", "oak", "glass", "oak"},
        {"oak", "glass", "oak", "oak"},
    }};
    const Vec3 middle(0, 0, kHouseGround);
    Vec3 out(1, 0, 0);
    for (const auto& wall : walls) {
        const Vec3 right = glm::cross(up, out), eave = middle + out * 256.f + up * 256.f;
        const Vec3 apex = middle + up * 384.f;
        const std::array slope{eave + right * 256.f, apex, eave - right * 256.f, eave - right * 128.f,
                               eave + right * 128.f};
        const Vec3 normal = glm::normalize(up + .5f * out);
        face("slate", slope, normal, apex, right / 128.f, glm::normalize(out - .5f * up) / 128.f);
        for (std::size_t i = 0; i < wall.size(); ++i)
            bay(wall[i], middle + out * 256.f + right * (128.f * static_cast<float>(i) - 256), out);
        out = right;
    }

    // The hall to the north-east, its door and long side facing south.
    constexpr float west = 302, south = 700, length = 896, depth = 448, rise = 168;
    const Vec3 corner(west, south, kHouseGround), east(1, 0, 0), north(0, 1, 0);
    constexpr std::array<std::string_view, 7> front{"lime", "glass", "lime", "door", "lime", "glass", "lime"};
    for (std::size_t i = 0; i < front.size(); ++i) {
        const float along = 128.f * static_cast<float>(i);
        bay(front[i], corner + east * along, -north);
        bay("lime", corner + north * depth + east * (along + 128), north);
    }
    bay("stone", corner + north * depth, -east, depth);
    bay("stone", corner + east * length, east, depth);
    const Vec3 eave = corner + up * 256.f, ridge = eave + north * (depth / 2) + up * rise;
    for (const float side : {-1.f, 1.f}) {
        const Vec3 low = side < 0 ? eave : eave + north * depth, run = north * (side * depth / 2);
        const std::array slope{low, low + east * length, ridge + east * length, ridge};
        const Vec3 down = glm::normalize(run - up * rise);
        face("tiles", slope, glm::normalize(run * rise + up * (depth * depth / 4)), ridge, east / 128.f,
             down / 128.f);
        const Vec3 end = side < 0 ? Vec3(0) : east * length;
        const std::array gable{eave + end, eave + end + north * depth, ridge + end};
        face("stone", gable, east * side, ridge + end, north / 128.f, up / -128.f);
    }

    auto& ground = mesh.batches.emplace_back();
    ground.texture = "square";
    ground.terrain = true;
    constexpr int cells = 6, half = data::kOdmCells / 2;
    constexpr float d = data::kOdmCellSize;
    const auto soil = [&](int col, int row) {
        return static_cast<float>(heights[static_cast<std::size_t>((half - row) * 2 * half + half + col)]) *
               data::kOdmHeightScale;
    };
    for (int row = cells; row > -cells; --row) {
        for (int col = -cells; col < cells; ++col) {
            const float x = d * static_cast<float>(col), y = d * static_cast<float>(row);
            const Vec3 normal = glm::normalize(Vec3(soil(col, row) - soil(col + 1, row), 0, d));
            const auto i = static_cast<u32>(ground.vertices.size());
            const auto add = [&](int right, int below) {
                const auto u = static_cast<float>(right), v = static_cast<float>(below);
                ground.vertices.push_back({x + d * u, y - d * v, soil(col + right, row - below), u, v, 0,
                                           normal.x, normal.y, normal.z});
            };
            add(0, 0);
            add(1, 0);
            add(1, 1);
            add(0, 1);
            ground.indices.insert(ground.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
            ground.lines.insert(ground.lines.end(), {i, i + 1, i + 1, i + 2, i + 2, i + 3, i + 3, i});
        }
    }
    mesh.boundsMin = {-cells * d, -cells * d, 0};
    mesh.boundsMax = {cells * d, cells * d, 900};
    for (auto& batch : mesh.batches)
        batch.sectors.push_back(
            {0, 0, static_cast<u32>(batch.indices.size()), 0, static_cast<u32>(batch.lines.size())});
    return mesh;
}

// What the trim of the two buildings weighs, for the log of a build, and
// their windows, which light the street at night.
struct HouseCost {
    std::size_t triangles = 0, bytes = 0;
    std::vector<assets::WindowOpening> windows;
};

inline core::Result<std::unique_ptr<render::IndoorScene>> visualHouse(HouseCost& cost) {
    const auto images = std::filesystem::path(MM6R_UI_DIR) / "images";
    auto detail = assets::readPngFile(images / "architecture.png");
    auto street = assets::readPngFile(images / "street.png");
    auto quarry = assets::readPngFile(images / "quarry.png");
    if (!detail || !street || !quarry)
        return core::makeError("Cannot load the house atlases", images.generic_string());
    using assets::StreetFinish;
    assets::ArchitectureArt art{std::move(*detail), std::move(*street), {}, std::move(*quarry)};
    art.finishes = {{"door", StreetFinish::Door},
                    {"glass", StreetFinish::Window},
                    {"oak", StreetFinish::Timber},
                    {"square", StreetFinish::Paving}};
    art.finishes.emplace("lime", StreetFinish::Plaster);
    art.finishes.emplace("slate", StreetFinish::Slate);
    art.finishes.emplace("stone", StreetFinish::Limestone);
    art.finishes.emplace("tiles", StreetFinish::Roof);

    std::vector<u8> heights(data::kOdmCells * data::kOdmCells, 5);
    for (std::size_t i = 0; i < heights.size(); ++i)
        if (i % data::kOdmCells < data::kOdmCells / 2)
            heights[i] = 4;
    auto mesh = houseMesh(heights);
    // The cottage may have flowers beside its door.
    const std::array garden{Vec3(256, -64, kHouseGround + 128)};
    const auto glass = [](std::string_view name) { return name == "glass"; };
    const auto timber = [](std::string_view name) { return name == "oak"; };
    const auto drawn = drawnFinish(art);
    std::vector<std::array<Vec3, 3>> solids, shelters;
    cost.triangles =
        assets::addArchitecture(mesh, {}, glass, &solids, &shelters, {timber, {}, heights, garden, drawn});
    if (!cost.triangles || mesh.chimneys.size() != 1 || solids.empty() || shelters.empty())
        return core::makeError("The houses miss their trim, a chimney or the porch");
    cost.windows = mesh.windows;
    if (cost.windows.size() != 6)
        return core::makeError("The houses did not record each of their windows");
    const auto& trim = mesh.batches.back();
    cost.bytes = trim.vertices.size() * sizeof(assets::WorldVertex) +
                 (trim.indices.size() + trim.lines.size()) * sizeof(u32);

    const render::IndoorScene::TextureLoader load = [&](std::string_view name, bool) {
        std::string_view key = "#room-stone";
        if (name == "glass")
            key = "#room-window";
        else if (name == "door")
            key = "#room-door";
        else if (name == "oak" || name == "lime")
            key = "#room-wall";
        const u32 height = name == "stone" || name == "slate" || name == "tiles" ? 128 : 256;
        std::vector<core::Image> levels;
        levels.push_back(name == "square" ? earthTile()
                                          : core::shrunk(assets::roomTexture(key, art), 128, height));
        while (levels.back().width() > 1 || levels.back().height() > 1)
            levels.push_back(core::downsample(levels.back()));
        return levels;
    };
    auto scene = render::IndoorScene::create(mesh, load, art);
    if (scene && scene.value()->batchCount() != mesh.batches.size())
        return core::makeError("A batch of the houses failed to upload");
    if (scene && !scene.value()->paved({768, -256}))
        return core::makeError("The houses did not get their paving");
    return scene;
}

} // namespace mm6r::test
