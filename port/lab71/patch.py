"""Build Lab71 from the unmodified Lab70 image plus its tested online fixes."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab70'
abi=old[:-2]+'71'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab70','nvmex-P20-Lab71'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab70','system_lab Lab71'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
for f,digest in [
    ('usr/libexec/q10-ppe-control','2e26286de7784901'),
    ('usr/lib/q10/q10-ppe.lua','21363c3c65142d10'),
    ('usr/sbin/q10-traffic','d07823307ce823fb'),
    (web+'q10-phone-header.js','34c4b8c7dcd532f5'),
    (view+'ppe.js','93b0ed84e41e6e05')]:
    dest=r/f
    assert hashlib.sha256(dest.read_bytes()).hexdigest().startswith(digest),f
    dest.write_bytes((src/'live'/dest.name).read_bytes())
edit('usr/libexec/q10-ppe-control',('"$lab" != 70','"$lab" != 71'))
edit('usr/lib/q10/q10-ppe.lua',('r.lab==70','r.lab==71'),
     ('wait_timeout wait_cancel','tcp_grace wait_extended wait_bound wait_expired wait_aborted tcp_timeout udp_timeout wait_generation wait_timeout wait_cancel'))
edit(view+'flow.js',('lab===70','lab===71'),('Lab70 驱动','Lab71 驱动'))
edit(view+'about.js',('P20-Lab70','P20-Lab71'),
     ('Lab70 优先加速持续上传，按秒清理已失效的连接。PPE 诊断分别显示接口和硬件上行速率。',
      'Lab71 为握手较慢的 TCP 连接增加一次建表机会，修正空闲误暂停和顶栏硬件上传统计。'))
edit(view+'ppe.js',('b.lab===70','b.lab===71'),("format:'q10-ppe-70'","format:'q10-ppe-71'"),
     ("     ['等待超时 / 取消 / 表项失效 / 活跃时回退'", """     ['TCP 补充等待（秒）',label(b.tcp_grace)],
     ['延长等待 / 成功建表 / 再次超时 / 取消',fields('wait_extended','wait_bound','wait_expired','wait_aborted')],
     ['建表超时 TCP / UDP / 通道切换取消',fields('tcp_timeout','udp_timeout','wait_generation')],
     ['等待超时 / 取消 / 表项失效 / 活跃时回退'"""))
assert 'kernel+=' not in (r/web/'view/status/include/10_system.js').read_text()
for f in ('usr/sbin/q10-traffic','usr/libexec/q10-ppe-control'):
    assert (r/f).stat().st_mode&0o111
