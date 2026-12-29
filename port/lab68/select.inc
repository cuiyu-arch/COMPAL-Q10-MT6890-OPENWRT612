/* NETDEV_EGRESS sees post-SNAT packets, often without skb->_nfct.
 * Recover the original tuple from the exact reverse direction. The
 * caller already checked br-lan, the egress device and TCP framing. */
static struct uplink *pick_flow(const struct iphdr *ip, const struct tcphdr *th)
{
	struct nf_conntrack_tuple reverse = {};
	struct nf_conntrack_tuple_hash *h;
	struct nf_conn *ct;
	struct uplink *f = NULL;
	unsigned int i;

	if (th->dest != htons(443) || th->urg || ip->ttl < 2)
		return NULL;
	reverse.src.l3num = NFPROTO_IPV4;
	reverse.src.u3.ip = ip->daddr;
	reverse.src.u.tcp.port = th->dest;
	reverse.dst.u3.ip = ip->saddr;
	reverse.dst.u.tcp.port = th->source;
	reverse.dst.protonum = IPPROTO_TCP;
	h = nf_conntrack_find_get(&init_net, &nf_ct_zone_dflt, &reverse);
	if (!h)
		return NULL;
	ct = nf_ct_tuplehash_to_ctrack(h);
	if (NF_CT_DIRECTION(h) != IP_CT_DIR_REPLY || !nf_ct_is_confirmed(ct) ||
	    nf_ct_is_dying(ct) || nfct_help(ct) ||
	    (READ_ONCE(ct->status) & (IPS_HELPER | IPS_EXPECTED | IPS_HW_OFFLOAD)))
		goto out;
	for (i = 0; i < trial.count; i++) {
		struct uplink *old = &trial.flows[i];

		if (nf_ct_tuple_equal(&old->original, &ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple)
		    && old->cookie == nf_ct_get_id(ct) &&
		    !(old->reusable && !strcmp(old->disabled, "idle")))
			goto out;
		if (old->reusable && !f)
			f = old;
	}
	if (!f) {
		if (trial.count == MAX_FLOWS)
			goto out;
		f = &trial.flows[trial.count];
	}
	{
		struct uplink fresh = { .original = ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple };

		if (!translated_flow(&fresh, ip, th, false) || fresh.cookie != nf_ct_get_id(ct))
			goto out;
		if (f == &trial.flows[trial.count])
			trial.count++;
		else {
			trial.old_tx += f->submitted;
			trial.old_done += f->reclaimed;
			trial.old_mdma += f->mdma_seen;
			trial.old_bytes += f->hw_bytes;
			trial.old_sw += f->software;
			trial.old_payload += f->software_bytes;
			trial.old_published += f->published;
			trial.old_retired += f->slot_retired;
		}
		*f = fresh;
		trial.selected++;
	}
	nf_ct_put(ct);
	return f;
out:
	nf_ct_put(ct);
	return NULL;
}
