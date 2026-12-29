#!/bin/bash
# Disposable ARM guest, no NIC, no disks. Use the release kernel, ip and tc.
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab84
src=$PWD/port/lab84
r=$(cat out/lab83/last)/root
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
bash "$src/auto.sh"
install -m755 "$o/q10-autorate" "$t/usr/libexec/"
install -m755 "$src/net-init" "$t/run84"
printf '#!/bin/sh\nsh /run84\npoweroff -f\n' >"$t/test84"
chmod 755 "$t/test84"
install -m755 "$src/compare-init" "$t/compare84"
aarch64-linux-gnu-gcc -Wall -O2 -static "$src/test-change.c" -o "$t/test-change"
install -m755 "$r/usr/sbin/nft" "$t/usr/bin/nft"
aarch64-linux-gnu-gcc -Wall -O2 -static "$src/burst.c" -o "$t/burst"
for f in awk head cut grep sed;do cp -a "$r/usr/bin/$f" "$t/usr/bin/" 2>/dev/null || :;done
(cd "$t";find . -print0 | cpio --null -o -H newc --owner=0:0 2>/dev/null |gzip -1 > "$o/test.cpio.gz")
if [[ ${1:-} = compare ]];then exec bash "$src/compare.sh";fi
timeout 85 qemu-system-aarch64 -machine virt,gic-version=3 -accel tcg -cpu cortex-a55 -smp 4 -m 1024 \
 -nodefaults -no-user-config -display none -monitor none -serial stdio -nic none -no-reboot \
 -kernel "$o/placement-loader-hint.bin" -initrd "$o/test.cpio.gz" \
 -append 'console=ttyAMA0,115200 rdinit=/test84 loglevel=4 panic=-1' >"$o/net-test.log" 2>&1
tail -25 "$o/net-test.log"
grep -q '^PASS LAB84 ARM' "$o/net-test.log"
