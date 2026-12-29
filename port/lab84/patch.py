"""Build Lab84 from the standard Lab83 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab83'
abi=old[:-2]+'84'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab83','nvmex-P20-Lab84'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab83','system_lab Lab84'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
assert hashlib.sha256((r/'usr/libexec/q10-md-recover').read_bytes()).hexdigest()=='95cd8bd309f9c9d2a229d82c7ba1cdf0af2c4e1156c3ddb3372f8e4e8070ed1d'
assert hashlib.sha256((r/'usr/libexec/q10-ppe-control').read_bytes()).hexdigest()=='64cc1ee58ec8cf3d224d61128c722b1a331b7752c3f5c1c71b96601f38c6abcf'
edit('usr/libexec/q10-ppe-control',('"$lab" != 83','"$lab" != 84'))
edit(view+'about.js',('P20-Lab83','P20-Lab84'),
     ('Lab83 智能模式按流量选择卸载，优先处理纯 ACK 和交互小包，加快双向传输时的上行恢复。',
      'Lab84 智能模式优化下行突发缓冲和 Wi-Fi 发送队列，保留上行策略。'))
assert (r/'usr/libexec/q10-wifi-watch').read_bytes()==(src.parent/'lab74/q10-wifi-watch').read_bytes()
for name in ('ambr.lua','q10-sqm','flow.js','ppe.js','history.lua'):
    directory={'ambr.lua':'usr/lib/q10/','q10-sqm':'usr/libexec/','history.lua':'usr/lib/q10/'}.get(name, view)
    assert (r/directory/name).read_bytes()==(src.parent/'lab83'/name).read_bytes(),name
