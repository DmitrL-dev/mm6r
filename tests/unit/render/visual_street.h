#pragma once

#include "mm6r/assets/made_images.h"
#include "mm6r/assets/surface.h"
#include "mm6r/core/image.h"
#include "mm6r/data/odm.h"
#include "mm6r/render/indoor_scene.h"

#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::test {

// Trodden earth of our own. It stands for the ground tile whose tone the
// gravel round the setts takes up.
inline core::Image earthTile() {
    core::Image tile(128, 128);
    u32 seed = 11;
    for (auto& pixel : tile.pixels()) {
        seed = seed * 1664525u + 1013904223u;
        const int shade = static_cast<int>(seed >> 28) - 8;
        pixel = {static_cast<u8>(112 + shade), static_cast<u8>(77 + shade), static_cast<u8>(58 + shade), 255};
    }
    return tile;
}

// The lookup by which the trim learns what each face is drawn with. Our own
// pictures always take their finish.
inline auto drawnFinish(const assets::ArchitectureArt& art) {
    return [&art](std::string_view name) -> std::optional<assets::StreetFinish> {
        const auto found = art.finishes.find(std::string(name));
        return found == art.finishes.end() ? std::nullopt : std::optional(found->second);
    };
}

// A detached row of bays and flat outdoor cells. Leave the +Y end open
// to the sky. The camera looks along -X past the actor at the origin.
inline core::Result<std::unique_ptr<render::IndoorScene>> visualStreet() {
    const auto images = std::filesystem::path(MM6R_UI_DIR) / "images";
    auto detail = assets::readPngFile(images / "architecture.png");
    auto street = assets::readPngFile(images / "street.png");
    auto quarry = assets::readPngFile(images / "quarry.png");
    if (!detail || !street || !quarry)
        return core::makeError("Cannot load the street atlases", images.generic_string());
    using assets::StreetFinish;
    assets::ArchitectureArt art{std::move(*detail), std::move(*street), {}, std::move(*quarry)};
    art.finishes = {{"door", StreetFinish::Door},
                    {"glass", StreetFinish::Window},
                    {"oak", StreetFinish::Timber},
                    {"square", StreetFinish::Paving}};

    assets::WorldMesh mesh;
    const auto quad = [](assets::MeshBatch& batch, std::initializer_list<assets::WorldVertex> corners) {
        const auto i = static_cast<u32>(batch.vertices.size());
        for (auto p : corners) {
            if (!batch.terrain)
                assets::keepTextureRange(p, corners);
            batch.vertices.push_back(p);
        }
        batch.indices.insert(batch.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
        batch.lines.insert(batch.lines.end(), {i, i + 1, i + 1, i + 2, i + 2, i + 3, i + 3, i});
    };
    const auto bays = [&](std::string_view key, std::initializer_list<float> starts) {
        auto& batch = mesh.batches.emplace_back();
        batch.texture = key;
        for (const float y : starts) {
            if (key == "door")
                batch.clickableFaces.push_back(static_cast<u32>(batch.vertices.size()));
            quad(batch, {{-160, y, 0, 0, 1, 0, 1},
                         {-160, y + 128, 0, 1, 1, 0, 1},
                         {-160, y + 128, 256, 1, 0, 0, 1},
                         {-160, y, 256, 0, 0, 0, 1}});
        }
    };
    // Two entrances one outdoor cell apart let partitionPaving identify
    // the square. Keep the near window beside the actor's silhouette.
    bays("door", {-832, -320});
    bays("glass", {-576, -192});
    bays("oak", {-704, -448, -64});

    auto& ground = mesh.batches.emplace_back();
    ground.texture = "square";
    ground.terrain = true;
    constexpr float d = data::kOdmCellSize;
    mesh.boundsMin = {-3 * d, -3 * d, 0};
    mesh.boundsMax = {2 * d, 3 * d, 256};
    for (float x = mesh.boundsMin.x; x < mesh.boundsMax.x; x += d)
        for (float y = mesh.boundsMax.y; y > mesh.boundsMin.y; y -= d)
            quad(ground, {{x, y, 0, 0, 0, 0, 0, 0, 1},
                          {x + d, y, 0, 1, 0, 0, 0, 0, 1},
                          {x + d, y - d, 0, 1, 1, 0, 0, 0, 1},
                          {x, y - d, 0, 0, 1, 0, 0, 0, 1}});
    for (auto& batch : mesh.batches)
        batch.sectors.push_back(
            {0, 0, static_cast<u32>(batch.indices.size()), 0, static_cast<u32>(batch.lines.size())});
    const auto glass = [](std::string_view name) { return name == "glass"; };
    const auto timber = [](std::string_view name) { return name == "oak"; };
    if (!assets::addArchitecture(mesh, {}, glass, nullptr, nullptr,
                                 {.matches = timber, .drawn = drawnFinish(art)}))
        return core::makeError("No exterior trim generated for the street");

    // Supply opaque base swatches at the size of the bays. The normal
    // Modern upload builds the street maps from the atlases and finish keys.
    const render::IndoorScene::TextureLoader load = [&](std::string_view name, bool) {
        std::string_view key = "#room-stone";
        if (name == "glass")
            key = "#room-window";
        else if (name == "door")
            key = "#room-door";
        else if (name == "oak")
            key = "#room-wall";
        std::vector<core::Image> levels;
        levels.push_back(name == "square" ? earthTile()
                                          : core::shrunk(assets::roomTexture(key, art), 128, 256));
        while (levels.back().width() > 1 || levels.back().height() > 1)
            levels.push_back(core::downsample(levels.back()));
        return levels;
    };
    auto scene = render::IndoorScene::create(mesh, load, art);
    if (scene && scene.value()->batchCount() != mesh.batches.size())
        return core::makeError("A street batch failed to upload");
    if (scene && !scene.value()->paved({0, 0}))
        return core::makeError("The street did not get its paving at the actor's feet");
    return scene;
}

} // namespace mm6r::test
