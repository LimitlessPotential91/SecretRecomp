# Secret Recomp

**0.2.10-alpha · Experimental pre-release**

An experimental native Windows and Linux port for **Sonic and the Secret Rings, USA, revision 0** (RSRE8P). SecretRecomp is unofficial and is not affiliated with or endorsed by SEGA or Nintendo.

Use only your own legally obtained game data and only where you have authority to copy, extract and translate it. Owning a disc alone may not permit those steps. SecretRecomp supplies no game data or rights to the game. Read the [UK copyright and licensing review](LEGAL.md) before use. Disc protection, local translation, historical distribution and some component rights remain unresolved.

> [!NOTE]
> **AI-Assisted Development Disclaimer**
>
> This project is developed with significant use of AI-assisted coding tools and is primarily a "vibe-coded" passion project.
>
> Builds are experimental. Stable and pre-release packages have the same distribution checks.
>
> Constructive feedback, bug reports, code reviews and community contributions are welcomed and encouraged.

[Installation guide](#getting-started) · [Troubleshooting](#help-and-diagnostics) · [Controls](#controls) · [Report a bug](https://github.com/LimitlessPotential91/SecretRecomp/issues/new)

## Current Testing Status

Secret Recomp is currently in active development. Bugs, crashes, graphical issues and gameplay inconsistencies may occur.

### Platform compatibility

| Platform | Testing status |
|---|---|
| Linux | 🟡 Experimental |
| Windows | Launcher startup and compiler setup passed on [Windows Server 2022](https://github.com/LimitlessPotential91/SecretRecomp/actions/runs/52864303522). RVZ import, compilation and Play passed under Wine with a prepared compiler. Windows 10/11 gameplay is [pending public testing](#windows-pre-release-testing). |

### Game mode compatibility

| Game mode | Testing status |
|---|---|
| Story Mode | 🟡 Runs — full playthrough not yet completed |
| Party Mode | Disabled by default. Experimental access only. |

The ability to launch the game or enter a game mode does not guarantee full compatibility or completion. Further testing is required before either platform or game mode can be considered fully supported.

Bug reports and compatibility feedback are welcome through the GitHub Issues section.

## Getting started

**[Download the 0.2.10-alpha launchers](https://github.com/LimitlessPotential91/SecretRecomp/releases/tag/v0.2.10-alpha)** from the pre-release's **Assets** section. You need one launcher. Source packages are for developers and users who want to rebuild the launcher.

**Previously downloaded a build?** We withdrew nine earlier pre-releases and their 17 assets as a precaution on 30 December. See the [licence corrections and matching source information](CORRECTIONS.md). Keep your installed game files, settings and saves when replacing a launcher.

**Already installed?** Open the same launcher and press **Play**. You can play offline. You only need to build again to apply an update or repair the installation.

### 1. Check what you have

Use your own legally obtained **Sonic and the Secret Rings, USA revision 0 (RSRE8P)** where authorised. Keep the original safe. SecretRecomp supplies no game files.

| Your input | What to select | Do you need nodtool? |
|---|---|---|
| Extracted game folder | **Browse folder** → the folder containing `sys`, `files` and `tmd.bin` together | No |
| RVZ file | **ISO / RVZ** → your `.rvz` file | Yes for direct import of the verified RVZ. Other RVZ files need a matching extracted folder. |
| ISO file | **ISO / RVZ** → your `.iso` file, then the matching extracted folder if prompted | No. **An ISO alone cannot install the game.** |

The launcher checks the entire RVZ before opening it with nodtool. Only one verified encoding supports direct import. Different compression settings can change the file even for the same game. SecretRecomp does not decrypt protected discs.

For a paired image, put the extracted folder beside the image with the same base name, or call the folder `game`. The launcher also looks for the required files directly beside the image. If it asks, select the folder yourself. It checks the game files independently. An image header alone cannot verify their origin.

You need an x86-64 PC with AVX2, BMI and FMA, working graphics drivers and internet for initial setup. Allow about **15 GB of free space** beyond your original folder, or **20 GB** beyond an RVZ. Both launchers include Python and the graphical interface.

### 2. Open the launcher

Choose the file below that matches your computer. If you verify downloads, compare its SHA-256 with the matching entry in **SHA256SUMS** on the same release page.

#### Windows 10 or 11 (x64)

1. Save **SecretRecompLauncher.exe** somewhere you can find again.
2. Double-click the file. Windows PowerShell unpacks the launcher automatically.
3. If Microsoft Visual C++ is missing, review the install prompt. Windows may ask for administrator approval. The launcher is unsigned. Verify its origin and respect Windows security warnings.

#### Linux (x86-64, including Bazzite)

1. Save **SecretRecompLauncher.AppImage** somewhere you can find again.
2. Right-click it, open **Properties → Permissions** and allow execution as a program.
3. Double-click the AppImage and choose **Run**.

You need a graphical session with X11 or XWayland. If your file manager has no execution checkbox, open a terminal in the download folder and run `chmod +x SecretRecompLauncher.AppImage`. This version runs without FUSE. It verifies and unpacks about 80 MB in a private temporary directory on each start and removes that directory on normal exit. If your system blocks programs in the temporary directory, open a terminal in the download folder and run `TMPDIR="$HOME" ./SecretRecompLauncher.AppImage`.

### 3. Set up nodtool for direct RVZ import only

**Skip this step** for extracted folders, paired images or an existing installation. If the launcher already shows **Verified 2.0.0-alpha.12**, continue to step 4.

1. Click **Open official release**. It opens the [nodtool v2.0.0-alpha.12 release](https://github.com/encounter/nod/releases/tag/v2.0.0-alpha.12) in your browser. If nothing opens, copy the address shown in the launcher.
2. Under **Assets**, download the file for your system yourself.
   - **Windows** — save **nodtool-windows-x86_64.exe** in a folder of its own, without other DLLs.
   - **Linux** — save **nodtool-linux-x86_64** in **Downloads**. In **Properties → Permissions**, allow execution and keep write access private to you.
3. Return to SecretRecomp. Click **Choose tool** and select the downloaded file. If you used your home folder’s **Downloads** directory, you can also click **Detect again**.
4. Look for **Verified** and the filename. SecretRecomp remembers a manual selection. If you move the file, use **Choose tool** again.

SecretRecomp neither includes nor downloads nodtool. It checks the program’s size and SHA-256 against the official x64 release before running it and checks its reported version. **Detect again** clears your saved selection and searches standard locations. You do not need DolphinTool.

### 4. Build once and play

1. Select your game using **Browse folder** or **ISO / RVZ** as shown in step 1. For a folder, select the parent of `sys` and `files`. Leave unrelated files outside it.
2. Click **Build Game**. Keep the internet connected and review any installation prompts. The launcher checks your files, copies what it needs, prepares missing build tools and downloads verified runtime and translator files. It then compiles and installs the game on your computer. Your game data stays local.
3. Wait for **Build complete**, then click **Play**. Press **Enter** at the title screen. Next time, open the same launcher and press **Play**.

**Optional warm-up** — with the game closed, select **Warm up Vulkan**, wait for it to finish and click **Play**. This prepares built-in shaders and known effects from earlier play. New effects may still cause delays. **Cancel warm-up** keeps the last complete cache. If warm-up fails, you can launch once without shader caching. OpenGL prepares programs during play.

**Updating** — close the game, back up saves and settings, then open the new launcher under the same account. Choose **Rebuild from local files** once to apply changes. This reuses your installed game files. Keep the game folder, saves, settings and caches in place.

<details>
<summary>What gets installed on my computer?</summary>

Windows uses a private MSYS2 compiler installation. The full desktop setup including a missing Microsoft runtime still needs testing. Bazzite and other Fedora Atomic systems use DNF and RPM signature checks to install development files in your account. The host needs RPM extraction tools, system headers, compiler support libraries, graphics and audio runtimes. On writable Fedora, Debian-family or Arch systems, missing packages may require a PolicyKit prompt. Review the requested changes. Distribution repositories need compatible packages, including SDL 3.2 or later. Graphics drivers remain a system requirement.

</details>

### Windows pre-release testing

Windows 10 and 11 gameplay still needs a native desktop test. To help, use your own authorised game data and a separate test account or a backed-up installation.

1. Start the launcher and check that any Microsoft runtime prompt and compiler setup complete normally.
2. Try importing a folder or the supported RVZ. For RVZ, check that your chosen tool is remembered.
3. Build the game, press **Play** and enter a mission. Check your keyboard or controller, graphics, saves and settings.
4. Close and reopen the launcher. Verify **Play** works without rebuilding and your settings and save are intact. Try the optional Vulkan warm-up if supported.
5. Report your Windows version, GPU, input format, what worked and any error using the instructions below. Keep game data private.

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
| Rings and other repeated models | Use shared camera motion to recognise a stationary centre even when the model rotates, the camera pans or a neighbour disappears. Interpolate from that instance's previous transform when the match is unique and within the movement limit. |
| Soul orbs, billboards and blended particles | Match immediate triangles and quads and move corresponding corners in camera space. Quads can advance to another atlas cell of the same layout. Texture frames, colour and opacity stay discrete. |
| Batched weather | Match by batch layout and slot. Reject unusually large jumps when drops wrap around the weather volume. |
| Scenery, models and other connected geometry | Keep pieces that share a camera together when distinct draws agree on the previous view. Track shadow projections per surface. Preserve skinned vertices and connected strips. |
| Homing reticle | Move matching pieces together. A target switch or missing reticle breaks continuity. |
| [Menu selection and positioning](MENUS.md) | Move matching strip corners and fade vertex opacity between adjacent ticks of the same page and aspect. Keep the current text, texture frame and selection. |
| HUD counters, prompts, movies, wipes and full-screen effect passes | Use the current game draw. These include control glyphs and tutorial overlays. |

Missing history, incompatible draws, large jumps and immediate graphics reads can leave an effect at the original rate. Matching is approximate when identical effects cross or a particle slot is reused. Pause, backend changes and leaving the 3D scene discard gameplay history. A page or aspect change breaks menu continuity.

See the [Dinosaur Jungle ring comparison](RENDERING.md#dinosaur-jungle-rings) and the [Sand Oasis and countdown audit](RENDERING.md#sand-oasis) for test conditions and remaining platform checks.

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

On Linux x86-64 use Python 3.12+, Git and SquashFS tools with gzip support. The following creates private candidates in `.local/candidates/`. It leaves existing launcher downloads alone.

```sh
python3 launcher/compliance.py
python3 -m unittest discover -s tests
python3 launcher/fetch.py
python3 launcher/package.py
python3 tests/appimage.py
python3 launcher/package.py --check .local/candidates
```

On a desktop with Tk, run `python3 tests/gui.py` to check the visible launcher controls. The test uses temporary settings and opens no browser. Packaging compiles the Linux bootstrap from checksum-pinned sources. See [runtime rebuild instructions](THIRD_PARTY_NOTICES.md#linux-runtime-and-user-relinking). The [publication gate](LEGAL.md#release-procedure) verifies the committed source, all five files and the [review record](REVIEW.md) before publication.

## Source and licensing

The SecretRecomp integration is GPL-3.0-or-later. See [LICENSE](LICENSE), [third-party terms and source access](THIRD_PARTY_NOTICES.md) and the [dependency inventory](DEPENDENCIES.md). Third-party materials retain their own terms. Keep `build/`, `.local/` and game-derived outputs private. Nothing here limits rights granted under the applicable free software licences.
