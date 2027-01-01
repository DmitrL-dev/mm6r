// Local origins and axes for the furnished shells. All furniture below is
// composed from the same stock used by ordinary houses.
void clueStand(Vec3 clue, float wall) {
    locate(clue.x, clue.y, wall);
    footprint(116, 72, room.prop == "coat" ? 196.f : 96.f);
    if (mesh)
        evidence();
    if (fires && room.prop == "lantern" && !cold() && room.state != "dark")
        fires->push_back({point(lampFoot() + up * 14.f), 17});
}
void shelter() {
    footprint(96, 56, 73, {-43, 13});
    footprint(36, 77, 68, {47, -3});
    footprint(38, 38, 35, {-42, -43});
    if (mesh)
        possessions();
}
// The shell provides the three solid boards. Seat a retaining lip on the
// lowest one and pin the other mouldings flush to the exposed end grain.
void shelfJoinery(int side) {
    const bool wagon = room.style == InteriorStyle::Wagon;
    const float y = room.size.y + 100;
    const auto wood = wagon ? Walnut : (room.seed & 4) ? Chestnut : Oak;
    const auto edge = [&](float z, float depth, float height) {
        const float centre = y - 2.5f + .5f * depth;
        beam(wood, {53.2f * side, centre, z}, {125.8f * side, centre, z}, depth, height);
        for (float x : {56.f, 123.f})
            turned(wagon ? Brass : Iron, {x * side, y - 2.45f, z}, {{0, 1.45f}, {.7f, 0}}, 7, front);
    };
    edge(108, 4, 4);
    edge(154, 2.7f, 5.5f);
    edge(205, 2.7f, 5.5f);
    // The far end bears on the side wall. A knee supports the free end.
    // The wagon has a front upright to retain its load on the road.
    const float x = 55.f * side;
    for (float z : {106.f, 157.f}) {
        const float post = y + (wagon ? 3.5f : 32.5f);
        block(wood, {x, post, z + 22.375f}, {3.8f, 5, 44.75f});
        beam(Walnut, {x, post, z + 23}, {x, y + (wagon ? 32 : 3), z + 43.25f}, 3.6f, 3.8f);
    }
}

// A strip wound on itself, facing the aisle. The recessed inner turn is
// visible even where the shelf above hides the top of the bundle.
void roll(Vec3 p, Finish cloth, Finish tie, float r, float length) {
    const Vec3 through(0, 1, 0);
    turned(cloth, p, {{1, 0}, {1, .54f * r}, {0, .67f * r}, {.2f, .91f * r}, {1, r}, {3, r}}, 8, through);
    turned(tie, p, {{3, r}, {5, r}}, 8, through);
    turned(cloth, p, {{5, r}, {length, r}, {length, 0}}, 8, through);
}
void parcel(Vec3 p, Vec3 size) {
    const auto half = size * .5f;
    const auto end = p + front * (half.y + .18f);
    beam(Label, p + Vec3(-half.x, 0, half.z), p + Vec3(half.x, 0, half.z), size.y, size.z);
    sliver(Linen, end + Vec3(-half.x, 0, size.z - 2), end + Vec3(half.x, 0, size.z - 2),
           end + up * (.7f * half.z));
    block(Leather, p + up * (half.z + .18f), {size.x + .45f, 2.1f, size.z + .36f});
    block(Leather, p + up * (half.z + .29f), {2.1f, size.y + .8f, size.z + .58f});
    turned(Wine, end + up * half.z, {{0, 3.1f}, {1, 3.3f}, {1.4f, 0}}, 8, front);
}
void dispatchCase() {
    block(Walnut, {0, 19, 100}, {181, 8, 199});
    for (float s : {-1.f, 1.f})
        beam(Chestnut, {s * 89, 0, 0}, {s * 89, 0, 205}, 48, 9);
    for (int i = 0; i < 5; ++i) {
        const float z = 6 + i * 39.f;
        beam(Oak, {-94, 0, z}, {94, 0, z}, 46, 6);
        for (int j = -2; j <= 2; ++j) {
            const float x = 34.f * j;
            if (j < 2)
                block(Chestnut, {x + 17, 0, z + 19.5f}, {3, 39, 33});
            if (room.state == "lost")
                continue;
            const auto id = room.seed + i * 7 + j;
            if (id % 7 == 2) {
                for (float x0 : {-7.f, 7.f})
                    roll({x + x0, -19 + x0 * .2f, z + 9}, Linen, Wine, 6, 29);
            } else if (id % 3 == 1) {
                parcel({x, -4, z + 3}, {27, 30, 17});
            } else if (id % 5 != 0) {
                for (int k = 0; k < 2 + static_cast<int>(id % 3); ++k) {
                    const Vec3 p(x + noise(k, id) * 4, -7 + noise(id, k) * 4, z + 4.3f + k * 2.6f);
                    block(k % 2 ? Linen : Label, p, {24, 21, 2.6f});
                    if (k == 0)
                        block(Wine, p + Vec3(0, -11, 0), {4, 2, 2});
                }
            }
            block(Brass, {x, -23, z}, {13, 1, 4});
            block(Iron, {x, -23.7f, z}, {8, 1, 2});
        }
    }
    beam(Walnut, {-95, 0, 203}, {95, 0, 203}, 52, 10);
    if (cold())
        rime({0, -26, 204}, 165, 21);
}
void mailBags() {
    beam(Chestnut, {-58, -27, 6}, {58, -27, 6}, 9, 12);
    beam(Oak, {-58, 26, 114}, {58, 26, 114}, 8, 8);
    for (int i = -1; i < 2; ++i) {
        const auto p = Vec3(38.f * i, 1, 0);
        const auto h = 62 + 10.f * i;
        turned(i == 0 ? Label : Linen, p, {{0, 15}, {9, 18}, {h * .6f, 17}, {h, 6}, {h + 7, 11}, {h + 10, 0}},
               14);
        rod(Wine, p + up * (h - 3), p + up * (h + 3), 8, 10);
        rod(Leather, p + up * h, p + Vec3(0, 26, 114), 1.6f);
        rod(Brass, p + Vec3(0, 19, 114), p + Vec3(0, 26, 114), 3.7f);
        block(Wine, p + Vec3(0, -17, h * .47f), {12, 2, 14});
        rod(Brass, p + Vec3(0, -18, h * .47f), p + Vec3(0, -19, h * .47f), 4);
    }
}
void wagon(float mirror, std::optional<Vec3> clue) {
    // One unglazed bay for the sorting cabinet, opposite the rear window.
    // The other side has mail sacks and a bench over the wheel well.
    locate(-mirror * 151, 381, -mirror);
    footprint(190, 52, 208);
    if (mesh)
        dispatchCase();
    candle({-67, -8, 208}, 26);
    candle({67, -8, 208}, 26);

    if (room.state == "lost") {
        if (clue)
            clueStand(*clue, mirror);
        return;
    }
    locate(mirror * 143, 109, mirror);
    footprint(117, 55, 114);
    if (mesh)
        mailBags();

    locate(-mirror * 143, 147, -mirror);
    footprint(161, 60, 87);
    if (mesh) {
        for (float s : {-1.f, 1.f})
            block(Walnut, {s * 66, 0, 40}, {13, 49, 80});
        beam(Oak, {-81, 0, 83}, {81, 0, 83}, 60, 8);
        ledger({0, -7, 87});
        book({-52, 3, 87}, Wine);
        rod(Wine, {-36, -15, 87}, {-36, -15, 90}, 5, 12);
    }
    candle({64, 9, 87}, 30);

    locate(mirror * 144, 417, mirror);
    footprint(146, 55, 75);
    if (mesh) {
        chest({0, 0, 0}, 142);
        parcel({-36, 0, 51}, {55, 39, 24});
        parcel({28, 0, 51}, {53, 42, 19});
        if (room.state == "safe") {
            beam(Wine, {-2, 0, 74}, {55, 0, 74}, 43, 8);
            beam(Linen, {-1, 0, 82}, {54, 0, 82}, 40, 8);
        } else
            parcel({21, 2, 71}, {33, 30, 15});
    }
    if (clue)
        clueStand(*clue, mirror);
    else {
        locate(mirror * 143, 249, mirror);
        footprint(131, 54, 51);
        if (mesh)
            chest({0, 0, 0}, 127);
    }
}
void clockwork() {
    // A brass orrery with tilted orbital rings above a stone plinth.
    const Vec3 centre(0, 0, 155);
    turned(Stone, {},
           {{0, 41},
            {5, 41},
            {9, 37},
            {14, 37},
            {24, 23},
            {71, 17},
            {83, 25},
            {87, 25},
            {96, 33},
            {101, 33},
            {101, 0}},
           16);
    rod(Brass, {0, 0, 101}, {0, 0, 205}, 2, 12);
    turned(Brass, centre, {{-13, 0}, {-10, 9}, {-6, 12}, {0, 13}, {7, 11}, {11, 7}, {13, 0}}, 16);
    for (int i = 0; i < 3; ++i) {
        const auto normal = glm::normalize(Vec3(.36f * (i - 1), -.34f - .22f * i, .72f));
        const auto radius = 25 + 10.f * i;
        turned(i == 1 ? Copper : Brass, centre - normal * 1.9f,
               {{0, radius - 2}, {0, radius}, {3.8f, radius}, {3.8f, radius - 2}, {0, radius - 2}}, 32,
               normal);
        const auto p =
            centre + glm::normalize(glm::cross(normal, Vec3(0, 0, 1))) * (i == 1 ? radius : -radius);
        turned(i == 0 ? Glaze : i == 1 ? Copper : Ice, p, {{-6, 0}, {-4, 4}, {0, 6}, {4, 4}, {6, 0}}, 12);
    }
    for (int i = 0; i < 12; ++i) {
        const float a = i * kTurn / 12;
        const Vec3 p = Vec3(30 * std::cos(a), 30 * std::sin(a), 101);
        rod(Brass, p, p + up * 2.f, 1.6f, 6);
    }
}
// Right-hand flight on the ground floor. Keep the landing clear above it
// and bring the party to the upper furniture from the left-hand gallery.
bool upstairs() const {
    return room.style != InteriorStyle::Wagon && room.style != InteriorStyle::Court && room.size.x >= 896 &&
           room.size.y >= 1024;
}
void upperRoom() {
    const auto x = -room.size.x * .5f, depth = room.size.y;
    if (room.state == "lost")
        return;
    const auto left = [&](float inset, float y) {
        locate(x + inset, y, -1);
        origin.z = 352;
    };
    switch (room.style) {
    case InteriorStyle::Timber:
        left(104, depth * .25f - 24);
        place(Bed);
        left(104, depth * .75f + 24);
        place(Desk);
        break;
    case InteriorStyle::Tower:
        left(111, depth * .25f + 52);
        place(Desk);
        left(111, depth * .75f - 48);
        footprint(104, 92, 138);
        if (mesh) {
            for (int i = 0; i < 3; ++i) {
                const float a = kTurn * i / 3;
                rod(Walnut, {47 * std::cos(a), 41 * std::sin(a), 3}, {0, 0, 122}, 3.7f, 12);
            }
            turned(Iron, {0, 0, 108}, {{0, 9}, {11, 11}, {19, 8}, {21, 0}});
            const Vec3 d = glm::normalize(Vec3(.95f, .31f, .26f));
            const auto p = up * 135.f - d * 43.f;
            turned(Brass, p,
                   {{0, 0},
                    {0, 5},
                    {9, 5},
                    {9, 9},
                    {53, 9},
                    {56, 13},
                    {102, 13},
                    {105, 15},
                    {113, 15},
                    {114, 0}},
                   16, d);
            turned(Leather, p, {{26, 9.25f}, {49, 9.25f}}, 16, d);
            turned(Glaze, p, {{114, 12}, {115, 0}}, 20, d);
        }
        break;
    case InteriorStyle::Vault: {
        const int bays = static_cast<int>(depth / 266);
        for (int i = 0; i < bays; ++i) {
            left(48, depth * (i + .5f) / bays);
            footprint(188, 34, 46);
            if (mesh)
                bench(0);
            left(48, depth * (i + .5f) / bays + 113);
            footprint(27, 27, 102);
            if (mesh)
                turned(Brass, {}, {{0, 14}, {6, 14}, {17, 6}, {72, 3}, {87, 8}, {94, 12}, {94, 0}});
            candle({0, 0, 94}, 32);
        }
        break;
    }
    case InteriorStyle::Court:
    case InteriorStyle::Wagon:
        break;
    }
}
void pennant(float x) {
    const float y = room.size.y - 8;
    const auto cloth = [&](float u, float v) {
        return Vec3(x + 71 * (u - .5f), y + 2.4f * std::sin(u * 19 + .64f * v),
                    103 + 182 * v + 44 * std::abs(u - .5f) * std::pow(1 - v, 4.f));
    };
    beam(Walnut, {x - 46, y, 287}, {x + 46, y, 287}, 5, 5);
    for (float s : {-1.f, 1.f}) {
        rod(Brass, {x + 43 * s, y, 287}, {x + 48 * s, y, 287}, 4.2f, 10);
        sheet(Brass, 2, 18, [&](float u, float v) {
            return cloth(.5f + s * .435f + .032f * (u - .5f), v) - Vec3(0, .6f, 0);
        });
    }
    sheet(Teal, 22, 20, cloth);
    const Vec3 centre(x, y - 4, 216);
    turned(Brass, centre, {{0, 14}, {0, 17}, {1, 17}, {1, 14}}, 22, {0, -1, 0});
    for (int i = 0; i < 8; ++i) {
        const auto a = kTurn * i / 8;
        const Vec3 d(std::cos(a), 0, std::sin(a)), w(d.z, 0, -d.x);
        const auto p = centre + d * 8.f;
        quad(Label, centre + d * 2.f, p - w * 2.7f, centre + d * (i % 2 == 0 ? 23.f : 12.f), p + w * 2.7f);
    }
}
void dial() {
    // Brass astronomical dial, suspended from the flat cap of the vault.
    const Vec3 c(0, .716f * room.size.y, 347), n(0, -1, 0);
    turned(Teal, c, {{-3, 0}, {-3, 41}, {2, 41}, {2, 0}}, 40, n);
    turned(Brass, c, {{-4, 40}, {-3, 44}, {4, 44}, {6, 39}, {3, 39}}, 40, n);
    turned(Copper, c, {{2, 28}, {4, 29}, {4, 27}, {2, 27}}, 32, n);
    for (float s : {-1.f, 1.f})
        rod(Iron, c + Vec3(s * 19, 0, 37), {s * 19, c.y, 448}, 1.8f, 8);
    for (int i = 0; i < 24; ++i) {
        const Vec3 d(std::sin(kTurn * i / 24), 0, std::cos(kTurn * i / 24));
        const auto p = c + n * 3.f;
        rod(Brass, p + d * (i % 3 == 0 ? 30.f : 34.f), p + d * 38.f, i % 3 == 0 ? 1.8f : 1.f);
    }
    rod(Brass, c + Vec3(-8, -5, -5), c + Vec3(29, -5, 16), 1.8f, 10);
    rod(Brass, c + Vec3(4, -6, -6), c + Vec3(-13, -6, 21), 1.9f, 10);
    rod(Copper, c + n * 5.f, c + n * 10.f, 6, 12);
}

void rose() {
    const Vec3 o(0, room.size.y * .5f, .55f);
    const float r = std::min(183.f, room.size.x * .28f);
    for (float radius : {r, .94f * r, .42f * r})
        turned(Brass, o, {{0, radius}, {0, radius - 2}}, 64);
    for (int i = 0; i < 16; ++i) {
        const float a = kTurn * i / 16;
        const auto d = Vec3(std::cos(a), std::sin(a), 0), w = glm::cross(up, d);
        const float tip = r * (i % 2 ? .53f : .91f);
        const auto middle = o + d * (r * .27f);
        const auto root = o + d * 3.f;
        quad(i % 2 ? Copper : Brass, root, middle - w * 10.f, o + d * tip, middle + w * 10.f);
    }
}
void tower(float mirror, std::optional<Vec3> clue) {
    const float half = room.size.x * .5f, depth = room.size.y;
    if (mesh) {
        rose();
        if (!upstairs())
            dial();
    }
    // Set the tall pieces parallel to the diagonal walls. A 120-unit
    // setback on both axes clears the cut and the projecting stonework.
    for (float s : {-1.f, 1.f}) {
        if (upstairs() && s > 0) {
            locate(177, depth - 118);
            footprint(82, 82, 150);
            if (mesh)
                clockwork();
            continue;
        }
        locate(s * (half - 120), depth - 120);
        along = glm::normalize(Vec3(1, -s, 0));
        back = glm::cross(up, along);
        if (s == mirror || upstairs()) {
            footprint(164, 51, 210);
            if (mesh)
                casework();
            for (float x : {-54.f, 54.f})
                candle({x, 0, 207}, 31);
        } else {
            footprint(82, 82, 150);
            if (mesh)
                clockwork();
        }
    }
    if (clue)
        clueStand(*clue, mirror);
    if (room.state == "lost")
        return;
    const int rows = std::max(1, static_cast<int>((depth - 351) / 248));
    for (int i = 0; i < rows; ++i) {
        const float y = 132 + (depth - 351) * (i + .5f) / rows;
        for (float s : {-1.f, 1.f}) {
            if (upstairs() && s > 0)
                continue;
            if (i == 0 && s == mirror && clue)
                continue;
            locate(s * (half - 116), y, s);
            if (i == 0 && s == -mirror && room.state == "safe")
                shelter();
            else
                place(s == mirror ? Chest : Desk);
        }
    }
}
void canopy() {
    // Ribbed stone canopy over the votive table. The side piers taper
    // into moulded capitals before meeting the two halves of the arch.
    for (float s : {-1.f, 1.f}) {
        turned(Stone, {s * 103, 2, 0},
               {{0, 22},
                {9, 22},
                {15, 19},
                {24, 19},
                {32, 14},
                {40, 16},
                {45, 13},
                {169, 11},
                {173, 15},
                {181, 15},
                {202, 21},
                {206, 21},
                {206, 0}},
               12);
        for (float z : {38.f, 174.f})
            turned(Brass, {s * 103, 2, z}, {{0, 14}, {1, 16}, {5, 16}, {6, 14}}, 12);
        for (int i = 0; i < 9; ++i) {
            const auto point = [&](int k) {
                const float t = static_cast<float>(k) / 9;
                return Vec3(s * 103 * (1 - t * t), 2, 204 + 78 * t - 12 * t * t);
            };
            beam(Stone, point(i), point(i + 1), 28, 17);
            beam(Brass, point(i) + Vec3(0, -15, 0), point(i + 1) + Vec3(0, -15, 0), 3, 4);
        }
    }
    turned(Brass, {0, 2, 221}, {{0, 19}, {0, 22}, {5, 22}, {5, 19}, {0, 19}}, 32, {0, -1, 0});
    for (int i = 0; i < 8; ++i) {
        const float a = i * kTurn / 8;
        const auto p = Vec3(0, 1, 221);
        rod(Brass, p, p + Vec3(std::sin(a) * 20, 0, std::cos(a) * 20), 1.5f, 6);
    }
    rod(Brass, {0, 0, 242}, {0, 0, 267}, 1.3f);
}
void vault(float mirror, std::optional<Vec3> clue) {
    const float depth = room.size.y, half = room.size.x * .5f;
    if (mesh) {
        runner();
        const float x = upstairs() ? 178.f : std::min(half * .55f + 30, 242.f);
        pennant(-x);
        pennant(x);
    }
    crowns();
    if (clue)
        clueStand(*clue, mirror);
    for (float s : {-1.f, 1.f}) {
        locate(s > 0 && upstairs() ? 175.f : s * (half - 102), depth - 157, s);
        footprint(43, 43, 220, {-103, 2});
        footprint(43, 43, 220, {103, 2});
        if (mesh)
            canopy();
        place(Altar);
        if (room.state == "lost" || (s > 0 && upstairs()))
            continue;
        if (room.state == "safe" && s == -mirror) {
            locate(s * (half - 113), 187, s);
            shelter();
        }
        const float x = s * (half * .5f + 48);
        for (float y = 114; y < depth - 308; y += 93) {
            if ((clue && s == mirror && std::abs(clue->y - y) < 85) ||
                (room.state == "safe" && s == -mirror && std::abs(187 - y) < 127))
                continue;
            locate(x, y);
            footprint(188, 34, 46);
            if (mesh)
                bench(0);
        }
    }
}
void laundry(float mirror) {
    locate(mirror * (room.size.x * .5f - 62), 153, mirror);
    footprint(174, 69, 92);
    if (!mesh)
        return;
    for (float x : {-72.f, 72.f}) {
        beam(Chestnut, {x, 22, 0}, {x, 22, 208}, 10, 10);
        beam(Walnut, {x, -24, 0}, {x, -24, 84}, 10, 10);
        rod(Brass, {x, 22, 194}, {x, 10, 194}, 3);
    }
    beam(Oak, {-84, 0, 85}, {84, 0, 85}, 65, 8);
    rod(Leather, {-73, 12, 194}, {73, 12, 194}, 1.3f);
    // The wash hangs to different lengths over the line.
    for (int j = 0; j < 3; ++j) {
        const float x = (j - 1) * 45.f;
        sheet(j == 1 ? Label : Linen, 19, 16, [&](float u, float v) {
            return Vec3(x + 39 * (u - .5f), 10 + 2 * std::sin(u * 21 + .7f * v) + v * 1.7f,
                        194 - (1 - v) * (67 + 19 * std::cos(2.f * j) + 1.2f * std::sin(12 * u)));
        });
        for (float offset : {-15.f, 15.f})
            block(Oak, {x + offset, 8, 193}, {3, 5, 10});
    }
    for (int k = 0; k < 3; ++k)
        beam(k == 1 ? Teal : Linen, {21, 0, 92 + k * 6.f}, {69, 0, 92 + k * 6.f}, 39, 6);
    for (int k = 0; k < 2; ++k) {
        const auto p = Vec3(-37.f - 13 * k, -9, 89);
        rod(Oak, p, p + up * 15.f, 5);
        rod(k == 0 ? Wine : Teal, p + up * 2.f, p + up * 13.f, 5.6f, 14);
    }
    rod(Wine, {-40, -11, 89.6f}, {-13, -22, 89.6f}, .61f);
    block(Linen, {-9, -1, 90}, {23, 17, 2});
    rod(Wine, {-7, -2, 91}, {-7, -2, 93}, 4);
}

void timberSide(float mirror, std::optional<Vec3> clue, float start, float end, int offset) {
    const int bays = std::max(1, static_cast<int>((end - start) / 256));
    const auto span = (end - start) / bays;
    const auto half = room.size.x * .5f;
    for (int i = 0; i < bays; ++i) {
        const float y = end - span * (i + .5f);
        for (int j = 0; j < 2; ++j) {
            const auto s = j == 0 ? mirror : -mirror;
            if (start == 62 && i == bays - 1 && j == 0 && clue) {
                if (room.prop == "coat" && room.state != "lost" && (s < 0 || !upstairs()))
                    laundry(s);
                clueStand(*clue, s);
                continue;
            }
            if (room.state == "lost")
                continue;
            if (upstairs() && s > 0) {
                // Keep the transverse path from the entrance to the stair open.
                if (y >= 260 && (end + 1 < room.size.y - 140 || end - y >= 194)) {
                    locate(171, y, s);
                    place(Chest);
                }
                continue;
            }
            if (start == 62 && i == bays - 1 && j == 1 && room.state == "safe") {
                locate(s * (half - 118), y, s);
                shelter();
                continue;
            }
            const auto kind = item(offset + 2 * i + j);
            const float inset = kind == Chest ? 64.f : kind == Rack ? 76.f : 118.f;
            locate(s * (half - inset), y, s);
            place(kind);
            if (half > 595 && i % 2 == 0) {
                locate(s * 230, y, s);
                place(use == Use::Inn ? Supper : use == Use::Dock ? Cargo : Pews);
            }
        }
    }
}
