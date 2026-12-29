#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab83
k=$(cat "$o/tree")
m=$o/ext/flow
mkdir -p "$m"
cp port/lab73/{q10_qdma_flow.c,select.inc,drain.inc,Makefile} "$m/"
sed -i 's/MODULE_VERSION("73.0")/MODULE_VERSION("83.0")/' "$m/q10_qdma_flow.c"
make -s -C "$k" M="$m" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules
cp "$m/q10_qdma_flow.ko" "$o/modules/"
modinfo -F vermagic "$m/q10_qdma_flow.ko"
