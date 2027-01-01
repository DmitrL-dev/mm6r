#include "mm6r/app/rainfall.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>

#include "../../../src/app/local_weather.h"

using mm6r::Vec2;
using mm6r::app::raindrops;
using mm6r::app::wetness;

TEST_CASE("Portrait blink: one delayed response per visible peak on the weather clock") {
    mm6r::assets::Atmosphere air;
    air.active = true;
    air.events.x = 1;
    // The four starting faces. Compare at the original 128 ticks per second.
    constexpr std::array<unsigned, 4> faces{0, 11, 9, 7};
    std::array<mm6r::app::PortraitBlink, 4> eyes{};
    std::array<int, 4> first{}, count{};
    for (int tick = -8; tick < 64; ++tick) {
        const double now = 100 + tick / 128.;
        air.flashAge = .105f + tick / 128.f;
        for (unsigned i = 0; i < eyes.size(); ++i) {
            const unsigned identity = faces[i] + 13 * i;
            const bool closed = eyes[i].closed(now, air, identity);
            REQUIRE(eyes[i].closed(now, air, identity) == closed); // redraw while paused
            if (closed) {
                if (count[i] == 0)
                    first[i] = tick;
                CHECK(tick == first[i] + count[i]);
                ++count[i];
            }
        }
    }
    for (unsigned i = 0; i < eyes.size(); ++i) {
        CHECK(count[i] == 16);
        CHECK(first[i] >= 8);
        CHECK(first[i] <= 13);
        if (i)
            CHECK(first[i] != first[i - 1]);
    }
}

TEST_CASE("Portrait blink: the street must see the peak before the lids can close") {
    mm6r::app::PortraitBlink eye;
    mm6r::assets::Atmosphere air;
    air.active = true;
    air.events.x = 1;
    air.flashAge = .07f;
    CHECK_FALSE(eye.closed(40, air, 0));
    air.flashAge = .11f;
    SUBCASE("ordinary changes of light") {
        air.flashAge = -1;
    }
    SUBCASE("dim strike") {
        air.events.x = .2f;
    }
    SUBCASE("strike behind the party") {
        air.facing = {-1, 0};
    }
    SUBCASE("under a roof") {
        air.exposure = 0;
    }
    SUBCASE("classic display") {
        air.active = false;
    }
    SUBCASE("new map") {
        eye = {};
    }
    SUBCASE("fast travel") {
        CHECK_FALSE(eye.closed(400, air, 0));
    }
    CHECK_FALSE(eye.closed(40.04, air, 0));
    air.flashAge = .21f;
    air.active = true;
    air.exposure = air.events.x = 1;
    air.facing = {1, 0};
    CHECK_FALSE(eye.closed(40.14, air, 0));
}

TEST_CASE("raindrops: as many streaks as the rain is hard, over the view, falling") {
    const Vec2 view(1280.0f, 688.0f);
    const auto hard = raindrops(5.0, 0.0f, 0.0f, 0.9f, view, 1.0f, 0.0f);
    const auto light = raindrops(5.0, 0.0f, 0.0f, 0.9f, view, 0.25f, 0.0f);
    CHECK(hard.size() > 300);
    CHECK(light.size() < hard.size() / 2);
    CHECK(raindrops(5.0, 0.0f, 0.0f, 0.9f, view, 0.0f, 0.0f).empty());
    CHECK(raindrops(5.0, 0.0f, 0.0f, 0.9f, Vec2(0.0f), 1.0f, 0.0f).empty());
    for (const auto& drop : hard) {
        CHECK(drop.size.y > drop.size.x * 4.0f); // streaks
        CHECK(drop.position.x >= 0.0f);
        CHECK(drop.position.x < view.x);
        CHECK(drop.position.y >= -drop.size.y);
        CHECK(drop.position.y <= view.y);
    }
    // A moment later most are lower, and the wind carries them aside.
    const auto now = raindrops(5.0, 0.0f, 0.0f, 0.9f, view, 1.0f, 1.0f);
    const auto later = raindrops(5.02, 0.0f, 0.0f, 0.9f, view, 1.0f, 1.0f);
    std::size_t lower = 0;
    std::size_t right = 0;
    for (std::size_t i = 0; i < std::min(now.size(), later.size()); ++i) {
        lower += later[i].position.y > now[i].position.y ? 1 : 0;
        right += later[i].position.x > now[i].position.x ? 1 : 0;
    }
    CHECK(lower > now.size() / 2);
    CHECK(right > now.size() / 2);
}

TEST_CASE("wetness: the ground wets under the rain in minutes and dries in about an hour") {
    constexpr double kGameMinute = 2.0; // seconds of the game's run
    float wet = 0.0f;
    wet = wetness(wet, 1.0f, 10.0 * kGameMinute);
    CHECK(wet > 0.5f);
    CHECK(wet <= 1.0f);
    const float soaked = wetness(0.0f, 1.0f, 600.0 * kGameMinute);
    CHECK(soaked == doctest::Approx(1.0f).epsilon(0.01));
    const float later = wetness(soaked, 0.0f, 10.0 * kGameMinute);
    CHECK(later > 0.7f);
    CHECK(wetness(soaked, 0.0f, 180.0 * kGameMinute) < 0.1f);
    // Light rain wets it less.
    CHECK(wetness(0.0f, 0.3f, 600.0 * kGameMinute) == doctest::Approx(0.3f).epsilon(0.02));
}
