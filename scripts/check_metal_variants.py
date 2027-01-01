#!/usr/bin/env python3
"""Check that shaderc built three distinct Metal programs for fs_world.sc.

    python3 scripts/check_metal_variants.py <build directory>
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

# All three sample the base texture (0). Combining the wave atlas (7) and
# surface material (12) in one shader has broken pipeline creation on Metal.
EXPECTED = {"world": {0, 12}, "waves": {0, 7}, "fountain": {0}}
# Where a build directory keeps the headers made by cmake/shaders.cmake.
SHADERS = Path("src/render/shaders/mm6r/shaders")


def shader_bytes(header: Path) -> bytes:
    # shaderc --bin2c adds an ASCII preview after each row of bytes.
    rows = re.sub(rb"//[^\n]*", b"", header.read_bytes())
    return bytes(int(h, 16) for h in re.findall(rb"0x([0-9a-fA-F]{2})", rows))


def texture_slots(header: Path) -> set[int]:
    shader = shader_bytes(header)
    if not shader.startswith(b"FSH"):
        raise ValueError(f"{header}: expected a bgfx fragment shader")
    # Unused sampler names can still appear in the blob's metadata. Read
    # only the actual texture arguments of the generated Metal function.
    return {int(n) for n in re.findall(rb"\[\[\s*texture\s*\(\s*(\d+)\s*\)\s*\]\]", shader)}


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    root = Path(sys.argv[1]) / SHADERS
    for variant, expected in EXPECTED.items():
        suffix = "" if variant == "world" else f"_{variant}"
        header = root / variant / f"fs_world{suffix}_metal.h"
        actual = texture_slots(header) & {0, 7, 12}
        if actual != expected:
            raise ValueError(f"{header}: expected texture slots {sorted(expected)}, got {sorted(actual)}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        sys.exit(str(error))
