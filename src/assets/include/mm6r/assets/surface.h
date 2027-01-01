#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/core/image.h"

#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::assets {

enum class StreetFinish {
    Door,
    Window,
    Timber,
    Masonry,
    Roof,
    Paving,
    Plaster,
    Beam,
    Eaves,
    Slate,
    Limestone,
    Gravel,
    Verge
};

struct ArchitectureArt {
    core::Image detail, street;
    std::map<std::string, StreetFinish> finishes;
    core::Image quarry;
    core::Image bedrock{};
};

// Repeating swatch from a rock face. RG tangent slope, B roughness, A luminance.
[[nodiscard]] core::Image bedrockTile(const core::Image& source);
// Exposed rock is continuous across the grass/dirt transition. Mark only the
// render mesh, leaving the map's heights, normals and collision triangles alone.
void markOutcrops(WorldMesh& mesh, const std::function<bool(std::string_view)>& original);

// Built-in keys from temporary interiors, or an empty image for an unknown key.
[[nodiscard]] core::Image roomTexture(std::string_view key, const ArchitectureArt& art);

struct DoorPanel {
    Vec3 centre{0}, outward{0};
    float width = 0, height = 0;
};

// Add the visible joinery only, without changing the original event faces.
void addDoorPanels(WorldMesh& mesh, std::span<const DoorPanel> doors);

// A door bay is as high as the storey, twice the height of a grown person.
// Hang a leaf of a believable size in its lower part, below a rail at this
// share of the height from the top, and glaze the rest.
inline constexpr float kDoorRail = .30f;
// The colour of such a bay at `u`, `v`, 0..255 a channel. Both the street
// and the detail atlas must be at least 32 texels wide and high.
[[nodiscard]] Vec3 doorBay(const ArchitectureArt& art, float u, float v);

[[nodiscard]] core::Image streetMap(StreetFinish finish, const core::Image& base, const ArchitectureArt& art);
[[nodiscard]] core::Image streetSurfaceMap(StreetFinish finish, const core::Image& colour);
// The same for a picture of doorBay of any proportions. Its alpha carries the
// share of clear glass in the overlight, as it does for a window.
[[nodiscard]] core::Image doorSurfaceMap(const core::Image& colour);

// Group pitched triangles at the end of one outdoor sector. When requested,
// the battered stone supports immediately precede them. Counts are in indices.
[[nodiscard]] u32 partitionRoof(const WorldMesh& mesh, const MeshBatch& batch, std::vector<u32>& indices,
                                u32* footings = nullptr);

// Group whole terrain cells near entrances at the end of the index buffer.
// Returns the number of paving indices. Zero leaves the original order intact.
[[nodiscard]] u32 partitionPaving(const WorldMesh& mesh, const MeshBatch& batch, std::vector<u32>& indices);
struct PavedGround {
    std::set<std::pair<float, float>> cells; // northwest corners of the flat cells
    [[nodiscard]] bool contains(Vec2 at) const;
};

// Mark exposed sides and corners on the upload copy of complete terrain cells.
// Optionally retain the same cells for queries after the upload.
void markPavingEdges(std::span<WorldVertex> upload, std::span<const u32> paved,
                     PavedGround* ground = nullptr);

// The soil under the walls. It tells the shader how far above the ground a
// point of a building lies, for the damp and the splashes along its foot.
inline constexpr float kClearanceMark = 8192;
class GroundLevel {
public:
    // Empty for interiors and for maps without terrain.
    explicit GroundLevel(const WorldMesh& mesh);
    [[nodiscard]] bool empty() const { return m_heights.empty(); }
    [[nodiscard]] std::optional<float> at(Vec2 point) const;
    // Outdoor models have no sector darkness. On the upload copy of their
    // vertices store -(kClearanceMark + height above the soil) in its place.
    // A face that spans uneven ground stays as it is. Returns the vertices set.
    std::size_t mark(std::span<WorldVertex> upload, std::span<const u32> indices) const;

private:
    std::vector<float> m_heights;
};

// A band on the soil along the feet of the walls, where less of the sky is
// seen and the rain from the eaves keeps the ground dark. It follows the
// terrain and turns round the corners. In front of the doors the ground is
// trodden bare. Drawn over the ground, never solid.
struct GroundContact {
    struct Vertex {
        float x, y, z;
        float away;  // 0 at the wall or in the middle of a path, 1 at the edge
        float depth; // how much a wall of this height darkens the soil, to 1;
                     // below 0 how worn the ground is, to -1
    };
    std::vector<Vertex> vertices;
    std::vector<u32> indices;
};
[[nodiscard]] GroundContact groundContact(const WorldMesh& mesh, const GroundLevel& soil);

// Mixed terrain keeps its original colour. Alpha carries the dirt coverage.
[[nodiscard]] core::Image vergeSurfaceMap(const core::Image& base, const core::Image& dirt);

// Tangent normal xy, perceptual roughness, metallic. Reserve zero so
// image mip generation never treats the metal channel as transparency.
[[nodiscard]] core::Image surfaceMap(const core::Image& base, bool terrain, bool trim);
[[nodiscard]] core::Image trimAtlas();
// Higher frequency material detail for static walls and pitched roofs.
[[nodiscard]] core::Image facadeMap(const MeshBatch& source, const core::Image& base,
                                    const core::Image& atlas);
inline constexpr std::string_view kTrimTexture = "#architecture";
// Returns the number of added triangles. Run after moving faces are known.
// The optional lookup identifies textures actually drawn with the window finish.
// Append flight obstacles for high roof structures to solids. Porch roofs
// go only to shelters, for precipitation at the eye.
std::size_t addArchitecture(WorldMesh& mesh, std::span<const data::DlvDoor> doors = {},
                            const std::function<bool(std::string_view)>& window = {},
                            std::vector<std::array<Vec3, 3>>* solids = nullptr,
                            std::vector<std::array<Vec3, 3>>* shelters = nullptr);

// Only walls drawn with StreetFinish::Timber have the matching painted joints.
// Added entrance panels have yet to be drawn when the trim is built.
struct TimberWalls {
    std::function<bool(std::string_view)> matches;
    std::span<const DoorPanel> entrances{};
    std::span<const u8> heights{};
    std::span<const Vec3> gardenDoors{}; // Centres of original house doors with permission to dress a sill.
    // The finish a texture is actually drawn with, if any. It decides between
    // stone and timber trim and hangs the rail over a door. Without it every
    // wall and roof gets timber.
    std::function<std::optional<StreetFinish>(std::string_view)> drawn{};
    static bool gardenBay(float w, float h) { return std::hypot(w - 128, h - 256) < .01f; }
};
std::size_t addArchitecture(WorldMesh& mesh, std::span<const data::DlvDoor> doors,
                            const std::function<bool(std::string_view)>& window,
                            std::vector<std::array<Vec3, 3>>* solids,
                            std::vector<std::array<Vec3, 3>>* shelters, const TimberWalls& timber);
} // namespace mm6r::assets
