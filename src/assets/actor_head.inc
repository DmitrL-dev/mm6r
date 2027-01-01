// An anatomical head, bound to the facial rig shared by all residents. Included
// by actor_face.cpp inside its unnamed namespace.
//
// The supplied mesh is neutral. Everything else is measured from it here: the
// margins of the lids, the cavities, the ears and the skull beneath the hair.
// No vertex numbers are stored, so the mesh can be replaced by a better one.

float luma(Vec3 c) {
    return glm::dot(c, Vec3(.30f, .59f, .11f));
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
    const float share = 1 / area;
    const auto low = glm::min(a, glm::min(b, c)), high = glm::max(a, glm::max(b, c));
    const int left = std::max(0, static_cast<int>(std::ceil(low.x)));
    const int right = std::min(width - 1, static_cast<int>(std::floor(high.x)));
    const int top = std::max(0, static_cast<int>(std::ceil(low.y)));
    const int bottom = std::min(height - 1, static_cast<int>(std::floor(high.y)));
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const Vec2 d = Vec2(x, y) - a;
            const float s = (d.x * v.y - d.y * v.x) * share, t = (u.x * d.y - u.y * d.x) * share;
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

// How much beard each of them wears, from none to a full one.
constexpr std::array<float, 16> kBeards{0, 0, 0, 0, .5f, 1, 1, .6f, 0, 0, 0, 0, .7f, .15f, 1, .5f};

struct AnatomicalHead {
    enum class Tissue : u8 { Skin, Mouth, Nostril, Socket };
    // Six copies of a vertex at most, one for each chart which shows it.
    enum Chart : u8 { Front, Wrapped, Side, Mouth, Nostril, Socket, ChartCount };

    static constexpr float kSeam = 874;       // between the lips
    static constexpr float kEyeDepth = 44.6f; // centre of each globe
    static constexpr float kAxis = SkullMap::kAxis;
    static constexpr Vec3 kCentre = SkullMap::kCentre;
    static constexpr std::size_t kRows = 24;

    Actor& actor;
    const HeadSculpt& source;
    const Face& face;
    const core::Image* sheet;
    u32 tile, variant;
    bool covered;
    u32 zoom; // texels of the atlas to one unit of the charts

    // The build of this skull, from -1 to 1. The shared settings of a face
    // leave it alone, and without it every head has the same silhouette.
    struct Frame {
        float breadth, vault, occiput, slope, hollow, hump, length;
    } frame{};
    float plump = 0;    // of the lips
    float beard = 0;    // from none to a full one
    bool elder = false; // the third column of either sheet
    // The colours of the hair, of its roots among the skin and of the beard.
    Vec3 dye{0}, rootTone{0}, whisker{0};
    float fair = 0;     // from dark hair to fair
    float contrast = 1; // between two hairs
    SkullMap skull{};   // beneath the hair

    std::optional<Haircut> hair{};
    std::array<float, 512> noise{};

    std::vector<Vec3> points{}, normals{};
    std::vector<Tissue> tissue{};
    std::vector<float> recess{}; // zero at the opening of a cavity, one deep inside
    std::vector<u32> first{}, links{};
    std::vector<u32> collar{};          // matching figure vertex plus one, zero off the seam
    std::vector<float> yielding{};      // how far the skin above the seam gives way to it
    std::vector<Vec2> upper{}, lower{}; // lid margins, from the nose to the temple
    Vec2 ear{-1, 904}, earSpan{14, 20};
    Vec3 lobe{0};
    float globe = 9.4f, crown = 975;
    float noseTip = 893, noseLine = 886.5f, mouth = 14.6f, corner = 0, lipDepth = 63;

    // One portrait, cut out of its sheet and ready to be filtered.
    struct Plate {
        std::vector<Vec3> texels;
        u32 columns;
        Vec2 size, shift; // of the tile, which need not start on a texel
    } plate{};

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

    // Independent of the settings of the face, which use the same number.
    float trait(u32 kind) const {
        u32 h = (variant ^ 0x9e3779b9u) * 2654435761u + kind * 2246822519u;
        h = (h ^ (h >> 15)) * 2246822519u;
        h ^= h >> 13;
        return static_cast<float>(h >> 8) / 8388608.f - 1;
    }

    void inherit() {
        // A helmet has one size. Keep the skull beneath it close to the mean.
        const float room = covered ? .35f : 1.f;
        frame.breadth = room * trait(0);
        frame.vault = room * trait(1);
        frame.occiput = room * trait(2);
        frame.slope = trait(3);
        frame.hollow = trait(4);
        frame.hump = trait(5);
        frame.length = trait(6);
        elder = tile % 4 == 2;
        beard = face.gown ? 0.f : kBeards[tile % 16];
        plump = face.fullness - (face.gown ? .78f : .90f);
        u32 random = variant * 1664525u + 1013904223u;
        for (auto& value : noise) {
            random = random * 1664525u + 1013904223u;
            value = static_cast<float>(random >> 8) / 8388608.f - 1;
        }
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
        // The cranium. Its breadth and its length seldom go together.
        d.y += 2.3f * frame.breadth * ramp(27, 42, a) * ramp(850, 874, p.z);
        d.z += 3 * frame.vault * ramp(936, 972, p.z);
        d.x -= 3.2f * frame.occiput * ramp(-12, -44, p.x) * ramp(884, 914, p.z);
        const float recline = (face.gown ? .9f : 2.2f) + 1.5f * frame.slope;
        d.x -= recline * ramp(930, 962, p.z) * ramp(8, 40, p.x);
        // The lower face, with hollow cheeks and a softer jaw in old age.
        d.y += .9f * (face.jaw - .25f) * soft((p.z - 862) / 26, (p.x - 12) / 42) * ramp(8, 30, a);
        d.z -= 1.9f * frame.length * ramp(868, 857, p.z) * ramp(20, 44, p.x) * ramp(838, 850, p.z);
        const float gaunt = std::max(0.f, frame.hollow + (elder ? .5f : 0.f));
        d.y -= 1.7f * gaunt * soft((p.x - 33) / 20, (p.z - 883) / 14) * ramp(18, 30, a);
        if (elder)
            d.y += .9f * soft((p.x - 30) / 22, (p.z - 864) / 12) * ramp(16, 30, a);
        const float chin = soft(a / 18, (p.z - 857) / 14) * ahead;
        d.x += (1.1f * face.chin + .5f * heavy) * chin;
        d.z -= .3f * face.chin * chin;
        const float cheek = 1.15f * face.cheek + (face.gown ? .5f : -.15f);
        const float pad = soft(glm::length(Vec2((p.x - 36) / 27, (a - 33) / 21)), (p.z - 895) / 20);
        d.x += .5f * cheek * pad;
        d.y += .7f * cheek * pad;
        d.x += .8f * heavy * soft((a - 13) / 20, (p.z - 920) / 9) * ramp(36, 50, p.x);
        d.z += .55f * (face.arch - 2.7f) * soft((a - 23) / 13, (p.z - 921) / 9) * ramp(34, 46, p.x);

        const float drop = face.nose - (face.gown ? 891 : 889);
        d.z += drop * soft(a / 13, (p.z - noseTip + 1) / 15) * ramp(50, 60, p.x);
        d.x += 1.1f * (face.tip - 7.2f) * soft(a / 10, (p.z - noseTip) / 10) * ramp(54, 63, p.x);
        d.x += 1.5f * frame.hump * soft(a / 7, (p.z - 902) / 9) * ramp(50, 57, p.x);
        d.y += (.62f * (face.bridge - 8.4f) + .3f * heavy) * soft((a - 7) / 8, (p.z - noseTip - 1) / 18) *
               ramp(46, 56, p.x) * ramp(0, 3, a);

        const float e = a - 17.8f, h = p.z - kEyeHeight;
        const float orbit = glm::distance(p, eyeCentre(p.y, 17.8f));
        d.y += (face.eye - 17.8f) * ramp(23, 11.5f, orbit) * ramp(1, 7, a);
        // At rest the upper lid covers part of the iris. Keep the
        // corners in place and carry the fold with the free margin.
        const float lid = face.lid - (face.gown ? 3.04f : 2.82f);
        const float fissure = std::max(0.f, 1 - square(e / 9)) * ramp(46, 50, p.x);
        const float fold = ramp(-.55f, 1.6f, h) * ramp(9.f, 4.f, h);
        const float sill = ramp(.25f, -1.7f, h) * ramp(-7, -3.5f, h);
        d.z += fissure * ((.8f * lid - .60f) * fold + (.20f - .48f * lid) * sill);
        d.z += face.slant * e * ramp(12, 7, std::abs(e)) * ramp(9, 4, std::abs(h)) * ramp(42, 50, p.x);

        d.y +=
            a * (face.mouth / 14.9f - 1) * soft((p.z - kSeam) / 15, 0) * ramp(30, 16, a) * ramp(38, 52, p.x);
        const float lips = soft(a / 15, (p.z - kSeam) / 8) * ramp(52, 58, p.x);
        d.z += 1.3f * plump * (p.z - kSeam) * lips;
        d.x += 3 * plump * lips;
        // Close the air gap in the neutral sculpt without welding the
        // two lip loops. The lower lip can still follow the jaw in speech.
        const float seal = (1 - ramp(.7f, 3.3f, std::abs(p.z - kSeam))) * ramp(15, 8, a) * ramp(54, 61, p.x);
        d.z += .50f * seal * (1 - 2 * ramp(-1.3f, .15f, p.z - kSeam));
        d.z += .7f * face.expression * soft((a - mouth) / 8, (p.z - kSeam) / 8) * ramp(44, 54, p.x);
        return p + Vec3(d.x, side * d.y, d.z);
    }

    void shape() {
        points = source.points;
        // Ear-rings hang at a fixed place on the figure. Bring the lobe to
        // them, easing the scalp and the jaw around the whole auricle.
        Vec3 shift(0);
        if (face.gown && lobe.z > 0)
            shift = glm::clamp(Vec3(4, 46, 884.6f) - proportion(lobe), Vec3(-4.5f), Vec3(4.5f));
        for (auto& p : points) {
            const float weight = ramp(1.9f, .95f, earReach(p)) * ramp(26, 36, std::abs(p.y));
            p = proportion(p) + weight * Vec3(shift.x, std::copysign(shift.y, p.y), shift.z);
        }
        for (const auto& p : points)
            crown = std::max(crown, p.z);
        ear += Vec2(shift.x, shift.z);
        mouth *= face.mouth / 14.9f;
        noseLine += .6f * (face.nose - (face.gown ? 891 : 889));
    }

    // The skin of the neck alone may move: neither the chin, nor the edge of
    // the jaw, nor the scalp behind the ears.
    static float freeSkin(Vec3 p) {
        const float jaw = ramp(6, 16, p.x) * ramp(22, 27, std::abs(p.y)) * ramp(856, 862, p.z);
        return ramp(46, 36, p.x) * (1 - jaw) * ramp(884, 872, p.z);
    }

    // Figure::head leaves the final row of its neck patch here. Match that
    // exact ring and spread the change over the next six rings of the sculpt.
    // A shorter transition leaves facets, which catch the light as patches.
    void joinNeck() {
        constexpr std::array<float, 7> share{0, .60f, .55f, .46f, .34f, .22f, .10f};
        auto& m = actor.surface;
        const auto start = static_cast<u32>(m.positions.size()) - HeadSculpt::kNeck - 1;
        m.positions.back() = m.positions[start];
        collar.assign(points.size(), 0);
        std::vector<int> ring(points.size(), -1);
        std::vector<u32> band;
        for (u16 i : source.neck) {
            const auto v = start + static_cast<u32>(band.size());
            collar[i] = v + 1;
            points[i] = m.positions[v] * (1000 / actor.rig.height);
            ring[i] = 0;
            band.push_back(i);
        }
        for (std::size_t n = 0; n < band.size(); ++n) {
            const auto i = band[n];
            if (ring[i] + 1 == static_cast<int>(share.size()))
                break;
            for (u32 k = first[i]; k < first[i + 1]; ++k) {
                const auto j = links[k];
                if (ring[j] < 0) {
                    ring[j] = ring[i] + 1;
                    band.push_back(j);
                }
            }
        }
        const auto boundary = source.neck.size();
        yielding.assign(points.size(), 0);
        for (auto n = boundary; n < band.size(); ++n) {
            const auto i = band[n];
            yielding[i] = share[static_cast<std::size_t>(ring[i])] * freeSkin(points[i]);
        }
        std::vector<Vec3> updated(band.size());
        for (int pass = 0; pass < 8; ++pass) {
            for (auto n = boundary; n < band.size(); ++n) {
                const auto i = band[n];
                Vec3 centre(0);
                for (u32 k = first[i]; k < first[i + 1]; ++k)
                    centre += points[links[k]];
                centre /= static_cast<float>(first[i + 1] - first[i]);
                updated[n] = glm::mix(points[i], centre, yielding[i]);
            }
            for (auto n = boundary; n < band.size(); ++n)
                points[band[n]] = updated[n];
        }
    }

    // Light the seam as the body does, and lead that light up into the head
    // over the same rings.
    void joinNormals() {
        auto& m = actor.surface;
        for (u16 i : source.neck)
            normals[i] = m.normals[collar[i] - 1];
        m.normals.back() = normals[source.neck.front()];
        std::vector<u32> band;
        for (u32 i = 0; i < yielding.size(); ++i)
            if (yielding[i] > 0)
                band.push_back(i);
        std::vector<Vec3> updated(band.size());
        for (int pass = 0; pass < 5; ++pass) {
            for (std::size_t n = 0; n < band.size(); ++n) {
                const auto i = band[n];
                Vec3 sum(0);
                for (u32 k = first[i]; k < first[i + 1]; ++k)
                    sum += normals[links[k]];
                updated[n] = smoothNormal(glm::mix(normals[i], smoothNormal(sum), yielding[i]));
            }
            for (std::size_t n = 0; n < band.size(); ++n)
                normals[band[n]] = updated[n];
        }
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

    void mapSkull() {
        constexpr int kTurns = SkullMap::kTurns, kTiers = SkullMap::kTiers;
        constexpr float kLowest = SkullMap::kLowest;
        auto& cells = skull.radius;
        cells.assign(static_cast<std::size_t>(kTurns * kTiers), 0);
        for (const auto& q : source.quads) {
            if (std::ranges::any_of(q, [&](u16 i) { return tissue[i] != Tissue::Skin; }))
                continue;
            // Sample more closely than the cells. The face has the smallest quads.
            const float across = glm::distance(points[q[0]], points[q[2]]);
            const float size = std::max(across, glm::distance(points[q[1]], points[q[3]]));
            const int steps = std::clamp(static_cast<int>(size / 1.8f) + 1, 2, 5);
            for (int k = 0; k < steps * steps; ++k) {
                const float s = static_cast<float>(k % steps) / static_cast<float>(steps - 1);
                const float t = static_cast<float>(k / steps) / static_cast<float>(steps - 1);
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
                auto& cell = cells[static_cast<std::size_t>(y * kTurns + x)];
                cell = std::max(cell, length);
            }
        }
        // Relax the wall behind each auricle and any gap at the crown.
        std::vector<int> holes;
        for (int i = 0; i < kTurns * kTiers; ++i)
            if (cells[static_cast<std::size_t>(i)] == 0)
                holes.push_back(i);
        for (int pass = 0; pass < 64; ++pass) {
            for (const int i : holes) {
                const int x = i % kTurns, y = i / kTurns;
                float sum = 0, n = 0;
                const auto add = [&](int column, int row) {
                    if (row < 0 || row >= kTiers)
                        return;
                    const int cell = row * kTurns + (column + kTurns) % kTurns;
                    if (const float r = cells[static_cast<std::size_t>(cell)]; r > 0) {
                        sum += r;
                        ++n;
                    }
                };
                add(x - 1, y);
                add(x + 1, y);
                add(x, y - 1);
                add(x, y + 1);
                if (n > 0)
                    cells[static_cast<std::size_t>(i)] = sum / n;
            }
        }
        for (auto& r : cells)
            r = r > 0 ? r : 50;
    }

    // ---- Pigment ----

    float seam(float y) const { return kSeam + corner * std::min(1.f, square(y / mouth)); }

    // Every texel of the skin reads the portrait up to three times. Convert it
    // once. The sheets are a little too warm for daylight.
    void cutPlate() {
        if (!sheet)
            return;
        plate.size = Vec2(sheet->width(), sheet->height()) * Vec2(.25f, .5f);
        const Vec2 from = Vec2(tile % 4, tile % 8 / 4) * plate.size;
        const auto left = static_cast<u32>(from.x), top = static_cast<u32>(from.y);
        plate.shift = from - Vec2(left, top);
        plate.columns = static_cast<u32>(plate.size.x) + 2;
        const u32 rows = static_cast<u32>(plate.size.y) + 2;
        plate.texels.reserve(static_cast<std::size_t>(plate.columns) * rows);
        for (u32 j = 0; j < rows; ++j) {
            const u32 y = std::min(top + j, sheet->height() - 1);
            for (u32 i = 0; i < plate.columns; ++i) {
                const auto p = sheet->at(std::min(left + i, sheet->width() - 1), y);
                const Vec3 c(p.r, p.g, p.b);
                plate.texels.push_back(glm::mix(Vec3(luma(c)), c, .90f));
            }
        }
    }

    Vec3 photo(Vec2 uv) const {
        // Filter within the tile. Its neighbours show other people.
        const Vec2 at = plate.shift + glm::clamp(uv * plate.size, Vec2(1), plate.size - 2.f);
        const auto x = static_cast<u32>(at.x), y = static_cast<u32>(at.y);
        const float f = at.x - static_cast<float>(x), g = at.y - static_cast<float>(y);
        const auto i = static_cast<std::size_t>(y) * plate.columns + x, j = i + plate.columns;
        const auto& c = plate.texels;
        return glm::mix(glm::mix(c[i], c[i + 1], f), glm::mix(c[j], c[j + 1], f), g);
    }

    // Pin the photographed eyes, nostrils and lips to those of the sculpt.
    Vec2 project(float y, float z) const {
        const auto& [pupils, nose, lips] = kPortraits[tile % 16];
        constexpr float scale = .0166f;
        const float a = std::abs(y);
        // Fuller lips stretch their picture with them.
        z = kSeam + (z - kSeam) / (1 + 1.3f * plump * soft(a / 15, (z - kSeam) / 8));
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
        tones.iris = glm::clamp((iris - .28f * light) * 1.6f, Vec3(16), Vec3(150));
        // Few eyes are vivid. A saturated iris seems to glow in its socket.
        tones.iris = glm::mix(Vec3(luma(tones.iris)), tones.iris, .74f) * std::max(1.f, 42 / light);
        for (std::size_t kind = 0; kind < 2; ++kind) {
            Vec3 sum(0);
            for (int k = 0; k < 64; ++k)
                sum += photo(patchAt(
                    kind, {(static_cast<float>(k % 8) + .5f) / 8, (static_cast<float>(k / 8) + .5f) / 8}));
            tones.patch[kind] = glm::max(sum / 64.f, Vec3(6));
        }
    }

    void tintHair() {
        // Fair hair is rare on a deep complexion, where the same dye looks grey.
        dye = glm::mix(face.hair, Vec3(38, 28, 24), .7f * ramp(112, 96, luma(tones.bare)));
        // Light passes through fair hair. It has no dark lines between its
        // strands, its roots let the skin show and a strong dye looks painted.
        fair = ramp(55, 115, luma(dye));
        contrast = 1 - .38f * fair;
        dye = glm::mix(dye, Vec3(luma(dye)), .16f * fair);
        rootTone = glm::mix(.60f * dye, .42f * dye + .30f * tones.bare, fair);
        // A full beard goes on around the jaw from the one in the portrait.
        whisker = .74f * dye;
        if (sheet && beard > .9f)
            whisker = glm::mix(whisker, tones.chin, .5f);
    }

    // The colour of the cheek beside the picture, level with a point.
    Vec3 sideTone(Vec3 p) const {
        const auto& rows = tones.side[p.y > 0 ? 1 : 0];
        const float k = std::clamp((p.z - 864) / 1.75f, 0.f, static_cast<float>(kRows) - 1.001f);
        const auto i = static_cast<std::size_t>(k);
        return glm::mix(rows[i], rows[i + 1], k - static_cast<float>(i));
    }

    // Smooth noise along a line, and its counterpart on a surface.
    float ripple(float x) const {
        const float cell = std::floor(x);
        const auto i = static_cast<std::size_t>(static_cast<int>(cell) & 511);
        return glm::mix(noise[i], noise[(i + 1) % noise.size()], x - cell);
    }
    float cloud(float x, float y) const {
        const float row = std::floor(y);
        return glm::mix(ripple(x + 37 * row), ripple(x + 37 * (row + 1)), ramp(0, 1, y - row));
    }

    // Where whiskers grow: from the moustache up to the sideburn, down to the
    // throat and back to the ear.
    float bearded(Vec3 p, float turn) const {
        const float around = std::abs(turn);
        const float top = glm::mix(881.f, 901.f, ramp(.50f, .98f, around));
        const float bottom = glm::mix(849.f, 865.f, ramp(.35f, 1, around));
        return ramp(top + 3, top - 4, p.z) * ramp(bottom - 6, bottom + 3, p.z) * ramp(1.20f, 1.06f, around);
    }

    // The distance from the nearest even number, to fold a picture on itself.
    static float foldOver(float x) { return std::abs(x - 2 * std::floor(.5f * x + .5f)); }

    // Skin outside the photograph. Its pores, freckles and stubble come from
    // two clean areas of the same face, folded so they never show an edge.
    Vec3 extension(Vec3 p, float turn, float grain, float growth) const {
        const float a = std::abs(p.y), s = 46 * turn;
        // Both ears share one panel, so the two sides agree from there on.
        auto c = glm::mix(tones.bare, sideTone(p), std::min(1.f, 2 * growth) * ramp(12, 30, p.x));
        c = glm::mix(c, tones.chin, ramp(869, 862, p.z) * ramp(22, 8, a) * ramp(24, 40, p.x));
        c = glm::mix(c, tones.brow, ramp(902, 919, p.z));
        const float throat = std::max(ramp(857, 846, p.z), ramp(34, 14, p.x) * ramp(882, 866, p.z));
        c = glm::mix(c, tones.bare * .95f, .88f * throat * (1 - growth));
        // Blood shows through unevenly, and no two pores are alike.
        const float mottle = cloud(s / 6, p.z / 5) + .6f * cloud(s / 2.3f + 90, p.z / 2.1f);
        c *= Vec3(1) + mottle * Vec3(.015f, .029f, .034f);
        c *= 1 - .05f * ramp(30, 45, a) + .06f * grain + .028f * cloud(1.3f * s + 11, 1.3f * p.z);
        const float high = ramp(918, 930, p.z);
        if (high > 0 && p.x > 20 && a < 34) {
            // Every forehead has a few folds. They come and go along their
            // length, catch light below the crease and end before the temples.
            float folds = 0;
            for (const float z : {929.f, 934.f, 939.5f}) {
                const float off = p.z - z - 1.3f * ripple(s / 11 + z) + 1.5f * square(a / 30);
                const float crease = line(off, 1.5f) - .5f * line(off + 1.9f, 1.6f);
                folds += crease * (.55f + .45f * ripple(s / 8 + 3 * z));
            }
            const float worn = elder ? .11f : face.gown ? .016f : .032f;
            c *= 1 - worn * folds * ramp(34, 16, a) * ramp(20, 40, p.x);
        }
        if (sheet) {
            // Two folds of different sizes hide the repeats of either.
            const float bendZ = .20f * ripple(.09f * p.z), bendS = .19f * ripple(.073f * s + 60);
            const auto fold = [&](float size) {
                return Vec2(foldOver(s / size + bendZ), foldOver(.93f * p.z / size + bendS));
            };
            const std::size_t kind = growth > .2f ? 1 : 0;
            const auto detail = photo(patchAt(kind, fold(9.7f))) + photo(patchAt(kind, fold(13.3f)));
            const auto relative = glm::clamp(.5f * detail / tones.patch[kind], Vec3(.7f), Vec3(1.3f));
            c *= glm::mix(Vec3(1), relative, .42f + .22f * high);
        }
        if (growth > 0) {
            // Carry the stubble on in the colour of the hair. A full beard
            // hides the skin, and only its lower edge has tufts of its own.
            const float hairs = .5f + .5f * cloud(3.1f * s + .8f * p.z, .55f * p.z);
            const float stubble = .12f + .62f * hairs * hairs, full = .58f + .36f * hairs;
            const float dense = glm::mix(stubble, full, ramp(.8f, 1, beard));
            c = glm::mix(c, whisker * (.95f + .19f * hairs + .27f * grain), growth * dense);
        }
        return c;
    }

    Vec3 throatTone(float z, float c, float grain) const {
        const float under = ramp(828, 849, z) * ramp(-.27f, .78f, c);
        const float hollow = soft((z - 816) / 10, (c - .68f) / .28f);
        const float shade = .1f * ramp(825, 799, z) + .12f * under + .038f * hollow;
        return tones.bare * (.95f + .045f * grain - shade);
    }

    // The hair is dyed independently of the portrait. Lift dark brows towards
    // a fairer head of hair, and keep them a little deeper than it.
    Vec3 evenBrows(Vec3 c, Vec3 p) const {
        const float a = std::abs(p.y);
        if (p.z < 915 || p.z > 931 || a < 3 || a > 40)
            return c;
        const auto target = dye * .78f;
        const float dark = ramp(.82f, .50f, luma(c) / std::max(1.f, luma(tones.bare)));
        const float fairer = ramp(0, 40, luma(target) - luma(c));
        const float within = ramp(915, 917.5f, p.z) * ramp(931, 927, p.z) * ramp(3, 6, a) * ramp(40, 34, a);
        return glm::mix(c, target, .7f * dark * fairer * within);
    }

    // The red of the lips, which tapers towards both corners.
    Vec3 redden(Vec3 c, Vec3 p) const {
        const float arc = 1 - square(std::min(1.f, p.y / mouth)), off = p.z - seam(p.y);
        const float half = (off > 0 ? 4.2f : 5.4f) * arc * (1 + plump);
        const float red = ramp(half + .7f, half - .7f, std::abs(off)) * ramp(52, 57, p.x) * ramp(0, .2f, arc);
        return c * glm::mix(Vec3(1), face.gown ? Vec3(1.07f, .85f, .86f) : Vec3(1.03f, .93f, .93f), red);
    }

    // Which part of the skin takes the tone of the throat: what lies under the
    // chin, the foot of the neck and its column between the jaw and the nape.
    // Judge by position alone. The quads of the neck are uneven, and a tone
    // which follows the way they face outlines every one of them.
    static float throatShare(Vec3 p) {
        const float chin = ramp(861, 839, p.z) * ramp(44, 30, p.x), foot = ramp(848, 838, p.z);
        const float column = ramp(38, 31, glm::length(Vec2(p.x - kAxis, p.y))) * ramp(880, 864, p.z);
        return std::max({chin, foot, column});
    }

    // The colour of the skin at a point and its bearing from the nose. `ahead`
    // is how far it faces forwards, where the photograph shows it.
    Vec3 pigment(Vec3 p, float ahead, float turn, float grain) const {
        const float a = std::abs(p.y), throat = p.z < 880 ? throatShare(p) : 0;
        if (throat >= 1 && p.z < 862)
            return throatTone(p.z, std::cos(turn), grain);
        const float reach = earReach(p);
        const float stands = reach < 1.1f ? glm::distance(p, kCentre) - skull.at(p - kCentre) : 0;
        // Roots thin out towards the outline in single strokes, which lie as
        // the hair is combed. On a shaved head the skin shows between them
        // everywhere.
        const float around = std::abs(turn);
        const float level = hair->combedBack() ? ramp(.5f, .95f, around) * ramp(2.4f, 1.9f, around) : 0;
        float stroke = ripple(78 * turn + 1.5f * ripple(.07f * p.z));
        if (level > 0)
            stroke = glm::mix(stroke, ripple(1.5f * p.z + 5 * turn), level);
        const float grown = p.z < 862 ? 0 : hair->cover(turn, p.z) * ramp(1.6f, .5f, stands);
        float roots = ramp(.20f, .90f, grown + .30f * stroke * ramp(1, .7f, grown));
        if (hair->cut == Haircut::Cut::Shaved)
            roots *= .60f + .55f * grain;
        const auto scalp = rootTone * (1 + contrast * (.15f * stroke + .27f * grain));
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
        // No picture reaches farther aside than this, or round the head.
        const float middle = ramp(17, 12, a) * ramp(44, 50, p.x);
        const float facing = a < 38 ? std::max(ramp(.10f, .38f, ahead), middle) : 0;
        const float growth = beard > 0 ? beard * bearded(p, turn) : 0;
        float cover = 0;
        Vec3 colour(0);
        if (sheet && facing > 0) {
            const auto uv = project(p.y, height);
            const float off = std::abs(uv.x - .5f);
            cover = facing * ramp(.488f, .400f, off) * ramp(0, .05f, uv.y) * ramp(.996f, .93f, uv.y);
            if (cover > 0)
                colour = evenBrows(photo(uv), p);
            // The pictures darken towards their sides. Even out the skin, but
            // leave a beard as dark as it is.
            if (cover > 0 && off > .26f) {
                const auto even = glm::clamp(tones.bare / glm::max(sideTone(p), Vec3(8)), .75f, 1.5f);
                const float weight = ramp(.26f, .44f, off) * (1 - std::min(1.f, 2 * growth));
                colour *= glm::mix(Vec3(1), even, weight);
            }
        } else if (facing > 0) {
            cover = facing * ramp(38, 27, a) * ramp(936, 924, p.z) * ramp(850, 858, p.z);
            if (cover > 0)
                colour = face.paint(p.y, height, grain);
        }
        if (cover < 1)
            colour = glm::mix(extension(p, turn, grain, growth), colour, cover);
        if (throat > 0)
            colour = glm::mix(colour, throatTone(p.z, std::cos(turn), grain), throat);
        const float flush = soft((a - 26) / 18, (p.z - 893) / 18) + .6f * soft(a / 9, (p.z - noseTip) / 9);
        colour *= glm::mix(Vec3(1), Vec3(1.03f, .93f, .92f), face.flush * flush);
        colour = redden(colour, p);
        // The hair shades the skin beside it.
        colour *= 1 - .17f * ramp(.01f, .5f, grown);
        // So does the brow the fold of the lid.
        if (lids && above) {
            const float fold = ramp(4.6f, 2, edge) * ramp(6.5f, 4, std::abs(e));
            colour *= glm::mix(Vec3(1), Vec3(.90f, .85f, .84f), fold);
        }
        if (lids && edge < 2) {
            colour = glm::mix(colour, tones.lid, .5f * ramp(1.6f, .2f, edge));
            const float along = ramp(upper.front().x + 1, upper.front().x + 5, e) *
                                ramp(upper.back().x + 1, upper.back().x - 1, e);
            const float lashes = along * line(edge - .15f, .92f + .25f * grain);
            if (above)
                colour = glm::mix(colour, face.skin * .15f, (face.gown ? .86f : .70f) * lashes);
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
    static float columnAt(float degrees) { return 2.644f * degrees - 2.444f * climb(24, 84, degrees); }

    Vec2 frontUv(float turn, float z) const {
        // A quad over the crown can pass far beyond the nape. Hold it at the
        // edge of the sheet, where the whole scalp is the colour of the roots.
        const float across = std::min(171.5f, columnAt(std::abs(turn) * (180 / kPi)));
        // Keep enough rows on the neck for its pores to stay round.
        const float height = 1.1f * (std::max(z, 834.f) - 840) + .35f * std::max(0.f, 849 - z) +
                             1.714f * (climb(852, 866, z) - climb(926, 946, z));
        // A high vault has to end within the panel as well.
        const float excess = std::max(0.f, 1.1f - 32.5f / (crown - 946));
        return {338 + std::copysign(across, turn), 169 + height - excess * std::max(0.f, z - 946)};
    }

    Vec2 sideUv(Vec3 p) const {
        return {21 + (p.x - ear.x) * 16 / earSpan.x, 112 + (p.z - ear.y) * 39 / earSpan.y};
    }

    // Double the sheet so the photographs keep their own resolution. Clothes
    // and hands address it in normalised coordinates and stay where they were.
    // Seen from afar the head makes do with a sheet of the original size.
    void enlarge() const {
        auto& old = actor.surface.picture;
        const u32 size = 512 * zoom;
        core::Image image(size, size);
        std::ranges::fill(image.pixels(), pixel(tones.bare));
        // The second nearest texel of the old sheet along one axis.
        const auto beside = [](u32 i, u32 limit) {
            if (i % 2 == 1)
                return std::min(i / 2 + 1, limit - 1);
            return std::max(i / 2, 1u) - 1;
        };
        for (u32 y = 0; y < size; ++y) {
            if (y >= 64 * zoom && y < 160 * zoom)
                continue;
            const u32 width = y < 64 * zoom ? size : 164 * zoom;
            const u32 row = y / 2, other = beside(y, old.height());
            for (u32 x = 0; x < width; ++x) {
                if (zoom == 1) {
                    image.at(x, y) = old.at(x, y);
                    continue;
                }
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
        const int unit = static_cast<int>(zoom), size = 512 * unit;
        const int earTop = 64 * unit, earBottom = 160 * unit, earEnd = 42 * unit;
        const int faceStart = 164 * unit, faceBottom = 452 * unit;
        // A column of the face is a bearing from the nose. Solve for it once.
        std::vector<float> bearing(static_cast<std::size_t>(size), 0.f);
        for (int x = faceStart; x < size; ++x) {
            const float column = (static_cast<float>(x) + .5f) / static_cast<float>(unit) - 338;
            float low = 0, high = 240;
            for (int pass = 0; pass < 20; ++pass) {
                const float middle = .5f * (low + high);
                (columnAt(middle) < std::abs(column) ? low : high) = middle;
            }
            bearing[static_cast<std::size_t>(x)] = std::copysign(high * (kPi / 180), column);
        }
        std::vector<float> outermost(image.pixels().size(), Relief::kEmpty);
        u32 random = 49;
        for (const auto& patch : patches) {
            std::array<Vec2, 3> uv;
            for (std::size_t k = 0; k < 3; ++k)
                uv[k] = patch.uv[k] * static_cast<float>(unit) - .5f;
            const u32 a = patch.point[0], b = patch.point[1], c = patch.point[2];
            scan(uv[0], uv[1], uv[2], size, size, [&](int x, int y, Vec3 w) {
                // Keep the charts inside their own panels.
                if (patch.side ? (x >= earEnd || y < earTop || y >= earBottom)
                               : (x < faceStart || y < earBottom || y >= faceBottom))
                    return;
                const auto p = w.x * points[a] + w.y * points[b] + w.z * points[c];
                const float height = patch.side ? p.y : glm::length(Vec2(p.x - kAxis, p.y));
                auto& nearest = outermost[static_cast<std::size_t>(y * size + x)];
                if (height <= nearest)
                    return;
                nearest = height;
                random = random * 1664525u + 1013904223u;
                const float grain = static_cast<float>(random >> 8) / 16777216.f - .5f;
                const float ahead = w.x * normals[a].x + w.y * normals[b].x + w.z * normals[c].x;
                const float turn =
                    patch.side ? std::atan2(p.y, p.x - kAxis) : bearing[static_cast<std::size_t>(x)];
                image.at(static_cast<u32>(x), static_cast<u32>(y)) = pixel(pigment(p, ahead, turn, grain));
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
        spread(0, earTop, earEnd, earBottom);
        spread(faceStart, earBottom, size, faceBottom);
    }

    // The iris and the pupil, by distance from the optical axis.
    Vec3 irisTone(float r, float angle, float wave, float h, float grain) const {
        const float fibres =
            std::sin(41 * angle + 1.3f * wave - .8f * r) + .6f * std::sin(67 * angle + 1.7f * r);
        const float collarette = ramp(1.35f, 2.35f, r + .11f * wave);
        Vec3 iris = glm::mix(tones.iris * Vec3(1.18f, 1.03f, .86f), tones.iris, collarette);
        // Light enters from above and gathers in the lower half.
        iris *= 1.08f - .12f * h + .13f * fibres * ramp(1.3f, 2, r) + .10f * grain;
        iris *= 1 - .60f * ramp(2.35f, 3.3f, r + .05f * wave);
        return glm::mix(Vec3(9, 8, 10), iris, ramp(1.38f, 1.66f, r));
    }

    // The white of an eye is no lighter than the skin of a fair face. A bright
    // one shows all round the iris and turns every look to a stare.
    Vec3 whiteTone(float e, float h) const {
        const float aside = std::abs(e);
        auto white = glm::mix(Vec3(177, 167, 157), Vec3(137, 108, 101), ramp(2.9f, 7.8f, aside));
        if (aside > 4.4f) {
            const float vein = std::abs(std::sin(1.9f * h + 1.4f * std::sin(.9f * e + 1) + 2));
            white = glm::mix(white, Vec3(150, 84, 76), .28f * ramp(.9f, 1, vein) * ramp(4.4f, 8, aside));
        }
        return glm::mix(white, Vec3(146, 80, 73), ramp(upper.front().x + 2.4f, upper.front().x + .4f, e));
    }

    // One texel of an eye, from the nose outwards and up, between two lids.
    Vec3 eyeTone(float e, float h, float top, float bottom, float grain) const {
        // Both lids shade the globe, the upper one with its lashes far more.
        const float light = .97f - .52f * ramp(2.9f, -.3f, top - h) - .17f * ramp(1.5f, -.2f, h - bottom);
        // Converge slightly and let the top of the iris sit under the lid. The
        // white keeps to the unshifted coordinates, which follow the socket.
        const Vec2 off(e + .11f, h - .14f);
        const float r = glm::length(off) / 1.09f;
        if (r > 3.72f)
            return whiteTone(e, h) * light;
        const float angle = std::atan2(off.y, off.x);
        const float wave = std::sin(7 * angle + .7f * r) + .42f * std::sin(13 * angle - r);
        const float limbus = ramp(3.02f, 3.66f, r + .04f * wave);
        return glm::mix(irisTone(r, angle, wave, h, grain), whiteTone(e, h), limbus) * light;
    }

    // How far a point of a dental arch is from the nearest gap, by its distance
    // from the midline.
    static float toothGap(float y, bool below) {
        constexpr std::array<float, 5> high{0, 4.7f, 8.3f, 12.3f, 16.4f};
        constexpr std::array<float, 5> low{0, 3, 6.3f, 10.1f, 14.1f};
        float nearest = 10;
        for (const float gap : below ? low : high)
            nearest = std::min(nearest, std::abs(std::abs(y) - gap));
        return nearest;
    }

    // One row of teeth. `h` runs from the biting edge into the gum.
    Vec3 toothTone(float y, float h, bool below, float grain) const {
        const float a = std::abs(y), gap = toothGap(y, below);
        // Enamel is thin and grey at the edge, warmer towards the gum and on
        // the canines. It curves back into the dark between two teeth.
        auto c = glm::mix(Vec3(146, 141, 131), Vec3(178, 165, 142), ramp(0, .2f, h));
        c *= glm::mix(Vec3(1), Vec3(.94f, .89f, .78f), .6f * ramp(.3f, .75f, h) + .4f * ramp(7.5f, 10, a));
        c *= (1 - .16f * ramp(1.5f, .3f, gap)) * (1 - .62f * ramp(.38f, .06f, gap)) * (1 + .05f * grain);
        const float gum = glm::mix(.60f, .78f, ramp(0, 1.5f, gap));
        c = glm::mix(c, Vec3(140, 74, 68) * (1 + .08f * grain), ramp(gum - .04f, gum + .05f, h));
        // The lips shade both rows, the cheeks their sides.
        const float front = glm::mix(.80f, .24f, ramp(2.5f, 11.5f, a));
        return c * front * (below ? .80f : 1 - .30f * ramp(.35f, .9f, h));
    }

    // Corneas on either side. Between them, one narrow column for each kind
    // of cavity, darkening inwards, and the tongue. Both rows of teeth stand
    // on end in the free strip at the left.
    static constexpr float kTeeth = 165, kTeethApart = 8.4f, kToothLength = 6.8f;
    void paintEyes() const {
        auto& image = actor.surface.picture;
        const float texel = 1 / static_cast<float>(zoom);
        u32 random = 77;
        const auto grained = [&] {
            random = random * 1664525u + 1013904223u;
            return static_cast<float>(random >> 8) / 16777216.f - .5f;
        };
        // One eye is the mirror image of the other.
        for (u32 x = 350 * zoom; x < 512 * zoom; ++x) {
            const float e = (texel * (static_cast<float>(x) + .5f) - 425) / 7.4f;
            const float top = margin(upper, e) - kEyeHeight, bottom = margin(lower, e) - kEyeHeight;
            const u32 opposite = 676 * zoom - 1 - x;
            for (u32 y = 452 * zoom; y < 512 * zoom; ++y) {
                const float h = (texel * (static_cast<float>(y) + .5f) - 482) / 5.2f;
                const auto c = pixel(eyeTone(e, h, top, bottom, grained()));
                image.at(x, y) = c;
                if (opposite >= 181 * zoom)
                    image.at(opposite, y) = c;
            }
        }
        for (u32 y = 452 * zoom; y < 512 * zoom; ++y) {
            const float row = texel * (static_cast<float>(y) + .5f);
            for (u32 x = 164 * zoom; x < 350 * zoom; ++x) {
                if (x == 181 * zoom)
                    x = 326 * zoom;
                const float column = texel * (static_cast<float>(x) + .5f) - 338, grain = grained();
                Vec3 c;
                if (x < 181 * zoom) {
                    const float from = column + 338 - kTeeth;
                    const bool below = from > kTeethApart - .5f * (kTeethApart - kToothLength);
                    const float h = std::clamp((from - (below ? kTeethApart : 0)) / kToothLength, 0.f, 1.f);
                    c = toothTone((row - 482) / 2.2f, h, below, grain);
                } else if (column >= 4) {
                    c = glm::mix(Vec3(174, 101, 91), Vec3(66, 28, 26), ramp(456, 505, row));
                } else if (column >= -4) {
                    c = glm::mix(tones.bare * Vec3(.55f, .37f, .33f), Vec3(22, 9, 8), ramp(456, 488, row));
                } else if (row < 499) {
                    c = glm::mix(tones.lips * .60f, Vec3(27, 9, 11), ramp(457, 474, row));
                } else {
                    c = Vec3(124, 60, 57) * (1 + .12f * grain);
                }
                image.at(x, y) = pixel(c);
            }
        }
    }

    // Combed hair, or the same hair in the shade of the mass. V runs from the
    // free ends to the roots. The fibres are fine and close in tone. They run
    // together in soft bands, which differ a little in depth and warmth. Any
    // stronger line becomes the grain of a plank once the light is on it. U
    // counts half units of the sheet. The fourth lane is the cover.
    Vec4 strandTone(float u, float v, float wave, bool shaded) const {
        if (hair->coily)
            wave += 1.9f * std::sin(140 * v + 5 * ripple(u / 17)) + 1.1f * std::sin(83 * v + .23f * u);
        const float strand = (u + wave) / 1.5f;
        const auto i = static_cast<std::size_t>(strand);
        const float across = std::abs(fraction(strand) - .5f), fibre = noise[i % 512];
        const float band = ripple(strand / 9 + 200), warm = ripple(strand / 14 + 330);
        const float uneven = .07f * fibre + .075f * band + .05f * ripple(u / 29 + 90) - .16f * across;
        const float tone = glm::mix(.82f, .91f, fair) * (1 + contrast * uneven);
        const float bleached = .30f * contrast * std::max(0.f, fibre);
        auto colour = dye * Vec3(1 + .03f * warm, 1, 1 - .05f * warm) * tone + Vec3(24, 20, 15) * bleached;
        // Both the shade and the roots come close to the tone of the scalp,
        // so a sheet fades into the skin at the outline.
        if (shaded)
            return Vec4(colour * glm::mix(.70f, .84f, fair), 255);
        colour = glm::mix(1.03f * colour, rootTone, .8f * ramp(.70f, 1, v));
        // Neighbours end together, a few fibres sooner or later than the rest.
        const float ending = .026f + .018f * ripple(strand / 6 + 90) + .008f * noise[(i * 5 + 91) % 512];
        const float width = 1.1f * ramp(0, .022f, v - ending) - .3f;
        const float solid = std::clamp(.5f + 2.3f * (width - across - .02f), 0.f, 1.f);
        return Vec4(colour, 255 * solid);
    }

    // One lock to a cell, or one tuft of beard. Many fine strands overlap to a
    // closed body, which frays at its free end. What lies between them has
    // nearly their own tone. A darker one would draw an outline round each lock.
    void paintLock(u32 cell) const {
        auto& image = actor.surface.picture;
        const auto unit = static_cast<float>(zoom);
        const float start = Haircut::kCellStart + Haircut::kCellWidth * static_cast<float>(cell);
        const auto left = static_cast<u32>(unit * start);
        const auto right = std::min(512 * zoom, static_cast<u32>(unit * (start + Haircut::kCellWidth)));
        const bool tuft = cell >= Haircut::kFullCells;
        // Whole locks differ by a shade as well.
        const float own = noise[(31 * cell + 7) % 512];
        const float level = glm::mix(.90f, 1.f, fair) * (1 + .05f * contrast * own);
        const Vec3 base = tuft ? whisker : dye * level * Vec3(1 + .03f * own, 1, 1 - .05f * own);
        const Vec3 origin = tuft ? whisker : rootTone;
        for (u32 y = 64 * zoom; y < 160 * zoom; ++y)
            for (u32 x = left; x < right; ++x)
                image.at(x, y) = pixel(.90f * base, 0);

        const u32 count = tuft ? 24 : 22;
        for (u32 k = 0; k < count; ++k) {
            const u32 seed = 97 * cell + 13 * k;
            const auto pick = [&](u32 kind) { return .5f + .5f * noise[(seed + 41 * kind) % 512]; };
            // Paint from the back of the lock to the front, in mixed order.
            const float order = static_cast<float>(7 * k % count) + .2f + .6f * pick(0);
            const float place = 2 * order / static_cast<float>(count) - 1;
            const float behind = 1 - static_cast<float>(k) / static_cast<float>(count - 1);
            const float back = 1 - (tuft ? .06f : .16f) * contrast * behind;
            // A tuft is as uneven as the whiskers around it, a lock has a tip.
            const float ending =
                tuft ? .02f + .45f * square(pick(1)) : .01f + .12f * square(pick(1)) + .06f * square(place);
            const float root = 1 - .09f * pick(2), half = (tuft ? .50f : .45f) + .28f * pick(3);
            const float gathered = .55f + .40f * pick(4);
            const float bend = 1.8f * (pick(5) - .5f), turn = 6.3f * pick(6);
            const float bleached = tuft ? 0 : .30f * contrast * std::max(0.f, 2 * pick(8) - 1);
            const float varied = 1 + .15f * contrast * (pick(7) - .5f);
            const auto tint = (base * varied + Vec3(24, 20, 15) * bleached) * back;
            for (u32 y = 64 * zoom; y < 160 * zoom; ++y) {
                const float row = (static_cast<float>(y) + .5f) / unit;
                const float v = (row - Haircut::kPanelTop) / Haircut::kPanelHeight;
                const float taper = std::min(ramp(0, .17f, v - ending), ramp(0, .08f, root - v));
                if (taper <= 0)
                    continue;
                const float spread = glm::mix(gathered, 1.f, ramp(0, .6f, v)) * (1 - .2f * ramp(.75f, 1, v));
                float off = 7.1f * place * spread + bend * std::sin(2.6f * v + turn);
                if (hair->coily)
                    off += .9f * std::sin(88 * v + turn);
                off = std::clamp(off, half - Haircut::kCellHalf, Haircut::kCellHalf - half);
                const float middle = unit * (start + .5f * Haircut::kCellWidth + off);
                const float wide = unit * half * taper;
                const auto shade = glm::mix(tint, back * origin, .75f * ramp(.62f, 1, v));
                const auto from = std::max(left, static_cast<u32>(middle - wide - .5f));
                for (u32 x = from; x < right; ++x) {
                    const float away = static_cast<float>(x) + .5f - middle;
                    if (away > wide + .5f)
                        break;
                    const float cover = std::clamp(wide + .5f - std::abs(away), 0.f, 1.f);
                    auto& texel = image.at(x, y);
                    const float side = 1 - .10f * std::min(1.f, square(away / std::max(.5f, wide)));
                    const auto mixed = glm::mix(Vec3(texel.r, texel.g, texel.b), shade * side, cover);
                    texel = pixel(mixed, std::max(static_cast<float>(texel.a), 255 * cover));
                }
            }
        }
    }

    void paintHair() const {
        auto& image = actor.surface.picture;
        // A fibre is barely wider than a texel of the full sheet. The smaller
        // sheet takes the average of two samples.
        const u32 step = 2 / zoom;
        const auto cells = static_cast<u32>(Haircut::kCellStart) * zoom;
        // The comb sways in two long waves, sin(.043 u + 4 v) and a shorter one
        // against it. Each is a sum of products of a column and a row.
        std::vector<Vec4> sway(static_cast<std::size_t>(cells * step));
        for (std::size_t i = 0; i < sway.size(); ++i) {
            const float a = .043f * static_cast<float>(i), b = .058f * static_cast<float>(i);
            sway[i] = {2.8f * std::sin(a), 2.8f * std::cos(a), .9f * std::sin(b), -.9f * std::cos(b)};
        }
        for (u32 y = 64 * zoom; y < 160 * zoom; ++y) {
            const float row = (static_cast<float>(y) + .5f) / static_cast<float>(zoom);
            const float v = (row - Haircut::kPanelTop) / Haircut::kPanelHeight;
            const Vec4 along(std::cos(4 * v), std::sin(4 * v), std::cos(9 * v), std::sin(9 * v));
            for (u32 x = 42 * zoom; x < cells; ++x) {
                Vec4 sum(0);
                for (u32 u = x * step; u < (x + 1) * step; ++u)
                    sum += strandTone(static_cast<float>(u), v, glm::dot(sway[u], along), x >= 170 * zoom);
                sum /= static_cast<float>(step);
                image.at(x, y) = pixel(Vec3(sum), sum.w);
            }
        }
        for (u32 cell = 0; cell < Haircut::kCells; ++cell)
            paintLock(cell);
    }

    // The two UV charts sample the same pigment on their shared edge.
    void paintThroat() const {
        auto& image = actor.surface.picture;
        const float texel = 1 / static_cast<float>(zoom);
        u32 random = 131;
        for (u32 x = 16 * zoom; x < 164 * zoom; ++x) {
            const float column = texel * (static_cast<float>(x) + .5f);
            const float angle = kPi * std::clamp((column - 19.5f) / 140, 0.f, 1.f);
            const float c = std::cos(angle);
            const ThroatBand band(angle, face.gown);
            for (u32 y = 288 * zoom; y < 384 * zoom; ++y) {
                const float height = texel * (static_cast<float>(y) + .5f);
                const float row = std::clamp((height - 291.5f) / 89, 0.f, 1.f);
                const float z = std::lerp(band.start, band.contact + 6, row);
                random = random * 1664525u + 1013904223u;
                const float grain = static_cast<float>(random >> 8) / 16777216.f - .5f;
                image.at(x, y) = pixel(throatTone(z, c, grain));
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
        const float apart = arc * (.34f + .66f * arc), split = belowSeam(i) ? 1.f : 0.f;
        // The front of the neck stays still where it enters the collar.
        const float lips = glm::mix(cheekShare(p), split, apart);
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
            if (collar[i]) {
                // Different UV panels, identical skinned surface. Even an
                // extreme head turn must not open a slit at the nape.
                const auto v = collar[i] - 1;
                const auto p = mesh.positions[v];
                const auto binding = actor.skin[v];
                mesh.positions.push_back(p);
                mesh.normals.push_back(normals[i]);
                mesh.uvs.push_back(uv / 512.f);
                actor.skin.push_back(binding);
                return slot;
            }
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
            // At a step in the original cut three corners may be on the
            // collar. Split through the middle one to avoid a flat sliver.
            if ((collar[q[1]] && collar[q[3]]) ||
                (!(collar[q[0]] && collar[q[2]]) && glm::dot(d0, d0) <= glm::dot(d1, d1))) {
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
                // The rim lies deep in the socket. Keep it out of the teeth.
                const float e = std::clamp(side * (p.y - centre.y), -9.2f, 9.2f);
                const float h = std::clamp(p.z - kEyeHeight, -5.3f, 5.3f);
                // The same joint shuts the lid. Limit how far it rolls the
                // globe, so that the iris stays behind the lower margin.
                const float room = std::min(p.z, kEyeHeight) - margin(lower, 0) + 2.3f;
                const float gaze = ramp(8.4f, 4.6f, off) * std::clamp(.92f * room / lidTravel(p), 0.f, .42f);
                const Vec2 uv = Vec2(338 + side * (87 + 7.4f * e), 482 + 5.2f * h) / 512.f;
                return Sample{p, uv, .20f, gaze, 0, ActorMaterial::Cornea};
            });
            for (auto i = begin; i < actor.surface.normals.size(); ++i) {
                const auto d = actor.surface.positions[i] * (1000 / actor.rig.height) - centre;
                const float r = std::hypot(d.y, d.z);
                // A steeper optical dome keeps one catchlight on each iris.
                const auto dome = glm::normalize(Vec3(3.8f, d.y - .18f * side, d.z));
                actor.surface.normals[i] = glm::normalize(glm::mix(glm::normalize(d), dome, ramp(6, 3, r)));
                actor.skin[i].roughness += .22f * ramp(2.4f, 4, r);
            }
        }
    }

    void teeth() {
        for (const bool below : {false, true}) {
            shell(
                actor, 2, 72,
                [&](float u, float v) {
                    const float y = 12.2f * (2 * u - 1), gap = ramp(.5f, .05f, toothGap(y, below));
                    // The upper row overlaps the lower one and shows in speech.
                    const float edge = below ? 872.5f - .4f * gap : 871.6f + .6f * gap;
                    const float z = below ? glm::mix(865.5f, edge, v) : glm::mix(edge, 880.f, v);
                    const float x = lipDepth - (below ? 7.2f : 6.f) - .058f * y * y - .4f * gap;
                    const float across = below ? kTeethApart + kToothLength * (1 - v) : kToothLength * v;
                    const Vec2 uv = Vec2(kTeeth + across, 482 + 2.2f * y) / 512.f;
                    return Sample{{x, y, z}, uv, .30f, 0, below ? 1.f : 0.f};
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

    void build() {
        inherit();
        measure();
        shape();
        joinNeck();
        seatEyes();
        normals = surfaceNormals(points);
        joinNormals();
        mapSkull();
        hair.emplace(face, skull, ear, earSpan, variant, tile % 4, covered);
        cutPlate();
        matchTones();
        tintHair();
        enlarge();
        paintSkin(emit());
        paintEyes();
        paintHair();
        paintThroat();
        eyes();
        teeth();
        // Only a full beard stands out from the skin. Its length is a choice.
        hair->build(actor, beard < .9f ? 0.f : 1.2f + 4.8f * square(.5f + .5f * trait(7)));
    }
};
