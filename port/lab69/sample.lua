-- Retain the last failure after a successful re-arm. Exclude endpoint
-- addresses, transport ports, and DMA addresses from the LuCI export.
local function qdma(path)
 local data=read(path)
 if data=='' then return nil end
 local q={flows={}}
 local allow={}
 for k in ([[enabled observing pinned reason automatic resident channel fault_flow selected published_total retired_total
 renewals dirty quiet_failed quiet_polls pending_at_fault late_reclaim late_mdma drain_us cleanup_us fault_tx_head
 fault_mdma_before submitted reclaimed mdma_seen hw_ip_bytes software software_same_seq mdma_start mdma_end
 qdma_idle ppe0_busy prior_retries busy_polls uptime flow key state tx done mdma sw same_seq slot_retired
 first_readback final_header retire_attempts retire_readback retire_header ka_updates ka_cleared changed_word changed_xor]]):gmatch('%S+') do allow[k]=true end
 local dst=q
 for line in data:gmatch('[^\n]+') do
  if line:match('^flow=') then dst={};table.insert(q.flows,dst) end
  for k,v in line:gmatch('([%w_]+)=([%w_%-]+)') do
   if allow[k] then
    if k:match('header$') or k:match('readback$') or k=='changed_xor' then dst[k]=v
    else dst[k]=tonumber(v) or v end
   end
  end
 end
 return q
end
r.qdma=qdma('/proc/q10_qdma_flow')
r.qdma_last=qdma('/tmp/q10-qdma-last')
r.qdma_hold=read('/tmp/q10-qdma-hold'):match('^([%w_]+)')
