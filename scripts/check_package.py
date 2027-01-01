#!/usr/bin/env python3
"""Checks a package for players before it is given out (docs/en/release.md).

Fails when a file in the zip
  * is original game data: known extension, or LOD / Smacker signature;
  * is a program's debug symbols (.pdb), which are kept apart from players;
  * holds a path of a developer's home directory (the build machine's own
    are GitHub's runners, whose user is "runneradmin" or "runner").

For a Windows or macOS player package, also check the complete scene sound bank.
A macOS bundle must carry its rules, visit labels, stories, face atlases and bedrock texture.

Usage: python scripts/check_package.py <package.zip>
"""

from __future__ import annotations

import stat
import sys
import zipfile
from collections import Counter
from pathlib import PurePosixPath

from check_repository import FORBIDDEN_EXTENSIONS, FORBIDDEN_SIGNATURES, MACHINE_PATH
from package import SCENE_SOUNDS, valid_sound

RUNNER_USERS = {b"runneradmin", b"runner"}


def check_entry(name: str, data: bytes) -> list[str]:
    problems: list[str] = []
    if PurePosixPath(name).suffix.lower() in FORBIDDEN_EXTENSIONS:
        problems.append(f"{name}: original game file extension")
    if PurePosixPath(name).suffix.lower() == ".pdb":
        problems.append(f"{name}: debug symbols, not for players")
    for signature, kind in FORBIDDEN_SIGNATURES.items():
        if data.startswith(signature):
            problems.append(f"{name}: {kind} signature")
    for match in MACHINE_PATH.finditer(data):
        user = match.group().replace(b"\\", b"/").rstrip(b"/").rsplit(b"/", 1)[-1].lower()
        if user not in RUNNER_USERS:
            problems.append(f"{name}: a home directory's path at {match.start()}")
    return problems


def check_archive(package: zipfile.ZipFile) -> list[str]:
    # Only apply the bank requirement to a recognised player package.
    names = Counter(package.namelist())
    mac_roots = set()
    for name in names:
        bundle, _, member = name.partition("/")
        if bundle.casefold().endswith(".app") and member in (
            "Contents/MacOS/mm6r", "Contents/Resources/rules/mm6.json"
        ):
            mac_roots.add(bundle + "/Contents/Resources/")
    roots = sorted(mac_roots)
    if "mm6r.exe" in names or "mm6r/rules/mm6.json" in names:
        roots.append("mm6r/")
    folders = tuple(root.casefold() + "ui/sounds/" for root in roots)
    missing = {root + sound for root in roots for sound in SCENE_SOUNDS}
    problems: list[str] = []
    for mac in sorted(mac_roots):
        from package_macos import BEDROCK, FACE_ATLASES, WORLD_RESOURCES

        # Two ZIP names may refer to the same file on a case-insensitive Mac volume.
        folded = Counter(entry.filename.casefold() for entry in package.infolist())
        required = {"rules/mm6.json", "ui/visits.json", BEDROCK, *FACE_ATLASES}
        required.update(path for path in WORLD_RESOURCES if path.startswith("ui/stories/"))
        for path in sorted(required):
            name = mac + path
            if names[name] != 1 or folded[name.casefold()] != 1:
                problems.append(f"{name}: missing or duplicate macOS resource")
                continue
            info = package.getinfo(name)
            if not info.file_size or not stat.S_ISREG(info.external_attr >> 16):
                problems.append(f"{name}: expected a nonempty regular file")
    for entry in package.infolist():
        name = entry.filename
        data = package.read(entry)
        problems += check_entry(name, data)
        if entry.is_dir() or not name.casefold().startswith(folders):
            continue
        if name not in missing:
            problems.append(f"{name}: unexpected or duplicate scene sound")
            continue
        missing.remove(name)
        if not valid_sound(data[:44], len(data)):
            problems.append(f"{name}: expected a canonical mono 22050 Hz PCM16 WAV")
    problems.extend(f"{name}: missing scene sound" for name in sorted(missing))
    return problems


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    with zipfile.ZipFile(sys.argv[1]) as package:
        problems = check_archive(package)
    for problem in problems:
        print(problem)
    print(f"{sys.argv[1]}: {'problems found' if problems else 'clean'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
