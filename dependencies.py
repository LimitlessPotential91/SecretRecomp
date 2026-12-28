"""Dependency discovery and first-run setup. No downloads at import time."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import urllib.request

WINDOWS = sys.platform == "win32"
WIN_PACKAGES = "clang llvm llvm-tools lld ninja cmake glfw sdl3 sdl3-ttf vulkan-headers vulkan-loader shaderc winpthreads 7zip"
# Pacman version 1~1.4.370.0-1 uses a tilde in the archive filename.
VULKAN_PACKAGES = {
    "vulkan-headers": "ed7e0a87a3292d1665a1c41202d1227679e85bf80aca40b9ad653e0de1a95113",
    "vulkan-loader": "3280a9664681d523bc884ed049481c4c4b802cb4740ead41bb70fcbbb555c2f0",
}
FEDORA = "git gcc clang ninja-build cmake glfw-devel SDL3-devel SDL3_ttf vulkan-headers vulkan-loader-devel libshaderc-devel libglvnd-devel bluez-libs-devel alsa-lib-devel"
ARCH = "git base-devel clang ninja cmake glfw sdl3 sdl3_ttf vulkan-headers vulkan-icd-loader shaderc libglvnd bluez-libs alsa-lib"
DEBIAN = "git build-essential clang ninja-build cmake libglfw3-dev libsdl3-dev libsdl3-ttf0 libvulkan-dev libshaderc-dev libgl-dev libbluetooth-dev libasound2-dev"
DOLPHIN_NAMES = ("DolphinTool.exe", "dolphin-tool.exe", "dolphin-tool", "DolphinTool")
MSYS_URL = "https://github.com/msys2/msys2-installer/releases/download/2026-12-16/msys2-base-x86_64-20261216.sfx.exe"
MSYS_HASH = "a05733f07e50a41649316ed7d850f50ecaf1750b2a1bfba3fd31f9d9dfe41024"
DOLPHIN = "https://dl.dolphin-emu.org/releases/2612/dolphin-2612-x64."
WIN_HASH = "fc5a702ef369a822cd29c61e114ee36499ad747fe7acdc439bc2a907e890f5ad"
LINUX_HASH = "ed4559203f9212cd9a265dd5cdec08219b8918f5b7fea75f9a32a67ac688bd01"


def download(url, dest, digest, log):
    log("Downloading " + url.split("/")[-1])
    temp = dest.with_suffix(".part")
    with urllib.request.urlopen(url, timeout=90) as response, temp.open("wb") as f:
        shutil.copyfileobj(response, f)
    if hashlib.sha256(temp.read_bytes()).hexdigest() != digest:
        raise RuntimeError(f"Checksum mismatch for {url}. File was not run.")
    temp.replace(dest)
    dest.chmod(0o755)


def find_dolphin(local, env):
    for directory in [local / "Dolphin-x64", local / "squashfs-root/usr/bin", local.parent]:
        for name in DOLPHIN_NAMES:
            if (directory / name).is_file():
                return directory / name
    for name in DOLPHIN_NAMES:
        exe = shutil.which(name, path=env["PATH"])
        if exe:
            return Path(exe)


def install_windows(msys, run, log):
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
        run([archive, "-y", "-o" + str(root.parent)], root.parent)
        pending.touch()
    if not bash.exists():
        raise RuntimeError(f"MSYS2 setup did not produce {bash}.")

    def shell(script):
        run([bash, "-lc", script], root)
    log("Checking MSYS2 and installing CLANG64 packages")
    requested = WIN_PACKAGES.split()
    if pending.exists():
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
    shell("pacman -S --needed --noconfirm git " + packages)
    pending.unlink(missing_ok=True)


def install_linux(local, run, log):
    log("Installing Linux build dependencies")
    if Path("/run/ostree-booted").exists() and shutil.which("dnf"):
        # Fedora Atomic hosts have read-only /usr. Keep development files private.
        sdk = local / "sdk"
        sdk.mkdir(exist_ok=True)
        packages = [p for p in FEDORA.split() + ["clang-libs", "clang-resource-filesystem", "cmake-data", "rhash", "libglvnd-core-devel"]
                    if subprocess.call(["rpm", "-q", p], stdout=subprocess.DEVNULL)]
        if packages:
            with tempfile.TemporaryDirectory(dir=local) as tmp:
                run(["dnf", "download", "--repo=fedora", "--arch=x86_64", "--arch=noarch", *packages], tmp)
                for rpm in Path(tmp).glob("*.rpm"):
                    run(["rpmkeys", "--checksig", rpm])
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
        commands = [["apt-get", "update"], ["apt-get", "install", "-y", *DEBIAN.split()]]
    elif shutil.which("dnf"):
        commands = [["dnf", "install", "-y", *FEDORA.split()]]
    elif shutil.which("pacman"):
        commands = [["pacman", "-S", "--needed", "--noconfirm", *ARCH.split()]]
    else:
        raise RuntimeError("No supported package manager. Install the Linux packages in README.md.")
    for command in commands:
        run((["pkexec"] if os.geteuid() else []) + command)


def missing(msys, env):
    problems = []
    for exe in ("git", "clang", "ninja", "cmake", "ld.lld", "llvm-objdump") if WINDOWS else ("git", "clang", "ninja", "cmake"):
        if WINDOWS and exe != "git":
            if not (msys / "bin" / (exe + ".exe")).is_file():
                problems.append("CLANG64 " + exe + ".exe")
        elif not shutil.which(exe, path=env["PATH"]):
            problems.append(exe)
    cmake = shutil.which("cmake", path=env["PATH"])
    if not WINDOWS and cmake:
        try:
            if subprocess.run([cmake, "--version"], env=env, capture_output=True).returncode:
                problems.append("cmake")
        except OSError:
            problems.append("cmake")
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
    script = """
    $ErrorActionPreference='Stop'
    $file=Join-Path $pwd 'vc_redist.x64.exe'
    Invoke-WebRequest -UseBasicParsing https://aka.ms/vs/17/release/vc_redist.x64.exe -OutFile $file
    $sig=Get-AuthenticodeSignature -LiteralPath $file
    if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch 'CN=Microsoft Corporation,') {
        throw 'Invalid Microsoft runtime signature'
    }
    $p=Start-Process -FilePath $file -ArgumentList '/install','/passive','/norestart' -Wait -PassThru
    if ($p.ExitCode -notin 0,3010) { throw ('Microsoft runtime setup failed ' + $p.ExitCode) }
    """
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


def shaderc_shared(env):
    for directory in [*env.get("LIBRARY_PATH", "").split(":"), "/usr/local/lib", "/usr/lib64", "/usr/lib"]:
        if not directory:
            continue
        if (Path(directory) / "libshaderc.so").exists():
            return False
        if (Path(directory) / "libshaderc_shared.so").exists():
            return True
    return False
