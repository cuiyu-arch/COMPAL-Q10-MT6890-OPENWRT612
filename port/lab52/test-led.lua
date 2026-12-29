-- Run the unmodified service loop with simulated files, time and telemetry.
local path=assert(arg[1])
local now=1000
local s,p,ap,ap2,out
local function read(name)
 if name=='/tmp/q10/radio.json' then return '{}' end
 if name=='/sys/class/net/uap0/carrier' then return ap end
 if name=='/sys/class/net/muap0/carrier' then return ap2 end
 error(name)
end
package.loaded['nixio.fs']={readfile=read}
package.loaded['luci.jsonc']={parse=function() return s end}
package.loaded['nixio']={nanosleep=function() coroutine.yield() end}
dofile=function(f)
 assert(f=='/usr/lib/q10/q10-radio.lua')
 return {power=function() if not p then error('busy') end; return p end}
end
os.time=function() return now end
os.execute=function(cmd) assert(cmd:match('^/usr/sbin/q10%-radio%-status ')) end
io.open=function(name,mode)
 assert(name=='/proc/q10_led' and mode=='w')
 return {write=function(_,line)out=line end,close=function()end}
end
local co=coroutine.create(assert(loadfile(path)))
local function check(w,n,b)
 out=nil
 local ok,err=coroutine.resume(co)
 assert(ok,err)
 local expected=string.format('%d %d %d\n',w,n,b)
 assert(out==expected,'expected '..expected..'got '..tostring(out))
 now=now+3
end
s={ready=true,technology='NR SA',sampled_at=now}
ap='1\n'
p={available=true,percent=19}
check(1,5,1)
ap,ap2='0','1'
p.percent=20;s.technology='NR NSA';check(1,5,5)
p.percent=60;s.technology='LTE';check(1,4,5)
ap2='0';p.percent=61;s.technology='未注册';s.act=6;check(2,3,2)
s.act=nil;p.charging=true;p.ibat_ua=1499999;check(2,0,6)
p.ibat_ua=1500000;check(2,0,3)
p.ibat_ua=0;check(2,0,3)
p.bypass=1;p.percent=42;check(2,0,5)
p.status=4;check(2,0,2)
p={board_mode=1,source_type=2};check(2,0,7)
p.source_type=4;check(2,0,0)
p={available=true,percent=0};s.technology='NR';check(2,5,1)
s.sampled_at=now-40;p=nil;check(2,0,1)
s=nil;check(2,0,1);check(2,0,0)
print('PASS LED Lua thresholds, charge current, direct power, APs, radio modes and stale samples')
