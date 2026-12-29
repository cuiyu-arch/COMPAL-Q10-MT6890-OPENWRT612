"""Build Lab81 from the standard Lab80 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab80'
abi=old[:-2]+'81'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab80','nvmex-P20-Lab81'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab80','system_lab Lab81'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
assert hashlib.sha256((r/'usr/libexec/q10-md-recover').read_bytes()).hexdigest()=='95cd8bd309f9c9d2a229d82c7ba1cdf0af2c4e1156c3ddb3372f8e4e8070ed1d'
assert hashlib.sha256((r/'usr/libexec/q10-ppe-control').read_bytes()).hexdigest()=='b30b77731455794812b433cf54686084a44d57ddb343a884fb16762a6e0500d5'
edit('usr/libexec/q10-ppe-control',('"$lab" != 80','"$lab" != 81'))
edit(view+'about.js',('P20-Lab80','P20-Lab81'),
     ('Lab80 减少轻微延迟波动时的连续降速，加快下行恢复，补充基带异常记录。',
      'Lab81 改进智能低延迟模式的上行队列和带宽探测，保留下行调速和基带保护。'))
for name in ('ambr.lua','q10-sqm','flow.js','ppe.js','history.lua'):
    directory={'ambr.lua':'usr/lib/q10/','q10-sqm':'usr/libexec/','history.lua':'usr/lib/q10/'}.get(name, view)
    assert (r/directory/name).read_bytes()==(src.parent/'lab80'/name).read_bytes(),name
