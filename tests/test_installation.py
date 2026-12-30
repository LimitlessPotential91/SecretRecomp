"""Asset-free installation and recovery tests using synthetic file trees."""
from contextlib import ExitStack
import hashlib
import json
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch

import builder
import installation as setup


class InstallationTests(unittest.TestCase):
    def setUp(self):
        scope = ExitStack()
        self.addCleanup(scope.close)
        self.root = Path(scope.enter_context(tempfile.TemporaryDirectory()))
        self.source = self.root / "input"
        self.local = self.root / "private"
        self.out = self.root / "build"
        self.out.mkdir()
        self.local.mkdir()
        for name in (*setup.SYSTEM, "files/test"):
            path = self.source / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"fixture")
        self.boot = self.source / "sys/boot.bin"
        self.boot.write_bytes(b"RSRE8P" + bytes(18) + bytes.fromhex("5d1c9ea3"))
        fingerprint = hashlib.sha256()
        for name in sorted([*setup.SYSTEM, "files/test"]):
            fingerprint.update(name.encode() + b"\0" + hashlib.sha256((self.source / name).read_bytes()).digest())
        scope.enter_context(patch.object(setup, "GAME", fingerprint.hexdigest()))
        for name, value in (("LOCAL", self.local), ("OUT", self.out), ("DISC", self.out / "game")):
            scope.enter_context(patch.object(builder, name, value))
        self.prepare = scope.enter_context(patch.object(builder, "prepare"))
        self.engine = scope.enter_context(patch.object(setup, "engine"))
        self.compiler = scope.enter_context(patch.object(builder, "compile_game", side_effect=self.compile))
        self.check = scope.enter_context(patch.object(builder, "check_game"))

    @staticmethod
    def compile(log, engine, game, out, progress):
        for name in (builder.PROGRAM, builder.TITLE):
            (out / name).write_bytes(b"new")

    def build(self, folder, **kwargs):
        builder.build(folder, log=lambda _: None, auto=True, **kwargs)

    def test_full_import_and_rebuild_exclude_sidecars(self):
        (self.source / "unrelated.txt").write_text("private")
        self.build(self.source)
        self.assertTrue(builder.installed())
        self.assertFalse((builder.DISC / "unrelated.txt").exists())
        self.assertTrue((self.source / "unrelated.txt").exists())
        self.assertEqual(self.compiler.call_count, 1)
        (self.out / "PCSettings.ini").write_text("bindings")
        with self.assertRaisesRegex(ValueError, "existing installation"):
            self.build(self.source)
        self.build(None)
        self.check.assert_called_with(builder.DISC)
        self.assertEqual((self.out / "PCSettings.ini").read_text(), "bindings")
        self.assertEqual(self.compiler.call_count, 2)
        self.assertFalse((self.local / "pending-install").exists())

    def test_iso_pair_uses_same_validation_and_never_probes_tool(self):
        image = self.root / "disc & name.ISO"
        image.write_bytes(self.boot.read_bytes() + bytes(230))
        with patch.object(builder.external, "probe") as probe:
            self.build(image, paired=self.source)
            self.assertTrue(builder.installed())
            self.assertTrue(image.exists())
            probe.assert_not_called()

    def test_invalid_input_never_installs_dependencies(self):
        for suffix in (".iso", ".rvz"):
            image = self.root / ("bad" + suffix)
            image.touch()
            with self.assertRaises(ValueError):
                self.build(image)
        for header in (b"", b"RSRP8P\0\0", b"RSRE8P\0\1"):
            self.boot.write_bytes(header + bytes(16) + bytes.fromhex("5d1c9ea3"))
            with self.assertRaisesRegex(ValueError, "revision 0"):
                self.build(self.source)
        builder.DISC.mkdir()
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            self.build(None)
        self.prepare.assert_not_called()
        self.engine.assert_not_called()

    def test_bad_file_or_link_fails_before_build(self):
        item = self.source / "files/test"
        item.write_bytes(b"modified")
        with self.assertRaisesRegex(ValueError, "damaged"):
            self.build(self.source)
        self.assertFalse(builder.DISC.exists())
        self.prepare.assert_not_called()
        item.unlink()
        try:
            item.symlink_to(self.boot)
        except OSError:
            self.skipTest("Link creation unavailable")
        with self.assertRaisesRegex(ValueError, "without links"):
            self.build(self.source)
        self.prepare.assert_not_called()

    def test_failed_and_cancelled_build_preserve_existing_game(self):
        self.build(self.source)
        program = self.out / builder.PROGRAM
        program.write_bytes(b"original")
        self.compiler.side_effect = RuntimeError("compiler error")
        with self.assertRaisesRegex(RuntimeError, "compiler error"):
            self.build(None)
        self.assertIn("compiler error", (self.local / "build.log").read_text())
        cancel = threading.Event()
        self.compiler.side_effect = lambda *args: cancel.set()
        with self.assertRaises(builder.Cancelled):
            self.build(None, cancel=cancel)
        self.assertEqual(program.read_bytes(), b"original")
        self.assertFalse((self.local / "pending-install").exists())
        self.compiler.side_effect = self.compile
        self.build(None)
        self.assertEqual(program.read_bytes(), b"new")

    def test_promotion_cannot_overwrite_profile(self):
        settings = self.out / "PCSettings.ini"
        settings.write_text("saved bindings")
        pending = self.local / "pending-install/new"
        pending.mkdir(parents=True)
        (pending / settings.name).write_text("unexpected")
        with self.assertRaisesRegex(ValueError, "Unexpected"):
            setup.publish(self.local, self.out)
        self.assertEqual(settings.read_text(), "saved bindings")

    def test_prepare_lock_and_crash_recovery(self):
        with setup.exclusive(self.local), self.assertRaisesRegex(RuntimeError, "Another"):
            self.build(self.source)
        pending = self.local / "pending-install"
        (pending / "new").mkdir(parents=True)
        (pending / "old").mkdir()
        (pending / "moves.json").write_text(json.dumps([builder.PROGRAM, builder.TITLE]))
        (pending / "old" / builder.PROGRAM).write_text("working")
        (self.out / builder.PROGRAM).write_text("replacement")
        (pending / "new" / builder.TITLE).write_text("waiting")
        (self.out / builder.TITLE).write_text("existing")
        setup.recover(self.local, self.out)
        self.assertEqual((self.out / builder.PROGRAM).read_text(), "working")
        self.assertEqual((self.out / builder.TITLE).read_text(), "existing")
        self.assertFalse(pending.exists())


class EngineTests(unittest.TestCase):
    def test_local_cache_is_verified_and_unlisted_helpers_never_run(self):
        with tempfile.TemporaryDirectory() as folder:
            local = Path(folder)
            pins = local / "manifest"
            pins.write_text(json.dumps({"translate/emit.py": hashlib.sha256(b"good").hexdigest()}))
            cache = local / "wii-recomp/recomp/translate"
            cache.mkdir(parents=True)
            (cache / "emit.py").write_bytes(b"good")
            (cache / "other.py").touch()
            with patch.object(setup, "PINS", pins), patch.object(setup.dependencies, "download") as fetch:
                root = setup.engine(local, lambda _: None)
                self.assertFalse((root / "translate/other.py").exists())
                fetch.assert_not_called()
                (root / "translate/emit.py").write_bytes(b"wrong")
                (cache / "emit.py").unlink()
                fetch.side_effect = RuntimeError("checksum failure")
                with self.assertRaisesRegex(RuntimeError, "checksum failure"):
                    setup.engine(local, lambda _: None)
                self.assertTrue(fetch.call_args.args[0].endswith("/recomp/translate/emit.py"))
