#!/bin/bash
# Reuse the production sampler, netlink and the older regression suites,
# compiling all tests against the same policy as the shipped ARM binary.
set -euo pipefail
ulimit -c 0
cd "$(dirname "$0")/../.."
src=port/lab89
out=${Q10_AUTORATE_OUT:-out/lab89}
tmp=$(mktemp -d "$out/auto.XXXXXX")
cp port/lab84/{auto.c,cake.h,probe.h,replay.c,replay-usb.c,test-policy.c} "$tmp/"
cp "$src"/{control.h,balance.h} "$tmp/"
cp "$src/test-clock.c" "$tmp/"
gcc -std=gnu11 -O2 -DOLD_CLOCK "$tmp/test-clock.c" -o "$tmp/clock-old"
"$tmp/clock-old"
# 'last' is the start of the previous stats read. It includes netlink,
# qdisc updates and file writes. Keep that clock for traffic deltas only.
sed -i 's/query(\&p,last);/query(\&p);/' "$tmp/auto.c"
sed -i -e 's/query(struct probes \*p,int64_t start)/query(struct probes *p)/' \
       -e '/t->sent\[t->seq%8\]=send/i\        int64_t start=millis();' "$tmp/probe.h"
grep -qF 'if(probe) query(&p);' "$tmp/auto.c"
gcc -std=gnu11 -O2 "$tmp/test-clock.c" -o "$tmp/clock-new"
"$tmp/clock-new"
echo PASS per-peer timestamps exclude previous sample processing time
flags=(-std=gnu11 -Wall -Wextra -Werror -O2)
gcc "${flags[@]}" "$tmp/test-policy.c" -o "$tmp/test"
"$tmp/test"
gcc "${flags[@]}" "$tmp/replay.c" -o "$tmp/single"
"$tmp/single" <port/lab84/lab79-usb.txt
gcc "${flags[@]}" "$tmp/replay-usb.c" -o "$tmp/legacy"
for name in a b hot;do
 for mode in same seed;do "$tmp/legacy" "$name" "$mode" <"port/lab84/usb-$name.txt";done
done
for name in wifi-1 wifi-2 smart2 smart3;do
 "$tmp/legacy" "$name" same <"port/lab84/$name.txt"
done
for opt in -DBASELINE -DNEW;do
 gcc "${flags[@]}" "$opt" "$src/replay.c" -o "$tmp/replay"
 "$tmp/replay" <"$src/incident.txt"
 "$tmp/replay" low-overflow <"$src/incident.txt"
done
gcc "${flags[@]}" "$src/test-mixed.c" -o "$tmp/mixed"
"$tmp/mixed"
aarch64-linux-gnu-gcc "${flags[@]}" -static -Os -s "$tmp/auto.c" -o "$out/q10-autorate"
for cap in '1000000 300000' '300000 70000';do
 qemu-aarch64 "$out/q10-autorate" --seed $cap
done
echo PASS Lab89 legacy, mixed and incident replay
