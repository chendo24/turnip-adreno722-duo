# Turnip Duo v15.4.1

**Vulkan driver for the Retroid Pocket Duo · Adreno 722 · Android 16**

[**Download the Android ZIP**](https://github.com/chendo24/turnip-adreno722-duo/releases/download/15.4.1/Turnip-Duo-v15.4.1.zip) · [All releases](https://github.com/chendo24/turnip-adreno722-duo/releases) · [What's new](release_notes/15.4.1.md) · [Test results](benchmarks/15.4.1.md) · [Crash reports](tools/duo-logs/README.md) · [Known limits](#known-limits) · [Build from source](#technical-reference)

Turnip Duo is an unofficial build of Mesa’s open-source Turnip Vulkan driver. **15.4.1 fixes the GPU hang we reproduced during the opening escape in The Legend of Zelda: Echoes of Wisdom.** Zelda reached Hyrule on three separate starts with the new driver, including an upgrade with the original 15.4 cache files in place.

## Download & Install

1. Download [Turnip-Duo-v15.4.1.zip](https://github.com/chendo24/turnip-adreno722-duo/releases/download/15.4.1/Turnip-Duo-v15.4.1.zip). Keep it zipped. The source archives are for developers.
2. Import the ZIP in an emulator with AdrenoTools support. Select **Turnip Duo v15.4.1** and check any per-game driver selection.
3. Restart the game. Keep your saves and shader caches. The first launch may spend time preparing shaders. To roll back, select your previous driver and restart the game.

**Using Peanuts Native?** Open the game’s settings and go to **Graphics → GPU driver**. Select **Turnip Duo v15.4.1** there to use it for this game only.

| Build | Details |
| --- | --- |
| Driver | Mesa 27.0.0-devel · arm64-v8a · Adreno 722 |
| Package | AdrenoTools · Android API 30 minimum · 16 KiB aligned · tested on Android 16 |
| ZIP SHA-256 | `3e0425fc2b586a34f893441de07118288e7d2e7bfd20d9870329e692464193e2` |

## What changed in 15.4.1

- **Echoes of Wisdom.** The GPU stopped responding near the falling stone blocks in Suthorn Ruins. We reproduced the timeout on 15.4. The driver now avoids a switch between tiled and direct rendering when the nxnative engine reloads a specific pair of HDR color and depth/stencil buffers. Other games using the same pattern can take this path too.
- **Scope.** The change applies automatically on Adreno 722. It adds no extra wait and leaves other passes on their existing paths. All [15.4 fixes](release_notes/15.4.md) remain in place.
- **Crash reports.** The [log tool](tools/duo-logs/README.md) recognizes both the selected driver package and the version that actually started for 15.4 and 15.4.1.

## Echoes of Wisdom on the Duo

Peanuts Native 0.2.3 and game version 1.1.0, using the same autosave for each launch. Background pipelines stayed on and frame generation was off during the replays.

| Driver | Starting cache | Result |
|---|---|---|
| 15.4 | Original session and a separate reproduction | GPU timeout in both sessions |
| 15.4.1 | Known pipeline keys only | Reached Hyrule |
| 15.4.1 | Warm 15.4.1 cache | Reached Hyrule |
| 15.4.1 | Original 15.4 files present | Reached Hyrule |

**Zero new GPU faults or page faults in all three 15.4.1 sessions.** After startup, five-second reports ranged from 59.8 to 60.2 fps. These averages can hide individual slow frames. [Full test method and results](benchmarks/15.4.1.md) · [Session data](benchmarks/15.4.1-escape.csv)

## Vulkan benchmarks

### 15.4 vs 15.4.1 on the Duo

The same 13 synthetic workloads ran for five rounds per driver, alternating which driver ran first. Values are medians. Higher fps and lower ms are better. The change column compares the measured values. [All rounds](benchmarks/15.4.1-on-duo.csv)

| Workload | Unit | 15.4 | 15.4.1 | Change |
|---|---|---:|---:|---:|
| Switch 1080p docked (SW3) | fps ↑ | 101.6 | 101.8 | +0.20% |
| Switch 3K draws (SW2) | fps ↑ | 151.6 | 146.7 | -3.23% |
| Cold shader compilation (T1) | ms ↓ | 68.139 | 68.796 | +0.96% |
| 4K draws, CPU (T3) | ms ↓ | 0.525 | 0.514 | -2.10% |
| 64 MiB SMMU/LLC (T5) | ms ↓ | 42.601 | 42.58 | -0.05% |
| Peanuts MK8D frame (PN1) | ms ↓ | 71.222 | 70.925 | -0.42% |
| Peanuts encoding, CPU (PN2) | ms ↓ | 1.685 | 1.694 | +0.53% |
| 3DS dual screen at 4× (N3DS2) | fps ↑ | 28.3 | 28.3 | +0.00% |
| 3DS 2K batches (N3DS3) | fps ↑ | 255.2 | 247.6 | -2.98% |
| MSAA 4× 1080p (MD1) | fps ↑ | 527.4 | 530.0 | +0.49% |
| Deferred 1080p (MD2) | fps ↑ | 450.9 | 470.3 | +4.30% |
| Four-thread recording (AF2) | fps ↑ | 538.8 | 536.8 | -0.37% |
| BOTW recording, CPU (BOTW D) | ms ↓ | 0.678 | 0.683 | +0.74% |

Nine medians changed by less than 1%. Switch 3K draws fell 3.23% and deferred 1080p rose 4.30%. The results vary across rounds and do not predict in-game speed. All tracked rendering checksums matched.

### Stability and verification

Both compiler builds passed [34 of 34 hardware suites](profiles/parity-guard-v15.4.1.log), the 13 checks from 15.4 and four occlusion-query cases. The new [split-pass test](tools/validation-1541/README.md) verified color and depth readback in ten configurations. It also passed on 15.4. The game itself provided the regression test for the hang.

## Known limits

- **Scope.** Game testing for 15.4.1 covers the opening escape on one Retroid Pocket Duo. The logs narrow the hang to a rendering transition. The exact GPU instruction remains unknown.
- **Performance.** Some synthetic workloads overlap with compiler profile training. The direct path can cost additional bandwidth in affected passes. See [per-case timings](benchmarks/15.4.1-reloads.csv).
- **First use.** Shader preparation can delay startup. With background pipelines enabled, Peanuts Native can skip draws while compiling, so details can be missing for a moment.

- **15.1** — Standalone Vulkan microbenchmarks, `test_v151_fixes`, carried-over feature/silicon suites, and the `34/34` dual-build hardware gate ran on one Retroid Pocket Duo with zero GPU faults. See the [later 3DS captures](benchmarks/15.2.1.md#azahar-rf). Benchmark suites overlap with `pgo_v151.profdata`'s 14 synthetic captures. `MD2` (deferred 1080p) varied widely across runs (`333.6–383.1 fps` in the 5-round run vs `411.7`/`428.3 fps` in separate 3-round runs). In the 3-round competitor comparison, `v14.9–v15.1` ran at `1150 MHz` median while several other drivers ran at `1075–1112 MHz`, so raw gaps include clock and render-mode differences. [15.1 results, competitor tables and rejected experiments](benchmarks/15.1.md)
- **15.0** — Standalone Vulkan benchmarks, feature tests (`8/8`), and the full `34/34` dual-build hardware gate ran on one Retroid Pocket Duo with zero GPU faults; live in-game captures on 15.0 are pending owner testing. `T3` (4,000-draw CPU recording) was `0.037 ms` slower (`+5.99%`) due to descriptor-slot indirection (`a10`) and feedback-loop checks (`a06`), while `BOTW D` and `PN2` improved slightly. Threaded KGSL submission (`a03`) is scoped to `PCSX2`/`ARMSX2` because global threaded submit regressed multi-submit Switch/3DS workloads on Adreno 722 (`TU_THREADED_SUBMIT=0|1` overrides it at runtime). [15.0 results and limits](benchmarks/15.0.md)
- **14.9** — We tested specific scenes on one Duo. In Link’s Awakening we recorded more dropped presentations in the initial short runs. See the [display comparison](benchmarks/14.9.md#android-presentation-timing-in-mabe-village). Both Mario Kart title demos and both Sky-High Sundae starts looked complete. New tracks can still show incomplete scenery during background shader preparation. One earlier Layton capture showed a 609 ms gap in display timestamps that did not recur. [Timing details and limits](benchmarks/14.9.md)

- **Mario Kart 8 Deluxe** — With Background pipelines on in Peanuts Native 0.2.1, the title demo or a new track can briefly show incomplete scenery. On Sky-High Sundae, median preparation fell from 7.4 to 4.2 s, and the large ice cream cone appeared 0.18 s after the fade instead of 0.40 s. The first texture-heavy frame took **423 ms on 14.8 vs 351 ms on 14.7** (three first visits per version). The game still skipped draws while waiting for shaders. The earlier skybox fix addresses a separate depth issue. [Three first visits per driver](benchmarks/14.8-sky-high.csv)
- **Luigi’s Mansion 2** — With hardware shaders off at 3×, walking outside Gloomy Manor remained slow. Standard Azahar ran at a median of 6 fps and 11% game speed. Azahar RF reached 14 fps and 23% through the game menu. Loading a temporary RF save state froze the scene on both 14.8 and RF’s bundled v53. We excluded the frozen runs from speed comparisons.
- **Scope** — These results cover specific scenes on one Android 16 Duo. Other games, devices and emulator versions can behave differently. If you contact the maintainer, include the game, emulator version and steps to reproduce. Please keep reports about this unofficial build out of upstream Mesa.

## Previous releases and test results

<details>
<summary><strong>15.4</strong> · Adreno 722 correctness, memory usage and emulator compatibility</summary>

### What changed in 15.4

**Adreno 722 correctness & stability**

- **Fragment subgroup helper lanes.** Fixed a real Adreno 722 bug reproduced in our hardware test where `subgroupShuffleXor` and `subgroupBroadcast` lost helper invocations (`458` and `637` corrupted pixels on 15.3 → `0` on 15.4). Keeps helpers alive past `OPC_SHFL`/`OPC_MOVS` and enables all four quad lanes (`LODPIXMASK`) when helpers are active.
- **Adreno 722 `nxnative` queried-pass hardening.** Extends the `c13`/`c22` direct-path guard for `nxnative` occlusion-queried depth-only and 1-color+depth stores to include 1-tile passes (`tile_count >= 1`, closing low-resolution GMEM leaks while leaving MRT and color-only passes untouched), restores the pre-`d01` end-of-pass CCU/UCHE flush + WFI on queried `nxnative` SYSMEM passes while keeping `d02` OQ batching and `d01` on all non-queried passes, and caches `device->is_a722_nxnative` once in `tu_CreateDevice()`.
- **Tile alignment & preemption root fix.** Backports Mesa MR `!47662` (`32×16` GMEM tile alignment and `has_bv = False` so no BV bin preamble is registered on A722, while keeping `d05` RB restore as defense-in-depth) and adds `RB_RBP_CNTL = 0x0`.
- **4 GiB IB rollover & sparse BO leak.** Backports Mesa MR `!47741` (`ab1c3737`, `5ebb1052`) so executable command buffers stay below 4 GiB IOVA boundaries under preemption and sparse BO map errors do not leak.
- **Divergent sub-vec4 FS UBO loads.** Widens divergent indirect 32-bit sub-vec4 fragment-shader UBO `ldc` loads to `ldc.offset0.4` on Adreno 7xx (`TU_UBO_SUBVEC4_LDC=0` opt-out, hashed into the shader cache key).
- **Compiler, layout & timeline-semaphore crash fixes.** Backports Mesa MRs `!47634` (`ir3_spill`), `!46706` (`ir3_merge_regs`), `!47010` Commit 1 (64-bit `fdl_slice`), `b4028af630` (`nir_opt_reassociate`), `67b20b5606` (blit assert), and adds early `vk_device_is_lost()` guards in `vk_common_SignalSemaphore` / `vk_sync_timeline_signal_locked`.

**Memory, shader compilation & extensions**

- **Pipeline RAM & lock-free uploads.** Backports Mesa MR `!47740` (shrinking `tu_graphics_pipeline` `-76%` and `tu_compute_pipeline` `-89%`) and Mesa MR `!47572` (4-slot suballocator pool and copying shader binaries outside the suballocator lock).
- **Android Scudo VMA pressure.** Backports Mesa MR `!47665` (`ir3_spill` packed next-use), collapses `ir3_liveness` bitsets into a single overflow-checked slab, and caps concurrent Patch 89 cold-start preview translations at 2.
- **`VK_KHR_maintenance10`.** Backports Mesa MR `!46726` (including A7xx overlap-flush, depth/stencil feedback late-Z, and depth/stencil resolve averaging fixes).

**Per-emulator improvements**

- **ARMSX2 & Dolphin.** Fixes a depth-only feedback-loop flush bug (`& VK_IMAGE_ASPECT_COLOR_BIT`, `-11.5%` to `-19.9%` in our 300-draw test), defaults `tu_feedback_loop_flush` off on A722 for `^(PCSX2|ARMSX2)` (`-16.5%` on 300-draw GMEM color feedback; `TU_FEEDBACK_LOOP_FLUSH=1` override kept), and adds driconf-scoped A722 autotuner draw-replay cost + 1-in-32 `SETTLE` cadence for `^(PCSX2|ARMSX2)` and `^Dolphin Emulator$`.
- **WatermelonDS & PPSSPP.** Keeps `TILE6_3` tiling (and UBWC for `UNORM`/`SRGB`) on mutable 32-bpp `R8G8B8A8` images without a format list for `^melonDS$` (`-1.4%` in our 100-iter sampling test), enables WatermelonDS's 2nd graphics queue (`tu_second_graphics_queue`), and extends Patch 70's parallel VS+FS `compile_queue` (without `library_stages`) to `melonDS` and `PPSSPP`.
- **Gralloc fallback & PC driconf hygiene.** Adds Android 16 Duo `ints[2]` UBWC fallback detection, backports upstream driconf entries for Ubisoft Anvil, Assassin's Creed Syndicate, and `tlou-ii`, and updates the Peanuts game log tag to `15.4`.

### 15.4 hardware and performance results

### Targeted v15.4 hardware checks

| Targeted check | 15.3 | 15.4 | Change |
| --- | ---: | ---: | ---: |
| Subgroup shuffle (`T1-6`, `subgroupShuffleXor` bad pixels) | 458 (FAIL) | 0 (PASS) | Fixed |
| Subgroup broadcast (`T1-6`, `subgroupBroadcast` bad pixels) | 637 (FAIL) | 0 (PASS) | Fixed |
| PCSX2 color feedback loop (`T1-3`, 300 draws, GMEM) | 2.775 ms | 2.316 ms | -16.5% |
| PCSX2 depth-only feedback loop (`T1-3`, 300 draws, SYSMEM) | 3.405 ms | 2.728 ms | -19.9% |
| WatermelonDS mutable RGBA8 (`T1-10`, 100 iters) | 107.260 ms | 105.780 ms | -1.4% |
| WatermelonDS graphics queues (`T2-2`) | 1 queue | 2 queues | 50/50 handoffs PASS |
| 32×16 GMEM tiles (`T1-1`, `416×240` 4× MSAA 2-MRT) | 0.739 ms | 0.736 ms | -0.4% |
| `nxnative` queried 1-tile & SYSMEM chain (`e19`, 4 cases × 8 passes) | — | 32/32 PASS | 1-tile forced SYSMEM |

[Full targeted table, rejected Tier 2 A/B experiments, and test method](benchmarks/15.4.md)

### 15.3 vs 15.4 on the Duo

Each value is the median of five runs with the driver order alternating every round on an idle Duo. Higher fps and lower milliseconds are better. These 13 synthetic tests isolate specific operations. Their percentages do not predict in-game fps, and some workloads overlap with compiler training.

| Workload | Unit | 15.3 | 15.4 | Change |
| --- | --- | ---: | ---: | ---: |
| Switch 1080p docked (SW3) | fps ↑ | 100.6 | 100.3 | -0.30% |
| Switch 3K draws (SW2) | fps ↑ | 146.8 | 151.1 | +2.93% |
| Cold shader compilation (T1) | ms ↓ | 68.372 | 68.129 | -0.36% |
| 4K draws, CPU (T3) | ms ↓ | 0.537 | 0.516 | -3.91% |
| 64 MiB SMMU/LLC (T5) | ms ↓ | 43.038 | 42.971 | -0.16% |
| Peanuts MK8D frame (PN1) | ms ↓ | 70.574 | 70.955 | +0.54% |
| Peanuts encoding, CPU (PN2) | ms ↓ | 1.692 | 1.697 | +0.30% |
| 3DS dual screen at 4× (N3DS2) | fps ↑ | 28.4 | 28.6 | +0.70% |
| 3DS 2K batches (N3DS3) | fps ↑ | 257.2 | 255.1 | -0.82% |
| MSAA 4× 1080p (MD1) | fps ↑ | 520.5 | 525.7 | +1.00% |
| Deferred 1080p (MD2) | fps ↑ | 460.0 | 429.2 | -6.70% |
| Four-thread recording (AF2) | fps ↑ | 536.5 | 533.6 | -0.54% |
| BOTW recording, CPU (BOTW D) | ms ↓ | 0.693 | 0.691 | -0.29% |

Twelve of 13 medians stayed within −0.82% to +2.93% (with `T3` −3.91% faster), bursty `MD2` overlapped widely (`335.7–476.5` vs `361.5–472.0 fps`), and all checksums matched with zero new GPU faults (`PN1` `+0.54%`, `PN2` `+0.30%`, `BOTW D` `-0.29%` in 4/5 rounds, `T1` `-0.36%` in 4/5 rounds). [All five rounds per workload](benchmarks/15.4-on-duo.csv)

### Stability and verification of 15.4

- The standard and `-fno-strict-aliasing` compiler builds each passed [34 of 34 Gate G1 hardware suites](profiles/parity-guard-v15.4.log), all 13 v15.4 hardware checks (44 render FNVs bit-identical), and the `e19` `nxnative` queried-pass test (32/32 passes, strict == nostrict FNVs) with zero new GPU faults and zero page faults. Two independent builds with ccache disabled produced the exact same driver library and release ZIP.
- Carried-over [15.3 device tests](tools/validation-153/README.md) (27 visibility-query cases, 686×2 shader-branch cases, and 600 interrupted render-pass frames across 6,850 preemptions) all passed with zero errors and zero new GPU faults.
- For a new issue, keep the full Peanuts log and follow the [crash report guide](tools/duo-logs/README.md).

</details>

<details>
<summary><strong>15.3</strong> · Visibility queries, Super Mario Odyssey walks, and rendering corrections</summary>

15.3 added 10 patches (`d01`–`d10`) reducing GPU time on visibility queries (`-11%` to `-22%` plain, `-4%` to `-9%` shaded in tiled rendering) and direct render-pass ends, plus rendering corrections for structured CFG branches (`!47570`), dynamic SSBO reloads, preemption RB register restoration (`bmdhacks`), `SP_CHICKEN_BITS_1` bit 13, early preamble resets (`!42153`), and split render-pass cache cleans. Super Mario Odyssey held 60 fps across five walks per driver (15.2.1 vs 15.3). [Full 15.3 release notes](release_notes/15.3.md) · [15.3 game walks and timings](benchmarks/15.3.md)

</details>

<details>
<summary><strong>15.2.1</strong> · Breath of the Wild, game tests and timings</summary>

## What changed in 15.2.1 (carried over)

- **Breath of the Wild in Peanuts Native.** On the Duo, the driver renders selected depth and color passes directly when the game uses visibility queries and stores the result. This reduces switching between tiled and direct rendering during the Temple of Time sequence. The rule only applies on Adreno 722 with the `nxnative` engine. The new color rule requires one color target plus depth. It leaves multiple color targets and color-only passes to the tuner.
- **Synchronization.** A zero-timeout check now returns promptly. A thread waiting for any of several future timeline values can sleep until a submission arrives. Ordered timestamps from the same GPU queue can share a retirement check.
- **Stability.** The driver accounts for cached buffers before releasing the lock, checks allocations before submission and keeps borrowed file descriptors open. It distinguishes a timeout from an error reading the GPU state.
- **Rendering.** Consecutive render passes now pick up attachment feedback changes even when dynamic state stays the same. The Adreno 722 tuner accounts for the cost of replaying small opaque draws across tiles.
- **Draw preparation.** The driver calculates fixed packet sizes when linking graphics stages and handles uniform-only dynamic offsets with fewer steps. The compiler profile adds 17 workloads recorded on the Duo.
- **Crash reports.** Peanuts Native can include recent GPU commands, wait durations and the previous render mode in the full game log. Save the full run log after a crash. A digest can omit the driver records. The Python tool extracts a short report locally for you to review before sharing.

In **Breath of the Wild 1.6.0** on Peanuts Native 0.2.2.1, Link reached the king at the Temple of Time without a hang on all four approaches across three sessions. The longest run lasted **40 min 52 s** and included two visits. During the second visit, Link approached the king near frame **64,265**, where the original session stalled. He received the paraglider again. The last frame report reached **73,186**. Peanuts recorded **29.96 fps** on average, a **26.67 fps** 1% low and **9 stutters**. The Duo recorded **no new GPU faults**.

### Game benchmarks of 15.2.1

These results use 15.1 as the previous public release. The version labeled `15.2-botlog` was an internal test build.

#### Switch · Peanuts Native

Across [13 sessions in five games](benchmarks/15.2.1-games.csv), Peanuts ran for **74 min 29 s**, including startup, menus, cinematics and recording. The logged intervals contain **2,373,136 successful GPU commands**. The logs show no device loss or GPU hang in these sessions. The table below isolates shorter scenes. [Full sessions and visual checks](benchmarks/15.2.1.md#peanuts-native-0221)

| Scene in Peanuts Native 0.2.2.1 | Window | Seconds | fps | Frame p95, ms | Dropped |
| --- | --- | ---: | ---: | ---: | ---: |
| BOTW, roof before the king | Stationary | 50 | 30.02 | 33.45 | 0 / 1,200 |
| BOTW, shoreline | Gameplay | 25 | 30.00 | 33.72 | 0 / 300 |
| Mario Kart 8 Deluxe, Sky-High Sundae 1 | Gameplay | 35 | 59.94 | 17.64 | 0 / 1,800 |
| Mario Kart 8 Deluxe, Sky-High Sundae 2 | Gameplay | 35 | 59.91 | 17.34 | 10 / 1,800 |
| Mario Kart 8 Deluxe, Sky-High Sundae 3 | Gameplay | 35 | 59.93 | 17.57 | 2 / 1,800 |
| Super Mario Odyssey, Sand Kingdom | Gameplay | 20 | 59.95 | 19.27 | 0 / 900 |
| Link’s Awakening, town | Gameplay | 20 | 59.17 | 17.06 | 29 / 900 |
| Super Mario Bros. Wonder, course | Gameplay | 25 | 59.96 | 16.71 | 0 / 1,200 |

These short windows separate movement and static scenes from loading. Frame p95 is the mean of each complete interval's 95th percentile. The last column counts dropped presentations in complete intervals within the window. Peanuts can skip individual draw commands while still presenting a frame.

#### Nintendo 3DS · Azahar RF

| Azahar RF at 3×, Hz | 15.1 | 15.2-botlog | 15.2.1 | RF v53 |
| --- | ---: | ---: | ---: | ---: |
| Mario Kart 7, race intro | 59.36 | 59.40 | 59.36 | 59.34 |
| Professor Layton, prologue | 29.92 | 29.91 | 29.93 | 29.92 |
| Luigi’s Mansion 2, stationary | 14.40 | 14.39 | 14.51 | 14.39 |
| Luigi’s Mansion 2, walking | 14.40 | 14.32 | 14.37 | 14.27 |

Azahar RF ran 21 sessions across four drivers, including seven on 15.2.1. The table uses trials with a fresh shader folder and a confirmed 1280 × 720 output buffer for the measured surface. For Mario Kart 7 on 15.2.1, that was the second fresh run. The values count Android screen updates. A displayed image can be repeated, so Hz alone cannot establish game speed. The full report includes repeat runs and frame intervals.

During the same 18 seconds of street dialogue in Professor Layton, GPU busy averaged 19.9% and 20.1% on 15.2.1, compared with 43.5% and 43.7% using RF v53. The older Duo drivers also used about 20%. The GPU clock and RF's driver-specific depth setting differed, so this comparison measures the combined behavior in this scene.

Luigi’s Mansion 2 remains slow at Gloomy Manor. All four drivers delivered about 14.3 to 14.4 Hz during the walk, with hardware shaders disabled as in the original profile. Changing drivers alone did not resolve the slowdown.

### 15.1 vs 15.2-botlog vs 15.2.1 on the Duo

Each value is the median of five runs in alternating driver order. Higher fps and lower milliseconds are better. These 13 synthetic tests isolate specific operations. Their percentages do not predict in-game fps. Some workloads overlap with compiler training. See [measurements and limitations](benchmarks/15.2.1.md) and the [five rounds](benchmarks/15.2.1-on-duo.csv).

| Workload | Unit | 15.1 | 15.2-botlog | 15.2.1 | vs 15.1 | vs 15.2-botlog |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Switch 1080p docked (SW3) | fps ↑ | 101.9 | 101.2 | 101.1 | -0.79% | -0.10% |
| Switch 3K draws (SW2) | fps ↑ | 143.6 | 148.6 | 153.6 | +6.96% | +3.36% |
| Cold shader compilation (T1) | ms ↓ | 68.967 | 69.701 | 69.066 | +0.14% | -0.91% |
| 4K draws, CPU (T3) | ms ↓ | 0.555 | 0.521 | 0.516 | -7.03% | -0.96% |
| 64 MiB SMMU/LLC (T5) | ms ↓ | 42.980 | 43.033 | 43.028 | +0.11% | -0.01% |
| Peanuts MK8D frame (PN1) | ms ↓ | 71.293 | 71.118 | 71.549 | +0.36% | +0.61% |
| Peanuts encoding, CPU (PN2) | ms ↓ | 1.598 | 1.590 | 1.614 | +1.00% | +1.51% |
| 3DS dual screen at 4× (N3DS2) | fps ↑ | 28.3 | 28.3 | 28.3 | +0.00% | +0.00% |
| 3DS 2K batches (N3DS3) | fps ↑ | 243.1 | 253.0 | 264.6 | +8.84% | +4.58% |
| MSAA 4× 1080p (MD1) | fps ↑ | 521.6 | 525.5 | 530.2 | +1.65% | +0.89% |
| Deferred 1080p (MD2) | fps ↑ | 438.1 | 446.6 | 425.3 | -2.92% | -4.77% |
| Four-thread recording (AF2) | fps ↑ | 533.6 | 543.9 | 544.1 | +1.97% | +0.04% |
| BOTW recording, CPU (BOTW D) | ms ↓ | 0.621 | 0.683 | 0.672 | +8.21% | -1.61% |

Compared with 15.1, the 3DS batch test gained **8.84%** and the Switch draw test gained **6.96%**. The dual-screen test stayed at **28.3 fps**. The deferred test lost **2.92%** and BOTW command recording took **0.051 ms more** per test iteration. [Run-to-run variation](benchmarks/15.2.1.md#variation-across-runs) helps put these differences in context.

### Stability and verification of 15.2.1

- The standard and alternate compiler builds each passed [34 of 34 hardware suites](profiles/parity-guard-v15.2.1.log). Two independent builds produced the same release ZIP.
- The [depth](benchmarks/15.2.1.md#depth-and-visibility-queries) and [color plus depth](benchmarks/15.2.1.md#color-depth-and-visibility-queries) tests found zero mismatched samples or query results. The [GPU wait tests](benchmarks/15.2.1.md#waiting-for-gpu-work) cover polling and wakeups.
- [The crash investigation](benchmarks/15.2.1.md#what-the-failures-showed) explains the three observed stalls and why the workaround is limited to specific passes. For a new issue, keep the full Peanuts log and follow the [crash report guide](tools/duo-logs/README.md).

Limits noted with that release:

- **Scope.** The change worked on one Retroid Pocket Duo running Android 16. The exact GPU instruction behind the original hang is unknown. A crash report without a full log may have a different cause.
- **First use.** Shader preparation can delay startup. With background pipelines enabled, Peanuts can skip draws while compiling. We saw brief missing details in a Mario Kart demo. The driver cannot restore commands the application skipped.
- **Performance.** The driver does not raise frame limits. Some tests improved and others cost more CPU time. The 3DS dual-screen workload stayed at 28.3 fps. The 3DS batch test gained 8.84% over 15.1. Neither is an in-game speed estimate.

[Download Turnip-Duo-v15.2.1.zip](https://github.com/chendo24/turnip-adreno722-duo/releases/download/15.2.1/Turnip-Duo-v15.2.1.zip) · [Full 15.2.1 report](benchmarks/15.2.1.md) · [Release notes](release_notes/15.2.1.md) · [Test instructions](tools/validation-1521/README.md) · [All 134 patches](https://github.com/chendo24/turnip-adreno722-duo/blob/15.2.1/patches/README.md#active-patch-list-134-applied-patches-and-one-read-only-guard)

</details>

<details>
<summary><strong>15.1, 15.0 and 14.9</strong> · Changes and comparisons</summary>

## What changed in 15.1 (carried over)

- **Scoped feedback-loop flush & safe UMA default (`b01`).** Scopes `a06`'s A7xx CCU/UCHE/WFI flush behind driconf `tu_feedback_loop_flush` (default `false`, enabled for `^(PCSX2|ARMSX2)`, override `TU_FEEDBACK_LOOP_FLUSH=0|1`), cutting 400-draw feedback-loop time by ~`9.5%` for non-PCSX2 apps. Restores `a13`'s `tu_expose_device_local_only_memory_type` default to `false` with upstream `Red Dead Redemption 2` opt-in so all emulators keep all-`HOST_VISIBLE` UMA memory types.
- **Selective static-to-dynamic draw-state mask (`b02`).** Replaces `a14`'s full `BITSET_SET_RANGE` invalidation with an exact 13-bit `left_static_draw_states` mask (including `TU_DYNAMIC_STATE_BLEND_CONSTANTS`).
- **Command-buffer, descriptor & format hot paths (`b03`–`b04`).** Caches `cur_bo`/`cur_bo_map`/`cur_bo_iova` on `struct tu_cs` with inline `tu_cs_begin_sub_stream`, `tu_cs_end_draw_state`, and `tu_cs_alloc` fast paths; inlines `vk_format_to_pipe_format`; uses single-load AArch64 NEON 64B/16B compare-and-copy for unchanged push descriptors and skips redundant UBO tail-pad zeroing.
- **Compiler hotspots & Full-LTO PGO (`b05`, `pgo_v151.profdata`).** Latches `may_have_derefs = false` in `ir3_optimize_loop`, adds a single-lane fast path in `regmask_get()`, and clears only dirty `pass_flags`. Refreshes the profile using 14 fresh Full-LTO on-device captures merged with 14.9's 21 real-game captures (PGO hash-mismatch warnings `232 → 69 → 16`).
- **Verification on the Duo.** Two clean `CCACHE_DISABLE=1` Full-LTO builds were byte-identical. Both strict and `-fno-strict-aliasing` builds passed **34/34** Gate G1 suites plus `emu_vk_bench` and `peanuts_vk_bench` with bit-identical render checksums and **zero GPU faults** ([parity log](profiles/parity-guard-v15.1.log)). All `test_v151_fixes`, `r2`, `r3`, `c7`, `botw`, and `S1`–`S4` checks passed (`test_v15_features` 7/8 with only the expected `[a13]` harness name mismatch).

### 14.9 vs 15.0 vs 15.1 on the Duo (Vulkan workloads)

Median of five interleaved runs per driver (`taskset 80`, screen off, disk shader cache disabled, median GPU clock `1150 MHz`). All 13 render/compute checksums matched bit-for-bit. These are synthetic microbenchmarks (with PGO training overlap noted in [benchmarks/15.1.md](benchmarks/15.1.md)). The [new Azahar RF comparison](benchmarks/15.2.1.md#azahar-rf) also includes 15.1.

| Workload | Unit | 14.9 | 15.0 | 15.1 | 15.1 vs 15.0 | 15.1 vs 14.9 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Switch 1080p docked (SW3) | fps ↑ | 102.6 | 102.4 | 102.0 | -0.39% | -0.58% |
| Switch 3K draws (SW2) | fps ↑ | 147.4 | 148.2 | 149.5 | +0.88% | +1.42% |
| Cold shader compilation (T1) | ms ↓ | 69.749 | 68.874 | 68.646 | -0.33% | -1.58% |
| 4K draws, CPU (T3) | ms ↓ | 0.643 | 0.619 | 0.567 | -8.40% | -11.82% |
| Peanuts MK8D frame (PN1) | ms ↓ | 70.731 | 70.589 | 70.534 | -0.08% | -0.28% |
| Peanuts encode, CPU (PN2) | ms ↓ | 1.670 | 1.674 | 1.636 | -2.27% | -2.04% |
| 3DS dual screen at 4× (N3DS2) | fps ↑ | 28.3 | 28.3 | 28.3 | 0.00% | 0.00% |
| 3DS 2K batches (N3DS3) | fps ↑ | 245.5 | 238.9 | 247.9 | +3.77% | +0.98% |
| MSAA 4× 1080p (MD1) | fps ↑ | 520.0 | 529.4 | 527.2 | -0.42% | +1.38% |
| Deferred 1080p (MD2) | fps ↑ | 366.4 | 438.0 | 345.7 | -21.07% | -5.65% |
| Four-thread recording (AF2) | fps ↑ | 503.2 | 507.1 | 535.4 | +5.58% | +6.40% |
| BOTW recording, CPU (BOTW D) | ms ↓ | 0.633 | 0.639 | 0.617 | -3.44% | -2.53% |

Six other v15.1 experiments (FSDT `0x7f` staging copy, native KGSL timelines, 64-slot dyn RP caches, direct `tu_CmdPipelineBarrier`, `+crc+crypto`, and `-inline-threshold=300`) were tested and rejected after regressing performance. On a separate 3-round interleaved comparison against `bmdhacks 010`, `BioSensor MKV`, `DroidDeck Emu`, `Peanuts 27`, and `Qualcomm OEM` (with `default` and `TU_DEBUG=gmem` tables, clock-spread notes, and `S1`–`S4` checks), see [benchmarks/15.1.md](benchmarks/15.1.md#competitor-comparison-3-interleaved-rounds).

[Full 15.1 results, competitor tables, rejected experiments and raw CSV](benchmarks/15.1.md) · [All 119 patches](https://github.com/chendo24/turnip-adreno722-duo/blob/15.1/patches/README.md#active-patch-list-119-applied-patches-and-one-read-only-guard)

## What changed in 15.0 (carried over)

- **Adreno 722 (`a7xx_gen1`) sparse residency & rendering correctness.** Unlocks tiled **`sparseResidencyImage2D`** (`2×`/`4×`/`8×` MSAA, `residencyStandard2DBlockShape = true`, Mesa MR `!47454`, `a26`), backports upstream `a7xx_gen1` hardware fixes (Mesa MR `!45752`, `a11` and MR `!47042` `constlen > 256` early-preamble disable, `a27`), adds A7xx CCU/UCHE/WFI flushing for declared feedback loops (`a06`), fixes A7xx generic clear after attachment loads (MR `!47617`, `a16`), fixes static-to-dynamic draw-state leakage (`a14`), preserves dynamic depth/stencil state across `pDepthStencilState == NULL` pipelines (MR `!46980`, `a32`), fixes sparse-MRT & subpass-drop LRZ tracking (MRs `!47371`/`!47417`, `a15`), adds minimal-memory 3D mip layout & `< 16 px` blit scissor fix (MR `!47073`, `a18`), backports nine NIR `copy_prop_vars` fixes (`a28`), workgroup/shared-var fixes (`a31`), corrupt disk-cache index reset (`a33`), sync OOM / NULL-BO / Turnip lifetime hardening (`a34`), and UE5 Nanite / VSM fixes (`a07`, `a08`).
- **A7xx GMEM tessellation, native ISA codegen & faster shader compilation.** Enables hardware GMEM binning for tessellated render passes on A7XX+ with subdraw `PC_TF_BUFFER_SIZE` protection (Mesa MR `!46729`, `a20`, **-3.9% vs forced SYSMEM / -8.7% vs 14.9** with bit-identical pixels), backports the full 14-commit Mesa MR `!47224` emitting full-reg `mad.u16`, `umad_16x16_ir3`, `mad32.u16`, `addh.u32`, and `cat.u16` (`a19`), and cuts cold shader compilation (`T1`) by **`-1.86%`** across all five non-overlapping rounds via `copy_prop_vars` rewrite & O(1) simple deref compare (`a28`), `ir3_def_live_after` binary search (`a29`), `nir_dominance` block cache & SFU branch opts (`a30`), `cf_tree_order` / `range_analysis` (`a23`), `ir3_required_sync_flags` (`a25`), and a Full-LTO PGO refresh.
- **CPU hot paths, extensions (`166 → 169`) & memory.** Cuts 4K draws CPU (`T3`, **`-3.31%`**), BOTW recording CPU (`BOTW D`, **`-2.01%`**), and 4K dynamic `vkCmdSetVertexInputEXT` recording (**`-59.2%` / `2.45×` faster**), adds `identity_layout` descriptor-bind and `dynamic_feedback_loops` fast paths (`a21`), trims unused pipeline/shader suballocator tail space (`a22`), exposes `VK_EXT_external_memory_host` with ARM64 TBI (`0xb4...`) untagging (`a02`), `VK_EXT_depth_bias_control` + `VK_EXT_depth_range_unrestricted` (`a12`), caches `/proc/meminfo` `MemAvailable` for 100 ms (`5.80 ms → 0.03 ms` for 500 queries, `a01`), and enables `EARLY_Z_LATE_Z` in SYSMEM for safe declared `gl_FragDepth` directions (`a05`).
- **PS2, PS3 & Winlator/PC compatibility.** Adds opt-in threaded KGSL submission (`tu_threaded_submit`) enabled for `PCSX2`/`ARMSX2` (`2.34 ms → 0.08 ms` on 100-submit IFPC idle bursts) while keeping deferred submits for Switch/3DS so multi-submit workloads do not regress (`a03`), offers a second graphics queue for `ARMSX3`/`RPCS3` (`a04`), maps up to 32 API descriptor sets onto Adreno’s 7 HW bindless slots (`a10`), keeps retained GPL/LTO NIR serialized to prevent Android OOM crashes (`a09`), and adds `tlou-ii.exe` SSBO emulation (`a24`) plus scoped `DEVICE_LOCAL`-only memory for native PC Vulkan/FSR2 apps (`a13`).
- **Verification on the Duo.** Both compiler builds passed **34/34** Gate G1 suites plus `emu_vk_bench` and `peanuts_vk_bench` with bit-identical render checksums and **zero GPU faults** ([parity log](profiles/parity-guard-v15.0.log)). Dedicated v15.0 feature (`8/8`) and silicon (`5/5` + `6/6`, including live `512×512` tiled sparse 2D bind/readback/sample/unbind) tests all passed, and two clean no-ccache Full-LTO builds produced byte-identical ZIPs.

### 14.9 vs 15.0 on the Duo (Vulkan workloads)

Median of five alternating runs per driver (`taskset 80`, screen off, disk shader cache disabled). All eight render and compute checksums matched identically. Real-game captures on 15.0 have not been recorded yet; see the [14.9 gameplay comparison](#1485-vs-149-on-the-duo) below for the carried-over Switch and 3DS routes.

| Workload | Unit | 14.9 | 15.0 | Change |
| --- | ---: | ---: | ---: | ---: |
| Switch 1080p docked (SW3) | fps ↑ | 100.5 | 100.9 | +0.40% |
| Switch 3K draws (SW2) | fps ↑ | 148.3 | 141.6 | -4.52% |
| Cold shader compilation (T1) | ms ↓ | 70.043 | 68.739 | -1.86% |
| 4K draws, CPU (T3) | ms ↓ | 0.634 | 0.613 | -3.31% |
| Peanuts MK8D frame (PN1) | ms ↓ | 70.637 | 70.692 | +0.08% |
| Peanuts encode, CPU (PN2) | ms ↓ | 1.673 | 1.703 | +1.79% |
| 3DS dual screen at 4× (N3DS2) | fps ↑ | 28.2 | 28.3 | +0.35% |
| 3DS 2K batches (N3DS3) | fps ↑ | 245.1 | 238.5 | -2.69% |
| MSAA 4× 1080p (MD1) | fps ↑ | 524.5 | 520.4 | -0.78% |
| Four-thread recording (AF2) | fps ↑ | 504.0 | 515.2 | +2.22% |
| BOTW recording, CPU (BOTW D) | ms ↓ | 0.646 | 0.633 | -2.01% |
| Large 6.31 MiB upload combined (124 samples) | ms ↓ | 2.029 | 2.019 | -0.49% |
| 4K dynamic `vkCmdSetVertexInputEXT` CPU (`a21`) | ms ↓ | 0.336 | **0.137** | **-59.2%** |
| 128×16 instanced GMEM tessellation (`a20`) | ms ↓ | 2.269 | **2.071** | **-8.7%** |
| 500× `VK_EXT_memory_budget` queries (`a01`) | ms ↓ | 5.80 | **0.03** | **-99.5%** |
| `ARMSX2` 100× IFPC idle submit burst (`a03`) | ms ↓ | 2.34 | **0.08** | **-96.6%** |

[Full 15.0 results, trade-offs and raw per-round CSV](benchmarks/15.0.md) · [All 114 patches](https://github.com/chendo24/turnip-adreno722-duo/blob/15.0/patches/README.md#active-patch-list-114-applied-patches-and-one-read-only-guard)

## What changed in 14.9 (carried over)

- **Graphics.** The shader compiler now verifies that both texture gradients are present before selecting a fixed mip level. Changing pipelines can also clear the previous rasterization order flags. These fixes apply across games.
- **CPU time.** The driver skips unchanged graphics state, calculates descriptor offsets once per pipeline layout and reuses large command buffers. It can hold up to 16 MiB of extra idle storage per Vulkan device. A separate shader change handles groups of threads reading the same value.
- **Stability.** Vulkan device setup handles allocation failures and releases resources on the error paths. Both compiler builds passed **34/34** hardware suites with matching render checksums. The game tests recorded **zero new GPU faults**.

### 14.8.5 vs 14.9 on the Duo

The five Switch routes produced similar average frame rates. In Link’s Awakening the number of dropped presentations rose from 29 to 57 per 1,800 frames in the first two short walks. In the [longer follow-up](https://github.com/chendo24/turnip-adreno722-duo/blob/14.9/benchmarks/14.9.md#android-presentation-timing-in-mabe-village) we counted 50 on 14.8.5 and 48 on 14.9 per 4,200 frames.

| Game and scene | 14.8.5 fps | 14.9 fps | 14.8.5 p95 | 14.9 p95 |
| --- | ---: | ---: | ---: | ---: |
| Super Mario Odyssey, two warm pans | 59.90 | 59.91 | 17.70 ms | 17.79 ms |
| Breath of the Wild, pond | 30.04 | 29.96 | 33.75 ms | 34.25 ms |
| Mario Kart 8 Deluxe, Sky-High Sundae | 59.94 | 59.91 | 17.49 ms | 17.51 ms |
| Link’s Awakening, two Mabe Village walks | 59.15 | 59.40 | 17.21 ms | 16.82 ms |
| Super Mario Bros. Wonder, first level | 59.95 | 59.90 | 16.73 ms | 16.75 ms |

Frame times show the average of the 95th percentile (p95) for each measurement window. Lower is better. We used Peanuts Native 0.2.2.1 with Background pipelines on. These were short tests. Camera positions and draw counts varied between runs.

In the [13 Vulkan benchmarks](https://github.com/chendo24/turnip-adreno722-duo/blob/14.9/benchmarks/14.9.md#previous-readme-workloads), CPU time for 4,000 draws fell from **0.668 to 0.648 ms**. Deferred rendering throughput fell **3.5%** in the full suite. The drop did not recur in [isolated repeats](https://github.com/chendo24/turnip-adreno722-duo/blob/14.9/benchmarks/14.9.md#deferred-rendering-follow-up), which varied widely.

**Standard Azahar.** In Professor Layton and the Miracle Mask at 3× resolution, the repeated warm run produced 59.79 and 59.81 Android display updates per second. Both had a 25.04 ms p95. These [display measurements](benchmarks/14.9.md#standard-azahar-212711-vanilla) count presentations, which can include repeats of the same game frame.

**Image checks.** No red flashes or green ice were flagged in 1,441 frames from two 14.9 camera sweeps in Super Mario Odyssey. The Crazy Cap emblem stayed gold in 598 checked frames. At the Oman Au shrine in Breath of the Wild, the water stayed visible and the foreground pillar remained in place in two loads and one descent.

The biggest measured gain was in a separate Vulkan test. Recording repeated **6.31 MiB** uploads took **0.86 ms** on 14.9 and **3.31 ms** on 14.8.5, a **74% reduction**. Including submission and waiting for the GPU, the median fell from **4.52 to 2.07 ms**. Games spend only part of each frame on this work.

[Full results, test conditions and raw measurements](benchmarks/14.9.md) · [All nine new patches](https://github.com/chendo24/turnip-adreno722-duo/blob/14.9/patches/README.md#active-patch-list-80-applied-patches-and-one-read-only-guard)

</details>

<details>
<summary><strong>14.8.5 and 14.8</strong> · Odyssey, shader preparation, game tests and earlier benchmarks</summary>

## Super Mario Odyssey on 14.8.5

We reproduced a player’s report in **Peanuts Native 0.2.2.1** with game version **1.4.1**. On the same Duo we replayed the same camera movements with both drivers. Background pipelines stayed on and the emulator settings stayed the same.

| Where to look | 14.8 | 14.8.5 |
| --- | --- | --- |
| Sand Kingdom, facing Tostarena at night | Red pools of light flicker across the sand. Some ice turns green. | The sand and ice keep their expected colours as the camera turns. |
| Crazy Cap, talking to the left clerk | The gold emblem on the hat turns black. | It stays gold throughout the 16-second recording. |
| Camera pans in Tostarena, range of run averages | 59.95–60.00 fps | 59.95–59.98 fps |

[Patch 93](patches/93-ir3-a722-fragment-stc.patch) changes when a small part of a fragment shader can run on Adreno 722. It applies to shaders that store constants during setup, regardless of the game. Other shaders keep their usual scheduling. No game profile, cache wipe or debug setting is needed.

[Video checks, timing and test method](benchmarks/14.8.5-odyssey.md) · [Release notes](release_notes/14.8.5.md)

## Improvements carried over from 14.8

The following comparisons are the original **14.7 vs 14.8** results. The 14.9 and 14.8.5 results are listed above.

- **Azahar and Azahar RF** — The GPU tracks which alpha values changed between framebuffer copies. Compatible copies touch smaller regions, and more render targets can stay compressed. In the 3D prologue of *Professor Layton and the Miracle Mask*, standard Azahar rose from **7–8 to 29–30 fps** at 3× resolution.
- **Breath of the Wild** — Vertex uniform uploads stay within the vectors requested by the shader. We recorded **zero new GPU read faults** around the pond at Oman Au on 14.8, down from more than 200 per pass on 14.7. A separate change keeps the foreground of the shrine elevator visible after the loading screen.
- **Shader preparation** — The driver reuses matching shader stages across pipelines. Peanuts Native can prepare more shaders in parallel before the first frame. Preparing the same shaders across five games took **61.2% less time**. Azahar can share large vertex programs across different lighting effects.
- **Rendering fixes** — Depth culling accounts for later stencil writes and fragment shaders that read attachments. Compatible sRGB and UNORM copies preserve the encoded color values. A compiler fix keeps values used only in shader branches.

The driver now waits for a coverage measurement before assuming a pass draws very few pixels. A change in the number of vertices can update the cost of tiling without discarding the measured coverage.

The second-screen priority fix and Sky-High Sundae skybox correction from previous releases are included. See the [patch index](patches/README.md) for the individual changes.

## Game tests

For newer sessions, see [15.4.1](benchmarks/15.4.1.md), [15.3](benchmarks/15.3.md) and [15.2.1 game measurements](benchmarks/15.2.1.md). See the [14.9 gameplay comparison](#1485-vs-149-on-the-duo) and the [14.8.5 Odyssey fix](#super-mario-odyssey-on-1485) above. The tables below compare 14.7 and 14.8.

### Switch shader preparation

**207.7 s → 80.6 s across five games.** The same set of shaders took **127.1 seconds less** to prepare on 14.8. The size of the gain depends on the game and how much work is already cached.

| Peanuts Native 0.2.1 | Pipeline keys | 14.7 | 14.8 | Time saved |
| --- | ---: | ---: | ---: | ---: |
| Mario Kart 8 Deluxe | 7,290 | 77.8 s | 27.4 s | 50.4 s (65%) |
| Breath of the Wild | 1,262 | 32.2 s | 13.3 s | 18.9 s (59%) |
| Link’s Awakening | 454 | 20.7 s | 6.8 s | 13.9 s (67%) |
| Super Mario Odyssey | 2,122 | 46.5 s | 19.9 s | 26.6 s (57%) |
| Super Mario Bros. Wonder | 849 | 30.5 s | 13.2 s | 17.3 s (57%) |
| **Five games** | **11,977** | **207.7 s** | **80.6 s** | **127.1 s (61.2%)** |

Each row adds the two preparation phases reported by Peanuts Native. A full launch also includes loading the game. With a populated cache the emulator may have much less to do.

<details>
<summary>How the shader comparison was run</summary>

One run per game and driver on the same Duo. Each run started with an empty driver pipeline cache, the Mesa disk cache disabled and the same two history files for that game. The emulator used four workers with Background pipelines enabled. The histories contained 11,977 pipeline keys and 3,347 shader programs. Each driver built 11,946 pipelines and skipped the same 31 stale Mario Kart entries. A separate cache name isolated the stock 14.7 library where needed. The library bytes were verified against the published ZIP.

[Per-phase times, counts and input hashes](benchmarks/14.8-shaders.csv)

</details>

### Professor Layton on 3DS

Standard Azahar went from **7–8 fps at 25–27% game speed** on 14.7 to **29–30 fps at 99–100%** on 14.8. Both runs used the same saved scene. Azahar RF also reached 29–30 fps with 14.8. These readings come from the overlay with the normal speed limit enabled. VSync was off in standard Azahar and on in RF for these capped runs.

| Prologue in Professor Layton and the Miracle Mask | 14.7 uncapped | 14.8 uncapped | Throughput |
| --- | ---: | ---: | ---: |
| Azahar 2127.1.1 | 7.45 fps | 47.81 fps | 6.42× |
| Azahar RF 333d9c782 | 61.24 fps | 127.78 fps | 2.09× |

For the uncapped comparison above, we timed the same 690 game frames at 3× internal resolution. Both apps used a 1920 × 1080 upper surface, a 1600 × 960 game image with integer scaling and a 1280 × 960 lower surface. Hardware shaders, duplicate-frame skipping and VSync were off. Values above 30 fps measure available processing speed. The game normally targets 30 fps. RF remains faster in this scene. Its bundled v53 driver reached 60.88 fps in the same uncapped test. [Timing data](benchmarks/14.8-layton.csv)

### Switch gameplay

| Game | Route | 14.7 | 14.8 | Runs per build |
| --- | --- | ---: | ---: | ---: |
| Link’s Awakening | Mabe Village | 57.3 fps | 57.3 fps | 2 |
| Super Mario Odyssey | Cascade Kingdom | 59.9 fps | 60.0 fps | 2 |
| Super Mario Bros. Wonder | Welcome to the Flower Kingdom | 60.0 fps | 60.0 fps | 2 |
| Mario Kart 8 Deluxe | Sky-High Sundae | 59.9 fps | 59.9 fps | 1 |

Across these routes the average frame rate changed little. The biggest gains in the Switch tests came before gameplay, while preparing shaders. The table uses existing pipeline histories and the same route sections with video capture off. [Individual runs, frame times and drops](benchmarks/14.8-gameplay.csv) give the average of each run’s five-second fps reports. Frame-time and drop figures use only complete presentation intervals within the route. The p95 column averages the reported 95th percentiles. The emulator reported Android thermal status 3 for both drivers across these gameplay samples. The CSV includes the sampled GPU clocks and load.

In the recorded Sky-High Sundae transition with track history, both versions showed the ice cream cone as soon as the track appeared. Neither skipped a draw during that transition. Later in the race Peanuts Native reported 9 dropped frames out of 1,500 on 14.8 and 0 out of 1,500 on 14.7. The 14.8 run requested three more pipelines and skipped 18 draws while waiting. A single race per driver gives too little data to establish a consistent difference.

### Breath of the Wild

At the Oman Au pond, the water stayed visible throughout a 31-second walk and swim on 14.8. The GPU reported **zero new read faults**. The counters rose by 212 and 210 between the first and last samples on two shorter 14.7 passes. The elevator’s front panel disappeared briefly on 14.7. It stayed visible in two indoor reloads and one descent from the entrance on 14.8. A separate 25-second run without video capture averaged 30.0 fps near the water, with no drops in the 600 frames covered by complete presentation reports.

<details>
<summary>GPU page faults during the pond test</summary>

| Driver | Time between samples | New read faults between samples | New read faults across the entire capture |
| --- | ---: | ---: | ---: |
| 14.7, pass 1 | 15.5 s | 212 | 213 |
| 14.7, pass 2 | 12.4 s | 210 | 230 |
| 14.8 | 30.4 s | 0 | 0 |

These are changes in the KGSL counters for the Peanuts game process. The entire capture includes the time immediately before the first sample and after the last. The two versions were tested on the same route for different lengths of time.

</details>

## Benchmarks

[14.9 vs 14.8.5](benchmarks/14.9.md#previous-readme-workloads) repeats the 13 primary Vulkan workloads and lists [the individual rounds](benchmarks/14.9-vs-14.8.5.csv). The [large upload test](benchmarks/14.9.md#large-vulkan-uploads) includes source and measurements. The historical tables below compare 14.7 with 14.8.

These are **Vulkan microbenchmarks** on one Retroid Pocket Duo. Both drivers ran the same test executables from the earlier README comparison. The table shows the median of five alternating runs per driver, with the screen off. The order reverses each round. The main suite uses `taskset 80` and the original frame counts. The game tests above time actual emulators.

A positive change means more fps or more time spent, depending on the unit. Small changes can fall within the run-to-run spread. [All five rounds and medians](benchmarks/14.8-vs-14.7.csv) include slower results too.

### Second-screen responsiveness

G7 simulates the second screen by running a UI workload on the system driver alongside a heavy Vulkan workload on Turnip. Higher UI fps is better. The 120 Hz test uses high queue priority and the 60 Hz test uses medium priority. The measurements describe what the UI can render under contention. Actual output can fall well below the requested refresh rate.

| G7 contention | 14.7 UI fps | 14.8 UI fps | Change | GPU busy on 14.8 |
| --- | ---: | ---: | ---: | ---: |
| Full saturation · 120 Hz | 93.4 | 93.5 | +0.1% | 98.7% |
| Full saturation · 60 Hz | 11.7 | 11.6 | -0.9% | 99.0% |
| Game-like load · 120 Hz | 51.9 | 51.8 | -0.2% | 98.8% |
| Game-like load · 60 Hz | 27.3 | 28.3 | +3.7% | 98.8% |

At full saturation with a 120 Hz target, the median UI submission took 10.70 ms on both drivers. See [UI timings per run](benchmarks/14.8-second-screen.csv) for p50, p90, p99 and the share of submissions that exceeded the frame budget. These times cover queue submission and waiting for the fence. They exclude input and display latency. The harness leaves percentiles blank for a run with fewer than 20 samples.

### Same workloads as 14.7

| Workload | Unit | 14.7 | 14.8 | Change |
| --- | ---: | ---: | ---: | ---: |
| Switch 1080p docked (SW3) | fps ↑ | 102.2 | 101.8 | -0.4% |
| Switch 3K draws (SW2) | fps ↑ | 142.9 | 142.5 | -0.3% |
| Cold shader compilation (T1) | ms ↓ | 120.360 | 74.054 | -38.5% |
| 4K draws, CPU (T3) | ms ↓ | 0.628 | 0.672 | +7.0% |
| 64 MiB SMMU/LLC (T5) | ms ↓ | 43.613 | 43.621 | 0.0% |
| Peanuts MK8D frame (PN1) | ms ↓ | 71.079 | 70.957 | -0.2% |
| Peanuts encode, CPU (PN2) | ms ↓ | 1.617 | 1.640 | +1.4% |
| 3DS dual screen at 4× (N3DS2) | fps ↑ | 28.3 | 28.4 | +0.4% |
| 3DS 2K batches (N3DS3) | fps ↑ | 223.2 | 221.8 | -0.6% |
| MSAA 4× 1080p (MD1) | fps ↑ | 526.2 | 521.9 | -0.8% |
| Deferred 1080p (MD2) | fps ↑ | 480.3 | 480.7 | +0.1% |
| Four-thread recording (AF2) | fps ↑ | 504.5 | 502.0 | -0.5% |
| BOTW recording, CPU (BOTW D) | ms ↓ | 0.608 | 0.597 | -1.8% |

**Cold shader compilation took 38.5% less time.** T1 finished faster in all five pairs. The 4,000-draw CPU test went the other way in every pair, from 0.628 to 0.672 ms (+0.044 ms, 7.0%). BOTW command recording took 1.8% less CPU time. All seven throughput medians changed by less than 1%. SW2 varied considerably from run to run. The five 14.7 results ranged from 136.8 to 162.0 fps and the 14.8 results from 132.5 to 152.8 fps.

The 14.7 column is a fresh baseline. The [original comparison with Qualcomm, 14.6 and seven community drivers](https://github.com/chendo24/turnip-adreno722-duo/blob/50cfe486240a8ab7fd06c7c9e023a46b960fddfc/README.md#benchmarks-synthetic-retroid-pocket-duo) remains available with its original conditions and sample counts. The 14.7 compiler profile included the T, SW, PN, N3DS and MD workloads. The 14.8 compiler profile uses captures from games in Azahar, Azahar RF and Peanuts Native.

<details>
<summary>High-resolution render passes and compiler profile tests</summary>

The autotuner test uses the same five render passes as the previous ledger. Both drivers ran these passes without a disk shader cache because the shell cache directory was read-only. Times are medians across five runs. Each run skips the first 40 frames and measures the next 80. A spike is a frame longer than 1.5 times the median for that run. Each spike count is the median of five counts.

| Render pass | 14.7 median | 14.8 median | 14.7 p95 | 14.8 p95 | Spikes, 14.7 → 14.8 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `1080p_mrt4_rp_qs035` | 2.08 ms | 2.09 ms | 2.17 ms | 2.17 ms | 0 → 0 |
| `1080p_mrt4_dyn_qs035` | 2.08 ms | 2.10 ms | 2.18 ms | 2.17 ms | 0 → 0 |
| `1440p_mrt4_rp_qs035` | 3.13 ms | 3.15 ms | 3.22 ms | 3.27 ms | 0 → 0 |
| `4k_mrt1_rp_qs025` | 3.46 ms | 3.47 ms | 3.52 ms | 3.56 ms | 0 → 0 |
| `1440p_geom_rp` | 0.70 ms | 0.69 ms | 1.13 ms | 1.16 ms | 16 → 32 |

The 1440p geometry test had more spikes on 14.8. In [20 additional alternating runs per driver](benchmarks/14.8-geometry-repeat.csv) with the disk cache explicitly disabled, 538 of 1,600 frames on 14.8 crossed the relative threshold, compared with 325 on 14.7. The lower median on 14.8 also lowers the threshold. In absolute time the median of the per-run p95 values rose from 1.13 to 1.14 ms.

Each profile-guided optimization (PGO) test compares a driver with a separate build of the same version compiled without its profile. Negative numbers mean less CPU or frame time. These isolated runs use a separate sequence from the complete suite. [PGO samples](benchmarks/14.8-pgo.csv)

| Workload | 14.7 with PGO vs without | 14.8 with PGO vs without |
| --- | ---: | ---: |
| BOTW C record | -25.0% | -21.1% |
| BOTW D record | -11.7% | -14.3% |
| BOTW D submit CPU | -5.0% | -10.2% |
| BOTW D total | -0.8% | -1.0% |

Both [14.7](profiles/parity-guard-v14.7.log) and [14.8](profiles/parity-guard-v14.8.log) passed the S1 through S4 hardware checks. [S12 and S12-FDM](benchmarks/14.8-constant-limit.md) needed a different pattern of reads to reach the original 512-vector boundary on 14.8.

</details>

<details>
<summary>Previous results with Qualcomm and community drivers</summary>

These are the original 14.7 tables. They preserve the comparison with 14.6, Qualcomm and the seven community builds. The new 14.8 comparison above uses a fresh 14.7 baseline. For the original measurements, the three main columns used five rounds. Each community build ran once. Different sample counts and test dates limit direct comparisons.

| Contention Mode | `v14.6` UI FPS | **`v14.7` UI FPS** | Qualcomm OEM (`1.3.284`) |
| :--- | :---: | :---: | :---: |
| **Full Saturation · 120 Hz UI** | `0.2 FPS` *(starved)* | **`93.4 FPS`** | `91.2 FPS` |
| **Full Saturation · 60 Hz UI** | `0.2 FPS` *(starved)* | **`11.0 FPS`** *(2/10 rounds ~6 FPS)* | `10.6 FPS` |
| **Realistic Load · 120 Hz UI** | `0.2 FPS` *(starved)* | **`49.4 FPS`** | `46.9 FPS` |
| **Realistic Load · 60 Hz UI** | `0.2 FPS` *(starved)* | **`25.8 FPS`** | `26.9 FPS` |

| Synthetic Workload | **`v14.7`** *(5-rd)* | `v14.6` *(5-rd)* | Qualcomm OEM *(5-rd)* | `faux123` v1.3.1 | `StevenMXZ` R4-patch | `Banner` 1215-r2 (710) | `MrPurple` T31v2 | `Vauzi` v4.8-unif | `sherft` v5.1 | `whitebelyash` V32 |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **Switch 1080p Docked (`SW3`, ↑)** | **101.8** | 102.3 | 99.9 | 82.7 | 90.9 | 88.2 | 65.3 | 37.7 | 37.6 | 37.4 |
| **Switch 3K Draws (`SW2`, ↑)** | **147.7** | 152.3 | 105.9 | 106.7 | 66.3 | 64.7 | 44.9 | 83.7 | 82.1 | 79.2 |
| **Cold Shaders (`T1`, ms ↓)** | **121.1** | 122.3 | 241.9 | 177.6 | 184.8 | 186.1 | 184.0 | 187.6 | 185.4 | 178.6 |
| **4K Draws CPU (`T3 CPU`, ms ↓)** | **0.64** | 0.63 | 1.15 | 1.85 | 1.87 | 1.87 | 2.64 | 1.78 | 2.39 | 2.43 |
| **64 MiB SMMU/LLC (`T5`, ms ↓)** | **44.6** | 44.6 | 145.9 | 146.2 | 146.1 | 146.2 | 146.0 | 146.5 | 146.4 | 146.4 |
| **Peanuts MK8D (`PN1`, ms ↓)** | **71.2** | 70.9 | 105.1¹ | 101.5 | 91.2 | 87.5 | 223.7 | 105.2 | 105.5 | 110.5 |
| **Peanuts Enc CPU (`PN2`, ms ↓)** | **1.63** | 1.60 | 6.60¹ | 1.73 | 2.28 | 2.37 | 2.73 | 2.21 | 2.42 | 2.45 |
| **3DS Dual-Screen 4× (`N3DS2`, ↑)** | **28.2** | 28.3 | 28.3 | 21.9 | 18.1 | 18.2 | 21.9 | 16.4 | 16.5 | 16.5 |
| **3DS 2K Batches (`N3DS3`, ↑)** | **222.4** | 224.3 | 144.0 | 171.8 | 109.6 | 115.8 | 88.8 | 111.3 | 108.5 | 121.6 |
| **MSAA 4× 1080p (`MD1`, ↑)** | **516.8** | 532.3 | 511.1 | 359.5 | 417.7 | 455.3 | 380.4 | 27.8 | 28.1 | 28.0 |
| **Deferred 1080p (`MD2`, ↑)** | **484.7** | 481.4 | 506.2 | 63.7 | 334.4 | 342.8 | 319.0 | 62.0 | 63.1 | 62.0 |
| **4-Thread Record (`AF2`, ↑, *held-out*)** | **507.2** | 507.1 | 419.2 | 415.7 | 447.4 | 436.4 | 431.6 | 440.8 | 453.3 | 438.5 |
| **BOTW Record CPU (`BOTW D`, ms ↓, *held-out*)** | **0.62** | 0.60 | *n/a*² | 1.22 | 1.52 | 1.50 | 2.25 | 1.18 | 1.25 | 2.36 |

¹ The Qualcomm driver used a fallback path for PN1 and PN2 because placed memory and graphics pipeline libraries were unavailable. ² The BOTW recording test requires the Turnip HMI symbol.

</details>

</details>

## Visual Fix (Mario Kart 8 Deluxe — Sky-High Sundae)

These older screenshots show the far-plane depth fix. For the separate issue with scenery details at the start of the demo, see [current observations](benchmarks/15.2.1.md#mario-kart-8-deluxe-opening-demo).

| Before (`v14.3` — far-plane 1-ULP depth loss) | After (`v14.5+` / `v14.7` — Patch 43 fix) |
| :---: | :---: |
| ![Sky-High Sundae before fix on Turnip Duo v14.3](assets/screenshots/mk8d-sky-high-sundae-before-v14.3.jpg) | ![Sky-High Sundae after fix on Turnip Duo v14.5](assets/screenshots/mk8d-sky-high-sundae-after-v14.5.jpg) |
| *Flickering salmon-pink skybox triangles* | *Clean blue sky* |

---

## Recommended Retroid Pocket Duo Settings

* **Performance Mode:** **`Performance`** for Switch emulation (`Standard` is fine for lighter systems).
* **Smart Fan Curve** (`20%` hardware minimum; set **`Thermal zone reference` → `GPU`**, then tap **Save**):

| Temp | Recommended (Switch) | Quiet All-Round | Stock Default |
| :---: | :---: | :---: | :---: |
| **`25 °C`** | **20%** | 20% | 20% |
| **`45 °C`** | **20%** | 20% | 20% |
| **`65 °C`** | **55%** | 35–40% | 45% |
| **`85 °C`** | **95–100%** | 80–85% | 70% |
| **`105 °C`** | **100%** | 100% | 100% |

* **Peanuts Native** — Driver **`Turnip Duo v15.4.1`**, default memory mode (no `TU_DEBUG` override), **`Upscaler: SGSR1`**, **`Background pipelines: On`**.
* **Eden / Citron / Sudachi:** Graphics Accuracy `Normal`, VSync `Mailbox` / `FIFO Relaxed`, Filter `Bilinear`.
* **Azahar** — Select the Vulkan renderer to use a custom driver. The resolution and emulator version can affect game speed.

---

## Technical Reference

<details>
<summary><strong>Target Hardware & Adreno 722 Ground Truth</strong> — click to expand</summary>

| Parameter | Verified Duo Value |
| :--- | :--- |
| **Device / OS** | Retroid Pocket Duo · Android 16 (API 36, `16 KB` `PT_LOAD` page alignment) |
| **SoC / CPU** | Qualcomm Dragonwing Q7790 (`CQ7790S`) — 1× + 4× Cortex-A720 + 3× Cortex-A520 (`armv8.6-a+dotprod+fp16`, no SVE) |
| **GPU / Chip ID** | Qualcomm Adreno (TM) 722 · `0x43020100` (`gpurev 0x00071100`) |
| **GMEM / Bank Bit / Shared Mem** | `1 MiB` on-chip GMEM · `highest_bank_bit = 15` · `32 KiB` compute shared memory |
| **CCU / Prefetches / UBWC** | `num_ccu = 2` (`32×16` tile align, `has_bv = False` per MR `!47662`) · prefetches `fs=4, non_fs=8, bin_vs=16` · `has_subpass_fence = false` · UBWC `4.0` (`32 B` min) |
| **Magic Regs & `forcecb`** | 38 `a722_raw_magic_regs` (37 inherited from `sherft2607` + `RB_RBP_CNTL = 0x0`); `TU_DEBUG=forcecb` stays OFF (`has_bv = False` on Adreno 722) |

</details>

<details>
<summary><strong>Release History (`v10.0` → `v15.4.1`)</strong> — click to expand</summary>

| Version | Highlights | Notes |
| :---: | :--- | :--- |
| **[v15.4.1](release_notes/15.4.1.md)** | Echoes of Wisdom opening escape fix on Adreno 722 and improved driver identification in crash reports. | [15.4.1 tests](benchmarks/15.4.1.md) |
| **[v15.4](release_notes/15.4.md)** | Adreno 722 subgroup shuffle/broadcast helper-lane fix, MR `!47662` `32×16` tile align + `has_bv = False`, `nxnative` queried-pass hardening (`e19`), MR `!47740` `-76%` pipeline RAM, MR `!47741` 4 GiB IB rollover + sparse leak, `VK_KHR_maintenance10` (`!46726`), lock-free shader uploads (`!47572`), Scudo VMA cuts (`!47665` + slab + preview cap), compiler/timeline fixes, ARMSX2/Dolphin feedback & scoped autotuner, WatermelonDS `TILE6_3` + 2nd queue + parallel compile queue, and refreshed `pgo_v154.profdata`. | [15.4 tests](benchmarks/15.4.md) |
| **[v15.3](release_notes/15.3.md)** | Cheaper visibility queries and render pass ends, and rendering corrections from Mesa, other Turnip projects and a review of this driver. | [15.3 tests](benchmarks/15.3.md) |
| **[v15.2.1](release_notes/15.2.1.md)** | BOTW at the temple, GPU waits, memory accounting and crash reports. | [15.2.1 tests](benchmarks/15.2.1.md) |
| **[v15.1](release_notes/15.1.md)** | Scoped `a06` feedback-loop flush to `PCSX2`/`ARMSX2`, restored all-`HOST_VISIBLE` UMA default (`b01`), exact 13-bit static-to-dynamic draw-state mask (`b02`), inline `tu_cs` sub-stream/alloc + `vk_format_to_pipe_format` (`b03`), NEON single-load push-descriptor compare-and-copy (`b04`), NIR/IR3 compiler hotspot trims (`b05`), and balanced Full-LTO `pgo_v151.profdata`. | [15.1 tests](benchmarks/15.1.md) |
| **[v15.0](release_notes/15.0.md)** | Tiled A722 `sparseResidencyImage2D` (MR `!47454`), upstream `a7xx_gen1` fixes (MRs `!45752`, `!47042`), A7xx GMEM tessellation (`!46729`), A7xx `mad32.u16`/`addh.u32`/`cat.u16` (`!47224`), NIR/Vulkan/Turnip correctness & compile speedups (`a14`–`a34`), `VK_EXT_external_memory_host` (Scudo TBI), `VK_EXT_depth_bias_control`/`unrestricted`, `>7` descriptor sets, serialized LTO NIR, opt-in PS2 threaded KGSL submit + sync hardening, PS3 2nd queue, `MemAvailable` cache, UE5/Winlator compat. | [15.0 tests](benchmarks/15.0.md) |
| **[v14.9](release_notes/14.9.md)** | Reduces CPU work when switching pipelines and recording large uploads. Corrects texture gradients and Vulkan resource handling. | [14.9 tests](benchmarks/14.9.md) |
| **[v14.8.5](release_notes/14.8.5.md)** | Corrects flickering light, green ice and the black Crazy Cap logo in Super Mario Odyssey on Adreno 722 | [14.8.5.md](release_notes/14.8.5.md) |
| **[v14.8](release_notes/14.8.md)** | BOTW water and shrine rendering, Azahar framebuffer copies, shader reuse, parallel shader preparation and a new game-based compiler profile | [14.8.md](release_notes/14.8.md) |
| **[v14.7](release_notes/14.7.md)** | Second-screen priority fix, A7xx preemption & `0x88f0`/`0x88db` resets, autotuner oscillation/1440p/4K/geometry fixes, zero-init BO + cache UUID/wipe/EACCES + WSI bounds/NV21/P010 + release-fence + `tu6_emit_vpc` UB fix & parity guard | [14.7.md](release_notes/14.7.md) |
| **[v14.6](release_notes/14.6.md)** | Per-draw read-only stencil LRZ (Patch 48), skip unneeded `safe_const_variant` (Patch 49), static-state ping-pong & push-template dedup (Patch 50) *(historical)* | [14.6.md](release_notes/14.6.md) |
| **[v14.5](release_notes/14.5.md)** | Lazy sparse-aliasing L2 barriers (Patch 46), dynamic-RP GMEM cache & KGSL submit pool (Patch 47) *(historical)* | [14.5.md](release_notes/14.5.md) |
| **[v14.4](release_notes/14.4.md)** | Sky-High Sundae far-plane clamp (Patch 43), fast GPL cache probes (Patch 44), shared-mmap multipart disk cache (Patch 45) *(historical)* | [14.4.md](release_notes/14.4.md) |
| **[v14.0–v14.3](release_notes/14.3.md)** | Native A7xx trig/`mulhi`, MK8D shader fixes, BO recycling, dynamic tiling cache *(historical)* | [14.3](release_notes/14.3.md) · [14.2](release_notes/14.2.md) · [14.1](release_notes/14.1.md) · [14.0](release_notes/v14.0.md) |
| **[v10.0–v13.0](release_notes/v13.0.md)** | Small-GMEM autotuner, 2 MiB SMMU superpages + LLC, Full LTO, `libzstd` disk shader cache *(historical; v12.0 introduced `TU_KGSL_PRIORITY=2`, reverted in v14.7)* | [13.0](release_notes/v13.0.md) · [12.1](release_notes/v12.1.md) · [12.0](release_notes/v12.0.md) · [11.0](release_notes/v11.0.md) · [10.0](release_notes/v10.0.md) |

</details>

<details>
<summary><strong>Release verification and source build</strong></summary>

The [build defaults](release-defaults.env) pin Mesa `dbfb907dbf0dcc32f49434c7d4d1ba81876ad280`, Android NDK r29 and the [Duo compiler profile](profiles/pgo_v1541.profdata) for 15.4.1. The release uses full LTO and static libzstd 1.5.7. See the [build details](benchmarks/15.4.1.md#reproduction-and-build-details) and [patch list](patches/README.md).

```bash
BUILD_VERSION=15.4.1 PATCH_ONLY=1 bash turnip_builder.sh
BUILD_VERSION=15.4.1 bash turnip_builder.sh
```

The installer is `out/Turnip-Duo-v15.4.1.zip`. Two independent builds produced identical libraries and ZIPs. See the [hardware test log](profiles/parity-guard-v15.4.1.log) for the comparison with the alternate compiler settings.

| Component | SHA-256 |
|---|---|
| Turnip-Duo-v15.4.1.zip | `3e0425fc2b586a34f893441de07118288e7d2e7bfd20d9870329e692464193e2` |
| libvulkan_freedreno.so | `47b57c664f60114047bbb10d2ed4afb1e956d3d4f2c6e5c2c1738ddd4e48faf3` |
| Alternate library built with -fno-strict-aliasing | `d9947d4df54efe48a8017b224b32b7e882f5a362bebf904af88b315e7fd891e7` |
| pgo_v1541.profdata | `6b3b1b9f1c1b0aae5644435227478861c7b158916fd490807e816b95d9916cf9` |
| Patch set | `e03c6e017839b2d381b4fca32484e10159c2af39fa8d63b9022c5bf65a915082` |

For everyday use, leave the memory mode on automatic. Forcing GMEM caused a GPU timeout during a 14.7 diagnostic run of Breath of the Wild. The 14.8, 14.8.5 and 14.9 game results above use automatic memory selection.

The [release workflow](.github/workflows/turnip_builder.yml) checks the expected driver, patch and PGO hashes and the two compiler builds in the parity log. The [14.7 technical reference](https://github.com/chendo24/turnip-adreno722-duo/blob/50cfe486240a8ab7fd06c7c9e023a46b960fddfc/README.md#technical-reference) lists the earlier runtime switches.

</details>

---


## Credits & Licenses

* **15.4.1 contributions** — Driver workaround, [regression tests and measurements](benchmarks/15.4.1.md) by `chendo24` with OpenAI Codex.
* **15.4 contributions** — Emulator audit, patches `e01`–`e19`, updated `56`/`57`, standalone v15.4 hardware verification suite, refreshed `pgo_v154.profdata`, and Duo A/B testing by `chendo24` with Antigravity. [Upstream Mesa, `bmdhacks`, Peanuts Native, and `Alliance-Sky`](benchmarks/15.4.md#sources) for the original fixes and analyses behind the backports.
* **15.3 contributions** — Driver changes, device tests and measurements by `chendo24` with **Claude** (Claude Code). [Mesa, `bmdhacks` and the Armada project](benchmarks/15.3.md#sources) for the original work behind five of the ten patches.
* **15.2.1 contributions** — Driver changes, log tools and testing on the Retroid Pocket Duo by `chendo24` with OpenAI Codex. [Test data and methods](benchmarks/15.2.1.md)
* **15.1 contributions** — Patches `b01`–`b05`, Full-LTO PGO refresh, and Duo verification by `chendo24` with **Gemini Neon**.
* **15.0 contributions** — [Upstream Mesa & Igalia (`Danylo Piliaiev`, `Emma Anholt`, `Daniel Schürmann`, `Karmjit Mahil`, `rusmitkov`, `Ali Milhim`, `Iván Briano`, `Samuel Pitoiset`, `Timur Kristóf`, `Georg Lehmann`, `utzcoz`, `sergeymetallic`), Brian Degenhardt (`bmdhacks`), Droid-Deck (`K11MCH1`, `xlulx`, `maxjivi05`), `rickamaral94`, `whitebelyash`, `joonhoekim`, and `The412Banner`](benchmarks/15.0.md#source-and-verification); integrated, tuned, and verified on Adreno 722 by `chendo24` with **Gemini Neon**.
* **14.9 contributions** — [Mesa, bmdhacks and Droid-Deck](benchmarks/14.9.md#source-and-verification) for the original work behind the 14.9 patches.
* **v14.8 through v14.9** — Maintained by `chendo24` with OpenAI Codex. The linked backports retain their upstream authorship.
* **Mesa Freedreno Project:** Mesa graphics development team (MIT License).
* **Base Patch Set:** `vauzi` (`sw` branch) and `WinNative-Emu` (IMapper5 / UBWC swapchain).
* **Adreno 722 Hardware Profiling, Patch 56 Magic Regs & Earlier Duo Releases:** `sherft2607`.
* **v8–v14.7 Maintainer, Patches 20–61 (excluding Patch 56), PGO Toolchain & Device Testing:** `chendo24` with **Gemini Neon**.
* **v14.7 Independent Code/Binary Audits & On-Device Benchmark Re-Check:** **Claude Mythos 5.2** (7 audit rounds + 5-round on-device re-verification).
* See [LICENSE](LICENSE) for full repository and third-party license notices.
