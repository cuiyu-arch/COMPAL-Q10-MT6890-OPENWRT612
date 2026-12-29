"""Derive Lab84 from the signed Lab83 build tree. Keep power, USB and modem support intact."""
from pathlib import Path
import hashlib, sys
root=Path(sys.argv[1])
base=Path('out/lab83/linux')
assert root.resolve()==Path("out/lab84/linux").resolve()
def patch(filename, digest, before, after):
    orig=(base/filename).read_bytes()
    assert hashlib.sha256(orig).hexdigest()==digest,filename
    assert orig.count(before.encode())==1
    data=orig.replace(before.encode(),after.encode())
    dest=root/filename
    if dest.read_bytes()!=data:
        assert dest.read_bytes()==orig and not dest.samefile(base/filename)
        dest.write_bytes(data)

patch('drivers/net/q10ppe/q10-init.inc','149860acb8e1ac25ab2461f4dac5dd957308563662aa630e9f95b84185da71c6',
      'lab=83 not_ready=', 'lab=84 not_ready=')
for k,fn in [('eccci/hif/q77-rx.inc','rx.inc'),('ccci_util/q77-retrieve.inc','retrieve.inc')]:
    assert (root/'drivers/misc/mediatek'/k).read_bytes()==(Path('port/lab77')/fn).read_bytes()

assert hashlib.sha256((root/'drivers/misc/mediatek/eccci/fsm/mdee_dumper_v5.c').read_bytes()).hexdigest()=='9ba504248e053631809f185de694b166ee46e6522b76c712d337c3836d71b38e'

def install(path, digest, edits):
    original=(base/path).read_bytes()
    assert hashlib.sha256(original).hexdigest()==digest
    source=original.decode()
    for old,new in edits:
        assert source.count(old)==1,(path,old)
        source=source.replace(old,new)
    p=root/path
    if p.read_bytes()!=source.encode():
        assert p.read_bytes()==original and not p.samefile(base/path)
        p.write_text(source)
assert hashlib.sha256((root/'net/netfilter/nft_flow_offload.c').read_bytes()).hexdigest()=='ca9802638334087cd23d8329a5298cdaf5fbad19e4fa80537820ec361bf64638'
# Keep the upload limits and private netlink statistics ABI intact.
account='if (sch->handle == 0x74010000U) {\n\t\t\tif (sch->qstats.backlog > q->q79_wire_limit)'
flags='\tsch->flags &= ~TCQ_F_CAN_BYPASS;'
install('net/sched/sch_cake.c','5a12b25013817ca566a5b21d49e677f9f5afc51b4cf0c972fd4f650907441a69',[
    (account,account.replace('0x74010000U)', '0x74010000U || sch->handle == 0x74020000U)')),
    (flags,'''	/* Smart LAN only. Bound packet bytes separately from skb truesize.
	 * rate_bps is bytes/s. Allow 40 ms with a floor for slow links. */
	if (sch->handle == 0x74020000U && q->rate_bps &&
	    q->tin_mode == CAKE_DIFFSERV_DIFFSERV3)
		q->q79_wire_limit = clamp_t(u64, div_u64(q->rate_bps, 25),
					     16384, 4U << 20);

'''+flags),
    ('#undef PUT_STAT_U32','''	if (sch->handle == 0x74020000U) {
		u64 burst[] = { q->q79_memory_drops, q->q79_wire_drops,
				q->q79_wire_limit, q->buffer_used, q->buffer_max_used };

		if (nla_put(d->skb, 0x1084, sizeof(burst), burst))
			goto nla_put_failure;
	}
#undef PUT_STAT_U32''')])
