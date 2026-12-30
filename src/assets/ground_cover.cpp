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
core::Image palette(Vec3 ground, Vec3 grass) {
    core::Image image(4, 2);
    // Dust at the rim takes the road colour. Exposed stone is less saturated.
    const auto tint = [](Vec3 v) {
        v = glm::clamp(v, Vec3(0), Vec3(255));
        return core::Rgba8{static_cast<u8>(v.r), static_cast<u8>(v.g), static_cast<u8>(v.b), 255};
    };
    image.at(0, 0) = tint(grass * 1.04f + Vec3(51, 46, 12));
    image.at(1, 0) = tint(grass * .95f + Vec3(14, 28, 11));
    image.at(0, 1) = tint(grass * .69f);
    image.at(1, 1) = tint(grass * .51f);
    const auto stone = 0.62f * ground + 0.38f * Vec3(glm::dot(ground, Vec3(0.3f, 0.6f, 0.1f)));
    image.at(2, 0) = tint(stone * 0.88f);
    image.at(3, 0) = tint(stone * 1.16f);
    image.at(2, 1) = image.at(3, 1) = tint(ground * 0.94f);
    return image;
}

bool green(core::Rgba8 c) {
    return c.a >= 128 && c.g > c.r + 4 && c.g > c.b + 10;
}

bool dirt(core::Rgba8 c) {
    return c.r > c.g + 8 && c.g > c.b + 6;
}

// Both the blade and its foot can straddle the NW-SE terrain diagonal.
float elevation(Vec4 z, float u, float v) {
    return u >= v ? (1 - u) * z.x + (u - v) * z.y + v * z.z : (1 - v) * z.x + (v - u) * z.w + u * z.z;
}

void tuft(ModelPart& out, Scatter& random, Vec3 root, Vec4 z, Vec2 uv, float margin) {
    float angle = random.next() * 6.283185f;
    const float age = random.next();
    // Broad leaves grow in colonies. This field crosses cell boundaries;
    // its slow variation also groups the taller, more mature blades.
    const float vigour = .5f + .26f * std::sin(root.x * .031f + root.y * .016f) +
                         .24f * std::sin(root.y * .029f - root.x * .024f);
    const bool rosette = vigour > .48f && age < .31f;
    const float size = (.60f + .46f * vigour) * (.24f + .76f * margin * margin);
    const int leaves = rosette ? 5 : 3 + static_cast<int>(4.9f * margin * (.42f + .58f * vigour));
    const auto at = [&](Vec2 delta, float lift) {
        const float h = elevation(z, uv.x + delta.x / kSize, uv.y - delta.y / kSize);
        return Vec3(root.x + delta.x, root.y + delta.y, h + lift);
    };
    for (int i = 0; i < 7; ++i) {
        // Preserve the scatter sequence even at a clipped verge.
        const float turn = random.next(), reach = random.next(), length = random.next(), tint = random.next();
        if (i >= leaves || margin < .10f)
            continue;
        angle += 2.15f + .51f * turn;
        const Vec2 lean(std::cos(angle), std::sin(angle)), wide(-lean.y, lean.x);
        const float u = .125f + .25f * (.57f * (1 - vigour) + .43f * tint);
        const auto n = static_cast<u32>(out.positions.size());
        if (rosette) {
            // A cupped leaf with a lifted rib. Keep its tip low and less
            // exposed to the wind than the tops of the narrow blades.
            const auto tip = lean * ((8 + 5 * reach) * margin);
            const auto flank = wide * ((2.3f + 1.5f * turn) * margin);
            const float lift = (4 + 5 * length) * size;
            const auto normal = glm::normalize(Vec3(-lean * .33f, 1));
            out.positions.insert(out.positions.end(),
                                 {at(Vec2(0), -1), at(.56f * tip - flank, lift), at(tip, lift * .81f),
                                  at(.56f * tip + flank, lift), at(.56f * tip, lift * 1.34f)});
            out.normals.insert(out.normals.end(), {normal, glm::normalize(normal - Vec3(wide * .6f, 0)),
                                                   glm::normalize(Vec3(lean * .27f, 1)),
                                                   glm::normalize(normal + Vec3(wide * .6f, 0)), normal});
            out.uvs.insert(out.uvs.end(), {{u, .75f}, {u, .56f}, {u, .39f}, {u, .56f}, {u, .47f}});
            out.indices.insert(out.indices.end(),
                               {n, n + 1, n + 4, n + 1, n + 2, n + 4, n + 2, n + 3, n + 4, n + 3, n, n + 4});
            continue;
        }
        // Mature blades curl out of the bunch and bow under their weight.
        const float height = (9 + age * 16) * size * (.64f + .43f * length);
        const auto base = lean * (2.1f * turn * margin);
        const auto spread = lean * ((3 + 8 * reach) * margin);
        const auto bend = base + spread * (.18f + .17f * age) + wide * ((turn - .5f) * 3 * margin);
        const auto half = wide * ((.75f + .56f * length) * margin);
        const float fold = height * (.48f + .34f * reach);
        const auto normal = glm::normalize(Vec3(lean, 1.3f));
        out.positions.insert(out.positions.end(),
                             {at(base - half, -1.4f), at(base + half, -1.4f), at(bend - half * .69f, fold),
                              at(bend + half * .69f, fold), at(base + spread, height * (1 - .26f * reach))});
        // vs_world reads the distance from v=.75 as wind exposure.
        const float shelter = .24f * std::max(0.f, .84f - size);
        const float halfway = .49f + .5f * shelter;
        out.uvs.insert(out.uvs.end(),
                       {{u, .75f}, {u, .75f}, {u, halfway}, {u, halfway}, {u, .25f + shelter}});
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
            auto& c = sample[y * kSide + x];
            c = tile.at((2 * x + 1) * tile.width() / (2 * kSide), (2 * y + 1) * tile.height() / (2 * kSide));
            if (!green(c))
                continue;
            // A mixed road texture can put a green pixel in the middle
            // of a dirt strip. Check the footprint once, at map load.
            for (u32 j = y * tile.height() / kSide; j < (y + 1) * tile.height() / kSide && c.a; ++j) {
                for (u32 i = x * tile.width() / kSide; i < (x + 1) * tile.width() / kSide; ++i) {
                    const auto p = tile.at(i, j);
                    if (p.a < 128 || dirt(p)) {
                        c.a = 0;
                        break;
                    }
                }
            }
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
    // A narrow fringe inside the meadow, in sample widths. Continue it
    // over cell seams, but never seed a bare square from its neighbour.
    const auto margin = [&](float u, float v) {
        constexpr int side = kSide;
        const Vec2 p = Vec2(u, v) * static_cast<float>(side);
        const IVec2 centre(p);
        float distance = 1;
        int support = 0;
        for (int y = centre.y - 1; y <= centre.y + 1; ++y) {
            for (int x = centre.x - 1; x <= centre.x + 1; ++x) {
                const auto* mask = &sample;
                if (x < 0 || x >= side || y < 0 || y >= side) {
                    const int dx = x < 0 ? -1 : x >= side ? 1 : 0;
                    const int dy = y < 0 ? 1 : y >= side ? -1 : 0;
                    const auto neighbour = m_cells.find({xy.x + dx, xy.y + dy});
                    if (neighbour == m_cells.end())
                        continue;
                    mask = &m_samples[neighbour->second.sample];
                }
                if (green((*mask)[((y + side) % side) * side + (x + side) % side])) {
                    ++support;
                    continue;
                }
                const auto d = glm::max(glm::abs(p - Vec2(x + .5f, y + .5f)) - Vec2(.5f), Vec2(0));
                distance = std::min(distance, glm::dot(d, d));
            }
        }
        return support < 4 ? 0.f : std::sqrt(distance);
    };
    Vec3 grass(0);
    int plants = 0;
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
        const float height = elevation(z, u, v);
        const Vec3 at((static_cast<float>(xy.x) + u) * kSize, (static_cast<float>(xy.y) + 1 - v) * kSize,
                      height);
        if (green(c)) {
            grass += Vec3(c.r, c.g, c.b);
            ++plants;
            tuft(out, random, at, z, {u, v}, margin(u, v));
        } else if (dirt(c)) {
            ground += Vec3(c.r, c.g, c.b);
            ++samples;
            if (random.next() < 0.12f)
                pebble(out, random, at, z, u - v);
        }
    }
    if (!out.indices.empty()) {
        out.picture = palette(ground / static_cast<float>(std::max(samples, 1)),
                              grass / static_cast<float>(std::max(plants, 1)));
    }
    return out;
}
} // namespace mm6r::assets
