#pragma once

#include "mm6r/assets/actor_speech.h"

#include <glm/ext/quaternion_float.hpp>

#include <optional>

namespace mm6r::assets {

// One speaker throughout a visit. Always start from a fresh local pose after
// speech. A new revision redirects the last visible look, even when
// several dialogue choices passed between two rendered frames.
class AttentionTrack {
public:
    [[nodiscard]] bool active() const { return m_last.has_value(); }
    // Check the release clock even when the speaker is outside every view.
    void expire(Attention mode, double seconds);
    void apply(BonePalette& pose, const Rig& rig, float yaw, Vec3 localTarget, Attention mode, double seconds,
               u32 revision);

private:
    struct Look {
        glm::quat spine, head; // world orientations
        Vec2 eyes;             // relative to the eyelid hinge, in units of height
    };
    std::optional<Look> m_last, m_anchor;
    u32 m_revision = 0;
};
} // namespace mm6r::assets
