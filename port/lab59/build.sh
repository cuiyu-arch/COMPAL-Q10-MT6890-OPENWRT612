#!/bin/bash
# Build Lab59 userspace and its button module from the tested Lab58 pair.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab59
out=$PWD/out/lab59
base=$(cat out/lab58/last)
tools=$(cat out/lab56/last)
kernel=$(cat out/lab56/tree)
profile=$(cat "$kernel/include/config/kernel.release")
printf '%s  %s\n' \
    70e8e12148f7e198506e1d47e7c8719298635495fcb9b5ed3b4f160489e8e65e \
    "$base/images/rootfs-p20.ubi" | sha256sum -c -
w=$(mktemp -d "$out/build.XXXXXX")
echo "$w"
r="$w/root"
dst="$w/images"
m="$w/module"
mkdir "$dst" "$w/check" "$m"
cp -a "$base/root" "$r"

python3 "$src/buttons-dtb.py" out/lab56/p20-fdt.dtb "$out/p20-fdt.dtb"
python3 "$src/buttons-dtb.py" "$out/base-p16.dtb" "$out/p16-fdt.dtb"
cp "$src/Makefile" "$src/q10_buttons.c" "$m/"
make -s -C "$kernel" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- M="$m" modules
modinfo -F vermagic "$m/q10_buttons.ko" | grep -F "$profile "
install -m 644 "$m/q10_buttons.ko" "$r/lib/q10/"
ln -s ../../q10/q10_buttons.ko "$r/lib/modules/$profile/q10_buttons.ko"
(cd "$r/lib/q10"; sha256sum q10_buttons.ko >>SHA256SUMS; sha256sum -c SHA256SUMS >/dev/null)

gcc -Wall -Wextra -Werror -O2 "$src/test-buttons.c" -o "$w/test-buttons"
"$w/test-buttons"
aarch64-linux-gnu-gcc -Wall -Wextra -Werror -O2 -static -s "$src/buttons.c" -o "$r/usr/sbin/q10-button-watch"
install -m 755 "$src/q10-buttons.init" "$r/etc/init.d/q10-buttons"
sh -n "$r/etc/init.d/q10-buttons"
ln -s ../init.d/q10-buttons "$r/etc/rc.d/S98q10-buttons"
ln -s ../init.d/q10-buttons "$r/etc/rc.d/K10q10-buttons"

test "$(grep -c 'system_lab Lab58' "$r/usr/libexec/rpcd/q10")" = 1
sed -i 's/system_lab Lab58/system_lab Lab59/' "$r/usr/libexec/rpcd/q10"
about=www/luci-static/resources/view/q10/about.js
sed -i \
    -e 's/P20-Lab58/P20-Lab59/' \
    -e 's/关于页面加入/支持 RESET 长按重启和电源键长按关机。关于页面加入/' \
    "$r/$about"
diff -qr --no-dereference "$base/root" "$r" > "$w/changes" || test "$?" = 1
grep -q 'q10-button-watch' "$w/changes"
test "$(wc -l < "$w/changes")" = 9

. "$tools/ubi23.sh"
for check in "$w"/check/*/rootfs; do
    for path in etc/init.d/q10-buttons usr/sbin/q10-button-watch lib/q10/q10_buttons.ko "$about"; do
        cmp "$r/$path" "$check/$path"
    done
    test "$(readlink "$check/etc/rc.d/S98q10-buttons")" = ../init.d/q10-buttons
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
cp "$dst/Q10-P20-LuCI.ubi" "$out/Lab59-LuCI.ubi"
cp "$dst/rootfs-p20.ubi" "$out/rootfs.ubi"
sha256sum "$out/rootfs.ubi" "$out/Lab59-LuCI.ubi" "$out/p20-fdt.dtb" "$out/p16-fdt.dtb"
