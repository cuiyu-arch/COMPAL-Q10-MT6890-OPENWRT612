"""Build Lab76 from the standard Lab75 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab75'
abi=old[:-2]+'76'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab75','nvmex-P20-Lab76'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab75','system_lab Lab76'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
edit('usr/libexec/q10-ppe-control',('"$lab" != 75','"$lab" != 76'))
target=r/'usr/libexec/q10-sqm'
assert target.read_bytes()==(src.parent/'lab75/q10-sqm').read_bytes()
target.write_bytes((src/'q10-sqm').read_bytes())
edit('usr/libexec/q10-flow',('extra|peers|v6|time)','extra|peers|v6|time|dl_cap|ul_cap|source|dl_ok|ul_ok|dl_hi|ul_hi)'))
edit('usr/libexec/rpcd/q10',('"ppe_sample":{}','"ppe_sample":{},"ar_history":{}'),
     (' ppe_sample) exec',' ar_history) exec timeout -k 1 3 lua /usr/lib/q10/history.lua;;\n ppe_sample) exec'))
acl='usr/share/rpcd/acl.d/luci-app-q10.json'
edit(acl,('"ppe_sample",','"ppe_sample",\n          "ar_history",'))
import json
json.loads((r/acl).read_text())
edit(view+'about.js',('P20-Lab75','P20-Lab76'),
     ('Lab75 新增 PPE 智能低延迟。根据蜂窝延迟与实际流量分别调整上下行 CAKE 带宽，无需手填网速。',
      'Lab76 智能低延迟按蜂窝 AMBR 设置调速上限，记忆近期稳定吞吐，在拥堵与稳定速率之间二分探测。PPE 诊断可导出设备端调速历史。'))
for name in ('flow.js','ppe.js'):
    (r/view/name).write_bytes((src/name).read_bytes())
(r/'usr/lib/q10/q10-ppe.lua').write_bytes((src/'q10-ppe.lua').read_bytes())
