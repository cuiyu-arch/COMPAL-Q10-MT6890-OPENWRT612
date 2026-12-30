"""Offline checks on the paired Lab89 test artifacts. No flash or device IO."""
import gzip
import hashlib
import json
import re
import struct
import sys
from pathlib import Path
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

src = Path(__file__).resolve().parent
repo = src.parents[1]
out = repo / 'out/lab89'
sys.path.insert(0, str(repo/'scripts'))
from mtk_boot import audit_boot_data, align
from fdt import read_fdt

if not __debug__:
    raise SystemExit('Run without -O')
def digest(data):
    return hashlib.sha256(data).hexdigest()

kernel = (out/'Image').read_bytes()
probe = json.loads((out/'qemu-placement-test.json').read_bytes())
assert probe['passed'] and digest(kernel) == probe['placement_probe']['original_image_sha256']
assert b'6.12.118-q10-openwrt-nvmex-P20-Lab89 ' in kernel and b'#Lab89 SMP' in kernel
for marker in [b'q10_forward', b'base_ready=%d residual=%u', b'lab=89 not_ready=', b'q10_sim1_eint', b'q10_ppe_uplink_ready', b'isolated_stall=%lld', b'cache_fault=%lld']:
    assert marker in kernel
for profile, folder, pin in [('p20', 'boot', 'boot'), ('p16', 'boot-p16', 'p16boot')]:
    boot = (out/folder/'boot.img').read_bytes()
    assert digest(boot) == (src/(pin+'.sha256')).read_text().strip()
    audit = audit_boot_data(boot, 'boot_a')
    assert audit['root_signature_valid_with_embedded_key'] and audit['image_signature_valid_with_delegated_key']
    size = struct.unpack_from('<I', boot, 8)[0]
    assert gzip.decompress(boot[2048:2048+size]) == kernel
    start = 2048 + align(size, 2048) + 64
    dt = (out/(profile+'-fdt.dtb')).read_bytes()
    assert boot[start:start+len(dt)] == dt
    old = repo/'out/lab86'/(profile+'-fdt.dtb')
    assert read_fdt(dt)[0] == read_fdt(old.read_bytes())[0]
    print('PASS signed boot, kernel, DT', profile, digest(boot))
ubi = (out/'rootfs.ubi').read_bytes()
assert digest(ubi) == (src/'rootfs.sha256').read_text().strip()
assert len(ubi) <= 0x1de00000 and ubi.startswith(b'UBI#')
signed = (out/'Lab89-LuCI.ubi').read_bytes()
assert signed[-72:-68] == b'Q10S' and signed[:-72] == ubi
assert int.from_bytes(signed[-68:-64], 'big') == 20
pub = re.search(r"\$pub='([a-f0-9]{64})'", (src/'image.ps1').read_text())[1]
label = 'COMPAL-Q10/v1/44/mt6890/6.12.118-q10-openwrt-nvmex-P20-Lab89'
msg = f'{label}/P20/{len(ubi)}/{digest(ubi)}'.encode()
Ed25519PublicKey.from_public_bytes(bytes.fromhex(pub)).verify(signed[-64:],msg)
print('PASS Ed25519 rootfs signature',digest(ubi))
inputs = (out/'arm-input.sha256').read_text().splitlines()
for f in [out/'Image',out/'q10-autorate',out/'rootfs.ubi',src/'net-test.sh']:
    assert f'{digest(f.read_bytes())}  {f.name}' in inputs
log = (out/'release.log').read_text(encoding='utf-8', errors='replace')
for event in ('P20 READBACK OK', 'LAB86_REJECTS_LAB89_OK', 'PASS Lab87 rejects Lab89',
              'PASS Lab88 rejects Lab89', 'PASS 25 transitions', digest(ubi), digest(signed),
              'PASS repeated local stalls', 'PASS one silent flow stays local',
              'PASS global timeout, hard and cache fault interlocks',
              'decisions=144 cuts=56 min_kbit=10897 mismatches=0',
              'decisions=144 cuts=4 min_kbit=146182', 'PASS 50000 rate-bound checks'):
    assert event in log, event
assert 'PASS per-peer timestamps' in (out/'auto.log').read_text()
iso = (out/'isolation.log').read_text()
assert '42000 rejects' in iso and 'real drop accounting' in iso
assert 'fault handoff' in (out/'handoff.log').read_text()
for case in ['heavy','paced']:
    for run in range(1,4):
        name = f'arm-{case}-{run}.log'
        net = (out/name).read_text(encoding='utf-8', errors='replace')
        for event in ('PASS Lab89 ARM controller', 'PASS software-only boot', '[OFFLOAD]',
                      'PASS confirmed 4000 kbit seed before load', 'PASS LAB89 ARM'):
            assert event in net, (name,event)
        assert not re.search(r'BUG:|WARNING: CPU:|Oops:|Kernel panic|Assertion .* failed',net)
        a,b = map(int,re.search(r'growth and backoff 4000 -> (\d+) -> (\d+)',net).groups())
        assert a>4000 and 4000<=b<a
        print('PASS',name,4000,a,b)
print('PASS rootfs readback, ABI rejection and ARM network tests')
exe = repo/'out/q10pack/Q10Pack-P20-Lab89.exe'
files = [exe, out/'Lab89-LuCI.ubi', out/'rootfs.ubi', out/'boot/boot.img', out/'boot-p16/boot.img']
(out/'SHA256SUMS').write_bytes(''.join(
    f'{digest(p.read_bytes())}  {p.relative_to(repo).as_posix()}\n' for p in files
).encode())
