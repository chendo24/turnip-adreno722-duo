# A722 split color and depth test

This is a correctness test for the packed color and depth reload in [15.4.1](../../benchmarks/15.4.1.md). It uses dynamic rendering and a direct Turnip ICD. It has no game data. Both 15.4 and 15.4.1 pass on the Duo. Reproduce the timeout in the game to test whether a change prevents the hang.

## Build and run

Use an Android NDK r29 Linux toolchain, glslangValidator, spirv-val and a matching Mesa checkout. From this folder, export ANDROID_NDK_HOME, set MESA to that checkout and set OUT to a **new** directory.

```sh
bash build.sh "$MESA" "$OUT"
python3 excerpt_check.py
```

Copy the output files and one extracted library as driver.so to a dedicated scratch directory on an A722 Android device. Run `sh run.sh driver.so` from that directory in an ADB shell with the test executable marked executable. Leave TU_DEBUG unset. The script runs only its own process. It leaves Android properties unchanged. A KGSL gpufaults file readable by the shell is required for the counter comparison.

## What to check

- The six full-size packed HDR and D24S8 cases include both sizes seen in the game logs. The blend workload keeps the last row untouched and limits the depth update to the first band. A final transfer checks every color and depth pixel against the expected values on every iteration.
- The other four cases vary the color format, depth format, image size and engine. Stencil contents are outside the comparison. The script stops on an API error, a mismatch or a changed GPU fault counter.
- The first iteration is excluded from timestamp percentiles. Use them only for this workload. Measuring a synthetic workload alone cannot establish gameplay speed or emulator compatibility.
- The launcher excerpt test checks the selected driver and tagged driver events independently. No private app path or unrecognized version should appear in the extracted output.
