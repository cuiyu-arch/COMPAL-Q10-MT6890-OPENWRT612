-- Read-only RPC. Restrict output to 360 complete numeric samples from RAM.
local rows={}
local total=0
for _,name in ipairs({'trace.old','trace'}) do
 local f=io.open('/tmp/q10/sqm/'..name,'r')
 if f then
  for line in f:lines() do
   if #line<384 and not line:find('[^%d %-]') then
    local values={}
    for token in line:gmatch('%S+') do
     if not token:match('^%-?%d+$') then values={};break end
     values[#values+1]=string.format('%.0f',tonumber(token))
    end
    if #values==25 then
     rows[total%360]='['..table.concat(values,',')..']'
     total=total+1
    end
   end
  end
  f:close()
 end
end
local out={}
for i=math.max(total-360,0),total-1 do out[#out+1]=rows[i%360] end
print('{"rows":['..table.concat(out,',')..']}')
