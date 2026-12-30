#include "mm6r/assets/atmosphere.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
using namespace mm6r::assets;
using mm6r::Vec3;

TEST_CASE("Weather events follow the climate, not the view or the map load time") {
    SkyConditions sky;
    sky.sun = {0.96f, 0, 0.28f};
    sky.cover = 0.8f;
    sky.rain = 0.28f;
    sky.seconds = 16543210.5;
    const auto shower = atmosphere(sky);
    CHECK(shower.active);
    CHECK(shower.events.w > 0.1f);
    CHECK(shower.weather.x > 0);
    CHECK(shower.weather.x <= 1);
    CHECK(shower.weather.y == 0);
    CHECK(shower.weather.z == 0);
    CHECK(shower.events.z == 0);
    sky.yaw = std::numbers::pi_v<float> * 0.5f;
    CHECK(atmosphere(sky).facing.y == doctest::Approx(1));
    CHECK(atmosphere(sky).events == shower.events);
    sky.sun = {0, 0, 1};
    CHECK(atmosphere(sky).events.w == 0);
    sky.cold = 1;
    sky.snow = 1;
    sky.rain = 1;
    CHECK(atmosphere(sky).weather.x == 0);
    CHECK(atmosphere(sky).weather.y == 1);
    CHECK(atmosphere(sky).events.x == 0);
    CHECK(atmosphere(sky).events.w == 0);
    sky = {};
    sky.arid = 1;
    CHECK(atmosphere(sky).weather.z == 0);
    sky.wind = 1;
    CHECK(atmosphere(sky).weather.z > 0.5f);
    sky.wet = 1;
    CHECK(atmosphere(sky).weather.z == 0);
    sky = {};
    sky.cold = 1;
    CHECK(atmosphere(sky).events.z == 0);
    sky.sun = {0, 0, -1};
    float peak = 0;
    for (int i = 0; i < 60; ++i) {
        sky.seconds += 300;
        peak = std::max(peak, atmosphere(sky).events.z);
    }
    CHECK(peak > 0.4f);
    sky.cover = 1;
    CHECK(atmosphere(sky).events.z == 0);
}

TEST_CASE("A wind reversal brings a lull to the gauge, airborne dust and drying") {
    SkyConditions sky;
    sky.arid = 1;
    sky.wind = 1;
    sky.seconds = 4321.5;
    const auto strong = atmosphere(sky);
    CHECK(strong.wind == doctest::Approx(1));
    CHECK(strong.weather.z > 0.5f);

    // Halfway between two unit headings, the direction may be shorter.
    sky.direction = {0.3f, 0.4f};
    const auto lull = atmosphere(sky);
    CHECK(lull.wind == doctest::Approx(0.5f));
    CHECK(lull.wind == doctest::Approx(glm::length(lull.airflow)));
    sky.yaw = std::numbers::pi_v<float>;
    const auto turned = atmosphere(sky);
    CHECK(turned.airflow == lull.airflow);
    CHECK(turned.wind == lull.wind);
    CHECK(turned.weather == lull.weather);
    CHECK(turned.temperature == lull.temperature);

    sky.direction = {0, 0};
    const auto calm = atmosphere(sky);
    CHECK(calm.wind == 0);
    CHECK(calm.weather.z == 0);
    for (bool skin : {false, true}) {
        const auto remaining = [skin](const Atmosphere& air) { return surfaceMoisture(1, air, 10, 1, skin); };
        CHECK(remaining(strong) < remaining(lull));
        CHECK(remaining(lull) < remaining(calm));
    }
}

TEST_CASE("A storm has separated, continuous flashes at stable bearings") {
    SkyConditions sky;
    sky.cover = sky.rain = 1;
    sky.seed = 39346;
    double last = -100;
    float bearing = 0, previous = 0;
    int strikes = 0;
    for (int i = 0; i < 12000; ++i) {
        sky.seconds = static_cast<double>(i) * 0.02 + 21055442.0;
        const auto event = atmosphere(sky).events;
        if (event.x > 0) {
            if (previous == 0) {
                ++strikes;
                CHECK(sky.seconds - last >= 25.0);
                last = sky.seconds;
                bearing = event.y;
            }
            CHECK(event.y == bearing);
            CHECK(event.x <= 1);
            CHECK(std::abs(event.x - previous) < 0.36f);
            CHECK(atmosphere(sky).events == event);
        }
        previous = event.x;
    }
    CHECK(strikes > 2);
    CHECK(strikes <= 10);
}

TEST_CASE("Only an eclipse above the correct horizon changes the light") {
    const Vec3 up(0, 0, 1), side(1, 0, 0);
    CHECK(solarEclipse(up, up) == 1);
    CHECK(solarEclipse(-up, -up) == 0);
    CHECK(solarEclipse(up, side) == 0);
    CHECK(lunarEclipse(-up, up) == 1);
    CHECK(lunarEclipse(up, -up) == 0);
    CHECK(lunarEclipse(-up, side) == 0);
    CHECK(solarEclipse(up, Vec3(0.024f, 0, 1)) == doctest::Approx(0.5f));
}

TEST_CASE("A fixed forecast evolves continuously and preserves humidity after the shower") {
    SkyConditions c;
    c.sun = {0.8f, 0, 0.6f};
    c.cover = 0.85f;
    c.wind = 0.6f;
    c.rain = 0.45f;
    c.seed = 57;
    c.seconds = 18000.25;
    const auto start = atmosphere(c);
    auto last = start;
    for (int i = 0; i < 300; ++i) {
        c.seconds += 1.0 / 60;
        auto next = atmosphere(c);
        CHECK(std::abs(next.temperature - last.temperature) < 0.02f);
        CHECK(std::abs(next.humidity - last.humidity) < 0.01f);
        CHECK(std::abs(next.wind - last.wind) < 0.02f);
        CHECK(next.dewPoint <= next.temperature);
        CHECK(std::abs(next.weather.x - last.weather.x) < 0.01f);
        last = next;
    }
    CHECK(last.temperature != start.temperature);
    CHECK(last.humidity != start.humidity);
    CHECK(last.airflow != start.airflow);
    CHECK(last.cover != start.cover);
    CHECK(last.weather.x != start.weather.x);
    const float damp = surfaceMoisture(0, start, 6.0, 1, true);
    REQUIRE(damp > 0.1f);
    CHECK(surfaceMoisture(damp, start, 0, 0, true) == damp);
    CHECK(surfaceMoisture(0, start, 30, 0, true) == 0);
    const auto underRoof = surfaceMoisture(damp, start, 1, 0, true);
    CHECK(underRoof > 0);
    CHECK(underRoof < damp);
    CHECK(surfaceMoisture(underRoof, start, 2, 0, true) ==
          doctest::Approx(surfaceMoisture(damp, start, 3, 0, true)));
    c.rain = 0;
    c.cover = 0.1f;
    c.arid = 1;
    c.season = 1;
    const auto hot = atmosphere(c);
    CHECK(hot.heat > 0);
    CHECK(surfaceMoisture(damp, hot, 5.0, 1, true) < surfaceMoisture(damp, start, 5.0, 0, true));
    c.arid = 0;
    c.cold = c.cover = 1;
    c.season = -1;
    const auto blizzard = atmosphere(c);
    CHECK(blizzard.frost > 0);
    CHECK(blizzard.weather.y > 0);
    CHECK(blizzard.temperature < 0);
    CHECK(blizzard.heat == 0);
}
} // namespace
