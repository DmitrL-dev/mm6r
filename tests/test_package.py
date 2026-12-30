"""Check both player package layouts without game data."""

from io import BytesIO
from pathlib import Path
import stat
import sys
import unittest
import warnings
import wave
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from check_package import check_archive
from package import SCENE_SOUNDS, valid_sound


def sound(frames=1, rate=22050):
    buffer = BytesIO()
    with wave.open(buffer, "wb") as target:
        target.setparams((1, 2, rate, 0, "NONE", ""))
        target.writeframes(bytes(2 * frames))
    return buffer.getvalue()


MAC_PROGRAM = "mm6r.app/Contents/MacOS/mm6r"
MAC_ROOT = "mm6r.app/Contents/Resources/"
MAC_JSON = ("rules/mm6.json", "ui/visits.json", "ui/stories/last_post.json",
            "ui/stories/neighbours.json", "ui/stories/thaw.json")


def check(program, root, sounds, *, omit=None, link=None, empty=None):
    with zipfile.ZipFile(BytesIO(), "w") as archive:
        archive.writestr(program, b"test")
        if program == MAC_PROGRAM:
            for name in MAC_JSON:
                if name == omit:
                    continue
                item = zipfile.ZipInfo(root + name)
                item.create_system = 3
                item.external_attr = (stat.S_IFLNK if name == link else stat.S_IFREG) << 16
                archive.writestr(item, b"" if name == empty else b"{}")
        with warnings.catch_warnings():
            warnings.filterwarnings("ignore", "Duplicate name:", UserWarning)
            for name, data in sounds:
                archive.writestr(root + name, data)
        return check_archive(archive)


class SceneSounds(unittest.TestCase):
    def test_working_tree(self):
        sources = {p.relative_to(ROOT).as_posix() for p in (ROOT / "ui/sounds").glob("*.wav")}
        self.assertEqual(sources, SCENE_SOUNDS)
        for path in sources:
            data = (ROOT / path).read_bytes()
            self.assertTrue(valid_sound(data[:44], len(data)), path)

    def test_duration(self):
        for frames, valid in [(0, False), (1, True), (16 * 22050, True), (16 * 22050 + 1, False)]:
            data = sound(frames)
            self.assertEqual(valid_sound(data[:44], len(data)), valid)

    def test_archives(self):
        entries = [(key, sound()) for key in sorted(SCENE_SOUNDS)]
        key, data = entries[-1]
        for program, root in [("mm6r.exe", "mm6r/"), (MAC_PROGRAM, MAC_ROOT)]:
            with self.subTest(program=program):
                self.assertEqual(check(program, root, entries), [])
                self.assertTrue(check(program, root, []))
                self.assertTrue(check(program, root, entries[:-1]))
                self.assertTrue(check(program, root, entries + [(key, data)]))
                self.assertTrue(check(program, root, entries + [(key.upper(), data)]))
                self.assertTrue(check(program, root, entries + [("ui/sounds/extra.wav", data)]))
                for bad in (data[:43], data + bytes(2), sound(rate=44100), b"RIFX" + data[4:]):
                    self.assertTrue(check(program, root, entries[:-1] + [(key, bad)]))

    def test_macos_resources(self):
        sounds = [(key, sound()) for key in sorted(SCENE_SOUNDS)]
        self.assertEqual(len(sounds), 21)
        self.assertEqual(check(MAC_PROGRAM, MAC_ROOT, sounds), [])
        for name in MAC_JSON:
            for defect in ("omit", "link", "empty"):
                with self.subTest(name=name, defect=defect):
                    problems = check(MAC_PROGRAM, MAC_ROOT, sounds, **{defect: name})
                    self.assertTrue(any(MAC_ROOT + name in problem for problem in problems))
            with self.subTest(duplicate=name):
                self.assertTrue(check(MAC_PROGRAM, MAC_ROOT, sounds + [(name, b"{}")]))
        self.assertEqual(check("readme.txt", "", []), [])


if __name__ == "__main__":
    unittest.main()
