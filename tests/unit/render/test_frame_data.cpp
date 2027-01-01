#include "mm6r/render/frame_data.h"

#include <doctest/doctest.h>

#include <array>

using mm6r::Vec3;
using mm6r::Vec4;
using mm6r::render::frameData;
using mm6r::render::FrameData;
using mm6r::render::IndoorLighting;

namespace {

Vec4 texel(const FrameData& data, std::size_t at) {
    return {data.at(4 * at), data.at((4 * at) + 1), data.at((4 * at) + 2), data.at((4 * at) + 3)};
}

} // namespace

TEST_CASE("render: only a Modern visit admits the outdoor light through its own window") {
    using mm6r::Vec2;
    IndoorLighting lighting;
    lighting.modern = true;
    auto& room = lighting.room;
    room.active = true;
    CHECK_FALSE(lighting.hasRoomWindow());
    const Vec2 side(0, 1);
    mm6r::assets::Atmosphere air;
    air.active = true;
    air.exposure = 0;
    const auto day = mm6r::assets::modernDaylight({0, .8f, .6f}, {0, 0, -1}, 0, 0);
    const auto night = mm6r::assets::modernDaylight({0, 0, -1}, {0, 0, 1}, 0, 0);
    const mm6r::render::RoomWindow wagon{{192, 408, 191}, {544, 0, 282}};
    room.admit(wagon, side, day, air);
    REQUIRE(lighting.hasRoomWindow());
    const auto clear = room.incident;
    room.admit(wagon, -side, day, air);
    CHECK(room.incident.r < clear.r);
    air.cover = 1;
    air.weather.x = .8f;
    room.admit(wagon, side, day, air);
    CHECK(room.incident.r < clear.r);
    const auto overcast = room.incident;
    room.admit(wagon, side, night, air);
    CHECK(room.incident.g < overcast.g);
    const auto dark = room.incident;
    air.events.x = 1;
    room.admit(wagon, side, night, air);
    CHECK(room.incident.b > dark.b);
    air.events.x = 0;
    room.admit(wagon, side, night, air);
    CHECK(room.incident == dark);

    lighting.modern = false;
    CHECK_FALSE(lighting.hasRoomWindow());
    lighting.modern = true;
    lighting.uniformDarkness = 0; // exterior with a glazed carriage
    CHECK_FALSE(lighting.hasRoomWindow());
    lighting.uniformDarkness = -1;
    room.active = false; // ordinary indoor map
    CHECK_FALSE(lighting.hasRoomWindow());
    room.active = true;
    room.admit({}, side, day, air);
    CHECK_FALSE(lighting.hasRoomWindow());
    CHECK(room.incident == Vec3(0));
    const mm6r::render::RoomWindow tower{{-512, 730, 191}, {1024, 0, 352}};
    room.admit(tower, side, day, air);
    CHECK(lighting.hasRoomWindow());
    CHECK(room.window.centre == tower.centre);
    CHECK(room.window.bounds == tower.bounds);
    air.active = false;
    room.admit(tower, side, day, air);
    CHECK_FALSE(lighting.hasRoomWindow());
}

TEST_CASE("render: frameData puts each array of the frame where frame_data.sh reads it") {
    const std::array<mm6r::assets::PointLight, 2> lights{{
        {.position = Vec3(1.0f, 2.0f, 3.0f),
         .radius = 400.0f,
         .brightness = 20.0f,
         .sector = 7,
         .listed = true},
        {.position = Vec3(-5.0f, 6.0f, -7.0f),
         .radius = 100.0f,
         .brightness = -3.0f,
         .sector = 2,
         .listed = false},
    }};
    const std::array<mm6r::assets::FireLight, 1> fires{{
        {.position = Vec3(10.0f, 20.0f, 30.0f), .radius = 600.0f, .colour = Vec3(0.9f, 0.5f, 0.2f)},
    }};
    IndoorLighting lighting{.enabled = true, .lights = lights, .fires = fires};
    lighting.drops.at(3) = Vec4(11.0f, 12.0f, 0.5f, 0.8f);
    lighting.shadows.lookup.at(2) = glm::mat4(1.0f);
    lighting.shadows.lookup.at(2)[1] = glm::vec4(21.0f, 22.0f, 23.0f, 24.0f);

    const auto data = frameData(lighting);
    REQUIRE(data.has_value());
    CHECK(texel(*data, mm6r::render::kFrameLightsAt + 0) == Vec4(1.0f, 2.0f, 3.0f, 400.0f));
    CHECK(texel(*data, mm6r::render::kFrameLightsAt + 1) == Vec4(-5.0f, 6.0f, -7.0f, 100.0f));
    // A light of a sector's list gives its sector counted from 1; a
    // darkening one lights nothing.
    CHECK(texel(*data, mm6r::render::kFrameBrightnessAt + 0) == Vec4(20.0f, 8.0f, 0.0f, 0.0f));
    CHECK(texel(*data, mm6r::render::kFrameBrightnessAt + 1) == Vec4(0.0f, 0.0f, 0.0f, 0.0f));
    CHECK(texel(*data, mm6r::render::kFrameFireLightsAt) == Vec4(10.0f, 20.0f, 30.0f, 600.0f));
    CHECK(texel(*data, mm6r::render::kFrameFireColoursAt) == Vec4(0.9f, 0.5f, 0.2f, 0.0f));
    CHECK(texel(*data, mm6r::render::kFrameDropsAt + 3) == Vec4(11.0f, 12.0f, 0.5f, 0.8f));
    // The third matrix's second column.
    CHECK(texel(*data, mm6r::render::kFrameShadowsAt + 9) == Vec4(21.0f, 22.0f, 23.0f, 24.0f));
    // Its first column, of the identity it was.
    CHECK(texel(*data, mm6r::render::kFrameShadowsAt + 8) == Vec4(1.0f, 0.0f, 0.0f, 0.0f));
}

TEST_CASE("render: frameData tells a window by its bearing, which is never that of a flame") {
    // fs_world.sc takes a colour's w of 0 for a flame and 4 off any other.
    const std::array<mm6r::assets::FireLight, 4> fires{{
        {.position = Vec3(1.0f), .radius = 600.0f, .colour = Vec3(1.0f)},
        {.position = Vec3(2.0f), .radius = 480.0f, .colour = Vec3(1.0f), .outward = Vec3(1.0f, 0.0f, 0.0f)},
        {.position = Vec3(3.0f), .radius = 480.0f, .colour = Vec3(1.0f), .outward = Vec3(0.0f, -1.0f, 0.0f)},
        {.position = Vec3(4.0f), .radius = 480.0f, .colour = Vec3(1.0f), .outward = Vec3(-1.0f, 0.0f, 0.0f)},
    }};
    const auto data = frameData(IndoorLighting{.enabled = true, .lights = {}, .fires = fires});
    REQUIRE(data.has_value());
    const auto mark = [&](std::size_t i) { return texel(*data, mm6r::render::kFrameFireColoursAt + i).w; };
    CHECK(mark(0) == 0.0f);
    CHECK(mark(1) == doctest::Approx(4.0f));
    CHECK(mark(2) == doctest::Approx(4.0f - 1.5707963f));
    CHECK(mark(3) == doctest::Approx(4.0f + 3.1415927f));
}

TEST_CASE("render: frameData tells the windows of a room from those of the street") {
    using mm6r::assets::Pane;
    std::array<mm6r::assets::FireLight, 2> fires;
    for (auto& fire : fires) {
        fire.radius = 1200.0f;
        fire.outward = Vec3(0.0f, -1.0f, 0.0f);
    }
    fires[0].pane = Pane::Room;
    fires[1].pane = Pane::Rose;
    const auto data = frameData(IndoorLighting{.enabled = true, .lights = {}, .fires = fires});
    REQUIRE(data.has_value());
    const auto mark = [&](std::size_t i) { return texel(*data, mm6r::render::kFrameFireColoursAt + i).w; };
    // Eight apart, so that no bearing reaches into the next kind.
    CHECK(mark(0) == doctest::Approx(12.0f - 1.5707963f));
    CHECK(mark(1) == doctest::Approx(20.0f - 1.5707963f));
}

TEST_CASE("render: frameData tells each flame with shadows its row of the atlas") {
    std::array<mm6r::assets::FireLight, 4> fires;
    for (auto& fire : fires)
        fire.radius = 300.0f;
    fires[3].outward = Vec3(1.0f, 0.0f, 0.0f); // a window, after the flames
    IndoorLighting lighting{.enabled = true, .lights = {}, .fires = fires};
    const auto marks = [&] {
        const auto data = frameData(lighting);
        REQUIRE(data.has_value());
        std::array<float, 4> out{};
        for (std::size_t i = 0; i < out.size(); ++i)
            out.at(i) = texel(*data, mm6r::render::kFrameFireColoursAt + i).w;
        return out;
    };
    lighting.fireShadows.count = 2;
    lighting.fireShadows.rows[0] = 15;
    lighting.fireShadows.rows[1] = 0;
    // Without an atlas there are none.
    CHECK((marks() == std::array{0.0f, 0.0f, 0.0f, 4.0f}));
    lighting.fireShadows.texture = 7;
    CHECK((marks() == std::array{-16.0f, -1.0f, 0.0f, 4.0f}));
}

TEST_CASE("render: a room without a window at its counter still takes the sky of its other ones") {
    using mm6r::Vec2;
    mm6r::assets::Atmosphere air;
    air.active = true;
    air.exposure = 0;
    const auto day = mm6r::assets::modernDaylight({0, .8f, .6f}, {0, 0, -1}, 0, 0);
    mm6r::render::RoomWeather room;
    // Behind a door that looks west the room's +Y runs east.
    room.admit({}, Vec2(0, -1), day, air);
    CHECK(room.window.centre == Vec3(0));
    CHECK(room.incident == Vec3(0));
    CHECK(room.daylight.on);
    CHECK(room.daylight.towards.x == doctest::Approx(-.8f));
    CHECK(room.daylight.towards.y == doctest::Approx(0));
    CHECK(room.daylight.towards.z == doctest::Approx(.6f));
    const auto clear = room.daylight.beam;
    CHECK(clear.r > 0);
    air.cover = 1;
    room.admit({}, Vec2(0, -1), day, air);
    CHECK(room.daylight.beam.r < clear.r);
    CHECK(room.daylight.sky.r > 0);
    const auto low = mm6r::assets::modernDaylight({0, 1, .02f}, {0, 0, -1}, 0, 0);
    air.cover = 0;
    room.admit({}, Vec2(0, -1), low, air);
    CHECK(room.daylight.beam == Vec3(0));
    air.active = false;
    room.admit({}, Vec2(0, -1), day, air);
    CHECK_FALSE(room.daylight.on);
}

TEST_CASE("render: frameData gives the same texels for draws of one frame lit alike") {
    const std::array<mm6r::assets::PointLight, 1> lights{{{.position = Vec3(1.0f), .radius = 50.0f}}};
    const IndoorLighting faces{.enabled = true, .lights = lights};
    IndoorLighting mirrored = faces;
    mirrored.clip = mm6r::Vec2(1.0f, -100.0f);
    IndoorLighting sprite = faces;
    sprite.firePoint = Vec4(1.0f, 2.0f, 3.0f, 40.0f);
    CHECK(frameData(faces) == frameData(mirrored));
    CHECK(frameData(faces) == frameData(sprite));
}

TEST_CASE("render: frameData leaves the frame's texels to an unlit draw") {
    // The outlines are drawn unlit, with no lights: their draws must not
    // put empty texels over the frame's.
    CHECK_FALSE(frameData(IndoorLighting{.enabled = false, .lights = {}}).has_value());
    // A sprite takes its fires' light unlit too.
    CHECK(frameData(IndoorLighting{.enabled = false, .lights = {}, .firePoint = Vec4(0.0f, 0.0f, 0.0f, 1.0f)})
              .has_value());
}

TEST_CASE("render: frameData's places are the numbers of frame_data.sh") {
    // The shader cannot include the header: the same numbers stand there.
    CHECK(mm6r::render::kFrameLightsAt == 0);
    CHECK(mm6r::render::kFrameBrightnessAt == 32);
    CHECK(mm6r::render::kFrameFireLightsAt == 64);
    CHECK(mm6r::render::kFrameFireColoursAt == 80);
    CHECK(mm6r::render::kFrameDropsAt == 96);
    CHECK(mm6r::render::kFrameShadowsAt == 128);
    CHECK(mm6r::render::kFrameDataTexels == 144);
}
