#include "mm6r/audio/scene_sounds.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "support/temp_dir.h"

namespace {
using namespace mm6r::audio;
using mm6r::test::TempDir;
namespace fs = std::filesystem;

constexpr std::size_t kRate = 22050;

// Reuse the project's PCM header, replacing the sound with a single impulse.
std::vector<std::byte> pulse(std::size_t frames, std::size_t at = 0) {
    const auto source = foley(Foley::Dip);
    std::vector<std::byte> bytes(source->begin(), source->begin() + 44);
    bytes.resize(44 + frames * 2);
    for (int i = 0; i < 4; ++i) {
        bytes[4 + i] = std::byte(((bytes.size() - 8) >> (8 * i)) & 255);
        bytes[40 + i] = std::byte(((bytes.size() - 44) >> (8 * i)) & 255);
    }
    if (frames)
        bytes.at(45 + 2 * at) = std::byte{0x40};
    return bytes;
}
} // namespace

TEST_CASE("SceneSounds keeps action timing and reads each named file only at opening") {
    const TempDir dir;
    struct Action {
        Foley cue;
        const char* name;
        float at;
    };
    constexpr Action actions[] = {
        {Foley::Dip, "dip", .019f},
        {Foley::WetCoins, "wet_coins", kWetImpacts.silver},
        {Foley::DryCoins, "dry_coins", kDryImpacts.lead},
        {Foley::JarRain, "jar_rain", .009f},
        {Foley::Breath, "breath", .01f},
        {Foley::Lid, "lid", kLidRelease},
        {Foley::BrassTap, "brass_tap", .004f},
        {Foley::Heel, "heel", .008f},
        {Foley::Cord, "cord", .278f},
        {Foley::Hinge, "hinge", .342f},
        {Foley::Thaw, "thaw", .249f},
        {Foley::Honk, "honk", kHonkRelease},
    };
    for (const auto& [cue, name, at] : actions)
        dir.write(std::string(name) + ".wav", pulse(kRate, std::lround(at * kRate)));
    const SceneSounds sounds(dir.path());
    for (const auto& [cue, name, at] : actions) {
        CAPTURE(name);
        REQUIRE(fs::remove(dir.path() / (std::string(name) + ".wav")));
        const auto wave = sounds.action(cue);
        REQUIRE(wave);
        CHECK(*wave == pulse(kRate, std::lround(at * kRate)));
        CHECK(sounds.action(cue) == wave);
    }
    CHECK_FALSE(sounds.action(static_cast<Foley>(-1)));
}

TEST_CASE("SceneSounds picks the right weather and retains both loops and strikes") {
    const TempDir dir;
    for (unsigned i = 0; i < 3; ++i) {
        const auto name = "thunder" + std::to_string(i);
        dir.write(name + "_out.wav", pulse(kRate, 2 * i));
        dir.write(name + "_in.wav", pulse(kRate, 2 * i + 1));
    }
    dir.write("rain_out.wav", pulse(kRate, 10));
    dir.write("rain_in.wav", pulse(kRate, 11));
    dir.write("wind.wav", pulse(16 * kRate));
    const SceneSounds sounds(dir.path());
    dir.write("wind.wav", "replaced");
    for (unsigned i = 0; i < 3; ++i) {
        for (bool indoors : {false, true}) {
            const auto strike = sounds.thunder(i, indoors);
            REQUIRE(strike);
            CHECK(*strike == pulse(kRate, 2 * i + indoors));
            CHECK(sounds.thunder(i + 3, indoors) == strike);
        }
    }
    for (bool indoors : {false, true}) {
        const auto rain = sounds.rain(indoors);
        REQUIRE(rain);
        CHECK(*rain == pulse(kRate, 10 + indoors));
        CHECK(sounds.rain(indoors) == rain);
    }
    REQUIRE(sounds.wind());
    CHECK(*sounds.wind() == pulse(16 * kRate));
    CHECK_FALSE(SceneSounds(dir.path()).wind());
}

TEST_CASE("SceneSounds falls back independently for absent, broken and unrelated files") {
    const TempDir dir;
    const SceneSounds empty(dir.path() / "missing");
    CHECK(empty.action(Foley::Honk) == foley(Foley::Honk));
    CHECK(empty.thunder(4, true) == thunder(1, true));
    CHECK_FALSE(empty.rain(false));
    CHECK_FALSE(empty.wind());

    dir.write("dip.wav", "RIFF");
    dir.write("thunder2_in.wav", pulse(0));
    dir.write("thunder2_out.wav", pulse(kRate));
    dir.write("rain.wav", pulse(kRate));
    dir.write("wind.wav", pulse(16 * kRate + 1));
    fs::create_directory(dir.path() / "rain_in.wav");
    const SceneSounds sounds(dir.path());
    CHECK(sounds.action(Foley::Dip) == foley(Foley::Dip));
    CHECK(sounds.thunder(2, true) == thunder(2, true));
    REQUIRE(sounds.thunder(2, false));
    CHECK(*sounds.thunder(2, false) == pulse(kRate));
    CHECK_FALSE(sounds.rain(false));
    CHECK_FALSE(sounds.rain(true));
    CHECK_FALSE(sounds.wind());
}

TEST_CASE("SceneSounds rejects malformed PCM headers, short reads and trailing data") {
    const TempDir dir;
    for (const int offset : {0, 4, 8, 12, 16, 20, 22, 24, 28, 32, 34, 36, 40}) {
        CAPTURE(offset);
        auto bad = pulse(32);
        bad[offset] ^= std::byte{1};
        dir.write("wind.wav", bad);
        CHECK_FALSE(SceneSounds(dir.path()).wind());
    }
    for (const auto size : {43, 44, 105, 106, 110}) {
        auto bad = pulse(32);
        bad.resize(size);
        dir.write("wind.wav", bad);
        CHECK_FALSE(SceneSounds(dir.path()).wind());
    }
}

TEST_CASE("SceneSounds skips symbolic links to sounds and folders") {
    const TempDir dir;
    dir.write("other/wind.wav", pulse(kRate));
    dir.write("sounds/extra.wav", pulse(kRate));
    std::error_code error;
    fs::create_symlink(dir.path() / "other/wind.wav", dir.path() / "sounds/wind.wav", error);
    if (!error)
        CHECK_FALSE(SceneSounds(dir.path() / "sounds").wind());
    fs::create_directory_symlink(dir.path() / "other", dir.path() / "linked", error);
    if (!error) {
        CHECK_FALSE(SceneSounds(dir.path() / "linked").wind());
        CHECK_FALSE(SceneSounds(dir.path() / "linked/").wind());
    }
}
