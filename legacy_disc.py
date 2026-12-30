"""Repository-only legacy image setup, on hold for legal review.
Automatic setup can acquire third-party tools containing Wii keys.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess

from builder import (LOCAL, DISC, PYTHON, REV, WINDOWS, check_game, environment, executable,
                     run, main, prepare, compile_game)
from dependencies import download

ENGINE = LOCAL / "wii-recomp"
REMOTE = "https://github.com/Zontex/wii-recomp.git"
DOLPHIN_NAMES = ("DolphinTool.exe", "dolphin-tool.exe", "dolphin-tool", "DolphinTool")
DOLPHIN = "https://dl.dolphin-emu.org/releases/2612/dolphin-2612-x64."
WIN_HASH = "fc5a702ef369a822cd29c61e114ee36499ad747fe7acdc439bc2a907e890f5ad"
LINUX_HASH = "ed4559203f9212cd9a265dd5cdec08219b8918f5b7fea75f9a32a67ac688bd01"


def find_dolphin(local, env):
    for directory in [local / "Dolphin-x64", local / "squashfs-root/usr/bin", local.parent]:
        for name in DOLPHIN_NAMES:
            if (directory / name).is_file():
                return directory / name
    for name in DOLPHIN_NAMES:
        exe = shutil.which(name, path=env["PATH"])
        if exe:
            return Path(exe)


def install_vc(local, run, log):
    # The official Windows DolphinTool needs the Microsoft C++ runtime.
    import ctypes
    try:
        for name in ("msvcp140.dll", "msvcp140_atomic_wait.dll", "vcruntime140_1.dll"):
            ctypes.WinDLL(name, winmode=0x800)  # System32
        return
    except OSError:
        pass
    log("Installing Microsoft Visual C++ x64 runtime")
    script = (Path(__file__).resolve().parent / "launcher/vc.ps1").read_text(encoding="utf8")
    run([Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe",
         "-NoProfile", "-NonInteractive", "-Command", script], local)


def check_disc(image, local, env, run, log, auto):
    exe = find_dolphin(local, env)
    if not exe and auto:
        if WINDOWS:
            archive = local / "dolphin.7z"
            download(DOLPHIN + "7z", archive, WIN_HASH, log)
            run(["7z", "x", "-y", archive], local)
        else:
            archive = local / "dolphin.AppImage"
            download(DOLPHIN + "AppImage", archive, LINUX_HASH, log)
            run([archive, "--appimage-extract"], local)
        exe = find_dolphin(local, env)
    if not exe:
        if auto or WINDOWS:
            raise RuntimeError("Missing DolphinTool.exe or dolphin-tool. Put DolphinTool on PATH or use automatic setup.")
        log("DolphinTool unavailable. Using the pinned nodtool extractor and disc checks.")
        return
    if WINDOWS and auto:
        install_vc(local, run, log)
    log(f"Checking disc with {exe.name}")
    if exe.parent == local / "squashfs-root/usr/bin":
        env["LD_LIBRARY_PATH"] = str(exe.parent.parent / "lib")
    try:
        result = subprocess.run([exe, "header", "-i", image, "-j"], cwd=local, env=env,
                                capture_output=True, text=True, timeout=60)
    except OSError as exc:
        raise RuntimeError(f"Cannot run {exe}: {exc}") from exc
    if result.returncode:
        raise RuntimeError(f"{exe.name} failed ({result.returncode}): {result.stderr[-500:]} "
                           "On Windows check the Microsoft Visual C++ x64 runtime.")
    try:
        data = json.loads(result.stdout)
    except json.JSONDecodeError as exc:
        raise RuntimeError(f"{exe} did not return a JSON disc header. Install a current DolphinTool.") from exc
    if data.get("game_id") != "RSRE8P" or data.get("revision") != 0:
        raise ValueError("DolphinTool did not find RSRE8P revision 0.")


def validate(path):
    if path.suffix.lower() not in {".iso", ".rvz"}:
        raise ValueError("Choose an RVZ or ISO disc image.")
    with path.open("rb") as f:
        header = f.read(0x100)
    if path.suffix.lower() == ".rvz":
        if header[:4] != b"RVZ\x01":
            raise ValueError("Invalid RVZ header.")
        header = header[0x58:]
    if header[:8] != b"RSRE8P\x00\x00" or header[24:28] != bytes.fromhex("5d1c9ea3"):
        raise ValueError("Expected Sonic and the Secret Rings, USA (RSRE8P revision 0).")


def extract(image, log):
    # Keep the previously validated copy intact until extraction succeeds.
    stat = image.stat()
    key = f"{image.resolve()}\n{stat.st_size} {stat.st_mtime_ns}"
    stamp = LOCAL / "image.txt"
    if stamp.exists() and stamp.read_text(encoding="utf8") == key and DISC.is_dir():
        check_game(DISC)
        return
    log("Extracting and validating the game partition")
    staging = LOCAL / "incoming"
    run([PYTHON, ENGINE / "recomp/tools/extract_disc.py", image,
         "--into", staging, "--force"])
    check_game(staging)
    if DISC.exists():
        previous = LOCAL / "previous-game"
        if previous.exists():
            previous = LOCAL / ("previous-game-" + str(stat.st_mtime_ns))
        DISC.rename(previous)
    staging.rename(DISC)
    stamp.write_text(key, encoding="utf8")


def build(image, log=print, auto=False):
    if image is None:
        from builder import build as rebuild
        return rebuild(None, log, auto)
    image = image.resolve()
    validate(image)
    prepare(log, auto, legacy=True)
    if not (ENGINE / ".git").exists():
        log("Fetching the Wii Recomp source")
        run(["git", "init", "-q", str(ENGINE)])
    if not (ENGINE / "recomp/translate/emit.py").exists():
        run(["git", "fetch", "--depth=1", REMOTE, REV], ENGINE)
        run(["git", "-c", "core.autocrlf=false", "checkout", "--detach", REV], ENGINE)
    if subprocess.check_output([executable("git", environment()), "rev-parse", "HEAD"], cwd=ENGINE, env=environment(), text=True).strip() != REV:
        raise RuntimeError("Unexpected Wii Recomp revision in .local/wii-recomp.")
    check_disc(image, LOCAL, environment(), run, log, auto)
    extract(image, log)
    check_game(DISC)
    compile_game(log, ENGINE / "recomp")


def pick_image():
    from tkinter import filedialog
    return filedialog.askopenfilename(filetypes=[("Wii disc", "*.rvz *.iso *.RVZ *.ISO")])


if __name__ == "__main__":
    main(build, __doc__, pick_image)
