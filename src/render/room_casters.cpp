#include "mm6r/render/room_casters.h"

#include "mm6r/assets/furnishings.h"
#include "mm6r/render/fire_shadows.h"

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <unordered_map>

namespace mm6r::render {
namespace {

constexpr float kMost = std::numeric_limits<float>::max();
// The size of a cell, and the longest triangle that still belongs to one. The
// few larger ones, the bare walls and the floors, are seen from everywhere.
constexpr Vec3 kCell{256.0f, 256.0f, 176.0f};

struct Box {
    Vec3 low{kMost};
    Vec3 high{-kMost};

    void add(Vec3 p) {
        low = glm::min(low, p);
        high = glm::max(high, p);
    }
};

struct Triangle {
    u32 cell = 0;
    std::array<u32, 3> corners{};
};

struct Place {
    std::array<u32, 3> bits{};

    bool operator==(const Place&) const = default;
};

struct PlaceHash {
    std::size_t operator()(const Place& place) const {
        return static_cast<std::size_t>(stirred(stirred(place.bits[0], place.bits[1]), place.bits[2]));
    }
};

// The round window: its box, and the way it faces along y.
struct Rose {
    Box box;
    float way = -1.0f;

    bool hides(float y) const { return (y - box.low.y) * way < 0.5f; }
};

std::optional<Rose> roseOf(const assets::WorldMesh& mesh) {
    for (const auto& batch : mesh.batches) {
        if (batch.texture != "#room-rose" || batch.vertices.empty()) {
            continue;
        }
        Rose rose;
        for (const auto& v : batch.vertices) {
            rose.box.add({v.x, v.y, v.z});
        }
        rose.way = batch.vertices.front().ny > 0.0f ? 1.0f : -1.0f;
        return rose;
    }
    return std::nullopt;
}

// A screen over `wall`, a box across y, open within the rose.
void addIris(RoomCasters& out, const Rose& rose, const Box& wall) {
    constexpr u32 kAlong = 12; // of each edge of the wall
    constexpr u32 kAround = 4 * kAlong;
    const Vec3 middle = (rose.box.low + rose.box.high) * 0.5f;
    const float radius = (rose.box.high.z - rose.box.low.z) * 0.5f;
    // The corners of the wall, one after another round it.
    const std::array<float, 4> across{wall.low.x, wall.high.x, wall.high.x, wall.low.x};
    const std::array<float, 4> upright{wall.low.z, wall.low.z, wall.high.z, wall.high.z};
    const auto first = static_cast<u32>(out.positions.size());
    out.iris.first = static_cast<u32>(out.indices.size());
    for (u32 i = 0; i < kAround; ++i) {
        const float along = static_cast<float>(i % kAlong) / static_cast<float>(kAlong);
        const u32 from = i / kAlong, to = (from + 1) % 4;
        const Vec2 edge(glm::mix(across[from], across[to], along),
                        glm::mix(upright[from], upright[to], along));
        const float bearing = std::atan2(edge.y - middle.z, edge.x - middle.x);
        out.positions.emplace_back(edge.x, middle.y, edge.y);
        out.positions.emplace_back(middle.x + radius * std::cos(bearing), middle.y,
                                   middle.z + radius * std::sin(bearing));
        const u32 a = first + 2 * i, b = first + 2 * ((i + 1) % kAround);
        for (const u32 corner : {a, b, b + 1, a, b + 1, a + 1}) {
            out.indices.push_back(corner);
        }
    }
    out.iris.count = static_cast<u32>(out.indices.size()) - out.iris.first;
}

} // namespace

bool castsInRoom(const assets::MeshBatch& batch) {
    return !batch.water && !batch.colorKey && batch.animation.empty() && !batch.sectors.empty() &&
           batch.sectors.front().sector != 0 && batch.texture != "#room-window" &&
           batch.texture != "#room-rose" &&
           (batch.texture.starts_with("#room-") || batch.texture == assets::kFurnishingsTexture);
}

RoomCasters roomCasters(const assets::WorldMesh& mesh) {
    RoomCasters out;
    Box all;
    std::size_t total = 0;
    bool furnished = false;
    for (const auto& batch : mesh.batches) {
        if (!castsInRoom(batch)) {
            continue;
        }
        furnished |= batch.texture == assets::kFurnishingsTexture;
        total += batch.indices.size();
        for (const auto& v : batch.vertices) {
            all.add({v.x, v.y, v.z});
        }
    }
    if (!furnished || total == 0) {
        return out;
    }

    constexpr u32 kAcross = 16;
    // Cell 0 holds the large triangles. What stands behind the round window has
    // cells of its own, after all the others.
    constexpr u32 kBehind = kAcross * kAcross * kAcross + 1;
    constexpr u32 kCells = 2 * kBehind;
    const auto rose = roseOf(mesh);
    Box wall;
    std::vector<Triangle> triangles;
    triangles.reserve(total / 3);
    std::unordered_map<Place, u32, PlaceHash> known;
    known.reserve(total / 3);
    const auto bits = [](float value) { return std::bit_cast<u32>(value); };
    for (const auto& batch : mesh.batches) {
        if (!castsInRoom(batch)) {
            continue;
        }
        for (std::size_t t = 0; t + 2 < batch.indices.size(); t += 3) {
            Triangle triangle;
            Box box;
            for (std::size_t k = 0; k < 3; ++k) {
                const auto& v = batch.vertices[batch.indices[t + k]];
                const Vec3 p(v.x, v.y, v.z);
                box.add(p);
                const Place place{{bits(p.x), bits(p.y), bits(p.z)}};
                const auto [it, fresh] = known.try_emplace(place, static_cast<u32>(out.positions.size()));
                if (fresh) {
                    out.positions.push_back(p);
                }
                triangle.corners[k] = it->second;
            }
            const Vec3 size = box.high - box.low;
            if (size.x <= kCell.x && size.y <= kCell.y && size.z <= kCell.z) {
                const Vec3 at = ((box.low + box.high) * 0.5f - all.low) / kCell;
                const auto step = [](float value) {
                    return static_cast<u32>(std::clamp(value, 0.0f, static_cast<float>(kAcross - 1)));
                };
                triangle.cell = 1 + step(at.x) + kAcross * (step(at.y) + kAcross * step(at.z));
            }
            if (rose && rose->hides(box.low.y) && rose->hides(box.high.y)) {
                triangle.cell += kBehind;
                wall.add(box.low);
                wall.add(box.high);
            }
            triangles.push_back(triangle);
        }
    }

    // There are few cells and many triangles, so they are counted into place and
    // not compared: a cell starts where those before it end, and within it the
    // triangles keep their order.
    std::vector<u32> next(kCells + 1, 0);
    for (const auto& triangle : triangles) {
        next[triangle.cell + 1] += 3;
    }
    std::partial_sum(next.begin(), next.end(), next.begin());
    out.indices.resize(3 * triangles.size());
    for (const auto& triangle : triangles) {
        for (const u32 corner : triangle.corners) {
            out.indices[next[triangle.cell]++] = corner;
        }
    }
    // By now `next` of a cell is its end.
    u32 first = 0;
    for (u32 cell = 0; cell < kCells; ++cell) {
        const u32 end = next[cell];
        if (end == first) {
            continue;
        }
        Box box;
        for (u32 i = first; i < end; ++i) {
            box.add(out.positions[out.indices[i]]);
        }
        const IndexRun run{.first = first, .count = end - first};
        out.cells.push_back({.low = box.low, .high = box.high, .run = run});
        if (cell < kBehind) {
            out.room.count = end;
        }
        first = end;
    }
    if (rose && out.room.count < first) {
        addIris(out, *rose, wall);
    }
    return out;
}

std::vector<IndexRun> casterRuns(std::span<const CasterCell> cells, std::span<const u8> seen,
                                 std::size_t side) {
    constexpr u32 kGap = 3 * 256;
    std::vector<IndexRun> runs;
    for (std::size_t i = 0; i < std::min(cells.size(), seen.size()); ++i) {
        const auto& run = cells[i].run;
        if (((seen[i] >> side) & 1u) == 0 || run.count == 0) {
            continue;
        }
        if (!runs.empty() && run.first - (runs.back().first + runs.back().count) <= kGap) {
            runs.back().count = run.first + run.count - runs.back().first;
        } else {
            runs.push_back(run);
        }
    }
    return runs;
}

} // namespace mm6r::render
