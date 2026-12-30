# Secret Recomp

**0.2.9-alpha · Private test build · Publication on hold**

An experimental native Windows and Linux port for **Sonic and the Secret Rings, USA, revision 0** (RSRE8P). SecretRecomp is unofficial and is not affiliated with or endorsed by SEGA or Nintendo.

Use only your own legally obtained game data and only where you have authority to copy, extract and translate it. Owning a disc alone may not permit those steps. SecretRecomp supplies no game data or rights to the game. Read the [UK copyright review and publication blockers](LEGAL.md) before use. Disc protection, local translation, historical distribution and some component rights remain unresolved.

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
| Windows | Launcher startup and compiler setup passed on [Windows Server 2022](https://github.com/LimitlessPotential91/SecretRecomp/actions/runs/52864303522). The game ran under Wine. Windows 10/11 game tests remain open. |

### Game mode compatibility

| Game mode | Testing status |
|---|---|
| Story Mode | 🟡 Runs — full playthrough not yet completed |
| Party Mode | Disabled by default. Experimental access only. |

The ability to launch the game or enter a game mode does not guarantee full compatibility or completion. Further testing is required before either platform or game mode can be considered fully supported.

Bug reports and compatibility feedback are welcome through the GitHub Issues section.

## Getting started

**There is no cleared 0.2.9-alpha download.** Check [GitHub Releases](https://github.com/LimitlessPotential91/SecretRecomp/releases) for a future reviewed **Pre-release**. Do not use old downloads. The nine previous pre-releases and their 17 assets were withdrawn on 30 December 2026 as a precaution during the licensing review. See the [withdrawal record](LEGAL.md#withdrawal-status) for the verified status. This precaution implies no legal finding.

The instructions below describe the new launcher. Allow about 15 GB of free space in your account in addition to your input folder. For RVZ imports allow 20 GB in addition to the original image. Use an x86-64 PC with AVX2, BMI and FMA, working graphics drivers and internet for initial setup. Python and the graphical interface are included. Your game stays on your computer.

### Windows

1. When available, download **SecretRecompLauncher.exe** from the reviewed pre-release. Use Windows 10 or 11 x64. Keep the launcher somewhere you can find again.
2. Double-click it. The launcher uses Windows PowerShell to unpack its own files. If the Microsoft Visual C++ runtime is missing, review the prompt and Microsoft's installer. Windows may request administrator approval. The launcher is unsigned. Verify its origin and respect Windows security warnings.
3. For a direct RVZ import, obtain **nodtool-windows-x86_64.exe** yourself from the [official nodtool v2.0.0-alpha.12 release](https://github.com/encounter/nod/releases/tag/v2.0.0-alpha.12). Keep it in a trusted directory. In SecretRecomp select **Choose tool** and select that executable if it was not detected. Skip this step for folder imports.
4. Follow **Prepare your game** below. Setup uses a private MSYS2 compiler installation. A fresh desktop installation including any Microsoft runtime prompt still needs testing.

### Linux

1. When available, download **SecretRecompLauncher.AppImage** for x86-64 Linux. In your file manager, right-click the file, open **Properties → Permissions** and allow execution as a program. The optional terminal equivalent is `chmod +x SecretRecompLauncher.AppImage`.
2. Double-click the file and choose **Run**. A graphical session with X11 or XWayland is required. If FUSE is unavailable, the optional fallback is `./SecretRecompLauncher.AppImage --appimage-extract-and-run` in the download folder.
3. For a direct RVZ import, independently obtain **nodtool-linux-x86_64** from the [official nodtool v2.0.0-alpha.12 release](https://github.com/encounter/nod/releases/tag/v2.0.0-alpha.12). In **Properties → Permissions** allow execution and keep write access private to you. In SecretRecomp select **Choose tool** and pick that file if it was not detected. Skip this step for folder imports.
4. Follow **Prepare your game** below. On Bazzite and other Fedora Atomic systems the launcher uses DNF and RPM signature checks to install development files in your account. The host needs RPM extraction tools, system headers, compiler support libraries, graphics and audio runtimes. On writable Fedora, Debian-family or Arch systems missing packages may require a PolicyKit prompt. Review the requested changes. Distribution repositories need compatible packages, including SDL 3.2 or later. Graphics drivers remain a system requirement.

### Prepare your game

Use only your own legally obtained **Sonic and the Secret Rings, USA, revision 0 (RSRE8P)** where authorised. Keep the original safe. Choose the row matching your input.

| What you have | What to do |
|---|---|
| Extracted game files | Select **Browse folder**. Choose the folder containing **sys**, **files** and **tmd.bin** together. Avoid links, shortcuts and extra files inside **files**. No external tool is required. |
| RVZ | Select **ISO / RVZ** and choose your image. Direct import supports one verified RVZ encoding. The launcher checks the entire file before running the separate tool. Different compression settings can change this fingerprint even for the same game. If prompted, select the matching extracted folder. |
| ISO | Select **ISO / RVZ**. The launcher identifies the US revision from the header and uses an existing authorised extraction. An ISO alone is insufficient. There is no protected-disc decryption step. |

For paired images, the launcher looks beside the image for a folder with the same base name, a folder named **game**, or the required files directly alongside the image. If needed, choose the folder when prompted. The launcher verifies the contents independently. Header recognition alone does not verify that the folder came from that particular disc.

**nodtool** is a separate optional program. SecretRecomp neither includes nor downloads it. Only the two named upstream x64 builds are accepted. The launcher recognises the official filename or a local program named nodtool in standard search locations. It checks the executable against the upstream SHA-256 before running it, checks its version and remembers your manual selection. **Choose tool** changes the selection. **Detect again** clears it and repeats discovery. DolphinTool is unnecessary.

1. Select **Build Game**. Wait while the launcher checks the data, makes a private copy, prepares missing build tools, verifies the runtime and translator downloads, then generates, compiles and links locally. Keep the internet connection available during initial setup. Counts show progress within each step. Your own input files stay local.
2. Select **Play**. Later, reopen the same launcher and press **Play** again. You can play offline without the external tool or another build. Keep the installed game folder, saves, settings and caches in place.

**Updating** — close the game and open the newer verified launcher using the same account. Choose **Rebuild from local files** once to apply changes. It reuses the installed game folder. Keep a backup of your saves and settings. A second folder cannot overwrite an existing installation.

**Optional Vulkan warm-up** — with the game closed, select **Warm up Vulkan**, then **Play**. You may skip this entirely. Warm-up prepares built-in pipelines and known effects from earlier play. New effects can still cause delays. **Cancel warm-up** stops the worker without replacing a complete cache. A failed warm-up offers a one-time launch without shader caching. OpenGL prepares its programs during play.

### Help and diagnostics

- **Missing or incompatible tool** — check the operating system, x64 filename, version and permissions. Select the original executable, not an archive, shortcut, wrapper or unrelated utility. A changed file is rejected even at a saved location. Use **Detect again** if you moved it. Folder import and Play work without it.
- **Invalid game** — check the folder level, region and revision. A changed or incomplete file can fail verification. Keep unrelated files outside the game tree. Do not rename images or change the checks.
- **Interrupted setup** — select **Cancel build** and wait for the active operation to finish. Reopen and retry after a crash. The launcher rolls back interrupted installation moves. Use **Rebuild from local files** if the private game folder already exists. For a damaged installation, close the game and move only the damaged `build/game` folder somewhere safe before selecting a complete replacement.
- **Setup failed** — check the internet connection, available space and permission prompts. A checksum failure prevents use of that download. Retry later or report it. Avoid bypassing security checks. If a Windows update stops, wait for the installer to exit before retrying. Report persistent signature failures or a stalled update with the last step shown. Never turn off package signature checks.
- **Game or graphics problems** — update your graphics driver, skip warm-up and check the display options below. This is an experimental build.
- **Log locations** shows the paths. On Windows the installation is in `%LOCALAPPDATA%\SecretRecomp`. On Linux it is in `$XDG_DATA_HOME/SecretRecomp` or `~/.local/share/SecretRecomp`. Hidden directories may require showing hidden files. Look for `.local/build.log` and `.local/warmup.log`. Your local game and settings are inside `build`.
- [Open a GitHub Issue](https://github.com/LimitlessPotential91/SecretRecomp/issues/new) with your launcher version, OS, GPU, last successful step, steps to reproduce and the relevant error text. Remove usernames, personal paths and other sensitive details. Never attach images of the game, game files, disc images, keys, generated code, saves, caches or dumps.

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

## Advanced source builds

The source builder runs in the project directory. Use Python 3.10+ with Tk, `Builder.sh` or `Builder.bat`. On Windows the batch file defaults to `C:\msys64` unless `MSYS2_ROOT` is set. Use the supported extracted folder as above. Automatic setup installs missing dependencies listed in [dependencies.py](dependencies.py). Source command examples follow.

```sh
python3 builder.py --setup "/path/to/extracted folder"
python3 builder.py --rebuild
python3 builder.py --warmup
```

Without `--setup` the source CLI expects an existing compiler and development libraries. The translator and runtime files are still checked and may be downloaded. The same importer is shared with the graphical launchers. The source CLI can also accept an image and an explicit paired folder with `--game-folder`, or an independently installed program with `--tool`. The historical downloader has been removed.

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
