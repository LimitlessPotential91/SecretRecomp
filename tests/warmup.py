"""Linux Vulkan integration test with an installed game and private caches."""
import os
from pathlib import Path
import shutil
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
import builder


def check():
    with tempfile.TemporaryDirectory(dir=root / ".local") as folder:
        work = Path(folder)
        for name in (builder.PROGRAM, builder.TITLE):
            shutil.copy2(root / "build" / name, work / name)
        (work / "game").symlink_to(root / "build/game", target_is_directory=True)
        settings = work / "PCSettings.ini"
        original = b"[PCSettings]\nRenderer=Vulkan\n"
        settings.write_bytes(original)
        installed = builder.environment()
        builder.LOCAL = work
        builder.environment = lambda: {**installed, **os.environ}
        builder.OUT = work
        builder.DISC = work / "game"
        os.environ.update(HOME=folder, SDL_VIDEO_DRIVER="dummy", WII_RECOMP_RENDERER="vulkan",
                          WII_RECOMP_TITLE_DATA=str(work / "title-data"),
                          WII_RECOMP_SHADER_CACHE=str(work / "shader-cache"))
        os.environ.pop("WII_RECOMP_NO_SHADER_CACHE", None)
        steps = []

        def warm():
            steps.clear()
            return builder.Warmup().run(lambda *step: steps.append(step))

        assert "No local recipes" in warm()
        assert any(done == total == 7 for _, done, total in steps)
        cache, = (work / "shader-cache").glob("vulkan-*.bin")
        stamp = cache.stat().st_mtime_ns
        contents = cache.read_bytes()
        assert "up to date" in warm()
        assert stamp == cache.stat().st_mtime_ns
        # Exercise the real child-process cancellation path. It has no
        # game save or settings writes and no partial cache is published.
        cancelled = builder.Warmup()
        assert cancelled.run(lambda *_: cancelled.cancel()) is None
        assert contents == cache.read_bytes()
        # Simulate a stale device or renderer identity, truncation and a
        # corrupt driver payload. None may produce a false ready marker.
        for pos in (8, 16, 36, 40, 48, -1, None):
            data = bytearray(contents)
            if pos is None:
                data = data[:len(data)//2]
            else:
                data[pos] ^= 1
            cache.write_bytes(data)
            assert "No local recipes" in warm()
            assert "up to date" in warm()
        # A broken recipe file must leave the previous snapshot intact.
        saved = cache.read_bytes()
        recipe = work / "title-data/00010000-52535245/shaders.bin"
        # A directory access error is different from having no history.
        os.environ["WII_RECOMP_TITLE_DATA"] = str(settings)
        try:
            warm()
        except RuntimeError as err:
            assert "title data directory" in str(err)
        else:
            raise AssertionError("Reported success with inaccessible title data")
        assert cache.read_bytes() == saved
        os.environ["WII_RECOMP_TITLE_DATA"] = str(work / "title-data")
        recipe.write_bytes(b"invalid")
        try:
            warm()
        except RuntimeError as err:
            assert "incompatible" in str(err)
        else:
            raise AssertionError("Accepted invalid recipes")
        assert cache.read_bytes() == saved
        os.environ["WII_RECOMP_RENDERER"] = "opengl"
        try:
            warm()
        except RuntimeError as err:
            assert "OpenGL" in str(err)
        else:
            raise AssertionError("Warm-up accepted OpenGL")
        assert not (work / "saves").exists() and settings.read_bytes() == original
        print("Verified Vulkan warm-up, reuse, invalidation, corruption, error isolation and profile preservation")


if __name__ == "__main__":
    check()
