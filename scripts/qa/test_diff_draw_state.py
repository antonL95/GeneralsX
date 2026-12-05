import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


class DrawStateDiffTest(unittest.TestCase):
    comparator = Path(__file__).with_name("diff_draw_state.py")

    def row(self, draw="terrain/base/2", blend=False, target="BGRA8_UNORM"):
        return {
            "frame": 62,
            "owner": "W3DRetailTerrain.cpp:drawRetailTerrain",
            "draw": draw,
            "state": {
                "blend": {"enabled": blend},
                "target": {"format": target},
            },
        }

    def compare(self, reference, candidate):
        with tempfile.TemporaryDirectory() as folder:
            paths = [Path(folder) / name for name in ("expected.jsonl", "actual.jsonl")]
            for path, rows in zip(paths, (reference, candidate)):
                path.write_text("".join(json.dumps(row) + "\n" for row in rows), encoding="utf-8")
            return subprocess.run(
                [sys.executable, str(self.comparator), *(str(path) for path in paths)],
                capture_output=True,
                text=True,
            )

    def test_equal_records_ignore_file_order(self):
        rows = [self.row(), self.row(draw="terrain/base/3")]
        result = self.compare(rows, rows[::-1])
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("EQUAL draws=2", result.stdout)

    def test_blend_mutation_reports_only_its_field(self):
        result = self.compare([self.row()], [self.row(blend=True)])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertEqual(
            result.stdout.splitlines(),
            ["FAIL\t62\tW3DRetailTerrain.cpp:drawRetailTerrain\tterrain/base/2\tblend.enabled\tfalse\ttrue"],
        )

    def test_srgb_mutation_reports_the_target_format(self):
        result = self.compare([self.row()], [self.row(target="BGRA8_SRGB")])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn('\ttarget.format\t"BGRA8_UNORM"\t"BGRA8_SRGB"', result.stdout)

    def test_missing_draw_reports_its_owner(self):
        result = self.compare([self.row()], [])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("W3DRetailTerrain.cpp:drawRetailTerrain\tterrain/base/2\tdraw\t<present>\t<missing>", result.stdout)

    def test_missing_field_cannot_match(self):
        missing = self.row()
        del missing["state"]["target"]
        result = self.compare([self.row()], [missing])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn('\ttarget.format\t"BGRA8_UNORM"\t<missing>', result.stdout)

    def test_duplicate_draw_is_ambiguous(self):
        result = self.compare([self.row()], [self.row(), self.row(blend=True)])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("\tdraw\t<present>\t<ambiguous:2>", result.stdout)

    def test_empty_captures_cannot_pass(self):
        result = self.compare([], [])
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("\tcapture\t<draw records>\t<empty>", result.stdout)


if __name__ == "__main__":
    unittest.main()
