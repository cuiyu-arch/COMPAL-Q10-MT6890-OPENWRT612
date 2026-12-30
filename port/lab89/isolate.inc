/* SPDX-License-Identifier: GPL-2.0-only */
/* PPE1, discard only. qbind_lock serializes key reuse, q28_lock serializes
 * admission of an RX already holding a copy of the hardware entry. No
 * cached tuple is ever used for delivery or to create a connection. */
static atomic64_t q89_stalls, q89_rejects, q89_skip;

static bool q89_owner(u32 k, const struct q51_usb *u)
{
	const struct q28_recent *s = &q28_slots[k];

	return q51_same(k, u) && u->cookie && u->id.proto == IPPROTO_TCP &&
	       (s->channel == 2 || s->channel == 3) &&
	       u->id.rxif == Q19_MODEM_BASE + s->channel;
}

/* Called with qbind_lock. Revalidate both the software and DMA owner.
 * If the cache cannot be synchronized, do not grant software ownership. */
static bool q89_retire(u32 k, struct q51_usb *u)
{
	struct q51_id live;
	struct foe_entry *entry;
	u32 ctl;

	if (!ppe1_foe_base || !READ_ONCE(qactive) || !q10_med_ready() ||
	    !q89_owner(k, u) || u->gone || !test_bit(k, q51_bound) ||
	    q29_keys[k] != u->cookie)
		return false;
	entry = &ppe1_foe_base[k];
	ctl = readl(CAH_CTRL_PPE1);
	if (ctl == ~0U)
		return false;
	dma_rmb();
	if (!q51_id_read(&live, entry) || memcmp(&live, &u->id, sizeof(live)))
		return false;
	entry->ipv4_hnapt.udib1.state = INVALID;
	dma_wmb();
	if (ctl & BIT(0)) {
		writel(ctl | BIT(9), CAH_CTRL_PPE1);
		writel(ctl & ~BIT(9), CAH_CTRL_PPE1);
		ctl = readl(CAH_CTRL_PPE1);
	}
	dma_rmb();
	if (ctl == ~0U || entry->ipv4_hnapt.bfib1.state != INVALID) {
		atomic64_inc(&q89_cache_fault);
		return false;
	}
	__clear_bit(k, q51_bound);
	q29_keys[k] = 0;
	u->gone = u->isolated = true;
	u->until = jiffies + 2 * HZ;
	spin_lock_bh(&q28_lock);
	q28_slots[k].closed = true;
	q28_slots[k].valid = false;
	q28_slots[k].drain_valid = false;
	spin_unlock_bh(&q28_lock);
	return true;
}

/* A watch is attached to the conntrack slot, not to a remote endpoint.
 * Verify the complete original tuple and the WAN reply before eviction. */
static bool q89_tuple(const struct q51_id *id, const struct nf_conn *ct)
{
	const struct nf_conntrack_tuple *o = &ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple;
	const struct nf_conntrack_tuple *r = &ct->tuplehash[IP_CT_DIR_REPLY].tuple;
	int i;

	if (o->dst.protonum != IPPROTO_TCP || r->dst.protonum != IPPROTO_TCP ||
	    o->src.l3num != r->src.l3num ||
	    id->ports != (((u32)ntohs(o->dst.u.all) << 16) | ntohs(o->src.u.all)))
		return false;
	if (id->family == 4)
		return o->src.l3num == NFPROTO_IPV4 &&
		       id->a[0] == ntohl(o->dst.u3.ip) && id->a[1] == ntohl(o->src.u3.ip) &&
		       id->a[0] == ntohl(r->src.u3.ip) && id->wan == ntohl(r->dst.u3.ip) &&
		       id->wan_ports == (((u32)ntohs(r->src.u.all) << 16) | ntohs(r->dst.u.all));
	if (id->family != 6 || o->src.l3num != NFPROTO_IPV6 ||
	    o->src.u.all != r->dst.u.all || o->dst.u.all != r->src.u.all)
		return false;
	for (i = 0; i < 4; ++i)
		if (id->a[i] != ntohl(o->dst.u3.ip6[i]) || id->a[i] != ntohl(r->src.u3.ip6[i]) ||
		    id->a[i+4] != ntohl(o->src.u3.ip6[i]) || id->a[i+4] != ntohl(r->dst.u3.ip6[i]))
			return false;
	return true;
}

static bool q89_stall(u32 k, u32 cookie, u32 progress, const struct nf_conn *ct)
{
	struct q51_usb *u = &q51_usb[k];

	if (cookie != u->cookie || q28_slots[k].channel != q48_wan ||
	    !q89_tuple(&u->id, ct) || READ_ONCE(q31_rx[k]) != progress ||
	    !q89_retire(k, u)) {
		atomic64_inc(&q89_skip);
		return false;
	}
	atomic64_inc(&q89_stalls);
	return true;
}

/* qflow already rejected the packet after finding a conntrack. Only
 * isolate a parsed, matching TCP ACK from a verified owner. A descriptor,
 * identity, peer, or untranslatable tuple failure stays fail-closed. */
static void q89_reject(struct q28_event *rx, const struct foe_entry *snap,
		       const u8 *data)
{
	u32 k = rx->key;
	struct q51_usb *u = &q51_usb[k];
	struct q51_id id;

	if (rx->soft || rx->drop_code || rx->udp || !rx->observed_serial ||
	    (rx->failure != 8 && rx->failure != 6) || rx->tcp == 255 ||
	    rx->reason != HIT_BIND_FORCE_TO_CPU || rx->sp != 10 ||
	    (rx->flags & 0x17) != 0x10 ||
	    rx->family != (rx->v6 ? 6 : 4) ||
	    rx->len != ETH_HLEN + rx->ip_bytes)
		return;
	spin_lock_bh(&qbind_lock);
	if (!q89_owner(k, u) || u->serial != rx->observed_serial ||
	    u->id.family != rx->family || u->path != rx->path ||
	    !q51_wire(u, data, rx->len) || !q51_id_read(&id, snap) ||
	    memcmp(&id, &u->id, sizeof(id)))
		goto skip;
	if (!u->gone) {
		if (!q89_retire(k, u))
			goto skip;
		atomic64_inc(&q89_rejects);
	} else {
		if (!u->isolated || test_bit(k, q51_bound) || q29_keys[k] ||
		    !time_before(jiffies, u->until) || !ppe1_foe_base ||
		    ppe1_foe_base[k].ipv4_hnapt.bfib1.state != INVALID)
			goto skip;
		atomic64_inc(&q89_late);
	}
	rx->serial = u->serial;
	rx->soft = true;
	rx->drop_code = Q89_LOCAL;
	spin_unlock_bh(&qbind_lock);
	return;
skip:
	atomic64_inc(&q89_skip);
	spin_unlock_bh(&qbind_lock);
}
