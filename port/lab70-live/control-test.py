"""Synthetic transitions using the device controller and representative counters."""
from pathlib import Path
import sys
base=Path(sys.argv[1])
code=r'''
init_case(){
 enabled=1; rx=199085; bind=961; tagged=273188; waits=2220; stalled=0; hard=0; cool=0
 last=; latch=; watch=; suspect=0; backoff=0; strikes=0; prev_rx=0; prev_bind=0; prev_stalls=; prev_return=
 watch_tag=; watch_bind=; watch_wait=
}
uci(){ case "$3" in firewall.q10ppe.enabled) echo "$enabled";; *flow_offloading) echo 1;; *) echo 0;; esac; }
nft(){ if [ "$2" = chain ]; then echo 'flow add @ft';else echo 'devices = { "br-lan", "ccmni2" }';fi; }
pidof(){ return 0; }
cellular_path(){ channel=2;wan=ccmni2;return 0; }
: >control
echo 1 >lan
echo "md1:4 " >boot
expect(){
 echo "flow_stalls=$stalled wait_timeout=$waits stage=4 errno=0 med_ready=1 bridge_ifindex=32 binding_enabled=1 lab=70 paused=0 hard_drop=$hard med_consumed=417485 nonhost=0 bid_mismatch=0 med_rejected=0 cooldown=$cool edma_rx=$rx bind_transitions=$bind lan_tagged=$tagged" >status
 tick
 if [ "$last" != "$1" ] || [ "$(cat control)" != "$2" ];then echo "FAIL $last $1 $(cat control) $2";exit 1;fi
}
init_case;expect active 2
bind=962;tagged=273195
for t in 1 2 3 4;do expect active 2;done
if [ "$1" = before ];then expect no_rx 0;echo "before: no_rx on single idle binding";exit 0;fi
for t in 1 2 3 4 5 6 7;do expect active 2;done
echo 'idle after one binding: active'
tagged=273205
for t in 1 2 3;do expect active 2;done
expect no_rx 0
echo 'continued demand: no_rx'
init_case;expect active 2;bind=964
for t in 1 2 3 4;do expect active 2;done
expect no_rx 0
init_case;rx=0;bind=0;expect active 2;bind=1
for t in 1 2 3 4;do expect active 2;done
expect no_rx 0
init_case;expect active 2;bind=962;expect active 2
rx=199086;expect active 2;stalled=1;expect flow_stall 0
init_case;expect active 2;waits=2224
for t in 1 2 3 4;do expect active 2;done
expect wait_stall 0
init_case;expect active 2;hard=1;expect driver 0;hard=0;expect driver 0
init_case;expect active 2;cool=1;expect cooldown 0
init_case;expect active 2;enabled=0;expect disabled f
echo 'multiple bindings, first RX, per-flow stall, wait stall, latch, cooldown, FW4 tests passed'
'''
for variant in ('before','after'):
    s=(base/variant/'q10-ppe-control').read_text().split('\nrun() {')[0]
    for a,b in [('/proc/q10_ppe_status','status'),('/proc/q10_ppe_enable','control'),('/tmp/q10-ppe-mode','mode'),('/tmp/q10/md-exception','exception'),('/etc/q10/md-reboot.used','modem'),('/sys/kernel/ccci/boot','boot'),('/sys/class/net/br-lan/carrier','lan')]:
        s=s.replace(a,b)
    assert '/proc/' not in s and '/tmp/' not in s
    (base/(variant+'-case.sh')).write_bytes((s+'\n'+code).encode())
