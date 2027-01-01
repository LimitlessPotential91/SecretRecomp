"""Unofficial SecretRecomp builder. Use only game data you are authorised to copy
and translate. Choose USA revision 0 game files. See LEGAL.md."""
import argparse
import hashlib
import os
from pathlib import Path
import queue
import re
import shlex
import shutil
import subprocess
import sys
import threading
import tempfile

import external
import integrate
import installation
import dependencies as deps

SOURCE = Path(__file__).resolve().parent
PACKAGED = os.environ.get("SECRET_RECOMP_PACKAGED") == "1"
ROOT = SOURCE
if PACKAGED:
    base = Path(os.environ["LOCALAPPDATA"]) if sys.platform == "win32" else Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")
    ROOT = base / "SecretRecomp"
    ROOT.mkdir(parents=True, exist_ok=True)
LOCAL = ROOT / ".local"
WORK = LOCAL / "work/recomp"
BUILD = WORK / "build"
OUT = ROOT / "build"
DISC = OUT / "game"
REV = installation.REV
VERSION = "0.2.10-alpha"
DOL = "3d74fec5c8b80c035feb1b9adda54563548f6cb5c1c8d7d80c1fda6d680443dd"
WINDOWS = sys.platform == "win32"
EXT = ".exe" if WINDOWS else ""
TITLE = "title.dll" if WINDOWS else "title.so"
PROGRAM = "SecretRings" + EXT
MSYS = Path(os.getenv("MSYS2_ROOT") or (LOCAL / "msys64" if PACKAGED or not Path("C:/msys64").exists() else "C:/msys64")) / "clang64"
PYTHON = Path(sys.executable)
if WINDOWS and PYTHON.name.lower() == "pythonw.exe":
    PYTHON = PYTHON.with_name("python.exe")


def check_game(directory):
    file = directory / "sys/main.dol"
    if not file.is_file() or file.stat().st_size != 6265440 or hashlib.sha256(file.read_bytes()).hexdigest() != DOL:
        raise ValueError("Unsupported or damaged main.dol. No game hooks applied.")


def environment():
    env = os.environ.copy()
    env["PYTHONUTF8"] = "1"
    sdk = LOCAL / "sdk/usr"
    if WINDOWS:
        # Use only the selected CLANG64 sysroot, including for cached builds.
        for name in ("VULKAN_SDK", "CPATH", "C_INCLUDE_PATH", "LIBRARY_PATH"):
            env.pop(name, None)
        env["MSYS2_ROOT"] = str(MSYS.parent)
        env["MSYSTEM"] = "CLANG64"
        env["PATH"] = os.pathsep.join([str(MSYS / "bin"), env["PATH"], str(MSYS.parent / "usr/bin")])
    elif (sdk / "bin/clang").exists():
        env.update(SDL3_PREFIX=str(sdk), CPATH=str(sdk / "include"),
                   LIBRARY_PATH=str(sdk / "lib64"), LD_LIBRARY_PATH=str(sdk / "lib64"),
                   PATH=str(sdk / "bin") + os.pathsep + env["PATH"])
    return env


def executable(name, env):
    path = shutil.which(str(name), path=env["PATH"])
    if not path:
        raise RuntimeError(f"Missing executable {name}. Check PATH and build dependencies.")
    return path


def run(command, cwd=ROOT, log=None):
    with (LOCAL / "build.log").open("a", encoding="utf8") as stream:
        env = environment()
        if not Path(cwd).is_dir():
            raise RuntimeError(f"Missing working directory {cwd}")
        cmd = [executable(command[0], env), *command[1:]]
        stream.write(redact(subprocess.list2cmdline(cmd)) + "\n")
        stream.flush()
        try:
            proc = subprocess.Popen(cmd, cwd=cwd, env=env, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True, errors="replace",
                                    creationflags=subprocess.CREATE_NO_WINDOW if WINDOWS else 0)
        except OSError as exc:
            raise RuntimeError(f"Cannot start {cmd[0]} in {cwd}: {exc}") from exc
        first_error = []
        last = []
        for line in proc.stdout:
            line = redact(line)
            stream.write(line)
            stream.flush()
            last = last[-8:] + [line]
            if not first_error and re.search(r"\b(?:fatal )?error(?: [A-Z]+\d+)?:", line, re.I):
                first_error.append(line)
            elif first_error and len(first_error) < 4 and line.startswith((" ", "\t")):
                first_error.append(line)
            if log and line.startswith("["):
                log(line.strip()[:100])
        proc.stdout.close()
        if proc.wait():
            details = "".join(first_error)[:1200] if first_error else "".join(last)[-1200:]
            raise RuntimeError(f"{cmd[0]} failed ({proc.returncode})\n{details}\nSee .local/build.log for details.")


def ninja_argument(path):
    # Build files have a second layer of expansion before shell/Win32 parsing.
    value = str(path)
    if any(ch in value for ch in "\r\n\0"):
        raise ValueError("Move the installation to a path without line breaks.")
    quoted = '"' + value + '"' if WINDOWS else shlex.quote(value)
    return quoted.replace("$", "$$")


def redact(text):
    text = re.sub(r"(?i)(https?://)[^/\s]*@", r"\1[redacted]@", text)
    text = re.sub(r"(?i)(https?://[^\s?]+)\?[^\s]+", r"\1?[redacted]", text)
    return re.sub(r"(?i)\b(authorization|token|password|secret|api[_-]?key)[:=]\s*(?:bearer )?[^\s]+",
                  r"\1=[redacted]", text)


def windows_rules(text, prefix):
    # Set the feature guard before *any* forced or indirect Vulkan include.
    text = text.replace("-DGX_WITH_VULKAN", "-DVK_ENABLE_BETA_EXTENSIONS -DGX_WITH_VULKAN")
    if (prefix / "lib/libvulkan.dll.a").exists() and not (prefix / "lib/libvulkan-1.dll.a").exists():
        text = text.replace("-lvulkan-1.dll", "-lvulkan")
    else:
        text = text.replace("-lvulkan-1.dll", "-lvulkan-1")
    return text.replace("-lwinmm", "-lwinmm -lpsapi")


def prepare(log, auto=False):
    LOCAL.mkdir(exist_ok=True)
    log("Checking build dependencies")
    problems = deps.missing(MSYS, environment())
    if WINDOWS:
        try:
            import tkinter
        except ImportError:
            raise RuntimeError("Missing Python Tkinter. Install Python with Tcl/Tk support.")
        pending = MSYS.parent / ".secret-recomp-setup"
        if auto and (problems or pending.exists()):
            deps.install_windows(MSYS, run, log)
    elif auto and problems:
        deps.install_linux(LOCAL, run, log)
    problems = deps.missing(MSYS, environment())
    if problems:
        raise RuntimeError("Missing dependencies: " + ", ".join(problems) + ". See README.md.")
    for name in ("clang", "ninja"):
        run([name, "--version"])
    if WINDOWS:
        run([MSYS / "bin/llvm-objdump.exe", "--version"])
        run([MSYS / "bin/ld.lld.exe", "--version"])
        # Record resolved versions without requiring a working package manager on rebuild.
        packages = MSYS.parent / "var/lib/pacman/local"
        with (LOCAL / "build.log").open("a", encoding="utf8") as stream:
            for package in sorted(packages.glob("mingw-w64-clang-x86_64-*")):
                stream.write(package.name + "\n")
    OUT.mkdir(exist_ok=True)
    (BUILD / "obj").mkdir(parents=True, exist_ok=True)


def compile_game(log, upstream, disc=DISC, out=OUT, progress=None):
    integrate.runtime(upstream, WORK, SOURCE / "src")
    generated = BUILD / "generated"
    if not (generated / "translated").exists():
        log("Translating the PowerPC program and its modules")
        if generated.exists():
            # A crashed translator may leave partial units. Keep the old files privately.
            generated.rename(Path(tempfile.mkdtemp(dir=BUILD)) / "unfinished")
        run([PYTHON, "-E", "-B", upstream / "translate/emit.py", disc / "sys/main.dol",
             generated, "--all-code", "--virtual-bluetooth", "--scale", "1"])
        if not (generated / "title.c").exists():
            raise RuntimeError("Translation did not produce a title.")
        (generated / "translated").touch()
    integrate.patch_title(generated)
    log("Preparing Vulkan and OpenGL")
    run([PYTHON, "-E", "-B", upstream / "translate/build_file.py", BUILD, "vulkan,opengl"])
    ninja = BUILD / "build.ninja"
    text = ninja.read_text(encoding="utf8")
    python = PYTHON.resolve().as_posix()
    embed = (upstream / "translate/embed.py").resolve().as_posix()
    command = next((line for line in text.splitlines() if line.endswith(" $in $out $symbol")), None)
    if not command:
        raise RuntimeError("Unexpected embedding rule in the verified engine.")
    text = text.replace(command, f"  command = {ninja_argument(python)} {ninja_argument(embed)} $in $out $symbol")
    if WINDOWS:
        text = windows_rules(text, MSYS)
        clang = (MSYS / "bin/clang.exe").as_posix()
        text = text.replace("command = " + clang, "command = " + ninja_argument(clang))
    else:
        env = environment()
        for prefix in filter(None, (env.get("SDL3_PREFIX"), env.get("VULKAN_SDK"), str(Path.home() / ".local"))):
            for sub in ("include", "lib64", "lib"):
                path = f"{prefix}/{sub}"
                text = text.replace(path + " ", ninja_argument(path) + " ")
    if not WINDOWS and deps.shaderc_shared(environment()):
        text = text.replace(" -lshaderc ", " -lshaderc_shared ")
    # Preserve the Windows import library's executable name.
    text = text.replace("wii-recomp" + EXT + " | libconsole.a", PROGRAM + " | libconsole.a")
    ninja.write_text(text, encoding="utf8")
    jobs = min(16, os.cpu_count() or 2)
    for target in [PROGRAM if WINDOWS else "wii-recomp", TITLE]:
        log("Compiling the host" if target != TITLE else "Compiling the game")
        # Defer cancellation until Ninja has reaped its workers.
        run(["ninja", "-j", str(jobs), target], BUILD, progress or log)
        log("Checking build results")
    for src, name in [(BUILD / (PROGRAM if WINDOWS else "wii-recomp"), PROGRAM), (BUILD / TITLE, TITLE)]:
        shutil.copy2(src, out / name)
    if WINDOWS:
        # Copy only the non-system DLLs required by this build.
        seen = set()
        pending = [out / PROGRAM, out / TITLE]
        ttf = MSYS / "bin/SDL3_ttf.dll"
        if ttf.is_file():
            shutil.copy2(ttf, out / ttf.name)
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
                        shutil.copy2(dll, out / dll.name)
                        pending.append(dll)
    log("Local compilation complete")


class Cancelled(Exception):
    pass


def build(folder, log=print, auto=False, cancel=None, *, tool=None, paired=None):
    if sys.version_info < (3, 10):
        raise RuntimeError("Python 3.10 or later with Tkinter is required.")

    def step(message):
        if cancel and cancel.is_set():
            raise Cancelled()
        if message is not None:
            log(message)

    with installation.exclusive(LOCAL):
        installation.recover(LOCAL, OUT)
        report = LOCAL / "build.log"
        report.write_text("", encoding="utf8")
        try:
            step("Checking your game")
            source = DISC if folder is None else folder.absolute()
            pending = LOCAL / "pending-install"
            staged = pending / "new"
            staged.mkdir(parents=True)
            importing = False
            if source.is_file():
                image = source
                source = external.paired_folder(image, paired)
                if source is None:
                    if DISC.exists():
                        raise ValueError("Use Play or Rebuild from local files for the existing installation.")
                    if shutil.disk_usage(LOCAL).free < external.RVZ_SIZE + 2 * installation.GAME_SIZE:
                        raise OSError("Not enough space for RVZ staging. Free at least 11 GB or use a folder.")
                    source = external.extract(image, LOCAL, pending, step, tool)
                    importing = True
                else:
                    step("Verifying the extracted folder paired with your image")
            elif paired is not None:
                raise ValueError("Choose an ISO or RVZ to pair with the extracted folder.")
            existing = DISC.is_dir() and source.is_dir() and source.samefile(DISC)
            if not existing and DISC.exists():
                raise ValueError(f"Use Rebuild from local files for the existing installation. "
                                 f"To replace it, first move {DISC} somewhere safe.")
            if not existing and not importing and (LOCAL.resolve().is_relative_to(source.resolve())
                                                   or source.resolve().is_relative_to(LOCAL.resolve())):
                raise ValueError("Choose an extracted game outside the launcher's private tools directory.")
            names = installation.game_files(source)
            check_game(source)
            if not existing and sum((source / name).stat().st_size for name in names) > shutil.disk_usage(LOCAL).free:
                raise OSError(f"Not enough space to copy your game. Free space on {ROOT} and retry.")
            game = source if existing else staged / "game"
            installation.verify(source, names, step, None if existing else game)
            if importing:
                shutil.rmtree(source)
            step("Checking setup")
            prepare(step, auto)
            step("Checking runtime and translator files")
            upstream = installation.engine(LOCAL, step)
            check_game(game)
            compile_game(step, upstream, game, staged, log)
            step("Finishing installation")
            installation.publish(LOCAL, OUT)
            log(f"Ready   {OUT / PROGRAM}")
        except BaseException as exc:
            with report.open("a", encoding="utf8") as stream:
                stream.write(redact(f"{type(exc).__name__}: {exc}\n"))
            raise
        finally:
            installation.recover(LOCAL, OUT)


def installed():
    if (LOCAL / "pending-install/moves.json").exists():
        return False
    try:
        check_game(DISC)
        return all((OUT / name).is_file() and (OUT / name).stat().st_size for name in (PROGRAM, TITLE)) and (
            DISC / "files").is_dir() and all((DISC / p).is_file() for p in installation.SYSTEM)
    except (OSError, ValueError):
        return False


class Warmup:
    """Own only the dedicated pre-launch process, never a running game."""

    phases = {"device": "Checking the Vulkan device", "presentation": "Preparing the display shader",
              "clears": "Preparing clear pipelines", "recipes": "Checking local shader recipes",
              "stages": "Compiling shader stages", "pipelines": "Creating graphics pipelines",
              "saving": "Saving the Vulkan cache"}

    def __init__(self):
        self.cancelled = threading.Event()
        self.process = None

    def cancel(self):
        self.cancelled.set()
        proc = self.process
        if proc is not None and proc.poll() is None:
            # This mode starts no emulation and only publishes by atomic
            # rename. Cancellation cannot interrupt a save or settings write.
            proc.terminate()

    def run(self, report):
        if self.cancelled.is_set():
            return None
        program = OUT / PROGRAM
        if not program.is_file() or not (OUT / TITLE).is_file() or b"SR-WARM " not in program.read_bytes():
            raise RuntimeError("Build Game with the updated launcher before warming shaders.")
        check_game(DISC)
        LOCAL.mkdir(parents=True, exist_ok=True)
        result = None
        recipes = 0
        details = []
        with (LOCAL / "warmup.log").open("w", encoding="utf8") as log:
            with subprocess.Popen([program, "--warmup"], cwd=OUT, env=environment(),
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  text=True, errors="replace",
                                  creationflags=subprocess.CREATE_NO_WINDOW if WINDOWS else 0) as proc:
                self.process = proc
                if self.cancelled.is_set():
                    self.cancel()
                try:
                    for line in proc.stdout:
                        line = redact(line)
                        log.write(line)
                        match = re.fullmatch(r"SR-WARM (\w+) (\d+) (\d+)", line.strip())
                        if not match:
                            details = details[-4:] + [line]
                            continue
                        phase, done, total = match.groups()
                        done, total = int(done), int(total)
                        if phase == "current":
                            result = "The Vulkan cache is up to date. New effects may still compile during play."
                        elif phase == "ready":
                            result = f"Ready with {done} shader stages and {total} pipelines. "
                            result += (f"Checked {recipes} local recipes." if recipes else
                                       "No local recipes yet. Play to discover more effects.")
                        elif phase in self.phases:
                            if phase == "recipes":
                                recipes = total
                            label = self.phases[phase]
                            if total > 1:
                                label += f"  ({done}/{total})"
                            report(label, done, total)
                except BaseException:
                    # The parent alone may receive Ctrl+C. Stop the worker
                    # before Popen.__exit__ waits for it, also on log errors.
                    self.cancel()
                    raise
                finally:
                    self.process = None
                    if self.cancelled.is_set() and proc.poll() is None:
                        proc.kill()
                code = proc.wait()
        if self.cancelled.is_set():
            return None
        if code or result is None:
            raise RuntimeError(f"Vulkan warm-up stopped (exit {code}).\n{''.join(details)[-800:]}"
                               f"\nSee {LOCAL / 'warmup.log'}")
        return result


def gui():
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
    win = tk.Tk()
    win.title(f"SecretRecomp {VERSION}")
    body = ttk.Frame(win, padding=12)
    body.pack(fill="both", expand=True)
    body.columnconfigure(0, weight=1)
    heading = ttk.Frame(body)
    heading.grid(columnspan=2, sticky="ew")
    ttk.Label(heading, text="SecretRecomp  •  Unofficial launcher", font=("TkDefaultFont", 17, "bold")).pack(side="left")
    ttk.Label(body, wraplength=575, text=(
        f"Sonic and the Secret Rings   •   USA revision 0 (RSRE8P)   •   {VERSION}\n"
        "ISO and unrecognised RVZ files need a matching extracted folder.\n"
        "Use authorised copies only. Unaffiliated with SEGA or Nintendo."
    )).grid(columnspan=2, sticky="w", pady=(4, 8))
    path = tk.StringVar()
    entry = ttk.Entry(body, textvariable=path, width=40)
    entry.grid(row=2, column=0, sticky="ew")
    pickers = ttk.Frame(body)
    pickers.grid(row=2, column=1, padx=(10, 0))

    def select_folder():
        return filedialog.askdirectory(title="Select the folder containing sys, files and tmd.bin", mustexist=True)

    def choose(image=False):
        selected = (filedialog.askopenfilename(title="Choose an ISO or RVZ",
                    filetypes=[("Game image", "*.iso *.ISO *.rvz *.RVZ")]) if image else select_folder())
        if selected:
            path.set(selected)

    browse = ttk.Button(pickers, text="Browse folder", command=choose)
    browse.pack(side="left")
    image_button = ttk.Button(pickers, text="ISO / RVZ", command=lambda: choose(True))
    image_button.pack(side="left", padx=(6, 0))

    tools = ttk.LabelFrame(body, text="nodtool  •  Only needed for direct RVZ import", padding=8)
    tools.grid(row=3, columnspan=2, sticky="ew", pady=(8, 0))
    tools.columnconfigure(0, weight=1)
    tool_status = tk.StringVar()
    ttk.Label(tools, textvariable=tool_status, wraplength=545).grid(row=0, columnspan=3, sticky="w")

    def refresh_tool():
        try:
            tool = external.discover(LOCAL)
            if tool:
                tool_status.set(f"Verified {external.VERSION}  •  {tool.name}")
            elif WINDOWS:
                tool_status.set(f"Save {external.ASSET} in its own folder, then select Choose tool.")
            else:
                tool_status.set(f"Save {external.ASSET} in Downloads, allow execution, then select Detect again.")
        except ValueError as exc:
            tool_status.set(str(exc))

    def configure():
        selected = filedialog.askopenfilename(title=f"Select {external.ASSET}",
                    filetypes=[("nodtool", "*.exe" if WINDOWS else "nodtool*"), ("All files", "*")])
        if selected:
            try:
                external.save(LOCAL, Path(selected))
                refresh_tool()
            except (ValueError, OSError) as exc:
                messagebox.showerror("Cannot use this tool", str(exc))

    def reset_tool():
        try:
            (LOCAL / external.SETTINGS).unlink(missing_ok=True)
            refresh_tool()
        except OSError as exc:
            messagebox.showerror("Cannot reset tool selection", str(exc))

    def open_release():
        try:
            if WINDOWS:
                os.startfile(external.UPSTREAM)
            else:
                subprocess.Popen(["/usr/bin/xdg-open", external.UPSTREAM],
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError:
            messagebox.showinfo("Official nodtool release", external.UPSTREAM)

    release = ttk.Button(tools, text="Open official release", command=open_release)
    release.grid(row=1, column=0, sticky="w", pady=(6, 0))
    select_tool = ttk.Button(tools, text="Choose tool", command=configure)
    select_tool.grid(row=1, column=1, pady=(6, 0))
    reset = ttk.Button(tools, text="Detect again", command=reset_tool)
    reset.grid(row=1, column=2, padx=(5, 0), pady=(6, 0))
    url = ttk.Entry(tools, width=60)
    url.insert(0, external.UPSTREAM)
    url.config(state="readonly")
    url.grid(row=2, columnspan=3, sticky="ew", pady=(6, 0))
    ttk.Label(body, wraplength=575, text=(
        "Optional Vulkan warm-up prepares known shaders and pipelines."
    )).grid(row=4, columnspan=2, sticky="w", pady=(6, 0))
    status = tk.StringVar(value="Build Game may request approval to install missing tools.")
    ttk.Label(body, textvariable=status, wraplength=575).grid(row=5, columnspan=2, sticky="w", pady=6)
    progress = ttk.Progressbar(body, mode="indeterminate")
    progress.grid(row=6, columnspan=2, sticky="ew", pady=(0, 10))
    events = queue.Queue()
    job = None
    preparing = False
    cancelled = threading.Event()
    game = None
    closing = False

    def worker(image, warmup, paired):
        try:
            if warmup:
                result = warmup.run(lambda *step: events.put(("progress", step)))
            else:
                def notify(line):
                    count = re.search(r"(?:^\[|\()(\d+)/(\d+)[\])]", line)
                    if count:
                        done, total = map(int, count.groups())
                        if line.startswith("["):
                            line = f"Compiling locally ({done}/{total})"
                        events.put(("progress", (line, done, total)))
                    else:
                        events.put(("status", line))
                build(image, notify, auto=True, cancel=cancelled, paired=paired)
                result = "Build complete. Select Play to launch the game."
            events.put(("done", result))
        except Cancelled:
            events.put(("cancelled", None))
        except Exception as exc:
            events.put(("error", exc))

    def controls(busy=False):
        ready = not busy and installed()
        for widget in (entry, browse, image_button, release, select_tool, reset):
            widget.config(state="disabled" if busy else "normal")
        reuse.config(state="normal" if not busy and (DISC / "sys/main.dol").is_file() else "disabled")
        can_cancel = preparing
        go.config(state="normal" if can_cancel or not busy else "disabled",
                  text="Cancel build" if can_cancel else "Build Game")
        play.config(state="normal" if ready else "disabled")
        warm.config(state="normal" if ready or job else "disabled",
                    text="Cancel warm-up" if job else "Warm up Vulkan")

    def start(warming=False, rebuild=False, paired=None):
        nonlocal job, preparing
        if preparing:
            cancelled.set()
            go.config(state="disabled")
            status.set("Stopping after the current operation. Please keep this window open.")
            return
        if job:
            job.cancel()
            warm.config(state="disabled")
            status.set("Cancelling warm-up…")
            return
        if game is not None and game.poll() is None:
            status.set("Close the running game before rebuilding or warming the cache.")
            return
        if warming:
            job = Warmup()
        elif not rebuild and not path.get():
            choose()
            if not path.get():
                return
        status.set("Checking your game and Vulkan driver…" if job else "Preparing build…")
        preparing = not warming
        cancelled.clear()
        controls(True)
        progress.config(mode="indeterminate")
        progress.start()
        threading.Thread(target=worker, args=(None if rebuild else Path(path.get()), job, paired), daemon=False).start()

    def launch(uncached=False):
        nonlocal game
        try:
            if game is not None and game.poll() is None:
                status.set("The game is already running.")
                return
            if not installed():
                raise OSError("Missing or damaged installation. Rebuild the game first.")
            env = environment()
            if uncached:
                env["WII_RECOMP_NO_SHADER_CACHE"] = "1"
            game = subprocess.Popen([OUT / PROGRAM], cwd=OUT, env=env)
        except OSError as exc:
            messagebox.showerror("Launch failed", f"Cannot start {OUT / PROGRAM}: {exc}")

    def close():
        nonlocal closing
        if preparing:
            closing = True
            start()
        elif job:
            closing = True
            job.cancel()
        else:
            win.destroy()

    def update():
        nonlocal job, preparing
        while not events.empty():
            kind, value = events.get_nowait()
            if kind == "status":
                if not cancelled.is_set():
                    status.set(value)
                    progress.stop()
                    progress.config(mode="indeterminate")
                    progress.start()
                continue
            if kind == "progress":
                if (job and not job.cancelled.is_set()) or (preparing and not cancelled.is_set()):
                    label, done, total = value
                    status.set(label)
                    progress.stop()
                    progress.config(mode="determinate", maximum=max(total, 1), value=done)
                continue
            preparing = False
            was_warming = bool(job)
            job = None
            if closing:
                win.destroy()
                return
            progress.stop()
            progress.config(value=0)
            controls()
            if isinstance(value, external.NeedFolder):
                status.set(str(value))
                if messagebox.askokcancel("Choose matching folder", str(value)):
                    selected = select_folder()
                    if selected:
                        start(paired=Path(selected))
                continue
            if kind == "done":
                status.set(value or "Warm-up cancelled. You can still play.")
            elif kind == "cancelled":
                status.set("Build cancelled. Select Build Game or Rebuild to try again.")
            elif was_warming:
                status.set("Warm-up failed. Play is still available.")
                if messagebox.askyesno("Warm-up failed", f"{value}\n\nPlay once with shader caching disabled?"):
                    launch(uncached=True)
            else:
                status.set("Build stopped")
                messagebox.showerror("Build stopped", f"{value}\n\nBuild log: {LOCAL / 'build.log'}")
        win.after(50, update)

    buttons = ttk.Frame(body)
    buttons.grid(row=7, columnspan=2, sticky="ew")
    go = ttk.Button(buttons, text="Build Game", command=start)
    go.pack(side="left")
    reuse = ttk.Button(buttons, text="Rebuild from local files", command=lambda: start(rebuild=True))
    reuse.pack(side="left", padx=(10, 0))
    warm = ttk.Button(buttons, command=lambda: start(True))
    warm.pack(side="left", padx=10)
    play = ttk.Button(buttons, text="Play", command=launch)
    play.pack(side="right")

    def show_logs():
        messagebox.showinfo("Diagnostic logs", f"Build and setup\n{LOCAL / 'build.log'}\n\n"
                            f"Optional shader warm-up\n{LOCAL / 'warmup.log'}\n\n"
                            "Remove personal paths before sharing error messages.")
    ttk.Button(heading, text="Log locations", command=show_logs).pack(side="right", padx=(8, 0))
    try:
        with installation.exclusive(LOCAL):
            installation.recover(LOCAL, OUT)
    except (OSError, RuntimeError, ValueError) as exc:
        messagebox.showerror("Setup unavailable", str(exc))
        win.destroy()
        return
    refresh_tool()
    controls()
    if installed():
        status.set("Game installed. Select Play. Rebuild only to apply an update.")
    elif DISC.is_dir():
        status.set("Game folder detected. Select Rebuild from local files to finish setup.")
    # Keep the action row visible at the current system font size. Tk can
    # otherwise cap its initial geometry, especially without a window manager.
    def fit(*_):
        win.minsize(body.winfo_reqwidth(), body.winfo_reqheight())

    def schedule_fit(*_):
        win.after_idle(fit)

    for variable in (tool_status, status):
        variable.trace_add("write", schedule_fit)
    win.update_idletasks()
    fit()
    win.protocol("WM_DELETE_WINDOW", close)
    update()
    win.mainloop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", action="version", version="SecretRecomp " + VERSION)
    parser.add_argument("input", metavar="folder-or-image", nargs="?", type=Path)
    parser.add_argument("--tool", type=Path, help="Independently installed nodtool for verified RVZ")
    parser.add_argument("--game-folder", type=Path, help="Pair an ISO or RVZ with its extracted game folder")
    parser.add_argument("--rebuild", action="store_true", help="Use the existing private game folder")
    parser.add_argument("--setup", action="store_true", help="Install missing dependencies before building")
    parser.add_argument("--warmup", action="store_true", help="Prepare known Vulkan shaders and pipelines without playing")
    args = parser.parse_args()
    if (args.game_folder or args.tool) and not args.input:
        parser.error("Tool or folder pairing requires an input image.")
    if args.input and args.rebuild:
        parser.error("Choose an input or --rebuild, not both.")
    if args.warmup:
        if args.input or args.rebuild or args.setup:
            parser.error("Run --warmup separately after building the game.")
        job = Warmup()
        try:
            print(job.run(lambda label, *_: print(label, flush=True)))
        except KeyboardInterrupt:
            job.cancel()
            parser.exit(130, "Warm-up cancelled.\n")
        except (OSError, RuntimeError, ValueError) as exc:
            parser.exit(1, f"Warm-up failed: {exc}\n")
    elif args.input or args.rebuild:
        try:
            build(args.input, auto=args.setup or PACKAGED, tool=args.tool, paired=args.game_folder)
        except (OSError, RuntimeError, ValueError) as exc:
            parser.exit(1, f"Build stopped: {exc}\n")
    else:
        try:
            gui()
        except ImportError as exc:
            sys.exit(f"Missing Python with Tkinter ({exc}). Install Tcl/Tk or use the packaged launcher.")


if __name__ == "__main__":
    main()
