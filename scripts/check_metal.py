#!/usr/bin/env python3
"""Compile the generated Metal shaders and draw the test scenes with them.

    python3 scripts/check_metal.py <build directory> <directory for the views>

A hosted Mac can lack Xcode's Metal compiler, or a Metal device with a desktop
to open a window on. What it lacks is reported as a warning on the page of the
run. Whatever it has must pass.
"""

from __future__ import annotations

import ctypes
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from check_metal_variants import SHADERS, shader_bytes

# If even this does not compile, the compiler is at fault and not a shader.
PROBE = "#include <metal_stdlib>\nfloat probe(float x) { return metal::fract(x); }\n"

# Each group runs in a process of its own, with a fresh graphics context.
GROUPS = ("Metal:*", "Visual scene:*")


class Missing(Exception):
    """What this machine lacks to draw with Metal."""


def report(level: str, text: str) -> None:
    """Show one line on the page of the run: a `notice`, `warning` or `error`."""
    print(f"::{level} title=Metal::{' '.join(text.split())}", flush=True)


def metal_source(shader: bytes) -> bytes:
    """The Metal code in the output of bgfx's shaderc, where bgfx looks for it."""

    def number(at: int, size: int) -> int:
        return int.from_bytes(shader[at:at + size], "little")

    at = 14  # after the kind, two hashes and the number of uniforms
    for _ in range(number(12, 2)):
        at += 1 + number(at, 1) + 10  # the name with its length, ten bytes more
    start = at + 4
    end = start + number(at, 4)
    code = shader[start:end]
    if b"<metal_stdlib>" not in code or shader[end:end + 1] != b"\0":
        raise ValueError("no Metal code where bgfx looks for it")
    return code


def compile_metal(source: Path) -> str:
    """Compile a file. Returns what went wrong, or nothing."""
    output = source.with_suffix(".air")
    result = subprocess.run(
        ["xcrun", "--sdk", "macosx", "metal", "-c", str(source), "-o", str(output)],
        capture_output=True,
        text=True,
    )
    if result.returncode == 0 and output.is_file():
        return ""
    return result.stderr.strip() or f"exit code {result.returncode} and no message"


def check_shaders(build: Path) -> None:
    headers = sorted((build / SHADERS).glob("*/*_metal.h"))
    if not headers:
        raise ValueError(f"{build}: no generated Metal shaders")
    with tempfile.TemporaryDirectory() as folder:
        sources = []
        for header in headers:
            source = Path(folder) / f"{header.parent.name}-{header.stem}.metal"
            try:
                source.write_bytes(metal_source(shader_bytes(header)))
            except ValueError as error:
                raise ValueError(f"{header}: {error}") from error
            sources.append(source)
        probe = Path(folder) / "probe.metal"
        probe.write_text(PROBE)
        if problem := compile_metal(probe):
            report("warning", f"{len(sources)} shaders not compiled, no working compiler: {problem}")
            return
        with ThreadPoolExecutor(os.cpu_count()) as pool:
            problems = dict(zip(sources, pool.map(compile_metal, sources)))
    failed = {source.stem: problem for source, problem in problems.items() if problem}
    if failed:
        print("\n".join(failed.values()), file=sys.stderr)
        raise ValueError("Shaders that do not compile for Metal: " + ", ".join(failed))
    report("notice", f"{len(sources)} shaders compiled")


def metal_device() -> str:
    """The name of the GPU that the engine will draw with."""
    # Ask the system and not the engine: on a Mac that has all of this, an
    # engine that does not start is a defect.
    frameworks = "/System/Library/Frameworks"
    graphics = ctypes.CDLL(f"{frameworks}/CoreGraphics.framework/CoreGraphics")
    graphics.CGSessionCopyCurrentDictionary.restype = ctypes.c_void_p
    if not graphics.CGSessionCopyCurrentDictionary():
        raise Missing("no desktop session")
    displays = ctypes.c_uint32()
    graphics.CGGetOnlineDisplayList(0, None, ctypes.byref(displays))
    if not displays.value:
        raise Missing("no display")
    metal = ctypes.CDLL(f"{frameworks}/Metal.framework/Metal")
    metal.MTLCreateSystemDefaultDevice.restype = ctypes.c_void_p
    device = metal.MTLCreateSystemDefaultDevice()
    if not device:
        raise Missing("no Metal device")

    objc = ctypes.CDLL("/usr/lib/libobjc.A.dylib")
    objc.sel_registerName.restype = ctypes.c_void_p
    objc.sel_registerName.argtypes = [ctypes.c_char_p]

    def send(receiver, message: bytes, result):
        call = ctypes.CFUNCTYPE(result, ctypes.c_void_p, ctypes.c_void_p)(("objc_msgSend", objc))
        return call(receiver, objc.sel_registerName(message))

    return send(send(device, b"name", ctypes.c_void_p), b"UTF8String", ctypes.c_char_p).decode()


def passes(program: list[str], group: str, views: Path) -> bool:
    """Run a group of tests, the opt-in ones too. Print each line as it comes."""
    command = [*program, f"--test-case={group}", "--no-skip=true", "-r=console,trace"]
    environment = {**os.environ, "MM6R_RENDER_SAMPLES": str(views)}
    ran = 0
    with subprocess.Popen(
        command, env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace"
    ) as tests:
        for line in tests.stdout:
            print(line, end="", flush=True)
            if summary := re.search(r"test cases:\s*(\d+)\s*\|", line):
                ran = int(summary[1])
    # doctest is content when no test has the name. This check is not.
    print(f"{group} ran {ran} tests, exit code {tests.returncode}", flush=True)
    return tests.returncode == 0 and ran > 0


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    build, views = Path(sys.argv[1]), Path(sys.argv[2])
    check_shaders(build)
    try:
        device = metal_device()
    except Missing as lack:
        report("warning", f"Nothing drawn: {lack}")
        return 0
    # Views of a failing run are worth keeping too, so tell CI beforehand.
    if output := os.environ.get("GITHUB_OUTPUT"):
        with open(output, "a", encoding="utf-8") as file:
            file.write("drawn=true\n")
    program = [str(build / "tests" / "mm6r_tests")]
    failed = [group for group in GROUPS if not passes(program, group, views)]
    if failed:
        raise ValueError(f"Failed on {device}: {', '.join(failed)}")
    report("notice", f"Test scenes drawn on {device}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        report("error", str(error))
        sys.exit(1)
