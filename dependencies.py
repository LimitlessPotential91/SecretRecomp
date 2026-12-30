"""Dependency discovery and first-run setup. No downloads at import time."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import urllib.request

WINDOWS = sys.platform == "win32"
WIN_PACKAGES = "clang llvm llvm-tools lld ninja glfw sdl3 sdl3-ttf vulkan-headers vulkan-loader shaderc winpthreads"
# Pacman version 1~1.4.370.0-1 uses a tilde in the archive filename.
VULKAN_PACKAGES = {
    "vulkan-headers": "ed7e0a87a3292d1665a1c41202d1227679e85bf80aca40b9ad653e0de1a95113",
    "vulkan-loader": "3280a9664681d523bc884ed049481c4c4b802cb4740ead41bb70fcbbb555c2f0",
}
FEDORA = "git gcc clang ninja-build glfw-devel SDL3-devel SDL3_ttf vulkan-headers vulkan-loader-devel libshaderc-devel libglvnd-devel bluez-libs-devel alsa-lib-devel"
ARCH = "git base-devel clang ninja glfw sdl3 sdl3_ttf vulkan-headers vulkan-icd-loader shaderc libglvnd bluez-libs alsa-lib"
DEBIAN = "git build-essential clang ninja-build libglfw3-dev libsdl3-dev libsdl3-ttf0 libvulkan-dev libshaderc-dev libgl-dev libbluetooth-dev libasound2-dev"
MSYS_URL = "https://github.com/msys2/msys2-installer/releases/download/2026-12-16/msys2-base-x86_64-20261216.sfx.exe"
MSYS_HASH = "a05733f07e50a41649316ed7d850f50ecaf1750b2a1bfba3fd31f9d9dfe41024"


def download(url, dest, digest, log, *, scratch=None):
    log("Downloading " + url.split("/")[-1])
    # A unique staging directory prevents collisions for matching names like cpu.c and cpu.h.
    with tempfile.TemporaryDirectory(dir=scratch or dest.parent) as tmp:
        temp = Path(tmp) / "payload"
        with urllib.request.urlopen(url, timeout=90) as response, temp.open("wb") as f:
            shutil.copyfileobj(response, f)
        if hashlib.sha256(temp.read_bytes()).hexdigest() != digest:
            raise RuntimeError(f"Checksum mismatch for {url}. File was not run.")
        if dest.suffix == ".exe" or dest.suffix == ".AppImage":
            temp.chmod(0o755)
        temp.replace(dest)


def install_windows(msys, run, log, legacy=False):
    root = msys.parent
    bash = root / "usr/bin/bash.exe"
    pending = root / ".secret-recomp-setup"
    fresh = not bash.exists()
    if fresh:
        if root.name != "msys64":
            raise RuntimeError(f"Missing MSYS2 at {root}. Check MSYS2_ROOT or unset it for automatic installation.")
        if root.exists() and any(root.iterdir()):
            raise RuntimeError(f"Incomplete MSYS2 at {root}. Missing {bash}. Check MSYS2_ROOT.")
        root.parent.mkdir(parents=True, exist_ok=True)
        archive = root.parent / "msys-base.exe"
        download(MSYS_URL, archive, MSYS_HASH, log)
        with tempfile.TemporaryDirectory(dir=root.parent) as stage:
            run([archive, "-y", "-o" + stage], root.parent)
            unpacked = Path(stage) / "msys64"
            if not (unpacked / "usr/bin/bash.exe").is_file():
                raise RuntimeError("Incomplete MSYS2 download. Retry setup.")
            (unpacked / pending.name).touch()
            if root.exists():
                root.rmdir()  # Only the empty directory checked above.
            unpacked.rename(root)
    if not bash.exists():
        raise RuntimeError(f"MSYS2 setup did not produce {bash}.")

    def shell(script):
        run([bash, "-lc", script], root)
    log("Checking MSYS2 and installing CLANG64 packages")
    requested = WIN_PACKAGES.split() + (["7zip"] if legacy else [])
    if pending.exists():
        # An inherited HOME or interrupted login can skip MSYS2's first-run
        # trust setup. Use only the keyring shipped in the verified base.
        log("Preparing MSYS2 package signature checks")
        shell("pacman-key --init && pacman-key --populate msys2")
        log("Updating MSYS2 package databases")
        shell("pacman -Syu --noconfirm")
        shell("pacman -Syu --noconfirm")
        # Install a tested pair together. Do not downgrade existing toolchains.
        archives = []
        for package, digest in VULKAN_PACKAGES.items():
            name = f"mingw-w64-clang-x86_64-{package}-1~1.4.370.0-1-any.pkg.tar.zst"
            download("https://repo.msys2.org/mingw/clang64/" + name, root / name, digest, log)
            archives.append("/" + name)
            requested.remove(package)
        shell("pacman -U --needed --noconfirm " + " ".join(archives))
    packages = " ".join("mingw-w64-clang-x86_64-" + p for p in requested)
    log("Installing the compiler and graphics libraries")
    shell("pacman -S --needed --noconfirm " + ("git " if legacy else "") + packages)
    pending.unlink(missing_ok=True)


def install_linux(local, run, log, legacy=False):
    log("Installing Linux build dependencies")

    def requested(packages):
        return [p for p in packages.split() if legacy or p != "git"]

    if Path("/run/ostree-booted").exists():
        if not all(shutil.which(t) for t in ("dnf", "rpm", "rpmkeys", "rpm2cpio", "cpio")):
            raise RuntimeError("Atomic system needs DNF and RPM extraction tools. See README.md.")
        # Fedora Atomic hosts have read-only /usr. Keep development files private.
        sdk = local / "sdk"
        sdk.mkdir(exist_ok=True)
        packages = [p for p in requested(FEDORA) + ["clang-libs", "clang-resource-filesystem", "libglvnd-core-devel"]
                    if subprocess.call(["rpm", "-q", p], stdout=subprocess.DEVNULL)]
        if packages:
            with tempfile.TemporaryDirectory(dir=local) as tmp:
                run(["dnf", "download", "--repo=fedora", "--arch=x86_64", "--arch=noarch", *packages], tmp)
                for rpm in Path(tmp).glob("*.rpm"):
                    run(["rpmkeys", "--define", "_pkgverify_level all", "--checksig", rpm])
                    run(["bash", "-o", "pipefail", "-c", 'rpm2cpio "$1" | cpio -idm --no-absolute-filenames', "extract", rpm], sdk)
        lib = sdk / "usr/lib64"
        for name in ("GL", "vulkan", "asound", "glfw", "SDL3", "shaderc_shared"):
            dest = lib / ("lib" + name + ".so")
            shared = sorted(Path("/usr/lib64").glob(dest.name + ".[0-9]*"))
            if shared and not dest.exists():
                dest.unlink(missing_ok=True)
                dest.symlink_to(shared[0])
        return
    if shutil.which("apt-get"):
        commands = [["apt-get", "update"], ["apt-get", "install", "-y", *requested(DEBIAN)]]
    elif shutil.which("dnf"):
        commands = [["dnf", "install", "-y", *requested(FEDORA)]]
    elif shutil.which("pacman"):
        commands = [["pacman", "-S", "--needed", "--noconfirm", *requested(ARCH)]]
    else:
        raise RuntimeError("No supported package manager. Install the Linux packages in README.md.")
    for command in commands:
        run((["pkexec"] if os.geteuid() else []) + command)


def missing(msys, env, legacy=False):
    problems = []
    if legacy and not shutil.which("git", path=env["PATH"]):
        problems.append("git")
    for exe in ("clang", "ninja", "ld.lld", "llvm-objdump") if WINDOWS else ("clang", "ninja"):
        if WINDOWS:
            if not (msys / "bin" / (exe + ".exe")).is_file():
                problems.append("CLANG64 " + exe + ".exe")
        elif not shutil.which(exe, path=env["PATH"]):
            problems.append(exe)
    headers = {"SDL3": "SDL3/SDL.h", "GLFW": "GLFW/glfw3.h", "Vulkan headers": "vulkan/vulkan.h",
               "Vulkan beta headers": "vulkan/vulkan_beta.h", "Shaderc": "shaderc/shaderc.h"}
    if WINDOWS:
        includes = [msys / "include"]
        for label, names in {"SDL3": ["libSDL3.dll.a"], "GLFW": ["libglfw3.dll.a"],
                             "Vulkan loader": ["libvulkan.dll.a", "libvulkan-1.dll.a"],
                             "Shaderc": ["libshaderc_shared.dll.a"], "pthread": ["libpthread.a"]}.items():
            if not any((msys / "lib" / name).is_file() for name in names):
                problems.append(label + " import library")
        for dll in ("SDL3.dll", "SDL3_ttf.dll", "glfw3.dll", "vulkan-1.dll", "libshaderc_shared.dll"):
            if not (msys / "bin" / dll).is_file():
                problems.append(dll)
    else:
        headers.update({"ALSA": "alsa/asoundlib.h", "BlueZ": "bluetooth/bluetooth.h", "OpenGL": "GL/gl.h"})
        includes = [Path(p) for p in env.get("CPATH", "").split(":") if p]
        includes += [Path(env.get("SDL3_PREFIX", "/usr")) / "include", Path("/usr/include"), Path("/usr/local/include")]
        libs = [Path(p) for p in env.get("LIBRARY_PATH", "").split(":") if p]
        for base in (Path(env.get("SDL3_PREFIX", "/usr")), Path("/usr"), Path("/usr/local")):
            libs.extend([base / "lib64", base / "lib", *base.glob("lib/*-linux-gnu")])
        for label in ("SDL3", "glfw", "vulkan", "shaderc", "GL", "asound"):
            choices = ("shaderc", "shaderc_shared") if label == "shaderc" else (label,)
            if not any((p / f"lib{name}.so").is_file() for p in libs for name in choices):
                problems.append(f"{label} linker library")
    for label, name in headers.items():
        if not any((p / name).is_file() for p in includes):
            problems.append(f"{label} ({name})")
    return problems


def shaderc_shared(env):
    for directory in [*env.get("LIBRARY_PATH", "").split(":"), "/usr/local/lib", "/usr/lib64", "/usr/lib"]:
        if not directory:
            continue
        if (Path(directory) / "libshaderc.so").exists():
            return False
        if (Path(directory) / "libshaderc_shared.so").exists():
            return True
    return False
