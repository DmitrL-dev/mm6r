#include "mm6r/assets/actor.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace mm6r::assets {
namespace {
constexpr u32 kNone = std::numeric_limits<u32>::max();

// One spatial sample can belong to both sides of a UV seam. The position
// and skin must agree across it, but each side keeps its own attributes.
struct Sample {
    u32 anchor = kNone;
    u32 first = kNone;
    float distance = 1;
};

struct Corner {
    u32 vertex;
    u32 next;
    const Sample* sample;
};

bool sameChart(const Actor& actor, u32 a, u32 b) {
    const auto& mesh = actor.surface;
    const auto uv = glm::abs(mesh.uvs[a] - mesh.uvs[b]);
    return std::max(uv.x, uv.y) < 0.09f && glm::dot(mesh.normals[a], mesh.normals[b]) > 0.25f &&
           actor.skin[a].material == actor.skin[b].material &&
           std::abs(actor.skin[a].metalness - actor.skin[b].metalness) < 0.1f &&
           std::abs(actor.skin[a].roughness - actor.skin[b].roughness) < 0.12f;
}
} // namespace

ActorDetail actorDetail(float projectedHeight) {
    if (projectedHeight < 80)
        return ActorDetail::Far;
    return projectedHeight < 184 ? ActorDetail::Middle : ActorDetail::Close;
}

void reduceActor(Actor& actor, ActorDetail detail) {
    auto& mesh = actor.surface;
    if (detail == ActorDetail::Close || actor.rig.height <= 0 || mesh.indices.empty() ||
        actor.skin.size() != mesh.positions.size() || mesh.normals.size() != mesh.positions.size() ||
        mesh.uvs.size() != mesh.positions.size())
        return;

    // About one projected pixel at a normal viewing distance. Work in
    // rest space so a joint cannot change the topology as it moves.
    const float scale = (detail == ActorDetail::Far ? 62.0f : 136.0f) / actor.rig.height;
    std::unordered_map<u64, Sample> samples;
    samples.reserve(mesh.positions.size());
    std::vector<Corner> corners;
    std::vector<u32> indices(mesh.positions.size());
    for (u32 i = 0; i < mesh.positions.size(); ++i) {
        const auto p = mesh.positions[i] * scale;
        const auto cell = glm::floor(p + 0.5f);
        // 18 bits on each axis and five per joint. Matching the pair
        // keeps a hand from being welded to its sleeve or to a weapon.
        static_assert(JointCount <= 32);
        const auto coordinate = [](float f) { return static_cast<u64>(static_cast<i64>(f)) & 0x3ffffu; };
        const auto& b = actor.skin[i];
        const u64 key = coordinate(cell.x) | (coordinate(cell.y) << 18) | (coordinate(cell.z) << 36) |
                        (static_cast<u64>(b.first) << 54) | (static_cast<u64>(b.second) << 59);
        auto& sample = samples[key];
        const float distance = glm::dot(p - cell, p - cell);
        if (distance < sample.distance) {
            sample.distance = distance;
            sample.anchor = i;
        }
        auto corner = sample.first;
        while (corner != kNone && !sameChart(actor, corners[corner].vertex, i))
            corner = corners[corner].next;
        if (corner == kNone) {
            corner = static_cast<u32>(corners.size());
            corners.push_back({i, sample.first, &sample});
            sample.first = corner;
        }
        indices[i] = corner;
    }

    ModelPart result;
    result.colour = mesh.colour;
    std::vector<Binding> skin;
    std::vector<u32> used(corners.size(), kNone);
    const auto emit = [&](u32 corner) {
        auto& index = used[corner];
        if (index == kNone) {
            const auto& c = corners[corner];
            const auto anchor = c.sample->anchor;
            index = static_cast<u32>(skin.size());
            result.positions.push_back(mesh.positions[anchor]);
            result.uvs.push_back(mesh.uvs[c.vertex]);
            result.normals.push_back(mesh.normals[c.vertex]);
            auto binding = actor.skin[anchor];
            binding.material = actor.skin[c.vertex].material;
            binding.roughness = actor.skin[c.vertex].roughness;
            binding.metalness = actor.skin[c.vertex].metalness;
            skin.push_back(binding);
        }
        result.indices.push_back(index);
    };
    const auto point = [&](u32 corner) { return mesh.positions[corners[corner].sample->anchor]; };
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const auto a = indices[mesh.indices[i]], b = indices[mesh.indices[i + 1]],
                   c = indices[mesh.indices[i + 2]];
        if (a == b || b == c || a == c)
            continue;
        const auto normal = glm::cross(point(b) - point(a), point(c) - point(a));
        if (glm::dot(normal, normal) <= 0)
            continue;
        emit(a);
        emit(b);
        emit(c);
    }
    if (result.indices.empty())
        return;
    result.picture = std::move(mesh.picture);
    const u32 side = detail == ActorDetail::Far ? 128 : 256;
    while (std::max(result.picture.width(), result.picture.height()) > side)
        result.picture = core::downsample(result.picture);
    actor.skin = std::move(skin);
    actor.fingers = {}; // the reduced topology no longer has contiguous digits
    mesh = std::move(result);
}
} // namespace mm6r::assets
