#include "mm6r/assets/fire_light.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <optional>
#include <vector>

using mm6r::Vec3;
using mm6r::assets::FireLight;

TEST_CASE("fireFlicker stays within its range, changes smoothly and differs by seed") {
    float lowest = 10.0f;
    float highest = 0.0f;
    float largestStep = 0.0f;
    float previous = mm6r::assets::fireFlicker(0.0, 3.0f);
    bool differs = false;
    for (int i = 1; i < 6000; ++i) {
        const double seconds = i / 600.0; // 10 s at 600 a second
        const float now = mm6r::assets::fireFlicker(seconds, 3.0f);
        lowest = std::min(lowest, now);
        highest = std::max(highest, now);
        largestStep = std::max(largestStep, std::abs(now - previous));
        previous = now;
        differs = differs || std::abs(now - mm6r::assets::fireFlicker(seconds, 11.0f)) > 0.05f;
    }
    CHECK(lowest >= mm6r::assets::kFlickerLow - 1e-4f);
    CHECK(highest <= mm6r::assets::kFlickerHigh + 1e-4f);
    // It does flicker, over most of its range.
    CHECK(highest - lowest > 0.6f * (mm6r::assets::kFlickerHigh - mm6r::assets::kFlickerLow));
    // Smoothly: no jump between frames.
    CHECK(largestStep < 0.02f);
    CHECK(differs);
}

TEST_CASE("fireLightAt: falls off to nothing at the radius, by how a face turns, half on a sprite") {
    const std::array<FireLight, 1> lights{
        {{.position = Vec3(0.0f, 0.0f, 0.0f), .radius = 100.0f, .colour = Vec3(1.0f, 0.5f, 0.25f)}}};
    // A wall facing the fire straight, 50 away: a quarter.
    const Vec3 facing = mm6r::assets::fireLightAt(Vec3(50.0f, 0.0f, 0.0f), Vec3(-2.0f, 0.0f, 0.0f), lights);
    CHECK(facing.x == doctest::Approx(0.25f));
    CHECK(facing.y == doctest::Approx(0.125f));
    // Turned away: none; at the radius: none.
    CHECK(mm6r::assets::fireLightAt(Vec3(50.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f), lights).x == 0.0f);
    CHECK(mm6r::assets::fireLightAt(Vec3(100.0f, 0.0f, 0.0f), Vec3(-1.0f, 0.0f, 0.0f), lights).x == 0.0f);
    // At 60 degrees: half of facing.
    const float c = std::cos(1.0471976f);
    const Vec3 slanted =
        mm6r::assets::fireLightAt(Vec3(50.0f, 0.0f, 0.0f), Vec3(-c, std::sin(1.0471976f), 0.0f), lights);
    CHECK(slanted.x == doctest::Approx(0.125f));
    // A sprite: half.
    CHECK(mm6r::assets::fireLightAt(Vec3(50.0f, 0.0f, 0.0f), Vec3(0.0f), lights).x ==
          doctest::Approx(0.125f));
}

TEST_CASE("windowLights: by night the lamps that burn, each at its own window, and none by day") {
    using mm6r::assets::windowLamp;
    using mm6r::assets::windowLights;
    using mm6r::assets::WindowOpening;
    constexpr float kNight = -0.3f;
    constexpr float kNoon = 0.9f;
    std::vector<WindowOpening> street;
    for (int i = 0; i < 24; ++i) {
        street.push_back({Vec3(128.0f * static_cast<float>(i), 0.0f, 160.0f), Vec3(0.0f, -1.0f, 0.0f)});
    }
    // People sit behind the first window. The third room is empty.
    const float lamp = windowLamp(street[0], kNight, 0.0f);
    CHECK(lamp > 0.3f);
    CHECK(windowLamp(street[2], kNight, 0.0f) == 0.0f);
    // At dusk the lamp comes up slowly, and then it only flutters a little.
    const float dusk = windowLamp(street[0], 0.02f, 0.0f);
    CHECK(dusk > 0.0f);
    CHECK(dusk < lamp);
    for (int i = 0; i < 40; ++i) {
        const float now = windowLamp(street[0], kNight, 0.13f * static_cast<float>(i));
        CHECK(std::abs(now - lamp) < 0.08f * lamp);
    }

    CHECK(windowLights(street, kNoon, 5.0f).empty());
    const auto lights = windowLights(street, kNight, 5.0f);
    REQUIRE(!lights.empty());
    CHECK(lights.size() < street.size());
    CHECK(lights.front().position == street.front().centre);
    for (const auto& light : lights) {
        CHECK(light.outward == Vec3(0.0f, -1.0f, 0.0f));
        CHECK(light.radius == mm6r::assets::kWindowReach);
        CHECK(light.sector == 0);
        // The warm light of a flame, seen through old glass.
        CHECK(light.colour.x > light.colour.y);
        CHECK(light.colour.y > light.colour.z);
        CHECK(light.position != street[2].centre);
    }
}

TEST_CASE("fireLightAt: a window lights what lies in front of it and nothing of its own wall") {
    FireLight pane;
    pane.position = Vec3(0.0f, 0.0f, 160.0f);
    pane.radius = mm6r::assets::kWindowReach;
    pane.colour = Vec3(1.0f);
    pane.outward = Vec3(0.0f, -1.0f, 0.0f);
    const std::array window{pane};
    const auto on = [&](Vec3 point, Vec3 normal) {
        return mm6r::assets::fireLightAt(point, normal, window).x;
    };
    const Vec3 up(0.0f, 0.0f, 1.0f);
    const Vec3 towards(0.0f, 1.0f, 0.0f);
    // Close to the glass all of it arrives, and less with each step away.
    float last = on(Vec3(0.0f, -5.0f, 160.0f), towards);
    CHECK(last > 0.95f);
    CHECK(last <= 1.0f);
    for (const float away : {40.0f, 90.0f, 160.0f, 260.0f, 400.0f}) {
        const float now = on(Vec3(0.0f, -away, 160.0f), towards);
        CHECK(now > 0.0f);
        CHECK(now < last);
        last = now;
    }
    CHECK(on(Vec3(0.0f, -mm6r::assets::kWindowReach, 160.0f), towards) == 0.0f);
    // The street in front and a passer-by are lit.
    const float street = on(Vec3(0.0f, -100.0f, 20.0f), up);
    CHECK(street > 0.03f);
    CHECK(on(Vec3(0.0f, -100.0f, 80.0f), Vec3(0.0f)) > street);
    // It falls off to the sides. A back turned to it stays dark.
    CHECK(on(Vec3(220.0f, -100.0f, 20.0f), up) < 0.5f * street);
    CHECK(on(Vec3(0.0f, -100.0f, 80.0f), -towards) == 0.0f);
    // Neither the wall around the glass nor anything behind it.
    CHECK(on(Vec3(90.0f, 0.0f, 120.0f), -towards) == 0.0f);
    CHECK(on(Vec3(0.0f, 60.0f, 20.0f), up) == 0.0f);
}

TEST_CASE("fireLightAt: a large pane of a room carries farther than a small one of the street") {
    using mm6r::assets::Pane;
    const auto from = [](Pane kind, float away) {
        FireLight pane;
        pane.position = Vec3(0.0f, 0.0f, 191.0f);
        pane.radius = 1200.0f;
        pane.colour = Vec3(1.0f);
        pane.outward = Vec3(1.0f, 0.0f, 0.0f);
        pane.pane = kind;
        const std::array window{pane};
        const Vec3 point(away, 0.0f, 191.0f);
        return mm6r::assets::fireLightAt(point, Vec3(-1.0f, 0.0f, 0.0f), window).x;
    };
    for (const float away : {120.0f, 300.0f, 600.0f}) {
        CHECK(from(Pane::Room, away) > from(Pane::Street, away));
        CHECK(from(Pane::Rose, away) > from(Pane::Street, away));
    }
    // Against the glass their size makes no difference.
    CHECK(from(Pane::Room, 2.0f) == doctest::Approx(from(Pane::Street, 2.0f)).epsilon(0.05));
}

TEST_CASE("nearestFireLights takes the nearest of the flagged sectors") {
    const std::vector<FireLight> lights{{.position = Vec3(300.0f, 0.0f, 0.0f), .radius = 1.0f, .sector = 1},
                                        {.position = Vec3(100.0f, 0.0f, 0.0f), .radius = 2.0f, .sector = 2},
                                        {.position = Vec3(200.0f, 0.0f, 0.0f), .radius = 3.0f, .sector = 1},
                                        {.position = Vec3(50.0f, 0.0f, 0.0f), .radius = 4.0f, .sector = 0}};
    const auto all = mm6r::assets::nearestFireLights(lights, {}, Vec3(0.0f), 3);
    REQUIRE(all.size() == 3);
    CHECK(all[0].radius == 4.0f);
    CHECK(all[1].radius == 2.0f);
    CHECK(all[2].radius == 3.0f);
    const auto flagged = mm6r::assets::nearestFireLights(lights, {false, true, false}, Vec3(0.0f), 8);
    REQUIRE(flagged.size() == 3);
    CHECK(flagged[0].radius == 4.0f);
    CHECK(flagged[1].radius == 3.0f);
    CHECK(flagged[2].radius == 1.0f);
}

TEST_CASE("nearestFireLights fades the farthest taken toward the nearest left out") {
    const Vec3 white(1.0f);
    const std::vector<FireLight> lights{{.position = Vec3(100.0f, 0.0f, 0.0f), .colour = white},
                                        {.position = Vec3(290.0f, 0.0f, 0.0f), .colour = white},
                                        {.position = Vec3(300.0f, 0.0f, 0.0f), .colour = white}};
    const auto two = mm6r::assets::nearestFireLights(lights, {}, Vec3(0.0f), 2);
    REQUIRE(two.size() == 2);
    // The nearest far from the one left out: whole.
    CHECK(two[0].colour.x == doctest::Approx(1.0f));
    // 10 nearer than it, of a fade over 75: almost dark.
    CHECK(two[1].colour.x == doctest::Approx(10.0f / 75.0f));
    // None left out: none fades.
    const auto all = mm6r::assets::nearestFireLights(lights, {}, Vec3(0.0f), 3);
    CHECK(all[2].colour.x == doctest::Approx(1.0f));
}

TEST_CASE("objectFireLight: whole in flight; a burst flares and dies with its life") {
    const mm6r::assets::ObjectLight kind{.object = 1050, .light = 1000.0f, .strength = 2.0f};
    const auto flying = mm6r::assets::objectFireLight(kind, Vec3(1.0f, 2.0f, 3.0f), std::nullopt, 1.0f);
    CHECK(flying.position == Vec3(1.0f, 2.0f, 3.0f));
    CHECK(flying.radius == doctest::Approx(1000.0f));
    CHECK(flying.colour.x == doctest::Approx(2.0f * mm6r::assets::kFireColour.x));
    const auto start = mm6r::assets::objectFireLight(kind, Vec3(0.0f), 1.0f, 1.0f);
    CHECK(start.radius == doctest::Approx(1000.0f));
    CHECK(start.colour.y == doctest::Approx(2.0f * mm6r::assets::kFireColour.y));
    const auto half = mm6r::assets::objectFireLight(kind, Vec3(0.0f), 0.5f, 0.9f);
    CHECK(half.radius == doctest::Approx(750.0f));
    CHECK(half.colour.x == doctest::Approx(2.0f * 0.5f * 0.9f * mm6r::assets::kFireColour.x));
    const auto end = mm6r::assets::objectFireLight(kind, Vec3(0.0f), 0.0f, 1.0f);
    CHECK(end.colour.x == doctest::Approx(0.0f));
}

TEST_CASE("burstRadius swells from the ball's size to grow times it, fast at first") {
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, 0.0f) == doctest::Approx(55.0f));
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, 1.0f) == doctest::Approx(110.0f));
    // Past its life, or before it, no larger nor smaller.
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, 1.5f) == doctest::Approx(110.0f));
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, -0.5f) == doctest::Approx(55.0f));
    // More than half its swelling in the first quarter of its life.
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, 0.25f) > 55.0f + 27.5f);
    float last = 0.0f;
    for (int i = 0; i <= 20; ++i) {
        const float now = mm6r::assets::burstRadius(55.0f, 2.0f, static_cast<float>(i) / 20.0f);
        CHECK(now >= last);
        last = now;
    }
}

TEST_CASE("lightInView: a light seen, or its reach, unless behind the eye or off a side") {
    const Vec3 eye(0.0f);
    const Vec3 forward(1.0f, 0.0f, 0.0f);
    const Vec3 right(0.0f, -1.0f, 0.0f);
    const Vec3 up(0.0f, 0.0f, 1.0f);
    const auto seen = [&](Vec3 at, float radius) {
        return mm6r::assets::lightInView({.position = at, .radius = radius}, eye, forward, right, up, 1.0f,
                                         0.75f);
    };
    CHECK(seen(Vec3(500.0f, 0.0f, 0.0f), 10.0f));
    // Behind the eye: only if its reach comes forward past it.
    CHECK_FALSE(seen(Vec3(-500.0f, 0.0f, 0.0f), 100.0f));
    CHECK(seen(Vec3(-50.0f, 0.0f, 0.0f), 100.0f));
    // Off to the right, past the 45 degree side: seen by its reach only.
    CHECK_FALSE(seen(Vec3(100.0f, -300.0f, 0.0f), 100.0f));
    CHECK(seen(Vec3(100.0f, -300.0f, 0.0f), 200.0f));
    // Above, past the side going up 0.75 a unit ahead.
    CHECK_FALSE(seen(Vec3(100.0f, 0.0f, 200.0f), 50.0f));
    CHECK(seen(Vec3(100.0f, 0.0f, 200.0f), 120.0f));
}
