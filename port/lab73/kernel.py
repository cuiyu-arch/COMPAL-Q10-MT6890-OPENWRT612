"""Keep Lab71 downlink arbitration, including the adjustable grace window."""
from pathlib import Path
import sys
d=Path(sys.argv[1])/'drivers/net/q10ppe'
for n in ['grace.inc']:
    assert (d/n).read_bytes()==(Path('port/lab71')/n).read_bytes()
assert 'q71_extend(' in (d/'arbitrate.inc').read_text()
f=d/'q10-init.inc'
body=f.read_text().replace('lab=72 not_ready=', 'lab=73 not_ready=')
assert body.count('lab=73 not_ready=')==1 and 'q10_ppe_tcp_grace' in body
f.write_text(body)

new=Path(__file__).with_name('orphan.inc').read_bytes()
assert (d/'orphan.inc').read_bytes() in (new,Path('port/lab71/orphan.inc').read_bytes())
(d/'orphan.inc').write_bytes(new)
def edit(file,a,b):
    f=d/file
    s=f.read_text()
    if b not in s:
        assert s.count(a)==1
        f.write_text(s.replace(a,b))
edit('usb.inc','atomic64_inc(&q68_drained);','atomic64_inc(u->id.family == 6 ? &q73_drained6 : &q68_drained);')
edit('q10-edma.inc','q68_isolate4(rx,','q73_isolate_tcp(rx,')
line='atomic64_read(&q68_retired), atomic64_read(&q68_drained));'
edit('q10-init.inc',line,line+'\n\tseq_printf(s, "ct6_retired=%lld ct6_drained=%lld\\n",\n\t\t   atomic64_read(&q73_retired6), atomic64_read(&q73_drained6));')
