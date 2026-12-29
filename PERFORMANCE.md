# Vulkan frame pacing and shader warm-up

## What changed

On the Windows executable under Wine, the first view of Levitated Ruin took **184.6 ms** between game screen copies. Compiling shader stages on demand took 40.8 ms and creating Vulkan graphics pipelines took 87.4 ms in that interval. The same route with a populated cache peaked at 48.4 ms and recorded no such work. The baseline already replayed local shader recipes at startup.

The renderer now records new 3D Vulkan programs with their draw commands, prepares groups of up to 128 distinct programs with the existing GX workers and replays the original draws in order. Up to eight threads including the caller share the work. A single job stays on the caller. Immediate reads, a full batch or an unavailable recorder can force an early drain or direct compilation. Native-only draws use the same recorder without adding interpolated views. No gameplay tick is skipped.

Across the cold sample, measured shader and pipeline time fell from 50.3 + 112.8 ms to 31.4 + 45.6 ms. Batch timings include source preparation and worker coordination. The old single slow interval became two adjacent intervals of 52.9 and 59.9 ms. Some work now falls after the screen-copy timing boundary. The longest gap between fresh views fell from **183.6 to 100.0 ms**. The frequency of cold gaps of at least 25 ms stayed the same. A new effect can still hitch.

## Paired measurements

These are **Windows x64 builds run under Proton 10 Wine on Linux**, on a Core i9-13900K and RX 7900 XTX with RADV. Native Windows, the desktop compositor, physical refresh timing and other driver stacks remain unverified. Each row represents one run. Small differences, especially in repeat counts, can depend on arrival phase, scheduling and input timing.

- The baseline was 386912e with timing instrumentation. Each run used a private copy of the same Adventure save, All Missions Unlocked, 16:9, 1440p, native render scale, AA off and a 60 fps limit. The route selected Levitated Ruin and sampled its opening, including scene entry. The game ran with dummy audio and SDL's offscreen blocking 60 Hz test mode on the shared Vulkan queue. The software limiter was bypassed in this mode.
- Cold runs started with no application snapshot or recipe history. Warm runs reused only the corresponding cold run's shader cache and title data. Each run had a new Mesa disk cache directory. The OS file cache was uncontrolled. The prepared run used the baseline's 52 local recipes with no compatible compiled snapshot and ran `--warmup` before Play. Its two processes shared that run's Mesa directory.
- Each window spans 1,200 consecutive game intervals, about 40 seconds. The first interval precedes the first 3D scene label by one CSV row because the screen copy precedes the scene and draw-counter update. All measurements below include the initial hitch. SD is population standard deviation, p99 uses nearest rank, and each low is 1,000 divided by the mean milliseconds of the slowest fraction of intervals, rounding the count up. The 0.1% low therefore depends on only two or three intervals.
- Times are in ms, lows in fps. A stutter is an interval at least 1.5 times the target duration. Counts and rates measure gaps in the named stream, so one hitch can span multiple game intervals.

### Fresh views at a 60 Hz target

The host can keep presenting the previous view while the game stalls. This series measures time between newly selected game pictures or intermediate samples. It includes time spent repeating the last selection and excludes incomplete boundary spans. It does not measure screen scanout or test for different pixels.

| Run | N | Mean | SD | p99 | Worst | 1% low | 0.1% low | ≥25 ms | Per min |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Before cold | 2388 | 16.792 | 3.580 | 17.526 | 183.609 | 33.62 | 11.95 | 9 | 13.47 |
| After cold | 2388 | 16.758 | 2.014 | 17.499 | 100.015 | 38.20 | 17.98 | 9 | 13.49 |
| Before warm | 2379 | 16.807 | 1.670 | 17.527 | 50.109 | 32.43 | 25.37 | 19 | 28.51 |
| After warm | 2390 | 16.729 | 1.221 | 17.501 | 49.898 | 42.65 | 25.69 | 8 | 12.01 |
| After explicit warm-up | 2390 | 16.730 | 1.214 | 17.531 | 50.038 | 42.48 | 25.46 | 8 | 12.01 |

### Game screen copies at 30 Hz

| Run | Mean | SD | p99 | Worst | 1% low | 0.1% low | ≥50 ms | Per min |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Before cold | 33.429 | 4.557 | 35.245 | 184.624 | 20.02 | 8.54 | 1 | 1.50 |
| After cold | 33.361 | 1.272 | 35.123 | 59.904 | 25.17 | 17.73 | 2 | 3.00 |
| Before warm | 33.333 | 1.087 | 35.060 | 48.384 | 26.17 | 20.72 | 0 | 0 |
| After warm | 33.335 | 0.947 | 34.943 | 47.768 | 26.61 | 21.85 | 0 | 0 |
| After explicit warm-up | 33.334 | 0.952 | 34.942 | 47.550 | 26.78 | 22.16 | 0 | 0 |

### Host intervals including repeated views

All five runs had zero host intervals ≥25 ms. These samples are taken just before SDL presentation.

| Run | N | Mean | SD | p99 | Worst | 1% low | 0.1% low |
|---|---:|---:|---:|---:|---:|---:|---:|
| Before cold | 2407 | 16.667 | 0.481 | 17.500 | 17.633 | 57.01 | 56.79 |
| After cold | 2402 | 16.667 | 0.492 | 17.478 | 17.666 | 57.10 | 56.72 |
| Before warm | 2400 | 16.667 | 0.454 | 17.461 | 17.580 | 57.15 | 56.94 |
| After warm | 2400 | 16.666 | 0.481 | 17.477 | 17.586 | 57.10 | 56.91 |
| After explicit warm-up | 2400 | 16.667 | 0.443 | 17.494 | 17.769 | 56.94 | 56.54 |

Excluding entry with `--skip 150 --count 1000` gave two cold fresh-view gaps ≥25 ms both before and after, and 12 warm gaps before versus one after. Neither warm run nor the prepared run recorded a new shader or pipeline in gameplay. The remaining repeats cannot all be attributed to compilation.

## Other investigations

- **Memory and texture streaming.** A separate warm trace showed a 4.885 ms command-buffer reallocation during a 48 ms game interval. The recorder now reserves its existing 64 MiB budget on first use and falls back to incremental growth if needed. The texture transfer ring prefers host-cached coherent memory, retaining the previous coherent fallback and device-local final images. In the paired diagnostic trial peak recorder growth fell to 0.019 ms and total texture upload time fell from 20.602 to 15.913 ms. Both changes were enabled together. Final cold texture decoding and upload still peaked at 6.219 and 5.588 ms respectively. Vulkan memory allocation peaked at 1.567 ms in the original cold trace.
- **Disk.** Original cold entry logged 0.109 ms in disc work and 1.454 ms writing cache data. Peak disc time over that window was 0.422 ms and the stream timer recorded zero. The new snapshot is written in the background and at normal exit. Only synchronous recipe writes remain in the cache write timer. No evidence here identifies a major disc stall. Timers can overlap and cannot be added to infer all CPU or I/O time.
- **Synchronization and scheduling.** The original cold entry waited 4.524 ms for the shared queue and 0.002 ms in measured GX fences. Across the five samples each interval had at most one GX submission, zero waited texture reads and at most 0.022 ms measured GX fence time. Queue waits reached 16.893 ms with simulated blocking presentation. Publication now follows submission inside the same queue ticket, closing an ordering window where SDL could select the old image. The effect of that race was not isolated. Recorded longest idle periods were below 1.5 ms. The Windows compatibility shim lacks useful OS preemption counts. Native scheduler traces, GPU execution timestamps and physical frame pacing are still needed to investigate remaining repeats.
- **Startup.** The old display path compiled the presentation shader on the first resize under the shared lock, even on a warm start. One warm boot had a 78.870 ms host gap. The shader and compute pipeline now use the shared Vulkan cache during initialization. The exact contribution to that boot gap was not isolated.

## Cache lifetime and limits

The launcher runs the installed game in a dedicated headless Vulkan mode after verifying the local disc program. It loads the title and settings without starting emulation or saving the profile. A new install prepares the presentation shader, the two clear stages and seven clear write masks. The worker also replays available GX recipes in chunks of up to 256. Progress reports completed stage and pipeline jobs within each batch and the recipe count across batches. The prepared measurement produced 58 stages and 59 graphics pipelines. Play restored these in 14 ms and replayed the 52 recipe keys in 1 ms.

The renderer keeps the title's portable `shaders.bin` inputs separate from device-specific `shader-cache/vulkan-*.bin` snapshots. The snapshot contains SPIR-V, graphics pipeline keys and Vulkan driver bytes. Its identity covers the format version, title ID and program checksum, integrated renderer and shader source fingerprint, GPU vendor and device, driver version, pipeline cache UUID and relevant Vulkan features. Old unkeyed binaries remain untouched. The renderer checks identity, lengths, records, checksums and the Vulkan header before reuse. Damaged snapshots are ignored. Rejected driver data is retried with an empty driver cache.

A repeated explicit warm-up can skip replay when a completed snapshot and its recipe fingerprint still match. Changed recipes can reuse matching compiled stages and pipeline keys. New snapshots are published by renaming a completed temporary file. Cancellation stops only the dedicated process and can leave an unused temporary file. If preparation fails, the launcher can start the game once with `WII_RECOMP_NO_SHADER_CACHE=1`. Normal Play still learns new combinations. A headless device can differ from the presenting GPU on a hybrid system, and drivers can ignore cached data. Live Vulkan objects must be recreated at startup. Discovered recipes cannot cover every possible draw.

## Reproducing the checks

1. Rebuild the game from your own disc. Use disposable installations or separate copies of the private build with identical settings and copies of any required saves. Keep real saves, settings and existing caches intact. Start the cold copy without shader-cache or title-data files. Leave caching enabled so that a subsequent run can reuse them.
2. Enable **PC Settings → Debug Menu → Performance Logging** before entering the same mission. Keep the same frame cap, resolution, AA, VSync, GPU and input route. Run long enough for 1,200 consecutive game intervals, then close normally to flush the log and cache. Repeat on the warm copy. For the explicit case, copy just the shader history into a fresh private installation and use **Warm up Vulkan** before **Play**.
3. Check the scene and file names for the intended mission. The analyser uses the first contiguous 3D scene. Compare reports from the same route and repeat runs to estimate variability. The older public logger lacks per-presentation samples. The baseline here used an instrumented build.

```sh
python3 tests/frametimes.py --fps 60 --count 1200 cold.csv warm.csv prepared.csv
python3 tests/frametimes.py --fps 60 --skip 150 --count 1000 cold.csv warm.csv prepared.csv
```

The CSV's `display_intervals_ms` field contains space-separated intervals. A trailing `r` marks a repeated selection. The analyser rejects rows with lost display samples. Use a fixed display rate for the stutter threshold. For native Windows follow-up, pair the CSV with presentation and CPU scheduling traces on the actual display. Compare process and driver versions, queue waits, limiter lateness, thread wakeups and I/O at each spike.

On Linux, `python3 tests/warmup.py` checks the real worker with temporary caches. `python3 tests/benchmark.py --levitated-ruin --resolution 1440p --fps 60 --vsync --duration 45` exercises the matching offscreen route with a copy of the first Adventure slot. It writes a performance CSV under `.local`. Keep local profiles, shader history, game code and captures private.
