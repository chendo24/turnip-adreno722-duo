# Turnip Duo 15.2.1 verification

## Host tests

On Linux or WSL, use Python 3, GCC, G++, AddressSanitizer and UndefinedBehaviorSanitizer. Point the script at the actual Mesa source tree after the driver patches have been applied. An optional second argument names a local 15.2-botfix tree for the earlier cache and timeline behavior and a check that the earlier selector is unchanged outside the new color rule.

~~~sh
bash tools/validation-1521/host.sh /path/to/15.2.1-mesa
python3 tools/validation-1521/many_check.py /path/to/15.2.1-mesa --threads
~~~

| Workload | What the test exercises |
| --- | --- |
| color_check.py | The real color selector under all base conditions, exclusions for color-only and multiple color targets, plus checks on the depth rule |
| excerpt_check.py | Incident boundaries, timestamps, wraparound and invalid reads in the summary tool |
| cache_check.py | A forced drain at the old publication race and concurrent buffer eviction under normal and tight limits |
| wait_check.py | Timeline order on KGSL, real eventfd handles, descriptor ownership, pending waits and error propagation against a stub kernel |
| timeline_check.py | Vulkan semaphore entry point, completed-value snapshot, zero polls, deadlines, loss and producer notifications |
| many_check.py | Linux futex waits, the actual publication and observer code, delayed CPU signals, modeled GPU retirement, timeout races, allocation failures and cleanup |
| submit_check.py | Command and signal storage, partial failures and resource lifetime in the submit builder |
| log_check.py | Timing thresholds, concurrent counts, incident limits, exact version and privacy filter |

The tests compile named functions from the pinned source tree with the required test doubles. The separate `--threads` invocation uses ThreadSanitizer. When the lavapipe ICD manifest is installed, the host suite also validates the synchronization workload with a software Vulkan implementation. None of the host timings measures gameplay.

## Android tests

Build with Android NDK r29 and glslangValidator. Set `ANDROID_NDK_HOME` to the NDK directory. Copy the eight generated artifacts to a new scratch directory on an idle Duo. Extract the driver library into the same directory under the name `retail.so`. Use a separate name and separate logs for each comparison driver. These commands exercise the library directly with the emulator closed.

~~~sh
bash tools/validation-1521/build.sh /path/to/15.2.1-mesa /path/to/new-test-directory
~~~

Run these commands in the scratch directory on the device. Redirect standard error in append mode so the driver recognizes the test log.

~~~sh
export MESA_SHADER_CACHE_DISABLE=true TMPDIR="$PWD"
taskset 80 ./syncbench ./retail.so 500 nxnative 2>>sync.log
taskset 80 ./gpuwake ./retail.so 120 nxnative 2>>wake.log
taskset 80 ./signalbench ./retail.so 96 nxnative 2>>signal.log
./signalbench ./retail.so 96 nxnative 2>>signal-default.log
taskset 80 ./depthwide ./retail.so 7800 nxnative 2>>depth.log
TU_DUO_LOG=2 taskset 80 ./mixquery ./retail.so 10800 nxnative 2>>color.log
TU_DUO_LOG=2 taskset 80 ./mixquery ./retail.so 10800 other 2>>other-color.log
TU_DUO_LOG=2 taskset 80 ./engine-check ./retail.so 7056 other 2>>control.log
~~~

- The synchronization test submits 128 distinct fills, verifies 8,192 words and checks shuffled ALL and ANY waits, delayed signals, reset and timeouts. Its median_ns fields are medians of seven loop averages after a warmup. The `any_unsubmitted` rows compare the waiting thread's CPU time with elapsed time while two, eight or 64 unpublished timeline points remain unresolved for 12.5 ms.
- The gpuwake variant adds 64 delayed GPU submissions with one unpublished target and 64 with both targets signaled. It checks all 8,192 words after the ANY waits and before waiting for queue idle. Both pinned and unpinned runs exercise CPU scheduling.
- The deliberate 43 ms and 79 ms waits of each type generally produce one shorter and one longer entry. Scheduling can extend either wait. Include all logged intervals and check the printed durations.
- The depth test sends 93,600 passes in 7,800 batches. Each batch contains 150 draws and 12 queries. Expect `bad=0` and `queries_bad=0`. In a diagnostic record for one complete batch the nxnative path should show 12 direct passes and 12 queries. The other engine name checks that ordinary mode selection remains active. Its test-only Android callback captures messages within that process.
- The mixed query test uses a 640 × 360 color target and a depth target, with 24 passes and 150 draws per batch. Pass 18 has 38 draws. Its layout is based on the totals observed during a BOTW hang. The precise draw distribution, rectangles and shaders are synthetic. Expect zero bad pixels and zero bad query results. Compare the nxnative path with a different engine name to check the scope. The log shows a current batch at intervals of about 15 seconds. Increase the loop count if the test ends sooner.
- Confirm that KGSL GPU and page fault counters stayed unchanged. Record the initial counts. A passing workload covers those operations on that device. The temple approach, Mario Kart demo and other game scenes require direct playthroughs.

In the signal test, compare the last 24 of 28 trials for each width. Check that the wait began before the producer signaled (positive lead time). The return interval starts just before the producer calls vkSignalSemaphore. It includes the cost of the Vulkan call and thread scheduling.

## Workload checksums

| Artifact | SHA-256 |
| --- | --- |
| syncbench | 110eccf4467a9ebb845cb2b4e74ba006657dafcedb407e120eb792cecb6b0958 |
| depthwide | ad786e200bcca9df2e0aa2d33844a80c04e0a2935b958d4146274a9a6f7eb5b1 |
| tile.vert.spv | c3627210908486911f106fb9da409d426d2f52c72e0b197ac77ac06a44aa8c53 |
| engine-check | 9ac578a998d5406e2b260be935b6c4c3de37a6cf2b6a749c95056929024da136 |
| gpuwake | 1a9ec3bec1fad096187aa383105f7c3f1bfd5f6549e1175d741d3e925b2d98d7 |
| mixquery | 60cdef73112405abd35a286f77ba9698255bac3b4ee6837e4c8d5d29af6b3ebb |
| color.frag.spv | a09a7124299b658fdc6e3c0fcbe936207f14e15eece0afc3d9790c550a8e0777 |
| signalbench | 35fe1d87b05db87ec9adfd63da1468ed718d3a57e4c8d388b584b99fd3061394 |
