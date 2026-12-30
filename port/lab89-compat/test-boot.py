"""Replay Lab89D's ARM BusyBox shell on isolated files. No hardware/uci writes."""
from pathlib import Path
import sys
import re
import subprocess
import tempfile

base = Path(__file__).resolve().parents[2]
root = Path(sys.argv[1]) if len(sys.argv)>1 else Path((base / 'out/lab89-compat/last').read_text().strip()) / 'root'
shell = ['qemu-aarch64', '-L', root, root/'bin/busybox', 'sh', '-s']


def run(name, before, *args):
    s = (root / name).read_text()
    s = re.sub(r'/(sys|tmp|var|etc)/', lambda m: str(d) + m[0], s)
    s = s.replace('. /usr/share/libubox/jshn.sh', ':')
    result = subprocess.run(shell + list(args), input=before + '\n' + s, text=True,
                            cwd=d, capture_output=True, timeout=5)
    assert result.returncode == 0, (name, result.stderr, result.stdout)
    return result.stdout


with tempfile.TemporaryDirectory() as temp:
    d = Path(temp)
    p = d / 'sys/bus/i2c/devices/4-005b/q10_power'
    for sub in [p, d/'sys/class/udc/mtu3', d/'etc/config', d/'sys/class/net/br-lan/bridge']:
        sub.mkdir(parents=True)
    (d/'etc/config/q10usb').touch()
    mock = '''
uname(){ echo 6.12.118-q10-openwrt-nvmex-P20-Lab89D; }
uci(){
 case "$1" in
 -q) echo "$test_mode";;
 set) echo "$2" > saved;;
 commit) true;;
 *) exit 90;;
 esac
}
json_load(){ true; }
json_get_var(){ mode=$test_mode; }
test_mode=host
'''
    fake = d / 'q10-usb-config'
    fake.write_text('#!/bin/sh\necho "gadget $1"\n')
    fake.chmod(0o755)
    mock = 'PATH="$PWD:$PATH"\n' + mock
    # Only a ready P16 sink may own this early procd instance.
    assert 'q10-charge-p16' not in (root/'etc/init.d/q10-services').read_text()
    assert (root/'etc/rc.d/S16q10-p16-sink').resolve() == root/'etc/init.d/q10-p16-sink'
    (d/'tmp/q10').mkdir(parents=True, exist_ok=True)
    for profile in ['lab73','lab37','other']:
        for ready in (0, 1):
            (p/'port').write_text(f'profile=p16\ncompat={profile}\nready={ready}\n')
            for mode in ['auto','host','dock','ecm','ncm','rndis','unknown']:
                (d/'tmp/q10/usb-boot').write_text(mode+'\n')
                for fast in [0,1]:
                    script = (root/'etc/init.d/q10-p16-sink').read_text()
                    script = re.sub(r'/(sys|tmp)/',lambda m:str(d)+m[0],script)
                    procd = 'procd_open_instance(){ echo started; }\nprocd_set_param(){ :; }\nprocd_close_instance(){ :; }\n'
                    got = subprocess.run(shell,input=mock+f'test_mode={fast}\n'+procd+script+'\nstart_service\n',text=True,check=True,capture_output=True)
                    allowed=profile=='lab73' and ready and fast and mode in ('auto','rndis','ncm','ecm')
                    assert got.stdout.strip()==('started' if allowed else ''),(profile,mode,ready,fast)
    print('PASS S16 procd isolation, 84 cases')
    for profile in ['lab73', 'lab37']:
        (p/'port').write_text(f'profile=p16\ncompat={profile}\ndata_host=1\nsink_host=1\nready=0\n')
        (p/'data_mode').touch()
        for mode, expected in [('auto',0), ('rndis',1), ('ecm',1), ('ncm',1), ('host',2), ('dock',3)]:
            (d/'tmp/q10/usb-boot').unlink(missing_ok=True)
            (p/'negotiate').write_text('untouched')
            got = run('usr/sbin/q10-usb-up', mock + 'test_mode=' + mode)
            assert (p/'data_mode').read_text().strip() == str(expected)
            assert (got.strip() == 'gadget mtu3') == (mode not in ('host','dock'))
            assert (p/'negotiate').read_text() == 'untouched'
            if profile == 'lab37' or mode in ('host','dock'):
                run('usr/sbin/q10-charge-p16', mock + 'test_mode=' + mode)
                assert (p/'negotiate').read_text() == 'untouched'
        for target in ('host','dock'):
            assert '"ok":true' in run('usr/libexec/rpcd/q10', mock+'test_mode='+target,'call','usb_mode')
            assert (d/'saved').read_text().strip() == 'q10usb.main.mode='+target
            (d/'saved').unlink()
    for sample in ['profile=p16\ndata_host=1\n', 'presence=1\n', 'phase=busy\n', '']:
        (p/'port').write_text(sample)
        assert '"error"' in run('usr/libexec/rpcd/q10', mock+'test_mode=dock','call','usb_mode')
        assert not (d/'saved').exists()
    (p/'port').write_text('profile=p16\ndata_host=1\n')
    (d/'tmp/q10/usb-boot').write_text('dock\n')
    assert 'gadget mtu3' in run('usr/sbin/q10-usb-up', mock+'test_mode=dock')
    assert (d/'tmp/q10/usb-boot').read_text().strip() == 'rndis'
    assert (p/'data_mode').read_text().strip() == '1'
    (p/'data_mode').unlink()
    for sample in ['profile=p16\nphase=p16\n','phase=busy\n','']:
        (p/'port').write_text(sample)
        assert '"error"' in run('usr/libexec/rpcd/q10', mock, 'call', 'usb_mode')
        assert not (d/'saved').exists()
    (p/'port').write_text('profile=p16\nready=1\n')
    (d/'tmp/q10/usb-boot').write_text('host\n')
    assert 'gadget mtu3' in run('usr/sbin/q10-usb-up', mock)
    assert (d/'tmp/q10/usb-boot').read_text().strip() == 'rndis'
    # The real bridge script must require a host marker, USB path, allowed
    # driver and an interface without an existing master.
    for name, driver in [('eth0','r8152'), ('eth1','ax88179_178a'), ('eth2','unknown')]:
        port = d/'sys/class/net'/name
        real = d/'sys/devices/11201000.usb/usb3'/name
        port.mkdir()
        real.mkdir(parents=True)
        (port/'device').symlink_to(real)
        (real/'driver').symlink_to(d/'drivers'/driver)
    (d/'sys/class/net/eth1/master').symlink_to(d/'other')
    net = '''
ip(){ echo "$@"; }
ubus(){ :; }
logger(){ :; }
'''
    assert not run('usr/sbin/q10-host-lan', net)
    (d/'tmp/q10/host-boot').touch()
    assert run('usr/sbin/q10-host-lan', net).splitlines() == [
        'link set dev eth0 up', 'link set dev eth0 master br-lan']
print('PASS ARM BusyBox modes, RPC, P16 negotiation exclusion, old kernel fallback and USB LAN selection')
