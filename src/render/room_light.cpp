#include "mm6r/render/room_light.h"

#include "mm6r/render/shadow_map.h"

#include <glm/common.hpp>
#include <glm/exponential.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mm6r::render {
namespace {

// The height of a storey (building.cpp).
constexpr float kDeck = 352.0f;

// How tall a flame stands, in map units.
float tallness(const Fire& fire) {
    return fire.flame * fire.pixel;
}

// How far a light stands from the nearest wall of the room.
float clearance(const RoomShell& shell, Vec3 at) {
    return std::max(0.0f, std::min({shell.half - std::abs(at.x), at.y, shell.bounds.x - at.y}));
}

// A cluster of candles shines as one light, from the flame in its midst:
// between two flames could stand a candlestick or an urn. Only a hoop of them
// shines from its open middle. The eye has grown used to the room, so its
// fires reach farther than those of a cave, and a lamp farther than a candle.
// Each keeps its own id, by which its shadows are kept (FireShadowPlan).
std::vector<assets::FireLight> flameLights(const RoomShell& shell, std::span<const Fire> fires,
                                           double seconds) {
    constexpr float kCluster = 72.0f;
    constexpr float kReach = 1.18f;
    constexpr float kHoop = 20.0f;   // the least radius of an open middle
    constexpr float kCandle = 10.0f; // the height of its flame
    constexpr float kSeat = 0.3f;    // of it, where its light stands
    std::vector<assets::FireLight> lights;
    std::vector<bool> taken(fires.size(), false);
    for (std::size_t i = 0; i < fires.size(); ++i) {
        if (taken[i])
            continue;
        std::vector<std::size_t> cluster;
        Vec3 sum(0);
        for (std::size_t k = i; k < fires.size(); ++k) {
            const bool joins =
                k == i || (!taken[k] && !fires[k].rag && !fires[i].rag && fires[k].flame == fires[i].flame &&
                           glm::length(fires[k].base - fires[i].base) <= kCluster);
            if (!joins)
                continue;
            taken[k] = true;
            cluster.push_back(k);
            sum += fires[k].base;
        }
        const auto count = static_cast<float>(cluster.size());
        const Vec3 middle = sum / count;
        const auto away = [&](std::size_t k) { return glm::length(fires[k].base - middle); };
        const auto nearest = *std::ranges::min_element(cluster, {}, away);
        const auto& heart = fires[nearest];
        auto light = flameLight(heart, seconds);
        light.id = nearest + 1;
        // Out of the draught a small flame stirs by less than the width of its
        // wick. Its strength flickers, and the shadows it throws stand still.
        if (!heart.rag) {
            light.position = heart.base + Vec3(0, 0, kSeat * tallness(heart));
            light.radius = heart.light;
        }
        if (cluster.size() > 2 && glm::length(heart.base - middle) > kHoop)
            light.position += middle - heart.base;
        light.radius *= kReach;
        if (!heart.rag)
            light.radius *= std::pow(count, 0.25f) * std::sqrt(tallness(heart) / kCandle);
        // The shader squares the colour of a light. Close to a wall a row of
        // candles is no point: each lights the stone beside itself, and as one
        // they would bleach it.
        const float open = glm::smoothstep(40.0f, 140.0f, clearance(shell, light.position));
        light.colour *= (heart.rag ? 1.25f : 1.05f) * std::pow(count, glm::mix(0.2f, 0.4f, open));
        lights.push_back(light);
    }
    return lights;
}

// The windows as lights: the sky through each, and the beam that strikes the
// old uneven glass and scatters in it. Those of the other storey fade as the
// eye leaves it behind on the stairs.
std::vector<assets::FireLight> paneLights(const RoomShell& shell, const RoomDaylight& light, float eye) {
    constexpr float kReach = 1200.0f;
    constexpr float kSky = 3.2f;
    constexpr float kScattered = 0.12f;
    constexpr float kFaintest = 0.01f;
    const Vec3 stained = Vec3(0.75f, 0.80f, 1.0f) * 0.4f;
    const bool storeys = shell.bounds.z <= kDeck;
    const float upstairs = glm::smoothstep(-70.0f, 70.0f, eye - kDeck);
    std::vector<assets::FireLight> lights;
    for (const auto& pane : shell.panes) {
        const float struck = std::max(0.0f, -glm::dot(light.towards, pane.inward));
        Vec3 colour = light.sky * kSky + light.beam * (kScattered * struck);
        if (pane.round)
            colour *= stained;
        if (storeys)
            colour *= pane.centre.z < kDeck ? 1.0f - upstairs : upstairs;
        if (std::max({colour.r, colour.g, colour.b}) <= kFaintest)
            continue;
        lights.push_back({.position = pane.centre,
                          .radius = kReach,
                          .colour = glm::sqrt(colour),
                          .outward = pane.inward,
                          .pane = pane.round ? assets::Pane::Rose : assets::Pane::Room});
    }
    return lights;
}

} // namespace

RoomShell roomShell(const data::BlvMap& map, Vec2 size) {
    constexpr float kMost = std::numeric_limits<float>::max();
    RoomShell shell;
    shell.half = size.x * 0.5f;
    shell.low = Vec3(kMost);
    shell.high = Vec3(-kMost);
    Vec3 roseLow(kMost), roseHigh(-kMost);
    float partition = 0, lowest = kMost, highest = -kMost;
    for (const auto& face : map.faces) {
        const auto& b = face.bounds;
        const Vec3 low(b.minX, b.minY, b.minZ), high(b.maxX, b.maxY, b.maxZ);
        shell.low = glm::min(shell.low, low);
        shell.high = glm::max(shell.high, high);
        // An invisible horizontal lintel spans the aisle through a partition.
        if (face.invisible() && b.minZ == b.maxZ && b.minZ > 0 && high.z < kDeck && b.minX < 0 && b.maxX > 0)
            partition = std::max(partition, high.y);
        const Vec3 inward = Vec3(face.normal[0], face.normal[1], face.normal[2]) / 65536.0f;
        if (face.texture == "#room-rose") {
            roseLow = glm::min(roseLow, low);
            roseHigh = glm::max(roseHigh, high);
            shell.rose.w = inward.y > 0 ? 1.0f : -1.0f;
        } else if (face.texture == "#room-window") {
            const Vec3 centre = (low + high) * 0.5f;
            shell.panes.push_back({.centre = centre, .inward = inward});
            lowest = std::min(lowest, centre.z);
            highest = std::max(highest, centre.z);
        }
    }
    if (highest - lowest > 1.0f)
        shell.tier = highest - lowest;
    if (shell.rose.w != 0.0f) {
        const Vec3 centre = (roseLow + roseHigh) * 0.5f;
        shell.panes.push_back({.centre = centre, .inward = {0, shell.rose.w, 0}, .round = true});
        shell.rose = {centre.y, centre.z, (roseHigh.z - roseLow.z) * 0.5f, shell.rose.w};
    }
    const float top = map.sectors.size() > 1 ? static_cast<float>(map.sectors[1].bounds.maxZ) : shell.high.z;
    shell.bounds = {size.y, partition, top >= 2 * kDeck ? kDeck : top};
    return shell;
}

std::vector<Fire> roomFires(const assets::FurnishingRoom& room) {
    std::vector<Fire> fires;
    // The shader measures a flame in the pixels of a torch's picture, and its
    // light gathers over that many of them. A candle is a small flame seen from
    // close by, not one two pixels thick: drop-shaped, narrow at the wick.
    constexpr float kFine = 0.14f;
    for (const auto& flame : assets::furnishingFires(room)) {
        const bool hearth = flame.height > 20;
        const float pixel = hearth ? 1.0f : kFine;
        fires.push_back({.base = flame.base,
                         .pixel = pixel,
                         .head = hearth ? 24.0f : 2.2f / pixel,
                         .flame = flame.height / pixel,
                         .sector = 1,
                         .seed = static_cast<float>(fires.size()) * 7.31f,
                         .pileDepth = hearth ? 6.0f : 0.0f,
                         .pileWidth = hearth ? 61.0f : 0.0f,
                         .mouth = hearth ? 40.0f : 1.2f / pixel,
                         .pace = hearth ? 0.91f : 0.62f,
                         .light = hearth ? 540.0f : 214.0f,
                         .rag = hearth});
    }
    return fires;
}

RoomLight lightRoom(const RoomShell& shell, std::span<const Fire> fires, const Camera& camera, double seconds,
                    RoomWeather& weather, bool homogeneousDepth) {
    RoomLight out;
    auto& light = weather.daylight;
    out.flames = assets::nearestFireLights(flameLights(shell, fires, seconds), {}, camera.position,
                                           light.on ? kRoomFlames : kMaxFireLights);
    if (!light.on)
        return out;

    // The night outdoors is painted bright enough to walk by. Beside a fire
    // the eye takes less of it, though a flash of lightning still fills the room.
    constexpr float kNight = 0.35f;
    light.sky *= glm::mix(kNight, 1.0f, glm::smoothstep(0.25f, 0.8f, light.sky.g));

    // The sun creeps on by far less than a texel of its depth map in a frame.
    // It moves here in steps of half a unit at the end of a long room, and each
    // map lasts until the next one.
    constexpr float kStep = 1.0f / 2048;
    light.towards = glm::normalize(glm::round(light.towards / kStep) * kStep);

    // The counter of a room with no window in its sight takes its share of
    // the common light instead. The opening stays as a mark that there is a
    // sky, and sends nothing of its own.
    if (weather.window.bounds.x <= 0)
        weather.window.bounds = shell.bounds;
    if (weather.window.centre.x == 0) {
        weather.window.centre = {shell.half, 0.5f * shell.bounds.x, 191};
        weather.incident = Vec3(0);
        light.hostShare = 1;
    }

    float entering = 0;
    bool sides = false;
    for (const auto& pane : shell.panes) {
        const float struck = std::max(0.0f, -glm::dot(light.towards, pane.inward));
        entering += struck;
        sides |= !pane.round && struck > 0.02f;
    }
    const bool shines = std::max({light.beam.r, light.beam.g, light.beam.b}) > 0.004f;
    const bool rose = shines && light.towards.y * shell.rose.w < -0.02f;
    light.half = shines && (sides || rose) ? shell.half : 0.0f;
    light.tier = shell.tier;
    light.rose = rose ? shell.rose : Vec4(0);
    if (shines && (sides || rose)) {
        constexpr int kSide = ShadowMap::kResolution;
        out.beam = boxCascade(light.towards, shell.low, shell.high, kSide, homogeneousDepth);
    }

    const Vec3 embers = fires.empty() ? Vec3(0.120f, 0.120f, 0.130f) : Vec3(0.130f, 0.108f, 0.082f);
    const float glazed = std::min(1.0f, static_cast<float>(shell.panes.size()) / 3.0f);
    const float returned = shines ? std::min(0.10f, 0.035f * entering) : 0.0f;
    light.fill = embers + light.sky * (0.16f * glazed) + light.beam * returned;

    // Ahead of the eye, where the room is seen.
    const Vec3 focus = camera.position + camera.forward() * 350.0f;
    out.panes = assets::nearestFireLights(paneLights(shell, light, camera.position.z), {}, focus,
                                          std::min(kRoomPanes, kMaxFireLights - out.flames.size()));
    return out;
}

} // namespace mm6r::render
