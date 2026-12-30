#include "mm6r/assets/water_sprites.h"

#include "mm6r/assets/sprite_volume.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>

namespace mm6r::assets {

namespace {

// The rows above the surf may change this share of their opaque pixels at
// most (a few drops of spray on the rock).
constexpr double kStillAbove = 0.15;

bool sameSize(std::span<const core::Image> frames) {
    for (const auto& frame : frames) {
        if (frame.width() != frames.front().width() || frame.height() != frames.front().height()) {
            return false;
        }
    }
    return !frames.empty() && !frames.front().empty();
}

bool opaque(const core::Rgba8& pixel) {
    return pixel.a >= 128;
}

// Whether the pixel (`x`, `y`) is seen in any of `frames` and differs among them.
bool changing(std::span<const core::Image> frames, u32 x, u32 y) {
    const auto& first = frames.front().at(x, y);
    bool seen = opaque(first);
    bool differs = false;
    for (const auto& frame : frames.subspan(1)) {
        const auto& pixel = frame.at(x, y);
        seen = seen || opaque(pixel);
        differs = differs || pixel != first;
    }
    return seen && differs;
}

bool seenAnywhere(std::span<const core::Image> frames, u32 x, u32 y) {
    return std::ranges::any_of(frames, [x, y](const core::Image& frame) { return opaque(frame.at(x, y)); });
}

// The width from the first unchanging opaque pixel of row `y` to its last; 0
// for none.
u32 stillWidth(std::span<const core::Image> frames, u32 y) {
    u32 first = 0;
    u32 last = 0;
    bool any = false;
    for (u32 x = 0; x < frames.front().width(); ++x) {
        if (opaque(frames.front().at(x, y)) && !changing(frames, x, y)) {
            if (!any) {
                first = x;
            }
            last = x;
            any = true;
        }
    }
    return any ? last - first + 1 : 0;
}

bool alike(std::span<const core::Image> frames) {
    return std::ranges::all_of(frames.subspan(1), [&frames](const core::Image& frame) {
        return frame.pixels() == frames.front().pixels();
    });
}

} // namespace

std::optional<u32> surfLine(std::span<const core::Image> frames) {
    if (frames.size() < 2 || !sameSize(frames) || alike(frames)) {
        return std::nullopt;
    }
    const core::Image& first = frames.front();
    std::size_t aboveSeen = 0;
    std::size_t aboveChanging = 0;
    for (u32 y = 0; y < first.height(); ++y) {
        std::size_t seen = 0;
        std::size_t changes = 0;
        for (u32 x = 0; x < first.width(); ++x) {
            if (seenAnywhere(frames, x, y)) {
                ++seen;
                changes += changing(frames, x, y) ? 1 : 0;
            }
        }
        if (seen > 0 && 2 * changes >= seen) {
            const bool still =
                static_cast<double>(aboveChanging) <= kStillAbove * static_cast<double>(aboveSeen);
            if (!still || 2 * y < first.height()) {
                return std::nullopt;
            }
            return y;
        }
        aboveSeen += seen;
        aboveChanging += changes;
    }
    return std::nullopt;
}

core::Image withoutSurf(const core::Image& frame, std::span<const core::Image> frames) {
    core::Image out = frame;
    if (!sameSize(frames) || frame.width() != frames.front().width() ||
        frame.height() != frames.front().height()) {
        return out;
    }
    for (u32 y = 0; y < frame.height(); ++y) {
        for (u32 x = 0; x < frame.width(); ++x) {
            if (changing(frames, x, y)) {
                out.at(x, y).a = 0;
            }
        }
    }
    return out;
}

core::Image withFallingWater(const core::Image& frame, std::span<const core::Image> frames) {
    core::Image out = frame;
    if (!sameSize(frames) || frame.width() != frames.front().width() ||
        frame.height() != frames.front().height()) {
        return out;
    }
    for (u32 y = 0; y < frame.height(); ++y) {
        for (u32 x = 0; x < frame.width(); ++x) {
            if (opaque(out.at(x, y)) && changing(frames, x, y)) {
                out.at(x, y).a = kFallingWaterAlpha;
            }
        }
    }
    return out;
}

std::optional<float> fallRadius(std::span<const core::Image> frames, float scale) {
    if (frames.size() < 2 || !sameSize(frames) || alike(frames)) {
        return std::nullopt;
    }
    const u32 height = frames.front().height();
    const u32 from = height - std::max<u32>(1, height / 10);
    u32 least = frames.front().width();
    u32 most = 0;
    for (u32 y = from; y < height; ++y) {
        for (u32 x = 0; x < frames.front().width(); ++x) {
            if (changing(frames, x, y)) {
                least = std::min(least, x);
                most = std::max(most, x);
            }
        }
    }
    if (least > most) {
        return std::nullopt;
    }
    return 0.5f * static_cast<float>(most - least + 1) * scale;
}

std::optional<u32> keelLine(const core::Image& picture) {
    const u32 height = picture.height();
    std::vector<u32> span(height, 0);
    u32 widest = 0;
    std::optional<u32> lowest;
    for (u32 y = 0; y < height; ++y) {
        u32 least = picture.width();
        u32 most = 0;
        for (u32 x = 0; x < picture.width(); ++x) {
            if (opaque(picture.at(x, y))) {
                least = std::min(least, x);
                most = std::max(most, x);
            }
        }
        if (least <= most) {
            span[y] = most - least + 1;
            widest = std::max(widest, span[y]);
            lowest = y;
        }
    }
    if (!lowest) {
        return std::nullopt;
    }
    const u32 upright = std::max<u32>(2, widest / 25);
    for (u32 y = *lowest; y > 0; --y) {
        if (span[y - 1] <= span[y] + upright) {
            return y;
        }
    }
    return lowest;
}

std::optional<InWater> standInWater(std::span<const core::Image> frames, float scale) {
    if (!sameSize(frames)) {
        return std::nullopt;
    }
    const u32 height = frames.front().height();
    InWater in;
    const auto surf = surfLine(frames);
    if (!surf) {
        if (frames.empty()) {
            return std::nullopt;
        }
        const auto keel = keelLine(frames.front());
        if (!keel) {
            return std::nullopt;
        }
        in.sink = static_cast<float>(height - 1 - *keel) * scale;
        return in;
    }
    const u32 line = *surf;
    in.surf = true;
    in.sink = static_cast<float>(height - line) * scale;
    for (u32 y = line + 1; y-- > 0;) {
        if (const u32 wide = stillWidth(frames, y); wide > 0) {
            in.radius = 0.5f * static_cast<float>(wide) * scale;
            break;
        }
    }
    return in;
}

namespace {

struct Ring {
    Vec3 centre;
    float radius;
};

// Turn stone on the vertical axis, or carry a bronze or water section
// around a bend. The side stays perpendicular to the plane of the bend.
void turn(ModelPart& mesh, std::span<const Ring> path, int sides, Vec3 side, bool stone = false) {
    constexpr float tau = 2.f * std::numbers::pi_v<float>;
    const auto start = static_cast<u32>(mesh.positions.size());
    const u32 stride = sides + 1;
    for (std::size_t j = 0; j < path.size(); ++j) {
        const auto& ring = path[j];
        const auto axis =
            stone
                ? Vec3(0, 0, 1)
                : glm::normalize(path[std::min(j + 1, path.size() - 1)].centre - path[j ? j - 1 : j].centre);
        const Vec3 radial = glm::normalize(glm::cross(side, axis));
        const float v = static_cast<float>(j) / static_cast<float>(path.size() - 1);
        for (int i = 0; i <= sides; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(sides);
            const float a = tau * u;
            float radius = ring.radius;
            if (stone && ring.centre.z > 30 && ring.centre.z < 109)
                radius *= 1.f + .062f * std::cos(8.f * a + .017f * ring.centre.z);
            const auto n = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(ring.centre + radius * (std::cos(a) * radial + std::sin(a) * side));
            mesh.uvs.emplace_back((stone ? .018f : .518f) + .464f * u, .024f + .952f * v);
            if (i && j)
                mesh.indices.insert(mesh.indices.end(),
                                    {n - stride - 1, n - stride, n, n - stride - 1, n, n - 1});
        }
    }
    // Smooth around the seam, with the real slope of the shoulder,
    // lip and fluting. Recompute after the profile has been sampled.
    const auto& p = mesh.positions;
    for (std::size_t j = 0; j < path.size(); ++j) {
        const auto row = start + j * stride;
        for (int i = 0; i <= sides; ++i) {
            const auto k = row + i;
            const auto around = p[row + (i == sides ? 1 : i + 1)] - p[row + (i ? i - 1 : sides - 1)];
            const auto along = p[j + 1 < path.size() ? k + stride : k] - p[j ? k - stride : k];
            mesh.normals.push_back(glm::normalize(glm::cross(around, along)));
        }
    }
}

core::Image fountainAtlas() {
    // Limestone and aged copper. Broad mineral runs on the foot and
    // verdigris in the low parts of the casting, with clean worn edges.
    core::Image atlas(256, 128);
    for (u32 y = 0; y < 128; ++y) {
        const float v = static_cast<float>(y) / 127;
        for (u32 x = 0; x < 128; ++x) {
            const float u = static_cast<float>(x) / 127;
            const float vein = std::sin(37 * u + 2 * std::sin(11 * u + 5 * v) + std::sin(16 * v));
            const float pore = std::sin(1.47f * x + 3 * vein) * std::sin(1.68f * y - .22f * x);
            const float damp = std::clamp(.87f - 2.9f * v + .21f * vein, 0.f, 1.f);
            const float pits =
                std::clamp(.33f + .44f * vein + .22f * pore - .19f * std::cos(v * 23), 0.f, 1.f);
            const auto paint = [](Vec3 c) {
                return core::Rgba8{static_cast<u8>(c.x), static_cast<u8>(c.y), static_cast<u8>(c.z), 255};
            };
            atlas.at(x, y) = paint(Vec3(182, 166, 137) * (.97f + .065f * vein + .05f * pore - .37f * damp));
            atlas.at(x + 128, y) = paint(Vec3(185, 112, 58) * (1 - pits) + Vec3(45, 111, 96) * pits);
        }
    }
    return atlas;
}

// A jet leaves the lip at t=0, reaches the pool at t=1 and continues a
// little below it. The cross section shrinks as speed increases (A v = Q).
constexpr float kFall = 76.f;
constexpr float kLip = 43.5f;
struct Outlet {
    float angle, lip, rise, bore;

    float width(float t) const {
        const float speed = std::hypot(kFall - kLip, rise - 2 * (lip + rise) * t);
        return bore * std::sqrt(std::hypot(kFall - kLip, rise) / speed);
    }
};
constexpr Outlet kOutlets[] = {
    {.69f, 138, 32, 5.2f}, {1.98f, 142, 43, 4.6f}, {3.81f, 140, 39, 4.9f}, {5.18f, 137, 29, 5.5f}};

} // namespace

std::array<Vec4, 4> fountainImpacts(Vec2 centre, float yaw, float fallRadius) {
    std::array<Vec4, 4> hits{};
    for (std::size_t i = 0; i < hits.size(); ++i) {
        const auto& outlet = kOutlets[i];
        const float a = yaw + outlet.angle;
        hits[i] = Vec4(centre + fallRadius * Vec2(std::cos(a), std::sin(a)),
                       outlet.width(1) * (fallRadius / kFall), outlet.angle);
    }
    return hits;
}

FountainVolume fountainVolume(float height, float fallRadius) {
    FountainVolume model;
    if (!(height > 0 && fallRadius > 0) || !std::isfinite(height + fallRadius))
        return model;
    auto& stone = model.sculpture;
    auto& water = model.streams;
    stone.picture = fountainAtlas();
    water.picture = core::Image(16, 16);
    for (u32 y = 0; y < 16; ++y) {
        for (u32 x = 0; x < 16; ++x) {
            const auto light = static_cast<u8>(95 + 50 * std::sin(x * .83f + .15f * y) + .35f * y * y);
            water.picture.at(x, y) = {light, light, light, kFallingWaterAlpha};
        }
    }
    // Work in the same units as the original riser. Only the stone foot
    // and the ends of the streams pass below the model's water plane.
    const Vec3 side(0, 1, 0);
    constexpr Ring pedestal[] = {{{0, 0, -4}, 38},  {{0, 0, 6}, 38},   {{0, 0, 9}, 34},   {{0, 0, 10}, 27},
                                 {{0, 0, 22}, 26},  {{0, 0, 26}, 29},  {{0, 0, 30}, 28},  {{0, 0, 34}, 21},
                                 {{0, 0, 51}, 16},  {{0, 0, 83}, 13},  {{0, 0, 94}, 16},  {{0, 0, 100}, 23},
                                 {{0, 0, 105}, 23}, {{0, 0, 109}, 20}, {{0, 0, 117}, 35}, {{0, 0, 124}, 40},
                                 {{0, 0, 128}, 41}, {{0, 0, 130}, 38}, {{0, 0, 130}, 21}, {{0, 0, 135}, 15},
                                 {{0, 0, 139}, 14}, {{0, 0, 140}, .1f}};
    turn(stone, pedestal, 32, side, true);
    // One cast water bird, with folded wings, an open S bend in the
    // neck and a long bill. The foot of the casting seats in the bowl.
    const auto bird = stone.positions.size();
    const auto copper = [&](std::initializer_list<Ring> path, int sides) { turn(stone, path, sides, side); };
    copper({{{0, 0, 129}, 15}, {{0, 0, 137}, 17}, {{0, 0, 141}, 15}, {{-2, 0, 148}, 8}, {{-3, 0, 157}, 9}},
           16);
    copper({{{-39, 0, 149}, .4f},
            {{-27, 0, 155}, 7},
            {{-14, 0, 161}, 15},
            {{-2, 0, 164}, 18},
            {{10, 0, 166}, 15},
            {{19, 0, 171}, 10},
            {{22, 0, 175}, 3}},
           16);
    for (float flank : {-1.f, 1.f}) {
        const float y = flank * 13.f;
        copper({{{-32, y * .52f, 153}, .3f},
                {{-15, y, 162}, 5},
                {{-4, y, 168}, 7},
                {{7, y, 170}, 5},
                {{14, y * .84f, 168}, 1}},
               10);
    }
    copper({{{8, 0, 165}, 10},
            {{19, 0, 176}, 10},
            {{21, 0, 184}, 8},
            {{18, 0, 191}, 7},
            {{7, 0, 198}, 6},
            {{1, 0, 207}, 5.5f},
            {{1, 0, 217}, 5.6f},
            {{6, 0, 225}, 6.2f},
            {{13, 0, 230}, 8},
            {{21, 0, 230}, 9},
            {{27, 0, 228}, 6},
            {{30, 0, 225}, 3}},
           12);
    copper({{{24, 0, 228}, 5}, {{32, 0, 226}, 4}, {{59, 0, 216}, .23f}}, 8);
    // Present the curve of the neck across the front of the pedestal.
    // Rotate the casting once, not with the visitor's point of view.
    const auto facing = [](Vec3 p) { return Vec3(.28f * p.x - .96f * p.y, .96f * p.x + .28f * p.y, p.z); };
    for (std::size_t i = bird; i < stone.positions.size(); ++i) {
        stone.positions[i] = facing(stone.positions[i]);
        stone.normals[i] = facing(stone.normals[i]);
    }

    // Each nozzle lies in the same vertical plane as its parabolic
    // stream. Pressure and bore differ, but the landing radius is fixed.
    for (const auto& outlet : kOutlets) {
        const float a = outlet.angle;
        const Vec3 out(std::cos(a), std::sin(a), 0), cross(-out.y, out.x, 0);
        const auto point = [&](float r, float h) { return out * r + Vec3(0, 0, h); };
        const float h = outlet.lip, b = outlet.bore;
        const Ring spout[] = {{point(22, 125), 6},      {point(32, 129), 7},
                              {point(39, h - 5), 5.6f}, {point(42, h - 2), 7.4f},
                              {point(44, h), 7.4f},     {point(44.3f, h + .2f), b * .84f}};
        turn(stone, spout, 10, cross);
        std::array<Ring, 15> path;
        for (std::size_t j = 0; j < path.size(); ++j) {
            const float t = j + 1 == path.size()
                                ? 1.f + 4.f / (2 * h + outlet.rise)
                                : static_cast<float>(j) / static_cast<float>(path.size() - 2);
            const float lift = h + outlet.rise * t - (h + outlet.rise) * t * t;
            path[j] = {point(kLip + (kFall - kLip) * t, lift), outlet.width(t)};
        }
        turn(water, path, 8, cross);
    }
    const Vec3 scale(fallRadius / kFall, fallRadius / kFall, height / 266);
    for (auto* part : {&stone, &water}) {
        for (std::size_t i = 0; i < part->positions.size(); ++i) {
            part->positions[i] *= scale;
            part->normals[i] = glm::normalize(part->normals[i] / scale);
        }
    }
    return model;
}

} // namespace mm6r::assets
