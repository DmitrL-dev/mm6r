#include "mm6r/assets/entryway.h"

#include "mm6r/assets/surface.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace mm6r::assets {
namespace {

// Read within one atlas tile. The two-texel inset keeps an adjacent tile
// out of the edge, even when an artist supplies a canvas of odd dimensions.
Vec3 tile(const core::Image& image, u32 column, u32 row, float u, float v, Vec3 fallback) {
    if (std::min(image.width(), image.height()) < 32)
        return fallback;
    const auto at = [](u32 size, u32 cell, float t) {
        return static_cast<u32>(cell * (0.5f * size) + 2 + std::clamp(t, 0.0f, 1.0f) * (0.5f * size - 5));
    };
    const auto p = image.at(at(image.width(), column, u), at(image.height(), row, v));
    return {p.r, p.g, p.b};
}

// Bilinear within one painted quadrant. The neighbouring tile can be a
// completely different material, even at the very last sample of a board.
Vec3 swatch(const core::Image& image, u32 column, u32 row, float u, float v) {
    const float s = column * (image.width() * .5f) + 2 + u * (image.width() * .5f - 5);
    const float t = row * (image.height() * .5f) + 2 + v * (image.height() * .5f - 5);
    const auto x = static_cast<u32>(s), y = static_cast<u32>(t);
    const auto sample = [&](u32 i, u32 j) {
        const auto p = image.at(i, j);
        return Vec3(p.r, p.g, p.b);
    };
    return glm::mix(glm::mix(sample(x, y), sample(x + 1, y), s - x),
                    glm::mix(sample(x, y + 1), sample(x + 1, y + 1), s - x), t - y);
}

struct FinishSample {
    Vec3 colour;
    float relief, roughness;
};

float mirror(float t) {
    return 1 - std::abs(2 * glm::fract(t) - 1);
}

FinishSample plaster(const ArchitectureArt& art, float u, float v, bool back) {
    // A lime wash softens the dark specks. Let the trowel marks affect
    // colour, and the smaller pores break the light on the surface.
    const auto wash = swatch(art.street, 1, 1, back ? u : mirror(u + .12f), back ? v : mirror(v + .37f));
    const auto fine = swatch(art.detail, 1, 1, mirror(u + .35f), mirror(v + .09f));
    const Vec3 lime(211, 186, 150);
    const auto rgb = lime + .45f * (wash - lime) + .26f * (fine - Vec3(222, 201, 169));
    const float pore = std::clamp((fine.g - 201) / 65, -1.f, 1.f);
    return {rgb * (back ? .79f : 1.f), .055f * pore, .86f - .05f * pore};
}

FinishSample wood(const ArchitectureArt& art, float along, float across, RoomFinish finish) {
    // Cut different lengths from the same stock. Blend the last part of
    // each strip back into its start at the repeat along the grain.
    const bool siding = finish == RoomFinish::Oak;
    const bool overhead = finish == RoomFinish::Ceiling; // boards 32 wide, brown with smoke
    const bool joined = siding || overhead || finish == RoomFinish::Board;
    const float count = siding ? 14.f : overhead ? 8.f : 12.f;
    const float course = across * count + .23f;
    const float plank = joined && course < count ? std::floor(course) : 0.f;
    const float t = glm::fract(along + plank * .381966f);
    const float depth = joined ? .04f + glm::fract(plank * .723f) * .78f + .15f * glm::fract(course)
                               : .06f + .88f * mirror(across + .13f);
    const auto stock = [&](float s) { return swatch(art.quarry, 0, 1, s, depth); };
    Vec3 rgb = stock(.91f * t);
    if (t < .09f)
        rgb = glm::mix(stock(.91f + t), rgb, glm::smoothstep(0.f, .09f, t));
    const float fibre = std::clamp((rgb.g - 102) * .021f, -1.f, 1.f);
    const float edge = std::min(glm::fract(course), 1 - glm::fract(course));
    const float joint = joined ? 1 - glm::smoothstep(.005f, .045f, edge) : 0.f;
    const float stain = .95f + .1f * glm::fract(plank * .53f);
    const Vec3 tint = siding     ? Vec3(.84f, .64f, .51f)
                      : overhead ? Vec3(.71f, .59f, .49f)
                                 : Vec3(.99f, .89f, .77f);
    const float wear = finish == RoomFinish::Board ? .59f : .71f;
    return {(Vec3(133, 104, 81) * .24f + rgb * .76f) * tint * stain * (1 - .52f * joint),
            fibre * .043f - joint * .32f, wear - fibre * .048f + joint * .14f};
}

// Laid boards, eight to the repeat, with nailed ends that never line up
// across two of them. Feet polish the middle of a board and round its edges.
FinishSample floorBoards(const ArchitectureArt& art, float u, float v) {
    constexpr float width = 32;
    const float course = std::floor(v * 8);
    const float across = (v * 8 - course - .5f) * width;
    // A course is one whole length or two, from a start of its own.
    const float along = 256 * glm::fract(u - glm::fract(course * .618034f + .11f));
    const float cut = glm::fract(course * .381966f + .3f) < .5f ? 256.f : 152.f;
    const bool second = along >= cut;
    const float at = second ? along - cut : along, length = second ? 256 - cut : cut;
    const float board = 2 * course + (second ? 1.f : 0.f);
    const float end = std::min(at, length - at);
    const float edge = std::min(end, .5f * width - std::abs(across));

    const float s = .03f + .94f * at / 256;
    const float depth = .04f + .74f * glm::fract(board * .723f) + .17f * (across / width + .5f);
    const auto rgb = swatch(art.quarry, 0, 1, glm::fract(board * .53f) < .5f ? s : 1 - s, depth);
    const float fibre = std::clamp((rgb.g - 102) * .021f, -1.f, 1.f);
    const float gap = 1 - glm::smoothstep(.25f, 1.1f, edge);
    const float nail = 1 - glm::smoothstep(.9f, 1.5f, glm::length(Vec2(end - 7, std::abs(across) - 9)));
    const float worn = glm::smoothstep(0.f, 11.f, edge) * (.7f + .3f * glm::fract(board * .37f));
    const Vec3 tint = Vec3(.95f, .82f, .69f) * (.86f + .22f * glm::fract(board * .27f + .4f));
    return {(Vec3(133, 104, 81) * .24f + rgb * .76f) * tint * (1 + .11f * worn) * (1 - .64f * gap) *
                (1 - .55f * nail),
            fibre * .04f - .45f * gap - .12f * (1 - glm::smoothstep(0.f, 3.5f, edge)) - .1f * nail,
            .66f - .14f * worn - .035f * fibre + .16f * gap - .06f * nail};
}

// Faces inside four painted limestone blocks, away from their mortar.
constexpr std::array<Vec2, 4> kCuts{{{.43f, .20f}, {.10f, .395f}, {.37f, .59f}, {.14f, .80f}}};

// Dressed blocks in half bond, 32 high, or the broader and paler courses of
// a vault. Each is cut from another face, a little hollow at its edges.
FinishSample ashlar(const ArchitectureArt& art, float u, float v, bool web) {
    const float high = web ? 64.f : 32.f, wide = 2 * high;
    const float y = v * 256 / high, row = std::floor(y);
    const float x = u * 256 / wide + (static_cast<int>(row) % 2 ? .5f : 0.f);
    const float block = 7 * row + glm::mod(std::floor(x), 256 / wide);
    const Vec2 in(glm::fract(x), glm::fract(y));
    const bool turn = glm::fract(block * .618034f) < .5f;
    const auto cut = kCuts[static_cast<std::size_t>(block) % kCuts.size()] +
                     Vec2(.24f, .12f) * Vec2(turn ? 1 - in.x : in.x, in.y);
    const auto stone = swatch(art.quarry, 1, 0, cut.x, cut.y);
    const float pore = std::clamp((stone.g - 159) / 42, -1.f, 1.f);
    const float edge = std::min(wide * std::min(in.x, 1 - in.x), high * std::min(in.y, 1 - in.y));
    const float joint = 1 - glm::smoothstep(.5f, 1.7f, edge + .35f * pore);
    const float arris = 1 - glm::smoothstep(0.f, 2.2f, std::abs(edge - 2.6f));
    const float tone = (web ? .95f : .88f) + (web ? .10f : .22f) * glm::fract(block * .381966f + .2f);
    const auto cast = glm::mix(Vec3(1.04f, 1, .94f), Vec3(.97f, 1, 1.03f), glm::fract(block * .27f));
    const Vec3 pale = web ? Vec3(169, 161, 146) : Vec3(138, 130, 119);
    const Vec3 body = pale + .6f * (stone - Vec3(166, 159, 148));
    const Vec3 mortar = web ? Vec3(137, 129, 115) : Vec3(92, 85, 76);
    const Vec2 rim = glm::abs(in * 2.f - 1.f);
    const float hollow = std::pow(std::max(rim.x, rim.y), 6.f);
    return {glm::mix(body * tone * cast + 9 * arris, mortar, joint * (web ? .7f : .9f)),
            .1f * pore - (web ? .3f : .55f) * joint - (web ? .05f : .3f) * hollow,
            .80f - .05f * pore + .07f * joint};
}

// The centre strip spans x = -128..128. BLV floors use U = x, V = -y,
// so the axis of the procession is the wrap, not the middle of the tile.
Vec3 courtStone(const ArchitectureArt& art, float x, float y, float grain, bool court) {
    // Half-bond the courses and turn every other block.
    const auto row = static_cast<u32>(y / 64);
    const float course = (x + (row % 2 ? 0 : 64)) / 128;
    const bool turn = static_cast<u32>(course) % 2;
    const float u = glm::fract(course), v = glm::fract(y / 64);
    const Vec2 face = kCuts[(row + (turn ? 2 : 0)) % 4] + Vec2(.44f * u, .12f * (turn ? 1 - v : v));
    const auto stone = tile(art.quarry, 1, 0, face.x, face.y, Vec3(166, 159, 148) + grain);
    const float pore = std::clamp((stone.g - 159) * .60f + grain * .45f, -38.f, 38.f);
    const float edge = std::min(128 * std::min(u, 1 - u), 64 * std::min(v, 1 - v)) + .012f * pore;
    const float joint = 1 - glm::smoothstep(.3f, 1.75f, edge);
    const float lip = 1 - glm::smoothstep(0.f, 1.35f, std::abs(edge - 2));
    const float axis = std::min(x, 256 - x);
    // Repeated footfall polishes the pores and softens the lips of the
    // blocks. The last eight texels at both sides match the side aisles.
    const float wear = court ? 1 - glm::smoothstep(17.f, 66.f, axis + pore * .24f) : 0.f;
    const float shade = (turn ? 4.f : -4.f) + (row % 3) * 3.f;
    Vec3 colour = Vec3(132, 126, 118) + shade + .22f * (stone - Vec3(166, 159, 148));
    colour += pore * (.84f - .49f * wear) + lip * (15 - 9 * wear) + 13 * wear;
    colour *= 1 - (.51f - .15f * wear) * joint;
    // The dark square plugs sit in clipped corners, including the
    // shared edge where the side flags meet the inlaid strip.
    const float plug =
        std::abs(glm::fract(x / 128) - .5f) * 128 + std::abs(glm::fract(y / 128 + .5f) - .5f) * 128;
    if (plug < 9)
        return (plug > 7 ? Vec3(72, 65, 58) : Vec3(83, 90, 89)) + .7f * pore;
    if (!court || axis > 120)
        return colour;

    const Vec3 blue(42, 77, 83), red(137, 63, 48), brass(185, 148, 83), ivory(192, 178, 145);
    const Vec3 slate(59, 61, 63);
    // Double fillets enclose alternating garnet and ivory lozenges.
    const float band = std::abs(axis - 100);
    if (band < 18) {
        const float along = std::abs(glm::fract(y / 32) - .5f) * 32;
        const float gem = band + .80f * along;
        const bool pale = static_cast<u32>(y / 32) % 2;
        const auto lozenge = gem > 10 ? blue : gem > 8 ? brass : pale ? ivory : red;
        const auto inset = band > 16 ? slate : band > 13 ? brass : band > 11 ? slate : lozenge;
        return inset + .75f * pore - 12 * joint;
    }
    const float link = axis + std::min(y, 256 - y);
    if (link < 18)
        return (link > 16 ? slate : link > 13 ? brass : link > 7 ? blue : red) + .52f * pore;
    // Fold an octagonal compass at its axes and diagonals. Alternate
    // pale and amber rays around a garnet heart.
    const float a = std::max(axis, std::abs(y - 128)), b = std::min(axis, std::abs(y - 128));
    const float diagonal = .707107f * (a + b);
    const float rim = std::max(a, diagonal);
    if (rim >= 48)
        return colour;
    const float ray = std::min(a + 1.7f * b, diagonal + 1.20208f * (a - b));
    const Vec3 facet = a > diagonal ? ivory : brass;
    const auto star = ray < 35 ? facet : ray < 38 ? slate : blue;
    const auto heart = a + b < 9 ? red : a + b < 13 ? brass : star;
    const auto inset = rim > 46 ? slate : rim > 43 ? brass : rim > 40 ? slate : heart;
    return glm::mix(inset, colour, wear * .19f) + .42f * pore;
}

// The flags and the inlaid strip of a court keep the pattern of their
// ordinary pictures. The joints sink, and the inlay is polished.
FinishSample paving(const ArchitectureArt& art, float u, float v, bool court) {
    const float x = 256 * u, y = 256 * v;
    const auto colour = courtStone(art, x, y, 0, court);
    const float along = glm::fract(x / 128 + (static_cast<u32>(y / 64) % 2 ? 0.f : .5f));
    const float down = glm::fract(y / 64);
    const float edge = std::min(128 * std::min(along, 1 - along), 64 * std::min(down, 1 - down));
    const bool inlaid = court && std::min(x, 256 - x) <= 120;
    const float joint = inlaid ? 0.f : 1 - glm::smoothstep(.3f, 1.75f, edge);
    const float pore = std::clamp((colour.g - 128) / 60, -1.f, 1.f);
    return {colour, .05f * pore - .42f * joint, (inlaid ? .5f : .62f) - .04f * pore + .12f * joint};
}

FinishSample roomSample(RoomFinish finish, const ArchitectureArt& art, float u, float v) {
    using enum RoomFinish;
    if (finish == Plaster)
        return plaster(art, u, v, false);
    if (finish == Floor)
        return floorBoards(art, u, v);
    if (finish == Stone || finish == Vault)
        return ashlar(art, u, v, finish == Vault);
    if (finish == Flags || finish == Court)
        return paving(art, u, v, finish == Court);
    if (finish == Back) {
        const float side = std::min(u, 1 - u), rail = std::min(v, 1 - v);
        const float edge = std::min(side, rail) - .09f;
        const bool frame = edge < 0;
        auto p = frame ? wood(art, rail < side ? u : v, rail < side ? v : u, Beam) : plaster(art, u, v, true);
        p.colour *= (frame ? .71f : 1.f) * (.74f + .26f * glm::smoothstep(0.f, .012f, std::abs(edge)));
        p.relief += .48f * (1 - glm::smoothstep(-.008f, 0.f, edge));
        return p;
    }
    if (finish == End) {
        // Cross-cut ends of the shelves and sill show arcs of growth rings.
        const auto pores = swatch(art.quarry, 0, 1, mirror(u), mirror(v));
        const auto radius = glm::length(Vec2(mirror(u + .17f), mirror(v + .36f) * 1.6f));
        const float ring = std::sin(181 * radius + .018f * pores.g);
        return {Vec3(124, 92, 65) + .27f * (pores - Vec3(132, 102, 81)) + 12 * ring, .036f * ring,
                .78f - .045f * ring};
    }
    return finish == Beam ? wood(art, v, u, finish) : wood(art, u, v, finish);
}

// Twelve lancets around a gilded rosette, with a second course of small
// roundels in the spandrels. Distances are in units of the window radius.
Vec3 roseGlass(Vec2 point, float grain) {
    const float r = glm::length(point);
    constexpr float step = std::numbers::pi_v<float> / 6;
    const float angle = std::atan2(point.y, point.x);
    const float sector = std::round(angle / step);
    const float a = std::abs(angle - sector * step);
    const Vec2 ray = r * Vec2(std::cos(a), std::sin(a));
    const Vec2 gap = r * Vec2(std::cos(step / 2 - a), std::sin(step / 2 - a));
    const float petal = glm::length((ray - Vec2(0.51f, 0)) / Vec2(0.30f, 0.108f));
    const float bead = glm::length(gap - Vec2(0.77f, 0));
    const float heart = 0.13f + 0.025f * std::cos(6 * angle);
    const float ring = std::min({std::abs(r - 0.91f), std::abs(r - 0.965f), std::abs(r - 0.185f)});
    const float lead = std::min({ring, std::abs(r - heart), 0.12f * std::abs(petal - 1),
                                 std::abs(bead - 0.092f), std::abs(bead - 0.059f)});
    if (lead < 0.011f || (r > 0.185f && r < 0.91f && gap.y < 0.009f && bead > 0.092f))
        return Vec3(41, 41, 40) + grain;
    const float ripple = 0.96f + 0.065f * std::sin(17 * point.x + 37 * point.y + std::sin(40 * r));
    Vec3 pane(34, 78, 108);
    if (r < heart || (r > 0.91f && r < 0.965f) || bead < 0.059f)
        pane = Vec3(247, 185, 77);
    else if (r <= 0.185f || bead < 0.092f)
        pane = Vec3(210, 226, 190);
    else if (petal < 1) {
        pane = static_cast<int>(sector) % 3 == 0 ? Vec3(175, 62, 42) : Vec3(38, 160, 166);
        pane = glm::mix(pane, Vec3(245, 235, 171), 0.56f * (1 - petal));
        if (ray.y < 0.006f || std::abs(ray.x - 0.51f) < 0.007f)
            pane *= 0.35f;
    }
    return pane * ripple + grain;
}

// Local x to the observer's right, y up, z out from the wall.
struct Frame {
    Vec3 origin, right, up, normal;

    void face(MeshBatch& batch, Vec3 at, Vec3 across, Vec3 down, float u = 1, float v = 1) const {
        const auto point = [this](Vec3 p) { return origin + right * p.x + up * p.y + normal * p.z; };
        const auto n =
            glm::normalize(glm::cross(point(at + down) - point(at), point(at + across) - point(at)));
        const auto first = static_cast<u32>(batch.vertices.size());
        for (auto t : std::array<Vec2, 4>{{{0, 0}, {0, 1}, {1, 1}, {1, 0}}}) {
            const auto p = point(at + across * t.x + down * t.y);
            batch.vertices.push_back({.x = p.x,
                                      .y = p.y,
                                      .z = p.z,
                                      .u = t.x * u,
                                      .v = t.y * v,
                                      .nx = n.x,
                                      .ny = n.y,
                                      .nz = n.z,
                                      .uMin = 0,
                                      .vMin = 0,
                                      .uMax = u,
                                      .vMax = v});
        }
        for (auto k : {0u, 1u, 2u, 0u, 2u, 3u})
            batch.indices.push_back(first + k);
        for (auto k : {0u, 1u, 1u, 2u, 2u, 3u, 3u, 0u})
            batch.lines.push_back(first + k);
    }

    void timber(MeshBatch& batch, float x, float top, float width, float height, float depth) const {
        const Vec3 a(x, top, depth), across(width, 0, 0), down(0, -height, 0), back(0, 0, 0.5f - depth);
        face(batch, a, across, down, width / 132, height / 132);
        face(batch, a + back, -back, down, depth / 132, height / 132);
        face(batch, a + across, back, down, depth / 132, height / 132);
        face(batch, a + back, across, -back, width / 132, depth / 132);
        face(batch, a + down, across, back, width / 132, depth / 132);
    }
};
} // namespace

std::optional<RoomFinish> roomFinish(std::string_view key) {
    if (key == "#room-service")
        return RoomFinish::Back;
    if (key == "#room-lime" || key == "#room-wall")
        return RoomFinish::Plaster;
    if (key == "#room-oak")
        return RoomFinish::Oak;
    if (key == "#room-beam")
        return RoomFinish::Beam;
    if (key == "#room-board")
        return RoomFinish::Board;
    if (key == "#room-end")
        return RoomFinish::End;
    if (key == "#room-floor")
        return RoomFinish::Floor;
    if (key == "#room-ceiling")
        return RoomFinish::Ceiling;
    if (key == "#room-stone")
        return RoomFinish::Stone;
    if (key == "#room-vault")
        return RoomFinish::Vault;
    if (key == "#room-flags")
        return RoomFinish::Flags;
    if (key == "#room-court")
        return RoomFinish::Court;
    return std::nullopt;
}

RoomMaps roomMaps(RoomFinish finish, const ArchitectureArt& art) {
    using enum RoomFinish;
    const auto painted = [](const core::Image& im) { return std::min(im.width(), im.height()) >= 32; };
    if ((finish != Plaster && !painted(art.quarry)) ||
        ((finish == Plaster || finish == Back) && (!painted(art.street) || !painted(art.detail))))
        return {};
    // Plaster and beams have no joints to draw. The party looks at the floor
    // and the counter from close by.
    u32 side = 512;
    if (finish == Plaster || finish == Beam)
        side = 384;
    else if (finish == End)
        side = 256;
    else if (finish == Back || finish == Board || finish == Floor)
        side = 768;
    RoomMaps maps{core::Image(side, side), core::Image(side, side)};
    std::vector<float> height(side * side);
    const auto byte = [](float value) { return static_cast<u8>(std::clamp(value, 0.f, 255.f) + .5f); };
    for (u32 y = 0; y < side; ++y) {
        for (u32 x = 0; x < side; ++x) {
            const auto p = roomSample(finish, art, (x + .5f) / side, (y + .5f) / side);
            maps.colour.at(x, y) = {byte(p.colour.r), byte(p.colour.g), byte(p.colour.b), 255};
            maps.material.at(x, y) = {128, 128, byte(p.roughness * 255), 1};
            height[y * side + x] = p.relief;
        }
    }
    // Relief is in world units. Sample around the repeat and keep its
    // physical slope when the map has more texels than the BLV texture.
    for (u32 y = 0; y < side; ++y) {
        const u32 above = (y ? y - 1 : side - 1) * side, below = (y + 1 == side ? 0 : y + 1) * side;
        for (u32 x = 0; x < side; ++x) {
            const auto left = x ? x - 1 : side - 1, right = x + 1 == side ? 0 : x + 1;
            const auto n = glm::normalize(Vec3(height[y * side + left] - height[y * side + right],
                                               height[above + x] - height[below + x], 512.f / side));
            auto& m = maps.material.at(x, y);
            m.r = byte(128 + n.x * 127);
            m.g = byte(128 + n.y * 127);
        }
    }
    return maps;
}

core::Image roomTexture(std::string_view key, const ArchitectureArt& art) {
    key = classicRoomKey(key);
    constexpr std::array<std::string_view, 14> keys{
        "#room-floor", "#room-wall",   "#room-ceiling", "#room-beam", "#room-stone",
        "#room-door",  "#room-window", "#room-service", "#room-oak",  "#room-vault",
        "#room-lime",  "#room-rose",   "#room-flags",   "#room-court"};
    const auto found = std::ranges::find(keys, key);
    if (found == keys.end())
        return {};
    const auto material = found - keys.begin();
    const bool painted =
        std::min({art.street.width(), art.street.height(), art.detail.width(), art.detail.height()}) >= 32;
    constexpr u32 side = 256;
    core::Image result(side, side);
    for (u32 y = 0; y < side; ++y) {
        const float v = (y + 0.5f) / side;
        for (u32 x = 0; x < side; ++x) {
            const float u = (x + 0.5f) / side;
            const auto grain = static_cast<float>((x * 97u + y * 227u + x * y * 5u) % 17u) - 8;
            const auto oak = [&](float s, float t) {
                return tile(art.quarry, 0, 1, s, t,
                            Vec3(116, 80, 55) + grain + 9 * std::sin(355 * t + std::sin(13 * s)));
            };
            Vec3 rgb;
            switch (material) {
            case 0: { // Offset end joints so that the floor reads as laid boards.
                const auto plank = y / 32;
                const float along = glm::fract(u * 0.5f + (plank % 2 ? 0.5f : 0.0f));
                rgb = oak(along, v) * (plank % 3 == 0 ? 0.89f : 1.0f);
                if (y % 32 == 0 || x == 0)
                    rgb *= 0.44f;
                else if (y % 32 == 1)
                    rgb *= 1.16f;
                break;
            }
            case 1:
                rgb = tile(art.street, 1, 1, u, v, Vec3(188, 165, 128) + grain) * Vec3(0.91f, 0.89f, 0.86f);
                break;
            case 2:
                rgb = tile(art.detail, 1, 0, u, v, oak(u, v)) * (y % 32 == 0 ? 0.39f : 0.83f);
                break;
            case 3:
                rgb = oak(v, u) * Vec3(0.82f, 0.80f, 0.75f);
                break;
            case 4:
                rgb = tile(art.quarry, 1, 0, u, v,
                           Vec3(135, 126, 116) * (y % 32 < 2 || (x + 32 * (y / 32)) % 64 < 2 ? 0.69f : 1.0f) +
                               grain);
                break;
            case 5:
                rgb = painted ? doorBay(art, u, v) : oak(v, u) * (x % 48 < 3 ? 0.43f : 1.04f);
                break;
            case 6: {
                const auto glass =
                    Vec3(119, 145, 160) * ((x + y) % 42 < 3 || (x + 256 - y) % 42 < 3 ? 0.35f : 1.0f);
                rgb = tile(art.street, 1, 0, u, v, glass) * (1.35f - 0.25f * v);
                break;
            }
            case 7: // Recessed counter back, with dark rails and pale infill.
                rgb = (std::min(u, 1 - u) < 0.09f || std::min(v, 1 - v) < 0.09f)
                          ? oak(v, u) * 0.71f
                          : tile(art.street, 1, 1, u, v, Vec3(180, 148, 108) + grain) * 0.76f;
                break;
            case 8:
                rgb = tile(art.detail, 1, 0, u, v, oak(u, v) * (y % 32 < 2 ? 0.5f : 1.0f)) *
                      Vec3(1.21f, 1.16f, 1.07f);
                break;
            case 9:
                rgb = tile(art.quarry, 1, 0, u, v, Vec3(154, 148, 135) + grain) * Vec3(1.12f, 1.14f, 1.15f);
                break;
            case 11:
                rgb = roseGlass(Vec2(u, v) * 2.0f - 1.0f, grain);
                break;
            case 12:
            case 13:
                rgb = courtStone(art, x + .5f, y + .5f, grain, material == 13);
                break;
            default:
                rgb = tile(art.street, 1, 1, u, v, Vec3(202, 192, 169) + grain) * Vec3(1.04f, 1.08f, 1.12f);
                break;
            }
            const auto byte = [](float value) { return static_cast<u8>(std::clamp(value, 0.0f, 255.0f)); };
            result.at(x, y) = {byte(rgb.r), byte(rgb.g), byte(rgb.b), 255};
        }
    }
    return result;
}

void addDoorPanels(WorldMesh& mesh, std::span<const DoorPanel> doors) {
    MeshBatch leaves, frames;
    leaves.texture = "#room-door";
    frames.texture = "#room-beam";
    for (const auto& door : doors) {
        if (door.width < 16 || door.height < 32 || glm::length(Vec2(door.outward)) < 0.5f)
            continue;
        const Vec3 up(0, 0, 1), n = glm::normalize(door.outward);
        const auto right = glm::normalize(glm::cross(up, n));
        const Frame frame{door.centre, right, glm::cross(n, right), n};
        const float x = door.width * 0.5f, y = door.height * 0.5f, w = std::min(11.0f, x * 0.15f);
        frame.face(leaves, {-x, y, 2}, {door.width, 0, 0}, {0, -door.height, 0});
        frame.timber(frames, -x - w, y, w, door.height, 9);
        frame.timber(frames, x, y, w, door.height, 9);
        frame.timber(frames, -x - w * 1.45f, y + w, 2 * x + w * 2.9f, w, 12);
        frame.timber(frames, -x - w * 1.55f, y + 1.35f * w, 2 * x + w * 3.1f, w * 0.35f, 15);
        frame.timber(frames, -x, -y + 4, 2 * x, 4, 13);
        // The rail between the leaf and its overlight, where doorBay has it.
        const float rail = door.height * 12 / 256;
        frame.timber(frames, -x, y - kDoorRail * door.height + .5f * rail, 2 * x, rail, 8);
    }
    for (auto* batch : {&frames, &leaves}) {
        if (batch->indices.empty())
            continue;
        batch->sectors.push_back({.indexCount = static_cast<u32>(batch->indices.size()),
                                  .lineCount = static_cast<u32>(batch->lines.size())});
        mesh.batches.push_back(std::move(*batch));
    }
}
} // namespace mm6r::assets
