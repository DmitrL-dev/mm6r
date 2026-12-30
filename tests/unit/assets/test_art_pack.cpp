#include "mm6r/assets/art_pack.h"
#include "mm6r/core/png.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <numbers>
#include <system_error>

#include "support/temp_dir.h"

using mm6r::assets::Resolver;
using mm6r::core::encodePng;
using mm6r::core::Image;

TEST_CASE("ArtPack: the decorations' models of its manifest, by name in any case") {
    const auto pack = mm6r::assets::ArtPack::parse(
        R"({"name": "test", "entries": {
              "decor/Shp": {"model": "models/decor/shp/model.glb", "yaw": 90, "height": 600},
              "decor/tree07": {"model": "models/decor/tree07/model.glb"},
              "tex/wtrtyl": {"albedo": "textures/wtrtyl.png"}}})",
        "pack");
    REQUIRE(pack.ok());
    const auto* ship = pack.value().decoration("SHP");
    REQUIRE(ship != nullptr);
    CHECK(ship->file == std::filesystem::path("pack") / "models/decor/shp/model.glb");
    CHECK(ship->yaw == doctest::Approx(std::numbers::pi / 2.0));
    CHECK(ship->height == 600.0f);
    const auto* tree = pack.value().decoration("tree07");
    REQUIRE(tree != nullptr);
    CHECK(tree->yaw == 0.0f);
    CHECK_FALSE(tree->height.has_value());
    CHECK(pack.value().decoration("wtrtyl") == nullptr);
    REQUIRE(pack.value().texture("WTRTYL") != nullptr);
    CHECK(*pack.value().texture("WTRTYL") == std::filesystem::path("pack") / "textures/wtrtyl.png");
    CHECK(pack.value().sprite("shp2") == nullptr);
    CHECK_FALSE(pack.value().empty());
    CHECK_FALSE(mm6r::assets::ArtPack::parse("[1, 2]", "pack").ok());
}

TEST_CASE("ArtPack: the pictures standing for sprites, by name in any case") {
    const auto pack = mm6r::assets::ArtPack::parse(
        R"({"entries": {"sprite/SHP2": {"picture": "sprites/shp2.png"}, "sprite/shp3": {}}})", "pack");
    REQUIRE(pack.ok());
    const auto* side = pack.value().sprite("shp2");
    REQUIRE(side != nullptr);
    CHECK(*side == std::filesystem::path("pack") / "sprites/shp2.png");
    CHECK(pack.value().sprite("shp3") == nullptr);
    CHECK(pack.value().decoration("shp2") == nullptr);
    CHECK_FALSE(pack.value().empty());
}

TEST_CASE("ArtPack: none where no manifest is") {
    const mm6r::test::TempDir dir;
    const auto none = mm6r::assets::ArtPack::open(dir.path());
    REQUIRE(none.ok());
    CHECK(none.value().empty());
    {
        std::ofstream out(dir.path() / "manifest.json");
        out << R"({"entries": {"decor/shp": {"model": "ship.glb"}}})";
    }
    const auto one = mm6r::assets::ArtPack::open(dir.path());
    REQUIRE(one.ok());
    CHECK(one.value().decoration("shp") != nullptr);
}

TEST_CASE("Resolver: the last usable entry wins per key, with the root pack last to try") {
    const mm6r::test::TempDir dir;
    REQUIRE(Resolver::open(dir.path()).empty());
    dir.write("manifest.json", R"({"entries":{"sprite/base":{"picture":"one.png"},
                                             "sprite/light":{"picture":"one.png"}}})");
    dir.write("one.png", encodePng(Image(1, 1)));
    const auto base = Resolver::open(dir.path()).sprite("LIGHT");
    REQUIRE(base);
    CHECK(base->width() == 1);

    // Create these out of order. The broken picture only shadows its own key.
    dir.write("packs/30-bad/manifest.json", "{");
    dir.write("packs/20-new/manifest.json", R"({"entries":{"sprite/light":{"picture":"new.png"},
                                                         "sprite/stone":{"picture":"bad.png"},
                                                         "decor/lamp":{"model":"bad.glb","yaw":90}}})");
    dir.write("packs/20-new/new.png", encodePng(Image(3, 1)));
    dir.write("packs/20-new/bad.png", "broken");
    dir.write("packs/20-new/bad.glb", "broken");
    dir.write("packs/10-old/manifest.json", R"({"entries":{"sprite/LIGHT":{"picture":"old.png"},
                                                         "sprite/stone":{"picture":"old.png"},
                                                         "decor/lamp":{"model":"ok.glb","height":42}}})");
    dir.write("packs/10-old/old.png", encodePng(Image(2, 1)));
    dir.write("packs/10-old/ok.glb", "test");
    const auto packs = Resolver::open(dir.path());
    const auto light = packs.sprite("Light");
    const auto stone = packs.sprite("stone");
    REQUIRE(light);
    REQUIRE(stone);
    CHECK(light->width() == 3);
    CHECK(stone->width() == 2);
    CHECK(packs.sprite("base").has_value());
    CHECK_FALSE(packs.sprite("absent"));
    int tried = 0;
    const auto* lamp = packs.decoration("Lamp", [&](const auto& path) {
        ++tried;
        return path.filename() == "ok.glb";
    });
    REQUIRE(lamp);
    CHECK(tried == 2);
    CHECK(lamp->height == 42.0f);
    CHECK(lamp->yaw == 0.0f);
    CHECK(packs.decoration("lamp", [](const auto&) { return false; }) == nullptr);
}

TEST_CASE("Resolver: only uniform integer multiples of the original texture fit") {
    const mm6r::test::TempDir dir;
    dir.write("manifest.json", R"({"entries":{"tex/block":{"albedo":"base.png"}}})");
    dir.write("base.png", encodePng(Image(8, 4)));
    dir.write("packs/1/manifest.json", R"({"entries":{"tex/block":{"albedo":"wide.png"}}})");
    dir.write("packs/1/wide.png", encodePng(Image(12, 4)));
    dir.write("packs/2/manifest.json", R"({"entries":{"tex/block":{"albedo":"missing.png"}}})");
    const auto packs = Resolver::open(dir.path());
    const auto fit = packs.texture("BLOCK", 4, 2);
    REQUIRE(fit);
    CHECK(fit->width() == 8);
    CHECK(packs.texture("block", 8, 4).has_value());
    CHECK_FALSE(packs.texture("block", 6, 3));
    CHECK_FALSE(packs.texture("block", 16, 8));
    CHECK_FALSE(packs.texture("block", 0, 0));
}

TEST_CASE("ArtPack: reject invalid entries and paths outside the pack") {
    using mm6r::assets::ArtPack;
    CHECK_FALSE(ArtPack::parse(R"({"entries":[]})", "pack").ok());
    for (const auto* path : {"../outside.png", "/outside.png", R"(..\\outside.png)", "C:/outside.png"}) {
        const auto json = std::string(R"({"entries":{"tex/t":{"albedo":")") + path + R"("}}})";
        const auto pack = ArtPack::parse(json, "pack");
        CHECK((!pack || pack.value().empty()));
    }
    const mm6r::test::TempDir dir;
    dir.write("outside/x.png", encodePng(Image(1, 1)));
    dir.write("art/manifest.json", R"({"entries":{"tex/t":{"albedo":"link/x.png"}}})");
    std::error_code ec;
    std::filesystem::create_directory_symlink(dir.path() / "outside", dir.path() / "art/link", ec);
    if (!ec) {
        CHECK_FALSE(Resolver::open(dir.path() / "art").texture("t", 1, 1));
    }
}
