"""Apply to a separate, generated copy of Lab72.2. Original release stays intact."""
import sys
from pathlib import Path
base=Path(__file__).resolve().parent
p=Path(sys.argv[1])/'q10_qdma_flow.c'
src=p.read_text()
def change(a,b):
    global src
    assert src.count(a)==1,a
    src=src.replace(a,b)
change('MODULE_VERSION("72.2")','MODULE_VERSION("72.3")')
change('#include <net/tcp.h>','#include <net/tcp.h>\n#include <linux/udp.h>')
change('static bool test_cache_defer;',r'''/* Sample these knobs once, before publishing a new session. */
static bool quick_poll = true;
module_param(quick_poll, bool, 0600);
static bool favor_small = true;
module_param(favor_small, bool, 0600);
static bool profile_wait;
module_param(profile_wait, bool, 0600);
static atomic64_t fast_ack, fast_udp, fast_dns, fast_limited;
static atomic_long_t udp_next;
static bool test_cache_defer;''')
change('u64 close_ns, late_us;', '''u64 close_ns, late_us;
	bool quick, favor, profile;
	u64 samples, q_ns, m_ns, submit_ns, q_max_ns, m_max_ns;
	u64 q_short, m_short, q_slow, m_slow, over_10us;''')
change('static bool submit_frame(', (base/'poll.inc').read_text()+'\nstatic bool submit_frame(')
change('u32 gap;\n\tint err;', 'u32 gap;\n\tu64 begun = 0, qdone = 0, posted = 0, ready = 0;\n\tint err;\n\n\tif (trial.profile)\n\t\tbegun = ktime_get_ns();')
change('fe_write(QDMA_TX_CTX, tx_address(next));','''if (trial.profile)
		posted = ktime_get_ns();
	fe_write(QDMA_TX_CTX, tx_address(next));''')
change('''	err = read_poll_timeout_atomic(fe_read, value, value == tx_address(head),
				       1, 200, false, QDMA_TX_DRX);''','''	if (trial.quick)
		err = quick_qdma(tx_address(head));
	else
		err = read_poll_timeout_atomic(fe_read, value, value == tx_address(head),
					       1, 200, false, QDMA_TX_DRX);
	if (trial.profile)
		qdone = ktime_get_ns();''')
change('''	err = read_poll_timeout_atomic(fe_read, value, value != mdma_before,
				       1, 120, false, MDMA_RX_DMA);''','''	if (trial.profile)
		ready = ktime_get_ns();
	if (trial.quick)
		err = quick_mdma(mdma_before, &value);
	else
		err = read_poll_timeout_atomic(fe_read, value, value != mdma_before,
					       1, 120, false, MDMA_RX_DMA);
	if (trial.profile) {
		u64 done = ktime_get_ns(), q = qdone - posted, m = done - ready;

		trial.samples++;
		trial.q_ns += q;
		trial.m_ns += m;
		trial.submit_ns += done - begun;
		trial.q_max_ns = max(q, trial.q_max_ns);
		trial.m_max_ns = max(m, trial.m_max_ns);
		trial.over_10us += q + m > 10000;
	}''')
change('static unsigned int flow_egress(', (base/'small.inc').read_text()+'\nstatic unsigned int flow_egress(')
change('ip->protocol != IPPROTO_TCP || ip->ttl == 255)', '''ip->ttl == 255)
		return NF_ACCEPT;
	if (ip->protocol == IPPROTO_UDP) {
		if (trial.favor && ntohs(ip->tot_len) <= 256)
			prioritize_small(skb, ip, offset, false);
		return NF_ACCEPT;
	}
	if (ip->protocol != IPPROTO_TCP)''')
change('if (length < headers || (!closing && length == headers) ||','''if (trial.favor && !closing && length == headers && th->ack && !th->urg && !th->psh &&
	    (th->dest == htons(443) || th->dest == htons(80)) && length <= skb->len - offset)
		prioritize_small(skb, ip, offset, true);
	if (length < headers || (!closing && length == headers) ||''')
change('trial.automatic = !count;', '''trial.automatic = !count;
	trial.quick = READ_ONCE(quick_poll);
	trial.favor = !count && READ_ONCE(favor_small);
	trial.profile = READ_ONCE(profile_wait);
	atomic64_set(&fast_ack, 0);
	atomic64_set(&fast_udp, 0);
	atomic64_set(&fast_dns, 0);
	atomic64_set(&fast_limited, 0);
	atomic_long_set(&udp_next, jiffies);''')
change('seq_printf(s, "cache_waits=',r'''seq_printf(s, "quick_poll=%u favor_small=%u profile_wait=%u wait_samples=%llu q_ns=%llu m_ns=%llu submit_ns=%llu q_max_ns=%llu m_max_ns=%llu over_10us=%llu\n",
		   trial.quick, trial.favor, trial.profile, trial.samples, trial.q_ns,
		   trial.m_ns, trial.submit_ns, trial.q_max_ns, trial.m_max_ns, trial.over_10us);
	seq_printf(s, "q_short=%llu q_slow=%llu m_short=%llu m_slow=%llu fast_ack=%lld fast_udp=%lld fast_dns=%lld fast_limited=%lld\n",
		   trial.q_short, trial.q_slow, trial.m_short, trial.m_slow, atomic64_read(&fast_ack),
		   atomic64_read(&fast_udp), atomic64_read(&fast_dns), atomic64_read(&fast_limited));
	seq_printf(s, "cache_waits=''')
p.write_text(src)
