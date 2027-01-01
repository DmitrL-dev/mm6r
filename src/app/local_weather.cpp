#include "local_weather.h"

#include "mm6r/app/in_game.h"
#include "mm6r/assets/atmosphere.h"
#include "mm6r/assets/moonlight.h"
#include "mm6r/audio/foley.h"
#include "mm6r/audio/scene_sounds.h"
#include "mm6r/game/exposure.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <utility>

namespace mm6r::app {
bool PortraitBlink::closed(double seconds, const assets::Atmosphere& air, unsigned identity) {
    if (!air.active || !(air.exposure > 0)) {
        *this = {};
        return false;
    }
    const double step = seconds - std::exchange(m_previous, seconds);
    if (step < 0 || step > .2 || air.flashAge < 0) {
        m_close = -1;
        return false;
    }
    // The peak in assets::atmosphere is 105 ms after the bolt appears.
    // Only a pair of visible frames straddling it can start a response.
    // Turning after the peak or redrawing a paused frame cannot start one.
    constexpr float kPeak = .105f;
    const double sincePeak = air.flashAge - kPeak;
    if (m_close < 0 && sincePeak >= 0 && sincePeak < step) {
        const Vec2 strike(std::cos(air.events.y), std::sin(air.events.y));
        const float facing = .65f + .35f * glm::dot(air.facing, strike);
        if (air.events.x * air.exposure * facing >= .5f) {
            const float response = static_cast<float>(((identity * 2654435761u) >> 11) & 255) / 255;
            m_close = seconds - sincePeak + .060 + .040 * response;
        }
    }
    // Expression 13 is one closed-eye picture lasting two sixteenths.
    return seconds >= m_close && seconds < m_close + .125;
}

std::string LocalWeather::portrait(const InGame& play, std::size_t slot, bool visible) {
    const auto& party = play.m_world.roster().characters;
    if (slot >= m_blinks.size() || slot >= party.size())
        return play.facePicture(slot);
    const auto& hero = party[slot];
    auto& blink = m_blinks[slot];
    if (!visible || play.m_faces[slot].expression != play.m_portraits.neutral ||
        !play.faceCondition(hero).empty() || hero.face >= play.m_creationRules.faces.size()) {
        blink = {};
    } else if (blink.closed(m_seconds, play.m_options.sky.atmosphere,
                            hero.face + 13u * static_cast<unsigned>(slot))) {
        // A missing group resolves to the neutral record in dpft.bin.
        constexpr int kBlink = 13;
        const auto* frame = play.m_maps->portraitFrames().first(kBlink);
        if (frame && frame->expression == kBlink && frame->image > 0) {
            auto name = std::format("{}{:02}", play.m_creationRules.faces[hero.face], frame->image);
            if (play.m_catalog->bytes(assets::AssetCatalog::Kind::Icon, name))
                return name;
        }
    }
    return play.facePicture(slot);
}

void LocalWeather::thunder(InGame& play, double elapsed, bool indoors) {
    const auto& air = play.m_options.sky.atmosphere;
    auto* mixer = play.m_mixer;
    // The indoor takes measure 3.7 dB lower. Give the outdoor take the
    // shelter at the listener's position from the very first sample.
    constexpr float kSheltered = .65313f;
    const float target = std::lerp(kSheltered, 1.f, std::clamp(air.exposure, 0.f, 1.f));
    if (const auto clap = m_echo.update(m_seconds, air)) {
        m_tail = {};
        if (!mixer || mixer->soundVolume() <= 0)
            return;
        const auto wave = play.m_sceneSounds ? play.m_sceneSounds->thunder(clap->variant, indoors)
                                             : audio::thunder(clap->variant, indoors);
        // Indoor recordings already include the wall. Keep the same playhead
        // when a strike heard outside follows the party through a doorway.
        m_tail.gain = indoors ? 1.f : target;
        if (mixer->once(StormEcho::kVoice, wave, clap->volume * m_tail.gain) && !indoors)
            m_tail.volume = clap->volume;
        return;
    }
    if (m_tail.volume <= 0 || !(elapsed > 0))
        return;
    if (!mixer || !air.active) {
        m_tail = {};
        return;
    }
    // Reach 95% of a change in a quarter second, relative to the original level.
    if (target == m_tail.gain || mixer->soundVolume() <= 0)
        return;
    m_tail.gain = std::lerp(target, m_tail.gain, static_cast<float>(std::exp(-12 * elapsed)));
    if (std::abs(m_tail.gain - target) < .0001f)
        m_tail.gain = target;
    if (!mixer->setLevel(StormEcho::kVoice, m_tail.volume * m_tail.gain))
        m_tail = {};
}

void LocalWeather::ambience(InGame& play, double elapsed, bool indoors, bool talking) {
    if (!play.m_mixer)
        return;
    if (!play.m_sceneSounds || !play.m_options.modernGraphics) {
        silence(*play.m_mixer);
        return;
    }
    const auto& sounds = *play.m_sceneSounds;
    m_audio.update(*play.m_mixer, {sounds.rain(false), sounds.rain(true), sounds.wind()},
                   play.m_options.sky.atmosphere, elapsed, indoors, talking);
}

void LocalWeather::applyExposure(InGame& play, bool inRoom) const {
    // A journal can open on either side of a door before the next tick.
    // Keep the street sample intact and change only the party's shelter.
    auto& air = play.m_options.sky.atmosphere;
    if (air.active)
        air.exposure = (inRoom || play.m_world.house()) ? 0.f : m_exposure;
}

void LocalWeather::update(InGame& play, const rules::WeatherNow& forecast, double seconds, double elapsed) {
    auto& sky = play.m_options.sky;
    const auto& world = play.m_world;
    const auto& clock = world.clock();
    const auto& pace = clock.pace();
    m_streetSeconds = seconds;
    seconds += m_roomSeconds;
    const auto daysPerYear = std::max(1, pace.monthsPerYear * pace.daysPerMonth);
    constexpr auto dayTicks = game::GameClock::kTicksPerMinute * game::GameClock::kMinutesPerDay;
    const double days = static_cast<double>(clock.ticks()) / static_cast<double>(dayTicks);
    const float season = -static_cast<float>(std::cos(2 * std::numbers::pi * (days / daysPerYear - 0.05)));
    const Vec3 eye = play.m_camera.position;
    // Keep the smaller changes local to a map, without consuming any game RNG.
    auto seed = world.weatherSeed();
    for (unsigned char c : world.mapFile())
        seed = 131 * seed + c;
    auto& air = sky.atmosphere;
    m_sample = {.sun = sky.sun,
                .moon = sky.moon,
                .moonLit = sky.moonLit,
                .yaw = play.m_camera.yaw,
                .cover = forecast.cover,
                .rain = forecast.rain,
                .snow = forecast.snow ? 1.0f : 0.0f,
                .fog = forecast.fog,
                .wind = forecast.snow ? std::max(0.56f, forecast.windStrength) : forecast.windStrength,
                .cold = forecast.snow ? 1.0f : forecast.cold,
                .arid = forecast.arid,
                .wet = play.m_wet,
                .seconds = seconds,
                .seed = seed,
                .position = eye,
                .direction = forecast.wind,
                .season = season};
    air = assets::atmosphere(m_sample);

    if (!m_prepared) {
        m_people.clear();
        m_shelter = game::shelterCollider(world.outdoor()->geometry);
        for (const auto& t : play.m_view->weatherRoofs())
            m_shelter.addFace(t, glm::cross(t[1] - t[0], t[2] - t[0]));
    }
    const float travel = glm::distance(m_last, eye);
    if (m_prepared && travel > 640) {
        // Same-map beacons can move the listener without a map load or
        // an advance of the clock. A doorway leaves this position alone.
        m_echo = {};
        m_tail = {};
        hidePortraits();
        if (play.m_mixer)
            play.m_mixer->stop(StormEcho::kVoice);
    }
    if (!m_prepared || seconds < m_seconds || seconds >= m_next || travel > 78) {
        m_target = game::skyExposure(m_shelter, eye, air.airflow);
        if (!m_prepared || travel > 640 || seconds < m_seconds)
            m_exposure = m_target;
        m_next = seconds + 1.0 / 6;
        m_prepared = true;
        m_last = eye;
    }
    if (seconds + 1e-6 < m_seconds)
        m_tail = {};
    if (seconds < m_seconds) {
        m_field.reset();
        m_damp = 0;
        play.m_wet = 0;
    }
    m_seconds = seconds;
    m_budget = 2;
    m_exposure = glm::mix(m_target, m_exposure, static_cast<float>(std::exp(-6.5 * elapsed)));
    applyExposure(play, false);
    thunder(play, elapsed, world.house() != nullptr);
    // A paused street can still be updated with zero ticks. Visits have
    // their own clock and mix the same voices in atWindow instead.
    if (!world.paused())
        ambience(play, elapsed, world.house() != nullptr, false);
    air.damp = m_damp = assets::surfaceMoisture(m_damp, air, elapsed, air.exposure, true);
    play.m_wet = assets::surfaceMoisture(play.m_wet, air, elapsed, 1, false);
    sky.wet = play.m_wet;

    // Feed one velocity field to the sea, moving cloud cover and cloud shadows.
    const Vec2 breeze = 0.23f * forecast.wind + 1.04f * air.airflow;
    sky.wind = breeze;
    render::driftClouds(sky, forecast.cloudSize, air.cover, breeze * 120.0f, elapsed);
}

void LocalWeather::atWindow(InGame& play, double elapsed, bool talking) {
    // The main simulation is paused during a visit. Eddies, drops, the
    // room's light and drying continue. Retain their phase on returning
    // to the street without advancing a quest, a shop or a combat turn.
    if (!m_prepared || elapsed <= 0)
        return;
    m_roomSeconds += elapsed;
    // Use the same sum as on the first street frame. Accumulating a
    // second clock can round ahead and look like a rewind on leaving.
    m_seconds = m_streetSeconds + m_roomSeconds;
    m_sample.seconds = m_seconds;
    m_sample.wet = play.m_wet;
    auto& sky = play.m_options.sky;
    auto& air = sky.atmosphere;
    air = assets::atmosphere(m_sample);
    applyExposure(play, true);
    thunder(play, elapsed, true);
    ambience(play, elapsed, true, talking);
    air.damp = m_damp = assets::surfaceMoisture(m_damp, air, elapsed, 0, true);
    sky.wet = play.m_wet = assets::surfaceMoisture(play.m_wet, air, elapsed, 1, false);
    const auto breeze = 0.23f * m_sample.direction + 1.04f * air.airflow;
    render::driftClouds(sky, sky.cloudSize, air.cover, breeze * 120.0f, elapsed);
}

float LocalWeather::residentExposure(std::size_t index, Vec3 head, Vec2 wind) {
    if (!m_prepared || glm::distance(m_last, head) > 3000)
        return -1;
    if (m_people.size() <= index)
        m_people.resize(index + 1);
    auto& person = m_people[index];
    if (m_budget > 0 && (person.time < 0 || m_seconds < person.time || m_seconds - person.time > 0.72 ||
                         glm::distance(person.at, head) > 74)) {
        person = {head, game::skyExposure(m_shelter, head, wind), m_seconds};
        --m_budget;
    }
    return person.time < 0 ? -1 : person.value;
}

void LocalWeather::light(InGame& play) const {
    auto& options = play.m_options;
    const auto& air = options.sky.atmosphere;
    if (!air.active)
        return;
    auto& light = options.daylight;
    const float solar = assets::solarEclipse(air.sun, air.moon);
    const float lunar = assets::lunarEclipse(air.sun, air.moon);
    light.direct *= 1 - 0.96f * solar;
    light.ambient *= Vec3(1) - solar * Vec3(0.69f, 0.65f, 0.52f);
    light.direct *= assets::lunarTransmission(lunar);
    light.ambient += air.events.z * Vec3(0.009f, 0.046f, 0.036f);
    const float dust = air.weather.z;
    const float veil = std::max({air.weather.w * 0.44f, dust * 0.58f, air.weather.y * 0.24f});
    if (veil > 0) {
        const float share = std::max(0.0f, veil - options.mist.w);
        const float weight = share / std::max(veil, 0.001f);
        const Vec3 haze = glm::mix(Vec3(0.59f, 0.65f, 0.69f), Vec3(0.79f, 0.58f, 0.35f), dust);
        options.mist = Vec4(glm::mix(Vec3(options.mist), haze, weight), options.mist.w + share);
        options.mistRange = glm::mix(options.mistRange, Vec2(540, 11400) * (1 - 0.6f * veil), weight);
        light = assets::fogged(light, share);
    }
}

bool LocalWeather::draw(InGame& play) {
    const auto& air = play.m_options.sky.atmosphere;
    if (!air.active || !play.m_view->outdoorEnhancements())
        return false;
    const auto particles = m_field.update(play.m_view->mesh(), true, play.m_camera, play.m_aspect, m_seconds,
                                          air.weather.x, air.weather.y, air.airflow);
    if (particles.empty())
        return true;
    if (!m_attempted) {
        m_attempted = true;
        if (auto pass = render::PrecipitationPass::create())
            m_pass = std::move(pass).value();
    }
    if (!m_pass)
        return air.exposure < 0.5f; // keep the screen-space fallback out of shelters
    m_pass->draw(play.m_camera, particles, air);
    return true;
}
} // namespace mm6r::app
