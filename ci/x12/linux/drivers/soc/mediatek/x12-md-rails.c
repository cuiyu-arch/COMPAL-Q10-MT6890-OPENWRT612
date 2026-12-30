// SPDX-License-Identifier: GPL-2.0
/* X12 RAM diagnostic: report the PMIF-P MT6330 modem bucks without
 * setting selectors, changing SRCLKEN policy or overriding on/off.
 * Addresses/step from NEC gem6xxx mt6330_p-regulator.c and registers.h.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/spmi.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/of_regulator.h>

struct x12_rail {
	struct spmi_device *sdev;
	struct spmi_device *main;
	u16 sel;
	u16 da;
	struct regulator_desc desc;
};

static const struct {
	const char *node;
	u16 sel;
	u16 da;
} rails[] = {
	{ "buck_vmd11",    0x1ad, 0x151e },
	{ "buck_vsram_md", 0x1af, 0x161e },
	{ "buck_vrfdig",   0x1b0, 0x169e },
};

static int x12_read(struct spmi_device *s, u16 reg)
{
	u8 val;
	int ret = spmi_ext_register_readl(s, reg, &val, 1);

	return ret ? ret : val;
}

static int x12_sel(struct regulator_dev *rd)
{
	struct x12_rail *r = rdev_get_drvdata(rd);
	int v = x12_read(r->sdev, r->sel);

	if (v < 0 || v == 0xff)
		return v < 0 ? v : -EIO;
	return v & 0x7f;
}

static int x12_enabled(struct regulator_dev *rd)
{
	struct x12_rail *r = rdev_get_drvdata(rd);
	int v = x12_read(r->main, r->da + 2);

	if (v < 0 || v == 0xff)
		return v < 0 ? v : -EIO;
	return v & 1;
}

static const struct regulator_ops x12_ops = {
	.list_voltage = regulator_list_voltage_linear,
	.get_voltage_sel = x12_sel,
	.is_enabled = x12_enabled,
};

static void x12_put_main(void *data)
{
	struct spmi_device *main = data;

	put_device(&main->dev);
}

static int x12_probe(struct spmi_device *s)
{
	struct device *dev = &s->dev;
	struct x12_rail *r;
	struct device_node *np;
	struct spmi_device *main;
	int i, id, hw, ret, p0, m0, matching = 0;

	if (!of_machine_is_compatible("mediatek,necpf") || s->usid != 4)
		return -ENODEV;

	/* The X12 preloader identifies the chip on SPMI-M. SPMI-P
	 * exposes VBUCK selectors, not the main bank's SWCID1. */
	np = of_parse_phandle(dev->of_node, "nec,main-pmic", 0);
	if (!np)
		return -EINVAL;
	main = spmi_find_device_by_of_node(np);
	of_node_put(np);
	if (!main)
		return dev_err_probe(dev, -EPROBE_DEFER, "X12-MD2: waiting for SPMI-M\n");
	ret = devm_add_action_or_reset(dev, x12_put_main, main);
	if (ret)
		return ret;
	if (main->usid != 4 || main->ctrl == s->ctrl)
		return -EINVAL;

	hw = x12_read(main, 0x09);
	id = x12_read(main, 0x0b);
	if (id != 0x30 || hw != 0x30)
		return dev_err_probe(dev, -ENODEV, "X12-MD2: SPMI-M MT6330 ID invalid hw=%d sw=%d\n", hw, id);

	/* Compare the actual per-boot selectors. Never program the preloader
	 * calibration value: it need not be the running DVFS setting. */
	p0 = x12_read(s, 0x1ac);
	m0 = x12_read(main, 0x1ac);
	dev_info(dev, "X12-MD2: M ID=%02x/%02x VBUCK0 M=%d P=%d\n", hw, id, m0, p0);
	if (p0 < 0 || m0 < 0 || p0 == 255 || m0 == 255)
		return dev_err_probe(dev, -EIO, "X12-MD2: invalid VBUCK0 read\n");
	for (i = 0; i < ARRAY_SIZE(rails); i++) {
		int mp = x12_read(main, rails[i].sel);
		int pp = x12_read(s, rails[i].sel);

		dev_info(dev, "X12-MD2: %s raw selectors M=%d P=%d\n", rails[i].node, mp, pp);
		if (mp > 0 && mp < 255 && pp == mp && (pp & 0x7f))
			matching++;
	}
	if (matching != ARRAY_SIZE(rails))
		return dev_err_probe(dev, -EIO, "X12-MD2: M/P selector mismatch, %d of 3 valid\n", matching);
	r = devm_kcalloc(dev, ARRAY_SIZE(rails), sizeof(*r), GFP_KERNEL);
	if (!r)
		return -ENOMEM;
	for (i = 0; i < ARRAY_SIZE(rails); ++i) {
		struct device_node *child;
		struct regulator_config cfg = { .dev = dev, .driver_data = &r[i] };
		struct regulator_dev *rd;
		int sel, da, en;

		r[i].sdev = s;
		r[i].main = main;
		r[i].sel = rails[i].sel;
		r[i].da = rails[i].da;
		sel = x12_read(s, r[i].sel);
		da = x12_read(main, r[i].da);
		en = x12_read(main, r[i].da + 2);
		if (sel < 0 || da < 0 || en < 0 || sel == 255 || da == 255 || en == 255)
			return dev_err_probe(dev, -EIO, "X12-MD2: %s invalid read %d/%d/%d\n",
					     rails[i].node, sel, da, en);
		r[i].desc = (struct regulator_desc) {
			.name = rails[i].node, .id = i, .owner = THIS_MODULE,
			.ops = &x12_ops, .type = REGULATOR_VOLTAGE,
			.min_uV = 400000, .uV_step = 6250, .n_voltages = 128,
		};
		child = of_get_child_by_name(dev->of_node, rails[i].node);
		if (!child)
			return -ENODEV;
		cfg.of_node = child;
		cfg.init_data = of_get_regulator_init_data(dev, child, &r[i].desc);
		if (!cfg.init_data) {
			of_node_put(child);
			return -EINVAL;
		}
		rd = devm_regulator_register(dev, &r[i].desc, &cfg);
		of_node_put(child);
		if (IS_ERR(rd))
			return dev_err_probe(dev, PTR_ERR(rd), "X12-MD2: %s registration\n", rails[i].node);
		dev_info(dev, "X12-MD2: %s selector=%d uV DA_sel=%d DA_en=%d (read only)\n",
			 rails[i].node, 400000 + (sel & 127) * 6250, da & 127, en & 1);
	}
	return 0;
}

static const struct of_device_id x12_ids[] = {
	{ .compatible = "mediatek,mt6330_p-regulator" }, {}
};
static struct spmi_driver x12_rails = {
	.probe = x12_probe,
	.driver = { .name = "x12-md-rails", .of_match_table = x12_ids,
		    .suppress_bind_attrs = true },
};
module_spmi_driver(x12_rails);
MODULE_LICENSE("GPL");
