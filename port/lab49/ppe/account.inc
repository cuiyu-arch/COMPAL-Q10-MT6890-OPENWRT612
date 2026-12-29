/* SPDX-License-Identifier: GPL-2.0-only */
/* Preserve the original cellular owner for late RX across a redial. */
static atomic64_t q48_bytes[4], q48_packets[4];
static atomic64_t q43_ip[4], q43_packets[4], q43_l2;
static atomic64_t q43_v6, q43_udp, q43_ct_bytes;
static atomic64_t q43_policy, q43_state, q43_tuple, q43_not_waiting;
static atomic64_t q43_entry_state, q43_second_check, q43_probe_reject;

void q43_ccmni_stats(struct rtnl_link_stats64 *storage, unsigned int channel);
void q43_ccmni_stats(struct rtnl_link_stats64 *storage, unsigned int channel)
{
	if (channel != 2 && channel != 3) return;
	storage->rx_bytes += atomic64_read(&q48_bytes[channel]);
	storage->rx_packets += atomic64_read(&q48_packets[channel]);
}

static void q43_complete(struct nf_conn *ct, const struct q28_event *rx, bool sent)
{
	if (sent) {
		atomic64_add(rx->ip_bytes, &q48_bytes[rx->channel]);
		atomic64_inc(&q48_packets[rx->channel]);
		atomic64_add(rx->ip_bytes, &q43_ip[rx->path]);
		atomic64_inc(&q43_packets[rx->path]);
		atomic64_add(rx->len, &q43_l2);
		if (rx->v6) atomic64_add(rx->ip_bytes, &q43_v6);
		if (rx->udp) atomic64_add(rx->ip_bytes, &q43_udp);
		if (nf_conn_acct_find(ct)) {
			nf_ct_acct_update(ct, IP_CT_DIR_REPLY, rx->ip_bytes);
			atomic64_add(rx->ip_bytes, &q43_ct_bytes);
		}
	}
	nf_ct_put(ct);
}
