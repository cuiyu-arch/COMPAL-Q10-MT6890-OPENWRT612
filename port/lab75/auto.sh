#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
src=port/lab75
out=out/lab75
gcc -std=gnu11 -Werror -Wall -Wextra -O2 "$src/test-policy.c" -o "$out/test-policy"
"$out/test-policy"
aarch64-linux-gnu-gcc -std=gnu11 -Wall -Wextra -Werror -static -Os -s "$src/auto.c" -o "$out/q10-autorate"
