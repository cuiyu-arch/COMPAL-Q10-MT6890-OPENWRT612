/* SPDX-License-Identifier: GPL-2.0-only */
/* Stage 1: build an INVALID MDMA entry in host RAM only. Match one actual
 * post-NAT TCP segment at DPMAIF before ring reservation. Never publish,
 * take ownership of skb, suppress FW4 or credit these bytes as accelerated. */
static bool q54_probe;
static atomic64_t q54_plan, q54_v4, q54_v6, q54_skip, q54_pressure, q54_txq[4];
struct q54_ticket {
	struct foe_entry foe;
	unsigned long until;
	u32 seq, generation;
	u16 len;
	u8 channel;
};
static struct q54_ticket q54_pending[256];
static DEFINE_SPINLOCK(q54_lock);

static u8 q54_index(u32 seq, u16 port)
{
	return (seq ^ (seq >> 8) ^ port ^ (port >> 8)) & 255;
}

/* The SDK uses MDMA port 10, network type 0 and CCCI data[0] as channel. */
static bool q54_build(struct q54_ticket *p, const struct nf_conntrack_tuple *o,
		      const struct nf_conntrack_tuple *r, u8 channel)
{
	struct _ipv4_hnapt *a = &p->foe.ipv4_hnapt;
	struct _ipv6_5t_route *b = &p->foe.ipv6_5t_route;
	struct _info_blk2 *info;
	u16 minfo = BIT(15) | ((u16)channel << 4);

	if ((channel != 2 && channel != 3) || o->dst.protonum != IPPROTO_TCP ||
	    r->dst.protonum != IPPROTO_TCP || o->src.l3num != r->src.l3num ||
	    o->dst.u.all != r->src.u.all)
		return false;
	memset(p, 0, sizeof(*p));
	p->channel = channel;
	if (o->src.l3num == NFPROTO_IPV4) {
		if (o->dst.u3.ip != r->src.u3.ip) return false;
		a->bfib1.pkt_type = IPV4_HNAPT;
		a->sip = ntohl(o->src.u3.ip);
		a->dip = ntohl(o->dst.u3.ip);
		a->sport = ntohs(o->src.u.all);
		a->dport = ntohs(o->dst.u.all);
		a->new_sip = ntohl(r->dst.u3.ip);
		a->new_dip = a->dip;
		a->new_sport = ntohs(r->dst.u.all);
		a->new_dport = a->dport;
		a->minfo = minfo;
		info = &a->iblk2;
	} else if (o->src.l3num == NFPROTO_IPV6) {
		if (o->src.u.all != r->dst.u.all ||
		    memcmp(o->src.u3.ip6, r->dst.u3.ip6, 16) ||
		    memcmp(o->dst.u3.ip6, r->src.u3.ip6, 16)) return false;
		b->bfib1.pkt_type = IPV6_5T_ROUTE;
		b->ipv6_sip0 = ntohl(o->src.u3.ip6[0]);
		b->ipv6_sip1 = ntohl(o->src.u3.ip6[1]);
		b->ipv6_sip2 = ntohl(o->src.u3.ip6[2]);
		b->ipv6_sip3 = ntohl(o->src.u3.ip6[3]);
		b->ipv6_dip0 = ntohl(o->dst.u3.ip6[0]);
		b->ipv6_dip1 = ntohl(o->dst.u3.ip6[1]);
		b->ipv6_dip2 = ntohl(o->dst.u3.ip6[2]);
		b->ipv6_dip3 = ntohl(o->dst.u3.ip6[3]);
		b->sport = ntohs(o->src.u.all);
		b->dport = ntohs(o->dst.u.all);
		b->minfo = minfo;
		info = &b->iblk2;
	} else return false;
	info->dp = MDMA_PSE_PORT & 7;
	info->dp1 = MDMA_PSE_PORT >> 3;
	return true;
}
static bool q54_matches(const struct q54_ticket *p, const u8 *ip, u32 off,
			u32 len, u32 channel, u32 generation, unsigned long now)
{
	const struct _ipv4_hnapt *a = &p->foe.ipv4_hnapt;
	const struct _ipv6_5t_route *b = &p->foe.ipv6_5t_route;
	const u8 *th;

	if (!p->channel || p->channel != channel || p->generation != generation ||
	    !time_before(now, p->until) || p->len != len ||
	    (off != 20 && off != 40) || len < off + 20)
		return false;
	th = ip + off;
	if (get_unaligned_be32(th + 4) != p->seq || (th[13] & 0x17) != 0x10 ||
	    (th[12] >> 4) < 5 || (th[12] >> 4) * 4 + off >= len) return false;
	if (off == 20)
		return ip[0] == 0x45 && ip[9] == IPPROTO_TCP &&
		       !(get_unaligned_be16(ip + 6) & 0x3fff) &&
		       get_unaligned_be16(ip + 2) == len &&
		       a->bfib1.pkt_type == IPV4_HNAPT &&
		       a->new_sip == get_unaligned_be32(ip + 12) &&
		       a->new_dip == get_unaligned_be32(ip + 16) &&
		       a->new_sport == get_unaligned_be16(th) &&
		       a->new_dport == get_unaligned_be16(th + 2);
	return (ip[0] >> 4) == 6 && ip[6] == IPPROTO_TCP &&
	       get_unaligned_be16(ip + 4) + 40 == len &&
	       b->bfib1.pkt_type == IPV6_5T_ROUTE &&
	       b->ipv6_sip0 == get_unaligned_be32(ip + 8) &&
	       b->ipv6_sip1 == get_unaligned_be32(ip + 12) &&
	       b->ipv6_sip2 == get_unaligned_be32(ip + 16) &&
	       b->ipv6_sip3 == get_unaligned_be32(ip + 20) &&
	       b->ipv6_dip0 == get_unaligned_be32(ip + 24) &&
	       b->ipv6_dip1 == get_unaligned_be32(ip + 28) &&
	       b->ipv6_dip2 == get_unaligned_be32(ip + 32) &&
	       b->ipv6_dip3 == get_unaligned_be32(ip + 36) &&
	       b->sport == get_unaligned_be16(th) && b->dport == get_unaligned_be16(th + 2);
}

static void q54_reset(bool enable)
{
	unsigned long flags;

	spin_lock_irqsave(&q54_lock, flags);
	WRITE_ONCE(q54_probe, enable);
	memset(q54_pending, 0, sizeof(q54_pending));
	spin_unlock_irqrestore(&q54_lock, flags);
}
static void q54_offer(const struct nf_conn *ct, const struct tcphdr *th,
		      const struct sk_buff *skb, unsigned int len)
{
	const struct nf_conntrack_tuple *r = &ct->tuplehash[IP_CT_DIR_REPLY].tuple;
	struct q54_ticket t;
	unsigned long flags;
	u8 idx;

	if (!th || !skb || !th->ack || th->syn || th->fin || th->rst ||
	    len < 1024 || len > 1500 || skb_is_gso(skb) || skb->encapsulation ||
	    !nf_ct_is_confirmed(ct) || !(ct->status & IPS_ASSURED) ||
	    READ_ONCE(ct->proto.tcp.state) != TCP_CONNTRACK_ESTABLISHED ||
	    !q54_build(&t, &ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple, r, q48_wan))
		return;
	t.seq = ntohl(th->seq);
	t.len = len;
	t.until = jiffies + HZ;
	t.generation = q48_generation;
	idx = q54_index(t.seq, ntohs(r->dst.u.all));
	spin_lock_irqsave(&q54_lock, flags);
	if (q54_probe) {
		q54_pending[idx] = t;
		atomic64_inc(&q54_plan);
	}
	spin_unlock_irqrestore(&q54_lock, flags);
}
void q54_dpmaif(const struct sk_buff *skb, u32 channel, u32 queue, bool pressure);
void q54_dpmaif(const struct sk_buff *skb, u32 channel, u32 queue, bool pressure)
{
	const u8 *ip = skb->data;
	struct q54_ticket *p;
	unsigned long flags;
	u32 off;
	u8 idx;

	if (!READ_ONCE(q54_probe) || qpaused() || channel != READ_ONCE(q48_wan) ||
	    queue >= 4 || skb->len < 1024 || skb->len > 1500 ||
	    skb_headlen(skb) < 60 || skb->mark || skb_is_gso(skb)) return;
	off = ip[0] == 0x45 ? 20 : 40;
	idx = q54_index(get_unaligned_be32(ip + off + 4), get_unaligned_be16(ip + off));
	spin_lock_irqsave(&q54_lock, flags);
	p = &q54_pending[idx];
	if (q54_probe && q54_matches(p, ip, off, skb->len, channel,
				     READ_ONCE(q48_generation), jiffies)) {
		p->channel = 0;
		atomic64_inc(off == 20 ? &q54_v4 : &q54_v6);
		atomic64_inc(&q54_txq[queue]);
		if (pressure) atomic64_inc(&q54_pressure);
	} else if (q54_probe) atomic64_inc(&q54_skip);
	spin_unlock_irqrestore(&q54_lock, flags);
}
