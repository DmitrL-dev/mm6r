#include "mm6r/app/film.h"
#include "mm6r/app/movie.h"
#include "mm6r/core/image.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <optional>
#include <ostream>

using namespace mm6r;
using app::FilmClock;
using Due = app::FilmClock::Due;

namespace {

core::Image grey(u32 width, u32 height, u8 level) {
    core::Image image(width, height);
    std::ranges::fill(image.pixels(), core::Rgba8{level, level, level, 255});
    return image;
}

} // namespace

TEST_CASE("FilmClock: a silent film keeps its own pace and ends after its last frame's time") {
    FilmClock clock(0.1, 3, /*loops=*/false);
    clock.advance(0.06, std::nullopt);
    CHECK(clock.due() == Due::None);
    clock.advance(0.06, std::nullopt);
    REQUIRE(clock.due() == Due::Next);
    CHECK_FALSE(clock.late());
    clock.show();
    CHECK(clock.shown() == 1);
    CHECK(clock.due() == Due::None);
    clock.advance(0.1, std::nullopt);
    REQUIRE(clock.due() == Due::Next);
    clock.show();
    CHECK_FALSE(clock.hasNext());
    CHECK(clock.due() == Due::None); // the last frame has its time too
    clock.advance(0.1, std::nullopt);
    CHECK(clock.due() == Due::End);

    CHECK(FilmClock(0.0, 3, true).due() == Due::End);
}

TEST_CASE("FilmClock: a film played over and over carries what is left into its next round") {
    FilmClock clock(0.1, 3, /*loops=*/true);
    clock.advance(0.2, std::nullopt);
    clock.advance(0.13, std::nullopt);
    REQUIRE(clock.due() == Due::Next);
    clock.show();
    REQUIRE(clock.due() == Due::Next);
    clock.show();
    CHECK(clock.hasNext());
    REQUIRE(clock.due() == Due::Round);
    clock.show();
    CHECK(clock.shown() == 0);
    CHECK(clock.seconds() == doctest::Approx(0.03));
    CHECK(clock.due() == Due::None);
}

TEST_CASE("FilmClock: the picture follows its sound, ahead of it or behind") {
    SUBCASE("a sound that went on through a halt: the frames between are passed over") {
        FilmClock clock(0.1, 100, false);
        clock.advance(0.01, 0.35);
        CHECK(clock.seconds() == doctest::Approx(0.35));
        CHECK(clock.late());
        clock.show();
        CHECK(clock.late());
        clock.show();
        CHECK(clock.due() == Due::Next);
        CHECK_FALSE(clock.late());
        clock.show();
        CHECK(clock.due() == Due::None);
    }
    SUBCASE("a sound slow to begin: the frame shown waits for it") {
        FilmClock clock(0.1, 100, false);
        clock.advance(0.2, 0.02);
        CHECK(clock.seconds() < 0.1);
        CHECK(clock.seconds() > 0.02); // ahead by what is not noticed
        CHECK(clock.due() == Due::None);
    }
    SUBCASE("what is not noticed is left alone") {
        FilmClock clock(0.1, 100, false);
        clock.advance(0.05, 0.03);
        CHECK(clock.seconds() == doctest::Approx(0.05));
        clock.advance(0.01, 0.08);
        CHECK(clock.seconds() == doctest::Approx(0.06));
    }
    SUBCASE("a sound that stands still does not hold the film") {
        FilmClock clock(0.1, 100, false);
        clock.advance(0.05, 0.05);
        for (int i = 0; i < 10; ++i) {
            clock.advance(0.05, 0.05);
        }
        CHECK(clock.seconds() == doctest::Approx(0.55));
    }
}

TEST_CASE("FilmClock: a silent film waits out a long halt of the game") {
    FilmClock clock(0.1, 100, false);
    clock.advance(30.0, std::nullopt);
    CHECK(clock.seconds() < 0.5);
    clock.advance(-1.0, std::nullopt);
    CHECK(clock.seconds() > 0.0);
}

TEST_CASE("A frame dissolves into the next just before its time, and never across a cut") {
    CHECK(app::dissolved(0.1, 0.1) == 0.0f);
    CHECK(app::dissolved(0.05, 0.1) == 0.0f); // half of its time and more it stands alone
    CHECK(app::dissolved(1.0 / 60.0, 0.1) == doctest::Approx(0.5f));
    CHECK(app::dissolved(0.0, 0.1) == 1.0f);
    CHECK(app::dissolved(0.001, 1.0 / 30.0) == 0.0f); // smooth enough by itself

    const auto dark = app::brightnessGrid(grey(64, 48, 40));
    REQUIRE_FALSE(dark.empty());
    CHECK_FALSE(app::isCut(dark, dark));
    CHECK_FALSE(app::isCut(dark, app::brightnessGrid(grey(64, 48, 52))));
    CHECK(app::isCut(dark, app::brightnessGrid(grey(64, 48, 200))));
    CHECK(app::isCut(dark, app::brightnessGrid(grey(32, 48, 40))));
}

TEST_CASE("legacyRect: a movie is whole at 4:3, on whole pixels, in the middle") {
    const auto wide = app::legacyRect({1920, 1080});
    CHECK(wide.origin == IVec2(240, 0));
    CHECK(wide.size == IVec2(1440, 1080));
    const auto laptop = app::legacyRect({1366, 768});
    CHECK(laptop.origin == IVec2(171, 0));
    CHECK(laptop.size == IVec2(1024, 768));
    CHECK(app::legacyRect({1600, 1200}).size == IVec2(1600, 1200));
    CHECK(app::legacyRect({3456, 1440}).size == IVec2(1920, 1440));
    // Narrower than the game is ever drawn: bars, nothing cut.
    const auto tall = app::legacyRect({800, 1200});
    CHECK(tall.origin == IVec2(0, 300));
    CHECK(tall.size == IVec2(800, 600));
    CHECK(app::legacyRect({0, 0}).size == IVec2(0, 0));
}

TEST_CASE("movieLight: out of black and into it only where the game makes the cut") {
    CHECK(app::movieLight(0.0, 10.0, {}) == 0.0f);
    CHECK(app::movieLight(0.125, 10.0, {}) == doctest::Approx(0.5f));
    CHECK(app::movieLight(5.0, 10.0, {}) == 1.0f);
    CHECK(app::movieLight(10.0, 10.0, {}) == 0.0f);
    CHECK(app::movieLight(0.0, 10.0, {.in = false, .out = true}) == 1.0f);
    CHECK(app::movieLight(10.0, 10.0, {.in = true, .out = false}) == 1.0f);
    // A very short one is still seen in full light.
    CHECK(app::movieLight(0.2, 0.4, {}) == 1.0f);
    CHECK(app::movieLight(0.0, 0.0, {}) == 1.0f);

    CHECK(app::blackOver(0.0f) == 0x00000000U);
    CHECK(app::blackOver(1.0f) == 0x000000FFU);
    CHECK(app::blackOver(2.0f) == 0x000000FFU);
}
