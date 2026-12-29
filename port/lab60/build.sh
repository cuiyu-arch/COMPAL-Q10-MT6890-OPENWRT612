#!/bin/bash
# Build the Lab60 LuCI update on the verified Lab59 rootfs.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab60
out=$PWD/out/lab60
base=$(cat out/lab59/last)
tools=$(cat out/lab56/last)
printf '%s  %s\n' \
    1f6d7ef3567ee9d92e24c5c86e01ca02c3012c98d01873b86460514b1cdcd7f4 \
    "$base/images/rootfs-p20.ubi" | sha256sum -c -
w=$(mktemp -d "$out/build.XXXXXX")
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check"
cp -a "$base/root" "$r"
about=www/luci-static/resources/view/q10/about.js
view=www/luci-static/resources/view/q10/poweroff.js
rpc=usr/libexec/rpcd/q10-shutdown
menu=usr/share/luci/menu.d/luci-app-q10-shutdown.json
acl=usr/share/rpcd/acl.d/luci-app-q10-shutdown.json

install -m 644 "$src/poweroff.js" "$r/$view"
install -m 644 "$src/menu.json" "$r/$menu"
install -m 644 "$src/acl.json" "$r/$acl"
install -m 755 "$src/q10-shutdown" "$r/$rpc"
sh -n "$r/$rpc"
test "$(grep -c 'system_lab Lab59' "$r/usr/libexec/rpcd/q10")" = 1
sed -i 's/system_lab Lab59/system_lab Lab60/' "$r/usr/libexec/rpcd/q10"
sed -i -e 's/P20-Lab59/P20-Lab60/' \
    -e 's/支持 RESET/系统菜单新增关机。支持 RESET/' "$r/$about"

python3 "$src/check.py" "$r"
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
test "$(wc -l < "$w/changes")" = 6

sed 's|for f in \[\x27usr/sbin/q10-diag\x27|for f in [\x27usr/libexec/rpcd/q10-shutdown\x27,\x27usr/sbin/q10-diag\x27|' "$tools/ubi23.sh" > "$w/ubi60.sh"
. "$w/ubi60.sh"
for check in "$w"/check/*/rootfs; do
    for file in "$rpc" "$menu" "$acl" "$view"; do
        cmp "$r/$file" "$check/$file"
    done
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
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab60-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
sha256sum "$out/rootfs.ubi" "$out/Lab60-LuCI.ubi"
