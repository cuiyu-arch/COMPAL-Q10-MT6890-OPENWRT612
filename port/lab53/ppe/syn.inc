/* SPDX-License-Identifier: GPL-2.0-only */
/* Passive timing after the FORWARD filter. Only the CT id and start ticks
 * are retained. A collision never replaces a pending measurement. */
#include <linux/netfilter_ipv4.h>
struct q49_syn {
	unsigned long start;
	u32 id;
	bool pending, retry;
};
static struct q49_syn q49_syns[1024];
static DEFINE_SPINLOCK(q49_syn_lock);
static atomic64_t q49_requests, q49_repeats, q49_matched, q49_slow;
static atomic64_t q49_slow_retry, q49_collision, q49_ms;
static bool q49_syn_on;

static void q49_pair(struct q49_syn *s, u32 id, bool reply, unsigned long now)
{
	if (s->pending && time_after_eq(now, s->start + 30 * HZ))
		s->pending = false;
	if (s->pending && s->id != id) {
		if (!reply)
			atomic64_inc(&q49_collision);
		return;
	}
	if (reply) {
		unsigned long elapsed;
		if (!s->pending)
			return;
		elapsed = now - s->start;
		s->pending = false;
		atomic64_inc(&q49_matched);
		atomic64_add(jiffies_to_msecs(elapsed), &q49_ms);
		if (elapsed >= HZ) {
			atomic64_inc(&q49_slow);
			if (s->retry)
				atomic64_inc(&q49_slow_retry);
		}
	} else if (s->pending) {
		s->retry = true;
		atomic64_inc(&q49_repeats);
	} else {
		*s = (struct q49_syn){ .id = id, .start = now, .pending = true };
		atomic64_inc(&q49_requests);
	}
}

static unsigned int q49_forward(void *priv, struct sk_buff *skb,
				const struct nf_hook_state *st)
{
	struct tcphdr tmp;
	const struct tcphdr *th;
	const struct net_device *cell;
	enum ip_conntrack_info info;
	const struct nf_conn *ct;
	unsigned int off;
	u32 id;
	bool reply;

	if (st->pf == NFPROTO_IPV4) {
		if (ip_hdr(skb)->protocol != IPPROTO_TCP || ip_is_fragment(ip_hdr(skb)))
			return NF_ACCEPT;
		off = skb_network_offset(skb) + ip_hdrlen(skb);
	} else {
		if (ipv6_hdr(skb)->nexthdr != IPPROTO_TCP)
			return NF_ACCEPT;
		off = skb_network_offset(skb) + sizeof(struct ipv6hdr);
	}
	th = skb_header_pointer(skb, off, sizeof(tmp), &tmp);
	if (!th || !th->syn || th->rst || th->fin || !st->in || !st->out)
		return NF_ACCEPT;
	reply = th->ack;
	cell = reply ? st->in : st->out;
	if ((reply ? st->out : st->in)->ifindex != READ_ONCE(qif) ||
	    (strcmp(cell->name, "ccmni2") && strcmp(cell->name, "ccmni3")))
		return NF_ACCEPT;
	ct = nf_ct_get(skb, &info);
	if (!ct || CTINFO2DIR(info) != (reply ? IP_CT_DIR_REPLY : IP_CT_DIR_ORIGINAL) ||
	    ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple.dst.protonum != IPPROTO_TCP)
		return NF_ACCEPT;
	id = nf_ct_get_id(ct);
	spin_lock_bh(&q49_syn_lock);
	q49_pair(&q49_syns[id & 1023], id, reply, jiffies);
	spin_unlock_bh(&q49_syn_lock);
	return NF_ACCEPT;
}

static const struct nf_hook_ops q49_syn_hooks[] = {
	{ .hook = q49_forward, .pf = NFPROTO_IPV4, .hooknum = NF_INET_FORWARD,
	  .priority = NF_IP_PRI_LAST - 1 },
	{ .hook = q49_forward, .pf = NFPROTO_IPV6, .hooknum = NF_INET_FORWARD,
	  .priority = NF_IP_PRI_LAST - 1 },
};
