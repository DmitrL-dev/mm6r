#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/sprite_volume.h"
#include "mm6r/assets/water_sprites.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/data_path.h"

using mm6r::assets::standInWater;
using mm6r::assets::surfLine;
using mm6r::assets::withoutSurf;
using mm6r::core::Image;
using mm6r::core::Rgba8;

namespace {

constexpr Rgba8 kRock{.r = 120, .g = 90, .b = 60, .a = 255};

// A rock 10 by 8 in its frame `frame`: still rock in rows 0 to 5 (4 wide,
// then 8 wide in row 5), surf changing from frame to frame at the two ends
// of row 5 and all across rows 6 and 7.
Image seaRock(int frame) {
    Image image(10, 8);
    const auto surf = Rgba8{.r = 20, .g = 60, .b = static_cast<mm6r::u8>(150 + (frame * 30)), .a = 255};
    for (mm6r::u32 y = 0; y < 5; ++y) {
        for (mm6r::u32 x = 3; x < 7; ++x) {
            image.at(x, y) = kRock;
        }
    }
    for (mm6r::u32 x = 1; x < 9; ++x) {
        image.at(x, 5) = kRock;
    }
    image.at(0, 5) = surf;
    image.at(9, 5) = surf;
    for (mm6r::u32 y = 6; y < 8; ++y) {
        for (mm6r::u32 x = 0; x < 10; ++x) {
            image.at(x, y) = surf;
        }
    }
    return image;
}

} // namespace

TEST_CASE("surfLine: where the surf, the only thing changing, takes half a row") {
    const std::vector<Image> frames{seaRock(0), seaRock(1), seaRock(2)};
    REQUIRE(surfLine(frames).has_value());
    CHECK(*surfLine(frames) == 6);

    // Changing all over (a flame, a buoy bobbing): none.
    std::vector<Image> flicker{seaRock(0), seaRock(1)};
    for (mm6r::u32 y = 0; y < 5; ++y) {
        flicker[1].at(4, y) = Rgba8{.r = 255, .g = 200, .b = 0, .a = 255};
        flicker[1].at(5, y) = Rgba8{.r = 255, .g = 200, .b = 0, .a = 255};
    }
    CHECK_FALSE(surfLine(flicker).has_value());

    // One picture, or pictures alike: no surf.
    CHECK_FALSE(surfLine(std::vector<Image>{seaRock(0)}).has_value());
    CHECK_FALSE(surfLine(std::vector<Image>{seaRock(1), seaRock(1)}).has_value());
}

TEST_CASE("withoutSurf: what changes is let through, the rock kept") {
    const std::vector<Image> frames{seaRock(0), seaRock(1), seaRock(2)};
    const Image rock = withoutSurf(frames[1], frames);
    CHECK(rock.at(4, 2) == kRock);
    CHECK(rock.at(1, 5) == kRock);
    CHECK(rock.at(0, 5).a == 0);
    CHECK(rock.at(5, 7).a == 0);
}

TEST_CASE("standInWater: a sea rock sunk to its surf, a ship or a buoy to its keel") {
    const std::vector<Image> frames{seaRock(0), seaRock(1), seaRock(2)};
    const auto rock = standInWater(frames, 2.0f);
    REQUIRE(rock.has_value());
    CHECK(rock->surf);
    CHECK(rock->sink == doctest::Approx(4.0f)); // rows 6 and 7, 2 units each
    // Row 6 is all surf: the rock at the water is row 5's, 8 wide.
    CHECK(rock->radius == doctest::Approx(8.0f));

    Image still(4, 8);
    for (auto& pixel : still.pixels()) {
        pixel = kRock;
    }
    // Upright to the bottom: nothing to sink.
    const auto box = standInWater(std::vector<Image>{still, still}, 3.0f);
    REQUIRE(box.has_value());
    CHECK_FALSE(box->surf);
    CHECK(box->sink == doctest::Approx(0.0f));
    CHECK(box->radius == doctest::Approx(0.0f));
    // A hull 10 wide, rounded in its last three rows (8, 6, 2 wide): the
    // rows under row 6, where it stops narrowing fast, go under.
    Image hull(10, 8);
    for (mm6r::u32 y = 0; y < 8; ++y) {
        const mm6r::u32 from = y < 5 ? 0 : (y == 5 ? 1 : (y == 6 ? 2 : 4));
        for (mm6r::u32 x = from; x < 10 - from; ++x) {
            hull.at(x, y) = kRock;
        }
    }
    REQUIRE(mm6r::assets::keelLine(hull).has_value());
    CHECK(*mm6r::assets::keelLine(hull) == 6);
    const auto ship = standInWater(std::vector<Image>{hull}, 3.0f);
    REQUIRE(ship.has_value());
    CHECK(ship->sink == doctest::Approx(3.0f)); // row 7, 3 units
    CHECK_FALSE(mm6r::assets::keelLine(Image(4, 4)).has_value());

    std::vector<Image> bobbing{still, still};
    bobbing[1].at(0, 0).a = 0;
    bobbing[1].at(3, 7).a = 0;
    bobbing[1].at(1, 3) = Rgba8{.r = 1, .g = 2, .b = 3, .a = 255};
    bobbing[1].at(2, 4) = Rgba8{.r = 1, .g = 2, .b = 3, .a = 255};
    for (mm6r::u32 x = 0; x < 4; ++x) {
        bobbing[1].at(x, 1) = Rgba8{.r = 9, .g = 9, .b = 9, .a = 255};
    }
    const auto bob = standInWater(bobbing, 1.0f); // sunk to its keel, no surf
    REQUIRE(bob.has_value());
    CHECK_FALSE(bob->surf);
    CHECK_FALSE(standInWater(std::vector<Image>{}, 1.0f).has_value());
}

TEST_CASE("standInWater: the sea rocks of the data sink to their surf, a ship and a buoy to their keels" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    // The pictures of the first group whose first picture's name begins so
    // (any letter case).
    const auto lower = [](std::string_view text) {
        std::string out(text);
        std::ranges::transform(out, out.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    };
    const auto pictures = [&](std::string_view begins) {
        const auto& table = catalog.value().frames();
        const auto all = table.frames();
        std::vector<Image> images;
        float scale = 1.0f;
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (!all[i].first() || !lower(all[i].sprite).starts_with(lower(begins))) {
                continue;
            }
            for (const auto& frame : table.group(i)) {
                scale = static_cast<float>(frame.scale) / 65536.0f;
                if (auto image = catalog.value().sprite(frame.view(0).sprite, frame.paletteId)) {
                    images.push_back(std::move(image).value());
                }
            }
            break;
        }
        return std::pair(std::move(images), scale);
    };
    for (const std::string_view rock : {"SeaRkA", "SeaRkB"}) {
        const auto [images, scale] = pictures(rock);
        REQUIRE(images.size() > 1);
        const auto in = standInWater(images, scale);
        REQUIRE(in.has_value());
        CHECK(in->surf);
        // A quarter to a third of the picture under the water.
        const float height = static_cast<float>(images.front().height()) * scale;
        CHECK(in->sink > 0.2f * height);
        CHECK(in->sink < 0.35f * height);
        CHECK(in->radius > 0.2f * static_cast<float>(images.front().width()) * scale);
    }
    for (const std::string_view moving : {"bouy", "Brnrock"}) {
        const auto [images, scale] = pictures(moving);
        REQUIRE(images.size() > 1);
        CHECK_FALSE(surfLine(images).has_value());
    }
    // A ship and a buoy sink by their rounded bottom alone: a few rows.
    for (const std::string_view afloat : {"shp", "bouy"}) {
        const auto [images, scale] = pictures(afloat);
        REQUIRE_FALSE(images.empty());
        const auto in = standInWater(images, scale);
        REQUIRE(in.has_value());
        CHECK_FALSE(in->surf);
        CHECK(in->sink > 0.0f);
        CHECK(in->sink <= 8.0f * scale);
    }
}

TEST_CASE("withFallingWater and fallRadius: what changes in a fountain's pictures is its water") {
    const std::vector<Image> frames{seaRock(0), seaRock(1), seaRock(2)};
    const Image fountain = mm6r::assets::withFallingWater(frames[2], frames);
    CHECK(fountain.at(4, 2) == kRock);
    CHECK(fountain.at(0, 6).a == mm6r::assets::kFallingWaterAlpha);
    CHECK(fountain.at(0, 6).b == frames[2].at(0, 6).b);
    // The lowest row changes all across, 10 wide: 5 pixels of 1.5 units.
    REQUIRE(mm6r::assets::fallRadius(frames, 1.5f).has_value());
    CHECK(*mm6r::assets::fallRadius(frames, 1.5f) == doctest::Approx(7.5f));
    CHECK_FALSE(mm6r::assets::fallRadius(std::vector<Image>{frames[0], frames[0]}, 1.0f).has_value());
}

TEST_CASE("Fountain: four independent contacts match the cut of the streams at the pool surface") {
    using namespace mm6r;
    const Vec2 centre(-9728, -7168);
    // Neither the height in pixels nor the map's units per pixel fix the fall radius.
    for (const auto size : {Vec3(266, 76, 1), Vec3(130, 56, 2.25f), Vec3(400, 114, .5f)}) {
        const auto jets = assets::fountainVolume(size.x, size.y).streams;
        for (const float yaw : {0.f, -.74f, 4.712389f}) {
            const auto hits = assets::fountainImpacts(centre, yaw, size.y * size.z);
            std::array<int, 4> cuts{};
            float worst = 0;
            const Vec2 x(std::cos(yaw), std::sin(yaw)), y(-x.y, x.x);
            // Intersect triangle edges, independently of the sweep's topology.
            for (std::size_t i = 0; i < jets.indices.size(); ++i) {
                const auto a = jets.positions[jets.indices[i]];
                const auto b = jets.positions[jets.indices[i % 3 == 2 ? i - 2 : i + 1]];
                if (a.z > 0 || b.z <= 0)
                    continue;
                const auto p = a + (b - a) * (a.z / (a.z - b.z));
                const Vec2 at = centre + size.z * (x * p.x + y * p.y);
                const auto distance = [&](Vec4 hit) { return glm::length(at - Vec2(hit)); };
                const auto nearest = std::ranges::min_element(hits, {}, distance);
                ++cuts[static_cast<std::size_t>(nearest - hits.begin())];
                REQUIRE(nearest->z > 0);
                worst = std::max(worst, std::abs(distance(*nearest) / nearest->z - 1));
            }
            CHECK(std::ranges::all_of(cuts, [](int count) { return count >= 6; }));
            CHECK(worst < .04f);
        }
    }
}

TEST_CASE("Fountain: the casting stands in the pool and separate arcs reach the original radius") {
    using namespace mm6r;
    CHECK(assets::fountainVolume(0, 76).sculpture.positions.empty());
    CHECK(assets::fountainVolume(266, 0).streams.positions.empty());
    for (const float scale : {1.f, .5f}) {
        const auto model = assets::fountainVolume(266 * scale, 76 * scale);
        const auto& solid = model.sculpture;
        const auto& water = model.streams;
        CHECK(solid.indices.size() + water.indices.size() <= 3u * 4096u);
        for (const auto* mesh : {&solid, &water}) {
            REQUIRE_FALSE(mesh->indices.empty());
            REQUIRE(mesh->positions.size() == mesh->normals.size());
            REQUIRE(mesh->positions.size() == mesh->uvs.size());
            CHECK(*std::ranges::max_element(mesh->indices) < mesh->positions.size());
            CHECK(std::ranges::all_of(mesh->normals,
                                      [](Vec3 n) { return std::abs(glm::length(n) - 1.f) < .002f; }));
            CHECK(std::ranges::all_of(mesh->uvs,
                                      [](Vec2 uv) { return uv.x > 0 && uv.x < 1 && uv.y > 0 && uv.y < 1; }));
        }
        CHECK(std::ranges::all_of(water.picture.pixels(),
                                  [](auto p) { return p.a == assets::kFallingWaterAlpha; }));
        CHECK(std::ranges::all_of(solid.picture.pixels(), [](auto p) { return p.a == 255; }));
        float bottom = 1, top = 0, widest = 0;
        for (auto p : solid.positions) {
            p /= scale;
            bottom = std::min(bottom, p.z);
            top = std::max(top, p.z);
            widest = std::max(widest, glm::length(Vec2(p)));
        }
        CHECK(bottom < 0);
        CHECK(top > 228);
        CHECK(top < 266);
        CHECK(widest < 72);
        std::array<bool, 4> quadrants{};
        for (auto p : water.positions) {
            p /= scale;
            const float r = glm::length(Vec2(p));
            if (p.z < 0) {
                CHECK(std::abs(r - 76.f) < 4.f);
                quadrants[(p.x > 0 ? 1 : 0) + (p.y > 0 ? 2 : 0)] = true;
            }
            if (p.z > 40 && p.z < 115)
                CHECK(r > 50);
        }
        CHECK(std::ranges::all_of(quadrants, [](bool hit) { return hit; }));
    }
}
