"""Build private candidates or compare a whole candidate set with a clean rebuild."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import stat
import struct
import subprocess
import tarfile
import tempfile
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

if __package__:
    from . import compliance, fetch, runtime
else:
    import compliance
    import fetch
    import runtime

ROOT = fetch.ROOT
OUT = ROOT / ".local/candidates"
EXE = "SecretRecompLauncher.exe"
IMAGE = "SecretRecompLauncher.AppImage"
SOURCE = "SecretRecomp-source.zip"
RELINK = "SecretRecomp-runtime-source.zip"
DESKTOP = b"[Desktop Entry]\nType=Application\nName=SecretRecomp\nExec=AppRun\nIcon=secret\nCategories=Game;\n"
ICON = b'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" rx="12" fill="#162744"/><circle cx="32" cy="32" r="21" stroke="#ffd074" stroke-width="6" fill="none"/><path fill="white" d="M26 20v24l18-12z"/></svg>'


def write_zip(path, entries, stub=b""):
    path.write_bytes(stub)
    with ZipFile(path, "a" if stub else "w") as archive:
        for name, data in sorted(entries.items()):
            entry = ZipInfo(name)
            mode = 0o755 if name in {"Builder.sh", "launcher/AppRun", "launcher/relink.sh", "relink.sh"} else 0o644
            entry.external_attr = (stat.S_IFREG | mode) << 16
            archive.writestr(entry, data, compress_type=ZIP_DEFLATED)
    with ZipFile(path) as archive:
        compliance.require(archive.namelist() == sorted(entries) and
                           all(archive.read(n) == data for n, data in entries.items()),
                           f"Incorrect archive contents in {path.name}")


def private_python(member):
    # These modules are unused by the builder. In particular, _dbm embeds
    # Berkeley DB and ensurepip carries a second copy of the pip wheel.
    p = Path(member.name)
    if set(p.parts) & {"include", "libs", "share", "pkgconfig", "images", "cookiejar0.2",
                       "__pycache__", "ensurepip", "site-packages", "idlelib", "turtledemo",
                       "itcl4.3.9", "thread3.0.7", "tix8.4.3", "demos", "venv"}:
        return False
    return not (p.name.startswith(("_dbm.", "pip", "idle3", "vcruntime140"))
                or p.suffix in {".lib", ".a", ".whl", ".pyc"})


def tree(folder):
    return {p.relative_to(folder).as_posix(): (p.readlink() if p.is_symlink() else p.read_bytes())
            for p in folder.rglob("*") if p.is_symlink() or p.is_file()}


def runtime_sources():
    """Ship exactly the reader and decompression inputs used by the bootstrap."""
    selected = {}
    for name, (_, digest) in fetch.SOURCES.items():
        component = name.removesuffix(".tar.gz")
        path = fetch.verified(fetch.CACHE / name, digest)
        with tarfile.open(path) as src:
            for part in runtime.source_names(component):
                key = component + "/" + part
                entry = src.getmember(key)
                compliance.require(entry.isfile(), f"Invalid runtime source {key}")
                data = src.extractfile(entry).read()
                compliance.check_payload(key, data)
                data.decode("utf-8")
                compliance.require(b"\0" not in data, f"Binary runtime source {key}")
                selected[key] = data
    return selected


def reproducible_stub(path):
    # Zig 0.13 stamps COFF with the build time and rejects --no-insert-timestamp.
    # Locate the standard PE header via DOS e_lfanew. Only modify the new stub.
    data = bytearray(path.read_bytes())
    pe, = struct.unpack_from("<I", data, 0x3c)
    compliance.require(data[:2] == b"MZ" and data[pe:pe+4] == b"PE\0\0", "Invalid Windows stub")
    struct.pack_into("<I", data, pe + 8, 0)
    compliance.check_payload("Windows stub", data)
    compliance.require(b"msvcrt" not in data.lower() and b"ucrtbase" not in data.lower(),
                       "Unexpected CRT dependency in Windows stub")
    return data


def unpack_python(archive_path, root):
    with tarfile.open(archive_path) as archive:
        archive.extractall(root, members=(m for m in archive if private_python(m)), filter="data")
    for name, data in tree(root).items():
        if isinstance(data, bytes):
            compliance.check_payload(name, data)


def build_windows(work, dest, files, compiler, interpreter):
    with ZipFile(compiler) as wheel:
        wheel.extractall(work)
    zig = work / ("ziglang/zig.exe" if os.name == "nt" else "ziglang/zig")
    zig.chmod(0o755)
    stub = work / "stub.exe"
    stub_source = work / "windows.c"
    stub_source.write_bytes(files["launcher/windows.c"])
    # Embed the same signed-installer check used by the source builder.
    script = files["launcher/vc.ps1"].decode("utf8")
    (work / "vc_setup.h").write_text("#define VC_SETUP L" + json.dumps(script) + "\n")
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(work / "global"), ZIG_LOCAL_CACHE_DIR=str(work / "cache"))
    subprocess.run([zig, "cc", "-target", "x86_64-windows-gnu", "-Os", "-s", "-nostdlib",
                    "-isystem", zig.parent / "lib/libc/include/any-windows-any", "-Wl,--subsystem,windows", "-lkernel32",
                    stub_source, "-luser32", "-o", stub], env=env, check=True)
    unpack_python(interpreter, work / "win")
    windows = tree(work / "win")
    compliance.require(all(n.startswith("python/") and isinstance(v, bytes) for n, v in windows.items()),
                       "Unexpected Windows payload")
    write_zip(dest / EXE, files | windows, reproducible_stub(stub))


def build(work, dest, files):
    inputs = {n: fetch.verified(fetch.CACHE / n, d) for n, (_, d) in fetch.INPUTS.items()}
    sources = runtime_sources()
    write_zip(dest / SOURCE, files)
    notices = {n: data for n, data in files.items() if n.startswith("licenses/") or
               n in {"THIRD_PARTY_NOTICES.md", "DEPENDENCIES.md", "LICENSE", "CORRECTIONS.md",
                     "LEGAL.md", "REVIEW.md", "README.md"}}
    kit = work / "runtime-source"
    companions = {name: files["launcher/" + name] for name in ("runtime.py", "linux.c", "digest.zig")}
    for name, data in (sources | companions).items():
        path = kit / name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)
    write_zip(dest / RELINK, sources | companions | notices)
    # Never trust previously expanded caches. Both platforms get the actual
    # project source including the stub, build scripts, notices and licences.
    build_windows(work, dest, files, inputs["zig.zip"], inputs["win.tgz"])
    app = work / "linux"
    unpack_python(inputs["linux.tgz"], app)

    for name, data in (files | {"AppRun": files["launcher/AppRun"], "secret.desktop": DESKTOP,
                                "secret.svg": ICON}).items():
        path = app / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    (app / "AppRun").chmod(0o755)
    (app / ".DirIcon").symlink_to("secret.svg")
    fs = work / "app.sqfs"
    subprocess.run(["mksquashfs", app, fs, "-root-owned", "-noappend", "-no-progress", "-comp", "gzip",
                    "-no-xattrs", "-all-time", "0", "-mkfs-time", "0", "-processors", "1", "-quiet"], check=True)
    payload = fs.read_bytes()
    compliance.require((work / "ziglang/lib/libc/musl/COPYRIGHT").read_bytes() == files["licenses/runtime/musl.txt"],
                       "Check Zig musl notices")
    prefix = runtime.build(kit, work / "ziglang/zig", payload, work)
    compliance.check_payload("AppImage runtime", prefix)
    image = dest / IMAGE
    image.write_bytes(prefix + payload)
    image.chmod(0o755)
    extracted = work / "inspect"
    subprocess.run(["unsquashfs", "-quiet", "-no-progress", "-no-xattrs", "-o", str(len(prefix)),
                    "-d", extracted, image], check=True)
    compliance.require(tree(extracted) == tree(app), "AppImage contents differ")
    # Exercise the actual reader as well as independent unsquashfs.
    subprocess.run([image, "--appimage-extract"], cwd=work, check=True)
    native = work / "squashfs-root"
    compliance.require(tree(native) == tree(app), "Runtime extraction differs")
    for path in app.rglob("*"):
        if path.is_file() and not path.is_symlink():
            other = native / path.relative_to(app)
            compliance.require(bool(path.stat().st_mode & 0o111) == bool(other.stat().st_mode & 0o111),
                               "File lost or gained execution permission")


def checksums(dest):
    names = sorted([EXE, IMAGE, RELINK, SOURCE])
    lines = [f"{sha256((dest / name).read_bytes()).hexdigest()}  {name}\n" for name in names]
    (dest / "SHA256SUMS").write_text("".join(lines), encoding="ascii")


def compare(candidate, expected):
    actual = {p.name for p in candidate.iterdir()}
    compliance.require(actual == {p.name for p in expected.iterdir()}, "Unexpected or missing release files")
    for item in expected.iterdir():
        other = candidate / item.name
        compliance.require(other.is_file() and not other.is_symlink() and
                           sha256(other.read_bytes()).digest() == sha256(item.read_bytes()).digest(),
                           f"Candidate differs from clean build: {item.name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--check", type=Path, metavar="DIR", help="Compare all files with a fresh build")
    modes.add_argument("--release", type=Path, metavar="DIR", help="Compare and enforce publication holds")
    args = parser.parse_args()
    files = compliance.source_files()
    fetch.CACHE.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=fetch.CACHE) as tmp:
        work = Path(tmp)
        dest = work / "artifacts"
        dest.mkdir()
        build(work, dest, files)
        checksums(dest)
        if args.check or args.release:
            compare(args.check or args.release, dest)
            if args.release:
                compliance.committed(files)
                compliance.release_gate(files)
        else:
            OUT.mkdir(exist_ok=True)
            compliance.require(not OUT.is_symlink() and all((dest / p.name).is_file() for p in OUT.iterdir()),
                               "Unexpected candidate directory contents")
            for item in dest.iterdir():
                item.replace(OUT / item.name)
            compliance.require({p.name for p in OUT.iterdir()} == {EXE, IMAGE, SOURCE, RELINK, "SHA256SUMS"},
                               "Unexpected or missing release files")
            print(f"Private candidates only: {OUT}")
    print("Checked source, Windows, Linux and runtime source packages.")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, RuntimeError) as error:
        raise SystemExit(str(error)) from None
