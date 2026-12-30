#!/bin/bash
# Build Lab87 kernel, module set and signed root filesystem as a single release.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab87
out=$PWD/out/lab87
base=$(cat out/lab86/last)
ubi_base=$(cat out/lab61/last)
tools=$(cat out/lab56/last)
echo "d53ef46647f4eb6e2bc86602738ba64e9f358ea07ea5192de992fc1f76a294ee  $base/images/rootfs-p20.ubi" | sha256sum -c -
echo "0d3828842a94aeba6fce00358bf9053bd090dacd87193b8093b270c57010baaf  $base/root/usr/libexec/q10-image" | sha256sum -c -
mkdir -p "$out"
w=$(mktemp -d "$out/build.XXXXXX")
echo "$w" >"$out/current"
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check" "$w/p19"
cp -a "$base/root" "$r"
test "$(modinfo -F version "$out/modules/q10_qdma_flow.ko")" = 87.0
abi=$(cat "$out/kernel.release")
test "$abi" = 6.12.118-q10-openwrt-nvmex-P20-Lab87
for f in "$r"/lib/q10/*.ko; do
 n=$(basename "$f")
 install -m 644 "$out/modules/$n" "$f"
 test "$(modinfo -F vermagic "$f" | cut -d' ' -f1)" = "$abi"
done
(cd "$r/lib/q10"; sha256sum *.ko > SHA256SUMS;sha256sum -c SHA256SUMS)
install -m 755 "$out/q10-image.arm64" "$r/usr/libexec/q10-image"


python3 "$src/patch.py" "$r"
python3 port/lab10/cache.py "$r"
for f in header.ut themes/argon/head.ut; do
 grep -q 'luci.js?v=.*-q10-lab87-' "$r/usr/share/ucode/luci/template/$f"
done
qemu-aarch64 -L "$r" "$r/usr/bin/ucode" -T -c -o "$w/footer.uc" "$r/usr/share/ucode/luci/template/footer.ut"
qemu-aarch64 -L "$r" "$r/usr/bin/lua5.1" -e "assert(loadfile('$r/usr/lib/q10/q10-ppe.lua'))"
for f in etc/init.d/{log,q10-services} usr/libexec/q10-sim-read usr/sbin/{q10-qdma-flow,q10-qdma-trial,q10-usb-up,q10-sim-watch,q10-ports,q10-diag} usr/libexec/{q10-ppe-control,q10-sqm,q10-flow,q10-md-recover,q10-cell-watch,q10-wifi-watch,rpcd/q10,rpcd/q10-uplink-probe};do
 sh -n "$r/$f"
 qemu-aarch64 -L "$r" "$r/bin/busybox" sh -n "$r/$f"
done
python3 port/lab86/test-recovery.py "$r"
python3 port/lab86/test-sim.py "$r"
python3 "$src/test_modes.py" "$r"
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
. "$ubi_base/ubi61.sh"
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
cp "$(cat out/lab86/last)/root/usr/libexec/q10-image" "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
sed 's/nvmex-P20\/P20/nvmex-P20-Lab87\/P20/;s/P19_REJECTS_P20_OK/LAB86_REJECTS_LAB87_OK/' "$tools/sign28.sh" >"$w/sign87.sh"
(cd "$dst"; . "$w/sign87.sh")
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab87-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" > "$out/last"
cp "$w/changes" "$out/changes.txt"
(cd "$out"; sha256sum rootfs.ubi Lab87-LuCI.ubi >final-check; cat final-check)
