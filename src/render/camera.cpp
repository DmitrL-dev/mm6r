#include "mm6r/render/camera.h"

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace mm6r::render {

namespace {

constexpr float kMaxPitch = 1.5533430f; // 89 degrees
const Vec3 kUp(0.0f, 0.0f, 1.0f);

} // namespace

Vec3 Camera::forward() const {
    return {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
}

Vec3 Camera::right() const {
    return {std::sin(yaw), -std::cos(yaw), 0.0f};
}

Vec3 Camera::through(Vec2 point, float aspect) const {
    const float tanHalf = std::tan(fieldOfView / 2.0f);
    const Vec3 ahead = forward();
    const Vec3 side = right();
    const Vec3 up = glm::cross(side, ahead);
    return glm::normalize(ahead + (side * (point.x * tanHalf * aspect)) + (up * (point.y * tanHalf)));
}

std::optional<Vec2> Camera::onView(Vec3 point, float aspect) const {
    const float tanHalf = std::tan(fieldOfView / 2.0f);
    const Vec3 ahead = forward();
    const Vec3 side = right();
    const Vec3 up = glm::cross(side, ahead);
    const Vec3 to = point - position;
    const float depth = glm::dot(to, ahead);
    if (depth <= 0.0f) {
        return std::nullopt;
    }
    return Vec2(glm::dot(to, side) / (depth * tanHalf * aspect), glm::dot(to, up) / (depth * tanHalf));
}

void Camera::move(float forwardAmount, float rightAmount, float upAmount) {
    position += (forward() * forwardAmount) + (right() * rightAmount) + (kUp * upAmount);
}

void Camera::turn(float yawDelta, float pitchDelta) {
    yaw += yawDelta;
    pitch = std::clamp(pitch + pitchDelta, -kMaxPitch, kMaxPitch);
}

glm::mat4 Camera::view() const {
    return glm::lookAtRH(position, position + forward(), kUp);
}

glm::mat4 Camera::projection(float aspect, bool homogeneousDepth) const {
    return homogeneousDepth ? glm::perspectiveRH_NO(fieldOfView, aspect, nearPlane, farPlane)
                            : glm::perspectiveRH_ZO(fieldOfView, aspect, nearPlane, farPlane);
}

Frustum::Frustum(const Camera& camera, float aspect)
    : m_eye(camera.position), m_forward(camera.forward()), m_side(camera.right()),
      m_up(glm::cross(m_side, m_forward)), m_near(camera.nearPlane), m_far(camera.farPlane) {
    m_halfHeight = std::tan(camera.fieldOfView * 0.5f);
    m_halfWidth = m_halfHeight * aspect;
    m_sideLength = std::sqrt(1 + m_halfWidth * m_halfWidth);
    m_topLength = std::sqrt(1 + m_halfHeight * m_halfHeight);
}

bool Frustum::intersects(Vec3 centre, float radius) const {
    const auto to = centre - m_eye;
    const float depth = glm::dot(m_forward, to);
    return depth + radius >= m_near && depth - radius <= m_far &&
           std::abs(glm::dot(m_side, to)) <= depth * m_halfWidth + radius * m_sideLength &&
           std::abs(glm::dot(m_up, to)) <= depth * m_halfHeight + radius * m_topLength;
}

} // namespace mm6r::render
