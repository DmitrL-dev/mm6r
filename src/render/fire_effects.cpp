#include "mm6r/render/fire_effects.h"

#include "mm6r/shaders/fire.h"
#include "mm6r/shaders/plasma.h"
#include "mm6r/shaders/smoke.h"

#include <bgfx/bgfx.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

namespace {

// The fire's shape in the pixels of its picture, by the shaft's width at its
// top: the rag a little wider than the shaft and as tall as it is wide, the
// flame's body a little wider than the rag (fitted to the original's torch).
constexpr float kRagRadius = 0.55f;
constexpr float kRagHeight = 1.0f;
constexpr float kFlameRadius = 0.77f;
// Where the flame leaves the top and how wide its body is soon above: on a
// rag round the whole of its top, as wide as the flame by its sides, and a
// little wider soon above; out of an open cup (the iron torch's ball, the
// user's account) as wide as its opening, narrowing from there.
constexpr float kRagMouth = 1.05f; // of the rag's radius
constexpr float kRagBody = 1.15f;
constexpr float kCupMouth = 0.45f; // of the cup's width
constexpr float kCupBody = 0.45f;
// How far the tongues sway out of the flame's radius and rise over its
// height, as the shader takes it.
constexpr float kReach = 4.0f;
// A free flame leans farther aside, its roots go deeper and its tongues fly
// higher (the shader's FREE_TALLEST).
constexpr float kFreeReach = 20.0f;
constexpr float kFreeDepth = 8.0f;
constexpr float kFreeTallest = 1.35f;

// How far a ball's boiling edge may stand out of its radius (the shader's
// BALL_REACH).
constexpr float kBallReach = 1.3f;
// Its own seconds kept small, for the precision of the noise: within a while
// after which every drift of the noise has gone whole rounds of its 289
// cells, so that nothing jumps.
constexpr double kRound = 2890.0;

struct Vertex {
    float x, y, z;
};

struct ParticleVertex {
    float x, y, z;
    float u = 0, v = 0;
    float age = 0, shape = 0, strength = 0, kind = 0;
};

struct Particle {
    Vec3 centre, side, along;
    float depth, age, shape, strength, kind;
};

// The same launch can be evaluated at any time, including in a reflection
// and after a pause. Avoid integrating a separate simulation per view.
void plume(std::vector<Particle>& particles, const Fire& fire, Vec3 seat, double seconds,
           const Camera& camera, Vec3 forward, Vec3 right, Vec3 up) {
    const bool pile = fire.pileDepth > 0;
    const float height = fire.flame * fire.pixel;
    const Vec3 to = seat - camera.position;
    const float depth = glm::dot(to, forward);
    if (depth < -3 * height) {
        return;
    }
    const float distance = glm::length(to);
    const float visible = 1.0f - glm::smoothstep(38.0f, 110.0f, distance / height);
    if (visible <= 0) {
        return;
    }
    const float width = (pile ? fire.pileWidth * 0.36f : fire.head * 0.33f) * fire.pixel;
    // Wax burns clean: no sparks, and a thread of smoke.
    const bool candle = !pile && !fire.free && !fire.rag && height < 16.0f;
    const int sparks = pile ? 18 : fire.free ? 10 : fire.rag ? 6 : candle ? 0 : 2;
    const int wisps = pile || fire.free ? 7 : candle ? 2 : 4;
    const double time = seconds * fire.pace + fire.seed;
    for (int i = 0; i < sparks + wisps; ++i) {
        const bool ember = i < sparks;
        const double clock = time * (ember ? 0.68 : 0.45) + i * 0.61803398875;
        const double birth = std::floor(clock);
        u32 state = std::bit_cast<u32>(fire.seed) ^ (static_cast<u32>(i + 1) * 2654435761u) ^
                    static_cast<u32>(std::fmod(birth, 65536.0) + 65536.0);
        const auto random = [&state] {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>(state >> 8) / 16777216.0f;
        };
        const float life = ember ? 0.54f + 0.45f * random() : 1.0f;
        const float age = static_cast<float>(clock - birth) / life;
        if (age >= 1.0f) {
            continue;
        }
        const float angle = 6.2831853f * random();
        const Vec3 outward(std::cos(angle), std::sin(angle), 0);
        const Vec3 tangent(-outward.y, outward.x, 0);
        const float t = age * life / (ember ? 0.68f : 0.45f);
        const Vec3 start =
            seat + outward * (width * std::sqrt(random())) + Vec3(0, 0, height * (ember ? 0.18f : 0.60f));
        // Linear drag has a closed form. Ejected coals slow down, then
        // fall, while the smoke accelerates into the buoyant updraft.
        const float drag = ember ? 1.9f : 1.4f;
        const float speed = ember ? 2.6f + 2.6f * random() : 0.38f;
        const Vec3 launch =
            (outward * (0.15f + random() * (ember ? 0.88f : 0.20f)) + Vec3(0, 0, speed)) * height;
        const Vec3 terminal = Vec3(0.12f, 0.04f, ember ? -0.49f : 1.18f) * height;
        const float dragFactor = std::exp(-drag * t);
        const float phase = t * 5.5f + angle;
        const Vec3 curl = tangent * (0.083f * height);
        const Vec3 centre = start + terminal * t + (launch - terminal) * ((1 - dragFactor) / drag) +
                            curl * (t * std::sin(phase));
        const float z = glm::dot(centre - camera.position, forward);
        if (z <= camera.nearPlane) {
            continue;
        }
        const float fade =
            visible * glm::smoothstep(0.0f, 0.13f, age) * (1 - glm::smoothstep(0.58f, 1.0f, age));
        if (ember) {
            const Vec3 velocity = terminal + (launch - terminal) * dragFactor +
                                  curl * (std::sin(phase) + t * 5.5f * std::cos(phase));
            // A short shutter interval. Looking along the path leaves a
            // round spark. Conserve its flux when smaller than a pixel.
            const Vec3 projected = velocity - forward * glm::dot(velocity, forward);
            const float travel = glm::length(projected) * 0.011f;
            const Vec3 along = travel > 1e-5f ? glm::normalize(projected) : up;
            const float radius = height * (0.016f + random() * 0.024f);
            const float w = std::max(radius, z * 0.0018f);
            const float energy = fade * (radius * radius) / (w * w) * (0.55f + 0.6f * random());
            particles.push_back({centre, glm::cross(forward, along) * w, along * (w + travel), z, age,
                                 travel / w, energy, 1});
        } else {
            const float radius = height * (0.16f + age * 0.48f) * (0.82f + 0.35f * random());
            const float density = pile ? 0.26f : fire.free ? 0.20f : fire.rag ? 0.14f : 0.075f;
            particles.push_back({centre, right * radius, up * radius, z, age, angle, fade * density, 2});
        }
    }
}

} // namespace

assets::FireLight flameLight(const Fire& fire, double seconds) {
    constexpr float kHeight = 0.3f; // of the flame's
    constexpr float kRise = 0.6f;   // of the flame's height a whole flicker's range
    constexpr float kSway = 0.06f;  // of the flame's height aside
    const float flicker = assets::fireFlicker(seconds, fire.seed);
    const float tall = fire.flame * fire.pixel;
    const float sway = kSway * tall;
    const Vec3 moved((assets::fireFlicker(seconds, fire.seed + 31.0f) - 0.935f) * 2.0f * sway,
                     (assets::fireFlicker(seconds, fire.seed + 57.0f) - 0.935f) * 2.0f * sway,
                     (flicker - 1.0f) * kRise * tall);
    return {.position = fire.base + Vec3(0.0f, 0.0f, kHeight * tall) + moved,
            .radius = fire.light * (0.9f + (0.1f * flicker)),
            .colour = assets::kFireColour * flicker,
            .sector = fire.sector};
}

struct FireEffects::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle base = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle shape = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle eye = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle mouth = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle form = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle ball = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ballAt = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ballEye = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ballBurst = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle smoke = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle puffAt = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle puffLook = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle puffEye = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle quad = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
    bgfx::VertexLayout particleLayout;
    std::vector<Particle> particles;

    void drawPlumes(bool reflection) {
        // Smoke absorbs the light of sparks behind it. Both use premultiplied
        // blending, with zero extinction for a luminous coal.
        std::ranges::sort(particles, std::greater{}, &Particle::depth);
        constexpr u32 kBatch = 2048;
        for (std::size_t start = 0; start < particles.size(); start += kBatch) {
            const auto count = static_cast<u32>(std::min<std::size_t>(kBatch, particles.size() - start));
            bgfx::TransientVertexBuffer vertices{};
            bgfx::TransientIndexBuffer indices{};
            if (!bgfx::allocTransientBuffers(&vertices, particleLayout, 4 * count, &indices, 6 * count)) {
                break;
            }
            auto* vertex = reinterpret_cast<ParticleVertex*>(vertices.data);
            auto* index = reinterpret_cast<u16*>(indices.data);
            for (u32 i = 0; i < count; ++i) {
                const auto& p = particles[start + i];
                const auto corner = [&](float x, float y) {
                    const Vec3 v = p.centre + p.side * x + p.along * y;
                    return ParticleVertex{v.x, v.y, v.z, x, y, p.age, p.shape, p.strength, p.kind};
                };
                *vertex++ = corner(-1, -1);
                *vertex++ = corner(1, -1);
                *vertex++ = corner(1, 1);
                *vertex++ = corner(-1, 1);
                for (auto j : {0u, 1u, 2u, 0u, 2u, 3u}) {
                    *index++ = static_cast<u16>(4 * i + j);
                }
            }
            bgfx::setVertexBuffer(0, &vertices);
            bgfx::setIndexBuffer(&indices);
            bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
            render::submit(reflection ? kReflectionView : kWorldView, smoke);
        }
    }
};

FireEffects::FireEffects(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<FireEffects>> FireEffects::create() {
    auto program = loadProgram(shaders::kShader_vs_fire, shaders::kShader_fs_fire);
    if (!program) {
        return program.error();
    }
    auto ball = loadProgram(shaders::kShader_vs_plasma, shaders::kShader_fs_plasma);
    if (!ball) {
        bgfx::destroy(program.value());
        return ball.error();
    }
    auto smoke = loadProgram(shaders::kShader_vs_smoke, shaders::kShader_fs_smoke);
    if (!smoke) {
        bgfx::destroy(program.value());
        bgfx::destroy(ball.value());
        return smoke.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->ball = ball.value();
    state->smoke = smoke.value();
    state->puffAt = bgfx::createUniform("u_puffAt", bgfx::UniformType::Vec4);
    state->puffLook = bgfx::createUniform("u_puffLook", bgfx::UniformType::Vec4);
    state->puffEye = bgfx::createUniform("u_puffEye", bgfx::UniformType::Vec4);
    state->ballAt = bgfx::createUniform("u_ballAt", bgfx::UniformType::Vec4);
    state->ballEye = bgfx::createUniform("u_ballEye", bgfx::UniformType::Vec4);
    state->ballBurst = bgfx::createUniform("u_ballBurst", bgfx::UniformType::Vec4);
    state->base = bgfx::createUniform("u_fireBase", bgfx::UniformType::Vec4);
    state->shape = bgfx::createUniform("u_fireShape", bgfx::UniformType::Vec4);
    state->eye = bgfx::createUniform("u_fireEye", bgfx::UniformType::Vec4);
    state->mouth = bgfx::createUniform("u_fireMouth", bgfx::UniformType::Vec4);
    state->form = bgfx::createUniform("u_fireForm", bgfx::UniformType::Vec4);
    static constexpr std::array<u16, 6> kQuad{0, 1, 2, 0, 2, 3};
    state->quad = bgfx::createIndexBuffer(bgfx::makeRef(kQuad.data(), sizeof(kQuad)));
    state->layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
    state->particleLayout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
        .end();
    return std::unique_ptr<FireEffects>(new FireEffects(std::move(state)));
}

FireEffects::~FireEffects() {
    bgfx::destroy(m_state->quad);
    bgfx::destroy(m_state->form);
    bgfx::destroy(m_state->mouth);
    bgfx::destroy(m_state->eye);
    bgfx::destroy(m_state->shape);
    bgfx::destroy(m_state->base);
    bgfx::destroy(m_state->program);
    bgfx::destroy(m_state->ballBurst);
    bgfx::destroy(m_state->ballEye);
    bgfx::destroy(m_state->ballAt);
    bgfx::destroy(m_state->ball);
    bgfx::destroy(m_state->puffEye);
    bgfx::destroy(m_state->puffLook);
    bgfx::destroy(m_state->puffAt);
    bgfx::destroy(m_state->smoke);
}

void FireEffects::drawSmoke(const Camera& camera, std::span<const SmokePuff> puffs, double seconds,
                            const std::vector<bool>& sectors, bool reflection) {
    const Vec3 forward = camera.forward();
    const Vec3 right = glm::normalize(camera.right());
    const Vec3 up = glm::normalize(glm::cross(right, forward));
    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    // The farthest first, the nearer laid over them.
    std::vector<const SmokePuff*> order;
    for (const auto& puff : puffs) {
        if (puff.radius <= 0.0f || (puff.sector != 0 && !sectors.empty() &&
                                    (puff.sector >= sectors.size() || !sectors[puff.sector]))) {
            continue;
        }
        order.push_back(&puff);
    }
    std::ranges::sort(order, std::greater{}, [&camera](const SmokePuff* puff) {
        return glm::length(puff->middle - camera.position);
    });
    const std::array<float, 4> eye{camera.position.x, camera.position.y, camera.position.z, 0.0f};
    for (const auto* puff : order) {
        if (glm::length(camera.position - puff->middle) <= puff->radius ||
            bgfx::getAvailTransientVertexBuffer(4, m_state->particleLayout) < 4) {
            continue;
        }
        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->particleLayout);
        auto* v = reinterpret_cast<ParticleVertex*>(vertices.data);
        const auto corner = [&](float x, float y) {
            const Vec3 p = puff->middle + (right * (x * puff->radius)) + (up * (y * puff->radius));
            return ParticleVertex{.x = p.x, .y = p.y, .z = p.z};
        };
        v[0] = corner(-1.0f, -1.0f);
        v[1] = corner(1.0f, -1.0f);
        v[2] = corner(1.0f, 1.0f);
        v[3] = corner(-1.0f, 1.0f);
        const auto own = static_cast<float>(std::fmod(seconds + static_cast<double>(puff->seed), kRound));
        const std::array<float, 4> at{puff->middle.x, puff->middle.y, puff->middle.z, puff->radius};
        const std::array<float, 4> look{puff->age, puff->seed, own, 0.0f};
        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setUniform(m_state->puffAt, at.data());
        bgfx::setUniform(m_state->puffLook, look.data());
        bgfx::setUniform(m_state->puffEye, eye.data());
        bgfx::setState(kState);
        render::submit(reflection ? kReflectionView : kWorldView, m_state->smoke);
    }
}

void FireEffects::drawBalls(const Camera& camera, std::span<const PlasmaBall> balls, double seconds,
                            const std::vector<bool>& sectors, bool reflection) {
    const Vec3 forward = camera.forward();
    const Vec3 right = glm::normalize(camera.right());
    const Vec3 up = glm::normalize(glm::cross(right, forward));
    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    for (const auto& ball : balls) {
        if (ball.sector != 0 && !sectors.empty() &&
            (ball.sector >= sectors.size() || !sectors[ball.sector])) {
            continue;
        }
        const float size = ball.radius * ball.swell;
        const float radius = size * kBallReach;
        const Vec3 toEye = camera.position - ball.middle;
        const float distance = glm::length(toEye);
        const bool inside = distance <= radius * 1.05f;
        // A ball flying is not drawn with the eye in it; a burst is, over the
        // whole view.
        if (ball.radius <= 0.0f || (inside && ball.burst < 0.0f) ||
            bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        // Turned to the eye before the ball, so that it covers the ball seen;
        // with the eye in it, just before the eye, wider than the view.
        const float ahead = camera.nearPlane * 2.0f;
        const Vec3 front =
            inside ? camera.position + (forward * ahead) : ball.middle + (toEye * (radius / distance));
        const float half = inside ? ahead * std::tan(camera.fieldOfView / 2.0f) * 4.0f : radius;
        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        const auto corner = [&](float x, float y) {
            const Vec3 p = front + (right * (x * half)) + (up * (y * half));
            return Vertex{.x = p.x, .y = p.y, .z = p.z};
        };
        v[0] = corner(-1.0f, -1.0f);
        v[1] = corner(1.0f, -1.0f);
        v[2] = corner(1.0f, 1.0f);
        v[3] = corner(-1.0f, 1.0f);
        const auto own = static_cast<float>(std::fmod(seconds + static_cast<double>(ball.seed), kRound));
        const std::array<float, 4> at{ball.middle.x, ball.middle.y, ball.middle.z, size};
        const std::array<float, 4> eye{camera.position.x, camera.position.y, camera.position.z, own};
        const std::array<float, 4> burst{ball.burst, 0.0f, 0.0f, 0.0f};
        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setUniform(m_state->ballAt, at.data());
        bgfx::setUniform(m_state->ballEye, eye.data());
        bgfx::setUniform(m_state->ballBurst, burst.data());
        bgfx::setState(kState);
        render::submit(reflection ? kReflectionView : kWorldView, m_state->ball);
    }
}

void FireEffects::draw(const Camera& camera, std::span<const Fire> fires, double seconds,
                       const std::vector<bool>& sectors, bool reflection) {
    m_state->particles.clear();
    const Vec3 forward = camera.forward();
    const Vec3 right = glm::normalize(camera.right());
    const Vec3 up = glm::normalize(glm::cross(right, forward));
    // The sprites' own right: level, square to the eye's direction.
    const Vec3 level{right.x, right.y, 0.0f};
    const Vec3 aside = glm::length(level) > 0.0f ? glm::normalize(level) : Vec3(1.0f, 0.0f, 0.0f);
    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    for (const auto& fire : fires) {
        if (fire.sector != 0 && !sectors.empty() &&
            (fire.sector >= sectors.size() || !sectors[fire.sector])) {
            continue;
        }
        if (fire.head <= 0.0f || fire.flame <= 0.0f || fire.pixel <= 0.0f) {
            continue;
        }
        const Vec3 seat = fire.base + (aside * (fire.across * fire.pixel));
        // Without a rag its height is 0: the shader then draws no rag and no
        // flame below the top.
        const float ragRadius = kRagRadius * fire.head;
        const float ragHeight = fire.rag ? kRagHeight * fire.head : 0.0f;
        const float leaving = fire.rag ? kRagMouth * ragRadius : kCupMouth * fire.head;
        const std::array<float, 4> mouth{fire.mouth > 0.0f ? fire.mouth / 2.0f : leaving,
                                         fire.rag ? kRagBody * ragRadius : kCupBody * fire.head,
                                         fire.pileDepth, fire.pileWidth / 2.0f};
        const float flameRadius = kFlameRadius * fire.head;
        // The sphere round the fire's cylinder, in map units.
        const float low =
            -std::max({ragHeight, fire.pileDepth, fire.roots}) - (fire.free ? kFreeDepth : 1.0f);
        const float high = (fire.flame * (fire.free ? kFreeTallest : 1.0f)) + kReach;
        const float across =
            std::max({flameRadius, fire.pileWidth / 2.0f, mouth[0]}) + (fire.free ? kFreeReach : kReach);
        const float half = (high - low) / 2.0f;
        const Vec3 middle = seat + (Vec3(0.0f, 0.0f, 1.0f) * ((low + half) * fire.pixel));
        const float radius = std::sqrt((across * across) + (half * half)) * fire.pixel;
        const Vec3 toEye = camera.position - middle;
        const float distance = glm::length(toEye);
        // Turned to the eye before the sphere, so that what stands behind
        // (the shaft) does not hide it and its side covers the sphere seen.
        if (distance <= radius * 1.05f || bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        const Vec3 front = middle + (toEye * (radius / distance));
        plume(m_state->particles, fire, seat, seconds, camera, forward, right, up);
        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        const auto corner = [&](float x, float y) {
            const Vec3 p = front + (right * (x * radius)) + (up * (y * radius));
            return Vertex{.x = p.x, .y = p.y, .z = p.z};
        };
        v[0] = corner(-1.0f, -1.0f);
        v[1] = corner(1.0f, -1.0f);
        v[2] = corner(1.0f, 1.0f);
        v[3] = corner(-1.0f, 1.0f);
        const std::array<float, 4> base{seat.x, seat.y, seat.z, fire.pixel};
        const std::array<float, 4> shape{ragRadius, ragHeight, fire.flame, flameRadius};
        // Its own seconds kept small, for the precision of the noise: within
        // a while after which every drift of the shader's noise has gone
        // whole rounds of its 289 cells (0.3, 1.6 and 2.4 a second), so that
        // nothing jumps. A fire of its own pace runs its time faster or slower.
        const auto own = static_cast<float>(
            std::fmod((seconds * static_cast<double>(fire.pace)) + static_cast<double>(fire.seed), kRound));
        const std::array<float, 4> eye{camera.position.x, camera.position.y, camera.position.z, own};
        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setUniform(m_state->base, base.data());
        bgfx::setUniform(m_state->shape, shape.data());
        bgfx::setUniform(m_state->eye, eye.data());
        bgfx::setUniform(m_state->mouth, mouth.data());
        const std::array<float, 4> form{fire.free ? 1.0f : 0.0f, fire.roots, 0.0f, 0.0f};
        bgfx::setUniform(m_state->form, form.data());
        bgfx::setState(kState);
        render::submit(reflection ? kReflectionView : kWorldView, m_state->program);
    }
    m_state->drawPlumes(reflection);
}

} // namespace mm6r::render
