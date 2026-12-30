#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab89e
s=$(cat out/source-lab89e.last)
k=$(cat out/source-lab89e.tree)
test "$(cat "$s/kernel.release")" = 6.12.118-q10-openwrt-nvmex-P20-Lab89E
test "$(cat "$k/include/config/kernel.release")" = "$(cat "$s/kernel.release")"
(cd "$s"; sha256sum -c SHA256SUMS)
cmp "$s/Image" "$k/arch/arm64/boot/Image"
cmp "$s/config" <(sed '/^CONFIG_LOCALVERSION=/s/Lab89"/Lab89E"/' out/lab89/config)
grep -aFq Q10_EARLY_AUTO_UNAVAILABLE "$k/usr/initramfs_data.cpio"
for token in 'L89E direct probe' 'L89E direct request9' 'bc12-late-recheck' 'compal,q10-rt9467-p16-lab37' 'sink_host=1' 'isolated_stall=' 'Lab89E P16 external USB host';do
 grep -aFq "$token" "$s/Image"
done
mkdir -p "$o/modules"
cp "$s"/{Image,kernel.release,config} "$o/"
cp "$s"/external/*.ko "$o/modules/"
for driver in drivers/pci/controller/pcie-mediatek-gen3 drivers/usb/gadget/udc/dummy_hcd drivers/phy/mediatek/phy-mtk-pcie; do
 cp "$k/$driver.ko" "$o/modules/"
done
for profile in p20 p16;do
 cmp "$s/mt6890-q10-lab86-$profile.dtb" "out/lab89/$profile-fdt.dtb"
 cp "out/lab89/$profile-fdt.dtb" "$o/"
done
Q10_KERNEL_OUTPUT=out/lab89e python3 scripts/probe_p12.py >"$o/probe.log" 2>&1 || { tail -8 "$o/probe.log"; exit 1; }
echo PASS Lab89E module set, DT and placement
