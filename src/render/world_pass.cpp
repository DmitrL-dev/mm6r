#include "world_pass.h"

#include "mm6r/assets/detail_map.h"
#include "mm6r/core/log.h"
#include "mm6r/render/indoor_scene.h"
#include "mm6r/shaders/finish.h"

#include <glm/common.hpp>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {
namespace {

constexpr u64 kTarget = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
constexpr u64 kDepth = kTarget | BGFX_SAMPLER_POINT;

template <typename Handle>
void drop(Handle& handle) {
    if (bgfx::isValid(handle)) {
        bgfx::destroy(handle);
        handle = BGFX_INVALID_HANDLE;
    }
}

IVec2 quarter(IVec2 size) {
    return {(size.x + 3) / 4, (size.y + 3) / 4};
}
} // namespace

WorldPass::WorldPass() {
    if (bgfx::getRendererType() == bgfx::RendererType::Noop ||
        bgfx::getCaps()->limits.maxTextureSamplers <= kDetailStage ||
        !bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA16F, kTarget) ||
        !bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D32F, kDepth)) {
        return;
    }
    auto bloom = loadProgram(shaders::kShader_vs_finish, shaders::kShader_fs_bloom);
    if (!bloom) {
        return;
    }
    m_bloom = bloom.value();
    auto finish = loadProgram(shaders::kShader_vs_finish, shaders::kShader_fs_finish);
    if (!finish) {
        return;
    }
    m_finish = finish.value();
    m_layout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .end();
    m_colour = bgfx::createUniform("s_worldColour", bgfx::UniformType::Sampler);
    m_depth = bgfx::createUniform("s_worldDepth", bgfx::UniformType::Sampler);
    m_glow = bgfx::createUniform("s_highlights", bgfx::UniformType::Sampler);
    m_view = bgfx::createUniform("u_lens", bgfx::UniformType::Vec4);
    m_airTint = bgfx::createUniform("u_airTint", bgfx::UniformType::Vec4);
    if (auto shafts = loadProgram(shaders::kShader_vs_finish, shaders::kShader_fs_shafts)) {
        m_shafts = shafts.value();
        m_shaftView = bgfx::createUniform("u_shaftView", bgfx::UniformType::Vec4, 4);
        m_shaftLight = bgfx::createUniform("u_shaftLight", bgfx::UniformType::Vec4);
        m_shaftSquares =
            bgfx::createUniform("u_shaftSquares", bgfx::UniformType::Mat4, static_cast<u16>(kShaftSquares));
        m_cloudPlane = bgfx::createUniform("u_skyPlane", bgfx::UniformType::Vec4);
        m_clouds = bgfx::createUniform("u_clouds", bgfx::UniformType::Vec4);
        m_shadows = {bgfx::createUniform("s_shadow0", bgfx::UniformType::Sampler),
                     bgfx::createUniform("s_shadow1", bgfx::UniformType::Sampler),
                     bgfx::createUniform("s_shadow2", bgfx::UniformType::Sampler)};
    } else {
        core::logger("render")->warn("Drawing without light shafts: {} ({})", shafts.error().message,
                                     shafts.error().context);
    }
    const auto detail = assets::detailMap();
    m_detail = Texture(std::span(&detail, 1), Texture::Filter::Linear, Texture::Wrap::Repeat);
}

WorldPass::~WorldPass() {
    release();
    drop(m_bloom);
    drop(m_finish);
    drop(m_colour);
    drop(m_depth);
    drop(m_glow);
    drop(m_view);
    drop(m_airTint);
    drop(m_shafts);
    drop(m_shaftView);
    drop(m_shaftLight);
    drop(m_shaftSquares);
    drop(m_cloudPlane);
    drop(m_clouds);
    for (auto& shadow : m_shadows) {
        drop(shadow);
    }
}

void WorldPass::release() {
    drop(m_highlights);
    drop(m_world);
}

bool WorldPass::prepare(IVec2 size) {
    if (!bgfx::isValid(m_finish) || !bgfx::isValid(m_bloom) || !m_detail.valid() || size.x <= 0 ||
        size.y <= 0) {
        return false;
    }
    if (m_size == size) {
        return bgfx::isValid(m_world);
    }
    release();
    m_size = size;
    const auto w = static_cast<u16>(size.x), h = static_cast<u16>(size.y);
    std::array<bgfx::TextureHandle, 2> textures{
        bgfx::createTexture2D(w, h, false, 1, bgfx::TextureFormat::RGBA16F, kTarget),
        bgfx::createTexture2D(w, h, false, 1, bgfx::TextureFormat::D32F, kDepth)};
    if (!bgfx::isValid(textures[0]) || !bgfx::isValid(textures[1])) {
        drop(textures[0]);
        drop(textures[1]);
        return false;
    }
    m_world = bgfx::createFrameBuffer(2, textures.data(), true);
    const auto small = quarter(size);
    m_highlights = bgfx::createFrameBuffer(static_cast<u16>(small.x), static_cast<u16>(small.y),
                                           bgfx::TextureFormat::RGBA16F, kTarget);
    if (!bgfx::isValid(m_world) || !bgfx::isValid(m_highlights)) {
        release();
        return false;
    }
    return true;
}

bool WorldPass::begin(IVec2 size, bgfx::FrameBufferHandle destination, const Camera& camera, bool outdoors) {
    const bool ready = prepare(size);
    if (!ready || bgfx::getAvailTransientVertexBuffer(3, m_layout) < 3) {
        if (!m_reportedFailure && bgfx::getRendererType() == bgfx::RendererType::Metal) {
            m_reportedFailure = true;
            core::logger("render")->warn("WorldPass unavailable at {}x{} ({}), using Classic for this frame",
                                         size.x, size.y, ready ? "transient vertices" : "preparation failed");
        }
        return false;
    }
    // One triangle covers the target. Every pass is texture to texture.
    const float v = sceneFromBottom() ? 0.0f : 1.0f;
    const std::array<float, 12> corners{-1, -1, 0, v, 3, -1, 2, v, -1, 3, 0, 2 - 3 * v};
    Frame frame{.size = size, .destination = destination, .camera = camera, .outdoors = outdoors};
    bgfx::allocTransientVertexBuffer(&frame.triangle, 3, m_layout);
    std::memcpy(frame.triangle.data, corners.data(), sizeof(corners));
    m_frame = frame;
    m_air.reset();
    bgfx::setViewFrameBuffer(kWorldView, m_world);
    return true;
}

void WorldPass::light(const IndoorLighting& lighting) {
    const auto& sun = lighting.daylight;
    const auto& shadows = lighting.shadows;
    if (!m_frame || !bgfx::isValid(m_shafts) || !shadows.on) {
        return;
    }
    const auto& camera = m_frame->camera;
    const float high = std::tan(0.5f * camera.fieldOfView);
    const float wide = high * static_cast<float>(m_frame->size.x) / static_cast<float>(m_frame->size.y);
    const Vec3 forward = camera.forward(), right = camera.right();
    // The rows of the depth picture run from the top but in OpenGL.
    const Vec3 up = glm::cross(right, forward) * (sceneFromBottom() ? high : -high);
    if (!m_frame->outdoors) {
        const auto& room = lighting.room.daylight;
        if (!lighting.hasRoomWindow() || room.half <= 0.0f) {
            return;
        }
        // Dust and the smoke of the hearth, thicker than any air outside.
        constexpr float kDust = 0.0011f;
        Air air;
        air.view = {Vec4(lighting.eye, kDust), Vec4(forward, 0.0f), Vec4(right * wide, room.half),
                    Vec4(up, lighting.room.window.bounds.x)};
        air.light = Vec4(room.towards, 0.0f);
        air.tint = Vec4(glm::sqrt(room.beam) * 0.42f, 1.0f);
        for (std::size_t i = 0; i < kShaftSquares; ++i) {
            air.squares[i] = shadows.lookup[i];
            air.depths[i] = shadows.textures[i];
        }
        m_air = air;
        return;
    }
    if (!sun.on) {
        return;
    }
    // Low sun lies along the morning and evening damp. Rain leaves more.
    const float low = 1.0f - glm::smoothstep(0.10f, 0.50f, sun.direction.z);
    const float mist = std::clamp(lighting.mist.a, 0.0f, 1.0f);
    const float density = 0.00016f * (1.0f + 0.80f * low + 1.4f * mist + 0.6f * lighting.clouds.z);
    const bool clouded = lighting.cloudPlane.x > 0.0f;

    Air air;
    air.view = {Vec4(lighting.eye, density), Vec4(forward, clouded ? 1.0f : 0.0f), Vec4(right * wide, 0.0f),
                Vec4(up, 0.0f)};
    air.light = Vec4(sun.direction, shadows.fade);
    air.tint = Vec4(sun.direct * (0.30f + 0.14f * low), 1.0f);
    air.cloudPlane = lighting.cloudPlane;
    air.clouds = lighting.clouds;
    for (std::size_t i = 0; i < kShaftSquares; ++i) {
        air.squares[i] = shadows.lookup[i];
        air.depths[i] = shadows.textures[i];
    }
    m_air = air;
}

// Into the alpha of the highlights, a quarter of the size each way. Nothing
// blends there, and the two draws write different channels.
void WorldPass::submitShafts(const Air& air, const std::array<float, 4>& lens) const {
    bgfx::setVertexBuffer(0, &m_frame->triangle);
    bgfx::setState(BGFX_STATE_WRITE_A);
    bgfx::setUniform(m_view, lens.data());
    bgfx::setUniform(m_shaftView, air.view.data(), static_cast<u16>(air.view.size()));
    bgfx::setUniform(m_shaftLight, &air.light.x);
    bgfx::setUniform(m_shaftSquares, air.squares.data(), static_cast<u16>(kShaftSquares));
    bgfx::setUniform(m_cloudPlane, &air.cloudPlane.x);
    bgfx::setUniform(m_clouds, &air.clouds.x);
    bgfx::setTexture(1, m_depth, bgfx::getTexture(m_world, 1));
    for (std::size_t i = 0; i < kShaftSquares; ++i) {
        bgfx::setTexture(static_cast<u8>(2 + i), m_shadows[i], bgfx::TextureHandle{air.depths[i]});
    }
    render::submit(kBloomView, m_shafts);
}

void WorldPass::finish() {
    if (!m_frame) {
        return;
    }
    const auto pass = [&](bgfx::ViewId id, const char* name, IVec2 target, bgfx::FrameBufferHandle frame,
                          u64 state) {
        bgfx::setViewName(id, name);
        bgfx::setViewFrameBuffer(id, frame);
        bgfx::setViewRect(id, 0, 0, static_cast<u16>(target.x), static_cast<u16>(target.y));
        bgfx::setVertexBuffer(0, &m_frame->triangle);
        bgfx::setState(state);
        bgfx::setTexture(0, m_colour, bgfx::getTexture(m_world));
    };
    const auto& camera = m_frame->camera;
    const std::array<float, 4> lens{camera.nearPlane, camera.farPlane,
                                    0.5f * static_cast<float>(m_frame->size.y) /
                                        std::tan(0.5f * camera.fieldOfView),
                                    m_frame->outdoors ? 1.0f : 0.0f};
    constexpr u64 kAll = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A;
    pass(kBloomView, "highlights", quarter(m_frame->size), m_highlights, m_air ? BGFX_STATE_WRITE_RGB : kAll);
    render::submit(kBloomView, m_bloom);
    if (m_air) {
        submitShafts(*m_air, lens);
    }
    pass(kFinishView, "world finish", m_frame->size, m_frame->destination, kAll);
    const Vec4 tint = m_air ? m_air->tint : Vec4(0);
    bgfx::setUniform(m_view, lens.data());
    bgfx::setUniform(m_airTint, &tint.x);
    bgfx::setTexture(1, m_depth, bgfx::getTexture(m_world, 1));
    bgfx::setTexture(2, m_glow, bgfx::getTexture(m_highlights));
    render::submit(kFinishView, m_finish);
    m_frame.reset();
    m_air.reset();
}
} // namespace mm6r::render
