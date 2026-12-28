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
        for label in ("git", "clang.exe", "llvm-objdump", "ld.lld", "cmake", "ninja",
                      "SDL3", "GLFW", "Vulkan headers", "Vulkan loader", "Shaderc"):
            self.assertIn(label, missing)

    def test_dolphin_names(self):
        for name in deps.DOLPHIN_NAMES:
            path = self.root / name
            path.touch()
            path.chmod(0o755)
            self.assertEqual(path, deps.find_dolphin(self.root / ".local", {"PATH": ""}))
            path.unlink()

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
