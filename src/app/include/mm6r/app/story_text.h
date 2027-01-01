#pragma once

#include "mm6r/core/types.h"

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::assets {
class FontAtlas;
}

namespace mm6r::render {
class Canvas;
}

namespace mm6r::app {

// UTF-8 text for the story panels. Keep one instance across frames. Layout
// works without a renderer; after the first draw, destroy it before the
// renderer. On platforms without native type the borrowed English bitmap
// font must outlive this object.
class StoryText {
public:
    explicit StoryText(const assets::FontAtlas* fallback = nullptr);
    ~StoryText();
    StoryText(StoryText&&) noexcept;
    StoryText& operator=(StoryText&&) noexcept;

    [[nodiscard]] bool supportsCyrillic() const noexcept;

    // All sizes and positions are in framebuffer pixels. measure and draw
    // take a single line, placed by the top left of its line box.
    [[nodiscard]] float measure(std::string_view text, float px, bool serif = false) const;
    [[nodiscard]] float lineHeight(float px, bool serif = false) const;
    void draw(render::Canvas& canvas, std::string_view text, Vec2 topLeft, float px, u32 rgba,
              bool serif = false);

    // Shorten with an ellipsis if needed. Empty if even the ellipsis would not fit.
    [[nodiscard]] std::string fit(std::string_view text, float maxWidth, float px, bool serif = false) const;

    // The returned lines borrow text. Break at words and hard line breaks;
    // split an oversized word only at character boundaries.
    [[nodiscard]] std::vector<std::string_view> wrap(std::string_view text, float maxWidth, float px,
                                                     bool serif = false) const;
    void drawLines(render::Canvas& canvas, std::span<const std::string_view> lines, Vec2 topLeft, float px,
                   float lineStep, u32 rgba, bool serif = false);

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace mm6r::app
