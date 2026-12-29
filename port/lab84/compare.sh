#!/bin/bash
# Run after net-test.sh. Identical isolated workloads, each release's CAKE profile.
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab84
for v in 83 84;do
 f="$o/compare$v.log"
 timeout 30 qemu-system-aarch64 -machine virt,gic-version=3 -accel tcg -cpu cortex-a55 -smp 4 -m 1024 \
  -nodefaults -no-user-config -display none -monitor none -serial stdio -nic none -no-reboot \
  -kernel "$PWD/out/lab$v/placement-loader-hint.bin" -initrd "$o/test.cpio.gz" \
  -append 'console=ttyAMA0,115200 rdinit=/compare84 loglevel=4 panic=-1' >"$f" 2>&1
 grep -q '^PASS burst comparison' "$f" || { tail -10 "$f";exit 1; }
 grep ^LAN_AB "$f"
done
