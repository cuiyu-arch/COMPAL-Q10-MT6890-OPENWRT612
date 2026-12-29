"""Build Lab75 from the standard Lab74 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab74'
abi=old[:-2]+'75'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab74','nvmex-P20-Lab75'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab74','system_lab Lab75'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
edit('usr/libexec/q10-ppe-control',('"$lab" != 74','"$lab" != 75'))
target=r/'usr/libexec/q10-sqm'
assert target.read_bytes()==(src.parent/'lab74/q10-sqm').read_bytes()
target.write_bytes((src/'q10-sqm').read_bytes())
auto=r'''if [ "${state:-}" = hybrid ] && [ -r /tmp/q10/sqm/auto ];then
 awk 'NR==1 {now=int($1);next}
  NR==2 {
    for(i=1;i<=NF;i++)if($i~/^ar_(down|up|rx|tx|down_state|up_state|rtt|base|extra|peers|v6|time)=-?[0-9]+$/){
      split($i,a,"=");v[a[1]]=a[2]
    }
    if(v["ar_time"]<=now+1 && now-v["ar_time"]<=5)
      for(k in v)printf ",\"%s\":%s",k,v[k]
  }' /proc/uptime /tmp/q10/sqm/auto || :
fi
'''
point='if [ -r /proc/q10_qdma_flow ];then'
edit('usr/libexec/q10-flow',(point,auto+point))
edit(view+'about.js',('P20-Lab74','P20-Lab75'),
     ('Lab74 新增 PPE 低延迟实验模式。保留下行 PPE，在 LAN 出口和蜂窝上行使用 CAKE，并缩短主 AP 普通发送队列。',
      'Lab75 新增 PPE 智能低延迟。根据蜂窝延迟与实际流量分别调整上下行 CAKE 带宽，无需手填网速。'))
for name in ('flow.js','ppe.js'):
    (r/view/name).write_bytes((src/name).read_bytes())
(r/'usr/lib/q10/q10-ppe.lua').write_bytes((src/'q10-ppe.lua').read_bytes())
