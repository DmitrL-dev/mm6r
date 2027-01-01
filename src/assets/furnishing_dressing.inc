// What hangs on the walls and from the beams, so that the trade of a house
// shows before its furniture does. It keeps above the heads of the party or
// flat against a wall and is never an obstacle.

void chain(Vec3 low, Vec3 high) {
    const int links = std::max(1, static_cast<int>(glm::length(high - low) / 9));
    const auto step = (high - low) / static_cast<float>(links);
    for (int i = 0; i < links; ++i) {
        const Vec3 aside = i % 2 == 0 ? Vec3(1.7f, 0, 0) : Vec3(0, 1.7f, 0);
        const auto a = low + step * (i - .07f), b = low + step * (i + 1.07f);
        for (float s : {-1.f, 1.f})
            rod(Iron, a + aside * s, b + aside * s, .62f, 5);
    }
}
// Four candles burn round an open middle.
void hoop(Vec3 top, float z, Finish rim) {
    const Vec3 c(top.x, top.y, z);
    for (int i = 0; i < 4; ++i) {
        const float a = (i + .5f) * kTurn / 4;
        candle(c + Vec3(29.5f * std::cos(a), 29.5f * std::sin(a), 5), 24);
    }
    if (!mesh)
        return;
    turned(rim, c, {{0, 26}, {0, 33}, {5, 33}, {5, 26}, {0, 26}}, 20);
    turned(Iron, c, {{1, 33}, {1, 34}, {4, 34}, {4, 33}}, 20);
    const auto hook = c + up * 56.f, spoke = c + up * 2.5f;
    for (int i = 0; i < 4; ++i) {
        const float a = i * kTurn / 4;
        const Vec3 d(std::cos(a), std::sin(a), 0);
        rod(Iron, c + d * 29.f + up * 5.f, hook, .9f, 5);
        if (i < 2)
            beam(Iron, spoke - d * 27.f, spoke + d * 27.f, 2.4f, 2.4f);
    }
    chain(hook, top);
}
// An oil lamp in a cage. The open base lets its light down to the floor.
void cageLamp(Vec3 top, float z) {
    const Vec3 c(top.x, top.y, z);
    if (fires && !cold() && room.state != "dark")
        fires->push_back({point(c + up * 14.f), 18});
    if (!mesh)
        return;
    turned(Iron, c, {{0, 9}, {0, 12}, {3, 12}, {3, 9}, {0, 9}}, 8);
    rod(Iron, c + Vec3(-10, 0, 1.5f), c + Vec3(10, 0, 1.5f), 1, 5);
    turned(Brass, c, {{1, 0}, {2, 2.6f}, {9, 3.2f}, {12, 1.6f}, {12, 0}}, 10);
    rod(Coal, c + up * 11.f, c + up * 14.4f, .45f, 5);
    for (int i = 0; i < 4; ++i) {
        const float a = (i + .5f) * kTurn / 4;
        const auto post = c + Vec3(10.8f * std::cos(a), 10.8f * std::sin(a), 2);
        rod(Iron, post, post + up * 38.f, .9f, 5);
    }
    turned(Iron, c, {{39, 0}, {39, 13}, {41, 13.5f}, {53, 3.5f}, {57, 3}, {57, 0}}, 8);
    if (cold())
        rime(c + up * 39.f, 20, 5);
    chain(c + up * 56.f, top);
}

void herbs(Vec3 top, u32 seed) {
    // Tied by the stalks: sage, straw flowers, or the last of the yarrow.
    const auto bloom = std::array{Herb, Label, Herb, Wool}[seed % 4];
    const auto tie = top - up * 13.f;
    rod(Linen, tie, top, .5f, 5);
    turned(Leather, tie, {{-3, 0}, {-3, 2.3f}, {1, 2.3f}, {1, 0}}, 8);
    turned(Herb, tie, {{-7, 0}, {-6, 1.8f}, {0, 1.7f}}, 6);
    for (u32 i = 0; i < 9; ++i) {
        const float a = 2.4f * i + noise(i, seed), lean = .14f + .13f * noise(seed, i);
        const float h = 36 + 14 * noise(3 * i, seed);
        const Vec3 d(lean * std::cos(a), lean * std::sin(a), -1);
        turned(Herb, tie, {{0, .6f}, {.46f * h, .7f}}, 4, d);
        turned(bloom, tie, {{.4f * h, .5f}, {.54f * h, 2.1f}, {.7f * h, 1.3f}, {.86f * h, 1.9f}, {h, 0}}, 4,
               d);
    }
}
void onions(Vec3 top) {
    rod(Label, top - up * 50.f, top, .7f, 5);
    for (int i = 0; i < 8; ++i) {
        const float a = 2.4f * i;
        const auto c = top + Vec3(4.2f * std::cos(a), 4.2f * std::sin(a), -14 - 4.7f * i);
        turned(i % 4 == 2 ? Linen : Chestnut, c,
               {{-4.6f, 0}, {-3.4f, 3.4f}, {0, 4.9f}, {3.2f, 3}, {7, .5f}, {7, 0}}, 8);
    }
}
void ham(Vec3 top) {
    rod(Linen, top - up * 12.f, top, .7f, 5);
    turned(Leather, top - up * 62.f,
           {{0, 0}, {3, 7}, {11, 12.5f}, {22, 12}, {34, 7.5f}, {43, 4}, {46, 3.6f}, {46, 0}}, 12);
    turned(Linen, top - up * 17.f, {{0, 2.2f}, {4, 1.7f}, {7, 2.6f}, {8, 0}}, 8);
}
void crystal(Vec3 top, float drop) {
    const auto c = top - up * drop;
    rod(Brass, c + up * 15.f, top, .5f, 5);
    turned(Brass, c, {{11, 0}, {11, 2.6f}, {15, 1.2f}, {16, 0}}, 6);
    turned(Ice, c, {{-9, 0}, {2, 4.2f}, {9, 3.1f}, {12, 0}}, 6);
}
void overhead(float s, float y, float z) {
    const float middle = room.size.x * .25f + 30;
    const auto from = [&](float x) { return Vec3(s * x, y, z); };
    switch (use) {
    case Use::Home: {
        const int count = std::min(5, 1 + static_cast<int>((room.size.x * .5f - 230) / 27));
        for (int i = 0; mesh && i < count; ++i) {
            const auto at = from(110 + 27.f * i);
            if ((i + room.seed) % 4 == 1)
                onions(at);
            else
                herbs(at, room.seed + i);
        }
        break;
    }
    case Use::Inn:
        hoop(from(middle), 222, Oak);
        for (float x : {76.f, 54.f})
            if (mesh)
                ham(from(middle - x));
        break;
    case Use::School:
    case Use::Treasury:
        hoop(from(middle), 222, use == Use::School ? Walnut : Brass);
        break;
    case Use::Archive:
    case Use::Chapel:
        cageLamp(from(middle), 206);
        for (float x : {-56.f, -32.f, 34.f})
            if (mesh)
                crystal(from(middle + x), 46 - .5f * x);
        break;
    default:
        cageLamp(from(middle), 206);
        break;
    }
}

// On a wall: the plaster is at local y = 0 and the room at negative y.
void curtains(Finish cloth) {
    rod(Walnut, {-114, -15, 284}, {114, -15, 284}, 1.7f);
    for (float s : {-1.f, 1.f}) {
        turned(Brass, {s * 113, -15, 284}, {{0, 1.7f}, {2, 3}, {6, 3.4f}, {9, 0}}, 10, {s, 0, 0});
        rod(Iron, {s * 106, -.5f, 284}, {s * 106, -15, 284}, 1.2f, 6);
        // Gathered on the rod, held aside by a band and loose below it.
        sheet(cloth, 18, 10, [&](float u, float v) {
            constexpr float band = .36f;
            const float inner =
                v > band ? 92 - 34 * std::pow((v - band) / (1 - band), 1.5f) : 92 - 9 * (1 - v / band);
            const float x = glm::mix(inner, 111.f, s > 0 ? u : 1 - u);
            return Vec3(s * x, -15 - 2.6f * std::sin(3 * kTurn * u), 98 + 186 * v);
        });
        beam(cloth == Linen ? Teal : Linen, {s * 90, -15, 163}, {s * 112, -15, 167}, 7, 4);
    }
}
// Shutters stand folded back on both sides of a workshop's window.
void shutters() {
    for (float s : {-1.f, 1.f}) {
        for (float x : {92.f, 104.f, 116.f})
            beam(Chestnut, {s * x, -5, 128}, {s * x, -5, 256}, 3, 11.6f);
        for (float z : {146.f, 238.f}) {
            beam(Walnut, {s * 87, -7.6f, z}, {s * 121, -7.6f, z}, 2.6f, 8);
            beam(Iron, {s * 78.5f, -9.4f, z}, {s * 112, -9.4f, z}, 1.4f, 3);
        }
    }
}

void shelf(float z, float reach, float depth) {
    const float middle = -.5f - depth * .5f;
    beam(Oak, {-reach, middle, z}, {reach, middle, z}, depth, 4);
    for (float x : {12 - reach, reach - 12}) {
        beam(Walnut, {x, -2, z - depth - 6}, {x, -2, z - 2}, 3, 5);
        beam(Walnut, {x, -2.5f, z - depth - 2}, {x, 2 - depth, z - 3}, 4, 4);
    }
}
void hungCups(float z) {
    for (float x : {-45.f, -15.f, 15.f, 45.f}) {
        rod(Iron, {x + 10.6f, -11, z - 23}, {x + 10.6f, -11, z}, .7f, 5);
        cup({x, -11, z - 36});
    }
}
void plates() {
    shelf(212, 82, 17);
    for (int i = 0; i < 5; ++i) {
        const auto ware = std::array{Glaze, Label, Copper, Label}[(i + room.seed) % 4];
        turned(ware, {30.f * (i - 2), -6, 227},
               {{0, 0}, {0, 8}, {1.6f, 13}, {2.6f, 13}, {1.2f, 8}, {1.2f, 0}}, 18, {0, -1, .28f});
    }
    hungCups(210);
}
void wallRug() {
    rod(Walnut, {-64, -5, 282}, {64, -5, 282}, 2);
    sheet(Carpet, 20, 4, [](float u, float v) {
        return Vec3(116 * (u - .5f), -5 - 1.3f * std::sin(17 * u + v), 186 + 96 * v);
    });
    for (int i = 0; i < 20; ++i)
        block(Linen, {5.9f * (i - 9.5f), -5, 181}, {1.3f, .7f, 11});
}
void kegs() {
    shelf(196, 84, 28);
    for (float x : {-58.f, 0.f, 58.f})
        barrel({x, -15, 198}, 12.5f);
    for (float s : {-1.f, 1.f}) {
        bottle({s * 36, -14, 198}, Glaze, 27);
        bottle({s * 21, -12, 198}, s > 0 ? Wine : Copper, 23);
    }
    hungCups(194);
}
void blade(Vec3 pommel, Vec3 tip) {
    const auto d = glm::normalize(tip - pommel);
    const auto w = glm::cross(d, front);
    const auto shoulder = tip - d * 9.f;
    turned(Brass, pommel, {{0, 0}, {1, 2.5f}, {4, 2.5f}, {5, 0}}, 8, d);
    rod(Leather, pommel + d * 4.f, pommel + d * 17.f, 1.6f, 6);
    beam(Brass, pommel + d * 18.f - w * 11.f, pommel + d * 18.f + w * 11.f, 3, 3);
    beam(Iron, pommel + d * 19.f, shoulder, 1.2f, 5);
    sliver(Iron, shoulder - w * 2.5f, shoulder + w * 2.5f, tip);
}
// A round shield over two crossed swords, 3 units clear of what it hangs on.
void trophy(Vec3 c, float r, Finish cloth) {
    for (float s : {-1.f, 1.f}) {
        const float y = 1.8f + .8f * s;
        blade(c + Vec3(1.35f * r * s, y, -1.5f * r), c + Vec3(-1.35f * r * s, y, 1.7f * r));
    }
    turned(cloth, c, {{0, r}, {2, r}, {6, .8f * r}, {9, .4f * r}, {10, 0}}, 20, front);
    turned(Brass, c, {{1, r - 1}, {1, r + 1.5f}, {4, r + 1.5f}, {5, r - 2}}, 20, front);
    turned(Iron, c, {{8, .34f * r}, {11, .26f * r}, {14, 0}}, 12, front);
}
void horseshoe(Vec3 c, float r) {
    const auto at = [&](int i) {
        const float a = (.0925f * i - .12f) * kTurn;
        return c + Vec3(.86f * r * std::cos(a), 0, r * std::sin(a));
    };
    for (int i = 0; i < 8; ++i)
        beam(Iron, at(i), at(i + 1), 1.6f, .3f * r);
}
void ringOf(Finish m, Vec3 c, Vec2 r, float thick) {
    const auto at = [&](int i) {
        const float a = (i % 12) * kTurn / 12;
        return c + Vec3(r.x * std::sin(a), 0, r.y * std::cos(a));
    };
    for (int i = 0; i < 12; ++i)
        rod(m, at(i), at(i + 1), thick, 5);
}
void toolBoard() {
    block(Walnut, {0, -1.8f, 214}, {150, 2.4f, 84});
    for (float z : {180.f, 250.f})
        beam(Oak, {-76, -4, z}, {76, -4, z}, 2, 7);
    for (float x : {-60.f, -36.f}) {
        rod(Oak, {x, -7.5f, 184}, {x, -7.5f, 236}, 1.7f);
        block(Iron, {x, -7.5f, 238}, {x < -50 ? 20.f : 15.f, 8, 9});
    }
    for (float s : {-1.f, 1.f}) {
        rod(Iron, {s * 8, -7.2f - s, 182}, {-s * 3, -7.2f - s, 226}, 1.1f, 6);
        rod(Iron, {-s * 3, -7.2f - s, 226}, {s * 3, -7.2f - s, 242}, 1.3f, 6);
    }
    rod(Brass, {0, -5, 216}, {0, -10, 216}, 2);
    horseshoe({31, -6, 218}, 12);
    horseshoe({57, -6, 218}, 12);
    blade({-62, -4.5f, 162}, {46, -4.5f, 162});
}
void banner(float x, Finish cloth) {
    rod(Walnut, {x - 22, -7, 286}, {x + 22, -7, 286}, 1.6f, 6);
    sheet(cloth, 12, 10, [&](float u, float v) {
        const float drop = 108 - 44 * std::abs(u - .5f);
        return Vec3(x + 38 * (u - .5f), -7 - 1.5f * std::sin(13 * u + 2 * v), 286 - (1 - v) * drop);
    });
    turned(Brass, {x, -9, 242}, {{0, 9}, {0, 11}, {1.2f, 11}, {1.2f, 9}, {0, 9}}, 20, front);
    turned(Brass, {x, -9, 242}, {{0, 0}, {0, 4}, {1.5f, 3}, {2, 0}}, 10, front);
}
void starChart() {
    for (float z : {190.f, 284.f})
        rod(Walnut, {-70, -4.5f, z}, {70, -4.5f, z}, 2.2f);
    sheet(Teal, 16, 3, [](float u, float v) {
        return Vec3(128 * (u - .5f), -4.5f - .6f * std::sin(19 * u + v), 190 + 94 * v);
    });
    const Vec3 sun(-14, -6, 237);
    turned(Brass, sun, {{0, 0}, {0, 5}, {1.2f, 4}, {1.6f, 0}}, 12, front);
    for (int i = 0; i < 3; ++i) {
        const float r = 15 + 12.f * i, a = room.seed % 7 + 2.1f * i;
        turned(i == 1 ? Copper : Brass, sun, {{0, r - .7f}, {0, r}, {.7f, r}, {.7f, r - .7f}}, 32, front);
        turned(std::array{Glaze, Wine, Linen}[i], sun + Vec3(r * std::cos(a), 0, r * std::sin(a)),
               {{0, 0}, {0, 2.8f}, {1.4f, 2.4f}, {2, 0}}, 10, front);
    }
    for (u32 i = 0; i < 22; ++i) {
        const Vec3 p(118 * noise(i, room.seed), -5.4f, 237 + 82 * noise(room.seed, i));
        rod(Linen, p, p + front * .9f, i % 4 == 0 ? 1.5f : .9f, 5);
    }
}
void townMap() {
    quad(Label, {-54, -3, 190}, {54, -3, 190}, {54, -3, 268}, {-54, -3, 268});
    for (float s : {-1.f, 1.f}) {
        beam(Walnut, {-58, -3, 229 + 41 * s}, {58, -3, 229 + 41 * s}, 5, 6);
        beam(Walnut, {56 * s, -3, 188}, {56 * s, -3, 270}, 5, 6);
        banner(89 * s, s > 0 ? Teal : Wine);
    }
    stringOf(Teal,
             {{-52, -3, 241}, {-30, -3, 225}, {-12, -3, 229}, {6, -3, 215}, {30, -3, 219}, {52, -3, 204}},
             1.3f);
    stringOf(Walnut, {{-40, -3, 196}, {-21, -3, 212}, {-4, -3, 240}, {20, -3, 246}, {48, -3, 262}}, .6f);
    for (u32 i = 0; i < 12; ++i)
        block(Wine, {8 + 62 * noise(i, room.seed), -3.5f, 242 + 30 * noise(room.seed, i)}, {4, 1.4f, 4});
}
void harness() {
    beam(Oak, {-80, -3, 250}, {80, -3, 250}, 4, 10);
    for (float x : {-56.f, -14.f, 14.f, 56.f})
        rod(Walnut, {x, -5, 250}, {x, -15, 252}, 1.9f, 6);
    ringOf(Leather, {-56, -11, 220}, {16, 27}, 4.2f);
    ringOf(Brass, {-56, -14.5f, 220}, {12, 22}, .8f);
    for (float x : {-16.f, -12.f})
        ringOf(Leather, {x, -9 + .25f * x, 214}, {8, 36}, 1);
    ringOf(Brass, {-14, -12, 177}, {5, 5}, .9f);
    horseshoe({14, -7, 234}, 13);
    for (int i = 0; i < 3; ++i)
        ringOf(Label, {56, -8 - 2.4f * i, 230 - 1.5f * i}, {13 + 1.5f * i, 20 + 1.2f * i}, 1.5f);
}
void oars() {
    for (float s : {-1.f, 1.f}) {
        const Vec3 grip(-72 * s, -7 - 2 * s, 176), neck(38 * s, -7 - 2 * s, 256);
        const auto d = glm::normalize(neck - grip);
        rod(Oak, grip, neck, 2.1f);
        beam(Chestnut, neck - d * 4.f, neck + d * 36.f, 1.8f, 12);
        rod(Leather, grip + d * 2.f, grip + d * 15.f, 2.5f);
    }
    rod(Iron, {0, -1, 204}, {0, -18, 206}, 1.6f, 6);
    for (int i = 0; i < 3; ++i)
        ringOf(Label, {0, -12 - 2.2f * i, 185 - i}, {15 + 1.4f * i, 20 + 1.2f * i}, 1.5f);
}
void wares() {
    shelf(184, 84, 24);
    shelf(238, 84, 24);
    parcel({-54, -13, 186}, {38, 19, 16});
    parcel({-50, -13, 202}, {26, 17, 11});
    for (float x : {-16.f, 1.f, 18.f})
        bottle({x, -13, 186}, x > 0 ? Glaze : Copper, 29);
    for (float x : {38.f, 62.f})
        book({x, -16, 186}, x > 50 ? Teal : Wine);
    for (float x : {-52.f, 54.f}) {
        turned(Oak, {x, -14, 240},
               {{0, 0}, {0, 9}, {3, 10}, {13, 12.5f}, {15, 12}, {14, 11}, {10, 10}, {10, 0}}, 14);
        for (int i = 0; i < 5; ++i) {
            const float a = i * kTurn / 5;
            turned(i % 2 == 0 ? Wool : Chestnut, {x + 5.6f * std::cos(a), -14 + 5.6f * std::sin(a), 253},
                   {{-4, 0}, {-2, 3.6f}, {1, 4.2f}, {4, 2}, {5, 0}}, 8);
        }
    }
    for (float x : {-20.f, 0.f, 20.f})
        bottle({x, -13, 240}, x == 0 ? Glaze : Wine, 25);
}
void trade(int bay) {
    switch (use) {
    case Use::Home:
        if ((bay * 3 / 2 + room.seed / 2) % 2 == 0)
            plates();
        else
            wallRug();
        break;
    case Use::Inn:
        kegs();
        break;
    case Use::Shop:
        wares();
        break;
    case Use::Forge:
        toolBoard();
        break;
    case Use::Armoury:
        for (float s : {-1.f, 1.f})
            trophy({45 * s, -6, 224}, 21, s > 0 ? Teal : Wine);
        break;
    case Use::School:
        trophy({0, -6, 226}, 24, Teal);
        for (float s : {-1.f, 1.f})
            banner(72 * s, s > 0 ? Teal : Wine);
        break;
    case Use::Chapel:
    case Use::Archive:
        starChart();
        break;
    case Use::Treasury:
        townMap();
        break;
    case Use::Stable:
        harness();
        break;
    case Use::Dock:
        oars();
        break;
    }
}

// The glazing of the walls follows buildingRoom (building.cpp). Nothing hangs
// over the stair along the right-hand wall of a house of two storeys.
void dressing() {
    if (room.state == "lost")
        return;
    const bool storeys = upstairs();
    const int bays = static_cast<int>(std::ceil(room.size.y / 400.f));
    const auto edge = [&](int i) { return std::round(room.size.y * i / bays); };
    const bool drapes = use == Use::Home || use == Use::Inn || use == Use::Archive || use == Use::Chapel ||
                        use == Use::Treasury;
    const auto cloth = use == Use::Home       ? std::array{Linen, Teal, Wool, Linen}[(room.seed >> 3) % 4]
                       : use == Use::Inn      ? Wine
                       : use == Use::Treasury ? Wool
                                              : Teal;
    for (float s : {-1.f, 1.f}) {
        if (storeys && s > 0)
            continue;
        for (int i = 0; mesh && i < bays; ++i) {
            locate(s * room.size.x * .5f, std::round((edge(i) + edge(i + 1)) * .5f), s);
            if ((i + room.seed + (s > 0 ? 1 : 0)) % 2 != 0)
                trade(i);
            else if (drapes)
                curtains(cloth);
            else
                shutters();
        }
        locate(0, 0);
        for (int i = 1; i < bays; ++i) {
            const bool divided = storeys && i == bays / 2;
            if (!divided && (bays <= 3 || i % 2 != 0))
                overhead(s, edge(i), storeys ? 313.f : 302.f);
        }
    }
}

// Crowns of candles on the ribs of a chapel, over the pews or under the gallery.
void crowns() {
    if (room.state == "lost")
        return;
    const float half = room.size.x * .5f;
    const int bays = static_cast<int>(std::ceil(room.size.y / 400.f));
    const float x = upstairs() ? half - 104 : half * .5f + 48, t = x / half;
    const float rib = 304 + 176 * (1 - .66f * t - .34f * t * t) - 14;
    for (float s : {-1.f, 1.f})
        for (int i = 1; i < bays; ++i)
            if ((s < 0 || !upstairs()) && (bays <= 3 || i % 2 != 0))
                hoop({s * x, std::round(room.size.y * i / bays), upstairs() ? 332.f : rib}, 226, Brass);
}

// An iron pot hangs from a crane at the edge of the fire.
void kettle() {
    const Vec3 c(-27, -20, 60);
    beam(Iron, {-56, -20, 106}, {-17, -20, 106}, 3, 4);
    rod(Iron, {-27, -20, 94.5f}, {-27, -20, 105}, .9f, 5);
    turned(Iron, c,
           {{0, 0},
            {1, 7},
            {6, 12},
            {13, 14},
            {20, 12},
            {22, 13.5f},
            {24, 13.5f},
            {24, 11},
            {21, 10.5f},
            {21, 0}},
           16);
    const auto bail = [&](int i) {
        const float a = i * kTurn / 12;
        return c + Vec3(-12.5f * std::cos(a), 0, 22 + 13 * std::sin(a));
    };
    for (int i = 0; i < 6; ++i)
        rod(Iron, bail(i), bail(i + 1), .9f, 5);
}
// Over the fire, on the front of the chimney breast.
void overmantel() {
    const Vec3 c(0, -18, 258);
    switch (use) {
    case Use::Home:
    case Use::Shop:
        ringOf(Chestnut, c + front * 2.5f, {17, 17}, 2);
        for (int i = 0; i < 24; ++i) {
            const float a = i * kTurn / 24, out = i % 2 == 0 ? .55f : -.3f;
            const Vec3 d(std::cos(a), 0, std::sin(a)), turn(-d.z, 0, d.x);
            const auto leaf = c + d * 17.f + front * 3.f;
            turned(Glaze, leaf, {{0, .6f}, {4, 2.6f}, {9, 1.7f}, {13, 0}}, 5, turn + d * out + front * .25f);
            if (i % 4 == 1)
                turned(Wine, leaf + front * 2.f, {{-2, 0}, {0, 2}, {2, 0}}, 6);
        }
        break;
    case Use::Inn:
        turned(Walnut, c - up * 6.f, {{0, 15}, {3, 16}, {5, 13}, {5, 0}}, 9, front);
        turned(Label, c + Vec3(0, -8, -16), {{0, 0}, {2, 4}, {12, 5}, {20, 7}, {25, 4}, {26, 0}}, 8);
        for (float s : {-1.f, 1.f}) {
            const auto at = [&](float x, float y, float z) { return c + Vec3(s * x, y, z); };
            stringOf(Label, {at(4, -8, 6), at(17, -12, 15), at(28, -11, 31), at(26, -9, 47)}, 1.8f);
            stringOf(Label, {at(17, -12, 15), at(14, -17, 32)}, 1.4f);
            stringOf(Label, {at(25, -11, 27), at(39, -13, 38)}, 1.4f);
        }
        break;
    case Use::Forge:
    case Use::Armoury:
    case Use::School:
        trophy(c + front * 6.f, 17, use == Use::School ? Teal : Wine);
        break;
    case Use::Stable:
        horseshoe(c + front * 1.5f, 18);
        break;
    case Use::Dock:
        turned(Walnut, c, {{1, 15}, {1, 19}, {4, 19}, {4, 15}, {1, 15}}, 20, front);
        turned(Brass, c, {{0, 0}, {0, 4}, {5, 4}, {6, 0}}, 12, front);
        for (int i = 0; i < 8; ++i) {
            const float a = i * kTurn / 8;
            rod(Oak, c + front * 2.5f, c + Vec3(27 * std::cos(a), -2.5f, 27 * std::sin(a)), 1.4f, 6);
        }
        break;
    case Use::Chapel:
    case Use::Archive:
    case Use::Treasury:
        turned(Brass, c, {{0, 0}, {0, 11}, {2, 11}, {3, 9}, {4, 0}}, 24, front);
        for (int i = 0; i < 16; ++i) {
            const float a = i * kTurn / 16;
            const Vec3 d(std::cos(a), 0, std::sin(a)), w(d.z, 0, -d.x);
            const auto p = c + front * 1.5f + d * 15.f;
            quad(Brass, p - d * 5.f, p - w * 2.4f, p + d * (i % 2 == 0 ? 15.f : 7.f), p + w * 2.4f);
        }
        break;
    }
}
