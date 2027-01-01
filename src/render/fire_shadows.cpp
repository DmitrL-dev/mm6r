#include "mm6r/render/fire_shadows.h"

#include "mm6r/core/log.h"
#include "mm6r/shaders/fireshadow.h"
#include "mm6r/shaders/skin.h"

#include <bgfx/bgfx.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

namespace {

constexpr int kAtlasWidth = FireShadows::kSide * static_cast<int>(kFireShadowSides);
constexpr int kAtlasHeight = FireShadows::kSide * static_cast<int>(kShadowedFires);
// Nearer than this nothing casts (the fire's own flame stands there).
constexpr float kNear = 6.0f;
// The pixels more each side sees at each edge (fireShadowSideAngle).
constexpr float kMargin = 8.0f;
// How far a side sees: 1 over the tangent of half its angle.
constexpr float kFocal = 1.0f / (1.0f + (2.0f * kMargin / static_cast<float>(FireShadows::kSide)));

// The smallest depth format the GPU can draw into and sample. What is kept is
// an even share of the fire's reach, not a depth in perspective: 16 bits tell
// a fiftieth of a unit apart over the longest reach there is, far below the
// unit by which a point is moved off its face. The atlas takes 50 MB so, and
// twice that in any of the others.
bgfx::TextureFormat::Enum depthFormat() {
    const auto* caps = bgfx::getCaps();
    constexpr u16 kNeeds = BGFX_CAPS_FORMAT_TEXTURE_2D | BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER;
    for (const auto format :
         {bgfx::TextureFormat::D16, bgfx::TextureFormat::D24, bgfx::TextureFormat::D32F}) {
        if ((caps->formats[format] & kNeeds) == kNeeds) {
            return format;
        }
    }
    return bgfx::TextureFormat::Count;
}

// Each side's way and its up: +x, -x, +y, -y, +z, -z.
struct Side {
    Vec3 forward;
    Vec3 up;
};
constexpr std::array<Side, kFireShadowSides> kSides{{
    {.forward = {1.0f, 0.0f, 0.0f}, .up = {0.0f, 0.0f, 1.0f}},
    {.forward = {-1.0f, 0.0f, 0.0f}, .up = {0.0f, 0.0f, 1.0f}},
    {.forward = {0.0f, 1.0f, 0.0f}, .up = {0.0f, 0.0f, 1.0f}},
    {.forward = {0.0f, -1.0f, 0.0f}, .up = {0.0f, 0.0f, 1.0f}},
    {.forward = {0.0f, 0.0f, 1.0f}, .up = {1.0f, 0.0f, 0.0f}},
    {.forward = {0.0f, 0.0f, -1.0f}, .up = {1.0f, 0.0f, 0.0f}},
}};

} // namespace

float fireShadowSideAngle() {
    return 2.0f * std::atan(1.0f / kFocal);
}

u8 fireShadowSides(Vec3 low, Vec3 high, float reach) {
    // How near the box comes to the fire along each axis.
    const Vec3 nearest = glm::max(glm::max(low, -high), Vec3(0.0f));
    if (glm::dot(nearest, nearest) > reach * reach) {
        return 0;
    }
    u32 sides = 0;
    for (int axis = 0; axis < 3; ++axis) {
        const float beside = std::max(nearest[(axis + 1) % 3], nearest[(axis + 2) % 3]);
        // Where the box reaches farthest along the side's way, the side sees
        // the most across it.
        if (high[axis] > 0.0f && beside * kFocal <= high[axis]) {
            sides |= 1u << static_cast<u32>(2 * axis);
        }
        if (low[axis] < 0.0f && beside * kFocal <= -low[axis]) {
            sides |= 1u << static_cast<u32>((2 * axis) + 1);
        }
    }
    return static_cast<u8>(sides);
}

void FireCasters::add(u8 sides, u64 place, u64 pose) {
    for (std::size_t side = 0; side < kFireShadowSides; ++side) {
        if (((sides >> side) & 1u) != 0) {
            placed[side] += stirred(0, place);
            posed[side] += pose == 0 ? 0 : stirred(place, pose);
        }
    }
}

void FireShadowPlan::forget() {
    m_rows.fill({});
    m_due.fill(0);
    m_count = 0;
}

void FireShadowPlan::settle(std::span<assets::FireLight> lights, u64 world) {
    if (world != m_world) {
        forget();
        m_world = world;
    }
    ++m_frame;
    m_count = std::min(lights.size(), kShadowedFires);
    m_due.fill(0);
    constexpr std::size_t kNone = kShadowedFires;
    m_rowOf.fill(kNone);
    for (std::size_t fire = 0; fire < m_count; ++fire) {
        if (lights[fire].id == 0) {
            continue;
        }
        const auto row = std::ranges::find_if(
            m_rows, [&](const Row& r) { return r.held && r.id == lights[fire].id && r.used != m_frame; });
        if (row != m_rows.end()) {
            row->used = m_frame;
            m_rowOf[fire] = static_cast<std::size_t>(row - m_rows.begin());
        }
    }
    // The others take the rows that will be missed the least: an empty one,
    // that of a passing fireball, that of the fire left behind longest ago.
    const auto missed = [this](const Row& r) {
        return r.used == m_frame || (r.held && r.id != 0) ? r.used : 0;
    };
    for (std::size_t fire = 0; fire < m_count; ++fire) {
        if (m_rowOf[fire] != kNone) {
            continue;
        }
        const auto row = std::ranges::min_element(m_rows, {}, missed);
        *row = {.id = lights[fire].id, .used = m_frame};
        m_rowOf[fire] = static_cast<std::size_t>(row - m_rows.begin());
    }

    std::array<std::size_t, kShadowedFires> swaying{};
    std::size_t astray = 0;
    const auto take = [&](std::size_t fire) {
        auto& row = m_rows[m_rowOf[fire]];
        row.position = lights[fire].position;
        row.radius = lights[fire].radius;
        row.drawn = m_frame;
        row.held = false; // until mark
        m_due[fire] = kAllFireSides;
    };
    for (std::size_t fire = 0; fire < m_count; ++fire) {
        const auto& row = m_rows[m_rowOf[fire]];
        const float strayed = glm::length(lights[fire].position - row.position);
        const bool other = std::abs(lights[fire].radius - row.radius) > 0.05f * row.radius;
        if (!row.held || other || strayed > kJump) {
            take(fire);
        } else if (strayed > kSway) {
            swaying[astray++] = fire;
        }
    }
    // Those that have waited longest go first, of these the nearest.
    const auto waiting = std::span(swaying).first(astray);
    std::ranges::stable_sort(waiting, {}, [this](std::size_t fire) { return m_rows[m_rowOf[fire]].drawn; });
    for (const auto fire : waiting.first(std::min(astray, kSwaying))) {
        take(fire);
    }
    for (std::size_t fire = 0; fire < m_count; ++fire) {
        const auto& row = m_rows[m_rowOf[fire]];
        lights[fire].position = row.position;
        lights[fire].radius = row.radius;
    }
}

void FireShadowPlan::mark(std::span<const FireCasters> casters) {
    for (std::size_t fire = 0; fire < m_count; ++fire) {
        auto& row = m_rows[m_rowOf[fire]];
        const auto now = fire < casters.size() ? casters[fire] : FireCasters{};
        const bool turn = (m_frame + m_rowOf[fire]) % kPoseRest == 0;
        for (std::size_t side = 0; side < kFireShadowSides; ++side) {
            if (now.placed[side] != row.casters.placed[side] ||
                (turn && now.posed[side] != row.casters.posed[side])) {
                m_due[fire] = static_cast<u8>(m_due[fire] | (1u << side));
            }
            if (due(fire, side)) {
                row.casters.placed[side] = now.placed[side];
                row.casters.posed[side] = now.posed[side];
            }
        }
        row.held = true;
    }
}

std::size_t FireShadowPlan::dueSides() const {
    std::size_t sides = 0;
    for (std::size_t fire = 0; fire < m_count; ++fire) {
        sides += static_cast<std::size_t>(std::popcount(m_due[fire]));
    }
    return sides;
}

FireShadowPlace fireShadowPlace(std::size_t row, Vec3 seen, bool fromBottom) {
    const Vec3 size = glm::abs(seen);
    std::size_t side = 0;
    if (size.x >= size.y && size.x >= size.z) {
        side = seen.x >= 0.0f ? 0 : 1;
    } else if (size.y >= size.z) {
        side = seen.y >= 0.0f ? 2 : 3;
    } else {
        side = seen.z >= 0.0f ? 4 : 5;
    }
    // The point across, up and along the side's way, as its view (the way
    // and the up of kSides) sees it.
    constexpr std::array<std::array<float, 9>, kFireShadowSides> kAxes{{
        {0, -1, 0, 0, 0, 1, 1, 0, 0},
        {0, 1, 0, 0, 0, 1, -1, 0, 0},
        {1, 0, 0, 0, 0, 1, 0, 1, 0},
        {-1, 0, 0, 0, 0, 1, 0, -1, 0},
        {0, 1, 0, 1, 0, 0, 0, 0, 1},
        {0, -1, 0, 1, 0, 0, 0, 0, -1},
    }};
    const auto& axes = kAxes[side];
    const float across = (axes[0] * seen.x) + (axes[1] * seen.y) + (axes[2] * seen.z);
    const float up = (axes[3] * seen.x) + (axes[4] * seen.y) + (axes[5] * seen.z);
    const float along = (axes[6] * seen.x) + (axes[7] * seen.y) + (axes[8] * seen.z);
    const float top = static_cast<float>(fromBottom ? kShadowedFires - 1 - row : row);
    const float flip = fromBottom ? 1.0f : -1.0f;
    return {.side = side,
            .at = {(static_cast<float>(side) + 0.5f + (0.5f * kFocal * across / along)) /
                       static_cast<float>(kFireShadowSides),
                   (top + 0.5f + (0.5f * flip * kFocal * up / along)) / static_cast<float>(kShadowedFires)}};
}

struct FireShadows::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle skin = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle at = BGFX_INVALID_HANDLE; // u_fireShadowAt
    bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle frame = BGFX_INVALID_HANDLE;
    std::vector<assets::FireLight> lights;
    FireShadowPlan plan;
    FireShadowLook look;
    FireShadowWork work;
};

FireShadows::FireShadows(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<FireShadows>> FireShadows::create() {
    if ((bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_COMPARE_LEQUAL) == 0) {
        return core::makeError("the GPU cannot compare depths in a shader", "fire shadows");
    }
    const auto format = depthFormat();
    if (format == bgfx::TextureFormat::Count) {
        return core::makeError("no depth format to draw into and sample", "fire shadows");
    }
    auto program = loadProgram(shaders::kShader_vs_fireshadow, shaders::kShader_fs_fireshadow);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    auto skin = loadProgram(shaders::kShader_vs_skin_fire, shaders::kShader_fs_fireshadow);
    if (skin) {
        state->skin = skin.value();
    } else {
        core::logger("render")->warn("Skipping skinned fire shadows: {} ({})", skin.error().message,
                                     skin.error().context);
    }
    state->program = program.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->at = bgfx::createUniform("u_fireShadowAt", bgfx::UniformType::Vec4);
    constexpr u64 kFlags = BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL | BGFX_SAMPLER_U_CLAMP |
                           BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP;
    state->texture = bgfx::createTexture2D(kAtlasWidth, kAtlasHeight, false, 1, format, kFlags);
    state->frame = bgfx::createFrameBuffer(1, &state->texture, false);
    state->look.texture = state->texture.idx;
    state->look.texelShare = 1.0f / static_cast<float>(kAtlasWidth);
    state->look.focal = kFocal;
    state->look.fromBottom = bgfx::getCaps()->originBottomLeft;
    return std::unique_ptr<FireShadows>(new FireShadows(std::move(state)));
}

core::Result<std::shared_ptr<FireShadows>> FireShadows::shared() {
    static thread_local std::weak_ptr<FireShadows> recent;
    if (auto live = recent.lock()) {
        return live;
    }
    auto fresh = create();
    if (!fresh) {
        return fresh.error();
    }
    std::shared_ptr<FireShadows> shadows = std::move(fresh).value();
    recent = shadows;
    return shadows;
}

FireShadows::~FireShadows() {
    bgfx::destroy(m_state->frame);
    bgfx::destroy(m_state->texture);
    bgfx::destroy(m_state->at);
    bgfx::destroy(m_state->sampler);
    if (bgfx::isValid(m_state->skin))
        bgfx::destroy(m_state->skin);
    bgfx::destroy(m_state->program);
}

void FireShadows::settle(std::span<assets::FireLight> lights, u64 world) {
    auto& plan = m_state->plan;
    plan.settle(lights, world);
    const auto taken = lights.first(plan.count());
    m_state->lights.assign(taken.begin(), taken.end());
    m_state->look.count = plan.count();
    for (std::size_t fire = 0; fire < plan.count(); ++fire) {
        m_state->look.rows[fire] = static_cast<u8>(plan.row(fire));
    }
}

void FireShadows::forget() {
    m_state->plan.forget();
}

void FireShadows::begin(std::span<const FireCasters> casters) {
    const auto* caps = bgfx::getCaps();
    auto& plan = m_state->plan;
    plan.mark(casters);
    m_state->work = {.sides = plan.dueSides()};
    const float angle = fireShadowSideAngle();
    for (std::size_t fire = 0; fire < plan.count(); ++fire) {
        const auto& light = m_state->lights[fire];
        const float far = fireShadowReach(light.radius);
        const glm::mat4 projection = caps->homogeneousDepth ? glm::perspectiveRH_NO(angle, 1.0f, kNear, far)
                                                            : glm::perspectiveRH_ZO(angle, 1.0f, kNear, far);
        for (std::size_t side = 0; side < kFireShadowSides; ++side) {
            // A view nobody touches is not run, so its square stays as it is.
            if (!plan.due(fire, side)) {
                continue;
            }
            const std::size_t row = plan.row(fire);
            const auto view =
                static_cast<bgfx::ViewId>(kFirstFireShadowView + (row * kFireShadowSides) + side);
            const glm::mat4 eye =
                glm::lookAtRH(light.position, light.position + kSides[side].forward, kSides[side].up);
            const auto x = static_cast<u16>(static_cast<int>(side) * kSide);
            const auto y = static_cast<u16>(static_cast<int>(row) * kSide);
            bgfx::setViewName(view, "fire shadow");
            bgfx::setViewFrameBuffer(view, m_state->frame);
            bgfx::setViewRect(view, x, y, kSide, kSide);
            bgfx::setViewClear(view, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
            bgfx::setViewTransform(view, glm::value_ptr(eye), glm::value_ptr(projection));
            bgfx::touch(view);
        }
    }
}

std::size_t FireShadows::count() const {
    return m_state->plan.count();
}

bool FireShadows::due(std::size_t fire, std::size_t side) const {
    return m_state->plan.due(fire, side);
}

FireShadowWork FireShadows::work() const {
    return m_state->work;
}

const assets::FireLight& FireShadows::light(std::size_t fire) const {
    return m_state->lights[fire];
}

void FireShadows::submit(std::size_t fire, std::size_t side, u16 texture, bool skinned) const {
    if (skinned && !bgfx::isValid(m_state->skin)) {
        bgfx::discard();
        return;
    }
    const auto& light = m_state->lights[fire];
    const std::array<float, 4> at{light.position.x, light.position.y, light.position.z,
                                  fireShadowReach(light.radius)};
    bgfx::setUniform(m_state->at, at.data());
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{texture});
    bgfx::setState(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    const std::size_t row = m_state->plan.row(fire);
    render::submit(static_cast<bgfx::ViewId>(kFirstFireShadowView + (row * kFireShadowSides) + side),
                   skinned ? m_state->skin : m_state->program);
    ++m_state->work.draws;
}

FireShadowLook FireShadows::look() const {
    return m_state->look;
}

} // namespace mm6r::render
