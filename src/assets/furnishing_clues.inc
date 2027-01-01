// Evidence is part of the furniture batch. Its atlas already leaves the
// texture range open (uMin > uMax). Store a local response in that space
// for common/clue.sh, leaving the sector, darkness and material UVs alone.
enum class Response { Damp = 1, Frosted, Suspended, Water, Lens, Signal, SilverCoin, LeadCoin, JarLid };

std::size_t cursor() const {
    return mesh->vertices.size();
}

void finish(std::size_t first, Response response, float amount = 1, Vec3 centre = {}) {
    for (auto i = first; i < cursor(); ++i) {
        auto& p = mesh->vertices[i];
        p.vMin = -static_cast<float>(response);
        p.vMax = amount;
        if (response == Response::Suspended) {
            p.vMax = std::clamp((centre.z - p.z) / 45.f, 0.f, 1.f);
        } else if (response == Response::Water) {
            p.uMin = 2 + (p.x - centre.x) / 18.f;
            p.uMax = -2 + (p.y - centre.y) / 18.f;
        } else if (response == Response::JarLid) {
            // A rigid hinge on the far lip, in the YZ plane.
            p.uMin = 2 + (p.y - centre.y) / 32.f;
            p.uMax = -2 + (p.z - centre.z) / 32.f;
        }
    }
}

void letter(Vec3 p, Vec2 size) {
    const float x = size.x * .5f, h = size.y * .5f;
    const auto first = cursor();
    block(Linen, p, {size.x, 1.2f, size.y});
    for (float s : {-1.f, 1.f})
        rod(Label, p + Vec3(s * x, -.67f, h), p + Vec3(0, -.67f, -.17f * h), .42f, 6);
    finish(first, Response::Damp, .65f);
    turned(Wine, p + Vec3(0, -.71f, -.14f * h), {{0, 3.2f}, {.7f, 3.3f}, {1.1f, 2.4f}, {1.1f, 0}}, 14,
           {0, -1, 0});
    rod(Brass, p + Vec3(-1, -1.95f, -.14f * h), p + Vec3(1, -1.95f, -.14f * h), .3f, 6);
}

void workSchedule() {
    // Tuck the lower edge inside the flap. The page leans over the strap,
    // so the grid stays in front of it from either side of the wagon.
    const auto page = [](float x, float y, float depth = 0) {
        // Clip both faces at the centre of the leather rim (z = 113).
        y = std::max(y, 1.35f + .1f * x);
        return Vec3(6 + x + .1f * y, -21.9f + .025f * y - depth, 111.65f + y - .1f * x);
    };
    const auto first = cursor();
    quad(Linen, page(0, 0), page(23, 0), page(23, 33), page(0, 33));
    quad(Label, page(23, 0), page(0, 0), page(0, 0, -.2f), page(23, 0, -.2f));
    quad(Label, page(0, 33), page(23, 33), page(23, 33, -.2f), page(0, 33, -.2f));
    for (float x : {0.f, 23.f}) {
        const float a = x == 0 ? 0.f : 33.f;
        quad(Label, page(x, a), page(x, 33 - a), page(x, 33 - a, -.2f), page(x, a, -.2f));
    }
    quad(Linen, page(0, 33, -.2f), page(23, 33, -.2f), page(23, 0, -.2f), page(0, 0, -.2f));
    finish(first, Response::Damp, .65f);

    const auto stroke = [&](Finish ink, Vec2 a, Vec2 b, float width, float depth) {
        const auto edge = glm::normalize(Vec2(a.y - b.y, b.x - a.x)) * (.5f * width);
        const auto at = [&](Vec2 p) { return page(p.x, p.y, depth); };
        quad(ink, at(a - edge), at(b - edge), at(b + edge), at(a + edge));
    };
    // The red rule sets apart the seventh, work-free column.
    stroke(Wine, {1, 30.6f}, {22, 30.6f}, 1.5f, .055f);
    for (int i = 0; i <= 7; ++i) {
        const float x = 1 + 3.f * i;
        stroke(i == 6 ? Wine : Walnut, {x, 10}, {x, 28}, i == 6 ? .39f : .24f, .055f);
    }
    for (float y : {10.f, 16.f, 22.f, 28.f})
        stroke(Walnut, {1, y}, {22, y}, .22f, .08f);

    // Heights of the pen strokes, with a different flourish for each hand.
    constexpr std::array<Vec4, 15> marks{{
        {-1, 1.8f, -.7f, .4f},
        {1.4f, -1.2f, .8f, -.4f},
        {-.3f, -.8f, 1.7f, -.9f},
        {.6f, -1.6f, -.2f, 1},
        {-.6f, 1.2f, -1.3f, .9f},
        {1.6f, -.5f, .3f, .8f},
        {-1.4f, .8f, .2f, 1.4f},
        {.8f, -.2f, -1.2f, .5f},
        {-.6f, 1.7f, .2f, -.5f},
        {.5f, -.6f, 1.5f, -.8f},
        {1.2f, -.5f, -1.4f, .2f},
        {-.3f, 1.6f, -.3f, -.9f},
        {.2f, -1.1f, 1.5f, .3f},
        {-1.2f, .5f, -.3f, 1.1f},
        {1.7f, -1.1f, .4f, -.5f},
    }};
    for (int i = 0; i < 15; ++i) {
        const int row = i / 5, slot = i % 5;
        const int day = slot + (slot >= 2 * row);
        const Vec2 centre(2.5f + day * 3, 25.f - row * 6);
        const auto& h = marks[i];
        const auto ink = i % 3 == 0 ? Teal : Coal;
        const Vec2 a(-1, h.x), b(-.37f, h.y), c(.26f, h.z), d(1, h.w);
        stroke(ink, centre + a, centre + b, .32f, .06f);
        stroke(ink, centre + b, centre + c, .27f, .08f);
        stroke(ink, centre + c, centre + d, .22f, .10f);
        if (i % 3 == 0)
            stroke(ink, centre + d, centre + Vec2(-.65f, h.w - .55f), .18f, .12f);
        else if (i % 3 == 1)
            stroke(ink, centre + Vec2(-.85f, -.35f), centre + Vec2(.8f, .34f), .18f, .12f);
    }
}

void wardKey(Vec3 p, Vec3 normal) {
    const auto stem = p + Vec3(-10, 0, 0);
    turned(Iron, stem, {{0, 4}, {0, 6.6f}, {1, 7}, {2.3f, 6}, {2.6f, 4.6f}, {2.6f, 4}, {0, 4}}, 18, normal);
    turned(Brass, stem + normal * 2.5f, {{0, 5.4f}, {.5f, 5.4f}, {.5f, 4.8f}, {0, 4.8f}}, 16, normal);
    const auto shaft = p + normal * .9f;
    rod(Iron, shaft - Vec3(5, 0, 0), shaft + Vec3(16, 0, 0), 1.7f, 12);
    for (float x : {-2.f, 1.f, 8.f})
        rod(Brass, shaft + Vec3(x, 0, 0), shaft + Vec3(x + 1, 0, 0), 2.2f, 12);
    for (float x : {11.f, 15.f}) {
        const Vec3 tooth = shaft + Vec3(x, 0, 0);
        rod(Iron, tooth, tooth + glm::cross(Vec3(1, 0, 0), normal) * (x > 13 ? 7.f : 4.f), 1.7f, 8);
    }
}

// The same singed edge and loose fibres survive when Meret cuts off the sleeve.
// Sink the outer lip into the curved wool and recess the dark centre behind it.
void scorchedCuff(Vec3 at) {
    turned(Coal, at, {{-2, 3.8f}, {.3f, 3.5f}, {.8f, 2.85f}, {.32f, 2.25f}, {.3f, 0}}, 11, {0, -1, 0});
    for (int j = 0; j < 8; ++j) {
        const float a = kTurn * j / 8;
        const Vec3 p = at + Vec3(3 * std::cos(a), -.62f, 3 * std::sin(a));
        rod(Label, p, p + Vec3(noise(j, 7), 0, -1.8f - .7f * noise(j, 4)), .18f, 5);
    }
}

void vacantHanger() {
    if (room.phase == "end_quiet") {
        beam(Oak, {-27, -3, 126}, {27, -3, 126}, 30, 4);
        for (float x : {-20.f, 20.f})
            rod(Walnut, {x, 29, 123}, {x, -9, 123}, 2.5f);
        const auto first = cursor();
        deposit(Glaze, {1, -3, 128.2f}, 26, 10, 18);
        for (int i = 0; i < 5; ++i)
            deposit(Glaze, {18.f + i, -6 + 17 * noise(16, i), 128.3f}, 2, 1, i);
        finish(first, Response::Damp);
        wardKey({0, -3, 129}, up);
        return;
    }
    // One scorched sleeve remains on the hanger beside the filed letter.
    rod(Leather, {0, -2, 175}, {0, -5, 155}, .75f);
    letter({0, -6, 142}, {30, 29});
    const auto first = cursor();
    const Vec3 cuff(-26, -1, 104);
    turned(Wool, cuff, {{0, 6}, {12, 7}, {20, 6.5f}, {45, 8}, {58, 9}, {60, 7.4f}}, 16);
    turned(Leather, cuff, {{0, 6.2f}, {7, 7}, {8, 6.8f}}, 16);
    finish(first, Response::Damp);
    scorchedCuff(cuff + Vec3(0, -6.7f, 18));
}

void coat() {
    // The peg is behind the back lining. A wire hook suspends the
    // yoke above the open collar, leaving the centre seam clear.
    beam(Walnut, {-46, 31, 5}, {46, 31, 5}, 17, 10);
    for (float s : {-1.f, 1.f})
        beam(Walnut, {s * 39, -26, 4}, {s * 39, 39, 4}, 13, 8);
    turned(Oak, {0, 31, 8}, {{0, 7}, {8, 6}, {12, 4}, {172, 4}, {182, 5}, {186, 4}, {188, 0}});
    beam(Walnut, {0, 31, 186}, {0, -7, 186}, 7, 6);
    rod(Brass, {0, -4, 170}, {0, -4, 190}, 1.2f, 12);
    for (float side : {-1.f, 1.f}) {
        beam(Chestnut, {0, -3, 176}, {side * 28, 1, 163}, 5, 4);
        rod(Brass, {side * 28, 1, 163}, {0, 1, 160}, 1);
    }
    if (room.phase == "end_open" || room.phase == "end_quiet") {
        vacantHanger();
        return;
    }
    const auto shell = [](float u, float v) {
        const float gap = .027f + .17f * std::pow(1 - v, 3.f) + .37f * std::pow(v, 8.f);
        const float a = gap + (kTurn - 2 * gap) * u;
        const float x = std::sin(a), y = -std::cos(a);
        const float width = 26 + 6 * std::cos(4.85f * v) + 5 * v;
        const float fold = (2.05f - 1.2f * v) * std::sin(10 * a + 1.68f * v) + .8f * std::cos(4 * a) +
                           .55f * std::sin(28 * v + 5 * a);
        return Vec3((width + fold) * x, (13 + fold) * y + 1.7f * std::sin(5 * v),
                    53 + 121 * v - (9 * x * x + 6 * std::max(0.f, -y)) * std::pow(v, 6.f) +
                        1.7f * std::sin(5 * a) * (1 - v));
    };
    // Turning the cuffs shows the lining. Only pulling the threads draws
    // up a sleeve and releases the moisture in the hem and left shoulder.
    const bool turnedBack = room.phase == "turned_cuffs";
    const bool wet = room.phase.empty() || turnedBack;
    const auto fabric = [&](std::size_t first, float amount, bool sleeve = false) {
        finish(first, Response::Damp, amount);
        if (!wet)
            return;
        for (auto i = first; i < cursor(); ++i) {
            auto& p = mesh->vertices[i];
            const float x = glm::dot(Vec3(p.x, p.y, p.z) - origin, along);
            const float edge = sleeve ? .64f * (1 - glm::smoothstep(94.f, 108.f, p.z))
                                      : .52f * (1 - glm::smoothstep(58.f, 84.f, p.z));
            const float shoulder = .69f * glm::smoothstep(145.f, 161.f, p.z) * glm::smoothstep(6.f, 22.f, -x);
            // Damp reserves mark.z for a local minimum. Other cloth leaves it at zero.
            p.uMax = std::max(edge, shoulder);
        }
    };
    const auto coatStart = cursor();
    sheet(Wool, 56, 32, shell);
    fabric(coatStart, .57f);
    sheet(Teal, 40, 16, [&](float u, float v) { return shell(1 - u, v) * Vec3(.98f, .96f, 1); });
    sheet(Leather, 56, 2,
          [&](float u, float v) { return shell(u, .54f + .04f * v) * Vec3(1.025f, 1.04f, 1); });
    const auto hem = cursor();
    sheet(Leather, 56, 2, [&](float u, float v) { return shell(u, .035f * v) * Vec3(1.018f, 1.03f, 1); });
    if (wet)
        fabric(hem, .57f);
    for (float side : {-1.f, 1.f}) {
        const auto facing = [&](float u, float v) {
            const auto edge = side > 0 ? .019f * u : 1 - .019f * (1 - u);
            return shell(edge, v) + Vec3(0, -.65f, 0);
        };
        const auto seam = cursor();
        sheet(Leather, 3, 26, facing);
        fabric(seam, 1);
        const bool folded = side < 0 && (room.phase == "coat" || room.phase == "end_bond");
        const float bottom = folded ? 114.f : turnedBack ? 98.f : 87.f;
        const auto sleeve = [&](float u, float v) {
            const auto a = kTurn * u;
            const float r = 6.7f + 2.6f * v + 1.35f * std::sin(6 * v) + .64f * std::sin(31 * v + 2 * a);
            return Vec3(side * (34 - 9 * v + 3 * std::sin(3.2f * v)) + r * std::sin(a),
                        -4 + 5 * v - r * std::cos(a),
                        bottom + (166 - bottom) * v - 3 * std::sin(a) * side * v * v * v);
        };
        const auto cloth = cursor();
        sheet(Wool, 22, 23, sleeve);
        if (folded) {
            for (int i = 0; i < 4; ++i) {
                const auto fold = [&](float u, float v) {
                    const float a = u * kTurn;
                    const auto p = sleeve(u, .09f + .083f * (i + v));
                    const float lip = 1.1f + .68f * std::sin(.5f * kTurn * v);
                    return p + Vec3(lip * std::sin(a), -lip * std::cos(a), 0);
                };
                sheet(i == 3 ? Teal : Wool, 24, 4, fold);
                if (i == 1)
                    scorchedCuff(fold(0, .5f));
            }
        }
        fabric(cloth, .8f, true);
        const auto band = [&](float u, float v, float lift) {
            const auto p = sleeve(u, (turnedBack ? .2f : .105f) * v);
            const float thickness = turnedBack ? 1.6f + .45f * std::sin(.5f * kTurn * v) : .6f;
            return p + (thickness + lift) * Vec3(std::sin(kTurn * u), -std::cos(kTurn * u), 0);
        };
        const auto cuff = cursor();
        sheet(turnedBack ? Teal : Leather, 22, turnedBack ? 6 : 3,
              [&](float u, float v) { return band(u, v, 0); });
        if (turnedBack) {
            // The rolled lip curves back into the wool at the top of the lining.
            sheet(Leather, 22, 4, [&](float u, float v) {
                const float lip = std::sin(.5f * kTurn * v);
                return band(u, .85f + .24f * lip, .1f + .68f * lip - 1.95f * v * v * v);
            });
        }
        if (wet)
            fabric(cuff, .8f, true);
        // Three bound slits in each row. The second row is inside the fold.
        for (int row = 0; row < (turnedBack ? 2 : 1); ++row) {
            const float v = turnedBack ? .28f + .37f * row : .5f;
            for (float u : {-.084f, 0.f, .084f}) {
                rod(Linen, band(u - .028f, v, .12f), band(u + .028f, v, .12f), .79f, 6);
                rod(Coal, band(u - .021f, v, .74f), band(u + .021f, v, .74f), .43f, 6);
            }
        }
        if (turnedBack && side < 0) {
            // One loose thread leaves the upper row and runs into the stiff shoulder.
            const auto first = cursor();
            auto last = band(0, .65f, 1);
            for (int j = 1; j <= 15; ++j) {
                const float t = j / 15.f;
                const float u = .034f * std::sin(1.5f * kTurn * t) + .025f * t;
                const auto p = sleeve(u, .13f + .81f * t) - Vec3(0, 3.1f - 2.85f * t, 0);
                rod(Ember, last, p, .42f, 6);
                last = p;
            }
            // Only the scarlet end of this swatch, without its yellow gradient.
            for (auto i = first; i < cursor(); ++i)
                mesh->vertices[i].v = uv(Ember, 0, .025f).y;
        }
        sheet(Teal, 22, 4, [&](float u, float v) {
            const float a = side > 0 ? .34f * u : 1 - .34f * (1 - u);
            const auto p = shell(a, 1);
            const auto q = Vec3(12.f * std::sin(kTurn * a), -5 * std::cos(kTurn * a), 178);
            return glm::mix(p, q, v) + Vec3(0, 0, 1.5f * std::sin(v * kTurn * .5f));
        });
        sheet(Teal, 8, 7, [&](float u, float v) {
            const auto t = side > 0 ? u : 1 - u;
            return Vec3(side * (3 + 7 * t + 5 * v), -17 + 4 * v + 3 * t, 145 + 24 * v + 7 * t - 5 * t * v);
        });
    }
    for (int j = 0; j < 5; ++j) {
        const auto p = shell(.026f, .49f + .082f * j);
        rod(Brass, p, p + Vec3(0, -2.3f, 0), 1.55f, 12);
    }
    for (float y : {-1.f, 1.f}) {
        rod(Wine, {9, -16, 151}, {11 + y * 2, -16, 135}, .74f);
        rod(Copper, {11 + y * 2, -16, 135}, {11 + y * 2, -16, 132}, .95f);
    }
    for (int j = 0; j < 14; ++j) {
        const auto p = shell(.99f, .17f + .052f * j) + Vec3(0, -1.1f, 0);
        rod(Label, p, p + Vec3(0, 0, 2.55f), .28f, 5);
    }
    sheet(Leather, 4, 20, [](float u, float v) {
        return Vec3(16 + u * 5 - 42 * v, -20.5f + 12 * std::pow(v, 6.f), 111 + 54 * v + 3 * u);
    });
    const auto bag = [](float u, float v) {
        const auto a = u * kTurn;
        const float r = .84f + .17f * std::sin(v * kTurn * .43f);
        return Vec3(18 + 14 * std::sin(a) * r, -16 - 6 * std::cos(a) * r, 91 + 22 * v + 1.3f * std::sin(a));
    };
    sheet(Leather, 26, 8, bag);
    sheet(Leather, 20, 2, [](float u, float v) {
        return Vec3(4 + 28 * u, -22.6f - v, 98 + 13 * v + 5 * std::abs(2 * u - 1) * (1 - v));
    });
    beam(Leather, {5, -17, 113}, {31, -17, 113}, 12, 3);
    rod(Brass, {18, -23, 103}, {18, -25, 103}, 2.3f, 12);
    if (room.phase == "end_bond")
        workSchedule();
}

void blotter() {
    ledger({-9, -4, 97});
    const bool open = room.phase == "ink";
    const float x = open ? -18.f : -5.f;
    const auto first = cursor();
    sheet(Linen, 16, 4, [&](float u, float v) {
        const float edge = open ? 1 - u : u;
        return Vec3(x + 21 * (u - .5f), -14 + 21 * v + 1.4f * u, 101.68f + 3.6f * edge * edge * edge * edge);
    });
    finish(first, Response::Damp, .72f);
    if (open) {
        // A fork in the downstroke survives reversal onto the blotting paper.
        for (float s : {-1.f, 1.f}) {
            rod(Walnut, {x, 0, 102.15f}, {x + 3 * s, -7, 102.32f}, .55f);
            rod(Wine, {x + 3 * s, -7, 102.32f}, {x + 5 * s, -8, 102.49f}, .45f);
        }
        rod(Walnut, {x - 1, 5, 102.25f}, {x, 0, 102.15f}, .72f);
    }
    deposit(Wine, {x + (open ? 4 : -4), 2, 102.02f}, 3.6f, 1.8f, 11);
    turned(Wine, {-29, 17, 97}, {{0, 6}, {2, 6}, {3, 5.3f}, {3, 0}}, 15);
    // A hinged, polished reflector, turned across the surface of the page.
    beam(Brass, {-34, 16, 98}, {-34, 16, 120}, 2.2f, 2);
    beam(Brass, {-34, 16, 120}, {-25, 7, 113}, 9, 1);
}

void signalBell() {
    const Vec3 bowl(0, -6, 97);
    turned(Copper, bowl, {{0, 12}, {4, 17}, {12, 22}, {13, 22}, {14, 20}, {5, 14}, {3, 0}}, 24);
    const Vec3 surface = bowl + up * 10.f;
    const auto water = cursor();
    turned(Glaze, surface, {{0, 18}, {0, 0}}, 28);
    finish(water, Response::Water, 1, point(surface));
    for (float s : {-1.f, 1.f})
        rod(Walnut, {s * 30, 6, 97}, {s * 30, 6, 163}, 2.5f);
    beam(Oak, {-35, 6, 163}, {35, 6, 163}, 6, 5);
    const auto hanging = cursor();
    rod(Chestnut, {0, 6, 163}, {0, 0, 141}, 1.2f);
    rod(Brass, {0, 0, 141}, {0, -4, 121}, 1.6f);
    for (int i = 0; i < 16; ++i) {
        const auto rim = [](int i) {
            const float a = i * kTurn / 16;
            return Vec3(4 * std::cos(a), -5, 118 + 6 * std::sin(a));
        };
        const Vec3 centre(0, -2, 118), a = rim(i), b = rim(i + 1);
        quad(Brass, a, b, glm::mix(b, centre, .95f), glm::mix(a, centre, .95f));
        rod(Brass, a, b, .34f, 5);
    }
    finish(hanging, Response::Suspended, 1, point({0, 6, 163}));
    if (room.phase.empty())
        return;
    // A loose peg, its iron socket and three concentric grooves from tapping.
    const Vec3 nail(30, -14, 97);
    for (int i = 0; i < 3; ++i) {
        const float r = 3.f + 2 * i;
        turned(i == 1 ? Oak : Walnut, nail, {{0, r}, {.5f, r + .7f}, {1.2f, r}}, 16);
    }
    rod(Iron, nail, nail + Vec3(1, 0, 4), 1.8f);
    if (room.phase == "board" || room.phase == "daughter") {
        const auto cord = cursor();
        rod(Leather, {31, 6, 163}, {43, -19, 97}, .87f);
        rod(Leather, {43, -19, 97}, {45, -36, 96}, .87f);
        rod(Leather, {45, -36, 96}, {43, -37, 1}, .87f);
        finish(cord, Response::Damp);
        block(Walnut, {35, -37, .5f}, {31, 2, 1});
        block(Chestnut, {34, -34, .4f}, {33, 3, .8f});
    }
    if (room.phase == "daughter") {
        // Two pairs, each with a different shaft height and wear line.
        for (float x : {-45.f, -32.f, 33.f, 46.f}) {
            const Vec3 heel(x, x < 0 ? -10 : 23, 97);
            const auto boot = cursor();
            beam(Walnut, heel + Vec3(0, 4, 1.6f), heel + Vec3(0, -14, 1.6f), 10, 3);
            turned(Leather, heel, {{2, 5}, {7, 5.4f}, {12, 4}, {19, 5.3f}, {20, 4.2f}, {13, 3.6f}}, 12);
            turned(Leather, heel + Vec3(0, 0, 5), {{1, 4}, {10, 4.6f}, {13, 3.7f}, {15, 0}}, 12, {0, -1, 0});
            if (x > 0) {
                turned(Walnut, heel, {{16, 5.4f}, {24, 5.7f}, {26, 6}, {26, 4.7f}, {17, 4}}, 12);
                turned(Wine, heel, {{20, 5.8f}, {22, 6}}, 12);
            } else {
                turned(Label, heel, {{16, 5.1f}, {17.7f, 5.3f}}, 10);
            }
            finish(boot, Response::Damp);
        }
    }
}

void falseBottom() {
    const Vec3 c(-15, 0, 97);
    barrel(c, 19);
    const auto first = cursor();
    turned(Coal, c, {{3, 18.1f}, {5, 18.4f}}, 16);
    turned(Iron, c, {{40, 17.7f}, {42, 17.7f}}, 16);
    for (int j = 0; j < 11; ++j) {
        const float a = (j - 5) * .24f;
        const Vec3 p = c + Vec3(17.7f * std::sin(a), -17.7f * std::cos(a), 40 + noise(4, j) * 2);
        turned(Glaze, p, {{-1, 0}, {-.52f, .8f}, {.2f, .7f}, {1.45f, 0}}, 6);
    }
    finish(first, Response::Damp);
    const Vec3 lid(22, -12, 116);
    rod(Chestnut, lid, lid + Vec3(0, 4, 0), 19, 20);
    rod(Iron, lid, lid + Vec3(0, -1, 0), 18, 20);
    rod(Oak, lid + Vec3(0, -1, 0), lid + Vec3(0, -2, 0), 16, 20);
    const bool open = room.phase == "tapped";
    block(Walnut, {22, -14.2f, 115}, {22, .8f, 10});
    if (open) {
        const auto slip = cursor();
        sheet(Linen, 12, 8, [](float u, float v) {
            return Vec3(16 + 12 * u + 5 * v, -15 - 4 * v, 114 + 16 * v + 1.3f * std::sin(4 * u));
        });
        finish(slip, Response::Damp, .5f);
        for (int j = 0; j < 4; ++j) {
            const auto z = 120 + 2.f * j;
            rod(j == 3 ? Wine : Walnut, {21, -15.5f - (z - 114) * .25f, z},
                {28, -15.5f - (z - 114) * .25f, z}, .34f, 5);
        }
    }
    beam(Chestnut, {10, -16, 115}, open ? Vec3(32, -24, 106) : Vec3(34, -16, 115), 11, 2.6f);
    rod(Brass, {11, -17, 116}, {11, -18, 116}, 1.6f, 8);
}

void spyglass() {
    for (float x : {-20.f, 18.f}) {
        beam(Walnut, {x, -17, 100}, {x, 17, 100}, 9, 6);
        block(Brass, {x, 0, 106}, {6, 12, 11});
    }
    const auto dir = glm::normalize(Vec3(1, -.13f, .15f));
    const Vec3 p(-33, 4, 111);
    turned(Brass, p, {{0, 0}, {0, 5}, {3, 6}, {5, 5}, {21, 5}, {21, 7}, {66, 9}, {67, 10}, {71, 10}, {71, 0}},
           20, dir);
    turned(Walnut, p, {{24, 7.7f}, {58, 9.4f}}, 18, dir);
    const auto pane = cursor();
    turned(Glaze, p, {{71.1f, 8}, {72, 0}}, 20, dir);
    finish(pane, room.phase == "signal" ? Response::Signal : Response::Lens);
    for (float d : {8.f, 16.f, 54.f})
        rod(Brass, p + dir * d, p + dir * (d + 1), d < 20 ? 5.4f : 9.5f, 16);
    const auto lensSide = glm::normalize(glm::cross(dir, up)), top = glm::cross(lensSide, dir);
    for (int j = 0; j < 2; ++j) {
        const auto band = p + dir * (33.f + 7.f * j);
        const float radius = 9.3f + .35f * j;
        turned(Brass, band, {{0, radius - 2}, {0, radius}, {5, radius}, {5, radius - 2}}, 22, dir);
        for (int i = -3; i <= 3; ++i) {
            const float angle = .73f + .27f * i + (room.phase.empty() && j == 1 ? .77f : 0.f);
            const Vec3 at = band + (lensSide * std::cos(angle) + top * std::sin(angle)) * radius;
            rod(i == 0 ? Wine : Coal, at, at + dir * (i == 0 ? 4.8f : 2.4f), i == 0 ? .62f : .27f, 5);
        }
    }
    if (room.phase == "reserve") {
        turned(Leather, p, {{67, 10.5f}, {73, 11}, {74.4f, 9}, {74.4f, 0}}, 20, dir);
        rod(Brass, p + dir * 74.4f, p + dir * 75.4f, 2.2f);
    } else if (room.phase == "signal") {
        const auto gleam = cursor();
        turned(Linen, p + dir * 72.f + top * 3.f, {{0, 1.6f}, {1, 0}}, 9, dir);
        finish(gleam, Response::Signal);
    }
}

Vec3 lampFoot() const {
    return {room.specimen == "thaw.echo" ? -19.f : 0.f, -3, 97};
}

void frozenDrop(Vec3 attachment, float length, float radius) {
    turned(Ice, attachment,
           {{-length, 0}, {-.27f * length, .64f * radius}, {-.5f, radius}, {.35f, radius}, {1.25f, 0}}, 8);
}

void pilotLamp(Vec3 p) {
    const bool saved = room.state == "safe", lost = room.state == "lost";
    // The bail sits in a brass knuckle projecting from the hinge pin.
    // Hang the ice directly from the upper arc so its roots meet the metal.
    const auto hinge = cursor();
    rod(Brass, p + Vec3(15, 0, 22), p + Vec3(15, 0, 43), 2.35f, 16);
    rod(Copper, p + Vec3(15, 0, 28), p + Vec3(18, -2, 28), 3.1f, 14);
    turned(Brass, p + Vec3(17, -2, 28), {{-2, 2.7f}, {1, 3.2f}, {3, 2.7f}, {3.4f, 0}}, 16, {0, -1, 0});
    const auto centre = p + Vec3(25, -2, 28);
    const auto arc = [](float a) { return Vec3(std::cos(a), 0, std::sin(a)); };
    sheet(cold() ? Frost : Brass, 10, 28, [&](float u, float v) {
        const float b = kTurn * u;
        return centre + arc(kTurn * v) * (7.2f + 1.38f * std::cos(b)) + Vec3(0, 1.38f * std::sin(b), 0);
    });
    if (!saved && (cold() || room.phase == "border")) {
        for (int j = 0; j < 5; ++j)
            frozenDrop(centre + arc(.82f + .375f * j) * 7.2f, 7.5f + 5 * noise(j, room.seed), .88f);
    }
    finish(hinge, Response::Frosted);
    if (saved || lost) {
        const auto pane = cursor();
        block(lost ? Ice : Glaze, p + Vec3(21, -9, 18), {17, 1, 33});
        finish(pane, Response::Lens);
        for (int i = 0; i < 4; ++i) {
            const auto a = p + Vec3(15 + 3.f * i, -10, 9);
            rod(lost ? Frost : Teal, a, a + Vec3(2, 0, 15 + 8 * noise(i, 17)), 1.15f);
        }
    } else if (room.phase == "border") {
        turned(Frost, p, {{11, 4}, {15, 4.5f}, {17, 2}, {18, 0}}, 10);
    } else if (room.phase == "forger") {
        block(Coal, p + Vec3(0, -11, 23), {12, 2, 28});
        block(Brass, p + Vec3(0, -12, 23), {2, 1, 27});
    }
}

void lanternLens(Vec3 centre, bool empty, bool splice) {
    const Vec3 normal(0, -.84f, .54f);
    turned(Brass, centre, {{-3, 9}, {-2, 11}, {1, 11}, {2, 10}, {2, 9}, {-3, 9}}, 20, normal);
    rod(Iron, {centre.x, centre.y, 97}, centre, 1.8f);
    if (empty)
        return;
    const auto glass = cursor();
    turned(Glaze, centre, {{-.25f, 9.3f}, {1, 7}, {2.3f, 0}}, 20, normal);
    finish(glass, Response::Lens);
    if (splice) {
        const auto p = centre + normal * 2.25f;
        const Vec3 seam(0, .54f, .84f);
        quad(Teal, p - Vec3(.65f, 0, 0), p + Vec3(.65f, 0, 0), p + seam * 9.f + Vec3(4, 0, 0),
             p + seam * 9.f - Vec3(4, 0, 0));
        rod(Linen, p, p + seam * 9.f + Vec3(4, 0, 0), .38f, 5);
    }
}

void kilnLamp() {
    const bool empty = room.phase == "kiln" || room.phase == "end_north";
    lanternLens({-29, 0, 108}, false, false);
    lanternLens({29, 0, 108}, empty, room.phase == "splice");
    const bool stuck = room.phase == "end_north";
    const auto rag = cursor();
    sheet(stuck ? Teal : Label, 20, 12, [&](float u, float v) {
        const float fold = 1.15f * std::sin(u * 16 + 2 * v) + .53f * std::sin(u * 5 + v * 3);
        return Vec3(16 + 24 * u + 4 * v, -25 + 18 * v + 1.3f * std::sin(4 * u),
                    99 + fold + (stuck ? 12 * v * v : 0));
    });
    finish(rag, stuck ? Response::Frosted : Response::Damp);
    if (stuck)
        rime({29, -7, 109}, 18, 6);
}

void echoLamp() {
    const Vec3 p(20, -5, 97);
    turned(Copper, p, {{0, 8}, {2, 10}, {9, 17}, {11, 17}, {12, 15}, {8, 11}, {5, 0}}, 22);
    const auto ice = cursor();
    turned(Ice, p, {{8, 11}, {11, 14}, {12, 0}}, 18);
    finish(ice, Response::Frosted);
    beam(Chestnut, p + Vec3(0, 19, 0), p + Vec3(0, 19, 36), 5, 5);
    beam(Oak, p + Vec3(0, 18, 36), p + Vec3(0, -3, 36), 5, 4);
    const auto tongue = cursor();
    rod(Leather, p + Vec3(0, 0, 36), p + Vec3(0, 0, 28), .84f);
    turned(room.state == "lost" ? Frost : Brass, p, {{16, 0}, {17, 3}, {20, 3}, {22, 1}, {28, 1.6f}, {29, 0}},
           12);
    if (room.state == "safe" || (room.phase == "beat" && room.state != "lost"))
        finish(tongue, Response::Suspended, 1, point(p + up * 36.f));
    if (room.phase == "beat" || room.phase == "echo") {
        for (int i = -1; i <= 1; ++i)
            rod(Iron, p + Vec3(4.f * i, -15, 8), p + Vec3(4.f * i, -17, 10), 1.15f, 8);
    }
    if (room.phase == "echo" && room.state != "safe") {
        turned(room.state == "lost" ? Frost : Iron, lampFoot() + up * 12.f,
               {{0, 5}, {6, 4.5f}, {7, 2}, {8, 0}}, 12);
        turned(room.state == "lost" ? Frost : Iron, p,
               {{12, 0}, {12, 16}, {14, 16}, {16, 4}, {18, 3}, {18, 0}}, 22);
        turned(Brass, p, {{12, 16.1f}, {13, 16.1f}}, 22);
    } else if (room.state == "safe") {
        const auto first = cursor();
        deposit(Glaze, {22, -23, 97.25f}, 20, 5, 67);
        finish(first, Response::Damp);
    }
}

void switchLamp(Vec3 p) {
    const bool split = room.phase == "split", broken = room.phase == "end_cross";
    const float direction = room.phase == "end_north" ? -1.f : room.phase == "end_south" ? 1.f : 0.f;
    const bool raised = !room.phase.empty();
    for (float s : {-1.f, 1.f}) {
        const bool open = room.phase == "joined" ? s < 0 : raised && direction * s >= 0;
        const Vec3 pivot = p + Vec3(12 * s, -9, 10);
        const auto end = pivot + Vec3((open ? 15 : 6) * s, open ? -5 : 8, 0);
        rod(Brass, pivot, pivot + up * 28.f, 1.5f);
        beam(open ? Copper : Iron, pivot + up * 13.f, end + up * 13.f, 2, 24);
        const auto glass = cursor();
        const Vec3 port = open ? end : glm::mix(pivot, end, .5f);
        const float radius = open ? 6.f : 4.8f;
        turned((split || direction * s > 0) ? Linen : Glaze, port + up * 13.f,
               {{0, radius}, {2, radius}, {3, 0}}, 14, {0, -1, 0});
        finish(glass, split ? Response::Signal : Response::Lens);
        if (broken)
            rod(Coal, end + Vec3(-1, -3, 10), end + Vec3(1, -3, 16), 1.4f, 9);
    }
    if (!raised) {
        rod(Brass, p + Vec3(0, -15, 40), {0, -20, 134}, 1.2f, 10);
        turned(Brass, {0, -20, 130}, {{-1, 3}, {-1, 5}, {1, 5}, {1, 3}, {-1, 3}}, 14, {0, -1, 0});
        block(Copper, {0, -20, 123}, {12, 5, 11});
        rod(Coal, {0, -23, 125}, {0, -23, 120}, 1.2f);
    } else if (direction < 0) {
        beam(Brass, {-26, -20, 101}, {-26, -20, 135}, 5, 4);
        for (int i = 0; i < 6; ++i)
            rod(Wine, {-26, -22, 104.f + 5 * i}, {-26, -23, 104.f + 5 * i}, 1.6f, 8);
    } else if (direction > 0) {
        sheet(Coal, 14, 6, [](float u, float v) {
            return Vec3(17 + 16 * u, -23 + 8 * v, 99 + 2 * std::sin(7 * u) + 10 * v);
        });
    }
    const Vec3 pivot(0, -26, 99);
    const auto lever = pivot + Vec3(24 * direction, 0, broken ? 4.f : direction != 0 ? 7.f : 16.f);
    beam(Oak, {-31, -25, 98}, {31, -25, 98}, 7, 2);
    rod(Brass, pivot, lever, 1.8f, 10);
    if (!broken)
        turned(Walnut, lever, {{-1, 1}, {0, 3.4f}, {4, 3.2f}, {5, 0}}, 10, {0, -1, 0});
    else {
        rod(Brass, {9, -27, 100}, {22, -28, 100}, 1.8f);
        rod(Walnut, {19, -28, 100}, {24, -28, 100}, 3.1f);
    }
}

// A pale hook and the rime left in its wake cling to the centre post.
// The wagon's two bays meet at half depth. The face of the 14-unit
// post is 15 units in from the wall, on either side of the aisle.
void frostHook() {
    const float face = room.size.x * .5f - std::abs(origin.x) - 15;
    const float centre = (room.size.y * .5f - origin.y) * along.y - 3;
    const auto at = [&](float x, float z, float lift) { return Vec3(centre + x, face - lift, z); };
    const auto first = cursor();
    // A thin, broken edge against the grain, broadening towards the hook.
    sheet(Ice, 2, 28, [&](float u, float v) {
        const float width = .22f + v * (1.9f + .42f * std::sin(39 * v) + .33f * std::cos(63 * v));
        return at(.45f * std::sin(8 * v) + (2 * u - 1) * width, 107 + 22 * v, .12f);
    });
    for (int j = 0; j < 9; ++j) {
        const float side = j % 2 ? 1.f : -1.f;
        const float z = 110 + j * 2.f;
        const float tip = side * (2.1f + .3f * j + noise(j, 8));
        quad(Frost, at(-.22f, z, .22f), at(.22f, z, .22f), at(tip + .05f, z + 3, .22f),
             at(tip - .05f, z + 3, .22f));
    }
    // The rim is pale even in a warm wagon. No pulsing signal or added light.
    sheet(Frost, 18, 1, [&](float u, float v) {
        const float a = .5f * kTurn * u, radius = 5.4f - 1.8f * v;
        return at(-radius * std::cos(a), 133 - radius * std::sin(a), .32f);
    });
    quad(Frost, at(3.6f, 133, .32f), at(5.4f, 133, .32f), at(5.1f, 149, .32f), at(3.9f, 149, .32f));
    finish(first, Response::Frosted);
}

void lantern() {
    const Vec3 p = lampFoot();
    turned(Iron, p, {{0, 15}, {4, 16}, {6, 13}, {10, 12}, {10, 0}}, 12);
    // Leave the two front faces open for the visible wick and local flame.
    turned(Brass, p, {{10, 4}, {12, 4}, {13, 2.5f}, {13, 0}}, 12);
    rod(Coal, p + up * 13.f, p + up * 15.f, .65f);
    const auto glass = cursor();
    sheet(cold() ? Ice : Glaze, 20, 2, [&](float u, float v) {
        const float a = kTurn * (.165f + u * .67f);
        return p + Vec3(11 * std::sin(a), -11 * std::cos(a), 10 + 28 * v);
    });
    finish(glass, Response::Lens);
    // Both inspection cameras see the wick about 30 degrees off the
    // front. Put the stays at 0 and ±60 degrees from the front instead.
    for (int i = 0; i < 6; ++i) {
        const float a = (i + .5f) * kTurn / 6;
        rod(Iron, p + Vec3(13 * std::cos(a), 13 * std::sin(a), 6),
            p + Vec3(12 * std::cos(a), 12 * std::sin(a), 39), 1.4f);
    }
    turned(Iron, p, {{37, 0}, {37, 16}, {40, 16}, {45, 8}, {49, 7}, {51, 8}, {53, 0}}, 24);
    turned(Brass, p, {{42, 13}, {44, 9.9f}}, 24);
    sheet(Brass, 12, 32, [&](float u, float v) {
        const float a = .5f * kTurn * v, b = kTurn * u;
        const auto center = Vec3(13 * std::cos(a), 0, 39 + 24 * std::sin(a));
        const auto n = glm::normalize(Vec3(24 * std::cos(a), 0, 13 * std::sin(a)));
        return p + center + n * (1.17f * std::cos(b)) + Vec3(0, 1.17f * std::sin(b), 0);
    });
    for (float s : {-1.f, 1.f})
        rod(Brass, p + Vec3(11 * s, 0, 39), p + Vec3(15 * s, 0, 39), 2.4f, 12);
    if (cold()) {
        const auto frost = cursor();
        turned(Frost, p, {{36.8f, 15.4f}, {37.5f, 16.6f}, {40, 16.4f}, {41, 14.9f}}, 24);
        for (int i = 0; i < 13; ++i) {
            const float a = (i - 6) * .214f + .04f * noise(i, room.seed);
            const float length = std::abs(std::abs(a) - .52f) < .24f ? 2.25f : 9 + 9 * noise(room.seed, i);
            frozenDrop(p + Vec3(15.9f * std::sin(a), -15.9f * std::cos(a), 37.6f), length, .84f);
        }
        finish(frost, Response::Frosted);
    }
    if (room.specimen == "thaw.echo")
        echoLamp();
    else if (room.specimen == "thaw.kiln")
        kilnLamp();
    else if (room.specimen == "thaw.switch")
        switchLamp(p);
    else
        pilotLamp(p);
    if (room.phase == "frost_hook" && room.style == InteriorStyle::Wagon)
        frostHook();
}

void iceWheel(Vec3 base, Vec3 rise, Vec3 normal) {
    const auto spoke = [&](int i) {
        const float a = i * kTurn / 6.f;
        return Vec3(std::cos(a), 0, 0) + rise * std::sin(a);
    };
    turned(Iron, base, {{0, 8}, {0, 10}, {1, 11}, {2, 10}, {2, 8}, {0, 8}}, 24, normal);
    turned(Copper, base, {{0, 3}, {3, 3}, {4, 2}, {4, 0}}, 12, normal);
    for (int i = 0; i < 6; ++i) {
        const auto d = spoke(i);
        rod(Brass, base + d * 2.f + normal, base + d * 9.f + normal, 1.15f);
        if (room.phase == "end_north") {
            turned(Frost, base + d * 13.f, {{0, 1.6f}, {0, 3.1f}, {2, 3.1f}, {2, 1.6f}, {0, 1.6f}}, 10,
                   normal);
        } else if (room.phase == "end_cross") {
            const float x = (i - 2.5f) * 5.f;
            rod(Teal, {x, -20, 99}, {x + 2, -17, 106}, .93f, 6);
            rod(Brass, base + d * 9.f + normal * 2.f, base + d * 12.f + normal * 2.f, .7f, 6);
        }
    }
    if (room.phase == "catch") {
        turned(Brass, base + Vec3(13, 0, 0) + normal * 2.f, {{0, 3}, {0, 4.7f}, {2, 5}, {2, 3}, {0, 3}}, 16,
               normal);
        rod(Copper, base + Vec3(12, 0, 0), base + Vec3(15, 0, 0) + normal * 2.f, 1.2f, 8);
    } else if (room.phase == "end_south") {
        const auto first = cursor();
        rod(Leather, {20, -9, 110}, {33, -19, 98}, .65f, 6);
        block(Linen, {33, -19, 98}, {12, 17, 1});
        turned(Brass, {33, -12, 98.5f}, {{0, 1.7f}, {.5f, 1.7f}, {.5f, 1.1f}}, 8);
        finish(first, Response::Damp);
    }
}

// The foot sits flat. The hand-beaten mouth flares and rises toward the
// back, giving a clear line of sight to the teeth from the aisle.
void lockCup(Vec3 mouth, Vec3 rise, Vec3 normal) {
    const Vec3 foot(0, -2, 97);
    turned(Brass, foot, {{0, 0}, {0, 15}, {1, 16}, {2, 15.8f}, {3, 14.2f}, {3, 0}}, 24);
    const auto wall = [&](float u, float v, float lip) {
        const float a = kTurn * u;
        const Vec3 x(std::sin(a), 0, 0);
        const auto lower = x - Vec3(0, std::cos(a), 0), upper = x - rise * std::cos(a);
        const Vec3 p = foot + up * 2.8f + lower * 14.f, q = mouth + upper * 24.f;
        const float curve = std::sin(v * kTurn * .5f) * (1.4f + .19f * std::sin(18 * a));
        return glm::mix(p, q, v) + glm::mix(lower, upper, v) * (curve + lip);
    };
    const auto copper = cursor();
    sheet(Copper, 36, 9, [&](float u, float v) { return wall(u, v, 0); });
    finish(copper, Response::Damp, .42f);
    for (float t : {.19f, .76f})
        sheet(Brass, 36, 2, [&](float u, float v) { return wall(u, t + .062f * v, .3f); });
    turned(Brass, mouth, {{-.3f, 23.9f}, {.4f, 24.8f}, {1.3f, 24.7f}, {1.8f, 24}, {1.4f, 23}, {-.2f, 22.8f}},
           36, normal);

    // Broken handle, including the exposed darker ends of both castings.
    const auto loop = [](float a, float b) {
        const Vec3 outward(std::cos(a), 0, std::sin(a));
        return Vec3(24, -2, 112) + outward * (10 + 2.35f * std::cos(b)) + Vec3(0, 2.35f * std::sin(b), 0);
    };
    for (float sign : {-1.f, 1.f}) {
        const float cut = sign * .31f;
        const float seat = sign < 0 ? -2.53f : 2.04f;
        sheet(Brass, 10, 13,
              [&](float u, float v) { return loop(glm::mix(cut, seat, sign < 0 ? 1 - v : v), kTurn * u); });
        const auto centre = loop(cut, 0) - 2.35f * Vec3(std::cos(cut), 0, std::sin(cut));
        const auto tangent = sign * Vec3(std::sin(cut), 0, -std::cos(cut));
        turned(Walnut, centre, {{0, 2.35f}, {.3f, 1.7f}, {.3f, 0}}, 10, tangent);
    }
    // The broad central disk stays clear even under frost.
    const auto ice = cursor();
    turned(Ice, mouth, {{-.3f, 23.3f}, {0, 21.2f}, {0, 0}}, 36, normal);
    for (int i = 0; i < 19; ++i) {
        const auto a = kTurn * (i + .29f * noise(i, 3)) / 19;
        const auto radial = Vec3(std::sin(a), 0, 0) - rise * std::cos(a);
        turned(i % 3 ? Ice : Frost, mouth + radial * 21.6f,
               {{0, 1.6f}, {.5f, 1.5f}, {1.8f + 1.7f * noise(4, i), 0}}, 6, normal);
    }
    finish(ice, Response::Frosted);
}

void iceSocket(Vec3 base, Vec3 rise, Vec3 normal) {
    // A chiselled recess with a sloping face. The iron bow and teeth
    // sit below the raised lip and break through a thin crust of rime.
    const auto face = [&](float x, float v, float z) { return base + Vec3(x, 0, 0) + rise * v + normal * z; };
    constexpr std::array<Vec2, 8> outline = {Vec2(-17, -13), Vec2(13, -13), Vec2(19, -9), Vec2(19, 8),
                                             Vec2(14, 13),   Vec2(-12, 13), Vec2(-19, 9), Vec2(-19, -6)};
    const auto rim = [&](int i) {
        const auto t = outline[i % 8];
        return face(1.29f * t.x, 1.24f * t.y, 3 + noise(i % 8, 9) * 3);
    };
    const auto corner = [&](int i) {
        const auto t = outline[i % 8];
        return face(t.x, t.y, 0);
    };
    const auto foot = [&](int i) {
        const auto t = outline[i % 8];
        return Vec3(1.45f * t.x, t.y * 1.6f, 97.f);
    };
    const auto first = cursor();
    for (int i = 0; i < 8; ++i) {
        const auto j = i + 1;
        quad(Ice, foot(i), foot(j), rim(j), rim(i));
        quad(i % 3 == 1 ? Frost : Ice, rim(i), rim(j), corner(j), corner(i));
    }
    quad(Ice, corner(0), corner(1), corner(4), corner(5));
    quad(Ice, corner(1), corner(2), corner(3), corner(4));
    quad(Ice, corner(5), corner(6), corner(7), corner(0));
    finish(first, Response::Frosted);
}

void frozenKey() {
    const bool cup = room.specimen == "thaw.lock";
    const Vec3 base(0, -2, cup ? 123.f : 116.f), rise(0, .8f, .6f), normal(0, -.6f, .8f);
    const auto face = [&](float x, float v, float z) { return base + Vec3(x, 0, 0) + rise * v + normal * z; };
    if (cup)
        lockCup(base, rise, normal);
    else
        iceSocket(base, rise, normal);
    if (room.specimen == "thaw.forger") {
        iceWheel(base, rise, normal);
    } else {
        if (!cup) {
            turned(Copper, {0, -2, 97}, {{0, 17}, {1.5f, 19}, {3, 21}, {6, 24}, {7, 21}}, 24);
            turned(Brass, {25, -2, 105}, {{-1, 6}, {-1, 8}, {1, 8}, {1, 6}, {-1, 6}}, 16, {0, -1, 0});
        }
        if (room.phase == "end_south") {
            turned(Brass, base, {{0, 10}, {1, 10}, {2, 8}, {2, 0}}, 20, normal);
            turned(Coal, face(0, 2, 2), {{0, 3}, {1, 3}, {1, 0}}, 12, normal);
            rod(Coal, face(0, 2, 2), face(0, -6, 2), 1.55f, 10);
        } else if (room.phase == "lock") {
            // Only a thin stripe of green oxide remains on the empty ice.
            const auto stain = cursor();
            turned(Glaze, face(-10, 0, .1f), {{0, 5.5f}, {.18f, 5.5f}, {.23f, 4}, {0, 4}}, 18, normal);
            rod(Glaze, face(-5, 0, -.44f), face(16, 0, -.44f), .9f, 8);
            rod(Glaze, face(14, 0, -.44f), face(14, -6, -.44f), .8f, 8);
            finish(stain, Response::Damp);
        } else {
            const bool lifted = room.phase == "notch";
            wardKey(face(0, 0, lifted ? 2.5f : -.6f), normal);
            if (lifted) {
                for (float side : {-1.f, 1.f})
                    rod(Brass, face(-10, 0, 4), face(-10 + 4.3f * side, 2, 4), .53f, 6);
                rod(Brass, face(-10, 1, 4), face(-10, -3, 4), .6f, 8);
                turned(Brass, face(12, -5, 1), {{0, 2}, {5, 2}, {5, 0}}, 10, normal);
                rod(Glaze, face(12, -5, 6.1f), face(12, 0, 6.1f), .45f, 6);
            }
        }
    }
    const auto crust = cursor();
    const int crystals = room.phase.empty() ? 16 : 6;
    for (int i = 0; i < crystals; ++i) {
        const float x = 31 * noise(1, i),
                    v = cup ? (i % 2 ? -1.f : 1.f) * (9 + 3 * noise(i, 13)) : 16 * noise(i, 13);
        turned(i % 2 ? Ice : Frost, face(x, v, 0), {{0, 1.65f}, {1, 1.25f}, {1.8f, 0}}, 5, normal);
    }
    if (room.phase.empty())
        turned(Frost, face(5, 1, 0), {{0, 3}, {1.8f, 2.3f}, {2.65f, 0}}, 6, normal);
    finish(crust, Response::Frosted);
}

void evidence() {
    if (room.prop == "coat") {
        coat();
        return;
    }
    stand();
    if (room.prop == "ledger")
        blotter();
    else if (room.prop == "bell")
        signalBell();
    else if (room.prop == "barrel")
        falseBottom();
    else if (room.prop == "scope")
        spyglass();
    else if (room.prop == "lantern")
        lantern();
    else
        frozenKey();
}
