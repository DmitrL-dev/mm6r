#include "mm6r/assets/detail_map.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>

TEST_CASE("Detail map: repeatable relief with balanced slopes and no border seam") {
    const auto image = mm6r::assets::detailMap();
    REQUIRE(image.width() >= 128);
    REQUIRE(image.height() == image.width());
    CHECK(image.pixels() == mm6r::assets::detailMap().pixels());
    double inside = 0, seam = 0;
    std::array<double, 4> sum{}, square{};
    for (mm6r::u32 y = 0; y < image.height(); ++y) {
        for (mm6r::u32 x = 0; x < image.width(); ++x) {
            const auto p = image.at(x, y);
            const std::array<int, 4> values{p.r, p.g, p.b, p.a};
            for (std::size_t i = 0; i < 4; ++i) {
                sum[i] += values[i];
                square[i] += values[i] * values[i];
            }
            (x == 0 ? seam : inside) += std::abs(p.b - image.at(x == 0 ? image.width() - 1 : x - 1, y).b);
            (y == 0 ? seam : inside) += std::abs(p.b - image.at(x, y == 0 ? image.height() - 1 : y - 1).b);
        }
    }
    for (std::size_t i = 0; i < 4; ++i) {
        const auto count = static_cast<double>(image.pixels().size());
        const double mean = sum[i] / count;
        if (i < 2) {
            CHECK(std::abs(mean - 128) < 2);
        }
        CHECK(square[i] / count - mean * mean > 80);
    }
    CHECK(seam * (image.width() - 1) < inside * 1.4);
}
