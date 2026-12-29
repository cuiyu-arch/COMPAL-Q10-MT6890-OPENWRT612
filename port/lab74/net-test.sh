#!/bin/bash
# Disposable ARM guest, no NIC, no disks. Use the release kernel, ip and tc.
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab74
src=$PWD/port/lab74
r=$(cat out/lab73/last)/root
t=$(mktemp -d "$o/test.XXXXXX")
cleanup_guest() {
 if [[ "$t" == "$o"/test.?????? && ! -L "$t" && "$(realpath "$t")" == "$t" ]]; then
  rm -rf -- "$t"
 fi
}
trap cleanup_guest EXIT
mkdir -p "$t"/{usr/libexec,usr/bin,tmp,proc,sys,dev,var/run,lib}
cp -a "$r"/{bin,sbin} "$t/"
cp -a "$r"/lib/*.so* "$t/lib/"
cp -a "$r"/usr/libexec/{q10-tc,ip-full,timeout-coreutils} "$t/usr/libexec/"
cp -a "$r"/usr/bin/{flock,util-linux-flock,timeout} "$t/usr/bin/"
cp -a "$r"/usr/lib "$t/usr/"
sed -e '/^trap /,$d' -e 's|/proc/q10_ppe_status|/tmp/ppe|g;s|/proc/q10_qdma_flow|/tmp/qdma|g' "$src/q10-sqm" >"$t/sqm"
sed -n '/^fq_tc()/,/^telemetry()/p' "$src/q10-wifi-watch" | sed '$d' >"$t/fq"
install -m755 "$src/net-init" "$t/test74"
install -m755 "$r/usr/sbin/nft" "$t/usr/bin/nft"
aarch64-linux-gnu-gcc -Wall -O2 -static "$src/burst.c" -o "$t/burst"
for f in awk head cut grep sed;do cp -a "$r/usr/bin/$f" "$t/usr/bin/" 2>/dev/null || :;done
(cd "$t";find . -print0 | cpio --null -o -H newc --owner=0:0 2>/dev/null |gzip -1 > "$o/test.cpio.gz")
timeout 85 qemu-system-aarch64 -machine virt,gic-version=3 -accel tcg -cpu cortex-a55 -smp 4 -m 1024 \
 -nodefaults -no-user-config -display none -monitor none -serial stdio -nic none -no-reboot \
 -kernel "$o/placement-loader-hint.bin" -initrd "$o/test.cpio.gz" \
 -append 'console=ttyAMA0,115200 rdinit=/test74 loglevel=4 panic=-1' >"$o/net-test.log" 2>&1 || :
tail -25 "$o/net-test.log"
grep -q '^PASS LAB74 ARM' "$o/net-test.log"
