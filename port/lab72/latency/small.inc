/* Local pfifo_fast band only. Never rewrite DSCP, marks, queue mappings or
 * offload a UDP datagram. A shared, bounded budget protects ordinary flows.
 * Called outside send_lock: small packets do not wait for the TX ring. */
static bool reserve_udp(void)
{
	unsigned long now = jiffies, old = atomic_long_read(&udp_next);
	unsigned long step = max_t(unsigned long, 1, DIV_ROUND_UP(HZ, 250));
	unsigned long base = time_before(old, now) ? now : old;

	if (time_after(base, now + 7 * step) ||
	    atomic_long_cmpxchg(&udp_next, old, base + step) != old) {
		atomic64_inc(&fast_limited);
		return false;
	}
	return true;
}

static void prioritize_small(struct sk_buff *skb, const struct iphdr *ip,
			     int offset, bool ack)
{
	const struct Qdisc *q;
	struct net_device *in;
	bool dns = false;

	if (!READ_ONCE(trial.enabled) || skb->priority || (ip->tos & 0xfc) ||
	    !q10_ppe_uplink_ready(trial.channel))
		return;
	in = dev_get_by_index_rcu(&init_net, skb->skb_iif);
	if (!in || (in != trial.lan && netdev_master_upper_dev_get_rcu(in) != trial.lan))
		return;
	q = rcu_dereference(trial.wan->qdisc);
	if (!q || !q->ops || strcmp(q->ops->id, "pfifo_fast") ||
	    rcu_access_pointer(trial.wan->tcx_egress))
		return;
	if (!ack) {
		struct udphdr hd, *u;
		unsigned int len = ntohs(ip->tot_len);

		if (len < sizeof(*ip) + sizeof(hd) + 1 || len > skb->len - offset)
			return;
		u = skb_header_pointer(skb, offset + sizeof(*ip), sizeof(hd), &hd);
		if (!u || ntohs(u->len) != len - sizeof(*ip) ||
		    u->dest == htons(443) || u->dest == htons(123) ||
		    !u->source || !u->dest)
			return;
		dns = u->dest == htons(53);
		if (!dns) {
			struct nf_conntrack_tuple reverse = {};
			struct nf_conntrack_tuple_hash *h;
			struct nf_conn *ct;
			bool ok;

			/* Require a real reply on this exact translated tuple. */
			reverse.src.l3num = NFPROTO_IPV4;
			reverse.src.u3.ip = ip->daddr;
			reverse.dst.u3.ip = ip->saddr;
			reverse.src.u.udp.port = u->dest;
			reverse.dst.u.udp.port = u->source;
			reverse.dst.protonum = IPPROTO_UDP;
			h = nf_conntrack_find_get(&init_net, &nf_ct_zone_dflt, &reverse);
			if (!h)
				return;
			ct = nf_ct_tuplehash_to_ctrack(h);
			ok = NF_CT_DIRECTION(h) == IP_CT_DIR_REPLY && nf_ct_is_confirmed(ct) &&
			     !nf_ct_is_dying(ct) && !nfct_help(ct) && !READ_ONCE(ct->mark) &&
			     (READ_ONCE(ct->status) & (IPS_SEEN_REPLY | IPS_NAT_MASK |
				 IPS_HELPER | IPS_EXPECTED)) == (IPS_SEEN_REPLY | IPS_SRC_NAT);
			nf_ct_put(ct);
			if (!ok)
				return;
		}
		if (!reserve_udp())
			return;
	}
	skb->priority = 6;
	if (ack)
		atomic64_inc(&fast_ack);
	else if (dns)
		atomic64_inc(&fast_dns);
	else
		atomic64_inc(&fast_udp);
}
