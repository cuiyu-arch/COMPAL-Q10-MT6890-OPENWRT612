#!/bin/sh
# Two endpoint samples. No persistent writes, conntrack scan, client IDs,
# driver debug ioctl, test traffic or control operations.
set -u
seconds=${1:-15}
case "$seconds" in ''|0*|*[!0-9]*|????*) exit 2;; esac
[ "$seconds" -le 120 ] || exit 2
sample(){
 read -r now rest </proc/uptime
 echo "time $now"
 awk '/^cpu[0-9]+ / {sum=0;for(i=2;i<=9;i++)sum+=$i
      print $1,sum,$5+$6,$8}' /proc/stat
 for dev in ccmni2 ccmni3 uap0 br-lan;do
  dir=/sys/class/net/$dev/statistics
  [ -d "$dir" ] || continue
  for key in rx_bytes tx_bytes tx_errors tx_dropped rx_dropped;do
   read -r num <"$dir/$key" && echo "${dev}_$key $num"
  done
 done
 if [ -r /proc/q10_ppe_status ];then
  awk '{for(i=1;i<=NF;i++)if($i~/^(med_consumed|med_rejected|hard_drop|ppe_ip_bytes|edma_rx|wifi_bound|bind_transitions)=[0-9]+$/){split($i,a,"=");print a[1],a[2]}}' /proc/q10_ppe_status
 fi
 if [ -x /usr/libexec/q10-tc ];then
  /usr/libexec/q10-tc -s qdisc show dev uap0 2>/dev/null |
   awk '$1=="qdisc"{be=($3=="553:" || $3=="554:")} be && $1=="Sent" && $6=="(dropped" {sub(/,$/,"",$7);print "wifi_be_drops",$7}'
 fi
}
mode(){
 for f in /tmp/q10-forward-mode /tmp/q10-ppe-mode /tmp/q10/sqm/status /proc/q10_forward /sys/module/ccci_hif_all/parameters/rx_split;do
  [ ! -r "$f" ] || { read -r line <"$f" && printf '%s %s\n' "${f##*/}" "$line"; }
 done
}
uname -r
mode
{ sample; sleep "$seconds"; sample; } | awk '
 $1=="time"{n++;if(n==1)start=$2;else dt=$2-start;next}
 n==1 {base[$1]=$2;idle[$1]=$3;soft[$1]=$4;next}
 n==2 && dt>0 && ($1 in base) {
  diff=$2-base[$1]
  if(diff<0){print $1,"reset";next}
  if($1~/^cpu[0-9]+$/) {
   if(diff)printf "%s busy %.1f%% softirq %.1f%%\n",$1,100*(1-($3-idle[$1])/diff),100*($4-soft[$1])/diff
  }else if($1~/_bytes$/)printf "%s %.2f Mbps\n",$1,8*diff/(1000000*dt)
  else printf "%s +%.0f\n",$1,diff
 }'
mode
