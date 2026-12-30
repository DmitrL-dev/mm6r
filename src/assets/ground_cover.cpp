#include "mm6r/assets/ground_cover.h"

#include "mm6r/data/odm.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace mm6r::assets {
namespace {

constexpr float kSize = data::kOdmCellSize;

// Randomness is local to a tile. Visiting another part of the map cannot
// change the pattern, or consume a number from the game's random stream.
struct Scatter {
    u32 seed;
    float next() {
        seed = 1664525u * seed + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    }
};

// Dark roots and sunlit tips, in two shades each of grass and stone.
core::Image palette(Vec3 ground) {
    core::Image image(4, 2);
    image.at(0, 0) = {147, 170, 70, 255};
    image.at(1, 0) = {103, 144, 58, 255};
    image.at(0, 1) = {52, 68, 27, 255};
    image.at(1, 1) = {35, 60, 26, 255};
    // Dust at the rim takes the road colour. Exposed stone is less saturated.
    const auto tint = [](Vec3 v) {
        v = glm::clamp(v, Vec3(0), Vec3(255));
        return core::Rgba8{static_cast<u8>(v.r), static_cast<u8>(v.g), static_cast<u8>(v.b), 255};
    };
    const auto stone = 0.62f * ground + 0.38f * Vec3(glm::dot(ground, Vec3(0.3f, 0.6f, 0.1f)));
    image.at(2, 0) = tint(stone * 0.88f);
    image.at(3, 0) = tint(stone * 1.16f);
    image.at(2, 1) = image.at(3, 1) = tint(ground * 0.94f);
    return image;
}

void tuft(ModelPart& out, Scatter& random, Vec3 root) {
    float angle = random.next() * 6.283185f;
    const float height = 11 + random.next() * 18;
    for (int i = 0; i < 7; ++i) {
        angle += 2.4f;
        const Vec3 lean(std::cos(angle), std::sin(angle), 0);
        const Vec3 wide(-lean.y, lean.x, 0);
        const Vec3 base = root + lean * (random.next() * 3.0f) - Vec3(0, 0, 2);
        const float spread = 4 + random.next() * 10;
        const Vec3 tip = base + lean * spread + Vec3(0, 0, height * (0.6f + random.next() * 0.5f));
        const Vec3 bend = base + (tip - base) * 0.53f - lean * spread * 0.31f;
        const Vec3 normal = glm::normalize(lean + Vec3(0, 0, 1.3f));
        const float u = random.next() < 0.5f ? 0.125f : 0.375f;
        const auto n = static_cast<u32>(out.positions.size());
        out.positions.insert(out.positions.end(), {base - wide * 1.64f, base + wide * 1.64f,
                                                   bend - wide * 1.09f, bend + wide * 1.09f, tip});
        out.uvs.insert(out.uvs.end(), {{u, 0.75f}, {u, 0.75f}, {u, 0.49f}, {u, 0.49f}, {u, 0.25f}});
        out.normals.insert(out.normals.end(), 4, normal);
        out.normals.push_back(glm::normalize(normal + Vec3(0, 0, 0.68f)));
        out.indices.insert(out.indices.end(), {n, n + 1, n + 2, n + 1, n + 3, n + 2, n + 2, n + 3, n + 4});
    }
}

void pebble(ModelPart& out, Scatter& random, Vec3 root, Vec4 z, float diagonal) {
    // Keep all seven draws per candidate, including the discarded ones, so
    // grass on mixed tiles stays exactly where it was.
    const float keep = random.next();
    const float radius = 1.25f + 2.1f * random.next();
    const float u = 0.625f + 0.25f * random.next();
    const float angle = random.next() * 6.283185f;
    const float width = 0.62f + 0.32f * random.next();
    const float height = radius * (0.18f + 0.14f * random.next());
    const float skew = 0.14f * (random.next() - 0.5f);
    // Keep the entire footprint on one triangle, even at a ridge.
    if (keep >= 0.14f || std::abs(diagonal) * kSize < 1.6f * radius)
        return;
    const Vec2 slope = (diagonal > 0 ? Vec2(z.y - z.x, z.y - z.z) : Vec2(z.z - z.w, z.x - z.w)) / kSize;
    const Vec3 up = glm::normalize(Vec3(-slope, 1));
    const Vec2 axis(std::cos(angle), std::sin(angle));
    const Vec2 side(-axis.y, axis.x);
    const auto n = static_cast<u32>(out.positions.size());
    out.positions.push_back(root + Vec3(0, 0, height));
    out.normals.push_back(up);
    out.uvs.emplace_back(u, 0.25f);
    constexpr u32 sides = 7;
    for (u32 i = 0; i < sides; ++i) {
        const float a = i * (6.283185f / sides);
        const Vec2 direction = axis * std::cos(a) + side * (width * std::sin(a));
        const Vec2 offset = direction * (radius * (1 + skew * std::cos(a)));
        const Vec3 tangent(offset, glm::dot(slope, offset));
        const Vec3 radial = glm::normalize(tangent);
        // A broad rounded shoulder and a buried rim follow the same plane.
        out.positions.push_back(root + 0.67f * tangent + Vec3(0, 0, height * 0.74f));
        out.positions.push_back(root + tangent - Vec3(0, 0, height * 0.28f));
        out.normals.push_back(glm::normalize(up + 0.31f * radial));
        out.normals.push_back(glm::normalize(up + 0.81f * radial));
        out.uvs.emplace_back(u, 0.36f);
        out.uvs.emplace_back(u, 0.75f);
        const u32 p = n + 1 + 2 * i, q = n + 1 + 2 * ((i + 1) % sides);
        out.indices.insert(out.indices.end(), {n, p, q, p, p + 1, q, q, p + 1, q + 1});
    }
}

} // namespace

IVec2 GroundCover::cell(Vec3 eye) {
    return {static_cast<int>(std::floor(eye.x / kSize)), static_cast<int>(std::floor(eye.y / kSize))};
}

void GroundCover::add(const MeshBatch& batch, const core::Image& tile) {
    if (!batch.terrain || batch.water || batch.colorKey || tile.empty()) {
        return;
    }
    auto& sample = m_samples.emplace_back();
    for (u32 y = 0; y < kSide; ++y) {
        for (u32 x = 0; x < kSide; ++x) {
            sample[y * kSide + x] = tile.at(x * tile.width() / kSide, y * tile.height() / kSide);
        }
    }
    const auto& vertices = batch.vertices;
    for (std::size_t i = 0; i + 3 < vertices.size(); i += 4) {
        const auto& sw = vertices[i + 3];
        const Vec4 z(vertices[i].z, vertices[i + 1].z, vertices[i + 2].z, sw.z);
        if (std::max({z.x, z.y, z.z, z.w}) - std::min({z.x, z.y, z.z, z.w}) > 0.5f * kSize) {
            continue;
        }
        const auto xy = cell({sw.x, sw.y, 0});
        m_cells[{xy.x, xy.y}] = {z, m_samples.size() - 1};
    }
}

ModelPart GroundCover::patch(IVec2 xy) const {
    ModelPart out;
    const auto found = m_cells.find({xy.x, xy.y});
    if (found == m_cells.end())
        return out;
    const auto& tile = found->second;
    Scatter random{static_cast<u32>(xy.x) * 0x9e3779b9u ^ static_cast<u32>(xy.y) * 0x85ebca6bu};
    const auto& sample = m_samples[tile.sample];
    Vec3 ground(0);
    int samples = 0;
    for (int i = 0; i < 224; ++i) {
        const float u = 0.02f + 0.96f * random.next();
        const float v = 0.02f + 0.96f * random.next();
        const auto c = sample[static_cast<u32>(v * kSide) * kSide + static_cast<u32>(u * kSide)];
        if (c.a < 128) {
            continue;
        }
        // Match the NW-SE split of buildOutdoorMesh, including slopes.
        const auto z = tile.heights;
        const float height =
            u >= v ? (1 - u) * z.x + (u - v) * z.y + v * z.z : (1 - v) * z.x + (v - u) * z.w + u * z.z;
        const Vec3 at((static_cast<float>(xy.x) + u) * kSize, (static_cast<float>(xy.y) + 1 - v) * kSize,
                      height);
        if (c.g > c.r + 4 && c.g > c.b + 10) {
            tuft(out, random, at);
        } else if (c.r > c.g + 8 && c.g > c.b + 6) {
            ground += Vec3(c.r, c.g, c.b);
            ++samples;
            if (random.next() < 0.12f)
                pebble(out, random, at, z, u - v);
        }
    }
    if (!out.indices.empty()) {
        out.picture = palette(ground / static_cast<float>(std::max(samples, 1)));
    }
    return out;
}
} // namespace mm6r::assets
