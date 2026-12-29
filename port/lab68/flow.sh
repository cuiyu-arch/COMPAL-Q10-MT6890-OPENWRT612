#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab68
k=$(cat "$o/tree")
m=$o/ext/flow
mkdir -p "$m"
cp port/lab68/{q10_qdma_flow.c,select.inc,Makefile} "$m/"
make -s -C "$k" M="$m" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules
cp "$m/q10_qdma_flow.ko" "$o/modules/"
modinfo -F vermagic "$m/q10_qdma_flow.ko"
