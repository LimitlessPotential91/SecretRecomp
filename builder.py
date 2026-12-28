"""Local builder for Sonic and the Secret Rings (US)."""
import argparse
import hashlib
import os
from pathlib import Path
import queue
import shutil
import subprocess
import sys
import threading

import integrate

ROOT = Path(__file__).resolve().parent
LOCAL = ROOT / ".local"
ENGINE = LOCAL / "wii-recomp"
WORK = LOCAL / "work/recomp"
BUILD = WORK / "build"
OUT = ROOT / "build"
DISC = OUT / "game"
REV = "b4ffa87a4efb188340b9a4d87008ef670b576adc"
REMOTE = "https://github.com/Zontex/wii-recomp.git"
DOL = "3d74fec5c8b80c035feb1b9adda54563548f6cb5c1c8d7d80c1fda6d680443dd"
WINDOWS = sys.platform == "win32"
EXT = ".exe" if WINDOWS else ""
TITLE = "title.dll" if WINDOWS else "title.so"
PROGRAM = "SecretRings" + EXT
MSYS = Path(os.getenv("MSYS2_ROOT", "C:/msys64")) / "clang64"


def validate(path):
    if path.suffix.lower() not in {".iso", ".rvz"}:
        raise ValueError("Choose an RVZ or ISO disc image.")
    with path.open("rb") as f:
        header = f.read(0x100)
    if path.suffix.lower() == ".rvz":
        if header[:4] != b"RVZ\x01":
            raise ValueError("Invalid RVZ header.")
        header = header[0x58:]
    if header[:8] != b"RSRE8P\x00\x00" or header[24:28] != bytes.fromhex("5d1c9ea3"):
        raise ValueError("Expected Sonic and the Secret Rings, USA (RSRE8P revision 0).")


def check_game(directory):
    file = directory / "sys/main.dol"
    if not file.is_file() or hashlib.sha256(file.read_bytes()).hexdigest() != DOL:
        raise ValueError("Unsupported or damaged main.dol. No game hooks applied.")


def environment():
    env = os.environ.copy()
    env["PYTHONUTF8"] = "1"
    sdk = LOCAL / "sdk/usr"
    if WINDOWS:
        env["PATH"] = str(MSYS / "bin") + os.pathsep + env["PATH"]
    elif (sdk / "bin/clang").exists():
        env.update(SDL3_PREFIX=str(sdk), CPATH=str(sdk / "include"),
                   LIBRARY_PATH=str(sdk / "lib64"), LD_LIBRARY_PATH=str(sdk / "lib64"),
                   PATH=str(sdk / "bin") + os.pathsep + env["PATH"])
    return env


def run(command, cwd=ROOT, log=None):
    with (LOCAL / "build.log").open("a", encoding="utf8") as stream:
        proc = subprocess.Popen(command, cwd=cwd, env=environment(), stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True, errors="replace")
        last = []
        for line in proc.stdout:
            stream.write(line)
            last = last[-8:] + [line]
            if log and line.startswith("["):
                log(line.strip()[:100])
        if proc.wait():
            raise RuntimeError("".join(last)[-1200:] + "\nSee .local/build.log for details.")


def prepare(log):
    LOCAL.mkdir(exist_ok=True)
    (LOCAL / "build.log").write_text("")
    if not (ENGINE / ".git").exists():
        log("Fetching the Wii Recomp source")
        run(["git", "init", "-q", str(ENGINE)])
    if not (ENGINE / "recomp/translate/emit.py").exists():
        run(["git", "fetch", "--depth=1", REMOTE, REV], ENGINE)
        run(["git", "-c", "core.autocrlf=false", "checkout", "--detach", REV], ENGINE)
    if subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ENGINE, text=True).strip() != REV:
        raise RuntimeError("Unexpected Wii Recomp revision in .local/wii-recomp.")
    for tool in ["clang", "ninja"]:
        if not shutil.which(tool, path=environment()["PATH"]):
            raise RuntimeError(f"Missing {tool}. See README.md for build dependencies.")
    OUT.mkdir(exist_ok=True)
    (BUILD / "obj").mkdir(parents=True, exist_ok=True)


def extract(image, log):
    # Keep the previously validated copy intact until extraction succeeds.
    stat = image.stat()
    key = f"{image.resolve()}\n{stat.st_size} {stat.st_mtime_ns}"
    stamp = LOCAL / "image.txt"
    if stamp.exists() and stamp.read_text(encoding="utf8") == key and DISC.is_dir():
        check_game(DISC)
        return
    log("Extracting and validating the game partition")
    staging = LOCAL / "incoming"
    run([sys.executable, ENGINE / "recomp/tools/extract_disc.py", image,
         "--into", staging, "--force"])
    check_game(staging)
    if DISC.exists():
        previous = LOCAL / "previous-game"
        if previous.exists():
            shutil.rmtree(previous)
        DISC.rename(previous)
    staging.rename(DISC)
    stamp.write_text(key, encoding="utf8")


def compile_game(log):
    upstream = ENGINE / "recomp"
    integrate.runtime(upstream, WORK, ROOT / "src")
    generated = BUILD / "generated"
    if not (generated / "translated").exists():
        log("Translating the PowerPC program and its modules")
        run([sys.executable, upstream / "translate/emit.py", DISC / "sys/main.dol",
             generated, "--all-code", "--virtual-bluetooth", "--scale", "1"])
        if not (generated / "title.c").exists():
            raise RuntimeError("Translation did not produce a title.")
        (generated / "translated").touch()
    integrate.patch_title(generated)
    log("Preparing Vulkan and OpenGL")
    run([sys.executable, upstream / "translate/build_file.py", BUILD, "vulkan,opengl"])
    ninja = BUILD / "build.ninja"
    text = ninja.read_text(encoding="utf8")
    # Quote the embedding tool and interpreter for workspaces containing spaces.
    text = text.replace(f'{Path(sys.executable).as_posix()} {(upstream / "translate/embed.py").as_posix()}',
                        f'"{Path(sys.executable).as_posix()}" "{(upstream / "translate/embed.py").as_posix()}"')
    prefix = environment().get("SDL3_PREFIX")
    if prefix and " " in prefix:
        for sub in ("include", "lib64", "lib"):
            path = f"{prefix}/{sub}"
            text = text.replace(path + " ", f'"{path}" ')
    if WINDOWS:
        text = text.replace("-lwinmm", "-lwinmm -lpsapi")
        clang = (MSYS / "bin/clang.exe").as_posix()
        text = text.replace("command = " + clang, f'command = "{clang}"')
    if not WINDOWS and Path("/usr/lib64/libshaderc_shared.so").exists() and not Path("/usr/lib64/libshaderc.so").exists():
        text = text.replace(" -lshaderc ", " -lshaderc_shared ")
    # Preserve the Windows import library's executable name.
    text = text.replace("wii-recomp" + EXT + " | libconsole.a", PROGRAM + " | libconsole.a")
    ninja.write_text(text, encoding="utf8")
    jobs = min(16, os.cpu_count() or 2)
    for target in [PROGRAM if WINDOWS else "wii-recomp", TITLE]:
        run(["ninja", "-j", str(jobs), target], BUILD, log)
    for src, name in [(BUILD / (PROGRAM if WINDOWS else "wii-recomp"), PROGRAM), (BUILD / TITLE, TITLE)]:
        shutil.copy2(src, OUT / name)
    if WINDOWS:
        # Copy only the non-system DLLs required by this build.
        seen = set()
        pending = [OUT / PROGRAM, OUT / TITLE]
        ttf = MSYS / "bin/SDL3_ttf.dll"
        if ttf.is_file():
            shutil.copy2(ttf, OUT / ttf.name)
            pending.append(ttf)
        while pending:
            file = pending.pop()
            listing = subprocess.check_output([MSYS / "bin/llvm-objdump.exe", "-p", file],
                                              text=True, errors="replace")
            for line in listing.splitlines():
                if "DLL Name:" in line:
                    dll = MSYS / "bin" / line.split()[-1]
                    if dll.is_file() and dll not in seen:
                        seen.add(dll)
                        shutil.copy2(dll, OUT / dll.name)
                        pending.append(dll)
    log(f"Ready   {OUT / PROGRAM}")


def build(image, log=print):
    if image:
        image = image.resolve()
        validate(image)
    prepare(log)
    if image:
        extract(image, log)
    check_game(DISC)
    compile_game(log)


def gui():
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
    win = tk.Tk()
    win.title("Secret Recomp   /   Local builder")
    win.minsize(590, 280)
    body = ttk.Frame(win, padding=24)
    body.pack(fill="both", expand=True)
    body.columnconfigure(0, weight=1)
    ttk.Label(body, text="Sonic and the Secret Rings", font=("TkDefaultFont", 18, "bold")).grid(sticky="w")
    ttk.Label(body, text="USA   /   RSRE8P     •     Select your RVZ or ISO disc image").grid(sticky="w", pady=(6, 18))
    files = [p for p in ROOT.iterdir() if p.suffix.lower() in {".rvz", ".iso"}]
    path = tk.StringVar(value=str(files[0]) if len(files) == 1 else "")
    ttk.Entry(body, textvariable=path, width=55).grid(row=2, column=0, sticky="ew")

    def choose():
        p = filedialog.askopenfilename(filetypes=[("Wii disc", "*.rvz *.iso *.RVZ *.ISO")])
        if p:
            path.set(p)
    ttk.Button(body, text="Browse", command=choose).grid(row=2, column=1, padx=(10, 0))
    status = tk.StringVar(value="The first build downloads tools. Your game data stays local.")
    ttk.Label(body, textvariable=status, wraplength=535).grid(columnspan=2, sticky="w", pady=14)
    progress = ttk.Progressbar(body, mode="indeterminate")
    progress.grid(columnspan=2, sticky="ew", pady=(0, 18))
    events = queue.Queue()

    def worker(image):
        try:
            build(image, events.put)
            events.put(True)
        except Exception as exc:
            events.put(exc)

    def start():
        go.config(state="disabled")
        play.config(state="disabled")
        progress.start()
        threading.Thread(target=worker, args=(Path(path.get()),), daemon=True).start()

    def update():
        while not events.empty():
            event = events.get()
            if isinstance(event, str):
                status.set(event)
                continue
            progress.stop()
            go.config(state="normal")
            if event is True:
                play.config(state="normal")
            else:
                status.set("Build stopped")
                messagebox.showerror("Build stopped", str(event))
        win.after(100, update)

    go = ttk.Button(body, text="Build native game", command=start)
    go.grid(row=5, column=0, sticky="w")
    play = ttk.Button(body, text="Play", command=lambda: subprocess.Popen([OUT / PROGRAM], cwd=OUT))
    play.grid(row=5, column=1)
    if not (OUT / PROGRAM).exists():
        play.config(state="disabled")
    update()
    win.mainloop()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", nargs="?", type=Path)
    parser.add_argument("--rebuild", action="store_true", help="Use the existing private game folder")
    args = parser.parse_args()
    if args.image or args.rebuild:
        build(args.image)
    else:
        gui()
