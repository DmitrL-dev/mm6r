#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/game/game_clock.h"
#include "mm6r/rules/sky.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <sstream>
#include <vector>

using mm6r::Vec3;
using mm6r::assets::daylit;
using mm6r::assets::modernDaylight;
using mm6r::assets::outdoorDarkness;
using mm6r::assets::outdoorSkyBrightness;
using mm6r::assets::partyLight;
using mm6r::assets::shadeUniform;

TEST_CASE("outdoorDarkness follows the sun by day and holds at night") {
    CHECK(outdoorDarkness(13.0f) == doctest::Approx(0.0f));     // midday
    CHECK(outdoorDarkness(5.0f) == doctest::Approx(20.0f));     // sunrise
    CHECK(outdoorDarkness(9.0f) == doctest::Approx(5.85786f));  // 20 (1 - sin 45°)
    CHECK(outdoorDarkness(17.0f) == doctest::Approx(5.85786f)); // symmetric about 13:00
    CHECK(outdoorDarkness(20.99f) == doctest::Approx(20.0f).epsilon(0.01));
    CHECK(outdoorDarkness(21.0f) == doctest::Approx(28.0f)); // night
    CHECK(outdoorDarkness(2.0f) == doctest::Approx(28.0f));
    CHECK(outdoorDarkness(4.99f) == doctest::Approx(28.0f));
    CHECK(outdoorDarkness(26.0f) == doctest::Approx(28.0f)); // wraps
    CHECK(outdoorDarkness(-11.0f) == doctest::Approx(0.0f));
}

TEST_CASE("outdoorSkyBrightness stays full by day and dims around night") {
    CHECK(outdoorSkyBrightness(12.0f) == doctest::Approx(1.0f));
    CHECK(outdoorSkyBrightness(20.0f) == doctest::Approx(1.0f));
    CHECK(outdoorSkyBrightness(20.8f) == doctest::Approx(0.37f));
    CHECK(outdoorSkyBrightness(21.0f) == doctest::Approx(0.1f));
    CHECK(outdoorSkyBrightness(23.0f) == doctest::Approx(0.1f));
    CHECK(outdoorSkyBrightness(5.0f) == doctest::Approx(0.43f));
    CHECK(outdoorSkyBrightness(6.0f) == doctest::Approx(1.0f));
}

TEST_CASE("partyLight shines only at night, 21:00 to 5:00") {
    CHECK_FALSE(partyLight(Vec3(0.0f), 12.0f).has_value());
    CHECK_FALSE(partyLight(Vec3(0.0f), 20.9f).has_value());
    CHECK_FALSE(partyLight(Vec3(0.0f), 5.0f).has_value()); // dawn: dark, but no light
    CHECK(partyLight(Vec3(0.0f), 21.0f).has_value());
    CHECK(partyLight(Vec3(0.0f), 4.9f).has_value());
    const auto light = partyLight(Vec3(10.0f, 20.0f, 30.0f), 23.0f);
    REQUIRE(light.has_value());
    CHECK(light->position.y == doctest::Approx(20.0f));
    CHECK(light->radius == doctest::Approx(mm6r::assets::kPartyLightRadius));
    CHECK(light->brightness == doctest::Approx(31.0f));
    // Torch Light: so many times as far (read from the exe).
    const auto torch = partyLight(Vec3(0.0f), 23.0f, 3.0f);
    REQUIRE(torch.has_value());
    CHECK(torch->radius == doctest::Approx(3.0f * mm6r::assets::kPartyLightRadius));
}

TEST_CASE("shadeUniform darkens evenly and brightens near lights") {
    CHECK(shadeUniform(0.0f, Vec3(5000.0f), {}) == doctest::Approx(1.0f));
    CHECK(shadeUniform(28.0f, Vec3(5000.0f), {}) == doctest::Approx(3.0f / 31.0f));
    CHECK(shadeUniform(28.0f, Vec3(0.0f), {}) == doctest::Approx(3.0f / 31.0f)); // no depth term
    const std::vector<mm6r::assets::PointLight> lights{
        {.position = Vec3(0.0f), .radius = 1000.0f, .brightness = 31.0f}};
    CHECK(shadeUniform(28.0f, Vec3(0.0f), lights) == doctest::Approx(1.0f));
    CHECK(shadeUniform(28.0f, {500.0f, 0.0f, 0.0f}, lights) == doctest::Approx(15.5f / 31.0f));
    CHECK(shadeUniform(28.0f, {2000.0f, 0.0f, 0.0f}, lights) == doctest::Approx(3.0f / 31.0f));
}

TEST_CASE("fogShare is clear where the party walks and full a band beyond") {
    using mm6r::Vec2;
    using mm6r::assets::fogShare;
    CHECK(fogShare(Vec2(0.0f), 22528.0f, 8192.0f) == doctest::Approx(0.0f));
    CHECK(fogShare({22528.0f, -22528.0f}, 22528.0f, 8192.0f) == doctest::Approx(0.0f)); // on the line
    CHECK(fogShare({0.0f, 22528.0f + 4096.0f}, 22528.0f, 8192.0f) == doctest::Approx(0.5f));
    CHECK(fogShare({-(22528.0f + 6144.0f), 0.0f}, 22528.0f, 8192.0f) == doctest::Approx(0.84375f));
    CHECK(fogShare({22528.0f + 8192.0f, 0.0f}, 22528.0f, 8192.0f) == doctest::Approx(1.0f));
    CHECK(fogShare({90000.0f, 90000.0f}, 22528.0f, 8192.0f) == doctest::Approx(1.0f));
}

TEST_CASE(
    "daylight: the sun lights the faces turned to it, the sky all; the moon at night; clouds take the sun") {

    const Vec3 noon = glm::normalize(Vec3(0.0f, -0.34f, 0.94f));
    const Vec3 below(0.0f, 0.0f, -1.0f);
    const auto clear = mm6r::assets::daylight(noon, below, 0.0f, 0.0f);
    CHECK(clear.on);
    CHECK(clear.direction == noon);
    const auto top = mm6r::assets::daylit(clear, Vec3(0.0f, 0.0f, 1.0f));
    const auto away = mm6r::assets::daylit(clear, Vec3(0.0f, 1.0f, 0.0f));
    CHECK(top.y > 0.95f);
    CHECK(away.y < 0.45f);
    CHECK(away.y > 0.35f);
    // Overcast: the direct light hazed (each cloud shades it in the world
    // shader), the sky a little brighter.
    const auto overcast = mm6r::assets::daylight(noon, below, 0.0f, 1.0f);
    CHECK(overcast.direct.y < clear.direct.y * 0.8f);
    CHECK(overcast.direct.y > clear.direct.y * 0.6f);
    CHECK(overcast.ambient.y > clear.ambient.y);
    // Night under the full moon: lit by it, dimly; no moon, darker still.
    const Vec3 moon = glm::normalize(Vec3(0.3f, -0.2f, 0.9f));
    const auto moonlit = mm6r::assets::daylight(below, moon, 1.0f, 0.0f);
    CHECK(moonlit.direction == moon);
    const auto dark = mm6r::assets::daylight(below, moon, 0.0f, 0.0f);
    const float moonTop = mm6r::assets::daylit(moonlit, Vec3(0.0f, 0.0f, 1.0f)).z;
    const float darkTop = mm6r::assets::daylit(dark, Vec3(0.0f, 0.0f, 1.0f)).z;
    CHECK(moonTop > darkTop * 1.8f);
    CHECK(darkTop > 0.1f); // the stars' light
    CHECK(moonTop < 0.6f);
    // In a whole fog the direct light is mostly gone into the sky's.
    const auto foggy = mm6r::assets::fogged(clear, 1.0f);
    CHECK(foggy.direct.y < clear.direct.y * 0.2f);
    CHECK(foggy.ambient.y > clear.ambient.y);
    CHECK(mm6r::assets::fogged(clear, 0.0f).direct.y == doctest::Approx(clear.direct.y));
    // The low sun is red.
    const auto low = mm6r::assets::daylight(glm::normalize(Vec3(1.0f, 0.0f, 0.1f)), below, 0.0f, 0.0f);
    CHECK(low.direct.x > low.direct.z * 1.5f);
}

TEST_CASE("Modern daylight keeps clear daytime, moonlight and a moonless night unchanged") {
    const Vec3 up(0, 0, 1);
    for (const Vec3 sun : {up, -up}) {
        for (float lit : {0.0f, 1.0f}) {
            const auto classic = mm6r::assets::daylight(sun, -sun, lit, 0);
            const auto modern = modernDaylight(sun, -sun, lit, 0);
            CHECK(modern.on);
            CHECK(modern.direction == classic.direction);
            CHECK(modern.direct == classic.direct);
            CHECK(modern.ambient == classic.ambient);
        }
    }
}

TEST_CASE("Modern daylight passes between opposite bodies through diffuse light") {
    const auto sample = [](float z) {
        const Vec3 sun(std::sqrt(1.0f - z * z), 0, z);
        const auto classic = mm6r::assets::daylight(sun, -sun, 1, 0);
        const auto modern = modernDaylight(sun, -sun, 1, 0);
        CHECK(modern.direction == classic.direction);
        const auto brightness = [](const auto& light) { return glm::dot(daylit(light, Vec3(0)), Vec3(1)); };
        CHECK(brightness(modern) == doctest::Approx(brightness(classic)).epsilon(1e-6));
        return modern;
    };
    // Sweep both shoulders of the transition through equal strength at z near -0.00912.
    auto previous = sample(-0.0102f);
    CHECK(previous.direction.x < 0);
    for (int i = 1; i <= 220; ++i) {
        const auto current = sample(-0.0102f + static_cast<float>(i) * 0.00001f);
        CHECK(glm::distance(previous.direct, current.direct) < 0.002f);
        CHECK(glm::distance(previous.ambient, current.ambient) < 0.002f);
        if (glm::dot(previous.direction, current.direction) < 0) {
            CHECK(previous.direct == Vec3(0));
            CHECK(current.direct == Vec3(0));
        }
        previous = current;
    }
    CHECK(previous.direction.x > 0);
}

TEST_CASE("Modern daylight keeps colours continuous on adjacent game ticks at dusk") {
    using mm6r::game::GameClock;
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    const auto sky = mm6r::rules::parseSkyRules(text.str(), "mm6.json").value();
    const auto sample = [&](std::uint64_t tick, bool modern) {
        GameClock clock;
        clock.setTicks(tick);
        constexpr double kDay = GameClock::kTicksPerMinute * GameClock::kMinutesPerDay;
        const double days = static_cast<double>(tick) / kDay;
        const auto sun = mm6r::rules::sunDirection(sky, clock.hour());
        const auto moon = mm6r::rules::modernMoonDirection(sky, days);
        const auto lit = static_cast<float>(mm6r::rules::moonLight(mm6r::rules::moonPhase(sky, days)));
        // Hold the orbit fixed to isolate the two light calculations.
        return modern ? modernDaylight(sun, moon, lit, 0) : mm6r::assets::daylight(sun, moon, lit, 0);
    };
    for (const auto tick : {5'112'839ULL, 5'482'354ULL}) {
        CAPTURE(tick);
        CHECK(glm::distance(sample(tick, false).direct, sample(tick + 1, false).direct) > 0.1f);
        const auto before = sample(tick, true);
        const auto after = sample(tick + 1, true);
        CHECK(glm::dot(before.direction, after.direction) < -0.9f);
        CHECK(before.direct == Vec3(0));
        CHECK(after.direct == Vec3(0));
        CHECK(glm::distance(before.ambient, after.ambient) < 0.0002f);
    }
}
