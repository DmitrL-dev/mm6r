#include "mm6r/game/exposure.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace mm6r::game {

Collider shelterCollider(const data::OdmMap& map) {
    Collider collider;
    for (const auto& model : map.models) {
        const auto vertex = [&](auto id) {
            const auto& v = model.vertices[id];
            return Vec3(v[0], v[1], v[2]);
        };
        for (const auto& face : model.faces) {
            // Only drawn surfaces intercept rain. A visible awning can be
            // passable, and an invisible wall can block the party.
            if (face.invisible() || face.texture.empty() || face.vertices.size() < 3) {
                continue;
            }
            const auto& ids = face.vertices;
            if (std::ranges::any_of(ids, [&](auto id) { return id >= model.vertices.size(); })) {
                continue;
            }
            // Outdoor faces can fold out of their stored plane. Match the
            // triangle fan of MeshBuilder::addPolygon, including its diagonal.
            const Vec3 first = vertex(ids.front());
            for (std::size_t i = 1; i + 1 < ids.size(); ++i) {
                const std::array triangle{first, vertex(ids[i]), vertex(ids[i + 1])};
                collider.addFace(triangle, glm::cross(triangle[1] - first, triangle[2] - first));
            }
        }
    }
    return collider;
}

float skyExposure(const Collider& collider, Vec3 eye, Vec2 wind) {
    // Three staggered rings of eight rays. Opposite rays share a direction
    // in this half-circle and always sum to two units of sky. The vertical
    // ray also catches a narrow ledge directly overhead.
    static const auto spokes = [] {
        std::array<Vec2, 12> result{};
        for (std::size_t i = 0; i < result.size(); ++i) {
            const float angle = (static_cast<float>(i) + .5f) * std::numbers::pi_v<float> / result.size();
            result[i] = {std::cos(angle), std::sin(angle)};
        }
        return result;
    }();
    constexpr std::array kSlopes{.12f, .27f, .52f};
    constexpr float kRise = 3072.0f;
    const Vec3 top = eye + Vec3{0, 0, kRise};
    float open = collider.clear(eye, top) ? 1.0f : 0.0f;
    // Keep sample positions fixed while the wind changes. Incoming drops
    // give the upwind side more weight even at the edge of an awning.
    wind /= std::max(1.0f, glm::length(wind));
    for (std::size_t i = 0; i < spokes.size(); ++i) {
        const Vec3 offset{spokes[i] * (kRise * kSlopes[i % kSlopes.size()]), 0.0f};
        const bool forward = collider.clear(eye, top + offset);
        const bool backward = collider.clear(eye, top - offset);
        if (forward && backward) {
            open += 2;
        } else if (forward || backward) {
            const float bias = .8f * glm::dot(wind, spokes[i]);
            open += backward ? 1 + bias : 1 - bias;
        }
    }
    return open / (1 + 2 * spokes.size());
}

} // namespace mm6r::game
