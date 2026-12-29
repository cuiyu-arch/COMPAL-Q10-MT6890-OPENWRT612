from pathlib import Path
import sys
# The source tree is copied from the Lab69 release. Keep downlink isolation unchanged.
d=Path(sys.argv[1])/'drivers/net/q10ppe'
assert (d/'orphan.inc').read_bytes()==Path(__file__).with_name('orphan.inc').read_bytes()
f=d/'q10-init.inc'
s=f.read_text().replace('lab=69 not_ready=', 'lab=70 not_ready=')
assert s.count('lab=70 not_ready=')==1
f.write_text(s)
