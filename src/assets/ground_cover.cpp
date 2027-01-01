#include "mm6r/assets/ground_cover.h"

#include "mm6r/data/odm.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numeric>
#include <optional>
#include <string_view>
#include <utility>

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

// The numbers up to `count` in a random order. However many are taken from its
// head, they are spread over the whole.
std::vector<u32> shuffled(u32 count, Scatter& random) {
    std::vector<u32> order(count);
    std::iota(order.begin(), order.end(), 0u);
    for (u32 left = count; left > 1; --left) {
        const auto pick = static_cast<u32>(random.next() * static_cast<float>(left));
        std::swap(order[left - 1], order[std::min(pick, left - 1)]);
    }
    return order;
}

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

// The mean of what is green in a cell, if anything is.
std::optional<Vec3> sward(std::span<const core::Rgba8> sample) {
    Vec3 sum(0);
    int count = 0;
    for (const auto c : sample) {
        if (green(c)) {
            sum += Vec3(c.r, c.g, c.b);
            ++count;
        }
    }
    return count ? std::optional(sum / static_cast<float>(count)) : std::nullopt;
}

// Broad leaves grow in colonies. This field crosses cell boundaries;
// its slow variation also groups the taller, more mature blades.
float vigourAt(Vec2 root) {
    return .5f + .26f * std::sin(root.x * .031f + root.y * .016f) +
           .24f * std::sin(root.y * .029f - root.x * .024f);
}

// Both the blade and its foot can straddle the NW-SE terrain diagonal.
float elevation(Vec4 z, float u, float v) {
    return u >= v ? (1 - u) * z.x + (u - v) * z.y + v * z.z : (1 - v) * z.x + (v - u) * z.w + u * z.z;
}

// Join two pairs of vertices, sharing the entire cross section at the bend.
void band(ModelPart& out, u32 a, u32 b) {
    out.indices.insert(out.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
}

void shoot(ModelPart& out, Vec3 p, Vec3 normal, Vec2 uv) {
    out.positions.push_back(p);
    out.normals.push_back(glm::normalize(normal));
    out.uvs.push_back(uv);
}

// A V section keeps the stem visible even from the edge of either face.
// Five blades pay for the folded stalk (8 triangles), throat (3) and ear (4).
void seedHead(ModelPart& out, Vec3 root, float angle, float age, float vigour) {
    const Vec2 lean(std::cos(angle), std::sin(angle)), side(-lean.y, lean.x);
    const float height = 27 + 4 * age + 2 * vigour;
    const float neck = 3 + 2 * age;
    const float drop = 2.3f + 4 * (1 - vigour) + 1.6f * age;
    const auto n = static_cast<u32>(out.positions.size());
    const auto stem = [&](float d, float h, float radius, Vec2 uv) {
        for (float s : {-1.f, 0.f, 1.f}) {
            const auto offset = side * s - lean * (1.4f * (1 - s * s));
            shoot(out, root + Vec3(lean * d + offset * radius, h), Vec3(offset * .32f, 1), uv);
        }
    };
    stem(0, -1.25f, .33f, {.29f, .75f});
    stem(.22f * neck, height - 6.25f, .28f, {.22f, .33f});
    stem(.65f * neck, height - 1.74f, .30f, {.255f, .25f});
    for (u32 i : {n, n + 1, n + 3, n + 4})
        band(out, i, i + 3);

    // Keep the fold up to the shoulder. Beyond it the ribbon rolls over
    // the crest and descends with the same wind exposure as the throat.
    const auto ear = [&](float d, float h, float width, float roll, float u) {
        const auto centre = root + Vec3(lean * (neck + d), height + h);
        const auto axis = glm::normalize(Vec3(side * .93f + lean * roll, .72f));
        for (float s : {-1.f, 1.f})
            shoot(out, centre + axis * (width * s), Vec3(lean * (.62f * roll) + side * (.23f * s), 1),
                  {u, .25f});
    };
    ear(.83f, 0, .40f, -.19f, .405f);
    ear(4, -.21f * drop, .50f, .41f, .495f);
    ear(6 + 2.4f * vigour, -drop, .038f, .72f, .37f);
    out.indices.insert(out.indices.end(), {n + 6, n + 7, n + 9, n + 7, n + 10, n + 9, n + 7, n + 8, n + 10});
    band(out, n + 9, n + 11);
    band(out, n + 11, n + 13);
}

void tuft(ModelPart& out, Scatter& random, Vec3 root, Vec4 z, Vec2 uv, float margin, bool meadow) {
    float angle = random.next() * 6.283185f;
    const float age = random.next();
    const float vigour = vigourAt(Vec2(root));
    const bool rosette = vigour > .48f && age < .31f;
    const float size = (.60f + .46f * vigour) * (.24f + .76f * margin * margin);
    int leaves = rosette ? 5 : 3 + static_cast<int>(4.9f * margin * (.42f + .58f * vigour));
    const auto at = [&](Vec2 delta, float lift) {
        const float h = elevation(z, uv.x + delta.x / kSize, uv.y - delta.y / kSize);
        return Vec3(root.x + delta.x, root.y + delta.y, h + lift);
    };
    // A slower wave selects small colonies inside the lushest swaths.
    // Keep even a fully bent head inside its own cell at a missing neighbour.
    if (meadow && age > .55f && margin > .97f && std::min({uv.x, uv.y, 1 - uv.x, 1 - uv.y}) * kSize > 32 &&
        vigour > .72f + .18f * std::sin(root.x * .013f + root.y * .009f)) {
        seedHead(out, root, angle, age, vigour);
        leaves -= 5;
    }
    // On open meadow, trade five flat blades for three longer arcs, or
    // five cupped leaves for four. Only the buried root is a single vertex.
    const auto foot = static_cast<u32>(out.positions.size());
    int arches = 0;
    if (meadow && margin >= .10f) {
        if (rosette) {
            leaves = 4;
            arches = 4;
        } else if (leaves >= 5) {
            leaves -= 2;
            arches = 3;
        }
        shoot(out, at(Vec2(0), -1), Vec3(0, 0, 1), {.32f, .75f});
    }
    for (int i = 0; i < 7; ++i) {
        // Preserve the scatter sequence even at a clipped verge.
        const float turn = random.next(), reach = random.next(), length = random.next(), tint = random.next();
        if (i >= leaves || margin < .10f)
            continue;
        angle += 2.15f + .51f * turn;
        const Vec2 lean(std::cos(angle), std::sin(angle)), wide(-lean.y, lean.x);
        const float u = .125f + .25f * (.57f * (1 - vigour) + .43f * tint);
        const auto n = static_cast<u32>(out.positions.size());
        if (meadow) {
            const bool arch = i < arches;
            const float h = rosette ? (5 + 5 * length) * size
                                    : (9 + age * 16) * size * (.64f + .43f * length) * (arch ? 1 : .73f);
            const float distance = (rosette ? 8 + 6 * reach : 4 + 8 * reach) * margin;
            const float width = (rosette ? .97f + .54f * length : .69f + .45f * length) * margin;
            const float wind = rosette ? .36f : .50f - .24f * std::max(0.f, .84f - size);
            const auto pair = [&](float along, float lift, float radius, float tilt, float exposure) {
                const auto centre =
                    lean * (distance * along) + wide * ((turn - .5f) * along * along * margin);
                for (float s : {-1.f, 1.f}) {
                    const auto p = centre + wide * (radius * width * s);
                    shoot(out, at(p, h * lift), Vec3(lean * tilt + wide * (.24f * s), 1),
                          {u, .75f - wind * exposure});
                }
            };
            if (arch)
                pair(.18f, .53f, .76f, -.63f, .38f);
            pair(arch ? .54f : .31f, arch ? .84f : .68f, arch ? 1.f : .74f, -.18f, arch ? .80f : .57f);
            pair(1, rosette ? .92f - .29f * reach : 1.00f - .16f * reach, .045f, .40f, 1);
            out.indices.insert(out.indices.end(), {foot, n + 1, n});
            band(out, n, n + 2);
            if (arch)
                band(out, n + 2, n + 4);
            continue;
        }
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

MeadowCells::MeadowCells(const data::OdmMap& map, std::span<const data::TileDesc> tiles) {
    for (std::size_t i = 0; i < std::min({m_open.size(), map.tiles.size(), map.attributes.size()}); ++i) {
        const auto index = data::terrainTileIndex(map, map.tiles[i]);
        if (index >= tiles.size() || map.attributes[i] != 0)
            continue;
        const auto& tile = tiles[index];
        // Plain grass is set 0, tropical grass set 8. Road set 25 also
        // names troptyl, and must stay clear even with identical pixels.
        m_open[i] = !tile.attributes && (tile.tileSet == 0 || tile.tileSet == 8);
    }
    // A model may lay a floor or a pond over otherwise green terrain.
    constexpr int side = data::kOdmCells;
    for (const auto& model : map.models) {
        int west = side, east = -1, north = side, south = -1;
        for (const auto& p : model.vertices) {
            const auto xy = GroundCover::cell(Vec3(p[0], p[1], 0));
            const int col = side / 2 + xy.x, row = side / 2 - 1 - xy.y;
            west = std::min(west, col);
            east = std::max(east, col);
            north = std::min(north, row);
            south = std::max(south, row);
        }
        for (int r = std::max(0, north); r <= std::min(side - 1, south); ++r)
            for (int c = std::max(0, west); c <= std::min(side - 1, east); ++c)
                m_open.reset(static_cast<std::size_t>(r * side + c));
    }
}

bool MeadowCells::contains(IVec2 cell) const {
    constexpr int side = data::kOdmCells;
    const int col = side / 2 + cell.x, row = side / 2 - 1 - cell.y;
    return col >= 0 && row >= 0 && col < side - 1 && row < side - 1 &&
           m_open.test(static_cast<std::size_t>(row * side + col));
}

IVec2 GroundCover::cell(Vec3 eye) {
    return {static_cast<int>(std::floor(eye.x / kSize)), static_cast<int>(std::floor(eye.y / kSize))};
}

void GroundCover::add(const MeshBatch& batch, const core::Image& tile, const MeadowCells* meadow) {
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
    // The full picture matters: a painted track or puddle may fall
    // between the centres of the 16 by 16 sample.
    const auto named = [&](std::string_view key) {
        return std::ranges::equal(batch.texture, key,
                                  [](unsigned char c, char k) { return std::tolower(c) == k; });
    };
    const bool grassland =
        meadow && batch.animation.empty() && (named("grastyl") || named("troptyl")) && tile.width() == 128 &&
        tile.height() == 128 &&
        std::ranges::all_of(tile.pixels(), [](auto p) { return p.a == 255 && p.g >= p.r && p.g > p.b + 10; });
    const auto& vertices = batch.vertices;
    for (std::size_t i = 0; i + 3 < vertices.size(); i += 4) {
        const auto& sw = vertices[i + 3];
        const Vec4 z(vertices[i].z, vertices[i + 1].z, vertices[i + 2].z, sw.z);
        const float rise = std::max({z.x, z.y, z.z, z.w}) - std::min({z.x, z.y, z.z, z.w});
        if (rise > 0.5f * kSize) {
            continue;
        }
        const auto xy = cell({sw.x, sw.y, 0});
        // The shader sinks the last ring by 40 units. Allow for the
        // slope beneath the wind-blown tip of a 34.25-unit stem.
        const bool open = grassland && rise <= .125f * kSize && meadow->contains(xy);
        m_cells[{xy.x, xy.y}] = {z, m_samples.size() - 1, open};
    }
}

IVec2 GroundCover::block(Vec3 eye) {
    return cell(eye / static_cast<float>(kBlock));
}

// A narrow fringe inside the meadow, in sample widths. Continue it
// over cell seams, but never seed a bare square from its neighbour.
float GroundCover::margin(IVec2 xy, std::size_t sample, float u, float v) const {
    constexpr int side = kSide;
    const Vec2 p = Vec2(u, v) * static_cast<float>(side);
    const IVec2 centre(p);
    float distance = 1;
    int support = 0;
    for (int y = centre.y - 1; y <= centre.y + 1; ++y) {
        for (int x = centre.x - 1; x <= centre.x + 1; ++x) {
            const auto* mask = &m_samples[sample];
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
}

// One ring of low blades. The sward thins out with the distance instead of
// ending along a line: every root sinks at a distance of its own.
struct GroundCover::Pasture {
    u32 salt;
    u32 rows;    // roots a side of a cell
    u32 leaves;  // blades from one root
    float dense; // up to this distance every root stands
    Vec2 reach;  // and between these two the last of them go
    Vec2 width;  // of a blade which goes first and of one which stays longest
    Vec2 height; // of the lowest and the tallest
};

CoverPart GroundCover::turf(IVec2 xy) const {
    return pasture(xy, {.salt = 0,
                        .rows = 40,
                        .leaves = 3,
                        .dense = 440,
                        .reach = {800, 1000},
                        .width = {1.05f, 1.55f},
                        .height = {6, 14}});
}

CoverPart GroundCover::lawn(IVec2 xy) const {
    return pasture(xy, {.salt = 0x51ed270bu,
                        .rows = 72,
                        .leaves = 4,
                        .dense = 150,
                        .reach = {380, 500},
                        .width = {.72f, 1.2f},
                        .height = {5.5f, 13.5f}});
}

CoverPart GroundCover::pasture(IVec2 xy, const Pasture& kind) const {
    CoverPart out;
    const auto found = m_cells.find({xy.x, xy.y});
    if (found == m_cells.end())
        return out;
    const auto& tile = found->second;
    const auto& sample = m_samples[tile.sample];
    const auto colour = sward(sample);
    if (!colour)
        return out;
    Scatter random{(static_cast<u32>(xy.x) * 0xc2b2ae35u ^ static_cast<u32>(xy.y) * 0x27d4eb2fu) + kind.salt};
    const auto order = shuffled(kind.rows * kind.rows, random);
    const auto count = order.size(), vertices = count * (1 + 2 * std::size_t{kind.leaves});
    out.positions.reserve(vertices);
    out.normals.reserve(vertices);
    out.uvs.reserve(vertices);
    out.reach.reserve(vertices);
    out.indices.reserve(count * 3 * kind.leaves);
    const auto rows = static_cast<float>(kind.rows), leaves = static_cast<float>(kind.leaves);
    // The share of the roots that is left where the last of them start to go.
    const float last = kind.dense / kind.reach.x;
    for (std::size_t i = 0; i < count; ++i) {
        const float rank = (static_cast<float>(i) + .5f) / static_cast<float>(count);
        const float reach =
            rank < last ? std::lerp(kind.reach.y, kind.reach.x, rank / last) : kind.dense / rank;
        const float u = (static_cast<float>(order[i] % kind.rows) + .04f + .92f * random.next()) / rows;
        const float v = (static_cast<float>(order[i] / kind.rows) + .04f + .92f * random.next()) / rows;
        const float turn = random.next();
        const auto c = sample[static_cast<u32>(v * kSide) * kSide + static_cast<u32>(u * kSide)];
        const float share = green(c) ? margin(xy, tile.sample, u, v) : 0.f;
        const bool grows = share >= .10f;
        const Vec2 root((static_cast<float>(xy.x) + u) * kSize, (static_cast<float>(xy.y) + 1 - v) * kSize);
        const auto at = [&](Vec2 delta, float lift) {
            return Vec3(root + delta,
                        elevation(tile.heights, u + delta.x / kSize, v - delta.y / kSize) + lift);
        };
        const float vigour = vigourAt(root);
        // Narrow leaves part from one buried point. Each is a single triangle,
        // widest past its middle and bowed towards the tip. What is seen from
        // afar is a little broader, or it would fall between the pixels.
        const auto foot = static_cast<u32>(out.positions.size());
        if (grows)
            shoot(out, at(Vec2(0), -1), Vec3(0, 0, 1), {.25f, .75f});
        for (u32 j = 0; j < kind.leaves; ++j) {
            // Keep the sequence the same over a clipped verge.
            const float bend = random.next(), length = random.next(), tint = random.next();
            if (!grows)
                continue;
            const float angle = 6.283185f * (turn + (static_cast<float>(j) + .7f * bend) / leaves);
            const Vec2 lean(std::cos(angle), std::sin(angle)), wide(-lean.y, lean.x);
            const float size = .35f + .65f * share;
            const float height =
                std::lerp(kind.height.x, kind.height.y, length * (.45f + .55f * vigour)) * size;
            const float width =
                std::lerp(kind.width.y, kind.width.x, std::sqrt(rank)) * (.78f + .44f * length) * size;
            const float bow = height * (.20f + .50f * bend);
            // A few blades have dried, more of them where the grass is poor.
            const float blade = tint > .91f + .08f * vigour ? .49f : .125f + .25f * tint;
            shoot(out, at(lean * (.36f * bow) + wide * width, .58f * height),
                  Vec3(wide * .36f - lean * .22f, 1), {blade, .50f});
            shoot(out, at(lean * bow, height), Vec3(lean * .50f, 1), {blade, .27f});
            out.indices.insert(out.indices.end(), {foot, foot + 1 + 2 * j, foot + 2 + 2 * j});
        }
        out.reach.resize(out.positions.size(), reach);
    }
    if (!out.indices.empty()) {
        out.picture = palette(Vec3(0), *colour);
        // No stones stand in the grass. Their half holds the dry blades.
        const auto straw = glm::min(.40f * *colour + Vec3(150, 120, 50), Vec3(255));
        for (u32 row = 0; row < 2; ++row) {
            const auto shade = straw * (row == 0 ? 1.f : .55f);
            out.picture.at(2, row) = {static_cast<u8>(shade.r), static_cast<u8>(shade.g),
                                      static_cast<u8>(shade.b), 255};
        }
    }
    return out;
}

ModelPart GroundCover::distant(IVec2 square) const {
    ModelPart out;
    constexpr int kRows = 10;
    constexpr int kCells = kBlock * kBlock;
    core::Image picture(4 * kCells, 2);
    for (int slot = 0; slot < kCells; ++slot) {
        const IVec2 xy = square * kBlock + IVec2(slot % kBlock, slot / kBlock);
        const auto found = m_cells.find({xy.x, xy.y});
        if (found == m_cells.end())
            continue;
        const auto& tile = found->second;
        const auto& sample = m_samples[tile.sample];
        const auto colour = sward(sample);
        if (!colour)
            continue;
        // Seen from above and afar, the next clump hides most of a dark
        // root. Lift it, or the ring would read as specks on the meadow.
        const auto shades = palette(Vec3(0), *colour);
        for (u32 x = 0; x < 4; ++x) {
            const auto tip = shades.at(x, 0), root = shades.at(x, 1);
            const auto lift = [](u8 dark, u8 light) { return static_cast<u8>((3 * dark + 2 * light) / 5); };
            picture.at(4 * static_cast<u32>(slot) + x, 0) = tip;
            picture.at(4 * static_cast<u32>(slot) + x, 1) = {lift(root.r, tip.r), lift(root.g, tip.g),
                                                             lift(root.b, tip.b), 255};
        }
        Scatter random{static_cast<u32>(xy.x) * 0x165667b1u ^ static_cast<u32>(xy.y) * 0x9e3779b9u};
        for (int i = 0; i < kRows * kRows; ++i) {
            const float u = (static_cast<float>(i % kRows) + .10f + .80f * random.next()) / kRows;
            const float v = (static_cast<float>(i / kRows) + .10f + .80f * random.next()) / kRows;
            const float turn = random.next(), age = random.next();
            const auto c = sample[static_cast<u32>(v * kSide) * kSide + static_cast<u32>(u * kSide)];
            const float share = green(c) ? margin(xy, tile.sample, u, v) : 0.f;
            const Vec2 root((static_cast<float>(xy.x) + u) * kSize,
                            (static_cast<float>(xy.y) + 1 - v) * kSize);
            const auto at = [&](Vec2 delta, float lift) {
                return Vec3(root + delta,
                            elevation(tile.heights, u + delta.x / kSize, v - delta.y / kSize) + lift);
            };
            // The same lush and poor swaths as among the tufts.
            const float size = (.62f + .46f * vigourAt(root)) * (.30f + .70f * share);
            for (int j = 0; j < 3; ++j) {
                const float reach = random.next(), length = random.next(), tint = random.next();
                if (share < .25f)
                    continue;
                const float angle = 6.283185f * (turn + (static_cast<float>(j) + .5f * reach) / 3);
                const Vec2 lean(std::cos(angle), std::sin(angle)), wide(-lean.y, lean.x);
                const float half = (2.5f + 1.7f * length) * size;
                const float height = (12 + 5 * age + 5 * length) * size;
                const Vec2 shade((static_cast<float>(slot) + .125f + .25f * tint) / kCells, .75f);
                const auto n = static_cast<u32>(out.positions.size());
                const Vec3 normal(lean * .47f, 1);
                shoot(out, at(lean * 1.9f - wide * half, -2.5f), normal - Vec3(wide * .24f, 0), shade);
                shoot(out, at(lean * 1.9f + wide * half, -2.5f), normal + Vec3(wide * .24f, 0), shade);
                shoot(out, at(lean * ((3.6f + 5.4f * reach) * size), height), Vec3(lean * .28f, 1),
                      {shade.x, .25f});
                out.indices.insert(out.indices.end(), {n, n + 1, n + 2});
            }
        }
    }
    if (!out.indices.empty())
        out.picture = std::move(picture);
    return out;
}

ModelPart GroundCover::patch(IVec2 xy) const {
    ModelPart out;
    const auto found = m_cells.find({xy.x, xy.y});
    if (found == m_cells.end())
        return out;
    const auto& tile = found->second;
    Scatter random{static_cast<u32>(xy.x) * 0x9e3779b9u ^ static_cast<u32>(xy.y) * 0x85ebca6bu};
    const auto& sample = m_samples[tile.sample];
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
            tuft(out, random, at, z, {u, v}, margin(xy, tile.sample, u, v), tile.meadow);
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
        // No stones on pure grass. Blend straw with the green tip colour
        // across their shared texel boundary, still below the wind cutoff.
        if (tile.meadow)
            out.picture.at(2, 0) = {179, 149, 82, 255};
    }
    return out;
}
} // namespace mm6r::assets
