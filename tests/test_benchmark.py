"""Check the offscreen test route without reading a game or a real save."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from benchmark import ruin_navigation


class RuinRouteTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.work = Path(temp.name)
        self.log = self.work / ".config/SecretRecomp/performance-test.csv"
        self.log.parent.mkdir(parents=True)

    def test_starts_from_last_world_preview(self):
        for index, moves in [(0, ["left"] * 4), (2, ["left"] * 2),
                             (4, []), (6, ["right"] * 2)]:
            with self.subTest(index=index):
                self.log.write_text(f"1,movie_test_01.sfv,\n2,movie_test_{index:02}.sfv,\n")
                self.assertEqual([key for key, _ in ruin_navigation(self.work)], moves)

    def test_requires_world_preview(self):
        self.log.write_text("1,other.sfv,\n")
        with patch("benchmark.time.sleep"), self.assertRaisesRegex(RuntimeError, "preview"):
            ruin_navigation(self.work)


if __name__ == "__main__":
    unittest.main()
