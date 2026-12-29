-- Q10 DIY board. The kernel owns all timers, including the one boot sequence.
local nixio=require('nixio')
local fs=require('nixio.fs')
local json=require('luci.jsonc')
local radio=dofile('/usr/lib/q10/q10-radio.lua')

local function up(iface)
 return tonumber(fs.readfile('/sys/class/net/'..iface..'/carrier') or '')==1
end

local function network(s,now)
 if type(s)~='table' or not s.ready or math.abs(now-(tonumber(s.sampled_at) or 0))>=40 then
  return 0
 end
 local rat=s.technology or ''
 if rat=='NR' or rat=='NR SA' or rat=='NR NSA' then return 5 end
 if rat=='LTE' then return 4 end
 -- COPS AcT for UTRAN and HSPA, even if the overview lacks a 3G label.
 if s.act==2 or s.act==4 or s.act==5 or s.act==6 then return 3 end
 return 0
end

local function battery(p)
 if type(p)~='table' then return nil end
 if p.board_mode==1 then
  -- RT9467 2 = SDP, 3 = non-standard SDP. Other direct supplies stay dark.
  return (p.source_type==2 or p.source_type==3) and 7 or 0
 end
 if not p.available or (p.adc_error or 0)~=0 then return nil end
 if p.status==4 then return 2 end -- POWER_SUPPLY_STATUS_FULL
 if p.charging and p.bypass~=1 then
  -- Use battery current, never USB input current or the configured limit.
  local ua=p.ibat_ua
  if ua and ua>10000 and ua<1500000 then return 6 end
  return 3
 end
 if not p.percent or p.percent<0 or p.percent>100 then return nil end
 if p.percent<20 then return 1 end
 if p.percent<=60 then return 5 end
 return 2
end

local next_refresh,bat,misses=0,0,0
while true do
 local now=os.time()
 if now>=next_refresh or next_refresh-now>10 then
  os.execute('/usr/sbin/q10-radio-status >/dev/null 2>&1')
  next_refresh=now+10
 end
 local net=network(json.parse(fs.readfile('/tmp/q10/radio.json') or '{}'),now)
 local wifi=(up('uap0') or up('muap0')) and 1 or 2
 local ok,p=pcall(radio.power)
 local value=ok and battery(p) or nil
 -- The power driver may return EAGAIN during a role change.
 if value~=nil then
  bat,misses=value,0
 else
  misses=misses+1
  if misses>=3 then bat=0 end
 end
 local f=io.open('/proc/q10_led','w')
 if f then
  f:write(string.format('%d %d %d\n',wifi,net,bat))
  f:close()
 end
 nixio.nanosleep(3,0)
end
