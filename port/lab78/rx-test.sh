#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
src=$PWD/port/lab78
o=$PWD/out/lab78
t=$o/rx-test
mkdir -p "$t/initrd"
cp port/lab77/rx.inc "$src/rx-test.c" "$t/"
cmp port/lab77/rx.inc "$o/linux/drivers/misc/mediatek/eccci/hif/q77-rx.inc"
echo 'obj-m += rx-test.o' >"$t/Makefile"
make -s -C "$o/linux" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- M="$t" modules
cat > "$t/insert.c" <<'EOF'
#include <sys/syscall.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
int main(void) {
 int fd=open("/rx-test.ko",O_RDONLY);
 if(fd<0 || syscall(SYS_finit_module,fd,"",0)) {perror("load test");return 1;}
 return 0;
}
EOF
aarch64-linux-gnu-gcc -static -Os -s "$t/insert.c" -o "$t/insert"
(
 cd "$t/initrd"
 gzip -dc "$o/../lab76/test.cpio.gz" |cpio -id --quiet --no-absolute-filenames
 cp ../insert ../rx-test.ko .
 cat >check77 <<'EOF'
#!/bin/sh
export PATH=/usr/bin:/bin:/sbin:/usr/libexec
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
uname -r
grep -E '^(MemTotal|MemFree|MemAvailable|Slab):' /proc/meminfo
case "$(uname -r)" in
 *Lab78)
 cat /proc/q10_rx_mem
 cat /sys/module/ccci_hif_all/parameters/rx_split
 /insert && echo MODULE_OK
 ;;
esac
poweroff -f
EOF
 chmod 755 check77
 find . -print0 | cpio --null -o -H newc --owner=0:0 2>/dev/null |gzip -1 > ../test.cpio.gz
)
for v in 77 78; do
 timeout 75 qemu-system-aarch64 -machine virt,gic-version=3 -accel tcg -cpu cortex-a55 -smp 4 -m 1024 \
 -nodefaults -no-user-config -display none -monitor none -serial stdio -nic none -no-reboot \
 -kernel "$PWD/out/lab$v/placement-loader-hint.bin" -initrd "$t/test.cpio.gz" \
 -append 'console=ttyAMA0,115200 rdinit=/check77 loglevel=6 panic=-1' >"$o/mem$v.log" 2>&1 || :
 tail -32 "$o/mem$v.log"
 grep -q '^MemTotal:' "$o/mem$v.log"
 if grep -Eq 'BUG:|Oops:|Kernel panic|WARNING: CPU:|Unable to handle kernel' "$o/mem$v.log";then exit 1;fi
done
grep -q '^MODULE_OK' "$o/mem78.log"
grep -q 'RXTEST PASS' "$o/mem78.log"
