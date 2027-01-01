#include "mm6r/audio/mixer.h"
#include "mm6r/audio/sound_bank.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

#include "support/data_path.h"

using mm6r::audio::Mixer;
using mm6r::audio::Place;
using mm6r::audio::Wave;

namespace {

void put(std::vector<std::byte>& out, std::uint32_t value, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i) {
        out.push_back(static_cast<std::byte>((value >> (8U * i)) & 0xFFU));
    }
}

void putTag(std::vector<std::byte>& out, const char* tag) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::byte>(tag[i]));
    }
}

// A WAV file of `samples` silent 16-bit mono samples at 22050 Hz.
Wave silence(std::uint32_t samples) {
    std::vector<std::byte> out;
    putTag(out, "RIFF");
    put(out, 36 + (samples * 2), 4);
    putTag(out, "WAVE");
    putTag(out, "fmt ");
    put(out, 16, 4);
    put(out, 1, 2); // PCM
    put(out, 1, 2); // mono
    put(out, 22050, 4);
    put(out, 22050 * 2, 4);
    put(out, 2, 2);
    put(out, 16, 2);
    putTag(out, "data");
    put(out, samples * 2, 4);
    out.insert(out.end(), std::size_t{samples} * 2, std::byte{0});
    return std::make_shared<const std::vector<std::byte>>(std::move(out));
}

} // namespace

TEST_CASE("Mixer plays a sound once, from the listener or a place, and lets it go when it ends") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto tenth = silence(2205); // 0.1 s
    CHECK(mixer->play(tenth));
    CHECK(mixer->play(tenth, 0.5f, Place{.at = {100.0f, 0.0f, 0.0f}, .near = 64.0f, .far = 2048.0f}));
    CHECK(mixer->playing() == 2);
    mixer->listen({0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f});
    mixer->update(0.05f);
    CHECK(mixer->playing() == 2);
    mixer->update(0.1f);
    CHECK(mixer->playing() == 0);
}

TEST_CASE("Mixer tells how far the sound of a key is, and nothing without one or past its end") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    constexpr int kKey = 7;
    CHECK_FALSE(mixer->timeOf(kKey).has_value());
    REQUIRE(mixer->once(kKey, silence(22050))); // a second
    REQUIRE(mixer->timeOf(kKey).has_value());
    CHECK(*mixer->timeOf(kKey) == doctest::Approx(0.0));
    mixer->update(0.25f);
    REQUIRE(mixer->timeOf(kKey).has_value());
    CHECK(*mixer->timeOf(kKey) > 0.2);
    CHECK(*mixer->timeOf(kKey) < 0.35);
    mixer->update(1.0f);
    CHECK_FALSE(mixer->timeOf(kKey).has_value());
}

TEST_CASE("Mixer plays music from a file over and over, from a time in, paused and stopped") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto file = std::filesystem::temp_directory_path() / "mm6r-test-music.wav";
    {
        const auto wave = silence(22050); // a second
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(wave->data()), static_cast<std::streamsize>(wave->size()));
    }
    CHECK_FALSE(mixer->musicTime().has_value());
    REQUIRE(mixer->music(file, 0.5));
    REQUIRE(mixer->musicTime().has_value());
    CHECK(*mixer->musicTime() >= 0.49);
    mixer->update(2.25f); // round twice and on: it goes on
    REQUIRE(mixer->musicTime().has_value());
    CHECK(*mixer->musicTime() < 1.0);
    const double at = *mixer->musicTime();
    mixer->pauseMusic(true);
    mixer->update(0.25f);
    CHECK(*mixer->musicTime() == doctest::Approx(at));
    mixer->pauseMusic(false);
    mixer->update(0.1f);
    CHECK(*mixer->musicTime() > at);
    mixer->setMusicVolume(0.5f);
    CHECK(mixer->playing() == 0); // music is not a sound
    mixer->stopMusic();
    CHECK_FALSE(mixer->musicTime().has_value());
    // Once, it ends; the one going out is let go.
    REQUIRE(mixer->music(file, 0.0, false, 0.05));
    CHECK_FALSE(mixer->musicEnded());
    mixer->update(2.0f);
    CHECK(mixer->musicEnded());
    REQUIRE(mixer->music(file, 0.0, true, 0.05));
    mixer->update(2.0f);
    CHECK_FALSE(mixer->musicEnded());
    mixer->stopMusic(0.05);
    CHECK_FALSE(mixer->musicTime().has_value());
    mixer->update(0.2f);
    CHECK_FALSE(mixer->music(file.parent_path() / "mm6r-no-such-music.wav", 0.0));
    CHECK_FALSE(mixer->musicTime().has_value());
    std::filesystem::remove(file);
}

TEST_CASE("Mixer loops a sound by its key till it is stopped or another takes its place") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto grass = silence(2205);
    const auto road = silence(1000);
    mixer->loop(1, grass);
    mixer->loop(1, grass); // goes on
    CHECK(mixer->playing() == 1);
    mixer->update(0.5f);
    CHECK(mixer->playing() == 1);
    mixer->loop(1, road);
    CHECK(mixer->playing() == 1);
    mixer->stop(1);
    mixer->stop(1);
    CHECK(mixer->playing() == 0);
}

TEST_CASE("Mixer changes a running loop's level through silence and under the sound slider") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto wave = silence(2205);
    mixer->setSoundVolume(0.5f);
    mixer->loop(-7, wave, 0.0f);
    REQUIRE(mixer->once(1, wave, 0.4f));
    REQUIRE(mixer->say(2, wave, 0.3f));
    mixer->update(0.06f);
    CHECK(mixer->playing() == 3);
    CHECK(mixer->volumeOf(-7) == 0.0f);
    mixer->loop(-7, wave, 0.8f);
    CHECK(mixer->volumeOf(-7) == doctest::Approx(0.4f));
    CHECK(mixer->volumeOf(1) == doctest::Approx(0.2f));
    CHECK(mixer->volumeOf(2) == doctest::Approx(0.3f));
    mixer->loop(-7, wave, -1.0f);
    mixer->update(0.06f);
    CHECK(mixer->playing() == 1); // Only the silent loop outlasts the tenth of a second.
    CHECK(mixer->volumeOf(-7) == 0.0f);
    mixer->setSoundVolume(0.0f);
    mixer->loop(-7, wave, 0.6f);
    CHECK(mixer->volumeOf(-7) == 0.0f);
    mixer->setSoundVolume(0.25f);
    CHECK(mixer->volumeOf(-7) == doctest::Approx(0.15f));
    mixer->loop(-7, wave, 2.0f);
    CHECK(mixer->volumeOf(-7) == doctest::Approx(0.25f));
    mixer->loop(-7, wave, 0.0f);
    CHECK(mixer->volumeOf(-7) == 0.0f);
    mixer->stop(-7);
    CHECK(mixer->playing() == 0);
}

TEST_CASE("Mixer changes a playing sound's level without restarting it or moving it") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto tenth = silence(2205);
    mixer->setSoundVolume(0.5f);
    mixer->setVoiceVolume(0.25f);
    REQUIRE(mixer->once(-5, tenth));
    REQUIRE(mixer->say(5, tenth, 0.0f));
    mixer->setBehind({.gain = 0.25f});
    mixer->loop(7, tenth, 0.5f, Place{.at = {-10, 0, 0}, .near = 20, .far = 80});
    mixer->update(0.06f);
    CHECK(mixer->setLevel(-5, 0.4f));
    CHECK(mixer->setLevel(5, 0.08f));
    CHECK(mixer->setLevel(7, 2.0f));
    CHECK(mixer->volumeOf(-5) == doctest::Approx(0.2f));
    CHECK(mixer->volumeOf(5) == doctest::Approx(0.02f));
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.125f));
    mixer->update(0.06f);
    CHECK_FALSE(mixer->setLevel(-5, 1.0f));
    CHECK_FALSE(mixer->setLevel(99, 1.0f));
    CHECK(mixer->playing() == 1);
    CHECK(mixer->volumeOf(-5) == 0.0f);
    mixer->listen({0, 0, 0}, {-1, 0, 0});
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.5f));
}

TEST_CASE("Mixer follows a loop's changing place and level and lets it return to the listener") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto wave = silence(2205);
    const Place back{.at = {-10, 0, 0}, .near = 20, .far = 80};
    const Place front{.at = {10, 0, 0}, .near = 15, .far = 60};
    mixer->setBehind({.gain = 0.25f, .cutoff = 2000});
    mixer->listen({0, 0, 0}, {1, 0, 0});
    mixer->loop(7, wave, 0.8f, back);
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.2f));
    mixer->loop(7, wave, 0.4f, front);
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.4f));
    mixer->update(0.05f);
    mixer->loop(7, wave, 0.4f, back);
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.1f));
    mixer->loop(7, wave, 0.4f);
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.4f));
    mixer->setSoundVolume(0.5f);
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.2f));
    mixer->loop(7, wave, 0.4f, back);
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.05f));
    mixer->listen({0, 0, 0}, {-1, 0, 0});
    CHECK(mixer->volumeOf(7) == doctest::Approx(0.2f));
    mixer->update(0.2f);
    CHECK(mixer->playing() == 1);
}

TEST_CASE("Mixer plays a sound once by its key till it ends, is stopped or another takes its place") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto tenth = silence(2205);
    CHECK(mixer->once(3, tenth));
    CHECK(mixer->once(3, tenth)); // the first stops
    CHECK(mixer->playing() == 1);
    mixer->update(0.2f);
    CHECK(mixer->playing() == 0); // ended, let go
    mixer->stop(3);
    CHECK(mixer->once(3, tenth));
    mixer->stop(3);
    CHECK(mixer->playing() == 0);
    CHECK_FALSE(mixer->once(3, nullptr));
}

TEST_CASE("Mixer reuses keys for loops and one-shots after completion, stop or a failed start") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto tenth = silence(2205);
    mixer->loop(0, tenth, 0.5f);
    REQUIRE(mixer->once(-4, tenth));
    REQUIRE(mixer->play(tenth));
    mixer->update(0.2f);
    CHECK(mixer->playing() == 1);
    CHECK(mixer->volumeOf(-4) == 0.0f);
    CHECK(mixer->volumeOf(0) == doctest::Approx(0.5f));

    mixer->loop(-4, tenth);
    REQUIRE(mixer->once(0, tenth));
    mixer->update(0.2f);
    CHECK(mixer->playing() == 1);
    CHECK(mixer->volumeOf(0) == 0.0f);
    CHECK(mixer->volumeOf(-4) == doctest::Approx(1.0f));

    const auto invalid = std::make_shared<const std::vector<std::byte>>(16, std::byte{7});
    CHECK_FALSE(mixer->once(-4, invalid));
    CHECK(mixer->playing() == 0);
    mixer->stop(-4);
    REQUIRE(mixer->once(-4, tenth));
    mixer->stop(-4);
    CHECK(mixer->playing() == 0);
}

TEST_CASE("Mixer: a speaker goes on with what it says, and breaks off for something else") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto line = silence(2205); // 0.1 s
    const auto other = silence(4410);
    CHECK(mixer->say(5, line));
    mixer->update(0.06f);
    CHECK(mixer->say(5, line)); // goes on, not begun anew
    CHECK(mixer->playing() == 1);
    mixer->update(0.06f);
    CHECK(mixer->playing() == 0);
    CHECK(mixer->say(5, line)); // ended: again
    CHECK(mixer->say(5, other));
    CHECK(mixer->playing() == 1);
    CHECK(mixer->say(6, line)); // another speaker
    CHECK(mixer->playing() == 2);
    CHECK_FALSE(mixer->say(7, nullptr));
}

TEST_CASE("Mixer starts keyed sounds and speech at their own levels even when muted") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto tenth = silence(2205);
    mixer->setVolume(0.5f);
    mixer->setSoundVolume(0.0f);
    mixer->setVoiceVolume(0.6f);
    REQUIRE(mixer->once(-4, tenth));
    REQUIRE(mixer->say(1, tenth, 0.5f));
    CHECK(mixer->playing() == 2);
    // volumeOf reports the level before the master gain at the output.
    CHECK(mixer->volumeOf(-4) == 0.0f);
    CHECK(mixer->volumeOf(1) == doctest::Approx(0.3f));
    mixer->setSoundVolume(0.4f);
    mixer->setVoiceVolume(0.0f);
    REQUIRE(mixer->once(-4, tenth, 0.5f));
    REQUIRE(mixer->once(2, tenth, 0.0f));
    REQUIRE(mixer->say(3, tenth));
    CHECK(mixer->volumeOf(-4) == doctest::Approx(0.2f));
    CHECK(mixer->volumeOf(2) == 0.0f);
    CHECK(mixer->volumeOf(3) == 0.0f);
    mixer->setVolume(0.0f);
    CHECK(mixer->volumeOf(-4) == doctest::Approx(0.2f));
    CHECK(mixer->playing() == 4);
    mixer->update(0.2f);
    CHECK(mixer->playing() == 0);
}

TEST_CASE("Mixer: the sounds and the voices said each by their own volume, those playing too") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    const auto line = silence(22050); // 1 s
    CHECK(mixer->once(1, line, 0.5f));
    CHECK(mixer->say(2, line, 0.5f));
    CHECK(mixer->volumeOf(1) == doctest::Approx(0.5f));
    CHECK(mixer->volumeOf(2) == doctest::Approx(0.5f));
    mixer->setSoundVolume(0.4f);
    mixer->setVoiceVolume(0.0f);
    CHECK(mixer->soundVolume() == doctest::Approx(0.4f));
    CHECK(mixer->volumeOf(1) == doctest::Approx(0.2f));
    CHECK(mixer->volumeOf(2) == doctest::Approx(0.0f));
    CHECK(mixer->say(3, line));
    CHECK(mixer->volumeOf(3) == doctest::Approx(0.0f));
    mixer->setVoiceVolume(2.0f);
    CHECK(mixer->voiceVolume() == doctest::Approx(1.0f));
    CHECK(mixer->volumeOf(2) == doctest::Approx(0.5f));
    CHECK(mixer->volumeOf(9) == doctest::Approx(0.0f)); // none
}

TEST_CASE("Mixer plays a sound higher in less time") {
    const auto tenth = silence(2205);
    for (const float pitch : {1.0f, 2.0f}) {
        CAPTURE(pitch);
        const auto mixer = Mixer::open(true);
        REQUIRE(mixer != nullptr);
        CHECK(mixer->play(tenth, 1.0f, std::nullopt, pitch));
        mixer->update(0.07f);
        mixer->update();
        CHECK(mixer->playing() == (pitch > 1.0f ? 0 : 1));
    }
}

TEST_CASE("Mixer plays a sound from behind the listener quieter and duller, and goes on") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    mixer->setBehind({.gain = 0.5f, .cutoff = 2000.0f});
    mixer->listen({0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f});
    const auto tenth = silence(2205);
    CHECK(mixer->play(tenth, 1.0f, Place{.at = {-500.0f, 0.0f, 0.0f}, .near = 0.0f, .far = 4096.0f}));
    mixer->loop(7, tenth, 1.0f, Place{.at = {0.0f, -500.0f, 0.0f}, .near = 0.0f, .far = 4096.0f});
    mixer->listen({0.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}); // turned to it
    mixer->update(0.05f);
    CHECK(mixer->playing() == 2);
    mixer->update(0.1f);
    CHECK(mixer->playing() == 1); // the loop goes on
}

TEST_CASE("Mixer refuses what is not a sound") {
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    CHECK_FALSE(mixer->play(nullptr));
    CHECK_FALSE(mixer->play(std::make_shared<const std::vector<std::byte>>(16, std::byte{7})));
    CHECK(mixer->playing() == 0);
}

TEST_CASE("data: SoundBank gives the original's sounds by their numbers" *
          doctest::skip(!mm6r::test::hasData())) {
    auto bank = mm6r::audio::SoundBank::open(*mm6r::test::dataPath());
    REQUIRE(bank.ok());
    const auto fire = bank.value().wave(4); // campfire
    REQUIRE(fire != nullptr);
    CHECK(bank.value().wave(4) == fire); // kept
    CHECK(bank.value().wave(3) == nullptr);
    CHECK(bank.value().wave(998) != nullptr); // the party's death
    CHECK(bank.value().wave(999) != nullptr); // the story before a new game
    // By its name, one the table has no number for (Dark Containment's).
    const auto named = bank.value().waveNamed("41rockblast02");
    REQUIRE(named != nullptr);
    CHECK(bank.value().waveNamed("41rockblast02") == named); // kept
    CHECK(bank.value().waveNamed("no such sound") == nullptr);
    const auto mixer = Mixer::open(true);
    REQUIRE(mixer != nullptr);
    CHECK(mixer->play(fire));
}
