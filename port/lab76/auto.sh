#!/bin/bash
set -euo pipefail
ulimit -c 0
cd "$(dirname "$0")/../.."
src=port/lab76
out=out/lab76
gcc -std=gnu11 -Werror -Wall -Wextra -O2 "$src/test-policy.c" -o "$out/test-policy"
"$out/test-policy"
aarch64-linux-gnu-gcc -std=gnu11 -Wall -Wextra -Werror -static -Os -s "$src/auto.c" -o "$out/q10-autorate"
