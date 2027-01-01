#pragma once

#include "mm6r/assets/actor.h"

#include <array>

namespace mm6r::assets {
// Raise both hands after speech and before attention. Keep the palms open
// while the player reads, using the elapsed time since the line began.
// On the next reply pass the previous line's duration as lowerAfter.
void offerPalms(BonePalette& pose, const Rig& rig, double seconds, double lowerAfter = -1);

// The left palm turns up after the choice. Continue the lift if the
// player answered while the speaker was still raising the hands.
void offerFists(BonePalette& pose, const Rig& rig, double seconds, bool revealLeft, double offeredFor = 1);

// One tuft of down released by the opening left hand. Sample in world
// space, with the age of the reveal line and signed draught along room X.
class FeatherFlight {
public:
    struct Sample {
        Vec3 position{};
        float radius = 0; // half the length in map units
        float alpha = 0;
        float angle = 0; // radians from vertical in the picture plane
        bool operator==(const Sample&) const = default;
    };
    [[nodiscard]] Sample sample(const BonePalette& worldPose, const Rig& rig, double seconds,
                                float draught = 0);

private:
    Vec3 m_origin{};
    float m_height = 0, m_draught = 0;
    double m_seconds = -1;
};

// One visit's dripping hand. Supply the final world-space palette and the
// age of the line. Rewinding the clock starts the gesture again.
class PalmDrops {
public:
    struct Bead {
        Vec3 position{0};
        float radius = 0; // world units, zero when hidden
        float speed = 0;  // downwards in world units per second
        bool operator==(const Bead&) const = default;
    };
    // During withdrawal only droplets already in flight can be visible.
    [[nodiscard]] std::array<Bead, 2> sample(const BonePalette& worldPose, const Rig& rig, double seconds,
                                             double lowerAfter = -1);

private:
    struct Finger {
        Vec3 previous{0};
        Bead release;
        float floor = 0;
    };
    std::array<Finger, 2> m_fingers{};
    double m_seconds = -1;
};
} // namespace mm6r::assets
