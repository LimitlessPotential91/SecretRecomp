import json
from pathlib import Path
from hashlib import sha256
import subprocess
import tempfile
import unittest
from zipfile import ZipFile
from unittest.mock import patch

from launcher import compliance, fetch, historical, package, runtime


class ComplianceTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)

    def test_private_paths_and_disguised_data(self):
        for name in ("SecretRings.exe", "saves/c.c", "PART0003.c", "generated/foo.c",
                     "m1_part0000.c", "title.dll", "../demo.c", "/etc/demo.c", "src/icon.png",
                     "music.adx", "disc.RVZ", "keys.bin", "src/../../game.c", "src/a.c:secret"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                compliance.inspect(name, b"test")
        for payload in (b"RVZ" + bytes([1]), b"\xff", b"// binary\0", b"X" * 200,
                        b"wii_" + b"common_" + b"key = " + b"x", b"0x12," * 16, b"a1" * 16,
                        b"void f_" + b"80001234(void) {", b"cpu.lr = 0x80001234u; " + b"f_80004321();"):
            with self.subTest(size=len(payload)), self.assertRaises(ValueError):
                compliance.inspect("src/pc.c", payload)

    def test_sources_and_licences_are_checked(self):
        files = compliance.source_files()
        for name, data in files.items():
            target = self.root / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        self.assertEqual(compliance.source_files(self.root), files)
        for name in ("LICENSE", "THIRD_PARTY_NOTICES.md", "licenses/runtime/LGPL2.txt",
                     "DEPENDENCIES.md", "dependencies.py", "launcher/fetch.py", "src/prompts.c",
                     "launcher/digest.zig", "launcher/linux.c", "launcher/runtime.py", "launcher/historical.py",
                     "CORRECTIONS.md", "REVIEW.md"):
            path = self.root / name
            path.write_bytes(b"unreviewed")
            with self.assertRaises(ValueError):
                compliance.source_files(self.root)
            path.unlink()
            with self.assertRaises(ValueError):
                compliance.source_files(self.root)
            path.write_bytes(files[name])

    def test_index_scan_and_changed_import(self):
        files = compliance.source_files()
        self.assertNotIn("PROGRESS.md", files)
        for name, data in files.items():
            dest = self.root / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        subprocess.run(["git", "init", "-q"], cwd=self.root, check=True)
        src = self.root / "src/pc.c"
        src.write_bytes(files["src/pc.c"] + b"\n#include <newdependency.h>\n")
        with self.assertRaisesRegex(ValueError, "dependency imports"):
            compliance.source_files(self.root)
        src.write_bytes(b"MZ\0")
        subprocess.run(["git", "add", "src/pc.c"], cwd=self.root, check=True)
        src.write_bytes(files["src/pc.c"])
        with self.assertRaisesRegex(ValueError, "binary content"):
            compliance.source_files(self.root)
        (self.root / "image.iso").write_bytes(b"fixture")
        subprocess.run(["git", "add", "-f", "image.iso"], cwd=self.root, check=True)
        with self.assertRaisesRegex(ValueError, "Unreviewed Git paths"):
            compliance.source_files(self.root)

    def test_interpreter_exclusions(self):
        from tarfile import TarInfo
        for path in ("tcl/tk8.6/images/logo.eps", "lib/tcl9.0/cookiejar0.2/public_suffix_list.dat.gz",
                     "lib/tk9.0/images/logo.gif", "libs/python312.lib", "share/terminfo/x/xterm",
                     "Lib/ensurepip/_bundled/pip.whl", "lib/python3.12/site-packages/pip/main.py",
                     "lib/python3.12/lib-dynload/_dbm.cpython-312.so", "vcruntime140_1.dll"):
            self.assertFalse(package.private_python(TarInfo("python/" + path)))
        self.assertTrue(package.private_python(TarInfo("python/Lib/tkinter/__init__.py")))

    def test_unreviewed_input_or_publication(self):
        archive = self.root / "stale.tgz"
        archive.write_bytes(b"tampered")
        with self.assertRaises(RuntimeError):
            fetch.verified(archive, "0" * 64)
        for review in ({}, {"blockers": []}, {"blockers": ["rights unresolved"], "clearance_record": "draft"}):
            with self.assertRaises(ValueError):
                compliance.release_gate({compliance.REVIEW: json.dumps(review)})

    def test_review_record_must_exist_and_match(self):
        review = {"blockers": [], "clearance_record": compliance.RECORD}
        payload = {compliance.REVIEW: json.dumps(review), compliance.RECORD: b"altered"}
        with self.assertRaises(ValueError):
            compliance.release_gate(payload)
        record = b"# SecretRecomp 1.2.3-alpha distribution review\n"
        review["locked"] = {compliance.RECORD: sha256(record).hexdigest()}
        payload[compliance.REVIEW] = json.dumps(review)
        with self.assertRaises(ValueError):
            compliance.release_gate(payload)
        payload[compliance.RECORD] = record
        payload["builder.py"] = b'VERSION = "1.2.3-alpha"\n'
        compliance.release_gate(payload)
        payload["builder.py"] = b'VERSION = "1.2.4-alpha"\n'
        with self.assertRaisesRegex(ValueError, "current launcher version"):
            compliance.release_gate(payload)
        review["blockers"] = ["pending review"]
        payload[compliance.REVIEW] = json.dumps(review)
        with self.assertRaisesRegex(ValueError, "pending review"):
            compliance.release_gate(payload)

    def test_historical_inputs_are_separate(self):
        self.assertNotIn("runtime", fetch.INPUTS)
        self.assertEqual(set(fetch.SOURCES), {"squashfuse-0.5.2.tar.gz", "zlib-1.3.2.tar.gz"})
        self.assertEqual(set(runtime.UNITS), {runtime.READER, runtime.INFLATE})
        for old in ("fuse-3.15.0.tar.xz", "type2-runtime-fedfad5.tar.gz", "db-6.0.19.tar.gz"):
            self.assertIn(old, historical.HISTORICAL)
            self.assertNotIn(old, fetch.INPUTS | fetch.SOURCES)
        self.assertNotIn("fuseprivate.c", runtime.source_names(runtime.READER))
        self.assertNotIn("gzwrite.c", runtime.source_names(runtime.INFLATE))
        with self.assertRaises(ValueError):
            historical.collect(self.root)

    def test_historical_kit_validates_sources_and_preserves_destination(self):
        archive = self.root / "synthetic.txt"
        archive.write_bytes(b"example")
        kit = self.root / "kit"
        inputs = {archive.name: ("unused", sha256(archive.read_bytes()).hexdigest())}
        with (patch.object(historical, "HISTORICAL", inputs),
              patch.object(fetch, "obtain", return_value={archive.name: archive})):
            historical.collect(kit)
            self.assertEqual((kit / archive.name).read_bytes(), b"example")
            self.assertTrue((kit / "licenses/runtime/LGPL2.txt").is_file())
            self.assertTrue((kit / "relink.sh").is_file())
            archive.write_bytes(b"changed")
            with self.assertRaises(ValueError):
                historical.collect(kit)
            with self.assertRaises(RuntimeError):
                historical.collect(self.root / "invalid")
            self.assertFalse((self.root / "invalid").exists())
            self.assertEqual((kit / archive.name).read_bytes(), b"example")

    def test_unexpected_stale_or_missing_release_files(self):
        clean = self.root / "expected"
        candidate = self.root / "candidate"
        for directory in (clean, candidate):
            directory.mkdir()
            package.write_zip(directory / package.SOURCE, {"LICENSE": b"text"})
        package.compare(candidate, clean)
        unexpected = candidate / "disc.iso"
        unexpected.touch()
        with self.assertRaises(ValueError):
            package.compare(candidate, clean)
        unexpected.unlink()
        archive = candidate / package.SOURCE
        with ZipFile(archive, "a") as z:
            z.writestr("src/part0123.c", "unexpected")
        with self.assertRaises(ValueError):
            package.compare(candidate, clean)
        archive.unlink()
        with self.assertRaises(ValueError):
            package.compare(candidate, clean)

    def test_no_legacy_setup_or_checkout_in_packages(self):
        files = compliance.source_files()
        self.assertNotIn("legacy_disc.py", files)
        for name in ("builder.py", "external.py", "installation.py", "dependencies.py", "launcher/AppRun", "launcher/windows.c"):
            for marker in (b"DolphinTool", b"extract_disc", b"legacy_disc", b"git fetch"):
                self.assertNotIn(marker, files[name])
        self.assertFalse(any("tools/" in name for name in json.loads(files[compliance.ENGINE])))

    def test_disguised_downloads_and_payloads(self):
        for path in (b"dl." + b"dolphin-emu.org", b"encounter/nod/releases/" + b"download",
                     b"recomp/tools/" + b"extract_disc.py", b"Zontex/wii-recomp" + b".git"):
            with self.assertRaisesRegex(ValueError, "acquisition"):
                compliance.inspect("setup.py", path)
        for data in (b"MZ" + b"NODTOOL", b"other" + "DolphinTool".encode("utf-16le"),
                     b"PK\x03\x04", b"rvz" + b"RSRE8P", b"RIFF"):
            with self.assertRaises(ValueError):
                compliance.check_payload("python/innocent.txt", data)
        with self.assertRaisesRegex(ValueError, "checkout"):
            compliance.committed({}, self.root)

    def test_checksums_include_both_launchers_and_both_companions(self):
        names = sorted((package.EXE, package.IMAGE, package.SOURCE, package.RELINK))
        for name in names:
            (self.root / name).write_bytes(name.encode())
        package.checksums(self.root)
        self.assertEqual((self.root / "SHA256SUMS").read_text().splitlines(),
                         [f"{sha256(name.encode()).hexdigest()}  {name}" for name in names])
