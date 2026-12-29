#!/bin/bash
# Build on the existing ARM64 kernel build host. No firmware signing or device access.
set -euo pipefail
cd "$(dirname "$0")/../../.."
d=$PWD/out/lab72/live7
test "$(cat "$(cat out/lab72/tree)/include/config/kernel.release")" = 6.12.118-q10-openwrt-nvmex-P20-Lab72
python3 port/lab72/live.py "$d"
for part in apply defer retire expand sync; do
    python3 "port/lab72/latency/$part.py" "$d"
done
python3 "$d/replay.py"
make -s -C "$(cat out/lab72/tree)" M="$d" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules
test "$(modinfo -F version "$d/q10_qdma_flow.ko")" = 72.7
sha256sum "$d/q10_qdma_flow.ko"
