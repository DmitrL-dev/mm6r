// In a court the origin is the mouth of the recess, facing the entrance.
// The shell owns the floor, the 384 by 384 opening and its solid pick plane.
// The posts at the threshold mark the front of the service face.

// The native court seeds share their low three bits. Fold in the high
// twelve before choosing the dye, the number of rays and the trim.
u32 courtMark() const {
    return room.seed + (room.seed >> 20);
}

void courtStar(Vec3 o, float radius) {
    const int points = 4 + 2 * static_cast<int>((courtMark() >> 1) % 3);
    for (int j = 0; j < points; ++j) {
        const float angle = kTurn * j / points;
        const Vec3 ray(std::sin(angle), 0, std::cos(angle)), side(ray.z, 0, -ray.x);
        const auto p = o + ray * (.32f * radius), d = side * (.125f * radius);
        const auto tip = o + ray * (radius * (j % 2 && points == 8 ? .68f : 1.f));
        sliver(Brass, o, p - d, tip);
        sliver(Label, o, p + d, tip);
    }
}

void courtGate(Finish cloth) {
    // Two circular arcs. A centre 7/18 of a span beyond the midline and
    // radius 25/18 give a vertical tangent at the spring and a 4:3 rise.
    constexpr int stones = 12;
    const float angle = std::atan2(24.f, 7.f) / stones;
    const auto arch = [&](int i, float span, float y) {
        const float t = angle * (stones - std::abs(i));
        const float x = i == 0 ? 0 : (25 * std::cos(t) - 7) * span / 18;
        return Vec3(i < 0 ? -x : x, y, 164 + 25 * std::sin(t) * span / 18);
    };
    for (int i = -stones; i < stones; ++i) {
        // Sweep the soffit and the two orders across the opening. The
        // stepped profile continues into the shafts at either spring.
        auto a = arch(i, 128, 38), b = arch(i + 1, 128, 38);
        const auto band = [&](Finish m, float span, float y) {
            const auto c = arch(i + 1, span, y), d = arch(i, span, y);
            quad(m, a, b, c, d);
            a = d;
            b = c;
        };
        band(Slate, 128, 17);
        band(Stone, 133, 11);
        band(Stone, 138, 11);
        band(Slate, 138, 6);
        band(Stone, 142, 1);
        band(Slate, 146, 1);
        band(Stone, 149, -5);
        // Raised voussoirs with bevels on both ends, over a recessed joint.
        const auto c = arch(i + 1, 161, -5), d = arch(i, 161, -5);
        const auto p = glm::mix(a, b, .055f) + front * 1.8f, q = glm::mix(a, b, .945f) + front * 1.8f;
        const auto r = glm::mix(d, c, .945f) + front * 1.8f, t = glm::mix(d, c, .055f) + front * 1.8f;
        quad(Slate, a, p, t, d);
        quad(Stone, p, q, r, t);
        quad(Stone, q, b, c, r);
        quad(Stone, a, b, q, p);
        quad(Stone, t, r, c, d);
        a = d;
        b = c;
        band(Slate, 163, -4);
        band(Stone, 166, -11);
        band((courtMark() & 4) ? Slate : Stone, 170, -11);
        band(Stone, 174, -1);
        // Close the spandrels just in front of the wall. Start under the
        // projecting hood so the uppermost ribs can rise above the opening.
        a = arch(i, 161, -1);
        b = arch(i + 1, 161, -1);
        quad(Stone, a, b, {b.x, -1, 385}, {a.x, -1, 385});
    }
    for (float s : {-1.f, 1.f}) {
        block(Stone, {s * 176.5f, 16, 192}, {31, 34, 384});
        block(Slate, {s * 144.5f, 25, 82}, {33, 26, 164});
        block(Stone, {s * 153, 8, 13}, {60, 44, 26});
        block(Slate, {s * 153, 8, 27}, {56, 40, 6});
        for (int j = 0; j < 2; ++j) {
            const Vec3 p(s * (136 + j * 20), 16 - j * 13, 0);
            turned(Stone, p, {{30, 13}, {36, 13}, {43, 8}, {132, 8}, {138, 10}, {142, 10}, {154, 14}}, 8);
            turned((courtMark() & 4) ? Copper : Brass, p, {{39, 10}, {41, 11}, {44, 11}, {45, 8}}, 8);
        }
        block(Slate, {s * 151, 10, 155}, {48, 44, 5});
        block(Stone, {s * 151, 10, 161}, {52, 50, 6});
        // A narrow pier with a finial and a recessed boss in the spandrel.
        const Vec3 edge(s * 181, -6, 0);
        turned(Slate, edge, {{0, 10}, {35, 10}, {44, 7}, {353, 7}, {365, 10}, {372, 10}, {402, 0}}, 6);
        const Vec3 o(s * 134, -1, 347);
        turned(Slate, o, {{0, 25}, {4, 23}, {4, 0}}, 16, front);
        turned(Stone, o, {{4, 22}, {8, 20}, {8, 18}, {4, 17}}, 16, front);
        courtStar(o + front * 4.6f, 15);
    }
    // A shield set across the crown, away from the keeper's marker.
    const Vec3 o(0, -13, 393);
    const std::array<Vec3, 5> border = {Vec3(-31, 0, 26), Vec3(-27, 0, -9), Vec3(0, 0, -36), Vec3(27, 0, -9),
                                        Vec3(31, 0, 26)};
    for (u32 i = 0; i < border.size(); ++i) {
        const auto a = border[i], b = border[(i + 1) % border.size()];
        quad(Slate, o + a - front * 13.f, o + b - front * 13.f, o + b, o + a);
        quad(Brass, o + a, o + b, o + b * .84f, o + a * .84f);
        sliver(cloth, o, o + a * .84f, o + b * .84f);
    }
    courtStar(o + front * .8f, 19);
}

// The two steps start 60 units behind the keeper. Leave the floor and
// the space between the two sconces clear for the entire standing pose.
void courtSeat(Finish cloth) {
    block(Slate, {0, 184, 6}, {260, 124, 12});
    block(Stone, {0, 195, 18}, {218, 102, 12});
    beam(Stone, {-131, 124, 10}, {131, 124, 10}, 4, 5);
    beam(Slate, {-110, 146, 22}, {110, 146, 22}, 4, 5);
    block(Walnut, {0, 205, 44}, {89, 57, 40});
    beam(Chestnut, {-50, 204, 68}, {50, 204, 68}, 64, 11);
    beam(cloth, {-39, 201, 77}, {39, 201, 77}, 53, 11);
    block(Walnut, {0, 228, 152}, {102, 10, 159});
    block(cloth, {0, 221, 157}, {72, 6, 150});
    // The projecting gable has its own soffit over the carved chair.
    for (float s : {-1.f, 1.f}) {
        const float x = s * 44;
        beam(Chestnut, {x, 217, 24}, {x, 217, 233}, 14, 13);
        turned(Chestnut, {x, 181, 0}, {{24, 8}, {39, 8}, {48, 5}, {93, 5}, {100, 8}}, 8);
        beam(Oak, {x, 169, 105}, {x, 226, 105}, 16, 11);
        turned(Brass, {x, 181, 110}, {{0, 6}, {6, 7}, {14, 0}}, 8);
        beam(Brass, {x * .83f, 217, 110}, {x * .83f, 217, 228}, 3, 3);
        beam(Walnut, {s * 56, 217, 166}, {s * 56, 172, 227}, 9, 11);
        beam(Chestnut, {s * 63, 202, 230}, {0, 202, 281}, 69, 11);
        beam(Brass, {s * 63, 166, 230}, {0, 166, 281}, 4, 5);
        turned(Oak, {s * 58, 170, 229}, {{0, 6}, {11, 6}, {15, 4}, {40, 0}}, 6);
    }
    beam(Oak, {-66, 201, 229}, {66, 201, 229}, 70, 10);
    sliver(Walnut, {-60, 173, 233}, {60, 173, 233}, {0, 173, 281});
    courtStar({0, 172, 250}, 14);

    // Sweep the inner hems back towards the tiebacks. The edging follows
    // the actual folds, with its own narrow strip of the fabric.
    beam(Walnut, {-186, 240, 315}, {186, 240, 315}, 11, 9);
    for (float s : {-1.f, 1.f}) {
        const auto curtain = [&](float u, float v) {
            const float w = s < 0 ? 1 - u : u;
            const float pleat = std::sin(kTurn * (w * 4 + .18f * v));
            const float waist = std::abs(v - .375f);
            const float inner = 113 - (v > .375f ? 83 : 44) * waist;
            return Vec3(s * (inner + (181 - inner) * w), 239 + (4 + 6 * waist) * pleat,
                        28 + 284 * v + 3 * (1 - v) * pleat);
        };
        sheet(cloth, 20, 8, curtain);
        sheet(Label, 1, 8,
              [&](float u, float v) { return curtain((s < 0 ? .95f : 0) + u * .05f, v) + front * .65f; });
        sheet(Brass, 20, 1, [&](float u, float v) { return curtain(u, .36f + v * .03f) + front * 1.2f; });
    }
}

void courtBanner(float x, Finish cloth) {
    beam(Walnut, {x - 47, -7, 360}, {x + 47, -7, 360}, 7, 7);
    const auto clothAt = [&](float u, float v) {
        const float hem = (courtMark() & 8) ? 29 * (1 - std::abs(2 * u - 1)) : 36 * std::abs(2 * u - 1);
        const float fall = 3 * std::sin(kTurn * (u * 3 + .08f * v));
        return Vec3(x + 80 * u - 40, -7 + fall, 155 + hem + (203 - hem) * v);
    };
    sheet(cloth, 16, 4, clothAt);
    for (float edge : {.0625f, .875f})
        sheet(Label, 1, 4, [&](float u, float v) { return clothAt(edge + .0625f * u, v) + front * .6f; });
    sheet(Brass, 16, 1, [&](float u, float v) { return clothAt(u, .04f + v * .02f) + front * .7f; });
    for (float height : {.56f, .68f})
        sheet(height < .6f ? Brass : Linen, 12, 1, [&](float u, float v) {
            return clothAt(.125f + .75f * u, height - .24f * std::abs(u - .5f) + .06f * v) + front * 1.2f;
        });
}

void courtLight(Vec3 wick) {
    const bool lit = !cold() && room.state != "dark";
    if (fires && lit)
        fires->push_back({point(wick), 18});
    if (!mesh)
        return;
    turned(Brass, wick, {{-24, 5}, {-20, 11}, {-18, 11}, {-18, 0}}, 8);
    turned(Linen, wick, {{-18, 5}, {-3, 5}, {-1, 4}, {-1, 0}}, 8);
    rod(Coal, wick - up * 1.5f, wick + up * .75f, .6f, 5);
}

// The solid service face is at y = -17. The brasswork projects at most
// five units beyond it. Collision still belongs entirely to the shell.
void courtRope(Finish cloth) {
    for (float s : {-1.f, 1.f})
        turned(Brass, {s * 102, -15, 0},
               {{0, 7},
                {3, 7},
                {7, 3},
                {55, 2},
                {57, 3.6f},
                {63, 3.6f},
                {65, 2.7f},
                {69, 5},
                {73, 3.1f},
                {74, 0}},
               8);
    // Seat both ends inside the collars. A continuous tube shares its
    // normals between spans and leaves the keeper's hands in full view.
    sheet(cloth, 6, 10, [](float u, float v) {
        const float a = kTurn * u, t = 2 * v - 1;
        return Vec3(100 * t, -15 + 2 * std::cos(a), 48 + 14 * t * t + 2 * std::sin(a));
    });
}

void court() {
    locate(0, room.size.y);
    const auto cloth = (courtMark() & 1) ? Teal : Wine;
    if (room.host && mesh) {
        courtGate(cloth);
        courtSeat(cloth);
        courtRope(cloth);
    }
    for (float s : {-1.f, 1.f}) {
        if (room.host) {
            if (mesh) {
                beam(Iron, {s * 133, 24, 91}, {s * 114, 24, 136}, 6, 6);
                beam(Brass, {s * 134, 24, 132}, {s * 114, 24, 132}, 8, 6);
            }
            courtLight({s * 114, 24, 158});
        }
        const float x = s * (room.size.x * .5f - 72);
        footprint(50, 50, 179, {x, -112});
        if (mesh) {
            courtBanner(x, cloth);
            const Vec3 base(x, -112, 0);
            turned(Slate, base, {{0, 25}, {10, 25}, {16, 21}, {20, 21}, {34, 11}, {38, 11}, {38, 0}}, 8);
            turned(Iron, base, {{38, 9}, {46, 9}, {55, 5}, {125, 5}, {133, 9}, {141, 9}}, 8);
            turned(Brass, base, {{139, 10}, {150, 19}, {155, 19}, {155, 5}}, 10);
        }
        courtLight({x, -112, 179});
    }
}
