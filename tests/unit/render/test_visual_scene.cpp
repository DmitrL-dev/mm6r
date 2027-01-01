#include "mm6r/assets/atmosphere.h"
#include "mm6r/assets/furnishings.h"
#include "mm6r/assets/made_images.h"
#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/core/png.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/fire_effects.h"
#include "mm6r/render/fire_shadows.h"
#include "mm6r/render/outdoor_background.h"
#include "mm6r/render/renderer.h"
#include "mm6r/render/room_light.h"
#include "mm6r/render/shadow_map.h"
#include "mm6r/render/sprite_billboards.h"
#include "mm6r/rules/sky.h"

#include <bgfx/bgfx.h>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../src/render/views.h"
#include "support/data_path.h"
#include "support/object_tables.h"
#include "visual_house.h"
#include "visual_meadow.h"
#include "visual_room.h"
#include "visual_street.h"

namespace {
using namespace mm6r;
using assets::SpritePlacement;
using render::Renderer;
using render::SpriteBillboards;

// The synthesised sprite supplies the scale, palette and (for the tree)
// canopy profile. A successful draw must replace every sprite with a mesh.
SpriteBillboards::SpritePicture silhouette(std::string_view name, int) {
    SpriteBillboards::SpritePicture picture;
    if (name == "tree") {
        picture.image = core::Image(80, 120);
        constexpr std::array<u32, 5> widths{44, 76, 66, 16, 6};
        for (u32 y = 0; y < 120; ++y) {
            const u32 margin = (80 - widths[y / 24]) / 2;
            for (u32 x = margin; x < 80 - margin; ++x)
                picture.image.at(x, y) = y < 80 ? core::Rgba8{62, 98, 41, 255} : core::Rgba8{88, 61, 43, 255};
        }
    } else if (name == "flowers") {
        picture.image = core::Image(40, 30);
        for (u32 y = 0; y < 30; ++y)
            for (u32 x = 0; x < 40; ++x)
                picture.image.at(x, y) =
                    y < 10 ? core::Rgba8{206, 112, 148, 255} : core::Rgba8{58, 94, 40, 255};
    } else {
        picture.image = core::Image(72, 130);
        const auto colour = name == "coat" ? core::Rgba8{54, 84, 96, 255} : core::Rgba8{128, 62, 46, 255};
        std::ranges::fill(picture.image.pixels(), colour);
    }
    return picture;
}

SpritePlacement subject(std::size_t group, u32 face, float yaw) {
    SpritePlacement actor;
    actor.kind = SpritePlacement::Kind::Monster;
    actor.firstFrame = group;
    actor.poses[0] = group;
    actor.monster = group;
    actor.face = face;
    actor.yaw = yaw;
    actor.seconds = .16;
    return actor;
}

void saveSample(const std::filesystem::path& path, const core::Image& image) {
    const auto bytes = core::encodePng(image);
    REQUIRE_FALSE(bytes.empty());
    REQUIRE_FALSE(std::filesystem::exists(path));
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    out.close();
    REQUIRE(out.good());
}

// captureScene() precedes the UI. Read back the actual canvas target in
// the next view, independently of how a hidden window is presented.
void checkFilmFrame() {
    using render::Canvas;
    using render::Texture;
    auto layer = Canvas::create();
    REQUIRE(layer.ok());
    auto front = Texture::changing({160, 120}, Texture::Filter::Linear);
    auto next = Texture::changing({160, 120}, Texture::Filter::Linear);
    REQUIRE(front.valid());
    REQUIRE(next.valid());
    const auto handle = front.handle();
    core::Image image(160, 120);
    std::ranges::fill(image.pixels(), core::Rgba8{120, 120, 120, 255});
    REQUIRE(next.update(image));
    REQUIRE(front.update(image));
    for (u32 y = 0; y < image.height(); ++y) {
        for (u32 x = 0; x < image.width(); ++x) {
            const u8 shade = x < 80 ? 40 : 200;
            image.at(x, y) = {shade, shade, shade, 255};
        }
    }
    REQUIRE(front.update(image));
    CHECK(front.handle() == handle);
    CHECK_FALSE(front.update(core::Image(160, 119)));
    constexpr u16 width = 960, height = 540;
    constexpr auto format = bgfx::TextureFormat::BGRA8;
    auto target = bgfx::createTexture2D(width, height, false, 1, format, BGFX_TEXTURE_RT);
    REQUIRE(bgfx::isValid(target));
    auto back = bgfx::createTexture2D(width, height, false, 1, format,
                                      BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    REQUIRE(bgfx::isValid(back));
    auto frame = bgfx::createFrameBuffer(1, &target, false);
    REQUIRE(bgfx::isValid(frame));
    bgfx::setViewFrameBuffer(render::kCanvasView, frame);
    bgfx::setViewClear(render::kCanvasView, BGFX_CLEAR_COLOR, 0x000000ff);
    layer.value()->begin({width, height});
    layer.value()->fill({32, 30}, {64, 480}, 0x606060ff);
    layer.value()->film(front, {.position = {160, 30}, .size = {640, 480}});
    layer.value()->film(next, {.position = {160, 30}, .size = {640, 120}}, 0xffffff80);
    bgfx::blit(render::kCanvasView + 1, back, 0, 0, target);
    std::vector<u8> pixels(std::size_t{width} * height * 4);
    const auto ready = bgfx::readTexture(back, pixels.data());
    auto rendered = bgfx::frame();
    for (int i = 0; i < 12 && rendered < ready; ++i)
        rendered = bgfx::frame();
    bgfx::setViewFrameBuffer(render::kCanvasView, BGFX_INVALID_HANDLE);
    bgfx::setViewClear(render::kCanvasView, BGFX_CLEAR_NONE);
    bgfx::destroy(frame);
    bgfx::destroy(back);
    bgfx::destroy(target);
    REQUIRE(rendered >= ready);
    const auto expect = [&](u32 x, u32 y, int shade) {
        const int value = pixels.at((y * width + x) * 4 + 2);
        CAPTURE(x);
        CAPTURE(y);
        CAPTURE(value);
        CAPTURE(shade);
        CHECK(std::abs(value - shade) <= 2);
    };
    expect(64, 270, 96); // plain canvas control
    expect(159, 270, 0);
    expect(160, 270, 40);
    expect(799, 270, 200);
    expect(800, 270, 0);
    // At 4x magnification the outer two sample centres across the step
    // lie at 1/8 and 7/8. Linear filtering would give 60 and 180.
    expect(478, 270, 53);
    expect(481, 270, 187);
    expect(240, 90, 80);
    expect(720, 90, 160);
}

TEST_CASE("Visual scene: daylight, actors and sea without game files" *
          doctest::skip(test::environment("MM6R_RENDER_SAMPLES").empty())) {
    const std::filesystem::path output(test::environment("MM6R_RENDER_SAMPLES"));
    std::filesystem::create_directories(output);
    const IVec2 viewport{960, 540};
    auto runtime = platform::Platform::create();
    REQUIRE(runtime.ok());
    auto window = platform::Window::create({.title = "mm6r", .size = viewport, .hidden = true});
    REQUIRE(window.ok());
    auto renderer = Renderer::create(*window.value());
    REQUIRE(renderer.ok());
    MESSAGE(Renderer::backendName() << " / " << Renderer::cardName());
    renderer.value()->setGameRect({0, 0}, viewport);

    auto street = test::visualStreet();
    if (!street)
        FAIL(street.error().message << " " << street.error().context);
    auto shadows = render::ShadowMap::create();
    REQUIRE(shadows.ok());
    core::Image sea(1, 1);
    sea.at(0, 0) = {24, 84, 109, 255};
    auto background = render::OutdoorBackground::create(std::span(&sea, 1));
    REQUIRE(background.ok());

    const auto images = std::filesystem::path(MM6R_UI_DIR) / "images";
    auto faces = assets::readPngFile(images / "resident_faces.png");
    auto extra = assets::readPngFile(images / "resident_faces_extra.png");
    auto cloth = assets::readPngFile(images / "resident_fabrics.png");
    REQUIRE(faces.has_value());
    REQUIRE(extra.has_value());
    REQUIRE(cloth.has_value());
    assets::ResidentArt art;
    art.faces = std::move(*faces);
    art.extraFaces = std::move(*extra);
    art.fabrics = std::move(*cloth);
    art.groups = {{0, assets::Body::Human}, {1, assets::Body::Skirt}, {3, assets::Body::Drake}};
    auto models = SpriteBillboards::create(silhouette, &art);
    REQUIRE(models.ok());
    constexpr auto flags = data::SpriteFrame::kFirst | data::SpriteFrame::kSingleImage;
    const auto frames = data::SpriteFrameTable::parse(
        test::spriteFrameTable({{.group = "coat", .sprite = "coat", .flags = flags},
                                {.group = "dress", .sprite = "dress", .flags = flags},
                                {.group = "tree", .sprite = "tree", .flags = flags},
                                {.group = "drake", .sprite = "drake", .flags = flags},
                                {.group = "flowers", .sprite = "flowers", .flags = flags}}));
    REQUIRE(frames.ok());

    // What a view may change. The portraits, the street and the coast keep
    // these defaults.
    struct Setting {
        double seconds = 37.0;
        Vec2 wind{.58f, .24f};
        std::optional<float> cover{};
        render::IndoorScene* scene = nullptr; // none: the street
        SpriteBillboards* actors = nullptr;
        Vec3 low{-1536, -1536, 0};
        Vec3 high{1024, 1536, 400};
        std::optional<Vec3> moon{}; // none: below the horizon
        std::span<const assets::WindowOpening> windows{};
    };
    const rules::SkyRules skyRules{.latitude = 34, .sunrise = 5, .sunset = 21};

    // What a view has cost, for the log. Triangles count every pass, the
    // depth maps included. The card of a build machine may be a software
    // one: compare its times with each other, not with a player's.
    struct Cost {
        u32 draws = 0, triangles = 0;
        double milliseconds = 0;
        i64 textures = 0, targets = 0;

        // bgfx answers for the frame before the last, and the clock of the
        // card comes later still. The frames after a view are empty, so the
        // most that any of them reports belongs to the view.
        void add(const bgfx::Stats& stats) {
            draws = std::max(draws, stats.numDraw);
            triangles = std::max(triangles, stats.numPrims[bgfx::Topology::TriList]);
            textures = std::max<i64>(textures, stats.textureMemoryUsed);
            targets = std::max<i64>(targets, stats.rtMemoryUsed);
            const auto ticks = static_cast<double>(stats.gpuTimeEnd - stats.gpuTimeBegin);
            const auto frequency = static_cast<double>(stats.gpuTimerFreq);
            if (frequency > 0)
                milliseconds = std::max(milliseconds, 1000 * ticks / frequency);
        }
    };
    const auto reportCost = [](const std::string& name, const Cost& cost, const SpriteBillboards* actors) {
        std::cout << "Cost " << name << " draws " << cost.draws << " triangles " << cost.triangles
                  << " gpu ms " << cost.milliseconds << " texture bytes " << cost.textures
                  << " render target bytes " << cost.targets << '\n';
        if (!actors)
            return;
        std::size_t bytes = 0, drawn = 0;
        for (const auto& ring : actors->cover()) {
            if (ring.patches == 0)
                continue;
            std::cout << "  Cover " << ring.name << " patches " << ring.patches << " vertices "
                      << ring.vertices << " triangles " << ring.triangles << " drawn " << ring.drawn
                      << " bytes " << ring.bytes << '\n';
            bytes += ring.bytes;
            drawn += ring.drawn;
        }
        // The ceiling for a computer with 8 GB shared by everything.
        CHECK(bytes < std::size_t{56} * 1024 * 1024);
        CHECK(drawn < 400000);
    };

    // Draw once per view. Advance empty frames while waiting for the
    // asynchronous readback, so neither the clock nor the camera can drift.
    Cost spent; // on the last view
    const auto develop = [&](const std::string& name, const SpriteBillboards* actors) {
        CAPTURE(name);
        Renderer::endFrame();
        auto image = Renderer::takeScene();
        Cost cost;
        for (int i = 0; i < 12 && (!image || i < 4); ++i) {
            renderer.value()->clearFrame(0x000000ff);
            cost.add(*bgfx::getStats());
            if (!image)
                image = Renderer::takeScene();
        }
        reportCost(name, cost, actors);
        spent = cost;
        REQUIRE(image.has_value());
        REQUIRE(image->width() == 960);
        REQUIRE(image->height() == 540);
        // Other names only measure.
        if (name.ends_with(".png"))
            saveSample(output / name, *image);
        const auto red = std::ranges::minmax_element(image->pixels(), {}, &core::Rgba8::r);
        CHECK(static_cast<int>(red.max->r) - red.min->r > 40);
        return std::move(*image);
    };
    const auto sample = [&](const std::string& name, const render::Camera& camera, float hour,
                            std::span<const SpritePlacement> sprites, const Setting& setting = {}) {
        CAPTURE(name);
        const double seconds = setting.seconds;
        render::IndoorLighting light;
        light.modern = true;
        light.eye = camera.position;
        light.waterSeconds = render::waterSeconds(seconds);
        light.uniformDarkness = assets::outdoorDarkness(hour);
        auto& sky = light.sky;
        sky.modern = true;
        sky.sun = rules::sunDirection(skyRules, hour);
        if (setting.moon) {
            // Nearly full: lit from behind the eye that looks at it.
            sky.moon = *setting.moon;
            sky.moonLight = -sky.moon;
            sky.moonLit = .9f;
        }
        sky.wind = setting.wind;
        const float cover = setting.cover.value_or(sprites.empty() ? .42f : .16f);
        render::driftClouds(sky, .4f, cover, sky.wind * 120.f, seconds);
        light.daylight = assets::modernDaylight(sky.sun, sky.moon, sky.moonLit, sky.cover);
        light.cloudPlane = Vec4(render::kCloudHeight, sky.cloudScale, sky.cloudDrift);
        light.clouds = {sky.cover, sky.cloudSize, sky.wet, static_cast<float>(sky.cloudSeconds)};
        auto average = light.daylight;
        average.direct *= 1 - .92f * sky.cover;
        const float brightness = std::min(1.f, assets::daylit(average, {0, 0, 1}).y);
        // As MapView does after dark. By day there are no such lights.
        const auto lamps = assets::nearestFireLights(
            assets::windowLights(setting.windows, sky.sun.z, light.waterSeconds), {}, camera.position, 12);
        light.fires = lamps;

        Renderer::captureScene();
        renderer.value()->beginFrame(0x000000ff);
        REQUIRE(Renderer::enhanceWorld(camera, true));
        background.value()->draw(camera, viewport, seconds, sky, Vec2(0), brightness);
        if (!sprites.empty() || setting.scene) {
            auto& actors = setting.actors ? *setting.actors : *models.value();
            auto& scene = setting.scene ? *setting.scene : *street.value();
            actors.beginFrame(camera, viewport, true, false);
            const auto& sun = light.daylight;
            const auto cascades = render::shadowCascades(
                camera.position, camera.forward(), sun.direction, setting.low, setting.high,
                render::ShadowMap::kResolution, render::ShadowMap::homogeneousDepth());
            shadows.value()->begin(cascades);
            scene.drawShadows(*shadows.value(), cascades, seconds, true);
            const render::ShadowWind wind{.on = true, .seconds = light.waterSeconds, .wind = sky.wind};
            actors.drawShadows(*shadows.value(), cascades, sprites, frames.value(), seconds, sun.direction,
                               wind);
            light.shadows = shadows.value()->look();
            light.shadows.fade = 1 - render::shadowStrength(sun.direction.z, sun.direct, true);
            Renderer::lightAir(light);
            scene.draw(camera, viewport, {.seconds = seconds, .lighting = light});
            actors.draw(camera, sprites, frames.value(), seconds, {}, light);
            CHECK(actors.drawnVolumes() == sprites.size());
            const auto count =
                std::ranges::count(sprites, SpritePlacement::Kind::Monster, &SpritePlacement::kind);
            CHECK(actors.drawnActors() == static_cast<std::size_t>(count));
        }
        return develop(name, sprites.empty() ? nullptr : setting.actors);
    };

    constexpr float west = std::numbers::pi_v<float>;
    const render::Camera close{.position = {62, 0, 112}, .yaw = west, .fieldOfView = .48f};
    const auto portraits = [&](const std::string& prefix) {
        auto man = subject(0, 0, .28f);
        sample(prefix + "portrait.png", close, 8.5f, std::span(&man, 1));
        man.seconds = 1.15; // the closed phase of the first blink for identity zero
        sample(prefix + "blink.png", close, 8.5f, std::span(&man, 1));
        const auto woman = subject(1, 65539, -.65f);
        sample(prefix + "profile.png", close, 10.f, std::span(&woman, 1));
    };
    // Record the same complete resident at each drawing distance. These
    // are uncompressed CPU mesh and image sizes before GPU upload, and the
    // time it takes to make them on this machine.
    const auto reportSize = [&](const char* name) {
        assets::SpriteViews views;
        views[0] = silhouette("coat", 0).image;
        for (auto detail :
             {assets::ActorDetail::Close, assets::ActorDetail::Middle, assets::ActorDetail::Far}) {
            const auto begun = std::chrono::steady_clock::now();
            auto reduced = assets::bindActor(views, assets::Body::Human, 0, &art, {}, detail);
            assets::reduceActor(reduced, detail);
            const std::chrono::duration<double, std::milli> taken = std::chrono::steady_clock::now() - begun;
            const auto& mesh = reduced.surface;
            const auto geometry = mesh.positions.size() * sizeof(Vec3) + mesh.normals.size() * sizeof(Vec3) +
                                  mesh.uvs.size() * sizeof(Vec2) + mesh.indices.size() * sizeof(u32) +
                                  reduced.skin.size() * sizeof(assets::Binding);
            std::cout << "Resident " << name << " LOD " << static_cast<int>(detail) << " vertices "
                      << mesh.positions.size() << " triangles " << mesh.indices.size() / 3 << " mesh bytes "
                      << geometry << " atlas bytes " << mesh.picture.pixels().size() * sizeof(core::Rgba8)
                      << " build ms " << taken.count() << '\n';
        }
    };
    reportSize("generated");
    portraits("");
    const auto man = subject(0, 0, .3f);
    auto woman = subject(1, 65539, -.41f);
    woman.position = {-9, 63, 0};
    SpritePlacement tree;
    tree.firstFrame = 2;
    tree.name = "tree";
    tree.hint = "Tree";
    tree.position = {-90, 202, 0};
    tree.size = 2.7f;
    const std::array group{man, woman, tree};
    sample("cloth.png", {.position = {117, 30, 81}, .yaw = west, .fieldOfView = .82f}, 9.f, group);
    sample("square.png", {.position = {360, -28, 102}, .yaw = west}, 8.3f, group);
    const auto beast = subject(3, 0, .94f);
    sample("drake.png", {.position = {218, 0, 74}, .yaw = west}, 9.5f, std::span(&beast, 1));
    const render::Camera coast{.position = {1200, 0, 240}, .yaw = west, .pitch = .05f};
    sample("noon.png", coast, 13.f, {});
    sample("sunset.png", coast, 20.36f, {});

    // The two sheets each have four columns. Pair the lower and upper
    // portraits in each column and vary the cut, jaw width and angle to
    // the sun. Keep the original views above stable for image comparisons.
    struct Pair {
        const char* name;
        u32 coat, dress;
        float hour, turn;
    };
    constexpr std::array<Pair, 8> pairs{{
        {"faces-1.png", 12108, 13938, 9.f, .23f},
        {"faces-2.png", 124047, 126217, 8.5f, -.47f},
        {"faces-3.png", 236318, 237988, 15.f, .38f},
        {"faces-4.png", 348505, 349835, 13.f, -.21f},
        {"faces-5.png", 460344, 461910, 10.f, -.63f},
        {"faces-6.png", 572139, 573953, 16.5f, .04f},
        {"faces-7.png", 684562, 685868, 12.f, .54f},
        {"faces-8.png", 796121, 797875, 9.5f, -.34f},
    }};
    const render::Camera pairView{.position = {78, 0, 112}, .yaw = west, .fieldOfView = .48f};
    const auto groupPortraits = [&](const std::string& prefix) {
        for (const auto& pair : pairs) {
            // Aim towards the camera from either side before turning.
            auto left = subject(0, pair.coat, .24f + pair.turn);
            auto right = subject(1, pair.dress, -.24f - pair.turn);
            left.position = {0, -19, 0};
            right.position = {0, 19, 0};
            const std::array people{left, right};
            sample(prefix + pair.name, pairView, pair.hour, people);
        }
    };
    groupPortraits("");

    // Give the fitted heads a fresh model cache. Keep the IDs, clocks,
    // projection and illumination identical across both sets of portraits.
    models.value().reset();
    std::ifstream head(images.parent_path() / "models" / "resident_head.json");
    art.head = assets::HeadSculpt::read(head);
    REQUIRE_FALSE(art.head.points.empty());
    auto fitted = SpriteBillboards::create(silhouette, &art);
    REQUIRE(fitted.ok());
    models.value() = std::move(fitted.value());
    reportSize("fitted");
    portraits("sculpt-");
    groupPortraits("sculpt-");
    const auto side = subject(1, 65539, -1.37f);
    sample("sculpt-turn.png", close, 10.f, std::span(&side, 1));
    auto speaker = subject(0, 0, .28f);
    speaker.speaking = 1.f;
    speaker.speechSeconds = .14;
    sample("sculpt-speech.png", close, 8.5f, std::span(&speaker, 1));

    // A market day. Everyone is near enough for a full head, but only the
    // nearest few may keep one, however long the crowd stays in view.
    std::vector<SpritePlacement> crowd;
    for (u32 i = 0; i < 12; ++i) {
        auto& person = crowd.emplace_back(subject(i % 2, 13 * i + 7, .2f));
        person.monster = 100 + i;
        person.position = {-16 * static_cast<float>(i / 4), 15 * static_cast<float>(i % 4) - 20, 0};
    }
    for (int i = 0; i < 8; ++i) {
        sample("crowd", pairView, 11.f, crowd);
        CHECK(models.value()->fullHeads() <= 10);
    }
    CHECK(models.value()->fullHeads() >= 8);
    std::cout << "Crowd of " << crowd.size() << " fitted residents, full heads "
              << models.value()->fullHeads() << " model bytes " << models.value()->volumeBytes() << '\n';
    CHECK(models.value()->volumeBytes() < std::size_t{96} * 1024 * 1024);

    // Open country: grass from the feet to the hills, a grove, flowers and
    // the wind. It has actors of its own, so no blade grows in the street.
    const auto land = test::meadowMesh();
    auto meadow = test::visualMeadow(land);
    if (!meadow)
        FAIL(meadow.error().message << " " << meadow.error().context);
    auto grown = SpriteBillboards::create(silhouette, &art);
    REQUIRE(grown.ok());
    test::growMeadow(*grown.value(), land);
    struct Spot {
        float ahead, left, size;
    };
    constexpr std::array<Spot, 12> grove{{
        {820, 330, 3.1f},
        {1130, -460, 2.7f},
        {1480, 90, 3.4f},
        {1720, 700, 2.8f},
        {1930, -240, 3.f},
        {2400, -1080, 3.3f},
        {2750, 460, 2.9f},
        {3300, 1500, 3.2f},
        {3650, -700, 3.5f},
        {4300, 260, 3.f},
        {4700, -2100, 3.1f},
        {5300, 1300, 3.3f},
    }};
    constexpr std::array<Spot, 7> beds{{
        {150, 62, 1.1f},
        {205, -48, .9f},
        {290, 115, 1.2f},
        {330, -150, 1.f},
        {420, 20, 1.1f},
        {510, 190, 1.2f},
        {640, -230, 1.f},
    }};
    // Every view stands at the origin and turns from the bearing of the
    // real sun. The plants keep their places on the picture.
    struct Field {
        const char* name;
        float hour, turn, pitch, height;
        bool resident = false;
        float fieldOfView = render::Camera{}.fieldOfView;
    };
    const auto field = [&](const Field& view, Setting setting = {}) {
        const auto sun = rules::sunDirection(skyRules, view.hour);
        const float yaw = std::atan2(sun.y, sun.x) + view.turn;
        const Vec2 ahead(std::cos(yaw), std::sin(yaw)), left(-ahead.y, ahead.x);
        const auto place = [&](float forward, float aside) {
            const auto at = ahead * forward + left * aside;
            return Vec3(at, test::meadowHeight(at));
        };
        std::vector<SpritePlacement> sprites;
        const auto plant = [&](const Spot& spot, std::size_t group, const char* kind) {
            auto& sprite = sprites.emplace_back();
            sprite.decoration = sprites.size();
            sprite.firstFrame = group;
            sprite.hint = kind;
            sprite.position = place(spot.ahead, spot.left);
            sprite.size = spot.size;
        };
        for (const auto& spot : grove)
            plant(spot, 2, "Tree");
        for (const auto& spot : beds)
            plant(spot, 4, "Flowers");
        if (view.resident) {
            auto person = subject(1, 65539, yaw + west + .42f);
            person.position = place(215, -6);
            sprites.push_back(person);
        }
        setting.scene = meadow.value().get();
        setting.actors = grown.value().get();
        setting.low = land.boundsMin;
        setting.high = land.boundsMax;
        const render::Camera camera{.position = place(0, 0) + Vec3(0, 0, view.height),
                                    .yaw = yaw,
                                    .pitch = view.pitch,
                                    .fieldOfView = view.fieldOfView};
        return sample(view.name, camera, view.hour, sprites, setting);
    };
    field({.name = "meadow-near.png", .hour = 10.f, .turn = 1.9f, .pitch = -.34f, .height = 86});
    field({.name = "meadow-mid.png", .hour = 10.f, .turn = 1.9f, .pitch = -.05f, .height = 160});
    field({.name = "meadow-far.png", .hour = 11.f, .turn = -2.3f, .pitch = -.13f, .height = 620});
    field({.name = "meadow-dawn.png", .hour = 6.1f, .turn = .42f, .pitch = .03f, .height = 120});
    field({.name = "meadow-shafts.png", .hour = 6.5f, .turn = .06f, .pitch = .09f, .height = 150});
    const auto gust = [&](const char* name, double seconds) {
        return field({.name = name, .hour = 12.5f, .turn = 2.2f, .pitch = -.16f, .height = 92},
                     {.seconds = seconds, .wind = {1.05f, .46f}});
    };
    const auto before = gust("meadow-wind-a.png", 37.0);
    const auto after = gust("meadow-wind-b.png", 38.7);
    std::size_t moved = 0;
    for (std::size_t i = 0; i < before.pixels().size(); ++i)
        moved += std::abs(before.pixels()[i].g - after.pixels()[i].g) > 6;
    CHECK(moved > before.pixels().size() / 100);
    field({.name = "meadow-dusk.png", .hour = 20.1f, .turn = 2.6f, .pitch = -.02f, .height = 150});
    field({.name = "meadow-resident.png",
           .hour = 9.5f,
           .turn = 2.5f,
           .pitch = -.16f,
           .height = 118,
           .resident = true,
           .fieldOfView = .74f});
    field({.name = "meadow-beams.png", .hour = 18.5f, .turn = .1f, .pitch = .17f, .height = 160},
          {.cover = .52f});

    // A corner of a town: a cottage and a hall, whole and from close by, by
    // day and under the moon. The details have nobody in them.
    test::HouseCost houses;
    auto town = test::visualHouse(houses);
    if (!town)
        FAIL(town.error().message << " " << town.error().context);
    std::cout << "House trim triangles " << houses.triangles << " bytes " << houses.bytes << '\n';
    CHECK(houses.triangles < 20000);
    CHECK(houses.bytes < std::size_t{3} * 1024 * 1024);
    struct Prospect {
        const char* name;
        Vec3 eye, target;
        float hour, fieldOfView;
        bool resident = false;
        Vec2 stand{338, -8};
        float turn = .35f;
    };
    const auto prospect = [&](const Prospect& view, bool lamps = true) {
        const Vec3 way = view.target - view.eye;
        const float yaw = std::atan2(way.y, way.x);
        const render::Camera camera{.position = view.eye,
                                    .yaw = yaw,
                                    .pitch = std::atan2(way.z, std::hypot(way.x, way.y)),
                                    .fieldOfView = view.fieldOfView};
        Setting setting;
        setting.cover = .22f;
        setting.scene = town.value().get();
        setting.low = {-3072, -3072, 100};
        setting.high = {3072, 3072, 900};
        if (view.hour > 21)
            setting.moon = glm::normalize(Vec3(.58f, -.55f, .6f));
        if (lamps)
            setting.windows = houses.windows;
        std::vector<SpritePlacement> people;
        if (view.resident) {
            people.push_back(subject(1, 65539, yaw + west + view.turn));
            people.front().position = Vec3(view.stand, test::kHouseGround);
        }
        return sample(view.name, camera, view.hour, people, setting);
    };
    const float wide = render::Camera{}.fieldOfView;
    prospect({"house-day.png", {760, -620, 450}, {150, 250, 330}, 10.f, wide, true});
    prospect({"house-night.png", {760, -620, 450}, {150, 250, 330}, 22.4f, wide, true});
    prospect({"house-eaves.png", {620, -560, 330}, {262, -262, 404}, 10.5f, .62f});
    prospect({"house-footing.png", {140, -560, 236}, {-150, -256, 186}, 11.f, .66f});
    prospect({"house-window.png", {446, -6, 302}, {256, 64, 318}, 9.5f, .66f});
    const auto lamplit = prospect({"house-window-night.png", {446, -6, 302}, {256, 64, 318}, 22.4f, .66f});
    // Under the moon the wall is dim and blue. Only the room can glow.
    const auto warm =
        std::ranges::count_if(lamplit.pixels(), [](core::Rgba8 p) { return p.r > 110 && p.r > p.b + 45; });
    CHECK(static_cast<std::size_t>(warm) > lamplit.pixels().size() / 100);

    // Before the same window the lamp finds the wall, the soil and a person
    // who has turned to it. Without its light they see only the moon.
    Prospect night{"house-lamp.png", {400, -170, 262}, {300, 60, 245}, 22.4f, .84f, true, {335, 40}, -.9f};
    const auto beside = prospect(night);
    night.name = "house without lamps";
    const auto moonlit = prospect(night, false);
    std::size_t warmer = 0, colder = 0;
    for (std::size_t i = 0; i < beside.pixels().size(); ++i) {
        const auto a = beside.pixels()[i], b = moonlit.pixels()[i];
        warmer += a.r > b.r + 8 && a.r - b.r > a.b - b.b;
        colder += a.r + 8 < b.r;
    }
    std::cout << "Lamplight reaches " << warmer << " of " << beside.pixels().size() << " pixels\n";
    CHECK(warmer > beside.pixels().size() / 100);
    CHECK(colder < beside.pixels().size() / 100);
    // The dressed corner of the hall with its gable, and the slates at hand.
    prospect({"house-corner.png", {60, 470, 300}, {302, 740, 290}, 15.5f, .9f});
    prospect({"house-roof.png", {520, -330, 560}, {150, -100, 470}, 10.5f, .5f});

    // Behind the doors: a cottage by day and by night, its hearth, an inn at
    // dusk and a chapel in the morning, lit as in a visit (Visits::paintScene).
    test::RoomPictures pictures;
    const auto furnished = [&](const assets::FurnishingRoom& decor) {
        auto room = test::visualRoom(pictures, decor);
        if (!room)
            FAIL(room.error().message << " " << room.error().context);
        std::cout << "Room of type " << decor.type << " furniture triangles " << room.value().furniture
                  << " flames " << room.value().fires.size() << '\n';
        return std::move(room).value();
    };
    auto flames = render::FireEffects::create();
    auto around = render::FireShadows::create();
    auto beams = render::ShadowMap::create(1);
    REQUIRE(flames.ok());
    REQUIRE(around.ok());
    REQUIRE(beams.ok());
    // The house stands so that its light comes from `bearing` in the room:
    // 0 from behind the right-hand wall, a quarter turn from behind the far one.
    struct Inside {
        const char* name;
        Vec3 eye, target;
        float hour, bearing;
        float fieldOfView = render::Camera{}.fieldOfView;
        float cover = 0;
        double seconds = 37.0;
        std::optional<Vec2> guest{}; // where one stands
    };
    // What a frame has drawn of the depth round the fires and towards the sun.
    struct Depth {
        std::size_t flames = 0, sides = 0, draws = 0;
        bool sun = false;
    };
    Depth depth;
    const auto paint = [&](const test::VisualRoom& room, const Inside& view) {
        const double seconds = view.seconds;
        const Vec3 way = view.target - view.eye;
        const float yaw = std::atan2(way.y, way.x);
        const render::Camera camera{.position = view.eye,
                                    .yaw = yaw,
                                    .pitch = std::atan2(way.z, std::hypot(way.x, way.y)),
                                    .fieldOfView = view.fieldOfView,
                                    .nearPlane = 4};
        assets::Atmosphere air;
        air.active = true;
        air.exposure = 0;
        air.cover = view.cover;
        air.sun = rules::sunDirection(skyRules, view.hour);
        air.moon = air.sun.z > 0 ? -air.sun : glm::normalize(Vec3(.58f, -.55f, .6f));
        const auto outdoors = assets::modernDaylight(air.sun, air.moon, .9f, view.cover);
        const auto source = outdoors.direction;
        const float east = std::atan2(source.y, source.x) - view.bearing;

        render::IndoorLighting light;
        light.modern = true;
        light.eye = camera.position;
        light.waterSeconds = render::waterSeconds(seconds);
        light.lights = room.lamps;
        light.room.active = true;
        light.room.outside.w = air.sun.z;
        light.room.admit({}, {std::cos(east), std::sin(east)}, outdoors, air);
        const bool signedDepth = render::ShadowMap::homogeneousDepth();
        auto lit = render::lightRoom(room.shell, room.fires, camera, seconds, light.room, signedDepth);
        CHECK(lit.flames.size() <= render::kRoomFlames);
        std::vector<SpritePlacement> people;
        if (view.guest) {
            people.push_back(subject(1, 65539, yaw + west - .7f));
            people.front().position = Vec3(*view.guest, 0);
        }

        renderer.value()->beginFrame(0x000000ff);
        REQUIRE(Renderer::enhanceWorld(camera, false));
        // As MapView::draw: the lights settle, what stands round them is
        // gathered, and only the squares in which it has changed are drawn.
        auto& shades = *around.value();
        auto& actors = *models.value();
        actors.beginFrame(camera, viewport, true, false);
        shades.settle(lit.flames, room.scene->serial());
        std::vector<render::FireCasters> casters(shades.count());
        const std::vector<std::vector<bool>> reached(shades.count(), std::vector<bool>(2, true));
        room.scene->gatherFireCasters(shades, seconds, reached, true, casters);
        actors.gatherFireCasters(shades, people, frames.value(), seconds, casters);
        shades.begin(casters);
        room.scene->drawFireShadows(shades, seconds, reached, true);
        actors.drawFireShadows(shades, frames.value(), seconds);
        light.fireShadows = shades.look();
        depth = {.flames = shades.count(), .sides = shades.work().sides, .draws = shades.work().draws};
        if (lit.beam) {
            depth.sun = beams.value()->begin(std::span(&*lit.beam, 1), room.scene->version());
            if (depth.sun)
                room.scene->drawRoomShadows(*beams.value(), seconds);
            light.shadows = beams.value()->look();
        }
        auto lights = lit.flames;
        lights.insert(lights.end(), lit.panes.begin(), lit.panes.end());
        light.fires = lights;
        Renderer::lightAir(light);
        room.scene->draw(camera, viewport, {.seconds = seconds, .lighting = light});
        actors.draw(camera, people, frames.value(), seconds, {}, light);
        CHECK(actors.drawnActors() == people.size());
        flames.value()->draw(camera, room.fires, seconds, {});
    };
    // Who enters a house finds every square empty. Who has been there, does not.
    const auto inside = [&](const test::VisualRoom& room, const Inside& view, bool entering = true) {
        if (entering)
            around.value()->forget();
        Renderer::captureScene();
        paint(room, view);
        return develop(view.name, nullptr);
    };
    // How many pixels of two pictures do not match. Those of the same scene may
    // differ in a handful at the edges of things.
    constexpr std::size_t kStray = 50;
    const auto apart = [](const core::Image& a, const core::Image& b) {
        std::size_t count = 0;
        for (std::size_t i = 0; i < a.pixels().size(); ++i) {
            const auto p = a.pixels()[i], q = b.pixels()[i];
            count += std::max({std::abs(p.r - q.r), std::abs(p.g - q.g), std::abs(p.b - q.b)}) > 3;
        }
        return count;
    };
    const auto cottage = furnished({.size = {832, 1024}, .type = "House R1"});
    Inside morning{"room-day.png", {-170, 110, 165}, {90, 700, 118}, 8.2f, .35f};
    const auto sunny = inside(cottage, morning);
    // The room as the sun sees it is drawn once, and again when the sun has moved.
    CHECK(depth.sun);
    paint(cottage, morning);
    Renderer::endFrame();
    CHECK_FALSE(depth.sun);
    auto later = morning;
    later.hour += .05f;
    paint(cottage, later);
    Renderer::endFrame();
    CHECK(depth.sun);
    morning.name = "room under clouds";
    morning.cover = 1;
    const auto dull = inside(cottage, morning);
    const auto moonlight = inside(cottage, {"room-night.png", morning.eye, morning.target, 22.4f, .35f});
    std::size_t sunlit = 0, glowing = 0, day = 0, dark = 0;
    for (std::size_t i = 0; i < sunny.pixels().size(); ++i) {
        const auto a = sunny.pixels()[i], b = dull.pixels()[i], c = moonlight.pixels()[i];
        sunlit += a.r > b.r + 40;
        glowing += c.r > c.b + 20;
        day += a.g;
        dark += c.g;
    }
    std::cout << "Sun in the room on " << sunlit << " and firelight on " << glowing << " of "
              << sunny.pixels().size() << " pixels\n";
    CHECK(sunlit > sunny.pixels().size() / 400);
    CHECK(glowing > sunny.pixels().size() / 20);
    CHECK(day > dark);
    inside(cottage, {"room-hearth.png", {-120, 700, 140}, {-262, 950, 140}, 22.4f, .35f, .8f});
    const auto tavern = furnished({.size = {960, 1216}, .type = "Tavern", .host = true});
    Inside evening{"room-inn.png", {110, 70, 168}, {-330, 430, 135}, 20.4f, west};
    const auto entered = inside(tavern, evening);
    const auto first = depth;
    const auto entry = spent;
    CHECK(first.sides == first.flames * render::kFireShadowSides);

    // The same moment again: nothing has moved, nothing is drawn round the
    // fires, and the picture is the same.
    evening.name = "room-inn again";
    const auto repeated = inside(tavern, evening, false);
    CHECK(depth.sides == 0);
    CHECK(depth.draws == 0);
    CHECK_FALSE(depth.sun);
    CHECK(apart(repeated, entered) <= kStray);

    // Then a second of the evening. Every light flickers, but only the hearth
    // sways, and only its own six squares follow.
    constexpr int kMoments = 20;
    Cost settled;
    std::size_t most = 0, sides = 0, draws = 0;
    for (int i = 1; i <= kMoments; ++i) {
        evening.seconds += 1.0 / kMoments;
        paint(tavern, evening);
        Renderer::endFrame();
        if (i > 3) // bgfx answers for the frame before the last
            settled.add(*bgfx::getStats());
        most = std::max(most, depth.sides);
        sides += depth.sides;
        draws += depth.draws;
    }
    reportCost("room-inn settled", settled, nullptr);
    std::cout << "Fire shadows at the inn, entering: " << first.sides << " sides in " << first.draws
              << " draws; then a frame: " << static_cast<double>(sides) / kMoments << " sides in "
              << static_cast<double>(draws) / kMoments << " draws, at most " << most << " sides\n";
    CHECK(most <= render::kFireShadowSides);
    CHECK(2 * settled.triangles < entry.triangles);
    CHECK(settled.draws < entry.draws);

    // A guest by the fire: the squares that see them are drawn again, no others.
    Inside hearthside{"room-guest without a guest", {90, 640, 165}, {-200, 1100, 110}, 22.4f, west};
    inside(tavern, hearthside);
    const auto whole = depth.sides;
    hearthside.name = "room-guest.png";
    hearthside.guest = Vec2(-60, 900);
    inside(tavern, hearthside, false);
    CHECK(depth.sides > 0);
    CHECK(depth.sides < whole);
    // A step further the old shadow is gone and the new one is there, as in a
    // room drawn from nothing.
    hearthside.name = "room-guest a step on";
    hearthside.guest = Vec2(-36, 868);
    const auto stepped = inside(tavern, hearthside, false);
    CHECK(depth.sides > 0);
    CHECK(depth.sides < whole);
    hearthside.name = "room-guest a step on, anew";
    const auto anew = inside(tavern, hearthside);
    CHECK(depth.sides == whole);
    CHECK(apart(stepped, anew) <= kStray);
    constexpr auto vault = assets::InteriorStyle::Vault;
    const auto chapel = furnished({.size = {832, 1216}, .type = "Temple", .style = vault});
    // Another house in the same squares: nothing of the inn is left in them.
    inside(chapel, {"room-chapel.png", {-50, 120, 172}, {10, 1216, 225}, 8.6f, 1.15f}, false);
    CHECK(depth.sides == depth.flames * render::kFireShadowSides);
    CHECK(depth.sun);
    checkFilmFrame();
}
} // namespace
