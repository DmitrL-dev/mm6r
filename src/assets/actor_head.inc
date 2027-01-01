// An anatomical head, bound to the facial rig shared by all residents. Included
// by actor_face.cpp inside its unnamed namespace.
//
// The supplied mesh is neutral. Everything else is measured from it here: the
// margins of the lids, the cavities, the ears and the skull beneath the hair.
// No vertex numbers are stored, so the mesh can be replaced by a better one.

float fraction(float x) {
    return x - std::floor(x);
}

// Integral of ramp(a, b, x), to lay out texels at a smoothly varying density.
float climb(float a, float b, float x) {
    const float t = (x - a) / (b - a);
    if (t <= 0)
        return 0;
    return t >= 1 ? .5f * (b - a) + x - b : (b - a) * t * t * t * (1 - .5f * t);
}

// Visit the grid points covered by a triangle with their barycentric weights.
template <class Visit>
void scan(Vec2 a, Vec2 b, Vec2 c, int width, int height, Visit visit) {
    const Vec2 u = b - a, v = c - a;
    const float area = u.x * v.y - u.y * v.x;
    if (!(std::abs(area) > 1e-8f))
        return;
    const auto low = glm::min(a, glm::min(b, c)), high = glm::max(a, glm::max(b, c));
    const int left = std::max(0, static_cast<int>(std::ceil(low.x)));
    const int right = std::min(width - 1, static_cast<int>(std::floor(high.x)));
    const int top = std::max(0, static_cast<int>(std::ceil(low.y)));
    const int bottom = std::min(height - 1, static_cast<int>(std::floor(high.y)));
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const Vec2 d = Vec2(x, y) - a;
            const float s = (d.x * v.y - d.y * v.x) / area, t = (u.x * d.y - u.y * d.x) / area;
            if (s >= -1e-4f && t >= -1e-4f && s + t <= 1.0001f)
                visit(x, y, Vec3(1 - s - t, s, t));
        }
    }
}

// The outermost surface seen along one axis.
struct Relief {
    static constexpr float kEmpty = -1000;
    Vec2 low;
    float step;
    int columns, rows;
    std::vector<float> depth;

    Relief(Vec2 from, Vec2 to, float cell)
        : low(from), step(cell), columns(static_cast<int>((to.x - from.x) / cell)),
          rows(static_cast<int>((to.y - from.y) / cell)),
          depth(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), kEmpty) {}

    void draw(Vec2 a, Vec2 b, Vec2 c, Vec3 value) {
        const auto cell = [&](Vec2 p) { return (p - low) / step - .5f; };
        scan(cell(a), cell(b), cell(c), columns, rows, [&](int x, int y, Vec3 weight) {
            auto& d = depth[static_cast<std::size_t>(y * columns + x)];
            d = std::max(d, glm::dot(weight, value));
        });
    }
    float at(float x, float y) const {
        const int i = static_cast<int>(std::floor((x - low.x) / step));
        const int j = static_cast<int>(std::floor((y - low.y) / step));
        if (i < 0 || j < 0 || i >= columns || j >= rows)
            return kEmpty;
        return depth[static_cast<std::size_t>(j * columns + i)];
    }
};

bool usable(const HeadSculpt& head) {
    return !head.quads.empty() && !head.points.empty() &&
           std::ranges::all_of(head.quads, [&](const auto& quad) {
               return std::ranges::all_of(quad, [&](u16 i) { return i < head.points.size(); });
           });
}

// Eyes, nostrils and lip seam in each of the sixteen source portraits.
constexpr std::array<Portrait, 16> kPortraits{{
    {{.5040f, .2280f, .2660f}, {.5080f, .6040f, .0850f}, {.5150f, .8120f, .2109f}},
    {{.5017f, .2266f, .2570f}, {.5200f, .6040f, .0800f}, {.5163f, .8110f, .2086f}},
    {{.5141f, .2210f, .2773f}, {.5107f, .5910f, .0823f}, {.5085f, .8190f, .2086f}},
    {{.5040f, .2435f, .2706f}, {.5062f, .5640f, .0834f}, {.5141f, .8040f, .2176f}},
    {{.5085f, .2170f, .2604f}, {.5096f, .5560f, .0880f}, {.5152f, .7800f, .2063f}},
    {{.5118f, .2170f, .2627f}, {.5175f, .5600f, .0834f}, {.5163f, .7730f, .2086f}},
    {{.5118f, .2210f, .2638f}, {.5107f, .5560f, .0868f}, {.5276f, .7640f, .2052f}},
    {{.5096f, .2190f, .2672f}, {.5130f, .5330f, .0857f}, {.5242f, .7530f, .2142f}},
    {{.5005f, .2165f, .2992f}, {.5109f, .5952f, .0850f}, {.5130f, .8489f, .2356f}},
    {{.5002f, .2063f, .2944f}, {.5110f, .5899f, .0872f}, {.5096f, .8377f, .2401f}},
    {{.5077f, .2153f, .2731f}, {.5122f, .6019f, .0880f}, {.5130f, .8828f, .2108f}},
    {{.5079f, .2153f, .2933f}, {.5175f, .5607f, .0951f}, {.5231f, .8331f, .2458f}},
    {{.4999f, .1939f, .2896f}, {.5094f, .5641f, .0919f}, {.5107f, .8185f, .2266f}},
    {{.5026f, .1939f, .2832f}, {.5142f, .5706f, .0981f}, {.5164f, .8253f, .2322f}},
    {{.5065f, .1984f, .2793f}, {.5179f, .5621f, .1019f}, {.5152f, .8140f, .2334f}},
    {{.5138f, .2029f, .2945f}, {.5164f, .5390f, .1137f}, {.5186f, .8343f, .2458f}},
}};

struct AnatomicalHead {
    enum class Tissue : u8 { Skin, Mouth, Nostril, Socket };
    // Six copies of a vertex at most, one for each chart which shows it.
    enum Chart : u8 { Front, Wrapped, Side, Mouth, Nostril, Socket, ChartCount };

    static constexpr u32 kAtlas = 1024;
    static constexpr float kSeam = 874;       // between the lips
    static constexpr float kEyeDepth = 44.6f; // centre of each globe
    static constexpr float kAxis = -4;        // vertical axis of the unwrapped skin
    static constexpr Vec3 kCentre{kAxis, 0, 925};
    static constexpr int kTurns = 96, kTiers = 64;
    static constexpr float kLowest = -1.2f; // elevation of the first tier of the skull map
    static constexpr std::size_t kRows = 24;

    Actor& actor;
    const HeadSculpt& source;
    const Face& face;
    const core::Image* sheet;
    u32 tile, variant;
    bool covered;

    std::vector<Vec3> points{}, normals{};
    std::vector<Tissue> tissue{};
    std::vector<float> recess{}; // zero at the opening of a cavity, one deep inside
    std::vector<u32> first{}, links{};
    std::vector<float> skull{};
    std::vector<Vec2> upper{}, lower{}; // lid margins, from the nose to the temple
    std::array<Vec2, 14> brim{};
    Vec2 ear{-1, 904}, earSpan{14, 20};
    Vec3 lobe{0};
    float globe = 9.4f;
    float noseTip = 893, noseLine = 886.5f, mouth = 14.6f, corner = 0, lipDepth = 63;

    struct Tones {
        std::array<std::array<Vec3, kRows>, 2> side;
        Vec3 bare, brow, chin, lid, lips, iris;
        std::array<Vec3, 2> patch;
    } tones{};

    struct Patch {
        std::array<u32, 3> point;
        std::array<Vec2, 3> uv;
        bool side;
    };

    static Vec3 smoothNormal(Vec3 n) {
        const float length = glm::length(n);
        return length > 1e-9f ? n / length : Vec3(0, 0, 1);
    }

    std::vector<Vec3> surfaceNormals(const std::vector<Vec3>& p) const {
        std::vector<Vec3> n(p.size(), Vec3(0));
        for (const auto& q : source.quads) {
            const auto face4 = glm::cross(p[q[2]] - p[q[0]], p[q[3]] - p[q[1]]);
            for (const auto i : q)
                n[i] += face4;
        }
        for (auto& v : n)
            v = smoothNormal(v);
        return n;
    }

    template <class Visit>
    void triangles(Visit visit) const {
        for (const auto& q : source.quads) {
            visit(q[0], q[1], q[2]);
            visit(q[0], q[2], q[3]);
        }
    }

    // ---- Measurements of the neutral mesh ----

    void connect() {
        first.assign(source.points.size() + 1, 0);
        for (const auto& q : source.quads)
            for (const auto i : q)
                first[i + 1u] += 2;
        for (std::size_t i = 1; i < first.size(); ++i)
            first[i] += first[i - 1];
        links.assign(first.back(), 0);
        auto next = first;
        for (const auto& q : source.quads) {
            for (std::size_t k = 0; k < 4; ++k) {
                links[next[q[k]]++] = q[(k + 1) % 4];
                links[next[q[k]]++] = q[(k + 3) % 4];
            }
        }
    }

    template <class Inside>
    void flood(Tissue kind, std::vector<u32> open, Inside inside) {
        for (const auto i : open)
            tissue[i] = kind;
        while (!open.empty()) {
            const auto i = open.back();
            open.pop_back();
            for (u32 k = first[i]; k < first[i + 1]; ++k) {
                const auto j = links[k];
                if (tissue[j] != Tissue::Skin || !inside(j))
                    continue;
                tissue[j] = kind;
                open.push_back(j);
            }
        }
    }

    static Vec3 eyeCentre(float y, float spacing) {
        return {kEyeDepth, y < 0 ? -spacing : spacing, kEyeHeight};
    }

    void measure() {
        const auto& p = source.points;
        const auto count = static_cast<u32>(p.size());
        connect();
        normals = surfaceNormals(p);
        tissue.assign(p.size(), Tissue::Skin);

        Relief front({-32, 844}, {32, 936}, .5f);
        triangles([&](u32 a, u32 b, u32 c) {
            if (std::min({p[a].x, p[b].x, p[c].x}) > 15)
                front.draw({p[a].y, p[a].z}, {p[b].y, p[b].z}, {p[c].y, p[c].z}, {p[a].x, p[b].x, p[c].x});
        });
        const auto hidden = [&](u32 i) { return front.at(p[i].y, p[i].z) - p[i].x; };

        // The profile gives the tip of the nose and the notch beneath it.
        float most = 0, least = 1000;
        for (float z = 886; z <= 902; z += .5f) {
            if (const float x = front.at(.1f, z); x > most) {
                most = x;
                noseTip = z;
            }
        }
        float notch = 885;
        for (float z = noseTip - 2; z >= 879; z -= .5f) {
            if (const float x = front.at(.1f, z); x > 0 && x < least) {
                least = x;
                notch = z;
            }
        }
        notch = std::clamp(notch, 881.f, 890.f);
        noseLine = notch + 1.2f;
        if (const float x = front.at(.1f, kSeam + 2); x > 0)
            lipDepth = std::clamp(x, 58.f, 67.f);

        // Start from the throat and stop where the lips come forward. The
        // floor of the mouth faces up, the skin beneath the chin faces down.
        std::vector<u32> seeds;
        for (u32 i = 0; i < count; ++i) {
            const auto v = p[i];
            if (std::abs(v.y) < 8 && v.z > 862 && v.z < 886 && v.x > 20 && v.x < 52 &&
                (v.z > kSeam || normals[i].z > .2f))
                seeds.push_back(i);
        }
        flood(Tissue::Mouth, seeds, [&](u32 i) {
            return p[i].z > 850 && p[i].z < 900 && std::abs(p[i].y) < 26 && hidden(i) > 1.5f;
        });

        // Only the front wall of a nasal passage faces backwards.
        seeds.clear();
        for (u32 i = 0; i < count; ++i) {
            const auto v = p[i];
            if (tissue[i] == Tissue::Skin && normals[i].x < -.35f && std::abs(v.y) < 9.5f &&
                v.z > notch - 1 && v.z < noseTip + 8 && v.x > 44 && v.x < 66 && hidden(i) > 2)
                seeds.push_back(i);
        }
        flood(Tissue::Nostril, seeds, [&](u32 i) {
            return std::abs(p[i].y) < 10 && p[i].x > 42 && p[i].z > notch + 1.8f && p[i].z < noseTip + 14 &&
                   hidden(i) > 1.5f;
        });

        // The lining of a socket faces the globe. Its deepest point cannot
        // be confused with the side of the nose, which also faces the eye.
        for (const float side : {-1.f, 1.f}) {
            const Vec3 centre = eyeCentre(side, 17.8f);
            const auto facing = [&](u32 i) {
                const auto d = p[i] - centre;
                return glm::dot(normals[i], d) / std::max(.01f, glm::length(d));
            };
            u32 deepest = count;
            for (u32 i = 0; i < count; ++i) {
                if (p[i].x > 28 && glm::distance(p[i], centre) < 12 && facing(i) < -.5f &&
                    (deepest == count || p[i].x < p[deepest].x))
                    deepest = i;
            }
            if (deepest < count)
                flood(Tissue::Socket, {deepest},
                      [&](u32 i) { return glm::distance(p[i], centre) < 14.5f && facing(i) < -.05f; });
        }

        // Count the rings inwards from each opening.
        recess.assign(p.size(), 0);
        std::vector<u32> ring, next;
        for (u32 i = 0; i < count; ++i)
            if (tissue[i] == Tissue::Skin)
                ring.push_back(i);
        std::vector<u32> level(p.size(), 0);
        for (u32 depth = 1; !ring.empty(); ++depth) {
            next.clear();
            for (const auto i : ring) {
                for (u32 k = first[i]; k < first[i + 1]; ++k) {
                    const auto j = links[k];
                    if (tissue[j] == Tissue::Skin || level[j])
                        continue;
                    level[j] = depth;
                    next.push_back(j);
                }
            }
            ring.swap(next);
        }
        float widest = 0;
        for (u32 i = 0; i < count; ++i) {
            if (tissue[i] == Tissue::Mouth)
                recess[i] = std::clamp((lipDepth - 1 - p[i].x) / 26, 0.f, 1.f);
            else
                recess[i] = std::min(1.f, static_cast<float>(level[i]) / 3);
            // The last skin before the mouth bag ends at the two corners.
            if (tissue[i] != Tissue::Skin || std::abs(p[i].z - kSeam) > 5 || std::abs(p[i].y) <= widest)
                continue;
            for (u32 k = first[i]; k < first[i + 1]; ++k) {
                if (tissue[links[k]] == Tissue::Mouth) {
                    widest = std::abs(p[i].y);
                    corner = p[i].z - kSeam;
                }
            }
        }
        if (widest > 10)
            mouth = std::min(widest, 18.f);
        corner = std::clamp(corner, -2.f, 2.f);
        locateEars();
    }

    // Compare the side view with a smooth wall carried across from ahead of
    // and behind the ear. What stands out of it is the auricle.
    void locateEars() {
        const auto& p = source.points;
        Relief view({-44, 860}, {44, 946}, 1);
        triangles([&](u32 a, u32 b, u32 c) {
            if (std::min({p[a].y, p[b].y, p[c].y}) > 15)
                view.draw({p[a].x, p[a].z}, {p[b].x, p[b].z}, {p[c].x, p[c].z}, {p[a].y, p[b].y, p[c].y});
        });
        float widest = 0;
        for (const auto& v : p)
            if (std::abs(v.x) < 28 && v.z > 885 && v.z < 930)
                widest = std::max(widest, std::abs(v.y));
        float middle = 0, weight = 0;
        for (const auto& v : p) {
            if (std::abs(v.x) < 28 && v.z > 885 && v.z < 930 && std::abs(v.y) > .95f * widest) {
                middle += v.x;
                ++weight;
            }
        }
        if (weight == 0)
            return;
        middle /= weight;
        std::vector<Vec3> cells;
        Vec2 low(1000), high(-1000);
        for (float z = 878; z <= 934; ++z) {
            const float back = view.at(middle - 21, z), ahead = view.at(middle + 21, z);
            if (std::min(back, ahead) < 0)
                continue;
            for (float x = -15; x <= 15; ++x) {
                const float t = x / 21, y = view.at(middle + x, z);
                if (y < glm::mix(back, ahead, .5f * (t + 1)) + 3.2f * (1 - t * t) + 1.4f)
                    continue;
                cells.emplace_back(middle + x, y, z);
                low = glm::min(low, Vec2(middle + x, z));
                high = glm::max(high, Vec2(middle + x, z));
            }
        }
        if (high.x - low.x < 10 || high.y - low.y < 16)
            return;
        ear = .5f * (low + high);
        earSpan = glm::clamp(.5f * (high - low) + 1.5f, Vec2(11, 16), Vec2(17, 23));
        float n = 0;
        Vec3 sum(0);
        for (const auto& cell : cells) {
            if (cell.z > low.y + 4)
                continue;
            sum += cell;
            ++n;
        }
        lobe = {sum.x / n, sum.y / n, low.y};
    }

    float earReach(Vec3 p) const {
        return std::abs(p.y) < 26 ? 10.f
                                  : glm::length(Vec2((p.x - ear.x) / earSpan.x, (p.z - ear.y) / earSpan.y));
    }

    // ---- Individual proportions ----

    // Each setting moves one anatomical mass with a broad, smooth falloff.
    // Cavities follow the same field as the skin around their opening.
    Vec3 proportion(Vec3 p) const {
        const float a = std::abs(p.y), side = p.y < 0 ? -1.f : 1.f;
        const float ahead = ramp(28, 52, p.x), heavy = face.gown ? -1.f : 1.f;
        Vec3 d(0); // Y points outwards
        d.y += .62f * (face.jaw - .25f) * soft((p.z - 862) / 26, (p.x - 12) / 42) * ramp(8, 30, a);
        const float chin = soft(a / 18, (p.z - 857) / 14) * ahead;
        d.x += (.72f * face.chin + .5f * heavy) * chin;
        d.z -= .3f * face.chin * chin;
        const float cheek = .8f * face.cheek + (face.gown ? .5f : -.15f);
        const float pad = soft(glm::length(Vec2((p.x - 36) / 27, (a - 33) / 21)), (p.z - 895) / 20);
        d.x += .5f * cheek * pad;
        d.y += .7f * cheek * pad;
        d.x += .8f * heavy * soft((a - 13) / 20, (p.z - 920) / 9) * ramp(36, 50, p.x);
        d.z += .55f * (face.arch - 2.7f) * soft((a - 23) / 13, (p.z - 921) / 9) * ramp(34, 46, p.x);

        const float drop = face.nose - (face.gown ? 891 : 889);
        d.z += drop * soft(a / 13, (p.z - noseTip + 1) / 15) * ramp(50, 60, p.x);
        d.x += .75f * (face.tip - 7.2f) * soft(a / 10, (p.z - noseTip) / 10) * ramp(54, 63, p.x);
        d.y += (.42f * (face.bridge - 8.4f) + .3f * heavy) * soft((a - 7) / 8, (p.z - noseTip - 1) / 18) *
               ramp(46, 56, p.x) * ramp(0, 3, a);

        const float e = a - 17.8f, h = p.z - kEyeHeight;
        const float orbit = glm::distance(p, eyeCentre(p.y, 17.8f));
        d.y += (face.eye - 17.8f) * ramp(23, 11.5f, orbit) * ramp(1, 7, a);
        const float lid = face.lid - (face.gown ? 2.98f : 2.9f);
        const float fissure = std::max(0.f, 1 - square(e / 9)) * ramp(46, 50, p.x);
        d.z += lid * fissure * (ramp(0, 2.2f, h) * ramp(8, 4, h) - .5f * ramp(0, -2, h) * ramp(-7, -3.5f, h));

        d.y +=
            a * (face.mouth / 14.9f - 1) * soft((p.z - kSeam) / 15, 0) * ramp(30, 16, a) * ramp(38, 52, p.x);
        const float full = face.fullness - 1, lips = soft(a / 15, (p.z - kSeam) / 8) * ramp(52, 58, p.x);
        d.z += 1.3f * full * (p.z - kSeam) * lips;
        d.x += 3 * full * lips;
        d.z += .7f * face.expression * soft((a - mouth) / 8, (p.z - kSeam) / 8) * ramp(44, 54, p.x);
        return p + Vec3(d.x, side * d.y, d.z);
    }

    void shape() {
        points = source.points;
        // Ear-rings hang at a fixed place on the figure. Bring the lobe to
        // them, easing the scalp and the jaw around the whole auricle.
        Vec3 shift(0);
        if (face.gown && lobe.z > 0)
            shift = glm::clamp(Vec3(4, 46, 884.6f) - lobe, Vec3(-4.5f), Vec3(4.5f));
        for (auto& p : points) {
            const float weight = ramp(1.9f, .95f, earReach(p)) * ramp(26, 36, std::abs(p.y));
            p = proportion(p) + weight * Vec3(shift.x, std::copysign(shift.y, p.y), shift.z);
        }
        ear += Vec2(shift.x, shift.z);
        mouth *= face.mouth / 14.9f;
        noseLine += .6f * (face.nose - (face.gown ? 891 : 889));
    }

    // ---- Lids ----

    static float margin(const std::vector<Vec2>& rim, float e) {
        if (e <= rim.front().x)
            return rim.front().y;
        for (std::size_t i = 1; i < rim.size(); ++i) {
            if (e <= rim[i].x) {
                const float span = rim[i].x - rim[i - 1].x;
                return span < 1e-3f ? rim[i].y : glm::mix(rim[i - 1].y, rim[i].y, (e - rim[i - 1].x) / span);
            }
        }
        return rim.back().y;
    }

    void findMargins() {
        std::vector<Vec2> rim;
        float nearest = 100;
        for (std::size_t i = 0; i < points.size(); ++i) {
            if (tissue[i] != Tissue::Skin)
                continue;
            for (u32 k = first[i]; k < first[i + 1]; ++k) {
                if (tissue[links[k]] != Tissue::Socket)
                    continue;
                const auto p = points[i];
                rim.emplace_back(std::abs(p.y) - face.eye, p.z);
                if (std::abs(rim.back().x) < 5)
                    nearest = std::min(nearest, glm::distance(p, eyeCentre(p.y, face.eye)));
                break;
            }
        }
        std::ranges::sort(rim, {}, &Vec2::x);
        if (rim.size() >= 12) {
            const auto a = rim.front(), b = rim.back();
            upper = lower = {a};
            for (const auto p : rim) {
                const float chord = glm::mix(a.y, b.y, (p.x - a.x) / std::max(.01f, b.x - a.x));
                (p.y > chord ? upper : lower).push_back(p);
            }
            upper.push_back(b);
            lower.push_back(b);
            // The edge of the lining can step by one row of quads. Keep the
            // lashes and the closing stroke on an even curve between the canthi.
            for (auto* curve : {&upper, &lower}) {
                for (int pass = 0; pass < 2; ++pass) {
                    const auto before = *curve;
                    for (std::size_t i = 1; i + 1 < before.size(); ++i)
                        (*curve)[i] = .25f * (before[i - 1] + 2.f * before[i] + before[i + 1]);
                }
            }
        }
        const bool found = upper.size() > 5 && lower.size() > 5 && upper.back().x - upper.front().x > 9 &&
                           std::abs(margin(upper, 0) - 912.7f) < 2 && std::abs(margin(lower, 0) - 907.5f) < 2;
        if (!found) {
            upper.clear();
            lower.clear();
            for (float e = -9; e <= 9; ++e) {
                const float arc = 1 - square(e / 9);
                upper.emplace_back(e, kEyeHeight + 2.7f * arc);
                lower.emplace_back(e, kEyeHeight - 2.5f * arc);
            }
        } else if (nearest < 100) {
            globe = std::clamp(nearest - .32f, 8.7f, 10.2f);
        }
    }

    // A sphere with a slightly steeper cornea around the optical axis.
    float globeAt(float off) const { return globe + .32f * soft(off / 4.7f, 0); }

    static float lidTravel(Vec3 p) {
        return std::max(1.f, (p.x - kLidPivot.x) * std::sin(kBlinkAngle) +
                                 (p.z - kLidPivot.z) * (1 - std::cos(kBlinkAngle)));
    }

    // Carry the upper margin onto the lower one. The skin above unfolds from
    // the crease, and the weight runs out before the brow.
    float blinkWeight(Vec3 p) const {
        const float e = std::abs(p.y) - face.eye;
        const float outside = std::max(upper.front().x - e, e - upper.back().x);
        if (p.x < 43 || p.z > 921 || outside > 1.5f)
            return 0;
        const float top = margin(upper, e), bottom = margin(lower, e);
        if (p.z < .5f * (top + bottom))
            return 0;
        const float closure = std::clamp((top - bottom + .35f) / lidTravel(p), 0.f, 1.f);
        return closure * (1 - ramp(1, 5.6f, p.z - top)) * ramp(1.5f, 0, outside);
    }

    void seatEyes() {
        findMargins();
        for (std::size_t i = 0; i < points.size(); ++i) {
            auto& p = points[i];
            const auto centre = eyeCentre(p.y, face.eye);
            const float distance = glm::distance(p, centre);
            if (p.x < kEyeDepth || distance > 13.5f || distance < .1f)
                continue;
            if (tissue[i] == Tissue::Socket) {
                // Nothing behind the opening may cover the white of the eye.
                const float e = std::abs(p.y) - face.eye;
                if (std::abs(e) < 6 && distance > globe - .5f && p.z > margin(lower, e) + .3f &&
                    p.z < margin(upper, e) - .3f)
                    p = centre + (p - centre) * ((globe - .7f) / distance);
                continue;
            }
            // Blending two joints cuts across the arc of the lid. Leave room
            // for the whole stroke, not only for its two ends.
            for (int pass = 0; pass < 4; ++pass) {
                const float weight = blinkWeight(p);
                float deficit = 0;
                for (const float angle : {0.f, .2f, .41f, kBlinkAngle}) {
                    const Vec3 r = p - Vec3(kLidPivot.x, p.y, kLidPivot.z);
                    const float c = std::cos(angle), s = std::sin(angle);
                    const Vec3 turned(r.x * c + r.z * s, 0, r.z * c - r.x * s);
                    const auto d = p + weight * (turned - r) - centre;
                    const float length = std::max(.1f, glm::length(d));
                    const float off = globe * std::sqrt(std::max(0.f, 1 - square(d.x / length)));
                    if (d.x > 0)
                        deficit = std::max(deficit, globeAt(off) + .24f - length);
                }
                if (deficit <= 0)
                    break;
                p += glm::normalize(p - centre) * (deficit + .02f);
            }
        }
    }

    // ---- Skull beneath the hair ----

    float skullAt(Vec3 d) const {
        const float length = std::max(.001f, glm::length(d));
        const float u = (std::atan2(d.y, d.x) / (2 * kPi) + .5f) * kTurns - .5f + kTurns;
        const float tier = (std::asin(std::clamp(d.z / length, -1.f, 1.f)) - kLowest) / (.5f * kPi - kLowest);
        const float v = std::clamp(tier * kTiers - .5f, 0.f, kTiers - 1.001f);
        const int i = static_cast<int>(u), j = static_cast<int>(v);
        const auto at = [&](int x, int y) {
            return skull[static_cast<std::size_t>(y * kTurns + x % kTurns)];
        };
        const float f = u - static_cast<float>(i), g = v - static_cast<float>(j);
        return glm::mix(glm::mix(at(i, j), at(i + 1, j), f), glm::mix(at(i, j + 1), at(i + 1, j + 1), f), g);
    }

    void mapSkull() {
        skull.assign(static_cast<std::size_t>(kTurns * kTiers), 0);
        for (const auto& q : source.quads) {
            if (std::ranges::any_of(q, [&](u16 i) { return tissue[i] != Tissue::Skin; }))
                continue;
            for (int k = 0; k < 25; ++k) {
                const float s = static_cast<float>(k % 5) / 4, t = static_cast<float>(k / 5) / 4;
                const auto p = glm::mix(glm::mix(points[q[0]], points[q[1]], s),
                                        glm::mix(points[q[3]], points[q[2]], s), t);
                if (earReach(p) < 1.05f)
                    continue;
                const auto d = p - kCentre;
                const float length = std::max(.001f, glm::length(d));
                const float tier = (std::asin(std::clamp(d.z / length, -1.f, 1.f)) - kLowest) /
                                   (.5f * kPi - kLowest) * kTiers;
                if (tier < 0)
                    continue;
                const int x = static_cast<int>((std::atan2(d.y, d.x) / (2 * kPi) + .5f) * kTurns) % kTurns;
                const int y = std::min(kTiers - 1, static_cast<int>(tier));
                auto& cell = skull[static_cast<std::size_t>(y * kTurns + x)];
                cell = std::max(cell, length);
            }
        }
        // Relax the wall behind each auricle and any gap at the crown.
        std::vector<int> holes;
        for (int i = 0; i < kTurns * kTiers; ++i)
            if (skull[static_cast<std::size_t>(i)] == 0)
                holes.push_back(i);
        for (int pass = 0; pass < 120; ++pass) {
            for (const int i : holes) {
                const int x = i % kTurns, y = i / kTurns;
                float sum = 0, n = 0;
                const auto add = [&](int column, int row) {
                    if (row < 0 || row >= kTiers)
                        return;
                    const int cell = row * kTurns + (column + kTurns) % kTurns;
                    if (const float r = skull[static_cast<std::size_t>(cell)]; r > 0) {
                        sum += r;
                        ++n;
                    }
                };
                add(x - 1, y);
                add(x + 1, y);
                add(x, y - 1);
                add(x, y + 1);
                if (n > 0)
                    skull[static_cast<std::size_t>(i)] = sum / n;
            }
        }
        for (auto& r : skull)
            r = r > 0 ? r : 50;
    }

    // The edge of the hair around the head, by angle from the nose. It leaves
    // the temples bare, runs down ahead of the ear and passes behind it.
    void drawBrim() {
        const auto seed = (variant ^ 0x6b5u) * 2246822519u;
        const float lift = static_cast<float>((seed >> 19) & 3) - 1.5f;
        const float top = (face.gown ? 949.f : 951.f) + .9f * lift;
        const float burn = face.gown ? 913.f : 905.f;
        const float over = ear.y + earSpan.y + 1;
        const float ahead = std::atan2(42.f, ear.x + earSpan.x - kAxis);
        const float behind = std::atan2(42.f, ear.x - earSpan.x - 1 - kAxis);
        brim = {Vec2(0, top),
                Vec2(.33f * ahead, top - .6f),
                Vec2(.54f * ahead, top + (face.gown ? .8f : 2.4f)),
                Vec2(.70f * ahead, top - 8),
                Vec2(ahead - .28f, 933),
                Vec2(ahead - .18f, 920),
                Vec2(ahead - .11f, burn),
                Vec2(ahead - .03f, burn + 2),
                Vec2(ahead + .09f, over),
                Vec2(behind - .10f, over),
                Vec2(behind + .07f, ear.y + 2),
                Vec2(behind + .26f, ear.y - 20),
                Vec2(behind + .60f, 876),
                Vec2(kPi, 871)};
    }

    float hairline(float turn) const {
        const float t = std::abs(turn);
        std::size_t i = 1;
        while (i + 1 < brim.size() && brim[i].x < t)
            ++i;
        const auto a = brim[i - 1], b = brim[i];
        return glm::mix(a.y, b.y, ramp(a.x, std::max(b.x, a.x + .01f), t));
    }

    // ---- Pigment ----

    float seam(float y) const { return kSeam + corner * std::min(1.f, square(y / mouth)); }

    Vec3 photo(Vec2 uv) const {
        const float width = .25f * static_cast<float>(sheet->width());
        const float height = .5f * static_cast<float>(sheet->height());
        // Filter within the tile. Its neighbours show other people.
        const float x = std::clamp(uv.x * width, 1.f, width - 2);
        const float y = std::clamp(uv.y * height, 1.f, height - 2);
        const auto left = static_cast<u32>(static_cast<float>(tile % 4) * width + x);
        const auto top = static_cast<u32>(static_cast<float>(tile % 8 / 4) * height + y);
        const auto at = [&](u32 i, u32 j) {
            const auto p = sheet->at(std::min(i, sheet->width() - 1), std::min(j, sheet->height() - 1));
            return Vec3(p.r, p.g, p.b);
        };
        const float f = fraction(static_cast<float>(tile % 4) * width + x);
        const float g = fraction(static_cast<float>(tile % 8 / 4) * height + y);
        return glm::mix(glm::mix(at(left, top), at(left + 1, top), f),
                        glm::mix(at(left, top + 1), at(left + 1, top + 1), f), g);
    }

    // Pin the photographed eyes, nostrils and lips to those of the sculpt.
    Vec2 project(float y, float z) const {
        const auto& [pupils, nose, lips] = kPortraits[tile % 16];
        constexpr float scale = .0166f;
        const float a = std::abs(y);
        const float low = ramp(noseLine, kSeam + 2, z);
        const float middle = ramp(904, noseLine + 1, z) * (1 - low) * ramp(17, 7, a);
        float across = glm::mix(pupils.halfWidth / face.eye, lips.halfWidth / mouth, low);
        across = glm::mix(across, nose.halfWidth / 5.1f, middle);
        const float centre = glm::mix(glm::mix(pupils.u, lips.u, low), nose.u, middle);
        float v = pupils.v + (kEyeHeight - z) * scale;
        v += (nose.v - pupils.v - (kEyeHeight - noseLine) * scale) * ramp(905, noseLine, z);
        v += (lips.v - nose.v - (noseLine - kSeam) * scale) * ramp(noseLine, kSeam, z);
        v += (seam(y) - kSeam) * scale * soft(a / (mouth * 1.5f), (z - kSeam) / 9);
        return {centre + y * across, v};
    }

    Vec3 average(float left, float right, float bottom, float top) const {
        Vec3 sum(0);
        for (int j = 0; j < 4; ++j)
            for (int i = 0; i < 6; ++i)
                sum += photo(project(glm::mix(left, right, static_cast<float>(i) / 5),
                                     glm::mix(bottom, top, static_cast<float>(j) / 3)));
        return sum / 24.f;
    }

    static Vec2 patchAt(std::size_t kind, Vec2 q) {
        return kind ? Vec2(.14f + .13f * q.x, .80f + .11f * q.y) : Vec2(.12f + .15f * q.x, .50f + .13f * q.y);
    }

    // The photographs stop at the brow, the chin and halfway to the ears.
    // Measure what has to continue beyond them.
    void matchTones() {
        for (auto& side : tones.side)
            side.fill(face.skin);
        tones.bare = tones.brow = tones.chin = face.skin;
        tones.lid = face.skin * Vec3(.9f, .8f, .78f);
        tones.lips = face.skin * Vec3(.84f, .55f, .53f);
        tones.iris = face.iris;
        tones.patch.fill(Vec3(1));
        if (!sheet)
            return;
        for (std::size_t s = 0; s < 2; ++s) {
            const float side = s ? 1.f : -1.f;
            auto& rows = tones.side[s];
            for (std::size_t k = 0; k < kRows; ++k) {
                // Stay clear of the lashes, whose shade would reach the ear.
                const float z = std::min(864 + 1.75f * static_cast<float>(k), 898.f);
                rows[k] = average(side * 20, side * 26, z - 1.5f, z + 1.5f);
            }
            for (int pass = 0; pass < 3; ++pass) {
                auto soft3 = rows;
                for (std::size_t k = 1; k + 1 < kRows; ++k)
                    soft3[k] = .25f * (rows[k - 1] + 2.f * rows[k] + rows[k + 1]);
                rows = soft3;
            }
        }
        tones.bare = .5f * (average(-23, -14, 888, 897) + average(14, 23, 888, 897));
        tones.brow = glm::mix(average(-4, 4, 912, 916), tones.bare, .55f);
        tones.chin = average(-9, 9, 865.5f, 867.5f);
        const float e = face.eye;
        tones.lid = .5f * (average(-e - 4, -e + 4, 914, 915.5f) + average(e - 4, e + 4, 914, 915.5f));
        tones.lips = average(-5, 5, 871, 873);
        // Take the colour of the eye from below the pupil, away from the
        // reflected window and the shadow of the lashes.
        Vec3 iris(0);
        for (const float side : {-1.f, 1.f})
            for (int k = 0; k < 9; ++k) {
                const float angle = -kPi * (.06f + .11f * static_cast<float>(k));
                const float y = side * e + 2.05f * std::cos(angle);
                iris += photo(project(y, kEyeHeight + 1.9f * std::sin(angle)));
            }
        iris /= 18.f;
        const float light = std::max(8.f, (iris.x + iris.y + iris.z) / 3);
        tones.iris = glm::clamp((iris - .28f * light) * 1.35f, Vec3(14), Vec3(190));
        tones.iris *= std::max(1.f, 50 / light);
        for (std::size_t kind = 0; kind < 2; ++kind) {
            Vec3 sum(0);
            for (int k = 0; k < 64; ++k)
                sum += photo(patchAt(
                    kind, {(static_cast<float>(k % 8) + .5f) / 8, (static_cast<float>(k / 8) + .5f) / 8}));
            tones.patch[kind] = glm::max(sum / 64.f, Vec3(6));
        }
    }

    // Skin outside the photograph. Its pores, freckles and stubble come from
    // two clean areas of the same face, folded so they never show an edge.
    Vec3 extension(Vec3 p, float turn, float grain) const {
        const float a = std::abs(p.y);
        const auto& rows = tones.side[p.y > 0 ? 1 : 0];
        const float k = std::clamp((p.z - 864) / 1.75f, 0.f, static_cast<float>(kRows) - 1.001f);
        const auto i = static_cast<std::size_t>(k);
        const auto local = glm::mix(rows[i], rows[i + 1], k - static_cast<float>(i));
        // A beard ends ahead of the ear. So does the shade at the picture's edge.
        auto c = glm::mix(tones.bare, local, ramp(-2, 24, p.x));
        c = glm::mix(c, tones.chin, ramp(869, 862, p.z) * ramp(22, 8, a) * ramp(24, 40, p.x));
        c = glm::mix(c, tones.brow, ramp(902, 919, p.z));
        const float throat = std::max(ramp(857, 846, p.z), ramp(34, 14, p.x) * ramp(882, 866, p.z));
        c = glm::mix(c, tones.bare * .95f, .88f * throat);
        const float light = 1 - .05f * ramp(30, 45, a) + .05f * grain;
        if (!sheet)
            return c * light;
        const float s = 46 * turn;
        const Vec2 q(std::abs(std::remainder(s / 9.7f + .17f * std::sin(.29f * p.z), 2.f)),
                     std::abs(std::remainder(p.z / 9.1f + .16f * std::sin(.23f * s), 2.f)));
        const float bristle = ramp(886, 878, p.z) * ramp(4, 20, p.x);
        Vec3 detail(0);
        if (bristle < 1)
            detail += (1 - bristle) * photo(patchAt(0, q)) / tones.patch[0];
        if (bristle > 0)
            detail += bristle * photo(patchAt(1, q)) / tones.patch[1];
        return c * light * glm::mix(Vec3(1), glm::clamp(detail, Vec3(.62f), Vec3(1.4f)), .55f);
    }

    Vec3 pigment(Vec3 p, Vec3 n, float grain) const {
        const float a = std::abs(p.y), turn = std::atan2(p.y, p.x - kAxis);
        const float reach = earReach(p);
        const float stands = reach < 1.1f ? glm::distance(p, kCentre) - skullAt(p - kCentre) : 0;
        const float bristle = std::sin(58 * turn + .3f * p.z) + .6f * std::sin(131 * turn - .21f * p.z);
        const float roots =
            p.z < 862 ? 0 : ramp(-2.2f, 2.1f, p.z - hairline(turn) + .9f * bristle) * ramp(1.6f, .5f, stands);
        const auto scalp = face.hair * (.60f + .05f * bristle + .16f * grain);
        if (roots > .985f)
            return scalp;

        // Slide the sample off the photographed opening near either margin.
        const float e = a - face.eye;
        const bool lids =
            p.x > 43 && std::abs(p.z - kEyeHeight) < 10 && e > upper.front().x - 2 && e < upper.back().x + 2;
        float height = p.z, edge = 10;
        bool above = false;
        if (lids) {
            const float top = margin(upper, e), bottom = margin(lower, e);
            above = p.z > .5f * (top + bottom);
            edge = std::max(0.f, above ? p.z - top : bottom - p.z);
            height += (above ? .55f : -.55f) * square(std::max(0.f, 1 - edge / 4));
        }
        const float facing = std::max(ramp(.10f, .38f, n.x), ramp(17, 12, a) * ramp(44, 50, p.x));
        float cover = 0;
        Vec3 colour(0);
        if (sheet) {
            const auto uv = project(p.y, height);
            cover = facing * ramp(.488f, .400f, std::abs(uv.x - .5f)) * ramp(0, .05f, uv.y) *
                    ramp(.996f, .93f, uv.y);
            if (cover > 0)
                colour = photo(uv);
        } else {
            cover = facing * ramp(38, 27, a) * ramp(936, 924, p.z) * ramp(850, 858, p.z);
            if (cover > 0)
                colour = face.paint(p.y, height, grain);
        }
        if (cover < 1)
            colour = glm::mix(extension(p, turn, grain), colour, cover);
        const float flush = face.flush * soft((a - 26) / 18, (p.z - 893) / 18);
        colour *= glm::mix(Vec3(1), Vec3(1.03f, .95f, .94f), .6f * flush);
        if (lids && edge < 2) {
            colour = glm::mix(colour, tones.lid, .5f * ramp(1.6f, .2f, edge));
            const float along = ramp(upper.front().x + 1, upper.front().x + 5, e) *
                                ramp(upper.back().x + 1, upper.back().x - 1, e);
            if (above)
                colour = glm::mix(colour, face.skin * .17f,
                                  (face.gown ? .78f : .58f) * along * line(edge - .15f, .75f + .2f * grain));
            else
                colour = glm::mix(colour, tones.bare * Vec3(1.02f, .82f, .79f), .4f * line(edge - .1f, .7f));
        }
        if (reach < 1.1f) {
            colour *= glm::mix(Vec3(1), Vec3(1.01f, .87f, .83f), ramp(.8f, 3, stands));
            colour *= 1 - .48f * ramp(-.5f, -4, stands) * ramp(.9f, .6f, reach);
        }
        return glm::mix(colour, scalp, .95f * roots);
    }

    // ---- Atlas. Chart coordinates are in units of a 512 texel sheet ----

    static core::Rgba8 pixel(Vec3 c, float alpha = 255) {
        const auto byte = [](float f) { return static_cast<u8>(std::clamp(f, 0.f, 255.f)); };
        return {byte(c.x), byte(c.y), byte(c.z), byte(alpha)};
    }

    // Spend most columns between the two cheekbones and most rows from the
    // chin to the brow. The hair hides the coarser back of the chart.
    static Vec2 frontUv(float turn, float z) {
        const float degrees = std::abs(turn) * (180 / kPi);
        // A quad over the crown can pass far beyond the nape. Hold it at the
        // edge of the sheet, where the whole scalp is the colour of the roots.
        const float across = std::min(171.5f, 2.644f * degrees - 2.444f * climb(24, 84, degrees));
        const float height =
            1.1f * (std::max(z, 840.f) - 840) + 1.714f * (climb(852, 866, z) - climb(926, 946, z));
        return {338 + std::copysign(across, turn), 163 + height};
    }

    Vec2 sideUv(Vec3 p) const {
        return {21 + (p.x - ear.x) * 16 / earSpan.x, 112 + (p.z - ear.y) * 39 / earSpan.y};
    }

    // Double the sheet so the photographs keep their own resolution. Clothes
    // and hands address it in normalised coordinates and stay where they were.
    void enlarge() const {
        auto& old = actor.surface.picture;
        core::Image image(kAtlas, kAtlas);
        std::ranges::fill(image.pixels(), pixel(tones.bare));
        // The second nearest texel of the old sheet along one axis.
        const auto beside = [](u32 i, u32 limit) {
            if (i % 2 == 1)
                return std::min(i / 2 + 1, limit - 1);
            return std::max(i / 2, 1u) - 1;
        };
        for (u32 y = 0; y < kAtlas; ++y) {
            if (y >= 128 && y < 320)
                continue;
            const u32 width = y < 128 ? kAtlas : 328;
            const u32 row = y / 2, other = beside(y, old.height());
            for (u32 x = 0; x < width; ++x) {
                const auto a = old.at(x / 2, row), b = old.at(beside(x, old.width()), row);
                const auto c = old.at(x / 2, other), d = old.at(beside(x, old.width()), other);
                const auto blend = [&](u8 core::Rgba8::* lane) {
                    return static_cast<u8>((9 * a.*lane + 3 * b.*lane + 3 * c.*lane + d.*lane + 8) / 16);
                };
                auto& texel = image.at(x, y);
                texel.r = blend(&core::Rgba8::r);
                texel.g = blend(&core::Rgba8::g);
                texel.b = blend(&core::Rgba8::b);
                texel.a = 255;
            }
        }
        old = std::move(image);
    }

    // Evaluate the pigment at the actual point of the surface under each
    // texel, so that no feature depends on how the charts are laid out.
    void paintSkin(const std::vector<Patch>& patches) const {
        auto& image = actor.surface.picture;
        constexpr int size = static_cast<int>(kAtlas);
        std::vector<float> outermost(std::size_t{kAtlas} * kAtlas, Relief::kEmpty);
        u32 random = 49;
        for (const auto& patch : patches) {
            std::array<Vec2, 3> uv;
            for (std::size_t k = 0; k < 3; ++k)
                uv[k] = patch.uv[k] * (static_cast<float>(kAtlas) / 512) - .5f;
            const u32 a = patch.point[0], b = patch.point[1], c = patch.point[2];
            scan(uv[0], uv[1], uv[2], size, size, [&](int x, int y, Vec3 w) {
                // Keep the charts inside their own panels.
                if (patch.side ? (x >= 84 || y < 128 || y >= 320) : (x < 328 || y < 320 || y >= 904))
                    return;
                const auto p = w.x * points[a] + w.y * points[b] + w.z * points[c];
                const float height = patch.side ? p.y : glm::length(Vec2(p.x - kAxis, p.y));
                auto& nearest = outermost[static_cast<std::size_t>(y * size + x)];
                if (height <= nearest)
                    return;
                nearest = height;
                random = random * 1664525u + 1013904223u;
                const float grain = static_cast<float>(random >> 8) / 16777216.f - .5f;
                const auto n = smoothNormal(w.x * normals[a] + w.y * normals[b] + w.z * normals[c]);
                image.at(static_cast<u32>(x), static_cast<u32>(y)) = pixel(pigment(p, n, grain));
            });
        }
        // Extend each chart into its gutter for the filter and the mip levels.
        const auto spread = [&](int left, int top, int right, int bottom) {
            std::vector<std::size_t> reached;
            for (int pass = 0; pass < 4; ++pass) {
                reached.clear();
                for (int y = top; y < bottom; ++y) {
                    for (int x = left; x < right; ++x) {
                        const auto i = static_cast<std::size_t>(y * size + x);
                        if (outermost[i] != Relief::kEmpty)
                            continue;
                        Vec3 sum(0);
                        float n = 0;
                        const auto add = [&](int column, int row) {
                            if (column < left || column >= right || row < top || row >= bottom ||
                                outermost[static_cast<std::size_t>(row * size + column)] == Relief::kEmpty)
                                return;
                            const auto p = image.at(static_cast<u32>(column), static_cast<u32>(row));
                            sum += Vec3(p.r, p.g, p.b);
                            ++n;
                        };
                        add(x - 1, y);
                        add(x + 1, y);
                        add(x, y - 1);
                        add(x, y + 1);
                        if (n == 0)
                            continue;
                        image.pixels()[i] = pixel(sum / n);
                        reached.push_back(i);
                    }
                }
                for (const auto i : reached)
                    outermost[i] = 0;
            }
        };
        spread(0, 128, 84, 320);
        spread(328, 320, size, 904);
    }

    Vec3 eyeTone(float side, float e, float h, float grain) const {
        const float r = std::hypot(e, h), angle = std::atan2(h, side * e);
        const float wave = std::sin(7 * angle + .7f * r) + .42f * std::sin(13 * angle - r);
        const float fibres =
            std::sin(41 * angle + 1.3f * wave - .8f * r) + .6f * std::sin(67 * angle + 1.7f * r);
        const float collar = ramp(1.35f, 2.35f, r + .11f * wave);
        Vec3 iris = glm::mix(tones.iris * Vec3(1.30f, 1.06f, .80f), tones.iris, collar);
        iris *= 1.10f - .07f * h + .10f * fibres * ramp(1.2f, 1.9f, r) + .12f * grain;
        iris *= 1 - .52f * ramp(2.55f, 3.3f, r + .05f * wave);
        iris = glm::mix(Vec3(9, 8, 10), iris, ramp(1.12f, 1.38f, r));
        auto white = glm::mix(Vec3(206, 200, 192), Vec3(176, 143, 133), ramp(4, 8.6f, std::abs(e)));
        const float vein = std::abs(std::sin(1.9f * h + 1.4f * std::sin(.9f * e + side) + 2 * side));
        white = glm::mix(white, Vec3(184, 104, 94), .26f * ramp(.9f, 1, vein) * ramp(4.6f, 8, std::abs(e)));
        white = glm::mix(white, Vec3(168, 92, 84), ramp(upper.front().x + 2.4f, upper.front().x + .4f, e));
        // Both lids shade the globe, the upper one far more.
        const float top = margin(upper, e) - kEyeHeight, bottom = margin(lower, e) - kEyeHeight;
        const float light = .95f - .44f * ramp(2.6f, -.4f, top - h) - .16f * ramp(1.2f, -.2f, h - bottom);
        return glm::mix(iris, white, ramp(3.12f, 3.62f, r + .04f * wave)) * light;
    }

    // Corneas on either side. Between them, one narrow column for each kind
    // of cavity, darkening inwards, and a little enamel and tongue.
    void paintEyes() const {
        auto& image = actor.surface.picture;
        u32 random = 77;
        for (u32 y = 904; y < kAtlas; ++y) {
            const float row = .5f * (static_cast<float>(y) + .5f);
            for (u32 x = 328; x < kAtlas; ++x) {
                const float column = .5f * (static_cast<float>(x) + .5f) - 338;
                random = random * 1664525u + 1013904223u;
                const float grain = static_cast<float>(random >> 8) / 16777216.f - .5f;
                Vec3 c;
                if (std::abs(column) >= 12) {
                    const float side = column < 0 ? -1.f : 1.f;
                    c = eyeTone(side, (std::abs(column) - 87) / 7.4f, (row - 482) / 5.2f, grain);
                } else if (column >= 4) {
                    c = glm::mix(Vec3(174, 101, 91), Vec3(66, 28, 26), ramp(456, 505, row));
                } else if (column >= -4) {
                    c = glm::mix(tones.bare * Vec3(.55f, .37f, .33f), Vec3(22, 9, 8), ramp(456, 488, row));
                } else if (row < 491) {
                    c = glm::mix(tones.lips * .66f, Vec3(33, 11, 14), ramp(457, 477, row));
                } else {
                    c = row < 501 ? Vec3(197, 184, 161) * (1 + .05f * grain)
                                  : Vec3(151, 76, 72) * (1 + .12f * grain);
                }
                image.at(x, y) = pixel(c);
            }
        }
    }

    // V runs from the free ends of a lock to its roots. Every fibre has its
    // own dye and its own length, and tapers to a point at both ends.
    void paintHair() const {
        auto& image = actor.surface.picture;
        std::array<float, 512> dyes;
        u32 random = variant * 1664525u + 1013904223u;
        for (auto& dye : dyes) {
            random = random * 1664525u + 1013904223u;
            dye = static_cast<float>(random >> 8) / 8388608.f - 1;
        }
        for (u32 y = 128; y < 320; ++y) {
            const float v = (static_cast<float>(y) + .5f - 136) / 172;
            for (u32 x = 84; x < kAtlas; ++x) {
                const auto u = static_cast<float>(x);
                const float strand = (u + 1.9f * std::sin(.043f * u + 4 * v)) / 2.3f;
                const auto i = static_cast<std::size_t>(strand);
                const float across = std::abs(fraction(strand) - .5f);
                const float fibre = dyes[i % 512], group = dyes[(i / 7 * 11 + 5) % 512];
                const float length = .5f + .5f * dyes[(i * 5 + 91) % 512];
                const float tone =
                    .80f + .15f * fibre + .11f * group - .16f * across + .07f * ramp(.9f, .2f, v);
                const float bleached = .55f * std::max(0.f, fibre + .3f * group);
                const auto c = face.hair * tone + Vec3(24, 20, 15) * bleached;
                const float tip = v - .02f - .26f * square(length);
                const float root = .99f - .06f * length - v;
                const float width = .62f * std::min(ramp(0, .10f, tip), ramp(0, .05f, root));
                image.at(x, y) = pixel(c, 255 * (.5f + 2.3f * (width - across - .02f)));
            }
        }
    }

    // The exposed neck belongs to the figure. Fade its panel into the skin of
    // this jaw at the height where the two surfaces meet.
    void paintThroat() const {
        auto& image = actor.surface.picture;
        u32 random = 131;
        for (u32 x = 32; x < 328; ++x) {
            const float column = .5f * (static_cast<float>(x) + .5f);
            const float angle = kPi * std::clamp((column - 19.5f) / 140, 0.f, 1.f);
            const float c = std::cos(angle), s = std::sin(angle);
            const ThroatBand band(angle, face.gown);
            const auto normal = glm::normalize(Vec3(c, s, -.5f));
            const Vec3 contact(3 + 31 * c, 34 * s, std::min(band.contact, 866.f));
            const auto rim = pigment(contact, normal, 0);
            for (u32 y = 576; y < 768; ++y) {
                const float row = std::clamp((.5f * (static_cast<float>(y) + .5f) - 291.5f) / 89, 0.f, 1.f);
                const float z = std::lerp(band.start, band.contact + 6, row);
                random = random * 1664525u + 1013904223u;
                const float grain = static_cast<float>(random >> 8) / 16777216.f - .5f;
                const float bend = z - 4 * (1 - c);
                const float fold =
                    soft((bend - 826) / 2.7f, angle / 1.6f) + .76f * soft((bend - 837) / 2.1f, angle / 1.3f);
                const auto base = tones.bare * (.95f - .1f * ramp(825, 799, z) - .03f * fold);
                const float shadow = .07f * soft((z - band.contact + 4) / 20, (angle - 1.28f) / 1.38f);
                const auto skin = glm::mix(base, rim, .94f * ramp(band.contact - 24, band.contact, z));
                image.at(x, y) = pixel(skin * (1 + .06f * grain - shadow));
            }
        }
    }

    // ---- Mesh ----

    bool belowSeam(std::size_t i) const {
        const float off = points[i].z - seam(points[i].y);
        // Where the lips touch, tell them apart by the way they face.
        return std::abs(off) > 1.4f ? off < 0 : normals[i].z > 0;
    }

    // The mandible turns about the condyles. Both corners of the mouth take an
    // even share, so the opening tapers and the cheeks stretch beside it.
    float jawWeight(std::size_t i) const {
        const auto p = points[i];
        if (p.x < 6 || p.z > 890 || tissue[i] == Tissue::Nostril || tissue[i] == Tissue::Socket)
            return 0;
        const float arc = std::max(0.f, 1 - square(p.y / mouth));
        const float apart = arc * (.34f + .66f * arc);
        // Leave the front of the neck still where it enters the collar.
        const float cheek = ramp(889, 861, p.z) * ramp(13, 42, p.x);
        const float split = belowSeam(i) ? 1.f : 0.f;
        const float lips = glm::mix(cheek, split, apart);
        if (tissue[i] == Tissue::Mouth)
            return glm::mix(lips, ramp(882, 866, p.z), ramp(.3f, .85f, recess[i]));
        return lips;
    }

    float finish(std::size_t i) const {
        const auto p = points[i];
        const float a = std::abs(p.y), ahead = ramp(40, 52, p.x);
        if (tissue[i] == Tissue::Mouth || tissue[i] == Tissue::Socket)
            return .48f;
        const float wet = soft(a / (mouth + 2), (p.z - seam(p.y)) / 6) * ahead;
        const float shine = soft(a / 19, (p.z - 938) / 19) + soft(a / 10, (p.z - noseTip) / 17);
        const float underside = ramp(-.35f, -.85f, normals[i].z) * ramp(872, 862, p.z);
        return .63f - .09f * wet - .05f * std::min(1.f, shine) * ahead + .20f * underside;
    }

    std::vector<Patch> emit() {
        auto& mesh = actor.surface;
        const float scale = actor.rig.height / 1000;
        constexpr u32 none = ~0u;
        std::array<std::vector<u32>, ChartCount> slots;
        for (auto& slot : slots)
            slot.assign(points.size(), none);
        std::vector<Patch> patches;
        patches.reserve(2 * source.quads.size());

        const auto vertex = [&](Chart chart, u32 i, Vec2 uv) {
            auto& slot = slots[chart][i];
            if (slot != none)
                return slot;
            slot = static_cast<u32>(mesh.positions.size());
            mesh.positions.push_back(points[i] * scale);
            mesh.normals.push_back(normals[i]);
            mesh.uvs.push_back(uv / 512.f);
            const float blink = blinkWeight(points[i]), jaw = jawWeight(i);
            const auto moving = blink > 0 ? Tip : jaw > 0 ? Neck : Head;
            const float still = moving == Head ? 0 : 1 - std::max(blink, jaw);
            actor.skin.emplace_back(moving, Head, still, finish(i), 0.f, ActorMaterial::Skin);
            return slot;
        };
        for (const auto& q : source.quads) {
            const auto has = [&](Tissue kind) {
                return std::ranges::any_of(q, [&](u16 i) { return tissue[i] == kind; });
            };
            std::array<Vec2, 4> uv;
            Chart chart = Front;
            if (has(Tissue::Mouth) || has(Tissue::Nostril) || has(Tissue::Socket)) {
                chart = has(Tissue::Mouth) ? Mouth : has(Tissue::Nostril) ? Nostril : Socket;
                const float column = chart == Mouth ? 330.f : chart == Nostril ? 338.f : 346.f;
                const float length = chart == Mouth ? 32.f : 50.f;
                for (std::size_t k = 0; k < 4; ++k) {
                    const float across = std::clamp(points[q[k]].y, -20.f, 20.f);
                    uv[k] = {column + .06f * across, 457 + length * recess[q[k]]};
                }
            } else if (std::ranges::all_of(q, [&](u16 i) { return earReach(points[i]) < 1.12f; })) {
                chart = Side;
                for (std::size_t k = 0; k < 4; ++k)
                    uv[k] = sideUv(points[q[k]]);
            } else {
                std::array<float, 4> turn;
                for (std::size_t k = 0; k < 4; ++k)
                    turn[k] = std::atan2(points[q[k]].y, points[q[k]].x - kAxis);
                // Close the chart at the nape on a second copy of its edge.
                if (std::ranges::max(turn) - std::ranges::min(turn) > kPi) {
                    chart = Wrapped;
                    for (auto& t : turn)
                        t += t < 0 ? 2 * kPi : 0;
                }
                for (std::size_t k = 0; k < 4; ++k)
                    uv[k] = frontUv(turn[k], points[q[k]].z);
            }
            const auto add = [&](std::size_t a, std::size_t b, std::size_t c) {
                if (q[a] == q[b] || q[b] == q[c] || q[a] == q[c])
                    return;
                for (const auto k : {a, b, c})
                    mesh.indices.push_back(vertex(chart, q[k], uv[k]));
                // Both ears share one panel. Paint it from the left one.
                if (chart <= Side && (chart != Side || points[q[a]].y > 0))
                    patches.push_back({{q[a], q[b], q[c]}, {uv[a], uv[b], uv[c]}, chart == Side});
            };
            const auto d0 = points[q[2]] - points[q[0]], d1 = points[q[3]] - points[q[1]];
            if (glm::dot(d0, d0) <= glm::dot(d1, d1)) {
                add(0, 1, 2);
                add(0, 2, 3);
            } else {
                add(0, 1, 3);
                add(1, 2, 3);
            }
        }
        return patches;
    }

    void eyes() {
        for (const float side : {-1.f, 1.f}) {
            const auto centre = eyeCentre(side, face.eye);
            const auto begin = actor.surface.normals.size();
            shell(actor, 14, 36, [&](float u, float v) {
                const float turn = -2 * kPi * u, tilt = 1.28f * v;
                const float rim = std::sin(tilt), off = globe * rim;
                const Vec3 d(std::cos(tilt), rim * std::cos(turn), rim * std::sin(turn));
                const auto p = centre + d * globeAt(off);
                const float e = side * (p.y - centre.y), h = std::clamp(p.z - kEyeHeight, -5.3f, 5.3f);
                // The same joint shuts the lid. Limit how far it rolls the
                // globe, so that the iris stays behind the lower margin.
                const float room = std::min(p.z, kEyeHeight) - margin(lower, 0) + 2.3f;
                const float gaze = ramp(8.4f, 4.6f, off) * std::clamp(.92f * room / lidTravel(p), 0.f, .42f);
                return Sample{p,    Vec2(338 + side * (87 + 7.4f * e), 482 + 5.2f * h) / 512.f,
                              .27f, gaze,
                              0,    ActorMaterial::Cornea};
            });
            for (auto i = begin; i < actor.surface.normals.size(); ++i) {
                const auto d = actor.surface.positions[i] * (1000 / actor.rig.height) - centre;
                const float r = std::hypot(d.y, d.z);
                // A steeper optical dome keeps one catchlight on each iris.
                const auto dome = glm::normalize(Vec3(3.8f, d.y - .18f * side, d.z));
                actor.surface.normals[i] = glm::normalize(glm::mix(glm::normalize(d), dome, ramp(6, 3, r)));
                actor.skin[i].roughness += .19f * ramp(2.4f, 4, r);
            }
        }
    }

    void teeth() {
        for (const bool below : {false, true}) {
            shell(
                actor, 2, 72,
                [&](float u, float v) {
                    const float y = 12.2f * (2 * u - 1);
                    const float gap = std::pow(1 - std::abs(std::sin(kPi * y / 4.5f)), 6.f);
                    const float edge = below ? 872.5f - .5f * gap : 873.5f + .8f * gap;
                    const float z = below ? glm::mix(865.5f, edge, v) : glm::mix(edge, 880.f, v);
                    const float x = lipDepth - (below ? 6.6f : 5.4f) - .052f * y * y - .45f * gap;
                    const Vec2 uv((330 + .1f * y) / 512, 496.f / 512);
                    return Sample{{x, y, z}, uv, .36f, 0, below ? 1.f : 0.f};
                },
                false);
        }
        shell(actor, 8, 20, [&](float u, float v) {
            const float turn = 2 * kPi * u, tilt = kPi * (v - .5f);
            const float flat = std::cos(tilt), groove = .7f * soft(std::sin(turn) * flat / .35f, 0);
            return Sample{{lipDepth - 17 + 10 * std::cos(turn) * flat, 8 * std::sin(turn) * flat,
                           867.4f + 3.5f * std::sin(tilt) - groove * std::max(0.f, std::sin(tilt))},
                          {330.f / 512, 506.f / 512},
                          .45f,
                          0,
                          1};
        });
    }

    // ---- Hair ----

    // Comb individual tapered locks over the measured skull. Each one leaves
    // the scalp at its root and lies over those which start ahead of it.
    void comb() {
        struct Cut {
            int count, rows;
            float length, width, volume;
        };
        const Hair style(face, variant, covered);
        const bool tied = face.gown && !style.loose && !covered;
        const bool crop = covered || style.cropped;
        const Cut cut = covered         ? Cut{120, 4, 13, 5.2f, .8f}
                        : style.cropped ? Cut{420, 4, 13, 4.6f, 2.1f}
                        : tied          ? Cut{210, 10, 140, 7, 2.5f}
                        : style.bob     ? Cut{240, 10, 110, 7.4f, 4.4f}
                        : style.loose   ? Cut{240, 12, 190, 7.8f, 4.2f}
                        : style.swept   ? Cut{290, 8, 36, 5.8f, 4.1f}
                                        : Cut{310, 7, 26, 5.4f, 3.8f};
        u32 random = variant * 2654435761u + 977;
        const auto next = [&] {
            random = random * 1664525u + 1013904223u;
            return static_cast<float>(random >> 8) / 16777216.f;
        };
        const auto surface = [&](Vec3 d) {
            return kCentre + d * (skullAt(d) / std::max(.001f, glm::length(d)));
        };
        const auto whorl = surface({-.62f, .12f * style.direction, .78f});
        const auto nape = surface({-1, 0, -.27f});
        const Vec3 knot(nape.x - 4, 1.5f * style.direction, 909);
        const float parting = 38 * std::sin(style.part);
        const auto flow = [&](Vec3 p, Vec3 d) {
            const float top = ramp(.1f, .85f, d.z);
            const float off = p.y - parting * ramp(-42, 24, p.x);
            const float side = off / (std::abs(off) + 3);
            if (tied)
                return glm::normalize(knot - p) + Vec3(0, 0, .3f * ramp(0, 34, p.x));
            if (crop)
                return glm::normalize(p - whorl + Vec3(.01f)) + Vec3(.12f, 0, -.45f);
            if (style.loose)
                return Vec3(-.30f - .8f * ramp(940, 920, p.z), 1.1f * side, -.8f);
            if (style.swept)
                return Vec3(-1, .5f * style.direction * top, -.25f);
            return Vec3(.62f * ramp(8, 42, p.x) * top - .24f * (1 - top), side, -.6f);
        };

        auto& mesh = actor.surface;
        const float scale = actor.rig.height / 1000;
        const float step = cut.length > 60 ? 3.f : 1.5f;
        std::vector<Vec3> path;
        int placed = 0;
        // A low discrepancy sequence spaces the roots without visible rows.
        for (u32 n = 1; placed < cut.count && n < 6000; ++n) {
            const float turn = (2 * fraction(static_cast<float>(n) * .7548777f) - 1) * kPi;
            const float rise = 1.85f * fraction(static_cast<float>(n) * .5698403f) - .85f;
            const float flat = std::sqrt(1 - rise * rise);
            const auto root = surface({flat * std::cos(turn), flat * std::sin(turn), rise});
            const float above = root.z - hairline(std::atan2(root.y, root.x - kAxis));
            if (above < .6f + 1.7f * next() || (covered && root.z > 938) || earReach(root) < 1)
                continue;

            path.assign(1, root);
            const float length = cut.length * (.78f + .44f * next()), phase = 2 * kPi * next();
            const float bias = .3f * (next() - .5f), hem = style.length + 7 * next();
            const float limit = (crop ? 934.f : 929.f) + 5 * next();
            float run = 0;
            while (run < length && path.size() < 80) {
                const auto at = path.back();
                const auto d = glm::normalize(at - kCentre);
                auto pull = flow(at, d);
                pull = glm::normalize(pull - d * glm::dot(pull, d) + Vec3(1e-4f));
                pull += glm::cross(d, pull) * (bias + .14f * std::sin(phase + .11f * run));
                auto to = at + step * glm::normalize(pull);
                // Loose hair hangs from the widest part of the head.
                const bool falls = style.loose && at.z < ear.y + 5;
                if (falls) {
                    const float curl = style.bob ? .34f * ramp(890, 866, at.z) : .03f;
                    const auto out = glm::normalize(Vec3(at.x - kAxis, at.y, 0));
                    const Vec3 aside(-out.y, out.x, 0);
                    const float wave = .5f * bias + .12f * std::sin(phase + .06f * run);
                    to = at + step * glm::normalize(Vec3(0, 0, -1) - curl * out + wave * aside);
                }
                const auto away = to - kCentre;
                if (!falls || glm::length(away) < skullAt(away))
                    to = surface(away);
                if (const float reach = earReach(to); reach < 1.2f) {
                    if (crop || (!style.loose && !style.swept && !tied))
                        break;
                    // Tuck the sides over and behind the ear.
                    const Vec2 off(to.x - ear.x, to.z - ear.y);
                    const auto edge = ear + off * (1.2f / std::max(.05f, reach));
                    to = {edge.x, to.y, edge.y};
                    if (!falls)
                        to = surface(to - kCentre);
                }
                if (to.x > 30 && to.z < limit)
                    break;
                if (style.loose && to.z < hem)
                    break;
                if (!style.loose && !tied && to.x <= 30 &&
                    to.z < hairline(std::atan2(to.y, to.x - kAxis)) - 2.5f)
                    break;
                if (tied && glm::distance(to, knot) < 12)
                    break;
                path.push_back(to);
                run += step;
            }
            if (path.size() < 4)
                continue;
            ++placed;

            const float lift = cut.volume * (.75f + .5f * next()), width = cut.width * (.8f + .4f * next());
            const float crest = style.swept && !style.loose && !tied ? 3.2f * ramp(16, 42, root.x) : 0;
            const float column = 52 + 430 * next(), rough = .67f + .07f * next();
            const auto last = path.size() - 1;
            for (int j = 0; j <= cut.rows; ++j) {
                const float t = static_cast<float>(j) / static_cast<float>(cut.rows);
                const float along = t * static_cast<float>(last);
                const auto i = std::min(last - 1, static_cast<std::size_t>(along));
                const auto p = glm::mix(path[i], path[i + 1], along - static_cast<float>(i));
                const auto tangent = smoothNormal(path[std::min(last, i + 2)] - path[i ? i - 1 : 0]);
                const auto level = glm::normalize(Vec3(p.x - kAxis, p.y, 0) + Vec3(-1e-3f, 0, 0));
                auto out = glm::mix(glm::normalize(p - kCentre), level, ramp(914, 892, p.z));
                out = smoothNormal(out - tangent * glm::dot(out, tangent));
                const auto across = glm::cross(tangent, out);
                const float height = lift * (.10f + .90f * ramp(0, .42f, t)) * (1 - .30f * ramp(.7f, 1, t)) +
                                     crest * soft((t - .30f) / .46f, 0);
                const float half = .5f * width * glm::mix(1.f, .42f, t * t) * (.7f + .3f * ramp(0, .2f, t));
                for (int c = -1; c <= 1; ++c) {
                    const auto f = static_cast<float>(c);
                    const auto k = static_cast<u32>(mesh.positions.size());
                    const auto at = p + out * (height - .18f * half * f * f) + across * (f * half);
                    mesh.positions.push_back(at * scale);
                    mesh.normals.push_back(glm::normalize(out + .42f * f * across));
                    mesh.uvs.push_back(Vec2(column + .95f * width * (f + 1), 154.5f - 86 * t) / 512.f);
                    actor.skin.emplace_back(Head, Head, 0.f, rough, 0.f, ActorMaterial::Hair);
                    if (j > 0 && c > -1)
                        mesh.indices.insert(mesh.indices.end(), {k - 4, k - 3, k, k - 4, k, k - 1});
                }
            }
        }
        if (!tied)
            return;
        // Gather the ends in a low coil against the nape.
        shell(actor, 18, 48, [&](float u, float v) {
            const float turn = v * kPi, a = u * 2 * kPi + (6.f / 7) * turn;
            const float r = std::sin(turn) * (1 + .059f * std::sin(7 * a - 6 * turn));
            const Vec3 p(knot.x - 1 - 17 * std::cos(turn) + 5 * soft(v / .14f, 0) -
                             .87f * std::sin(7 * a - 6 * turn) * r,
                         19 * r * std::cos(a) + knot.y, knot.z + 18 * r * std::sin(a));
            return Sample{p, {(52 + 440 * u) / 512, (100 + 46 * v) / 512}, .71f, 0, 0, ActorMaterial::Hair};
        });
    }

    void build() {
        measure();
        shape();
        seatEyes();
        normals = surfaceNormals(points);
        mapSkull();
        drawBrim();
        matchTones();
        enlarge();
        paintSkin(emit());
        paintEyes();
        paintHair();
        paintThroat();
        eyes();
        teeth();
        comb();
    }
};
