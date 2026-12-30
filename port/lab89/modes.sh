# Sourced once by the procd controller. SQM, its worker and PPE share one
# writer. Only the committed firewall file drives the decision for this tick.
. /usr/libexec/q10-sqm
forward=/proc/q10_forward
record=/tmp/q10-forward-mode
recorded=
current=
target=conflict
uplink=0
snapshot(){
 sw= hw= enabled= sqm= uplink=0
 target=conflict
 values=$(uci -q -t "$d/uci" show firewall) || return 0
 while IFS='=' read -r option value;do
  case "$value" in "'0'") value=0;; "'1'") value=1;; "'2'") value=2;; *) value=x;; esac
  case "$option" in
   'firewall.@defaults[0].flow_offloading') sw=$value;;
   'firewall.@defaults[0].flow_offloading_hw') hw=$value;;
   firewall.q10ppe.enabled) enabled=$value;;
   firewall.q10ppe.sqm) sqm=$value;;
   firewall.q10ppe.uplink) uplink=$value;;
  esac
 done <<EOF
$values
EOF
 case "$sw:$hw:$enabled:$sqm:$uplink" in
  0:0:0:0:0) target=off;;
  1:0:0:0:0) target=sw;;
  0:0:0:1:0) target=sqm;;
  1:0:1:0:0|1:0:1:0:1) target=ppe;;
  1:0:1:2:0) target=hybrid;;
 esac
}
publish(){
 # Include a monotonic timestamp so an abandoned state is never read as live.
 read -r stamp rest </proc/uptime || return 1
 printf '%s %s %s\n' "$target" "$1" "${stamp%%.*}" >"$record.$$" && mv -f "$record.$$" "$record"
 # Retain transitions in RAM, including those completed before LuCI opens.
 # No addresses, subscriber information, packet sampling or writes to flash.
 if [ "$recorded" != "$target:$uplink:$1:$last" ];then
  recorded="$target:$uplink:$1:$last"
  line="t=${stamp%%.*} target=$target uplink=$uplink result=$1 ppe=$last"
  { tail -n 31 "$d/transitions" 2>/dev/null || :; printf '%s\n' "$line"; } >"$d/transitions.new" &&
   mv -f "$d/transitions.new" "$d/transitions"
  logger -t q10-forward "$line" || :
 fi
}
unchanged(){
 # Recheck after slow operations such as tc, netifd and lease cleanup.
 ( snapshot; [ "$target:$uplink" = "$current" ] )
}
detached(){
 read -r kernel <"$forward" || return 1
 case "$kernel" in 'lab=89 attached=0 requested=0 paused=1 smart='[01]) return 0;; *) return 1;; esac
}
drain(){
 (
  exec 9>/var/run/q10-qdma-trial.lock
  flock -n 9 || exit 1
  if ! qdma_idle;then
   printf stop >/proc/q10_qdma_flow || exit 1
   qdma_idle || exit 1
  fi
  if [ -r /proc/q10_qdma_trial ];then
   grep -q '^submitted=.* pinned=0 ' /proc/q10_qdma_trial || exit 1
   rmmod q10_qdma_trial || exit 1
  fi
  if [ -r /proc/q10_qdma_flow ];then rmmod q10_qdma_flow || exit 1;fi
  [ ! -e /proc/q10_qdma_flow ] && [ ! -e /proc/q10_qdma_trial ] || exit 1
  rm -f /tmp/q10-qdma-auto
  if [ "$uplink" != 1 ];then rm -f /tmp/q10-qdma-hold;fi
 )
}
clean_queues(){
 [ ! -e /sys/class/net/q10ifb ] || return 1
 layout=$("$tc" qdisc show 2>/dev/null) || return 1
 ! printf '%s\n' "$layout" | grep -Eq '^qdisc cake (450[12]|740[12]): '
}
wifi_ready(){
 [ -e /sys/class/net/uap0 ] || return 0
 ap_layout=$(queues uap0) || return 1
 case "$target:$ap_layout" in
  hybrid:*'qdisc fq_codel 553: parent 55:3 '*) return 1;;
  hybrid:*) return 0;;
  *:*'qdisc fq_codel 554: parent 55:3 '*) return 1;;
 esac
 return 0
}
release_mode(){
 # Mark ineligible before draining. The same lock protects manual QDMA starts.
 report switching
 if ! detached;then
  [ -w "$ctrl" ] && printf 0 >"$ctrl" || { report handoff_retry;return 1; }
 fi
 drain || { report draining;return 1; }
 # No PPE writes at all on cold boot in off, sw or manual CAKE.
 if ! detached;then
  if ! printf f >"$ctrl" || ! detached;then report handoff_retry;return 1;fi
 fi
 unshape && cleanup && clean_queues && detached && [ "${kernel##*smart=}" = 0 ] ||
  { status cleanup_failed;report cleanup_failed;return 1; }
 status off
 watch=; suspect=0; prev_stalls=; prev_return=; prev_rx=0; prev_bind=0; backoff=0; strikes=0
 # Keep the pstore crash interlock across UI changes.
 [ "$latch" = crash ] || latch=
 report disabled
}
firewall_ok(){
 chain=$(timeout 2 nft list chain inet fw4 forward 2>/dev/null) || return 1
 if [ "$sw" = 0 ];then
  case "$chain" in *'flow add @ft'*|*'flow offload @ft'*) return 1;; esac
  table=$(timeout 2 nft -t list table inet fw4 2>/dev/null) || return 1
  case "$table" in *'flowtable ft'*) return 1;; *'table inet fw4'*) return 0;; *) return 1;; esac
 fi
 printf '%s\n' "$chain" | grep -Eq 'flow (add|offload) @ft' || return 1
 ft=$(timeout 2 nft list flowtable inet fw4 ft 2>/dev/null) || return 1
 case "$ft" in *'flags offload'*) return 1;; *'flowtable ft'*'"br-lan"'*) return 0;; *) return 1;; esac
}
transition(){
 snapshot
 if [ "$current" != "$target:$uplink" ];then
  current=
  publish switching
  release_mode || { publish "$last";return; }
  current="$target:$uplink"
 fi
 if [ "$target" = conflict ];then publish conflict;return;fi
 if [ "$target" != ppe ] && [ "$target" != hybrid ];then
  if ! detached || [ -e /proc/q10_qdma_flow ] || [ -e /proc/q10_qdma_trial ] || [ "${kernel##*smart=}" != 0 ];then
   current=; release_mode || { publish "$last";return; }; publish switching;return
  fi
 fi
 if ! firewall_ok;then
  if [ "$last" != disabled ];then
   current=; release_mode || { publish "$last";return; }
  fi
  publish firewall;return
 fi
 if [ "$target" = sqm ] || [ "$target" = hybrid ];then
  sqm_tick
  read -r shaped rest <"$d/status" || shaped=waiting
  case "$target:$shaped" in
   sqm:active|hybrid:hybrid) ;;
   *) if [ "$last" != disabled ];then
       current=; release_mode || { publish "$last";return; }
      fi
      publish "$shaped";return;;
  esac
 fi
 if ! wifi_ready;then publish wifi;return;fi
 case "$target" in
  ppe|hybrid)
   if ! unchanged;then current=;release_mode || { publish "$last";return; };publish switching;return;fi
   ppe_tick
   # A fault can clear qactive with live owners left behind. A pause
   # alone only blocks future admissions. Retire confirmed owners too.
   if [ "$latch" = driver ];then
    if ! detached;then
     drain || { report draining;publish draining;return; }
     if ! printf f >"$ctrl" || ! detached;then report handoff_retry;publish handoff_retry;return;fi
    fi
    report driver;publish driver;return
   fi
   if [ "$target" = ppe ] && { [ -s /tmp/q10-qdma-auto ] ||
       { [ "$last" = active ] && [ "$uplink" = 1 ]; }; };then
    /usr/sbin/q10-qdma-flow watch || :
   fi
   if [ "$last" != active ];then publish "$last";return;fi
   read -r kernel <"$forward" || kernel=
   case "$target:$kernel" in
    'hybrid:lab=89 attached=1 requested=1 paused=0 smart=1'|'ppe:lab=89 attached=1 requested=1 paused=0 smart=0') ;;
    *) current=;publish switching;return;;
   esac;;
 esac
 if ! unchanged;then
  current=;release_mode || { publish "$last";return; };publish switching;return
 fi
 publish applied
}
shutdown_modes(){
 current=
 release_mode && report stopped
 publish "$last"
 exit 0
}
