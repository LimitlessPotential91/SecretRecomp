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
            cue = "a9000300@80177970"
            before = report.read_text().count(cue)
            press("dpad_up")
            press("dpad_down")
            if report.read_text().count(cue) != before + 2:
                raise RuntimeError("Expected one native cursor sound per move to and from Quit")
            # Accept on Party must leave the cursor there. Moving down
            # should still open Options in a single step.
            press("dpad_right")
            press("b", 1)
            if "a9002a00@801777d0" in report.read_text():
                raise RuntimeError("Disabled Party triggered the title's selection cue")
            press("dpad_down")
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
            # Wrap through Return to Party. Cancel the warning, then enable
            # and disable it. Neither action should start a progression test.
            press("dpad_up")
            press("dpad_up")
            press("b")
            press("a")
            press("dpad_right")
            press("b")
            press("b")
            # Move up to Crash and Hang Logging. Enabling it
            # alone must keep the normal game save active.
            press("dpad_up")
            press("b")
            diagnostic = next((work / ".config/SecretRecomp").glob("diagnostic-*.log"))
            if list((work / "saves").glob(".test-*")):
                raise RuntimeError("Diagnostics isolated normal progression")
            press("b")
            if "Diagnostic logging stopped" not in diagnostic.read_text(errors="replace"):
                raise RuntimeError("Diagnostics did not stop immediately")
            # Enable Party for the final entry check before wrapping to
            # the progression overrides. Party alone must leave saves live.
            press("dpad_down")
            press("b")
            press("b")
            if list((work / "saves").glob(".test-*")):
                raise RuntimeError("Party unexpectedly isolated normal progression")
            for _ in range(3):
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
            if any("party" in key.lower() for key in pc):
                raise RuntimeError("Party override leaked into settings")
            if "UIPosition" in pc or pc["CrashHangLogging"] != "Off" or pc["FrameRateLimit"] != "60" or pc["VSync"] != "On":
                raise RuntimeError("Settings were not reordered and saved")
            if (pc["AllMissionsUnlocked"],pc["AllSkillsUnlocked"],pc["SonicLevelOverride"]) != ("On","On","99"):
                raise RuntimeError("Debug controls did not save or level wrapping failed")
            if not list((work / "saves").glob(".test-*")):
                raise RuntimeError("Missing isolated test save")
            expected = dict(Jump="y", Brake="x", DashHomingAttack="righttrigger+", SwingDown="righttrigger+")
            if any(config["Gamepad"][k] != v for k, v in expected.items()) or config["KeyboardMouse"]["Jump"] != "J":
                raise RuntimeError("Bindings changed during migration")
            press("a", 2.5)
            press("dpad_up")
            before = report.read_text().count("a9002a00@801777d0")
            press("b", 2)
            if report.read_text().count("a9002a00@801777d0") != before + 1:
                raise RuntimeError("Confirmed Party did not trigger the main-menu selection cue")
            print("Verified Party access, fixed input, Options, VSync, FPS, debug overrides, save isolation and binding migration")
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(8)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
