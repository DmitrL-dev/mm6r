// Tools and weapons share this grip. The forearm swings the shaft from
// the local +X axis into the upright carrying pose.
static Vec3 grip(Joint hand) {
    return {0.042f, hand == RightHand ? -0.108f : 0.108f, 0.420f};
}

bool held(Joint hand) const {
    return armed(style) && (hand == RightHand || style == Outfit::Archer);
}

void dress() {
    switch (style) {
    case Outfit::Resident:
        return;
    case Outfit::Archer:
    case Outfit::Barbarian:
    case Outfit::Thief:
        cut = Courier;
        fullSleeve = false;
        handed = 1;
        break;
    case Outfit::Merchant:
    case Outfit::Noble:
        cut = Doublet;
        fullSleeve = true;
        break;
    case Outfit::Druid:
    case Outfit::Cleric:
    case Outfit::Monk:
    case Outfit::Sorcerer:
        cut = Mantle;
        fullSleeve = true;
        break;
    default:
        cut = Plain;
        fullSleeve = style == Outfit::Worker;
        break;
    }
    if (style == Outfit::Dwarf || style == Outfit::Barbarian || style == Outfit::Titan)
        build = 1;
}

static Binding finish(Cloth material, Joint joint) {
    const bool metal = material == Steel || material == Mail || material == Brass;
    const float rough = material == Steel     ? 0.34f
                        : material == Brass   ? 0.39f
                        : material == Mail    ? 0.54f
                        : material == Leather ? 0.53f
                        : material == Wood    ? 0.61f
                                              : 0.84f;
    return {joint, joint, 0, rough, metal ? 0.81f : 0};
}

// A turned shaft in an arbitrary frame. The tiny end rings close the two
// ends without pulling the side normals across the rim.
void shaft(Cloth material, Joint joint, Vec3 from, Vec3 to, float base, float tip, int sides = 10) {
    const auto axis = glm::normalize(to - from);
    const auto right =
        glm::normalize(glm::cross(axis, std::abs(axis.z) < 0.85f ? Vec3(0, 0, 1) : Vec3(0, 1, 0)));
    const auto front = glm::cross(axis, right);
    patch(sides, 3, true, [&](float u, float v) {
        const float end = v < 0.5f ? 0.f : 1.f;
        const float r = (end == 0 ? base : tip) * (v == 0 || v == 1 ? 0.001f : 1.0f);
        const float a = kTurn * u;
        return Sample{glm::mix(from, to, end) + r * (std::cos(a) * right + std::sin(a) * front),
                      fabricUV(material, mirror(2 * u), v), finish(material, joint)};
    });
}

void blade(Vec3 h, Vec3 axis, Vec3 width, float length) {
    constexpr auto hand = RightHand;
    const auto across = glm::cross(axis, width);
    const auto at = [&](float x) { return h + x * axis; };
    shaft(Leather, hand, at(-0.058f), at(0.046f), 0.008f, 0.009f);
    for (int j = 0; j < 7; ++j)
        shaft(Dark, hand, at(-0.051f + j * 0.014f), at(-0.049f + j * 0.014f), 0.009f, 0.009f, 8);
    shaft(Brass, hand, at(-0.068f), at(-0.054f), 0.013f, 0.011f);
    for (float s : {-1.f, 1.f}) {
        const auto end = at(0.057f) + s * 0.065f * width;
        shaft(rank ? Brass : Steel, hand, at(0.049f), end, 0.008f, 0.0043f, 8);
        oval(Brass, hand, end, Vec3(0.005f), 8);
    }
    // Broad bevels meet along a raised spine. The last third tapers to a point.
    patch(8, 9, true, [&](float u, float v) {
        const float a = kTurn * u;
        const float bevel = std::cos(a);
        const float taper = (1 - 0.29f * v) * (1 - 0.996f * ramp(0.71f, 1, v));
        const float face = std::sin(a) * (std::abs(bevel) < 0.2f ? 1.0f : 0.73f);
        const auto p =
            at(0.05f + length * v) + taper * (width * (0.018f * bevel) + across * (0.0042f * face));
        return Sample{p, fabricUV(Steel, u, v), finish(Steel, hand)};
    });
}

void bow(Vec3 axis, Vec3 forward) {
    const auto bowHand = grip(LeftHand), drawHand = grip(RightHand);
    const Vec3 lateral(0, 1, 0);
    const auto limb = [&](float t) {
        const float a = t * t;
        return bowHand + 0.312f * t * axis - forward * (0.096f * a * (1.32f - 0.32f * a));
    };
    patch(10, 32, true, [&](float u, float v) {
        const float t = 2 * v - 1;
        const float taper = 1 - 0.63f * std::abs(t);
        const auto p = limb(t) + taper * (0.006f * forward * std::cos(kTurn * u) +
                                          0.012f * lateral * std::sin(kTurn * u));
        return Sample{p, fabricUV(Wood, u, mirror(4 * v)), finish(Wood, LeftHand)};
    });
    shaft(Leather, LeftHand, limb(-0.16f), limb(0.16f), 0.0125f, 0.0125f);
    // Bind the end rings of each taut segment to the two hands. Their
    // intervening triangles stretch directly between the moving anchors.
    const auto line = [&](Vec3 a, Vec3 b, Cloth cloth, float radius) {
        const Vec3 across = cloth == Wood ? axis : forward;
        patch(6, 1, true, [&](float u, float v) {
            const auto p =
                glm::mix(a, b, v) + radius * (lateral * std::cos(kTurn * u) + across * std::sin(kTurn * u));
            return Sample{p, fabricUV(cloth, u, v), finish(cloth, v == 0 ? LeftHand : RightHand)};
        });
    };
    for (float s : {-1.f, 1.f}) {
        shaft(Brass, LeftHand, limb(s * 0.94f), limb(s), 0.0055f, 0.004f, 8);
        line(limb(s), drawHand, Linen, 0.00134f);
    }
    const auto rest = bowHand + 0.023f * axis;
    line(rest, drawHand, Wood, 0.0024f);
    shaft(Wood, LeftHand, rest, rest + 0.031f * forward, 0.0024f, 0.0024f, 6);
    shaft(Steel, LeftHand, rest + 0.03f * forward, rest + 0.054f * forward, 0.0064f, 0.0001f, 6);
    // Hide the quiver's lower end beneath the strap on the back.
    const Vec3 start(-0.085f, 0.037f, 0.574f), end(-0.086f, -0.096f, 0.817f);
    const auto d = glm::normalize(end - start);
    shaft(Leather, Spine, start, end, 0.022f, 0.032f, 16);
    shaft(Brass, Spine, end - d * 0.009f, end, 0.033f, 0.033f, 16);
    for (int j = -2; j <= 2; ++j) {
        const Vec3 p = end + Vec3(0, j * 0.010f, 0), q = p + d * (0.081f + 0.008f * std::sin(3.71f * j));
        shaft(Wood, Spine, p, q, 0.002f, 0.002f, 6);
        shaft(Linen, Spine, q - d * 0.034f, q - d * 0.004f, 0.003f, 0.006f, 5);
    }
}

void weapon() {
    if (!held(RightHand))
        return;
    constexpr auto hand = RightHand;
    const Vec3 axis(0.921f, 0, 0.389f), front(0.389f, 0, -0.921f), side(0, 1, 0);
    const auto at = [&](float x) { return grip(hand) + x * axis; };
    if (style == Outfit::Archer) {
        bow(axis, front);
    } else if (style == Outfit::Knight || style == Outfit::Chain || style == Outfit::Leather) {
        blade(grip(hand), axis, front,
              style == Outfit::Knight  ? 0.407f
              : style == Outfit::Chain ? 0.348f
                                       : 0.266f);
    } else if (style == Outfit::Druid || style == Outfit::Sorcerer || style == Outfit::Guard) {
        const bool spear = style == Outfit::Guard;
        shaft(Wood, hand, at(-0.39f), at(0.427f), 0.009f, 0.0082f);
        shaft(Brass, hand, at(-0.402f), at(-0.376f), 0.008f, 0.01f);
        shaft(Leather, hand, at(-0.073f), at(0.084f), 0.010f, 0.010f);
        shaft(Brass, hand, at(0.371f), at(0.417f), 0.012f, 0.016f);
        if (spear) {
            shaft(Steel, hand, at(0.41f), at(0.455f), 0.009f, 0.021f, 6);
            shaft(Steel, hand, at(0.455f), at(0.561f), 0.021f, 0.0002f, 6);
            shaft(Steel, hand, at(0.419f) - 0.048f * front, at(0.419f) + 0.048f * front, 0.004f, 0.004f);
        } else {
            const bool oak = style == Outfit::Druid;
            for (float s : {-1.f, 1.f}) {
                const auto fork = at(0.455f) + front * (s * 0.036f);
                const auto end =
                    at(oak ? 0.512f + 0.018f * s : 0.50f) + front * (s * (oak ? 0.048f : 0.021f));
                shaft(oak ? Wood : Brass, hand, at(0.409f), fork, 0.012f, 0.0075f);
                shaft(oak ? Wood : Brass, hand, fork, end, 0.008f, 0.002f);
                if (oak)
                    shaft(Wood, hand, fork, at(0.485f) + front * (s * 0.068f), 0.0055f, 0.001f);
            }
            oval(oak ? Hem : Coat, hand, at(0.452f), Vec3(0.029f), 16);
        }
    } else {
        const bool axe = style == Outfit::Barbarian;
        const bool hammer = style == Outfit::Dwarf || style == Outfit::Titan;
        const float reach = style == Outfit::Titan ? 0.36f : 0.261f;
        shaft(Wood, hand, at(-0.119f), at(reach + 0.026f), 0.01f, 0.012f);
        shaft(Leather, hand, at(-0.081f), at(0.067f), 0.0112f, 0.0112f);
        shaft(Brass, hand, at(-0.131f), at(-0.114f), 0.011f, 0.014f);
        const auto head = at(reach);
        if (hammer) {
            shaft(Steel, hand, head - front * 0.066f, head + front * 0.066f, 0.033f, 0.033f, 8);
            for (float s : {-1.f, 1.f})
                shaft(rank ? Brass : Steel, hand, head + front * (s * 0.054f), head + front * (s * 0.078f),
                      0.032f, 0.038f, 8);
        } else if (axe) {
            shaft(Steel, hand, head - front * 0.04f, head + front * 0.033f, 0.017f, 0.024f, 8);
            patch(12, 9, true, [&](float u, float v) {
                const float c = std::cos(kTurn * u), s = std::sin(kTurn * u);
                const auto p = head + front * (0.012f + 0.088f * v - 0.021f * v * c * c) +
                               axis * (c * (0.022f + 0.057f * v * v) - 0.019f * v) +
                               side * (s * (0.014f - 0.0137f * v));
                return Sample{p, fabricUV(Steel, u, v), finish(Steel, hand)};
            });
        } else {
            shaft(Brass, hand, at(reach - 0.052f), at(reach + 0.042f), 0.018f, 0.019f);
            for (int i = 0; i < 6; ++i) {
                const float a = kTurn * i / 6;
                const auto rib = 0.029f * (front * std::cos(a) + side * std::sin(a));
                shaft(Steel, hand, head + rib - 0.036f * axis, head + rib + 0.029f * axis, 0.011f, 0.017f, 6);
            }
        }
    }
}

bool cowled() const {
    return style == Outfit::Archer || style == Outfit::Thief || style == Outfit::Monk ||
           style == Outfit::Druid || style == Outfit::Cleric || style == Outfit::Sorcerer;
}

void hood() {
    const bool pointed = style == Outfit::Sorcerer || style == Outfit::Druid;
    const bool close = style == Outfit::Thief || style == Outfit::Archer;
    const float depth = pointed ? 0.083f : close ? 0.066f : 0.075f;
    const float peak = pointed ? 1.047f : 1.01f;
    const std::array<Section, 8> hoodShape{{{0.772f, 0.072f, 0.080f, -0.007f},
                                            {0.81f, 0.073f, 0.079f, -0.011f},
                                            {0.848f, depth, 0.063f, -0.014f},
                                            {0.908f, depth + 0.009f, 0.064f, -0.005f},
                                            {0.946f, 0.080f, 0.063f, -0.003f},
                                            {0.970f, 0.069f, 0.054f, -0.006f},
                                            {0.992f, 0.045f, 0.036f, -0.017f},
                                            {peak, 0.0004f, 0.0004f, pointed ? -0.07f : -0.022f}}};
    const auto cowl = [&](float u, float v, float roll) {
        const float z = 0.772f + (peak - 0.772f) * v;
        const auto row = profile(hoodShape, z);
        const float gap = (0.008f + 0.84f * ramp(0.799f, 0.867f, z)) * (1 - ramp(0.918f, 0.949f, z));
        const float t = gap + (kTurn - 2 * gap) * u;
        const float fall = 1 - ramp(0.81f, 0.956f, z);
        const float pleat = (0.001f + 0.0038f * fall) * std::sin(8 * t + 13 * v) * ramp(peak, 0.96f, z);
        const float r = pleat + roll;
        const Vec3 p(row.x + std::cos(t) * (row.depth + r), std::sin(t) * (row.width + r),
                     z + fall * (0.011f * std::sin(3 * t) - 0.020f * std::cos(t)));
        auto bind = finish(style == Outfit::Monk ? Hem : Coat, Spine);
        bind.second = Head;
        bind.blend = ramp(0.804f, 0.89f, z);
        return Sample{p, fabricUV(style == Outfit::Monk ? Hem : Coat, mirror(4 * u), v), bind};
    };
    patch(48, 28, false, [&](float u, float v) { return cowl(u, v, 0); });
    for (float side : {0.0f, 1.0f}) {
        patch(4, 24, false, [&](float u, float v) {
            auto sample =
                cowl(0.022f * (u - 0.5f) + (side ? 0.989f : 0.011f), v * (0.949f - 0.772f) / (peak - 0.772f),
                     0.0006f + 0.0016f * std::sin(kTurn * u * 0.5f));
            sample.uv = fabricUV(style == Outfit::Cleric ? Linen : Hem, u, v);
            return sample;
        });
    }
    // Several soft folds collect at the throat, where the hood closes.
    patch(48, 12, true, [&](float u, float v) {
        const float a = kTurn * u, c = std::cos(a), s = std::sin(a);
        const float r = 0.078f - 0.023f * v + 0.0034f * std::sin(15 * v + 1.4f * s + 0.86f * std::sin(3 * a));
        const Vec3 p(r * c - 0.004f, (r + 0.012f) * s,
                     0.788f + 0.056f * v - 0.037f * std::max(0.f, c) + 0.012f * s);
        const Cloth fabric = style == Outfit::Cleric ? Linen : Hem;
        return Sample{
            p, fabricUV(fabric, mirror(4 * u), v), {Spine, Head, ramp(0.797f, 0.886f, p.z), 0.83f, 0}};
    });
    if (style == Outfit::Thief) {
        patch(24, 10, false, [&](float u, float v) {
            const float t = (u - 0.5f) * 2.26f;
            const float fold = 0.002f * std::sin(17 * v + 2 * t);
            const Vec3 p((0.055f + fold) * std::cos(t) + 0.012f + 0.008f * v, 0.061f * std::sin(t),
                         0.806f + 0.088f * v - 0.009f * t * t);
            return Sample{p, fabricUV(Hem, u, v), finish(Hem, Head)};
        });
    }
}

void helmet() {
    const bool brim = style == Outfit::Guard;
    const bool royal = style == Outfit::Titan || style == Outfit::Knight;
    const bool merchant = style == Outfit::Merchant;
    const float height = merchant ? 0.075f : royal ? 0.086f : 0.074f;
    const auto crown = [&](float t, float v, float rim, Cloth material) {
        const float a = 0.249f * kTurn * v;
        const float c = std::cos(t), s = std::sin(t);
        const float flare = merchant ? 0.021f * std::sin(0.5f * kTurn * v) : 0;
        const float r = std::cos(a) * (1 + 0.024f * std::cos(8 * t) * v);
        const float back = (merchant || brim ? 0.01f : 0.041f) * ramp(0.51f, -0.33f, c);
        const float drape = merchant ? 0.011f * s * std::sin(a) * r : 0;
        const Vec3 p((0.069f * r + flare + rim) * c - 0.002f,
                     (0.055f * r + flare + rim) * s + (merchant ? 0.019f * v : 0),
                     0.934f + height * std::sin(a) - back * r * r + drape);
        return Sample{p, fabricUV(material, mirror(4 * t / kTurn), v), finish(material, Head)};
    };
    patch(40, 12, true, [&](float u, float v) { return crown(u * kTurn, v, 0, merchant ? Coat : Steel); });
    patch(40, 5, true, [&](float u, float v) {
        return crown(kTurn * u, 0.117f * v, 0.003f + 0.001f * std::sin(v * kTurn * 0.5f),
                     merchant ? Leather
                     : royal  ? Brass
                              : Dark);
    });
    // Roll a padded brim inward to the temples and behind the ears.
    patch(40, 4, true, [&](float u, float v) {
        auto p = crown(kTurn * u, 0, 0.0032f - 0.024f * (1 - v), Dark);
        p.at.z -= 0.003f * std::sin(0.5f * kTurn * v);
        return p;
    });
    for (int j = 0; j < 12; ++j) {
        const auto p = crown(j * kTurn / 12, 0.052f, 0.004f, Brass).at;
        oval(Brass, Head, p, Vec3(0.0026f), 6);
    }
    if (brim) {
        patch(40, 5, true, [&](float u, float v) {
            auto hat = crown(kTurn * u, 0.08f, 0.034f * (1 - v), Steel);
            hat.at.z -= 0.012f * (1 - v);
            return hat;
        });
    }
    if (royal || style == Outfit::Dwarf) {
        for (float s : {-1.f, 1.f}) {
            patch(12, 10, false, [&](float u, float v) {
                const float angle = s * 1.29f + 0.74f * (u - 0.5f);
                const float arch = 0.042f + 0.0145f * v + 0.005f * std::sin(0.5f * kTurn * v);
                const auto p = Vec3((0.050f + 0.017f * v) * std::cos(angle), arch * std::sin(angle),
                                    0.854f + 0.077f * v + 0.046f * (u - 0.5f) * (u - 0.5f) * (1 - v));
                return Sample{p, fabricUV(Steel, u, v), finish(Steel, Head)};
            });
        }
        // A tapered nasal guard turns in at the brow. The raised centre
        // and rolled sides catch the light independently of the cheekplates.
        patch(12, 9, true, [&](float u, float v) {
            const float t = kTurn * u;
            const float width = 0.0047f + 0.0046f * v * v;
            const Vec3 p(0.074f - 0.006f * v + 0.0026f * std::cos(t), width * std::sin(t),
                         0.891f + 0.053f * v + 0.0025f * std::abs(std::sin(t)) * (1 - v));
            return Sample{p, fabricUV(Steel, u, v), finish(Steel, Head)};
        });
        oval(Brass, Head, {0.071f, 0, 0.94f}, Vec3(0.0031f), 8);
        if (royal) {
            patch(12, 16, true, [&](float u, float v) {
                const float a = kTurn * (0.485f - 0.46f * v);
                const float b = kTurn * u;
                const float r = 0.077f + 0.013f * std::cos(b);
                const Vec3 p(-0.003f + 0.79f * r * std::cos(a), 0.008f * std::sin(b),
                             0.92f + (r + 0.023f) * std::sin(a));
                return Sample{p, fabricUV(Brass, u, v), finish(Brass, Head)};
            });
        }
    }
}

bool pauldron(float side) const {
    switch (style) {
    case Outfit::Barbarian:
    case Outfit::Archer:
        return side > 0;
    case Outfit::Guard:
    case Outfit::Leather:
    case Outfit::Knight:
    case Outfit::Chain:
    case Outfit::Dwarf:
    case Outfit::Titan:
        return true;
    default:
        return false;
    }
}

bool plate() const {
    return style == Outfit::Knight || style == Outfit::Titan || style == Outfit::Guard ||
           style == Outfit::Dwarf;
}

void armour() {
    const bool mail = style == Outfit::Chain;
    const bool hide = style == Outfit::Leather || style == Outfit::Barbarian || style == Outfit::Archer;
    const auto metal = hide ? Leather : mail ? Mail : Steel;
    const bool big = style == Outfit::Titan || style == Outfit::Knight;
    const auto cuirass = [&](float t, float v, float extra) {
        const float c = std::cos(t), s = std::sin(t);
        const float yoke = 0.799f - 0.019f * c * c;
        const float flute = big ? 0.003f * std::cos(12 * t) * std::sin(0.5f * kTurn * v) : 0;
        const float depth = 0.007f + flute + extra + (big ? 0.012f : 0.004f) * ridge((v - 0.61f) / 0.31f);
        auto p = chest(t, 0.565f + v * (yoke - 0.565f), depth);
        p.x += 0.009f * c * ridge(s / 0.24f) * v;
        return p;
    };
    if (style != Outfit::Barbarian && style != Outfit::Archer) {
        panel(
            metal, 48, 20, [&](float u, float v) { return cuirass(kTurn * u, v, 0); }, false, mail ? 4.f : 1.f,
            mail ? 12 : 6, true);
        for (int j = 0; j < (big ? 4 : 2); ++j) {
            panel(
                j == 0 && rank ? Brass
                : hide         ? Dark
                               : Steel,
                40, 3,
                [&](float u, float v) {
                    return cuirass(kTurn * u, 0.08f * j + 0.045f * v, 0.0037f * (1 - v) + 0.0007f);
                },
                false, 1, 4, true);
        }
        panel(
            big ? Brass : Leather, 48, 3,
            [&](float u, float v) { return cuirass(kTurn * u, 0.957f + 0.043f * v, 0.002f); }, false, 1, 4,
            true);
        if (plate()) {
            // Seat the throat defence on the same top edge as the breastplate.
            // The upper rim follows the neck and the lower rings slide under
            // it when the head turns.
            const auto gorget = [&](float u, float v, float rim) {
                const float t = kTurn * (u - .5f), c = std::cos(t), s = std::sin(t);
                const auto foot = cuirass(t, 0.99f, 0.0013f);
                const auto throat = neckSkin(t, .831f - .009f * c) + Vec3(c, s, 0) * .005f;
                const float turn = 0.0024f * std::sin(0.5f * kTurn * v);
                const float roll = 0.0021f * ridge((v - 0.52f) / 0.11f);
                return glm::mix(foot, throat, v) + Vec3(c, s, 0) * (roll + rim - turn);
            };
            panel(Steel, 40, 10, [&](float u, float v) { return gorget(u, v, 0); }, false, 0.45f, 4, true);
            panel(
                rank ? Brass : Dark, 40, 3,
                [&](float u, float v) {
                    // Roll the last row inward over the exposed thickness.
                    const float edge = .916f + .084f * std::min(1.f, v * 1.5f);
                    return gorget(u, edge, .0014f - .007f * ramp(.7f, 1.f, v));
                },
                false, 0.26f, 4, true);
        }
        if (big) {
            // The rolled edges of two flutes converge into the waist.
            for (float s : {-1.f, 1.f}) {
                panel(Brass, 3, 22, [&](float u, float v) {
                    const float t = s * (0.045f + 0.52f * v * v) + 0.021f * (u - 0.5f);
                    return cuirass(t, 0.297f + 0.681f * v, 0.0024f);
                });
            }
        }
        for (float s : {-1.f, 1.f}) {
            for (int j = 0; j < 4; ++j)
                oval(Brass, Spine, cuirass(s * 0.80f, 0.27f + j * 0.17f, 0.002f), Vec3(0.0033f), 8);
        }
    }
    for (float side : {-1.0f, 1.0f}) {
        if (!pauldron(side))
            continue;
        const auto arm = side > 0 ? LeftArm : RightArm;
        const int count = big ? 3 : style == Outfit::Archer ? 1 : 2;
        for (int j = 0; j < count; ++j) {
            const auto scale = [&](float u, float v, Cloth layer, float edge) {
                const float a = kTurn * u;
                const float spread = big ? 0.052f : 0.043f;
                const float r = 0.97f + 0.052f * j + edge - 0.82f * v * v * v;
                const float z = 0.721f - 0.022f * j + 0.075f * v - 0.009f * side * std::sin(a) * (1 - v);
                const float y = side * (0.111f - 0.057f * v * v * v) + spread * std::sin(a) * r;
                const Vec3 p(.056f * std::cos(a) * r, y, z - shoulderDrop(y));
                auto bind = finish(layer, arm);
                bind.second = Spine;
                bind.blend = ramp(0.703f, 0.801f, z);
                return Sample{p, fabricUV(layer, mirror(2 * u), v), bind};
            };
            patch(24, 10, true, [&](float u, float v) { return scale(u, v, metal, 0); });
            patch(24, 2, true,
                  [&](float u, float v) { return scale(u, 0.058f * v, big || rank ? Brass : Dark, 0.017f); });
        }
    }
}

void ornaments() {
    if (style == Outfit::Merchant || style == Outfit::Noble || style == Outfit::Monk) {
        const int beads = style == Outfit::Monk ? 23 : 15;
        const auto chain = [&](float t) { return chest(0.93f * t, 0.685f + 0.11f * t * t, 0.013f); };
        panel(style == Outfit::Monk ? Leather : Brass, 40, 3, [&](float u, float v) {
            return chain(2 * u - 1) + Vec3(0.0011f * std::sin(kTurn * 0.5f * v), 0, 0.0033f * (v - 0.5f));
        });
        for (int j = 0; j < beads; ++j) {
            const float t = 2.0f * j / (beads - 1) - 1;
            const auto p = chain(t);
            oval(style == Outfit::Monk ? Wood : Brass, Spine, p, Vec3(0.0059f), 8);
            if (j == beads / 2)
                oval(style == Outfit::Noble ? Coat : Brass, Spine, p + Vec3(0.001f, 0, -0.012f),
                     Vec3(0.006f, 0.011f, 0.014f), 10);
        }
    }
    if (style == Outfit::Worker) {
        panel(
            Leather, 24, 24,
            [&](float u, float v) {
                const float t = (2 * u - 1) * (0.99f - 0.47f * v);
                return chest(t, 0.545f + v * 0.197f, 0.005f);
            },
            false, 3);
        for (float side : {-1.0f, 1.0f}) {
            panel(Leather, 5, 12, [&](float u, float v) {
                return chest(side * (0.39f + 0.54f * v) + 0.17f * (u - 0.5f), 0.738f + 0.069f * v, 0.0058f);
            });
            oval(Brass, Spine, chest(0.39f * side, 0.737f, 0.007f), Vec3(0.0038f), 8);
        }
    }
    if (style == Outfit::Cleric) {
        for (float side : {-1.f, 1.f}) {
            const auto stole = [&](float u, float v, float lift) {
                const float t = side * (0.41f + 0.20f * v) + 0.30f * (u - 0.5f);
                return chest(t, 0.549f + 0.257f * v, 0.0047f + lift);
            };
            panel(Hem, 8, 24, [&](float u, float v) { return stole(u, v, 0); });
            for (float edge : {0.067f, 0.933f}) {
                panel(Brass, 2, 24,
                      [&](float u, float v) { return stole(edge + 0.043f * (u - 0.5f), v, 0.0013f); });
            }
        }
    }
    if (style == Outfit::Thief) {
        const Vec3 a(0.056f, -0.087f, 0.507f), b(0.016f, -0.112f, 0.409f);
        const auto axis = glm::normalize(a - b);
        shaft(Dark, Pelvis, b, a, 0.004f, 0.014f);
        shaft(Brass, Pelvis, a - axis * 0.013f, a, 0.015f, 0.015f);
        shaft(Leather, Pelvis, a, a + axis * 0.056f, 0.007f, 0.0075f);
        oval(Brass, Pelvis, a + axis * 0.056f, Vec3(0.009f), 8);
    }
    // Brass keepers repeat the rank stripes bound into the hem.
    for (u32 j = 0; j < rank; ++j) {
        const float a = 0.59f + 0.15f * j;
        panel(Brass, 5, 6, [&](float u, float v) {
            const float t = a + 0.055f * u;
            return Vec3((0.088f - 0.006f * v) * std::cos(t), (0.11f - 0.007f * v) * std::sin(t),
                        0.526f + 0.031f * v);
        });
    }
}

void equip() {
    if (style == Outfit::Resident)
        return;
    if (cowled())
        hood();
    else if (hasHeadwear(style))
        helmet();
    if (pauldron(1))
        armour();
    ornaments();
    weapon();
    if (style == Outfit::Dwarf) {
        // Shorter stature is set on the rig. Widen the frame, preserving
        // actual surface directions under the non-uniform scale.
        auto& mesh = actor.surface;
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            const Vec3 scale(1.09f, 1.22f, 1);
            mesh.positions[i] *= scale;
            mesh.normals[i] = glm::normalize(mesh.normals[i] / scale);
        }
    }
}
