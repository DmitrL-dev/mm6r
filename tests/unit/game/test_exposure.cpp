#include "mm6r/game/exposure.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>

namespace {
using namespace mm6r;
using namespace mm6r::game;

constexpr Vec3 eye{0, 0, 160};

TEST_CASE("Exposure: the ground, passers-by and a low bridge do not intercept falling rain") {
    Collider collider;
    CHECK(skyExposure(collider, eye, {}) == 1);
    const std::array<Vec3, 4> deck{Vec3{-500, -500, 80}, {500, -500, 80}, {500, 500, 80}, {-500, 500, 80}};
    collider.addFace(deck, {0, 0, 1});
    collider.addCylinder({0, 0, 0}, 100, 300);
    CHECK(skyExposure(collider, eye, {1, 1}) == 1);
    CHECK(skyExposure(collider, {0, 0, 20}, {1, 1}) == 0);
}

TEST_CASE("Exposure: a pitched roof shelters on either winding, including across a grid boundary") {
    const std::array<Vec3, 4> roof{Vec3{0, -512, 192}, {1024, -512, 448}, {1024, 512, 448}, {0, 512, 192}};
    for (const auto normal : {Vec3{-1, 0, 4}, Vec3{1, 0, -4}}) {
        Collider collider;
        collider.addFace(roof, normal);
        CHECK(skyExposure(collider, {512, 0, 160}, {-1, 0}) == 0);
        CHECK(skyExposure(collider, {512, 0, 470}, {}) == 1);
    }
}

TEST_CASE("Exposure: crossing the drip line is gradual and driven rain comes from upwind") {
    Collider collider;
    const std::array<Vec3, 4> roof{Vec3{-512, -512, 320}, {0, -512, 320}, {0, 512, 320}, {-512, 512, 320}};
    collider.addFace(roof, {0, 0, 1});
    const float calm = skyExposure(collider, eye, {});
    CHECK(std::abs(calm - .5f) < .06f);
    const float sheltered = skyExposure(collider, eye, {1, 0});
    CHECK(sheltered < calm - .1f);
    CHECK(skyExposure(collider, eye, {-1, 0}) > calm + .1f);
    CHECK(skyExposure(collider, eye, {10, 0}) == sheltered);
    CHECK(skyExposure(collider, eye, {.5f, 0}) == doctest::Approx(.5f * (sheltered + calm)));
    float previous = 0;
    for (int x = -160; x <= 160; x += 2) {
        const Vec3 at{static_cast<float>(x), 0, eye.z};
        const auto exposure = skyExposure(collider, at, {});
        CHECK(exposure >= previous);
        CHECK(exposure - previous <= .125f);
        previous = exposure;
    }
    CHECK(previous == 1);
}

TEST_CASE("Exposure: a wall screens slanting rain but leaves the zenith open") {
    Collider collider;
    const std::array<Vec3, 4> wall{Vec3{8, -512, 0}, {8, 512, 0}, {8, 512, 512}, {8, -512, 512}};
    collider.addFace(wall, {-1, 0, 0});
    const float calm = skyExposure(collider, eye, {});
    CHECK(calm > .5f);
    CHECK(calm < .75f);
    CHECK(skyExposure(collider, eye, {-1, 0}) < calm);
    CHECK(skyExposure(collider, eye, {1, 0}) > calm);
}

TEST_CASE("Exposure: a visible canopy can be passable while invisible collision faces let rain in") {
    data::OdmMap map;
    auto& model = map.models.emplace_back();
    model.vertices = {{{-512, -512, 300}}, {{512, -512, 300}}, {{512, 512, 300}}, {{-512, 512, 300}}};
    auto& face = model.faces.emplace_back();
    face.vertices = {0, 1, 2, 3};
    face.normal = {0, 0, 65536};
    face.texture = "linen";
    face.attributes = data::OdmFace::kInvisible;
    CHECK(skyExposure(shelterCollider(map), eye, {}) == 1);
    face.attributes = data::OdmFace::kUntouchable;
    CHECK(skyExposure(shelterCollider(map), eye, {}) == 0);
    face.attributes |= data::OdmFace::kInvisible;
    CHECK(skyExposure(shelterCollider(map), eye, {}) == 1);
    face.attributes = 0;
    CHECK(skyExposure(shelterCollider(map), eye, {}) == 0);
    face.texture.clear();
    CHECK(skyExposure(shelterCollider(map), eye, {}) == 1);
    face.texture = "canvas";
    face.vertices.push_back(99);
    CHECK(skyExposure(shelterCollider(map), eye, {}) == 1);
}
TEST_CASE("Exposure: a folded roof shelters along the triangles drawn by the outdoor mesh") {
    data::OdmMap map;
    auto& model = map.models.emplace_back();
    model.vertices = {{{-512, -512, 320}}, {{512, -512, 320}}, {{512, 512, 320}}, {{-512, 512, 640}}};
    auto& face = model.faces.emplace_back();
    face.vertices = {0, 1, 2, 3};
    face.normal = {0, 0, 65536};
    face.texture = "slate";
    const auto shelter = shelterCollider(map);
    // The last triangle rises above the plane of the first. It crosses
    // (-256, 256) at 480, while the stored face normal implies a flat roof.
    CHECK_FALSE(shelter.clear({-256, 256, 470}, {-256, 256, 490}));
    CHECK(shelter.clear({-256, 256, 290}, {-256, 256, 340}));
    CHECK(skyExposure(shelter, {-256, 256, 390}, {}) == 0);
    CHECK(skyExposure(shelter, {256, -256, 390}, {}) == 1);
}
} // namespace
