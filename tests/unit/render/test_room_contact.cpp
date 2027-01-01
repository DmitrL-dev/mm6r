#include "mm6r/assets/furnishings.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/game/building.h"
#include "mm6r/render/room_contact.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string_view>

using mm6r::IVec2;
using mm6r::Vec2;
using mm6r::Vec3;
using mm6r::assets::InteriorStyle;
using mm6r::render::hiddenShare;
using mm6r::render::roomContact;

TEST_CASE("roomContact: a board hides the share of the sky that it covers") {
    // A quarter of a square board twice as wide as it hangs high. Over the
    // whole hemisphere, weighted by the cosine, that is 0.1385.
    const Vec3 a(0, 0, 50), b(50, 0, 50), c(50, 50, 50), d(0, 50, 50);
    const float seen = hiddenShare(a, d, c) + hiddenShare(a, c, b);
    CHECK(seen == doctest::Approx(0.1385f).epsilon(0.002));
    // From behind there is nothing.
    CHECK(hiddenShare(a, c, d) == 0.0f);
    CHECK(hiddenShare(a, b, c) == 0.0f);

    // In pieces small enough for the short way it is the same.
    const Vec3 p(10, 5, 20), q(10, 13, 20), r(18, 5, 20);
    const Vec3 pq = (p + q) * 0.5f, qr = (q + r) * 0.5f, rp = (r + p) * 0.5f;
    const float whole = hiddenShare(p, q, r);
    CHECK(whole > 0.0f);
    const float pieces =
        hiddenShare(p, pq, rp) + hiddenShare(pq, q, qr) + hiddenShare(rp, qr, r) + hiddenShare(pq, qr, rp);
    CHECK(pieces == doctest::Approx(whole).epsilon(0.03));
}

TEST_CASE("roomContact: furniture stands in its own shade and the aisle stays clear") {
    for (const bool chapel : {false, true}) {
        CAPTURE(chapel);
        const auto style = chapel ? InteriorStyle::Vault : InteriorStyle::Timber;
        mm6r::game::BuildingDoor door;
        door.size = chapel ? Vec2(832, 1216) : Vec2(640, 736);
        const auto plan = mm6r::game::buildingRoom(door, false, static_cast<mm6r::game::RoomStyle>(style));
        const auto any = [](std::string_view) -> std::optional<IVec2> { return IVec2(256, 256); };
        auto mesh = mm6r::assets::buildIndoorMesh(plan.map.geometry, &plan.map.state, any);
        CHECK(roomContact(mesh).indices.empty()); // nobody has moved in
        mm6r::assets::FurnishingRoom decor;
        decor.size = door.size;
        decor.type = chapel ? "Temple" : "House R1";
        decor.style = style;
        const auto obstacles = mm6r::assets::addFurnishings(mesh, decor);
        REQUIRE_FALSE(obstacles.empty());

        const auto shade = roomContact(mesh);
        REQUIRE_FALSE(shade.indices.empty());
        CHECK(shade.indices.size() % 3 == 0);
        CHECK(shade.indices.size() / 3 < 12000);
        CHECK(std::ranges::all_of(shade.indices, [&](auto i) { return i < shade.vertices.size(); }));
        for (const auto& v : shade.vertices) {
            if (!(std::abs(v.x) <= door.size.x * 0.5f && v.y >= 0 && v.y <= door.size.y && v.z > 0.7f &&
                  v.z < 2 && v.away == mm6r::render::kRoomContact && v.depth >= 0 && v.depth <= 1))
                FAIL("A point of the shade lies off the floor at " << v.x << ", " << v.y << ", " << v.z);
            if (std::abs(v.x) < 30 && v.y > 160 && v.y < door.size.y - 160)
                CHECK(v.depth < 0.25f);
        }
        for (const auto& thing : obstacles) {
            const Vec2 foot(thing.base);
            float nearest = std::numeric_limits<float>::max(), depth = 0;
            for (const auto& v : shade.vertices) {
                const float away = glm::distance(foot, Vec2(v.x, v.y));
                if (away < nearest) {
                    nearest = away;
                    depth = v.depth;
                }
            }
            CAPTURE(foot.x);
            CAPTURE(foot.y);
            CHECK(nearest < 12);
            CHECK(depth > 0.15f);
        }
    }
}

TEST_CASE("roomContact: the upper storey has a shade of its own, and the stairwell none") {
    mm6r::game::BuildingDoor door;
    door.size = {960, 1216};
    const auto plan = mm6r::game::buildingRoom(door);
    const auto any = [](std::string_view) -> std::optional<IVec2> { return IVec2(256, 256); };
    auto mesh = mm6r::assets::buildIndoorMesh(plan.map.geometry, &plan.map.state, any);
    mm6r::assets::FurnishingRoom decor;
    decor.size = door.size;
    decor.type = "House R1";
    REQUIRE_FALSE(mm6r::assets::addFurnishings(mesh, decor).empty());
    int below = 0, upstairs = 0;
    for (const auto& v : roomContact(mesh).vertices) {
        if (v.z < 352) {
            ++below;
            CHECK(v.z < 2);
        } else {
            ++upstairs;
            CHECK(v.z < 354);
            // The flight runs along the right-hand wall, from 214 to 830.
            CHECK_FALSE((v.x > 480 - 205 && v.y > 215 && v.y < 829));
        }
    }
    CHECK(below > 200);
    CHECK(upstairs > 100);
}
