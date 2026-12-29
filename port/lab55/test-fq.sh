#!/bin/bash
set -eu
tmp=$(mktemp -d)
trap 'rm -f "$tmp"/{functions,ifindex,layout,actions}; rmdir "$tmp"' EXIT
sed -n '/^fq_tc() {/,/^telemetry() {/p' port/lab55/q10-wifi-watch | sed '$d;s@-x /usr/libexec/q10-tc@-r "$dev/ifindex"@' >"$tmp/functions"
. "$tmp/functions"
dev=$tmp; now=10; echo 15 >"$dev/ifindex"
stock() {
 if [ -z "$1" ];then echo "qdisc mq 0: root";else echo "qdisc mq $1: root";fi
 for i in 1 2 3 4;do echo "qdisc pfifo_fast 0: parent $1:$i";done
}
fq_tc() {
 case "$*" in
  *"show dev uap0") cat "$tmp/layout";;
  *"root handle 55: mq") echo root >>"$tmp/actions";stock 55 >"$tmp/layout";;
  *"fq_codel limit 512 flows 256 quantum 1514 target 5ms interval 100ms ecn")
   echo leaf >>"$tmp/actions"
   [ "$fail" = 0 ] || return 1
   printf 'qdisc mq 55: root\nqdisc fq_codel 553: parent 55:3 limit 512p\n Sent 9023 bytes 54 pkt (dropped 3, overlimits 0 requeues 6)\n  maxpacket 1514 drop_overlimit 2 new_flow_count 11 ecn_mark 1\n' >"$tmp/layout";;
  "qdisc del dev uap0 root handle 55:") echo rollback >>"$tmp/actions"; stock '' >"$tmp/layout";;
  *) exit 7;;
 esac
}
logger(){ :; }
echo 'qdisc cake 1: root' >"$tmp/layout"
fq_sample
[ "$fq" = fq_active=0 ] && [ ! -e "$tmp/actions" ] || exit 8
stock '' >"$tmp/layout";now=50;fail=1;fq_sample
[ "$(tail -1 "$tmp/actions")" = rollback ]
now=100;fail=0;fq_sample;fq_sample
[ "$(wc -l <"$tmp/actions")" = 5 ]
[ "$fq" = 'fq_active=1 fq_sent=54 fq_drop=3 fq_overlimit=2 fq_ecn=1' ]
echo 'PASS fq_codel stock only, rollback, counters, no reinstall'
