# Menu positioning and selection audit

The title owns the 30 Hz animation clock, clip easing, input decisions for original actions and sound timing. The host maps extra actions onto compatible clips. The renderer can supply intermediate views between the resulting poses. At 30 fps the game draws the original poses directly.

## Faults and changes

| Symptom | Cause and correction |
| --- | --- |
| Quit to Desktop snapped in and out | The host swallowed navigation, played a separate sound and moved the arrows to a fixed endpoint. The main menu has four native animation slots. The title hook now selects a same-column transition for either direction and restores the original action before dispatch. The two arrows move together around their animated midpoint through shrink, travel and expansion. The Quit anchor follows the Special Book label and its measured height. |
| A selected label or its fire stayed behind | The injected label bypassed normal ink and glow. Both passes now follow the borrowed clip. Its original label uses the shared page fade. The corresponding emitter group follows the logical row while outgoing fire fades independently. Each emitter has an identity across changes of atlas cell. |
| Pause Options was out of line and changed column depending on direction | Row identity was inferred from changing screen coordinates. The two sheets and the extra label were moved independently. The atlas identifies the action. The normal Status and Quit anchors during opening give the baseline, pitch, label height and horizontal bearing. The same layout supplies pointer bands. Quit keeps its original baseline. |
| Pause descent played the wrong animation and Options lacked the selection pulse | Forcing a comparison with an unchanged action always selected the same direction. The two adjacent moves involving Options now borrow the forward or reverse Status–Quit clip. The spare row uses a resting label. The two label passes and the flame follow the same mapping. Continue and Restart retain their own clips. |
| Input followed an old highlight or lost focus during a stall | A fading label and a wall-clock timeout were used for input. Guest action snapshots now track the actual destination separately from the displayed clip. A visible page retains focus through a long present. Hidden pause labels behind Status no longer extend focus or share the parent history. |
| Faster presentation left menus at the original cadence | Recording, GPU sample allocation and display sampling required gameplay. Injected labels drained the recorder. Both backends now record eligible menu draws, including the host additions. The Options book replacement and PC list highlight have explicit identities. The highlight is separate from the text surface. The scrolling lists share geometry with pointer input. Debug explanatory text starts below Return. |
| One arrow or part of a label could miss intermediate samples | Different draws could land in the same history bucket. Independent probing in each frame keeps unrelated strips separate even if submission order changes. Repeated identical regions are ambiguous and stay at the current pose. |
| Special Book remained at 30 Hz | The chapter view was missing from menu replay. Repeated artwork and submission of the raised tab last made draw order unstable. The renderer now identifies a tab by its fixed column and tracks the repeated glow passes separately. The game retains control of tab and tile selection. |

## Adventure Status overlay

The world map, mission list and **Are You Ready?** share the same overlay. The title checks Wii Plus to open it. Tab previously sent Minus and the shortcut artwork reused the Enter symbol for Start. The input path now uses the Status binding in the existing settings slot while the shared shortcut is visible. A tap and a held input resolve to the same action. During gameplay a shared Pause and Status assignment only sends Pause.

| Device | Default | Prompt |
| --- | --- | --- |
| Keyboard | Tab | Tab arrow with a stop bar |
| Xbox | Menu / Start | Three bars |
| PlayStation | Options | OPT |
| Nintendo Switch | + | Plus sign |

The common texture cache key includes the shortcut code, device family, Accept and Back. The binding list and the prompt use the same family names. Compact labels fit three characters. Unusual localized key names can be abbreviated or lack a printable mark. Existing profiles with Status set to Back retain that mapping and still accept Start. An explicit unbound assignment disables the shortcut on that device. Fixed navigation, Accept and Back remain available when a binding conflicts.

The title saves the parent page and unhides the Status root in state 32. It waits for the opening clip in 33, accepts dismissal in 34 and waits for the closing clip in 35. The original return branch restored the parent while the separately submitted root remained visible. The text and dimmer had faded, but 15 parchment strips still arrived at full opacity before interpolation. The integration hook now calls the title's hide operation on that same root after the exit clip completes. It preserves the guest CPU context and restores the saved parent through the original branch. This stops subsequent Status draws at their source without clearing unrelated draws or changing the animation clock.

On Linux, the captured end of the first exit was tick 948 after dismissal at tick 944. The second ended at 1108 after dismissal at 1104. No Status strips remained on return. The map and mission list also cleared. A very early Back during the entrance can be ignored by the title. Once open, both Back and the Status shortcut dismissed the panel. Repeated exit, level entry, Pause and Continue worked with Linux Vulkan and with the Windows executable under Wine. The OpenGL keyboard route switched between Tab and PlayStation Options, and a separate run switched between J and L1. SDL identified the simulated devices as Xbox One, PS5 and Switch Pro. Physical controllers and native Windows remain unverified.

## Extending a menu

Use the list geometry in `src/menu.h` for PC rows. A new row in a PC list uses the existing selector and scrolling rules automatically. For a new native page, register its visible selection through `pc_native` and keep the screen identity stable while the highlight moves. A logical entry outside the title's animation table needs an explicit mapping between its action and a valid pair of clip slots. Never index a title table with the extra action. The atlas regions, texture identities and emitter counts describe this game's supported artwork.

Submit injected strips through `pc_sink()`. Unique orthographic strips match on material, UV region, blend state, matrix and projection. Use `pc_menu_piece` for a stable logical part whose artwork changes. The previous pose must belong to the same page and aspect. New, missing, repeated, transformed or unregistered artwork can stay at the original rate. The current texture and actual input state are authoritative. No extrapolation or extra input ticks are involved.

## Verification

Run `python3 -m unittest discover -s tests` for builder and integration-hook coverage. Compile `tests/motion.c` with `src/motion.c` using the project's SDL and runtime headers. It checks the two transition maps, hit bands, cadence, ambiguous draws, hash collisions in reversed order, alpha, texture changes and page/aspect cuts. With a user-supplied Linux build, `python3 tests/menus.py` checks native cursor cues on both Quit edges, Party gating, Options, PC and Debug navigation, settings and temporary save isolation. Use disposable profiles for interactive checks.

The standalone prompt test covers device changes, custom bindings, conflicts and atlas marks. The Linux runtime test needs a populated first Adventure slot. It copies the saves, compares the centre of the Ready panel before and after two dismissals and checks the level-entry cue.

```sh
cc -Isrc -I.local/sdk/usr/include -I.local/work/recomp/runtime -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections tests/prompts.c src/pc.c src/prompts.c -L.local/sdk/usr/lib64 -lSDL3 -lm -o .local/checkprompts
.local/checkprompts
python3 tests/status.py
```

### Runtime checks

These were scripted runs with private copies of the game profile. Linux used Vulkan with a software driver or Radeon hardware and OpenGL under Xvfb. Keyboard events used X11 input and controller events used SDL virtual gamepads. The Windows executable was built with MSYS2 Clang and run through Wine on Linux. Screen captures, sound caller logs and selected vertex traces were inspected. A successful build alone does not establish animation quality.

| Surface | Observed coverage |
| --- | --- |
| Main | Adventure, disabled and enabled Party, Special Book, Options and Quit to Desktop. Both directions, vertical wrap from each column, rapid reversals and cancelling the Quit prompt. Rapid routes produced the same 31 native movement cues on Linux OpenGL 30, Vulkan Unlimited and Wine Vulkan 60. |
| Pause | Continue, Restart, Status, Options and Quit. Both directions, original end stops, PC Settings from above and below, Status → Mission → Custom and back, Continue and Restart. Checked all six equipped action details on the test profile, including wrap. |
| Options | All five rows. Cycled six Text, two Voice and three Sound choices. Checked the six-slot delete carousel and both Yes and No, then cancelled. |
| PC and Debug | Both Linux input routes visited 16 settings rows, 27 keyboard/mouse and 27 controller rows, seven Debug rows, scrolling, wrapping, Back and the Party warning. Checked session-only gating and selected setting changes. |
| Adventure | Six file slots, eight world moves, mission scrolling, four skill rings, Equip and Custom, skill list navigation and all three exit confirmation choices. Both Linux routes selected Cancel to discard changes. |
| Special Book | All 15 chapter tabs and all 15 cells in the last chapter on Linux keyboard and virtual pad and under Wine with the virtual pad. Locked tiles stayed locked. On Linux the virtual pad also opened the unlocked History entry in chapter 1 and returned to its tile. |
| Party | Disabled entry, warning cancel and acceptance, player count on both Linux inputs and character selection with the virtual controller. Experimental multiplayer remains unsupported. |

### Measurements and limits

- At 4:3 the five pause label centres in the 640 × 480 reference view were 331, 355, 379, 403 and 427. The selected Options centre stayed at X 195 regardless of approach. It previously shifted by one unit. The flame and both passes followed the native selection.
- At 120 fps the Linux main-menu trace matched both pairs of arrow draws and both passes of four Quit strips in 1,084 samples. Across 9,720 intermediate draws the maximum deviation from linear sampling of the recorded endpoints was 0.0075 in rounded trace units. This checks geometry and opacity between game ticks. The title supplies the nonlinear poses at the endpoints.
- At 120 fps the PC highlight moved from Y 96 to 121 through 102.25, 108.5 and 114.75. Special Book went from zero to 90 intermediate views per second during steady 30 Hz updates. An outgoing chapter tab moved from Y 67 to 82 through 70.75, 74.5 and 78.25 while the incoming tab moved in reverse.
- Both 4:3 and 16:9 and all four limiter settings were exercised across the runs. The Unlimited test used offscreen presentation. The measurements do not establish physical monitor pacing. Some early runs ended with SIGTERM or a disconnected X server. The relevant routes were repeated, including the failed Status round trip.
- Native Windows, Windows display drivers and DPI, physical controllers, every locale, all reward and progression states, every mission and skill, multiplayer and minigames were not verified. These checks sampled menu routes across platforms and settings. They do not cover the full product of screens, inputs, frame caps and aspects. In particular, verify actual display pacing and controller behaviour on a native Windows installation. Recheck the hidden pause sheet by navigating Status → Mission → Custom → Mission → Status, backing out and resuming with Continue.
- Some pages and artwork have no reliable identity. They retain the authored cadence. A future native addition needs its own action and page registration where applicable. The renderer cannot infer the intended action of an arbitrary extra entry.

### Changed files

| File | Responsibility |
| --- | --- |
| `integrate.py` | Install and refresh title hooks for transition lookup, action restoration and Status dismissal. |
| `src/menu.h` | Logical transitions and shared row and pointer geometry. |
| `src/pc.c`, `src/pc.h` | Action requests, current focus, navigation, page registration and pointer input. |
| `src/prompts.c` | Device-aware Status glyphs, compact labels and texture cache identity. |
| `src/book.c` | Status prompt visibility, atlas identification, measured positioning, label passes, emitters, arrows, PC surface layers and page boundaries. |
| `src/motion.c`, `src/motion.h`, `src/gpu.c` | Record, match, interpolate and present menu strips. |
| `tests/prompts.c`, `tests/status.py` | Status input resolution, rendered marks, repeated dismissal, restored panel and level entry. |
| `tests/test_builder.py`, `tests/motion.c`, `tests/menus.py` | Hook migration and repeatability, geometry, frame sampling and runtime input regressions. |
| `README.md`, `MENUS.md`, `PROGRESS.md` | User guidance, findings, test coverage and checkpoint history. |

Rebuild the host and local title library together. The checks used private installations and copied saves. No game assets, translated game sources or profile files belong in this change. The existing packaged launchers and public version are unchanged.
