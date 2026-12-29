#!/bin/bash
# Lab85 changes only the root filesystem. Lab84 users can update with LuCI.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab85
out=$PWD/out/lab85
base=$(cat out/lab84/last)
ubi_base=$(cat out/lab61/last)
tools=$(cat out/lab56/last)
echo "2c3f2cb44e4585c29b2930998dadb6f27935291a97158496e945908fb33fc6ab  $base/images/rootfs-p20.ubi" | sha256sum -c -
echo "b33099fc94108fa3d3d395d080562b288096e251746f2667c5ccbb33103239d4  $base/root/usr/libexec/q10-image" | sha256sum -c -
mkdir -p "$out"
w=$(mktemp -d "$out/build.XXXXXX")
echo "$w" >"$out/current"
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check" "$w/p19"
cp -a "$base/root" "$r"
python3 "$src/patch.py" "$r"
python3 port/lab10/cache.py "$r"
for f in header.ut themes/argon/head.ut; do
 grep -q 'luci.js?v=.*-q10-lab85-' "$r/usr/share/ucode/luci/template/$f"
done
qemu-aarch64 -L "$r" "$r/usr/bin/ucode" -T -c -o "$w/footer.uc" "$r/usr/share/ucode/luci/template/footer.ut"
qemu-aarch64 -L "$r" "$r/usr/bin/lua5.1" -e "assert(loadfile('$r/usr/lib/q10/q10-ppe.lua'))"
for f in etc/init.d/log usr/sbin/{q10-ports,q10-diag} usr/libexec/{q10-md-recover,q10-cell-watch,q10-wifi-watch,rpcd/q10,rpcd/q10-uplink-probe};do
 sh -n "$r/$f"
 qemu-aarch64 -L "$r" "$r/bin/busybox" sh -n "$r/$f"
done
python3 "$src/test-recovery.py" "$r"
python3 "$src/check.py" "$base/root" "$r"
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
. "$ubi_base/ubi61.sh"
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
cp "$(cat out/lab83/last)/root/usr/libexec/q10-image" "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
sed 's/nvmex-P20\/P20/nvmex-P20-Lab84\/P20/;s/P19_REJECTS_P20_OK/LAB83_REJECTS_LAB85_OK/' "$tools/sign28.sh" >"$w/sign85.sh"
(cd "$dst"; . "$w/sign85.sh")
qemu-aarch64 "$base/root/usr/libexec/q10-image" offline "$dst/Q10-P20-LuCI.ubi"
echo 'PASS Lab84 LuCI signature'
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab85-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" > "$out/last"
cp "$w/changes" "$out/changes.txt"
(cd "$out"; sha256sum rootfs.ubi Lab85-LuCI.ubi >final-check; cat final-check)
