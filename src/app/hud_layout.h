#pragma once

#include "mm6r/ui/layout.h"

#include <vector>

namespace mm6r::app {

// In units of the party's 480-row layout. Measure both centres from the
// nearest corner. The weather strip follows the bottom of the clock.
struct HudDials {
    float centre, clockRadius, mapRadius;
};

[[nodiscard]] constexpr HudDials hudDials(bool modern) {
    return modern ? HudDials{70, 48, 52} : HudDials{62, 56, 56};
}

// Adjust the actual placements: the mouse, the glimmers and the painter all
// use the same rectangles. The party's central frame never moves.
inline void placeModernHud(std::vector<ui::Placed>& party, Vec2 screen, float scale) {
    constexpr auto dials = hudDials(true);
    const float food = 22 * scale;
    const float gold = screen.x - 51 * scale;
    for (auto& p : party) {
        const auto& node = *p.node;
        if (node.id == "hud.rest" || node.id == "hud.options") {
            // Leave the far corner of each button outside the clickable disc.
            const bool rest = node.id == "hud.rest";
            p.size = Vec2(rest ? 30 : 28, 30) * scale;
            p.position = Vec2(rest ? 3 * scale : screen.x - p.size.x - 3 * scale, 3 * scale);
        } else if (node.id == "hud.buff.wizardEye") {
            p.position.x = screen.x - dials.centre * scale - p.size.x / 2;
        } else if (node.id == "hud.food" || node.id == "hud.gold") {
            const float middle = node.id == "hud.food" ? food : gold;
            p.position = Vec2(middle - p.size.x / 2, screen.y - 64 * scale);
        } else if (node.id == "hud.apple" || node.visibleIf.starts_with("{hud.pile.")) {
            const bool apple = node.id == "hud.apple";
            const float middle = apple ? food : gold;
            // Keep the three pile sizes distinct, centred under the number.
            p.size *= apple ? 36.f / 38 : .75f;
            p.position = Vec2(middle, screen.y - 26 * scale) - p.size * .5f;
        }
    }
}

} // namespace mm6r::app
