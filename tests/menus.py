"""Exercise fixed menu input in a disposable Linux installation."""
from configparser import ConfigParser
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import shutil
import subprocess
import time

root = Path(__file__).resolve().parents[1]
with TemporaryDirectory(dir=root / ".local") as folder:
    work = Path(folder)
    for name in ("SecretRings", "title.so"):
        shutil.copy2(root / "build" / name, work / name)
    (work / "game").symlink_to(root / "build/game", target_is_directory=True)
    ini = work / "PCSettings.ini"
    ini.write_text("""[PCSettings]
PerformanceLogging=On
SonicLevelOverride=100
UIPosition=50%
[Gamepad]
JumpAccept=y
BrakeBack=x
DPadRight=leftshoulder
DPadDown=rightshoulder
ThrustJumpDash=righttrigger+
Drop=righttrigger+
[KeyboardMouse]
JumpAccept=J
""")
    pipe = work / "commands"
    env = dict(os.environ, HOME=str(work), SDL_VIDEO_DRIVER="dummy",
               WII_RECOMP_CONTROL=str(pipe), WII_RECOMP_RENDERER="vulkan")
    with (work / "runtime.log").open("w") as output:
        proc = subprocess.Popen([work / "SecretRings"], cwd=work, env=env, stderr=output)

        def send(command, delay=.55):
            if proc.poll() is not None:
                raise RuntimeError((work / "runtime.log").read_text()[-1024:])
            with pipe.open("w") as stream:
                stream.write("pad " + command + "\n")
            time.sleep(delay)

        def press(name, delay=.55):
            send("press 1 " + name, delay)

        try:
            time.sleep(3.5)
            send("add pro")
            report = next((work / ".config/SecretRecomp").glob("performance-*.csv"))
            for i in range(6):
                press("b", 2.3)
                if ",Main menu," in report.read_text():
                    break
            else:
                raise RuntimeError("Did not reach the main menu using the south button")
            # From Adventure, move up to Quit, then down to return.
            press("dpad_up")
            press("dpad_down")
            if "a9000300@00000000" not in report.read_text():
                raise RuntimeError("Quit to Desktop did not request a cursor sound")
            press("dpad_down")
            press("dpad_right")
            press("b", 3)
            if ",Options," not in report.read_text():
                raise RuntimeError("Options did not open")
            press("dpad_down")
            press("dpad_down")
            press("b", 1.3)
            if ",PC Settings," not in report.read_text():
                raise RuntimeError("PC Settings was not the third Options row")
            for i in range(4):
                press("dpad_down", .27)
            press("dpad_right")
            press("dpad_down")
            press("dpad_right")
            # The second row from the bottom opens Debug Menu.
            for i in range(7):
                press("dpad_up", .27)
            press("b")
            # Wrap through Return to Crash and Hang Logging. Enabling it
            # alone must keep the normal game save active.
            press("dpad_up")
            press("dpad_up")
            press("b")
            diagnostic = next((work / ".config/SecretRecomp").glob("diagnostic-*.log"))
            if list((work / "saves").glob(".test-*")):
                raise RuntimeError("Diagnostics isolated normal progression")
            press("b")
            if "Diagnostic logging stopped" not in diagnostic.read_text(errors="replace"):
                raise RuntimeError("Diagnostics did not stop immediately")
            press("dpad_down")
            press("dpad_down")
            press("dpad_down")
            press("b")
            press("dpad_down")
            press("b")
            press("dpad_down")
            press("dpad_left")
            press("a")
            press("a")
            cues = [line for line in report.read_text().splitlines() if ",PC Settings," in line]
            for cue in ("a9000300", "a9003c00", "a9000200"):
                if not any(cue + "@00000000" in line for line in cues):
                    raise RuntimeError("Missing PC Settings sound " + cue)
            config = ConfigParser(interpolation=None)
            config.read(ini)
            pc = config["PCSettings"]
            if "UIPosition" in pc or pc["CrashHangLogging"] != "Off" or pc["FrameRateLimit"] != "60" or pc["VSync"] != "On":
                raise RuntimeError("Settings were not reordered and saved")
            if (pc["AllMissionsUnlocked"],pc["AllSkillsUnlocked"],pc["SonicLevelOverride"]) != ("On","On","99"):
                raise RuntimeError("Debug controls did not save or level wrapping failed")
            if not list((work / "saves").glob(".test-*")):
                raise RuntimeError("Missing isolated test save")
            expected = dict(Jump="y", Brake="x", DashHomingAttack="righttrigger+", SwingDown="righttrigger+")
            if any(config["Gamepad"][k] != v for k, v in expected.items()) or config["KeyboardMouse"]["Jump"] != "J":
                raise RuntimeError("Bindings changed during migration")
            print("Verified fixed input, Options, VSync, FPS, debug overrides, save isolation and binding migration")
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(8)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
