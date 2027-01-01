#include "mm6r/render/shadow_map.h"

#include "mm6r/core/log.h"
#include "mm6r/shaders/cover.h"
#include "mm6r/shaders/shadow.h"
#include "mm6r/shaders/shadow_opaque.h"
#include "mm6r/shaders/skin.h"

#include <bgfx/bgfx.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

namespace {

// The finest depth format the GPU can draw into and sample.
bgfx::TextureFormat::Enum depthFormat() {
    const auto* caps = bgfx::getCaps();
    constexpr u16 kNeeds = BGFX_CAPS_FORMAT_TEXTURE_2D | BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER;
    for (const auto format :
         {bgfx::TextureFormat::D32F, bgfx::TextureFormat::D24, bgfx::TextureFormat::D16}) {
        if ((caps->formats[format] & kNeeds) == kNeeds) {
            return format;
        }
    }
    return bgfx::TextureFormat::Count;
}

} // namespace

struct ShadowMap::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle opaque = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle skin = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle cover = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle place = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle air = BGFX_INVALID_HANDLE;
    std::array<bgfx::TextureHandle, kShadowCascades> textures{};
    std::array<bgfx::FrameBufferHandle, kShadowCascades> frames{};
    std::size_t squares = 0; // of those, how many were made
    ShadowLook look;
    u64 content = 0; // of the last begin
    std::vector<glm::mat4> seen;
};

ShadowMap::ShadowMap(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<ShadowMap>> ShadowMap::create(std::size_t squares) {
    if ((bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_COMPARE_LEQUAL) == 0) {
        return core::makeError("the GPU cannot compare depths in a shader", "shadows");
    }
    const auto format = depthFormat();
    if (format == bgfx::TextureFormat::Count) {
        return core::makeError("no depth format to draw into and sample", "shadows");
    }
    auto program = loadProgram(shaders::kShader_vs_shadow, shaders::kShader_fs_shadow);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    auto skin = loadProgram(shaders::kShader_vs_skin_depth, shaders::kShader_fs_shadow);
    if (skin) {
        state->skin = skin.value();
    } else {
        core::logger("render")->warn("Skipping skinned directional shadows: {} ({})", skin.error().message,
                                     skin.error().context);
    }
    state->program = program.value();
    auto opaque = loadProgram(shaders::kShader_vs_shadow, shaders::kShader_fs_shadow_opaque);
    if (opaque) {
        state->opaque = opaque.value();
    } else {
        core::logger("render")->warn("Using alpha test for opaque shadows: {} ({})", opaque.error().message,
                                     opaque.error().context);
    }
    auto cover = loadProgram(shaders::kShader_vs_cover_depth, shaders::kShader_fs_shadow);
    if (cover) {
        state->cover = cover.value();
    } else {
        core::logger("render")->warn("Keeping the shadows of plants still: {} ({})", cover.error().message,
                                     cover.error().context);
    }
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->place = bgfx::createUniform("u_uvOffset", bgfx::UniformType::Vec4);
    state->air = bgfx::createUniform("u_water", bgfx::UniformType::Vec4);
    constexpr u64 kFlags = BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL | BGFX_SAMPLER_U_CLAMP |
                           BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP;
    state->squares = std::clamp<std::size_t>(squares, 1, kShadowCascades);
    for (std::size_t i = 0; i < state->squares; ++i) {
        state->textures[i] = bgfx::createTexture2D(kResolution, kResolution, false, 1, format, kFlags);
        state->frames[i] = bgfx::createFrameBuffer(1, &state->textures[i], false);
    }
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        state->look.textures[i] = state->textures[i < state->squares ? i : 0].idx;
    }
    state->look.texelShare = 1.0f / static_cast<float>(kResolution);
    return std::unique_ptr<ShadowMap>(new ShadowMap(std::move(state)));
}

ShadowMap::~ShadowMap() {
    for (std::size_t i = 0; i < m_state->squares; ++i) {
        bgfx::destroy(m_state->frames[i]);
        bgfx::destroy(m_state->textures[i]);
    }
    bgfx::destroy(m_state->air);
    bgfx::destroy(m_state->place);
    bgfx::destroy(m_state->sampler);
    if (bgfx::isValid(m_state->cover))
        bgfx::destroy(m_state->cover);
    if (bgfx::isValid(m_state->skin))
        bgfx::destroy(m_state->skin);
    if (bgfx::isValid(m_state->opaque))
        bgfx::destroy(m_state->opaque);
    bgfx::destroy(m_state->program);
}

bool ShadowMap::homogeneousDepth() {
    return bgfx::getCaps()->homogeneousDepth;
}

bool ShadowMap::begin(std::span<const ShadowCascade> cascades, u64 content) {
    const std::size_t count = std::min(cascades.size(), m_state->squares);
    std::vector<glm::mat4> seen;
    for (const auto& cascade : cascades.first(count)) {
        seen.push_back(cascade.projection * cascade.view);
    }
    if (content != 0 && content == m_state->content && seen == m_state->seen) {
        return false;
    }
    m_state->content = content;
    m_state->seen = std::move(seen);

    const auto* caps = bgfx::getCaps();
    // From the light's clip space to the texture: x and y from -1..1 to
    // 0..1 (rows from the top but in OpenGL), the depth to 0..1.
    const float ySign = caps->originBottomLeft ? 0.5f : -0.5f;
    const float zScale = caps->homogeneousDepth ? 0.5f : 1.0f;
    const float zOffset = caps->homogeneousDepth ? 0.5f : 0.0f;
    const glm::mat4 toTexture(0.5f, 0.0f, 0.0f, 0.0f,   //
                              0.0f, ySign, 0.0f, 0.0f,  //
                              0.0f, 0.0f, zScale, 0.0f, //
                              0.5f, 0.5f, zOffset, 1.0f);
    for (std::size_t i = 0; i < count; ++i) {
        const auto view = static_cast<bgfx::ViewId>(kFirstShadowView + i);
        bgfx::setViewName(view, "shadow");
        bgfx::setViewFrameBuffer(view, m_state->frames[i]);
        bgfx::setViewRect(view, 0, 0, kResolution, kResolution);
        bgfx::setViewClear(view, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
        bgfx::setViewTransform(view, glm::value_ptr(cascades[i].view),
                               glm::value_ptr(cascades[i].projection));
        bgfx::touch(view);
        m_state->look.lookup[i] = toTexture * cascades[i].projection * cascades[i].view;
        m_state->look.texel[i] = cascades[i].texel;
    }
    for (std::size_t i = count; i < kShadowCascades; ++i) {
        m_state->look.lookup[i] = m_state->look.lookup[0];
        m_state->look.texel[i] = m_state->look.texel[0];
    }
    m_state->look.on = count > 0;
    return true;
}

void ShadowMap::submit(std::size_t cascade, u16 texture, bool skinned) const {
    if (skinned && !bgfx::isValid(m_state->skin)) {
        // The caller has bound a bone palette, not a rigid model transform.
        bgfx::discard();
        return;
    }
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{texture});
    bgfx::setState(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    render::submit(static_cast<bgfx::ViewId>(kFirstShadowView + cascade),
                   skinned ? m_state->skin : m_state->program);
}

void ShadowMap::submitOpaque(std::size_t cascade, u16 texture) const {
    if (!bgfx::isValid(m_state->opaque)) {
        submit(cascade, texture);
        return;
    }
    bgfx::setState(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    render::submit(static_cast<bgfx::ViewId>(kFirstShadowView + cascade), m_state->opaque);
}

void ShadowMap::submitCover(std::size_t cascade, u16 texture, Vec4 place, Vec4 air) const {
    if (!bendsCover()) {
        bgfx::discard();
        return;
    }
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{texture});
    bgfx::setUniform(m_state->place, &place.x);
    bgfx::setUniform(m_state->air, &air.x);
    bgfx::setState(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    render::submit(static_cast<bgfx::ViewId>(kFirstShadowView + cascade), m_state->cover);
}

bool ShadowMap::bendsCover() const {
    return bgfx::isValid(m_state->cover);
}

ShadowLook ShadowMap::look() const {
    return m_state->look;
}

} // namespace mm6r::render
