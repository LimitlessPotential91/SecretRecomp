# Secret Recomp

An experimental native Windows and Linux port for **Sonic and the Secret Rings, USA, revision 0**. The builder accepts a local Wii **RVZ or ISO** with disc ID `RSRE8P`. The game and generated game code are excluded from the source package.

## Play the existing Linux build

Run `./build/SecretRings`. Keep `title.so` and the `game` directory beside it. The first launch creates save data and shader caches there. Press **Enter** at the title screen.

Choose **Options → PC Settings** below Voice Settings. During a mission, select **Options** between Status and Quit on the pause screen. **F1** also opens the PC page from Options or pause. Back or Save and Return writes `build/PCSettings.ini`. Older numeric and named profiles migrate on launch. Quit to Desktop is below Special Book and asks for a second selection.

Menu navigation stays independent of gameplay bindings. Use the arrows, Enter and Escape, or the D-pad or left stick with A and B (Cross and Circle on PlayStation). Move the mouse over a row and left-click to select. Use the mouse wheel to scroll PC settings. The mouse steers the original cursor through recognized menu layouts. Some secondary screens only accept clicks on the current selection.

## Build on your own computer

Use a 64-bit PC with AVX2, BMI and FMA, Python 3.10+ with Tk, Git and at least 9 GB of free space. First build needs network access to get the pinned recompiler and a checksum-verified disc extractor. No disc data is uploaded. Source paths may contain spaces. The output directory must be writable and the game must be closed during rebuilding.

### Linux

Install Clang, Ninja, GLFW, SDL 3.2 or newer, SDL3_ttf for serif menu text, Vulkan headers and loader, shaderc, OpenGL headers, BlueZ and ALSA development files. For Fedora with a writable system installation, the packages are available with

```sh
sudo dnf install python3-tkinter git clang ninja-build glfw-devel SDL3-devel SDL3_ttf liberation-serif-fonts vulkan-headers vulkan-loader-devel libshaderc-devel libglvnd-devel bluez-libs-devel alsa-lib-devel
./Builder.sh
```

On this Bazzite workspace the builder already finds the local SDK in `.local/sdk/usr`. No system packages were changed. On another immutable system, use a development container with the packages above. The host must have compatible shared libraries and graphics drivers to run the result.

### Windows 10 or 11 x64

Install Git, Python for Windows with Tk and [MSYS2](https://www.msys2.org/). In an MSYS2 shell install the CLANG64 toolchain and libraries.

```sh
pacman -S --needed mingw-w64-clang-x86_64-{clang,llvm,lld,ninja,glfw,sdl3,sdl3-ttf,vulkan-headers,vulkan-loader,shaderc}
```

Use `C:\msys64` or set `MSYS2_ROOT` to the MSYS2 installation folder. Open **Builder.bat** from Windows with native Python on PATH. The builder targets `build\SecretRings.exe` with `title.dll` and its required CLANG64 libraries. Windows execution is unverified.

### Builder

Select the image and choose **Build native game**, then **Play**. The first translation and compilation can take several minutes. A large translation unit can take longer than the rest. Details are in `.local/build.log`.

Command-line equivalents on Linux follow. Windows uses `python` in place of `python3`.

```sh
python3 builder.py "/path/to/game.rvz"
python3 builder.py "/path/to/game.iso"
python3 builder.py --rebuild
```

The last command reuses extracted data. The builder pins [Wii Recomp](https://github.com/Zontex/wii-recomp/tree/b4ffa87a4efb188340b9a4d87008ef670b576adc) and uses its [nodtool](https://github.com/encounter/nod) extraction helper. It checks the main program hash before applying the Options hook. The generated low-level C is under `.local/work/recomp/build/generated/`. It is a static translation, with original variable names and types generally unavailable. Clang compiles the game to the native title library. The executable supplies graphics, input, audio, storage and other Wii services. The runtime can interpret code missed by static translation.

## Controls

| Action | Keyboard or mouse | Controller |
|---|---|---|
| Steer | A / D | Left stick horizontal, inverted by default |
| Jump or quick landing | Space | South face button |
| Dash or homing attack | E | Right trigger |
| Brake | Left Shift | East face button |
| Walk backwards | Q | Left trigger |
| Speed Break / Time Break | Up / Down | D-pad up / down |
| Pause / Status | Enter / Tab | Start / Back |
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
- Choose Windowed, Fullscreen or Borderless. Video Resolution sets the internal target up to 2880 × 2160 before aspect correction. The window fits the available desktop. The UI adapts to aspect changes by adjusting the projection of 2D elements.
- Render Scale offers Native, Quality, Balanced, Performance and Ultra Performance. The reduced-resolution presets disable separate AA and scale the result to the output using the presentation sampler. AMD FSR 3 is unimplemented.
- At Native scale choose Off, FXAA or TAA. 4× SSAA is available through 960p. 4× MSAA requires OpenGL and hardware support.
- VSync is between Render Scale and Frame Rate Limiter. It starts off and can be changed while playing. When enabled, the display refresh rate can limit presentation even if the limiter is set to Unlimited.
- Frame Rate Limiter supports 30, 60, 120 and Unlimited. Gameplay still advances at 30 Hz. At 60 and 120 the renderer draws one or three intermediate 3D views per game tick. It uses matching mesh transforms and character vertices, with the original HUD and textures. Unlimited can present as often as the system allows, with up to 120 distinct views per second.
- Scene cuts, newly visible objects, some effects and menu animations can move at the original rate. If a scene needs an immediate graphics read, the game can skip interpolation for that frame. Extra views increase GPU work and memory use. Use the 30 fps option for the lowest cost. Only TAA mixes colour from another frame.
- **FPS Overlay** shows display and game rates, process CPU and RAM, and device GPU usage where available. GPU usage displays N/A if the driver exposes no supported counter.
- **Debug Menu → Performance Logging** writes CSV files in `~/.config/SecretRecomp` (on Windows, under the user profile if HOME is unset). Each file contains per-frame timing, draw and transfer counts, shader activity, scene estimates, recent file and sound requests, input events and resource usage. On Vulkan, `gx_submits` counts game graphics batches per game tick and `queue_wait_ms` measures their combined time waiting to use the queue. The wait overlaps other timing columns. Switch logging off before collecting the file.
- **Debug Menu → Crash and Hang Logging** creates a separate `diagnostic-*.log` in the same folder. It records runtime messages, reported faults and frame counts. An independent thread records the display and graphics stages when a frame counter stays unchanged for one second. It flags a possible hang at five seconds and records recovery. Long loads can trigger this warning. If the entire process stops, the last written entry may be the only clue. Turn this on before reproducing the issue and share the newest log after checking it for private paths. It works independently of Performance Logging and does not change saving.
- See [PROGRESS.md](PROGRESS.md) for results and limitations. `python3 -m unittest discover -s tests` checks the builder without game data. After building on Linux, `python3 tests/smoke.py`, `python3 tests/menus.py` and `python3 tests/diagnostics.py` use temporary saves. `python3 tests/benchmark.py --resolution 2160p --aa TAA --fps 60` measures offscreen Vulkan and excludes the desktop blit. Add `--vsync --duration 120` for a prolonged blocking presentation test. The benchmark checks the entire log for a stall, including menus.

To reproduce the heavy drawing load at the opening of Levitated Ruin, run `python3 tests/benchmark.py --levitated-ruin --resolution 1440p --fps 60 --vsync`. This Linux test needs a populated first Adventure slot in `build/saves`. It copies the saves, enables mission selection in the temporary profile and verifies that dense frames usually use a single Vulkan submission. With VSync enabled, the offscreen display simulates a blocking 60 Hz refresh. The report includes the number of game updates taking at least 49 ms on frames with 6,000 or more draws. The test also checks for intermediate frames at higher limits and verifies they are disabled at 30 fps. For a 120 fps run, use `--fps 120` and omit `--vsync`. The test covers the opening of the mission only.

After building, run the synthetic geometry regression on Linux with SDL3 headers and a C compiler. This test uses synthetic triangles and checks a character joint, a moving surface, static HUD geometry, a camera cut and the frame limiter.

```sh
cc -I.local/sdk/usr/include -I.local/work/recomp/runtime -Isrc tests/motion.c src/motion.c -lm -o .local/check-motion
.local/check-motion
```

## Testing missions and abilities

Open **PC Settings → Debug Menu**. All three overrides start off. All Missions Unlocked opens the world and mission lists without assigning medals and skips new mission notices. All Skills Unlocked makes skills available in Skill Ring customization, activates the soul gauge, Speed Break and Time Break, and skips skill acquisition notices. Breaks still consume souls. Other skill costs and equipment restrictions still apply. Sonic Level Override supports Off and levels 1 through 99. Hold Left or Right to scroll. Left from Off selects 99. The game's level progression adjusts skill points and other level rewards.

**Enabling any progression override makes the rest of that session temporary.** The game copies your title data into a private test folder and discards the copy on normal exit. Turn off all three overrides, save PC Settings and relaunch to resume saving normal progress. Both logging options can be used together during normal progression.

## Source and licensing

The integration is GPL-3.0-or-later. See [LICENSE](LICENSE) and [upstream credits](https://github.com/Zontex/wii-recomp/blob/b4ffa87a4efb188340b9a4d87008ef670b576adc/CREDITS.md). No rights to the original game are provided. Keep the disc, `build/` and `.local/` private. The latter two contain extracted data, native game code, generated sources, local tools and saves. Share only the source archive.
