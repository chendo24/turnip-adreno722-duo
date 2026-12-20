#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build the isolated KGSL synchronization, D32 and color query workloads.
set -euo pipefail
if [[ $# != 2 ]]; then
   echo "Usage: bash build.sh /path/to/mesa /path/to/new-output-directory" >&2
   exit 2
fi
mesa="$(cd -- "$1" && pwd)"
src="$(cd -- "$(dirname -- "$0")" && pwd)"
bin="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
test -f "$mesa/include/android_stub/hardware/hwvulkan.h"
mkdir -- "$2"
cd -- "$2"
glslangValidator -V --target-env vulkan1.2 "$src/color.frag" -o color.frag.spv
glslangValidator -V --target-env vulkan1.2 "$src/tile.vert" -o tile.vert.spv
"$bin/aarch64-linux-android30-clang" -O2 -Wall -Wextra \
    -I"$mesa/include/android_stub" "$src/depthwide.c" -o depthwide -ldl -llog
"$bin/aarch64-linux-android30-clang" -O2 -Wall -Wextra \
    -I"$mesa/include/android_stub" -include "$src/capture.h" \
    "$src/depthwide.c" -o engine-check -ldl -llog
"$bin/aarch64-linux-android30-clang" -O2 -Wall -Wextra -Werror \
    -I"$mesa/include/android_stub" "$src/syncbench.c" -o syncbench -ldl -llog
"$bin/aarch64-linux-android30-clang" -O2 -Wall -Wextra -Werror -DDUO_GPU_WAKE \
    -I"$mesa/include/android_stub" "$src/syncbench.c" -o gpuwake -ldl -llog
"$bin/aarch64-linux-android30-clang" -O2 -Wall -Wextra -Werror -DDUO_SIGNAL_LATENCY \
    -I"$mesa/include/android_stub" "$src/syncbench.c" -o signalbench -ldl -llog
"$bin/aarch64-linux-android30-clang" -O2 -Wall -Wextra -Werror \
    -I"$mesa/include/android_stub" -include "$src/capture.h" \
    "$src/mixquery.c" -o mixquery -ldl -llog
sha256sum depthwide tile.vert.spv engine-check syncbench gpuwake signalbench mixquery color.frag.spv
