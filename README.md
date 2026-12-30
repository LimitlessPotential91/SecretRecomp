# Secret Recomp

An experimental native Windows and Linux port for **Sonic and the Secret Rings, USA, revision 0**. The builder accepts a local Wii **RVZ or ISO** with disc ID `RSRE8P`. SecretRecomp is unofficial and is not affiliated with or endorsed by SEGA or Nintendo.

**Use only your own lawfully obtained game data and only where you have authority for the steps involved.** Owning a disc alone may not permit imaging, extraction, decryption, modification or recompilation. You are responsible for checking applicable law and licence terms. The builder translates the game locally. It does not supply the game or grant rights to it.

**Publication is on hold.** The [UK legal audit and release findings](LEGAL.md) identify unresolved questions about full translation, disc protection and prior packages. Automatic disc setup can obtain third-party tools containing Wii key material. Read the audit before use. Do not upload images, extracted files, generated code, built games, keys, saves or caches, including in issue attachments. Review logs for private information.

> [!NOTE]
> **AI-Assisted Development Disclaimer**
>
> This project is developed with significant use of AI-assisted coding tools and is primarily a "vibe-coded" passion project.
>
> Builds are experimental. Stable and pre-release packages have the same distribution checks.
>
> Constructive feedback, bug reports, code reviews and community contributions are welcomed and encouraged.

## Current Testing Status

Secret Recomp is currently in active development. Bugs, crashes, graphical issues and gameplay inconsistencies may occur.

### Platform compatibility

| Platform | Testing status |
|---|---|
| Linux | 🟡 Experimental |
| Windows | Tested under Wine on Linux. Native Windows testing is still needed. |

### Game mode compatibility

| Game mode | Testing status |
|---|---|
| Story Mode | 🟡 Runs — full playthrough not yet completed |
| Party Mode | Disabled by default. Experimental access only. |

The ability to launch the game or enter a game mode does not guarantee full compatibility or completion. Further testing is required before either platform or game mode can be considered fully supported.

Bug reports and compatibility feedback are welcome through the GitHub Issues section.

## Installation and building

### Single-file launchers

The following describes running a locally built launcher. Published alphas predate the audit and some carry older code than their tags. You need an x86-64 CPU with AVX2, BMI and FMA, a working graphics driver, internet for setup and about 15 GB of free space for the first build. Supply your own USA revision 0 RVZ or ISO. No disc data is uploaded.

- **Windows 10 or 11 x64** — open `SecretRecompLauncher.exe`. The launcher uses Windows PowerShell and extracts Python and Tk to local app data. If the system lacks the VC runtime it first offers to install Microsoft's signed redistributable. The launcher is unsigned. Only run a copy from a source you trust.
- **Linux x86-64** — mark `SecretRecompLauncher.Appimage` executable in file properties or run `chmod +x SecretRecompLauncher.Appimage`, then open it. If FUSE is unavailable, use `./SecretRecompLauncher.Appimage --appimage-extract-and-run`. A graphical session with X11 or XWayland is required for Tk.

For disc setup, choose **Browse**, select the image and press **Build Game**. Allow the dependency installation prompts. The first build can take several minutes. Press **Play** when it finishes. On later launches, use **Play** directly. Close the game before rebuilding. Keep the launcher open while building.

For a supported extraction already in the launcher's private `build/game`, choose **Rebuild from local files** after updating. This validates `sys/main.dol` and skips DolphinTool and nodtool. Only use a complete, authorised extraction. Other build tools and the runtime source may still be downloaded. For a new disc image use **Build Game**. **Play** starts the previously built game. Source users can run `python3 builder.py --rebuild` on Linux or `Builder.bat --rebuild` on Windows to reuse the extracted files.

The launchers keep game files and tools in a writable per-user directory. On Windows this is `%LOCALAPPDATA%\SecretRecomp`. On Linux it is `$XDG_DATA_HOME/SecretRecomp` or `~/.local/share/SecretRecomp`. The executable is inside `build` and the build log is in `.local/build.log`. The source builder uses the project directory instead. Moving the launcher does not move the game.

Windows setup uses a private MSYS2 installation by default. It downloads a checksum-pinned MSYS2 base and runs pacman to install the CLANG64 tools. It also checks the Microsoft Visual C++ x64 runtime required by DolphinTool and requests installation of the Microsoft-signed redistributable if needed. Windows may request administrator approval.

Linux setup uses APT, DNF or pacman with PolicyKit approval for missing system packages. Your distribution must provide SDL3 development packages and a compatible toolchain. On Fedora Atomic desktops such as Bazzite it uses DNF, RPM signature checks and cpio to extract development packages privately. This path expects the host compiler support libraries, system headers, graphics and sound runtimes. On unsupported distributions use the manual setup below. The launcher cannot install graphics drivers.

### Optional Vulkan warm-up

After **Build Game**, close the game and select **Warm up Vulkan** on Windows or Linux. Watch the progress for each stage, then select **Play**. You can skip warm-up and play directly. The source equivalent is `python3 builder.py --warmup` or `Builder.bat --warmup`.

On a new installation this prepares the built-in clear and presentation shaders and their pipelines. After you play, it can also prepare effects that the game has recorded locally. This is especially useful after a renderer or driver update. Unknown effects and new combinations of settings can still cause work during gameplay. OpenGL prepares known programs in its own context when you play.

**Cancel warm-up** or close the launcher to stop. The worker leaves saves and settings alone and replaces the cache only after writing a complete snapshot. If it fails, see `.local/warmup.log` in the installation folder. The launcher offers to play once with shader caching disabled. This can increase first-use delays. A Vulkan driver problem may still require switching to OpenGL.

Normal play also saves new shader and pipeline data. Compatible snapshots in `build/shader-cache` are reused automatically. The game, renderer, GPU, driver and Vulkan cache identifier must match. Keep the local shader history under `build/title-data` for rebuilding after changes. An unchanged completed warm-up can return immediately. Vulkan still creates live device objects when you play.

### Windows source installation

1. Extract `SecretRecomp-source.zip` to a writable directory. Install [MSYS2](https://www.msys2.org/) in `C:\msys64` or set the Windows environment variable `MSYS2_ROOT` to the installation folder. Use a current, fully updated installation. If pacman asks to close the terminal during a system update, reopen the CLANG64 shell and finish the update.
2. Open **MSYS2 CLANG64** and paste this single package command. It includes Git, Python, Tcl/Tk, the compiler, linker, LLVM utilities, CMake, Ninja, the graphics libraries and 7-Zip.

```sh
pacman -S --needed git mingw-w64-clang-x86_64-{python,tk,clang,llvm,llvm-tools,lld,winpthreads,cmake,ninja,sdl3,sdl3-ttf,glfw,vulkan-headers,vulkan-loader,shaderc,7zip}
```

3. Double-click **Builder.bat** from the source folder. Select your image and press **Build Game**. The builder will fetch DolphinTool from the [official Dolphin distribution](https://dolphin-emu.org/download/) and the pinned nodtool extractor separately. To supply DolphinTool yourself, keep it with its support files and add its directory to PATH. For manual command-line builds install the [Visual C++ x64 runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe) if needed.
4. Use **Play** or open `build\SecretRings.exe`. Keep `title.dll`, the copied CLANG64 DLLs and the game directory beside the executable. If the compiler reports missing Vulkan portability types, rebuild from the updated builder so it regenerates Ninja flags. CLANG64 supplies its own Vulkan headers and loader.

### Linux source installation

Use Python 3.10+ with Tk, Git, Clang, Ninja, CMake, GLFW, SDL 3.2+, SDL3_ttf, Vulkan headers and loader, Shaderc, OpenGL, BlueZ and ALSA development files. On writable Fedora systems run

```sh
sudo dnf install python3-tkinter git gcc clang ninja-build cmake glfw-devel SDL3-devel SDL3_ttf liberation-serif-fonts vulkan-headers vulkan-loader-devel libshaderc-devel libglvnd-devel bluez-libs-devel alsa-lib-devel
./Builder.sh
```

### Command line

Use `python3` on Linux or `Builder.bat` in place of `python3 builder.py` on Windows. Add `--setup` to install missing dependencies. Source CLI builds without this flag use installed system packages. An image build can still fetch Wii Recomp and nodtool. Existing Linux setups can still extract with nodtool alone.

```sh
python3 builder.py --setup "/path/to/game.rvz"
python3 builder.py --setup "/path/to/game.iso"
python3 builder.py --rebuild
```

The builder uses [Wii Recomp](https://github.com/Zontex/wii-recomp/tree/b4ffa87a4efb188340b9a4d87008ef670b576adc), checks the disc header with DolphinTool and uses [nodtool](https://github.com/encounter/nod) to validate and extract the game partition. Rebuilding uses the previously extracted files.

## Playing the game

After building, select **Play** in the builder. Alternatively, launch `./build/SecretRings` on Linux or `build\SecretRings.exe` on Windows. Keep the generated title library, game directory and required runtime libraries alongside the executable. The first launch creates save data and shader caches. Press **Enter** at the title screen.

Choose **Options → PC Settings** below Voice Settings. During a mission, select **Options** between Status and Quit on the pause screen. **F1** also opens the PC page from Options or pause. Back or Save and Return writes `build/PCSettings.ini`. Older numeric and named profiles migrate on launch. Quit to Desktop is below Special Book and asks for a second selection.

Menu navigation uses fixed direction, accept and back controls. Use the arrows, Enter and Escape, or the D-pad or left stick with A and B (Cross and Circle on PlayStation). Move the mouse over a row and left-click to select. Use the mouse wheel to scroll PC settings. The mouse steers the original cursor through recognized menu layouts. Some secondary screens only accept clicks on the current selection.

To open **Status** on the world map, mission list or **Are You Ready?** screen, press **Tab** or the controller's Start equivalent. After Status opens, press the same button again or use Back to dismiss it. You can rebind Status in PC Settings. A saved Back binding still works alongside Start. The prompt shows the saved binding unless it conflicts with fixed menu controls, in which case the default shortcut applies.

## Controls

| Action | Keyboard or mouse | Controller |
|---|---|---|
| Steer | A / D | Left stick horizontal, inverted by default |
| Jump or quick landing | Space | South face button |
| Dash or homing attack | E | Right trigger |
| Brake | Left Shift | East face button |
| Walk backwards | Q | Left trigger |
| Speed Break / Time Break | Up / Down | D-pad up / down |
| Pause during gameplay | Enter | Start (Xbox Menu, PlayStation Options, Switch +) |
| Status on the map, mission list and Are You Ready? | Tab | Start (Xbox Menu, PlayStation Options, Switch +) |
| Lean | W / S | Left stick vertical |
| Quick left / right | Z / C | Left / right bumper |
| Swing up / down | R / F | Assign in settings |
| Shake / raise flying jar | Hold middle mouse button | Hold left stick click |
| Aim and recenter | Mouse and X | Right stick and right stick click |
| Extra actions | Left / right click | North / west face buttons |
| Toggle borderless | F11 | |
| Toggle relative mouse capture | F10 | |

Steering changes polarity automatically during reverse. In Night Palace use **Lean forward** (W or stick up) to lift the carpet and **Lean back** (S or stick down) to lower it. Release the control to hold your current height relative to the flight path.

Catapults draw back automatically. Once fully drawn, press **Dash / Homing attack** once to launch. Press the same button once per launch ring in Levitated Ruin. The expanding red rings still use the timing of your press to determine launch distance. Shake also works.

In Sand Oasis, hold **Shake** to raise the flying jar. Release to let it descend. Use **Jump** when you want to leave it for a higher path. The binding works with the game's flight limits and never forces a dismount.

In **Keyboard and Mouse** or **Controller**, select an action and press the desired input, move a stick or trigger, or move the mouse in the desired direction. Delete clears a binding. Escape cancels capture. F1, F10 and F11 are reserved. If the same button is assigned to Dash and a swing, Dash takes priority. Press Dash once while airborne. The game still checks the equipped skills, cooldown and available targets.

Optional gyro mode requires an SDL controller and driver that expose motion sensors. Players 2–4 use the upstream controller mappings. Device labels and common US menu glyphs follow the active input. Some tutorial graphics, localized textures and unusual remaps retain their Wii prompts.

## Display and diagnostics

- New profiles start at 640 × 480, 4:3, 30 fps, windowed Vulkan, native scale, anti-aliasing off and gyro off. Existing user choices take precedence. Set `WII_RECOMP_RENDERER=opengl` to recover if Vulkan startup fails.
- Choose Windowed, Fullscreen or Borderless. Video Resolution sets the internal target up to 2880 × 2160 before aspect correction. Aspect Ratio selects the game's 4:3 or 16:9 camera and interface layout, including when a loaded profile uses the other format. The view stays centered with black bars on displays of other shapes.
- Render Scale offers Native, Quality, Balanced, Performance and Ultra Performance. The reduced-resolution presets disable separate AA and scale the result to the output using the presentation sampler. AMD FSR 3 is unimplemented.
- At Native scale choose Off, FXAA or TAA. 4× SSAA is available through 960p. 4× MSAA requires OpenGL and hardware support.
- VSync is between Render Scale and Frame Rate Limiter. It starts off and can be changed while playing. When enabled, the display refresh rate can limit presentation even if the limiter is set to Unlimited.
- Frame Rate Limiter supports 30, 60, 120 and Unlimited. Gameplay still advances at 30 Hz. At 60 and 120 the renderer draws one or three intermediate views per game tick. These include projected shadows, scenery, animated models, moving sprites, the homing reticle and compatible menu animation. Unlimited selects views by elapsed time since each set became available. A 144 Hz display can show repeated views because the renderer produces at most 120 distinct views per second.
- Scene cuts, newly visible objects, some effects and menu animations can move at the original rate. If a scene needs an immediate graphics read, the game can skip interpolation for that frame. Extra views increase GPU work and memory use. Use the 30 fps option for the lowest cost. Only TAA mixes colour from another frame.
- **FPS Overlay** shows display and game rates, process CPU and RAM, and device GPU usage where available. GPU usage displays N/A if the driver exposes no supported counter.
- **Debug Menu → Performance Logging** writes CSV files in `~/.config/SecretRecomp` (on Windows, under the user profile if HOME is unset). Each file contains per-frame timing, draw and transfer counts, shader activity, scene estimates, recent file and sound requests, input events and resource usage. Switch logging off before collecting the file.
- **Debug Menu → Crash and Hang Logging** creates a separate `diagnostic-*.log` in the same folder. Enable it before reproducing the problem. It records faults, frame counts, progression overrides and the steps through goal acceptance, results music, XP, pause and resume. An `Archive DVD callback` entry shows the read result in bytes or a negative error code. Check for private paths before sharing the log. This option works independently of Performance Logging and does not change saving.
- The watchdog records the display and graphics stages after a second without frames. It flags a possible hang after five seconds without frames or without progress through a monitored automatic transition. It ignores time spent waiting for player input. When the game next polls, the log can also include thread stacks, interrupts, queued replies and audio buffer statistics. Long loads can trigger warnings. The watchdog records recovery and never advances the game itself.
- See [PROGRESS.md](PROGRESS.md) for known limitations.

See [Vulkan profiling and frametime results](PERFORMANCE.md) for the Windows build measurements under Wine, limitations and instructions for analysing your own performance logs.

## Experimental Party Mode

Party stays on the main menu with a dimmed label. Selecting it shows an availability notice. Windows and Linux releases and pre-releases use the same default.

For this session, open **Options → PC Settings → Debug Menu → Enable Experimental Party Mode**. Read the warning and choose Accept to enable or Back to cancel. Return to the main menu and select Party as usual. Party Mode is unsupported and may crash or softlock. Switch the option off to block entry again. Restarting clears the override. It does not change PCSettings.ini, unlock content or activate temporary progression saves.

Developers can change `PARTY_MODE_ENABLED_BY_DEFAULT` in `src/pc.h` from `0` to `1` and rebuild the executable and title library together. The Debug Menu and main menu share `pc_main_blocked` in `src/pc.c`. The title integration in `integrate.py` checks the live selection before accepting it.

## Testing missions and abilities

Open **PC Settings → Debug Menu**. All three overrides start off. All Missions Unlocked opens the world and mission lists without assigning medals and skips new mission notices. All Skills Unlocked makes skills available in Skill Ring customization, activates the soul gauge, Speed Break and Time Break, and skips skill acquisition notices. Breaks still consume souls. Other skill costs and equipment restrictions still apply. Sonic Level Override supports Off and levels 1 through 99. Hold Left or Right to scroll. Left from Off selects 99. Changing the level adjusts skill points and other level rewards. While a level is forced, the results screen awards no XP so Sonic stays at the selected level. Mission scores and medals still appear.

**Enabling any progression override makes the rest of that session temporary.** The game copies your title data into a private test folder and discards the copy on normal exit. Turn off all three overrides, save PC Settings and relaunch to resume saving normal progress. Both logging options can be used together during normal progression.

## Checking interpolation

Both rendering backends replay the same recorded GX draws. Matched objects can change position and transform between ticks. Matched menu strips can also change opacity. The game still controls input, collision, animation, spawning and visibility. The renderer draws the original view last, with its original depth and sampling state.

| Draw type | Behaviour between game ticks |
| --- | --- |
| Projected shadows | Move the silhouette in light space and the receiving surface's texture projection at the same fraction of the tick as the scene. Identify the projection from the copied colour texture and its position-generated coordinates. |
| Soul orbs, billboards and blended particles | Match immediate triangles and quads and move corresponding corners in camera space. Quads can advance to another atlas cell of the same layout. Texture frames, colour and opacity stay discrete. |
| Batched weather | Match by batch layout and slot. Reject unusually large jumps when drops wrap around the weather volume. |
| Scenery, models and other connected geometry | Keep pieces that share a camera together when distinct draws agree on the previous view. Track shadow projections per surface. Preserve skinned vertices and connected strips. |
| Homing reticle | Move matching pieces together. A target switch or missing reticle breaks continuity. |
| [Menu selection and positioning](MENUS.md) | Move matching strip corners and fade vertex opacity between adjacent ticks of the same page and aspect. Keep the current text, texture frame and selection. |
| HUD counters, prompts, movies, wipes and full-screen effect passes | Use the current game draw. These include control glyphs and tutorial overlays. |

Missing history, incompatible draws, large jumps and immediate graphics reads can leave an effect at the original rate. Matching is approximate when identical effects cross or a particle slot is reused. Pause, backend changes and leaving the 3D scene discard gameplay history. A page or aspect change breaks menu continuity.

See the [rendering audit](RENDERING.md) for the Sand Oasis and countdown comparisons, test conditions and remaining platform checks.

After building on Linux, run the following from the project folder with the SDL development headers installed. The synthetic test checks joined meshes, crossing views, repeated models, shadows, sprite ordering, weather, HUD behaviour, cuts and presentation timing, including delayed polls at 144 Hz.

```sh
cc -Isrc -I.local/sdk/usr/include -I.local/work/recomp/runtime -O2 tests/motion.c src/motion.c -lm -o .local/checkgeometry
.local/checkgeometry
```

## Rebuilding the launchers

On Linux x86-64 use Python 3.12+, Git and SquashFS tools with Zstandard support. The following creates private candidates in `.local/candidates/`. It leaves existing launcher downloads alone.

```sh
python3 launcher/compliance.py
python3 -m unittest discover -s tests
python3 launcher/fetch.py
python3 launcher/package.py
python3 launcher/package.py --check .local/candidates
```

Packaging uses checksum-pinned inputs. A change to a moving download such as the AppImage runtime stops the build pending provenance and licence review. The [publication gate](LEGAL.md#release-procedure) also checks unresolved risks. Do not publish private candidates.

## Source and licensing

The SecretRecomp integration is GPL-3.0-or-later. See [LICENSE](LICENSE), [third-party terms and source access](THIRD_PARTY_NOTICES.md) and the [dependency inventory](DEPENDENCIES.md). Third-party materials retain their own terms. Keep `build/`, `.local/` and game-derived outputs private. Nothing here limits rights granted under the applicable free software licences.
