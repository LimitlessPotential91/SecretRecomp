"""Fail closed on unreviewed source paths, binary content and dependency changes."""
from hashlib import sha256
import json
from pathlib import Path, PurePosixPath
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
REVIEW = "launcher/review.json"
ENGINE = "launcher/engine.json"
RECORD = "REVIEW.md"
REQUIRED = {RECORD, "CORRECTIONS.md", "src/prompts.c", "launcher/runtime.py", "launcher/linux.c",
            "launcher/digest.zig", "launcher/historical.py", "tests/appimage.py",
            "LICENSE", "THIRD_PARTY_NOTICES.md", "DEPENDENCIES.md", "LEGAL.md", "README.md",
            "launcher/windows.c", "launcher/AppRun", "launcher/package.py", "launcher/fetch.py",
            "launcher/compliance.py", "launcher/relink.sh", "licenses/runtime/LGPL2.txt", "launcher/vc.ps1",
            ENGINE, "external.py", "installation.py", "builder.py", "dependencies.py", "integrate.py", "Builder.bat", "Builder.sh",
            ".github/workflows/compliance.yml", REVIEW}
# Match material without storing any proprietary key values. Never log matched content.
SENSITIVE = re.compile(
    rb"-----BEGIN [A-Z ]*PRIVATE KEY-----|version\s+https://git-lfs.github.com/spec/"
    rb"|(?:common|title|wii|nand|console|sd)[ _-]?key(?:s|_?\d+)?[\s\[\]'\"]*[:=]"
    rb"|(?<![0-9a-f])[a-f0-9]{32}(?![0-9a-f])"
    rb"|(?:0x[a-f0-9]{2}\s*,\s*){15}0x[a-f0-9]{2}|(?:\\x[0-9a-f]{2}){16}"
    rb"|[a-z0-9+/]{180,}|data:(?:image|audio|video)/", re.I)
TRANSLATED = re.compile(
    rb"^\s*(?:void\s+(?:m\d+_)?f_[a-f\d]{8}\s*\(void\)|L_8[\da-f]{7}:;)"
    rb"|\bcpu\.lr = 0x8[\da-f]{7}u; f_8[\da-f]{7}\(\);"
    rb"|(?:cpu\.r\[\d+\] = (?:rd\d+s?\(\(cpu|cpu\.r\[)[^;]*;[\\n\s\x22]*){2}", re.M | re.I)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def inspect(name, data):
    path = PurePosixPath(name)
    require(name == path.as_posix() and not path.is_absolute() and ".." not in path.parts
            and "\\" not in name and ":" not in name, f"Unsafe path {name}")
    require(name in {"LICENSE", ".gitignore", ".gitattributes", "launcher/AppRun", REVIEW, ENGINE}
            or path.suffix in {".c", ".h", ".comp", ".zig", ".py", ".md", ".sh", ".bat", ".yml", ".ps1"}
            or (name.startswith("licenses/") and path.suffix == ".txt"), f"Unexpected file {name}")
    require(not re.search(r"(?i)(^|/)(?:build|game|generated|\.local|saves|title-data|shader-cache)(/|$)"
                          r"|(^|/)(?:title|apploader|(?:m\d+_)?(?:part\d+|functions))\.[ch]$", name),
            f"Private or generated path {name}")
    require(data.strip() and not re.search(rb"[\0-\x08\x0b\x0e-\x1f]", data)
            and not data.startswith((b"MZ", b"\x7fELF", b"RVZ", b"PK\x03", b"GIF8", b"RIFF", b"OggS")),
            f"Empty or binary content in {name}")
    try:
        data.decode("utf-8")
    except UnicodeDecodeError:
        raise ValueError(f"Non-UTF-8 content in {name}") from None
    if path.suffix in {".py", ".zig", ".ps1", ".sh", ".bat", ".c", ".h", ".yml"} or name == "launcher/AppRun":
        require(not re.search(rb"(?i)dl\.dolphin-emu\.org|encounter[/]nod/releases/download|"
                              rb"/tools[/]extract_disc|Zontex/wii-recomp\.git", data),
                f"Prohibited external acquisition path in {name}")
    require(not SENSITIVE.search(data), f"Possible key, LFS pointer or encoded asset in {name}")
    require(not TRANSLATED.search(data), f"Possible translated game code in {name}")


def source_files(root=ROOT):
    review = json.loads((root / REVIEW).read_text(encoding="utf8"))
    names = set(review["files"]) | {REVIEW}
    require(len(names) == len({n.casefold() for n in names}) == len(review["files"]) + 1,
            "Duplicate or case-conflicting source paths")
    require("PROGRESS.md" not in names, "Exclude development notes from packages")
    require(REQUIRED <= names, "Required legal or build files missing from manifest")
    require(not names.intersection({"legacy_disc.py", "tests/test_legacy_disc.py"}),
            "Legacy download code must stay out of the repository")
    # Check the development log in Git, but never copy it into public bundles.
    log = root / "PROGRESS.md"
    if log.exists():
        require(log.is_file() and not log.is_symlink(), "Invalid development log")
        inspect("PROGRESS.md", log.read_bytes())
    if (root / ".git").exists():
        tracked = subprocess.check_output(["git", "ls-files", "-z", "--cached"], cwd=root)
        extra = set(tracked.decode().split("\0")[:-1]) - names - {"PROGRESS.md"}
        require(not extra, f"Unreviewed Git paths: {sorted(extra)}")
        # Check the actual staged contents too, even if obscured by working tree edits.
        index = subprocess.check_output(["git", "diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z"],
                                        cwd=root).decode().split("\0")[:-1]
        for name in index:
            staged = subprocess.check_output(["git", "show", ":" + name], cwd=root)
            inspect(name, staged)
            if name in review["locked"] or name == REVIEW:
                require(staged == (root / name).read_bytes(), f"Staged review differs from working file {name}")
    files = {}
    for name in sorted(names):
        require(root in (root / name).resolve().parents, f"Path outside repository {name}")
        path = root / name
        require(path.is_file() and path.resolve() == path, f"Missing or linked file {name}")
        data = path.read_bytes()
        inspect(name, data)
        if name in review["locked"] or name.startswith("licenses/") or name in REQUIRED - {REVIEW, "README.md", "LEGAL.md"}:
            require(sha256(data).hexdigest() == review["locked"].get(name),
                    f"Review licence, provenance and dependency changes for {name}")
        files[name] = data
    require(set(review["locked"]) <= names, "Reviewed dependency or licence was dropped")
    pins = json.loads(files[ENGINE])
    require(pins and all(re.fullmatch(r"(?:runtime|translate)/(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_.-]+", name)
                         and ".." not in name and re.fullmatch("[a-f0-9]{64}", digest)
                         for name, digest in pins.items()), "Invalid engine download list")
    require(not any(re.search(r"(?i)(?:^|/)(?:tools?|extract_disc|dolphintool|nodtool)(?:/|\.|$)", name)
                    for name in pins), "Unapproved engine utility")
    # Also catch changes outside the known downloader and packaging scripts.
    imports = set()
    for name, data in files.items():
        if Path(name).suffix == ".zig":
            require(re.findall(rb'@import\("([^"]+)"\)', data) == [b"std"], "Review changed Zig imports")
        if Path(name).suffix in {".py", ".c", ".h", ".comp"}:
            imports.update(re.findall(r"(?m)^\s*(?:#\s*include\s*<([^>]+)>|(?:from|import)\s+([\w.]+))",
                                      data.decode("utf8")))
    require(sorted(a or b for a, b in imports) == review["imports"], "Review changed dependency imports")
    return files


def check_payload(name, data):
    """Additional content checks on verified interpreter, PE and runtime inputs."""
    require(not data.startswith((b"RVZ\x01", b"PK\x03\x04", b"\x1f\x8b\x08", b"7z\xbc\xaf",
                                 b"!<arch>", b"OggS", b"RIFF", b"GIF8", b"\x89PNG", b"Rar!")),
            f"Unexpected nested binary in {name}")
    lower = data.lower()
    for marker in (b"nodtool", b"dolphintool", b"rsre8p", b"extract_disc.py", b"-----begin private key"):
        require(marker not in lower and marker.decode().encode("utf-16le") not in lower,
                f"Prohibited payload marker in {name}")


def committed(files, root=ROOT):
    """Release comparisons must refer to the actual commit, including file modes."""
    require((root / ".git").exists(), "A release requires the Git checkout")
    require(not subprocess.check_output(["git", "status", "--porcelain", "--untracked-files=normal"], cwd=root),
            "Commit and review all changes before release")
    paths = subprocess.check_output(["git", "ls-tree", "-r", "--name-only", "-z", "HEAD"], cwd=root)
    require(set(paths.decode().split("\0")[:-1]) == set(files) | {"PROGRESS.md"},
            "Release input list differs from HEAD")
    for name, data in files.items():
        require(subprocess.check_output(["git", "show", "HEAD:" + name], cwd=root) == data,
                f"Candidate source differs from HEAD: {name}")


def release_gate(files):
    review = json.loads(files[REVIEW])
    require(review.get("blockers") == [] and review.get("clearance_record") == RECORD
            and RECORD in files and sha256(files[RECORD]).hexdigest() == review.get("locked", {}).get(RECORD),
            f"Publication blocked. See LEGAL.md and {REVIEW}: {review.get('blockers')}")
    versions = re.findall(rb'^VERSION = "([0-9A-Za-z.-]+)"$', files.get("builder.py", b""), re.M)
    require(len(versions) == 1 and files[RECORD].startswith(
        b"# SecretRecomp " + versions[0] + b" distribution review\n"),
        "Publication blocked. Review the current launcher version in REVIEW.md.")


if __name__ == "__main__":
    print(f"Checked {len(source_files())} source files. Publication review is separate.")
