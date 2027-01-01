#include "mm6r/assets/atmosphere.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/precipitation.h"
#include "mm6r/render/precipitation_pass.h"
#include "mm6r/render/renderer.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "../../../src/render/views.h"
#include "support/data_path.h"

namespace {
using namespace mm6r;
using namespace mm6r::render;
using Kind = PrecipitationKind;
using Mesh = assets::WorldMesh;

void rectangle(Mesh& mesh, Vec3 p, Vec3 a, Vec3 b, bool water = false) {
    auto& batch = mesh.batches.emplace_back();
    batch.water = water;
    for (auto q : {p, p + a, p + a + b, p + b})
        batch.vertices.push_back({q.x, q.y, q.z});
    batch.indices = {0, 1, 2, 0, 2, 3};
}

Mesh plane(bool water = false) {
    Mesh mesh;
    rectangle(mesh, {-2400, -2400, 0}, {4800, 0, 0}, {0, 4800, 0}, water);
    return mesh;
}

Camera eye() {
    Camera camera;
    camera.position = {0, 0, 124};
    camera.pitch = -.12f;
    return camera;
}

struct Scene {
    Precipitation weather;
    Mesh mesh = plane();
    Camera camera = eye();

    auto frame(double seconds, float rain = 1, float snow = 0, Vec2 wind = {.8f, -.2f},
               bool enhanced = true) {
        return weather.update(mesh, enhanced, camera, 1.78f, seconds, rain, snow, wind);
    }
};

TEST_CASE("Precipitation: persistent map positions, wind, pause and teleport") {
    Scene scene;
    const auto start = scene.frame(0);
    REQUIRE(start.size() > 40);
    const std::vector<PrecipitationParticle> first(start.begin(), start.end());
    scene.camera.yaw = .07f;
    scene.camera.position.x += 5;
    const auto paused = scene.frame(0);
    std::size_t shared = 0;
    for (const auto& p : first) {
        if (std::ranges::any_of(
                paused, [&](const auto& q) { return p.position == q.position && p.velocity == q.velocity; }))
            ++shared;
    }
    CHECK(shared * 4 > first.size() * 3);
    scene.camera = eye();
    const auto moved = scene.frame(1. / 60);
    REQUIRE(moved.size() > 40);
    bool plausible = true;
    float low = 0, high = 0;
    std::size_t continued = 0;
    for (const auto& p : moved) {
        plausible = plausible && p.alpha > 0 && p.alpha <= 1 && p.radius > 0 && p.position.z >= 0;
        if (p.kind != Kind::Rain)
            continue;
        plausible = plausible && p.velocity.x > 0 && p.velocity.z < 0;
        low = std::min(low, p.velocity.y);
        high = std::max(high, p.velocity.y);
        const Vec3 before = p.position - p.velocity / 60.f;
        if (std::ranges::any_of(first,
                                [&](const auto& q) { return glm::distance(before, q.position) < .1f; }))
            ++continued;
    }
    CHECK(plausible);
    CHECK(high - low > 3);
    CHECK(continued * 2 > first.size());
    scene.camera.position = {17400, -9700, 2450};
    const auto away = scene.frame(.05);
    REQUIRE_FALSE(away.empty());
    CHECK(std::ranges::all_of(
        away, [&](const auto& p) { return glm::distance(scene.camera.position, p.position) < 1600; }));
    scene.weather.reset();
    CHECK(scene.frame(4, 0, 0).empty());
}

TEST_CASE("Precipitation: roofs shelter both rain and snow, nearby walls hide the lee side") {
    Scene scene;
    rectangle(scene.mesh, {-1800, -1800, 350}, {3600, 0, 0}, {0, 3600, 0});
    scene.mesh.batches.back().texture = "#architecture";
    CHECK_FALSE(scene.frame(0, 1, 0, {}, false).empty());
    for (int tick = 1; tick <= 20; ++tick)
        CHECK(scene.frame(tick * .1, 1, tick < 8 ? 0.f : 1.f).empty());
    scene.mesh = plane();
    rectangle(scene.mesh, {155, -1600, 0}, {0, 3200, 0}, {0, 0, 1800});
    scene.weather.reset();
    std::size_t seen = 0;
    for (int tick = 0; tick < 27; ++tick) {
        const auto drops = scene.frame(tick * .04);
        seen += drops.size();
        CHECK(std::ranges::none_of(drops, [](const auto& p) { return p.position.x > 155.01f; }));
    }
    CHECK(seen > 0);
}

TEST_CASE("Precipitation: nearest swept impacts choose the roof, soil or water") {
    for (int layer = 0; layer < 3; ++layer) {
        CAPTURE(layer);
        Scene scene;
        scene.mesh = plane(layer != 0);
        if (layer == 2)
            rectangle(scene.mesh, {-1600, -1600, 28}, {3200, 0, 0}, {0, 3200, 0});
        scene.camera.pitch = -.41f;
        std::size_t solid = 0, rings = 0;
        bool clear = true;
        for (int tick = 0; tick < 28; ++tick) {
            const auto wet = scene.frame(.037 * tick);
            for (const auto& p : wet) {
                clear = clear && p.position.z >= (layer == 2 ? 27.99f : -.01f);
                if (p.kind == Kind::Splash)
                    ++solid;
                if (p.kind == Kind::Ripple) {
                    ++rings;
                    clear = clear && p.position.z < 2 && p.normal.z > .99f && p.radius > 0;
                }
            }
        }
        CHECK(clear);
        CHECK((solid > 0) == (layer != 1));
        CHECK((rings > 0) == (layer == 1));
        CHECK(scene.frame(5, 0, 0).empty());
    }
}

TEST_CASE("Precipitation: snow builds and clears smoothly without rain impacts") {
    Scene scene;
    CHECK(scene.frame(0, 0, 0).empty());
    const auto early = scene.frame(.06, 0, 1).size();
    for (int i = 2; i <= 20; ++i)
        (void)scene.frame(.06 * i, 0, 1);
    const auto snow = scene.frame(1.3, 0, 1);
    REQUIRE(snow.size() > 40);
    CHECK(early < snow.size());
    CHECK(std::ranges::all_of(snow, [](const PrecipitationParticle& p) {
        return p.kind == Kind::Snow && p.velocity.z < 0 && p.velocity.z > -250 && std::isfinite(p.angle);
    }));
    const auto thaw = scene.frame(1.36, 0, 0);
    CHECK_FALSE(thaw.empty());
    for (int i = 1; i <= 20; ++i)
        (void)scene.frame(1.36 + i * .065, 0, 0);
    CHECK(scene.frame(2.7, 0, 0).empty());
}

TEST_CASE("Precipitation: a water ring stays at its impact, grows and fades through a shower") {
    Scene scene;
    scene.mesh = plane(true);
    scene.camera.pitch = -.4f;
    (void)scene.frame(0);
    const auto drops = scene.frame(.125);
    const auto first = std::ranges::find(drops, Kind::Ripple, &PrecipitationParticle::kind);
    REQUIRE(first != drops.end());
    const auto ring = *first;
    const auto paused = scene.frame(.125);
    const auto still = std::ranges::find(paused, ring.position, &PrecipitationParticle::position);
    REQUIRE(still != paused.end());
    CHECK(still->radius == ring.radius);
    CHECK(still->alpha == ring.alpha);
    const auto later = scene.frame(.2, 0, 1);
    const auto next = std::ranges::find(later, ring.position, &PrecipitationParticle::position);
    REQUIRE(next != later.end());
    CHECK(next->radius > ring.radius);
    CHECK(next->alpha < ring.alpha);
    for (int i = 1; i <= 12; ++i)
        (void)scene.frame(.2 + i * .1, 0, 1);
    const auto snow = scene.frame(1.5, 0, 1);
    REQUIRE_FALSE(snow.empty());
    CHECK(std::ranges::all_of(snow, [](const auto& p) { return p.kind == Kind::Snow; }));
}

TEST_CASE("Precipitation: visibility changes leave the flight and impacts untouched") {
    Scene a, b;
    for (int i = 0; i < 60; ++i) {
        b.camera.yaw = std::sin(.34f * i);
        (void)a.frame(i / 60., 1, .31f);
        (void)b.frame(i / 60., 1, .31f);
    }
    b.camera = a.camera;
    const auto first = a.frame(1, 1, .31f);
    const auto last = b.frame(1, 1, .31f);
    REQUIRE_FALSE(first.empty());
    CHECK(std::ranges::equal(first, last, [](const auto& p, const auto& q) {
        return p.position == q.position && p.kind == q.kind && p.angle == q.angle && p.alpha == q.alpha;
    }));
    CHECK(std::ranges::any_of(first, [](const auto& p) { return p.kind == Kind::Rain; }));
    CHECK(std::ranges::any_of(first, [](const auto& p) { return p.kind == Kind::Snow; }));
}

TEST_CASE("Precipitation: sloping ground determines the impact normal") {
    Scene scene;
    scene.mesh = {};
    rectangle(scene.mesh, {-1800, -1800, -180}, {3600, 0, 360}, {0, 3600, 0});
    scene.camera.pitch = -.35f;
    std::size_t hitCount = 0;
    bool valid = true;
    for (int i = 0; i < 31; ++i)
        for (const auto& p : scene.frame(i * .04)) {
            valid = valid && p.position.z >= .1f * p.position.x - .01f;
            if (p.kind == Kind::Splash) {
                ++hitCount;
                valid = valid && p.normal.z > .98f && p.normal.x < -.09f;
            }
        }
    CHECK(valid);
    CHECK(hitCount > 0);
}

TEST_CASE("Precipitation: runoff starts at the low eave, persists and rebounds after rain") {
    for (int roof = 0; roof < 3; ++roof) {
        CAPTURE(roof);
        Scene scene;
        scene.camera.pitch = -.04f;
        rectangle(scene.mesh, {320, -180, 191}, {0, 360, 0}, {190, 0, 108});
        if (roof == 1)
            std::ranges::reverse(scene.mesh.batches.back().indices);
        if (roof == 2) {
            rectangle(scene.mesh, {300, -180, 185}, {0, 360, 0}, {16, 0, 0});
            scene.mesh.batches.back().texture = "#architecture";
        }
        bool delayed = true, outside = true, falling = false, bouncing = false;
        for (int tick = 0; tick < 300; ++tick) {
            const auto time = tick * .04;
            const auto particles = scene.frame(time, time < 4 ? 1.f : 0.f, 0, {});
            for (const auto& p : particles) {
                // Ordinary rain is already near terminal velocity. Water
                // leaving a roof starts almost at rest and accelerates.
                if (p.kind == Kind::Rain && p.velocity.z > -690) {
                    delayed = delayed && time > .24;
                    outside = outside && p.position.x < (roof == 2 ? 300 : 320) && p.position.x > 266 &&
                              p.position.z <= 192;
                    falling = falling || (time > 5 && p.velocity.z < -140);
                }
                if (time > 5 && p.kind == Kind::Splash && p.position.x < 320 && p.velocity.z > 0)
                    bouncing = true;
            }
        }
        CHECK(delayed);
        CHECK(outside);
        CHECK(falling);
        CHECK(bouncing);
        CHECK(scene.frame(12, 0, 0).empty());
    }
}

TEST_CASE("Precipitation: no runoff from a ridge, a small ornament, or a sheltered eave") {
    Scene scene;
    // A high horizontal ridge, with only one lower corner.
    rectangle(scene.mesh, {265, -175, 184}, {0, 350, 0}, {155, 0, -75});
    scene.mesh.batches.back().indices.resize(3);
    rectangle(scene.mesh, {240, -8, 165}, {0, 16, 0}, {18, 0, 6});
    rectangle(scene.mesh, {366, -180, 191}, {0, 360, 0}, {190, 0, 108});
    rectangle(scene.mesh, {330, -260, 380}, {270, 0, 0}, {0, 520, 0});
    bool dry = true;
    for (int tick = 0; tick < 80; ++tick)
        for (const auto& p : scene.frame(tick * .075, tick < 45 ? 1.f : 0.f, 0, {}))
            dry = dry && !(p.kind == Kind::Rain && p.velocity.z > -690);
    CHECK(dry);
}

#if defined(__APPLE__)
TEST_CASE("Metal: precipitation responds to lightning and softens in fog" *
          doctest::skip(test::environment("MM6R_TEST_METAL") != "1")) {
    auto platform = platform::Platform::create();
    REQUIRE(platform.ok());
    auto window = platform::Window::create({.title = "mm6r", .size = {640, 360}, .hidden = true});
    REQUIRE(window.ok());
    auto renderer = Renderer::create(*window.value());
    REQUIRE(renderer.ok());
    auto pass = PrecipitationPass::create();
    REQUIRE(pass.ok());
    Scene scene;
    scene.mesh = plane(true);
    scene.camera.pitch = -.32f;
    for (int i = 0; i < 20; ++i)
        (void)scene.frame(i / 30., .7f, .3f);
    const auto particles = scene.frame(.7, .7f, .3f);
    REQUIRE_FALSE(particles.empty());
    const auto view = scene.camera.view();
    const auto projection = scene.camera.projection(16.f / 9, bgfx::getCaps()->homogeneousDepth);
    assets::Atmosphere air{.sun = {0, 0, -.6f}, .moon = {.8f, 0, .6f}, .moonLit = 1, .active = true};
    const auto sample = [&](std::span<const PrecipitationParticle> visible, float z = 1.f) {
        std::optional<core::Image> image;
        Renderer::captureScene();
        for (int i = 0; i < 12 && !image; ++i) {
            renderer.value()->beginFrame(0x000000ff);
            bgfx::setViewClear(kWorldView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x000000ff, z, 0);
            bgfx::setViewTransform(kWorldView, glm::value_ptr(view), glm::value_ptr(projection));
            pass.value()->draw(scene.camera, visible, air);
            Renderer::endFrame();
            image = Renderer::takeScene();
        }
        REQUIRE(image.has_value());
        long long energy = 0;
        for (auto pixel : image->pixels())
            energy += pixel.r + pixel.g + pixel.b;
        return energy;
    };
    CHECK(sample({}) == 0);
    CHECK(sample(particles, 0) == 0);
    const auto moon = sample(particles);
    CHECK(moon > 0);
    CHECK(sample(particles) == moon);
    air.weather.w = 1;
    CHECK(sample(particles) < moon);
    air.weather.w = 0;
    air.events.x = 1;
    CHECK(sample(particles) > moon);
    air.events.x = 0;
    air.sun = {.6f, 0, .8f};
    air.moon = {0, 0, -1};
    air.moonLit = 0;
    const auto day = sample(particles);
    CHECK(day > moon);
    air.moon = air.sun;
    CHECK(sample(particles) < day);
}
#endif
} // namespace
