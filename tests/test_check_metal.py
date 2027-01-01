"""Check what the Metal check reports, skips and fails, without a Mac."""

from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import check_metal
from check_metal_variants import SHADERS, shader_bytes

CODE = b"#include <metal_stdlib>\nfragment void made() {}\n"

# Stands in for the test program. Its first argument says how it behaves.
TESTS = """
import os, pathlib, sys
ran, code, group = sys.argv[1], int(sys.argv[2]), sys.argv[3]
assert "--no-skip=true" in sys.argv
views = pathlib.Path(os.environ["MM6R_RENDER_SAMPLES"])
(views / (group.split("=")[1].split(":")[0] + ".png")).touch()
print(f"[doctest] test cases:  {ran} |  {ran} passed | 0 failed | 9 skipped")
sys.exit(code)
"""


def shader(code=CODE, names=(b"u_light", b"s_texture")):
    """A fragment shader as shaderc writes it: see test_shader_blob.cpp."""
    uniforms = b"".join(bytes([len(name)]) + name + bytes(range(10)) for name in names)
    size = len(code).to_bytes(4, "little")
    return b"FSH\x0b" + bytes(8) + len(names).to_bytes(2, "little") + uniforms + size + code + bytes(4)


class CheckMetal(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.build = Path(folder.name)
        self.views = self.build / "views"
        self.views.mkdir()
        self.outputs = self.build / "outputs"
        self.compiled = []
        for name in ("sky/fs_sky", "sky/vs_sky", "world/fs_world"):
            self.header(name, shader(CODE + name.encode()))

    def header(self, name, data):
        path = self.build / SHADERS / f"{name}_metal.h"
        path.parent.mkdir(parents=True, exist_ok=True)
        rows = [data[i:i + 16] for i in range(0, len(data), 16)]
        # The preview of a row can look like a byte itself.
        text = "".join("\t" + "".join(f"0x{b:02x}, " for b in row) + "// 0x41\n" for row in rows)
        path.write_text("static const uint8_t made[] =\n{\n" + text + "};\n")
        return path

    def compiler(self, *broken, silent=False):
        """xcrun that refuses the sources with these names."""

        def run(command, **_):
            source, output = Path(command[-3]), Path(command[-1])
            self.compiled.append(source.stem)
            if any(name in source.stem for name in broken):
                return subprocess.CompletedProcess(command, 1, "", f"{source.name}:3: error: made up")
            if not silent:
                output.write_bytes(source.read_bytes())
            return subprocess.CompletedProcess(command, 0, "", "")

        return patch("check_metal.subprocess.run", run)

    def check(self, *, device="Made GPU", ran=3, code=0):
        """Run the whole check. Returns its exit code or error, and its words."""
        program = self.build / "tests.py"
        program.write_text(TESTS)
        real = check_metal.passes

        def passes(_, group, views):
            return real([sys.executable, str(program), str(ran), str(code)], group, views)

        words = StringIO()
        probe = {"side_effect": device} if isinstance(device, Exception) else {"return_value": device}
        with (
            patch.object(sys, "argv", ["check_metal.py", str(self.build), str(self.views)]),
            patch.dict(os.environ, {"GITHUB_OUTPUT": str(self.outputs)}),
            patch("check_metal.metal_device", **probe),
            patch("check_metal.passes", passes),
            redirect_stdout(words),
            redirect_stderr(words),
        ):
            try:
                result = check_metal.main()
            except ValueError as error:
                result = str(error)
        return result, words.getvalue()

    def test_source(self):
        made = shader()
        path = self.header("made/fs_made", made)
        self.assertEqual(shader_bytes(path), made)
        self.assertEqual(check_metal.metal_source(made), CODE)
        self.assertEqual(check_metal.metal_source(shader(names=())), CODE)
        # Cut short, of another layout, or without any code of Metal's.
        for bad in (made[:-5], made[:20], b"", shader(b"void main() {}"), made[:12] + b"\1\0" + made[14:]):
            with self.assertRaises(ValueError):
                check_metal.metal_source(bad)

    def test_all_is_there(self):
        with self.compiler():
            result, words = self.check()
        self.assertEqual(result, 0)
        self.assertEqual(sorted(self.compiled),
                         ["probe", "sky-fs_sky_metal", "sky-vs_sky_metal", "world-fs_world_metal"])
        self.assertIn("::notice title=Metal::3 shaders compiled", words)
        self.assertIn("::notice title=Metal::Test scenes drawn on Made GPU", words)
        self.assertNotIn("::warning", words)
        self.assertEqual(self.outputs.read_text(), "drawn=true\n")
        self.assertEqual({p.name for p in self.views.iterdir()}, {"Metal.png", "Visual scene.png"})

    def test_no_compiler(self):
        # Without the compiler the GPU is still put to work.
        with self.compiler("probe"):
            result, words = self.check()
        self.assertEqual(result, 0)
        self.assertEqual(self.compiled, ["probe"])
        self.assertIn("::warning title=Metal::3 shaders not compiled", words)
        self.assertIn("made up", words)
        self.assertIn("drawn on Made GPU", words)

    def test_no_device(self):
        with self.compiler():
            result, words = self.check(device=check_metal.Missing("no Metal device"))
        self.assertEqual(result, 0)
        self.assertIn("::warning title=Metal::Nothing drawn: no Metal device", words)
        self.assertNotIn("Test scenes drawn", words)
        self.assertFalse(self.outputs.exists())
        self.assertFalse(list(self.views.iterdir()))

    def test_broken_shader(self):
        with self.compiler("fs_sky", "fs_world"):
            result, words = self.check()
        self.assertIn("sky-fs_sky_metal, world-fs_world_metal", result)
        self.assertIn("world-fs_world_metal.metal:3: error", words)
        self.assertFalse(self.outputs.exists())

    def test_compiler_writes_nothing(self):
        # It claims success and leaves no output: not a compiler to trust.
        with self.compiler(silent=True):
            result, words = self.check()
        self.assertEqual(result, 0)
        self.assertIn("::warning title=Metal::3 shaders not compiled", words)

    def test_unreadable_shaders(self):
        # Nobody may mistake these for a missing compiler.
        self.header("sky/fs_sky", shader(b"void main() {}"))
        with self.compiler("probe"):
            self.assertIn("fs_sky_metal.h", self.check()[0])
        for path in list((self.build / SHADERS).glob("*/*")):
            path.unlink()
        with self.compiler("probe"):
            self.assertIn("no generated Metal shaders", self.check()[0])

    def test_failing_tests(self):
        # Both groups run, and CI keeps the views that were drawn.
        for ran, code in ((3, 1), (3, -6), (0, 0)):
            with self.subTest(ran=ran, code=code), self.compiler():
                result, words = self.check(ran=ran, code=code)
                self.assertEqual(result, "Failed on Made GPU: Metal:*, Visual scene:*")
                self.assertNotIn("Test scenes drawn", words)
                self.assertEqual(len(list(self.views.iterdir())), 2)
                self.assertIn("drawn=true\n", self.outputs.read_text())


if __name__ == "__main__":
    unittest.main()
