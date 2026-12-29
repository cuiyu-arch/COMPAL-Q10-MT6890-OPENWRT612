"""Exercise the shipped Lua with emulated AArch64, fake proc/debugfs and sysfs data."""
import json,sys,subprocess,tempfile
from pathlib import Path
root=Path(sys.argv[1])
with tempfile.TemporaryDirectory() as tmp:
    t=Path(tmp)
    pin=t/'pins'
    power=t/'q10_rf/sim1'
    power.parent.mkdir()
    lua=t/'sim86.lua'
    src=(root/'usr/lib/q10/sim86.lua').read_text()
    lua.write_text(src.replace('/proc/',tmp+'/').replace('/tmp/q10/',tmp+'/'))
    def read(mode='read'):
        cmd=['qemu-aarch64','-L',str(root),str(root/'usr/bin/lua5.1'),'-e',
          "package.cpath='"+str(root)+"/usr/lib/lua/?.so;'..package.cpath",str(lua),mode,str(pin),str(power)]
        return json.loads(subprocess.check_output(cmd))
    assert set(read()['current'].values())=={-1}
    (t/'uptime').write_text('152.39 0\n')
    (t/'q10_sim1_eint').write_text('loaded=1 queries=127\n')
    power.write_text('en=1 stb=0\n')
    pin.write_text('pin 82 (GPIO82) 082: 1001031100\npin 83 (GPIO83) 83:gpio 083: 1000041100\n')
    event=read('event')
    assert event==dict(gpio83=0,mux83=1,dir83=0,vsim1_en=1,vsim1_stb=0,eint_loaded=1,eint_query_mask=127,uptime_s=152),event
    (t/'sim86-pending').write_text(json.dumps(dict(event,private='omit')))
    (t/'sim86-absent').write_text('not JSON')
    pin.write_text('pin 83 (GPIO83) 083: 0001-951101 (1 0)\n')
    power.write_text('en=1 stb=1\n')
    data=read()
    assert data['format']=='q10-sim-86' and data['current']['gpio83']==1 and data['current']['vsim1_stb']==1
    assert data['pending']==event and 'absent' not in data
    (t/'sim86-absent').write_text(json.dumps(event))
    pin.write_text('pin 83 (GPIO83) 083: 000-22041101\n')
    power.write_text('en=0 stb=0\n')
    (t/'q10_sim1_eint').write_text('loaded=0 queries=0\n')
    r=read()
    assert r['absent']==event and r['current']['gpio83']==-1 and r['current']['vsim1_en']==0 and r['current']['eint_loaded']==0
    print('PASS SIM AArch64 unknown, high/low, PMIC stable, EINT mask, sanitised event history')
