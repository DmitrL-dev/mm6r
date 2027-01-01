#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/sprite_volume.h"
#include "mm6r/assets/surface.h"
#include "mm6r/game/building.h"
#include "mm6r/game/map_source.h"
#include "mm6r/render/frame_data.h"
#include "mm6r/render/map_view.h"
#include "mm6r/render/renderer.h"
#include "mm6r/rules/street.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "../../../src/render/opaque_bitmap.h"
#include "support/data_path.h"

TEST_CASE("opaqueBitmap: skip the shadow alpha test only for complete opaque original textures") {
    using namespace mm6r;
    assets::MeshBatch batch;
    batch.texture = "RHCTR";
    const auto solid = [](u32 w, u32 h) {
        core::Image image(w, h);
        for (auto& pixel : image.pixels())
            pixel.a = 255;
        return image;
    };
    std::array levels{solid(8, 16), solid(4, 8), solid(2, 4), solid(1, 2)};
    const auto opaque = [&] { return render::opaqueBitmap(batch, levels); };
    REQUIRE(opaque());
    for (auto& level : levels) {
        CAPTURE(level.width());
        auto& alpha = level.pixels().back().a;
        alpha = 254;
        CHECK_FALSE(opaque());
        alpha = 127;
        CHECK_FALSE(opaque());
        alpha = 0;
        CHECK_FALSE(opaque());
        alpha = 255;
    }
    CHECK_FALSE(render::opaqueBitmap(batch, std::span(levels).first(1))); // replacement texture
    CHECK_FALSE(render::opaqueBitmap(batch, std::span(levels).first(3)));
    levels[2] = solid(3, 4);
    CHECK_FALSE(opaque());
    levels[2] = solid(2, 3);
    CHECK_FALSE(opaque());

    // An 8x8 model texture has exactly four levels after downsampling.
    levels = {solid(8, 8), solid(4, 4), solid(2, 2), solid(1, 1)};
    batch.terrain = true;
    REQUIRE(opaque());
    batch.colorKey = true;
    CHECK_FALSE(opaque());
    batch.colorKey = false;
    batch.water = true;
    CHECK_FALSE(opaque());
    batch.water = false;
    batch.terrain = false;
    batch.animation.emplace_back();
    CHECK_FALSE(opaque());
    batch.animation.clear();
    REQUIRE(opaque());
    batch.texture = "art:decor/tree/7#0";
    CHECK_FALSE(opaque());
    batch.texture = "#room-window";
    CHECK_FALSE(opaque());
}

TEST_CASE("Fountain: only a visible sculpture uses the outdoor frame's four jet contacts" *
          doctest::skip(!mm6r::test::hasData() || mm6r::test::environment("MM6R_TEST_WORLD_3D") != "1")) {
    using namespace mm6r;
    auto platform = platform::Platform::create();
    REQUIRE(platform.ok());
    auto window = platform::Window::create({.title = "mm6r", .size = {320, 180}, .hidden = true});
    REQUIRE(window.ok());
    auto renderer = render::Renderer::create(*window.value());
    REQUIRE(renderer.ok());
    auto catalog = assets::AssetCatalog::open(*test::dataPath());
    auto maps = game::LodMapSource::open(*test::dataPath());
    REQUIRE(catalog.ok());
    REQUIRE(maps.ok());
    auto map = maps.value().outdoor("oute3");
    REQUIRE(map.ok());
    const auto& frames = catalog.value().frames();
    const auto sprites =
        assets::buildOutdoorSprites(map.value().geometry, &map.value().state, catalog.value().decorations(),
                                    catalog.value().monsters(), frames);
    const auto found =
        std::ranges::find(sprites, Vec3(-9728, -7168, 192), &assets::SpritePlacement::position);
    REQUIRE(found != sprites.end());
    auto sprite = *found;
    const Vec4 pool(sprite.position.x, sprite.position.y, 76, sprite.position.z);
    const auto first = assets::spriteImage(frames, sprite.firstFrame, 0, 0);
    // Only the first frame is original. Later pictures stand for an art pack.
    auto boards = render::SpriteBillboards::create([&](std::string_view name, int) {
        return render::SpriteBillboards::SpritePicture{.image = core::Image(16, 266),
                                                       .size =
                                                           name == first.sprite ? IVec2(0) : IVec2(16, 266),
                                                       .fallingWater = true};
    });
    REQUIRE(boards.ok());
    render::Camera camera;
    camera.position = sprite.position + Vec3(0, -420, 190);
    camera.yaw = 1.5707963f;
    std::optional<Vec3> flightEye;
    const auto sample = [&](bool modern, bool models, double seconds) {
        render::IndoorLighting light;
        light.modern = modern;
        light.splashes.back() = pool;
        boards.value()->beginFrame(camera, {320, 180}, models, true, {}, {}, std::span(&pool, 1), flightEye);
        boards.value()->fountainSplashes(light, std::span(&sprite, 1), frames, seconds);
        return light;
    };
    CHECK(sample(false, true, 0).splashes.back() == pool);
    CHECK(sample(true, false, 0).splashes.back() == pool);
    const auto light = sample(true, true, 0);
    REQUIRE(light.splashes.back().z == -pool.z);
    const auto data = render::frameData(light);
    REQUIRE(data.has_value());
    const auto hits = assets::fountainImpacts(Vec2(pool), sprite.yaw, pool.z);
    for (std::size_t i = 0; i < hits.size(); ++i) {
        const auto texel = render::kFrameDropsAt + render::kMaxDrops - hits.size() + i;
        for (int c = 0; c < 4; ++c)
            CHECK(data->at(texel * 4 + c) == hits[i][c]);
    }
    const auto group = frames.group(sprite.firstFrame);
    REQUIRE(group.size() > 1);
    CHECK(sample(true, true, group.front().time / assets::kFrameTimeUnitsPerSecond).splashes.back() == pool);
    CHECK(sample(true, true, 0).splashes.back().z == -pool.z);
    sprite.modelled = true;
    CHECK(sample(true, true, 0).splashes.back() == pool);
    sprite.modelled = false;
    camera.position.y -= 7000;
    CHECK(sample(true, true, 0).splashes.back() == pool);

    // The 3-4-5 triangle puts the unswayed eye exactly at the inclusive 6400-unit cutoff.
    const Vec3 hover = sprite.position + Vec3(0, -5120, 3840);
    camera.position = hover + Vec3(0, 0, 4);
    CHECK(sample(true, true, 0).splashes.back() == pool);
    flightEye = hover;
    CHECK(sample(true, true, 0).splashes.back().z == -pool.z);
    CHECK(sample(true, false, 0).splashes.back() == pool);
    CHECK(sample(true, true, 0).splashes.back().z == -pool.z);
    camera.position = hover - Vec3(0, 0, 4);
    CHECK(sample(true, true, 0).splashes.back().z == -pool.z);
    flightEye = hover + Vec3(0, 0, 1);
    CHECK(sample(true, true, 0).splashes.back() == pool);
    flightEye.reset();
    CHECK(sample(true, true, 0).splashes.back().z == -pool.z);
}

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
    REQUIRE(architecture.bedrock.width() == 512);
    REQUIRE(architecture.bedrock.height() == 512);
    const auto entry = catalog.value().worldTexture("#room-door");
    REQUIRE(entry.size == IVec2(256));
    REQUIRE(entry.levels.size() == 9);
    {
        game::BuildingDoor door{};
        door.size = {704, 800};
        door.seed = 415;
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
        auto previous = original;
        // Back out after turning the cuffs, then follow the thread on a second inspection.
        for (const std::string phase : {"turned_cuffs", "", "turned_cuffs", "coat", ""}) {
            CAPTURE(phase);
            interior.phase = phase;
            renderer.value()->beginFrame(0x000000ff);
            REQUIRE(view.refreshClue(interior));
            view.update(camera, 16.0f / 9.0f, 12, vertices, {});
            view.draw(camera, window.value()->pixelSize(), 2.0, 12, {});
            render::Renderer::endFrame();
            CHECK(batches.size() == count);
            CHECK(view.lightCount() == lights);
            CHECK(view.drawnTriangles() == view.triangleCount());
            const auto shape = coat();
            CHECK(shape != previous);
            CHECK((shape == original) == phase.empty());
            previous = shape;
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
            if (stem == "oute3") {
                // An outdoor event can rebuild all faces while the map stays open.
                const auto weights = [&] {
                    std::vector<float> out;
                    for (const auto& b : view->mesh().batches)
                        if (b.terrain && !b.water && !b.colorKey)
                            for (const auto& v : b.vertices)
                                out.push_back(v.sector);
                    return out;
                };
                const auto first = weights();
                CHECK(std::ranges::any_of(first, [](float w) { return w < 0; }));
                view->refreshOutdoor(map.value());
                CHECK((first == weights()));
            }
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
