# Rendering stability and platform parity

The ring investigation compares against `ea68230`. The December 29 Sand Oasis, countdown and pause menu audit compares against `f10e183`. Native Windows validation remains open.

## Dinosaur Jungle rings

Start **Go for the Goal** with Skill Ring A at 480p, native scale, 16:9, VSync and AA off. During the opening chase, watch the two rows above the boost panels as the camera turns. Advance one displayed image at a time at 60 fps. A ring briefly appears in the gap, then snaps back into line. Both surrounding game frames have a clear gap. The much earlier close pass of a large foreground ring also occurs at 30 fps and in the original game in Dolphin 2612 with OpenGL. That close pass is expected.

### Why a ring changed rows

Each spinning ring uses the same 162-vertex strip and its own transform. The shared model matcher compared the first vertex in camera space. A pan can carry a ring farther than the spacing to its neighbour, and rotation moves that vertex around the centre. As rings entered or left the visible set, a new draw could claim a surviving ring's previous matrix. In one capture the selected centre was 47.41 game units away, while the correct one was within 0.001 after accounting for the camera. Only the interpolated view blended across the two rows.

The vertex rule was present in `8e7883d`, before the recent shared-surface, shadow and pacing changes. The surface correction groups identical matrices. Different rings have different matrices, so that correction alone cannot establish their identity. Source history does not date the first visible occurrence.

For repeated display lists, `src/motion.c` now uses rigid transforms supported by distinct draws in both frames. It subtracts the reference translation from each model origin and applies the transpose of the reference rotation. A stationary pivot then agrees to floating-point precision even as the model spins. Multiple views can supply evidence. A match must be unique in both directions. Identical submissions share a pivot, and a newly visible model loses any claim on a confirmed survivor's history. The existing displacement limit still rejects excessive motion after identity is established.

Moving or ambiguous instances retain the original matching path. Multi-part surfaces, shadow receivers and immediate effects are excluded from the pivot correction. Near-identical prior camera uploads can verify a pivot when rounding splits a vote. Surfaces still require an exact majority. The simulation, visibility list, collision and collection logic, cut detection and rotation blend are unchanged.

### Comparison and controls

Private Linux Vulkan captures used a Radeon RX 7900 XTX. In 478 opening intervals with identical adjacent draw keys and matrices, only ring histories changed. To check those assignments independently, the trace analysis counted centres recurring within 0.1 game unit relative to the opening scenery. This diagnostic threshold is absent from the renderer.

| Opening chase at 60 fps, AA off | Before | After |
| --- | ---: | ---: |
| Recurring centres with the correct history | 3,309 | 4,399 |
| Recurring centres assigned a neighbour | 976 | 0 |
| Recurring centres without a blend | 141 | 27 |
| Gold pixels between rows, previous / midpoint / current | 0 / 229 / 0 | 0 / 0 / 0 |

The gap measurement counts pixels in a 36 × 60 box starting at (475, 0) in the 640 × 480 GX image, with R > 85, G > 45, R > G and B < 0.3 × G. It measures one visible jump. Both surrounding images matched byte for byte. In a separate image comparison with identical enclosing frames, 83 of 496 midpoints changed. Unmatched instances can still advance at the game rate, including around respawns.

- **Linux Vulkan** gave the same enclosing images at 30 (interpolation off), 60 and 120 with AA off and Unlimited with FXAA selected. The gap stayed clear in all captured intermediate samples, including the three at 120. These readbacks precede post-processing. A separate post-TAA readback at 60 gave a clear near match. A private Unlimited run simulated 144 Hz and variable 60–144 Hz polls. It skipped an endpoint at the comparison, so it cannot establish an exact image pair. There is no separate interpolation toggle or fixed 144 fps setting.
- **Linux OpenGL** at 60 with AA off and 4× MSAA gave clear near matches. **Windows builds under Proton 10 Wine** at 60 with AA off gave exact enclosing Vulkan images and a clear midpoint. The OpenGL triplet matched Linux OpenGL byte for byte. The checks used instrumented hosts and offscreen or virtual displays.
- **Other routes** included steering, jumps, rotation, collection, damage and recovery through the Jungle waterfall and stream, and braking to a stop and resuming in Sand Oasis. The same ring geometry appeared in all three stages. Sand Oasis also showed mistaken assignments before the fix. Its dune test below remained clear. All 533 comparable Levitated Ruin midpoints were byte-identical. Bright soul pickups and collection effects use separate immediate geometry. No corresponding switch was established for them.
- **Pacing** in a separate uninstrumented Linux Vulkan Levitated Ruin run at 960p, 120, AA off averaged 119.97 display and 29.99 game fps after warm-up. Each of 329 dense frames used one GX submission. The longest dense interval was 35.13 ms.

The erroneous matrix was observable on the CPU before rendering, with AA off. Sampled ring draws had consistent material and texture state, source-alpha blending, a positive-alpha test, front-face culling in GX and LEQUAL with depth writes. Review of geometry submission, vertex and index handling, ordering, lighting, shading, backend state, uploads and synchronisation found no evidence that they caused the jump. The corrected replay uses the same visible draws. No changes to frustum or backface culling, transparency, depth bias, shaders, buffers or temporal history were needed. This comparison does not rule out unrelated rendering faults.

`tests/motion.c` reproduces the pan with synthetic geometry. It also checks competing views, rotation, reordered, repeated and disappearing instances, moving models, split camera votes and the displacement guard. Full-stage runs, native Windows, physical 144 Hz and VRR remain open. Captures and game data stay local.

## Sand Oasis

Start **Go for the Goal** with Skill Ring A, native render scale, 480p, 16:9, VSync and AA off. Let the player run through the hall and down to the water. Watch the bright dune across the water on the turn after collecting 22 rings on this route. Capture successive views, including generated ones. Comparing only the game's original frames misses the defect. Repeat with braking, a stop, resumption and the camera moving rapidly.

Private capture builds recorded the GX image and transform associations. The geometry control used the old matcher with matching profile and output aspects. The same two game frames enclosed a different view of the dune on the intervening sample. The old view exposed the building behind the sand. A separate horizontal split appeared in the foreground earlier in the run.

### What changed

The game submits several strips with exactly the same view transform in separate matrix uploads. It also reuses display lists in a second view. The matcher decided each strip's history independently, using the displacement of one transformed vertex. At capture tick 1901 the first points of draws 88 and 171 crossed in camera space. Their Y coordinates changed from approximately −1.70 and +1.70 to +2.01 and −2.01. Each preferred the other view's previous matrix. Other strips could miss the displacement limit when their first vertex approached the eye. This let adjacent surfaces use incompatible transforms in the same replay. Both views used the same viewport, so adding it to the match key failed.

`src/motion.c` now groups display-list poses by all 12 words of the current affine transform. The hash only finds candidates. Exact equality is checked. A strict majority of the original matches must identify the same prior group, with support from at least two distinct draw keys. Those strips then share a previous transform, including strips whose anchor failed. Ties, unsupported groups and immediate draws keep their individual results. A corrected shadow receiver can recover its previous projector only from a unique matching surface in that view. The original cut test still uses the initial match count.

### Before and after

The table counts pixels darker than 128 in an 82 × 23 patch of bright sand at (418, 180) in the 640 × 480 GX image. The count measures this one visible hole. Both enclosing game frames had zero dark pixels in every row. Values follow presentation order within the tick.

| Linux, AA off | Before | After |
| --- | --- | --- |
| Vulkan 30, game frames only | 0, 0 | 0, 0 |
| Vulkan 60, midpoint | 525 | 0 |
| Vulkan 120, three intermediate views | 1,583 / 525 / 0 | 0 / 0 / 0 |
| OpenGL 60, Radeon midpoint | 524 | 0 |
| OpenGL 60, software midpoint | 527 | 0 |

The Vulkan 30 and 60 endpoint pairs matched byte for byte, as did the hardware OpenGL pair across its own builds. For corrected Vulkan 120 and Windows under Wine at 60, the top 220 rows matched both reference endpoints exactly. Parts of the lower image differed. The Wine Vulkan midpoint was clear. In windowed OpenGL under Wine, both original frames and the corrected midpoint matched the Linux hardware GL images pixel for pixel. Software GL ran below the cap and repeated some samples. An X server loss ended that run after the comparison. Both hardware GL runs completed.

### Other causes checked

- Vulkan uses D32 float and OpenGL uses 24-bit depth. The traced viewport spanned 0 to 1. The first perspective coefficients correspond to near 1 and far about 100,000. The backends convert GX depth to their respective clip ranges. The observed LEQUAL test with writes and the read-only variant followed GX state. No polygon offset or depth bias was introduced.
- The missing surface followed the wrong CPU matrix before rasterization on both APIs with AA off. The same geometry, visibility list, draw order and depth state produced a closed surface after correcting history. These observations do not implicate Z-fighting, clipping, overlapping geometry, frustum culling or LOD changes in this event.
- Reviewed the recorded vertex copies, command replay, upload and Vulkan fence paths. The native pass still runs with the original constants. No change to vertex ownership, synchronization, shader preparation, texture sampling or render distance was needed. This comparison cannot rule out unrelated driver or resource faults.
- The displacement rule and per-quad UI workaround were already present in `4eb8ab9`, before the recent shadow, sprite, pacing and shader changes. This is a source history check. No older release was run to date the first visible occurrence. The fixes preserve those newer paths and leave simulation, collision, input timing and physics untouched.

## Countdown and pause menu

Use disposable copies of profiles with each original display preference. Test both matching formats and both crossovers. The reference was the title's own matching display mode for each format. Check the moving countdown, including its radial flashes, the ring counter, messages, pause, Status and a live switch from Options and from pause.

1. The title loaded its saved aspect after the desktop startup setting. The old fallback guessed center or edge placement separately for each quad. In the 4:3 to 16:9 case some countdown pieces got an extra 0.205 normalized units, or 65.6 internal pixels. The reverse mismatch split them too. Both Linux and the Windows binary under Wine reproduced the error.
2. `integrate.py` and `src/pc.c` now call the title's display and layout routines together after profile selection and on changes in either menu. The call preserves the guest CPU context and does not edit the serialized preference. `src/book.c` and the GX integration no longer infer anchors per quad. The reticle retains size correction around its projected center.
3. The added pause Options row previously inferred its position from label width. At 4:3 this put the selected quad at −1 and the resting one at 10, while the native columns were near 75 and 85. `src/book.c` now reads the animated columns from the native rows in the same pass. This also keeps the other labels aligned while Options has focus.

With the aspect fix in isolation, a copied 4:3 profile switched to widescreen shared 539 original and 537 intermediate image hashes with the Linux widescreen reference. The corresponding Wine counts were 542 and 540. The reverse Linux switch shared 536 and 535 with the 4:3 reference. These counts measure overlap between sets of distinct images. Runs diverged over time. The final geometry changes intentionally alter some intermediate views. Paired production runs also checked title, file, world, mission and skill selection, transitions, gameplay prompts, pause and Status. Linux and Wine switched formats from pause and returned to play.

### Output size

The shared presenter centers the selected view using the SDL renderer output size and a floating-point destination rectangle. Pointer mapping converts window coordinates before inverting that view. The 480p widescreen window rounds to 854 × 480. Live Linux X11 OpenGL measurements below give the content size, with symmetric bars to within one pixel. Wider desktops retain the game's selected aspect.

| Window | 4:3 content | 16:9 content |
| --- | --- | --- |
| 960 × 720 | 960 × 720 | 960 × 540 |
| 1280 × 720 | 960 × 720 | 1280 × 720 |
| 1280 × 800 | 1066 × 800 | 1280 × 720 |
| 1680 × 720 | 960 × 720 | 1280 × 720 |
| 1011 × 755 | 1007 × 755 | 1011 × 569 |

## December 29 coverage and limits

- Linux x86-64, Radeon RX 7900 XTX, Mesa RADV and radeonsi. Vulkan offscreen comparisons and Gamescope virtual fullscreen at 1280 × 800, OpenGL Xvfb windows and Gamescope at 1680 × 720. Xvfb alone could not supply exclusive fullscreen or Radeon Vulkan presentation. Fullscreen checks used application captures and window state. Reading the Gamescope desktop itself failed.
- Sand Oasis included slow-down, stationary and moving sequences. Vulkan Unlimited and FXAA gave clear generated samples at the same turn. TAA gave a clear near match with jitter. The Vulkan probe reads before post-processing. A private Unlimited test simulated 144 Hz then variable polling from 60 to 144 Hz. Samples can be skipped or repeated. There is no dedicated 144 FPS mode or separate interpolation switch. The 30 setting disables interpolation. Physical VRR and 144 Hz monitors were unavailable.
- At 60 FPS, Linux borderless OpenGL with 4× MSAA selected showed a clean dune midpoint. Vulkan 4× SSAA rendered at 1280 × 960 and reached pause and Status. Its once-per-second screenshots only provide a spot check.
- Dinosaur Jungle and Levitated Ruin opening sequences were spot-checked at 60. Levitated Ruin 960p offscreen Vulkan benchmarks at 30 with TAA and 120 with AA off averaged 30.00 and 29.99 game FPS. The latter averaged 119.98 display FPS and 89.04 interpolated FPS. All 335 and 390 dense frames respectively used one submission. No dense interval reached 49 ms. These samples do not cover full stages or every visibility transition.
- Linux and MSYS2 Clang builds linked successfully. Both use signed char, disabled FP contraction, wrapping integer arithmetic and disabled strict aliasing. The Windows binary ran under Wine using Linux graphics drivers. Native Windows, vendor-specific Windows drivers, per-monitor DPI changes, physical fullscreen and other GPU families remain unverified. No conclusion about native Windows rounding or DPI follows from Wine.
- OpenGL still reports unsupported early depth writes on alpha-test failure. Some discrete effects such as torch sprites can move out of phase on rapid pans. Ambiguous instances, unseen geometry, menus and cuts can retain the original cadence. Other stages, rare HUD states, alternate languages and every possible settings combination were not exhaustively tested.

## December 29 regression checks and files

`tests/motion.c` covers near-eye rejection, shared views, disagreement, unsupported history, cuts and crossing receivers with independent projectors. The new joint assertion fails against the old matcher. Strict GCC and Clang with undefined-behavior traps passed with the fix, including the existing shadow, sprite, HUD, pacing and shader-order checks. `tests/test_builder.py` checks that repeat integration installs each aspect hook once. All 23 Python tests, both Vulkan portability modes and the Linux smoke, menus, diagnostics and warm-up scripts passed.

To repeat the automated checks after a local Linux build, use the C test command in [Checking interpolation](README.md#checking-interpolation) and the following commands. The runtime scripts use disposable profiles. The Levitated Ruin benchmark needs a populated first Adventure slot. It copies the save before navigation.

```sh
python3 -m unittest discover -s tests
python3 tests/smoke.py
python3 tests/menus.py
python3 tests/diagnostics.py
python3 tests/warmup.py
python3 tests/benchmark.py --levitated-ruin --resolution 960p --aa TAA --fps 30 --duration 14
python3 tests/benchmark.py --levitated-ruin --resolution 960p --aa Off --fps 120 --duration 16
```

The four implementation files and two test files above accompany `README.md`, this report and `PROGRESS.md`. Rebuild the executable and title library together. Existing save, settings, controller and cache files passed checksum comparison. Local captures, title data and generated code stay outside the source package.
