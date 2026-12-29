"""Build Lab86 from the standard Lab85 root. Keep existing firewall defaults."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab84'
abi=old[:-2]+'86'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab84','nvmex-P20-Lab86'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab85','system_lab Lab86'))
web='www/luci-static/resources/'
view=web+'view/q10/'
import json
edit('usr/libexec/q10-ppe-control',('"$lab" != 84','"$lab" != 86'))
edit(view+'flow.js',('lab===84','lab===86'))
edit(view+'ppe.js',('lab===84','lab===86'),('q10-ppe-84','q10-ppe-86'))
edit(web+'q10-feedback.js',('Lab85','Lab86'))
edit(view+'about.js',('P20-Lab85','P20-Lab86'),
 ('精简概览、状态栏、USB-C 和流量加速页面。日志仅保存在内存中，请在重启前导出。沿用 Lab84 内核。',
  '补齐原厂 SIM1 插拔中断配置。遇到读卡异常，请在重启前到“基带与USB”导出 SIM 诊断。'))
edit(view+'overview.js',("  var root=q.page('基带与USB',",(src/'sim86.js').read_text()+"  var root=q.page('基带与USB',"),
 ("['timezone','系统时间']])],q.btn('刷新',refresh)", "['timezone','系统时间']]),q.tools([checkSIM,exportSIM]),simText],q.btn('刷新',refresh)"))
edit('usr/libexec/rpcd/q10',('"flow_summary":{}','"sim_diag":{},"flow_summary":{}'),
 (' flow_summary) exec',' sim_diag) exec timeout -k 1 3 /usr/libexec/q10-sim-read read;;\n flow_summary) exec'))
acl=r/'usr/share/rpcd/acl.d/luci-app-q10.json'
obj=json.loads(acl.read_text())
obj['luci-app-q10']['read']['ubus']['q10'].append('sim_diag')
acl.write_text(json.dumps(obj,ensure_ascii=False,indent=2)+'\n')
# No command issued to the modem. Ignore sampling errors and keep the watch state machine unchanged.
for indent,marker,event in [('   ',"logger -t q10 'SIM detection pending, allowing 60s for initialization'",'pending'),
                            ('    ','/usr/sbin/q10-sim-diag | logger -t q10','absent')]:
    before=indent+marker
    condition='' if event=='pending' else '[ "$next" != absent ] || '
    after=indent+condition+'timeout -k 1 3 /usr/libexec/q10-sim-read '+event+' </dev/null >/dev/null 2>&1 &\n'+before
    edit('usr/sbin/q10-sim-watch',(before,after))
print('PASS Lab86 views and SIM observation hooks')
