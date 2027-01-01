#include "mm6r/assets/surface.h"
#include "mm6r/data/odm.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace mm6r::assets {

core::Image bedrockTile(const core::Image& source) {
    if (source.width() < 64 || source.height() < 64 ||
        !std::ranges::all_of(source.pixels(), [](auto p) { return p.a == 255; }))
        return {};

    // Keep a single modest swatch per scene. Fade between overlapping
    // strips inside the picture: each wrap crosses adjacent source texels,
    // including the corner where both directions repeat.
    core::Image reduced;
    const auto* image = &source;
    while (std::min(image->width(), image->height()) >= 1152) {
        reduced = core::downsample(*image);
        image = &reduced;
    }
    const u32 size = std::min(512u, std::min(image->width(), image->height()) * 7 / 8);
    const u32 edge = size / 8;
    const auto at = [&](u32 x, u32 y) {
        const auto p =
            image->at((image->width() - size - edge) / 2 + x, (image->height() - size - edge) / 2 + y);
        return Vec3(p.r, p.g, p.b);
    };
    const auto fade = [edge](u32 i) {
        return glm::smoothstep(0.f, static_cast<float>(edge - 1), static_cast<float>(i));
    };
    const auto row = [&](u32 x, u32 y) {
        return x < edge ? glm::mix(at(x + size, y), at(x, y), fade(x)) : at(x, y);
    };
    core::Image tile(size, size);
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const auto c = y < edge ? glm::mix(row(x, y + size), row(x, y), fade(y)) : row(x, y);
            tile.at(x, y) = {static_cast<u8>(c.r + .5f), static_cast<u8>(c.g + .5f),
                             static_cast<u8>(c.b + .5f), 255};
        }
    }
    // This light grey stone takes its tint from the soil at the site.
    // Pack its value beside the slopes and roughness for one fetch per
    // projection. Zero alpha would discard the slopes in colour mips.
    auto rock = surfaceMap(tile, false, false);
    for (std::size_t i = 0; i < tile.pixels().size(); ++i) {
        const auto c = tile.pixels()[i];
        const int value = (25 * c.r + 64 * c.g + 11 * c.b + 50) / 100;
        rock.pixels()[i].a = static_cast<u8>(std::max(1, value));
    }
    return rock;
}

void markOutcrops(WorldMesh& mesh, const std::function<bool(std::string_view)>& original) {
    // Adjacent cells have separate vertices, often in different batches.
    // Accumulate actual inclines at shared corners. The smoothed normal
    // alone misses sharp summits where opposite inclines cancel.
    struct Corner {
        float peak = 0, total = 0;
        float shallowest = 1;
        int count = 0, cliffs = 0;
        bool blocked = false;
    };
    constexpr auto side = data::kOdmCells;
    constexpr float cell = data::kOdmCellSize;
    std::vector<Corner> grid(side * side);
    const auto corner = [&](const WorldVertex& v) -> Corner* {
        const Vec2 p = Vec2(v.x, -v.y) / cell + static_cast<float>(side / 2);
        if (!(p.x >= 0 && p.x < side && p.y >= 0 && p.y < side) || glm::floor(p) != p)
            return nullptr;
        return &grid[static_cast<std::size_t>(p.y) * side + static_cast<std::size_t>(p.x)];
    };
    for (const auto& b : mesh.batches) {
        if (!b.terrain)
            continue;
        if (b.colorKey || b.water || !b.animation.empty() || !original(b.texture)) {
            for (const auto& v : b.vertices)
                if (auto* c = corner(v))
                    c->blocked = true;
            continue;
        }
        for (std::size_t i = 0; i + 2 < b.indices.size(); i += 3) {
            const auto& a = b.vertices[b.indices[i]];
            const auto& d = b.vertices[b.indices[i + 1]];
            const auto& e = b.vertices[b.indices[i + 2]];
            const auto n =
                glm::cross(Vec3(d.x - a.x, d.y - a.y, d.z - a.z), Vec3(e.x - a.x, e.y - a.y, e.z - a.z));
            if (n.z == 0)
                continue;
            const float slope = std::hypot(n.x, n.y) / std::abs(n.z);
            const float bare = glm::smoothstep(.44f, 1.15f, slope);
            for (auto* c : {corner(a), corner(d), corner(e)}) {
                if (c) {
                    // Share the soil line with level neighbours. Selecting
                    // the material independently per triangle leaves a
                    // hard diagonal across cells on the lip of a bank.
                    c->shallowest = std::min(c->shallowest, slope);
                    if (slope * slope >= 3.f)
                        ++c->cliffs;
                    c->peak = std::max(c->peak, bare);
                    c->total += bare;
                    ++c->count;
                }
            }
        }
    }
    for (auto& b : mesh.batches) {
        if (!b.terrain)
            continue;
        for (auto& v : b.vertices) {
            const auto* c = corner(v);
            if (!c || c->blocked || !c->count || c->peak == 0)
                continue;
            // A two-step lip can belong to a narrow gully when at least
            // two walls meet it at 60 degrees or steeper. Keep level and
            // single-step ground clear even there.
            constexpr float lip = 2.f * data::kOdmHeightScale / cell;
            if (c->shallowest < lip || (c->shallowest == lip && c->cliffs < 2))
                continue;
            v.sector = -(.48f * c->peak + .52f * c->total / static_cast<float>(c->count));
        }
    }
}

} // namespace mm6r::assets
