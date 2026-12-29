"""Linux integration check for diagnostic-only runs. Uses a private save root."""
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import time

root = Path(__file__).resolve().parents[1]
with TemporaryDirectory(dir=root / ".local") as folder:
    work = Path(folder)
    for file in ("SecretRings", "title.so"):
        shutil.copy2(root / "build" / file, work / file)
    (work / "game").symlink_to(root / "build/game", target_is_directory=True)
    (work / "PCSettings.ini").write_text("[PCSettings]\nCrashHangLogging=On\n")
    pipe = work / "commands"
    sink = work / "dump"
    os.mkfifo(sink)
    env = dict(os.environ, HOME=str(work), SDL_VIDEO_DRIVER="dummy",
               WII_RECOMP_CONTROL=str(pipe), WII_RECOMP_RENDERER="vulkan",
               WII_RECOMP_GX_INSPECT=str(sink))
    proc = subprocess.Popen([work / "SecretRings"], cwd=work, env=env)
    try:
        time.sleep(4)
        report = next((work / ".config/SecretRecomp").glob("diagnostic-*.log"))
        if list((work / ".config/SecretRecomp").glob("performance-*")):
            raise RuntimeError("Diagnostic logging unexpectedly started a performance report")
        if list((work / "saves").glob(".test-*")) or not (work / "saves/title").is_dir():
            raise RuntimeError("Diagnostic logging changed the save destination")
        # Leave a single frame dump waiting for its reader, then unblock it.
        with pipe.open("w") as stream:
            stream.write("dump\n")
        time.sleep(3)
        early = report.read_text(errors="replace")
        if "game unchanged" not in early or "GX stage" not in early:
            raise RuntimeError("Missing early stall snapshot")
        time.sleep(4)
        if "Possible hang" not in report.read_text(errors="replace"):
            raise RuntimeError("Did not record the stalled frame")
        with subprocess.Popen(["cat", sink], stdout=subprocess.DEVNULL) as reader:
            try:
                reader.wait(timeout=5)
            finally:
                if reader.poll() is None:
                    reader.kill()
        time.sleep(2)
        log = report.read_text(errors="replace")
        if "resumed" not in log or "inspect: wrote" not in log:
            raise RuntimeError("Missing recovery or runtime diagnostics")
        snapshot = log.split("Possible hang", 1)[-1]
        for marker in ("interrupts taken", "state: IPC", "replies waiting", " calls:", "sound: second"):
            if marker not in snapshot:
                raise RuntimeError(f"Missing guest snapshot detail {marker!r}")
        if proc.poll() is not None or list((work / "saves").glob(".test-*")):
            raise RuntimeError("Unexpected exit or isolated progression")
        print("Verified live stall detection, recovery, runtime logging and normal saves")
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=8)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
