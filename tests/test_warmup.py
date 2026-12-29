"""Asset-free launcher protocol, cancellation and error tests."""
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import MagicMock, patch

import builder


class WarmupTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        (self.root / builder.PROGRAM).write_bytes(b"SR-WARM ")
        (self.root / builder.TITLE).touch()
        self.child = MagicMock()
        self.child.__enter__.return_value = self.child
        self.child.poll.return_value = None
        self.child.wait.return_value = 0
        self.job = builder.Warmup()
        self.events = []
        for mock in (patch.object(builder, "LOCAL", self.root), patch.object(builder, "OUT", self.root),
                     patch.object(builder, "check_game"), patch.object(builder.subprocess, "Popen", return_value=self.child)):
            self.popen = mock.start()
            self.addCleanup(mock.stop)

    def warm(self, lines):
        self.child.stdout = io.StringIO(lines)
        return self.job.run(lambda *step: self.events.append(step))

    def test_progress_and_cache_hit(self):
        text = self.warm("SR-WARM recipes 0 15\nSR-WARM stages 2 3\nSR-WARM pipelines 3 7\nSR-WARM ready 5 9\n")
        self.assertIn("15 local recipes", text)
        self.assertIn("5 shader stages and 9 pipelines", text)
        self.assertEqual([step[1:] for step in self.events], [(0, 15), (2, 3), (3, 7)])
        self.assertIn("up to date", self.warm("SR-WARM current 1 1\n"))
        self.assertIn("No local recipes", self.warm("SR-WARM ready 3 7\n"))

    def test_never_runs_legacy_game(self):
        (self.root / builder.PROGRAM).write_bytes(b"older build")
        with self.assertRaisesRegex(RuntimeError, "Build Game"):
            self.warm("")
        self.popen.assert_not_called()

    def test_cancel_before_or_during_compilation(self):
        self.job.cancel()
        self.assertIsNone(self.warm(""))
        self.popen.assert_not_called()
        self.job = builder.Warmup()
        self.child.stdout = io.StringIO("SR-WARM stages 1 2\n")
        self.assertIsNone(self.job.run(lambda *_: self.job.cancel()))
        self.child.terminate.assert_called_once()
        self.child.wait.assert_called_once()

    def test_failed_or_incomplete_child_never_reports_ready(self):
        with self.assertRaisesRegex(RuntimeError, "driver unavailable"):
            self.warm("driver unavailable\n")
        self.child.wait.return_value = 10
        with self.assertRaisesRegex(RuntimeError, "exit 10"):
            self.warm("SR-WARM ready 2 7\n")

    def test_interrupt_stops_worker_before_leaving_context(self):
        self.child.stdout = io.StringIO("SR-WARM device 0 1\n")
        with self.assertRaises(KeyboardInterrupt):
            self.job.run(MagicMock(side_effect=KeyboardInterrupt))
        self.child.terminate.assert_called_once()
        self.assertIsNone(self.job.process)
