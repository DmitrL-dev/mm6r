#include "mm6r/render/precipitation_pass.h"

#include "mm6r/assets/atmosphere.h"
#include "mm6r/render/camera.h"
#include "mm6r/shaders/precipitation.h"

#include <bgfx/bgfx.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {
namespace {
using Kind = PrecipitationKind;
struct Vertex {
    float x, y, z;
    float u, v, kind, form;
    float r, g, b, alpha;
};

struct Ordered {
    const PrecipitationParticle* particle;
    float depth;
};

struct Sky {
    Vec3 ambient, sun, moon, flash, bolt, key;
    float fog;

    explicit Sky(const assets::Atmosphere& air) {
        const float day = glm::smoothstep(-.19f, .25f, air.sun.z);
        const float noon = glm::smoothstep(.02f, .58f, air.sun.z);
        const float overcast = 1 - .78f * air.cover;
        const float solar = assets::solarEclipse(air.sun, air.moon);
        const float lunar = assets::lunarEclipse(air.sun, air.moon);
        const float moonlight = glm::smoothstep(-.06f, .36f, air.moon.z) * air.moonLit * (1 - .78f * lunar);
        ambient = glm::mix(Vec3(.095f, .144f, .23f), Vec3(.73f, .82f, .91f), day) * (1 - .20f * air.cover);
        ambient *= 1 - .64f * solar;
        ambient += Vec3(.12f, .16f, .22f) * (moonlight * overcast);
        sun = glm::mix(Vec3(1.f, .5f, .23f), Vec3(1, .94f, .86f), noon) *
              (1.16f * overcast * (1 - .96f * solar) * glm::smoothstep(-.06f, .08f, air.sun.z));
        moon = Vec3(.32f, .41f, .56f) * (overcast * moonlight);
        flash = Vec3(1.12f, 1.28f, 1.54f) * air.events.x;
        bolt = {.8f * std::cos(air.events.y), .8f * std::sin(air.events.y), .6f};
        key = sun.y * air.sun + moon.y * air.moon + flash.y * bolt;
        fog = .00027f + air.weather.w * .0024f;
    }

    // Broad scattering through the cloud and a narrower forward lobe
    // through translucent ice and water. Side light picks out a wet edge.
    static float scatter(Vec3 ray, Vec3 light) {
        const float cosine = glm::dot(ray, light);
        const float through = std::max(0.f, cosine);
        const float square = through * through;
        return .17f + .27f * (1 - cosine * cosine) + square * square * .99f;
    }

    Vec3 colour(const assets::Atmosphere& air, Vec3 ray) const {
        return ambient + sun * scatter(ray, air.sun) + moon * scatter(ray, air.moon) +
               flash * (.53f + .47f * scatter(ray, bolt));
    }
};
} // namespace

struct PrecipitationPass::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
    std::vector<Ordered> order;
};

PrecipitationPass::PrecipitationPass(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<PrecipitationPass>> PrecipitationPass::create() {
    auto program = loadProgram(shaders::kShader_vs_precipitation, shaders::kShader_fs_precipitation);
    if (!program)
        return program.error();
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
        .end();
    return std::unique_ptr<PrecipitationPass>(new PrecipitationPass(std::move(state)));
}

PrecipitationPass::~PrecipitationPass() {
    bgfx::destroy(m_state->program);
}

void PrecipitationPass::draw(const Camera& camera, std::span<const PrecipitationParticle> particles,
                             const assets::Atmosphere& air) {
    if (particles.empty())
        return;
    const auto forward = camera.forward(), right = camera.right(), up = glm::cross(right, forward);
    auto& order = m_state->order;
    order.clear();
    for (const auto& p : particles) {
        const float depth = glm::dot(p.position - camera.position, forward);
        if (depth > camera.nearPlane && p.radius > 0 && p.alpha > 0)
            order.push_back({&p, depth});
    }
    if (order.empty())
        return;
    std::ranges::sort(order, std::greater{}, &Ordered::depth);
    const auto& layout = m_state->layout;
    const auto wanted = static_cast<u32>(std::min<std::size_t>(order.size(), 16383));
    const auto count = std::min(bgfx::getAvailTransientVertexBuffer(4 * wanted, layout) / 4,
                                bgfx::getAvailTransientIndexBuffer(6 * wanted) / 6);
    bgfx::TransientVertexBuffer vertices{};
    bgfx::TransientIndexBuffer indices{};
    if (!count || !bgfx::allocTransientBuffers(&vertices, layout, 4 * count, &indices, 6 * count))
        return;
    auto* vertex = reinterpret_cast<Vertex*>(vertices.data);
    auto* index = reinterpret_cast<u16*>(indices.data);
    const auto height = bgfx::getStats()->height;
    const float pixelAngle = 2 * std::tan(camera.fieldOfView * .5f) / (height ? height : 720);
    const Sky sky(air);
    for (u32 i = 0; i < count; ++i) {
        const auto& entry = order[order.size() - count + i];
        const auto& p = *entry.particle;
        const auto delta = p.position - camera.position;
        const float distance = glm::length(delta);
        const Vec3 ray = delta / distance;
        const bool bead = p.kind == Kind::Bead;
        const Vec3 colour = p.kind < Kind::Bead       ? sky.colour(air, ray)
                            : p.kind == Kind::Feather ? Vec3(.99f, .97f, .92f)
                                                      : Vec3(.78f, .90f, 1.f);
        const float pixel = pixelAngle * entry.depth;
        float alpha = p.alpha * std::exp(-sky.fog * distance);
        Vec3 centre = p.position, side, along;
        float form = 1;
        if (p.kind == Kind::Rain || p.kind == Kind::Splash || bead) {
            // Expose the real path ending at the simulated position. Keep
            // the strip square to the local ray, even at the screen edge.
            const bool spray = p.kind == Kind::Splash;
            const float shutter = spray ? .013f : std::min(.016f, .000079f * distance);
            const Vec3 trail = p.velocity * (.5f * shutter);
            const Vec3 tangent = trail - ray * glm::dot(trail, ray);
            const float path = glm::length(tangent);
            const Vec3 axis = path > .0001f ? tangent / path : up;
            const float lens = bead ? 0.f : (1 - glm::smoothstep(50.f, 178.f, distance)) * .64f;
            const float radius = std::max(p.radius + lens, 1.37f * pixel);
            alpha *= p.radius / radius;
            side = glm::cross(ray, axis) * radius;
            if (glm::dot(side, sky.key) < 0)
                side = -side;
            along = trail + axis * radius;
            centre -= trail;
            form = std::clamp(radius / (path + radius), .085f, 1.f);
        } else if (p.kind == Kind::Snow) {
            // The crystal has two different projected axes as it turns.
            // Spread close, defocused light over a larger apparent area.
            const float focus = glm::smoothstep(57.f, 204.f, distance);
            const float radius = std::max(p.radius + (1 - focus) * 1.26f, pixel * 1.43f);
            const float c = std::cos(p.angle), s = std::sin(p.angle);
            const float thin = .72f + .28f * c * c;
            side = (right * c + up * s) * (thin * radius);
            along = (up * c - right * s) * radius;
            form = focus * glm::smoothstep(.66f, 2.6f, p.radius / pixel);
            alpha *= p.radius * p.radius / (radius * radius);
        } else if (p.kind == Kind::Ripple) {
            // A circle on the actual water plane. Perspective and the
            // world's depth test clip and foreshorten it at shorelines.
            const Vec3 tangent = sky.key - p.normal * glm::dot(p.normal, sky.key);
            const Vec3 axis = glm::dot(tangent, tangent) > .0001f
                                  ? glm::normalize(tangent)
                                  : glm::normalize(glm::cross(p.normal, right));
            const float extent = p.radius / .78f;
            side = glm::cross(axis, p.normal) * extent;
            along = axis * extent;
            form = std::clamp(.91f / extent, .068f, .26f);
        } else {
            // Feather in the open palm. The quill and tip rotate in the
            // image plane. Pass the pixel footprint in half-lengths.
            const float c = std::cos(p.angle), s = std::sin(p.angle);
            side = (right * c + up * s) * (.58f * p.radius);
            along = (up * c - right * s) * p.radius;
            form = pixel / p.radius;
        }
        const auto corner = [&](float x, float y) {
            const auto q = centre + side * x + along * y;
            return Vertex{q.x,  q.y,      q.z,      x,        y,    static_cast<float>(p.kind),
                          form, colour.x, colour.y, colour.z, alpha};
        };
        *vertex++ = corner(-1, -1);
        *vertex++ = corner(1, -1);
        *vertex++ = corner(1, 1);
        *vertex++ = corner(-1, 1);
        for (auto j : {0u, 1u, 2u, 0u, 2u, 3u})
            *index++ = static_cast<u16>(4 * i + j);
    }
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(&indices);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA |
                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
    render::submit(kWorldView, m_state->program);
}
} // namespace mm6r::render
