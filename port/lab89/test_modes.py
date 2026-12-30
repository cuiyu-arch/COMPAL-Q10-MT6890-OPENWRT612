"""Exercise the installed controller with simulated device and service boundaries."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

root=Path(sys.argv[1])
src=root/'usr/libexec'
ctrl=(src/'q10-ppe-control').read_text()
assert 'q10-sqm' not in (root/'etc/init.d/q10-services').read_text()
assert 'q10ppe' in (root/'etc/config/firewall').read_text()
assert 'q10-ppe-control daemon' in (root/'etc/init.d/q10-services').read_text()
# Source the packaged functions without starting procd or using the host /proc.
s=ctrl[:ctrl.index('run() {')]+ctrl[ctrl.index('forward=/proc/q10_forward'):ctrl.index(' trap shutdown_modes')]
s=s.replace('/tmp/q10-', './').replace('forward=/proc/q10_forward','forward=mock').replace(
    'printf f >"$ctrl"','control f').replace('/usr/sbin/q10-qdma-flow watch','control watch')
s+=r'''
d=.
ctrl=/dev/null
fail=
latch=
calls=
logger(){ :; }
uci(){
 case "$wanted" in
 off) a=0;b=0;c=0;e=0;; sw) a=1;b=0;c=0;e=0;;
 sqm) a=0;b=0;c=1;e=0;; ppe) a=1;b=1;c=0;e=0;;
 hybrid) a=1;b=1;c=2;e=0;; dirty) a=1;b=0;c=0;e=1;;
 bad) a=1;b=1;c=1;e=0;; broken) return 1;;
 esac
 cat <<EOF
firewall.@defaults[0].flow_offloading='$a'
firewall.@defaults[0].flow_offloading_hw='0'
firewall.q10ppe.enabled='$b'
firewall.q10ppe.sqm='$c'
firewall.q10ppe.uplink='$e'
EOF
}
write_kernel(){ echo "lab=89 attached=$1 requested=$1 paused=$((1-$1)) smart=$2" >mock; }
control(){
 calls="$calls $1"
 [ "$fail" != detach ] || return 1
 write_kernel 0 "$smart"
}
timeout(){
 [ "$fail" != firewall ] || return 1
 case "$*" in
  *chain*) if [ "$sw" = 1 ];then echo 'flow add @ft';else echo 'chain forward';fi;;
  *flowtable*) echo 'flowtable ft { devices = { "ccmni2", "br-lan" }; }';;
  *table*) echo 'table inet fw4 {';;
 esac
}
drain(){ [ "$fail" != drain ]; }
qdma_idle(){ return 0; }
wifi_ready(){ [ "$fail" != wifi ]; }
unshape(){ smart=0;write_kernel 0 0; }
cleanup(){ [ "$fail" != cleanup ]; }
clean_queues(){ return 0; }
status(){ echo "$1 -" >status; }
sqm_tick(){
 case "$target" in
  sqm) status active;;
  hybrid) smart=1;status hybrid;;
  *) exit 10;;
 esac
}
ppe_tick(){
 case "$target" in hybrid|ppe) ;; *) exit 11;; esac
 if [ "$fail" = hard ];then latch=driver;report driver;return;fi
 if [ "$fail" = changed ];then wanted=sw;fi
 calls="$calls on"
 write_kernel 1 "$smart"
 report active
}
expect(){
 wanted=$1; calls=
 transition
 read -r mode observed ts <forward-mode || exit 12
 [ "$observed" = "$2" ] || { echo "$wanted $fail: got $observed, expected $2";exit 13; }
 if [ "$observed" = applied ];then
  [ "$mode" = "$wanted" ] || exit 14
  case "$wanted" in
   ppe|hybrid) [ "$last" = active ] || exit 15;;
   *) [ "$last" = disabled ] && detached || exit 16;;
  esac
 fi
}
smart=0
write_kernel 0 0
modes='off sw sqm ppe hybrid'
for a1 in $modes;do
 for a2 in $modes;do
  expect "$a1" applied
  expect "$a2" applied
  expect "$a2" applied
  case "$a2" in off|sw|sqm) [ -z "$calls" ] || exit 17;; esac
 done
done
expect ppe applied
fail=drain;expect sw draining
fail=detach;expect sw handoff_retry
fail=cleanup;expect sw cleanup_failed
fail=firewall;expect sw firewall
fail=wifi;expect sw wifi
fail=;expect sw applied
expect bad conflict
expect dirty conflict
expect broken conflict
expect sw applied
expect ppe applied
fail=hard;expect ppe driver
detached && [ "$calls" = " f" ] || exit 21
fail=;expect sw applied
fail=changed;expect ppe switching
detached || exit 22
fail=;expect sw applied
expect hybrid applied
fail=detach;expect sw handoff_retry
expect ppe handoff_retry
fail=;expect sw applied
detached || exit 23
[ "$(wc -l <transitions)" -le 32 ] && grep -q 'result=handoff_retry' transitions || exit 24
echo PASS fault handoff, mode change during admission and repeated switching
latch=crash;expect off applied;[ "$latch" = crash ] || exit 18
echo PASS 25 transitions, repeat ticks, stale uplink, conflicts, failed handoffs and recovery
'''
with TemporaryDirectory() as tmp:
    subprocess.run(['sh','-c',s],cwd=tmp,check=True,timeout=25)

# Exercise the actual hardware watchdog separately. Only the modem, UCI and
# procfs are fixtures. The parser, warm-up and heartbeat are production code.
hw=ctrl[:ctrl.index('run() {')].replace('/proc/q10_ppe_status','status').replace(
    '/proc/q10_ppe_enable','ctrl').replace('/tmp/q10-ppe-mode','state').replace(
    '/sys/kernel/ccci/boot','boot').replace('/sys/class/net/br-lan/carrier','carrier')
hw+=r'''
pidof(){ return 0; }
cellular_path(){ wan=ccmni2;channel=2; }
uci(){ echo "$proxy"; }
echo md1:4 ok >boot
echo 1 >carrier
ft='devices = { "ccmni2", "br-lan" }'
proxy=0
check(){
 : >ctrl
 echo "lab=89 stage=$1 requested=$2 engine_ready=$3 binding_enabled=$4 paused=$((1-$4)) errno=0 med_ready=1 med_consumed=$5 med_rejected=0 nonhost=0 bid_mismatch=0 hard_drop=${hard:-0} cache_fault=${cache:-0} cooldown=0 bridge_ifindex=3 flow_stalls=${stalls:-0} wait_timeout=${timeouts:-0} bind_transitions=${binds:-0} edma_rx=${rx:-0}" >status
 ppe_tick
 [ "$last:$(cat ctrl)" = "$6" ] || { echo "got $last:$(cat ctrl), wanted $6";exit 19; }
}
check 1 0 0 0 0 warmup:p
check 2 1 0 0 999 warmup:
check 2 1 0 0 1000 starting:2
check 4 1 1 1 1001 active:2
stalls=1;rx=999
check 4 1 1 1 1002 active:2
stalls=14;rx=1000
check 4 1 1 1 1003 active:2
[ "$backoff" = 0 ] && [ -z "$latch" ] || exit 25
echo PASS repeated local stalls do not pause healthy hardware
(
 binds=1
 for i in 1 2 3 4 5 6 7;do check 4 1 1 1 2000 active:2;done
 binds=2
 for i in 1 2 3 4;do check 4 1 1 1 2000 active:2;done
 check 4 1 1 1 2000 no_rx:0
) || exit 29
echo PASS one silent flow stays local and aggregate silence still trips
(
 timeouts=5
 for i in 1 2 3 4;do check 4 1 1 1 2000 active:2;done
 check 4 1 1 1 2000 wait_stall:0
) || exit 26
( hard=1;check 4 1 1 0 2000 driver:0 ) || exit 27
( cache=1;check 4 1 1 0 2000 driver:0 ) || exit 28
echo PASS global timeout, hard and cache fault interlocks
proxy=1;check 4 1 1 1 1002 proxy:0
proxy=0;check 4 1 1 0 1003 starting:2
check 4 1 0 0 1004 driver:0
check 4 1 1 0 1005 driver:
echo PASS hardware control protocol, warmup, proxy protection and failure latch
'''
with TemporaryDirectory() as tmp:
    subprocess.run(['sh','-c',hw],cwd=tmp,check=True,timeout=10)
