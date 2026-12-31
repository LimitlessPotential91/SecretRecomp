"""Synthetic inputs only. No real utility, image or executable is needed."""
from contextlib import ExitStack
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import external


class ExternalTests(unittest.TestCase):
    def setUp(self):
        scope = ExitStack()
        self.addCleanup(scope.close)
        self.patch = lambda *a, **kw: scope.enter_context(patch(*a, **kw))
        self.root = Path(scope.enter_context(tempfile.TemporaryDirectory(prefix="input $ & ' ")))
        self.local = self.root / "private"
        self.local.mkdir()
        self.pending = self.local / "pending-install"
        self.pending.mkdir()
        self.tool = self.root / external.ASSET
        payload = b"synthetic utility"
        self.tool.write_bytes(payload)
        self.tool.chmod(0o755)
        self.patch("external.SIZE", len(payload))
        self.patch("external.DIGEST", hashlib.sha256(payload).hexdigest())
        scope.enter_context(patch.dict(os.environ, PATH=str(self.root), TEST_SECRET="ignored"))
        self.patch("external.Path.home", return_value=self.root)
        self.run = self.patch("external.subprocess.run")
        self.run.return_value = subprocess.CompletedProcess([], 0, b"nodtool " + external.VERSION.encode() + b"\n")
        self.popen = self.patch("external.subprocess.Popen")
        self.process = self.popen.return_value
        self.process.poll.return_value = 0
        self.process.wait.return_value = 0

    def image(self, suffix=".rvz", disc_id=b"RSRE8P\0\0"):
        data = bytearray(256)
        offset = 0
        if suffix.lower() == ".rvz":
            data[:4] = b"RVZ\x01"
            offset = 0x58
        data[offset:offset+8] = disc_id
        data[offset+24:offset+28] = bytes.fromhex("5d1c9ea3")
        path = self.root / ("A & B" + suffix)
        path.write_bytes(data)
        return path

    def approved(self):
        image = self.image()
        self.patch("external.RVZ_SIZE", image.stat().st_size)
        self.patch("external.RVZ_SHA256", hashlib.sha256(image.read_bytes()).hexdigest())
        return image

    def test_local_detection_never_executes_candidates(self):
        self.assertEqual(external.discover(self.local), self.tool)
        self.tool.unlink()
        self.assertIsNone(external.discover(self.local))
        self.tool.write_bytes(b"untrusted")
        with self.assertRaisesRegex(ValueError, "compatible"):
            external.discover(self.local)
        self.run.assert_not_called()
        self.popen.assert_not_called()

    def test_downloads_detection_and_actual_platform_banner(self):
        downloads = self.root / "Downloads"
        downloads.mkdir()
        tool = self.tool.rename(downloads / self.tool.name)
        self.assertEqual(external.discover(self.local), tool)
        self.run.assert_not_called()
        self.run.return_value.stdout = f"{tool.name} {external.VERSION} {'a'*40}\n".encode()
        external.save(self.local, tool)
        self.run.return_value.stdout = f"other-tool {external.VERSION}\n".encode()
        with self.assertRaisesRegex(ValueError, "version"):
            external.probe(tool, self.local)

    def test_save_change_and_recheck(self):
        external.save(self.local, self.tool)
        self.assertEqual(self.run.call_args.args[0], [self.tool, "--version"])
        moved = self.root / ("tool $x; & name" + self.tool.suffix)
        self.tool.rename(moved)
        with self.assertRaisesRegex(ValueError, "Cannot read"):
            external.discover(self.local)
        external.save(self.local, moved)
        self.assertEqual(external.discover(self.local), moved)
        self.assertEqual(json.loads((self.local / external.SETTINGS).read_bytes()), str(moved))
        moved.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "changed"):
            external.discover(self.local)
        self.assertEqual(self.run.call_count, 2)

    def test_reject_invalid_paths_and_malformed_preferences(self):
        for path in (self.root, self.root / "absent", Path("relative")):
            with self.assertRaises(ValueError):
                external.save(self.local, path)
        if external.WINDOWS:
            (self.root / "unexpected.DlL").touch()
            with self.assertRaisesRegex(ValueError, "adjacent DLLs"):
                external.probe(self.tool, self.local)
        else:
            link = self.root / "linked"
            link.symlink_to(self.tool)
            self.tool.chmod(0o777)
            for path in (link, self.tool):
                with self.assertRaises(ValueError):
                    external.save(self.local, path)
            self.tool.chmod(0o600)
            with self.assertRaisesRegex(ValueError, "Allow execution"):
                external.save(self.local, self.tool)
        for invalid in (b"invalid", b"{}", b"[]", b'""'):
            (self.local / external.SETTINGS).write_bytes(invalid)
            with self.assertRaises(ValueError):
                external.discover(self.local)
        self.run.assert_not_called()

    def test_version_timeout_and_replacement_failure(self):
        external.save(self.local, self.tool)
        for error in (subprocess.TimeoutExpired("test", 1), OSError()):
            self.run.side_effect = error
            with self.assertRaisesRegex(ValueError, "Could not start"):
                external.save(self.local, self.tool)
        self.run.side_effect = None
        self.run.return_value.stdout = b"nodtool 1.0"
        with self.assertRaisesRegex(ValueError, "version"):
            external.save(self.local, self.tool)
        self.assertEqual(external.discover(self.local), self.tool)

    def test_wrong_region_revision_and_damaged_header(self):
        for suffix in (".iso", ".RVZ", ".txt"):
            for disc_id in (b"RSRP8P\0\0", b"RSRE8P\0\1"):
                with self.assertRaises(ValueError):
                    external.paired_folder(self.image(suffix, disc_id), self.root)
        path = self.image()
        path.write_bytes(b"RVZ\x01")
        with self.assertRaises(ValueError):
            external.header(path)
        self.run.assert_not_called()

    def test_iso_and_other_rvz_pair_with_existing_folder(self):
        for suffix in (".iso", ".RVZ"):
            image = self.image(suffix)
            with self.assertRaises(external.NeedFolder):
                external.paired_folder(image)
            self.assertEqual(external.paired_folder(image, self.root), self.root)
        paired = image.with_suffix("")
        for name in external.installation.SYSTEM:
            dest = paired / name
            dest.parent.mkdir(exist_ok=True, parents=True)
            dest.touch()
        self.assertEqual(external.paired_folder(image), paired)
        self.run.assert_not_called()

    def test_reject_other_content_before_tool_probe(self):
        image = self.approved()
        image.write_bytes(image.read_bytes()[:-1] + b"!")
        with self.assertRaises(external.NeedFolder):
            external.extract(image, self.local, self.pending, lambda _: None)
        self.run.assert_not_called()
        self.popen.assert_not_called()

    def test_safe_arguments_private_environment_and_output(self):
        image = self.approved()
        output = self.pending / "extracted"
        output.mkdir()
        self.assertEqual(external.extract(image, self.local, self.pending, lambda _: None), output)
        args, opts = self.popen.call_args
        self.assertEqual(args[0], [self.tool, "extract", "--validate", self.pending / "input.rvz", output])
        self.assertNotIn("TEST_SECRET", opts["env"])
        self.assertFalse(opts.get("shell"))
        self.assertTrue(image.exists())

    def test_user_cancellation_reaps_only_tool(self):
        def cancel(status):
            if status is None:
                raise InterruptedError
        self.process.wait.side_effect = [subprocess.TimeoutExpired("test", 1), 0]
        self.process.poll.return_value = None
        with self.assertRaises(InterruptedError):
            external.extract(self.approved(), self.local, self.pending, cancel)
        self.process.kill.assert_called_once()
        self.assertEqual(self.process.wait.call_count, 2)
