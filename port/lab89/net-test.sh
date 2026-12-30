#!/bin/bash
# Disposable ARM guest, no NIC, no disks. Use the release kernel, ip and tc.
set -euo pipefail
cd "$(dirname "$0")/../.."
o=${Q10_NET_OUT:-$PWD/out/lab89}
src=$PWD/port/lab84
r=${1:-"$(cat "$o/last")/root"}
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
mkdir -p "$t/etc/config"
cp "$r/etc/config/firewall" "$t/etc/config/"
cp "$r"/usr/libexec/{q10-sqm,q10-flow} "$t/usr/libexec/"
sed '/^ while :;do$/,$d' "$r/usr/libexec/q10-ppe-control" >"$t/controller"
cat port/lab89/live-check >>"$t/controller"
sed -e '/^trap /,$d' -e 's|/proc/q10_ppe_status|/tmp/ppe|g;s|/proc/q10_qdma_flow|/tmp/qdma|g' "$r/usr/libexec/q10-sqm" >"$t/sqm"
sed -n '/^fq_tc()/,/^telemetry()/p' "$r/usr/libexec/q10-wifi-watch" | sed '$d' >"$t/fq"
install -m755 "$r/usr/libexec/q10-autorate" "$t/usr/libexec/"
sed -n '/^firewall_ok(){/,/^}/p' "$r/usr/libexec/q10-ppe-control" >>"$t/sqm"
# Only one writer during manual qdisc probes. The running controller owns
# the queue throughout both the 5 s load and the 4 s delay interval.
sed -e 's/check(){ tick;/check(){ sqm_tick;/' -e '/^\. \/sqm/r port/lab89/net-check' \
    -e '/^\. \/sqm/i sh /controller' \
    -e '/^\/test-change\( duplex\)\?$/i kill -STOP "$worker"' \
    -e '/^\/test-change\( duplex\)\?$/a kill -CONT "$worker"' \
    -e '/^check hybrid$/a grep -q "smart=1$" /proc/q10_forward' \
    -e '/^profile=0;check off$/a grep -q "smart=0$" /proc/q10_forward' \
    -e '/^\/test-change load \&$/i kill -STOP "$worker"; /test-change seed; kill -CONT "$worker"' \
    -e '/^test "\$before" -gt 4000/i echo PRE_DELAY_TRACE; tail -10 "$d/trace"' \
    -e '/^test "\$after" -lt "\$before"/i echo POST_DELAY_TRACE; tail -8 "$d/trace"' \
    -e 's/PASS LAB84 ARM/PASS LAB89 ARM/' "$src/net-init" >"$t/run84"
printf '#!/bin/sh\nsh /run84\npoweroff -f\n' >"$t/test84"
chmod 755 "$t/test84"
# Keep both load profiles for the RTT accounting regression.
case ${Q10_NET_PROFILE:-} in
 # Under nested emulation 4 ms sleeps may span 15 ms. Keep the seed
 # saturated during the delay step even at that scheduling granularity.
 paced) batch=10; pause=4000; cpus=2;;
 '') batch=8; pause=1000; cpus=4;;
 *) exit 2;;
esac
sed -e "s/for(int n=0;n<24;n++) sendto/for(int n=0;n<$batch;n++) sendto/;s/usleep(12000);/usleep($pause);/" \
    -e '/assert(a\[UP\].has_mix \&\& a\[UP\].memory);/a\    if(argc==2 \&\& !strcmp(argv[1],"seed")) { assert(change_rate(DOWN,4000,window_bytes(DOWN,4000))); assert(snapshot(b) \&\& b[DOWN].rate==4000); puts("PASS confirmed 4000 kbit seed before load"); return 0; }' \
    "$src/test-change.c" >"$t/load-test.c"
cp "$src/cake.h" port/lab89/{control.h,balance.h} "$t/"
aarch64-linux-gnu-gcc -Wall -O2 -static "$t/load-test.c" -o "$t/test-change"
install -m755 "$r/usr/sbin/nft" "$t/usr/bin/nft"
aarch64-linux-gnu-gcc -Wall -O2 -static "$src/burst.c" -o "$t/burst"
for f in awk head tail cut grep sed tr;do cp -a "$r/usr/bin/$f" "$t/usr/bin/" 2>/dev/null || :;done
(cd "$t";find . -print0 | cpio --null -o -H newc --owner=0:0 2>/dev/null |gzip -1 > "$o/test.cpio.gz")
timeout 100 qemu-system-aarch64 -machine virt,gic-version=3 -accel tcg -cpu cortex-a55 -smp "$cpus" -m 1024 \
 -nodefaults -no-user-config -display none -monitor none -serial stdio -nic none -no-reboot \
 -kernel "$o/placement-loader-hint.bin" -initrd "$o/test.cpio.gz" \
 -append 'console=ttyAMA0,115200 rdinit=/test84 loglevel=4 panic=-1' >"$o/net-test.log" 2>&1
tail -25 "$o/net-test.log"
! grep -Eq "BUG:|WARNING: CPU:|Oops:|Kernel panic" "$o/net-test.log" || exit 1
grep -q '^PASS LAB89 ARM' "$o/net-test.log"
grep -q '^PASS Lab89 ARM controller' "$o/net-test.log"
grep -q '^PASS confirmed 4000 kbit seed before load' "$o/net-test.log"
grep -q '^PASS automatic download growth and backoff' "$o/net-test.log"
