import unittest

from frametimes import displays, gameplay, summary


class FrametimeTests(unittest.TestCase):
    def test_lows_use_mean_of_slowest_intervals(self):
        s = summary([10] * 990 + [40] * 9 + [100], 60)
        self.assertAlmostEqual(s["low1"], 1000 / 46)
        self.assertEqual(s["low01"], 10)
        self.assertEqual((s["p99"], s["stutters"]), (10, 10))
        self.assertEqual(summary([25], 60)["stutters"], 1)

    def test_display_repeats_across_game_frames(self):
        rows = [dict(display_intervals_ms=span, display_samples_lost="0")
                for span in ("16r 17 16r", "16r 18 17 16r")]
        self.assertEqual(displays(rows), ([16, 17, 16, 16, 18, 17, 16], [50, 17]))
        rows[-1]["display_samples_lost"] = "1"
        with self.assertRaises(ValueError):
            displays(rows)

    def test_entry_precedes_label_and_pause_ends_sample(self):
        game = "Gameplay or 3D scene"
        rows = [dict(scene=s) for s in ("Boot", "Movie", game, game, "Pause", game)]
        self.assertEqual(gameplay(rows, 0, 0), rows[1:3])
        self.assertEqual(gameplay(rows, 1, 1), rows[2:3])
        with self.assertRaises(ValueError):
            gameplay(rows, 0, 3)
