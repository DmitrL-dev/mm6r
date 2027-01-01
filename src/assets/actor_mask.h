#pragma once

#include "actor_sculpt.h"

namespace mm6r::assets::sculpt {
// A compact head for the humanoid creatures. Surface relief and attachments
// share a local coordinate system so the eyelids follow the cheek and brow.
struct Mask {
    int skin, dark, hair, eye, pupil, gloss;
    float width, slant, depth;

    Vec3 section(float z) const {
        constexpr std::array<Vec4, 16> profiles{{{780, 81, 85, 3},
                                                 {785, 54, 99, 21},
                                                 {794, 22, 106, 42},
                                                 {801, 8, 106, 49},
                                                 {809, -9, 110, 54},
                                                 {819, -17, 112, 58},
                                                 {831, -23, 111, 63},
                                                 {841, -27, 112, 66},
                                                 {856, -31, 109, 67},
                                                 {869, -33, 111, 66},
                                                 {879, -34, 111, 67},
                                                 {890, -34, 106, 65},
                                                 {904, -28, 98, 61},
                                                 {917, -19, 85, 52},
                                                 {928, 1, 68, 35},
                                                 {936, 27, 32, 3}}};
        const auto end = std::ranges::lower_bound(profiles, z, {}, &Vec4::x);
        const auto i = std::clamp<std::ptrdiff_t>(end - profiles.begin(), 1, profiles.size() - 1);
        const auto a = profiles[i - 1], b = profiles[i];
        const auto q = glm::mix(a, b, (z - a.x) / (b.x - a.x));
        return {q.y, q.z, q.w * width};
    }

    float seam(float y) const { return 812 + 1.3f * std::cos(.16f * y) + .039f * y; }

    float sculpt(float y, float z) const {
        const float d = std::abs(y);
        const auto swell = [&](float cy, float cz, float w, float h) {
            return ease(1, 0, sq((d - cy) / w) + sq((z - cz) / h));
        };
        const float orbit = swell(28, 854 + (d - 28) * slant, 22, 15);
        const float brow = swell(24, 865 + (d - 23) * .13f, 29, 11);
        const float cheek = swell(40, 837, 23, 19);
        const float tip = swell(0, 834, 14, 10);
        const float alar = swell(11, 833, 10, 8);
        const float bridge = swell(0, 846, 12, 30);
        const float upper = swell(9, seam(y) + 2, 19, 4.5f);
        const float lower = swell(0, seam(y) - 3, 22, 5);
        const float chin = swell(0, 797, 31, 10);
        return -9 * orbit + 7 * brow + 8 * cheek + depth * (16 * tip + 12 * bridge + 9 * alar) +
               3.5f * upper + 5 * lower + 5 * chin - 3 * swell(0, 822, 4, 8);
    }

    Vec3 anchor(float y, float z, float lift) const {
        const auto r = section(z);
        const float facing = std::sqrt(std::max(0.f, 1 - sq(y / r.z)));
        return {glm::mix(r.x, r.y, .5f + .5f * facing) + sculpt(y, z) + lift, y, z};
    }

    // The same mapping locates a complexion texel and its facial landmarks.
    static float azimuth(float u) {
        const float phase = (u - .5f) * turn;
        return phase - .63f * std::sin(phase);
    }
    static float elevation(float v) { return 780 + 156 * v; }

    void build(Sculpt& m, int complexion = -1) const {
        m.surface(Head, complexion < 0 ? skin : complexion, 72, 58, [&](float u, float v, int) {
            const float z = elevation(v);
            const auto r = section(z);
            const float a = azimuth(u);
            const float facing = std::cos(a), y = std::sin(a) * r.z;
            return Vertex{
                {glm::mix(r.x, r.y, .5f + .5f * facing) + sculpt(y, z) * ease(.16f, .56f, facing), y, z}};
        });
        m.surface(
            Head, dark, 22, 2,
            [&](float u, float v, int) {
                const float y = (u - .5f) * 45;
                const float z = seam(y) + 2.35f * (v - .5f) * std::sin(pi * u);
                return Vertex{anchor(y, z, .93f)};
            },
            false);
        for (float s : {-1.f, 1.f}) {
            const auto eyePoint = [&](float t, float v, float lift) {
                const float y = s * (28 + 14 * t);
                const float extent = std::max(0.f, 1 - t * t);
                const float z = 854 + 14 * slant * t + (v - .46f) * 9.3f * extent;
                return anchor(y, z, lift + 4.9f * extent * (1 - .24f * sq(v - .5f)));
            };
            m.surface(
                Head, eye, 24, 8,
                [&](float u, float v, int) { return Vertex{eyePoint(s * (2 * u - 1), v, 1.2f)}; }, false);
            m.surface(
                Head, pupil, 14, 7,
                [&](float u, float v, int) {
                    const float t = (u - .5f) * .65f;
                    const float h = ease(.33f, .16f, std::abs(t));
                    return Vertex{eyePoint(s * t, .51f + (v - .5f) * h * .95f, 1.52f)};
                },
                false);
            m.oval(Head, gloss, eyePoint(.08f * s, .69f, 1.82f), {.68f, .86f, .83f}, 7);
            for (int k = 0; k < 2; ++k) {
                m.surface(
                    Head, skin, 24, 5,
                    [&](float u, float v, int) {
                        const float t = s * (2 * u - 1);
                        const auto p = eyePoint(t, k ? 1.f : 0.f, 1.27f);
                        const float blend = k ? v : 1 - v;
                        const float z = p.z + (k ? 1 : -1) * blend * (8 - 4 * t * t);
                        Vec3 q = glm::mix(p, anchor(p.y, z, -1.2f), blend);
                        q.z = z;
                        q.x += 1.23f * std::sin(pi * blend);
                        return Vertex{q};
                    },
                    false);
            }
            std::array<Vec4, 16> brow{};
            for (unsigned j = 0; j < brow.size(); ++j) {
                const float t = float(j) / (brow.size() - 1);
                const float y = s * (9 + 42 * t), z = 864 + 8 * std::sin(1.98f * t) + slant * 9 * t;
                brow[j] = {anchor(y, z, 1), .25f + 2.91f * std::sin(pi * std::pow(t, .72f))};
            }
            m.path(Head, hair, brow, 7, .64f);
            m.oval(Head, dark, anchor(s * 10.4f, 830, 1), {1.46f, 3.6f, 1.9f}, 10);
        }
    }
};
} // namespace mm6r::assets::sculpt
