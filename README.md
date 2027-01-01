# mm6r

A new engine for the 1998 role-playing game *Might and Magic VI: The Mandate of Heaven*.
It plays the original game, its story, maps, quests, texts and rules, from your own copy,
in a modern renderer, with an interface of its own.

mm6r holds nothing of the original. To play you need the game itself (from a disc or
a digital store): mm6r reads its data from the game's folder.

**Status: beta** (`v0.9.0-beta.3`, Windows). The whole game can be played from a new game to
its endings, but it has not been played through end to end yet. Reports of anything that
differs from the original are welcome as issues.

## The game is the original's

The rules are not re-imagined. Everything the original keeps in its data (monsters, items,
spells, skills, classes, NPCs, shops, map scripts, texts) is read from your copy at run time.
What the original only has in its program (combat formulas, monster AI, spell effects,
the turn-based queue, prices, training, the physics of the party) was studied in the
original's executable and written anew to behave the same way.

- **Saves are shared with the original.** mm6r reads and writes the original's save format:
  a game saved in mm6r loads in `MM6.exe` and the other way round, in the same list.
- **Settings.** mm6r adds its own `[mm6r]` section to the game's `mm6.ini`.
  On macOS it keeps a separate `mm6r.ini` in Application Support.
- **Where the original has an obvious bug, it is fixed**, and every such case is written
  down with the original's behaviour and the decision taken:
  [`docs/en/deviations.md`](docs/en/deviations.md). The main kinds:
  - **The frame rate no longer changes the game.** In the original, how steep a slope the party
    climbs, how much a fall hurts, how fast time runs while resting and how far a monster slides
    depend on how fast the computer draws. In mm6r they are the same at any frame rate.
  - **Spells do what their descriptions say** where the program contradicts them, for example
    the durations of Bless, Heroism and Haste, Acid Burst's damage and Death Blossom's radius
    by mastery.
  - **Slips in the code are fixed**, for example the Fire and Inferno weapon damage, Vampiric weapons
    on the killing blow, the essences of Personality and Luck, Pellinore's recovery, chest
    rolls, Expert/Master Meteor Shower, the Staff and Mace stun and the hirelings' promises.
  - Where the description and the program disagree but the program's way is part of the game
    as people know it, the program's way is kept.

## The interface is our own

The world fills the whole screen at any window size and proportion (from 4:3 to the widest).
The original's marble frame is gone. Each element of the main screen is drawn over the world
on its own. The windows (character, inventory, spellbook, books, houses and shops)
keep the original's layout and contents and are drawn over the world.

- **Party:** the portraits in oval frames with glass tubes of hit and spell points, tinted water
  glowing in them; the readiness gem is a cut stone drawn by a shader. Spells on a character
  show beside the face, and the face's card lists them with the time left.
- **Spells on the party** stand as icons at the left of the faces, by the clock and by the map.
- **A glass-domed clock**, a round minimap with a compass. The mouse wheel zooms the minimap,
  or the map book when it is open.
- **Hints** stand by the pointer in windows and over the faces in the world, broken into
  lines when long. Holding the right button shows a card for monsters, items, spells and portraits.
- **Hirelings** on the right edge, with a scroll bar when there are more than four.
- **Shops:** *Services* show the character's bag and doll at once. A click sells or repairs,
  a right click identifies, and Sell All, Identify All and Repair All show the whole price.
- **Guilds:** a spell book's card tells whether the selected character already knows the
  spell or can learn it.
- **Training halls** train the whole party a level at a time and tell who trained, the days
  taken and the next level's price.
- **Spellbook:** a *quick spell* and an *attack spell* (cast in place of the weapon) are
  set from the book. Every spell aims as an arrow does: at the monster pointed at, else
  the nearest hostile one, else straight ahead.
- **Telekinesis** shows its reach in the world while it waits for a click.
- Spell descriptions corrected for misspellings, and changed where a spell works otherwise
  in mm6r.

## What is new around the game

- **Visits** in modern graphics add two optional investigations and shorter stories across
  all 15 outdoor maps. Press L, Enter, then Esc to follow the arrow to Meret's wagon.
  See the field guide in [English](docs/en/visits.md) or [Russian](docs/ru/visits.md).
- **Sky:** the air coloured by the sun's height, the sun on its arc, the moon in its phase,
  stars that turn with the sky, clouds that follow the weather.
- **Light and shadows:** the sun and the moon light the outdoor world. Houses, hills, trees
  and people cast shadows, and clouds and fog dim the light.
- **Weather:** clouds, rain over the view with wet ground, morning and evening fog, and fog by
  day under cloud. The quest's snow falls as the game's script has it until the quest is done.
- **Water:** waves moved by the wind that mirror the sky, the shores, houses, ships and trees.
  Rivers flow down to the sea, and foam washes onto the shore.
- **Smooth textures** up close instead of square pixels.
- **Sound:** sounds come from where they are, and those behind the party are quieter and duller.
  In modern graphics, rain and wind soften under cover and during conversations.
  Listen for the creak of Runa's lamp handle or compare wet and dry pennies at Bramm's.
  The game's music plays from the `Music` folder (as with GrayFace's patch), changes with the night
  and crossfades between tracks.
- **Turn-based mode runs faster:** the four characters shoot one after another without
  waiting for each arrow, and monsters in close combat strike together.
- **Keys:** quick save and load on F5 and F9, free look that follows Caps Lock, full screen on
  F11, every command's keys set in the settings file.
- **Art pack:** HD pictures and 3D models for sprites can be put beside the program; the game
  picks them up in place of the original's (the art itself is not in this repository).

## Playing

### Windows

1. Download the zip from [Releases](../../releases).
2. Unpack it into the folder of the installed game, next to `MM6.exe`.
3. Start `mm6r.exe`.

Nothing of the original is changed or removed. `MM6.exe` still runs as before. Back up your
saves before playing a beta. The zip's `mm6r-readme.txt` lists the keys and how to report a bug.

### macOS (experimental)

To try the app without compiling it, open a successful GitHub Actions **CI**
run for the pull request you want to test. Download **mm6r-macos** under
**Artifacts**, extract the download, then unzip the `mm6r-macos-*.zip` inside.
The app is signed ad hoc for testing and has no Apple notarization.

Open `mm6r.app` and choose the installed game's folder **containing** `Data`.
It must contain `Bitmaps.lod`, `Games.lod`,
`Icons.lod` and `Sprites.lod` in that directory. The app uses Metal.
The app remembers the selected folder. No Windows runtime is needed to run
the engine. You still need the original game files.

Back up `Saves` before testing. The app shares that directory with the original
when writable. Otherwise it stores saves by installation path under
`~/Library/Application Support/mm6r/VirtualStore/`. Back up those saves
before moving the game or changing permissions.
Older Mac builds could share one save folder between two installations
started from the command line with the same relative path. If the log
reports `Possible older saves`, back up both locations and check which
installation the slots belong to. The app leaves those older files in place.
`~/Library/Application Support/mm6r/` holds `mm6r.ini`, `mm6r.log`, optional `art/` packs
and `game-path`. Remove just `game-path` to choose another installation.
See [the macOS layout](docs/en/adr/0020-macos-bundle.md).

On macOS, `WindowWidth` and `WindowHeight` are in points. A 1280×720 window
at 2× uses 2560×1440 pixels. See [build and display checks](docs/en/release.md#macos-test-builds).

## Building

C++20, CMake presets, Conan 2, bgfx and SDL3.

```bash
conan install . -pr:a conan/profiles/release --output-folder=build/release --build=missing
cmake --preset release && cmake --build --preset release
```

The local build below targets macOS 26.0. Use Xcode, Python 3, CMake, Ninja
and Conan 2. The table reader uses floating-point `std::from_chars` in libc++.
Run `conan profile detect` once if there is no default profile. Use these
commands from the root of a Git checkout. They request one job at a time
for dependencies, compilation and tests. A single compiler or linker can
still use substantial memory. On a Mac with little free memory, use the
[CI build](#macos-experimental).

```bash
export MACOSX_DEPLOYMENT_TARGET=26.0
export CFLAGS="-ffile-prefix-map=$HOME=." CXXFLAGS="-ffile-prefix-map=$HOME=."
conan install . -pr:b conan/profiles/release -pr:h conan/profiles/macos --output-folder=build/ci --build=missing -c:a tools.build:jobs=1
cmake --preset ci
cmake --build --preset ci --parallel 1
ctest --preset ci --parallel 1
python3 -B scripts/package_macos.py
```

The packager lists resources with `git ls-files` and copies their contents
from the working tree. Look in `dist/` for the zip. Its [filename](docs/en/release.md#macos-test-builds)
includes the packaging date and short commit ID.
The app is built for the current architecture and signed ad hoc for local testing.
It has no Developer ID signature or Apple notarization.

Running and testing: [`CLAUDE.md`](CLAUDE.md) and [`docs/en/10-testing.md`](docs/en/10-testing.md).
Plan: [`docs/en/09-roadmap.md`](docs/en/09-roadmap.md). The next milestones are HD textures and a
new interface art set (M10), 3D models in place of sprites (M11), and an *enhanced* rules
mode with Grandmaster and per-class mastery caps (M12). Documentation in Russian:
[`docs/ru/`](docs/ru/).

## Use of AI

AI is a tool here; the decisions and the checking are the author's.

- **Code and documentation** are written with Claude Code (Anthropic), from this
  repository's own documents and rules ([`CLAUDE.md`](CLAUDE.md)). The author decides what is
  built and how, reviews it and plays it. Every change goes through tests and CI, and how the
  original behaves is checked against its data and executable, not taken from the AI.
- **Sound** for weather and visits includes [21 effects](ui/sounds) we made
  by editing audio generated with OpenAI Sound.
- **macOS and modern graphics** on this branch were developed with OpenAI Codex.
  The new materials for residents, buildings and streets use original generated
  textures. The branch includes its own optional stories in English and Russian.
- **Pictures:** the interface's own icons ([`ui/images`](ui/images)) are the author's
  generations, cut and fitted to the original's sizes. HD sprites of the art pack (not in this
  repository) are generated from the original's pictures, as close to them as possible.
- **Not changed by AI:** the game's textures, maps, texts, quests and rules come from your copy
  as they are. The sky, water, fire and glass are shaders written as code, not generated images.

## License

GPL-3.0-or-later. mm6r is a fan project, not affiliated with the rights holders. *Might and
Magic* is a trademark of Ubisoft. The game's data is theirs and is never part of this
repository or its releases.
