// SPDX-License-Identifier: GPL-2.0-only
#include <linux/capability.h>
#include <linux/device.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/etherdevice.h>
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
#include <net/pkt_sched.h>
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
#define MAX_FRAMES 1024
#define TRIAL_SECONDS 60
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

static struct flow_trial {
	struct net_device *wan, *lan;
	struct nf_hook_ops hook;
	struct nf_conntrack_tuple original;
	struct qdma_memory *mem;
	struct foe_entry *slot;
	struct foe_entry expected;
	u32 observed_header, timestamp_updates, changed_word, changed_xor;
	u32 ka_updates, ka_cleared, retire_header, retire_readback, retire_attempts;
	bool slot_retired;
	dma_addr_t bus;
	u32 cfg, saved[ARRAY_SIZE(saved_offsets)], tx, key, header, cookie;
	u32 channel, next, fault_after, submitted, reclaimed, mdma_seen, hw_bytes;
	u32 software, software_bytes, same_seq_software, mdma_start, mdma_end;
	u32 mdma_cpu_start, mdma_cpu_end;
	unsigned long deadline;
	__be32 snat_addr, fault_seq;
	__be16 snat_port;
	bool enabled, pinned, fault_recorded, module_ref;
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
static void fallback(const char *why, const struct tcphdr *th)
{
	trial.enabled = false;
	trial.reason = why;
	if (th) {
		trial.fault_seq = th->seq;
		trial.fault_recorded = true;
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

static bool publish_foe(const struct iphdr *ip, const struct tcphdr *th)
{
	struct foe_entry entry = {}, *slot;
	struct _ipv4_hnapt *a = &entry.ipv4_hnapt;
	unsigned int i;
	u32 key = hash_key(ip, th);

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
	trial.header = trial.observed_header = a->info_blk1;
	memcpy(&trial.expected, &entry, sizeof(entry));
	trial.key = key;
	trial.slot = slot;
	WRITE_ONCE(slot->ipv4_hnapt.info_blk1, trial.header);
	return true;
}

/* A static BIND may update the timestamp and KA. Bit 14 (MC) is immutable.
 * Check every other word, including both tuples and the MDMA destination.
 * Re-read the header around the body to detect replacement during inspection. */
static bool owns_slot(bool report)
{
	const u32 *live = (const u32 *)trial.slot;
	const u32 *wanted = (const u32 *)&trial.expected;
	u32 hdr = READ_ONCE(trial.slot->ipv4_hnapt.info_blk1);
	u32 diff = (hdr ^ trial.header) & ~BIND_MUTABLE;
	unsigned int i = 0;

	if (diff)
		goto changed;
	dma_rmb();
	for (i = 1; i < sizeof(trial.expected) / sizeof(u32); i++) {
		diff = READ_ONCE(live[i]) ^ wanted[i];
		if (diff)
			goto changed;
	}
	dma_rmb();
	hdr = READ_ONCE(trial.slot->ipv4_hnapt.info_blk1);
	i = 0;
	diff = (hdr ^ trial.header) & ~BIND_MUTABLE;
	if (diff)
		goto changed;
	if (report) {
		u32 delta = hdr ^ trial.observed_header;

		if (delta & BIND_TIMESTAMP)
			trial.timestamp_updates++;
		if (delta & BIND_KA)
			trial.ka_updates++;
		trial.observed_header = hdr;
		/* The next hit on a KA-marked entry can take the keepalive
		 * path instead of advancing MDMA. This entry is private and
		 * uncached. Only acknowledge KA after full identity validation.
		 * Never modify the global KA mode or the downlink table. */
		if (hdr & BIND_KA) {
			WRITE_ONCE(trial.slot->ipv4_hnapt.info_blk1, hdr & ~BIND_KA);
			dma_wmb();
			hdr = READ_ONCE(trial.slot->ipv4_hnapt.info_blk1);
			diff = (hdr ^ trial.header) & ~BIND_TIMESTAMP;
			if (diff)
				goto changed;
			trial.ka_cleared++;
			trial.observed_header = hdr;
		}
	} else {
		trial.retire_header = hdr;
	}
	return true;
changed:
	if (report) {
		trial.observed_header = hdr;
		trial.changed_word = i;
		trial.changed_xor = diff;
	}
	return false;
}

/* Recheck the exact original connection and its translated tuple. */
static bool translated_flow(const struct iphdr *ip, const struct tcphdr *th)
{
	const struct nf_conntrack_tuple *reply;
	struct nf_conntrack_tuple_hash *h;
	struct nf_conn *ct;
	u32 id;
	bool ok;

	h = nf_conntrack_find_get(&init_net, &nf_ct_zone_dflt, &trial.original);
	if (!h)
		return false;
	ct = nf_ct_tuplehash_to_ctrack(h);
	reply = &ct->tuplehash[IP_CT_DIR_REPLY].tuple;
	id = nf_ct_get_id(ct);
	ok = !nf_ct_is_dying(ct) && (READ_ONCE(ct->status) & IPS_ASSURED) &&
	     (READ_ONCE(ct->status) & IPS_NAT_MASK) == IPS_SRC_NAT && !READ_ONCE(ct->mark) &&
	     READ_ONCE(ct->proto.tcp.state) == TCP_CONNTRACK_ESTABLISHED &&
	     reply->dst.u3.ip == ip->saddr && reply->dst.u.tcp.port == th->source &&
	     reply->src.u3.ip == ip->daddr && reply->src.u.tcp.port == th->dest &&
	     (!trial.snat_port || (trial.cookie == id && trial.snat_addr == ip->saddr &&
				   trial.snat_port == th->source));
	if (ok && !trial.snat_port) {
		trial.snat_addr = ip->saddr;
		trial.snat_port = th->source;
		trial.cookie = id;
	}
	nf_ct_put(ct);
	return ok;
}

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

static bool submit_frame(unsigned int length, const struct tcphdr *th)
{
	unsigned int head = trial.next, next = (head + 1) % TX_SLOTS;
	unsigned int old = (head + TX_SLOTS - 1) % TX_SLOTS;
	struct qdma_desc *desc = &trial.mem->tx[head], *anchor = &trial.mem->tx[old];
	u32 value, mdma_before = fe_read(MDMA_RX_DMA);
	int err;

	if (fe_read(QDMA_TX_DTX) != tx_address(head) ||
	    fe_read(QDMA_TX_DRX) != tx_address(old)) {
		fallback("ring-before-submit", NULL);
		return false;
	}
	desc->word[0] = cpu_to_le32(trial.bus + offsetof(struct qdma_memory, frame));
	desc->word[3] = cpu_to_le32(BIT(30) | (3 << 8));
	dma_wmb();
	WRITE_ONCE(desc->word[2], cpu_to_le32(DESC_LAST | (length << 8)));
	dma_wmb();
	fe_write(QDMA_TX_CTX, tx_address(next));
	trial.submitted++;
	/* Fault mode simulates an unavailable completion immediately after
	 * a real doorbell write. Never re-inject this possibly transmitted skb. */
	if (trial.fault_after && trial.submitted == trial.fault_after) {
		fallback("simulated-timeout-after-submit", th);
		return true;
	}
	err = read_poll_timeout_atomic(fe_read, value, value == tx_address(head),
				       1, 200, false, QDMA_TX_DRX);
	dma_rmb();
	if (err || fe_read(QDMA_TX_DTX) != tx_address(next) ||
	    !(le32_to_cpu(READ_ONCE(anchor->word[2])) & DESC_CPU) ||
	    le32_to_cpu(READ_ONCE(anchor->word[1])) != tx_address(head)) {
		fallback("qdma-completion-after-submit", th);
		return true;
	}
	fe_write(QDMA_TX_CRX, tx_address(head));
	trial.next = next;
	trial.reclaimed++;
	err = read_poll_timeout_atomic(fe_read, value, value != mdma_before,
				       1, 120, false, MDMA_RX_DMA);
	if (err) {
		fallback("mdma-progress-after-submit", th);
		return true;
	}
	trial.mdma_seen++;
	trial.hw_bytes += length - ETH_HLEN;
	if (trial.submitted == MAX_FRAMES)
		fallback("frame-limit", NULL);
	return true;
}

static unsigned int flow_egress(void *priv, struct sk_buff *skb,
				const struct nf_hook_state *state)
{
	struct net_device *in;
	struct iphdr ip_buf, *ip;
	struct tcphdr th_buf, *th;
	int offset = skb_network_offset(skb);
	unsigned int length, headers;
	bool taken = false;

	if (offset < 0 || !skb->skb_iif || skb->mark || skb->encapsulation || skb_is_gso(skb) ||
	    skb->protocol != htons(ETH_P_IP))
		return NF_ACCEPT;
	ip = skb_header_pointer(skb, offset, sizeof(ip_buf), &ip_buf);
	if (!ip || ip->ihl != 5 || ip->version != 4 || ip_is_fragment(ip) ||
	    ip->protocol != IPPROTO_TCP || ip->daddr != trial.original.dst.u3.ip || ip->ttl == 255)
		return NF_ACCEPT;
	th = skb_header_pointer(skb, offset + sizeof(ip_buf), sizeof(th_buf), &th_buf);
	if (!th || th->dest != trial.original.dst.u.tcp.port || th->doff < 5 || !th->ack || th->syn || th->fin || th->rst)
		return NF_ACCEPT;
	length = ntohs(ip->tot_len);
	headers = sizeof(ip_buf) + th->doff * 4;
	if (length <= headers || length > ETH_DATA_LEN || offset > skb->len || length > skb->len - offset)
		return NF_ACCEPT;
	in = dev_get_by_index_rcu(&init_net, skb->skb_iif);
	if (!in || (in != trial.lan && netdev_master_upper_dev_get_rcu(in) != trial.lan))
		return NF_ACCEPT;
	spin_lock(&send_lock);
	if (!translated_flow(ip, th))
		goto done;
	if (trial.enabled) {
		if (!plain_egress(trial.wan))
			fallback("egress-policy", NULL);
		else if (!netif_carrier_ok(trial.wan) || !netif_running(trial.wan))
			fallback("wan-link", NULL);
		else if (!trial.slot && !publish_foe(ip, th))
			fallback("ppe0-slot-unavailable", NULL);
		else if (!owns_slot(true))
			fallback("ppe0-slot-changed", NULL);
		else if (make_frame(skb, offset, length))
			taken = submit_frame(length + ETH_HLEN, th);
	}
	if (!taken) {
		trial.software++;
		trial.software_bytes += length - headers;
		if (trial.fault_recorded && th->seq == trial.fault_seq)
			trial.same_seq_software++;
	}
done:
	spin_unlock(&send_lock);
	if (!taken)
		return NF_ACCEPT;
	consume_skb(skb);
	return NF_STOLEN;
}

/* Called with control held after TX has stopped. The header is the
 * validity word. Never invalidate a different mapping or clear a whole
 * bucket. Recheck ownership if a late hardware update raced the write. */
static void retire_slot(void)
{
	u32 *header = &trial.slot->ipv4_hnapt.info_blk1;

	while (trial.retire_attempts < 2) {
		if (!owns_slot(false))
			return;
		trial.retire_attempts++;
		WRITE_ONCE(*header, 0);
		mb();
		usleep_range(100, 200);
		trial.retire_readback = READ_ONCE(*header);
		if (!trial.retire_readback) {
			trial.slot_retired = true;
			return;
		}
	}
}

static void close_hardware(void)
{
	u32 value;
	unsigned int i;
	int err;

	if (!trial.mem || trial.pinned)
		return;
	fe_write(QDMA_CFG, trial.cfg & ~QDMA_TX_ENABLE);
	err = read_poll_timeout(fe_read, value, !(value & QDMA_TX_BUSY),
				20, 100000, false, QDMA_CFG);
	trial.mdma_end = fe_read(MDMA_RX_DMA);
	trial.mdma_cpu_end = fe_read(MDMA_RX_CPU);
	if (!err && trial.slot)
		retire_slot();
	trial.slot = NULL;
	if (err) {
		/* The trial's module reference and DMA memory remain until reboot. */
		trial.pinned = true;
		return;
	}
	for (i = 0; i < ARRAY_SIZE(saved_offsets); i++)
		fe_write(saved_offsets[i], trial.saved[i]);
	fe_write(QDMA_CFG, trial.cfg);
	dma_free_coherent(ppe_dev, sizeof(*trial.mem), trial.mem, trial.bus);
	trial.mem = NULL;
	if (trial.module_ref) {
		trial.module_ref = false;
		module_put(THIS_MODULE);
	}
}

static void retire_work(struct work_struct *work)
{
	mutex_lock(&control);
	if (!READ_ONCE(trial.enabled))
		close_hardware();
	mutex_unlock(&control);
}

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
	close_hardware();
	dev_put(trial.lan);
	dev_put(trial.wan);
	trial.lan = trial.wan = NULL;
}

static void expire_work(struct work_struct *work)
{
	mutex_lock(&control);
	if (trial.wan && time_before(jiffies, trial.deadline))
		mod_delayed_work(system_wq, &expire, trial.deadline - jiffies);
	else
		stop_flow("window-expired");
	mutex_unlock(&control);
}

static int start_flow(__be32 client, u16 port, unsigned int channel,
		      unsigned int fault, __be32 dst, __be16 dport)
{
	char name[8];
	u32 fq, value;
	unsigned int i;
	int err;

	if (trial.wan || trial.pinned || !qdma_idle())
		return -EBUSY;
	if (!READ_ONCE(ppe_foe_base) || !fe_read(PPE0_TB_BASE) ||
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
	trial.original.src.u3.ip = client;
	trial.original.src.u.tcp.port = htons(port);
	trial.original.src.l3num = NFPROTO_IPV4;
	trial.original.dst.u3.ip = dst;
	trial.original.dst.u.tcp.port = dport;
	trial.original.dst.protonum = IPPROTO_TCP;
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
	trial.deadline = jiffies + TRIAL_SECONDS * HZ;
	mod_delayed_work(system_wq, &expire, TRIAL_SECONDS * HZ);
	return 0;
unhook:
	nf_unregister_net_hook(&init_net, &trial.hook);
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
	mutex_lock(&control);
	spin_lock_bh(&send_lock);
	seq_printf(s, "enabled=%u observing=%u pinned=%u reason=%s key=%u channel=%u\n",
		   trial.enabled, !!trial.wan, trial.pinned, trial.reason ?: "idle", trial.key, trial.channel);
	seq_printf(s, "submitted=%u reclaimed=%u mdma_seen=%u hw_ip_bytes=%u software=%u software_payload_bytes=%u software_same_seq=%u\n",
		   trial.submitted, trial.reclaimed, trial.mdma_seen, trial.hw_bytes,
		   trial.software, trial.software_bytes, trial.same_seq_software);
	seq_printf(s, "mdma_start=%u mdma_end=%u mdma_cpu_start=%u mdma_cpu_end=%u qdma_idle=%u\n",
		   trial.mdma_start, trial.mdma_end, trial.mdma_cpu_start, trial.mdma_cpu_end, qdma_idle());
	seq_printf(s, "dst=%pI4:%u header=%08x observed=%08x timestamp_updates=%u changed_word=%u changed_xor=%08x slot_retired=%u\n",
		   &trial.original.dst.u3.ip, ntohs(trial.original.dst.u.tcp.port),
		   trial.header, trial.observed_header, trial.timestamp_updates,
		   trial.changed_word, trial.changed_xor, trial.slot_retired);
	seq_printf(s, "ka_updates=%u ka_cleared=%u ppe0_busy=%u retire_header=%08x retire_attempts=%u retire_readback=%08x\n",
		   trial.ka_updates, trial.ka_cleared, !!(fe_read(PPE0_GLO_CFG) & PPE0_BUSY),
		   trial.retire_header, trial.retire_attempts,
		   trial.retire_readback);
	spin_unlock_bh(&send_lock);
	mutex_unlock(&control);
	return 0;
}

static int flow_open(struct inode *inode, struct file *file)
{
	return single_open(file, flow_show, NULL);
}

static ssize_t flow_write(struct file *file, const char __user *data, size_t count, loff_t *off)
{
	char buf[80], address[16], server[16], trailing;
	unsigned int port, channel, fault;
	__be32 client, dst = SERVER_IP;
	__be16 dport = SERVER_PORT;
	int err = -EINVAL, fields;

	if (!capable(CAP_NET_ADMIN) || !capable(CAP_SYS_RAWIO))
		return -EPERM;
	if (!count || count >= sizeof(buf) || copy_from_user(buf, data, count))
		return -EINVAL;
	buf[count] = 0;
	mutex_lock(&control);
	if (!strcmp(strim(buf), "stop")) {
		cancel_delayed_work(&expire);
		stop_flow("stopped");
		err = 0;
	} else {
		fields = sscanf(buf, "%15s %u %u %u %15s %c", address, &port,
				&channel, &fault, server, &trailing);
		if (fields == 5) {
			if (!in4_pton(server, -1, (u8 *)&dst, -1, NULL) ||
			    ipv4_is_zeronet(dst) || ipv4_is_loopback(dst) ||
			    ntohl(dst) >= 0xe0000000 ||
			    (ntohl(dst) >> 16) == 0xa9fe)
				goto out;
			dport = htons(443);
		} else if (fields != 4) {
			goto out;
		}
		if (in4_pton(address, -1, (u8 *)&client, -1, NULL) && client &&
		    port && port <= U16_MAX && (channel == 2 || channel == 3) &&
		    fault < MAX_FRAMES && client != dst)
			err = start_flow(client, port, channel, fault, dst, dport);
	}
out:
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
MODULE_DESCRIPTION("COMPAL Q10 bounded forwarded TCP QDMA trial");
