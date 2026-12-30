#!/usr/bin/env bash
# Always start with verified upstream sources, never reuse a previous Lab build.
set -euo pipefail
cd "$(dirname "$0")/../.."
[[ $# == 0 ]] || { echo "Use Q10_INIT_FILES to supply the local early userspace" >&2; exit 2; }

export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
export KBUILD_BUILD_USER=q10-lab88 KBUILD_BUILD_HOST=mt6890 KBUILD_BUILD_VERSION=Lab88
export JOBS=${JOBS:-$(nproc)}
version=6.12.118
sha=08308460320e852ac0745b2be3c7ae1cd81bdad713506ed7d817ba1ec9e1a5a5
archive=${LINUX_TARBALL:-"$PWD/downloads/linux-$version.tar.xz"}
[[ $PWD != *[[:space:]]* ]] || { echo "Use a checkout path without whitespace" >&2; exit 1; }
mkdir -p build out downloads
if [[ ! -f "$archive" ]]; then
    curl -fL --retry 3 -o "$archive.part" "https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-$version.tar.xz"
    echo "$sha  $archive.part" | sha256sum -c -
    mv "$archive.part" "$archive"
fi
echo "$sha  $archive" | sha256sum -c -
work=$(mktemp -d "${Q10_WORKDIR:-$PWD/build}/lab88.XXXXXXXX")
out=$(mktemp -d "$PWD/out/source-lab88.XXXXXXXX")
echo "Working tree: $work"
k="$work/linux-$version"
tar -xJf "$archive" -C "$work"
patch -s -d "$k" --fuzz=0 --batch --forward -p1 <ci/linux.patch
cp -R ci/linux/. "$k/"
mkdir -p "$k/drivers/q10"
cp ci/lab86/Makefile.q10 "$k/drivers/q10/Makefile"
cp port/lab25/{charge,q10_impe_clock,q10_sgm7220,q10_usb_guard,q10_usb_switch,q10_vusb}.c \
   port/lab25/batadc.h port/lab56/{adc,fast,limits,otg,p16-charge,p16-power,policy,q10_led,q10_power,reference}.c \
   port/lab56/{cell50e,eta,led-pattern,soc50e,usb-board}.h "$k/drivers/q10/"
cp port/lab56/ppe/*.inc port/lab71/grace.inc port/lab73/orphan.inc "$k/drivers/net/q10ppe/"
cp port/lab77/retrieve.inc "$k/drivers/misc/mediatek/ccci_util/q77-retrieve.inc"
cp port/lab77/rx.inc "$k/drivers/misc/mediatek/eccci/hif/q77-rx.inc"
patch -s -d "$k" --fuzz=0 --batch --forward -p1 <ci/lab86/linux.patch
python3 port/lab86/kernel.py "$k"
cp ci/config "$k/.config"
patch -s -d "$k" --fuzz=0 --batch --forward -p1 <ci/lab86/config.patch
patch -s -d "$k" --fuzz=0 --batch --forward -p1 <port/lab87/isolation.patch
patch -s -d "$k" --fuzz=0 --batch --forward -p1 <port/lab88/med.patch
"$k/scripts/config" --file "$k/.config" --set-str LOCALVERSION "-q10-openwrt-nvmex-P20-Lab88" -e JUMP_LABEL
make -s -C "$k" olddefconfig
grep -Fxq 'CONFIG_JUMP_LABEL=y' "$k/.config"
python3 port/lab88/test_handoff.py "$k"
make -s -C "$k" -j"$JOBS" Image modules
bash port/lab88/modules.sh "$k" "$work" "$out"
if [[ -n ${Q10_INIT_FILES:-} ]]; then
    bash ci/lab86/initramfs.sh "$k" "$work" "$out" "$Q10_INIT_FILES"
fi
# Both DTBs retain the verified Lab86 layout and properties.
sed -e 's/Lab86/Lab88/g;s/lab=86/lab=88/g;s/86\.0/88.0/g' \
    -e "s/'q10_rx_mem'/'base_ready=%d residual=%u' 'q10_forward' 'q10_rx_mem'/" ci/lab86/collect.sh >"$work/collect.sh"
bash "$work/collect.sh" "$k" "$out"
echo "$k" >out/source-lab88.tree
echo "$out" >out/source-lab88.last
echo "Lab88 artifacts: $out"
