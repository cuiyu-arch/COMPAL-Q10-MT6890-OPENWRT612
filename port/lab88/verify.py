"""Offline checks on the paired Lab88 test artifacts. No flash or device IO."""
import gzip
import hashlib
import json
import struct
import sys
from pathlib import Path

src = Path(__file__).resolve().parent
repo = src.parents[1]
out = repo / 'out/lab88'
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
assert b'6.12.118-q10-openwrt-nvmex-P20-Lab88 ' in kernel and b'#Lab88 SMP' in kernel
for marker in [b'q10_forward', b'base_ready=%d residual=%u', b'lab=88 not_ready=', b'q10_sim1_eint', b'q10_ppe_uplink_ready']:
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
    if old.is_file():
        assert read_fdt(dt)[0] == read_fdt(old.read_bytes())[0]
    print('PASS signed boot, kernel, DT', profile, digest(boot))
ubi = (out/'rootfs.ubi').read_bytes()
assert digest(ubi) == (src/'rootfs.sha256').read_text().strip()
assert len(ubi) <= 0x1de00000 and ubi.startswith(b'UBI#')
signed = (out/'Lab88-LuCI.ubi').read_bytes()
assert signed[-72:-68] == b'Q10S' and signed[:-72] == ubi
log = (out/'release.log').read_text(encoding='utf-8', errors='replace')
for event in ('P20 READBACK OK', 'LAB86_REJECTS_LAB88_OK', 'PASS 25 transitions', digest(ubi), digest(signed)):
    assert event in log, event
net = (out/'net-test.log').read_text(encoding='utf-8', errors='replace')
for event in ('PASS Lab88 ARM controller', 'PASS software-only boot', '[OFFLOAD]', 'PASS LAB88 ARM'):
    assert event in net, event
print('PASS rootfs readback, ABI rejection and ARM network tests')
exe = repo/'out/q10pack/Q10Pack-P20-Lab88.exe'
files = [exe, out/'Lab88-LuCI.ubi', out/'rootfs.ubi', out/'boot/boot.img', out/'boot-p16/boot.img']
(out/'SHA256SUMS').write_bytes(''.join(
    f'{digest(p.read_bytes())}  {p.relative_to(repo).as_posix()}\n' for p in files
).encode())
