#!/bin/bash
# Run in the Ubuntu Q10 workspace, with the same kernel/guest tools as Lab84.
set -euo pipefail
cd "$(dirname "$0")/../../.."
src=$PWD/port/lab84/select-test
o=$PWD/out/lab84
r=$(cat out/lab83/last)/root
t=$(mktemp -d "$o/flow-test.XXXXXX")
cleanup(){
 if [[ "$t" == "$o"/flow-test.?????? && ! -L "$t" && "$(realpath "$t")" == "$t" ]]; then
  rm -rf -- "$t"
 fi
}
trap cleanup EXIT
initrd=$t/start.cpio.gz
troot=$t/root
mkdir -p "$troot"/{usr/libexec,usr/bin,tmp,proc,sys,dev,var/run/netns,lib}
cp -a "$r"/{bin,sbin} "$troot/"
cp -a "$r"/lib/*.so* "$troot/lib/"
cp -a "$r"/usr/libexec/{q10-tc,ip-full} "$troot/usr/libexec/"
cp -a "$r"/usr/lib "$troot/usr/"
for f in awk grep;do cp -a "$r/usr/bin/$f" "$troot/usr/bin/" 2>/dev/null || :;done
install -m755 "$r/usr/sbin/nft" "$troot/usr/bin/nft"
install -m644 "$src/hybrid.nft" "$src/guest.sh" "$troot/"
aarch64-linux-gnu-gcc -Wall -Wextra -Werror -O2 -static "$src/traffic.c" -o "$troot/traffic"
printf '#!/bin/sh\nsh /guest.sh || echo FAIL\npoweroff -f\n' >"$troot/start"
chmod 755 "$troot/start"
(cd "$troot"
find . -print0 | cpio --null -o -H newc --owner=0:0 2>/dev/null | gzip -1) >"$initrd"
log="$o/flow-test.log"
timeout 70 qemu-system-aarch64 -machine virt,gic-version=3 -accel tcg -cpu cortex-a55 -smp 4 -m 1024 \
 -nodefaults -no-user-config -display none -monitor none -serial stdio -nic none -no-reboot \
 -kernel "$o/placement-loader-hint.bin" -initrd "$initrd" \
 -append 'console=ttyAMA0,115200 rdinit=/start loglevel=3 panic=-1' >"$log" 2>&1
cat "$log"
grep -q '^PASS LAB84 SELECT' "$log"
