#!/bin/bash
set -euo pipefail
ulimit -c 0
cd "$(dirname "$0")/../.."
src=port/lab81
out=out/lab81
gcc -std=gnu11 -Werror -Wall -Wextra -O2 "$src/test-policy.c" -o "$out/test-policy"
"$out/test-policy"
for rev in 79 81; do
 opts=()
 if [ "$rev" = 79 ];then opts=(-DOLD);fi
 gcc -std=gnu11 -Werror -Wall -Wextra -O2 "${opts[@]}" "$src/replay.c" -o "$out/replay$rev"
 "$out/replay$rev" <"$src/lab79-usb.txt"
done
aarch64-linux-gnu-gcc -std=gnu11 -Wall -Wextra -Werror -static -Os -s "$src/auto.c" -o "$out/q10-autorate"
