#include "mm6r/assets/actor.h"

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <istream>
#include <map>
#include <utility>

namespace mm6r::assets {

HeadSculpt HeadSculpt::read(std::istream& input) {
    if (!input)
        return {};
    const auto root = nlohmann::json::parse(input, nullptr, /*allow_exceptions=*/false);
    if (!root.is_object() || !root.contains("schema") || root["schema"] != 1 || !root.contains("points") ||
        !root.contains("quads"))
        return {};

    // Version 1 is the complete neutral mesh. Even a syntactically valid
    // extract with a missing face would expose the inside of the character.
    const auto& positions = root["points"];
    const auto& faces = root["quads"];
    if (!positions.is_array() || positions.size() != 4225 || !faces.is_array() || faces.size() != 4200)
        return {};

    HeadSculpt head;
    using Edge = std::pair<u16, u16>;
    std::vector<Edge> edges;
    edges.reserve(4 * faces.size());
    head.points.reserve(positions.size());
    head.quads.reserve(faces.size());
    for (const auto& p : positions) {
        if (!p.is_array() || p.size() != 3 || !p[0].is_number() || !p[1].is_number() || !p[2].is_number())
            return {};
        const Vec3 point{p[0].get<float>(), p[1].get<float>(), p[2].get<float>()};
        if (!(std::abs(point.x) < 90 && std::abs(point.y) < 70 && point.z > 820 && point.z < 1000))
            return {};
        head.points.push_back(point);
    }
    for (const auto& face : faces) {
        if (!face.is_array() || face.size() != 4)
            return {};
        std::array<u16, 4> quad{};
        for (std::size_t i = 0; i < quad.size(); ++i) {
            if (!face[i].is_number_unsigned())
                return {};
            const auto index = face[i].get<std::uint64_t>();
            if (index >= head.points.size())
                return {};
            quad[i] = static_cast<u16>(index);
        }
        const auto& [a, b, c, d] = quad;
        const auto& v = head.points;
        const Vec3 diagonal = v[c] - v[a];
        if (b == d || glm::length(glm::cross(v[b] - v[a], diagonal)) < .0001f ||
            glm::length(glm::cross(diagonal, v[d] - v[a])) < .0001f)
            return {};
        head.quads.push_back(quad);
        for (std::size_t i = 0; i < 4; ++i)
            edges.emplace_back(quad[i], quad[(i + 1) % 4]);
    }

    // Walk only unpaired edges. A second loop, a flipped face or a
    // repeated edge would leave a gap once the neck moves.
    std::ranges::sort(edges);
    if (std::ranges::adjacent_find(edges) != edges.end())
        return {};
    std::map<u16, u16> next;
    for (const auto& [a, b] : edges) {
        if (std::ranges::binary_search(edges, Edge{b, a}))
            continue;
        if (head.points[a].z >= 855 || !next.emplace(a, b).second)
            return {};
    }
    if (next.size() != kNeck)
        return {};
    const auto back = std::ranges::find_if(next, [&](const auto& edge) {
        const auto& p = head.points[edge.first];
        return p.x < 0 && std::abs(p.y) < .01f;
    });
    if (back == next.end())
        return {};
    auto current = back->first;
    while (!next.empty()) {
        const auto step = next.find(current);
        if (step == next.end())
            return {};
        head.neck.push_back(current);
        current = step->second;
        next.erase(step);
    }
    if (current != head.neck.front() || head.points[head.neck[1]].y >= 0)
        return {};
    return head;
}
} // namespace mm6r::assets
