/* SPDX-License-Identifier: GPL-2.0 */
/* Included in ccci_util_lib_fo.c. Only the verified LK v3 MD1 layout.
 * Never use a tag as the address/size of a free operation. In particular
 * the generic weak helper also gets called for the LK tag store itself.
 */
#include <linux/memblock.h>
#include <linux/mm.h>
#include <linux/of.h>

static const struct q77_range {
	u64 base, size;
} q77_pad[] __initconst = {
	{ 0x79ae0000, 0x01a70000 },
	{ 0x70520000, 0x002e0000 },
	{ 0x77920000, 0x000e0000 },
};

static bool __init q77_layout(void)
{
	struct device_node *n;
	u32 med;
	u64 reg[2];
	bool ok;

	if (!of_machine_is_compatible("mediatek,evb6890v1_64_cpe_nand") ||
	    !of_machine_is_compatible("mediatek,mt6890") ||
	    of_property_read_u32(of_root, "compal,med-lab", &med) || med != 1)
		return false;
	n = of_find_node_by_path("/reserved-memory/mblock-16-md1rom");
	if (!n)
		return false;
	ok = of_device_is_compatible(n, "mediatek,md1rom") &&
	     of_device_is_available(n) &&
	     !of_property_present(n, "no-map") &&
	     !of_property_present(n, "reusable") &&
	     of_property_count_u64_elems(n, "reg") == 2 &&
	     !of_property_read_u64_array(n, "reg", reg, 2) &&
	     reg[0] == 0x6e000000 && reg[1] == 0x10000000;
	of_node_put(n);
	return ok;
}

/* A second reservation could have PageReserved set too. Reject even a
 * one-page overlap with another DT owner anywhere in MD1. */
static bool __init q77_exclusive(void)
{
	struct device_node *parent, *n;
	int owners = 0;

	parent = of_find_node_by_path("/reserved-memory");
	if (!parent)
		return false;
	if (of_n_addr_cells(parent) != 2 || of_n_size_cells(parent) != 2)
		goto fail;
	for_each_available_child_of_node(parent, n) {
		const __be32 *r;
		int len;

		r = of_get_property(n, "reg", &len);
		if (!r)
			continue;
		if (len <= 0 || len % 16)
			goto invalid;
		for (; len; len -= 16, r += 4) {
			u64 base = of_read_number(r, 2);
			u64 size = of_read_number(r + 2, 2);

			if (size > U64_MAX - base)
				goto invalid;
			if (size && base < 0x7e000000 && base + size > 0x6e000000)
				owners++;
		}
	}
	of_node_put(parent);
	return owners == 1;
invalid:
	of_node_put(n);
fail:
	of_node_put(parent);
	return false;
}

/* The ordinary CCCI getter truncates oversized values and stops at the
 * first match. Check the full chain, sizes and uniqueness before use. */
static bool __init q77_tags(void)
{
	struct _ccci_tag_v2 t;
	unsigned int i, off = 0, mask = 0;
	const u32 size = s_g_tag_inf_size;

	for (i = 0; i < s_g_tag_cnt; i++) {
		unsigned int id;
		const void __iomem *data;
		u32 word;

		if (off > size || size - off < sizeof(t))
			return false;
		memcpy_fromio(&t, s_g_lk_inf_base + off, sizeof(t));
		if (!memchr(t.tag_name, 0, sizeof(t.tag_name)) ||
		    t.data_offset < off + sizeof(t) || t.data_offset > size ||
		    t.data_size > size - t.data_offset ||
		    (i + 1 < s_g_tag_cnt && t.next_tag_offset < t.data_offset + t.data_size))
			return false;
		off = t.next_tag_offset;
		data = s_g_lk_inf_base + t.data_offset;
		if (!strcmp(t.tag_name, "free_in_kernel"))
			id = 0;
		else if (!strcmp(t.tag_name, "retrieve_num"))
			id = 1;
		else if (!strncmp(t.tag_name, "retrieve", 8)) {
			if (t.tag_name[8] < '0' || t.tag_name[8] > '2' || t.tag_name[9])
				return false;
			id = 2 + t.tag_name[8] - '0';
		} else {
			continue;
		}
		if (mask & BIT(id))
			return false;
		mask |= BIT(id);
		if (id < 2) {
			if (t.data_size != sizeof(word))
				return false;
			memcpy_fromio(&word, data, sizeof(word));
			if (word != (id ? ARRAY_SIZE(q77_pad) : 1))
				return false;
		} else {
			struct q77_range r;

			if (t.data_size != sizeof(r))
				return false;
			memcpy_fromio(&r, data, sizeof(r));
			if (r.base != q77_pad[id-2].base || r.size != q77_pad[id-2].size)
				return false;
		}
	}
	return mask == GENMASK(4, 0);
}

static bool __init q77_reserved(phys_addr_t addr)
{
	unsigned long pfn = PHYS_PFN(addr);
	struct page *p;

	if (!pfn_valid(pfn) || !pfn_is_map_memory(pfn) ||
	    !memblock_is_reserved(addr) || !memblock_is_reserved(addr + PAGE_SIZE - 1))
		return false;
	p = pfn_to_page(pfn);
	return PageReserved(p) && !PageCompound(p) && !PageSlab(p) &&
	       !PageHWPoison(p) && !p->mapping && !page_mapped(p) &&
	       page_count(p) == 1;
}

static void __init q77_retrieve(struct device_node *node)
{
	const char *reason = "LK";
	const struct _ccci_lk_info_v2 *lk;
	struct _ccci_lk_info_v2 info;
	unsigned int i, pages = 0;
	int len;
	u64 a;
	static bool done __initdata;

	BUILD_BUG_ON(PAGE_SIZE != 4096);
	if (done)
		return;
	done = true;
	lk = of_get_property(node, "ccci,modem_info_v2", &len);
	if (!lk || len != sizeof(info))
		goto skip;
	memcpy(&info, lk, sizeof(info));
	if (!s_g_lk_inf_base || s_g_lk_info_tag_version != 3 ||
	    s_g_tag_phy_addr != 0x7fd20000 || s_g_tag_inf_size != 0x9b0 ||
	    s_g_tag_cnt != 18 || info.lk_info_ld_flag != 1 ||
	    info.lk_info_ld_md_errno[MD_SYS1] || s_g_lk_ld_md_errno ||
	    s_g_lk_load_img_status || lk_load_img_err_no[MD_SYS1] ||
	    s_g_md_env_rdy_flag != BIT(MD_SYS1) || s_g_md_usage_case != BIT(MD_SYS1))
		goto skip;
	reason = "layout";
	if (md_resv_mem_addr[MD_SYS1] != 0x6e000000 ||
	    md_resv_mem_size[MD_SYS1] != 0x10000000 ||
	    md_resv_smem_addr[MD_SYS1] != 0x7e000000 ||
	    md_resv_smem_size[MD_SYS1] != 0x00500000 || !q77_layout())
		goto skip;
	reason = "tags";
	if (!q77_tags())
		goto skip;
	/* Two passes, no partial frees even on a mismatch on the last page.
	 * This subsys_initcall runs after buddy init, before modem startup. */
	reason = "pages";
	for (i = 0; i < ARRAY_SIZE(q77_pad); i++)
		for (a = q77_pad[i].base; a < q77_pad[i].base + q77_pad[i].size; a += PAGE_SIZE) {
			if (!q77_reserved(a))
				goto skip;
			pages++;
		}
	if (pages != 7728)
		goto skip;
	reason = "overlap";
	if (!q77_exclusive())
		goto skip;
	for (i = 0; i < ARRAY_SIZE(q77_pad); i++)
		for (a = q77_pad[i].base; a < q77_pad[i].base + q77_pad[i].size; a += PAGE_SIZE)
			free_reserved_page(pfn_to_page(PHYS_PFN(a)));
	pr_info("Q10 MD1 padding: returned %u KiB\n", pages * 4);
	CCCI_UTIL_INF_MSG("Q10 MD1 padding: returned %u KiB\n", pages * 4);
	return;
skip:
	pr_info("Q10 MD1 padding: kept (%s)\n", reason);
	CCCI_UTIL_INF_MSG("Q10 MD1 padding: kept (%s)\n", reason);
}
