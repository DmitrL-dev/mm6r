#pragma once

#include "mm6r/assets/furnishings.h"
#include "mm6r/assets/indoor_lighting.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/assets/made_images.h"
#include "mm6r/assets/surface.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/game/building.h"
#include "mm6r/render/fire_effects.h"
#include "mm6r/render/indoor_scene.h"
#include "mm6r/render/room_light.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::test {

// The pictures of the rooms, as AssetCatalog::worldTexture makes them, kept
// for all the rooms of a run.
struct RoomPictures {
    assets::ArchitectureArt art;
    std::map<std::string, std::vector<core::Image>, std::less<>> made;

    const std::vector<core::Image>& levels(std::string_view name) {
        if (const auto known = made.find(name); known != made.end())
            return known->second;
        auto& kept = made[std::string(name)];
        const bool atlas = name == assets::kFurnishingsTexture;
        auto first = atlas ? assets::furnishingsAtlas(art) : assets::roomTexture(name, art);
        if (first.empty())
            return kept;
        kept.push_back(std::move(first));
        while (kept.back().width() > 1 || kept.back().height() > 1)
            kept.push_back(core::downsample(kept.back()));
        return kept;
    }
};

// A house to walk into: the shell the game builds behind a door, furnished for
// its trade, and all that lights it. Nobody is at home.
struct VisualRoom {
    render::RoomShell shell;
    std::vector<assets::PointLight> lamps; // the map's own, one to a bay
    std::vector<render::Fire> fires;
    std::unique_ptr<render::IndoorScene> scene;
    std::size_t furniture = 0; // triangles
};

inline core::Result<VisualRoom> visualRoom(RoomPictures& pictures, const assets::FurnishingRoom& decor) {
    if (pictures.art.quarry.empty()) {
        const auto images = std::filesystem::path(MM6R_UI_DIR) / "images";
        auto detail = assets::readPngFile(images / "architecture.png");
        auto street = assets::readPngFile(images / "street.png");
        auto quarry = assets::readPngFile(images / "quarry.png");
        if (!detail || !street || !quarry)
            return core::makeError("Cannot load the room atlases", images.generic_string());
        pictures.art.detail = std::move(*detail);
        pictures.art.street = std::move(*street);
        pictures.art.quarry = std::move(*quarry);
    }
    game::BuildingDoor door;
    door.size = decor.size;
    door.seed = decor.seed;
    const auto plan = game::buildingRoom(door, decor.host, static_cast<game::RoomStyle>(decor.style));
    const auto& map = plan.map.geometry;
    const auto sizes = [&](std::string_view name) -> std::optional<IVec2> {
        const auto& levels = pictures.levels(name);
        if (levels.empty())
            return std::nullopt;
        return IVec2(static_cast<int>(levels[0].width()), static_cast<int>(levels[0].height()));
    };
    auto mesh = assets::buildIndoorMesh(map, &plan.map.state, sizes);
    if (assets::addFurnishings(mesh, decor).empty())
        return core::makeError("The room has no furniture");

    VisualRoom room;
    room.shell = render::roomShell(map, decor.size);
    room.lamps = assets::indoorLights(map);
    room.fires = render::roomFires(decor);
    room.furniture = mesh.batches.back().indices.size() / 3;
    const render::IndoorScene::TextureLoader load = [&](std::string_view name, bool) {
        return pictures.levels(name);
    };
    auto scene = render::IndoorScene::create(mesh, load, pictures.art);
    if (!scene)
        return scene.error();
    if (scene.value()->batchCount() != mesh.batches.size())
        return core::makeError("A batch of the room failed to upload");
    room.scene = std::move(scene).value();
    return room;
}

} // namespace mm6r::test
