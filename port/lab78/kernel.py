"""Keep Lab77 board, memory and forwarding code. Update the status ABI only."""
import hashlib,sys
from pathlib import Path
root=Path(sys.argv[1])
assert root.resolve()==Path("out/lab78/linux").resolve()
p=root/'drivers/net/q10ppe/q10-init.inc'
s=p.read_bytes()
base=s.replace(b'lab=78 not_ready=',b'lab=77 not_ready=')
assert hashlib.sha256(base).hexdigest()=='3df4be3be447ae858eed0fdd8ae8a2726d4722d3a3abee519a87143791a26879'
assert base.count(b'lab=77 not_ready=')==1
if s==base:p.write_bytes(s.replace(b'lab=77 not_ready=',b'lab=78 not_ready='))
for k,fn in [('eccci/hif/q77-rx.inc','rx.inc'),('ccci_util/q77-retrieve.inc','retrieve.inc')]:
    assert (root/'drivers/misc/mediatek'/k).read_bytes()==(Path('port/lab77')/fn).read_bytes()
