#!/bin/bash
# Build from the verified Lab60 root filesystem and reuse its boot images.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab61
out=$PWD/out/lab61
base=$(cat out/lab60/last)
tools=$(cat out/lab56/last)
printf '%s  %s\n' \
    5f3ae2469cfc445a3bed32c78bb49f37618e7378515ba65abd0e26edacf99378 \
    "$base/images/rootfs-p20.ubi" | sha256sum -c -
w=$(mktemp -d "$out/build.XXXXXX")
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check"
cp -a "$base/root" "$r"
rpc=usr/libexec/rpcd/q10-uplink-probe
acl=usr/share/rpcd/acl.d/luci-app-q10-uplink.json
view=www/luci-static/resources/view/q10/ppe.js
theme=www/luci-static/nightfall/nightfall.js
header=usr/share/ucode/luci/template/themes/nightfall/header.ut
auth=usr/share/ucode/luci/template/themes/nightfall/sysauth.ut

aarch64-linux-gnu-gcc -O2 -static -s -Wall -Wextra -Werror "$src/diag.c" -o "$r/usr/sbin/q10-diag"
install -m 755 "$src/q10-uplink-probe" "$r/$rpc"
install -m 644 "$src/acl.json" "$r/$acl"
sh -n "$r/$rpc"
python3 "$src/patch.py" "$r"
python3 "$src/check.py" "$r"
for file in "$header" "$auth"; do
    qemu-aarch64 -L "$r" "$r/usr/bin/ucode" -T -c -o "$w/template.uc" "$r/$file"
done
for file in "$view" "$theme"; do
    if command -v node >/dev/null; then
        node --check "$r/$file"
    fi
done
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
test "$(wc -l < "$w/changes")" = 9

sed 's|for f in \[\x27usr/sbin/q10-diag\x27|for f in [\x27usr/libexec/rpcd/q10-uplink-probe\x27,\x27usr/libexec/rpcd/q10-shutdown\x27,\x27usr/sbin/q10-diag\x27|' "$tools/ubi23.sh" > "$w/ubi61.sh"
. "$w/ubi61.sh"
for check in "$w"/check/*/rootfs; do
    for file in "$rpc" "$acl" "$view" "$auth" "$header" "$theme" usr/sbin/q10-diag; do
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
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab61-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
sha256sum "$out/rootfs.ubi" "$out/Lab61-LuCI.ubi"
