from pathlib import Path
import sys
d=Path(sys.argv[1])/'drivers/net/q10ppe'
src=Path(__file__).resolve().parent
def patch(name,*edits):
    s=(src.parent/'lab56/ppe'/name).read_text()
    for a,b in edits:
        assert s.count(a)==1,(name,a)
        s=s.replace(a,b)
    (d/name).write_text(s)
patch('tail.inc',('Q53_RETIRED6, Q55_WIFI_GONE','Q53_RETIRED6, Q55_WIFI_GONE, Q68_ORPHAN'))
patch('usb.inc',('bool gone, handoff;', 'bool gone, handoff, orphan;'),
      ('if (u->path == 2 && !u->handoff &&','if ((u->orphan || (u->path == 2 && !u->handoff)) &&'),
      ('rx->drop_code = u->handoff ?', '''if (u->orphan) {
		rx->serial = u->serial;
		atomic64_inc(&q68_drained);
	}
	rx->drop_code = u->orphan ? Q68_ORPHAN : u->handoff ?'''),
      ('static bool q52_retired_rx(', '#include "orphan.inc"\nstatic bool q52_retired_rx('))
(d/'orphan.inc').write_bytes((src/'orphan.inc').read_bytes())
patch('q10-edma.inc',('if (!rx->soft) atomic64_inc(&qbadout);','q68_isolate4(rx, &snapshot, skb->data);\n\t\tif (!rx->soft) atomic64_inc(&qbadout);'))
patch('q10-init.inc',('seq_printf(s, "lab=56 ','''seq_printf(s, "ct4_retired=%lld ct4_drained=%lld\\n",
		   atomic64_read(&q68_retired), atomic64_read(&q68_drained));
	seq_printf(s, "lab=68 '''))
