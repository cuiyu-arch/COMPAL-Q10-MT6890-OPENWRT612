from pathlib import Path
import sys, subprocess, os, stat

old, root = map(Path,sys.argv[1:])
web = 'www/luci-static/resources/'
tpl = 'usr/share/ucode/luci/template/'
import json
abi=(old/'lib/q10/kernelrelease').read_text().strip()
new=abi.replace('Lab84','Lab86')
assert (root/'lib/q10/kernelrelease').read_text().strip()==new
add={'usr/libexec/q10-sim-read','usr/lib/q10/sim86.lua'}
acl='usr/share/rpcd/acl.d/luci-app-q10.json'
expected=json.loads((old/acl).read_text())
expected['luci-app-q10']['read']['ubus']['q10'].append('sim_diag')
assert json.loads((root/acl).read_text())==expected
allowed = {acl,'usr/sbin/q10-sim-watch','usr/libexec/rpcd/q10','usr/libexec/q10-image',
    'lib/q10/SHA256SUMS',tpl+'header.ut',tpl+'themes/argon/head.ut',
    web+'q10-feedback.js',*(web+'view/q10/'+name+'.js' for name in ['overview','flow','ppe','about'])}
def files(base):
    return {p.relative_to(base).as_posix() for p in base.rglob('*')}
assert files(root)=={n.replace(abi,new) for n in files(old)}|add
for name in files(old):
    a,b=old/name,root/name.replace(abi,new)
    assert a.lstat().st_mode==b.lstat().st_mode,name
    if a.is_symlink():
        assert os.readlink(a)==os.readlink(b),name
    elif a.is_file() and a.read_bytes()!=b.read_bytes():
        if name.startswith('lib/q10/') and name.endswith('.ko'):continue
        if name in allowed:continue
        before=a.read_bytes().replace(b'nvmex-P20-Lab84',b'nvmex-P20-Lab86')
        if name=='usr/sbin/q10-ports':before=before.replace(b'system_lab Lab85',b'system_lab Lab86')
        if name=='usr/libexec/q10-ppe-control':before=before.replace(b'"$lab" != 84',b'"$lab" != 86')
        assert before==b.read_bytes(),name
watch='usr/sbin/q10-sim-watch'
lines=(root/watch).read_text().splitlines(keepends=True)
assert ''.join(l for l in lines if '/usr/libexec/q10-sim-read' not in l)==(old/watch).read_text()
assert sum('/usr/libexec/q10-sim-read' in l for l in lines)==2
print('PASS unchanged charging, USB role, forwarding and SIM watch decisions')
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
