#pragma once

#include "mm6r/audio/foley.h"
#include "mm6r/render/precipitation.h"

#include <glm/common.hpp>

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

namespace mm6r::app {

inline std::optional<audio::Foley> actionCue(std::string_view name) {
    using audio::Foley;
    static constexpr std::pair<std::string_view, Foley> sounds[] = {
        {"dip", Foley::Dip},
        {"wet_coins", Foley::WetCoins},
        {"dry_coins", Foley::DryCoins},
        {"jar_rain", Foley::JarRain},
        {"breath", Foley::Breath},
        {"lid", Foley::Lid},
        {"brass_tap", Foley::BrassTap},
        {"heel", Foley::Heel},
        {"cord", Foley::Cord},
        {"hinge", Foley::Hinge},
        {"thaw", Foley::Thaw},
        {"honk", Foley::Honk},
    };
    for (const auto& [id, cue] : sounds)
        if (id == name)
            return cue;
    return std::nullopt;
}

// Vertical travel of the two coins in map units, angle of the lid in
// radians and a local change of moisture. F2 and a second draw leave the
// elapsed time alone. A silent game has the same contact times.
inline Vec4 counterMotion(std::optional<audio::Foley> cue, float seconds) {
    using audio::Foley;
    const float age = std::max(0.f, seconds);
    if (cue == Foley::WetCoins || cue == Foley::DryCoins) {
        const bool wet = cue == Foley::WetCoins;
        const auto hits = wet ? audio::kWetImpacts : audio::kDryImpacts;
        const auto height = [age, wet, hits](float contact, float bounce) {
            // Lift one coin at a time. Release from rest, fall onto the
            // folded cloth and rebound. Keep the other coin on the towel.
            constexpr float halfGravity = 490;
            const float fall = wet ? .105f : .12f;
            const float t = age - contact;
            if (t < -fall)
                return halfGravity * fall * fall * glm::smoothstep(-hits.silver, -fall, t);
            return halfGravity * (t < 0 ? t * t : t * std::max(0.f, bounce - t));
        };
        return {height(hits.silver, wet ? .044f : .09f), height(hits.lead, wet ? .032f : .052f), 0,
                wet ? 1.f : -1.f};
    }
    if (cue == Foley::Dip)
        return {0, 0, 0, 1};
    if (cue == Foley::Lid) {
        const float lift = glm::smoothstep(.012f, audio::kLidRelease, age);
        const float close = glm::smoothstep(.23f, .48f, age);
        return {0, 0, .22f * (lift - close), 0};
    }
    return Vec4(0);
}

// One drop falls upwards as the trapped storm lifts the lid. Sample the
// line clock directly so a language switch or a second render cannot replay it.
inline render::PrecipitationParticle jarDrop(Vec3 start, float seconds) {
    const float t = seconds - audio::kLidRelease;
    if (t < 0 || seconds >= .70f)
        return {};
    return {.kind = render::PrecipitationKind::Bead,
            .position = start + Vec3(0, 0, t * (20 + 44 * t)),
            .velocity = {0, 0, 20 + 88 * t},
            .radius = .55f,
            .alpha = .94f * (1 - glm::smoothstep(.60f, .70f, seconds))};
}

// The prints soak in one at a time, then stay for the rest of this line.
inline float coinContacts(std::optional<audio::Foley> cue, float seconds) {
    using audio::Foley;
    if (cue != Foley::WetCoins && cue != Foley::DryCoins)
        return 0;
    const auto hits = cue == Foley::WetCoins ? audio::kWetImpacts : audio::kDryImpacts;
    const auto imprint = [seconds](float hit) { return glm::smoothstep(hit, hit + .09f, seconds); };
    return imprint(hits.silver) + imprint(hits.lead);
}
} // namespace mm6r::app
