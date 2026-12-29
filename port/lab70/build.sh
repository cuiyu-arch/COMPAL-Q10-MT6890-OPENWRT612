#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab70
out=$PWD/out/lab70
base=$(cat out/lab69/last)
ubi_base=$(cat out/lab61/last)
tools=$(cat out/lab56/last)
kernel=$(cat "$out/tree")
echo "6816ed559cdd1e02651e2be45afdf7c1f9702e4eaa1dc310cd758d91fcdca573  $base/images/rootfs-p20.ubi" | sha256sum -c -
bash "$src/flow.sh"
w=$(mktemp -d "$out/build.XXXXXX")
echo "$w" > "$out/current"
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check" "$w/p19"
cp -a "$base/root" "$r"
abi=$(cat "$kernel/include/config/kernel.release")
test "$abi" = 6.12.118-q10-openwrt-nvmex-P20-Lab70
for f in "$r"/lib/q10/*.ko; do
 n=$(basename "$f")
 install -m 644 "$out/modules/$n" "$f"
 test "$(modinfo -F vermagic "$f" | cut -d' ' -f1)" = "$abi"
done
(cd "$r/lib/q10"; sha256sum *.ko > SHA256SUMS;sha256sum -c SHA256SUMS)
install -m 755 "$out/q10-image" "$r/usr/libexec/"
install -m 755 "$src/q10-qdma-flow" "$r/usr/sbin/"
python3 "$src/patch.py" "$r"
# Re-key LuCI modules after all view edits, including the kernel release renderer.
python3 port/lab10/cache.py "$r"
for f in "$r"/usr/sbin/{q10-qdma-flow,q10-ports,q10-usb-up,q10-wifi-probe,q10-modem-ram-start,q10-provision} "$r"/usr/libexec/{q10-ppe-control,q10-flow,rpcd/q10}; do sh -n "$f";done
for f in usr/libexec/q10-usb-detail usr/sbin/q10-qdma-trial usr/libexec/rpcd/q10-uplink-probe etc/config/firewall; do cmp "$r/$f" "$base/root/$f";done
for f in header.ut themes/argon/head.ut; do
 grep -q 'luci.js?v=.*-q10-lab70-' "$r/usr/share/ucode/luci/template/$f"
done
qemu-aarch64 -L "$r" "$r/usr/bin/lua5.1" -e "assert(loadfile('$r/usr/lib/q10/q10-ppe.lua'))"
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
. "$ubi_base/ubi61.sh"
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
cp "$base/root/usr/libexec/q10-image" "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
sed 's/nvmex-P20\/P20/nvmex-P20-Lab70\/P20/;s/P19_REJECTS_P20_OK/LAB69_REJECTS_LAB70_OK/' "$tools/sign28.sh" >"$w/sign70.sh"
(cd "$dst"; . "$w/sign70.sh")
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab70-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" > "$out/last"
sha256sum "$out/rootfs.ubi" "$out/Lab70-LuCI.ubi"
