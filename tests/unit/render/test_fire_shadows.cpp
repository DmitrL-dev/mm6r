#include "mm6r/render/fire_effects.h"
#include "mm6r/render/fire_shadows.h"
#include "mm6r/render/renderer.h"

#include <doctest/doctest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

#include "../../../src/render/views.h"
#include "support/data_path.h"

using mm6r::Vec2;
using mm6r::Vec3;
using mm6r::assets::FireLight;
using mm6r::render::FireCasters;
using mm6r::render::fireShadowPlace;
using mm6r::render::FireShadowPlan;
using mm6r::render::FireShadows;
using mm6r::render::fireShadowSideAngle;
using mm6r::render::fireShadowSides;
using mm6r::render::kAllFireSides;
using mm6r::render::kFireShadowSides;
using mm6r::render::kShadowedFires;

namespace {

// Where a side's view, drawn as FireShadows draws it (looking along the side's
// way with its up, through a perspective of the side's angle), puts `seen` in
// the side's square of the atlas.
Vec2 drawnAt(std::size_t fire, std::size_t side, Vec3 seen, bool fromBottom) {
    constexpr std::array<Vec3, kFireShadowSides> kForward{
        {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    constexpr std::array<Vec3, kFireShadowSides> kUp{
        {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}}};
    const glm::mat4 eye = glm::lookAtRH(Vec3(0.0f), kForward[side], kUp[side]);
    const glm::mat4 projection = glm::perspectiveRH_ZO(fireShadowSideAngle(), 1.0f, 6.0f, 1000.0f);
    const glm::vec4 clip = projection * eye * glm::vec4(seen, 1.0f);
    const Vec2 ndc = Vec2(clip) / clip.w;
    const float across = 1.0f / static_cast<float>(kFireShadowSides);
    const float down = 1.0f / static_cast<float>(kShadowedFires);
    const float row = fromBottom ? static_cast<float>(kShadowedFires - 1 - fire) : static_cast<float>(fire);
    const float flip = fromBottom ? 1.0f : -1.0f;
    return {(static_cast<float>(side) + 0.5f + (0.5f * ndc.x)) * across,
            (row + 0.5f + (0.5f * flip * ndc.y)) * down};
}

} // namespace

#if defined(__APPLE__)
TEST_CASE("Metal: a fire plume moves above its flame, pauses and respects hidden sectors" *
          doctest::skip(mm6r::test::environment("MM6R_TEST_METAL") != "1")) {
    using namespace mm6r;
    auto platform = platform::Platform::create();
    REQUIRE(platform.ok());
    auto window = platform::Window::create({.title = "mm6r", .size = {320, 180}, .hidden = true});
    REQUIRE(window.ok());
    auto renderer = render::Renderer::create(*window.value());
    REQUIRE(renderer.ok());
    auto fx = render::FireEffects::create();
    REQUIRE(fx.ok());
    const std::array<render::Fire, 1> fires{{
        {.head = 12, .flame = 52, .sector = 1, .seed = 7.31f, .pileDepth = 14, .pileWidth = 45, .rag = false},
    }};
    render::Camera camera;
    camera.position = {-210, 0, 65};
    const auto view = camera.view();
    const auto projection = camera.projection(16.0f / 9.0f, bgfx::getCaps()->homogeneousDepth);
    const auto capture = [&](double time, bool visible) {
        std::optional<core::Image> image;
        render::Renderer::captureScene();
        for (int i = 0; i < 12 && !image; ++i) {
            renderer.value()->beginFrame(0x000000ff);
            bgfx::setViewTransform(render::kWorldView, glm::value_ptr(view), glm::value_ptr(projection));
            fx.value()->draw(camera, fires, time, {false, visible});
            render::Renderer::endFrame();
            image = render::Renderer::takeScene();
        }
        REQUIRE(image.has_value());
        // The view is level and the cylinder of the flame ends at z = 56.
        // Only particles can reach the upper half of this picture.
        auto pixels = std::move(image->pixels());
        pixels.resize(pixels.size() / 2);
        return pixels;
    };
    const auto lit = [](core::Rgba8 p) { return p.r > 0 || p.g > 0 || p.b > 0; };
    const auto first = capture(1.25, true);
    CHECK(std::ranges::any_of(first, lit));
    CHECK(first == capture(1.25, true));
    CHECK(first != capture(1.63, true));
    CHECK(std::ranges::none_of(capture(1.25, false), lit));
}
#endif

TEST_CASE("render: a side of a fire's shadows sees a little more than its 90 degrees") {
    const float margin = 2.0f * 8.0f / static_cast<float>(FireShadows::kSide);
    CHECK(fireShadowSideAngle() == doctest::Approx(2.0f * std::atan(1.0f + margin)));
}

TEST_CASE("render: fireShadowPlace finds a point where its side of the cube was drawn") {
    // Points round the fire on every side, near its edges and corners too.
    constexpr std::array<Vec3, 12> kSeen{{{100, 3, -7},
                                          {-50, 20, 30},
                                          {5, 80, -60},
                                          {-9, -70, 69},
                                          {40, -30, 90},
                                          {-35, 10, -36},
                                          {64, 63.5f, 0.5f},
                                          {-1, 1, 1.01f},
                                          {300, -299, 298},
                                          {0.2f, -0.3f, -0.9f},
                                          {-12, 11.9f, -2},
                                          {7, -2, -6.99f}}};
    for (const bool fromBottom : {false, true}) {
        for (const std::size_t fire : {std::size_t{0}, std::size_t{5}, kShadowedFires - 1}) {
            for (const Vec3& seen : kSeen) {
                CAPTURE(seen.x);
                CAPTURE(seen.y);
                CAPTURE(seen.z);
                const auto place = fireShadowPlace(fire, seen, fromBottom);
                const Vec3 size = glm::abs(seen);
                const float most = std::max({size.x, size.y, size.z});
                // The side of the largest coordinate: +x, -x, +y, -y, +z, -z.
                const std::size_t axis = size.x == most ? 0 : (size.y == most ? 1 : 2);
                CHECK(place.side == (2 * axis) + (seen[static_cast<int>(axis)] >= 0.0f ? 0 : 1));
                const Vec2 drawn = drawnAt(fire, place.side, seen, fromBottom);
                CHECK(place.at.x == doctest::Approx(drawn.x).epsilon(1e-5));
                CHECK(place.at.y == doctest::Approx(drawn.y).epsilon(1e-5));
            }
        }
    }
}

TEST_CASE("render: fireShadowSides names every side a box can be seen from, and few others") {
    const auto sides = [](Vec3 low, Vec3 high, float reach = 1000.0f) {
        return static_cast<int>(fireShadowSides(low, high, reach));
    };
    // Straight ahead along each axis: +x, -x, +y, -y, +z, -z.
    CHECK(sides({90, -5, -5}, {110, 5, 5}) == 0b000001);
    CHECK(sides({-110, -5, -5}, {-90, 5, 5}) == 0b000010);
    CHECK(sides({-5, 90, -5}, {5, 110, 5}) == 0b000100);
    CHECK(sides({-5, -110, -5}, {5, -90, 5}) == 0b001000);
    CHECK(sides({-5, -5, 90}, {5, 5, 110}) == 0b010000);
    CHECK(sides({-5, -5, -110}, {5, 5, -90}) == 0b100000);
    // Across an edge of the cube, round the fire, and out of its reach.
    CHECK(sides({80, 80, -5}, {120, 120, 5}) == 0b000101);
    CHECK(sides({-50, -50, -50}, {50, 50, 50}) == kAllFireSides);
    CHECK(sides({90, -5, -5}, {110, 5, 5}, 80.0f) == 0);

    // No corner of a box, nor its middle, may lie on a side that is left out.
    const std::array<float, 7> steps{-210, -95, -31, 4, 47, 102, 190};
    const std::array<Vec3, 3> sizes{{{12, 12, 12}, {140, 9, 30}, {25, 60, 200}}};
    for (const Vec3& size : sizes) {
        for (const float x : steps) {
            for (const float y : steps) {
                for (const float z : steps) {
                    const Vec3 low(x, y, z);
                    const auto seen = fireShadowSides(low, low + size, 1000.0f);
                    for (int corner = 0; corner < 9; ++corner) {
                        Vec3 share(0.5f);
                        for (int axis = 0; corner < 8 && axis < 3; ++axis) {
                            share[axis] = static_cast<float>((corner >> axis) & 1);
                        }
                        const auto side = fireShadowPlace(0, low + size * share, false).side;
                        if (((seen >> side) & 1u) == 0) {
                            FAIL("Side " << side << " misses a box at " << x << ", " << y << ", " << z);
                        }
                    }
                }
            }
        }
    }
}

namespace {

FireLight lamp(std::size_t id, Vec3 position, float radius) {
    FireLight light;
    light.position = position;
    light.radius = radius;
    light.id = id;
    return light;
}

// Four lights of a room.
std::vector<FireLight> roomLights() {
    std::vector<FireLight> lights;
    for (std::size_t i = 1; i <= 4; ++i) {
        lights.push_back(lamp(i, Vec3(100.0f * static_cast<float>(i), 0.0f, 90.0f), 300.0f));
    }
    return lights;
}

// A frame of `plan`: how many squares it draws.
std::size_t frame(FireShadowPlan& plan, std::vector<FireLight>& lights,
                  const std::vector<FireCasters>& casters, mm6r::u64 world = 1) {
    plan.settle(lights, world);
    plan.mark(casters);
    return plan.dueSides();
}

} // namespace

TEST_CASE("render: the squares of a fire last while nothing round it moves") {
    FireShadowPlan plan;
    auto lights = roomLights();
    std::vector<FireCasters> casters(4);
    for (auto& caster : casters) {
        caster.add(kAllFireSides, 17);
    }
    CHECK(frame(plan, lights, casters) == 24);
    CHECK(frame(plan, lights, casters) == 0);

    // The party turns round: the lights come in another order, some are out of
    // sight for a while. Each finds its own row again.
    std::array<std::size_t, 5> rows{};
    for (std::size_t i = 0; i < 4; ++i) {
        rows[lights[i].id] = plan.row(i);
    }
    std::ranges::reverse(lights);
    CHECK(frame(plan, lights, casters) == 0);
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(plan.row(i) == rows[lights[i].id]);
    }
    std::vector<FireLight> few{lights[1]};
    CHECK(frame(plan, few, casters) == 0);
    CHECK(plan.count() == 1);
    CHECK(frame(plan, lights, casters) == 0);

    // Only its colour may change for nothing. It keeps the place and the reach
    // its shadows were seen with.
    const auto stood = lights[2];
    lights[2].position.x += 0.4f;
    lights[2].radius *= 1.02f;
    lights[2].colour = Vec3(0.3f);
    CHECK(frame(plan, lights, casters) == 0);
    CHECK(lights[2].position == stood.position);
    CHECK(lights[2].radius == stood.radius);
    CHECK(lights[2].colour == Vec3(0.3f));

    SUBCASE("A flame that sways farther is drawn again where it is now") {
        lights[2].position.x += 2.0f;
        const auto moved = lights[2].position;
        CHECK(frame(plan, lights, casters) == 6);
        for (std::size_t side = 0; side < kFireShadowSides; ++side) {
            CHECK(plan.due(2, side));
            CHECK_FALSE(plan.due(1, side));
        }
        CHECK(lights[2].position == moved);
        CHECK(frame(plan, lights, casters) == 0);
    }
    SUBCASE("So is one that reaches much farther than before") {
        lights[2].radius *= 1.3f;
        CHECK(frame(plan, lights, casters) == 6);
    }
    SUBCASE("Another map leaves nothing of this one") {
        CHECK(frame(plan, lights, casters, 2) == 24);
        CHECK(frame(plan, lights, casters, 1) == 24);
    }
    SUBCASE("Told to forget, it draws everything") {
        plan.forget();
        CHECK(frame(plan, lights, casters) == 24);
    }
}

TEST_CASE("render: someone who moves is drawn only where a fire sees them") {
    FireShadowPlan plan;
    auto lights = roomLights();
    const auto with = [](mm6r::u8 sides, mm6r::u64 place, mm6r::u64 pose = 0) {
        std::vector<FireCasters> casters(4);
        for (auto& caster : casters) {
            caster.add(kAllFireSides, 17);
        }
        casters[1].add(sides, place, pose);
        return casters;
    };
    frame(plan, lights, with(0, 0));
    // They come in, on two sides of the second fire.
    CHECK(frame(plan, lights, with(0b000011, 5)) == 2);
    CHECK(plan.due(1, 0));
    CHECK(plan.due(1, 1));
    CHECK(frame(plan, lights, with(0b000011, 5)) == 0);
    // They step from the second side to the third: both change, the first too.
    CHECK(frame(plan, lights, with(0b000101, 6)) == 3);
    CHECK(frame(plan, lights, with(0b000101, 6)) == 0);
    // And leave.
    CHECK(frame(plan, lights, with(0, 0)) == 2);
    CHECK(frame(plan, lights, with(0, 0)) == 0);

    // Somebody who breathes on the spot is drawn every third frame.
    frame(plan, lights, with(0b000001, 7, 1));
    std::size_t drawn = 0;
    for (mm6r::u64 i = 0; i < 12; ++i) {
        const auto sides = frame(plan, lights, with(0b000001, 7, 2 + i));
        CHECK(sides <= 1);
        drawn += sides;
    }
    CHECK(drawn == 4);
}

TEST_CASE("render: the order of what stands round a fire does not count, what it is does") {
    FireCasters one, other;
    one.add(0b000011, 5);
    one.add(0b000001, 6, 9);
    other.add(0b000001, 6, 9);
    other.add(0b000011, 5);
    CHECK(one == other);
    other.add(0b000001, 6, 9);
    CHECK_FALSE(one == other);
    FireCasters posed;
    posed.add(0b000011, 5);
    posed.add(0b000001, 6, 10);
    CHECK(posed.placed == one.placed);
    CHECK_FALSE(posed.posed == one.posed);
}

TEST_CASE("render: of many swaying fires a few are drawn a frame, each in its turn") {
    FireShadowPlan plan;
    std::vector<FireLight> lights(12);
    const std::vector<FireCasters> casters(12);
    const auto sway = [&](float by) {
        for (std::size_t i = 0; i < lights.size(); ++i) {
            lights[i] = lamp(i + 1, Vec3(100.0f * static_cast<float>(i), by, 0.0f), 200.0f);
        }
    };
    sway(0.0f);
    CHECK(frame(plan, lights, casters) == 72);
    std::array<int, 12> turns{};
    for (int i = 1; i <= 6; ++i) {
        sway(3.0f * static_cast<float>(i));
        CHECK(frame(plan, lights, casters) == FireShadowPlan::kSwaying * kFireShadowSides);
        for (std::size_t fire = 0; fire < lights.size(); ++fire) {
            turns[fire] += plan.due(fire, 0);
            // Light and shadow stay together, drawn or not.
            CHECK((lights[fire].position.y == 3.0f * static_cast<float>(i)) == plan.due(fire, 0));
        }
    }
    CHECK(std::ranges::all_of(turns, [](int count) { return count == 2; }));
    // One that leaps is no flame in a draught. It does not wait.
    sway(18.0f + 2.0f * FireShadowPlan::kJump);
    CHECK(frame(plan, lights, casters) == 72);
}

TEST_CASE("render: a passing fireball takes the place of no lamp") {
    FireShadowPlan plan;
    auto lights = roomLights();
    const std::vector<FireCasters> casters(kShadowedFires);
    frame(plan, lights, casters);
    // Without an id nothing tells it from another: it is drawn every frame.
    lights.push_back(lamp(0, Vec3(0.0f), 250.0f));
    for (int i = 0; i < 3; ++i) {
        CHECK(frame(plan, lights, casters) == 6);
        CHECK(plan.due(4, 0));
    }
    lights.pop_back();
    CHECK(frame(plan, lights, casters) == 0);

    // A street of them: those that were passed longest ago make room.
    for (std::size_t start = 5; start < 29; start += 8) {
        std::vector<FireLight> next(8);
        for (std::size_t i = 0; i < next.size(); ++i) {
            next[i] = lamp(start + i, Vec3(50.0f * static_cast<float>(start + i)), 200.0f);
        }
        CHECK(frame(plan, next, casters) == 48);
        CHECK(frame(plan, next, casters) == 0);
        std::array<bool, kShadowedFires> taken{};
        for (std::size_t i = 0; i < next.size(); ++i) {
            CHECK_FALSE(taken.at(plan.row(i)));
            taken.at(plan.row(i)) = true;
        }
    }
    CHECK(frame(plan, lights, casters) == 24);
}
