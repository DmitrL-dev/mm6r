#include "mm6r/game/collision.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/settlement.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <iostream>
#include <limits>
#include <set>

#include "support/data_path.h"

TEST_CASE("Settlements: every authored address can be approached without taking over a scripted door" *
          doctest::skip(!mm6r::test::hasData())) {
    using namespace mm6r;
    auto source = game::LodMapSource::open(*test::dataPath());
    REQUIRE(source);
    const auto rules = rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(rules);
    std::vector<game::Story> stories;
    std::size_t required = 0;
    for (const auto& entry :
         std::filesystem::directory_iterator(std::filesystem::path(MM6R_UI_DIR) / "stories")) {
        if (entry.path().extension() != ".json")
            continue;
        auto story = game::readStory(entry.path());
        REQUIRE(story);
        required += story.value().residents.size();
        stories.push_back(std::move(story).value());
    }
    std::ranges::sort(stories, {}, &game::Story::id);
    std::size_t found = 0, wagons = 0, extra = 0, maps = 0;
    for (const auto& file : source.value().mapFiles()) {
        if (!file.ends_with(".odm"))
            continue;
        CAPTURE(file);
        ++maps;
        const auto stem = file.substr(0, file.size() - 4);
        const auto land = source.value().outdoor(stem);
        const auto script = source.value().script(stem);
        REQUIRE(land);
        REQUIRE(script);
        const auto& map = land.value().geometry;
        const auto ground = game::Collider::outdoor(map, source.value().decorations(), {});
        const auto build = [&] {
            return game::settle(file, map, script.value().events, ground, source.value().tiles(),
                                rules.value().movement, stories);
        };
        const auto town = build();
        const auto same = build();
        CHECK(town.homes == same.homes);
        REQUIRE_FALSE(town.homes.empty());
        std::set<u32> seeds;
        for (const auto& [index, address] : town.homes) {
            const auto& story = stories.at(address.story);
            const auto& person = story.residents.at(address.resident);
            CAPTURE(person.id);
            REQUIRE(person.map == file);
            REQUIRE(town.find(address) == index);
            const auto& door = town.doors.at(index);
            CHECK(seeds.insert(door.seed).second);
            CHECK(door.safe);
            CHECK(door.event == 0);
            CHECK(door.house == 0);
            CHECK(door.map.empty());
            CHECK_FALSE(door.sharedFace);
            CHECK(same.doors.at(index).centre == door.centre);
            const Vec3 eye = door.approach + Vec3(0, 0, rules.value().movement.eyeHeight);
            CHECK(game::pickBuildingDoor(town.doors, ground, eye, door.centre - eye,
                                         rules.value().movement.reach) == index);
            if (door.model == std::numeric_limits<std::size_t>::max())
                ++wagons;
            ++found;
        }
        for (const auto& door : town.doors)
            if (!door.event && !door.house && door.map.empty())
                ++extra;
    }
    std::cout << "Settlements " << maps << ", residents " << found << "/" << required << ", doors " << extra
              << ", carriages " << wagons << '\n';
    CHECK(maps == 15);
    CHECK(found == required);
    CHECK(wagons > 0);
}
