# Turnip Duo 15.3 verification

The three test programs run directly on the Duo, without an emulator. Each one draws generated scenes and compares the results with calculated values or with a reference image from the same driver. They complement the [15.2.1 tests](../validation-1521/README.md).

| Program | What it checks |
| --- | --- |
| oqmany | Many small visibility queries in each render pass, from primary and secondary command buffers, between clears and in passes that are suspended and resumed. Every count is read twice, by the CPU and by a copy on the GPU. The depth image is compared in four of the 20 repeats. Also reports the GPU time. |
| preempt | A render pass that a context of a higher priority interrupts. One process keeps submitting small jobs, the other compares every frame with a reference. |
| cflow | Loops, breaks and conditional assignments that depend on uniforms. 686 checks in vertex, fragment and compute shaders. |

## Build and run

Use Linux or WSL with Python 3, glslangValidator and Android NDK r29. Set `ANDROID_NDK_HOME` to the NDK directory. The Mesa tree only provides Vulkan headers.

~~~sh
bash tools/validation-153/build.sh /path/to/15.3-mesa /path/to/new-test-directory
~~~

Close the emulators first. With `adb push`, copy the result and the driver library from the ZIP file to a new directory under `/data/local/tmp` on an idle Duo. Shared storage does not allow programs to run. Open that directory in `adb shell` and start the tests. `run.sh` takes about 35 seconds.

~~~sh
chmod 755 oqmany preempt cflow
sh run.sh libvulkan_freedreno.so
~~~

The crash report tool has a separate check that needs only Python:

~~~sh
python3 tools/validation-153/excerpt_check.py
~~~

For the device tests, expect `queries_bad=0 copied_bad=0 depth_bad=0 color_bad=0` on every query line, `failed 0` for control flow and `0 wrong frames` for preemption. The GPU fault counters must not change.

## Reading the results

- The query test shows the median, 10th and 90th percentile of 20 repeats. The three rendering modes are direct (`sysmem`), tiled (`gmem`) and tiled with a separate visibility pass (`gmem,forcebin`). Each case lists the number of passes, the queries per pass, the work in the pixel shader and the kind of command buffer: `p` primary, `s` secondary, `r` suspended and resumed, `c` with clears inside and after the queries, `x` suspended in one primary command buffer and resumed in the next. Only `x` compares the color image as well.
- Three GPU registers can hold wrong values after an interruption in the middle of a render pass, and patch d05 restores them. The preemption test did not produce wrong frames on 15.2.1 either. It found no new errors on 15.3, but it does not prove that the original problem is gone.
- The split passes of case `x` were correct on 15.2.1 and on a 15.3 build without patch d08 as well. The test found no new errors, but it does not prove the correction.
- The control flow test also passes on 15.2.1, so it does not show the error that patch d03 corrects.
