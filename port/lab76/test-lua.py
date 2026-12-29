"""Run the actual ARM Lua VM and userspace libraries on isolated fixtures."""
from pathlib import Path
import time,os,json,tempfile,subprocess,sys
r=Path(sys.argv[1])
src=Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    (d/'sqm').mkdir()
    def run(name,*args):
        t=(src/name).read_text().replace('/tmp/q10/',str(d)+'/')
        (d/name).write_text(t)
        return subprocess.check_output(['qemu-aarch64','-L',str(r),
            '-E',f'LUA_PATH={r}/usr/lib/lua/?.lua',
            '-E',f'LUA_CPATH={r}/usr/lib/lua/?.so',
            str(r/'usr/bin/lua5.1'),str(d/name),*args],text=True)
    now=int(time.time())
    (d/'data-call.json').write_text(json.dumps(dict(result=0,cid=2,ifname='ccmni2')))
    os.utime(d/'data-call.json',(now-120,now-120))
    def read(dl,ul,age=0,cid=2,cl=9,dev='ccmni2'):
        qos=dict(ambr_dl_mbps=dl,ambr_ul_mbps=ul,cid=cid,**{'class':cl})
        (d/'radio.json').write_text(json.dumps(dict(ready=True,qos=qos,sampled_at=now-age)))
        return list(map(int,run('ambr.lua',dev).split()))[:2]
    assert read(1000,100)==[1000000,100000]
    assert read(250.5,0)==[250500,0]
    assert read(None,150)==[0,150000]
    assert read(0,0)==read(800,300,age=110)==read(1,1,cid=1)==read(1,1,cl=5)==read(1,1,dev='ccmni3')==[0,0]
    print('PASS current AMBR, partial and absent values, stale radio, mismatched calls and IMS')
    for name,start in [('trace.old',0),('trace',300)]:
        (d/'sqm'/name).write_text(''.join(f'{k}'+(' 0'*24)+'\n' for k in range(start,start+300))+'truncated 1\n')
    rows=json.loads(run('history.lua'))['rows']
    assert len(rows)==360 and rows[0][0]==240 and rows[-1][0]==599
    print('PASS 360-sample history, rolling files and partial line')
