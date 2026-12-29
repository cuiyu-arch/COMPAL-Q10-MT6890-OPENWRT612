#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
o=out/lab56
r=$(cat "$o/last")/root
src=port/lab56
{
 for test in link lab56 fastpath account telemetry control ct flow profile tail xmit recovery; do python3 "$src/test-$test.py"; done
 bash "$src/test.sh"
 bash "$src/test-fq.sh"
 qemu-aarch64 -L "$r" "$r/usr/bin/lua" "$src/test-led.lua" "$r/usr/lib/q10/q10-led.lua"
 qemu-aarch64 -L "$r" "$r/usr/bin/lua" "$src/test-cell.lua" "$r/usr/lib/q10/q10-radio.lua"
 python3 "$src/test-early.py"
 python3 "$src/test-summary.py"
 python3 "$src/test-watch.py"
 python3 "$src/test-sms.py"
 python3 "$src/test-bridge.py"
} 2>&1 | tee "$o/test.log"
