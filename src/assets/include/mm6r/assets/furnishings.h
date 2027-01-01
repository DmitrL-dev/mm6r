#pragma once

#include "mm6r/assets/surface.h"
#include "mm6r/core/image.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::assets {

inline constexpr std::string_view kFurnishingsTexture = "#furnishings";

// Small keepsakes secured to the jamb. Their geometry has no collision or pick surface.
struct StreetMark {
    DoorPanel door;
    std::string specimen{};
};

void addStreetMarks(WorldMesh& mesh, std::span<const StreetMark> marks);

enum class InteriorStyle { Timber, Vault, Tower, Wagon, Court };

struct FurnishingRoom {
    Vec2 size{0.0f}; // width, depth. The entrance is at (0, 0) looking along +Y.
    u32 seed = 0;
    std::string type{};  // data::House::type, or empty for an unmarked house
    std::string prop{};  // clue.prop in the active story
    std::string state{}; // warm, frost, dark, safe or lost
    bool host = false;   // shelves in the recess beyond the service counter
    InteriorStyle style = InteriorStyle::Timber;
    std::string specimen{}; // story.id + "." + resident.id
    std::string phase{};    // clue.appearance selected by the story, empty for the initial pose
};

struct FurnishingObstacle {
    Vec3 base{0.0f};
    float radius = 0, height = 0;
    bool operator==(const FurnishingObstacle&) const = default;
};

struct FurnishingFire {
    Vec3 base{0.0f};
    float height = 0;
};

// The centre of the story object, aimed at from the aisle. An empty or
// unsupported prop leaves the ordinary furniture in place.
[[nodiscard]] std::optional<Vec3> furnishingClue(FurnishingRoom room);

// A dialogue cutaway on the host's worktop. It adds no inspection target.
[[nodiscard]] std::optional<Vec3> counterFocus(const FurnishingRoom& room);

// The near lip of the storm jar, just clear of the lid when it lifts.
[[nodiscard]] std::optional<Vec3> jarDripPoint(const FurnishingRoom& room);

// The hearth and each candle wick. Flames and local light are dynamic.
[[nodiscard]] std::vector<FurnishingFire> furnishingFires(FurnishingRoom room);

[[nodiscard]] core::Image furnishingsAtlas(const ArchitectureArt& art);

// Sector 1, floor at 0. Call once after building the shell.
// Keep a 184-wide path from the front door to the service at the far wall.
[[nodiscard]] std::vector<FurnishingObstacle> addFurnishings(WorldMesh& mesh, FurnishingRoom room);

// The same cylinders, without building the decorative mesh.
[[nodiscard]] std::vector<FurnishingObstacle> furnishingObstacles(FurnishingRoom room);
} // namespace mm6r::assets
