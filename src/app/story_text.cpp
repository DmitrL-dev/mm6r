#include "mm6r/app/story_text.h"

#include "mm6r/assets/font_atlas.h"
#include "mm6r/core/image.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <list>
#include <map>
#include <type_traits>
#include <utility>

namespace mm6r::app {
namespace {

using Quad = render::Canvas::Quad;
constexpr std::string_view kEllipsis = "\u2026";
constexpr std::string_view kSpaces = " \t";
constexpr std::size_t kMaxLines = 256;

bool validSize(float px) {
    return std::isfinite(px) && px >= 1 && px <= 256;
}

float height(float px) {
    return std::ceil(px * 1.3f);
}

std::string_view trimRight(std::string_view text) {
    return text.substr(0, text.find_last_not_of(kSpaces) + 1);
}

#if defined(__APPLE__)

template <typename Ref>
using Owned = std::unique_ptr<std::remove_pointer_t<Ref>, decltype(&CFRelease)>;

template <typename Ref>
Owned<Ref> own(Ref ref) {
    return Owned<Ref>(ref, CFRelease);
}

Owned<CFStringRef> utf8(std::string_view text) {
    return own(CFStringCreateWithBytes(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(text.data()),
                                       static_cast<CFIndex>(text.size()), kCFStringEncodingUTF8, false));
}

// Preserve composed characters even when breaking a word in a very narrow column.
std::vector<std::size_t> breaks(std::string_view text) {
    std::vector<std::size_t> ends;
    const auto string = utf8(text);
    if (!string) {
        return ends;
    }
    const auto length = CFStringGetLength(string.get());
    std::size_t bytes = 0;
    for (CFIndex at = 0; at < length;) {
        const auto range = CFStringGetRangeOfComposedCharactersAtIndex(string.get(), at);
        CFIndex count = 0;
        CFStringGetBytes(string.get(), range, kCFStringEncodingUTF8, 0, false, nullptr, 0, &count);
        bytes += static_cast<std::size_t>(count);
        ends.push_back(bytes);
        at += range.length;
    }
    return ends;
}

// At small sizes rounding each advance to a pixel makes the spacing uneven.
// Use grayscale coverage at three horizontal offsets, never RGB subpixels.
constexpr int kOffsets = 3;
using Tile = std::array<Quad, kOffsets>;

struct Letter {
    const Quad* tile;
    Vec2 origin;
};

struct Line {
    float width = 0;
    std::vector<Letter> letters;
};

// One atlas per face at the requested physical size. Core Text shapes whole
// lines (including kerning, ligatures and font substitution). Cached letters
// point to stable slots so adding a new glyph can repack the atlas safely.
class Face {
public:
    Face(float size, bool heading) : px(size), serif(heading), m_offsets(px <= 24 ? kOffsets : 1) {
        auto font = own(serif ? CTFontCreateWithName(CFSTR("Georgia"), px, nullptr)
                              : CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, px, nullptr));
        if (!font) {
            return;
        }
        m_baseline = std::round(
            static_cast<float>(height(px) + CTFontGetAscent(font.get()) - CTFontGetDescent(font.get())) *
            0.5f);
        const void* key = kCTFontAttributeName;
        const void* value = font.get();
        m_attributes.reset(CFDictionaryCreate(kCFAllocatorDefault, &key, &value, 1,
                                              &kCFTypeDictionaryKeyCallBacks,
                                              &kCFTypeDictionaryValueCallBacks));
        m_fonts.push_back(std::move(font));
    }

    bool coversRussian() const {
        if (m_fonts.empty()) {
            return false;
        }
        for (UniChar letter = 0x0401; letter <= 0x0451; ++letter) {
            if (letter == 0x0401 || letter == 0x0451 || (letter >= 0x0410 && letter <= 0x044F)) {
                CGGlyph glyph{};
                if (!CTFontGetGlyphsForCharacters(m_fonts.front().get(), &letter, &glyph, 1)) {
                    return false;
                }
            }
        }
        return true;
    }

    float measure(std::string_view text) { return line(text).width; }

    std::size_t pixels() const {
        return static_cast<std::size_t>(m_atlas.size().x) * static_cast<std::size_t>(m_atlas.size().y);
    }

    void draw(render::Canvas& canvas, std::span<const std::string_view> lines, Vec2 pos, float step,
              u32 rgba) {
        m_letters.clear();
        pos.x = std::round(pos.x);
        pos.y += m_baseline;
        for (const auto text : lines) {
            for (const auto& letter : line(text).letters) {
                m_letters.push_back({letter.tile, letter.origin + pos});
            }
            pos.y += step;
        }
        if (m_letters.empty()) {
            return;
        }
        if (m_dirty && !bake()) {
            return;
        }
        m_quads.clear();
        for (const auto& letter : m_letters) {
            auto quad = *letter.tile;
            if (quad.size.x > 0) {
                quad.position += Vec2(letter.origin.x, std::round(letter.origin.y));
                m_quads.push_back(quad);
            }
        }
        canvas.draw(m_atlas, m_quads, rgba);
    }

    const float px;
    const bool serif;

private:
    const Line& line(std::string_view text) {
        if (const auto it = m_lines.find(text); it != m_lines.end()) {
            return it->second;
        }
        if (m_lines.size() >= kMaxLines) {
            m_lines.clear();
        }
        auto& result = m_lines[std::string(text)];
        if (text.empty() || !m_attributes) {
            return result;
        }
        const auto string = utf8(text);
        if (!string) {
            return result;
        }
        const auto styled =
            own(CFAttributedStringCreate(kCFAllocatorDefault, string.get(), m_attributes.get()));
        const auto shaped = own(CTLineCreateWithAttributedString(styled.get()));
        result.width =
            static_cast<float>(CTLineGetTypographicBounds(shaped.get(), nullptr, nullptr, nullptr));
        result.letters.reserve(static_cast<std::size_t>(CTLineGetGlyphCount(shaped.get())));
        const auto runs = CTLineGetGlyphRuns(shaped.get());
        for (CFIndex i = 0; i < CFArrayGetCount(runs); ++i) {
            const auto run = static_cast<CTRunRef>(CFArrayGetValueAtIndex(runs, i));
            const auto font =
                static_cast<CTFontRef>(CFDictionaryGetValue(CTRunGetAttributes(run), kCTFontAttributeName));
            std::size_t face = 0;
            while (face < m_fonts.size() && !CFEqual(m_fonts[face].get(), font)) {
                ++face;
            }
            if (face == m_fonts.size()) {
                m_fonts.push_back(own(static_cast<CTFontRef>(CFRetain(font))));
            }
            const auto count = static_cast<std::size_t>(CTRunGetGlyphCount(run));
            m_ids.resize(count);
            m_positions.resize(count);
            CTRunGetGlyphs(run, CFRangeMake(0, 0), m_ids.data());
            CTRunGetPositions(run, CFRangeMake(0, 0), m_positions.data());
            for (std::size_t j = 0; j < count; ++j) {
                const auto [slot, added] = m_tiles.try_emplace({face, m_ids[j]});
                m_dirty |= added;
                const auto point = m_positions[j];
                const auto x = std::round(point.x * m_offsets);
                const auto column = std::floor(x / m_offsets);
                const auto offset = static_cast<std::size_t>(x - column * m_offsets);
                result.letters.push_back(
                    {&slot->second[offset], {static_cast<float>(column), -static_cast<float>(point.y)}});
            }
        }
        return result;
    }

    // Reserve common English and Russian letters, punctuation and ligatures on
    // first use. Switching a quest or language normally needs no new texture.
    void seed() {
        const auto add = [this](UniChar c) {
            CGGlyph id{};
            if (CTFontGetGlyphsForCharacters(m_fonts.front().get(), &c, &id, 1)) {
                m_tiles.try_emplace({0, id});
            }
        };
        for (UniChar c = 32; c < 127; ++c) {
            add(c);
        }
        for (UniChar c = 0x0410; c <= 0x044F; ++c) {
            add(c);
        }
        constexpr std::u16string_view extra = u"\u0401\u0451\u00AB\u00BB\u2013\u2014\u2018\u2019\u201C"
                                              u"\u201D\u201E\u2022\u2026\uFB00\uFB01\uFB02\uFB03\uFB04";
        for (const auto c : extra) {
            add(c);
        }
    }

    bool bake() {
        if (!m_atlas.valid() && px <= 128) {
            seed();
        }
        const auto width = std::max(64U, static_cast<u32>(std::ceil(px * (m_offsets > 1 ? 24 : 12))));
        u32 x = 0;
        u32 y = 0;
        u32 row = 0;
        for (auto& [key, tile] : m_tiles) {
            const auto box = CTFontGetBoundingRectsForGlyphs(
                m_fonts[key.first].get(), kCTFontOrientationHorizontal, &key.second, nullptr, 1);
            if (CGRectIsEmpty(box)) {
                continue;
            }
            const auto left = std::floor(CGRectGetMinX(box)) - 2;
            const auto top = std::ceil(CGRectGetMaxY(box)) + 2;
            const auto w = static_cast<u32>(std::ceil(CGRectGetMaxX(box)) - left + 2);
            const auto h = static_cast<u32>(top - std::floor(CGRectGetMinY(box)) + 2);
            if (w > width) {
                return false;
            }
            for (int i = 0; i < m_offsets; ++i) {
                if (x + w > width) {
                    x = 0;
                    y += row;
                    row = 0;
                }
                tile[i] = {
                    .position = {left, -top}, .size = {w, h}, .uvMin = {x, y}, .uvMax = {x + w, y + h}};
                x += w;
                row = std::max(row, h);
            }
        }
        const u32 rows = y + row;
        if (rows == 0 || rows > 8192) {
            return false;
        }
        std::vector<u8> mask(static_cast<std::size_t>(width) * rows);
        const auto context =
            own(CGBitmapContextCreate(mask.data(), width, rows, 8, width, nullptr, kCGImageAlphaOnly));
        if (!context) {
            return false;
        }
        CGContextSetShouldAntialias(context.get(), true);
        CGContextSetShouldSmoothFonts(context.get(), false);
        CGContextSetAllowsFontSubpixelPositioning(context.get(), true);
        CGContextSetShouldSubpixelPositionFonts(context.get(), true);
        CGContextSetAllowsFontSubpixelQuantization(context.get(), false);
        CGContextSetShouldSubpixelQuantizeFonts(context.get(), false);
        CGContextSetGrayFillColor(context.get(), 1, 1);
        auto slot = m_tiles.begin();
        for (std::size_t face = 0; face < m_fonts.size(); ++face) {
            m_ids.clear();
            m_positions.clear();
            for (; slot != m_tiles.end() && slot->first.first == face; ++slot) {
                for (int i = 0; i < m_offsets; ++i) {
                    auto& quad = slot->second[i];
                    if (quad.size.x == 0) {
                        continue;
                    }
                    // Core Graphics places the baseline relative to the bottom left.
                    const auto baseline = quad.uvMin - quad.position;
                    const double x = baseline.x + static_cast<double>(i) / m_offsets;
                    m_ids.push_back(slot->first.second);
                    m_positions.push_back(CGPointMake(x, static_cast<double>(rows) - baseline.y));
                    quad.uvMin /= Vec2(width, rows);
                    quad.uvMax /= Vec2(width, rows);
                }
            }
            if (!m_ids.empty()) {
                CTFontDrawGlyphs(m_fonts[face].get(), m_ids.data(), m_positions.data(), m_ids.size(),
                                 context.get());
            }
        }
        core::Image image(width, rows);
        for (std::size_t i = 0; i < mask.size(); ++i) {
            image.pixels()[i] = {255, 255, 255, mask[i]};
        }
        // Pixel-aligned quads sample the native antialiased coverage one to one.
        m_atlas = render::Texture(image, render::Texture::Filter::Point);
        m_dirty = !m_atlas.valid();
        return !m_dirty;
    }

    int m_offsets;
    float m_baseline = 0;
    Owned<CFDictionaryRef> m_attributes{nullptr, CFRelease};
    std::vector<Owned<CTFontRef>> m_fonts;
    std::map<std::pair<std::size_t, CGGlyph>, Tile> m_tiles;
    std::map<std::string, Line, std::less<>> m_lines;
    std::vector<CGGlyph> m_ids;
    std::vector<CGPoint> m_positions;
    std::vector<Letter> m_letters;
    std::vector<Quad> m_quads;
    render::Texture m_atlas;
    bool m_dirty = false;
};

#else

std::vector<std::size_t> breaks(std::string_view text) {
    std::vector<std::size_t> ends;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (i + 1 == text.size() || (static_cast<u8>(text[i + 1]) & 0xC0) != 0x80) {
            ends.push_back(i + 1);
        }
    }
    return ends;
}

// Use only printable ASCII from the borrowed bitmap font. The English
// translation may still have typographic punctuation encoded as UTF-8.
std::string english(std::string_view text) {
    std::string result;
    std::size_t start = 0;
    for (const auto end : breaks(text)) {
        const auto c = text.substr(start, end - start);
        start = end;
        if (c == kEllipsis) {
            result += "...";
        } else if (c == "\u2018" || c == "\u2019") {
            result += '\'';
        } else if (c == "\u201C" || c == "\u201D") {
            result += '"';
        } else if (c == "\u2013" || c == "\u2014") {
            result += '-';
        } else if (c == "\u00A0") {
            result += ' ';
        } else {
            result += c.size() == 1 && static_cast<u8>(c.front()) < 127 ? c.front() : '?';
        }
    }
    return result;
}

#endif

} // namespace

struct StoryText::State {
#if defined(__APPLE__)
    std::list<Face> faces;
    bool cyrillic = false;

    Face& face(float px, bool serif) {
        const auto match =
            std::ranges::find_if(faces, [=](const Face& f) { return px == f.px && serif == f.serif; });
        if (match != faces.end()) {
            faces.splice(faces.begin(), faces, match);
        } else {
            // Discard stale sizes after a resize instead of accumulating atlases.
            if (faces.size() >= 12) {
                faces.pop_back();
            }
            faces.emplace_front(px, serif);
        }
        return faces.front();
    }

    void trimAtlases() {
        // A large Retina title can outweigh several dialogue sizes. Keep
        // the current face and at most 24 MiB of RGBA8 atlases in total.
        constexpr std::size_t kBudget = 6 * 1024 * 1024;
        std::size_t used = 0;
        for (auto it = faces.begin(); it != faces.end(); ++it) {
            used += it->pixels();
            if (used > kBudget && it != faces.begin()) {
                faces.erase(it, faces.end());
                break;
            }
        }
    }

    explicit State(const assets::FontAtlas*) {
        cyrillic = face(16, false).coversRussian() && face(16, true).coversRussian();
    }
#else
    explicit State(const assets::FontAtlas* fallback) : atlas(fallback) {}

    const assets::FontAtlas* atlas;
    render::Texture texture;
    std::vector<Quad> quads;
    struct Layout {
        float width;
        std::vector<assets::FontAtlas::Quad> letters;
    };
    std::map<std::string, Layout, std::less<>> layouts;

    const Layout& layout(std::string_view text) {
        if (const auto found = layouts.find(text); found != layouts.end()) {
            return found->second;
        }
        if (layouts.size() >= kMaxLines) {
            layouts.clear();
        }
        const auto converted = english(text);
        const auto width = atlas->width(converted, 1);
        return layouts.emplace(text, Layout{width, atlas->layout(converted, Vec2(0), 1)}).first->second;
    }

    float scale(float px) const {
        return atlas && atlas->height() > 0 ? px / static_cast<float>(atlas->height()) : 0;
    }
#endif
};

StoryText::StoryText(const assets::FontAtlas* fallback) : m_state(std::make_unique<State>(fallback)) {}
StoryText::~StoryText() = default;
StoryText::StoryText(StoryText&&) noexcept = default;
StoryText& StoryText::operator=(StoryText&&) noexcept = default;

bool StoryText::supportsCyrillic() const noexcept {
#if defined(__APPLE__)
    return m_state->cyrillic;
#else
    return false;
#endif
}

float StoryText::lineHeight(float px, bool /*serif*/) const {
    return validSize(px) ? height(px) : 0;
}

float StoryText::measure(std::string_view text, float px, bool serif) const {
    if (!validSize(px) || text.empty()) {
        return 0;
    }
#if defined(__APPLE__)
    return m_state->face(px, serif).measure(text);
#else
    (void)serif;
    return m_state->atlas ? m_state->layout(text).width * m_state->scale(px) : 0;
#endif
}

void StoryText::draw(render::Canvas& canvas, std::string_view text, Vec2 topLeft, float px, u32 rgba,
                     bool serif) {
    drawLines(canvas, {&text, 1}, topLeft, px, 0, rgba, serif);
}

void StoryText::drawLines(render::Canvas& canvas, std::span<const std::string_view> lines, Vec2 topLeft,
                          float px, float lineStep, u32 rgba, bool serif) {
    if (!validSize(px) || lines.empty() || (rgba & 0xFFU) == 0) {
        return;
    }
#if defined(__APPLE__)
    m_state->face(px, serif).draw(canvas, lines, topLeft, lineStep, rgba);
    m_state->trimAtlases();
#else
    (void)serif;
    const auto scale = m_state->scale(px);
    if (scale == 0) {
        return;
    }
    if (!m_state->texture.valid()) {
        m_state->texture = render::Texture(m_state->atlas->image(), render::Texture::Filter::Linear);
    }
    auto& quads = m_state->quads;
    quads.clear();
    topLeft.y += (height(px) - px) * 0.5f;
    for (const auto text : lines) {
        for (const auto& q : m_state->layout(text).letters) {
            quads.push_back({topLeft + q.position * scale, q.size * scale, q.uvMin, q.uvMax});
        }
        topLeft.y += lineStep;
    }
    canvas.draw(m_state->texture, quads, rgba);
#endif
}

std::string StoryText::fit(std::string_view text, float maxWidth, float px, bool serif) const {
    if (!validSize(px) || !(maxWidth > 0)) {
        return {};
    }
    if (measure(text, px, serif) <= maxWidth) {
        return std::string(text);
    }
    if (measure(kEllipsis, px, serif) > maxWidth) {
        return {};
    }
    const auto ends = breaks(text);
    std::string candidate;
    const auto over = std::partition_point(ends.begin(), ends.end(), [&](std::size_t end) {
        candidate.assign(trimRight(text.substr(0, end))).append(kEllipsis);
        return measure(candidate, px, serif) <= maxWidth;
    });
    const auto count = over == ends.begin() ? 0 : *std::prev(over);
    return std::string(trimRight(text.substr(0, count))).append(kEllipsis);
}

std::vector<std::string_view> StoryText::wrap(std::string_view text, float maxWidth, float px,
                                              bool serif) const {
    std::vector<std::string_view> lines;
    if (!validSize(px) || !(maxWidth > 0)) {
        return lines;
    }
    while (!text.empty()) {
        const auto newline = text.find_first_of("\r\n");
        auto paragraph = trimRight(text.substr(0, newline));
        if (paragraph.empty() && newline != std::string_view::npos) {
            lines.push_back(paragraph);
        }
        while (!paragraph.empty()) {
            paragraph.remove_prefix(paragraph.find_first_not_of(kSpaces));
            std::size_t fits = 0;
            for (std::size_t start = 0; start < paragraph.size();) {
                const auto end = std::min(paragraph.find_first_of(kSpaces, start), paragraph.size());
                if (measure(paragraph.substr(0, end), px, serif) > maxWidth) {
                    if (fits == 0) {
                        const auto ends = breaks(paragraph.substr(0, end));
                        const auto over = std::partition_point(ends.begin(), ends.end(), [&](std::size_t n) {
                            return measure(paragraph.substr(0, n), px, serif) <= maxWidth;
                        });
                        fits = ends.empty() ? end : over == ends.begin() ? ends.front() : *std::prev(over);
                    }
                    break;
                }
                fits = end;
                start = paragraph.find_first_not_of(kSpaces, end);
            }
            lines.push_back(paragraph.substr(0, fits));
            paragraph.remove_prefix(fits);
        }
        if (newline == std::string_view::npos) {
            break;
        }
        const bool pair = text.substr(newline).starts_with("\r\n");
        text.remove_prefix(newline + (pair ? 2 : 1));
    }
    return lines;
}

} // namespace mm6r::app
