# patches

Optional patches applied on top of upstream Mesa by `turnip_builder.sh`.
If this folder has no patch files, the build is plain upstream Mesa.

## What gets applied

Files directly in this folder, sorted by name, applied to every build:

| Extension | How it is applied |
|---|---|
| `.patch`, `.diff` | `git apply` (strict zero-fuzz by default; `ALLOW_FUZZ=1` permits `patch -p1` fallback) |
| `.py` | `python3 <file>`, run from the Mesa source root |
| `.sh` | `bash <file>`, run from the Mesa source root |

Anything else is ignored: this README, sub folders (except `variants/`, `glibc/` and `zink/`),
and files with other extensions. To turn a patch off without deleting it,
rename it, for example `foo.py` to `foo.py.off`.

Use a number prefix when order matters:

```
patches/
  01-some-fix.patch
  02-another-fix.py
```

The build stops if a `.patch` does not apply or a script exits non-zero.
If a patch runs but changes nothing (already merged upstream, or its anchor
text no longer matches), the build continues with a warning and the patch is
left out of the release notes.

Python scripts written for other builders, such as the ones in
[WinNative-Emu/Drivers](https://github.com/WinNative-Emu/Drivers/tree/main/patches),
work as long as they expect to run from the Mesa root. Copy any helper files
they load (for example `aimapper/`) next to them.

## Variants

Each folder under `variants/` produces one extra zip, built from the common
patches above plus the patches in that folder:

```
patches/
  01-some-fix.patch              -> in every zip
  variants/
    lf/
      DESCRIPTION                -> one line, shown in the release notes
      apply_perf_variant.py      -> only in Turnip-Duo-vX-lf.zip
```

Result: `Turnip-Duo-vX.zip` and `Turnip-Duo-vX-lf.zip`. This repo currently has no variants, so a release has one zip.

## glibc-only patches

Files in `glibc/` are applied only to the glibc (Winlator) build, after the
common and variant patches. Use it for changes that make no sense on Android,
such as X11 presentation (WSI) changes:

```
patches/
  glibc/
    01-wsi-something.patch       -> only in the .tzst files
```

## Checking patches without a full build

```
BUILD_VERSION=test PATCH_ONLY=1 bash turnip_builder.sh
BUILD_VERSION=test PATCH_ONLY=1 BUILD_TARGET=glibc bash turnip_builder.sh   # includes glibc/
```

This clones Mesa and applies everything, then stops before downloading the
NDK or compiling.

## Active patch list (165 applied patches and one read-only guard)

| Patch | Purpose |
|---|---|
| `01-u_gralloc-always-use-ubwc-detection.patch` | Fallback UBWC detection when `u_gralloc_aimapper` is unavailable |
| `15-wn-add-aimapper-gralloc.py` (`aimapper/u_gralloc_aimapper.c`) | Android 16 IMapper5 SP-HAL backend, bounds checks (`m6`/`n6`/`p11`), grouped 4-plane NV12 UBWC collapse (`n5`), P010 normalization |
| `16-wn-add-ubwc-swapchain-usage.py` | Qualcomm vendor UBWC swapchain usage bit (`0x10000000`) with `MUTABLE_FORMAT` compatibility check |
| `20-kgsl-chunk-large-submits.patch` | Chunk >256-IB KGSL submits at primary CB boundaries that emitted `tu_init_hw()` (`emitted_init_hw`, `V4-4`/`p1`, preventive hardening — no failure reproduced; avoids splitting before driver-inserted suspended dynamic-rendering CBs or internal helper CSes) |
| `21-android-shader-disk-cache.patch` | Android 4 GiB zstd disk shader cache (`/code_cache`), `ENOENT` wipe recovery, `ir3` toggle switches hashed in cache UUID |
| `22-tu-dedup-vertex-buffers.patch` | Deduplicate unchanged vertex buffer `(base, size)` draw-state emissions |
| `23-tu-dedup-push-consts-and-desc-sets.patch` | Deduplicate unchanged push constants and descriptor-set bindings |
| `24-tu-suballoc-bo-pool.patch` | 4-slot suballocator BO recycle cache with `*fence = 0` reset for `SIMULTANEOUS_USE_BIT` |
| `25-tu-cached-dedicated-buffers.patch` | Promote >=64 KiB dedicated `HOST_VISIBLE\|HOST_COHERENT` non-shareable buffers to `HOST_CACHED` |
| `26-ir3-no-vs-preamble.patch` | Disable VS uniform preamble by default (`IR3_VS_PREAMBLE` toggle) |
| `27-tu-dedup-bind-pipeline.patch` | Deduplicate redundant `tu_CmdBindPipeline` calls |
| `28-tu-cs-bo-pool.patch` | 16 KB aligned `tu_cs_add_bo()` and bounded read-only CS BO pool |
| `29-ir3-matrix-reassoc-chain.patch` | Loop matrix-multiply reassociation with DCE/CSE across both draw and binning VS |
| `30-tu-z-mutable.py` | Keep `DRM_FORMAT_MOD_QCOM_COMPRESSED` swapchain images on `TILE6_3` |
| `31-kgsl-submit-sync-fastpath.patch` | Borrow single wait syncobj in `kgsl_queue_submit()` without extra `fcntl`/`close` |
| `32-kgsl-superpages-and-llc.patch` | 2 MiB SMMU alignment, IO-coherent LLC flags, 48 MiB GPU BO recycle cache with `VK_EXT_zero_initialize_device_memory` bypass & `VK_EXT_memory_budget` accounting |
| `33-kgsl-vk-context-prio-pwr-and-preempt.patch` | Standard KGSL priority mapping (`LOW=12/MEDIUM=8/HIGH=4`, default `TU_KGSL_PRIORITY=-1`), thermally-bounded GPU/L3 constraints, A7xx `BIN_PREAMBLE` BV/BR ordering fix + preventive `CP_COND_REG_EXEC(THREAD_MODE \| BR)` guard (no failure reproduced), per-tile `tu7_emit_tile_render_begin_regs`, and A7xx `RB_UNKNOWN_88F0` (`0x88f0`) + `RB_RESOLVE_SYSTEM_BUFFER_ARRAY_PITCH` (`0x88db`, `p2`) static resets |
| `34-ir3-a722-ubo-prefetch-priority.patch` | Prioritize UBO prefetches on small `a7xx_gen1` tables (`IR3_NO_UBO_PREFETCH_PRIO` toggle) |
| `35-tu-pipeline-suballoc-and-zstd-fast.patch` | 512 KiB `pipeline_suballoc`, `ZSTD_COMPRESSION_LEVEL=1`, skip inactive stage const emission |
| `36-tu-a722-smart-autotune.patch` | Small-GMEM autotuning with aligned sample counters, underflow rejection, separate GMEM/SYSMEM averages and ±12.5% hysteresis. Sparse coverage requires a measurement. Vertex count affects live binning cost without resetting coverage history. Includes `TU_AUTOTUNE_TRACE` and `TU_AUTOTUNE_STATS`. |
| `37-tu-driconf-nxnative.patch` | Select `bandwidth` autotuner for Peanuts Native (`nxnative`) |
| `38-tu-draw-state-and-sysmem-fastpath.patch` | Dirty-masked draw-state emission, merged descriptor draw-state, skip color-only LRZ flush |
| `39-ir3-a7xx-native-trig-and-mulhi.patch` | Native A7xx trig (`IR3_TRIG_WA` toggle) and `umul_high`/`imul_high` (`IR3_NO_NATIVE_MULHI` toggle) |
| `40-ir3-a7xx-fast-fpow-and-const-pow.patch` | Non-negative constant power repeated-squaring for `16/32/64` preserving negative-base `NaN` and `pow(0,0)==1` |
| `41-tu-a7xx-barrier-cche-and-wfi-opt.patch` | Remove duplicate back-to-back `CP_WAIT_FOR_IDLE` after `TU_CMD_FLAG_CCHE_INVALIDATE` |
| `42-tu-cpu-draw-push-and-mt-fastpaths.patch` | Direct entrypoints, push-descriptor fast path, 16-slot tiling/VSC cache, lock-free VSC init, 16 MiB CS BO pool |
| `43-tu-a7xx-far-plane-depth-clamp.patch` | VS/pre-rasterization-only far-plane `z==w` rewrite (`w*(1+2^-20)`) with `gl_FragDepth` viewport-clamp preservation (`n4`) |
| `44-tu-gpl-fast-cache-probe-and-lazy-rp-ctx.patch` | Cached per-stage `nir_blake3` on GPL, deferred `nir_shader_clone`, `fdm_bin_patchpoints` clear, lazy `patchpoints_ctx` |
| `45-util-mesa-cache-db-multipart-fast-index-lookup.patch` | Shared-mmap atomic `mesa_cache_gen`, lazy partition open + failure cap reset (`n2`), race-free `init_part` pointer return (`V4-2`), remap-before-retire wipe recovery (`n1`), skip unreadable/dead partitions in `entry_write()` & `select_victim_part()` (`p10`), in-memory index pre-filter |
| `46-tu-lazy-sparse-aliasing-barriers.patch` | Track active sparse-aliased binds to skip redundant L2 barrier flushes when unused |
| `47-tu-submit-and-dynamic-rp-fastpaths.patch` | 16-slot `dynamic_gmem_cache`, inline `rp_entry_batch`, 1-in-4 steady-state sampling throttle, cached `approx_now_ns`, single-slot `kgsl_cached_submit`, primary CB `emitted_init_hw` boundary tracking (`V4-4`/`p1`), waiter-gated `timeline_cond`, `vis_stream` mutex elision |
| `48-tu-stencil-lrz-per-draw.patch` | Disable LRZ writes per draw for read-only stencil tests. A later stencil write or clear in the pass also invalidates the earlier assumption. |
| `49-tu-ir3-skip-unneeded-safe-const-variant.patch` | Defer monolithic `safe_const_variant` until >512 const overflow, clean `deferred_ir3[]` teardown, `empty_fs_fdm` constlen accounting |
| `50-tu-bind-pipeline-static-dedup-and-push-template.patch` | Fix `tu_CmdBindPipeline` static-state ping-pong and deduplicate push-descriptor template updates |
| `56-fd722-blob.py` | Inherited `a722_raw_magic_regs` (38 entries including `RB_RBP_CNTL = 0x0`), `tile_align_w = 32`, `has_bv = False`, `enable_tp_ubwc_flag_hint = False`, `QCTDD11168486 = True` |
| `57-fd722-duo.py` | Read-only build guard verifying FD722 / `a7xx_gen1` hardware invariants (`tile_align_w = 32`, `has_bv = False`, `RB_RBP_CNTL = 0x0`, GMEM/CCU/shared-mem bounds) |
| `58-tu-no-force-sample-interp.patch` | Keep `force_sample_shading` under `sampleShadingEnable`; scope `tu_no_force_sample_interp` via `^(Eden\|yuzu\|citron\|sudachi\|suyu)( .*)?$\|^nxnative$` (`V4-1`) |
| `59-vk-android-release-fence-deferred.patch` | Bounded monotonic condvar wait (`MESA_VK_ANB_DEFERRED_WAIT_MS`, default 2000 ms) with soft fallback (`*pNativeFenceFd = -1`, `VK_SUCCESS`) and real error mapping (`V4-7`) |
| `60-vk-android-nv21-p010.patch` | Bit-30-tagged NV21 Cr/Cb swizzle and Vulkan P010 format/view/plane mappings |
| `61-tu-fix-vpc-strict-aliasing.patch` | Fix strict-aliasing UB in `tu6_emit_vpc()` and `tu6_emit_blend_constants()` |
| `62-tu-nxnative-mrt-reload.patch` | Keep single-sample, fully reloaded multi-target passes with depth in system memory for `nxnative` on small GMEM. |
| `63-ir3-a722-tight-vertex-ubo-ranges.patch` | Align Adreno 722 vertex preamble uploads to the vec4 reads requested by the shader. |
| `64-tu-citra-feedback-copies.patch` | Track changed alpha values on the GPU between repeated Citra Vulkan copies on A722. Preserve complete first and final snapshots. |
| `65-tu-citra-feedback-regions.patch` | Limit repeated Citra copies to the affected region and handle matching subregions used by Azahar RF. |
| `66-tu-citra-mutable-targets.patch` | Enable compression for selected mutable Azahar display targets. Allocate a second backing image on demand for incompatible integer views. |
| `67-tu-copy-srgb-as-unorm.patch` | Copy matching sRGB and UNORM image data directly without a temporary buffer. Keep the existing paths for filtering and resolves. |
| `68-tu-citra-feedback-cells.patch` | Use a GPU bit mask to copy only cells touched by alpha changes between Citra snapshots. |
| `69-tu-a722-stage-cache.patch` | Reuse SPIR-V translations and compiled IR3 variants across A722 pipeline misses with identical inputs. |
| `70-tu-nxnative-compile-pair.patch` | Compile vertex and fragment shaders concurrently for eligible nxnative pipelines. |
| `71-tu-graphics-cache-feedback.patch` | Report application pipeline cache hits only for entries actually found in the application cache. |
| `72-ir3-order-ready-instructions.patch` | Reduce redundant SSA scans and rank ready post-RA instructions in a single pass. |
| `73-ir3-inline-single-use.patch` | Store the first SSA consumer inline and allocate additional use sets on demand. |
| `74-nir-leaf-queries-and-deref-passes.patch` | Handle simple NIR bound queries directly and skip IR3 dereference passes when there are no dereferences. |
| `75-nir-build-algebraic-worklist-once.patch` | Collect algebraic simplification candidates in the initial walk and defer analysis until there is work. |
| `76-tu-a722-stage-budget.patch` | Keep recently used compressed NIR and compiled IR3 stages within a combined 24 MiB budget for data and entry headers. |
| `77-tu-overlap-varying-preparation.patch` | Prepare vertex outputs and fragment inputs on the existing workers before linking the pair. |
| `78-ir3-prune-detached-sources.patch` | Prune references to removed instructions without constructing a reverse index for every dead-code pass. |
| `79-ir3-demand-driven-use-sets.patch` | Build IR3 use sets only after local tests identify a candidate for shared-register or conversion folding. |
| `80-ir3-skip-empty-nir-passes.patch` | Check for relevant dereferences, non-boolean phi nodes and undefined values before scanning NIR. |
| `81-nir-index-scalar-bounds.patch` | Cache component-zero integer bounds by SSA index and retain sparse storage for the rest. |
| `82-nir-lighter-scalar-queries.patch` | Reduce setup for repeated floating-point class queries and hash ALU source swizzles in one operation. |
| `83-nir-prune-repeated-algebraic-matches.patch` | End a failed algebraic search once all remaining permutations duplicate failed choices. |
| `84-nir-cached-integer-operands.patch` | Use existing bounds of ALU operands directly when every input is known. |
| `85-tu-nxnative-reuse-library-stages.patch` | Reuse independently compiled vertex and fragment shaders in Peanuts Native across pipeline caches. Keep full library keys and a bounded set of device-local references. |
| `86-nir-check-common-operands.patch` | Reject impossible repeated operands before recursively matching NIR patterns. Keep the existing checks for swizzles and operand order. |
| `87-nir-skip-unbounded-inputs.patch` | Handle unconstrained NIR loads and simple unsigned upper bounds without a recursive walk. |
| `88-nir-pack-scalar-keys.patch` | Hash scalar instructions using a compact list of operands. Check instruction equality on every hash match. |
| `89-tu-nxnative-translate-on-cold-start.patch` | Translate eligible vertex and fragment modules during the first parallel loading phase of Peanuts Native. Stop when a populated cache is loaded or the first frame is presented. |
| `90-tu-lrz-input-attachments.patch` | Backport Mesa cc3586074. Preserve earlier fragments when an input attachment can read them and a later draw writes depth. |
| `91-nir-retain-conditional-phi-components.patch` | Backport Mesa 6084c28e2. Keep vector components that affect shader control flow even if no other instruction consumes the comparison. |
| `92-tu-a722-share-large-vertex-stages.patch` | Share large vertex shader modules in Azahar across fragment programs. When workers request the same stage concurrently, prepare the fragment shader while the first vertex build completes. |
| `93-ir3-a722-fragment-stc.patch` | On the Duo’s Adreno 722, run the preamble at its normal time if a fragment shader stores constants there with `stc`. This fixes flickering colours and a black shop emblem in Super Mario Odyssey. |
| `94a-vk-device-lifetime.patch` | Handle a failed Vulkan meta cache allocation and fix device resource setup and cleanup. Includes three Mesa changes from merge request 47339. |
| `94b-vk-replace-raster-order.patch` | Replace rasterization order access flags on a state copy so that a later pipeline can clear them. |
| `94c-tu-packed-sample-value.patch` | Pass the packed autotune counter by value for compatibility with GCC. |
| `94d-nir-check-both-derivatives.patch` | Check both texture derivatives before replacing an explicit gradient lookup with a fixed level of detail. |
| `95-vk-skip-equal-state-groups.patch` | Skip identical groups of graphics state on pipeline changes. Preserve dirty flags and the original floating point comparisons. |
| `96-vk-compare-only-bound-state.patch` | Ignore unbound cull, face, bias and line width fields when comparing raster state. Skip unused stencil and shading rate groups. |
| `97-ir3-shuffle-broadcast.patch` | Use a broadcast for a uniform scalar 32-bit shuffle. For varying indices, serve lanes with a common source or relative offset in one iteration. |
| `98-tu-bounded-large-cs-reuse.patch` | Retain up to one large read-only command buffer allocation per eligible stream, up to 16 MiB per device. Release it on expiry, explicit resource release or destruction. |
| `99-tu-cache-dynamic-descriptor-prefix.patch` | Compute dynamic descriptor offsets once per pipeline layout. Avoid rescanning earlier sets when binding at a higher index. |
| `a01-tu-cache-memavailable-100ms.patch` | Cache `/proc/meminfo` `MemAvailable` reads for 100 ms under a mutex (`bmdhacks`), avoiding repeated kernel procfs parsing on frequent memory-budget queries. |
| `a02-tu-kgsl-external-memory-host.patch` | Expose `VK_EXT_external_memory_host` on KGSL via `IOCTL_KGSL_MAP_USER_MEM` with ARM64 TBI pointer untagging (`kgsl_untagged_addr`) and `!bo->host_ptr` unmap protection (`bmdhacks`). |
| `a03-tu-kgsl-threaded-submit-and-sync-hardening.patch` | Opt-in KGSL threaded queue submission (`tu_threaded_submit` driconf enabled for `PCSX2`/`ARMSX2`; `TU_THREADED_SUBMIT=0\|1` override) plus full `bmdhacks` syncobj, timeline-install ordering, `WAIT_PENDING`, device-loss wake, and Patch 59 `V4-7` bounded present pre-wait hardening. |
| `a04-tu-kgsl-second-graphics-queue-armsx3.patch` | Offer a second graphics queue with its own KGSL context for `ARMSX3`/`RPCS3` (`tu_second_graphics_queue`), with per-queue autotuner/dynamic-rendering fences, multi-queue barrier preservation, carried waits on empty submits, CB disable, and equal RB2 priority guard (`bmdhacks`). |
| `a05-tu-sysmem-early-z-safe-depth-dir.patch` | Enable `EARLY_Z_LATE_Z` in SYSMEM when a fragment shader writes `gl_FragDepth` with a declared depth direction (`LESS`/`GREATER`/`UNCHANGED`) compatible with the depth compare op (`bmdhacks`). |
| `a06-tu-a7xx-feedback-loop-flush.patch` | Emit CCU colour clean + UCHE invalidate + WFI before declared feedback-loop draws on A7xx (`bmdhacks`). |
| `a07-nir-keep-32bit-ssbo-offset-wrap.patch` | Preserve 32-bit SSBO offset wrap-around under `offset_shift` for UE5 Nanite / vkd3d-proton (`K11MCH1` / `Droid-Deck`). |
| `a08-tu-flush-before-suspended-rp-chain.patch` | Emit pending cache flushes at the start of a suspended dynamic rendering chain for UE5 Nanite / VSM (`K11MCH1` / `Droid-Deck`). |
| `a09-tu-keep-retained-lto-nir-serialized.patch` | Keep retained graphics pipeline library (LTO) NIR serialized and hash serialized bytes directly, preventing high-shader-count Android mmap/Scudo OOM (`xlulx` / `Droid-Deck`). |
| `a10-tu-map-pipeline-layout-sets-to-hw-slots.patch` | Map up to 32 API descriptor sets onto Adreno's 7 hardware bindless slots by skipping empty sets, integrated with Patch 23, Patch 50, and Patch 99 (`maxjivi05` / `Droid-Deck`). |
| `a11-ir3-a7xx-gen1-mr45752-fixes.patch` | Backport three upstream Igalia `a7xx_gen1` silicon fixes (Mesa MR `!45752` by Danylo Piliaiev): non-FS descriptor prefetch quirk, `QCTDD07073560` early-preamble conditional branch disable, and `alias.tex` GPR reuse disable. |
| `a12-tu-depth-bias-control-and-unrestricted-range.patch` | Expose `VK_EXT_depth_bias_control` (`depthBiasControl`, `depthBiasExact`) and `VK_EXT_depth_range_unrestricted` on A7xx+ while preserving Patch 43's far-plane clamp (`Amaral`). |
| `a13-tu-driconf-a7xx-winlator-compat.patch` | Add `mio.exe` to `tu_enable_ssbo_emulation` (`The412Banner`) and expose a `DEVICE_LOCAL`-only memory type for native PC Vulkan apps (e.g., FSR2/RDR2) while keeping all-`HOST_VISIBLE` UMA for DXVK, vkd3d, Zink, ANGLE, Android framework, and console emulators (`Droid-Deck`, scoped for Duo). |
| `a14-tu-reemit-draw-state-left-by-static-pipeline.patch` | Mark dynamic graphics state dirty whenever a draw-state slot leaves static pipeline control so stale static values (e.g. zero blend constants) do not leak into subsequent dynamic pipelines (`bmdhacks` / `Droid-Deck` PR #59). |
| `a15-tu-lrz-sparse-mrt-and-subpass-fixes.patch` | Preserve LRZ writes on sparse MRT passes (`total_color_attachments`, Mesa MR `!47371`) and disable LRZ writes when a subsequent subpass drops earlier color attachments (Mesa MR `!47417`). |
| `a16-tu-generic-clear-load-fix-and-loop-hoist.patch` | Restrict A7xx generic clear to render passes without attachment loads (preventing leaked previous-pass bands on chained passes without barriers) and hoist format/mask/layer setup out of multi-rect/layer loops (Mesa MR `!47617`). |
| `a17-nir-dec2026-fixes-and-opt-algebraic.patch` | Backport Dec 2026 upstream Mesa `main` NIR fixes and algebraic opts: `nir_lower_tex_shadow` swizzled depth (`b8f32494acc`), 64-bit `extract`/`bitfield_extract` & vec5 fixes (`5d8e6f8e2ba`, `d7912f8388c`, `f80ca1a2c95`), shift bit-size algebraic cleanup (`34b98ec3ac8`, `15d52443446`), and `abs(ddy)`/`fwidth` optimization (`1ba8da65646`, `c702d5c5081`). |
| `a18-fdl-tu-optimal-3d-mip-layout-and-narrow-blit-scissor.patch` | Exhaustively select minimal-memory 3D mip `ARRAY_PITCH` + `MIN_LAYERSZ` within HW limits and fix `< 16 px` narrow linear RB blit scissor clamping (Mesa MR `!47073`, Karmjit Mahil). |
| `a19-ir3-a7xx-umad16-mad32-addh-cat-mr47224.patch` | Full 14-commit backport of Mesa MR `!47224` (Emma Anholt): `isaspec` per-leaf expr fix, drop redundant `iand`s, move `ir3_nir_lower_imul()` into `ir3_nir_lower_variant()`, full-reg `mad.u16`/`mad.s16` encoding, `umad_16x16_ir3`, `mad32.u16`, `addh.u32`, and `cat.u32`/`cat.u16`, integrated with Patch 39's `CONST`/`IMMED` `IR3_REG_HI` guards. |
| `a20-tu-a7xx-gmem-tessellation-mr46729.patch` | Complete backport of Mesa MR `!46729` (Danylo Piliaiev): enable GMEM binning with tessellation on A7XX+ (tess VSC registers, `dev->tess_bo`, `PC_TESS_BASE` in bin preamble, `PC_TF_BUFFER_SIZE` subdraw overrun fix, `tu_vsc_size()` widened `10 -> 16` dwords, integrated with Patch 42's lock-free VSC init). |
| `a21-tu-vk-pgo-hotpath-feedback-layout-vi-dedup.patch` | PGO hot-path optimizations: mirror `dynamic_feedback_loops` into `cmd->state`, add `layout->identity_layout` fastpath in `tu_bind_descriptor_sets`/`tu_bind_push_descriptor_set`, gate dynamic offset refresh on `dyn_idx` (upstream `a1715ff7609`), and deduplicate `vk_common_CmdSetVertexInputEXT`. |
| `a22-tu-pipeline-trim-a7xx-load-state-and-streamout-vpc.patch` | Trim unused tail space in pipeline and shader suballocations (`tu_suballoc_bo_trim`), skip A6XX `load_state` CS allocation on A7XX+, and reserve `TU6_EMIT_VPC_MAX_DWORDS` (1024) for multi-stream streamout binning VPC (Mesa MRs `!47379` + `!47572`). |
| `a23-nir-cf-tree-order-and-range-analysis-speedups.patch` | Backport upstream Mesa `main` `cf_tree_order` O(1) block list (`8d5c718ecf0..476a4e0a1b4`) and `nir/range_analysis` speedups (MR `!46906`, `26da62405b9..7ab7629f3bd`) integrated with Patches 81–84. |
| `a24-tu-driconf-tlou2-ssbo-and-dedup-mio.patch` | Add `tlou-ii.exe` to `tu_enable_ssbo_emulation` (Mesa MR `!47614`) and remove the duplicate `mio.exe` entry already present upstream. |
| `a25-ir3-legalize-shortcircuit-sync-flags.patch` | Short-circuit redundant `regmask_get()` sync probes in `ir3_required_sync_flags()` once `IR3_INSTR_SS` / `IR3_INSTR_SY` are already set. |
| `a26-tu-sparse-residency-image2d-a722-mr47454.patch` | Backport Mesa MR `!47454` (`rusmitkov`): unlock `sparseResidencyImage2D` and `sparseResidency2/4/8Samples` with tiled `residencyStandard2DBlockShape = true` on Adreno 722 (`a7xx_gen1`), keep narrow sparse images tiled (`!params->sparse`, `tile_all = true`), validate post-FDL `TILE6_3`, and reject linear-forcing mutable format lists (`r8g8`/`r16` or swaps). Integrated with Patch 66 (`citra_ubwc`). |
| `a27-ir3-a7xx-no-early-preamble-constlen-gt-256-mr47042.patch` | Backport Mesa MR `!47042` (Ali Milhim, Closes `#12957`): disable early preamble for VS/TCS/TES/GS with `constlen > 256` on A7xx so writes above `c255` cannot alias onto lower constants across program switches. |
| `a28-nir-copy-prop-vars-9fixes-rewrite-and-deref-compare-mr47316.patch` | Backport Mesa MR `!47248` + MR `!47316` (Daniel Schürmann): nine NIR `nir_opt_copy_prop_vars`/`nir.c` correctness fixes, full pass rewrite, and direct O(1) simple deref comparison targeting `nir_compare_deref_paths`. |
| `a29-ir3-liveness-def-live-after-speedup-mr47185.patch` | Backport Mesa MR `!47185` (Emma Anholt): binary search over IP-sorted per-def use arrays in `ir3_def_live_after()`. |
| `a30-nir-dominance-codegen-and-sfu-branch-opts.patch` | Backport Mesa MRs `!46938` (`nir_dominance` unstructured block cache), `!47285` (`~a&(a|b)`), `!47071` (`bitfield_select`), `!47290` (`is_null_descriptor` preamble hoist), plus `joonhoekim/mesa-a8xx 0035` (skip leaf-block predication when block contains SFU transcendentals `rsq`/`sqrt`/`rcp`/`exp2`/`log2`/`sin`/`cos`). |
| `a31-nir-workgroup-subgroup-shared-vars-fixes.patch` | Backport merged `7fb148e3c73` (clone unlowered local vars per logical subgroup in `nir_lower_workgroup_size`, Closes `#17253`), Mesa MR `!47436` (spin-loop barrier detection), and Mesa MR `!47207` (`nir_opt_shared_vars_to_subgroup` per-component `last_write_block`). |
| `a32-vk-graphics-state-ds-and-cb-attachment-fixes.patch` | Backport Mesa MR `!46980` (preserve dynamic depth/stencil state when binding a pipeline with `pDepthStencilState == NULL` / unused attachments) and merged `83a4a9fa313` (revert `ignore cbAttachmentCount when needed`). |
| `a33-cache-db-corrupt-reset-and-nir-serialize-uint-max.patch` | Backport Mesa MR `!47586` (reset `mesa_cache_db` index hash table when recreating a corrupt index file) and MR `!47568` (`nir_serialize` object indices up to `UINT_MAX`). |
| `a34-vk-tu-lifetime-null-bo-and-sync-oom-hardening.patch` | Backport Mesa MR `!47610` (multi-semaphore wait OOM + report device loss after partial queue submit), MR `!47402` (`vk_memory_trace_init` hash table NULL check), and four Turnip resource/NULL fixes (`tu_pipeline_allocate_cs` / GPL copy cleanup, `tu_BindBufferMemory2` NULL BO guard, `tu_query_pool_destroy` derived perf-query release, `tu_shader_destroy` on upload error; `whitebelyash`/`Amaral`). |
| `b01-tu-scope-feedback-loop-flush-and-uma-default.patch` | Scope `a06`'s A7xx feedback-loop CCU/UCHE/WFI flush behind driconf `tu_feedback_loop_flush` (default `false`, enabled for `^(PCSX2\|ARMSX2)`, override `TU_FEEDBACK_LOOP_FLUSH=0\|1`), and restore `a13`'s `tu_expose_device_local_only_memory_type` default to `false` with upstream `application_name_match="Red Dead Redemption 2"` opt-in so all emulators and translation layers keep all-`HOST_VISIBLE` UMA memory types. |
| `b02-tu-selective-static-to-dynamic-draw-state.patch` | Replace `a14`'s full `BITSET_SET_RANGE` dirtying on static-to-dynamic pipeline switches with an exact 13-bit `left_static_draw_states` mask (including `TU_DYNAMIC_STATE_BLEND_CONSTANTS`) so only draw-state slots leaving static control are re-emitted. |
| `b03-tu-cs-inline-substream-and-fast-vk-format.patch` | Cache `cur_bo`, `cur_bo_map`, and `cur_bo_iova` on `struct tu_cs` with inline fast paths for `tu_cs_begin_sub_stream`, `tu_cs_end_draw_state`, and `tu_cs_alloc` (`size > 0` + overflow-safe bounds + `tu_cs_finish` cleanup), and inline the dense `vk_format_to_pipe_format` table lookup in `vk_format.h`. |
| `b04-tu-push-desc-neon-and-nopad-zero.patch` | Use AArch64 NEON single-load 64B/16B compare-and-copy helpers in `tu_update_push_descriptor_set` when `!changed` (avoiding `memcmp` + `memcpy` double loads while keeping the `changed` short-circuit), and skip redundant tail-pad `memset` on unchanged UBO descriptors. |
| `b05-compiler-nir-ir3-hotspots.patch` | Latch `may_have_derefs = false` in `ir3_optimize_loop` once no derefs remain, add a single-lane fast path (`wrmask == 1`) with `u_bit_scan()` in `regmask_get()`, and clear only dirty `pass_flags` without calling `nir_get_loop_from_first_loop_block()`. |
| `c02-tu-plan-graphics-constants.patch` | Calculate immutable packet sizes when linking graphics stages. Each draw still reads current addresses and push data. |
| `c04-tu-a722-small-draw-tile-replay.patch` | Include tile replay cost when the A722 autotuner compares small opaque draws with direct rendering. |
| `c05-tu-pack-uniform-dynamic-offsets.patch` | Use the packed layout of all-uniform dynamic buffer offsets. Retain the general path for mixed layouts. |
| `c10-tu-preserve-dynamic-feedback-across-passes.patch` | Apply the current attachment feedback mask when a render pass starts with unchanged dynamic state. |
| `c11-tu-kgsl-bounded-fault-history.patch` | Keep a bounded history for KGSL. Write numeric diagnostics to the existing game log when the app provides it. |
| `c13-tu-keep-a722-queried-depth-stores-direct.patch` | Keep eligible single-sample depth stores with occlusion queries on the direct rendering path in nxnative on the 1 MiB A722. |
| `c14-tu-kgsl-bound-wait-storage.patch` | Check fence array allocation and reserve descriptor space before exporting synchronization files. |
| `c15-tu-kgsl-share-retirement-check.patch` | Use one retirement timestamp for ordered fences on a common KGSL queue. Other cases follow the general path. |
| `c16-tu-kgsl-account-before-cache-unlock.patch` | Account for cached buffer bytes before dropping the mutex so a concurrent drain observes the updated total. |
| `c17-tu-kgsl-propagate-poll-faults.patch` | Distinguish timeouts from failed timestamp reads and poll errors. |
| `c18-tu-duo-summarize-wait-windows.patch` | Report submission and CPU wait durations in bounded intervals. Separate wait counts at 33.33 ms and 66.67 ms. |
| `c19-vk-snapshot-timeline-and-preserve-polls.patch` | Read the completed timeline value under its mutex and keep explicit zero-timeout checks nonblocking. |
| `c20-tu-kgsl-submit-storage.patch` | Reserve submission and signal storage before passing command buffers or sparse mappings to KGSL. Release only owned file descriptors. |
| `c21-vk-park-emulated-timeline-wait-any.patch` | Wake blocking ANY waits on unpublished emulated timeline values. Use kernel-backed waits for fully submitted points. |
| `c22-tu-a722-queried-color-stores.patch` | Keep single-sample passes with one color target, depth, a stored attachment and a visibility query direct on A722 with nxnative. Include the incoming CCU mode in the existing diagnostic flags. |
| `d01-tu-skip-sysmem-resolve-flush-without-resolves.patch` | Backport Mesa MR `!43714` (Connor Abbott): skip the cache flush and the wait at the end of a direct render pass that resolves nothing. |
| `d02-tu-add-up-occlusion-queries-at-pass-end.patch` | Add up the visibility queries of a render pass together at its end (per tile in tiled rendering, and in groups of up to 128), instead of holding back the next draws after every query. |
| `d03-spirv-structured-cfg-break-and-continue.patch` | Backport Mesa MR `!47570` (Daniel Schürmann): skip the remaining code after a `break` or `continue` in nested `if` and `switch` blocks. Some of it could still run. |
| `d04-tu-reload-moved-dynamic-descriptor-address.patch` | Reload the address of dynamic descriptors after they move. Fixes a side effect of patch 23 in programs that use storage buffer emulation. |
| `d05-tu-restore-rb-registers-after-preemption.patch` | Restore `RB_CLEAR_TARGET`, `RB_BUFFER_CNTL` and `RB_CCU_CACHE_CNTL` after another program interrupts a render pass. Based on the analysis and fix by Brian Degenhardt (`bmdhacks`). |
| `d06-tu-keep-tiling-without-format-list-when-no-swap-exists.patch` | Keep images tiled when the app allows other view formats without listing them, if no format with the same number of bits per pixel needs a component swap. |
| `d07-fd722-set-sp-chicken-bits-1-bit-13.patch` | Set bit 13 of `SP_CHICKEN_BITS_1` on Adreno 722, as on Adreno 730. The Armada project reported flickering geometry in tiled rendering without it. |
| `d08-tu-clean-caches-after-a-split-render-pass.patch` | Write the color and depth caches back after a render pass that spans several command buffers. |
| `d09-tu-reset-early-preambles-at-every-render-pass.patch` | Backport Mesa MR `!42153` (Connor Abbott): reset the early shader preambles at the start of every render pass. |
| `d10-tu-duo-log-version-15-3.patch` | Report version 15.3 in the game log. The builder warns that this patch made no changes, but it is applied. The check does not look inside files that an earlier patch added. |
| `e01-tu-a722-mr47662-tile32-nobv.patch` | Backport Mesa MR `!47662` (`b374f8b63e` + `65dba12a48`): `32x16` GMEM tile alignment and `has_bv = False` on Adreno 710/720/722, skipping BV bin preamble setup while keeping `d05` RB restore as defense-in-depth. |
| `e02-tu-share-shader-const-state-mr47740.patch` | Backport Mesa MR `!47740` (`17a9f745`): reference `tu_const_state` from pipeline shaders instead of copying by value, shrinking `tu_graphics_pipeline` (-76%) and `tu_compute_pipeline` (-89%). |
| `e03-tu-fix-feedback-loop-color-aspect.patch` | Mask feedback-loop flush check in `tu6_draw_common()` with `VK_IMAGE_ASPECT_COLOR_BIT` so depth-only feedback loops do not trigger redundant color CCU cleans and WFIs. |
| `e04-tu-kgsl-ib-4gb-rollover-and-sparse-leak.patch` | Backport Mesa MR `!47741` (`ab1c3737` + `5ebb1052`): allocate all executable `tu_cs` BOs with `TU_BO_ALLOC_FORCE_32BIT` to avoid CP preemption 4 GiB rollover bugs and fix a KGSL sparse BO leak on map failure. |
| `e05-ir3-a7xx-divergent-subvec4-fs-ubo-ldc.patch` | Widen divergent indirect sub-vec4 32-bit fragment-shader UBO `ldc` loads to `ldc.offset0.4` on Adreno 7xx (`TU_UBO_SUBVEC4_LDC=0` / `IR3_NO_UBO_SUBVEC4_LDC=1` opt-out, hashed into shader cache key). |
| `e06-ir3-legalize-mark-helpers-shfl-movs.patch` | Keep helper invocations alive across `OPC_SHFL` and `OPC_MOVS` (`instr_mark_helpers()`) and enable all four quad helper lanes (`need_full_quad` / `LODPIXMASK`) when a fragment shader already enables helpers (`need_pixlod`) and executes `OPC_SHFL` or `OPC_MOVS`. |
| `e07-ir3-tu-reduce-android-scudo-vmas.patch` | Cut Android Scudo secondary VMA pressure during heavy shader compilation: Mesa MR `!47665` (`ir3_spill` packed next-use), single-slab `ir3_liveness` bitsets, and a `<= 2` concurrency cap on Patch 89 cold-start preview translations. |
| `e08-ir3-nir-fdl-crash-and-overflow-fixes.patch` | Backport upstream compiler and layout crash fixes: Mesa MR `!47634` (`ir3_spill` partial overlap), MR `!46706` (`ir3_merge_regs` tied atomic), `b4028af630` (`nir_opt_reassociate`), `67b20b5606` (`vk_meta_blit_resolve` assert), and MR `!47010` Commit 1 (64-bit `fdl_slice`). |
| `e09-vk-timeline-signal-device-lost-guard.patch` | Add early `vk_device_is_lost()` guards in `vk_common_SignalSemaphore`, `vk_sync_timeline_signal_locked`, and `vk_queue_flush` so host timeline signaling after device loss returns `VK_ERROR_DEVICE_LOST` cleanly. |
| `e10-tu-melonds-mutable-rgba8-tiling.patch` | Add `^melonDS$` driconf option `tu_allow_mutable_rgba8_tiling` keeping `TILE6_3` tiling (UBWC off for `UINT`, UBWC on for `UNORM`/`SRGB`) on mutable 32-bpp `R8G8B8A8` images without a format list, with a defensive view-swap check. |
| `e11-tu-parallel-compile-queue-melonds-ppsspp.patch` | Extend Patch 70 parallel VS+FS `compile_queue` to `melonDS` and `PPSSPP` on Adreno 722 while keeping Patches 85/89 `library_stages` strictly `nxnative`-only. |
| `e12-tu-gralloc-duo-ubwc-and-driconf-hygiene.patch` | Add Android 16 Duo `ints[2]` fallback UBWC detection in `u_gralloc_fallback` (`bmdhacks` `85e4b14e33`) and backport upstream driconf entries for Ubisoft Anvil (`ec5742c870`), Assassin's Creed Syndicate (`9677ca31ef`), and `^tlou-ii(-l)?[.]exe$` (`dbcd637462`). |
| `e13-tu-duo-log-version-15-4.patch` | Report version 15.4 in the game log. The builder warns that this patch made no changes, but it is applied. |
| `e14-tu-a722-armsx2-feedback-loop-flush-off.patch` | Default `tu_feedback_loop_flush` off on Adreno 722 for `^(PCSX2\|ARMSX2)` (ARMSX2 emits explicit barriers on A722; `TU_FEEDBACK_LOOP_FLUSH=1` still forces it on). |
| `e15-tu-autotune-a722-replay-settle-scoped.patch` | Driconf-scoped A722 autotuner draw-replay cost (`1800 * draws * (bins - 1)`) and 1-in-32 `SETTLE` cadence for `^(PCSX2\|ARMSX2)` and `^Dolphin Emulator$` (`tu_a722_replay_settle`, cached once in `tu_autotune` init). |
| `e16-tu-melonds-second-graphics-queue.patch` | Enable `tu_second_graphics_queue` for `^melonDS$` so WatermelonDS can use its dedicated present queue with zero concurrent-binning penalty on Adreno 722 (`has_bv = False`). |
| `e17-tu-vk-khr-maintenance10-mr46726.patch` | Backport Mesa MR `!46726` (`VK_KHR_maintenance10`, including A7xx overlap-flush, depth/stencil feedback late-Z, and depth/stencil resolve averaging fixes). |
| `e18-tu-lockfree-shader-binary-copy-mr47572.patch` | Backport Mesa MR `!47572` (`5775319f` + `b7f3f23c34`): 4-slot suballocator pool and copying shader binaries outside the suballocator lock. |
| `e19-tu-a722-nxnative-queried-hardening.patch` | Harden Adreno 722 (`0x43020100`) `nxnative` occlusion-queried render passes: include 1-tile queried depth-only (`c13`) and 1-color+depth (`c22`) stores on the direct path (leaving MRT/color-only untouched), restore the pre-`d01` end-of-pass CCU/UCHE flush + WFI on `nxnative` queried SYSMEM passes while preserving `d02` OQ batching, and cache `device->is_a722_nxnative` once in `tu_CreateDevice()`. |
| `e20-tu-a722-nxnative-split-hdr-depth.patch` | On A722 with the nxnative engine, keep multi-tile dynamic passes that reload and store both R11G11B10 and D24S8 in direct rendering. This avoids switching modes between slices during the opening escape in Echoes of Wisdom. See [measurements and limits](../benchmarks/15.4.1.md). |
| `e21-tu-duo-log-version-15-4-1.patch` | Identify the 15.4.1 build in the existing driver log. Like e13 this edits a file created by an earlier patch. Verify the version in the compiled library and in game logs. |
