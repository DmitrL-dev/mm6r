"""Check both player package layouts without game data."""

from io import BytesIO
from pathlib import Path
import stat
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import warnings
import wave
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from check_package import check_archive
from package import SCENE_SOUNDS, valid_sound
from package_macos import WORLD_RESOURCES, resources, verify_resources


def sound(frames=1, rate=22050):
    buffer = BytesIO()
    with wave.open(buffer, "wb") as target:
        target.setparams((1, 2, rate, 0, "NONE", ""))
        target.writeframes(bytes(2 * frames))
    return buffer.getvalue()


MAC_PROGRAM = "mm6r.app/Contents/MacOS/mm6r"
MAC_ROOT = "mm6r.app/Contents/Resources/"
BEDROCK = "ui/images/bedrock.png"
FACE_ATLASES = ("ui/images/resident_faces.png", "ui/images/resident_faces_extra.png")
MAC_RESOURCES = ("rules/mm6.json", "ui/visits.json", "ui/stories/last_post.json",
                 "ui/stories/neighbours.json", "ui/stories/thaw.json", BEDROCK, *FACE_ATLASES)


def check(program, root, sounds, *, omit=None, link=None, empty=None):
    with zipfile.ZipFile(BytesIO(), "w") as archive:
        archive.writestr(program, b"test")
        if program.endswith("/Contents/MacOS/mm6r"):
            for name in MAC_RESOURCES:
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

    def test_macos_required_images(self):
        for name in (BEDROCK, *FACE_ATLASES):
            self.assertTrue((ROOT / name).is_file(), name)
            index = b"".join(path.encode() + b"\0" for path in sorted(WORLD_RESOURCES - {name}))
            with self.subTest(omit=name), TemporaryDirectory() as folder:
                with patch("package_macos.subprocess.check_output", return_value=index):
                    with self.assertRaises(SystemExit) as failure:
                        resources(Path(folder))
                self.assertIn(name, str(failure.exception))
                self.assertFalse(list(Path(folder).iterdir()))

    def test_macos_bedrock_substitution(self):
        with TemporaryDirectory() as folder:
            path = Path(folder) / "texture.zip"
            for source in (BEDROCK, "ui/images/quarry.png"):
                with zipfile.ZipFile(path, "w") as archive:
                    archive.write(ROOT / source, MAC_ROOT + BEDROCK)
                if source == BEDROCK:
                    verify_resources(path, [BEDROCK])
                else:
                    with self.assertRaises(SystemExit) as failure:
                        verify_resources(path, [BEDROCK])
                    self.assertIn(BEDROCK, str(failure.exception))

    def test_renamed_macos_bundle(self):
        sounds = [(key, sound()) for key in sorted(SCENE_SOUNDS)]
        contents = "Горы и Море 東京.APP/Contents/"
        program, root = contents + "MacOS/mm6r", contents + "Resources/"
        self.assertEqual(check(program, root, sounds), [])
        problems = check(program, root, sounds, omit=BEDROCK)
        self.assertTrue(any(root + BEDROCK in problem for problem in problems))
        self.assertTrue(check(program, root, []))

    def test_macos_resources(self):
        sounds = [(key, sound()) for key in sorted(SCENE_SOUNDS)]
        self.assertEqual(len(sounds), 21)
        self.assertEqual(check(MAC_PROGRAM, MAC_ROOT, sounds), [])
        for name in MAC_RESOURCES:
            for defect in ("omit", "link", "empty"):
                with self.subTest(name=name, defect=defect):
                    problems = check(MAC_PROGRAM, MAC_ROOT, sounds, **{defect: name})
                    self.assertTrue(any(MAC_ROOT + name in problem for problem in problems))
            with self.subTest(duplicate=name):
                self.assertTrue(check(MAC_PROGRAM, MAC_ROOT, sounds + [(name, b"{}")]))
            with self.subTest(case_duplicate=name):
                problems = check(MAC_PROGRAM, MAC_ROOT, sounds + [(name.upper(), b"{}")])
                self.assertTrue(any(MAC_ROOT + name in problem for problem in problems))
        self.assertEqual(check("readme.txt", "", []), [])


if __name__ == "__main__":
    unittest.main()
