#!/bin/bash
# Build Lab86 kernel, module set and signed root filesystem as a single release.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab86
out=$PWD/out/lab86
base=$(cat out/lab85/last)
ubi_base=$(cat out/lab61/last)
tools=$(cat out/lab56/last)
echo "9708c56d65fbc5b5b9de6ec1e4db6e720a4e0d14165d006ba99f28d2628ebe6a  $base/images/rootfs-p20.ubi" | sha256sum -c -
echo "b33099fc94108fa3d3d395d080562b288096e251746f2667c5ccbb33103239d4  $base/root/usr/libexec/q10-image" | sha256sum -c -
mkdir -p "$out"
w=$(mktemp -d "$out/build.XXXXXX")
echo "$w" >"$out/current"
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check" "$w/p19"
cp -a "$base/root" "$r"
kernel=$(cat "$out/tree")
test "$(modinfo -F version "$out/modules/q10_qdma_flow.ko")" = 86.0
install -m755 "$src/q10-sim-read" "$r/usr/libexec/"
install -m644 "$src/sim86.lua" "$r/usr/lib/q10/"
abi=$(cat "$kernel/include/config/kernel.release")
test "$abi" = 6.12.118-q10-openwrt-nvmex-P20-Lab86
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
 grep -q 'luci.js?v=.*-q10-lab86-' "$r/usr/share/ucode/luci/template/$f"
done
qemu-aarch64 -L "$r" "$r/usr/bin/ucode" -T -c -o "$w/footer.uc" "$r/usr/share/ucode/luci/template/footer.ut"
qemu-aarch64 -L "$r" "$r/usr/bin/lua5.1" -e "assert(loadfile('$r/usr/lib/q10/q10-ppe.lua'))"
for f in etc/init.d/log usr/libexec/q10-sim-read usr/sbin/{q10-usb-up,q10-sim-watch,q10-ports,q10-diag} usr/libexec/{q10-md-recover,q10-cell-watch,q10-wifi-watch,rpcd/q10,rpcd/q10-uplink-probe};do
 sh -n "$r/$f"
 qemu-aarch64 -L "$r" "$r/bin/busybox" sh -n "$r/$f"
done
python3 "$src/test-recovery.py" "$r"
python3 "$src/test-sim.py" "$r"
python3 "$src/check.py" "$base/root" "$r"
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
. "$ubi_base/ubi61.sh"
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
cp "$(cat out/lab85/last)/root/usr/libexec/q10-image" "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
sed 's/nvmex-P20\/P20/nvmex-P20-Lab86\/P20/;s/P19_REJECTS_P20_OK/LAB85_REJECTS_LAB86_OK/' "$tools/sign28.sh" >"$w/sign86.sh"
(cd "$dst"; . "$w/sign86.sh")
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab86-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" > "$out/last"
cp "$w/changes" "$out/changes.txt"
(cd "$out"; sha256sum rootfs.ubi Lab86-LuCI.ubi >final-check; cat final-check)
