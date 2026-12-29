-- Reuse the radio page's data-call-aware cache. No direct modem commands.
local json = require('luci.jsonc')
local fs = require('nixio.fs')
local function read(name)
 local f=io.open('/tmp/q10/'..name..'.json','r')
 if not f then return {} end
 local data=f:read(65536)
 f:close()
 local ok,t=pcall(json.parse,data or '')
 return ok and type(t)=='table' and t or {}
end
local dev=arg[1]
local call=read('data-call')
local stamp=(fs.stat('/tmp/q10/data-call.json') or {}).mtime or 0
local radio=read('radio')
local qos=type(radio.qos)=='table' and radio.qos or {}
local sampled=tonumber(radio.sampled_at) or 0
local age=os.time()-sampled
local cid=tonumber(call.cid)
local active=cid and cid>=1 and cid<=255 and cid==math.floor(cid) and
             call.ifname==dev and tonumber(call.result)==0
local valid=active and radio.ready==true and age>=0 and age<=90 and
            sampled>=stamp and tonumber(qos.cid)==cid and tonumber(qos.class)~=5
local function rate(n)
 local mbps=tonumber(n)
 if valid and mbps and mbps>=0.001 and mbps<=10000 then
  return math.floor(mbps*1000+0.5)
 end
 return 0
end
print(string.format('%d %d %d %d',rate(qos.ambr_dl_mbps),rate(qos.ambr_ul_mbps),
                    active and cid or 0,active and stamp or 0))
