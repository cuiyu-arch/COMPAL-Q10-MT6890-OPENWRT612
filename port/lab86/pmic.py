from pathlib import Path
import sys,hashlib
p=Path(sys.argv[1])/'q10_rf_pmic.c'
original=p.read_bytes()
assert hashlib.sha256(original).hexdigest()=='ce55d95eab85220e5efc98e0e2c2f02ca9d6ed9921902e4a538234638d1b0567'
src=original.decode()
for key,extra in [('static DEVICE_ATTR_RO(status);',Path(__file__).with_name('vsim.inc').read_text()+'\n'),('&dev_attr_status.attr,','&dev_attr_sim1.attr,')]:
    assert src.count(key)==1
    src=src.replace(key,extra+key)
p.write_bytes(src.encode())
