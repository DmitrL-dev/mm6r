#include "mm6r/audio/foley.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <numbers>
#include <utility>
#include <vector>

namespace mm6r::audio {
namespace {
constexpr int kRate = 22050;
constexpr float kTurn = 2 * std::numbers::pi_v<float>;

class Sound {
    std::vector<float> samples;
    std::uint32_t seed;

    // Times in seconds. Decay is the time to fall to 1/e of peak amplitude.
    template <class Source>
    void layer(float at, float attack, float decay, float gain, Source source) {
        const int first = std::lround(at * kRate);
        const int count = std::lround((attack + 6 * decay) * kRate);
        if (samples.size() < static_cast<std::size_t>(first + count))
            samples.resize(first + count);
        for (int i = 0; i < count; ++i) {
            const float t = float(i) / kRate;
            const float a = std::min(t / attack, 1.f);
            const float release = std::exp(-std::max(t - attack, 0.f) / decay);
            const float tail = std::min(1.f, (count - 1 - i) / 80.f);
            samples[first + i] += source(t) * gain * a * (2 - a) * release * tail;
        }
    }

public:
    explicit Sound(std::uint32_t initial = 137) : seed(initial) {}

    float random() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) / 16777216.f;
    }

    // One freely decaying mode. A trapped bubble changes pitch fastest
    // immediately after impact as it contracts.
    void ring(float at, float hz, float decay, float gain, float bend = 0) {
        layer(at, .00045f, decay, gain, [=](float t) {
            const float shift = bend == 0 ? 0 : bend * (t + decay * std::expm1(-t / decay));
            return std::sin(kTurn * (hz * t + shift));
        });
    }

    // A damped resonator excited by continuous, locally seeded noise.
    // A narrow band gives moving air in a cavity, a broad one friction.
    void noise(float at, float hz, float width, float decay, float gain, float attack = .0004f) {
        const float angle = kTurn * hz / kRate;
        const float r = std::exp(-.5f * kTurn * width / kRate);
        const float pole = 2 * r * std::cos(angle);
        const float drive = std::sin(angle) * std::sqrt(3 * (1 - r * r));
        float a = 0, b = 0;
        layer(at, attack, decay, gain, [&](float) {
            const float value = pole * a - r * r * b + drive * (2 * random() - 1);
            b = a;
            a = value;
            return a;
        });
    }

    void oak(float at, float gain) {
        noise(at, 1310, 900, .004f, .47f * gain);
        ring(at, 216, .023f, .91f * gain);
        ring(at, 417, .015f, .61f * gain);
        ring(at, 783, .008f, .37f * gain);
        noise(at + .006f, 338, 176, .012f, .19f * gain);
    }

    void drop(float at, float hz, float gain) {
        noise(at, 3010, 1960, .0028f, .35f * gain);
        ring(at + .002f, hz, .014f, gain, .65f * hz);
        ring(at + .013f, hz * 1.71f, .009f, .29f * gain, .38f * hz);
    }

    Wave finish(float peak, Wave* indoors = nullptr) {
        // Short, unequal early reflections soften the tail of small impacts.
        const auto n = samples.size();
        samples.resize(n + 608);
        for (std::size_t i = n; i-- > 0;) {
            samples[i + 187] += .071f * samples[i];
            samples[i + 349] -= .043f * samples[i];
            samples[i + 607] += .025f * samples[i];
        }
        float maximum = 0;
        for (auto v : samples)
            maximum = std::max(maximum, std::abs(v));
        const float scale = peak * 32767 / std::max(maximum, .001f);
        auto wave = encode(scale);
        if (indoors) {
            // Two low-pass stages near 550 and 950 Hz. Keep the outdoor
            // scale so the lost energy stays lost after filtering.
            float wall = 0, room = 0;
            for (float& v : samples) {
                wall += .145f * (v - wall);
                room += .24f * (wall - room);
                v = room;
            }
            *indoors = encode(.55f * scale);
        }
        return wave;
    }

private:
    Wave encode(float scale) const {
        const auto bytes = static_cast<std::uint32_t>(2 * samples.size());
        std::vector<std::byte> out;
        out.reserve(44 + bytes);
        const auto put = [&](std::uint32_t value, int length) {
            for (int i = 0; i < length; ++i)
                out.push_back(static_cast<std::byte>((value >> (8 * i)) & 255u));
        };
        const auto tag = [&](const char* text) {
            while (*text)
                out.push_back(static_cast<std::byte>(*text++));
        };
        tag("RIFF");
        put(bytes + 36, 4);
        tag("WAVEfmt ");
        put(16, 4);
        put(1, 2);
        put(1, 2);
        put(kRate, 4);
        put(2 * kRate, 4);
        put(2, 2);
        put(16, 2);
        tag("data");
        put(bytes, 4);
        for (float v : samples)
            put(static_cast<std::uint16_t>(std::lround(v * scale)), 2);
        return std::make_shared<const std::vector<std::byte>>(std::move(out));
    }
};

void honk(Sound& s) {
    // A little down brushing against the palm before it opens.
    s.noise(0, 3180, 2480, .046f, .016f, .032f);
    s.noise(.122f, 1290, 880, .053f, .012f, .058f);
    s.noise(.322f, 2470, 1840, .046f, .021f, .104f);

    // A catch in the throat, then air escaping around the voiced call.
    constexpr float at = kHonkRelease;
    s.noise(at, 1580, 1320, .012f, .22f, .009f);
    s.noise(at + .004f, 635, 380, .015f, .19f, .006f);
    s.noise(at + .012f, 2040, 1620, .060f, .145f, .071f);
    s.noise(at + .157f, 1050, 820, .034f, .125f, .075f);

    // Each pulse excites short resonances that shift as the beak opens.
    // Alternate slightly weaker pulses, roughest as the breath runs out.
    float alternate = 1;
    for (float t = .007f; t < .33f;) {
        const float air = std::min(1.f, (.33f - t) / .12f);
        const float open = (1 - std::exp(-t / .031f)) * air;
        const float rough = .115f + .165f * (1 - open);
        const float strength = open * (.78f + .36f * s.random()) * (1 + alternate * rough);
        s.ring(at + t, 535 + 308 * open, .0012f, strength);
        s.ring(at + t, 1550 - 287 * open, .00093f, .72f * strength);
        s.ring(at + t, 2360 + 253 * open, .00065f, .39f * strength * open);
        const float rate = 302 + 172 * open - 238 * t;
        t += (1 + rough * (s.random() - .5f)) / rate;
        alternate = -alternate;
    }
}

Wave make(Foley cue) {
    Sound s;
    float peak = .72f;
    switch (cue) {
    case Foley::Dip:
        s.ring(.005f, 2326, .022f, .19f);
        s.noise(.014f, 891, 577, .039f, .46f, .007f);
        s.drop(.019f, 583, .91f);
        s.drop(.038f, 812, .57f);
        s.drop(.077f, 479, .69f);
        s.ring(.125f, 716, .038f, .31f);
        s.ring(.126f, 1497, .021f, .18f);
        s.drop(.194f, 1143, .22f);
        break;
    case Foley::WetCoins:
        s.oak(kWetImpacts.silver, 1);
        s.oak(kWetImpacts.lead, .93f);
        // The damp cloth lifts with the first coin, then slips free.
        // Layer it last to keep the seeded noise of both knocks intact.
        s.noise(.006f, 770, 430, .014f, .061f, .026f);
        s.noise(.035f, 1960, 1300, .010f, .025f, .012f);
        break;
    case Foley::DryCoins:
        s.noise(.003f, 1783, 1400, .031f, .15f, .043f);
        s.noise(.061f, 3450, 2850, .029f, .093f, .032f);
        s.noise(.106f, 920, 593, .025f, .12f, .016f);
        s.oak(kDryImpacts.silver, .55f);
        s.ring(kDryImpacts.silver, 2847, .065f, .84f);
        s.ring(kDryImpacts.silver, 4721, .041f, .62f);
        s.ring(kDryImpacts.silver + .004f, 6814, .019f, .24f);
        s.noise(kDryImpacts.silver + .020f, 3250, 920, .005f, .22f);
        s.oak(kDryImpacts.lead, .88f);
        break;
    case Foley::JarRain:
        peak = .44f;
        for (float t = .009f; t < 1.47f; t += .024f + .078f * s.random()) {
            const float g = (.09f + .23f * s.random()) * (t > .51f && t < 1.13f ? .36f : 1.f);
            s.noise(t, 3610, 2340, .002f, g);
            s.ring(t, 1973, .017f, g);
            s.ring(t, 3381, .008f, g * (.28f + s.random()));
        }
        s.noise(.448f, 127, 107, .108f, .59f, .075f);
        s.noise(.577f, 242, 154, .059f, .21f, .036f);
        s.noise(.666f, 74, 61, .093f, .44f, .071f);
        break;
    case Foley::Breath:
        peak = .38f;
        s.noise(.01f, 1030, 850, .072f, .38f, .057f);
        s.noise(.025f, 306, 42, .089f, .82f, .103f);
        s.noise(.138f, 276, 26, .081f, .58f, .065f);
        s.noise(.204f, 1680, 1240, .048f, .16f, .039f);
        break;
    case Foley::Lid:
        s.noise(.01f, 836, 430, .026f, .23f, .083f);
        s.noise(.064f, 2280, 900, .015f, .12f, .025f);
        s.ring(kLidRelease, 427, .019f, .95f, -216);
        s.noise(.117f, 491, 370, .029f, .51f);
        s.ring(.124f, 1737, .034f, .26f);
        break;
    case Foley::BrassTap:
        s.noise(.004f, 3370, 2720, .002f, .75f);
        s.ring(.004f, 1129, .094f, .81f);
        s.ring(.004f, 2593, .073f, .62f);
        s.ring(.004f, 4147, .049f, .44f);
        s.ring(.005f, 6290, .023f, .26f);
        s.ring(.016f, 2621, .035f, .18f);
        break;
    case Foley::Heel:
        s.oak(.008f, .58f);
        s.noise(.009f, 136, 112, .036f, .74f);
        s.ring(.015f, 91, .046f, 1);
        s.noise(.063f, 497, 448, .016f, .22f);
        s.noise(.118f, 754, 431, .041f, .19f, .023f);
        s.drop(.143f, 811, .28f);
        s.drop(.206f, 674, .16f);
        s.drop(.299f, 904, .095f);
        break;
    case Foley::Cord:
        s.noise(.006f, 1410, 1060, .035f, .39f, .067f);
        for (float t = .092f; t < .29f; t += .012f + .028f * s.random()) {
            s.ring(t, 394 + 652 * t, .009f, .22f + .38f * s.random(), -90);
            s.noise(t, 993, 610, .005f, .15f);
        }
        s.oak(.278f, .46f);
        s.ring(.279f, 123, .046f, .73f, -24);
        break;
    case Foley::Hinge:
        s.noise(.007f, 715, 200, .047f, .32f, .03f);
        for (float t = .035f; t < .317f; t += .006f + .017f * s.random()) {
            const float hz = 1124 + 311 * std::sin(16 * t) + 85 * s.random();
            s.ring(t, hz, .012f, .26f + .34f * s.random(), -174);
            s.ring(t, 2.32f * hz, .006f, .21f);
        }
        s.noise(.342f, 2470, 1330, .004f, .65f);
        s.ring(.342f, 1847, .026f, .48f);
        break;
    case Foley::Thaw:
        s.noise(.003f, 3840, 2910, .002f, .83f);
        s.ring(.005f, 2135, .006f, .56f, 453);
        s.noise(.017f, 4690, 2820, .0017f, .38f);
        s.drop(.249f, 728, .87f);
        break;
    case Foley::Honk:
        peak = .34f;
        honk(s);
        break;
    }
    return s.finish(peak);
}

struct Strike {
    float split, branch, roll, ridge, echo;
};

constexpr std::array kStrikes{Strike{.026f, .126f, .344f, .636f, .948f},
                              Strike{.086f, .181f, .452f, .798f, 1.197f},
                              Strike{.019f, .223f, .369f, .945f, 1.417f}};

Wave makeThunder(unsigned index, Wave& indoors) {
    const auto t = kStrikes[index];
    Sound s(809 + index * 7919);
    // Lay down the longest layer first. Later additions fit in that buffer.
    // Successive returns are broader in time and lose their upper bands.
    s.noise(t.echo, 53, 65, .132f, .28f, .087f);
    s.noise(t.echo, 112, 131, .092f, .12f, .055f);
    s.noise(t.ridge, 67, 89, .151f, .44f, .052f);
    s.noise(t.ridge, 158, 213, .086f, .19f, .037f);
    s.noise(t.roll, 86, 104, .182f, .60f, .036f);
    s.noise(t.roll, 218, 250, .076f, .31f, .014f);

    // The near channel cracks first. Its forks arrive separately, above
    // a much slower pressure wave. All bands are driven by noise.
    s.noise(.001f, 2310, 3090, .010f, .61f, .0015f);
    s.noise(.002f, 631, 804, .038f, .68f, .002f);
    s.noise(.005f, 188, 211, .109f, .94f, .009f);
    s.noise(.012f, 73, 94, .205f, 1.08f, .027f);
    s.noise(t.split, 1440, 1880, .018f, .47f, .002f);
    s.noise(t.split, 317, 460, .051f, .66f, .005f);
    s.noise(t.branch, 761, 925, .028f, .43f, .003f);
    s.noise(t.branch, 123, 148, .136f, .76f, .016f);
    return s.finish(.74f, &indoors);
}
} // namespace

Wave foley(Foley cue) {
    struct Slot {
        std::once_flag ready;
        Wave wave;
    };
    static std::array<Slot, static_cast<std::size_t>(Foley::Honk) + 1> cache;
    const auto i = static_cast<std::size_t>(cue);
    if (i >= cache.size())
        return {};
    auto& slot = cache[i];
    std::call_once(slot.ready, [&] { slot.wave = make(cue); });
    return slot.wave;
}

Wave thunder(unsigned variant, bool indoors) {
    struct Slot {
        std::once_flag ready;
        Wave outside, inside;
    };
    static std::array<Slot, kStrikes.size()> cache;
    const auto index = variant % static_cast<unsigned>(cache.size());
    auto& slot = cache[index];
    std::call_once(slot.ready, [&] { slot.outside = makeThunder(index, slot.inside); });
    return indoors ? slot.inside : slot.outside;
}
} // namespace mm6r::audio
