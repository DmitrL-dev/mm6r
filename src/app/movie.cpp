#include "mm6r/app/movie.h"

#include "mm6r/core/log.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

// The key of a video's sound in the mixer.
constexpr int kVideoSound = -1;
// How long a movie takes out of black and into it, a quarter of it at most.
constexpr double kFadeSeconds = 0.25;

} // namespace

GameRect legacyRect(IVec2 viewport) {
    constexpr float kWidth = 640.0f;
    constexpr float kHeight = 480.0f;
    if (viewport.x <= 0 || viewport.y <= 0) {
        return {};
    }
    const float scale = fitScale(Vec2(viewport), kWidth);
    const IVec2 size(std::lround(kWidth * scale), std::lround(kHeight * scale));
    return {.origin = (viewport - size) / 2, .size = size};
}

u32 blackOver(float share) noexcept {
    return static_cast<u32>(std::lround(std::clamp(share, 0.0f, 1.0f) * 255.0f));
}

float movieLight(double at, double length, MovieFades fades) noexcept {
    const double span = std::min(kFadeSeconds, length / 4.0);
    if (span <= 0.0) {
        return 1.0f;
    }
    double light = 1.0;
    if (fades.in) {
        light = std::min(light, at / span);
    }
    if (fades.out) {
        light = std::min(light, (length - at) / span);
    }
    return static_cast<float>(std::clamp(light, 0.0, 1.0));
}

std::unique_ptr<Movie> Movie::open(const assets::AssetCatalog& catalog, std::string_view name,
                                   audio::Mixer* mixer, MovieFades fades) {
    if (const auto bytes = catalog.video(name)) {
        if (auto decoded = assets::SmackerVideo::open(bytes.value())) {
            audio::Wave wave;
            if (mixer != nullptr) {
                if (auto sound = assets::SmackerVideo::sound(bytes.value());
                    sound && !sound.value().empty()) {
                    wave = std::make_shared<const std::vector<std::byte>>(std::move(sound).value());
                }
            }
            return std::unique_ptr<Movie>(
                new Movie(std::move(decoded).value(), std::move(wave), mixer, fades));
        }
    }
    core::logger("app")->warn("{}: the video cannot be played", name);
    return nullptr;
}

Movie::Movie(assets::SmackerVideo video, audio::Wave sound, audio::Mixer* mixer, MovieFades fades)
    : m_film(std::move(video), /*loops=*/false), m_sound(std::move(sound)), m_mixer(mixer), m_fades(fades) {
    // The music waits while the video shows (found in the exe: held at
    // 0x4a65bc, let go on at 0x4a5d7f).
    if (m_mixer != nullptr) {
        m_mixer->pauseMusic(true);
    }
}

Movie::~Movie() {
    if (m_mixer != nullptr) {
        m_mixer->stop(kVideoSound);
        m_mixer->pauseMusic(false);
    }
}

bool Movie::update(float seconds) {
    // The time before the first update went into reading the movie, and at
    // the start into the game: none of it is the film's. Its sound begins
    // here, so that neither runs ahead.
    if (!m_begun) {
        m_begun = true;
        if (m_mixer != nullptr && m_sound) {
            (void)m_mixer->once(kVideoSound, m_sound);
        }
        seconds = 0.0f;
    }
    const auto heard = m_mixer != nullptr ? m_mixer->timeOf(kVideoSound) : std::nullopt;
    return m_film.update(static_cast<double>(seconds), heard) == 0;
}

void Movie::draw(render::Canvas& canvas, IVec2 viewport) const {
    const Vec2 frame(viewport);
    const auto rect = legacyRect(viewport);
    canvas.fill({0.0f, 0.0f}, frame, blackOver(1.0f));
    m_film.draw(canvas, Vec2(rect.origin), Vec2(rect.size));
    const auto& clock = m_film.clock();
    if (const u32 black = blackOver(1.0f - movieLight(clock.seconds(), clock.length(), m_fades)); black > 0) {
        canvas.fill({0.0f, 0.0f}, frame, black);
    }
}

} // namespace mm6r::app
