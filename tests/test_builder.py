import tempfile
import unittest
from pathlib import Path
import builder
import integrate


class BuilderTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)

    def fixture(self, suffix, disc_id=b"RSRE8P\0\0"):
        data = bytearray(256)
        offset = 0
        if suffix.lower() == ".rvz":
            data[:4] = b"RVZ\x01"
            offset = 0x58
        data[offset:offset+8] = disc_id
        data[offset+24:offset+28] = bytes.fromhex("5d1c9ea3")
        path = self.folder / ("Test game" + suffix)
        path.write_bytes(data)
        return path

    def test_headers(self):
        for suffix in [".iso", ".RVZ"]:
            builder.validate(self.fixture(suffix))

    def test_bad_disc(self):
        for suffix in [".iso", ".rvz", ".txt"]:
            for disc_id in [b"RSRP8P\0\0", b"RSRE8P\0\1"]:
                with self.assertRaises(ValueError):
                    builder.validate(self.fixture(suffix, disc_id))

    def test_corrupt(self):
        path = self.fixture(".rvz")
        path.write_bytes(b"RVZ\1")
        with self.assertRaises(ValueError):
            builder.validate(path)
        (self.folder / "sys").mkdir()
        (self.folder / "sys/main.dol").write_bytes(b"wrong version")
        with self.assertRaises(ValueError):
            builder.check_game(self.folder)

    def test_hook_exactly_once(self):
        (self.folder / "part0002.c").write_text(
            "cpu.r[0] = rd8((cpu.r[4] + 51));\n"
            "wr32((cpu.r[31] + 668), double_to_single(cpu.f[1]));\n"
            "cpu.r[3] = rd32((cpu.r[13] + -20652));\ncpu.r[0] = rd32((cpu.r[31] + 364));\n"
            "cpu.r[0] = cpu.r[0] * (uint32_t)(80);\ncpu.r[3] = cpu.r[3] + cpu.r[0];\n"
            "cpu.r[0] = rd8((cpu.r[3] + 51));")
        (self.folder / "part0050.c").write_text(
            "cpu.r[0] = rd32((cpu.r[3] + 24));\nwr32s((cpu.r[1] + 144), cpu.r[0]);")
        (self.folder / "part0016.c").write_text("void f_800bb7f0(void) { POLL(); }")
        jar = self.folder / "part0018.c"
        jar.write_text("L_800cd74c:;\ncpu.r[0] = rd8s((cpu.r[1] + 99));\n"
                       "cpu.lr = 0x800cee48u; f_8008b950();\nif (cr_bit(2)) { goto L_800ceeac; }")
        (self.folder / "part0043.c").write_text("void f_801777b0(void) { POLL(); }")
        (self.folder / "part0023.c").write_text(
            "void f_800f01d0(void) { POLL(); }\n"
            "void f_800f0f10(void) { POLL();\n"
            "L_800f144c:;\ncpu.r[3] = (uint32_t)(int8_t)cpu.r[31];\n"
            "cpu.r[0] = rd8((cpu.r[30] + 32));\ncpu.r[0] = (uint32_t)(int8_t)cpu.r[0];\n"
            "cpu.cr[0] = cr_compare((int32_t)cpu.r[3], (int32_t)cpu.r[0]); }")
        file = self.folder / "part0044.c"
        boot = self.folder / "part0042.c"
        boot.write_text("wr32s((cpu.r[1] + 200), cpu.r[0]);\n"
                        "cpu.r[0] = rd8((cpu.r[3] + 60));\n"
                        "wr8s((cpu.r[1] + 204), cpu.r[0]);\n"
                        "L_8016f298:;\ncpu.r[0] = (uint32_t)(0);")
        (self.folder / "part0004.c").write_text(
            "void f_80072a74(void) { POLL();\ncpu.r[3] = rd32((cpu.r[13] + -19232)); }\n"
            "void f_80072c44(void) { POLL(); }\nvoid f_800730b8(void) { POLL(); }\n"
            "void f_800729d8(void) { POLL(); }\nvoid f_80073258(void) { POLL(); }\n"
            "void f_80073480(void) { POLL(); }")
        (self.folder / "part0035.c").write_text("wr32((cpu.r[3] + 68), cpu.r[9]);\nvoid f_80134334(void) { POLL(); }")
        (self.folder / "part0052.c").write_text("void f_801bb544(void) { POLL(); }")
        (self.folder / "part0056.c").write_text("cpu.r[0] = rd32((cpu.r[3] + 2576));")
        xp = self.folder / "part0064.c"
        xp.write_text("L_8020a04c:;\ncpu.r[0] = rd32((cpu.r[29] + 12));")
        (self.folder / "part0032.c").write_text("L_80122e10:;")
        (self.folder / "part0029.c").write_text("L_80116474:;")
        original = ("void f_8017f5dc(void) { POLL(); }\n"
                    "cpu.lr = 0x8017f5e0u; f_801795bc();\n"
                    "L_8017a364:;\ncpu.r[4] = cpu.r[3] + cpu.r[9];\ncpu.r[0] = rd8((cpu.r[4] + 4));\n"
                    "L_8017a45c:;\ncpu.r[6] = rd8((cpu.r[5] + 0));")
        file.write_text(original + " extern void pc_options_tick(void); pc_options_tick();")
        for _ in range(2):
            integrate.patch_title(self.folder)
        self.assertEqual(file.read_text().count("pc_options_row(rd32"), 1)
        self.assertEqual(xp.read_text().count("if (pc_overrides()>>8)"), 1)
        for unit in ("0023", "0029", "0032", "0064"):
            self.assertEqual((self.folder / f"part{unit}.c").read_text().count('pc_result_event("'), 1)
        for offset in (12, 16, 20):
            self.assertEqual(xp.read_text().count(f"wr32(cpu.r[29]+{offset},0)"), 1)
        self.assertEqual(file.read_text().count("pc_overrides()&1"), 2)
        self.assertEqual((self.folder / "part0052.c").read_text().count("0x801b92f0u && (pc_overrides()&1)"), 1)
        self.assertEqual((self.folder / "part0004.c").read_text().count("pc_overrides()&2"), 5)
        for name in ("part0043.c","part0023.c","part0044.c"):
            self.assertEqual((self.folder / name).read_text().count("pc_menu_audio(f_800bb7f0"), 1)
        self.assertEqual((self.folder / "part0023.c").read_text().count("if (pc_pause_move())"), 1)
        self.assertEqual((self.folder / "part0050.c").read_text().count("double_to_single(pc_carpet_axis())"), 1)
        self.assertEqual(jar.read_text().count("!pc_catapult("), 1)
        self.assertEqual(jar.read_text().count("if (!rd32(cpu.r[30]+468))"), 1)
        for name in ("part0035.c","part0056.c"):
            self.assertEqual((self.folder / name).read_text().count("pc_overrides()>>8"), 1)
        self.assertEqual((self.folder / "part0002.c").read_text().count("if (pc_dash("), 2)
        self.assertEqual(boot.read_text().count("!cpu.r[31] && !rd8(cpu.r[30]+108) && pc_launch_ring()"), 1)
        self.assertEqual(jar.read_text().count("=pc_jar_input("), 1)
        self.assertNotIn("pc_options_tick",file.read_text())
        self.assertTrue(boot.read_text().endswith("(3);"))
        for bad in (original * 2, ""):
            file.write_text(bad)
            with self.assertRaises(RuntimeError):
                integrate.patch_title(self.folder)


if __name__ == "__main__":
    unittest.main()
