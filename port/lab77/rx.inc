/* SPDX-License-Identifier: GPL-2.0 */
/* Single MED RX queue. The two BATs turn over at very different rates.
 * Keep long lived spare fragments away from both short lived packet heads
 * and NAPI's unrelated small packets. All releases still use normal skb/page
 * references. There is no permanent reserve and no hardware ABI change.
 */
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/sort.h>

static_assert(DPMAIF_RXQ_NUM == 1 && DPMAIF_DL_BAT_ENTRY_SIZE == 8192);
static_assert(DPMAIF_BUF_PKT_SIZE == 1664 && DPMAIF_BUF_FRAG_SIZE == 1920);
static_assert(PAGE_SIZE == 4096);
static_assert(SKB_HEAD_ALIGN(DPMAIF_BUF_PKT_SIZE + 64) == 2048);
static_assert(DPMAIF_BUF_FRAG_SIZE % ARCH_DMA_MINALIGN == 0);

static bool q77_split = true;
module_param_named(rx_split, q77_split, bool, 0600);
MODULE_PARM_DESC(rx_split, "Use independent MED BAT page caches for future replacements");

struct q77_pool {
	spinlock_t lock;
	struct page_frag_cache cache;
	atomic64_t fallback;
	atomic64_t map_fail;
};
static struct q77_pool q77_head = { .lock = __SPIN_LOCK_UNLOCKED(q77_head.lock) };
static struct q77_pool q77_frag = { .lock = __SPIN_LOCK_UNLOCKED(q77_frag.lock) };

/* The normal refill is a tasklet, retries can use a workqueue. Never hold
 * the lock over a sleeping allocation, DMA mapping or skb handoff. */
static void *q77_alloc(struct q77_pool *p, unsigned int bytes)
{
	unsigned long flags;
	void *buf;

	spin_lock_irqsave(&p->lock, flags);
	buf = page_frag_alloc_align(&p->cache, bytes, GFP_ATOMIC | __GFP_NOWARN,
				    ARCH_DMA_MINALIGN);
	spin_unlock_irqrestore(&p->lock, flags);
	return buf;
}

static void q77_drain(struct q77_pool *p)
{
	unsigned long flags;

	spin_lock_irqsave(&p->lock, flags);
	page_frag_cache_drain(&p->cache);
	spin_unlock_irqrestore(&p->lock, flags);
}

static struct sk_buff *q77_new_head(unsigned int len, bool blocking)
{
	BUILD_BUG_ON(NET_SKB_PAD != 64);
	if (likely(READ_ONCE(q77_split) && len == DPMAIF_BUF_PKT_SIZE)) {
		const unsigned int bytes = SKB_HEAD_ALIGN(len + NET_SKB_PAD);
		void *buf = q77_alloc(&q77_head, bytes);

		if (likely(buf)) {
			struct sk_buff *skb = build_skb(buf, bytes);

			if (likely(skb)) {
				skb_reserve(skb, NET_SKB_PAD);
				return skb;
			}
			page_frag_free(buf);
		}
		atomic64_inc(&q77_head.fallback);
	}
	return __dev_alloc_skb(len, blocking ? GFP_KERNEL : GFP_ATOMIC);
}

static void *q77_new_frag(unsigned int bytes)
{
	if (likely(READ_ONCE(q77_split) && bytes == DPMAIF_BUF_FRAG_SIZE)) {
		void *buf = q77_alloc(&q77_frag, bytes);

		if (likely(buf))
			return buf;
		atomic64_inc(&q77_frag.fallback);
	}
	return netdev_alloc_frag(bytes);
}

/* Store only a scalar per slot. A diagnostic read never follows a changing
 * skb or page pointer. Tags are internal; the report exports counts only.
 * 0=absent, 1=slab head, otherwise (PFN+1) and 4-bit compound order.
 */
static u32 q77_heads[DPMAIF_DL_BAT_ENTRY_SIZE];
static u32 q77_frags[DPMAIF_DL_BAT_ENTRY_SIZE];
static inline u32 q77_page_tag(struct page *page)
{
	return ((u32)(page_to_pfn(page) + 1) << 4) | compound_order(page);
}

static int q77_cmp(const void *a, const void *b)
{
	u32 x = *(const u32 *)a, y = *(const u32 *)b;

	return (x > y) - (x < y);
}

static void q77_count(struct seq_file *s, const char *label, u32 *tags, int n)
{
	unsigned int i, slots = 0, slab = 0, groups = 0, big = 0, pages = 0;
	u32 prev = 0;

	sort(tags, n, sizeof(*tags), q77_cmp, NULL);
	for (i = 0; i < n; i++) {
		u32 t = tags[i];

		if (!t)
			continue;
		slots++;
		if (t == 1) {
			slab++;
			continue;
		}
		if (t != prev) {
			groups++;
			pages += 1U << (t & 15);
			big += (t & 15) == 3;
			prev = t;
		}
	}
	seq_printf(s, "%s slots=%u slab_slots=%u groups=%u groups32=%u backing_kib=%lu\n",
		   label, slots, slab, groups, big, pages * (PAGE_SIZE / 1024));
}

static int q77_show(struct seq_file *s, void *unused)
{
	const int n = DPMAIF_DL_BAT_ENTRY_SIZE;
	u32 *tags = kvmalloc_array(2 * n, sizeof(*tags), GFP_KERNEL);
	int i;

	if (!tags)
		return -ENOMEM;
	for (i = 0; i < n; i++) {
		tags[i] = READ_ONCE(q77_heads[i]);
		tags[n + i] = READ_ONCE(q77_frags[i]);
	}
	seq_printf(s, "split=%u capacity=%d head_fallback=%lld frag_fallback=%lld head_map_fail=%lld frag_map_fail=%lld\n",
		   READ_ONCE(q77_split), n, atomic64_read(&q77_head.fallback),
		   atomic64_read(&q77_frag.fallback), atomic64_read(&q77_head.map_fail),
		   atomic64_read(&q77_frag.map_fail));
	q77_count(s, "head", tags, n);
	q77_count(s, "frag", tags + n, n);
	q77_count(s, "combined", tags, 2 * n);
	kvfree(tags);
	return 0;
}
