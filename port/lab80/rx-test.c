// SPDX-License-Identifier: GPL-2.0
/* Test-only module for the isolated ARM virt guest. No device I/O. */
#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/skbuff.h>
#include <linux/vmalloc.h>
#include <linux/ktime.h>
#define DPMAIF_RXQ_NUM 1
#define DPMAIF_DL_BAT_ENTRY_SIZE 8192
#define DPMAIF_BUF_PKT_SIZE 1664
#define DPMAIF_BUF_FRAG_SIZE 1920
#include "rx.inc"
#define N DPMAIF_DL_BAT_ENTRY_SIZE
static struct sk_buff *heads[N];
static void *frags[N];
static int fill_head(int i, bool initial)
{
	struct sk_buff *skb = q77_new_head(1664, initial);

	if (!skb)
		return -ENOMEM;
	heads[i] = skb;
	if (skb_headroom(skb) != 64 || skb_tailroom(skb) != 1664 ||
	    !IS_ALIGNED((unsigned long)skb->data, 64))
		return -EINVAL;
	q77_heads[i] = skb->head_frag ? q77_page_tag(virt_to_head_page(skb->head)) : 1;
	memset(skb->data, i, 1664);
	return 0;
}

static int fill_frag(int i)
{
	void *data = q77_new_frag(1920);

	if (!data)
		return -ENOMEM;
	frags[i] = data;
	if (!IS_ALIGNED((unsigned long)data, 128))
		return -EINVAL;
	q77_frags[i] = q77_page_tag(virt_to_head_page(data));
	memset(data, i + 7, 1920);
	return 0;
}

static int snapshot(const char *phase)
{
	char text[640] = {};
	struct seq_file seq = { .buf = text, .size = sizeof(text) };
	int ret = q77_show(&seq, NULL);

	if (ret || seq_has_overflowed(&seq))
		return -EINVAL;
	pr_notice("RXTEST %s\n%s", phase, text);
	return 0;
}

static int cycle(bool split)
{
	int i, ret = -EINVAL;
	u64 t;

	q77_split = split;
	for (i = 0; i < N; i++)
		if (fill_head(i, true))
			goto out;
	for (i = 0; i < N; i++)
		if (fill_frag(i))
			goto out;
	if (snapshot("initial"))
		goto out;
	/* Slower fragment turnover, interleaved short-lived network buffers. */
	t = ktime_get_ns();
	for (i = 0; i < N*8; i++) {
		int k = i % N, f = (i/8) % N;
		struct sk_buff *skb = heads[k];
		void *other = netdev_alloc_frag(1024);
		if (!other)
			goto out;
		page_frag_free(other);
		if (skb->data[0] != (u8)k || skb->data[1663] != (u8)k)
			goto out;
		skb_put(skb, 1664);
		if (!(i % 8)) {
			u8 *data = frags[f];
			struct page *p = virt_to_head_page(data);
			if (data[0] != (u8)(f + 7) || data[1919] != (u8)(f + 7))
				goto out;
			skb_add_rx_frag(skb, 0, p, data - (u8 *)page_address(p), 1920, 1920);
			frags[f] = NULL;
			q77_frags[f] = 0;
			if (fill_frag(f))
				goto out;
		}
		kfree_skb(skb);
		heads[k] = NULL;
		q77_heads[k] = 0;
		if (fill_head(k, false))
			goto out;
		if (!(i % 1024))
			cond_resched();
	}
	pr_notice("RXTEST split=%d loops=%d elapsed_us=%llu\n", split, N*8,
		  (ktime_get_ns() - t) / 1000);
	if (snapshot("mixed"))
		goto out;
	/* Outstanding references must survive a cache drain. */
	q77_drain(&q77_head);
	q77_drain(&q77_frag);
	for (i = 0; i < N; i++)
		if (heads[i]->data[1663] != (u8)i || ((u8 *)frags[i])[1919] != (u8)(i+7))
			goto out;
	ret = 0;
out:
	for (i = 0; i < N; i++) {
		kfree_skb(heads[i]);
		if (frags[i])
			page_frag_free(frags[i]);
		heads[i] = NULL;
		frags[i] = NULL;
		q77_heads[i] = q77_frags[i] = 0;
	}
	q77_drain(&q77_head);
	q77_drain(&q77_frag);
	return ret;
}
static int __init q77_test_init(void)
{
	if (cycle(false) || cycle(true) || snapshot("drained") ||
	    atomic64_read(&q77_head.fallback) || atomic64_read(&q77_frag.fallback))
		return -EINVAL;
	pr_notice("RXTEST PASS\n");
	return 0;
}
module_init(q77_test_init);
MODULE_LICENSE("GPL");
