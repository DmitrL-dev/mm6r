#include "mm6r/app/ini_file.h"
#include "mm6r/app/places.h"
#include "mm6r/app/settings.h"
#include "mm6r/platform/window.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "support/temp_dir.h"

using mm6r::IVec2;
using mm6r::app::Binding;
using mm6r::app::IniFile;

namespace {

// The original's way: a key, its value, its comment lines below it.
constexpr const char* kOriginal = "[Settings]\r\n"
                                  "PlayMP3=1\r\n"
                                  " ; Play music from files.\r\n"
                                  "\r\n"
                                  "QuickSavesKey=122\r\n"
                                  " ; Quick Save key code.\r\n";

std::string shipped() {
    const auto file = std::filesystem::path(MM6R_UI_DIR) / "mm6r.ini";
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Whether two bindings hold the same keys and buttons in the same order.
bool same(const Binding& a, const Binding& b) {
    if (a.inputs.size() != b.inputs.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.inputs.size(); ++i) {
        if (a.inputs[i].key != b.inputs[i].key || a.inputs[i].button != b.inputs[i].button) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST_CASE("Old key bindings take priority over newly shipped journal and weather defaults") {
    const auto defaults = IniFile::parse(shipped());
    const auto previous = IniFile::parse("[mm6r]\nInventoryPage=F3\nForward=L\n");
    const auto read = mm6r::app::readSettings(previous, defaults, "mm6.ini");
    REQUIRE(read.ok());
    CHECK(read.value().keys.forward.keyName() == "L");
    CHECK(read.value().keys.inventoryPage.keyName() == "F3");
    CHECK(read.value().keys.liveWeather.inputs.empty());
    CHECK(read.value().keys.localJournal.inputs.empty());
    const auto changed = IniFile::parse("[mm6r]\nLiveWeather=L\nLocalJournal=F3\n");
    const auto swapped = mm6r::app::readSettings(changed, defaults, "mm6.ini");
    REQUIRE(swapped.ok());
    CHECK(swapped.value().keys.liveWeather.keyName() == "L");
    CHECK(swapped.value().keys.localJournal.keyName() == "F3");
}

TEST_CASE("ini: the values of a section, whatever the case, the comments let be") {
    const auto ini = IniFile::parse(kOriginal);
    CHECK(ini.hasSection("settings"));
    CHECK_FALSE(ini.hasSection("mm6r"));
    CHECK(ini.get("Settings", "playmp3") == "1");
    CHECK(ini.get("Settings", "QuickSavesKey") == "122");
    CHECK_FALSE(ini.get("Settings", "Nope").has_value());
    CHECK_FALSE(ini.get("mm6r", "PlayMP3").has_value());
    const auto entries = ini.entries("Settings");
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].first == "PlayMP3");
    CHECK(IniFile::parse("[a]\nKey = some value \n").get("a", "key") == "some value");
}

TEST_CASE("ini: a value set changes its line only, a new one goes into its section") {
    auto ini = IniFile::parse(kOriginal);
    ini.set("Settings", "PlayMP3", "0");
    CHECK(ini.text() ==
          std::string(kOriginal).replace(std::string(kOriginal).find("PlayMP3=1"), 9, "PlayMP3=0"));
    ini.append("[mm6r]\nFullscreen=0\n ; A comment.\n");
    ini.set("mm6r", "Fullscreen", "1");
    ini.set("mm6r", "WindowWidth", "1600");
    ini.set("other", "Key", "x");
    const auto again = IniFile::parse(ini.text());
    CHECK(again.get("Settings", "QuickSavesKey") == "122");
    CHECK(again.get("mm6r", "Fullscreen") == "1");
    CHECK(again.get("mm6r", "WindowWidth") == "1600");
    CHECK(again.get("other", "Key") == "x");
    // The original's line ends kept.
    CHECK(ini.text().find("[mm6r]\r\n") != std::string::npos);
    CHECK(ini.text().find("\r\n\r\n[mm6r]") != std::string::npos);
    // A new file ends its lines as Windows does.
    IniFile none = IniFile::parse("");
    none.set("mm6r", "Fullscreen", "1");
    CHECK(none.text() == "[mm6r]\r\nFullscreen=1\r\n");
}

TEST_CASE("settings: as shipped, the window and every command's keys") {
    const auto defaults = IniFile::parse(shipped());
    REQUIRE(defaults.hasSection(mm6r::app::kSettingsSection));
    const auto read = mm6r::app::readSettings(IniFile::parse(""), defaults, "mm6.ini");
    REQUIRE(read);
    CHECK_FALSE(read.value().display.fullscreen);
    CHECK(read.value().display.window == IVec2(1280, 720));
    CHECK(read.value().musicVolume == 50);
    // The keys as shipped are the commands' own defaults.
    const mm6r::app::ControlKeys own;
    const auto& keys = read.value().keys;
    CHECK(same(keys.forward, own.forward));
    CHECK(same(keys.flyDown, own.flyDown));
    CHECK(same(keys.fullscreen, own.fullscreen));
    CHECK(same(keys.frameRate, own.frameRate));
    CHECK(same(keys.action, own.action));
    CHECK(keys.castNonCombat.inputs.empty());
    CHECK(same(keys.zoomIn, own.zoomIn));
    CHECK(same(keys.character4, own.character4));
}

TEST_CASE("settings: the player's file over the shipped, wrong ones refused") {
    const auto defaults = IniFile::parse(shipped());
    const auto read =
        mm6r::app::readSettings(IniFile::parse("[Settings]\nPlayMP3=1\n[mm6r]\nfullscreen=1\nWindowWidth="
                                               "1600\nForward=Up\nJump=\nmusicvolume=0\n"),
                                defaults, "mm6.ini");
    REQUIRE(read);
    CHECK(read.value().display.fullscreen);
    CHECK(read.value().display.window == IVec2(1600, 720));
    CHECK(read.value().musicVolume == 0);
    CHECK(same(read.value().keys.forward, Binding::ofKey(mm6r::platform::Key::Up)));
    CHECK(read.value().keys.jump.inputs.empty());
    CHECK(same(read.value().keys.back, mm6r::app::ControlKeys{}.back)); // left as shipped
    const auto refused = [&defaults](const char* text) {
        return !mm6r::app::readSettings(IniFile::parse(text), defaults, "mm6.ini");
    };
    CHECK(refused("[mm6r]\nFullscreen=yes\n"));
    CHECK(refused("[mm6r]\nWindowWidth=0\n"));
    CHECK(refused("[mm6r]\nMusicVolume=101\n"));
    CHECK(refused("[mm6r]\nMusicVolume=-1\n"));
    CHECK(refused("[mm6r]\nMusicVolume=half\n"));
    CHECK(refused("[mm6r]\nForward=Nope\n"));
    CHECK(refused("[mm6r]\nNoSuchCommand=A\n"));
    CHECK(refused("[mm6r]\nRest=Escape\n"));
}

TEST_CASE("settings: the window as left, written into the section") {
    auto file = IniFile::parse(kOriginal);
    mm6r::app::putDisplay(file, {.fullscreen = true, .maximized = false, .window = {1500, 900}});
    const auto read = mm6r::app::readSettings(file, IniFile::parse(shipped()), "mm6.ini");
    REQUIRE(read);
    CHECK(read.value().display.fullscreen);
    CHECK_FALSE(read.value().display.maximized);
    CHECK(read.value().display.window == IVec2(1500, 900));
    CHECK(file.get("Settings", "QuickSavesKey") == "122");
}

TEST_CASE("settings: the volumes and the mouse, as shipped and the player's") {
    const auto defaults = IniFile::parse(shipped());
    const auto own = mm6r::app::readSettings(IniFile::parse(""), defaults, "mm6.ini");
    REQUIRE(own);
    CHECK(own.value().soundVolume == 100);
    CHECK(own.value().voiceVolume == 100);
    CHECK(own.value().mouseSpeed == 100);
    CHECK_FALSE(own.value().invertMouse);
    CHECK(own.value().jumpFlies);
    const auto read = mm6r::app::readSettings(
        IniFile::parse("[mm6r]\nSoundVolume=30\nVoiceVolume=0\nMouseSpeed=250\nInvertMouse=1\nJumpFlies=0\n"),
        defaults, "mm6.ini");
    REQUIRE(read);
    CHECK(read.value().soundVolume == 30);
    CHECK(read.value().voiceVolume == 0);
    CHECK(read.value().mouseSpeed == 250);
    CHECK(read.value().invertMouse);
    CHECK_FALSE(read.value().jumpFlies);
    const auto refused = [&defaults](const char* text) {
        return !mm6r::app::readSettings(IniFile::parse(text), defaults, "mm6.ini");
    };
    CHECK(refused("[mm6r]\nSoundVolume=101\n"));
    CHECK(refused("[mm6r]\nMouseSpeed=9\n"));
    CHECK(refused("[mm6r]\nMouseSpeed=401\n"));
    CHECK(refused("[mm6r]\nInvertMouse=2\n"));
}

TEST_CASE("settings: all of them written into the section, read back the same") {
    const auto defaults = IniFile::parse(shipped());
    auto settings = mm6r::app::readSettings(IniFile::parse(""), defaults, "mm6.ini").value();
    CHECK(settings.models3D);
    CHECK(settings.modernGraphics);
    CHECK_FALSE(settings.sculptedHeads); // the player's choice
    settings.modernGraphics = false;
    settings.models3D = false;
    settings.sculptedHeads = true;
    settings.display = {.fullscreen = true, .maximized = true, .window = {1500, 900}};
    settings.musicVolume = 20;
    settings.soundVolume = 40;
    settings.voiceVolume = 60;
    settings.mouseSpeed = 150;
    settings.invertMouse = true;
    settings.jumpFlies = false;
    settings.keys.jump = Binding::ofKeys({mm6r::platform::Key::X, mm6r::platform::Key::RightShift});
    settings.keys.fullscreen = Binding::ofKey(mm6r::platform::Key::F10);
    settings.keys.trigger = {};
    auto file = IniFile::parse(kOriginal);
    mm6r::app::putSettings(file, settings);
    CHECK(file.get("Settings", "QuickSavesKey") == "122");
    CHECK(file.get("mm6r", "Jump") == "X, RightShift");
    CHECK(file.get("mm6r", "FullscreenKey") == "F10");
    CHECK(file.get("mm6r", "Trigger") == "");
    CHECK_FALSE(file.get("mm6r", "Action").has_value()); // the left button's, set nowhere
    const auto again = mm6r::app::readSettings(file, defaults, "mm6.ini");
    REQUIRE(again);
    CHECK(again.value().display.maximized);
    CHECK_FALSE(again.value().models3D);
    CHECK_FALSE(again.value().modernGraphics);
    CHECK(again.value().sculptedHeads);
    CHECK(again.value().display.window == IVec2(1500, 900));
    CHECK(again.value().musicVolume == 20);
    CHECK(again.value().soundVolume == 40);
    CHECK(again.value().voiceVolume == 60);
    CHECK(again.value().mouseSpeed == 150);
    CHECK(again.value().invertMouse);
    CHECK_FALSE(again.value().jumpFlies);
    CHECK(same(again.value().keys.jump, settings.keys.jump));
    CHECK(same(again.value().keys.fullscreen, settings.keys.fullscreen));
    CHECK(again.value().keys.trigger.inputs.empty());
    CHECK(same(again.value().keys.forward, settings.keys.forward));
}

TEST_CASE("places: shipped beside the game, else the source tree's") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-places-test";
    std::filesystem::remove_all(root);
    const auto game = root / "MM6";
    std::filesystem::create_directories(game / "DATA");
    std::ofstream(game / "DATA" / "ICONS.LOD") << "x";
    const auto tree = root / "tree";
    // Built: the tree's files, written beside the program.
    auto own = mm6r::app::ownFilesFor(game, tree);
    CHECK(own.rules == tree / "rules");
    CHECK(own.ui == tree / "ui");
    CHECK(own.written == game);
    // Shipped: the folder mm6r beside the program.
    std::filesystem::create_directories(game / "mm6r" / "rules");
    std::ofstream(game / "mm6r" / "rules" / "mm6.json") << "{}";
    own = mm6r::app::ownFilesFor(game, tree);
    CHECK(own.rules == game / "mm6r" / "rules");
    CHECK(own.lang == game / "mm6r" / "lang");
    CHECK(own.written == game / "mm6r");
    // The game's folder: the argument, the variable, the program's own.
    CHECK(mm6r::app::holdsGame(game));
    CHECK_FALSE(mm6r::app::holdsGame(tree));
    CHECK(mm6r::app::gameFolder(root / "a", root / "b", game) == root / "a");
    CHECK(mm6r::app::gameFolder(std::nullopt, root / "b", game) == root / "b");
    CHECK(mm6r::app::gameFolder(std::nullopt, std::nullopt, game) == game);
    CHECK_FALSE(mm6r::app::gameFolder(std::nullopt, std::nullopt, tree).has_value());
    // Given with a separator at the end, it comes without it.
    CHECK(mm6r::app::gameFolder(root / "a" / "", std::nullopt, game) == root / "a");
    CHECK(mm6r::app::gameFolder(std::nullopt, root / "b" / "", game) == root / "b");
    // The settings: the game's mm6.ini beside it, else mm6r.ini of its own.
    CHECK(mm6r::app::settingsFile(game, own) == game / "mm6.ini");
    CHECK(mm6r::app::settingsFile(tree, mm6r::app::ownFilesFor(tree, tree)) == tree / "mm6r.ini");
    std::filesystem::remove_all(root);
}

TEST_CASE("places: Finder reads the bundle and writes outside it") {
    const auto root = std::filesystem::path("Test Folder");
    const auto resources = root / "mm6r.app" / "Contents" / "Resources";
    const auto support = root / "Application Support" / "mm6r";
    CHECK(mm6r::app::bundleParent(resources) == root);
    CHECK(mm6r::app::bundleParent(root / "Renamed.APP" / "Contents" / "Resources") == root);
    CHECK(mm6r::app::bundleParent(root / "Renamed.ApP" / "Contents" / "Resources") == root);
    CHECK_FALSE(mm6r::app::bundleParent(root / "Renamed.app.old" / "Contents" / "Resources"));
    CHECK_FALSE(mm6r::app::bundleParent(root / "Contents" / "Resources"));
    CHECK_FALSE(mm6r::app::bundleParent(root / "build" / "apps" / "mm6r"));
    const auto own = mm6r::app::bundleFiles(resources, support);
    CHECK(own.bundled);
    CHECK(own.rules == resources / "rules");
    CHECK(own.ui == resources / "ui");
    CHECK(own.lang == resources / "lang");
    CHECK(own.written == support);
    CHECK(mm6r::app::settingsFile(resources, own) == support / "mm6r.ini");
}

TEST_CASE("places: a moved or incomplete game makes Finder ask again") {
    const mm6r::test::TempDir folder;
    const auto& root = folder.path();
    const auto game = root / "Game Folder";
    CHECK_FALSE(mm6r::app::rememberedGame(root));
    folder.write("game-path", "");
    CHECK_FALSE(mm6r::app::rememberedGame(root));
    folder.write("game-path", game.string());
    CHECK_FALSE(mm6r::app::rememberedGame(root));
    CHECK_FALSE(mm6r::app::hasGameArchives(game));
    folder.write("Game Folder/Data/Icons.LOD", "x");
    CHECK(mm6r::app::holdsGame(game));
    CHECK_FALSE(mm6r::app::hasGameArchives(game));
    CHECK_FALSE(mm6r::app::rememberedGame(root));
    folder.write("Game Folder/Data/BITMAPS.lod", "x");
    folder.write("Game Folder/Data/Sprites.Lod", "x");
    folder.write("Game Folder/Data/games.lod", "x");
    CHECK_FALSE(mm6r::app::hasGameArchives(game / "Data"));
    CHECK_FALSE(mm6r::app::hasGameArchives(game / "Data" / "Icons.LOD"));
    CHECK(mm6r::app::hasGameArchives(game));
    CHECK(mm6r::app::rememberedGame(root) == game);
    for (const auto* name : {"Icons.LOD", "BITMAPS.lod", "Sprites.Lod", "games.lod"}) {
        CAPTURE(name);
        const auto file = game / "Data" / name;
        std::filesystem::rename(file, root / "backup");
        CHECK_FALSE(mm6r::app::hasGameArchives(game));
        CHECK_FALSE(mm6r::app::rememberedGame(root));
        std::filesystem::create_directory(file);
        CHECK_FALSE(mm6r::app::hasGameArchives(game));
        CHECK_FALSE(mm6r::app::rememberedGame(root));
        std::filesystem::remove(file);
        std::filesystem::rename(root / "backup", file);
        CHECK(mm6r::app::hasGameArchives(game));
    }
    std::filesystem::rename(game, root / "Moved");
    CHECK_FALSE(mm6r::app::rememberedGame(root));
}

TEST_CASE("places: the source tree is found above the program built in it") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-tree-test";
    std::filesystem::remove_all(root);
    const auto tree = root / "tree";
    const auto program = tree / "build" / "release" / "apps" / "mm6r";
    std::filesystem::create_directories(program);
    std::filesystem::create_directories(tree / "rules");
    std::ofstream(tree / "rules" / "mm6.json") << "{}";
    CHECK(mm6r::app::sourceTreeAbove(program) == tree);
    CHECK(mm6r::app::sourceTreeAbove(tree) == tree);
    // A program elsewhere has none.
    const auto elsewhere = root / "elsewhere" / "bin";
    std::filesystem::create_directories(elsewhere);
    CHECK_FALSE(mm6r::app::sourceTreeAbove(elsewhere).has_value());
    std::filesystem::remove_all(root);
}

TEST_CASE("places: a folder is written into when a file can be made there") {
    const mm6r::test::TempDir folder;
    const auto& root = folder.path();
    CHECK(mm6r::app::canWriteInto(root));
    CHECK(std::filesystem::is_empty(root)); // the file made to try is gone
    CHECK_FALSE(mm6r::app::canWriteInto(root / "missing"));
}

TEST_CASE("places: the write probe preserves existing files and symbolic links") {
    const mm6r::test::TempDir folder;
    const auto& root = folder.path();
    const auto probe = root / "mm6r-write-probe.tmp";
    auto original = probe;
    SUBCASE("a file already has the probe name") {
        folder.write(probe.filename(), "keep");
    }
    SUBCASE("a link points to another file") {
        original = root / "save000.mm6";
        folder.write(original.filename(), "keep");
        std::error_code error;
        std::filesystem::create_symlink(original, probe, error);
#if defined(_WIN32)
        if (error) {
            return; // Creating symbolic links can require a privilege on Windows.
        }
#endif
        REQUIRE_FALSE(error);
    }
    CHECK(mm6r::app::canWriteInto(root));
    CHECK(std::filesystem::is_symlink(probe) == (original != probe));
    std::ifstream in(original);
    std::string contents;
    std::getline(in, contents);
    CHECK(contents == "keep");
}

TEST_CASE("places: VirtualStore holds a folder's path without its drive") {
    const auto drive = std::filesystem::temp_directory_path().root_path();
    const auto store = std::filesystem::path("Local");
    CHECK(mm6r::app::virtualStoreFor(drive / "Program Files (x86)" / "MM6", store) ==
          store / "VirtualStore" / "Program Files (x86)" / "MM6");
}

#if defined(__APPLE__)
TEST_CASE("places: report older Mac saves without treating them as the current installation") {
    namespace fs = std::filesystem;
    using mm6r::app::previousSaveFolder;
    const mm6r::test::TempDir folder;
    const auto root = fs::canonical(folder.path());
    const auto support = root / "Support";
    const auto old = support / "VirtualStore" / "Game" / "Saves";
    const auto current = support / "VirtualStore" / "A" / "Game" / "Saves";
    const auto previous = [&](const fs::path& dir) { return previousSaveFolder(dir, current, support, 40); };
    fs::create_directories(old);
    CHECK_FALSE(previous("Game/Saves"));
    folder.write("Support/VirtualStore/Game/Saves/save000.mm6", "keep");
    CHECK(previous("./Game/Saves") == old);
    CHECK_FALSE(previousSaveFolder("Game/Saves", old, support, 40));
    CHECK_FALSE(previous("/A/Game/Saves"));
    CHECK_FALSE(fs::exists(current));
    CHECK(fs::file_size(old / "save000.mm6") == 4);

    folder.write("Support/Other/Saves/AutoSave.MM6", "auto");
    CHECK(previous("../Other/Saves") == support / "Other" / "Saves");
    folder.write("Outside/Saves/AutoSave.MM6", "outside");
    CHECK_FALSE(previous("../../Outside/Saves"));
    fs::create_directory_symlink(root / "Outside", support / "VirtualStore" / "Alias");
    CHECK_FALSE(previous("Alias/Saves"));
    fs::create_directories(support / "VirtualStore" / "Linked" / "Saves");
    fs::create_symlink(old / "save000.mm6", support / "VirtualStore" / "Linked" / "Saves" / "save000.mm6");
    CHECK_FALSE(previous("Linked/Saves"));
}

TEST_CASE("places: a read-only game uses the same Mac overlay from Finder and the command line") {
    namespace fs = std::filesystem;
    const mm6r::test::TempDir folder;
    const auto root = fs::canonical(folder.path());
    const auto support = root / "Support";
    const auto game = root / "Game Folder";
    fs::create_directories(game / "Data");
    const auto saves = game / "Saves"; // may not exist yet
    const auto relative = saves.lexically_relative(fs::current_path());
    const auto stored = [&](const fs::path& path) {
        return mm6r::app::sharedFolder(path, /*writable=*/false, support).written;
    };
    const auto expected = support / "VirtualStore" / saves.relative_path();
    CHECK(stored(saves) == expected);
    CHECK(stored(relative) == expected);
    fs::create_directory_symlink(game / "Data", root / "alias");
    CHECK(stored(root / "alias" / ".." / "Saves") == expected);
    CHECK(stored(root / "alias" / "Saves") ==
          support / "VirtualStore" / root.relative_path() / "alias" / "Saves");
    CHECK(mm6r::app::sharedFolder(relative, /*writable=*/true, support).written == relative);
}
#endif

TEST_CASE("places: a folder shared with the original, its own when written, else VirtualStore over it") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-shared-test";
    std::filesystem::remove_all(root);
    const auto game = root / "game" / "Saves";
    const auto local = root / "local";
    std::filesystem::create_directories(game);
    std::ofstream(game / "save000.mm6") << "game's";
    std::ofstream(game / "save001.mm6") << "game's";

    const auto own = mm6r::app::sharedFolder(game, /*writable=*/true, local);
    CHECK(own.written == game);
    CHECK_FALSE(own.under.has_value());
    CHECK(own.read("save000.mm6") == game / "save000.mm6");
    CHECK(own.write("save000.mm6") == game / "save000.mm6");

    const auto stored = mm6r::app::sharedFolder(game, /*writable=*/false, local);
    const auto store = mm6r::app::virtualStoreFor(game, local);
    CHECK(stored.written == store);
    CHECK(stored.under == game);
    std::filesystem::create_directories(store);
    std::ofstream(store / "save001.mm6") << "stored";
    // As the original sees it: the stored copy over the game's.
    CHECK(stored.read("save000.mm6") == game / "save000.mm6");
    CHECK(stored.read("save001.mm6") == store / "save001.mm6");
    CHECK(stored.read("save002.mm6") == store / "save002.mm6");
    CHECK(stored.write("save000.mm6") == store / "save000.mm6");
    std::filesystem::remove_all(root);
}

TEST_CASE(
    "places: mm6r's own files beside the program, else in its folder of the user's data, else nowhere") {
    const auto program = std::filesystem::path("program");
    const auto local = std::filesystem::path("local");
    CHECK(mm6r::app::ownWrittenFolder(program, /*writable=*/true, local) == program);
    CHECK(mm6r::app::ownWrittenFolder(program, /*writable=*/false, local) == local / "mm6r");
    CHECK(mm6r::app::ownWrittenFolder(program, /*writable=*/false, {}).empty());
}
