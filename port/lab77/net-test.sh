#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab77
# Same ARM network fixture as Lab76, booted under the new kernel.
timeout 85 qemu-system-aarch64 -machine virt,gic-version=3 -accel tcg -cpu cortex-a55 -smp 4 -m 1024 \
 -nodefaults -no-user-config -display none -monitor none -serial stdio -nic none -no-reboot \
 -kernel "$o/placement-loader-hint.bin" -initrd out/lab76/test.cpio.gz \
 -append 'console=ttyAMA0,115200 rdinit=/test76 loglevel=4 panic=-1' >"$o/net-test.log" 2>&1
grep -q 'PASS packets through both CAKE roots' "$o/net-test.log"
grep -q 'PASS automatic download growth and backoff' "$o/net-test.log"
grep -q 'PASS LAB76 ARM probes, live rate changes, routed UDP with fw4 offload' "$o/net-test.log"
grep 'PASS' "$o/net-test.log"
