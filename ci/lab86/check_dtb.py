"""Check every public DT property and reservation against Lab86, ignoring layout/padding."""
from pathlib import Path
import hashlib
import json
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'scripts'))
from fdt import read_fdt

expected = {
    'p20': '4b6edf957725ecf624958e7375673c70b7ddba18a09c46c00ef05b8b877d579c',
    'p16': '7e31087bf44e24bb9327ac14beed27a50c1a458f0551ddfaac8ecb0b07aebfd3',
}
for profile, digest in expected.items():
    path = Path(sys.argv[1]) / f'mt6890-q10-lab86-{profile}.dtb'
    tree, info = read_fdt(path.read_bytes())
    data = json.dumps([tree, info['reservations'], info['boot_cpu']],
                      sort_keys=True, default=bytes.hex, separators=(',', ':'))
    if hashlib.sha256(data.encode()).hexdigest() != digest:
        raise SystemExit(f'Unexpected Lab86 device tree content for {profile}')
    print(f'PASS {profile} device tree, {len(tree)} nodes')
