// Haircuts of the anatomical head. Included by actor_face.cpp inside its
// unnamed namespace, ahead of actor_head.inc.
//
// A cut has an outline on the scalp, a depth above it and the way it is combed.
// The outline is a soft density. One field tints the roots on the skin, sinks
// the edge of the hair into it and thins the hair towards the temples, so that
// no style can end in a rim. A closed sheet of hair follows the comb. Separate
// locks with gaps between their strands lie on it in the same direction.

float fraction(float x) {
    return x - std::floor(x);
}

Vec3 smoothNormal(Vec3 n) {
    const float length = glm::length(n);
    return length > 1e-9f ? n / length : Vec3(0, 0, 1);
}

// The distance to the scalp from a point inside the skull, by direction. The
// ears are left out, so hair can pass behind them.
struct SkullMap {
    static constexpr float kAxis = -4; // vertical axis of the unwrapped skin
    static constexpr Vec3 kCentre{kAxis, 0, 925};
    static constexpr int kTurns = 96, kTiers = 64;
    static constexpr float kLowest = -1.2f; // elevation of the first tier

    std::vector<float> radius{};

    float at(Vec3 d) const {
        const float length = std::max(.001f, glm::length(d));
        const float u = (std::atan2(d.y, d.x) / (2 * kPi) + .5f) * kTurns - .5f + kTurns;
        const float tier = (std::asin(std::clamp(d.z / length, -1.f, 1.f)) - kLowest) / (.5f * kPi - kLowest);
        const float v = std::clamp(tier * kTiers - .5f, 0.f, kTiers - 1.001f);
        const int i = static_cast<int>(u), j = static_cast<int>(v);
        const auto cell = [&](int x, int y) {
            return radius[static_cast<std::size_t>(y * kTurns + x % kTurns)];
        };
        const float f = u - static_cast<float>(i);
        const float low = glm::mix(cell(i, j), cell(i + 1, j), f);
        const float high = glm::mix(cell(i, j + 1), cell(i + 1, j + 1), f);
        return glm::mix(low, high, v - static_cast<float>(j));
    }
    Vec3 point(Vec3 d, float lift) const { return kCentre + d * (at(d) + lift); }

    // The way the skin faces at a direction below the crown.
    Vec3 facing(Vec3 d) const {
        const Vec3 beside = .05f * smoothNormal({-d.y, d.x, 0}), above = glm::cross(d, beside);
        const auto moved = [&](Vec3 step) { return point(smoothNormal(d + step), 0); };
        return smoothNormal(glm::cross(moved(beside) - moved(-beside), moved(above) - moved(-above)));
    }
};

// The cheek follows the jaw. So do the whiskers on it.
float cheekShare(Vec3 p) {
    return ramp(889, 861, p.z) * ramp(13, 42, p.x);
}

struct Haircut {
    // Short cuts of men, then the long ones, then those of women.
    enum class Cut : u8 {
        Covered,
        Tousled,
        Swept,
        Cropped,
        Receding,
        Shaved,
        Mane,
        Crown,
        Bob,
        Loose,
        Knot,
        Braid
    };
    // Height of the hairline over the nose and its rise at the corners, the
    // angle of the temple, the lower ends of the sideburn and of the nape.
    struct Outline {
        float top, corner, temple, burn, nape;
    };
    struct Depth {
        float crown, brow, side, back, rough;
    };
    // What a strip is cut from: a lock of hair or a tuft of beard. Nothing is
    // thinner. Hairs finer than a pixel break up into dashes.
    enum class Kind : u8 { Full, Beard };

    // The hair panel of the atlas, in units of a 512 texel sheet. Combed hair
    // with ragged ends, the same hair in the shade of the mass, then a row of
    // cells with one lock each. V runs from the free ends down to the roots.
    static constexpr float kPanelTop = 68, kPanelHeight = 86;
    static constexpr float kCombed = 44, kCombedWidth = 124;
    static constexpr float kShaded = 172, kShadedWidth = 114;
    static constexpr float kCellStart = 290, kCellWidth = 18.5f, kCellHalf = 8.3f;
    static constexpr u32 kFullCells = 9, kCells = 12;

    static constexpr int kColumns = 240, kRows = 152;
    static constexpr float kFloor = 838;                // height of the first row of the density
    static constexpr int kLockRows = 7, kLongRows = 13; // of a short lock and of the longest
    static constexpr int kSectors = 96;                 // of a sheet around the whole head

    const Face& face;
    const SkullMap& skull;
    Vec2 ear, earSpan;
    u32 id;
    Cut cut;
    bool coily;
    float sign = 1, phase = 0, part = 0, hem = 860;
    Outline outline{};
    Depth volume{};
    std::array<Vec2, 14> brim{};
    std::vector<float> density{};

    Haircut(const Face& f, const SkullMap& map, Vec2 auricle, Vec2 span, u32 variant, u32 column, bool hat)
        : face(f), skull(map), ear(auricle), earSpan(span), id(variant),
          cut(hat ? Cut::Covered : choose(f.gown, column == 2, variant)), coily(column == 3) {
        sign = chance(0, 1) < .5f ? -1.f : 1.f;
        phase = 2 * kPi * chance(0, 2);
        outline = face.gown ? Outline{948, 1.5f, .83f, 908, 872} : Outline{951, 4, .80f, 899, 868};
        const float middle = chance(0, 5), reach = chance(0, 6);
        switch (cut) {
        case Cut::Covered:
            volume = {1.1f, 1, 1, 1.1f, 0};
            break;
        case Cut::Tousled:
            // Tight curls stand out evenly all round the head.
            volume = coily ? Depth{9, 8.4f, 6.6f, 7.6f, 1.1f} : Depth{8.2f, 7.6f, 5, 6.2f, 1.4f};
            break;
        case Cut::Swept:
            volume = {5.6f, 7.4f, 3, 4.6f, .7f};
            outline.corner += 1.5f;
            break;
        case Cut::Cropped:
            volume = {4.6f, 5.4f, 1.5f, 2.2f, .5f};
            outline.burn += 3;
            break;
        case Cut::Receding:
            volume = {3, 2.4f, 2.8f, 3.4f, .5f};
            outline.temple = .89f;
            outline.corner += 5;
            break;
        case Cut::Shaved:
            break;
        case Cut::Mane:
            volume = {4.8f, 4.4f, 4.2f, 6, .8f};
            part = middle < .4f ? 0 : 12 * sign;
            hem = 838 + 10 * reach;
            break;
        case Cut::Crown:
            volume = {3.6f, 3.2f, 2.8f, 3.4f, .4f};
            break;
        case Cut::Bob:
            volume = {5.8f, 5, 5.4f, 6.2f, .5f};
            part = middle < .3f ? 0 : 11 * sign;
            hem = 860 + 6 * reach;
            break;
        case Cut::Loose:
            volume = {5.6f, 4.6f, 5.2f, 6.4f, .8f};
            part = middle < .4f ? 0 : 13 * sign;
            hem = 824 + 14 * reach;
            break;
        case Cut::Knot:
            volume = {3.6f, 3.4f, 2.8f, 3.6f, .4f};
            part = middle < .6f ? 0 : 9 * sign;
            break;
        case Cut::Braid:
            volume = {3.9f, 3.7f, 3, 3.8f, .5f};
            part = middle < .4f ? 0 : 10 * sign;
            break;
        }
        outline.top += 3 * chance(0, 3) - 1.5f;
        outline.corner += 2.4f * chance(0, 4) - 1.2f;
        drawBrim();
        sow();
    }

    static Cut choose(bool gown, bool elder, u32 variant) {
        if (gown)
            return static_cast<Cut>(static_cast<u32>(Cut::Crown) + variant / 11 % 5);
        if (!elder)
            return static_cast<Cut>(static_cast<u32>(Cut::Tousled) + variant / 13 % 6);
        constexpr std::array<Cut, 3> old{Cut::Swept, Cut::Receding, Cut::Mane};
        return old[variant / 13 % 3];
    }

    float chance(u32 index, u32 kind) const {
        u32 h = (id ^ (index * 2654435761u)) + (kind + 1) * 2246822519u;
        h = (h ^ (h >> 15)) * 2654435761u;
        h ^= h >> 13;
        return static_cast<float>(h >> 8) / 16777216.f;
    }

    // Whether the hair is drawn away from the face all round.
    bool combedBack() const {
        return cut == Cut::Swept || cut == Cut::Crown || cut == Cut::Knot || cut == Cut::Braid;
    }

    // ---- Outline ----

    // The edge of the hair around the head, by angle from the nose. It rounds
    // the corner of the forehead, slants forward down the temple, leaves a
    // sideburn ahead of the ear and passes over and behind it.
    void drawBrim() {
        const float t = outline.temple, top = outline.top, burn = outline.burn;
        const float above = ear.y + earSpan.y + 1;
        const float behind = std::atan2(42.f, ear.x - earSpan.x - 1 - SkullMap::kAxis);
        const float peak = 2.6f * square(chance(0, 8));
        brim = {Vec2(0, top - peak),
                Vec2(.24f, top + .4f),
                Vec2(.45f, top + .85f * outline.corner),
                Vec2(t - .19f, top - 2 + .6f * outline.corner),
                Vec2(t - .10f, 940),
                Vec2(t - .02f, 931),
                Vec2(t + .045f, burn + 12),
                Vec2(.965f, burn),
                Vec2(1.09f, burn + .6f),
                Vec2(1.19f, above),
                Vec2(behind - .10f, above),
                Vec2(behind + .07f, ear.y + 2),
                Vec2(behind + .26f, ear.y - 20),
                Vec2(kPi, outline.nape)};
    }

    // A smooth curve through the brim. It never leaves the range of the two
    // points on either side, and is level over the nose and at the nape.
    float hairline(float turn) const {
        const float t = std::abs(turn);
        std::size_t i = 1;
        while (i + 1 < brim.size() && brim[i].x < t)
            ++i;
        const auto steep = [&](std::size_t k) {
            return (brim[k].y - brim[k - 1].y) / std::max(.01f, brim[k].x - brim[k - 1].x);
        };
        const auto slope = [&](std::size_t k) {
            if (k == 0 || k + 1 == brim.size())
                return 0.f;
            const float before = steep(k), after = steep(k + 1);
            return before * after <= 0 ? 0.f : 2 * before * after / (before + after);
        };
        const auto a = brim[i - 1], b = brim[i];
        const float span = std::max(.01f, b.x - a.x), f = std::clamp((t - a.x) / span, 0.f, 1.f);
        const float bend = (1 - f) * slope(i - 1) - f * slope(i);
        return glm::mix(a.y, b.y, ramp(0, 1, f)) + f * (1 - f) * span * bend;
    }

    static float columnAngle(int i) { return ((static_cast<float>(i) + .5f) / kColumns - .5f) * 2 * kPi; }

    // What a horseshoe of hair leaves of the crown: none of it, or all.
    static float horseshoe(float turn, float z) {
        const float high = std::min(1.f, (z - SkullMap::kCentre.z) / 58);
        const float across = 52 * std::sqrt(std::max(0.f, 1 - high * high));
        const Vec2 p(SkullMap::kAxis + across * std::cos(turn), across * std::sin(turn));
        const float bald = glm::length(Vec2((p.x - 10) / 50, p.y / 31));
        return glm::mix(1.f, ramp(.86f, 1.18f, bald), ramp(926, 938, z));
    }

    // Blur the outline over a finger's breadth. Single hairs start at
    // different heights, which the three waves stand for.
    void sow() {
        std::array<float, kColumns> edge{};
        for (int i = 0; i < kColumns; ++i) {
            const float a = columnAngle(i);
            const float uneven = .9f * std::sin(17 * a + phase) + .7f * std::sin(31 * a - phase);
            edge[static_cast<std::size_t>(i)] = hairline(a) + uneven + .5f * std::sin(53 * a);
        }
        density.resize(static_cast<std::size_t>(kColumns * kRows));
        for (int j = 0; j < kRows; ++j) {
            const float z = kFloor + static_cast<float>(j);
            for (int i = 0; i < kColumns; ++i) {
                float sum = 0;
                for (int k = kColumns - 2; k <= kColumns + 2; ++k)
                    sum += ramp(-3, 8, z - edge[static_cast<std::size_t>((i + k) % kColumns)]);
                const float left = cut == Cut::Receding ? horseshoe(columnAngle(i), z) : 1.f;
                density[static_cast<std::size_t>(j * kColumns + i)] = sum / 5 * left;
            }
        }
    }

    // How much of the scalp is covered at a point on it, from none to all.
    float cover(float turn, float z) const {
        const float u = fraction(.5f + turn / (2 * kPi)) * kColumns - .5f + kColumns;
        const float v = std::clamp(z - kFloor, 0.f, kRows - 1.001f);
        const int i = static_cast<int>(u), j = static_cast<int>(v);
        const auto cell = [&](int x, int y) {
            return density[static_cast<std::size_t>(y * kColumns + x % kColumns)];
        };
        const float f = u - static_cast<float>(i);
        const float low = glm::mix(cell(i, j), cell(i + 1, j), f);
        const float high = glm::mix(cell(i, j + 1), cell(i + 1, j + 1), f);
        return glm::mix(low, high, v - static_cast<float>(j));
    }
    float cover(Vec3 p) const { return cover(std::atan2(p.y, p.x - SkullMap::kAxis), p.z); }

    // ---- Depth ----

    static Vec3 direction(float turn, float elevation) {
        const float flat = std::cos(elevation);
        return {flat * std::cos(turn), flat * std::sin(turn), std::sin(elevation)};
    }

    // The elevation at which a meridian of the scalp reaches a height.
    float elevationAt(float turn, float height) const {
        float low = SkullMap::kLowest, high = 1.5f;
        for (int pass = 0; pass < 12; ++pass) {
            const float middle = .5f * (low + high);
            if (skull.point(direction(turn, middle), 0).z < height)
                low = middle;
            else
                high = middle;
        }
        return high;
    }

    // The hair above the scalp in one direction. It thins to nothing at the
    // outline, sinks along the parting and gathers in a few broad masses.
    float depth(Vec3 d) const {
        const auto p = skull.point(d, 0);
        const float thick = ramp(.25f, 1, cover(p));
        if (thick <= 0)
            return 0;
        const float turn = std::atan2(d.y, d.x), high = ramp(.12f, .78f, d.z);
        const float wall = glm::mix(volume.side, volume.back, ramp(-.10f, -.75f, d.x));
        const float top = glm::mix(volume.crown, volume.brow, ramp(-.15f, .70f, d.x));
        const float mass = .6f * std::sin(9 * turn + 5 * d.z + phase) + .4f * std::sin(17 * turn - 11 * d.z);
        float above = glm::mix(wall, top, high) + volume.rough * mass * ramp(1, .82f, d.z);
        if (cut >= Cut::Mane)
            above -= .42f * volume.crown * soft((p.y - part) / 5, 0) * ramp(-26, 0, p.x) * high;
        return thick * std::max(.5f, above);
    }

    // ---- Sheets ----

    static Vec2 panel(float x, float v) { return Vec2(x, kPanelTop + kPanelHeight * v) / 512.f; }

    // There and back across a part of the panel, which closes without a seam.
    static float mirrored(float u) { return 1 - std::abs(2 * fraction(u) - 1); }

    // Away from the head, and level below the middle of it. Long hair hangs.
    static Vec3 outwards(Vec3 p) {
        return smoothNormal({p.x - SkullMap::kAxis, p.y, std::max(0.f, p.z - SkullMap::kCentre.z)});
    }

    // Neighbouring locks catch the light together. Turn what was added last
    // to the chosen side and lean its normals towards those of the whole mass.
    static void evenLight(Actor& actor, std::size_t begin, float weight, float side = 1) {
        auto& mesh = actor.surface;
        const float scale = 1000 / actor.rig.height;
        for (auto i = begin; i < mesh.normals.size(); ++i) {
            const Vec3 out = side * outwards(mesh.positions[i] * scale);
            const Vec3 n = glm::dot(mesh.normals[i], out) < 0 ? -mesh.normals[i] : mesh.normals[i];
            mesh.normals[i] = smoothNormal(glm::mix(n, out, weight));
        }
    }

    // Directions just below the outline, where a sheet is still in the skin.
    std::array<Vec3, kSectors + 1> rims() const {
        std::array<Vec3, kSectors + 1> rim{};
        for (std::size_t k = 0; k < rim.size(); ++k) {
            const float a = (static_cast<float>(k) / kSectors - .5f) * 2 * kPi;
            rim[k] = direction(a, elevationAt(a, hairline(a) - 3));
        }
        return rim;
    }

    // The top of the hair. Wherever the scalp is bare it lies inside the head.
    Vec3 surface(Vec3 d) const {
        const float grown = ramp(.10f, .55f, cover(skull.point(d, 0)));
        return skull.point(d, glm::mix(-1.8f, depth(d), grown));
    }

    // The mass under separate locks. Meridians run from the outline into a
    // whorl. It is as dark as the roots on the skin, which hides its edge.
    void cap(Actor& actor) const {
        const auto rim = rims();
        shell(actor, 20, kSectors, [&](float u, float v) {
            const Vec3 from = rim[static_cast<std::size_t>(u * kSectors + .5f)];
            const float turn = (u - .5f) * 2 * kPi + .5f * sign * v * v;
            const float low = std::asin(std::clamp(from.z, -1.f, 1.f));
            const Vec3 at = surface(direction(turn, glm::mix(low, .5f * kPi, v)));
            const Vec2 uv = panel(kShaded + kShadedWidth * mirrored(3 * u), .1f + .8f * v);
            return Sample{at, uv, coily ? .88f : .80f, 0, 0, ActorMaterial::Hair};
        });
    }

    // Where hair lies on its way from the outline to the place it is drawn to:
    // over the crown from the brow, above the ear from the temple and the short
    // way from the nape.
    static Vec3 drawn(Vec3 from, Vec3 knot, float t) {
        const Vec3 above(-.05f, 1.12f * from.y, .5f + .5f * ramp(-.45f, .4f, from.z));
        const Vec3 behind = smoothNormal(from + knot) + Vec3(0, 0, .12f);
        const Vec3 middle = glm::mix(behind, above, ramp(-.1f, .45f, from.x));
        return smoothNormal(square(1 - t) * from + 2 * t * (1 - t) * middle + square(t) * knot);
    }

    // Hair drawn back from the face to one place. The roots are at the rim, so
    // no ends can hang over the forehead.
    void sweep(Actor& actor, Vec3 knot) const {
        const auto rim = rims();
        const auto begin = actor.surface.normals.size();
        shell(actor, 20, kSectors, [&](float u, float v) {
            const Vec3 from = rim[static_cast<std::size_t>(u * kSectors + .5f)];
            const float row = .72f - .5f * v + .28f * std::max(0.f, 1 - v / .12f);
            const Vec2 uv = panel(kCombed + kCombedWidth * mirrored(2 * u), row);
            return Sample{surface(drawn(from, knot, v)), uv, coily ? .84f : .75f, 0, 0, ActorMaterial::Hair};
        });
        evenLight(actor, begin, .3f);
    }

    // ---- Locks ----

    template <class Curve>
    static Vec3 tangent(Curve curve, float t) {
        return curve(std::min(1.f, t + .015f)) - curve(std::max(0.f, t - .015f));
    }

    // The lowest point of a guide at the rows of a short lock.
    template <class Guide>
    static float lowestPoint(Guide guide) {
        float z = guide(0.f).z;
        for (int row = 1; row <= kLockRows; ++row)
            z = std::min(z, guide(static_cast<float>(row) / kLockRows).z);
        return z;
    }

    // One lock along a guide, which runs from the free end to the root. It
    // narrows to a point like a wet brush, and the panel frays that point. The
    // guide is costly, so take the direction from the neighbouring rows.
    template <class Guide>
    void lock(Actor& actor, Guide guide, float width, u32 seed, int rows = kLockRows,
              Kind kind = Kind::Full) const {
        const float pick = chance(seed, 11), flip = chance(seed, 14) < .5f ? -1.f : 1.f;
        const bool tuft = kind == Kind::Beard;
        const u32 first = tuft ? kFullCells : 0, last = tuft ? kCells : kFullCells;
        const u32 cell = first + static_cast<u32>(pick * static_cast<float>(last - first));
        const float column = kCellStart + (static_cast<float>(cell) + .5f) * kCellWidth;
        const float sheen = tuft ? .95f : (coily ? .84f : .74f) + .10f * chance(seed, 12);
        const float point = tuft ? .62f : .30f;
        const auto end = static_cast<std::size_t>(rows);
        std::array<Vec3, kLongRows + 1> spine{};
        for (std::size_t k = 0; k <= end; ++k)
            spine[k] = guide(static_cast<float>(k) / static_cast<float>(rows));
        const auto begin = actor.surface.normals.size();
        shell(
            actor, rows, 2,
            [&](float u, float t) {
                const auto k = static_cast<std::size_t>(t * static_cast<float>(rows) + .5f);
                const Vec3 p = spine[k], out = outwards(p);
                const Vec3 along = spine[std::min(k + 1, end)] - spine[k ? k - 1 : 0];
                const Vec3 across = smoothNormal(glm::cross(along, out));
                const float full = glm::mix(point, 1.f, ramp(0, .5f, t)) * (1 - .15f * ramp(.75f, 1, t));
                const float side = 2 * u - 1, half = width * full;
                const Vec3 at = p + across * (side * half) - out * (.22f * half * side * side);
                const Vec2 uv = panel(column + flip * kCellHalf * side, t);
                return Sample{at, uv, sheen, 0, tuft ? cheekShare(at) : 0.f, ActorMaterial::Hair};
            },
            false);
        evenLight(actor, begin, .55f);
    }

    // The shortest way over the head between two directions. The free end may
    // stand away by `flick`. The root always dips into the mass below.
    auto over(Vec3 root, Vec3 tip, float lift, float flick, float wave, u32 seed) const {
        const Vec3 aside = smoothNormal(glm::cross(tip, root));
        const float start = 6.3f * chance(seed, 13);
        return [=, this](float t) {
            const float sway = wave * std::sin(6 * t + start) * (1 - t);
            const Vec3 d = smoothNormal(glm::mix(tip, root, t) + aside * sway);
            const float height = lift * (.35f + .65f * std::sin(kPi * t)) + flick * square(1 - t);
            return skull.point(d, depth(d) + height - 1.5f * ramp(.82f, 1, t));
        };
    }

    // Turn a direction along the scalp, as a comb would.
    static Vec3 comb(Vec3 d, Vec3 towards, float length) {
        return smoothNormal(d + length * smoothNormal(towards - d * glm::dot(towards, d)));
    }

    // The direction of a point on the crown, seen from above.
    static Vec3 onCrown(Vec2 level) {
        return smoothNormal(Vec3(level, std::sqrt(std::max(100.f, 3000 - glm::dot(level, level)))));
    }

    // How one short lock is combed.
    struct Stroke {
        Vec3 towards;
        float length, lift, flick, width, wave;
    };
    Stroke stroke(u32 seed, Vec3 root) const {
        const float loose = chance(seed, 0), high = ramp(.15f, .75f, root.z);
        const Vec3 forward = glm::mix(Vec3(-.35f, 0, -1), Vec3(1, .35f * sign, .1f), high);
        const Vec3 stray(chance(seed, 1) - .5f, chance(seed, 2) - .5f, chance(seed, 3) - .5f);
        if (cut == Cut::Swept) {
            const Vec3 back(-1, .10f * sign, glm::mix(-.30f, .12f, high));
            return {back + .25f * stray, glm::mix(.50f, .72f, high), .4f + .8f * loose, .4f, 3.1f, .02f};
        }
        if (cut == Cut::Tousled && coily)
            return {forward + 3.f * stray, .16f, .9f + .9f * loose, 1.2f, 3.2f, .06f};
        if (cut == Cut::Tousled) {
            // Neighbours lie together and turn aside together. Hair combed
            // at random is a heap of straw.
            const float turn = std::atan2(root.y, root.x), length = .32f + .20f * loose;
            const Vec3 drift(std::sin(3 * turn + phase), std::sin(2 * turn - 5 * root.z - phase),
                             .5f * std::sin(5 * turn + 3 * root.z));
            const Vec3 towards = forward + .42f * drift + .75f * stray;
            return {towards, length, .8f + .8f * loose, 1.1f + .9f * loose, 3.7f, .05f};
        }
        if (cut == Cut::Receding)
            return {Vec3(-.7f, 0, -.8f) + .3f * stray, .28f, .5f, .3f, 2.8f, .02f};
        return {forward + .35f * stray, glm::mix(.17f, .38f, high), .5f, .8f * high * loose, 2.8f, .02f};
    }

    // Short hair: many locks spread evenly, each combed from its own root.
    void scatter(Actor& actor, int count) const {
        for (int j = 0; j < count; ++j) {
            const auto seed = static_cast<u32>(j) + 20;
            const float place = static_cast<float>(j) + .5f;
            const float a = 2 * kPi * (fraction(.7549f * place) - .5f);
            const float rim = elevationAt(a, hairline(a) + 1);
            // An even share of the area from the outline to the crown.
            const float e = std::asin(glm::mix(std::sin(rim), .995f, fraction(.5698f * place)));
            const Vec3 root = direction(a, e);
            if (cover(skull.point(root, 0)) < .45f)
                continue;
            const auto s = stroke(seed, root);
            // A root by the outline leaves only its tip on the skin beyond,
            // be it the forehead, the ear or the nape.
            const Vec3 end = comb(root, s.towards, s.length);
            const float fall = e - std::asin(std::clamp(end.z, -1.f, 1.f));
            const float room = .55f * (e - rim) + (std::abs(a) < 1.1f ? .09f : .14f);
            const float length = fall > room ? s.length * room / fall : s.length;
            const auto combed = [&](float scale) {
                const Vec3 tip = comb(root, s.towards, scale * length);
                return over(root, tip, s.lift, s.flick, scale * s.wave, seed);
            };
            // The neck is a steep wall far below the middle of the skull. The
            // angle that leaves a tip on the forehead is a long way down it, so
            // limit the height of the built curve, its sway and lift included.
            const float bottom = hairline(a) - 8;
            float share = 1;
            for (int pass = 0; pass < 8 && lowestPoint(combed(share)) < bottom; ++pass)
                share *= .7f;
            lock(actor, combed(share), s.width, seed);
        }
    }

    // The first hair over the brow. Brushed back it stands up before it lies
    // down. Long hair turns aside from the parting and joins the rest. At the
    // temples a man's is combed back over the ear, a woman's falls over them.
    void quiff(Actor& actor) const {
        const bool back = cut == Cut::Swept, temples = back || cut == Cut::Mane;
        const int count = temples ? 30 : 20;
        for (int j = 0; j < count; ++j) {
            const auto seed = static_cast<u32>(j) + 300;
            const float place = (static_cast<float>(j) + chance(seed, 0)) / static_cast<float>(count) - .5f;
            const float a = (temples ? 1.9f : 1.24f) * place;
            const Vec3 root = direction(a, elevationAt(a, hairline(a) + 2 + 4 * chance(seed, 1)));
            const float side = 57 * a > part ? 1.f : -1.f, temple = ramp(.35f, .75f, std::abs(a));
            const Vec3 aside = glm::mix(Vec3(-.6f, side, .1f), Vec3(-1, 0, -.3f), temple);
            const Vec3 towards = back ? Vec3(-1, .2f * sign, .35f) : aside;
            const Vec3 tip = comb(root, towards, back ? .75f : .45f);
            const float lift = (back ? 1.1f : .7f) + 1.2f * chance(seed, 2);
            lock(actor, over(root, tip, lift, .3f, .02f, seed), 3, seed, 9);
        }
    }

    // A strand of long hair, which crosses the head from the parting and then
    // hangs from the place where it comes to rest.
    struct Fall {
        Vec3 root{0}, edge{0}, rest{0}, out{0}, beside{0};
        float lift = 0, drop = 0, split = 0, clear = 0, close = 0, swing = 0, start = 0;
    };
    // `s` runs from the face round to the nape. `high` is the elevation of the
    // place of rest, `ragged` what the strand lacks in length.
    Fall falling(float half, float s, float lift, float high, float ragged) const {
        const bool bob = cut == Cut::Bob, mane = cut == Cut::Mane;
        Fall f;
        f.lift = lift;
        f.root = onCrown({glm::mix(43.f, -36.f, s), part * ramp(1, .55f, s) + 1.4f * half});
        // A man's hair goes behind the ears, a woman's falls ahead of them.
        const float around = glm::mix(mane ? 1.92f : .97f, kPi - .03f, std::pow(s, .85f)), a = half * around;
        f.edge = direction(a, mane ? .05f : high);
        f.rest = skull.point(f.edge, depth(f.edge) + lift);
        const float behind = ramp(1.9f, 2.8f, around), lower = bob ? 6.f : mane ? -4.f : -10.f;
        f.drop = std::max(10.f, f.rest.z - hem - lower * behind - ragged);
        const float arc = 54 * std::acos(std::clamp(glm::dot(f.root, f.edge), -1.f, 1.f));
        f.split = f.drop / (f.drop + arc);
        f.out = Vec3(std::cos(a), std::sin(a), 0);
        f.beside = Vec3(-f.out.y, f.out.x, 0);
        // Hair over an ear clears it. The rest settles on the nape.
        const float reach = glm::length(Vec2(f.rest.x - SkullMap::kAxis, f.rest.y));
        const float overEar = ramp(.85f, 1.1f, around) * ramp(2.3f, 2, around);
        f.clear = mane ? 0.f : std::max(0.f, 57 - reach) * overEar;
        f.close = (mane ? 7.f : bob ? 3.f : 2.f) * behind;
        return f;
    }
    Vec3 hang(const Fall& f, float t) const {
        if (t >= f.split) {
            const float back = (t - f.split) / (1 - f.split);
            const Vec3 d = smoothNormal(glm::mix(f.edge, f.root, back));
            return skull.point(d, depth(d) + f.lift - 1.8f * ramp(.84f, 1, back));
        }
        const float down = 1 - t / f.split;
        const float curl = cut == Cut::Bob ? -6.5f * ramp(.6f, 1, down) : 3 * down * down * std::sin(f.start);
        const float away = f.clear * ramp(0, .13f, down) - f.close * ramp(.1f, .8f, down) + curl;
        const float aside = f.swing * down * std::sin(6.5f * down + f.start);
        return f.rest + f.out * away + f.beside * aside - Vec3(0, 0, f.drop * down);
    }

    // Long hair on one side of the parting: a closed sheet, a darker one inside
    // it and separate locks over both, which break up its edges.
    void drape(Actor& actor, float half, int count) const {
        constexpr int sides = 32;
        const bool bob = cut == Cut::Bob;
        const float uneven = bob ? 3.f : 7.f, sway = bob ? .7f : 1.9f;
        std::array<Fall, sides + 1> falls{};
        for (std::size_t i = 0; i < falls.size(); ++i) {
            const float s = static_cast<float>(i) / sides;
            const float wave = .5f + .3f * std::sin(11 * s + phase) + .2f * std::sin(23 * s - phase);
            falls[i] = falling(half, s, .3f + .9f * wave, .17f, uneven * wave);
            falls[i].swing = .7f * sway;
            falls[i].start = phase + 7 * s;
        }
        const auto strand = [&](float u) { return falls[static_cast<std::size_t>(u * sides + .5f)]; };
        auto begin = actor.surface.normals.size();
        shell(
            actor, 24, sides,
            [&](float u, float t) {
                // Cut the ends of a bob almost level.
                const float v = bob ? .08f + .92f * t : t;
                const Vec2 uv = panel(kCombed + kCombedWidth * mirrored(u), v);
                return Sample{hang(strand(u), t), uv, .74f, 0, 0, ActorMaterial::Hair};
            },
            false);
        evenLight(actor, begin, .35f);
        begin = actor.surface.normals.size();
        shell(
            actor, 9, sides,
            [&](float u, float v) {
                const auto f = strand(u);
                const float t = glm::mix((bob ? .10f : .17f) + .03f * std::sin(40 * u), f.split + .1f, v);
                const Vec2 uv = panel(kShaded + kShadedWidth * mirrored(u), .1f + .8f * v);
                return Sample{hang(f, t) - 2.4f * f.out, uv, .84f, 0, 0, ActorMaterial::Hair};
            },
            false);
        evenLight(actor, begin, .35f, -1);
        for (int j = 0; j < count; ++j) {
            const u32 seed = 500 + 2 * static_cast<u32>(j) + (half > 0 ? 1u : 0u);
            const float s = (static_cast<float>(j) + chance(seed, 0)) / static_cast<float>(count);
            const float high = .13f + .08f * chance(seed, 1), lift = .9f + 1.8f * chance(seed, 2);
            auto f = falling(half, s, lift, high, uneven * chance(seed, 3));
            f.swing = sway * (chance(seed, 4) + .4f);
            f.start = 6.3f * chance(seed, 5);
            lock(actor, [&](float t) { return hang(f, t); }, bob ? 4.8f : 4.4f, seed, kLongRows);
        }
    }

    // A fringe over the forehead, stopping above the brows.
    void fringe(Actor& actor) const {
        for (int j = 0; j < 22; ++j) {
            const auto seed = static_cast<u32>(j) + 700;
            const float a = 1.24f * ((static_cast<float>(j) + .5f) / 22 - .5f);
            const Vec3 root = direction(.7f * a, 1.02f + .12f * chance(seed, 0));
            const Vec3 tip = direction(a, elevationAt(a, 929 + 4 * chance(seed, 1) + 5 * square(a)));
            lock(actor, over(root, tip, .9f + .8f * chance(seed, 2), 1.5f, .02f, seed), 3.8f, seed, 9);
        }
    }

    // Locks over a sweep, along the same way to the same place.
    void gather(Actor& actor, Vec3 knot) const {
        for (int j = 0; j < 64; ++j) {
            const auto seed = static_cast<u32>(j) + 900;
            const float a = 2 * kPi * (fraction(.7549f * (static_cast<float>(j) + .5f)) - .5f);
            const Vec3 from = direction(a, elevationAt(a, hairline(a) + 1 + 3 * chance(seed, 0)));
            // Half of them start at the outline, the others farther up.
            const float root = j % 2 ? .45f * chance(seed, 1) : 0.f;
            const float tip = std::min(.97f, root + .36f + .22f * chance(seed, 2));
            const float lift = .4f + .9f * chance(seed, 3);
            const auto guide = [&](float t) {
                const Vec3 d = drawn(from, knot, glm::mix(tip, root, t));
                const float height = lift * (.2f + .8f * std::sin(kPi * t));
                return skull.point(d, depth(d) + height - 1.5f * ramp(.82f, 1, t));
            };
            lock(actor, guide, 3.6f, seed, 9);
        }
    }

    // A coil pinned against the head. Its grooves wind into the centre.
    void coil(Actor& actor, Vec3 knot, float size) const {
        const Vec3 b1 = smoothNormal(Vec3(0, 1, 0) - knot * knot.y), b2 = glm::cross(b1, knot);
        const Vec3 centre = skull.point(knot, depth(knot) + .28f * size);
        shell(actor, 16, 40, [&](float u, float v) {
            const float turn = v * kPi, a = u * 2 * kPi + (6.f / 7) * turn;
            const float r = size * std::sin(turn) * (1 + .065f * std::sin(7 * a - 6 * turn));
            const float high = size * (.66f * std::cos(turn) - .30f * soft(v / .16f, 0));
            const Vec3 at = centre + knot * high + r * (b1 * std::cos(a) + b2 * std::sin(a));
            const Vec2 uv = panel(kCombed + kCombedWidth * mirrored(2 * u), .2f + .62f * v);
            return Sample{at, uv, .71f, 0, 0, ActorMaterial::Hair};
        });
    }

    static float taper(float t) { return .48f + .52f * ramp(0, .28f, t); }

    // Three strands crossing each other along a path from the free end.
    template <class Path>
    void plait(Actor& actor, Path path, float size, float turns, int rows) const {
        for (int k = 0; k < 3; ++k) {
            const float shift = static_cast<float>(k) / 3, column = kCombed + 4 + 41 * static_cast<float>(k);
            const auto strand = [&](float t) {
                const float around = 2 * kPi * (turns * t + shift), wide = size * taper(t);
                const Vec3 p = path(t), out = outwards(p);
                const Vec3 across = smoothNormal(glm::cross(tangent(path, t), out));
                return p + wide * (.62f * std::sin(around) * across + .36f * std::sin(2 * around) * out);
            };
            float row = -1;
            Vec3 p(0), across(0), out(0);
            shell(actor, rows, 8, [&](float u, float t) {
                if (t != row) {
                    row = t;
                    p = strand(t);
                    const Vec3 along = smoothNormal(tangent(strand, t));
                    across = smoothNormal(glm::cross(along, outwards(p)));
                    out = glm::cross(across, along);
                }
                const float a = 2 * kPi * u, r = .50f * size * taper(t);
                const Vec3 at = p + r * (std::cos(a) * across - std::sin(a) * out);
                const Vec2 uv = panel(column + 32 * mirrored(u), .22f + .46f * t);
                return Sample{at, uv, .72f, 0, 0, ActorMaterial::Hair};
            });
        }
    }

    // One braid comes forward over the shoulder, clear of the collar.
    void sidePlait(Actor& actor) const {
        const std::array<Vec3, 6> stops{{
            {25, 53 * sign, 822},
            {17, 56 * sign, 838},
            {1, 56 * sign, 857},
            {-20, 48 * sign, 876},
            {-40, 28 * sign, 894},
            {-50, 8 * sign, 910},
        }};
        const auto path = [&](float t) {
            const float at = t * static_cast<float>(stops.size() - 1);
            const auto i = std::min(static_cast<std::size_t>(at), stops.size() - 2);
            const float f = at - static_cast<float>(i);
            const Vec3 a = stops[i], b = stops[i + 1];
            const Vec3 start = .5f * (b - stops[i ? i - 1 : i]);
            const Vec3 end = .5f * (stops[std::min(i + 2, stops.size() - 1)] - a);
            const Vec3 bend = (1 - f) * (start - (b - a)) - f * (end - (b - a));
            return glm::mix(a, b, f) + f * (1 - f) * bend;
        };
        plait(actor, path, 8, 4.4f, 48);
        for (int j = 0; j < 5; ++j) {
            const auto seed = static_cast<u32>(j) + 1200;
            const float spread = .7f * (static_cast<float>(j) - 2), length = 8 + 5 * chance(seed, 0);
            const auto guide = [&](float t) {
                return stops[0] + Vec3(spread * (1 - t), 0, 3 * t - length * (1 - t));
            };
            lock(actor, guide, 2.4f, seed, 5);
        }
    }

    // A braid laid over the head from behind one ear to the other.
    void ringPlait(Actor& actor) const {
        const auto path = [&](float t) {
            const float a = kPi * (.02f + .96f * t), rise = std::sin(a);
            const Vec3 d = smoothNormal({-.30f + .72f * rise, std::cos(a), .04f + .95f * rise});
            return skull.point(d, depth(d) + 3);
        };
        plait(actor, path, 6.6f, 9, 84);
    }

    // The lower edge of a full beard, whose mass is painted on the skin. The
    // tufts hang from their roots and never follow the skin down: below the jaw
    // it turns in towards the neck, and a strand led along it became a spike.
    // They share the colour and the light of the painting, so that only the
    // outline of the jaw tells them from it.
    void whiskers(Actor& actor, float length) const {
        for (int j = 0; j < 132; ++j) {
            const auto seed = static_cast<u32>(j) + 1300;
            const float place = static_cast<float>(j) + .5f;
            const float a = 2.1f * (fraction(.7549f * place) - .5f), around = std::abs(a);
            const float front = ramp(.90f, .20f, around), rise = ramp(.35f, 1, around);
            const float low = glm::mix(853.f, 868.f, rise), high = glm::mix(861.f, 876.f, rise);
            const float z = glm::mix(low, high, fraction(.5698f * place));
            const Vec3 d = direction(a, elevationAt(a, z));
            const Vec3 root = skull.point(d, 0), out = outwards(root), light = skull.facing(d);
            // The ends stay within a short distance of the lowest roots.
            const float grown = (3.4f + .9f * length * front) * (.75f + .5f * chance(seed, 0));
            const float reach = std::min(grown, z - low + 3 + length * front);
            const float aside = .08f * std::sin(5 * a + phase) + .16f * (chance(seed, 1) - .5f);
            const Vec3 down =
                Vec3(0, 0, -1) + glm::mix(.14f, .34f, front) * out + aside * Vec3(-out.y, out.x, 0);
            const auto guide = [&](float t) {
                return root + down * (reach * (1 - t)) + out * (.7f * std::sin(kPi * t) - .7f * t);
            };
            auto& normals = actor.surface.normals;
            const auto begin = normals.size();
            lock(actor, guide, 2.5f, seed, 3, Kind::Beard);
            for (auto i = begin; i < normals.size(); ++i)
                normals[i] = light;
        }
    }

    void build(Actor& actor, float beard) const {
        const Vec3 low = smoothNormal({-1, 0, -.15f}), high = smoothNormal({-.72f, 0, .56f});
        const Vec3 behind = smoothNormal({-1, .18f * sign, -.28f});
        if (beard > 0 && cut != Cut::Covered)
            whiskers(actor, beard);
        switch (cut) {
        case Cut::Covered:
            cap(actor);
            break;
        case Cut::Shaved:
            break;
        case Cut::Tousled:
            cap(actor);
            scatter(actor, coily ? 230 : 200);
            break;
        case Cut::Swept:
            sweep(actor, smoothNormal({-.93f, .06f * sign, -.34f}));
            scatter(actor, 130);
            quiff(actor);
            break;
        case Cut::Cropped:
            cap(actor);
            scatter(actor, 230);
            break;
        case Cut::Receding:
            cap(actor);
            scatter(actor, 150);
            break;
        case Cut::Mane:
        case Cut::Bob:
        case Cut::Loose:
            cap(actor);
            for (const float half : {-1.f, 1.f})
                drape(actor, half, cut == Cut::Mane ? 16 : cut == Cut::Bob ? 18 : 20);
            quiff(actor);
            if (cut != Cut::Mane && chance(0, 7) > (cut == Cut::Bob ? .4f : .7f))
                fringe(actor);
            break;
        case Cut::Knot:
            sweep(actor, low);
            gather(actor, low);
            coil(actor, low, 16);
            break;
        case Cut::Braid:
            sweep(actor, behind);
            gather(actor, behind);
            sidePlait(actor);
            break;
        case Cut::Crown:
            sweep(actor, high);
            gather(actor, high);
            coil(actor, high, 12);
            ringPlait(actor);
            break;
        }
    }
};
