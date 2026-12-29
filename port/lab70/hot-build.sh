#!/bin/bash
# Isolated build for an already running Q10. Never install a foreign ABI.
set -euo pipefail
cd "$(dirname "$0")/../.."
case "${1:-}" in Lab69|Lab70) ;; *) echo "Usage: $0 Lab69|Lab70";exit 2;;esac
k=$(cat "out/${1,,}/tree")
o="$PWD/out/lab70/hot-$1"
mkdir -p "$o"
abi="6.12.118-q10-openwrt-nvmex-P20-$1"
test "$(cat "$k/include/config/kernel.release")" = "$abi"
cp port/lab70/{q10_qdma_flow.c,select.inc,drain.inc,Makefile} "$o/"
make -s -C "$k" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- M="$o" modules
test "$(modinfo -F vermagic "$o/q10_qdma_flow.ko" | cut -d' ' -f1)" = "$abi"
sha256sum "$o/q10_qdma_flow.ko"
