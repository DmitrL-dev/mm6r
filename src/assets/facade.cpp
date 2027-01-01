#include "mm6r/assets/surface.h"
#include "mm6r/data/odm.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <set>
#include <utility>
#include <vector>

namespace mm6r::assets {
namespace {
constexpr float kWindowLeft = 0.095f, kWindowTop = 0.115f, kWindowWidth = 0.81f, kWindowHeight = 0.505f;
constexpr int kCorners = data::kOdmCells + 1; // of the terrain's cells, along one side

// The cool glass is crossed by dark or neutral lead strips. Compute their
// coverage before filtering so the lattice survives at distance.
float clearGlass(core::Rgba8 c) {
    const float hue = std::min((c.b - c.r) / 7.0f, (c.g - c.r) / 4.0f);
    return glm::smoothstep(0.0f, 1.0f, hue) * glm::smoothstep(24.0f, 49.0f, static_cast<float>(c.g));
}

float windowPane(float u, float v, core::Rgba8 c, core::Rgba8& material) {
    // Use the same two pointed openings for the carved glazing beads and
    // transmission. Measure the bevel across the curve in a 128 x 256 bay.
    const float x = (u - kWindowLeft) / kWindowWidth;
    const float y = (v - kWindowTop) / kWindowHeight;
    const float across = x - (x < .5f ? .275f : .725f);
    const float d = std::abs(across);
    if (d > .225f || y < 0 || y > 1)
        return 0;
    const float crown = .070f + d * (.25f + 4.6f * d);
    if (d > .192f || y < crown || y > .932f) {
        constexpr float width = 128 * kWindowWidth, height = 256 * kWindowHeight;
        const float side = std::copysign(1.f, across);
        const Vec2 inward = glm::normalize(Vec2(-side * (.25f + 9.2f * d) * height / width, 1));
        const float arch = (crown - y) * height * inward.y;
        const float jamb = (d - .192f) * width, sill = (y - .932f) * height;
        const float offset = std::max({arch, jamb, sill});
        if (offset < 3) {
            const Vec2 direction = offset == arch ? inward : offset == jamb ? Vec2(-side, 0) : Vec2(0, -1);
            // The inner face slopes down to the glass. The outer arris
            // turns back into the surround, retaining the grain underneath.
            const float weight = 1 - glm::smoothstep(2.f, 3.f, offset);
            const float bevel = .48f - .82f * glm::smoothstep(1.2f, 2.f, offset);
            const auto channel = [&](u8 grain, float axis) {
                const float slope = (grain - 128.f) * (1 - .6f * weight) + 127 * weight * bevel * axis;
                return static_cast<u8>(std::clamp(std::round(128 + slope), 0.f, 255.f));
            };
            material.r = channel(material.r, direction.x);
            material.g = channel(material.g, direction.y);
        }
        return 0;
    }
    return clearGlass(c);
}

// The three lights over the rail of a door, in units of a 128 x 256 bay:
// how far a point lies from the middle of the nearest, and how deep inside
// its opening. The depth is negative on the frame.
Vec2 overlight(float x, float y) {
    constexpr float half = 14.5f;
    const float side = std::abs(x - 64), across = std::abs(side - (side > 17.5f ? 35.f : 0.f));
    const float crown = 19 + 4 * (across / half) * (across / half);
    return {across, std::min({half - across, y - crown, 65 - y})};
}

// One channel of a tangent normal with a share of its slope taken away.
u8 flatten(u8 slope, float share) {
    return static_cast<u8>(std::lround(128 + (slope - 128.f) * (1 - share)));
}

Vec3 rgb(core::Rgba8 p) {
    return {p.r, p.g, p.b};
}

float luminance(core::Rgba8 p) {
    return glm::dot(rgb(p), Vec3(.25f, .64f, .11f)) / 255;
}

Vec3 repeat(const core::Image& base, float u, float v) {
    const float x = u * base.width() - 0.5f, y = v * base.height() - 0.5f;
    const float left = std::floor(x), top = std::floor(y);
    const auto x0 = static_cast<u32>(left + base.width()) % base.width();
    const auto y0 = static_cast<u32>(top + base.height()) % base.height();
    const auto x1 = (x0 + 1) % base.width(), y1 = (y0 + 1) % base.height();
    return glm::mix(glm::mix(rgb(base.at(x0, y0)), rgb(base.at(x1, y0)), x - left),
                    glm::mix(rgb(base.at(x0, y1)), rgb(base.at(x1, y1)), x - left), y - top);
}

// A point of one of the four swatches of an atlas. Inset by two texels to
// keep bilinear taps in the same quadrant.
Vec3 sample(const core::Image& image, int col, int row, float u, float v) {
    const float marginX = 2.0f / image.width(), marginY = 2.0f / image.height();
    return repeat(image, col * 0.5f + marginX + std::clamp(u, 0.0f, 1.0f) * (0.5f - 2 * marginX),
                  row * 0.5f + marginY + std::clamp(v, 0.0f, 1.0f) * (0.5f - 2 * marginY));
}

// The finishes with lime render between the timbers.
bool limed(StreetFinish finish) {
    using enum StreetFinish;
    return finish == Plaster || finish == Timber || finish == Window;
}

// A swatch's own tone. Every fourth texel each way is plenty.
Vec3 quadrantMean(const core::Image& atlas, u32 col, u32 row) {
    const u32 width = atlas.width() / 2, height = atlas.height() / 2;
    Vec3 sum(0);
    float count = 0;
    for (u32 y = 2; y < height; y += 4) {
        for (u32 x = 2; x < width; x += 4) {
            sum += rgb(atlas.at(col * width + x, row * height + y));
            ++count;
        }
    }
    return sum / count;
}

// Join the two edges of a repeating swatch before computing wrapped
// derivatives. A hard cut here would light up like a ridge at every repeat.
void joinEdges(core::Image& image, bool vertical) {
    const auto size = vertical ? image.height() : image.width();
    const auto length = vertical ? image.width() : image.height();
    const auto feather = std::clamp(size / 32, 1u, 10u);
    for (u32 i = 0; i < length; ++i) {
        for (u32 j = 0; j < feather; ++j) {
            auto& a = vertical ? image.at(i, j) : image.at(j, i);
            auto& b = vertical ? image.at(i, size - j - 1) : image.at(size - j - 1, i);
            const float t = 1.0f - static_cast<float>(j) / feather;
            const Vec3 mean = (rgb(a) + rgb(b)) * 0.5f;
            for (auto* p : {&a, &b}) {
                const auto c = glm::mix(rgb(*p), mean, t * t);
                *p = {static_cast<u8>(c.r), static_cast<u8>(c.g), static_cast<u8>(c.b), 255};
            }
        }
    }
}

// The broad tones of a tile without its joints and scratches. Opposite edges
// which differ little are brought together, so that no line marks the repeat.
// Where a road runs out through only one of them they stay apart.
core::Image broadTone(const core::Image& base) {
    std::vector<Vec3> tone(base.pixels().size()), next(tone.size());
    std::ranges::transform(base.pixels(), tone.begin(), rgb);
    // `length` texels a line, each `step` from the last, and `lines` of them.
    const auto blur = [&](u32 length, u32 step, u32 lines, u32 stride) {
        const u32 reach = std::max(1u, length / 16);
        for (u32 line = 0; line < lines; ++line) {
            for (u32 i = 0; i < length; ++i) {
                const u32 first = i > reach ? i - reach : 0, last = std::min(length - 1, i + reach);
                Vec3 sum(0);
                for (u32 j = first; j <= last; ++j)
                    sum += tone[line * stride + j * step];
                next[line * stride + i * step] = sum / static_cast<float>(last - first + 1);
            }
        }
        std::swap(tone, next);
    };
    const auto join = [&](u32 length, u32 step, u32 lines, u32 stride) {
        const u32 band = length / 5;
        for (u32 line = 0; line < lines; ++line) {
            const u32 first = line * stride, last = first + (length - 1) * step;
            const Vec3 gap = tone[last] - tone[first];
            const float apart = std::max({std::abs(gap.r), std::abs(gap.g), std::abs(gap.b)});
            const Vec3 half = gap * (.5f * (1 - glm::smoothstep(20.f, 48.f, apart)));
            for (u32 i = 0; i < band; ++i) {
                const float share = glm::smoothstep(0.f, 1.f, 1 - static_cast<float>(i) / band);
                tone[first + i * step] += half * share;
                tone[last - i * step] -= half * share;
            }
        }
    };
    const auto width = base.width(), height = base.height();
    blur(width, 1, height, width);
    blur(height, width, width, 1);
    join(width, 1, height, width);
    join(height, width, width, 1);
    core::Image out(width, height);
    std::ranges::transform(tone, out.pixels().begin(), [](Vec3 c) {
        c = glm::clamp(glm::round(c), Vec3(0), Vec3(255));
        return core::Rgba8{static_cast<u8>(c.r), static_cast<u8>(c.g), static_cast<u8>(c.b), 255};
    });
    return out;
}
} // namespace

u32 partitionRoof(const WorldMesh& mesh, const MeshBatch& batch, std::vector<u32>& indices, u32* footings) {
    if (footings)
        *footings = 0;
    if (!mesh.faces.empty() || batch.terrain || batch.water || batch.colorKey || !batch.animation.empty() ||
        batch.sectors.size() != 1 || batch.sectors.front().sector != 0 ||
        batch.sectors.front().firstIndex != 0 || batch.sectors.front().indexCount != batch.indices.size() ||
        batch.indices.size() % 3 != 0)
        return 0;

    // A single material can cover a roof, shallow soffits and the flared
    // base supporting a whole tower. Keep the latter in stone. All corners
    // of an outdoor model face carry the same plane normal.
    enum Part { Timber, Stone, Pitch };
    std::vector<Part> parts;
    parts.reserve(batch.indices.size() / 3);
    std::array<u32, 3> count{};
    for (std::size_t i = 0; i < batch.indices.size(); i += 3) {
        const auto a = batch.indices[i], b = batch.indices[i + 1], c = batch.indices[i + 2];
        const auto& v = batch.vertices;
        if (std::max({a, b, c}) >= v.size())
            return 0;
        const float nz = v[a].nz;
        Part part = Timber;
        if (nz > 0.22f && nz < 0.96f) {
            part = Pitch;
        } else if (footings && nz < -0.15f && nz > -0.8f) {
            const auto [low, high] = std::minmax({v[a].z, v[b].z, v[c].z});
            if (high - low >= 128)
                part = Stone;
        }
        parts.push_back(part);
        count[part] += 3;
    }
    if (count[Pitch] || count[Stone]) {
        indices.resize(batch.indices.size());
        std::array<u32, 3> next{0, count[Timber], count[Timber] + count[Stone]};
        auto source = batch.indices.begin();
        for (const auto part : parts) {
            std::copy_n(source, 3, indices.begin() + next[part]);
            next[part] += 3;
            source += 3;
        }
        if (footings)
            *footings = count[Stone];
    }
    return count[Pitch];
}

bool PavedGround::contains(Vec2 at) const {
    constexpr float d = data::kOdmCellSize;
    return cells.contains({std::floor(at.x / d) * d, std::ceil(at.y / d) * d});
}

void markPavingEdges(std::span<WorldVertex> upload, std::span<const u32> paved, PavedGround* ground) {
    if (paved.size() % 6 || std::ranges::any_of(paved, [&](u32 i) { return i >= upload.size(); }))
        return;
    // Each terrain quad owns four corners, with its first at the northwest.
    std::set<std::pair<float, float>> cells;
    for (std::size_t i = 0; i < paved.size(); i += 6) {
        const auto& p = upload[paved[i]];
        cells.emplace(p.x, p.y);
    }
    constexpr float d = data::kOdmCellSize;
    constexpr std::array<Vec2, 8> offsets{
        {{-d, 0}, {0, d}, {d, 0}, {0, -d}, {-d, d}, {d, d}, {d, -d}, {-d, -d}}};
    for (std::size_t i = 0; i < paved.size(); i += 6) {
        const auto& p = upload[paved[i]];
        unsigned mask = 0;
        for (unsigned j = 0; j < offsets.size(); ++j) {
            if (!cells.contains({p.x + offsets[j].x, p.y + offsets[j].y}))
                mask |= 1u << j;
        }
        // Outdoor terrain has no sector darkness. Negative values mark
        // exposed edges in the GPU copy only (ground.sh).
        for (std::size_t j = i; j < i + 6; ++j)
            upload[paved[j]].darkness = -static_cast<float>(mask);
    }
    if (ground)
        ground->cells.merge(cells);
}

GroundLevel::GroundLevel(const WorldMesh& mesh) {
    if (!mesh.faces.empty())
        return;
    constexpr float cell = data::kOdmCellSize;
    for (const auto& batch : mesh.batches) {
        if (!batch.terrain)
            continue;
        if (m_heights.empty())
            m_heights.assign(kCorners * kCorners, std::numeric_limits<float>::quiet_NaN());
        for (const auto& v : batch.vertices) {
            const long col = kCorners / 2 + std::lround(v.x / cell);
            const long row = kCorners / 2 - std::lround(v.y / cell);
            if (col >= 0 && row >= 0 && col < kCorners && row < kCorners)
                m_heights[static_cast<std::size_t>(row * kCorners + col)] = v.z;
        }
    }
}

std::optional<float> GroundLevel::at(Vec2 point) const {
    constexpr float cell = data::kOdmCellSize, middle = kCorners / 2, last = kCorners - 1;
    const float x = middle + point.x / cell, y = middle - point.y / cell;
    if (m_heights.empty() || !(x >= 0 && y >= 0 && x < last && y < last))
        return {};
    const int col = static_cast<int>(x), row = static_cast<int>(y);
    const float u = x - static_cast<float>(col), v = y - static_cast<float>(row);
    // Cut each cell along the same diagonal as the terrain.
    const auto* corner = m_heights.data() + row * kCorners + col;
    const float height = corner[0] * (1 - std::max(u, v)) + corner[kCorners + 1] * std::min(u, v) +
                         corner[u >= v ? 1 : kCorners] * std::abs(u - v);
    return std::isfinite(height) ? std::optional(height) : std::nullopt;
}

std::size_t GroundLevel::mark(std::span<WorldVertex> upload, std::span<const u32> indices) const {
    if (m_heights.empty() || indices.size() % 3 != 0 ||
        std::ranges::any_of(indices, [&](u32 i) { return i >= upload.size(); }))
        return 0;
    // The triangles of a polygon share corners with each other and with no
    // other polygon. Judge each polygon as a whole: one corner without a
    // mark would stretch the interpolation across the wall.
    std::vector<u32> parent(upload.size());
    std::iota(parent.begin(), parent.end(), 0u);
    const auto polygon = [&](u32 i) {
        while (parent[i] != i) {
            parent[i] = parent[parent[i]];
            i = parent[i];
        }
        return i;
    };
    for (std::size_t i = 0; i < indices.size(); i += 3)
        for (std::size_t j = 1; j < 3; ++j)
            parent[polygon(indices[i + j])] = polygon(indices[i]);

    const auto clearance = [&](Vec3 p) {
        const auto soil = at(Vec2(p));
        return soil ? p.z - *soil : std::numeric_limits<float>::quiet_NaN();
    };
    const auto place = [&](u32 i) { return Vec3(upload[i].x, upload[i].y, upload[i].z); };
    std::vector<float> above(upload.size());
    std::vector<bool> uneven(upload.size());
    for (u32 i = 0; i < upload.size(); ++i) {
        above[i] = clearance(place(i));
        if (!std::isfinite(above[i]))
            uneven[polygon(i)] = true;
    }
    // Between its corners the shader sees a straight line. Compare it with
    // the real soil wherever the two come close to the surface.
    constexpr float kNearSoil = 96, kTolerance = 20;
    for (std::size_t i = 0; i < indices.size(); ++i) {
        const u32 a = indices[i], b = indices[i / 3 * 3 + (i + 1) % 3];
        const auto face = polygon(a);
        if (uneven[face])
            continue;
        for (const float t : {.25f, .5f, .75f}) {
            const float line = glm::mix(above[a], above[b], t);
            const float real = clearance(glm::mix(place(a), place(b), t));
            if (!(std::min(line, real) > kNearSoil || std::abs(line - real) < kTolerance))
                uneven[face] = true;
        }
    }
    std::size_t count = 0;
    for (u32 i = 0; i < upload.size(); ++i) {
        if (uneven[polygon(i)])
            continue;
        upload[i].darkness = -(kClearanceMark + std::max(above[i], -.5f * kClearanceMark));
        ++count;
    }
    return count;
}

GroundContact groundContact(const WorldMesh& mesh, const GroundLevel& soil) {
    GroundContact out;
    if (!mesh.faces.empty() || soil.empty())
        return out;
    PavedGround lake; // the cells with water, where no soil can darken
    for (const auto& batch : mesh.batches) {
        if (!batch.terrain || !batch.water)
            continue;
        for (std::size_t i = 0; i < batch.indices.size(); i += 6)
            lake.cells.emplace(batch.vertices[batch.indices[i]].x, batch.vertices[batch.indices[i]].y);
    }

    // The foot of a wall, from left to right as seen from outside.
    struct Strip {
        Vec3 left, right;
        Vec2 outward;
        float reach, depth;
    };
    std::vector<Strip> strips;
    const auto hang = [&](Vec3 p) { return p.z - soil.at(Vec2(p)).value_or(-1e6f); };
    const auto follow = [&](std::span<const Vec3> corners, Vec2 outward) {
        float top = corners.front().z, middle = 0;
        for (const auto& p : corners) {
            top = std::max(top, p.z);
            middle += p.z / static_cast<float>(corners.size());
        }
        for (std::size_t i = 0; i < corners.size(); ++i) {
            Vec3 a = corners[i], b = corners[(i + 1) % corners.size()];
            const Vec2 run(b - a);
            const float length = glm::length(run);
            if (length < 8 || std::abs(b.z - a.z) > .5f * length || a.z + b.z > 2 * middle)
                continue;
            if (glm::dot(run, Vec2(-outward.y, outward.x)) < 0)
                std::swap(a, b);
            const Vec3 centre = (a + b) * .5f;
            const float height = top - centre.z + hang(centre);
            if (std::min({hang(a), hang(centre), hang(b)}) > 20 || height < 12)
                continue;
            const float reach = std::clamp(.5f * height, 16.f, 60.f);
            const Vec2 away = outward * reach;
            if (!soil.at(Vec2(a) + away) || !soil.at(Vec2(b) + away) || hang(a) > 1e5f || hang(b) > 1e5f ||
                lake.contains(Vec2(centre)) || lake.contains(Vec2(centre) + away))
                continue;
            strips.push_back({a, b, outward, reach, std::clamp(height / 160, .35f, 1.f)});
        }
    };
    // The way to a door that stands on the ground. Two leaves side by side
    // share one, and so do a door and the panel added in front of it.
    struct Approach {
        Vec2 middle, outward;
        float half;
    };
    std::vector<Approach> approaches;
    const auto enter = [&](std::span<const Vec3> corners, Vec2 outward) {
        const Vec2 right(-outward.y, outward.x), origin(corners.front());
        float low = corners.front().z, high = low, least = 0, most = 0;
        for (const auto& p : corners) {
            const float along = glm::dot(Vec2(p) - origin, right);
            low = std::min(low, p.z);
            high = std::max(high, p.z);
            least = std::min(least, along);
            most = std::max(most, along);
        }
        const float half = .5f * (most - least);
        const Vec2 middle = origin + right * (.5f * (least + most));
        const float step = hang(Vec3(middle, low));
        if (high - low < 168 || half < 32 || half > 160 || step > 20 || step < -60)
            return;
        for (auto& other : approaches) {
            const Vec2 gap = middle - other.middle;
            const float beside = glm::dot(gap, right);
            if (glm::dot(outward, other.outward) < .999f || std::abs(glm::dot(gap, outward)) > 8 ||
                std::abs(beside) > half + other.half + 8)
                continue;
            const float from = std::min(-other.half, beside - half), to = std::max(other.half, beside + half);
            other.middle += right * (.5f * (from + to));
            other.half = .5f * (to - from);
            return;
        }
        approaches.push_back({middle, outward, half});
    };
    std::vector<Vec3> corners;
    for (const auto& batch : mesh.batches) {
        const bool panels = batch.texture == "#room-door";
        if (batch.terrain || batch.water || batch.colorKey || !batch.animation.empty() ||
            (batch.texture.starts_with('#') && !panels))
            continue;
        std::size_t first = 0;
        for (std::size_t j = 1; j < batch.lines.size(); j += 2) {
            if (batch.lines[j] != batch.lines[first])
                continue;
            const auto& face = batch.vertices[batch.lines[first]];
            const Vec2 outward(face.nx, face.ny);
            if (std::abs(face.nz) < .05f && glm::length(outward) > .9f && j - first >= 5) {
                corners.clear();
                for (std::size_t i = first; i < j; i += 2) {
                    const auto& v = batch.vertices[batch.lines[i]];
                    corners.emplace_back(v.x, v.y, v.z);
                }
                const Vec2 facing = glm::normalize(outward);
                if (panels || std::ranges::binary_search(batch.clickableFaces, batch.lines[first]))
                    enter(corners, facing);
                if (!panels)
                    follow(corners, facing);
            }
            first = j + 1;
        }
    }

    const auto put = [&](Vec2 at, float away, float depth, float otherwise) {
        // Just clear of the soil, and not so high as to show a gap.
        const float z = soil.at(at).value_or(otherwise) + .8f;
        out.vertices.push_back({at.x, at.y, z, away, depth});
    };
    // The band turns about a corner from one wall to the next.
    const auto fan = [&](Vec3 corner, const Strip& from, const Strip& to, float angle) {
        const auto centre = static_cast<u32>(out.vertices.size());
        const float level = soil.at(Vec2(corner)).value_or(corner.z);
        put(Vec2(corner), 0, .5f * (from.depth + to.depth), level);
        const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(angle) / .8f)));
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const float c = std::cos(angle * t), s = std::sin(angle * t);
            const Vec2 ray(c * from.outward.x - s * from.outward.y, s * from.outward.x + c * from.outward.y);
            const float reach = glm::mix(from.reach, to.reach, t), depth = glm::mix(from.depth, to.depth, t);
            put(Vec2(corner) + ray * reach, 1, depth, level);
            if (i > 0) {
                const u32 rim = centre + static_cast<u32>(i);
                out.indices.insert(out.indices.end(), {centre, rim, rim + 1});
            }
        }
    };
    using Corner = std::pair<long, long>;
    const auto corner = [](Vec3 p) { return Corner(std::lround(p.x), std::lround(p.y)); };
    std::multimap<Corner, const Strip*> starts;
    std::set<Corner> ends;
    for (const auto& strip : strips) {
        starts.emplace(corner(strip.left), &strip);
        ends.insert(corner(strip.right));
    }
    std::vector<float> cuts;
    for (const auto& strip : strips) {
        // Cut the band where it crosses an edge or a diagonal of the terrain,
        // for in between the soil is flat.
        const Vec2 a(strip.left), b(strip.right), away = strip.outward * strip.reach;
        cuts.assign({0.f, 1.f});
        const auto cross = [&](float from, float to) {
            if (from == to)
                return;
            for (float line = std::ceil(std::min(from, to)); line <= std::max(from, to); ++line)
                cuts.push_back((line - from) / (to - from));
        };
        for (const Vec2 shift : {Vec2(0), away}) {
            constexpr float cell = data::kOdmCellSize;
            const Vec2 p = (a + shift) / cell, q = (b + shift) / cell;
            cross(p.x, q.x);
            cross(p.y, q.y);
            cross(p.x + p.y, q.x + q.y);
        }
        std::ranges::sort(cuts);
        const auto same = [](float s, float t) { return t - s < 1e-3f; };
        cuts.erase(std::unique(cuts.begin(), cuts.end(), same), cuts.end());
        for (std::size_t i = 0; i < cuts.size(); ++i) {
            const Vec3 foot = glm::mix(strip.left, strip.right, cuts[i]);
            // A wall that leaves the ground takes its shade along.
            const float depth = strip.depth * (1 - glm::smoothstep(6.f, 26.f, hang(foot)));
            const auto k = static_cast<u32>(out.vertices.size());
            put(Vec2(foot), 0, depth, foot.z);
            put(Vec2(foot) + away, 1, depth, foot.z);
            if (i > 0)
                out.indices.insert(out.indices.end(), {k - 2, k - 1, k + 1, k - 2, k + 1, k});
        }

        // Of several walls that begin at this corner the next one is that
        // which turns the least. The back of a thin wall turns half round,
        // and so does the band at an open end.
        constexpr float half = std::numbers::pi_v<float>;
        const Strip* next = &strip;
        float angle = half;
        const auto [begin, end] = starts.equal_range(corner(strip.right));
        for (auto it = begin; it != end; ++it) {
            const Vec2 from = strip.outward, to = it->second->outward;
            const float turn = std::atan2(from.x * to.y - from.y * to.x, glm::dot(from, to));
            if (turn > -3.1f && turn < angle) {
                angle = turn;
                next = it->second;
            }
        }
        if (angle > .1f)
            fan(strip.right, strip, *next, angle);
        if (!ends.contains(corner(strip.left)))
            fan(strip.left, strip, strip, -half);
    }

    // The trodden ground before the doors, as pieces of a map that are cut
    // wherever they cross an edge or a diagonal of the terrain.
    struct Point {
        Vec2 at;
        float away, depth;
    };
    std::vector<std::vector<Point>> pieces;
    const auto cut = [&](Vec2 normal) {
        const auto level = [&](const Point& p) { return glm::dot(p.at, normal) / data::kOdmCellSize; };
        // The part beyond the first line comes up again for the next one.
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            const auto piece = pieces[i];
            float low = level(piece.front()), high = low;
            for (const auto& p : piece) {
                low = std::min(low, level(p));
                high = std::max(high, level(p));
            }
            const float line = std::floor(low + 1e-3f) + 1;
            if (line > high - 1e-3f)
                continue;
            // A corner left on the line by an earlier cut is not cut again.
            const auto past = [&](const Point& p) {
                const float over = level(p) - line;
                return std::abs(over) < 1e-4f ? 0.f : over;
            };
            std::vector<Point> below, beyond;
            for (std::size_t j = 0; j < piece.size(); ++j) {
                const Point& p = piece[j];
                const Point& q = piece[(j + 1) % piece.size()];
                const float from = past(p), to = past(q);
                if (from <= 0)
                    below.push_back(p);
                if (from >= 0)
                    beyond.push_back(p);
                if (from * to < 0) {
                    const float t = from / (from - to);
                    const Point between{glm::mix(p.at, q.at, t), glm::mix(p.away, q.away, t),
                                        glm::mix(p.depth, q.depth, t)};
                    below.push_back(between);
                    beyond.push_back(between);
                }
            }
            pieces[i] = std::move(below);
            pieces.push_back(std::move(beyond));
        }
    };
    for (const auto& way : approaches) {
        // How far from the door, and how worn. People come from all sides, so
        // the path widens before it is lost in the street.
        constexpr std::array<Vec2, 4> rows{{{0, .7f}, {64, 1.f}, {140, .75f}, {236, 0.f}}};
        const Vec2 right(-way.outward.y, way.outward.x);
        const auto at = [&](float side, float distance) {
            const float half = way.half * (.9f + .0016f * distance);
            return way.middle + right * (side * half) + way.outward * distance;
        };
        const auto soaked = [&](float side) {
            const Vec2 end = at(side, rows.back().x);
            return !soil.at(end) || lake.contains(end);
        };
        if (soaked(-1) || soaked(0) || soaked(1))
            continue;
        pieces.clear();
        for (const float side : {-1.f, 1.f}) {
            for (std::size_t i = 1; i < rows.size(); ++i) {
                const Vec2 from = rows[i - 1], to = rows[i];
                std::vector<Point> piece{{at(0, from.x), 0, -from.y},
                                         {at(side, from.x), 1, -from.y},
                                         {at(side, to.x), 1, -to.y},
                                         {at(0, to.x), 0, -to.y}};
                if (side > 0)
                    std::ranges::reverse(piece);
                pieces.push_back(std::move(piece));
            }
        }
        cut({1, 0});
        cut({0, 1});
        cut({1, 1});
        const float level = soil.at(way.middle).value_or(0.f);
        for (const auto& piece : pieces) {
            const auto first = static_cast<u32>(out.vertices.size());
            for (const auto& p : piece)
                put(p.at, p.away, p.depth, level);
            for (u32 i = 2; i < piece.size(); ++i)
                out.indices.insert(out.indices.end(), {first, first + i - 1, first + i});
        }
    }
    return out;
}

core::Image vergeSurfaceMap(const core::Image& base, const core::Image& dirt) {
    if (base.empty() || base.width() != dirt.width() || base.height() != dirt.height())
        return {};
    auto out = surfaceMap(base, true, false);
    for (std::size_t i = 0; i < base.pixels().size(); ++i) {
        // Mixed tiles reuse the corresponding dirt texel with a different
        // palette. Comparing the actual swatches also works on sand and snow.
        const auto c = base.pixels()[i], ref = dirt.pixels()[i];
        const float delta =
            static_cast<float>(std::abs(c.r - ref.r) + std::abs(c.g - ref.g) + std::abs(c.b - ref.b));
        out.pixels()[i].a = static_cast<u8>(255 - std::lround(254 * glm::smoothstep(12.0f, 54.0f, delta)));
    }
    return out;
}

Vec3 doorBay(const ArchitectureArt& art, float u, float v) {
    const float x = 128 * u, y = 256 * v;
    constexpr float rail = 256 * kDoorRail, half = 6; // the rail is twelve units high
    // The jambs stand out from the wall and shade what lies between them.
    const float reveal = .74f + .26f * glm::smoothstep(8.f, 17.f, std::min(x, 128 - x));
    const float below = y - rail - half;
    if (below > 0) {
        // The painted leaf fills a whole bay. Leave out some of the plain
        // boards between its three straps, so that it grows shorter while
        // the ironwork and the ring keep their shape.
        const float down = .86f * below / (256 - rail - half);
        const auto leaf = [&](float skipped) { return sample(art.street, 0, 0, .498f * u, down + skipped); };
        const Vec3 upper = glm::mix(leaf(0), leaf(.08f), glm::smoothstep(.3175f, .3325f, down));
        const Vec3 colour = glm::mix(upper, leaf(.14f), glm::smoothstep(.5175f, .5325f, down));
        // In the shade of the rail, and grey with the dirt of the street
        // where the boots and the rain splash against it.
        const float shade = .62f + .38f * glm::smoothstep(0.f, 15.f, below);
        const float foot = 1 - .24f * glm::smoothstep(224.f, 256.f, y);
        return colour * (reveal * shade * foot * (.88f + .19f * (1 - v)));
    }
    const auto oak = [&](float along, float t) {
        return sample(art.detail, 1, 0, along, .353f + .116f * (t - std::floor(t)));
    };
    if (below > -2 * half) {
        const float t = 1 + below / (2 * half);
        return oak(u, .999f * t) * (.96f + .10f * (1 - t) - .22f * glm::smoothstep(.7f, 1.f, t));
    }
    const auto light = overlight(x, y);
    if (light.y > 0) {
        // The same panes as in the windows, and of the same size.
        const float s = .275f + light.x / (128 * kWindowWidth);
        const float t = .45f + (y - 43) / (256 * kWindowHeight);
        return sample(art.street, 1, 0, s, t) * (reveal * (.66f + .34f * glm::smoothstep(0.f, 5.f, light.y)));
    }
    // Mullions between the lights, and the head over them.
    const Vec3 frame = light.x > 14.5f ? oak(v, x / 21) : oak(u, y / 21);
    return frame * (reveal * (.90f - .24f * glm::smoothstep(-2.5f, 0.f, light.y)));
}

core::Image streetMap(StreetFinish finish, const core::Image& base, const ArchitectureArt& art) {
    using enum StreetFinish;
    if (finish == Verge)
        return {};
    const auto usable = [](const core::Image& atlas) { return atlas.width() >= 32 && atlas.height() >= 32; };
    const bool quarry = usable(art.quarry);
    if (finish == Eaves && !quarry)
        finish = Beam;
    if (finish == Limestone && !quarry)
        finish = Masonry;
    if (finish == Slate && !quarry)
        finish = Roof;
    const bool usesQuarry = finish == Eaves || finish == Slate || finish == Limestone || finish == Gravel;
    if ((usesQuarry ? !quarry : !usable(art.street) || !usable(art.detail)) || base.empty() ||
        std::max(base.width(), base.height()) > 256 ||
        std::ranges::any_of(base.pixels(), [](auto p) { return p.a != 255; }))
        return {};

    // One source tile can be a square gate or a narrow house bay. Preserve
    // the map's aspect, texture offsets and number of bays on long walls.
    const auto scale = std::min(4u, 512u / std::max(base.width(), base.height()));
    core::Image out(base.width() * scale, base.height() * scale);
    const bool narrow = base.height() > base.width();
    const auto byte = [](float x) { return static_cast<u8>(std::clamp(x, 0.0f, 255.0f)); };
    const float width = static_cast<float>(base.width()), height = static_cast<float>(base.height());
    const float braceScale = 1.f / std::hypot(.53f / width, 1.f / height);
    const Vec3 lime = limed(finish) ? quadrantMean(art.street, 1, 1) : Vec3(0);
    const auto panel = [&](float u, float v) -> Vec3 {
        const float side = std::min(u, 1 - u);
        if (finish == Slate) {
            // Stop at the last complete lap. The bottom of the swatch
            // already contains the start of the next course.
            return sample(art.quarry, 0, 0, u, v * 0.956f) * Vec3(0.92f, 0.93f, 0.93f);
        }
        if (finish == Limestone || finish == Masonry) {
            // Repeat by physical height, so stones on a two-storey wall
            // have the same proportions as on the square towers.
            const float row = v * std::max(1u, base.height() / base.width());
            const float t = row - std::floor(row);
            const float s = (static_cast<u32>(row) % 2) ? 1 - u : u;
            const Vec3 stone =
                finish == Limestone
                    ? sample(art.quarry, 1, 0, s, 0.167f + 0.824f * t) * Vec3(0.79f, 0.81f, 0.85f)
                    : sample(art.detail, 0, 0, s, t) * Vec3(0.78f, 0.83f, 0.90f);
            return stone + 0.105f * (repeat(base, u, v) - Vec3(112));
        }
        if (finish == Gravel) {
            // A second, finer scattering runs diagonally across the
            // coarse pebbles. Mirror at its edges inside this swatch.
            const auto fold = [](float t) { return std::abs(2 * (t - std::floor(t)) - 1); };
            const auto coarse = sample(art.quarry, 1, 1, u, v);
            const auto fine = sample(art.quarry, 1, 1, fold(u + v), fold(v - u));
            return glm::mix(coarse, fine, 0.34f) * Vec3(0.84f, 0.78f, 0.72f);
        }
        if (finish == Door) {
            // A single leaf under its overlight in narrow openings. The ring
            // sits on the closing stile in either width.
            return narrow ? doorBay(art, u, v) : sample(art.street, 0, 0, u, v) * (0.88f + 0.19f * (1 - v));
        }
        if (finish == Eaves)
            return sample(art.quarry, 0, 1, narrow ? v : u, narrow ? u : v) * Vec3(0.71f, 0.67f, 0.64f);
        if (finish == Beam) {
            const float board = narrow ? u : v;
            const float grain = narrow ? v : u;
            // Keep a single plank on long posts. Wider soffits show
            // several courses, with grain running along their length.
            const float across =
                std::max(base.width(), base.height()) >= 3 * std::min(base.width(), base.height())
                    ? 0.353f + 0.116f * board
                    : board;
            return sample(art.detail, 1, 0, grain, across) * Vec3(1.04f, 1.08f, 1.10f);
        }
        if (finish == Roof)
            return sample(art.detail, 0, 1, u, v) * Vec3(0.81f, 0.85f, 0.81f);
        if (finish == Paving) {
            const auto granite = sample(art.street, 0, 1, u, 0.059f + v * 0.936f);
            const float grey = glm::dot(granite, Vec3(0.25f, 0.61f, 0.14f));
            return glm::mix(Vec3(grey), granite, 0.48f) * Vec3(0.96f, 0.94f, 0.91f);
        }
        // Window head, central rail and stone footing align between bays.
        // Keep studs and lintels dark against the lime-render infill.
        if (v > 0.868f)
            return sample(art.detail, 0, 0, u, 0.25f + (v - 0.868f) * 1.78f) * Vec3(0.59f, 0.68f, 0.77f);
        if (finish == Window && side > kWindowLeft && v > kWindowTop && v < kWindowTop + kWindowHeight) {
            // Diffuse contact inside the recess. Match the projection of
            // the jambs, meeting stile, head and sill in windows().
            const float gap =
                std::min({(side - kWindowLeft) * width / 10, (std::abs(u - .5f) * width - 1.7f) / 6,
                          (v - kWindowTop) * height / 12, (kWindowTop + kWindowHeight - v) * height / 16});
            const auto frame =
                sample(art.street, 1, 0, (u - kWindowLeft) / kWindowWidth, (v - kWindowTop) / kWindowHeight);
            return frame * (.76f + .24f * glm::smoothstep(0.f, 1.3f, gap));
        }
        const float railGap = std::abs(v - .637f) - .019f;
        const float braceGap = std::abs(v - (.61f - .53f * u)) - .041f;
        const bool rail = v < .069f || v > .826f || railGap < 0;
        const bool brace = finish == Timber && braceGap < 0;
        if (rail || side < 0.052f || brace) {
            const float t = rail ? v : (brace ? v + u * 0.53f : side);
            return sample(art.detail, 1, 0, rail ? u : v, 0.177f + t * 0.64f) * 0.89f;
        }
        // The lime swatch is square even on a tall bay. Mix two rotated
        // samples at wall scale, folding at the edges of its own quadrant.
        const float x = u * width, y = v * height;
        const auto fold = [](float t) { return std::abs(t - 2 * std::floor((t + 1) * .5f)); };
        const auto coarse = sample(art.street, 1, 1, fold((.8f * x - .6f * y) / 168 + .11f),
                                   fold((.6f * x + .8f * y) / 168 + .26f));
        const auto fine = sample(art.street, 1, 1, fold((.8f * x + .6f * y) / 102 + .47f),
                                 fold((.8f * y - .6f * x) / 102 + .38f));

        // Diffuse occlusion by a projecting edge. Match frameTimber's
        // perpendicular distances and depths. Leave sun shadows to the mesh.
        const auto contact = [](float gap, float depth) {
            const float t = gap / depth;
            return 1.f - t / std::sqrt(1.f + t * t);
        };
        const bool below = v > .637f;
        const float depth = finish == Window && below ? 16.f : 9.f;
        float shade = .25f * contact((side - .052f) * width, 10.5f) +
                      .31f * contact((v - .069f) * height, 15.5f) + .22f * contact((.826f - v) * height, 11) +
                      (below ? .27f : .21f) * contact(railGap * height, depth);
        if (finish == Timber)
            shade += .25f * contact(braceGap * braceScale, 8);
        if (finish == Window && below) {
            // The two knee blocks bear directly against the lime.
            const float dx = std::abs((side - kWindowLeft) * width - 12) - 4.6f;
            const float dy = (v - kWindowTop - kWindowHeight) * height - 28;
            shade += .22f * contact(glm::length(glm::max(Vec2(dx, dy), Vec2(0))), 5.5f);
        }
        // Limewash evens out the stains of the render beneath it. Keep the
        // marks of the trowel and the broad tone, not the blotches.
        const Vec3 body = lime + .34f * ((coarse + fine) * .5f - lime);
        const float grey = glm::dot(body, Vec3(.25f, .61f, .14f));
        const Vec3 wash = glm::mix(body, grey * Vec3(1.03f, 1.f, .94f), .45f);
        return wash * (.91f * (1.f - std::min(.43f, shade))) * Vec3(.99f, 1.f, 1.02f);
    };
    for (u32 y = 0; y < out.height(); ++y) {
        for (u32 x = 0; x < out.width(); ++x) {
            const Vec3 c = panel((x + 0.5f) / out.width(), (y + 0.5f) / out.height());
            out.at(x, y) = {byte(c.r), byte(c.g), byte(c.b), 255};
        }
    }
    if (usesQuarry || finish == Paving || finish == Masonry || finish == Roof || finish == Beam) {
        joinEdges(out, false);
        joinEdges(out, true);
    }
    if (finish == Gravel) {
        // Only the grit repeats. A road can end on one side of a tile
        // without also emerging from the opposite side. Of the finer marks
        // keep the grain alone: a joint or a rut that ends at the edge of
        // the tile would rule the whole street into squares.
        const auto broad = broadTone(base);
        const float du = 0.5f / base.width(), dv = 0.5f / base.height();
        for (u32 y = 0; y < out.height(); ++y) {
            const float v = std::clamp((y + 0.5f) / out.height(), dv, 1 - dv);
            for (u32 x = 0; x < out.width(); ++x) {
                const float u = std::clamp((x + 0.5f) / out.width(), du, 1 - du);
                const float rim = glm::smoothstep(0.f, .07f, std::min({u, v, 1 - u, 1 - v}));
                auto& pixel = out.at(x, y);
                const Vec3 tone = repeat(broad, u, v);
                const Vec3 grain = glm::clamp(repeat(base, u, v) - tone, Vec3(-13), Vec3(13));
                const Vec3 c = rgb(pixel) + 0.70f * (tone - Vec3(112, 72, 56)) + (0.55f * rim) * grain;
                pixel = {byte(c.r), byte(c.g), byte(c.b), 255};
            }
        }
    }
    return out;
}

core::Image doorSurfaceMap(const core::Image& colour) {
    auto result = surfaceMap(colour, false, false);
    // The leaded lights of doorBay lie flat and gleam as the windows do. Like
    // theirs, the last channel tells the shader how much of the glass is clear.
    for (u32 y = 0; y < colour.height(); ++y) {
        for (u32 x = 0; x < colour.width(); ++x) {
            const auto light =
                overlight(128 * (x + 0.5f) / colour.width(), 256 * (y + 0.5f) / colour.height());
            if (light.y <= 0)
                continue;
            const float glass = glm::smoothstep(0.f, 1.5f, light.y) * clearGlass(colour.at(x, y));
            auto& p = result.at(x, y);
            p.r = flatten(p.r, .8f * glass);
            p.g = flatten(p.g, .8f * glass);
            p.b = static_cast<u8>(glm::mix(static_cast<float>(p.b), 76.f, glass));
            p.a = static_cast<u8>(1 + std::lround(254 * glass));
        }
    }
    return result;
}

core::Image streetSurfaceMap(StreetFinish finish, const core::Image& colour) {
    using enum StreetFinish;
    if (finish == Door && colour.height() > colour.width())
        return doorSurfaceMap(colour);
    auto result = surfaceMap(colour, finish == Paving || finish == Gravel, false);
    if (finish != Slate && finish != Gravel && finish != Limestone && !limed(finish))
        return result;
    for (std::size_t i = 0; i < result.pixels().size(); ++i) {
        auto& p = result.pixels()[i];
        if (limed(finish)) {
            // A pale colour reads as smooth to surfaceMap. Lime is pale and
            // chalky: it scatters the sun and never gleams like the glass.
            // Its stains are not relief either. Under a low sun they stood
            // up like fur, so keep less than half of their slope.
            const float pale = glm::smoothstep(.30f, .58f, luminance(colour.pixels()[i]));
            p.r = flatten(p.r, .55f * pale);
            p.g = flatten(p.g, .55f * pale);
            p.b = static_cast<u8>(std::min(p.b + 62 * pale, 232.f));
        }
        if (finish == Timber || finish == Plaster)
            continue;
        // Retain the rough joints and chipped edges. Faces of cleaved
        // slate catch a tighter highlight than the surrounding mortar.
        const float flat = std::max(0.0f, 1.0f - (std::abs(p.r - 128) + std::abs(p.g - 128)) * 0.025f);
        float roughness = p.b;
        if (finish == Slate)
            roughness -= 30 * flat;
        else if (finish == Gravel || finish == Limestone)
            roughness += 23;
        else if (finish == Window) {
            const float u = (i % colour.width() + 0.5f) / colour.width();
            const float v = (i / colour.width() + 0.5f) / colour.height();
            const float pane = windowPane(u, v, colour.pixels()[i], p);
            roughness -= 92 * flat * pane;
            // Only the window variant uses the metallic channel for
            // transmission. As for other surfaces, reserve zero for alpha.
            p.a = static_cast<u8>(1 + std::lround(254 * pane));
        }
        p.b = static_cast<u8>(std::clamp(roughness, 65.0f, 250.0f));
    }
    return result;
}

core::Image facadeMap(const MeshBatch& source, const core::Image& base, const core::Image& atlas) {
    if (base.empty() || atlas.width() < 16 || atlas.height() < 16 || source.vertices.empty() ||
        source.terrain || source.water || source.colorKey || !source.animation.empty() ||
        std::max(base.width(), base.height()) > 256 ||
        std::ranges::any_of(base.pixels(), [](auto p) { return p.a != 255; }))
        return {};
    // A texture used on more than one kind of surface keeps one finish
    // across the joins. Never apply roofing to flat floors or ceilings.
    std::size_t slanted = 0, walls = 0;
    for (const auto& v : source.vertices) {
        slanted += v.nz > 0.22f && v.nz < 0.96f;
        walls += std::abs(v.nz) < 0.075f;
    }
    const bool square = base.width() == base.height();
    const bool roof = square && slanted * 3 > source.vertices.size() * 2;
    if (!roof && walls * 2 < source.vertices.size())
        return {};
    const bool beam = std::max(base.width(), base.height()) >= 3 * std::min(base.width(), base.height());
    const bool plaster = !beam && !square;
    // The original colour and all its large features survive. Bring out
    // grain and mortar from the higher-resolution atlas, softening the
    // contribution near graphic details (painted windows, signs, etc.).
    const u32 scale = std::max(base.width(), base.height()) <= 128 ? 3 : 2;
    core::Image out(base.width() * scale, base.height() * scale);
    const auto byte = [](float x) { return static_cast<u8>(std::clamp(x, 0.0f, 255.0f)); };
    const Vec3 centre = roof      ? Vec3(143, 84, 57)
                        : beam    ? Vec3(91, 57, 35)
                        : plaster ? Vec3(200, 177, 146)
                                  : Vec3(152, 124, 89);
    for (u32 j = 0; j < out.height(); ++j) {
        const float v = (j + 0.5f) / out.height();
        for (u32 i = 0; i < out.width(); ++i) {
            const float u = (i + 0.5f) / out.width();
            const Vec3 sourceColour = repeat(base, u, v);
            float s = u, t = v;
            if (beam && base.width() < base.height())
                std::swap(s, t);
            const auto x = static_cast<u32>((static_cast<float>(beam || plaster) + 0.005f + 0.99f * s) *
                                            atlas.width() * 0.5f);
            const auto y = static_cast<u32>((static_cast<float>(roof || plaster) + 0.005f + 0.99f * t) *
                                            atlas.height() * 0.5f);
            const auto detail = rgb(atlas.at(x, y));
            const float luma = glm::dot(sourceColour, Vec3(0.25f, 0.64f, 0.11f));
            const float relief = glm::dot(detail - centre, Vec3(0.25f, 0.64f, 0.11f));
            const float strength = std::clamp((luma - 28) / 66, 0.0f, 1.0f);
            Vec3 colour = sourceColour + Vec3(relief *
                                              (roof      ? 0.92f
                                               : beam    ? 0.85f
                                               : plaster ? 0.66f
                                                         : 0.60f) *
                                              strength);
            if (roof)
                colour = glm::mix(colour, detail * std::clamp((luma + 45) / 146, 0.63f, 1.24f), 0.42f);
            out.at(i, j) = {byte(colour.r), byte(colour.g), byte(colour.b), 255};
        }
    }
    return out;
}
} // namespace mm6r::assets
