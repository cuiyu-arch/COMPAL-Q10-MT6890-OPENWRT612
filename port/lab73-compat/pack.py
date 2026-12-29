"""Build both direct boots from one Lab73 Image and verify their signed DTs."""
import gzip
import hashlib
from pathlib import Path
import struct
import subprocess
import sys

src = Path(__file__).resolve().parent
root = src.parents[1]
out = root / 'out/lab73-compat'
sys.path.insert(0, str(root / 'scripts'))
from fdt import read_fdt
from mtk_boot import audit_boot_data, align

assert __debug__
if sys.argv[1:] not in ([], ['--verify-only']):
    raise SystemExit('usage: pack.py [--verify-only]')
verify = bool(sys.argv[1:])
pins = {}
web = (out / 'Lab73-USB-LuCI.ubi').read_bytes()
raw = web[:-72]
assert web[-72:-68] == b'Q10S' and raw.startswith(b'UBI#') and len(raw) % 262144 == 0
assert hashlib.sha256(web).hexdigest() + '  ' in (out / 'root.log').read_text(encoding='utf8')
if verify:
    assert (out / 'rootfs.ubi').read_bytes() == raw
else:
    (out / 'rootfs.ubi').write_bytes(raw)
pins['rootfs-usb.ubi'] = hashlib.sha256(raw).hexdigest()
image = (out / 'Image').read_bytes()
assert all(x in image for x in (b'P20-Lab73 ', b'Lab73 P16 external USB host', b'data_host=1', b'sink_host=1', b'ct6_retired='))
assert (out / 'config').read_bytes() == (root / 'out/lab73/config').read_bytes()
base = (root / 'out/lab59/p16-fdt.dtb').read_bytes()
charger = '/i2c@11c44000/charger@5b'
orig = b'compal,q10-rt9467-p16legacy'
assert base.count(orig) == 1
for tag, asset, match in [('lab73', 'boot-p16-usb.img', orig),
                          ('lab37', 'boot-p16-lab37.img', b'compal,q10-rt9467-p16-lab37')]:
    dt = base.replace(orig, match)
    tree = read_fdt(dt)[0]
    assert tree[charger]['compatible'] == match + b'\0' and match in image
    assert 'usb-role-switch' in tree['/usb@11201000']
    assert 'usb-drvbus-gpios' not in tree[charger]
    f = out / (tag + '.dtb')
    dest = out / ('boot-' + tag)
    # Re-signing produces new PSS salts. Verify the actual release bytes in place.
    if verify:
        assert f.read_bytes() == dt
    else:
        f.write_bytes(dt)
        with (out / (tag + '-pack.log')).open('wb') as log:
            subprocess.run([sys.executable, 'scripts/pack_p12_boot.py', '--dtb', f,
                            '--output-dir', dest, '--candidate-name', 'boot.img', '--kernel-dir', out,
                            '--nfi-status', 'okay'], cwd=root, check=True, stdout=log)
    b = (dest / 'boot.img').read_bytes()
    report = audit_boot_data(b, asset)
    assert report['root_signature_valid_with_embedded_key'] and report['image_signature_valid_with_delegated_key']
    size = struct.unpack_from('<I', b, 8)[0]
    assert gzip.decompress(b[2048:2048+size]) == image
    offset = 2048 + align(size, 2048) + 64
    assert b[offset:offset+len(dt)] == dt
    pins[asset] = hashlib.sha256(b).hexdigest()

assert len(set(pins.values())) == 3
for name, digest in pins.items():
    path = src / (name + '.sha256')
    if (verify or path.exists()) and path.read_text().strip() != digest:
        raise SystemExit('Existing pin mismatch: ' + name)
    print(name, digest)
if not verify:
    for name, digest in pins.items():
        (src / (name + '.sha256')).write_bytes((digest + '\n').encode('ascii'))
