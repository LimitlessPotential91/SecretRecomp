"""Exercise the packaged Type 2 launcher without a display or game data."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import builder
from launcher import package, runtime


def check(root):
    private = root / "temp & space"
    private.mkdir()
    image = root / "Launch $ & test.AppImage"
    image.write_bytes((package.OUT / package.IMAGE).read_bytes())
    image.chmod(0o755)
    env = dict(os.environ, TMPDIR=str(private), XDG_DATA_HOME=str(root / "test data"))

    def run(*args, ok=True):
        proc = subprocess.run([image, *args], env=env, cwd=root, timeout=30,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        assert (proc.returncode == 0) == ok, (args, proc.returncode, proc.stderr[-500:])
        assert not list(private.iterdir())
        return proc.stdout.strip()

    data = image.read_bytes()
    offset = int(run("--appimage-offset"))
    assert data[8:11] == b"AI\x02" and data[offset:offset + 4] == b"hsqs"
    assert all(m not in data[:offset].lower() for m in (b"libfuse", b"/dev/fuse", b"fusermount"))
    version = ("SecretRecomp " + builder.VERSION).encode()
    assert run("--version") == run("--appimage-extract-and-run", "--version") == version
    run("--invalid", ok=False)
    run("--appimage-extract")
    extracted = root / "squashfs-root"
    assert (extracted / "AppRun").read_bytes() == (builder.SOURCE / "launcher/AppRun").read_bytes()
    assert (extracted / "python/bin/python3").is_symlink()
    sentinel = extracted / "keep"
    sentinel.write_text("keep")
    run("--appimage-extract", ok=False)
    assert sentinel.read_text() == "keep"
    for changed in (data[:-1], data[:offset] + b"!" + data[offset + 1:]):
        image.write_bytes(changed)
        run("--version", ok=False)
    with ZipFile(package.OUT / package.RELINK) as kit:
        assert all(name in kit.namelist() for name in ("linux.c", "digest.zig", "runtime.py"))
        assert "fuse-3.15.0.tar.xz" not in kit.namelist()
        for component in runtime.UNITS:
            assert {name for name in kit.namelist() if name.startswith(component + "/")} == {
                component + "/" + name for name in runtime.source_names(component)}


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp))
    print("Verified AppImage launch, arguments, extraction, cleanup, corruption handling and source kit")
