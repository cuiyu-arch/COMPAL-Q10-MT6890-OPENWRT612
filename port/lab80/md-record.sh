# The v5 fatal report arrives in stage 2 (~14 s after the IRQ).
# Keep both the first observation and a refreshed record. The only
# persistent write remains the existing guarded reboot transaction.
snapshot(){
 {
  echo "sample=$now"
  for f in /proc/q10_ppe_status /proc/q10_rx_mem "$D/sqm/auto";do
   [ -r "$f" ] || continue
   awk '{ for(i=1;i<=NF;i++) if($i ~ /^(stage|errno|binding_enabled|paused|edma_rx|edma_drops|ppe_ip_bytes|hard_drop|flow_stalls|med_rejected|bid_mismatch|head_fallback|frag_fallback|head_map_fail|frag_map_fail|ar_down|ar_up|ar_rx|ar_tx|ar_rtt|ar_extra|ar_time)=-?[0-9]+$/) printf "%s ",$i } END{print ""}' "$f"
  done
 } >"$D/md-stats.new" && mv "$D/md-stats.new" "$D/md-stats"
}
record(){
 {
  echo "event=$fault observed=$now"
  [ ! -r "$D/md-stats" ] || cat "$D/md-stats"
  # Never persist arbitrary modem text, filenames or memory dumps.
  dmesg | sed -E 's/(\[ccci1\/fsm\]fatal error code 1,2,3 = \[0x[0-9A-Fa-f]+),.*/\1]/' |
   grep -E '^(\[[ 0-9.]+\] )?\[ccci1/fsm\](md_state change from [0-9]+ to [0-9]+|exception [0-9]+, from fsm_main_thread|MD_BOOT_HS2_FAIL!|brief_info: core_name = [A-Za-z0-9_,()]+|fatal error code 1,2,3 = \[0x[0-9A-Fa-f]+\]|line = [0-9]+|reset MD after WDT|q80ee class=[12] type=[0-9A-F]{4} code=[0-9A-F]{8}/[0-9A-F]{8}/[0-9A-F]{8}|q80reg pc=[0-9A-F]{8} addr=[0-9A-F]{8} lr=[0-9A-F]{8} cause=[0-9A-F]{8} status=[0-9A-F]{8})$' |
   tail -32
  grep -E '^[0-9.]+ fsd [a-z-]+ attempt=[0-9]+$' "$D/modem-timeline" |tail -8
 } >"$D/md-last.new" && mv "$D/md-last.new" "$D/md-last"
}
