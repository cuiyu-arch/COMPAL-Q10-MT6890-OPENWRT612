#!/bin/bash
# Both direct profiles use this kernel with different DTs. Never edit the Lab73 tree.
set -euo pipefail
cd "$(dirname "$0")/../.."
o="$PWD/out/lab73-compat"
base=$(realpath "$(cat out/lab73/tree)")
k="$o/linux"
mkdir -p "$o"
test "$base" = "$PWD/out/lab73/linux"
test "$(realpath "$o")" = "$o"
echo "f032bcfbd476f1763843e071e4844656fb220c409fa8d5891a6cec9da50dffba  $base/arch/arm64/boot/Image" | sha256sum -c -
echo "edb2174042e6b67bc1e0f5aa8026e43aa37a0c83dffe33d2cc1e6de9be3a319c  port/lab37/p16-power.c" | sha256sum -c -
cmp port/lab56/p16-power.c "$base/drivers/q10/p16-power.c"
if [ ! -e "$k" ]; then cp -a --reflink=auto "$base" "$k"; fi
test "$(realpath "$k/drivers/q10")" = "$k/drivers/q10"
cmp "$base/.config" "$k/.config"
cmp port/lab37/p16-charge.c "$base/drivers/q10/p16-charge.c"
grep -q 'if (!vbus || otg_sx->role_sw_used)' "$k/drivers/usb/mtu3/mtu3_dr.c"
cp port/lab73-compat/{p16-power.c,direct-role.h} "$k/drivers/q10/"
cmp port/lab37/p16-charge.c "$k/drivers/q10/p16-charge.c"
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KBUILD_BUILD_USER=q10-lab73 KBUILD_BUILD_HOST=mt6890 KBUILD_BUILD_VERSION=Lab73
make -s -C "$k" -j8 Image modules
cmp "$base/Module.symvers" "$k/Module.symvers"
cmp "$base/.config" "$k/.config"
cmp "$base/drivers/q10/q10_power.o" "$k/drivers/q10/q10_power.o"
cmp "$base/usr/initramfs_inc_data" "$k/usr/initramfs_inc_data"
test "$(cat "$k/include/config/kernel.release")" = 6.12.118-q10-openwrt-nvmex-P20-Lab73
cp "$k/.config" "$o/config"
cp "$k/arch/arm64/boot/Image" "$o/Image"
for marker in 'Lab73 P16 external USB host' 'compal,q10-rt9467-p16-lab37' 'data_host=1' 'sink_host=1' 'lab=73 not_ready=' 'ct6_retired='; do
 grep -aFq "$marker" "$o/Image"
done
Q10_KERNEL_OUTPUT=out/lab73-compat python3 scripts/probe_p12.py
sha256sum "$o/Image" "$base/arch/arm64/boot/Image"
