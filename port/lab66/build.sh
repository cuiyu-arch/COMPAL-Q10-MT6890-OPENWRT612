#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab66
out=$PWD/out/lab66
base=$(cat out/lab65/last)
ubi_base=$(cat out/lab61/last)
tools=$(cat out/lab56/last)
kernel=$(cat out/lab56/tree)
printf '%s  %s\n' \
    85c45af8af96ebae9a378d2290845d1d39961a7247d67d7465b7dfaa19734f9e \
    "$base/images/rootfs-p20.ubi" | sha256sum -c -

mkdir -p "$out"
w=$(mktemp -d "$out/build.XXXXXX")
r="$w/root"
dst="$w/images"
m="$w/module"
mkdir "$dst" "$w/check" "$w/p19" "$m"
cp -a "$base/root" "$r"
cp "$src"/{Makefile,q10_qdma_flow.c} "$m/"
make -s -C "$kernel" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- M="$m" modules
profile=$(cat "$kernel/include/config/kernel.release")
modinfo -F vermagic "$m/q10_qdma_flow.ko" | grep -F "$profile "
install -m 644 "$m/q10_qdma_flow.ko" "$r/lib/q10/"
(
    cd "$r/lib/q10"
    sed -i '/  q10_qdma_flow\.ko$/d' SHA256SUMS
    sha256sum q10_qdma_flow.ko >> SHA256SUMS
    sha256sum -c SHA256SUMS >/dev/null
)
install -m 755 "$src/q10-qdma-flow" "$r/usr/sbin/"
python3 "$src/patch.py" "$r"
sh -n "$r/usr/sbin/q10-qdma-flow"
sh -n "$r/usr/sbin/q10-ports"
for f in usr/sbin/q10-qdma-flow usr/libexec/q10-usb-detail lib/q10/q10_usb_diag.ko usr/sbin/q10-qdma-trial \
         usr/libexec/rpcd/q10-uplink-probe usr/libexec/q10-ppe-control etc/config/firewall; do
    cmp "$r/$f" "$base/root/$f"
done
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
test "$(wc -l < "$w/changes")" = 5

. "$ubi_base/ubi61.sh"
for check in "$w"/check/*/rootfs; do
    for f in lib/q10/q10_qdma_flow.ko lib/q10/SHA256SUMS usr/sbin/q10-qdma-flow \
             usr/libexec/rpcd/q10 www/luci-static/resources/view/q10/about.js \
             usr/sbin/q10-ports lib/q10/q10_usb_diag.ko usr/libexec/q10-usb-detail \
             usr/libexec/q10-ppe-control etc/config/firewall; do
        cmp "$r/$f" "$check/$f"
    done
done
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
cp out/p19/q10-image "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
(
    cd "$dst"
    . "$tools/sign28.sh"
)
qemu-aarch64 "$r/usr/libexec/q10-image" offline "$dst/Q10-P20-LuCI.ubi"
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab66-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" > "$out/last"
sha256sum "$out/rootfs.ubi" "$out/Lab66-LuCI.ubi"
