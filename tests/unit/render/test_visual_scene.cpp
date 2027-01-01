#include "mm6r/assets/made_images.h"
#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/core/png.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/outdoor_background.h"
#include "mm6r/render/renderer.h"
#include "mm6r/render/shadow_map.h"
#include "mm6r/render/sprite_billboards.h"
#include "mm6r/rules/sky.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <span>
#include <string_view>
#include <utility>

#include "support/data_path.h"
#include "support/object_tables.h"
#include "support/temp_dir.h"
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

// The canvas is composited after captureScene(). Read the actual window
// to exercise both texture uploads, the resampling kernel and alpha blend.
void checkFilmFrame(Renderer& renderer, IVec2 viewport) {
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
    const test::TempDir temp;
    const auto path = temp.path() / "film.png";
    renderer.beginFrame(0x000000ff);
    layer.value()->begin(viewport);
    layer.value()->film(front, {.position = {160, 30}, .size = {640, 480}});
    layer.value()->film(next, {.position = {160, 30}, .size = {640, 120}}, 0xffffff80);
    Renderer::captureFrame(path);
    Renderer::endFrame();
    for (int i = 0; i < 12 && !Renderer::frameCaptured(); ++i)
        renderer.clearFrame(0x000000ff);
    REQUIRE(Renderer::frameCaptured());
    auto window = assets::readPngFile(path);
    REQUIRE(window.has_value());
    REQUIRE(window->width() == 960);
    REQUIRE(window->height() == 540);
    const auto expect = [&](u32 x, u32 y, int shade) {
        CAPTURE(x);
        CAPTURE(y);
        CHECK(std::abs(static_cast<int>(window->at(x, y).r) - shade) <= 2);
    };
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
                                {.group = "drake", .sprite = "drake", .flags = flags}}));
    REQUIRE(frames.ok());

    // Draw once per view. Advance empty frames while waiting for the
    // asynchronous readback, so neither the clock nor the camera can drift.
    const auto sample = [&](const char* name, const render::Camera& camera, float hour,
                            std::span<const SpritePlacement> sprites) {
        CAPTURE(name);
        constexpr double seconds = 37.0;
        render::IndoorLighting light;
        light.modern = true;
        light.eye = camera.position;
        light.uniformDarkness = assets::outdoorDarkness(hour);
        auto& sky = light.sky;
        sky.modern = true;
        sky.sun = rules::sunDirection({.latitude = 34, .sunrise = 5, .sunset = 21}, hour);
        sky.wind = {.58f, .24f};
        render::driftClouds(sky, .4f, sprites.empty() ? .42f : .16f, sky.wind * 120.f, seconds);
        light.daylight = assets::modernDaylight(sky.sun, sky.moon, sky.moonLit, sky.cover);
        light.cloudPlane = Vec4(render::kCloudHeight, sky.cloudScale, sky.cloudDrift);
        light.clouds = {sky.cover, sky.cloudSize, sky.wet, static_cast<float>(sky.cloudSeconds)};
        auto average = light.daylight;
        average.direct *= 1 - .92f * sky.cover;
        const float brightness = std::min(1.f, assets::daylit(average, {0, 0, 1}).y);

        Renderer::captureScene();
        renderer.value()->beginFrame(0x000000ff);
        REQUIRE(Renderer::enhanceWorld(camera, true));
        background.value()->draw(camera, viewport, seconds, sky, Vec2(0), brightness);
        if (!sprites.empty()) {
            auto& actors = *models.value();
            actors.beginFrame(camera, viewport, true, false);
            const auto& sun = light.daylight;
            const auto cascades = render::shadowCascades(
                camera.position, camera.forward(), sun.direction, {-1536, -1536, 0}, {1024, 1536, 400},
                render::ShadowMap::kResolution, render::ShadowMap::homogeneousDepth());
            shadows.value()->begin(cascades);
            street.value()->drawShadows(*shadows.value(), cascades, seconds, true);
            actors.drawShadows(*shadows.value(), cascades, sprites, frames.value(), seconds, sun.direction);
            light.shadows = shadows.value()->look();
            light.shadows.fade = 1 - render::shadowStrength(sun.direction.z, sun.direct, true);
            street.value()->draw(camera, viewport, {.seconds = seconds, .lighting = light});
            actors.draw(camera, sprites, frames.value(), seconds, {}, light);
            CHECK(actors.drawnVolumes() == sprites.size());
            const auto count =
                std::ranges::count(sprites, SpritePlacement::Kind::Monster, &SpritePlacement::kind);
            CHECK(actors.drawnActors() == static_cast<std::size_t>(count));
        }
        Renderer::endFrame();
        auto image = Renderer::takeScene();
        for (int i = 0; i < 12 && !image; ++i) {
            renderer.value()->clearFrame(0x000000ff);
            image = Renderer::takeScene();
        }
        REQUIRE(image.has_value());
        REQUIRE(image->width() == 960);
        REQUIRE(image->height() == 540);
        saveSample(output / name, *image);
        const auto red = std::ranges::minmax_element(image->pixels(), {}, &core::Rgba8::r);
        CHECK(static_cast<int>(red.max->r) - red.min->r > 40);
    };

    constexpr float west = std::numbers::pi_v<float>;
    const render::Camera close{.position = {62, 0, 112}, .yaw = west, .fieldOfView = .48f};
    auto man = subject(0, 0, .28f);
    sample("portrait.png", close, 8.5f, std::span(&man, 1));
    man.seconds = 1.15; // the closed phase of the first blink for identity zero
    sample("blink.png", close, 8.5f, std::span(&man, 1));
    auto woman = subject(1, 65539, -.65f);
    sample("profile.png", close, 10.f, std::span(&woman, 1));
    man = subject(0, 0, .3f);
    woman.yaw = -.41f;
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
    for (const auto& pair : pairs) {
        // Aim towards the camera from either side before turning.
        auto left = subject(0, pair.coat, .24f + pair.turn);
        auto right = subject(1, pair.dress, -.24f - pair.turn);
        left.position = {0, -19, 0};
        right.position = {0, 19, 0};
        const std::array people{left, right};
        sample(pair.name, pairView, pair.hour, people);
    }
    checkFilmFrame(*renderer.value(), viewport);
}
} // namespace
