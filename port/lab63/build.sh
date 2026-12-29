#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab63
out=$PWD/out/lab63
base=$(cat out/lab62/last)
ubi_base=$(cat out/lab61/last)
tools=$(cat out/lab56/last)
kernel=$(cat out/lab56/tree)
printf '%s  %s\n' \
    56615b2af5e6e845820343f459df2227652999d76d5145e3e1b0153234503c47 \
    "$base/images/rootfs-p20.ubi" | sha256sum -c -

mkdir -p "$out"
w=$(mktemp -d "$out/build.XXXXXX")
r="$w/root"
dst="$w/images"
m="$w/module"
mkdir "$dst" "$w/check" "$w/p19" "$m"
cp -a "$base/root" "$r"
cp "$src"/{Makefile,q10_qdma_trial.c,q10_usb_diag.c} "$m/"
make -s -C "$kernel" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- M="$m" modules
profile=$(cat "$kernel/include/config/kernel.release")
for module in q10_qdma_trial q10_usb_diag; do
    modinfo -F vermagic "$m/$module.ko" | grep -F "$profile "
    install -m 644 "$m/$module.ko" "$r/lib/q10/"
done
(
    cd "$r/lib/q10"
    sha256sum q10_qdma_trial.ko q10_usb_diag.ko >> SHA256SUMS
    sha256sum -c SHA256SUMS >/dev/null
)
install -m 755 "$src/q10-usb-detail" "$r/usr/libexec/"
install -m 755 "$src/q10-qdma-trial" "$r/usr/sbin/"
python3 "$src/patch.py" "$r"
for f in usr/sbin/q10-ports usr/sbin/q10-qdma-trial usr/libexec/q10-usb-detail; do
    sh -n "$r/$f"
done
if command -v node >/dev/null; then
    node --check "$r/www/luci-static/resources/view/q10/overview.js"
fi
cmp "$r/usr/libexec/rpcd/q10-uplink-probe" "$base/root/usr/libexec/rpcd/q10-uplink-probe"
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
test "$(wc -l < "$w/changes")" = 9

. "$ubi_base/ubi61.sh"
for check in "$w"/check/*/rootfs; do
    for f in lib/q10/q10_qdma_trial.ko lib/q10/q10_usb_diag.ko lib/q10/SHA256SUMS \
             usr/sbin/q10-ports usr/sbin/q10-qdma-trial usr/libexec/q10-usb-detail \
             usr/libexec/rpcd/q10-uplink-probe usr/libexec/q10-ppe-control etc/config/firewall; do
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
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab63-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" > "$out/last"
sha256sum "$out/rootfs.ubi" "$out/Lab63-LuCI.ubi"
