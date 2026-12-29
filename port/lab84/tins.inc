/* Called with the root qdisc locked. Smart CAKE only, before GSO split.
 * Never set network-visible DSCP, policy marks or Wi-Fi priorities.
 * Diffserv3 tin_order is Bulk, Best Effort, Voice. Keep arbitrary DSCP
 * from turning a bulk transfer into high priority. */
static bool q83_voice(struct cake_sched_data *q, const struct sk_buff *skb)
{
	struct ipv6hdr ipbuf;
	struct tcphdr tcpbuf;
	struct udphdr udpbuf;
	const struct ipv6hdr *v6;
	const struct tcphdr *th;
	const struct udphdr *uh;
	unsigned int off, hlen, n, elapsed, rate;
	u32 now;
	u8 proto;

	if (skb->len > 256 || skb_is_gso(skb) || skb->encapsulation)
		return false;
	off = skb_network_offset(skb);
	if (off > skb->len)
		return false;
	n = skb->len - off;
	if (skb->protocol == htons(ETH_P_IP)) {
		const struct iphdr *ip = skb_header_pointer(skb, off, sizeof(*ip), &ipbuf);

		if (!ip || ip->version != 4 || ip->ihl < 5 || ip_is_fragment(ip) ||
		    ntohs(ip->tot_len) > n)
			return false;
		n = ntohs(ip->tot_len);
		hlen = ip->ihl * 4;
		proto = ip->protocol;
	} else if (skb->protocol == htons(ETH_P_IPV6)) {
		v6 = skb_header_pointer(skb, off, sizeof(ipbuf), &ipbuf);
		if (!v6 || v6->version != 6 || sizeof(*v6) + ntohs(v6->payload_len) > n)
			return false;
		n = sizeof(*v6) + ntohs(v6->payload_len);
		hlen = sizeof(*v6);
		proto = v6->nexthdr;
	} else {
		return false;
	}
	if (n < hlen)
		return false;
	n -= hlen;
	if (proto == IPPROTO_TCP && n >= sizeof(*th)) {
		th = skb_header_pointer(skb, off + hlen, sizeof(tcpbuf), &tcpbuf);
		return th && th->doff >= 5 && n == __tcp_hdrlen(th) &&
		       th->ack && !th->fin && !th->syn && !th->rst && !th->psh && !th->urg;
	}
	if (proto != IPPROTO_UDP || n < sizeof(*uh) || n > 168)
		return false;
	uh = skb_header_pointer(skb, off + hlen, sizeof(udpbuf), &udpbuf);
	if (!uh || ntohs(uh->len) != n)
		return false;

	/* Only promote a bounded share of small UDP. Excess stays in BE.
	 * Budget in byte-ticks, 8 KiB burst, 1% of rate, 64..2000 kbit/s. */
	now = (u32)jiffies;
	elapsed = min_t(u32, now - q->q83_last, HZ);
	if (elapsed) {
		rate = clamp_t(u64, div_u64(q->rate_bps, 100), 8000, 250000);
		q->q83_credit = min_t(u32, 8192 * HZ, q->q83_credit + elapsed * rate);
		q->q83_last = now;
	}
	if (q->q83_credit < skb->len * HZ)
		return false;
	q->q83_credit -= skb->len * HZ;
	return true;
}
