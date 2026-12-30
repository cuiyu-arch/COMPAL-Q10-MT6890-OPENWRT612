#!/usr/bin/env bash
# Collect and verify the X12 kernel, device tree and modules built by port/x12/kernel.sh.
set -euo pipefail
k=$1
out=$2
abi=$(cat "$k/include/config/kernel.release")
test "$abi" = 6.12.122
cp "$k/arch/arm64/boot/Image" "$out/"
cp "$k/arch/arm64/boot/dts/mediatek/mt6890-x12.dtb" "$out/"
cp "$k/.config" "$out/config"
printf '%s\n' "$abi" >"$out/kernel.release"
cp "$k/Module.symvers" "$k/modules.builtin" "$out/"
for cfg in ARCH_MEDIATEK=y MTK_CCCI_DEVICES=y MTK_MD1_SUPPORT=24 COMMON_CLK_MT6890=y \
           MTK_ECCCI_DRIVER=m MTK_NET_CCMNI=m MWIFIEX_PCIE=m MT7915E=m; do
    grep -Fxq "CONFIG_$cfg" "$out/config"
done
grep -Fxq 'CONFIG_INITRAMFS_SOURCE=""' "$out/config"
# Board identity and bring-up markers that must be present in the compiled kernel.
for marker in 'ccci_util' 'mt6890' 'X12'; do
    grep -aFq "$marker" "$out/Image" || { echo "Missing kernel marker $marker" >&2; exit 1; }
done
# Device tree must describe the X12 board.
grep -aFq 'NEC Speed Wi-Fi 5G X12' "$out/mt6890-x12.dtb"
grep -aFq 'mediatek,necpf' "$out/mt6890-x12.dtb"
(cd "$k" && find . -type f -name '*.ko' | LC_ALL=C sort >"$out/modules.list")
test -s "$out/modules.list"
(cd "$k" && tar czf "$out/modules.tar.gz" -T "$out/modules.list")
cp ci/x12/README.md "$out/"
(cd "$out" && sha256sum Image mt6890-x12.dtb config kernel.release Module.symvers \
    modules.builtin modules.list modules.tar.gz README.md >SHA256SUMS && sha256sum -c SHA256SUMS)
