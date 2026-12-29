#!/bin/sh
# Lab54/55 read-only probe. Run once per mode, e.g. sh -s 60 via SSH.
# Only counters go to stdout. No flow addresses, settings changes or flash writes.
set -eu
n=${1:-60}
case "$n" in ''|*[!0-9]*) exit 2;; esac
[ "$n" -ge 1 ] && [ "$n" -le 300 ] || exit 2
test -r /proc/q10_ppe_status || exit 1
wifi=/tmp/q10-wifi54/now
if grep -q '^lab=55 ' /proc/q10_ppe_status; then wifi=/tmp/q10-wifi55/now; fi

summary() {
 # This installed helper reports device-wide conntrack counts, not hit rates.
 printf 'summary t=%s ' "$t"
 /usr/libexec/q10-flow || echo unavailable
 if rules=$(timeout -k 1 2 nft list chain inet fw4 forward 2>/dev/null); then
  case "$rules" in *'flow add @ft'*|*'flow offload @ft'*) rule=1;; *) rule=0;; esac
 else rule=-1; fi
 echo "firewall t=$t flow_rule=$rule"
}

i=0
while :; do
 read -r t rest </proc/uptime
 mode=unknown
 if [ -r /tmp/q10-ppe-mode ]; then read -r mode rest </tmp/q10-ppe-mode || :; fi
 printf 'sample t=%s mode=%s' "$t" "$mode"
 awk '
 /^cpu[0-3] / {
  busy=$2+$3+$4+$7+$8+$9
  printf " %s_busy=%.0f %s_total=%.0f %s_softirq=%.0f",$1,busy,$1,busy+$5+$6,$1,$8
 }
 $1 ~ /^(uap0|br-lan|ccmni2|ccmni3|usb0):$/ {
  sub(/:$/,"",$1)
  printf " %s_rx=%s %s_rxdrop=%s %s_tx=%s %s_txerr=%s %s_txdrop=%s",$1,$2,$1,$5,$1,$10,$1,$12,$1,$13
 }
 FILENAME == "/proc/q10_ppe_status" {
  for(i=1;i<=NF;i++) if ($i ~ /^(stage|paused|wan_channel|med_consumed|med_rejected|edma_rx|wifi_ip_bytes|hard_drop|soft_drop|cooldown|full0|full1|fw4_retired|fw4_late)=[0-9]+$/) printf " %s",$i
 }' /proc/stat /proc/net/dev /proc/q10_ppe_status
 core=0
 while read -r processed lost squeeze rest; do
  printf ' drop%d=%d squeeze%d=%d' "$core" "$((0x$lost))" "$core" "$((0x$squeeze))"
  core=$((core+1))
 done </proc/net/softnet_stat
 # Driver tx_dropped does not include drops in the queue above the driver.
 if [ -x /usr/libexec/q10-tc ]; then
  /usr/libexec/q10-tc -s qdisc show dev uap0 2>/dev/null | awk '
   /^qdisc / {root=($0 ~ / root /)}
   root && $1=="Sent" && $3=="bytes" && $5=="pkt" && $6=="(dropped" {
    gsub(/,/,"",$7)
    if ($7~/^[0-9]+$/) printf " qdisc_sent=%s qdisc_drop=%s",$4,$7
    exit
   }'
 fi
 if [ -r /sys/class/net/uap0/tx_queue_len ]; then
  read -r qlen </sys/class/net/uap0/tx_queue_len && printf ' qlen=%s' "$qlen"
 fi
 if [ -r "$wifi" ]; then
  awk '{for(i=1;i<=NF;i++) if($i~/^(ap_sample|ap_pending|ap_wmm_peak|ap_timeout|ap_cmd_timeout|cpu_mc)=-?[0-9]+$/) printf " %s",$i}' "$wifi"
 fi
 printf '\n'
 if [ "$((i%5))" -eq 0 ] || [ "$i" -eq "$n" ]; then summary; fi
 [ "$i" -lt "$n" ] || break
 sleep 1
 i=$((i+1))
done
