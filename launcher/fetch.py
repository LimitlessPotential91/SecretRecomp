"""Fetch the x86-64 launcher packaging inputs. Run on Linux with Python 3.12+."""
from hashlib import sha256
from pathlib import Path
import shutil
import tarfile
import urllib.request
import zipfile

cache = Path(__file__).resolve().parents[1] / ".local/pkg"
cache.mkdir(parents=True, exist_ok=True)


def fetch(name, url, digest):
    path = cache / name
    if not path.is_file():
        print("Downloading", name)
        temp = path.with_suffix(".download")
        with urllib.request.urlopen(url, timeout=120) as response, temp.open("wb") as stream:
            shutil.copyfileobj(response, stream)
        temp.replace(path)
    if sha256(path.read_bytes()).hexdigest() != digest:
        raise RuntimeError(f"Unexpected checksum for {path}. Check the upstream release before updating.")
    return path


fetch("runtime", "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64",
      "617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46")
zig = fetch("zig.zip", "https://files.pythonhosted.org/packages/0c/b7/ecfdce6368cc3664d301f7f52db4fe1004aa7da7a12c4a9bf1de534ff6ab/ziglang-0.13.0-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.musllinux_1_1_x86_64.whl",
            "3ce0c9f16547e5d61b32e0d226926e9a2552ef4b91fccf7ab5ea1a623a77824b")
with zipfile.ZipFile(zig) as z:
    z.extractall(cache)
(cache / "ziglang/zig").chmod(0o755)
for name, target, checksum in [
    ("linux", "unknown-linux-gnu", "482ab7e324d42b0701f9ae88a8a86e9591b84a9a89d69e91d760796474609aad"),
    ("win", "pc-windows-msvc", "51ce1061f62891598a63d3adefd55d4e6381ac82f2d2dbc7fe352511789831da"),
]:
    url = "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/"
    path = fetch(name + ".tgz", url + f"cpython-3.12.16%2B20261215-x86_64-{target}-install_only_stripped.tar.gz", checksum)
    with tarfile.open(path) as tar:
        tar.extractall(cache / name, filter="data")
