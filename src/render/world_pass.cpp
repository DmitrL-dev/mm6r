#include "world_pass.h"

#include "mm6r/assets/detail_map.h"
#include "mm6r/core/log.h"
#include "mm6r/shaders/finish.h"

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
    // One triangle covers the target. Both passes are texture to texture.
    const float v = sceneFromBottom() ? 0.0f : 1.0f;
    const std::array<float, 12> corners{-1, -1, 0, v, 3, -1, 2, v, -1, 3, 0, 2 - 3 * v};
    bgfx::TransientVertexBuffer triangle{};
    bgfx::allocTransientVertexBuffer(&triangle, 3, m_layout);
    std::memcpy(triangle.data, corners.data(), sizeof(corners));
    const auto pass = [&](bgfx::ViewId id, const char* name, IVec2 target, bgfx::FrameBufferHandle frame) {
        bgfx::setViewName(id, name);
        bgfx::setViewFrameBuffer(id, frame);
        bgfx::setViewRect(id, 0, 0, static_cast<u16>(target.x), static_cast<u16>(target.y));
        bgfx::setVertexBuffer(0, &triangle);
        bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
        bgfx::setTexture(0, m_colour, bgfx::getTexture(m_world));
    };
    bgfx::setViewFrameBuffer(kWorldView, m_world);
    pass(kBloomView, "highlights", quarter(size), m_highlights);
    render::submit(kBloomView, m_bloom);
    pass(kFinishView, "world finish", size, destination);
    const std::array<float, 4> lens{camera.nearPlane, camera.farPlane,
                                    0.5f * static_cast<float>(size.y) / std::tan(0.5f * camera.fieldOfView),
                                    outdoors ? 1.0f : 0.0f};
    bgfx::setUniform(m_view, lens.data());
    bgfx::setTexture(1, m_depth, bgfx::getTexture(m_world, 1));
    bgfx::setTexture(2, m_glow, bgfx::getTexture(m_highlights));
    render::submit(kFinishView, m_finish);
    return true;
}
} // namespace mm6r::render
