#!/bin/bash
# Build the Lab57 userspace update against the signed Lab56 boot images.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab57
out=$PWD/out/lab57
base=$(cat out/lab56/last)
printf '%s  %s\n' \
    b32069568ae979f0f1117df88377a68c21433b2a7d3274105892080e47c8a232 \
    "$base/images/rootfs-p20.ubi" | sha256sum -c -
w=$(mktemp -d "$out/build.XXXXXX")
echo "$w"
r="$w/root"
dst="$w/images"
mkdir "$dst" "$w/check"
cp -a "$base/root" "$r"
aarch64-linux-gnu-gcc -static -O2 -s -Wall -Wextra -Werror "$src/diag.c" -o "$out/q10-diag"
install -m 755 "$out/q10-diag" "$r/usr/sbin/q10-diag"
test "$(grep -c 'system_lab Lab56' "$r/usr/libexec/rpcd/q10")" = 1
sed -i 's/system_lab Lab56/system_lab Lab57/' "$r/usr/libexec/rpcd/q10"
sh -n "$r/usr/libexec/rpcd/q10"
python3 - "$r/www/luci-static/resources/view/q10/about.js" <<'PY'
from pathlib import Path
import sys
path=Path(sys.argv[1])
text=path.read_text()
assert 'Lab56 默认启用 PPE' in text
path.write_text(text.replace('Lab56 默认启用 PPE', 'Lab57 默认关闭诊断落盘，保留内存日志。Lab56 内核默认启用 PPE'))
PY
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
test "$(wc -l < "$w/changes")" = 3
test ! -e "$r/etc/q10/lab56-diag"
. "$base/ubi23.sh"
key="$HOME/.local/share/q10-signing/rootfs-ed25519.pem"
mkdir "$w/p19"
cp out/p19/q10-image "$w/p19/"
cp "$r/usr/libexec/q10-image" "$dst/"
(
 cd "$dst"
 . "$base/sign28.sh"
)
qemu-aarch64 "$r/usr/libexec/q10-image" offline "$dst/Q10-P20-LuCI.ubi"
printf '%s\n' "$w" > "$out/last"
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab57-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
sha256sum "$out/rootfs.ubi" "$out/Lab57-LuCI.ubi"
