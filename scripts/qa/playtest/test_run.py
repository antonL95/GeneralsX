import importlib.util
import tempfile
import unittest
from pathlib import Path

from PIL import Image

spec = importlib.util.spec_from_file_location("playtest", Path(__file__).with_name("run.py"))
playtest = importlib.util.module_from_spec(spec)
spec.loader.exec_module(playtest)


class BlankCaptureTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.output = Path(self.directory.name)

    def tearDown(self):
        self.directory.cleanup()

    def save(self, frame, image):
        image.save(self.output / f"frame-{frame:04d}.png")

    def test_black_and_flat_frames_are_blank(self):
        self.save(20, Image.new("RGB", (64, 36)))
        self.save(21, Image.new("RGB", (64, 36), (40, 90, 30)))
        self.assertEqual(playtest.blank_captures(self.output, [20, 21]), [20, 21])

    def test_drawn_frame_is_not_blank(self):
        image = Image.new("RGB", (64, 36))
        image.putpixel((10, 5), (1, 0, 0))
        self.save(22, image)
        self.assertEqual(playtest.blank_captures(self.output, [22]), [])

    def test_only_blank_frames_are_named(self):
        drawn = Image.new("RGB", (64, 36), (12, 12, 12))
        drawn.paste((200, 180, 90), (0, 0, 32, 36))
        self.save(30, drawn)
        self.save(31, Image.new("RGB", (64, 36)))
        self.assertEqual(playtest.blank_captures(self.output, [30, 31]), [31])

    def test_render_variant_fails_on_blank_capture(self):
        self.save(40, Image.new("RGB", (64, 36)))
        original = playtest.render
        playtest.render = lambda *args: None
        try:
            with self.assertRaisesRegex(RuntimeError, "frames 40"):
                playtest.render_variant(None, self.output, None, (None, [40]), {}, (64, 36))
        finally:
            playtest.render = original


if __name__ == "__main__":
    unittest.main()
