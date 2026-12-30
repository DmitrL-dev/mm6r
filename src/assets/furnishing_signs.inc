// The right-hand jamb gets a single small object on an iron peg. Local
// -Y is the street. A thin raised join remains legible at walking distance.
static constexpr Vec3 front{0, -1, 0};

void stringOf(Finish m, std::initializer_list<Vec3> points, float radius = 1.f) {
    for (auto b = points.begin() + 1; b != points.end(); ++b)
        rod(m, *(b - 1), *b, radius, 5);
}

void medallion(Finish m, Vec3 centre, float width, float height, float depth = 2.f, int sides = 9) {
    const auto first = cursor();
    turned(m, centre, {{0, 0}, {0, 1}, {.7f * depth, 1}, {depth, .84f}, {depth, 0}}, sides, front);
    for (auto i = first; i < cursor(); ++i) {
        auto& v = mesh->vertices[i];
        v.x = centre.x + (v.x - centre.x) * width;
        v.z = centre.z + (v.z - centre.z) * height;
        const auto normal = glm::normalize(Vec3(v.nx / width, v.ny, v.nz / height));
        v.nx = normal.x;
        v.ny = normal.y;
        v.nz = normal.z;
    }
}

void eyelet(Finish m, Vec3 centre, float radius, float hole) {
    turned(m, centre, {{0, hole}, {0, radius}, {2, radius}, {2, hole}, {0, hole}}, 10, front);
}
void sliver(Finish m, Vec3 a, Vec3 b, Vec3 c) {
    const auto first = static_cast<u32>(cursor());
    if (glm::cross(b - a, c - a).y > 0)
        std::swap(b, c);
    const Vec3 n = glm::normalize(glm::cross(b - a, c - a));
    vertex(a, n, uv(m, 0, 0));
    vertex(b, n, uv(m, 1, 0));
    vertex(c, n, uv(m, .5f, 1));
    mesh->indices.insert(mesh->indices.end(), {first, first + 1, first + 2});
    mesh->lines.insert(mesh->lines.end(), {first, first + 1, first + 1, first + 2, first + 2, first});
}

// Optional exterior signatures. All dimensions relative to the right jamb.
// The central half of the opening remains untouched. No new pick surface.
void washPeg() {
    rod(Leather, {-14, 0, 26}, {9, 0, 27}, 1.2f);
    for (float s : {-1.f, 1.f}) {
        beam(Oak, {s * 2, 0, 26}, {s * 2.5f, -4, 4}, 3.4f, 3.3f);
        beam(Chestnut, {s * 2.5f, -4, 5}, {s * .9f, -3, -8}, 3, 3);
    }
    turned(Brass, {0, -6, 3}, {{-1, 2.7f}, {-1, 4.6f}, {1, 4.6f}, {1, 2.7f}, {-1, 2.7f}}, 14, {0, -1, 0});
    const auto laundry = cursor();
    sheet(Linen, 12, 5, [](float u, float v) {
        return Vec3(24 * (u - .5f), -3 - 3 * (1 - v) - 1.5f * std::sin(13 * u + v),
                    -26 + 21 * v + 2 * std::sin(6 * u));
    });
    rod(Wine, {-3, -8, -4}, {-10, -11, -34}, .8f);
    rod(Wine, {-10, -11, -34}, {-17, -13, -41}, .72f);
    finish(laundry, Response::Damp);
}

void pilotFloat() {
    const auto wet = cursor();
    // Two loops of wet rope, each twisted around a dark central strand.
    for (int j = 0; j < 2; ++j)
        sheet(j ? Label : Chestnut, 6, 18, [&](float u, float v) {
            float a = v * kTurn, b = u * kTurn + a;
            Vec3 spine((12 - 3 * j) * std::cos(a), -2.f - 4.f * j, -2 + 24 * std::sin(a));
            Vec3 n = glm::normalize(Vec3(24 * std::cos(a), 0, (12 - 3 * j) * std::sin(a)));
            return spine + 2.05f * (std::cos(b) * n + Vec3(0, std::sin(b), 0));
        });
    rod(Leather, {5, -1, 24}, {-7, -11, -25}, 1.6f);
    turned(Wine, {-7, -11, -36}, {{0, 0}, {2, 4}, {8, 6.5f}, {15, 6.5f}, {21, 4}, {23, 0}}, 10);
    turned(Linen, {-7, -11, -36}, {{7, 6.5f}, {9, 6.8f}, {14, 6.8f}, {16, 6.5f}}, 10);
    turned(Brass, {-7, -11, -36}, {{-1, 2.4f}, {1, 2.7f}}, 10);
    finish(wet, Response::Damp);
}

void carvedPine() {
    for (float s : {-1.f, 1.f})
        rod(Label, {0, -1, 22}, {8 * s, -5, 6}, 1.1f, 5);
    beam(Oak, {0, -4, 10}, {0, -4, -28}, 7, 8);
    const auto pine = cursor();
    for (int j = 0; j < 3; ++j)
        for (float s : {-1.f, 1.f}) {
            const float z = 9.f - 9.f * j;
            beam(Chestnut, {0, -5, z}, {s * (8 + 3.f * j), -5, z - 12}, 4.2f, 6);
            beam(Teal, {0, -7.6f, z - 2}, {s * (8 + 3.f * j), -7.6f, z - 11}, 1, 2.8f);
        }
    finish(pine, Response::Damp);
}

void smithRing() {
    beam(Walnut, {0, 0, 16}, {0, 0, -14}, 15, 4);
    turned(Iron, {0, -4, -3}, {{0, 10}, {0, 15}, {1, 16}, {3, 16}, {4, 15}, {4, 10}, {0, 10}}, 12,
           {0, -1, 0});
    rod(Brass, {-2, -4, 15}, {-2, -4, 7}, 2.8f, 10);
    rod(Coal, {7, -8.6f, -11}, {10, -8.6f, -15}, 1.1f);
    beam(Oak, {-15, 0, -29}, {13, 0, -29}, 11, 3);
    for (int j = 0; j < 7; ++j) {
        Vec3 p = {17 * noise(j, 1), -2.f + 5 * noise(j, 2), -27.2f};
        rod(j % 3 ? Iron : Brass, p, p + Vec3(3 * noise(j, 3), 2 * noise(j, 4), .7f), .43f, 4);
    }
}

void chalkSlate() {
    for (float s : {-1.f, 1.f})
        rod(Leather, {0, 0, 22}, {s * 12, -2, 8}, .9f);
    block(Oak, {0, -3, -8}, {30, 5, 35});
    block(Slate, {0, -6, -8}, {25, 2, 30});
    const auto chalk = cursor();
    for (int i = 0; i < 4; ++i) {
        const float top = 1.f - 4 * i;
        rod(Linen, {-8, -7.2f, top}, {3.f + 7 * noise(i, 7), -7.2f, top + noise(7, i)}, .47f, 6);
    }
    rod(Linen, {-2, -8, -19}, {7, -8, -18}, 1.3f, 8);
    finish(chalk, Response::Damp);
}

void stormJar() {
    beam(Oak, {-16, -5, -26}, {16, -5, -26}, 18, 4);
    const Vec3 jar(0, -5, -24);
    const auto pane = cursor();
    turned(Glaze, jar, {{0, 7}, {2, 9}, {18, 9}, {21, 8}, {22, 6}, {26, 6}, {27, 7}, {29, 7}, {29, 0}}, 12);
    finish(pane, Response::Lens);
    turned(Walnut, jar, {{29, 5}, {33, 5.8f}, {33, 0}}, 14);
    turned(Brass, jar, {{23, 6.6f}, {25, 6.7f}}, 14);
    rod(Label, {0, -1, 22}, {-7, -4, 2}, .94f);
    rod(Label, {0, -1, 22}, {7, -4, 2}, .94f);
}

bool postalSign(std::string_view id) {
    if (id == "washer")
        washPeg();
    else if (id == "stitch") {
        eyelet(Iron, {-5, -1, 14}, 5.6f, 2.7f);
        stringOf(Iron, {{-5, -2, 10}, {-11, -2, -7}, {-9, -2, -19}, {1, -2, -28}}, 1.7f);
        turned(Iron, {1, -2, -28}, {{0, 1.7f}, {11, 0}}, 6, {1, 0, .15f});
        stringOf(Wine,
                 {{0, 0, 22}, {-5, -4, 14}, {9, -5, 9}, {13, -6, -6}, {8, -6, -10}, {0, -2, 6}, {-5, 0, 14}},
                 1.35f);
    } else if (id == "bell") {
        stringOf(Leather, {{0, -2, 22}, {-3, -3, 12}});
        rod(Brass, {-3, -3, 12}, {1, -4, -12}, 2, 7);
        medallion(Brass, {2, 0, -18}, 8.7f, 12, 6);
        medallion(Copper, {2, -6, -18}, 6.5f, 9, .6f);
    } else if (id == "sand") {
        stringOf(Label, {{0, -3, 22}, {-4, -4, 12}});
        medallion(Label, {-3, -1, 4}, 12, 14, 5);
        beam(Oak, {-2, -2, -1}, {4, -2, -15}, 14, 4);
        medallion(Chestnut, {4, -2, -19}, 10, 10, 4);
        medallion(Walnut, {6, -6, -22}, 4, 3, .6f);
        for (int i = 0; i < 3; ++i)
            block(Walnut, {-3, -6.3f, 2.f + 4 * i}, {15, 1, 1.5f});
    } else if (id == "watch") {
        stringOf(Leather, {{0, -2, 22}, {0, -4, 12}});
        eyelet(Brass, {0, -3, -3}, 16, 13);
        turned(Iron, {0, -4, -19}, {{0, 6}, {5, 7}, {8, 4}, {9, 0}}, 10);
        stringOf(Coal, {{0, -4, -11}, {1, -5, 0}, {-2, -5, 4}}, 2.4f);
    } else if (id == "ledger") {
        block(Walnut, {0, 0, -20}, {28, 13, 4});
        turned(Glaze, {-3, -5, -18}, {{0, 7}, {8, 8}, {11, 4}, {14, 5}, {14, 0}}, 9);
        rod(Chestnut, {-3, -6, -6}, {11, -3, 26}, 1, 5);
        sliver(Linen, {-2, -7, 0}, {-4, -7, 17}, {11, -4, 26});
        sliver(Label, {1, -7, 3}, {13, -7, 16}, {11, -4, 26});
        sliver(Linen, {4, -7, 12}, {15, -7, 20}, {11, -4, 26});
    } else if (id == "crew") {
        stringOf(Label, {{0, 0, 22}, {8, -3, 12}, {7, -5, -7}});
        beam(Walnut, {-16, -3, -21}, {10, -3, -21}, 10, 4);
        turned(Leather, {6, -4, -19}, {{0, 6}, {8, 7}, {14, 5}, {27, 8}, {29, 7}, {29, 5}}, 9);
        turned(Leather, {5, -4, -15}, {{0, 5}, {17, 6}, {20, 4}, {22, 0}}, 8, {-1, 0, 0});
        medallion(Coal, {-9, -10, -15}, 3, 2.7f, .4f, 7);
    } else if (id == "barrel") {
        for (float s : {-1.f, 1.f}) {
            beam(s < 0 ? Chestnut : Oak, {s * 5, 0, 15}, {s * 7, -5, -4}, 3, 10);
            beam(s < 0 ? Chestnut : Oak, {s * 7, -5, -4}, {s * 5, -2, -30}, 3, 10);
        }
        block(Iron, {0, -7, -4}, {27, 2.5f, 6});
        for (float x : {-9.f, 9.f})
            rod(Brass, {x, -8, -4}, {x, -10, -4}, 1.6f, 6);
        stringOf(Leather, {{0, -3, 22}, {-4, -2, 14}});
    } else if (id == "oven") {
        stringOf(Walnut, {{0, -3, 22}, {0, -3, 7}}, 2);
        medallion(Chestnut, {0, 0, -8}, 17, 17, 4);
        medallion(Oak, {0, -4, -8}, 15, 14, 5);
        for (int i = -1; i <= 1; ++i)
            rod(Walnut, {-6.f + 6 * i, -9, -13}, {6.f + 6 * i, -9, -3}, 1.4f, 6);
    } else if (id == "grain") {
        rod(Chestnut, {0, -3, 22}, {0, -4, -9}, 2.7f, 7);
        block(Iron, {0, -4, -17}, {24, 4, 22});
        for (float x : {-11.f, 11.f})
            block(Copper, {x, -8, -17}, {2, 9, 22});
        block(Brass, {-3, -6.5f, -20}, {11, 1.8f, 9});
        for (float x : {-6.f, 0.f})
            rod(Iron, {x, -7, -20}, {x, -8, -20}, .85f, 5);
    } else if (id == "runner") {
        stringOf(Leather, {{-12, -4, 3}, {0, -3, 22}, {12, -4, 3}});
        letter({0, -4, -10}, {34, 27});
    } else if (id == "glass") {
        stringOf(Leather, {{0, 0, 22}, {-4, -4, 8}}, 1.4f);
        const Vec3 a(-8, -3, 13), axis(.35f, -.14f, -1);
        turned(Brass, a, {{0, 0}, {0, 5}, {16, 5}, {16, 7}, {36, 8}, {37, 0}}, 10, axis);
        turned(Walnut, a, {{17, 7.4f}, {29, 8}}, 10, axis);
        for (float h : {21.f, 25.f})
            turned(Brass, a, {{h, 8.4f}, {h + 1.5f, 8.4f}}, 9, axis);
    } else if (id == "sled") {
        stringOf(Leather, {{0, 0, 22}, {-6, -2, 14}});
        stringOf(Oak, {{-6, -2, -33}, {-6, -2, 10}, {-2, -2, 16}, {8, -2, 17}, {12, -2, 10}}, 3.6f);
        stringOf(Iron, {{-9, -4, -33}, {-9, -4, 10}, {-4, -4, 19}, {8, -4, 20}}, 1.24f);
        for (float a : {-23.f, -6.f})
            block(Brass, {-5, -2, a}, {9, 9, 3});
    } else if (id == "orchard") {
        stringOf(Chestnut, {{-11, -3, 18}, {-6, -3, 2}, {-6, -3, -29}}, 2.2f);
        rod(Oak, {-6, -3, 0}, {10, -3, 22}, 2.8f, 6);
        eyelet(Iron, {6, -4, 4}, 7, 4.5f);
        turned(Iron, {6, -4, -19}, {{0, 0}, {0, 8}, {16, 9}, {17, 10}, {18, 8}, {12, 7}}, 9);
    } else if (id == "burnt") {
        stringOf(Leather, {{-8, -2, 9}, {0, 0, 22}, {9, -2, 9}});
        block(Coal, {0, -3, -7}, {29, 4, 36});
        medallion(Slate, {0, -5, -7}, 7, 11, 1.5f);
        for (int j = -1; j <= 1; ++j)
            stringOf(Stone, {{-4, -6.8f, -10.f + 3 * j}, {-1, -7, -8.f + 3 * j}, {4, -7, -9.f + 3 * j}},
                     .51f);
    } else
        return false;
    return true;
}

bool ferrySign(std::string_view id) {
    if (id == "pilot")
        pilotFloat();
    else if (id == "lock") {
        stringOf(Leather, {{0, -3, 22}, {-5, -4, 4}});
        turned(Copper, {-4, -4, -21}, {{0, 0}, {0, 8}, {21, 11}, {24, 12}, {24, 10}, {10, 8}}, 10);
        stringOf(Brass, {{4, -5, -18}, {13, -5, -14}, {15, -5, -8}}, 2);
        stringOf(Brass, {{7, -5, 0}, {14, -5, -2}}, 1.6f);
        sliver(Teal, {-6, -16, 4}, {-1, -16, 4}, {-4, -16, -3});
    } else if (id == "kiln") {
        stringOf(Leather, {{-8, -1, -2}, {0, -1, 22}, {8, -1, -2}});
        for (float x : {-8.f, 8.f}) {
            eyelet(Brass, {x, -4, -6}, 8, 6);
            medallion(Glaze, {x, -5, -6}, 6, 6, 2, 8);
        }
    } else if (id == "echo") {
        block(Brass, {0, -2, -2}, {11, 3, 44});
        block(Iron, {0, -4, -9}, {7, 1, 25});
        rod(Brass, {0, -4, 2}, {0, -8, -21}, 1.5f, 6);
        medallion(Copper, {0, -8, -22}, 4, 4, 2, 8);
    } else if (id == "forger") {
        for (float s : {-1.f, 1.f})
            stringOf(Iron, {{13 * s, -2, -30}, {0, -2, -3}, {-9 * s, -2, 11}, {-5 * s, -2, 19}}, 2.35f);
        rod(Brass, {0, 0, -3}, {0, -6, -3}, 3.6f, 8);
        stringOf(Leather, {{-4, -2, 17}, {0, 0, 22}, {4, -2, 17}});
    } else if (id == "switch") {
        block(Oak, {0, -1, 1}, {30, 6, 30});
        for (int j = 0; j < 4; ++j)
            block(Iron, {0, -6, 11.f - 7 * j}, {26, 4, 3});
        beam(Brass, {-9, -8, 12}, {12, -12, -21}, 4, 4);
        medallion(Walnut, {12, -10, -20}, 4.5f, 5, 5, 7);
        rod(Copper, {0, -5, 0}, {0, -11, 0}, 3.3f, 7);
    } else
        return false;
    return true;
}

bool houseSign(std::string_view id) {
    if (id == "pine")
        carvedPine();
    else if (id == "storm")
        stormJar();
    else if (id == "chalk")
        chalkSlate();
    else if (id == "bellows")
        smithRing();
    else if (id == "crumb") {
        stringOf(Label, {{0, -2, 22}, {1, -1, 9}, {0, -3, -23}, {10, -3, -29}});
        medallion(Chestnut, {0, -1, -3}, 15, 14, 3, 8);
        medallion(Linen, {0, -4, -3}, 13, 12, 1, 8);
        block(Oak, {0, -6, -12}, {26, 4, 5});
        medallion(Oak, {0, -4, -20}, 3, 3, 2, 6);
        medallion(Label, {9, -4, -29}, 3.6f, 3, 2, 6);
    } else if (id == "cradle") {
        stringOf(Leather, {{0, 0, 22}, {-6, -4, 11}});
        sheet(Linen, 10, 4, [](float u, float v) {
            return Vec3(26 * (u - .5f) - 5 * v, -5 + 1.2f * std::sin(15 * u + v), -26 + 37 * v + 5 * u);
        });
        sliver(Label, {-16, -7, 9}, {9, -7, -13}, {9, -7, 12});
        stringOf(Brass, {{-8, -8, 5}, {1, -8, 0}, {2, -8, -3}, {-9, -8, 2}}, .9f);
    } else if (id == "rent") {
        turned(Copper, {-4, -6, -24}, {{0, 0}, {0, 9}, {19, 11}, {22, 11}, {22, 9.5f}, {14, 9}}, 10);
        rod(Walnut, {-6, -6, -15}, {6, -6, 11}, 2, 7);
        block(Iron, {5, -6, 11}, {13, 4, 6});
        block(Label, {5, -6, 19}, {13, 4, 10});
        block(Wine, {3, -7, 22}, {10, 4, 4});
    } else if (id == "counterfeit") {
        rod(Brass, {0, -5, 22}, {0, -5, -17}, 1.7f, 6);
        beam(Iron, {-14, -5, 8}, {14, -5, 13}, 3, 3);
        for (float s : {-1.f, 1.f}) {
            float z = -11 + 2 * s;
            stringOf(Label, {{s * 4, -5, z}, {s * 12, -5, z + 22}, {s * 17, -5, z}}, .7f);
            turned(Brass, {11 * s, -5, z - 4}, {{0, 0}, {2, 5}, {5, 7}, {5, 6}, {3, 0}}, 7);
        }
        rod(Brass, {-11, -5, -12}, {-11, -5, -10}, 4, 7);
    } else if (id == "moth") {
        stringOf(Wine, {{0, -1, 22}, {0, -2, 10}});
        sheet(Wine, 8, 3, [](float u, float v) {
            const float hem = -28 + 11 * std::sin(u * kTurn * .5f);
            return Vec3(31 * (u - .5f), -3 + v, hem + v * (12 - hem));
        });
        for (float s : {-1.f, 1.f}) {
            sliver(Teal, {0, -6, -8}, {s * 14, -7, 6}, {s * 12, -7, -5});
            sliver(Teal, {0, -6, -5}, {s * 10, -7, -7}, {s * 5, -6, -14});
            rod(Label, {0, -6, -1}, {s * 4, -6, 4}, .55f, 5);
        }
        rod(Brass, {0, -6, -11}, {0, -6, 0}, 1.4f, 5);
    } else if (id == "reed") {
        for (int j = -1; j <= 1; ++j) {
            Vec3 tip(9.f * j, -4, 15.f - 3 * j);
            rod(Teal, {0, -4, -30}, tip, .9f, 5);
            turned(Chestnut, tip - up * 6.f, {{0, 0}, {2, 2.5f}, {13, 2.8f}, {15, 0}}, 6, {.12f * j, 0, 1});
        }
        rod(Label, {0, -4, -19}, {0, -4, -14}, 4.4f, 7);
    } else if (id == "stair") {
        stringOf(Label, {{0, 0, 22}, {0, -3, 14}});
        block(Oak, {0, -3, -7}, {28, 4, 44});
        medallion(Coal, {-1, -5, -6}, 7, 10, .6f);
        medallion(Coal, {2, -5, -19}, 5, 5, .55f);
        for (int j = 0; j < 5; ++j)
            medallion(Coal, {-9 + 4.f * j, -5, 7.f - j}, 2.3f - .2f * j, 2.8f - .25f * j, .68f, 5);
    } else if (id == "supper") {
        stringOf(Iron, {{-14, -5, -4}, {-12, -5, 12}, {0, -4, 22}, {12, -5, 12}, {14, -5, -4}}, 1.45f);
        turned(Coal, {0, -6, -22},
               {{0, 0}, {0, 9}, {6, 15}, {14, 15}, {19, 12}, {20, 12}, {20, 10}, {12, 10}}, 10);
        turned(Copper, {0, -6, -22}, {{17, 14}, {19, 13}}, 10);
    } else if (id == "lasso") {
        for (float s : {-1.f, 1.f}) {
            stringOf(Label,
                     {{0, -4, 22},
                      {s * 10, -4, 8},
                      {s * 13, -5, -4},
                      {s * 7, -7, -11},
                      {-s * 9, -8, -14},
                      {-s * 5, -7, -20},
                      {s * 6, -7, -30}},
                     2);
            stringOf(Chestnut, {{s * 9, -8, -4}, {-s * 8, -6, -9}, {-s * 10, -5, -5}, {-s * 6, -5, 1}},
                     1.54f);
        }
    } else if (id == "paint") {
        stringOf(Leather, {{0, -1, 22}, {-5, -4, 10}});
        medallion(Oak, {0, -3, -8}, 15, 22, 3, 12);
        medallion(Wine, {-6, -6, 0}, 5, 6, 1.3f, 7);
        medallion(Linen, {6, -6, -6}, 5, 5, 1.3f, 7);
        medallion(Teal, {-4, -6, -16}, 4, 5, 1.3f, 7);
    } else if (id == "spice") {
        stringOf(Teal, {{0, -2, 22}, {-4, -3, 17}, {1, -4, 12}}, 1.8f);
        turned(Wine, {1, -4, 12}, {{0, 2}, {4, 6}, {14, 6}, {29, 3}, {35, 1}}, 9, {-.24f, 0, -1});
        rod(Wine, {-7, -4, -21}, {-4, -4, -28}, 1.4f, 6);
        stringOf(Label, {{0, 0, 22}, {10, -4, 16}, {10, -4, -7}}, .9f);
        for (int i = 0; i < 3; ++i)
            medallion(Chestnut, {10, -3, 9.f - 7 * i}, 3, 3, 5, 7);
    } else if (id == "chart") {
        rod(Linen, {0, -3, 21}, {0, -3, -24}, 1.3f, 5);
        for (float s : {-1.f, 1.f}) {
            for (int j = 0; j < 5; ++j)
                rod(Label, {0, -3, 10.f - 5 * j}, {s * (12.f - j), -3, 5.f - 5 * j}, 1, 5);
            sliver(Linen, {0, -4, -18}, {s * 10, -4, -31}, {0, -4, -28});
        }
        sliver(Linen, {-9, -4, 10}, {8, -4, 10}, {0, -4, 22});
        medallion(Glaze, {-2, -4, 14}, 1.4f, 1.4f, 1, 6);
    } else if (id == "swarm") {
        stringOf(Label, {{0, -3, 22}, {0, -4, 10}});
        turned(Oak, {0, -5, -24}, {{0, 0}, {0, 14}, {18, 13}, {26, 10}, {32, 5}, {33, 0}}, 10);
        for (int i = 0; i < 4; ++i) {
            const float r = 15.f - i;
            turned(Label, {0, -5, -21 + 6.f * i}, {{0, r}, {2, r}}, 10);
        }
        medallion(Walnut, {-1, -19, -13}, 5, 4, 1, 8);
    } else if (id == "hour") {
        stringOf(Leather, {{0, 0, 22}, {0, -3, 12}});
        medallion(Brass, {0, -2, -4}, 14, 14, 3, 12);
        for (int i = 0; i < 10; ++i) {
            const float a = kTurn * i / 10;
            block(Iron, {15 * std::sin(a), -3, -4 + 15 * std::cos(a)}, {4, 3, 4});
        }
        rod(Iron, {0, -6, -4}, {-6, -6, 7}, 1.5f, 6);
        medallion(Copper, {0, -6, -4}, 3, 3, 1.5f, 8);
    } else if (id == "stone") {
        stringOf(Label, {{-9, -4, 1}, {0, 0, 22}, {10, -4, 1}});
        medallion(Linen, {0, -3, -10}, 15, 17, 4, 8);
        medallion(Stone, {0, -5, -10}, 11, 12, 8, 7);
        for (int j = 0; j < 6; ++j)
            rod(Linen, {-11 + 4.f * j, -9, -18}, {-14 + 5.f * j, -7, -24.f + noise(8, j) * 6}, 1.8f, 6);
    } else if (id == "drum") {
        for (float s : {-1.f, 1.f}) {
            const Vec3 top(12 * s, -4 + 2 * s, 18);
            rod(Oak, top, {-s * 12, -4 + 2 * s, -28}, 1.9f, 7);
            medallion(Leather, top + Vec3(0, 2, 0), 4, 4, 5, 7);
        }
        block(Wine, {0, -4, -4}, {9, 10, 6});
        stringOf(Label, {{0, 0, 22}, {12, -2, 17}});
    } else if (id == "mirror") {
        stringOf(Leather, {{-10, -2, 5}, {0, 0, 22}, {9, -2, 4}});
        sliver(Teal, {-15, -5, 9}, {14, -5, 4}, {-2, -5, -30});
        sliver(Ice, {-12, -5.5f, 6}, {7, -5.5f, 3}, {-3, -5.5f, -19});
        for (float s : {-1.f, 1.f}) {
            rod(Brass, {-4 * s, -7, 9}, {7 * s, -7, -11}, .8f, 5);
            medallion(Wine, {-4 * s, -7, 9}, 2, 2, 1, 6);
        }
    } else if (id == "luck") {
        stringOf(Wine, {{0, -3, 22}, {0, -3, 12}});
        turned(Oak, {0, -3, 11}, {{0, 3}, {11, 2}, {21, 4}}, 8, {0, 0, -1});
        for (int j = -1; j <= 1; ++j)
            rod(Oak, {0, -4, -8}, {j * 14.f, -5, -25.f + 6 * std::abs(j)}, 1.65f, 6);
        for (float s : {-1.f, 1.f})
            sliver(Label, {0, -4, -8}, {s * 14, -4, -19}, {0, -4, -25});
    } else
        return false;
    return true;
}

// Use only the door's local frame. A shared threshold can stand on a slope,
// and a small entrance must retain the same clear fraction as a large one.
void streetMark(const StreetMark& mark) {
    const auto& door = mark.door;
    if (!(door.width >= 36 && door.height >= 60 && glm::length(Vec2(door.outward)) >= .5f))
        return;
    const std::string_view name = mark.specimen;
    const auto dot = name.find('.');
    if (dot == name.npos)
        return;
    const auto family = name.substr(0, dot), id = name.substr(dot + 1);
    const auto start = cursor();
    if (!((family == "last_post" && postalSign(id)) || (family == "thaw" && ferrySign(id)) ||
          (family == "neighbours" && houseSign(id))))
        return;

    rod(Iron, {0, 15, 22}, {0, -5, 22}, 2.8f, 5);
    block(Walnut, {0, 2, 6}, {5, 5, 36});
    const Vec3 n = glm::normalize(door.outward), r = glm::normalize(glm::cross(up, n)), z = glm::cross(n, r);
    const float size = std::min({door.width / 110.f, door.height / 136.f, 1.f});
    const auto centre =
        door.centre + r * (door.width * .5f - 6 * size) + n * (1 + 12 * size) + z * (door.height * .12f);
    const auto local = [&](float x, float y, float h) { return r * x - n * y + z * h; };
    for (std::size_t i = start; i < cursor(); ++i) {
        auto& p = mesh->vertices[i];
        const auto pos = centre + local(p.x, p.y, p.z) * size;
        const auto normal = local(p.nx, p.ny, p.nz);
        p.x = pos.x;
        p.y = pos.y;
        p.z = pos.z;
        p.nx = normal.x;
        p.ny = normal.y;
        p.nz = normal.z;
        p.darkness = p.sector = 0;
        if (p.vMin >= 0) {
            p.vMin = -static_cast<float>(Response::Damp);
            p.vMax = .48f + .37f * std::max(0.f, p.nz);
        }
    }
}
