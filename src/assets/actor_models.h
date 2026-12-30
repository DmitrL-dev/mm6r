#pragma once

#include "mm6r/assets/actor.h"

#include <string_view>

namespace mm6r::assets {
// The name in the optional art pack, its rest mesh and its motion always
// travel together. These slots have no relation to the game's monster IDs.
using BuildModel = void(Actor&, const core::Image&, u32);
using AnimateModel = BonePalette(const Rig&, data::MonsterPose, double, float);
struct CreatureModel {
    std::string_view key;
    Body body;
    BuildModel* build;
    AnimateModel* animate;
};

BuildModel buildSpider, buildBat, buildRat, buildCobra, buildDrake, buildHydra, buildSerpent, buildCockatrice;
BuildModel buildFeral, buildUndead, buildElemental, buildFiend, buildConstruct, buildAberration;
AnimateModel animateSpider, animateBat, animateRat, animateCobra, animateDrake, animateHydra, animateSerpent,
    animateCockatrice;
AnimateModel animateFeral, animateUndead, animateElemental, animateFiend, animateConstruct, animateAberration;

inline constexpr CreatureModel kCreatures[] = {
    {"spider", Body::Spider, buildSpider, animateSpider},
    {"bat", Body::Bat, buildBat, animateBat},
    {"rat", Body::Rat, buildRat, animateRat},
    {"cobra", Body::Cobra, buildCobra, animateCobra},
    {"drake", Body::Drake, buildDrake, animateDrake},
    {"hydra", Body::Hydra, buildHydra, animateHydra},
    {"serpent", Body::Serpent, buildSerpent, animateSerpent},
    {"cockatrice", Body::Cockatrice, buildCockatrice, animateCockatrice},
    {"undead", Body::Undead, buildUndead, animateUndead},
    {"feral", Body::Feral, buildFeral, animateFeral},
    {"elemental", Body::Elemental, buildElemental, animateElemental},
    {"fiend", Body::Fiend, buildFiend, animateFiend},
    {"construct", Body::Construct, buildConstruct, animateConstruct},
    {"aberration", Body::Aberration, buildAberration, animateAberration},
};

[[nodiscard]] inline const CreatureModel* creatureModel(Body body) {
    for (const auto& model : kCreatures) {
        if (model.body == body)
            return &model;
    }
    return nullptr;
}
} // namespace mm6r::assets
