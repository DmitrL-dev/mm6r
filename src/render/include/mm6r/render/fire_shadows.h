#pragma once

#include "mm6r/assets/fire_light.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <array>
#include <cstddef>
#include <memory>
#include <span>

namespace mm6r::render {

// How many of our fires' lights cast shadows at once (all those a frame
// lights with, IndoorLighting::fires), and the six sides each sees round it.
inline constexpr std::size_t kShadowedFires = 16;
inline constexpr std::size_t kFireShadowSides = 6;
inline constexpr u8 kAllFireSides = (1u << kFireShadowSides) - 1;

// How far a fire's shadows reach for a light reaching `radius`: what the
// atlas keeps is the distance from the fire as a share of it (the world
// shader's frameFireLight w, worked out alike).
[[nodiscard]] inline float fireShadowReach(float radius) {
    return radius > 12.0f ? radius : 12.0f;
}

// The angle each side of a fire's cube sees: a little more than its 90
// degrees, 8 pixels more at each edge, so that a point near where two sides
// meet lies on the one whose way is nearest and its samples round it stay in
// that side's square instead of reaching into the next one's (which drew thin
// dark lines through the fire along those meetings).
[[nodiscard]] float fireShadowSideAngle();

// Where in the atlas a point lies that the fire of row `row` sees at `seen`
// (the point less the fire's place): the side of its cube (+x, -x, +y, -y, +z,
// -z: that of its largest coordinate, x before y before z) and its place in
// atlas coordinates, the rows from the top, or from the bottom where
// `fromBottom` (OpenGL). The world shader works it out alike (fireSquare), from
// the fire's place, without a matrix of each side: those took 6 KB of every
// draw's uniforms, past what bgfx's Vulkan keeps for a frame's draws
// (05-rendering.md).
struct FireShadowPlace {
    std::size_t side = 0;
    Vec2 at{0.0f};
};
[[nodiscard]] FireShadowPlace fireShadowPlace(std::size_t row, Vec3 seen, bool fromBottom);

// The sides of a fire's cube, a bit each, which may see something of the box
// from `low` to `high` (less the fire's place) within `reach`. Never one too
// few, for a caster left out would let the light through.
[[nodiscard]] u8 fireShadowSides(Vec3 low, Vec3 high, float reach);

// `value` stirred into `sum`, to tell one set of casters from another.
[[nodiscard]] constexpr u64 stirred(u64 sum, u64 value) {
    u64 x = sum + value + 0x9e3779b97f4a7c15u;
    x = (x ^ (x >> 30u)) * 0xbf58476d1ce4e5b9u;
    x = (x ^ (x >> 27u)) * 0x94d049bb133111ebu;
    return x ^ (x >> 31u);
}

// What stands before each side of a fire, as sums that change with it. The
// order of the casters does not count.
struct FireCasters {
    std::array<u64, kFireShadowSides> placed{}; // what it is and where it stands
    std::array<u64, kFireShadowSides> posed{};  // how those with limbs hold them

    void add(u8 sides, u64 place, u64 pose = 0);

    bool operator==(const FireCasters&) const = default;
};

// Which squares of the atlas a frame must draw again. A fire keeps a row of
// its own by its id for as long as there is room, also while nobody looks at
// it, so that turning round costs nothing. A flame sways by less than its
// shadow shows, and a room stands still: most of the squares are as right as
// they were a frame ago. Without the GPU, for its tests.
class FireShadowPlan {
public:
    // How far a flame may stray from where its shadows were seen, in map units,
    // and how many of those that did may have them drawn again in one frame.
    static constexpr float kSway = 0.5f;
    static constexpr std::size_t kSwaying = 4;
    // One that strays farther is not swaying. It is another fire.
    static constexpr float kJump = 32.0f;
    // A change of pose alone is taken up in every third frame, each fire in
    // its turn: the shadow of a breathing man follows him at 20 Hz.
    static constexpr u64 kPoseRest = 3;

    // Gives each of the first kShadowedFires of `lights` its row, and puts
    // those that are not drawn again back where their shadows were seen from,
    // with the same reach: light and shadow always belong together. Their
    // colour flickers on. An id of 0 is drawn anew every frame. `world` tells
    // one map from another; nothing of the last one is kept.
    void settle(std::span<assets::FireLight> lights, u64 world = 0);
    // Then, with what stands round each of them now: which sides are due.
    void mark(std::span<const FireCasters> casters);
    // Nothing in the atlas holds any more.
    void forget();

    [[nodiscard]] std::size_t count() const { return m_count; }
    [[nodiscard]] std::size_t row(std::size_t fire) const { return m_rowOf[fire]; }
    [[nodiscard]] bool due(std::size_t fire, std::size_t side) const {
        return ((m_due[fire] >> side) & 1u) != 0;
    }
    [[nodiscard]] std::size_t dueSides() const;

private:
    struct Row {
        std::size_t id = 0;
        Vec3 position{0.0f};
        float radius = 0.0f;
        FireCasters casters{};
        u64 drawn = 0;     // the frame its whole cube was last due in
        u64 used = 0;      // the last frame it was taken by a light
        bool held = false; // its squares show what stands here
    };

    std::array<Row, kShadowedFires> m_rows{};
    std::array<std::size_t, kShadowedFires> m_rowOf{};
    std::array<u8, kShadowedFires> m_due{};
    std::size_t m_count = 0;
    u64 m_frame = 0;
    u64 m_world = 0;
};

// What the world shader needs of the fires' shadows of a frame: how many
// fires and the row of each; a texel of a side in atlas coordinates; how far a
// side sees (1 over the tangent of half its angle); whether the atlas's rows
// run from the bottom; the atlas.
struct FireShadowLook {
    std::size_t count = 0;
    std::array<u8, kShadowedFires> rows{};
    float texelShare = 0.0f;
    float focal = 0.0f;
    bool fromBottom = false;
    u16 texture = 0xFFFF;
};

// What the last begin and the draws after it came to.
struct FireShadowWork {
    std::size_t sides = 0; // of 6 a fire
    std::size_t draws = 0;
};

// The distance of what stands round our fires, seen from each, the same in
// every side of its cube (no seam where two meet), in one atlas of
// kShadowedFires rows of kFireShadowSides squares, drawn before the world and
// kept from frame to frame where nothing has changed (FireShadowPlan,
// 05-rendering.md). Needs a live Renderer for its whole life; create fails
// where the GPU cannot compare depths in a shader.
class FireShadows {
public:
    static constexpr int kSide = 512; // pixels of a side

    static core::Result<std::unique_ptr<FireShadows>> create();
    // The one all the maps in memory draw into: the street stays loaded while
    // the party is in a house, and only one of the two is drawn at a time.
    static core::Result<std::shared_ptr<FireShadows>> shared();
    ~FireShadows();

    FireShadows(const FireShadows&) = delete;
    FireShadows& operator=(const FireShadows&) = delete;

    // Between Renderer::beginFrame and the world, in this order: settle the
    // lights (FireShadowPlan::settle), gather what stands round each of them
    // (IndoorScene and SpriteBillboards::gatherFireCasters), then begin, which
    // clears the squares that are due and sets their views.
    void settle(std::span<assets::FireLight> lights, u64 world = 0);
    void begin(std::span<const FireCasters> casters);
    // Draws every square anew the next time.
    void forget();
    // How many fires the last settle took.
    [[nodiscard]] std::size_t count() const;
    // Where fire `fire` stands and how far it reaches.
    [[nodiscard]] const assets::FireLight& light(std::size_t fire) const;
    // After begin: whether side `side` of fire `fire` is to be drawn.
    [[nodiscard]] bool due(std::size_t fire, std::size_t side) const;
    // Draws the vertex and index buffers set (as ShadowMap::submit) into
    // side `side` of fire `fire`: their depth where `texture` shows. Only
    // for a side that is due.
    void submit(std::size_t fire, std::size_t side, u16 texture, bool skinned = false) const;
    // The last begin's, for the world shader.
    [[nodiscard]] FireShadowLook look() const;
    [[nodiscard]] FireShadowWork work() const;

private:
    struct State;

    explicit FireShadows(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
