"""Offscreen Linux test of GX and Vulkan presentation with private saves."""
import argparse
import csv
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import tempfile
import time


def ruin_navigation(work):
    # The world wheel remembers the last selection in this save. Its
    # preview movie identifies the starting position without editing it.
    for _ in range(30):
        source = next((work / ".config/SecretRecomp").glob("performance-*.csv"), None)
        if source:
            movies = re.findall(rb",movie_test_(\d+)\.sfv,", source.read_bytes())
            if movies:
                distance = 4 - int(movies[-1])
                return [("left" if distance > 0 else "right", .58)] * abs(distance)
        time.sleep(.1)
    raise RuntimeError("World selection preview missing. Check the first Adventure slot.")


def benchmark(resolution, aa, fps, vsync=False, duration=16, ruin=False):
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(dir=root / ".local") as temp:
        work = Path(temp)
        for binary in ("SecretRings", "title.so"):
            shutil.copy2(root / "build" / binary, work / binary)
        (work / "game").symlink_to(root / "build/game", target_is_directory=True)
        pipe = work / "pipe"
        options = ""
        if ruin:
            # Start from an existing Adventure slot. Only the temporary
            # copy is opened by the game, including for the unlock toggle.
            shutil.copytree(root / "build/saves", work / "saves")
            options = "AllMissionsUnlocked=On\nAspectRatio=16:9\n"
        (work / "PCSettings.ini").write_text(
            f"[PCSettings]\nVideoResolution={resolution}\nFrameRateLimit={fps}\nAntiAliasing={aa}\n"
            f"VSync={'On' if vsync else 'Off'}\nPerformanceLogging=On\n{options}")
        env = dict(os.environ, HOME=str(work), SDL_VIDEO_DRIVER="dummy", WII_RECOMP_CONTROL=str(pipe),
                   SECRET_RECOMP_BENCH="1", WII_RECOMP_RENDERER="vulkan")
        if ruin and vsync:
            env["SECRET_RECOMP_BENCH_BLOCKING"] = "1"
        with (work / "run.log").open("w") as stream:
            proc = subprocess.Popen([work / "SecretRings"], cwd=work, env=env, stderr=stream)
            try:
                if ruin:
                    time.sleep(3.7)
                    route = [("two", 2.5)] * 5
                else:
                    time.sleep(3)
                    route = [(action, 1.75) for action in ["two"] * 13 + ["plus"]]
                def press(action, delay):
                    if proc.poll() is not None or not pipe.exists():
                        raise RuntimeError((work / "run.log").read_text()[-1000:])
                    with pipe.open("w") as writer:
                        writer.write(f"press {action}\n")
                    time.sleep(delay)
                for step in route:
                    press(*step)
                if ruin:
                    for step in (ruin_navigation(work) + [("two", 2.4)] +
                                 [("two", 2.05)] * 5 + [("plus", 1.5), ("two", 1.5)]):
                        press(*step)
                end = time.monotonic() + duration
                while time.monotonic() < end:
                    if proc.poll() is not None:
                        raise RuntimeError((work / "run.log").read_text()[-1000:])
                    time.sleep(min(1, max(0, end - time.monotonic())))
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(8)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()
        log=(work / "run.log").read_text()
        for line in log.splitlines():
            if line.startswith(("vulkan: ", "GX frame size ")):
                print(line)
        source = next((work / ".config/SecretRecomp").glob("performance-*.csv"))
        with source.open() as f:
            records = list(csv.DictReader(f))
            frames = [r for r in records if r["scene"] == "Gameplay or 3D scene"]
        dest = root / ".local" / source.name
        shutil.copy2(source, dest)
        print("Log", dest)
        if records:
            times = [int(r["elapsed_ms"]) for r in records]
            gaps = [b - a for a, b in zip(times, times[1:])]
            print(len(records), "game frames, longest interval", max(gaps, default=0), "ms")
            if max(gaps, default=0) >= 2000 or times[-1] < (duration + 24) * 1000:
                raise RuntimeError("Game frames stopped during the run")
        if len(frames)<150:
            raise RuntimeError("Insufficient 3D frames. Check menu timing and the log.")
        sample=frames[60:]
        print(len(sample), "3D frames after warmup")
        for key in ("game_ms","display_fps","game_fps","interpolated_fps","last_display_ms","rss_mib",
                    "gx_submits","queue_wait_ms"):
            values = [float(r[key]) for r in sample]
            print(f"{key:18} mean {statistics.mean(values):8.2f}   p95 {statistics.quantiles(values,n=20)[18]:8.2f}")
        if ruin:
            busy = [r for r in sample if int(r["draws"]) >= 6000]
            if not any(r["disc_file"].startswith("stg060") for r in records) or len(busy) < 90:
                raise RuntimeError("Did not reach the dense opening of Levitated Ruin. Check the Adventure slot.")
            submits = [int(r["gx_submits"]) for r in busy]
            split = sum(count > 1 for count in submits)
            intervals = [float(r["game_ms"]) for r in busy]
            print(len(busy), "frames with 6000+ draws,", split, "with multiple GX submissions")
            print(f"Dense frames: {sum(ms >= 49 for ms in intervals)} intervals >= 49 ms, "
                  f"p99 {statistics.quantiles(intervals, n=100)[98]:.2f} ms, "
                  f"worst {max(intervals):.2f} ms")
            if min(submits) < 1:
                raise RuntimeError("Missing Vulkan submission data during gameplay")
            if split > len(busy) * .05:
                raise RuntimeError("Repeated partial Vulkan submissions during gameplay")
            replay = any(float(r["interpolated_fps"]) > 0 for r in busy)
            if replay != (str(fps) != "30"):
                raise RuntimeError("Intermediate frame generation disagrees with the selected frame limit")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--resolution",default="960p",choices=["480p (Wii)","960p","1440p","1920p","2160p"])
    parser.add_argument("--aa", default="Off", choices=["Off", "FXAA", "TAA"])
    parser.add_argument("--fps", default="60", choices=["30", "60", "120", "Unlimited"])
    parser.add_argument("--vsync", action="store_true", help="Exercise blocking SDL presentation on the shared queue")
    parser.add_argument("--levitated-ruin", action="store_true", help="Check batching at the start of Levitated Ruin using a copy of the first Adventure save")
    parser.add_argument("--duration", type=int, default=16, help="Seconds to run after menu navigation")
    args=parser.parse_args()
    benchmark(args.resolution, args.aa, args.fps, args.vsync, args.duration, args.levitated_ruin)
