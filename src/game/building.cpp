#include "mm6r/game/building.h"

#include "mm6r/game/collision.h"
#include "mm6r/game/outdoor_grid.h"
#include "mm6r/game/party_motion.h"
#include "mm6r/game/picking.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <string_view>

namespace mm6r::game {
namespace {
constexpr Vec3 kUp{0, 0, 1};

struct Panel {
    std::size_t index = 0;
    std::vector<Vec3> points;
    Vec3 low{std::numeric_limits<float>::max()};
    Vec3 high{std::numeric_limits<float>::lowest()};
    Vec3 normal{};
    Vec3 centre{};
    float width = 0;
    float height = 0;
};

Panel panelOf(const data::OdmModel& model, std::size_t i) {
    const auto& face = model.faces[i];
    Panel panel;
    panel.index = i;
    for (auto v : face.vertices) {
        if (v >= model.vertices.size())
            return {};
        const auto& p = model.vertices[v];
        const Vec3 point(p[0], p[1], p[2]);
        panel.points.push_back(point);
        panel.low = glm::min(panel.low, point);
        panel.high = glm::max(panel.high, point);
        panel.centre += point;
    }
    Vec3 n(face.normal[0], face.normal[1], face.normal[2]);
    if (panel.points.size() < 3 || glm::length(n) < 0.5f)
        return {};
    panel.normal = glm::normalize(n);
    panel.centre /= static_cast<float>(panel.points.size());
    panel.height = panel.high.z - panel.low.z;
    Vec3 axis = glm::cross(kUp, panel.normal);
    if (glm::length(axis) > 0.01f) {
        axis = glm::normalize(axis);
        float left = 0, right = 0;
        for (auto p : panel.points) {
            const float x = glm::dot(p - panel.centre, axis);
            left = std::min(x, left);
            right = std::max(x, right);
        }
        panel.width = right - left;
        // Redundant edge vertices must not move the centre of a door.
        const auto middle = (panel.low + panel.high) * 0.5f;
        if (panel.points.size() >= 4 &&
            std::abs(glm::dot(middle - panel.points.front(), panel.normal)) < 0.1f &&
            rayPolygon(panel.points, panel.normal, middle + panel.normal, -panel.normal, 2))
            panel.centre = middle;
    }
    return panel;
}

// Contiguous parts of a model. Disconnected houses can share a model and
// signs can sit a long way from the actual door.
struct Shell {
    Vec3 low, high;
    std::vector<Panel> panels;
};

// Slice the shell at eye level. Upper roof slopes, dormers and foundations
// should not turn an ordinary rectangular ground floor into a tower.
bool towerPlan(const Shell& shell, const BuildingDoor& door) {
    const auto span = shell.high - shell.low;
    if (std::min(span.x, span.y) < 256)
        return false;
    // A lookout can have its door on the roof terrace. Measure the shaft
    // independently of the sill and require a real tall wall below the cap.
    const auto breadth = std::max(span.x, span.y);
    if (span.z > 1.5f * breadth && std::ranges::any_of(shell.panels, [&](const Panel& p) {
            return p.height > breadth && p.width >= 80 && std::abs(p.normal.z) < 0.2f;
        }))
        return true;

    const float floor = door.centre.z - door.height * 0.5f;
    const auto wall = [z = floor + 150](const Panel& p) {
        return p.low.z <= z && p.high.z >= z && p.width >= 80 && p.height >= 96 &&
               std::abs(p.normal.z) < 0.2f;
    };
    const Panel* longest = nullptr;
    float perimeter = 0;
    for (const auto& p : shell.panels) {
        if (!wall(p))
            continue;
        perimeter += p.width;
        if (!longest || p.width > longest->width)
            longest = &p;
    }
    if (!longest)
        return false;

    // Compare with the main wall, independent of compass direction. At
    // least two substantial returns must depart from the rectangular grid.
    const Vec2 axis = glm::normalize(Vec2(longest->normal));
    float oblique = 0;
    int returns = 0;
    for (const auto& p : shell.panels) {
        if (!wall(p))
            continue;
        const float alignment = std::abs(glm::dot(axis, glm::normalize(Vec2(p.normal))));
        if (alignment > 0.14f && alignment < 0.99f) {
            oblique += p.width;
            ++returns;
        }
    }
    return returns >= 2 && oblique > 0.17f * perimeter;
}

std::vector<Shell> shells(const data::OdmModel& model) {
    std::vector<Shell> parts;
    for (std::size_t i = 0; i < model.faces.size(); ++i) {
        const auto& face = model.faces[i];
        if ((face.invisible() || face.untouchable()) && face.event <= 0)
            continue;
        auto panel = panelOf(model, i);
        if (panel.points.empty())
            continue;
        Shell joined{panel.low, panel.high, {}};
        for (std::size_t j = parts.size(); j > 0; --j) {
            auto& part = parts[j - 1];
            auto touches = [&](const auto& other) {
                for (int d = 0; d < 3; ++d)
                    if (other.low[d] > panel.high[d] + 2 || other.high[d] < panel.low[d] - 2)
                        return false;
                return true;
            };
            if (!touches(part) || !std::ranges::any_of(part.panels, touches))
                continue;
            joined.low = glm::min(joined.low, part.low);
            joined.high = glm::max(joined.high, part.high);
            if (joined.panels.empty())
                joined.panels = std::move(part.panels);
            else
                joined.panels.insert(joined.panels.end(), std::make_move_iterator(part.panels.begin()),
                                     std::make_move_iterator(part.panels.end()));
            parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(j - 1));
        }
        joined.panels.push_back(std::move(panel));
        parts.push_back(std::move(joined));
    }
    return parts;
}

struct Destination {
    u32 house = 0;
    std::string map;
    bool ambiguous = false;
    bool direct = true;
};

Destination destination(std::span<const data::EvtStep> steps) {
    Destination result;
    for (const auto& step : steps) {
        switch (static_cast<data::EvtOp>(step.op)) {
        case data::EvtOp::SpeakInHouse:
            if (step.args.size() == 4) {
                u32 house = 0;
                for (std::size_t i = 0; i < 4; ++i)
                    house |= static_cast<u32>(step.args[i]) << (8 * i);
                if (result.house != 0 && result.house != house)
                    result.ambiguous = true;
                else
                    result.house = house;
            }
            break;
        case data::EvtOp::MoveToMap:
            if (const auto move = data::moveToMapOf(step); move && !move->map.empty()) {
                if (!result.map.empty() && result.map != move->map)
                    result.ambiguous = true;
                else
                    result.map = move->map;
            }
            result.direct = false;
            break;
        case data::EvtOp::Hint:
        case data::EvtOp::MazeInfo:
            break;
        default:
            result.direct = false;
            break;
        }
    }
    return result;
}

// A material hint for an existing leaf without a click action. Accept the usual
// contractions of "door" only on door-sized panels; never infer a building
// from a texture alone.
bool doorPanel(const Panel& panel, std::string_view material) {
    if (panel.width < 90 || panel.width > 300 || panel.height < 190 || panel.height > 290 ||
        std::abs(panel.normal.z) > 0.2f || panel.points.size() < 4)
        return false;
    for (std::size_t i = 0; i < material.size(); ++i) {
        if (material[i] != 'D' && material[i] != 'd')
            continue;
        std::size_t j = i + 1;
        while (j < material.size() && j <= i + 2 && (material[j] == 'o' || material[j] == 'O'))
            ++j;
        if (j == material.size() || (material[j] != 'r' && material[j] != 'R'))
            continue;
        // A variant number and one suffix letter can follow the token.
        // A word like "drywall" must not turn a panel into a second door.
        ++j;
        while (j < material.size() && material[j] >= '0' && material[j] <= '9')
            ++j;
        if (j + 1 >= material.size())
            return true;
    }
    return false;
}

BuildingDoor entrance(const data::OdmMap& map, std::size_t model, const Shell& shell, const Panel& panel) {
    BuildingDoor door;
    door.model = model;
    door.face = panel.index;
    door.centre = panel.centre;
    door.polygon = panel.points;
    door.outward = panel.normal;
    door.width = panel.width;
    door.height = panel.height;
    const auto span = shell.high - shell.low;
    const bool alongX = std::abs(panel.normal.y) >= std::abs(panel.normal.x);
    const auto round = [](float extent, float low, float high) {
        return std::clamp(std::round(extent / 32) * 32, low, high);
    };
    door.size = {round(alongX ? span.x : span.y, 640, 1536), round(alongX ? span.y : span.x, 736, 1664)};
    // Reproducible across runs and independent of discovery order.
    u32 seed = 2166136261u;
    for (unsigned char c : map.fileName)
        seed = (seed ^ c) * 16777619u;
    for (auto p : {panel.centre.x, panel.centre.y, panel.centre.z})
        seed = (seed ^ static_cast<u32>(std::lround(p))) * 16777619u;
    door.seed = seed;
    return door;
}

struct Outdoors {
    const data::OdmMap& map;
    const Collider& collider;
    const data::TileTable* tiles;
    const rules::Movement& body;

    bool approach(BuildingDoor& door) const {
        // Vertical portals also occur, e.g. the surface of a well. The
        // camera must still be on actual ground outside that surface.
        const bool horizontal = std::abs(door.outward.z) > 0.95f;
        const Vec3 side = horizontal ? Vec3(1, 0, 0) : glm::normalize(glm::cross(kUp, door.outward));
        const Vec3 out = glm::cross(side, kUp);
        const float threshold = door.centre.z - door.height * 0.5f;
        for (float shift : {0.f, 64.f, -64.f, 112.f, -112.f, 176.f, -176.f})
            for (float away : {128.f, 80.f, 192.f, 256.f, 48.f, 320.f}) {
                Vec3 feet = door.centre + out * away + side * shift;
                const float terrain = terrainHeight(map, feet);
                const auto floor = collider.floorUnder(feet, threshold + body.stepHeight);
                feet.z = std::max(terrain, floor.value_or(terrain));
                if (door.map.empty() && std::abs(feet.z - threshold) > std::max(160.f, door.height * 0.75f))
                    continue;
                if ((!floor || *floor < terrain) &&
                    (terrainSteep(map, feet, body.steepRise) || (tiles && overWater(map, *tiles, feet))))
                    continue;
                if (auto ceiling = collider.ceilingAbove(feet, feet.z);
                    ceiling && *ceiling < feet.z + body.height)
                    continue;
                if (glm::distance(feet, collider.pushOut(feet, body.radius, body.height, body.stepHeight,
                                                         false)) > 0.01f)
                    continue;
                const auto eye = feet + kUp * body.eyeHeight;
                const auto to = door.centre - eye;
                const auto reach = glm::length(to);
                if (reach < 1 || reach > body.reach || glm::dot(to, door.outward) >= 0)
                    continue;
                const auto ray = to / reach;
                if (!rayPolygon(door.polygon, door.outward, eye, ray, body.reach) ||
                    !collider.clear(eye, door.centre - ray * 0.25f) ||
                    rayTerrain(map, eye, ray, reach - 0.25f))
                    continue;
                door.approach = feet;
                door.safe = true;
                return true;
            }
        return false;
    }
};

// A new door needs wall behind all its corners, space behind the wall
// closed on four sides and a roof above. An open yard or an elevated
// bridge consequently cannot qualify just by its bounding box.
bool enclosed(const Shell& shell, Vec3 centre, Vec3 out) {
    const Vec3 side = glm::cross(kUp, out);
    const Vec3 inside = centre - out * 110.f;
    for (Vec3 ray : {-out, side, -side, kUp}) {
        if (!std::ranges::any_of(shell.panels, [&](const Panel& p) {
                if (glm::dot(p.normal, ray) < 0.35f)
                    return false;
                const auto hit = rayPolygon(p.points, p.normal, inside, ray, 4096);
                return hit && *hit >= (ray == kUp ? 88.f : 80.f);
            }))
            return false;
    }
    return true;
}

std::optional<BuildingDoor> newDoor(const Outdoors& site, std::size_t m, const Shell& shell) {
    const auto extent = shell.high - shell.low;
    const float breadth = std::min(extent.x, extent.y);
    // Reject narrow piers and long, low decks, even when their solid
    // foundations would enclose a volume underneath the road.
    if (breadth < 272 || extent.z < 224 || (extent.z < 400 && std::max(extent.x, extent.y) > 4 * breadth))
        return {};
    std::optional<BuildingDoor> best;
    float top = 0;
    for (const auto& wall : shell.panels) {
        if (std::abs(wall.normal.z) > 0.18f || wall.width < 118 || wall.height < 220)
            continue;
        const Vec3 side = glm::normalize(glm::cross(kUp, wall.normal));
        const auto up = glm::cross(wall.normal, side);
        const auto terrain = terrainHeight(site.map, wall.centre + wall.normal * 64.f);
        const auto bottom = std::max(terrain, wall.low.z);
        if (bottom - terrain > 48 || bottom + 218 > wall.high.z)
            continue;
        const auto width = std::min(144.f, wall.width - 20);
        const auto height = std::min(244.f, wall.high.z - bottom - 8);
        auto door = entrance(site.map, m, shell, wall);
        door.width = width;
        door.height = height;
        door.added = true;
        door.centre += up * ((bottom + height * 0.5f - door.centre.z) / up.z);
        const auto h = side * (width * 0.5f);
        const auto v = up * (height * 0.5f);
        door.polygon = {door.centre - h - v, door.centre + h - v, door.centre + h + v, door.centre - h + v};
        if (!std::ranges::all_of(door.polygon, [&](Vec3 p) {
                return rayPolygon(wall.points, wall.normal, p + wall.normal * 2.f, -wall.normal, 4)
                    .has_value();
            }))
            continue;
        const float score = width - std::abs(bottom - terrain) -
                            std::abs(glm::dot(door.centre - (shell.high + shell.low) * 0.5f, side)) * 0.1f;
        if (score <= top || !enclosed(shell, door.centre, wall.normal) || !site.approach(door))
            continue;
        top = score;
        best = std::move(door);
    }
    return best;
}

// Whether the shell has its own door or a scripted barrier. This includes
// portals in separate models that form part of the same building.
bool discover(const Outdoors& site, const data::EvtScript& events, std::size_t m, const Shell& shell,
              std::vector<BuildingDoor>& doors) {
    const auto& model = site.map.models[m];
    const auto first = doors.size();
    bool scripted = false;
    std::vector<const Panel*> dormant;
    std::optional<std::size_t> main;
    bool share = true;
    for (const auto& p : shell.panels) {
        const auto& face = model.faces[p.index];
        const auto event = face.event > 0 ? static_cast<u16>(face.event) : u16{0};
        const auto steps = events.event(event);
        const bool live = event > 0 && !steps.empty();
        if (!live) {
            const auto extent = shell.high - shell.low;
            if (!face.invisible() && !face.untouchable() && std::min(extent.x, extent.y) >= 192 &&
                doorPanel(p, face.texture))
                dormant.push_back(&p);
            continue;
        }
        if (p.height >= 128 || face.attributes & data::OdmFace::kSteppedOn)
            scripted = true;
        const bool clickable = (face.attributes & data::OdmFace::kClickable) != 0;
        const auto dest = destination(steps);
        // Outdoors, World::actNearest can run a face event without the click bit.
        // Recognise the house it opens, without extending the event to another leaf.
        if (!clickable && (!dest.direct || dest.ambiguous || face.invisible() || face.untouchable() ||
                           !doorPanel(p, face.texture)))
            continue;
        // Small boards can have SpeakInHouse after Exit as a hover hint.
        if (dest.map.empty() && (!dest.house || (p.height < 128 && !dest.direct)))
            continue;
        auto door = entrance(site.map, m, shell, p);
        door.event = event;
        door.house = dest.house;
        door.map = dest.map;
        door.ambiguous = dest.ambiguous;
        site.approach(door);
        if (!clickable || !dest.direct || dest.ambiguous || !door.safe || face.invisible() ||
            (main && doors[*main].event != event))
            share = false;
        if (!main)
            main = doors.size();
        doors.push_back(std::move(door));
    }
    for (const auto* panel : dormant) {
        auto door = entrance(site.map, m, shell, *panel);
        if (!site.approach(door))
            continue;
        if (share && main) {
            const auto& other = doors[*main];
            door.sharedFace = other.face;
            door.house = other.house;
            door.event = other.event;
        }
        doors.push_back(std::move(door));
    }
    return first != doors.size() || scripted;
}
} // namespace

std::vector<BuildingDoor> buildingDoors(const data::OdmMap& map, const data::EvtScript& events,
                                        const Collider& collider, const data::TileTable* tiles,
                                        const rules::Movement* movement) {
    const rules::Movement defaults{
        .eyeHeight = 160, .radius = 37, .height = 192, .stepHeight = 32, .steepRise = 512, .reach = 512};
    const Outdoors site{map, collider, tiles, movement ? *movement : defaults};
    std::vector<BuildingDoor> doors;
    std::vector<std::pair<Vec3, Vec3>> occupied;
    struct Candidate {
        Vec3 low, high;
        BuildingDoor door;
    };
    std::vector<Candidate> candidates;
    for (std::size_t m = 0; m < map.models.size(); ++m) {
        for (const auto& shell : shells(map.models[m])) {
            const auto first = doors.size();
            if (discover(site, events, m, shell, doors)) {
                occupied.emplace_back(shell.low, shell.high);
                for (std::size_t i = first; i < doors.size(); ++i)
                    doors[i].tower = towerPlan(shell, doors[i]);
            } else if (auto door = newDoor(site, m, shell)) {
                door->tower = towerPlan(shell, *door);
                candidates.push_back({shell.low, shell.high, std::move(*door)});
            }
        }
    }
    for (auto& [low, high, door] : candidates) {
        if (!std::ranges::any_of(occupied, [&](const auto& other) {
                for (int i = 0; i < 3; ++i)
                    if (other.first[i] > high[i] + 2 || other.second[i] < low[i] - 2)
                        return false;
                return true;
            }))
            doors.push_back(std::move(door));
    }
    std::ranges::sort(doors, {}, [](const auto& door) { return std::pair{door.model, door.face}; });
    // A click on either side of an inn or on its active sign should
    // arrive in the same room. Keep the return positions door-specific.
    for (auto& door : doors) {
        if (door.house == 0 || !door.map.empty())
            continue;
        const BuildingDoor* main = nullptr;
        for (const auto& other : doors) {
            if (other.model != door.model || other.event != door.event || other.sharedFace)
                continue;
            if (!main || other.height > main->height)
                main = &other;
        }
        if (main) {
            door.size = main->size;
            door.seed = main->seed;
            door.tower = main->tower;
        }
    }
    return doors;
}

std::optional<std::size_t> pickBuildingDoor(std::span<const BuildingDoor> doors, const Collider& collider,
                                            Vec3 eye, Vec3 direction, float reach) {
    std::optional<std::size_t> result;
    for (std::size_t i = 0; i < doors.size(); ++i) {
        const auto& door = doors[i];
        if (glm::dot(direction, door.outward) >= 0)
            continue;
        const auto hit = rayPolygon(door.polygon, door.outward, eye, direction, reach);
        if (hit && collider.clear(eye, eye + direction * std::max(0.f, *hit - 0.25f))) {
            result = i;
            reach = *hit;
        }
    }
    return result;
}

namespace {
constexpr auto kStation = std::numeric_limits<std::size_t>::max();

// Gather the approaches in the densest walkable neighbourhood. Prefer
// inhabited streets to isolated portals and do not let extra portals or
// previous wagons move the intended town centre.
Vec3 settlement(const data::OdmMap& map, std::span<const BuildingDoor> doors) {
    // Keep the original street density when a trigger-only entrance gains a room.
    // Its approach still reserves space in obstacles().
    const auto onStreet = [&](const BuildingDoor& door) {
        if (!door.safe || door.model == kStation)
            return false;
        if (!door.event || door.sharedFace || door.model >= map.models.size())
            return true;
        const auto& faces = map.models[door.model].faces;
        return door.face >= faces.size() || (faces[door.face].attributes & data::OdmFace::kClickable) != 0;
    };
    Vec3 focus(0);
    float best = 0;
    for (const auto& anchor : doors) {
        if (!onStreet(anchor))
            continue;
        float total = 0;
        Vec3 sum(0);
        for (const auto& other : doors) {
            if (other.sharedFace || !onStreet(other))
                continue;
            const auto distance = glm::distance(anchor.approach, other.approach);
            const auto weight = std::max(0.f, 1 - distance / 4200) * (other.map.empty() ? 1.f : 0.1f);
            total += weight;
            sum += other.approach * weight;
        }
        if (total > best) {
            best = total;
            focus = sum / total;
        }
    }
    return focus;
}

struct Plot {
    Vec3 low, high;
    bool meets(const Plot& other) const {
        for (int i = 0; i < 3; ++i)
            if (other.low[i] > high[i] || other.high[i] < low[i])
                return false;
        return true;
    }
};

std::vector<Plot> obstacles(const data::OdmMap& map, std::span<const BuildingDoor> doors) {
    std::vector<Plot> result;
    for (const auto& model : map.models) {
        if (model.vertices.empty())
            continue;
        Plot bounds{Vec3(std::numeric_limits<float>::max()), Vec3(std::numeric_limits<float>::lowest())};
        for (const auto& v : model.vertices) {
            const Vec3 p(v[0], v[1], v[2]);
            bounds.low = glm::min(bounds.low, p);
            bounds.high = glm::max(bounds.high, p);
        }
        result.push_back(bounds);
    }
    // Reserve trees, markers and spawns even when the collider has no
    // cylinder for them. Avoid actors which can move between visits.
    const auto reserve = [&](const auto& raw) {
        Vec3 p(raw[0], raw[1], raw[2]);
        p.z = std::max(p.z, terrainHeight(map, p));
        result.push_back({p - Vec3(108), p + Vec3(108, 108, 384)});
    };
    for (const auto& prop : map.decorations)
        reserve(prop.position);
    for (const auto& spawn : map.spawns)
        reserve(spawn.position);
    for (const auto& d : doors) {
        if (d.model == kStation) {
            // Also reserve space in front of the steps of earlier wagons.
            result.push_back({d.centre - Vec3(900), d.centre + Vec3(900)});
        } else if (d.safe) {
            result.push_back(
                {glm::min(d.approach, d.centre) - Vec3(104), glm::max(d.approach, d.centre) + Vec3(104)});
        }
    }
    return result;
}

// Check the full footprint, including the space in front of the steps.
// Ground on both triangles of every intersected tile must be level.
bool level(const data::OdmMap& map, const data::TileTable* tiles, Plot plot, float z) {
    constexpr float cell = data::kOdmCellSize;
    const auto x0 = std::floor(plot.low.x / cell);
    const auto y0 = std::floor(plot.low.y / cell);
    for (float x = x0; x * cell <= plot.high.x; x += 1)
        for (float y = y0; y * cell <= plot.high.y; y += 1) {
            if (tiles && !map.tiles.empty()) {
                const auto column = static_cast<std::size_t>(x + data::kOdmCells / 2);
                const auto row = static_cast<std::size_t>(data::kOdmCells / 2 - y - 1);
                const auto index = row * data::kOdmCells + column;
                if (index >= map.tiles.size())
                    return false;
                const auto pos = data::terrainTileIndex(map, map.tiles[index]);
                if (pos >= tiles->entries().size())
                    return false;
                const auto& tile = tiles->entries()[pos];
                constexpr u16 road = 0x0200; // dtile.bin, 03-data-formats.md
                if (tile.water() || tile.overWater() || (tile.attributes & road))
                    return false;
            }
            for (float i : {0.f, 1.f})
                for (float j : {0.f, 1.f})
                    if (terrainHeight(map, {(x + i) * cell, (y + j) * cell, 0}) != z)
                        return false;
        }
    return true;
}
} // namespace

std::optional<BuildingDoor> waystation(const data::OdmMap& map, const Collider& collider,
                                       std::span<const BuildingDoor> doors, const data::TileTable* tiles,
                                       const rules::Movement* movement) {
    const auto focus = settlement(map, doors);
    const auto blocked = obstacles(map, doors);
    const auto ordinal = std::ranges::count_if(doors, [](const auto& d) { return d.model == kStation; });
    const auto radius = movement ? movement->radius : 37.f;
    const auto eyeHeight = movement ? movement->eyeHeight : 160.f;
    const auto reach = movement ? movement->reach : 512.f;
    const auto centre = glm::round(focus / 256.f) * 256.f;
    std::optional<BuildingDoor> best;
    float bestCost = std::numeric_limits<float>::max();
    auto consider = [&](Vec3 front, Vec3 out) {
        const float distance = glm::distance(front, focus);
        const float cost =
            distance + std::abs(front.z - focus.z) * 2.f + glm::distance(front + out * 480.f, focus);
        if (cost >= bestCost)
            return;
        const Vec3 side = glm::cross(kUp, out);
        const Vec3 middle = front - out * 108.f;
        const Vec3 margin = glm::abs(side) * 164.f + glm::abs(out) * 408.f + Vec3(1, 1, 0) * (radius + 50.f);
        const Plot plot{middle - margin - kUp * 64.f, middle + margin + kUp * 446.f};
        if (!level(map, tiles, plot, front.z) ||
            std::ranges::any_of(blocked, [&](const auto& other) { return plot.meets(other); }))
            return;
        // A chain of overlapping cylinders includes the corners of the
        // carriage and the full approach, including the party radius.
        for (float t = -516; t <= 300; t += 136) {
            const Vec3 p = front + out * t;
            if (collider.pushOut(p, 190 + radius, 396, 0, false) != p)
                return;
        }
        BuildingDoor result;
        result.model = kStation;
        result.face = static_cast<std::size_t>(ordinal);
        result.width = 116;
        result.height = 218;
        result.size = {384, 544};
        result.centre = front + kUp * 151.f;
        result.outward = out;
        result.approach = front + out * 220.f;
        result.added = true;
        result.safe = true;
        const auto eye = result.approach + kUp * eyeHeight;
        if (glm::distance(eye, result.centre) > reach || !collider.clear(eye, result.centre))
            return;
        const Vec3 h = side * 58.f, v = kUp * 109.f;
        result.polygon = {result.centre - h - v, result.centre + h - v, result.centre + h + v,
                          result.centre - h + v};
        result.seed = 2166136261u;
        for (unsigned char c : map.fileName)
            result.seed = (result.seed ^ c) * 16777619u;
        result.seed = (result.seed ^ static_cast<u32>(ordinal)) * 16777619u;
        bestCost = cost;
        best = std::move(result);
    };
    for (int ring = 0; ring <= 40; ++ring) {
        if (best && ring * 512.f > bestCost + 1024)
            break;
        for (int x = -ring; x <= ring; ++x)
            for (int y = -ring; y <= ring; ++y) {
                if (std::abs(x) != ring && std::abs(y) != ring)
                    continue;
                auto front = centre + Vec3(x, y, 0) * 256.f;
                if (std::max(std::abs(front.x), std::abs(front.y)) > 21504)
                    continue;
                front.z = terrainHeight(map, front);
                if (terrainSteep(map, front, 0))
                    continue;
                for (Vec3 out : {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 1, 0), Vec3(0, -1, 0)}) {
                    consider(front, out);
                    // A site exactly two tiles long fits only when the
                    // centre of the reserved rectangle is on their seam.
                    if (ordinal > 0 && ring > 8)
                        consider(front + out * 108.f, out);
                }
            }
    }
    return best;
}

namespace {
constexpr Vec3 kEast{1, 0, 0};
constexpr Vec3 kNorth{0, 1, 0};
constexpr float kCeiling = 352;
constexpr float kStairStart = 214, kTread = 28, kRise = 16;
constexpr int kSteps = 22;
constexpr float kStairEnd = kStairStart + kSteps * kTread;
constexpr float kSill = 114, kSillHalfWidth = 82;

// The sill projects into the room beyond the edge of the glass. Keep
// low windows at the foot of the stair and beyond the landing.
bool stairCoversSill(float centre) {
    constexpr float first = kStairStart + static_cast<int>(kSill / kRise) * kTread;
    return centre + kSillHalfWidth > first && centre - kSillHalfWidth < kStairEnd;
}

// Construct proper BLV faces so collision, visibility, texture mapping
// and lights use the same paths as a room on an indoor map.
struct Interior {
    data::BlvMap& map;
    RoomStyle style;
    u32 seed;
    float spring;
    float deck = 0;

    std::string_view lining() const {
        switch (style) {
        case RoomStyle::Vault:
            return "#room-lime";
        case RoomStyle::Tower:
        case RoomStyle::Court:
            return "#room-stone";
        case RoomStyle::Wagon:
            return "#room-oak";
        case RoomStyle::Timber:
            return seed & 4u ? "#room-lime" : "#room-wall";
        }
        return "#room-wall";
    }

    // All corners are stored on the integer grid used by the map.
    // Recompute the plane there so rays and collision agree at the joins.
    u16 polygon(std::string_view texture, std::span<const Vec3> outline, Vec3 toward, u32 attributes = 0,
                bool fit = false) {
        std::array<Vec3, 8> points;
        std::size_t count = 0;
        Vec3 centre(0);
        for (auto point : outline) {
            const auto p = glm::round(point + kUp * deck);
            if (count != 0 && (p == points[count - 1] || p == points[0]))
                continue;
            points[count++] = p;
            centre += p;
        }
        if (count < 3)
            return 0;
        centre /= static_cast<float>(count);
        auto normal = glm::normalize(glm::cross(points[1] - points[0], points[2] - points[0]));
        if (glm::dot(normal, toward) < 0) {
            normal = -normal;
            std::reverse(points.begin(), points.begin() + static_cast<std::ptrdiff_t>(count));
        }
        const Vec3 across = std::abs(normal.z) > 0.99999f ? kEast : glm::normalize(glm::cross(kUp, normal));
        const auto up = glm::cross(normal, across);
        const auto id = static_cast<u16>(map.faces.size());
        auto& face = map.faces.emplace_back();
        face.normal = {static_cast<i32>(std::lround(normal.x * 65536)),
                       static_cast<i32>(std::lround(normal.y * 65536)),
                       static_cast<i32>(std::lround(normal.z * 65536))};
        face.distance =
            static_cast<i32>(-glm::dot(Vec3(face.normal[0], face.normal[1], face.normal[2]), points[0]));
        face.attributes = attributes;
        face.sector = 1;
        face.extra = static_cast<u16>(map.faceExtras.size());
        map.faceExtras.emplace_back().face = static_cast<i16>(id);
        face.texture = texture;
        auto& sector = map.sectors[1];
        sector.faces.push_back(id);
        ++sector.nonBspFaceCount;
        using Type = data::BlvPolygonType;
        Type kind = Type::Wall;
        if (normal.z > 0.99f) {
            kind = Type::Floor;
            sector.floors.push_back(id);
        } else if (normal.z < 0) {
            kind = normal.z < -.99999f ? Type::Ceiling : Type::SlopedCeiling;
            sector.ceilings.push_back(id);
        } else
            sector.walls.push_back(id);
        face.polygonType = static_cast<u8>(kind);
        Vec3 low = centre, high = centre;
        for (std::size_t i = 0; i < count; ++i) {
            const auto p = points[i];
            low = glm::min(low, p);
            high = glm::max(high, p);
            face.vertices.push_back(static_cast<u16>(map.vertices.size()));
            map.vertices.push_back({static_cast<i16>(p.x), static_cast<i16>(p.y), static_cast<i16>(p.z)});
            // Keep masonry in register on both sides of an opening.
            const float u = fit ? (glm::dot(p - centre, across) > 0 ? 256.f : 0.f) : glm::dot(p, across);
            const float t = fit ? (glm::dot(p - centre, up) > 0 ? 0.f : 256.f) : -glm::dot(p, up);
            face.textureU.push_back(static_cast<i16>(u));
            face.textureV.push_back(static_cast<i16>(t));
        }
        face.bounds = {static_cast<i16>(low.x),  static_cast<i16>(high.x), static_cast<i16>(low.y),
                       static_cast<i16>(high.y), static_cast<i16>(low.z),  static_cast<i16>(high.z)};
        return id;
    }

    u16 plane(std::string_view texture, Vec3 centre, Vec3 normal, float width, float height,
              u32 attributes = 0, bool fit = false) {
        const auto across = normal.z == 0 ? glm::cross(kUp, normal) : kEast;
        const auto h = across * (width * 0.5f), v = glm::cross(normal, across) * (height * 0.5f);
        return polygon(texture, std::array{centre - h - v, centre + h - v, centre + h + v, centre - h + v},
                       normal, attributes, fit);
    }

    // One continuous rib along the underside of a vault segment.
    void rib(Vec3 a, Vec3 b, Vec3 half, float depth, std::string_view stone) {
        const auto drop = kUp * depth;
        constexpr auto trim = data::BlvFace::kUntouchable;
        polygon(stone, std::array{a - half - drop, b - half - drop, b + half - drop, a + half - drop}, -kUp,
                trim);
        for (const auto& edge : {half, -half})
            polygon(stone, std::array{a + edge, b + edge, b + edge - drop, a + edge - drop}, edge, trim);
    }

    void arch(float half, float length, int bays) {
        const bool coach = style == RoomStyle::Wagon;
        const bool court = style == RoomStyle::Court;
        const int count = coach ? 12 : 16;
        const auto point = [&](int i) {
            const float t = 2.f * static_cast<float>(i) / static_cast<float>(count) - 1;
            const float x = coach ? half * std::sin(t * std::numbers::pi_v<float> * 0.5f) : half * t;
            const float z = coach ? spring + 70 * std::cos(t * std::numbers::pi_v<float> * 0.5f)
                                  : spring + (court ? 192 : 176) * (1 - 0.66f * std::abs(t) - 0.34f * t * t);
            return glm::round(Vec3(x, 0, z));
        };
        const auto material = coach ? "#room-oak" : "#room-vault";
        for (int i = 0; i < count; ++i) {
            const Vec3 a = point(i), b = point(i + 1);
            const auto span = kNorth * length;
            polygon(material, std::array{a, b, b + span, a + span}, -kUp);
            for (float y : {0.f, length}) {
                const auto p = a + kNorth * y, q = b + kNorth * y;
                polygon(lining(), std::array{Vec3(p.x, y, spring), Vec3(q.x, y, spring), q, p},
                        y == 0 ? kNorth : -kNorth);
            }
            for (int j = 0; j <= bays; ++j) {
                const float width = coach ? 6.f : 13.f;
                const auto y = std::clamp(std::round(j * length / bays), width, length - width);
                rib(a + y * kNorth, b + y * kNorth, kNorth * width, coach ? 10.f : 18.f,
                    coach ? "#room-beam" : "#room-stone");
                if (court && j < bays) {
                    // Paired diagonal ribs from the four springers to the centre boss.
                    const float end = std::min(length - width, std::round((j + 1) * length / bays));
                    for (bool returning : {false, true}) {
                        const auto along = [&](Vec3 p) {
                            const float t = .5f + (returning ? -p.x : p.x) / (2 * half);
                            return p + kNorth * std::lerp(y, end, t);
                        };
                        rib(along(a), along(b), kNorth * 8.f, 12, "#room-stone");
                    }
                    if (i == count / 2) {
                        const Vec3 centre(0, std::round((y + end) * .5f), spring + 192);
                        timber(centre - Vec3(25, 19, 32), centre + Vec3(25, 19, -1), "#room-vault");
                        timber(centre - Vec3(15, 12, 40), centre + Vec3(15, 12, -32), "#room-stone");
                    }
                }
            }
        }
    }

    // The perimeter, splayed returns and radial courses all share the
    // same eight corners. Nothing walkable projects through a chamfer.
    void tower(float half, float length, float cut, bool top) {
        const std::array<Vec3, 8> plan{{{-half + cut, 0, 0},
                                        {half - cut, 0, 0},
                                        {half, cut, 0},
                                        {half, length - cut, 0},
                                        {half - cut, length, 0},
                                        {-half + cut, length, 0},
                                        {-half, length - cut, 0},
                                        {-half, cut, 0}}};
        if (deck == 0)
            polygon("#room-floor", plan, kUp);
        const Vec3 peak(0, length * 0.5f, 448);
        std::array<Vec3, 8> crown;
        for (std::size_t i = 0; i < plan.size(); ++i) {
            crown[i] = glm::round((peak + plan[i]) * 0.5f);
            crown[i].z = peak.z;
        }
        if (top)
            polygon("#room-vault", crown, -kUp);
        for (std::size_t i = 0; i < plan.size(); ++i) {
            const auto next = (i + 1) % plan.size();
            const Vec3 a = plan[i], b = plan[next], lift = kUp * spring;
            const Vec3 inward = glm::normalize(glm::cross(kUp, b - a));
            if (i % 2 != 0)
                wall((a + b) * 0.5f, inward, glm::length(b - a));
            if (!top)
                continue;
            polygon("#room-vault", std::array{a + lift, b + lift, crown[next], crown[i]}, -kUp);
            const Vec3 side = glm::round(glm::normalize(glm::cross(kUp, crown[i] - a)) * 10.f);
            // Spring the rib from a corbel on the inside of the corner.
            // Centring it on the outline would put half of it outside.
            const auto seat = a + glm::sign(Vec3(0, length * 0.5f, 0) - a) * 12.f + lift;
            timber(seat - Vec3(12, 12, 34), seat + Vec3(12, 12, 2));
            timber(seat - Vec3(8, 8, 45), seat + Vec3(8, 8, -34));
            rib(seat, crown[i], side, 18, "#room-stone");
            rib(crown[i], crown[next], glm::round(inward * 8.f), 20, "#room-beam");
        }
    }

    // The upper decking stops at the well of the stair. Keep the
    // underside separate so a low ceiling cannot become a second floor.
    void slab(std::span<const Vec3> shape) {
        std::array<Vec3, 8> corners;
        for (float z : {332.f, 352.f}) {
            for (std::size_t i = 0; i < shape.size(); ++i)
                corners[i] = shape[i] + kUp * z;
            polygon(z == 352 ? "#room-floor" : "#room-ceiling", std::span(corners).first(shape.size()),
                    z == 352 ? kUp : -kUp);
        }
    }

    // The rails and balusters are visual. A single planar balustrade
    // follows the incline without any corners the party can snag on.
    void rail(Vec3 a, Vec3 b, Vec3 normal) {
        const auto trim = data::BlvFace::kUntouchable;
        const auto high = kUp * 88.f;
        polygon("#room-beam", std::array{a, b, b + high, a + high}, normal, data::BlvFace::kInvisible);
        for (float z : {14.f, 88.f}) {
            const auto p = a + z * kUp, q = b + z * kUp, edge = normal * 7.f;
            rib(p, q, edge, 10, "#room-beam");
            polygon("#room-oak", std::array{p - edge, q - edge, q + edge, p + edge}, kUp, trim);
        }
        const auto posts = static_cast<int>(std::ceil(glm::length(b - a) / 65));
        for (int i = 0; i <= posts; ++i) {
            const auto p = glm::round(glm::mix(a, b, static_cast<float>(i) / posts));
            const float r = i == 0 || i == posts ? 8.f : 4.f;
            timber(p - Vec3(r, r, 0), p + Vec3(r, r, 88));
            if (r > 4)
                timber(p + Vec3(-11, -11, 88), p + Vec3(11, 11, 96));
        }
    }

    void stair(float half, float length, float cut) {
        const float edge = half - 206, mid = half - 103;
        constexpr float start = kStairStart, end = kStairEnd;
        if (style == RoomStyle::Vault) {
            const float choir = -half + 208;
            slab(std::array{Vec3(-half, 0, 0), Vec3(choir, 0, 0), Vec3(choir, end, 0), Vec3(-half, end, 0)});
            slab(std::array{Vec3(-half, end, 0), Vec3(edge, end, 0), Vec3(edge, length, 0),
                            Vec3(-half, length, 0)});
            rail({choir, 12, 352}, {choir, end, 352}, kEast);
            rail({choir, end, 352}, {edge, end, 352}, -kNorth);
            plane("#room-stone", {choir, end * 0.5f, 342}, kEast, end, 20);
            plane("#room-stone", {(edge + choir) * 0.5f, end, 342}, -kNorth, edge - choir, 20);
        } else {
            slab(std::array{Vec3(-half + cut, 0, 0), Vec3(edge, 0, 0), Vec3(edge, length, 0),
                            Vec3(-half + cut, length, 0), Vec3(-half, length - cut, 0), Vec3(-half, cut, 0)});
            slab(std::array{Vec3(edge, 0, 0), Vec3(half - cut, 0, 0), Vec3(half, cut, 0),
                            Vec3(half, start, 0), Vec3(edge, start, 0)});
            plane("#room-beam", {edge, (start + end) * 0.5f, 342}, kEast, end - start, 20);
            plane("#room-beam", {mid, start, 342}, kNorth, 206, 20);
            rail({edge, start, 352}, {edge, end, 352}, kEast);
            rail({edge, start, 352}, {half - 12, start, 352}, kNorth);
        }
        slab(std::array{Vec3(edge, end, 0), Vec3(half, end, 0), Vec3(half, length - cut, 0),
                        Vec3(half - cut, length, 0), Vec3(edge, length, 0)});
        const bool stone = style != RoomStyle::Timber;
        const auto tread = stone ? "#room-vault" : "#room-oak";
        const auto riser = stone ? "#room-stone" : "#room-beam";
        // Discrete treads have a rise well within the original step
        // height. Close the stringer down to the floor of the hall.
        for (int i = 0; i < kSteps; ++i) {
            const float y = start + kTread * i;
            const float z = kRise * (i + 1);
            plane(tread, {mid, y + kTread / 2, z}, kUp, 206, kTread);
            plane(riser, {mid, y, z - kRise / 2}, -kNorth, 206, kRise);
            plane(riser, {edge, y + kTread / 2, z * 0.5f}, -kEast, kTread, z);
        }
        plane(riser, {mid, end, 166}, kNorth, 206, 332);
        rail({edge, start, kRise}, {edge, end, kCeiling}, -kEast);
    }

    void guestRoom(float half, float length) {
        const auto x = -half + 292;
        const auto y = length * 0.5f;
        for (float sign : {-1.f, 1.f}) {
            const auto side = kEast * sign;
            const auto depth = y - 100;
            for (float wing : {-1.f, 1.f})
                wall({x + 10 * sign, y + wing * (100 + depth / 2), 0}, side, depth);
            plane(lining(), {x + 10 * sign, y, 308}, side, 200, 88);
            wall({x, y + 100 * sign, 0}, -sign * kNorth, 20, 264);
            const float jamb = y + 100 * sign;
            timber({x - 15, jamb - 7, 0}, {x + 15, jamb + 7, 264});
        }
        plane("#room-beam", {x, y, 264}, -kUp, 20, 200, data::BlvFace::kInvisible);
        timber({x - 17, y - 117, 264}, {x + 17, y + 117, 280});
    }

    void rose(float y, bool entrance = false) {
        // Radial stained glass above the sanctuary or the court doors. Fit a single image
        // across the fan; every stone in the surround is a separate face.
        constexpr int count = 32;
        const auto normal = entrance ? kNorth : -kNorth;
        const Vec3 c = Vec3(0, y, entrance ? 390.f : 350.f) + normal * 2.f;
        const auto radial = [](int i) {
            const auto a = (i % count) * (2 * std::numbers::pi_v<float> / count);
            return Vec3(std::cos(a), 0, std::sin(a));
        };
        const auto trim = data::BlvFace::kUntouchable;
        for (int i = 0; i < count; ++i) {
            const Vec3 a = radial(i), b = radial(i + 1);
            const auto id = polygon("#room-rose", std::array{c, c + a * 78.f, c + b * 78.f}, normal, trim);
            auto& face = map.faces[id];
            for (std::size_t v = 0; v < face.vertices.size(); ++v) {
                const auto p = map.vertices[face.vertices[v]];
                face.textureU[v] = static_cast<i16>(std::lround(128 + p.x * (128.f / 78)));
                face.textureV[v] = static_cast<i16>(std::lround(128 - (p.z - deck - c.z) * (128.f / 78)));
            }
            const auto ring = [&](float inner, float outer, float d, std::string_view mat) {
                const Vec3 offset = c + d * normal;
                polygon(mat,
                        std::array{offset + inner * a, offset + outer * a, offset + outer * b,
                                   offset + inner * b},
                        normal, trim);
                for (float r : {inner, outer})
                    polygon(mat, std::array{c + r * a, c + r * b, offset + r * b, offset + r * a},
                            r == inner ? -a : a, trim);
            };
            ring(76, 96, 9, "#room-stone");
            ring(80, 89, 15, "#room-vault");
        }
    }

    void divider(float half, float y) {
        constexpr float opening = 180;
        constexpr float clearance = 300;
        for (float sign : {-1.f, 1.f}) {
            const Vec3 n = kNorth * sign;
            for (float side : {-1.f, 1.f}) {
                const float edge = side > 0 ? half - 206 : half;
                wall({side * (edge + opening) * 0.5f, y + 10 * sign, 0}, n, edge - opening);
            }
            plane(lining(), {0, y + 10 * sign, (spring + clearance) * 0.5f}, n, 2 * opening,
                  spring - clearance);
            wall({opening * sign, y, 0}, -sign * kEast, 20, clearance);
            const float x = sign * 175;
            timber({x - 9, y - 18, 0}, {x + 9, y + 18, clearance});
        }
        plane("#room-oak", {0, y, clearance}, -kUp, 360, 20, data::BlvFace::kInvisible);
        timber({-201, y - 18, clearance}, {201, y + 18, clearance + 18});
    }

    // Joinery, flush to the collision envelope. The party slides along
    // the underlying wall without catching a jamb or a narrow sill.
    void timber(Vec3 a, Vec3 b, std::string_view finish = "#room-beam") {
        const auto centre = (a + b) * 0.5f;
        const auto d = b - a;
        for (float sign : {-1.f, 1.f}) {
            const auto face = [&](Vec3 axis, float thick, float width, float height) {
                const Vec3 n = axis * sign;
                // The shelf and sill boards run along the opening. Only the
                // two short ends expose the rings across the grain.
                const auto material = finish == "#room-board" && axis.x != 0 ? "#room-end" : finish;
                plane(material, centre + n * (thick * 0.5f), n, width, height, data::BlvFace::kUntouchable);
            };
            face(kEast, d.x, d.y, d.z);
            face(kNorth, d.y, d.x, d.z);
            face(kUp, d.z, d.x, d.y);
        }
    }

    void light(float x, float y, float z, i16 radius) {
        map.sectors[1].lights.push_back(static_cast<u16>(map.lights.size()));
        map.lights.push_back(
            {{static_cast<i16>(x), static_cast<i16>(y), static_cast<i16>(z + deck)}, 0, 31, radius});
    }

    // A dado below plaster, with the same course height on all four walls.
    void wall(Vec3 base, Vec3 n, float width, float top = 0) {
        if (top == 0)
            top = spring;
        const auto dado = style == RoomStyle::Timber && (seed & 2u) ? 92.f : 60.f;
        const bool wood = style == RoomStyle::Timber && (seed & 2u);
        plane(wood                        ? "#room-oak"
              : style == RoomStyle::Wagon ? "#room-beam"
                                          : "#room-stone",
              base + kUp * (dado * 0.5f), n, width, dado);
        plane(lining(), base + kUp * ((top + dado) * 0.5f), n, width, top - dado);
    }

    void window(float x, float y) {
        const float sign = x > 0 ? 1.f : -1.f;
        const Vec3 n = -sign * kEast;
        constexpr float pane = 72;
        const float reveal = style == RoomStyle::Vault || style == RoomStyle::Court ? 64.f : 0.f;
        if (reveal > 0) {
            plane("#room-stone", {x, y, 191}, n, 2 * pane, 134, data::BlvFace::kInvisible);
            for (float direction : {-1.f, 1.f}) {
                plane("#room-vault", {x + sign * 32, y + direction * pane, 191}, -direction * kNorth, 64,
                      134);
                plane("#room-vault", {x + sign * 32, y, 191 + direction * 67}, -direction * kUp, 64,
                      2 * pane);
            }
        }
        plane("#room-window", {x + sign * reveal, y, 191}, n, 2 * pane, 134, 0, true);
        // A chapel's windows are dressed in the stone of its vault.
        const bool dressed = style == RoomStyle::Vault;
        const auto frame = dressed ? "#room-vault" : "#room-beam";
        const auto beam = [&](float left, float right, float low, float high, float depth, float offset = 0) {
            const auto back = x + sign * (offset - 1);
            const auto front = x + sign * (offset - depth);
            timber({std::min(back, front), y + left, low}, {std::max(back, front), y + right, high}, frame);
        };
        beam(-kSillHalfWidth, kSillHalfWidth, kSill, 125, 16);
        beam(-kSillHalfWidth, kSillHalfWidth, 258, 269, 11);
        for (float offset : {-72.f, 72.f})
            beam(offset - 5, offset + 5, 125, 258, 9);
        // Keep the mullion and the transom against the glass, where their
        // painted and frosted seals are, or they would stand before it as a
        // second window. The outer frame stays on the room side of the reveal.
        const float reach = reveal > 0 ? pane : 67.f;
        beam(-3, 3, reveal > 0 ? 124.f : 125.f, 258, 7, reveal);
        beam(-reach, reach, 210, 216, 6, reveal);
    }

    void bay(float x, float from, float to, float length, bool glazed) {
        const Vec3 n = x > 0 ? -kEast : kEast;
        if (!glazed) {
            wall({x, (from + to) * 0.5f, 0}, n, to - from);
            return;
        }
        const bool court = style == RoomStyle::Court;
        // End capitals reach 62 units into the first and last bays. Keep
        // one unit of daylight between each capital and the upper sill.
        constexpr float margin = 62 + kSillHalfWidth + 1;
        const float middle = std::round((from + to) * .5f);
        const float y = court ? std::clamp(middle, margin, length - margin) : middle;
        constexpr float pane = 72;
        wall({x, (from + y - pane) * 0.5f, 0}, n, y - pane - from);
        wall({x, (y + pane + to) * 0.5f, 0}, n, to - y - pane);
        wall({x, y, 0}, n, 2 * pane, 124);
        const float head = court ? 414.f : 258.f;
        plane(lining(), {x, y, (head + spring) * 0.5f}, n, 2 * pane, spring - head);
        window(x, y);
        if (court) {
            // Use full-size lights in both tiers. The stained glass,
            // mullions, weather and their highlights stay in register.
            plane("#room-stone", {x, y, 269}, n, 2 * pane, 22);
            deck += 156;
            window(x, y);
            deck -= 156;
        }
    }

    void springer(float side, float half, float from, float length) {
        // A stepped base, engaged shafts and the abacus bearing the
        // transverse and diagonal ribs. Tuck the end supports inside the wall.
        const float y = std::clamp(from, 36.f, length - 36.f);
        const auto course = [&](float offset, float span, float inward, float low, float high,
                                std::string_view material) {
            const float x = side * (half - inward * .5f);
            timber({x - inward * .5f, y + offset - span, low}, {x + inward * .5f, y + offset + span, high},
                   material);
        };
        course(0, 36, 32, 0, 25, "#room-vault");
        course(0, 33, 29, 25, 35, "#room-stone");
        course(0, 28, 26, 35, 44, "#room-vault");
        for (float i : {-1.f, 1.f})
            course(i * 17, 7, 14, 44, spring - 44, "#room-vault");
        course(0, 10, 22, 44, spring - 44, "#room-stone");
        course(0, 26, 25, spring - 44, spring - 35, "#room-vault");
        course(0, 31, 30, spring - 35, spring - 19, "#room-stone");
        course(0, 36, 35, spring - 19, spring, "#room-vault");
    }

    // Use the same unobstructed counter target behind each surround.
    // Only the joinery changes, so furniture, actors and picking keep
    // the same coordinates in all four plans.
    void counter(float y) {
        const bool masonry = style == RoomStyle::Vault || style == RoomStyle::Tower;
        const auto frame = style == RoomStyle::Vault ? "#room-vault" : masonry ? "#room-stone" : "#room-beam";
        const auto apron = style == RoomStyle::Timber  ? "#room-oak"
                           : style == RoomStyle::Wagon ? "#room-beam"
                           : style == RoomStyle::Vault ? "#room-lime"
                                                       : "#room-vault";
        timber({-128, y - 8, 0}, {128, y + 20, 76}, apron);
        const auto board = masonry ? frame : "#room-board";
        timber({-138, y - 16, 76}, {138, y + 28, 86}, board);
        timber({-134, y - 13, 0}, {134, y + 2, 10}, board);
        timber({-132, y - 12, 66}, {132, y + 4, 76}, board);
        for (float side : {-1.f, 1.f}) {
            const auto x = 120 * side;
            timber({x - 8, y - 14, 10}, {x + 8, y + 4, 222}, frame);
            if (masonry) {
                for (float z : {14.f, 92.f, 185.f})
                    timber({x - 13, y - 16, z - 5}, {x + 13, y + 5, z + 5}, "#room-stone");
                timber({x - 11, y - 15, 100}, {x + 11, y - 12, 178}, "#room-vault");
            } else if (style == RoomStyle::Timber) {
                timber({x - 16, y - 15, 202}, {x + 16, y + 6, 212});
                timber({x - 24, y - 16, 212}, {x + 24, y + 6, 222});
            }
        }
        const int count = style == RoomStyle::Wagon ? 4 : style == RoomStyle::Tower ? 2 : 3;
        for (int i = 1; i < count; ++i) {
            const float x = std::round(-112.f + 224.f * i / count);
            timber({x - 4, y - 12, 10}, {x + 4, y + 2, 66}, frame);
        }
        if (style == RoomStyle::Vault) {
            // A shallow pointed arch with a projecting keystone.
            for (float side : {-1.f, 1.f}) {
                const auto v = [&](float x, float z) { return Vec3(side * x, y - 14, z); };
                const auto a = v(116, 222), b = v(84, 243), c = v(0, 268);
                rib(a, b, kNorth * 6.f, 18, frame);
                rib(b, c, kNorth * 6.f, 18, frame);
                polygon("#room-stone", std::array{a, b, c, v(0, 222), v(116, 222)}, -kNorth,
                        data::BlvFace::kUntouchable);
            }
            timber({-10, y - 22, 246}, {10, y - 4, 272}, "#room-stone");
        } else if (style == RoomStyle::Wagon) {
            timber({-132, y - 10, 222}, {132, y + 3, 234}, "#room-oak");
            for (float x : {-104.f, -52.f, 0.f, 52.f, 104.f})
                timber({x - 5, y - 14, 215}, {x + 5, y + 4, 240});
        } else {
            timber({-140, y - 16, 222}, {140, y + 3, 242}, frame);
            if (style == RoomStyle::Tower)
                for (int i = -3; i <= 3; ++i)
                    timber({i * 38.f - 11, y - 14, 242}, {i * 38.f + 11, y + 2, 255}, "#room-vault");
        }
    }

    void audience(BuildingRoom& room, float half, float length) {
        // The steward stands in front of the dais. Keep the whole recess
        // open from floor to crown, with no shop fittings behind the actor.
        constexpr float jamb = 192, height = 384, depth = 256;
        for (float side : {-1.f, 1.f}) {
            wall({side * (half + jamb) * .5f, length, 0}, -kNorth, half - jamb);
            plane(lining(), {side * jamb, length + depth * .5f, height * .5f}, -kEast * side, depth, height);
        }
        plane(lining(), {0, length, (height + spring) * .5f}, -kNorth, 2 * jamb, spring - height);
        plane("#room-flags", {0, length + depth * .5f, 0}, kUp, 2 * jamb, depth);
        plane("#room-vault", {0, length + depth * .5f, height}, -kUp, 2 * jamb, depth);
        plane("#room-vault", {0, length + depth, height * .5f}, -kNorth, 2 * jamb, height);
        // A rope marks the limit of the public floor. Only the centre at
        // eye height starts a conversation. The rest blocks movement too.
        constexpr auto solid = data::BlvFace::kInvisible;
        constexpr float opening = 112, target = 222;
        const float line = length - 17;
        for (float s : {-1.f, 1.f})
            plane(lining(), {s * (opening + jamb) * .5f, line, height * .5f}, -kNorth, jamb - opening, height,
                  solid);
        plane(lining(), {0, line, (target + height) * .5f}, -kNorth, 2 * opening, height - target, solid);
        room.serviceFace = plane(lining(), {0, line, target * .5f}, -kNorth, 2 * opening, target,
                                 solid | data::BlvFace::kClickable);
        light(0, length - 90, 280, 470);
    }

    void ends(BuildingRoom& room, float half, float length, bool host) {
        const bool court = style == RoomStyle::Court;
        for (float sign : {-1.f, 1.f}) {
            wall({sign * (half + 80) * 0.5f, 0, 0}, kNorth, half - 80);
            const float x = sign * 88;
            timber({x - 9, 1, 0}, {x + 9, 15, 250});
            if (court) {
                const float post = sign * 112;
                timber({post - 14, 1, 0}, {post + 14, 26, 250}, "#room-vault");
                for (float z : {0.f, 222.f})
                    timber({post - 19, 1, z}, {post + 19, 32, z + 28}, "#room-stone");
            }
        }
        room.exitFace = plane("#room-door", {0, 0, 125}, kNorth, 160, 250, data::BlvFace::kClickable, true);
        plane(lining(), {0, 0, (250 + spring) * 0.5f}, kNorth, 160, spring - 250);
        if (court) {
            timber({-145, 1, 250}, {145, 34, 273}, "#room-vault");
            timber({-154, 1, 273}, {154, 39, 284}, "#room-stone");
            rose(0, true);
        } else {
            timber({-108, 1, 250}, {108, 16, 271});
        }
        if (!host) {
            wall({0, length, 0}, -kNorth, half * 2);
            return;
        }
        if (style == RoomStyle::Court) {
            audience(room, half, length);
            return;
        }
        for (float sign : {-1.f, 1.f}) {
            wall({sign * (half + 128) * 0.5f, length, 0}, -kNorth, half - 128);
            plane(lining(), {sign * 128, length + 68, 111}, -kEast * sign, 136, 222);
            for (float z : {106.f, 157.f, 208.f}) {
                const auto left = sign > 0 ? 53.f : -126.f;
                timber({left, length + 100, z - 6}, {left + 73, length + 136, z}, "#room-board");
            }
        }
        plane(lining(), {0, length, (222 + spring) * 0.5f}, -kNorth, 256, spring - 222);
        plane("#room-floor", {0, length + 68, 0}, kUp, 256, 136);
        plane("#room-ceiling", {0, length + 68, 222}, -kUp, 256, 136);
        plane("#room-service", {0, length + 136, 111}, -kNorth, 256, 222, 0, true);
        counter(length);
        // One target across the opening and counter. Invisible and solid:
        // a player cannot jump the counter into the host's alcove.
        room.serviceFace = plane("#room-service", {0, length - 17, 111}, -kNorth, 224, 222,
                                 data::BlvFace::kInvisible | data::BlvFace::kClickable);
        light(0, length - 70, 215, 420);
    }
};
} // namespace

RoomStyle roomStyle(const BuildingDoor& door, std::string_view type) {
    if (door.model == kStation || type == "Wagon")
        return RoomStyle::Wagon;
    if (type == "Temple" || type == "Temple Ent" || type == "Cathedral" || type == "Chapel" ||
        type == "Church" || type == "Crypt" || type == "Abbey")
        return RoomStyle::Vault;
    if (type == "Tavern" || type == "Stables" || type == "Boats")
        return RoomStyle::Timber;
    if (type == "Throne")
        return RoomStyle::Court;
    if (door.tower || type == "Tower" || type == "Lighthouse" || type == "Keep" || type == "Castle" ||
        type == "Castle Entrance" || type == "Castle Dun Ent")
        return RoomStyle::Tower;
    return RoomStyle::Timber;
}

BuildingRoom buildingRoom(const BuildingDoor& door, bool host, RoomStyle style) {
    BuildingRoom room;
    room.yaw = std::numbers::pi_v<float> * 0.5f;
    if (door.model == kStation)
        style = RoomStyle::Wagon;
    const auto half =
        style == RoomStyle::Wagon ? 192.f : std::round(std::clamp(door.size.x, 640.f, 1536.f) * 0.5f);
    const auto length =
        style == RoomStyle::Wagon ? 544.f : std::round(std::clamp(door.size.y, 736.f, 1664.f));
    auto& map = room.map.geometry;
    map.sectors.resize(2);
    map.sectors[1].darkness = 7;
    const bool service = host || door.house != 0;
    const bool tower = style == RoomStyle::Tower;
    const bool vault = style == RoomStyle::Vault;
    const bool coach = style == RoomStyle::Wagon;
    const bool court = style == RoomStyle::Court;
    const float spring = coach ? 282.f : vault ? 304.f : tower ? 332.f : court ? 464.f : kCeiling;
    const float cut = tower ? 148.f : 0.f;
    const float width = half + (vault || court ? 64.f : 0.f);
    const float height = vault ? 480.f : tower ? 448.f : court ? 656.f : kCeiling;
    const bool upper = !coach && !court && half >= 448 && length >= 1024;
    const float storey = upper ? 352.f : 0.f;
    map.sectors[1].bounds = {static_cast<i16>(-width),
                             static_cast<i16>(width),
                             0,
                             static_cast<i16>(length + (service ? (court ? 256 : 136) : 0)),
                             0,
                             static_cast<i16>(height + storey)};
    Interior make{map, style, door.seed, upper ? 352.f : spring};
    const float run = length - 2 * cut;
    const int bays = static_cast<int>(std::ceil(run / 400.f));
    if (upper)
        make.stair(half, length, cut);
    for (int level = 0; level <= (upper ? 1 : 0); ++level) {
        const bool upstairs = level == 1;
        const bool top = !upper || upstairs;
        make.deck = 352.f * level;
        make.spring = top ? spring : 352.f;
        if (tower)
            make.tower(half, length, cut, top);
        else {
            if (court) {
                make.plane("#room-court", {0, length * .5f, 0}, kUp, 256, length);
                for (float side : {-1.f, 1.f})
                    make.plane("#room-flags", {side * (half + 128) * .5f, length * .5f, 0}, kUp, half - 128,
                               length);
            } else if (!upstairs)
                make.plane("#room-floor", {0, length * 0.5f, 0}, kUp, half * 2, length);
            if (top) {
                if (vault || court || coach)
                    make.arch(half, length, bays);
                else
                    make.plane("#room-ceiling", {0, length * 0.5f, kCeiling}, -kUp, half * 2, length);
            }
        }
        if (!upstairs)
            make.ends(room, half - cut, length, service);
        else {
            make.wall({0, 0, 0}, kNorth, 2 * (half - cut));
            make.wall({0, length, 0}, -kNorth, 2 * (half - cut));
            if (style == RoomStyle::Timber)
                make.guestRoom(half, length);
        }
        if (top && vault)
            make.rose(length);
        float from = cut;
        for (int i = 0; i < bays; ++i) {
            const float to = cut + std::round(run * static_cast<float>(i + 1) / static_cast<float>(bays));
            for (float sign : {-1.f, 1.f}) {
                const bool stairSide = !top && sign > 0;
                bool window = vault || court || (upstairs && tower) ||
                              (i + (door.seed & 1U) + (sign > 0 ? 1 : 0) + level) % 2 == 0;
                if (stairSide && stairCoversSill(std::round((from + to) * 0.5f)))
                    window = false;
                if (upstairs && style == RoomStyle::Timber && sign < 0)
                    window = std::abs(2 * i + 1 - bays) <= 1; // face the guest room doorway
                make.bay(sign * half, from, to, length, window);
                if (court) {
                    make.springer(sign, half, from, length);
                    if (i + 1 == bays)
                        make.springer(sign, half, to, length);
                } else if (i > 0) {
                    const float x = sign * (half - 8);
                    // No crossbeam spans the stairwell. Continue these
                    // posts to the upper wall or the underside of the deck.
                    float head = style == RoomStyle::Timber ? 312.f : make.spring;
                    if (stairSide)
                        head = from + 12 > kStairStart && from - 12 < kStairEnd ? kCeiling : 332.f;
                    make.timber({x - 7, from - 12, 0}, {x + 7, from + 12, head});
                }
            }
            if (i > 0 && style == RoomStyle::Timber) {
                const float end = top ? half : half - 206;
                make.timber({-half, from - 13, 312}, {end, from + 13, top ? 351.f : 331.f});
                if (!top && i == bays / 2)
                    make.divider(half, from);
            }
            make.light(0, (from + to) * 0.5f, 264, static_cast<i16>(half + 240));
            from = to;
        }
    }
    return room;
}

std::optional<u16> pickBuildingRoom(const BuildingRoom& room, Vec3 eye, Vec3 direction, float reach) {
    const auto& map = room.map.geometry;
    std::optional<u16> target;
    // A partition can hide an exit or a counter even within reach.
    for (std::size_t i = 0; i < map.faces.size(); ++i) {
        const auto& face = map.faces[i];
        if (face.untouchable() || face.vertices.size() > 8)
            continue;
        const Vec3 normal(face.normal[0], face.normal[1], face.normal[2]);
        if (glm::dot(direction, normal) >= 0)
            continue;
        std::array<Vec3, 8> points;
        for (std::size_t k = 0; k < face.vertices.size(); ++k) {
            const auto v = map.vertices[face.vertices[k]];
            points[k] = {v.x, v.y, v.z};
        }
        if (auto hit =
                rayPolygon(std::span(points).first(face.vertices.size()), normal, eye, direction, reach)) {
            reach = *hit;
            target.reset();
            if (i != 0 && (i == room.exitFace || i == room.serviceFace))
                target = static_cast<u16>(i);
        }
    }
    return target;
}

} // namespace mm6r::game
