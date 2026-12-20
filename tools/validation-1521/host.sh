#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
if [[ $# -lt 1 || $# -gt 2 ]]; then
    echo "Usage: bash host.sh /path/to/candidate-mesa [path/to/botfix-mesa]" >&2
    exit 2
fi
src="$(cd -- "$(dirname -- "$0")" && pwd)"
new="$(cd -- "$1" && pwd)"
if [[ $# == 2 ]]; then
    old="$(cd -- "$2" && pwd)"
    python3 "$src/cache_check.py" "$old" --old
    python3 "$src/timeline_check.py" "$old" --old
    python3 "$src/color_check.py" "$new" "$old"
else
    python3 "$src/color_check.py" "$new"
fi
python3 "$src/excerpt_check.py"
for test in cache timeline many wait submit log; do
    python3 "$src/$test"_check.py "$new"
done
python3 "$src/cache_check.py" "$new" --tight
lvp=/usr/share/vulkan/icd.d/lvp_icd.json
if [[ -f "$lvp" ]]; then
    # Smoke-test only the test program against the PC software Vulkan driver.
    python3 - "$src" "$new" "$lvp" <<'PY'
import os,subprocess,sys,tempfile
from pathlib import Path
src,mesa,icd=map(Path,sys.argv[1:])
with tempfile.TemporaryDirectory() as work:
    exe=Path(work)/'sync-host'
    subprocess.run(['gcc','-std=gnu11','-Wall','-Wextra','-Werror','-O2',
                    '-pthread','-I'+str(mesa/'include'),src/'syncbench.c','-o',exe,'-ldl'],
                   check=True)
    env=os.environ.copy()
    env.update(VK_DRIVER_FILES=str(icd),VK_ICD_FILENAMES=str(icd),MESA_SHADER_CACHE_DISABLE='true')
    result=subprocess.run([exe,'libvulkan.so.1','45','nxnative'],env=env,
                          timeout=20,text=True,capture_output=True)
    if result.returncode or 'PASS sync' not in result.stdout:
        sys.exit('Software control failed\n'+result.stdout+result.stderr)
    print("PASS software control on lavapipe, "+result.stdout.splitlines()[0])
PY
fi
