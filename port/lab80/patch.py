"""Build Lab80 from the standard Lab79 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab79'
abi=old[:-2]+'80'
def edit(name,*pairs):
    p=r/name
    text=p.read_text()
    for a,b in pairs:
        assert a in text,(name,a)
        text=text.replace(a,b)
    p.write_text(text)
for f in ('q10-modem-ram-start','q10-modem-ram-setup','q10-provision','q10-usb-up',
          'q10-modem-devices-bind','q10-wifi-cell-up','q10-modem-pmic-probe',
          'q10-modem-probe','q10-wifi-probe'):
    edit('usr/sbin/'+f,('nvmex-P20-Lab79','nvmex-P20-Lab80'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab79','system_lab Lab80'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
for f,h in [('q10-md-recover','8bb2fe564669092cf9a275217d7c08b6cc9999355569c05349fa9e83579c5aea'),
            ('q10-ppe-control','3ca3165f2df690d15a587e5daf35918bf1edfd81dc79c21ba9345fd848af1d96')]:
    assert hashlib.sha256((r/'usr/libexec'/f).read_bytes()).hexdigest()==h
# The persistent guard is temporary. Do not make it a permanent shell
# latch or overwrite a pre-existing crash/driver latch. An exception
# during THIS boot still blocks PPE via md-exception until a clean boot.
edit('usr/libexec/q10-ppe-control',('"$lab" != 79','"$lab" != 80'),
     ('  fault modem;return','  pause modem;return'))
recovery='usr/libexec/q10-md-recover'
s=(r/recovery).read_text()
edit(recovery,(s[s.index('record(){'):s.index('redial(){')],(src/'md-record.sh').read_text()),
     ('armed=0','refreshed=0\narmed=0'),
     ('  touch "$D/md-exception"','  touch "$D/md-exception"\n  refreshed=0\n  snapshot'),
     ('   if redial;then','   record\n   if redial;then'),
     (' [ "$md" = 5 ] && [ "$((now-fault))" -ge 90 ]', ''' if [ "$refreshed" = 0 ] && [ "$((now-fault))" -ge 16 ];then
  record && refreshed=1
 fi
 [ "$md" = 5 ] && [ "$((now-fault))" -ge 90 ]'''))
edit(view+'about.js',('P20-Lab79','P20-Lab80'),
     ('Lab79 智能低延迟区分上传数据与下载确认包，双向传输时根据无线队列拥堵调整速率。',
      'Lab80 减少轻微延迟波动时的连续降速，加快下行恢复，补充基带异常记录。'))
for name in ('ambr.lua','q10-sqm','flow.js','ppe.js','history.lua'):
    directory={'ambr.lua':'usr/lib/q10/','q10-sqm':'usr/libexec/','history.lua':'usr/lib/q10/'}.get(name, view)
    assert (r/directory/name).read_bytes()==(src.parent/'lab79'/name).read_bytes(),name
