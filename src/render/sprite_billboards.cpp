#include "mm6r/render/sprite_billboards.h"

#include "mm6r/assets/actor.h"
#include "mm6r/assets/actor_attention.h"
#include "mm6r/assets/actor_gesture.h"
#include "mm6r/assets/actor_speech.h"
#include "mm6r/assets/ground_cover.h"
#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/assets/sprite_volume.h"
#include "mm6r/core/log.h"
#include "mm6r/render/precipitation_pass.h"
#include "mm6r/render/texture.h"
#include "mm6r/shaders/fountain.h"
#include "mm6r/shaders/outline.h"
#include "mm6r/shaders/skin.h"
#include "mm6r/shaders/world.h"

#include <bgfx/bgfx.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"
#include "world_lighting.h"

namespace mm6r::render {

namespace {

constexpr std::array<float, 4> kWhite{1.0f, 1.0f, 1.0f, 1.0f};

// As assets::WorldVertex; no plane nor sector: every light near lights it.
struct Vertex {
    float x, y, z, u, v, darkness;
    float nx = 0.0f, ny = 0.0f, nz = 0.0f, sector = 0.0f;
    float uMin = 1.0f, vMin = 1.0f, uMax = 0.0f, vMax = 0.0f; // not kept to (WorldVertex)
};

// The ground cover keeps hundreds of thousands of vertices. They carry the same
// attributes as Vertex in little more than half the space.
struct CoverVertex {
    float x, y, z;
    std::array<i16, 2> uv;
    std::array<u8, 4> reach; // in the first, of kCoverReach. Zero: the ring's own rule
    std::array<i16, 4> normal;
    std::array<u8, 4> range{255, 255, 0, 0}; // not kept to, as in Vertex
};
static_assert(sizeof(CoverVertex) == 32);
constexpr float kCoverReach = 1024.0f; // coverVertex in foliage.sh

// A number from 0 to 1 which belongs to one placement of a plant. Every
// irrational step gives another series, with neighbours far apart in it.
float own(std::size_t placement, double step) {
    const double n = static_cast<double>(placement) * step;
    return static_cast<float>(n - std::floor(n));
}

// Soil, age and season differ from plant to plant: a lighter or a darker
// green, a warmer or a cooler one. It multiplies the lit colour.
std::array<float, 4> seasoned(std::size_t placement) {
    const float light = .89f + .22f * own(placement, .41421356);
    const float warm = own(placement, .73205081) - .5f;
    return {light * (1 + .16f * warm), light * (1 + .02f * warm), light * (1 - .20f * warm), 1.0f};
}

// Only the close-up of the person offering a choice needs a mutable mesh.
// Keep the rest of the figure resident, including its original skin weights.
struct MovingFingers {
    struct Hand {
        u32 first = 0;
        std::vector<Vertex> vertices;
        float curl = 0;
    };
    std::array<Hand, 2> hands;
    bgfx::DynamicVertexBufferHandle buffer = BGFX_INVALID_HANDLE;
    ~MovingFingers() {
        if (bgfx::isValid(buffer))
            bgfx::destroy(buffer);
    }

    void pose(const assets::Rig& rig, const ActorFocus& focus) {
        const float t = static_cast<float>(focus.gestureSeconds);
        const bool reveal = focus.hands == ActorFocus::Hands::RevealLeft;
        const float held = reveal ? static_cast<float>(focus.offeredFor) : 0.f;
        const float close = glm::smoothstep(0.f, .22f, held + t);
        const float opening = glm::smoothstep(std::max(.14f, .22f - held), .58f, t);
        for (std::size_t i = 0; i < hands.size(); ++i) {
            auto& hand = hands[i];
            const bool left = i == 0;
            const float curl = reveal && left ? close * (1.f - opening) : close;
            if (curl == hand.curl)
                continue;
            const auto pose = assets::curlFingers(rig, left, curl);
            const auto n = hand.vertices.size();
            if (pose.positions.size() != n || pose.normals.size() != n)
                continue;
            for (std::size_t j = 0; j < n; ++j) {
                auto& v = hand.vertices[j];
                const auto p = pose.positions[j], normal = pose.normals[j];
                v.x = p.x;
                v.y = p.y;
                v.z = p.z;
                v.nx = normal.x;
                v.ny = normal.y;
                v.nz = normal.z;
            }
            bgfx::update(buffer, hand.first,
                         bgfx::copy(hand.vertices.data(), static_cast<u32>(n * sizeof(Vertex))));
            hand.curl = curl;
        }
    }
};

// How the wind and the sky reach one vertex of a plant. The first three are
// the `give` of plantView in foliage.sh, in the units of the model.
struct Sway {
    float stem = 0;
    float limb = 0;
    float leaf = 0;
    float openness = 1; // the share of the sky seen past the rest of the crown
};

// Every lane but a tree's leaf follows from the place alone, so that parts
// which touch move as one. A spray is still where it leaves its twig.
Sway swayAt(assets::Plant plant, Vec3 p, Vec2 uv, float height, float width, bool leafy) {
    const float up = std::clamp(p.z / height, 0.f, 1.f);
    const float out = std::clamp(glm::length(Vec2(p)) / width, 0.f, 1.f);
    if (plant == assets::Plant::Flowers) {
        return {.stem = .16f * height * up * up,
                .limb = .05f * height * up,
                .leaf = .02f * height * up * up,
                .openness = std::lerp(.55f, 1.f, up)};
    }
    Sway sway{.stem = .045f * height * up * up, .limb = .016f * height * out * up};
    if (!leafy)
        return sway;
    // The second tile of the plant atlas holds the sprays (plant_volume.cpp).
    if (uv.x > .2f && uv.x < .4f) {
        const float along = std::clamp((uv.y - .04f) / .92f, 0.f, 1.f);
        const float outer = glm::smoothstep(.15f, .85f, std::max(out, 2.5f * up - 1.5f));
        sway.leaf = .010f * height * along;
        sway.openness = std::lerp(.58f, 1.f, along) * std::lerp(.64f, 1.f, outer);
    } else {
        sway.openness = 1 - .36f * glm::smoothstep(.22f, .58f, up);
    }
    return sway;
}

// One buffer pair and texture per pose, shared across placements. The
// actor's position, turn and size are per draw, including the light views.
struct Volume {
    bgfx::VertexBufferHandle vertices = BGFX_INVALID_HANDLE;
    std::unique_ptr<MovingFingers> fingers;
    std::unique_ptr<Volume> streams;
    bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    Texture texture;
    std::size_t bytes = 0;
    u64 lastFrame = 0;
    bool fullHead = false;              // a fitted one on a sheet of its own
    std::optional<assets::Plant> plant; // set before upload
    std::optional<assets::Rig> rig;
    float restScale = 1;
    float radius = 0;

    Volume() = default;
    Volume(const Volume&) = delete;
    Volume& operator=(const Volume&) = delete;
    ~Volume() {
        if (bgfx::isValid(vertices)) {
            bgfx::destroy(vertices);
        }
        if (bgfx::isValid(indices)) {
            bgfx::destroy(indices);
        }
    }

    // A cactus stands as stiff as a post.
    bool sways() const { return plant && *plant != assets::Plant::Cactus; }

    void upload(const assets::ModelPart& mesh, const bgfx::VertexLayout& layout, bool mipmaps = false,
                std::span<const assets::Binding> skin = {}, std::array<assets::FingerSpan, 2> digits = {}) {
        if (mesh.indices.empty() || mesh.picture.empty()) {
            return;
        }
        texture = mipmaps
                      ? Texture(std::span(&mesh.picture, 1), Texture::Filter::Linear, Texture::Wrap::Clamp)
                      : Texture(mesh.picture, Texture::Filter::Linear);
        if (!texture.valid()) {
            return;
        }
        const auto vertexBytes = static_cast<u32>(mesh.positions.size() * sizeof(Vertex));
        const auto indexBytes = static_cast<u32>(mesh.indices.size() * sizeof(u32));
        const auto* memory = bgfx::alloc(vertexBytes);
        auto* v = reinterpret_cast<Vertex*>(memory->data);
        float farthest = 0;
        float tall = 1, wide = 1;
        bool leafy = false;
        for (std::size_t i = 0; sways() && i < mesh.positions.size(); ++i) {
            tall = std::max(tall, mesh.positions[i].z);
            wide = std::max(wide, glm::length(Vec2(mesh.positions[i])));
            leafy |= mesh.uvs[i].x > .2f && mesh.uvs[i].x < .4f;
        }
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            const auto p = mesh.positions[i];
            farthest = std::max(farthest, glm::dot(p, p));
            const auto n = mesh.normals[i];
            const auto uv = mesh.uvs[i];
            v[i] = {p.x, p.y, p.z, uv.x, uv.y, 0, n.x, n.y, n.z};
            if (sways()) {
                const auto sway = swayAt(*plant, p, uv, tall, wide, leafy);
                v[i].darkness = sway.stem;
                v[i].sector = sway.leaf;
                // A lower bound past the upper one: no range to keep to.
                v[i].uMin = v[i].vMin = 1e6f;
                v[i].uMax = sway.limb;
                v[i].vMax = sway.openness;
            }
            // A rigid local mesh passes a_texcoord3 straight to v_range.
            // Its last pair carries the same finish as on an actor.
            if (streams) {
                const bool copper = uv.x > .5f;
                v[i].uMax = copper ? .34f : .83f;
                v[i].vMax = copper ? .73f : 0.f;
            }
            if (!skin.empty()) {
                const auto b = skin[i];
                v[i].darkness = static_cast<float>(b.first);
                v[i].sector = static_cast<float>(b.second);
                v[i].uMin = b.blend;
                v[i].vMin = b.roughness;
                v[i].uMax = b.metalness;
                v[i].vMax = static_cast<float>(b.material);
            }
        }
        // Enclose all five source views in one turn-invariant bound.
        // Leave room for reaching limbs, lifted wings and a falling body,
        // and for the tallest plant of its kind lying over in a storm.
        radius = std::sqrt(farthest) * (rig ? 1.75f : sways() ? 1.6f : plant ? 1.2f : 1.0f);
        const auto count = mesh.positions.size();
        if (std::ranges::all_of(digits, [count](assets::FingerSpan s) {
                return s.count && s.first < count && s.count <= count - s.first;
            })) {
            auto moving = std::make_unique<MovingFingers>();
            moving->buffer = bgfx::createDynamicVertexBuffer(static_cast<u32>(count), layout);
            if (bgfx::isValid(moving->buffer)) {
                for (std::size_t i = 0; i < digits.size(); ++i) {
                    auto& hand = moving->hands[i];
                    hand.first = digits[i].first;
                    hand.vertices.assign(v + hand.first, v + hand.first + digits[i].count);
                }
                fingers = std::move(moving);
            }
        }
        if (fingers)
            bgfx::update(fingers->buffer, 0, memory);
        else
            vertices = bgfx::createVertexBuffer(memory, layout);
        indices = bgfx::createIndexBuffer(bgfx::copy(mesh.indices.data(), indexBytes), BGFX_BUFFER_INDEX32);
        bytes = vertexBytes + indexBytes + mesh.picture.pixels().size() * sizeof(core::Rgba8);
        if (fingers)
            for (const auto& hand : fingers->hands)
                bytes += hand.vertices.capacity() * sizeof(Vertex);
        if (mipmaps)
            bytes += mesh.picture.pixels().size() * sizeof(core::Rgba8) / 3;
    }

    bool valid() const {
        return (fingers ? bgfx::isValid(fingers->buffer) : bgfx::isValid(vertices)) && bgfx::isValid(indices);
    }

    float reach(float scale, float size) const { return radius * (rig ? restScale : scale) * size; }

    void bind(Vec3 at, float yaw, float scale, std::size_t placement = 0) const {
        Vec3 size(scale);
        Vec2 lean(0);
        if (plant) {
            // Trees share four crowns. Turn each, draw it out and incline it a
            // little, and no two that stand together look alike. The foot stays
            // in its place, and the depth maps take the same transform.
            yaw += 2.399963f * static_cast<float>(placement);
            size *= Vec3(std::lerp(.90f, 1.11f, own(placement, .75487767)),
                         std::lerp(.92f, 1.09f, own(placement, .81917251)),
                         std::lerp(.86f, 1.15f, own(placement, .56984029)));
            if (sways()) {
                lean = .09f * (Vec2(own(placement, .67104361), own(placement, .54970048)) - .5f);
            }
        }
        const float c = std::cos(yaw), s = std::sin(yaw);
        const glm::mat4 transform(Vec4(c * size.x, s * size.x, 0, 0), Vec4(-s * size.y, c * size.y, 0, 0),
                                  Vec4(lean * size.z, size.z, 0), Vec4(at, 1));
        bgfx::setTransform(glm::value_ptr(transform));
        bgfx::setVertexBuffer(0, vertices);
        bgfx::setIndexBuffer(indices);
    }
};

// Indices shared with fs_world. The fractional part of the material lane
// carries the phase of the pulse. Stone retains the ordinary opaque pass.
enum class Veil : u8 { Solid, Spirit, Flame, Liquid, Smoke };
Veil veilOf(const Volume& model) {
    if (!model.rig)
        return Veil::Solid;
    const auto& rig = *model.rig;
    if (rig.body == assets::Body::Undead && rig.variant >= 6)
        return Veil::Spirit;
    if (rig.body != assets::Body::Elemental)
        return Veil::Solid;
    constexpr std::array kinds{Veil::Spirit, Veil::Solid, Veil::Flame,
                               Veil::Liquid, Veil::Smoke, Veil::Liquid};
    return kinds.at((rig.variant % 18u) / 3u);
}

struct GroundPatch {
    Volume mesh;
    Vec2 low{0}, high{0};
    Vec3 centre{0};
    float radius = 0;
    u32 vertices = 0;
    // How many indices hold every blade that still stands beyond each
    // multiple of kStep. Those which stay the longest come first.
    static constexpr u32 kSteps = 16;
    static constexpr float kStep = kCoverReach / kSteps;
    std::array<u32, kSteps> standing{};

    void build(const assets::ModelPart& part, const bgfx::VertexLayout& layout,
               std::span<const float> reach = {}) {
        constexpr std::size_t kMost = 65536; // for 16 bit indices (test_ground_cover.cpp)
        if (part.indices.empty() || part.positions.size() > kMost)
            return;
        mesh.texture = Texture(part.picture, Texture::Filter::Linear);
        if (!mesh.texture.valid())
            return;
        vertices = static_cast<u32>(part.positions.size());
        const auto* memory = bgfx::alloc(vertices * static_cast<u32>(sizeof(CoverVertex)));
        auto* v = reinterpret_cast<CoverVertex*>(memory->data);
        const auto whole = [](float x) {
            return static_cast<i16>(std::lround(std::clamp(x, -1.f, 1.f) * 32767.f));
        };
        auto least = part.positions.front(), most = least;
        for (std::size_t i = 0; i < part.positions.size(); ++i) {
            const auto p = part.positions[i], n = part.normals[i];
            const auto uv = part.uvs[i];
            least = glm::min(least, p);
            most = glm::max(most, p);
            const float share = reach.empty() ? 0.f : std::clamp(reach[i] / kCoverReach, 0.f, 1.f);
            v[i] = {.x = p.x,
                    .y = p.y,
                    .z = p.z,
                    .uv = {whole(uv.x), whole(uv.y)},
                    .reach = {static_cast<u8>(std::lround(share * 255.f)), 0, 0, 0},
                    .normal = {whole(n.x), whole(n.y), whole(n.z), 0}};
        }
        low = Vec2(least);
        high = Vec2(most);
        centre = (least + most) * 0.5f;
        // Include the bent tips and the fall at the edge of the patch.
        radius = glm::length(most - centre) + 54;

        const auto count = static_cast<u32>(part.indices.size());
        const auto* list = bgfx::alloc(count * static_cast<u32>(sizeof(u16)));
        std::ranges::transform(part.indices, reinterpret_cast<u16*>(list->data),
                               [](u32 index) { return static_cast<u16>(index); });
        for (std::size_t i = 0; i < standing.size(); ++i) {
            const float away = kStep * static_cast<float>(i);
            const auto stands = [&](u32 index) { return reach.empty() || reach[index] > away; };
            const auto sunk = std::ranges::partition_point(part.indices, stands);
            standing[i] = static_cast<u32>(sunk - part.indices.begin());
        }
        mesh.bytes = vertices * sizeof(CoverVertex) + count * sizeof(u16) +
                     part.picture.pixels().size() * sizeof(core::Rgba8);
        mesh.vertices = bgfx::createVertexBuffer(memory, layout);
        mesh.indices = bgfx::createIndexBuffer(list);
    }
    void build(const assets::CoverPart& part, const bgfx::VertexLayout& layout) {
        build(part, layout, part.reach);
    }

    // The indices worth drawing for an eye over `at`.
    u32 seenFrom(Vec2 at) const {
        const float away = glm::length(glm::max(glm::max(low - at, at - high), Vec2(0)));
        return standing[std::min(static_cast<std::size_t>(away / kStep), standing.size() - 1)];
    }

    void bind(u32 count) const {
        const glm::mat4 world(1);
        bgfx::setTransform(glm::value_ptr(world));
        bgfx::setVertexBuffer(0, mesh.vertices);
        bgfx::setIndexBuffer(mesh.indices, 0, count);
    }
};

struct Decoration {
    std::optional<assets::Plant> plant;
    bool cask = false;
};

Decoration decorationKind(const assets::SpritePlacement& sprite) {
    std::string category = sprite.hint;
    std::ranges::transform(category, category.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (category == "tree" || category.ends_with(" tree")) {
        return {assets::Plant::Tree};
    }
    if (category == "flowers") {
        return {assets::Plant::Flowers};
    }
    if (category == "cactus") {
        return {assets::Plant::Cactus};
    }
    return {std::nullopt, category == "barrel" || category == "keg"};
}

} // namespace

std::optional<BillboardHit> rayBillboard(Vec3 left, Vec3 right, float width, float height, Vec3 eye,
                                         Vec3 direction) noexcept {
    // The billboard's plane: through `left`, upright, along `right`.
    const Vec3 normal(-right.y, right.x, 0.0f);
    const float facing = glm::dot(direction, normal);
    if (std::abs(facing) < 1e-6f || width <= 0.0f || height <= 0.0f) {
        return std::nullopt;
    }
    const float distance = glm::dot(left - eye, normal) / facing;
    if (distance <= 0.0f) {
        return std::nullopt;
    }
    const Vec3 at = eye + (direction * distance) - left;
    const float u = glm::dot(at, right) / width;
    const float v = 1.0f - (at.z / height);
    if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) {
        return std::nullopt;
    }
    return BillboardHit{.distance = distance, .uv = {u, v}};
}

Vec2 outlineStep(Vec2 size, float depth, float fieldOfView, float viewHeight, float pixels) noexcept {
    if (size.x <= 0.0f || size.y <= 0.0f || viewHeight <= 0.0f) {
        return Vec2(0.0f);
    }
    // A pixel's side in map units that far off.
    const float pixel = 2.0f * depth * std::tan(fieldOfView / 2.0f) / viewHeight;
    return Vec2(pixel * pixels) / size;
}

struct SpriteBillboards::State {
    SpriteLoader loadSprite;
    const assets::ResidentArt* art = nullptr;
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle fountain = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle outline = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle skin = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle outlineStep = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout outlineLayout;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle color = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle uvOffset = BGFX_INVALID_HANDLE;
    LightingUniforms lighting;
    LightingUniforms modelLighting;
    bgfx::IndexBufferHandle quad = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
    // A sprite's picture: on the GPU, and which of its pixels show (for picking).
    struct Picture {
        Texture texture;
        IVec2 size{0};                   // of its image
        Vec2 drawn{0.0f};                // in the original's pixels
        std::vector<std::uint8_t> shows; // row by row, 1 where the pixel shows
        bool fallingWater = false;
        bool fixture = false;
        bool replacement = false;
    };
    std::unordered_map<std::string, Picture> pictures; // by "<sprite>#<palette>"; invalid: cannot load
    std::size_t drawn = 0;
    std::size_t drawnVolumes = 0;
    std::size_t drawnActors = 0;

    // A pose has one row for all the views of an actor in this frame. Only
    // desktop GL uses bgfx's transform cache instead (see skin.sh).
    static constexpr u16 kBoneWidth = 3 * assets::JointCount;
    using BoneRow = std::array<Vec4, kBoneWidth>;
    static_assert(sizeof(BoneRow) == kBoneWidth * 4 * sizeof(float));
    const bool uniformBones = bgfx::getRendererType() == bgfx::RendererType::OpenGL;
    bgfx::TextureHandle bones = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle boneSampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle boneRow = BGFX_INVALID_HANDLE;
    u16 boneCapacity = 0;
    bool bonesPrepared = false;
    std::vector<BoneRow> palettes;
    std::unordered_map<const assets::SpritePlacement*, u32> transforms;

    // What stands round the fires of the frame, each with the sides of the
    // fire's cube that may see it. `across` runs along a picture's width.
    struct FireCaster {
        std::size_t fire = 0;
        const assets::SpritePlacement* sprite = nullptr;
        const Volume* model = nullptr; // none: a picture
        u16 texture = 0xFFFF;
        u8 sides = 0;
        bool mirrored = false;
        Vec3 base{0};
        Vec3 across{0};
        float height = 0;
        float scale = 1;
    };
    std::vector<FireCaster> fireCasters;

    // A number that changes when the limbs of `sprite` may have moved: the
    // clocks bind() takes the pose from. Never 0.
    u64 poseOf(const assets::SpritePlacement& sprite, double seconds) const {
        u64 sum = static_cast<u64>(sprite.pose);
        const auto follow = [&sum](double value) { sum = stirred(sum, std::bit_cast<u64>(value)); };
        follow(sprite.seconds.value_or(seconds));
        follow(sprite.walkSeconds.value_or(0));
        follow(sprite.speechSeconds);
        follow(sprite.speaking);
        if (air.active && sprite.skyExposure >= 0)
            follow(air.seconds);
        if (sprite.kind == assets::SpritePlacement::Kind::Monster && sprite.monster == focus.monster) {
            follow(focus.seconds);
            follow(focus.gestureSeconds);
            follow(focus.stance);
        }
        return sum | 1u;
    }

    // All the passes use the same placement list. Reserve an upper bound
    // before the first one so the texture handle stays valid across passes.
    // Only actors that actually draw need a row computed and uploaded.
    void prepareBones(std::span<const assets::SpritePlacement> sprites) {
        if (!models3D || !bgfx::isValid(skin) || uniformBones || bonesPrepared) {
            return;
        }
        bonesPrepared = true;
        constexpr auto kFormat = bgfx::TextureFormat::RGBA32F;
        constexpr u16 kNeeds = BGFX_CAPS_FORMAT_TEXTURE_2D | BGFX_CAPS_FORMAT_TEXTURE_VERTEX;
        const auto& caps = *bgfx::getCaps();
        if ((caps.formats[kFormat] & kNeeds) != kNeeds || caps.limits.maxTextureSamplers <= kBoneStage ||
            caps.limits.maxTextureSize < kBoneWidth) {
            return; // volume() keeps these actors as billboards.
        }
        const auto count = std::ranges::count_if(sprites, [](const auto& sprite) {
            return sprite.kind == assets::SpritePlacement::Kind::Monster && sprite.poses[0].has_value();
        });
        const auto limit = std::min<u32>(caps.limits.maxTextureSize, std::numeric_limits<u16>::max());
        if (count <= boneCapacity || boneCapacity == limit) {
            return;
        }
        const auto rows =
            static_cast<u16>(std::min<std::size_t>(limit, std::max<std::size_t>(count, 2u * boneCapacity)));
        const auto texture = bgfx::createTexture2D(kBoneWidth, rows, false, 1, kFormat,
                                                   BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
        if (bgfx::isValid(texture)) {
            if (bgfx::isValid(bones)) {
                bgfx::destroy(bones);
            }
            bones = texture;
            boneCapacity = rows;
            palettes.reserve(rows);
        }
    }

    // MapView submits the main view last. bgfx processes texture updates
    // before executing any view, including the shadows already submitted.
    void uploadBones() const {
        if (!palettes.empty()) {
            bgfx::updateTexture2D(
                bones, 0, 0, 0, 0, kBoneWidth, static_cast<u16>(palettes.size()),
                bgfx::copy(palettes.data(), static_cast<u32>(palettes.size() * sizeof(BoneRow))));
        }
    }

    void bind(const Volume& model, const assets::SpritePlacement& sprite, Vec3 at, float scale,
              const data::SpriteFrameTable& frames, double seconds) {
        if (!model.rig) {
            model.bind(at, sprite.yaw, scale * sprite.size, sprite.decoration);
            return;
        }
        static_assert(assets::JointCount == 20); // GL's BGFX_CONFIG_MAX_BONES in skin.sh
        auto [it, added] = transforms.try_emplace(&sprite);
        if (added) {
            const auto motion = frames.group(sprite.firstFrame);
            float duration =
                motion.empty()
                    ? 0.0f
                    : static_cast<float>(motion.front().totalTime / assets::kFrameTimeUnitsPerSecond);
            const float factor = model.restScale * sprite.size;
            double time = sprite.seconds.value_or(seconds);
            if (sprite.pose == data::MonsterPose::Walking && model.rig->strideLength() > 0) {
                if (sprite.walkSpeed > 0) {
                    const float strideScale = sprite.walkSeconds ? model.restScale : factor;
                    duration = strideScale * model.rig->strideLength() / sprite.walkSpeed;
                }
                time = sprite.walkSeconds.value_or(time);
            }
            auto palette = assets::animate(*model.rig, sprite.pose, time, duration);
            if (sprite.speaking > 0.0f)
                assets::talk(palette, *model.rig, sprite.speechSeconds, sprite.speaking);
            else if (air.active && sprite.skyExposure >= 0) {
                auto local = air;
                local.exposure = sprite.skyExposure;
                assets::braceForWeather(palette, *model.rig, sprite.pose, air.seconds, sprite.yaw, local);
            }
            const bool speaker =
                sprite.kind == assets::SpritePlacement::Kind::Monster && sprite.monster == focus.monster;
            // Lower the hands into the moving stance of the next reply.
            if (speaker && focus.stance > 0 && (focus.gestureSeconds < 0 || focus.lowerAfter >= 0))
                assets::settle(palette, *model.rig, sprite.pose, time, focus.stance);
            if (speaker && focus.gestureSeconds >= 0) {
                if (focus.hands == ActorFocus::Hands::Palms) {
                    assets::offerPalms(palette, *model.rig, focus.gestureSeconds, focus.lowerAfter);
                } else if (model.fingers) {
                    assets::offerFists(palette, *model.rig, focus.gestureSeconds,
                                       focus.hands == ActorFocus::Hands::RevealLeft, focus.offeredFor);
                    model.fingers->pose(*model.rig, focus);
                }
            }
            const float c = std::cos(sprite.yaw) * factor, s = std::sin(sprite.yaw) * factor;
            const glm::mat4 world(Vec4(c, s, 0, 0), Vec4(-s, c, 0, 0), Vec4(0, 0, factor, 0), Vec4(at, 1));
            if (speaker && factor > 0 &&
                (focus.to.mode != assets::Attention::None || focus.track->active())) {
                const auto target = Vec3(glm::inverse(world) * Vec4(focus.to.point, 1));
                focus.track->apply(palette, *model.rig, sprite.yaw, target, focus.to.mode, focus.seconds,
                                   focus.revision);
            }
            for (auto& matrix : palette) {
                matrix = world * matrix;
            }
            if (speaker && focus.drops && focus.gestureSeconds >= 0) {
                const auto beads =
                    focus.drops->sample(palette, *model.rig, focus.gestureSeconds, focus.lowerAfter);
                for (std::size_t i = 0; i < beads.size(); ++i) {
                    const auto& bead = beads[i];
                    drops[i] = {.kind = PrecipitationKind::Bead,
                                .position = bead.position,
                                .velocity = {0, 0, -bead.speed},
                                .radius = bead.radius,
                                .alpha = .91f};
                }
            }
            if (speaker && focus.feather && model.fingers && focus.gestureSeconds >= 0) {
                const auto tuft =
                    focus.feather->sample(palette, *model.rig, focus.gestureSeconds, focus.draught);
                drops[0] = {.kind = PrecipitationKind::Feather,
                            .position = tuft.position,
                            .radius = tuft.radius,
                            .alpha = tuft.alpha,
                            .angle = tuft.angle};
            }
            if (uniformBones) {
                it->second = bgfx::setTransform(palette.data(), assets::JointCount);
            } else {
                it->second = static_cast<u32>(palettes.size());
                auto& row = palettes.emplace_back();
                for (std::size_t i = 0; i < palette.size(); ++i) {
                    // GLM stores columns. The shader dots the first three
                    // rows with either a point or a direction.
                    const auto transposed = glm::transpose(palette[i]);
                    row[3 * i] = transposed[0];
                    row[3 * i + 1] = transposed[1];
                    row[3 * i + 2] = transposed[2];
                }
            }
        } else if (uniformBones) {
            bgfx::setTransform(it->second, assets::JointCount);
        }
        if (!uniformBones) {
            const Vec4 uv((static_cast<float>(it->second) + 0.5f) / boneCapacity, 1.0f / kBoneWidth, 0, 0);
            bgfx::setTexture(kBoneStage, boneSampler, bones);
            bgfx::setUniform(boneRow, &uv);
        }
        if (model.fingers)
            bgfx::setVertexBuffer(0, model.fingers->buffer);
        else
            bgfx::setVertexBuffer(0, model.vertices);
        bgfx::setIndexBuffer(model.indices);
    }
    // The billboards of the last draw, for picking.
    struct Drawn {
        std::size_t sprite = 0;
        Vec3 left{0.0f};
        Vec3 right{0.0f};
        float width = 0.0f;
        float height = 0.0f;
        bool mirrored = false;
        bool mark = false; // not pointed at
        const Picture* picture = nullptr;
    };
    std::vector<Drawn> last;
    Vec3 eye{0};
    Vec3 lodEye{0};
    bool models3D = false;
    assets::Atmosphere air;
    ActorFocus focus;
    std::array<PrecipitationParticle, 3> drops{}; // two on the hand and one on the counter
    std::unique_ptr<PrecipitationPass> water;
    bool triedWater = false;
    assets::AttentionTrack localAttention;
    bool culling = true;
    u64 frameNumber = 0;
    std::size_t volumeBytes = 0;
    std::unordered_map<u64, Volume> volumes;
    // A fitted head close up carries a sheet of its own, over five megabytes
    // with its mip levels. In a crowd the nearest few have one, and the rest
    // the same head on a smaller sheet. The speaker always counts as near.
    static constexpr std::size_t kFullHeads = 8, kMostHeads = 10;
    std::size_t fullHeads = 0;
    bool headsShort = false; // someone near had to do without in this frame
    float headReach = std::numeric_limits<float>::max(), headSlack = 1;
    std::unordered_map<u64, float> wantedHeads; // in this frame, by model and distance
    std::span<const Vec4> splashes;
    std::map<std::pair<float, float>, Volume> sculptures;
    assets::GroundCover ground;
    std::optional<IVec2> groundAt;
    using Ring = std::map<std::pair<int, int>, GroundPatch>;
    Ring patches; // full tufts round the eye
    Ring lawn;    // the close sward at its feet
    Ring turf;    // low blades between the tufts
    Ring distant; // clumps beyond them, by blocks of cells
    bgfx::VertexLayout coverLayout;
    std::array<std::size_t, 4> coverDrawn{}; // triangles of each ring in the last view
    float aspect = 1;
    float focalLength = 1;
    std::unordered_map<std::size_t, float> restHeights;

    // The rings of the Modern look. The shader fades them by distance, inside
    // the squares `around` the eye kept here, so a part may come a few frames
    // late: `budget` of them a frame. Only where there is nothing yet are all
    // of them built at once.
    template <typename Build>
    void updateRing(Ring& ring, IVec2 centre, int around, int budget, Build build) {
        std::erase_if(ring, [&](const auto& item) {
            return std::abs(item.first.first - centre.x) > around ||
                   std::abs(item.first.second - centre.y) > around;
        });
        if (ring.empty())
            budget = std::numeric_limits<int>::max();
        for (int y = centre.y - around; y <= centre.y + around; ++y) {
            for (int x = centre.x - around; x <= centre.x + around && budget > 0; ++x) {
                auto [it, added] = ring.try_emplace(std::pair{x, y});
                if (added) {
                    it->second.build(build(IVec2(x, y)), coverLayout);
                    --budget;
                }
            }
        }
    }

    void updateRings(bool modern) {
        if (!modern || !models3D || ground.empty()) {
            lawn.clear();
            turf.clear();
            distant.clear();
            return;
        }
        const auto here = assets::GroundCover::cell(eye), block = assets::GroundCover::block(eye);
        updateRing(lawn, here, 1, 1, [&](IVec2 at) { return ground.lawn(at); });
        updateRing(turf, here, 2, 2, [&](IVec2 at) { return ground.turf(at); });
        updateRing(distant, block, 2, 2, [&](IVec2 at) { return ground.distant(at); });
    }

    void updateGround(IVec2 cell) {
        if (!models3D || ground.empty()) {
            groundAt.reset();
            patches.clear();
            return;
        }
        if (groundAt == cell)
            return;
        groundAt = cell;
        // Retain the overlap when stepping across a boundary. A cell
        // outside this square is beyond the fade in vs_world.sc.
        constexpr int kReach = 3;
        std::erase_if(patches, [&](const auto& item) {
            return std::abs(item.first.first - cell.x) > kReach ||
                   std::abs(item.first.second - cell.y) > kReach;
        });
        for (int y = cell.y - kReach; y <= cell.y + kReach; ++y) {
            for (int x = cell.x - kReach; x <= cell.x + kReach; ++x) {
                auto [it, added] = patches.try_emplace(std::pair{x, y});
                if (added)
                    it->second.build(ground.patch({x, y}), coverLayout);
            }
        }
    }

    // Share the full heads out among the nearest residents of the last frame.
    void rankHeads() {
        headReach = std::numeric_limits<float>::max();
        if (wantedHeads.size() > kFullHeads) {
            std::vector<float> order;
            order.reserve(wantedHeads.size());
            for (const auto& entry : wantedHeads)
                order.push_back(entry.second);
            std::ranges::sort(order);
            headReach = order[kFullHeads - 1];
        }
        // One already built stays a little longer, so that two neighbours do
        // not trade places with every step, unless someone nearer needs it.
        headSlack = headsShort ? 1.f : 1.15f;
        headsShort = false;
        wantedHeads.clear();
    }

    // Whether this resident may have a full head now. All the passes of a
    // frame get the same answer.
    bool grantHead(u64 key, float distance) {
        auto [wanted, added] = wantedHeads.try_emplace(key, distance);
        if (!added)
            wanted->second = std::min(wanted->second, distance);
        if (volumes.contains(key))
            return distance <= headSlack * headReach;
        if (distance > headReach)
            return false;
        headsShort = headsShort || fullHeads >= kMostHeads;
        return fullHeads < kMostHeads;
    }

    const Volume* volume(const assets::SpritePlacement& sprite, const data::SpriteFrameTable& frames,
                         double seconds, const Picture& picture) {
        using Kind = assets::SpritePlacement::Kind;
        if (!models3D || sprite.modelled || sprite.kind == Kind::Mark || sprite.size <= 0) {
            return nullptr;
        }
        const Vec3 separation = sprite.position - lodEye;
        constexpr float kNear = 6400.0f;
        if (glm::dot(separation, separation) > kNear * kNear) {
            return nullptr;
        }
        const bool actor = sprite.kind == Kind::Monster && sprite.poses[0].has_value();
        if (actor && (!bgfx::isValid(skin) || picture.replacement ||
                      (!uniformBones && palettes.size() >= boneCapacity && !transforms.contains(&sprite)))) {
            return nullptr;
        }
        const auto first = actor ? *sprite.poses[0] : sprite.firstFrame;
        const auto group = frames.group(first);
        if (group.empty()) {
            return nullptr;
        }
        const auto units =
            static_cast<i64>(std::floor(sprite.seconds.value_or(seconds) * assets::kFrameTimeUnitsPerSecond));
        const auto pose = actor ? 0 : data::frameAt(group, units);
        const auto& frame = group[pose];
        if (picture.fallingWater) {
            // Pictures are shared across the map. Only a placement over
            // its own pool gets the carving, in all views and light passes.
            if (sprite.kind != Kind::Decoration || picture.replacement || frame.scale <= 0)
                return nullptr;
            const auto pool = std::ranges::find_if(splashes, [&](Vec4 p) {
                return p.x == sprite.position.x && p.y == sprite.position.y &&
                       std::abs(p.w - sprite.position.z) < 1.f && p.z > 0;
            });
            if (pool == splashes.end())
                return nullptr;
            const float scale = static_cast<float>(frame.scale) / 65536.f * sprite.size;
            const float radius = pool->z / scale;
            auto [slot, fresh] = sculptures.try_emplace(std::pair{picture.drawn.y, radius});
            auto& model = slot->second;
            if (fresh) {
                const auto parts = assets::fountainVolume(picture.drawn.y, radius);
                model.streams = std::make_unique<Volume>();
                model.upload(parts.sculpture, layout, true);
                model.streams->upload(parts.streams, layout, true);
            }
            return model.valid() && model.streams->valid() ? &model : nullptr;
        }
        const bool effect = frame.luminous() || sprite.lightRadius > 0 ||
                            (sprite.kind == Kind::Decoration && frame.singleImage() && group.size() > 1);
        if ((!actor && effect && !picture.fixture) || frame.scale <= 0 ||
            (sprite.kind == Kind::Object && frame.centred())) {
            return nullptr;
        }
        // The description is common to the placements of a decoration
        // group. Resolve it once, outside the per-pass draw loops.
        Decoration decoration;
        if (sprite.kind == Kind::Decoration) {
            auto [entry, added] = decorations.try_emplace(sprite.firstFrame);
            if (added)
                entry->second = decorationKind(sprite);
            decoration = entry->second;
        }
        const auto plant = decoration.plant;
        constexpr u32 kVariants = 4;
        const auto body = actor && art ? art->body(first) : assets::Body::Upright;
        const bool resident = body == assets::Body::Skirt || body == assets::Body::Human;
        const u32 variant = resident       ? sprite.face % assets::kFaceCount
                            : actor && art ? art->variant(first) % assets::kFaceCount
                            : plant        ? static_cast<u32>(sprite.decoration % kVariants)
                                           : 0;
        constexpr float kFullCrown = 2580.0f;
        const bool farTree =
            plant == assets::Plant::Tree && glm::dot(separation, separation) > kFullCrown * kFullCrown;
        auto detail = farTree ? assets::ActorDetail::Far : assets::ActorDetail::Close;
        if (actor) {
            auto [height, added] = restHeights.try_emplace(first);
            if (added) {
                const auto& rest = this->picture(frame.view(0).sprite, frame.paletteId);
                height->second = rest.drawn.y * static_cast<float>(frame.scale) / 65536.0f;
            }
            const float distance = std::max(1.0f, glm::length(separation));
            detail = assets::actorDetail(height->second * sprite.size * focalLength / distance);
        }
        // Another resident with this identity may be present in the same
        // frame. Never update their hands when the speaker opens a fist.
        const bool fingers = resident && sprite.monster == focus.monster && focus.gestureSeconds >= 0 &&
                             focus.hands != ActorFocus::Hands::Palms;
        if (fingers)
            detail = assets::ActorDetail::Close;
        // A courtier can share a face and standing group with an ordinary resident.
        const bool courtier = resident && sprite.courtier;
        static_assert(assets::kFaceCount <= (1u << 20));
        const auto identity = (static_cast<u64>(first + pose) << 25) | (static_cast<u64>(courtier) << 24) |
                              (static_cast<u64>(fingers) << 23) | (static_cast<u64>(variant) << 3) |
                              (actor ? 1 : 0);
        static_assert(static_cast<int>(assets::ActorDetail::Close) == 0);
        const bool fitted = resident && art && art->head.fitted();
        if (fitted && detail == assets::ActorDetail::Close && !fingers && sprite.monster != focus.monster &&
            !grantHead(identity, glm::length(separation)))
            detail = assets::ActorDetail::Middle;
        const auto key = identity | (static_cast<u64>(detail) << 1);
        auto [it, fresh] = volumes.try_emplace(key);
        auto& model = it->second;
        if (fresh) {
            assets::SpriteViews views;
            const int count = frame.singleImage() ? 1 : 5;
            for (int i = 0; i < count; ++i) {
                const auto direction = frame.view(i);
                auto view = loadSprite(direction.sprite, frame.paletteId);
                // A painted replacement or a water effect stays as authored.
                if (view.size.x > 0 || view.fallingWater) {
                    return nullptr;
                }
                if (direction.mirrored) {
                    auto& image = view.image;
                    for (u32 y = 0; y < image.height(); ++y) {
                        for (u32 x = 0; x < image.width() / 2; ++x) {
                            std::swap(image.at(x, y), image.at(image.width() - 1 - x, y));
                        }
                    }
                }
                views[i] = std::move(view.image);
            }
            model.plant = plant;
            if (actor) {
                auto outfit = art ? art->costume(first) : assets::Costume{};
                if (courtier)
                    outfit = {assets::Outfit::Noble, variant % 3};
                auto bound = assets::bindActor(views, body, variant, art, outfit, detail);
                model.fullHead = fitted && detail == assets::ActorDetail::Close;
                fullHeads += model.fullHead ? 1 : 0;
                if (!bound.skin.empty()) {
                    assets::reduceActor(bound, detail);
                    model.rig = bound.rig;
                    model.restScale = static_cast<float>(frame.scale) / 65536.0f;
                    if (fingers)
                        model.upload(bound.surface, layout, true, bound.skin, bound.fingers);
                    else
                        model.upload(bound.surface, layout, true, bound.skin);
                }
            } else if (plant) {
                model.upload(assets::plantVolume(views.front(), *plant, variant, farTree), layout, true);
            } else if (decoration.cask) {
                model.upload(assets::caskVolume(views.front()), layout, true);
            } else {
                model.upload(assets::spriteVolume(views), layout);
            }
            volumeBytes += model.bytes;
        }
        model.lastFrame = frameNumber;
        return model.valid() ? &model : nullptr;
    }

    std::unordered_map<std::size_t, Decoration> decorations;

    const Picture& picture(const std::string& sprite, int paletteId) {
        auto [it, fresh] = pictures.try_emplace(std::format("{}#{}", sprite, paletteId));
        if (fresh) {
            const auto loaded = loadSprite(sprite, paletteId);
            const core::Image& image = loaded.image;
            if (!image.empty()) {
                // A larger picture of the art pack gets its mip levels: drawn
                // at the original's size it would shimmer from afar.
                it->second.texture =
                    loaded.size.x > 0
                        ? Texture(std::span(&image, 1), Texture::Filter::Linear, Texture::Wrap::Clamp)
                        : Texture(image, Texture::Filter::Linear);
                it->second.size = IVec2(static_cast<int>(image.width()), static_cast<int>(image.height()));
                it->second.drawn = Vec2(loaded.size.x > 0 ? loaded.size : it->second.size);
                it->second.fallingWater = loaded.fallingWater;
                it->second.fixture = loaded.fixture;
                it->second.replacement = loaded.size.x > 0;
                // One byte a pixel, filled at once (a vector<bool> pushed bit by bit
                // took a third of a second for a tree in a debug build).
                const auto& pixels = image.pixels();
                it->second.shows.resize(pixels.size());
                std::ranges::transform(pixels, it->second.shows.begin(),
                                       [](const core::Rgba8& pixel) { return pixel.a != 0 ? 1 : 0; });
            }
        }
        return it->second;
    }
};

SpriteBillboards::SpriteBillboards(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<SpriteBillboards>> SpriteBillboards::create(SpriteLoader loadSprite,
                                                                         const assets::ResidentArt* art) {
    auto program = loadProgram(shaders::kShader_vs_world, shaders::kShader_fs_world);
    if (!program) {
        return program.error();
    }
    auto outline = loadProgram(shaders::kShader_vs_outline, shaders::kShader_fs_outline);
    if (!outline) {
        bgfx::destroy(program.value());
        return outline.error();
    }
    auto fountain = loadProgram(shaders::kShader_vs_world, shaders::kShader_fs_world_fountain);
    if (!fountain) {
        bgfx::destroy(outline.value());
        bgfx::destroy(program.value());
        return fountain.error();
    }
    auto state = std::make_unique<State>();
    state->fountain = fountain.value();
    state->loadSprite = std::move(loadSprite);
    state->art = art;
    auto skin = loadProgram(shaders::kShader_vs_skin, shaders::kShader_fs_world);
    if (skin) {
        state->skin = skin.value();
        state->boneSampler = bgfx::createUniform("s_bones", bgfx::UniformType::Sampler);
        state->boneRow = bgfx::createUniform("u_boneRow", bgfx::UniformType::Vec4);
    } else {
        core::logger("render")->warn("Using actor billboards: {} ({})", skin.error().message,
                                     skin.error().context);
    }
    state->program = program.value();
    state->outline = outline.value();
    state->outlineStep = bgfx::createUniform("u_step", bgfx::UniformType::Vec4);
    state->outlineLayout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .end();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->color = bgfx::createUniform("u_color", bgfx::UniformType::Vec4);
    state->uvOffset = bgfx::createUniform("u_uvOffset", bgfx::UniformType::Vec4);
    static constexpr std::array<u16, 6> kQuad{0, 1, 2, 0, 2, 3};
    state->quad = bgfx::createIndexBuffer(bgfx::makeRef(kQuad.data(), sizeof(kQuad)));
    state->layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord1, 1, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord2, 4, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
        .end();
    state->coverLayout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Int16, true)
        .add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Uint8, true)
        .add(bgfx::Attrib::TexCoord2, 4, bgfx::AttribType::Int16, true)
        .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Uint8, true)
        .end();
    return std::unique_ptr<SpriteBillboards>(new SpriteBillboards(std::move(state)));
}

SpriteBillboards::~SpriteBillboards() {
    m_state->pictures.clear();
    bgfx::destroy(m_state->quad);
    bgfx::destroy(m_state->uvOffset);
    bgfx::destroy(m_state->color);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->outlineStep);
    bgfx::destroy(m_state->outline);
    if (bgfx::isValid(m_state->bones)) {
        bgfx::destroy(m_state->bones);
    }
    if (bgfx::isValid(m_state->skin)) {
        bgfx::destroy(m_state->boneSampler);
        bgfx::destroy(m_state->boneRow);
        bgfx::destroy(m_state->skin);
    }
    bgfx::destroy(m_state->program);
    bgfx::destroy(m_state->fountain);
}

void SpriteBillboards::addGround(const assets::MeshBatch& batch, const core::Image& tile,
                                 const assets::MeadowCells* meadow) {
    m_state->ground.add(batch, tile, meadow);
}

void SpriteBillboards::beginFrame(const Camera& camera, IVec2 viewport, bool models3D, bool culling,
                                  const assets::Atmosphere& air, const ActorFocus& focus,
                                  std::span<const Vec4> splashes, std::optional<Vec3> lodEye) {
    auto& state = *m_state;
    state.air = air;
    // A replacement view starts with the same speaker's existing history.
    const bool changed = state.frameNumber != 0 && state.focus.monster != focus.monster;
    state.focus = focus;
    state.drops = {};
    state.drops.back() = focus.counterDrop;
    if (!state.focus.track)
        state.focus.track = &state.localAttention;
    if (!models3D || changed)
        *state.focus.track = {};
    state.focus.track->expire(focus.to.mode, focus.seconds);
    state.eye = camera.position;
    state.lodEye = lodEye.value_or(camera.position);
    state.models3D = models3D;
    state.splashes = splashes;
    state.culling = culling;
    ++state.frameNumber;
    state.transforms.clear();
    state.palettes.clear();
    state.bonesPrepared = false;
    const auto height = static_cast<float>(std::max(1, viewport.y));
    state.aspect = static_cast<float>(viewport.x) / height;
    state.focalLength = 0.5f * height / std::tan(0.5f * camera.fieldOfView);
    state.updateGround(assets::GroundCover::cell(camera.position));
    // Keep recent poses warm. Reclaim older ones between frames, never
    // between the shadow, reflection and visible passes.
    state.rankHeads();
    constexpr std::size_t kBudget = 96 * 1024 * 1024;
    const bool any = !models3D || state.volumeBytes > kBudget;
    if (any || state.fullHeads > State::kFullHeads) {
        std::erase_if(state.volumes, [&](const auto& entry) {
            const auto& model = entry.second;
            if (models3D && model.lastFrame + 2 >= state.frameNumber) {
                return false;
            }
            if (!any && !model.fullHead) {
                return false;
            }
            state.volumeBytes -= model.bytes;
            state.fullHeads -= model.fullHead ? 1 : 0;
            return true;
        });
    }
}

void SpriteBillboards::fountainSplashes(IndoorLighting& lighting,
                                        std::span<const assets::SpritePlacement> sprites,
                                        const data::SpriteFrameTable& frames, double seconds) {
    static_assert(4 * kMaxSplashes <= kMaxDrops);
    if (!m_state->models3D || !lighting.modern || lighting.stillWater)
        return;
    for (std::size_t i = 0; i < lighting.splashes.size(); ++i) {
        auto& pool = lighting.splashes[i];
        if (pool.z <= 0)
            continue;
        for (const auto& sprite : sprites) {
            if (sprite.kind != assets::SpritePlacement::Kind::Decoration || sprite.position.x != pool.x ||
                sprite.position.y != pool.y || std::abs(sprite.position.z - pool.w) >= 1.f)
                continue;
            const int view = assets::spriteView(sprite.position, sprite.yaw, m_state->eye);
            const auto image =
                assets::spriteImage(frames, sprite.firstFrame, sprite.seconds.value_or(seconds), view);
            if (image.sprite.empty())
                continue;
            const auto& picture = m_state->picture(image.sprite, image.paletteId);
            // No independent approximation of the LOD, replacement or upload checks.
            if (!picture.fallingWater || !picture.texture.valid() ||
                !m_state->volume(sprite, frames, seconds, picture))
                continue;
            const auto hits = assets::fountainImpacts(Vec2(pool), sprite.yaw, pool.z);
            std::ranges::copy(hits, lighting.drops.begin() + 4 * i);
            pool.z = -pool.z;
            break;
        }
    }
}

void SpriteBillboards::draw(const Camera& camera, std::span<const assets::SpritePlacement> sprites,
                            const data::SpriteFrameTable& frames, double seconds,
                            const std::vector<bool>& sectors, const IndoorLighting& lighting,
                            bool reflection) {
    m_state->drawn = 0;
    m_state->drawnVolumes = 0;
    m_state->drawnActors = 0;
    m_state->last.clear();
    m_state->prepareBones(sprites);
    // Upright, turned to the camera around the world z axis.
    Vec3 right = camera.right();
    right.z = 0.0f;
    if (glm::length(right) < 1e-4f) {
        if (!reflection) {
            m_state->uploadBones();
        }
        return;
    }
    right = glm::normalize(right);
    const Vec3 up(0.0f, 0.0f, 1.0f);

    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z |
                           BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_MSAA;
    const auto submitMesh = [&](const Volume& model, std::array<float, 4> params, u64 state,
                                std::array<float, 4> tone = kWhite) {
        bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{model.texture.handle()});
        m_state->modelLighting.set(lighting);
        bgfx::setUniform(m_state->color, tone.data());
        bgfx::setUniform(m_state->uvOffset, params.data());
        bgfx::setState(state);
        render::submit(reflection ? kReflectionView : kWorldView,
                       model.rig ? m_state->skin : m_state->program);
    };
    const Frustum viewVolume(camera, m_state->aspect);
    const auto drawRing = [&](const State::Ring& ring, float kind, float reach) {
        std::size_t indices = 0;
        for (const auto& [cell, ground] : ring) {
            if (!ground.mesh.valid())
                continue;
            const float radius = ground.radius;
            // Outside the shader's last visible ring, even on a turn.
            if (glm::length(Vec2(ground.centre - m_state->eye)) > reach + radius)
                continue;
            const auto count = ground.seenFrom(Vec2(m_state->eye));
            if (count == 0 || !viewVolume.intersects(ground.centre, radius))
                continue;
            ground.bind(count);
            submitMesh(ground.mesh, {m_state->eye.x, m_state->eye.y, 0, kind}, kState);
            indices += count;
        }
        return indices / 3;
    };
    // The distances at which coverDrop has sunk each ring (wind.sh), and the
    // longest reach of the roots of the sward (ground_cover.cpp).
    const auto tufts = drawRing(m_state->patches, -2.0f, 1490.0f);
    if (!reflection) {
        m_state->updateRings(lighting.modern);
        m_state->coverDrawn = {tufts, drawRing(m_state->lawn, -2.25f, 500.0f),
                               drawRing(m_state->turf, -2.25f, 1000.0f),
                               drawRing(m_state->distant, -2.5f, 3900.0f)};
    }
    struct Transparent {
        float depth;
        const Volume* model;
        const assets::SpritePlacement* sprite;
        Vec3 base;
        float scale;
        std::array<float, 4> params;
    };
    std::vector<Transparent> translucent;
    for (std::size_t index = 0; index < sprites.size(); ++index) {
        const auto& sprite = sprites[index];
        if (!sectors.empty() && sprite.sector != 0 &&
            (sprite.sector >= sectors.size() || !sectors[sprite.sector])) {
            continue;
        }
        const int view = assets::spriteView(sprite.position, sprite.yaw, camera.position);
        const auto image =
            assets::spriteImage(frames, sprite.firstFrame, sprite.seconds.value_or(seconds), view);
        if (image.sprite.empty()) {
            continue;
        }
        const auto& picture = m_state->picture(image.sprite, image.paletteId);
        const Texture& texture = picture.texture;
        if (!texture.valid() || bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        const float width = picture.drawn.x * image.scale * sprite.size;
        const float height = picture.drawn.y * image.scale * sprite.size;
        // An object whose frame says so has its middle at its point (a
        // missile in flight: read from the exe, FUN_00433e40).
        const bool mark = sprite.kind == assets::SpritePlacement::Kind::Mark;
        const bool centred = mark || (image.centred && sprite.kind == assets::SpritePlacement::Kind::Object);
        Vec3 base = centred ? sprite.position - (up * (height * 0.5f)) : sprite.position;
        if (mark) {
            // Before the monster it is on, whose plane it would share.
            constexpr float kBefore = 8.0f;
            const Vec3 toEye = camera.position - sprite.position;
            const float far = glm::length(toEye);
            base += far > kBefore ? toEye * (kBefore / far) : Vec3(0.0f);
        }
        const Vec3 left = base - (right * (width * 0.5f));
        const Vec3 rightEdge = base + (right * (width * 0.5f));
        m_state->last.push_back({.sprite = index,
                                 .left = left,
                                 .right = right,
                                 .width = width,
                                 .height = height,
                                 .mirrored = image.mirrored,
                                 .mark = mark,
                                 .picture = &picture});
        if (sprite.modelled) {
            continue;
        }
        if (const auto* model = m_state->volume(sprite, frames, seconds, picture)) {
            if (m_state->culling && !viewVolume.intersects(base, model->reach(image.scale, sprite.size)))
                continue;
            // Match the listed lights in frameData. Zero accepts any sector.
            const float sector = sprite.sector == 0 ? 0.0f : static_cast<float>(sprite.sector) + 1.0f;
            const auto veil = lighting.modern ? veilOf(*model) : Veil::Solid;
            if (veil == Veil::Solid) {
                m_state->bind(*model, sprite, base, image.scale, frames, seconds);
                // Skinned draws reserve positive u_uvOffset.z for veils.
                // Its negative sign marks only the host of a room visit.
                const bool host = model->rig && lighting.modern && lighting.room.active &&
                                  !lighting.daylight.on && lighting.uniformDarkness < 0 &&
                                  sprite.kind == assets::SpritePlacement::Kind::Monster &&
                                  sprite.monster == m_state->focus.monster;
                const bool bends = lighting.modern && model->sways();
                const float kind = model->rig || model->streams ? -0.75f : bends ? -1.25f : -1.0f;
                submitMesh(*model, {sprite.darkness, sector, host ? -1.0f : 0.0f, kind}, kState,
                           model->plant ? seasoned(sprite.decoration) : kWhite);
                if (model->streams) {
                    // Use the existing animated water program on the arcs
                    // only. The sculpture alone goes into the depth maps.
                    const auto& arcs = *model->streams;
                    arcs.bind(base, sprite.yaw, image.scale * sprite.size);
                    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{arcs.texture.handle()});
                    m_state->modelLighting.set(lighting, false, false, true);
                    const Vec4 daylight(assets::daylit(lighting.daylight, Vec3(0)), 1);
                    const Vec4 params(sprite.darkness, sector, 0, -1);
                    bgfx::setUniform(m_state->color, &daylight.x);
                    bgfx::setUniform(m_state->uvOffset, &params.x);
                    bgfx::setState(kState);
                    render::submit(reflection ? kReflectionView : kWorldView, m_state->fountain);
                }
            } else {
                const auto phase = std::sin(static_cast<float>(std::fmod(seconds, 3600.0)) * 2.7f +
                                            static_cast<float>(sprite.monster) * 1.7f);
                const auto kind = static_cast<float>(veil) + 0.24f + 0.22f * phase;
                translucent.push_back({glm::dot(base - camera.position, camera.forward()),
                                       model,
                                       &sprite,
                                       base,
                                       image.scale,
                                       {sprite.darkness, sector, kind, -0.75f}});
            }
            if (model->rig)
                ++m_state->drawnActors;
            ++m_state->drawnVolumes;
            ++m_state->drawn;
            continue;
        }
        // Retain the board above for picking and the automap, even when
        // this camera (including a reflected one) cannot see its pixels.
        const auto middle = base + up * (0.5f * height);
        if (m_state->culling && !viewVolume.intersects(middle, 0.5f * glm::length(Vec2(width, height))))
            continue;
        const float u0 = image.mirrored ? 1.0f : 0.0f;
        const float u1 = 1.0f - u0;

        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        const Vec3 topLeft = left + (up * height);
        const Vec3 topRight = rightEdge + (up * height);
        const auto corner = [](Vec3 p, float u, float tv) {
            return Vertex{.x = p.x, .y = p.y, .z = p.z, .u = u, .v = tv, .darkness = 0.0f};
        };
        v[0] = corner(left, u0, 1.0f);
        v[1] = corner(rightEdge, u1, 1.0f);
        v[2] = corner(topRight, u1, 0.0f);
        v[3] = corner(topLeft, u0, 0.0f);

        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{texture.handle()});
        // One brightness for the whole sprite, from the middle of its picture.
        std::array<float, 4> tint = kWhite;
        Vec4 shadowPoint(0.0f);
        Vec4 shade(1.0f);
        Vec4 firePoint(0.0f);
        if (lighting.enabled && !image.luminous) {
            const float depth = glm::dot(middle - camera.position, camera.forward());
            if (lighting.daylight.on) {
                constexpr float kDark = 31.0f;
                const float near = assets::shade(kDark, assets::kFullDarknessDepth, middle, lighting.lights);
                const Vec3 light = glm::max(assets::daylit(lighting.daylight, Vec3(0.0f)), Vec3(near));
                tint = {light.x, light.y, light.z, 1.0f};
                // In a shadow, of a house or of a cloud, only the sky's light
                // and the lights near. The point is taken towards the light
                // by more than the sprite's size: on the same way of the
                // light, so what stands before it still shades it, but
                // before its own outline in the shadows, which would shade
                // it by a hair one frame and not the next.
                const float clear = std::max(width, height) + 32.0f;
                shadowPoint = Vec4(middle + (lighting.daylight.direction * clear), 1.0f);
                shade = Vec4(glm::max(lighting.daylight.ambient, Vec3(near)), 1.0f);
            } else {
                const float brightness =
                    lighting.uniformDarkness >= 0.0f
                        ? assets::shade(lighting.uniformDarkness, assets::kFullDarknessDepth, middle,
                                        lighting.lights)
                        : assets::shade(sprite.darkness, depth / lighting.reach, middle, lighting.lights);
                tint = {brightness, brightness, brightness, 1.0f};
            }
            // Our fires' light over the rest, shadowed, in the shader.
            firePoint = Vec4(middle, std::max(width, height));
        }
        m_state->lighting.set({.enabled = false,
                               .modern = lighting.modern,
                               .lights = {},
                               .fires = lighting.fires,
                               .fireShadows = lighting.fireShadows,
                               .firePoint = firePoint,
                               .uniformDarkness = lighting.uniformDarkness,
                               .fog = lighting.fog,
                               .fogEdge = lighting.fogEdge,
                               .mist = lighting.mist,
                               .mistRange = lighting.mistRange,
                               .daylight = lighting.daylight,
                               .shadows = lighting.shadows,
                               .shadowPoint = shadowPoint,
                               .shade = shade,
                               .cloudPlane = lighting.cloudPlane,
                               .clouds = lighting.clouds,
                               .sky = lighting.sky,
                               .eye = lighting.eye,
                               .waterColour = lighting.waterColour,
                               .clip = lighting.clip,
                               .waterSeconds = lighting.waterSeconds},
                              false, false, picture.fallingWater && lighting.enabled);
        bgfx::setUniform(m_state->color, tint.data());
        constexpr std::array<float, 4> kNoOffset{};
        bgfx::setUniform(m_state->uvOffset, kNoOffset.data());
        bgfx::setState(kState);
        const bool fountain = picture.fallingWater && lighting.enabled && lighting.daylight.on;
        render::submit(reflection ? kReflectionView : kWorldView,
                       fountain ? m_state->fountain : m_state->program);
        ++m_state->drawn;
    }
    // The world and its reflection use sequential views. For each translucent
    // body blend just the visible shell, even where layers of cloth overlap.
    std::ranges::stable_sort(translucent, std::greater{}, &Transparent::depth);
    for (const auto& item : translucent) {
        const auto pass = [&](u64 state) {
            m_state->bind(*item.model, *item.sprite, item.base, item.scale, frames, seconds);
            submitMesh(*item.model, item.params, state | BGFX_STATE_MSAA);
        };
        pass(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
        pass(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_EQUAL | BGFX_STATE_BLEND_ALPHA);
    }
    if (!reflection) {
        m_state->uploadBones();
        // Wait for the final hand pose. Submit the particles once,
        // after opaque geometry, never in a shadow view.
        if (std::ranges::any_of(m_state->drops, [](const auto& drop) { return drop.radius > 0; })) {
            if (!m_state->triedWater) {
                m_state->triedWater = true;
                if (auto pass = PrecipitationPass::create())
                    m_state->water = std::move(pass).value();
            }
            if (m_state->water)
                m_state->water->draw(camera, m_state->drops, m_state->air);
        }
    }
}

void SpriteBillboards::drawOutline(const Camera& camera, std::size_t index, Vec4 colour, float viewHeight,
                                   float pixels) {
    const auto drawn = std::ranges::find(m_state->last, index, &State::Drawn::sprite);
    if (drawn == m_state->last.end() || drawn->picture == nullptr || !drawn->picture->texture.valid() ||
        bgfx::getAvailTransientVertexBuffer(4, m_state->outlineLayout) < 4) {
        return;
    }
    const Vec3 up(0.0f, 0.0f, 1.0f);
    const Vec3 middle = drawn->left + (drawn->right * (drawn->width * 0.5f)) + (up * (drawn->height * 0.5f));
    const float depth = glm::dot(middle - camera.position, camera.forward());
    if (depth <= 0.0f) {
        return;
    }
    const Vec2 step =
        outlineStep(Vec2(drawn->width, drawn->height), depth, camera.fieldOfView, viewHeight, pixels);
    // The billboard grown by the outline's width each way, its texture
    // coordinates past 0 and 1 as far.
    const Vec2 grow = step * Vec2(drawn->width, drawn->height);
    const Vec3 left = drawn->left - (drawn->right * grow.x) - (up * grow.y);
    const Vec3 rightEdge = drawn->left + (drawn->right * (drawn->width + grow.x)) - (up * grow.y);
    const float top = drawn->height + (2.0f * grow.y);
    const float u0 = drawn->mirrored ? 1.0f + step.x : -step.x;
    const float u1 = 1.0f - u0;
    struct Corner {
        float x, y, z, u, v;
    };
    bgfx::TransientVertexBuffer vertices{};
    bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->outlineLayout);
    auto* v = reinterpret_cast<Corner*>(vertices.data);
    const auto corner = [](Vec3 p, float u, float tv) {
        return Corner{.x = p.x, .y = p.y, .z = p.z, .u = u, .v = tv};
    };
    v[0] = corner(left, u0, 1.0f + step.y);
    v[1] = corner(rightEdge, u1, 1.0f + step.y);
    v[2] = corner(rightEdge + (up * top), u1, -step.y);
    v[3] = corner(left + (up * top), u0, -step.y);
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(m_state->quad);
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{drawn->picture->texture.handle()});
    bgfx::setUniform(m_state->color, &colour);
    const Vec4 steps(step, 0.0f, 0.0f);
    bgfx::setUniform(m_state->outlineStep, &steps);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL |
                   BGFX_STATE_MSAA);
    render::submit(kWorldView, m_state->outline);
}

void SpriteBillboards::drawShadows(const ShadowMap& shadows,
                                   const std::array<ShadowCascade, kShadowCascades>& cascades,
                                   std::span<const assets::SpritePlacement> sprites,
                                   const data::SpriteFrameTable& frames, double seconds, Vec3 towardsLight,
                                   const ShadowWind& wind) {
    m_state->prepareBones(sprites);
    const bool bends = wind.on && shadows.bendsCover();
    const Vec4 air(0.0f, wind.seconds, wind.wind);
    const auto place = [&](float kind) { return Vec4(Vec2(m_state->eye), 0.0f, kind); };
    if (bends) {
        // The finest square alone resolves a tuft. Farther out they sink.
        constexpr float kTufts = 1100.0f;
        for (const auto& [cell, ground] : m_state->patches) {
            if (!ground.mesh.valid() ||
                glm::length(Vec2(ground.centre - m_state->eye)) > kTufts + ground.radius ||
                !cascades.front().intersects(ground.centre, ground.radius))
                continue;
            ground.bind(ground.standing.front());
            shadows.submitCover(0, ground.mesh.texture.handle(), place(-2.0f), air);
        }
    }
    // Upright, across the light's way over the ground; with the light
    // straight above, any way.
    Vec3 right(-towardsLight.y, towardsLight.x, 0.0f);
    right = glm::length(right) > 1.0e-3f ? glm::normalize(right) : Vec3(1.0f, 0.0f, 0.0f);
    const Vec3 up(0.0f, 0.0f, 1.0f);
    // Seen from far towards the light, for the side of its picture.
    constexpr float kFar = 100000.0f;
    for (const auto& sprite : sprites) {
        if (sprite.kind == assets::SpritePlacement::Kind::Mark || sprite.modelled) {
            continue;
        }
        const Vec3 from = sprite.position + (towardsLight * kFar);
        const int view = assets::spriteView(sprite.position, sprite.yaw, from);
        const auto image =
            assets::spriteImage(frames, sprite.firstFrame, sprite.seconds.value_or(seconds), view);
        if (image.sprite.empty() || image.luminous) {
            continue;
        }
        const auto& picture = m_state->picture(image.sprite, image.paletteId);
        const Texture& texture = picture.texture;
        if (!texture.valid() || bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        const float width = picture.drawn.x * image.scale * sprite.size;
        const float height = picture.drawn.y * image.scale * sprite.size;
        const bool centred = image.centred && sprite.kind == assets::SpritePlacement::Kind::Object;
        const Vec3 base = centred ? sprite.position - (up * (height * 0.5f)) : sprite.position;
        const auto* model = m_state->volume(sprite, frames, seconds, picture);
        if (model && (veilOf(*model) == Veil::Spirit || veilOf(*model) == Veil::Flame))
            continue;
        bgfx::TransientVertexBuffer vertices{};
        if (!model) {
            const Vec3 left = base - (right * (width * 0.5f));
            const Vec3 rightEdge = base + (right * (width * 0.5f));
            const float u0 = image.mirrored ? 1.0f : 0.0f;
            const float u1 = 1.0f - u0;
            bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
            auto* v = reinterpret_cast<Vertex*>(vertices.data);
            const auto corner = [](Vec3 p, float u, float tv) {
                return Vertex{.x = p.x, .y = p.y, .z = p.z, .u = u, .v = tv, .darkness = 0.0f};
            };
            v[0] = corner(left, u0, 1.0f);
            v[1] = corner(rightEdge, u1, 1.0f);
            v[2] = corner(rightEdge + (up * height), u1, 0.0f);
            v[3] = corner(left + (up * height), u0, 0.0f);
        }
        const auto centre = model ? base : base + up * (0.5f * height);
        const float radius =
            model ? model->reach(image.scale, sprite.size) : 0.5f * glm::length(Vec2(width, height));
        const auto coverage = shadowCoverage(cascades, centre, radius);
        for (std::size_t cascade = 0; cascade < kShadowCascades; ++cascade) {
            if (!coverage[cascade]) {
                continue;
            }
            if (model) {
                m_state->bind(*model, sprite, base, image.scale, frames, seconds);
                if (bends && model->sways())
                    shadows.submitCover(cascade, model->texture.handle(), place(-1.25f), air);
                else
                    shadows.submit(cascade, model->texture.handle(), model->rig.has_value());
            } else {
                bgfx::setVertexBuffer(0, &vertices);
                bgfx::setIndexBuffer(m_state->quad);
                shadows.submit(cascade, texture.handle());
            }
        }
    }
}

void SpriteBillboards::gatherFireCasters(const FireShadows& shadows,
                                         std::span<const assets::SpritePlacement> sprites,
                                         const data::SpriteFrameTable& frames, double seconds,
                                         std::span<FireCasters> casters) {
    m_state->prepareBones(sprites);
    m_state->fireCasters.clear();
    const Vec3 up(0.0f, 0.0f, 1.0f);
    for (std::size_t fire = 0; fire < std::min(shadows.count(), casters.size()); ++fire) {
        const auto& light = shadows.light(fire);
        for (const auto& sprite : sprites) {
            if (sprite.kind == assets::SpritePlacement::Kind::Mark || sprite.modelled) {
                continue;
            }
            const Vec3 off = sprite.position - light.position;
            const float flat = std::sqrt((off.x * off.x) + (off.y * off.y));
            if (flat > light.radius + 256.0f || flat < 32.0f) {
                continue; // beyond its reach, or the fire's own decoration
            }
            const int view = assets::spriteView(sprite.position, sprite.yaw, light.position);
            const auto image =
                assets::spriteImage(frames, sprite.firstFrame, sprite.seconds.value_or(seconds), view);
            if (image.sprite.empty() || image.luminous) {
                continue;
            }
            const auto& picture = m_state->picture(image.sprite, image.paletteId);
            if (!picture.texture.valid()) {
                continue;
            }
            const float width = picture.drawn.x * image.scale * sprite.size;
            const float height = picture.drawn.y * image.scale * sprite.size;
            const bool centred = image.centred && sprite.kind == assets::SpritePlacement::Kind::Object;
            const Vec3 base = centred ? sprite.position - (up * (height * 0.5f)) : sprite.position;
            const auto* model = m_state->volume(sprite, frames, seconds, picture);
            if (model && (veilOf(*model) == Veil::Spirit || veilOf(*model) == Veil::Flame)) {
                continue;
            }
            const Vec3 middle = (model ? base : base + up * (0.5f * height)) - light.position;
            const float radius =
                model ? model->reach(image.scale, sprite.size) : 0.5f * glm::length(Vec2(width, height));
            const float reach = fireShadowReach(light.radius);
            const u8 sides = fireShadowSides(middle - radius, middle + radius, reach);
            if (sides == 0) {
                continue;
            }
            // All that the draw below follows from, but for the pose.
            const u16 texture = model ? model->texture.handle() : picture.texture.handle();
            u64 place = stirred(texture, image.mirrored ? 1u : 0u);
            place = stirred(place, model ? model->indices.idx + 1u : 0u);
            place = stirred(place, sprite.decoration);
            for (const float value : {base.x, base.y, base.z, sprite.yaw, image.scale, sprite.size}) {
                place = stirred(place, std::bit_cast<u32>(value));
            }
            casters[fire].add(sides, place, model && model->rig ? m_state->poseOf(sprite, seconds) : 0);
            m_state->fireCasters.push_back({.fire = fire,
                                            .sprite = &sprite,
                                            .model = model,
                                            .texture = texture,
                                            .sides = sides,
                                            .mirrored = image.mirrored,
                                            .base = base,
                                            .across = Vec3(-off.y / flat, off.x / flat, 0.0f) * width,
                                            .height = height,
                                            .scale = image.scale});
        }
    }
}

void SpriteBillboards::drawFireShadows(const FireShadows& shadows, const data::SpriteFrameTable& frames,
                                       double seconds) {
    for (const auto& caster : m_state->fireCasters) {
        std::array<bool, kFireShadowSides> into{};
        for (std::size_t side = 0; side < kFireShadowSides; ++side) {
            into[side] = ((caster.sides >> side) & 1u) != 0 && shadows.due(caster.fire, side);
        }
        if (std::ranges::none_of(into, std::identity{})) {
            continue;
        }
        bgfx::TransientVertexBuffer vertices{};
        if (!caster.model) {
            if (bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
                continue;
            }
            // Upright, across the way from the fire.
            const Vec3 left = caster.base - (caster.across * 0.5f);
            const Vec3 right = caster.base + (caster.across * 0.5f);
            const Vec3 up(0.0f, 0.0f, caster.height);
            const float u0 = caster.mirrored ? 1.0f : 0.0f;
            const float u1 = 1.0f - u0;
            bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
            auto* v = reinterpret_cast<Vertex*>(vertices.data);
            const auto corner = [](Vec3 p, float u, float tv) {
                return Vertex{.x = p.x, .y = p.y, .z = p.z, .u = u, .v = tv, .darkness = 0.0f};
            };
            v[0] = corner(left, u0, 1.0f);
            v[1] = corner(right, u1, 1.0f);
            v[2] = corner(right + up, u1, 0.0f);
            v[3] = corner(left + up, u0, 0.0f);
        }
        for (std::size_t side = 0; side < kFireShadowSides; ++side) {
            if (!into[side]) {
                continue;
            }
            if (caster.model) {
                m_state->bind(*caster.model, *caster.sprite, caster.base, caster.scale, frames, seconds);
            } else {
                bgfx::setVertexBuffer(0, &vertices);
                bgfx::setIndexBuffer(m_state->quad);
            }
            shadows.submit(caster.fire, side, caster.texture, caster.model && caster.model->rig.has_value());
        }
    }
}

std::vector<SpriteBillboards::Board> SpriteBillboards::boards() const {
    std::vector<Board> out;
    out.reserve(m_state->last.size());
    for (const auto& drawn : m_state->last) {
        // `right` of a drawn billboard is its direction; its right edge is a width along it.
        out.push_back({.sprite = drawn.sprite,
                       .left = drawn.left,
                       .right = drawn.left + (drawn.right * drawn.width),
                       .height = drawn.height});
    }
    return out;
}

std::size_t SpriteBillboards::drawnSprites() const {
    return m_state->drawn;
}

std::size_t SpriteBillboards::drawnActors() const {
    return m_state->drawnActors;
}

std::size_t SpriteBillboards::drawnVolumes() const {
    return m_state->drawnVolumes;
}

std::size_t SpriteBillboards::fullHeads() const {
    return m_state->fullHeads;
}

std::size_t SpriteBillboards::volumeBytes() const {
    return m_state->volumeBytes;
}

std::array<SpriteBillboards::CoverRing, 4> SpriteBillboards::cover() const {
    const auto sum = [&](std::string_view name, const State::Ring& ring, std::size_t drawn) {
        CoverRing total{.name = name, .drawn = drawn};
        for (const auto& [cell, ground] : ring) {
            total.patches += ground.mesh.valid() ? 1 : 0;
            total.vertices += ground.vertices;
            total.triangles += ground.standing.front() / 3;
            total.bytes += ground.mesh.bytes;
        }
        return total;
    };
    const auto& drawn = m_state->coverDrawn;
    return {sum("tufts", m_state->patches, drawn[0]), sum("lawn", m_state->lawn, drawn[1]),
            sum("turf", m_state->turf, drawn[2]), sum("distant", m_state->distant, drawn[3])};
}

void SpriteBillboards::preload(std::span<const assets::SpritePlacement> sprites,
                               const data::SpriteFrameTable& frames) {
    for (const auto& [sprite, palette] : pictures(sprites, frames)) {
        load(sprite, palette);
    }
}

void SpriteBillboards::load(const std::string& sprite, int paletteId) {
    (void)m_state->picture(sprite, paletteId);
}

std::vector<std::pair<std::string, int>>
SpriteBillboards::pictures(std::span<const assets::SpritePlacement> sprites,
                           const data::SpriteFrameTable& frames) {
    // Each group once, each of its pictures once.
    std::set<std::size_t> groups;
    for (const auto& sprite : sprites) {
        groups.insert(sprite.firstFrame);
        for (const auto& pose : sprite.poses) {
            if (pose) {
                groups.insert(*pose);
            }
        }
    }
    std::set<std::pair<std::string, int>> pictures;
    constexpr int kSides = 8;
    for (const auto first : groups) {
        for (const auto& frame : frames.group(first)) {
            for (int side = 0; side < kSides; ++side) {
                auto view = frame.view(side);
                if (!view.sprite.empty()) {
                    pictures.emplace(std::move(view.sprite), frame.paletteId);
                }
            }
        }
    }
    return {pictures.begin(), pictures.end()};
}

std::optional<SpriteBillboards::Picked> SpriteBillboards::pick(Vec3 eye, Vec3 direction) const {
    const float length = glm::length(direction);
    if (length <= 0.0f) {
        return std::nullopt;
    }
    direction /= length;
    std::optional<Picked> best;
    for (const auto& drawn : m_state->last) {
        const auto hit = rayBillboard(drawn.left, drawn.right, drawn.width, drawn.height, eye, direction);
        if (!hit || drawn.mark || (best && best->distance <= hit->distance) || drawn.picture == nullptr) {
            continue;
        }
        const auto& picture = *drawn.picture;
        const float u = drawn.mirrored ? 1.0f - hit->uv.x : hit->uv.x;
        const auto x = std::min(static_cast<int>(u * static_cast<float>(picture.size.x)), picture.size.x - 1);
        const auto y =
            std::min(static_cast<int>(hit->uv.y * static_cast<float>(picture.size.y)), picture.size.y - 1);
        const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.size.x)) +
                        static_cast<std::size_t>(x);
        if (x < 0 || y < 0 || at >= picture.shows.size() || picture.shows[at] == 0) {
            continue;
        }
        best = Picked{.sprite = drawn.sprite, .distance = hit->distance};
    }
    return best;
}

} // namespace mm6r::render
