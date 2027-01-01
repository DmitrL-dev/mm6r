#include "mm6r/assets/actor.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace {
using namespace mm6r;
using namespace mm6r::assets;

TEST_CASE("Actor detail follows projected rest height") {
    CHECK(actorDetail(18) == ActorDetail::Far);
    CHECK(actorDetail(105) == ActorDetail::Middle);
    CHECK(actorDetail(290) == ActorDetail::Close);
    Actor empty;
    reduceActor(empty, ActorDetail::Far);
    CHECK(empty.surface.positions.empty());
}

std::array<Vec3, 2> bounds(const Actor& actor, data::MonsterPose pose) {
    const auto bones = animate(actor.rig, pose, 0.38, 0.93f);
    Vec3 low(1e6f), high(-1e6f);
    for (std::size_t i = 0; i < actor.skin.size(); ++i) {
        const Vec4 p(actor.surface.positions[i], 1);
        const auto b = actor.skin[i];
        const auto v = Vec3((bones[b.first] * p) * (1 - b.blend) + (bones[b.second] * p) * b.blend);
        low = glm::min(low, v);
        high = glm::max(high, v);
    }
    return {low, high};
}

TEST_CASE("Distant actor meshes keep the silhouette, UVs and skeleton across poses") {
    SpriteViews source;
    source[0] = core::Image(70, 130);
    std::ranges::fill(source[0].pixels(), core::Rgba8{147, 89, 76, 255});
    for (auto body : {Body::Human, Body::Skirt, Body::Drake, Body::Spider, Body::Bat}) {
        CAPTURE(static_cast<int>(body));
        const auto full = bindActor(source, body, 4);
        REQUIRE(!full.skin.empty());
        std::size_t triangles = full.surface.indices.size();
        for (auto detail : {ActorDetail::Close, ActorDetail::Middle, ActorDetail::Far}) {
            CAPTURE(static_cast<int>(detail));
            auto model = full;
            reduceActor(model, detail);
            const auto& m = model.surface;
            for (std::size_t hand = 0; hand < model.fingers.size(); ++hand) {
                const auto count = detail == ActorDetail::Close ? full.fingers[hand].count : 0u;
                CHECK(model.fingers[hand].count == count);
            }
            CHECK(model.rig.pivots == full.rig.pivots);
            CHECK(model.rig.variant == full.rig.variant);
            CHECK(model.rig.strideLength() == full.rig.strideLength());
            REQUIRE(m.positions.size() == model.skin.size());
            REQUIRE(m.normals.size() == model.skin.size());
            REQUIRE(m.uvs.size() == model.skin.size());
            REQUIRE(!m.indices.empty());
            REQUIRE(m.indices.size() % 3 == 0);
            REQUIRE(*std::ranges::max_element(m.indices) < model.skin.size());
            REQUIRE_FALSE(m.picture.empty());
            bool face = false, neck = false, hair = false, cornea = false;
            for (std::size_t i = 0; i < model.skin.size(); ++i) {
                const auto& b = model.skin[i];
                if (b.material == ActorMaterial::Default)
                    continue;
                const auto uv = m.uvs[i] * 512.f;
                if (b.material == ActorMaterial::Cornea) {
                    if (b.second != Head || (b.first != Tip && b.first != Head) || uv.x < 164 ||
                        (uv.x >= 327 && uv.x < 349) || uv.y < 452 || uv.y >= 512 || b.metalness != 0 ||
                        b.roughness >= .57f)
                        FAIL("Cornea lost its eye panel or binding");
                    cornea = true;
                    continue;
                }
                if (b.material == ActorMaterial::Hair) {
                    if (uv.x < 42 || uv.x > 512 || uv.y < 64 || uv.y >= 160 || b.metalness > 0 ||
                        b.roughness < .6f)
                        FAIL("Hair sampled outside its scalp panel");
                    hair = true;
                    continue;
                }
                if (b.second != Head || b.first == Tip || b.metalness > 0 || b.roughness <= .57f)
                    FAIL("An eye, metal or garment acquired the skin finish");
                if (b.first == Spine) {
                    if (uv.x < 16 || uv.x >= 164 || uv.y < 288 || uv.y >= 384)
                        FAIL("The throat lost its own material at a UV seam");
                    neck = true;
                } else if (uv.x >= 164 && uv.y >= 160 && uv.y < 452) {
                    face = true;
                } else if (uv.x >= 42 || uv.y < 64 || uv.y >= 160)
                    FAIL("Skin sampled outside the face and ear panels");
            }
            const bool human = body == Body::Human || body == Body::Skirt;
            CHECK(face == human);
            CHECK(neck == human);
            CHECK(hair == human);
            if (!human || detail == ActorDetail::Close)
                CHECK(cornea == human);
            for (std::size_t i = 0; i < m.indices.size(); i += 3) {
                const auto material = model.skin[m.indices[i]].material;
                if (model.skin[m.indices[i + 1]].material != material ||
                    model.skin[m.indices[i + 2]].material != material)
                    FAIL("Actor finish interpolated onto a neighbouring material");
            }
            if (detail == ActorDetail::Close) {
                CHECK(m.indices == full.surface.indices);
                CHECK(m.positions == full.surface.positions);
                CHECK(m.picture.pixels() == full.surface.picture.pixels());
                continue;
            }
            CHECK(m.indices.size() < triangles);
            triangles = m.indices.size();
            if (detail == ActorDetail::Far && (body == Body::Human || body == Body::Skirt)) {
                CHECK(triangles * 3 < full.surface.indices.size());
                CHECK(m.picture.width() <= 256);
            }
            bool valid = true;
            for (std::size_t i = 0; i < model.skin.size(); ++i) {
                const auto& b = model.skin[i];
                const auto uv = m.uvs[i];
                valid = valid && b.first < JointCount && b.second < JointCount && b.blend >= 0 &&
                        b.blend <= 1 && b.roughness > 0 && b.roughness <= 1 && b.metalness >= 0 &&
                        b.metalness <= 1 && uv.x >= 0 && uv.x <= 1 && uv.y >= 0 && uv.y <= 1 &&
                        std::abs(glm::length(m.normals[i]) - 1.0f) < 0.001f;
            }
            for (std::size_t i = 0; i < m.indices.size(); i += 3) {
                const auto a = m.positions[m.indices[i]], b = m.positions[m.indices[i + 1]],
                           c = m.positions[m.indices[i + 2]];
                valid = valid && glm::length(glm::cross(b - a, c - a)) > 0;
            }
            CHECK(valid);
            using Pose = data::MonsterPose;
            for (auto pose : {Pose::Standing, Pose::Walking, Pose::MeleeAttack, Pose::Dead}) {
                const auto before = bounds(full, pose), after = bounds(model, pose);
                for (unsigned edge = 0; edge < 2; ++edge)
                    CHECK(glm::distance(before[edge], after[edge]) < 0.045f * model.rig.height);
            }
        }
    }
}
} // namespace
