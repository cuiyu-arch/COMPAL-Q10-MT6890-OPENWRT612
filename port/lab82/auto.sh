#!/bin/bash
set -euo pipefail
ulimit -c 0
cd "$(dirname "$0")/../.."
src=port/lab82
out=out/lab82
gcc -std=gnu11 -Werror -Wall -Wextra -O2 "$src/test-policy.c" -o "$out/test-policy"
"$out/test-policy"
for rev in 79 82; do
 opts=()
 if [ "$rev" = 79 ];then opts=(-DOLD);fi
 gcc -std=gnu11 -Werror -Wall -Wextra -O2 "${opts[@]}" "$src/replay.c" -o "$out/replay$rev"
 "$out/replay$rev" <"$src/lab79-usb.txt"
done
# Verify the release reproduces the reference decisions before checking
# the new policy on identical traffic samples and its production seeds.
gcc -std=gnu11 -Wall -Wextra -Werror -O2 -DLAB81 "$src/replay-usb.c" -o "$out/usb81"
gcc -std=gnu11 -Wall -Wextra -Werror -O2 "$src/replay-usb.c" -o "$out/usb82"
for trace in b hot; do
 "$out/usb81" "$trace" same <"$src/usb-$trace.txt"
done
for trace in a b hot; do
 for mode in same seed;do "$out/usb82" "$trace" "$mode" <"$src/usb-$trace.txt"; done
done
echo 'PASS Lab81 USB decisions and Lab82 no startup halving'
aarch64-linux-gnu-gcc -std=gnu11 -Wall -Wextra -Werror -static -Os -s "$src/auto.c" -o "$out/q10-autorate"
