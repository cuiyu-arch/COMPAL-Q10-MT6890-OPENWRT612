#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab79
out=$PWD/out/lab79
base=$(cat out/lab78/last)
ubi_base=$(cat out/lab61/last)
tools=$(cat out/lab56/last)
kernel=$(cat "$out/tree")
echo "b8974e0d59f26f1656073aa6bacadab7600292bec881ea33f25081f1023ef324  $base/images/rootfs-p20.ubi" | sha256sum -c -
bash "$src/auto.sh"
python3 port/lab73/replay.py
python3 port/lab74/watch_test.py


bash "$src/flow.sh"
test "$(modinfo -F version "$out/modules/q10_qdma_flow.ko")" = 79.0
install -m 755 "$out/q10-image.arm64" "$out/q10-image"
w=$(mktemp -d "$out/build.XXXXXX")
echo "$w" > "$out/current"
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check" "$w/p19"
cp -a "$base/root" "$r"
abi=$(cat "$kernel/include/config/kernel.release")
test "$abi" = 6.12.118-q10-openwrt-nvmex-P20-Lab79
for f in "$r"/lib/q10/*.ko; do
 n=$(basename "$f")
 install -m 644 "$out/modules/$n" "$f"
 test "$(modinfo -F vermagic "$f" | cut -d' ' -f1)" = "$abi"
done
(cd "$r/lib/q10"; sha256sum *.ko > SHA256SUMS;sha256sum -c SHA256SUMS)
install -m 755 "$out/q10-image" "$r/usr/libexec/"


python3 "$src/patch.py" "$r"
install -m755 "$out/q10-autorate" "$r/usr/libexec/"
install -m755 "$src/q10-sqm" "$r/usr/libexec/"
install -m644 "$src/history.lua" "$src/ambr.lua" "$r/usr/lib/q10/"
python3 "$src/test-lua.py" "$r"
install -m644 "$src/flow.js" "$src/ppe.js" "$r/www/luci-static/resources/view/q10/"
# Re-key LuCI modules after all view edits, including the kernel release renderer.
python3 port/lab10/cache.py "$r"
for f in "$r"/usr/sbin/{q10-qdma-flow,q10-ports,q10-usb-up,q10-wifi-probe,q10-modem-ram-start,q10-provision} "$r"/usr/libexec/{q10-ppe-control,q10-flow,rpcd/q10}; do sh -n "$f";done
for f in usr/sbin/q10-charge usr/sbin/q10-usb-config usr/libexec/q10-flow usr/lib/q10/q10-ppe.lua usr/sbin/q10-qdma-flow usr/sbin/q10-qdma-trial usr/libexec/q10-wifi-watch usr/libexec/q10-usb-detail usr/libexec/rpcd/q10-uplink-probe etc/config/firewall; do cmp "$r/$f" "$base/root/$f";done
for f in usr/libexec/q10-wifi-watch usr/libexec/q10-sqm usr/sbin/q10-qdma-trial; do sh -n "$r/$f";done
for f in header.ut themes/argon/head.ut; do
 grep -q 'luci.js?v=.*-q10-lab79-' "$r/usr/share/ucode/luci/template/$f"
done
for name in q10-ppe ambr history;do
 qemu-aarch64 -L "$r" "$r/usr/bin/lua5.1" -e "assert(loadfile('$r/usr/lib/q10/$name.lua'))"
done
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
. "$ubi_base/ubi61.sh"
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
cp "$base/root/usr/libexec/q10-image" "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
sed 's/nvmex-P20\/P20/nvmex-P20-Lab79\/P20/;s/P19_REJECTS_P20_OK/LAB78_REJECTS_LAB79_OK/' "$tools/sign28.sh" >"$w/sign79.sh"
(cd "$dst"; . "$w/sign79.sh")
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab79-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" > "$out/last"
sha256sum "$out/rootfs.ubi" "$out/Lab79-LuCI.ubi"
