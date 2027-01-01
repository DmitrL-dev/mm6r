#pragma once

#include "mm6r/assets/atmosphere.h"
#include "mm6r/assets/fire_light.h"
#include "mm6r/assets/indoor_lighting.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/assets/surface.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/fire_shadows.h"
#include "mm6r/render/outdoor_background.h"
#include "mm6r/render/shadow_map.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::render {

// Lights the world shader takes at once (the nearest ones; see
// assets::nearestLights).
inline constexpr std::size_t kMaxLights = 32;
// Our fires' lights the world shader takes at once (the nearest ones; see
// assets::nearestFireLights).
inline constexpr std::size_t kMaxFireLights = 16;
// The most fountains whose water falls into their pools drawn at once (water.sh).
inline constexpr std::size_t kMaxSplashes = 8;
// The most drops falling into still water drawn at once (frame_data.h).
inline constexpr std::size_t kMaxDrops = 32;

// A side window of a generated room, in room coordinates. Zero x means
// no opening. Bounds are the recess y, partition y and deck z.
// A court has no partition and carries the negative arch half-span in y.
struct RoomWindow {
    Vec3 centre{0};
    Vec3 bounds{0};
};

// The light of a generated room under the sky, linear and in the room's own
// coordinates. RoomWeather::admit sets what comes from outside, lightRoom
// (room_light.h) the rest.
struct RoomDaylight {
    bool on = false;
    Vec3 towards{0};     // the way to the sun or the moon
    Vec3 beam{0};        // its light behind the glass
    Vec3 sky{0};         // what the sky sends through a pane
    Vec3 fill{0};        // all of it and the fires' light returned by the walls
    float hostShare = 0; // how much of that the host takes (1: no window of their own)
    float half = 0;      // half the room's width, 0 where no beam comes in
    float tier = 0;      // how far above the lower windows the upper row stands, 0: none
    Vec4 rose{0};        // the round window: its plane y, middle z, radius (0: none), the way it faces
};

// What reaches a clue on a door frame, inside the room or behind its windows.
struct RoomWeather {
    Vec4 clue{0};    // water, frost, draught, impact
    Vec4 outside{0}; // rain, snow, crosswind (world X outside), solar elevation
    Vec4 glass{0};   // dampness, ice, lightning, warmth (world Y and -1 outside)
    Vec4 counter{0}; // silver and lead height, lid angle, change in moisture
    bool active = false;
    RoomWindow window{};
    Vec3 incident{0}; // linear light entering through the window
    RoomDaylight daylight{};

    // The door's side vector is the room's +X in the outdoor map. The
    // sky already includes twilight, fog and eclipses. Only the direct
    // component sees the extra attenuation under a cloud.
    void admit(RoomWindow opening, Vec2 side, const assets::Daylight& sky, const assets::Atmosphere& air) {
        window = {};
        incident = Vec3(0);
        daylight = {};
        if (!sky.on || !air.active)
            return;
        auto light = sky;
        light.direct *= 1.f - .92f * air.cover;
        const float clear = 1.f - (.23f * air.weather.x + .12f * air.weather.y + .26f * glass.y);
        const Vec3 dome = Vec3(4.1f, 5.0f, 6.2f) * light.ambient * light.ambient;
        const Vec3 strike(1.3f, 1.7f, 2.3f);
        daylight.on = true;
        daylight.towards = {glm::dot(Vec2(sky.direction), side),
                            glm::dot(Vec2(sky.direction), Vec2(-side.y, side.x)), sky.direction.z};
        daylight.sky = (dome + strike * air.events.x) * clear;
        // Seen from a dim room even the moon leaves its mark on the floor.
        // Near the horizon the street's other houses stand in the way.
        const Vec3 direct = light.direct * Vec3(1.24f, 1.15f, 1.035f);
        const Vec3 through = direct * direct * glm::smoothstep(.03f, .16f, sky.direction.z) * clear;
        daylight.beam = through * glm::mix(4.2f, 1.9f, glm::smoothstep(0.f, .3f, through.g));
        // Without a window the counter sees, the others still light the room.
        window.bounds = opening.bounds;
        if (opening.centre.x == 0)
            return;
        window.centre = opening.centre;
        const Vec2 facing = opening.centre.x < 0 ? -side : side;
        const auto beam = assets::daylit(light, Vec3(facing, 0)) - light.ambient;
        const Vec2 bolt(std::cos(air.events.y), std::sin(air.events.y));
        const float flash = air.events.x * (1.f + .42f * glm::dot(facing, bolt));
        incident = (dome + beam * beam + strike * flash) * clear;
    }
};

// The original's indoor lighting for a draw (assets/indoor_lighting.h).
// With `uniformDarkness` at 0 or more, surfaces take that level everywhere
// instead of darkening with depth to their sector's darkness (outdoor maps,
// assets/outdoor_lighting.h).
struct IndoorLighting {
    bool enabled = true;
    bool modern = false;
    std::span<const assets::PointLight> lights; // at most kMaxLights are used
    // Our fires' lights for the frame (assets/fire_light.h), added over the
    // rest; at most kMaxFireLights are used.
    std::span<const assets::FireLight> fires{};
    // Their shadows (FireShadows::look): the first `fireShadows.count` of
    // `fires` cast them; none, no shadows.
    FireShadowLook fireShadows{};
    // A sprite: its fires' light, shadowed, taken in the shader at its middle
    // (xyz), w its size, by which the point is taken towards each fire so
    // that its own shadow does not shade it; w 0, not a sprite.
    Vec4 firePoint{0.0f};
    float uniformDarkness = -1.0f;
    // Outdoors: the fog over the neighbouring maps (assets::fogShare): its
    // colour 0..1 in rgb and w 1 to draw it; the edge and the depth.
    Vec4 fog{0.0f};
    Vec2 fogEdge{0.0f, 1.0f};
    // Outdoors: the map's own fog (rules::Fog, by the view depth): its colour
    // 0..1 in rgb and in w the share of it beyond its end (0: none); where
    // it begins and where it is whole.
    Vec4 mist{0.0f};
    Vec2 mistRange{0.0f, 1.0f};
    // Outdoors: our own light of the sun or the moon and of the sky, in
    // place of `uniformDarkness` while on (the lights near still add theirs).
    assets::Daylight daylight{};
    // Outdoors under it, or in a furnished room under the sky: the shadows of
    // the frame (ShadowMap::look); what lies in one takes no direct light.
    ShadowLook shadows{};
    // A sprite: with w 1, the one point whose shadow it takes (xyz), and its
    // tint there in the shadow (`shade`, rgb) in place of the tint it is
    // drawn with.
    Vec4 shadowPoint{0.0f};
    Vec4 shade{1.0f};
    // Outdoors under it: the clouds of the sky (OutdoorBackground's
    // u_skyPlane and u_clouds), which shade the sun's or the moon's light
    // where they stand before it; a height of 0, none.
    Vec4 cloudPlane{0.0f};
    Vec4 clouds{0.0f};
    // Outdoors under it: the sky the water mirrors, seen from `eye`, its
    // waves `waterSeconds` on.
    SkyLook sky{};
    RoomWeather room{};
    Vec3 eye{0.0f};
    Vec3 waterColour{0.0f}; // its own colour (meanColour of its texture)
    // The world mirrored under the water (MapView): with x 1 its picture
    // (`reflectionTexture`) is there, yz 1 over the world view's size in
    // pixels, w the water's level it is mirrored at.
    Vec4 reflection{0.0f};
    u16 reflectionTexture = 0xFFFF;
    // Drawing that mirrored world: with x 1 nothing below the height y.
    Vec2 clip{0.0f};
    // How far the water lies from the land (assets::landDistance, a picture
    // of it over the terrain, `shoreTexture`): with x 1, y the distance a
    // full value stands for, z half the terrain's width (its red the
    // distance from the water's edge, seaward above the middle).
    Vec4 shore{0.0f};
    u16 shoreTexture = 0xFFFF;
    float waterSeconds = 0.0f;
    // Indoors: the water lies still, swaying a little, rings spreading from
    // drops falling into it (assets::markStillWater), not the sea's waves.
    bool stillWater = false;
    // Indoors (assets::stillDrops): xy where, z how long ago (seconds),
    // w how strong; the rest with z below 0. Outdoors the same frame
    // texels hold four contacts per carved fountain (assets::fountainImpacts).
    std::array<Vec4, kMaxDrops> drops{};
    // The water's waves (SeaWaves): their atlas and, for the shader, 1 over
    // each band's tile and the slope variance finer than them
    // (SeaWaves::look) and the bands' turns (SeaWaves::turns); none without.
    u16 waveTexture = 0xFFFF;
    Vec4 waves{0.0f};
    Vec4 waveTurns{0.0f};
    // Where fountains' water falls into their pools: xy the middle, z how
    // far round it (0: none, negative: individual jets), w the pool's height.
    std::array<Vec4, kMaxSplashes> splashes{};
    // Torch Light's power (1 without): the darkness by depth comes so many
    // times as far (read from the exe).
    float reach = 1.0f;
    // A sphere whose meeting with the faces is drawn as a red line (how far
    // a spell reaches, the user's design): xyz its centre, w its radius; a
    // radius of 0, none.
    Vec4 reachSphere{0.0f};
    // The seconds the waves within it run by.
    float reachSeconds = 0.0f;

    [[nodiscard]] bool hasRoomWindow() const {
        return enabled && modern && uniformDarkness < 0 && !daylight.on && room.active && room.glass.w >= 0 &&
               room.window.centre.x != 0;
    }
};

// What IndoorScene::draw shows.
struct IndoorDrawOptions {
    double seconds = 0.0; // since the map was loaded: frame of animated textures
    // Sectors to draw (see visibleSectors); null or empty: every sector.
    const std::vector<bool>* sectors = nullptr;
    bool textured = true;   // faces with their textures
    bool wireframe = false; // face outlines
    bool portals = false;   // portal outlines, also through walls
    bool invisible = false; // invisible faces (triggers, invisible walls) in see-through red
    IndoorLighting lighting{};
    Vec2 waterFlow{0.0f}; // textures per second the texture of water batches moves
    // Into the view of the mirrored world (MapView), its water left out.
    bool reflection = false;
};

// An indoor map on the GPU: per mesh batch one vertex buffer, index buffers
// for triangles and outlines, and a colour texture per animation frame.
// Non-water frames also carry a material map for modern lighting.
// Drawn sector by sector. Needs a live Renderer for its whole life.
class IndoorScene {
public:
    // Mip levels of a texture, level 0 first, palette index 0 transparent
    // when `colorKey` (MeshBatch::colorKey); empty if it cannot be loaded (its
    // batch is not drawn).
    using TextureLoader = std::function<std::vector<core::Image>(std::string_view name, bool colorKey)>;

    static core::Result<std::unique_ptr<IndoorScene>>
    create(const assets::WorldMesh& mesh, const TextureLoader& loadTexture,
           const assets::ArchitectureArt& architecture = {});
    // The scene of another mesh of the same map (faces changed): its
    // textures, where it has them, are those of this one, not loaded again.
    void remake(const assets::WorldMesh& mesh, const TextureLoader& loadTexture,
                const assets::ArchitectureArt& architecture = {});
    ~IndoorScene();

    IndoorScene(const IndoorScene&) = delete;
    IndoorScene& operator=(const IndoorScene&) = delete;

    // Between Renderer::beginFrame and Renderer::endFrame.
    // New vertex positions for the mesh the scene was made from, with moved
    // faces (doors): same batches, same vertex counts; batches that do not
    // match are left as they are. Only `batches` (of the mesh) are uploaded.
    void updateVertices(const assets::WorldMesh& mesh, std::span<const std::size_t> batches);

    void draw(const Camera& camera, IVec2 viewport, const IndoorDrawOptions& options);
    // Every face but water into the squares of `shadows` it can shade (after
    // begin), with its texture's frame at `seconds`. In all passes, architectural
    // trim casts shadows only with modern lighting.
    void drawShadows(const ShadowMap& shadows, const std::array<ShadowCascade, kShadowCascades>& cascades,
                     double seconds, bool modern = false) const;
    // A furnished room into the first square of `shadows` (after begin): the
    // whole of it but the glass, which lets the light in.
    void drawRoomShadows(const ShadowMap& shadows, double seconds) const;
    // A number of its own, and one that changes with every face moved or made
    // anew: for a depth map to tell whether it still shows the scene.
    [[nodiscard]] u64 serial() const;
    [[nodiscard]] u64 version() const;
    // The depth of its faces round each fire of `shadows`: those of the sectors
    // flagged in `near` for that fire (see visibleSectors' flags). First, after
    // FireShadows::settle, what they put before its sides, added to `casters`;
    // then, after FireShadows::begin, into the sides that are due what each of
    // them may see.
    void gatherFireCasters(const FireShadows& shadows, double seconds,
                           std::span<const std::vector<bool>> near, bool modern,
                           std::span<FireCasters> casters) const;
    void drawFireShadows(const FireShadows& shadows, double seconds, std::span<const std::vector<bool>> near,
                         bool modern = false) const;
    // A fire's light, how far its shadows reach and how far it may sway.
    struct FireReach {
        Vec3 at{0.0f};
        float radius = 0.0f;
        float sway = 0.0f;
    };
    // The faces of `mesh` (the scene's own) within reach of each of `fires`,
    // one set each, made once where nothing tells faces apart by place
    // (outdoors: no sectors, the whole world in each batch, too much to draw
    // round every fire); forgotten when the scene is made anew.
    void reachFires(const assets::WorldMesh& mesh, std::span<const FireReach> fires);
    // Whether the sets are made.
    [[nodiscard]] bool reachesFires() const;
    // As gatherFireCasters and drawFireShadows, with the faces of set
    // `reach[i]` of reachFires round fire i.
    void gatherFireReach(const FireShadows& shadows, double seconds, std::span<const std::size_t> reach,
                         bool modern, std::span<FireCasters> casters) const;
    void drawFireReach(const FireShadows& shadows, double seconds, std::span<const std::size_t> reach,
                       bool modern = false) const;

    [[nodiscard]] bool paved(Vec2 at) const;
    [[nodiscard]] std::size_t batchCount() const;
    // Material textures resident on the GPU, counting every animation frame.
    [[nodiscard]] std::size_t materialCount() const;
    [[nodiscard]] std::size_t triangleCount() const;
    // Of the last draw: draw calls and triangles submitted.
    [[nodiscard]] std::size_t drawnCalls() const;
    [[nodiscard]] std::size_t drawnTriangles() const;

private:
    struct State;

    explicit IndoorScene(std::unique_ptr<State> state);
    // The batches of `mesh`, their textures out of `state` or loaded.
    static void makeBatches(State& state, const assets::WorldMesh& mesh, const TextureLoader& loadTexture,
                            const assets::ArchitectureArt& architecture = {});
    static void destroyBatches(State& state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
