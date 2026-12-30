#pragma once

#include "mm6r/game/building.h"
#include "mm6r/game/story.h"

#include <map>
#include <span>

namespace mm6r::game {

struct Address {
    std::size_t story = 0, resident = 0;
    bool operator==(const Address&) const = default;
};

struct Settlement {
    std::vector<BuildingDoor> doors;
    std::map<std::size_t, Address> homes;
    [[nodiscard]] std::optional<std::size_t> find(Address resident) const;
};

// Use a static collider without live monsters or portable structures.
// Encounters, the camera and the order in which quests start must not move an address.
[[nodiscard]] Settlement settle(std::string_view file, const data::OdmMap& map, const data::EvtScript& events,
                                const Collider& ground, const data::TileTable& tiles,
                                const rules::Movement& movement, std::span<const Story> stories);

} // namespace mm6r::game
