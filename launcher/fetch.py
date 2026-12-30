"""Fetch only reviewed launcher inputs. Packaging rechecks them before use."""
from hashlib import sha256
from pathlib import Path
import shutil
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".local/pkg"
PBS = "https://github.com/astral-sh/python-build-standalone/releases/download/20261215/cpython-3.12.16%2B20261215-x86_64-"
INPUTS = {
    "runtime": ("https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64",
                "617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46"),
    "zig.zip": ("https://files.pythonhosted.org/packages/0c/b7/ecfdce6368cc3664d301f7f52db4fe1004aa7da7a12c4a9bf1de534ff6ab/ziglang-0.13.0-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.musllinux_1_1_x86_64.whl",
                "3ce0c9f16547e5d61b32e0d226926e9a2552ef4b91fccf7ab5ea1a623a77824b"),
    "linux.tgz": (PBS + "unknown-linux-gnu-install_only_stripped.tar.gz",
                  "482ab7e324d42b0701f9ae88a8a86e9591b84a9a89d69e91d760796474609aad"),
    "win.tgz": (PBS + "pc-windows-msvc-install_only_stripped.tar.gz",
                "51ce1061f62891598a63d3adefd55d4e6381ac82f2d2dbc7fe352511789831da"),
}

# Native test runner only. Never part of a launcher.
WINDOWS_CI = {
    "zig-win.zip": ("https://files.pythonhosted.org/packages/e0/0c/66f4710aedf5544e15779ff9c6e770322986e15daf9299b1a4df0be19e09/ziglang-0.13.0-py3-none-win_amd64.whl",
                    "b64b2aa936ebbfeecfbb2611df331a5474edebe1246b98c2f56d6ae4d58b71fc"),
    "win.tgz": INPUTS["win.tgz"],
}

# Inputs for the runtime source and relinking companion.
SOURCES = {
    "type2-runtime-fedfad5.tar.gz": ("https://codeload.github.com/AppImage/type2-runtime/tar.gz/fedfad5",
                                    "21b78d2be9c81347880f0c8cb85cda890dc3d05c148e606f174acebb68aa364c"),
    "fuse-3.15.0.tar.xz": ("https://github.com/libfuse/libfuse/releases/download/fuse-3.15.0/fuse-3.15.0.tar.xz",
                           "70589cfd5e1cff7ccd6ac91c86c01be340b227285c5e200baa284e401eea2ca0"),
    "squashfuse-0.5.2.tar.gz": ("https://github.com/vasi/squashfuse/archive/0.5.2.tar.gz",
                               "db0238c5981dabbd80ee09ae15387f390091668ca060a7bc38047912491443d3"),
    "musl-1.2.5.tar.gz": ("https://musl.libc.org/releases/musl-1.2.5.tar.gz",
                          "a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4"),
    "zlib-1.3.2.tar.gz": ("https://github.com/madler/zlib/archive/refs/tags/v1.3.2.tar.gz",
                          "b99a0b86c0ba9360ec7e78c4f1e43b1cbdf1e6936c8fa0f6835c0cd694a495a1"),
    "zstd-1.5.6.tar.gz": ("https://github.com/facebook/zstd/archive/refs/tags/v1.5.6.tar.gz",
                          "30f35f71c1203369dc979ecde0400ffea93c27391bfd2ac5a9715d2173d92ff7"),
    "mimalloc-2.1.7.tar.gz": ("https://github.com/microsoft/mimalloc/archive/refs/tags/v2.1.7.tar.gz",
                              "0eed39319f139afde8515010ff59baf24de9e47ea316a315398e8027d198202d"),
}


def verified(path, digest):
    if path.is_symlink() or not path.is_file() or sha256(path.read_bytes()).hexdigest() != digest:
        raise RuntimeError(f"Missing or unreviewed packaging input {path.name}. Check upstream and run launcher/fetch.py.")
    return path


def obtain(inputs):
    CACHE.mkdir(parents=True, exist_ok=True)
    for name, (url, digest) in inputs.items():
        path = CACHE / name
        if not path.exists():
            print("Downloading", name)
            with tempfile.TemporaryDirectory(dir=CACHE) as work:
                tmp = Path(work) / name
                with urllib.request.urlopen(url, timeout=120) as response, tmp.open("wb") as stream:
                    shutil.copyfileobj(response, stream)
                verified(tmp, digest).replace(path)
        verified(path, digest)
    return {name: CACHE / name for name in inputs}


if __name__ == "__main__":
    obtain(INPUTS | SOURCES)
