// SPDX-License-Identifier: GPL-2.0-only
/* Read-only companion for the three recorded Lab71 slots. No packet data,
 * tuples, DMA addresses or writable parameters. Not shipped on the router. */
#include <linux/module.h>
#include <linux/etherdevice.h>
#include <linux/of.h>
#include <linux/io.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include "foe_fdb.h"
static struct proc_dir_entry *node;
static void __iomem *fe;
extern bool q10_ppe_uplink_ready(u32 channel);
static int show(struct seq_file *s, void *unused)
{
	const unsigned int keys[] = {17092,19148,23260};
	unsigned int i;
	struct foe_entry *table = READ_ONCE(ppe_foe_base);
	if (!table || !q10_ppe_uplink_ready(2) || !readl(fe+0xe20) ||
	    readl(fe+0xe1c)!=0x27fb5 || (readl(fe+0x1a04)&0xf))
		return -EAGAIN;
	seq_printf(s,"ppe0=%08x ppe1=%08x tb=%08x cache=%08x qdma=%08x rx_count=%u rx_cpu=%u rx_dma=%u tx_cpu=%u tx_dma=%u\n",
		readl(fe+0xe00),readl(fe+0x1200),readl(fe+0xe1c),readl(fe+0xf20),
		readl(fe+0x1a04),readl(fe+0x4104),readl(fe+0x4108),readl(fe+0x410c),
		readl(fe+0x4008),readl(fe+0x400c));
	for (i=0;i<ARRAY_SIZE(keys);i++) {
		struct _ipv4_hnapt *slot=&table[keys[i]].ipv4_hnapt;
		seq_printf(s,"slot=%u hdr=%08x mdma=%u\n", keys[i],
			READ_ONCE(slot->info_blk1), (unsigned)(slot->iblk2.dp | slot->iblk2.dp1<<3));
	}
	return 0;
}
static int __init probe_init(void)
{
	BUILD_BUG_ON(sizeof(struct foe_entry)!=96);
	if (!of_machine_is_compatible("mediatek,mt6890") || !q10_ppe_uplink_ready(2))
		return -ENODEV;
	fe=ioremap(0x15100000,0x20000);
	if (!fe) return -ENOMEM;
	node=proc_create_single("q10_stall_probe",0400,NULL,show);
	if (node) return 0;
	iounmap(fe);
	return -ENOMEM;
}
static void __exit probe_exit(void)
{
	proc_remove(node);
	iounmap(fe);
}
module_init(probe_init);
module_exit(probe_exit);
MODULE_LICENSE("GPL");
