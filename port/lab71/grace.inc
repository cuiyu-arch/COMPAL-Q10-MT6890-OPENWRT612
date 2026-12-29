/* SPDX-License-Identifier: GPL-2.0-only */
/* Caller holds qbind_lock. Only the first real TCP payload after the deadline
 * may extend a waiting slot. Never take a flow back from software. */
static unsigned int q71_grace = 3;
static atomic64_t q71_extended, q71_bound, q71_expired, q71_cancelled;
static atomic64_t q71_tcp_timeout, q71_udp_timeout, q71_generation;
static bool q71_extend(struct q29_slot *s, u32 id, unsigned long now, bool allow,
                       bool udp, const struct tcphdr *th, unsigned int off,
                       unsigned int len, bool established)
{
	unsigned int grace = READ_ONCE(q71_grace);
	unsigned int header;

	if (!allow || !grace || udp || !th || !established ||
	    s->stage != Q29_WAIT || s->cookie != id || s->generation != q48_generation ||
	    s->retried || s->extended || s->large_up >= 4 ||
	    time_before(now, s->expires) || time_after_eq(now, s->expires + 9 * HZ))
		return false;
	if (!th->ack || th->fin || th->rst || th->syn || th->doff < 5 || off >= len)
		return false;
	header = th->doff * 4;
	if (len - off <= header)
		return false;
	s->extended = true;
	s->expires = now + grace * HZ;
	atomic64_inc(&q71_extended);
	return true;
}
