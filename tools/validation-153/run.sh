#!/system/bin/sh
# SPDX-License-Identifier: MIT
# run.sh driver.so: every 15.3 test. Run it in the directory with the tests.
cd "$(dirname "$0")" || exit 1
[ -n "$1" ] || { echo "usage: sh run.sh driver.so"; exit 2; }
export MESA_SHADER_CACHE_DISABLE=true TMPDIR="$PWD"
so=$1; gpu=/sys/class/kgsl/kgsl-3d0; status=0
faults() { cat $gpu/gpufaults 2>/dev/null; }
before=$(faults)

echo "== occlusion queries: passes, queries per pass, shader work, mode"
for d in sysmem gmem gmem,forcebin; do
  for a in "8 20 0 p" "8 20 40 p" "20 8 40 p" "1 300 40 p" "8 20 40 s" "8 20 40 r" "8 20 40 c" "4 8 0 x" "1 20 0 x"; do
    out=$(TU_DEBUG=$d taskset 80 ./oqmany ./$so 20 nxnative $a 2>&1) || status=1
    echo "$d $a: $(echo "$out" | tail -n 1)"
  done
done

echo "== control flow"
for d in sysmem gmem; do
  out=$(TU_DEBUG=$d ./cflow ./$so 2>&1) || status=1
  echo "$d: $(echo "$out" | tail -n 1)"
done

echo "== preemption by a high priority context"
rm -f frame.bin
TU_DEBUG=sysmem taskset 80 ./preempt ./$so victim 2 60 frame.bin > /dev/null 2>&1 || status=1
for h in sysmem gmem; do
  TU_DEBUG=$h ./preempt ./$so hog 10 > /dev/null 2>&1 & hog=$!
  sleep 1
  for d in sysmem gmem; do
    a=$(cat $gpu/preempt_count)
    out=$(TU_DEBUG=$d taskset 80 ./preempt ./$so victim 150 60 frame.bin 2>&1) || status=1
    echo "other context $h, test $d: $(($(cat $gpu/preempt_count) - a)) preemptions; $out"
  done
  wait $hog
done
rm -f frame.bin

echo "== GPU faults before: $before"
echo "== GPU faults after:  $(faults)"
echo "exit status $status"
exit $status
