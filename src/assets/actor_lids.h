#pragma once

#include "mm6r/core/types.h"

#include <glm/ext/matrix_transform.hpp>

namespace mm6r::assets::eyelid {
// The lid mesh and every overlay turn about the same axis. The pivot is
// specified in the facial sculpt's unit, one thousandth of standing height.
inline constexpr float kBlinkAngle = .61f;
inline constexpr Vec3 kLidPivot{38, 0, 907.8f};

inline void lower(glm::mat4& lid, float height, float angle) {
    const Vec3 pivot = kLidPivot * (height / 1000);
    const auto rotated = glm::rotate(glm::translate(lid, pivot), angle, Vec3(0, 1, 0));
    lid = glm::translate(rotated, -pivot);
}
} // namespace mm6r::assets::eyelid
