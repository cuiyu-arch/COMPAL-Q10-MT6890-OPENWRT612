// SPDX-License-Identifier: GPL-2.0-only
#include <linux/capability.h>
#include <linux/device.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/etherdevice.h>
#include <linux/hash.h>
#include <linux/inet.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/netfilter.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <net/netfilter/nf_conntrack.h>
#include <net/netfilter/nf_conntrack_core.h>
#include <net/netfilter/nf_conntrack_helper.h>
#include <net/pkt_sched.h>
extern bool q10_ppe_uplink_ready(u32 channel);
#include <net/tcp.h>
#include "foe_fdb.h"

#define FE_START 0x15100000
#define FE_SIZE 0x20000
#define QDMA_CFG 0x1a04
#define QDMA_IMASK 0x1a1c
#define QDMA_Q0 0x1800
#define QDMA_TX_CTX 0x1b00
#define QDMA_TX_DTX 0x1b04
#define QDMA_TX_CRX 0x1b10
#define QDMA_TX_DRX 0x1b14
#define QDMA_FQ_HEAD 0x1b20
#define QDMA_FQ_TAIL 0x1b24
#define QDMA_FQ_COUNT 0x1b28
#define QDMA_FQ_LENGTH 0x1b2c
#define PPE0_GLO_CFG 0xe00
#define PPE0_BUSY BIT(31)
#define PPE0_TB_CFG 0xe1c
#define PPE0_TB_BASE 0xe20
#define MDMA_RX_BASE 0x4100
#define MDMA_RX_COUNT 0x4104
#define MDMA_RX_CPU 0x4108
#define MDMA_RX_DMA 0x410c
#define QDMA_TX_BUSY BIT(1)
#define QDMA_TX_ENABLE BIT(0)
#define QDMA_SDK_TX_CFG (0x95404535 & ~BIT(2))
#define DESC_CPU BIT(31)
#define DESC_LAST BIT(30)
#define TX_SLOTS 4
#define FQ_PAGES 64
#define FQ_PAGE_SIZE 2048
#define MAX_FLOWS 4
#define CANDIDATE_BITS 3
#define CANDIDATE_WAYS 4
#define TRIAL_SECONDS 60
#define RESIDENT_GRACE 15
#define BIND_TIMESTAMP GENMASK(13, 0)
#define BIND_KA BIT(15)
#define BIND_MUTABLE (BIND_TIMESTAMP | BIND_KA)
#define SERVER_IP cpu_to_be32(0xdf050505) /* AliDNS test endpoint */
#define SERVER_PORT cpu_to_be16(53)

struct qdma_desc { __le32 word[8]; };

struct qdma_memory {
	struct qdma_desc tx[TX_SLOTS], fq[FQ_PAGES];
	u8 data[FQ_PAGES][FQ_PAGE_SIZE];
	u8 frame[ETH_HLEN + ETH_DATA_LEN];
};

static const unsigned int saved_offsets[] = {
	QDMA_TX_CTX, QDMA_TX_DTX, QDMA_TX_CRX, QDMA_TX_DRX,
	QDMA_FQ_HEAD, QDMA_FQ_TAIL, QDMA_FQ_COUNT, QDMA_FQ_LENGTH, QDMA_Q0,
};
static const u8 mac_dst[ETH_ALEN] = { 2, 0x68, 0x90, 0, 0, 1 };
static const u8 mac_src[ETH_ALEN] = { 2, 0x68, 0x90, 0, 0, 2 };
static struct device *ppe_dev;
static void __iomem *fe;
static struct proc_dir_entry *proc;
static DEFINE_MUTEX(control);
static DEFINE_SPINLOCK(send_lock);

struct flow_spec {
	__be32 client, dst;
	u16 port, dport;
};

struct uplink {
	struct nf_conntrack_tuple original;
	struct foe_entry *slot;
	struct foe_entry expected;
	u32 observed_header, timestamp_updates, changed_word, changed_xor;
	u32 ka_updates, ka_cleared, retire_header, retire_readback, retire_attempts;
	u32 key, header, cookie, first_readback, final_header;
	u64 submitted, reclaimed, mdma_seen, software, same_seq_software;
	u64 hw_bytes, software_bytes;
	__be32 snat_addr, fault_seq;
	__be16 snat_port;
	bool slot_retired, fault_recorded, published, reusable;
	unsigned long last_seen;
	u64 disabled_ns;
	const char *disabled;
};

/* Bounded software-only admission cache. No conntrack references are held. */
struct candidate {
	struct nf_conntrack_tuple original;
	unsigned long first, last, qualified_at;
	u32 cookie, end_seq, payload, packets;
	bool ready, waiting;
};

/* These survive stop/re-arm. A module reload starts a new sampling epoch. */
static u64 meter_epoch, mdma_ip_bytes[2];

/* All concurrent connections share a single producer and one staging
 * buffer. send_lock covers lookup, publication, submit and completion.
 * No outstanding descriptor may cross a handoff between flows. */
static struct flow_trial {
	struct net_device *wan, *lan;
	struct nf_hook_ops hook;
	struct qdma_memory *mem;
	struct uplink flows[MAX_FLOWS];
	struct candidate cache[1 << CANDIDATE_BITS][CANDIDATE_WAYS];
	u64 candidates, qualified, probation, duplicate, expired, evicted;
	u64 ct_reject, slot_reject, full_waits, full_bypass, ct_gone, idle_retired;
	u32 max_wait_ms, max_gone_gap_ms;
	u64 max_retire_us;
	dma_addr_t bus;
	u32 cfg, saved[ARRAY_SIZE(saved_offsets)], tx;
	u32 channel, next, count, fault_after, fault_flow;
	u32 mdma_start, mdma_end, mdma_cpu_start, mdma_cpu_end;
	unsigned long deadline;
	bool enabled, pinned, module_ref, automatic, resident;
	bool pending, need_reclaim, late_reclaim, late_mdma, quiet_failed, dirty;
	u32 pending_head, pending_mdma, pending_bytes, dtx, drx, quiet_polls, renewals;
	u64 fault_ns, drain_us, cleanup_us;
	u32 selected, old_published, old_retired;
	u64 old_tx, old_done, old_mdma, old_bytes, old_sw, old_payload;
	const char *reason;
} trial;

static u32 fe_read(unsigned int offset)
{
	return readl(fe + offset);
}

static void fe_write(unsigned int offset, u32 value)
{
	writel(value, fe + offset);
}

static bool qdma_idle(void)
{
	return !(fe_read(QDMA_CFG) & 0xf) && !fe_read(QDMA_IMASK) &&
	       !fe_read(QDMA_TX_CTX) && !fe_read(QDMA_TX_DTX) &&
	       !fe_read(QDMA_TX_CRX) && !fe_read(QDMA_TX_DRX) &&
	       !fe_read(QDMA_FQ_HEAD) && !fe_read(QDMA_FQ_TAIL) && !fe_read(QDMA_FQ_COUNT);
}

static u32 tx_address(unsigned int index)
{
	return trial.tx + index * sizeof(struct qdma_desc);
}

static void close_hardware(void);
static void retire_work(struct work_struct *work);
static void expire_work(struct work_struct *work);
static DECLARE_WORK(retire, retire_work);
static DECLARE_DELAYED_WORK(expire, expire_work);

/* Called with send_lock. Future packets can immediately use Linux egress. */
static void fallback(struct uplink *f, const char *why, const struct tcphdr *th)
{
	trial.enabled = false;
	trial.reason = why;
	trial.fault_flow = (f - trial.flows) + 1;
	if (th) {
		trial.pending = true;
		trial.fault_ns = ktime_get_ns();
		f->fault_seq = th->seq;
		f->fault_recorded = true;
	}
	schedule_work(&retire);
}

static u32 hash_key(const struct iphdr *ip, const struct tcphdr *th)
{
	u32 src = ntohl(ip->saddr), dst = ntohl(ip->daddr);
	u32 ports = ((u32)ntohs(th->source) << 16) | ntohs(th->dest);
	u32 hash = ports ^ dst ^ src ^ rol32((ports & dst) | (~ports & src), 8);

	return ((hash ^ (hash >> 16)) & 0x1fff) * 4;
}

static bool publish_foe(struct uplink *f, const struct iphdr *ip, const struct tcphdr *th)
{
	struct foe_entry entry = {}, *slot;
	struct _ipv4_hnapt *a = &entry.ipv4_hnapt;
	unsigned int i;
	u32 key = hash_key(ip, th);

	/* Keep keys reserved until the end of the window, even while the
	 * worker is checking a just-invalidated entry for late DMA writes. */
	for (i = 0; i < trial.count; i++)
		if (trial.flows[i].published && trial.flows[i].key == key)
			return false;
	slot = &ppe_foe_base[key];
	if (READ_ONCE(slot->ipv4_hnapt.info_blk1))
		return false;
	a->sip = a->new_sip = ntohl(ip->saddr);
	a->dip = a->new_dip = ntohl(ip->daddr);
	a->sport = a->new_sport = ntohs(th->source);
	a->dport = a->new_dport = ntohs(th->dest);
	a->bfib1.pkt_type = IPV4_HNAPT;
	a->bfib1.sta = 1;
	a->bfib1.ttl = 1;
	a->iblk2.dp = 2;
	a->iblk2.dp1 = 1;
	a->iblk2.acnt = 10;
	a->etype = ETH_P_IP;
	a->minfo = BIT(15) | (trial.channel << 4);
	for (i = 0; i < 4; i++) {
		a->dmac_hi[i] = mac_dst[3-i];
		a->smac_hi[i] = mac_src[3-i];
	}
	a->dmac_lo[0] = mac_dst[5];
	a->dmac_lo[1] = mac_dst[4];
	a->smac_lo[0] = mac_src[5];
	a->smac_lo[1] = mac_src[4];
	memcpy(slot, &entry, sizeof(entry));
	dma_wmb();
	a->bfib1.state = BIND;
	f->header = f->observed_header = a->info_blk1;
	memcpy(&f->expected, &entry, sizeof(entry));
	f->key = key;
	f->published = true;
	f->slot = slot;
	WRITE_ONCE(slot->ipv4_hnapt.info_blk1, f->header);
	return true;
}

/* A static BIND may update the timestamp and KA. Bit 14 (MC) is immutable.
 * Check every other word, including both tuples and the MDMA destination.
 * Re-read the header around the body to detect replacement during inspection. */
static bool owns_slot(struct uplink *f, bool report)
{
	const u32 *live = (const u32 *)f->slot;
	const u32 *wanted = (const u32 *)&f->expected;
	u32 hdr = READ_ONCE(f->slot->ipv4_hnapt.info_blk1);
	u32 diff = (hdr ^ f->header) & ~BIND_MUTABLE;
	unsigned int i = 0;

	if (diff)
		goto changed;
	dma_rmb();
	for (i = 1; i < sizeof(f->expected) / sizeof(u32); i++) {
		diff = READ_ONCE(live[i]) ^ wanted[i];
		if (diff)
			goto changed;
	}
	dma_rmb();
	hdr = READ_ONCE(f->slot->ipv4_hnapt.info_blk1);
	i = 0;
	diff = (hdr ^ f->header) & ~BIND_MUTABLE;
	if (diff)
		goto changed;
	if (report) {
		u32 delta = hdr ^ f->observed_header;

		if (delta & BIND_TIMESTAMP)
			f->timestamp_updates++;
		if (delta & BIND_KA)
			f->ka_updates++;
		f->observed_header = hdr;
		/* The next hit on a KA-marked entry can take the keepalive
		 * path instead of advancing MDMA. This entry is private and
		 * uncached. Only acknowledge KA after full identity validation.
		 * Never modify the global KA mode or the downlink table. */
		if (hdr & BIND_KA) {
			WRITE_ONCE(f->slot->ipv4_hnapt.info_blk1, hdr & ~BIND_KA);
			dma_wmb();
			hdr = READ_ONCE(f->slot->ipv4_hnapt.info_blk1);
			diff = (hdr ^ f->header) & ~BIND_TIMESTAMP;
			if (diff)
				goto changed;
			f->ka_cleared++;
			f->observed_header = hdr;
		}
	} else {
		f->retire_header = hdr;
	}
	return true;
changed:
	if (report) {
		f->observed_header = hdr;
		f->changed_word = i;
		f->changed_xor = diff;
	}
	return false;
}

/* Recheck the exact original connection and its translated tuple. */
static bool translated_flow(struct uplink *f, const struct iphdr *ip,
			    const struct tcphdr *th, bool closing)
{
	const struct nf_conntrack_tuple *reply;
	struct nf_conntrack_tuple_hash *h;
	struct nf_conn *ct;
	u32 id;
	bool ok;

	h = nf_conntrack_find_get(&init_net, &nf_ct_zone_dflt, &f->original);
	if (!h)
		return false;
	ct = nf_ct_tuplehash_to_ctrack(h);
	reply = &ct->tuplehash[IP_CT_DIR_REPLY].tuple;
	id = nf_ct_get_id(ct);
	ok = NF_CT_DIRECTION(h) == IP_CT_DIR_ORIGINAL && nf_ct_is_confirmed(ct) &&
	     !nfct_help(ct) && !(READ_ONCE(ct->status) & (IPS_HELPER | IPS_EXPECTED | IPS_HW_OFFLOAD)) &&
	     !nf_ct_is_dying(ct) && (READ_ONCE(ct->status) & IPS_ASSURED) &&
	     (READ_ONCE(ct->status) & IPS_NAT_MASK) == IPS_SRC_NAT && !READ_ONCE(ct->mark) &&
	     (closing || READ_ONCE(ct->proto.tcp.state) == TCP_CONNTRACK_ESTABLISHED) &&
	     reply->dst.u3.ip == ip->saddr && reply->dst.u.tcp.port == th->source &&
	     reply->src.u3.ip == ip->daddr && reply->src.u.tcp.port == th->dest &&
	     (!f->snat_port || (f->cookie == id && f->snat_addr == ip->saddr &&
				   f->snat_port == th->source));
	if (ok && !closing && !f->snat_port) {
		f->snat_addr = ip->saddr;
		f->snat_port = th->source;
		f->cookie = id;
	}
	nf_ct_put(ct);
	return ok;
}

#include "select.inc"

static bool make_frame(const struct sk_buff *skb, int offset, unsigned int length)
{
	/* Use an aligned local IP header for IP checksum calculation. */
	u8 *frame = trial.mem->frame;
	struct ethhdr eth = { .h_proto = cpu_to_be16(ETH_P_IP) };
	struct iphdr ip;
	__sum16 check;
	unsigned int tcp_length = length - sizeof(ip);

	if (skb_copy_bits(skb, offset, frame + ETH_HLEN, length))
		return false;
	memcpy(&ip, frame + ETH_HLEN, sizeof(ip));
	/* Linux already decremented TTL. Compensate for the PPE's one decrement. */
	ip.ttl++;
	ip.check = 0;
	ip.check = ip_fast_csum(&ip, 5);
	memcpy(frame + ETH_HLEN, &ip, sizeof(ip));
	memset(frame + ETH_HLEN + sizeof(ip) + offsetof(struct tcphdr, check), 0, sizeof(check));
	check = tcp_v4_check(tcp_length, ip.saddr, ip.daddr,
			     csum_partial(frame + ETH_HLEN + sizeof(ip), tcp_length, 0));
	memcpy(frame + ETH_HLEN + sizeof(ip) + offsetof(struct tcphdr, check), &check, sizeof(check));
	memcpy(eth.h_dest, mac_dst, ETH_ALEN);
	memcpy(eth.h_source, mac_src, ETH_ALEN);
	memcpy(frame, &eth, sizeof(eth));
	return true;
}

static bool plain_egress(const struct net_device *dev)
{
	const struct Qdisc *q = rcu_dereference(dev->qdisc);

	return !rcu_access_pointer(dev->tcx_egress) && q && q->ops &&
	       (!strcmp(q->ops->id, "pfifo_fast") || !strcmp(q->ops->id, "noqueue"));
}

/* Only confirmed MDMA progress counts, including a late completion. */
static void account_mdma(struct uplink *f, u32 bytes)
{
	f->mdma_seen++;
	f->hw_bytes += bytes;
	mdma_ip_bytes[trial.channel - 2] += bytes;
}

static bool submit_frame(struct uplink *f, unsigned int length,
			 const struct tcphdr *th)
{
	unsigned int head = trial.next, next = (head + 1) % TX_SLOTS;
	unsigned int old = (head + TX_SLOTS - 1) % TX_SLOTS;
	struct qdma_desc *desc = &trial.mem->tx[head], *anchor = &trial.mem->tx[old];
	u32 value, mdma_before = fe_read(MDMA_RX_DMA);
	int err;

	if (fe_read(QDMA_TX_DTX) != tx_address(head) ||
	    fe_read(QDMA_TX_DRX) != tx_address(old)) {
		fallback(f, "ring-before-submit", NULL);
		return false;
	}
	desc->word[0] = cpu_to_le32(trial.bus + offsetof(struct qdma_memory, frame));
	desc->word[3] = cpu_to_le32(BIT(30) | (3 << 8));
	dma_wmb();
	WRITE_ONCE(desc->word[2], cpu_to_le32(DESC_LAST | (length << 8)));
	dma_wmb();
	trial.pending_head = head;
	trial.pending_mdma = mdma_before;
	trial.pending_bytes = length - ETH_HLEN;
	trial.need_reclaim = true;
	fe_write(QDMA_TX_CTX, tx_address(next));
	f->submitted++;
	/* Fault mode simulates an unavailable completion immediately after
	 * a real doorbell write. Never re-inject this possibly transmitted skb. */
	if (f == trial.flows && trial.fault_after && f->submitted == trial.fault_after) {
		fallback(f, "simulated-timeout-after-submit", th);
		return true;
	}
	err = read_poll_timeout_atomic(fe_read, value, value == tx_address(head),
				       1, 200, false, QDMA_TX_DRX);
	dma_rmb();
	if (err || fe_read(QDMA_TX_DTX) != tx_address(next) ||
	    !(le32_to_cpu(READ_ONCE(anchor->word[2])) & DESC_CPU) ||
	    le32_to_cpu(READ_ONCE(anchor->word[1])) != tx_address(head)) {
		fallback(f, "qdma-completion-after-submit", th);
		return true;
	}
	fe_write(QDMA_TX_CRX, tx_address(head));
	trial.need_reclaim = false;
	trial.next = next;
	f->reclaimed++;
	err = read_poll_timeout_atomic(fe_read, value, value != mdma_before,
				       1, 120, false, MDMA_RX_DMA);
	if (err) {
		fallback(f, "mdma-progress-after-submit", th);
		return true;
	}
	account_mdma(f, length - ETH_HLEN);
	return true;
}

/* Private entry failure or terminal traffic: other connections can still
 * use the ring. Post-submit failures always go through fallback() instead. */
static void disable_flow(struct uplink *f, const char *why)
{
	unsigned int i;

	f->disabled_ns = ktime_get_ns();
	f->disabled = why;
	for (i = 0; i < trial.count; i++)
		if (!trial.flows[i].disabled)
			break;
	if (i == trial.count && !trial.automatic) {
		trial.enabled = false;
		trial.reason = trial.count == 1 ? why : "all-flows-inactive";
	}
	schedule_work(&retire);
}

static unsigned int flow_egress(void *priv, struct sk_buff *skb,
				const struct nf_hook_state *state)
{
	struct net_device *in;
	struct iphdr ip_buf, *ip;
	struct tcphdr th_buf, *th;
	int offset = skb_network_offset(skb);
	unsigned int length, headers, i;
	struct uplink *f;
	bool closing, taken = false;

	if (offset < 0 || !skb->skb_iif || skb->mark || skb->encapsulation || skb_is_gso(skb) ||
	    skb->protocol != htons(ETH_P_IP))
		return NF_ACCEPT;
	ip = skb_header_pointer(skb, offset, sizeof(ip_buf), &ip_buf);
	if (!ip || ip->ihl != 5 || ip->version != 4 || ip_is_fragment(ip) ||
	    ip->protocol != IPPROTO_TCP || ip->ttl == 255)
		return NF_ACCEPT;
	th = skb_header_pointer(skb, offset + sizeof(ip_buf), sizeof(th_buf), &th_buf);
	if (!th || th->doff < 5 || th->syn || (!th->ack && !th->rst))
		return NF_ACCEPT;
	closing = th->fin || th->rst;
	length = ntohs(ip->tot_len);
	headers = sizeof(ip_buf) + th->doff * 4;
	if (length < headers || (!closing && length == headers) ||
	    length > ETH_DATA_LEN || offset > skb->len || length > skb->len - offset)
		return NF_ACCEPT;
	if (trial.automatic && th->dest != htons(443))
		return NF_ACCEPT;
	in = dev_get_by_index_rcu(&init_net, skb->skb_iif);
	if (!in || (in != trial.lan && netdev_master_upper_dev_get_rcu(in) != trial.lan))
		return NF_ACCEPT;
	spin_lock(&send_lock);
	for (i = 0; i < trial.count; i++) {
		f = &trial.flows[i];
		if (ip->daddr != f->original.dst.u3.ip ||
		    th->dest != f->original.dst.u.tcp.port ||
		    (f->snat_port && (f->snat_addr != ip->saddr || f->snat_port != th->source)) ||
		    (closing && !f->snat_port))
			continue;
		if (trial.automatic && f->reusable && !strcmp(f->disabled, "idle"))
			continue;
		if (translated_flow(f, ip, th, closing))
			break;
	}
	if (i == trial.count) {
		if (!trial.automatic || !trial.enabled || closing ||
		    length - headers < 512 || !q10_ppe_uplink_ready(trial.channel))
			goto done;
		f = pick_flow(ip, th, length - headers);
		if (!f)
			goto done;
	}
	f->last_seen = jiffies;
	if (closing) {
		if (trial.enabled && !f->disabled)
			disable_flow(f, "tcp-close");
		goto done;
	}
	if (trial.enabled && !f->disabled) {
		if (!q10_ppe_uplink_ready(trial.channel))
			fallback(f, "ppe-paused", NULL);
		else if (!plain_egress(trial.wan))
			fallback(f, "egress-policy", NULL);
		else if (!netif_carrier_ok(trial.wan) || !netif_running(trial.wan))
			fallback(f, "wan-link", NULL);
		else if (!f->slot && !publish_foe(f, ip, th)) {
			trial.slot_reject++;
			disable_flow(f, "ppe0-slot-unavailable");
		} else if (!owns_slot(f, true))
			disable_flow(f, "ppe0-slot-changed");
		else if (make_frame(skb, offset, length))
			taken = submit_frame(f, length + ETH_HLEN, th);
	}
	if (!taken) {
		f->software++;
		f->software_bytes += length - headers;
		if (f->fault_recorded && th->seq == f->fault_seq)
			f->same_seq_software++;
	}
done:
	spin_unlock(&send_lock);
	if (!taken)
		return NF_ACCEPT;
	consume_skb(skb);
	return NF_STOLEN;
}

#include "drain.inc"

/* Called under control after this flow is disabled and its last submit
 * completed, or after stopping the entire engine. The header is the
 * validity word. Never invalidate a different mapping or clear a whole
 * bucket. Recheck ownership if a late hardware update raced the write. */
static void retire_slot(struct uplink *f)
{
	u32 *header = &f->slot->ipv4_hnapt.info_blk1;

	/* Never clear a re-learned UNBIND or a replacement owner. A retry
	 * is safe only if the full immutable BIND still matches. */
	while (f->retire_attempts < 3) {
		f->final_header = READ_ONCE(*header);
		if (!owns_slot(f, false))
			break;
		f->retire_attempts++;
		WRITE_ONCE(*header, 0);
		mb();
		usleep_range(150, 250);
		f->retire_readback = READ_ONCE(*header);
		if (f->retire_attempts == 1)
			f->first_readback = f->retire_readback;
		if (!f->retire_readback) {
			usleep_range(250, 400);
			dma_rmb();
			f->retire_readback = READ_ONCE(*header);
		}
		f->final_header = f->retire_readback;
		if (!f->final_header) {
			f->slot_retired = true;
			if (f->disabled_ns)
				trial.max_retire_us = max_t(u64, trial.max_retire_us,
					div_u64(ktime_get_ns() - f->disabled_ns, 1000));
			return;
		}
	}
	trial.dirty = true;
}

static void close_hardware(void)
{
	u32 value;
	unsigned int i;
	int err;

	if (!trial.mem || trial.pinned)
		return;
	if (trial.pending)
		drain_submission();
	fe_write(QDMA_CFG, trial.cfg & ~QDMA_TX_ENABLE);
	err = read_poll_timeout(fe_read, value, !(value & QDMA_TX_BUSY),
				20, 100000, false, QDMA_CFG);
	if (!err && trial.pending)
		trial.quiet_failed = !pipeline_quiet();
	trial.mdma_end = fe_read(MDMA_RX_DMA);
	trial.mdma_cpu_end = fe_read(MDMA_RX_CPU);
	if (err) {
		/* The trial's module reference and DMA memory remain until reboot. */
		trial.pinned = true;
		return;
	}
	for (i = 0; i < trial.count; i++) {
		struct uplink *f = &trial.flows[i];

		if (f->slot) {
			if (trial.quiet_failed) {
				trial.dirty = true;
				f->final_header = READ_ONCE(f->slot->ipv4_hnapt.info_blk1);
			} else {
				retire_slot(f);
			}
			f->slot = NULL;
		}
	}
	for (i = 0; i < ARRAY_SIZE(saved_offsets); i++)
		fe_write(saved_offsets[i], trial.saved[i]);
	fe_write(QDMA_CFG, trial.cfg);
	if (trial.pending)
		trial.cleanup_us = div_u64(ktime_get_ns() - trial.fault_ns, 1000);
	dma_free_coherent(ppe_dev, sizeof(*trial.mem), trial.mem, trial.bus);
	trial.mem = NULL;
	if (trial.module_ref) {
		trial.module_ref = false;
		module_put(THIS_MODULE);
	}
}

static void retire_work(struct work_struct *work)
{
	unsigned int i;

	mutex_lock(&control);
	for (i = 0; i < MAX_FLOWS; i++) {
		struct uplink *f = &trial.flows[i];
		bool ready;

		spin_lock_bh(&send_lock);
		if (!trial.enabled) {
			spin_unlock_bh(&send_lock);
			close_hardware();
			break;
		}
		if (i >= trial.count) {
			spin_unlock_bh(&send_lock);
			break;
		}
		ready = f->disabled && f->slot;
		if (f->disabled && !f->published)
			f->reusable = true;
		spin_unlock_bh(&send_lock);
		/* No further sends can touch this entry. Other keys stay live. */
		if (ready) {
			retire_slot(f);
			spin_lock_bh(&send_lock);
			f->slot = NULL;
			f->reusable = f->slot_retired;
			if (trial.dirty && trial.enabled)
				fallback(f, "retire-mismatch", NULL);
			spin_unlock_bh(&send_lock);
		}
	}
	mutex_unlock(&control);
}

/* Unregister removes the hook from future lookups. Drain in-flight
 * readers before dropping device references or reusing the flow array. */
static void stop_flow(const char *why)
{
	if (!trial.wan)
		return;
	spin_lock_bh(&send_lock);
	if (trial.enabled) {
		trial.enabled = false;
		trial.reason = why;
	}
	spin_unlock_bh(&send_lock);
	nf_unregister_net_hook(&init_net, &trial.hook);
	synchronize_net();
	close_hardware();
	dev_put(trial.lan);
	dev_put(trial.wan);
	trial.lan = trial.wan = NULL;
}

static void expire_work(struct work_struct *work)
{
	unsigned long now;

	mutex_lock(&control);
	now = jiffies;

	if (trial.wan && time_before(now, trial.deadline)) {
		unsigned long delay = trial.deadline - now;

		if (trial.automatic) {
			unsigned int i;

			spin_lock_bh(&send_lock);
			for (i = 0; trial.enabled && i < trial.count; i++) {
				struct uplink *f = &trial.flows[i];

				if (f->disabled)
					continue;
				if (!connection_alive(f)) {
					trial.ct_gone++;
					trial.max_gone_gap_ms = max_t(u32, trial.max_gone_gap_ms,
						jiffies_to_msecs(jiffies - f->last_seen));
					disable_flow(f, "ct-gone");
				} else if (time_after_eq(now, f->last_seen + 8 * HZ)) {
					trial.idle_retired++;
					disable_flow(f, "idle");
				}
			}
			spin_unlock_bh(&send_lock);
			delay = min_t(unsigned long, delay, HZ);
		}
		mod_delayed_work(system_wq, &expire, delay);
	} else
		stop_flow(trial.resident ? "heartbeat-expired" : "window-expired");
	mutex_unlock(&control);
}

static int start_flow(const struct flow_spec *spec, unsigned int count,
		      unsigned int channel, unsigned int fault, unsigned int seconds)
{
	char name[8];
	u32 fq, value;
	unsigned int i;
	int err;

	if (trial.wan || trial.pinned || trial.dirty || !qdma_idle())
		return -EBUSY;
	if (!q10_ppe_uplink_ready(channel) || !READ_ONCE(ppe_foe_base) || !fe_read(PPE0_TB_BASE) ||
	    fe_read(PPE0_TB_CFG) != 0x00027fb5 || !fe_read(MDMA_RX_BASE) || !fe_read(MDMA_RX_COUNT))
		return -EAGAIN;
	/* Do not start another trial on a stalled PPE. Keep the old
	 * diagnostics available and leave Linux forwarding in control. */
	if (read_poll_timeout(fe_read, value, !(value & PPE0_BUSY),
			      20, 2000, false, PPE0_GLO_CFG))
		return -EBUSY;
	memset(&trial, 0, sizeof(trial));
	snprintf(name, sizeof(name), "ccmni%u", channel);
	trial.wan = dev_get_by_name(&init_net, name);
	trial.lan = dev_get_by_name(&init_net, "br-lan");
	err = -ENETDOWN;
	if (!trial.wan || !trial.lan || !netif_running(trial.wan) || !netif_carrier_ok(trial.wan))
		goto put;
	err = -ENOMEM;
	trial.mem = dma_alloc_coherent(ppe_dev, sizeof(*trial.mem), &trial.bus, GFP_KERNEL);
	if (!trial.mem)
		goto put;
	memset(trial.mem, 0, sizeof(*trial.mem));
	trial.tx = lower_32_bits(trial.bus + offsetof(struct qdma_memory, tx));
	fq = lower_32_bits(trial.bus + offsetof(struct qdma_memory, fq));
	for (i = 0; i < TX_SLOTS; i++) {
		trial.mem->tx[i].word[1] = cpu_to_le32(tx_address((i + 1) % TX_SLOTS));
		trial.mem->tx[i].word[2] = cpu_to_le32(DESC_CPU | DESC_LAST);
	}
	for (i = 0; i < FQ_PAGES; i++) {
		trial.mem->fq[i].word[0] = cpu_to_le32(trial.bus + offsetof(struct qdma_memory, data) + i * FQ_PAGE_SIZE);
		if (i + 1 != FQ_PAGES)
			trial.mem->fq[i].word[1] = cpu_to_le32(fq + (i + 1) * sizeof(struct qdma_desc));
		trial.mem->fq[i].word[2] = cpu_to_le32(FQ_PAGE_SIZE << 8);
	}
	trial.automatic = !count;
	trial.resident = !seconds;
	if (trial.resident)
		seconds = RESIDENT_GRACE;
	trial.count = count;
	for (i = 0; i < count; i++) {
		struct nf_conntrack_tuple *t = &trial.flows[i].original;

		t->src.u3.ip = spec[i].client;
		t->src.u.tcp.port = htons(spec[i].port);
		t->src.l3num = NFPROTO_IPV4;
		t->dst.u3.ip = spec[i].dst;
		t->dst.u.tcp.port = htons(spec[i].dport);
		t->dst.protonum = IPPROTO_TCP;
	}
	trial.channel = channel;
	trial.fault_after = fault;
	trial.hook = (struct nf_hook_ops) { .hook = flow_egress, .dev = trial.wan,
		.pf = NFPROTO_NETDEV, .hooknum = NF_NETDEV_EGRESS, .priority = INT_MAX };
	err = nf_register_net_hook(&init_net, &trial.hook);
	if (err)
		goto free;
	err = -EBUSY;
	if (!qdma_idle() || !try_module_get(THIS_MODULE))
		goto unhook;
	trial.module_ref = true;
	trial.cfg = fe_read(QDMA_CFG);
	for (i = 0; i < ARRAY_SIZE(saved_offsets); i++)
		trial.saved[i] = fe_read(saved_offsets[i]);
	trial.mdma_start = fe_read(MDMA_RX_DMA);
	trial.mdma_cpu_start = fe_read(MDMA_RX_CPU);
	dma_wmb();
	fe_write(QDMA_TX_CTX, tx_address(0));
	fe_write(QDMA_TX_DTX, tx_address(0));
	fe_write(QDMA_TX_CRX, tx_address(TX_SLOTS - 1));
	fe_write(QDMA_TX_DRX, tx_address(TX_SLOTS - 1));
	fe_write(QDMA_FQ_HEAD, fq);
	fe_write(QDMA_FQ_TAIL, fq + (FQ_PAGES - 1) * sizeof(struct qdma_desc));
	fe_write(QDMA_FQ_COUNT, (FQ_PAGES << 16) | FQ_PAGES);
	fe_write(QDMA_FQ_LENGTH, FQ_PAGE_SIZE << 16);
	fe_write(QDMA_Q0, 0x0404);
	fe_write(QDMA_CFG, QDMA_SDK_TX_CFG);
	spin_lock_bh(&send_lock);
	trial.reason = "armed";
	trial.enabled = true;
	spin_unlock_bh(&send_lock);
	trial.deadline = jiffies + seconds * HZ;
	mod_delayed_work(system_wq, &expire, trial.automatic ? HZ : seconds * HZ);
	return 0;
unhook:
	nf_unregister_net_hook(&init_net, &trial.hook);
	synchronize_net();
free:
	dma_free_coherent(ppe_dev, sizeof(*trial.mem), trial.mem, trial.bus);
	trial.mem = NULL;
put:
	if (trial.lan)
		dev_put(trial.lan);
	if (trial.wan)
		dev_put(trial.wan);
	trial.wan = trial.lan = NULL;
	return err;
}

static int flow_show(struct seq_file *s, void *unused)
{
	unsigned int i;
	u64 submitted = 0, reclaimed = 0, mdma = 0, bytes = 0;
	u64 software = 0, payload = 0, same = 0;
	u32 published = 0, retired = 0;

	mutex_lock(&control);
	spin_lock_bh(&send_lock);
	for (i = 0; i < trial.count; i++) {
		struct uplink *f = &trial.flows[i];

		submitted += f->submitted;
		reclaimed += f->reclaimed;
		mdma += f->mdma_seen;
		bytes += f->hw_bytes;
		software += f->software;
		payload += f->software_bytes;
		same += f->same_seq_software;
		published += f->published;
		retired += f->slot_retired;
	}
	seq_printf(s, "enabled=%u observing=%u pinned=%u reason=%s channel=%u flows=%u published=%u retired=%u fault_flow=%u\n",
		   trial.enabled, !!trial.wan, trial.pinned, trial.reason ?: "idle",
		   trial.channel, trial.count, published, retired, trial.fault_flow);
	submitted += trial.old_tx;
	reclaimed += trial.old_done;
	mdma += trial.old_mdma;
	bytes += trial.old_bytes;
	software += trial.old_sw;
	payload += trial.old_payload;
	seq_printf(s, "automatic=%u selected=%u published_total=%u retired_total=%u\n",
		   trial.automatic, trial.selected, published + trial.old_published, retired + trial.old_retired);
	seq_printf(s, "meter_epoch=%llu mdma2_bytes=%llu mdma3_bytes=%llu\n",
		   meter_epoch, mdma_ip_bytes[0], mdma_ip_bytes[1]);
	seq_printf(s, "candidates=%llu qualified=%llu probation=%llu duplicate=%llu expired=%llu evicted=%llu ct_reject=%llu slot_reject=%llu\n",
		   trial.candidates, trial.qualified, trial.probation, trial.duplicate,
		   trial.expired, trial.evicted, trial.ct_reject, trial.slot_reject);
	seq_printf(s, "full_waits=%llu full_bypass=%llu max_wait_ms=%u ct_gone=%llu idle_retired=%llu max_gone_gap_ms=%u max_retire_us=%llu\n",
		   trial.full_waits, trial.full_bypass, trial.max_wait_ms, trial.ct_gone,
		   trial.idle_retired, trial.max_gone_gap_ms, trial.max_retire_us);
	seq_printf(s, "resident=%u renewals=%u dirty=%u quiet_failed=%u quiet_polls=%u pending_at_fault=%u late_reclaim=%u late_mdma=%u drain_us=%llu cleanup_us=%llu\n",
		   trial.resident, trial.renewals, trial.dirty, trial.quiet_failed, trial.quiet_polls,
		   trial.pending, trial.late_reclaim, trial.late_mdma, trial.drain_us, trial.cleanup_us);
	if (trial.pending)
		seq_printf(s, "fault_tx_head=%u fault_mdma_before=%u fault_dtx=%08x fault_drx=%08x\n",
			   trial.pending_head, trial.pending_mdma, trial.dtx, trial.drx);
	seq_printf(s, "submitted=%llu reclaimed=%llu mdma_seen=%llu hw_ip_bytes=%llu software=%llu software_payload_bytes=%llu software_same_seq=%llu\n",
		   submitted, reclaimed, mdma, bytes, software, payload, same);
	seq_printf(s, "mdma_start=%u mdma_end=%u mdma_cpu_start=%u mdma_cpu_end=%u qdma_idle=%u ppe0_busy=%u\n",
		   trial.mdma_start, trial.mdma_end, trial.mdma_cpu_start,
		   trial.mdma_cpu_end, qdma_idle(), !!(fe_read(PPE0_GLO_CFG) & PPE0_BUSY));
	for (i = 0; i < trial.count; i++) {
		struct uplink *f = &trial.flows[i];

		seq_printf(s, "flow=%u src=%pI4:%u dst=%pI4:%u state=%s key=%u tx=%llu done=%llu mdma=%llu ip_bytes=%llu sw=%llu sw_bytes=%llu same_seq=%llu\n",
			   i + 1, &f->original.src.u3.ip, ntohs(f->original.src.u.tcp.port),
			   &f->original.dst.u3.ip, ntohs(f->original.dst.u.tcp.port),
			   f->disabled ?: (!trial.enabled ? (trial.reason ?: "idle") :
					   (f->published ? "bound" : "waiting")),
			   f->key, f->submitted, f->reclaimed, f->mdma_seen, f->hw_bytes,
			   f->software, f->software_bytes, f->same_seq_software);
		seq_printf(s, "header=%08x observed=%08x timestamp_updates=%u changed_word=%u changed_xor=%08x slot_retired=%u\n",
			   f->header, f->observed_header, f->timestamp_updates,
			   f->changed_word, f->changed_xor, f->slot_retired);
		seq_printf(s, "first_readback=%08x final_header=%08x\n",
			   f->first_readback, f->final_header);
		seq_printf(s, "ka_updates=%u ka_cleared=%u retire_header=%08x retire_attempts=%u retire_readback=%08x\n",
			   f->ka_updates, f->ka_cleared, f->retire_header,
			   f->retire_attempts, f->retire_readback);
	}
	spin_unlock_bh(&send_lock);
	mutex_unlock(&control);
	return 0;
}

static int flow_open(struct inode *inode, struct file *file)
{
	return single_open(file, flow_show, NULL);
}

static bool parse_addr(const char *s, __be32 *addr)
{
	return in4_pton(s, -1, (u8 *)addr, -1, NULL) &&
	       !ipv4_is_zeronet(*addr) && !ipv4_is_loopback(*addr) &&
	       ntohl(*addr) < 0xe0000000 && (ntohl(*addr) >> 16) != 0xa9fe;
}

/* Accept the original Lab66 syntax, or a single atomic batch:
 * multi CHANNEL FAULT_AFTER (CLIENT SPORT SERVER DPORT){2,4}.
 * Only the first flow is eligible for explicit fault injection. */
static int configure(char *buf)
{
	struct flow_spec spec[MAX_FLOWS] = {};
	char *args[3 + 4 * MAX_FLOWS], *arg;
	unsigned int n = 0, count, i, j, channel, fault;

	while ((arg = strsep(&buf, " \t\n")) != NULL) {
		if (!*arg)
			continue;
		if (n == ARRAY_SIZE(args))
			return -EINVAL;
		args[n++] = arg;
	}
	if ((n == 2 || n == 3) && !strcmp(args[0], "resident")) {
		fault = 0;
		if (kstrtouint(args[1], 10, &channel) || (channel != 2 && channel != 3) ||
		    (n == 3 && kstrtouint(args[2], 10, &fault)))
			return -EINVAL;
		return start_flow(NULL, 0, channel, fault, 0);
	}
	if (n == 2 && !strcmp(args[0], "renew")) {
		if (kstrtouint(args[1], 10, &channel) || !trial.wan ||
		    !trial.resident || channel != trial.channel ||
		    !q10_ppe_uplink_ready(channel))
			return -EINVAL;
		spin_lock_bh(&send_lock);
		if (!trial.enabled || time_after_eq(jiffies, trial.deadline)) {
			spin_unlock_bh(&send_lock);
			return -EAGAIN;
		}
		trial.deadline = jiffies + RESIDENT_GRACE * HZ;
		trial.renewals++;
		spin_unlock_bh(&send_lock);
		return 0;
	}
	if ((n == 3 || n == 4) && !strcmp(args[0], "auto")) {
		unsigned int seconds;

		if (kstrtouint(args[1], 10, &channel) || (channel != 2 && channel != 3) ||
		    kstrtouint(args[2], 10, &seconds) || !seconds || seconds > TRIAL_SECONDS)
			return -EINVAL;
		fault = 0;
		if (n == 4 && kstrtouint(args[3], 10, &fault))
			return -EINVAL;
		return start_flow(NULL, 0, channel, fault, seconds);
	}
	if (n >= 11 && !strcmp(args[0], "multi")) {
		if ((n - 3) % 4 || kstrtouint(args[1], 10, &channel) ||
		    kstrtouint(args[2], 10, &fault))
			return -EINVAL;
		count = (n - 3) / 4;
		for (i = 0; i < count; i++) {
			char **p = &args[3 + 4 * i];

			if (!parse_addr(p[0], &spec[i].client) ||
			    kstrtou16(p[1], 10, &spec[i].port) ||
			    !parse_addr(p[2], &spec[i].dst) ||
			    kstrtou16(p[3], 10, &spec[i].dport))
				return -EINVAL;
		}
	} else {
		if ((n != 4 && n != 5) || !parse_addr(args[0], &spec[0].client) ||
		    kstrtou16(args[1], 10, &spec[0].port) ||
		    kstrtouint(args[2], 10, &channel) ||
		    kstrtouint(args[3], 10, &fault))
			return -EINVAL;
		count = 1;
		spec[0].dst = SERVER_IP;
		spec[0].dport = ntohs(SERVER_PORT);
		if (n == 5) {
			if (!parse_addr(args[4], &spec[0].dst))
				return -EINVAL;
			spec[0].dport = 443;
		}
	}
	if (channel != 2 && channel != 3)
		return -EINVAL;
	for (i = 0; i < count; i++) {
		if (!spec[i].port || !spec[i].dport || spec[i].client == spec[i].dst)
			return -EINVAL;
		for (j = 0; j < i; j++)
			if (spec[i].client == spec[j].client && spec[i].port == spec[j].port &&
			    spec[i].dst == spec[j].dst && spec[i].dport == spec[j].dport)
				return -EINVAL;
	}
	return start_flow(spec, count, channel, fault, TRIAL_SECONDS);
}

static ssize_t flow_write(struct file *file, const char __user *data, size_t count, loff_t *off)
{
	char buf[256];
	int err;

	if (!capable(CAP_NET_ADMIN) || !capable(CAP_SYS_RAWIO))
		return -EPERM;
	if (!count || count >= sizeof(buf) || copy_from_user(buf, data, count) ||
	    memchr(buf, 0, count))
		return -EINVAL;
	buf[count] = 0;
	mutex_lock(&control);
	if (!strcmp(strim(buf), "stop")) {
		cancel_delayed_work(&expire);
		stop_flow("stopped");
		err = 0;
	} else {
		err = configure(buf);
	}
	mutex_unlock(&control);
	return err ? err : count;
}

static const struct proc_ops ops = {
	.proc_open = flow_open, .proc_read = seq_read, .proc_lseek = seq_lseek,
	.proc_release = single_release, .proc_write = flow_write,
};

static int __init flow_init(void)
{
	struct resource *res;

	BUILD_BUG_ON(sizeof(struct qdma_desc) != 32);
	BUILD_BUG_ON(sizeof(struct foe_entry) != 96);
	if (!of_machine_is_compatible("mediatek,mt6890"))
		return -ENODEV;
	ppe_dev = bus_find_device_by_name(&platform_bus_type, NULL, "15100000.ppe");
	if (!ppe_dev)
		return -ENODEV;
	res = platform_get_resource(to_platform_device(ppe_dev), IORESOURCE_MEM, 0);
	if (!ppe_dev->driver || strcmp(ppe_dev->driver->name, "q10-ppe-lab") ||
	    !res || res->start != FE_START || resource_size(res) != FE_SIZE)
		goto put;
	fe = ioremap(res->start, resource_size(res));
	if (!fe)
		goto put;
	meter_epoch = div_u64(ktime_get_boottime_ns(), 1000);
	proc = proc_create("q10_qdma_flow", 0600, NULL, &ops);
	if (proc)
		return 0;
	iounmap(fe);
put:
	put_device(ppe_dev);
	return -ENODEV;
}

static void __exit flow_exit(void)
{
	proc_remove(proc);
	cancel_delayed_work_sync(&expire);
	mutex_lock(&control);
	stop_flow("unloaded");
	mutex_unlock(&control);
	cancel_work_sync(&retire);
	iounmap(fe);
	put_device(ppe_dev);
}

module_init(flow_init);
module_exit(flow_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("COMPAL Q10 automatic TCP QDMA with supervised resident mode");
