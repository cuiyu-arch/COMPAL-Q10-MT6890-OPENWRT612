/* SPDX-License-Identifier: GPL-2.0-only */
/* MTK modem metadata, not an AP IRQ. No gpio_request, mux or PMIC access. */
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

static bool q86_sim1_loaded;
static unsigned long q86_sim1_requests;

static int q86_sim1_show(struct seq_file *m, void *unused)
{
	seq_printf(m, "loaded=%u queries=%lu\n", q86_sim1_loaded,
		   READ_ONCE(q86_sim1_requests));
	return 0;
}

/* Accept only a complete copy of the single-SIM Q10 configuration. */
static bool q86_valid_eint(struct device_node *node)
{
	static const struct {
		const char *key;
		u32 value;
	} attrs[] = {
		{ "interrupts", IRQ_TYPE_LEVEL_LOW }, { "debounce", 100000 },
		{ "dedicated", 0 }, { "src_pin", 1 }, { "sockettype", 0 },
	};
	u32 pair[2];
	int i;

	if (!node || !of_device_is_available(node) ||
	    !of_device_is_compatible(node, "mediatek,md1_sim1_hot_plug_eint-eint"))
		return false;
	for (i = 0; i < ARRAY_SIZE(attrs); i++)
		if (of_property_count_u32_elems(node, attrs[i].key) != 2 ||
		    of_property_read_u32_array(node, attrs[i].key, pair, 2) ||
		    pair[0] || pair[1] != attrs[i].value)
			return false;
	return true;
}

static void q86_init_sim1(int md_id)
{
	struct device_node *node;

	if (!of_machine_is_compatible("mediatek,evb6890v1_64_cpe_nand"))
		return;
	/* Legacy providers win. 6.12 of_find_node_by_name is case sensitive.
	 * Preserve the original uppercase RPC name and the stock lowercase DT. */
	if (!(eint_node_prop.ExistFlag & BIT(0))) {
		node = of_find_node_by_path("/q10-modem-data/md1_sim1_hot_plug_eint");
		if (q86_valid_eint(node) && !get_eint_attr_val(md_id, node, 0)) {
			eint_node_prop.ExistFlag |= BIT(0);
			q86_sim1_loaded = true;
		}
		of_node_put(node);
	}
	if (!proc_create_single("q10_sim1_eint", 0444, NULL, q86_sim1_show))
		pr_warn("Q10 SIM1: no diagnostics file\n");
	pr_info("Q10 SIM1: stock EINT configuration loaded=%u\n", q86_sim1_loaded);
}

/* RPC callers may include the trailing NUL. Do not match a short prefix. */
static bool q86_sim1_name(const char *name, unsigned int len)
{
	const char *expected = "MD1_SIM1_HOT_PLUG_EINT";
	size_t n = strlen(expected);

	return len >= n && !memcmp(name, expected, n) &&
	       (len == n || name[n] == '\0');
}
