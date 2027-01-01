#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/shadow_cascades.h"

#include <glm/mat4x4.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <span>

namespace mm6r::render {

// What the world shader needs of the shadows of a frame: for each square of
// shadowCascades, the way from the world to its depth texture (the texture's
// coordinates and depth), the size of its texel in map units and the
// texture; off, nothing is in shadow.
struct ShadowLook {
    bool on = false;
    std::array<glm::mat4, kShadowCascades> lookup{};
    std::array<float, kShadowCascades> texel{};
    std::array<u16, kShadowCascades> textures{};
    float texelShare = 0.0f; // a texel in texture coordinates
    float fade = 0.0f;       // how much of the direct light passes through a shadow at twilight
};

// The depth textures of the shadows and the views that draw them, one a
// square, before the world (05-rendering.md). Needs a live Renderer for its
// whole life; create fails where the GPU cannot compare depths in a shader.
class ShadowMap {
public:
    static constexpr int kResolution = 2048;

    // With `squares` depth textures of 16 MB each: all of them outdoors, one
    // for a furnished room, which the first square holds whole.
    static core::Result<std::unique_ptr<ShadowMap>> create(std::size_t squares = kShadowCascades);
    ~ShadowMap();

    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    // Between Renderer::beginFrame and the world: clears the squares and
    // sets the light's view of each, as many as were created. False when they
    // show the same already and nothing is to be drawn: seen from the same
    // places, with the same `content`, a number that changes with what casts
    // the shadows (0: who knows, draw it).
    bool begin(std::span<const ShadowCascade> cascades, u64 content = 0);
    // Draws the vertex and index buffers set (positions and texture
    // coordinates as assets::WorldVertex) into square `cascade`: their depth
    // where `texture` shows.
    void submit(std::size_t cascade, u16 texture, bool skinned = false) const;
    // Rigid geometry with every mip opaque. Keep the texture for the
    // regular shader if the depth-only variant could not be loaded.
    void submitOpaque(std::size_t cascade, u16 texture) const;
    // What grows, bent by the wind as the world shader bends it (foliage.sh):
    // `place` and `air` are its u_uvOffset and u_water. Only where bendsCover().
    void submitCover(std::size_t cascade, u16 texture, Vec4 place, Vec4 air) const;
    [[nodiscard]] bool bendsCover() const;
    // The squares of the last begin, for the world shader. The first stands
    // in for those not created.
    [[nodiscard]] ShadowLook look() const;
    // Whether the depth runs -1..1 (OpenGL), for shadowCascades.
    [[nodiscard]] static bool homogeneousDepth();

private:
    struct State;

    explicit ShadowMap(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
