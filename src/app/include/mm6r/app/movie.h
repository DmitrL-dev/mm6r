#pragma once

#include "mm6r/app/film.h"
#include "mm6r/app/screen.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"

#include <memory>
#include <string_view>

namespace mm6r::app {

// Where the exe's 640 x 480 screen goes on one of `viewport` pixels: whole,
// its proportions kept, in the middle, on whole pixels.
[[nodiscard]] GameRect legacyRect(IVec2 viewport);

// Black over what is drawn, `share` of it (0 to 1), as Canvas::fill takes it.
[[nodiscard]] u32 blackOver(float share) noexcept;

// Whether a movie comes out of black and goes into it. Only where the game,
// not the film, makes the cut: a film that follows another is cut to as its
// makers left it.
struct MovieFades {
    bool in = true;
    bool out = true;
};

// The light of a movie `length` seconds long, `at` seconds into it: 1 but
// for a short while at the ends that fade. Within its own time, which stays.
[[nodiscard]] float movieLight(double at, double length, MovieFades fades) noexcept;

// A video of anims/*.vid over the whole screen, once, with its sound: the
// intro's, the credits, an ending's, the party's death. The exe's 640 x 480
// scaled to the height and centred, black at the sides.
class Movie {
public:
    // None, with a warning, if it cannot be played. Its sound through `mixer`
    // if any, from the first update on, with the first frame.
    static std::unique_ptr<Movie> open(const assets::AssetCatalog& catalog, std::string_view name,
                                       audio::Mixer* mixer, MovieFades fades);
    ~Movie();
    Movie(const Movie&) = delete;
    Movie& operator=(const Movie&) = delete;

    // Plays it on by `seconds`; false once it has ended.
    [[nodiscard]] bool update(float seconds);
    void draw(render::Canvas& canvas, IVec2 viewport) const;

private:
    Movie(assets::SmackerVideo video, audio::Wave sound, audio::Mixer* mixer, MovieFades fades);

    Film m_film;
    audio::Wave m_sound;
    audio::Mixer* m_mixer;
    MovieFades m_fades;
    bool m_begun = false;
};

} // namespace mm6r::app
