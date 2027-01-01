#pragma once

#include "mm6r/assets/atmosphere.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace mm6r::app {
// One clock follows the strike across a doorway. Sampling the same frame
// twice must not replay it or restart the movement of a suspended object.
class StormEcho {
public:
    static constexpr int kVoice = -5;

    struct Clap {
        unsigned variant;
        float volume;
    };

    [[nodiscard]] std::optional<Clap> update(double seconds, const assets::Atmosphere& air) {
        if (!air.active || seconds + 1e-6 < m_previous || seconds > m_previous + 2.0)
            *this = {};
        m_previous = seconds;
        if (!air.active)
            return {};
        if (air.flashAge >= 0) {
            const auto start = seconds - air.flashAge;
            if (start > m_strike + 2) {
                // Each bolt has a stable bearing, independent of which way
                // the party turns. Use it to vary the apparent distance.
                m_strike = start;
                const double bearing = air.events.y;
                m_arrival = start + 1.35 + .55 * std::cos(2.19 * bearing);
                m_clap = {static_cast<unsigned>(std::abs(bearing) * 7) % 3, 0};
                m_pending = true;
            }
            m_clap.volume = std::max(m_clap.volume, .85f * std::sqrt(std::clamp(air.events.x, 0.f, 1.f)));
        }
        if (!m_pending || seconds < m_arrival)
            return {};
        m_pending = false;
        if (m_clap.volume < .025f)
            return {};
        // A late frame in a room can straddle the arrival. Start the
        // mechanical impulse on the same frame as the audio in that case.
        m_rattle = seconds;
        return m_clap;
    }

    [[nodiscard]] float impulse() const {
        return 1.f - glm::smoothstep(0.f, 1.5f, static_cast<float>(m_previous - m_rattle));
    }

private:
    double m_previous = 0, m_strike = -10, m_arrival = 0, m_rattle = -10;
    bool m_pending = false;
    Clap m_clap{};
};
} // namespace mm6r::app
