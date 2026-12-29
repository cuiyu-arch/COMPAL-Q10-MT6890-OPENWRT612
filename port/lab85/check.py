from pathlib import Path
import sys, subprocess, os, stat

old, root = map(Path,sys.argv[1:])
web = 'www/luci-static/resources/'
tpl = 'usr/share/ucode/luci/template/'
allowed = {
    'usr/sbin/q10-ports','usr/sbin/q10-diag','etc/init.d/log',
    'usr/libexec/q10-wifi-watch','usr/libexec/q10-cell-watch','usr/libexec/q10-md-recover',
    'usr/libexec/rpcd/q10','usr/libexec/rpcd/q10-uplink-probe','usr/lib/q10/q10-ppe.lua',
    tpl+'header.ut', tpl+'footer.ut', tpl+'themes/argon/head.ut',
    web+'q10-feedback.js',web+'q10-phone-header.js',
    web+'view/status/include/10_system.js',web+'view/status/include/29_ports.js',
    web+'view/system/system.js',
    *(web+'view/q10/'+name+'.js' for name in ['overview','flow','ppe','about'])
}
def files(base):
    return {p.relative_to(base).as_posix() for p in base.rglob('*')}
assert files(root)==files(old)|{web+'q10-feedback.js'}
changes={web+'q10-feedback.js'}
for name in files(old):
    a,b=old/name,root/name
    assert a.lstat().st_mode==b.lstat().st_mode,name
    if a.is_symlink(): assert os.readlink(a)==os.readlink(b), name
    elif a.is_file() and a.read_bytes()!=b.read_bytes(): changes.add(name)
assert changes==allowed,changes.symmetric_difference(allowed)
assert (root/'lib/q10/kernelrelease').read_text().strip()=='6.12.118-q10-openwrt-nvmex-P20-Lab84'
assert (root/'usr/libexec/q10-autorate').read_bytes()==(old/'usr/libexec/q10-autorate').read_bytes()
assert (root/'usr/libexec/q10-wifi-watch').read_bytes().split(b'fq_tc()')[1].split(b'telemetry()')[0]==(old/'usr/libexec/q10-wifi-watch').read_bytes().split(b'fq_tc()')[1].split(b'telemetry()')[0]
print('PASS unchanged kernel ABI, forwarding, power, USB, logging views and file modes')
box=['qemu-aarch64','-L',str(root),str(root/'bin/busybox'),'sh']
for op in ['status','off','init','on','ppe','load','cell','usb','wifi']:
    cmd=subprocess.run(box+[str(root/'usr/sbin/q10-diag'),op],capture_output=True,text=True)
    if op in ('status','off','init'):
        assert cmd.returncode==0 and cmd.stdout.strip()=='flash_active=0 flash_remaining=0'
    else: assert cmd.returncode==2
for f in ['usr/libexec/q10-wifi-watch','usr/libexec/q10-cell-watch','usr/libexec/rpcd/q10-uplink-probe']:
    assert 'q10-diag' not in (root/f).read_text()
log=(root/'etc/init.d/log').read_text()
assert 'log_file' not in log and 'start_service_file' not in log
assert 'log_file' not in (root/'etc/config/system').read_text()
assert os.readlink(root/'var')=='tmp'
# Exercise the production start functions even with a restored log_file option.
probe=log+'''
log_file=/etc/q10/should-never-be-written
log_remote=1
log_ip=
log_buffer_size=0
log_size=0
config_load(){ :; }
config_foreach(){ "$3" system 0; }
procd_open_instance(){ echo "$1"; }
procd_set_param(){ :; }
procd_append_param(){ :; }
procd_close_instance(){ :; }
start_service
'''
assert subprocess.check_output(['sh','-c',probe],text=True).strip()=='logd'
assert (root/'etc/rc.d/S12log').is_symlink()
print('PASS RAM logging with restored file setting, no persistent diagnostics')
