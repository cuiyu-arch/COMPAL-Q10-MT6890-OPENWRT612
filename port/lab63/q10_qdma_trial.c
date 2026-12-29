// SPDX-License-Identifier: GPL-2.0-only
#include <linux/device.h>
#include <linux/capability.h>
#include <linux/completion.h>
#include <linux/dma-mapping.h>
#include <linux/etherdevice.h>
#include <linux/io.h>
#include <linux/iopoll.h>
#include <linux/module.h>
#include <linux/netfilter.h>
#include <linux/netfilter_ipv4.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/proc_fs.h>
#include <linux/random.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <net/sock.h>
#include <net/udp.h>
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
#define PPE0_GLO 0xe00
#define PPE0_TB_CFG 0xe1c
#define PPE0_TB_BASE 0xe20
#define PPE0_MIB_CFG 0xf34
#define PPE0_MIB_SER 0xf3c
#define PPE0_MIB_LOW 0xf44
#define PPE0_MIB_HIGH 0xf48
#define MDMA_RX_BASE 0x4100
#define MDMA_RX_COUNT 0x4104
#define MDMA_RX_CPU 0x4108
#define MDMA_RX_DMA 0x410c
#define QDMA_TX_ENABLE BIT(0)
#define QDMA_TX_BUSY BIT(1)
#define QDMA_RX_ENABLE BIT(2)
#define QDMA_RX_BUSY BIT(3)
#define QDMA_SDK_TX_CFG (0x95404535 & ~QDMA_RX_ENABLE)
#define DESC_CPU BIT(31)
#define DESC_LAST BIT(30)
#define FQ_PAGES 64
#define FQ_PAGE_SIZE 2048
#define TX_SLOTS 4
#define TEST_DNS cpu_to_be32(0x01010101)
#define TEST_DPORT cpu_to_be16(53)

static struct device *ppe_dev;
static void __iomem *fe;
static struct proc_dir_entry *trial_proc;
static DEFINE_MUTEX(trial_lock);
static DECLARE_COMPLETION(dns_reply);
static struct {
	int ifindex;
	__be32 addr;
	__be16 port, id;
} expect;

struct qdma_desc {
	__le32 word[8];
};

struct qdma_memory {
	struct qdma_desc tx[TX_SLOTS];
	struct qdma_desc fq[FQ_PAGES];
	u8 data[FQ_PAGES][FQ_PAGE_SIZE];
	u8 frame[128];
};

static struct {
	int error;
	bool submitted, reclaimed, returned, pinned, mib_valid;
	u32 mib_before, mib_after, mdma_before, mdma_after, key;
	u32 tx_done, release_done, owner;
} result;

static const unsigned int saved_offsets[] = {
	QDMA_TX_CTX, QDMA_TX_DTX, QDMA_TX_CRX, QDMA_TX_DRX,
	QDMA_FQ_HEAD, QDMA_FQ_TAIL, QDMA_FQ_COUNT, QDMA_FQ_LENGTH, QDMA_Q0,
};

static const u8 dmac[ETH_ALEN] = { 2, 0x68, 0x90, 0, 0, 1 };
static const u8 smac[ETH_ALEN] = { 2, 0x68, 0x90, 0, 0, 2 };

struct dns_question {
	__be16 id, flags, qdcount, ancount, nscount, arcount;
	u8 question[17];
} __packed;

static u32 fe_read(unsigned int offset)
{
	return readl(fe + offset);
}

static void fe_write(unsigned int offset, u32 value)
{
	writel(value, fe + offset);
}

static unsigned int watch_reply(void *priv, struct sk_buff *skb,
				const struct nf_hook_state *state)
{
	struct iphdr iph, *ip;
	struct udphdr udph, *udp;
	__be16 response[2], *dns;
	int offset = skb_network_offset(skb);

	if (!state->in || state->in->ifindex != expect.ifindex)
		return NF_ACCEPT;
	ip = skb_header_pointer(skb, offset, sizeof(iph), &iph);
	if (!ip || ip->version != 4 || ip->ihl < 5 || ip_is_fragment(ip) ||
	    ip->protocol != IPPROTO_UDP || ip->saddr != TEST_DNS || ip->daddr != expect.addr)
		return NF_ACCEPT;
	offset += ip->ihl * 4;
	udp = skb_header_pointer(skb, offset, sizeof(udph), &udph);
	if (!udp || udp->source != TEST_DPORT || udp->dest != expect.port ||
	    ntohs(udp->len) < sizeof(*udp) + 12)
		return NF_ACCEPT;
	dns = skb_header_pointer(skb, offset + sizeof(*udp), sizeof(response), response);
	if (dns && dns[0] == expect.id && (ntohs(dns[1]) & BIT(15)))
		complete(&dns_reply);
	return NF_ACCEPT;
}

static const struct nf_hook_ops reply_hook = {
	.hook = watch_reply,
	.pf = NFPROTO_IPV4,
	.hooknum = NF_INET_PRE_ROUTING,
	.priority = NF_IP_PRI_RAW,
};

static size_t make_frame(u8 *frame)
{
	struct dns_question dns = {
		.id = expect.id, .flags = cpu_to_be16(0x0100), .qdcount = cpu_to_be16(1),
		.question = { 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1 },
	};
	struct ethhdr eth = { .h_proto = cpu_to_be16(ETH_P_IP) };
	struct udphdr udp = {
		.source = expect.port, .dest = TEST_DPORT,
		.len = cpu_to_be16(sizeof(udp) + sizeof(dns)),
	};
	struct iphdr ip = {
		.version = 4, .ihl = 5, .ttl = 64, .protocol = IPPROTO_UDP,
		.saddr = expect.addr, .daddr = TEST_DNS, .frag_off = cpu_to_be16(IP_DF),
		.tot_len = cpu_to_be16(sizeof(ip) + sizeof(udp) + sizeof(dns)),
	};

	ether_addr_copy(eth.h_dest, dmac);
	ether_addr_copy(eth.h_source, smac);
	ip.check = ip_fast_csum(&ip, ip.ihl);
	memcpy(frame, &eth, sizeof(eth));
	memcpy(frame + sizeof(eth), &ip, sizeof(ip));
	memcpy(frame + sizeof(eth) + sizeof(ip), &udp, sizeof(udp));
	memcpy(frame + sizeof(eth) + sizeof(ip) + sizeof(udp), &dns, sizeof(dns));
	return sizeof(eth) + sizeof(ip) + sizeof(udp) + sizeof(dns);
}

static u32 trial_key(void)
{
	u32 src = ntohl(expect.addr), dst = ntohl(TEST_DNS);
	u32 ports = ((u32)ntohs(expect.port) << 16) | ntohs(TEST_DPORT);
	u32 mix = (ports & dst) | (~ports & src);
	u32 hash = ports ^ dst ^ src ^ rol32(mix, 8);

	return ((hash ^ (hash >> 16)) & 0x1fff) * 4;
}

static void make_entry(struct foe_entry *entry, u8 channel)
{
	struct _ipv4_hnapt *a = &entry->ipv4_hnapt;
	unsigned int i;

	a->sip = a->new_sip = ntohl(expect.addr);
	a->dip = a->new_dip = ntohl(TEST_DNS);
	a->sport = a->new_sport = ntohs(expect.port);
	a->dport = a->new_dport = ntohs(TEST_DPORT);
	a->bfib1.pkt_type = IPV4_HNAPT;
	a->bfib1.udp = 1;
	a->bfib1.ttl = 1;
	a->bfib1.sta = 1;
	a->iblk2.dp = 2;
	a->iblk2.dp1 = 1;
	a->iblk2.acnt = 10;
	a->iblk2.mibf = 1;
	a->etype = ETH_P_IP;
	a->minfo = BIT(15) | (channel << 4);
	for (i = 0; i < 4; i++) {
		a->dmac_hi[i] = dmac[3 - i];
		a->smac_hi[i] = smac[3 - i];
	}
	a->dmac_lo[0] = dmac[5];
	a->dmac_lo[1] = dmac[4];
	a->smac_lo[0] = smac[5];
	a->smac_lo[1] = smac[4];
}

static int read_mib(u32 key, u32 *packets)
{
	u32 value;
	int err;

	if (!fe_read(PPE0_MIB_CFG) || (fe_read(PPE0_MIB_SER) & BIT(16)))
		return -EAGAIN;
	fe_write(PPE0_MIB_SER, key | BIT(16));
	err = read_poll_timeout(fe_read, value, !(value & BIT(16)), 10, 2000,
				false, PPE0_MIB_SER);
	if (!err)
		*packets = (fe_read(PPE0_MIB_LOW) >> 16) | (fe_read(PPE0_MIB_HIGH) << 16);
	return err;
}

static bool qdma_idle(void)
{
	return !(fe_read(QDMA_CFG) & 0xf) && !fe_read(QDMA_IMASK) &&
	       !fe_read(QDMA_TX_CTX) && !fe_read(QDMA_TX_DTX) &&
	       !fe_read(QDMA_TX_CRX) && !fe_read(QDMA_TX_DRX) &&
	       !fe_read(QDMA_FQ_HEAD) && !fe_read(QDMA_FQ_TAIL) && !fe_read(QDMA_FQ_COUNT);
}

static int qdma_send_one(u8 channel)
{
	struct sockaddr_in dest = { .sin_family = AF_INET, .sin_port = TEST_DPORT,
				    .sin_addr.s_addr = TEST_DNS };
	struct sockaddr_in local;
	struct socket *sock = NULL;
	struct net_device *wan;
	struct qdma_memory *mem = NULL;
	struct foe_entry entry = {}, *slot;
	dma_addr_t bus;
	u32 saved[ARRAY_SIZE(saved_offsets)], cfg, tx, fq, value;
	char name[8];
	int err, i, length;

	if (result.submitted || result.pinned)
		return -EBUSY;
	memset(&result, 0, sizeof(result));
	if (!qdma_idle() || !READ_ONCE(ppe_foe_base) || !fe_read(PPE0_TB_BASE) ||
	    fe_read(PPE0_TB_CFG) != 0x00027fb5 || !fe_read(MDMA_RX_BASE) ||
	    !fe_read(MDMA_RX_COUNT))
		return -EAGAIN;

	snprintf(name, sizeof(name), "ccmni%u", channel);
	wan = dev_get_by_name(&init_net, name);
	if (!wan)
		return -ENODEV;
	err = -ENETDOWN;
	if (!netif_running(wan) || !netif_carrier_ok(wan))
		goto put;
	err = sock_create_kern(&init_net, AF_INET, SOCK_DGRAM, IPPROTO_UDP, &sock);
	if (err)
		goto put;
	WRITE_ONCE(sock->sk->sk_bound_dev_if, wan->ifindex);
	err = kernel_connect(sock, (struct sockaddr *)&dest, sizeof(dest), 0);
	if (err)
		goto put;
	err = kernel_getsockname(sock, (struct sockaddr *)&local);
	if (err < 0)
		goto put;
	err = -EADDRNOTAVAIL;
	if (!local.sin_addr.s_addr || !local.sin_port)
		goto put;
	expect.ifindex = wan->ifindex;
	expect.addr = local.sin_addr.s_addr;
	expect.port = local.sin_port;
	expect.id = cpu_to_be16((u16)get_random_u32());
	result.key = trial_key();
	slot = &ppe_foe_base[result.key];
	err = -EBUSY;
	if (READ_ONCE(slot->ipv4_hnapt.info_blk1) || !qdma_idle())
		goto put;
	err = -ENOMEM;
	mem = dma_alloc_coherent(ppe_dev, sizeof(*mem), &bus, GFP_KERNEL);
	if (!mem)
		goto put;
	memset(mem, 0, sizeof(*mem));
	tx = lower_32_bits(bus + offsetof(struct qdma_memory, tx));
	fq = lower_32_bits(bus + offsetof(struct qdma_memory, fq));
	length = make_frame(mem->frame);
	for (i = 0; i < TX_SLOTS; i++) {
		mem->tx[i].word[1] = cpu_to_le32(tx + ((i + 1) % TX_SLOTS) * sizeof(struct qdma_desc));
		mem->tx[i].word[2] = cpu_to_le32(DESC_CPU | DESC_LAST);
	}
	for (i = 0; i < FQ_PAGES; i++) {
		mem->fq[i].word[0] = cpu_to_le32(bus + offsetof(struct qdma_memory, data) + i * FQ_PAGE_SIZE);
		if (i + 1 != FQ_PAGES)
			mem->fq[i].word[1] = cpu_to_le32(fq + (i + 1) * sizeof(struct qdma_desc));
		mem->fq[i].word[2] = cpu_to_le32(FQ_PAGE_SIZE << 8);
	}
	reinit_completion(&dns_reply);
	err = nf_register_net_hook(&init_net, &reply_hook);
	if (err)
		goto put;
	err = -EBUSY;
	if (!qdma_idle() || READ_ONCE(slot->ipv4_hnapt.info_blk1) || !netif_carrier_ok(wan))
		goto unhook;
	result.mib_valid = !read_mib(result.key, &result.mib_before);
	make_entry(&entry, channel);
	memcpy(slot, &entry, sizeof(entry));
	dma_wmb();
	entry.bfib1.state = BIND;
	WRITE_ONCE(slot->ipv4_hnapt.info_blk1, entry.ipv4_hnapt.info_blk1);
	result.mdma_before = fe_read(MDMA_RX_DMA);
	for (i = 0; i < ARRAY_SIZE(saved_offsets); i++)
		saved[i] = fe_read(saved_offsets[i]);
	cfg = fe_read(QDMA_CFG);
	dma_wmb();
	fe_write(QDMA_TX_CTX, tx);
	fe_write(QDMA_TX_DTX, tx);
	fe_write(QDMA_TX_CRX, tx + (TX_SLOTS - 1) * sizeof(struct qdma_desc));
	fe_write(QDMA_TX_DRX, tx + (TX_SLOTS - 1) * sizeof(struct qdma_desc));
	fe_write(QDMA_FQ_HEAD, fq);
	fe_write(QDMA_FQ_TAIL, fq + (FQ_PAGES - 1) * sizeof(struct qdma_desc));
	fe_write(QDMA_FQ_COUNT, (FQ_PAGES << 16) | FQ_PAGES);
	fe_write(QDMA_FQ_LENGTH, FQ_PAGE_SIZE << 16);
	fe_write(QDMA_Q0, 0x0404);
	fe_write(QDMA_CFG, QDMA_SDK_TX_CFG);
	mem->tx[0].word[0] = cpu_to_le32(bus + offsetof(struct qdma_memory, frame));
	mem->tx[0].word[3] = cpu_to_le32(BIT(30) | (3 << 8));
	dma_wmb();
	WRITE_ONCE(mem->tx[0].word[2], cpu_to_le32(DESC_LAST | (length << 8)));
	dma_wmb();
	result.submitted = true;
	fe_write(QDMA_TX_CTX, tx + sizeof(struct qdma_desc));
	read_poll_timeout(fe_read, value, value == tx, 20, 100000, false, QDMA_TX_DRX);
	result.tx_done = fe_read(QDMA_TX_DTX) - tx;
	result.release_done = fe_read(QDMA_TX_DRX) - tx;
	dma_rmb();
	/* The SDK tests the old release head's ownership before advancing
	 * to the descriptor whose buffer is being returned. */
	result.owner = !!(le32_to_cpu(READ_ONCE(mem->tx[TX_SLOTS - 1].word[2])) & DESC_CPU);
	result.reclaimed = result.release_done == 0 && result.owner &&
			   le32_to_cpu(READ_ONCE(mem->tx[TX_SLOTS - 1].word[1])) == tx &&
			   result.tx_done == sizeof(struct qdma_desc);
	if (result.reclaimed)
		fe_write(QDMA_TX_CRX, tx);
	/* Stop fetching before changing any pointer or freeing DMA memory. */
	fe_write(QDMA_CFG, cfg & ~QDMA_TX_ENABLE);
	err = read_poll_timeout(fe_read, value, !(value & QDMA_TX_BUSY), 20, 100000,
				false, QDMA_CFG);
	if (err) {
		/* Keep both the code and coherent memory alive until reboot. */
		__module_get(THIS_MODULE);
		result.pinned = true;
		mem = NULL;
	} else {
		for (i = 0; i < ARRAY_SIZE(saved_offsets); i++)
			fe_write(saved_offsets[i], saved[i]);
		fe_write(QDMA_CFG, cfg);
	}
	result.returned = !!wait_for_completion_timeout(&dns_reply, msecs_to_jiffies(1200));
	if (result.mib_valid)
		result.mib_valid = !read_mib(result.key, &result.mib_after);
	result.mdma_after = fe_read(MDMA_RX_DMA);
	if (READ_ONCE(slot->ipv4_hnapt.info_blk1) == entry.ipv4_hnapt.info_blk1) {
		WRITE_ONCE(slot->ipv4_hnapt.info_blk1, 0);
		dma_wmb();
	}
	if (!err && (!result.reclaimed || !result.returned))
		err = -ETIMEDOUT;
unhook:
	nf_unregister_net_hook(&init_net, &reply_hook);
put:
	if (mem)
		dma_free_coherent(ppe_dev, sizeof(*mem), mem, bus);
	if (sock)
		sock_release(sock);
	dev_put(wan);
	return err;
}

static int trial_show(struct seq_file *s, void *unused)
{
	mutex_lock(&trial_lock);
	seq_printf(s, "submitted=%u reclaimed=%u reply=%u pinned=%u errno=%d key=%u\n",
		   result.submitted, result.reclaimed, result.returned, result.pinned,
		   result.error, result.key);
	seq_printf(s, "mib_valid=%u mib_before=%u mib_after=%u mdma_before=%u mdma_after=%u tx_done=%u release_done=%u cpu_owner=%u\n",
		   result.mib_valid, result.mib_before, result.mib_after, result.mdma_before, result.mdma_after,
		   result.tx_done, result.release_done, result.owner);
	seq_printf(s, "qdma_cfg=%08x irq_mask=%08x queue0=%08x\n",
		   fe_read(QDMA_CFG), fe_read(QDMA_IMASK), fe_read(QDMA_Q0));
	seq_printf(s, "qdma_ctx=%08x dtx=%08x crx=%08x drx=%08x\n",
		   fe_read(QDMA_TX_CTX), fe_read(QDMA_TX_DTX),
		   fe_read(QDMA_TX_CRX), fe_read(QDMA_TX_DRX));
	seq_printf(s, "fq_head=%08x tail=%08x fq_count=%08x fq_length=%08x\n",
		   fe_read(QDMA_FQ_HEAD), fe_read(QDMA_FQ_TAIL),
		   fe_read(QDMA_FQ_COUNT), fe_read(QDMA_FQ_LENGTH));
	seq_printf(s, "ppe0_cfg=%08x ppe0_tb_cfg=%08x ppe0_tb_ready=%u\n",
		   fe_read(PPE0_GLO), fe_read(PPE0_TB_CFG), !!fe_read(PPE0_TB_BASE));
	seq_printf(s, "mdma_rx_ready=%u mdma_rx_count=%u mdma_rx_cpu=%u mdma_rx_dma=%u\n",
		   !!fe_read(MDMA_RX_BASE), fe_read(MDMA_RX_COUNT),
		   fe_read(MDMA_RX_CPU), fe_read(MDMA_RX_DMA));
	mutex_unlock(&trial_lock);
	return 0;
}

static int trial_open(struct inode *inode, struct file *file)
{
	return single_open(file, trial_show, NULL);
}

static ssize_t trial_write(struct file *file, const char __user *data,
			   size_t count, loff_t *pos)
{
	u8 channel;
	int rc;

	if (!capable(CAP_NET_ADMIN) || !capable(CAP_SYS_RAWIO))
		return -EPERM;
	if (count != 1 || copy_from_user(&channel, data, 1) || (channel != '2' && channel != '3'))
		return -EINVAL;
	if (!mutex_trylock(&trial_lock))
		return -EBUSY;
	rc = qdma_send_one(channel - '0');
	result.error = rc;
	mutex_unlock(&trial_lock);
	return rc ? rc : count;
}

static const struct proc_ops trial_ops = {
	.proc_open = trial_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
	.proc_write = trial_write,
};

static int __init trial_init(void)
{
	struct resource *res;
	int err = -ENODEV;

	if (!of_machine_is_compatible("mediatek,mt6890"))
		return -ENODEV;
	ppe_dev = bus_find_device_by_name(&platform_bus_type, NULL, "15100000.ppe");
	if (!ppe_dev)
		return -ENODEV;
	if (!ppe_dev->driver || strcmp(ppe_dev->driver->name, "q10-ppe-lab"))
		goto put;
	res = platform_get_resource(to_platform_device(ppe_dev), IORESOURCE_MEM, 0);
	if (!res || res->start != FE_START || resource_size(res) != FE_SIZE)
		goto put;
	/* The built-in driver keeps the NETSYS clock and FE reservation. */
	fe = ioremap(res->start, resource_size(res));
	if (!fe) {
		err = -ENOMEM;
		goto put;
	}
	BUILD_BUG_ON(sizeof(struct qdma_desc) != 32);
	BUILD_BUG_ON(sizeof(struct foe_entry) != 96);
	trial_proc = proc_create("q10_qdma_trial", 0600, NULL, &trial_ops);
	if (trial_proc)
		return 0;
	iounmap(fe);
	err = -ENOMEM;
put:
	put_device(ppe_dev);
	return err;
}

static void __exit trial_exit(void)
{
	proc_remove(trial_proc);
	iounmap(fe);
	put_device(ppe_dev);
}

module_init(trial_init);
module_exit(trial_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("COMPAL Q10 QDMA TX trial");
