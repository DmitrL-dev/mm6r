#pragma once

#include "mm6r/assets/actor.h"

namespace mm6r::assets {
struct Atmosphere;

// Apply a conversation to a fresh local pose, before world placement.
// Seconds start at the beginning of a line. Strength blends in [0, 1].
void talk(BonePalette& pose, const Rig& rig, double seconds, float strength);

// A standing host between gestures. Use the continuous room clock, after
// speech and before steering the head towards the listener.
void settle(BonePalette& pose, const Rig& rig, data::MonsterPose action, double seconds, float strength);

// Apply to a non-speaking outdoor resident, after animate and before
// world placement. Yaw is the resident's world heading in radians.
void braceForWeather(BonePalette& pose, const Rig& rig, data::MonsterPose action, double seconds, float yaw,
                     const Atmosphere& air);

enum class Attention { None, Player, Clue, Away, Ear, Lips };

// Track a point in actor space on a fresh pose, after optional speech.
// Seconds measure time since the focus changed. Supply eye height for
// both Player and Lips. The listening and averted poses steer the head.
void attend(BonePalette& pose, const Rig& rig, Vec3 localTarget, Attention mode, double seconds,
            float strength);
} // namespace mm6r::assets
