#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Build the 15.3 device tests: occlusion queries, preemption and control flow.
set -euo pipefail
if [[ $# != 2 ]]; then
   echo "Usage: bash build.sh /path/to/mesa /path/to/new-output-directory" >&2
   exit 2
fi
mesa="$(cd -- "$1" && pwd)"
src="$(cd -- "$(dirname -- "$0")" && pwd)"
cc="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang"
flags=(-O2 -Wall -Wextra -I. -I"$mesa/include/android_stub" -I"$mesa/include")
test -f "$mesa/include/android_stub/hardware/hwvulkan.h"
mkdir -- "$2"
cd -- "$2"

glslangValidator -V --target-env vulkan1.2 "$src/heavy.frag" -o heavy.frag.spv
glslangValidator -V --target-env vulkan1.2 "$src/../validation-1521/tile.vert" -o tile.vert.spv

mkdir gen
python3 "$src/cflow_shaders.py" gen/cflow

"$cc" "${flags[@]}" "$src/oqmany.c" -o oqmany -ldl -llog
"$cc" "${flags[@]}" "$src/preempt.c" -o preempt -ldl -llog
"$cc" "${flags[@]}" -Igen/cflow "$src/cflow.c" -o cflow -ldl -llog -lm
rm -r gen
cp "$src/run.sh" .
sha256sum oqmany preempt cflow heavy.frag.spv tile.vert.spv
