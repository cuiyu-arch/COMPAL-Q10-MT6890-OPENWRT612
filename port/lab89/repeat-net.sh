#!/bin/bash
# Repeat on the same verified root. Do not mix results from different builds.
set -euo pipefail
cd "$(dirname "$0")/../.."
o=${Q10_NET_OUT:-$PWD/out/lab89}
r="$(cat "$o/last")/root"
cmp "$o/q10-autorate" "$r/usr/libexec/q10-autorate"
inputs=("$o/Image" "$o/placement-loader-hint.bin" "$o/rootfs.ubi" "$o/q10-autorate"
        "$r/usr/libexec/q10-autorate" port/lab89/{net-test.sh,net-check,live-check})
id=$(sha256sum "${inputs[@]}")
dir=$(mktemp -d "$o/arm.XXXXXX")
printf '%s\n' "$id" >"$dir/inputs"
for i in 1 2 3;do
 for mode in heavy paced;do
  profile=
  if [ "$mode" = paced ];then profile=paced;fi
  log="$dir/arm-$mode-$i.log"
  if ! Q10_NET_PROFILE=$profile bash port/lab89/net-test.sh "$r";then
   echo "FAIL $mode $i" >&2
   exit 1
  fi
  cp "$o/net-test.log" "$log"
  test "$(sha256sum "${inputs[@]}")" = "$id"
 done
done
cp "$dir"/arm-*.log "$o/"
sha256sum "$o/Image" "$o/q10-autorate" "$o/rootfs.ubi" port/lab89/net-test.sh | sed 's|  .*/|  |' >"$o/arm-input.sha256"
echo "PASS six ARM network boots, inputs in $dir"
