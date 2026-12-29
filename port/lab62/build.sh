#!/bin/bash
# Lab62 reuses the exact signed Lab61 boot images and rebuilds its root.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab62
out=$PWD/out/lab62
base=$(cat out/lab61/last)
tools=$(cat out/lab56/last)
printf '%s  %s\n' \
    a7745376e70d7a3b6de7246e972c5d48ba56fc96a471dba3287d2d500ecb3fc7 \
    "$base/images/rootfs-p20.ubi" | sha256sum -c -
mkdir -p "$out"
w=$(mktemp -d "$out/build.XXXXXX")
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check" "$w/p19"
cp -a "$base/root" "$r"

rpc=usr/libexec/rpcd/q10-uplink-probe
view=www/luci-static/resources/view/q10/ppe.js
about=www/luci-static/resources/view/q10/about.js
build_rpc=usr/libexec/rpcd/q10
install -m 755 port/lab61/q10-uplink-probe "$r/$rpc"
python3 "$src/patch.py" "$r"
sh -n "$r/$rpc"
python3 port/lab61/check.py "$r"
if command -v node >/dev/null; then
    node --check "$r/$view"
fi
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
test "$(wc -l < "$w/changes")" = 4
for file in "$rpc" "$view" "$about" "$build_rpc"; do
    grep -Fx "Files $base/root/$file and $r/$file differ" "$w/changes"
done

. "$base/ubi61.sh"
for check in "$w"/check/*/rootfs; do
    for file in "$rpc" "$view" "$about" "$build_rpc" usr/libexec/q10-ppe-control etc/config/firewall; do
        cmp "$r/$file" "$check/$file"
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
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab62-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
printf '%s\n' "$w" > "$out/last"
sha256sum "$out/rootfs.ubi" "$out/Lab62-LuCI.ubi"
