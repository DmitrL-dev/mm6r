#include "mm6r/app/in_game.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/indoor_sprites.h"
#include "mm6r/audio/foley.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/audio/sound_bank.h"
#include "mm6r/game/map_source.h"
#include "mm6r/render/renderer.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "../../../src/app/counter_action.h"
#include "../../../src/app/local_weather.h"
#include "../../../src/app/storm_echo.h"
#include "../../../src/app/visit_layout.h"
#include "../../../src/app/visits.h"
#include "support/data_path.h"
#include "support/temp_dir.h"

namespace mm6r::app {
TEST_CASE("A flash rattles the room and sounds once, even across a doorway") {
    StormEcho echo;
    assets::Atmosphere air;
    air.active = true;
    air.events = {1.f, 2.18f, 0.f, 0.f};
    for (int i = 0; i <= 72; ++i) {
        air.flashAge = i * .01f;
        air.exposure = i < 30 ? 1.f : 0.f;
        air.facing = {std::cos(i * .25f), std::sin(i * .25f)};
        CHECK_FALSE(echo.update(100. + air.flashAge, air));
        CHECK(echo.impulse() == 0);
    }
    air.flashAge = -1;
    air.events = Vec4(0);
    int claps = 0;
    for (int i = 73; i <= 360; ++i) {
        const double now = 100. + i * .01;
        if (const auto sound = echo.update(now, air)) {
            ++claps;
            CHECK(i >= 80);
            CHECK(i <= 191);
            CHECK(sound->variant < 3);
            CHECK(sound->volume > 0.f);
            CHECK(sound->volume <= 1.f);
            CHECK(echo.impulse() > .95f);
        }
        const float pulse = echo.impulse();
        CHECK_FALSE(echo.update(now, air));
        CHECK(echo.impulse() == pulse);
    }
    CHECK(claps == 1);
    CHECK(echo.impulse() == 0);
    // Fast travel and rewinding the clock discard the old strike.
    for (double destination : {38., 130.}) {
        air.flashAge = .1f;
        air.events = Vec4(1);
        CHECK_FALSE(echo.update(105.1, air));
        air.flashAge = -1;
        CHECK_FALSE(echo.update(destination, air));
        CHECK_FALSE(echo.update(106.96, air));
        CHECK(echo.impulse() == 0);
    }
    // The inside clock advances in small floating point steps. Computing
    // it afresh at the door can lose a fraction of a microsecond.
    air.flashAge = .1f;
    air.events = {1, 0, 0, 0};
    CHECK_FALSE(echo.update(140.1, air));
    air.flashAge = -1;
    CHECK_FALSE(echo.update(141.5, air));
    CHECK_FALSE(echo.update(141.5 - 1e-10, air));
    // A slow frame may straddle the arrival of the sound.
    CHECK(echo.update(142.3, air));
    CHECK(echo.impulse() > .99f);
}

TEST_CASE("Visits: metal touches the counter on the exact sound samples even with the mixer off") {
    using audio::Foley;
    for (const auto action : {Foley::WetCoins, Foley::DryCoins}) {
        const auto hits = action == Foley::WetCoins ? audio::kWetImpacts : audio::kDryImpacts;
        // The camera stays on the counter between replies. Lift each
        // coin from the towel instead of spawning it above the frame.
        CHECK(counterMotion(action, 0).x == 0);
        CHECK(counterMotion(action, 0).y == 0);
        for (int i = 0; i < 2; ++i) {
            const float hit = i == 0 ? hits.silver : hits.lead;
            CHECK(counterMotion(action, hit - .11f)[i] > 4);
            CHECK(counterMotion(action, hit - .01f)[i] > 0);
            CHECK(counterMotion(action, hit)[i] == 0);
            CHECK(counterMotion(action, hit + .012f)[i] > 0);
            CHECK(counterMotion(action, hit + .24f)[i] == 0);
            // The towel takes each print only once the coin has landed.
            CHECK(coinContacts(action, hit - .01f) == i);
            CHECK(coinContacts(action, hit) == i);
            CHECK(coinContacts(action, hit + .045f) == doctest::Approx(i + .5f));
            CHECK(coinContacts(action, hit + .1f) == i + 1);
        }
        for (int tick = 0; tick <= 240; ++tick) {
            const auto motion = counterMotion(action, tick / 240.f);
            REQUIRE(motion.x >= 0);
            REQUIRE(motion.y >= 0);
            REQUIRE(std::max(motion.x, motion.y) < 10);
            CHECK(motion.z == 0);
        }
        CHECK(counterMotion(action, hits.silver).y == 0);
        CHECK(counterMotion(action, hits.lead).x == 0);
        CHECK(coinContacts(action, 10) == 2);
    }
    CHECK(coinContacts(Foley::Dip, 1) == 0);
    CHECK(coinContacts(std::nullopt, 1) == 0);
    CHECK(counterMotion(Foley::WetCoins, .6f).w == 1);
    CHECK(counterMotion(Foley::DryCoins, .6f).w == -1);
    CHECK(counterMotion(Foley::Lid, 0).z == 0);
    CHECK(counterMotion(Foley::Lid, audio::kLidRelease).z > .1f);
    CHECK(counterMotion(Foley::Lid, 1).z == 0);
    CHECK(counterMotion(Foley::Cord, .1f) == Vec4(0));
    CHECK(counterMotion(std::nullopt, 0) == Vec4(0));
}

TEST_CASE("Visits: the tuft clears the palm with the goose call") {
    REQUIRE(actionCue("honk") == audio::Foley::Honk);
    assets::Rig rig;
    rig.body = assets::Body::Human;
    rig.height = 165;
    assets::BonePalette pose;
    pose.fill(glm::mat4(1));
    assets::FeatherFlight tuft;
    const double release = audio::kHonkRelease;
    CHECK(tuft.sample(pose, rig, release - .1).radius == 0);
    const auto open = tuft.sample(pose, rig, release);
    REQUIRE(open.radius > 0);
    CHECK(open.alpha == doctest::Approx(1));
    CHECK(tuft.sample(pose, rig, release + .5).position.z > open.position.z);
    CHECK(tuft.sample(pose, rig, release + 3).radius == 0);
}

TEST_CASE("Visits: a single drop falls up when the jar lid lifts") {
    const Vec3 edge(22, 47, 112);
    CHECK(jarDrop(edge, audio::kLidRelease - .001f).radius == 0);
    auto previous = jarDrop(edge, audio::kLidRelease);
    CHECK(previous.kind == render::PrecipitationKind::Bead);
    CHECK(previous.position == edge);
    CHECK(previous.alpha > 0);
    for (int frame = 1; frame <= 69; ++frame) {
        const auto age = audio::kLidRelease + frame / 120.f;
        const auto drop = jarDrop(edge, age);
        CHECK(Vec2(drop.position) == Vec2(edge));
        CHECK(drop.position.z > previous.position.z);
        CHECK(drop.velocity.z > previous.velocity.z);
        CHECK(drop.alpha <= previous.alpha);
        CHECK(drop.radius == .55f);
        CHECK(drop.position == jarDrop(edge, age).position);
        previous = drop;
    }
    CHECK(previous.alpha < .1f);
    CHECK(jarDrop(edge, .70f).radius == 0);
    CHECK(jarDrop(edge, 30).alpha == 0);
}

struct VisitCheck {
    static void portrait() {
        using Gesture = game::StoryGesture;
        // Bind a resident at room scale. Exercise the actual open and curled
        // fingers, including the thumb that comes closest to the replies.
        assets::SpriteViews views;
        views[0] = core::Image(72, 176);
        std::ranges::fill(views[0].pixels(), core::Rgba8{97, 72, 44, 255});
        const auto rig = assets::bindActor(views, assets::Body::Human, 137).rig;
        std::vector<Vec3> hands;
        for (const auto gesture : {Gesture::Palms, Gesture::Fists, Gesture::RevealLeft}) {
            auto pose = assets::animate(rig, data::MonsterPose::Standing, .63, 1);
            if (gesture == Gesture::Palms)
                assets::offerPalms(pose, rig, .63);
            else
                assets::offerFists(pose, rig, .63, gesture == Gesture::RevealLeft);
            for (bool left : {false, true}) {
                const auto joint = left ? assets::LeftHand : assets::RightHand;
                const bool closed = gesture == Gesture::Fists || (gesture == Gesture::RevealLeft && !left);
                const auto fingers = assets::curlFingers(rig, left, closed ? 1.f : 0.f);
                REQUIRE_FALSE(fingers.positions.empty());
                for (const auto& p : fingers.positions)
                    hands.emplace_back(pose[joint] * Vec4(p, 1));
            }
        }

        Visits::Room room;
        room.decor.size = {384, 544};
        for (const auto& [size, edge] : {std::pair{IVec2(640, 480), 295}, std::pair{IVec2(1280, 720), 698},
                                         std::pair{IVec2(1280, 800), 694}, std::pair{IVec2(2520, 1080), 1614},
                                         std::pair{IVec2(720, 1280), 332}}) {
            CAPTURE(size.x);
            CAPTURE(size.y);
            const VisitLayout page(size);
            CHECK(std::lround(page.cardLeft * page.unit) == edge);
            const float aspect = static_cast<float>(size.x) / static_cast<float>(size.y);
            for (float x : {-134.f, 134.f}) {
                CAPTURE(x);
                room.clue = Vec3(x, 273, 121);
                game::StoryNode line;
                line.look = game::StoryLook::Player;
                const auto camera = room.dialogueCamera(size, line, false);
                CHECK(camera.position == room.portraitEye());
                for (auto gesture : {Gesture::Palms, Gesture::WetLeft, Gesture::Fists, Gesture::RevealLeft}) {
                    line.gesture = gesture;
                    const auto shot = room.dialogueCamera(size, line, false);
                    CHECK(shot.position == camera.position);
                    CHECK(shot.yaw == camera.yaw);
                    CHECK(shot.pitch == camera.pitch);
                    CHECK(shot.fieldOfView == camera.fieldOfView);
                }

                const auto host = room.hostPosition();
                const Vec2 front = glm::normalize(Vec2(camera.position - host));
                const Vec2 side(-front.y, front.x);
                const auto project = [&](Vec3 p) {
                    const auto at = camera.onView(host + Vec3(p.x * front + p.y * side, p.z), aspect);
                    if (!at)
                        FAIL("Resident behind the camera");
                    return (Vec2(at->x, -at->y) + 1.f) * .5f * page.extent;
                };
                // Facing the speaker, her wet left hand is on our right.
                auto lowering = assets::animate(rig, data::MonsterPose::Standing, 1., 1);
                assets::offerPalms(lowering, rig, .2, .8);
                const auto wrist = [&](assets::Joint hand) {
                    return project(Vec3(lowering[hand] * Vec4(rig.pivots[hand], 1)));
                };
                CHECK(wrist(assets::LeftHand).x > wrist(assets::RightHand).x);
                const auto eyes = project(Vec3(.038f, 0, .908f) * rig.height);
                CHECK(std::abs(eyes.x - page.cardLeft / 2) < 12);
                CHECK(eyes.y < page.extent.y / 2 - 145);
                CHECK(project({0, 0, rig.height}).y > 30);
                for (const auto hand : {assets::LeftHand, assets::RightHand})
                    CHECK(project(rig.pivots[hand]).y < page.extent.y - 24);
                for (const auto& p : hands) {
                    const auto point = project(p);
                    if (point.x < 8 || point.x > page.cardLeft - 8 || point.y < 8 ||
                        point.y > page.extent.y - 8)
                        FAIL("Finger outside the portrait at " << point.x << ", " << point.y);
                }
            }
        }
    }

    static void makeParty(InGame& game) {
        std::vector<std::string> names;
        for (const auto& hero : game.m_creationRules.party)
            names.emplace_back(game.m_maps->text().at(static_cast<std::size_t>(hero.nameText)));
        game.makeParty(rules::quickStartParty(game.m_characterRules, game.m_creationRules, std::move(names)));
        game.m_creation.reset();
        game.m_options.modernGraphics = true;
        REQUIRE(game.m_visits != nullptr);
    }

    static void courtNotes() {
        struct Hall {
            u32 number;
            Vec2 size;
            std::string_view key;
        };
        for (const Hall h : {Hall{154, {896, 768}, "courtGust"}, Hall{156, {1024, 1280}, "courtDawn"},
                             Hall{158, {1024, 768}, "courtFog"}, Hall{160, {704, 736}, "courtNight"},
                             Hall{162, {1536, 1088}, "courtSnow"}, Hall{164, {640, 736}, "courtRain"}}) {
            CAPTURE(h.number);
            Visits::Room r;
            r.native = r.decor.host = true;
            r.decor.style = assets::InteriorStyle::Court;
            r.decor.size = h.size;
            game::BuildingDoor d;
            d.house = h.number;
            d.size = h.size;
            r.plan = game::buildingRoom(d, true, game::roomStyle(d, "Throne"));
            const auto& map = r.plan.map;
            const auto v = data::startingVertexPositions(map.geometry, &map.state);
            r.collider = game::Collider::indoor(map.geometry, v, {}, {});
            r.camera.position = r.plan.spawn + Vec3(0, 0, 160);
            r.camera.yaw = r.plan.yaw;
            assets::Atmosphere air;
            air.active = true;
            const auto note = [&] { return r.courtNote(h.number, air, .3f, 16.f / 9); };
            CHECK(note().empty());
            switch (h.number) {
            case 154:
                air.wind = .4f;
                break;
            case 156:
                air.sun = {1, 0, .05f};
                break;
            case 158:
                air.weather.w = .5f;
                break;
            case 160:
                air.sun.z = -.4f;
                break;
            case 162:
                air.weather.y = .5f;
                break;
            case 164:
                air.weather.x = .4f;
                CHECK(note().empty());
                air.damp = .4f;
                break;
            }
            CHECK(note() == h.key);
            r.camera.yaw = -r.plan.yaw;
            CHECK(note().empty());
            r.camera.yaw = r.plan.yaw;
            air.active = false;
            CHECK(note().empty());
            air.active = true;
            r.native = false;
            CHECK(note().empty());
            r.native = true;
            r.decor.style = assets::InteriorStyle::Tower;
            CHECK(note().empty());
        }
    }

    static void castle(InGame& play, const render::Renderer& renderer, IVec2 size) {
        using Type = platform::Event::Type;
        using Key = platform::Key;
        makeParty(play);
        auto& visits = *play.m_visits;
        auto& world = play.m_world;
        const test::TempDir profile;
        profile.write("AutoSave.MM6", "old");
        const auto autosave = profile.path() / "AutoSave.MM6";
        play.setSaves({.written = profile.path(), .under = std::nullopt}, true);
        play.setPlayedFrom(autosave);
        const auto& doors = visits.m_town.doors;
        const auto door = std::ranges::find_if(
            doors, [](const auto& d) { return d.event == 43 && d.house == 154 && d.safe && d.map.empty(); });
        REQUIRE(door != doors.end());
        const auto index = static_cast<std::size_t>(door - doors.begin());
        const auto centre = Vec2(size) * .5f;
        play.m_aspect = static_cast<float>(size.x) / size.y;
        const auto draw = [&] {
            renderer.beginFrame(0x000000ff);
            play.draw(size);
            render::Renderer::endFrame();
        };
        const auto key = [&](Key k) {
            (void)play.handleEvent({.type = Type::KeyDown, .key = k});
            REQUIRE(play.update(0).ok());
            (void)play.handleEvent({.type = Type::KeyUp, .key = k});
            draw();
        };
        const auto delta = door->centre - door->approach;
        play.placeParty(door->approach, std::atan2(delta.y, delta.x));
        const auto aim = door->centre - play.m_camera.position;
        play.m_camera.pitch = std::atan2(aim.z, glm::length(Vec2(aim)));
        REQUIRE(play.update(0).ok());
        draw();
        const auto street = world.party();
        const auto ticks = world.clock().ticks();
        const auto loads = world.mapLoads();
        const auto admissions = [&] {
            return std::ranges::count(world.actionLog().entries(), game::Action::EnterHouse,
                                      &game::ActionEntry::action);
        };
        const auto ask = [&](bool click, bool together = false) {
            const auto entries = admissions();
            (void)play.handleEvent({.type = Type::MouseMoved, .position = centre});
            if (click) {
                for (const auto type : {Type::MouseDown, Type::MouseUp})
                    (void)play.handleEvent(
                        {.type = type, .position = centre, .button = platform::MouseButton::Left});
            }
            if (!click || together)
                (void)play.handleEvent({.type = Type::KeyDown, .key = Key::Space});
            REQUIRE(play.update(1.f / 30).ok());
            if (!click || together)
                (void)play.handleEvent({.type = Type::KeyUp, .key = Key::Space});
            draw();
            REQUIRE(world.atEntrance());
            CHECK(admissions() == entries + 1);
            CHECK(world.clock().ticks() == ticks);
            CHECK(world.party().position == street.position);
            REQUIRE(world.house() != nullptr);
            CHECK(world.house()->number == 153);
            CHECK(play.m_screenHouse == 153);
            CHECK_FALSE(visits.active());
        };
        // Input is polled in batches. A press queued before Escape must not
        // start a second dialogue behind the menu or survive Resume.
        const auto before = admissions();
        for (bool click : {false, true}) {
            CAPTURE(click);
            (void)play.handleEvent({.type = Type::MouseMoved, .position = centre});
            if (click) {
                for (auto type : {Type::MouseDown, Type::MouseUp})
                    (void)play.handleEvent(
                        {.type = type, .position = centre, .button = platform::MouseButton::Left});
            } else {
                for (auto type : {Type::KeyDown, Type::KeyUp})
                    (void)play.handleEvent({.type = type, .key = Key::Space});
            }
            (void)play.handleEvent({.type = Type::KeyDown, .key = Key::Escape});
            (void)play.handleEvent({.type = Type::KeyUp, .key = Key::Escape});
            REQUIRE(play.m_menu.has_value());
            REQUIRE(play.update(1.f / 30).ok());
            REQUIRE(world.paused());
            REQUIRE_FALSE(world.house());
            CHECK_FALSE(world.atEntrance());
            CHECK_FALSE(visits.active());
            key(Key::Escape);
            CHECK_FALSE(play.m_menu);
            CHECK_FALSE(world.paused());
            CHECK_FALSE(world.house());
            CHECK(admissions() == before);
        }
        // Recall lands at the entrance. A Space pressed before the first
        // frame of the destination still belongs to the departure view.
        play.placeParty(street.position - Vec3(0, 1024, 0), street.yaw);
        play.m_recallTo = InGame::Destination{world.mapFile(), street.position, street.yaw};
        key(Key::Space);
        CHECK_FALSE(play.m_recallTo);
        REQUIRE(world.party().position == street.position);
        REQUIRE_FALSE(world.house());
        CHECK(admissions() == before);
        // A pending load is taken by the application after update. Do not
        // access a save file or leave a new question if loading fails.
        play.m_loadAsked.emplace();
        key(Key::Space);
        REQUIRE(play.takeLoad().has_value());
        REQUIRE_FALSE(world.house());
        CHECK(admissions() == before);
        CHECK(world.clock().ticks() == ticks);
        CHECK(world.mapLoads() == loads);

        // Both presses arrive before a single frame. Only one question
        // and one greeting may be produced. The clock stops immediately.
        ask(true, true);
        key(Key::N);
        CHECK_FALSE(world.house());
        CHECK_FALSE(visits.active());
        CHECK_FALSE(world.visited(154));

        ask(true);
        (void)play.handleEvent({.type = Type::KeyDown, .key = Key::Y, .repeat = true});
        REQUIRE(world.atEntrance());
        for (auto type : {Type::MouseDown, Type::MouseUp}) {
            (void)play.handleEvent(
                {.type = type, .position = centre, .button = platform::MouseButton::Right});
            (void)play.handleEvent({.type = type, .position = centre, .button = platform::MouseButton::Left});
            REQUIRE(world.atEntrance());
        }
        CHECK_FALSE(play.m_inspecting);
        key(Key::Escape);
        CHECK_FALSE(world.house());
        CHECK_FALSE(world.atEntrance());
        CHECK_FALSE(world.visited(154));
        CHECK_FALSE(play.m_menu);

        // A script can ask the same question with the last physical hit
        // still present. Only the actual pressed door leads into a room.
        world.runEvent(43);
        REQUIRE(play.update(0).ok());
        REQUIRE(world.atEntrance());
        key(Key::Y);
        REQUIRE(world.house() != nullptr);
        CHECK(world.house()->number == 154);
        CHECK(play.m_screenHouse == 154);
        CHECK_FALSE(visits.active());
        key(Key::Escape);
        REQUIRE_FALSE(world.house());

        for (bool keeper : {false, true}) {
            CAPTURE(keeper);
            ask(keeper);
            play.m_happened = "street";
            play.m_happenedSeconds = 2;
            key(keeper ? Key::Space : Key::Y);
            REQUIRE(visits.inRoom());
            REQUIRE(visits.m_room->native);
            CHECK(visits.m_room->door == index);
            REQUIRE(world.house() != nullptr);
            const auto* house = world.house();
            CHECK(house->number == 154);
            CHECK_FALSE(world.atEntrance());
            CHECK_FALSE(play.m_houseScreen);
            CHECK(world.takeSounds().empty());
            if (!keeper) {
                const auto flags = world.storyFlags();
                const auto pos = visits.m_room->camera.position;
                key(Key::L);
                REQUIRE(visits.m_journal);
                key(Key::F3);
                REQUIRE(visits.m_observations);
                auto& air = play.m_options.sky.atmosphere;
                const auto wind = air.wind;
                air.wind = .8f;
                const auto caption = visits.observationCaption({1280, 720}, .3f);
                REQUIRE(visits.m_labels.contains("courtGust"));
                CHECK(caption.starts_with(visits.words("outside")));
                CHECK(caption.ends_with(visits.words("courtGust")));
                CHECK(visits.observationCaption({1280, 720}, .8f) == visits.words("outside"));
                CHECK(visits.observationCaption({320, 180}, .3f) == visits.words("outside"));
                air.wind = wind;
                key(Key::Escape);
                REQUIRE(visits.inRoom());
                CHECK(visits.m_room->camera.position == pos);
                CHECK(world.storyFlags() == flags);
                CHECK(world.clock().ticks() == ticks);
            }
            if (keeper) {
                auto& room = *visits.m_room;
                room.body.placement.position.y = room.decor.size.y - 170;
                room.camera.position = room.body.placement.position + Vec3(0, 0, play.m_movement.eyeHeight);
                REQUIRE(visits.target(room.camera.forward()) == Visits::Target::Talk);
                key(Key::Space);
                REQUIRE_FALSE(visits.active());
                CHECK(world.house() == house);
                CHECK(play.m_houseScreen != nullptr);
                CHECK(play.m_screenHouse == 154);
            }
            key(Key::Escape);
            CHECK_FALSE(visits.active());
            CHECK_FALSE(world.house());
            CHECK_FALSE(play.m_menu);
            CHECK(play.m_message == "street");
            CHECK(world.clock().ticks() == ticks);
            CHECK(world.mapLoads() == loads);
            CHECK(world.party().position == street.position);
            CHECK(world.party().yaw == street.yaw);
            // Neither exit leaves the map. F9 still picks the original slot.
            CHECK(play.m_waitingSaves.empty());
            key(Key::F9);
            CHECK(play.takeLoad() == autosave);
            CHECK(std::filesystem::file_size(autosave) == 3);
        }
        ask(true);
        play.m_options.modernGraphics = false;
        key(Key::Y);
        CHECK_FALSE(visits.active());
        REQUIRE(world.house() != nullptr);
        CHECK(world.house()->number == 154);
        CHECK(play.m_screenHouse == 154);
    }

    static void emptyDoorEvents(InGame& play, const render::Renderer& renderer, IVec2 size) {
        using Type = platform::Event::Type;
        using Key = platform::Key;
        makeParty(play);
        auto& visits = *play.m_visits;
        auto& world = play.m_world;
        REQUIRE(world.outdoor());
        play.m_aspect = static_cast<float>(size.x) / static_cast<float>(size.y);
        const auto centre = Vec2(size) * .5f;
        const auto draw = [&] {
            renderer.beginFrame(0x000000ff);
            play.draw(size);
            render::Renderer::endFrame();
        };
        for (const int number : {50, 51}) {
            CAPTURE(number);
            const auto home = std::ranges::find_if(visits.m_town.homes, [&](const auto& entry) {
                const auto address = entry.second;
                return visits.m_stories.at(address.story).residents.at(address.resident).id ==
                       (number == 50 ? "burnt" : "crumb");
            });
            REQUIRE(home != visits.m_town.homes.end());
            const auto& door = visits.m_town.doors.at(home->first);
            const auto& face = world.outdoor()->geometry.models.at(door.model).faces.at(door.face);
            REQUIRE(face.event == number);
            REQUIRE((face.attributes & data::OdmFace::kClickable) != 0);
            REQUIRE(world.mapEvents().event(static_cast<u16>(number)).empty());
            for (bool click : {true, false}) {
                CAPTURE(click);
                const auto delta = door.centre - door.approach;
                play.placeParty(door.approach, std::atan2(delta.y, delta.x));
                const auto aim = door.centre - play.m_camera.position;
                play.m_camera.pitch = std::atan2(aim.z, glm::length(Vec2(aim)));
                REQUIRE(play.update(1.f / 30).ok());
                draw();
                REQUIRE(visits.available());
                (void)play.handleEvent({.type = Type::MouseMoved, .position = centre});
                if (click) {
                    (void)play.handleEvent(
                        {.type = Type::MouseDown, .position = centre, .button = platform::MouseButton::Left});
                    (void)play.handleEvent(
                        {.type = Type::MouseUp, .position = centre, .button = platform::MouseButton::Left});
                } else {
                    (void)play.handleEvent({.type = Type::KeyDown, .key = Key::Space});
                }
                REQUIRE(play.update(1.f / 30).ok());
                if (!click)
                    (void)play.handleEvent({.type = Type::KeyUp, .key = Key::Space});
                draw();
                CHECK(visits.m_room != nullptr);
                if (!visits.m_room)
                    continue;
                CHECK(visits.m_room->door == home->first);
                CHECK(visits.m_room->occupant == home->second);
                CHECK_FALSE(visits.m_room->native);
                CHECK_FALSE(world.house());
                (void)play.handleEvent({.type = Type::KeyDown, .key = Key::Escape});
                (void)play.handleEvent({.type = Type::KeyUp, .key = Key::Escape});
                draw();
                REQUIRE_FALSE(visits.active());
            }
        }
    }

    static void replaceGame(const assets::AssetCatalog& catalog, const game::MapSource& maps,
                            const rules::Ruleset& rules) {
        const auto mixer = audio::Mixer::open(true);
        REQUIRE(mixer);
        const auto make = [&] {
            std::unique_ptr<InGame> next(
                new InGame(catalog, maps, rules.movement, rules.travel, rules.clock));
            next->setSounds(nullptr, mixer.get(), rules.sounds);
            return next;
        };
        auto current = make();
        current->m_doorLoops.insert(7);
        current->m_decorationLoops.insert(9);
        const auto wave = audio::foley(audio::Foley::Dip);
        for (int key : {0, 2, 1007, 100009}) // street and room footsteps, door 7, decoration 9
            mixer->loop(key, wave);
        REQUIRE(mixer->once(-4, wave));
        REQUIRE(mixer->once(StormEcho::kVoice, audio::thunder(0, false)));
        const auto* original = current.get();
        const auto failed = InGame::replace(current, core::makeError("unreadable save"));
        CHECK_FALSE(failed.ok());
        CHECK(current.get() == original);
        mixer->update(.05f);
        REQUIRE(mixer->playing() == 6);
        REQUIRE(InGame::replace(current, make()).ok());
        CHECK(mixer->playing() == 1);
        CHECK(mixer->volumeOf(-4) > 0);
        mixer->update(1);
        CHECK(mixer->playing() == 0);
    }

    static void fountains(InGame& play, const render::Renderer& renderer, IVec2 size) {
        makeParty(play);
        auto& world = play.m_world;
        auto& mixer = *play.m_mixer;
        auto settings = play.m_settings;
        settings.soundVolume = 100;
        settings.models3D = true;
        settings.modernGraphics = true;
        play.setSettings(settings);
        // Recall on the same map from beyond the model's range. The first
        // audio update at the rim precedes the first draw of any of the pools.
        play.placeParty({0, 0, 2048}, 0);
        REQUIRE(play.update(0).ok());
        renderer.beginFrame(0x000000ff);
        play.draw(size);
        render::Renderer::endFrame();
        REQUIRE(play.m_view->outdoorEnhancements());
        const auto from = play.m_camera.position;
        play.m_recallTo = InGame::Destination{world.mapFile(), {-9682, -7504, 160}, std::atan2(1.f, 0.f)};
        REQUIRE(play.update(0).ok());
        const auto sources = world.soundingDecorations();
        REQUIRE(sources.size() == 3);
        const auto distance = [&](const auto& source) {
            return glm::distance(play.m_camera.position, source.at);
        };
        const auto& nearest = *std::ranges::min_element(sources, {}, distance);
        const auto& farthest = *std::ranges::max_element(sources, {}, distance);
        REQUIRE(distance(nearest) < 384);
        REQUIRE(distance(farthest) > 2400);
        const auto level = [&](const auto& source) {
            return mixer.volumeOf(100000 + static_cast<int>(source.decoration));
        };
        const auto draw = [&](bool modern) {
            settings.modernGraphics = modern;
            play.setSettings(settings);
            renderer.beginFrame(0x000000ff);
            play.draw(size);
            render::Renderer::endFrame();
            REQUIRE(play.m_view->outdoorEnhancements() == modern);
            play.playWorldSounds();
            CHECK(play.m_decorationLoops.size() == sources.size());
        };
        REQUIRE(glm::distance(from, farthest.at) > 6400);
        CHECK(level(nearest) == doctest::Approx(1.f));
        const float arrival = level(farthest);
        draw(true);
        CHECK(level(nearest) == doctest::Approx(1.f));
        const float distant = level(farthest);
        CHECK(arrival == doctest::Approx(distant));
        draw(false);
        for (const auto& source : sources)
            CHECK(level(source) == doctest::Approx(1.f));
        draw(true);
        CHECK(level(farthest) == doctest::Approx(distant));
        CHECK(distant > .3f);
        CHECK(distant < .4f);
        // Turning away removes the sculpture from the frame, not its sound.
        // The test mixer has no rear damping until setBehind is called.
        play.m_camera.yaw += std::acos(-1.f);
        draw(true);
        CHECK(level(farthest) == doctest::Approx(distant));
        const auto voices = mixer.playing();
        mixer.setSoundVolume(.5f);
        play.playWorldSounds();
        CHECK(level(farthest) == doctest::Approx(.5f * distant));
        CHECK(mixer.playing() == voices);
        mixer.setSoundVolume(1.f);
        // Exercise the view's event path without changing the sound or coordinates.
        const auto& kinds = play.m_catalog->decorations();
        const auto& original = world.outdoor()->geometry.decorations.at(farthest.decoration);
        const auto* kind = kinds.find(original.name);
        REQUIRE(kind);
        const auto other = std::ranges::find_if(kinds.entries(), [&](const auto& entry) {
            return !entry.marker() && entry.spriteFrame != kind->spriteFrame && entry.sound > 0 &&
                   entry.spriteFrame < play.m_catalog->frames().frames().size();
        });
        REQUIRE(other != kinds.entries().end());
        play.m_view->retypeDecorations({{farthest.decoration, other->name}});
        play.playWorldSounds();
        CHECK(level(farthest) == doctest::Approx(1.f));
        play.m_view->retypeDecorations({{farthest.decoration, original.name}});
        play.playWorldSounds();
        CHECK(level(farthest) == doctest::Approx(distant));
        world.setPaused(game::World::Pause::Window, true);
        play.playWorldSounds();
        CHECK(play.m_decorationLoops.empty());
        CHECK(level(farthest) == 0);
        world.setPaused(game::World::Pause::Window, false);
        play.playWorldSounds();
        CHECK(level(farthest) == doctest::Approx(distant));
        draw(false);
        CHECK(level(farthest) == doctest::Approx(1.f));

        SUBCASE("The last fountain stops out of range and before the first loading frame") {
            draw(true);
            // South of the nearest pool only its voice reaches the hearing limit.
            const auto move = [&](float offset) {
                play.placeParty(nearest.at - Vec3(0, play.m_soundRules.hearing + offset, 0), 0);
                REQUIRE(play.update(0).ok());
                REQUIRE_FALSE(world.paused());
            };
            move(-64.f);
            REQUIRE(play.m_decorationLoops.size() == 1);
            const float last = level(nearest);
            REQUIRE(last > 0.f);
            CHECK(last < .25f);
            move(64.f);
            REQUIRE(world.soundingDecorations().empty());
            CHECK(play.m_decorationLoops.empty());
            for (const auto& source : sources)
                CHECK(level(source) == 0.f);
            move(-64.f);
            CHECK(level(nearest) == doctest::Approx(last));

            // Audio sees the new setting before the next frame is drawn.
            settings.modernGraphics = false;
            play.setSettings(settings);
            REQUIRE(play.update(0).ok());
            REQUIRE(play.m_view->outdoorEnhancements());
            CHECK(level(nearest) == doctest::Approx(1.f));
            settings.modernGraphics = true;
            play.setSettings(settings);
            REQUIRE(play.update(0).ok());
            REQUIRE(level(nearest) == doctest::Approx(last));

            REQUIRE(world.travel("d01.blv", 0, std::nullopt).ok());
            REQUIRE(play.update(0).ok());
            REQUIRE(play.changingMap());
            CHECK(play.m_shownLoads != world.mapLoads());
            CHECK(play.m_decorationLoops.empty());
            CHECK(level(nearest) == 0.f);
        }
    }

    static void paving(InGame& play, const render::Renderer& renderer, IVec2 size) {
        makeParty(play);
        auto& world = play.m_world;
        auto& bank = *play.m_soundBank;
        const auto& steps = play.m_soundRules.steps;
        REQUIRE(world.mapFile() == "oute3.odm");
        // Three adjacent dirttyl cells on a line north of the wagon. Its
        // hull covers the centres of the first two cells in Modern.
        const Vec3 west(-9984, -6208, 160);
        const Vec3 east(data::kOdmCellSize, 0, 0);
        auto settings = play.m_settings;
        settings.walkSound = true;
        settings.soundVolume = 100;
        const auto step = [&](Vec3 at, bool stone, bool roof = false) {
            CAPTURE(at.x);
            CAPTURE(at.z);
            for (const bool run : {false, true}) {
                CAPTURE(run);
                world.placeParty({.position = at});
                REQUIRE(world.step({.forward = 1.f, .run = run}, play.m_movement, 1.f / 128).ok());
                REQUIRE(world.party().position.x > at.x);
                REQUIRE(world.party().position.y == at.y);
                REQUIRE(world.body().onGround);
                REQUIRE(world.party().position.z == doctest::Approx(at.z));
                const auto walk = roof ? steps.wood : steps.dirt;
                const auto id = static_cast<u32>(static_cast<std::int64_t>(walk) + (run ? steps.run : 0));
                REQUIRE(world.footsteps() == id);
                const auto expected = stone ? bank.waveNamed(run ? "runstone" : "walkstone") : bank.wave(id);
                REQUIRE(expected);
                CHECK(play.footstepWave(id, false) == expected);
                play.playFootsteps(world.footsteps(), false);
                CHECK(play.m_mixer->volumeOf(0) > 0);
            }
        };
        for (const bool modern : {false, true, false}) {
            CAPTURE(modern);
            settings.modernGraphics = modern;
            play.setSettings(settings);
            play.placeParty(west, 0);
            // The previous frame can still be modern when Classic is selected.
            if (!modern)
                CHECK(play.footstepWave(steps.dirt, false) == bank.wave(steps.dirt));
            REQUIRE(play.update(0).ok());
            renderer.beginFrame(0x000000ff);
            play.draw(size);
            render::Renderer::endFrame();
            REQUIRE(play.m_view->outdoorEnhancements() == modern);
            CHECK(play.m_view->paved(Vec2(west)) == modern);
            CHECK_FALSE(play.m_view->paved(Vec2(west + east)));
            CHECK(play.m_view->paved(Vec2(west + 2.f * east)) == modern);
            step(west, modern);
            step(west + east, false);
            step(west + 2.f * east, modern);
            if (modern) {
                CHECK(play.footstepWave(steps.dirt, true) == bank.wave(steps.dirt));
                for (const auto sound : {steps.water, steps.tiles}) {
                    REQUIRE(bank.wave(sound));
                    CHECK(play.footstepWave(sound, false) == bank.wave(sound));
                }
                // Keep the ground in the view and put a walkable roof above it.
                const auto top = west + Vec3(0, 0, 512);
                const std::array<std::array<Vec3, 3>, 1> roof{{
                    {top + Vec3(-150, -150, 0), top + Vec3(150, -150, 0), top + Vec3(0, 150, 0)},
                }};
                world.setRoofs(roof);
                step(top, false, true);
                world.setRoofs(play.m_view->roofs());
            }
        }
        play.m_soundBank = nullptr;
        play.playFootsteps(steps.dirt, false);
        CHECK(play.m_mixer->volumeOf(0) == 0);

        SUBCASE("A Classic position under a newly visible post wagon still has a way out") {
            const auto& town = play.m_visits->m_town;
            const auto station = std::ranges::find(town.doors, std::numeric_limits<std::size_t>::max(),
                                                   &game::BuildingDoor::model);
            REQUIRE(station != town.doors.end());
            REQUIRE(station->safe);
            const auto centre = station->approach - 470.f * station->outward;
            const auto draw = [&](bool enhanced) {
                settings.modernGraphics = enhanced;
                play.setSettings(settings);
                renderer.beginFrame(0x000000ff);
                play.draw(size);
                render::Renderer::endFrame();
                REQUIRE(play.m_view->outdoorEnhancements() == enhanced);
            };
            play.placeParty(centre, .3f);
            draw(false);
            REQUIRE(world.party().position == centre);
            draw(true);
            CHECK(world.party().position == station->approach);
            CHECK(world.party().yaw == doctest::Approx(.3f));
            const auto from = world.party().position;
            REQUIRE(world.step({.forward = 1.f}, play.m_movement, 1.f / 128).ok());
            CHECK(glm::distance(world.party().position, from) > 1.f);
            const auto stepped = world.party().position;
            draw(true);
            CHECK(world.party().position == stepped);
            // The saved destination of an old beacon can be inside, too.
            // On the same map no new view is installed.
            const auto file = std::string(world.mapFile());
            REQUIRE(play.goTo({file, centre + Vec3(0, 0, 80), .7f}).ok());
            CHECK(world.party().position == station->approach + Vec3(0, 0, 80));
            CHECK(world.party().yaw == doctest::Approx(.7f));
            draw(true);
            CHECK(world.party().position == station->approach + Vec3(0, 0, 80));
            draw(false);
            REQUIRE(play.goTo({file, centre, .2f}).ok());
            CHECK(world.party().position == centre);
            // XYZ in old saves are rounded. Just off the ridge the roof
            // is at 363.46. A save on it must not land at the door.
            const auto roof = centre + 3.f * glm::cross(Vec3(0, 0, 1), station->outward) + Vec3(0, 0, 363);
            play.placeParty(roof, 0);
            draw(true);
            CHECK(world.party().position == roof);
            draw(false);
            const auto above = centre + Vec3(0, 0, 450);
            play.placeParty(above, 0);
            draw(true);
            CHECK(world.party().position == above);
        }
    }

    static void wagonFaces(InGame& play) {
        makeParty(play);
        auto& visits = *play.m_visits;
        const auto story = visits.m_pages.at(0);
        const auto home = visits.m_town.find({story, 0});
        REQUIRE(home);
        const auto& door = visits.m_town.doors.at(*home);
        REQUIRE(door.model == std::numeric_limits<std::size_t>::max());
        const auto& people = visits.m_stories.at(story).residents;
        // The first wagon on each map has the same seed. Reuse this one
        // so the only difference between the visits is the story resident.
        const auto face = [&](std::string_view id) {
            const auto it = std::ranges::find(people, id, &game::StoryResident::id);
            REQUIRE(it != people.end());
            visits.m_town.homes.at(*home) = {story, static_cast<std::size_t>(it - people.begin())};
            REQUIRE(visits.open(*home, nullptr));
            CHECK(visits.m_room->decor.seed == door.seed);
            const auto& map = visits.m_room->plan.map;
            const auto sprites = assets::buildMonsterSprites(
                &map.geometry, map.state.monsters, play.m_catalog->monsters(), play.m_catalog->frames(), 0);
            REQUIRE(sprites.size() == 1);
            visits.leave(false);
            return sprites.front().face % assets::kFaceCount;
        };
        const auto washer = face("washer");
        const auto sand = face("sand");
        const auto runner = face("runner");
        CHECK(washer != sand);
        CHECK(washer != runner);
        CHECK(sand != runner);
        const auto watch = face("watch");
        CHECK(face("grain") != watch);
        CHECK(face("sand") == sand);
        CHECK(face("washer") == washer);
    }

    static void visitMusic(InGame& play) {
        makeParty(play);
        auto& visits = *play.m_visits;
        const auto home = visits.m_town.find({visits.m_pages.at(0), 0});
        REQUIRE(home);
        // Use a short generated effect as the only track. No external
        // soundtrack or sound device is needed to reach the end of the file.
        const test::TempDir tracks;
        const auto* map = play.m_catalog->mapStats().find(play.m_world.mapFile());
        REQUIRE(map);
        REQUIRE(map->track > 0);
        const auto sound = audio::foley(audio::Foley::Heel);
        REQUIRE(sound);
        tracks.write(std::to_string(map->track) + ".wav", *sound);
        const auto mixer = audio::Mixer::open(true);
        REQUIRE(mixer);
        MusicPlayer music(mixer.get(), tracks.path(), {});
        play.setMusic(&music);
        REQUIRE(play.update(0).ok());
        REQUIRE(music.track() == map->track);
        const auto flags = play.m_world.storyFlags();
        const auto time = play.m_world.clock().ticks();
        const auto checkTrack = [&] {
            mixer->update(.05f);
            const auto before = mixer->musicTime();
            REQUIRE(before);
            REQUIRE(*before > 0);
            REQUIRE(play.update(.05f).ok());
            CHECK(mixer->musicTime() == before);
            mixer->update(3);
            REQUIRE(mixer->musicEnded());
            REQUIRE(play.update(.05f).ok());
            CHECK_FALSE(mixer->musicEnded());
            CHECK(music.track() == map->track);
            CHECK(play.m_world.clock().ticks() == time);
            CHECK(play.m_world.storyFlags() == flags);
        };
        REQUIRE(visits.open(*home, nullptr));
        visits.use(Visits::Target::Talk);
        REQUIRE(visits.m_node);
        checkTrack();
        REQUIRE(play.handleEvent({.type = platform::Event::Type::KeyDown, .key = platform::Key::Escape}));
        REQUIRE_FALSE(visits.m_node);
        REQUIRE(play.handleEvent({.type = platform::Event::Type::KeyDown, .key = platform::Key::L}));
        REQUIRE(visits.m_journal);
        checkTrack();
        play.setMusic(nullptr);
    }

    static void roomSounds(InGame& game, audio::Mixer& mixer) {
        makeParty(game);
        auto& visits = *game.m_visits;
        const auto home = visits.m_town.find({visits.m_pages.at(0), 0});
        REQUIRE(home);
        using Key = platform::Key;
        using Type = platform::Event::Type;
        const auto key = [&](Key k, bool down = true) {
            return game.handleEvent({.type = down ? Type::KeyDown : Type::KeyUp, .key = k});
        };
        const auto& steps = game.m_soundRules.steps;
        const auto step = game.m_soundBank->wave(steps.wood);
        mixer.loop(0, step);
        REQUIRE(mixer.volumeOf(0) > 0);
        visits.journal(true);
        CHECK(mixer.volumeOf(0) == 0);
        REQUIRE(key(Key::Escape));
        REQUIRE_FALSE(visits.active());
        REQUIRE(game.update(0).ok());
        CHECK(mixer.volumeOf(0) == 0);

        mixer.loop(0, step);
        REQUIRE(mixer.volumeOf(0) > 0);
        REQUIRE(visits.open(*home, nullptr));
        CHECK(mixer.volumeOf(0) == 0);
        CHECK(mixer.volumeOf(1) > 0); // local door
        mixer.update(2);
        CHECK(mixer.volumeOf(1) == 0);
        const auto& feet = visits.m_room->body.placement.position;
        const auto start = feet;
        REQUIRE(key(Key::S));
        REQUIRE(game.update(.001f).ok());
        CHECK(feet == start);
        CHECK(mixer.volumeOf(2) == 0);
        REQUIRE(game.update(.1f).ok());
        REQUIRE(feet.y < start.y);
        REQUIRE(mixer.volumeOf(2) > 0);
        REQUIRE(game.update(.001f).ok());
        CHECK(mixer.volumeOf(2) > 0); // still moving between two physics ticks
        REQUIRE(game.update(.25f).ok());
        const auto wall = feet;
        REQUIRE(game.update(.1f).ok());
        CHECK(glm::distance(feet, wall) < .1f);
        CHECK(mixer.volumeOf(2) == 0); // key still held against the door
        REQUIRE(key(Key::S, false));
        REQUIRE(key(Key::W));
        game.m_settings.walkSound = false;
        REQUIRE(game.update(.05f).ok());
        CHECK(feet.y > wall.y);
        CHECK(mixer.volumeOf(2) == 0);
        game.m_settings.walkSound = true;
        REQUIRE(game.update(.05f).ok());
        REQUIRE(mixer.volumeOf(2) > 0);
        mixer.setSoundVolume(0);
        REQUIRE(game.update(.05f).ok());
        mixer.setSoundVolume(1);
        CHECK(mixer.volumeOf(2) == 0);
        REQUIRE(game.update(.05f).ok());
        REQUIRE(mixer.volumeOf(2) > 0);
        REQUIRE(key(Key::L));
        CHECK(mixer.volumeOf(2) == 0);
        REQUIRE(key(Key::Escape));
        REQUIRE(key(Key::W));
        REQUIRE(game.update(.05f).ok());
        REQUIRE(mixer.volumeOf(2) > 0);
        visits.use(Visits::Target::Clue);
        REQUIRE(visits.m_inspecting);
        CHECK(mixer.volumeOf(2) == 0);
        REQUIRE(key(Key::Escape));
        REQUIRE(key(Key::W));
        REQUIRE(game.update(.05f).ok());
        REQUIRE(mixer.volumeOf(2) > 0);
        visits.use(Visits::Target::Talk);
        REQUIRE(visits.m_node);
        CHECK(mixer.volumeOf(2) == 0);
        REQUIRE(key(Key::Escape));
        REQUIRE(key(Key::W));
        REQUIRE(game.update(.05f).ok());
        REQUIRE(mixer.volumeOf(2) > 0);
        REQUIRE(key(Key::Escape));
        CHECK_FALSE(visits.active());
        CHECK(mixer.volumeOf(2) == 0);
        CHECK(mixer.volumeOf(1) > 0);
        REQUIRE(game.update(0).ok());
        CHECK(mixer.volumeOf(0) == 0);
    }

    static void thunderGreeting(InGame& play, audio::Mixer& mixer) {
        makeParty(play);
        auto& visits = *play.m_visits;
        const auto home = visits.m_town.find({visits.m_pages.at(0), 0});
        REQUIRE(home);
        REQUIRE(play.m_localWeather);
        const auto flags = play.m_world.storyFlags();
        const auto now = play.m_world.clock().ticks();
        const auto press = [&](platform::Key key) {
            REQUIRE(play.handleEvent({.type = platform::Event::Type::KeyDown, .key = key}));
            REQUIRE(play.handleEvent({.type = platform::Event::Type::KeyUp, .key = key}));
        };

        // A real bolt below the persistent storm threshold. Start the first
        // greeting just before the flash and reopen it as the clap arrives.
        constexpr double peak = 2487. / 128.;
        play.m_camera.position = Vec3(0, 0, 100);
        const rules::WeatherNow rain{.cover = 1, .cloudSize = 1, .rain = .55f, .arid = 1};
        play.m_localWeather->update(play, rain, peak - .25, 0);
        const auto& air = play.m_options.sky.atmosphere;
        REQUIRE(visits.open(*home, nullptr));
        visits.use(Visits::Target::Talk);
        REQUIRE(visits.m_node);
        const auto& notes = visits.resident().weather;
        REQUIRE(visits.m_weatherNote == &notes.at("rain"));
        REQUIRE(play.update(.25f).ok());
        REQUIRE(air.events.x > 0);
        CHECK(visits.m_weatherNote == &notes.at("rain"));
        press(platform::Key::Escape);
        for (int i = 0; i < 12; ++i)
            REQUIRE(play.update(.1f).ok());
        REQUIRE(air.events.x == 0);
        REQUIRE(air.weather.x > .06f);
        REQUIRE(air.weather.x < .65f);
        REQUIRE(play.m_localWeather->thunderImpulse() > .9f);
        REQUIRE(mixer.volumeOf(StormEcho::kVoice) > 0);
        visits.use(Visits::Target::Talk);
        REQUIRE(visits.m_node);
        CHECK(visits.m_weatherNote == &notes.at("thunder"));
        press(platform::Key::F2);
        CHECK(visits.weatherLine() == notes.at("thunder").in(visits.m_russian));
        for (int i = 0; i < 32; ++i)
            REQUIRE(play.update(.1f).ok());
        REQUIRE(play.m_localWeather->thunderImpulse() == 0);
        CHECK(visits.m_weatherNote == &notes.at("thunder"));
        press(platform::Key::Escape);
        visits.use(Visits::Target::Talk);
        CHECK(visits.m_weatherNote == &notes.at("rain"));
        CHECK(play.m_world.storyFlags() == flags);
        CHECK(play.m_world.clock().ticks() == now);
    }

    static void dampAfterVisit(InGame& play) {
        makeParty(play);
        play.m_camera.position = Vec3(0, 0, 8000);
        LocalWeather weather;
        const rules::WeatherNow rain{.cover = 1, .cloudSize = 1, .rain = 1, .arid = 1};
        // At a late game time the two sums can differ by a fraction of a tick.
        constexpr double street = 16'543'210.5;
        weather.update(play, rain, street, 15);
        const auto& air = play.m_options.sky.atmosphere;
        REQUIRE(air.damp > .45f);
        const float outside = air.damp;
        for (int i = 0; i < 128; ++i)
            weather.atWindow(play, .015f);
        REQUIRE(air.exposure == 0);
        const float skin = air.damp;
        const float ground = play.m_wet;
        REQUIRE(skin > 0);
        CHECK(skin < outside);
        REQUIRE(ground > 0);
        weather.update(play, rain, street, 0);
        CHECK(air.damp == skin);
        CHECK(play.m_wet == ground);
        // Moving the game clock back by one real tick still clears the sample.
        weather.update(play, rain, street - 1. / 128., 0);
        CHECK(air.damp == 0);
        CHECK(play.m_wet == 0);
    }

    static void shelteredThunder(InGame& play, audio::Mixer& mixer) {
        makeParty(play);
        // Put the listener just under the broadest roof of the starting town.
        const auto roofs = play.m_view->weatherRoofs();
        REQUIRE_FALSE(roofs.empty());
        const auto& roof = *std::ranges::max_element(roofs, {}, [](const auto& face) {
            return std::abs(glm::cross(face[1] - face[0], face[2] - face[0]).z);
        });
        play.m_camera.position = (roof[0] + roof[1] + roof[2]) / 3.f - Vec3(0, 0, 6);
        LocalWeather weather;
        const rules::WeatherNow storm{.cover = 1, .cloudSize = 1, .rain = 1, .arid = 1};
        constexpr double peak = 48'649'082. / 128.; // the New Sorpigal flash
        weather.update(play, storm, peak, 0);
        const auto& air = play.m_options.sky.atmosphere;
        REQUIRE(air.events.x > 0);
        REQUIRE(air.exposure == 0);
        StormEcho outside;
        REQUIRE_FALSE(outside.update(peak, air));
        weather.update(play, storm, peak + 1, 1);
        const auto clap = outside.update(peak + 1, air);
        REQUIRE(clap);
        const auto attack = mixer.volumeOf(StormEcho::kVoice);
        const float full = clap->volume * mixer.soundVolume();
        CHECK(attack > full * .63f);
        CHECK(attack < full * .72f);
        // Standing still under cover must not sound like walking in after the attack.
        weather.update(play, storm, peak + 1.25, .25);
        REQUIRE(air.exposure == 0);
        CHECK(mixer.volumeOf(StormEcho::kVoice) == doctest::Approx(attack));
    }

    static void walk(InGame& game, audio::SoundBank& bank, const rules::SoundRules& sounds) {
        makeParty(game);
        auto& visits = *game.m_visits;
        REQUIRE(visits.m_pages.size() == 2);
        const auto& first = visits.m_stories.at(visits.m_pages[0]);
        REQUIRE_FALSE(first.residents.empty());
        const auto index = visits.m_town.find({visits.m_pages[0], 0});
        REQUIRE(index.has_value());
        const auto& door = visits.m_town.doors.at(*index);
        CHECK(door.model == std::numeric_limits<std::size_t>::max());
        auto& world = game.m_world;
        const auto street = world.party();
        const auto ticks = world.clock().ticks();
        const auto flags = world.storyFlags();
        // An added threshold can be directly in front of an unrelated
        // distant shop. The hover label must belong to what will open.
        const auto originalCamera = game.m_camera;
        game.m_camera.position = door.approach + Vec3(0, 0, game.m_movement.eyeHeight);
        const auto aim = door.centre - game.m_camera.position;
        game.m_camera.yaw = std::atan2(aim.y, aim.x);
        game.m_camera.pitch = std::atan2(aim.z, glm::length(Vec2(aim)));
        REQUIRE(game::pickBuildingDoor(visits.m_town.doors, world.collider(), game.m_camera.position,
                                       game.pointed(), game.m_movement.reach) == index);
        const auto behind = world.pointed(game.m_camera.position, game.pointed(), game.m_movement.reach);
        CHECK(behind.distance > game.m_movement.reach);
        game.m_camera = originalCamera;
        REQUIRE(visits.open(*index, nullptr));
        REQUIRE(visits.m_room);
        CHECK(visits.m_room->keeper);
        REQUIRE(visits.m_room->clue.has_value());
        CHECK(visits.m_room->clue->x * visits.m_room->portraitEye().x < 0);
        REQUIRE(visits.m_room->plan.map.state.monsters.size() == 1);
        CHECK(visits.m_room->plan.map.state.monsters.front().sector == 1);
        const auto start = visits.m_room->body.placement.position;
        using Key = platform::Key;
        using Type = platform::Event::Type;
        const auto key = [&](Key k, bool down = true) {
            return game.handleEvent({.type = down ? Type::KeyDown : Type::KeyUp, .key = k});
        };
        REQUIRE(key(Key::W));
        REQUIRE(game.update(0.14f).ok());
        CHECK(visits.m_room->body.placement.position.y > start.y);
        const auto step = visits.m_room->body.placement.position;
        REQUIRE(key(Key::L));
        CHECK(visits.m_journal);
        REQUIRE(key(Key::F3));
        CHECK(visits.m_observations);
        REQUIRE(key(Key::F3));
        CHECK_FALSE(visits.m_observations);
        REQUIRE(game.update(0.1f).ok());
        CHECK(visits.m_room->body.placement.position == step);
        CHECK(visits.leads().size() == 1);
        REQUIRE(key(Key::Enter));
        REQUIRE(visits.m_mark.has_value());
        REQUIRE(key(Key::Tab));
        CHECK(visits.m_page == 1);
        REQUIRE(key(Key::Escape));
        CHECK_FALSE(visits.m_journal);
        REQUIRE(game.update(0.1f).ok());
        CHECK(visits.m_room->body.placement.position.y == step.y);
        const auto delta = *visits.m_room->clue - visits.m_room->camera.position;
        const auto level = glm::normalize(Vec3(delta.x, delta.y, 0));
        CHECK(visits.target(level) == Visits::Target::Clue);
        visits.use(Visits::Target::Clue);
        REQUIRE(visits.m_node);
        CHECK(visits.m_inspecting);
        const auto savedKeys = game.m_controls.keys();
        auto remapped = savedKeys;
        remapped.lookUp = Binding::ofKey(Key::Enter);
        remapped.lookDown = Binding::ofKey(Key::Space);
        remapped.zoomIn = Binding::ofKey(Key::Digit1);
        remapped.zoomOut = Binding::ofKey(Key::Digit2);
        game.m_controls.setKeys(remapped);
        const auto* clue = visits.m_node;
        for (const auto k : {Key::Enter, Key::Space, Key::Digit1, Key::Digit2}) {
            const platform::Event repeat{.type = Type::KeyDown, .key = k, .repeat = true};
            REQUIRE(game.m_controls.repeats(repeat));
            REQUIRE(game.handleEvent(repeat));
            REQUIRE(visits.m_node == clue);
        }
        game.m_controls.setKeys(savedKeys);
        REQUIRE(key(Key::Escape));
        CHECK_FALSE(visits.m_node);
        CHECK(world.storyFlags() == flags);
        auto& air = game.m_options.sky.atmosphere;
        air.active = true;
        air.weather = Vec4(0.4f, 0, 0, 0);
        air.cover = 0.8f;
        air.events = Vec4(0);
        visits.use(Visits::Target::Talk);
        REQUIRE(visits.m_node);
        CHECK(visits.m_room->focus.to.mode == assets::Attention::Player);
        CHECK(visits.m_room->focus.to.point == visits.m_room->portraitEye());
        const auto& rain = visits.resident().weather.at("rain");
        CHECK(visits.weatherLine() == rain.in(visits.m_russian));
        // A sudden flash cannot replace the words of a greeting in progress.
        air.events.x = 1;
        CHECK(visits.weatherLine() == rain.in(visits.m_russian));
        REQUIRE(key(Key::F2));
        CHECK(visits.weatherLine() == rain.in(visits.m_russian));
        REQUIRE(key(Key::Escape));
        CHECK(visits.m_room->guideUntil > visits.m_room->time + 5);
        visits.use(Visits::Target::Talk);
        CHECK(visits.weatherLine() == visits.resident().weather.at("thunder").in(visits.m_russian));
        REQUIRE_FALSE(visits.story().options(*visits.m_node, world.storyFlags()).empty());
        REQUIRE(key(Key::Digit1));
        CHECK(visits.story().met(visits.resident(), world.storyFlags()));
        CHECK(visits.m_room->focus.to.mode == assets::Attention::Clue);
        CHECK(visits.m_room->focus.to.point == *visits.m_room->clue);
        CHECK(visits.m_room->focus.revision > 1);
        if (visits.m_node)
            REQUIRE(key(Key::Escape));
        // With the same rain at the same address, a different outcome
        // changes the memory. A thunderstorm still takes precedence.
        const auto progress = world.storyFlags();
        for (const auto& [ending, greeting] :
             {std::pair{"end_bond", "at_the_table"}, std::pair{"end_quiet", "at_the_step"},
              std::pair{"end_open", "at_the_hook"}}) {
            world.storyFlags() = progress;
            world.storyFlags().insert(std::string("last_post.") + ending);
            const auto saved = world.storyFlags();
            for (const std::string_view weather : {"rain", "thunder"}) {
                air.events.x = weather == "thunder" ? 1.f : 0.f;
                visits.use(Visits::Target::Talk);
                REQUIRE(visits.m_node);
                REQUIRE(visits.m_node->id == greeting);
                const auto note = visits.m_node->weather.find(weather);
                REQUIRE(note != visits.m_node->weather.end());
                CHECK(visits.m_weatherNote == &note->second);
                CHECK(visits.weatherLine() == note->second.in(visits.m_russian));
                REQUIRE(key(Key::F2));
                CHECK(visits.weatherLine() == note->second.in(visits.m_russian));
                REQUIRE(key(Key::F2));
                REQUIRE(key(Key::Escape));
                CHECK(world.storyFlags() == saved);
            }
        }
        air.events.x = 0;
        world.storyFlags() = progress;
        REQUIRE(key(Key::Escape));
        CHECK_FALSE(visits.active());
        CHECK(world.party().position == street.position);
        CHECK(world.party().yaw == street.yaw);
        CHECK(world.clock().ticks() == ticks);
        CHECK(world.house() == nullptr);
        CHECK_FALSE(game.m_controls.takeAction());
        CHECK_FALSE(game.m_controls.takeTrigger());
        CHECK_FALSE(game.m_controls.takeAttack(0));
        CHECK(game.m_controls.motion().forward == 0);
        // The lantern is on the other side of the room. Its hinge and
        // thaw are heard once per action, never on a redraw or translation.
        const auto pilot = visits.m_town.find({visits.m_pages[1], 0});
        REQUIRE(pilot.has_value());
        REQUIRE(visits.open(*pilot, nullptr));
        REQUIRE(visits.m_room->clue);
        for (auto answer : {Key::Digit1, Key::Digit2}) {
            visits.use(Visits::Target::Talk);
            REQUIRE(visits.m_node);
            REQUIRE(visits.m_node->gesture == game::StoryGesture::WetLeft);
            auto& room = *visits.m_room;
            CHECK(room.focus.lowerAfter < 0);
            const float held = answer == Key::Digit1 ? .8f : .13f;
            visits.update(held);
            REQUIRE(key(answer));
            REQUIRE(visits.m_node);
            CHECK(room.focus.lowerAfter == doctest::Approx(held));
            CHECK(room.speechLength - room.speaking == doctest::Approx(held).epsilon(.0001));
            visits.update(.1f);
            REQUIRE(key(Key::F2));
            REQUIRE(key(answer));
            CHECK(room.focus.lowerAfter == doctest::Approx(held));
            CHECK(room.time - room.lineStart == doctest::Approx(.1));
            REQUIRE(key(Key::Escape));
            CHECK(room.focus.lowerAfter < 0);
        }
        CHECK(visits.m_room->clue->x * visits.m_room->portraitEye().x < 0);
        visits.use(Visits::Target::Clue);
        REQUIRE(visits.m_node);
        CHECK(visits.m_room->decor.phase.empty());
        REQUIRE(key(Key::Digit2));
        REQUIRE(visits.m_node);
        CHECK(visits.m_room->decor.phase == "frost_hook");
        REQUIRE(key(Key::Escape));
        REQUIRE(visits.m_room);
        CHECK_FALSE(visits.m_node);
        CHECK(visits.m_room->decor.phase.empty());

        auto mixer = audio::Mixer::open(true);
        REQUIRE(mixer);
        game.m_mixer = mixer.get();
        visits.use(Visits::Target::Clue);
        REQUIRE(visits.m_node);
        CHECK(mixer->playing() == 0);
        REQUIRE(key(Key::Digit2));
        REQUIRE(visits.m_node);
        CHECK(visits.m_node->foley == "hinge");
        CHECK(visits.m_room->decor.phase == "frost_hook");
        CHECK(mixer->playing() == 1);
        const double startOfLine = visits.m_room->lineStart;
        REQUIRE(game.update(.07f).ok());
        mixer->update(2);
        REQUIRE(key(Key::F2));
        // Wind and rain already run on the first frame in the room.
        // Count those separately so a duplicated action cannot hide in them.
        std::size_t background = 0;
        for (int channel : {-6, -7, -8})
            if (mixer->volumeOf(channel) > 0)
                ++background;
        CHECK(mixer->playing() == background);
        CHECK(mixer->volumeOf(-4) == 0);
        CHECK(visits.m_room->lineStart == startOfLine);
        REQUIRE(key(Key::Digit1));
        REQUIRE(visits.m_node);
        CHECK(visits.m_room->lineStart > startOfLine);
        CHECK(visits.m_node->foley == "thaw");
        CHECK(visits.m_room->decor.phase == "border");
        CHECK(mixer->playing() == background + 1);
        CHECK(mixer->volumeOf(-4) > 0);
        // There are no numbered choices on this result. Further number
        // keys must not close the reply or cut the effect short.
        const auto* result = visits.m_node;
        REQUIRE(key(Key::Digit1));
        REQUIRE(key(Key::Digit4));
        REQUIRE(visits.m_node == result);
        visits.m_buttons.push_back({game.m_pointer, {16, 16}, -1});
        REQUIRE(visits.input({.type = Type::MouseDown, .clicks = 2, .button = platform::MouseButton::Left}));
        REQUIRE(visits.m_node == result);
        CHECK(mixer->playing() == background + 1);
        REQUIRE(key(Key::Escape));
        CHECK(mixer->playing() == background);
        CHECK(mixer->volumeOf(-4) == 0);
        REQUIRE(key(Key::Escape));
        CHECK_FALSE(visits.active());
        game.m_mixer = nullptr;
        // A new save in this same application must not inherit a tracked
        // resident the new party has not heard of.
        world.storyFlags() = flags;
        visits.m_mark = game::Address{visits.m_pages[0], 1};
        auto load = visits.load();
        CHECK_FALSE(visits.m_mark);
        CHECK(load != nullptr);
        // The temple's original house must be ready on the very frame
        // that ends the walk to the keeper. Otherwise a street frame
        // flashes through the doorway and Escape can open the wrong menu.
        const auto& doors = visits.m_town.doors;
        const auto temple = std::ranges::find_if(doors, [](const auto& d) {
            return d.house == 69 && d.safe && d.map.empty() && !d.ambiguous && !d.sharedFace;
        });
        REQUIRE(temple != doors.end());
        game.setSounds(&bank, mixer.get(), sounds);
        world.runEvent(temple->event);
        const auto* house = world.house();
        REQUIRE(house != nullptr);
        const auto beforeEntry = mixer->playing();
        REQUIRE(visits.open(static_cast<std::size_t>(temple - doors.begin()), house));
        CHECK(mixer->playing() > beforeEntry);
        CHECK(world.takeSounds().empty()); // the door and greeting have already been played
        CHECK(mixer->volumeOf(1) == 0);    // no local door over the original one
        auto& room = *visits.m_room;
        room.body.placement.position.y = room.decor.size.y - 170;
        room.camera.position = room.body.placement.position + Vec3(0, 0, game.m_movement.eyeHeight);
        REQUIRE(visits.target(room.camera.forward()) == Visits::Target::Talk);
        const auto purse = world.roster().gold;
        REQUIRE(key(Key::W));
        REQUIRE(game.update(.05f).ok());
        REQUIRE(mixer->volumeOf(2) > 0);
        REQUIRE(key(Key::Space));
        REQUIRE(game.update(.05f).ok());
        REQUIRE_FALSE(visits.active());
        CHECK(mixer->volumeOf(2) == 0);
        CHECK(world.house() == house);
        CHECK(world.clock().ticks() == ticks);
        CHECK(game.m_houseScreen != nullptr);
        CHECK(game.m_screenHouse == house->number);
        CHECK(world.roster().gold == purse);
        REQUIRE(key(Key::Space, false));
        REQUIRE(key(Key::Escape));
        CHECK(world.house() == nullptr);
        CHECK_FALSE(game.m_menu);
        REQUIRE(game.update(0).ok());
        CHECK(mixer->volumeOf(0) == 0);
        CHECK(mixer->volumeOf(2) == 0);
        game.m_mixer = nullptr;

        // Take the door on the peak of a storm in New Sorpigal. The room
        // advances the weather by 16 ticks while the party clock stands still.
        constexpr auto storm = 48'649'066ULL;
        world.clock().setTicks(storm);
        // Start this observation without the time spent in the earlier rooms.
        REQUIRE(game.adoptView(std::move(game.m_view)).ok());
        game.m_skyTicks = game.m_wornTicks = game.m_drownTicks = storm;
        REQUIRE(game.update(0).ok());
        REQUIRE(air.active);
        REQUIRE(air.exposure > 0);
        const auto exposure = air.exposure;
        const auto before = air.seconds;
        const auto clouds = game.m_options.sky.cloudSeconds;
        REQUIRE(visits.open(*index, nullptr));
        auto& doorway = *visits.m_room;
        doorway.body.placement.yaw = -doorway.plan.yaw;
        REQUIRE(game.update(.0625f).ok());
        REQUIRE(air.exposure == 0);
        REQUIRE(visits.target(doorway.camera.forward()) == Visits::Target::Exit);
        REQUIRE(key(Key::Space));
        REQUIRE(game.update(.0625f).ok());
        REQUIRE_FALSE(visits.active());
        CHECK(air.exposure == exposure);
        CHECK(air.seconds == before + .125f);
        CHECK(game.m_options.sky.cloudSeconds == clouds + .125);
        CHECK(air.events.x > .98f);
        CHECK(world.clock().ticks() == storm);
        CHECK(world.party().position == street.position);
        CHECK(game.lastSteps() == 0);
        (void)key(Key::Space, false);

        // Reopen the journal on either side before the next weather tick.
        game.m_mixer = mixer.get();
        const auto peak = air;
        const auto wet = game.m_wet;
        const auto readings = [&](float expected) {
            CHECK(air.exposure == expected);
            visits.journal(true); // the street shortcut needs a rendered outdoor view
            REQUIRE(key(Key::F3));
            REQUIRE(visits.m_observations);
            REQUIRE(game.update(0).ok());
            CHECK(air.exposure == expected);
            CHECK(air.seconds == peak.seconds);
            CHECK(air.events == peak.events);
            CHECK(air.damp == peak.damp);
            CHECK(game.m_wet == wet);
            CHECK(mixer->volumeOf(StormEcho::kVoice) == 0);
            REQUIRE(key(Key::Escape));
        };
        REQUIRE(visits.open(*index, nullptr));
        readings(0);
        REQUIRE(key(Key::Escape));
        readings(exposure);
        CHECK(world.clock().ticks() == storm);
        CHECK(game.m_options.sky.cloudSeconds == clouds + .125);

        // The pending clap crosses the threshold once, even if the same
        // street frame is sampled again while the clock is stopped.
        world.clock().setTicks(storm + 90);
        CHECK(game.update(0).ok());
        CHECK(mixer->volumeOf(StormEcho::kVoice) == 0);
        world.clock().setTicks(storm + 96);
        CHECK(game.update(0).ok());
        const float outside = mixer->volumeOf(StormEcho::kVoice);
        REQUIRE(outside > 0);
        // A ringing clap crosses the sill without another attack. Coming
        // back out before the tail dies restores its outdoor level.
        REQUIRE(visits.open(*index, nullptr));
        REQUIRE(game.update(.25f).ok());
        const float inside = mixer->volumeOf(StormEcho::kVoice);
        CHECK(inside < .72f * outside);
        CHECK(inside > .63f * outside);
        REQUIRE(key(Key::Escape));
        world.clock().setTicks(storm + 128);
        REQUIRE(game.update(0).ok());
        CHECK(mixer->volumeOf(StormEcho::kVoice) > inside);
        CHECK(mixer->volumeOf(StormEcho::kVoice) <= outside);
        mixer->stop(StormEcho::kVoice);
        CHECK(game.update(0).ok());
        CHECK(mixer->volumeOf(StormEcho::kVoice) == 0);

        // After a load, walking through a door can be the first input,
        // before a single simulation step outdoors.
        world.clock().setTicks(storm);
        REQUIRE(game.adoptView(std::move(game.m_view)).ok());
        CHECK(air.active);
        CHECK(air.exposure > 0);
        CHECK(air.seconds == before);
        REQUIRE(visits.open(*index, nullptr));
        REQUIRE(game.update(.0625f).ok());
        CHECK(air.exposure == 0);
        CHECK(air.seconds == before + .0625f);
        CHECK(mixer->volumeOf(-7) > 0);
        CHECK(mixer->volumeOf(-6) == 0);
        CHECK(world.clock().ticks() == storm);
        REQUIRE(key(Key::Escape));
        CHECK(air.exposure == exposure);

        // The settings can be applied after the map, including a switch
        // back to Modern before the party takes a step.
        auto settings = game.m_settings;
        settings.soundVolume = 100;
        settings.modernGraphics = false;
        game.setSettings(settings);
        CHECK_FALSE(air.active);
        CHECK(mixer->volumeOf(-7) == 0);
        settings.modernGraphics = true;
        game.setSettings(settings);
        CHECK(air.active);
        CHECK(air.seconds == before + .0625f);
        const auto drift = game.m_options.sky.cloudSeconds;
        game.setTicks(storm + 128 * 60);
        CHECK(game.m_options.sky.cloudSeconds == drift);
        CHECK(air.seconds == before + 60.0625f);

        // An actual map transition silences the old street immediately.
        game.setTicks(storm);
        REQUIRE(visits.open(*index, nullptr));
        REQUIRE(game.update(.0625f).ok());
        REQUIRE(key(Key::Escape));
        REQUIRE(mixer->volumeOf(-7) > 0);
        REQUIRE(mixer->once(StormEcho::kVoice, audio::thunder(0, false)));
        game.beginMapChange();
        CHECK(mixer->volumeOf(-7) == 0);
        CHECK(mixer->volumeOf(StormEcho::kVoice) == 0);
        game.m_mixer = nullptr;
    }
};

TEST_CASE("Visits: dialogue keeps the eyes and both hands clear of the reply panel") {
    VisitCheck::portrait();
}

TEST_CASE("Replacing a game stops its world loops only after a successful load" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    const auto catalog = assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    const auto maps = game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    VisitCheck::replaceGame(catalog.value(), maps.value(), rules.value());
}

static void checkStreet(void (*verify)(InGame&, const render::Renderer&, IVec2), const char* map = nullptr) {
    const auto dir = *test::dataPath();
    const auto rules = rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(rules.ok());
    auto catalog = assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    auto platform = platform::Platform::create();
    REQUIRE(platform.ok());
    auto window = platform::Window::create({.title = "mm6r", .size = {640, 480}, .hidden = true});
    REQUIRE(window.ok());
    auto renderer = render::Renderer::create(*window.value());
    REQUIRE(renderer.ok());
    auto bank = audio::SoundBank::open(dir);
    REQUIRE(bank.ok());
    const auto mixer = audio::Mixer::open(true);
    REQUIRE(mixer);
    const auto& r = rules.value();
    auto start = r.newGame;
    if (map)
        start.map = map;
    auto play = InGame::start(catalog.value(), maps.value(), r, start, InGame::Opening::Create);
    REQUIRE(play.ok());
    play.value()->setSounds(&bank.value(), mixer.get(), r.sounds);
    verify(*play.value(), *renderer.value(), window.value()->pixelSize());
}

TEST_CASE("Visits: observations need the right weather and a view of the court") {
    VisitCheck::courtNotes();
}

TEST_CASE("Visits: confirmation at Castle Ironfist continues into the throne room once" *
          doctest::skip(!test::hasData() || test::environment("MM6R_TEST_METAL") != "1")) {
    checkStreet(VisitCheck::castle, "outd3.odm");
}

TEST_CASE("Visits: stone footsteps follow the displayed paving and leave roofs alone" *
          doctest::skip(!test::hasData() || test::environment("MM6R_TEST_METAL") != "1")) {
    checkStreet(VisitCheck::paving);
}

TEST_CASE("Visits: the three fountains keep separate voices with distance falloff only in Modern" *
          doctest::skip(!test::hasData() || test::environment("MM6R_TEST_METAL") != "1")) {
    checkStreet(VisitCheck::fountains);
}

// The Noop renderer has no outdoor enhancements, so exercise the actual input path on Metal.
TEST_CASE("Visits: Space and left click reach both Sweet Water homes with empty map events" *
          doctest::skip(!test::hasData() || test::environment("MM6R_TEST_METAL") != "1")) {
    const auto dir = *test::dataPath();
    const auto rules = rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(rules.ok());
    auto catalog = assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    auto platform = platform::Platform::create();
    REQUIRE(platform.ok());
    auto window = platform::Window::create({.title = "mm6r", .size = {640, 480}, .hidden = true});
    REQUIRE(window.ok());
    auto renderer = render::Renderer::create(*window.value());
    REQUIRE(renderer.ok());
    auto start = rules.value().newGame;
    start.map = "outa1.odm";
    auto game = InGame::start(catalog.value(), maps.value(), rules.value(), start, InGame::Opening::Create);
    REQUIRE(game.ok());
    VisitCheck::emptyDoorEvents(*game.value(), *renderer.value(), window.value()->pixelSize());
}

TEST_CASE("Visits: walking, reading a clue and keeping a lead never move the party outdoors" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    auto bank = audio::SoundBank::open(dir);
    REQUIRE(bank.ok());
    SUBCASE("Walking against a door, muting, pausing and talking stop the footsteps") {
        const auto mixer = audio::Mixer::open(true);
        REQUIRE(mixer);
        game.value()->setSounds(&bank.value(), mixer.get(), r.sounds);
        VisitCheck::roomSounds(*game.value(), *mixer);
        game.value()->setSounds(nullptr, nullptr, r.sounds);
    }
    SUBCASE("A greeting opened on the delayed clap hears thunder even in moderate rain") {
        const auto mixer = audio::Mixer::open(true);
        REQUIRE(mixer);
        game.value()->setSounds(&bank.value(), mixer.get(), r.sounds);
        VisitCheck::thunderGreeting(*game.value(), *mixer);
        game.value()->setSounds(nullptr, nullptr, r.sounds);
    }
    SUBCASE("A visit preserves moisture on the party and ground at the same street tick") {
        VisitCheck::dampAfterVisit(*game.value());
    }
    SUBCASE("A stationary listener under a roof hears a sheltered attack and tail") {
        const auto mixer = audio::Mixer::open(true);
        REQUIRE(mixer);
        game.value()->setSounds(&bank.value(), mixer.get(), r.sounds);
        VisitCheck::shelteredThunder(*game.value(), *mixer);
        game.value()->setSounds(nullptr, nullptr, r.sounds);
    }
    SUBCASE("Wagon hosts with the same door seed have stable individual faces") {
        VisitCheck::wagonFaces(*game.value());
    }
    SUBCASE("An ended map track changes during a conversation and while reading the journal") {
        VisitCheck::visitMusic(*game.value());
    }
    SUBCASE("Inspecting a clue and walking to a keeper") {
        VisitCheck::walk(*game.value(), bank.value(), r.sounds);
    }
}
} // namespace mm6r::app
