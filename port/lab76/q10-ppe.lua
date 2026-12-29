-- Lab56. No writable controls, addresses, subscriber IDs or raw modem output.
local json=require('luci.jsonc')
local function read(path)
 local f=io.open(path,'r')
 if not f then return '' end
 local s=f:read(16384) or '';f:close();return s
end
local function decode(s)
 local ok,v=pcall(json.parse,s)
 if ok and type(v)=='table' then return v end
 return {}
end
local function query(cmd)
 local f=io.popen(cmd)
 if not f then return {} end
 local v=decode(f:read(32768) or '');f:close();return v
end
local function stats(r,dev,prefix)
 for _,k in ipairs({'rx_bytes','tx_bytes','rx_errors','tx_errors','rx_dropped','tx_dropped'}) do
  r[prefix..k]=tonumber(read('/sys/class/net/'..dev..'/statistics/'..k))
 end
end
local r={t=tonumber(read('/proc/uptime'):match('^([%d.]+)'))}
r.md=tonumber(read('/sys/kernel/ccci/boot'):match('md1:(%d+)'))
r.ppe=0
local function fields(path,names)
 local text=read(path)
 for k in names:gmatch('%S+') do
  r[k]=tonumber((' '..text):match('%s'..k..'=([%-]?%d+)'))
 end
 return text
end
local status=fields('/proc/q10_ppe_status',[[lab ct4_retired ct4_drained ct6_retired ct6_drained wifi_left wifi_retired wifi_skip wifi_late wifi_blocked closed6 drain6 usb_disconnect usb_retired usb_skip usb_late fw4_retired fw4_skip fw4_late track_miss usb_flood usb_grace usb_fallback recent6 retired6 budget6 race6 usb_sw usb_mark usb_nat usb_misc other_policy usb_offline usb_bidir short6 full0 full1 up_plan up_match4 up_match6 up_miss up_pressure up_q0 up_q1 up_q2 up_q3 up_probe close_early close_late hard_identity hard_close hard_other wifi_busy syn_monitor quic_initial quic_advance quic_advanced_bind udp443_unassured up_tcp_bytes up_udp_bytes up_large up_live_bytes syn_first syn_retry syn_paired syn_slow syn_slow_retry syn_conflict syn_sum_ms wan_channel bind_rate channel_miss ccmni2_bytes ccmni3_bytes ppe_ip_bytes usb_ip_bytes wifi_ip_bytes ext_ip_bytes ppe_l2_bytes v6_ip_bytes udp_ip_bytes ct_ip_bytes tail_ack_ok tail_data_ok tail_extended tail_ack_expired tail_data_expired repeat_seq repeat_ack probe_reject probe_state probe_policy probe_tuple bind_changed bind_recheck bind_no_wait profile tcp_age udp_age udp_grace udp_zero_reject udp_length_reject tcp_closed_drop tcp_drain_drop cooldown_tx cooldown_burst udp_gaps tcp_retry tcp_rebound retry_sw ext_tagged ext_bound ext_queued udp_bound udp_queued v6_bound v6_queued up_seen up_sw tcp_checks non443_bound non443_queued tcp_grace wait_extended wait_bound wait_expired wait_aborted tcp_timeout udp_timeout wait_generation wait_timeout wait_cancel bound_lost established_return flow_stalls sw_wait sw_return sw_conflict rx_rate rx_tag bridge_seen large tag_failed tls_checks ct_lookup ct_tuple skipped ct_miss state_miss stage errno med_ready usb_ifindex bridge_ifindex wifi_bound usb_bound wifi_tagged wifi_queued lan_queued peer_fail lan_tagged binding_enabled paused med_consumed med_rejected nonhost bid_mismatch usb_tagged rate_hits eligible attempted bind_reject bind_transitions ct_synced fin_seen tail_queued stale_drop soft_drop hard_drop cooldown tail_control tail_unsynced tail_expired tail_limit tx_pressure recoveries_started first_code first_key first_len first_path first_foe first_tcp first_flags first_remaining drop_code drop_key drop_len drop_path drop_foe drop_tcp drop_flags drop_remaining last_foe last_tcp last_flags last_crsn last_sp last_ring last_idx last_len last_key last_path last_late edma_rx usb_queued edma_drops bad_meta bad_foe bad_output mdma_ctx mdma_done fdma_done pit_rd pit_wr rd wr]])
if r.stage then r.ppe=1 end
r.ppe_mode=read('/tmp/q10-ppe-mode'):match('^([%w_]+)')
r.sample_rev=1
r.tables=status:match('tables=(%d+/%d+)')
if (r.lab==6 or r.lab==76) and (r.stage or 0)>=2 and r.med_ready==1 then
 fields('/proc/q10_ppe_snapshot','ssr0_wr ssr0_rd ssr0_tx_wr ssr0_tx_rd ssr1_wr ssr1_rd bat_wr bat_rd pit2 pit3 ul2 ul23')
end
local net=query('ifstatus cellular 2>/dev/null')
local call=decode(read('/tmp/q10/data-call.json'))
r.result=tonumber(call.result)
if type(net.up)=='boolean' then r.up=net.up and 1 or 0 end
local dev=net.l3_device or call.ifname
if type(dev)=='string' and dev:match('^ccmni%d%d?$') and #dev<=7 then
 r.dev=dev;stats(r,dev,'cell_')
end
local mode,shaped_dev,down,up=read('/tmp/q10/sqm/status'):match('^([%w_]+) ([%w_]+) (%d+) (%d+) ')
r.sqm_state=mode
r.sqm_dev=shaped_dev
r.down_kbit=tonumber(down)
r.up_kbit=tonumber(up)
if mode=='hybrid' then
 fields('/tmp/q10/sqm/auto','ar_down ar_up ar_rx ar_tx ar_down_state ar_up_state ar_rtt ar_base ar_extra ar_peers ar_v6 ar_time ar_dl_cap ar_ul_cap ar_source ar_dl_ok ar_ul_ok ar_dl_hi ar_ul_hi')
 if r.ar_time and r.t and math.abs(r.t-r.ar_time)<=5 then
  r.down_kbit=r.ar_down
  r.up_kbit=r.ar_up
 else
  r.down_kbit=nil
  r.up_kbit=nil
  for k in pairs(r) do if k:match('^ar_') then r[k]=nil end end
 end
 fields('/tmp/q10/sqm/counters','cake_up_bytes cake_up_packets cake_up_drops cake_up_backlog cake_down_bytes cake_down_packets cake_down_drops cake_down_backlog')
end
fields('/tmp/q10-wifi56/flash','flash_active flash_remaining')
fields('/tmp/q10-wifi56/now','fq_active fq_lowlatency fq_sent fq_drop fq_overlimit fq_ecn ap_sample ap_tx ap_rx_packets ap_errors ap_quiet ap_pending ap_wmm_peak ap_timeout ap_cmd_timeout ap_ack_drop ap_strikes ap_attempts ap_q0 ap_q1 ap_q2 ap_q3 cpu_pct cpu_mc rxdrop0 rxdrop1 rxdrop2 rxdrop3 aprxdrop')
if r.ap_sample and r.t then r.ap_age=r.t-r.ap_sample end
if (r.hard_drop or 0)>0 then
 local fault=read('/proc/q10_ppe_faults'):match('([^\n]+)\n?$')
 if fault and fault:match('^%d+[%d ]+$') then r.hard_latest=fault end
end
stats(r,'usb0','usb_')
stats(r,'uap0','ap5_')
stats(r,'muap0','ap2_')
if r.ap5_tx_bytes or r.ap2_tx_bytes then
 r.wifi_tx_bytes=(r.ap5_tx_bytes or 0)+(r.ap2_tx_bytes or 0)
end
r.flow=tonumber((read('/etc/config/firewall'):match("option%s+flow_offloading%s+['\"]?([01])") or '0'))
local radio=query('/usr/sbin/q10-radio-status 2>/dev/null')
r.act=tonumber(radio.act);r.sinr=tonumber(radio.sinr);r.rsrp=tonumber(radio.rsrp)
if tonumber(radio.sampled_at) then r.radio_age=os.time()-tonumber(radio.sampled_at) end
-- Retain the last failure after a successful re-arm. Exclude endpoint
-- addresses, transport ports, and DMA addresses from the LuCI export.
local function qdma(path)
 local data=read(path)
 if data=='' then return nil end
 local q={flows={}}
 local allow={}
 for k in ([[enabled observing pinned reason automatic resident channel fault_flow selected published_total retired_total
 renewals dirty quiet_failed quiet_polls pending_at_fault late_reclaim late_mdma drain_us cleanup_us fault_tx_head
 meter_epoch mdma2_bytes mdma3_bytes candidates qualified probation duplicate expired evicted ct_reject slot_reject full_waits full_bypass max_wait_ms ct_gone idle_retired max_gone_gap_ms max_retire_us
 fault_mdma_before submitted reclaimed mdma_seen hw_ip_bytes software software_same_seq mdma_start mdma_end
 recovery_wait held_slots retry_count retry_ms recovered identity_lost simulated_ms late_us wait_ms
 ppe_busy_samples tx_busy_samples mdma_moves invalid_ring min_gap ring_bypass busy_bypass cache_syncs cache_fail cache_waits cache_post cache_injected cache_rechecks
 deferred outstanding reaped_next reaped_timer reaped_stop lag_max_ns quick_poll favor_small profile_wait
 wait_samples q_ns m_ns submit_ns q_max_ns m_max_ns over_10us q_short q_slow m_short m_slow
 fast_ack fast_udp fast_dns fast_limited retire_waits retire_resumed retire_timeout
 hash_buckets live_bindings peak_bindings alloc_miss collisions detail_limit
 rx_count rx_cpu rx_dma tx_cpu tx_dma ppe0_reg cache_reg qdma_reg fault_header
 fault_ppe_reg fault_cache_reg fault_ka_reg fault_qdma_reg fault_desc fault_done unreclaimed fault_rx_cpu fault_rx_dma fault_tx_cpu fault_tx_dma
 qdma_idle ppe0_busy prior_retries busy_polls uptime flow key state tx done mdma sw same_seq slot_retired
 first_readback final_header retire_attempts retire_readback retire_header ka_updates ka_cleared changed_word changed_xor]]):gmatch('%S+') do allow[k]=true end
 local dst=q
 for line in data:gmatch('[^\n]+') do
  if line:match('^flow=') then dst={};table.insert(q.flows,dst) end
  for k,v in line:gmatch('([%w_]+)=([%w_%-]+)') do
   if allow[k] then
    if k:match('_reg$') or k:match('header$') or k:match('readback$') or k=='changed_xor' then dst[k]=v
    else dst[k]=tonumber(v) or v end
   end
  end
 end
 return q
end
r.qdma=qdma('/proc/q10_qdma_flow')
r.qdma_last=qdma('/tmp/q10-qdma-last')
r.qdma_hold=read('/tmp/q10-qdma-hold'):match('^([%w_]+)')
print(json.stringify(r))
