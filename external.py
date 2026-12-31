"""Local-only image import. Never download, unpack or install an external tool."""
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile

import installation

WINDOWS = sys.platform == "win32"
VERSION = "2.0.0-alpha.12"
UPSTREAM = "https://github.com/encounter/nod/releases/tag/v" + VERSION
# Published sizes and SHA-256 digests of the x86-64 release assets.
ASSET, SIZE, DIGEST = (
    ("nodtool-windows-x86_64.exe", 3399168, "f65de62c44f0ad5d179eff85bd1e92099713ffacbf717f651fb761129a25c7bc")
    if WINDOWS else
    ("nodtool-linux-x86_64", 3585448, "ee8345c004248eb82a86dd0c6068e0fcf3dc75baf68d18fe949bf4589822f5a5"))
SETTINGS = "external-tool.json"

# The external writer joins paths from the container before we can inspect
# its output. Only a reviewed, already plain-data RVZ layout may reach it.
RVZ_SIZE = 3208547056
RVZ_SHA256 = "9ae5113baa22818f40455aa8308f45c126233ee022f9e527a70db24d4f135924"


class NeedFolder(ValueError):
    """An image can identify the title but needs an authorised local extraction."""


def check_tool(path):
    """Authenticate bytes before any execution, even a version probe."""
    if not path.is_absolute() or (WINDOWS and (not path.drive or path.drive.startswith("\\\\")
                                             or path.suffix.lower() != ".exe")):
        raise ValueError("Select a local nodtool executable using Choose tool.")
    try:
        installation.regular(path)
        info = path.stat()
        if (info.st_size != SIZE or (not WINDOWS and info.st_mode & (stat.S_ISUID | stat.S_ISGID |
                                                                    stat.S_IWGRP | stat.S_IWOTH))
                or hashlib.sha256(path.read_bytes()).hexdigest() != DIGEST):
            raise ValueError(f"Incompatible or changed tool. Select the official {ASSET} v{VERSION}. "
                             "On Linux remove group and public write permission.")
        if WINDOWS and any(p.name.lower().endswith(".dll") for p in path.parent.iterdir()):
            raise ValueError("Place nodtool in its own folder without adjacent DLLs, then choose it again.")
        if not os.access(path, os.X_OK):
            raise ValueError("Allow execution in the file's Properties → Permissions, then choose it again.")
    except OSError as exc:
        raise ValueError("Cannot read nodtool. Choose the installed executable again.") from exc
    return path


def _process_options(cwd):
    # No inherited tokens, Python hooks, preload settings or extra DLL search directories.
    env = {k: os.environ[k] for k in ("SystemRoot", "WINDIR", "TEMP", "TMP", "LANG") if k in os.environ}
    return dict(cwd=cwd, env=env, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                creationflags=subprocess.CREATE_NO_WINDOW if WINDOWS else 0)


def probe(path, local):
    check_tool(path)
    try:
        result = subprocess.run([path, "--version"], **_process_options(local),
                                stdout=subprocess.PIPE, timeout=10)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise ValueError("Could not start nodtool. Check execution permissions and your OS version.") from exc
    # nodtool prints argv[0]'s basename, including the upstream platform
    # suffix. Check that exact name as well as its canonical short name.
    banner = result.stdout.strip()
    names = (b"nodtool", path.name.encode("utf8"))
    version = re.escape(VERSION.encode()) + rb"(?: [0-9a-f]{40})?"
    if result.returncode or not any(re.fullmatch(re.escape(name) + b" " + version, banner) for name in names):
        raise ValueError(f"Unexpected version. Choose nodtool {VERSION} for this platform.")


def save(local, path):
    probe(path, local)
    # Keep only the user-selected path. A saved digest must never establish trust.
    with tempfile.TemporaryDirectory(dir=local) as tmp:
        staged = Path(tmp) / SETTINGS
        staged.write_text(json.dumps(str(path)), encoding="utf8")
        staged.replace(local / SETTINGS)


def discover(local):
    """Do not execute anything found on PATH or in the settings at startup."""
    saved = local / SETTINGS
    if saved.exists():
        try:
            installation.regular(saved)
            if saved.stat().st_size > 65536:
                raise ValueError
            value = json.loads(saved.read_bytes())
            if not isinstance(value, str) or "\0" in value:
                raise ValueError
        except (OSError, ValueError):
            raise ValueError("Unreadable tool settings. Choose nodtool again or reset detection.") from None
        return check_tool(Path(value))
    names = ("nodtool.exe" if WINDOWS else "nodtool", ASSET)
    locations = [Path(p) for p in os.get_exec_path() if p]
    locations += [Path.home() / ".local/bin", Path.home() / ".cargo/bin", Path.home() / "Downloads"]
    if WINDOWS:
        locations.append(Path(os.environ.get("LOCALAPPDATA", "")) / "Programs/nodtool")
    incompatible = False
    for directory in locations:
        if not directory.is_absolute() or (WINDOWS and directory.drive.startswith("\\\\")):
            continue
        for name in names:
            candidate = directory / name
            try:
                if candidate.is_file():
                    return check_tool(candidate)
            except (ValueError, OSError):
                incompatible = True
    if incompatible:
        raise ValueError(f"No compatible nodtool found. Choose the official {ASSET} v{VERSION}.")
    return None


def header(path):
    installation.regular(path)
    suffix = path.suffix.lower()
    if suffix not in (".iso", ".rvz"):
        raise ValueError("Select a USA revision 0 ISO, RVZ or extracted folder.")
    with path.open("rb") as stream:
        data = stream.read(256)
    if suffix == ".rvz":
        if data[:4] != b"RVZ\x01":
            raise ValueError("Invalid RVZ header.")
        # The RVZ disc structure stores a copy of the disc ID in its header.
        data = data[0x58:]
    installation.check_header(data[:28])


def paired_folder(image, selected=None):
    header(image)
    if selected is not None:
        return selected
    for folder in (image.with_suffix(""), image.parent / "game", image.parent):
        if folder.is_dir() and all((folder / name).is_file() for name in installation.SYSTEM):
            return folder
    if image.suffix.lower() == ".iso" or image.stat().st_size != RVZ_SIZE:
        raise NeedFolder("This image needs its extracted game folder. Choose the authorised folder "
                         "containing sys, files and tmd.bin. No disc decryption is performed.")
    return None


def extract(image, local, pending, step, tool=None):
    """Use private input and output, with no writes to the original or a live installation."""
    if image.suffix.lower() != ".rvz" or image.stat().st_size != RVZ_SIZE:
        raise NeedFolder("Choose the corresponding extracted USA revision 0 game folder.")
    snapshot = pending / "input.rvz"
    digest = hashlib.sha256()
    remaining = RVZ_SIZE
    with image.open("rb") as src, snapshot.open("xb") as dest:
        while remaining:
            step(f"Checking RVZ ({RVZ_SIZE - remaining}/{RVZ_SIZE})")
            chunk = src.read(min(remaining, 8 * 1024 * 1024))
            if not chunk:
                raise ValueError("The RVZ ended unexpectedly. Check your input.")
            remaining -= len(chunk)
            digest.update(chunk)
            dest.write(chunk)
        if src.read(1) or digest.hexdigest() != RVZ_SHA256:
            raise NeedFolder("Unrecognised RVZ contents. Select the corresponding extracted game folder.")
    exe = tool if tool is not None else discover(local)
    if not exe:
        raise ValueError(f"Choose tool → {ASSET} v{VERSION} from {UPSTREAM} or use an extracted folder.")
    step("Checking the external tool")
    probe(exe, local)
    step("Reading your RVZ with nodtool")
    output = pending / "extracted"
    try:
        proc = subprocess.Popen([check_tool(exe), "extract", "--validate", snapshot, output],
                              **_process_options(pending), stdout=subprocess.DEVNULL)
    except OSError as exc:
        raise ValueError("Cannot start nodtool. Check the tool and permissions or use a folder.") from exc
    with proc:
        try:
            while True:
                try:
                    code = proc.wait(timeout=0.25)
                    break
                except subprocess.TimeoutExpired:
                    step(None)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    if code:
        raise ValueError(f"nodtool stopped (exit {code}). Check available space or import an intact folder.")
    snapshot.unlink()
    installation.regular(output, True)
    return output
