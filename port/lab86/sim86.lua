-- No AT, GPIO export, regulator writes, pinctrl changes or identifying data.
local json = require('luci.jsonc')
local function line(path)
 local f = io.open(path,'r')
 if not f then return '' end
 local s = f:read('*l')
 f:close()
 return s or ''
end
local function int(v, max)
 local x = tonumber(v)
 if x and x == math.floor(x) and x >= 0 and x <= max then return x end
 return -1
end
local now = {gpio83=-1, mux83=-1, dir83=-1, vsim1_en=-1, vsim1_stb=-1,
             uptime_s=int(line('/proc/uptime'):match('^(%d+)'),4294967295)}
local loaded,mask=line('/proc/q10_sim1_eint'):match('^loaded=([01]) queries=(%d+)$')
now.eint_loaded=int(loaded,1)
now.eint_query_mask=int(mask,127)
for i=2,#arg do
 local path=arg[i]
 if path:match('/q10_rf/sim1$') then
  local en,stb=line(path):match('^en=([01]) stb=([01])$')
  now.vsim1_en,now.vsim1_stb=int(en,1),int(stb,1)
 elseif path:match('/pins$') then
  local f=io.open(path,'r')
  if f then
   for row in f:lines() do
    -- MTK Paris pin_dbg_show reports mode, direction, output, input...
    local mode,dir,level=row:match('^pin 83 %(GPIO83%) .*083: (%d)([01])[01]([01])[%d%-]')
    if level then
     now.mux83,now.dir83,now.gpio83=int(mode,9),int(dir,1),int(level,1)
     break
    end
   end
   f:close()
  end
 end
end
if arg[1]=='event' then
 print(json.stringify(now))
 return
end
local result={format='q10-sim-86',current=now}
local limits={uptime_s=4294967295, mux83=9, eint_query_mask=127}
for _,event in ipairs({'pending','absent'}) do
 local raw=line('/tmp/q10/sim86-'..event)
 if #raw>0 and #raw<512 then
  local ok,data=pcall(json.parse,raw)
  if ok and type(data)=='table' and type(data.uptime_s)=='number'
     and data.uptime_s>=0 and data.uptime_s<=now.uptime_s then
   local snapshot={}
   for name in pairs(now) do snapshot[name]=int(data[name],limits[name] or 1) end
   result[event]=snapshot
  end
 end
end
print(json.stringify(result))
