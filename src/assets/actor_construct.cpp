#include "mm6r/assets/actor.h"

#include "construct_mesh.h"

namespace mm6r::assets {
namespace {
using namespace mechanism;

enum Dye {
    Enamel,
    Edge,
    Iron,
    Alloy,
    Brass,
    Seal,
    Light,
    Lens,
    Copper,
    Stripe,
    Grille,
    Hose,
    Ceramic,
    Vent,
    Core,
    Glass
};

struct Finish {
    Vec3 paint, trim, lamp;
};
constexpr Finish kLivery[]{{{104, 149, 156}, {220, 170, 99}, {255, 109, 42}},
                           {{163, 57, 40}, {231, 194, 143}, {126, 239, 255}},
                           {{58, 73, 102}, {244, 167, 55}, {173, 255, 192}},
                           {{122, 52, 36}, {215, 156, 78}, {255, 87, 37}}};

core::Image foundry(u32 id) {
    const auto& f = kLivery[id];
    return atlas([&](int dye, float u, float v, float grain) {
        const float a = turn * u, b = turn * v;
        const float cloud =
            std::cos(a * 3 + b) + .59f * std::sin(a * 7 - b * 5) + .31f * std::sin(a * 17 + b * 12);
        const float score = std::sin(22 * b + .14f * std::sin(8 * a)) + .34f * std::sin(44 * a + 29 * b);
        const float rim = ease(.16f, 0, std::min(v, 1 - v));
        const float cut = ease(.6f, .98f, rim * .78f + .2f * cloud + .32f * grain);
        const float pitting = ease(.57f, .73f, .23f * cloud + grain);
        const float patina = .88f + .067f * cloud + .11f * grain + .03f * score - .22f * pitting;
        Vec3 c = f.paint;
        switch (dye) {
        case Enamel:
        case Ceramic:
        case Stripe: {
            if (dye == Ceramic)
                c = Vec3(217, 208, 180);
            if (dye == Stripe)
                c = glm::mix(Vec3(42, 40, 36), f.trim, ease(-.06f, .06f, std::cos(8 * a + 2 * b)));
            // The paint burns through at the crimp and along the pressed corners.
            const float fold = ease(.16f, .01f, std::abs(std::sin(4 * a)));
            const float scuff = ease(.52f, .85f, .26f * cloud + .36f * grain + .39f * fold);
            const float seam = ease(.055f, .01f, std::abs(std::min(v, 1 - v) - .42f));
            c = glm::mix(c * (1 - .16f * rim - .22f * seam + .065f * fold), Vec3(188, 180, 162),
                         std::max(cut, scuff));
            c = glm::mix(c, Vec3(83, 45, 25), pitting * .6f) * patina;
            break;
        }
        case Edge:
            c = f.trim * patina;
            break;
        case Iron:
            c = Vec3(68, 78, 89) * patina;
            break;
        case Alloy:
            c = Vec3(181, 192, 195) * (patina + .045f * score);
            break;
        case Brass:
            c = Vec3(208, 152, 74) * (patina + .055f * score);
            break;
        case Seal:
            c = Vec3(25, 28, 36) * patina;
            break;
        case Copper:
            c = Vec3(171, 84, 46) * patina;
            break;
        case Hose:
            c = Vec3(55, 57, 59) * (patina + .19f * std::cos(23 * b));
            break;
        case Grille:
            c = Vec3(89, 87, 83) * patina * (.36f + .6f * ease(.53f, .82f, std::cos(11 * b)));
            break;
        case Vent:
            c = f.lamp * (.3f + .67f * ease(-.25f, 0, std::sin(a * 12))) * (1 - .4f * rim);
            break;
        case Lens:
            c = f.lamp * (1.14f - .39f * rim + .08f * cloud) + Vec3(50) * ease(.89f, 1, std::sin(b));
            break;
        case Light:
            c = glm::mix(f.lamp, Vec3(255, 251, 218), .62f + .26f * std::sin(b));
            break;
        case Core:
            c = glm::mix(Vec3(117, 21, 14), f.lamp, ease(-1.f, 1.f, cloud + .21f * score));
            break;
        case Glass:
            c = Vec3(33, 60, 82) * (.7f + .2f * cloud + v * .6f);
            break;
        }
        return Vec4(c, 255);
    });
}

struct Machine : Mesh {
    explicit Machine(Actor& actor)
        : Mesh{{actor,
                {{{.5f, .24f},
                  {.36f, .67f},
                  {.53f, .72f},
                  {.3f, .87f},
                  {.36f, .82f},
                  {.72f, .05f},
                  {.23f, 0},
                  {.27f, 0},
                  {.42f, .77f},
                  {.53f, .12f},
                  {.61f, .46f},
                  {.65f, .06f},
                  {.44f, .11f},
                  {.46f, 0},
                  {.32f, .12f},
                  {.25f, .08f}}}}} {}

    // Pressed plate with clipped corners, two bevels and an offset upper face.
    void plate(Joint joint, int dye, Vec3 p, Vec3 half, Vec3 lean = {}, float crown = .86f, float pitch = 0) {
        constexpr Vec2 profile[] = {{1, .68f},   {.73f, 1},   {-.71f, 1}, {-1, .66f},
                                    {-1, -.66f}, {-.71f, -1}, {.73f, -1}, {1, -.68f}};
        constexpr Vec2 levels[] = {{-1, .01f}, {-1, .87f},   {-.86f, 1}, {-.74f, 1},
                                   {.74f, 1},  {.88f, .98f}, {1, .85f},  {1, .01f}};
        surface(joint, dye, 8, 7, [&](float u, float, int row) {
            const auto level = levels[row];
            const Vec2 q =
                profile[static_cast<int>(u * 8) % 8] * level.y * glm::mix(1.f, crown, .5f + .5f * level.x);
            const auto v = Vec3(q.x, q.y, level.x) * half + lean * level.x;
            return Vertex{p + Vec3(v.x * std::cos(pitch) + v.z * std::sin(pitch), v.y,
                                   v.z * std::cos(pitch) - v.x * std::sin(pitch))};
        });
    }
    void drum(Joint joint, int dye, Vec3 p, Vec3 axis, float r, float h, int sides = 14) {
        tube(joint, dye,
             {{p - axis * h, r * .02f},
              {p - axis * h, r * .86f},
              {p - axis * (h * .76f), r},
              {p + axis * (h * .76f), r},
              {p + axis * h, r * .86f},
              {p + axis * h, r * .02f}},
             sides);
    }
    void hinge(Joint j, Vec3 p, float s, float radius, float length) {
        drum(j, Iron, p, kY, radius, length);
        const Vec3 side = p + kY * (s * length);
        drum(j, Alloy, side, kY, radius * .78f, 5);
        drum(j, Seal, side + kY * (s * 5), kY, radius * .55f, 3);
        drum(j, Brass, side + kY * (s * 8), kY, radius * .36f, 4, 6);
    }
};

void chassis(Machine& m, float rank) {
    m.pin(Pelvis, {-16, 0, 480});
    m.pin(Spine, {-13, 0, 548});
    m.pin(Neck, {17, 0, 813});
    m.pin(Head, {37, 0, 869});
    m.pin(Tail, {130, 0, 705});
    m.pin(Tip, {-139, 0, 735});
    m.actor.rig.stride = m.actor.rig.height * (.435f - .017f * rank);
    for (const auto& side : kSides) {
        const float s = side.sign;
        const float y = s * (81 + 7 * rank);
        m.pin(side.hip, {-16, y, 472});
        m.pin(side.knee, {43, y, 268});
        m.pin(side.ankle, {-18, y, 75});
        const float shoulder = s * (185 + 13 * rank);
        m.pin(side.arm, {-6, shoulder, 753});
        m.pin(side.fin, {-4, shoulder, 784});
        m.pin(side.elbow, {-36, shoulder + 18 * s, 558});
        m.pin(side.hand, {71, shoulder + 17 * s, 388});
    }
}

void leg(Machine& m, const Side& b, float rank) {
    const float s = b.sign;
    const Vec3 hip = m.pivot(b.hip), knee = m.pivot(b.knee), ankle = m.pivot(b.ankle);
    m.hinge(b.hip, hip, s, 53, 51);
    m.plate(b.hip, Iron, (hip + knee) * .5f, {45, 48, 102}, {-28, 0, 0}, 1);
    m.plate(b.hip, Enamel, hip + Vec3(56, 0, -92), {34, 50 + rank * 3, 72}, {-18, 0, 0}, 1.19f);
    m.plate(b.hip, Edge, hip + Vec3(50, 0, -52), {41, 56 + rank * 3, 7});
    for (float wing : {-1.f, 1.f}) {
        const Vec3 off(-24, wing * 42, 0);
        m.tube(b.hip, Alloy, {{hip + off, 12}, {knee + off, 12}}, 10);
        m.tube(b.hip, Copper, {{hip + off, 16}, {glm::mix(hip, knee, .52f) + off, 16}}, 10);
    }
    m.hinge(b.knee, knee, s, 44, 57);
    m.plate(b.knee, Enamel, knee + Vec3(37, 0, 4), {27, 45, 47}, {6, 0, 0}, 1.19f);
    m.plate(b.knee, Edge, knee + Vec3(64, 0, 5), {5, 31, 6});
    m.plate(b.knee, Iron, ankle + Vec3(14, 0, 92), {35, 43, 93}, {22, 0, 0});
    m.plate(b.knee, Enamel, ankle + Vec3(55, 0, 94), {32 + rank * 3, 49, 76}, {21, 0, 0}, 1.13f);
    m.plate(b.knee, Edge, ankle + Vec3(71, 0, 156), {43 + rank * 3, 56, 6});
    m.plate(b.knee, Iron, ankle + Vec3(91 + rank * 3, 0, 94), {5, 26, 53}, {16, 0, 0}, 1.32f);
    for (int i = 0; i < 3; ++i)
        m.plate(b.knee, i == 0 ? Edge : Alloy, ankle + Vec3(100 + rank * 3 + i * 5, 0, 103 + i * 15),
                {6, 21, 4}, {}, 1);
    m.plate(b.knee, Edge, ankle + Vec3(91 + rank * 3, 0, 76), {5, 6, 17}, {5, 0, 0}, 1);
    m.plate(b.knee, Grille, ankle + Vec3(54, 49 * s, 99), {19, 5, 43}, {9, 0, 0});
    for (float y : {-26.f, 26.f}) {
        const Vec3 a = knee + Vec3(-47, y, -6), c = ankle + Vec3(-22, y, 7);
        m.tube(b.knee, Alloy, {{a, 11}, {c, 11}}, 8);
        m.tube(b.knee, Iron, {{a, 17}, {glm::mix(a, c, .61f), 17}}, 10);
    }
    m.hinge(b.ankle, ankle, s, 37, 52);
    m.plate(b.ankle, Seal, ankle + Vec3(33, 0, -63), {111, 62, 12}, {}, 1);
    m.plate(b.ankle, Iron, ankle + Vec3(33, 0, -44), {108, 61, 19}, {-6, 0, 0});
    m.plate(b.ankle, Enamel, ankle + Vec3(73, 0, -23), {66, 60, 22}, {-17, 0, 0});
    for (int i = 0; i < 3; ++i)
        m.plate(b.ankle, Alloy, ankle + Vec3(133, i * 36 - 36, -43), {18, 16, 16}, {-6, 0, 0});
}

void mask(Machine& m, float rank) {
    m.drum(Neck, Iron, {24, 0, 844}, kZ, 45, 42);
    m.drum(Neck, Brass, {24, 0, 843}, kZ, 47, 7);
    m.plate(Head, Iron, {45, 0, 900}, {68, 58, 59}, {6, 0, 0}, 1.2f);
    m.plate(Head, Seal, {86, 0, 921}, {48, 72, 32}, {2, 0, 0});
    m.plate(Head, Enamel, {33, 0, 955}, {95, 79, 37}, {-11, 0, 0}, .69f);
    m.plate(Head, Edge, {54, 0, 933}, {90, 80, 6}, {-3, 0, 0});
    m.plate(Head, Iron, {105, 0, 871}, {26, 37, 30}, {9, 0, 0});
    m.plate(Head, Seal, {132, 0, 871}, {6, 24, 22}, {8, 0, 0});
    for (int i = 0; i < 4; ++i)
        m.plate(Head, i == 3 ? Edge : Alloy, {135 + 3 * i, 0, 855 + 10 * i}, {5, 20, 2}, {1, 0, 0}, 1);
    m.plate(Head, Enamel, {139, 0, 908}, {9, 8, 20}, {4, 0, 0}, .73f);
    m.drum(Head, Iron, {113, 0, 960}, kX, 16, 8);
    m.drum(Head, Brass, {122, 0, 960}, kX, 12, 4, 10);
    m.drum(Head, Glass, {127, 0, 960}, kX, 9, 3, 10);
    m.drum(Head, Lens, {130, 0, 960}, kX, 4, 2, 8);
    for (const auto& side : kSides) {
        const float s = side.sign;
        m.hinge(Head, {40, s * 54, 910}, s, 38, 18);
        m.plate(Head, Enamel, {98, s * 48, 878}, {29, 17, 32}, {8, s * 11, 0});
        m.drum(Head, Alloy, {129, s * 49, 880}, kX, 7, 4, 6);
        m.plate(Head, Iron, {129, s * 51, 893}, {7, 17, 4}, {2, s * 3, 0});
        m.plate(Head, Edge, {122, s * 34, 956}, {8, 18, 4}, {-2, 0, 0}, 1);
        m.tube(Head, Lens,
               {{133, s * 4, 908, 5}, {137, s * 16, 909, 8}, {133, s * 45, 917, 8}, {119, s * 66, 919, 3}},
               10);
        m.tube(Head, Light, {{141, s * 11, 910, 2}, {140, s * 39, 916, 3}}, 8);
        m.hose(Neck, Copper, {0, s * 33, 805}, {-60, s * 67, 816}, {-39, s * 68, 892}, {40, s * 60, 890}, 8,
               Head);
        if (rank > 0) {
            m.plate(Head, Edge, {5, s * 70, 960}, {44, 8, 8}, {-6, 0, 0}, .9f, .61f);
            m.plate(Head, Enamel, {-31, s * 71, 980}, {37 + rank * 17, 10, 11}, {}, .3f, .56f);
        }
    }
    if (rank == 2)
        m.plate(Head, Edge, {23, 0, 984}, {64, 12, 25}, {-32, 0, 0}, .56f);
}

// The chest turbine and the exhaust stack sit on independent bearings.
void breastplate(Machine& m, float rank) {
    m.plate(Pelvis, Iron, {-17, 0, 486}, {78, 106, 62}, {0, 0, 0}, 1.2f);
    m.plate(Pelvis, Enamel, {43, 0, 485}, {51, 70, 53}, {13, 0, 0}, 1.36f);
    m.plate(Pelvis, Iron, {108, 0, 496}, {9, 49, 23}, {11, 0, 0}, 1.2f);
    m.plate(Pelvis, Edge, {117, 0, 496}, {7, 31, 9}, {4, 0, 0}, 1.2f);
    m.drum(Spine, Seal, {-11, 0, 589}, kZ, 68, 75, 18);
    for (int i = 0; i < 4; ++i)
        m.drum(Spine, i == 0 ? Brass : Iron, {-12, 0, 542 + i * 24}, kZ, 82.f + i * 4, 9, 18);
    m.plate(Spine, Iron, {-10, 0, 712}, {103, 122, 110}, {8, 0, 0}, 1.32f);
    m.plate(Spine, Enamel, {14, 0, 748}, {115, 151, 82}, {5, 0, 0}, 1.1f);
    m.plate(Spine, Iron, {1, 0, 810}, {102, 128, 26});
    m.drum(Spine, Iron, {123, 0, 705}, kX, 75, 22, 24);
    m.ring(Spine, Edge, {146, 0, 705}, kY, kZ, 60, 8);
    m.drum(Tail, Seal, {148, 0, 705}, kX, 53, 7, 24);
    m.ring(Tail, Lens, {155, 0, 705}, kY, kZ, 36, 6);
    m.drum(Tail, Light, {155, 0, 705}, kX, 17, 5, 12);
    for (int i = 0; i < 8; ++i) {
        const float a = turn * i / 8;
        m.drum(Tail, Alloy, {156, 48 * std::cos(a), 705 + 48 * std::sin(a)}, kX, 5, 3, 6);
    }
    m.plate(Spine, Iron, {-119, 0, 701}, {39, 95, 115});
    m.drum(Tip, Grille, {-156, 0, 735}, kX, 64, 12, 20);
    m.ring(Tip, Brass, {-168, 0, 735}, kY, kZ, 54, 7);
    for (const auto& b : kSides) {
        const float s = b.sign;
        m.plate(Spine, Enamel, {95, s * 102, 733}, {44, 49 + rank * 3, 72}, {-3, s * 12, 0}, 1.3f);
        m.plate(Spine, Iron, {146, s * 104, 738}, {8, 36, 41}, {2, s * 11, 0}, 1.16f);
        for (int i = 0; i < 3; ++i)
            m.plate(Spine, i == 2 ? Lens : Seal, {155, s * (99 + 6 * i), 716 + 21 * i}, {6, 27, 6}, {}, 1);
        m.tube(
            Spine, Edge,
            {{134, s * 11, 791, 6}, {147, s * 58, 793, 7}, {145, s * 133, 813, 7}, {113, s * 157, 813, 4}});
        m.drum(Spine, Alloy, {143, s * 109, 677}, kX, 9, 4, 6);
        m.plate(Spine, Edge, {91, s * 94, 664}, {38, 49, 9}, {}, 1);
        m.hose(Pelvis, Copper, {4, s * 82, 493}, {117, s * 98, 533}, {74, s * 64, 564}, {98, s * 84, 674}, 12,
               Spine);
        m.hose(Pelvis, Hose, {-50, s * 64, 482}, {-123, s * 103, 499}, {-120, s * 75, 563},
               {-90, s * 100, 682}, 16, Spine);
        const Vec3 p(-120, s * 102, 730 + rank * 13);
        m.drum(Spine, Iron, p, kZ, 35, 113);
        m.drum(Spine, Copper, p + 89.f * kZ, kZ, 38, 11);
        m.drum(Spine, Seal, p + 112.f * kZ, kZ, 25, 4);
        const Vec3 top = m.pivot(b.fin);
        m.plate(b.fin, Iron, top + Vec3(0, s * 12, 0), {99, 87, 57}, {-12, -18 * s, 0}, .86f);
        m.plate(b.fin, Enamel, top + Vec3(-1, s * 18, 19), {112 + rank * 5, 93 + rank * 5, 51 + rank * 7},
                {-14, -19 * s, 0}, .78f);
        m.plate(b.fin, Edge, top + Vec3(7, s * 30, -19), {114 + rank * 5, 94 + rank * 5, 8}, {-1, -2 * s, 0},
                .99f);
        for (int i = 0; i <= int(rank); ++i)
            m.plate(b.fin, Ceramic, top + Vec3(104 + rank * 4, s * (8 + i * 17), 12), {6, 5, 18},
                    {-8, -5 * s, 0});
        if (rank == 0 && s > 0) {
            const auto mast = top + Vec3(-32, 28, 72);
            m.drum(b.fin, Iron, mast, kZ, 19, 14);
            m.tube(b.fin, Alloy, {{mast, 6}, {mast + Vec3(-8, 6, 51), 4}, {mast + Vec3(-19, 13, 107), 2}});
            m.oval(b.fin, Lens, mast + Vec3(-19, 13, 107), {6, 6, 9}, 8);
        } else if (rank == 1) {
            const auto pipe = top + Vec3(-72, s * 34, 68);
            const auto axis = unit(Vec3(-.43f, s * .27f, 1), kZ);
            m.drum(b.fin, Iron, pipe, axis, 27, 52);
            m.drum(b.fin, Edge, pipe + 42.f * axis, axis, 30, 7);
            m.drum(b.fin, Seal, pipe + 51.f * axis, axis, 18, 3);
        } else if (rank == 2) {
            m.plate(b.fin, Iron, top + Vec3(-17, s * 34, 79), {88, 53, 30}, {-17, s * 18, 0}, .77f);
            m.plate(b.fin, Edge, top + Vec3(-16, s * 34, 102), {70, 44, 6});
            m.plate(b.fin, Enamel, top + Vec3(-8, s * 94, 23), {84, 27, 71}, {-14, -s * 32, 0});
            m.hinge(b.fin, top + Vec3(-7, s * 104, 16), s, 45, 22);
        }
    }
}

void arm(Machine& m, const Side& b, float rank) {
    const float s = b.sign;
    const Vec3 base = m.pivot(b.arm), elbow = m.pivot(b.elbow), wrist = m.pivot(b.hand);
    m.hinge(b.arm, base, s, 63, 65);
    m.plate(b.arm, Iron, (base + elbow) * .5f, {48, 47, 88}, {13, -9 * s, 0});
    m.plate(b.arm, Enamel, base + Vec3(9, s * 10, -99), {55, 55, 53}, {9, -6 * s, 0}, 1.12f);
    m.drum(b.arm, Edge, base + Vec3(-6, s * 15, -135), kZ, 56, 8);
    m.hose(Spine, Hose, {-33, s * 109, 728}, base + Vec3(-68, s * 51, 12), elbow + Vec3(-93, 47 * s, 61),
           elbow, 13, b.elbow);
    m.hinge(b.elbow, elbow, s, 45, 54);
    const auto shaft = unit(wrist - elbow, -kZ);
    m.drum(b.elbow, Iron, (wrist + elbow) * .5f, shaft, 42, 109);
    m.drum(b.elbow, Enamel, elbow + shaft * 115.f, shaft, 61 + rank * 4, 67, 10);
    m.drum(b.elbow, Edge, elbow + shaft * 65.f, shaft, 63 + rank * 4, 9, 10);
    m.drum(b.elbow, Alloy, wrist - shaft * 17.f, shaft, 48, 13);
    for (float y : {-1.f, 1.f}) {
        const Vec3 off(18, (58 + rank * 4) * y, 10);
        m.drum(b.elbow, Iron, elbow + off, kY, 15, 14 + rank * 3, 8);
        m.drum(b.elbow, Brass, wrist + off - kY * (y * 11), kY, 15, 21, 8);
        m.tube(b.elbow, Copper, {{elbow + off, 9}, {wrist + off, 9}});
        m.tube(b.elbow, Alloy, {{elbow + off, 11}, {glm::mix(elbow, wrist, .63f) + off, 11}});
    }
    if (s > 0) {
        m.plate(b.hand, Iron, wrist + Vec3(25, 0, -18), {57, 54, 37}, {-23, 0, 0});
        m.plate(b.hand, Enamel, wrist + Vec3(24, 45, -16), {59, 15, 36}, {-21, 0, 0});
        for (int i = 0; i < 3; ++i) {
            const Vec3 baseDigit = wrist + Vec3(48, i * 31 - 31, -40);
            m.drum(b.hand, Brass, baseDigit, kY, 19, 14, 10);
            m.plate(b.hand, Alloy, baseDigit + Vec3(21, 0, -21), {15, 15, 34}, {-17, 0, 0});
            m.plate(b.hand, Iron, baseDigit + Vec3(25, 0, -57), {15, 13, 23}, {12, 0, 0});
            m.plate(b.hand, Alloy, baseDigit + Vec3(8, 0, -76), {20, 11, 9}, {}, .52f);
        }
        m.plate(b.hand, Alloy, wrist + Vec3(0, -37, -67), {16, 17, 44}, {9, 0, 0});
        m.plate(b.hand, Iron, wrist + Vec3(4, -38, -103), {24, 16, 12}, {}, .68f);
    } else {
        const Vec3 barrel = wrist + Vec3(63, 0, -18);
        m.drum(b.hand, Iron, barrel, kX, 62, 84);
        m.drum(b.hand, Enamel, barrel - 21.f * kX, kX, 68, 53, 10);
        m.drum(b.hand, Stripe, barrel + 23.f * kX, kX, 69, 10);
        m.drum(b.hand, Alloy, barrel + 68.f * kX, kX, 61, 9);
        m.drum(b.hand, Seal, barrel + 82.f * kX, kX, 56, 5);
        const int count = 2 + int(rank);
        for (int i = 0; i < count; ++i) {
            const float a = turn * i / count;
            const Vec3 p = barrel + Vec3(107, 30 * std::sin(a), 30 * std::cos(a));
            m.drum(b.hand, Iron, p, kX, 21, 27, 10);
            m.drum(b.hand, Brass, p + 24.f * kX, kX, 22, 6, 10);
            m.drum(b.hand, Seal, p + 30.f * kX, kX, 17, 3, 10);
            m.drum(b.hand, Lens, p + 33.f * kX, kX, 11, 2, 10);
        }
    }
}

void heart(Machine& m) {
    m.pin(Pelvis, {0, 0, 0});
    m.pin(Spine, {0, 0, 401});
    m.pin(Neck, {0, 0, 669});
    m.pin(Head, {0, 0, 771});
    m.pin(Tail, {126, 0, 538});
    m.pin(Tip, {135, 0, 538});
    m.drum(Pelvis, Iron, {0, 0, 39}, kZ, 205, 39, 24);
    m.drum(Pelvis, Edge, {0, 0, 63}, kZ, 208, 10, 24);
    m.drum(Pelvis, Grille, {0, 0, 104}, kZ, 167, 36, 28);
    m.drum(Pelvis, Iron, {0, 0, 140}, kZ, 180, 18, 24);
    m.drum(Pelvis, Brass, {0, 0, 160}, kZ, 130, 13, 24);
    m.drum(Pelvis, Vent, {0, 0, 244}, kZ, 65, 85, 28);
    for (int i = 0; i < 8; ++i) {
        const float a = turn * i / 8;
        const Vec3 v = std::cos(a) * kX + std::sin(a) * kY;
        m.drum(Pelvis, Alloy, v * 180.f + kZ * 77.f, kZ, 11, 9, 6);
        m.tube(Pelvis, Iron,
               {{v * 115.f + kZ * 168.f, 16},
                {v * 96.f + kZ * 222.f, 14},
                {v * 85.f + kZ * 260.f, 13},
                {v * 70.f + kZ * 358.f, 11}},
               9, 1, Spine);
    }
    // The asymmetric pressure vessel sits in a yoke. Its jacket parts at the sternum.
    m.loft(Spine, Core,
           {{268, 11, 18, 9},
            {294, 49, 53, 21},
            {375, 92, 106, 25},
            {462, 129, 155, 12},
            {566, 141, 174, 0},
            {631, 134, 177, -12},
            {693, 106, 136, -23},
            {727, 43, 96, -50},
            {736, 3, 12, -53}},
           36);
    m.drum(Spine, Iron, {129, 0, 538}, kX, 123, 27, 32);
    m.ring(Spine, Edge, {154, 0, 538}, kY, kZ, 108, 13, 48);
    m.drum(Tail, Seal, {156, 0, 538}, kX, 94, 9, 32);
    m.ring(Tail, Core, {164, 0, 538}, kY, kZ, 78, 12, 40);
    m.ring(Tip, Lens, {177, 0, 538}, kY, kZ, 48, 8);
    m.oval(Tip, Light, {170, 0, 538}, {30, 36, 36}, 22);
    for (int i = 0; i < 12; ++i) {
        const float a = turn * i / 12;
        const Vec3 v = std::cos(a) * kY + std::sin(a) * kZ, t = glm::cross(kX, v);
        const Vec3 c(172, 0, 538);
        m.drum(Spine, Iron, c + 108.f * v - 7.f * kX, kX, 7, 4, 6);
        m.tube(Tail, i % 3 ? Brass : Alloy,
               {{c + 93.f * v, 7}, {c + 79.f * v + 11.f * t, 11}, {c + 64.f * v + 16.f * t, 7}}, 8);
        m.drum(Tip, Brass, c + 47.f * v + 7.f * kX, kX, 5, 7, 6);
    }
    for (const Side& b : kSides) {
        const float s = b.sign;
        m.pin(b.arm, {0, s * 153, 632});
        m.pin(b.elbow, {-9, s * 120, 706});
        m.pin(b.hip, {0, s * 146, 157});
        m.plate(b.hip, Enamel, {0, s * 174, 278}, {64, 30, 116}, {-9, s * 27, 0}, .68f);
        m.hinge(b.hip, {-9, s * 173, 334}, s, 36, 35);
        m.plate(b.arm, Enamel, {-25, s * 149, 569}, {102, 47, 130}, {-22, s * 6, 0}, .68f);
        m.hinge(b.arm, {-18, s * 181, 580}, s, 55, 23);
        m.hose(b.hip, Hose, {-9, s * 187, 322}, {-109, s * 246, 352}, {-102, s * 195, 534},
               {-15, s * 180, 582}, 18, b.arm);
        for (int i = 0; i < 4; ++i) {
            const float h = 402.f + 61 * i;
            m.hose(b.arm, i % 2 ? Copper : Brass, {-92, s * 113, h + 57}, {1, s * 240, h + 40},
                   {132, s * 153, h - 16}, {88, s * 66, h + 12}, 10, Spine);
        }
        const float rise = s * 27;
        m.hose(b.elbow, Copper, {-63, s * 68, 667}, {-112, s * 244, 793}, {94, s * 157, 924 + rise},
               {56, s * 49, 871 + rise}, 32, Head);
        m.hose(b.elbow, Iron, {-5, s * 104, 665}, {2, s * 224, 756}, {105, s * 152, 835 + rise},
               {77, s * 60, 802 + rise}, 19, Head);
        m.hose(b.elbow, Lens, {48, s * 96, 647}, {43, s * 160, 748}, {142, s * 124, 784 + rise},
               {69, s * 64, 782 + rise}, 8, Head);
        m.hinge(b.elbow, {-8, s * 130, 707}, s, 38, 26);
        m.drum(Head, Iron, {45, s * 51, 840 + rise}, kZ, 47, 98, 14);
        m.drum(Head, Copper, {45, s * 51, 762 + rise}, kZ, 49, 9, 14);
        m.drum(Head, Grille, {45, s * 51, 843 + rise}, kZ, 48, 27, 14);
        m.hose(Spine, Brass, {15, s * 96, 620}, {111, s * 115, 678}, {118, s * 53, 695},
               {63, s * 47, 768 + rise}, 14, Head);
        m.hose(Spine, Copper, {11, s * 23, 325}, {99, s * 36, 332}, {162, s * 23, 397}, {125, s * 30, 459},
               12);
        m.drum(Head, Brass, {45, s * 51, 921 + rise}, kZ, 51, 14, 14);
        m.drum(Head, Seal, {45, s * 51, 942 + rise}, kZ, 34, 7);
    }
    m.drum(Neck, Iron, {-67, 0, 768}, kZ, 86, 95, 24);
    m.drum(Neck, Vent, {-67, 0, 861}, kZ, 73, 66, 22);
    for (int i = 0; i < 3; ++i)
        m.drum(Neck, Brass, {-67, 0, 846 + i * 37}, kZ, 79, 8, 24);
    m.drum(Head, Iron, {-67, 0, 951}, kZ, 85, 34, 24);
    m.ring(Head, Edge, {-67, 0, 978}, kX, kY, 72, 10, 28);
}

struct Drive : Motion {
    using Motion::Motion;
    void step(const Side& b) {
        // Solve the two revolute joints in the sagittal plane. Keeping the
        // stance part linear cancels the actor's motion over the ground.
        const float t = std::fmod(progress + (b.sign > 0 ? .25f : .75f), 1.f);
        constexpr float stance = .56f;
        const float dx = rig.strideLength() * (stance * .5f - t + ease(stance, 1, t));
        const float lift = .064f * rig.height * sq(std::sin(pi * std::max(0.f, t - stance) / (1 - stance)));
        const auto& p = rig.pivots;
        const Vec3 a = p[b.knee] - p[b.hip], c = p[b.ankle] - p[b.knee];
        const Vec3 target = p[b.ankle] + Vec3(dx, 0, lift);
        const Vec3 d = target - Vec3(bones[Pelvis] * Vec4(p[b.hip], 1));
        const float upper = glm::length(a), lower = glm::length(c), reach = glm::length(d);
        const auto angle = [](Vec3 v) { return std::atan2(-v.x, -v.z); };
        const auto bend = [&](float l, float r) {
            return std::acos(std::clamp((l * l + reach * reach - r * r) / (2 * l * reach), -1.f, 1.f));
        };
        const float thigh = angle(d) - bend(upper, lower) - angle(a);
        const float shin = angle(d) + bend(lower, upper) - angle(c);
        move(b.hip, Pelvis, {0, thigh, 0});
        move(b.knee, b.hip, {0, shin - thigh, 0});
        bones[b.ankle] = glm::translate(glm::mat4(1), target - p[b.ankle]);
    }

    void march() {
        if (walking)
            move(Pelvis, Pelvis, {}, {0, 0, -12 - 14 * sq(swing)});
        move(Spine, Pelvis,
             {.027f * swing, .012f * wave - .2f * hit + .22f * lunge - .14f * prepare - .075f * cast,
              .105f * swing - .26f * lunge + .23f * prepare + .16f * cast});
        move(Neck, Spine, {0, .1f * hit - .14f * lunge, -.32f * inspect});
        move(Head, Neck,
             {.09f * inspect, .022f * wave + .08f * cast + .21f * fall,
              .073f * wave + .92f * inspect + .26f * lunge});
        move(Tail, Spine, {.89f * time * life + 1.1f * cast, 0, 0});
        move(Tip, Spine, {-1.7f * time * life, 0, 0});
        for (const auto& b : kSides) {
            if (walking)
                step(b);
            const float s = b.sign;
            const bool claw = s > 0;
            const float forward = claw ? lunge : cast;
            const float cock = claw ? prepare : .26f * lunge;
            move(b.arm, Spine,
                 {s * (.09f * hit + .39f * fall + .14f * forward + .08f * life),
                  s * .32f * swing + .56f * cock - 1.17f * forward - .06f * wave + .26f * fall,
                  -.13f * s * forward});
            move(b.elbow, b.arm,
                 {0,
                  -.68f * cock - .40f * forward - .39f * inspect * float(claw) + .32f * hit + .26f * fall -
                      (claw ? .12f : .24f) * life * (1 - forward),
                  0});
            const float kick = cast * ease(.47f, .52f, phase) * ease(.68f, .52f, phase);
            move(b.hand, b.elbow,
                 {claw ? -.48f * lunge : .65f * cast,
                  claw ? .78f * forward - .3f * prepare
                       : 1.59f * cast + .11f - .21f * kick + .33f * life * (1 - cast),
                  0},
                 {claw ? 0.f : -24.f * kick, 0, 0});
            move(b.fin, Spine,
                 {s * (.04f * wave + .18f * hit + .24f * forward + .24f * fall), -.22f * forward, 0});
        }
        if (fall > 0) {
            // Roll the assembly onto the exhaust housing without scaling steel.
            const float angle = .5f * pi * fall;
            const float lift = rig.lyingHeight * std::sin(angle);
            auto drop = glm::translate(glm::mat4(1), {.23f * rig.height * fall, 0, lift});
            drop = glm::rotate(drop, -angle, kY);
            for (auto& m : bones)
                m = drop * m;
        }
    }

    void beat() {
        const float pulse = life * (std::sin(5 * time) + .46f * std::sin(10 * time - .8f));
        move(Spine, Pelvis, {.032f * wave, .032f * pulse + .18f * lunge - .19f * hit, 0},
             {53 * lunge - 18 * prepare, 0, 13 * pulse + 27 * cast});
        move(Neck, Spine, {0, -.091f * wave + .13f * cast, .14f * inspect}, {0, 0, 14 * swing});
        move(Head, Neck, {.07f * wave, .11f * hit, .17f * wave + .35f * inspect}, {0, 0, 8 * pulse});
        move(Tail, Spine, {3.8f * time * life + 1.65f * cast, 0, 0});
        move(Tip, Spine, {-2.4f * time * life - 2.5f * cast, 0, 0}, {10 * pulse + 38 * cast, 0, 0});
        for (const auto& b : kSides) {
            const float s = b.sign;
            move(b.hip, Pelvis, {-s * (.09f * wave + .12f * inspect + .82f * fall), 0, 0});
            move(b.arm, Spine, {s * (.12f * pulse + .38f * cast + .15f * lunge), -.07f * wave, 0});
            move(b.elbow, Spine, {-s * .1f * wave, 0, s * .15f * inspect}, {0, 0, 18 * pulse});
        }
        if (fall > 0) {
            const float a = pi * .5f * fall;
            const auto drop = glm::rotate(
                glm::translate(glm::mat4(1), {.17f * rig.height * fall, 0, rig.lyingHeight * std::sin(a)}),
                -a, kY);
            for (auto j : {Spine, Neck, Head, Tail, Tip, LeftArm, RightArm, LeftElbow, RightElbow})
                bones[j] = drop * bones[j];
        }
    }
};
} // namespace

BonePalette animateConstruct(const Rig& rig, data::MonsterPose pose, double seconds, float duration) {
    Drive drive(rig, pose, seconds, duration);
    if (rig.variant == 3)
        drive.beat();
    else
        drive.march();
    return drive.bones;
}

void buildConstruct(Actor& actor, const core::Image&, u32 variant) {
    auto& rig = actor.rig;
    rig.variant = variant % 4;
    actor.surface.picture = foundry(rig.variant);
    Machine m(actor);
    if (rig.variant == 3)
        heart(m);
    else {
        const float rank = static_cast<float>(rig.variant);
        chassis(m, rank);
        for (const auto& b : kSides) {
            leg(m, b, rank);
            arm(m, b, rank);
        }
        breastplate(m, rank);
        mask(m, rank);
    }
    rig.lyingHeight = clearance(actor, animateConstruct(rig, Pose::Dead, 0, 0));
}
} // namespace mm6r::assets
