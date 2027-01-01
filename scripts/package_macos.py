#!/usr/bin/env python3
"""Pack the tested macOS build as an ad hoc signed mm6r.app for local testing.

Usage: python scripts/package_macos.py [--build build/ci] [--out dist]
"""

from __future__ import annotations

import argparse
import plistlib
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

from package import OWN_FOLDERS, ROOT, SCENE_SOUNDS, valid_sound, version

# A build run from the source tree can use these files even when they have
# never been added to Git. The bundle would then silently lose whole visits
# or fall back to plain materials or silence. Keep this independent of ls-files.
BEDROCK = "ui/images/bedrock.png"
FACE_ATLASES = {"ui/images/resident_faces.png", "ui/images/resident_faces_extra.png"}
WORLD_RESOURCES = {
    "ui/images/architecture.png",
    BEDROCK,
    "ui/images/quarry.png",
    "ui/images/resident_fabrics.png",
    *FACE_ATLASES,
    "ui/images/street.png",
    "ui/models/creatures.json",
    "ui/models/resident_head.json",
    *SCENE_SOUNDS,
    "ui/stories/last_post.json",
    "ui/stories/neighbours.json",
    "ui/stories/thaw.json",
    "ui/street.json",
    "ui/visits.json",
}


def check_sound(source: Path) -> None:
    size = source.stat().st_size
    with source.open("rb") as stream:
        header = stream.read(44)
    if not valid_sound(header, size):
        raise SystemExit(f"Expected a canonical mono 22050 Hz PCM16 WAV: {source}")


def resources(destination: Path) -> list[str]:
    # Leave out local overrides, generated files and untracked game data.
    files = subprocess.check_output(
        ["git", "ls-files", "-z", "--", *OWN_FOLDERS, ":(exclude)rules/user"], cwd=ROOT
    )
    names = [name for name in files.decode().split("\0") if name]
    missing = WORLD_RESOURCES.difference(names)
    if missing:
        raise SystemExit("Missing world resources in the Git index: " + ", ".join(sorted(missing)))
    # Keep other recordings and working files out of the sound bank.
    for name in names:
        if name not in WORLD_RESOURCES and (
            name.casefold().startswith("ui/sounds/")
            or Path(name).suffix.casefold() in {".wav", ".dat", ".mp3", ".aif", ".aiff", ".flac", ".ogg", ".m4a"}
        ):
            raise SystemExit(f"Unexpected resource in the Git index: {name}")
    for name in names:
        source = ROOT / name
        if source.resolve() != source or not source.is_file():
            raise SystemExit(f"Expected a regular resource file: {name}")
        if name.endswith(".wav"):
            check_sound(source)
        target = destination / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
    return names


def verify_resources(path: Path, names: list[str]) -> None:
    prefix = "mm6r.app/Contents/Resources/"
    with zipfile.ZipFile(path) as archive:
        actual = [name[len(prefix):] for name in archive.namelist() if name.startswith(prefix)]
        if sorted(actual) != sorted(names):
            raise SystemExit("The ZIP resource list differs from the Git index")
        for name in names:
            if archive.read(prefix + name) != (ROOT / name).read_bytes():
                raise SystemExit(f"Resource changed during packaging: {name}")


def bundle(build: Path, app: Path) -> list[str]:
    program = build / "apps" / "mm6r" / "mm6r"
    if not program.is_file():
        raise SystemExit(f"{program}: not built (cmake --build --preset ci)")
    cache = (build / "CMakeCache.txt").read_text().splitlines()
    number = next(line.split("=", 1)[1] for line in cache if line.startswith("CMAKE_PROJECT_VERSION:"))
    contents = app / "Contents"
    executable = contents / "MacOS" / "mm6r"
    executable.parent.mkdir(parents=True)
    shutil.copy(program, executable)
    subprocess.run(["strip", "-x", executable], check=True)
    # Conan libraries are static. Never ship a binary that only runs on
    # the build machine because it loads a local dylib.
    for line in subprocess.check_output(["otool", "-L", executable], text=True).splitlines()[1:]:
        if not line.strip().startswith(("/usr/lib/", "/System/Library/")):
            raise SystemExit(f"Unexpected dependency: {line.strip()}")
    commands = subprocess.check_output(["xcrun", "vtool", "-show-build", executable], text=True)
    minimum = next(line.split()[1] for line in commands.splitlines() if line.strip().startswith("minos "))
    names = resources(contents / "Resources")
    info = {
        "CFBundleExecutable": "mm6r",
        "CFBundleIdentifier": "io.github.dmitrl-dev.mm6r",
        "CFBundleName": "mm6r",
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": number,
        "CFBundleVersion": number,
        "LSMinimumSystemVersion": minimum,
        "NSHighResolutionCapable": True,
    }
    (contents / "Info.plist").write_bytes(plistlib.dumps(info))
    subprocess.run(["codesign", "--force", "--sign", "-", "--timestamp=none", app], check=True)
    subprocess.run(["codesign", "--verify", "--strict", app], check=True)
    return names


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build", type=Path, default=ROOT / "build" / "ci")
    parser.add_argument("--out", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    target = args.out / f"mm6r-macos-{version()}.zip"
    with tempfile.TemporaryDirectory(dir=args.out) as stage:
        app = Path(stage) / "mm6r.app"
        names = bundle(args.build, app)
        packed = Path(stage) / target.name
        with zipfile.ZipFile(packed, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for file in sorted(app.rglob("*")):
                if file.is_file():
                    archive.write(file, file.relative_to(stage))
        verify_resources(packed, names)
        packed.replace(target)
    print(target)


if __name__ == "__main__":
    main()
