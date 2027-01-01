#include "mm6r/ui/painter.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <numbers>

using mm6r::assets::Atmosphere;
using mm6r::ui::portraitLight;

TEST_CASE("Outdoor light is scoped to the party and hireling face images") {
    Atmosphere sky;
    CHECK_FALSE(portraitLight("party.0.face", sky));
    sky.active = true;
    for (const auto* key : {"party.0.frame", "party.0.buff.attack", "party.3.gem", "creation.1.face",
                            "party.4.face", "party.10.face", "hud.hireling.0", "hud.hireling.a.face",
                            "hud.hireling.1.face.glow", "hud.map", ""}) {
        CHECK_FALSE(portraitLight(key, sky));
    }
    const auto hero = portraitLight("party.0.face", sky);
    const auto companion = portraitLight("hud.hireling.0.face", sky);
    REQUIRE(hero);
    REQUIRE(companion);
    CHECK(hero->seed != companion->seed);
    CHECK(hero->seed != portraitLight("party.3.face", sky).value().seed);
    CHECK(companion->seed != portraitLight("hud.hireling.3.face", sky).value().seed);
    sky.seconds = 2;
    CHECK(hero->seed == portraitLight("party.0.face", sky).value().seed);
}

TEST_CASE("Portrait illumination turns with the party and follows the lightning strike") {
    Atmosphere sky;
    sky.active = true;
    sky.sun = {0.0f, 0.8f, 0.6f};
    const auto east = portraitLight("party.1.face", sky).value();
    CHECK(east.direction.x < -0.7f);
    CHECK(east.direction.y > 0.5f);
    CHECK(east.north == doctest::Approx(-1.0f));
    sky.facing = {-1, 0};
    const auto west = portraitLight("party.1.face", sky).value();
    CHECK(west.direction.x == doctest::Approx(-east.direction.x));
    CHECK(west.direction.y == doctest::Approx(east.direction.y));
    sky.facing = {0, 1};
    CHECK(portraitLight("party.1.face", sky).value().direction.z > 0.7f);
    sky.facing = {1, 0};
    sky.events = {1, -std::numbers::pi_v<float> / 2, 0, 0};
    const auto flash = portraitLight("party.1.face", sky).value();
    CHECK(flash.direction.x > 0.4f);
    CHECK(flash.key.b > east.key.b);
    CHECK(flash.flash == 1);
}

TEST_CASE("Clouds soften the key, dusk warms it and a moonlit night preserves detail") {
    Atmosphere sky;
    sky.active = true;
    const auto sample = [&] { return portraitLight("party.2.face", sky).value(); };
    sky.sun = {0, 0, 1};
    const auto noon = sample();
    sky.cover = 1;
    const auto cloudy = sample();
    CHECK(cloudy.key.r < noon.key.r);
    CHECK(cloudy.ambient.r < noon.ambient.r);
    sky.cover = 0;
    sky.sun = {1, 0, 0};
    const auto dusk = sample();
    CHECK(dusk.sunset > 0.9f);
    CHECK(dusk.key.r > dusk.key.b);
    sky.sun = {0, 0, -1};
    sky.moon = {0, -0.8f, 0.6f};
    const auto dark = sample();
    sky.moonLit = 1;
    const auto moon = sample();
    CHECK(moon.direction.x > 0.7f);
    CHECK(moon.ambient.b > moon.ambient.r);
    CHECK(moon.ambient.r > 0.5f);
    CHECK(moon.key.b > dark.key.b);
    CHECK(moon.stars > noon.stars);
    sky.cover = 1;
    CHECK(sample().stars < moon.stars);
}

TEST_CASE("The same precipitation and sky events reach all HUD portraits") {
    Atmosphere sky;
    sky.active = true;
    sky.weather = {0.9f, 0.3f, 0.2f, 0.1f};
    sky.events = {0.2f, 1.35f, 0.8f, 0.6f};
    sky.wind = 0.5f;
    sky.seconds = 15;
    for (const auto* binding : {"party.1.face", "hud.hireling.2.face"}) {
        const auto light = portraitLight(binding, sky).value();
        CHECK(light.weather == sky.weather);
        CHECK(light.wind == sky.wind);
        CHECK(light.seconds == sky.seconds);
        CHECK(light.aurora == sky.events.z);
        CHECK(light.rainbow == sky.events.w);
        CHECK(glm::length(light.direction) == doctest::Approx(1.0f));
    }
}

TEST_CASE("An occulted sun softens the portrait and an eclipsed moon casts copper light") {
    Atmosphere sky;
    sky.active = true;
    const auto sample = [&] { return portraitLight("party.0.face", sky).value(); };
    sky.sun = {0, 0, 1};
    sky.moon = {0.8f, 0, 0.6f};
    const auto noon = sample();
    sky.moon = sky.sun;
    const auto eclipse = sample();
    CHECK(eclipse.key.r < noon.key.r * 0.3f);
    CHECK(eclipse.ambient.r < noon.ambient.r);
    CHECK(eclipse.ambient.r > 0.5f);

    sky.sun = {0, 0, -1};
    sky.moonLit = 1.0f;
    const auto copper = sample();
    sky.moon = {0.8f, 0, 0.6f};
    const auto full = sample();
    CHECK(copper.key.r > copper.key.b);
    CHECK(copper.key.r == doctest::Approx(full.key.r * 0.70f));
    CHECK(copper.key.g == doctest::Approx(full.key.g * 0.24f));
    CHECK(copper.key.b == doctest::Approx(full.key.b * 0.15f));
    CHECK(copper.stars == doctest::Approx(1.0f));
    CHECK(full.stars == doctest::Approx(0.30f));
    sky.moon = glm::normalize(mm6r::Vec3(0.034f, 0, 1));
    const auto partial = sample();
    CHECK(partial.stars > full.stars);
    CHECK(partial.stars < copper.stars);
    CHECK(partial.key.b > copper.key.b);
    CHECK(partial.key.b < full.key.b);
    sky.moonLit = 0.0f;
    CHECK(sample().stars == doctest::Approx(copper.stars));
    sky.exposure = 0;
    CHECK(sample().stars == 0);
}

TEST_CASE("Shelter cuts the incoming rain and wind but leaves the party's remaining moisture intact") {
    Atmosphere sky;
    sky.active = true;
    sky.sun = {0, 0, 1};
    sky.weather = {1, 0.4f, 0.8f, 0.2f};
    sky.airflow = {0, 0.8f};
    sky.damp = 0.7f;
    sky.temperature = -3;
    sky.dewPoint = -3.1f;
    sky.humidity = 0.98f;
    sky.frost = 0.75f;
    const auto sample = [&] { return portraitLight("party.0.face", sky).value(); };
    const auto outside = sample();
    CHECK(outside.crosswind == doctest::Approx(-0.8f));
    CHECK(outside.temperature == sky.temperature);
    CHECK(outside.frost == sky.frost);
    CHECK(outside.humidity == sky.humidity);
    CHECK(outside.condensation > 0.9f);
    sky.facing = {-1, 0};
    CHECK(sample().crosswind == doctest::Approx(0.8f));
    sky.exposure = 0;
    const auto sheltered = sample();
    CHECK(sheltered.weather.x == 0);
    CHECK(sheltered.weather.y == 0);
    CHECK(sheltered.weather.z == 0);
    CHECK(sheltered.crosswind == 0);
    CHECK(sheltered.damp == outside.damp);
    CHECK(sheltered.frost < outside.frost);
    CHECK(sheltered.key.r < outside.key.r);
    sky.temperature = 33;
    sky.heat = 0.6f;
    CHECK(sample().heat == sky.heat);
    CHECK(sample().condensation == 0);
}
