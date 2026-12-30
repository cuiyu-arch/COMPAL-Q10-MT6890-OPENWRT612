#!/usr/bin/env bash
# Stage an already-built kernel for local signing without rebuilding another source tree.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$(cat out/source-lab87.last)
k=$(cat out/source-lab87.tree)
out=$PWD/out/lab87
test "$(cat "$src/kernel.release")" = 6.12.118-q10-openwrt-nvmex-P20-Lab87
cmp "$k/arch/arm64/boot/Image" "$src/Image"
grep -aFq 'Q10_LAB56_CONFIG_DEFER_FAILED' "$k/usr/initramfs_data.cpio"
(cd "$src"; sha256sum -c SHA256SUMS)
mkdir -p "$out/modules"
cp "$src/Image" "$src/config" "$src/kernel.release" "$out/"
cp "$src"/external/*.ko "$out/modules/"
for driver in drivers/pci/controller/pcie-mediatek-gen3 drivers/usb/gadget/udc/dummy_hcd drivers/phy/mediatek/phy-mtk-pcie; do
    cp "$k/$driver.ko" "$out/modules/"
done
for profile in p20 p16; do
    cp "$src/mt6890-q10-lab86-$profile.dtb" "$out/$profile-fdt.dtb"
done
echo "$k" >"$out/tree"
Q10_KERNEL_OUTPUT=out/lab87 python3 scripts/probe_p12.py >"$out/probe.log" 2>&1 || { tail -12 "$out/probe.log"; exit 1; }
