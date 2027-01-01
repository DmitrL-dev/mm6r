#include "mm6r/assets/surface.h"

#include "mm6r/data/odm.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <utility>

namespace mm6r::assets {
namespace {
constexpr u32 kTile = 96;
constexpr u32 kFirstBed = 8, kCoursePixels = 18;
// The next repeat of the wood strip identifies entrance trim in fs_world.sc.
// The two samplers wrap, so it needs no extra atlas row or draw call.
enum Finish {
    Stone,
    Wood,
    Metal,
    Slate,
    Brick,
    Iron,
    Soot,
    Copper,
    Ashlar,
    Clay,
    FinishCount,
    Jamb = FinishCount + Wood,
    Cleft, // the other half of the slate strip: one split face without a joint
    Fired  // the other half of the clay strip: the face of a single tile
};
constexpr Vec3 kUp(0, 0, 1);

float strip(Finish finish, float v) {
    if (finish == Soot)
        v *= .42f; // Leave the upper half of this matte strip for foliage.
    if (finish == Slate || finish == Clay)
        v *= .48f; // Two laid courses. Caps and single pieces are Cleft or Fired.
    if (finish == Cleft || finish == Fired) {
        finish = finish == Cleft ? Slate : Clay;
        v = .53f + .47f * v;
    }
    return (static_cast<float>(finish) + 0.05f + 0.9f * v) / static_cast<float>(FinishCount);
}
u8 byte(float value) {
    return static_cast<u8>(std::clamp(std::round(value), 0.0f, 255.0f));
}
float luminance(core::Rgba8 c) {
    return (c.r * 0.25f + c.g * 0.64f + c.b * 0.11f) / 255.0f;
}
enum class Mount : u8 {
    Free,
    Wall,
    Housed,
    BelowCoping,
    AboveCoping,
    Bracket,
    Link,
    Barrel,
    Strap,
    Rivet,
    Bedded,
    Block,
    Wedge,
    Saddle,
    Tail
};
struct Edge {
    Vec3 a, b, normal;
    float darkness, sector;
    float halfWidth, depth;
    Finish finish;
    bool shelter = false;
    Mount mount = Mount::Free;
    bool buriedStart = false, buriedEnd = false;
    // Of a Saddle: how far the two slopes have fallen away at its feet.
    float fall = 0;
};
using Edges = std::map<u16, std::vector<Edge>>;

// A cap rides the ridge with a thin rim over either slope. Its feet go on
// down through the roof, so that no light passes beneath it, not even under
// the end that laps over the cap before it.
constexpr float kCapRim = 1.6f, kCapLap = 2.4f, kCapSeat = 3;

// Every cap and single tile is cut from another part of its swatch.
float cutAt(const Edge& e) {
    const bool single = e.finish == Cleft || e.finish == Fired;
    return single ? glm::fract(.0137f * e.a.x + .0219f * e.a.y + .0311f * e.a.z) : 0.f;
}

// A plain tile with a round end, as the picture of a clay roof shows them. It
// lies on the roof along its upper edge and stands off it at the tail.
void beaverTail(MeshBatch& out, const Edge& e) {
    const Vec3 middle = (e.a + e.b) * .5f, across = (e.b - e.a) * .5f;
    const Vec3 uphill = glm::normalize(glm::cross(e.normal, across)) * e.halfWidth;
    constexpr std::array<Vec2, 7> outline{
        {{-1, 1}, {-1, -.35f}, {-.68f, -.80f}, {0, -1}, {.68f, -.80f}, {1, -.35f}, {1, 1}}};
    const float cut = cutAt(e), wide = glm::length(across) / 128;
    const auto foot = [&](Vec2 p) { return middle + across * p.x + uphill * p.y; };
    const auto vertex = [&](Vec3 p, Vec3 n, float u, float v) {
        out.vertices.push_back(
            {p.x, p.y, p.z, cut + wide * u, strip(e.finish, v), e.darkness, n.x, n.y, n.z, e.sector});
    };
    const auto raised = [&](Vec2 p) { return foot(p) + e.normal * (e.depth * .5f * (1 - p.y)); };
    const auto face = static_cast<u32>(out.vertices.size()), count = static_cast<u32>(outline.size());
    const Vec3 tilted = glm::normalize(e.normal * (2 * e.halfWidth) + uphill * (e.depth / e.halfWidth));
    for (const Vec2 p : outline)
        vertex(raised(p), tilted, p.x, .45f - .45f * p.y);
    for (u32 i = 1; i + 1 < count; ++i)
        out.indices.insert(out.indices.end(), {face, face + i, face + i + 1});
    // Its edge runs down both sides and round the tail. The course above
    // covers the other end, where the tile has sunk to the roof.
    const u32 rim = face + count;
    for (u32 i = 0; i < count; ++i) {
        const Vec2 p = outline[i], from = outline[i ? i - 1 : i], to = outline[i + 1 < count ? i + 1 : i];
        const Vec3 outward = glm::normalize(glm::cross(foot(to) - foot(from), e.normal));
        vertex(foot(p), outward, p.x, .92f);
        vertex(raised(p), outward, p.x, 1);
        if (i == 0)
            continue;
        const u32 k = rim + 2 * i;
        if (i + 1 < count)
            out.indices.insert(out.indices.end(), {k - 2, k, k + 1});
        if (i > 1)
            out.indices.insert(out.indices.end(), {k - 2, k + 1, k - 1});
        out.lines.insert(out.lines.end(), {k - 1, k + 1});
    }
}

// A capped moulding with two bevels. The material repeats along the course.
void extrude(MeshBatch& out, const Edge& e, std::vector<std::array<Vec3, 3>>* shelters) {
    if (e.mount == Mount::Tail) {
        beaverTail(out, e);
        return;
    }
    const Vec3 delta = e.b - e.a;
    const float end = glm::length(delta) / 128.0f;
    const auto axis = glm::normalize(delta);
    const auto side = glm::normalize(glm::cross(e.normal, axis));
    const auto top = glm::cross(axis, side);
    const bool exposedBack = e.mount == Mount::Free || e.mount == Mount::Bracket;
    const auto lift = exposedBack ? top * 0.14f : Vec3(0);
    const auto a = e.a + lift, b = e.b + lift;
    const auto w = side * e.halfWidth, d = top * e.depth;
    if (shelters && e.shelter) {
        // The full-width undersides overlap even at the bevels. Keep the
        // mesh diagonal and turn the two triangles towards the sky.
        shelters->push_back({a - w, b + w, a + w});
        shelters->push_back({a - w, b - w, b + w});
    }
    std::array<Vec3, 6> profile{-w, w, w + 0.64f * d, 0.71f * w + d, -0.71f * w + d, -w + 0.64f * d};
    // Keep the six facets of a shutter hinge. The short return and the
    // head of the rivet need only four sides, even close to the window.
    const bool link = e.mount == Mount::Link, barrel = e.mount == Mount::Barrel;
    // A stone bedded in the soil has a worn top and no underside.
    const bool bedded = e.mount == Mount::Bedded;
    // A dressed block has only its arrises knocked off. A lifted slate lies
    // on the roof along its upper edge (w) and stands off it at the lower.
    const bool block = e.mount == Mount::Block, wedge = e.mount == Mount::Wedge;
    const bool square = link || bedded || block || e.mount == Mount::Rivet;
    // A cap of slate is bent along the middle, one of clay is half round.
    const bool saddle = e.mount == Mount::Saddle, round = saddle && e.finish == Fired;
    const float seat = saddle ? e.fall + kCapLap + kCapSeat : 0.f;
    if (saddle) {
        const Vec3 foot = top * -seat, rim = top * (kCapRim - e.fall), crown = w * (round ? .52f : .20f);
        profile = {foot - w, foot + w, rim + w, d + crown, d - crown, rim - w};
    } else if (barrel)
        profile = {Vec3(0), w + .25f * d, w + .75f * d, d, -w + .75f * d, -w + .25f * d};
    else if (wedge)
        profile[2] = d - w;
    else if (square) {
        const Vec3 face = (link ? 1.f : block ? .88f : .71f) * w;
        profile[2] = d + (bedded ? .58f * w : face);
        profile[3] = d - (bedded ? w : face);
    }
    const std::size_t sides = wedge ? 3 : square ? 4 : 6;
    const auto section = std::span(profile).first(sides);
    const float cut = cutAt(e);
    const auto vertex = [&](Vec3 p, Vec3 n, float u, float v) {
        if (e.finish == Ashlar) {
            // Project across the whole wall, including mirrored bays. Measure down
            // from the coping so the terrain clips the last course instead of
            // stretching it. Fold the pattern onto the returns and underside.
            const float depth = glm::dot(p - a, top);
            const float along = glm::dot(p, glm::cross(kUp, e.normal));
            u = (along + glm::dot(n, axis) * (e.depth - depth)) / 144.f;
            const float drop = a.z + e.halfWidth - p.z + (n.z < -.99f ? .64f * e.depth - depth : 0.f);
            const float y = kFirstBed + .5f + drop * kCoursePixels / 21.f;
            v = (static_cast<float>(Ashlar) + y / kTile) / static_cast<float>(FinishCount);
        } else {
            u += cut;
            v = strip(e.finish, v);
        }
        out.vertices.push_back({p.x, p.y, p.z, u, v, e.darkness, n.x, n.y, n.z, e.sector});
    };
    // Applied joinery has no exposed back. A housed rail or post has
    // both ends let into neighbouring members as well.
    const bool allSides = exposedBack || link || barrel;
    const auto facet = [&](std::size_t i) {
        return glm::normalize(glm::cross(section[(i + 1) % section.size()] - section[i], axis));
    };
    // The laid courses run on over the bevels. Elsewhere each facet shows the
    // whole height of its strip.
    const bool laid = (e.finish == Slate || e.finish == Clay) && e.halfWidth > 12;
    const auto down = [&](Vec3 p) { return .5f - .5f * glm::dot(p, side) / e.halfWidth; };
    for (std::size_t i = allSides ? 0 : 1; i < section.size(); ++i) {
        // Only the flat faces against the wider coping are buried. Keep both bevels.
        if ((i == 1 && e.mount == Mount::BelowCoping) || (i == 5 && e.mount == Mount::AboveCoping) ||
            (i == 3 && bedded))
            continue;
        const auto f = section[i], t = section[(i + 1) % section.size()];
        // Turn the light smoothly over the three upper facets of a round cap.
        const Vec3 n = facet(i);
        const Vec3 from = round && (i == 3 || i == 4) ? glm::normalize(facet(i - 1) + n) : n;
        const Vec3 to = round && (i == 2 || i == 3) ? glm::normalize(n + facet(i + 1)) : n;
        const float above = laid ? down(f) : 0.f, below = laid ? down(t) : 1.f;
        const auto k = static_cast<u32>(out.vertices.size());
        vertex(a + f, from, 0, above);
        vertex(a + t, to, 0, below);
        vertex(b + t, to, end, below);
        vertex(b + f, from, end, above);
        out.indices.insert(out.indices.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
        out.lines.insert(out.lines.end(), {k, k + 3});
    }
    if (e.mount == Mount::Housed || link)
        return;
    for (bool last : {false, true}) {
        if (last ? (e.buriedEnd || e.mount == Mount::Bracket) : (e.buriedStart || e.mount == Mount::Strap))
            continue;
        const auto k = static_cast<u32>(out.vertices.size());
        for (auto p : section) {
            vertex((last ? b : a) + p, last ? axis : -axis, 0.5f + glm::dot(p, side) / (2 * e.halfWidth),
                   (glm::dot(p, top) + seat) / (e.depth + seat));
        }
        for (u32 j = 1; j + 1 < section.size(); ++j) {
            out.indices.insert(out.indices.end(), {k, k + j + (last ? 0u : 1u), k + j + (last ? 1u : 0u)});
        }
    }
}

// A closed section of revolution. The profile can return down the inside
// of a chimney pot. A point on the axis closes a ring with a triangle fan.
struct Course {
    float z, radius;
    Finish finish;
};
struct Spire {
    Vec3 foot, radial;
    int sides;
    float darkness, sector;
    std::vector<Course> profile;
    // Height, radius of each ring of the simplified flight envelope.
    std::vector<Vec2> hull{};
};

void turn(MeshBatch& out, const Spire& s, std::vector<std::array<Vec3, 3>>* solids = nullptr) {
    const auto radial = [&](int i) {
        const float angle = (i % s.sides) * (2 * std::numbers::pi_v<float> / s.sides);
        return std::cos(angle) * s.radial + std::sin(angle) * glm::cross(kUp, s.radial);
    };
    for (int i = 0; i < s.sides; ++i) {
        const auto left = radial(i), right = radial(i + 1);
        if (solids && !s.hull.empty()) {
            const auto corner = [&](Vec2 section, Vec3 r) {
                return s.foot + kUp * section.x + r * section.y;
            };
            for (std::size_t j = 1; j < s.hull.size(); ++j) {
                const Vec2 bottom = s.hull[j - 1], top = s.hull[j];
                const auto a = corner(bottom, left), c = corner(top, right);
                solids->push_back({a, corner(bottom, right), c});
                solids->push_back({a, c, corner(top, left)});
            }
            const auto cap = s.hull.back();
            solids->push_back({corner(cap, left), corner(cap, right), s.foot + kUp * cap.x});
        }
        const auto point = [&](Course c, Vec3 r) { return s.foot + kUp * c.z + r * c.radius; };
        for (std::size_t j = 1; j < s.profile.size(); ++j) {
            const auto lower = s.profile[j - 1], upper = s.profile[j];
            const Vec3 a = point(lower, left), b = point(lower, right);
            const Vec3 c = point(upper, right), d = point(upper, left);
            const Vec3 n = glm::normalize(glm::cross(right - left, d - a));
            const auto k = static_cast<u32>(out.vertices.size());
            const auto vertex = [&](Vec3 p, float u, float v) {
                out.vertices.push_back(
                    {p.x, p.y, p.z, u, strip(upper.finish, v), s.darkness, n.x, n.y, n.z, s.sector});
            };
            const float tiles = std::max(glm::length(b - a), glm::length(d - c)) / 128;
            vertex(a, 0, 1);
            vertex(c, tiles, 0);
            if (lower.radius > 0) {
                const auto index = static_cast<u32>(out.vertices.size());
                vertex(b, tiles, 1);
                out.indices.insert(out.indices.end(), {k, index, k + 1});
                out.lines.insert(out.lines.end(), {k, index});
            }
            if (upper.radius > 0) {
                const auto index = static_cast<u32>(out.vertices.size());
                vertex(d, 0, 0);
                out.indices.insert(out.indices.end(), {k, k + 1, index});
                out.lines.insert(out.lines.end(), {k, index});
            }
        }
    }
}

bool doorSize(float width, float height) {
    return height >= 208 && height <= 304 && width >= 104 && width <= 288;
}

// What the picture of a face shows. Without a known finish it is taken for
// timber and lime, as most of the houses are built.
struct Look {
    bool masonry = false;
    bool overlight = false; // a door painted by doorBay
};

// Work in the wall's own horizontal and vertical coordinates. Keep the
// middle clear: doors, windows and signs may be painted on the face.
bool frameWall(Edges& edges, u16 sector, std::span<const Vec3> corners, const WorldVertex& face, Vec3 normal,
               float low, float high, bool clickable, Look look) {
    const Vec3 up(0, 0, 1);
    const Vec3 across = glm::normalize(glm::cross(up, normal));
    const Vec3 base(corners.front().x, corners.front().y, low);
    const auto along = [&](Vec3 p) { return glm::dot(p - base, across); };
    float left = 0, right = 0;
    Vec3 apex = corners.front();
    for (auto p : corners) {
        left = std::min(left, along(p));
        right = std::max(right, along(p));
        if (p.z > apex.z) {
            apex = p;
        }
    }
    const float w = right - left, h = high - low;
    if (w < (clickable ? 96 : 208) || w > 3072 || h > 2048) {
        return false;
    }
    const Vec3 origin = base + across * left;
    const auto at = [&](float x, float z) { return origin + across * x + up * z; };
    const auto beam = [&](Vec3 a, Vec3 b, float width, float depth, Finish finish) {
        edges[sector].push_back({a, b, normal, face.darkness, face.sector, width, depth, finish});
    };
    // Additional vertices can split a straight edge. Reject cut-outs and
    // irregular shapes rather than spanning them with a rectangular frame.
    const float peak = along(apex) - left;
    bool gable = peak > 0.27f * w && peak < 0.73f * w && h >= 0.14f * w && h < 0.69f * w;
    bool rectangle = h >= 168;
    bool footL = false, footR = false, headL = false, headR = false;
    float lipL = 0, lipR = 0;
    for (auto p : corners) {
        const float x = along(p) - left, z = p.z - low;
        const bool atLeft = x < 1.5f;
        const bool atRight = x > w - 1.5f;
        const bool bottom = z < 1.5f;
        const bool top = z > h - 1.5f;
        footL |= atLeft && bottom;
        footR |= atRight && bottom;
        headL |= atLeft && top;
        headR |= atRight && top;
        rectangle &= atLeft || atRight || bottom || top;
        if (atLeft)
            lipL = std::max(lipL, z);
        if (atRight)
            lipR = std::max(lipR, z);
    }
    if (!footL || !footR) {
        return false;
    }
    // The two rafter feet can be at slightly different heights.
    if (gable) {
        gable = std::max(lipL, lipR) <= 0.2f * h;
        for (auto p : corners) {
            const float x = along(p) - left, z = p.z - low;
            if (z < 1.5f || x < 1.5f || x > w - 1.5f)
                continue;
            const float limit =
                x <= peak ? lipL + (h - lipL) * x / peak : lipR + (h - lipR) * (w - x) / (w - peak);
            gable &= std::abs(z - limit) < 1.5f;
        }
    }
    if (gable && !clickable) {
        // A tie beam, king post and two struts nested under the rafters.
        const auto crown = at(peak, h - 16);
        const auto foot = [&](float end) { return at(end + (peak - end) * (14.0f / h), 7); };
        if (look.masonry) {
            // A gable of stone carries itself. Lay a coping up both rakes
            // and leave a slit under the ridge to air the loft.
            for (const float end : {0.0f, w}) {
                const Vec3 lip = (end == 0 ? lipL : lipR) * up;
                beam(foot(end) + lip, crown, 6, 15, Stone);
            }
            if (h >= 120 && w >= 240) {
                const float sill = .24f * h, head = sill + 46;
                beam(at(peak, sill), at(peak, head), 6, 1.2f, Soot);
                for (const float side : {-9.5f, 9.5f})
                    beam(at(peak + side, sill - 2), at(peak + side, head + 2), 4, 5, Stone);
                beam(at(peak - 18, sill - 4), at(peak + 18, sill - 4), 3.5f, 8, Stone);
                beam(at(peak - 17, head + 5), at(peak + 17, head + 5), 5.5f, 6, Stone);
            }
            return true;
        }
        beam(foot(0), foot(w), 6, 14, Wood);
        beam(at(peak, 7), crown, 6, 16, Wood);
        for (const float end : {0.0f, w}) {
            const float span = end - peak;
            const float lip = end == 0 ? lipL : lipR;
            if (lip > 10)
                beam(foot(end), foot(end) + lip * up, 5, 12, Wood);
            beam(foot(end) + lip * up, crown, 5, 12, Wood);
            beam(at(peak, 11), at(peak + span * 0.46f, 0.54f * (h - 14) + 0.46f * lip), 4, 9, Wood);
        }
        beam(at(peak, 7), at(peak, 16), 8, 18, Metal);
        return true;
    }
    if (!rectangle || !headL || !headR) {
        return false;
    }
    if (clickable) {
        // A tall interactive panel may be an entrance. Keep the sill clear
        // and the lintel shallow so a painted fanlight is still visible.
        const auto timber = doorSize(w, h) ? Jamb : Wood;
        beam(at(0, h - 5), at(w, h - 5), 5, 16, timber);
        beam(at(0, h - 12), at(w, h - 12), 2, 12, look.overlight ? Iron : Metal);
        const float jamb = std::clamp(w / 32, 4.0f, 7.0f);
        for (const float x : {jamb + 2, w - jamb - 2}) {
            beam(at(x, 14), at(x, h - 20), jamb, 10, timber);
            beam(at(x, 0), at(x, 23), jamb + 1, 14, Stone);
            beam(at(x, h - 25), at(x, h - 14), jamb + 1, 14, timber);
        }
        if (look.overlight && doorSize(w, h)) {
            // The rail painted by doorBay, let into both jambs, and a worn
            // threshold between their stone feet.
            const float rail = (1 - kDoorRail) * h, inside = 2 * jamb + 1;
            beam(at(inside, rail), at(w - inside, rail), 6, 8, timber);
            beam(at(inside, 2), at(w - inside, 2), 2.6f, 19, Stone);
        }
        return true;
    }
    if (look.masonry) {
        // A cornice and a plinth. Neither posts nor braces hold up a wall of
        // stone, and its corners are dressed by quoins().
        beam(at(0, h - 5), at(w, h - 5), 5, 14, Stone);
        beam(at(0, h - 13), at(w, h - 13), 3, 8, Stone);
        beam(at(0, 8), at(w, 8), 8, 10, Stone);
        beam(at(0, 18), at(w, 18), 2, 12, Stone);
        return true;
    }
    // The drip edge projects beyond the frieze and its narrow metal fillet.
    beam(at(0, h - 6), at(w, h - 6), 6, 25, Wood);
    beam(at(0, h - 17), at(w, h - 17), 5, 17, Wood);
    beam(at(0, h - 24), at(w, h - 24), 2, 19, Metal);
    beam(at(0, 8), at(w, 8), 8, 10, Stone);
    beam(at(0, 18), at(w, 18), 2, 12, Stone);
    const float knee = std::min({0.19f * w, 0.24f * h, 88.0f});
    for (const float sign : {1.0f, -1.0f}) {
        const float x = sign > 0 ? 12 : w - 12;
        beam(at(x, 14), at(x, h - 16), 8, 14, Wood);
        beam(at(x, 12), at(x, 36), 11, 20, Stone);
        beam(at(x, 36), at(x, 41), 10, 17, Metal);
        beam(at(x, h - 40), at(x, h - 13), 11, 20, Wood);
        // A diagonal across the wall and a second strut projecting from
        // the post to support the eave in depth.
        beam(at(x, h - 21 - knee), at(x + sign * knee, h - 20), 6, 11, Wood);
        beam(at(x, h - 62) + normal * 10.0f, at(x, h - 9) + normal * 21.0f, 6, 7, Wood);
    }
    return true;
}

// A pitched roof can taper to a point or meet a hip. Intersect each
// horizontal course with its own polygon, never the roof's bounding box.
std::optional<std::array<Vec3, 2>> courseAt(std::span<const Vec3> corners, float z) {
    std::array<Vec3, 2> ends{};
    std::size_t hits = 0;
    Vec3 a = corners.back();
    for (auto b : corners) {
        if ((a.z < z) != (b.z < z)) {
            if (hits == ends.size())
                return std::nullopt;
            ends[hits++] = a + (b - a) * ((z - a.z) / (b.z - a.z));
        }
        a = b;
    }
    if (hits != 2)
        return std::nullopt;
    const float width = glm::length(ends[1] - ends[0]);
    return width < 56 || width > 4608 ? std::nullopt : std::optional(ends);
}

void roofCourses(Edges& edges, u16 sector, std::span<const Vec3> corners, const WorldVertex& face,
                 Vec3 normal, float low, float high, Finish finish) {
    const float slope = std::hypot(normal.x, normal.y);
    if (slope < 0.15f || normal.z < 0.33f) {
        return;
    }
    const float run = (high - low) / slope;
    const int rows = std::clamp(static_cast<int>(std::round(run / 49.0f)), 2, 12);
    for (int row = 1; row < rows; ++row) {
        const float z = low + (high - low) * static_cast<float>(row) / static_cast<float>(rows);
        const auto ends = courseAt(corners, z);
        if (!ends) {
            continue;
        }
        const auto [a, b] = *ends;
        const auto inset = glm::normalize(b - a) * 4.0f;
        edges[sector].push_back(
            {a + inset, b - inset, normal, face.darkness, face.sector, 2.6f, 3.2f, finish});
    }
}

// No old roof is a plane. Here and there a nail has gone, and a slate or a
// tile stands off the course below and throws a thin shadow on it. The picture
// of either roof has eight courses to a repeat: lay the loose ones along them.
// The clay tiles also keep to its eight columns, for they are all of one size.
void looseTiles(std::vector<Edge>& edges, std::span<const Vec3> corners, const MeshBatch& source,
                std::span<const u32> lines, Vec3 normal, float low, float high, bool clay) {
    const float slope = std::hypot(normal.x, normal.y);
    if (slope < .15f || normal.z < .33f)
        return;
    const auto& face = source.vertices[lines.front()];
    const auto* foot = &face;
    const auto* head = &face;
    for (std::size_t i = 0; i < lines.size(); i += 2) {
        const auto& v = source.vertices[lines[i]];
        foot = v.z < foot->z ? &v : foot;
        head = v.z > head->z ? &v : head;
    }
    // Only if the picture lies level can its courses be followed.
    const float turn = (head->v - foot->v) / (head->z - foot->z);
    float first = low + 16 * slope, step = 16 * slope;
    const auto onCourse = [&](u32 i) {
        const auto& v = source.vertices[i];
        return std::abs(v.v - foot->v - turn * (v.z - foot->z)) < .02f;
    };
    const bool level = std::isfinite(turn) && std::abs(turn) > 1e-5f && std::ranges::all_of(lines, onCourse);
    const float lap = level ? 1 / (8 * std::abs(turn)) : 0;
    if (lap > 10 * slope && lap < 28 * slope) {
        step = lap;
        const float above = glm::fract(8 * foot->v);
        first = low + step * (turn < 0 ? above : 1 - above);
    }
    const float half = (clay ? .5f : .52f) * step / slope;
    const auto uphill = glm::normalize(kUp - normal * normal.z);
    const auto axis = glm::cross(uphill, normal);
    // The same number of nails goes on a large roof, spread more thinly.
    float widest = 0;
    const auto* side = &face;
    for (std::size_t i = 0; i < lines.size(); i += 2) {
        const auto& v = source.vertices[lines[i]];
        const float away = std::abs(glm::dot(Vec3(v.x - face.x, v.y - face.y, v.z - face.z), axis));
        if (away > widest) {
            widest = away;
            side = &v;
        }
    }
    // Columns of the picture per unit along the axis, and where they begin.
    const auto across = [&](const WorldVertex& v) { return glm::dot(Vec3(v.x, v.y, v.z), axis); };
    float columns = 8 * (side->u - face.u) / (across(*side) - across(face));
    const auto onColumn = [&](u32 i) {
        const auto& v = source.vertices[i];
        return std::abs(8 * (v.u - face.u) - columns * (across(v) - across(face))) < .16f;
    };
    const bool upright = level && std::ranges::all_of(lines, onColumn);
    if (!upright || !(std::abs(columns) > 1 / 28.f && std::abs(columns) < .1f))
        columns = 1 / 16.f;
    const float origin = 8 * face.u - columns * across(face);
    const float sparse = std::max(1.f, widest * (high - low) / (slope * 260000.f));
    u32 seed = 73856093u * static_cast<u32>(std::lround(face.x + 3 * face.z)) ^
               19349663u * static_cast<u32>(std::lround(face.y));
    const auto chance = [&] {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.f;
    };
    const Finish piece = clay ? Fired : Cleft;
    const Mount shape = clay ? Mount::Tail : Mount::Wedge;
    for (float z = first; z + 2 * half * slope < high - 6; z += step) {
        // The row tapers towards a hip. Measure it along its upper edge.
        const auto row = courseAt(corners, z + 2 * half * slope);
        if (!row)
            continue;
        auto [left, right] = *row;
        if (glm::dot(right - left, axis) < 0)
            std::swap(left, right);
        const float length = glm::length(right - left) - 14;
        const Vec3 butt = left - uphill * half;
        float x = 14 + 190 * sparse * chance();
        while (x < length) {
            if (clay) {
                // On to the next joint between two columns.
                const float column = origin + columns * (glm::dot(left, axis) + x);
                x += (columns > 0 ? std::ceil(column) - column : std::floor(column) - column) / columns;
            }
            const float end = x + (clay ? 1 / std::abs(columns) : 12 + 27 * chance() * chance());
            if (end > length)
                break;
            edges.push_back({butt + axis * x, butt + axis * end, normal, face.darkness, face.sector, half,
                             1.2f + 1.5f * chance(), piece, false, shape});
            x = end + (50 + 190 * chance()) * sparse;
        }
    }
}

struct WallTiles {
    Vec3 origin, step;
    float left, right, top, bottom, height;
    Vec3 at(float u, float v) const { return origin + step * (u - left) - kUp * (height * (v - top)); }
};

// A wall can contain several bays, sometimes reversed or cut short.
// Fit the texture axes to the actual corners before adding any woodwork.
std::optional<WallTiles> wallTiles(const MeshBatch& source, std::span<const u32> lines) {
    const auto& face = source.vertices[lines.front()];
    const auto* left = &face;
    const auto* right = &face;
    float top = face.v, bottom = face.v, low = face.z, high = face.z;
    for (std::size_t i = 0; i < lines.size(); i += 2) {
        const auto& v = source.vertices[lines[i]];
        if (!std::isfinite(v.u + v.v + v.x + v.y + v.z))
            return std::nullopt;
        if (v.u < left->u) {
            left = &v;
        }
        if (v.u > right->u) {
            right = &v;
        }
        top = std::min(top, v.v);
        bottom = std::max(bottom, v.v);
        low = std::min(low, v.z);
        high = std::max(high, v.z);
    }
    const float cols = right->u - left->u, rows = bottom - top;
    if (cols < 0.9f || cols > 24 || rows < 0.7f || rows > 8) {
        return std::nullopt;
    }
    const Vec3 step = Vec3(right->x - left->x, right->y - left->y, 0) / cols;
    const float width = glm::length(step), height = (high - low) / rows;
    if (width < 112 || width > 256 || height < 192 || height > 320) {
        return std::nullopt;
    }
    const WallTiles tiles{{left->x, left->y, high}, step, left->u, right->u, top, bottom, height};
    unsigned corners = 0;
    for (std::size_t i = 0; i < lines.size(); i += 2) {
        const auto& p = source.vertices[lines[i]];
        const bool side = p.u == left->u || p.u == right->u;
        const bool end = p.v == top || p.v == bottom;
        if ((!side && !end) || glm::length(tiles.at(p.u, p.v) - Vec3(p.x, p.y, p.z)) > 1.5f) {
            return std::nullopt;
        }
        if (side && end) {
            corners |= 1u << ((p.u == right->u ? 1 : 0) + (p.v == bottom ? 2 : 0));
        }
    }
    if (corners != 15)
        return std::nullopt;
    return tiles;
}

void windows(Edges& edges, u16 sector, const MeshBatch& source, std::span<const u32> lines, Vec3 normal,
             std::span<const DoorPanel> entrances, std::vector<WindowOpening>& openings) {
    const auto tiles = wallTiles(source, lines);
    if (!tiles)
        return;
    const auto& face = source.vertices[lines.front()];
    // Run the mouldings left to right even on mirrored bays. BelowCoping
    // then omits the top face, never the visible underside of the course.
    const Vec3 half = tiles->step * (glm::cross(normal, tiles->step).z > 0 ? .405f : -.405f);
    const Vec3 across = glm::normalize(half), out = glm::cross(across, kUp);
    const Vec3 rise = kUp * (tiles->height * .505f);
    const float reach = glm::length(half) + 8;
    const auto beam = [&](Vec3 a, Vec3 b, float radius, float depth, Finish finish, Mount mount) -> Edge& {
        return edges[sector].emplace_back(
            Edge{a, b, out, face.darkness, face.sector, radius, depth, finish, false, mount});
    };
    // Match streetMap's opening. Keep all members outside the glass except
    // the narrow mullion along the painted meeting stile.
    for (float v = std::floor(tiles->top); v + 0.77f <= tiles->bottom; ++v) {
        if (v + 0.05f < tiles->top) {
            continue;
        }
        for (float u = std::floor(tiles->left); u + 0.98f <= tiles->right; ++u) {
            if (u + 0.02f < tiles->left) {
                continue;
            }
            const auto centre = tiles->at(u + .5f, v + .62f);
            // The added entrance and its projecting door head arrive after
            // the trim. Only skip the affected bay on a multi-storey wall.
            if (std::ranges::any_of(entrances, [&](const DoorPanel& door) {
                    const auto d = door.centre - centre;
                    return glm::dot(out, door.outward) > .99f && std::abs(glm::dot(d, out)) < 16 &&
                           std::abs(glm::dot(d, across)) < reach + .5f * door.width + 18 &&
                           d.z + .5f * door.height + 15 > -28 && d.z - .5f * door.height < rise.z + 11;
                }))
                continue;
            // The same point that windows.sh takes for the middle.
            openings.push_back({tiles->at(u + .5f, v + .3675f), out});

            const auto a = centre - half, b = centre + half;
            // A projecting drip on a narrower stone bed. Its flat top runs
            // 10.24 units out from the wall, enough to seat both jambs.
            beam(a - across * 4.f - kUp * 6.5f, b + across * 4.f - kUp * 6.5f, 1.5f, 10, Stone,
                 Mount::BelowCoping);
            beam(a - across * 7.f - kUp * 2.5f, b + across * 7.f - kUp * 2.5f, 2.5f, 16, Stone, Mount::Wall);
            beam(a + rise - across * 7.f + kUp * 4.f, b + rise + across * 7.f + kUp * 4.f, 4, 12, Wood,
                 Mount::BelowCoping);
            beam(a + rise - across * 8.f + kUp * 9.f, b + rise + across * 8.f + kUp * 9.f, 2, 14, Wood,
                 Mount::Wall);
            beam(centre, centre + rise, 1.7f, 6, Wood, Mount::Housed);
            for (const float sign : {-1.0f, 1.0f}) {
                const Vec3 edge = sign < 0 ? a : b;
                const Vec3 jamb = edge + across * (sign * 3.0f);
                beam(jamb, jamb + rise + kUp * 1.5f, 3, 10, Wood, Mount::Housed);
                // House the knee in a wall block at its foot and in the
                // underside of the drip at its head. Leave the planter clear.
                const Vec3 support = edge - across * (sign * 12.0f);
                auto& block = beam(support - kUp * 28.f, support - kUp * 7.f, 4.6f, 5.5f, Wood, Mount::Wall);
                block.buriedEnd = true;
                auto& knee = beam(support - kUp * 24.f + out * .5f, support - kUp * 2.5f + out * 8.f, 3.5f,
                                  4.5f, Wood, Mount::Bracket);
                knee.buriedStart = true;
            }
        }
    }
}

// Compare faces in the plane of each building. Doors, slopes and the
// supports below a gallery usually come from different material batches.
struct Panel {
    Vec3 foot, out;
    float width, height, darkness, sector;
    // Number of whole glazed bays, zero for a plain panel and -1 for a crop.
    int bays = 0;
    bool stone = false;
    Vec3 right() const { return glm::cross(kUp, out); }
    Vec3 at(float x, float y, float z) const { return foot + right() * x + out * y + kUp * z; }
};
#include "planters.inc"

struct TimberBay {
    Panel wall;
    bool mirrored, bottom;
};

// Only whole repeats have all four posts and rails in the right places.
// Keep the ordinary edge trim on a cut-out, pitched gable or skewed panel.
bool timberBays(std::vector<TimberBay>& bays, const MeshBatch& source, std::span<const u32> lines) {
    const auto& face = source.vertices[lines.front()];
    if (std::abs(face.nz) > .001f || std::hypot(face.nx, face.ny) < .99f ||
        std::ranges::binary_search(source.clickableFaces, lines.front()))
        return false;
    const auto grid = wallTiles(source, lines);
    if (!grid || std::floor(grid->left) != grid->left || std::floor(grid->right) != grid->right ||
        std::floor(grid->top) != grid->top || std::floor(grid->bottom) != grid->bottom)
        return false;
    const Vec3 out = glm::normalize(Vec3(face.nx, face.ny, 0));
    if (std::abs(glm::dot(out, grid->step)) > 1.5f)
        return false;
    const bool mirrored = glm::dot(glm::cross(kUp, out), grid->step) < 0;
    for (float v = grid->top; v < grid->bottom; ++v)
        for (float u = grid->left; u < grid->right; ++u)
            bays.push_back({{grid->at(u + .5f, v + 1), out, glm::length(grid->step), grid->height,
                             face.darkness, face.sector},
                            mirrored,
                            v + 1 == grid->bottom});
    return true;
}

constexpr float kHeadDepth = 15.5f;

bool dressedStone(StreetFinish finish) {
    return finish == StreetFinish::Masonry || finish == StreetFinish::Limestone;
}

// A roof whose picture shows its courses. The pitches of a batch finished as
// eaves are drawn with slates too.
bool coursedRoof(std::optional<StreetFinish> finish) {
    return finish == StreetFinish::Slate || finish == StreetFinish::Eaves || finish == StreetFinish::Roof;
}

struct Pitch {
    Vec3 left, right, eaveL, eaveR, out;
    std::optional<StreetFinish> finish{};
};
struct Deck {
    Vec3 centre, along;
    float length, width, darkness, sector;
};
struct HipSide {
    Vec3 left, right;
    const WorldVertex* face;
    std::size_t eave; // the first of its three courses among the edges
    bool clay;
};
struct HipRoofs {
    std::span<const TimberBay* const> supports;
    std::map<std::array<float, 3>, std::vector<HipSide>> rims;
};
struct BuildingFaces {
    std::vector<Panel> doors, rails, posts, stacks, piers, walls;
    std::vector<Panel> cornered; // walls of stone or render that can take quoins
    std::vector<TimberBay> timber, windows;
    struct Pitched {
        const MeshBatch* source;
        std::span<const u32> outline;
        std::optional<StreetFinish> finish;
    };
    std::vector<Pitched> eaves;
    std::vector<Pitch> slopes, vaults, hips, soffits;
    std::vector<Deck> decks;
    std::vector<std::span<const WorldVertex>> solids;

    void inspect(const MeshBatch& source, std::span<const u32> lines, bool glazed,
                 std::optional<StreetFinish> drawn) {
        const auto first = lines.front();
        const auto& face = source.vertices[first];
        // MeshBuilder stores each polygon's outline contiguously, before
        // any added fan centre. Never assume this for an indexed strip.
        for (std::size_t i = 0; i < lines.size(); i += 2)
            if (lines[i] != first + i / 2)
                return;
        const auto corners = std::span(source.vertices).subspan(first, lines.size() / 2);
        solids.push_back(corners);
        if (face.nz > 0.9999f && corners.size() == 4) {
            const auto point = [&](std::size_t i) {
                const auto& p = corners[i];
                return Vec3(p.x, p.y, p.z);
            };
            auto a = point(1) - point(0), b = point(3) - point(0);
            if (glm::length(b) > glm::length(a))
                std::swap(a, b);
            if (glm::length(b) >= 20 && a.z == 0 && b.z == 0 &&
                glm::length(point(0) + a + b - point(2)) < 1.5f &&
                std::abs(glm::dot(glm::normalize(a), b)) < 1.5f)
                decks.push_back({(point(0) + point(2)) * 0.5f, glm::normalize(a), glm::length(a),
                                 glm::length(b), face.darkness, face.sector});
        }
        const bool wall = std::abs(face.nz) < 0.001f;
        // Stable roofs have a short, downward-facing 1:2 soffit.
        const bool soffit = face.nz < -.87f && face.nz > -.92f;
        if ((!wall && !soffit && (face.nz < 0.48f || face.nz > 0.985f)) ||
            std::hypot(face.nx, face.ny) < 0.15f)
            return;
        auto out = glm::normalize(Vec3(face.nx, face.ny, 0));
        if (soffit)
            out = -out;
        const auto across = glm::cross(kUp, out);
        float lo = face.z, hi = face.z;
        for (const auto& p : corners) {
            lo = std::min(lo, p.z);
            hi = std::max(hi, p.z);
        }
        const float height = hi - lo;
        if (soffit ? (height < 2 || height > 8) : (height < 12 || height > (wall ? 1900 : 520)))
            return;
        // Recover the two complete edges, including any T-junctions.
        std::array<Vec3, 2> l{}, r{};
        std::array<bool, 2> seen{};
        for (const auto& v : corners) {
            const auto row = static_cast<std::size_t>(v.z > lo + 1.5f);
            if (row && v.z < hi - 1.5f) {
                if (!wall)
                    return;
                continue;
            }
            const Vec3 p(v.x, v.y, v.z);
            if (!seen[row] || glm::dot(p - l[row], across) < 0)
                l[row] = p;
            if (!seen[row] || glm::dot(p - r[row], across) > 0)
                r[row] = p;
            seen[row] = true;
        }
        const float width = glm::dot(r[0] - l[0], across);
        if (!wall) {
            const float run = glm::dot(l[0] - l[1], out);
            if (soffit) {
                // The lower lip must cover the full depth and width of the plate.
                if (run >= kHeadDepth && glm::dot(r[0] - r[1], out) >= kHeadDepth &&
                    glm::dot(l[0] - l[1], across) <= 0 && glm::dot(r[0] - r[1], across) >= 0)
                    soffits.push_back({l[1], r[1], l[0], r[0], out});
                return;
            }
            if (height >= 192 && width >= 128 && width <= 544 && run >= 144 && run <= 560 &&
                glm::length(r[1] - l[1]) <= 96 && std::abs(glm::dot(r[0] - l[0], out)) < 2)
                hips.push_back({l[1], r[1], l[0], r[0], out});
            if (width >= 380 && width <= 720 && run >= 12 && run < 260 &&
                glm::length(r[0] - l[0] - (r[1] - l[1])) < 2 && std::abs(glm::dot(r[0] - l[0], out)) < 2)
                vaults.push_back({l[1], r[1], l[0], r[0], out});
            if (face.nz >= 0.55f && height <= 440 && width >= 360 && width <= 2800 &&
                glm::dot(r[1] - l[1], across) >= 288 && height >= 72 && run >= 128 && run <= 960 &&
                std::abs(glm::dot(r[0] - l[0], out)) < 2 && std::abs(glm::dot(r[1] - l[1], out)) < 2)
                slopes.push_back({l[1], r[1], l[0], r[0], out, drawn});
            return;
        }
        if (width < 20 || std::abs(glm::dot(l[0] - l[1], across)) > 1.5f ||
            std::abs(glm::dot(r[0] - r[1], across)) > 1.5f)
            return;
        for (const auto& v : corners) {
            const auto p = Vec3(v.x, v.y, v.z) - l[0];
            const float x = glm::dot(p, across);
            if (std::abs(glm::dot(p, out)) > 1.5f ||
                (v.z > lo + 1.5f && v.z < hi - 1.5f && std::min(x, width - x) > 1.5f))
                return;
        }
        Panel panel{(l[0] + r[0]) * 0.5f, out, width, height, face.darkness, face.sector};
        const bool clickable = std::ranges::binary_search(source.clickableFaces, first);
        panel.stone = drawn && dressedStone(*drawn);
        if (!clickable && width >= 64 && height >= 128 && height <= 640 &&
            (panel.stone || drawn == StreetFinish::Plaster))
            cornered.push_back(panel);
        if (clickable) {
            if (doorSize(width, height))
                doors.push_back(panel);
        } else if (width <= 52 && height >= 208 && height <= 320) {
            posts.push_back(panel);
        } else if (width <= 56 && height > 320) {
            piers.push_back(panel);
        } else if (width >= 600 && width <= 2048 && height >= 76 && height <= 120) {
            rails.push_back(panel);
        } else if (width >= 64 && width <= 160 && height >= 36 && height <= 144) {
            stacks.push_back(panel);
        } else if (height >= 224 && width >= 88 && width <= 560) {
            if (glazed) {
                const auto [min, max] = std::ranges::minmax_element(corners, {}, &WorldVertex::u);
                const float n = max->u - min->u;
                panel.bays = n >= 1 && std::floor(min->u) == min->u && std::floor(max->u) == max->u &&
                                     width >= 112 * n && width <= 256 * n
                                 ? static_cast<int>(n)
                                 : -1;
            }
            walls.push_back(panel);
        }
    }

    bool capped(Vec3 centre) const {
        for (auto face : solids) {
            if (face.front().nz < 0.9999f || std::abs(face.front().z - centre.z) > 1.5f)
                continue;
            bool inside = false;
            auto a = face.back();
            for (const auto& b : face) {
                if ((a.y > centre.y) != (b.y > centre.y) &&
                    centre.x < a.x + (b.x - a.x) * (centre.y - a.y) / (b.y - a.y))
                    inside = !inside;
                a = b;
            }
            if (inside)
                return true;
        }
        return false;
    }

    // Conservative clearance test. A projection is omitted if even one
    // existing polygon cannot be separated from its local bounding box.
    bool occupied(Vec3 middle, Vec3 out, Vec3 half, std::span<const HipSide> roof = {}) const {
        const auto across = glm::cross(kUp, out);
        for (auto face : solids) {
            Vec3 lo(1e30f), hi(-1e30f);
            for (const auto& v : face) {
                const auto d = Vec3(v.x, v.y, v.z) - middle;
                const Vec3 p(glm::dot(d, across), glm::dot(d, out), d.z);
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
            if (lo.x < half.x && lo.y < half.y && lo.z < half.z && hi.x > -half.x && hi.y > -half.y &&
                hi.z > -half.z && std::ranges::find(roof, face.data(), &HipSide::face) == roof.end())
                return true;
        }
        return false;
    }
};

// Signed height above a bay's foot, on the same NW-SE diagonal as the
// original terrain. The visible soil clips the stone on the uphill side.
float groundAt(std::span<const u8> heights, Vec3 p) {
    constexpr int n = data::kOdmCells;
    if (heights.size() < n * n)
        return 0;
    const float x = n / 2 + p.x / data::kOdmCellSize, y = n / 2 - p.y / data::kOdmCellSize;
    if (!(x >= 0 && y >= 0 && x < n - 1 && y < n - 1))
        return 0;
    const int col = static_cast<int>(x), row = static_cast<int>(y), i = row * n + col;
    const float u = x - col, v = y - row;
    const float h = heights[i] * (1 - std::max(u, v)) + heights[i + n + 1] * std::min(u, v) +
                    heights[i + (u >= v ? 1 : n)] * std::abs(u - v);
    return h * data::kOdmHeightScale - p.z;
}

// Rough stones bedded in the soil along the foot of a plinth. Each follows
// the ground under it, so a wall grows out of a slope instead of cutting it.
void footing(std::vector<Edge>& edges, const Panel& p, std::span<const u8> heights) {
    u32 seed = 73856093u * static_cast<u32>(std::lround(p.foot.x)) ^
               19349663u * static_cast<u32>(std::lround(p.foot.y)) ^ 83492791u;
    const auto chance = [&] {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.f;
    };
    constexpr int stones = 4;
    const float step = p.width / stones;
    // They were picked up in a field, not cut. Divide the bay unevenly, so
    // that long flat ones lie beside small round ones with gaps between.
    float next = -.5f * p.width;
    for (int i = 0; i < stones; ++i) {
        const float start = next;
        const float shift = i + 1 == stones ? 0 : .62f * (chance() - .5f);
        next = (static_cast<float>(i + 1) - .5f * stones + shift) * step;
        const float left = start + .6f + 2.4f * chance(), right = next - .6f - 5 * chance();
        const float half = 2.4f + 5.3f * chance(), depth = 10.4f + 3.2f * chance();
        const float a = groundAt(heights, p.at(left, 9, 0)), b = groundAt(heights, p.at(right, 9, 0));
        // Leave out a stone that would hang over a hollow or climb the sill.
        if (std::min(a, b) < -48 || std::max(a, b) + 2 * half > .132f * p.height - 7)
            continue;
        const Vec3 from = p.at(left, 0, a + half), to = p.at(right, 0, b + half);
        edges.push_back({from, to, p.out, p.darkness, p.sector, half, depth, Stone, false, Mount::Bedded});
    }
}

// Dressed blocks at the outer corners of a wall of stone, long and short by
// turns on either side of the edge. The face round the corner takes its share
// if it is rendered, for the same blocks hold its render in place.
void quoins(std::vector<Edge>& edges, const BuildingFaces& faces) {
    constexpr float depth = 2.4f;
    using Corner = std::array<long, 4>;
    const auto corner = [](Vec3 at, Vec3 out) -> Corner {
        return {std::lround(at.x), std::lround(at.y), std::lround(out.x * 1024), std::lround(out.y * 1024)};
    };
    std::multimap<Corner, const Panel*> starts;
    for (const auto& q : faces.cornered)
        starts.emplace(corner(q.at(-.5f * q.width, 0, 0), q.out), &q);
    std::set<std::pair<Corner, long>> dressed;
    for (const auto& p : faces.cornered) {
        const Vec3 edge = p.at(.5f * p.width, 0, 0), side = p.right();
        const auto key = corner(edge, side);
        const auto [first, last] = starts.equal_range(key);
        for (auto it = first; it != last; ++it) {
            const auto& q = *it->second;
            if (!p.stone && !q.stone)
                continue;
            // Stay between the plinth and the cornice of both walls.
            const float low = std::max(p.foot.z, q.foot.z) + 20;
            const float high = std::min(p.foot.z + p.height, q.foot.z + q.height) - 16;
            if (high - low < 80 || !dressed.emplace(key, std::lround(low)).second)
                continue;
            const Vec3 middle(edge.x, edge.y, .5f * (low + high));
            if (faces.occupied(middle + (p.out + side) * 4.f, p.out, {3.6f, 3.6f, .5f * (high - low) - 2}))
                continue;
            const int rows = static_cast<int>(std::round((high - low) / 20));
            const float course = (high - low) / static_cast<float>(rows), half = .5f * course - .7f;
            const auto block = [&](const Panel& wall, float from, float to, float z) {
                const Vec3 a = wall.at(from, 0, z - wall.foot.z), b = wall.at(to, 0, z - wall.foot.z);
                edges.push_back(
                    {a, b, wall.out, wall.darkness, wall.sector, half, depth, Stone, false, Mount::Block});
            };
            for (int i = 0; i < rows; ++i) {
                const float z = low + (static_cast<float>(i) + .5f) * course;
                const float uneven = 1.6f * std::sin(2.3f * static_cast<float>(i) + .07f * (edge.x + edge.y));
                const float here = (i % 2 ? 17.f : 28.f) + uneven, beyond = (i % 2 ? 28.f : 17.f) - uneven;
                // This face's block covers the end of the other one.
                block(p, .5f * p.width - here, .5f * p.width + depth, z);
                block(q, -.5f * q.width, beyond - .5f * q.width, z);
                edges.back().buriedStart = true;
            }
        }
    }
}

// The caps along a ridge or up a hip. `fall` is how far the steeper of its two
// slopes drops for every unit sideways.
struct Caps {
    float halfWidth, depth, fall;
    Finish finish;
};

// Each cap laps the one below it. They ride on the line from foot to head,
// which is the edge where the two slopes meet.
void capTiles(std::vector<Edge>& edges, Vec3 foot, Vec3 head, const Caps& caps, float darkness,
              float sector) {
    const Vec3 run = head - foot;
    const float length = glm::length(run);
    const Vec3 axis = run / length;
    const Vec3 normal = glm::normalize(kUp - axis * axis.z);
    const int count = std::clamp(static_cast<int>(std::round(length / 33)), 2, 48);
    const Vec3 step = run / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        const bool last = i + 1 == count;
        const Vec3 start = foot + step * static_cast<float>(i) + normal * kCapLap;
        const Vec3 end = last ? head : foot + step * (static_cast<float>(i) + 1.08f);
        edges.push_back({start, end, normal, darkness, sector, caps.halfWidth, caps.depth, caps.finish, false,
                         Mount::Saddle});
        edges.back().fall = caps.fall * caps.halfWidth;
        edges.back().buriedEnd = !last;
    }
}

// A leaf swung flat against the timber next door.
void openShutter(std::vector<Edge>& edges, const Panel& p, float side) {
    const float width = .405f * p.width, low = .38f * p.height + 1;
    // Tuck the top under the knee of the eave beside the window.
    const float high = std::min(.875f * p.height, p.height - 39);
    const auto at = [&](float x, float y, float z) { return p.at(side * (width + 6 + x), y, z); };
    const auto beam = [&](Vec3 a, Vec3 b, float half, float depth, Finish finish, Mount mount) {
        edges.push_back({a, b, p.out, p.darkness, p.sector, half, depth, finish, false, mount});
    };
    // Alternate the direction of the grain. The joints between the boards
    // are open at the bevel but close together at the back.
    const float plank = width * .25f;
    for (int i = 0; i < 4; ++i) {
        const float x = (i + .5f) * plank;
        beam(at(x, 16, i % 2 ? low : high), at(x, 16, i % 2 ? high : low), .5f * plank, 4, Wood, Mount::Free);
    }
    for (float z : {low + 19, high - 19}) {
        beam(at(0, 18, z), at(width, 18, z), 5, 3.5f, Wood, Mount::Wall);
        // The narrow return runs from inside the jamb to the centre of
        // the barrel. Both ends and the heel of the strap are buried.
        constexpr float pivot = 21.4f, radius = 2.1f;
        edges.push_back({at(-3, 9, z - 1.55f), at(-3, pivot, z - 1.55f), kUp, p.darkness, p.sector, 1.25f,
                         3.1f, Iron, false, Mount::Link});
        beam(at(-3, pivot - radius, z - 4.5f), at(-3, pivot - radius, z + 4.5f), .8660254f * radius,
             2 * radius, Iron, Mount::Barrel);
        beam(at(-3, 20.5f, z), at(.79f * width, 20.5f, z), 1.8f, 2.3f, Iron, Mount::Strap);
        const float pin = .75f * width;
        beam(at(pin, 22, z - 1.6f), at(pin, 22, z + 1.6f), 1.7f, 1.9f, Metal, Mount::Rivet);
    }
}

std::vector<const TimberBay*> frameTimber(std::vector<Edge>& edges, const BuildingFaces& faces,
                                          const TimberWalls& trim, std::vector<Panel>& planters) {
    // The two halves of a stud may be in different texture batches. Join
    // them only at the same height, facing the same side of the building.
    using Joint = std::array<long, 6>;
    const auto joint = [](const Panel& p, float side) -> Joint {
        const auto at = p.at(side * p.width * .5f, 0, 0);
        return {std::lround(at.x),     std::lround(at.y),           std::lround(at.z),
                std::lround(p.height), std::lround(p.out.x * 1024), std::lround(p.out.y * 1024)};
    };
    std::set<Joint> centres;
    struct Post {
        int count = 0;
        float halfBay = 0;
    };
    std::map<Joint, Post> posts;
    std::vector<const TimberBay*> visible;
    const auto blocked = [&](const Panel& p, bool glazing) {
        const auto overlaps = [&](Vec3 centre, Vec3 out, float width, float height, float margin) {
            const auto d = centre - p.foot;
            return glm::dot(p.out, out) > .99f && std::abs(glm::dot(d, p.out)) < 16 &&
                   std::abs(glm::dot(d, p.right())) < (width + p.width) * .5f + margin - 1 &&
                   d.z + height * .5f > 1 && d.z - height * .5f < p.height + margin - 1;
        };
        const auto opening = [&](const Panel& q) {
            return overlaps(q.foot + kUp * (.5f * q.height), q.out, q.width, q.height, 0);
        };
        return std::ranges::any_of(trim.entrances,
                                   [&](const DoorPanel& d) {
                                       return overlaps(d.centre, d.outward, d.width, d.height, 18);
                                   }) ||
               std::ranges::any_of(faces.doors, opening) ||
               (!glazing &&
                std::ranges::any_of(faces.walls, [&](const Panel& q) { return q.bays && opening(q); }));
    };
    for (const auto& bay : faces.timber) {
        const auto& p = bay.wall;
        if (blocked(p, false) || !centres.insert(joint(p, 0)).second)
            continue;
        visible.push_back(&bay);
        for (float side : {-1.f, 1.f}) {
            auto& post = posts[joint(p, side)];
            ++post.count;
            post.halfBay = .5f * p.width;
        }
    }

    std::vector<const TimberBay*> glazedBases;
    for (const auto& window : faces.windows) {
        const auto& p = window.wall;
        if (p.width < 120 || p.width > 136 || p.height < 240 || p.height > 272 || blocked(p, true) ||
            !centres.insert(joint(p, 0)).second)
            continue;
        if (!trim.gardenDoors.empty() && window.bottom && planters.size() < 6 &&
            TimberWalls::gardenBay(p.width, p.height)) {
            // Match the actual clickable leaf before testing its direction.
            // Two coincident faces cannot share an authorisation.
            const auto neighbour = [&](float side) {
                const auto centre = p.at(side * p.width, 0, .5f * p.height);
                const auto here = [&](Vec3 v) { return glm::distance(v, centre) < .01f; };
                if (std::ranges::count_if(trim.gardenDoors, here) != 1)
                    return false;
                const auto leaf = [&](const Panel& d) { return here(d.at(0, 0, .5f * d.height)); };
                const auto d = std::ranges::find_if(faces.doors, leaf);
                return d != faces.doors.end() &&
                       std::find_if(d + 1, faces.doors.end(), leaf) == faces.doors.end() &&
                       TimberWalls::gardenBay(d->width, d->height) && glm::distance(d->out, p.out) < .0001f;
            };
            if (neighbour(-1) || neighbour(1)) {
                const auto sill = p.at(0, 0, .38f * p.height);
                if (!faces.occupied(sill + p.out * 16.f - kUp * 9.f, p.out, {35, 15.9f, 30}))
                    planters.push_back({sill, p.out, 68, 16, p.darkness, p.sector});
            }
        }
        for (float side : {-1.f, 1.f}) {
            // Reserve the other half of a bay for a second open window.
            const auto post = posts.find(joint(p, side));
            if (post == posts.end() || post->second.count != 1 || .31f * p.width + 8 > post->second.halfBay)
                continue;
            if (!faces.occupied(p.at(side * (.6075f * p.width + 6), 13, .6325f * p.height), p.out,
                                {.2025f * p.width + 7, 12, .2525f * p.height + 2}))
                openShutter(edges, p, side);
        }
        // Continue a neighbour's plinth below the glazing. A window is
        // never a bearing bay for the hip, even if its sill aligns.
        if (window.bottom && (posts.contains(joint(p, -1)) || posts.contains(joint(p, 1))))
            glazedBases.push_back(&window);
    }

    // Join matching runs of stone at grade or timber above it. The rounded
    // post key is just a lookup, never permission to span a gap.
    struct CourseEnd {
        const Panel* wall;
        std::size_t first;
        float side, bottom;
    };
    std::map<Joint, CourseEnd> ends;
    const auto joinCourses = [&](const Panel& p, std::size_t first, float bottom, float top) {
        for (float side : {-1.f, 1.f}) {
            const auto [it, fresh] = ends.emplace(joint(p, side), CourseEnd{&p, first, side, bottom});
            if (fresh)
                continue;
            const auto& other = it->second;
            const auto& q = *other.wall;
            const auto seam = p.at(side * .5f * p.width, 0, 0);
            if (other.side == side || q.out != p.out || q.height != p.height || q.width != p.width ||
                other.bottom != bottom || edges[other.first].finish != edges[first].finish ||
                q.at(-side * .5f * q.width, 0, 0) != seam ||
                faces.occupied(seam + p.out * 7.5f + kUp * (.5f * (bottom + top)), p.out,
                               {.36f, 7.4f, .5f * (top - bottom)}))
                continue;
            // All three courses line up across this joint.
            // Keep the original setback and caps on every exposed end.
            for (std::size_t j = 0; j < 3; ++j) {
                auto& left = edges[(side < 0 ? other.first : first) + j];
                auto& right = edges[(side < 0 ? first : other.first) + j];
                left.b = right.a = Vec3(seam.x, seam.y, left.b.z);
                left.buriedEnd = right.buriedStart = true;
            }
        }
    };
    // Where the three lower courses of a bay and its head plate (0: none) lie.
    struct Framed {
        const Panel* wall;
        std::size_t first, head;
    };
    std::vector<Framed> framed;
    const auto frame = [&](const TimberBay* bay, bool glazing) {
        const auto& p = bay->wall;
        const float half = .5f * p.width, h = p.height;
        // Stop the exposed ends just inside the panel, including the outer
        // edges of unpaired posts. Shared posts straddle their seam.
        const float edge = half - .35f;
        const auto beam = [&](Vec3 a, Vec3 b, float radius, float depth, Finish finish, Mount mount) {
            edges.push_back({a, b, p.out, p.darkness, p.sector, radius, depth, finish, false, mount});
        };
        const auto course = [&](float bottom, float top, float depth, Finish finish, Mount mount) {
            const float z = .5f * (bottom + top);
            beam(p.at(-edge, 0, z), p.at(edge, 0, z), .5f * (top - bottom), depth, finish, mount);
        };
        // A continuous drip over a battered plinth. Don't grow stone legs
        // down to the ground from upper floors or overhanging galleries.
        const float low =
            std::min({groundAt(trim.heights, p.at(-half, 9, 0)), groundAt(trim.heights, p.at(0, 9, 0)),
                      groundAt(trim.heights, p.at(half, 9, 0))});
        const bool base = bay->bottom && low >= -48;
        const float foot = base ? std::min(0.f, low) : 0, top = .174f * h;
        // Keep exposed windows above steps, landings and galleries clear.
        if (glazing && (!base || faces.occupied(p.at(0, 7.5f, .5f * (foot + top)), p.out,
                                                {edge, 7.4f, .5f * (top - foot)})))
            return;
        const float sill = .132f * h;
        const auto first = edges.size();
        course(foot, sill - 4, 9, base ? Ashlar : Wood, Mount::BelowCoping);
        course(sill - 6, sill, 14, base ? Stone : Wood, Mount::Wall);
        course(sill, top, 11, Wood, Mount::AboveCoping);
        joinCourses(p, first, foot, top);
        framed.push_back({&p, first, 0});
        if (base && !trim.heights.empty())
            footing(edges, p, trim.heights);
        if (glazing)
            return;
        // A low original eave can dip through the head plate. Lower only
        // its top, keeping the seat of the brackets at the same height.
        float head = h;
        for (const auto& s : faces.soffits) {
            const auto a = s.left - p.foot, b = s.right - p.foot;
            if (glm::dot(s.out, p.out) > .999f && std::abs(a.z - h) < .1f &&
                std::abs(glm::dot(a, p.out)) < .1f && std::abs(glm::dot(b, p.out)) < .1f &&
                glm::dot(a, p.right()) <= -edge && glm::dot(b, p.right()) >= edge)
                head = std::min(head, s.eaveL.z - p.foot.z);
        }
        framed.back().head = edges.size();
        course(.931f * h, head, kHeadDepth, Wood, Mount::Wall);

        // Match streetMap's actual rail and diagonal, including mirrored U.
        // A constant UV thickness projects to a different beam width on a
        // long or short wall. Measure perpendicular to the diagonal.
        const float stud = .052f * p.width;
        const float run = half - stud * .65f;
        beam(p.at(-run, 0, .363f * h), p.at(run, 0, .363f * h), .019f * h, 9, Wood, Mount::Housed);
        const float brace = .041f / std::hypot(.53f / p.width, 1.f / h);
        const auto end = [&](float u) {
            return p.at((u - .5f) * (bay->mirrored ? -p.width : p.width), 0, (.39f + .53f * u) * h);
        };
        // Leave the end bevels within even the narrowest accepted panel.
        beam(end(.056f), end(.944f), brace, 8, Wood, Mount::Wall);
        for (float side : {-1.f, 1.f}) {
            const bool shared = posts.at(joint(p, side)).count > 1;
            if (shared && side < 0)
                continue;
            const float x = side * (shared ? half : edge - stud * .5f);
            beam(p.at(x, 0, .17f * h), p.at(x, 0, .94f * h), shared ? stud : stud * .5f, 10.5f, Wood,
                 Mount::Housed);
            // A shared bracket spans a seam between head plates, so its cap remains visible.
            beam(p.at(x, 6, .81f * h), p.at(x, 11, .945f * h), shared ? stud * .88f : stud * .48f, 4, Wood,
                 shared ? Mount::Free : Mount::Bracket);
        }
    };
    for (const auto* bay : visible)
        frame(bay, false);
    for (const auto* window : glazedBases)
        frame(window, true);

    // At an outer corner the trim of both walls ends in a notch as deep as
    // it projects. Carry the courses of one wall round to the face of the
    // other and stand a post in the notch.
    std::map<Joint, std::size_t> starts;
    for (std::size_t i = 0; i < framed.size(); ++i)
        starts.emplace(joint(*framed[i].wall, -1), i);
    for (const auto& end : framed) {
        const auto& p = *end.wall;
        const Vec3 side = p.right();
        auto key = joint(p, 1);
        key[4] = std::lround(side.x * 1024);
        key[5] = std::lround(side.y * 1024);
        const auto next = starts.find(key);
        if (next == starts.end())
            continue;
        const Vec3 corner = p.at(.5f * p.width, 0, 0);
        const Vec3 notch = corner + (p.out + side) * 7.8f + kUp * (.5f * p.height);
        if (faces.occupied(notch, p.out, {7.6f, 7.6f, .45f * p.height}))
            continue;
        const auto& start = framed[next->second];
        const auto meet = [&](std::size_t a, std::size_t b) {
            edges[a].b += side * (edges[a].depth + .35f);
            edges[b].a += p.out * .35f;
        };
        for (std::size_t j = 0; j < 3; ++j)
            meet(end.first + j, start.first + j);
        if (!end.head || !start.head)
            continue;
        meet(end.head, start.head);
        const Vec3 foot = corner + side * 5.25f + kUp * (.17f * p.height);
        const Vec3 top = foot + kUp * (.77f * p.height);
        edges.push_back({foot, top, p.out, p.darkness, p.sector, 5.25f, 10.5f, Wood, false, Mount::Housed});
    }
    return visible;
}

void gallery(std::vector<Edge>& edges, const BuildingFaces& faces, const Panel& rail) {
    const auto along = [&](Vec3 p) { return glm::dot(p - rail.foot, rail.right()); };
    const auto behind = [&](Vec3 p) { return glm::dot(rail.foot - p, rail.out); };
    const float w = rail.width * 0.5f, h = rail.height;
    if (!std::ranges::any_of(faces.doors, [&](const Panel& door) {
            return glm::dot(rail.out, door.out) > 0.999f && std::abs(along(door.foot)) < w &&
                   behind(door.foot) >= 96 && behind(door.foot) <= 416 &&
                   std::abs(door.foot.z + door.height - rail.foot.z) < 12;
        }))
        return;
    std::vector<const Panel*> supports;
    for (const auto& p : faces.posts) {
        if (glm::dot(p.out, rail.out) > 0.999f && std::abs(along(p.foot)) < w && behind(p.foot) >= 0 &&
            behind(p.foot) <= 54 && std::abs(p.foot.z + p.height - rail.foot.z) < 2)
            supports.push_back(&p);
    }
    std::ranges::sort(supports, {}, [&](const Panel* p) { return along(p->foot); });
    if (supports.size() < 3 || along(supports.front()->foot) > -w + 48 ||
        along(supports.back()->foot) < w - 48)
        return;
    for (std::size_t i = 1; i < supports.size(); ++i) {
        const float span = along(supports[i]->foot) - along(supports[i - 1]->foot);
        if (span < 144 || span > 480)
            return;
    }
    const auto beam = [&](Vec3 a, Vec3 b, float width, float depth, Finish finish = Wood) {
        edges.push_back({a, b, rail.out, rail.darkness, rail.sector, width, depth, finish});
    };
    const auto at = [&](float x, float z) { return rail.at(x, 0, z); };
    beam(at(-w, 5), at(w, 5), 9, 18);
    beam(at(-w, h - 5), at(w, h - 5), 8, 21);
    beam(at(-w, h - 16), at(w, h - 16), 2, 17, Metal);
    for (std::size_t i = 0; i < supports.size(); ++i) {
        const auto& post = *supports[i];
        const float x = along(post.foot);
        beam(at(x, 0), at(x, h), 11, 16);
        beam(at(x, h - 2), at(x, h + 9), 14, 24);
        beam(at(x, h + 9), at(x, h + 13), 12, 21, Iron);
        // The face of the parapet stands forward of the real post.
        // Knee braces sit underneath it, in the plane of that post.
        const float y = -behind(post.foot) - post.width * 0.65f;
        beam(rail.at(x, y, -22), rail.at(x, y, 0), post.width * 0.68f, post.width);
        beam(rail.at(x, y, -27), rail.at(x, y, -21), post.width * 0.59f, post.width * 0.9f, Iron);
        for (const int step : {-1, 1}) {
            if ((step < 0 && i == 0) || (step > 0 && i + 1 == supports.size()))
                continue;
            const float next = along(supports[step < 0 ? i - 1 : i + 1]->foot);
            const float length = std::min(96.0f, 0.32f * std::abs(next - x));
            beam(rail.at(x, y, -std::min(0.25f * post.height, length)), rail.at(x + step * length, y, 0), 9,
                 17);
            const float m = (x + next) * 0.5f;
            beam(at(x, 13), at(m, h - 17), 5, 9);
            if (step > 0)
                beam(at(m, 10), at(m, h - 10), 6, 12);
        }
    }
}

// Return the shed roof to the wall, with a separate drip lip, exposed
// rafters and short brackets landing on the jambs, clear of the opening.
void porch(std::vector<Edge>& edges, const BuildingFaces& faces, const Panel& door, bool gable,
           Finish roofing) {
    const float w = door.width * 0.5f, h = door.height;
    const float run = std::clamp(door.width * 0.46f, 72.0f, 116.0f);
    const float rise = run * (gable ? 0.26f : 0.37f);
    if (faces.occupied(door.at(0, run * 0.5f + 2, h - 8), door.out, {w + 23, run * 0.5f, 62}))
        return;
    const auto at = [&](float x, float y, float z) { return door.at(x, y, h + z); };
    const auto beam = [&](Vec3 a, Vec3 b, Vec3 normal, float width, float depth, Finish f = Wood) {
        edges.push_back({a, b, normal, door.darkness, door.sector, width, depth, f});
    };
    const auto normal = glm::normalize(kUp * run + door.out * rise);
    const float step = run / 4;
    for (int i = 0; i < 4; ++i) {
        const float y = (i + 0.5f) * step;
        const float z = rise * (1 - y / run) + 3 - i;
        beam(at(-w - 21, y, z), at(w + 21, y, z), normal, std::hypot(step, rise / 4) * 0.5f + 1, 7, roofing);
        edges.back().shelter = true;
    }
    beam(at(-w - 22, run, 0), at(w + 22, run, 0), door.out, 5, 6, Iron);
    beam(at(-w - 16, run - 15, -8), at(w + 16, run - 15, -8), door.out, 7, 11);
    for (float sign : {-1.0f, 1.0f}) {
        const float x = sign * (w - 9);
        beam(at(x, 1, -6), at(x, run - 4, -6), kUp, 8, 9);
        beam(at(x, 8, -62), at(x, run - 19, -6), kUp, 7, 13);
        beam(at(x, 0, -69), at(x, 0, -59), door.out, 9, 18, Iron);
        for (const float r : {sign * (w + 11), sign * w * 0.37f})
            beam(at(r, 0, rise - 5), at(r, run, -5), normal, 6, 7);
    }
}

void chimney(std::vector<Spire>& towers, const Panel& door, Vec3 foot, Vec3 along, float width,
             float height) {
    // Square shaft and weathering, corbelled cap, then one or two hollow
    // clay pots. The square's radial is a corner, not the face normal.
    const Vec3 diagonal = along + glm::cross(kUp, along);
    const float r = width * 0.5f;
    towers.push_back({foot,
                      diagonal,
                      4,
                      door.darkness,
                      door.sector,
                      {{-46, 0, Iron},
                       {-46, r + 7, Iron},
                       {5, r + 7, Iron},
                       {12, r, Iron},
                       {height - 23, r, Brick},
                       {height - 18, r + 4, Brick},
                       {height - 11, r + 4, Brick},
                       {height - 8, r + 9, Stone},
                       {height, r + 9, Stone},
                       {height + 3, r + 6, Stone},
                       {height + 3, 0, Stone}},
                      {{-46, r + 7}, {height + 3, r + 7}, {height + 43, r}}});
    const int pots = width >= 76 ? 2 : 1;
    for (int i = 0; i < pots; ++i) {
        const Vec3 base = foot + along * ((i - 0.5f * (pots - 1)) * r) + kUp * (height + 2);
        towers.push_back({base,
                          along,
                          10,
                          door.darkness,
                          door.sector,
                          {{0, 0, Brick},
                           {0, 17, Brick},
                           {6, 17, Brick},
                           {11, 14, Brick},
                           {32, 12, Brick},
                           {35, 15, Brick},
                           {41, 15, Brick},
                           {41, 10, Brick},
                           {21, 10, Soot},
                           {21, 0, Soot}}});
    }
}

void lantern(std::vector<Edge>& edges, std::vector<Spire>& towers, const Panel& door, Vec3 foot, Vec3 along) {
    // Open timber lantern above the main hall. The wide foot penetrates
    // both slopes and the top and bottom plates bear on the same posts.
    towers.push_back({foot,
                      along,
                      8,
                      door.darkness,
                      door.sector,
                      {{-62, 0, Slate},
                       {-62, 104, Slate},
                       {7, 104, Slate},
                       {25, 80, Slate},
                       {35, 80, Wood},
                       {38, 73, Metal},
                       {38, 0, Wood}},
                      {{-62, 104}, {143, 104}, {257, 23}, {319, 12}}});
    for (int i = 0; i < 8; ++i) {
        const float angle = i * std::numbers::pi_v<float> / 4;
        const Vec3 out = along * std::cos(angle) + glm::cross(kUp, along) * std::sin(angle);
        const Vec3 p = foot + out * 54.0f;
        edges.push_back({p + kUp * 37.0f, p + kUp * 120.0f, out, door.darkness, door.sector, 7, 14, Wood});
    }
    towers.push_back({foot,
                      along,
                      8,
                      door.darkness,
                      door.sector,
                      {{119, 0, Wood},
                       {119, 78, Wood},
                       {132, 78, Wood},
                       {137, 103, Iron},
                       {143, 103, Metal},
                       {176, 64, Slate},
                       {254, 9, Slate},
                       {266, 6, Metal},
                       {274, 13, Metal},
                       {285, 10, Metal},
                       {319, 0, Metal}}});
}

void roofline(std::vector<Edge>& edges, std::vector<Spire>& towers, const BuildingFaces& faces,
              const Pitch& a, const Pitch& b) {
    const auto along = glm::cross(kUp, a.out);
    const float gap = glm::dot(a.left - b.right, a.out);
    if (glm::dot(a.out, b.out) > -0.999f || std::abs(a.left.z - b.right.z) > 1.5f ||
        std::abs(a.eaveL.z - b.eaveR.z) > 24 || gap < -1.5f || gap > 160 ||
        glm::length(a.left - b.right - a.out * gap) > 2 || glm::length(a.right - b.left - a.out * gap) > 2)
        return;
    const auto middle = (a.left + a.right + b.left + b.right) * 0.25f;
    // Clipped ridges must be bridged by a real flat capping face.
    if (gap > 2 && !faces.capped(middle))
        return;
    const float ridge = glm::dot(a.right - a.left, along);
    const float run = glm::dot(a.eaveL - b.eaveR, a.out) * 0.5f;
    const float span = glm::dot(a.eaveR - a.eaveL, along);
    const float rise = middle.z - std::min(a.eaveL.z, b.eaveL.z);
    const float slope = rise / (run - gap * 0.5f);
    const Panel* entrance = nullptr;
    bool end = false;
    float depth = 0;
    for (const auto& door : faces.doors) {
        const auto d = door.foot - middle;
        const float head = -d.z - door.height - rise;
        const float x = glm::dot(d, along), y = glm::dot(d, a.out);
        if (head < -8 || head > 64 || std::abs(y) > run + 12)
            continue;
        const float facing = glm::dot(door.out, along);
        const bool gable = std::abs(facing) > 0.999f;
        const float left = glm::dot(a.eaveL - middle, along);
        const float right = left + span;
        if (x < left - 84 || x > right + 84)
            continue;
        const float overhang =
            gable ? (facing > 0 ? right - x : x - left) : run - y * glm::dot(door.out, a.out);
        if (overhang < -84 || overhang > std::min(280.0f, (gable ? span * 0.35f : run * 0.45f)) ||
            (!gable && std::abs(glm::dot(door.out, a.out)) < 0.999f))
            continue;
        if (!entrance || overhang < depth) {
            entrance = &door;
            end = gable;
            depth = overhang;
        }
    }
    if (!entrance)
        return;
    const auto& door = *entrance;
    const bool clay = a.finish == StreetFinish::Roof && b.finish == StreetFinish::Roof;
    if (depth < 12)
        porch(edges, faces, door, end && gap < 2, clay ? Clay : Slate);
    const auto beam = [&](Vec3 l, Vec3 r, Vec3 normal, float width, float height, Finish finish) {
        edges.push_back({l, r, normal, door.darkness, door.sector, width, height, finish});
    };
    for (const auto& side : {a, b}) {
        const auto lip = side.out * 12.0f - kUp * 6.0f;
        beam(side.eaveL + lip, side.eaveR + lip, kUp, 8, 9, Iron);
        const auto bead = lip + side.out * 7.0f + kUp * 7.0f;
        beam(side.eaveL + bead, side.eaveR + bead, kUp, 2, 4, Metal);
        if (end && gap < 2 && std::abs(depth) < 8) {
            const bool right = glm::dot(door.out, glm::cross(kUp, side.out)) > 0;
            const auto eave = right ? side.eaveR : side.eaveL;
            const auto top = right ? side.right : side.left;
            const auto shift = door.out * 36.0f;
            if (std::abs(glm::dot(eave - top, door.out)) > 2)
                continue;
            const auto start = eave + (eave - top) * (5.0f / (top.z - eave.z));
            beam(start, top, door.out, 10, 38, Wood);
            beam(start + shift, top + shift, door.out, 4, 6, Metal);
        }
    }
    if (gap < 2) {
        const auto drop = [](const Pitch& p) {
            return (p.left.z - p.eaveL.z) / std::max(1.f, glm::dot(p.eaveL - p.left, p.out));
        };
        Caps caps{11, clay ? 5.2f : 4.4f, std::max(drop(a), drop(b)), clay ? Fired : Cleft};
        Vec3 left = a.left, right = a.right;
        if (coursedRoof(a.finish) && coursedRoof(b.finish)) {
            left -= along * 2.5f;
            right += along * 2.5f;
        } else {
            // The boards of an unknown roof stand up along its ridge. Lay a
            // beam over them for the caps to ride on.
            beam(left - kUp * 3.0f, right - kUp * 3.0f, kUp, 16, 17, Slate);
            left += kUp * 15.0f;
            right += kUp * 15.0f;
            caps.fall = .3f;
        }
        capTiles(edges, left, right, caps, door.darkness, door.sector);
    }
    if (span >= 1280 && ridge >= 480 && run >= 384 && slope < 0.53f && gap < 2 &&
        !faces.occupied(middle + kUp * 164.0f, a.out, {108, 108, 162})) {
        lantern(edges, towers, door, middle, along);
        return;
    }
    // An existing short stack on a broad, clipped ridge gets a new head
    // on its own footprint, never a second chimney next to it.
    if (gap > 2) {
        for (const auto& stack : faces.stacks) {
            const auto centre = stack.foot - stack.out * (stack.width * 0.5f);
            if (std::abs(stack.foot.z - middle.z) > 1.5f || std::abs(stack.width - gap) > 2 ||
                std::abs(glm::dot(centre - middle, a.out)) > 2 ||
                std::abs(glm::dot(centre - middle, along)) + stack.width * 0.5f > ridge * 0.5f + 2)
                continue;
            const auto top = centre + kUp * stack.height;
            if (!faces.occupied(top + kUp * 75.0f, a.out, {gap * 0.6f, gap * 0.6f, 73}))
                chimney(towers, door, top, along, gap - 8, 72);
            return;
        }
    }
    const float width = std::clamp(run * 0.29f, 54.0f, 88.0f);
    const Vec3 foot = middle + along * std::copysign(ridge * 0.29f, glm::dot(door.foot - middle, along));
    if (slope < 0.78f && (gap <= 2 || faces.capped(foot)) &&
        !faces.occupied(foot + kUp * 108.0f, a.out, {width * 0.7f, width * 0.7f, 106}))
        chimney(towers, door, foot, along, width, std::clamp(rise * 0.89f, 96.0f, 162.0f));
}

// Follow a barrel vault down from the flat crown to the recessed door.
// Successive panels must share their entire edge and turn progressively
// steeper. A flat terrace or an isolated ramp cannot support a dome.
void vaultedHall(std::vector<Edge>& edges, std::vector<Spire>& towers, const BuildingFaces& faces,
                 const Deck& roof) {
    if (roof.width < 384 || roof.width > 704 || roof.length < 1.4f * roof.width ||
        roof.length > 3 * roof.width)
        return;
    for (const auto& door : faces.doors) {
        const auto middle = roof.centre - door.foot;
        if (std::abs(glm::dot(roof.along, door.out)) < 0.999f ||
            std::abs(glm::dot(middle, door.right())) > 8 || std::abs(middle.z - 2 * door.height) > 24 ||
            std::abs(roof.width - 2 * door.width) > 32)
            continue;
        Vec3 cursor = roof.centre + door.out * (0.5f * roof.length);
        float gradient = 0;
        int panels = 0;
        for (;;) {
            const auto segment = std::ranges::find_if(faces.vaults, [&](const Pitch& p) {
                return glm::dot(p.out, door.out) > 0.999f &&
                       glm::length((p.right + p.left) * 0.5f - cursor) < 2 &&
                       std::abs(glm::length(p.right - p.left) - roof.width) < 2;
            });
            if (segment == faces.vaults.end())
                break;
            const auto next = (segment->eaveL + segment->eaveR) * 0.5f;
            const float pitch = (cursor.z - next.z) / glm::dot(next - cursor, door.out);
            if (pitch <= gradient)
                break;
            gradient = pitch;
            cursor = next;
            ++panels;
        }
        const float recess = glm::dot(cursor - door.foot, door.out);
        if (panels < 3 || std::abs(cursor.z - door.foot.z - door.height) > 2 ||
            recess < 0.65f * door.height || recess > 1.4f * door.height)
            continue;
        const float r = roof.width * 0.375f;
        if (faces.occupied(roof.centre + kUp * (1 + 1.3f * r), door.out, {r, r, 1.3f * r}))
            continue;
        // Masonry drum, recessed lights and separate ribs along the patinated roof.
        const auto drum = roof.centre;
        towers.push_back({drum,
                          door.out,
                          16,
                          roof.darkness,
                          roof.sector,
                          {{-4, 0, Stone},
                           {-4, r, Stone},
                           {r * 0.08f, r, Stone},
                           {r * 0.14f, r * 0.87f, Stone},
                           {r * 0.22f, r * 0.87f, Stone},
                           {r * 0.25f, r * 0.72f, Iron},
                           {r * 0.72f, r * 0.72f, Soot},
                           {r * 0.74f, r * 0.92f, Stone},
                           {r * 0.82f, r * 0.92f, Stone},
                           {r * 0.84f, r, Metal},
                           {r * 1.05f, r * 0.96f, Copper},
                           {r * 1.37f, r * 0.83f, Copper},
                           {r * 1.63f, r * 0.61f, Copper},
                           {r * 1.82f, r * 0.35f, Copper},
                           {r * 1.9f, r * 0.16f, Copper},
                           {r * 1.96f, r * 0.16f, Metal},
                           {r * 2.1f, r * 0.08f, Iron},
                           {r * 2.16f, r * 0.13f, Metal},
                           {r * 2.23f, r * 0.08f, Metal},
                           {r * 2.5f, 0, Metal}},
                          {{-4, r},
                           {r * 1.05f, r},
                           {r * 1.48f, r * 0.83f},
                           {r * 1.91f, r * 0.32f},
                           {r * 2.5f, r * 0.07f}}});
        const auto& profile = towers.back().profile;
        for (int i = 0; i < 16; ++i) {
            const float angle = i * std::numbers::pi_v<float> / 8;
            const auto out = door.out * std::cos(angle) + door.right() * std::sin(angle);
            const auto foot = drum + out * (0.71f * r);
            edges.push_back({foot + kUp * (0.21f * r), foot + kUp * (0.75f * r), out, roof.darkness,
                             roof.sector, r * 0.055f, 0.15f * r, Stone});
            const auto rib = [&](std::size_t j) {
                return drum + out * profile[j].radius + kUp * profile[j].z;
            };
            for (std::size_t j = 9; j < 14; ++j)
                edges.push_back({rib(j), rib(j + 1), out, roof.darkness, roof.sector, 3, 5, Metal});
        }
        for (float sign : {-1.0f, 1.0f}) {
            const auto base = door.at(sign * 0.75f * door.width, recess - 18, 0);
            const auto h = door.height;
            towers.push_back({base,
                              door.right(),
                              10,
                              door.darkness,
                              door.sector,
                              {{0, 0, Stone},
                               {0, 36, Stone},
                               {17, 36, Stone},
                               {28, 28, Stone},
                               {34, 30, Metal},
                               {39, 24, Stone},
                               {h - 40, 22, Stone},
                               {h - 33, 26, Metal},
                               {h - 21, 30, Stone},
                               {h - 19, 38, Stone},
                               {h, 38, Stone},
                               {h, 0, Stone}}});
        }
        const auto half = door.right() * (0.5f * roof.width);
        edges.push_back({cursor - half, cursor + half, door.out, door.darkness, door.sector, 12, 20, Stone});
        return;
    }
}

// Trace the eight actual hips, allowing a tiny flat at the apex. Each
// eave must be backed by a parallel wall on the same level. Broken rings,
// squat kiosks and unconnected terrain triangles get no tower fittings.
void watchtower(std::vector<Edge>& edges, std::vector<Spire>& towers, const BuildingFaces& faces,
                std::size_t first) {
    std::array<const Pitch*, 8> ring{};
    std::array<const Panel*, 8> supports{};
    std::array<float, 8> offset{};
    const auto begin = faces.hips.begin() + static_cast<std::ptrdiff_t>(first);
    auto current = begin;
    const auto root = current->eaveL;
    const auto& initial = *current;
    Vec3 apex(0);
    unsigned tall = 0;
    float low = root.z;
    const Panel* wall = nullptr;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const auto& side = *current;
        ring[i] = &side;
        if (std::abs(initial.left.z - side.left.z) > 2 || glm::length(initial.left - side.left) > 100)
            return;
        apex += side.left;
        const auto mid = (side.eaveL + side.eaveR) * 0.5f;
        wall = nullptr;
        for (const auto& p : faces.walls) {
            const auto delta = mid - p.foot;
            const float depth = glm::dot(delta, side.out);
            if (glm::dot(p.out, side.out) < 0.999f || std::abs(p.height - delta.z) > 2 || depth < 8 ||
                depth > 72 || std::abs(glm::dot(delta, p.right())) > p.width * 0.5f + 2)
                continue;
            wall = &p;
            supports[i] = wall;
            offset[i] = depth;
            tall += p.height >= 420;
            low = i == 0 ? p.foot.z : std::max(low, p.foot.z);
            break;
        }
        if (!wall)
            return;
        if (i + 1 == ring.size()) {
            if (glm::length(side.eaveR - root) > 2 || glm::length(side.right - initial.left) > 2 || tall < 3)
                return;
        } else {
            // Start each ring only at its first face in the mesh.
            current = std::find_if(begin + 1, faces.hips.end(), [&](const Pitch& p) {
                return glm::length(side.eaveR - p.eaveL) < 2 && glm::length(side.right - p.left) < 2 &&
                       glm::dot(side.out, p.out) > 0.45f && glm::dot(side.out, p.out) < 0.88f;
            });
            if (current == faces.hips.end() || std::ranges::find(ring, &*current) != ring.end())
                return;
        }
    }
    apex *= 0.125f;
    if (!wall || faces.occupied(apex + kUp * 106.0f, initial.out, {76, 76, 104}))
        return;
    const bool keep = glm::length(apex - initial.left) > 12;
    if (keep && !faces.capped(apex))
        return;
    const auto beam = [&](Vec3 a, Vec3 b, Vec3 normal, float width, float depth, Finish finish) {
        edges.push_back({a, b, normal, wall->darkness, wall->sector, width, depth, finish});
    };
    // Sink the flashing far enough for its entire footprint to meet even
    // a sharply pitched roof. A flat crown already covers part of the run.
    float seat = 12;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const auto& side = *ring[i];
        const auto out = side.out;
        const float run = glm::dot(side.eaveL - side.left, out);
        const float distance = std::max(0.0f, 62 - glm::dot(side.left - apex, out));
        seat = std::max(seat, 8 + distance * (side.left.z - side.eaveL.z) / run);
        const auto l = side.eaveL - out * offset[i], r = side.eaveR - out * offset[i];
        const auto& support = *supports[i];
        const bool glazed = support.bays != 0;
        const Vec3 lip = kUp * (glazed ? 12.0f : 17.0f);
        const Vec3 bead = kUp * (glazed ? 20.0f : 38.0f);
        beam(l - lip, r - lip, out, glazed ? 9.f : 15.f, offset[i] + 4, Stone);
        beam(l - bead, r - bead, out, glazed ? 2.f : 5.f, offset[i] * 0.75f, Iron);
        beam(side.eaveL, side.left, glm::normalize(out + kUp), 7, 10, keep ? Copper : Iron);
        // Over glazing the stone corbels sit on the jambs. Do not put a
        // tooth on a partial bay where the painted opening can be off-centre.
        const int teeth =
            glazed ? support.bays + 1 : std::clamp(static_cast<int>(glm::length(r - l) / 88), 2, 5);
        for (int k = 0; k < teeth; ++k) {
            const auto p = glazed ? support.at(support.width * (static_cast<float>(k) / support.bays - 0.5f),
                                               0, support.height)
                                  : l + (r - l) * ((k + 0.5f) / teeth);
            beam(p - kUp * 76.0f, p - bead + out * (offset[i] * 0.5f), out, glazed ? 7.f : 12.f, 13, Stone);
        }
        if (keep && tall == 8) {
            const auto drop = kUp * (root.z - low - 20);
            beam(l - drop, r - drop, out, 12, 22, Stone);
            // Continue horizontal stone courses on the narrower shaft.
            // Stop above the doorway and require a matching wall under each bay.
            for (const auto& base : faces.walls) {
                if (base.bays || base.height < 1024 || glm::dot(base.out, out) < 0.999f ||
                    std::abs(base.foot.z + base.height - low) > 2)
                    continue;
                const auto delta = support.foot - base.foot;
                const float setback = glm::dot(delta, out);
                if (setback < 16 || setback > 96 || std::abs(glm::dot(delta, base.right())) > 2)
                    continue;
                const auto half = base.right() * (base.width * 0.5f + 9);
                for (float storey : {0.84f, 1.68f}) {
                    const auto p = base.foot + kUp * (base.height - (root.z - low) * storey);
                    if (p.z < base.foot.z + 320)
                        continue;
                    beam(p - half, p + half, out, 13, 24, Stone);
                    beam(p - half - kUp * 16.0f, p + half - kUp * 16.0f, out, 3, 18, Iron);
                }
                break;
            }
        }
    }
    const float h = keep ? 186.0f : 118.0f;
    const auto finish = keep ? Copper : Slate;
    towers.push_back({apex,
                      initial.out,
                      8,
                      wall->darkness,
                      wall->sector,
                      {{-seat, 0, Iron},
                       {-seat, 61, Iron},
                       {5, 56, finish},
                       {12, 62, Metal},
                       {22, 62, Stone},
                       {h * 0.55f, 25, finish},
                       {h * 0.61f, 31, Metal},
                       {h * 0.72f, 19, Metal},
                       {h, 0, Iron}},
                      {{-seat, 62}, {22, 62}, {h * 0.65f, 33}, {h, 9}}});
}

// A lintel rests on two equal-height piers with tapered stone caps. Both
// must still be present and exposed. Keep all finials above the old wall.
void gate(std::vector<Edge>& edges, std::vector<Spire>& towers, const BuildingFaces& faces,
          const Deck& lintel) {
    if (lintel.length < 416 || lintel.length > 1024 || lintel.width < 24 || lintel.width > 56)
        return;
    const auto across = lintel.along;
    const auto out = glm::cross(kUp, across);
    std::array<Vec3, 2> caps;
    for (int i = 0; i < 2; ++i) {
        const auto end = lintel.centre + across * ((i - 0.5f) * lintel.length);
        const auto cap = std::ranges::find_if(faces.decks, [&](const Deck& d) {
            const auto gap = d.centre - end;
            return std::abs(d.length - lintel.width) < 2 && std::abs(d.width - lintel.width) < 2 &&
                   std::abs(glm::dot(gap, out)) < 2 &&
                   std::abs(glm::dot(gap, across) * (i ? 1 : -1) - 1.5f * lintel.width) < 2 &&
                   std::abs(gap.z - 3 * lintel.width) < 2;
        });
        if (cap == faces.decks.end() || faces.occupied(cap->centre + kUp * 48.0f, across, {36, 36, 46}))
            return;
        if (!std::ranges::any_of(faces.piers, [&](const Panel& p) {
                const auto top = p.foot + kUp * p.height - p.out * (1.5f * lintel.width);
                return std::abs(p.width - lintel.width) < 2 &&
                       glm::length(top + kUp * (3 * lintel.width) - cap->centre) < 2;
            }))
            return;
        caps[i] = cap->centre;
    }
    const float w = lintel.width;
    for (auto c : caps) {
        towers.push_back({c,
                          out,
                          8,
                          lintel.darkness,
                          lintel.sector,
                          {{-3.68f * w, 0, Stone},
                           {-3.68f * w, 1.67f * w, Stone},
                           {-3.38f * w, 1.93f * w, Stone},
                           {-3 * w, 1.93f * w, Stone},
                           {-2.92f * w, 1.8f * w, Metal},
                           {-2.86f * w, 1.72f * w, Iron},
                           {-0.1f * w, 0.83f * w, Slate},
                           {0, 0.98f * w, Metal},
                           {0.23f * w, 0.98f * w, Metal},
                           {0.46f * w, 0.37f * w, Iron},
                           {0.82f * w, 0.64f * w, Metal},
                           {1.16f * w, 0.46f * w, Metal},
                           {2.6f * w, 0, Iron}},
                          {{-0.1f * w, w}, {2.6f * w, 0.24f * w}}});
    }
    const auto half = across * (0.5f * lintel.length);
    edges.push_back({lintel.centre - half, lintel.centre + half, kUp, lintel.darkness, lintel.sector,
                     w * 0.72f, 14, Iron});
}

// Hip roofs often have a single apex repeated several times and an eave
// split at each wall joint. The two corner bays must actually carry it.
bool hipEave(std::vector<Edge>& edges, HipRoofs& roofs, std::span<const Vec3> outline, Vec3 normal, float low,
             float high, const WorldVertex& face, bool clay) {
    if (std::hypot(normal.x, normal.y) < .35f)
        return false;
    const Vec3 out = glm::normalize(Vec3(normal.x, normal.y, 0));
    const Vec3 across = glm::cross(kUp, out);
    const auto apex = *std::ranges::max_element(outline, {}, &Vec3::z);
    const auto [left, right] =
        std::ranges::minmax_element(outline, {}, [&](Vec3 p) { return glm::dot(p - apex, across); });
    const float width = glm::dot(*right - *left, across);
    const auto mid = (*right + *left) * .5f;
    if (width < 384 || width > 768 ||
        glm::length(apex - mid + out * (.5f * width) - kUp * (high - low)) > 1.5f)
        return false;
    int joints = 0;
    auto a = outline.back();
    for (auto b : outline) {
        if (b.z == low) {
            if (std::abs(glm::dot(b - mid, out)) > 1.5f)
                return false;
            if (a.z == low) {
                if (glm::length(b - a) < 128 || glm::dot(b - a, across) <= 0)
                    return false;
                ++joints;
            }
        } else if (glm::length(b - apex) > .01f || (a.z == low && a != *right))
            return false;
        a = b;
    }
    if (joints < 3)
        return false;

    std::array<const Panel*, 2> ends{};
    for (const auto* bay : roofs.supports) {
        const auto& p = bay->wall;
        if (glm::dot(p.out, out) < .999f || p.height < 224)
            continue;
        if (glm::length(p.at(-.5f * p.width, 0, p.height) - *left) < 1.5f)
            ends[0] = &p;
        if (glm::length(p.at(.5f * p.width, 0, p.height) - *right) < 1.5f)
            ends[1] = &p;
    }
    if (!ends[0] || !ends[1] || ends[0]->width + ends[1]->width > width + 1.5f)
        return false;
    roofs.rims[{apex.x, apex.y, apex.z}].push_back({*left, *right, &face, edges.size(), clay});
    // A slight kick at the foot of the roof throws water over the fascia.
    // Keep the projecting knees over posts, clear of the centre openings.
    const auto beam = [&](Vec3 l, Vec3 r, Vec3 n, float half, float depth, Finish finish) {
        edges.push_back({l, r, n, face.darkness, face.sector, half, depth, finish});
    };
    const auto course = [&](float y, float z, Vec3 n, float half, float depth, Finish finish) {
        const auto offset = out * y + kUp * z;
        beam(*left + offset, *right + offset, n, half, depth, finish);
    };
    // The upper edge of these slates or tiles ends flush with the pitch.
    course(9, -4, glm::normalize(kUp + .23f * out), 19.5f, 6, clay ? Clay : Slate);
    course(24, -5.5f, out, 4.5f, 6, Wood);
    course(29, -4.5f, out, 1.65f, 2.25f, Metal);
    for (const auto* p : ends) {
        for (float sign : {-1.f, 1.f}) {
            const auto top = p->at(sign * (.5f * p->width - 8), 0, p->height);
            const auto at = [&](float y, float z) { return top + out * y + kUp * z; };
            beam(at(6, -13), at(32, -18), kUp, 7, 11, Wood);
            beam(at(7.5f, -39), at(26, -15), out, 4, 5, Wood);
        }
    }
    return true;
}

// Four eaves around one apex make a whole roof. Carry each course round the
// corner to meet its neighbour, cap the hips and set a finial on the top.
void closeHips(std::vector<Edge>& edges, std::vector<Spire>& towers, const HipRoofs& roofs) {
    for (const auto& [key, rim] : roofs.rims) {
        const Vec3 apex(key[0], key[1], key[2]);
        if (rim.size() != 4) {
            // A roof left open keeps the plain boards along its sides.
            for (const auto& side : rim) {
                const auto& face = *side.face;
                const Vec3 normal(face.nx, face.ny, face.nz);
                const auto board = [&](Vec3 foot, Vec3 inward) {
                    const Vec3 in = 4.f * glm::normalize(inward);
                    edges.push_back({foot + in, apex + in, normal, face.darkness, face.sector, 4, 7, Wood});
                };
                board(side.left, glm::cross(apex - side.left, normal));
                board(side.right, glm::cross(normal, apex - side.right));
            }
            continue;
        }
        for (const auto& side : rim) {
            const auto& face = *side.face;
            const Vec3 across = glm::normalize(side.right - side.left);
            // How far each course stands out from the wall. The two ends at
            // a corner stop just inside the front of the other.
            constexpr std::array reach{27.6f, 29.6f, 30.9f};
            for (std::size_t i = 0; i < reach.size(); ++i) {
                edges[side.eave + i].a -= across * reach[i];
                edges[side.eave + i].b += across * reach[i];
            }
            // Each side brings the hip on its left. The lowest cap follows
            // the kick of the eave out over the corner. There the two courses
            // meet in a shallow valley, so its sides rise instead of falling.
            const Finish piece = side.clay ? Fired : Cleft;
            const Vec3 corner = side.left, hip = apex - corner;
            const Vec3 inward = glm::normalize(Vec3(hip.x, hip.y, 0));
            const Vec3 lip = corner - inward * 32.f - kUp, seat = corner + inward * 14.f + kUp * 6.4f;
            edges.push_back({lip, seat, kUp, face.darkness, face.sector, 8, 4.5f, piece, false, Mount::Saddle,
                             false, true, -1.3f});
            // The next one laps over it, and so on to the top. Both pitches
            // fall away from the hip at the same rate.
            const Vec3 axis = glm::normalize(hip), rise = glm::normalize(kUp - axis * axis.z);
            const Vec3 pitch(face.nx, face.ny, face.nz);
            const float fall = std::abs(glm::dot(glm::cross(rise, axis), pitch) / glm::dot(rise, pitch));
            const Vec3 first = corner + hip * (12 / glm::dot(hip, inward));
            capTiles(edges, first, apex, {10, side.clay ? 4.8f : 4.2f, fall, piece}, face.darkness,
                     face.sector);
        }
        const auto& face = *rim.front().face;
        towers.push_back({apex,
                          glm::normalize(Vec3(face.nx, face.ny, 0)),
                          6,
                          face.darkness,
                          face.sector,
                          {{-9, 0, Iron},
                           {-9, 21, Iron},
                           {5, 15, Iron},
                           {9, 5, Iron},
                           {16, 5, Iron},
                           {20, 9, Metal},
                           {26, 9, Metal},
                           {30, 4, Iron},
                           {52, 0, Iron}}});
    }
}

// The four supported eaves must close around the same apex. Measure the
// square in the entrance frame so material order cannot choose the flue side.
void cottageChimneys(std::vector<Spire>& towers, const BuildingFaces& faces, const HipRoofs& roofs,
                     std::vector<core::RoofChimney>& chimneys) {
    for (const auto& [key, rim] : roofs.rims) {
        if (rim.size() != 4)
            continue;
        const Vec3 apex(key[0], key[1], key[2]);
        u32 seed = 73856093u * static_cast<u32>(std::lround(apex.x)) ^
                   19349663u * static_cast<u32>(std::lround(apex.y));
        seed = (seed ^ (seed >> 13)) * 2246822519u;
        seed ^= seed >> 16;
        if (((seed >> 16) & 7u) >= 5)
            continue;
        // Keep the 68-unit flashing clear of the hip trim and leave room
        // for a 74-unit passage beyond the 36-unit cap on the eave side.
        constexpr float clearance = 112;
        const float offset = 88.f + 2.f * (seed & 15u);
        const auto fits = [&](const Panel& door) {
            const auto d = door.foot - apex;
            const float run = glm::dot(d, door.out), rise = -d.z - door.height;
            if (run < offset + clearance || std::abs(2 * rise - run) > 2 ||
                std::abs(glm::dot(d, door.right())) + .5f * door.width > run)
                return false;
            auto out = door.out;
            for (int side = 0; side < 4; ++side) {
                const Vec3 mid = apex + out * run - kUp * rise, across = glm::cross(kUp, out);
                if (!std::ranges::any_of(rim, [&](const HipSide& e) {
                        return glm::length(e.left - mid + across * run) < 1.5f &&
                               glm::length(e.right - mid - across * run) < 1.5f;
                    }))
                    return false;
                out = across;
            }
            return true;
        };
        const auto door = std::ranges::find_if(faces.doors, fits);
        if (door == faces.doors.end() || std::find_if(door + 1, faces.doors.end(), fits) != faces.doors.end())
            continue;
        const float height = 88.f + ((seed >> 8) & 31u);
        const auto across = door->right();
        const auto foot = apex + across * (seed >> 31 ? -offset : offset) - kUp * (.5f * offset);
        // Test from the buried base up to a party height above the pot.
        // Only the four pitches of this roof may enter the envelope.
        const float top = height + 43 + 192;
        if (faces.occupied(foot + kUp * (.5f * (top - 46)), door->out,
                           {clearance, clearance, .5f * (top + 46)}, rim))
            continue;
        const auto shaft = towers.size();
        chimney(towers, *door, foot, across, 54, height);
        const auto& hull = towers[shaft].hull;
        chimneys.push_back({foot, seed >> 31 ? -across : across, hull[1], hull.back()});
    }
}

// Whether the panel shows whole pictures of a narrow door, and so the rail
// of doorBay at its proper height.
bool wholeDoors(const MeshBatch& source, std::span<const u32> lines) {
    Vec2 least(1e30f), most(-1e30f);
    Vec3 low(1e30f), high(-1e30f);
    for (const u32 i : lines) {
        const auto& v = source.vertices[i];
        least = glm::min(least, Vec2(v.u, v.v));
        most = glm::max(most, Vec2(v.u, v.v));
        low = glm::min(low, Vec3(v.x, v.y, v.z));
        high = glm::max(high, Vec3(v.x, v.y, v.z));
    }
    const Vec2 pictures = most - least;
    const float width = glm::length(Vec2(high - low));
    return std::abs(pictures.y - 1) < .02f && std::abs(least.y - std::round(least.y)) < .02f &&
           pictures.x > .9f && width < .8f * pictures.x * (high.z - low.z);
}

// How the faces of a batch are drawn, and the entrances still to come.
struct Drawn {
    bool window = false;
    std::optional<StreetFinish> finish{};
    std::span<const DoorPanel> entrances{};
};

// The mesh builder records every closed polygon as a run of line pairs.
// Work on original edges only, independent of the triangle fan inside.
void mould(Edges& edges, u16 sector, const MeshBatch& source, std::span<const u32> lines, bool outdoors,
           const Drawn& drawn, std::vector<WindowOpening>& openings, HipRoofs* roofs = nullptr) {
    if (lines.size() < 6) {
        return;
    }
    const auto& first = source.vertices[lines.front()];
    const Vec3 normal(first.nx, first.ny, first.nz);
    if (glm::length(normal) < 0.9f || normal.z < -0.06f || normal.z > 0.985f) {
        return;
    }
    const bool roof = normal.z > 0.09f;
    if (roof && !outdoors) {
        return;
    }
    if (drawn.window && std::abs(normal.z) < 0.001f &&
        !std::ranges::binary_search(source.clickableFaces, lines.front())) {
        windows(edges, sector, source, lines, normal, drawn.entrances, openings);
        return;
    }
    const bool stone = drawn.finish && dressedStone(*drawn.finish);
    float low = first.z, high = first.z;
    Vec3 middle(0);
    std::vector<Vec3> corners;
    if (outdoors) {
        corners.reserve(lines.size() / 2);
    }
    for (std::size_t j = 0; j < lines.size(); j += 2) {
        const auto& v = source.vertices[lines[j]];
        low = std::min(low, v.z);
        high = std::max(high, v.z);
        middle += Vec3(v.x, v.y, v.z);
        if (outdoors) {
            corners.emplace_back(v.x, v.y, v.z);
        }
    }
    if (outdoors && std::abs(normal.z) < 0.001f && high - low >= 72) {
        const bool clickable = std::ranges::binary_search(source.clickableFaces, lines.front());
        const Look look{stone, drawn.finish == StreetFinish::Door && wholeDoors(source, lines)};
        // Do not run generic edge trim across an irregular entrance or a sign.
        if (frameWall(edges, sector, corners, first, normal, low, high, clickable, look) || clickable) {
            return;
        }
    }
    if (high - low < (roof ? 44 : 128)) {
        return;
    }
    const bool laid = coursedRoof(drawn.finish), clay = drawn.finish == StreetFinish::Roof;
    const bool joined = roofs && !roofs->supports.empty() &&
                        hipEave(edges[sector], *roofs, corners, normal, low, high, first, clay);
    if (roof && laid) {
        looseTiles(edges[sector], corners, source, lines, normal, low, high, clay);
    } else if (roof) {
        // A picture without courses of its own gets battens. The joined eave
        // is of slate, and so are the butts above it.
        roofCourses(edges, sector, corners, first, normal, low, high, joined ? Slate : Wood);
    }
    const Finish board = outdoors && !stone ? Wood : Stone, fillet = outdoors && !stone ? Metal : Stone;
    middle /= static_cast<float>(lines.size() / 2);
    for (std::size_t j = 0; j < lines.size(); j += 2) {
        const auto& v = source.vertices[lines[j]];
        const auto& other = source.vertices[lines[j + 1]];
        const Vec3 a(v.x, v.y, v.z), b(other.x, other.y, other.z);
        const float len = glm::length(b - a);
        if (len < 128 || len > 4608) {
            continue;
        }
        const auto axis = (b - a) / len;
        const auto cross = glm::cross(normal, axis);
        if (glm::length(cross) < 0.93f) {
            continue;
        }
        const Vec3 in = glm::normalize(cross) * (glm::dot(middle - a, cross) > 0 ? 1.0f : -1.0f);
        const auto add = [&](float start, float stop, float inset, float width, float depth, Finish finish) {
            const auto p = a + in * inset;
            edges[sector].push_back(
                {p + axis * start, p + axis * stop, normal, v.darkness, v.sector, width, depth, finish});
        };
        if (roof) {
            if (std::abs(axis.z) < 0.035f && std::abs(v.z - low) < 2) {
                if (joined)
                    continue;
                add(0, len, 6, 6, 11, Wood);
                add(0, len, 14, 2, 7, laid ? Iron : Metal);
                // Rafter tails beneath the lip, following the pitch.
                const int tails = std::clamp(static_cast<int>(len / 82.0f), 2, 16);
                for (int t = 0; t < tails; ++t) {
                    const auto p =
                        a + axis * (len * (static_cast<float>(t) + 0.5f) / static_cast<float>(tails));
                    edges[sector].push_back({p + in * 12.0f - normal * 8.0f, p - in * 15.0f - normal * 8.0f,
                                             normal, v.darkness, v.sector, 5, 8, Wood});
                }
            } else if (std::abs(axis.z) < 0.035f && std::abs(v.z - high) < 2) {
                // A strip of lead, low enough to lie under the caps of a ridge.
                if (laid)
                    add(0, len, 4, 4, 2, Iron);
                else
                    add(0, len, 6, 6, 9, Wood);
            } else if (std::abs(axis.z) > 0.18f && !joined) {
                // The sides of a hip are not its edges: closeHips caps them.
                add(0, len, 4, 4, laid ? 4.5f : 7.f, Wood);
            }
        } else if (std::abs(axis.z) < 0.022f && std::abs(v.z - high) < 2) {
            add(0, len, 7, 7, 9, board);
            add(0, len, 17, 3, 5, fillet);
            if (len > 235) {
                add(3, len - 3, 23, 1.8f, 3, Stone);
            }
        } else if (std::abs(axis.z) < 0.022f && std::abs(v.z - low) < 2) {
            add(0, len, 6, 6, 5, Stone);
        } else if (std::abs(axis.z) > 0.998f && len >= 187 && len < 2100 &&
                   glm::length(middle - a - axis * glm::dot(middle - a, axis)) > 75) {
            // One jamb per face. Keep the foot and capital short of the returns.
            // The corners of a wall of stone are dressed by quoins().
            if (axis.z < 0 || stone) {
                continue;
            }
            constexpr float kInset = 9.0f; // clear the opening even at the widest point
            add(13, len - 24, kInset, 6, outdoors ? 7.f : 4.f, board);
            add(10, 27, kInset, 8, 9, Stone);
            add(len - 36, len - 18, kInset, 9, 10, Stone);
            add(len - 40, len - 36, kInset, 8, 9, Metal);
        }
    }
}

// Three dressed limestone blocks per repeat. Vary their lengths and stagger
// the joints by half a block. Keep the same block across the U wrap.
Vec3 ashlar(u32 x, u32 y, float grain, float streak) {
    const u32 down = y + kCoursePixels - kFirstBed;
    const u32 row = down / kCoursePixels, h = down % kCoursePixels;
    constexpr u32 cuts[][4] = {
        {0, 30, 66, kTile}, {0, 35, 63, kTile}, {0, 32, 61, kTile}, {0, 29, 64, kTile}};
    const auto& ends = cuts[row % 4];
    const u32 s = (x + (row % 2) * 16 + (row / 2) * 3) % kTile;
    const u32 block = s < ends[1] ? 0 : s < ends[2] ? 1 : 2;
    const u32 left = s - ends[block], right = ends[block + 1] - s;
    const float tone = std::sin(2.4f * row + 4.1f * block);
    const float vein = std::sin(.63f * h + .9f * streak + 2 * tone + .45f * std::sin(.33f * left));
    const float edge = std::min({left, right, h, kCoursePixels - h}) + .75f * grain + .22f * vein;
    const float joint = std::clamp(1.32f - edge, 0.f, 1.f);
    const float bevel = std::max(0.f, 1.f - std::abs(edge - 1.7f));
    const float light = .98f + .075f * tone + .035f * vein + .04f * streak + .22f * grain;
    const Vec3 stone = Vec3(151, 140, 123) * (light + (h < 3 ? .09f : -.055f) * bevel);
    return glm::mix(stone, Vec3(88, 81, 70) * (1 + .22f * grain), joint);
}

// Two courses of split slates, and below them a single cleft face without a
// joint for everything that is cut from one piece.
Vec3 slates(u32 x, u32 y, float grain, float streak) {
    const Vec3 stone(91, 96, 101);
    if (y >= kTile / 2)
        return stone * (.99f + .07f * streak + .17f * grain);
    // strip() starts five texels down. The slates are as wide as on the roofs
    // and no two are alike. Here and there one is rusty.
    constexpr std::array<u32, 4> cuts{0, 33, 61, kTile};
    const u32 down = y < 5 ? 0 : y - 5, row = std::min(down / 21, 1u), h = down - 21 * row;
    const u32 s = (x + 17 * row) % kTile;
    const auto next = std::ranges::upper_bound(cuts, s);
    const auto slate = static_cast<float>(next - cuts.begin()), course = static_cast<float>(row);
    const float tone = std::sin(2.7f * slate + 4.3f * course);
    const float rust = .5f * glm::smoothstep(.5f, .95f, std::sin(5.1f * slate + 2.2f * course));
    const float shade = .97f + .11f * tone + .05f * streak + .17f * grain;
    // In the shade of the butts above, at the side joints, and on the lower
    // edge, where the weather has split off a paler rim.
    const float relief = h < 2 ? .50f : s == *(next - 1) ? .68f : h > 18 ? 1.08f : 1.f;
    return glm::mix(stone, Vec3(112, 96, 82), rust) * (shade * relief);
}

// Two courses of clay tiles with round ends, eight to a repeat as on the
// roofs, and below them the plain face of a single tile.
Vec3 clayTiles(u32 x, u32 y, float grain, float streak) {
    const Vec3 fired(138, 76, 53);
    if (y >= kTile / 2)
        return fired * (.98f + .06f * streak + .22f * grain);
    const u32 down = y < 5 ? 0 : y - 5, row = std::min(down / 21, 1u), h = down - 21 * row;
    const auto column = static_cast<float>(x / 12), course = static_cast<float>(row);
    const float side = (static_cast<float>(x % 12) - 5.5f) / 6;
    const float left = 20 - 5.5f * side * side - static_cast<float>(h); // until the tile ends
    const float moss = .4f * glm::smoothstep(.5f, .95f, std::sin(4.3f * column + 1.9f * course));
    const float shade = .96f + .10f * std::sin(2.9f * column + 3.7f * course) + .04f * streak + .2f * grain;
    const float relief = left < 0 ? .44f : h < 3 ? .64f : left < 1.5f ? 1.09f : 1.f;
    const float joint = std::abs(side) > .9f ? .78f : 1.f;
    return glm::mix(fired, Vec3(117, 94, 66), moss) * (shade * relief * joint);
}

// Oak fibres, from -1 to 1. They lie at uneven distances and wander together
// along the member, closing at the U wrap. An even wave looked like a comb.
float oakGrain(float u, float v) {
    const auto tone = [](float line) {
        const float wave = std::sin(line * 12.9898f + 4.1414f) * 437.585f;
        return wave - std::floor(wave);
    };
    const auto fibres = [&](float across) {
        const float line = std::floor(across), t = across - line;
        return 2 * glm::mix(tone(line), tone(line + 1), t * t * (3 - 2 * t)) - 1;
    };
    const float turn = 2 * std::numbers::pi_v<float> * u;
    const float lie = v + .035f * std::sin(turn) + .017f * std::sin(2 * turn + 8 * v);
    return .50f * fibres(6 * lie) + .32f * fibres(17 * lie + 40) + .18f * fibres(37 * lie + 90);
}
} // namespace

core::Image trimAtlas() {
    core::Image image(kTile, FinishCount * kTile);
    u32 seed = 72;
    for (u32 y = 0; y < kTile; ++y) {
        for (u32 x = 0; x < kTile; ++x) {
            seed = seed * 1664525u + 1013904223u;
            const float grain = static_cast<float>(seed >> 8) / 16777216.0f - 0.5f;
            const float u = static_cast<float>(x) / kTile, v = static_cast<float>(y) / kTile;
            const float rings =
                std::sin(65 * v + 2 * std::sin(6.283185f * u) + 0.5f * std::sin(31.4159f * u + 17 * v));
            const float streak = std::sin(25.1327f * u + 7 * v);
            const auto store = [&](u32 row, Vec3 c) {
                image.at(x, row * kTile + y) = {byte(c.r), byte(c.g), byte(c.b), 255};
            };
            store(Stone, Vec3(150, 135, 113) * (0.94f + 0.07f * streak + 0.30f * grain) * (x < 2 ? 0.6f : 1));
            store(Ashlar, ashlar(x, y, grain, streak));
            const float fibre = oakGrain(u, v);
            // The widest gaps between the fibres have dried into cracks.
            const float crack = glm::smoothstep(0.48f, 0.78f, -fibre);
            store(Wood, Vec3(99, 71, 47) * (0.97f + 0.20f * fibre - 0.26f * crack + 0.14f * grain));
            store(Metal,
                  Vec3(186, 131, 68) * (0.85f + 0.11f * streak + 0.17f * grain + 0.21f * std::sin(3 * v)));
            const auto row = y / 12;
            const auto bond = (x + 16 * (row % 2)) % kTile;
            const float age = std::sin(3.1f * (bond / 32) + 4.4f * row);
            const bool joint = y % 12 == 0 || bond % 32 == 0;
            store(Brick, (joint ? Vec3(156, 132, 102) : Vec3(147, 78, 51) * (0.91f + 0.13f * age)) *
                             (0.97f + 0.26f * grain + 0.05f * streak));
            store(Slate, slates(x, y, grain, streak));
            store(Clay, clayTiles(x, y, grain, streak));
            store(Iron, Vec3(72, 68, 60) * (0.93f + 0.12f * streak + 0.32f * grain));
            store(Soot, y < 48 ? Vec3(33, 25, 20) * (0.9f + 0.25f * grain)
                               : kGarden[(y - 48) / 24 * 3 + x / 32] * (1.f + .06f * grain));
            store(Copper, Vec3(68, 110, 101) * (0.96f + 0.16f * grain + 0.071f * streak + 0.05f * rings));
        }
    }
    return image;
}

core::Image surfaceMap(const core::Image& base, bool terrain, bool trim) {
    if (base.empty()) {
        return {};
    }
    const u32 w = base.width(), h = base.height();
    core::Image result(w, h);
    for (u32 y = 0; y < h; ++y) {
        for (u32 x = 0; x < w; ++x) {
            const auto p = base.at(x, y);
            const float value = luminance(p);
            const auto at = [&](u32 i, u32 j) {
                const auto q = base.at(i, j);
                return q.a == 0 ? value : luminance(q);
            };
            const float dx = at((x + w - 1) % w, y) - at((x + 1) % w, y);
            const float dy = at(x, (y + h - 1) % h) - at(x, (y + 1) % h);
            const auto n = glm::normalize(Vec3(dx, dy, terrain ? 1.15f : 0.74f));
            const auto band = y * FinishCount / h;
            const bool metal = trim && (band == Metal || band == Iron || band == Copper);
            const float rough =
                metal ? (band == Copper ? 0.56f : 0.31f)
                      : (terrain ? 0.90f : 0.81f) - 0.27f * value + 0.24f * (std::abs(dx) + std::abs(dy));
            // Split slate has the sheen that streetSurfaceMap gives the roofs.
            // Without it every cap and loose slate looked like a hole.
            const float sheen = trim && band == Slate ? 0.11f : 0.0f;
            result.at(x, y) = {byte(128 + n.x * 127), byte(128 + n.y * 127),
                               byte(std::min(0.98f, rough - sheen) * 255), static_cast<u8>(metal ? 226 : 1)};
        }
    }
    return result;
}

u32 partitionPaving(const WorldMesh& mesh, const MeshBatch& batch, std::vector<u32>& indices) {
    if (!mesh.faces.empty() || !batch.terrain || batch.water || batch.colorKey || !batch.animation.empty() ||
        batch.sectors.size() != 1 || batch.sectors.front().firstIndex != 0 ||
        batch.sectors.front().indexCount != batch.indices.size() || batch.indices.size() % 6 != 0) {
        return 0;
    }
    // Signs also trigger events. Use tall, vertical panels and measure from
    // their thresholds so upstairs doors do not pave the ground below.
    struct Entrance {
        Vec3 foot;
        Vec2 outward;
    };
    std::vector<Entrance> entrances;
    for (const auto& b : mesh.batches) {
        if (b.terrain || b.water || b.colorKey || !b.animation.empty()) {
            continue;
        }
        std::size_t cursor = 0;
        for (const auto first : b.clickableFaces) {
            const auto& v = b.vertices[first];
            if (std::abs(v.nz) > 0.001f) {
                continue;
            }
            while (cursor < b.lines.size() && b.lines[cursor] != first) {
                cursor += 2;
            }
            Vec3 low(v.x, v.y, v.z), high = low;
            for (; cursor + 1 < b.lines.size(); cursor += 2) {
                const auto& point = b.vertices[b.lines[cursor]];
                const Vec3 p(point.x, point.y, point.z);
                low = glm::min(low, p);
                high = glm::max(high, p);
                if (b.lines[cursor + 1] == first) {
                    break;
                }
            }
            if (high.z - low.z >= 168 && glm::length(Vec2(high - low)) >= 96) {
                entrances.push_back(
                    {{(low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f, low.z}, {v.nx, v.ny}});
            }
        }
    }
    if (entrances.size() < 2) {
        return 0;
    }
    const auto plaza = [&](Vec3 centre) {
        constexpr float cell = data::kOdmCellSize;
        const Entrance* first = nullptr;
        for (const auto& entry : entrances) {
            const Vec2 d(centre - entry.foot);
            if (std::abs(centre.z - entry.foot.z) > 96 || glm::dot(d, d) > 9 * cell * cell ||
                glm::dot(d, entry.outward) < 0) {
                continue;
            }
            if (!first) {
                first = &entry;
            } else if (glm::length(Vec2(entry.foot - first->foot)) >= cell) {
                return true;
            }
        }
        return false;
    };
    // Outdoor terrain uses one fan of two triangles per grid cell. Move
    // both together, preserving the original diagonal, winding and UVs.
    u32 count = 0;
    for (std::size_t i = batch.indices.size(); i != 0; i -= 6) {
        const auto& a = batch.vertices[batch.indices[i - 6]];
        const auto& b = batch.vertices[batch.indices[i - 5]];
        const auto& c = batch.vertices[batch.indices[i - 4]];
        const auto& d = batch.vertices[batch.indices[i - 1]];
        if (a.z != b.z || a.z != c.z || a.z != d.z || !plaza({(a.x + c.x) * 0.5f, (a.y + c.y) * 0.5f, a.z})) {
            continue;
        }
        if (!count) {
            indices = batch.indices;
        }
        count += 6;
        auto* end = indices.data() + i;
        auto* target = indices.data() + indices.size() - count;
        if (end - 6 != target) {
            std::swap_ranges(end - 6, end, target);
        }
    }
    return count;
}

std::size_t addArchitecture(WorldMesh& mesh, std::span<const data::DlvDoor> doors,
                            const std::function<bool(std::string_view)>& window,
                            std::vector<std::array<Vec3, 3>>* solids,
                            std::vector<std::array<Vec3, 3>>* shelters) {
    return addArchitecture(mesh, doors, window, solids, shelters, {});
}

std::size_t addArchitecture(WorldMesh& mesh, std::span<const data::DlvDoor> doors,
                            const std::function<bool(std::string_view)>& window,
                            std::vector<std::array<Vec3, 3>>* solids,
                            std::vector<std::array<Vec3, 3>>* shelters, const TimberWalls& timber) {
    if (std::ranges::any_of(mesh.batches, [](const auto& b) { return b.texture == kTrimTexture; })) {
        return 0;
    }
    std::set<std::pair<std::size_t, u32>> moving;
    for (const auto& door : doors) {
        for (auto id : door.faces) {
            if (id < mesh.faces.size()) {
                moving.emplace(mesh.faces[id].batch, mesh.faces[id].first);
            }
        }
    }
    Edges edges;
    std::vector<Panel> planters;
    std::map<u16, BuildingFaces> buildings;
    std::map<u16, std::vector<Spire>> towers;
    for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
        const auto& source = mesh.batches[b];
        if (source.terrain || source.colorKey || source.water || !source.animation.empty()) {
            continue;
        }
        const bool glazed = mesh.faces.empty() && window && window(source.texture);
        const bool framed = mesh.faces.empty() && !glazed && timber.matches && timber.matches(source.texture);
        Drawn drawn{.window = glazed, .entrances = timber.entrances};
        if (mesh.faces.empty() && timber.drawn)
            drawn.finish = timber.drawn(source.texture);
        for (const auto& range : source.sectors) {
            const auto lines = std::span(source.lines).subspan(range.firstLine, range.lineCount);
            std::size_t first = 0;
            for (std::size_t j = 1; j < lines.size(); j += 2) {
                if (lines[j] != lines[first]) {
                    continue;
                }
                if (!moving.contains({b, lines[first]})) {
                    const auto outline = lines.subspan(first, j + 1 - first);
                    bool fitted = false;
                    if (mesh.faces.empty() && outline.size() >= 6) {
                        auto& faces = buildings[range.sector];
                        faces.inspect(source, outline, glazed, drawn.finish);
                        fitted = framed && timberBays(faces.timber, source, outline);
                        if (glazed && timber.matches)
                            timberBays(faces.windows, source, outline);
                        // Roof and supporting panels can arrive in either material order.
                        const auto& v = source.vertices[lines[first]];
                        if (timber.matches && !glazed && !fitted && outline.size() >= 10 && v.nz > .87f &&
                            v.nz < .92f && !std::ranges::binary_search(source.clickableFaces, lines[first])) {
                            faces.eaves.push_back({&source, outline, drawn.finish});
                            fitted = true;
                        }
                    }
                    if (!fitted)
                        mould(edges, range.sector, source, outline, mesh.faces.empty(), drawn, mesh.windows);
                }
                first = j + 1;
            }
        }
    }
    for (const auto& [sector, faces] : buildings) {
        auto& list = edges[sector];
        auto& forms = towers[sector];
        const auto supports = frameTimber(list, faces, timber, planters);
        HipRoofs roofs{supports, {}};
        for (const auto& eave : faces.eaves)
            mould(edges, sector, *eave.source, eave.outline, true, {.finish = eave.finish}, mesh.windows,
                  &roofs);
        closeHips(list, forms, roofs);
        quoins(list, faces);
        cottageChimneys(forms, faces, roofs, mesh.chimneys);
        for (std::size_t i = 0; i < faces.hips.size(); ++i)
            watchtower(list, forms, faces, i);
        for (const auto& deck : faces.decks) {
            gate(list, forms, faces, deck);
            vaultedHall(list, forms, faces, deck);
        }
        for (const auto& rail : faces.rails)
            gallery(list, faces, rail);
        for (std::size_t i = 0; i < faces.slopes.size(); ++i) {
            for (std::size_t j = i + 1; j < faces.slopes.size(); ++j)
                roofline(list, forms, faces, faces.slopes[i], faces.slopes[j]);
        }
        if (list.empty() && forms.empty())
            edges.erase(sector);
    }
    if (edges.empty()) {
        return 0;
    }
    auto& batch = mesh.batches.emplace_back();
    batch.texture = kTrimTexture;
    // Six bevelled sides and two end caps per member. Large towns can
    // otherwise reallocate these buffers at tens of megabytes apiece.
    std::size_t members = 0;
    for (const auto& group : edges) {
        members += group.second.size();
        for (const auto& tower : towers[group.first])
            members += (tower.profile.size() * static_cast<std::size_t>(tower.sides) + 8) / 9;
    }
    batch.vertices.reserve(36 * members + 420 * planters.size());
    batch.indices.reserve(60 * members + 840 * planters.size());
    batch.lines.reserve(12 * (members + planters.size()));
    for (const auto& [sector, list] : edges) {
        const auto start = static_cast<u32>(batch.indices.size()),
                   outline = static_cast<u32>(batch.lines.size());
        for (const auto& edge : list) {
            extrude(batch, edge, shelters);
        }
        for (const auto& tower : towers[sector])
            turn(batch, tower, solids);
        if (sector == 0)
            for (const auto& sill : planters)
                planter(batch, sill);
        batch.sectors.push_back({sector, start, static_cast<u32>(batch.indices.size()) - start, outline,
                                 static_cast<u32>(batch.lines.size()) - outline});
    }
    return batch.indices.size() / 3;
}
} // namespace mm6r::assets
