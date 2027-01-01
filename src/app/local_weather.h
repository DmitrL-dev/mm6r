#pragma once

#include "mm6r/assets/atmosphere.h"
#include "mm6r/game/collision.h"
#include "mm6r/render/precipitation_pass.h"
#include "mm6r/rules/weather.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "storm_echo.h"
#include "weather_audio.h"

namespace mm6r::app {
class InGame;

// A presentation-only response to a bolt seen on the street. The party's
// original expressions and their random stream keep running independently.
class PortraitBlink {
public:
    [[nodiscard]] bool closed(double seconds, const assets::Atmosphere& air, unsigned identity);

private:
    double m_previous = -1, m_close = -1;
};

// Short-lived, per-view visual state. A reload reuses the weather stored
// by the game, not the previous map's roofs or drops in flight.
class LocalWeather {
public:
    void update(InGame& play, const rules::WeatherNow& forecast, double seconds, double elapsed);
    void atWindow(InGame& play, double elapsed, bool talking = false);
    void silence(audio::Mixer& mixer) { m_audio.silence(mixer); }
    void applyExposure(InGame& play, bool inRoom) const;
    void refreshShelter() {
        m_prepared = false;
        m_field.reset();
    }
    void light(InGame& play) const;
    [[nodiscard]] bool draw(InGame& play);
    [[nodiscard]] std::string portrait(const InGame& play, std::size_t slot, bool visible);
    void hidePortraits() { m_blinks = {}; }
    [[nodiscard]] float residentExposure(std::size_t index, Vec3 head, Vec2 wind);
    [[nodiscard]] float thunderImpulse() const { return m_echo.impulse(); }

private:
    void thunder(InGame& play, double elapsed, bool indoors);
    void ambience(InGame& play, double elapsed, bool indoors, bool talking);
    WeatherAudio m_audio;
    StormEcho m_echo;
    struct ThunderTail {
        float volume = 0, gain = 1;
    } m_tail;
    std::array<PortraitBlink, 4> m_blinks{};
    game::Collider m_shelter;
    bool m_prepared = false, m_attempted = false;
    float m_damp = 0, m_exposure = 1, m_target = 1;
    double m_seconds = 0, m_next = 0;
    assets::SkyConditions m_sample;
    double m_streetSeconds = 0, m_roomSeconds = 0;
    Vec3 m_last{0};
    struct Shelter {
        Vec3 at{0};
        float value = 1;
        double time = -1;
    };
    std::vector<Shelter> m_people;
    int m_budget = 0;
    render::Precipitation m_field;
    std::unique_ptr<render::PrecipitationPass> m_pass;
};
} // namespace mm6r::app
