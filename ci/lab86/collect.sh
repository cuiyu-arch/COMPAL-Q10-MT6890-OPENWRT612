#!/usr/bin/env bash
set -euo pipefail
k=$1
out=$2
abi=6.12.118-q10-openwrt-nvmex-P20-Lab86
cp "$k/arch/arm64/boot/Image" "$k"/{Module.symvers,modules.builtin,include/config/kernel.release} "$out/"
cp "$k/.config" "$out/config"
grep -Fxq "$abi" "$out/kernel.release"
if [[ -n ${Q10_INIT_FILES:-} ]]; then
    grep -aFq Q10_LAB56_CONFIG_DEFER_FAILED "$k/usr/initramfs_data.cpio"
    sed -i 's|^CONFIG_INITRAMFS_SOURCE=.*|CONFIG_INITRAMFS_SOURCE="early.list"|' "$out/config"
else
    grep -Fxq 'CONFIG_INITRAMFS_SOURCE=""' "$out/config"
fi
for cfg in NET_SCH_CAKE IFB NET_ACT_MIRRED MTK_ECCCI_DRIVER DEBUG_FS; do
    grep -Fxq "CONFIG_$cfg=y" "$out/config"
done
for driver in mtu3 phy-mtk-tphy spmi-mtk-pmif xhci-mtk-hcd q10_power p16-power q10_sgm7220 q10_usb_guard q10_led q10_ppe; do
    grep -Fq "/$driver.ko" "$out/modules.builtin"
done
for marker in 'Lab56 built-in RT9467' 'Lab56 xHCI boot bound' 'Lab56 built-in MTU3 ready' \
    '#Lab86 SMP' 'lab=86 not_ready=' 'q10_sim1_eint' 'Q10 SIM1: stock EINT configuration' \
    'q10_rx_mem' 'Q10 MD1 padding: returned' 'q10_ppe_uplink_ready' 'q80ee class='; do
    grep -aFq "$marker" "$out/Image" || { echo "Missing kernel marker $marker" >&2; exit 1; }
done
for mod in "$out"/external/*.ko; do
    modinfo -F vermagic "$mod" | grep -Fq "$abi "
done
test "$(modinfo -F version "$out/external/q10_qdma_flow.ko")" = 86.0
grep -aFq 'q10_ap_watermarks=96/48' "$out/external/moal.ko"
grep -aFq 'en=%u stb=%u' "$out/external/q10_rf_pmic.ko"
dtc -q -I dts -O dtb -o "$out/mt6890-q10-lab86-p20.dtb" ci/lab86/q10.dts
dtc -q -I dts -O dtb -o "$out/mt6890-q10-lab86-p16.dtb" ci/lab86/q10-p16.dts
python3 ci/lab86/check_dtb.py "$out"
(cd "$k" && find . -type f -name '*.ko' | LC_ALL=C sort >"$out/modules.list" &&
    test -s "$out/modules.list" && tar czf "$out/modules.tar.gz" -T "$out/modules.list")
cp ci/lab86/README.md "$out/"
(cd "$out" && sha256sum Image *.dtb config kernel.release Module.symvers modules.builtin \
    modules.list modules.tar.gz external/*.ko q10-root README.md >SHA256SUMS && sha256sum -c SHA256SUMS)
