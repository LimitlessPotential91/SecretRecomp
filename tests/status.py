"""Linux Status lifecycle regression. Requires a populated first Adventure slot."""
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import time


def check():
    root = Path(__file__).resolve().parents[1]
    with TemporaryDirectory(dir=root / ".local") as folder:
        work = Path(folder)
        for binary in ("SecretRings", "title.so"):
            shutil.copy2(root / "build" / binary, work / binary)
        (work / "game").symlink_to(root / "build/game", target_is_directory=True)
        shutil.copytree(root / "build/saves", work / "saves")
        (work / "PCSettings.ini").write_text(
            "[PCSettings]\nPerformanceLogging=On\nAllMissionsUnlocked=On\n"
            "FrameRateLimit=60\nVideoResolution=480p (Wii)\nAspectRatio=4:3\n")
        pipe = work / "pipe"
        env = dict(os.environ, HOME=folder, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
                   WII_RECOMP_CONTROL=str(pipe), WII_RECOMP_RENDERER="vulkan", SECRET_RECOMP_BENCH="1")
        with (work / "run.log").open("w") as log:
            proc = subprocess.Popen([work / "SecretRings"], cwd=work, env=env, stderr=log)

        def send(command, delay):
            if proc.poll() is not None or not pipe.is_fifo():
                raise RuntimeError((work / "run.log").read_text()[-1000:])
            with pipe.open("w") as f:
                print(command, file=f)
            time.sleep(delay)

        def panel(name):
            # Compare the static centre of Ready. Fire and the pulsing
            # Yes/No cursor outside this region can change between shots.
            path = work / (name + ".ppm")
            send("shot " + path.name, .2)
            header = b"P6\n640 480\n255\n"
            for _ in range(30):
                if path.exists() and path.stat().st_size == len(header) + 640 * 480 * 3:
                    break
                time.sleep(.1)
            image = path.read_bytes()
            assert image.startswith(header) and len(image) == len(header) + 640 * 480 * 3
            data = image[len(header):]
            return b"".join(data[(640*y+180)*3:(640*y+460)*3] for y in range(106,275))

        try:
            time.sleep(3.8)
            for _ in range(5):
                send("press two", 2.5)
            report = next((work / ".config/SecretRecomp").glob("performance-*.csv"))
            if ",movie_test_" not in report.read_text():
                raise RuntimeError("World preview missing. Check the first Adventure slot.")
            for _ in range(5):
                send("press two", 2.5)
            send("pad add pro", .5)
            ready = panel("ready")
            for i in range(2):
                send("pad press 1 plus", 1.2)
                opened = panel(f"open{i}")
                assert opened != ready
                send("press one" if not i else "pad press 1 plus", 1)
                closed = panel(f"closed{i}")
                # Relative error tolerates small rendering differences.
                delta = lambda frame: sum(abs(a-b) for a,b in zip(ready, frame))
                assert delta(closed) * 4 < delta(opened), "Status artwork survived exit"
            send("press two", 2)
            events = report.read_text()
            assert events.count("a9003000@80178f34") == 2, "Expected two Ready openings"
            assert events.count("a9003000@80179260") == 2, "Expected two Status dismissals"
            assert "a9003d00@80178eb8" in events, "Ready did not accept level entry"
            print("Verified two Status cycles, restored Ready panel and level acceptance")
        finally:
            proc.terminate()
            try:
                proc.wait(8)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()


if __name__ == "__main__":
    check()
