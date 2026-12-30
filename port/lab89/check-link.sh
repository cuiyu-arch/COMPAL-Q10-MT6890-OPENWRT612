#!/bin/sh
# Q10 Lab88 / Lab89. Does not change configuration or restart services.
# Default is passive. Optional "probe" checks the two stock upstream DNS IPs.
set -u
case "${1:-passive}" in passive|probe) action=${1:-passive};; *) exit 2;; esac
case "$(uname -r)" in *-Lab88|*-Lab89) ;; *) echo 'Expected Q10 Lab88 or Lab89' >&2;exit 1;; esac
echo "release=$(uname -r)"
for cfg in '@defaults[0].flow_offloading' '@defaults[0].flow_offloading_hw' q10ppe.enabled q10ppe.sqm q10ppe.uplink;do
 v=$(uci -q get "firewall.$cfg") || v=missing
 case "$v" in 0|1|2|missing) ;; *) v=invalid;;esac
 printf '%s=%s\n' "$cfg" "$v"
done
snapshot(){
 read -r tick rest </proc/uptime
 echo "uptime=$tick"
 for f in /tmp/q10-forward-mode /tmp/q10-ppe-mode /tmp/q10/sqm/status /proc/q10_forward;do
  if [ -r "$f" ];then read -r line <"$f" && echo "${f##*/} $line";fi
 done
 awk '/^md1:/ {print $1}' /sys/kernel/ccci/boot 2>/dev/null
 awk '{for(i=1;i<=NF;i++)if($i~/^(stage|lab|errno|med_ready|base_ready|attached|requested|residual|engine_ready|binding_enabled|paused|wan_channel|med_consumed|med_rejected|nonhost|bid_mismatch|mdma_ctx|mdma_done|fdma_done|edma_drops|hard_drop|soft_drop|edma_rx|bind_transitions|ppe_ip_bytes|wifi_ip_bytes|fw4_retired|fw4_skip|flow_stalls|cooldown|drop_code|drop_foe|drop_path|drop_tcp|drop_len|first_code|first_len|first_tcp|first_foe|first_path|first_key|first_remaining)=-?[0-9]+$/)printf "%s ",$i}END{print ""}' /proc/q10_ppe_status
 for dev in ccmni2 ccmni3 uap0 br-lan;do
  dir=/sys/class/net/$dev
  [ -e "$dir" ] || continue
  read -r link <"$dir/carrier" 2>/dev/null || link=unknown
  printf '%s link=%s' "$dev" "$link"
  for key in rx_bytes tx_bytes rx_errors tx_errors rx_dropped tx_dropped;do
   if read -r n <"$dir/statistics/$key";then printf ' %s=%s' "$key" "$n";fi
  done
  echo
 done
 if [ -r /proc/q10_qdma_flow ];then
  awk '{for(i=1;i<=NF;i++)if($i~/^(enabled|observing|pinned|dirty|held_slots|recovery_wait|submitted|reclaimed|mdma_seen)=[0-9]+$/)printf "%s ",$i}END{print ""}' /proc/q10_qdma_flow
 fi
}
snapshot
for n in 1 2 3;do
 if [ "$action" = probe ];then
  for host in 223.5.5.5 119.29.29.29;do
   if timeout 2 ping -c 1 -W 1 "$host" >/dev/null 2>&1;then echo "icmp $host OK";else echo "icmp $host no_response";fi
  done
  for server in 127.0.0.1 223.5.5.5;do
   if timeout 3 nslookup example.com "$server" >/dev/null 2>&1;then echo "dns $server OK";else echo "dns $server no_response";fi
  done
 fi
 sleep 3
 snapshot
done
if [ -r /tmp/q10/sqm/transitions ];then tail -n 12 /tmp/q10/sqm/transitions;fi
