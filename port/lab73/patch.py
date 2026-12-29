"""Build Lab73 from the unmodified Lab72 image plus guarded uplink recovery."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab72'
abi=old[:-2]+'73'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab72','nvmex-P20-Lab73'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab72','system_lab Lab73'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
edit('usr/libexec/q10-ppe-control',('"$lab" != 72','"$lab" != 73'))
edit(view+'about.js',('P20-Lab72','P20-Lab73'),
     ('Lab72 在硬件上行异常时保留待清理表项，确认硬件空闲后重试清理。PPE 诊断新增队列指针和恢复记录。',
      'Lab73 取消自动上行的 4 条连接限制，减少逐帧轮询。开启常驻上行后优先转发下载确认包、DNS 和符合条件的双向 UDP 小包。'))
for name in ('flow.js','ppe.js'):
    (r/view/name).write_bytes((src/name).read_bytes())
(r/'usr/lib/q10/q10-ppe.lua').write_bytes((src/'q10-ppe.lua').read_bytes())
assert 'kernel+=' not in (r/web/'view/status/include/10_system.js').read_text()
assert 'recovery_wait' in (r/'usr/sbin/q10-qdma-flow').read_text()
