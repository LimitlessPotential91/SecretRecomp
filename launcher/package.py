"""Build asset-free launchers on x86-64 Linux using a private packaging cache."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import os
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
cache = root / ".local/pkg"
out = root / "SecretRecompLauncher"
files = [root / n for n in ("builder.py", "integrate.py", "dependencies.py", "LICENSE", "README.md", "PERFORMANCE.md")]
files += [p for p in sorted((root / "src").iterdir()) if p.suffix in (".c", ".h", ".comp")]
os.environ.update(ZIG_GLOBAL_CACHE_DIR=str(cache / "zigglobal"), ZIG_LOCAL_CACHE_DIR=str(cache / "zigcache"))
stub = cache / "launcher.exe"
subprocess.run([cache / "ziglang/zig", "cc", "-target", "x86_64-windows-gnu", "-Os", "-s", "-Wl,--subsystem,windows",
                root / "launcher/windows.c", "-luser32", "-o", stub], check=True)
exe = out.with_suffix(".exe")
shutil.copyfile(stub, exe)
with ZipFile(exe, "a", ZIP_DEFLATED, compresslevel=6) as z:
    for path in files:
        z.write(path, path.relative_to(root))
    for path in sorted((cache / "win/python").rglob("*")):
        if path.is_file() and "__pycache__" not in path.parts:
            z.write(path, path.relative_to(cache / "win"))
with ZipFile(exe) as z:
    assert z.testzip() is None
with tempfile.TemporaryDirectory(dir=cache) as work:
    app = Path(work) / "AppDir"
    shutil.copytree(cache / "linux/python", app / "python", symlinks=True, ignore=shutil.ignore_patterns("__pycache__"))
    (app / "src").mkdir()
    for path in files:
        shutil.copyfile(path, app / path.relative_to(root))
    shutil.copy2(root / "launcher/AppRun", app)
    (app / "AppRun").chmod(0o755)
    (app / "secret.desktop").write_text("[Desktop Entry]\nType=Application\nName=SecretRecomp\nExec=AppRun\nIcon=secret\nCategories=Game;\n")
    (app / "secret.svg").write_text('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" rx="12" fill="#162744"/><circle cx="32" cy="32" r="21" stroke="#ffd074" stroke-width="6" fill="none"/><path fill="white" d="M26 20v24l18-12z"/></svg>')
    (app / ".DirIcon").symlink_to("secret.svg")
    fs = Path(work) / "app.sqfs"
    subprocess.run(["mksquashfs", app, fs, "-root-owned", "-noappend", "-no-progress", "-comp", "zstd"], check=True)
    image = out.with_suffix(".Appimage")
    with image.open("wb") as stream:
        for p in (cache / "runtime", fs):
            with p.open("rb") as src:
                shutil.copyfileobj(src, stream)
    image.chmod(0o755)
