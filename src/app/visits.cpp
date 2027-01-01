#include "visits.h"

#include "mm6r/app/in_game.h"
#include "mm6r/assets/surface.h"
#include "mm6r/assets/waystation.h"
#include "mm6r/core/log.h"
#include "mm6r/game/outdoor_grid.h"
#include "mm6r/game/party_motion.h"

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <numbers>
#include <set>

#include "counter_action.h"
#include "local_weather.h"
#include "visit_layout.h"

namespace mm6r::app {
namespace {
constexpr std::size_t kStation = std::numeric_limits<std::size_t>::max();
constexpr float kHalfPi = std::numbers::pi_v<float> * 0.5f;

bool localEntrance(const game::BuildingDoor& door) {
    return door.safe && !door.ambiguous && !door.sharedFace && !door.event && !door.house && door.map.empty();
}

std::optional<u8> hostKind(const rules::StreetRules& street, bool woman, u32 seed) {
    std::vector<u8> kinds;
    for (const auto& [kind, sex] : street.sexOfKind)
        if (kind > 0 && kind <= std::numeric_limits<u8>::max() && rules::isStreetKind(street, kind) &&
            (sex != 0) == woman)
            kinds.push_back(static_cast<u8>(kind));
    if (kinds.empty())
        return std::nullopt;
    return kinds[seed % kinds.size()];
}

// The game data uses a single-byte font. Do not feed bytes of a legacy
// translation to the UTF-8 shaper as though they were valid code points.
std::string label(std::string_view original, std::string_view fallback) {
    if (original.empty() || std::ranges::any_of(original, [](unsigned char c) { return c < 32 || c > 126; }))
        return std::string(fallback);
    return std::string(original);
}
} // namespace

Visits::Visits(InGame& play, const std::filesystem::path& directory)
    : m_play(play), m_text(play.m_font ? &*play.m_font : nullptr), m_russian(m_text.supportsCyrillic()) {
    std::ifstream ui(directory.parent_path() / "visits.json", std::ios::binary);
    const auto labels = nlohmann::json::parse(ui, nullptr, false);
    if (labels.is_object()) {
        for (const auto& [key, value] : labels.items())
            if (value.contains("ru") && value.contains("en") && value.at("ru").is_string() &&
                value.at("en").is_string())
                m_labels.emplace(key, game::StoryText{value.at("en").get<std::string>(),
                                                      value.at("ru").get<std::string>()});
    }
    std::error_code ec;
    std::set<std::filesystem::path> files;
    for (auto it = std::filesystem::directory_iterator(directory, ec);
         !ec && it != std::filesystem::directory_iterator{}; it.increment(ec))
        if (it->path().extension() == ".json" && it->is_regular_file(ec))
            files.insert(it->path());
    std::set<std::string> read;
    for (const auto& path : files) {
        auto parsed = game::readStory(path);
        if (!parsed) {
            core::logger("app")->warn("{}: {}", parsed.error().context, parsed.error().message);
            continue;
        }
        if (!read.insert(parsed.value().id).second)
            continue;
        if (!parsed.value().local)
            m_pages.push_back(m_stories.size());
        m_stories.push_back(std::move(parsed).value());
    }
}

std::string_view Visits::words(std::string_view key) const {
    const auto it = m_labels.find(key);
    return it == m_labels.end() ? key : std::string_view(it->second.in(m_russian));
}

std::string Visits::mapName(std::string_view file) const {
    return label(m_play.m_catalog->mapStats().nameOf(file).value_or(file), file);
}

std::unique_ptr<render::MapViewLoad> Visits::load() {
    const auto& world = m_play.m_world;
    const auto& catalog = *m_play.m_catalog;
    m_town = {};
    m_guideTime = 0;
    if (m_mark && !m_stories.at(m_mark->story)
                       .known(m_stories.at(m_mark->story).residents.at(m_mark->resident), world.storyFlags()))
        m_mark.reset();
    const auto* land = world.outdoor();
    if (!land)
        return render::MapViewLoad::indoor(catalog, *world.indoor());
    const auto ground = game::Collider::outdoor(land->geometry, catalog.decorations(), {});
    m_town = game::settle(world.mapFile(), land->geometry, world.mapEvents(), ground, world.tiles(),
                          m_play.m_movement, m_stories);
    std::vector<assets::DoorPanel> panels, stations;
    std::vector<Vec3> gardenDoors;
    // The original leaf stays in place. Authorise just the sill of a few
    // ordinary homes on mild ground with a single, unconditional house event.
    const auto garden = [&](const game::BuildingDoor& door) {
        if (door.model >= land->geometry.models.size() || !door.event || door.house % 3 != 1 ||
            !door.map.empty() || door.sharedFace || door.ambiguous || door.tower || world.snows() ||
            m_play.m_movement.radius < 33 || !assets::TimberWalls::gardenBay(door.width, door.height))
            return false;
        const auto& faces = land->geometry.models[door.model].faces;
        if (door.face >= faces.size() || faces[door.face].event != door.event ||
            !(faces[door.face].attributes & data::OdmFace::kClickable) || faces[door.face].invisible() ||
            faces[door.face].untouchable())
            return false;
        const auto* house = m_play.m_maps->houses().find(door.house);
        const auto steps = world.mapEvents().event(door.event);
        using Op = data::EvtOp;
        if (!house || !house->type.starts_with("House ") || house->exitMap || steps.size() != 2 ||
            static_cast<Op>(steps[0].op) != Op::Hint || static_cast<Op>(steps[1].op) != Op::SpeakInHouse ||
            std::ranges::count_if(faces, [](const auto& f) { return f.event != 0; }) != 1 ||
            std::ranges::any_of(m_town.doors, [&](const auto& other) {
                return &other != &door && glm::distance(other.centre, door.centre) < .01f;
            }))
            return false;
        const auto tile = game::tileSetUnder(land->geometry, world.tiles(), door.centre);
        const auto& weather = m_play.m_weatherRules;
        const auto id = tile ? rules::climateOf(weather, *tile) : std::nullopt;
        return id && !weather.climates[*id].cold && weather.climates[*id].name == "temperate";
    };
    for (const auto& door : m_town.doors) {
        if (!door.safe)
            continue;
        if (!door.added && door.model != kStation) {
            if (garden(door))
                gardenDoors.push_back(door.centre);
            continue;
        }
        const assets::DoorPanel panel{door.centre, door.outward, door.width, door.height};
        (door.model == kStation ? stations : panels).push_back(panel);
    }
    std::vector<assets::StreetMark> marks;
    for (const auto& [index, home] : m_town.homes) {
        const auto& door = m_town.doors[index];
        const auto& story = m_stories[home.story];
        marks.push_back({{door.centre, door.outward, door.width, door.height},
                         story.id + "." + story.residents[home.resident].id});
    }
    if (!m_invited && !m_pages.empty() && !stations.empty())
        m_guideTime = 9;
    auto load =
        render::MapViewLoad::outdoor(catalog, *land, world.travelRules().edge, panels, stations, marks);
    load->setGardenDoors(std::move(gardenDoors));
    return load;
}

std::optional<Vec3> Visits::wagonExit(Vec3 feet) const {
    // Classic saves and beacons predate the solid carriage. Saves round XYZ,
    // so allow one unit on the roof (the steepest pitch is one in one).
    const auto inside = feet + Vec3(0, 0, 1);
    for (const auto& door : m_town.doors) {
        if (door.model == kStation && door.safe &&
            assets::insideWaystation({door.centre, door.outward, door.width, door.height}, inside))
            return Vec3(Vec2(door.approach), feet.z);
    }
    return std::nullopt;
}

bool Visits::available() const {
    const auto& world = m_play.m_world;
    return m_play.m_options.modernGraphics && m_play.m_view && m_play.m_view->outdoorEnhancements() &&
           world.outdoor() && world.mapLoads() == m_play.m_shownLoads && !m_play.changingMap() &&
           !m_play.m_pick && !m_play.m_inspecting && !m_play.m_scroll && !m_play.windowOverWorld() &&
           !m_play.overWorld() && !world.turnBased() && !world.prompt() && !world.atEntrance() &&
           !world.houseFilm();
}

bool Visits::offersEntry(Vec3 direction) const {
    if (active() || m_play.m_world.house() || !available())
        return false;
    const auto pick = game::pickBuildingDoor(m_town.doors, m_play.m_world.collider(),
                                             m_play.m_camera.position, direction, m_play.m_movement.reach);
    if (!pick)
        return false;
    return localEntrance(m_town.doors[*pick]);
}

bool Visits::tryFocused(Vec3 direction) {
    if (!available() || active() || m_play.m_world.house())
        return false;
    const auto& world = m_play.m_world;
    const auto eye = m_play.m_camera.position;
    const float reach = m_play.m_movement.reach;
    const auto pick = game::pickBuildingDoor(m_town.doors, world.collider(), eye, direction, reach);
    if (!pick || (m_town.doors[*pick].event && !m_town.doors[*pick].sharedFace))
        return false;
    // Keep a foreground pickup or a scripted action ahead of a new door.
    // An unrelated usable object at the edge of the view, however, should
    // not steal a press aimed squarely at the new threshold.
    const auto target = world.pointed(eye, direction, reach);
    if (target.distance <= reach && (target.monster || target.item || target.content || target.house ||
                                     target.event || !target.map.empty()))
        return false;
    return tryDoor(direction, false);
}

bool Visits::tryDoor(Vec3 direction, bool used) {
    auto& world = m_play.m_world;
    if (active() || !available())
        return false;
    if (used) {
        // Respect the exact result of the map VM. A closed shop, a trap,
        // a meeting on the street or a map exit never opens a substitute.
        const auto hit = world.actedFace();
        if (!hit)
            return false;
        const auto* house = world.house();
        // Some real door panels still carry an event number even though
        // there is no such script on the map (outa1, 50 and 51). The action
        // consumed the input. Only the exact unscripted panel may admit us.
        if (!house && (!hit->event || !world.mapEvents().event(hit->event).empty()))
            return false;
        for (std::size_t i = 0; i < m_town.doors.size(); ++i) {
            const auto& door = m_town.doors[i];
            if (hit->model != door.model || hit->face != door.face)
                continue;
            if (house && hit->event == door.event && door.map.empty())
                return open(i, house);
            if (!house && !door.added && localEntrance(door))
                return open(i, nullptr);
        }
        return false;
    }
    if (world.house())
        return false;
    const auto pick = game::pickBuildingDoor(m_town.doors, world.collider(), m_play.m_camera.position,
                                             direction, m_play.m_movement.reach);
    if (!pick)
        return false;
    const auto& door = m_town.doors[*pick];
    if (!door.safe || !door.map.empty() || door.ambiguous)
        return false;
    if (door.sharedFace) {
        const auto& models = world.outdoor()->geometry.models;
        if (door.model >= models.size() || *door.sharedFace >= models[door.model].faces.size())
            return false;
        const auto& primary = models[door.model].faces[*door.sharedFace];
        if (!door.event || primary.event != door.event || primary.invisible() ||
            !(primary.attributes & data::OdmFace::kClickable))
            return false;
        world.runEvent(door.event);
        if (available() && world.house())
            (void)open(*pick, world.house());
        return true;
    }
    return localEntrance(door) && open(*pick, nullptr);
}

bool Visits::confirmedDoor(const game::World::OutdoorFace& hit) {
    // The VM already continued the castle event. Keep its actual house
    // and queued sounds. Never run the door again or replace a redirection.
    const auto& world = m_play.m_world;
    const auto* house = world.house();
    if (!house || active() || !available() || world.actedFace() != hit)
        return false;
    for (std::size_t i = 0; i < m_town.doors.size(); ++i) {
        const auto& door = m_town.doors[i];
        if (door.model == hit.model && door.face == hit.face && door.event == hit.event)
            return door.safe && door.map.empty() && !door.ambiguous && !door.sharedFace &&
                   door.house == house->number && open(i, house);
    }
    return false;
}

bool Visits::open(std::size_t index, const data::House* native) {
    if (index >= m_town.doors.size() || active())
        return false;
    const auto& door = m_town.doors[index];
    auto room = std::make_unique<Room>();
    room->door = index;
    room->native = native != nullptr;
    const game::StoryResident* person = nullptr;
    if (const auto home = m_town.homes.find(index); home != m_town.homes.end() && !native) {
        room->occupant = home->second;
        person = &m_stories[home->second.story].residents[home->second.resident];
    }
    room->keeper = room->native || person;
    if (native)
        room->name = label(native->name, native->type);
    else if (person)
        room->name = person->talk.name.in(m_russian);
    auto& decor = room->decor;
    decor.seed = door.seed;
    if (person) {
        decor.type = person->type;
        decor.prop = person->prop;
        decor.state = m_stories[room->occupant->story].state(*person, m_play.m_world.storyFlags());
        decor.specimen = m_stories[room->occupant->story].id + "." + person->id;
        decor.phase = m_stories[room->occupant->story].appearance(*person, m_play.m_world.storyFlags());
    } else if (native) {
        decor.type = native->type;
    }
    const auto style = game::roomStyle(door, decor.type);
    decor.style = static_cast<assets::InteriorStyle>(style);
    decor.size = style == game::RoomStyle::Wagon ? Vec2(384, 544) : door.size;
    decor.host = room->keeper;
    const auto& air = m_play.m_options.sky.atmosphere;
    room->damp = std::max(air.damp, m_play.m_wet);
    room->frost = decor.state == "lost" || decor.state == "frost" ? 1 : air.frost;
    room->plan = game::buildingRoom(door, room->keeper, style);
    auto& map = room->plan.map;
    if (room->keeper) {
        const bool female = person ? person->female : (door.seed & 1) != 0;
        if (const auto kind = hostKind(m_play.m_street, female, door.seed)) {
            data::DlvMonster host;
            host.kind = *kind;
            host.hitPoints = 10;
            host.sector = 1;
            host.position = {0, static_cast<i16>(decor.size.y + 62), 1};
            // Several maps reuse the same station seed. Keep each story's opening
            // host and distinguish the overflow wagons by their stable story keys.
            u32 identity = door.seed;
            if (door.model == kStation && room->occupant && room->occupant->resident != 0)
                for (unsigned char c : decor.specimen)
                    identity = (identity ^ c) * 16777619u;
            host.startPosition = {static_cast<i16>(identity & 0x7fff),
                                  static_cast<i16>((identity >> 15) & 0x7fff),
                                  static_cast<i16>(identity >> 30)};
            map.state.monsters.push_back(host);
        }
    }
    room->vertices = data::startingVertexPositions(map.geometry, &map.state);
    room->body.placement = {room->plan.spawn, room->plan.yaw};
    room->camera = m_play.m_camera;
    room->camera.nearPlane = 4;
    room->camera.position = room->plan.spawn + Vec3(0, 0, m_play.m_movement.eyeHeight);
    room->camera.yaw = room->plan.yaw;
    // The high arch and its crest fit above the keeper in the shortest hall.
    room->camera.pitch = style == game::RoomStyle::Court ? 0.f : -0.05f;
    if (!furnish(*room))
        return false;
    resetInput();
    m_room = std::move(room);
    m_play.silenceLoops(true);
    doorSound(true);
    if (m_play.m_localWeather)
        m_play.m_localWeather->applyExposure(m_play, true);
    m_guideTime = 0;
    return true;
}

void Visits::doorSound(bool entering) {
    constexpr int kDoor = 1;
    auto* mixer = m_play.m_mixer;
    // A native event has already queued the door and the keeper's line.
    // Drain them at the threshold, before the world waits for the visit.
    if (m_room->native) {
        if (mixer)
            mixer->stop(kDoor);
        m_play.playTakenSounds();
        return;
    }
    // The other doors have no map event. A rapid exit replaces the opening sound.
    if (!mixer)
        return;
    if (!m_play.m_soundBank || mixer->soundVolume() <= 0) {
        mixer->stop(kDoor);
        return;
    }
    const auto id = rules::namedSound(m_play.m_soundRules, entering ? "enterHouse" : "leaveHouse");
    (void)mixer->once(kDoor, m_play.m_soundBank->wave(id));
}

bool Visits::furnish(Room& room) {
    const auto& map = room.plan.map;
    auto scene = render::MapView::createIndoor(*m_play.m_catalog, map, room.decor);
    if (!scene) {
        core::logger("app")->warn("Could not show the room: {}", scene.error().message);
        return false;
    }
    room.view = std::move(scene).value();
    room.collider = game::Collider::indoor(map.geometry, room.vertices, m_play.m_catalog->decorations(), {});
    room.window = room.sideWindow();
    for (const auto& post : assets::furnishingObstacles(room.decor))
        room.collider.addCylinder(post.base, post.radius, post.height);
    room.clue = assets::furnishingClue(room.decor);
    return true;
}

render::RoomWindow Visits::Room::sideWindow() const {
    const auto& map = plan.map.geometry;
    const float depth = decor.size.y;
    // Only the lower storey can illuminate the counter. An invisible
    // horizontal lintel spans the aisle through a timber partition.
    constexpr float deck = 352;
    float partition = 0;
    for (const auto& face : map.faces) {
        const auto& b = face.bounds;
        if (face.invisible() && b.minZ == b.maxZ && b.minZ > 0 && b.minZ < deck && b.minX < 0 && b.maxX > 0)
            partition = std::max(partition, static_cast<float>(b.maxY));
    }
    const float top = map.sectors[1].bounds.maxZ;
    render::RoomWindow result;
    const bool court = keeper && decor.style == assets::InteriorStyle::Court;
    const float span = court ? 128.f : 112.f;
    result.bounds = {depth, court ? -span : partition, top >= 2 * deck ? deck : top};
    // Choose the largest apparent opening seen from inside the recess.
    // Its posts and the far cheek of a deep reveal can each hide the pane.
    const Vec3 eye(0, depth + (keeper ? 62.f : -24.f), 150);
    float best = 0;
    for (const auto& face : map.faces) {
        const auto& b = face.bounds;
        if (face.texture != "#room-window" || b.minZ >= deck || b.minY < partition)
            continue;
        const float wall = std::copysign(decor.size.x * .5f, static_cast<float>(b.minX));
        const float x = court ? static_cast<float>(b.minX) : wall;
        const float edge = court ? eye.y + (b.maxY - eye.y) * (x / wall) : b.maxY;
        const float end = keeper ? std::min(edge, eye.y - std::abs(x) * (76.f / span)) : edge;
        if (end <= b.minY)
            continue;
        // Stop just inside the reveal, before the collision plane of the
        // glass. Start past the invisible service target across the sill.
        const Vec3 pane(x, (b.minY + end) * .5f, (b.minZ + b.maxZ) * .5f);
        const Vec3 from = keeper ? eye + (pane - eye) * (84.f / (eye.y - pane.y)) : eye;
        const float score = (end - b.minY) / glm::dot(pane - eye, pane - eye);
        const Vec3 mouth = court ? eye + (pane - eye) * (wall / x) : pane;
        if (score > best && collider.clear(from, mouth - Vec3(std::copysign(1.f, x), 0, 0))) {
            best = score;
            result.centre = pane;
        }
    }
    return result;
}

bool Visits::looking() const {
    return m_room && !m_journal && !m_node && m_play.m_controls.freeLook();
}

Vec3 Visits::pointed() const {
    const auto& view = m_room->camera;
    if (looking() || m_play.m_viewport.x < 1 || m_play.m_viewport.y < 1)
        return view.forward();
    const auto p = 2.0f * m_play.m_pointer / Vec2(m_play.m_viewport) - 1.0f;
    return view.through({p.x, -p.y}, m_play.m_aspect);
}

Visits::Target Visits::target(Vec3 direction) const {
    const auto& room = *m_room;
    const auto eye = room.camera.position;
    const float reach = m_play.m_movement.reach;
    if (room.clue) {
        const Vec3 delta = *room.clue - eye;
        const float depth = glm::dot(delta, direction);
        auto miss = delta - depth * direction;
        // The lantern and coat hang below the eyes. A level look through
        // their upper part should work without widening the aim sideways.
        miss.z *= 0.75f;
        if (depth > 0 && depth <= reach && glm::length(miss) < 36 && room.collider.clear(eye, *room.clue))
            return Target::Clue;
    }
    if (const auto face = game::pickBuildingRoom(room.plan, eye, direction, reach)) {
        if (*face == room.plan.exitFace)
            return Target::Exit;
        if (room.keeper && *face == room.plan.serviceFace)
            return Target::Talk;
    }
    return Target::None;
}

void Visits::update(float seconds) {
    if (!active()) {
        if (m_guideTime > 0 && available() && !m_play.m_world.house()) {
            m_invited = true;
            m_guideTime = std::max(0.0f, m_guideTime - seconds);
        }
        return;
    }
    if (m_play.m_mixer)
        m_play.m_mixer->update();
    if (!inRoom())
        return;
    auto& room = *m_room;
    room.time += seconds;
    room.focus.seconds += seconds;
    // Keep the transition in the room, independent of render passes and
    // of the line clock. Staged actions have their own starting pose.
    const bool staged =
        m_node && (m_node->gesture != game::StoryGesture::None || m_node->look == game::StoryLook::Counter);
    const float rate = m_node && !m_inspecting ? 1.88f : -2.78f;
    room.focus.stance = staged ? 0.f : std::clamp(room.focus.stance + rate * seconds, 0.f, 1.f);
    if (m_play.m_localWeather)
        m_play.m_localWeather->atWindow(m_play, seconds, m_node && !m_inspecting);
    const auto& air = m_play.m_options.sky.atmosphere;
    const bool frozen = room.decor.state == "lost" || room.decor.state == "frost";
    const float frost = frozen ? 1 : air.frost * (room.decor.state == "safe" ? 0.15f : 0.65f);
    room.frost = glm::mix(frost, room.frost, std::exp(-seconds * 1.4f));
    room.damp = glm::mix(std::max(air.damp, m_play.m_wet), room.damp, std::exp(-seconds * 0.18f));
    room.speaking = std::max(0.0f, room.speaking - seconds);
    if (m_node)
        return;
    auto& controls = m_play.m_controls;
    const auto& movement = m_play.m_movement;
    const auto look = controls.takeLook();
    const auto tilt = controls.takeTilt();
    auto& camera = room.camera;
    room.body.placement.yaw += look.x;
    camera.turn(0, look.y);
    if (movement.freeLookMost > 0)
        camera.pitch = std::clamp(camera.pitch, -movement.freeLookMost, movement.freeLookMost);
    if (tilt.level || tilt.steps)
        camera.pitch = std::clamp((tilt.level ? 0.0f : camera.pitch) + tilt.steps * movement.lookStep,
                                  -movement.lookMost, movement.lookMost);
    auto motion = controls.motion();
    motion.fly = false;
    const auto area = game::indoorSurroundings(room.collider, movement);
    const int steps = room.clock.advance(seconds);
    Vec2 before(0);
    for (int i = steps; i > 0; --i) {
        before = Vec2(room.body.placement.position);
        (void)game::stepParty(room.body, motion, movement, room.clock.seconds(), area);
    }
    if (room.body.placement.position.z < -movement.height) {
        room.body = {};
        room.body.placement = {room.plan.spawn, room.plan.yaw};
        m_play.playFootsteps(std::nullopt, true);
    } else if (m_play.m_mixer) {
        // Test the last resolved step so reaching a wall stops the loop even
        // on a slow frame. Between simulation ticks keep its playback position.
        const auto& sounds = m_play.m_soundRules.steps;
        if ((motion.forward == 0 && motion.strafe == 0) || !m_play.m_settings.walkSound ||
            m_play.m_mixer->soundVolume() <= 0 || !(seconds > 0)) {
            m_play.playFootsteps(std::nullopt, true);
        } else if (steps > 0) {
            const auto distance = glm::distance(Vec2(room.body.placement.position), before);
            std::optional<std::uint32_t> footfall;
            if (room.body.onGround && distance > 0 && distance >= sounds.least * room.clock.seconds() &&
                sounds.wood) {
                const auto run = motion.run && motion.forward > 0 ? sounds.run : 0;
                footfall = static_cast<std::uint32_t>(static_cast<std::int64_t>(sounds.wood) + run);
            }
            m_play.playFootsteps(footfall, true);
        }
    }
    camera.yaw = room.body.placement.yaw;
    camera.position = room.body.placement.position + Vec3(0, 0, movement.eyeHeight);
    const bool action = controls.takeAction();
    const bool trigger = controls.takeTrigger();
    if (action || trigger)
        use(target(action ? pointed() : camera.forward()));
}

render::Camera Visits::Room::dialogueCamera(IVec2 viewport, const game::StoryNode& node,
                                            bool inspecting) const {
    // Keep the player's field of view and pose intact for the return.
    auto shot = camera;
    if (viewport.x <= 0 || viewport.y <= 0)
        return shot;
    const float aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
    Vec3 target;
    float framing = .46f;
    if (inspecting && clue) {
        target = *clue;
        shot.position = {0, std::clamp(target.y - 78, 74.f, decor.size.y - 89), target.z + 60};
        shot.fieldOfView = .64f;
        if (decor.prop == "coat") {
            // Show the weighted hem as well as the cuff in every phase.
            target.z = 114;
            shot.fieldOfView = .94f;
            framing = std::min(.54f, .84f / aspect);
        }
    } else if (node.gesture == game::StoryGesture::None && node.look == game::StoryLook::Counter &&
               focus.to.mode == assets::Attention::Clue) {
        // Pull back on narrow screens to keep both ends of the action visible.
        target = focus.to.point;
        shot.position = target + Vec3(7, -89, 67) * std::max(1.f, 1.60f / aspect);
        shot.fieldOfView = .65f;
        framing = .60f;
    } else {
        // Keep the same shot as the hands rise and settle. Tilt down to
        // include the sill without moving the resident's gaze target.
        const VisitLayout layout(viewport);
        shot.position = portraitEye();
        target = hostPosition() + Vec3(0, 0, 122);
        framing = 1 - layout.cardLeft / layout.extent.x;
        const float narrow = 1 - glm::smoothstep(1.34f, 1.65f, aspect);
        shot.fieldOfView = .70f + narrow * .04f;
        // Taller windows reveal more vertically while retaining the width of the hands.
        if (layout.extent.y > VisitLayout::height) {
            const float scale = layout.extent.y / VisitLayout::height;
            shot.fieldOfView = 2 * std::atan(std::tan(shot.fieldOfView / 2) * scale);
        }
    }
    const Vec3 delta = target - shot.position;
    const float offset = std::atan(framing * aspect * std::tan(shot.fieldOfView / 2));
    shot.yaw = std::atan2(delta.y, delta.x) - offset;
    shot.pitch = std::atan2(delta.z, glm::length(Vec2(delta)));
    return shot;
}

void Visits::paintScene(IVec2 viewport) {
    const float hour = m_play.m_world.clock().hour();
    if (!m_room) {
        m_play.m_view->draw(m_play.m_camera, viewport, m_play.m_mapSeconds, hour, m_play.m_options);
        m_play.drawWeather(viewport);
        m_play.drawDarkness(viewport);
        return;
    }
    auto& room = *m_room;
    const auto camera = m_node ? room.dialogueCamera(viewport, *m_node, m_inspecting) : room.camera;
    const Vec3 host = room.hostPosition();
    if (room.keeper) {
        const Vec3 eye = (m_inspecting ? room.camera.position : camera.position) - host;
        const float yaw = std::clamp(std::atan2(eye.y, eye.x), -kHalfPi - 0.75f, -kHalfPi + 0.75f);
        const float emphasis = room.focus.to.mode == assets::Attention::Away ? 0.64f : 1.0f;
        const std::array looks{
            render::MapView::MonsterLook{.position = host,
                                         .sector = 1,
                                         .pose = data::MonsterPose::Standing,
                                         .yaw = yaw,
                                         .seconds = room.time,
                                         .speechSeconds = room.speechLength - room.speaking,
                                         .speaking = emphasis * std::min(1.0f, room.speaking * 4)}};
        room.view->poseMonsters(looks);
    }
    auto view = m_play.m_options;
    view.focus = room.focus;
    view.focus.track = &room.attention;
    const double lineAge = room.time - room.lineStart;
    // After a second even a drop released at head height has reached the floor.
    const bool lowering = room.focus.lowerAfter >= 0 && lineAge < 1.;
    if (m_node && !m_inspecting && (m_node->gesture != game::StoryGesture::None || lowering)) {
        view.focus.gestureSeconds = lineAge;
        if (m_node->gesture == game::StoryGesture::RevealLeft)
            view.focus.feather = &room.feather;
        else if (m_node->gesture == game::StoryGesture::WetLeft || lowering)
            view.focus.drops = &room.drops;
    }
    view.mist = Vec4(0);
    view.sky = {};
    view.daylight = {};
    view.reachSphere = Vec4(0);
    const auto& air = m_play.m_options.sky.atmosphere;
    const auto& door = m_town.doors[room.door];
    const float across = glm::dot(air.airflow, Vec2(-door.outward.y, door.outward.x));
    view.focus.draught = across;
    const float pulse = 1 - glm::smoothstep(0.0f, 1.5f, static_cast<float>(room.time - room.shock));
    view.room.active = true;
    const float thunder = m_play.m_localWeather ? m_play.m_localWeather->thunderImpulse() : 0.f;
    view.room.clue = {room.damp, room.frost, across, std::max(thunder, pulse)};
    if (m_node && m_node->look == game::StoryLook::Counter) {
        view.focus.stance = 0; // A new answer can be drawn before the next update.
        const auto cue = actionCue(m_node->foley);
        const float age = static_cast<float>(lineAge);
        view.room.counter = counterMotion(cue, age);
        view.room.counter.w *= 1 + coinContacts(cue, age);
        if (cue == audio::Foley::Lid) {
            if (const auto start = assets::jarDripPoint(room.decor))
                view.focus.counterDrop = jarDrop(*start, age);
        }
        if (cue == audio::Foley::Dip || cue == audio::Foley::JarRain)
            view.room.clue.w = std::max(view.room.clue.w, 1 - glm::smoothstep(0.f, 1.f, age));
    }
    view.room.outside = {air.weather.x, air.weather.y, across, air.sun.z};
    view.room.glass = {room.damp, room.frost, air.events.x, room.decor.type == "Tavern" ? 1.0f : 0.0f};
    view.room.admit(room.window, Vec2(-door.outward.y, door.outward.x), m_play.m_options.daylight, air);
    room.view->update(camera, m_play.m_aspect, hour, room.vertices, view);
    room.view->draw(camera, viewport, room.time, hour, view);
}

void Visits::draw(IVec2 viewport) {
    paintScene(viewport);
    if (m_journal) {
        ledger(viewport);
    } else if (m_node) {
        panel(viewport);
    } else if (m_room) {
        threshold(viewport);
        if (looking())
            m_play.drawCrosshair(Vec2(viewport) * 0.5f);
        const auto here = target(pointed());
        if (here == Target::Talk)
            hint(viewport, words("talk"));
        if (here == Target::Clue)
            hint(viewport, words("inspect"));
        if (here == Target::Exit)
            hint(viewport, words("leave"));
    }
}
} // namespace mm6r::app
