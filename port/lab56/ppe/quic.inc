/* SPDX-License-Identifier: GPL-2.0-only */
/* A packet shape hint, not an authentication or offload decision. */
static atomic64_t q49_initial, q49_advance, q49_early_bind, q49_blocked;
static atomic64_t q49_up_tcp, q49_up_udp, q49_up_large, q49_up_live;

static bool q49_initial_header(const u8 *h, unsigned int bytes)
{
	/* Server Initial, fixed bit, v1 or v2. Check both CID lengths.
	 * Header protection does not mask the type bits of a long header. */
	u32 ver;
	unsigned int pos;

	if (bytes < 1200 || (h[0] & 0xc0) != 0xc0 || h[5] > 20)
		return false;
	ver = get_unaligned_be32(h + 1);
	pos = 6 + h[5];
	return h[pos] <= 20 &&
	       ((ver == 1 && (h[0] & 0x30) == 0) ||
		(ver == 0x6b3343cf && (h[0] & 0x30) == 0x10));
}

static bool q49_initial_packet(const struct sk_buff *skb, unsigned int off)
{
	struct udphdr tmp;
	const struct udphdr *uh;
	u8 h[27];
	unsigned int n;

	if (off > skb->len || skb_is_gso(skb))
		return false;
	uh = skb_header_pointer(skb, off, sizeof(tmp), &tmp);
	if (!uh || !uh->check || uh->source != htons(443))
		return false;
	n = ntohs(uh->len);
	if (n < sizeof(tmp) + 1200 || n != skb->len - off ||
	    skb_copy_bits(skb, off + sizeof(tmp), h, sizeof(h)))
		return false;
	return q49_initial_header(h, n - sizeof(tmp));
}

/* Called under qbind_lock, only for an eligible, still pending UDP flow.
 * Require a real server Initial followed by a client packet. Shorten the
 * per-flow stream test only. The next packet must pass Linux conntrack's
 * normal validation and ASSURED event path before qflow can bind. */
static void q49_quic(struct q29_slot *s, struct nf_conn *ct, bool up,
		     const struct sk_buff *skb, unsigned int off)
{
	unsigned long status = READ_ONCE(ct->status);
	unsigned long now = jiffies;
	enum ip_conntrack_info info;

	if (!s->udp_grace || s->advanced ||
	    !(status & IPS_SEEN_REPLY) || !(status & IPS_CONFIRMED) ||
	    (status & (IPS_ASSURED | IPS_DYING | IPS_FIXED_TIMEOUT | IPS_NAT_CLASH |
		       IPS_OFFLOAD | IPS_SEQ_ADJUST | IPS_HELPER | IPS_DST_NAT)) ||
	    !nf_ct_zone_equal(ct, &nf_ct_zone_dflt, IP_CT_DIR_ORIGINAL) ||
	    nf_ct_get(skb, &info) != ct ||
	    CTINFO2DIR(info) != (up ? IP_CT_DIR_ORIGINAL : IP_CT_DIR_REPLY))
		return;
	if (!up) {
		if (!s->initial && q49_initial_packet(skb, off)) {
			s->initial = true;
			atomic64_inc(&q49_initial);
		}
		return;
	}
	if (!s->initial || time_after_eq(now, READ_ONCE(ct->proto.udp.stream_ts)))
		return;
	s->advanced = true;
	WRITE_ONCE(ct->proto.udp.stream_ts, now);
	atomic64_inc(&q49_advance);
}
