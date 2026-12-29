"""Keep Lab71 downlink arbitration, including the adjustable grace window."""
from pathlib import Path
import sys
d=Path(sys.argv[1])/'drivers/net/q10ppe'
for n in ['orphan.inc','grace.inc']:
    assert (d/n).read_bytes()==(Path('port/lab71')/n).read_bytes()
assert 'q71_extend(' in (d/'arbitrate.inc').read_text()
f=d/'q10-init.inc'
body=f.read_text().replace('lab=71 not_ready=', 'lab=72 not_ready=')
assert body.count('lab=72 not_ready=')==1 and 'q10_ppe_tcp_grace' in body
f.write_text(body)
