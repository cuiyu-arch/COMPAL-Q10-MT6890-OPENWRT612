"""Build Lab74 from the standard Lab73 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab73'
abi=old[:-2]+'74'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab73','nvmex-P20-Lab74'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab73','system_lab Lab74'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
edit('usr/libexec/q10-ppe-control',('"$lab" != 73','"$lab" != 74'))
edit('usr/libexec/q10-flow',('off|active|failed|','off|active|hybrid|draining|failed|'))
edit('usr/sbin/q10-qdma-trial',('    channel=$(awk', '''    [ "$(uci -q get firewall.q10ppe.sqm)" != 2 ] && [ ! -e /tmp/q10/sqm/howner ] || exit 1
    channel=$(awk'''))
for name in ('q10-sqm','q10-wifi-watch'):
    target=r/'usr/libexec'/name
    assert target.read_bytes()==(src.parent/'lab56'/name).read_bytes()
    target.write_bytes((src/name).read_bytes())
edit(view+'about.js',('P20-Lab73','P20-Lab74'),
     ('Lab73 取消自动上行的 4 条连接限制，减少逐帧轮询。开启常驻上行后优先转发下载确认包、DNS 和符合条件的双向 UDP 小包。',
      'Lab74 新增 PPE 低延迟实验模式。保留下行 PPE，在 LAN 出口和蜂窝上行使用 CAKE，并缩短主 AP 普通发送队列。'))
for name in ('flow.js','ppe.js'):
    (r/view/name).write_bytes((src/name).read_bytes())
(r/'usr/lib/q10/q10-ppe.lua').write_bytes((src/'q10-ppe.lua').read_bytes())
assert 'kernel+=' not in (r/web/'view/status/include/10_system.js').read_text()
assert 'recovery_wait' in (r/'usr/sbin/q10-qdma-flow').read_text()
