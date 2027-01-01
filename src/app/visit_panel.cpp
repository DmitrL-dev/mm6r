#include "mm6r/app/in_game.h"
#include "mm6r/render/canvas.h"
#include "mm6r/ui/text_pattern.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hud_layout.h"
#include "visit_layout.h"
#include "visits.h"

namespace mm6r::app {
namespace {

constexpr u32 kPaper = 0xF3EEE1FF;
constexpr u32 kHeading = 0xFFE3A9FF;
constexpr u32 kAmber = 0xE1B66FFF;
constexpr u32 kFaint = 0xABBAC3FF;
constexpr u32 kEdge = 0xB3925D78;
constexpr u32 kRule = 0xB4C9D02B;
constexpr u32 kSlate = 0x101B24EA;
constexpr u32 kHover = 0xE6B36228;
constexpr int kClose = -1;
constexpr int kToggleLanguage = -2;
constexpr int kPrevious = -3;
constexpr int kNext = -4;
constexpr int kMark = -5;
constexpr int kWeather = -6;
constexpr int kEnglish = -7;
constexpr int kRussian = -8;
constexpr u32 kWater = 0x8EC4D6FF;
constexpr std::array<std::string_view, 8> kPoints{"north", "northEast", "east", "southEast",
                                                  "south", "southWest", "west", "northWest"};

std::string percent(float value) {
    return std::format("{}%", std::lround(100 * std::clamp(value, 0.0f, 1.0f)));
}

std::string degrees(float value, bool russian, bool bitmap) {
    auto result = std::format("{:.1f}", std::abs(value) < 0.05f ? 0.0f : value);
    if (russian) {
        std::ranges::replace(result, '.', ',');
    }
    return result.append(bitmap ? " C" : " \u00B0C");
}

std::string_view shortcutFor(const Binding& binding, std::string_view middleMouse) {
    const auto key = binding.keyName();
    // Settings reserve the left and right buttons. A command with only a
    // middle-button binding still has a usable shortcut.
    return key.empty() && !binding.inputs.empty() ? middleMouse : key;
}

// InGame handles global commands first. Only the open journal also gives
// its two rebindable commands priority over the panel's fixed shortcuts.
std::string_view panelShortcut(const ControlKeys& keys, bool journal,
                               std::initializer_list<platform::Key> alternatives) {
    for (const auto key : alternatives) {
        const auto bound = [key](const Binding& binding) {
            return std::ranges::any_of(binding.inputs, [key](const Input& in) { return in.key == key; });
        };
        if (bound(keys.fullscreen) || bound(keys.frameRate) || bound(keys.spot) ||
            (journal && (bound(keys.localJournal) || bound(keys.liveWeather)))) {
            continue;
        }
        return platform::nameOf(key);
    }
    return {};
}

// Meteorological bearings name the source of the wind. The world's axes
// point east and north, while y on the dial runs downwards.
struct Bearing {
    Vec2 from{0};
    int azimuth = 0;
    std::string_view point = "calm";

    explicit Bearing(Vec2 flow) {
        if (glm::length(flow) < 0.005f) {
            return;
        }
        from = glm::normalize(Vec2(-flow.x, flow.y));
        const float angle = std::atan2(from.x, -from.y) * 180 / std::numbers::pi_v<float>;
        azimuth = (static_cast<int>(std::round(angle)) + 360) % 360;
        point = kPoints[((azimuth + 22) / 45) % 8];
    }
};

struct Box {
    float x, y, w, h;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};

using Lines = std::vector<std::string_view>;
using Quad = render::Canvas::Quad;

// Rasterize text at the actual display size and snap the two sides of a rule independently.
struct Ink : VisitLayout {
    render::Canvas& canvas;
    StoryText& type;
    Vec2 pointer;

    Ink(render::Canvas& surface, StoryText& text, IVec2 viewport, Vec2 pointerPixels)
        : VisitLayout(viewport), canvas(surface), type(text), pointer(pointerPixels / unit) {}

    Box bounds(bool journal, float facesTop = 0) const {
        const float top = journal ? 44.f : 52.f;
        const float faces = facesTop / unit;
        const float bottom = faces > top + 500 && faces < extent.y ? faces - 60 : extent.y - top;
        if (journal) {
            const auto w = std::min(extent.x - 72, 978.0f);
            return {(extent.x - w) / 2, top, w, bottom - top};
        }
        return {cardLeft, top, cardWidth, bottom - top};
    }

    bool over(Box b) const {
        return pointer.x >= b.x && pointer.y >= b.y && pointer.x < b.right() && pointer.y < b.bottom();
    }

    void fill(Box box, u32 colour) const {
        const float x = std::round(box.x * unit);
        const float y = std::round(box.y * unit);
        canvas.fill({x, y},
                    {std::max(1.0f, std::round(box.right() * unit) - x),
                     std::max(1.0f, std::round(box.bottom() * unit) - y)},
                    colour);
    }

    void frame(Box b) const {
        fill({b.x - 4, b.y + 3, b.w + 8, b.h + 5}, 0x03070942);
        fill(b, kSlate);
        fill({b.x, b.y, b.w, 1}, kEdge);
        fill({b.x, b.bottom(), b.w, 1}, kEdge);
        fill({b.x, b.y, 1, b.h}, kEdge);
        fill({b.right(), b.y, 1, b.h}, kEdge);
        fill({b.x, b.y, 48, 2}, kAmber);
        fill({b.x, b.y, 2, 16}, kAmber);
        fill({b.right() - 47, b.bottom() - 1, 48, 2}, kAmber);
        fill({b.right() - 1, b.bottom() - 15, 2, 16}, kAmber);
    }

    // A small lozenge, the journal's wayfinding symbol.
    void diamond(float x, float y, float radius, u32 colour) const {
        std::array<Quad, 96> rows;
        const int half = std::clamp(static_cast<int>(std::round(radius * unit)), 1, 48);
        const float cx = std::round(x * unit);
        const float cy = std::round(y * unit);
        for (int i = 0; i < half; ++i) {
            const auto w = static_cast<float>(half - i);
            rows[2 * i] = {{cx - w, cy + i}, {2 * w, 1}};
            rows[2 * i + 1] = {{cx - w, cy - i - 1}, {2 * w, 1}};
        }
        canvas.fill(std::span(rows).first(static_cast<std::size_t>(half * 2)), colour);
    }

    // A two-stroke needle can point anywhere on the compass. Build its
    // short strokes in one batch, including when the target is behind us.
    void arrow(Vec2 centre, Vec2 direction, float size, u32 colour) const {
        const Vec2 side(-direction.y, direction.x);
        const Vec2 tip = centre + direction * size * 0.64f;
        const Vec2 back = centre - direction * size * 0.46f;
        std::array<Quad, 128> dots;
        const int n = std::clamp(static_cast<int>(std::ceil(size * unit * 1.2f)), 1, 63);
        const float stroke = std::max(1.0f, std::round(1.9f * unit));
        for (int i = 0; i <= n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            const Vec2 at = (tip + (back - tip) * t) * unit - Vec2(stroke / 2);
            const Vec2 offset = side * (size * unit * 0.85f * t);
            dots[2 * i] = {at - offset, Vec2(stroke)};
            dots[2 * i + 1] = {at + offset, Vec2(stroke)};
        }
        canvas.fill(std::span(dots).first(static_cast<std::size_t>(2 * n + 2)), colour);
    }

    void rose(Vec2 centre, float radius, Vec2 from) const {
        // Batch the engraved divisions, then draw the two halves of the
        // pointer. A still vane has only its central pivot.
        std::vector<Quad> dots;
        dots.reserve(960);
        const auto stroke = [&](Vec2 axis, float begin, float end, float base, float tip) {
            const int n = std::max(1, static_cast<int>(std::ceil((end - begin) * unit)));
            for (int i = 0; i <= n; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(n);
                const auto at = (centre + axis * std::lerp(begin, end, t)) * unit;
                const float size = std::max(1.0f, std::round(std::lerp(base, tip, t) * unit));
                dots.push_back({{std::round(at.x - size / 2), std::round(at.y - size / 2)}, Vec2(size)});
            }
        };
        for (int i = 0; i < 72; ++i) {
            const auto angle = std::numbers::pi_v<float> * i / 36;
            const float depth = i % 9 == 0 ? 12.f : i % 3 == 0 ? 6.f : 2.f;
            stroke({std::sin(angle), -std::cos(angle)}, radius - depth, radius, 1, i % 9 == 0 ? 3.f : 1.f);
        }
        canvas.fill(dots, 0x849599FF);
        dots.clear();
        for (int i = 0; i < 8; ++i) {
            const auto angle = std::numbers::pi_v<float> * i / 4;
            stroke({std::sin(angle), -std::cos(angle)}, 0, radius * (i % 2 == 0 ? 0.71f : 0.41f), 8, 1);
        }
        canvas.fill(dots, 0x32424CFF);
        if (from != Vec2(0)) {
            dots.clear();
            stroke(-from, 0, radius * 0.58f, 10, 1);
            canvas.fill(dots, 0x8A9FA8FF);
            dots.clear();
            stroke(from, 0, radius * 0.87f, 12, 1);
            canvas.fill(dots, kAmber);
        }
        diamond(centre.x, centre.y, 9, 0x101B24FF);
        diamond(centre.x, centre.y, 5, kHeading);
    }

    float px(float size) const { return std::max(11.0f, std::round(size * unit * 2) / 2); }
    float step(float size) const { return type.lineHeight(px(size)) / unit; }
    float width(std::string_view s, float size, bool serif = false) const {
        return type.measure(s, px(size), serif) / unit;
    }

    void label(std::string_view s, float x, float y, float size, u32 colour, bool serif = false) const {
        type.draw(canvas, s, Vec2(x, y) * unit, px(size), colour, serif);
    }

    void fitted(std::string_view s, float x, float y, float maximum, float size, u32 colour,
                bool serif = false) const {
        if (width(s, size, serif) <= maximum) {
            label(s, x, y, size, colour, serif);
        } else {
            label(type.fit(s, maximum * unit, px(size), serif), x, y, size, colour, serif);
        }
    }

    Lines wrap(std::string_view s, float maximum, float size) const {
        return type.wrap(s, maximum * unit, px(size));
    }

    float block(const Lines& lines, float x, float y, float size, u32 colour) const {
        const auto line = step(size);
        type.drawLines(canvas, lines, Vec2(x, y) * unit, px(size), line * unit, colour);
        return y + line * static_cast<float>(lines.size());
    }

    float key(std::string_view name, float left, float middle, bool lit = false) const {
        const auto w = width(name, 14);
        const float box = std::max(25.0f, w + 14);
        fill({left, middle - 12, box, 24}, lit ? kAmber : kEdge);
        fill({left + 1, middle - 11, box - 2, 22}, lit ? 0x533D23FF : 0x1B2933FF);
        label(name, left + (box - w) / 2, middle - step(14) / 2, 14, lit ? kHeading : kPaper);
        return left + box + 10;
    }

    void command(Box b, std::string_view shortcut, std::string_view caption, bool tracked = false) const {
        const bool lit = over(b);
        if (lit || tracked) {
            fill(b, kHover);
        }
        const float mid = b.y + b.h / 2;
        const float start = shortcut.empty() ? b.x + 12 : key(shortcut, b.x + 7, mid, lit);
        fitted(caption, start, mid - step(16) / 2, b.right() - start - 5, 16,
               lit || tracked ? kHeading : kPaper);
    }

    void prompt(float y, std::string_view shortcut, std::string_view action) const {
        const float textWidth = std::min(width(action, 17), extent.x * 0.52f);
        const float keyWidth = shortcut.empty() ? 0 : std::max(25.0f, width(shortcut, 14) + 14) + 10;
        const float w = textWidth + keyWidth + 32;
        const float x = (extent.x - w) / 2;
        fill({x, y - 22, w, 44}, kSlate);
        fill({x, y - 22, 2, 44}, kAmber);
        const float start = shortcut.empty() ? x + 16 : key(shortcut, x + 16, y);
        fitted(action, start, y - step(17) / 2, textWidth, 17, kPaper);
    }
};

} // namespace

void Visits::toggle(IVec2 viewport, float unit) {
    const Ink ink(*m_play.m_canvas, m_text, viewport, m_play.m_pointer);
    const auto frame = ink.bounds(m_journal);
    const auto& keys = m_play.m_controls.keys();
    if (m_journal && (m_observations || m_play.m_options.sky.atmosphere.active)) {
        const auto shortcut = shortcutFor(keys.liveWeather, words("middleMouse"));
        const auto label = words(m_observations ? "stories" : "weather");
        const float width = std::max(144.0f, ink.width(shortcut, 14) + ink.width(label, 16) + 44);
        const Box tab{frame.right() - (m_text.supportsCyrillic() ? 149 : 20) - width, frame.y + 15, width,
                      36};
        m_buttons.push_back({Vec2(tab.x, tab.y) * unit, Vec2(tab.w, tab.h) * unit, kWeather});
        ink.command(tab, shortcut, label);
    }
    if (!m_text.supportsCyrillic()) {
        return;
    }
    const Box toggleKey{frame.right() - 139, frame.y + 15, 43, 36};
    const auto button = [&](Box b, int action) {
        m_buttons.push_back({Vec2(b.x, b.y) * unit, Vec2(b.w, b.h) * unit, action});
        const bool lit = ink.over(b);
        if (lit) {
            ink.fill(b, kHover);
        }
        return lit;
    };
    const auto shortcut = panelShortcut(keys, m_journal, {platform::Key::F2});
    const float middle = toggleKey.y + toggleKey.h / 2;
    if (!shortcut.empty()) {
        const bool lit = button(toggleKey, kToggleLanguage);
        const float width = std::max(25.0f, ink.width(shortcut, 14) + 14);
        ink.key(shortcut, toggleKey.x + (toggleKey.w - width) / 2, middle, lit);
    }
    const auto language = [&](Box b, std::string_view label, int action, bool active) {
        const bool lit = button(b, action);
        ink.label(label, b.x + (b.w - ink.width(label, 14)) / 2, middle - ink.step(14) / 2, 14,
                  active ? kHeading
                  : lit  ? kPaper
                         : kFaint);
    };
    const Box english{toggleKey.right(), toggleKey.y, 38, toggleKey.h};
    const Box russian{english.right(), english.y, english.w, english.h};
    language(english, "EN", kEnglish, !m_russian);
    language(russian, "RU", kRussian, m_russian);
    ink.fill({russian.x, russian.y + 11, 1, 14}, kEdge);
}

void Visits::panel(IVec2 viewport) {
    m_buttons.clear();
    if (!m_talk || !m_node || viewport.x <= 0 || viewport.y <= 0) {
        return;
    }
    const Ink ink(*m_play.m_canvas, m_text, viewport, m_play.m_pointer);
    auto frame = ink.bounds(false, m_play.facesTop());
    const auto& campaign = story();
    const auto choices = campaign.options(*m_node, m_play.m_world.storyFlags());
    const auto& reply = m_node->text.in(m_russian);
    const auto weather = !m_inspecting && m_node->when ? weatherLine() : std::string_view{};
    const float left = frame.x + 30;
    const float width = frame.w - 60;
    const auto push = [&](Box b, int action) {
        m_buttons.push_back({Vec2(b.x, b.y) * ink.unit, Vec2(b.w, b.h) * ink.unit, action});
    };

    // Leave the actor on the left and fit the complete exchange on the
    // right. Measure actual line breaks before placing any hit rectangles.
    const float gap = ink.extent.x < 1080 ? 8.f : 14.f;
    const float start = 103 + gap;
    const float footer = 34 + gap * 2;
    float body = 20;
    float option = 18;
    float aside = 16;
    Lines speech, remark;
    std::vector<Lines> answers(choices.size());
    const auto rowHeight = [&](const Lines& lines) {
        return std::max(30.0f + gap, 3.0f + gap + ink.step(option) * static_cast<float>(lines.size()));
    };
    for (;;) {
        speech = ink.wrap(reply, width, body);
        remark = ink.wrap(weather, width - 16, aside);
        float total = start + ink.step(body) * static_cast<float>(speech.size()) + 9 + gap + footer;
        if (!remark.empty()) {
            total += gap + ink.step(aside) * static_cast<float>(remark.size());
        }
        for (std::size_t i = 0; i < choices.size(); ++i) {
            answers[i] = ink.wrap(choices[i]->say.in(m_russian), width - 56, option);
            total += rowHeight(answers[i]);
        }
        if (total <= frame.h || body <= 16) {
            frame.h = total;
            break;
        }
        body -= 2;
        option -= 1;
        aside -= 1;
    }

    ink.frame(frame);
    ink.diamond(left + 5, frame.y + 33, 5, kAmber);
    ink.fitted(campaign.title.in(m_russian), left + 20, frame.y + 33 - ink.step(16) / 2, width - 135, 16,
               kAmber);
    toggle(viewport, ink.unit);
    ink.fitted(m_talk->name.in(m_russian), left, frame.y + 51, width, 34, kHeading, true);
    ink.fill({left, frame.y + 101, width, 1}, kEdge);
    float y = frame.y + start;
    if (!remark.empty()) {
        const float end = ink.block(remark, left + 16, y, aside, kFaint);
        ink.fill({left, y + 3, 2, end - y - 6}, kEdge);
        y = end + gap;
    }
    y = ink.block(speech, left, y, body, kPaper) + 9 + gap;
    for (std::size_t i = 0; i < answers.size(); ++i) {
        const Box row{left - 8, y, width + 16, rowHeight(answers[i])};
        push(row, static_cast<int>(i));
        const bool lit = ink.over(row);
        ink.fill(row, lit ? kHover : 0x8CBADB0C);
        ink.fill({row.x, y, row.w, 1}, lit ? kAmber : kRule);
        if (lit) {
            ink.fill({row.x, y, 2, row.h}, kAmber);
        }
        const auto x = ink.key(std::to_string(i + 1), left + 4, y + row.h / 2, lit || i == m_answer);
        const auto textHeight = ink.step(option) * static_cast<float>(answers[i].size());
        ink.block(answers[i], x, y + (row.h - textHeight) / 2, option, lit ? kHeading : kPaper);
        y += row.h;
    }
    ink.fill({left - 8, y, width + 16, 1}, kRule);
    const Box close{left - 8, y + (footer - 40) / 2, width + 16, 40};
    push(close, kClose);
    ink.command(close, "Esc", words(m_inspecting ? "back" : "farewell"), choices.empty());
}

void Visits::ledger(IVec2 viewport) {
    using platform::Key;
    m_buttons.clear();
    if (viewport.x <= 0 || viewport.y <= 0) {
        return;
    }
    const Ink ink(*m_play.m_canvas, m_text, viewport, m_play.m_pointer);
    const auto frame = ink.bounds(true, m_play.facesTop());
    const auto push = [&](Box b, int action) {
        m_buttons.push_back({Vec2(b.x, b.y) * ink.unit, Vec2(b.w, b.h) * ink.unit, action});
    };
    const auto arrow = [&](Box b, Vec2 direction, int action, bool enabled) {
        if (enabled) {
            push(b, action);
            if (ink.over(b)) {
                ink.fill(b, kHover);
            }
        }
        ink.arrow({b.x + b.w / 2, b.y + b.h / 2}, direction, 7, enabled ? kAmber : kRule);
    };
    const float left = frame.x + 30;
    const float right = frame.right() - 30;
    const float split = frame.x + frame.w * 0.395f;
    const float body = frame.y + 123;
    const float footer = frame.bottom() - 61;
    ink.frame(frame);
    ink.diamond(left + 5, frame.y + 33, 5, kAmber);
    ink.label(words("journal"), left + 20, frame.y + 33 - ink.step(14) / 2, 14, kAmber);
    toggle(viewport, ink.unit);
    ink.fill({left, body - 20, right - left, 1}, kEdge);
    ink.fill({left, footer, right - left, 1}, kEdge);
    const Box close{left - 7, footer + 10, 152, 40};
    push(close, kClose);
    ink.command(close, "Esc", words("close"));
    if (m_observations) {
        observationPage(viewport);
        return;
    }
    if (m_page >= m_pages.size() || m_pages[m_page] >= m_stories.size()) {
        ink.label(words("empty"), left, body, 18, kFaint);
        return;
    }

    const auto& campaign = m_stories[m_pages[m_page]];
    const auto& flags = m_play.m_world.storyFlags();
    const auto& keys = m_play.m_controls.keys();
    ink.fitted(campaign.title.in(m_russian), left, frame.y + 48, right - left - 174, 34, kHeading, true);
    if (m_pages.size() > 1) {
        const auto count = std::format("{:02} / {:02}", m_page + 1, m_pages.size());
        const float middle = frame.y + 72;
        ink.label(count, right - 65 - ink.width(count, 16) / 2, middle - ink.step(16) / 2, 16, kPaper);
        arrow({right - 135, middle - 17, 36, 34}, {-1, 0}, kPrevious, true);
        arrow({right - 31, middle - 17, 36, 34}, {1, 0}, kNext, true);
        const Box next{left + 158, footer + 10, 218, 40};
        push(next, kNext);
        ink.command(next, panelShortcut(keys, true, {Key::Tab, Key::Right}), words("nextStory"));
    }

    const auto list = leads();
    const float column = split - left - 20;
    const float detail = split + 28;
    const float width = right - detail;
    ink.fill({split, body - 3, 1, footer - body - 16}, kRule);
    ink.label(words("contacts"), left, body, 14, kAmber);
    ink.label(words("entry"), detail, body, 14, kAmber);
    float y = body + 30;
    const auto current = std::ranges::find_if(campaign.journal, [&](const game::JournalEntry& entry) {
        return campaign.matches(entry.when, flags);
    });
    if (current != campaign.journal.end()) {
        const auto summary = ink.wrap(current->text.in(m_russian), width, 18);
        y = ink.block(summary, detail, y, 18, kPaper);
    }
    if (list.empty()) {
        ink.block(ink.wrap(words("empty"), column, 16), left, body + 36, 16, kFaint);
        return;
    }

    m_row = std::min(m_row, list.size() - 1);
    const float itemY = body + 34;
    const auto rows = std::min(
        list.size(), static_cast<std::size_t>(std::max(1.0f, std::floor((footer - itemY - 12) / 50))));
    m_top = std::min({m_top, m_row, list.size() - rows});
    if (m_row - m_top >= rows) {
        m_top = m_row - rows + 1;
    }
    const auto count = std::format("{} / {}", m_row + 1, list.size());
    ink.label(count, split - 96 - ink.width(count, 14), body, 14, kFaint);
    arrow({split - 88, body - 7, 32, 32}, {0, -1}, static_cast<int>(m_row) - 1, m_row > 0);
    arrow({split - 53, body - 7, 32, 32}, {0, 1}, static_cast<int>(m_row) + 1, m_row + 1 < list.size());
    for (std::size_t i = m_top; i < m_top + rows; ++i) {
        const auto address = list[i];
        const auto& person = m_stories[address.story].residents[address.resident];
        const Box row{left - 7, itemY + 50 * static_cast<float>(i - m_top), column + 7, 49};
        push(row, static_cast<int>(i));
        const bool selected = i == m_row;
        const bool tracked = m_mark == address;
        if (selected || ink.over(row)) {
            ink.fill(row, selected ? 0xD4A35830 : kHover);
        }
        if (selected) {
            ink.fill({row.x, row.y, 2, row.h}, kAmber);
        }
        if (tracked) {
            ink.diamond(left + 10, row.y + 24, 6, kAmber);
        }
        ink.fitted(person.talk.name.in(m_russian), left + 28, row.y + 2, column - 36, 17,
                   selected ? kHeading : kPaper);
        ink.fitted(mapName(person.map), left + 28, row.y + 25, column - 36, 14, kFaint);
    }

    const auto address = list[m_row];
    const auto& source = m_stories[address.story];
    const auto& person = source.residents[address.resident];
    const bool met = source.met(person, flags);
    ink.fill({detail, y + 17, width, 1}, kRule);
    y += 32;
    ink.fitted(person.talk.name.in(m_russian), detail, y, width, 25, kHeading, true);
    y += ink.step(25) + 3;
    const auto location = std::format("{}  /  {}", mapName(person.map), words(met ? "met" : "unmet"));
    ink.fitted(location, detail, y, width, 15, kAmber);
    y += ink.step(15) + 10;
    if (person.note) {
        ink.block(ink.wrap(person.note->in(m_russian), width, 17), detail, y, 17, kFaint);
    }
    const Box mark{right - 280, footer + 10, 287, 40};
    push(mark, kMark);
    ink.command(mark, panelShortcut(keys, true, {Key::Enter, Key::Space}),
                words(m_mark == address ? "unmark" : "mark"), true);
}

// The room camera and air stop when the journal opens. Look back along
// that sightline, ending just in front of the invisible service plane.
std::string_view Visits::Room::courtNote(u32 house, const assets::Atmosphere& air, float base,
                                         float aspect) const {
    if (!native || !decor.host || decor.style != assets::InteriorStyle::Court || !air.active)
        return {};
    const float depth = decor.size.y;
    const auto seen = [&](float x, float z, float inset) {
        const Vec3 point(x, depth - inset, z);
        const auto p = camera.onView(point, aspect);
        if (!p || std::abs(p->x) > .97f || std::abs(p->y) > .9f)
            return false;
        const float front = depth - 18 - camera.position.y;
        const auto ray = point - camera.position;
        return front > 0 && ray.y > front &&
               collider.clear(camera.position, camera.position + ray * (front / ray.y));
    };
    switch (house) {
    case 154: {
        const float x = decor.size.x / 2 - 72;
        if (air.wind > base + .01f && (seen(x, 250, 7) || seen(-x, 250, 7)))
            return "courtGust";
        break;
    }
    case 156:
        if (air.sun.x > 0 && air.sun.z > -.07f && air.sun.z < .18f && depth - camera.position.y > depth / 2 &&
            seen(0, 48, 15))
            return "courtDawn";
        break;
    case 158:
        if (air.weather.w > .19f && seen(0, 393, 14))
            return "courtFog";
        break;
    case 160:
        if (air.sun.z < -.14f && air.cover < .56f && seen(0, 393, 14))
            return "courtNight";
        break;
    case 162:
        if (air.weather.y > .15f && seen(0, 393, 14))
            return "courtSnow";
        break;
    case 164:
        if (air.weather.x > .06f && air.damp > .05f && seen(0, 48, 15))
            return "courtRain";
        break;
    }
    return {};
}

std::string Visits::observationCaption(IVec2 viewport, float base) {
    const auto context = words(m_room ? "outside" : "snapshot");
    const auto* house = m_play.m_world.house();
    // inRoom() is false while the journal is open. The native house
    // remains the authority even if several entrances share its script.
    if (m_room && house && m_play.m_options.modernGraphics && viewport.x > 0 && viewport.y > 0) {
        const auto key = m_room->courtNote(house->number, m_play.m_options.sky.atmosphere, base,
                                           static_cast<float>(viewport.x) / viewport.y);
        const auto it = m_labels.find(key);
        if (!key.empty() && it != m_labels.end() && !it->second.in(m_russian).empty()) {
            const Ink ink(*m_play.m_canvas, m_text, viewport, m_play.m_pointer);
            auto line = std::format("{}    {}", context, it->second.in(m_russian));
            const float available =
                ink.bounds(true, m_play.facesTop()).w - 60 - ink.width(words("weather"), 34, true) - 24;
            if (ink.width(line, 16) <= available)
                return line;
        }
    }
    return std::string(context);
}

void Visits::observationPage(IVec2 viewport) {
    const Ink ink(*m_play.m_canvas, m_text, viewport, m_play.m_pointer);
    const auto frame = ink.bounds(true, m_play.facesTop());
    const float left = frame.x + 30;
    const float right = frame.right() - 30;
    const float top = frame.y + 123;
    const float bottom = frame.bottom() - 61;
    const float split = frame.x + frame.w * 0.38f;
    const float detail = split + 28;
    const auto endLabel = [&](std::string_view value, float y, float size, u32 colour) {
        ink.label(value, right - ink.width(value, size), y, size, colour);
    };
    ink.label(words("weather"), left, frame.y + 48, 34, kHeading, true);
    const auto& air = m_play.m_options.sky.atmosphere;
    if (!air.active) {
        ink.label(words("noReadings"), left, top, 18, kFaint);
        return;
    }
    const auto weather = m_play.m_world.weatherNow();
    const float base = weather.snow ? std::max(0.56f, weather.windStrength) : weather.windStrength;
    endLabel(observationCaption(viewport, base), frame.y + 73 - ink.step(16) / 2, 16, kFaint);
    const auto shortcut = shortcutFor(m_play.m_controls.keys().liveWeather, words("middleMouse"));
    if (!shortcut.empty()) {
        endLabel(ui::filledPattern(words("weatherShortcut"), {shortcut}), bottom + 30 - ink.step(16) / 2, 16,
                 kFaint);
    }
    ink.fill({split, top - 3, 1, bottom - top - 16}, kRule);

    const Bearing wind(air.airflow);
    const float radius = std::min(96.0f, (bottom - top) / 2 - 65);
    const Vec2 centre{(left + split - 24) / 2, (top + bottom) / 2 - 10};
    const auto centred = [&](std::string_view s, Vec2 at, float size, u32 colour) {
        ink.label(s, at.x - ink.width(s, size) / 2, at.y - ink.step(size) / 2, size, colour);
    };
    centred(words("windFrom"), {centre.x, top + 10}, 14, kAmber);
    ink.rose(centre, radius, wind.from);
    for (std::size_t i = 0; i < 4; ++i) {
        constexpr std::array<Vec2, 4> axes{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};
        centred(words(kPoints[i * 2]), centre + (radius + 16) * axes[i], 16, i == 0 ? kHeading : kFaint);
    }
    const bool bitmap = !m_text.supportsCyrillic();
    const auto direction = wind.from == Vec2(0) ? std::string(words("calm"))
                                                : std::format("{}   {:03}{}", words(wind.point), wind.azimuth,
                                                              bitmap ? " deg" : "\u00B0");
    centred(direction, {centre.x, bottom - 31}, 19, kHeading);

    ink.label(degrees(air.temperature, m_russian, bitmap), detail, top - 9, 34, kHeading, true);
    const auto dew = std::format("{}   {}", words("dewPoint"), degrees(air.dewPoint, m_russian, bitmap));
    endLabel(dew, top + 17 - ink.step(16) / 2, 16, kFaint);
    const float width = right - detail;
    const float step = (bottom - top - 53) / 5;
    const auto gauge = [&](int row, std::string_view name, float level, u32 colour, float base = -1) {
        const float y = top + 49 + row * step;
        ink.label(name, detail, y, 17, kPaper);
        const float bar = y + ink.step(17) + 5;
        ink.fill({detail, bar, width, 4}, 0x354650FF);
        if (level > 0) {
            ink.fill({detail, bar, width * std::min(1.0f, level), 4}, colour);
        }
        if (base >= 0) {
            // The thin notch is the prevailing strength. The coloured
            // length includes the gust or lull at the party's position.
            ink.fill({detail + width * base - 1, bar - 3, 2, 10}, kPaper);
            const auto normal = std::format("{} {}", words("prevailing"), percent(base));
            ink.label(normal, detail + width * 0.43f, y, 16, kFaint);
            const auto state = level > base + 0.01f ? "gust" : level < base - 0.01f ? "lull" : "steady";
            endLabel(std::format("{} {}", words(state), percent(level)), y, 17, colour);
        } else {
            endLabel(percent(level), y, 17, colour);
        }
    };
    gauge(0, words("wind"), air.wind, kAmber, base);
    gauge(1, words("humidity"), air.humidity, kWater);
    gauge(2, words("clouds"), air.cover, kFaint);
    gauge(3, words("damp"), air.damp, kWater);
    gauge(4, words("shelter"), 1 - air.exposure, kAmber);
}

void Visits::hint(IVec2 viewport, std::string_view action) {
    if (action.empty() || viewport.x <= 0 || viewport.y <= 0) {
        return;
    }
    const Ink ink(*m_play.m_canvas, m_text, viewport, m_play.m_pointer);
    // The trigger acts straight ahead. In pointer mode the left button,
    // unlike the trigger, acts on the object the player is pointing at.
    auto key = shortcutFor(m_play.m_controls.keys().trigger, words("middleMouse"));
    if (!m_play.relativeMouse() || key.empty()) {
        key = words("leftMouse");
    }
    ink.prompt(ink.extent.y * 0.685f, key, action);
}

void Visits::threshold(IVec2 viewport) {
    if (!m_room || m_node || m_journal || viewport.x <= 0 || viewport.y <= 0) {
        return;
    }
    const auto& room = *m_room;
    const Ink ink(*m_play.m_canvas, m_text, viewport, m_play.m_pointer);
    std::string_view name = room.name;
    if (room.occupant) {
        name = resident().talk.name.in(m_russian);
    }
    if (!name.empty()) {
        const auto width = std::min(ink.width(name, 21, true), ink.extent.x * 0.46f);
        ink.fill({18, 18, width + 51, 40}, kSlate);
        ink.diamond(36, 38, 5, kAmber);
        ink.fitted(name, 52, 38 - ink.step(21) / 2, width, 21, kHeading, true);
    }
    float right = ink.extent.x - 18;
    const auto command = [&](std::string_view key, std::string_view label) {
        const float width = std::max(25.0f, ink.width(key, 14) + 14) + ink.width(label, 16) + 34;
        ink.fill({right - width, 18, width, 40}, kSlate);
        const auto left = ink.key(key, right - width + 12, 38);
        ink.label(label, left, 38 - ink.step(16) / 2, 16, kPaper);
        right -= width + 4;
    };
    command("Esc", words("leaveRoom"));
    const auto journalKey = shortcutFor(m_play.m_controls.keys().localJournal, words("middleMouse"));
    if (!m_pages.empty() && !journalKey.empty()) {
        command(journalKey, words("book"));
    }

    const auto& camera = room.camera;
    const auto half = ink.extent * 0.5f;
    std::optional<Box> first;
    const auto mark = [&](Vec3 point, bool stair, std::string_view edge) {
        const auto projected = camera.onView(point, half.x / half.y);
        const bool visible = projected && std::abs(projected->x) <= 1 && std::abs(projected->y) <= 1;
        if (visible && stair) {
            return;
        }
        if (!visible && !stair && (edge.empty() || room.time >= room.guideUntil)) {
            return;
        }
        if (!room.collider.clear(camera.position, point)) {
            return;
        }
        if (visible) {
            // Leave the sight line and the actionable point clear.
            auto at = half + Vec2(projected->x, -projected->y) * half;
            at.x = std::clamp(at.x + (edge.empty() ? 0 : 17), 12.0f, ink.extent.x - 12);
            at.y -= edge.empty() ? 14 : 21;
            if (at.y >= 72) {
                ink.diamond(at.x, at.y, 8, 0x101B24D0);
                ink.diamond(at.x, at.y, 5, kAmber);
                ink.diamond(at.x, at.y, 2, kHeading);
            }
            return;
        }

        // An off-screen object gets a short-lived edge cue. Behind the
        // viewer choose a side to turn towards, never a mirrored projection.
        const auto side = glm::dot(point - camera.position, camera.right());
        const Vec2 ray = projected ? Vec2(projected->x, -projected->y) : Vec2(side < 0 ? -1 : 1, 0);
        const float width = ink.width(edge, 16) + 48;
        const auto limit = half - Vec2(width / 2 + 14, 93);
        const float scale = std::max(std::abs(ray.x), std::abs(ray.y));
        auto at = half + limit * (ray / scale);
        const auto x = at.x - width / 2;
        if (first && x < first->right() + 6 && x + width > first->x - 6 &&
            std::abs(first->y + 17 - at.y) < 41) {
            at.y = first->y + 17 + (first->y + 17 > half.y ? -42 : 42);
        }
        first = Box{x, at.y - 17, width, 34};
        ink.fill(*first, kSlate);
        const bool left = ray.x < 0;
        ink.arrow({left ? x + 17 : x + width - 17, at.y}, glm::normalize(ray), 9, kAmber);
        ink.label(edge, x + (left ? 34 : 14), at.y - ink.step(16) / 2, 16, kPaper);
    };
    const auto& flags = m_play.m_world.storyFlags();
    const auto size = room.decor.size;
    if (room.keeper && (room.native || (room.occupant && story().greeting(resident().talk, flags)))) {
        // Follow the host's crown as the viewer moves along the counter.
        // Stop the sight line just before the solid service face at depth - 17.
        const float front = size.y - 18 - camera.position.y;
        if (front > 0) {
            const Vec3 crown(0, size.y + 62, 173);
            const Vec3 sight = crown - camera.position;
            const Vec3 opening = camera.position + sight * (front / sight.y);
            if (std::abs(opening.x) < 112 && opening.z > 86 && opening.z < 222) {
                mark(opening, false, {});
            }
        }
    }
    if (room.clue && room.occupant && resident().clue && story().greeting(*resident().clue, flags)) {
        mark(*room.clue, false, words("object"));
    }
    if (room.time < 5.0 && room.decor.style != assets::InteriorStyle::Wagon &&
        room.decor.style != assets::InteriorStyle::Court && size.x >= 896 && size.y >= 1024) {
        mark({size.x / 2 - 103, 214, 20}, true, words("stairs"));
    }
}

void Visits::street(IVec2 viewport) {
    if (!available() || active() || viewport.x <= 0 || viewport.y <= 0) {
        return;
    }
    const Ink ink(*m_play.m_canvas, m_text, viewport, m_play.m_pointer);
    const auto& air = m_play.m_options.sky.atmosphere;
    if (m_liveWeather && air.active) {
        const Bearing wind(air.airflow);
        const auto gust = wind.from == Vec2(0) ? std::string(words("calm"))
                                               : std::format("{} {} {}", words("windShort"),
                                                             words(wind.point), percent(air.wind));
        const auto humidity = std::format("{} {}", words("humidityShort"), percent(air.humidity));
        const auto temp = degrees(air.temperature, m_russian, !m_text.supportsCyrillic());
        const auto dials = hudDials(m_play.m_options.modernGraphics);
        constexpr float kInset = 6;
        const float hudScale = ink.extent.y / 480;
        const float x = kInset * hudScale;
        const float top = (dials.centre + dials.clockRadius + kInset) * hudScale;
        const float y = top + 16;
        // Fixed columns keep the miniature instrument still as numbers change.
        ink.fill({x, top, 368, 32}, kSlate);
        ink.fill({x, top, 2, 32}, kAmber);
        ink.label(temp, x + 12, y - ink.step(16) / 2, 16, kHeading);
        ink.fitted(gust, x + 97, y - ink.step(15) / 2, 138, 15, kPaper);
        ink.fitted(humidity, x + 243, y - ink.step(15) / 2, 116, 15, kWater);
    }
    const auto& eye = m_play.m_camera;
    if (m_mark && m_mark->story < m_stories.size() &&
        m_mark->resident < m_stories[m_mark->story].residents.size()) {
        const auto& person = m_stories[m_mark->story].residents[m_mark->resident];
        const auto door = m_town.find(*m_mark);
        const auto& name = person.talk.name.in(m_russian);
        std::string destination;
        Vec2 heading(0);
        if (door && *door < m_town.doors.size()) {
            const Vec3 delta = m_town.doors[*door].centre - eye.position;
            const Vec2 right(eye.right());
            const Vec2 ahead(-right.y, right.x);
            const float distance = glm::length(Vec2(delta));
            heading = Vec2(glm::dot(right, Vec2(delta)), -glm::dot(ahead, Vec2(delta))) /
                      std::max(distance, 0.001f);
            destination = std::format("{} {}", std::lround(distance), words("distance"));
        } else {
            destination = mapName(person.map);
        }
        const auto title = std::format("{}   /   {}", name, destination);
        const float w = std::min(ink.width(title, 16) + 65, ink.extent.x * 0.52f);
        const float left = (ink.extent.x - w) / 2;
        ink.fill({left, 41, w, 38}, kSlate);
        ink.fill({left, 78, w, 1}, kEdge);
        if (glm::dot(heading, heading) > 0.5f) {
            ink.arrow({left + 21, 60}, heading, 10, kAmber);
        } else {
            ink.diamond(left + 21, 60, 6, kAmber);
        }
        ink.fitted(title, left + 43, 60 - ink.step(16) / 2, w - 54, 16, kHeading);
    } else if (m_guideTime > 0) {
        const auto key = shortcutFor(m_play.m_controls.keys().localJournal, words("middleMouse"));
        if (!key.empty()) {
            ink.prompt(62, key, words("openJournal"));
        }
    }

    // Even when the minimap has no building label, a click there opens the map.
    // Free look uses the centre ray regardless of the previous pointer position.
    const auto pointer = m_play.m_pointer;
    if (!m_play.relativeMouse() && m_play.m_book &&
        ((m_play.m_minimap && m_play.m_minimap->contains(pointer)) ||
         (m_play.m_clockDial && m_play.m_clockDial->contains(pointer)))) {
        return;
    }
    if (m_play.m_hint.empty() && m_play.m_tip.empty() && offersEntry(m_play.pointed())) {
        const Vec2 at = m_play.m_controls.freeLook() ? ink.extent * 0.5f : ink.pointer;
        ink.diamond(at.x, at.y, 7, kAmber);
        ink.diamond(at.x, at.y, 4, 0x1E2529EF);
        hint(viewport, words("visit"));
    }
}

} // namespace mm6r::app
