#pragma once

#include "mm6r/core/image.h"

#include <optional>
#include <string_view>

namespace mm6r::assets {
struct ArchitectureArt;

// Only the classic colour is shared. Keep the original mesh key for the grain and normals.
[[nodiscard]] constexpr std::string_view classicRoomKey(std::string_view name) {
    return name == "#room-board" || name == "#room-end" ? "#room-beam" : name;
}

// Interior finishes replace the two GPU maps together. The BLV coordinates
// and the ordinary 256-square pictures stay independent of their resolution.
enum class RoomFinish { Back, Plaster, Oak, Beam, Board, End, Floor, Ceiling, Stone, Vault, Flags, Court };
struct RoomMaps {
    core::Image colour;
    core::Image material; // tangent normal xy, roughness, metalness
};

[[nodiscard]] std::optional<RoomFinish> roomFinish(std::string_view key);
[[nodiscard]] RoomMaps roomMaps(RoomFinish finish, const ArchitectureArt& art);
} // namespace mm6r::assets
