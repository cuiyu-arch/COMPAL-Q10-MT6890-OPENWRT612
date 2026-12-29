/* A reset can remove conntrack before the closing packet reaches egress.
 * Recheck only our original tuples. Never infer ownership from a port. */
static bool connection_alive(const struct uplink *f)
{
	const struct nf_conntrack_tuple *reply;
	struct nf_conntrack_tuple_hash *h;
	struct nf_conn *ct;
	bool alive;

	h = nf_conntrack_find_get(&init_net, &nf_ct_zone_dflt, &f->original);
	if (!h)
		return false;
	ct = nf_ct_tuplehash_to_ctrack(h);
	reply = &ct->tuplehash[IP_CT_DIR_REPLY].tuple;
	alive = NF_CT_DIRECTION(h) == IP_CT_DIR_ORIGINAL &&
		nf_ct_is_confirmed(ct) && !nf_ct_is_dying(ct) &&
		f->cookie == nf_ct_get_id(ct) &&
		READ_ONCE(ct->proto.tcp.state) == TCP_CONNTRACK_ESTABLISHED &&
		f->snat_addr == reply->dst.u3.ip && f->snat_port == reply->dst.u.tcp.port;
	nf_ct_put(ct);
	return alive;
}

/* Four ways per bucket, with no allocations on egress. Count only new
 * payload above the TCP high-water mark, never holes or retransmissions.
 * A qualified candidate waiting for capacity must keep making progress. */
static struct candidate *admit(struct nf_conn *ct, const struct tcphdr *th,
			       unsigned int len, bool available)
{
	const struct nf_conntrack_tuple *orig = &ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple;
	u32 cookie = nf_ct_get_id(ct), end = ntohl(th->seq) + len;
	struct candidate *bucket = trial.cache[hash_32(cookie, CANDIDATE_BITS)];
	struct candidate *c = NULL, *victim = bucket;
	unsigned long now = jiffies;
	unsigned int i;

	for (i = 0; i < CANDIDATE_WAYS; i++) {
		struct candidate *v = &bucket[i];

		if (v->packets && v->cookie == cookie && nf_ct_tuple_equal(&v->original, orig)) {
			c = v;
			break;
		}
		if (!v->packets || (victim->packets && time_before(v->last, victim->last)))
			victim = v;
	}
	if (!c || time_after_eq(now, (c->ready ? c->last : c->first) + 2 * HZ)) {
		if (c)
			trial.expired++;
		else if (victim->packets)
			trial.evicted++;
		if (!c)
			c = victim;
		*c = (struct candidate) { .original = *orig, .cookie = cookie, .first = now };
		trial.candidates++;
	} else {
		if (!after(end, c->end_seq)) {
			trial.duplicate++;
			return NULL;
		}
		len = min_t(u32, len, end - c->end_seq);
	}
	c->last = now;
	c->end_seq = end;
	if (!c->ready) {
		c->packets++;
		c->payload += len;
		if (c->packets < 4 || c->payload < 4096) {
			trial.probation++;
			return NULL;
		}
		c->qualified_at = now;
		c->ready = true;
		trial.qualified++;
	}
	if (!available) {
		if (!c->waiting)
			trial.full_waits++;
		c->waiting = true;
		trial.full_bypass++;
		return NULL;
	}
	return c;
}

/* NETDEV_EGRESS sees post-SNAT packets, often without skb->_nfct.
 * Recover the original tuple from the exact reverse direction. The
 * caller already checked br-lan, the egress device and TCP framing. */
static struct uplink *pick_flow(const struct iphdr *ip, const struct tcphdr *th,
				unsigned int payload)
{
	struct nf_conntrack_tuple reverse = {};
	struct nf_conntrack_tuple_hash *h;
	struct nf_conn *ct;
	struct uplink *f;
	u32 bucket = hash_key(ip, th) >> 2;
	struct candidate *c;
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
	if (!h) {
		trial.ct_reject++;
		return NULL;
	}
	ct = nf_ct_tuplehash_to_ctrack(h);
	if (NF_CT_DIRECTION(h) != IP_CT_DIR_REPLY || !nf_ct_is_confirmed(ct) ||
	    nf_ct_is_dying(ct) || nfct_help(ct) ||
	    (READ_ONCE(ct->status) & (IPS_HELPER | IPS_EXPECTED | IPS_HW_OFFLOAD)) ||
	    !(READ_ONCE(ct->status) & IPS_ASSURED) || READ_ONCE(ct->mark) ||
	    (READ_ONCE(ct->status) & IPS_NAT_MASK) != IPS_SRC_NAT ||
	    READ_ONCE(ct->proto.tcp.state) != TCP_CONNTRACK_ESTABLISHED) {
		trial.ct_reject++;
		goto out;
	}
	if (trial.owner[bucket]) {
		i = trial.owner[bucket] - 1;
		f = trial.flows[i];
		if (!f->reusable) {
			trial.collisions++;
			goto out;
		}
		if (nf_ct_tuple_equal(&f->original, &ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple) &&
		    f->cookie == nf_ct_get_id(ct) && strcmp(f->disabled, "idle"))
			goto out;
	} else {
		i = find_first_bit(trial.reusable, trial.count);
	}
	c = admit(ct, th, payload, i < MAX_FLOWS);
	if (!c || i >= MAX_FLOWS)
		goto out;
	f = trial.flows[i];
	{
		struct uplink fresh = { .original = ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple };

		if (!translated_flow(&fresh, ip, th, false) || fresh.cookie != nf_ct_get_id(ct)) {
			trial.ct_reject++;
			goto out;
		}
		if (c->waiting)
			trial.max_wait_ms = max_t(u32, trial.max_wait_ms,
				jiffies_to_msecs(jiffies - c->qualified_at));
		if (!f) {
			if (i != trial.count)
				goto out;
			f = kzalloc(sizeof(*f), GFP_ATOMIC | __GFP_NOWARN);
			if (!f) {
				trial.alloc_miss++;
				goto out;
			}
			trial.flows[i] = f;
		}
		c->packets = 0;
		if (i == trial.count) {
			trial.count++;
		} else {
			if (!f->reusable || f->slot)
				goto out;
			if (trial.owner[f->key >> 2] == i + 1)
				trial.owner[f->key >> 2] = 0;
			__clear_bit(i, trial.reusable);
			trial.old_tx += f->submitted;
			trial.old_done += f->reclaimed;
			trial.old_mdma += f->mdma_seen;
			trial.old_bytes += f->hw_bytes;
			trial.old_sw += f->software;
			trial.old_payload += f->software_bytes;
			trial.old_published += f->published;
			trial.old_retired += f->slot_retired;
		}
		fresh.index = i;
		fresh.key = bucket << 2;
		*f = fresh;
		trial.owner[bucket] = i + 1;
		trial.selected++;
	}
	nf_ct_put(ct);
	return f;
out:
	nf_ct_put(ct);
	return NULL;
}
