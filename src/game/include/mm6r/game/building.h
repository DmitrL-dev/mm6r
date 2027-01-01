#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/evt.h"
#include "mm6r/data/map_files.h"
#include "mm6r/data/tile_table.h"
#include "mm6r/rules/movement.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::game {

class Collider;

// A physical entrance, keyed by the face of the outdoor map that carries
// it. Several faces can run the same event, including distinct entrances.
struct BuildingDoor {
    std::size_t model = 0;
    std::size_t face = 0;
    u16 event = 0;    // run the original event first when nonzero
    u32 house = 0;    // a hint only; the event decides which house opens
    std::string map;  // destinations stay entirely with the original script
    Vec3 centre{0};   // centre of the leaf on its supporting plane
    Vec3 outward{0};  // unit normal pointing out of the building
    Vec3 approach{0}; // feet outdoors on returning, facing outward
    float width = 0;
    float height = 0;
    Vec2 size{640, 736}; // interior width and length
    u32 seed = 0;
    bool added = false;                    // needs a visible door on the outside wall
    bool safe = false;                     // a walkable approach and clear view were found
    bool ambiguous = false;                // more than one destination in the event
    bool tower = false;                    // tall shaft or faceted walls at the entrance
    std::optional<std::size_t> sharedFace; // main entrance of a secondary door, on the same model
    std::vector<Vec3> polygon;             // preserves the actual clickable outline
};

// Generate from the static outdoor geometry. Provide the tile table to
// reject water and movement rules for profiles with a different body.
[[nodiscard]] std::vector<BuildingDoor> buildingDoors(const data::OdmMap& map, const data::EvtScript& events,
                                                      const Collider& collider,
                                                      const data::TileTable* tiles = nullptr,
                                                      const rules::Movement* movement = nullptr);

[[nodiscard]] std::optional<std::size_t> pickBuildingDoor(std::span<const BuildingDoor> doors,
                                                          const Collider& collider, Vec3 eye, Vec3 direction,
                                                          float reach);

// Site a mobile post office near the busiest settlement, on the original
// static map. Pass earlier stations among the doors to reserve their plots.
// The body extends 516 inward from the door, 164 each side. The threshold
// stands 42 above ground. The model id is SIZE_MAX, the face its ordinal.
[[nodiscard]] std::optional<BuildingDoor> waystation(const data::OdmMap& map, const Collider& collider,
                                                     std::span<const BuildingDoor> doors,
                                                     const data::TileTable* tiles = nullptr,
                                                     const rules::Movement* movement = nullptr);

enum class RoomStyle { Timber, Vault, Tower, Wagon, Court };

// Use the active house or resident's type. An empty type falls back to the
// geometry of the enclosing building. Wagons always use a 384 by 544 room.
[[nodiscard]] RoomStyle roomStyle(const BuildingDoor& door, std::string_view type);

struct BuildingRoom {
    data::IndoorMapFiles map;
    Vec3 spawn{0, 144, 1};
    float yaw = 0;
    u16 exitFace = 0;
    u16 serviceFace = 0; // zero if there is no service
};

// Local floor at z=0, x from -width/2 to width/2, y from 0 to length.
// The exit faces +Y and the service point faces back towards the exit.
[[nodiscard]] BuildingRoom buildingRoom(const BuildingDoor& door, bool host = false,
                                        RoomStyle style = RoomStyle::Timber);
[[nodiscard]] std::optional<u16> pickBuildingRoom(const BuildingRoom& room, Vec3 eye, Vec3 direction,
                                                  float reach);

} // namespace mm6r::game
