// Six small matte swatches in the existing trim atlas. No plant sprites,
// alpha cut-outs or extra materials in the shadow and reflection passes.
enum Dye { Myrtle, Sage, Lime, Poppy, Linen, Pollen };
constexpr std::array kGarden{Vec3(55, 87, 39),  Vec3(91, 126, 61),   Vec3(135, 154, 70),
                             Vec3(199, 64, 45), Vec3(245, 221, 174), Vec3(239, 163, 44)};

void planter(MeshBatch& batch, const Panel& sill) {
    const auto right = sill.right(), out = sill.out;
    const auto at = [&](float x, float d, float z) { return sill.at(x, d, z); };
    const auto vertex = [&](Vec3 p, Vec3 n, float u, float v) {
        batch.vertices.push_back({p.x, p.y, p.z, u, v, sill.darkness, n.x, n.y, n.z, sill.sector});
    };
    const auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Finish finish) {
        const auto n = glm::normalize(glm::cross(b - a, c - a));
        const auto k = static_cast<u32>(batch.vertices.size());
        const float width = glm::length(b - a) / 96.f;
        vertex(a, n, 0, strip(finish, .15f));
        vertex(b, n, width, strip(finish, .15f));
        vertex(c, n, width, strip(finish, .77f));
        vertex(d, n, 0, strip(finish, .77f));
        batch.indices.insert(batch.indices.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
    };
    // The stone projects 16, with two corbels at +/-40. Fit the trough
    // between them just below the ledge. Let the outer lip catch the sun.
    const auto a = at(-33, 9, -25), b = at(33, 9, -25), c = at(33, 24, -25), d = at(-33, 24, -25);
    const auto rise = kUp * 16.f;
    quad(a, b, c, d, Wood);
    quad(b, a, a + rise, b + rise, Wood);
    quad(d, c, c + rise, d + rise, Wood);
    quad(a, d, d + rise, a + rise, Wood);
    quad(c, b, b + rise, c + rise, Wood);
    quad(d + rise, c + rise, b + rise, a + rise, Soot);
    extrude(
        batch,
        {at(-34, 23.75f, -10.5f), at(34, 23.75f, -10.5f), out, sill.darkness, sill.sector, 1.6f, 2.5f, Wood},
        nullptr);
    // A pair of bent iron straps, from the wall to the underside and lip.
    for (float x : {-24.f, 24.f}) {
        const auto w = right * 1.65f;
        const std::array in{at(x, 0, -37), at(x, 0, -25), at(x, 24, -25), at(x, 24, -12)};
        const std::array rim{at(x, 2, -37), at(x, 2, -27), at(x, 26, -27), at(x, 26, -12)};
        for (std::size_t j = 1; j < in.size(); ++j) {
            const auto i = j - 1;
            quad(rim[i] - w, rim[i] + w, rim[j] + w, rim[j] - w, Iron);
            quad(in[i] + w, in[j] + w, rim[j] + w, rim[i] + w, Iron);
            quad(in[i] - w, rim[i] - w, rim[j] - w, in[j] - w, Iron);
        }
        quad(in[0] - w, in[0] + w, rim[0] + w, rim[0] - w, Iron);
        quad(at(x, 9, -25) - w, at(x, 9, -25) + w, in[1] + w, in[1] - w, Iron);
    }

    const auto tint = [&](Vec3 p, Vec3 n, Dye colour, float u, float v) {
        vertex(p, n, (float(colour % 3) + .5f + .15f * u) / 3.f,
               (6.f + (60.f + 24.f * float(colour / 3) + 3.f * v) / float(kTile)) / float(FinishCount));
    };
    // Four triangles meet on a raised midrib. Give the two margins
    // different normals so the leaves turn in the light.
    const auto blade = [&](Vec3 start, Vec3 tip, float width, Vec3 front, Dye dye) {
        const auto axis = tip - start;
        const auto side = glm::normalize(glm::cross(front, axis));
        const auto n = glm::normalize(glm::cross(axis, side));
        const auto mid = start + axis * .53f;
        const auto k = static_cast<u32>(batch.vertices.size());
        tint(start, n, dye, 0, -1);
        tint(mid - side * width, glm::normalize(n - side * .45f), dye, -1, 0);
        tint(tip, n, dye, 0, 1);
        tint(mid + side * width, glm::normalize(n + side * .45f), dye, 1, 0);
        tint(mid + n * (width * .36f), n, dye, 0, 0);
        for (u32 i = 0; i < 4; ++i)
            batch.indices.insert(batch.indices.end(), {k + i, k + (i + 1) % 4, k + 4});
    };
    const auto stalk = [&](Vec3 from, Vec3 to, Vec3 front) {
        const auto w = glm::normalize(glm::cross(to - from, front)) * .53f;
        const auto k = static_cast<u32>(batch.vertices.size());
        tint(from - w, front, Myrtle, -1, -1);
        tint(from + w, front, Myrtle, 1, -1);
        tint(to + w, front, Myrtle, 1, 1);
        tint(to - w, front, Myrtle, -1, 1);
        batch.indices.insert(batch.indices.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
    };
    const bool pale = std::sin(.03f * sill.foot.x + .07f * sill.foot.y) > 0;
    const float hand = pale ? 1.f : -1.f;
    for (float x : {-23.f, -9.f, 8.f, 22.f}) {
        const auto root = at(x * hand, 20, -9);
        for (int i = 0; i < 5; ++i) {
            const float phase = x * .41f + float(i) * 2.4f;
            const auto front = glm::normalize(out + right * (.32f * std::sin(phase)) + kUp * .58f);
            const auto tip = at(hand * (x + 9 * std::sin(phase)), 21 + 3 * std::cos(phase),
                                1 + 4 * std::sin(phase * 2.5f));
            blade(root, tip, 2.5f, front, i == 0 ? Lime : (i % 2 ? Sage : Myrtle));
        }
        if (x == -9)
            continue;
        const auto centre = at(hand * (x + 2), 21, x == 8 ? 13.f : (x < 0 ? 9.f : 6.f));
        const auto front = glm::normalize(out + right * (.017f * x * hand) + kUp * .38f);
        const auto r = glm::normalize(glm::cross(kUp, front)), up = glm::cross(front, r);
        stalk(root, centre, front);
        const auto petal = [&](int i) {
            const float angle = float(i) * (2 * std::numbers::pi_v<float> / 5) + x;
            return r * std::cos(angle) + up * std::sin(angle);
        };
        const auto k = static_cast<u32>(batch.vertices.size());
        tint(centre + front * 1.2f, front, Pollen, 0, 0);
        for (u32 i = 0; i < 5; ++i) {
            tint(centre + petal(i) * 1.7f + front * .32f, front, Pollen, 1, float(i) * .3f);
            batch.indices.insert(batch.indices.end(), {k, k + 1 + i, k + 1 + (i + 1) % 5});
        }
        for (int i = 0; i < 5; ++i)
            blade(centre, centre + petal(i) * (x == 22 ? 4.6f : 5.6f) + front * .87f, 2.05f, front,
                  pale ? Linen : Poppy);
    }
    // One trailing spray folds over the lip rather than growing through it.
    const auto bend = at(-10 * hand, 27, -4);
    stalk(at(-9 * hand, 20, -9), bend, kUp);
    stalk(bend, bend - kUp * 12.f, out);
    for (int i = 0; i < 4; ++i) {
        const auto node = bend - kUp * (3.8f * float(i));
        blade(node, node + right * (i % 2 ? -5.f : 5.f) - kUp * 6.f, 2.f, out, i % 2 ? Sage : Myrtle);
    }
}
