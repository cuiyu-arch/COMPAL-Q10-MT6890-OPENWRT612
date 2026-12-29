"""Build Lab77 from the standard Lab76 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab76'
abi=old[:-2]+'77'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab76','nvmex-P20-Lab77'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab76','system_lab Lab77'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
edit('usr/libexec/q10-ppe-control',('"$lab" != 76','"$lab" != 77'))
edit(view+'about.js',('P20-Lab76','P20-Lab77'),
     ('Lab76 智能低延迟按蜂窝 AMBR 设置调速上限，记忆近期稳定吞吐，在拥堵与稳定速率之间二分探测。PPE 诊断可导出设备端调速历史。',
      'Lab77 将蜂窝收包头和分片分开分配，增加接收缓冲统计，精简 PPE 连接记录。沿用 Lab76 智能低延迟策略。'))
