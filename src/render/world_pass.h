#pragma once

#include "mm6r/render/camera.h"
#include "mm6r/render/shadow_cascades.h"
#include "mm6r/render/texture.h"

#include <bgfx/bgfx.h>
#include <glm/mat4x4.hpp>

#include <array>
#include <optional>

namespace mm6r::render {

struct IndoorLighting;

// Optional scratch targets. The result goes back into the normal scene
// picture for glass, captures, the window copy and the next frame.
class WorldPass {
public:
    WorldPass();
    ~WorldPass();
    WorldPass(const WorldPass&) = delete;
    WorldPass& operator=(const WorldPass&) = delete;

    // Redirects the world into the scratch targets. Every begin needs a
    // finish() in the same frame, after the world has been submitted.
    [[nodiscard]] bool begin(IVec2 size, bgfx::FrameBufferHandle destination, const Camera& camera,
                             bool outdoors);
    // Between the two: the light standing in the open air, with the shafts
    // that trees, roofs and broken clouds cut into it, or that of a room's
    // windows in its dust (fs_shafts.sc).
    void light(const IndoorLighting& lighting);
    void finish();
    [[nodiscard]] bgfx::TextureHandle detail() const { return {m_detail.handle()}; }

private:
    // The squares of the shadow map the shafts are marched through. The
    // coarsest one has nothing to add within their reach.
    static constexpr std::size_t kShaftSquares = 3;
    static_assert(kShaftSquares < kShadowCascades);

    struct Frame {
        IVec2 size{0};
        bgfx::FrameBufferHandle destination = BGFX_INVALID_HANDLE;
        bgfx::TransientVertexBuffer triangle{};
        Camera camera;
        bool outdoors = false;
    };
    struct Air {
        std::array<Vec4, 4> view{}; // the eye, then forward, right and up scaled to the view's edges
        Vec4 light{0};
        Vec4 tint{0};
        Vec4 cloudPlane{0};
        Vec4 clouds{0};
        std::array<glm::mat4, kShaftSquares> squares{};
        std::array<u16, kShaftSquares> depths{};
    };

    bool prepare(IVec2 size);
    void release();
    void submitShafts(const Air& air, const std::array<float, 4>& lens) const;

    Texture m_detail;
    bgfx::ProgramHandle m_bloom = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle m_finish = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle m_shafts = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_colour = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_depth = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_glow = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_view = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_airTint = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_shaftView = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_shaftLight = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_shaftSquares = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_cloudPlane = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle m_clouds = BGFX_INVALID_HANDLE;
    std::array<bgfx::UniformHandle, kShaftSquares> m_shadows{
        {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE}};
    bgfx::VertexLayout m_layout;
    IVec2 m_size{0};
    bool m_reportedFailure = false;
    std::optional<Frame> m_frame;
    std::optional<Air> m_air;
    bgfx::FrameBufferHandle m_world = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle m_highlights = BGFX_INVALID_HANDLE;
};

} // namespace mm6r::render
