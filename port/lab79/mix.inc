/* Under the CAKE lock, after segmentation but before drops. No packet logs.
 * Skip fragments, tunnels and IPv6 extension headers rather than guess. */
static void q79_arrival(struct cake_sched_data *q, const struct sk_buff *skb)
{
	struct ipv6hdr ipbuf;
	struct tcphdr tcpbuf;
	const struct ipv6hdr *v6;
	const struct tcphdr *th;
	unsigned int off = skb_network_offset(skb), hlen, n;
	u8 proto;

	q->q79_in += skb->len;
	if (unlikely(off > skb->len))
		return;
	n = skb->len - off;
	v6 = skb_header_pointer(skb, off, sizeof(ipbuf), &ipbuf);
	if (!v6)
		return;
	if (v6->version == 4) {
		const struct iphdr *ip = (const struct iphdr *)v6;

		if (ip->ihl < 5 || ip_is_fragment(ip))
			return;
		hlen = ip->ihl * 4;
		proto = ip->protocol;
		n = min_t(unsigned int, n, ntohs(ip->tot_len));
	} else if (v6->version == 6) {
		hlen = sizeof(*v6);
		proto = v6->nexthdr;
		n = min_t(unsigned int, n, hlen + ntohs(v6->payload_len));
	} else {
		return;
	}
	if (n < hlen)
		return;
	n -= hlen;
	if (proto == IPPROTO_TCP) {
		th = skb_header_pointer(skb, off + hlen, sizeof(tcpbuf), &tcpbuf);
		if (!th || th->doff < 5 || n < __tcp_hdrlen(th))
			return;
		n -= __tcp_hdrlen(th);
		if (!n && th->ack && !th->syn && !th->fin && !th->rst &&
		    !th->psh && !th->urg) {
			q->q79_ack_pkts++;
			q->q79_ack_bytes += skb->len;
		}
	} else if (proto == IPPROTO_UDP && n >= sizeof(struct udphdr)) {
		n -= sizeof(struct udphdr);
	} else {
		return;
	}
	if (n >= 512)
		q->q79_payload += n;
}
