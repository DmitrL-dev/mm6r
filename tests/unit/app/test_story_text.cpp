#include "mm6r/app/story_text.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/data/font.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <limits>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

using mm6r::app::StoryText;

namespace {

// A synthetic ASCII bitmap font. One clear pixel per glyph, two per capital.
mm6r::assets::FontAtlas englishFont() {
    std::vector<std::byte> bytes(0x1020 + 4, std::byte{0});
    bytes[0] = std::byte{' '};
    bytes[1] = std::byte{'~'};
    bytes[5] = std::byte{2};
    for (unsigned c = ' '; c <= '~'; ++c) {
        bytes[0x20 + c * 12 + 4] = c >= 'A' && c <= 'Z' ? std::byte{2} : std::byte{1};
    }
    return mm6r::assets::FontAtlas::build(mm6r::data::Font::parse(bytes, "story.fnt").value());
}

} // namespace

TEST_CASE("Story text measures both faces in framebuffer pixels without a renderer") {
    const auto atlas = englishFont();
    const StoryText type(&atlas);
    for (const bool serif : {false, true}) {
        CHECK(type.measure("", 16, serif) == 0);
        CHECK(type.measure("iii", 16, serif) < type.measure("WWW", 16, serif));
        CHECK(type.measure("North", 32, serif) > 1.7f * type.measure("North", 16, serif));
        CHECK(type.lineHeight(16, serif) >= 16);
        CHECK(type.lineHeight(32, serif) > type.lineHeight(16, serif));
    }
#if defined(__APPLE__)
    CHECK(type.supportsCyrillic());
    for (const bool serif : {false, true}) {
        CHECK(type.measure("\u0401\u0449\u0451", 19, serif) > 19);
    }
#else
    CHECK_FALSE(type.supportsCyrillic());
    CHECK(type.measure("Ab", 16) == doctest::Approx(24));
    CHECK(type.measure("A\u2019s", 16) == type.measure("A's", 16));
    CHECK(StoryText{}.measure("Ab", 16) == 0);
#endif
}

TEST_CASE("Story text wraps to the measured width and keeps deliberate blank lines") {
    const auto atlas = englishFont();
    const StoryText type(&atlas);
    const float width = type.measure("Cold rain", 17);
    CHECK(type.wrap("Cold rain   falls", width, 17) == std::vector<std::string_view>{"Cold rain", "falls"});
    CHECK(type.wrap("  Rain \r\n\n  Sun \n ", width, 17) == std::vector<std::string_view>{"Rain", "", "Sun"});
    CHECK(type.wrap("", width, 17).empty());
    CHECK(type.wrap("Rain", 0, 17).empty());
    CHECK(type.wrap("Rain", width, 0).empty());
    CHECK(type.lineHeight(-1) == 0);
    CHECK(type.measure("Rain", std::numeric_limits<float>::quiet_NaN()) == 0);
}

TEST_CASE("A long word wraps without dropping letters, even below one letter of space") {
    const auto atlas = englishFont();
    const StoryText type(&atlas);
    constexpr std::string_view word = "Snowfall";
    const float width = type.measure("Sno", 18);
    std::string joined;
    for (const auto line : type.wrap(word, width, 18)) {
        CHECK(type.measure(line, 18) <= width);
        joined += line;
    }
    CHECK(joined == word);
    CHECK(type.wrap("ABC", 1, 18) == std::vector<std::string_view>{"A", "B", "C"});
}

TEST_CASE("A fitted label keeps the whole text on exact fits and reserves the ellipsis on overflow") {
    const auto atlas = englishFont();
    const StoryText type(&atlas);
    constexpr std::string_view label = "Three stars";
    CHECK(type.fit(label, type.measure(label, 16), 16) == label);
    CHECK(type.fit(label, 1, 16).empty());
    CHECK(type.fit(label, 0, 16).empty());
    const float width = type.measure("Three\u2026", 16, true);
    const auto shortLabel = type.fit(label, width, 16, true);
    CHECK(shortLabel == "Three\u2026");
    CHECK(type.measure(shortLabel, 16, true) <= width);
}

#if defined(__APPLE__)
TEST_CASE("Cyrillic fitting and wrapping keep UTF-8 characters and combining marks intact") {
    const StoryText type;
    constexpr std::string_view word = "\u0419\u0451\u0436\u0438\u043a";
    CHECK(type.wrap(word, 1, 20) ==
          std::vector<std::string_view>{"\u0419", "\u0451", "\u0436", "\u0438", "\u043a"});
    CHECK(type.wrap("\u0435\u0308\u0436", 1, 20) == std::vector<std::string_view>{"\u0435\u0308", "\u0436"});
    for (const bool serif : {false, true}) {
        const float width = type.measure("\u0419\u0451\u2026", 19.5f, serif);
        CHECK(type.fit(word, width, 19.5f, serif) == "\u0419\u0451\u2026");
        const auto lines = type.wrap(word, width, 19.5f, serif);
        REQUIRE_FALSE(lines.empty());
        CHECK(lines.front().data() == word.data());
        std::string joined;
        for (const auto line : lines) {
            CHECK(type.measure(line, 19.5f, serif) <= width);
            joined += line;
        }
        CHECK(joined == word);
    }
}
#endif
