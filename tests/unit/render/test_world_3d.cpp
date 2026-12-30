#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/surface.h"
#include "mm6r/game/building.h"
#include "mm6r/game/map_source.h"
#include "mm6r/render/map_view.h"
#include "mm6r/render/renderer.h"
#include "mm6r/rules/street.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include "support/data_path.h"

TEST_CASE("World 3D: rendering and picking across the map catalogue" *
          doctest::skip(!mm6r::test::hasData() || mm6r::test::environment("MM6R_TEST_WORLD_3D") != "1")) {
    using namespace mm6r;
    auto platform = platform::Platform::create();
    REQUIRE(platform.ok());
    auto window = platform::Window::create({.title = "mm6r", .size = {320, 180}, .hidden = true});
    REQUIRE(window.ok());
    auto renderer = render::Renderer::create(*window.value());
    REQUIRE(renderer.ok());
    const auto size = window.value()->pixelSize();
    auto catalog = assets::AssetCatalog::open(*test::dataPath());
    auto maps = game::LodMapSource::open(*test::dataPath());
    REQUIRE(catalog.ok());
    REQUIRE(maps.ok());
    const auto street = rules::loadStreetRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(street.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images", street.value().sexOfKind);
    REQUIRE(!catalog.value().residents().faces.empty());
    REQUIRE(!catalog.value().residents().fabrics.empty());
    const auto& architecture = catalog.value().architecture();
    REQUIRE(!architecture.detail.empty());
    REQUIRE(!architecture.street.empty());
    REQUIRE(!architecture.quarry.empty());
    const auto entry = catalog.value().worldTexture("#room-door");
    REQUIRE(entry.size == IVec2(256));
    REQUIRE(entry.levels.size() == 9);
    {
        const game::BuildingDoor door{.size = {704, 800}, .seed = 415};
        const auto room = game::buildingRoom(door, true);
        assets::FurnishingRoom interior{door.size, door.seed, "Tavern", "coat", "warm", true};
        interior.specimen = "last_post.washer";
        auto made = render::MapView::createIndoor(catalog.value(), room.map, interior);
        REQUIRE(made.ok());
        auto& view = *made.value();
        const auto& batches = view.mesh().batches;
        for (const auto name : {std::string_view{"#room-door"}, std::string_view{"#room-service"},
                                std::string_view{"#room-floor"}, assets::kFurnishingsTexture}) {
            CAPTURE(name);
            REQUIRE(std::ranges::find(batches, name, &assets::MeshBatch::texture) != batches.end());
        }
        render::Camera camera;
        camera.yaw = room.yaw;
        camera.position = room.spawn + Vec3(0, 0, 150);
        const auto vertices = data::startingVertexPositions(room.map.geometry, &room.map.state);
        renderer.value()->beginFrame(0x000000ff);
        view.update(camera, 16.0f / 9.0f, 12, vertices, {});
        view.draw(camera, window.value()->pixelSize(), 1.0, 12, {});
        render::Renderer::endFrame();
        CHECK(view.cameraSector() == 1);
        CHECK(view.drawnTriangles() == view.triangleCount());
        CHECK(view.roofs().empty());
        const auto before = view.triangleCount();
        const auto count = batches.size();
        const auto lights = view.lightCount();
        const auto coat = [&] {
            const auto item =
                std::ranges::find(batches, assets::kFurnishingsTexture, &assets::MeshBatch::texture);
            REQUIRE(item != batches.end());
            double signature = 0;
            for (const auto& point : item->vertices)
                signature += point.x * point.x + point.y * point.y + point.z * point.z;
            return signature;
        };
        const auto original = coat();
        for (const std::string phase : {"coat", ""}) {
            interior.phase = phase;
            renderer.value()->beginFrame(0x000000ff);
            REQUIRE(view.refreshClue(interior));
            view.update(camera, 16.0f / 9.0f, 12, vertices, {});
            view.draw(camera, window.value()->pixelSize(), 2.0, 12, {});
            render::Renderer::endFrame();
            CHECK(batches.size() == count);
            CHECK(view.lightCount() == lights);
            CHECK(view.drawnTriangles() == view.triangleCount());
            CHECK((coat() == original) == phase.empty());
        }
        CHECK(view.triangleCount() == before);
    }
    std::ifstream fires(MM6R_UI_DIR "/fires.json", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(fires)), std::istreambuf_iterator<char>());
    auto kinds = assets::parseFireKinds(text, "fires.json");
    REQUIRE(kinds.ok());
    catalog.value().setFireKinds(std::move(kinds).value());
    // Use the archive itself so maps without a MapStats row are exercised too.
    std::set<std::string> files;
    for (const auto& file : maps.value().mapFiles()) {
        if (file.ends_with(".blv") || file.ends_with(".odm")) {
            files.insert(file);
        }
    }
    struct Totals {
        std::size_t volumes = 0;
        std::size_t actors = 0;
        std::size_t trim = 0;
        std::size_t roofs = 0;
    };
    Totals inside, outside;
    for (const auto& file : files) {
        CAPTURE(file);
        const auto stem = file.substr(0, file.find_last_of('.'));
        std::unique_ptr<render::MapView> view;
        if (file.ends_with(".odm")) {
            auto map = maps.value().outdoor(stem);
            REQUIRE(map.ok());
            auto made = render::MapView::createOutdoor(catalog.value(), map.value());
            REQUIRE(made.ok());
            view = std::move(made).value();
        } else {
            REQUIRE(file.ends_with(".blv"));
            auto map = maps.value().indoor(stem);
            REQUIRE(map.ok());
            auto made = render::MapView::createIndoor(catalog.value(), map.value());
            REQUIRE(made.ok());
            view = std::move(made).value();
        }
        std::size_t base = 0, trim = 0, expectedMaterials = 0;
        for (const auto& batch : view->mesh().batches) {
            (batch.texture == assets::kTrimTexture ? trim : base) += batch.indices.size() / 3;
            if (!batch.indices.empty() && !batch.water) {
                expectedMaterials += batch.animation.empty() ? 1 : batch.animation.size();
                if (!batch.colorKey && batch.animation.empty() && !batch.texture.starts_with('#')) {
                    auto key = batch.texture;
                    std::ranges::transform(
                        key, key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    const auto it = architecture.finishes.find(key);
                    std::vector<u32> partition;
                    if (it != architecture.finishes.end() && it->second == assets::StreetFinish::Paving &&
                        assets::partitionPaving(view->mesh(), batch, partition) > 0) {
                        ++expectedMaterials;
                    } else if (it != architecture.finishes.end() &&
                               it->second == assets::StreetFinish::Eaves) {
                        u32 footings = 0;
                        expectedMaterials +=
                            assets::partitionRoof(view->mesh(), batch, partition, &footings) > 0;
                        expectedMaterials += footings > 0;
                    }
                }
            }
        }
        const auto materials = view->materialCount();
        CHECK(materials == expectedMaterials);
        render::Camera camera;
        const auto sprites = view->sprites();
        if (!sprites.empty()) {
            const auto actor = std::ranges::find(sprites, assets::SpritePlacement::Kind::Monster,
                                                 &assets::SpritePlacement::kind);
            const auto prop = std::ranges::find_if(sprites, [&](const auto& sprite) {
                const auto group = catalog.value().frames().group(sprite.firstFrame);
                return !group.empty() && !group.front().luminous() && sprite.lightRadius == 0;
            });
            const auto& target = actor != sprites.end()  ? *actor
                                 : prop != sprites.end() ? *prop
                                                         : sprites.front();
            camera.position = target.position + Vec3(-250, 0, 110);
        }
        render::MapViewOptions options;
        options.culling = false;
        options.daylight.on = view->outdoor();
        std::size_t drawn = 0, boards = 0, volumes = 0, actors = 0;
        for (int pass = 0; pass < 3; ++pass) {
            CAPTURE(pass);
            options.models3D = pass == 1;
            options.modernGraphics = pass == 1;
            renderer.value()->beginFrame(0x000000ff);
            view->update(camera, static_cast<float>(size.x) / static_cast<float>(size.y), 12, {}, options);
            view->draw(camera, size, 0.0, 12, options);
            render::Renderer::endFrame();
            if (!options.modernGraphics || !view->outdoor()) {
                CHECK(view->roofs().empty());
            } else {
                outside.roofs += view->roofs().size();
            }
            // With sector culling off, only the new architectural trim may change the count.
            CHECK(view->drawnTriangles() == base + (options.modernGraphics ? trim : 0));
            if (pass == 0) {
                drawn = view->drawnSprites();
                boards = view->spriteBoards().size();
                CHECK(drawn <= boards);
                CHECK(boards <= sprites.size());
            } else {
                CHECK(view->drawnSprites() == drawn);
                CHECK(view->spriteBoards().size() == boards);
            }
            if (options.models3D) {
                volumes = view->drawnVolumes();
                actors = view->drawnActors();
                const auto monsters = std::ranges::count(sprites, assets::SpritePlacement::Kind::Monster,
                                                         &assets::SpritePlacement::kind);
                CHECK(actors <= static_cast<std::size_t>(monsters));
                CHECK(actors <= volumes);
                CHECK(volumes <= drawn);
            } else {
                CHECK(view->drawnActors() == 0);
                CHECK(view->drawnVolumes() == 0);
            }
        }
        auto& total = view->outdoor() ? outside : inside;
        total.volumes += volumes;
        total.actors += actors;
        total.trim += trim;
        std::cout << file << " placements=" << drawn << " meshes=" << volumes << " actors=" << actors
                  << " trim=" << trim << " materials=" << materials << std::endl;
    }
    CHECK(inside.volumes > 0);
    CHECK(outside.volumes > 0);
    CHECK(inside.actors > 0);
    CHECK(outside.actors > 0);
    CHECK(inside.trim > 0);
    CHECK(outside.trim > 0);
    CHECK(outside.roofs > 0);
}
