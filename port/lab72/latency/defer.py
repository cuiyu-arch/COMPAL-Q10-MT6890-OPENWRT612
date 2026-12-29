"""One outstanding descriptor. Reap before every mutation of any slot."""
from pathlib import Path
import sys
d=Path(sys.argv[1])
p=d/'q10_qdma_flow.c'
src=p.read_text()
def rep(a,b):
    global src
    assert src.count(a)==1,(a,src.count(a))
    src=src.replace(a,b)
rep('MODULE_VERSION("72.3")','MODULE_VERSION("72.4")')
rep('static bool quick_poll = true;', '''static struct timer_list completion_timer;
static bool deferred = true;
module_param(deferred, bool, 0600);
static bool quick_poll;''')
rep('bool quick, favor, profile;', '''bool quick, favor, profile, defer, outstanding, simulate;
	u32 inflight_idx;
	__be32 inflight_seq;
	u64 post_cost, reaped_timer, reaped_next, reaped_stop, lag_max_ns, issued_ns;''')
rep('trial.quick = READ_ONCE(quick_poll);','''trial.defer = READ_ONCE(deferred);
	trial.quick = READ_ONCE(quick_poll);''')
start=src.index('static bool submit_frame(')
mid=src.index('\t/* Fault mode',start)
work=src.index('\tif (trial.quick)',mid)
end=src.index('/* Private entry failure',work)
post=src[start:mid]
post=post.replace(', *anchor = &trial.mem->tx[old]', '').replace('u32 value, cpu =','u32 cpu =').replace('u64 begun = 0, qdone = 0, posted = 0, ready = 0;\n\tint err;', 'u64 begun = 0;').replace('posted = ktime_get_ns();','trial.issued_ns = ktime_get_ns();')
post+='''	trial.inflight_idx = f - trial.flows;
	trial.inflight_seq = th->seq;
	trial.simulate = f == trial.flows && trial.fault_after && f->submitted == trial.fault_after;
	trial.outstanding = true;
	if (trial.defer && !timer_pending(&completion_timer))
		mod_timer(&completion_timer, jiffies + 1);
	if (trial.profile)
		trial.post_cost = ktime_get_ns() - begun;
	if (!trial.defer)
		complete_one();
	return true;
}

'''
check=src[work:end].replace('return true;', 'return;').replace('th);','&saved);').replace('account_mdma(f, length - ETH_HLEN);','account_mdma(f, trial.pending_bytes);').replace('trial.submit_ns += done - begun;', 'trial.submit_ns += trial.post_cost + done - posted;')
complete='''/* Caller holds send_lock. One owner, one staging frame. The current skb
 * is never retained, only its sequence number and an index into trial. */
static void complete_one(void)
{
	unsigned int head = trial.pending_head, next = (head + 1) % TX_SLOTS;
	unsigned int old = (head + TX_SLOTS - 1) % TX_SLOTS;
	struct qdma_desc *anchor = &trial.mem->tx[old];
	struct uplink *f = &trial.flows[trial.inflight_idx];
	struct tcphdr saved = { .seq = trial.inflight_seq };
	u32 value, mdma_before = trial.pending_mdma;
	u64 posted = 0, qdone = 0, ready = 0;
	int err;

	trial.outstanding = false;
	if (trial.profile) {
		posted = ktime_get_ns();
		trial.lag_max_ns = max(trial.lag_max_ns, posted - trial.issued_ns);
	}
	if (trial.simulate) {
		trial.inject_sync = READ_ONCE(test_cache_defer);
		trial.simulated_ms = min(READ_ONCE(test_quiet_ms), 10000U);
		fallback(f, "simulated-timeout-after-submit", &saved);
		return;
	}
'''+check+'''/* No rearming from the timer. If another packet never arrives (FIN,
 * sparse traffic or a stopped client), a pending descriptor is still
 * checked independently. The stop path synchronizes before freeing DMA. */
static void completion_tick(struct timer_list *unused)
{
	spin_lock(&send_lock);
	if (trial.outstanding) {
		trial.reaped_timer++;
		complete_one();
	}
	spin_unlock(&send_lock);
}

static void flush_outstanding(void)
{
	if (trial.outstanding) {
		trial.reaped_stop++;
		complete_one();
	}
}

'''
src=src[:start]+complete+post+src[end:]
rep('''	spin_lock(&send_lock);
	for (i = 0; i < trial.count; i++)''','''	spin_lock(&send_lock);
	if (trial.outstanding) {
		trial.reaped_next++;
		complete_one();
	}
	for (i = 0; i < trial.count; i++)''')
rep('''		if ((!closing && !trial.enabled)''','''		flush_outstanding();
		if ((!closing && !trial.enabled)''')
rep('''	trial.stopped_tx = true;''','''	timer_delete_sync(&completion_timer);
	spin_lock_bh(&send_lock);
	flush_outstanding();
	spin_unlock_bh(&send_lock);
	trial.stopped_tx = true;''')
rep('''				if (trial.enabled)
					fallback(f, "busy-before-retire", NULL);''','''				flush_outstanding();
				if (trial.enabled)
					fallback(f, "busy-before-retire", NULL);''')
rep('''			if (trial.dirty && trial.enabled)''','''			if (trial.dirty)
				flush_outstanding();
			if (trial.dirty && trial.enabled)''')
rep('''	meter_epoch = div_u64''','''	timer_setup(&completion_timer, completion_tick, 0);
	meter_epoch = div_u64''')
rep('''	cancel_work_sync(&retire);''','''	timer_delete_sync(&completion_timer);
	cancel_work_sync(&retire);''')
rep('seq_printf(s, "quick_poll=',r'''seq_printf(s, "deferred=%u outstanding=%u reaped_next=%llu reaped_timer=%llu reaped_stop=%llu lag_max_ns=%llu\n",
		   trial.defer, trial.outstanding, trial.reaped_next, trial.reaped_timer,
		   trial.reaped_stop, trial.lag_max_ns);
	seq_printf(s, "quick_poll=''')
p.write_text(src)
p=d/'replay.py'
p.write_text(p.read_text().replace('#define spin_lock_bh(v)','#define timer_delete_sync(x)\n#define flush_outstanding()\n#define spin_lock_bh(v)'))
