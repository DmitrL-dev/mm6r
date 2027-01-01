#include "mm6r/assets/sprite_volume.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace {

using namespace mm6r;

core::Image rectangle(u32 width, u32 height) {
    core::Image image(width, height);
    std::ranges::fill(image.pixels(), core::Rgba8{45, 115, 36, 255});
    return image;
}

Vec3 extent(const assets::ModelPart& mesh) {
    REQUIRE_FALSE(mesh.indices.empty());
    REQUIRE(mesh.indices.size() % 3 == 0);
    REQUIRE(mesh.positions.size() == mesh.normals.size());
    REQUIRE(mesh.positions.size() == mesh.uvs.size());
    REQUIRE_FALSE(mesh.picture.empty());
    REQUIRE(*std::ranges::max_element(mesh.indices) < mesh.positions.size());
    Vec3 low(1e6f);
    Vec3 high(-1e6f);
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const auto p = mesh.positions[i];
        const auto uv = mesh.uvs[i];
        REQUIRE(std::isfinite(p.x + p.y + p.z));
        REQUIRE(glm::length(mesh.normals[i]) == doctest::Approx(1.0f).epsilon(0.002));
        REQUIRE((uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1));
        for (int a = 0; a < 3; ++a) {
            low[a] = std::min(low[a], p[a]);
            high[a] = std::max(high[a], p[a]);
        }
    }
    CHECK(low.z == doctest::Approx(0.0f).epsilon(0.01));
    return high - low;
}

TEST_CASE("Volume: casks keep a round belly, projecting hoops and a recessed lid") {
    CHECK(assets::caskVolume({}).indices.empty());
    CHECK(assets::caskVolume(core::Image(64, 96)).indices.empty());
    const auto mesh = assets::caskVolume(rectangle(64, 96));
    const auto size = extent(mesh);
    CHECK(size.x == doctest::Approx(64).epsilon(0.05));
    CHECK(size.y == doctest::Approx(size.x).epsilon(0.01));
    CHECK(size.z == doctest::Approx(96));
    float belly = 0, end = 0, hoop = 0;
    bool lid = false;
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const auto p = mesh.positions[i];
        const float r = glm::length(Vec2(p));
        if (p.z > 95)
            end = std::max(end, r);
        if (p.z > 28 && p.z < 41)
            belly = std::max(belly, r);
        if (p.z > 45 && p.z < 51)
            hoop = std::max(hoop, r);
        if (p.z > 90 && p.z < 95 && r < 1 && mesh.normals[i].z > 0.99f)
            lid = true;
    }
    CHECK(belly > end);
    CHECK(hoop > belly);
    CHECK(lid);
}

TEST_CASE("Volume: frontal and side silhouettes constrain different axes") {
    assets::SpriteViews views;
    views[0] = rectangle(24, 48);
    views[2] = rectangle(12, 48);
    const auto mesh = assets::spriteVolume(views);
    const auto size = extent(mesh);
    CHECK(size.x == doctest::Approx(12).epsilon(0.10));
    CHECK(size.y == doctest::Approx(24).epsilon(0.10));
    CHECK(size.z == doctest::Approx(48).epsilon(0.05));
    for (int axis = 0; axis < 3; ++axis) {
        for (const float sign : {-1.0f, 1.0f}) {
            CHECK(std::ranges::any_of(mesh.normals, [=](Vec3 n) { return n[axis] * sign > 0.8f; }));
        }
    }
}

TEST_CASE("Volume: fine actor poses retain narrow silhouette detail and a grounded base") {
    assets::SpriteViews views;
    views[0] = rectangle(66, 130);
    views[2] = rectangle(45, 130);
    const auto mesh = assets::spriteVolume(views);
    const auto size = extent(mesh);
    CHECK(size.z == doctest::Approx(130).epsilon(0.02));
    CHECK(std::ranges::any_of(mesh.positions, [](Vec3 p) { return p.z > 0.5f && p.z < 2.9f; }));
    CHECK(mesh.indices.size() < 60000);
}

TEST_CASE("Volume: a single view has depth and an opening stays open") {
    assets::SpriteViews views;
    views[0] = rectangle(32, 32);
    for (u32 x = 10; x < 22; ++x) {
        for (u32 y = 10; y < 22; ++y) {
            views[0].at(x, y).a = 0;
        }
    }
    const auto mesh = assets::spriteVolume(views);
    CHECK(extent(mesh).x > 2.0f);
    CHECK_FALSE(std::ranges::any_of(
        mesh.positions, [](Vec3 v) { return std::abs(v.y) < 3.0f && std::abs(v.z - 16.0f) < 3.0f; }));
}

TEST_CASE("Volume: the dark outline of a single image is not stretched over the flanks") {
    assets::SpriteViews views;
    views[0] = rectangle(32, 48);
    for (u32 y = 0; y < 48; ++y) {
        views[0].at(0, y) = views[0].at(31, y) = {0, 0, 0, 255};
    }
    const auto mesh = assets::spriteVolume(views);
    std::size_t sides = 0;
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        if (std::abs(mesh.normals[i].y) > 0.98f && std::abs(mesh.positions[i].x) < 2 &&
            std::abs(mesh.positions[i].z - 24) < 5) {
            CHECK(std::abs(mesh.uvs[i].x - 0.5f) < 0.15f);
            ++sides;
        }
    }
    CHECK(sides > 0);
}

TEST_CASE("Volume: incomplete frames fall back without making a solid box") {
    assets::SpriteViews views;
    CHECK(assets::spriteVolume(views).indices.empty());
    views[0] = core::Image(10, 10);
    CHECK(assets::spriteVolume(views).indices.empty());
    CHECK(assets::plantVolume(views[0], assets::Plant::Tree).indices.empty());
    views[0] = rectangle(14, 20);
    views[2] = core::Image(10, 10);
    views[4] = core::Image(12, 20);
    const auto mesh = assets::spriteVolume(views);
    REQUIRE_FALSE(mesh.indices.empty());
    CHECK(std::ranges::all_of(mesh.uvs, [&](auto uv) { return uv.x * mesh.picture.width() < 14; }));
}

TEST_CASE("Volume: plant geometry is repeatable and occupies all three axes") {
    const auto image = rectangle(80, 120);
    for (const auto kind : {assets::Plant::Tree, assets::Plant::Flowers, assets::Plant::Cactus}) {
        const auto mesh = assets::plantVolume(image, kind);
        const auto size = extent(mesh);
        CHECK(size.x > 35.0f);
        CHECK(size.y > 35.0f);
        CHECK(size.z == doctest::Approx(120).epsilon(0.10));
        if (kind == assets::Plant::Cactus) {
            CHECK(std::ranges::none_of(mesh.uvs, [](Vec2 uv) { return uv.x >= 0.6f; }));
        }
        CHECK(mesh.positions == assets::plantVolume(image, kind).positions);
        if (kind == assets::Plant::Flowers) {
            // The four plants of a kind differ in their stems and strain.
            for (u32 variant = 1; variant < 4; ++variant) {
                const auto other = assets::plantVolume(image, kind, variant);
                CHECK(other.positions != mesh.positions);
                CHECK(other.picture.pixels() != mesh.picture.pixels());
                CHECK(extent(other).z == doctest::Approx(120).epsilon(0.10));
                CHECK(other.indices.size() < 30000);
            }
        }
        if (kind == assets::Plant::Tree) {
            const auto second = assets::plantVolume(image, kind, 1);
            CHECK(mesh.positions != second.positions);
            CHECK(second.positions == assets::plantVolume(image, kind, 1).positions);
            CHECK(std::ranges::any_of(mesh.picture.pixels(), [](const auto& p) { return p.a == 0; }));
            CHECK(mesh.indices.size() < 48000);
            const auto low = assets::plantVolume(image, kind, 0, true);
            const auto farSize = extent(low);
            CHECK(low.indices.size() < mesh.indices.size() / 3);
            for (int i = 0; i < 3; ++i) {
                CHECK(farSize[i] == doctest::Approx(size[i]).epsilon(0.15));
            }
        }
        // Leaf tips inserted between the rings of a crown must not be
        // stitched into its surface. Each triangle uses one material.
        const auto material = [&](std::size_t i) {
            return static_cast<int>(mesh.uvs[mesh.indices[i]].x * 5);
        };
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            REQUIRE(material(i) == material(i + 1));
            REQUIRE(material(i) == material(i + 2));
        }
    }
}

void checkTreeRoots(const assets::ModelPart& close, const assets::ModelPart& far) {
    const auto roots = [](const assets::ModelPart& mesh) {
        std::vector<Vec2> toes;
        float narrowest = 80;
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            const auto p = mesh.positions[i];
            if (p.z > 0.001f || mesh.uvs[i].x >= 0.2f)
                continue;
            const float radius = glm::length(Vec2(p));
            narrowest = std::min(narrowest, radius);
            // On the 80-wide tree, count ground contacts beyond two trunk radii.
            // The first and last vertices coincide at the bark texture seam.
            if (radius > 6.4f && std::ranges::find(toes, Vec2(p)) == toes.end())
                toes.emplace_back(p);
        }
        CHECK(narrowest < 5);
        CHECK(toes.size() >= 4u);
        return toes;
    };
    const auto high = roots(close);
    const auto low = roots(far);
    REQUIRE(low.size() == high.size());
    for (const auto p : high)
        CHECK(std::ranges::any_of(low, [p](Vec2 q) { return glm::length(p - q) < 0.001f; }));
}

TEST_CASE("Volume: leafy tips use the cutout and distant sprays stay on the same branches") {
    const auto midribs = [](const assets::ModelPart& mesh) {
        std::vector<Vec3> points;
        for (std::size_t i = 0; i < mesh.uvs.size(); ++i) {
            const auto uv = mesh.uvs[i];
            // A tree has only bark and the masked spray, including the tips.
            if (uv.x >= 0.4f)
                FAIL("Solid leaf tip outside the foliage mask");
            if (std::abs(uv.x - 0.3f) < 0.0001f && std::abs(uv.y - 0.5f) < 0.0001f)
                points.push_back(mesh.positions[i]);
        }
        return points;
    };
    auto image = rectangle(80, 120);
    for (u32 variant = 0; variant < 4; ++variant) {
        CAPTURE(variant);
        if (variant == 2)
            std::ranges::fill(image.pixels(), core::Rgba8{210, 222, 236, 255});
        const auto close = assets::plantVolume(image, assets::Plant::Tree, variant);
        const auto far = assets::plantVolume(image, assets::Plant::Tree, variant, true);
        CHECK(close.indices.size() <= 3u * 12424u);
        CHECK(far.indices.size() <= 3u * 2064u);
        checkTreeRoots(close, far);
        const auto high = midribs(close);
        const auto low = midribs(far);
        REQUIRE(high.size() == 40u * 19u);
        REQUIRE(low.size() == 40u * 9u);
        for (Vec3 p : low) {
            // A small vertical difference remains when fitting each mesh to the painted height.
            if (!std::ranges::any_of(high, [p](Vec3 q) {
                    return glm::length(Vec2(p - q)) < 0.001f && std::abs(p.z - q.z) < 2.4f;
                }))
                FAIL("Distant spray moved off the full crown");
        }
    }
}

TEST_CASE("Volume: tree crowns follow the painted canopy and keep their folds at both distances") {
    const auto tree = [](std::array<int, 5> widths, bool bare = false) {
        auto image = rectangle(80, 120);
        for (u32 y = 0; y < image.height(); ++y) {
            for (u32 x = 0; x < image.width(); ++x) {
                const int span = widths[y / 24];
                const int d = std::abs(2 * static_cast<int>(x) - 79);
                if (d > span || (bare && d < span - 2 && d > 6 && (x + y) % 5 != 0))
                    image.at(x, y).a = 0;
            }
        }
        return image;
    };
    struct Crown {
        int vertices = 0;
        float height = 0;
        float limb = 0;
    };
    const auto inspect = [](const core::Image& image, bool distant) {
        const auto mesh = assets::plantVolume(image, assets::Plant::Tree, 0, distant);
        CHECK(mesh.indices.size() <= 3u * (distant ? 2184u : 12424u));
        REQUIRE(mesh.positions.size() == mesh.normals.size());
        REQUIRE(mesh.positions.size() == mesh.uvs.size());
        CHECK(std::ranges::all_of(mesh.normals,
                                  [](Vec3 n) { return std::abs(glm::length(n) - 1.0f) < 0.002f; }));
        const auto foliage = [&](u32 i) { return mesh.uvs[i].x > 0.2f && mesh.uvs[i].x < 0.4f; };
        Crown crown;
        for (u32 i = 0; i < mesh.positions.size(); ++i) {
            if (foliage(i)) {
                ++crown.vertices;
                crown.height += mesh.positions[i].z;
            } else if (mesh.uvs[i].x < 0.2f && mesh.positions[i].z > 60) {
                crown.limb = std::max(crown.limb, glm::length(Vec2(mesh.positions[i])));
            }
        }
        if (crown.vertices)
            crown.height /= static_cast<float>(crown.vertices);
        int flat = 0;
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
            const auto a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
            if (foliage(a) && mesh.normals[a] == mesh.normals[b] && mesh.normals[a] == mesh.normals[c])
                ++flat;
        }
        CHECK(flat == 0);
        return crown;
    };
    for (const bool distant : {false, true}) {
        const auto high = inspect(tree({44, 76, 66, 16, 6}), distant);
        const auto low = inspect(tree({14, 28, 48, 72, 44}), distant);
        const auto bare = inspect(tree({44, 76, 66, 16, 6}, true), distant);
        CHECK(high.height > low.height + 10);
        CHECK(bare.vertices < high.vertices / 2);
        CHECK(bare.limb > 20);
    }
}

} // namespace
