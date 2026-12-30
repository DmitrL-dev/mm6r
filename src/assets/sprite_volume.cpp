#include "mm6r/assets/sprite_volume.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace mm6r::assets {
namespace {

// Orthographic screen right in the local frame for the five views, seen
// clockwise from +x (spriteView). Views 5..7 mirror 3..1.
constexpr float kDiagonal = 0.70710678f;
constexpr std::array<Vec2, 5> kRight{Vec2(0, 1), Vec2(kDiagonal, kDiagonal), Vec2(1, 0),
                                     Vec2(kDiagonal, -kDiagonal), Vec2(0, -1)};

struct Projection {
    float width = 0;
    float height = 0;
    float offset = 0;
    std::vector<u8> mask;
    int columns = 0;

    bool covers(float u, int row) const {
        const int x = static_cast<int>(std::floor((u / width + 0.5f) * static_cast<float>(columns)));
        return x >= 0 && x < columns && mask[static_cast<std::size_t>(row * columns + x)] != 0;
    }
};

// Reduce a silhouette conservatively so that thin legs and weapons survive
// the sampling grid. Each view is anchored at its bottom centre.
Projection project(const core::Image& image, int rows, float step) {
    Projection p;
    if (image.empty()) {
        return p;
    }
    p.height = static_cast<float>(image.height());
    p.width = static_cast<float>(image.width());
    p.columns = std::clamp(static_cast<int>(std::round(p.width / step)), 2, 64);
    p.mask.resize(static_cast<std::size_t>(p.columns * rows));
    for (u32 y = 0; y < image.height(); ++y) {
        const auto row = (image.height() - 1 - y) * static_cast<u32>(rows) / image.height();
        for (u32 x = 0; x < image.width(); ++x) {
            if (image.at(x, y).a >= 128) {
                const auto col = x * static_cast<u32>(p.columns) / image.width();
                p.mask[row * static_cast<u32>(p.columns) + col] = 1;
            }
        }
    }
    return p;
}

// Fill colour under the cutout with the closest painted pixel of its row.
// The surface supplies the silhouette, so a view projected near the edge
// must never punch a hole through a neighbouring face.
void paint(core::Image& atlas, const core::Image& view, u32 offset) {
    u32 previous = view.height();
    for (u32 y = 0; y < view.height(); ++y) {
        u32 last = view.width();
        for (u32 x = 0; x < view.width(); ++x) {
            auto colour = view.at(x, y);
            if (colour.a < 128) {
                continue;
            }
            colour.a = 255;
            const auto mid = last == view.width() ? 0 : (last + x) / 2;
            for (u32 fill = last == view.width() ? 0 : last + 1; fill < x; ++fill) {
                atlas.at(offset + fill, y) = fill < mid ? atlas.at(offset + last, y) : colour;
            }
            atlas.at(offset + x, y) = colour;
            last = x;
        }
        if (last == view.width()) {
            continue;
        }
        for (u32 x = last + 1; x < view.width(); ++x) {
            atlas.at(offset + x, y) = atlas.at(offset + last, y);
        }
        for (u32 row = previous == view.height() ? 0 : previous + 1; row < y; ++row) {
            for (u32 x = 0; x < view.width(); ++x) {
                atlas.at(offset + x, row) = atlas.at(offset + x, y);
            }
        }
        previous = y;
    }
    if (previous < view.height()) {
        for (u32 y = previous + 1; y < view.height(); ++y) {
            for (u32 x = 0; x < view.width(); ++x) {
                atlas.at(offset + x, y) = atlas.at(offset + x, previous);
            }
        }
    }
}

// A padded scalar grid. One vertex per mixed cell, shared by the quads
// around its sign-changing edges (surface nets).
struct Grid {
    int nx, ny, nz;
    Vec3 spacing;
    std::vector<u8> solid;

    Grid(int x, int y, int z, Vec3 size)
        : nx(x + 2), ny(y + 2), nz(z + 2), spacing(size / Vec3(x, y, z)),
          solid(static_cast<std::size_t>(nx * ny * nz)) {}
    int at(int x, int y, int z) const { return (z * ny + y) * nx + x; }
    Vec3 position(int x, int y, int z) const {
        return (Vec3(x, y, z) - Vec3((nx - 1) * 0.5f, (ny - 1) * 0.5f, 0.5f)) * spacing;
    }
};

struct Node {
    Vec3 p{0};
    Vec3 normal{0};
    std::array<u32, 8> projected{}; // one-based indices at projection seams
};

struct Surface {
    std::vector<Node> nodes;
    std::vector<std::array<u32, 4>> faces;
};

// Smooth the shared surface before splitting vertices along the atlas seams.
// Keep each vertex close to its original cell so thin features stay intact.
void relax(Surface& surface) {
    struct Neighbours {
        Vec3 sum{0};
        int count = 0;
    };
    std::vector<Neighbours> adjacent(surface.nodes.size());
    for (int iteration = 0; iteration < 2; ++iteration) {
        std::ranges::fill(adjacent, Neighbours{});
        for (const auto& face : surface.faces) {
            for (int i = 0; i < 4; ++i) {
                auto& a = adjacent[face[i]];
                a.sum += surface.nodes[face[(i + 1) % 4]].p + surface.nodes[face[(i + 3) % 4]].p;
                a.count += 2;
            }
        }
        for (std::size_t i = 0; i < surface.nodes.size(); ++i) {
            const auto& a = adjacent[i];
            auto& p = surface.nodes[i].p;
            if (a.count && p.z > 0.001f) {
                p += (a.sum / static_cast<float>(a.count) - p) * 0.42f;
            }
        }
    }
}

Surface extract(const Grid& grid, bool actor) {
    Surface result;
    const std::array<int, 3> stride{1, grid.nx, grid.nx * grid.ny};
    std::vector<u32> cells(grid.solid.size());
    const auto& inside = grid.solid;
    for (int z = 0; z + 1 < grid.nz; ++z) {
        for (int y = 0; y + 1 < grid.ny; ++y) {
            for (int x = 0; x + 1 < grid.nx; ++x) {
                const int start = grid.at(x, y, z);
                Vec3 sum(0);
                int crossings = 0;
                // The twelve edges: four parallel to each axis.
                for (int a = 0; a < 3; ++a) {
                    const int b = (a + 1) % 3, c = (a + 2) % 3;
                    for (int j = 0; j < 4; ++j) {
                        const int edge = start + (j % 2) * stride[b] + (j / 2) * stride[c];
                        if (inside[edge] != inside[edge + stride[a]]) {
                            sum[a] += 0.5f;
                            sum[b] += static_cast<float>(j % 2);
                            sum[c] += static_cast<float>(j / 2);
                            ++crossings;
                        }
                    }
                }
                if (!crossings) {
                    continue;
                }
                cells[start] = static_cast<u32>(result.nodes.size());
                result.nodes.push_back(
                    {.p = grid.position(x, y, z) + grid.spacing * sum / static_cast<float>(crossings)});
                for (int a = 0; a < 3; ++a) {
                    if (inside[start] == inside[start + stride[a]]) {
                        continue;
                    }
                    // Padding means all four adjacent cells have been visited.
                    const int b = stride[(a + 1) % 3], c = stride[(a + 2) % 3];
                    std::array<u32, 4> face{cells[start], cells[start - b], cells[start - b - c],
                                            cells[start - c]};
                    if (!inside[start]) {
                        std::swap(face[1], face[3]);
                    }
                    result.faces.push_back(face);
                }
            }
        }
    }
    if (actor) {
        relax(result);
    }
    for (const auto& face : result.faces) {
        const auto& n = result.nodes;
        const Vec3 normal = glm::cross(n[face[2]].p - n[face[0]].p, n[face[3]].p - n[face[1]].p);
        for (auto id : face) {
            result.nodes[id].normal += normal;
        }
    }
    for (auto& n : result.nodes) {
        n.normal = glm::dot(n.normal, n.normal) > 1e-9f ? glm::normalize(n.normal) : Vec3(0, 0, 1);
    }
    return result;
}

using Projections = std::array<Projection, 5>;

// Pick one texture projection for a whole quad. The missing half of the
// turn uses reflected views, as in the frame table.
int direction(Vec3 normal, const Projections& views) {
    int best = 0;
    float score = -2;
    for (int d = 0; d < 8; ++d) {
        const int i = std::min(d, 8 - d);
        if (views[i].columns == 0) {
            continue;
        }
        const Vec2 towards(kRight[i].y, d > 4 ? kRight[i].x : -kRight[i].x);
        const float dot = glm::dot(towards, Vec2(normal));
        if (dot > score) {
            best = d;
            score = dot;
        }
    }
    return best;
}

ModelPart textureSurface(Surface& surface, const SpriteViews& images, Projections& views) {
    ModelPart out;
    if (surface.faces.empty()) {
        return out;
    }
    u32 w = 0, h = 0;
    for (std::size_t i = 0; i < images.size(); ++i) {
        views[i].offset = static_cast<float>(w);
        w += images[i].width();
        h = std::max(h, images[i].height());
    }
    out.picture = core::Image(w, h);
    for (std::size_t i = 0; i < images.size(); ++i) {
        paint(out.picture, images[i], static_cast<u32>(views[i].offset));
    }
    const Vec2 size(w, h);
    const bool single = std::ranges::none_of(views.begin() + 1, views.end(),
                                             [](const Projection& p) { return p.columns != 0; });
    for (const auto& face : surface.faces) {
        Vec3 normal(0);
        for (const auto id : face) {
            normal += surface.nodes[id].normal;
        }
        // A lone view has no painted side. Project the picture across the
        // depth of the rounded section there instead of stretching its
        // outermost (often black) pixel down the whole side.
        const int d = single ? (std::abs(normal.y) > std::abs(normal.x) ? 2 : 0) : direction(normal, views);
        const int i = std::min(d, 8 - d);
        const auto& view = views[single ? 0 : i];
        std::array<u32, 4> quad{};
        for (int j = 0; j < 4; ++j) {
            auto& node = surface.nodes[face[j]];
            auto& index = node.projected[d];
            if (!index) {
                auto xy = Vec2(node.p);
                if (d > 4) {
                    xy.y = -xy.y;
                }
                const float u = glm::dot(kRight[i], xy) + view.width * 0.5f;
                const float v = (1.0f - node.p.z / views[0].height) * view.height;
                const Vec2 uv(view.offset + std::clamp(u, 0.5f, view.width - 0.5f),
                              std::clamp(v, 0.5f, view.height - 0.5f));
                out.positions.push_back(node.p);
                out.normals.push_back(node.normal);
                out.uvs.push_back(uv / size);
                index = static_cast<u32>(out.positions.size());
            }
            quad[j] = index - 1;
        }
        out.indices.insert(out.indices.end(), {quad[0], quad[1], quad[2], quad[0], quad[2], quad[3]});
    }
    return out;
}

} // namespace

ModelPart spriteVolume(const SpriteViews& images) {
    const auto& front = images[0];
    if (front.empty() || std::ranges::any_of(images, [](const auto& img) {
            return img.width() > 1024 || img.height() > 1024;
        })) {
        return {};
    }
    const auto usable = [](const core::Image& image) {
        return std::ranges::any_of(image.pixels(), [](core::Rgba8 p) { return p.a >= 128; });
    };
    if (!usable(front)) {
        return {};
    }
    const float width = static_cast<float>(front.width());
    const float height = static_cast<float>(front.height());
    const bool multi = usable(images[2]);
    const float depth = multi ? static_cast<float>(images[2].width()) : width * 0.76f;
    const float step = std::max(1.0f, std::max({width, height, depth}) / (multi ? 56.0f : 40.0f));
    const auto samples = [step](float size) {
        return std::max(4, static_cast<int>(std::round(size / step)));
    };
    const int rows = samples(height);
    Projections views;
    for (std::size_t i = 0; i < images.size(); ++i) {
        if (usable(images[i])) {
            views[i] = project(images[i], rows, step);
        }
    }
    Grid grid(samples(depth), samples(width), rows, {depth, width, height});
    for (int z = 1; z + 1 < grid.nz; ++z) {
        for (int y = 1; y + 1 < grid.ny; ++y) {
            const float across = grid.position(0, y, z).y;
            if (!views[0].covers(across, z - 1)) {
                continue;
            }
            // For a single image approximate depth by a rounded section
            // through each connected run. Separate legs stay separate.
            float radius = 0;
            if (!multi) {
                int left = y, right = y;
                while (left > 1 && views[0].covers(grid.position(0, left - 1, z).y, z - 1)) {
                    --left;
                }
                while (right + 2 < grid.ny && views[0].covers(grid.position(0, right + 1, z).y, z - 1)) {
                    ++right;
                }
                radius = std::max(0.55f, std::sqrt((right - y + 0.5f) * (y - left + 0.5f)) * 0.76f);
            }
            for (int x = 1; x + 1 < grid.nx; ++x) {
                const Vec2 point(grid.position(x, y, z));
                if (multi) {
                    if (!views[2].covers(point.x, z - 1)) {
                        continue;
                    }
                    // Hand-drawn intermediate poses can differ slightly.
                    // Trim a corner only where both diagonal views miss.
                    if (views[1].columns && views[3].columns &&
                        !views[1].covers(glm::dot(kRight[1], point), z - 1) &&
                        !views[3].covers(glm::dot(kRight[3], point), z - 1)) {
                        continue;
                    }
                } else if (std::abs(point.x) > radius * grid.spacing.y &&
                           std::abs(point.x) > 0.51f * grid.spacing.x) {
                    continue;
                }
                grid.solid[grid.at(x, y, z)] = 1;
            }
        }
    }
    auto surface = extract(grid, multi);
    return textureSurface(surface, images, views);
}

} // namespace mm6r::assets
