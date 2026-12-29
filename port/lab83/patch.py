"""Build Lab83 from the standard Lab82 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab82'
abi=old[:-2]+'83'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab82','nvmex-P20-Lab83'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab82','system_lab Lab83'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
assert hashlib.sha256((r/'usr/libexec/q10-md-recover').read_bytes()).hexdigest()=='95cd8bd309f9c9d2a229d82c7ba1cdf0af2c4e1156c3ddb3372f8e4e8070ed1d'
assert hashlib.sha256((r/'usr/libexec/q10-ppe-control').read_bytes()).hexdigest()=='04a505ce5b54b8c6bde54e9e959cd13c7abe55290063dea7cb0d61a1b6a4e2b6'
edit('usr/libexec/q10-ppe-control',('"$lab" != 82','"$lab" != 83'))
edit(view+'about.js',('P20-Lab82','P20-Lab83'),
     ('Lab82 加快智能模式上行提速，减少双向传输时的误降速。',
      'Lab83 智能模式按流量选择卸载，优先处理纯 ACK 和交互小包，加快双向传输时的上行恢复。'))
for name in ('ambr.lua','q10-sqm','flow.js','ppe.js','history.lua'):
    directory={'ambr.lua':'usr/lib/q10/','q10-sqm':'usr/libexec/','history.lua':'usr/lib/q10/'}.get(name, view)
    assert (r/directory/name).read_bytes()==(src.parent/'lab82'/name).read_bytes(),name
