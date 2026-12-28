# Secret Recomp progress

## Current build

The Linux executable is `build/SecretRings`. Rebuild the executable and title library together with `./Builder.sh --rebuild`. The source-only package is `SecretRecomp-source.zip`.

### December 28 • Scenery and enemy interpolation

- Reproduced the failure with synthetic geometry in `tests/motion.c`. During a turn, normalising matrix rows after interpolating translation separated vertices from their intended positions. A small error was magnified when geometry was far from its local origin. The shared renderer now interpolates all 12 transform components together, keeping each transformed vertex on the line between its camera-space endpoints.
- Match each transform using points that belong to it. Compare motion at the visible mesh and assign a previous instance to at most one current instance. Reconsider nearby pairs when exchanging them reduces total displacement. This covers repeated scenery and enemies that share the same mesh.
- Track animated vertices already in camera space for other actors as well as Sonic. Check the display list, topology, texture coordinates and motion before using a previous strip. Preserve the current positions on a discontinuity. The 30 Hz simulation, original frames, HUD, textures and shading are unchanged. The shared code applies to OpenGL and Vulkan.
- The old renderer failed the new joint-position regression. The patched code passed at 60 and 120 fps, including a pivot 12,000 units away, two similar actors, a changing texture layout, cuts and menu changes. Rebuilt the Linux game and ran the unit, undefined behaviour, strict compiler, startup, menus, input, save and diagnostics checks. The release executable, title library, configuration and saves matched their checksums from the start of the resumed verification.

#### Visual checks in Levitated Ruin

- Completed Find Sinbad through the final tower with the patched renderer at 30 and 60 fps and with the previous renderer at 60 fps. Used controller inputs, separate copies of a level 46 test profile, the original stage data and private executables instrumented for frame capture and position logging. Ran offscreen Linux Vulkan at 640 × 480, native scale, 16:9, AA off and simulated blocking VSync on a Radeon RX 7900 XTX.
- Inspected matched views of the gargoyles, the tower corners and the platforms. In 512 moving intermediate frames from the gargoyle room and 1,134 from the tower, none duplicated either neighbour. Median edge contrast relative to the average of the adjacent game frames was 100.01% and 99.99% respectively. Matched camera views from the separate 30 fps run retained comparable surface detail. The encounters and ring counts varied between runs.
- Tracked high-contrast 9 × 9 pixel patches forward and backward between game frames, then located them independently in the intermediate frame. On the tower, the median distance from the projected halfway point fell from 2.08 to 0.21 pixels over about 45,000 usable tracks per run. The 95th percentile fell from 8.23 to 2.59 pixels. Restricting the comparison to 18,773 tracks with matching grid positions, endpoint motion and endpoint matching cost across 385 pairs of frames gave medians of 2.33 and 0.21 pixels. In the gargoyle room the 95th percentile fell from 3.52 to 0.97 pixels across the separate runs.
- These measurements cover trackable areas. Occlusion, changing effects, repeated textures and newly visible geometry can still produce outliers. Of 832 tower frames with at least 16 tracks, eight had a median displacement outside the middle half of the move, down from 279 of 826. No claim of pixel identity across playthroughs.
- The patched runs averaged 30.00 game fps and 30.00 or 60.00 display fps after startup. None of the 22,653 and 16,708 logged gameplay intervals respectively reached 49 ms. A separate 1440p test of the release executable at the start of the mission averaged 119.97 display fps and 29.98 game fps over 482 warmed-up 3D frames. The 120 fps test covered the opening only. Windows, OpenGL and physical display pacing were not visually verified here.
- Private comparison images are in `.local/visual-check/levitated-ruin.png` and `.local/visual-check/tower-before-after.png`. Only code, tests, documentation, licence and builder files go into the source archive.

### December 28 • Levitated Ruin completed

- Completed the first Levitated Ruin mission, Find Sinbad, using normal controller inputs through the test interface. The results screen showed Mission Complete and a clear time of 11:11.50. The longer wall time included retries. A temporary Linux user service kept this run independent of the earlier command sessions and exited successfully after the results screen.
- Used the rebuilt Linux executable and a private title library with read-only player position and ring timing logs. The copied level 46 profile had mission and skill unlocks enabled. The stage data was unchanged. Verified all four launch ring events, including the ring after the ivy swings. The source archive excludes the instrumented module, game files, profiles, captures and private test scripts.
- Ran Vulkan at 1440p, native scale, AA off, 60 fps with simulated blocking VSync on the Radeon RX 7900 XTX. From 36 seconds after startup through the results screen, 32,166 consecutive gameplay frames averaged 30.00 game fps, 60.00 display fps and 29.68 intermediate fps. The 99th percentile game interval was 34.59 ms and the maximum was 43.71 ms. Nine intervals reached 49 ms before gameplay during startup, menus or movies. None reached 49 ms during gameplay.
- All 32,166 frames used one Vulkan submission. Of those, 18,488 had at least 6,000 draws. The 4,650 frames with at least 9,000 draws averaged 33.33 ms, with a maximum of 36.17 ms. Peak draw count was 12,597. This run covers the offscreen Linux path. Windows, the desktop compositor and Steam Deck hardware remain unverified.
- Local evidence is in `.local/levtrek/`. The finish and results captures are `q1145.jpg` and `q1151.jpg`. The full log is `.config/SecretRecomp/performance-20261228-002049-129771356.csv` under that directory. The current build, settings and saves matched the pre-test checksums.

### December 28 • Recovery checks

- Rebuilt on Linux. The executable and title library matched the saved checksums. Verified the current settings and saves separately from the older playtest copies. The four builder tests, strict Clang checks, motion test with undefined-behaviour traps, native smoke, controls, menu, diagnostics and save checks passed, including the new log column checks.
- Extended the Levitated Ruin benchmark to check for missing submissions, check intermediate rendering against the frame limit and report dense frame intervals of at least 49 ms, the 99th percentile and the worst interval.
- A further 14,378 gameplay frames at 60 fps included the first three launch rings, the temple and the flight past the wind barrier. One submission per frame, no intervals at or above 49 ms, maximum 43.60 ms. The process and controller script both received SIGTERM during a checkpoint retry. The game shut down normally.
- The newer save opened the world menu two positions further along. The old fixed sequence entered a different stage and the stage check rejected the sample. The benchmark now reads the last world preview from its private log before navigating. Added two unit tests, covering four starting positions and a missing preview.

The Linux release binaries ran the opening of Levitated Ruin at native render scale, 1440p, AA off on the RX 7900 XTX. The offscreen test excludes the desktop blit. VSync was simulated at 60 Hz for the 30 and 60 limits and disabled for 120. Dense frames have at least 6,000 draws. All 1,157 dense frames had one submission and none reached 49 ms.

| Limit | Display fps | Game fps | Intermediate fps | Dense frames | Dense p99 | Dense maximum |
| --- | --- | --- | --- | --- | --- | --- |
| 30 | 30.00 | 30.00 | 0.00 | 385 | 35.10 ms | 41.57 ms |
| 60 | 60.00 | 30.00 | 29.81 | 386 | 34.66 ms | 36.24 ms |
| 120 | 119.98 | 30.03 | 89.32 | 386 | 34.65 ms | 37.11 ms |

### December 27 • Levitated Ruin playthrough and regression checks

- Rebuilt the December 23 changes and matched the Linux executable and title library byte for byte. Updated the builder fixture for the expanding ring's extra input check. Two consecutive integrations now verify one copy of that check alongside the two earlier Dash hooks. Extended the smoke test to cover the Vulkan submission and queue timing columns.
- The original test of player state 40 did not cover the expanding red rings. In the actual first mission these put the player in state 28 and test the shake flag. A new local-player check accepts one Dash press after the ring is ready. The title still determines the launch speed, direction, cooldown and damage. The native shake input is preserved.
- Resumed the first mission with a temporary copy of the original test profile, its level 46 and unlock settings, and normal controller inputs. The private test module logged player position and ring timing. The stage files were unchanged. The first three rings responded to three separate trigger presses. After a missed landing the next attempts crossed the gap. The run passed the first statue and the aerial chase before the interruption.
- At 1440p Vulkan with simulated blocking 60 Hz VSync, all 26,176 gameplay frames after startup used one submission. The average was 30.00 game fps, 60.00 display fps and 29.90 intermediate fps. The longest interval was 43.26 ms. All 4,119 frames with at least 9,000 draws were under 36 ms.

### December 23 • Levitated Ruin and Vulkan frame pacing

- Inspected `performance-20261223-040818-231888800694.csv`. The display stayed near 60 Hz while gameplay slowed to 20 or 15 Hz. All 3,088 gameplay intervals of 49 ms or longer occurred at 6,000 or more draws. The report recorded no shader or pipeline compilation and no waited texture reads.
- Reproduced both rates with blocking VSync on the RX 7900 XTX under Linux at 1440p, 60 fps, native scale, AA off. The old default split the Vulkan work every 6,000 draws, counting both the interpolated and original passes. Every submission could wait behind a different SDL present. All 52 baseline frames at 9,000 or more draws used four submissions and averaged 66.65 ms between game updates, including 59.66 ms of queue waits.
- Disabled that optional split on the shared Vulkan queue. Explicit `WII_RECOMP_KICK_DRAWS` overrides, required readbacks, buffer limits, queue synchronization and the independent renderer paths remain in place. Performance logs now include `gx_submits` and `queue_wait_ms`.
- Rebuilt after the interruption. The executable and title matched the previous patched build byte for byte. The retained long test had 38,756 gameplay frames after startup, each with one submission. Five intervals reached 49 ms or longer. All 1,948 frames with 9,000 or more draws were within 36 ms. This run included retries and stopped before the finish.
- The new automated opening test reached 367 busy frames with no splits. The 460 frames after warmup averaged 30.00 game fps, 60.00 display fps and 29.80 intermediate fps. Passed the four builder tests, strict Clang syntax checks, geometry regression, smoke, menus, controller and diagnostic tests.

### December 23 • High refresh rates and frame accuracy

- Reviewed the December 22 diagnostic. Between 85 and 90 seconds the display advanced 301 frames and the game advanced 63. The log ended before the five-second warning. It established the timing of the stall but did not contain a stack trace.
- Reproduced the same symptom in the original Linux build at 1440p, 60 fps, VSync on. The display continued while the game stalled for 58 seconds. GDB caught GX waiting in pc_copy_gpu and SDL sleeping in RenderPresent. A waiting submit now gets a turn before the display can take the shared Vulkan queue again. Frame copies and publication use a separate lock. A 215-second repeat completed 6,463 game frames without a stall. Crash and Hang Logging now records both stages after one unchanged second and a warning at five seconds.
- Replaced the optical-flow deformation on both backends with replay of decoded 3D draws. Each 30 Hz tick renders up to three extra views followed by the exact game view. Only rendering is repeated. Matched scene meshes use their transforms, and the player uses corresponding vertices in camera space. This keeps CPU-skinned and rigid pieces together during turns. HUD geometry and texture content are untouched. Vulkan captures all views in one batch. A small timing adjustment keeps the software limiter away from the instant a new game image arrives.
- Found and corrected detached character parts in early intermediate frames. Also corrected repeated frames during tutorial texture loads. A read requested beside an existing copy can wait until the native pass. Direct CPU reads and eviction of a texture still in use drain the original draws immediately. Other safety fallbacks include missing history, unmatched objects, large jumps and camera cuts.
- Ran the same Lost Prologue route with separate saves on Linux using the Radeon RX 7900 XTX at 640 × 480, AA off. A private capture build copied the selected Vulkan images before desktop scaling. Captured 180 frames per rate. At 60 fps all 90 original images matched the aligned 30 fps run pixel for pixel. At 120 fps all 45 did too. Neither higher-rate sample contained consecutive identical images. Inspected the moving platform, floating pages, HUD and the character through the turn. Across 20 measurements on the moving platform, the 60 fps midpoint edge differed from the average of its neighbours by a median 0.5 pixel and a maximum 3.75 pixels. Perspective and thresholding affect this check. Intermediate frames have no original Wii reference.
- Private comparison and frame index tables are in `.local/visual-check/`. Removed temporary raw frame dumps and capture instrumentation. Verified the restored executable against the pre-capture build. The archive contains source and tests only.
- Extended the benchmark with a blocking VSync mode, configurable run time and a check for long game-frame gaps. Linux offscreen 1440p test at 120 fps recorded 3,810 game frames with a 97 ms maximum gap, 120.00 display fps, 30.00 game fps and 89.69 intermediate fps after warmup. A 1440p VSync run recorded 5,310 game frames with a 99 ms maximum gap, 60.00 display fps, 30.00 game fps and 29.85 intermediate fps. The final 1440p VSync test ran through another 4,406 frames with a 165 ms maximum gap, 59.91 display fps, 29.97 game fps and 29.92 intermediate fps. The final 2880 × 2160 TAA test averaged 59.99 display fps and 29.97 game fps. The OpenGL virtual-display route closed normally and averaged 60.00 display fps and 29.97 game fps over 352 3D frames after warmup.
- Passed four builder tests, native smoke, menu, diagnostic stall and recovery, strict Clang checks and the synthetic geometry test with undefined-behaviour traps. The synthetic test covers joined rigid and skinned vertices, HUD, cuts, 30/60/120 and Unlimited cadence. See README for commands.
- Limits include unverified physical display timing, Windows and Steam Deck performance. Measurements used temporary profiles. Vulkan benchmarks exclude the desktop blit. The extra views cost rendering time and memory. Unlimited presents at most 120 distinct geometry views per second. Newly appearing details, some effects and scenes requiring immediate reads can still update at 30 Hz. Long sessions and other stages still need coverage.

### December 22 follow-up

- The Options book now uses the current GX cursor and caption on the first visible frame. Checked the fade, navigation from Voice Settings and the first highlighted frames in a virtual Switch controller run. The Display Settings label and its old help text were visible in the earlier captures and absent from the new captures.
- Main menu and PC Settings request the title's native sound cues. Pause Options reuses the game's pause transition, sound and fireball animation in both directions. Confirmed the native sound caller on the six pause movements and the PC move, accept and back sound IDs in the logs. Listening on physical speakers remains unverified.
- Corrected reverse steering. In Lost Prologue a virtual pad moved right and left while backing up. The soul gauge appeared on an early profile with All Skills. With a full gauge supplied only by a private test harness, both native Break checks succeeded. Normal gameplay still has the original resource costs.
- Each unlock toggle independently skips the corresponding results notification. A Sand Oasis test with an earlier goal in a private stage copy reached both original reward checks. Both returned end-of-list with both overrides active. Other reward handlers are unchanged.
- In Night Palace, Hands Off, the carpet height offset stayed at zero for 148 neutral updates, reached the native upper bound of 15 with Lean Forward, held there after release and reached -15 with Lean Back. The controller axis is applied only to the local carpet pitch sample. Catapult testing used a private stage copy with a catapult near the start. One press of the right trigger after automatic pullback launched Sonic.
- The Levitated Ruin launch-ring check now consumes the same buffered Dash press as an airborne dash. A disposable instrumented title placed the player into the ring-ready state in that level. One right-trigger press caused exactly one transition from ready to launch and Sonic left the held position. The unmodified approach to an actual ring still needs a playthrough. No state or coordinate overrides were included in the production module.
- Added Crash and Hang Logging independently of the progression flags. The Linux diagnostics test delays a frame dump using a named pipe and verifies the stall, recovery, runtime output and normal save location. The menu test toggles logging live before trying the three overrides. It captured live runtime messages, frame counts and the delay warning. The runtime already reports fatal memory faults to the same output. A real crash was not reproduced. Hard termination can prevent a final error message.
- In a Lost Prologue run, 49 of 98 consecutive image comparisons at 60 Hz were nearly unchanged before the motion changes. None met the same threshold afterwards in the sampled Vulkan 60/120 and OpenGL 60 captures. The comparison used mean absolute red-channel change below 0.5 on the middle 60 percent of the frame. This checks image changes only. The intermediate images are estimates and may still warp or stutter.
- Offscreen Radeon RX 7900 XTX, Vulkan, 2880 × 2160 with TAA at a 60 fps limit, 432 sampled 3D frames after warmup. Mean display 60.00 fps, game 30.00 fps, generated 30.00 fps and 95th percentile host frame 16.72 ms. Test excluded the desktop blit. Windows, Steam Deck and physical controllers remain untested.

- Final Linux checks passed with the production executable and title library. Ran the four builder tests, Clang syntax checks with warnings as errors, native smoke, diagnostics and menu integration tests. Verified the source archive against its file allowlist. The user's settings and saves were left in place. The new logging key is added on the next launch.

### Menu, testing and motion changes

- Quit to Desktop now uses the native lettering and highlight passes. Its visibility follows the menu ink instead of the fading help panel. Checked 70 captures across five selection states. Both animation sheets now follow the PC Settings cursor and the text is aligned further right.
- Pause now lists Continue, Restart, Status, Options and Quit. Both flame sheets follow the same visual row. Verified entry into Options from both directions in Lost Prologue and checked the native glow, opening the PC page and backing out.
- Tested VSync toggles between Render Scale and Frame Rate Limiter on the 854 × 480 Xvfb desktop. Switched to OpenGL and back to Vulkan with the game running. This verifies the control and presentation path. Physical display timing remains unmeasured.
- Added isolated session copies for the three progression controls. Verified Dinosaur Jungle mission selection from an early save, skill customization and equipping All-Rounder. The first level test exposed unchanged skill points. The updated code invokes the title's level steps. Observed level 88 with 494 SP and level 99 with 578 SP in separate test runs. Checked held D-pad repeat and normal exit cleanup.
- Held Shake now supplies alternating acceleration on the guest controller clock. The Lost Prologue input trace recorded 52 gesture edges over 2.4 seconds and none in 68 subsequent samples after release. The flying jar uses a second, separate lift check in the original game.
- Sand Oasis uses the flying jar's thrust check for lift and a separate Jump check for dismounting. The binding now feeds repeated strokes into that lift check. The game still handles velocity, the height limit and descent. An instrumented run in a private copy of Sand Oasis moved the jar to the starting hall for repeatable entry. Height went from about 750 to 810, then fell after release. Jump dismounted Sonic. Repeated with the production binary and counted 25 Jar lift events in the performance log. The final route to the higher path at the original location remains unverified. No test coordinates or trace prints are in the build.
- A separate postgame check was hiding skills 001 through 008. Verified those entries in the level 1 test, compared the normal title files byte for byte and confirmed the temporary session folder was removed. The level selector wraps from Off to 99 with Left and supports holding directions on a keyboard or gamepad.
- Ran the Linux rebuild, warning checks, four unit tests, native smoke test and menu integration test. The installed settings file will gain the four new named options on its next launch. Normal saves and current bindings were left intact. Windows and physical controller tests are still outstanding.

### Earlier verification

- Verified the asset-free builder tests, Clang syntax and warning checks, `tests/smoke.py` and `tests/menus.py`. The menu test intentionally moves Jump and Brake away from the selection buttons.
- Migrated the local PCSettings.ini through a private copy of the runtime and verified all 54 bindings and 11 retained settings. The earlier profile remains in `.local/phase3.ini`. The game save was left alone.
- Tested a borderless 854 × 480 desktop under Xvfb with a copied profile. Captured the original menus, hover selection, PC options, Debug Menu, ability labels and two-step Quit to Desktop. Also checked mouse targeting on the Text, Voice and Sound pages and returning to PC Settings. The game shut down cleanly. Earlier tests terminated Xvfb before shutdown completed and produced XIO errors. Later tests waited for the process to exit.
- The in-mission Options entry opens PC Settings directly. Language, audio and data management remain in the front end. The mouse uses recognition of the US menu layouts. Other pages and minigames may still need the fixed keyboard or controller navigation.
- Shared-device Vulkan on a Radeon RX 7900 XTX, 2880 × 2160 internal, 60 Hz cap, offscreen Lost Prologue, produced 60.00 display fps, 30.00 game fps and 30.00 intermediate fps. With TAA, 431 gameplay samples after warmup gave a 16.80 ms 95th percentile display interval. Without AA, 432 samples gave 16.67 ms. Neither test includes the desktop blit. Logs are in `.local/performance-20261222-101239-155360348.csv` and `.local/performance-20261222-100828-187543405.csv`.
- OpenGL on the Xvfb Sand Oasis route now batches consecutive strips, double-buffers pixel transfers and flips the image during the handoff. Among frames with 15,000–19,000 draws, the initial 233 samples averaged 27.19 game fps. The batched run averaged 28.56 over 239 samples. The final shader run averaged 28.79 over 238 samples. The 95th percentile game interval remained near 55 ms. The runs covered comparable areas with different camera timing. This is a partial improvement.
- Corrected GX viewport offsets for centered render targets including the 256 × 256 water textures. The shared shader now respects indirect LOD selection, bias and derivatives. Replayed Sand Oasis on both backends. The final Vulkan draw capture contained both 256 × 256 indirect maps and the 320 × 240 scene copy. Inspected the OpenGL shoreline and Vulkan gameplay captures. A reference comparison on Wii hardware and verification of the reported Vulkan artifacts on the user's display are outstanding.
- Known limits include untested Windows execution, Steam Deck performance and physical controllers. High-rate optical flow remains approximate. OpenGL repeats game frames. Render Scale uses ordinary sampling and does not implement AMD FSR 3. The current 2160p internal framebuffer is 2880 × 2160 even for widescreen output.

## Verified on Linux x86-64

- Found a US revision 0 image (RSRE8P). Validated its data partition with nodtool v2.0.0-alpha.12.
- Built a temporary ISO from that RVZ, validated the ISO, and compared both extracted trees with diff -qr. No differences.
- Pinned Wii Recomp at b4ffa87a4efb188340b9a4d87008ef670b576adc. Direct KPAD patching failed signature detection. The virtual Bluetooth route retains the game's own controller code and completed translation.
- Clang 23 built a Linux host and a native title.so with 26,136 main functions. Translation also processed both Home menu modules and the apploader. Translator reported 16 untranslated entries and some runtime module resolution.
- First Vulkan boot with Mesa software rendering in Xvfb showed the Wii safety screen and SEGA intro at 30 fps. No sound device available.
- Identified the Options update at 0x8017f400 using the scene names, state switch and menu selection logic in the translated US program.

## Working notes

Private data lives under build/ and .local/. Do not distribute those directories or the input image. The clean source is separate. Logs in .local/ include translate2.log, compile.log and boot.log. The Fedora 45 development packages were unpacked locally in .local/sdk/usr. No system installation was made.

## First verification plan

Build the modified runtime, test both renderers and the menu, check input and game progression, and document the limits of testing. Windows, hardware controllers and real audio are unverified.

## Integrated Linux build

- Built build/SecretRings and build/title.so. Native game code loads from next to the program. Game files are in build/game.
- A Vulkan run showed 640 by 480 frames. Xvfb input opened PC Settings, changed 30 to 60, remapped D-pad up to K and saved both values. Logs measured 60 display frames per second with 30 game frames per second.
- Reached the title, save slot screen, Adventure menu, Lost Prologue selection and story movie. Separately navigated to Options and visually confirmed the prompt triggered by 0x8017f400.
- Found the common menu glyph texture by inspecting local output. The UI uses a sideways D-pad. Correct the PC button orientation before the final build.
- OpenGL showed frame timings but the first X11 window captures were black. Compare framebuffer and whole virtual desktop before counting it as verified.

## Playable milestone

- Reached Lost Prologue gameplay on the Linux Vulkan build and saw the ring count increase. Tested the early menus and opening scene, not the full game. Runtime diagnostics recorded texture-copy and anti-aliasing filter gaps.
- Fixed a black OpenGL presentation window by creating the hidden GX context before the SDL renderer. Verified a visible Wii safety screen with 1280 × 960 GX frames, 16:9 output, 4× SSAA and 120 display fps while game output stayed at 30 fps. OpenGL also reported a bounding-box gap.
- Added procedural prompt marks to local texture uploads. The common menus changed from keyboard marks to gamepad A/B after virtual SDL gamepad input. Verified that rotated D-pad input navigates to Options. Added separate title, file and Options atlas locations.
- Built the ISO in a fresh directory whose name contains spaces. Fixed SDL prefix quoting. The independent ISO and RVZ builds produced byte-identical title.so libraries. Ran the RVZ through the builder again and rebuilt the host.
- Four asset-free unit tests passed. The Linux smoke test loaded the native module, saw the virtual controller and captured a nonempty 640 × 480 frame. Observed approximately 30 game fps and 60 presentation fps.

## Final verification and resume points

- Visually checked the Tk builder and the final Options page under Xvfb. A virtual SDL controller selected Options using the corrected D-pad orientation. The page showed A/B glyphs and a View shortcut. Both View and clicking the PC Settings line opened the overlay. The original game selection cursor remains separate.
- The Windows GL entry-point loader passed a Clang syntax check with the available Linux SDL headers. No Windows toolchain, Windows desktop, physical gamepad or audible output was tested. The virtual pad exercises SDL events, not a physical Switch, Xbox or PlayStation USB/Bluetooth driver.
- Remaining work includes validating Windows compilation and startup, checking motion polarity and sensitivity on hardware, testing audio, late levels and party games, and auditing localized glyphs, HUD placement and GX rendering gaps. Higher rates use frame blending and can ghost.
- Run `./Builder.sh --rebuild` from this workspace to update the native runtime from the existing extraction. Run `python3 tests/smoke.py` to exercise the Linux game with disposable saves. Only the validated US revision is supported.
- Removed the temporary ISO, extra game trees, texture dumps and test saves after comparison. The original RVZ, the private local build and the tool cache remain. Never package generated game code or data.

## Follow-up pass

- Saved the user's numeric settings in the private workspace. There are duplicate shoulder gesture bindings. Preserve custom bindings during migration and prioritize the primary gesture.
- Captured main and Options GX draws in isolated saves. Found the Options input dispatcher at 8017f5dc, book texture and help rectangles, and the startup strap transitions in 8016f470. The original host blends successive images and reads back a full frame synchronously.
- This test host exposes software Vulkan. Hardware target performance needs independent measurements.

## Second playable pass

- Replaced the host menu panel with a game-rendered page using the original Options help draw and book. Verified PC Settings selection using a virtual Switch controller. Tested the splash skip, and the first visible movie was the Sega logo.
- Saved a test capture of the black bands during the transition into Lost Prologue. Six RGB texture sheets paint opaque black around the wipe. Skipping those segmented passes retains the base art and animated flames. Captured the same transition without bands. This changes the wipe animation.
- Tested SDL and GX sharing one Vulkan device under Xvfb and Mesa llvmpipe. The display no longer synchronously reads a full frame into host RAM unless capturing a screenshot or using the fallback. Verified 640 × 480 to 1280 × 960 and Vulkan to OpenGL and back, all with the same Options page open.
- Logged frame cadence, idle and graphics waits, file loads, scene classifications, draw counts, vertices and resource usage in a disposable HOME. Captured 60 presentation fps and 30 game frames in the menus. No hardware performance claim.
- Reproduced rightward drift even with no pad. Tested no IR, several accelerometer Y values and both signs of backward tilt in isolated runs. A +22/104 g correction held the centre lane over the observation period. Holding reverse moved the player backwards through the first marker. Jump Dash needs a level where the move is available.

## Menu, movement and rendering pass

- Isolated the forward gesture in the translated US player controller. In Lost Prologue Paragraph 03 the previous accelerometer sequence produced the dash cue inconsistently. The new single-use input at the original detector produced the game’s dash cue on the same logged tick for all 14 airborne presses in a virtual-controller run. The game still decides availability, cooldown and targeting. Saved duplicate trigger assignments now give Dash priority over secondary gestures.
- Replaced Display Settings in the original Options list with PC Settings under Voice Settings. Removed UI Position. Updated the page order and the names and migration of old controls. Used copied saves and a separate HOME for all gameplay experiments.
- Verified Quit to Desktop using the original selection flame and arrows, including moving through Party. Verified a pause to Options to gameplay round trip with a virtual controller. Verified mouse hover and clicks from the main menu through Options into PC Settings, live aspect changes, and a live round trip between Vulkan and OpenGL under Xvfb.
- Isolated the Lost Prologue diagonal in a raw GX capture. The centered offscreen viewport and scissor disagreed. Correcting the viewport alone produced stronger outlines. Bypassing the small additive glow and subtractive edge composites removed the streak in the same test route, with a change to the glow.
- Added guarded Vulkan motion matching and a fixed progression through 60 and 120 Hz output frames. Testing OpenGL strip batching and pixel transfers on the Sand Oasis route. No Steam Deck measurements yet.
