#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab73-compat
out=$PWD/out/lab73-compat
base=$(cat out/lab73/last)
ubi_base=$(cat out/lab61/last)
echo "998a23939914d47d5e2a7d31556f5083d4c69d714e018760c40be3f46b78e37e  $base/images/rootfs-p20.ubi" | sha256sum -c -
w=$(mktemp -d "$out/build.XXXXXX")
r=$w/root
dst=$w/images
mkdir "$w/check" "$w/p19" "$dst"
cp -a "$base/root" "$r"
python3 "$src/patch.py" "$r"
python3 port/lab10/cache.py "$r"
for f in usr/libexec/rpcd/q10 usr/sbin/{q10-ports,q10-usb-config,q10-usb-up,q10-charge-p16}; do
 test -x "$r/$f"
 sh -n "$r/$f"
 qemu-aarch64 -L "$r" "$r/bin/busybox" sh -n "$r/$f"
done
diff -qr --no-dereference "$base/root" "$r" >"$w/changes" || test "$?" = 1
cat "$w/changes"
test "$(wc -l <"$w/changes")" = 10
(cd "$r/lib/q10"; sha256sum -c SHA256SUMS)
. "$ubi_base/ubi61.sh"
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
cp "$base/p19/q10-image" "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
(cd "$dst"; . "$base/sign73.sh")
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab73-USB-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" >"$out/last"
sha256sum "$out/rootfs.ubi" "$out/Lab73-USB-LuCI.ubi"
