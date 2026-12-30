#include "mm6r/audio/foley.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace {
using mm6r::audio::Foley;
using mm6r::audio::foley;
using mm6r::audio::thunder;
using mm6r::audio::Wave;

constexpr std::array kCues{Foley::Dip,    Foley::WetCoins, Foley::DryCoins, Foley::JarRain,
                           Foley::Breath, Foley::Lid,      Foley::BrassTap, Foley::Heel,
                           Foley::Cord,   Foley::Hinge,    Foley::Thaw,     Foley::Honk};
constexpr int kRate = 22050;

std::uint32_t readLE(const Wave& wave, std::size_t offset, int bytes = 2) {
    std::uint32_t word = 0;
    for (int i = 0; i < bytes; ++i)
        word |= std::to_integer<std::uint32_t>(wave->at(offset + i)) << (8 * i);
    return word;
}

int sample(const Wave& wave, int i) {
    return static_cast<std::int16_t>(readLE(wave, 44 + 2 * i));
}

struct Window {
    double power = 0, brightness = 0;
    double peakAt = 0;
};

// High-frequency energy relative to all energy distinguishes the ring of
// the first dry coin from the soft knocks, independent of playback level.
Window measure(const Wave& wave, double start, double end) {
    const int a = static_cast<int>(start * kRate), b = static_cast<int>(end * kRate);
    Window w;
    double peak = 0;
    for (int i = a; i < b; ++i) {
        const double value = sample(wave, i);
        const double change = value - sample(wave, i - 1);
        w.power += value * value;
        w.brightness += change * change;
        if (std::abs(value) > peak) {
            peak = std::abs(value);
            w.peakAt = double(i) / kRate;
        }
    }
    w.brightness /= std::max(1.0, w.power);
    w.power /= b - a;
    return w;
}
} // namespace

TEST_CASE("Foley generates short mono PCM sounds with headroom and quiet ends") {
    for (const auto cue : kCues) {
        CAPTURE(static_cast<int>(cue));
        const auto wave = foley(cue);
        REQUIRE(wave != nullptr);
        REQUIRE(wave->size() > 44 + kRate / 5);
        REQUIRE(wave->size() < 44 + kRate * 4);
        CHECK(wave->size() % 2 == 0);
        CHECK(std::memcmp(wave->data(), "RIFF", 4) == 0);
        CHECK(readLE(wave, 4, 4) == wave->size() - 8);
        CHECK(std::memcmp(wave->data() + 8, "WAVEfmt ", 8) == 0);
        CHECK(readLE(wave, 16, 4) == 16);
        CHECK(readLE(wave, 20) == 1);
        CHECK(readLE(wave, 22) == 1);
        CHECK(readLE(wave, 24, 4) == kRate);
        CHECK(readLE(wave, 28, 4) == 2 * kRate);
        CHECK(readLE(wave, 32) == 2);
        CHECK(readLE(wave, 34) == 16);
        CHECK(std::memcmp(wave->data() + 36, "data", 4) == 0);
        CHECK(readLE(wave, 40, 4) == wave->size() - 44);
        const auto count = static_cast<int>((wave->size() - 44) / 2);
        int peak = 0;
        for (int i = 0; i < count; ++i)
            peak = std::max(peak, std::abs(sample(wave, i)));
        CHECK(peak > 5000);
        CHECK(peak < 30000);
        CHECK(sample(wave, 0) == 0);
        CHECK(sample(wave, count - 1) == 0);
    }
}

TEST_CASE("Foley keeps one immutable wave per action even between plays") {
    for (std::size_t i = 0; i < kCues.size(); ++i) {
        const std::weak_ptr<const std::vector<std::byte>> held = foley(kCues[i]);
        REQUIRE_FALSE(held.expired());
        const auto wave = foley(kCues[i]);
        CHECK(held.lock() == wave);
        for (std::size_t j = 0; j < i; ++j)
            CHECK(*wave != *foley(kCues[j]));
    }
}

TEST_CASE("Foley wet coins thud alike, dry coins rustle then ring then thud") {
    const auto wet = foley(Foley::WetCoins), dry = foley(Foley::DryCoins);
    constexpr auto hits = mm6r::audio::kWetImpacts;
    const auto minimum = static_cast<std::size_t>(kRate * (hits.lead + .15));
    REQUIRE(wet->size() > 44 + 2 * minimum);
    REQUIRE(dry->size() > 44 + 2 * kRate * 6 / 10);
    const auto lift = measure(wet, .01, .12);
    const auto a = measure(wet, hits.silver, hits.silver + .09);
    const auto b = measure(wet, hits.lead, hits.lead + .09);
    CHECK(lift.power > 1000);
    CHECK(lift.power < a.power * .08);
    CHECK(std::abs(a.peakAt - hits.silver) < .003);
    CHECK(std::abs(b.peakAt - hits.lead) < .003);
    CHECK(std::abs(b.peakAt - a.peakAt - .30) < .01);
    CHECK(a.power > b.power * .5);
    CHECK(a.power < b.power * 2);
    CHECK(measure(wet, hits.silver + .14, hits.lead - .02).power < a.power * .01);
    const auto cloth = measure(dry, .02, .16);
    const auto ring = measure(dry, .20, .30), thud = measure(dry, .50, .60);
    CHECK(cloth.power > 1000);
    CHECK(cloth.power < ring.power);
    CHECK(thud.power > 1000);
    CHECK(ring.brightness > 3 * std::max({a.brightness, b.brightness, thud.brightness}));
    CHECK(measure(dry, .25, .30).power > 3 * measure(dry, .55, .60).power);
}

TEST_CASE("Foley: a faint rustle precedes one short honk when the hand opens") {
    const auto wave = foley(Foley::Honk);
    REQUIRE(wave);
    const double end = double(wave->size() - 44) / (2 * kRate);
    REQUIRE(end > .85);
    CHECK(end < 1);
    constexpr double at = mm6r::audio::kHonkRelease;
    const auto rustle = measure(wave, .001, .10);
    const auto onset = measure(wave, at, at + .035);
    const auto call = measure(wave, at + .04, at + .18);
    CHECK(rustle.power > 100);
    CHECK(measure(wave, .001, at).power < .01 * onset.power);
    CHECK(onset.power > .025 * call.power);
    CHECK(call.brightness < rustle.brightness * .5);
    CHECK(measure(wave, at + .21, at + .26).power > .1 * call.power);
    CHECK(measure(wave, .82, end).power < .001 * call.power);
}

TEST_CASE("Foley decodes and ends through the mixer without a device") {
    const auto mixer = mm6r::audio::Mixer::open(true);
    REQUIRE(mixer != nullptr);
    for (const auto cue : kCues) {
        CAPTURE(static_cast<int>(cue));
        REQUIRE(mixer->play(foley(cue)));
        mixer->update(.05f);
        CHECK(mixer->playing() == 1);
        mixer->update(2);
        CHECK(mixer->playing() == 0);
    }
}

TEST_CASE("Thunder has three cached strikes with a sharp onset and a low, distant return") {
    for (unsigned i = 0; i < 3; ++i) {
        CAPTURE(i);
        const auto outside = thunder(i, false);
        const auto inside = thunder(i, true);
        REQUIRE(outside);
        REQUIRE(inside);
        CHECK(thunder(i + 3, false) == outside);
        CHECK(thunder(i + 3, true) == inside);
        for (unsigned j = 0; j < i; ++j)
            CHECK(*outside != *thunder(j, false));
        REQUIRE(outside->size() == inside->size());
        REQUIRE(outside->size() > 44 + 2 * kRate * 16 / 10);
        const int count = static_cast<int>((outside->size() - 44) / 2);
        REQUIRE(count <= kRate * 24 / 10);
        const double end = double(count) / kRate;
        for (const auto& wave : {outside, inside}) {
            CHECK(readLE(wave, 22) == 1);
            CHECK(readLE(wave, 24, 4) == kRate);
            CHECK(readLE(wave, 34) == 16);
            CHECK(sample(wave, 0) == 0);
            CHECK(sample(wave, count - 1) == 0);
            CHECK(measure(wave, end - .05, end).power < 1000);
            int peak = 0;
            for (int j = 0; j < count; ++j)
                peak = std::max(peak, std::abs(sample(wave, j)));
            CHECK(peak > 5000);
            CHECK(peak < 30000);
        }
        const auto crack = measure(outside, .001, .16);
        const auto echo = measure(outside, .90, 1.56);
        CHECK(echo.power > 10000);
        CHECK(echo.power < .25 * crack.power);
        CHECK(echo.brightness < .2 * crack.brightness);
        CHECK(measure(inside, .001, .16).brightness < .4 * crack.brightness);
        CHECK(measure(inside, .90, 1.56).power > .1 * echo.power);
        CHECK(measure(inside, .001, end).power < .4 * measure(outside, .001, end).power);
    }
}

TEST_CASE("Thunder stops after the full return without an audio device") {
    const auto mixer = mm6r::audio::Mixer::open(true);
    REQUIRE(mixer);
    for (unsigned i = 0; i < 3; ++i) {
        CAPTURE(i);
        const auto wave = thunder(i, false);
        REQUIRE(mixer->once(-5, wave));
        const float duration = float(wave->size() - 44) / (2 * kRate);
        mixer->update(duration - .05f);
        CHECK(mixer->playing() == 1);
        mixer->update(.1f);
        CHECK(mixer->playing() == 0);
    }
}
