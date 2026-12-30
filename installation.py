"""Private installation, input verification and recoverable file promotion."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager, nullcontext
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import sys

import dependencies

REV = "b4ffa87a4efb188340b9a4d87008ef670b576adc"
PINS = Path(__file__).resolve().parent / "launcher/engine.json"
# Aggregate of UTF-8 relative names, NUL and binary SHA-256 digests, in name order.
GAME = "d3d764471dff64c04dda87fd738b57a8f3a398aaa5443d412c005f59a85ed02e"
GAME_SIZE = 3713571718
SYSTEM = ("sys/boot.bin", "sys/main.dol", "sys/bi2.bin", "sys/fst.bin", "sys/apploader.img", "tmd.bin")


def engine(local, log):
    """Materialise only reviewed runtime and translator inputs, never an entire checkout."""
    pins = json.loads(PINS.read_bytes())
    cache = local / ("engine-" + REV)
    source = local / "wii-recomp/recomp"
    cache.mkdir(exist_ok=True)
    if cache.is_symlink() or any(p.is_symlink() or (p.is_file() and p.relative_to(cache).as_posix() not in pins)
                                 for p in cache.rglob("*")):
        raise ValueError(f"Unexpected files in {cache}. Move the cache aside and retry.")

    def obtain(name):
        target = cache / name
        old = source / name
        target.parent.mkdir(exist_ok=True, parents=True)
        for path in (target, old):
            if path.is_file():
                data = path.read_bytes()
                if hashlib.sha256(data).hexdigest() == pins[name]:
                    if path != target:
                        target.write_bytes(data)
                    return
        url = f"https://raw.githubusercontent.com/Zontex/wii-recomp/{REV}/recomp/{name}"
        dependencies.download(url, target, pins[name], lambda _: None, scratch=local)

    with ThreadPoolExecutor(max_workers=6) as pool:
        for i, _ in enumerate(pool.map(obtain, pins), 1):
            log(f"Checking runtime and translator files ({i}/{len(pins)})")
    return cache


def regular(path, directory=False):
    info = path.lstat()
    if (getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
            or not (stat.S_ISDIR if directory else stat.S_ISREG)(info.st_mode)):
        raise ValueError(f"Expected ordinary files and folders without links. Check {path}.")


def check_header(header):
    if header[:8] != b"RSRE8P\0\0" or header[24:] != bytes.fromhex("5d1c9ea3"):
        raise ValueError("Expected Sonic and the Secret Rings, USA (RSRE8P revision 0).")


def game_files(folder):
    if not folder.is_dir():
        raise ValueError("Choose the extracted game folder containing sys, files and tmd.bin.")
    regular(folder, True)
    names = list(SYSTEM)
    try:
        for name in ("sys", "files"):
            regular(folder / name, True)
        for name in SYSTEM:
            regular(folder / name)
    except FileNotFoundError as error:
        raise ValueError(f"Incomplete game folder. Missing {error.filename}.") from error
    with (folder / "sys/boot.bin").open("rb") as stream:
        header = stream.read(28)
    check_header(header)

    def fail(exc):
        raise exc
    for root, dirs, files in os.walk(folder / "files", onerror=fail):
        for name in dirs:
            regular(Path(root) / name, True)
        for name in files:
            path = Path(root) / name
            regular(path)
            names.append(path.relative_to(folder).as_posix())
    return sorted(names)


def verify(folder, names, log, dest=None):
    """Stream and optionally stage only the game tree. Never import sidecar files."""
    total = hashlib.sha256()
    for i, name in enumerate(names, 1):
        if i == 1 or i % 32 == 0 or i == len(names):
            log(f"Verifying local game files ({i}/{len(names)})")
        path = folder / name
        regular(path)
        digest = hashlib.sha256()
        if dest:
            (dest / name).parent.mkdir(parents=True, exist_ok=True)
        with path.open("rb") as stream:
            with ((dest / name).open("xb") if dest else nullcontext()) as output:
                while chunk := stream.read(1024 * 1024):
                    digest.update(chunk)
                    if output:
                        output.write(chunk)
        total.update(name.encode("utf8") + b"\0" + digest.digest())
    if total.hexdigest() != GAME:
        raise ValueError("Incomplete, modified or damaged game data. Select an intact USA revision 0 folder.")


@contextmanager
def exclusive(local):
    """The OS releases the per-install lock even after an abrupt exit."""
    local.mkdir(exist_ok=True, parents=True)
    with (local / "setup.lock").open("a+b") as stream:
        try:
            if sys.platform == "win32":
                import msvcrt
                msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as error:
            raise RuntimeError("Another launcher is preparing this installation. Wait for it to finish.") from error
        yield


def validate_moves(names):
    if not isinstance(names, list) or not all(isinstance(n, str) for n in names) or len(set(names)) != len(names):
        raise ValueError("Invalid installation journal.")
    for name in names:
        if name not in {"game", "SecretRings", "SecretRings.exe", "title.so"} and not (
                Path(name).name == name and name.lower().endswith(".dll") and ":" not in name):
            raise ValueError("Unexpected installation output.")


def recover(local, out):
    """Rollback unfinished moves. A missing staged file was already promoted."""
    pending = local / "pending-install"
    journal = pending / "moves.json"
    if journal.exists():
        names = json.loads(journal.read_bytes())
        validate_moves(names)
        for name in reversed(names):
            staged = pending / "new" / name
            backup = pending / "old" / name
            if not staged.exists() and (out / name).exists():
                (out / name).rename(staged)
            if backup.exists():
                backup.rename(out / name)
        journal.unlink()
    if pending.exists():
        shutil.rmtree(pending)


def publish(local, out):
    pending = local / "pending-install"
    staged = pending / "new"
    backup = pending / "old"
    backup.mkdir()
    names = sorted(p.name for p in staged.iterdir())
    validate_moves(names)
    for name in names:
        regular(staged / name, name == "game")
        if (out / name).is_symlink():
            raise ValueError(f"Move the linked installation file aside before rebuilding: {out / name}")
    # Never replace an existing private extraction automatically.
    if "game" in names and (out / "game").exists():
        raise ValueError("Existing game folder found. Use Rebuild or move it aside first.")
    journal = pending / "moves.json"
    temp = pending / "moves.tmp"
    temp.write_text(json.dumps(names), encoding="utf8")
    temp.replace(journal)
    for name in names:
        if (out / name).exists():
            (out / name).rename(backup / name)
        (staged / name).rename(out / name)
    journal.unlink()
