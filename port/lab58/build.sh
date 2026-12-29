#!/bin/bash
# Build Lab58 userspace from the verified Lab57 rootfs.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab58
out=$PWD/out/lab58
base=$(cat out/lab57/last)
tools=$(cat out/lab56/last)
printf '%s  %s\n' \
    e1d0e5e60c35fc28eb5e76a98f36a9736260506056e7c9f4125a6375fa856579 \
    "$base/images/rootfs-p20.ubi" | sha256sum -c -
w=$(mktemp -d "$out/build.XXXXXX")
echo "$w"
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check"
cp -a "$base/root" "$r"
about=www/luci-static/resources/view/q10/about.js
card=www/luci-static/resources/q10-support-qr.png
install -m 644 "$src/about.js" "$r/$about"
install -m 644 "$src/q10-support-qr.png" "$r/$card"
test "$(grep -c 'system_lab Lab57' "$r/usr/libexec/rpcd/q10")" = 1
sed -i 's/system_lab Lab57/system_lab Lab58/' "$r/usr/libexec/rpcd/q10"
sh -n "$r/usr/libexec/rpcd/q10"
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
test "$(wc -l < "$w/changes")" = 3
test ! -e "$r/etc/q10/lab56-diag"
cmp "$base/root/usr/sbin/q10-diag" "$r/usr/sbin/q10-diag"
. "$tools/ubi23.sh"
for check in "$w"/check/*/rootfs; do
    cmp "$src/about.js" "$check/$about"
    cmp "$src/q10-support-qr.png" "$check/$card"
done
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
mkdir "$w/p19"
cp out/p19/q10-image "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
(
 cd "$dst"
 . "$tools/sign28.sh"
)
qemu-aarch64 "$r/usr/libexec/q10-image" offline "$dst/Q10-P20-LuCI.ubi"
printf '%s\n' "$w" > "$out/last"
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab58-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
sha256sum "$out/rootfs.ubi" "$out/Lab58-LuCI.ubi"
