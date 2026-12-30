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
new=new.replace('尚未确认电池状态，暂不提供主机选项。','电池或温度信号未确认。温度未知时不主动请求快充，充电状态由芯片决定。')
new=new.replace("    else if(legacy){",'''    else if(direct&&field('supply_ok')==='1')state='直供输入已验证 9 V';
    else if(legacy){''')
new=new.replace('Lab37 无干预直供实验，严禁接电池。','Lab37 直供，不改电芯恒压或补偿。严禁接电池。').replace(' 网卡需要外部 5 V 供电',' 启动时先识别专用充电口并尝试 9 V 仅供电，之后才读取 USB 模式。网卡需要外部 5 V 供电')
new=new.replace('不请求快充或开启反向供电','内核早期会先检测专用充电口。扩展坞仅允许外部 5 V，不开启反向供电')
assert "直供输入已验证" in new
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
# A stale service or a manual invocation cannot compete with probe.
(root/'usr/sbin/q10-charge-p16').write_text('#!/bin/sh\n# Direct input belongs exclusively to the kernel.\nexit 0\n')
edit('usr/sbin/q10-wait-power', 'presence) present=$v;;',
     '''presence) present=$v;; input_only) if [ "$v" = 1 ];then present=0;fi;;''')
abi='6.12.118-q10-openwrt-nvmex-P20-Lab89'
for name in ('q10-modem-ram-start','q10-modem-ram-setup','q10-provision','q10-usb-up',
             'q10-modem-devices-bind','q10-wifi-cell-up','q10-modem-pmic-probe',
             'q10-modem-probe','q10-wifi-probe'):
    edit('usr/sbin/'+name,'nvmex-P20-Lab89','nvmex-P20-Lab89E')
for name in ('lib/q10/kernelrelease','etc/q10-build.json'):
    edit(name,abi,abi+'E')
(root/'lib/modules'/abi).rename(root/'lib/modules'/(abi+'E'))
for mod in (root/'lib/q10').glob('*.ko'):
    assert (root/'lib/modules'/(abi+'E')/mod.name).samefile(mod)
print('PASS Lab89E system, services and SIM merge')
