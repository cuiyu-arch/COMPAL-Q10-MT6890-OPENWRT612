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
#include <linux/udp.h>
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
#define PPE0_CACHE 0xf20
#define PPE0_KA_REG 0xe34
#define MDMA_TX_CPU 0x4008
#define MDMA_TX_DMA 0x400c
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
/* hash_key() selects one of 8192 four-way hardware buckets. This driver
 * publishes only the first key, never probes a foreign way. The legacy
 * manually specified test uses a small, separate on-stack argument list. */
#define MAX_FLOWS 8192
#define MANUAL_SPECS 4
#define REPORT_FLOWS 16
#define CANDIDATE_BITS 8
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
	u32 index;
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
	bool sync_pending, slot_retired, fault_recorded, published, reusable;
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
/* Test-only extension to the existing explicit fault injection. */
/* Sample these knobs once, before publishing a new session. */
static struct timer_list completion_timer;
static bool deferred = true;
module_param(deferred, bool, 0600);
static bool quick_poll;
module_param(quick_poll, bool, 0600);
static bool favor_small = true;
module_param(favor_small, bool, 0600);
static bool profile_wait;
module_param(profile_wait, bool, 0600);
static atomic64_t fast_ack, fast_udp, fast_dns, fast_limited;
static atomic_long_t udp_next;
static bool test_cache_defer;
module_param(test_cache_defer, bool, 0600);
MODULE_PARM_DESC(test_cache_defer, "Defer first cache barrier on explicit fault injections only");
static unsigned int test_quiet_ms;
module_param(test_quiet_ms, uint, 0600);
MODULE_PARM_DESC(test_quiet_ms, "Extra hold for injected post-submit failures only (0..10000 ms)");

/* All concurrent connections share a single producer and one staging
 * buffer. send_lock covers lookup, publication, submit and completion.
 * No outstanding descriptor may cross a handoff between flows. */
static struct flow_trial {
	struct net_device *wan, *lan;
	struct nf_hook_ops hook;
	struct qdma_memory *mem;
	struct uplink *flows[MAX_FLOWS];
	struct uplink initial[MANUAL_SPECS];
	u16 owner[MAX_FLOWS];
	unsigned long reusable[BITS_TO_LONGS(MAX_FLOWS)];
	u32 live_bindings, peak_bindings, alloc_miss, collisions;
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
	struct foe_entry *table;
	u32 tb_base, rx_base, rx_count, min_gap, ring_bypass, busy_bypass;
	u32 fault_glo, fault_cache, fault_cfg, fault_cpu, fault_dma, fault_ka;
	u32 fault_header, fault_tx_cpu, fault_tx_dma, cache_syncs, fault_desc, fault_done;
	u32 ppe_busy_samples, tx_busy_samples, mdma_moves, retry_count, retry_ms;
	u32 invalid_ring, cache_fail, held_slots, simulated_ms, last_dma;
	u64 close_ns, late_us;
	bool quick, favor, profile, defer, outstanding, simulate;
	u32 inflight_idx, retire_waits, retire_resumed, retire_timeout;
	__be32 inflight_seq;
	u64 post_cost, reaped_timer, reaped_next, reaped_stop, lag_max_ns, issued_ns;
	u64 samples, q_ns, m_ns, submit_ns, q_max_ns, m_max_ns;
	u64 q_short, m_short, q_slow, m_slow, over_10us;
	u32 cache_waits, cache_rechecks, cache_post, cache_injected;
	bool inject_sync, cold_ring, recovery_wait, recovered, identity_lost, stopped_tx;
	u32 selected, old_published, old_retired;
	u64 old_tx, old_done, old_mdma, old_bytes, old_sw, old_payload;
	const char *reason;
} trial;

/* Always under control with the net hook gone and the timer drained. */
static void release_owners(void)
{
	unsigned int i;

	for (i = MANUAL_SPECS; i < trial.count; i++)
		kfree(trial.flows[i]);
}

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
static void retry_work(struct work_struct *work);
static DECLARE_DELAYED_WORK(cleanup_retry, retry_work);

/* Before the first MDMA completion the MT6890 firmware reports CPU=-1
 * (16 bit), DMA=0. Normalize only the initial empty 4200-entry ring for
 * credit math. Do not write indices, accept other sentinels, or mask resets. */
static u32 ring_cpu(u32 cpu, u32 dma)
{
	if (trial.cold_ring && cpu == 0xffff && !dma && trial.rx_count == 4200)
		return trial.rx_count - 1;
	if (cpu < trial.rx_count)
		trial.cold_ring = false;
	return cpu;
}

static bool same_engine(void)
{
	return trial.table && trial.table == READ_ONCE(ppe_foe_base) &&
	       trial.tb_base && trial.tb_base == fe_read(PPE0_TB_BASE) &&
	       fe_read(PPE0_TB_CFG) == 0x00027fb5 &&
	       trial.rx_base && trial.rx_base == fe_read(MDMA_RX_BASE) &&
	       trial.rx_count > 8 && trial.rx_count == fe_read(MDMA_RX_COUNT);
}

/* Match the MT6890 CAH_CTRL invalidate sequence. Only PPE0, only while
 * idle, under send_lock. Do not change enable, KA mode or PPE1. */
static bool sync_cache(void)
{
	u32 ctl, state;

	/* The busy bit can rise between the pre-check and the invalidation.
	 * Give it a bounded chance to settle. Never pulse over another command. */
	if (read_poll_timeout_atomic(fe_read, state, !(state & PPE0_BUSY),
				     1, 10, false, PPE0_GLO_CFG)) {
		trial.cache_waits++;
		goto fail;
	}
	ctl = fe_read(PPE0_CACHE);
	if (!(ctl & BIT(0)))
		return true;
	if ((ctl & (BIT(8) | BIT(9))) || (fe_read(PPE0_GLO_CFG) & PPE0_BUSY)) {
		trial.cache_waits++;
		goto fail;
	}
	fe_write(PPE0_CACHE, ctl | BIT(9));
	fe_write(PPE0_CACHE, ctl);
	if ((fe_read(PPE0_CACHE) ^ ctl) & (BIT(0) | BIT(8) | BIT(9))) {
		trial.cache_post++;
		goto fail;
	}
	trial.cache_syncs++;
	return true;
fail:
	trial.cache_fail++;
	return false;
}

/* Called with send_lock. Future packets can immediately use Linux egress. */
static void fallback(struct uplink *f, const char *why, const struct tcphdr *th)
{
	trial.enabled = false;
	trial.reason = why;
	trial.fault_flow = f->index + 1;
	trial.fault_ns = ktime_get_ns();
	trial.fault_glo = fe_read(PPE0_GLO_CFG);
	trial.fault_cpu = fe_read(MDMA_RX_CPU);
	trial.fault_dma = fe_read(MDMA_RX_DMA);
	trial.fault_cfg = fe_read(QDMA_CFG);
	trial.fault_cache = fe_read(PPE0_CACHE);
	trial.fault_ka = fe_read(PPE0_KA_REG);
	trial.fault_tx_cpu = fe_read(MDMA_TX_CPU);
	trial.fault_tx_dma = fe_read(MDMA_TX_DMA);
	if (f->slot && same_engine())
		trial.fault_header = READ_ONCE(f->slot->ipv4_hnapt.info_blk1);
	if (th) {
		trial.pending = true;
		trial.fault_desc = fe_read(QDMA_TX_DTX) == tx_address((trial.pending_head + 1) % TX_SLOTS);
		trial.fault_done = fe_read(QDMA_TX_DRX) == tx_address(trial.pending_head);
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
	if (trial.automatic) {
		if (trial.owner[key >> 2] != f->index + 1)
			return false;
	} else {
		for (i = 0; i < trial.count; i++)
			if (trial.flows[i]->published && trial.flows[i]->key == key)
				return false;
	}
	slot = &trial.table[key];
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
	trial.live_bindings++;
	if (trial.live_bindings > trial.peak_bindings)
		trial.peak_bindings = trial.live_bindings;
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
		 * path instead of advancing MDMA. Only acknowledge KA after
		 * full identity validation, then invalidate stale cached state.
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
			if (!sync_cache()) {
				fallback(f, "cache-after-ka", NULL);
				return false;
			}
		}
	} else {
		f->retire_header = hdr;
	}
	return true;
changed:
	f->observed_header = hdr;
	f->changed_word = i;
	f->changed_xor = diff;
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

/* A posted descriptor cannot be retried as a new packet. A few immediate
 * observations avoid a busy delay on short completions. Keep the original
 * slow polls, ordered MMIO reads and all DMA/ownership checks. */
static inline int quick_qdma(u32 expected)
{
	u32 v;
	int i;

	for (i = 0; i < 3; i++) {
		if (fe_read(QDMA_TX_DRX) == expected) {
			trial.q_short++;
			return 0;
		}
	}
	trial.q_slow++;
	return read_poll_timeout_atomic(fe_read, v, v == expected, 1, 200, false, QDMA_TX_DRX);
}

static inline int quick_mdma(u32 previous, u32 *seen)
{
	int i;

	for (i = 0; i < 2; i++) {
		*seen = fe_read(MDMA_RX_DMA);
		if (*seen != previous) {
			trial.m_short++;
			return 0;
		}
	}
	trial.m_slow++;
	return read_poll_timeout_atomic(fe_read, *seen, *seen != previous, 1, 120, false, MDMA_RX_DMA);
}

/* Caller holds send_lock. One owner, one staging frame. The current skb
 * is never retained, only its sequence number and an index into trial. */
static void complete_one(void)
{
	unsigned int head = trial.pending_head, next = (head + 1) % TX_SLOTS;
	unsigned int old = (head + TX_SLOTS - 1) % TX_SLOTS;
	struct qdma_desc *anchor = &trial.mem->tx[old];
	struct uplink *f = trial.flows[trial.inflight_idx];
	struct tcphdr saved = { .seq = trial.inflight_seq };
	u32 value, mdma_before = trial.pending_mdma;
	u64 posted = 0, qdone = 0, ready = 0;
	int err;

	trial.outstanding = false;
	if (trial.profile) {
		posted = ktime_get_ns();
		trial.lag_max_ns = max(trial.lag_max_ns, posted - trial.issued_ns);
	}
	if (trial.defer && unlikely(!same_engine())) {
		fallback(f, "engine-changed", &saved);
		return;
	}
	if (trial.simulate) {
		trial.inject_sync = READ_ONCE(test_cache_defer);
		trial.simulated_ms = min(READ_ONCE(test_quiet_ms), 10000U);
		fallback(f, "simulated-timeout-after-submit", &saved);
		return;
	}
	if (trial.quick)
		err = quick_qdma(tx_address(head));
	else
		err = read_poll_timeout_atomic(fe_read, value, value == tx_address(head),
					       1, 200, false, QDMA_TX_DRX);
	if (trial.profile)
		qdone = ktime_get_ns();
	dma_rmb();
	if (err || fe_read(QDMA_TX_DTX) != tx_address(next) ||
	    !(le32_to_cpu(READ_ONCE(anchor->word[2])) & DESC_CPU) ||
	    le32_to_cpu(READ_ONCE(anchor->word[1])) != tx_address(head)) {
		fallback(f, "qdma-completion-after-submit", &saved);
		return;
	}
	fe_write(QDMA_TX_CRX, tx_address(head));
	trial.need_reclaim = false;
	trial.next = next;
	f->reclaimed++;
	if (trial.profile)
		ready = ktime_get_ns();
	if (trial.quick)
		err = quick_mdma(mdma_before, &value);
	else
		err = read_poll_timeout_atomic(fe_read, value, value != mdma_before,
					       1, 120, false, MDMA_RX_DMA);
	if (trial.profile) {
		u64 done = ktime_get_ns(), q = qdone - posted, m = done - ready;

		trial.samples++;
		trial.q_ns += q;
		trial.m_ns += m;
		trial.submit_ns += trial.post_cost + done - posted;
		trial.q_max_ns = max(q, trial.q_max_ns);
		trial.m_max_ns = max(m, trial.m_max_ns);
		trial.over_10us += q + m > 10000;
	}
	if (err || value != (mdma_before + 1 == trial.rx_count ? 0 : mdma_before + 1)) {
		fallback(f, "mdma-progress-after-submit", &saved);
		return;
	}
	account_mdma(f, trial.pending_bytes);
	return;
}

/* No rearming from the timer. If another packet never arrives (FIN,
 * sparse traffic or a stopped client), a pending descriptor is still
 * checked independently. The stop path synchronizes before freeing DMA. */
static void completion_tick(struct timer_list *unused)
{
	spin_lock(&send_lock);
	if (trial.outstanding) {
		trial.reaped_timer++;
		complete_one();
	}
	spin_unlock(&send_lock);
}

static void flush_outstanding(void)
{
	if (trial.outstanding) {
		trial.reaped_stop++;
		complete_one();
	}
}

static bool submit_frame(struct uplink *f, unsigned int length,
			 const struct tcphdr *th)
{
	unsigned int head = trial.next, next = (head + 1) % TX_SLOTS;
	unsigned int old = (head + TX_SLOTS - 1) % TX_SLOTS;
	struct qdma_desc *desc = &trial.mem->tx[head];
	u32 cpu = fe_read(MDMA_RX_CPU), mdma_before = fe_read(MDMA_RX_DMA);
	u32 gap;
	u64 begun = 0;

	if (trial.profile)
		begun = ktime_get_ns();

	cpu = ring_cpu(cpu, mdma_before);
	if (trial.cold_ring && cpu == 0xffff && mdma_before == 1) {
		/* The first completion may precede the modem's credit return. */
		trial.ring_bypass++;
		return false;
	}
	if (cpu >= trial.rx_count || mdma_before >= trial.rx_count) {
		trial.invalid_ring++;
		fallback(f, "mdma-invalid", NULL);
		return false;
	}
	gap = cpu >= mdma_before ? cpu - mdma_before : trial.rx_count - mdma_before + cpu;
	trial.min_gap = min(trial.min_gap, gap);
	if (gap < 8) {
		trial.ring_bypass++;
		return false;
	}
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
	if (trial.profile)
		trial.issued_ns = ktime_get_ns();
	fe_write(QDMA_TX_CTX, tx_address(next));
	f->submitted++;
	trial.inflight_idx = f->index;
	trial.inflight_seq = th->seq;
	trial.simulate = !f->index && trial.fault_after && f->submitted == trial.fault_after;
	trial.outstanding = true;
	if (trial.defer && !timer_pending(&completion_timer))
		mod_timer(&completion_timer, jiffies + 1);
	if (trial.profile)
		trial.post_cost = ktime_get_ns() - begun;
	if (!trial.defer)
		complete_one();
	return true;
}

/* Private entry failure or terminal traffic: other connections can still
 * use the ring. Post-submit failures always go through fallback() instead. */
static void disable_flow(struct uplink *f, const char *why)
{
	unsigned int i;

	f->disabled_ns = ktime_get_ns();
	f->disabled = why;
	if (trial.automatic) {
		schedule_work(&retire);
		return;
	}
	for (i = 0; i < trial.count; i++)
		if (!trial.flows[i]->disabled)
			break;
	if (i == trial.count && !trial.automatic) {
		trial.enabled = false;
		trial.reason = trial.count == 1 ? why : "all-flows-inactive";
	}
	schedule_work(&retire);
}

/* Local pfifo_fast band only. Never rewrite DSCP, marks, queue mappings or
 * offload a UDP datagram. A shared, bounded budget protects ordinary flows.
 * Called outside send_lock: small packets do not wait for the TX ring. */
static bool reserve_udp(void)
{
	unsigned long now = jiffies, old = atomic_long_read(&udp_next);
	unsigned long step = max_t(unsigned long, 1, DIV_ROUND_UP(HZ, 250));
	unsigned long base = time_before(old, now) ? now : old;

	if (time_after(base, now + 7 * step) ||
	    atomic_long_cmpxchg(&udp_next, old, base + step) != old) {
		atomic64_inc(&fast_limited);
		return false;
	}
	return true;
}

static void prioritize_small(struct sk_buff *skb, const struct iphdr *ip,
			     int offset, bool ack)
{
	const struct Qdisc *q;
	struct net_device *in;
	bool dns = false;

	if (!READ_ONCE(trial.enabled) || skb->priority || (ip->tos & 0xfc) ||
	    !q10_ppe_uplink_ready(trial.channel))
		return;
	in = dev_get_by_index_rcu(&init_net, skb->skb_iif);
	if (!in || (in != trial.lan && netdev_master_upper_dev_get_rcu(in) != trial.lan))
		return;
	q = rcu_dereference(trial.wan->qdisc);
	if (!q || !q->ops || strcmp(q->ops->id, "pfifo_fast") ||
	    rcu_access_pointer(trial.wan->tcx_egress))
		return;
	if (!ack) {
		struct udphdr hd, *u;
		unsigned int len = ntohs(ip->tot_len);

		if (len < sizeof(*ip) + sizeof(hd) + 1 || len > skb->len - offset)
			return;
		u = skb_header_pointer(skb, offset + sizeof(*ip), sizeof(hd), &hd);
		if (!u || ntohs(u->len) != len - sizeof(*ip) ||
		    u->dest == htons(443) || u->dest == htons(123) ||
		    !u->source || !u->dest)
			return;
		dns = u->dest == htons(53);
		if (!dns) {
			struct nf_conntrack_tuple reverse = {};
			struct nf_conntrack_tuple_hash *h;
			struct nf_conn *ct;
			bool ok;

			/* Require a real reply on this exact translated tuple. */
			reverse.src.l3num = NFPROTO_IPV4;
			reverse.src.u3.ip = ip->daddr;
			reverse.dst.u3.ip = ip->saddr;
			reverse.src.u.udp.port = u->dest;
			reverse.dst.u.udp.port = u->source;
			reverse.dst.protonum = IPPROTO_UDP;
			h = nf_conntrack_find_get(&init_net, &nf_ct_zone_dflt, &reverse);
			if (!h)
				return;
			ct = nf_ct_tuplehash_to_ctrack(h);
			ok = NF_CT_DIRECTION(h) == IP_CT_DIR_REPLY && nf_ct_is_confirmed(ct) &&
			     !nf_ct_is_dying(ct) && !nfct_help(ct) && !READ_ONCE(ct->mark) &&
			     (READ_ONCE(ct->status) & (IPS_SEEN_REPLY | IPS_NAT_MASK |
				 IPS_HELPER | IPS_EXPECTED)) == (IPS_SEEN_REPLY | IPS_SRC_NAT);
			nf_ct_put(ct);
			if (!ok)
				return;
		}
		if (!reserve_udp())
			return;
	}
	skb->priority = 6;
	if (ack)
		atomic64_inc(&fast_ack);
	else if (dns)
		atomic64_inc(&fast_dns);
	else
		atomic64_inc(&fast_udp);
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
	    ip->ttl == 255)
		return NF_ACCEPT;
	if (ip->protocol == IPPROTO_UDP) {
		if (trial.favor && ntohs(ip->tot_len) <= 256)
			prioritize_small(skb, ip, offset, false);
		return NF_ACCEPT;
	}
	if (ip->protocol != IPPROTO_TCP)
		return NF_ACCEPT;
	th = skb_header_pointer(skb, offset + sizeof(ip_buf), sizeof(th_buf), &th_buf);
	if (!th || th->doff < 5 || th->syn || (!th->ack && !th->rst))
		return NF_ACCEPT;
	closing = th->fin || th->rst;
	length = ntohs(ip->tot_len);
	headers = sizeof(ip_buf) + th->doff * 4;
	if (trial.favor && !closing && length == headers && th->ack && !th->urg && !th->psh &&
	    (th->dest == htons(443) || th->dest == htons(80)) && length <= skb->len - offset)
		prioritize_small(skb, ip, offset, true);
	if (length < headers || (!closing && length == headers) ||
	    length > ETH_DATA_LEN || offset > skb->len || length > skb->len - offset)
		return NF_ACCEPT;
	if (trial.automatic && th->dest != htons(443))
		return NF_ACCEPT;
	in = dev_get_by_index_rcu(&init_net, skb->skb_iif);
	if (!in || (in != trial.lan && netdev_master_upper_dev_get_rcu(in) != trial.lan))
		return NF_ACCEPT;
	spin_lock(&send_lock);
	if (trial.outstanding) {
		trial.reaped_next++;
		complete_one();
	}
	/* Automatic flows have their translated tuple before publication.
	 * Check the candidate directly, then still verify conntrack identity. */
	if (trial.automatic) {
		u16 id = trial.owner[hash_key(ip, th) >> 2];

		i = id ? id - 1 : trial.count;
	} else {
		i = 0;
	}
	for (; i < trial.count; i = trial.automatic ? trial.count : i + 1) {
		f = trial.flows[i];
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
		else if (!same_engine())
			fallback(f, "engine-changed", NULL);
		else if (fe_read(PPE0_GLO_CFG) & PPE0_BUSY)
			trial.busy_bypass++;
		else if (!f->slot && !publish_foe(f, ip, th)) {
			trial.slot_reject++;
			disable_flow(f, "ppe0-slot-unavailable");
		} else if (!owns_slot(f, true)) {
			if (trial.enabled)
				disable_flow(f, "ppe0-slot-changed");
		} else if (make_frame(skb, offset, length))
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
static bool retire_slot(struct uplink *f, bool closing)
{
	u32 *header;
	unsigned int delayed = 0;

	while (f->sync_pending || f->retire_attempts < 3) {
		/* Serialize invalidate + cache barrier with doorbells on other keys.
		 * A concurrent fallback hands the whole transaction to close_hardware. */
		spin_lock_bh(&send_lock);
		flush_outstanding();
		if (!closing && !trial.enabled) {
			spin_unlock_bh(&send_lock);
			return false;
		}
		if (fe_read(PPE0_GLO_CFG) & PPE0_BUSY) {
			/* This flow is disabled and cannot be reused while its
			 * pointer is retained. Let other flows and ACKs progress.
			 * The closing path has its own quiet/retry state machine. */
			spin_unlock_bh(&send_lock);
			if (closing)
				return false;
			if (delayed >= 3) {
				trial.retire_timeout++;
				return false;
			}
			trial.retire_waits++;
			delayed++;
			usleep_range(150, 300);
			continue;
		}
		if (!same_engine() || f->slot != &trial.table[f->key]) {
			trial.identity_lost = true;
			goto unsafe;
		}
		header = &f->slot->ipv4_hnapt.info_blk1;
		f->final_header = READ_ONCE(*header);
		if (f->sync_pending) {
			/* A private zero written by this transaction is not a new
			 * BIND. Validate the body again without rewriting any word. */
			const u32 *live = (const u32 *)f->slot;
			const u32 *expected = (const u32 *)&f->expected;
			unsigned int w;

			if (f->final_header)
				goto unsafe;
			dma_rmb();
			for (w = 1; w < sizeof(f->expected) / sizeof(u32); w++) {
				u32 diff = READ_ONCE(live[w]) ^ expected[w];

				if (diff) {
					f->changed_word = w;
					f->changed_xor = diff;
					goto unsafe;
				}
			}
			dma_rmb();
			if (READ_ONCE(*header))
				goto unsafe;
			trial.cache_rechecks++;
		} else {
			if (!owns_slot(f, false))
				goto unsafe;
			f->retire_attempts++;
			WRITE_ONCE(*header, 0);
			mb();
			f->sync_pending = true;
		}
		if (trial.inject_sync && !trial.cache_injected) {
			trial.cache_injected++;
			spin_unlock_bh(&send_lock);
			return false;
		}
		if (!sync_cache()) {
			spin_unlock_bh(&send_lock);
			/* The validity word has been cleared. Leave sync_pending
			 * and owner[] intact. No flow can reuse this bucket until
			 * identity, barrier and both readbacks have succeeded. */
			if (closing)
				return false;
			if (delayed >= 3) {
				trial.retire_timeout++;
				return false;
			}
			trial.retire_waits++;
			delayed++;
			usleep_range(150, 300);
			continue;
		}
		f->sync_pending = false;
		spin_unlock_bh(&send_lock);
		usleep_range(150, 250);
		if (!same_engine())
			goto changed;
		f->retire_readback = READ_ONCE(*header);
		if (f->retire_attempts == 1)
			f->first_readback = f->retire_readback;
		if (!f->retire_readback) {
			usleep_range(250, 400);
			if (!same_engine())
				goto changed;
			dma_rmb();
			f->retire_readback = READ_ONCE(*header);
		}
		f->final_header = f->retire_readback;
		if (!f->final_header) {
			if (delayed)
				trial.retire_resumed++;
			f->slot_retired = true;
			spin_lock_bh(&send_lock);
			if (trial.live_bindings)
				trial.live_bindings--;
			spin_unlock_bh(&send_lock);
			if (f->disabled_ns)
				trial.max_retire_us = max_t(u64, trial.max_retire_us,
					div_u64(ktime_get_ns() - f->disabled_ns, 1000));
			return true;
		}
	}
	trial.dirty = true;
	return true;
unsafe:
	spin_unlock_bh(&send_lock);
	trial.dirty = true;
	return true;
changed:
	trial.identity_lost = trial.dirty = true;
	return true;
}

/* Keep DMA, table identities and module reference until quiescence. No
 * restart, busy-loop, register reset or speculative release during a stall.
 * Even when the userspace lease ends we can still finish cleanup safely. */
static void defer_close(void)
{
	static const u32 delays[] = { 100, 250, 500, 1000, 2000, 4000, 8000, 15000, 30000 };
	unsigned int i;

	trial.recovery_wait = trial.quiet_failed = true;
	trial.pinned = !!(fe_read(QDMA_CFG) & (QDMA_TX_BUSY | QDMA_TX_ENABLE));
	trial.held_slots = 0;
	for (i = 0; i < trial.count; i++) {
		struct uplink *f = trial.flows[i];

		if (!f->slot)
			continue;
		trial.held_slots++;
		if (same_engine())
			f->final_header = READ_ONCE(f->slot->ipv4_hnapt.info_blk1);
	}
	trial.retry_ms = delays[min_t(unsigned int, trial.retry_count, ARRAY_SIZE(delays) - 1)];
	mod_delayed_work(system_wq, &cleanup_retry, msecs_to_jiffies(trial.retry_ms));
}

static void finish_close(void)
{
	unsigned int i;

	if (!same_engine()) {
		trial.identity_lost = trial.dirty = true;
		/* No access to the replaced table. Keep the DMA allocation if TX
		 * ownership cannot be established after a device reconfiguration. */
		trial.pinned = true;
		trial.recovery_wait = false;
		return;
	}
	if (!pipeline_quiet())
		return defer_close();
	trial.mdma_end = fe_read(MDMA_RX_DMA);
	trial.mdma_cpu_end = fe_read(MDMA_RX_CPU);
	if (trial.mdma_end != trial.last_dma || ring_cpu(trial.mdma_cpu_end, trial.mdma_end) >= trial.rx_count ||
	    (fe_read(QDMA_CFG) & (QDMA_TX_BUSY | QDMA_TX_ENABLE)))
		return defer_close();
	/* After TX has stopped, a missing completion cannot be assumed to
	 * have returned ownership. Retire owned slots but inhibit re-arm. */
	if (trial.pending && trial.need_reclaim && !reclaim_pending())
		trial.dirty = true;
	if (trial.pending && !trial.late_mdma &&
	    trial.mdma_end == (trial.pending_mdma + 1) % trial.rx_count) {
		account_mdma(trial.flows[trial.fault_flow - 1], trial.pending_bytes);
		trial.late_mdma = true;
		trial.late_us = div_u64(ktime_get_ns() - trial.fault_ns, 1000);
	}
	for (i = 0; i < trial.count; i++) {
		struct uplink *f = trial.flows[i];

		if (f->slot) {
			if (!retire_slot(f, true))
				return defer_close();
			f->slot = NULL;
		}
	}
	if ((fe_read(QDMA_CFG) & (QDMA_TX_BUSY | QDMA_TX_ENABLE)) ||
	    (fe_read(PPE0_GLO_CFG) & PPE0_BUSY))
		return defer_close();
	for (i = 0; i < ARRAY_SIZE(saved_offsets); i++)
		fe_write(saved_offsets[i], trial.saved[i]);
	fe_write(QDMA_CFG, trial.cfg);
	trial.held_slots = trial.retry_ms = 0;
	trial.pinned = trial.quiet_failed = trial.recovery_wait = false;
	trial.cleanup_us = div_u64(ktime_get_ns() -
			(trial.fault_ns ?: trial.close_ns), 1000);
	if (!qdma_idle()) {
		trial.pinned = trial.dirty = true;
		return;
	}
	trial.recovered = trial.retry_count && !trial.dirty;
	dma_free_coherent(ppe_dev, sizeof(*trial.mem), trial.mem, trial.bus);
	trial.mem = NULL;
	if (trial.module_ref) {
		trial.module_ref = false;
		module_put(THIS_MODULE);
	}
}

static void close_hardware(void)
{
	u32 value;

	if (!trial.mem || trial.stopped_tx)
		return;
	timer_delete_sync(&completion_timer);
	spin_lock_bh(&send_lock);
	flush_outstanding();
	spin_unlock_bh(&send_lock);
	trial.stopped_tx = true;
	trial.close_ns = ktime_get_ns();
	if (trial.pending)
		drain_submission();
	fe_write(QDMA_CFG, trial.cfg & ~QDMA_TX_ENABLE);
	trial.last_dma = fe_read(MDMA_RX_DMA);
	if (read_poll_timeout(fe_read, value, !(value & (QDMA_TX_BUSY | QDMA_TX_ENABLE)),
			      20, 5000, false, QDMA_CFG)) {
		trial.tx_busy_samples++;
		return defer_close();
	}
	finish_close();
}

static void retry_work(struct work_struct *work)
{
	mutex_lock(&control);
	if (trial.recovery_wait && trial.mem) {
		trial.retry_count++;
		finish_close();
	}
	mutex_unlock(&control);
}

static void retire_work(struct work_struct *work)
{
	unsigned int i;

	mutex_lock(&control);
	for (i = 0; i < MAX_FLOWS; i++) {
		struct uplink *f;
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
		f = trial.flows[i];
		ready = f->disabled && f->slot;
		if (f->disabled && !f->published) {
			f->reusable = true;
			__set_bit(i, trial.reusable);
		}
		spin_unlock_bh(&send_lock);
		/* No further sends can touch this entry. Other keys stay live. */
		if (ready) {
			if (!retire_slot(f, false)) {
				spin_lock_bh(&send_lock);
				flush_outstanding();
				if (trial.enabled)
					fallback(f, "busy-before-retire", NULL);
				spin_unlock_bh(&send_lock);
				close_hardware();
				break;
			}
			spin_lock_bh(&send_lock);
			f->slot = NULL;
			f->reusable = f->slot_retired;
			if (f->reusable)
				__set_bit(i, trial.reusable);
			if (trial.dirty)
				flush_outstanding();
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
				struct uplink *f;

				if (i && !(i & 15)) {
					spin_unlock_bh(&send_lock);
					cond_resched();
					spin_lock_bh(&send_lock);
					if (!trial.enabled)
						break;
				}
				f = trial.flows[i];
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

	if (trial.wan || trial.mem || trial.recovery_wait || trial.pinned || trial.dirty || !qdma_idle())
		return -EBUSY;
	if (!q10_ppe_uplink_ready(channel) || !READ_ONCE(ppe_foe_base) || !fe_read(PPE0_TB_BASE) ||
	    fe_read(PPE0_TB_CFG) != 0x00027fb5 || !fe_read(MDMA_RX_BASE) || !fe_read(MDMA_RX_COUNT))
		return -EAGAIN;
	/* Do not start another trial on a stalled PPE. Keep the old
	 * diagnostics available and leave Linux forwarding in control. */
	if (read_poll_timeout(fe_read, value, !(value & PPE0_BUSY),
			      20, 2000, false, PPE0_GLO_CFG))
		return -EBUSY;
	release_owners();
	memset(&trial, 0, sizeof(trial));
	for (i = 0; i < MANUAL_SPECS; i++) {
		trial.flows[i] = &trial.initial[i];
		trial.initial[i].index = i;
	}
	trial.table = READ_ONCE(ppe_foe_base);
	trial.tb_base = fe_read(PPE0_TB_BASE);
	trial.rx_base = fe_read(MDMA_RX_BASE);
	trial.rx_count = trial.min_gap = fe_read(MDMA_RX_COUNT);
	trial.mdma_start = fe_read(MDMA_RX_DMA);
	trial.mdma_cpu_start = fe_read(MDMA_RX_CPU);
	trial.cold_ring = trial.mdma_cpu_start == 0xffff && !trial.mdma_start && trial.rx_count == 4200;
	if (!same_engine() || trial.mdma_start >= trial.rx_count ||
	    ring_cpu(trial.mdma_cpu_start, trial.mdma_start) >= trial.rx_count)
		return -EAGAIN;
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
	trial.defer = READ_ONCE(deferred);
	trial.quick = READ_ONCE(quick_poll);
	trial.favor = !count && READ_ONCE(favor_small);
	trial.profile = READ_ONCE(profile_wait);
	atomic64_set(&fast_ack, 0);
	atomic64_set(&fast_udp, 0);
	atomic64_set(&fast_dns, 0);
	atomic64_set(&fast_limited, 0);
	atomic_long_set(&udp_next, jiffies);
	trial.resident = !seconds;
	if (trial.resident)
		seconds = RESIDENT_GRACE;
	trial.count = count;
	for (i = 0; i < count; i++) {
		struct nf_conntrack_tuple *t = &trial.flows[i]->original;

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
		struct uplink *f = trial.flows[i];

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
		seq_printf(s, "fault_tx_head=%u fault_desc=%u fault_done=%u unreclaimed=%u fault_mdma_before=%u fault_dtx=%08x fault_drx=%08x\n",
			   trial.pending_head, trial.fault_desc, trial.fault_done, trial.need_reclaim,
			   trial.pending_mdma, trial.dtx, trial.drx);
	seq_printf(s, "submitted=%llu reclaimed=%llu mdma_seen=%llu hw_ip_bytes=%llu software=%llu software_payload_bytes=%llu software_same_seq=%llu\n",
		   submitted, reclaimed, mdma, bytes, software, payload, same);
	seq_printf(s, "mdma_start=%u mdma_end=%u mdma_cpu_start=%u mdma_cpu_end=%u qdma_idle=%u ppe0_busy=%u\n",
		   trial.mdma_start, trial.mdma_end, trial.mdma_cpu_start,
		   trial.mdma_cpu_end, qdma_idle(), !!(fe_read(PPE0_GLO_CFG) & PPE0_BUSY));
	seq_printf(s, "recovery_wait=%u held_slots=%u retry_count=%u retry_ms=%u recovered=%u identity_lost=%u simulated_ms=%u late_us=%llu wait_ms=%llu\n",
		   trial.recovery_wait, trial.held_slots, trial.retry_count, trial.retry_ms,
		   trial.recovered, trial.identity_lost, trial.simulated_ms, trial.late_us,
		   trial.recovery_wait ? div_u64(ktime_get_ns() - trial.close_ns, 1000000) : 0ULL);
	seq_printf(s, "ppe_busy_samples=%u tx_busy_samples=%u mdma_moves=%u invalid_ring=%u min_gap=%u ring_bypass=%u busy_bypass=%u cache_syncs=%u cache_fail=%u\n",
		   trial.ppe_busy_samples, trial.tx_busy_samples, trial.mdma_moves, trial.invalid_ring,
		   trial.min_gap, trial.ring_bypass, trial.busy_bypass, trial.cache_syncs, trial.cache_fail);
	seq_printf(s, "retire_waits=%u retire_resumed=%u retire_timeout=%u\n",
		   trial.retire_waits, trial.retire_resumed, trial.retire_timeout);
	seq_printf(s, "deferred=%u outstanding=%u reaped_next=%llu reaped_timer=%llu reaped_stop=%llu lag_max_ns=%llu\n",
		   trial.defer, trial.outstanding, trial.reaped_next, trial.reaped_timer,
		   trial.reaped_stop, trial.lag_max_ns);
	seq_printf(s, "quick_poll=%u favor_small=%u profile_wait=%u wait_samples=%llu q_ns=%llu m_ns=%llu submit_ns=%llu q_max_ns=%llu m_max_ns=%llu over_10us=%llu\n",
		   trial.quick, trial.favor, trial.profile, trial.samples, trial.q_ns,
		   trial.m_ns, trial.submit_ns, trial.q_max_ns, trial.m_max_ns, trial.over_10us);
	seq_printf(s, "q_short=%llu q_slow=%llu m_short=%llu m_slow=%llu fast_ack=%lld fast_udp=%lld fast_dns=%lld fast_limited=%lld\n",
		   trial.q_short, trial.q_slow, trial.m_short, trial.m_slow, atomic64_read(&fast_ack),
		   atomic64_read(&fast_udp), atomic64_read(&fast_dns), atomic64_read(&fast_limited));
	seq_printf(s, "cache_waits=%u cache_post=%u cache_injected=%u cache_rechecks=%u\n",
		   trial.cache_waits, trial.cache_post, trial.cache_injected, trial.cache_rechecks);
	seq_printf(s, "rx_count=%u rx_cpu=%u rx_dma=%u tx_cpu=%u tx_dma=%u ppe0_reg=%08x cache_reg=%08x qdma_reg=%08x\n",
		   fe_read(MDMA_RX_COUNT), fe_read(MDMA_RX_CPU), fe_read(MDMA_RX_DMA),
		   fe_read(MDMA_TX_CPU), fe_read(MDMA_TX_DMA), fe_read(PPE0_GLO_CFG),
		   fe_read(PPE0_CACHE), fe_read(QDMA_CFG));
	if (trial.fault_ns)
		seq_printf(s, "fault_ppe_reg=%08x fault_cache_reg=%08x fault_ka_reg=%08x fault_qdma_reg=%08x fault_rx_cpu=%u fault_rx_dma=%u fault_tx_cpu=%u fault_tx_dma=%u fault_header=%08x\n",
			   trial.fault_glo, trial.fault_cache, trial.fault_ka, trial.fault_cfg,
			   trial.fault_cpu, trial.fault_dma, trial.fault_tx_cpu, trial.fault_tx_dma, trial.fault_header);
	seq_printf(s, "hash_buckets=%u live_bindings=%u peak_bindings=%u alloc_miss=%u collisions=%u detail_limit=%u\n",
		   MAX_FLOWS, trial.live_bindings, trial.peak_bindings, trial.alloc_miss, trial.collisions, REPORT_FLOWS);
	for (i = 0; i < trial.count; i++) {
		struct uplink *f;

		if (i == REPORT_FLOWS) {
			if (trial.fault_flow <= REPORT_FLOWS)
				break;
			i = trial.fault_flow - 1;
		} else if (i > REPORT_FLOWS) {
			break;
		}
		f = trial.flows[i];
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
	struct flow_spec spec[MANUAL_SPECS] = {};
	char *args[3 + 4 * MANUAL_SPECS], *arg;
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
	timer_setup(&completion_timer, completion_tick, 0);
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
	timer_delete_sync(&completion_timer);
	cancel_work_sync(&retire);
	cancel_delayed_work_sync(&cleanup_retry);
	release_owners();
	iounmap(fe);
	put_device(ppe_dev);
}

module_init(flow_init);
module_exit(flow_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("73.0");
MODULE_DESCRIPTION("COMPAL Q10 automatic TCP QDMA with supervised resident mode");
