#include "mm6r/assets/waystation.h"
#include "mm6r/game/collision.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

TEST_CASE("Waystation: the paint, cloth and sign atlas is opaque and varied") {
    const auto image = waystationAtlas();
    REQUIRE(image.width() == 512);
    REQUIRE(image.height() == 512);
    CHECK(std::ranges::all_of(image.pixels(), [](auto pixel) { return pixel.a == 255; }));
    std::set<u32> colours;
    for (const auto& p : image.pixels())
        colours.insert((u32(p.r) << 16) + (u32(p.g) << 8) + p.b);
    CHECK(colours.size() > 1000);
}

TEST_CASE("Waystation: fitted to the entrance, with ground contact and unobstructed picking") {
    WorldMesh empty;
    CHECK(addWaystations(empty, {}).empty());
    CHECK(addWaystations(empty, std::array<DoorPanel, 1>{DoorPanel{}}).empty());
    CHECK(empty.batches.empty());
    const Vec3 up(0, 0, 1);
    for (Vec3 outward : {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0)}) {
        WorldMesh mesh;
        const Vec3 foot(17280, -14640, 624);
        const auto across = glm::cross(up, outward);
        const DoorPanel panel{foot + up * 151.f, outward, 116, 218};
        const Vec3 middle = foot - outward * 256.f;
        CHECK(insideWaystation(panel, middle));
        CHECK(insideWaystation(panel, middle + up * 363.f));
        CHECK_FALSE(insideWaystation(panel, middle + up * 364.f));
        CHECK_FALSE(insideWaystation(panel, middle - up));
        CHECK_FALSE(insideWaystation(panel, foot));
        CHECK_FALSE(insideWaystation(panel, foot + outward * 48.f + up * 26.f));
        CHECK_FALSE(insideWaystation(panel, foot - outward * 509.f));
        for (const float side : {-1.f, 1.f}) {
            CHECK_FALSE(insideWaystation(panel, middle + across * (side * 137.f)));
            const Vec3 slope = middle + across * (side * 118.f);
            CHECK(insideWaystation(panel, slope + up * 311.f));
            CHECK_FALSE(insideWaystation(panel, slope + up * 312.f));
        }
        auto triangles = addWaystations(mesh, std::array{panel});
        REQUIRE_FALSE(triangles.empty());
        REQUIRE_FALSE(mesh.batches.empty());
        game::Collider collider;
        bool normals = true;
        for (const auto& t : triangles) {
            const auto n = glm::cross(t[1] - t[0], t[2] - t[0]);
            REQUIRE(glm::length(n) > 1);
            if (t[0].z > foot.z + 270 && t[1].z > foot.z + 270 && t[2].z > foot.z + 270)
                normals &= n.z >= 0;
            collider.addFace(t, n);
        }
        CHECK(normals);
        const auto approach = foot + outward * 220.f;
        CHECK(collider.pushOut(approach, 37, 192, 32) == approach);
        CHECK(collider.clear(approach + up * 160.f, panel.centre));
        for (float shift : {-57.f, 57.f}) {
            for (float z : {43.f, 259.f})
                CHECK(collider.clear(approach + up * 160.f, foot + up * z + across * shift));
            for (float side : {-280.f, 280.f}) {
                const auto eye = approach + across * side + up * 160.f;
                CHECK(collider.clear(eye, panel.centre + across * shift));
            }
        }
        const auto centre = foot - outward * 258.f;
        CHECK_FALSE(
            collider.clear(centre - across * 240.f + up * 175.f, centre + across * 240.f + up * 175.f));
        CHECK_FALSE(
            collider.clear(centre - outward * 400.f + up * 175.f, centre + outward * 400.f + up * 175.f));
        CHECK(collider.floorUnder(centre, 400 + foot.z).value_or(0) > foot.z + 342);
        std::size_t wheels = 0;
        std::array<unsigned, 2> panes{}, fittings{};
        std::array<float, 2> spill{};
        float top = 0;
        for (const auto& batch : mesh.batches) {
            REQUIRE(batch.indices.size() % 3 == 0);
            bool valid = true;
            for (auto& v : batch.vertices) {
                const auto p = Vec3(v.x, v.y, v.z) - foot;
                const float x = glm::dot(p, across), y = -glm::dot(p, outward);
                valid &= std::abs(x) <= 164 && y >= -120 && y <= 516 && p.z >= -0.01f && p.z <= 376;
                valid &= std::isfinite(v.u) && std::isfinite(v.v);
                valid &= v.u >= 0 && v.v >= 0 && v.u <= 1 && v.v <= 1;
                const auto side = x > 0 ? 1u : 0u;
                if (v.darkness < 0) {
                    ++panes[side];
                    valid &= batch.texture == "#waystation" && v.darkness == -1;
                    valid &=
                        std::abs(std::abs(x) - 91) <= 9 && y >= -31 && y <= -13 && p.z >= 193 && p.z <= 221;
                } else if (v.darkness > 0) {
                    const Vec3 offset(std::abs(x) - 91, y + 22, p.z - 207);
                    valid &=
                        batch.texture == "#waystation" && v.darkness <= 1 && glm::length(offset) < 84.01f;
                    if (y == 0)
                        spill[side] = std::max(spill[side], v.darkness);
                    else
                        ++fittings[side];
                }
                top = std::max(top, p.z);
                if (p.z <= 0.01f && std::abs(x) > 114)
                    ++wheels;
            }
            CHECK(valid);
            bool wound = true;
            for (std::size_t i = 0; i < batch.indices.size(); i += 3) {
                auto position = [&](std::size_t offset) {
                    const auto& p = batch.vertices.at(batch.indices.at(i + offset));
                    return Vec3(p.x, p.y, p.z);
                };
                const Vec3 n = glm::cross(position(1) - position(0), position(2) - position(0));
                const auto& v = batch.vertices.at(batch.indices.at(i));
                wound &= glm::dot(n, Vec3(v.nx, v.ny, v.nz)) > 0.01f;
            }
            CHECK(wound);
        }
        CHECK(wheels >= 8);
        for (int side : {0, 1}) {
            CHECK(panes[side] == 6 * 4);
            CHECK(fittings[side] > 0);
            CHECK(spill[side] > 0.5f);
        }
        CHECK(top > 350);
    }
}
} // namespace
