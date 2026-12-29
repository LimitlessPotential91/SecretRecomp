"""Linux smoke test. Uses private temporary saves and a local game build."""
import csv
import configparser
import os
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(dir=root / ".local") as folder:
    work = Path(folder)
    for file in ("SecretRings", "title.so"):
        shutil.copy2(root / "build" / file, work / file)
    (work / "game").symlink_to(root / "build/game", target_is_directory=True)
    (work / "PCSettings.ini").write_text(
        "option5=1\nbind1.11=650\nbind1.12=651\nbind1.15=610\nbind1.16=609\n"
        "bind0.7=44\nPerformanceLogging=On\nFPSOverlay=On\n")
    pipe = work / "commands"
    env = dict(os.environ, HOME=str(work), SDL_VIDEO_DRIVER="dummy", WII_RECOMP_FPS_LOG="1",
               WII_RECOMP_CONTROL=str(pipe), WII_RECOMP_RENDERER="vulkan")
    with (work / "run.log").open("w") as stream:
        proc = subprocess.Popen([work / "SecretRings"], cwd=work, env=env, stderr=stream)
        try:
            for second in range(18):
                time.sleep(1)
                if proc.poll() is not None:
                    raise RuntimeError((work / "run.log").read_text()[-1600:])
                if second in (3, 9, 13) and pipe.exists():
                    with pipe.open("w") as f:
                        f.write({3:"pad add pro\n",9:"press two\n",13:"shot view.ppm\n"}[second])
                if (work / "view.ppm").exists():
                    break
            log = (work / "run.log").read_text()
            for token in ["26136 native functions", "GX frame size 640 x 480",
                          "Virtual Pro Controller is player 1", "display ", "fps "]:
                if token not in log:
                    raise RuntimeError("Missing runtime output: " + token)
            pixels = (work / "view.ppm").read_bytes()
            if len(set(pixels[100:])) < 10:
                raise RuntimeError("Empty frame")
            ini = configparser.ConfigParser(interpolation=None)
            ini.read(work / "PCSettings.ini")
            if ini["PCSettings"]["FrameRateLimit"] != "60" or ini["PCSettings"]["DisplayMode"] != "Windowed":
                raise RuntimeError("Legacy settings did not migrate")
            if [ini["Gamepad"][key] for key in ("SteerLeft","SteerRight","DashHomingAttack","WalkBackwards")] != [
                    "leftx+", "leftx-", "rightshoulder", "leftshoulder"]:
                raise RuntimeError("Incorrect pad migration")
            if ini["KeyboardMouse"]["Jump"] != "Space":
                raise RuntimeError("Keyboard binding did not migrate")
            # Stop the writer first. A full stdio buffer can flush in the
            # middle of a CSV row even between the periodic frame flushes.
            proc.terminate()
            proc.wait(timeout=8)
            report = next((work / ".config/SecretRecomp").glob("performance-*.csv"))
            with report.open() as infile:
                frames = list(csv.DictReader(infile))
            if not frames or not any(int(r["draws"])>0 for r in frames):
                raise RuntimeError("Missing graphics metrics")
            if not any(int(r["gx_submits"]) > 0 for r in frames):
                raise RuntimeError("No Vulkan game submissions recorded")
            if any(float(r["queue_wait_ms"]) < 0 or None in r for r in frames):
                raise RuntimeError("Invalid queue timing or unexpected CSV columns")
            if not any(r["display_intervals_ms"] for r in frames) or any(
                    float(r[key]) < 0 for r in frames for key in
                    ("shader_ms", "pipeline_ms", "vk_alloc_ms", "texture_decode_ms", "texture_upload_ms",
                     "cache_write_ms", "recorder_grow_ms", "limiter_late_ms", "longest_idle_ms", "fence_ms")):
                raise RuntimeError("Missing interval data or invalid profiling counters")
            if not any(r["disc_file"].endswith(".sfd") and float(r["elapsed_ms"])<3000 for r in frames):
                raise RuntimeError("Publisher movie did not start after skipping the strap")
            print("Native startup, config migration, logging, controller and rendered frame verified")
            print("\n".join(line for line in log.splitlines() if line.startswith(("fps ", "display ")))[-220:])
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(8)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
