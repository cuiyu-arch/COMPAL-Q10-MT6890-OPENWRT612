#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
o=$PWD/out/lab74
k=$(cat "$o/tree")
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
for path in drivers/pci/controller/pcie-mediatek-gen3 drivers/usb/gadget/udc/dummy_hcd drivers/phy/mediatek/phy-mtk-pcie;do
 cp "$k/$path.ko" "$o/modules/"
done
m=$o/ext/board
mkdir -p "$m"
cp port/product1/q10_cpu_clock.c port/rf-pmic/{q10_rf_pmic.c,*.h} port/product2/{m2_*,*.h} "$m/"
cp port/lab18/{q10_rate.c,q10_dvfs.c,*.h} port/lab59/{q10_buttons.c,button-policy.h,buttons.c} port/lab63/{q10_qdma_trial.c,q10_usb_diag.c,Makefile} "$m/"
echo 'obj-m += q10_buttons.o q10_cpu_clock.o q10_rf_pmic.o q10_dvfs.o q10_rate.o q10_lvts.o
q10_lvts-y := m2_soc_temp_lvts.o m2_lvts_v5.o' >> "$m/Makefile"
make -s -C "$k" M="$m" clean
make -s -C "$k" -j8 M="$m" modules
cp "$m"/*.ko "$o/modules/"
sed 's|out/lab56|out/lab74|g' port/lab56/build-wifi.sh >port/lab74/build-wifi.sh
bash port/lab74/build-wifi.sh
cp "$o"/{mlan,moal}.ko "$o/modules/"
ls "$o/modules"
