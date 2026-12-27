#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
if [[ $# != 2 ]]; then
   echo "Usage: bash build.sh /path/to/mesa /path/to/new-output-directory" >&2
   exit 2
fi
mesa="$(cd -- "$1" && pwd)"
src="$(cd -- "$(dirname -- "$0")" && pwd)"
cc="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang"
test -f "$mesa/include/android_stub/hardware/hwvulkan.h"
mkdir -- "$2"
cd -- "$2"
for shader in tile.vert color.frag; do
   glslangValidator -V "$src/../validation-1521/$shader" -o "$shader.spv"
   spirv-val "$shader.spv"
done
"$cc" -std=c11 -O2 -Wall -Wextra -Werror -D_GNU_SOURCE \
   -I"$mesa/include/android_stub" -I"$mesa/include" \
   -o hdr_reload "$src/hdr_reload.c" -ldl -lm -pthread
cp "$src/run.sh" .
sha256sum hdr_reload tile.vert.spv color.frag.spv
