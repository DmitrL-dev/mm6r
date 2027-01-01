#include "mm6r/assets/atmosphere.h"
#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/game/building.h"
#include "mm6r/render/room_light.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace {
using namespace mm6r;
using assets::Pane;
using game::RoomStyle;
using render::RoomShell;
using render::RoomWeather;

RoomShell shellOf(RoomStyle style, Vec2 size, u32 seed = 0) {
    game::BuildingDoor door;
    door.size = size;
    door.seed = seed;
    return render::roomShell(game::buildingRoom(door, true, style).map.geometry, size);
}

std::vector<render::Fire> firesOf(const std::string& type, Vec2 size) {
    assets::FurnishingRoom room;
    room.size = size;
    room.type = type;
    return render::roomFires(room);
}

// The room's own +X lies along the map's here, so a direction is the same in both.
RoomWeather under(Vec3 sun, float cover = 0) {
    assets::Atmosphere air;
    air.active = true;
    air.exposure = 0;
    air.cover = cover;
    const auto light = glm::normalize(sun);
    const Vec3 moon = light.z > 0 ? Vec3(0, 0, -1) : Vec3(0, 0, 1);
    RoomWeather weather;
    weather.active = true;
    weather.admit({}, {1, 0}, assets::modernDaylight(light, moon, .9f, 0), air);
    return weather;
}

render::Camera entering(float height = 160) {
    return {.position = {0, 144, height}, .yaw = std::numbers::pi_v<float> / 2};
}

float strongest(Vec3 colour) {
    return std::max({colour.r, colour.g, colour.b});
}
} // namespace

TEST_CASE("roomShell: a house gives its windows, its partition and its deck") {
    const auto cottage = shellOf(RoomStyle::Timber, {640, 736});
    CHECK(cottage.half == 320);
    CHECK(cottage.bounds == Vec3(736, 0, 352));
    CHECK(cottage.tier == 0);
    CHECK(cottage.rose.w == 0);
    REQUIRE(cottage.panes.size() == 2);
    for (const auto& pane : cottage.panes) {
        CHECK(std::abs(pane.centre.x) == doctest::Approx(320));
        CHECK(pane.centre.z == doctest::Approx(191));
        // The glass looks into the room.
        CHECK(pane.inward.x * pane.centre.x < 0);
        CHECK_FALSE(pane.round);
        CHECK(pane.centre.y > cottage.low.y);
        CHECK(pane.centre.y < cottage.high.y);
    }

    const auto house = shellOf(RoomStyle::Timber, {896, 1216});
    CHECK(house.bounds.x == 1216);
    CHECK(house.bounds.y == doctest::Approx(618)); // the far side of the lintel at 608
    CHECK(house.bounds.z == 352);
    CHECK(house.tier == doctest::Approx(352));
    CHECK(house.high.z > 352);
}

TEST_CASE("roomShell: a chapel's rose looks at the door, a court's away from it") {
    const auto chapel = shellOf(RoomStyle::Vault, {640, 736});
    CHECK(std::ranges::count_if(chapel.panes, [](const auto& p) { return p.round; }) == 1);
    CHECK(chapel.rose.w == -1);
    CHECK(chapel.rose.x == doctest::Approx(734));
    CHECK(chapel.rose.y == doctest::Approx(350));
    CHECK(chapel.rose.z == doctest::Approx(78));
    const auto court = shellOf(RoomStyle::Court, {896, 1024});
    CHECK(court.rose.w == 1);
    CHECK(court.rose.x == doctest::Approx(2));
    CHECK(court.tier == doctest::Approx(156));
}

TEST_CASE("roomFires: each trade hangs its own lamps, and a home none") {
    const Vec2 size(640, 736);
    const auto hanging = [&](const char* type) {
        // The tall cupboard at the far wall has candles as high as a lamp.
        const auto high = [&](const render::Fire& f) { return f.base.z > 200 && f.base.y < size.y - 150; };
        return std::ranges::count_if(firesOf(type, size), high);
    };
    CHECK(hanging("House R1") == 0);
    CHECK(hanging("Tavern") == 8);
    CHECK(hanging("Bank") == 8);
    CHECK(hanging("Weapon Shop") == 2);
    CHECK(hanging("Stables") == 2);
}

TEST_CASE("lightRoom: a hoop of candles shines from its open middle as one light") {
    const Vec2 size(640, 736);
    const auto fires = firesOf("Tavern", size);
    RoomWeather weather; // no sky, as in a classic visit
    const auto light = render::lightRoom({}, fires, entering(), 2, weather, false);
    CHECK(light.panes.empty());
    CHECK_FALSE(light.beam);
    CHECK(light.flames.size() < fires.size());
    CHECK(light.flames.size() <= render::kMaxFireLights);
    int hoops = 0;
    for (const auto& lamp : light.flames) {
        if (lamp.position.z < 200 || lamp.position.y > size.y - 150)
            continue;
        ++hoops;
        int around = 0;
        for (const auto& fire : fires) {
            const float away = glm::length(fire.base - lamp.position);
            CHECK(away > 20);
            around += away < 36;
        }
        CHECK(around == 4);
        // It reaches the floor.
        CHECK(lamp.radius > lamp.position.z + 50);
    }
    CHECK(hoops == 2);
}

TEST_CASE("lightRoom: a candle flickers on its spot and keeps its name, the hearth sways") {
    const Vec2 size(640, 736);
    const auto shell = shellOf(RoomStyle::Timber, size);
    const auto fires = firesOf("House R1", size);
    const auto at = [&](double seconds) {
        RoomWeather weather;
        return render::lightRoom(shell, fires, entering(), seconds, weather, false).flames;
    };
    const auto first = at(2);
    bool swayed = false, flickered = false;
    for (const double seconds : {2.1, 2.6, 3.9, 7.3}) {
        const auto later = at(seconds);
        REQUIRE(later.size() == first.size());
        for (const auto& light : first) {
            CAPTURE(light.id);
            REQUIRE(light.id > 0);
            REQUIRE(light.id <= fires.size());
            const auto same = std::ranges::find(later, light.id, &assets::FireLight::id);
            REQUIRE(same != later.end());
            CHECK(std::ranges::count(later, light.id, &assets::FireLight::id) == 1);
            flickered |= same->colour != light.colour;
            if (fires[light.id - 1].rag) {
                swayed |= same->position != light.position;
            } else {
                CHECK(same->position == light.position);
                CHECK(same->radius == light.radius);
            }
        }
    }
    CHECK(swayed);
    CHECK(flickered);
}

TEST_CASE("lightRoom: a row of candles against a wall does not bleach it") {
    // Seven flames abreast, at the wall and in the middle of the room.
    const auto shell = shellOf(RoomStyle::Timber, {640, 736});
    const auto shines = [&](float x) {
        std::vector<render::Fire> row;
        for (int i = 0; i < 7; ++i)
            row.push_back({.base = {x, 300 + 8 * static_cast<float>(i), 90},
                           .pixel = .14f,
                           .head = 15,
                           .flame = 70,
                           .light = 214,
                           .rag = false});
        RoomWeather weather;
        const auto light = render::lightRoom(shell, row, entering(), 2, weather, false);
        REQUIRE(light.flames.size() == 1);
        return strongest(light.flames.front().colour);
    };
    CHECK(shines(-296) < .75f * shines(0));
    CHECK(shines(-296) > strongest(assets::kFireColour));
}

TEST_CASE("lightRoom: the sun comes in by the side it stands on, and less of it under clouds") {
    const auto shell = shellOf(RoomStyle::Timber, {640, 736});
    const auto fires = firesOf("House R1", {640, 736});
    auto weather = under({.8f, 0, .6f});
    const auto day = render::lightRoom(shell, fires, entering(), 2, weather, false);
    const auto& air = weather.daylight;
    REQUIRE(day.beam);
    CHECK(air.half == 320);
    CHECK(air.rose == Vec4(0));
    CHECK(day.flames.size() <= render::kRoomFlames);
    REQUIRE(day.panes.size() == 2);
    for (const auto& pane : day.panes)
        CHECK(pane.pane == Pane::Room);
    // The pane that faces the sun is the brighter one.
    const auto sunny = std::ranges::max_element(day.panes, {}, [](const auto& p) { return p.position.x; });
    for (const auto& pane : day.panes)
        CHECK(strongest(pane.colour) <= strongest(sunny->colour));
    // No window stands at the counter, which shares the light of the room.
    CHECK(air.hostShare == 1);
    CHECK(weather.incident == Vec3(0));
    CHECK(weather.window.centre.x != 0);
    CHECK(weather.window.bounds == shell.bounds);

    auto clouded = under({.8f, 0, .6f}, 1);
    (void)render::lightRoom(shell, fires, entering(), 2, clouded, false);
    CHECK(strongest(clouded.daylight.beam) < .2f * strongest(air.beam));
    CHECK(clouded.daylight.fill.g < air.fill.g);

    // Along the room it meets no glass, and behind the houses opposite none of it is left.
    for (const Vec3 sun : {Vec3(0, .8f, .6f), Vec3(1, 0, .02f)}) {
        auto other = under(sun);
        const auto light = render::lightRoom(shell, fires, entering(), 2, other, false);
        CHECK_FALSE(light.beam);
        CHECK(other.daylight.half == 0);
        CHECK(light.panes.size() == 2);
    }
}

TEST_CASE("lightRoom: the sun's depth map lasts until the sun has moved by a step") {
    const auto shell = shellOf(RoomStyle::Timber, {640, 736});
    const auto seen = [&](Vec3 sun) {
        auto weather = under(sun);
        const auto light = render::lightRoom(shell, {}, entering(), 2, weather, false);
        REQUIRE(light.beam);
        CHECK(glm::length(weather.daylight.towards) == doctest::Approx(1));
        // What it is rounded by does not show.
        CHECK(glm::distance(weather.daylight.towards, glm::normalize(sun)) < .001f);
        return light.beam->projection * light.beam->view;
    };
    const auto now = seen({.8f, 0, .6f});
    CHECK(seen({.80001f, 0, .6f}) == now);
    CHECK(seen({.8f, .01f, .6f}) != now);
}

TEST_CASE("lightRoom: by night the fires are left and the windows are faint") {
    const auto shell = shellOf(RoomStyle::Timber, {640, 736});
    const auto fires = firesOf("House R1", {640, 736});
    auto noon = under({.8f, 0, .6f}), midnight = under({.3f, 0, -.9f});
    const auto day = render::lightRoom(shell, fires, entering(), 2, noon, false);
    const auto night = render::lightRoom(shell, fires, entering(), 2, midnight, false);
    REQUIRE(day.flames.size() == night.flames.size());
    for (std::size_t i = 0; i < day.flames.size(); ++i)
        CHECK(day.flames[i].colour == night.flames[i].colour);
    CHECK(night.flames.front().colour.r > night.flames.front().colour.b);
    float brightest = 0;
    for (const auto& pane : night.panes)
        brightest = std::max(brightest, strongest(pane.colour));
    CHECK(brightest < .5f * strongest(day.panes.front().colour));
    CHECK(midnight.daylight.fill.b < noon.daylight.fill.b);
    // The embers keep the walls warm.
    CHECK(midnight.daylight.fill.r > midnight.daylight.fill.b);
}

TEST_CASE("lightRoom: the windows of a storey light it alone") {
    const auto shell = shellOf(RoomStyle::Timber, {896, 1216});
    for (const float height : {160.f, 512.f}) {
        CAPTURE(height);
        auto weather = under({.8f, 0, .6f});
        const auto light = render::lightRoom(shell, {}, entering(height), 2, weather, false);
        CHECK(weather.daylight.tier == doctest::Approx(352));
        REQUIRE_FALSE(light.panes.empty());
        CHECK(light.panes.size() <= render::kRoomPanes);
        for (const auto& pane : light.panes)
            CHECK((pane.position.z < 352) == (height < 352));
    }
}

TEST_CASE("lightRoom: the sun behind the altar throws the rose down the nave") {
    const auto shell = shellOf(RoomStyle::Vault, {640, 736});
    const auto fires = firesOf("Temple", {640, 736});
    auto weather = under({0, .8f, .6f});
    const auto light = render::lightRoom(shell, fires, entering(), 2, weather, false);
    CHECK(weather.daylight.rose == shell.rose);
    CHECK(weather.daylight.half == 320);
    // The benches stand in its way, though the side windows are in the shade.
    CHECK(light.beam);
    const auto round = [](const auto& p) { return p.pane == Pane::Rose; };
    CHECK(std::ranges::count_if(light.panes, round) == 1);
    auto behind = under({0, -.8f, .6f});
    (void)render::lightRoom(shell, fires, entering(), 2, behind, false);
    CHECK(behind.daylight.rose == Vec4(0));
}
