import hashlib
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import builder
import dependencies as deps


class DependencyTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_ninja_argument_and_log_redaction(self):
        import shlex
        path = "Games $HOME/it's & $(false)"
        with patch.object(builder, "WINDOWS", False):
            self.assertEqual(shlex.split(builder.ninja_argument(path).replace("$$", "$")), [path])
            with self.assertRaises(ValueError):
                builder.ninja_argument("unsafe\ncommand")
        text = "https://person:private@example.test/f?auth=private Authorization: Bearer private"
        self.assertNotIn("private", builder.redact(text))

    def test_windows_rules(self):
        flags = "-DGX_WITH_VULKAN -lwinmm -lvulkan-1.dll -lshaderc_shared"
        old = builder.windows_rules(flags, self.root)
        self.assertIn("-DVK_ENABLE_BETA_EXTENSIONS ", old)
        self.assertIn("-lvulkan-1 ", old)
        self.assertIn("-lpsapi ", old)
        (self.root / "lib").mkdir()
        (self.root / "lib/libvulkan.dll.a").touch()
        current = builder.windows_rules(flags, self.root)
        self.assertIn("-lvulkan ", current)
        self.assertNotIn("-lvulkan-1.dll", current)

    def test_missing_windows_components(self):
        with patch.object(deps, "WINDOWS", True):
            missing = " ".join(deps.missing(self.root, {"PATH": str(self.root)}))
        for label in ("clang.exe", "llvm-objdump", "ld.lld", "ninja",
                      "SDL3", "GLFW", "Vulkan headers", "Vulkan loader", "Shaderc"):
            self.assertIn(label, missing)

    def test_bad_download(self):
        src = self.root / "download"
        src.write_bytes(b"damaged")
        dest = self.root / "tool"
        dest.write_bytes(b"working")
        with self.assertRaisesRegex(RuntimeError, "Checksum"):
            deps.download(src.as_uri(), dest, hashlib.sha256(b"expected").hexdigest(), lambda _: None)
        self.assertEqual(dest.read_bytes(), b"working")

    def test_named_error(self):
        with self.assertRaisesRegex(RuntimeError, "missing-tool"):
            builder.executable("missing-tool", {"PATH": str(self.root)})

    def test_first_compiler_error_survives_parallel_output(self):
        import sys
        error = "gx_vulkan_device.c:198:3: error: unknown type name"
        script = f"print({error!r}); print('other object\\n'*25); print('ninja: build stopped'); exit(1)"
        with patch.object(builder, "LOCAL", self.root):
            with self.assertRaisesRegex(RuntimeError, error):
                builder.run([sys.executable, "-c", script])
        self.assertIn("ninja: build stopped", (self.root / "build.log").read_text())

    def test_install_and_reuse_windows_vulkan_pair(self):
        prefix = self.root / "msys64/clang64"
        bash = prefix.parent / "usr/bin/bash.exe"
        commands = []

        def simulate(command, cwd):
            if not bash.exists():
                unpacked = Path(command[2][2:]) / "msys64/usr/bin/bash.exe"
                unpacked.parent.mkdir(parents=True)
                unpacked.touch()
            else:
                commands.append(command[-1])

        with patch.object(deps, "download") as fetch:
            deps.install_windows(prefix, simulate, lambda _: None)
            self.assertEqual(fetch.call_count, 3)
            self.assertEqual(commands[0], "pacman-key --init && pacman-key --populate msys2")
            self.assertTrue(commands[1].startswith("pacman -Syu"))
            pair = next(c for c in commands if c.startswith("pacman -U"))
            self.assertEqual(pair.count("1~1.4.370.0-1"), 2)
            self.assertNotIn("vulkan", commands[-1])
            commands.clear()
            deps.install_windows(prefix, simulate, lambda _: None)
            self.assertEqual(fetch.call_count, 3)
            self.assertFalse(any("pacman-key" in c for c in commands))
            self.assertFalse(any("-Syu" in c or "-U" in c for c in commands))
