#include "mm6r/audio/foley.h"

#include <doctest/doctest.h>

#include "../../../src/app/weather_audio.h"

namespace {
using mm6r::app::WeatherAudio;
using mm6r::audio::Foley;
using mm6r::audio::foley;
using mm6r::audio::Mixer;

// Use the existing in-memory PCM effects as short, distinct test loops.
struct WeatherMix {
    WeatherAudio sound;
    WeatherAudio::Loops loops{foley(Foley::Dip), foley(Foley::Lid), foley(Foley::Breath)};
    mm6r::assets::Atmosphere air;

    WeatherMix() {
        air.active = true;
        air.weather.x = air.wind = air.exposure = 1;
    }

    void settle(Mixer& mixer, bool indoors = false, bool talking = false) {
        for (int i = 0; i < 50; ++i)
            sound.update(mixer, loops, air, .05, indoors, talking);
    }
};
} // namespace

TEST_CASE("Weather audio: rain and wind fade with shelter and use the effects slider once") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    WeatherMix scene;
    mixer->setVoiceVolume(0);
    scene.settle(*mixer);
    mixer->update(.5f);
    CHECK(mixer->playing() == 2);
    CHECK(mixer->volumeOf(-6) == doctest::Approx(.32f));
    CHECK(mixer->volumeOf(-7) == 0);
    CHECK(mixer->volumeOf(-8) == doctest::Approx(.20f));

    mixer->setSoundVolume(.5f);
    CHECK(mixer->volumeOf(-6) == doctest::Approx(.16f));
    scene.air.weather.x = .25f;
    scene.settle(*mixer);
    CHECK(mixer->playing() == 2);
    CHECK(mixer->volumeOf(-6) == doctest::Approx(.08f));
    CHECK(mixer->volumeOf(-8) == doctest::Approx(.10f));

    scene.air.exposure = 0;
    scene.settle(*mixer);
    CHECK(mixer->volumeOf(-6) == doctest::Approx(.08f * .38f));
    CHECK(mixer->volumeOf(-7) == 0);
    CHECK(mixer->volumeOf(-8) == doctest::Approx(.10f * .48f));

    scene.air.weather.x = 0;
    scene.air.weather.y = 1;
    scene.air.wind = .05f;
    scene.sound.update(*mixer, scene.loops, scene.air, .05, false, false);
    CHECK(mixer->volumeOf(-6) > 0);
    scene.settle(*mixer);
    CHECK(mixer->playing() == 0);
}

TEST_CASE("Weather audio: crossing the door blends the two recordings and leaves room for dialogue") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    WeatherMix scene;
    scene.settle(*mixer);
    scene.air.exposure = 0;
    scene.sound.update(*mixer, scene.loops, scene.air, 0, true, false);
    CHECK(mixer->volumeOf(-6) == doctest::Approx(.32f));
    CHECK(mixer->volumeOf(-7) == 0);
    scene.sound.update(*mixer, scene.loops, scene.air, .05, true, false);
    CHECK(mixer->playing() == 3);
    CHECK(mixer->volumeOf(-6) > 0);
    CHECK(mixer->volumeOf(-6) < .32f);
    CHECK(mixer->volumeOf(-7) > 0);
    CHECK(mixer->volumeOf(-7) < .16f);
    scene.settle(*mixer, true);
    CHECK(mixer->playing() == 2);
    CHECK(mixer->volumeOf(-6) == 0);
    CHECK(mixer->volumeOf(-7) == doctest::Approx(.16f));
    CHECK(mixer->volumeOf(-8) == doctest::Approx(.07f));
    scene.settle(*mixer, true, true);
    CHECK(mixer->volumeOf(-7) == doctest::Approx(.16f * .55f));
    CHECK(mixer->volumeOf(-8) == doctest::Approx(.07f * .55f));

    scene.air.exposure = 1;
    scene.sound.update(*mixer, scene.loops, scene.air, .05, false, false);
    CHECK(mixer->playing() == 3);
    scene.settle(*mixer);
    CHECK(mixer->volumeOf(-6) == doctest::Approx(.32f));
    CHECK(mixer->volumeOf(-7) == 0);
    REQUIRE(mixer->once(-5, scene.loops.wind));
    scene.sound.silence(*mixer);
    scene.sound.silence(*mixer);
    CHECK(mixer->playing() == 1);
    CHECK(mixer->volumeOf(-5) > 0);
}

TEST_CASE("Weather audio: missing recordings, a frozen clock and mute cannot start stray loops") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    WeatherMix scene;
    scene.sound.update(*mixer, {}, scene.air, .05, false, false);
    scene.sound.update(*mixer, scene.loops, scene.air, 0, false, false);
    CHECK(mixer->playing() == 0);
    scene.loops.rain.reset();
    scene.sound.update(*mixer, scene.loops, scene.air, .1, false, false);
    REQUIRE(mixer->playing() == 1);
    const auto wind = mixer->volumeOf(-8);
    CHECK(wind > 0);
    CHECK(wind < .20f);
    scene.sound.silence(*mixer);
    for (int i = 0; i < 10; ++i)
        scene.sound.update(*mixer, scene.loops, scene.air, .01, false, false);
    CHECK(mixer->volumeOf(-8) == doctest::Approx(wind));
    mixer->setSoundVolume(0);
    scene.settle(*mixer, true);
    CHECK(mixer->playing() == 0);
    mixer->setSoundVolume(1);
    scene.air.active = false;
    scene.settle(*mixer);
    CHECK(mixer->playing() == 0);
    scene.air.active = true;
    scene.sound.update(*mixer, scene.loops, scene.air, 3600, false, false);
    CHECK(mixer->volumeOf(-8) == doctest::Approx(wind));
}
