#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab51
k=$(cat "$o/tree")
wifi=$(mktemp -d "$o/nxp.XXXXXX")
cp -a ci/nxp-mwifiex/. "$wifi/"
python3 ci/lab25/wifi.py "$wifi" "$k" >"$wifi/flags"
python3 port/lab51/wifi.py "$wifi"
mapfile -t flags <"$wifi/flags"
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
make -s -C "$k" -j8 M="$wifi" PWD="$wifi" KERNELDIR="$k" "${flags[@]}" \
 CONFIG_IMX_SUPPORT=n CONFIG_WIFI_DIRECT_SUPPORT=n CONFIG_MFG_CMD_SUPPORT=n modules
for m in moal mlan;do
 aarch64-linux-gnu-strip --strip-debug -o "$o/$m.ko" "$wifi/$m.ko"
 modinfo -F vermagic "$o/$m.ko"|grep -F "$(cat "$k/include/config/kernel.release") "
done
grep -aq 'q10_ap_watermarks=192/96' "$o/moal.ko"
sha256sum "$o"/{mlan,moal}.ko
