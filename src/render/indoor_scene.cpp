#include "mm6r/render/indoor_scene.h"

#include "mm6r/assets/entryway.h"
#include "mm6r/assets/furnishings.h"
#include "mm6r/assets/surface.h"
#include "mm6r/core/log.h"
#include "mm6r/render/portal_visibility.h"
#include "mm6r/render/room_casters.h"
#include "mm6r/render/room_contact.h"
#include "mm6r/render/texture.h"
#include "mm6r/shaders/contact.h"
#include "mm6r/shaders/waves.h"
#include "mm6r/shaders/world.h"

#include <bgfx/bgfx.h>
#include <glm/common.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "draw_series.h"
#include "opaque_bitmap.h"
#include "shader_program.h"
#include "views.h"
#include "world_lighting.h"

namespace mm6r::render {

namespace {

constexpr std::array<float, 4> kWhite{1.0f, 1.0f, 1.0f, 1.0f};
constexpr std::array<float, 4> kWireColor{0.2f, 1.0f, 0.3f, 1.0f};
constexpr std::array<float, 4> kPortalColor{1.0f, 0.3f, 0.9f, 1.0f};
constexpr std::array<float, 4> kInvisibleColor{1.0f, 0.1f, 0.1f, 0.4f};
// The first of the three samplers of the texture held at its edges (fs_world.sc).
constexpr u8 kHeldStage = 8;

struct Finish {
    Texture facade;
    Texture material;
    // Only successful street replacements select a specialised material.
    float surface = 2.0f;
};

using SharedFinish = std::shared_ptr<const Finish>;

// The outdoor scene stays live while the party visits different houses.
// Share the uploaded finishes with it, without keeping the maps or their
// GPU handles alive beyond the last scene using this set of paintings.
struct RoomFinishes {
    std::array<const core::Rgba8*, 3> paintings;
    std::map<assets::RoomFinish, SharedFinish> surfaces;
    // Street marks and indoor furniture use the same two textures. A map
    // without marks need not keep them resident between visits.
    std::weak_ptr<const Finish> furnishings;
};

std::shared_ptr<RoomFinishes> roomFinishes(const assets::ArchitectureArt& art) {
    if (art.detail.empty() && art.street.empty() && art.quarry.empty())
        return {};
    static thread_local std::weak_ptr<RoomFinishes> recent;
    const std::array paintings{art.detail.pixels().data(), art.street.pixels().data(),
                               art.quarry.pixels().data()};
    if (auto live = recent.lock(); live && live->paintings == paintings)
        return live;
    auto fresh = std::make_shared<RoomFinishes>();
    fresh->paintings = paintings;
    recent = fresh;
    return fresh;
}

struct FinishCache {
    RoomFinishes* rooms = nullptr;
    std::map<std::tuple<assets::StreetFinish, u32, u32>, SharedFinish> swatches;
    std::optional<core::Image> dirt;
    SharedFinish gravel;
};

struct BatchFrame {
    Texture colour;
    Texture material;
    SharedFinish base, footing, alternate, verge;
    std::array<float, 4> tint = kWhite;
    bool opaqueShadow = false;
    bool solid = false; // of an animation: no texel of it lets light through

    // The furnishing atlas uses the same picture in both modes and in
    // shadows. Its shared base owns both textures, with no separate copy.
    const Texture& picture() const { return !colour.valid() && base ? base->facade : colour; }
};

struct GpuBatch {
    // Dynamic: moving faces (doors) update the vertices in place.
    bgfx::DynamicVertexBufferHandle vertices = BGFX_INVALID_HANDLE;
    std::size_t source = 0; // the batch of the mesh it was made from
    std::size_t vertexCount = 0;
    Vec3 centre{0};
    float radius = 0;
    bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle finishIndices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle lines = BGFX_INVALID_HANDLE;
    std::vector<BatchFrame> frames; // one per animation frame, or the still texture
    std::vector<std::string> names; // of the textures
    bool colorKey = false;
    std::vector<data::TextureFrame> animation;
    std::vector<assets::SectorRange> sectors;
    std::vector<CasterCell> parts; // of its triangles, one a sector
    u64 version = 0;               // another with every change of its vertices
    bool shifting = false;         // its animation changes what it shades
    bool merged = false;           // part of RoomDepth too
    std::size_t triangles = 0;
    bool water = false;
    bool terrain = false;
    bool outcrops = false;
    bool trim = false;
    bool modernOnly = false;
    float materialSurface = 2.0f;
    float roomSurface = 0;
    u32 footings = 0;
    u32 alternate = 0; // slate on roof pitches or stone paving by entrances
    std::optional<assets::StreetFinish> finish;
    Texture bottom; // still water's bottom (assets::MeshBatch::bottom); none: invalid

    void bound(std::span<const assets::WorldVertex> points) {
        Vec3 low(std::numeric_limits<float>::max()), high(std::numeric_limits<float>::lowest());
        for (const auto& v : points) {
            const Vec3 p(v.x, v.y, v.z);
            low = glm::min(low, p);
            high = glm::max(high, p);
        }
        centre = (low + high) * 0.5f;
        radius = glm::length(high - centre);
    }

    void divide(const assets::MeshBatch& batch) {
        parts.clear();
        for (const auto& range : batch.sectors) {
            auto& part = parts.emplace_back();
            part.run = {.first = range.firstIndex, .count = range.indexCount};
            part.low = Vec3(std::numeric_limits<float>::max());
            part.high = Vec3(std::numeric_limits<float>::lowest());
            for (u32 i = 0; i < range.indexCount; ++i) {
                const auto& v = batch.vertices[batch.indices[range.firstIndex + i]];
                part.low = glm::min(part.low, Vec3(v.x, v.y, v.z));
                part.high = glm::max(part.high, Vec3(v.x, v.y, v.z));
            }
        }
    }

    // What it looks like to a light now: its place and its cut-out picture.
    u64 stamp(double seconds) const {
        return stirred(version, shifting ? assets::animationFrameAt(animation, seconds) : 0);
    }

    using FrameKey = std::tuple<std::string, bool, bool, bool, bool, bool,
                                std::optional<assets::StreetFinish>, bool, bool>;
    FrameKey key(const std::string& name) const {
        return {name,   colorKey,      water,         terrain, trim, animation.empty(),
                finish, footings != 0, alternate != 0};
    }
    const BatchFrame& frameAt(double seconds) const {
        return frames[assets::animationFrameAt(animation, seconds)];
    }
};

BatchFrame loadBatchFrame(const IndoorScene::TextureLoader& loadTexture, std::string_view name,
                          const GpuBatch& batch, const assets::MeshBatch& source,
                          const assets::ArchitectureArt& architecture, FinishCache& cache) {
    BatchFrame frame;
    const bool shareAtlas = cache.rooms && name == assets::kFurnishingsTexture && !batch.water &&
                            !batch.terrain && !batch.colorKey && batch.animation.empty();
    if (shareAtlas) {
        frame.base = cache.rooms->furnishings.lock();
        if (frame.base)
            return frame;
    }
    std::vector<core::Image> levels;
    if (batch.trim) {
        levels.push_back(assets::trimAtlas());
    } else {
        levels = loadTexture(name, batch.colorKey);
    }
    frame.colour = Texture(levels, Texture::Filter::Linear, Texture::Wrap::Repeat);
    if (!batch.animation.empty() && !levels.empty())
        frame.solid = std::ranges::all_of(levels.front().pixels(), [](auto p) { return p.a == 255; });
    if (!batch.water && frame.colour.valid()) {
        frame.opaqueShadow = opaqueBitmap(source, levels);
        using enum assets::StreetFinish;
        const auto upload = [](const core::Image& image) {
            return Texture(std::span(&image, 1), Texture::Filter::Linear, Texture::Wrap::Repeat);
        };
        // Exterior frames also use #room-beam. Preserve their street finish
        // and keep the ordinary colour picture available to the classic pass.
        if (cache.rooms && !batch.modernOnly && name.starts_with("#room-")) {
            if (const auto finish = assets::roomFinish(name)) {
                auto [it, fresh] = cache.rooms->surfaces.try_emplace(*finish);
                if (fresh) {
                    const auto maps = assets::roomMaps(*finish, architecture);
                    if (!maps.colour.empty()) {
                        auto layer = std::make_shared<Finish>(upload(maps.colour), upload(maps.material));
                        if (layer->facade.valid() && layer->material.valid())
                            it->second = std::move(layer);
                    }
                }
                frame.base = it->second;
                if (name == "#room-wall")
                    frame.tint = {.91f, .89f, .86f, 1};
                else if (name == "#room-lime")
                    frame.tint = {1.04f, 1.08f, 1.12f, 1};
            }
        }
        // Leave single-level replacement art and animated or keyed faces alone.
        if (levels.size() > 1 && !name.starts_with('#') && !batch.colorKey && batch.animation.empty()) {
            const auto& base = levels.front();
            const auto build = [&](assets::StreetFinish kind,
                                   const core::Image& sourceImage) -> SharedFinish {
                // Masonry and dirt carry local markings from the source.
                // The other swatches can share both GPU maps across bays.
                const bool share = kind != Masonry && kind != Limestone && kind != Gravel;
                const auto key = std::tuple{kind, sourceImage.width(), sourceImage.height()};
                if (share) {
                    const auto found = cache.swatches.find(key);
                    if (found != cache.swatches.end())
                        return found->second;
                }
                const auto image = assets::streetMap(kind, sourceImage, architecture);
                if (image.empty())
                    return {};
                const float surface = kind == Window ? 4.0f : kind == Door ? 2.25f : 2.0f;
                auto layer = std::make_shared<Finish>(upload(image),
                                                      upload(assets::streetSurfaceMap(kind, image)), surface);
                if (!layer->facade.valid() || !layer->material.valid())
                    return {};
                if (share)
                    cache.swatches.emplace(key, layer);
                return layer;
            };
            if (batch.finish && std::ranges::all_of(base.pixels(), [](auto p) { return p.a == 255; })) {
                if (batch.terrain && (*batch.finish == Paving || *batch.finish == Verge)) {
                    // The verge may precede the dirt batch in texture order.
                    if (!cache.dirt) {
                        cache.dirt.emplace();
                        if (*batch.finish == Paving) {
                            *cache.dirt = base;
                        } else {
                            const auto reference = std::ranges::find_if(
                                architecture.finishes, [](const auto& p) { return p.second == Paving; });
                            if (reference != architecture.finishes.end()) {
                                auto original = loadTexture(reference->first, false);
                                if (original.size() > 1)
                                    *cache.dirt = std::move(original.front());
                            }
                        }
                        cache.gravel = build(Gravel, *cache.dirt);
                    }
                    if (*batch.finish == Paving) {
                        frame.base = cache.gravel;
                    } else if (cache.gravel) {
                        frame.material = upload(assets::vergeSurfaceMap(base, *cache.dirt));
                        if (frame.material.valid())
                            frame.verge = cache.gravel;
                    }
                } else {
                    frame.base = build(*batch.finish, base);
                }
                if (batch.footings)
                    frame.footing = build(Limestone, base);
                if (batch.alternate)
                    frame.alternate = build(batch.terrain ? Paving : Slate, base);
                if (frame.base && !batch.terrain && !levels.back().empty()) {
                    // Keep a little of the local colour of the original
                    // timber, clay and stone even when sharing a finish.
                    Vec3 tone(0);
                    for (const auto p : levels.back().pixels())
                        tone += Vec3(p.r, p.g, p.b);
                    tone /= static_cast<float>(levels.back().pixels().size());
                    const auto tint = glm::clamp((tone - Vec3(99, 76, 61)) * 0.0017f, -0.10f, 0.08f);
                    frame.tint = {1 + tint.r, 1 + tint.g, 1 + tint.b, 1};
                }
            }
            if (!frame.base && !frame.verge) {
                const auto image = assets::facadeMap(source, base, architecture.detail);
                if (!image.empty()) {
                    frame.base = std::make_shared<Finish>(
                        upload(image), upload(assets::surfaceMap(image, batch.terrain, batch.trim)));
                }
            }
        }
        // An entrance added to the street has the same overlight as the others.
        const bool entrance = batch.modernOnly && name == "#room-door";
        if (!frame.base && !frame.verge)
            frame.material = upload(entrance ? assets::doorSurfaceMap(levels.front())
                                             : assets::surfaceMap(levels.front(), batch.terrain, batch.trim));
    }
    if (shareAtlas && frame.colour.valid() && frame.material.valid()) {
        frame.base = std::make_shared<Finish>(std::move(frame.colour), std::move(frame.material),
                                              batch.materialSurface);
        cache.rooms->furnishings = frame.base;
    }
    return frame;
}

bgfx::IndexBufferHandle indexBuffer(const std::vector<u32>& indices) {
    return bgfx::createIndexBuffer(bgfx::copy(indices.data(), static_cast<u32>(indices.size() * sizeof(u32))),
                                   BGFX_BUFFER_INDEX32);
}

// A number no scene and no batch has had before.
u64 freshVersion() {
    static thread_local u64 last = 0;
    return ++last;
}

// A furnished room for its depth maps (RoomCasters).
struct RoomDepth {
    bgfx::VertexBufferHandle vertices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    std::vector<CasterCell> cells;
    IndexRun room{};
    IndexRun iris{};

    bool valid() const { return bgfx::isValid(vertices) && bgfx::isValid(indices); }

    void set(const RoomCasters& casters) {
        clear();
        if (casters.indices.empty())
            return;
        // The depth shaders ask for a picture. Every point takes the middle of
        // the white one.
        struct Corner {
            Vec3 at;
            Vec2 uv{0.5f};
        };
        bgfx::VertexLayout layout;
        layout.begin()
            .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
            .end();
        static_assert(sizeof(Corner) == 5 * sizeof(float));
        std::vector<Corner> corners;
        corners.reserve(casters.positions.size());
        for (const Vec3& p : casters.positions)
            corners.push_back({.at = p});
        vertices = bgfx::createVertexBuffer(
            bgfx::copy(corners.data(), static_cast<u32>(corners.size() * sizeof(Corner))), layout);
        indices = indexBuffer(casters.indices);
        cells = casters.cells;
        room = casters.room;
        iris = casters.iris;
    }

    void clear() {
        if (bgfx::isValid(vertices))
            bgfx::destroy(vertices);
        if (bgfx::isValid(indices))
            bgfx::destroy(indices);
        vertices = BGFX_INVALID_HANDLE;
        indices = BGFX_INVALID_HANDLE;
        cells.clear();
    }
};

// Whether any side of a fire is to be drawn again.
bool anyDue(const FireShadows& shadows, std::size_t fire) {
    for (std::size_t side = 0; side < kFireShadowSides; ++side) {
        if (shadows.due(fire, side))
            return true;
    }
    return false;
}

// As visibleRuns takes the flags: without any, every sector.
bool flagged(const std::vector<bool>& sectors, std::size_t sector) {
    return sectors.empty() || (sector < sectors.size() && sectors[sector]);
}

// The sides of a fire which may see each of `cells`.
void sidesOf(std::span<const CasterCell> cells, const assets::FireLight& light, std::vector<u8>& seen) {
    const float reach = fireShadowReach(light.radius);
    seen.clear();
    for (const auto& cell : cells)
        seen.push_back(fireShadowSides(cell.low - light.position, cell.high - light.position, reach));
}

// The shade on the soil along the walls and the worn ground before the doors
// (assets::GroundContact), or that of the furniture on the floors of a room
// (roomContact).
struct ContactBand {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle look = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle range = BGFX_INVALID_HANDLE;
    bgfx::VertexBufferHandle vertices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    bool indoors = false; // of a room: there at any hour

    // The program is made with the first band, so a cave never needs it.
    void set(const assets::GroundContact& band, bool room) {
        indoors = room;
        if (band.indices.empty())
            return;
        if (!bgfx::isValid(program)) {
            const auto made = loadProgram(shaders::kShader_vs_contact, shaders::kShader_fs_contact);
            if (!made) {
                core::logger("render")->warn("Walls stand without contact shade: {} ({})",
                                             made.error().message, made.error().context);
                return;
            }
            program = made.value();
            look = bgfx::createUniform("u_contact", bgfx::UniformType::Vec4);
            range = bgfx::createUniform("u_contactRange", bgfx::UniformType::Vec4);
        }
        using Vertex = assets::GroundContact::Vertex;
        static_assert(sizeof(Vertex) == 5 * sizeof(float));
        bgfx::VertexLayout layout;
        layout.begin()
            .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
            .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
            .end();
        vertices = bgfx::createVertexBuffer(
            bgfx::copy(band.vertices.data(), static_cast<u32>(band.vertices.size() * sizeof(Vertex))),
            layout);
        indices = indexBuffer(band.indices);
    }

    void clear() {
        if (bgfx::isValid(vertices))
            bgfx::destroy(vertices);
        if (bgfx::isValid(indices))
            bgfx::destroy(indices);
        vertices = BGFX_INVALID_HANDLE;
        indices = BGFX_INVALID_HANDLE;
    }

    void release() {
        clear();
        if (!bgfx::isValid(program))
            return;
        bgfx::destroy(program);
        bgfx::destroy(look);
        bgfx::destroy(range);
    }

    void draw(bgfx::ViewId view, const IndoorLighting& lighting) const {
        // The map's own fog swallows the shade with the ground beneath it.
        const float fog = std::clamp(lighting.mist.w, 0.f, 1.f);
        const float end = glm::mix(6000.f, std::clamp(lighting.mistRange.y, 64.f, 6000.f), fog);
        const Vec4 eye(lighting.eye, 1), fade(.45f * end, end, 0, 0);
        bgfx::setUniform(look, glm::value_ptr(eye));
        bgfx::setUniform(range, glm::value_ptr(fade));
        bgfx::setVertexBuffer(0, vertices);
        bgfx::setIndexBuffer(indices);
        // Twice the product of the two, so that it can lighten the soil too.
        constexpr u64 kTwice = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_SRC_COLOR);
        bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | kTwice | BGFX_STATE_MSAA);
        render::submit(view, program);
    }
};

} // namespace

struct IndoorScene::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle waves = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle held = BGFX_INVALID_HANDLE;  // held at the edges both ways
    bgfx::UniformHandle heldU = BGFX_INVALID_HANDLE; // across u alone
    bgfx::UniformHandle heldV = BGFX_INVALID_HANDLE; // across v alone
    bgfx::UniformHandle color = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle uvOffset = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle material = BGFX_INVALID_HANDLE;
    LightingUniforms lighting;
    Texture white; // for lines
    Texture bedrock;
    std::shared_ptr<RoomFinishes> rooms;
    std::vector<GpuBatch> batches;
    ContactBand contact;
    assets::PavedGround paving;
    bgfx::VertexBufferHandle portals = BGFX_INVALID_HANDLE;
    u32 portalVertices = 0;
    bgfx::VertexBufferHandle invisible = BGFX_INVALID_HANDLE;
    u32 invisibleVertices = 0;
    std::size_t drawnCalls = 0;
    std::size_t drawnTriangles = 0;
    // The faces within each fire's reach (reachFires): for each set, the
    // batches it has faces of and their triangles' indices, those that each
    // side of the fire may see in a run of its own.
    struct Reach {
        std::size_t batch = 0;
        bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
        std::array<IndexRun, kFireShadowSides> runs{};
        u8 sides = 0;
    };
    std::vector<std::vector<Reach>> reach;
    bool reached = false;
    RoomDepth room;
    u64 serial = freshVersion();
    u64 version = 0;

    // Whether a batch is drawn by itself round a fire.
    bool castsAlone(const GpuBatch& batch, bool modern) const {
        if (batch.water || (batch.modernOnly && !modern))
            return false;
        // Nothing stands behind the glass of a room for a lamp to shade.
        return !room.valid() || !(batch.merged || batch.roomSurface == LightingUniforms::kRoomGlass);
    }
};

IndoorScene::IndoorScene(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<IndoorScene>> IndoorScene::create(const assets::WorldMesh& mesh,
                                                               const TextureLoader& loadTexture,
                                                               const assets::ArchitectureArt& architecture) {
    auto program = loadProgram(shaders::kShader_vs_world, shaders::kShader_fs_world);
    if (!program) {
        return program.error();
    }
    auto waves = loadProgram(shaders::kShader_vs_world, shaders::kShader_fs_world_waves);
    if (!waves) {
        bgfx::destroy(program.value());
        return waves.error();
    }
    auto state = std::make_unique<State>();
    state->waves = waves.value();
    state->program = program.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->held = bgfx::createUniform("s_textureHeld", bgfx::UniformType::Sampler);
    state->heldU = bgfx::createUniform("s_textureHeldU", bgfx::UniformType::Sampler);
    state->heldV = bgfx::createUniform("s_textureHeldV", bgfx::UniformType::Sampler);
    state->color = bgfx::createUniform("u_color", bgfx::UniformType::Vec4);
    state->uvOffset = bgfx::createUniform("u_uvOffset", bgfx::UniformType::Vec4);
    state->material = bgfx::createUniform("s_material", bgfx::UniformType::Sampler);
    core::Image white(1, 1);
    white.at(0, 0) = core::Rgba8{.r = 255, .g = 255, .b = 255, .a = 255};
    state->white = Texture(white, Texture::Filter::Point);

    makeBatches(*state, mesh, loadTexture, architecture);
    return std::unique_ptr<IndoorScene>(new IndoorScene(std::move(state)));
}

void IndoorScene::makeBatches(State& state, const assets::WorldMesh& mesh, const TextureLoader& loadTexture,
                              const assets::ArchitectureArt& architecture) {
    // The textures of the mesh before.
    std::multimap<GpuBatch::FrameKey, BatchFrame> kept;
    for (auto& batch : state.batches) {
        for (std::size_t i = 0; i < batch.frames.size(); ++i) {
            kept.emplace(batch.key(batch.names[i]), std::move(batch.frames[i]));
        }
    }
    destroyBatches(state);
    bgfx::VertexLayout layout;
    layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord1, 1, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord2, 4, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
        .end();
    static_assert(sizeof(assets::WorldVertex) == 14 * sizeof(float));

    const auto finishFor = [&](const assets::MeshBatch& batch) -> std::optional<assets::StreetFinish> {
        if (batch.water || batch.colorKey || !batch.animation.empty() || batch.texture.starts_with('#') ||
            architecture.finishes.empty())
            return {};
        std::string key(batch.texture);
        std::ranges::transform(key, key.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (const auto it = architecture.finishes.find(key); it != architecture.finishes.end())
            return it->second;
        return {};
    };
    // The same mixed tile can meet different neighbours on each use.
    // Identify actual contacts by position, independently of batch order.
    std::set<std::pair<float, float>> gravelCorners;
    for (const auto& batch : mesh.batches) {
        if (batch.terrain && finishFor(batch) == assets::StreetFinish::Paving) {
            for (const auto& v : batch.vertices)
                gravelCorners.emplace(v.x, v.y);
        }
    }

    const assets::GroundLevel soil(mesh);
    FinishCache cache;
    state.rooms = roomFinishes(architecture);
    cache.rooms = state.rooms.get();
    for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
        const auto& batch = mesh.batches[b];
        if (batch.indices.empty()) {
            continue;
        }
        GpuBatch gpu;
        gpu.source = b;
        gpu.vertexCount = batch.vertices.size();
        gpu.colorKey = batch.colorKey;
        gpu.water = batch.water;
        gpu.terrain = batch.terrain;
        gpu.outcrops = batch.terrain && !batch.water &&
                       std::ranges::any_of(batch.vertices, [](const auto& v) { return v.sector < 0; });
        if (gpu.outcrops && !state.bedrock.valid() && !architecture.bedrock.empty()) {
            state.bedrock =
                Texture(std::span(&architecture.bedrock, 1), Texture::Filter::Linear, Texture::Wrap::Repeat);
        }
        gpu.trim = batch.texture == assets::kTrimTexture;
        if (batch.texture == assets::kFurnishingsTexture)
            gpu.roomSurface = LightingUniforms::kClueSurface;
        else if (batch.texture == "#room-window" || batch.texture == "#room-rose")
            gpu.roomSurface = LightingUniforms::kRoomGlass;
        gpu.modernOnly =
            gpu.trim || batch.texture == "#waystation" ||
            ((batch.texture.starts_with("#room-") || batch.texture == assets::kFurnishingsTexture) &&
             !batch.sectors.empty() && batch.sectors.front().sector == 0);
        // The same joinery textures occur in indoor rooms. Only the
        // exterior panels added in sector zero get the street finishes.
        if (gpu.trim)
            gpu.materialSurface = 2.5f;
        else if (gpu.modernOnly && batch.texture == "#room-door")
            gpu.materialSurface = 2.125f;
        else if (gpu.modernOnly && batch.texture == "#room-beam")
            gpu.materialSurface = 2.375f;
        else if (batch.texture == "#waystation")
            gpu.materialSurface = 2.75f;
        std::vector<u32> partition;
        if (const auto finish = finishFor(batch)) {
            using enum assets::StreetFinish;
            if (batch.terrain && *finish == Paving) {
                gpu.finish = Paving;
                gpu.alternate = assets::partitionPaving(mesh, batch, partition);
            } else if (!batch.terrain && *finish == Eaves) {
                gpu.finish = Eaves;
                gpu.alternate = assets::partitionRoof(mesh, batch, partition, &gpu.footings);
            } else if (!batch.terrain || *finish == Gravel || *finish == Verge) {
                gpu.finish = finish;
            }
        }
        if (batch.animation.empty()) {
            gpu.names.push_back(batch.texture);
        } else {
            for (const auto& frame : batch.animation) {
                gpu.names.push_back(frame.texture);
            }
            gpu.animation = batch.animation;
        }
        for (const auto& name : gpu.names) {
            const auto had = kept.find(gpu.key(name));
            if (had != kept.end()) {
                gpu.frames.push_back(std::move(had->second));
                kept.erase(had);
            } else {
                gpu.frames.push_back(loadBatchFrame(loadTexture, name, gpu, batch, architecture, cache));
            }
        }
        if (!std::ranges::all_of(gpu.frames, &Texture::valid, &BatchFrame::picture)) {
            continue;
        }
        std::vector<assets::WorldVertex> ground;
        if (gpu.terrain && gpu.alternate && gpu.frames.front().base && gpu.frames.front().alternate) {
            ground = batch.vertices;
            assets::markPavingEdges(ground, std::span(partition).last(gpu.alternate), &state.paving);
        } else if (gpu.frames.front().verge && !gravelCorners.empty()) {
            ground = batch.vertices;
            for (auto& v : ground)
                v.darkness = gravelCorners.contains({v.x, v.y}) ? -1.0f : 0.0f;
        } else if (!gpu.terrain && !gpu.water && !soil.empty() &&
                   (gpu.trim || !batch.texture.starts_with('#'))) {
            ground = batch.vertices;
            if (soil.mark(ground, batch.indices) == 0)
                ground.clear();
        }
        const auto& vertices = ground.empty() ? batch.vertices : ground;
        gpu.bound(vertices);
        gpu.vertices = bgfx::createDynamicVertexBuffer(
            bgfx::copy(vertices.data(), static_cast<u32>(vertices.size() * sizeof(assets::WorldVertex))),
            layout);
        gpu.indices = indexBuffer(batch.indices);
        // Preserve the original order even for coplanar faces in classic
        // graphics. A split changes only the modern colour pass.
        if (!partition.empty() && partition != batch.indices &&
            (gpu.frames.front().footing || gpu.frames.front().alternate))
            gpu.finishIndices = indexBuffer(partition);
        gpu.lines = indexBuffer(batch.lines);
        gpu.sectors = batch.sectors;
        gpu.divide(batch);
        gpu.version = freshVersion();
        gpu.shifting = !gpu.animation.empty() && !std::ranges::all_of(gpu.frames, &BatchFrame::solid);
        gpu.merged = castsInRoom(batch);
        if (!batch.bottom.empty()) {
            gpu.bottom =
                Texture(loadTexture(batch.bottom, false), Texture::Filter::Linear, Texture::Wrap::Repeat);
        }
        gpu.triangles = batch.indices.size() / 3;
        state.batches.push_back(std::move(gpu));
    }

    const auto casters = roomCasters(mesh);
    const bool room = !casters.cells.empty();
    state.room.set(casters);
    state.contact.set(room ? roomContact(mesh) : assets::groundContact(mesh, soil), room);
    state.version = freshVersion();

    // Untextured points, for the debug overlays.
    const auto pointBuffer = [&layout](const std::vector<Vec3>& positions) {
        std::vector<assets::WorldVertex> points;
        points.reserve(positions.size());
        for (const Vec3& p : positions) {
            points.push_back({.x = p.x, .y = p.y, .z = p.z, .u = 0.0f, .v = 0.0f, .darkness = 0.0f});
        }
        return bgfx::createVertexBuffer(
            bgfx::copy(points.data(), static_cast<u32>(points.size() * sizeof(assets::WorldVertex))), layout);
    };
    if (!mesh.portalLines.empty()) {
        state.portals = pointBuffer(mesh.portalLines);
        state.portalVertices = static_cast<u32>(mesh.portalLines.size());
    }
    if (!mesh.invisibleTriangles.empty()) {
        state.invisible = pointBuffer(mesh.invisibleTriangles);
        state.invisibleVertices = static_cast<u32>(mesh.invisibleTriangles.size());
    }
}

void IndoorScene::destroyBatches(State& state) {
    for (const auto& set : state.reach) {
        for (const auto& part : set) {
            bgfx::destroy(part.indices);
        }
    }
    state.reach.clear();
    state.reached = false;
    for (auto& batch : state.batches) {
        bgfx::destroy(batch.vertices);
        bgfx::destroy(batch.indices);
        if (bgfx::isValid(batch.finishIndices))
            bgfx::destroy(batch.finishIndices);
        bgfx::destroy(batch.lines);
    }
    state.batches.clear();
    state.contact.clear();
    state.room.clear();
    state.paving.cells.clear();
    if (bgfx::isValid(state.portals)) {
        bgfx::destroy(state.portals);
        state.portals = BGFX_INVALID_HANDLE;
    }
    state.portalVertices = 0;
    if (bgfx::isValid(state.invisible)) {
        bgfx::destroy(state.invisible);
        state.invisible = BGFX_INVALID_HANDLE;
    }
    state.invisibleVertices = 0;
}

void IndoorScene::remake(const assets::WorldMesh& mesh, const TextureLoader& loadTexture,
                         const assets::ArchitectureArt& architecture) {
    makeBatches(*m_state, mesh, loadTexture, architecture);
}

void IndoorScene::updateVertices(const assets::WorldMesh& mesh, std::span<const std::size_t> batches) {
    if (batches.empty())
        return;
    // The one piece of a room does not move. Each batch casts for itself then.
    m_state->room.clear();
    m_state->version = freshVersion();
    for (auto& gpu : m_state->batches) {
        if (gpu.source >= mesh.batches.size() || std::ranges::find(batches, gpu.source) == batches.end()) {
            continue;
        }
        const auto& vertices = mesh.batches[gpu.source].vertices;
        if (vertices.size() != gpu.vertexCount) {
            continue;
        }
        gpu.bound(vertices);
        gpu.divide(mesh.batches[gpu.source]);
        gpu.version = freshVersion();
        bgfx::update(
            gpu.vertices, 0,
            bgfx::copy(vertices.data(), static_cast<u32>(vertices.size() * sizeof(assets::WorldVertex))));
    }
}

IndoorScene::~IndoorScene() {
    destroyBatches(*m_state);
    m_state->contact.release();
    bgfx::destroy(m_state->material);
    bgfx::destroy(m_state->uvOffset);
    bgfx::destroy(m_state->color);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->held);
    bgfx::destroy(m_state->heldU);
    bgfx::destroy(m_state->heldV);
    bgfx::destroy(m_state->program);
    bgfx::destroy(m_state->waves);
}

void IndoorScene::draw(const Camera& camera, IVec2 viewport, const IndoorDrawOptions& options) {
    m_state->drawnCalls = 0;
    m_state->drawnTriangles = 0;
    if (viewport.x <= 0 || viewport.y <= 0) {
        return;
    }
    const float aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
    const glm::mat4 view = camera.view();
    const glm::mat4 projection = camera.projection(aspect, bgfx::getCaps()->homogeneousDepth);
    const bgfx::ViewId into = options.reflection ? kReflectionView : kWorldView;
    bgfx::setViewTransform(into, glm::value_ptr(view), glm::value_ptr(projection));

    // Face winding is not settled yet, so both sides are drawn. Batches come
    // in layer order and a later one wins at equal depth (shores over water).
    constexpr u64 kFaces = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z |
                           BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA;
    constexpr u64 kLines =
        BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_PT_LINES;
    const std::vector<bool> every;
    const std::vector<bool>& sectors = options.sectors != nullptr ? *options.sectors : every;

    // Flowing water: the offset wraps at whole textures.
    const auto flow = [&options](float speed) {
        return static_cast<float>(std::fmod(static_cast<double>(speed) * options.seconds, 1.0));
    };
    // Fraction of its distance terrain is pushed back (24-bit depth resolves
    // about 1e-4 of the distance at the far plane).
    constexpr float kTerrainPush = 0.001f;
    const std::array<float, 4> waterOffset{flow(options.waterFlow.x), flow(options.waterFlow.y), 0.0f, 0.0f};
    constexpr std::array<float, 4> kNoOffset{};

    const auto submit = [this, &options, into](u64 state, const std::array<float, 4>& color,
                                               const Texture& texture, const std::array<float, 4>& uvOffset,
                                               bool water = false, bool terrain = false,
                                               const Finish* gravel = nullptr, bool outcrops = false) {
        // Faces are lit; lines are drawn as they are.
        m_state->lighting.set(state == kFaces ? options.lighting
                                              : IndoorLighting{.enabled = false, .lights = {}},
                              water && state == kFaces, terrain && state == kFaces);
        const auto& rock = m_state->bedrock;
        if (outcrops && rock.valid())
            m_state->lighting.setBedrock({rock.handle()});
        const bgfx::TextureHandle handle{texture.handle()};
        bgfx::setTexture(0, m_state->sampler, handle);
        // The same texture held at its edges, for the faces within one copy of it.
        bgfx::setTexture(kHeldStage, m_state->held, handle, texture.heldSampler(true, true));
        // Ground cells always hold both axes or neither. Reuse the two
        // single-axis samplers for the gravel colour and properties.
        if (gravel) {
            bgfx::setTexture(kHeldStage + 1, m_state->heldU, bgfx::TextureHandle{gravel->facade.handle()});
            bgfx::setTexture(kHeldStage + 2, m_state->heldV, bgfx::TextureHandle{gravel->material.handle()});
        } else {
            bgfx::setTexture(kHeldStage + 1, m_state->heldU, handle, texture.heldSampler(true, false));
            bgfx::setTexture(kHeldStage + 2, m_state->heldV, handle, texture.heldSampler(false, true));
        }
        bgfx::setUniform(m_state->color, color.data());
        bgfx::setUniform(m_state->uvOffset, uvOffset.data());
        bgfx::setState(state);
        const bool waves =
            water && state == kFaces && options.lighting.enabled && options.lighting.daylight.on;
        render::submit(into, waves ? m_state->waves : m_state->program);
        ++m_state->drawnCalls;
    };

    const bool modern = options.lighting.enabled && options.lighting.modern && bgfx::isValid(surfaceDetail());
    for (const auto& batch : m_state->batches) {
        // The water does not mirror itself.
        if ((options.reflection && batch.water) || (batch.modernOnly && !modern)) {
            continue;
        }
        std::array<float, 4> uvOffset = batch.water ? waterOffset : kNoOffset;
        uvOffset[2] = batch.terrain ? kTerrainPush : 0.0f;
        if (options.textured) {
            const auto& frame = batch.frameAt(options.seconds);
            const bool split = modern && (frame.footing || frame.alternate);
            const auto indices =
                split && bgfx::isValid(batch.finishIndices) ? batch.finishIndices : batch.indices;
            const auto drawRange = [&](u32 first, u32 count, const SharedFinish& layer) {
                const auto& surface = layer ? layer->material : frame.material;
                const bool material = modern && surface.valid();
                const bool authored = modern && layer && layer->facade.valid();
                auto faceOffset = uvOffset;
                const auto* gravel =
                    material && batch.terrain
                        ? (authored && layer == frame.alternate ? frame.base.get() : frame.verge.get())
                        : nullptr;
                // Authored ground has its own stones. Do not stamp a
                // second procedural paving pattern over them (w 3).
                faceOffset[3] = batch.bottom.valid() ? 1.0f
                                : modern && options.lighting.room.active && batch.roomSurface > 0
                                    ? batch.roomSurface
                                : !material                 ? 0.0f
                                : gravel                    ? (frame.verge ? 6.0f : 5.0f)
                                : batch.terrain && authored ? 3.0f
                                : authored                  ? layer->surface
                                                            : batch.materialSurface;
                m_state->lighting.setRoomWeather(options.lighting.room, faceOffset[3]);
                bgfx::setVertexBuffer(0, batch.vertices);
                bgfx::setIndexBuffer(indices, first, count);
                if (batch.bottom.valid() || material) {
                    const auto& map = batch.bottom.valid() ? batch.bottom : surface;
                    bgfx::setTexture(kMaterialStage, m_state->material, bgfx::TextureHandle{map.handle()});
                }
                submit(kFaces, authored && layer == frame.base ? frame.tint : kWhite,
                       authored ? layer->facade : frame.picture(), faceOffset, batch.water, batch.terrain,
                       gravel, material && batch.outcrops);
                m_state->drawnTriangles += count / 3;
            };
            // The partition is confined to a single outdoor sector. Lines
            // and depth passes still consume the complete mesh just once.
            for (const auto& run : visibleRuns(batch.sectors, sectors, false)) {
                const u32 stone = split ? batch.footings : 0;
                const u32 alternate = split ? batch.alternate : 0;
                const u32 primary = run.count - stone - alternate;
                if (primary) {
                    drawRange(run.first, primary, frame.base);
                }
                if (stone) {
                    drawRange(run.first + primary, stone, frame.footing ? frame.footing : frame.base);
                }
                if (alternate) {
                    drawRange(run.first + primary + stone, alternate,
                              frame.alternate ? frame.alternate : frame.base);
                }
            }
        }
        if (options.wireframe && !batch.modernOnly) {
            for (const auto& run : visibleRuns(batch.sectors, sectors, true)) {
                bgfx::setVertexBuffer(0, batch.vertices);
                bgfx::setIndexBuffer(batch.lines, run.first, run.count);
                submit(kLines, kWireColor, m_state->white, uvOffset);
            }
        }
    }
    // After all of the ground and before the grass and the people on it. The
    // triangles are not counted, for they belong to no face of the map.
    const auto& contact = m_state->contact;
    if (modern && options.textured && !options.reflection && bgfx::isValid(contact.vertices) &&
        (contact.indoors || options.lighting.daylight.on)) {
        contact.draw(into, options.lighting);
        ++m_state->drawnCalls;
    }
    if (options.invisible && m_state->invisibleVertices > 0) {
        bgfx::setVertexBuffer(0, m_state->invisible, 0, m_state->invisibleVertices);
        submit(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_ALPHA, kInvisibleColor,
               m_state->white, kNoOffset);
    }
    if (options.portals && m_state->portalVertices > 0) {
        bgfx::setVertexBuffer(0, m_state->portals, 0, m_state->portalVertices);
        submit((kLines & ~BGFX_STATE_DEPTH_TEST_MASK) | BGFX_STATE_DEPTH_TEST_ALWAYS, kPortalColor,
               m_state->white, kNoOffset);
    }
}

void IndoorScene::drawShadows(const ShadowMap& shadows,
                              const std::array<ShadowCascade, kShadowCascades>& cascades, double seconds,
                              bool modern) const {
    for (const auto& batch : m_state->batches) {
        // The sea and the rivers lie flat at the bottom: nothing below to shade.
        if (batch.water || (batch.modernOnly && !modern)) {
            continue;
        }
        const auto& frame = batch.frameAt(seconds);
        const u16 texture = frame.picture().handle();
        const auto coverage = shadowCoverage(cascades, batch.centre, batch.radius);
        for (std::size_t cascade = 0; cascade < kShadowCascades; ++cascade) {
            if (!coverage[cascade])
                continue;
            bgfx::setVertexBuffer(0, batch.vertices);
            bgfx::setIndexBuffer(batch.indices);
            if (frame.opaqueShadow)
                shadows.submitOpaque(cascade, texture);
            else
                shadows.submit(cascade, texture);
        }
    }
}

u64 IndoorScene::serial() const {
    return m_state->serial;
}

u64 IndoorScene::version() const {
    return m_state->version;
}

void IndoorScene::drawRoomShadows(const ShadowMap& shadows, double seconds) const {
    if (const auto& room = m_state->room; room.valid()) {
        for (const auto& run : {room.room, room.iris}) {
            if (run.count == 0)
                continue;
            bgfx::setVertexBuffer(0, room.vertices);
            bgfx::setIndexBuffer(room.indices, run.first, run.count);
            shadows.submitOpaque(0, m_state->white.handle());
        }
        return;
    }
    for (const auto& batch : m_state->batches) {
        if (batch.water || batch.modernOnly || batch.roomSurface == LightingUniforms::kRoomGlass)
            continue;
        const auto& frame = batch.frameAt(seconds);
        bgfx::setVertexBuffer(0, batch.vertices);
        bgfx::setIndexBuffer(batch.indices);
        if (frame.opaqueShadow)
            shadows.submitOpaque(0, frame.picture().handle());
        else
            shadows.submit(0, frame.picture().handle());
    }
}

void IndoorScene::gatherFireCasters(const FireShadows& shadows, double seconds,
                                    std::span<const std::vector<bool>> near, bool modern,
                                    std::span<FireCasters> casters) const {
    const auto& state = *m_state;
    std::vector<u8> seen;
    for (std::size_t fire = 0; fire < std::min({shadows.count(), near.size(), casters.size()}); ++fire) {
        if (state.room.valid()) {
            casters[fire].add(kAllFireSides, state.version);
        }
        for (const auto& batch : state.batches) {
            if (!state.castsAlone(batch, modern)) {
                continue;
            }
            sidesOf(batch.parts, shadows.light(fire), seen);
            const u64 stamp = batch.stamp(seconds);
            for (std::size_t i = 0; i < batch.parts.size(); ++i) {
                const auto sector = batch.sectors[i].sector;
                if (seen[i] != 0 && flagged(near[fire], sector)) {
                    casters[fire].add(seen[i], stirred(stamp, sector));
                }
            }
        }
    }
}

void IndoorScene::drawFireShadows(const FireShadows& shadows, double seconds,
                                  std::span<const std::vector<bool>> near, bool modern) const {
    const auto& state = *m_state;
    std::vector<u8> seen;
    for (std::size_t fire = 0; fire < std::min(shadows.count(), near.size()); ++fire) {
        if (!anyDue(shadows, fire)) {
            continue;
        }
        const auto draw = [&](std::span<const CasterCell> cells, auto vertices, auto indices, u16 texture) {
            for (std::size_t side = 0; side < kFireShadowSides; ++side) {
                if (!shadows.due(fire, side)) {
                    continue;
                }
                for (const auto& run : casterRuns(cells, seen, side)) {
                    bgfx::setVertexBuffer(0, vertices);
                    bgfx::setIndexBuffer(indices, run.first, run.count);
                    shadows.submit(fire, side, texture);
                }
            }
        };
        if (const auto& room = state.room; room.valid()) {
            sidesOf(room.cells, shadows.light(fire), seen);
            draw(room.cells, room.vertices, room.indices, state.white.handle());
        }
        for (const auto& batch : state.batches) {
            if (!state.castsAlone(batch, modern)) {
                continue;
            }
            sidesOf(batch.parts, shadows.light(fire), seen);
            for (std::size_t i = 0; i < batch.parts.size(); ++i) {
                if (!flagged(near[fire], batch.sectors[i].sector)) {
                    seen[i] = 0;
                }
            }
            draw(batch.parts, batch.vertices, batch.indices, batch.frameAt(seconds).picture().handle());
        }
    }
}

void IndoorScene::reachFires(const assets::WorldMesh& mesh, std::span<const FireReach> fires) {
    auto& state = *m_state;
    for (const auto& set : state.reach) {
        for (const auto& part : set) {
            bgfx::destroy(part.indices);
        }
    }
    state.reach.assign(fires.size(), {});
    for (std::size_t s = 0; s < fires.size(); ++s) {
        const Vec3 centre = fires[s].at;
        const float radius = fires[s].radius;
        const float sway = fires[s].sway;
        if (radius <= 0.0f) {
            continue;
        }
        for (std::size_t b = 0; b < state.batches.size(); ++b) {
            const auto& gpu = state.batches[b];
            if (gpu.water || gpu.source >= mesh.batches.size()) {
                continue;
            }
            const auto& batch = mesh.batches[gpu.source];
            std::array<std::vector<u32>, kFireShadowSides> seen;
            for (std::size_t t = 0; t + 2 < batch.indices.size(); t += 3) {
                Vec3 low(std::numeric_limits<float>::max());
                Vec3 high(std::numeric_limits<float>::lowest());
                for (std::size_t k = 0; k < 3; ++k) {
                    const auto& v = batch.vertices[batch.indices[t + k]];
                    low = glm::min(low, Vec3(v.x, v.y, v.z));
                    high = glm::max(high, Vec3(v.x, v.y, v.z));
                }
                // From wherever the flame may sway to.
                const u8 sides = fireShadowSides(low - centre - sway, high - centre + sway, radius);
                for (std::size_t side = 0; side < kFireShadowSides; ++side) {
                    for (std::size_t k = 0; ((sides >> side) & 1u) != 0 && k < 3; ++k) {
                        seen[side].push_back(batch.indices[t + k]);
                    }
                }
            }
            State::Reach part{.batch = b};
            std::vector<u32> indices;
            for (std::size_t side = 0; side < kFireShadowSides; ++side) {
                part.runs[side] = {.first = static_cast<u32>(indices.size()),
                                   .count = static_cast<u32>(seen[side].size())};
                if (!seen[side].empty()) {
                    part.sides = static_cast<u8>(part.sides | (1u << side));
                }
                indices.insert(indices.end(), seen[side].begin(), seen[side].end());
            }
            if (!indices.empty()) {
                part.indices = indexBuffer(indices);
                state.reach[s].push_back(part);
            }
        }
    }
    state.reached = true;
}

bool IndoorScene::reachesFires() const {
    return m_state->reached;
}

void IndoorScene::gatherFireReach(const FireShadows& shadows, double seconds,
                                  std::span<const std::size_t> reach, bool modern,
                                  std::span<FireCasters> casters) const {
    const auto& state = *m_state;
    for (std::size_t fire = 0; fire < std::min({shadows.count(), reach.size(), casters.size()}); ++fire) {
        if (reach[fire] >= state.reach.size()) {
            continue;
        }
        for (const auto& part : state.reach[reach[fire]]) {
            const auto& batch = state.batches[part.batch];
            if (!batch.modernOnly || modern) {
                casters[fire].add(part.sides, batch.stamp(seconds));
            }
        }
    }
}

void IndoorScene::drawFireReach(const FireShadows& shadows, double seconds,
                                std::span<const std::size_t> reach, bool modern) const {
    const auto& state = *m_state;
    for (std::size_t fire = 0; fire < std::min(shadows.count(), reach.size()); ++fire) {
        if (reach[fire] >= state.reach.size() || !anyDue(shadows, fire)) {
            continue;
        }
        for (const auto& part : state.reach[reach[fire]]) {
            const auto& batch = state.batches[part.batch];
            if (batch.modernOnly && !modern) {
                continue;
            }
            const Texture& texture = batch.frameAt(seconds).picture();
            for (std::size_t side = 0; side < kFireShadowSides; ++side) {
                const auto& run = part.runs[side];
                if (run.count == 0 || !shadows.due(fire, side)) {
                    continue;
                }
                bgfx::setVertexBuffer(0, batch.vertices);
                bgfx::setIndexBuffer(part.indices, run.first, run.count);
                shadows.submit(fire, side, texture.handle());
            }
        }
    }
}

bool IndoorScene::paved(Vec2 at) const {
    return m_state->paving.contains(at);
}

std::size_t IndoorScene::batchCount() const {
    return m_state->batches.size();
}

std::size_t IndoorScene::materialCount() const {
    std::size_t total = 0;
    for (const auto& batch : m_state->batches) {
        for (const auto& frame : batch.frames) {
            total += frame.material.valid();
            for (const auto* layer : {frame.base.get(), frame.footing.get(), frame.alternate.get()})
                total += layer && layer->material.valid();
        }
    }
    return total;
}

std::size_t IndoorScene::triangleCount() const {
    std::size_t total = 0;
    for (const auto& batch : m_state->batches) {
        total += batch.triangles;
    }
    return total;
}

std::size_t IndoorScene::drawnCalls() const {
    return m_state->drawnCalls;
}

std::size_t IndoorScene::drawnTriangles() const {
    return m_state->drawnTriangles;
}

} // namespace mm6r::render
