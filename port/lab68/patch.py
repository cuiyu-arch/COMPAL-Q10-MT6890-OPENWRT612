from pathlib import Path
import sys

root=Path(sys.argv[1])
old='6.12.118-q10-openwrt-nvmex-P20'
abi=old+'-Lab68'
def edit(name,*changes):
    f=root/name
    s=f.read_text()
    for a,b in changes:
        assert a in s,(f,a)
        s=s.replace(a,b)
    f.write_text(s)
for f in ('q10-modem-ram-start','q10-modem-ram-setup','q10-provision','q10-usb-up','q10-modem-devices-bind','q10-wifi-cell-up','q10-modem-pmic-probe','q10-modem-probe','q10-wifi-probe'):
    edit('usr/sbin/'+f,('nvmex-P20','nvmex-P20-Lab68'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):
    edit(f,(old,abi))
(root/'lib/modules'/old).rename(root/'lib/modules'/abi)
for f in (root/'lib/q10').glob('*.ko'):
    link=root/'lib/modules'/abi/f.name
    if not link.is_symlink():
        link.symlink_to('../../q10/'+f.name)
    assert link.samefile(f)
edit('usr/libexec/rpcd/q10',('system_lab Lab67','system_lab Lab68'))
edit('usr/sbin/q10-ports',('system_lab Lab67','system_lab Lab68'))
edit('usr/libexec/q10-ppe-control',('"$lab" != 56','"$lab" != 68'),
     ('while :;do tick;sleep 3;done','''while :;do
  tick
  if [ -s /tmp/q10-qdma-auto ];then /usr/sbin/q10-qdma-flow watch || :;fi
  sleep 3
 done'''))
edit('usr/lib/q10/q10-ppe.lua',('r.lab==56','r.lab==68'),('[[lab wifi_left','[[lab ct4_retired ct4_drained wifi_left'))
view='www/luci-static/resources/view/'
edit(view+'q10/about.js',('P20-Lab67','P20-Lab68'),('Lab56 默认启用 PPE 下行加速','Lab68 对连接跟踪已释放的 IPv4 TCP 表项单独清理。上行支持手动开启 HTTPS 自动选流。默认启用 PPE 下行加速'))
edit(view+'q10/flow.js',('lab===56','lab===68'),('Lab56 驱动','Lab68 驱动'))
edit(view+'q10/ppe.js',('lab===56','lab===68'),('q10-ppe-56','q10-ppe-68'),
    ("['TCP 关闭后丢弃 / 跟踪释放后丢弃'", "['IPv4 跟踪缺失 · 撤表 / 尾包丢弃',fields('ct4_retired','ct4_drained')],\n     ['TCP 关闭后丢弃 / 跟踪释放后丢弃'"))
edit(view+'status/include/10_system.js',("""if(build.kernel_lab)kernel+='-'+build.kernel_lab;
if(build.system_lab&&build.kernel_lab!==build.system_lab)kernel+='（系统 '+build.system_lab+'）';""",''))
