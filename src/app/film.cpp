#include "mm6r/app/film.h"

#include "mm6r/core/log.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace mm6r::app {

namespace {

// The longest step of a film without a sound to follow.
constexpr double kLongestStep = 0.25;
// The picture may be this far ahead of its sound, or behind it, before it is
// put right: a voice before its lips is noticed sooner than one after them.
constexpr double kAhead = 0.06;
constexpr double kBehind = 0.045;

constexpr double kDissolve = 1.0 / 30.0;
constexpr double kSmoothFrame = 0.04; // frames as short as this step softly by themselves

constexpr u32 kGridStep = 8;           // pixels between the points compared
constexpr std::size_t kCutChange = 24; // of 255, of a point on average

} // namespace

FilmClock::FilmClock(double frameSeconds, std::size_t frames, bool loops) noexcept
    : m_frameSeconds(frameSeconds), m_frames(frames), m_loops(loops) {}

double FilmClock::length() const noexcept {
    return m_frameSeconds * static_cast<double>(m_frames);
}

double FilmClock::left() const noexcept {
    return (m_frameSeconds * static_cast<double>(m_shown + 1)) - m_seconds;
}

void FilmClock::advance(double seconds, std::optional<double> heard) noexcept {
    m_seconds += std::clamp(seconds, 0.0, kLongestStep);
    if (!heard) {
        return;
    }
    // A sound that stands still (a device gone) holds no film.
    const bool moves = *heard > m_heard;
    m_heard = *heard;
    if (!moves) {
        return;
    }
    const double ahead = m_seconds - *heard;
    if (ahead > kAhead) {
        // No further back: a round has to end before its sound does, or
        // there is a silence between the two.
        m_seconds = *heard + kAhead;
    } else if (ahead < -kBehind) {
        m_seconds = *heard;
    }
}

FilmClock::Due FilmClock::due() const noexcept {
    if (m_frameSeconds <= 0.0 || m_frames == 0) {
        return Due::End;
    }
    if (left() > 0.0) {
        return Due::None;
    }
    if (m_shown + 1 < m_frames) {
        return Due::Next;
    }
    return m_loops ? Due::Round : Due::End;
}

bool FilmClock::late() const noexcept {
    return left() + m_frameSeconds <= 0.0;
}

void FilmClock::show() noexcept {
    if (m_shown + 1 < m_frames) {
        ++m_shown;
        return;
    }
    m_shown = 0;
    m_seconds = std::max(0.0, m_seconds - length());
    m_heard = 0.0; // its sound begins again too
}

float dissolved(double left, double frameSeconds) noexcept {
    if (frameSeconds <= kSmoothFrame) {
        return 0.0f;
    }
    const double span = std::min(kDissolve, frameSeconds / 2.0);
    return static_cast<float>(std::clamp(1.0 - (left / span), 0.0, 1.0));
}

std::vector<u8> brightnessGrid(const core::Image& image) {
    std::vector<u8> points;
    for (u32 y = kGridStep / 2; y < image.height(); y += kGridStep) {
        for (u32 x = kGridStep / 2; x < image.width(); x += kGridStep) {
            const auto& p = image.at(x, y);
            points.push_back(static_cast<u8>((p.r + (2 * p.g) + p.b) / 4));
        }
    }
    return points;
}

bool isCut(std::span<const u8> from, std::span<const u8> to) noexcept {
    if (from.size() != to.size()) {
        return true;
    }
    std::size_t change = 0;
    for (std::size_t i = 0; i < from.size(); ++i) {
        change += static_cast<std::size_t>(std::abs(int{from[i]} - int{to[i]}));
    }
    return change > from.size() * kCutChange;
}

Film::Film(assets::SmackerVideo video, bool loops)
    : m_video(std::move(video)), m_clock(m_video.frameSeconds(), m_video.frameCount(), loops) {
    for (auto& texture : m_textures) {
        texture = render::Texture::changing(size(), render::Texture::Filter::Linear);
    }
    (void)m_textures[m_front].update(m_video.frame());
    m_points = brightnessGrid(m_video.frame());
}

IVec2 Film::size() const noexcept {
    return {static_cast<int>(m_video.width()), static_cast<int>(m_video.height())};
}

bool Film::decodeNext(bool picture) {
    if (auto next = m_video.next(picture); !next) {
        core::logger("app")->warn("a film stops at its frame {}: {}", m_clock.shown(), next.error().message);
        m_broken = true;
        return false;
    }
    if (picture) {
        auto points = brightnessGrid(m_video.frame());
        m_cut = isCut(m_points, points);
        m_points = std::move(points);
        (void)m_textures[1 - m_front].update(m_video.frame());
    }
    return true;
}

int Film::update(double seconds, std::optional<double> heard) {
    if (m_broken) {
        return 1;
    }
    m_clock.advance(seconds, heard);
    int ends = 0;
    for (auto due = m_clock.due(); due != FilmClock::Due::None; due = m_clock.due()) {
        if (due == FilmClock::Due::End) {
            return ends + 1;
        }
        bool seen = m_ready;
        if (!m_ready) {
            seen = !m_clock.late();
            if (!decodeNext(seen)) {
                return ends + 1;
            }
        }
        m_ready = false;
        if (seen) {
            m_front = 1 - m_front;
        }
        ends += due == FilmClock::Due::Round ? 1 : 0;
        m_clock.show();
    }
    // The next one ahead of its time: decoded while the frame shown stays,
    // not in the moment it is due.
    if (!m_ready && m_clock.hasNext()) {
        m_ready = decodeNext(true);
    }
    return ends;
}

void Film::draw(render::Canvas& canvas, Vec2 position, Vec2 size) const {
    const render::Canvas::Quad quad{.position = position, .size = size};
    canvas.film(m_textures[m_front], quad);
    if (!m_ready || m_cut) {
        return;
    }
    const float share = dissolved(m_clock.left(), m_video.frameSeconds());
    if (const auto alpha = static_cast<u32>(std::lround(share * 255.0f)); alpha > 0) {
        canvas.film(m_textures[1 - m_front], quad, 0xFFFFFF00U | alpha);
    }
}

} // namespace mm6r::app
