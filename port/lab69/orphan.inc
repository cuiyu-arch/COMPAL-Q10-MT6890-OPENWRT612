/* Lab68: an exact, still-owned IPv4 translation may outlive conntrack.
 * Only invalidate that binding. Never forward from cached ownership. */
static atomic64_t q68_retired, q68_drained;

static void q68_isolate4(struct q28_event *rx, const struct foe_entry *snap,
                         const u8 *data)
{
	u32 k = rx->key, ctl;
	struct q51_usb *u = &q51_usb[k];
	struct q51_id id;
	struct foe_entry *live = &ppe1_foe_base[k];

	if (rx->reason != HIT_BIND_FORCE_TO_CPU || rx->sp != 10 ||
	    rx->family != 4 || rx->failure != 5 || rx->soft ||
	    rx->v6 || rx->udp || rx->flags & 0x06)
		return;
	spin_lock_bh(&qbind_lock);
	if (!q51_same(k, u) || !rx->observed_serial || u->serial != rx->observed_serial ||
	    u->path != rx->path || u->id.family != 4 || u->id.proto != IPPROTO_TCP ||
	    !q51_wire(u, data, rx->len) || !q51_id_read(&id, snap) ||
	    memcmp(&id, &u->id, sizeof(id)) || !READ_ONCE(qactive) || !q10_med_ready())
		goto out;
	if (u->orphan && u->gone && time_before(jiffies, u->until) &&
	    !test_bit(k, q51_bound) && !q29_keys[k] &&
	    live->ipv4_hnapt.bfib1.state == INVALID) {
		atomic64_inc(&q68_drained);
	} else {
		if (u->gone || !test_bit(k, q51_bound) || !u->cookie ||
		    q29_keys[k] != u->cookie || !q51_id_read(&id, live) ||
		    memcmp(&id, &u->id, sizeof(id)))
			goto out;
		live->ipv4_hnapt.udib1.state = INVALID;
		dma_wmb();
		ctl = readl(CAH_CTRL_PPE1);
		if (ctl == ~0U) goto out;
		if (ctl & BIT(0)) {
			writel(ctl | BIT(9), CAH_CTRL_PPE1);
			writel(ctl & ~BIT(9), CAH_CTRL_PPE1);
			readl(CAH_CTRL_PPE1);
		}
		if (live->ipv4_hnapt.bfib1.state != INVALID) goto out;
		__clear_bit(k, q51_bound);
		q29_keys[k] = 0;
		u->gone = u->orphan = true;
		u->until = jiffies + 2 * HZ;
		atomic64_inc(&q68_retired);
	}
	rx->serial = u->serial;
	rx->soft = true;
	rx->drop_code = Q68_ORPHAN;
out:
	spin_unlock_bh(&qbind_lock);
}

/* Recheck on every accelerated upload, including while the daemon sleeps. */
bool q10_ppe_uplink_ready(u32 channel);
bool q10_ppe_uplink_ready(u32 channel)
{
	return (channel == 2 || channel == 3) && READ_ONCE(q48_wan) == channel &&
	       !qpaused() && q10_med_ready();
}
EXPORT_SYMBOL_GPL(q10_ppe_uplink_ready);
