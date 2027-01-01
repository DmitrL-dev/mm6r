#pragma once

#include "mm6r/assets/atmosphere.h"
#include "mm6r/audio/mixer.h"

#include <algorithm>
#include <cmath>

namespace mm6r::app {

// The same three voices follow the listener across a threshold. Only their
// gains change. Mixer applies SoundVolume to them and keeps each playhead.
class WeatherAudio {
public:
    struct Loops {
        audio::Wave rain, window, wind;
    };

    void silence(audio::Mixer& mixer) {
        m_rain.stop(mixer);
        m_window.stop(mixer);
        m_wind.stop(mixer);
    }

    void update(audio::Mixer& mixer, const Loops& loops, const assets::Atmosphere& air, double elapsed,
                bool indoors, bool talking) {
        if (!air.active || mixer.soundVolume() <= 0) {
            silence(mixer);
            return;
        }
        if (!(elapsed > 0))
            return;
        // Reach 95% in half a second at any ordinary frame rate. A jump
        // of the game clock during rest must not turn into a hard cut.
        const float blend = static_cast<float>(-std::expm1(-6 * std::min(elapsed, .1)));
        const float exposure = std::clamp(air.exposure, 0.f, 1.f);
        // Independent impacts add in power. A porch blocks direct drops
        // but the street around it remains audible. Snow has no rain bed.
        const float rain = std::sqrt(std::clamp(air.weather.x, 0.f, 1.f));
        const float wind = std::clamp((air.wind - .08f) / .92f, 0.f, 1.f);
        // For loops around -22 dBFS RMS, leave the foreground to speech,
        // thunder and individual impacts on the counter.
        const float gain = talking ? .55f : 1.f;
        const float street = indoors ? 0.f : .32f * (.38f + .62f * exposure);
        const float window = indoors ? .16f : 0.f;
        const float breeze = indoors ? .07f : .20f * (.48f + .52f * exposure);
        m_rain.follow(mixer, loops.rain, gain * rain * street, blend);
        m_window.follow(mixer, loops.window, gain * rain * window, blend);
        m_wind.follow(mixer, loops.wind, gain * wind * breeze, blend);
    }

private:
    struct Layer {
        int key;
        float level = 0;

        void stop(audio::Mixer& mixer) {
            if (level > 0)
                mixer.stop(key);
            level = 0;
        }

        void follow(audio::Mixer& mixer, const audio::Wave& wave, float target, float blend) {
            // Release a fading voice below -66 dB of gain. Do not keep a
            // decoder running for still air or an absent recording.
            constexpr float kQuiet = .0005f;
            const float next = std::lerp(level, target, blend);
            if (!wave || (target < kQuiet && next < kQuiet)) {
                stop(mixer);
                return;
            }
            level = next;
            mixer.loop(key, wave, level);
        }
    };
    Layer m_rain{-6}, m_window{-7}, m_wind{-8};
};

} // namespace mm6r::app
