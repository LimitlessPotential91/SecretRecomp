import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
import builder
import integrate


# Synthetic queue with deliberately unrelated values and mock function names.
ASYNC_READ = """cpu.r[7] = 12;
cpu.r[7] = cpu.r[7] + 1;
cpu.r[8] = 123;
cpu.lr = 0x42u; enqueue();
cpu.cr[0] = !cpu.r[3];
if (cr_bit(0)) return;
wr32(0, cpu.r[27]);
"""
SYNC_READ = "cpu.lr = 0x99u; blocking();\n"


def bind(text):
    return integrate.bind_callback(text, "42")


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

    def test_archive_callback_is_bound_before_submit(self):
        patched = bind(ASYNC_READ + SYNC_READ)
        self.assertEqual(bind(patched), patched)
        self.assertTrue(patched.endswith(SYNC_READ))
        before, after = patched.removesuffix(SYNC_READ).split("enqueue();")
        self.assertEqual(before.count("cpu.r[7] ="), 1)
        self.assertIn("cpu.r[7] = cpu.r[27];", before)
        self.assertIn("cpu.r[8] = 123;", before)
        self.assertNotIn("wr32", after)
        for invalid in (SYNC_READ, ASYNC_READ * 2, patched + ASYNC_READ):
            with self.assertRaises(RuntimeError):
                bind(invalid)

    def test_archive_completion_during_and_after_submit(self):
        compiler = shutil.which("cc") or shutil.which("clang")
        if not compiler:
            self.skipTest("Needs a C compiler for the mock DVD queue")
        # The SDK copies r7 to the request. Interrupt delivery can call it
        # before the SDK returns. Model callback addresses as integer IDs.
        source = self.folder / "queue.c"
        binary = self.folder / "queue.exe"
        source.write_text("""
#include <assert.h>
#include <stdint.h>
static struct { uint32_t r[32], lr, cr[8]; } cpu;
static uint32_t callback, slot, delivered;
static int early;
#define wr32(addr, value) (slot = (value))
#define cr_compare(a, b) ((a) == (b))
#define cr_bit(bit) cpu.cr[0]
static void complete(void) {
    delivered = callback == 13 ? slot : callback;
    slot = 0;
}
static void enqueue(void) {
    callback = cpu.r[7];
    if (early) complete();
    cpu.r[3] = 1;
}
static void original(void) {
""" + ASYNC_READ + """
return;
}
static void patched(void) {
""" + bind(ASYNC_READ) + """
}
static uint32_t run(void (*submit)(void), int immediate) {
    slot = delivered = 0;
    early = immediate;
    cpu.r[27] = 42;
    submit();
    if (!early) complete();
    return delivered;
}
int main(void) {
    assert(run(original, 0) == 42);
    assert(run(original, 1) == 0);
    assert(run(patched, 0) == 42 && slot == 0);
    assert(run(patched, 1) == 42 && slot == 0);
}
""")
        subprocess.run([compiler, "-std=c11", source, "-o", binary], check=True)
        subprocess.run([binary], check=True)

    def test_local_anchor_respects_block_boundaries(self):
        op = integrate.load_register("L_test:;", 0, "rd8")
        sample = "L_test:;\nmock();\ncpu.r[0] = rd8(input);"
        self.assertEqual(integrate.local_anchor(sample + " after();", op), sample)
        for invalid in (sample * 2, sample.replace("mock();", "L_else:;"), "", "L_test:;"):
            with self.assertRaises(RuntimeError):
                integrate.local_anchor(invalid, op)
        with self.assertRaises(RuntimeError):
            bind(ASYNC_READ.replace("wr32", "other"))

    def test_hook_exactly_once(self):
        (self.folder / "part0002.c").write_text(
            "L_800665c0:;\ncpu.r[0] = rd8(mock_a);\n"
            "L_80065a78:;\nprepare();\ncpu.r[0] = rd8(mock_b);")
        (self.folder / "part0050.c").write_text("L_801a74dc:;\nwr32s((cpu.r[1] + 144), sample);")
        (self.folder / "part0016.c").write_text("void f_800bb7f0(void) { POLL(); }")
        (self.folder / "part0014.c").write_text(ASYNC_READ.replace("0x42u", "0x800b62dcu") + SYNC_READ)
        (self.folder / "part0022.c").write_text(
            "L_800ef130:;\ncpu.lr = 0x800ef540u;\ncpu.lr = 0x800ef8b0u; f_cafe();")
        (self.folder / "part0033.c").write_text(
            "void f_80126f60(void) { POLL(); }\nvoid f_80127170(void) { POLL(); }\nL_801271e4:;")
        jar = self.folder / "part0018.c"
        jar.write_text("L_800cd74c:;\ncpu.r[0] = rd8s(mock_jar);\n"
                       "cpu.lr = 0x800cee48u; f_cafe();\nif (cr_bit(2)) { goto L_800ceeac; }")
        (self.folder / "part0043.c").write_text("void f_801777b0(void) { POLL(); cpu.lr = 0x801777b4u; f_cafe(); }\n"
            "L_80177950:;\ncpu.r[0] = rd32(mock_cursor);\n"
            "cpu.lr = 0x80177a4cu; f_cafe();\nL_80179230:;")
        (self.folder / "part0023.c").write_text(
            "void f_800f01d0(void) { POLL(); }\n"
            "L_800f0d90:;\nL_800f0e10:;\n"
            "cpu.lr = 0x800f1020u; f_cafe();\ncpu.lr = 0x800f1a00u; f_cafe();\n"
            "cpu.lr = 0x800f1874u; f_cafe();\ncpu.lr = 0x800f1824u; f_cafe();\n"
            "void f_800f0f10(void) { POLL();\n"
            "L_800f144c:;\ncpu.r[0] = rd8(first_slot);\n"
            "mock_compare(); extern int pc_pause_move(void); if (pc_pause_move()) cpu.cr[0]=0;\n"
            "cpu.lr = 0x800f1520u; mock_select();\ncpu.r[0] = rd8(second_slot);\n"
            "cpu.lr = 0x800f15a8u; f_cafe(); }")
        profile = self.folder / "part0048.c"
        profile.write_text("cpu.lr = 0x8019ebd8u; f_cafe();")
        file = self.folder / "part0044.c"
        boot = self.folder / "part0042.c"
        boot.write_text("void f_8017196c(void) {\nwr8s((cpu.r[1] + 204), mock_ready);\n}\n"
                        "L_8016f298:;\ncpu.r[0] = (uint32_t)(0);")
        (self.folder / "part0004.c").write_text(
            "void f_80072a74(void) { POLL();\ncpu.r[3] = rd32(mock_level); }\n"
            "void f_80072c44(void) { POLL(); }\nvoid f_800730b8(void) { POLL(); }\n"
            "void f_800729d8(void) { POLL(); }\nvoid f_80073258(void) { POLL(); }\n"
            "void f_80073480(void) { POLL(); }")
        (self.folder / "part0035.c").write_text("L_80134300:;\nwr32((cpu.r[3] + 68), mock_level);\nvoid f_80134334(void) { POLL(); }")
        (self.folder / "part0052.c").write_text("void f_801bb544(void) { POLL(); }")
        (self.folder / "part0056.c").write_text("L_801d6150:;\ncpu.r[0] = rd32((cpu.r[3] + 2576));")
        xp = self.folder / "part0064.c"
        xp.write_text("L_8020a04c:;\ncpu.r[0] = rd32((cpu.r[29] + 12));")
        (self.folder / "part0032.c").write_text("L_80122e10:;")
        (self.folder / "part0029.c").write_text("L_80116474:;\nL_801163ac:;")
        original = ("void f_8017f5dc(void) { POLL(); }\n"
                    "cpu.lr = 0x8017f5e0u; f_cafe();\n"
                    "L_8017a364:;\nlookup();\ncpu.r[0] = rd8(mission);\n"
                    "L_8017a45c:;\ncpu.r[6] = rd8(status);")
        file.write_text(original + " extern void pc_options_tick(void); pc_options_tick();")
        integrate.patch_title(self.folder)
        expected = {p: p.read_text() for p in self.folder.glob("part*.c")}
        # A cached build already includes XP handling after its old event.
        xp.write_text(expected[xp].replace(
            ' extern void pc_transition(const char *,int); pc_transition("Results XP setup",0);',
            ' extern void pc_result_event(const char *); pc_result_event("Results XP setup");'))
        self.assertIn("pc_result_event", xp.read_text())
        integrate.patch_title(self.folder)
        for path, body in expected.items():
            self.assertEqual(path.read_text(), body)
        self.assertEqual(profile.read_text().count("pc_sync_aspect(cpu.r[4],"), 1)
        for name in ("part0023.c", "part0044.c"):
            self.assertEqual((self.folder / name).read_text().count("pc_sync_aspect(-1,"), 1)
        self.assertEqual(file.read_text().count("pc_options_row(rd32"), 1)
        self.assertEqual(xp.read_text().count("if (pc_overrides()>>8)"), 1)
        for unit, count in ((22, 3), (23, 7), (29, 2), (32, 1), (33, 2), (64, 1)):
            self.assertEqual((self.folder / f"part{unit:04d}.c").read_text().count('pc_transition("'), count)
        for offset in (12, 16, 20):
            self.assertEqual(xp.read_text().count(f"wr32(cpu.r[29]+{offset},0)"), 1)
        self.assertEqual(file.read_text().count("pc_overrides()&1"), 2)
        self.assertEqual((self.folder / "part0052.c").read_text().count("0x801b92f0u && (pc_overrides()&1)"), 1)
        self.assertEqual((self.folder / "part0004.c").read_text().count("pc_overrides()&2"), 5)
        for name in ("part0043.c","part0023.c","part0044.c"):
            self.assertEqual((self.folder / name).read_text().count("pc_menu_audio(f_800bb7f0"), 1)
        self.assertEqual((self.folder / "part0043.c").read_text().count("&& pc_main_blocked("), 1)
        pause = (self.folder / "part0023.c").read_text()
        self.assertNotIn("if (pc_pause_move())", pause)
        self.assertEqual(pause.count("cpu.r[0]=pc_previous;"), 2)
        self.assertEqual(pause.count("cpu.r[31]=pc_action;"), 1)
        title = (self.folder / "part0043.c").read_text()
        self.assertEqual(title.count("pc_action=pc_main_move("), 1)
        self.assertEqual(title.count("cpu.r[4]=1; f_8023dd4c(); cpu=saved;"), 1)
        self.assertIn("L_80179230:; { Cpu saved=cpu;", title)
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
