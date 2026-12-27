#!/system/bin/sh
# SPDX-License-Identifier: MIT
# Run in a dedicated directory with one compatible Turnip library.
set -eu
cd "$(dirname "$0")"
if [ "$#" != 1 ] || [ ! -f "./$1" ]; then
    echo "Usage: sh run.sh driver.so" >&2
    exit 2
fi
driver="./$1"
export MESA_SHADER_CACHE_DISABLE=true TMPDIR="$PWD"
gpu=/sys/class/kgsl/kgsl-3d0
before=$(cat "$gpu/gpufaults")
echo "gpufaults before $before"
check_case() {
    ./hdr_reload "$driver" 80 "$1" "$2" "$3" "$4"
    after=$(cat "$gpu/gpufaults")
    if [ "$before" != "$after" ]; then
        echo "gpufaults changed to $after" >&2
        exit 1
    fi
}
check_case nxnative 1152 648 blend
check_case nxnative 1024 576 blend
check_case nxnative 1216 684 blend
check_case nxnative 1280 720 blend
check_case nxnative 1024 576 hdr
check_case nxnative 1152 648 hdr
check_case nxnative 1024 576 rgba
check_case nxnative 1024 576 d32
check_case nxnative 288 162 blend
check_case Dolphin 576 324 hdr
echo "gpufaults after $after"
