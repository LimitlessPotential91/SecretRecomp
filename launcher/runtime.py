"""Build the Linux Type 2 prefix from the same files supplied in the runtime source ZIP."""
from hashlib import sha256
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

READER = "squashfuse-0.5.2"
INFLATE = "zlib-1.3.2"
UNITS = {
    READER: "swap cache table dir file fs decompress xattr hash stack traverse util nonstd-stat nonstd-pread",
    INFLATE: "adler32 crc32 inffast inflate inftrees uncompr zutil",
}
EXTRA = {
    READER: ("LICENSE gen_swap.sh cache.h common.h decompress.h dir.h file.h fs.h hash.h nonstd-internal.h "
             "nonstd.h squashfs_fs.h squashfuse.h stack.h swap.h table.h traverse.h util.h xattr.h"),
    INFLATE: "LICENSE crc32.h gzguts.h inffast.h inffixed.h inflate.h inftrees.h zconf.h zlib.h zutil.h",
}


def source_names(component):
    return [unit + ".c" for unit in UNITS[component].split()] + EXTRA[component].split()


def build(kit, zig, payload, work):
    """Only the reader and inflate units are compiled. No FUSE code or mount helper."""
    if not payload.startswith(b"hsqs"):
        raise ValueError("Expected a SquashFS filesystem")
    objects = []
    for component, units in UNITS.items():
        directory = work / component
        directory.mkdir()
        for name in source_names(component):
            shutil.copyfile(kit / component / name, directory / name)
        objects.extend(f"{component}/{unit}.c" for unit in units.split())
    for name in ("linux.c", "digest.zig"):
        shutil.copyfile(kit / name, work / name)
    (work / READER / "config.h").write_text("#define HAVE_ZLIB_H 1\n")
    subprocess.run(["sh", "gen_swap.sh", "squashfs_fs.h"], cwd=work / READER, check=True)
    digest = ",".join(map(str, sha256(payload).digest()))
    (work / "payload.h").write_text(f"#define PAYLOAD_SIZE {len(payload)}\n"
                                     f"static const unsigned char payload_digest[32] = {{{digest}}};\n")
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=str(work / "global"), ZIG_LOCAL_CACHE_DIR=str(work / "cache"))
    target = ["-target", "x86_64-linux-musl"]
    subprocess.run([zig, "build-obj", *target, "-O", "ReleaseSmall", "-fstrip", "-femit-bin=digest.o",
                    "digest.zig"], cwd=work, env=env, check=True)
    subprocess.run([zig, "cc", *target, "-Os", "-s", "-static", "-ffunction-sections", "-fdata-sections",
                    "-Wl,--gc-sections", "-DHAVE_UNISTD_H", "-I" + READER, "-I" + INFLATE,
                    "-o", "prefix", "linux.c", "digest.o", *objects], cwd=work, env=env, check=True)
    elf = bytearray((work / "prefix").read_bytes())
    # A Type 2 AppImage has its marker in EI_PAD and the filesystem immediately after the ELF.
    table, = struct.unpack_from("<Q", elf, 40)
    size, count = struct.unpack_from("<HH", elf, 58)
    if (elf[:7] != b"\x7fELF\x02\x01\x01" or elf[8:11] != bytes(3)
            or table + size * count != len(elf) or b"libfuse" in elf.lower() or b"/dev/fuse" in elf):
        raise ValueError("Unexpected AppImage bootstrap")
    elf[8:11] = b"AI\x02"
    return bytes(elf)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit("Usage: python3 runtime.py PATH_TO_ZIG PAYLOAD.sqfs NEW.AppImage")
    with tempfile.TemporaryDirectory() as tmp:
        fs = Path(sys.argv[2]).read_bytes()
        runtime = build(Path(__file__).resolve().parent, Path(sys.argv[1]).resolve(), fs, Path(tmp))
        with Path(sys.argv[3]).open("xb") as stream:
            stream.write(runtime + fs)
            os.fchmod(stream.fileno(), 0o755)
