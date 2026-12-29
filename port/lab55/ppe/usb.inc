/* SPDX-License-Identifier: GPL-2.0-only */
/* PPE1 only. Never use a cached peer for forwarding. qbind_lock serializes
 * publication, retirement and key reuse. Retain a short drop-only record
 * for descriptors already on the ring at unplug or FW4 handoff. */
struct q51_id {
	u32 a[8], ports, wan, wan_ports;
	u8 proto, family, rxif;
};
struct q51_usb {
	struct q51_id id;
	u32 serial, cookie, path;
	unsigned long until;
	u8 mac[ETH_ALEN];
	bool gone, handoff;
};
static struct q51_usb q51_usb[FOE_4TB_SIZ];
static DECLARE_BITMAP(q51_bound, FOE_4TB_SIZ);
static atomic64_t q51_unplug, q51_retired, q51_changed;
static atomic64_t q52_freed, q52_skip, q52_untracked;

static bool q51_id_read(struct q51_id *id, const struct foe_entry *entry)
{
	const struct _ipv4_hnapt *f = &entry->ipv4_hnapt;
	const struct _ipv6_5t_route *v = &entry->ipv6_5t_route;

	memset(id, 0, sizeof(*id));
	if (f->bfib1.state != BIND && f->bfib1.state != FIN) return false;
	id->proto = f->bfib1.udp ? IPPROTO_UDP : IPPROTO_TCP;
	if (f->bfib1.pkt_type == IPV6_5T_ROUTE && v->act_dp == 1) {
		id->family = 6;
		id->rxif = v->rxif_idx;
		id->a[0] = v->ipv6_sip0; id->a[1] = v->ipv6_sip1;
		id->a[2] = v->ipv6_sip2; id->a[3] = v->ipv6_sip3;
		id->a[4] = v->ipv6_dip0; id->a[5] = v->ipv6_dip1;
		id->a[6] = v->ipv6_dip2; id->a[7] = v->ipv6_dip3;
		id->ports = ((u32)v->sport << 16) | v->dport;
	} else if (f->bfib1.pkt_type == IPV4_HNAPT && f->act_dp == 1 &&
		   f->sip == f->new_sip && f->sport == f->new_sport) {
		id->family = 4;
		id->rxif = f->rxif_idx;
		id->a[0] = f->new_sip; id->a[1] = f->new_dip;
		id->ports = ((u32)f->new_sport << 16) | f->new_dport;
		id->wan = f->dip;
		id->wan_ports = ((u32)f->sport << 16) | f->dport;
	} else return false;
	return id->rxif >= 40 && id->rxif < 48;
}

static void q52_track_path(u32 k, const u8 *mac)
{
	struct q51_usb *u = &q51_usb[k];

	if (!q51_id_read(&u->id, &ppe1_foe_base[k])) {
		atomic64_inc(&q52_untracked);
		return;
	}
	u->path = q28_slots[k].path;
	u->cookie = q28_slots[k].cookie;
	u->serial = q28_slots[k].serial;
	ether_addr_copy(u->mac, mac);
	__set_bit(k, q51_bound);
}

static bool q51_same(u32 k, const struct q51_usb *u)
{
	const struct q28_recent *s = &q28_slots[k];

	return u->serial && s->owner && s->key == k && s->path == u->path && u->path >= 1 && u->path <= 3 &&
	       s->serial == u->serial && s->cookie == u->cookie &&
	       s->v6 == (u->id.family == 6) && s->udp == (u->id.proto == IPPROTO_UDP);
}

/* Station events are serialized with the final admission check. A stale
 * FDB or neighbour cannot re-bind a disconnected destination. */
static atomic64_t q55_left, q55_retired, q55_skip, q55_blocked;
static struct q55_station {
	u8 addr[ETH_ALEN];
	unsigned long until;
} q55_gone[64];
static unsigned int q55_next;

static bool q55_offline(const u8 *mac)
{
	unsigned int i;

	for (i = 0; i < 64; i++)
		if (ether_addr_equal(q55_gone[i].addr, mac) &&
		    time_before(jiffies, q55_gone[i].until))
			return true;
	return false;
}

static void q55_retire(bool handoff, const u8 *mac)
{
	unsigned long k;
	bool flush = false;

	spin_lock_bh(&qbind_lock);
	if (mac) {
		unsigned int i;
		for (i = 0; i < 64; i++)
			if (ether_addr_equal(q55_gone[i].addr, mac)) break;
		if (i == 64) i = q55_next++ % 64;
		ether_addr_copy(q55_gone[i].addr, mac);
		q55_gone[i].until = jiffies + 60 * HZ;
		atomic64_inc(&q55_left);
	} else if (!handoff) atomic64_inc(&q51_unplug);
	if (!READ_ONCE(qactive) || !q10_med_ready() || !ppe1_foe_base) {
		spin_unlock_bh(&qbind_lock);
		return;
	}
	for_each_set_bit(k, q51_bound, FOE_4TB_SIZ) {
		struct q51_usb *u = &q51_usb[k];
		struct foe_entry *entry = &ppe1_foe_base[k];
		struct q51_id live;

		if (mac) {
			if (u->path != 2 || !ether_addr_equal(mac, u->mac)) continue;
		} else if (!handoff && u->path != 1) continue;
		__clear_bit(k, q51_bound);
		if (!q51_same(k, u) || q29_keys[k] != u->cookie ||
		    !q51_id_read(&live, entry) || memcmp(&live, &u->id, sizeof(live))) {
			atomic64_inc(mac ? &q55_skip : handoff ? &q52_skip : &q51_changed);
			continue;
		}
		/* Follow SDK unbind semantics. Do not zero a DMA entry or
		 * touch PPE0 or a key whose owner or translation has changed. */
		entry->ipv4_hnapt.udib1.state = INVALID;
		q29_keys[k] = 0;
		u->gone = true;
		u->handoff = handoff;
		u->until = jiffies + 2 * HZ;
		flush = true;
		atomic64_inc(mac ? &q55_retired : handoff ? &q52_freed : &q51_retired);
	}
	if (flush) {
		u32 ctl;

		dma_wmb();
		ctl = readl(CAH_CTRL_PPE1);
		if (ctl != ~0U && (ctl & BIT(0))) {
			writel(ctl | BIT(9), CAH_CTRL_PPE1);
			writel(ctl & ~BIT(9), CAH_CTRL_PPE1);
			readl(CAH_CTRL_PPE1);
		}
	}
	spin_unlock_bh(&qbind_lock);
}

static void q52_retire_paths(bool handoff)
{
	q55_retire(handoff, NULL);
}

void q10_wifi_station(const u8 *mac, bool joined);
void q10_wifi_station(const u8 *mac, bool joined)
{
	unsigned int i;

	if (!is_valid_ether_addr(mac)) return;
	if (!joined) {
		q55_retire(false, mac);
		return;
	}
	spin_lock_bh(&qbind_lock);
	for (i = 0; i < 64; i++)
		if (ether_addr_equal(q55_gone[i].addr, mac))
			memset(&q55_gone[i], 0, sizeof(q55_gone[i]));
	spin_unlock_bh(&qbind_lock);
}
EXPORT_SYMBOL(q10_wifi_station);

/* Confirm the translated wire tuple and destination, including for an
 * already-invalidated FOE. A peer miss with carrier up stays a hard fault. */
static bool q51_wire(const struct q51_usb *u, const u8 *data, unsigned int len)
{
	const u8 *p;
	const struct q51_id *id = &u->id;
	unsigned int i;

	if (len < ETH_HLEN + 24 || !ether_addr_equal(data, u->mac)) return false;
	p = data + ETH_HLEN;
	if (id->family == 6) {
		if (len < ETH_HLEN + 44 || get_unaligned_be16(data + 12) != ETH_P_IPV6 ||
		    (p[0] >> 4) != 6 || p[6] != id->proto) return false;
		for (i = 0; i < 8; i++)
			if (get_unaligned_be32(p + 8 + i * 4) != id->a[i]) return false;
		p += 40;
	} else {
		if (get_unaligned_be16(data + 12) != ETH_P_IP || p[0] != 0x45 ||
		    p[9] != id->proto || (get_unaligned_be16(p + 6) & 0x3fff) ||
		    get_unaligned_be32(p + 12) != id->a[0] ||
		    get_unaligned_be32(p + 16) != id->a[1]) return false;
		p += 20;
	}
	return get_unaligned_be32(p) == id->ports;
}

static bool q52_retired_rx(struct q28_event *rx, const struct foe_entry *snap, const u8 *data)
{
	u32 k = rx->key;
	struct q51_usb *u = &q51_usb[k];
	struct net_device *dev;
	struct q51_id id;
	bool drop = false;

	if (rx->reason != HIT_BIND_FORCE_TO_CPU || rx->sp != 10) return false;
	spin_lock_bh(&qbind_lock);
	if (!q51_same(k, u) || !q51_wire(u, data, rx->len)) goto out;
	if (u->gone) {
		if (u->path == 2 && !u->handoff &&
		    (rx->observed_serial != u->serial || q29_keys[k] ||
		     test_bit(k, q51_bound))) goto out;
		if (!time_before(jiffies, u->until) ||
		    (rx->state != INVALID && (!q51_id_read(&id, snap) ||
		     memcmp(&id, &u->id, sizeof(id))))) goto out;
	} else {
		if (u->path != 1 || !test_bit(k, q51_bound) || q29_keys[k] != u->cookie ||
		    !q51_id_read(&id, snap) || memcmp(&id, &u->id, sizeof(id))) goto out;
		rcu_read_lock();
		dev = dev_get_by_name_rcu(&init_net, "usb0");
		drop = dev && (!netif_carrier_ok(dev) || !netif_running(dev));
		rcu_read_unlock();
		if (!drop) goto out;
	}
	rx->soft = true;
	rx->drop_code = u->handoff ? Q52_HANDOFF : u->path == 2 ? Q55_WIFI_GONE : Q51_USB_GONE;
	drop = true;
out:
	spin_unlock_bh(&qbind_lock);
	return drop;
}
