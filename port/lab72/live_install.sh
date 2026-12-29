#!/bin/sh
# Run only after testing the staged 72.2 module on the same boot.
set -eu
cd /lib/q10
src=/tmp/q10-72-91aa3180fc
bak=/etc/q10/backup-lab72-20261228
module=q10_qdma_flow.ko
ctrl=/usr/sbin/q10-qdma-flow
lua=/usr/lib/q10/q10-ppe.lua
orig=3f25f023afdee3c2e185cf0b9926c39d264223e82f1ed17cdfd05bc12cabd95c
new=91aa3180fcf294766ab020a4a0401085c9100b9ae9d80939e557cbf2f335c4de
ok() { test "$(sha256sum "$1" | cut -d' ' -f1)" = "$2"; }
test "$(uname -r)" = 6.12.118-q10-openwrt-nvmex-P20-Lab72
test "$(cat /sys/module/q10_qdma_flow/version)" = 72.2
exec 9>/var/run/q10-qdma-trial.lock
flock -w 2 9
test ! -e /tmp/q10-qdma-auto && test ! -e /tmp/q10-qdma-hold || exit 1
test "$(cat /sys/module/q10_qdma_flow/refcnt)" = 0
test "$(cat /sys/module/q10_qdma_flow/parameters/test_cache_defer)" = N
test "$(cat /sys/module/q10_qdma_flow/parameters/test_quiet_ms)" = 0
grep -q '^enabled=0 observing=0 pinned=0 ' /proc/q10_qdma_flow
grep -q ' dirty=0 quiet_failed=0 ' /proc/q10_qdma_flow
grep -q '^recovery_wait=0 held_slots=0 ' /proc/q10_qdma_flow
grep -q ' qdma_idle=1 ppe0_busy=0' /proc/q10_qdma_flow
ok "$module" "$orig"
ok "$ctrl" 5d159b6c779b52f602515dc5090258961ce43f908ca3bee64db97e6731e120a4
ok "$lua" 4e18ff1f697d2c59cb5e28785afed31ba37b0cb7f83e27a983f9c733d7f7825e
ok "$src/$module" "$new"
ok "$src/q10-qdma-flow" 017133f057603e9963511291ffb4c3895b04640ba05abda597b3a82699098e1d
ok "$src/q10-ppe.lua" ed2bd2c349c7607ae2a8d0f31301a46614c164be532bde778248951bb5388d84
sh -n "$src/q10-qdma-flow"
lua5.1 -e "assert(loadfile('$src/q10-ppe.lua'))"
sha256sum -c SHA256SUMS >/dev/null
mkdir -m 700 "$bak"
cp -p "$module" SHA256SUMS "$ctrl" "$lua" "$bak/"
(cd "$bak"; sha256sum "$module" SHA256SUMS q10-qdma-flow q10-ppe.lua > originals.sha256; sha256sum -c originals.sha256)
sync
replace_one() {
    cp -p "$1" "$2.lab72.$$"
    chmod "$3" "$2.lab72.$$"
    mv -f "$2.lab72.$$" "$2"
}
rollback() {
    trap - EXIT
    replace_one "$bak/$module" "$module" 644
    replace_one "$bak/q10-qdma-flow" "$ctrl" 755
    replace_one "$bak/q10-ppe.lua" "$lua" 644
    replace_one "$bak/SHA256SUMS" SHA256SUMS 644
    sync
}
trap rollback EXIT
replace_one "$src/$module" "$module" 644
replace_one "$src/q10-qdma-flow" "$ctrl" 755
replace_one "$src/q10-ppe.lua" "$lua" 644
sed "s/^$orig /$new /" "$bak/SHA256SUMS" > "$bak/updated.sha256"
replace_one "$bak/updated.sha256" SHA256SUMS 644
ok "/lib/modules/$(uname -r)/$module" "$new"
sha256sum -c SHA256SUMS >/dev/null
sh -n "$ctrl"
lua5.1 "$lua" | grep -q '"cache_rechecks"'
sync
trap - EXIT
sha256sum "$module" "$ctrl" "$lua"
echo "installed; backup=$bak"
