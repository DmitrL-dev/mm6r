#include "mm6r/assets/actor.h"

#include "construct_mesh.h"

namespace mm6r::assets {
namespace {
using namespace mechanism;

enum Dye {
    Mantle,
    Ridge,
    Tendon,
    Hook,
    Gland,
    Mucosa,
    White,
    Iris,
    Pupil,
    Glint,
    Bronze,
    Gold,
    Filament,
    Cell,
    Blood,
    Wing
};

struct Colour {
    Vec3 hide, edge, eye;
};
constexpr Colour kSpecies[]{
    {{85, 115, 133}, {179, 205, 186}, {242, 151, 47}}, {{121, 48, 61}, {226, 147, 91}, {136, 249, 227}},
    {{76, 53, 114}, {198, 165, 115}, {198, 238, 69}},  {{82, 102, 95}, {200, 146, 83}, {235, 76, 51}},
    {{94, 49, 52}, {237, 181, 116}, {255, 157, 29}},   {{46, 49, 81}, {136, 168, 186}, {255, 68, 109}},
};

core::Image cuticle(u32 id) {
    const auto& f = kSpecies[id];
    return atlas([&](int dye, float u, float v, float grain) {
        const float a = turn * u, b = turn * v;
        const float ripple =
            std::sin(3 * a + 2 * b) + .55f * std::sin(8 * a - 5 * b) + .26f * std::cos(13 * a + 9 * b);
        const float cord = std::sin(12 * a + 1.2f * std::cos(4 * b) + .65f * ripple);
        const float edge = ease(.18f, 0, std::min(v, 1 - v));
        const float freckle = ease(.42f, .87f, .28f * ripple + grain);
        float opacity = 255;
        Vec3 c = f.hide;
        switch (dye) {
        case Mantle:
        case Ridge: {
            const float seam = std::abs(std::sin(7 * b + 1.9f * std::cos(4 * a) + .26f * cord));
            const float fleck = ease(.62f, .96f, .38f * cord + .38f * ripple + .58f * grain);
            c = glm::mix(f.hide, f.edge, (dye == Ridge ? .51f : .07f) + .34f * fleck + .16f * freckle);
            c *= .95f + .11f * ripple + .06f * cord + .12f * grain - .28f * edge - .19f * ease(.21f, 0, seam);
            break;
        }
        case Tendon:
            c = glm::mix(f.hide * .48f, Vec3(198, 92, 70), .28f + .14f * ripple + .13f * cord);
            break;
        case Hook:
            c = glm::mix(f.hide * .42f, Vec3(226, 204, 148), ease(0, .92f, v + .09f * cord + .04f * grain));
            break;
        case Gland:
            c = f.eye * (.89f + .12f * cord - .4f * edge);
            break;
        case Mucosa:
            c = Vec3(147, 45, 47) * (.9f + .21f * cord + .09f * grain - .23f * edge);
            break;
        case White: {
            const float vein = ease(.083f, .01f, std::abs(std::sin(5 * a + 2 * b + .65f * ripple)));
            c = glm::mix(Vec3(219, 191, 157), Vec3(139, 43, 50), vein * .52f + .22f * freckle);
            break;
        }
        case Iris: {
            // The angular texture follows the radial fibres from limbus to pupil.
            const float ray = std::cos(37 * a + .95f * std::cos(11 * a) + .52f * std::sin(b * 2));
            const float fibre = std::sin(53 * a + .8f * cord + .51f * ripple);
            const float fire = .79f + .17f * ray + .21f * fibre + .15f * cord + .09f * grain;
            const float collar = ease(.18f, .02f, std::abs(v - .57f + .04f * cord));
            c = glm::mix(f.eye * fire, Vec3(254, 223, 149), .31f * collar) *
                (.28f + .72f * ease(.01f, .19f, v));
            c *= 1 - .31f * ease(.045f, 0, std::abs(v - .045f));
            break;
        }
        case Pupil:
            c = Vec3(9, 8, 18) * (.82f + .23f * ripple);
            break;
        case Glint:
            c = Vec3(255, 252, 230);
            break;
        case Bronze:
            c = Vec3(137, 79, 42) * (.89f + .14f * ripple + .24f * grain - .26f * freckle);
            break;
        case Gold:
            c = Vec3(225, 179, 95) * (.94f + .09f * cord + .13f * grain - .25f * freckle);
            break;
        case Filament:
            c = glm::mix(f.eye, Vec3(251, 248, 203), .53f + .24f * cord);
            break;
        case Cell: {
            const float rows = 22 * v;
            const float cols = 36 * u + .5f * std::floor(rows);
            const float dome = std::max(0.f, 1 - 4 * sq(cols - std::floor(cols) - .5f) -
                                                 4 * sq(rows - std::floor(rows) - .5f));
            c = glm::mix(f.eye, Vec3(38, 9, 28), .63f - .35f * dome + .2f * std::cos(b)) *
                (.9f + .16f * ripple + .14f * grain);
            break;
        }
        case Blood:
            c = glm::mix(Vec3(72, 10, 29), Vec3(201, 32, 37),
                         .54f + .19f * ripple + .14f * cord + .12f * grain);
            c *= 1 - .26f * edge;
            break;
        case Wing: {
            const float mesh =
                std::sin(a * 13 + std::cos(b * 8)) * .4f + std::cos(12 * b + std::sin(a * 7) * .74f);
            const float vein = ease(.16f, 0, std::abs(mesh + .34f * grain));
            const auto film = glm::mix(f.edge, Vec3(134, 184, 188), .42f + .33f * std::cos(2 * a + b));
            const float band = ease(.064f, .023f, std::abs(v - .8f - .067f * std::cos(a)));
            c = film * (.95f + .07f * ripple - .26f * vein - .37f * edge - .35f * band);
            opacity = 163 + 52 * edge + 28 * vein;
            break;
        }
        }
        return Vec4(c, opacity);
    });
}

struct Flesh : Mesh {
    explicit Flesh(Actor& actor)
        : Mesh{{actor,
                {{{.49f, .08f},
                  {.36f, .12f},
                  {.5f, 0},
                  {.39f, 0},
                  {.25f, 0},
                  {.32f, 0},
                  {.27f, 0},
                  {.25f, 0},
                  {.23f, .05f},
                  {.22f, 0},
                  {.46f, .76f},
                  {.32f, .84f},
                  {.31f, 0},
                  {.24f, .16f},
                  {.29f, 0},
                  {.32f, .07f}}}}} {}
};

constexpr Vec3 kCentre{0, 0, 564}, kOrb{74, 0, 575};

void rings(Flesh& m, float rank) {
    // A pair of gimbals with independently precessing axes. Components of
    // each bearing share a rigid transform, including the graduated inlay.
    for (const auto& b : kSides) {
        const bool outer = b.sign > 0;
        const float r = (outer ? 386.f : 326.f) + rank * 10;
        const Joint j = b.fin;
        m.pin(j, kCentre);
        m.ring(j, Bronze, kCentre, kY, kZ, r, outer ? 11.f : 8.f, 72, 1.44f);
        for (float s : {-1.f, 1.f})
            m.ring(j, Gold, kCentre, kY, kZ, r + s * (outer ? 9 : 6), 3.4f, 72);
        m.ring(j, Filament, kCentre + kX * (outer ? 15.f : 11.f), kY, kZ, r, 3.5f, 72);
        const int count = outer ? 24 : 12;
        for (int i = 0; i < count; ++i) {
            const float a = turn * i / count;
            const Vec3 radial = kY * std::cos(a) + kZ * std::sin(a);
            const Vec3 p = kCentre + r * radial;
            if (i % 3 != 0) {
                m.tube(j, Gold, {{p + 17.f * kX - 13.f * radial, 2}, {p + 17.f * kX + 13.f * radial, 2}}, 6);
                continue;
            }
            const float h = outer ? 39 + rank * 5 : 26;
            m.tube(
                j, Gold,
                {{p - .63f * h * radial, .8f}, {p, 22}, {p + .22f * h * radial, 18}, {p + h * radial, .7f}},
                6);
            m.oval(j, Gland, p + 18.f * kX, {8, 12, 12}, 10);
        }
    }
}

void eye(Flesh& m) {
    m.pin(Head, kOrb);
    m.pin(Neck, kOrb);
    m.pin(Tail, kOrb);
    m.pin(Tip, kOrb);
    m.oval(Head, White, kOrb, Vec3(169), 48);
    // Keep the iris and the cat's-eye aperture on the cornea as it tracks.
    for (int dye : {Iris, Pupil}) {
        m.surface(dye == Iris ? Head : Tip, dye, 64, 14, [&](float u, float v, int) {
            const float a = turn * u;
            const float r = (dye == Iris ? 114.f : 84.f) * (1 - .996f * v);
            const float y = std::cos(a) * r * (dye == Iris ? 1.f : .35f), z = std::sin(a) * r;
            const float x = std::sqrt(sq(dye == Iris ? 171.f : 173.f) - y * y - z * z);
            return Vertex{kOrb + Vec3(x, y, z)};
        });
    }
    m.oval(Head, Glint, kOrb + Vec3(155, -49, 59), {9, 18, 17}, 15);
    m.oval(Head, Glint, kOrb + Vec3(166, -34, 35), {9, 7, 7}, 10);
    for (float s : {-1.f, 1.f}) {
        const Joint lid = s > 0 ? Neck : Tail;
        for (int layer = 0; layer < 3; ++layer) {
            m.surface(
                lid,
                layer == 0   ? Mantle
                : layer == 1 ? Mucosa
                             : Ridge,
                36, layer == 0 ? 14 : 5,
                [&](float u, float v, int) {
                    const float horizontal = pi * (u - .5f) * s * .99f;
                    const float arc = layer == 0 ? 1.58f * v : layer == 1 ? .095f * v : .14f + .17f * v;
                    const float a = (.65f + arc) * s;
                    const float radius = layer == 0 ? 181 + 22 * ease(.03f, .83f, v)
                                                    : 183 + (layer == 1 ? 5 : 10) * std::sin(pi * v);
                    return Vertex{kOrb + radius * Vec3(std::cos(horizontal) * std::cos(a),
                                                       std::sin(horizontal),
                                                       std::cos(horizontal) * std::sin(a))};
                },
                false);
        }
    }
}

void tendril(Flesh& m, const Side& b, bool outer, float rank) {
    const float s = b.sign;
    const Joint root = outer ? b.arm : b.hip, bend = outer ? b.elbow : b.knee, tip = outer ? b.hand : b.ankle;
    const auto curve = [&](float v) {
        const float curl = pi * v;
        const float y =
            outer ? 141 + 96 * std::sin(1.2f * curl) + 189 * v : 49 + 53 * std::sin(1.8f * curl) + 68 * v;
        const float z =
            outer ? 515 - 489 * v + (300 + rank * 14) * v * v * v : 427 - 373 * v + 68 * v * v * v;
        const float x =
            outer ? -29 - 100 * std::sin(curl) + 122 * v * v : 27 + 45 * std::sin(curl) + 103 * v * v;
        return Vec3(x, s * y, z);
    };
    m.pin(root, curve(0));
    m.pin(bend, curve(.36f));
    m.pin(tip, curve(.73f));
    auto section = [&](float a, float v) {
        const Vec3 p = curve(v);
        const Vec3 tangent = unit(curve(v + .001f) - curve(v - .001f), -kZ);
        const auto axis = unit(glm::cross(tangent, kX), kY);
        const auto normal = glm::cross(axis, tangent);
        const float r = (outer ? 49.f : 40.f) * (.04f + sq(1 - v)) * (1 + .065f * std::sin(12 * turn * v));
        return p + r * (normal * std::cos(a) + axis * std::sin(a));
    };
    const auto weighted = [&](Vec3 p, float v) {
        if (v < .54f)
            return Vertex{p, ease(.2f, .51f, v), root, bend};
        return Vertex{p, ease(.56f, .88f, v), bend, tip};
    };
    m.surface(root, Mantle, 14, 36, [&](float u, float v, int) { return weighted(section(turn * u, v), v); });
    for (int i = 0; i < 8; ++i) {
        const float v = .13f + .092f * i;
        const float r = (1 - v) * 10;
        const Vec3 p = section(0, v);
        m.surface(root, Ridge, 8, 4, [&](float u, float t, int) {
            const float angle = turn * u;
            const float h = t * .5f;
            return weighted(p + Vec3(r * (.76f * std::sin(pi * t) + .23f * t), r * (1 - h) * std::cos(angle),
                                     r * (1 - h) * std::sin(angle)),
                            v);
        });
    }
}

void sentinel(Flesh& m, float rank) {
    m.pin(Pelvis, kCentre);
    m.pin(Spine, kCentre);
    m.oval(Spine, Mantle, {-31, 0, 562}, {202, 233, 221}, 36);
    eye(m);
    rings(m, rank);
    for (const auto& b : kSides) {
        const float s = b.sign;
        tendril(m, b, true, rank);
        tendril(m, b, false, rank);
        // Bony supraorbital ridges continue behind the skull as a pair of swept horns.
        m.tube(Spine, Ridge,
               {{102, s * 151, 631, 22},
                {92, s * 184, 664, 48},
                {58, s * 181, 696, 52},
                {22, s * 157, 735, 41},
                {-45, s * 151, 748, 28},
                {-126, s * 149, 727, 11}},
               16);
        const float crest = rank * 26;
        for (int i = 0; i < int(rank); ++i) {
            const float y = 94.f - 48 * i;
            m.tube(Spine, Hook,
                   {{17, s * y, 746, 30},
                    {19, s * (y + 24), 787, 26},
                    {-7, s * (y + 26), 837 + 29 * i, 19},
                    {-87, s * (y + 9), 859 + 37 * i, 1}},
                   11);
        }
        m.tube(Spine, Hook,
               {{44, s * 148, 711, 38},
                {7, s * 185, 749, 39},
                {-48, s * 217, 797, 31},
                {-132, s * 227, 824 + crest, 17},
                {-196, s * 211, 826 + crest, 1}},
               15);
        for (int i = 0; i < 4; ++i) {
            const float z = 638.f - 44 * i;
            const float y = 202 + 18 * std::sin(.9f * i);
            m.tube(Spine, Ridge,
                   {{86, s * (y - 55), z - 19, 13},
                    {21, s * y, z, 29},
                    {-53, s * y, z + 27, 27},
                    {-137, s * (y - 19), z + 32, 14},
                    {-218, s * (y - 52), z + 38, 1}},
                   11, .57f);
            m.oval(Spine, Gland, {47, s * (y - 7), z - 12}, {8, 14, 6}, 10);
        }
        for (int i = 0; i < 2 + int(rank); ++i) {
            const float y = 41.f + i * 30;
            m.tube(Spine, Ridge,
                   {{-24, s * y, 743, 13},
                    {-73, s * y, 778 - i * 7, 20},
                    {-149, s * (y + 6), 781 - i * 11, 12},
                    {-198, s * (y + 27), 752 - i * 10, 1}},
                   10);
        }
        m.tube(Spine, Hook,
               {{100, s * 118, 446, 27},
                {116, s * 148, 396, 24},
                {142, s * 143, 367, 14},
                {177, s * 111, 343, 1}},
               12);
    }
}

void sail(Flesh& m, const Side& b, bool rear, float rank) {
    const float s = b.sign;
    const Vec3 anchor(rear ? -78 : 18, s * 86, 668);
    auto point = [&](float u, float v) {
        const float w = (2 * u - 1) * s;
        const float span = rear ? 465 + rank * 19 : 594 + rank * 24;
        const float scallop = 1 - .042f * rank * ease(.38f, .88f, v) * sq(std::sin(6 * pi * v));
        const float chord =
            (rear ? 84 : 118) * std::sqrt(std::max(.0004f, 1 - sq(2 * v - 1))) * (.62f + .59f * v) * scallop;
        const float x = (rear ? -399 : -82) * v - 127 * v * v * v + chord * w;
        const float z = (rear ? 98 : 278) * v + 82 * std::sin(pi * v) + (1 - w * w) * 29 * std::sin(pi * v);
        return anchor + Vec3(x, s * (span * v + chord * w * .18f), z);
    };
    m.surface(b.fin, Wing, 12, 28, [&](float u, float v, int) { return Vertex{point(u, v)}; }, false);
    auto vein = [&](float a, float c, float start, float end, float size, int dye) {
        std::array<Vec4, 13> line;
        for (int i = 0; i <= 12; ++i) {
            const float v = i / 12.f;
            const float u = glm::mix(a, c, ease(0, 1, v));
            line[i] = {point(u, glm::mix(start, end, v)), size * (1.35f - .8f * v)};
        }
        m.path(b.fin, dye, line, 6);
    };
    vein(0, 0, 0, 1, s > 0 ? 3.f : 6.f, Mantle);
    vein(1, 1, 0, 1, s > 0 ? 6.f : 3.f, Mantle);
    vein(.5f, .61f, 0, 1, 2.4f, Ridge);
    for (int i = 0; i < 4; ++i) {
        const float v = .08f + i * .18f;
        vein(.5f + .11f * v, s > 0 ? 0.f : 1.f, v, v + .23f, 1.65f, Mantle);
        vein(.5f + .11f * v, s > 0 ? 1.f : 0.f, v, v + .26f, 1.35f, Ridge);
    }
    m.oval(b.fin, Ridge, anchor, {34, 34, 29}, 12);
}

void leg(Flesh& m, const Side& b, int pair, float rank) {
    const float s = b.sign;
    const float reach = 1.f - pair;
    const Joint upper = pair == 0 ? b.arm : pair == 1 ? b.hip : b.hand;
    const Joint lower = pair == 0 ? b.elbow : pair == 1 ? b.knee : b.ankle;
    const Vec3 socket(17 + reach * 89, s * 83, 551 - 28 * pair);
    const Vec3 hinge(41 + reach * 235, s * (231 + 24 * pair + rank * 9), 461 - 39 * pair);
    const Vec3 toe(31 + reach * 319, s * (176 + pair * 34), 213 - 29 * pair);
    m.pin(upper, socket);
    m.pin(lower, hinge);
    const Vec3 muscle = glm::mix(socket, hinge, .43f) + kZ * 22.f;
    const float r = pair == 0 ? 35.f : 26.f;
    m.tube(upper, Mantle,
           {{socket, r * .74f}, {muscle, r}, {glm::mix(muscle, hinge, .75f), r * .49f}, {hinge, r * .42f}},
           12);
    m.tube(upper, Ridge, {{socket + 15.f * kZ, 6}, {muscle + kZ * (r - 3), 7}, {hinge + 9.f * kZ, 3}});
    m.oval(lower, Tendon, hinge, {22, 19, 20}, 12);
    const Vec3 shin = glm::mix(hinge, toe, .45f) + Vec3(19 * reach, s * 38, -5);
    m.tube(lower, Mantle, {{hinge, 16}, {glm::mix(hinge, shin, .48f), 21}, {shin, 15}, {toe, 7}}, 11);
    m.tube(lower, Hook,
           {{toe, 11},
            {toe + Vec3(9, -s * 32, -44), 9},
            {toe + Vec3(33, -s * 65, -52), 6},
            {toe + Vec3(41, -s * 89, -25), .7f}},
           9);
    for (int i = 0; i <= int(rank); ++i) {
        const auto p = glm::mix(shin, toe, .31f * i);
        m.tube(lower, Hook, {{p, 8}, {p + Vec3(-20, -s * 26, -8), 4}, {p + Vec3(-31, -s * 41, -3), .6f}});
    }
}

void abdomen(Flesh& m, float rank) {
    m.pin(Tail, {-105, 0, 545});
    // Paired dorsal plates stop short of the distensible ventral blood sac.
    const auto point = [&](float a, float v, float offset) {
        const auto r = std::sqrt(std::max(.0001f, 1 - sq(2 * v - 1))) * (132 + rank * 13) * (1 + .18f * v);
        const Vec3 axis(-119 - 532 * v, 0, 550 - 354 * v + 119 * v * v);
        const Vec3 up = unit(Vec3(-354 + 238 * v, 0, 532), kZ);
        return axis + (r + offset) * (kY * std::cos(a) + up * std::sin(a));
    };
    m.hose(Spine, Tendon, {-71, 0, 573}, {-129, 0, 571}, {-163, 0, 516}, {-213, 0, 483}, 57, Tail);
    m.surface(Tail, Blood, 30, 32, [&](float u, float v, int) { return Vertex{point(-turn * u, v, 0)}; });
    for (int i = 0; i < 6; ++i) {
        const float p = .03f + .15f * i;
        m.surface(
            Tail, Mantle, 26, 9,
            [&](float u, float v, int) {
                const float a = pi * (1.14f - 1.28f * u);
                const float edge = .26f * std::sin(pi * v);
                const float t = p + .162f * v + .029f * std::sin(a) * (1 - v);
                return Vertex{point(a, t, 7 + 42 * edge)};
            },
            false);
        m.surface(
            Tail, Ridge, 28, 3,
            [&](float u, float v, int) {
                const float a = pi * (1.14f - 1.28f * u);
                return Vertex{point(a, p + .149f + .014f * v, 10 + 2 * std::sin(pi * v))};
            },
            false);
        for (float s : {1.f, -1.f}) {
            const Vec3 pore = point(s > 0 ? .06f : pi - .06f, p + .085f, 16);
            m.oval(Tail, Tendon, pore, {17, 10, 11}, 10);
            m.oval(Tail, Gland, pore + 8.f * s * kY, {10, 4, 6}, 8);
        }
    }
    m.tube(Tail, Hook, {{-590, 0, 339, 36}, {-633, 0, 320, 27}, {-689, 0, 326, 18}, {-755, 0, 366, 1}}, 14);
}

void proboscis(Flesh& m, float rank) {
    m.pin(Neck, {110, 0, 612});
    m.pin(Head, {194, 0, 580});
    m.pin(Tip, {290, 0, 515});
    m.hose(Spine, Tendon, {48, 0, 592}, {89, 0, 663}, {165, 0, 613}, {224, 0, 553}, 69, Head);
    m.oval(Neck, Mantle, {142, 0, 620}, {98, 102, 84}, 20);
    m.oval(Head, Mantle, {228, 0, 579}, {124, 132, 125}, 28);
    m.oval(Head, Ridge, {232, 0, 648}, {103, 101, 70}, 20);
    for (const auto& b : kSides) {
        const float s = b.sign;
        m.oval(Head, Pupil, {270, s * 88, 608}, {80, 63, 86}, 22);
        m.oval(Head, Cell, {279, s * 95, 610}, {76, 62, 79}, 26);
        m.oval(Head, Glint, {335, s * 120, 646}, {8, 7, 9}, 10);
        m.tube(Head, Ridge,
               {{212, s * 47, 688, 15},
                {273, s * 66, 721, 11},
                {293, s * 110, 789, 7},
                {251, s * 184, 842 + rank * 16, 4},
                {174, s * 233, 856 + rank * 23, 2}},
               9);
        m.oval(Head, Gland, {174, s * 233, 856 + rank * 23}, {7, 7, 9}, 8);
        m.tube(Head, Hook,
               {{251, s * 86, 526, 28},
                {288, s * 116, 490, 25},
                {356, s * 131, 430, 17},
                {406, s * 96, 385, 10},
                {436, s * 55, 390, 1}},
               13);
        m.tube(Head, Tendon,
               {{245, s * 65, 501, 15}, {272, s * 90, 425, 10}, {328, s * 71, 365, 5}, {371, s * 42, 321, 1}},
               9);
        for (int i = 0; i <= int(rank); ++i) {
            m.tube(Head, Hook,
                   {{209, s * (71 + i * 23), 656 - i * 17, 16},
                    {176, s * (101 + i * 25), 711 - i * 17, 12},
                    {104, s * (127 + i * 28), 746 - i * 17, 1}},
                   10);
        }
    }
    m.oval(Head, Tendon, {308, 0, 531}, {61, 61, 69}, 19);
    m.tube(Tip, Mantle,
           {{288, 0, 525, 43}, {334, 0, 480, 40}, {397, 0, 409, 31}, {458, 0, 335, 21}, {495, 0, 280, 13}},
           16);
    m.tube(Tip, Hook, {{483, 0, 304, 14}, {512, 0, 249, 11}, {544, 0, 187, 7}, {562, 0, 125, 1}}, 11);
    for (float s : {-1.f, 1.f})
        m.tube(Tip, Ridge,
               {{327, s * 29, 485, 8}, {402, s * 26, 409, 7}, {464, s * 15, 335, 5}, {502, s * 9, 271, 1}},
               8);
}

void parasite(Flesh& m, float rank) {
    const Vec3 thorax{0, 0, 601};
    m.pin(Pelvis, thorax);
    m.pin(Spine, thorax);
    m.oval(Spine, Tendon, thorax, {167, 119, 126}, 26);
    m.oval(Spine, Mantle, {0, 0, 653}, {163, 138, 124}, 28);
    m.tube(Spine, Ridge,
           {{141, 0, 663, 9},
            {103, 0, 733, 31},
            {46, 0, 764, 32},
            {-54, 0, 761, 30},
            {-143, 0, 701, 14},
            {-193, 0, 642, 1}},
           12, .45f);
    abdomen(m, rank);
    proboscis(m, rank);
    for (const auto& b : kSides) {
        m.pin(b.fin, {10, b.sign * 86, 668});
        for (int i = 0; i < 3; ++i)
            leg(m, b, i, rank);
        sail(m, b, false, rank);
        sail(m, b, true, rank);
        for (int i = 0; i < 4; ++i) {
            const float x = 94.f - 63 * i;
            m.tube(Spine, Ridge,
                   {{x, b.sign * 112, 676, 20},
                    {x - 20, b.sign * 128, 617, 24},
                    {x - 53, b.sign * 107, 561, 12},
                    {x - 77, b.sign * 58, 531, 2}},
                   10, .58f);
        }
    }
}

struct Flight : Motion {
    using Motion::Motion;
    void hover(bool insect) {
        const float effort = walking ? 1.f : 0.f;
        const float lift = (insect ? 15 : 21) * wave + 9 * swing + 13 * cast - 17 * hit;
        move(Pelvis, Pelvis, {0, 0, 0},
             {(insect ? 113.f : 178.f) * lunge - 66 * prepare - 57 * hit + 23 * swing,
              13 * wave + 26 * inspect, lift + 19 * effort});
    }

    void gaze() {
        hover(false);
        const float wobble = life * std::sin(time * 4.7f);
        move(Spine, Pelvis,
             {.04f * wave + .09f * swing, .06f * wobble - .22f * hit + .12f * lunge - .69f * fall,
              .17f * inspect});
        const float blink = life * ease(.982f, .999f, std::cos(2.47f * time + 1.16f));
        const float shut = std::min(1.f, blink + .89f * hit + .32f * prepare + fall);
        move(Neck, Spine, {0, .658f * shut - .11f * cast, 0});
        move(Tail, Spine, {0, -.655f * shut + .071f * cast, 0});
        move(Head, Spine, {0, .089f * wave - .14f * lunge - .09f * cast, .15f * wobble + .39f * inspect});
        move(Tip, Head, {}, {}, {1, 1 + .13f * wave + .19f * cast - .25f * hit, 1});
        for (const auto& b : kSides) {
            const float s = b.sign;
            const float sway = life * std::sin(time * 3.44f + s);
            const float tilt = (s > 0 ? .27f : -.54f) + .094f * wave + .23f * cast;
            move(b.fin, Pelvis,
                 {s * (time * .59f * life + .69f * cast), glm::mix(tilt, pi * .5f, fall),
                  s * (.32f + .15f * wobble + .22f * inspect) * life},
                 {0, 0, -211 * fall});
            move(b.arm, Spine,
                 {s * (.13f * sway + .23f * cast + .16f * hit + .93f * fall), -.53f * lunge + .19f * prepare,
                  s * .21f * inspect});
            move(b.elbow, b.arm, {s * .19f * wobble, -.28f * lunge + .24f * sway, 0});
            move(b.hand, b.elbow, {s * .24f * sway, .25f * wave + .42f * lunge, 0});
            move(b.hip, Spine,
                 {s * (.081f * wave + .21f * inspect + 1.08f * fall),
                  -.16f * sway - .86f * lunge + .19f * prepare, 0});
            move(b.knee, b.hip, {s * .15f * wobble, -.38f * lunge + .28f * wave, 0});
            move(b.ankle, b.knee, {0, .29f * sway - .19f * cast, s * .24f * wave});
        }
    }

    void feed() {
        hover(true);
        const float sway = life * std::sin(time * 4.6f);
        move(Spine, Pelvis,
             {.064f * swing, .027f * wave - .22f * hit + .073f * swing - .11f * lunge + .082f * fall,
              .19f * inspect});
        move(Neck, Spine, {0, .04f * wave - .12f * lunge - .14f * cast, .052f * sway});
        move(Head, Neck,
             {.13f * inspect, .08f * sway - .17f * lunge + .07f * prepare + .23f * hit - .61f * fall,
              .19f * inspect});
        move(Tip, Head, {0, -.66f * lunge - .58f * cast + .11f * wave - .27f * fall, 0},
             {34 * lunge, 0, -8 * lunge});
        move(Tail, Spine,
             {.09f * sway, .087f * wave + .13f * cast - .096f * lunge + .43f * fall, .09f * swing}, {},
             {1, 1 + .037f * sway, 1 + .043f * sway});
        for (const auto& b : kSides) {
            const float s = b.sign;
            const float ripple = life * std::sin(time * 5.2f + s);
            const float flap = std::sin(47 * time) * (walking ? .55f : .38f);
            move(b.fin, Spine,
                 {s * ((flap - .32f + .18f * prepare + .08f * lunge) * life - .56f * fall), -.087f * sway,
                  s * (.12f * ripple + .32f * fall)});
            move(
                b.arm, Spine,
                {s * (.12f * ripple + .14f * hit + .94f * fall), -.4f * lunge + .2f * prepare, .14f * swing});
            move(b.elbow, b.arm,
                 {s * (.18f * sway + .45f * fall), -.66f * lunge + .39f * prepare + .29f * inspect, 0});
            move(b.hip, Spine,
                 {s * (.12f * wave + .17f * cast + .91f * fall), .24f * sway + .16f * lunge, 0});
            move(b.knee, b.hip, {s * (.13f * ripple + .42f * fall), .16f * wave - .39f * hit, 0});
            move(b.hand, Spine, {s * (.08f * sway + .87f * fall), .15f * ripple + .19f * cast, 0});
            move(b.ankle, b.hand, {s * (.13f * ripple + .48f * fall), .22f * sway - .27f * hit, 0});
        }
    }

    void descend() {
        if (fall > 0) {
            const float offset = rig.lyingHeight * sq(fall);
            for (auto& m : bones)
                m[3].z += offset;
        }
    }
};
} // namespace

BonePalette animateAberration(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    Flight flight(rig, pose, seconds, duration);
    if (rig.variant < 3)
        flight.gaze();
    else
        flight.feed();
    flight.descend();
    return flight.bones;
}

void buildAberration(Actor& actor, const core::Image&, u32 variant) {
    auto& rig = actor.rig;
    rig.variant = variant % 6;
    actor.surface.picture = cuticle(rig.variant);
    Flesh m(actor);
    const float rank = static_cast<float>(rig.variant % 3);
    if (rig.variant < 3)
        sentinel(m, rank);
    else
        parasite(m, rank);
    rig.lyingHeight = clearance(actor, animateAberration(rig, Pose::Dead, 0, 0));
}
} // namespace mm6r::assets
