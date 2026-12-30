#include "mm6r/game/settlement.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace mm6r::game {

std::optional<std::size_t> Settlement::find(Address resident) const {
    for (const auto& [door, home] : homes)
        if (home == resident)
            return door;
    return std::nullopt;
}

Settlement settle(std::string_view file, const data::OdmMap& map, const data::EvtScript& events,
                  const Collider& ground, const data::TileTable& tiles, const rules::Movement& movement,
                  std::span<const Story> stories) {
    Settlement town;
    town.doors = buildingDoors(map, events, ground, &tiles, &movement);
    const auto sameMap = [file](std::string_view name) {
        return std::ranges::equal(
            file, name, [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); });
    };
    std::set<u32> seeds;
    std::vector<std::size_t> vacant;
    for (std::size_t i = 0; i < town.doors.size(); ++i) {
        const auto& door = town.doors[i];
        if (door.safe && !door.event && !door.house && door.map.empty() && !door.sharedFace &&
            !door.ambiguous && seeds.insert(door.seed).second)
            vacant.push_back(i);
    }
    std::size_t next = 0;
    // Opening encounters have a recognisable mobile post office. Other
    // contacts occupy empty homes, followed by the local neighbours.
    for (const bool local : {false, true}) {
        for (std::size_t s = 0; s < stories.size(); ++s) {
            const auto& story = stories[s];
            if (story.local != local)
                continue;
            for (std::size_t r = 0; r < story.residents.size(); ++r) {
                if (!sameMap(story.residents[r].map))
                    continue;
                if (!local && (r == 0 || next == vacant.size())) {
                    auto station = waystation(map, ground, town.doors, &tiles, &movement);
                    if (station) {
                        town.homes.emplace(town.doors.size(), Address{s, r});
                        town.doors.push_back(std::move(*station));
                        continue;
                    }
                }
                if (next < vacant.size())
                    town.homes.emplace(vacant[next++], Address{s, r});
            }
        }
    }
    return town;
}
} // namespace mm6r::game
