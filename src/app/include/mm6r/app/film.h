#pragma once

#include "mm6r/assets/smacker_video.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::app {

// Which frame of a film is due. The frames' own time goes by with the
// game's; while the film's sound is heard, it is the sound that is right.
class FilmClock {
public:
    enum class Due : std::uint8_t {
        None,  // the frame shown stays
        Next,  // the one after it
        Round, // the first again: of a film played over and over
        End,   // none: the last one's time is over
    };

    FilmClock(double frameSeconds, std::size_t frames, bool loops) noexcept;

    // Goes on by `seconds`; `heard` is how far the film's sound is, if it
    // plays. Of a longer halt of the game, without a sound that went on
    // through it, only a part: the film waits with the game.
    void advance(double seconds, std::optional<double> heard) noexcept;
    [[nodiscard]] Due due() const noexcept;
    // The frame after the one due is due as well: the one due is never seen.
    [[nodiscard]] bool late() const noexcept;
    // The frame due is shown.
    void show() noexcept;

    [[nodiscard]] std::size_t shown() const noexcept { return m_shown; }
    [[nodiscard]] bool hasNext() const noexcept { return m_loops || m_shown + 1 < m_frames; }
    // Since the film, or its round, began.
    [[nodiscard]] double seconds() const noexcept { return m_seconds; }
    [[nodiscard]] double length() const noexcept;
    // How long the frame shown stays.
    [[nodiscard]] double left() const noexcept;

private:
    double m_frameSeconds;
    std::size_t m_frames;
    bool m_loops;
    std::size_t m_shown = 0;
    double m_seconds = 0.0;
    double m_heard = 0.0;
};

// How much of the next frame lies over the one shown, 0 to 1, `left` seconds
// before its time: a short dissolve which ends as it is due, so that ten or
// fifteen frames a second step softly and each still stands by itself for
// most of its time.
[[nodiscard]] float dissolved(double left, double frameSeconds) noexcept;

// The brightness of points spread over `image`, to tell a cut by.
[[nodiscard]] std::vector<u8> brightnessGrid(const core::Image& image);
// Whether the picture of `to` is another than that of `from`: a cut of the
// film, which no dissolve may soften.
[[nodiscard]] bool isCut(std::span<const u8> from, std::span<const u8> to) noexcept;

// A Smacker video as it plays: the frame shown and, ready before its time,
// the next, each in a texture of its own that is written anew, not made anew.
class Film {
public:
    Film(assets::SmackerVideo video, bool loops);

    // Plays it on (FilmClock::advance). How many times it came to its end;
    // once it cannot be decoded further, 1 at each update.
    int update(double seconds, std::optional<double> heard);
    // The frame now, over the rectangle.
    void draw(render::Canvas& canvas, Vec2 position, Vec2 size) const;

    [[nodiscard]] IVec2 size() const noexcept;
    [[nodiscard]] const FilmClock& clock() const noexcept { return m_clock; }
    // It cannot be decoded further: its last good frame stays.
    [[nodiscard]] bool broken() const noexcept { return m_broken; }

private:
    // Decodes the next frame; with `picture` into the texture not shown.
    bool decodeNext(bool picture);

    assets::SmackerVideo m_video;
    FilmClock m_clock;
    std::array<render::Texture, 2> m_textures;
    std::size_t m_front = 0;  // which of them is shown
    bool m_ready = false;     // the other holds the next frame
    bool m_cut = false;       // and the film cuts to it
    std::vector<u8> m_points; // brightnessGrid of the last frame put into a texture
    bool m_broken = false;
};

} // namespace mm6r::app
