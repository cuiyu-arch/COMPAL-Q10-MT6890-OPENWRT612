"""Check the packaged route, permission, and shutdown behavior without powering off."""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

root = Path(sys.argv[1])
rpc = root / 'usr/libexec/rpcd/q10-shutdown'
menu = json.loads((root / 'usr/share/luci/menu.d/luci-app-q10-shutdown.json').read_bytes())
route = menu['admin/system/poweroff']
acl = json.loads((root / 'usr/share/rpcd/acl.d/luci-app-q10-shutdown.json').read_bytes())
assert route['depends']['acl'] == ['luci-app-q10-shutdown']
assert acl[route['depends']['acl'][0]]['write']['ubus'] == {'q10-shutdown': ['poweroff']}
assert 'read' not in acl['luci-app-q10-shutdown']
assert (root / ('www/luci-static/resources/view/' + route['action']['path'] + '.js')).is_file()

with tempfile.TemporaryDirectory() as temp:
    d = Path(temp)
    captured = d / 'actions'
    program = rpc.read_text().replace('. /usr/share/libubox/jshn.sh', r"""
json_init() { :; }
json_add_boolean() { :; }
json_add_string() { result=$2; }
json_dump() { printf '{"ok":false,"error":"%s"}\n' "$result"; }
json_load() { case "$1" in '{"confirm":"poweroff"}'|'{}') return 0;; *) return 1;; esac; }
json_get_var() { [ "$input" = '{"confirm":"poweroff"}' ] && confirmation=poweroff || confirmation=; }
pidof() { test -f ./sysupgrade-running; }
logger() { :; }
sleep() { :; }
mock_poweroff() { echo requested >> ./actions; }
""")
    program = program.replace('/tmp/q10-update', './update').replace('/tmp/sysupgrade.tgz', './sysupgrade.tgz')
    program = program.replace('/sbin/poweroff;', 'mock_poweroff;')
    def call(args, body=''):
        return json.loads(subprocess.check_output(
            ['sh', '-c', program, 'rpc', *args], input=body, text=True, cwd=d, timeout=5))
    assert call(['list']) == {'poweroff': {'confirm': 'String'}}
    assert call(['call', 'poweroff'], '{}\n')['ok'] is False
    (d / 'update/lock').mkdir(parents=True)
    assert call(['call', 'poweroff'], '{"confirm":"poweroff"}\n')['ok'] is False
    (d / 'update/lock').rmdir()
    (d / 'sysupgrade-running').touch()
    assert call(['call', 'poweroff'], '{"confirm":"poweroff"}\n')['ok'] is False
    (d / 'sysupgrade-running').unlink()
    assert not captured.exists()
    assert call(['call', 'poweroff'], '{"confirm":"poweroff"}\n')['ok'] is True
    for _ in range(50):
        if captured.exists() and not (d / 'update/lock').exists():
            break
        time.sleep(0.01)
    assert captured.read_text() == 'requested\n'
    assert not (d / 'update/lock').exists()
print('PASS Lab60 shutdown route, write ACL, confirmation, upgrade exclusion and normal poweroff path')
