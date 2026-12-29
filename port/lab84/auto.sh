#!/bin/bash
set -euo pipefail
ulimit -c 0
cd "$(dirname "$0")/../.."
src=port/lab84
out=out/lab84
gcc -std=gnu11 -Werror -Wall -Wextra -O2 "$src/test-policy.c" -o "$out/test-policy"
"$out/test-policy"
for rev in 79 84; do
 opts=()
 if [ "$rev" = 79 ];then opts=(-DOLD);fi
 gcc -std=gnu11 -Werror -Wall -Wextra -O2 "${opts[@]}" "$src/replay.c" -o "$out/replay$rev"
 "$out/replay$rev" <"$src/lab79-usb.txt"
done
# Verify the release reproduces the reference decisions before checking
# the new policy on identical traffic samples and its production seeds.
gcc -std=gnu11 -Wall -Wextra -Werror -O2 -DLAB81 "$src/replay-usb.c" -o "$out/usb81"
gcc -std=gnu11 -Wall -Wextra -Werror -O2 "$src/replay-usb.c" -o "$out/usb84"
for trace in b hot; do
 "$out/usb81" "$trace" same <"$src/usb-$trace.txt"
done
for trace in a b hot; do
 for mode in same seed;do "$out/usb84" "$trace" "$mode" <"$src/usb-$trace.txt"; done
done
gcc -std=gnu11 -Wall -Wextra -Werror -O2 -DLAB82 "$src/replay-usb.c" -o "$out/wifi82"
for trace in wifi-1 wifi-2; do
 "$out/wifi82" "$trace" same <"$src/$trace.txt"
 "$out/usb84" "$trace" same <"$src/$trace.txt"
done
gcc -std=gnu11 -Wall -Wextra -Werror -O2 -DLAB83 "$src/replay-usb.c" -o "$out/wifi83"
for trace in smart2 smart3;do
 "$out/wifi83" "$trace" same <"$src/$trace.txt"
 "$out/usb84" "$trace" same <"$src/$trace.txt"
done
echo 'PASS Lab83 two Wi-Fi traces, unchanged UL limits'
echo 'PASS Lab82 Wi-Fi decisions and Lab84 upload guard'
echo 'PASS Lab81 USB decisions and Lab84 no startup halving'
aarch64-linux-gnu-gcc -std=gnu11 -Wall -Wextra -Werror -static -Os -s "$src/auto.c" -o "$out/q10-autorate"
