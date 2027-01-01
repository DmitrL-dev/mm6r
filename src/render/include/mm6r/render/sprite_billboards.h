#pragma once

#include "mm6r/assets/actor.h"
#include "mm6r/assets/actor_attention.h"
#include "mm6r/assets/actor_gesture.h"
#include "mm6r/assets/atmosphere.h"
#include "mm6r/assets/ground_cover.h"
#include "mm6r/assets/indoor_sprites.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/sprite_frames.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/indoor_scene.h"
#include "mm6r/render/precipitation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::render {

// A speaker can redirect their attention without moving the party, turning
// the whole character, or restarting the animation of a line mid-sentence.
struct ActorFocus {
    enum class Hands { Palms, Fists, RevealLeft };
    struct Target {
        assets::Attention mode = assets::Attention::None;
        Vec3 point{0}; // in the same world coordinates as the actor
        bool operator==(const Target&) const = default;
    };
    std::size_t monster = 0;
    Target to;
    double seconds = 0;
    std::uint32_t revision = 0; // increment on each change, including release to None
    // Optional history owned by the speaker. Keep it alive through all passes of this frame.
    assets::AttentionTrack* track = nullptr;
    double gestureSeconds = -1; // time from the start of the line, independent of speech length
    Hands hands = Hands::Palms;
    double offeredFor = 1;  // duration of the preceding offer when a fist opens
    double lowerAfter = -1; // duration of the wet palm gesture before the reply
    assets::FeatherFlight* feather = nullptr;
    float draught = 0;
    assets::PalmDrops* drops = nullptr;  // same lifetime as track
    PrecipitationParticle counterDrop{}; // world space, independent of the hands
    float stance = 0;                    // free hands in an ordinary conversation, eased by the room
};

// The wind over what grows, for its shadows: the same seconds
// (render::waterSeconds) and wind as in IndoorLighting. Off, plants cast
// standing still and the grass casts nothing.
struct ShadowWind {
    bool on = false;
    float seconds = 0;
    Vec2 wind{0};
};

// Where a ray from `eye` along `direction` (unit) meets an upright billboard
// whose bottom edge runs from `left` along `right` (unit, level) for `width`
// and which is `height` tall: its distance along the ray and the point on it
// (u from its left, v from its top, each 0..1); nullopt if it misses or the
// billboard is behind.
struct BillboardHit {
    float distance = 0.0f;
    Vec2 uv{0.0f};
};
[[nodiscard]] std::optional<BillboardHit> rayBillboard(Vec3 left, Vec3 right, float width, float height,
                                                       Vec3 eye, Vec3 direction) noexcept;

// The width of an outline `pixels` thick round a billboard `size` (width,
// height) in map units, `depth` ahead of an eye whose view of
// `fieldOfView` (vertical, radians) is `viewHeight` pixels tall: in the
// billboard's texture coordinates, across and up.
[[nodiscard]] Vec2 outlineStep(Vec2 size, float depth, float fieldOfView, float viewHeight,
                               float pixels) noexcept;

// Sprites standing in the world as billboards: upright rectangles turned to
// face the camera, the bottom edge at the placement, image size x frame
// scale map units (05-rendering.md). The image follows the view and the
// frame of the sprite group as in the original. Drawn in the world view (0)
// with the depth test; transparent pixels are cut out. Needs a live Renderer
// for its whole life.
class SpriteBillboards {
public:
    // A sprite's picture and the size it is drawn at, in the pixels of the
    // original's (a picture of the art pack is larger; zero: its own size).
    struct SpritePicture {
        core::Image image;
        IVec2 size{0};
        bool fallingWater = false; // pixels marked as a fountain's water (water_sprites.h)
        bool fixture = false;      // the flame has been separated from the solid part
    };
    // A sprite of sprites.lod coloured with palette pal<paletteId>, or what
    // stands for it; empty if it cannot be loaded (it is then not drawn).
    using SpriteLoader = std::function<SpritePicture(std::string_view sprite, int paletteId)>;

    // The optional resident atlases belong to the same catalogue as loadSprite
    // and must remain available for this view's lifetime.
    static core::Result<std::unique_ptr<SpriteBillboards>> create(SpriteLoader loadSprite,
                                                                  const assets::ResidentArt* art = nullptr);
    ~SpriteBillboards();

    SpriteBillboards(const SpriteBillboards&) = delete;
    SpriteBillboards& operator=(const SpriteBillboards&) = delete;

    // At load time, while the tile's pixels are still available.
    void addGround(const assets::MeshBatch& batch, const core::Image& tile,
                   const assets::MeadowCells* meadow);

    // Choose the level of detail from the player's eye once for all passes.
    // Modern outdoor pools supply their splash rings for the same frame.
    void beginFrame(const Camera& camera, IVec2 viewport, bool models3D, bool culling,
                    const assets::Atmosphere& air = {}, const ActorFocus& focus = {},
                    std::span<const Vec4> splashes = {}, std::optional<Vec3> lodEye = std::nullopt);

    // Before the pool draws, match its foam to the same picture and model as draw().
    void fountainSplashes(IndoorLighting& lighting, std::span<const assets::SpritePlacement> sprites,
                          const data::SpriteFrameTable& frames, double seconds);

    // Between Renderer::beginFrame and Renderer::endFrame, after the view
    // transform of the world view is set (IndoorScene::draw). `sectors` as in
    // IndoorDrawOptions: sprites of unflagged sectors are skipped; empty
    // flags every sector, and sprites in no sector are always drawn. With
    // lighting, a sprite takes the brightness of the middle of its picture
    // (assets::shade) unless its frame is luminous.
    void draw(const Camera& camera, std::span<const assets::SpritePlacement> sprites,
              const data::SpriteFrameTable& frames, double seconds, const std::vector<bool>& sectors,
              const IndoorLighting& lighting, bool reflection = false);

    // After draw, a thin outline in `colour` round the picture of the sprite
    // of `sprites` at `index` as drawn, `pixels` thick on a view `viewHeight`
    // pixels tall, hidden by what is before it as the sprite would be;
    // nothing if it was not drawn.
    void drawOutline(const Camera& camera, std::size_t index, Vec4 colour, float viewHeight, float pixels);

    // Their shadows: each sprite but marks and luminous frames, upright and
    // turned to the light (`towardsLight`, a unit vector), the picture it
    // shows from the light's side, into each square of `cascades` near it
    // (after ShadowMap::begin), so that its shadow on the ground is its
    // outline. With our own light and shadows, `draw` gives each sprite the
    // shadow of the middle of its picture. In the `wind` the shadows of the
    // plants move with them, and the tufts near the eye cast their own.
    void drawShadows(const ShadowMap& shadows, const std::array<ShadowCascade, kShadowCascades>& cascades,
                     std::span<const assets::SpritePlacement> sprites, const data::SpriteFrameTable& frames,
                     double seconds, Vec3 towardsLight, const ShadowWind& wind = {});

    // Their shadows round our fires: each sprite within a fire's reach, but
    // marks and luminous frames, upright and turned to it, the picture it
    // shows from the fire's side. First, after FireShadows::settle, what they
    // put before the sides of each fire, added to `casters`; then, after
    // FireShadows::begin, those same sprites into the sides that are due.
    void gatherFireCasters(const FireShadows& shadows, std::span<const assets::SpritePlacement> sprites,
                           const data::SpriteFrameTable& frames, double seconds,
                           std::span<FireCasters> casters);
    void drawFireShadows(const FireShadows& shadows, const data::SpriteFrameTable& frames, double seconds);

    // Loads every picture `sprites` can show (each frame of their groups,
    // from every side), so that none is loaded while drawing (a hitch when
    // the camera turns to a side or a frame not seen yet).
    void preload(std::span<const assets::SpritePlacement> sprites, const data::SpriteFrameTable& frames);
    // The pictures preload loads (a sprite and its palette), each once.
    [[nodiscard]] static std::vector<std::pair<std::string, int>>
    pictures(std::span<const assets::SpritePlacement> sprites, const data::SpriteFrameTable& frames);
    // Loads one of them.
    void load(const std::string& sprite, int paletteId);

    // Of the last draw.
    [[nodiscard]] std::size_t drawnSprites() const;
    [[nodiscard]] std::size_t drawnVolumes() const;
    [[nodiscard]] std::size_t drawnActors() const;

    // The models kept on the graphics card: how many residents have a fitted
    // head at full size (at most ten, and the speaker), and the size of all.
    [[nodiscard]] std::size_t fullHeads() const;
    [[nodiscard]] std::size_t volumeBytes() const;

    // What the ground cover costs, ring by ring: what is kept on the graphics
    // card, and how many of the triangles the last draw submitted.
    struct CoverRing {
        std::string_view name;
        std::size_t patches = 0;
        std::size_t vertices = 0;
        std::size_t triangles = 0;
        std::size_t drawn = 0;
        std::size_t bytes = 0;
    };
    [[nodiscard]] std::array<CoverRing, 4> cover() const;

    // The sprite of the last draw a ray from `eye` along `direction` meets
    // first on a pixel that is not transparent: its index in the sprites
    // drawn and its distance; nullopt if none.
    struct Picked {
        std::size_t sprite = 0;
        float distance = 0.0f;
    };
    [[nodiscard]] std::optional<Picked> pick(Vec3 eye, Vec3 direction) const;
    // The billboards of the last draw: each sprite's index in the sprites
    // drawn, its bottom corners and its height.
    struct Board {
        std::size_t sprite = 0;
        Vec3 left{0.0f};
        Vec3 right{0.0f};
        float height = 0.0f;
    };
    [[nodiscard]] std::vector<Board> boards() const;

private:
    struct State;

    explicit SpriteBillboards(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
