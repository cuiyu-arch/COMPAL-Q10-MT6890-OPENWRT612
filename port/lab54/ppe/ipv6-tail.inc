/* SPDX-License-Identifier: GPL-2.0-only */
/* Discard-only classifier after qpeer() has validated both ethernet
 * addresses and the bridge port. No skb delivery, timer renewal, conntrack
 * creation or hardware writes. Lock order follows q30_bind / q32_track. */
static atomic64_t q54_short6;
static bool q53_isolate6(struct q28_event *e, const struct foe_entry *snap,
			 const u8 *data, bool dying, u32 ct_cookie)
{
	const u8 *ip = data + ETH_HLEN;
	struct q51_id live;
	struct q51_usb *saved;
	struct q28_recent *s;
	unsigned int plen, hdr;
	bool retired;
	u32 k = e->key;
	unsigned long now;

	if (k >= FOE_4TB_SIZ - 1 || !e->observed_serial ||
	    e->reason != HIT_BIND_FORCE_TO_CPU || e->sp != 10 ||
	    e->len < ETH_HLEN + 60 || get_unaligned_be16(data + 12) != ETH_P_IPV6 ||
	    ip[0] >> 4 != 6 || ip[6] != IPPROTO_TCP ||
	    (ip[8] >> 5) != 1 || (ip[24] >> 5) != 1)
		return false;
	plen = get_unaligned_be16(ip + 4);
	hdr = (ip[52] >> 4) * 4;
	if (hdr < 20 || hdr > plen || plen + 40 + ETH_HLEN != e->len ||
	    (ip[53] & 0x02) || !(ip[53] & 0x15))
		return false;
	retired = e->state == INVALID || e->state == UNBIND;
	if (!retired && e->state != BIND && e->state != FIN) return false;
	s = &q28_slots[k];
	saved = &q51_usb[k];
	spin_lock_bh(&qbind_lock);
	spin_lock_bh(&q28_lock);
	now = jiffies;
	if (!test_bit(k, q51_bound) || saved->gone || !q51_same(k, saved) ||
	    !s->v6 || s->udp || s->serial != e->observed_serial ||
	    s->path != e->path || (s->channel != 2 && s->channel != 3) ||
	    saved->id.rxif != Q19_MODEM_BASE + s->channel ||
	    q29_keys[k] != s->cookie || (dying && ct_cookie != s->cookie) ||
	    !q51_wire(saved, data, e->len))
		goto out;
	if (!retired && (!q51_id_read(&live, snap) ||
			 memcmp(&live, &saved->id, sizeof(live))))
		goto out;
	if (s->closed) {
		if (!s->drain_valid || !time_before(now, s->drain_until) ||
		    memcmp(s->addr6, ip + 8, 32) ||
		    s->ports != get_unaligned_be32(ip + 40))
			goto out;
		if (s->early6) atomic64_inc(&q54_short6);
		e->drop_code = Q35_DRAIN;
	} else {
		/* Conntrack or FOE can disappear before we observe LAST_ACK.
		 * Only a validated established packet in the last second counts. */
		if (!q28_recent_key(s, e, now)) goto out;
		e->drop_code = Q53_RECENT6;
	}
	if (retired) e->drop_code = Q53_RETIRED6;
	e->serial = s->serial;
	e->channel = s->channel;
	e->family = 6;
	e->v6 = true;
	e->flags = ip[53];
	e->soft = true;
out:
	spin_unlock_bh(&q28_lock);
	spin_unlock_bh(&qbind_lock);
	return e->soft;
}
