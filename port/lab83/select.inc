/* The fw4 flow-add expression already arbitrates Q10 PPE and software FT.
 * Gate before either owner is selected. No reserved skb/ct marks or fw4
 * rule handles. Removing either smart root restores normal admission. */
#include <net/netfilter/nf_conntrack_acct.h>
#include <net/sch_generic.h>

static bool q83_root(const struct net_device *dev, u32 handle)
{
	const struct Qdisc *sch = rcu_dereference_bh(dev->qdisc);

	return sch && sch->handle == handle && !strcmp(sch->ops->id, "cake");
}

static bool q83_admit(const struct nft_pktinfo *pkt, const struct nf_conn *ct)
{
	const struct net_device *a = nft_in(pkt), *b = nft_out(pkt);
	const struct nf_conn_acct *acct;
	unsigned int i;

	if (!a || !b)
		return true;
	if (q83_root(a, 0x74010000)) {
		const struct net_device *tmp = a;

		a = b;
		b = tmp;
	} else if (!q83_root(b, 0x74010000)) {
		return true;
	}
	if (!q83_root(a, 0x74020000) || strcmp(a->name, "br-lan") ||
	    (strcmp(b->name, "ccmni2") && strcmp(b->name, "ccmni3")))
		return true;
	if (nf_ct_protonum(ct) != IPPROTO_TCP && nf_ct_protonum(ct) != IPPROTO_UDP)
		return true;
	if (!(READ_ONCE(ct->status) & IPS_SEEN_REPLY))
		return false;
	acct = nf_conn_acct_find(ct);
	if (!acct)
		return false;
	for (i = 0; i < IP_CT_DIR_MAX; i++) {
		const struct nf_conn_counter *cnt = &acct->counter[i];
		u64 bytes = atomic64_read(&cnt->bytes);
		u64 packets;

		if (bytes < 128 * 1024)
			continue;
		packets = atomic64_read(&cnt->packets);
		if (packets && packets <= div_u64(bytes, 768))
			return true;
	}
	return false;
}
