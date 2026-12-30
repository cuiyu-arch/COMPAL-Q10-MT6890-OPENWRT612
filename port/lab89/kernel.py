"""Apply the L89 delta to a freshly prepared L88 kernel, then build normally."""
from pathlib import Path
import sys
src = Path(__file__).parent
p = Path(sys.argv[1])/'drivers/net/q10ppe'
def edit(name, *pairs):
    path=p/name
    s=path.read_text()
    for a,b in pairs:
        assert s.count(a)==1,(name,a,s.count(a))
        s=s.replace(a,b)
    path.write_text(s)
(p/'isolate.inc').write_bytes((src/'isolate.inc').read_bytes())
edit('tail.inc',
    ('Q55_WIFI_GONE, Q68_ORPHAN\n','Q55_WIFI_GONE, Q68_ORPHAN, Q89_LOCAL\n'),
    ('static atomic64_t q55_wifi_late;', 'static atomic64_t q55_wifi_late;\nstatic atomic64_t q89_cache_fault, q89_late;'),
    ('case Q53_RECENT6:', 'case Q89_LOCAL: goto out;\n\tcase Q53_RECENT6:'),
    ('\t\tatomic64_inc(&q30_limit);','\t\tatomic64_inc(&q30_limit);\n\t\t/* A verified TCP tail belongs to one flow. */\n\t\tif (!e->v6 && !e->udp && e->serial) goto out;'))
edit('arbitrate.inc',
    ('static void q31_observe(', 'static bool q89_stall(u32, u32, u32, const struct nf_conn *);\nstatic bool q31_observe('),
    ('w->valid = false;\n\t\treturn;\n\t}\n\tif (!w->valid || w->progress != progress || w->seq', 'w->valid = false;\n\t\treturn false;\n\t}\n\tif (!w->valid || w->progress != progress || w->seq'),
    ('.seq=seq, .ack=ack};\n\t\treturn;', '.seq=seq, .ack=ack};\n\t\treturn false;'),
    ('atomic64_inc(&q31_stalls);\n\t}', 'atomic64_inc(&q31_stalls);\n\t\treturn true;\n\t}\n\treturn false;'),
    ('in->ifindex == READ_ONCE(qif))\n\t\tq31_observe(', 'in->ifindex == READ_ONCE(qif) &&\n\t    q31_observe('),
    ('ppe1_foe_base[s->key].ipv4_hnapt.bfib1.state == BIND);',
     'ppe1_foe_base[s->key].ipv4_hnapt.bfib1.state == BIND) &&\n\t    q89_stall(s->key, id, s->watch.progress, ct))\n\t\tlive = false; /* q29_reserve returns this owner to software below */'))
edit('usb.inc',
    ('bool gone, handoff, orphan;', 'bool gone, handoff, orphan, isolated;'),
    ('#include "orphan.inc"', '#include "orphan.inc"\n#include "isolate.inc"'),
    ('if ((u->orphan || (u->path', 'if ((u->isolated || u->orphan || (u->path'),
    ('if (!time_before(jiffies, u->until) ||', '''if (u->isolated && (!ppe1_foe_base ||
		    ppe1_foe_base[k].ipv4_hnapt.bfib1.state != INVALID)) goto out;
		if (!time_before(jiffies, u->until) ||'''),
    ('rx->drop_code = u->orphan ?', '''if (u->isolated) {
		rx->serial = u->serial;
		atomic64_inc(&q89_late);
	}
	rx->drop_code = u->isolated ? Q89_LOCAL : u->orphan ?'''))
edit('q10-edma.inc',
    ('atomic64_read(&q28_hard) ||', 'atomic64_read(&q89_cache_fault) || atomic64_read(&q28_hard) ||'),
    ('if (!ok && !(rx && rx->soft)) atomic64_inc(&q19_tuple);', '''if (!ok && rx && rx->failure == 4 && !rx->soft)
		rx->failure = 8; /* parsed, conntrack found, rejected before admission */
	if (!ok && !(rx && rx->soft)) atomic64_inc(&q19_tuple);'''),
    ('q73_isolate_tcp(rx, &snapshot, skb->data);', 'q73_isolate_tcp(rx, &snapshot, skb->data);\n\t\tq89_reject(rx, &snapshot, skb->data);'))
edit('q10-init.inc',
    ('lab=88 not_ready=', 'lab=89 not_ready='),
    ('lab=88 attached=', 'lab=89 attached='),
    ('if (atomic64_read(&q28_hard) ||', 'if (atomic64_read(&q89_cache_fault) || atomic64_read(&q28_hard) ||'),
    ('\tseq_printf(s, "flow_stalls=', r'''	seq_printf(s, "isolated_stall=%lld isolated_rx=%lld isolated_late=%lld isolate_skip=%lld cache_fault=%lld\n",
		   atomic64_read(&q89_stalls), atomic64_read(&q89_rejects), atomic64_read(&q89_late),
		   atomic64_read(&q89_skip), atomic64_read(&q89_cache_fault));
	seq_printf(s, "flow_stalls='''))
print('PASS L89 per-flow isolation overlay')
