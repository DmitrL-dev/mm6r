// Haircuts of the anatomical head. Included by actor_face.cpp inside its
// unnamed namespace, ahead of actor_head.inc.
//
// A cut has an outline on the scalp, a depth above it and a set of locks. The
// outline is a soft density. One field tints the roots on the skin, sinks the
// edge of the hair into it and thins the hair towards the temples, so that no
// style can end in a rim.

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
    static constexpr int kColumns = 240, kRows = 152;
    static constexpr float kFloor = 838; // height of the first row of the density
    static constexpr int kLockRows = 9;  // of a short lock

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
            outline.temple = .94f;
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

    // ---- Outline ----

    // The edge of the hair around the head, by angle from the nose. It comes
    // down the temple close behind the brow, leaves a sideburn ahead of the
    // ear and passes over and behind it.
    void drawBrim() {
        const float t = outline.temple, top = outline.top, burn = outline.burn;
        const float above = ear.y + earSpan.y + 1;
        const float behind = std::atan2(42.f, ear.x - earSpan.x - 1 - SkullMap::kAxis);
        brim = {Vec2(0, top),
                Vec2(.30f, top + .4f),
                Vec2(.52f, top + outline.corner),
                Vec2(t - .12f, top - 4 + .5f * outline.corner),
                Vec2(t - .04f, 937),
                Vec2(t + .02f, 926),
                Vec2(t + .07f, burn + 5),
                Vec2(t + .12f, burn),
                Vec2(1.08f, burn + 1),
                Vec2(1.18f, above),
                Vec2(behind - .10f, above),
                Vec2(behind + .07f, ear.y + 2),
                Vec2(behind + .26f, ear.y - 20),
                Vec2(kPi, outline.nape)};
    }

    float hairline(float turn) const {
        const float t = std::abs(turn);
        std::size_t i = 1;
        while (i + 1 < brim.size() && brim[i].x < t)
            ++i;
        const auto a = brim[i - 1], b = brim[i];
        return glm::mix(a.y, b.y, ramp(a.x, std::max(b.x, a.x + .01f), t));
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
    float cover(Vec3 p) const {
        const float turn = fraction(.5f + std::atan2(p.y, p.x - SkullMap::kAxis) / (2 * kPi));
        const float u = turn * kColumns - .5f + kColumns;
        const float v = std::clamp(p.z - kFloor, 0.f, kRows - 1.001f);
        const int i = static_cast<int>(u), j = static_cast<int>(v);
        const auto cell = [&](int x, int y) {
            return density[static_cast<std::size_t>(y * kColumns + x % kColumns)];
        };
        const float f = u - static_cast<float>(i);
        const float low = glm::mix(cell(i, j), cell(i + 1, j), f);
        const float high = glm::mix(cell(i, j + 1), cell(i + 1, j + 1), f);
        return glm::mix(low, high, v - static_cast<float>(j));
    }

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

    // ---- Locks ----

    // Away from the head, and level below the middle of it. Long hair hangs.
    static Vec3 outwards(Vec3 p) {
        return smoothNormal({p.x - SkullMap::kAxis, p.y, std::max(0.f, p.z - SkullMap::kCentre.z)});
    }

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

    // A flat lock along a guide, which runs from the free end to the root.
    template <class Guide>
    void lock(Actor& actor, Guide guide, float width, u32 seed, int rows = kLockRows,
              bool beard = false) const {
        const float column = 62 + 428 * chance(seed, 11);
        const float sheen = .70f + .10f * chance(seed, 12);
        shell(
            actor, rows, 2,
            [&](float u, float t) {
                const Vec3 p = guide(t), out = outwards(p);
                const Vec3 across = smoothNormal(glm::cross(tangent(guide, t), out));
                const float side = 2 * u - 1;
                const float half = width * (.40f + .60f * std::sin(kPi * (.08f + .80f * t)));
                const Vec3 at = p + across * (side * half) - out * (.18f * half * side * side);
                const Vec2 uv = Vec2(column + 1.2f * width * side, 68 + 86 * t) / 512.f;
                return Sample{at, uv, sheen, 0, beard ? cheekShare(at) : 0.f, ActorMaterial::Hair};
            },
            false);
    }

    // The shortest way over the head between two directions. The free end may
    // stand away by `flick`. The root always dips into the mass below.
    auto over(Vec3 root, Vec3 tip, float lift, float flick, float wave, u32 seed, float arch = 0) const {
        const Vec3 aside = smoothNormal(glm::cross(tip, root));
        const float start = 6.3f * chance(seed, 13);
        return [=, this](float t) {
            const float bow = std::sin(kPi * t);
            const float sway = wave * std::sin(6 * t + start) * (1 - t);
            const Vec3 d = smoothNormal(glm::mix(tip, root, t) + aside * sway + Vec3(0, 0, arch * bow));
            const float height = lift * (.35f + .65f * bow) + flick * square(1 - t);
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

    // The mass under the locks. Meridians run from below the outline into a
    // whorl. Wherever the scalp is bare the surface lies inside the head.
    void cap(Actor& actor) const {
        constexpr int sectors = 120;
        std::array<float, sectors + 1> rim{};
        for (std::size_t k = 0; k < rim.size(); ++k) {
            const float a = (static_cast<float>(k) / sectors - .5f) * 2 * kPi;
            rim[k] = elevationAt(a, hairline(a) - 3);
        }
        shell(actor, 22, sectors, [&](float u, float v) {
            const auto k = static_cast<std::size_t>(u * sectors + .5f);
            const float turn = (u - .5f) * 2 * kPi + .5f * sign * v * v;
            const Vec3 d = direction(turn, glm::mix(rim[k], .5f * kPi, v));
            const float grown = ramp(.10f, .55f, cover(skull.point(d, 0)));
            const Vec3 at = skull.point(d, glm::mix(-1.8f, depth(d), grown));
            const Vec2 uv = Vec2(46 + 461 * u, 68 + 74 * v) / 512.f;
            return Sample{at, uv, .77f - .05f * v, 0, 0, ActorMaterial::Hair};
        });
    }

    // How one short lock is combed.
    struct Stroke {
        Vec3 towards;
        float length, lift, flick, width, wave;
    };
    Stroke stroke(u32 seed, float high) const {
        const float loose = chance(seed, 0);
        const Vec3 forward = glm::mix(Vec3(-.35f, 0, -1), Vec3(1, .35f * sign, .1f), high);
        const Vec3 stray(chance(seed, 1) - .5f, chance(seed, 2) - .5f, chance(seed, 3) - .5f);
        if (cut == Cut::Swept) {
            const Vec3 back(-1, .10f * sign, glm::mix(-.30f, .12f, high));
            return {back, glm::mix(.55f, .80f, high), .5f + .9f * loose, .5f, 3.9f, .02f};
        }
        if (cut == Cut::Tousled && coily)
            return {forward + 3.f * stray, .15f, 1 + .9f * loose, 1.3f, 3.1f, .07f};
        if (cut == Cut::Tousled)
            return {forward + 1.7f * stray, .30f + .18f * loose, 1 + .9f * loose, 1.6f + loose, 4.1f, .05f};
        if (cut == Cut::Receding)
            return {Vec3(-.7f, 0, -.8f), .30f, .5f, .3f, 3.5f, .02f};
        return {forward, glm::mix(.16f, .42f, high), .5f, .9f * high * loose, 3.4f, .02f};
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
            const auto s = stroke(seed, ramp(.15f, .75f, root.z));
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

    // Hair brushed back stands up from the brow before it lies down.
    void quiff(Actor& actor) const {
        for (int j = 0; j < 30; ++j) {
            const auto seed = static_cast<u32>(j) + 300;
            const float a = 1.9f * ((static_cast<float>(j) + chance(seed, 0)) / 30 - .5f);
            const Vec3 root = direction(a, elevationAt(a, hairline(a) + 3 + 3 * chance(seed, 1)));
            const Vec3 tip = comb(root, {-1, .2f * sign, .35f}, .75f);
            lock(actor, over(root, tip, 1.2f + 1.3f * chance(seed, 2), .3f, .02f, seed), 3.6f, seed, 10);
        }
    }

    // Long hair: each lock crosses the head from the parting, then hangs.
    void drape(Actor& actor, float half, int count) const {
        const bool bob = cut == Cut::Bob, mane = cut == Cut::Mane;
        // A man's hair goes behind the ears, a woman's falls ahead of them.
        const float first = mane ? 1.92f : .97f;
        for (int j = 0; j < count; ++j) {
            const u32 seed = 500 + 2 * static_cast<u32>(j) + (half > 0 ? 1u : 0u);
            const float s = (static_cast<float>(j) + chance(seed, 0)) / static_cast<float>(count);
            const Vec3 root = onCrown({glm::mix(43.f, -36.f, s), part * ramp(1, .55f, s) + 1.4f * half});
            const float around = glm::mix(first, kPi - .03f, std::pow(s, .85f)), a = half * around;
            const Vec3 edge = direction(a, mane ? .05f : .13f + .08f * chance(seed, 1));
            const float lift = .5f + 1.7f * chance(seed, 2);
            const Vec3 fall = skull.point(edge, depth(edge) + lift);
            const float behind = ramp(1.9f, 2.8f, around);
            const float lower = bob ? 6.f : mane ? -4.f : -10.f, ragged = bob ? 3.f : 7.f;
            const float drop = std::max(10.f, fall.z - hem - lower * behind - ragged * chance(seed, 3));
            const float arc = 54 * std::acos(std::clamp(glm::dot(root, edge), -1.f, 1.f));
            const float split = drop / (drop + arc);
            const Vec3 out(std::cos(a), std::sin(a), 0), beside(-out.y, out.x, 0);
            // Hair over an ear clears it. The rest settles on the nape.
            const float reach = glm::length(Vec2(fall.x - SkullMap::kAxis, fall.y));
            const float overEar = ramp(.85f, 1.1f, around) * ramp(2.3f, 2, around);
            const float clear = mane ? 0.f : std::max(0.f, 57 - reach) * overEar;
            const float settle = (mane ? 7.f : bob ? 3.f : 2.f) * behind;
            const float swing = (bob ? .7f : 1.9f) * (chance(seed, 4) + .4f);
            const float start = 6.3f * chance(seed, 5);
            const auto guide = [&](float t) {
                if (t >= split) {
                    const float back = (t - split) / (1 - split);
                    const Vec3 d = smoothNormal(glm::mix(edge, root, back));
                    return skull.point(d, depth(d) + lift - 1.8f * ramp(.84f, 1, back));
                }
                const float down = 1 - t / split;
                const float curl = bob ? -6.5f * ramp(.60f, 1, down) : 3 * down * down * std::sin(start);
                const float away = clear * ramp(0, .13f, down) - settle * ramp(.1f, .8f, down) + curl;
                const float aside = swing * down * std::sin(6.5f * down + start);
                return fall + out * away + beside * aside - Vec3(0, 0, drop * down);
            };
            lock(actor, guide, bob ? 5.2f : 4.8f, seed, 15);
        }
    }

    // A fringe over the forehead, stopping above the brows.
    void fringe(Actor& actor) const {
        for (int j = 0; j < 18; ++j) {
            const auto seed = static_cast<u32>(j) + 700;
            const float a = 1.24f * ((static_cast<float>(j) + .5f) / 18 - .5f);
            const Vec3 root = direction(.7f * a, 1.02f + .12f * chance(seed, 0));
            const Vec3 tip = direction(a, elevationAt(a, 929 + 4 * chance(seed, 1) + 5 * square(a)));
            lock(actor, over(root, tip, .9f + .8f * chance(seed, 2), 1.5f, .02f, seed), 4.2f, seed, 10);
        }
    }

    // Hair drawn back from the face to one place.
    void gather(Actor& actor, Vec3 knot) const {
        for (int j = 0; j < 108; ++j) {
            const auto seed = static_cast<u32>(j) + 900;
            const float s = fraction(.7549f * (static_cast<float>(j) + .5f)), half = j % 2 ? 1.f : -1.f;
            float arch = 0;
            Vec3 root = onCrown({glm::mix(41.f, -16.f, s), part + 1.3f * half});
            if (j % 3 != 0) {
                const float around = glm::mix(.03f, 3.05f, s), a = half * around;
                root = direction(a, elevationAt(a, hairline(a) + 2 + 6 * chance(seed, 0)));
                // Pass over the ear rather than through it.
                arch = .13f * ramp(.5f, .95f, around) * ramp(2.1f, 1.5f, around);
            }
            const Vec3 stray(0, chance(seed, 1) - .5f, chance(seed, 2) - .5f);
            const Vec3 tip = smoothNormal(knot + .14f * stray);
            lock(actor, over(root, tip, .4f + .9f * chance(seed, 3), 0, .015f, seed, arch), 4.6f, seed, 11);
        }
    }

    // A few strands escape at the temple and frame the face.
    void tendrils(Actor& actor, float half) const {
        for (int j = 0; j < 3; ++j) {
            const u32 seed = 1100 + 2 * static_cast<u32>(j) + (half > 0 ? 1u : 0u);
            const float a = half * (outline.temple + .03f + .07f * static_cast<float>(j));
            const float high = 939 - 4 * static_cast<float>(j), low = 884 + 18 * chance(seed, 0);
            const float start = 6.3f * chance(seed, 1);
            const auto guide = [&](float t) {
                const float turn = a + .045f * half * std::sin(8 * (1 - t) + start) * (1 - t);
                const Vec3 d = direction(turn, elevationAt(turn, glm::mix(low, high, t)));
                return skull.point(d, depth(d) + 1.3f + 3 * t * (1 - t) - 2.6f * ramp(.84f, 1, t));
            };
            lock(actor, guide, 1.7f, seed, 12);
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
            const Vec2 uv = Vec2(52 + 440 * u, 90 + 46 * v) / 512.f;
            return Sample{at, uv, .71f, 0, 0, ActorMaterial::Hair};
        });
    }

    static float taper(float t) { return .48f + .52f * ramp(0, .28f, t); }

    // Three strands crossing each other along a path from the free end.
    template <class Path>
    void plait(Actor& actor, Path path, float size, float turns, int rows) const {
        for (int k = 0; k < 3; ++k) {
            const float shift = static_cast<float>(k) / 3, column = 90 + 130 * static_cast<float>(k);
            const auto strand = [&](float t) {
                const float around = 2 * kPi * (turns * t + shift), wide = size * taper(t);
                const Vec3 p = path(t), out = outwards(p);
                const Vec3 across = smoothNormal(glm::cross(tangent(path, t), out));
                return p + wide * (.62f * std::sin(around) * across + .36f * std::sin(2 * around) * out);
            };
            shell(actor, rows, 8, [&](float u, float t) {
                const Vec3 p = strand(t), along = smoothNormal(tangent(strand, t));
                const Vec3 across = smoothNormal(glm::cross(along, outwards(p)));
                const Vec3 out = glm::cross(across, along);
                const float a = 2 * kPi * u, r = .50f * size * taper(t);
                const Vec3 at = p + r * (std::cos(a) * across - std::sin(a) * out);
                const Vec2 uv = Vec2(column + 30 * (1 - std::abs(2 * u - 1)), 86 + 54 * t) / 512.f;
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
            lock(actor, guide, 1.9f, seed, 5);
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

    void whiskers(Actor& actor, float length) const {
        for (int j = 0; j < 76; ++j) {
            const auto seed = static_cast<u32>(j) + 1300;
            const float place = static_cast<float>(j) + .5f;
            const float a = 2.1f * (fraction(.7549f * place) - .5f), around = std::abs(a);
            const float high = glm::mix(863.f, 892.f, ramp(.30f, .95f, around));
            const float low = glm::mix(851.f, 868.f, ramp(.35f, 1, around));
            const Vec3 root = direction(a, elevationAt(a, glm::mix(low, high, fraction(.5698f * place))));
            const Vec3 tip = comb(root, {.25f, 0, -1}, .10f + .02f * length);
            const float flick = length * glm::mix(.30f, 1.f, ramp(.85f, .15f, around));
            lock(actor, over(root, tip, .5f, flick, .02f, seed), 3.3f, seed, 6, true);
        }
    }

    void build(Actor& actor, float beard) const {
        const Vec3 low = smoothNormal({-1, 0, -.15f}), high = smoothNormal({-.72f, 0, .56f});
        if (cut != Cut::Shaved)
            cap(actor);
        if (beard > 0 && cut != Cut::Covered)
            whiskers(actor, beard);
        switch (cut) {
        case Cut::Covered:
        case Cut::Shaved:
            break;
        case Cut::Tousled:
            scatter(actor, coily ? 210 : 165);
            break;
        case Cut::Swept:
            scatter(actor, 150);
            quiff(actor);
            break;
        case Cut::Cropped:
            scatter(actor, 130);
            break;
        case Cut::Receding:
            scatter(actor, 96);
            break;
        case Cut::Mane:
        case Cut::Bob:
        case Cut::Loose:
            for (const float half : {-1.f, 1.f})
                drape(actor, half, cut == Cut::Mane ? 26 : cut == Cut::Bob ? 32 : 38);
            if (cut != Cut::Mane && chance(0, 7) > (cut == Cut::Bob ? .4f : .7f))
                fringe(actor);
            break;
        case Cut::Knot:
            gather(actor, low);
            coil(actor, low, 16);
            for (const float half : {-1.f, 1.f})
                tendrils(actor, half);
            break;
        case Cut::Braid:
            gather(actor, smoothNormal({-1, .18f * sign, -.28f}));
            sidePlait(actor);
            for (const float half : {-1.f, 1.f})
                tendrils(actor, half);
            break;
        case Cut::Crown:
            gather(actor, high);
            coil(actor, high, 12);
            ringPlait(actor);
            break;
        }
    }
};
