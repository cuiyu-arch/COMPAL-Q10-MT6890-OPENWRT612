"""Keep the Lab78 board tree. Instrument only CAKE 7401: for the controller."""
from pathlib import Path
import hashlib, sys
root=Path(sys.argv[1])
assert root.resolve()==Path("out/lab79/linux").resolve()
def patch(filename, digest, changes):
    base=(Path("out/lab78/linux")/filename).read_bytes()
    assert hashlib.sha256(base).hexdigest()==digest,filename
    s=base.decode()
    for a,b in changes:
        assert s.count(a)==1,(filename,a)
        s=s.replace(a,b)
    dest=root/filename
    current=dest.read_bytes()
    if current!=s.encode():
        assert current==base, filename
        dest.write_bytes(s.encode())

patch('drivers/net/q10ppe/q10-init.inc','08a340b74e1907fb752bb014a449d9159353f15f3aaeb6a002827582c5acfd88',
      [('lab=78 not_ready=', 'lab=79 not_ready=')])
for k,fn in [('eccci/hif/q77-rx.inc','rx.inc'),('ccci_util/q77-retrieve.inc','retrieve.inc')]:
    assert (root/'drivers/misc/mediatek'/k).read_bytes()==(Path('port/lab77')/fn).read_bytes()

mix=Path(__file__).with_name("mix.inc").read_text()
patch('net/sched/sch_cake.c','b79402282ab28c8ea0bc70a7d89dbb1c2480148f81ab325a6f8e5b2a89e8fd43',[
    ('#include <net/tcp.h>', '#include <net/tcp.h>\n#include <net/ip.h>\n#include <linux/udp.h>'),
    ('/* resource tracking */','u64 q79_in, q79_payload, q79_ack_bytes, q79_ack_pkts;\n\tu64 q79_memory_drops, q79_wire_drops;\n\tu32 q79_wire_limit;\n\n\t/* resource tracking */'),
    ('static s32 cake_enqueue(',mix+'\nstatic s32 cake_enqueue('),
    ('\t\t\tflow_queue_add(flow, segs);','\t\t\tif (sch->handle == 0x74010000U)\n\t\t\t\tq79_arrival(q, segs);\n\t\t\tflow_queue_add(flow, segs);'),
    ('\t\tflow_queue_add(flow, skb);','\t\tif (sch->handle == 0x74010000U)\n\t\t\tq79_arrival(q, skb);\n\t\tflow_queue_add(flow, skb);'),
    ('\tsch->flags &= ~TCQ_F_CAN_BYPASS;', '''	/* Keep truesize headroom separate from useful data in flight.
	 * Only the expanded smart uplink gets a byte ceiling, equivalent
	 * to 32 ms at the shaper rate, with room for a few packets. */
	q->q79_wire_limit = U32_MAX;
	if (sch->handle == 0x74010000U && q->rate_bps &&
	    q->buffer_config_limit > clamp_t(u64, div_u64(q->rate_bps, 125) * 7,
					     96U << 10, 4U << 20))
		q->q79_wire_limit = clamp_t(u64, div_u64(q->rate_bps, 125) * 4,
					    8192, U32_MAX);

	sch->flags &= ~TCQ_F_CAN_BYPASS;'''),
    ('if (q->buffer_used <= q->buffer_limit)', '''if (q->buffer_used <= q->buffer_limit &&
	    sch->qstats.backlog <= q->q79_wire_limit)'''),
    ('while (q->buffer_used > q->buffer_limit) {', '''while (q->buffer_used > q->buffer_limit ||
	       (sch->q.qlen && sch->qstats.backlog > q->q79_wire_limit)) {
		if (sch->handle == 0x74010000U) {
			if (sch->qstats.backlog > q->q79_wire_limit)
				q->q79_wire_drops++;
			else
				q->q79_memory_drops++;
		}'''),
    ('#undef PUT_STAT_U32','''	/* Private TCA_STATS_APP attribute. 7401: is always besteffort. */
	if (sch->handle == 0x74010000U && q->tin_cnt == 1) {
		u64 mix[] = { q->q79_in, q->q79_payload, q->q79_ack_bytes,
			      q->q79_ack_pkts, q->q79_memory_drops,\n\t\t\t      q->q79_wire_drops, q->q79_wire_limit };

		if (nla_put(d->skb, 0x1079, sizeof(mix), mix))
			goto nla_put_failure;
	}
#undef PUT_STAT_U32''')])
