#include "mm6r/assets/waystation.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace mm6r::assets {
namespace {
constexpr Vec3 kX{1, 0, 0}, kY{0, 1, 0}, kZ{0, 0, 1};
constexpr u32 kCell = 128;
constexpr float kTau = 2 * std::numbers::pi_v<float>;
constexpr Vec3 kLamp{91, -22, 207};
// The collision shell uses this profile at both ends of the carriage.
constexpr std::array<Vec2, 7> kArch{
    {{-136, 294}, {-100, 330}, {-56, 354}, {0, 364}, {56, 354}, {100, 330}, {136, 294}}};
constexpr float kFront = 1, kRear = 508, kThreshold = 42;

Vec3 baseOf(const DoorPanel& door) {
    return door.centre - kZ * (kThreshold + door.height * .5f);
}
enum Finish {
    Oak,
    Walnut,
    Board,
    Inlay,
    Iron,
    Brass,
    Leather,
    Lamp,
    Canvas,
    Binding,
    Stripe,
    Mail,
    Pine,
    Panel,
    Frieze,
    Seal,
    Glass
};

// A small fixed atlas keeps all painted surfaces, including the sign,
// in a single draw. Coordinates here run from left/top to right/bottom.
Vec3 paint(Finish finish, float u, float v, float noise) {
    using std::abs;
    using std::sin;
    const float x = 2 * u - 1, y = 2 * v - 1;
    const float edge = std::max(abs(x), abs(y));
    const float grain =
        sin(156 * v + 3 * sin(8 * u + 5 * v) + sin(16 * v)) + 0.6f * sin(330 * v + 3 * sin(11 * u));
    const float wood = 12 * grain + noise * 11 + 7 * sin(34 * v);
    const float seam = glm::fract(v * 4);
    const float plank = seam < 0.045f ? 0.50f
                        : seam < 0.1f ? 1.14f
                                      : 1.f + 0.05f * sin(std::floor(v * 4) * 27);
    const Vec3 oak = Vec3(148, 96, 50) + wood;
    const Vec3 green = Vec3(29, 78, 77) + (wood * 0.45f);
    const Vec3 red = Vec3(139, 45, 32) + (wood * 0.48f);
    const Vec3 gold = (Vec3(194, 139, 62) + noise * 18) * (1.05f + 0.18f * sin(11 * v));
    switch (finish) {
    case Oak:
        return oak;
    case Walnut:
        return oak * 0.59f;
    case Board:
        return green * plank;
    case Inlay:
        return red * plank;
    case Iron:
        return Vec3(56, 55, 50) + 12 * sin(9 * v) + noise * 16;
    case Brass:
        return gold;
    case Leather:
        return Vec3(70, 37, 24) + noise * 14 + (abs(y) > 0.74f ? 16.f : 0.f);
    case Lamp:
        return Vec3(246, 176, 76) * (1.16f - 0.56f * edge * edge) + noise * 5;
    case Canvas:
    case Binding:
    case Stripe: {
        const auto cloth = finish == Canvas    ? Vec3(152, 44, 31)
                           : finish == Binding ? Vec3(89, 28, 22)
                                               : Vec3(209, 156, 81);
        const auto weave = 3.f * (sin(u * 310) + sin(v * 290)) + noise * 10;
        return cloth * (1.f + 0.04f * sin(14 * u + sin(6 * v)) + 0.025f * sin(41 * u - 3 * v)) + weave;
    }
    case Mail: {
        // Folded letter sealed in red wax, on a scalloped gilt cartouche.
        const float a = abs(x), b = abs(y);
        if (x * x * 2.3f + (y - 0.09f) * (y - 0.09f) < 0.053f)
            return x * x * 2.3f + (y - 0.09f) * (y - 0.09f) < 0.028f ? red * 1.35f : red * 0.68f;
        if (a < 0.66f && b < 0.63f) {
            if (a > 0.62f || b > 0.57f || abs(y + 1.16f * a - 0.12f) < 0.044f ||
                (y > 0 && abs(y - 1.04f * a + 0.08f) < 0.033f))
                return Vec3(97, 54, 22);
            return Vec3(237, 209, 145) * (y + 1.16f * a < 0.12f ? 1.14f : 0.88f) + noise * 12;
        }
        if (a > 0.68f && a < 0.88f && b < 0.23f - 0.62f * (a - 0.68f))
            return gold;
        return edge > 0.87f || (edge > 0.77f && edge < 0.8f) ? gold : green * 0.8f;
    }
    case Pine:
        return green * 0.91f;
    case Panel:
        return edge > 0.83f ? green * 0.65f : edge > 0.77f ? gold : edge > 0.65f ? green * 1.2f : green;
    case Frieze: {
        const float wave = abs(2.f * glm::fract(4 * u) - 1);
        return abs(wave - abs(y)) < 0.14f || abs(y) > 0.8f ? gold : red;
    }
    case Seal:
        return red;
    default:
        return {};
    }
}

using Triangle = std::array<Vec3, 3>;

// Exterior vertices have no sector darkness. Negative values identify
// the glass itself. The front and fittings carry a cosine-weighted share of
// the nearest lantern's light, computed once in carriage coordinates.
float lanternLight(Finish tile, Vec3 p, Vec3 n) {
    if (tile == Lamp)
        return -1;
    if (tile != Brass && tile != Iron && tile != Walnut && tile != Board)
        return 0;
    const Vec3 toLamp = Vec3(std::copysign(kLamp.x, p.x), kLamp.y, kLamp.z) - p;
    const float distance = glm::length(toLamp);
    const float fall = std::max(0.0f, 1 - distance / 84);
    return fall * fall * std::max(0.0f, glm::dot(n, toLamp)) / std::max(1.0f, distance);
}

// Local x to the right of a person approaching the steps, y into the
// carriage, z up. The floor of the recessed entry sits below the axles.
struct Coach {
    MeshBatch& body;
    MeshBatch& glass;
    std::vector<Triangle>& hull;
    Vec3 origin, right, back;

    Vec3 point(Vec3 p) const { return origin + right * p.x + back * p.y + kZ * p.z; }

    void quad(Finish tile, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 towards) const {
        auto& batch = tile == Glass ? glass : body;
        const auto index = static_cast<u32>(batch.vertices.size());
        auto normal = glm::normalize(glm::cross(b - a, d - a));
        const bool flip = glm::dot(normal, towards) < 0;
        if (flip)
            normal = -normal;
        const Vec3 localNormal = normal;
        normal = right * normal.x + back * normal.y + kZ * normal.z;
        const float left = tile == Glass ? 0.f : ((tile % 4) + 0.035f) / 4;
        const float top = tile == Glass ? 0.f : ((tile / 4) + 0.035f) / 4;
        const float size = tile == Glass ? 1.f : 0.93f / 4;
        const auto vertex = [&](Vec3 p, float u, float v) {
            const auto w = point(p);
            batch.vertices.push_back({.x = w.x,
                                      .y = w.y,
                                      .z = w.z,
                                      .u = left + size * u,
                                      .v = top + size * v,
                                      .darkness = lanternLight(tile, p, localNormal),
                                      .nx = normal.x,
                                      .ny = normal.y,
                                      .nz = normal.z,
                                      .uMin = left,
                                      .vMin = top,
                                      .uMax = left + size,
                                      .vMax = top + size});
        };
        const auto patch = [&](u32 first, u32 second, u32 third, u32 fourth) {
            if (flip)
                std::swap(second, fourth);
            batch.indices.insert(batch.indices.end(), {first, second, third, first, third, fourth});
        };
        const auto outline = [&](u32 first, u32 second, u32 third, u32 fourth) {
            batch.lines.insert(batch.lines.end(),
                               {first, second, second, third, third, fourth, fourth, first});
        };
        if (tile == Board && localNormal.y < -0.99f) {
            // Sample the two light pools on the flat front panel. Preserve
            // its uninterrupted UVs and outline, including behind the door.
            constexpr std::array columns{0.f, .12f, .25f, .5f, .75f, .88f, 1.f};
            constexpr std::array rows{0.f, .21f, .39f, .57f, .81f, 1.f};
            constexpr auto width = static_cast<u32>(columns.size());
            constexpr auto bottom = width * static_cast<u32>(rows.size() - 1);
            for (u32 j = 0; j < rows.size(); ++j) {
                for (u32 i = 0; i < width; ++i) {
                    const auto u = columns[i], v = rows[j];
                    vertex(a + u * (b - a) + v * (d - a), u, v);
                    const auto k = index + j * width + i;
                    if (i && j)
                        patch(k - width - 1, k - width, k, k - 1);
                }
            }
            outline(index, index + width - 1, index + bottom + width - 1, index + bottom);
        } else {
            vertex(a, 0, 0);
            vertex(b, 1, 0);
            vertex(c, 1, 1);
            vertex(d, 0, 1);
            patch(index, index + 1, index + 2, index + 3);
            outline(index, index + 1, index + 2, index + 3);
        }
    }

    void board(Finish tile, Vec3 mid, Vec3 u, Vec3 v, Vec3 n) const {
        quad(tile, mid - u + v, mid + u + v, mid + u - v, mid - u - v, n);
    }

    void block(Finish tile, Vec3 mid, Vec3 a, Vec3 b, Vec3 c) const {
        for (float side : {-1.f, 1.f}) {
            board(tile, mid + c * side, a, b, c * side);
            board(tile, mid + b * side, a, c, b * side);
            board(tile, mid + a * side, b, c, a * side);
        }
    }
    void box(Finish tile, Vec3 low, Vec3 high) const {
        const Vec3 d = (high - low) * 0.5f;
        block(tile, (low + high) * 0.5f, d * kX, d * kY, d * kZ);
    }
    void spar(Finish tile, Vec3 a, Vec3 b, Vec3 normal, float w, float d) const {
        const Vec3 axis = (b - a) * 0.5f;
        block(tile, (a + b) * 0.5f, axis, glm::normalize(glm::cross(axis, normal)) * w, normal * d);
    }

    void solid(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 towards) const {
        if (glm::dot(glm::cross(b - a, d - a), towards) < 0)
            std::swap(b, d);
        hull.push_back({point(a), point(b), point(c)});
        hull.push_back({point(a), point(c), point(d)});
    }

    void collision() const {
        // One convex barrel roof, without the overhangs and wheel hubs.
        // The front lies behind the door, including at shallow pick angles.
        constexpr float near = kFront, far = kRear;
        for (float sign : {-1.f, 1.f}) {
            const auto a = kX * (kArch.back().x * sign);
            const auto rise = kZ * kArch.back().y;
            solid(a + kY * near, a + kY * far, a + kY * far + rise, a + kY * near + rise, kX * sign);
        }
        solid({-136, near, 0}, {136, near, 0}, {136, far, 0}, {-136, far, 0}, -kZ);
        for (std::size_t i = 1; i < kArch.size(); ++i) {
            const auto left = kArch[i - 1], rightEdge = kArch[i];
            const Vec3 a(left.x, near, left.y), b(rightEdge.x, near, rightEdge.y), delta(0, far - near, 0);
            solid(a, b, b + delta, a + delta, kZ);
            solid({a.x, near, 0}, {b.x, near, 0}, b, a, -kY);
            solid({a.x, far, 0}, {b.x, far, 0}, b + delta, a + delta, kY);
        }
        solid({-68, -102, 1}, {68, -102, 1}, {68, 0, kThreshold}, {-68, 0, kThreshold}, kZ);
    }
    void wheel(float side, float y) const {
        const Vec3 axle(side * 140, y, 62);
        const auto radial = [](int i) {
            const auto a = kTau * static_cast<float>(i % 24) / 24;
            return Vec3(0, std::cos(a), std::sin(a));
        };
        // Separate tire, felloe, iron banded hub and brass end cap.
        const auto hoop = [&](Finish tile, float r, float inner, float low, float high) {
            const Vec3 front = axle + side * high * kX, rear = axle + side * low * kX;
            for (int i = 0; i < 24; ++i) {
                const Vec3 a = radial(i), b = radial(i + 1);
                quad(tile, front + a * r, front + b * r, rear + b * r, rear + a * r, a + b);
                quad(tile, front + a * inner, front + b * inner, rear + b * inner, rear + a * inner, -a - b);
                quad(tile, front + a * r, front + b * r, front + b * inner, front + a * inner, kX * side);
                quad(tile, rear + a * r, rear + b * r, rear + b * inner, rear + a * inner, -kX * side);
            }
        };
        hoop(Iron, 62, 59, -8, 8);
        hoop(Oak, 59.25f, 51, -6, 6);
        hoop(Walnut, 15, 3, -13, 13);
        hoop(Brass, 12, 3, 12, 17);
        for (int i = 0; i < 24; i += 2) {
            const auto ray = radial(i);
            spar(Oak, axle + ray * 13.f, axle + ray * 52.f, kX, 2.6f, 3);
            const auto stud = axle + ray * 55.f + kX * (side * 6.2f);
            box(Iron, stud - Vec3(0.9f, 1.4f, 1.4f), stud + Vec3(0.9f, 1.4f, 1.4f));
        }
        const auto centre = axle + kX * (17 * side);
        box(Iron, centre - Vec3(2, 4, 4), centre + Vec3(2, 4, 4));
    }

    void chassis() const {
        for (float side : {-1.f, 1.f}) {
            const float x = side * 105;
            box(Walnut, {x - 9, 12, 48}, {x + 9, 494, 78});
            for (float y : {101.f, 405.f}) {
                wheel(side, y);
                for (float dir : {-1.f, 1.f}) {
                    // Leaves flex down to meet each axle at the saddle.
                    const Vec3 middle{x, y, 46};
                    const auto bend = middle + kY * (36 * dir) + kZ * 7.f;
                    spar(Iron, middle, bend, kX, 3, 12);
                    spar(Iron, bend, middle + kY * (69 * dir) + kZ * 24.f, kX, 3, 12);
                    spar(Iron, middle - kZ * 6.f, bend - kZ * 6.f, kX, 2, 11);
                }
                box(Iron, {x - 12, y - 9, 37}, {x + 12, y + 9, 75});
            }
        }
        for (float y : {101.f, 405.f})
            box(Iron, {-139, y - 5, 57}, {139, y + 5, 67});
        box(Oak, {-119, 3, 68}, {119, 503, 83});
        box(Walnut, {-118, 1, 42}, {118, 35, 69});
        for (float side : {-1.f, 1.f}) {
            const Vec3 post(side * 59, -96, 5);
            spar(Walnut, post, post + Vec3(0, 102, 33), kX, 5, 5);
        }
        for (int i = 0; i < 3; ++i) {
            const float y = static_cast<float>(i) * 34 - 102;
            const float z = 14.f * static_cast<float>(i + 1);
            box(Oak, {-69, y, z - 9}, {69, y + 35, z});
            box(Iron, {-71, y - 2, z - 7}, {71, y + 1, z - 1});
        }
    }

    void sides() const {
        box(Board, {-119, 0, 82}, {119, 504, 286});
        for (float sign : {-1.f, 1.f}) {
            const float x = sign * 124;
            for (float y : {7.f, 173.f, 331.f, 497.f}) {
                box(Walnut, {x - 6, y - 7, 78}, {x + 6, y + 7, 288});
                box(Brass, {x - 7, y - 8, 123}, {x + 7, y + 8, 130});
                box(Brass, {x - 7, y - 8, 249}, {x + 7, y + 8, 256});
            }
            for (float z : {87.f, 137.f, 267.f})
                box(Oak, {x - 5, 1, z - 5}, {x + 5, 503, z + 5});
            for (float y : {88.f, 416.f}) {
                board(Panel, {sign * 120, y, 112}, kY * 68.f, kZ * 19.f, kX * sign);
                board(Glass, {sign * 120, y, 201}, kY * 49.f, kZ * 48.f, kX * sign);
                for (float offset : {-51.f, 51.f})
                    box(Oak, {x - 4, y + offset - 5, 146}, {x + 4, y + offset + 5, 256});
                for (float z : {149.f, 253.f})
                    box(Oak, {x - 5, y - 61, z - 5}, {x + 5, y + 61, z + 5});
                for (int slope : {-1, 1})
                    spar(Brass, {sign * 123, y - 46, 201.f - slope * 46},
                         {sign * 123, y + 46, 201.f + slope * 46}, kX, 1.6f, 1.4f);
                box(Walnut, {x - 6, y - 64, 141}, {x + 6, y + 64, 146});
            }
            board(Inlay, {sign * 120, 252, 201}, kY * 71.f, kZ * 58.f, kX * sign);
            board(Mail, {sign * 121, 252, 201}, kY * 63.f * sign, kZ * 40.f, kX * sign);
            for (float y : {88.f, 252.f, 416.f})
                board(Frieze, {sign * 120, y, 280}, kY * 71.f, kZ * 6.f, kX * sign);
            for (float depth : {0.f, 504.f}) {
                box(Walnut, {sign * 113 - 7, depth - 5, 66}, {sign * 113 + 7, depth + 5, 286});
                for (float z : {88.f, 248.f})
                    box(Brass, {sign * 113 - 8, depth - 6, z - 4}, {sign * 113 + 8, depth + 6, z + 4});
            }
        }
        // Rear dispatch hatch with diagonal straps and a drop-down sill.
        board(Inlay, {0, 505, 182}, kX * 99.f, kZ * 79.f, kY);
        for (float sign : {-1.f, 1.f}) {
            box(Oak, {-104, 504, 182 + sign * 74 - 6}, {104, 514, 182 + sign * 74 + 6});
            spar(Walnut, {-93, 509, 182 - sign * 66}, {93, 509, 182 + sign * 66}, kY, 5, 3);
        }
        box(Iron, {-33, 508, 161}, {33, 515, 203});
        board(Mail, {0, 516, 182}, kX * 31.f, kZ * 19.f, kY);
    }

    void lantern(float x) const {
        box(Iron, {x - 4, -27, 239}, {x + 4, 2, 245});
        box(Brass, {x - 2, -24, 224}, {x + 2, -20, 240});
        const Vec3 centre(x, kLamp.y, kLamp.z), half(9, 9, 14);
        box(Lamp, centre - half, centre + half);
        for (float z : {190.f, 224.f})
            box(Brass, {x - 13, -35, z - 3}, {x + 13, -9, z + 3});
        for (float i : {-1.f, 1.f})
            for (float j : {-1.f, 1.f})
                box(Iron, {x + 9 * i - 1, -23 + 9 * j, 193}, {x + 9 * i + 1, -21 + 9 * j, 221});
    }
    void roof() const {
        // A bowed canvas crown over timber end boards. Continuous outer
        // bindings and narrow welt seams follow the same curved profile.
        constexpr int segments = 16;
        const auto arch = [](int i, float y, float lift = 0.f) {
            const auto angle = (static_cast<float>(i) / segments - 0.5f) * std::numbers::pi_v<float>;
            return Vec3((146 + lift) * std::sin(angle), y, 294 + (68 + lift) * std::cos(angle));
        };
        for (int i = 0; i < segments; ++i) {
            const auto a = arch(i, 0), b = arch(i + 1, 0);
            const auto normal = glm::cross(b - a, kY);
            for (float y : {-12.f, 516.f}) {
                const float s = y < 0 ? -1.f : 1.f;
                quad(Inlay, arch(i, y), arch(i + 1, y), {b.x, y, 283}, {a.x, y, 283}, s * kY);
            }
            for (float y : {-12.f, 120.f, 252.f, 384.f}) {
                const auto cloth = i == 4 || i == 11 ? Stripe : Canvas;
                quad(cloth, arch(i, y), arch(i + 1, y), arch(i + 1, y + 132), arch(i, y + 132), normal);
            }
            for (float y : {-4.f, 122.f, 252.f, 382.f, 508.f}) {
                const float width = y < 0 || y > 500 ? 8.f : 5.f;
                quad(Binding, arch(i, y - width, 3), arch(i + 1, y - width, 3), arch(i + 1, y + width, 3),
                     arch(i, y + width, 3), normal);
                quad(Stripe, arch(i, y - 1, 3.6f), arch(i + 1, y - 1, 3.6f), arch(i + 1, y + 1, 3.6f),
                     arch(i, y + 1, 3.6f), normal);
                for (float sign : {-1.f, 1.f}) {
                    const auto edge = y + sign * width;
                    quad(Leather, arch(i, edge, 3), arch(i + 1, edge, 3), arch(i + 1, edge), arch(i, edge),
                         kY * sign);
                }
            }
        }
        box(Walnut, {-146, -12, 281}, {146, 516, 293});
        for (float sign : {-1.f, 1.f}) {
            const auto x = sign * 146;
            box(Brass, {x - 4, -12, 287}, {x + 4, 516, 293});
            for (float y : {-4.f, 122.f, 252.f, 382.f, 508.f}) {
                box(Leather, {x - 5, y - 7, 278}, {x + 5, y + 7, 294});
                box(Brass, {x - 7, y - 3, 282}, {x + 7, y + 3, 288});
            }
            lantern(sign * kLamp.x);
        }
        box(Walnut, {-76, -22, 277}, {76, -11, 346});
        board(Mail, {0, -23, 311.5f}, kX * 72.f, kZ * 31.5f, -kY);
        for (float side : {-1.f, 1.f}) {
            spar(Brass, {side * 75, -16, 313}, {side * 108, -16, 302}, kY, 3, 3);
            spar(Brass, {side * 75, -16, 331}, {side * 96, -16, 326}, kY, 3, 3);
            spar(Brass, {side * 75, -16, 295}, {side * 116, -16, 294}, kY, 3, 3);
        }
    }
};
} // namespace

bool insideWaystation(const DoorPanel& door, Vec3 feet) {
    if (door.width <= 0 || door.height <= 0 || glm::length(Vec2(door.outward)) < .5f)
        return false;
    const Vec3 out(glm::normalize(Vec2(door.outward)), 0);
    const Vec3 delta = feet - baseOf(door);
    const float depth = -glm::dot(delta, out);
    const float x = glm::dot(delta, glm::cross(kZ, out));
    if (depth < kFront || depth > kRear || delta.z < 0 || x < kArch.front().x || x > kArch.back().x)
        return false;
    for (std::size_t i = 1; i < kArch.size(); ++i) {
        const auto a = kArch[i - 1], b = kArch[i];
        if (x <= b.x)
            return delta.z < std::lerp(a.y, b.y, (x - a.x) / (b.x - a.x));
    }
    return false;
}

core::Image waystationAtlas() {
    core::Image image(4 * kCell, 4 * kCell);
    u32 state = 8147;
    for (u32 y = 0; y < image.height(); ++y)
        for (u32 x = 0; x < image.width(); ++x) {
            const auto finish = static_cast<Finish>((y / kCell) * 4 + (x / kCell));
            const auto coord = [](u32 v) {
                return std::clamp((static_cast<float>(v % kCell) - 4.f) / 119.f, 0.f, 1.f);
            };
            state = 1664525u * state + 1013904223u;
            const float noise = static_cast<float>(state >> 24) / 127.5f - 1.f;
            const auto c = paint(finish, coord(x), coord(y), noise);
            const auto byte = [](float v) { return static_cast<u8>(std::clamp(v, 0.f, 255.f)); };
            image.at(x, y) = {byte(c.r), byte(c.g), byte(c.b), 255};
        }
    return image;
}

std::vector<std::array<Vec3, 3>> addWaystations(WorldMesh& mesh, std::span<const DoorPanel> doors) {
    MeshBatch body, glass;
    body.texture = "#waystation";
    glass.texture = "#room-window";
    std::vector<Triangle> solids;
    for (const auto& door : doors) {
        if (door.width <= 0 || door.height <= 0 || glm::length(Vec2(door.outward)) < 0.5f)
            continue;
        const Vec3 outward(glm::normalize(Vec2(door.outward)), 0);
        const Coach wagon{body, glass, solids, baseOf(door), glm::cross(kZ, outward), -outward};
        wagon.chassis();
        wagon.sides();
        wagon.roof();
        wagon.collision();
    }
    bool first = mesh.batches.empty();
    for (auto* batch : {&body, &glass}) {
        if (batch->vertices.empty())
            continue;
        for (const auto& v : batch->vertices) {
            const Vec3 p(v.x, v.y, v.z);
            if (first) {
                mesh.boundsMin = mesh.boundsMax = p;
                first = false;
            }
            mesh.boundsMin = glm::min(mesh.boundsMin, p);
            mesh.boundsMax = glm::max(mesh.boundsMax, p);
        }
        batch->sectors.push_back({.indexCount = static_cast<u32>(batch->indices.size()),
                                  .lineCount = static_cast<u32>(batch->lines.size())});
        mesh.batches.push_back(std::move(*batch));
    }
    return solids;
}
} // namespace mm6r::assets
