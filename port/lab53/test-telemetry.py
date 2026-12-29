"""Read back the exact UBI scripts and drive their parsers with ARM64 Lua and awk."""
import json, os, re, subprocess, tempfile
from pathlib import Path

out=Path('out/lab53')
root=next((Path((out/'last').read_text().strip())/'check').glob('*/rootfs'))
r=Path((out/'last').read_text().strip())/'root'
q=['qemu-aarch64','-L',str(r)]
env=dict(os.environ,LUA_PATH=str(r/'usr/lib/lua/?.lua'),LUA_CPATH=str(r/'usr/lib/lua/?.so'))
def run(cmd,**kw):
    return subprocess.run(cmd,env=env,text=True,check=True,capture_output=True,**kw).stdout

delta=(root/'usr/libexec/q10-ppe-delta').read_text()
awk=delta.split(" | awk '\n",1)[1].rsplit("'",1)[0]
counters=' '.join(re.findall(r'(?:count|count2)=split\("([^"]+)"',delta)).split()
keys=set(re.findall(r'([a-z0-9_]+)=%',Path('port/lab53/ppe/q10-init.inc').read_text()))
assert set(counters)-keys=={'ccmni_rx_bytes'},set(counters)-keys
def fixture(n):
    large=5*1024**3
    data={k:0 for k in counters}
    data.update(ppe_ip_bytes=large+1000000*n,usb_ip_bytes=400000*n,
                wifi_ip_bytes=large+600000*n,ccmni_rx_bytes=large+1500000*n,
                tail_ack_ok=n*3,tail_extended=n*2,repeat_seq=2*n,
                recent6=2*n,retired6=n,usb_sw=7*n,close_early=14,close_late=3,hard_drop=1,hard_close=1,wifi_busy=11,quic_initial=8,quic_advance=6,quic_advanced_bind=5,syn_retry=4,up_udp_bytes=large,bind_no_wait=7,edma_rx=n*700,lan_queued=n*700)
    return 'lab=53 stage=4 med_ready=1 paused=0 mode=active sec=%d\n'%n+' '.join(f'{k}={v}' for k,v in data.items())+'\nEND\n'
text=run(q+[str(r/'bin/busybox'),'awk',awk],input=fixture(1)+fixture(2))
print(text)
assert 'PPE IP Mbps 8.00 (USB 3.20 WiFi 4.80 Ethernet 0.00) ccmni2 total Mbps 12.00' in text
assert 'recent6=2' in text and 'retired6=1' in text and 'usb_sw=7' in text
assert 'tail_ack_ok=3' in text and 'EDMA forwarded' in text
with tempfile.TemporaryDirectory() as tmp:
    s=Path(tmp)/'replay.lua'
    s.write_text("""
local data=[["""+fixture(2)+"""]]
local function reader(s)
 return {read=function() return s end,close=function() end}
end
io.open=function(path)
 if path=='/proc/q10_ppe_status' then return reader(data) end
 if path=='/sys/class/net/ccmni2/statistics/rx_bytes' then return reader('5371709120') end
 if path=='/tmp/q10-wifi53/now' then return reader('ap_sample=109 ap_pending=-1 ap_attempts=1 ap_quiet=18') end
 if path=='/proc/q10_ppe_faults' then return reader('event age_ms code key serial path foe tcp flags len\\n1 42 11 19 8 2 3 7 16 54\\n') end
 if path=='/proc/uptime' then return reader('110.45 230.00') end
end
io.popen=function(cmd)
 if cmd:match('ifstatus') then return reader('{"up":true,"l3_device":"ccmni2"}') end
 return reader('{}')
end
dofile(arg[1])
""")
    parsed=json.loads(run(q+[str(r/'usr/bin/lua5.1'),str(s),str(root/'usr/lib/q10/q10-ppe.lua')]))
    assert parsed['ppe_ip_bytes']==5370709120 and parsed['cell_rx_bytes']==5371709120
    assert parsed['usb_ip_bytes']==800000 and parsed['wifi_ip_bytes']==5369909120
    assert parsed['tail_ack_ok']==6 and parsed['tail_extended']==4 and parsed['bind_no_wait']==7
    assert parsed['quic_initial']==8 and parsed['quic_advance']==6 and parsed['quic_advanced_bind']==5
    assert parsed['syn_retry']==4 and parsed['up_udp_bytes']==5*1024**3
    assert parsed['close_early']==14 and parsed['close_late']==3 and parsed['wifi_busy']==11
    assert parsed['ap_quiet']==18 and parsed['ap_pending']==-1 and parsed['hard_latest']=='1 42 11 19 8 2 3 7 16 54'
    assert parsed['repeat_seq']==4 and parsed['lab']==53
print('PASS ARM64 Lua/BusyBox, amounts above 4 GiB, EDMA vs total, signed image script readback')
