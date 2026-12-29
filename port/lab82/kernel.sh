#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab82
src=$PWD/port/lab82
mkdir -p "$o"/{modules,ext}
k=$o/linux
if [ ! -e "$k" ]; then cp -a "$(cat out/lab81/tree)" "$k"; fi
echo "$k" >"$o/tree"
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KBUILD_BUILD_USER=q10-lab82 KBUILD_BUILD_HOST=mt6890 KBUILD_BUILD_VERSION=Lab82
python3 "$src/kernel.py" "$k"
sed "s|$PWD/out/p20/modules/|$o/modules/|g" out/lab56/initramfs.list >"$o/initramfs.list"
"$k/scripts/config" --file "$k/.config" --set-str LOCALVERSION '-q10-openwrt-nvmex-P20-Lab82' --set-str INITRAMFS_SOURCE "$o/initramfs.list"
make -s -C "$k" olddefconfig
make -s -C "$k" -j10 modules_prepare
test "$(cat "$k/include/config/kernel.release")" = 6.12.118-q10-openwrt-nvmex-P20-Lab82
m=$o/ext/nandx
if [ ! -d "$m" ];then cp -a build/imei-gate-p20/nandx "$m";fi
make -s -C "$k" M="$m" clean
make -s -C "$k" -j8 M="$m" modules
cp "$m"/*.ko "$o/modules/"
make -s -C "$k" -j10 Image modules
cp "$k/.config" "$o/config"
cp "$k/arch/arm64/boot/Image" "$o/Image"
for marker in 'Linux version 6.12.118-q10-openwrt-nvmex-P20-Lab82 ' '#Lab82 SMP' 'ct4_retired=' 'ct6_retired=' 'q10_ppe_uplink_ready' 'q10_rx_mem';do grep -aFq "$marker" "$o/Image";done
grep -aFq 'Q10 MD1 padding: returned' "$o/Image"
Q10_KERNEL_OUTPUT=out/lab82 python3 scripts/probe_p12.py >"$o/probe.log" 2>&1 || { tail -12 "$o/probe.log"; exit 1; }
grep -aFq 'q80ee class=' "$o/Image"
echo KERNEL_OK
