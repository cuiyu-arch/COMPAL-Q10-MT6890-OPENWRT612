#!/bin/sh
set -eu
export PATH=/usr/bin:/bin:/sbin:/usr/libexec
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
uname -r
ip link add br-lan type bridge
ip link set br-lan up
ip addr add 192.0.2.1/24 dev br-lan
ip netns add lan
ip netns add wan
ip link add lan0 type veth peer name client
ip link set client netns lan
ip link set lan0 master br-lan
ip link set lan0 up
ip link add ccmni2 type veth peer name server
ip link set server netns wan
ip link set ccmni2 up
ip addr add 198.51.100.1/24 dev ccmni2
ip -n lan addr add 192.0.2.2/24 dev client
ip -n lan link set client up
ip -n lan route add default via 192.0.2.1
ip -n wan addr add 198.51.100.2/24 dev server
ip -n wan link set server up
ip -n wan route add default via 198.51.100.1
echo 1 >/proc/sys/net/ipv4/ip_forward
echo 1 >/proc/sys/net/ipv6/conf/all/forwarding
ip -6 addr add 2001:db8:1::1/64 dev br-lan nodad
ip -6 addr add 2001:db8:2::1/64 dev ccmni2 nodad
ip -n lan -6 addr add 2001:db8:1::2/64 dev client nodad
ip -n wan -6 addr add 2001:db8:2::2/64 dev server nodad
ip -n lan -6 route add default via 2001:db8:1::1
ip -n wan -6 route add default via 2001:db8:2::1
echo 1 >/proc/sys/net/netfilter/nf_conntrack_acct
nft -f /hybrid.nft
q10-tc qdisc add dev ccmni2 root handle 7401: cake bandwidth 35Mbit diffserv3 nat dual-srchost rtt 100ms
q10-tc qdisc add dev br-lan root handle 7402: cake bandwidth 200Mbit diffserv3 dual-dsthost rtt 80ms
/traffic &
pid=$!
wait_for(){
 for n in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
  if test -f "$1"; then return 0;fi
  kill -0 "$pid" || return 1
  sleep 1
 done
 return 1
}
snapshot(){
 grep 'sport=3200[1-5]' /proc/net/nf_conntrack > /tmp/ct
 cat /tmp/ct
 nft list chain inet lab83_select forward
 nft list chain netdev lab83_tins to_modem > /tmp/egress
 cat /tmp/egress
 q10-tc -s qdisc show dev ccmni2 > /tmp/up
 cat /tmp/up
 q10-tc -s qdisc show dev br-lan |grep 'Sent '
}
ack_packets(){
 awk '/tcp flags == ack/ {for(i=1;i<NF;i++)if($i=="packets")n+=$(i+1)} END{print n+0}' /tmp/egress
}
wait_for /tmp/below
echo BELOW
grep '^ipv6.*sport=32006 ' /proc/net/nf_conntrack >/tmp/ct6
if grep -Fq '[OFFLOAD]' /tmp/ct6;then exit 1;fi
grep 'sport=3200[1-5]' /proc/net/nf_conntrack
if grep 'sport=3200[1-5]' /proc/net/nf_conntrack|grep -Fq '[OFFLOAD]';then exit 1;fi
rm /tmp/below
wait_for /tmp/above
echo ABOVE
grep '^ipv6.*sport=32006 ' /proc/net/nf_conntrack |grep -F '[OFFLOAD]'
echo PASS IPv6 below and above threshold
snapshot
for i in 1 4 5;do grep "sport=3200$i " /tmp/ct|grep -Fq '[OFFLOAD]';done
for i in 2 3;do grep -q "sport=3200$i " /tmp/ct; if grep "sport=3200$i " /tmp/ct|grep -Fq '[OFFLOAD]';then exit 1;fi;done
before=$(awk '$1=="pkts" {print $4}' /tmp/up)
acks_before=$(ack_packets)
test "$acks_before" -gt 0
test "$before" -gt "$acks_before"
rm /tmp/above
wait_for /tmp/after
echo AFTER
snapshot
grep 'sport=32005 ' /tmp/ct|grep -Fq '[OFFLOAD]'
after=$(awk '$1=="pkts" {print $4}' /tmp/up)
acks_after=$(ack_packets)
delta=$((acks_after-acks_before))
# TCP ACK coalescing may change the number of packets. Compare the actual
# egress and CAKE counts. No UDP is generated during this final window.
test "$delta" -gt 0
test "$((after-before))" -ge "$delta"
q10-tc qdisc del dev ccmni2 root handle 7401:
rm /tmp/after
wait_for /tmp/fallback
grep 'sport=32002 ' /proc/net/nf_conntrack |grep -F '[OFFLOAD]'
rm /tmp/fallback
wait "$pid"
echo PASS automatic fallback after smart removal
echo "PASS LAB84 SELECT, voice pkts $before -> $after, ACK delta $delta"
