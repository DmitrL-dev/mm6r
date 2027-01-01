#pragma once

#include "mm6r/core/result.h"
#include "mm6r/render/precipitation.h"

#include <memory>
#include <span>

namespace mm6r::assets {
struct Atmosphere;
}

namespace mm6r::render {

// Draw once after the world, before the scene is resolved. The renderer
// must outlive the pass. Uses the world view and its depth buffer.
class PrecipitationPass {
public:
    static core::Result<std::unique_ptr<PrecipitationPass>> create();
    ~PrecipitationPass();
    PrecipitationPass(const PrecipitationPass&) = delete;
    PrecipitationPass& operator=(const PrecipitationPass&) = delete;

    void draw(const Camera& camera, std::span<const PrecipitationParticle> particles,
              const assets::Atmosphere& air);

private:
    struct State;
    explicit PrecipitationPass(std::unique_ptr<State> state);
    std::unique_ptr<State> m_state;
};
} // namespace mm6r::render
