"""Merge the SIM diagnostics, direct USB roles, early services and matching ABI."""
from pathlib import Path
import sys, shutil
src=Path(__file__).resolve().parent
root=Path(sys.argv[1]).resolve()
o='www/luci-static/resources/view/q10/overview.js'
old=(root/o).read_text()
new=(src.parent/'lab73-compat/overview.js').read_text()
start="  var root=q.page('基带与USB'"
end="   q.panel('网络接口'"
new=new[:new.index(start)]+old[old.index('  const readSIM='):old.index(end)]+new[new.index(end):]
new=new.replace('Lab73 直供','P16 直供').replace('Q10-SIM-Lab86-', 'Q10-SIM-Lab89-')
new=new.replace("battery==='1'?'normal'", "field('input_only')==='1'?'inputOnly':battery==='1'?'normal'")
new=new.replace("    unknown:'尚未确认电池状态", """    inputOnly:'普通版仅供系统用电。电芯温度无法确认，本次启动保持停充。请检查温度探头，恢复后重启。9 V 是否生效以实测输入电压为准。',
    unknown:'尚未确认电池状态""")
assert "inputOnly:" in new and "field('input_only')" in new
assert "sim_diag" in new and 'sink_host' in new and 'dock' in new
(root/o).write_text(new)
def edit(path,a,b):
    f=root/path
    s=f.read_text()
    assert a in s,(path,a)
    f.write_text(s.replace(a,b))
services='etc/init.d/q10-services'
s=(root/services).read_text()
a=s.index(' if grep -qsx profile=p16')
b=s.index(' procd_open_instance supply',a)
edit(services,s[a:b],''' if ! grep -qsx profile=p16 /sys/bus/i2c/devices/4-005b/q10_power/port;then
''')
init=root/'etc/init.d/q10-p16-sink'
shutil.copyfile(src/init.name,init)
init.chmod(0o755)
(root/'etc/rc.d/S16q10-p16-sink').symlink_to('../init.d/q10-p16-sink')
edit('usr/sbin/q10-charge-p16','grep -qsx compat=lab37 "$p/port" && exit 0',
'''grep -qsx compat=lab73 "$p/port" || exit 0''')
edit('usr/sbin/q10-charge-p16',' sleep 2\n idle || continue\n echo detect',
''' sleep 2
 idle || continue
 [ "$(cat "$p/source" 2>/dev/null)" = 4 ] || continue
 echo detect''')
edit('usr/sbin/q10-wait-power', 'presence) present=$v;;',
     '''presence) present=$v;; input_only) if [ "$v" = 1 ];then present=0;fi;;''')
abi='6.12.118-q10-openwrt-nvmex-P20-Lab89'
for name in ('q10-modem-ram-start','q10-modem-ram-setup','q10-provision','q10-usb-up',
             'q10-modem-devices-bind','q10-wifi-cell-up','q10-modem-pmic-probe',
             'q10-modem-probe','q10-wifi-probe'):
    edit('usr/sbin/'+name,'nvmex-P20-Lab89','nvmex-P20-Lab89D')
for name in ('lib/q10/kernelrelease','etc/q10-build.json'):
    edit(name,abi,abi+'D')
(root/'lib/modules'/abi).rename(root/'lib/modules'/(abi+'D'))
for mod in (root/'lib/q10').glob('*.ko'):
    assert (root/'lib/modules'/(abi+'D')/mod.name).samefile(mod)
print('PASS Lab89D system, services and SIM merge')
