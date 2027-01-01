# 10. Testing

## Levels

| Level | What it checks | Needs original data |
| --- | --- | --- |
| Unit | Parsers on synthetic fixtures, formulas, rules, event VM on artificial scripts | No |
| Corpus | All installation files parse without errors; all EVT without unknown opcodes; all maps load | Yes (`MM6R_DATA_PATH`) |
| Golden | Computed values (reference party attributes, damage, prices) match the reference taken from the original | Yes |
| Scenario | Input script + deterministic simulation: reach a point, open a door, take a quest | Yes |
| Visual | Render screenshot against a reference one (tolerance by metric) — local only | Yes |

Visual checks without a person at the screen (these options are in local builds alone, ADR-0019): `mm6r --party=<save.mm6> --press=P --shot=frame.png` starts the game with the party of an original save, `--at=x,y,z,yaw` puts it at a place of the map in the original's units (2048 to a turn; the feet on the ground, since the keys are pressed before it falls), `--ticks=<n>` sets the time as the saves count it (256 to a minute), `--learn=8,15,26,92` or `--learn=all`, every spell of a school (which keeps the screens before the game: the party made or quick-started there, or given by `--party`) teaches every character those spells, their schools at least 10 at Master and at least 100 spell points, whatever the class (to check spells no party has); `--give=110,110u,110b` puts the items of those numbers of ITEMS.TXT into the bags, the first character's first (u after a number not identified, b broken; as `--learn`, the party made on the screen too); `--god` keeps the party from any harm — monsters, spells, traps, falls, water, draining items — to check the rest without dying (the hurt still make their faces and voices); F6 while playing (the `spot` command) adds the options that start the game at the party's place and time (`--map --at --ticks`, and `--party` if given) as a line of `mm6r-spot.txt` among mm6r's own written files (`mm6r\`, ADR-0017), so that a place the user saw is looked at again; `--frames=<n>` with `--shot=f.png` saves every frame from the first (`f-0001.png` on), for what lasts a frame or two (`--press=W` walks on, the key never let go), presses keys (one every half second, so that what one opens is there for the next: `--press=Space,Enter` enters a shop and opens its goods) and saves a frame through bgfx (`render::Renderer::captureFrame`), which works with the screen locked; the frame is compared with a screenshot of the original. Tests that need data are tagged `*data*` in doctest and are skipped if `MM6R_DATA_PATH` is not set; tests over saves of the original are tagged `saves:` and read the `*.mm6` of the directory in `MM6R_SAVES_PATH` (the `Saves` of an installation), skipped without it. CI runs only data-free tests; the project owner runs the full tests locally before closing a milestone.

The game without a window: `render::Renderer::createWithoutWindow` (bgfx Noop) lets a test run `InGame` itself, frame by frame. So every spell is cast at every mastery on maps of the original, by the same way as from the book, and must cost its points and have its effect (`tests/unit/app/test_spell_casts.cpp`, needs the data, about two minutes).

## 3D map coverage

With `MM6R_DATA_PATH` set and a desktop GPU, run
`MM6R_TEST_WORLD_3D=1 build/ci/tests/mm6r_tests --test-case='World 3D:*'`.
It draws each distinct map at one camera with the preview off, on and off
again. It checks the number of submitted placements and picking surfaces,
and counts reconstructed meshes. It does not check every view or animation.

## Views without game data

The `Visual scene:*` test builds its sky, street, people and houses from our
own code and saves the views as PNG files. CI keeps those drawn on Windows as
`mm6r-views`. The names beginning with `room-` are furnished rooms, lit as in
a visit:

| File | What it shows |
| --- | --- |
| `room-day.png`, `room-night.png` | One cottage from the same place, with the sun in it and by its fires |
| `room-hearth.png` | The hearth of that cottage close up |
| `room-inn.png` | A tavern in the evening |
| `room-guest.png` | A guest by the fire of that tavern |
| `room-chapel.png` | A temple in the morning, with the sun behind the rose window |

The test also draws the cottage under clouds, without saving it, and checks
that the sun lights a part of the room, that the fires warm it at night and
that the day is brighter. For every view the log has a `Cost` line with the
draw calls, triangles, GPU time and texture memory. Compare the times only
with each other, since the build machine may draw in software.

Every saved room except `room-guest.png` is drawn as on entering, with all
the shadows of its fires. The tavern then shows what the later frames cost:

| Step | What is checked |
| --- | --- |
| The same moment again | No shadow is drawn, and the picture is the same |
| The next second, in 20 frames | At most six sides in a frame, fewer than half the triangles of entering |
| A guest comes in and takes a step | Only some of the sides are drawn, and the picture matches a room drawn from nothing |
| The party enters the temple | All the sides are drawn |

Two lines of the log compare entering with that second: `Cost room-inn
settled` and `Fire shadows at the inn`. In the cottage the test checks that
the depth map of the sun lasts until the sun has moved. The rules themselves
are in `test_fire_shadows.cpp`, which needs no GPU.

## Metal on macOS

On a Mac with an active desktop run
`python3 scripts/check_metal.py build/ci <folder for the views>`, with a new
folder each time. It uses no game data. CI runs the same script in its macOS
job:

1. Apple's compiler builds every Metal shader that shaderc generated. bgfx
   compiles the same source only when the game runs, so without this step a
   bad shader shows up on the player's Mac.
2. The `Metal:*` tests open a hidden window and check frames read back from
   the GPU.
3. The `Visual scene:*` test draws the same views as on Windows. CI keeps
   them apart, as `mm6r-views-macos`, also when a test fails.

A hosted runner may lack a part of this. The script asks the system, not the
engine, and shows the answer on the page of the run:

| What the script finds | Result |
| --- | --- |
| A one-line test shader does not compile: no working Metal compiler | Warning, step 1 skipped |
| No desktop session, display or Metal device | Warning, steps 2 and 3 skipped |
| No generated shaders, or one that bgfx could not read | Failure, with or without the compiler |
| The test shader compiles and one of ours does not | Failure |
| There is a device, and a test fails, crashes or does not run at all | Failure |

A green macOS job with a warning has therefore not checked that part. The
compiler targets the macOS of the runner, not older ones.
`tests/test_check_metal.py` checks these rules without a Mac.

## Synthetic fixtures

`tests/data/` contains files in the original formats **generated by our code** (a small LOD, an 8×8 texture, a two-row table, a two-sector BLV). The generators live alongside (`tests/data/gen/*.cpp`) so the fixtures are reproducible. No bytes from the original.

## Golden references

References (`tests/golden/*.json`) contain **only numbers** taken from the original game by hand (e.g. party attributes after creation with given parameters), without texts. The source of each reference is given in the `source` field (how it was obtained).

## Determinism

A simulation with a fixed seed and recorded input must produce a bit-identical state on all platforms: the test compares the state hash after N steps. Floating point — no `-ffast-math`, identical flags on all compilers.

## CI

- Matrix: Windows MSVC, Linux GCC, Linux Clang, macOS AppleClang.
- Steps: check for forbidden files and machine-specific paths and the clang-format check first; only when they pass, the platforms: `conan install` → configure → build (zero warnings, `/WX`/`-Werror`) → tests (without data). CI does not run clang-tidy (below).
- What it costs is kept down (the repository is private: Actions minutes are counted, Windows twice, macOS ten times): a change to the documents alone (`docs/**`, `*.md`) runs nothing; the first platform that fails cancels the others; the compiler's cache (sccache in the Actions cache) compiles only what changed since the branch's last run.
- Before a push, `scripts/linux_check.sh` runs the Linux Clang job on the developer's machine (WSL or Linux: the working tree copied, built with clang and ccache, tested, clang-format; `--setup` the first time): what only Linux's standard library finds is found without spending a run.
- clang-tidy runs by hand, once, before a pull request is merged: `scripts/linux_check.sh --tidy` on the `.cpp` files changed since `origin/main` (`--tidy-all` on every file), in parallel. Not on every commit or push, and not in CI: it takes longer than the build and gains nothing from the compiler's cache.
- CI is the gate for merge and release: PR green on all platforms → merge → `main` green → only then a tag (`release.md`).
- A push to `main` from a merged PR is not built twice: `scripts/ci_main_verified.py` compares the file tree of `main` with the PR's head and checks that CI passed on that head. Same files — `main` is green without rebuilding (the PR run tested exactly these files); different files (`main` moved on) or any doubt — full build. Tags are not built: a full run's Windows job keeps the tested `mm6r.exe` as an artifact named by the key of the code (`scripts/code_key.py`: the hash of the files but `docs/**` and the top `*.md`, the paths CI ignores), and the release of a tag packs the one kept for its key by a run that passed on every platform (`release.md`).
- The Conan package cache is restored before `conan install` and saved right after it, so a failing build or test does not lose the built dependencies. A verified push to `main` only fills the cache when the key (`conanfile.py`, profiles) has none.
- Tests are written before code (TDD): interface → tests → implementation.
- Sanitizers (ASan + UBSan) in a separate Linux job.
- Parser fuzzing (libFuzzer) — nightly job from M1.
