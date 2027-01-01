#include "mm6r/render/precipitation.h"

#include "mm6r/assets/surface.h"
#include "mm6r/render/camera.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

namespace mm6r::render {
namespace {
using Kind = PrecipitationKind;
using Particle = PrecipitationParticle;

constexpr int kRain = 4352, kSnow = 2900, kVisible = 1000, kImpacts = 200;
constexpr int kOutlets = 32, kRunoff = 64;
constexpr Vec3 kHalf(790, 790, 512);
constexpr float kTurn = 2 * std::numbers::pi_v<float>;
constexpr Vec3 kUp(0, 0, 1);

float saturate(float x) {
    return std::clamp(x, 0.f, 1.f);
}

float randomUnit(u32& state) {
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) * (1.f / 16777216.f);
}

struct Hit {
    Vec3 position{}, normal{};
    bool water = false, trim = false;
};

struct Outlet {
    Vec3 position;
    Vec2 outward;
    float delay, interval;
    u32 seed;
};

// Keep small consecutive runs of a map batch together. Only nearby runs
// need a triangle index. The weather window includes a margin for motion
// between rebuilds and extends vertically all the way to the sky.
class Shelter {
    static constexpr int kSide = 24;
    static constexpr float kCell = 96;
    static constexpr float kRange = kSide * kCell * .5f;
    struct Chunk {
        const assets::MeshBatch* batch;
        std::size_t first, end;
        Vec2 low, high;
    };
    struct Cell {
        u32 first = 0, end = 0;
        float low = std::numeric_limits<float>::max();
        float high = std::numeric_limits<float>::lowest();
    };
    struct Triangle {
        Vec3 a, normal, u, v, low, high;
        bool water, trim;
    };
    std::vector<Chunk> m_chunks;
    std::vector<Triangle> m_faces;
    std::vector<Outlet> m_outlets;
    std::array<Cell, kSide * kSide> m_cells{};
    std::vector<u32> m_indices;
    Vec2 m_centre{};
    bool m_ready = false;

    static Vec3 point(const assets::MeshBatch& batch, std::size_t i) {
        const auto& p = batch.vertices[batch.indices[i]];
        return {p.x, p.y, p.z};
    }

    IVec2 cell(Vec3 p) const {
        return glm::clamp(IVec2((Vec2(p) - m_centre + Vec2(kRange)) / kCell), IVec2(0), IVec2(kSide - 1));
    }

    template <class Visit>
    void cover(const Triangle& face, Visit visit) {
        const auto low = cell(face.low), high = cell(face.high);
        for (int y = low.y; y <= high.y; ++y)
            for (int x = low.x; x <= high.x; ++x)
                visit(m_cells[y * kSide + x]);
    }

    // Only a broad pitched face can collect enough water. Test the
    // height of the third corner explicitly: the opposite sign is a
    // ridge. Orient the normal independently of the mesh winding.
    void eave(Vec3 a, Vec3 b, Vec3 c, Vec3 normal) {
        if (c.z < std::max(a.z, b.z) + 24 || std::abs(a.z - b.z) > 4)
            return;
        const float length = glm::distance(Vec2(a), Vec2(b));
        if (length < 96)
            return;
        const auto outward = glm::normalize(Vec2(normal.z < 0 ? -normal : normal));
        if (glm::dot(outward, Vec2(a - c)) < 64)
            return;
        if (a.x > b.x || (a.x == b.x && a.y > b.y))
            std::swap(a, b);
        // Stable positions along the lip, retained as the spatial index
        // moves. Choose a few irregular channels instead of a curtain.
        const auto key = [](float v) { return static_cast<u32>(static_cast<int>(v)); };
        u32 seed = key(a.x) * 73856093u ^ key(a.y) * 19349663u ^ key(a.z) * 83492791u;
        const int count = std::clamp(static_cast<int>(length / 115), 1, 4);
        for (int i = 0; i < count; ++i) {
            const float t = (i + .22f + .56f * randomUnit(seed)) / count;
            const auto p = glm::mix(a, b, t) + Vec3(outward * 7.f, -1.f);
            if (glm::distance(Vec2(p), m_centre) < 1020)
                m_outlets.push_back(
                    {p, outward, .30f + .54f * randomUnit(seed), .89f + .59f * randomUnit(seed), seed});
        }
    }

    void add(Vec3 a, Vec3 b, Vec3 c, bool water, bool trim, bool building) {
        const auto low = glm::min(a, glm::min(b, c)), high = glm::max(a, glm::max(b, c));
        if (low.x > m_centre.x + kRange || low.y > m_centre.y + kRange || high.x < m_centre.x - kRange ||
            high.y < m_centre.y - kRange)
            return;
        // Dual edge vectors map a point in the plane to its barycentric coordinates.
        const Vec3 ab = b - a, ac = c - a, n = glm::cross(ab, ac);
        const float area2 = glm::dot(n, n);
        if (area2 < .0001f)
            return;
        // Retain the added roofs and awnings. Leave thin mouldings and
        // tile courses to the underlying full-size building faces. The
        // altitude to the longest edge is twice the area over its length.
        if (trim && area2 < 64 * std::max({glm::dot(ab, ab), glm::dot(ac, ac), glm::dot(c - b, c - b)}))
            return;
        auto& f = m_faces.emplace_back(Triangle{a, n / std::sqrt(area2), glm::cross(ac, n) / area2,
                                                glm::cross(n, ab) / area2, low, high, water, trim});
        if (building && area2 >= 10000.f * 10000.f && std::abs(f.normal.z) > .40f &&
            std::abs(f.normal.z) < .98f) {
            eave(a, b, c, f.normal);
            eave(b, c, a, f.normal);
            eave(c, a, b, f.normal);
        }
        cover(f, [&](Cell& entry) {
            ++entry.end;
            entry.low = std::min(entry.low, low.z);
            entry.high = std::max(entry.high, high.z);
        });
    }

public:
    void load(const assets::WorldMesh& mesh, bool enhanced) {
        m_chunks.clear();
        m_ready = false;
        for (const auto& batch : mesh.batches) {
            if (!enhanced && (batch.texture == assets::kTrimTexture || batch.texture == "#waystation" ||
                              (batch.texture.starts_with("#room-") && !batch.sectors.empty() &&
                               batch.sectors.front().sector == 0)))
                continue;
            constexpr std::size_t step = 3 * 48;
            for (std::size_t i = 0; i + 2 < batch.indices.size(); i += step) {
                const auto end = std::min(i + step, batch.indices.size());
                Vec2 low(std::numeric_limits<float>::max()), high(-low);
                bool valid = true;
                for (auto j = i; j < end; ++j) {
                    if (batch.indices[j] >= batch.vertices.size()) {
                        valid = false;
                        break;
                    }
                    const auto p = Vec2(point(batch, j));
                    low = glm::min(low, p);
                    high = glm::max(high, p);
                }
                if (valid)
                    m_chunks.push_back({&batch, i, end, low, high});
            }
        }
    }

    void centre(Vec3 eye) {
        const auto shift = glm::abs(Vec2(eye) - m_centre);
        if (m_ready && std::max(shift.x, shift.y) < kRange - kHalf.x - 64)
            return;
        m_ready = true;
        m_centre = Vec2(eye);
        m_faces.clear();
        m_outlets.clear();
        m_cells.fill({});
        for (const auto& chunk : m_chunks) {
            if (chunk.low.x > eye.x + kRange || chunk.low.y > eye.y + kRange ||
                chunk.high.x < eye.x - kRange || chunk.high.y < eye.y - kRange)
                continue;
            const auto& batch = *chunk.batch;
            const bool trim = batch.texture == assets::kTrimTexture;
            const bool building =
                !batch.terrain && !batch.water && !batch.colorKey && batch.animation.empty() && !trim;
            for (auto i = chunk.first; i + 2 < chunk.end; i += 3)
                add(point(batch, i), point(batch, i + 1), point(batch, i + 2), batch.water, trim, building);
        }
        u32 used = 0;
        for (auto& bucket : m_cells) {
            const u32 count = bucket.end;
            bucket.first = bucket.end = used;
            used += count;
        }
        m_indices.resize(used);
        for (u32 i = 0; i < m_faces.size(); ++i)
            cover(m_faces[i], [&](Cell& entry) { m_indices[entry.end++] = i; });
        // Reject inside seams, stacked roofs and ledges over a closed
        // wall. Only pay for these probes when the window moves.
        std::size_t kept = 0;
        for (auto outlet : m_outlets) {
            auto& p = outlet.position;
            Hit lip;
            if (blocked(p - kUp * 28.f, p + 100000.f * kUp, &lip)) {
                // The iron lip in assets::roofline extends 20 units
                // beyond the eave. Release just beyond its outer edge.
                if (!lip.trim || std::abs(lip.position.z - p.z) > 16)
                    continue;
                p += Vec3(outlet.outward * 15.f, 0.f);
                p.z = lip.position.z;
                if (blocked(p - kUp * 28.f, p + 100000.f * kUp))
                    continue;
            }
            m_outlets[kept++] = outlet;
        }
        m_outlets.resize(kept);
        if (m_outlets.size() > kOutlets) {
            std::ranges::nth_element(m_outlets, m_outlets.begin() + kOutlets, {}, [eye](const Outlet& o) {
                return glm::dot(o.position - eye, o.position - eye);
            });
            m_outlets.resize(kOutlets);
        }
    }

    std::span<const Outlet> outlets() const { return m_outlets; }

    // Traverse only the cells crossed by the segment. Visibility and exposure
    // queries can return on the first intersection. Impacts need the nearest.
    bool blocked(Vec3 from, Vec3 to, Hit* hit = nullptr) const {
        const auto d = to - from;
        const auto low = glm::min(from, to), high = glm::max(from, to);
        auto at = cell(from);
        const auto last = cell(to);
        const IVec2 step(d.x >= 0 ? 1 : -1, d.y >= 0 ? 1 : -1);
        const Vec2 boundary = m_centre - Vec2(kRange) +
                              kCell * (Vec2(at) + Vec2(step.x > 0 ? 1.f : 0.f, step.y > 0 ? 1.f : 0.f));
        const Vec2 inv(1 / std::max(std::abs(d.x), .000001f), 1 / std::max(std::abs(d.y), .000001f));
        Vec2 edge = glm::abs(boundary - Vec2(from)) * inv;
        float nearest = 1;
        bool found = false;
        for (;;) {
            const Cell& entry = m_cells[at.y * kSide + at.x];
            if (low.z <= entry.high && high.z >= entry.low) {
                for (u32 i = entry.first; i < entry.end; ++i) {
                    const auto& f = m_faces[m_indices[i]];
                    if (f.low.z > high.z || f.high.z < low.z || f.low.x > high.x || f.high.x < low.x ||
                        f.low.y > high.y || f.high.y < low.y)
                        continue;
                    const float facing = glm::dot(f.normal, d);
                    if (std::abs(facing) < .000001f)
                        continue;
                    const float t = glm::dot(f.normal, f.a - from) / facing;
                    if (t < 0 || t > nearest)
                        continue;
                    const Vec3 p = from + t * d;
                    const float u = glm::dot(f.u, p - f.a), v = glm::dot(f.v, p - f.a);
                    if (u < -.00001f || v < -.00001f || u + v > 1.00001f)
                        continue;
                    if (!hit)
                        return true;
                    // A keyed strip of shore can cover a water triangle at
                    // exactly the same elevation. Prefer the solid surface.
                    if (found && t == nearest && f.water)
                        continue;
                    *hit = {p, facing < 0 ? f.normal : -f.normal, f.water, f.trim};
                    found = true;
                    nearest = t;
                }
            }
            if (at == last)
                return found;
            const int axis = at.x != last.x && (at.y == last.y || edge.x <= edge.y) ? 0 : 1;
            if (found && edge[axis] > nearest)
                return true;
            at[axis] += step[axis];
            edge[axis] += kCell * inv[axis];
        }
    }
};

struct Drop {
    Vec3 position, velocity;
    float size, phase, angle;
    u32 seed;
    bool hidden;
};

struct Impact {
    Hit hit;
    float age, life, angle, size;
};

struct Drip {
    Vec3 position, velocity;
    float age;
    u32 seed;
};

struct Field {
    Vec3 eye;
    Vec2 wind;
    float seconds;
    float dt;
    Frustum view;

    // The wave fronts are fixed in map coordinates. Nearby drops encounter
    // the same gust. Snow has more time to follow it and tumbles separately.
    Vec2 breeze(Vec3 p) const {
        const float gust = std::sin(.0031f * p.x + .0043f * p.y + 1.79f * seconds);
        const float eddy = std::sin(.0081f * p.y - .004f * p.z - .0053f * p.x - 2.31f * seconds);
        return wind * (1 + .19f * gust + .07f * eddy) + Vec2(.087f * eddy, .11f * gust);
    }

    Vec2 drift(const Drop& drop, bool snow) const {
        const Vec2 v = breeze(drop.position);
        if (!snow)
            return v * 174.f;
        return v * 112.f +
               Vec2(23 * std::sin(2.3f * seconds + drop.phase), 19 * std::cos(3.7f * seconds + drop.phase));
    }
};
} // namespace

struct Precipitation::State {
    const assets::WorldMesh* source = nullptr;
    const assets::MeshBatch* batches = nullptr;
    std::size_t batchCount = 0;
    bool enhanced = false;
    Shelter shelter;
    std::array<std::vector<Drop>, 2> clouds;
    std::vector<Impact> impacts;
    std::vector<Drip> drips;
    float reservoir = 0;
    double flow = 0;
    std::vector<Particle> visible;
    Vec3 lastEye{};
    double lastTime = 0;
    float rain = 0, snow = 0;
    bool started = false;

    void clear() {
        for (auto& cloud : clouds)
            cloud.clear();
        impacts.clear();
        drips.clear();
        reservoir = 0;
        flow = 0;
    }

    void spray(const Field& field, Hit hit, u32& seed, float dt, bool heavy = false) {
        const auto delta = hit.position - field.eye;
        const bool water = hit.water && hit.normal.z > .75f;
        if (impacts.size() >= kImpacts || glm::dot(delta, delta) > 590 * 590 ||
            (!heavy && randomUnit(seed) > (water ? .21f : .29f)))
            return;
        hit.water = water;
        impacts.push_back({hit, dt, water ? .54f : .18f, kTurn * randomUnit(seed),
                           (heavy ? 1.08f : .72f) + .51f * randomUnit(seed)});
    }

    void runoff(const Field& field) {
        // Accumulated water, measured in seconds of heavy rain. A gust
        // releases a bead sooner. After the shower a full roof drains
        // over about four seconds, faster when rain turns to snow.
        reservoir = std::max(rain, reservoir - field.dt * (.24f + snow));
        const double before = flow;
        flow += field.dt * reservoir * (.84f + .40f * glm::length(field.wind));
        if (flow > before) {
            for (const auto& o : shelter.outlets()) {
                if (flow <= o.delay || drips.size() >= kRunoff)
                    continue;
                const double cycle = std::floor((flow - o.delay) / o.interval);
                u32 seed = o.seed ^ (static_cast<u32>(cycle) * 2654435761u);
                const double release = o.delay + (cycle + .22 * randomUnit(seed)) * o.interval;
                if (release < before || release >= flow || glm::distance(field.eye, o.position) > 880)
                    continue;
                const Vec2 wind = field.breeze(o.position);
                const Vec2 launch = o.outward * (12 + randomUnit(seed) * 8) + wind * 18.f;
                const float wait = field.dt * static_cast<float>((release - before) / (flow - before));
                drips.push_back({o.position, Vec3(launch, -16.f), -wait, seed});
            }
        }
        if (reservoir == 0)
            flow = 0;
        for (auto& d : drips) {
            const float dt = field.dt + std::min(d.age, 0.f);
            d.age += field.dt;
            const auto start = d.position;
            const Vec3 velocity = d.velocity;
            d.velocity.z = std::max(-670.f, velocity.z - 930.f * dt);
            d.position += (velocity + d.velocity) * (.5f * dt);
            Hit hit;
            if (dt > 0 && shelter.blocked(start, d.position, &hit)) {
                const float elapsed = (hit.position.z - d.position.z) / -d.velocity.z;
                spray(field, hit, d.seed, elapsed, true);
                d.age = 2;
                continue;
            }
            const float distance = glm::distance(field.eye, d.position);
            const float alpha = .72f * saturate((880 - distance) / 178) * saturate((distance - 24) / 50) *
                                saturate((2 - d.age) * 3);
            if (alpha > .01f && visible.size() < kVisible && field.view.intersects(d.position, 12) &&
                !shelter.blocked(field.eye, d.position))
                visible.push_back({Kind::Rain, d.position, d.velocity, kUp, .72f, alpha, 0});
        }
        std::erase_if(drips, [](const Drip& d) { return d.age >= 2; });
    }

    void cloud(const Field& field, bool flakes, float strength) {
        auto& drops = clouds[flakes ? 1 : 0];
        const float amount = strength * (flakes ? kSnow : kRain);
        const int count = static_cast<int>(std::ceil(amount));
        const int previous = static_cast<int>(drops.size());
        drops.resize(count);
        const float response = 1 - std::exp(-field.dt * (flakes ? 4.f : 9.f));
        for (int i = 0; i < count; ++i) {
            auto& drop = drops[i];
            auto& p = drop.position;
            if (i >= previous) {
                drop.seed = (u32(i) + 1) * 2654435761u ^ (flakes ? 0x7f4a7c15u : 0x8ba1974du);
                const float x = 2 * randomUnit(drop.seed) - 1;
                const float y = 2 * randomUnit(drop.seed) - 1;
                const float z = 2 * randomUnit(drop.seed) - 1;
                p = field.eye + Vec3(x, y, z) * kHalf;
                drop.size = randomUnit(drop.seed);
                drop.phase = kTurn * randomUnit(drop.seed);
                drop.angle = drop.phase;
                const float speed = flakes ? 52 + 46 * drop.size : 715 + 207 * drop.size;
                drop.velocity = {field.drift(drop, flakes), -speed};
                drop.hidden = shelter.blocked(p, p + 100000.f * kUp);
            } else {
                drop.angle += field.dt * (.71f + drop.size);
                if (drop.angle >= kTurn)
                    drop.angle -= kTurn;
                if (!drop.hidden && field.dt > 0) {
                    const auto v = glm::mix(Vec2(drop.velocity), field.drift(drop, flakes), response);
                    drop.velocity = Vec3(v, drop.velocity.z);
                }
                const Vec3 start = p;
                p += drop.velocity * field.dt;
                const auto off = p - field.eye;
                bool wrap = false;
                for (int axis = 0; axis < 3; ++axis) {
                    if (std::abs(off[axis]) <= kHalf[axis])
                        continue;
                    p[axis] -= std::copysign(2 * kHalf[axis], off[axis]);
                    wrap = true;
                }
                if (wrap) {
                    if (off.z < -kHalf.z) {
                        p.x = field.eye.x + (2 * randomUnit(drop.seed) - 1) * kHalf.x;
                        p.y = field.eye.y + (2 * randomUnit(drop.seed) - 1) * kHalf.y;
                    }
                    drop.hidden = shelter.blocked(p, p + 100000.f * kUp);
                } else if (!drop.hidden && field.dt > 0) {
                    Hit hit;
                    if (shelter.blocked(start, p, &hit)) {
                        // Finish the remainder of the flight invisibly. A roof
                        // should not increase the number of drops above it.
                        drop.hidden = true;
                        if (!flakes) {
                            const float elapsed = (hit.position.z - p.z) / -drop.velocity.z;
                            spray(field, hit, drop.seed, elapsed);
                        }
                    }
                }
            }
            if (drop.hidden || visible.size() >= kVisible || !field.view.intersects(p, flakes ? 4.f : 16.f))
                continue;
            const auto offset = p - field.eye;
            const auto edge = glm::abs(offset) / kHalf;
            const float dist = glm::length(offset);
            const float fade =
                saturate((1 - std::max({edge.x, edge.y, edge.z})) * 5) * saturate((dist - 26) / 56);
            const float opacity =
                fade * saturate((amount - i) / 38) * (flakes ? .79f : .41f + .22f * drop.size);
            if (opacity <= .01f || shelter.blocked(field.eye, p))
                continue;
            const float radius = flakes ? .85f + 1.63f * drop.size : .23f + .21f * drop.size;
            visible.push_back(
                {flakes ? Kind::Snow : Kind::Rain, p, drop.velocity, kUp, radius, opacity, drop.angle});
        }
    }

    void drawImpacts(const Field& field) {
        for (const auto& i : impacts) {
            const float t = i.age / i.life;
            if (t >= 1)
                continue;
            const auto& h = i.hit;
            const Vec3 origin = h.position + h.normal * .45f;
            Particle out{.kind = h.water ? Kind::Ripple : Kind::Splash,
                         .position = origin,
                         .normal = h.normal,
                         .radius = (1.2f + 18 * t) * i.size,
                         .alpha = .61f * (1 - t),
                         .angle = i.angle};
            if (!h.water) {
                const float speed = 63 * i.size;
                const Vec3 spread(std::cos(i.angle) * 27, std::sin(i.angle) * 27, 0);
                const Vec3 launch = spread + h.normal * (speed - glm::dot(spread, h.normal));
                const float gravity = speed / i.life;
                out.position += i.age * (launch - kUp * (gravity * i.age));
                out.velocity = launch - kUp * (2 * gravity * i.age);
                out.radius = i.size * (1.4f - .71f * t);
            }
            if (field.view.intersects(out.position, out.radius) && !shelter.blocked(field.eye, out.position))
                visible.push_back(out);
        }
    }
};

Precipitation::Precipitation() = default;
Precipitation::~Precipitation() = default;
void Precipitation::reset() {
    m_state.reset();
}

std::span<const PrecipitationParticle> Precipitation::update(const assets::WorldMesh& mesh, bool enhanced,
                                                             const Camera& camera, float aspect,
                                                             double seconds, float rain, float snow,
                                                             Vec2 wind) {
    if (!(aspect > 0) || !std::isfinite(seconds) || !std::isfinite(rain) || !std::isfinite(snow) ||
        !std::isfinite(wind.x) || !std::isfinite(wind.y))
        return {};
    if (!m_state)
        m_state = std::make_unique<State>();
    auto& state = *m_state;
    const double elapsed = seconds - state.lastTime;
    const bool jump =
        !state.started || elapsed < 0 || elapsed > .35 || glm::distance(camera.position, state.lastEye) > 490;
    const float dt = jump ? 0.f : static_cast<float>(elapsed);
    state.lastTime = seconds;
    state.lastEye = camera.position;
    state.started = true;
    const auto ramp = [&](float amount, float target) {
        return jump ? target : amount + std::clamp(target - amount, -dt * 2.1f, dt * 2.1f);
    };
    state.snow = ramp(state.snow, saturate(snow));
    state.rain = ramp(state.rain, std::min(saturate(rain), 1 - saturate(snow)));
    if (jump)
        state.clear();
    state.visible.clear();
    if (state.rain == 0 && state.snow == 0 && state.impacts.empty() && state.reservoir == 0 &&
        state.drips.empty()) {
        state.clear();
        return {};
    }
    if (state.source != &mesh || state.batches != mesh.batches.data() ||
        state.batchCount != mesh.batches.size() || state.enhanced != enhanced) {
        state.clear();
        state.source = &mesh;
        state.batches = mesh.batches.data();
        state.batchCount = mesh.batches.size();
        state.enhanced = enhanced;
        state.shelter.load(mesh, enhanced);
        state.visible.reserve(kVisible + kImpacts);
        state.impacts.reserve(kImpacts);
        state.drips.reserve(kRunoff);
        state.clouds[0].reserve(kRain);
        state.clouds[1].reserve(kSnow);
    }
    state.shelter.centre(camera.position);
    // All gust frequencies are multiples of 0.01 radians per second.
    constexpr double period = 200 * std::numbers::pi;
    const auto field = Field{camera.position, wind / std::max(1.f, glm::length(wind)),
                             static_cast<float>(std::fmod(seconds, period)), dt, Frustum(camera, aspect)};
    for (auto& p : state.impacts)
        p.age += dt;
    std::erase_if(state.impacts, [](const auto& hit) { return hit.age >= hit.life; });
    state.runoff(field);
    state.cloud(field, false, state.rain);
    state.cloud(field, true, state.snow);
    state.drawImpacts(field);
    return state.visible;
}
} // namespace mm6r::render
