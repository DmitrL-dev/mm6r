#include "mm6r/assets/furnishings.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <utility>

namespace mm6r::assets {
namespace {
constexpr float kTurn = 2 * std::numbers::pi_v<float>;
constexpr Vec3 up(0, 0, 1);
constexpr u32 kTile = 256;
enum Finish {
    Oak,
    Chestnut,
    Walnut,
    Stone,
    Slate,
    Iron,
    Brass,
    Copper,
    Wine,
    Teal,
    Linen,
    Glaze,
    Coal,
    Ice,
    Ember,
    Carpet,
    Label,
    Wool,
    Leather,
    Frost,
    Herb
};

float noise(u32 x, u32 y) {
    u32 h = (x * 1327217885u) ^ (y * 2654435769u);
    h = (h ^ (h >> 15)) * 2246822519u;
    return static_cast<float>((h ^ (h >> 13)) & 255) / 255 - 0.5f;
}
Vec3 sample(const core::Image& image, u32 col, u32 row, float u, float v, Vec3 fallback) {
    if (image.width() < 8 || image.height() < 8)
        return fallback;
    auto x = static_cast<u32>(1 + (col + u) * (image.width() / 2 - 2) + 2 * col);
    auto y = static_cast<u32>(1 + (row + v) * (image.height() / 2 - 2) + 2 * row);
    auto p = image.at(x, y);
    return p.a == 0 ? fallback : Vec3(p.r, p.g, p.b);
}
Vec3 swatch(const ArchitectureArt& art, Finish m, u32 x, u32 y) {
    const float u = (x + 0.5f) / kTile, v = (y + 0.5f) / kTile;
    const float grain = noise(x, y), wear = noise(x / 4, y / 4);
    const float fibre = std::sin(237 * v + 2 * std::sin(16 * u + 20 * v) + wear);
    if (m <= Walnut) {
        auto wood = m == Chestnut ? sample(art.detail, 1, 0, u, 0.36f + v * 0.108f, {118, 77, 48})
                                  : sample(art.quarry, 0, 1, u, 0.25f * v + 0.34f, {132, 92, 56});
        // Open grain and sparse knife scores along the run of the boards.
        const float score = noise((x + y) / 55, (y * 13 + x) / 14) > 0.47f ? 20.f : 0.f;
        const Vec3 tint = m == Walnut     ? Vec3(.55f, .48f, .45f)
                          : m == Chestnut ? Vec3(1.06f, .97f, .88f)
                                          : Vec3(1.16f, 1.12f, 1.04f);
        return glm::mix(wood, Vec3(114, 78, 50), .26f) * tint +
               Vec3(5 * fibre + 10 * grain + 4 * wear + score);
    }
    if (m == Stone)
        return glm::mix(sample(art.quarry, 1, 0, .24f + .3f * u, .13f + .27f * v, {169, 148, 122}),
                        Vec3(171, 148, 121), .52f) +
               Vec3(15 * grain + 7 * wear);
    if (m == Slate)
        return glm::mix(sample(art.street, 0, 1, .12f + .27f * u, .19f + .31f * v, {95, 89, 85}),
                        Vec3(119, 103, 89), .62f) +
               Vec3(12 * grain);
    if (m == Coal && u > .785f) // dried leaves beside the soot, see uv()
        return Vec3(113, 111, 74) + Vec3(9 * fibre + 10 * grain + 18 * wear);
    if (m == Coal)
        return sample(art.quarry, 0, 0, u, v, {76, 69, 68}) * .35f + Vec3(9 * grain);
    if (m == Ice) {
        const float vein = std::sin(39 * u + std::sin(24 * v) + 8 * v);
        const auto tint = u > .72f ? Vec3(182, 195, 196) : Vec3(118, 163, 179);
        return tint + Vec3(11 * grain + 16 * wear + 7 * vein + (vein > .94f ? 15.f : 0.f));
    }
    if (m == Ember)
        return glm::mix(Vec3(249, 68, 8), Vec3(255, 193, 38), v) + Vec3(48 * wear + 16 * grain);
    if (m == Iron || m == Copper || m == Brass || m == Glaze) {
        const auto colour = m == Iron     ? Vec3(74, 76, 80)
                            : m == Copper ? Vec3(159, 85, 49)
                            : m == Brass  ? Vec3(195, 143, 69)
                                          : Vec3(38, 65, 57);
        const float patina = noise(x / 11, y / 12) + wear * 0.7f + grain * 0.3f;
        const float highlight = std::max(0.f, 1.f - 28.f * std::abs(u - .186f));
        return colour + Vec3((m == Glaze ? 8 : 16) * patina + 7 * grain + 3 * fibre +
                             (m == Glaze ? 22 * highlight * highlight : 0));
    }
    auto dye = m == Wine ? Vec3(101, 45, 39) : m == Teal ? Vec3(47, 69, 73) : Vec3(214, 192, 147);
    if (m == Wine && u > .23f && u < .79f) {
        const float damp = std::max(0.f, .28f - v + .043f * std::sin(56 * u) + .012f * wear);
        dye = Vec3(105, 52, 46) - Vec3(95, 39, 25) * damp + Vec3(3.4f * fibre + 4 * wear);
    }
    if (m == Wine && u >= .79f)
        dye = Vec3(71, 42, 27) + Vec3(15 * wear + 3 * fibre);
    if (m == Linen && u < .25f)
        dye = Vec3(152, 119, 77) + Vec3(11 * wear);
    if (m == Carpet) {
        // Narrow, faded borders and a worn path down the middle.
        const float edge = std::min(u, 1 - u);
        const float braid = std::abs(std::remainder(v * 6, 1.f));
        const float line = std::abs(edge - .097f) - .048f * braid;
        const float nap = std::sin(112 * v + 2 * std::sin(u * 16));
        dye = edge < .142f ? Vec3(54, 57, 49) : Vec3(98, 55, 42);
        if (std::abs(line) < .008f || std::abs(edge - .137f) < .006f || std::abs(edge - .052f) < .006f)
            dye = {142, 108, 68};
        dye += Vec3(nap * 3 + 14 * edge + 6 * std::sin(51 * v) * edge);
        dye = glm::mix(dye, Vec3(116, 87, 69), std::max(0.f, edge - .17f));
    }
    const float weave = ((x + y) % 2 == 0 ? 6.f : -6.f) + grain * 21 + wear * 11;
    return dye + Vec3(weave);
}
Vec2 uv(Finish m, float u, float v) {
    if (m == Frost) {
        m = Ice;
        u = .75f + .24f * u;
    } else if (m == Ice)
        u = .68f * u;
    if (m == Herb) {
        m = Coal;
        u = .82f + .17f * u;
    } else if (m == Coal)
        u = .78f * u;
    if (m == Wine)
        u = .196f * u;
    else if (m == Wool) {
        m = Wine;
        u = .241f + .54f * u;
    } else if (m == Leather) {
        m = Wine;
        u = .821f + .17f * u;
    }
    if (m == Label) {
        m = Linen;
        u = .215f * u;
    } else if (m == Linen)
        u = .26f + .74f * u;
    // Isolate swatches in the first mip levels.
    return Vec2(static_cast<float>(m % 4) + .025f + .95f * u, static_cast<float>(m / 4) + .025f + .95f * v) *
           .25f;
}

enum class Use { Home, Inn, Shop, Forge, Armoury, School, Chapel, Archive, Treasury, Stable, Dock };
Use purpose(std::string_view type) {
    if (type == "Tavern")
        return Use::Inn;
    if (type == "Armor Shop")
        return Use::Armoury;
    if (type == "Weapon Shop")
        return Use::Forge;
    if (type == "Training")
        return Use::School;
    if (type == "Temple")
        return Use::Chapel;
    if (type == "Magic Shop" || type.ends_with("Guild"))
        return Use::Archive;
    if (type == "General Store")
        return Use::Shop;
    if (type == "Bank" || type == "Town Hall")
        return Use::Treasury;
    if (type == "Boats")
        return Use::Dock;
    if (type == "Stables")
        return Use::Stable;
    return Use::Home;
}

struct Ring {
    float z, r;
};
bool fits(const FurnishingRoom& r) {
    if (r.style == InteriorStyle::Wagon)
        return r.size == Vec2(384, 544);
    return r.size.x >= 640 && r.size.y >= 736 && r.size.x <= 1536 && r.size.y <= 1664;
}

struct CounterScene {
    enum Work { Coins, Honey, Jar } work;
    Vec3 focus;
    Vec3 base() const { return {focus.x, focus.y, 86}; }
};
std::optional<CounterScene> counterScene(const FurnishingRoom& room) {
    if (room.style == InteriorStyle::Court || !room.host || !room.prop.empty() || room.state == "lost" ||
        !fits(room))
        return std::nullopt;
    // The service sill runs from depth - 16 to depth + 28.
    const auto y = room.size.y + 5;
    if (room.specimen == "neighbours.counterfeit")
        return CounterScene{CounterScene::Coins, {-57, y, 94}};
    if (room.specimen == "neighbours.swarm")
        return CounterScene{CounterScene::Honey, {-57, y, 94}};
    if (room.specimen == "neighbours.storm")
        return CounterScene{CounterScene::Jar, {-57, y, 99}};
    return std::nullopt;
}

float partition(const FurnishingRoom& room) {
    if (room.style != InteriorStyle::Timber || room.size.x < 896 || room.size.y < 1024)
        return 0;
    const int spans = static_cast<int>(std::ceil(room.size.y / 400.f));
    return std::round(room.size.y * (spans / 2) / spans);
}
class Interior {
    MeshBatch* mesh;
    std::vector<FurnishingFire>* fires;
    const FurnishingRoom& room;
    Use use;
    std::vector<FurnishingObstacle> obstacles;
    Vec3 origin{};
    Vec3 along{1, 0, 0};
    Vec3 back{0, 1, 0};
    bool onCounter = false;
    Vec3 axis(Vec3 p) const { return along * p.x + back * p.y + up * p.z; }
    Vec3 point(Vec3 p) const { return origin + axis(p); }
    void vertex(Vec3 p, Vec3 n, Vec2 st) {
        p = point(p);
        n = axis(n);
        mesh->vertices.push_back({p.x, p.y, p.z, st.x, st.y, 7, n.x, n.y, n.z, 1});
    }
    void vertex(Vec3 p, Vec3 n, Finish m, float u, float v) {
        if (onCounter) {
            // Keep the grain continuous across the rings and the centre
            // of a disk. A full swatch per bevel shimmers in close-up.
            u = .5f + p.x / 64;
            v = .5f + (p.y - p.z + 8) / 64;
        }
        vertex(p, n, uv(m, u, v));
    }
    void quad(Finish m, Vec3 a, Vec3 b, Vec3 c, Vec3 d, float v0 = 0, float v1 = 1) {
        const auto n = glm::normalize(glm::cross(b - a, d - a));
        const auto i = static_cast<u32>(mesh->vertices.size());
        vertex(a, n, m, 0, v0);
        vertex(b, n, m, 1, v0);
        vertex(c, n, m, 1, v1);
        vertex(d, n, m, 0, v1);
        mesh->indices.insert(mesh->indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
        mesh->lines.insert(mesh->lines.end(), {i, i + 1, i + 1, i + 2, i + 2, i + 3, i + 3, i});
    }

    // The long axis is always U. Plane the four corners off thick boards.
    void beam(Finish m, Vec3 a, Vec3 b, float width, float thickness) {
        const Vec3 t = glm::normalize(b - a);
        const Vec3 side = glm::normalize(glm::cross(std::abs(t.z) > .95f ? Vec3(1, 0, 0) : up, t));
        const auto top = glm::cross(t, side);
        const auto x = side * (width * .5f), y = top * (thickness * .5f);
        const float cut = std::min({1.8f, width * .21f, thickness * .21f});
        const auto s = side * cut, r = top * cut;
        const std::array<Vec3, 8> profile = {-x - y + s, x - y - s,  x - y + r,  x + y - r,
                                             x + y - s,  -x + y + s, -x + y - r, -x - y + r};
        for (u32 i = 0; i < 8; ++i) {
            const auto p = profile[i], q = profile[(i + 1) % 8];
            const float across = std::clamp(glm::length(q - p) / 76, .05f, 1.f);
            const float start = (.5f + noise(i, static_cast<u32>(glm::length(a) * 3))) * (1 - across);
            quad(m, a + q, b + q, b + p, a + p, start, start + across);
        }
        for (bool end : {false, true}) {
            const auto first = static_cast<u32>(mesh->vertices.size());
            for (auto p : profile)
                vertex((end ? b : a) + p, end ? t : -t, m, .5f + glm::dot(p, side) / width,
                       .5f + glm::dot(p, top) / thickness);
            for (u32 j = 1; j + 1 < profile.size(); ++j)
                mesh->indices.insert(mesh->indices.end(), {first, first + j + !end, first + j + end});
        }
    }

    void block(Finish m, Vec3 center, Vec3 dims) {
        const Vec3 a(dims.x * .5f, 0, 0), b(0, dims.y * .5f, 0), c(0, 0, dims.z * .5f);
        const auto face = [&](Vec3 p, Vec3 u, Vec3 v) {
            if (glm::dot(v, v) > glm::dot(u, u)) {
                const auto t = u;
                u = v;
                v = -t;
            }
            quad(m, p - u - v, p + u - v, p + u + v, p - u + v);
        };
        for (float s : {-1.f, 1.f}) {
            face(center + a * s, b * s, c);
            face(center + b * s, c * s, a);
            face(center + c * s, a * s, b);
        }
    }
    // A profile in (height, radius), swept around any axis. Keep separate
    // normals at the lip and foot but interpolate around the circumference.
    void turned(Finish m, Vec3 base, std::initializer_list<Ring> rings, int sides = 12, Vec3 direction = up) {
        const Vec3 t = glm::normalize(direction);
        const auto x = glm::normalize(glm::cross(t, std::abs(t.z) > .95f ? Vec3(0, 1, 0) : up)),
                   y = glm::cross(t, x);
        const auto radial = [&](int j) {
            const auto a = (j % sides) * kTurn / sides;
            return x * std::cos(a) + y * std::sin(a);
        };
        for (auto next = rings.begin() + 1; next != rings.end(); ++next) {
            const Ring a = *(next - 1), b = *next;
            const auto first = static_cast<u32>(mesh->vertices.size());
            for (int j = 0; j <= sides; ++j) {
                const auto d = radial(j);
                const Vec3 n = glm::normalize(d * (b.z - a.z) - t * (b.r - a.r));
                const float u = static_cast<float>(j) / sides;
                vertex(base + t * a.z + d * a.r, n, m, u, 1);
                vertex(base + t * b.z + d * b.r, n, m, u, 0);
                if (j == sides)
                    continue;
                const auto k = first + 2 * j;
                if (a.r > 0)
                    mesh->indices.insert(mesh->indices.end(), {k, k + 2, k + 1});
                if (b.r > 0)
                    mesh->indices.insert(mesh->indices.end(), {k + 1, k + 2, k + 3});
                mesh->lines.insert(mesh->lines.end(), {k, k + 1});
            }
        }
    }
    void rod(Finish m, Vec3 a, Vec3 b, float radius, int sides = 8) {
        const float h = glm::length(b - a);
        turned(m, a, {{0, 0}, {0, radius}, {h, radius}, {h, 0}}, sides, b - a);
    }

    void candle(Vec3 p, float h) {
        if (fires && !cold() && room.state != "dark")
            fires->push_back({point(p + up * (h + 1)), 10});
        if (!mesh)
            return;
        if (cold())
            rime(p + Vec3(0, -3, h), 7, 3);
        turned(Brass, p, {{0, 7}, {2, 7.5f}, {3, 5}, {5, 2}, {11, 1.5f}, {13, 6}, {15, 6}, {14, 3}});
        turned(Linen, p, {{13, 3}, {h - 1, 3}, {h, 2.5f}, {h - .9f, 0}});
        turned(Linen, p + Vec3(-1, -2.6f, h - 7), {{0, .3f}, {1, .9f}, {6, .7f}}, 6);
        rod(Coal, p + up * (h - 1), p + up * (h + 2), .45f);
    }
    void bottle(Vec3 p, Finish m, float h, int sides = 16) {
        const auto mark = static_cast<u32>(std::abs(7 * p.x + 13 * p.y + 5 * p.z + 11 * h)) + room.seed;
        const float offset = noise(mark, 73);
        const bool jug = mark % 4 == 1, tall = mark % 4 == 2;
        const float r = (jug ? 6.8f : tall ? 4.4f : 5.6f) + offset;
        const float shoulder = h * (jug ? .39f : tall ? .62f : .52f);
        const float neck = jug ? 3.6f : tall ? 1.9f : 2.6f;
        const Finish glass = m == Wine ? Walnut : m == Copper ? Iron : m;
        const float taper = (h - shoulder - 3) / 4;
        turned(glass, p,
               {{0, r - .8f},
                {.8f, r},
                {shoulder, r},
                {shoulder + .55f * taper, r * .95f},
                {shoulder + taper, (neck + 2 * r) / 3},
                {shoulder + 1.6f * taper, neck + .6f},
                {shoulder + 2.2f * taper, neck},
                {h - 1.7f, neck},
                {h - 1.2f, neck + .7f},
                {h, neck + .7f},
                {h, 0}},
               sides);
        rod(Chestnut, p + up * h, p + up * (h + 1.6f), neck * .92f);
        if (mark % 3 == 0) {
            turned(mark % 2 == 0 ? Wine : Walnut, p,
                   {{h - 2, neck + .4f},
                    {h - 1, neck + .96f},
                    {h + .4f, neck + .96f},
                    {h + 1.8f, neck},
                    {h + 1.8f, 0}},
                   12);
        }
        if (jug) {
            const auto handle = [&](int i) {
                const float a = i * kTurn / 14;
                return p + Vec3(r * .67f + 3.6f * std::sin(a), 0, h * .53f + h * .21f * std::cos(a));
            };
            for (int j = 0; j < 7; ++j)
                rod(glass, handle(j), handle(j + 1), .86f, 6);
        }
        if (mark % 5 >= 3)
            return;
        // Stamped paper, wrapped over the curved wall. No lettering is
        // baked into the atlas, so small labels hold up at a distance.
        const float mid = offset * 1.3f;
        const auto panel = [&](int i, float t) {
            const float a = mid + (i - 4) * .243f;
            const auto d = Vec3(std::sin(a), -std::cos(a), 0);
            return p + d * (r + .135f) + up * (1.4f + t * (shoulder - 2) + offset * (i - 4) * .16f);
        };
        for (int i = 0; i < 8; ++i) {
            quad(Label, panel(i, 0), panel(i + 1, 0), panel(i + 1, 1), panel(i, 1));
        }
        const auto outward = Vec3(std::sin(mid), -std::cos(mid), 0);
        const auto stamp = panel(4, .5f);
        rod(mark % 2 ? Wine : Teal, stamp, stamp + outward * .22f, std::min(r * .38f, shoulder * .21f), 9);
        rod(Brass, stamp + outward * .2f, stamp + outward * .31f, .64f, 5);
    }
    void cup(Vec3 p) {
        turned(Copper, p, {{0, 6}, {2, 6.4f}, {3, 6}, {14, 7}, {14.5f, 7.5f}, {15, 6}, {5, 5}, {5, 0}});
        for (int j = 0; j < 5; ++j) {
            const auto handle = [&](int k) {
                const float a = k * kTurn / 10;
                return p + Vec3(6 + 5 * std::sin(a), 0, 8 + 5 * std::cos(a));
            };
            rod(Brass, handle(j), handle(j + 1), 1, 6);
        }
    }
    void book(Vec3 p, Finish binding) {
        block(Linen, p + Vec3(0, 0, 4), {19, 29, 6});
        for (float z : {.6f, 7.4f})
            block(binding, p + up * z, {21, 31, 1.2f});
        block(binding, p + Vec3(-10, 0, 4), {2, 31, 6});
        for (float y : {-10.f, 10.f})
            block(Brass, p + Vec3(-10, y, 4), {2.3f, 1.8f, 6.4f});
    }
    void ledger(Vec3 p) {
        for (float s : {-1.f, 1.f}) {
            block(Wine, p + Vec3(11 * s, 0, 1), {22, 31, 2});
            block(Linen, p + Vec3(10.6f * s, 0, 3), {20, 29, 2.4f});
            for (int j = 0; j < 8; ++j) {
                const float extent = j % 3 == 1 ? 9.f : 13.f;
                block(j == 0 ? Wine : Walnut, p + Vec3(10.5f * s, 10 - 2.8f * j, 4.26f),
                      {extent, .49f, .12f});
            }
        }
        block(Teal, p + Vec3(1, -6, 4.5f), {1.8f, 26, .45f});
        turned(Iron, p + Vec3(33, 6, 0), {{0, 4.5f}, {5, 5}, {8, 2.8f}, {9, 3}, {9, 0}}, 8);
        rod(Chestnut, p + Vec3(33, 6, 9), p + Vec3(44, 4, 38), .68f);
        turned(Linen, p + Vec3(37, 5.2f, 19.5f), {{0, 0}, {4, 2.3f}, {9, 2.5f}, {20, 0}}, 6, {11, -2, 29});
    }
    void barrel(Vec3 p, float r) {
        turned(Chestnut, p,
               {{0, .82f * r},
                {.12f * r, .89f * r},
                {1.2f * r, r},
                {2.25f * r, .88f * r},
                {2.34f * r, .85f * r},
                {2.34f * r, 0}},
               16);
        for (float t : {.14f, .54f, 1.74f, 2.12f}) {
            const float radius = r * (1.03f - .11f * std::abs(t - 1.12f));
            turned(Iron, p + up * (t * r), {{0, radius - 1.8f}, {0, radius}, {3, radius}, {3, radius - 1.8f}},
                   16);
        }
        turned(Oak, p + up * (2.34f * r), {{0, .85f * r}, {1.7f, .85f * r}, {1.7f, .77f * r}, {0, .77f * r}},
               16);
        rod(Walnut, p + Vec3(r * .41f, 0, 2.34f * r), p + Vec3(r * .41f, 0, 2.34f * r + 1.56f), 4);
    }

    // The face of a dressed stone, its corners counterclockwise as one looks at
    // it and its edges worn off, sunk `inward` into the mortar. The edge from
    // corner `sharp` to the next stays as it is.
    void ashlar(Finish m, const std::array<Vec3, 4>& face, Vec3 inward, int sharp = -1) {
        const float worn = glm::length(inward);
        std::array<Vec3, 4> flat;
        for (int k = 0; k < 4; ++k) {
            const Vec3 p = face[k];
            flat[k] = p;
            if (sharp < 0 || k != (sharp + 1) % 4)
                flat[k] += worn * glm::normalize(face[(k + 1) % 4] - p);
            if (k != sharp)
                flat[k] += worn * glm::normalize(face[(k + 3) % 4] - p);
        }
        // No two stones show the same part of the swatch.
        const float start = .6f * (.5f + noise(7, static_cast<u32>(glm::length(face[0]) * 9)));
        quad(m, flat[0], flat[1], flat[2], flat[3], start, start + .4f);
        for (int k = 0; k < 4; ++k) {
            const int next = (k + 1) % 4;
            if (k != sharp)
                quad(m, face[k] + inward, face[next] + inward, flat[next], flat[k], start, start + .05f);
        }
    }
    // The masonry of a chimney against the wall at y = `wall`: courses of
    // dressed stone drawn in from `foot` (width, depth) at `low` to `head` at
    // `high`. The joints of one course lie over the stones of the next, and
    // long and short stones take turns at the corners.
    void masonry(float low, float high, int rows, Vec2 foot, Vec2 head, float wall) {
        constexpr float mortar = .9f, joint = .6f, worn = 1.3f;
        const Vec2 a = foot * Vec2(.5f, 1) - mortar, b = head * Vec2(.5f, 1) - mortar;
        quad(Slate, {-a.x, wall - a.y, low}, {a.x, wall - a.y, low}, {b.x, wall - b.y, high},
             {-b.x, wall - b.y, high});
        quad(Slate, {a.x, wall - a.y, low}, {a.x, wall, low}, {b.x, wall, high}, {b.x, wall - b.y, high});
        quad(Slate, {-a.x, wall, low}, {-a.x, wall - a.y, low}, {-b.x, wall - b.y, high}, {-b.x, wall, high});
        const float rise = (high - low) / static_cast<float>(rows);
        for (int j = 0; j < rows; ++j) {
            const float z0 = low + rise * static_cast<float>(j) + joint, z1 = z0 + rise - 2 * joint;
            const Vec2 under = glm::mix(foot, head, (z0 - low) / (high - low));
            const Vec2 over = glm::mix(foot, head, (z1 - low) / (high - low));
            const bool odd = j % 2 != 0;
            const auto kind = [&](int i) { return noise(11 * j + i, room.seed + 5) > .36f ? Slate : Stone; };

            // A course of whole stones, or one that starts and ends with a half.
            const float width = .5f * (under.x + over.x);
            const int whole = static_cast<int>(std::lround(width / 29)), count = whole + (odd ? 1 : 0);
            const auto across = [&](int i, float span) {
                if (i == 0 || i == count)
                    return i == 0 ? -.5f * span : .5f * span;
                return width / whole * (i - .5f * count) + 6 * noise(7 * j + i, room.seed);
            };
            for (int i = 0; i < count; ++i) {
                const bool first = i == 0, last = i + 1 == count;
                const float proud = first || last ? 0.f : .7f * noise(13 * i + j, room.seed + 9);
                const float lower = wall - under.y + proud, upper = wall - over.y + proud;
                const float left = first ? 0.f : joint, right = last ? 0.f : joint;
                const std::array face{Vec3(across(i, under.x) + left, lower, z0),
                                      Vec3(across(i + 1, under.x) - right, lower, z0),
                                      Vec3(across(i + 1, over.x) - right, upper, z1),
                                      Vec3(across(i, over.x) + left, upper, z1)};
                ashlar(kind(i), face, {0, worn, 0});
            }
            for (float s : {-1.f, 1.f}) {
                const int side = s > 0 ? 41 : 47, sharp = s > 0 ? 3 : 1;
                const float corner = wall - foot.y + (odd ? 33.f : 18.f);
                const std::array joints{corner, .5f * (corner + wall) + 5 * noise(j, side)};
                for (int i = 0; i < 3; ++i) {
                    // The worn edge of the corner belongs to the stone in front.
                    const float lower = i == 0 ? wall - under.y + worn : joints[i - 1] + joint;
                    const float upper = i == 0 ? wall - over.y + worn : lower;
                    const float end = i == 2 ? wall : joints[i] - joint;
                    const float x0 = s * .5f * under.x, x1 = s * .5f * over.x;
                    const Vec3 p(x0, lower, z0), q(x0, end, z0), r(x1, end, z1), t(x1, upper, z1);
                    const auto face = s > 0 ? std::array{p, q, r, t} : std::array{q, p, t, r};
                    ashlar(kind(side + i), face, {-s * worn, 0, 0}, i == 0 ? sharp : -1);
                }
            }
        }
    }

    void hearth() {
        constexpr float wall = 70.5f; // where the chimney meets the end of the room
        block(Slate, {0, (wall - 49.5f) * .5f, 5}, {174, wall + 49.5f, 10});
        block(Coal, {0, 30, 63}, {117, 20, 106});
        for (float s : {-1.f, 1.f}) {
            for (int i = 0; i < 4; ++i) {
                // Two stones deep, and the joint never above the last one.
                const float z = 19.5f + 19 * i, joint = i % 2 == 0 ? 8.f : 24.f, more = (i % 2) * 2.f;
                block(Stone, {s * 67, (joint - 33) * .5f, z}, {24 + more, joint + 33, 18.6f});
                block(Stone, {s * 67, (joint + wall) * .5f, z}, {26 - more, wall - joint, 18.6f});
            }
            block(Slate, {s * 67, (wall - 38) * .5f, 88}, {30, wall + 38, 7});
        }
        // A segmental arch, including the thickness of the reveal.
        for (int j = 0; j < 11; ++j) {
            auto corner = [](float a, float depth, bool outer) {
                return Vec3((outer ? 83 : 55) * std::cos(a), depth, 91 + (outer ? 41 : 24) * std::sin(a));
            };
            float a = j * kTurn / 22 + .002f, b = (j + 1) * kTurn / 22 - .002f;
            const float frontY = j == 5 ? -43.f : -39.f;
            const auto p = corner(a, frontY, false), q = corner(a, frontY, true);
            const auto r = corner(b, frontY, true), s = corner(b, frontY, false);
            quad(Stone, p, q, r, s);
            const auto d = Vec3(0, wall - frontY, 0);
            quad(Slate, p, s, s + d, p + d);
            quad(Stone, q, q + d, r + d, r);
            quad(Stone, p, p + d, q + d, q);
            quad(Stone, s, r, r + d, s + d);
        }
        beam(Walnut, {-87, (wall - 44.5f) * .5f, 136}, {87, (wall - 44.5f) * .5f, 136}, wall + 44.5f, 13);
        if (cold())
            rime({0, -46, 141}, 156, 29);
        beam(Oak, {-86, -41, 144}, {86, -41, 144}, 10, 4);
        // The hood stands behind the candles, and the stack runs to the ceiling.
        constexpr Vec2 stack(80, 87.5f);
        masonry(142.5f, 212, 5, {148, 92.5f}, stack, wall);
        masonry(212, upstairs() ? 331.5f : 351.5f, upstairs() ? 6 : 7, stack, stack, wall);
        for (int i = 0; i < 7; ++i) {
            float x = 13.f * (i - 3), y = -12 + 5.f * (i % 3);
            turned(cold() ? Coal : Ember, {x, y, 10}, {{0, 9}, {6, 8}, {11, 0}}, 8);
        }
        for (float s : {-1.f, 1.f})
            rod(Coal, {-40, s * 15 - 6, 19}, {40, s * 10 - 8, 19}, 8);
        for (float x : {-39.f, 39.f})
            rod(Iron, {x, -31, 10}, {x, -31, 35}, 2.4f);
        beam(Iron, {-45, -31, 23}, {45, -31, 23}, 3, 3);
        if (room.state == "lost")
            return;
        overmantel();
        if (use == Use::Home || use == Use::Inn)
            kettle();
    }
    void casework() {
        block(Walnut, {0, 19, 101}, {151, 7, 201});
        for (float s : {-1.f, 1.f})
            beam(Chestnut, {74 * s, 0, 0}, {74 * s, 0, 201}, 43, 8);
        beam(Oak, {-82, 0, 203}, {82, 0, 203}, 51, 8);
        if (cold())
            rime({0, -25, 202}, 145, 22);
        for (int level = 0; level < 5; ++level) {
            const float z = 11 + level * 38.f;
            beam(Chestnut, {-76, 0, z}, {76, 0, z}, 47, 5);
            if (room.state == "lost")
                continue;
            const bool books = use == Use::Treasury || use == Use::Archive ||
                               (use != Use::Inn && use != Use::Shop && level % 2 == 0);
            const u32 offset = room.seed + level;
            if (books) {
                for (u32 i = 0; i < 14; ++i) {
                    if ((i + offset) % 13 == 0)
                        continue;
                    const auto colour = std::array{Teal, Wine, Walnut, Chestnut}[(i * 7 + offset) % 4];
                    const float x = i * 9.65f - 63, y = -7 + 1.6f * std::sin(i * 2.f);
                    const float h = 23 + static_cast<float>((i * 7 + offset) % 10);
                    block(colour, {x, y, z + 2.5f + h * .5f}, {9, 23, h});
                    for (float dz : {5.f, h - 4})
                        block(Brass, {x, y - 11.6f, z + 2.5f + dz}, {8, 1, 1.4f});
                }
            } else {
                for (int i = 0; i < 7; ++i) {
                    if (noise(i, offset) > .26f)
                        continue;
                    const auto finish = std::array{Glaze, Teal, Wine, Copper}[(i * 5 + offset) % 4];
                    bottle({(i - 3) * 19.f + noise(i, offset) * 3, -4 + noise(offset, i) * 14, z + 2.5f},
                           finish, 18 + static_cast<float>((offset * 11 + i * 7) % 14));
                }
            }
        }
    }

    void chest(Vec3 center, float length) {
        const float r = length * .5f;
        block(Chestnut, center + up * 23.f, {length, 51, 43});
        beam(Oak, center + Vec3(-r - 2, 0, 47), center + Vec3(r + 2, 0, 47), 54, 8);
        for (float s : {-1.f, 1.f}) {
            const float x = (r - 13) * s;
            block(Iron, center + Vec3(x, -26, 24), {6, 2, 43});
            block(Iron, center + Vec3(x, 0, 52), {6, 53, 2});
            for (float z : {9.f, 32.f})
                rod(Brass, center + Vec3(x, -27, z), center + Vec3(x, -28, z), 1.6f);
            block(Walnut, center + Vec3(x, 0, 3), {14, 51, 6});
        }
        block(Brass, center + Vec3(0, -28, 39), {15, 4, 17});
        block(Coal, center + Vec3(0, -30.1f, 37), {3, .5f, 7});
    }
    void bed() {
        const Finish cover = room.seed % 3 ? Teal : Wine;
        for (float s : {-1.f, 1.f}) {
            beam(Walnut, {-107, 9 + 51 * s, 28}, {107, 9 + 51 * s, 28}, 8, 27);
            for (float x : {-104.f, 104.f}) {
                const auto h = x < 0 ? 107.f : 72.f;
                turned(Chestnut, {x, 9 + 51 * s, 0},
                       {{0, 7},
                        {6, 8},
                        {11, 5},
                        {19, 6},
                        {23, 7},
                        {h - 10, 7},
                        {h - 6, 5},
                        {h - 1, 7},
                        {h + 4, 5},
                        {h + 6, 0}});
            }
            beam(Oak, {s * 105, -42, 47}, {s * 105, 60, 47}, 9, 42);
        }
        beam(Chestnut, {-104, -39, 79}, {-104, 59, 79}, 9, 26);
        beam(Linen, {-100, 9, 46}, {101, 9, 46}, 97, 22);
        turned(Linen, {-79, -34, 63}, {{0, 0}, {2, 8}, {12, 13}, {75, 13}, {85, 9}, {86, 0}}, 12, {0, 1, 0});
        for (int i = 0; i < 14; ++i) {
            const float x = -47 + 10.f * i;
            const float hem = 24 + 3 * std::sin(i * 1.85f);
            const Finish m = i == 1 || i == 12 ? Linen : cover;
            quad(m, {x, -47, 59}, {x + 10, -47, 59}, {x + 10, 58, 59}, {x, 58, 59});
            quad(m, {x, -49, hem}, {x + 10, -49, 24 + 3 * std::sin((i + 1) * 1.85f)}, {x + 10, -47, 59},
                 {x, -47, 59});
        }
        chest({45, -79, 0}, 99);
    }
    void table() {
        for (int j = 0; j < 4; ++j) {
            float y = (j - 1.5f) * 21;
            beam(j == 0 ? Chestnut : Oak, {-97, y, 77}, {97, y, 77}, 20.8f, 8);
        }
        for (float s : {-1.f, 1.f}) {
            const float x = s * 68;
            beam(Walnut, {x, -38, 6}, {x, 38, 6}, 18, 12);
            beam(Chestnut, {x, 0, 8}, {x, 0, 72}, 34, 16);
            beam(Walnut, {x, -39, 67}, {x, 39, 67}, 15, 13);
            beam(Chestnut, {x, 0, 18}, {s * 29, 0, 71}, 11, 9);
        }
        beam(Walnut, {-85, 0, 24}, {85, 0, 24}, 11, 15);
    }
    void bench(float y) {
        for (int i : {-1, 1})
            beam(Chestnut, {-94, y + 8.5f * i, 43}, {94, y + 8.5f * i, 43}, 16.7f, 6);
        for (float x : {-70.f, 70.f})
            block(Walnut, {x, y, 20}, {11, 29, 40});
        beam(Chestnut, {-75, y, 20}, {75, y, 20}, 7, 8);
    }
    void supper() {
        table();
        for (float s : {-1.f, 1.f}) {
            bench(s * 72);
            const auto p = Vec3(s * 45, -11 * s, 81);
            turned(Linen, p, {{0, 11}, {2, 13}, {5, 16}, {5, 14}, {2, 10}, {2, 0}}, 14);
            rod(Iron, p + Vec3(19, -10, 1), p + Vec3(19, 4, 1), 1);
            rod(Walnut, p + Vec3(19, 4, 1.2f), p + Vec3(19, 12, 1.2f), 1.8f);
            cup(p + Vec3(17, 18, 0));
        }
        bottle({0, 12, 81}, Glaze, 34);
    }
    void counter() {
        for (float y : {-29.f, 29.f})
            block(Walnut, {0, y, 48}, {215, 7, 96});
        for (int j = -4; j <= 4; ++j) {
            float x = j * 23.f;
            block(Chestnut, {x, -33.5f, 50}, {22, 4, 86});
            if (j % 2 == 0)
                beam(Oak, {x, -37, 8}, {x, -37, 91}, 9, 7);
        }
        for (float z : {8.f, 91.f})
            beam(Walnut, {-111, -35, z}, {111, -35, z}, 14, 11);
        for (float x : {-106.f, 106.f}) {
            block(Chestnut, {x, 0, 50}, {10, 71, 96});
            beam(Oak, {x, -35, 4}, {x, -35, 97}, 15, 16);
        }
        beam(Oak, {-117, 0, 103}, {117, 0, 103}, 83, 10);
        beam(Brass, {-113, -42, 102}, {113, -42, 102}, 2, 4);
        if (use == Use::Inn) {
            for (float x : {-54.f, -22.f, 32.f})
                cup({x, -18, 108});
            bottle({76, 6, 108}, Glaze, 34);
            bottle({57, 14, 108}, Wine, 28);
            for (float x : {-61.f, 68.f}) {
                for (int j = 0; j < 3; ++j) {
                    const float a = kTurn * j / 3;
                    const auto d = Vec3(std::sin(a), std::cos(a), 0);
                    const auto base = Vec3(x, -77, 0);
                    rod(Walnut, base + d * 17.f + up * 2.f, base + d * 11.f + up * 55.f, 3.3f);
                }
                turned(Chestnut, {x, -77, 0}, {{53, 0}, {53, 17}, {55, 20}, {60, 20}, {62, 17}, {62, 0}}, 16);
                turned(Iron, {x, -77, 0}, {{20, 14}, {20, 17}, {23, 17}, {23, 14}}, 16);
            }
        } else {
            ledger({0, -3, 108});
            book({-55, -4, 108}, Teal);
            if (use == Use::Treasury) {
                for (int j = 0; j < 8; ++j) {
                    const auto p = Vec3(67 + 9.f * (j % 4), -17 + 13.f * (j / 4), 108);
                    rod(Brass, p, p + up * (2.f + ((j * 5) % 7)), 4, 10);
                }
            } else
                bottle({81, 0, 108}, Glaze, 28);
        }
    }
    void smithy() {
        turned(Walnut, {-46, 0, 0}, {{0, 36}, {8, 36}, {57, 33}, {60, 31}, {60, 0}}, 14);
        for (float z : {10.f, 48.f})
            turned(Iron, {-46, 0, z}, {{0, 33}, {0, 36}, {5, 36}, {5, 33}}, 14);
        block(Iron, {-46, 0, 64}, {43, 40, 9});
        block(Iron, {-46, 0, 74}, {27, 24, 16});
        beam(Iron, {-79, 0, 89}, {-21, 0, 89}, 32, 18);
        turned(Iron, {-22, 0, 89}, {{0, 10}, {8, 9}, {27, 2}, {28, 0}}, 10, {1, 0, 0});
        rod(Chestnut, {-61, -28, 102}, {-34, 6, 102}, 2.5f);
        beam(Iron, {-46, 12, 105}, {-26, -1, 105}, 12, 14);
        barrel({63, 22, 0}, 33);
        rod(Iron, {49, 9, 79}, {62, 5, 114}, 2.2f);
        rod(Iron, {59, 9, 79}, {54, 5, 114}, 2.2f);
    }
    void rack() {
        for (float x : {-74.f, 74.f}) {
            beam(Chestnut, {x, -30, 6}, {x, 30, 6}, 14, 12);
            beam(Oak, {x, 14, 9}, {x, 14, 109}, 14, 13);
        }
        for (float z : {21.f, 84.f})
            beam(Walnut, {-82, 7, z}, {82, 7, z}, 13, 12);
        for (float x : {-53.f, -21.f, 24.f, 54.f}) {
            beam(Iron, {x, -1, 12}, {x, -1, 92}, 5, 10);
            beam(Brass, {x - 13, -1, 92}, {x + 13, -1, 92}, 6, 5);
            rod(Walnut, {x, -1, 94}, {x, -1, 113}, 3);
            rod(Brass, {x, -1, 112}, {x, -1, 117}, 4);
        }
        if (use == Use::Armoury || use == Use::School) {
            turned(use == Use::School ? Oak : Teal, {0, -12, 52},
                   {{0, 41}, {5, 43}, {10, 40}, {15, 22}, {16, 0}}, 20, {0, -1, 0});
            turned(Brass, {0, -12, 52}, {{5, 43}, {9, 43}, {11, 38}}, 20, {0, -1, 0});
            turned(Iron, {0, -12, 52}, {{15, 13}, {22, 9}, {25, 0}}, 16, {0, -1, 0});
        }
    }
    void shrine() {
        block(Stone, {0, 0, 8}, {172, 74, 16});
        block(Slate, {0, 0, 53}, {146, 64, 76});
        beam(Stone, {-87, 0, 93}, {87, 0, 93}, 77, 12);
        for (int i = -3; i <= 3; ++i) {
            const auto base = Vec3(i * 21.f, -37, 47);
            beam(Brass, base + Vec3(-8, 0, 0), base + Vec3(0, 0, 26), 2, 3);
            beam(Brass, base + Vec3(8, 0, 0), base + Vec3(0, 0, 26), 2, 3);
        }
        book({-11, -21, 99}, Wine);
    }
    void desk() {
        table();
        bench(-67);
        ledger({-14, -10, 81});
        for (int i = 0; i < 3; ++i)
            book({-56, 1, 81 + i * 8.f}, i == 1 ? Teal : Wine);
        const auto base = Vec3(64, 6, 81);
        turned(Brass, base, {{0, 18}, {3, 18}, {7, 11}, {12, 5}, {21, 4}});
        turned(Teal, base, {{14, 0}, {18, 12}, {25, 18}, {34, 20}, {43, 18}, {50, 12}, {54, 0}}, 16);
        for (const Vec3 n : {Vec3(0, -1, .45f), Vec3(.41f, .04f, 1)}) {
            const auto dir = glm::normalize(n);
            turned(Brass, base + up * 34.f - dir * 1.2f, {{0, 22}, {0, 24}, {2.4f, 24}, {2.4f, 22}, {0, 22}},
                   24, dir);
        }
    }

    void cargo() {
        barrel({-61, 25, 0}, 35);
        barrel({-27, -40, 0}, 30);
        chest({56, 2, 0}, 91);
        if (use == Use::Dock) {
            for (int j = 0; j < 4; ++j) {
                const float z = 51 + j * 4.f;
                turned(Oak, {53, 4, z}, {{0, 12}, {0, 21}, {2, 23}, {4, 21}, {4, 12}, {0, 12}}, 19);
            }
        } else {
            for (int i = 0; i < 3; ++i)
                bottle({35 + 19.f * i, 0, 51}, i == 2 ? Glaze : Wine, 26 + 2.f * i);
        }
    }
    void tack() {
        for (float x : {-51.f, 51.f}) {
            for (float s : {-1.f, 1.f})
                beam(Walnut, {x, 36 * s, 3}, {x, 0, 84}, 11, 10);
        }
        beam(Oak, {-72, 0, 81}, {72, 0, 81}, 23, 14);
        for (float s : {-1.f, 1.f}) {
            beam(Wine, {-34, s * 27, 72}, {34, s * 27, 72}, 8, 39);
            beam(Chestnut, {-39, s * 15, 89}, {44, s * 15, 89}, 38, 13);
            beam(Walnut, {7, s * 34, 74}, {10, s * 36, 32}, 5, 4);
            beam(Iron, {10, s * 36, 33}, {19, s * 36, 21}, 2, 2);
            beam(Iron, {10, s * 36, 33}, {1, s * 36, 21}, 2, 2);
            beam(Iron, {0, s * 36, 21}, {20, s * 36, 21}, 2, 2);
        }
        beam(Chestnut, {-39, -31, 97}, {-39, 31, 97}, 11, 17);
        beam(Chestnut, {40, -26, 98}, {40, 26, 98}, 13, 14);
    }
    // A cold room retains the sockets and wicks. Ice hangs off the lip,
    // so an unlit candle can still be identified from the aisle.
    bool cold() const { return room.state == "frost" || room.state == "lost"; }
    // Sub-centimetre deposits follow the sill and the path of boots. These
    // surfaces have no collision and sit just above wood, inlay or fabric.
    void deposit(Finish m, Vec3 p, float w, float d, u32 seed) {
        const auto first = static_cast<u32>(mesh->vertices.size());
        vertex(p, up, uv(m, .5f, .5f));
        constexpr u32 sides = 17;
        for (u32 i = 0; i < sides; ++i) {
            const float a = kTurn * i / sides;
            const float r = .83f + .31f * noise(i, seed);
            const Vec2 v = Vec2(std::cos(a), std::sin(a)) * r;
            vertex(p + Vec3(v.x * w, v.y * d, -.06f), up, uv(m, .5f + .5f * v.x, .5f + .5f * v.y));
            mesh->indices.insert(mesh->indices.end(), {first, first + 1 + i, first + 1 + (i + 1) % sides});
        }
    }
    void tracks() {
        deposit(Frost, {0, 43, .88f}, 86, 43, room.seed);
        for (u32 i = 0; i < 15; ++i) {
            const float x = noise(room.seed, i) * 108, y = 38 + 48 * noise(i, 7);
            deposit(i % 3 == 0 ? Ice : Frost, {x, y, .95f + i * .019f}, 9 + 18 * std::abs(noise(i, 16)), 12,
                    i + 46);
        }
        const int count = room.state == "lost" ? 4 : 8;
        for (int i = 0; i < count; ++i) {
            const float x = std::sin(i * .76f) * 12 + (i % 2 == 0 ? 10 : -10);
            const float y = 45 + 41.f * i;
            const auto m = i < 2 ? Slate : i < 5 ? Frost : Ice;
            deposit(m, {x, y, 1.45f}, 8, 10, i + 4);
            deposit(m, {x - .4f, y - 13, 1.42f}, 6, 5, i + 1);
            for (u32 j = 0; j < 5; ++j)
                deposit(Frost, {x + 22 * noise(j, i), y + 25 * noise(i, j), 1.5f + j * .045f}, 1.53f, 2.13f,
                        i);
        }
        for (float s : {-1.f, 1.f}) {
            const auto p = Vec3(s * 98, room.size.y - 115, 1.02f);
            for (int j = 0; j < 8; ++j) {
                const auto a = p + Vec3(40 * noise(j, 23), 41 * noise(j, 58), j * .063f);
                deposit(j % 2 ? Ice : Frost, a, 18, 14, j);
            }
        }
    }

    void rime(Vec3 p, float span, int count) {
        for (int j = 0; j < count; ++j) {
            const float x = span * ((j + .5f + .34f * noise(room.seed, j)) / count - .5f);
            const float rn = noise(j, room.seed) + .5f;
            const float length = std::min(span * .83f, 3 + 24 * rn * rn);
            const float r = (.30f + .38f * rn) * span / count;
            turned(rn < .27f ? Frost : Ice, p + Vec3(x, noise(j, 6) * r, 0),
                   {{-length, 0}, {-length * .3f, r * .47f}, {-.5f, r}, {r * .5f, 0}}, 6,
                   {.08f * noise(5, j), 0, 1});
        }
    }
    void possessions() {
        chest({-43, 13, 0}, 92);
        for (int j = 0; j < 3; ++j) {
            const float z = 51 + j * 7.f;
            beam(j == 1 ? Linen : Wine, {-78, 17, z + 3.5f}, {-12, 17, z + 3.5f}, 43, 7);
        }
        for (float x : {-60.f, -28.f}) {
            block(Oak, {x, -5, 61}, {3, 2, 20});
            block(Oak, {x, 17, 72.4f}, {3, 45, 1.3f});
        }
        for (int j = 0; j < 2; ++j) {
            const auto pos = Vec3(47, -41, j * 33 + 17.f);
            turned(j ? Teal : Linen, pos, {{0, 0}, {0, 16}, {9, 17}, {68, 17}, {76, 16}, {76, 0}}, 16,
                   {0, 1, 0});
            for (float d : {11.f, 61.f})
                rod(Walnut, pos + Vec3(0, d, 0), pos + Vec3(0, d + 5, 0), 18, 16);
        }
        turned(Chestnut, {-42, -43, 0}, {{0, 14}, {6, 19}, {20, 17}, {29, 8}, {35, 11}, {35, 0}});
        rod(Walnut, {-42, -43, 27}, {-42, -43, 31}, 10);
    }
    void stock() {
        // Two objects per shelf, bottom row first. The right side stays in
        // the portrait. The opposite shelves hold supplies for the trade.
        enum Goods {
            Books,
            Flask,
            Mug,
            Keg,
            Coffer,
            Towels,
            Tub,
            Thread,
            Glass,
            Reflector,
            Shutter,
            Floats,
            Eggs,
            Drum,
            Skep,
            Crock,
            Weights,
            Scrolls,
            Washboard,
            Ink,
            Brushes,
            Sandglass,
            Rope,
            Sack,
            Loaf,
            Apples
        };
        using Shelves = std::array<Goods, 4>;
        const auto supplies = [&]() -> Shelves {
            switch (use) {
            case Use::Inn:
                return {Keg, Mug, Loaf, Crock};
            case Use::Forge:
            case Use::Armoury:
                return {Weights, Coffer, Mug, Tub};
            case Use::Treasury:
                return {Weights, Coffer, Ink, Books};
            case Use::Chapel:
            case Use::Archive:
                return {Books, Flask, Sandglass, Scrolls};
            case Use::School:
                return {Drum, Mug, Books, Scrolls};
            case Use::Stable:
                return {Tub, Keg, Rope, Sack};
            case Use::Dock:
                return {Floats, Keg, Mug, Scrolls};
            case Use::Shop:
                return {Crock, Weights, Sack, Coffer};
            default:
                switch (room.seed % 4) {
                case 0:
                    return {Thread, Flask, Books, Coffer};
                case 1:
                    return {Loaf, Mug, Crock, Books};
                case 2:
                    return {Coffer, Sack, Apples, Flask};
                default:
                    return {Towels, Tub, Thread, Mug};
                }
            }
        }();
        const auto& id = room.specimen;
        auto goods = supplies;
        if (id == "thaw.switch")
            goods = {Shutter, Scrolls, Reflector, Books};
        else if (id == "thaw.kiln")
            goods = {Glass, Mug, Flask, Crock};
        else if (id == "last_post.washer")
            goods = {Tub, Towels, Washboard, Thread};
        else if (id == "thaw.pilot" || id == "neighbours.lasso")
            goods = {Floats, Scrolls, Rope, Keg};
        else if (id == "last_post.watch" || id == "last_post.bell")
            goods = {Rope, Flask, Shutter, Mug};
        else if (id == "last_post.grain" || id == "neighbours.spice")
            goods = {Sack, Crock, Weights, Mug};
        else if (id == "last_post.sand" || id == "neighbours.hour")
            goods = {Sandglass, Scrolls, Flask, Coffer};
        else if (id == "last_post.orchard")
            goods = {Apples, Crock, Tub, Sack};
        else if (id == "last_post.oven" || id == "neighbours.crumb")
            goods = {Loaf, Mug, Sack, Eggs};
        else if (id == "neighbours.paint")
            goods = {Brushes, Crock, Reflector, Flask};
        else if (id == "neighbours.luck")
            goods = {Eggs, Thread, Mug, Coffer};
        else if (id == "neighbours.mirror" || id == "last_post.stitch" || id == "neighbours.moth")
            goods = {Reflector, Coffer, Thread, Towels};
        else if (id == "neighbours.drum")
            goods = {Drum, Tub, Mug, Rope};
        else if (id == "neighbours.swarm")
            goods = {Skep, Crock, Books, Mug};
        else if (id == "neighbours.storm")
            goods = {Crock, Towels, Flask, Mug};
        else if (id == "last_post.glass" || id == "thaw.echo")
            goods = {Reflector, Scrolls, Books, Glass};
        else if (id == "neighbours.chalk" || id == "last_post.runner" || id == "neighbours.chart")
            goods = {Ink, Books, Scrolls, Coffer};

        const auto placeGoods = [&](Goods piece, Vec3 p, u32 key) {
            const auto trim = noise(room.seed, key) < 0 ? Wine : Teal;
            switch (piece) {
            case Books:
                for (int j = -1; j <= 1; ++j) {
                    const auto binding = j == 0 ? Leather : j < 0 ? trim : Walnut;
                    const float h = 31 - j * 5 + 5 * noise(room.seed, key + j);
                    const auto q = p + Vec3(9 * j, -10 + j * j, 0);
                    block(Label, q + Vec3(0, 11, h / 2), {6, 20, h - 2});
                    for (float x : {-3.5f, 3.5f})
                        block(binding, q + Vec3(x, 11, h / 2), {1, 22, h});
                    rod(binding, q, q + up * h, 4, 8);
                    for (float z : {4.f, h - 6})
                        turned(Brass, q, {{z, 4.25f}, {z + 1.3f, 4.25f}}, 8);
                }
                break;
            case Flask:
                bottle(p, Glaze, 34 + 9 * noise(key, room.seed), 10);
                break;
            case Mug:
                cup(p);
                break;
            case Keg:
                turned(Chestnut, p, {{0, 11}, {14, 13}, {28, 11}, {29, 10}, {29, 0}}, 10);
                for (float z : {3.f, 23.f})
                    turned(Iron, p, {{z, 11}, {z, 12}, {z + 2, 12}, {z + 2, 11}}, 10);
                rod(Oak, p + Vec3(0, -11, 9), p + Vec3(0, -15, 9), 2.5f, 7);
                rod(Brass, p + Vec3(0, -14, 10), p + Vec3(0, -14, 14), 1, 6);
                break;
            case Coffer: {
                beam(Chestnut, p + Vec3(-13, 0, 9), p + Vec3(13, 0, 9), 22, 18);
                const auto lid = p + up * 14.f;
                turned(Oak, lid, {{-14, 0}, {-14, 10}, {-13, 11.5f}, {13, 11.5f}, {14, 10}, {14, 0}}, 12,
                       {1, 0, 0});
                for (float x : {-9.f, 9.f}) {
                    block(Iron, p + Vec3(x, -11, 8), {2.5f, 1, 16});
                    turned(Iron, lid, {{x - 1.25f, 12}, {x + 1.25f, 12}}, 12, {1, 0, 0});
                }
                block(Brass, p + Vec3(0, -11.8f, 13), {6, 1.4f, 9});
                rod(Coal, p + Vec3(0, -12, 14), p + Vec3(0, -13, 14), 1.2f, 6);
                break;
            }
            case Towels:
                roll(p + Vec3(-7, -13, 7), Linen, trim, 7, 26);
                roll(p + Vec3(7, -11, 7), trim, Linen, 7, 25);
                roll(p + Vec3(0, -14, 18), Linen, trim, 6, 26);
                break;
            case Tub:
                turned(Oak, p, {{0, 10}, {18, 14}, {18, 12}, {2, 9}, {2, 0}});
                for (float h : {4.f, 15.f})
                    turned(Iron, p, {{h - 1, 10.5f + h * .22f}, {h + 1, 11 + h * .22f}});
                if (id == "last_post.washer") {
                    // The cloth passes over the rim and falls towards the viewer.
                    const auto drape = [&](float u, float v) {
                        const float x = (u - .5f) * 13;
                        const float fold = std::sin(15 * u + v);
                        const float r =
                            std::clamp(std::min(12 + 13 * v, 15.3f - 30 * (v - .5f)), 8.6f, 15.3f);
                        return p + Vec3(x, -std::sqrt(r * r - x * x) + .45f * fold,
                                        5 + 15 * std::sin(v * kTurn * .5f) + .8f * fold);
                    };
                    sheet(Linen, 8, 8, drape);
                    sheet(trim, 8, 1,
                          [&](float u, float v) { return drape(u, .045f + .05f * v) + front * .25f; });
                }
                break;
            case Washboard:
                // Sloping copper ribs, two stiles, an open grip and a cake of soap.
                for (float s : {-1.f, 1.f})
                    beam(Oak, p + Vec3(11 * s, -6, .65f), p + Vec3(11 * s, 6, 41), 4, 4);
                for (int i = 0; i < 8; ++i) {
                    const auto q = p + Vec3(0, -5 + i, 5 + 3.4f * i);
                    rod(Copper, q - Vec3(10, 0, 0), q + Vec3(10, 0, 0), 1.85f, 6);
                }
                for (float z : {2.f, 31.f, 39.f})
                    beam(Chestnut, p + Vec3(-11, .3f * z - 6, z), p + Vec3(11, .3f * z - 6, z), 4.4f, 4);
                // Brace the tilted board against a rear foot below the grip.
                beam(Walnut, p + Vec3(-9, 12, 1.5f), p + Vec3(9, 12, 1.5f), 4, 3);
                beam(Walnut, p + Vec3(0, 12, 2), p + Vec3(0, 4, 31), 3, 3);
                beam(Linen, p + Vec3(-12, -12, 2.25f), p + Vec3(1, -12, 2.25f), 7, 4.5f);
                break;
            case Thread:
                for (float s : {-1.f, 1.f}) {
                    const auto q = p + Vec3(7 * s, 2 * s, 0);
                    const float h = s > 0 ? 22.f : 29.f;
                    rod(Oak, q, q + up * h, 6.5f);
                    turned(s > 0 ? Teal : Wine, q, {{2, 6.6f}, {3, 7}, {h - 3, 7}, {h - 2, 6.6f}});
                    rod(Iron, q + up * h, q + Vec3(3 * s, 0, h + 9), .6f, 5);
                    rod(Brass, q + Vec3(3 * s, 0, h + 8), q + Vec3(3 * s, 0, h + 10), 1.5f, 6);
                }
                break;
            case Glass:
                // Window panes in a slotted rack, shortest at the front.
                for (int j = 0; j < 3; ++j) {
                    const auto q = p + Vec3(3.f * j - 3, 7.f * j - 7, 0);
                    const float h = 22.f + 9 * j;
                    block(j == 1 ? Glaze : Ice, q + up * (h * .5f), {21, 2, h});
                    rod(Frost, q + Vec3(1, -1, h - 8), q + Vec3(7, -1, h - 2), .65f, 5);
                }
                for (float x : {-6.f, 6.f})
                    block(Oak, p + Vec3(x, 0, 2), {4, 24, 4});
                for (float y : {-10.f, -3.5f, 3.5f, 10.f})
                    block(Walnut, p + Vec3(0, y, 6), {29, 3, 6});
                break;
            case Reflector:
            case Shutter: {
                const bool signal = piece == Shutter;
                const auto q = p + up * 23.f;
                block(Walnut, p + up * 2.f, {24, 17, 4});
                block(Brass, p + up * 8.f, {5, 4, 9});
                medallion(signal ? Copper : Walnut, q + Vec3(0, 3, 0), 14, 15, 6, 16);
                medallion(signal ? Coal : Ice, q + front * 3.f, 11, 12, 1, 16);
                if (signal) {
                    for (int j = -2; j <= 2; ++j)
                        block(Brass, q + Vec3(0, -5, 4 * j), {22 - 2.f * std::abs(j), 3, 2});
                    rod(Brass, q + Vec3(11, 0, 0), q + Vec3(14, 0, 16), 1);
                } else {
                    rod(Frost, q + Vec3(-6, -4, -3), q + Vec3(4, -4, 7), 1);
                    eyelet(Brass, q + Vec3(0, 0, 16), 3, 1.5f);
                }
                break;
            }
            case Floats:
                for (float s : {-1.f, 1.f}) {
                    const auto q = p + Vec3(7.5f * s, 3 * s, 0);
                    turned(Label, q, {{0, 4}, {9, 7}, {21, 6}, {29, 3}, {29, 0}}, 10);
                    turned(s > 0 ? Wine : Teal, q, {{10, 7.2f}, {18, 6.6f}}, 10);
                    eyelet(Brass, q + Vec3(0, 1, 31), 3, 1.6f);
                }
                break;
            case Eggs:
                turned(Chestnut, p, {{0, 9}, {8, 14}, {10, 14}, {10, 13}, {2, 8}, {2, 0}});
                for (Vec3 d : {Vec3(-6, -3, 3), Vec3(6, -3, 3), Vec3(0, 6, 3)})
                    turned(Linen, p + d, {{0, 0}, {2, 4}, {6, 5}, {12, 4}, {16, 2}, {17, 0}}, 9);
                break;
            case Drum:
                rod(trim, p, p + up * 24.f, 12, 12);
                for (float z : {0.f, 22.f})
                    rod(Linen, p + up * z, p + up * (z + 3), 14, 12);
                for (int j = 0; j < 6; ++j) {
                    const auto end = [&](int k) {
                        const float a = (k - 3) * kTurn / 14;
                        return p + Vec3(13 * std::sin(a), -13 * std::cos(a), k % 2 ? 23 : 2);
                    };
                    rod(Label, end(j), end(j + 1), .8f, 5);
                }
                break;
            case Skep:
                for (int j = 0; j < 7; ++j) {
                    const float r = 14 - .28f * j * j;
                    turned(Label, p + up * (5.f * j), {{0, r - 1}, {2, r}, {5, r - 1}, {5, 0}});
                }
                medallion(Coal, p + Vec3(0, -13, 5), 3, 4, 1.5f);
                break;
            case Crock:
                turned(Glaze, p, {{0, 8}, {5, 11}, {19, 12}, {23, 9}, {24, 9}});
                turned(Linen, p, {{20, 13}, {25, 10}, {26, 0}});
                turned(trim, p, {{22, 12.3f}, {24, 11}});
                break;
            case Weights:
                for (float s : {-1.f, 1.f}) {
                    const auto q = p + Vec3(7.5f * s, 0, 0);
                    const float h = s < 0 ? 12.f : 19.f;
                    turned(Iron, q, {{0, 7}, {h, 5}, {h, 0}}, 8);
                    eyelet(Brass, q + Vec3(0, 1, h + 3), 4, 2);
                }
                break;
            case Scrolls:
                for (float s : {-1.f, 1.f}) {
                    const auto q = p + Vec3(6 * s, 1, 0);
                    const float h = 30 + 5 * s;
                    turned(Linen, q, {{0, 5}, {h, 5}, {h, 4}, {h - 5, 4}, {h - 5, 0}}, 9);
                    turned(trim, q, {{11, 5.25f}, {15, 5.25f}}, 9);
                    rod(Wine, q + Vec3(0, -5, 13), q + Vec3(0, -6, 13), 2.8f, 7);
                }
                break;
            case Ink: {
                const auto q = p + Vec3(-4, 0, 0);
                turned(Glaze, q, {{0, 8}, {3, 9}, {9, 8}, {12, 4}, {14, 4}, {15, 5}, {15, 0}}, 10);
                turned(Brass, q, {{12, 4.5f}, {14, 4.5f}}, 10);
                const auto feather = [&](float t, float w = 0) {
                    return q + Vec3(2 + 14 * t * t + w, -.4f * std::abs(w), 17 + 25 * t - w * .5f);
                };
                rod(Oak, q + up * 14.f, feather(.55f), .7f, 6);
                rod(Oak, feather(.55f), feather(1), .45f, 6);
                for (float s : {-1.f, 1.f}) {
                    for (int i = 0; i < 5; ++i) {
                        const float t = i * .16f, w = s * (5 - std::abs(i - 2));
                        const auto a = feather(t), b = feather(t + .1f, w);
                        const auto c = feather(t + .31f, w * .9f), d = feather(t + .16f);
                        if (s < 0)
                            quad(Linen, d, c, b, a);
                        else
                            quad(Label, a, b, c, d);
                    }
                }
                break;
            }
            case Brushes:
                turned(Copper, p, {{0, 7}, {3, 8}, {17, 9}, {18, 10}, {19, 9}, {19, 8}, {4, 7}, {4, 0}}, 10);
                for (int j = -1; j <= 1; ++j) {
                    const auto q = p + Vec3(0, 3 * j, 6);
                    const auto d = glm::normalize(Vec3(.32f * j, 0, 1));
                    const float h = 27.f - 7 * j * j;
                    rod(Oak, q, q + d * h, 1.1f, 6);
                    turned(Brass, q, {{h - 1, 1.3f}, {h + 3, 2.7f}}, 6, d);
                    turned(j < 0   ? Wine
                           : j > 0 ? Teal
                                   : Linen,
                           q, {{h + 3, 2.7f}, {h + 6, 3.2f}, {h + 10, 0}}, 7, d);
                }
                break;
            case Sandglass:
                for (float z : {0.f, 35.f})
                    turned(Walnut, p + up * z, {{0, 0}, {0, 13}, {3, 13}, {4, 11}, {4, 0}}, 10);
                for (float x : {-11.f, 11.f})
                    rod(Brass, p + Vec3(x, 0, 3), p + Vec3(x, 0, 36), 1.25f, 6);
                turned(Ice, p, {{4, 6}, {7, 9}, {11, 8}, {19, 1.4f}, {21, 1.4f}, {28, 8}, {32, 9}, {35, 6}},
                       10);
                turned(Label, p, {{4, 6.3f}, {7, 9.25f}, {10, 8.5f}}, 10);
                turned(Brass, p, {{18, 2.6f}, {22, 2.6f}}, 8);
                break;
            case Rope: {
                // A hank hanging from its own table peg, lashed at the crown.
                beam(Walnut, p + Vec3(-13, 0, 2), p + Vec3(13, 0, 2), 17, 4);
                block(Oak, p + Vec3(0, 5, 19), {5, 4, 30});
                rod(Oak, p + Vec3(0, 4, 25), p + Vec3(0, -8, 25), 1.7f, 6);
                const auto q = p + up * 18.f;
                for (float r : {7.8f, 12.f})
                    turned(Label, q, {{-2, r - 2}, {-2, r + 2}, {3, r + 2}, {5, r}, {3, r - 2}, {-2, r - 2}},
                           14, front);
                block(trim, q + Vec3(0, -1.5f, 10), {4, 8, 9});
                stringOf(Label, {q + Vec3(3, -4, 11), q + Vec3(9, -7, -7), p + Vec3(14, -8, 1.2f)}, 1);
                break;
            }
            case Sack:
                turned(Label, p, {{0, 9}, {4, 12}, {14, 13}, {24, 11}, {30, 5}, {37, 10}, {38, 8}, {33, 0}},
                       11);
                turned(trim, p, {{27, 8.5f}, {29, 7}, {31, 6.5f}}, 10);
                stringOf(trim, {p + Vec3(-3, -11, 19), p + Vec3(0, -7, 29), p + Vec3(7, -10, 22)}, .95f);
                break;
            case Loaf:
                turned(Oak, p, {{0, 11}, {3, 14}, {4, 12}, {3, 0}}, 10);
                turned(Label, p, {{3, 9}, {7, 13}, {12, 12}, {17, 9}, {19, 6}, {20, 0}}, 12);
                for (float x : {-6.f, 0.f, 6.f})
                    rod(Linen, p + Vec3(x - 2, -10 + .07f * x * x, 14),
                        p + Vec3(x + 1, -5, 19 - .05f * x * x), .85f, 5);
                break;
            case Apples:
                turned(Glaze, p, {{0, 7}, {3, 9}, {9, 14}, {11, 14}, {11, 13}, {4, 8}, {4, 0}}, 10);
                for (Vec3 d : {Vec3(-6, -3, 6), Vec3(6, -3, 6), Vec3(0, 6, 6), Vec3(0, 0, 15)}) {
                    const auto q = p + d;
                    turned(d.x > 0 ? Copper : Wine, q, {{0, 2}, {5, 5.7f}, {9, 5}, {11, 3}, {10, 0}}, 8);
                    rod(Chestnut, q + up * 10.f, q + Vec3(1, 0, 14), .65f, 5);
                }
                break;
            }
        };
        // Don't mirror a full set of tools in a room with no named resident.
        const auto reserve = goods != supplies                    ? supplies
                             : room.style == InteriorStyle::Wagon ? Shelves{Scrolls, Coffer, Sack, Books}
                             : room.seed & 1                      ? Shelves{Tub, Towels, Crock, Mug}
                                                                  : Shelves{Loaf, Sack, Apples, Keg};
        for (int side : {-1, 1}) {
            shelfJoinery(side);
            const auto& display = side > 0 ? goods : reserve;
            // Each centre can move one unit across. A piece reaches at most 15
            // sideways and the deepest books reach 15.5 on a 36-deep shelf.
            for (u32 i = 0; i < 4; ++i) {
                const auto key = side > 0 ? i : i + 4;
                const float x = side * 89 + (i % 2 ? 16 : -16) + 2 * noise(room.seed, key);
                const Vec3 p(x, room.size.y + 118 + 3 * noise(key, room.seed), 106 + 51 * (i / 2));
                placeGoods(display[side > 0 ? i : (i + 1 + room.seed % 3) % 4], p, key);
            }
            // Fourteen units of headroom under the soffit.
            const Vec3 top(side * 89, room.size.y + 118, 208);
            const auto first = display[0];
            if (first == Glass || first == Eggs || first == Skep || first == Crock) {
                for (float x : {-16.f, 16.f})
                    for (int j = 0; j < (x > 0 ? 2 : 3); ++j)
                        turned(first == Glass ? Ice : Glaze, top + Vec3(x, 0, 3 * j),
                               {{0, 8}, {5, 14}, {5, 12}, {2, 8}, {2, 0}}, 9);
            } else if (first == Tub || first == Thread || first == Reflector || first == Floats) {
                for (float x : {-22.f, 18.f})
                    roll(top + Vec3(x, -12, 6), x < 0 ? Teal : Linen, Leather, 6, 26);
                parcel(top + Vec3(-2, 0, 0), {25, 22, 11});
            } else {
                const float sign = noise(room.seed, 13) < 0 ? 1.f : -1.f;
                book(top + Vec3(-17 * sign, 0, 0), side > 0 ? Wine : Teal);
                for (float x : {9.f, 22.f})
                    roll(top + Vec3(x * sign, -14, 5), Linen, Leather, 5, 27);
            }
        }
    }

    void stand() {
        for (float s : {-1.f, 1.f}) {
            const float x = s * 42;
            turned(Walnut, {x, 0, 0},
                   {{0, 11},
                    {4, 12},
                    {10, 10},
                    {15, 6},
                    {22, 8},
                    {28, 5},
                    {66, 5},
                    {73, 8},
                    {78, 6},
                    {86, 12},
                    {91, 12}});
            beam(Chestnut, {x, -29, 4}, {x, 29, 4}, 16, 8);
            beam(Oak, {x, -31, 86}, {x, 31, 86}, 19, 8);
        }
        beam(Walnut, {-53, 0, 28}, {53, 0, 28}, 8, 10);
        beam(Oak, {-58, 0, 92}, {58, 0, 92}, 72, 8);
        beam(Copper, {-52, -36, 92}, {52, -36, 92}, 2, 3);
        for (float x : {-43.f, 43.f})
            rod(Brass, {x, -36, 92}, {x, -39, 92}, 2.4f);
        block(Teal, {0, -1, 96.4f}, {81, 61, .8f});
        for (float x : {-38.f, 38.f})
            block(Brass, {x, -1, 96.9f}, {1, 60, .3f});
    }

    // Unlike cut stone, a strip of cloth or a bent handle needs shared
    // normals and continuous UVs. Keep the outer seam split for texturing.
    template <class Surface>
    void sheet(Finish m, int around, int rows, Surface sampleAt) {
        const auto first = static_cast<u32>(mesh->vertices.size());
        const u32 stride = around + 1;
        for (int j = 0; j <= rows; ++j)
            for (int i = 0; i <= around; ++i) {
                const float u = static_cast<float>(i) / around, v = static_cast<float>(j) / rows;
                const auto a = sampleAt(u, v);
                constexpr float e = .0005f;
                const Vec3 tangent = sampleAt(std::min(1.f, u + e), v) - sampleAt(std::max(0.f, u - e), v);
                const Vec3 rise = sampleAt(u, std::min(1.f, v + e)) - sampleAt(u, std::max(0.f, v - e));
                vertex(a, glm::normalize(glm::cross(tangent, rise)), m, u, v);
                if (i == around || j == rows)
                    continue;
                const auto k = first + j * stride + i;
                mesh->indices.insert(mesh->indices.end(),
                                     {k, k + 1, k + stride + 1, k, k + stride + 1, k + stride});
                mesh->lines.insert(mesh->lines.end(), {k, k + 1, k, k + stride});
            }
    }
#include "furnishing_clues.inc"

    void assay() {
        const Vec3 silver(5, -4.6f, 2), lead(10.2f, 3.6f, 2);
        // A folded, striped towel. The upper leaf is set back enough for
        // the darker turned edge to read under the coins.
        const auto cloth = cursor();
        beam(Label, {-19, 0, .5f}, {19, 0, .5f}, 23, 1);
        const auto leaf = cursor();
        beam(Linen, {-18.8f, .45f, 1.5f}, {18.5f, .45f, 1.5f}, 21.8f, 1);
        // Only the top face takes prints. In these coordinates the two
        // coins sit at (0, 0) and (1, 0), independent of the counter pose.
        const Vec2 start(point(silver)), span = Vec2(point(lead)) - start;
        const Vec2 across(-span.y, span.x);
        for (auto i = leaf; i < cursor(); ++i) {
            auto& p = mesh->vertices[i];
            if (p.nz < .99f)
                continue;
            const Vec2 offset = (Vec2(p.x, p.y) - start) / glm::dot(span, span);
            p.uMin = 4 + glm::dot(offset, span);
            p.uMax = -4 + glm::dot(offset, across);
        }
        for (float s : {-1.f, 1.f}) {
            for (float inset : {15.4f, 16.8f}) {
                const auto x = s * inset;
                beam(Teal, {x, -10.2f, 2}, {x, 11.1f, 2}, inset < 16 ? .9f : .4f, .14f);
            }
        }
        finish(cloth, Response::Damp, .63f);

        const Vec3 mug(-7, 2, 2);
        turned(Copper, mug,
               {{0, 5.9f},
                {.8f, 6.2f},
                {1.6f, 5.8f},
                {13, 6.9f},
                {14, 7.4f},
                {14.6f, 7.1f},
                {14.6f, 6.4f},
                {11, 6}},
               24);
        turned(Brass, mug, {{11, 6.8f}, {11.7f, 6.9f}}, 24);
        sheet(Brass, 8, 16, [&](float u, float v) {
            const auto a = kTurn * u, b = kTurn * (.5f * v - .25f);
            // The cup widens near the lip. Embed the upper mount in the
            // copper between the inner and outer walls, above the water.
            const float mount = 5.5f + .95f * glm::smoothstep(.75f, 1.f, v);
            return mug + Vec3(-mount - (5 + .8f * std::cos(a)) * std::cos(b), -.8f * std::sin(a),
                              7.6f + (4.8f + .8f * std::cos(a)) * std::sin(b));
        });
        const auto water = cursor();
        turned(Teal, mug, {{12.4f, 6.25f}, {12.2f, 5.9f}, {12.2f, 0}}, 24);
        finish(water, Response::Water, 1, point(mug));

        const auto penny = [&](Vec3 p, Finish metal, Response motion) {
            const auto wet = cursor();
            turned(metal, p,
                   {{0, 0},
                    {0, 3.55f},
                    {.14f, 3.8f},
                    {.7f, 3.8f},
                    {.91f, 3.55f},
                    {.91f, 3.18f},
                    {.74f, 3},
                    {.74f, 0}},
                   24);
            // Same die, different stock. A boss and six short rays survive wear.
            turned(metal, p, {{.73f, 1.12f}, {.93f, .8f}, {1, 0}}, 12);
            for (int j = 0; j < 6; ++j) {
                const float a = kTurn * j / 6 + p.x;
                const auto dir = Vec3(std::cos(a), std::sin(a), 0);
                const auto top = p + up * .82f;
                rod(metal, top + dir * 1.37f, top + dir * 2.58f, .18f, 6);
            }
            finish(wet, motion);
        };
        penny(silver, Frost, Response::SilverCoin);
        penny(lead, Iron, Response::LeadCoin);
    }

    void honeyPot() {
        const Vec3 jar(-6, 3, 0);
        turned(Linen, jar,
               {{0, 6}, {1, 6.5f}, {2, 6.3f}, {4, 8.8f}, {8, 10}, {11, 9.8f}, {13.8f, 8.3f}, {14.3f, 7.6f}},
               24);
        for (const float z : {7.2f, 8.6f})
            turned(Teal, jar, {{z, 10.05f}, {z + .52f, 10.08f}}, 24);
        const auto glaze = cursor();
        turned(Glaze, jar,
               {{13.3f, 8.7f},
                {14.8f, 7.9f},
                {15.7f, 8.3f},
                {16.3f, 8.1f},
                {16.3f, 7.1f},
                {15.7f, 6.9f},
                {13, 7.5f}},
               24);
        finish(glaze, Response::Lens, .28f);

        // The spoon rests across the near edge of the composition. Draw
        // the hollow bowl and a short, flared handle in the same wood.
        const Vec3 bowl(2, -8, 0);
        turned(Chestnut, bowl,
               {{0, 1.3f}, {.38f, 2}, {1.55f, 3.2f}, {1.9f, 3.1f}, {1.85f, 2.64f}, {1.1f, 2.15f}}, 20);
        turned(Chestnut, bowl + Vec3(2.45f, 1, 1.45f),
               {{0, .62f}, {2, .84f}, {10, .69f}, {13, 1.1f}, {14, .85f}, {14.5f, 0}}, 12, {14, 6, -.4f});
        const auto honey = cursor();
        turned(Brass, jar, {{14.8f, 7.2f}, {14.62f, 6.55f}, {14.77f, 5.4f}, {14.7f, 0}}, 24);
        turned(Brass, bowl, {{1.46f, 2.52f}, {1.85f, 2}, {2.1f, 1.25f}, {2.13f, 0}}, 16);
        stringOf(Brass, {{-6, -4, 16}, {-6, -5, 16.35f}, {-6, -5.6f, 13.6f}, {-6, -6.8f, 11}}, .48f);
        turned(Brass, {-6, -6.95f, 9.5f}, {{0, 0}, {.2f, .6f}, {.8f, .84f}, {2, .4f}}, 12);
        finish(honey, Response::Lens, .08f);
    }

    void thunderJar() {
        // Opaque atlas. Two tints of bottle glass meet at the meniscus.
        // The reflection continues across both sides of the waterline.
        const auto glass = cursor();
        turned(Glaze, {}, {{0, 8}, {.5f, 9.3f}, {1.7f, 9.7f}, {2.2f, 9.55f}}, 32);
        turned(Teal, {}, {{2.2f, 9.55f}, {3, 9.85f}, {12, 9.85f}, {12.4f, 9.74f}}, 32);
        turned(Ice, {}, {{12.4f, 9.74f}, {12.62f, 9.85f}, {12.92f, 9.85f}}, 32);
        turned(Glaze, {},
               {{12.92f, 9.85f},
                {18, 9.85f},
                {19, 9.6f},
                {20.5f, 8.4f},
                {21.4f, 7.4f},
                {23, 7.4f},
                {23.5f, 8.2f},
                {24.6f, 8.2f}},
               32);
        sheet(Ice, 2, 12, [](float u, float v) {
            const float a = -.68f + (.06f + .04f * v) * u + .06f * std::sin(3 * v);
            const float r = 9.91f - .29f * std::pow(v, 25.f);
            return Vec3(r * std::sin(a), -r * std::cos(a), 3.3f + v * 15.7f);
        });
        finish(glass, Response::Lens);
        const auto water = cursor();
        turned(Teal, {}, {{12.58f, 9.78f}, {12.58f, 0}}, 32);
        finish(water, Response::Water, 1, point({}));
        turned(Brass, {}, {{22, 7.6f}, {22.8f, 7.6f}}, 24);
        const auto lid = cursor();
        // Seat the underside on the mouth. The skirt clears the glass
        // as the near edge rises around the far lip.
        turned(Copper, {},
               {{24.6f, 0},
                {24.6f, 8.25f},
                {24, 8.25f},
                {24, 8.3f},
                {24.4f, 8.75f},
                {25.3f, 8.75f},
                {26.1f, 8},
                {26.1f, 7.5f},
                {25.8f, 7.1f},
                {26.7f, 3},
                {26.7f, 0}},
               32);
        turned(Brass, {},
               {{26.5f, 2.9f},
                {27.1f, 3},
                {27.5f, 1.55f},
                {28.6f, 1.4f},
                {29.4f, 2.3f},
                {30.3f, 2.1f},
                {30.7f, 0}},
               20);
        finish(lid, Response::JarLid, 1, point({0, 8.75f, 24}));
    }

    void counterWork(const CounterScene& scene) {
        origin = scene.base();
        onCounter = true;
        switch (scene.work) {
        case CounterScene::Coins:
            assay();
            break;
        case CounterScene::Honey:
            honeyPot();
            break;
        case CounterScene::Jar:
            thunderJar();
            break;
        }
        onCounter = false;
        origin = {};
    }

    void structure() {
        const auto half = room.size.x * .5f, depth = room.size.y;
        if (upstairs()) {
            runner();
            return;
        }
        // The shell has one crossbeam at the junction of each pair of wall bays.
        const int spans = static_cast<int>(std::ceil(depth / 400.f));
        for (float s : {-1.f, 1.f})
            beam(Walnut, {s * (half - 20), 12, 333}, {s * (half - 20), depth - 12, 333}, 30, 35);
        for (int i = 1; i < spans; ++i) {
            const float y = std::round(i * depth / spans);
            beam(Chestnut, {-half + 17, y, 307}, {half - 17, y, 307}, 31, 12);
            for (float s : {-1.f, 1.f}) {
                const auto x = s * (half - 27);
                beam(Chestnut, {x, y, 275}, {x - s * 87, y, 318}, 18, 15);
                block(Walnut, {x, y, 290}, {22, 30, 42});
                block(Iron, {x - s * 77, y, 322}, {11, 33, 44});
                for (float side : {-1.f, 1.f})
                    rod(Brass, {x - s * 77, y + side * 16, 318}, {x - s * 77, y + side * 19, 318}, 2.9f);
            }
        }
        runner();
    }
    void runner() {
        const auto depth = room.size.y;
        if (room.state == "lost" || use == Use::Forge || use == Use::Stable || use == Use::Dock ||
            use == Use::School)
            return;
        const int count = static_cast<int>((depth - 200) / 120);
        const float step = (depth - 229) / count;
        for (int i = 0; i < count; ++i) {
            const float y = 133 + i * step;
            quad(Carpet, {-71, y, .7f}, {71, y, .7f}, {71, y + step, .7f}, {-71, y + step, .7f});
        }
        for (float x = -66; x <= 66; x += 3) {
            const auto fringe = 8 + 1.9f * std::sin(x);
            block(Linen, {x, 133 - fringe * .5f, .5f}, {1.6f, fringe, .4f});
            block(Linen, {x, depth - 96 + fringe * .5f, .5f}, {1.6f, fringe, .4f});
        }
    }
    // Each piece is authored facing -Y. A quarter turn towards the
    // aisle is enough for the side bays. Never reflect the mesh winding.
    void locate(float x, float y, float wall = 0) {
        origin = {x, y, 0};
        along = wall == 0 ? Vec3(1, 0, 0) : Vec3(0, -wall, 0);
        back = glm::cross(up, along);
    }
    void footprint(float length, float depth, float height, Vec2 offset = {}) {
        // Overlap the cylinders along long edges so the player's radius
        // rounds shallow corners without getting trapped between them.
        if (fires)
            return;
        const auto radius = std::min({31.f, length * .5f, depth * .5f});
        const Vec2 spread = Vec2(length, depth) - Vec2(radius * 2);
        const auto steps = [&](float span) {
            return std::max(1, 1 + static_cast<int>(std::ceil(span / (1.4f * radius))));
        };
        const auto coord = [](int i, int count) {
            return count == 1 ? 0.f : static_cast<float>(i) / (count - 1) - .5f;
        };
        const int nx = steps(spread.x), ny = steps(spread.y);
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < ny; ++j) {
                const Vec2 p = offset + Vec2(coord(i, nx), coord(j, ny)) * spread;
                obstacles.push_back({point(Vec3(p, 0)), radius, height});
            }
    }

    enum Item { Bed, Supper, Counter, Desk, Pews, Altar, Forge, Rack, Cargo, Tack, Chest };
    Item item(int index) const {
        const auto row = index / 2;
        const bool other = index % 2 != 0;
        switch (use) {
        case Use::Home:
            if (index == 0)
                return Bed;
            if (index == 1)
                return Supper;
            return (index + room.seed) % 3 == 1 ? Desk : Chest;
        case Use::Inn:
            if (index == 0)
                return Counter;
            return index == 1 ? Cargo : Supper;
        case Use::Chapel:
            return row ? Pews : Altar;
        case Use::Armoury:
            return other ? Rack : (row ? Forge : Counter);
        case Use::Forge:
            return other ? Forge : (row ? Rack : Counter);
        case Use::School:
            return other ? Rack : Pews;
        case Use::Treasury:
            return other ? Chest : (row ? Desk : Counter);
        case Use::Archive:
            return other ? Desk : (row ? Chest : Altar);
        case Use::Dock:
            return index == 0 ? Desk : Cargo;
        case Use::Stable:
            return other ? Tack : Cargo;
        case Use::Shop:
            return index == 0 ? Counter : (other ? Cargo : Chest);
        }
        return Chest;
    }
    void place(Item kind) {
        switch (kind) {
        case Bed:
            footprint(220, 113, 68, {0, 8});
            footprint(100, 52, 51, {45, -79});
            if (mesh)
                bed();
            break;
        case Supper:
            candle({-17, -3, 81}, 34);
            footprint(193, 84, 81);
            for (float s : {-1.f, 1.f})
                footprint(188, 34, 46, {0, s * 72});
            if (mesh)
                supper();
            break;
        case Desk:
            candle({-79, 22, 81}, 39);
            footprint(193, 84, 81);
            footprint(188, 34, 46, {0, -67});
            if (mesh)
                desk();
            break;
        case Pews:
            for (float y : {-39.f, 39.f}) {
                footprint(188, 34, 46, {0, y});
                if (mesh)
                    bench(y);
            }
            break;
        case Altar:
            for (int i = -3; i <= 3; ++i)
                candle({i * 21.f, 2, 99}, static_cast<float>(34 - 3 * std::abs(i)));
            footprint(174, 77, 99);
            if (mesh)
                shrine();
            break;
        case Counter:
            candle({-84, 16, 108}, 30);
            footprint(233, 84, 108);
            if (use == Use::Inn)
                for (float x : {-61.f, 68.f})
                    footprint(40, 40, 62, {x, -77});
            if (mesh)
                counter();
            break;
        case Forge:
            footprint(72, 72, 99, {-46, 0});
            footprint(66, 66, 80, {63, 22});
            if (mesh)
                smithy();
            break;
        case Rack:
            footprint(166, 64, 117);
            if (mesh)
                rack();
            break;
        case Cargo:
            footprint(70, 70, 84, {-61, 25});
            footprint(60, 60, 71, {-27, -40});
            footprint(94, 54, 51, {56, 2});
            if (mesh)
                cargo();
            break;
        case Tack:
            footprint(143, 78, 107);
            if (mesh)
                tack();
            break;
        case Chest:
            footprint(149, 54, 51);
            if (mesh)
                chest({0, 0, 0}, 145);
            break;
        }
    }

#include "furnishing_court.inc"
#include "furnishing_dressing.inc"
#include "furnishing_layouts.inc"

public:
#include "furnishing_signs.inc"

    Interior(MeshBatch* batch, const FurnishingRoom& r, std::vector<FurnishingFire>* lights = nullptr)
        : mesh(batch), fires(lights), room(r), use(purpose(r.type)) {}
    std::vector<FurnishingObstacle> build() {
        const auto half = room.size.x * .5f, depth = room.size.y;
        if (mesh && cold())
            tracks();
        if (mesh && room.host && room.style != InteriorStyle::Court && room.state != "lost") {
            stock();
            if (const auto scene = counterScene(room))
                counterWork(*scene);
        }
        if (upstairs()) {
            upperRoom();
            locate(0, 0);
        }
        const auto mirror = room.seed % 2 == 0 ? 1.f : -1.f;
        const auto clue = furnishingClue(room);
        switch (room.style) {
        case InteriorStyle::Court:
            court();
            return std::move(obstacles);
        case InteriorStyle::Wagon:
            wagon(mirror, clue);
            return std::move(obstacles);
        case InteriorStyle::Tower:
            tower(mirror, clue);
            return std::move(obstacles);
        case InteriorStyle::Vault:
            vault(mirror, clue);
            return std::move(obstacles);
        case InteriorStyle::Timber:
            break;
        }
        if (mesh)
            structure();
        dressing();
        const auto rear = (upstairs() ? 1.f : mirror) * (half * .5f + 51);
        locate(-rear, depth - 71);
        footprint(174, 99, 145);
        if (fires && !cold())
            fires->push_back({point({0, -11, 20}), 52});
        for (float x : {-61.f, 63.f})
            candle({x, -32, 142.5f}, x > 0 ? 34.f : 27.f);
        if (mesh)
            hearth();
        if (upstairs())
            locate(188, depth - 127, 1);
        else
            locate(rear, depth - 49);
        footprint(164, 51, 207);
        for (float s : {-1.f, 1.f})
            candle({s * 54, -6, 207}, 29);
        if (mesh)
            casework();

        if (const float divider = partition(room); divider > 0) {
            timberSide(mirror, clue, 62, divider - 24, 2);
            timberSide(mirror, clue, divider + 24, depth - 140, 0);
        } else
            timberSide(mirror, clue, 62, depth - 140, 0);
        return std::move(obstacles);
    }
};
} // namespace

std::optional<Vec3> counterFocus(const FurnishingRoom& room) {
    if (const auto scene = counterScene(room))
        return scene->focus;
    return std::nullopt;
}

std::optional<Vec3> jarDripPoint(const FurnishingRoom& room) {
    if (const auto scene = counterScene(room); scene && scene->work == CounterScene::Jar)
        return scene->base() + Vec3(-5.2f, -8.f, 26.f);
    return std::nullopt;
}

std::optional<Vec3> furnishingClue(FurnishingRoom room) {
    if (room.style == InteriorStyle::Court || !fits(room))
        return std::nullopt;
    static constexpr std::array<std::pair<std::string_view, float>, 7> heights{{{"coat", 139.f},
                                                                                {"bell", 121.f},
                                                                                {"ledger", 102.f},
                                                                                {"barrel", 121.f},
                                                                                {"scope", 116.f},
                                                                                {"lantern", 121.f},
                                                                                {"ice", 113.f}}};
    for (const auto& [name, z] : heights) {
        if (room.prop == name) {
            // Shift the stand towards the next bay so that the object is in the
            // entrance sight line. Leave its front edge clear of the runner.
            const float divider = partition(room);
            return Vec3(room.seed % 2 == 0 ? 134.f : -134.f,
                        divider > 0 ? std::min(273.f, divider - 85) : 273.f, z);
        }
    }
    return std::nullopt;
}

core::Image furnishingsAtlas(const ArchitectureArt& art) {
    core::Image image(4 * kTile, 4 * kTile);
    const auto byte = [](float v) { return static_cast<u8>(std::clamp(v, 0.f, 255.f)); };
    for (u32 y = 0; y < image.height(); ++y)
        for (u32 x = 0; x < image.width(); ++x) {
            const auto m = static_cast<Finish>(4 * (y / kTile) + x / kTile);
            auto rgb = swatch(art, m, x % kTile, y % kTile);
            image.at(x, y) = {byte(rgb.r), byte(rgb.g), byte(rgb.b), 255};
        }
    return image;
}
void addStreetMarks(WorldMesh& mesh, std::span<const StreetMark> marks) {
    MeshBatch batch;
    const FurnishingRoom outside;
    Interior joiner(&batch, outside);
    for (const auto& mark : marks)
        joiner.streetMark(mark);
    if (batch.indices.empty())
        return;
    if (mesh.batches.empty()) {
        const auto& v = batch.vertices.front();
        mesh.boundsMin = mesh.boundsMax = Vec3(v.x, v.y, v.z);
    }
    for (const auto& v : batch.vertices) {
        const Vec3 p(v.x, v.y, v.z);
        mesh.boundsMin = glm::min(mesh.boundsMin, p);
        mesh.boundsMax = glm::max(mesh.boundsMax, p);
    }
    batch.texture = kFurnishingsTexture;
    batch.sectors.push_back(
        {0, 0, static_cast<u32>(batch.indices.size()), 0, static_cast<u32>(batch.lines.size())});
    mesh.batches.push_back(std::move(batch));
}

std::vector<FurnishingObstacle> addFurnishings(WorldMesh& mesh, FurnishingRoom room) {
    if (!fits(room))
        return {};
    auto& batch = mesh.batches.emplace_back();
    batch.texture = kFurnishingsTexture;
    auto obstacles = Interior(&batch, room).build();
    batch.sectors.push_back(
        {1, 0, static_cast<u32>(batch.indices.size()), 0, static_cast<u32>(batch.lines.size())});
    return obstacles;
}
std::vector<FurnishingFire> furnishingFires(FurnishingRoom room) {
    std::vector<FurnishingFire> result;
    if (fits(room))
        Interior(nullptr, room, &result).build();
    return result;
}
std::vector<FurnishingObstacle> furnishingObstacles(FurnishingRoom room) {
    if (!fits(room))
        return {};
    return Interior(nullptr, room).build();
}
} // namespace mm6r::assets
