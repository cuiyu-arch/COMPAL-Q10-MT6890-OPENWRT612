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
new=new.replace('Lab73 直供','P16 直供').replace('Q10-SIM-Lab86-', 'Q10-SIM-Lab90-')
new=new.replace('尚未确认电池状态，暂不提供主机选项。','电池或温度信号未确认。温度未知时不主动请求快充，充电状态由芯片决定。')
new=new.replace("    else if(legacy){",'''    else if(direct&&field('compat')==='lab37'&&field('supply_ok')==='1')state='直供输入已验证 9 V';
    else if(legacy){''')
new=new.replace('Lab37 无干预直供实验，严禁接电池。','Lab37 直供电-主动申请-9V。严禁接电池。启动时先识别专用充电口，随后读取 USB 模式。').replace('P16 直供电版仅限无电池单板。','P16 直供电-无干预-5V。仅限无电池单板，保留电压保护，不申请升压。CPU 调频最高 937 MHz。')
new=new.replace('不请求快充或开启反向供电','扩展坞仅允许外部 5 V，不开启反向供电')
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
     '''profile) profile=$v;; compat) if [ "$v" = lab73 ] && [ "$profile" = p16 ];then echo passive-5v;exit 0;fi;; presence) present=$v;; input_only) if [ "$v" = 1 ];then present=0;fi;;''')
abi='6.12.118-q10-openwrt-nvmex-P20-Lab89'
for name in ('q10-modem-ram-start','q10-modem-ram-setup','q10-provision','q10-usb-up',
             'q10-modem-devices-bind','q10-wifi-cell-up','q10-modem-pmic-probe',
             'q10-modem-probe','q10-wifi-probe'):
    edit('usr/sbin/'+name,'nvmex-P20-Lab89','nvmex-P20-Lab90')
abi90=abi.removesuffix('89')+'90'
for name in ('lib/q10/kernelrelease','etc/q10-build.json'):
    edit(name,abi,abi90)
(root/'lib/modules'/abi).rename(root/'lib/modules'/(abi90))
for mod in (root/'lib/q10').glob('*.ko'):
    assert (root/'lib/modules'/(abi90)/mod.name).samefile(mod)
web='www/luci-static/resources/'
for name in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):
    edit(name,'system_lab Lab89','system_lab Lab90')
system=web+'view/status/include/10_system.js'
edit(system,"(build.system_lab?build.system_lab+' · ':'')+","")
assert "build.system_lab" not in (root/system).read_text()
edit(web+'q10-feedback.js','Lab89','Lab90')
edit(web+'view/q10/about.js','P20-Lab89','P20-Lab90')
edit(web+'view/q10/about.js','L89 内部验证版','L90 内部验证版')
radio='usr/lib/q10/q10-radio.lua'
edit(radio,' or r.gauge_soc)',')')
edit(radio,'; if r.gauge_soc and r.gauge_soc>=0 and r.gauge_soc<=100 then r.percent=r.gauge_soc;r.percent_estimated=false end','')
edit('usr/sbin/q10-dvfs','insmod /lib/q10/q10_dvfs.ko ceiling=15',\
     """ceiling=15
if [ "$(cat /proc/device-tree/i2c@11c44000/charger@5b/compatible 2>/dev/null)" = compal,q10-rt9467-p16legacy ];then ceiling=5;fi
insmod /lib/q10/q10_dvfs.ko ceiling="$ceiling" """.rstrip())
shutil.copyfile(src/'zero.lua',root/'usr/lib/q10/zero.lua')
rpc='usr/libexec/rpcd/q10'
edit(rpc,'"power_history":{}','"power_zero":{"part":0},"power_history":{}')
edit(rpc,' power_history) snapshot', ' power_zero) exec lua /usr/lib/q10/zero.lua;;\n power_history) snapshot')
edit('usr/share/rpcd/acl.d/luci-app-q10.json','"power_history",','"power_history", "power_zero",')
power=web+'view/q10/power.js'
anchor=" return q.page('供电管理',[\n"
edit(power,anchor,(src/'zero.js').read_text()+anchor)
edit(power,"  q.panel('实时供电',", "  q.panel('0% 电压记录',[zeroNote,q.tools([zeroButton])]),\n  q.panel('实时供电',")
print('PASS Lab90 system, services and SIM merge')
