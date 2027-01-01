#pragma once

#include "actor_sculpt.h"

namespace mm6r::assets::undead {
using namespace sculpt;

// The unused tail tip is the temporomandibular joint.
constexpr Joint jaw = Tip;
enum Surface {
    Skull,
    Bone,
    Enamel,
    Hollow,
    Iron,
    Gilt,
    Rust,
    Strap,
    Robe,
    Mantle,
    Braid,
    Oak,
    Jewel,
    Spark,
    Mist,
    Lining
};

struct Mesh : Sculpt {
    u32 rank;
    bool skeleton, ghost;

    explicit Mesh(Actor& model)
        : Sculpt{model, {}}, rank(model.rig.variant % 3), skeleton(model.rig.variant < 3),
          ghost(model.rig.variant >= 6) {
        constexpr std::array<float, 16> roughness{0.77f, 0.74f, 0.59f, 0.97f, 0.41f, 0.36f, 0.67f, 0.69f,
                                                  0.89f, 0.83f, 0.52f, 0.74f, 0.28f, 0.38f, 0.88f, 0.94f};
        for (unsigned i = 0; i < finish.size(); ++i) {
            const float metal = i == Gilt || i == Iron ? 0.81f : i == Rust || i == Braid ? 0.36f : 0;
            finish[i] = {roughness[i], ghost ? 0.0f : metal};
        }
    }
};
} // namespace mm6r::assets::undead
