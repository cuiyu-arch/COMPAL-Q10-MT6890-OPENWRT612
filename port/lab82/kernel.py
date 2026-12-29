"""Derive Lab82 from the signed Lab81 build tree. Change only the version label."""
from pathlib import Path
import hashlib, sys
root=Path(sys.argv[1])
base=Path('out/lab81/linux')
assert root.resolve()==Path("out/lab82/linux").resolve()
def patch(filename, digest, before, after):
    orig=(base/filename).read_bytes()
    assert hashlib.sha256(orig).hexdigest()==digest,filename
    assert orig.count(before.encode())==1
    data=orig.replace(before.encode(),after.encode())
    dest=root/filename
    if dest.read_bytes()!=data:
        assert dest.read_bytes()==orig and not dest.samefile(base/filename)
        dest.write_bytes(data)

patch('drivers/net/q10ppe/q10-init.inc','4aa448926c0356111ec0a984acccf0f916e928726914245fb468428c99caa8d7',
      'lab=81 not_ready=', 'lab=82 not_ready=')
for k,fn in [('eccci/hif/q77-rx.inc','rx.inc'),('ccci_util/q77-retrieve.inc','retrieve.inc')]:
    assert (root/'drivers/misc/mediatek'/k).read_bytes()==(Path('port/lab77')/fn).read_bytes()
assert hashlib.sha256((root/'net/sched/sch_cake.c').read_bytes()).hexdigest()=='aa2c6064c6d1a95a7042926809db955a691786c024b0d7cde314de2605bac128'
assert hashlib.sha256((root/'drivers/misc/mediatek/eccci/fsm/mdee_dumper_v5.c').read_bytes()).hexdigest()=='9ba504248e053631809f185de694b166ee46e6522b76c712d337c3836d71b38e'
