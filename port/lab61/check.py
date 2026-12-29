import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

root = Path(sys.argv[1])
rpc = root / 'usr/libexec/rpcd/q10-uplink-probe'
acl = json.loads((root / 'usr/share/rpcd/acl.d/luci-app-q10-uplink.json').read_bytes())
assert acl['luci-app-q10-uplink']['write']['ubus'] == {'q10-uplink-probe': ['start']}
assert acl['luci-app-q10-uplink']['read']['ubus'] == {'q10-uplink-probe': ['result']}

with tempfile.TemporaryDirectory() as temp:
    d = Path(temp)

    def call(*args):
        return subprocess.check_output(
            ['sh', '-c', program, 'rpc', *args], text=True, cwd=d, timeout=5)

    program = rpc.read_text().replace('. /usr/share/libubox/jshn.sh', r"""
json_init() { :; }
json_add_boolean() { printf '%s\n' "$2"; }
json_add_string() { :; }
json_dump() { :; }
sleep() {
    ticks=$((ticks+1))
    printf 'up_probe=1 up_plan=%d up_match4=%d up_match6=0\n' "$((10+ticks))" "$((5+ticks))" > ./status
}
""").replace('dir=/var/run/q10-uplink', 'dir=./probe')
    program = program.replace('/proc/q10_ppe_status', './status').replace('/proc/q10_ppe_up_probe', './switch')
    program = program.replace('/usr/sbin/q10-diag ppe', 'true')
    switch = d / 'switch'
    state = d / 'status'
    result = d / 'probe/latest'
    switch.write_text('1')
    state.write_text('up_probe=1 up_plan=10 up_match4=5\n')
    assert json.loads(call('list')) == {'start': {}, 'result': {}}
    assert call('call', 'start').strip() == '0'
    assert not result.exists()
    state.write_text('up_probe=0 up_plan=10 up_match4=5 up_match6=0\n')
    assert call('call', 'start').strip() == '1'
    for _ in range(50):
        if result.exists() and result.read_text().startswith('state finished'):
            break
        time.sleep(0.01)
    assert switch.read_text() == '0'
    report = result.read_text()
    assert 'seconds 60\ncompleted 1\n' in report
    assert 'delta\nup_plan 12\nup_match4 12\nup_match6 0\n' in report

print('PASS uplink permissions, existing probe protection, report delta, and automatic disable')
