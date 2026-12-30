#include "mm6r/core/png.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/renderer.h"

#include <bgfx/bgfx.h>
#include <doctest/doctest.h>

#include <fstream>

#include "support/data_path.h"
#include "support/temp_dir.h"

using mm6r::render::cardInUse;
using mm6r::render::cardNumbered;
using mm6r::render::describe;
using mm6r::render::GraphicsApi;
using mm6r::render::graphicsApiNamed;
using mm6r::render::graphicsApisToTry;
using mm6r::render::GraphicsCard;
using mm6r::render::nameOf;
using mm6r::render::startedAmong;

#if defined(__APPLE__)
// Hosted runners need not have a GPU. On a Mac, exercise the actual SDL
// layer, scene target, copy shader and readback without installing the game.
TEST_CASE("Metal: render and read back a frame" *
          doctest::skip(mm6r::test::environment("MM6R_TEST_METAL") != "1")) {
    using mm6r::render::Renderer;
    auto platform = mm6r::platform::Platform::create();
    REQUIRE(platform.ok());
    auto window = mm6r::platform::Window::create({.title = "mm6r", .size = {320, 180}, .hidden = true});
    REQUIRE(window.ok());
    auto renderer = Renderer::create(*window.value());
    REQUIRE(renderer.ok());
    CHECK(Renderer::backendName() == "Metal");
    const auto size = window.value()->pixelSize();
    Renderer::captureScene();
    std::optional<mm6r::core::Image> image;
    for (int i = 0; i < 12 && !image; ++i) {
        renderer.value()->clearFrame(0x2468acff);
        image = Renderer::takeScene();
    }
    REQUIRE(image.has_value());
    REQUIRE_FALSE(image->empty());
    CHECK(image->width() == static_cast<mm6r::u32>(size.x));
    CHECK(image->height() == static_cast<mm6r::u32>(size.y));
    const mm6r::core::Rgba8 expected{0x24, 0x68, 0xac, 0xff};
    CHECK(image->at(image->width() / 2, image->height() / 2) == expected);

    // Check the final window too. Empty bars must leave the whole image alone,
    // including when the previous frame did have bars.
    for (const auto inset : {mm6r::IVec2{1, 0}, mm6r::IVec2{0, 1}, mm6r::IVec2{0, 0}}) {
        const mm6r::test::TempDir temp;
        const auto path = temp.path() / "window.png";
        renderer.value()->setGameRect(inset, size - 2 * inset);
        renderer.value()->beginFrame(0x2468acff);
        Renderer::captureFrame(path);
        Renderer::endFrame();
        for (int i = 0; i < 12 && !Renderer::frameCaptured(); ++i) {
            renderer.value()->clearFrame(0x2468acff);
        }
        REQUIRE(Renderer::frameCaptured());
        mm6r::core::Image reference(image->width(), image->height());
        for (mm6r::u32 y = 0; y < reference.height(); ++y) {
            for (mm6r::u32 x = 0; x < reference.width(); ++x) {
                const bool side = inset.x && (x == 0 || x + 1 == reference.width());
                const bool end = inset.y && (y == 0 || y + 1 == reference.height());
                reference.at(x, y) = side || end ? mm6r::core::Rgba8{0, 0, 0, 255} : expected;
            }
        }
        const auto png = mm6r::core::encodePng(reference);
        std::ifstream file(path, std::ios::binary);
        REQUIRE(file.is_open());
        std::vector<std::byte> bytes(png.size());
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        REQUIRE(file.good());
        CHECK(file.peek() == std::char_traits<char>::eof());
        CHECK(bytes == png);
    }

    // The world pass goes into the image seen by the UI. Exercise two
    // target sizes and a plain frame afterwards without a map.
    for (int pass = 0; pass < 3; ++pass) {
        const mm6r::IVec2 target = pass == 0 ? size : mm6r::IVec2(237, 131);
        renderer.value()->setGameRect({0, 0}, target);
        image.reset();
        Renderer::captureScene();
        for (int i = 0; i < 12 && !image; ++i) {
            renderer.value()->beginFrame(0x2468acff);
            if (pass < 2) {
                REQUIRE(Renderer::enhanceWorld(mm6r::render::Camera{}, pass == 0));
            }
            Renderer::endFrame();
            image = Renderer::takeScene();
        }
        REQUIRE(image.has_value());
        REQUIRE(image->width() == static_cast<mm6r::u32>(target.x));
        REQUIRE(image->height() == static_cast<mm6r::u32>(target.y));
        const auto centre = image->at(image->width() / 2, image->height() / 2);
        if (pass < 2) {
            CHECK(centre.a == 255);
            CHECK(centre.r < centre.g);
            CHECK(centre.g < centre.b);
            CHECK_FALSE(centre == expected);
        } else {
            CHECK(centre == expected);
        }
    }

    // Leave a readback and a room's geometry upload outstanding. The
    // window can close after loading the room but before its first draw.
    Renderer::captureScene();
    renderer.value()->clearFrame(0x2468acff);
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
    const float triangle[] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    const auto vertices = bgfx::createDynamicVertexBuffer(bgfx::copy(triangle, sizeof(triangle)), layout);
    REQUIRE(bgfx::isValid(vertices));
    bgfx::destroy(vertices);
    renderer.value().reset();
    CHECK_FALSE(Renderer::takeScene().has_value());
}
#endif

TEST_CASE("graphics API: named by --renderer") {
    CHECK(graphicsApiNamed("d3d12") == GraphicsApi::Direct3D12);
    CHECK(graphicsApiNamed("d3d11") == GraphicsApi::Direct3D11);
    CHECK(graphicsApiNamed("vulkan") == GraphicsApi::Vulkan);
    CHECK(graphicsApiNamed("opengl") == GraphicsApi::OpenGL);
    CHECK(graphicsApiNamed("metal") == GraphicsApi::Metal);
    CHECK(graphicsApiNamed("auto") == GraphicsApi::Any);
    CHECK_FALSE(graphicsApiNamed("directx").has_value());
    CHECK_FALSE(graphicsApiNamed("").has_value());
}

TEST_CASE("graphics API: the one asked alone, or the platform's from the best") {
    CHECK(graphicsApisToTry(GraphicsApi::OpenGL) == std::vector{GraphicsApi::OpenGL});
    const auto any = graphicsApisToTry(GraphicsApi::Any);
    REQUIRE(!any.empty());
#if defined(_WIN32)
    CHECK(any == std::vector{GraphicsApi::Direct3D12, GraphicsApi::Direct3D11, GraphicsApi::Vulkan,
                             GraphicsApi::OpenGL});
#elif defined(__APPLE__)
    CHECK(any == std::vector{GraphicsApi::Metal});
#else
    CHECK(any == std::vector{GraphicsApi::Vulkan, GraphicsApi::OpenGL});
#endif
    CHECK(nameOf(GraphicsApi::Direct3D11) == "Direct3D 11");
}

TEST_CASE("graphics card: a line of the log") {
    CHECK(describe({.name = "Card A",
                    .vendor = 0x10de,
                    .device = 0x2c19,
                    .memoryMb = 16003,
                    .driver = "32.0.1.2"}) == "Card A (10de:2c19), 16003 MB, driver 32.0.1.2");
    CHECK(describe({.name = "Card B", .vendor = 0x1002, .device = 0x13c0, .memoryMb = 2019, .driver = ""}) ==
          "Card B (1002:13c0), 2019 MB");
}

TEST_CASE("graphics card: the one in use, by its numbers or, with no device's (OpenGL), its maker's") {
    const std::vector<GraphicsCard> cards{
        {.name = "Card A", .vendor = 0x10de, .device = 0x2c19, .memoryMb = 1, .driver = ""},
        {.name = "Card B", .vendor = 0x1002, .device = 0x13c0, .memoryMb = 1, .driver = ""},
    };
    CHECK(cardInUse(0x1002, 0x13c0, cards) == "Card B (1002:13c0)");
    CHECK(cardInUse(0x10de, 0, cards) == "Card A (10de)");
    CHECK(cardInUse(0x8086, 0x1234, cards) == "8086:1234");
    CHECK(cardInUse(0x8086, 0, cards) == "8086");
    CHECK(cardInUse(0x10de, 0, {}) == "10de");
}

TEST_CASE("graphics API: the one bgfx started, when it went down its own list, among those left to try") {
    const std::vector<GraphicsApi> windows{GraphicsApi::Direct3D12, GraphicsApi::Direct3D11,
                                           GraphicsApi::Vulkan, GraphicsApi::OpenGL};
    CHECK(startedAmong(windows, 0, GraphicsApi::Direct3D12) == 0);
    // Direct3D 12 asked, Direct3D 11 started: Direct3D 12 does not start.
    CHECK(startedAmong(windows, 0, GraphicsApi::Direct3D11) == 1);
    CHECK(startedAmong(windows, 1, GraphicsApi::OpenGL) == 3);
    // One tried already, or none of the list.
    CHECK_FALSE(startedAmong(windows, 1, GraphicsApi::Direct3D12).has_value());
    CHECK_FALSE(startedAmong(windows, 0, GraphicsApi::Metal).has_value());
    // --renderer=opengl: OpenGL alone.
    CHECK_FALSE(startedAmong({GraphicsApi::OpenGL}, 0, GraphicsApi::Direct3D11).has_value());
}

TEST_CASE("graphics card: the one of --card=N, by its number in the log's list from 1") {
    const std::vector<GraphicsCard> cards{
        {.name = "Card A", .vendor = 0x10de, .device = 0x2c19, .memoryMb = 1, .driver = ""},
        {.name = "Card B", .vendor = 0x1002, .device = 0x13c0, .memoryMb = 1, .driver = ""},
    };
    REQUIRE(cardNumbered("2", cards).has_value());
    CHECK(cardNumbered("2", cards)->name == "Card B");
    CHECK(cardNumbered("1", cards)->device == 0x2c19);
    CHECK_FALSE(cardNumbered("0", cards).has_value());
    CHECK_FALSE(cardNumbered("3", cards).has_value());
    CHECK_FALSE(cardNumbered("1x", cards).has_value());
    CHECK_FALSE(cardNumbered("", cards).has_value());
    CHECK_FALSE(cardNumbered("1", {}).has_value());
}
