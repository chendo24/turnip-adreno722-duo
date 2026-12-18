# Turnip Duo v15.1

**Vulkan driver for the Retroid Pocket Duo · Adreno 722 · Android 16**

[**Download Turnip-Duo-v15.1.zip**](https://github.com/chendo24/turnip-adreno722-duo/releases/download/15.1/Turnip-Duo-v15.1.zip) · [Release notes](release_notes/15.1.md) · [15.1 tests](benchmarks/15.1.md) · [Game tests](#1485-vs-149-on-the-duo) · [Benchmarks](#benchmarks) · [Known limits](#known-limits) · [Build from source](#technical-reference)

Turnip Duo is an unofficial build of Mesa’s open-source Vulkan driver for the Retroid Pocket Duo. **15.1 keeps all 114 patches from 15.0 untouched and adds five targeted CPU/driver patches (`b01`–`b05`) plus a balanced Full-LTO PGO refresh (`pgo_v151.profdata`).** It focuses on reducing CPU draw-recording and command-buffer overhead, scoping the `a06` feedback-loop flush to PS2 (`PCSX2`/`ARMSX2`), restoring the safe all-`HOST_VISIBLE` UMA memory default for all emulators (including Cemu), and replacing `a14`'s broad state invalidation with an exact 13-bit mask. All [15.0](release_notes/15.0.md), [14.9](release_notes/14.9.md), [14.8.5](release_notes/14.8.5.md), and [14.8](release_notes/14.8.md) fixes remain intact.

## Download & Install

1. Download the [15.1 driver ZIP](https://github.com/chendo24/turnip-adreno722-duo/releases/download/15.1/Turnip-Duo-v15.1.zip). Leave it zipped.
2. Open the GPU driver manager in an emulator with AdrenoTools support. Import the file and select **Turnip Duo v15.1**. Check any per-game driver selection.
3. Restart the game. The first launch may need to prepare shaders. Your saves and existing shader caches can stay in place.

No root access or custom driver properties are needed. To roll back, select your old driver or install [Turnip Duo v15.0](https://github.com/chendo24/turnip-adreno722-duo/releases/tag/15.0) or [v14.9](https://github.com/chendo24/turnip-adreno722-duo/releases/tag/14.9) and restart the game.

| Build | Details |
| --- | --- |
| Driver | Mesa 27.0.0-devel · Vulkan 1.4.370 · arm64-v8a · 169 device extensions |
| Package | AdrenoTools · Android API 30 minimum · 16 KB aligned · tested on Android 16 |
| ZIP SHA-256 | `801a40719591f05021e2446f4035892162382e70e28cab591c20411f4cdd8f8b` |

## What changed in 15.1

- **Scoped feedback-loop flush & safe UMA default (`b01`).** Scopes `a06`'s A7xx CCU/UCHE/WFI flush behind driconf `tu_feedback_loop_flush` (default `false`, enabled for `^(PCSX2|ARMSX2)`, override `TU_FEEDBACK_LOOP_FLUSH=0|1`), cutting 400-draw feedback-loop time by ~`9.5%` for non-PCSX2 apps. Restores `a13`'s `tu_expose_device_local_only_memory_type` default to `false` with upstream `Red Dead Redemption 2` opt-in so all emulators keep all-`HOST_VISIBLE` UMA memory types.
- **Selective static-to-dynamic draw-state mask (`b02`).** Replaces `a14`'s full `BITSET_SET_RANGE` invalidation with an exact 13-bit `left_static_draw_states` mask (including `TU_DYNAMIC_STATE_BLEND_CONSTANTS`).
- **Command-buffer, descriptor & format hot paths (`b03`–`b04`).** Caches `cur_bo`/`cur_bo_map`/`cur_bo_iova` on `struct tu_cs` with inline `tu_cs_begin_sub_stream`, `tu_cs_end_draw_state`, and `tu_cs_alloc` fast paths; inlines `vk_format_to_pipe_format`; uses single-load AArch64 NEON 64B/16B compare-and-copy for unchanged push descriptors and skips redundant UBO tail-pad zeroing.
- **Compiler hotspots & Full-LTO PGO (`b05`, `pgo_v151.profdata`).** Latches `may_have_derefs = false` in `ir3_optimize_loop`, adds a single-lane fast path in `regmask_get()`, and clears only dirty `pass_flags`. Refreshes the profile using 14 fresh Full-LTO on-device captures merged with 14.9's 21 real-game captures (PGO hash-mismatch warnings `232 → 69 → 16`).
- **Verification on the Duo.** Two clean `CCACHE_DISABLE=1` Full-LTO builds were byte-identical. Both strict and `-fno-strict-aliasing` builds passed **34/34** Gate G1 suites plus `emu_vk_bench` and `peanuts_vk_bench` with bit-identical render checksums and **zero GPU faults** ([parity log](profiles/parity-guard-v15.1.log)). All `test_v151_fixes`, `r2`, `r3`, `c7`, `botw`, and `S1`–`S4` checks passed (`test_v15_features` 7/8 with only the expected `[a13]` harness name mismatch).

### 14.9 vs 15.0 vs 15.1 on the Duo (Vulkan workloads)

Median of five interleaved runs per driver (`taskset 80`, screen off, disk shader cache disabled, median GPU clock `1150 MHz`). All 13 render/compute checksums matched bit-for-bit. These are synthetic microbenchmarks (with PGO training overlap noted in [benchmarks/15.1.md](benchmarks/15.1.md)); live real-game captures on 15.1 are pending.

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

[Full 15.1 results, competitor tables, rejected experiments and raw CSV](benchmarks/15.1.md) · [All 119 patches](patches/README.md#active-patch-list-119-applied-patches-and-one-read-only-guard)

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

[Full 15.0 results, trade-offs and raw per-round CSV](benchmarks/15.0.md) · [All 114 patches](patches/README.md#active-patch-list-114-applied-patches-and-one-read-only-guard)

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

[Full results, test conditions and raw measurements](benchmarks/14.9.md) · [All nine new patches](patches/README.md#active-patch-list-80-applied-patches-and-one-read-only-guard)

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

See the [14.9 gameplay comparison](#1485-vs-149-on-the-duo) and the [14.8.5 Odyssey fix](#super-mario-odyssey-on-1485) above. The tables below compare 14.7 and 14.8.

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

## Known limits

- **15.1** — Standalone Vulkan microbenchmarks, `test_v151_fixes`, carried-over feature/silicon suites, and the `34/34` dual-build hardware gate ran on one Retroid Pocket Duo with zero GPU faults; live in-game captures on 15.1 are pending owner testing. Benchmark suites overlap with `pgo_v151.profdata`'s 14 synthetic captures. `MD2` (deferred 1080p) varied widely across runs (`333.6–383.1 fps` in the 5-round run vs `411.7`/`428.3 fps` in separate 3-round runs). In the 3-round competitor comparison, `v14.9–v15.1` ran at `1150 MHz` median while several other drivers ran at `1075–1112 MHz`, so raw gaps include clock and render-mode differences. [15.1 results, competitor tables and rejected experiments](benchmarks/15.1.md)
- **15.0** — Standalone Vulkan benchmarks, feature tests (`8/8`), and the full `34/34` dual-build hardware gate ran on one Retroid Pocket Duo with zero GPU faults; live in-game captures on 15.0 are pending owner testing. `T3` (4,000-draw CPU recording) was `0.037 ms` slower (`+5.99%`) due to descriptor-slot indirection (`a10`) and feedback-loop checks (`a06`), while `BOTW D` and `PN2` improved slightly. Threaded KGSL submission (`a03`) is scoped to `PCSX2`/`ARMSX2` because global threaded submit regressed multi-submit Switch/3DS workloads on Adreno 722 (`TU_THREADED_SUBMIT=0|1` overrides it at runtime). [15.0 results and limits](benchmarks/15.0.md)
- **14.9** — We tested specific scenes on one Duo. In Link’s Awakening we recorded more dropped presentations in the initial short runs. See the [display comparison](benchmarks/14.9.md#android-presentation-timing-in-mabe-village). Both Mario Kart title demos and both Sky-High Sundae starts looked complete. New tracks can still show incomplete scenery during background shader preparation. One earlier Layton capture showed a 609 ms gap in display timestamps that did not recur. [Timing details and limits](benchmarks/14.9.md)

- **Mario Kart 8 Deluxe** — With Background pipelines on in Peanuts Native 0.2.1, the title demo or a new track can briefly show incomplete scenery. On Sky-High Sundae, median preparation fell from 7.4 to 4.2 s, and the large ice cream cone appeared 0.18 s after the fade instead of 0.40 s. The first texture-heavy frame took **423 ms on 14.8 vs 351 ms on 14.7** (three first visits per version). The game still skipped draws while waiting for shaders. The earlier skybox fix addresses a separate depth issue. [Three first visits per driver](benchmarks/14.8-sky-high.csv)
- **Luigi’s Mansion 2** — With hardware shaders off at 3×, walking outside Gloomy Manor remained slow. Standard Azahar ran at a median of 6 fps and 11% game speed. Azahar RF reached 14 fps and 23% through the game menu. Loading a temporary RF save state froze the scene on both 14.8 and RF’s bundled v53. We excluded the frozen runs from speed comparisons.
- **Scope** — These results cover specific scenes on one Android 16 Duo. Other games, devices and emulator versions can behave differently. If you contact the maintainer, include the game, emulator version and steps to reproduce. Please keep reports about this unofficial build out of upstream Mesa.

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

## Visual Fix (Mario Kart 8 Deluxe — Sky-High Sundae)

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

* **Peanuts Native** — Driver **`Turnip Duo v15.1`**, default memory mode (no `TU_DEBUG` override), **`Upscaler: SGSR1`**, **`Background pipelines: On`**.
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
| **CCU / Prefetches / UBWC** | `num_ccu = 2` (`64×16` tile align) · prefetches `fs=4, non_fs=8, bin_vs=16` · `has_subpass_fence = false` · UBWC `4.0` (`32 B` min) |
| **Magic Regs & `forcecb`** | 37 `a722_raw_magic_regs` (inherited from `sherft2607`, no vendor blob dump archived); `TU_DEBUG=forcecb` stays OFF (reproduced stale LRZ on Moving-Z and unsupported by Patch 33 preemption fix) |

</details>

<details>
<summary><strong>Release History (`v10.0` → `v15.1`)</strong> — click to expand</summary>

| Version | Highlights | Notes |
| :---: | :--- | :--- |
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

The [build defaults](release-defaults.env) pin Mesa `dbfb907dbf0dcc32f49434c7d4d1ba81876ad280`, Android NDK r29 and the [Duo compiler profile](profiles/pgo_v151.profdata). The Android package uses full LTO and static libzstd 1.5.7. The profile retains 4,369 unchanged records (+ 40 base-only) from 14.9 (21 real-game captures) and updates 263 changed functions plus 84 new functions using [14 fresh Full-LTO on-device captures](benchmarks/15.1.md#compiler-profile). The [patch directory](patches/README.md) contains 119 applied changes and one hardware check.

```bash
# Check that the patches apply to the pinned source
BUILD_VERSION=15.1 PATCH_ONLY=1 bash turnip_builder.sh

# Build the Android package
BUILD_VERSION=15.1 bash turnip_builder.sh
```

The output is `out/Turnip-Duo-v15.1.zip`. Two clean builds with the compiler cache disabled produced identical `libvulkan_freedreno.so` and ZIP files. The [hardware test log](profiles/parity-guard-v15.1.log) compares the release with a separate build using `-fno-strict-aliasing`. Both passed 34 of 34 Gate G1 suites plus `emu_vk_bench` and `peanuts_vk_bench` with bit-identical render checksums and zero GPU faults.

| Component | SHA-256 |
| --- | --- |
| `Turnip-Duo-v15.1.zip` | `801a40719591f05021e2446f4035892162382e70e28cab591c20411f4cdd8f8b` |
| `libvulkan_freedreno.so` | `8316062984432938df6ccb997eba1fca56e1f25dcb2f3ae0a3cf35ce0ad5e8d7` |
| `libvulkan_freedreno.so` (`-fno-strict-aliasing`) | `8d471326f8b9e12b79860c282521e4a70ffd7a75f0888196da0c9aa383c1e389` |
| PGO data (`pgo_v151.profdata`) | `249c93384e26caa4b7ee17620898ebbe22acd1470db5394693c3f5abfa68e944` |
| Patch set | `41f9f8c0e9a53420a389bbbf8d1becf1aac616174904c603a3aa69e4af71ba76` |

For everyday use, leave the memory mode on automatic. Forcing GMEM caused a GPU timeout during a 14.7 diagnostic run of Breath of the Wild. The 14.8, 14.8.5 and 14.9 game results above use automatic memory selection.

The [release workflow](.github/workflows/turnip_builder.yml) checks the expected driver, patch and PGO hashes and the two compiler builds in the parity log. The [14.7 technical reference](https://github.com/chendo24/turnip-adreno722-duo/blob/50cfe486240a8ab7fd06c7c9e023a46b960fddfc/README.md#technical-reference) lists the earlier runtime switches.

</details>

---


## Credits & Licenses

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
