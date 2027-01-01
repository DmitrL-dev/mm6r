#include "mm6r/render/room_contact.h"

#include "mm6r/assets/furnishings.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

namespace mm6r::render {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kMost = std::numeric_limits<float>::max();
constexpr float kStep = 14.0f;  // between two points of the grid, about
constexpr float kReach = 72.0f; // how far beside a thing its shade is followed
constexpr float kHigh = 110.0f; // above the floor nothing is near enough
constexpr float kLift = 1.0f;   // clear of the floor and the runner on it

using Triangle = std::array<Vec3, 3>;

Triangle triangleAt(const assets::MeshBatch& batch, std::size_t first) {
    Triangle out;
    for (std::size_t k = 0; k < 3; ++k) {
        const auto& v = batch.vertices[batch.indices[first + k]];
        out[k] = {v.x, v.y, v.z};
    }
    return out;
}

// One storey: its floor and the grid over it.
struct Storey {
    float level = 0.0f;
    std::vector<Triangle> floor;
    Vec2 low{kMost};
    Vec2 high{-kMost};
    Vec2 step{0.0f};
    int columns = 0;
    int rows = 0;
    // For each of the (columns + 1) by (rows + 1) points, what faces it hides,
    // and what the backs of the things close by do. Seen from outside a thing
    // the two agree; within a pier or a barrel, which have no underside, there
    // are only backs.
    std::vector<float> hidden;
    std::vector<float> within;

    std::size_t index(int column, int row) const {
        return (static_cast<std::size_t>(row) * static_cast<std::size_t>(columns + 1)) +
               static_cast<std::size_t>(column);
    }
    Vec2 at(int column, int row) const {
        return low + step * Vec2(static_cast<float>(column), static_cast<float>(row));
    }

    void lay() {
        const Vec2 size = high - low;
        columns = std::max(1, static_cast<int>(std::ceil(size.x / kStep)));
        rows = std::max(1, static_cast<int>(std::ceil(size.y / kStep)));
        step = size / Vec2(static_cast<float>(columns), static_cast<float>(rows));
        hidden.assign(index(columns, rows) + 1, 0.0f);
        within.assign(hidden.size(), 0.0f);
    }

    // A stairwell has no floor.
    bool covers(Vec2 p) const {
        constexpr float kSlack = 0.5f;
        return std::ranges::any_of(floor, [&](const Triangle& t) {
            for (std::size_t k = 0; k < 3; ++k) {
                const Vec2 from(t[k]), edge = Vec2(t[(k + 1) % 3]) - from, to = p - from;
                if (edge.x * to.y - edge.y * to.x < -kSlack * glm::length(edge)) {
                    return false;
                }
            }
            return true;
        });
    }

    void shade(const Triangle& t) {
        const Vec3 normal = glm::cross(t[1] - t[0], t[2] - t[0]);
        const Vec3 least = glm::min(glm::min(t[0], t[1]), t[2]), most = glm::max(glm::max(t[0], t[1]), t[2]);
        const float height = least.z - level, top = most.z - level;
        const bool flat = top < 2.0f; // a rug and its fringe, or boot prints
        if (height < -0.01f || height > kHigh || (flat && normal.z > 0.0f)) {
            return;
        }
        // A cork or a buckle hides nothing that the thing it sits on does not.
        const float smallest = flat ? 30.0f : 0.003f * std::max(top * top, 16.0f);
        if (glm::length(normal) < smallest) {
            return;
        }
        const auto column = [&](float x, bool up) {
            const float place = (x - low.x) / step.x;
            return std::clamp(static_cast<int>(up ? std::floor(place) : std::ceil(place)), 0, columns);
        };
        const auto row = [&](float y, bool up) {
            const float place = (y - low.y) / step.y;
            return std::clamp(static_cast<int>(up ? std::floor(place) : std::ceil(place)), 0, rows);
        };
        for (int j = row(least.y - kReach, false); j <= row(most.y + kReach, true); ++j) {
            for (int i = column(least.x - kReach, false); i <= column(most.x + kReach, true); ++i) {
                const Vec2 p = at(i, j);
                const Vec2 beside = p - glm::clamp(p, Vec2(least), Vec2(most));
                const float fade = 1.0f - glm::smoothstep(0.45f * kReach, kReach, glm::length(beside));
                // A little under the boards, for what rests flat on them hides them too.
                const Vec3 eye(p, level - 0.5f);
                const Vec3 a = t[0] - eye, b = t[1] - eye, c = t[2] - eye;
                if (glm::dot(normal, a) >= 0.0f) {
                    if (fade >= 1.0f) {
                        within[index(i, j)] += hiddenShare(a, c, b);
                    }
                } else if (fade > 0.0f) {
                    hidden[index(i, j)] += fade * hiddenShare(a, b, c);
                }
            }
        }
    }

    void put(assets::GroundContact& out) const {
        // Things overlap, and what one hides another cannot hide again.
        std::vector<float> share;
        share.reserve(hidden.size());
        for (std::size_t i = 0; i < hidden.size(); ++i) {
            share.push_back(1.0f - std::exp(-1.3f * std::max(hidden[i], within[i])));
        }
        std::vector<bool> floored(hidden.size());
        for (int j = 0; j <= rows; ++j) {
            for (int i = 0; i <= columns; ++i) {
                floored[index(i, j)] = covers(at(i, j));
            }
        }
        constexpr u32 kNone = std::numeric_limits<u32>::max();
        std::vector<u32> placed(hidden.size(), kNone);
        const auto corner = [&](int i, int j) {
            const auto place = index(i, j);
            if (placed[place] == kNone) {
                placed[place] = static_cast<u32>(out.vertices.size());
                const Vec2 p = at(i, j);
                out.vertices.push_back({p.x, p.y, level + kLift, kRoomContact, share[place]});
            }
            return placed[place];
        };
        constexpr float kFaintest = 0.02f;
        for (int j = 0; j < rows; ++j) {
            for (int i = 0; i < columns; ++i) {
                const auto first = index(i, j), next = index(i, j + 1);
                const std::array<std::size_t, 4> cell{first, first + 1, next, next + 1};
                const bool whole = std::ranges::all_of(cell, [&](std::size_t c) { return floored[c]; });
                const auto deepest = std::ranges::max(cell, {}, [&](std::size_t c) { return share[c]; });
                if (!whole || share[deepest] < kFaintest) {
                    continue;
                }
                const u32 a = corner(i, j), c = corner(i + 1, j + 1);
                const u32 b = corner(i + 1, j), d = corner(i, j + 1);
                out.indices.insert(out.indices.end(), {a, b, c, a, c, d});
            }
        }
    }
};

} // namespace

float hiddenShare(Vec3 a, Vec3 b, Vec3 c) {
    const Vec3 middle = (a + b + c) / 3.0f;
    const float away2 = glm::dot(middle, middle);
    const auto apart2 = [](Vec3 p, Vec3 q) { return glm::dot(p - q, p - q); };
    if (std::max({apart2(a, b), apart2(b, c), apart2(c, a)}) < 0.1f * away2) {
        // From far off it is as good as a point with an area.
        const float turned = std::max(0.0f, -0.5f * glm::dot(glm::cross(b - a, c - a), middle));
        return turned * std::max(0.0f, middle.z) / (kPi * away2 * away2);
    }
    // Lambert's sum over the edges, each the angle it spans by how far the
    // plane through it and the point leans.
    float sum = 0.0f;
    const std::array<Vec3, 3> corners{a, b, c};
    for (std::size_t k = 0; k < 3; ++k) {
        const Vec3 from = corners[k], to = corners[(k + 1) % 3];
        const Vec3 across = glm::cross(from, to);
        const float size = glm::length(across);
        if (size > 1.0e-4f) {
            sum -= std::atan2(size, glm::dot(from, to)) * across.z / size;
        }
    }
    return std::clamp(sum / (2.0f * kPi), 0.0f, 1.0f);
}

assets::GroundContact roomContact(const assets::WorldMesh& mesh) {
    std::vector<Storey> storeys;
    bool furnished = false;
    for (const auto& batch : mesh.batches) {
        furnished |= batch.texture == assets::kFurnishingsTexture && !batch.sectors.empty() &&
                     batch.sectors.front().sector != 0;
        if (batch.texture != "#room-floor" && batch.texture != "#room-flags" &&
            batch.texture != "#room-court") {
            continue;
        }
        for (std::size_t i = 0; i + 2 < batch.indices.size(); i += 3) {
            if (batch.vertices[batch.indices[i]].nz < 0.99f) {
                continue;
            }
            auto triangle = triangleAt(batch, i);
            if (glm::cross(triangle[1] - triangle[0], triangle[2] - triangle[0]).z < 0.0f) {
                std::swap(triangle[1], triangle[2]);
            }
            const float level = triangle[0].z;
            const auto same = [&](const Storey& s) { return std::abs(s.level - level) < 1.0f; };
            auto storey = std::ranges::find_if(storeys, same);
            if (storey == storeys.end()) {
                storey = storeys.insert(storeys.end(), Storey{});
                storey->level = level;
            }
            storey->floor.push_back(triangle);
            for (const Vec3& p : triangle) {
                storey->low = glm::min(storey->low, Vec2(p));
                storey->high = glm::max(storey->high, Vec2(p));
            }
        }
    }
    assets::GroundContact out;
    if (!furnished) {
        return out;
    }
    for (auto& storey : storeys) {
        storey.lay();
        for (const auto& batch : mesh.batches) {
            if (batch.texture != assets::kFurnishingsTexture) {
                continue;
            }
            for (std::size_t i = 0; i + 2 < batch.indices.size(); i += 3) {
                storey.shade(triangleAt(batch, i));
            }
        }
        storey.put(out);
    }
    return out;
}

} // namespace mm6r::render
