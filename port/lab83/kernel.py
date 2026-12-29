"""Derive Lab83 from the signed Lab82 build tree. Keep power, USB and modem support intact."""
from pathlib import Path
import hashlib, sys
root=Path(sys.argv[1])
base=Path('out/lab82/linux')
assert root.resolve()==Path("out/lab83/linux").resolve()
def patch(filename, digest, before, after):
    orig=(base/filename).read_bytes()
    assert hashlib.sha256(orig).hexdigest()==digest,filename
    assert orig.count(before.encode())==1
    data=orig.replace(before.encode(),after.encode())
    dest=root/filename
    if dest.read_bytes()!=data:
        assert dest.read_bytes()==orig and not dest.samefile(base/filename)
        dest.write_bytes(data)

patch('drivers/net/q10ppe/q10-init.inc','68b7ab6036a60cb19b4d2e0483a4f7b21fd7618b0ee00e1ca3a37e32464c1c0a',
      'lab=82 not_ready=', 'lab=83 not_ready=')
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
src=Path(__file__).parent
hook='struct nft_flow_offload {'
guard='if (q10_ppe_defer(ct,'
install('net/netfilter/nft_flow_offload.c','ae430174054acf3752423d2af9f4c13854592b28b3b027f7d528363fc1a1aace',[
    (hook,(src/'select.inc').read_text()+'\n'+hook),
    (guard,'if (!q83_admit(pkt, ct))\n\t\tgoto out;\n\t'+guard)])
hook='static struct cake_tin_data *cake_select_tin('
tin='tin = q->tin_index[dscp];'
install('net/sched/sch_cake.c','aa2c6064c6d1a95a7042926809db955a691786c024b0d7cde314de2605bac128',[
    ('u32 q79_wire_limit;', 'u32 q79_wire_limit;\n\tu32 q83_last, q83_credit;'),
    (hook,(src/'tins.inc').read_text()+'\n'+hook),
    (tin,tin+'''
		if ((sch->handle == 0x74010000U || sch->handle == 0x74020000U) &&
		    q->tin_mode == CAKE_DIFFSERV_DIFFSERV3) {
			if (q83_voice(q, skb))
				tin = q->tin_order[2];
			else if (tin != q->tin_order[0])
				tin = q->tin_order[1];
		}'''),
    ('7401: is always besteffort.', '7401: aggregate across all active tins.'),
    ('sch->handle == 0x74010000U && q->tin_cnt == 1','sch->handle == 0x74010000U')])
