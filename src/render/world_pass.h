#pragma once

#include "mm6r/render/camera.h"
#include "mm6r/render/texture.h"

#include <bgfx/bgfx.h>

namespace mm6r::render {

// Optional scratch targets. The result goes back into the normal scene
// picture for glass, captures, the window copy and the next frame.
class WorldPass {
public:
    WorldPass();
    ~WorldPass();
    WorldPass(const WorldPass&) = delete;
    WorldPass& operator=(const WorldPass&) = delete;

    [[nodiscard]] bool begin(IVec2 size, bgfx::FrameBufferHandle destination, const Camera& camera,
                             bool outdoors);
    [[nodiscard]] bgfx::TextureHandle detail() const { return {m_detail.handle()}; }

private:
    bool prepare(IVec2 size);
    void release();

    Texture m_detail;
    bgfx::ProgramHandle m_bloom = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle m_finish = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_colour = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_depth = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_glow = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_view = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout m_layout;
    IVec2 m_size{0};
    bool m_reportedFailure = false;
    bgfx::FrameBufferHandle m_world = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle m_highlights = BGFX_INVALID_HANDLE;
};

} // namespace mm6r::render
