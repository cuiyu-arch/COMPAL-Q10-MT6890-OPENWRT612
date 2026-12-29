/* Temporary experiment. Only a kernel socket created by the trial is eligible. */
static DEFINE_SPINLOCK(tcp_trial_lock);
static struct {
	struct sock *sk;
	u8 ip_bytes[128] __aligned(4);
	unsigned int length, suppressed, software;
	__be32 seq;
	bool hold;
} tcp_trial;

static unsigned int capture_tcp(void *priv, struct sk_buff *skb,
				const struct nf_hook_state *state)
{
	struct iphdr ip_buf, *ip;
	struct tcphdr th_buf, *th;
	int offset, length, headers;
	__be16 id_buf, *id;
	bool drop = false;

	if (state->sk != READ_ONCE(tcp_trial.sk) || !state->out ||
	    state->out->ifindex != expect.ifindex || skb_is_gso(skb))
		return NF_ACCEPT;
	offset = skb_network_offset(skb);
	ip = skb_header_pointer(skb, offset, sizeof(ip_buf), &ip_buf);
	if (!ip || ip->version != 4 || ip->ihl != 5 || ip_is_fragment(ip) ||
	    ip->protocol != IPPROTO_TCP || ip->saddr != expect.addr || ip->daddr != TEST_DNS)
		return NF_ACCEPT;
	length = ntohs(ip->tot_len);
	th = skb_header_pointer(skb, offset + sizeof(ip_buf), sizeof(th_buf), &th_buf);
	if (!th || th->doff < 5 || !th->ack || th->syn || th->fin || th->rst ||
	    th->source != expect.port || th->dest != TEST_DPORT)
		return NF_ACCEPT;
	headers = sizeof(ip_buf) + th->doff * 4;
	if (length - headers != 2 + sizeof(struct dns_question) ||
	    length > sizeof(tcp_trial.ip_bytes) - ETH_HLEN)
		return NF_ACCEPT;
	id = skb_header_pointer(skb, offset + headers + 2, sizeof(id_buf), &id_buf);
	if (!id || *id != expect.id)
		return NF_ACCEPT;

	spin_lock_bh(&tcp_trial_lock);
	if (!tcp_trial.hold) {
		tcp_trial.software++;
	} else if (tcp_trial.length) {
		if (tcp_trial.seq == th->seq) {
			tcp_trial.suppressed++;
			drop = true;
		}
	} else if (!skb_copy_bits(skb, offset, tcp_trial.ip_bytes, length)) {
		tcp_trial.seq = th->seq;
		smp_store_release(&tcp_trial.length, length);
		drop = true;
	}
	spin_unlock_bh(&tcp_trial_lock);
	if (!drop)
		return NF_ACCEPT;
	consume_skb(skb);
	return NF_STOLEN;
}

static const struct nf_hook_ops tcp_hook = {
	.hook = capture_tcp,
	.pf = NFPROTO_IPV4,
	.hooknum = NF_INET_POST_ROUTING,
	.priority = NF_IP_PRI_LAST,
};

static int queue_dns_query(struct socket *sock)
{
	struct {
		__be16 length;
		struct dns_question dns;
	} __packed query = {
		.length = cpu_to_be16(sizeof(struct dns_question)),
		.dns = {
			.id = expect.id, .flags = cpu_to_be16(0x0100), .qdcount = cpu_to_be16(1),
			.question = { 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1 },
		},
	};
	struct kvec vec = { .iov_base = &query, .iov_len = sizeof(query) };
	struct msghdr msg = { .msg_flags = MSG_NOSIGNAL };

	return kernel_sendmsg(sock, &msg, &vec, 1, sizeof(query));
}

static bool tcp_dns_reply(struct socket *sock, unsigned int timeout_ms)
{
	struct msghdr msg = {};
	__be16 prefix[3] = {};
	struct kvec vec = { .iov_base = prefix, .iov_len = sizeof(prefix) };

	WRITE_ONCE(sock->sk->sk_rcvtimeo, msecs_to_jiffies(timeout_ms));
	return kernel_recvmsg(sock, &msg, &vec, 1, sizeof(prefix), MSG_WAITALL) == sizeof(prefix) &&
	       ntohs(prefix[0]) >= 12 && prefix[1] == expect.id && (ntohs(prefix[2]) & BIT(15));
}

static int make_tcp_frame(u8 *frame)
{
	struct ethhdr eth = { .h_proto = cpu_to_be16(ETH_P_IP) };
	struct iphdr *ip = (struct iphdr *)tcp_trial.ip_bytes;
	struct tcphdr *th = (struct tcphdr *)(ip + 1);
	unsigned int size = smp_load_acquire(&tcp_trial.length);

	if (!size)
		return 0;
	memcpy(eth.h_dest, dmac, ETH_ALEN);
	memcpy(eth.h_source, smac, ETH_ALEN);
	ip->check = 0;
	ip->check = ip_fast_csum(ip, 5);
	th->check = 0;
	th->check = tcp_v4_check(size - sizeof(*ip), ip->saddr, ip->daddr,
				 csum_partial(th, size - sizeof(*ip), 0));
	memcpy(frame, &eth, sizeof(eth));
	memcpy(frame + sizeof(eth), ip, size);
	return sizeof(eth) + size;
}
